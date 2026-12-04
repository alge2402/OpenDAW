#pragma once
#include "WaveFixtures.h"
namespace arrangerqa
{
using namespace opendaw;using namespace model;using namespace control;using samplerqa::check;
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio;
    CommandService api;ObjectId track{};std::array<float,256> l{},r{};
    Fixture(const std::filesystem::path& d,engine::StreamingConfig cfg={},double rate=48000)
        :audio(std::make_unique<engine::AudioEngine>(cfg)),api(*audio,d/"plugins",d/"presets")
    {check(audio->prepare(rate),"prepare arranger device");track=send(AddTrack{TrackKind::audio,"Audio import QA"});}
    ObjectId send(const Command& c){const auto result=api.execute(c);check(result.ok(),errorMessage(result.error));return result.id;}
    ImportStatus wait(ObjectId job)
    {
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        while(std::chrono::steady_clock::now()<deadline)
        {api.pollImports();auto s=api.importStatus(job);if(s && s->phase!=ImportPhase::queued)return *s;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
        throw std::runtime_error("import timeout");
    }
    ObjectId load(const std::filesystem::path& path,Tick tick=0,ObjectId replace=0)
    {const auto status=wait(send(ImportWav{track,path,fromTicks(tick,api.snapshot().project.timeSignature),replace}));check(status.phase==ImportPhase::complete,status.message.c_str());return status.result.id;}
    AudioClip clip(ObjectId id){for(const auto& c:api.audioClips(track).items)if(c.id==id)return c;throw std::runtime_error("clip missing");}
    void ready()
    {check(audio->waitForGraph(api.snapshot().revision,std::chrono::seconds(30)),"arranger graph ready");for(int n=0;n<64 && audio->telemetry().activeRevision!=api.snapshot().revision;++n)render();check(audio->telemetry().activeRevision==api.snapshot().revision,"arranger graph adopted");}
    void render(int frames=256){realtime=true;audio->render(l.data(),r.data(),frames);realtime=false;}
    double peak(){double value=0;for(auto x:l)value=std::max(value,std::abs(double(x)));return value;}
};
inline void run(const std::string& c,const std::filesystem::path& d)
{
    if(c=="formats")
    {
        Fixture f(d);
        for(unsigned channels:{1u,2u})for(unsigned rate:{22050u,44100u,48000u,96000u})
        {
            for(const auto* ext:{".aif",".aiff",".flac"})
            {const auto path=d/(std::to_string(rate)+ext);streamingqa::encodedFixture(path,channels,24,rate,rate);auto id=f.load(path,1920);auto clip=f.clip(id);check(clip.sourceChannels==channels && clip.sourceSampleRate==rate && clip.sourceFrames==rate && clip.lengthTicks==1920,"AIFF/FLAC mono/stereo import metadata");f.send(DeleteAudioClip{id});}
            for(unsigned bits:{8u,16u,24u,32u,64u})for(bool floating:{false,true})
            {if((floating && bits<32)||(!floating && bits==64))continue;const auto path=d/"pcm.wav";samplerqa::wave(path,*samplerqa::tone(rate,channels,rate),bits,floating);const auto id=f.load(path);check(f.clip(id).lengthTicks==1920,"PCM/IEEE float natural duration");f.send(DeleteAudioClip{id});}
        }
        for(const auto* ext:{".aiff",".flac"})
        {
            const auto path=d/(std::string("complete-stream")+ext);
            streamingqa::encodedFixture(path,2,24,48000,3ull*1024*1024);
            const auto id=f.load(path);f.ready();
            const auto status=f.audio->buildStatus();check(status->audioClips.size()==1 && status->audioClips[0].streaming,"complete AIFF/FLAC arranger file uses streaming");
            f.send(Seek{0});f.send(Play{});f.render();check(f.peak()>.01,"complete AIFF/FLAC file plays directly from arranger");
            f.send(Stop{});f.render();f.send(DeleteAudioClip{id});
        }
        check(!allocations && !frees && !engine::samplerIoThreadViolations(),"AIFF/FLAC arranger RT safety");return;
    }
    if(c=="rf64" || c=="large" || c=="peaks" || c=="miss" || c=="realtime")
    {
        const auto path=d/(c=="rf64"?"large.rf64":"large.wav");
        streamingqa::sparseWave(path,c=="rf64"?(1ull<<30)+128:40ull*1024*1024,2,48000,c=="rf64");
        Fixture f(d,engine::StreamingConfig{8*1024*1024,0,c=="miss"?50u:0u});const auto id=f.load(path);f.ready();
        const auto info=f.audio->buildStatus()->audioClips;check(info.size()==1 && info[0].streaming && info[0].error.empty(),"large imported clip streams");
        check(f.audio->samplerStreamingStats().cacheBytes<=8*1024*1024,"bounded common stream cache");
        ProjectSaveSnapshot save;check(f.api.prepareProjectSave(save).ok(),"large project snapshot");engine::AssetCache cache;cache.streaming=f.audio->streamingCache();auto graph=engine::buildRenderGraph(*save.project,1,cache);
        check(graph.graph && graph.graph->audio[0].audio->samples.empty(),"no complete PCM for long arranger clips");
        check(info[0].peaks[1][1]>.09f,"peak hierarchy has source waveform");
        if(c=="peaks")
        {for(std::size_t n=1;n<512;++n)check(info[0].peaks[n][0]<=info[0].peaks[n*2][0] && info[0].peaks[n][1]>=info[0].peaks[n*2+1][1],"precomputed zoom levels enclose children");return;}
        f.send(Play{});f.render();check(f.peak()>.01,"streamed arranger audio audible");
        if(c=="miss")
        {f.send(Seek{19200});const auto before=f.audio->samplerStreamingStats().underruns;f.render();check(f.peak()==0 && f.audio->samplerStreamingStats().underruns>before,"cold seek emits silence and reports underflow");check(f.audio->isPlaying(),"cache miss preserves transport");}
        if(c=="realtime")
        {
            // Pace against the device clock to let the worker prefetch normally.
            std::array<double,400> times{};for(auto& us:times){const auto start=std::chrono::steady_clock::now();f.render();us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();std::this_thread::sleep_until(start+std::chrono::microseconds(5333));}
            std::sort(times.begin(),times.end());const auto p99=times[396];const auto max=times.back();
            std::uint64_t workingSet{};
#if defined(_WIN32)
            PROCESS_MEMORY_COUNTERS memory{};GetProcessMemoryInfo(GetCurrentProcess(),&memory,sizeof(memory));workingSet=memory.WorkingSetSize;
#endif
            const auto stats=f.audio->samplerStreamingStats();
            std::cout<<"ARRANGER_RT p99_us="<<p99<<" max_us="<<max<<" cache_bytes="<<stats.cacheBytes<<" resident_bytes="<<stats.residentBytes<<" underruns="<<stats.underruns<<" working_set="<<workingSet<<" allocations="<<allocations<<" frees="<<frees<<" file_io="<<engine::samplerIoThreadViolations()<<'\n';
            check(p99<256e6/48000,"arranger p99 exceeds software audio budget");
            check(stats.underruns==0,"normal paced streaming must sustain read-ahead across interpolation page swaps");
        }
        check(!allocations && !frees && !engine::samplerIoThreadViolations(),"streamed arranger RT allocation/free/I/O violation");return;
    }
    const auto path=d/"source.wav";auto samples=samplerqa::tone(48000,2,96000);samplerqa::wave(path,*samples);
    Fixture f(d);const auto id=f.load(path,960);const auto original=f.clip(id);
    if(c=="edits" || c=="storage" || c=="tempo" || c=="history")
    {
        f.send(TrimAudioClip{id,{1,3,0},12001,36007});const auto trimmed=f.clip(id);
        check(trimmed.sourceOffsetFrames==12001 && audioClipFrames(trimmed)==36007 && trimmed.lengthTicks==1441,"sample accurate non-grid source trim");
        check(f.api.execute(TrimAudioClip{id,{1,1,0},96000,1}).error==Error::invalidLength,"out-of-source trim rejected");
        check(f.api.execute(SetAudioClip{id,std::numeric_limits<double>::quiet_NaN(),true}).error==Error::invalidLength,"nonfinite clip gain rejected");
        if(c=="edits" || c=="history")
        {
            f.send(Undo{});check(f.clip(id)==original,"trim undo exact");f.send(Redo{});check(f.clip(id)==trimmed,"trim redo exact");
            const auto target=f.send(AddTrack{TrackKind::audio,"Copy target"});const auto copy=f.send(CopyAudioClip{id,target,{2,1,0}});check(copy!=id,"copy stable unique ID");
            auto copied=f.api.audioClips(target).items[0];check(copied.sourceOffsetFrames==12001 && copied.sourceLengthFrames==36007,"copy retains edits");
            f.send(MoveAudioClip{copy,f.track,{3,1,0}});check(f.clip(copy).sourceLengthFrames==36007 && f.api.audioClips(target).items.empty(),"move between audio tracks retains trim");
            f.send(DeleteAudioClip{copy});f.send(Undo{});check(f.clip(copy).id==copy,"delete undo keeps clip identity");f.send(Redo{});check(f.api.audioClips(f.track).items.size()==1,"delete redo");return;
        }
        if(c=="tempo")
        {f.send(SetTempo{60});check(f.clip(id).sourceLengthFrames==36007 && f.clip(id).lengthTicks==721,"tempo change retains physical trimmed duration");f.send(SetTempoMap{{{0,500000},{2400,1000000}}});check(f.clip(id).sourceOffsetFrames==12001,"tempo map keeps source offset");f.ready();return;}
        f.send(SetAudioClip{id,0.5,false});f.send(SaveProject{d/"edited.opendaw"});
        {std::ifstream file(d/"edited.opendaw");std::string line;std::getline(file,line);check(line=="OPENDAW_PROJECT 14","edits require format 14");}
        const auto before=f.clip(id);Fixture reopened(d/"reopened");reopened.send(LoadProject{d/"edited.opendaw"});reopened.track=f.track;check(reopened.clip(id)==before,"new engine restores IDs, offsets, gain and enable exactly");reopened.ready();check(!reopened.audio->buildStatus()->audioClips.empty(),"reopened source prepared");return;
    }
    if(c=="missing" || c=="relink" || c=="corruption")
    {
        f.ready();const auto saved=d/"missing.opendaw";f.send(SaveProject{saved});
        ProjectSaveSnapshot snapshot;check(f.api.prepareProjectSave(snapshot).ok(),"missing media snapshot");engine::AssetCache preparedCache;
        auto beforeMissing=engine::buildRenderGraph(*snapshot.project,1,preparedCache);check(beforeMissing.graph && preparedCache.entries.size()==1,"source cached before removal");
        const auto replacement=d/"replacement.wav";std::filesystem::copy_file(path,replacement,std::filesystem::copy_options::overwrite_existing);std::filesystem::remove(path);
        auto afterMissing=engine::buildRenderGraph(*snapshot.project,2,preparedCache);check(afterMissing.graph && preparedCache.entries.empty(),"missing media evicts unused cached PCM");
        f.send(LoadProject{saved});f.ready();check(f.audio->buildStatus()->error.empty() && !f.audio->buildStatus()->audioClips[0].error.empty(),"missing file warns without graph failure");
        const auto midi=f.send(AddTrack{TrackKind::midi,"Unaffected MIDI"});const auto mc=f.send(AddMidiClip{midi,{1,1,0},3840});NoteData note;note.pitch=69;note.lengthTicks=3840;note.velocity=100;f.send(CreateNotes{mc,{note}});f.ready();f.send(Seek{0});f.send(Play{});f.render();check(f.peak()>.001,"missing file does not silence MIDI");
        if(c=="relink")
        {check(f.load(replacement,0,id)==id && f.clip(id).sourcePath==fixtures::utf8(replacement),"asynchronous relink retains ID");check(f.clip(id).position==original.position,"relink retains timeline");f.ready();check(f.audio->buildStatus()->audioClips[0].error.empty(),"relinked media ready");
            const auto before=f.clip(id);const auto serial=f.audio->buildStatus()->serial,revision=f.api.snapshot().revision;
            const auto stamp=std::filesystem::last_write_time(replacement);std::fill(samples->samples.begin(),samples->samples.end(),0.0f);samplerqa::wave(replacement,*samples);std::filesystem::last_write_time(replacement,stamp);
            f.load(replacement,0,id);check(f.clip(id)==before && f.api.snapshot().revision==revision,"same-path relink retries runtime without a fictitious undo edit");
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
            while((f.audio->buildStatus()->serial<=serial || f.audio->buildStatus()->building) && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));
            check(f.audio->buildStatus()->serial>serial && !f.audio->buildStatus()->building && f.audio->buildStatus()->audioClips[0].peaks[1][1]==0,"same-path relink replaces cached audio even with unchanged stamp and size");
        }
        if(c=="corruption")
        {const auto bad=d/"bad.wav";{std::ofstream file(bad);file<<"RIFF broken";}const auto status=f.wait(f.send(ImportWav{f.track,bad,{1,1,0}}));check(status.phase==ImportPhase::failed && f.api.audioClips(f.track).items.size()==1,"corruption leaves project intact");}
        return;
    }
    if(c=="playback" || c=="rates" || c=="mix")
    {
        f.send(TrimAudioClip{id,{1,2,0},12000,24000});f.send(SetAudioClip{id,0.5,true});f.ready();f.send(Seek{960});f.send(Play{});f.render();
        for(int n=0;n<256;++n)check(std::abs(f.l[n]-samples->samples[(12000+n)*2]*.5f)<1e-6 && std::abs(f.r[n]-samples->samples[(12000+n)*2+1]*.5f)<1e-6,"seek at trimmed start and clip gain");
        f.send(Seek{1200});f.render();for(int n=0;n<256;++n)check(std::abs(f.l[n]-samples->samples[(18000+n)*2]*.5f)<1e-6,"seek inside trimmed clip");
        f.send(Seek{1920});f.render();check(f.peak()==0,"half-open trimmed clip end");f.send(Stop{});f.render();check(f.peak()==0,"transport stop");
        if(c=="playback")
        {
            f.send(SetTempo{60});f.ready();f.send(Seek{960});f.send(Play{});f.render();
            for(int n=0;n<256;++n)check(std::abs(f.l[n]-samples->samples[(12000+n)*2]*.5f)<1e-6,"tempo edit preserves pitch and physical playback speed");
            f.send(SetTempoMap{{{0,1000000},{1200,500000}}});f.ready();f.send(Seek{960});f.render();
            for(int n=0;n<256;++n)check(std::abs(f.l[n]-samples->samples[(12000+n)*2]*.5f)<1e-6,"tempo-map edit preserves pitch and source offset");
        }
        if(c=="rates")
        {
            f.audio->suspend();check(f.audio->prepare(44100),"device rate change");f.send(Seek{960});f.send(Play{});f.render();
            for(int n=0;n<256;++n){const double frame=12000+n*48000.0/44100;const auto a=static_cast<std::uint64_t>(frame);const auto x=(samples->samples[a*2]*(1-(frame-a))+samples->samples[(a+1)*2]*(frame-a))*.5;check(std::abs(f.l[n]-x)<2e-6,"file/device rate interpolation with source offset");}
        }
        if(c=="mix")
        {
            f.send(CopyAudioClip{id,f.track,{1,2,0}});f.ready();f.send(Seek{960});f.send(Play{});f.render();for(int n=0;n<256;++n)check(std::abs(f.l[n]-samples->samples[(12000+n)*2])<1e-6,"overlapping clips sum on same mixer channel");
            f.send(MixerTransaction{{AddAutomationPoint{0,AutomationTarget::volume,0,.5}}});f.ready();f.send(Seek{960});f.render();check(f.peak()>.01 && f.peak()<.051,"master automation processes audio clips");
            f.send(SetAudioClip{id,1,false});f.ready();f.send(Seek{960});f.render();check(f.peak()<.026,"disabled clip excluded from sum");
            const auto midi=f.send(AddTrack{TrackKind::midi,"Parallel MIDI"});const auto sequence=f.send(AddMidiClip{midi,{1,2,0},3840});
            f.send(CreateNotes{sequence,{{69,0,3840,100,1}}});f.ready();f.send(Seek{960});f.render();
            check(f.peak()>.03,"simultaneous MIDI instrument and audio clip remain audible");
            for(int n=0;n<256;++n)check(std::abs((f.l[n]-f.r[n])-samples->samples[(12000+n)*2]*.375f)<1e-5,"stereo audio survives parallel mono MIDI through master");
            std::array<engine::MidiRecord,32> records{};const auto notes=f.audio->drainMidi(records);
            check(std::any_of(records.begin(),records.begin()+notes,[](const auto& note){return note.on && note.pitch==69;}),"parallel MIDI scheduled while audio clip renders");
        }
        check(!allocations && !frees && !engine::samplerIoThreadViolations(),"RAM clip RT safety");return;
    }
    throw std::runtime_error("unknown arranger audio case");
}
}
