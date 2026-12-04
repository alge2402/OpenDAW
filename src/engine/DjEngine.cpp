#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/engine/DjEngine.h>
#include <opendaw/engine/SpscRing.h>
#include "AudioFileDecoder.h"
#include "DjStretch.h"
#include "DjTrackStore.h"
#include "AudioTags.h"
#include "DjMeterRuntime.h"
#include <opendaw/engine/DjSession.h>
#include <opendaw/AtomicSharedPtr.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <deque>
#include <map>
#include <numbers>
#include <thread>
#include <cwctype>

namespace opendaw::engine
{
namespace
{
bool bounded(double value,double low,double high){return std::isfinite(value) && value>=low && value<=high;}
struct Frame {float left{},right{};double position{};std::uint64_t generation{};float speed{1};bool discontinuity{};};
// A bounded source window. Seeking/decoding only occurs on a deck worker.
class Reader
{
public:
    explicit Reader(AudioFileDecoder& d):decoder(d),pcm(8192*d.info.channels){}
    bool sample(std::uint64_t frame,std::array<float,2>& value,std::stop_token stop)
    {
        if(frame>=decoder.info.frames)return false;
        if(frame<first || frame>=first+count)
        {
            first=frame/8192*8192;count=std::min<std::uint64_t>(8192,decoder.info.frames-first);
            if(!decoder.read(first,static_cast<std::size_t>(count),pcm.data(),stop)){count=0;return false;}
        }
        for(unsigned c=0;c<2;++c){const auto x=pcm[(frame-first)*decoder.info.channels+std::min(c,decoder.info.channels-1)];value[c]=std::isfinite(x)?std::clamp(x,-16.f,16.f):0.f;}
        return true;
    }
private:
    AudioFileDecoder& decoder;std::vector<float> pcm;
    std::uint64_t first{~std::uint64_t{}},count{};
};
}
struct DjEngine::Impl
{
    struct Deck
    {
        struct Edits {std::uint64_t bpm{},grid{},quantize{},loop{};std::array<std::uint64_t,8> cues{};} edits;
        mutable std::mutex control;
        std::shared_ptr<model::DirectoryAccess> externalAccess;std::filesystem::path path;double requestedSeconds{},requestedSpeed{1};std::uint64_t loadSerial{};
        double bpmOverride{};bool manualGrid{},restoredSettings{};
        std::array<DjHotCue,8> hotCues;DjLoop loop;
        std::atomic<double> bpm{},firstBeat{},actualSpeed{1},loopSyncPeriod{1};
        std::atomic<bool> quantize{true},syncAcquiring{};
        std::atomic<int> syncMaster{-1};
        std::atomic<DjTempoMode> tempoMode{DjTempoMode::varispeed};
        std::atomic<std::uint64_t> analysisSerial{1};
        std::atomic<std::uint64_t> generation{1},produced{},consumed{},underruns{},decoded{},productionGeneration{},productionBegin{};
        std::atomic<std::uint64_t> finishedGeneration{};
        std::atomic<DjDeckPhase> phase{DjDeckPhase::empty};
        std::atomic<bool> playing{},ended{},waveformBusy{},preparing{};
        std::atomic<double> position{},speed{1};
        std::atomic<float> gain{1},volume{1},peakL{},peakR{};
        DjMeterRuntime meters;
        std::array<std::atomic<float>,3> eq{1,1,1};
        opendaw::AtomicSharedPtr<const DjTrack> track;
        opendaw::AtomicSharedPtr<const DjPeaks> peaks;
        opendaw::AtomicSharedPtr<const DjTempoAnalysis> analysis;
        std::string error;
        SpscRing<Frame,bufferFrames> frames;
        // Serialize the logical consumer handoff to the non-RT prebuffer
        // helper. The callback only tries once; it never waits on this flag.
        std::atomic_flag frameReader=ATOMIC_FLAG_INIT;
        std::jthread worker,waveform;
        // The following state belongs exclusively to the audio consumer.
        Frame next{};bool hasNext{},missing{},priming{true};
        std::array<double,2> low{},highLow{},last{},tail{};
        std::array<double,3> eqSmooth{1,1,1};
        double gainSmooth{1},volumeSmooth{1},envelope{};
        std::uint64_t seenGeneration{};unsigned transition{},transitionTotal{256},syncHold{};
    };
    std::array<Deck,2> decks;
    std::atomic<bool> active{},stopped{};
    std::atomic<double> outputRate{48000},cross{.5},master{.8};
    // The audio consumer writes only the automatic target. Manual controls
    // switch to their separate target, which an in-flight fade cannot overwrite.
    std::atomic<double> fadeCross{.5};std::atomic<bool> fadeOwnsCross{};
    double crossTarget() const noexcept{return fadeOwnsCross.load()?fadeCross.load():cross.load();}
    std::atomic<DjCurve> curve{DjCurve::equalPower};
    std::atomic<unsigned> tempoMaster{};
    std::atomic<unsigned> midiMapping{};
    std::atomic<float> peakL{},peakR{};
    std::atomic<unsigned> deviceOutputs{},outputRouting{1u<<8}; // Packed fields: coherent callback snapshot.
    std::array<std::atomic<bool>,2> headphoneCue{};
    std::atomic<double> headphoneVolume{.8};double headphoneSmooth{.8};
    std::atomic<float> headphonePeakL{},headphonePeakR{};
    AudioRecorder recorder;std::filesystem::path recordPath;std::function<bool(const std::filesystem::path&)> recordingSourceAllowed;
    void checkRecordingSource(const std::filesystem::path& path)
    {const auto phase=recorder.status().phase;if(recordingSourceAllowed && phase!=RecordingPhase::idle && phase!=RecordingPhase::complete && !recordingSourceAllowed(path))recorder.stop(RecordingError::inputLost);}
    DjEffects effects;std::uint64_t renderedFrames{};double effectsEnvelope{1};
    std::atomic<std::uint64_t> revision{};
    std::atomic<std::uint64_t> dataRevision{};
    std::uint64_t change(){++dataRevision;return ++revision;}
    std::atomic<std::uint64_t> manualSerial{},fadeSequence{};
    std::atomic<bool> fadeScheduled{},fadeRunning{},fadeComplete{},fadeHeadroom{};
    std::atomic<unsigned> fadeOutgoing{};std::atomic<double> fadeSource{},fadeSeconds{},fadeFrom{},fadeTo{},fadeProgress{};
    std::uint64_t fadeSeen{},fadeFrames{};double fadeStart{},fadeEnd{},fadeDuration{},autoHeadroom{1};unsigned fadeDeck{};
    void cancelFade() noexcept{fadeScheduled=false;fadeRunning=false;fadeComplete=false;++manualSerial;}
    std::uint64_t manualChange(){cancelFade();return change();}

    double crossSmooth{.5},masterSmooth{.8};
    std::mutex storageControl;std::filesystem::path storageDirectory;std::jthread storageWorker;
    std::atomic<bool> storageError{};
    struct StoreSnapshot
    {std::array<std::shared_ptr<const DjTrack>,2> tracks;std::array<DjStoredTrack,2> saved;std::array<Deck::Edits,2> edits;};
    std::mutex retiredControl;std::deque<StoreSnapshot> retired;
    struct WrittenEdits{Deck::Edits edits;std::uint64_t use{};};std::map<std::filesystem::path,WrittenEdits> writtenEdits;std::uint64_t writeUse{};
    StoreSnapshot captureStore()
    {
        StoreSnapshot snapshot;auto& tracks=snapshot.tracks;auto& saved=snapshot.saved;auto& edits=snapshot.edits;
        for(unsigned n=0;n<2;++n)
        {
            auto& d=decks[n];auto& s=saved[n];std::lock_guard lock(d.control);if(d.phase.load()!=DjDeckPhase::ready)continue;
            tracks[n]=d.track.load();edits[n]=d.edits;
            s.bpm=d.bpm.load();s.firstBeat=d.firstBeat.load();s.manualBpm=d.bpmOverride>0;s.manualGrid=d.manualGrid;s.quantize=d.quantize.load();s.cues=d.hotCues;s.loop=d.loop;s.analysis=d.analysis.load();s.peaks=d.peaks.load();
        }
        return snapshot;
    }
    // Called with storageControl held, on the existing storage/decoder worker
    // or at an explicit non-realtime save/shutdown barrier.
    bool writeSnapshot(StoreSnapshot snapshot)
    {
        bool good=true;auto& tracks=snapshot.tracks;auto& saved=snapshot.saved;auto& edits=snapshot.edits;
        const auto originals=tracks;const auto originalEdits=edits;bool sharedTrack=false;
        const auto mergeFields=[](DjStoredTrack& s,const DjStoredTrack& other,const Deck::Edits& a,const Deck::Edits& b)
        {
            if(b.bpm>a.bpm){s.bpm=other.bpm;s.manualBpm=other.manualBpm;}
            if(b.grid>a.grid){s.firstBeat=other.firstBeat;s.manualGrid=other.manualGrid;}
            if(b.quantize>a.quantize)s.quantize=other.quantize;
            if(b.loop>a.loop)s.loop=other.loop;
            for(unsigned n=0;n<8;++n)if(b.cues[n]>a.cues[n])s.cues[n]=other.cues[n];
        };
        if(tracks[0] && tracks[1] && tracks[0]->fileBytes==tracks[1]->fileBytes && tracks[0]->modifiedStamp==tracks[1]->modifiedStamp)
        {
            std::error_code ec;
            if(std::filesystem::equivalent(tracks[0]->path,tracks[1]->path,ec) && !ec)
            {
                sharedTrack=true;auto& s=saved[0];const auto& other=saved[1];const auto a=edits[0],b=edits[1];mergeFields(s,other,a,b);
                edits[0].bpm=std::max(a.bpm,b.bpm);edits[0].grid=std::max(a.grid,b.grid);edits[0].quantize=std::max(a.quantize,b.quantize);edits[0].loop=std::max(a.loop,b.loop);
                for(unsigned k=0;k<8;++k)edits[0].cues[k]=std::max(a.cues[k],b.cues[k]);
                if(!s.analysis)s.analysis=other.analysis;if(!s.peaks)s.peaks=other.peaks;
                if(!s.manualBpm && !s.bpm && s.analysis)s.bpm=s.analysis->bpm;
                if(!s.manualGrid && !a.grid && !b.grid && s.analysis)s.firstBeat=s.analysis->firstBeatSeconds;
                tracks[1].reset();
            }
        }
        for(unsigned n=0;n<2;++n)if(tracks[n])
        {
            // Removed/replaced media invalidate the cache; they must not prevent
            // loading a different track or masquerade as a cache write failure.
            std::error_code ec;const auto size=std::filesystem::file_size(tracks[n]->path,ec);if(ec || size!=tracks[n]->fileBytes)continue;
            const auto stamp=std::filesystem::last_write_time(tracks[n]->path,ec);if(ec || stamp.time_since_epoch().count()!=tracks[n]->modifiedStamp)continue;
            auto canonical=std::filesystem::weakly_canonical(tracks[n]->path,ec);if(ec)canonical=tracks[n]->path;auto folded=canonical.native();for(auto& character:folded)character=static_cast<std::filesystem::path::value_type>(std::towlower(character));const std::filesystem::path key(folded);
            const auto previous=writtenEdits.find(key);const auto watermark=previous==writtenEdits.end()?Deck::Edits{}:previous->second.edits;
            auto value=saved[n];
            if(const auto cached=readDjTrack(storageDirectory,*tracks[n]))
            {
                value=*cached;mergeFields(value,saved[n],watermark,edits[n]);
                if(saved[n].analysis)value.analysis=saved[n].analysis;if(saved[n].peaks)value.peaks=saved[n].peaks;
                if(!value.manualBpm && value.analysis)value.bpm=value.analysis->bpm;
                if(!value.manualGrid && value.analysis)value.firstBeat=value.analysis->firstBeatSeconds;
            }
            const bool written=writeDjTrack(storageDirectory,*tracks[n],value);good=written && good;
            if(written){auto& seen=writtenEdits[key];seen.edits.bpm=std::max(seen.edits.bpm,edits[n].bpm);seen.edits.grid=std::max(seen.edits.grid,edits[n].grid);seen.edits.quantize=std::max(seen.edits.quantize,edits[n].quantize);seen.edits.loop=std::max(seen.edits.loop,edits[n].loop);for(unsigned cue=0;cue<8;++cue)seen.edits.cues[cue]=std::max(seen.edits.cues[cue],edits[n].cues[cue]);seen.use=++writeUse;if(writtenEdits.size()>128){const auto oldest=std::min_element(writtenEdits.begin(),writtenEdits.end(),[](const auto& a,const auto& b){return a.second.use<b.second.use;});writtenEdits.erase(oldest);}}
            if(written)for(unsigned k=0;k<2;++k)if(k==n || (sharedTrack && n==0))
            {
                auto& d=decks[k];std::lock_guard lock(d.control);if(d.track.load()!=originals[k])continue;
                auto& e=d.edits;const auto& captured=originalEdits[k];
                if(e.bpm==captured.bpm)e.bpm=0;if(e.grid==captured.grid)e.grid=0;if(e.quantize==captured.quantize)e.quantize=0;if(e.loop==captured.loop)e.loop=0;
                for(unsigned slot=0;slot<8;++slot)if(e.cues[slot]==captured.cues[slot])e.cues[slot]=0;
            }
        }
        return good;
    }
    bool flushRetired()
    {
        bool good=true;
        for(unsigned n=0;n<4;++n){StoreSnapshot snapshot;{std::lock_guard lock(retiredControl);if(retired.empty())break;snapshot=std::move(retired.front());retired.pop_front();}good=writeSnapshot(std::move(snapshot)) && good;}
        return good;
    }
    bool stageForLoad()
    {
        if(storageDirectory.empty())return true;auto snapshot=captureStore();std::lock_guard lock(retiredControl);if(retired.size()>=4)return false;retired.push_back(std::move(snapshot));return true;
    }
    bool flush()
    {
        std::lock_guard storageLock(storageControl);if(storageDirectory.empty())return true;
        // FIFO retired snapshots precede a fresh live snapshot, so newer live
        // edits and the established shared-source merge keep their priority.
        bool good=flushRetired();good=writeSnapshot(captureStore()) && good;storageError=!good;return good;
    }
    void store(std::stop_token stop)
    {
        std::uint64_t previous=~std::uint64_t{};std::array<std::shared_ptr<const DjTempoAnalysis>,2> analysis;
        while(!stop.stop_requested())
        {
            bool changed=previous!=revision.load();for(unsigned n=0;n<2;++n)if(analysis[n]!=decks[n].analysis.load())changed=true;
            if(changed){previous=revision.load();for(unsigned n=0;n<2;++n)analysis[n]=decks[n].analysis.load();try{flush();}catch(...){storageError=true;}}
            for(unsigned n=0;n<100 && !stop.stop_requested();++n)std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    void run(unsigned index,std::stop_token stop)
    {
        auto& d=decks[index];std::uint64_t seen{},loaded{};std::filesystem::path current;
        std::unique_ptr<AudioFileDecoder> decoder;std::unique_ptr<Reader> reader;
        double position{},speed=1,inputPosition{},inputFraction{};bool failed=false,transition=false;
        std::unique_ptr<DjStretch> stretch;
        std::array<std::vector<float>,2> input;
        std::array<std::array<float,256>,2> output{};
        unsigned preRoll{};double stretchRate{};
        DjLoop previousLoop{};bool loopInitialized=false;
        while(!stop.stop_requested())
        {
            try
            {
            const auto serial=d.generation.load(std::memory_order_acquire);
            if(serial!=seen)
            {
                std::shared_ptr<model::DirectoryAccess> externalAccess;std::filesystem::path path;double seconds{};std::uint64_t loadSerial{};
                {std::lock_guard lock(d.control);path=d.path;externalAccess=d.externalAccess;seconds=d.requestedSeconds;speed=d.requestedSpeed;loadSerial=d.loadSerial;seen=d.generation.load(std::memory_order_relaxed);d.productionBegin=d.produced.load();d.productionGeneration.store(seen,std::memory_order_release);}
                failed=false;
                if(path!=current || loaded!=loadSerial || !decoder)
                {
                    reader.reset();decoder.reset();current=path;
                    if(path.empty()){std::this_thread::sleep_for(std::chrono::milliseconds(1));continue;}
                    model::DirectoryAccess::Scope scope(externalAccess);
                    auto opened=openAudioFile(path,stop);
                    if(!opened.decoder)
                    {
                        {std::lock_guard lock(d.control);if(seen!=d.generation.load())continue;d.error=opened.message;d.phase=DjDeckPhase::failed;d.playing=false;}
                        failed=true;continue;
                    }
                    decoder=std::move(opened.decoder);reader=std::make_unique<Reader>(*decoder);
                    auto track=std::make_shared<DjTrack>();track->path=path;
                    const auto title=path.stem().u8string();track->title.assign(reinterpret_cast<const char*>(title.data()),title.size());
                    const auto tags=readAudioTags(path,stop);if(!tags.title.empty())track->title=tags.title;track->artist=tags.artist;track->album=tags.album;track->key=tags.key;track->taggedBpm=tags.bpm;track->metadataLimited=tags.limited;
                    track->frames=decoder->info.frames;track->fileBytes=decoder->info.fileBytes;
                    track->sampleRate=decoder->info.sampleRate;track->channels=decoder->info.channels;track->format=decoder->info.format;
                    track->duration=double(track->frames)/track->sampleRate;
                    std::error_code stampError;const auto stamp=std::filesystem::last_write_time(path,stampError);if(!stampError)track->modifiedStamp=stamp.time_since_epoch().count();
                    std::optional<DjStoredTrack> cached;
                    {std::lock_guard storageLock(storageControl);if(!flushRetired())storageError=true;cached=readDjTrack(storageDirectory,*track);}
                    {std::lock_guard lock(d.control);if(seen!=d.generation.load())continue;
                        if(cached){d.analysis.store(cached->analysis);d.peaks.store(cached->peaks);if(!d.restoredSettings){d.bpm=cached->bpm;d.bpmOverride=cached->manualBpm?cached->bpm:0;d.firstBeat=cached->firstBeat;d.manualGrid=cached->manualGrid;d.quantize=cached->quantize;d.hotCues=cached->cues;d.loop=cached->loop;d.loopSyncPeriod=d.loop.enabled && d.bpm.load()>0?std::min(1.,(d.loop.outSeconds-d.loop.inSeconds)*d.bpm.load()/60):1.;}}
                        if(d.restoredSettings)
                        {
                            bool valid=d.requestedSeconds<=track->duration && d.firstBeat.load()<=track->duration && d.loop.inSeconds<=track->duration && d.loop.outSeconds<=track->duration && (!d.loop.enabled || d.loop.outSeconds-d.loop.inSeconds>=64./track->sampleRate);
                            for(const auto& cue:d.hotCues)valid &= !cue.set || cue.seconds<=track->duration;
                            if(!valid){d.error="dj_session_track_bounds";d.phase=DjDeckPhase::failed;d.playing=false;failed=true;continue;}
                            const auto roundFrame=[&](double value){return std::round(value*track->sampleRate)/track->sampleRate;};seconds=d.requestedSeconds=roundFrame(d.requestedSeconds);d.position=seconds;for(auto& cue:d.hotCues)if(cue.set)cue.seconds=roundFrame(cue.seconds);d.loop.inSeconds=roundFrame(d.loop.inSeconds);d.loop.outSeconds=roundFrame(d.loop.outSeconds);d.loopSyncPeriod=d.loop.enabled && d.bpm.load()>0?std::min(1.,(d.loop.outSeconds-d.loop.inSeconds)*d.bpm.load()/60):1.;
                        }
                        d.track.store(std::move(track));d.phase=DjDeckPhase::ready;loaded=loadSerial;}
                }
                if(!decoder)continue;
                position=std::clamp(seconds*decoder->info.sampleRate,0.0,double(decoder->info.frames));d.ended=false;
                stretch.reset();inputFraction=0;preRoll=0;transition=false;
            }
            if(!decoder || failed || d.phase.load()!=DjDeckPhase::ready || !d.frames.canPush())
            {std::this_thread::sleep_for(std::chrono::milliseconds(1));continue;}
            const auto rate=outputRate.load(std::memory_order_relaxed);
            const double sourceStep=double(decoder->info.sampleRate)/rate;
            DjLoop loop;DjTempoMode mode;double targetSpeed{};
            {
                std::lock_guard lock(d.control);loop=d.loop;mode=d.tempoMode.load();targetSpeed=d.requestedSpeed;
                const int master=d.syncMaster.load();
                if(master>=0 && master<2 && d.bpm.load()>0)
                {
                    const auto& m=decks[unsigned(master)];const double ratio=m.bpm.load()*m.speed.load()/d.bpm.load();
                    if(bounded(ratio,mode==DjTempoMode::preservePitch?.75:.5,mode==DjTempoMode::preservePitch?1.5:2))
                    {targetSpeed=d.requestedSpeed=ratio;d.speed=ratio;}
                    else {d.syncMaster=-1;d.syncAcquiring=false;d.error="dj_sync_tempo_limit";++revision;}
                }
            }
            const double loopFirst=std::round(loop.inSeconds*decoder->info.sampleRate),loopLast=std::round(loop.outSeconds*decoder->info.sampleRate);
            if(!loopInitialized || loop.enabled!=previousLoop.enabled || loop.inSeconds!=previousLoop.inSeconds || loop.outSeconds!=previousLoop.outSeconds)
            {if(stretch){stretch.reset();transition=true;}previousLoop=loop;loopInitialized=true;}
            const bool looping=loop.enabled && loopLast>loopFirst && loopFirst>=0 && loopLast<=decoder->info.frames;
            auto wrap=[&](double frame)
            {if(looping && (frame>=loopLast || frame<loopFirst)){frame=loopFirst+std::fmod(frame-loopFirst,loopLast-loopFirst);if(frame<loopFirst)frame+=loopLast-loopFirst;}return frame;};
            const auto nextPosition=wrap(position);if(nextPosition!=position){position=nextPosition;transition=true;}
            if(!looping && position>=decoder->info.frames){d.finishedGeneration.store(seen,std::memory_order_release);std::this_thread::sleep_for(std::chrono::milliseconds(1));continue;}
            const auto written=d.produced.load(std::memory_order_relaxed),read=d.consumed.load(std::memory_order_acquire);
            const auto used=written>=read?written-read:bufferFrames;
            const auto targetFill=d.playing.load()?bufferFrames/2:bufferFrames;
            if(used>=targetFill || (mode==DjTempoMode::preservePitch && used>bufferFrames-256))
            {std::this_thread::sleep_for(std::chrono::milliseconds(1));continue;}
            auto sample=[&](double frame,std::array<float,2>& value)
            {
                frame=wrap(frame);if(frame<0 || frame>=decoder->info.frames){value={};return true;}
                const auto a=static_cast<std::uint64_t>(frame);auto b=std::min(a+1,decoder->info.frames-1);
                if(looping && double(b)>=loopLast)b=static_cast<std::uint64_t>(loopFirst);
                const double mix=frame-a;std::array<float,2> x{},y{};
                if(!reader->sample(a,x,stop) || !reader->sample(b,y,stop))return false;
                for(unsigned c=0;c<2;++c)value[c]=float(x[c]+(y[c]-x[c])*mix);return true;
            };
            auto push=[&](float l,float r,double actualSpeed)
            {
                const Frame frame{l,r,position/decoder->info.sampleRate,seen,float(actualSpeed),transition};
                if(!d.frames.push(frame))return false;
                transition=false;d.produced.fetch_add(1,std::memory_order_release);d.decoded.fetch_add(1,std::memory_order_relaxed);
                const auto advanced=position+sourceStep*actualSpeed;position=wrap(advanced);if(position!=advanced)transition=true;
                return true;
            };
            if(mode==DjTempoMode::varispeed)
            {
                if(stretch){stretch.reset();transition=true;}
                for(unsigned n=0;n<256 && d.frames.canPush() && !stop.stop_requested();++n)
                {
                    if(seen!=d.generation.load(std::memory_order_acquire) || (!looping && position>=decoder->info.frames))break;
                    speed+=(targetSpeed-speed)*.004;std::array<float,2> value{};
                    if(!sample(position,value))throw std::runtime_error("dj_decode_failed");
                    if(!push(value[0],value[1],speed))break;
                }
            }
            else
            {
                if(!stretch || stretchRate!=rate)
                {
                    stretch=std::make_unique<DjStretch>(rate);stretchRate=rate;speed=targetSpeed;inputPosition=position;inputFraction=0;
                    const int first=stretch->inputLatency();for(auto& channel:input)channel.resize(std::size_t(std::max(first,512)));
                    for(int n=0;n<first;++n){std::array<float,2> value{};if(!sample(inputPosition,value))throw std::runtime_error("dj_decode_failed");for(unsigned c=0;c<2;++c)input[c][std::size_t(n)]=value[c];inputPosition+=sourceStep;}
                    const float* pointers[]{input[0].data(),input[1].data()};stretch->seek(pointers,first,speed);
                    preRoll=unsigned(stretch->outputLatency());transition=true;
                }
                speed+=(targetSpeed-speed)*std::min(1.,256/(rate*.05));
                const int count=preRoll?256:looping?256:int(std::min(256.,std::ceil((decoder->info.frames-position)/(sourceStep*speed))));
                if(count<=0)continue;
                inputFraction+=count*speed;const int inFrames=int(inputFraction);inputFraction-=inFrames;
                for(auto& channel:input)if(channel.size()<std::size_t(inFrames))channel.resize(std::size_t(inFrames));
                for(int n=0;n<inFrames;++n){std::array<float,2> value{};if(!sample(inputPosition,value))throw std::runtime_error("dj_decode_failed");for(unsigned c=0;c<2;++c)input[c][std::size_t(n)]=value[c];inputPosition+=sourceStep;}
                const float* inputPointers[]{input[0].data(),input[1].data()};float* outputPointers[]{output[0].data(),output[1].data()};
                stretch->process(inputPointers,inFrames,outputPointers,count);
                for(int n=0;n<count;++n)
                {
                    if(preRoll){--preRoll;continue;}
                    if(seen!=d.generation.load(std::memory_order_acquire) || (!looping && position>=decoder->info.frames))break;
                    if(!push(output[0][std::size_t(n)],output[1][std::size_t(n)],speed))break;
                }
            }
            }
            catch(const std::exception& e)
            {
                if(!stop.stop_requested()){std::lock_guard lock(d.control);if(seen==d.generation.load()){d.error=e.what();d.phase=DjDeckPhase::failed;d.playing=false;}}
                failed=true;
            }
            catch(...){std::lock_guard lock(d.control);d.error="dj_processing_failed";d.phase=DjDeckPhase::failed;d.playing=false;failed=true;}
        }
    }
    void analyze(unsigned index,std::stop_token stop)
    {
        auto& d=decks[index];std::filesystem::path previous;std::uint64_t previousLoad{},previousAnalysis{};
        while(!stop.stop_requested())
        {
            std::shared_ptr<model::DirectoryAccess> externalAccess;std::filesystem::path path;std::uint64_t loadSerial{};{std::lock_guard lock(d.control);path=d.path;externalAccess=d.externalAccess;loadSerial=d.loadSerial;}
            model::DirectoryAccess::Scope scope(externalAccess);
            const auto analysisSerial=d.analysisSerial.load();
            if(path.empty() || (path==previous && loadSerial==previousLoad && analysisSerial==previousAnalysis)){std::this_thread::sleep_for(std::chrono::milliseconds(10));continue;}
            if(d.phase.load()==DjDeckPhase::loading){std::this_thread::sleep_for(std::chrono::milliseconds(10));continue;}
            previous=path;previousLoad=loadSerial;previousAnalysis=analysisSerial;d.waveformBusy=true;
            if(analysisSerial==1 && d.peaks.load() && d.analysis.load()){d.waveformBusy=false;continue;}
            auto opened=openAudioFile(path,stop);
            if(!opened.decoder){d.waveformBusy=false;continue;}
            auto& decoder=*opened.decoder;auto peaks=std::make_shared<DjPeaks>();peaks->frames=decoder.info.frames;peaks->sampleRate=decoder.info.sampleRate;
            peaks->bins.resize(static_cast<std::size_t>(std::min<std::uint64_t>(65536,decoder.info.frames)));
            std::vector<float> pcm(8192*decoder.info.channels);bool good=true;
            DjTempoAnalyzer tempo(decoder.info.sampleRate);
            for(std::uint64_t frame=0;frame<decoder.info.frames && !stop.stop_requested();frame+=8192)
            {
                {std::lock_guard lock(d.control);if(d.path!=path || d.loadSerial!=loadSerial){good=false;break;}}
                const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(8192,decoder.info.frames-frame));
                if(!decoder.read(frame,count,pcm.data(),stop)){good=false;break;}
                tempo.add(pcm.data(),count,decoder.info.channels);
                for(std::size_t n=0;n<count;++n)
                {
                    auto& bin=peaks->bins[static_cast<std::size_t>((frame+n)*peaks->bins.size()/peaks->frames)];
                    for(unsigned c=0;c<decoder.info.channels;++c){const auto x=pcm[n*decoder.info.channels+c];if(std::isfinite(x)){bin.minimum=std::min(bin.minimum,std::clamp(x,-16.f,16.f));bin.maximum=std::max(bin.maximum,std::clamp(x,-16.f,16.f));}}
                }
                if((frame&131071)==0)std::this_thread::yield();
            }
            if(good && !stop.stop_requested())
            {
                auto analysis=std::make_shared<DjTempoAnalysis>(tempo.finish());
                std::lock_guard lock(d.control);if(d.path==path && d.loadSerial==loadSerial)
                {const auto oldBpm=d.bpm.load(),oldBeat=d.firstBeat.load();d.peaks.store(std::move(peaks));d.analysis.store(analysis);if(!d.restoredSettings){if(!d.bpmOverride)d.bpm=analysis->bpm;if(!d.manualGrid)d.firstBeat=analysis->firstBeatSeconds;}if(oldBpm!=d.bpm.load() || oldBeat!=d.firstBeat.load())++dataRevision;++revision;d.loopSyncPeriod=d.loop.enabled && d.bpm.load()>0?std::min(1.,(d.loop.outSeconds-d.loop.inSeconds)*d.bpm.load()/60):1.;}
            }
            d.waveformBusy=false;
        }
    }
};

DjEngine::DjEngine():impl_(std::make_unique<Impl>())
{
    for(unsigned i=0;i<2;++i){impl_->decks[i].worker=std::jthread([this,i](std::stop_token s){impl_->run(i,s);});impl_->decks[i].waveform=std::jthread([this,i](std::stop_token s){impl_->analyze(i,s);});}
    impl_->storageWorker=std::jthread([this](std::stop_token s){impl_->store(s);});
}
DjEngine::~DjEngine(){shutdown();}
void DjEngine::shutdown()
{
    if(impl_->stopped.exchange(true))return;impl_->active=false;
    for(auto& d:impl_->decks){d.worker.request_stop();d.waveform.request_stop();}
    for(auto& d:impl_->decks){if(d.worker.joinable())d.worker.join();if(d.waveform.joinable())d.waveform.join();}
    impl_->storageWorker.request_stop();if(impl_->storageWorker.joinable())impl_->storageWorker.join();
    impl_->recorder.waitUntilFinished();
    impl_->effects.shutdown();
    try{impl_->flush();}catch(...){impl_->storageError=true;}
}
void DjEngine::prepare(double rate)
{
    if(!bounded(rate,1,384000))return;
    if(impl_->outputRate.exchange(rate)==rate)return;
    impl_->effects.prepare(rate);
    impl_->recorder.stop(RecordingError::inputLost);
    for(auto& d:impl_->decks){std::lock_guard lock(d.control);d.requestedSeconds=d.position.load();d.generation.fetch_add(1,std::memory_order_release);}
}
void DjEngine::setActive(bool value){if(!value){impl_->cancelFade();for(auto& d:impl_->decks){d.playing=false;d.meters.requestReset();}impl_->recorder.stop();}if(impl_->active.exchange(value)!=value)++impl_->revision;}
bool DjEngine::active() const noexcept{return impl_->active.load(std::memory_order_relaxed);}
bool DjEngine::setStorageDirectory(const std::filesystem::path& directory)
{
    if(impl_->stopped.load())return false;for(auto& d:impl_->decks)if(d.phase.load()!=DjDeckPhase::empty)return false;
    std::lock_guard lock(impl_->storageControl);impl_->storageDirectory=directory;return true;
}
bool DjEngine::flushTrackSettings(){try{return impl_->flush();}catch(...){impl_->storageError=true;return false;}}
void DjEngine::setDeviceOutputs(unsigned count,bool running) noexcept
{
    count=std::min(32u,count);const auto state=(running && count?256u:0u)|count;
    if(impl_->deviceOutputs.exchange(state,std::memory_order_acq_rel)!=state)++impl_->revision;
    if(!(state&256u))
    {
        impl_->cancelFade();
        for(auto& d:impl_->decks){d.playing=false;d.peakL=0;d.peakR=0;}
        impl_->peakL=0;impl_->peakR=0;impl_->headphonePeakL=0;impl_->headphonePeakR=0;impl_->recorder.stop(RecordingError::inputLost);
    }
}
DjStatus::Routing DjEngine::routing() const noexcept
{
    DjStatus::Routing r;const auto device=impl_->deviceOutputs.load(std::memory_order_acquire),routes=impl_->outputRouting.load(std::memory_order_acquire);
    r.outputChannels=device&255u;r.deviceReady=(device&256u)!=0;r.masterPair=routes&255u;r.cuePair=(routes>>8)&255u;
    r.masterFallback=r.masterPair*2+1>=r.outputChannels;r.actualMasterPair=r.masterFallback?0:r.masterPair;
    r.cueAvailable=r.deviceReady && r.outputChannels>=4 && r.cuePair*2+1<r.outputChannels && r.cuePair!=r.actualMasterPair;
    return r;
}
bool DjEngine::setOutputRouting(unsigned master,unsigned cue,bool allowUnavailable)
{
    if(master>15 || cue>15 || master==cue)return false;const auto current=routing();
    if(!allowUnavailable && (!current.deviceReady || master*2+1>=current.outputChannels || cue*2+1>=current.outputChannels))return false;
    impl_->outputRouting.store(master|(cue<<8),std::memory_order_release);impl_->manualChange();return true;
}
bool DjEngine::setHeadphoneCue(unsigned index,bool enabled,bool allowUnavailable)
{if(index>=2 || (enabled && !allowUnavailable && !routing().cueAvailable))return false;impl_->headphoneCue[index]=enabled;impl_->manualChange();return true;}
bool DjEngine::setHeadphoneVolume(double value)
{if(!bounded(value,0,1.5))return false;impl_->headphoneVolume=value;impl_->manualChange();return true;}
bool DjEngine::startRecording(const std::filesystem::path& path,std::function<bool(const std::filesystem::path&)> sourceAllowed)
{
    if(!active() || !routing().deviceReady || !impl_->effects.ready() || path.empty() || impl_->stopped.load() || diagnostics::isRealtimeThread())return false;
    auto extension=path.extension().wstring();std::transform(extension.begin(),extension.end(),extension.begin(),[](wchar_t c){return std::towlower(c);});
    std::error_code ec;if(extension!=L".wav" || std::filesystem::exists(path,ec) || ec)return false;
    if(!impl_->recorder.start(path,impl_->outputRate.load(),0,2))return false;impl_->recordPath=path;impl_->recordingSourceAllowed=std::move(sourceAllowed);++impl_->revision;return true;
}
void DjEngine::stopRecording() noexcept{impl_->recorder.stop();impl_->recordingSourceAllowed={};++impl_->revision;}
AudioCaptureStatus DjEngine::recordingStatus() const noexcept{return impl_->recorder.status();}
std::filesystem::path DjEngine::recordingPath() const{return impl_->recordPath;}
void DjEngine::waitForRecording(){impl_->recorder.waitUntilFinished();}
void DjEngine::setPluginFactory(std::shared_ptr<PluginFactory> factory){impl_->effects.setFactory(std::move(factory));}
bool DjEngine::setEffects(unsigned deck,std::vector<DjEffectSlot> slots)
{
    if(impl_->decks[0].playing.load() || impl_->decks[1].playing.load())return false;
    if(!impl_->effects.replace(deck,std::move(slots)))return false;impl_->manualChange();return true;
}
bool DjEngine::setEffectParameter(unsigned deck,std::uint64_t id,const std::string& parameter,double value)
{if(!impl_->effects.setParameter(deck,id,parameter,value))return false;impl_->manualChange();return true;}
bool DjEngine::setEffectBypassed(unsigned deck,std::uint64_t id,bool bypassed)
{if(!impl_->effects.setBypassed(deck,id,bypassed))return false;impl_->manualChange();return true;}
DjEffects& DjEngine::effects() noexcept{return impl_->effects;}
std::uint64_t DjEngine::dataRevision() const noexcept{return impl_->dataRevision.load();}
void DjEngine::settingsChanged() noexcept{impl_->change();}
bool DjEngine::captureSession(DjSessionData& output,std::string& error)
{
    for(const auto& d:impl_->decks)if(d.playing.load()){error="dj_session_pause_required";return false;}
    DjSessionData s;const auto current=status();s.automixHeadroom=current.fade.headroom;s.crossfader=current.crossfader;s.masterVolume=current.masterVolume;s.curve=current.curve;s.tempoMaster=current.tempoMaster;s.masterPair=current.routing.masterPair;s.cuePair=current.routing.cuePair;s.headphoneCue=current.headphoneCue;s.headphoneVolume=current.headphoneVolume;
    for(unsigned n=0;n<2;++n)
    {
        const auto& d=current.decks[n];auto& target=s.decks[n];target.path=d.sourcePath;target.position=d.positionSeconds;target.speed=d.speed;target.bpm=d.bpm;target.firstBeat=d.firstBeatSeconds;target.manualBpm=d.manualBpm;target.manualGrid=d.manualGrid;target.quantize=d.quantize;target.tempoMode=d.tempoMode;target.syncMaster=d.syncMaster;target.cues=d.hotCues;target.loop=d.loop;target.gain=d.gain;target.volume=d.volume;for(unsigned b=0;b<3;++b)target.eq[b]=d.eq[b];
    }
    const auto midi=midiCrossfader();s.midiChannel=unsigned(midi[0]);s.midiController=midi[1];s.midiReversed=midi[2]!=0;
    if(!impl_->effects.captureStates(s.effects,error) || !validateDjSession(s,error))return false;output=std::move(s);return true;
}
bool DjEngine::restoreSession(const DjSessionData& s,std::string& error)
{
    if(!validateDjSession(s,error))return false;
    if(impl_->stopped.load()){error="dj_session_stopped";return false;}
    for(const auto& d:impl_->decks)if(d.playing.load()){error="dj_session_pause_required";return false;}
    const auto phase=recordingStatus().phase;if(phase!=RecordingPhase::idle && phase!=RecordingPhase::complete){error="dj_session_recording";return false;}
    if(!flushTrackSettings()){error="dj_session_cache";return false;}
    if(!impl_->effects.replace(0,s.effects[0]) || !impl_->effects.replace(1,s.effects[1])){error="dj_session_effects";return false;}
    std::scoped_lock lock(impl_->decks[0].control,impl_->decks[1].control);
    impl_->fadeHeadroom=s.automixHeadroom;impl_->cross=s.crossfader;impl_->fadeOwnsCross=false;impl_->master=s.masterVolume;impl_->curve=s.curve;impl_->tempoMaster=s.tempoMaster;impl_->outputRouting=s.masterPair|(s.cuePair<<8);impl_->headphoneVolume=s.headphoneVolume;
    impl_->midiMapping=s.midiController<0?0u:1u|(unsigned(s.midiController)<<1)|(s.midiChannel<<8)|(unsigned(s.midiReversed)<<13);
    for(unsigned n=0;n<2;++n)
    {
        const auto& from=s.decks[n];auto& d=impl_->decks[n];impl_->headphoneCue[n]=s.headphoneCue[n];
        d.externalAccess=model::DirectoryAccess::current();d.path=from.path;++d.loadSerial;d.requestedSeconds=from.position;d.position=from.position;d.playing=false;d.ended=false;d.phase=from.path.empty()?DjDeckPhase::empty:DjDeckPhase::loading;d.error.clear();d.track.store({});d.peaks.store({});d.analysis.store({});
        d.hotCues=from.cues;d.loop=from.loop;d.bpmOverride=from.manualBpm?from.bpm:0;d.bpm=from.bpm;d.firstBeat=from.firstBeat;d.manualGrid=from.manualGrid;d.quantize=from.quantize;d.analysisSerial=1;d.requestedSpeed=from.speed;d.speed=from.speed;d.tempoMode=from.tempoMode;d.syncMaster=from.syncMaster;d.syncAcquiring=false;d.restoredSettings=true;d.loopSyncPeriod=from.loop.enabled && from.bpm>0?std::min(1.,(from.loop.outSeconds-from.loop.inSeconds)*from.bpm/60):1.;d.gain=float(from.gain);d.volume=float(from.volume);for(unsigned b=0;b<3;++b)d.eq[b]=float(from.eq[b]);d.edits={};
    }
    for(auto& d:impl_->decks)d.generation.fetch_add(1,std::memory_order_release);impl_->manualChange();error.clear();return true;
}
bool DjEngine::load(unsigned index,const std::filesystem::path& path,bool backgroundSave)
{
    if(index>=2 || path.empty() || impl_->stopped.load())return false;
    impl_->checkRecordingSource(path);
    if(backgroundSave?!impl_->stageForLoad():!flushTrackSettings())return false;
    auto& d=impl_->decks[index];std::lock_guard lock(d.control);
    d.externalAccess=model::DirectoryAccess::current();d.path=path;++d.loadSerial;d.requestedSeconds=0;d.position=0;d.playing=false;d.ended=false;d.phase=DjDeckPhase::loading;d.error.clear();d.track.store({});d.peaks.store({});d.analysis.store({});
    d.hotCues={};d.loop={};d.loopSyncPeriod=1;d.bpmOverride=0;d.bpm=0;d.firstBeat=0;d.manualGrid=false;d.quantize=true;d.analysisSerial=1;d.requestedSpeed=1;d.speed=1;d.syncMaster=-1;d.syncAcquiring=false;
    d.edits={};
    d.restoredSettings=false;
    for(auto& other:impl_->decks)if(other.syncMaster.load()==int(index))other.syncMaster=-1;
    d.generation.fetch_add(1,std::memory_order_release);impl_->manualChange();return true;
}
bool DjEngine::play(unsigned index,bool value)
{
    if(index>=2 || impl_->stopped.load())return false;auto& d=impl_->decks[index];
    if(value && (d.phase.load()!=DjDeckPhase::ready || !active() || !impl_->effects.ready()))return false;
    if(value && d.ended.load())if(!seek(index,0))return false;
    impl_->cancelFade();d.playing=value;++impl_->revision;return true;
}
bool DjEngine::relink(unsigned index,const std::filesystem::path& path)
{
    if(index>=2 || !path.is_absolute() || impl_->stopped.load())return false;auto& d=impl_->decks[index];if(d.phase.load()!=DjDeckPhase::failed)return false;impl_->checkRecordingSource(path);std::lock_guard lock(d.control);if(d.phase.load()!=DjDeckPhase::failed)return false;
    d.externalAccess=model::DirectoryAccess::current();d.path=path;++d.loadSerial;d.phase=DjDeckPhase::loading;d.error.clear();d.track.store({});d.peaks.store({});d.analysis.store({});d.playing=false;d.ended=false;d.analysisSerial=1;d.generation.fetch_add(1,std::memory_order_release);impl_->manualChange();return true;
}
bool DjEngine::cue(unsigned index)
{
    if(index>=2 || impl_->stopped.load())return false;auto& d=impl_->decks[index];
    std::lock_guard lock(d.control);if(d.phase.load()!=DjDeckPhase::ready || !d.track.load())return false;
    d.playing=false;d.loop.enabled=false;d.loopSyncPeriod=1;d.requestedSeconds=0;d.position=0;d.ended=false;
    d.generation.fetch_add(1,std::memory_order_release);d.edits.loop=impl_->manualChange();return true;
}
bool DjEngine::seek(unsigned index,double seconds)
{
    if(index>=2 || !std::isfinite(seconds))return false;auto& d=impl_->decks[index];const auto track=d.track.load();
    if(d.phase.load()!=DjDeckPhase::ready || !track || seconds<0 || seconds>track->duration)return false;
    seconds=std::round(seconds*track->sampleRate)/track->sampleRate;
    std::lock_guard lock(d.control);
    if(d.loop.enabled && (seconds<d.loop.inSeconds || seconds>=d.loop.outSeconds)){d.loop.enabled=false;d.loopSyncPeriod=1;d.edits.loop=impl_->revision.load()+1;}
    d.requestedSeconds=seconds;d.position=seconds;d.ended=false;d.generation.fetch_add(1,std::memory_order_release);impl_->manualChange();return true;
}
bool DjEngine::setSpeed(unsigned index,double value)
{
    if(index>=2 || !bounded(value,.5,2))return false;auto& d=impl_->decks[index];std::lock_guard lock(d.control);
    if(d.tempoMode.load()==DjTempoMode::preservePitch && !bounded(value,.75,1.5))return false;
    d.requestedSpeed=value;d.speed=value;d.syncMaster=-1;d.syncAcquiring=false;
    if(!d.playing.load()){d.requestedSeconds=d.position.load();d.generation.fetch_add(1,std::memory_order_release);}
    impl_->manualChange();return true;
}
bool DjEngine::setTempoMode(unsigned index,DjTempoMode mode)
{
    if(index>=2 || (mode!=DjTempoMode::varispeed && mode!=DjTempoMode::preservePitch))return false;
    auto& d=impl_->decks[index];std::lock_guard lock(d.control);
    if(mode==DjTempoMode::preservePitch && (!bounded(d.speed.load(),.75,1.5) || !bounded(impl_->outputRate.load(),8000,192000)))return false;
    d.tempoMode=mode;if(!d.playing.load()){d.requestedSeconds=d.position.load();d.generation.fetch_add(1,std::memory_order_release);}
    impl_->manualChange();return true;
}
bool DjEngine::setBpm(unsigned index,double bpm)
{
    if(index>=2 || !bounded(bpm,20,400))return false;auto& d=impl_->decks[index];std::lock_guard lock(d.control);
    d.bpmOverride=bpm;d.bpm=bpm;d.loopSyncPeriod=d.loop.enabled?std::min(1.,(d.loop.outSeconds-d.loop.inSeconds)*bpm/60):1.;d.edits.bpm=impl_->manualChange();return true;
}
bool DjEngine::setFirstBeat(unsigned index,double seconds)
{
    if(index>=2 || !std::isfinite(seconds))return false;auto& d=impl_->decks[index];const auto track=d.track.load();
    if(!track || seconds< -60 || seconds>track->duration)return false;
    std::lock_guard lock(d.control);d.firstBeat=seconds;d.manualGrid=true;d.edits.grid=impl_->manualChange();return true;
}
bool DjEngine::setQuantize(unsigned index,bool value)
{if(index>=2)return false;auto& d=impl_->decks[index];std::lock_guard lock(d.control);d.quantize=value;d.edits.quantize=impl_->manualChange();return true;}
bool DjEngine::analyzeBpm(unsigned index)
{if(index>=2 || !impl_->decks[index].track.load())return false;auto& d=impl_->decks[index];std::lock_guard lock(d.control);d.restoredSettings=false;++d.analysisSerial;impl_->manualChange();return true;}
bool DjEngine::setHotCue(unsigned index,unsigned slot,double seconds,const std::string& name,std::uint32_t colour)
{
    if(index>=2 || slot>=8 || !std::isfinite(seconds) || name.size()>256 || name.find('\0')!=std::string::npos)return false;
    auto& d=impl_->decks[index];const auto track=d.track.load();if(!track || seconds<0 || seconds>track->duration)return false;
    std::lock_guard lock(d.control);const double bpm=d.bpm.load(),origin=d.firstBeat.load();
    if(d.quantize.load() && bpm>0)seconds=origin+std::round((seconds-origin)*bpm/60)*60/bpm;
    seconds=std::clamp(std::round(seconds*track->sampleRate)/track->sampleRate,0.,track->duration);
    d.hotCues[slot]={true,seconds,name,colour};d.edits.cues[slot]=impl_->manualChange();return true;
}
bool DjEngine::clearHotCue(unsigned index,unsigned slot)
{if(index>=2 || slot>=8)return false;auto& d=impl_->decks[index];std::lock_guard lock(d.control);d.hotCues[slot]={};d.edits.cues[slot]=impl_->manualChange();return true;}
bool DjEngine::renameHotCue(unsigned index,unsigned slot,const std::string& name)
{if(index>=2 || slot>=8 || name.size()>256 || name.find('\0')!=std::string::npos)return false;auto& d=impl_->decks[index];std::lock_guard lock(d.control);if(!d.hotCues[slot].set)return false;d.hotCues[slot].name=name;d.edits.cues[slot]=impl_->manualChange();return true;}
bool DjEngine::colourHotCue(unsigned index,unsigned slot,std::uint32_t colour)
{if(index>=2 || slot>=8)return false;auto& d=impl_->decks[index];std::lock_guard lock(d.control);if(!d.hotCues[slot].set)return false;d.hotCues[slot].colour=colour;d.edits.cues[slot]=impl_->manualChange();return true;}
bool DjEngine::triggerHotCue(unsigned index,unsigned slot)
{
    if(index>=2 || slot>=8 || !active() || !impl_->effects.ready() || impl_->stopped.load())return false;auto& d=impl_->decks[index];
    std::lock_guard lock(d.control);if(!d.hotCues[slot].set || d.phase.load()!=DjDeckPhase::ready || !d.track.load())return false;
    d.loop.enabled=false;d.loopSyncPeriod=1;d.requestedSeconds=d.hotCues[slot].seconds;d.position=d.requestedSeconds;
    d.ended=false;d.playing=true;d.generation.fetch_add(1,std::memory_order_release);d.edits.loop=impl_->manualChange();return true;
}
bool DjEngine::setLoop(unsigned index,double first,double last,bool enabled)
{
    if(index>=2 || !std::isfinite(first) || !std::isfinite(last))return false;auto& d=impl_->decks[index];const auto track=d.track.load();
    if(!track || first<0 || last>track->duration || last-first<64./track->sampleRate)return false;
    std::lock_guard lock(d.control);
    if(d.quantize.load() && d.bpm.load()>0)
    {const auto origin=d.firstBeat.load(),unit=15/d.bpm.load();first=origin+std::round((first-origin)/unit)*unit;last=origin+std::round((last-origin)/unit)*unit;}
    first=std::round(first*track->sampleRate)/track->sampleRate;last=std::round(last*track->sampleRate)/track->sampleRate;
    if(first<0 || last>track->duration || last-first<64./track->sampleRate)return false;
    d.loop={enabled,first,last};d.loopSyncPeriod=enabled && d.bpm.load()>0?std::min(1.,(last-first)*d.bpm.load()/60):1.;d.edits.loop=impl_->manualChange();return true;
}
bool DjEngine::setLoopEnabled(unsigned index,bool enabled)
{
    if(index>=2)return false;auto& d=impl_->decks[index];std::lock_guard lock(d.control);
    if(enabled && d.loop.outSeconds<=d.loop.inSeconds)return false;d.loop.enabled=enabled;d.loopSyncPeriod=enabled && d.bpm.load()>0?std::min(1.,(d.loop.outSeconds-d.loop.inSeconds)*d.bpm.load()/60):1.;d.edits.loop=impl_->manualChange();return true;
}
bool DjEngine::setLoopIn(unsigned index,double seconds)
{
    if(index>=2 || !std::isfinite(seconds))return false;auto& d=impl_->decks[index];const auto track=d.track.load();
    if(!track || seconds<0 || seconds>=track->duration)return false;std::lock_guard lock(d.control);
    if(d.quantize.load() && d.bpm.load()>0){const auto step=15/d.bpm.load(),origin=d.firstBeat.load();seconds=origin+std::round((seconds-origin)/step)*step;}
    seconds=std::round(seconds*track->sampleRate)/track->sampleRate;if(seconds<0 || seconds>=track->duration)return false;
    d.loop.inSeconds=seconds;d.loop.enabled=false;d.loopSyncPeriod=1;d.edits.loop=impl_->manualChange();return true;
}
bool DjEngine::setLoopOut(unsigned index,double seconds)
{if(index>=2)return false;const auto s=status().decks[index];return setLoop(index,s.loop.inSeconds,seconds,true);}
bool DjEngine::setLoopBeats(unsigned index,double beats)
{
    if(index>=2 || !bounded(beats,.25,32))return false;const auto s=status().decks[index];if(!s.track || s.bpm<=0)return false;
    const auto begin=std::max(0.,s.quantize?s.firstBeatSeconds+std::floor((s.positionSeconds-s.firstBeatSeconds)*s.bpm/60)*60/s.bpm:s.positionSeconds);
    return setLoop(index,begin,begin+beats*60/s.bpm,true);
}
bool DjEngine::scaleLoop(unsigned index,double factor)
{
    if(index>=2 || (factor!=.5 && factor!=2))return false;const auto s=status().decks[index];
    if(s.loop.outSeconds<=s.loop.inSeconds)return false;
    const auto length=(s.loop.outSeconds-s.loop.inSeconds)*factor;
    if(s.bpm>0 && (length*s.bpm/60<.25-1e-6 || length*s.bpm/60>32+1e-6))return false;
    return setLoop(index,s.loop.inSeconds,s.loop.inSeconds+length,s.loop.enabled);
}
bool DjEngine::setSync(unsigned slave,unsigned master,bool enabled)
{
    if(slave>=2 || (enabled && (master>=2 || slave==master)))return false;auto& d=impl_->decks[slave];const auto s=status();
    if(!enabled)
    {
        std::lock_guard lock(d.control);d.requestedSpeed=d.speed.load();d.syncMaster=-1;d.syncAcquiring=false;impl_->manualChange();return true;
    }
    if(s.decks[master].syncMaster==int(slave) || s.decks[slave].bpm<=0 || s.decks[master].bpm<=0)return false;
    const double ratio=s.decks[master].bpm*s.decks[master].speed/s.decks[slave].bpm;
    if(!bounded(ratio,d.tempoMode.load()==DjTempoMode::preservePitch?.75:.5,d.tempoMode.load()==DjTempoMode::preservePitch?1.5:2))return false;
    const auto masterBeat=(s.decks[master].positionSeconds-s.decks[master].firstBeatSeconds)*s.decks[master].bpm/60;
    const auto slaveBeat=(s.decks[slave].positionSeconds-s.decks[slave].firstBeatSeconds)*s.decks[slave].bpm/60;
    const double target=s.decks[slave].firstBeatSeconds+(std::round(slaveBeat-(masterBeat-std::floor(masterBeat)))+(masterBeat-std::floor(masterBeat)))*60/s.decks[slave].bpm;
    if(s.decks[slave].phase!=DjDeckPhase::ready || !s.decks[slave].track || s.decks[master].phase!=DjDeckPhase::ready)return false;
    {std::lock_guard lock(d.control);d.requestedSeconds=std::clamp(target,0.,s.decks[slave].track->duration);d.position=d.requestedSeconds;d.ended=false;d.requestedSpeed=ratio;d.speed=ratio;d.syncMaster=int(master);d.syncAcquiring=true;d.generation.fetch_add(1,std::memory_order_release);}
    impl_->tempoMaster=master;
    impl_->manualChange();return true;
}
bool DjEngine::setTempoMaster(unsigned master)
{
    if(master>=2)return false;const auto s=status();const bool follow=s.decks[0].syncMaster>=0 || s.decks[1].syncMaster>=0;
    if(follow)
    {
        const auto& m=s.decks[master];const auto& slave=s.decks[1-master];
        if(m.phase!=DjDeckPhase::ready || slave.phase!=DjDeckPhase::ready || m.bpm<=0 || slave.bpm<=0)return false;
        if(!bounded(m.bpm*m.speed/slave.bpm,slave.tempoMode==DjTempoMode::preservePitch?.75:.5,slave.tempoMode==DjTempoMode::preservePitch?1.5:2))return false;
    }
    for(unsigned i=0;i<2;++i)if(s.decks[i].syncMaster>=0)setSync(i,0,false);
    impl_->tempoMaster=master;impl_->manualChange();
    return !follow || setSync(1-master,master,true);
}
bool DjEngine::setGain(unsigned i,double v){if(i>=2 || !bounded(v,0,4))return false;impl_->decks[i].gain=float(v);impl_->manualChange();return true;}
bool DjEngine::setVolume(unsigned i,double v){if(i>=2 || !bounded(v,0,1))return false;impl_->decks[i].volume=float(v);impl_->manualChange();return true;}
bool DjEngine::setEq(unsigned i,unsigned band,double v){if(i>=2 || band>=3 || !bounded(v,0,4))return false;impl_->decks[i].eq[band]=float(v);impl_->manualChange();return true;}
bool DjEngine::setCrossfader(double v){if(!bounded(v,0,1))return false;impl_->manualChange();impl_->cross=v;impl_->fadeOwnsCross=false;return true;}
bool DjEngine::scheduleCrossfade(unsigned outgoing,double source,double seconds,double from,double to)
{
    if(outgoing>=2 || !bounded(source,0,86400) || !bounded(seconds,.001,120) || !bounded(from,0,1) || !bounded(to,0,1))return false;
    const auto state=status();if(!state.active || (!state.decks[outgoing].playing && state.decks[outgoing].phase!=DjDeckPhase::failed && !state.decks[outgoing].ended) || state.decks[1-outgoing].phase!=DjDeckPhase::ready || state.decks[1-outgoing].bufferedFrames<1024)return false;
    auto& p=*impl_;p.fadeScheduled=false;++p.fadeSequence;p.fadeOutgoing=outgoing;p.fadeSource=source;p.fadeSeconds=seconds;p.fadeFrom=from;p.fadeTo=to;p.fadeProgress=0;p.fadeComplete=false;p.fadeRunning=false;p.fadeCross=from;p.fadeOwnsCross=true;++p.fadeSequence;p.fadeHeadroom=true;p.fadeScheduled=true;return true;
}
void DjEngine::cancelCrossfade() noexcept{impl_->cancelFade();}
std::uint64_t DjEngine::manualControlSerial() const noexcept{return impl_->manualSerial.load();}
bool DjEngine::setMasterVolume(double v){if(!bounded(v,0,1.5))return false;impl_->master=v;impl_->manualChange();return true;}
bool DjEngine::setCurve(DjCurve v){if(v!=DjCurve::linear && v!=DjCurve::equalPower)return false;impl_->curve=v;impl_->manualChange();return true;}
bool DjEngine::setMidiCrossfader(unsigned channel,int controller,bool reversed)
{if(channel>16 || controller< -1 || controller>127)return false;impl_->midiMapping.store(controller<0?0u:1u|(unsigned(controller)<<1)|(channel<<8)|(unsigned(reversed)<<13),std::memory_order_release);impl_->manualChange();return true;}
std::array<int,3> DjEngine::midiCrossfader() const noexcept
{const auto map=impl_->midiMapping.load(std::memory_order_acquire);return {int((map>>8)&31),map&1?int((map>>1)&127):-1,int((map>>13)&1)};}
bool DjEngine::handleMidiCc(unsigned channel,unsigned controller,unsigned value) noexcept
{const auto map=impl_->midiMapping.load(std::memory_order_acquire);if(!active() || !(map&1) || channel<1 || channel>16 || controller>127 || value>127 || ((map>>1)&127)!=controller || (((map>>8)&31) && ((map>>8)&31)!=channel))return false;impl_->manualChange();impl_->cross=(map&(1u<<13)?127-value:value)/127.;impl_->fadeOwnsCross=false;return true;}
DjStatus DjEngine::status() const
{
    DjStatus s;s.fade={impl_->fadeScheduled.load(),impl_->fadeRunning.load(),impl_->fadeComplete.load(),impl_->fadeHeadroom.load(),impl_->fadeProgress.load(),impl_->fadeSequence.load()};s.active=active();s.storageError=impl_->storageError.load();s.crossfader=impl_->crossTarget();s.masterVolume=impl_->master.load();s.curve=impl_->curve.load();s.peakLeft=impl_->peakL.load();s.peakRight=impl_->peakR.load();s.revision=impl_->revision.load();s.tempoMaster=impl_->tempoMaster.load();
    s.routing=routing();s.headphoneVolume=impl_->headphoneVolume.load();s.headphonePeakLeft=impl_->headphonePeakL.load();s.headphonePeakRight=impl_->headphonePeakR.load();s.recording=recordingStatus();s.recordingPath=impl_->recordPath;
    for(unsigned i=0;i<2;++i)s.headphoneCue[i]=impl_->headphoneCue[i].load();
    for(unsigned i=0;i<2;++i)
    {
        const auto& d=impl_->decks[i];auto& target=s.decks[i];std::lock_guard lock(d.control);
        target.phase=d.phase.load();target.track=d.track.load();target.peaks=d.peaks.load();target.playing=d.playing.load();target.ended=d.ended.load();target.waveformBusy=d.waveformBusy.load();
        target.positionSeconds=d.position.load();target.speed=d.speed.load();target.gain=d.gain.load();target.volume=d.volume.load();target.peakLeft=d.peakL.load();target.peakRight=d.peakR.load();target.meters=s.active?d.meters.snapshot():DjMeterStatus{};
        target.analysis=d.analysis.load();target.bpm=d.bpm.load();target.firstBeatSeconds=d.firstBeat.load();target.actualSpeed=d.actualSpeed.load();target.manualBpm=d.bpmOverride>0;target.manualGrid=d.manualGrid;target.sourcePath=d.path;target.quantize=d.quantize.load();target.tempoMode=d.tempoMode.load();target.syncMaster=d.syncMaster.load();target.syncAcquiring=d.syncAcquiring.load();target.hotCues=d.hotCues;target.loop=d.loop;
        target.sourceEof=d.finishedGeneration.load()==d.generation.load();target.preparing=d.preparing.load();
        for(unsigned b=0;b<3;++b)target.eq[b]=d.eq[b].load();target.underruns=d.underruns.load();target.generation=d.generation.load();target.decodedFrames=d.decoded.load();
        const auto read=std::max(d.consumed.load(),d.productionBegin.load()),written=d.produced.load();target.bufferedFrames=d.productionGeneration.load()==target.generation && written>=read?written-read:0;target.error=d.error;
    }
    return s;
}
bool DjEngine::waitForBuffered(unsigned i,unsigned frames,unsigned timeout) const
{
    if(i>=2 || diagnostics::isRealtimeThread())return false;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeout);
    do
    {
        auto& d=impl_->decks[i];
        if(!d.frameReader.test_and_set(std::memory_order_acquire))
        {
            struct Release{std::atomic_flag& flag;~Release(){flag.clear(std::memory_order_release);}} release{d.frameReader};
            // Paused/offline callers may have no device callback to discard
            // obsolete samples. Retain every frame of the requested generation.
            Frame next;const auto generation=d.generation.load();
            for(unsigned n=0;n<bufferFrames && d.frames.peek(next) && next.generation!=generation;++n){d.frames.pop(next);d.consumed.fetch_add(1,std::memory_order_relaxed);}
        }
        const auto s=status().decks[i];if(s.phase==DjDeckPhase::failed)return false;if(s.phase==DjDeckPhase::ready && s.bufferedFrames>=frames)return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }while(std::chrono::steady_clock::now()<deadline);return false;
}
std::array<double,2> DjEngine::crossfaderGains(double value,DjCurve curve) noexcept
{
    const auto x=std::clamp(std::isfinite(value)?value:.5,0.0,1.0);
    if(curve==DjCurve::linear)return {1-x,x};
    if(x==0)return {1,0};if(x==1)return {0,1};return {std::cos(x*std::numbers::pi*.5),std::sin(x*std::numbers::pi*.5)};
}
bool DjEngine::resetDeckMeters(unsigned deck) noexcept
{if(deck>=2)return false;impl_->decks[deck].meters.requestReset();return true;}
void DjEngine::render(float* left,float* right,int frames,double rate,float* cueLeft,float* cueRight) noexcept
{
    if(!left || !right || frames<=0 || !bounded(rate,1,384000))return;
    auto& p=*impl_;
    p.effects.beginBlock(rate);const bool effectsReady=p.effects.blockReady();
    struct Readers
    {
        Impl& p;std::array<bool,2> owned{};
        explicit Readers(Impl& value):p(value){for(unsigned i=0;i<2;++i)owned[i]=!p.decks[i].frameReader.test_and_set(std::memory_order_acquire);}
        ~Readers(){for(unsigned i=0;i<2;++i)if(owned[i])p.decks[i].frameReader.clear(std::memory_order_release);}
    } readers(p);
    const double smooth=1-std::exp(-1/(rate*.005)),lo=1-std::exp(-2*std::numbers::pi*250/rate),hi=1-std::exp(-2*std::numbers::pi*4000/rate);
    std::array<double,2> deckPeakL{},deckPeakR{};double peakL=0,peakR=0,cuePeakL=0,cuePeakR=0;
    for(auto& deck:p.decks)deck.meters.beginBlock(rate);
    const bool cueOutput=cueLeft && cueRight && cueLeft!=left && cueLeft!=right && cueRight!=left && cueRight!=right && cueLeft!=cueRight && routing().cueAvailable;
    std::array<std::uint64_t,2> generations{p.decks[0].generation.load(std::memory_order_acquire),p.decks[1].generation.load(std::memory_order_acquire)};
    for(unsigned i=0;i<2;++i)
    {
        if(!readers.owned[i]){p.decks[i].syncHold=unsigned(frames);continue;}
        auto& d=p.decks[i];if(d.seenGeneration!=generations[i]){d.seenGeneration=generations[i];d.hasNext=false;d.priming=true;d.tail=d.last;d.transition=d.transitionTotal=256;d.envelope=0;d.low={};d.highLow={};d.meters.resetInAudio();}
        // Discard obsolete prepared samples, bounded by the fixed ring capacity.
        for(unsigned n=0;n<bufferFrames && !d.hasNext;++n){if(!d.frames.pop(d.next))break;d.consumed.fetch_add(1,std::memory_order_relaxed);d.hasNext=d.next.generation==generations[i];}
        const auto produced=d.produced.load(std::memory_order_acquire),consumed=d.consumed.load(std::memory_order_relaxed);
        const auto available=(produced>=consumed?produced-consumed:0)+(d.hasNext?1:0);
        // A changed source/mode has an explicit preparation state. Do not emit
        // a partial first block while its worker is still doing DSP pre-roll.
        if(d.priming && (available>=std::min(4096u,unsigned(frames)*2) || d.finishedGeneration.load(std::memory_order_acquire)==generations[i]))d.priming=false;
        d.preparing=d.priming && d.phase.load()==DjDeckPhase::ready;d.syncHold=d.priming?unsigned(frames):0;
    }
    // Bounded phase acquisition uses already prepared frames. It never decodes,
    // stretches or waits in the callback. Both decks then share the device clock.
    for(unsigned i=0;i<2;++i)
    {
        auto& d=p.decks[i];const int master=d.syncMaster.load(std::memory_order_relaxed);
        if(master<0 || master>1 || !d.playing.load() || !p.decks[unsigned(master)].playing.load()){d.syncAcquiring=false;continue;}
        if(!readers.owned[i] || !readers.owned[unsigned(master)]){d.syncHold=unsigned(frames);d.syncAcquiring=true;continue;}
        auto& m=p.decks[unsigned(master)];const double bpm=d.bpm.load(),masterBpm=m.bpm.load();
        if(bpm<=0 || masterBpm<=0)continue;
        if(m.priming || d.priming || !m.hasNext || !d.hasNext){d.syncHold=unsigned(frames);d.syncAcquiring=true;continue;}
        auto phaseError=[&]
        {
            const double a=(m.next.position-m.firstBeat.load())*masterBpm/60,b=(d.next.position-d.firstBeat.load())*bpm/60;
            const double period=std::max(1e-6,std::min(m.loopSyncPeriod.load(),d.loopSyncPeriod.load()));
            const auto error=a-b;return error-std::round(error/period)*period;
        };
        const double samplesPerBeat=rate*60/(masterBpm*std::max(.01f,m.next.speed)),tolerance=1.1/samplesPerBeat;
        auto error=phaseError();bool adjusted=false;
        if(error>tolerance)
        {
            const auto discard=unsigned(std::min(double(bufferFrames),std::round(error*samplesPerBeat)));
            for(unsigned n=0;n<discard && d.hasNext;++n){d.hasNext=d.frames.pop(d.next);if(d.hasNext){d.consumed.fetch_add(1,std::memory_order_relaxed);if(d.next.generation!=generations[i])d.hasNext=false;}}
            adjusted=discard>0;if(d.hasNext)error=phaseError();
        }
        if(!d.hasNext || error>tolerance)d.syncHold=unsigned(frames);
        else if(error< -tolerance){d.syncHold=unsigned(std::min(double(frames),std::ceil(-error*samplesPerBeat)));adjusted=true;}
        // Phase correction may consume most of the ring. Refill before
        // resuming instead of starting a block that cannot be completed.
        const auto produced=d.produced.load(std::memory_order_acquire),consumed=d.consumed.load(std::memory_order_relaxed);
        const auto available=(produced>=consumed?produced-consumed:0)+(d.hasNext?1:0);
        if(available<unsigned(frames)-d.syncHold && d.finishedGeneration.load(std::memory_order_acquire)!=generations[i])d.syncHold=unsigned(frames);
        d.syncAcquiring=d.syncHold>0;
        if(adjusted){d.tail=d.last;d.transition=d.transitionTotal=64;}
    }
    const auto fadeSequence=p.fadeSequence.load(std::memory_order_acquire);
    if(p.fadeScheduled.load() && !(fadeSequence&1) && fadeSequence!=p.fadeSeen)
    {
        const auto deck=p.fadeOutgoing.load();const auto from=p.fadeFrom.load(),to=p.fadeTo.load(),duration=p.fadeSeconds.load();
        if(p.fadeSequence.load()==fadeSequence){p.fadeSeen=fadeSequence;p.fadeDeck=deck;p.fadeStart=from;p.fadeEnd=to;p.fadeDuration=duration;p.fadeFrames=0;}
    }
    for(int n=0;n<frames;++n)
    {
        bool automation=p.fadeScheduled.load(std::memory_order_relaxed) && p.fadeSeen==p.fadeSequence.load(std::memory_order_relaxed);
        if(automation && !p.fadeRunning.load(std::memory_order_relaxed) && p.decks[p.fadeDeck].position.load()>=p.fadeSource.load())
        {p.decks[1-p.fadeDeck].playing=true;p.fadeRunning=true;}
        if(automation && p.fadeRunning.load(std::memory_order_relaxed))
        {
            auto& incoming=p.decks[1-p.fadeDeck];
            const bool ready=readers.owned[1-p.fadeDeck] && incoming.phase.load()==DjDeckPhase::ready && incoming.hasNext && incoming.next.generation==generations[1-p.fadeDeck] && !incoming.priming && !incoming.syncAcquiring.load();
            if(ready)
            {
                const double progress=std::min(1.,double(p.fadeFrames)/(rate*p.fadeDuration));const double shaped=progress*progress*(3-2*progress);
                double previous=p.fadeCross.load();if(p.fadeScheduled.load() && p.fadeCross.compare_exchange_strong(previous,p.fadeStart+(p.fadeEnd-p.fadeStart)*shaped))
                {p.fadeProgress=progress;++p.fadeFrames;if(progress>=1){p.fadeRunning=false;p.fadeScheduled=false;p.fadeComplete=true;}}
            }
        }
        p.crossSmooth+=smooth*(p.crossTarget()-p.crossSmooth);p.masterSmooth+=smooth*(p.master.load(std::memory_order_relaxed)-p.masterSmooth);
        p.headphoneSmooth+=smooth*(p.headphoneVolume.load(std::memory_order_relaxed)-p.headphoneSmooth);
        auto weights=crossfaderGains(p.crossSmooth,p.curve.load(std::memory_order_relaxed));if(!p.fadeScheduled.load(std::memory_order_relaxed) && (p.crossSmooth<1e-6 || p.crossSmooth>1-1e-6))p.fadeHeadroom=false;const bool reserved=p.fadeHeadroom.load(std::memory_order_relaxed);const double headroom=reserved?1/std::max(1.,weights[0]+weights[1]):1.;p.autoHeadroom+=smooth*(headroom-p.autoHeadroom);const double safeHeadroom=reserved?std::min(p.autoHeadroom,1/std::max(1.,weights[0]+weights[1])):p.autoHeadroom;for(auto& weight:weights)weight*=safeHeadroom;std::array<double,2> master{},cue{};
        for(unsigned i=0;i<2;++i)
        {
            auto& d=p.decks[i];std::array<double,2> value{};
            const bool wanted=readers.owned[i] && effectsReady && d.playing.load(std::memory_order_relaxed) && d.phase.load(std::memory_order_relaxed)==DjDeckPhase::ready && unsigned(n)>=d.syncHold;
            if(d.syncHold && unsigned(n)==d.syncHold)d.syncAcquiring=false;
            bool present=false;
            if(wanted && d.hasNext && d.next.generation==generations[i])
            {
                if(d.next.discontinuity){d.tail=d.last;d.transition=d.transitionTotal=64;d.envelope=1;}
                d.actualSpeed.store(d.next.speed,std::memory_order_relaxed);
                value={d.next.left,d.next.right};d.position.store(d.next.position,std::memory_order_relaxed);present=true;d.missing=false;
                d.hasNext=d.frames.pop(d.next);if(d.hasNext)d.consumed.fetch_add(1,std::memory_order_relaxed);
            }
            else if(wanted && !d.hasNext)
            {
                if(d.finishedGeneration.load(std::memory_order_acquire)==generations[i]){d.playing=false;d.ended=true;}
                else if(!d.missing){d.underruns.fetch_add(1,std::memory_order_relaxed);d.missing=true;}
                d.hasNext=d.frames.pop(d.next);if(d.hasNext)d.consumed.fetch_add(1,std::memory_order_relaxed);
            }
            if(present)d.envelope+=smooth*(1-d.envelope);
            else {if(d.envelope>0.000001 && !d.transition){d.tail=d.last;d.transition=d.transitionTotal=256;}d.envelope=0;}
            d.gainSmooth+=smooth*(d.gain.load(std::memory_order_relaxed)-d.gainSmooth);d.volumeSmooth+=smooth*(d.volume.load(std::memory_order_relaxed)-d.volumeSmooth);
            for(unsigned b=0;b<3;++b)d.eqSmooth[b]+=smooth*(d.eq[b].load(std::memory_order_relaxed)-d.eqSmooth[b]);
            for(unsigned c=0;c<2;++c)
            {
                d.low[c]+=lo*(value[c]-d.low[c]);d.highLow[c]+=hi*(value[c]-d.highLow[c]);
                value[c]=(d.low[c]*d.eqSmooth[0]+(d.highLow[c]-d.low[c])*d.eqSmooth[1]+(value[c]-d.highLow[c])*d.eqSmooth[2])*d.gainSmooth*d.envelope;
                if(d.transition){const auto old=double(d.transition)/d.transitionTotal;value[c]=value[c]*(1-old)+d.tail[c]*old;}
                value[c]=std::isfinite(value[c])?std::clamp(value[c],-64.0,64.0):0.0;d.last[c]=value[c];
            }
            if(d.transition)--d.transition;
            const double bpm=d.bpm.load()>0?d.bpm.load():120;PluginContext context;context.sampleRate=rate;context.tempo=bpm*d.actualSpeed.load();context.tick=(d.position.load()-d.firstBeat.load())*bpm*16;context.songSeconds=(d.position.load()-d.firstBeat.load())/std::max(.01,d.actualSpeed.load());context.playing=wanted;context.frame=p.renderedFrames+unsigned(n);context.revision=p.revision.load();
            float fxLeft=float(value[0]),fxRight=float(value[1]);p.effects.process(i,fxLeft,fxRight,context);value={fxLeft,fxRight};
            for(unsigned c=0;c<2;++c){value[c]=std::isfinite(value[c])?std::clamp(value[c],-64.,64.):0.;if(p.headphoneCue[i].load(std::memory_order_relaxed))cue[c]+=value[c];master[c]+=value[c]*d.volumeSmooth*weights[i];}
            deckPeakL[i]=std::max(deckPeakL[i],std::abs(value[0]));deckPeakR[i]=std::max(deckPeakR[i],std::abs(value[1]));
            d.meters.push(float(value[0]),float(value[1]));
        }
        p.effectsEnvelope+=smooth*((effectsReady?1.:0.)-p.effectsEnvelope);
        left[n]=float(master[0]*p.masterSmooth*p.effectsEnvelope);right[n]=float(master[1]*p.masterSmooth*p.effectsEnvelope);peakL=std::max(peakL,double(std::abs(left[n])));peakR=std::max(peakR,double(std::abs(right[n])));
        if(cueOutput){cueLeft[n]=float(cue[0]*p.headphoneSmooth*p.effectsEnvelope);cueRight[n]=float(cue[1]*p.headphoneSmooth*p.effectsEnvelope);cuePeakL=std::max(cuePeakL,double(std::abs(cueLeft[n])));cuePeakR=std::max(cuePeakR,double(std::abs(cueRight[n])));}
    }
    for(unsigned i=0;i<2;++i){p.decks[i].peakL=float(deckPeakL[i]);p.decks[i].peakR=float(deckPeakR[i]);p.decks[i].meters.endBlock(unsigned(frames));}
    p.peakL=float(peakL);p.peakR=float(peakR);
    p.headphonePeakL=float(cuePeakL);p.headphonePeakR=float(cuePeakR);
    p.renderedFrames+=unsigned(frames);
    if(effectsReady && p.recorder.status().phase==RecordingPhase::ready)p.recorder.activate();
    const std::array<const float*,2> mix{left,right};p.recorder.capture(mix.data(),2,frames,0,true);
}
}
