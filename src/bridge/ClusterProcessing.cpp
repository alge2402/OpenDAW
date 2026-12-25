#include "ClusterProcessing.h"
#include "ClusterSecurity.h"
#include "ClusterStatePatch.h"
#include "ClusterMeters.h"
#include <opendaw/engine/AudioExport.h>
#include <opendaw/model/Diagnostics.h>
#include <condition_variable>
#include <deque>
#include <cmath>
namespace opendaw::bridge::cluster
{
Json clockPayload(const model::ProjectState& p)
{
    auto tempo=array(),meter=array();for(const auto& t:p.tempoMap)tempo.append(object({{"tick",id(std::uint64_t(t.tick))},{"us",int(t.microseconds)}}));
    for(const auto& m:p.meterMap)meter.append(object({{"tick",id(std::uint64_t(m.tick))},{"n",m.meter.numerator},{"d",m.meter.denominator},{"c",m.clocks},{"t",m.thirtySeconds}}));
    return object({{"tempo",p.tempoBpm},{"n",p.timeSignature.numerator},{"d",p.timeSignature.denominator},{"tempos",tempo},{"meters",meter}});
}
bool applyClock(model::ProjectState& p,const Json& v)
{
    auto integer=[](const Json& x,int a,int b){return x.isInt() && int(x)>=a && int(x)<=b;};
    if(!(v["tempo"].isDouble() || v["tempo"].isInt()) || !std::isfinite(double(v["tempo"])) || double(v["tempo"])<20 || double(v["tempo"])>400 || !integer(v["n"],1,32) || !integer(v["d"],1,32) || !v["tempos"].isArray() || !v["meters"].isArray() || v["tempos"].size()>65536 || v["meters"].size()>65536)return false;
    const auto old=p.timeSignature;const model::TimeSignature signature{int(v["n"]),int(v["d"])};
    for(auto& t:p.tracks){for(auto& c:t.clips){const auto tick=model::toTicks(c.position,old);if(!tick)return false;c.position=model::fromTicks(*tick,signature);}for(auto& c:t.audioClips){const auto tick=model::toTicks(c.position,old);if(!tick)return false;c.position=model::fromTicks(*tick,signature);}}
    p.tempoBpm=double(v["tempo"]);p.timeSignature=signature;p.tempoMap.clear();p.meterMap.clear();
    for(const auto& t:*v["tempos"].getArray()){std::uint64_t tick{};if(!unsignedId(t["tick"],tick) || tick>std::uint64_t(model::maxTimelineTicks) || !integer(t["us"],1,0xffffff))return false;p.tempoMap.push_back({model::Tick(tick),std::uint32_t(int(t["us"]))});}
    for(const auto& m:*v["meters"].getArray()){std::uint64_t tick{};if(!unsignedId(m["tick"],tick) || tick>std::uint64_t(model::maxTimelineTicks) || !integer(m["n"],1,32) || !integer(m["d"],1,32) || !integer(m["c"],1,255) || !integer(m["t"],1,255))return false;p.meterMap.push_back({model::Tick(tick),{int(m["n"]),int(m["d"])},int(m["c"]),int(m["t"])});}
    // Audio windows retain real duration when the master's clock differs.
    for(auto& t:p.tracks)for(auto& c:t.audioClips){const auto ticks=model::audioDurationTicks(p,c.position,model::audioClipFrames(c),c.sourceSampleRate);if(!ticks)return false;c.lengthTicks=*ticks;}
    return model::validProject(p);
}
juce::String workerMasterDigest(const model::ProjectState& project)
{
    auto curves=array();for(const auto& lane:project.master.automation)
    {
        auto points=array();for(const auto& p:lane.points)points.append(object({{"tick",id(std::uint64_t(p.tick))},{"value",p.value},{"type",int(p.curveType)},{"amount",p.curveAmount}}));
        curves.append(object({{"enabled",lane.enabled},{"points",points}}));
    }
    auto solo=array();std::vector<model::ObjectId> soloIds;for(const auto& t:project.tracks)if(t.mixer.solo)soloIds.push_back(t.id);std::sort(soloIds.begin(),soloIds.end());for(auto track:soloIds)solo.append(id(track));
    return stateDigest(object({{"volume",project.master.volume},{"pan",project.master.pan},{"mode",int(project.master.automationMode)},{"curves",curves},{"solo",solo}}));
}
juce::String musicalDigest(const Json& state){return stateDigest(object({{"tracks",state["tracks"]},{"clock",state["clock"]},{"workerMaster",state["workerMaster"]}}));}
struct Processing::Budget {std::mutex mutex;std::uint64_t reserved{};};
struct Processing::Session:private juce::Thread
{
    std::filesystem::path root;std::shared_ptr<Budget> budget;std::mutex mutex;std::condition_variable wake;Configuration configuration;
    struct LiveRequest {engine::ClusterAudioRequest audio;std::uint64_t enqueuedUs{};};
    std::deque<LiveRequest> requests;juce::String renderRequest;std::deque<Output> output;
    std::deque<engine::ClusterMidiMessage> midi;
    struct MixerUpdate {std::shared_ptr<const engine::AudioEngine::OfflineTrackMixer> mixer;std::uint64_t change;};
    std::optional<MixerUpdate> mixerUpdate;
    std::uint64_t revision{1};std::stop_source cancellation,lifetime;
    std::uint64_t lastEpoch{},lastFrame{};bool haveRequest{};
    std::atomic<double> maxLiveMs{},steadyMaxMs{},totalLiveMs{},totalSinkMs{},maxGraphMs{},peak{},energy{},lastPeak{},lastRms{},lastRate{};
    std::atomic<std::uint64_t> liveBlocks{},sentBlocks{},failures{},suppressed{},sampleCount{},graphBuilds{};
    // Published by the detached render owner, read by the control owner.
    engine::DspMonitorSnapshot liveDsp;
    engine::SpscRing<engine::QaAudioTraceEntry,2048> trace;
    std::atomic<unsigned> traceDropped{};
    void traceEvent(const engine::QaAudioTraceEntry& event) noexcept
    {if(!trace.push(event))traceDropped.fetch_add(1,std::memory_order_relaxed);}
    explicit Session(std::filesystem::path p,std::shared_ptr<Budget> b):Thread("C34 worker processing"),root(std::move(p)),budget(std::move(b)){if(!startThread(Priority::high))throw std::runtime_error("processingThread");}
    ~Session(){cancellation.request_stop();lifetime.request_stop();wake.notify_all();waitForThreadToExit(-1);for(const auto& value:output)if(!value.path.empty()){std::error_code ec;std::filesystem::remove(std::filesystem::u8path(value.path),ec);}}
    void run() override{run(lifetime.get_token());}
    void emit(Output value)
    {
        std::lock_guard lock(mutex);
        if(value.request.isNotEmpty() && value.path.empty() && value.error.isEmpty())for(auto& old:output)if(old.request==value.request && old.path.empty() && old.error.isEmpty()){old=std::move(value);return;}
        if(output.size()>=128)output.pop_front();output.push_back(std::move(value));
    }
    void run(std::stop_token stop)
    {
        std::unique_ptr<engine::AudioEngine> audio;std::uint64_t currentRevision{},epoch{},nextFrame{},connection{};double rate{},lastTick{};bool sinkFailed=true;
        std::uint64_t failedRevision{};double failedRate{};unsigned consecutiveFailures{};
        auto retryAt=std::chrono::steady_clock::time_point{};
        double meterSent{},priorGain{},lastDspReport{};
        std::optional<engine::DspModeConfig> appliedMode;
        engine::DspCategories appliedCategories;
        bool dspNeedsRefresh=true;
        std::shared_ptr<const engine::AudioEngine::OfflineTrackMixer> appliedMixer;
        while(!stop.stop_requested())
        {
            Configuration c;std::optional<engine::ClusterAudioRequest> request;std::vector<engine::ClusterMidiMessage> events;juce::String render;std::uint64_t serial{},enqueuedUs{};std::stop_token cancelled;
            std::optional<MixerUpdate> mix;
            {std::unique_lock lock(mutex);wake.wait_for(lock,std::chrono::milliseconds(20),[&]{return stop.stop_requested() || !requests.empty() || renderRequest.isNotEmpty();});if(stop.stop_requested())break;if(!configuration.project || requests.empty() && renderRequest.isEmpty())continue;c=configuration;serial=revision;cancelled=cancellation.get_token();if(!requests.empty()){request=requests.front().audio;enqueuedUs=requests.front().enqueuedUs;requests.pop_front();mix=mixerUpdate;for(auto it=midi.begin();it!=midi.end();)if(it->epoch<request->epoch)it=midi.erase(it);else if(it->epoch==request->epoch && it->frame<=request->frame){if(!request->loopFrame || it->frame>=request->loopFrame)events.push_back(*it);it=midi.erase(it);}else ++it;}else{render=renderRequest;renderRequest.clear();}}
            // Retain the first precise failure in status. Retry off-thread with a
            // bounded backoff; project edits/rate changes immediately invalidate it.
            if(request && serial==failedRevision && request->sampleRate==failedRate && std::chrono::steady_clock::now()<retryAt)
            {++suppressed;continue;}
            const auto reportPhase=[&](const char* phase,const juce::String& error={})
            {
                if(!request || !c.audioSink)return;
                Output status;
                status.error=error;
                status.liveEpoch=request->epoch;
                status.connection=c.connection;
                status.channelSequence=c.channelSequence;
                status.livePhase=phase;
                emit(std::move(status));
            };
            std::string failureCode="graphBuild";
            try
            {
                if(cancelled.stop_requested())continue;
                if(request)
                {
                    const auto started=juce::Time::getMillisecondCounterHiRes();
                    const auto& r=*request;const bool rebuilding=!audio || serial!=currentRevision || rate!=r.sampleRate;
                    if(rebuilding)
                    {
                        reportPhase("workerGraphBuilding");
                        diagnostics::record("cluster_dsp","LIVE_GRAPH_BEGIN",{},"revision="+std::to_string(serial)+" rate="+std::to_string(r.sampleRate));
                        const auto graphStarted=juce::Time::getMillisecondCounterHiRes();++graphBuilds;
                        auto project=engine::clusterProcessingProject(*c.project,c.channel,false);
                        auto validate=[&](const engine::GraphReadiness& readiness)
                        {
                            for(const auto& issue:readiness.issues)
                            {
                                const auto source=std::find_if(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.id==issue.track;});
                                const auto name=source==project.tracks.end()?std::string("Master"):engine::graphAssetName(source->name);
                                diagnostics::record("cluster_dsp","GRAPH_RESOURCE",{},"track="+std::to_string(issue.track)+" name="+name+" resource="+std::to_string(issue.resource)+" type="+issue.type+" asset="+issue.asset+" category="+issue.category+" revision="+std::to_string(serial)+" rate="+std::to_string(r.sampleRate)+" phase=liveBuild fallback="+(issue.fallback?"localSineAvailable;clusterFallbackDisabled":"none")+" ready="+(readiness.ready()?"true":"false"));
                            }
                            maxGraphMs.store(std::max(maxGraphMs.load(),juce::Time::getMillisecondCounterHiRes()-graphStarted));
                            if(!readiness.ready()){failureCode=readiness.failure;throw std::runtime_error("graphNotReady");}
                        };
                        if(audio && rate==r.sampleRate)
                        {
                            const auto latency=audio->outputLatency();audio->setPluginFactory(c.factory);
                            if(!audio->submitProject(std::make_shared<model::ProjectState>(project),serial))throw std::runtime_error("graph");
                            // Revocation can run on the message thread while a native plugin
                            // waits for that same thread. Cancel the nested graph job before
                            // joining this session, including cancellation before registration.
                            std::stop_callback cancelGraph(cancelled,[&]{audio->cancelGraphBuild();});
                            if(!audio->waitForGraph(serial,std::chrono::seconds(3),cancelled)){const auto status=audio->buildStatus();if(status->revision==serial && !status->readiness.ready())failureCode=status->readiness.failure;throw std::runtime_error("graph");}
                            audio->render(nullptr,nullptr,0);if(audio->outputLatency()!=latency)epoch=0;
                            validate(audio->buildStatus()->readiness);
                        }
                        else
                        {
                            failureCode="audioStart";audio=std::make_unique<engine::AudioEngine>();if(!audio->prepare(r.sampleRate)){failureCode="sampleRate";throw std::runtime_error("sampleRate");}failureCode="graphBuild";
                            engine::AssetCache cache;cache.streaming=audio->streamingCache();auto graph=engine::buildRenderGraph(project,serial,cache,cancelled);
                            if(!graph.graph){failureCode=graph.category;throw std::runtime_error("graph");}engine::compilePlugins(*graph.graph,project,c.factory.get(),r.sampleRate,cancelled);
                            validate(graph.graph->readiness);failureCode="audioStart";if(!audio->installOfflineGraph(std::move(graph.graph)))throw std::runtime_error("audioStart");epoch=0;
                        }
                        currentRevision=serial;rate=r.sampleRate;failedRevision=0;consecutiveFailures=0;
                        audio->setOfflineTrackMixer({});
                        appliedMixer.reset();
                        for(const auto& track:project.tracks)if(track.id==c.channel){priorGain=track.mixer.volume;break;}
                        for(const auto& t:project.tracks)
                        {
                            const auto font=std::find_if(project.soundFonts.begin(),project.soundFonts.end(),[&](const auto& f){return f.id==t.instrument.soundFontId;});
                            const auto type=t.instrument.kind==model::InstrumentKind::soundFont?"soundFont":t.instrument.kind==model::InstrumentKind::sampler?"sampler":"sine";
                            diagnostics::record("cluster_dsp","GRAPH_TRACK_READY",{},"track="+std::to_string(t.id)+" name="+engine::graphAssetName(t.name)+" type="+type+" asset="+(font==project.soundFonts.end()?std::string{}:engine::graphAssetName(font->path))+" font="+std::to_string(t.instrument.soundFontId)+" bank="+std::to_string(t.instrument.bank)+" program="+std::to_string(t.instrument.program)+" revision="+std::to_string(serial)+" rate="+std::to_string(rate)+" phase=liveBuild fallback=none ready=true");
                        }
                        dspNeedsRefresh=true;
                        reportPhase("workerGraphReady");
                        diagnostics::record("cluster_dsp","LIVE_GRAPH_READY",{},"revision="+std::to_string(serial)+" rate="+std::to_string(rate)+" phase=liveBuild ready=true");
                    }
                    if(mix && mix->mixer!=appliedMixer)
                    {
                        if(c.qaTrace)
                        {
                            engine::QaAudioTraceEntry event{engine::QaAudioTraceEntry::Stage::fader,
                                engine::AudioEngine::transportMicroseconds(),r.epoch,r.frame,r.track};
                            event.connection=c.connection;event.change=mix->change;event.graphRevision=currentRevision;
                            event.tick=r.tick;event.gainBefore=priorGain;event.gainAfter=mix->mixer->mix.volume;
                            traceEvent(event);
                        }
                        priorGain=mix->mixer->mix.volume;
                        appliedMixer=mix->mixer;
                        audio->setOfflineTrackMixer(appliedMixer);
                    }
                    failureCode="audioProcessing";auto block=engine::ClusterAudioBlock{r.track,r.epoch,r.frame};std::array<float,engine::clusterBlockFrames> left{},right{};
                    const bool newEpoch=epoch && epoch!=r.epoch;
                    if(newEpoch)
                    {
                        audio->setPlaying(false);
                        audio->render(nullptr,nullptr,0);
                    }
                    if(!r.playing && audio->isPlaying())
                    {
                        audio->setPlaying(false);
                        audio->render(nullptr,nullptr,0);
                    }
                    if(!audio->isPlaying() && (dspNeedsRefresh || appliedMode!=c.localDsp.realtime ||
                                               appliedCategories!=c.localDsp.categories))
                    {
                        failureCode="dspConfiguration";
                        if(!audio->configureClusterDsp(c.localDsp.realtime,c.localDsp.categories,
                                                       engine::clusterBlockFrames,stop))
                            throw std::runtime_error("Worker live DSP configuration");
                        appliedMode=c.localDsp.realtime;
                        appliedCategories=c.localDsp.categories;
                        dspNeedsRefresh=false;
                        lastDspReport=0;
                    }
                    if(audio->isPlaying()!=r.playing){audio->setPlaying(r.playing);audio->render(nullptr,nullptr,0);}
                    failureCode="audioProcessing";
                    // Natural master loops retain the aligned PCM epoch and
                    // monotonic sample frames. The private worker graph has no
                    // master loop region, so also follow its musical rewind.
                    const bool loopWrap=r.loopFrame || (r.playing && r.tick<lastTick);
                    const bool discontinuity=connection!=c.connection || epoch!=r.epoch || nextFrame!=r.frame || loopWrap;
                    if(discontinuity && !audio->seekOffline(r.tick))throw std::runtime_error("position");
                    for(const auto& event:events)
                    {
                        if(event.source==2){if((event.status&0xf0)==0x90 && event.second)audio->auditionNote(event.track,event.first,event.second,(event.status&15)+1);else audio->stopAudition();}
                        else if(!audio->sendLiveMidi(event.track,event.status,event.first,event.second,event.source))throw std::runtime_error("midiOverflow");
                        if(c.qaTrace)
                        {
                            engine::QaAudioTraceEntry row{engine::QaAudioTraceEntry::Stage::workerMidi,
                                engine::AudioEngine::transportMicroseconds(),r.epoch,r.frame,r.track,0,0,0,event.status};
                            row.connection=c.connection;row.graphRevision=currentRevision;row.tick=r.tick;row.change=event.frame;
                            traceEvent(row);
                        }
                    }
                    if(discontinuity)
                    {
                        // A worker renders against the master timeline, including DSP latency.
                        auto skip=audio->outputLatency();while(skip>0){const auto n=std::min(skip,int(left.size()));if(!audio->warmOfflineBlock(n,cancelled))throw std::runtime_error("streaming");audio->render(left.data(),right.data(),n);skip-=n;}
                    }
                    const auto blockStart=c.qaTrace?engine::AudioEngine::transportMicroseconds():0;
                    if(!audio->warmOfflineBlock(engine::clusterBlockFrames,cancelled))throw std::runtime_error("streaming");
                    const auto renderStart=c.qaTrace?engine::AudioEngine::transportMicroseconds():0;
                    audio->render(left.data(),right.data(),engine::clusterBlockFrames);
                    const auto renderEnd=c.qaTrace?engine::AudioEngine::transportMicroseconds():0;
                    const auto fault=audio->telemetry().fault;
                    const auto reportTime=juce::Time::getMillisecondCounterHiRes();
                    if(fault!=engine::RenderFault::none || reportTime-lastDspReport>=100)
                    {
                        const auto snapshot=audio->dspMonitorSnapshot();
                        std::lock_guard lock(mutex);
                        liveDsp=snapshot;
                        lastDspReport=reportTime;
                    }
                    if(fault==engine::RenderFault::dspDeadline)failureCode="dspDeadline";
                    if(cancelled.stop_requested() || !audio->offlinePluginsHealthy() || fault!=engine::RenderFault::none)
                        throw std::runtime_error("processing");
                    double blockPeak=0,blockEnergy=0;
                    for(unsigned n=0;n<engine::clusterBlockFrames;++n){if(!std::isfinite(left[n]) || !std::isfinite(right[n]))throw std::runtime_error("invalidAudio");block.pcm[n*2]=left[n];block.pcm[n*2+1]=right[n];blockPeak=std::max({blockPeak,std::abs(double(left[n])),std::abs(double(right[n]))});blockEnergy+=double(left[n])*left[n]+double(right[n])*right[n];}
                    lastPeak=blockPeak;lastRms=std::sqrt(blockEnergy/(engine::clusterBlockFrames*2));lastRate=rate;peak.store(std::max(peak.load(),blockPeak));energy.fetch_add(blockEnergy);sampleCount.fetch_add(engine::clusterBlockFrames*2);
                    const auto blockBudget=unsigned(engine::clusterBlockFrames*1000000.0/rate);
                    if(c.qaTrace)
                    {
                        engine::QaAudioTraceEntry row{engine::QaAudioTraceEntry::Stage::workerBlock,renderStart,r.epoch,r.frame,r.track,
                            engine::clusterBlockFrames,unsigned(renderEnd-renderStart),blockBudget,
                            unsigned(r.playing) | (unsigned(rebuilding)<<1) | (unsigned(discontinuity)<<2) | (unsigned(loopWrap)<<3),float(blockPeak)};
                        row.connection=c.connection;row.graphRevision=currentRevision;row.tick=r.tick;row.change=r.loopFrame;
                        traceEvent(row);
                    }
                    connection=c.connection;epoch=r.epoch;nextFrame=r.frame+engine::clusterBlockFrames;lastTick=r.tick;const auto duration=juce::Time::getMillisecondCounterHiRes()-started;maxLiveMs.store(std::max(maxLiveMs.load(),duration));if(!rebuilding)steadyMaxMs.store(std::max(steadyMaxMs.load(),duration));totalLiveMs.fetch_add(duration);++liveBlocks;const auto sinkStart=juce::Time::getMillisecondCounterHiRes();
                    // An epoch change can arrive while a plug-in is rendering.
                    // Avoid sending the completed old job after the new barrier.
                    {std::lock_guard lock(mutex);if(serial!=revision || r.epoch!=lastEpoch)continue;}
                    if(c.audioSink)
                    {
                        const bool ok=c.audioSink(block);
                        if(c.qaTrace)
                        {
                            engine::QaAudioTraceEntry row{engine::QaAudioTraceEntry::Stage::workerSend,
                                engine::AudioEngine::transportMicroseconds(),r.epoch,r.frame,r.track,engine::clusterBlockFrames,
                                unsigned(renderStart-blockStart),blockBudget,unsigned(ok),float(blockPeak)};
                            row.connection=c.connection;
                            row.change=enqueuedUs;
                            traceEvent(row);
                        }
                        if(ok)++sentBlocks;
                        if(!ok || sinkFailed){Output status;status.fingerprint=c.fingerprint;if(!ok)status.error="liveOverflow";emit(std::move(status));}
                        sinkFailed=!ok;
                    }
                    else{Output result;result.fingerprint=c.fingerprint;result.audio=std::move(block);emit(std::move(result));}totalSinkMs.fetch_add(juce::Time::getMillisecondCounterHiRes()-sinkStart);
                    const auto measured=juce::Time::getMillisecondCounterHiRes();
                    if(c.meterSink && measured-meterSent>=meterIntervalMs)
                    {
                        meterSent=measured;
                        // Never let optional telemetry failures cancel PCM or DSP.
                        try{Meters meters{r.epoch,r.frame,measured,true}; // Stopped transport still processes live MIDI/audition audio.
                            for(std::size_t i=0;i<audio->mixerChannelCount();++i){engine::MixerChannelState state;if(audio->mixerChannel(i,state))meters.channels.push_back(state);}
                            c.meterSink(meters);
                        }catch(...){}
                    }
                }
                else
                {
                    failureCode="renderFailed";detail::secureDirectory(root);const auto path=root/(juce::Uuid().toString().toStdString()+".wav");
                    engine::AudioExportOptions options;options.path=path;options.encoding=engine::WaveEncoding::float32;options.channels=2;options.sampleRate=48000;
                    options.offlineDsp=c.localDsp.offline;
                    options.dspCategories=c.localDsp.categories;
                    const auto project=engine::clusterProcessingProject(*c.project,c.channel,true);
                    const auto frames=model::tickToSeconds(project,double(model::songContentEnd(project)))*options.sampleRate;
                    if(!std::isfinite(frames) || frames<1 || frames>double((512ull<<20)/8-512))throw std::runtime_error("renderLimit");
                    const auto reservation=std::uint64_t(std::ceil(frames))*8+4096;
                    {std::lock_guard lock(budget->mutex);std::uint64_t used{};for(const auto& f:std::filesystem::directory_iterator(root))if(f.is_regular_file()){const auto bytes=f.file_size();if(bytes>(1ull<<30)-std::min<std::uint64_t>(used,1ull<<30))throw std::runtime_error("stagingLimit");used+=bytes;}if(used+budget->reserved+reservation>(1ull<<30))throw std::runtime_error("stagingLimit");budget->reserved+=reservation;}
                    struct Reservation {std::shared_ptr<Budget> budget;std::uint64_t bytes;~Reservation(){std::lock_guard lock(budget->mutex);budget->reserved-=bytes;}} reserved{budget,reservation};
                    auto result=engine::exportAudio(project,options,c.factory.get(),cancelled,[&](auto n,auto total){Output progress;progress.request=render;progress.fingerprint=c.fingerprint;progress.progress=total?double(n)/double(total):0;if(n==total || n%48000<64)emit(std::move(progress));});
                    Output done;done.request=render;done.fingerprint=c.fingerprint;done.progress=1;
                    if(!result.ok || cancelled.stop_requested()){done.error=cancelled.stop_requested()?"cancelled":"renderFailed";detail::writePrivate(root/"last-error.json",encode(object({{"error",done.error},{"detail",juce::String(result.message)}})).toStdString());std::error_code ec;std::filesystem::remove(path,ec);}else{const auto bytes=std::filesystem::file_size(path);if(bytes>(512ull<<20)){std::filesystem::remove(path);done.error="renderLimit";}else{const auto u=path.u8string();done.path={u.begin(),u.end()};}}
                    emit(std::move(done));
                }
            }
            catch(...)
            {
                try{throw;}catch(const std::bad_alloc&){failureCode="resourceLimit";}catch(...){}
                diagnostics::record("cluster_dsp",cancelled.stop_requested()?"PROCESSING_CANCELLED":"PROCESSING_FAILED",{},"category="+failureCode+" revision="+std::to_string(serial)+" rate="+std::to_string(request?request->sampleRate:48000)+" phase="+(request?"live":"render")+" ready=false suppressedTotal="+std::to_string(suppressed.load()));
                // Replacing a live graph intentionally cancels its old work.
                // That retired configuration must not report a startup failure
                // against the current session after a successful mixer edit.
                if(cancelled.stop_requested())continue;
                audio.reset();sinkFailed=true;++failures;
                if(request)
                {
                    if(failedRevision!=serial || failedRate!=request->sampleRate)consecutiveFailures=0;
                    failedRevision=serial;failedRate=request->sampleRate;++consecutiveFailures;
                    retryAt=std::chrono::steady_clock::now()+std::chrono::seconds(std::min(5u,consecutiveFailures));
                }
                reportPhase("workerGraphFailed",juce::String(failureCode));
                Output failed;failed.request=render;failed.fingerprint=c.fingerprint;failed.error=juce::String(failureCode);emit(std::move(failed));
            }
        }
    }
};
Processing::Processing(std::filesystem::path p):budget_(std::make_shared<Budget>()),root_(std::move(p)){}
Processing::~Processing()=default;
bool Processing::configure(const std::string& token,Configuration value)
{
    std::lock_guard sessionsLock(sessionsMutex_);
    auto at=sessions_.find(token);if(at==sessions_.end()){if(sessions_.size()>=4)return false;detail::secureDirectory(root_);at=sessions_.emplace(token,std::make_unique<Session>(root_,budget_)).first;}
    auto& s=*at->second;std::lock_guard lock(s.mutex);s.cancellation.request_stop();s.cancellation=std::stop_source{};s.requests.clear();s.midi.clear();s.mixerUpdate.reset();if(s.configuration.connection!=value.connection)s.haveRequest=false;
    value.localDsp=localDsp_;
    s.configuration=std::move(value);++s.revision;s.wake.notify_one();return true;
}
void Processing::setLocalDspConfiguration(const engine::DspConfiguration& settings)
{
    std::lock_guard lock(sessionsMutex_);
    if(localDsp_==settings)return;
    localDsp_=settings;
    for(auto& [key,session]:sessions_)
    {
        std::lock_guard sessionLock(session->mutex);
        session->configuration.localDsp=settings;
    }
}
bool Processing::updateMixer(const std::string& token,std::shared_ptr<const engine::AudioEngine::OfflineTrackMixer> mixer,std::uint64_t change)
{
    std::lock_guard sessionsLock(sessionsMutex_);
    const auto at=sessions_.find(token);
    if(at==sessions_.end())return false;
    auto& session=*at->second;
    std::lock_guard lock(session.mutex);
    session.mixerUpdate=Session::MixerUpdate{std::move(mixer),change};
    return true;
}
bool Processing::render(const std::string& token,const juce::String& request)
{std::lock_guard sessionsLock(sessionsMutex_);const auto at=sessions_.find(token);if(at==sessions_.end())return false;auto& s=*at->second;std::lock_guard lock(s.mutex);if(s.renderRequest.isNotEmpty())return false;s.renderRequest=request;s.wake.notify_one();return true;}
bool Processing::live(const std::string& token,const engine::ClusterAudioRequest& request)
{
    std::lock_guard sessionsLock(sessionsMutex_);const auto at=sessions_.find(token);if(at==sessions_.end())return false;
    auto& s=*at->second;std::lock_guard lock(s.mutex);
    if(s.haveRequest && (request.epoch<s.lastEpoch || request.epoch==s.lastEpoch && request.frame<=s.lastFrame))return true;
    if(s.haveRequest && request.epoch!=s.lastEpoch)s.requests.clear();
    if(s.requests.size()>=64)return false;
    if(!s.haveRequest)for(auto& event:s.midi)if(!event.epoch)
    {event.epoch=request.epoch;event.frame=request.frame;}
    s.lastEpoch=request.epoch;s.lastFrame=request.frame;s.haveRequest=true;
    const auto enqueued=s.configuration.qaTrace?engine::AudioEngine::transportMicroseconds():0;
    s.requests.push_back({request,enqueued});s.wake.notify_one();return true;
}
bool Processing::midi(const std::string& token,const engine::ClusterMidiMessage& value,bool local)
{
    std::lock_guard sessionsLock(sessionsMutex_);
    const auto at=sessions_.find(token);
    if(at==sessions_.end())return false;
    auto& s=*at->second;
    std::lock_guard lock(s.mutex);
    auto message=value;
    if(local)
    {
        if(s.lastFrame>UINT64_MAX-engine::clusterBlockFrames)return false;
        // Input after authentication can precede the first request. Stamp it
        // on that request, in this session only, with no cross-session replay.
        message.epoch=s.haveRequest?s.lastEpoch:0;
        message.frame=s.haveRequest?s.lastFrame+engine::clusterBlockFrames:0;
    }
    else if(!message.epoch)return false;
    if(s.midi.size()>=512 || s.haveRequest &&
       (message.epoch<s.lastEpoch || message.epoch==s.lastEpoch && message.frame<s.lastFrame))return false;
    s.midi.push_back(message);
    return true;
}
std::vector<Processing::Output> Processing::drain()
{std::lock_guard sessionsLock(sessionsMutex_);std::vector<Output> result;for(auto& [token,session]:sessions_){std::lock_guard lock(session->mutex);while(!session->output.empty()){auto value=std::move(session->output.front());session->output.pop_front();value.token=token;result.push_back(std::move(value));}}return result;}
void Processing::revoke(const std::string& token){std::unique_ptr<Session> retired;{std::lock_guard sessionsLock(sessionsMutex_);const auto at=sessions_.find(token);if(at!=sessions_.end()){retired=std::move(at->second);sessions_.erase(at);}}}
Json Processing::diagnostics() const
{std::lock_guard sessionsLock(sessionsMutex_);auto rows=array();for(const auto& [key,s]:sessions_){std::lock_guard lock(s->mutex);rows.append(object({{"channel",id(s->configuration.channel)},{"mode","live_worker_dsp"},{"sample_rate",s->lastRate.load()},{"block_frames",int(engine::clusterBlockFrames)},{"last_block_peak",s->lastPeak.load()},{"last_block_rms",s->lastRms.load()},{"blocks",id(s->liveBlocks.load())},{"maxLiveMs",s->maxLiveMs.load()},{"steadyMaxMs",s->steadyMaxMs.load()},{"totalLiveMs",s->totalLiveMs.load()},{"totalSinkMs",s->totalSinkMs.load()},{"sentBlocks",id(s->sentBlocks.load())},{"graphBuilds",id(s->graphBuilds.load())},{"maxGraphMs",s->maxGraphMs.load()},{"processingFailures",id(s->failures.load())},{"suppressedRequests",id(s->suppressed.load())},{"peak",s->peak.load()},{"rms",s->sampleCount.load()?std::sqrt(s->energy.load()/s->sampleCount.load()):0},{"queuedRequests",int(s->requests.size())},{"queuedOutput",int(s->output.size())},
    {"requested_local_dsp_mode",int(s->configuration.localDsp.realtime.mode)},
    {"active_local_dsp_mode",int(s->liveDsp.status.appliedMode)},
    {"active_local_dsp_workers",int(s->liveDsp.status.effectiveWorkers)},
    {"local_dsp_pool",id(s->liveDsp.poolId)},{"local_dsp_tasks",id(s->liveDsp.totalTasks)},
    {"local_dsp_parallel_peak",int(s->liveDsp.peakParallelism)},{"local_dsp_overlapping_starts",id(s->liveDsp.overlappingStarts)},
    {"local_dsp_worker_deadlines",id(s->liveDsp.deadlineMisses)},{"local_dsp_discarded_frames",id(s->liveDsp.droppedNodeFrames)},
    {"local_dsp_muted_frames",id(s->liveDsp.mutedFrames)}}));}return rows;}
void Processing::drainQaTrace(std::ostream& out)
{
    std::vector<engine::QaAudioTraceEntry> batch;
    {
        std::lock_guard lock(sessionsMutex_);
        for(auto& [token,session]:sessions_)
        {
            engine::QaAudioTraceEntry entry;
            for(auto count=session->trace.size();count && session->trace.pop(entry);--count)
                batch.push_back(entry);
            if(const auto dropped=session->traceDropped.exchange(0))
                batch.push_back({engine::QaAudioTraceEntry::Stage::dropped,
                    engine::AudioEngine::transportMicroseconds(),0,0,0,dropped});
        }
    }
    for(const auto& entry:batch)engine::writeQaAudioTraceEntry(out,entry);
}
void Processing::revoke(){std::map<std::string,std::unique_ptr<Session>> retired;{std::lock_guard sessionsLock(sessionsMutex_);retired.swap(sessions_);}}
}
