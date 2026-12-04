#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/SignalDiagnosis.h>
#include <opendaw/engine/DjEngine.h>
#include "LiveMidi.h"
#include "InstrumentPreviewRuntime.h"
#include "ArrangerRuntime.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include "SessionRuntime.h"
#include "MixerRuntime.h"
#include "ControlRuntime.h"
#include <opendaw/model/Diagnostics.h>

namespace opendaw::engine
{
AudioEngine::AudioEngine(StreamingConfig config):streaming_(std::make_shared<StreamingCache>(config))
{
    monoOutputs_=std::make_unique<std::array<std::array<float,8192>,2>>();
    controls_=std::make_unique<ControlRuntime>();for(auto& value:controls_->values)value.active=false;
    live_=std::make_unique<LiveRuntime>();arranger_=std::make_unique<ArrangerRuntime>();
    instrumentPreview_=std::make_unique<InstrumentPreviewRuntime>();
    session_=std::make_unique<SessionRuntime>();mixer_=std::make_unique<MixerRuntime>();
    clusterStream_=std::make_unique<ClusterStream>();
    eventRecords_=std::make_unique<SpscRing<MidiEventRecord,2048>>();
    channelStates_=std::make_unique<std::array<ChannelState,model::maxTracks*16>>();
    bendRatios_=std::make_unique<std::array<double,16384>>();
    for(std::size_t i=0;i<bendRatios_->size();++i)(*bendRatios_)[i]=std::pow(2.0,(static_cast<double>(i)-8192)*2/(8192*12));
    for(std::size_t i=0;i<sine_.size();++i)sine_[i]=static_cast<float>(std::sin(2*std::numbers::pi*i/sine_.size()));
    for(std::size_t i=0;i<frequencies_.size();++i)frequencies_[i]=440*std::pow(2.0,(static_cast<double>(i)-69)/12);
    buildStatus_.store(std::make_shared<BuildStatus>());
    failureStatus_=std::make_shared<BuildStatus>(BuildStatus{0,0,false,"Audio-Graph: nicht genug Speicher"});
    worker_=std::jthread([this](std::stop_token stop){worker(stop);});
}
AudioEngine::~AudioEngine(){shutdown();}
DjEngine& AudioEngine::dj()
{
    if(!dj_)
    {
        dj_=std::make_unique<DjEngine>();djPublished_.store(dj_.get(),std::memory_order_release);
        dj_->setPluginFactory(pluginFactory_.load());
        // The device owner may finish prepare() while the GUI constructs DJ.
        // Converge on its published rate before returning the inactive engine.
        double rate{};
        do{rate=sampleRate_.load();dj_->prepare(rate>0?rate:48000);}while(rate!=sampleRate_.load());
        unsigned output{};do{output=audioOutputState_.load();dj_->setDeviceOutputs(output&255u,(output&256u)!=0);}while(output!=audioOutputState_.load());
    }
    return *dj_;
}
bool AudioEngine::djActive() const noexcept{const auto* dj=djIfCreated();return dj && dj->active();}
void AudioEngine::setPluginFactory(std::shared_ptr<PluginFactory> factory)
{pluginFactory_.store(factory);if(auto* dj=djIfCreated())dj->setPluginFactory(std::move(factory));}
void AudioEngine::shutdown()
{
    cancelGraphBuild();
    if(dj_)dj_->shutdown();
    audioRecorder_.waitUntilFinished();
    worker_.request_stop();if(worker_.joinable())worker_.join();streaming_->stop();
    for(auto& cursor:regionCursors_)cursor.reset();
    stagedGraph_.reset();stagedProject_.reset();delete request_.exchange(nullptr);delete pending_.exchange(nullptr);delete graph_;delete transitionGraph_;graph_=transitionGraph_=nullptr;
    const RenderGraph* retired=nullptr;while(retired_.pop(retired))delete retired;
}
void AudioEngine::worker(std::stop_token stop)
{
    AssetCache cache;cache.streaming=streaming_;
    std::unique_ptr<model::ProjectState> keyboardBase;std::uint64_t keyboardContinuity=0;
    while(!stop.stop_requested())
    {
        const RenderGraph* old=nullptr;while(retired_.pop(old))delete old;
        std::unique_ptr<Request> job(request_.exchange(nullptr,std::memory_order_acq_rel));
        if(!job){std::this_thread::sleep_for(std::chrono::milliseconds(3));continue;}
        try
        {
        const auto buildStop=job->cancellation->get_token();
        std::stop_callback propagateShutdown(stop,[&]{job->cancellation->request_stop();});
        if(buildStop.stop_requested())continue;
        if(modelOnly_.load(std::memory_order_relaxed))
        {
            auto status=std::make_shared<BuildStatus>();status->revision=job->revision;status->serial=job->serial;
            for(const auto& track:job->project->tracks)for(const auto& clip:track.audioClips)
            {
                if(buildStop.stop_requested())break;
                AudioClipInfo info;info.clipId=clip.id;
                if(clip.sourcePath.starts_with("remote-media-unavailable:"))info.error="Clip vorhanden; Audiodaten nicht verfügbar";
                else
                {
                    auto decoded=readSamplerFile(std::filesystem::u8path(clip.sourcePath),streaming_,buildStop,16*1024*1024);
                    const auto& data=decoded.audio;
                    if(!data)info.error=decoded.message;
                    else if(data->frames!=clip.sourceFrames || data->sampleRate!=clip.sourceSampleRate || data->channels!=clip.sourceChannels)info.error="Audiogeometrie stimmt nicht überein";
                    else
                    {
                        info.format=data->format;info.streaming=bool(data->stream);
                        for(std::size_t n=0;n<512;++n)info.peaks[512+n]=data->preview[n];
                        for(std::size_t n=512;n-->1;)info.peaks[n]={std::min(info.peaks[n*2][0],info.peaks[n*2+1][0]),std::max(info.peaks[n*2][1],info.peaks[n*2+1][1])};
                    }
                }
                status->audioClips.push_back(std::move(info));
            }
            if(!buildStop.stop_requested())buildStatus_.store(status);
            continue;
        }
        diagnostics::Operation graphOperation("engine");graphOperation.phase("GRAPH_BUILD_BEGIN","revision="+std::to_string(job->revision));
        buildStatus_.store(std::make_shared<BuildStatus>(BuildStatus{job->revision,job->serial,true,{}}));
        auto result=buildRenderGraph(*job->project,job->revision,cache,buildStop,std::move(job->asset));
        if(result.graph && !buildStop.stop_requested()){const auto factory=pluginFactory_.load();compilePlugins(*result.graph,*job->project,factory.get(),sampleRate_.load()>0?sampleRate_.load():48000,buildStop,job->requiredPlugin,job->classId);}
        const auto unsupported=result.graph?result.graph->unsupportedBySynth:0;
        auto fonts=result.graph?result.graph->fonts:std::vector<instruments::FontCatalog>{};
        auto samplers=result.graph?result.graph->samplers:std::vector<SamplerInfo>{};
        auto warnings=result.graph?result.graph->warnings:std::vector<std::string>{};
        auto readiness=result.graph?result.graph->readiness:GraphReadiness{};
        if(!result.graph)readiness.failure=result.category;
        auto audioClips=result.graph?result.graph->audioClips:std::vector<AudioClipInfo>{};
        if(stop.stop_requested())break;
        if(buildStop.stop_requested()){graphOperation.phase("GRAPH_BUILD_CANCELLED","superseded by a newer project snapshot");continue;}
        if(result.graph)
        {
            // Certify continuity off the audio thread. Coalesced/cancelled builds
            // cannot accidentally retain voices across an unrelated project edit.
            auto normalized=std::make_unique<model::ProjectState>(*job->project);normalized->keyboard={};normalized->arranger={};normalized->nextId=1;
            for(auto& t:normalized->tracks){t.mixer.volume=1;t.mixer.pan=0;}
            if(!keyboardBase || *normalized!=*keyboardBase)++keyboardContinuity;
            keyboardBase=std::move(normalized);result.graph->keyboardContinuity=keyboardContinuity;
        }
        if(job->staged)
        {
            if(!result.graph)throw std::runtime_error(result.error);
            std::lock_guard lock(stagedMutex_);
            if(buildStop.stop_requested() || job->serial!=requestSerial_.load())continue;
            stagedGraph_=std::move(result.graph);stagedProject_=job->project;stagedSerial_=job->serial;
            buildStatus_.store(std::make_shared<BuildStatus>(BuildStatus{job->revision,job->serial,false,{},unsupported,std::move(fonts),std::move(warnings),true,std::move(samplers),std::move(audioClips),std::move(readiness)}));
            graphOperation.phase("PRESET_GRAPH_PREPARED");continue;
        }
        if(!result.graph)
        {
            diagnostics::record("engine","GRAPH_BUILD_FAILED",{},std::to_string(job->revision));
            cache.entries.clear();setPlaying(false);
            auto silence=std::make_unique<RenderGraph>();silence->revision=job->revision;
            delete pending_.exchange(silence.release(),std::memory_order_acq_rel);
        }
        else delete pending_.exchange(result.graph.release(),std::memory_order_acq_rel);
        graphOperation.phase("GRAPH_PUBLISHED","revision="+std::to_string(job->revision));
        buildStatus_.store(std::make_shared<BuildStatus>(BuildStatus{job->revision,job->serial,false,std::move(result.error),unsupported,std::move(fonts),std::move(warnings),false,std::move(samplers),std::move(audioClips),std::move(readiness)}));
        }
        catch(const std::exception& e){if(job->staged){buildStatus_.store(std::make_shared<BuildStatus>(BuildStatus{job->revision,job->serial,false,e.what()}));diagnostics::record("engine","PRESET_GRAPH_FAILED",e.what());}else{setPlaying(false);fault_.store(RenderFault::graphFailure);buildStatus_.store(failureStatus_);diagnostics::record("engine","GRAPH_EXCEPTION");}}
        catch(...){if(job->staged)buildStatus_.store(std::make_shared<BuildStatus>(BuildStatus{job->revision,job->serial,false,"Unbekannter Fehler bei der Presetvorbereitung"}));else{setPlaying(false);fault_.store(RenderFault::graphFailure);buildStatus_.store(failureStatus_);}diagnostics::record("engine","GRAPH_UNKNOWN_EXCEPTION");}
    }
}
bool AudioEngine::submitProject(std::shared_ptr<const model::ProjectState> project,std::uint64_t revision,PreparedAsset asset) noexcept
{
    if(!project){setPlaying(false);fault_.store(RenderFault::graphFailure);return false;}
    if(modelOnly_.load(std::memory_order_relaxed))
    {
        try
        {
            auto cancellation=std::make_shared<std::stop_source>();
            auto* request=new Request{std::move(project),revision,requestSerial_.fetch_add(1)+1,{},cancellation};
            const auto obsolete=latestBuildCancellation_.exchange(cancellation);if(obsolete)obsolete->request_stop();
            delete request_.exchange(request);latestRequestedRevision_.store(revision);return true;
        }
        catch(...){return false;}
    }
    try
    {
        latestPluginProject_.store(project->plugins.empty()?std::shared_ptr<const model::ProjectState>{}:project);
        auto cancellation=std::make_shared<std::stop_source>();
        auto* request=new Request{std::move(project),revision,requestSerial_.fetch_add(1)+1,std::move(asset),cancellation};
        const auto obsolete=latestBuildCancellation_.exchange(std::move(cancellation));
        if(obsolete)obsolete->request_stop();
        delete request_.exchange(request,std::memory_order_acq_rel);latestRequestedRevision_.store(revision,std::memory_order_release);return true;
    }
    catch(...){setPlaying(false);fault_.store(RenderFault::graphFailure);buildStatus_.store(failureStatus_);return false;}
}
bool AudioEngine::stageInstrumentPreset(std::shared_ptr<const model::ProjectState> project,std::uint64_t revision,model::ObjectId slot,const std::string& classId)
{return stagePresetGraph(std::move(project),revision,slot,classId);}
bool AudioEngine::stageSamplerPreset(std::shared_ptr<const model::ProjectState> project,std::uint64_t revision,model::ObjectId track)
{PreparedAsset asset;asset.resetSamplerTrack=track;return stagePresetGraph(std::move(project),revision,0,{},std::move(asset));}
bool AudioEngine::stagePresetGraph(std::shared_ptr<const model::ProjectState> project,std::uint64_t revision,model::ObjectId slot,const std::string& classId,PreparedAsset asset)
{
    cancelInstrumentPreset();
    {std::lock_guard lock(stagedMutex_);beforePresetBuild_=buildStatus_.load();}
    auto cancellation=std::make_shared<std::stop_source>();
    auto pending=std::make_shared<std::atomic<bool>>(true);
    auto request=std::unique_ptr<Request>(new Request{std::move(project),revision,requestSerial_.fetch_add(1)+1,std::move(asset),cancellation,slot,classId,pending,true});
    presetPending_.store(std::move(pending));
    const auto obsolete=latestBuildCancellation_.exchange(std::move(cancellation));if(obsolete)obsolete->request_stop();
    delete request_.exchange(request.release(),std::memory_order_acq_rel);return true;
}
void AudioEngine::cancelInstrumentPreset()
{
    const auto cancellation=latestBuildCancellation_.load();if(cancellation)cancellation->request_stop();
    std::unique_ptr<RenderGraph> retired;std::shared_ptr<const model::ProjectState> project;
    {std::lock_guard lock(stagedMutex_);retired=std::move(stagedGraph_);project=std::move(stagedProject_);stagedSerial_=0;if(beforePresetBuild_)buildStatus_.store(beforePresetBuild_);}
    // Native disposal may dispatch GUI messages. Never destroy a graph under this mutex.
}
bool AudioEngine::publishInstrumentPreset(std::uint64_t revision)
{
    std::unique_ptr<const RenderGraph> retired;std::unique_lock lock(stagedMutex_);
    if(!stagedGraph_ || stagedGraph_->revision!=revision || stagedSerial_!=requestSerial_.load())return false;
    // Allocate before publication; the handoff below cannot fail.
    const auto before=buildStatus_.load();auto status=std::make_shared<BuildStatus>(*before);status->staged=false;
    latestPluginProject_.store(stagedProject_);latestRequestedRevision_.store(revision,std::memory_order_release);
    retired.reset(pending_.exchange(stagedGraph_.release(),std::memory_order_acq_rel));stagedProject_.reset();stagedSerial_=0;beforePresetBuild_.reset();
    buildStatus_.store(std::move(status));lock.unlock();diagnostics::record("engine","PRESET_GRAPH_PUBLISHED",{},std::to_string(revision));return true;
}
void AudioEngine::cancelGraphBuild() noexcept
{const auto cancellation=latestBuildCancellation_.load();if(cancellation)cancellation->request_stop();}
bool AudioEngine::waitForGraph(std::uint64_t revision,std::chrono::milliseconds timeout,std::stop_token stop) const
{
    const auto until=std::chrono::steady_clock::now()+timeout;
    do
    {
        if(stop.stop_requested())return false;
        const auto state=buildStatus();
        if(!state->building && state->revision==revision && state->serial==requestSerial_.load())return state->error.empty();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }while(std::chrono::steady_clock::now()<until);return false;
}
bool AudioEngine::prepare(double sampleRate) noexcept
{
    audioRecorder_.stop(RecordingError::inputLost);
    panic();cancelSession();rate_=std::isfinite(sampleRate) && sampleRate>=1 && sampleRate<=384000?sampleRate:0;
    prepareMixer();
    attackStep_=1.0/std::max(1LL,std::llround(rate_*0.005));
    releaseFrames_=static_cast<std::uint32_t>(std::max(1LL,std::llround(rate_*0.020)));
    if(graph_ && rate_>0)for(const auto& t:graph_->tracks)if(t.instrument)t.instrument->sampleRate(rate_);
    if(const auto project=latestPluginProject_.load();project && rate_>0 && sampleRate_.load()!=rate_){sampleRate_.store(rate_);(void)submitProject(project,latestRequestedRevision_.load());}
    clusterStream_->prepare(rate_);sampleRate_.store(rate_);prepared_.store(rate_>0);actualPlaying_=false;segmentFrames_=0;originTick_=tick_;
    peakL_.store(0);peakR_.store(0);fault_.store(RenderFault::none);if(graph_)beginMixerSample();publishMixer();
    // Never read the GUI-owned unique_ptr from the device owner.
    if(auto* dj=djIfCreated())dj->prepare(rate_);
    return rate_>0;
}
void AudioEngine::suspend() noexcept{setAudioOutputCount(0,false);if(auto* dj=djIfCreated()){dj->play(0,false);dj->play(1,false);}audioRecorder_.stop(RecordingError::inputLost);audioInputCount_.store(0);inputPeakL_.store(0);inputPeakR_.store(0);setPlaying(false);panic();cancelSession();actualPlaying_=false;prepared_.store(false);peakL_.store(0);peakR_.store(0);prepareMixer();if(graph_)beginMixerSample();publishMixer();}
void AudioEngine::setPlaying(bool value) noexcept{if(value && projectBarrier())return;if(!value){panicSerial_.fetch_add(1,std::memory_order_release);panicLiveMidi();}else fault_.store(RenderFault::none);playing_.store(value,std::memory_order_release);}
void AudioEngine::setProjectBarrier(bool value) noexcept
{
    if(value){projectBarrier_.store(true,std::memory_order_release);cancelScheduledTransport();setPlaying(false);panicLiveMidi();}
    else{setPlaying(false);projectBarrier_.store(false,std::memory_order_release);}
}
bool AudioEngine::seek(model::Tick tick) noexcept
{
    if(tick<0 || tick>model::maxTimelineTicks)return false;
    const auto previous=seekMailbox_.load(std::memory_order_relaxed);
    seekMailbox_.store((((previous>>32)+1)<<32)|static_cast<std::uint32_t>(tick),std::memory_order_release);return true;
}
EngineTelemetry AudioEngine::telemetry() const noexcept
{
    const auto seek=seekMailbox_.load(std::memory_order_acquire);
    const auto position=acknowledgedSeek_.load(std::memory_order_acquire)==seek?position_.load():static_cast<double>(static_cast<std::uint32_t>(seek));
    return {prepared_.load(),playing_.load(),sampleRate_.load(),position,peakL_.load(),peakR_.load(),activeRevision_.load(),voiceSteals_.load(),droppedRecords_.load(),activeVoices_.load(),fault_.load(),unhandledMidi_.load(),droppedEventRecords_.load(),fontFallbackStarts_.load()};
}
std::size_t AudioEngine::drainMidi(std::span<MidiRecord> out) noexcept
{
    std::size_t count=0;while(count<out.size() && midiRecords_.pop(out[count]))++count;return count;
}
void AudioEngine::recordDeviceCallback(std::uint64_t elapsedUs,unsigned frames) noexcept
{
    callbackLastUs_.store(elapsedUs,std::memory_order_relaxed);callbackFrames_.store(frames,std::memory_order_relaxed);
    const auto prior=callbackMaxUs_.load(std::memory_order_relaxed);if(elapsedUs>prior)callbackMaxUs_.store(elapsedUs,std::memory_order_relaxed);
    const auto rate=sampleRate_.load(std::memory_order_relaxed);if(rate>0 && elapsedUs>double(frames)*1000000.0/rate)callbackMisses_.fetch_add(1,std::memory_order_relaxed);
    callbackCalls_.fetch_add(1,std::memory_order_release);
}
DeviceCallbackStats AudioEngine::deviceCallbackStats()const noexcept
{return {callbackCalls_.load(std::memory_order_acquire),callbackLastUs_.load(),callbackMaxUs_.load(),callbackMisses_.load(),callbackFrames_.load()};}
void AudioEngine::record(const Voice& voice,bool on) noexcept
{
    if(!midiRecords_.push({deviceFrame_,voice.id,voice.pitch,static_cast<std::uint8_t>(on?voice.velocity:0),voice.channel,on}))droppedRecords_.fetch_add(1,std::memory_order_relaxed);
}
void AudioEngine::panic(ResetReason reason) noexcept
{
    stopInstrumentPreview();
    // Live-only tracks need explicit releases: graph_->channels is compiled
    // from clips/session sources and may contain no route for these notes.
    panicArranger();flushLiveMidi(reason);
    live_->notes={};
    resetSink();
    if(graph_)for(const auto& t:graph_->tracks)if(t.instrument)t.instrument->silence();
    if(transitionGraph_)for(const auto& t:transitionGraph_->tracks)if(t.instrument)t.instrument->silence();transitionRemaining_=0;
    for(auto& voice:voices_)if(voice.active){if(!voice.releasing && !voice.sustained)record(voice,false);voice.active=false;}
    tails_={};residuals_={};voiceExtent_=residualExtent_=0;
    activeVoices_.store(0,std::memory_order_relaxed);
}
void AudioEngine::releaseVoice(Voice& voice) noexcept
{
    if(!voice.active || voice.releasing)return;
    if(!voice.sustained)record(voice,false);voice.sustained=false;voice.releasing=true;
    voice.releaseRemaining=releaseFrames_;voice.releaseStep=voice.level/releaseFrames_;
    if(voice.level<=0)voice.active=false;
}
double AudioEngine::sampleValue(const Voice& voice) const noexcept
{
    if(voice.external)return 0;
    const auto index=static_cast<std::size_t>(voice.phase);const auto fraction=voice.phase-index;
    const auto wave=sine_[index]+(sine_[(index+1)%sine_.size()]-sine_[index])*fraction;
    return voice.step*voice.bend<sine_.size()/2 ? wave*0.08*(voice.velocity/127.0)*voice.level:0.0;
}
double AudioEngine::renderVoice(Voice& voice) noexcept
{
    const auto sample=sampleValue(voice);
    voice.phase+=voice.step*voice.bend;voice.phase-=std::floor(voice.phase/sine_.size())*sine_.size();++voice.age;
    if(voice.releasing)
    {
        if(--voice.releaseRemaining==0){voice.level=0;voice.active=false;}
        else voice.level=std::max(0.0,voice.level-voice.releaseStep);
    }
    else voice.level=std::min(1.0,voice.level+attackStep_);
    return sample;
}
void AudioEngine::retireVoice(std::size_t index) noexcept
{
    auto& voice=voices_[index];releaseVoice(voice);
    if(!voice.active)return; // A zero-level replacement leaves any existing tail untouched.
    auto& tail=tails_[index];
    if(tail.active)
    {
        // Extreme repeated stealing: retain the overwritten tail's next stereo value
        // as a bounded fading residual. Never hard-cut a nonzero tail or grow a queue.
        auto found=std::find_if(residuals_.begin(),residuals_.end(),[&](const auto& r){return r.remaining && r.trackId==tail.trackId;});
        if(found==residuals_.end())found=std::find_if(residuals_.begin(),residuals_.end(),[](const auto& r){return !r.remaining;});
        if(found==residuals_.end())found=residuals_.begin()+index;
        residualExtent_=std::max(residualExtent_,std::size_t(found-residuals_.begin())+1);
        auto& residual=*found;residual.trackId=tail.trackId;residual.track=tail.track;residual.gainLeft=tail.left;residual.gainRight=tail.right;const auto value=sampleValue(tail);
        residual.left+=value*tail.midiLeft;residual.right+=value*tail.midiRight;
        residual.remaining=releaseFrames_;
        residual.stepLeft=residual.left/releaseFrames_;residual.stepRight=residual.right/releaseFrames_;
    }
    tail=voice; // Continue its oscillator phase and its current (possibly partial) release.
}
bool AudioEngine::noteOn(const RenderNote& note,bool allowFallback) noexcept
{
    if(signalProbe_ && note.track<signalProbe_->tracks.size())++signalProbe_->tracks[note.track].notes;
    auto* host=graph_->tracks[note.track].instrument.get();const auto external=bool(graph_->tracks[note.track].pluginInstrument.id) || (host && host->noteOn(note.id,note.channel,note.pitch,note.velocity));if(!external && (!allowFallback || graph_->tracks[note.track].baseInstrument.kind!=model::InstrumentKind::sine))return false;
    if(signalProbe_ && note.track<signalProbe_->tracks.size())++signalProbe_->tracks[note.track].acceptedNotes;
    for(auto& voice:voices_)if(voice.active && !voice.releasing && voice.id==note.id){voice.external=external;return false;}
    Voice* chosen=nullptr;
    for(auto& voice:voices_)if(!voice.active){chosen=&voice;break;}
    if(!chosen)
    {
        // Prefer the quietest released slot; otherwise steal the oldest held note.
        for(auto& voice:voices_)if(voice.releasing && (!chosen || voice.level*voice.velocity<chosen->level*chosen->velocity))chosen=&voice;
        if(!chosen)chosen=&*std::max_element(voices_.begin(),voices_.end(),[](const auto& a,const auto& b){return a.age<b.age;});
        retireVoice(static_cast<std::size_t>(chosen-voices_.data()));voiceSteals_.fetch_add(1,std::memory_order_relaxed);
    }
    voiceExtent_=std::max(voiceExtent_,std::size_t(chosen-voices_.data())+1);
    *chosen={};chosen->external=external;chosen->sessionSlot=currentSessionSlot_;chosen->active=true;chosen->id=note.id;chosen->track=note.track;
    chosen->trackId=graph_->tracks[note.track].id;chosen->pitch=note.pitch;chosen->velocity=note.velocity;chosen->channel=note.channel;
    chosen->step=frequencies_[note.pitch]*sine_.size()/rate_;
    chosen->left=graph_->tracks[note.track].left;chosen->right=graph_->tracks[note.track].right;
    updateVoiceMidi(*chosen);record(*chosen,true);return true;
}
void AudioEngine::noteOff(model::ObjectId id) noexcept
{
    if(graph_)for(const auto& t:graph_->tracks)if(t.instrument)t.instrument->noteOff(id);
    for(auto& voice:voices_)if(voice.active && !voice.releasing && !voice.sustained && voice.id==id)
    {
        const auto t=std::find(channelTrackIds_.begin(),channelTrackIds_.end(),voice.trackId);
        if(t!=channelTrackIds_.end() && (*channelStates_)[static_cast<std::size_t>(t-channelTrackIds_.begin())*16+voice.channel-1].cc[64]>=64){record(voice,false);voice.sustained=true;}
        else releaseVoice(voice);return;
    }
}
void AudioEngine::chase(std::size_t node,std::size_t first,std::size_t last,std::size_t& count) noexcept
{
    if(count>=maxVoices || first>=graph_->notes.size() || graph_->maxEnds[node]<=tick_ || graph_->notes[first].start>=tick_)return;
    if(last-first==1){const auto& note=graph_->notes[first];if(note.start<tick_ && note.chaseEnd>tick_){noteOn(note);emitNote(note,true,true);if(note.gateEnd<=tick_){noteOff(note.id);emitNote(note,false,true);}++count;}return;}
    const auto middle=(first+last)/2;chase(node*2+1,middle,last,count);chase(node*2,first,middle,count);
}
void AudioEngine::resetEvents(bool resetAudio,bool preserveVoices,ResetReason reason) noexcept
{
    if(preserveVoices && graph_)
    {
        for(auto& voice:voices_)if(voice.active)
        {
            if(voice.releasing)continue; // Releases are independent of current graph note/track indices.
            if(voice.live || voice.arranger)continue;
            if(voice.sessionSlot){if(sessionMode_ && std::any_of(session_->cursors.begin(),session_->cursors.end(),[&](const auto& c){return c.slot==voice.sessionSlot;})){voice.left=graph_->tracks[voice.track].left;voice.right=graph_->tracks[voice.track].right;continue;}releaseVoice(voice);continue;}
            const auto found=std::lower_bound(graph_->notesById.begin(),graph_->notesById.end(),voice.id,[&](auto i,auto id){return graph_->notes[i].id<id;});
            if(found!=graph_->notesById.end())
            {
                const auto& note=graph_->notes[*found];
                if(note.id==voice.id && note.start<=tick_ && note.chaseEnd>tick_ && note.pitch==voice.pitch && note.velocity==voice.velocity && note.channel==voice.channel)
                {voice.track=note.track;voice.sustained=note.gateEnd<=tick_;voice.left=graph_->tracks[note.track].left;voice.right=graph_->tracks[note.track].right;continue;}
            }
            releaseVoice(voice);
        }
    }
    else panic(reason);
    if(!preserveVoices)resetMixerParameters();
    originTick_=tick_;segmentFrames_=0;curveIndex_={};
    // A natural loop is continuous device time: its preceding return and local
    // delay still need to play before the new loop's samples. Explicit seeks,
    // stop/start, binding changes and failures continue to invalidate the epoch.
    if(reason==ResetReason::transport && (!preserveVoices || resetAudio)){clusterStream_->reset();if(graph_)graph_->clusterCompensation.reset();}
    if(!graph_)return;
    originSeconds_=graphTickSeconds(*graph_,tick_);tempoIndex_=0;if(!sessionMode_)restoreControllers();
    nextEvent_=static_cast<std::size_t>(std::lower_bound(graph_->events.begin(),graph_->events.end(),tick_,[](const auto& e,double tick){return e.tick<tick;})-graph_->events.begin());
    if(!sessionMode_ && actualPlaying_ && rate_>0 && !graph_->maxEnds.empty()){std::size_t count=0;chase(1,0,graph_->treeLeaves,count);}
    for(std::size_t i=0;i<graph_->audio.size();++i)
    {
        auto& state=regions_[i];const auto& region=graph_->audio[i];
        if(resetAudio || !state.active)
        {
            regionCursors_[i].reset();
            state.frame=region.offsetFrames+std::max(0.0,(graphTickSeconds(*graph_,tick_)-graphTickSeconds(*graph_,double(region.start)))*region.audio->sampleRate);
            state.active=tick_>=region.start && tick_<region.end;
        }
    }
}
void AudioEngine::wrapLoop() noexcept
{
    // Keep fractional-sample overshoot without accumulating loop drift.
    const auto begin=graphTickSeconds(*graph_,double(graph_->songRegion.in));
    const auto end=graphTickSeconds(*graph_,double(graph_->songRegion.out));
    const auto excess=std::max(0.0,graphTickSeconds(*graph_,tick_)-end);
    tick_=graphSecondsTick(*graph_,begin+std::fmod(excess,end-begin));
    clusterStream_->markLoopWrap();
    transportDiscontinuity_.fetch_add(1,std::memory_order_relaxed);
    cancelMixerWrite();
    resetEvents(true,false,ResetReason::loopWrap);
}
void AudioEngine::adoptGraph() noexcept
{
    if(transitionGraph_){if(transitionRemaining_ || !retired_.canPush())return;(void)retired_.push(transitionGraph_);transitionGraph_=nullptr;}
    if(graph_ && !retired_.canPush())return;
    const auto* next=pending_.exchange(nullptr,std::memory_order_acq_rel);if(!next)return;
    releaseAudition();const auto* old=graph_;arrangerGraph(next);
    bool retainKeyboard=old && old->keyboard.enabled && next->keyboard.enabled && !sessionMode_ && old->keyboardContinuity==next->keyboardContinuity && old->tracks.size()==next->tracks.size();
    bool retainLive=old&&old->keyboard.enabled==next->keyboard.enabled&&!sessionMode_&&old->tracks.size()==next->tracks.size();
    if(retainLive)for(std::size_t i=0;i<old->tracks.size();++i)
    {
        const auto& a=old->tracks[i];const auto& b=next->tracks[i];
        if(a.id!=b.id || a.instrument!=b.instrument || a.pluginInstrument.processor!=b.pluginInstrument.processor || a.baseInstrument!=b.baseInstrument || a.clusterOwner!=b.clusterOwner || a.midiInput!=b.midiInput || a.midiTranspose!=b.midiTranspose)retainLive=false;
    }
    retainKeyboard=retainKeyboard&&retainLive;
    if(!retainKeyboard){for(auto& cursor:regionCursors_)cursor.reset();if(!retainLive){flushLiveMidi();resetSink(false);}}graph_=next;live_->keyboardMode.store(next->keyboard.enabled);
    publishedOutputLatency_.store(next->pluginLatency+(next->clusterLiveTracks.empty()?0:int(clusterStream_->latencyFrames())),std::memory_order_release);
    skipPluginChase_={};
    for(const auto& t:next->tracks){if(t.pluginInstrument.processor)t.pluginInstrument.processor->resetParameters();for(const auto& e:t.plugins)if(e.processor)e.processor->resetParameters();}
    for(const auto& e:next->masterPlugins)if(e.processor)e.processor->resetParameters();
    auto inheritPlugin=[](const RenderPlugin& target,const RenderPlugin& source){if(target.processor && target.processor==source.processor){target.wet=source.wet;target.dry.inherit(source.dry);}};
    if(old)
    {
        next->clusterCompensation.inherit(old->clusterCompensation);
        for(std::size_t i=0;i<next->tracks.size();++i)for(const auto& t:old->tracks)if(t.id==next->tracks[i].id)
        {
            const auto& target=next->tracks[i];target.compensation.inherit(t.compensation);inheritPlugin(target.pluginInstrument,t.pluginInstrument);
            skipPluginChase_[i]=target.pluginInstrument.processor && target.pluginInstrument.processor==t.pluginInstrument.processor && target.midiFingerprint==t.midiFingerprint;
            for(const auto& effect:target.plugins)for(const auto& previousEffect:t.plugins)inheritPlugin(effect,previousEffect);
        }
        for(const auto& t:old->tracks)if(t.pluginInstrument.processor){const auto found=std::find_if(next->tracks.begin(),next->tracks.end(),[&](const auto& n){return n.id==t.id;});if(found==next->tracks.end() || !skipPluginChase_[static_cast<std::size_t>(found-next->tracks.begin())])t.pluginInstrument.processor->stop();}
        for(const auto& effect:next->masterPlugins)for(const auto& previousEffect:old->masterPlugins)inheritPlugin(effect,previousEffect);
    }
    if(!retainKeyboard)regions_={};
    for(std::size_t i=0;!retainKeyboard && i<next->audio.size();++i)
    {
        const auto& region=next->audio[i];regions_[i]={region.id,region.audio.get(),region.start,0,false};

    }
    if(old)for(const auto& t:old->tracks)if(t.instrument && std::none_of(next->tracks.begin(),next->tracks.end(),[&](const auto& n){return n.instrument.get()==t.instrument.get();}))t.instrument->releaseAll();
    for(const auto& t:next->tracks)if(t.instrument)t.instrument->sampleRate(rate_>0?rate_:44100);
    remapMixer();remapSession();
    preserveLiveControllers_=retainLive;if(!retainKeyboard)resetEvents(old && (old->tempo!=next->tempo || old->tempoSegments!=next->tempoSegments),true);
    // A changed scheduled clip resets/chases native MIDI. Restore independently
    // held input notes afterwards; an unchanged processor receives no duplicate on.
    if(retainLive)for(const auto& held:live_->notes)if(held.active && held.note.track<next->tracks.size() && next->tracks[held.note.track].pluginInstrument.processor && !skipPluginChase_[held.note.track]){emitNote(held.note,true);if(!held.pressed)emitNote(held.note,false);}
    preserveLiveControllers_=false;skipPluginChase_={};activeRevision_.store(next->revision,std::memory_order_relaxed);
    if(old)
    {
        const auto fading=std::any_of(old->tracks.begin(),old->tracks.end(),[&](const auto& t){return (t.instrument && std::none_of(next->tracks.begin(),next->tracks.end(),[&](const auto& n){return n.instrument.get()==t.instrument.get();})) || (t.pluginInstrument.processor && std::none_of(next->tracks.begin(),next->tracks.end(),[&](const auto& n){return n.pluginInstrument.processor==t.pluginInstrument.processor;}));});
        if(fading){transitionGraph_=old;transitionRemaining_=releaseFrames_;}else (void)retired_.push(old);
    }
}
double AudioEngine::automation(std::size_t lane,double tick,double fallback) noexcept
{
    const auto& curve=graph_->automation[lane];if(!curve.enabled || curve.points.empty())return fallback;
    auto& i=curveIndex_[lane];while(i+1<curve.points.size() && curve.points[i+1].tick<=tick)++i;
    const auto& a=curve.points[i];if(tick<=a.tick || i+1==curve.points.size())return a.value;
    const auto& b=curve.points[i+1];return a.value+(b.value-a.value)*(tick-a.tick)/(b.tick-a.tick);
}
void AudioEngine::render(float* left,float* right,int samples) noexcept
{render(left,right,samples,nullptr,0);}
void AudioEngine::render(float* left,float* right,int samples,const float* const* inputs,int inputCount) noexcept
{
    auto* dj=djIfCreated();if(dj && !dj->active())dj=nullptr;
    renderInternal(left,right,samples,inputs,inputCount,dj,nullptr,nullptr);
}
void AudioEngine::setAudioOutputCount(unsigned count,bool running) noexcept
{
    count=std::min(count,32u);const auto state=count|(running && count?256u:0u);audioOutputState_.store(state,std::memory_order_release);
    if(auto* dj=djIfCreated())dj->setDeviceOutputs(count,(state&256u)!=0);
}
void AudioEngine::renderOutputs(float* const* outputs,int count,int samples,const float* const* inputs,int inputCount) noexcept
{
    diagnostics::RealtimeScope realtimeScope;
    if(samples<0 || samples>8192 || count<0 || count>128 || (count && !outputs)){fault_=RenderFault::invalidBuffer;setPlaying(false);panic();return;}
    std::array<float*,32> active{};unsigned available=0;
    for(int c=0;c<count;++c)if(outputs[c]){std::fill_n(outputs[c],samples,0.f);if(available<active.size())active[available++]=outputs[c];}
    auto* dj=djIfCreated();if(dj && !dj->active())dj=nullptr;
    unsigned master=0;float* cueLeft=nullptr;float* cueRight=nullptr;
    if(dj)
    {
        dj->setDeviceOutputs(available,(audioOutputState_.load(std::memory_order_acquire)&256u)!=0);
        const auto route=dj->routing();master=route.actualMasterPair*2;
        if(route.cueAvailable){cueLeft=active[route.cuePair*2];cueRight=active[route.cuePair*2+1];}
    }
    if(available==1)
    {
        renderInternal((*monoOutputs_)[0].data(),(*monoOutputs_)[1].data(),samples,inputs,inputCount,dj,nullptr,nullptr);
        for(int n=0;n<samples;++n)active[0][n]=.5f*((*monoOutputs_)[0][n]+(*monoOutputs_)[1][n]);
    }
    else renderInternal(available?active[master]:nullptr,available>1?active[master+1]:nullptr,samples,inputs,inputCount,dj,cueLeft,cueRight);
}
void AudioEngine::renderInternal(float* left,float* right,int samples,const float* const* inputs,int inputCount,DjEngine* dj,float* cueLeft,float* cueRight) noexcept
{
    // All packets have already been authenticated/decoded on the control owner.
    // A bounded SPSC queue and fixed stack pointers are the entire RT interface.
    if(samples<0 || !left || !right || inputCount<0 || inputCount>128 || !prepared_.load())
    {renderSegment(left,right,samples,inputs,inputCount,dj,cueLeft,cueRight);return;}
    const auto start=transportMicroseconds();int rendered=0;unsigned budget=0;
    ScheduledTransport action;
    while(budget++<64 && scheduledTransport_.peek(action))
    {
        if(action.epoch!=transportEpoch_.load(std::memory_order_acquire))
        {scheduledTransport_.pop(action);transportCancelled_.fetch_add(1);continue;}
        const auto delta=(double(action.atMicroseconds)-double(start))*rate_/1000000.0;
        if(delta>samples)break;
        const auto boundary=std::clamp(int(std::max(0.0,std::ceil(delta))),rendered,samples);
        if(boundary>rendered)
        {
            std::array<const float*,128> offset{};if(inputs)for(int n=0;n<inputCount;++n)offset[n]=inputs[n]?inputs[n]+rendered:nullptr;
            renderSegmentUs_=start+std::uint64_t(rendered*1000000.0/rate_);
            renderSegment(left+rendered,right+rendered,boundary-rendered,inputs?offset.data():nullptr,inputCount,dj,cueLeft?cueLeft+rendered:nullptr,cueRight?cueRight+rendered:nullptr);
            rendered=boundary;
        }
        scheduledTransport_.pop(action);
        const auto late=std::max(0.0,double(start)+rendered*1000000.0/rate_-double(action.atMicroseconds));
        if(late>1000000.0/rate_){transportLate_.fetch_add(1);transportMaxLateUs_.store(std::max(transportMaxLateUs_.load(),late));}
        transportDiscontinuity_.fetch_add(1,std::memory_order_relaxed);clickTick_=-1;clickAge_=1;tick_=action.tick;playing_.store(action.playing,std::memory_order_release);actualPlaying_=action.playing;captureLoopSuspended_.store(action.suspendLoop,std::memory_order_release);
        seenSeek_=seekMailbox_.load(std::memory_order_acquire);seenPanic_=panicSerial_.load(std::memory_order_acquire);
        cancelMixerWrite();cancelSession();resetEvents(true);position_.store(tick_);
        acknowledgedSeek_.store(seenSeek_,std::memory_order_release);transportApplied_.store(action.sequence,std::memory_order_release);
    }
    // A zero-frame call is also a control boundary: adopt a prepared graph,
    // publish the input clock and apply pending play/seek state without PCM.
    if(rendered<samples || samples==0)
    {
        std::array<const float*,128> offset{};if(inputs)for(int n=0;n<inputCount;++n)offset[n]=inputs[n]?inputs[n]+rendered:nullptr;
        renderSegmentUs_=start+std::uint64_t(rendered*1000000.0/rate_);
        renderSegment(left+rendered,right+rendered,samples-rendered,inputs?offset.data():nullptr,inputCount,dj,cueLeft?cueLeft+rendered:nullptr,cueRight?cueRight+rendered:nullptr);
    }
    transportSnapshotSerial_.fetch_add(1,std::memory_order_acq_rel);
    transportPositionTick_.store(tick_,std::memory_order_relaxed);
    transportPositionTime_.store(start+std::uint64_t(samples*1000000.0/rate_),std::memory_order_relaxed);
    transportSnapshotSerial_.fetch_add(1,std::memory_order_release);
}
std::uint64_t AudioEngine::transportMicroseconds() noexcept
{return std::uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
bool AudioEngine::scheduleTransport(ScheduledTransport action) noexcept
{
    const auto epoch=transportEpoch_.load(std::memory_order_acquire);if(projectBarrier())return false;
    if(!std::isfinite(action.tick) || action.tick<0 || action.tick>model::maxTimelineTicks || !action.atMicroseconds)return false;
    action.epoch=epoch;return scheduledTransport_.push(action);
}
void AudioEngine::cancelScheduledTransport() noexcept{transportEpoch_.fetch_add(1,std::memory_order_acq_rel);}
TransportTiming AudioEngine::transportTiming() const noexcept
{
    for(unsigned retry=0;retry<3;++retry)
    {
        const auto before=transportSnapshotSerial_.load(std::memory_order_acquire);if(before&1)continue;
        const auto tick=transportPositionTick_.load(std::memory_order_relaxed);const auto time=transportPositionTime_.load(std::memory_order_relaxed);
        if(before==transportSnapshotSerial_.load(std::memory_order_acquire))return {transportApplied_.load(),transportLate_.load(),transportCancelled_.load(),time,transportMaxLateUs_.load(),tick};
    }
    return {transportApplied_.load(),transportLate_.load(),transportCancelled_.load(),0,transportMaxLateUs_.load(),0};
}
float AudioEngine::metronomeSample() noexcept
{
    if(!metronomeEnabled() || !metronomeLocalOutput() || offlineOutput_ || modelOnly_.load(std::memory_order_relaxed))
    {clickTick_=-1;clickAge_=1;return 0;}
    auto meter=graph_->baseMeter;model::Tick origin=0;
    const auto it=std::upper_bound(graph_->meters.begin(),graph_->meters.end(),tick_,[](double t,const auto& m){return t<m.tick;});
    if(it!=graph_->meters.begin()){meter=(it-1)->meter;origin=(it-1)->tick;}
    const auto beatLength=3840.0/meter.denominator;
    const auto beat=model::Tick(std::floor((tick_-origin+1e-7)/beatLength));
    const bool boundary=std::abs(tick_-origin-beat*beatLength)<960.0*400/(60*rate_)+1e-7;
    if((clickTick_<0 || beat!=clickBeat_ || origin!=clickMeterTick_ || tick_<clickTick_) && (clickTick_>=0 || boundary))
    {clickAge_=0;clickFrequency_=beat%meter.numerator==0?1600:1000;}
    clickTick_=tick_;clickBeat_=beat;clickMeterTick_=origin;
    const auto age=clickAge_;clickAge_+=1/rate_;
    return age<.035?float(.18*std::sin(6.283185307179586*clickFrequency_*age)*std::exp(-age*150)):0.f;
}
void AudioEngine::renderSegment(float* left,float* right,int samples,const float* const* inputs,int inputCount,DjEngine* dj,float* cueLeft,float* cueRight) noexcept
{
    diagnostics::RealtimeScope realtimeScope;
    if(samples<0){fault_.store(RenderFault::invalidBuffer);setPlaying(false);panic();return;}
    if(left)std::fill_n(left,samples,0.0f);if(right)std::fill_n(right,samples,0.0f);
    if(samples && (!left || !right)){fault_.store(RenderFault::invalidBuffer);setPlaying(false);panic();return;}
    adoptGraph();receiveInstrumentPreview();
    if(projectBarrier())
    {
        if(!projectBarrierSeen_){panic();resetEvents(true);prepareMixer();publishMixer();projectBarrierSeen_=true;}
        flushLiveMidi();actualPlaying_=false;playing_.store(false);peakL_=0;peakR_=0;
        if(cueLeft)std::fill_n(cueLeft,samples,0.f);if(cueRight)std::fill_n(cueRight,samples,0.f);
        deviceFrame_+=samples;return;
    }
    projectBarrierSeen_=false;
    if(resetArranger_.exchange(false,std::memory_order_acq_rel)){sessionMode_=false;cancelSession(false);panic();}
    const auto mailbox=seekMailbox_.load(std::memory_order_acquire);const auto panicStamp=panicSerial_.load(std::memory_order_acquire);
    bool reset=false;
    if(mailbox!=seenSeek_){transportDiscontinuity_.fetch_add(1,std::memory_order_relaxed);clickTick_=-1;clickAge_=1;seenSeek_=mailbox;tick_=static_cast<std::uint32_t>(mailbox);reset=true;}
    const auto desired=playing_.load(std::memory_order_acquire);
    if(panicStamp!=seenPanic_ || reset || actualPlaying_!=desired)
    {
        if(clusterStream_->qaTraceEnabled())
            clusterStream_->traceCallback(QaAudioTraceEntry::Stage::transport,transportMicroseconds(),0,0,0,0,
                unsigned(desired) | (unsigned(reset)<<1) | (unsigned(panicStamp!=seenPanic_)<<2));
        clickTick_=-1;clickAge_=1;if(reset)cancelMixerWrite();else if(!desired)cancelMixerWrite(true);seenPanic_=panicStamp;
        actualPlaying_=desired;if(reset || !desired)cancelSession();resetEvents(reset);
    }
    if(dj)
    {
        if(!djRendering_){panic();flushLiveMidi();djRendering_=true;}
        discardDjMidi();
        // DJ decks have independent clocks. Never advance the DAW playhead here.
        if(prepared_.load() && rate_>0)dj->render(left,right,samples,rate_,cueLeft,cueRight);
        position_.store(tick_);acknowledgedSeek_.store(seenSeek_,std::memory_order_release);deviceFrame_+=samples;
        float l=0,r=0;for(int n=0;n<samples;++n){l=std::max(l,std::abs(left[n]));r=std::max(r,std::abs(right[n]));}peakL_=l;peakR_=r;return;
    }
    if(djRendering_){djRendering_=false;panicLiveMidi();}
    const bool loop=graph_ && graph_->songRegion.loop && graph_->songRegion.out>graph_->songRegion.in
        && !captureLoopSuspended_.load(std::memory_order_acquire) && !sessionMode_;
    if(loop && actualPlaying_ && (tick_<graph_->songRegion.in || tick_>=graph_->songRegion.out))
    {transportDiscontinuity_.fetch_add(1,std::memory_order_relaxed);tick_=double(graph_->songRegion.in);resetEvents(true);}
    if(loop && graphTickSeconds(*graph_,double(graph_->songRegion.out))-graphTickSeconds(*graph_,tick_)<.5)
        for(std::size_t i=0;i<graph_->audio.size();++i){const auto& r=graph_->audio[i];if(r.audio->stream && r.loopEndFrames)r.audio->stream->prefetchFrame(r.loopStartFrames,static_cast<std::uint32_t>(samplerStreamConsumerSlots+i));}
    publishInputClock();publishArranger();
    // Project positions are integer PPQ ticks (formats 1--14). Start on the
    // nearest sample to the next representable tick, also when Record is pressed
    // during playback; subsequent blocks are contiguous without re-quantisation.
    auto captureTick=tick_;int inputSkip=0;
    if(graph_ && rate_>0 && audioRecorder_.status().phase==RecordingPhase::ready)
    {
        captureTick=std::ceil(tick_-1e-7);
        inputSkip=static_cast<int>(std::clamp(std::llround((graphTickSeconds(*graph_,captureTick)-graphTickSeconds(*graph_,tick_))*rate_),0LL,static_cast<long long>(std::max(0,samples))));
    }
    audioRecorder_.capture(inputs,inputCount,samples,captureTick,actualPlaying_ && prepared_.load() && graph_ && renderSegmentUs_>=captureStartUs_.load(std::memory_order_acquire),inputSkip);
    const auto inputRoute=audioInputRoute_.load();const auto inputTrack=audioInputTrack_.load();
    const unsigned first=inputRoute&127, inputChannels=(inputRoute>>8)&3;
    const bool inputValid=inputTrack && inputs && inputChannels>0 && inputChannels<=2 && inputCount>=0 && first+inputChannels<=static_cast<unsigned>(inputCount)
        && inputs[first] && (inputChannels==1 || inputs[first+1]);
    auto inputSample=[&](unsigned c,int n) noexcept {if(!inputValid)return 0.0f;const auto v=inputs[first+(inputChannels==1?0:c)][n];return std::isfinite(v)?v:0.0f;};
    float inL=0,inR=0;for(int n=0;n<samples;++n){inL=std::max(inL,std::abs(inputSample(0,n)));inR=std::max(inR,std::abs(inputSample(1,n)));}
    inputPeakL_.store(inL);inputPeakR_.store(inR);
    std::size_t inputTrackIndex=model::maxTracks;
    if(graph_ && inputValid && (inputRoute&1024))for(std::size_t i=0;i<graph_->tracks.size();++i)if(graph_->tracks[i].id==inputTrack){inputTrackIndex=i;break;}
    auto monitorInput=[&](int n) noexcept {if(inputTrackIndex<model::maxTracks)routeMixerSample(inputTrack,inputTrackIndex,inputSample(0,n),inputSample(1,n),1,1);};
    receiveControlPreviews();receiveMixerGestures();receiveLaunches();if(!actualPlaying_)applyLaunches();arrangerBlock();if(graph_)clusterStream_->begin(*graph_,actualPlaying_);receiveLiveMidi();arrangerBlock();
    if(!prepared_.load() || !rate_ || !graph_ || !actualPlaying_){position_.store(tick_);acknowledgedSeek_.store(seenSeek_,std::memory_order_release);peakL_.store(0);peakR_.store(0);if(graph_){for(int n=0;n<samples;++n){beginMixerSample();if(prepared_.load() && rate_){renderStoppedVoices();monitorInput(n);}const auto out=finishMixerSample();if(transitionRemaining_)--transitionRemaining_;left[n]=out[0];right[n]=out[1];++deviceFrame_;}}else deviceFrame_+=samples;activeVoices_.store(static_cast<std::size_t>(std::count_if(voices_.begin(),voices_.end(),[](const auto& v){return v.active && !v.releasing && !v.sustained;})));publishMixer();return;}
    float peakLeft=0,peakRight=0;std::size_t events=0,midiBytes=0;
    const auto ticksPerSample=graph_->tempoSegments.empty()?graph_->tempo*960/(60*rate_):graph_->tempoSegments.front().ticksPerSecond/rate_;
    auto positionAt=[&](std::uint64_t frames)
    {
        if(graph_->tempoSegments.size()<=1)return originTick_+frames*ticksPerSample;
        const auto seconds=originSeconds_+frames/rate_;
        while(tempoIndex_+1<graph_->tempoSegments.size() && graph_->tempoSegments[tempoIndex_+1].seconds<=seconds+1e-12)++tempoIndex_;
        const auto& segment=graph_->tempoSegments[tempoIndex_];return segment.tick+(seconds-segment.seconds)*segment.ticksPerSecond;
    };
    for(int sample=0;sample<samples;++sample)
    {
        tick_=positionAt(segmentFrames_);
        if(loop && !sessionMode_ && tick_>=graph_->songRegion.out-1e-7)wrapLoop();
        if(tick_>=model::maxTimelineTicks){tick_=model::maxTimelineTicks;setPlaying(false);actualPlaying_=false;panic();break;}
        if(offlineEnd_ && !offlineEnded_ && tick_>=offlineEnd_-1e-7)
        {
            offlineEnded_=true;resetSink();
            for(auto& voice:voices_)if(voice.active)releaseVoice(voice);
            for(const auto& track:graph_->tracks)if(track.instrument)track.instrument->releaseAll();
        }
        if(graph_->arranger.enabled)arrangerStep();applyLaunches();
        if(sessionMode_)renderSession(events,midiBytes);
        while(!offlineEnded_ && !sessionMode_ && nextEvent_<graph_->events.size() && graph_->events[nextEvent_].tick<=tick_+1.0e-7)
        {
            if(!dispatchEvent(*graph_,graph_->events[nextEvent_++],events,midiBytes)){fault_.store(RenderFault::eventOverload);setPlaying(false);actualPlaying_=false;panic();break;}
        }
        if(!actualPlaying_)break;
        beginMixerSample();
        for(std::size_t i=0;i<voiceExtent_;++i)
        {
            auto mix=[&](Voice& voice)
            {if(voice.active){const auto value=renderVoice(voice);routeMixerSample(voice.trackId,voice.track,value*voice.midiLeft,value*voice.midiRight,voice.left,voice.right);}};
            mix(voices_[i]);mix(tails_[i]);
        }
        while(voiceExtent_ && !voices_[voiceExtent_-1].active && !tails_[voiceExtent_-1].active)--voiceExtent_;
        for(std::size_t i=0;i<residualExtent_;++i)
        {
            auto& residual=residuals_[i];
            if(residual.remaining)
            {
                routeMixerSample(residual.trackId,residual.track,residual.left,residual.right,residual.gainLeft,residual.gainRight);
                if(--residual.remaining==0)residual={};
                else{residual.left-=residual.stepLeft;residual.right-=residual.stepRight;}
            }
        }
        while(residualExtent_ && !residuals_[residualExtent_-1].remaining)--residualExtent_;
        for(const auto& track:graph_->tracks)if(track.instrument)
        {
            auto gain=1.0;if(transitionGraph_ && std::none_of(transitionGraph_->tracks.begin(),transitionGraph_->tracks.end(),[&](const auto& old){return old.instrument.get()==track.instrument.get();}))gain=1.0-double(transitionRemaining_)/releaseFrames_;
            const auto out=track.instrument->render();routeMixerSample(track.id,static_cast<std::size_t>(&track-graph_->tracks.data()),out[0]*gain,out[1]*gain,track.left,track.right);
        }
        if(transitionGraph_ && transitionRemaining_)
        {
            const auto gain=double(transitionRemaining_)/releaseFrames_;
            for(const auto& old:transitionGraph_->tracks)
            {
                if(old.instrument && std::none_of(graph_->tracks.begin(),graph_->tracks.end(),[&](const auto& next){return old.instrument.get()==next.instrument.get();})){const auto out=old.instrument->render();routeMixerSample(old.id,model::maxTracks,out[0]*gain,out[1]*gain,old.left,old.right);}
                if(old.pluginInstrument.processor && std::none_of(graph_->tracks.begin(),graph_->tracks.end(),[&](const auto& next){return next.pluginInstrument.processor==old.pluginInstrument.processor;})){float l=0,r=0;PluginContext context{tick_,graph_->tempo,rate_,graph_->baseMeter,deviceFrame_,false,graphTickSeconds(*graph_,tick_),transitionGraph_->revision};old.pluginInstrument.process(l,r,context);routeMixerSample(old.id,model::maxTracks,l*gain,r*gain,old.left,old.right);}
            }
            --transitionRemaining_;
        }
        for(std::size_t i=0;!sessionMode_ && i<graph_->audio.size();++i)
        {
            const auto& region=graph_->audio[i];auto& state=regions_[i];
            if(offlineEnded_ || tick_<region.start || tick_>=region.end){state.active=false;regionCursors_[i].reset();continue;}
            if(!state.active){state.active=true;state.frame=region.offsetFrames+std::max(0.0,(graphTickSeconds(*graph_,tick_)-graphTickSeconds(*graph_,double(region.start)))*region.audio->sampleRate);}
            const auto& data=*region.audio;
            if(state.frame<region.offsetFrames+region.lengthFrames && state.frame<data.frames)
            {
                const auto frame=static_cast<std::uint64_t>(state.frame),next=std::min(frame+1,region.offsetFrames+region.lengthFrames-1);const auto frac=state.frame-frame;
                std::array<float,2> x{},y{};bool ready=true;
                if(data.stream)
                {
                    ready=regionCursors_[i].read(*data.stream,frame,next,static_cast<std::uint32_t>(samplerStreamConsumerSlots+i),x,y,loop?region.loopStartFrames:0,loop?region.loopEndFrames:0);
                }
                else for(unsigned ch=0;ch<2;++ch){const auto c=data.channels==1?0:ch;x[ch]=data.samples[frame*data.channels+c];y[ch]=data.samples[next*data.channels+c];}
                if(ready)routeMixerSample(graph_->tracks[region.track].id,region.track,(x[0]*(1-frac)+y[0]*frac)*region.gain,(x[1]*(1-frac)+y[1]*frac)*region.gain,1,1);
            }
            state.frame+=static_cast<double>(data.sampleRate)/rate_;
        }
        monitorInput(sample);
        const auto output=finishMixerSample();const auto click=metronomeSample();const auto outL=offlineOutput_?output[0]:std::clamp(output[0]+click,-1.f,1.f),outR=offlineOutput_?output[1]:std::clamp(output[1]+click,-1.f,1.f);
        left[sample]=outL;right[sample]=outR;peakLeft=std::max(peakLeft,std::abs(outL));peakRight=std::max(peakRight,std::abs(outR));
        ++segmentFrames_;++deviceFrame_;
    }
    if(actualPlaying_)
    {
        tick_=positionAt(segmentFrames_);
        if(loop && !sessionMode_ && tick_>=graph_->songRegion.out-1e-7)wrapLoop();
    }
    position_.store(tick_,std::memory_order_relaxed);acknowledgedSeek_.store(seenSeek_,std::memory_order_release);peakL_.store(peakLeft);peakR_.store(peakRight);
    publishMixer();
    std::size_t count=0;for(const auto& voice:voices_)count+=voice.active && !voice.releasing && !voice.sustained;activeVoices_.store(count,std::memory_order_relaxed);
}
}
