#pragma once
#include <opendaw/engine/WaveFile.h>
#include <opendaw/engine/AudioExport.h>
#include <opendaw/control/ClusterTracks.h>
#include "../src/bridge/ClusterAudioJson.h"
#include "../src/bridge/ClusterProcessing.h"
#include <bitset>
#include <cstdlib>
#include <new>
#include <map>
#include <mutex>
#include <limits>
thread_local bool c34Realtime=false;thread_local unsigned c34Alloc{},c34Free{};
void* operator new(std::size_t n){if(c34Realtime)++c34Alloc;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(c34Realtime && p)++c34Free;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
namespace
{
struct PerformanceStats {std::atomic<unsigned> created{},clones{},midi{},creating{};std::atomic<bool> fail{},clockAware{},holdCreation{},loopProbe{};
    std::atomic<unsigned> liveOns{},liveOffs{},heldLive{},duplicates{},sustainedLive{},overlappingOns{};
};
struct PerformanceProcessor:engine::PluginProcessor
{
    bool instrument{},active{};double velocity{},gain{.5};int delay{},at{};std::array<std::array<float,2>,32> samples{};std::shared_ptr<PerformanceStats> stats;
    std::bitset<128> held,latched;
    bool sustain{};
    int parameterIndex(const std::string& id) const override{return id=="gain"?0:-1;}
    void parameter(int,double value) noexcept override{gain=value;}
    void midi(std::uint8_t status,std::span<const std::uint8_t> bytes) noexcept override
    {
        const auto kind=status&0xf0;
        if(stats->loopProbe && instrument && bytes.size()==2)
        {
            const auto pitch=bytes[0];
            if(kind==0x90 && bytes[1])
            {
                if(held[pitch])++stats->duplicates;
                held[pitch]=true;latched[pitch]=false;velocity=1;++stats->midi;
                if(pitch>=72)++stats->liveOns;
                if(pitch==65)++stats->overlappingOns;
            }
            else if(kind==0x80 || kind==0x90)
            {
                if(held[pitch] && pitch>=72)++stats->liveOffs;
                latched[pitch]=held[pitch] && sustain;held[pitch]=false;
            }
            else if(kind==0xb0 && pitch==64)
            {
                sustain=bytes[1]>=64;
                if(!sustain)latched.reset();
            }
            else if(kind==0xb0 && (pitch==120 || pitch==123))
            {held.reset();latched.reset();}
            active=held.any() || latched.any();
            stats->heldLive=unsigned(held[72])+unsigned(held[74]);
            stats->sustainedLive=unsigned(latched[72])+unsigned(latched[74]);
            return;
        }
        if(kind==0x90 && bytes.size()==2 && bytes[1]){active=true;velocity=bytes[1]/100.;++stats->midi;}
        if(kind==0x80 || kind==0x90 && bytes.size()==2 && !bytes[1])active=false;
    }
    void process(float& l,float& r,const engine::PluginContext& c) noexcept override
    {if(instrument)l=r=active?float(.4*velocity*(stats->clockAware.load()?c.tempo/120.:1.)):0;else{l*=float(gain);r*=float(gain);}if(delay){const auto old=samples[at];samples[at]={l,r};l=old[0];r=old[1];at=(at+1)%delay;}}
    void stop() noexcept override
    {
        active=false;samples={};at=0;
        if(stats->loopProbe && instrument)
        {held.reset();latched.reset();sustain=false;stats->heldLive=0;stats->sustainedLive=0;}
    }
    int latency() const noexcept override{return delay;}
};
struct PerformanceFactory:engine::PluginFactory
{
    std::shared_ptr<PerformanceStats> stats;std::mutex mutex;std::map<ObjectId,std::shared_ptr<PerformanceProcessor>> processors;
    explicit PerformanceFactory(std::shared_ptr<PerformanceStats> s=std::make_shared<PerformanceStats>()):stats(std::move(s)){}
    std::shared_ptr<engine::PluginProcessor> create(const PluginSlot& slot,double,std::string&,std::stop_token stop) override
    {std::lock_guard lock(mutex);if(stats->fail)return {};auto& p=processors[slot.id];if(!p){++stats->creating;while(stats->holdCreation){if(stop.stop_requested())return {};std::this_thread::sleep_for(std::chrono::milliseconds(1));}p=std::make_shared<PerformanceProcessor>();p->instrument=slot.instrument;p->delay=slot.description.uid;p->stats=stats;++stats->created;}return p;}
    std::shared_ptr<engine::PluginFactory> offlineFactory(bool) override{++stats->clones;return std::make_shared<PerformanceFactory>(stats);}
};
struct PerformanceCallbackThread final:juce::Thread
{
    std::function<void()> callback;
    explicit PerformanceCallbackThread(std::function<void()> f):Thread("C34 QA audio callback"),callback(std::move(f)){}
    void run() override{callback();}
    ~PerformanceCallbackThread() override{if(isThreadRunning())stopThread(5000);}
    bool startAudio()
    {
        const auto options=RealtimeOptions{}.withPriority(8).withPeriodMs(512000./48000).withProcessingTimeMs(5).withMaximumProcessingTimeMs(512000./48000);
        if(startRealtimeThread(options) || isThreadRunning())return true;return startThread(Priority::high);
    }
};
PluginDescription performancePlugin(bool instrument,int delay)
{return {instrument?"qa:c34:instrument":"qa:c34:effect",instrument?"QA MIDI instrument":"QA effect","OpenDAW QA","missing-qa.vst3",instrument?"Instrument":"Fx",delay,instrument,instrument?0:2,2};}
void performanceCase(Pair& p,const std::string& mode,CommandService* third=nullptr,MasterSync* thirdSync=nullptr,juce::String thirdNode={})
{
    if(mode=="performance_legacy")
    {
        const auto compatible=[](const Json& value)
        {
            for(const auto places:{15,17})check(bridge::cluster::detail::encodeJson(value,places)==juce::JSON::toString(value,true,places),"Cluster JSON is byte-compatible with existing JUCE serialization and canonical state hashes");
        };
        compatible(object({}));compatible(array());compatible(Json{});
        for(const auto number:{0.,-0.,1./3.,1e-200,1e200,std::numeric_limits<double>::denorm_min(),std::numeric_limits<double>::max(),std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})compatible(number);
        compatible(juce::int64(std::numeric_limits<std::int64_t>::min()));compatible(juce::int64(std::numeric_limits<std::int64_t>::max()));
        juce::Random random(347128);
        for(int n=0;n<192;++n)
        {
            juce::String text;for(int i=0;i<128;++i)text+=juce::String::charToString(juce::juce_wchar(1+random.nextInt(126)));
            text+=juce::String::fromUTF8("\xc3\xa4\xe4\xb8\xad\xf0\x9f\x8e\xb9");
            auto nested=array();nested.append(text);nested.append(random.nextDouble());nested.append(n%2==0);nested.append(object({{"ASCII protocol name",juce::String::repeatedString("uuid0123456789",n)},{text,object({{"empty",""},{"number",random.nextInt()}})}}));compatible(nested);
        }
        const auto pcm=juce::String::repeatedString("A",5462)+"==";
        const auto validate=[&](const juce::String& input){Json actual,expected;const auto ok=bridge::cluster::detail::decodeTransport(input.toRawUTF8(),input.getNumBytesAsUTF8(),actual);const auto standard=decode(input,expected);check(ok==standard && (!ok || juce::JSON::toString(actual,true,17)==juce::JSON::toString(expected,true,17)),"Bulk PCM parser is equivalent to the existing bounded JSON parser");};
        const auto valid=object({{"type","c34-audio"},{"body",object({{"kind","audio-block"},{"pcm",pcm}})},{"sequence","4"}});const auto encoded=bridge::cluster::detail::encodeTransport(valid);check(encoded==encode(valid),"Bulk PCM encoder preserves the exact existing wire envelope");validate(encoded);validate(encode(valid));
        validate("{\"type\":\"c34-audio\",\"body\":{\"kind\":\"audio-block\",\"pcm\":\""+pcm+"\",\"pcm\":\"last\"}}");
        validate("{\"type\":\"c34-audio\",\"body\":{\"kind\":\"audio-block\",\"pcm\":\""+pcm+"\",\"\\u0070cm\":\"last\"}}");
        validate(encoded.dropLastCharacters(1));validate("{\"type\":\"c34-audio\",\"body\":{\"kind\":\"audio-block\",\"pcm\":\""+pcm+"!\"}}");
        validate("{\"type\":\"other\",\"body\":{\"kind\":\"audio-block\",\"pcm\":\""+pcm+"\"}}");validate(juce::String::repeatedString(" ",int(maxMessageBytes)+1)+encoded);
        p.mw->disconnected(p.workerId);p.mw->connected(p.workerId,object({{"c34MasterSync",object({{"version",1},{"worker",true},{"tracks",1},{"contents",1}})}}));
        check(!p.mw->performanceSupported(p.workerId) && !p.ms.setPlayback(p.host,ClusterPlaybackMode::live).isEmpty(),"C-only peer cannot accidentally enable live playback");
        check(!p.mw->send(p.workerId,object({{"kind","audio-request"}})),"Audio packets require explicit performance negotiation");check(p.ms.setPlayback(p.host,ClusterPlaybackMode::disabled).isEmpty(),"Local playback remains recoverable with a legacy peer");return;
    }
    if(mode=="performance_audio_clock")
    {
        run(p.worker,SetTempo{90});const auto track=p.shared(p.master,TrackKind::audio,"Different local tempo");p.wait([&]{return p.named(p.worker,"Different local tempo")!=0;},"Audio track shared across different local clocks");const auto other=p.named(p.worker,"Different local tempo");
        const auto path=p.root/"clock.wav";fixtures::wave(path,48000,1,std::vector<float>(4800,.2f));AudioClip clip;clip.name="Clock PCM";clip.sourcePath=fixtures::utf8(path);clip.sourceFrames=4800;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=192;const auto id=run(p.master,AttachAudioClip{track,clip});
        p.wait([&]{return p.track(p.worker,other).audioClips.size()==1;},"Audio length mapped to worker clock without changing its project");const auto remote=p.track(p.worker,other).audioClips[0];check(remote.lengthTicks==144 && p.worker.snapshot().project.tempoBpm==90,"Worker owns correct physical source duration at 90 BPM");
        run(p.worker,TrimAudioClip{remote.id,fromTicks(960,{}),1200,2400});p.wait([&]{const auto c=p.track(p.master,track).audioClips[0];return c.id==id && c.sourceOffsetFrames==1200 && c.sourceLengthFrames==2400 && c.lengthTicks==96;},"Worker trim preserves frames and canonical master duration");
        run(p.master,SetTempo{150});p.wait([&]{return p.track(p.master,track).audioClips[0].lengthTicks==120 && p.track(p.worker,other).audioClips[0].lengthTicks==72 && p.ws.channelState(p.bus)=="synchronized";},"Master tempo change converges without modifying worker project clock or echo loops");return;
    }
    const auto track=p.shared(p.master,TrackKind::midi,"Performance piano");p.wait([&]{return p.named(p.worker,"Performance piano")!=0;},"Performance MIDI track arrives");const auto remote=p.named(p.worker,"Performance piano");
    const auto clip=run(p.master,AddMidiClip{track,{},7680,"Editable MIDI"});run(p.master,CreateNotes{clip,{{60,0,3840,100,1}}});p.wait([&]{return p.track(p.worker,remote).clips.size()==1;},"Performance MIDI is shared");
    auto factory=std::make_shared<PerformanceFactory>();p.wa->setPluginFactory(factory);
    const std::string identity="0123456789ABCDEF0123456789ABCDEF";
    run(p.worker,PluginTransaction{{LoadPlugin{remote,0,true,performancePlugin(true,7),identity},LoadPlugin{remote,0,false,performancePlugin(false,11),identity}}});
    p.volume(p.master,p.host,.5);p.equal(.5);
    if(mode=="performance_cancel")
    {
        Processing backend(p.root/"cancel-processing");
        auto project=p.worker.clusterProject();
        check(backend.configure("cancel",{project,std::make_shared<PerformanceFactory>(),p.bus,"first"}),"Configure initial worker graph");
        check(backend.live("cancel",{p.host,1,0,0,48000,true}),"Queue first live block");
        c32test::wait([&]{return !backend.drain().empty();},"Initial live graph renders");
        auto blocked=std::make_shared<PerformanceFactory>();blocked->stats->holdCreation=true;
        check(backend.configure("cancel",{project,blocked,p.bus,"replacement"}),"Configure graph replacement");
        check(backend.live("cancel",{p.host,1,512,0,48000,true}),"Queue replacement live block");
        c32test::wait([&]{return blocked->stats->creating.load()!=0;},"Replacement graph waits for cancellable plugin creation");
        const auto started=std::chrono::steady_clock::now();backend.revoke("cancel");
        const auto elapsed=std::chrono::steady_clock::now()-started;
        check(elapsed<std::chrono::seconds(1),"Leaving Live cancels the graph worker before joining the processing thread");
        check(backend.diagnostics().size()==0,"Retired worker owns no processing session");return;
    }
    const bool live=mode.starts_with("performance_live");
    check(p.ms.setPlayback(p.host,live?ClusterPlaybackMode::live:ClusterPlaybackMode::render).isEmpty(),"Switch shared cluster playback mode");
    p.wait([&]{return p.wt().clusterPlayback.mode==(live?ClusterPlaybackMode::live:ClusterPlaybackMode::render);},"Worker mode converges through the existing state channel");
    unsigned streams=1;
    if(mode=="performance_live_tls")for(int n=0;n<3;++n)
    {
        const auto host=run(p.master,AddTrack{TrackKind::clusterHost,"Concurrent live cluster"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=p.workerId.toStdString();run(p.master,ConfigureClusterTrack{host,assignment,{}});check(p.ms.offer(host).isEmpty(),"Offer concurrent live channel");p.wait([&]{return p.ws.status()["offers"].size()==1;},"Concurrent offer arrives");check(p.ws.accept(p.ws.status()["offers"][0]["id"].toString()).isEmpty(),"Accept concurrent live channel");ObjectId bus{};for(const auto& t:p.worker.clusterProject()->tracks)if(!t.clusterMaster.id.empty() && t.clusterMaster.masterTrack==host)bus=t.id;check(bus!=0,"Distinct worker bus identity");p.wait([&]{return p.ws.channelState(bus)=="synchronized";},"Concurrent channel synchronized");
        const auto lane=run(p.worker,AddTrack{TrackKind::midi,"Concurrent native lane"});run(p.worker,MixerTransaction{{SetSubmixParent{lane,bus}}});const auto notes=run(p.worker,AddMidiClip{lane,{},7680,"Concurrent notes"});run(p.worker,CreateNotes{notes,{{65+n,0,3840,100,1}}});run(p.worker,PluginTransaction{{LoadPlugin{lane,0,true,performancePlugin(true,7),identity},LoadPlugin{lane,0,false,performancePlugin(false,11),identity}}});p.volume(p.master,host,.125);p.wait([&]{return p.worker.clusterMasterTrack(bus)->mixer.volume==.125;},"Concurrent bus gain converges");check(p.ms.setPlayback(host,ClusterPlaybackMode::live).isEmpty(),"Enable concurrent live channel");p.wait([&]{return p.worker.clusterMasterTrack(bus)->clusterPlayback.mode==ClusterPlaybackMode::live;},"Concurrent live mode confirmed");++streams;
    }
    if(mode=="performance_live_multi")
    {
        check(third && thirdSync,"Third actual TLS worker fixture");const auto host=run(p.master,AddTrack{TrackKind::clusterHost,"Second live cluster"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=thirdNode.toStdString();run(p.master,ConfigureClusterTrack{host,assignment,{}});check(p.ms.offer(host).isEmpty(),"Offer second live worker");p.wait([&]{return thirdSync->status()["offers"].size()==1;},"Second live offer");check(thirdSync->accept(thirdSync->status()["offers"][0]["id"].toString()).isEmpty(),"Second live bus accepted");const auto bus=third->tracks().items[0].id;p.wait([&]{return thirdSync->channelState(bus)=="synchronized";},"Second live channel ready");
        const auto other=run(*third,AddTrack{TrackKind::midi,"Second live piano"});run(*third,MixerTransaction{{SetSubmixParent{other,bus}}});const auto notes=run(*third,AddMidiClip{other,{},7680,"Second live MIDI"});run(*third,CreateNotes{notes,{{69,0,3840,100,1}}});third->clusterAudioEngine().setPluginFactory(std::make_shared<PerformanceFactory>());run(*third,PluginTransaction{{LoadPlugin{other,0,true,performancePlugin(true,7),identity},LoadPlugin{other,0,false,performancePlugin(false,11),identity}}});p.volume(p.master,host,.25);p.wait([&]{return p.named(p.master,"Second live piano")!=0 && third->clusterMasterTrack(bus)->mixer.volume==.25;},"Second worker content and controls synchronize independently");check(p.ms.setPlayback(host,ClusterPlaybackMode::live).isEmpty(),"Second live stream enabled");p.wait([&]{return third->clusterMasterTrack(bus)->clusterPlayback.mode==ClusterPlaybackMode::live;},"Second stream mode confirmed");streams=2;
    }
    if(mode=="performance_live_tls")
    {const auto projection=engine::clusterProcessingProject(*p.worker.clusterProject(),p.bus,false);check(projection.tracks.size()==2 && projection.plugins.size()==2 && model::validProject(projection),"Each independent cluster DSP graph contains only its own root, members and plugins");}
    auto channel=[&](){return p.ms.status()["channels"][0];};
    // Offline DSP and validated media publication may exceed five seconds on NAS-backed Debug QA.
    // Live deadlines and all PCM/version/atomic replacement assertions stay unchanged.
    auto render=[&](){check(p.ms.render(p.host).isEmpty(),"Request worker render");p.wait([&]{return p.mt().clusterPlayback.rendered.has_value() && !bool(channel()["rendering"]);},"Validated render transferred and adopted",30000);check(channel()["renderError"].toString().isEmpty(),"Worker render succeeded");};
    if(!live)
    {
        render();const auto artifact=*p.mt().clusterPlayback.rendered;const auto decoded=engine::readWaveFile(std::filesystem::u8path(artifact.path));
        check(decoded.audio && decoded.audio->frames==192000 && std::abs(decoded.audio->samples[0]-.2f)<1e-5,"Worker instrument/effect processing rendered before shared bus gain and trimmed native latency");
        check(factory->stats->clones>0 && factory->stats->midi>0 && p.track(p.master,track).clips[0].notes.size()==1,"MIDI remains editable; native DSP was created on worker");
        if(mode=="performance_render_stale")
        {
            auto mismatched=p.wt().clusterPlayback;mismatched.rendered->sourceDigest=std::string(64,'a');mismatched.rendered->stale=false;
            run(p.worker,MixerTransaction{{SetClusterPlayback{p.bus,mismatched}}});
            p.wait([&]{const auto r=p.mt().clusterPlayback.rendered;return r && r->sourceDigest==mismatched.rendered->sourceDigest;},"Authenticated peer result metadata arrives with its claimed source version");
            check(p.mt().clusterPlayback.rendered->stale,"A validated audio file cannot be labeled fresh for a nonmatching musical source fingerprint");
            p.wait([&]{const auto r=p.wt().clusterPlayback.rendered;return r && r->stale && r->sourceDigest==mismatched.rendered->sourceDigest && p.ws.channelState(p.bus)=="synchronized";},"Corrected staleness converges to the originating peer");
            auto restored=p.wt().clusterPlayback;restored.rendered->sourceDigest=artifact.sourceDigest;restored.rendered->stale=false;run(p.worker,MixerTransaction{{SetClusterPlayback{p.bus,restored}}});
            p.wait([&]{const auto a=p.mt().clusterPlayback.rendered,b=p.wt().clusterPlayback.rendered;return a && b && !a->stale && !b->stale && a->sourceDigest==artifact.sourceDigest && p.ws.channelState(p.bus)=="synchronized";},"Matching validated source metadata can become fresh again before the MIDI edit");
        }
        if(mode=="performance_render_stale" || mode=="performance_render_replace")
        {
            auto note=p.track(p.master,track).clips[0].notes[0];note.velocity=50;run(p.master,UpdateNotes{clip,{note}});
            check(p.mt().clusterPlayback.rendered->stale && p.mt().clusterPlayback.rendered->hash==artifact.hash,"MIDI edits immediately mark cache stale without removing old result");
            p.wait([&]{return p.wt().clusterPlayback.rendered && p.wt().clusterPlayback.rendered->stale;},"Stale flag reaches worker");
            if(mode=="performance_render_replace")
            {
                factory->stats->fail=true;check(p.ms.render(p.host).isEmpty(),"Start deliberately failing rerender");p.wait([&]{return !bool(channel()["rendering"]) && channel()["renderError"].toString().isNotEmpty();},"Failed rerender reports failure",30000);
                check(p.mt().clusterPlayback.rendered->hash==artifact.hash && std::filesystem::is_regular_file(std::filesystem::u8path(artifact.path)),"Failed native render retains old validated artifact");factory->stats->fail=false;
                check(p.ms.render(p.host).isEmpty(),"Retry successful render");p.wait([&]{const auto r=p.mt().clusterPlayback.rendered;return r && !r->stale && r->sourceDigest!=artifact.sourceDigest && !bool(channel()["rendering"]);},"Successful rerender atomically replaces only after transfer",30000);
                check(p.mt().clusterPlayback.rendered->hash!=artifact.hash,"Updated MIDI produced a new immutable audio result");
                const auto previous=*p.mt().clusterPlayback.rendered;auto nextNote=p.track(p.master,track).clips[0].notes[0];nextNote.velocity=75;run(p.master,UpdateNotes{clip,{nextNote}});p.wait([&]{return p.wt().clusterPlayback.rendered->stale && p.track(p.worker,remote).clips[0].notes[0].velocity==75 && p.ws.channelState(p.bus)=="synchronized";},"New MIDI revision synchronized before handoff render");
                check(p.ms.render(p.host).isEmpty(),"Start render before concurrent master edit");
                const auto singleCycleWait=[&](auto done,const char* reason){try{c32test::wait([&]{for(int n=0;n<4;++n){p.cycle(1);if(done())return true;}return false;},reason,30000);}catch(...){std::ofstream(p.root/"handoff-failure.json")<<encode(object({{"master",p.ms.status()},{"worker",p.ws.status()},{"masterHash",juce::String(p.mt().clusterPlayback.rendered->hash)},{"workerHash",juce::String(p.wt().clusterPlayback.rendered->hash)},{"masterVelocity",p.track(p.master,track).clips[0].notes[0].velocity},{"workerVelocity",p.track(p.worker,remote).clips[0].notes[0].velocity}}));std::cerr<<"Handoff evidence "<<p.root<<"\n";throw;}};
                singleCycleWait([&]{const auto a=p.wt().clusterPlayback.rendered,b=p.mt().clusterPlayback.rendered;return a && b && a->hash!=previous.hash && !a->stale && b->hash==previous.hash;},"Worker completes render before master adopts transferred media");
                const auto incoming=*p.wt().clusterPlayback.rendered;nextNote.velocity=25;run(p.master,UpdateNotes{clip,{nextNote}});
                singleCycleWait([&]{const auto r=p.mt().clusterPlayback.rendered;check(r && r->stale && p.track(p.master,track).clips[0].notes[0].velocity==25,"The in-flight render is never reported fresh after a newer master MIDI edit");return p.track(p.worker,remote).clips[0].notes[0].velocity==25 && (p.ws.channelState(p.bus)=="synchronized" || p.ws.channelState(p.bus)=="conflict") && (p.ms.channelState(p.host)=="synchronized" || p.ms.channelState(p.host)=="conflict");},"Newer master MIDI wins while an obsolete render is transferred or conflict-rejected");
                const auto adopted=*p.mt().clusterPlayback.rendered;const auto velocity=p.track(p.master,track).clips[0].notes[0].velocity;
                const bool rejected=adopted.hash==previous.hash;const auto conflicts=int(p.ws.status()["conflicts"])+int(p.ms.status()["conflicts"]);
                std::ofstream(p.root/"render-handoff.json")<<encode(object({{"stale",adopted.stale},{"velocity",velocity},{"previousRetained",rejected},{"conflicts",conflicts},{"completedWorkerSource",juce::String(incoming.sourceDigest)},{"adoptedSource",juce::String(adopted.sourceDigest)}}));
                check(velocity==25 && adopted.stale && (adopted.hash==incoming.hash || rejected),"A newer MIDI revision keeps a stale validated result or conservatively retains the previous complete result");
            }
        }
        if(mode=="performance_render_persist")for(auto* c:{&p.master,&p.worker})
        {ProjectSaveSnapshot save;check(c->prepareProjectSave(save).ok(),"Capture playback/cache metadata");const auto file=p.root/(c==&p.master?"render-master.opendaw":"render-worker.opendaw");check(writeProjectFile(file,*save.project,save.nextId).ok(),"Write conditional format 30");ProjectState restored;check(readProjectFile(file,restored).ok() && restored==*save.project,"Mode, MIDI, validated result and stale flag roundtrip exactly");}
        if(mode=="performance_render_persist")
        {
            const auto host=run(p.master,AddTrack{TrackKind::clusterHost,"Concurrent render"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=p.workerId.toStdString();run(p.master,ConfigureClusterTrack{host,assignment,{}});check(p.ms.offer(host).isEmpty(),"Offer independent render channel");p.wait([&]{return p.ws.status()["offers"].size()==1;},"Render channel offer arrives");check(p.ws.accept(p.ws.status()["offers"][0]["id"].toString()).isEmpty(),"Accept independent render channel");ObjectId bus{};for(const auto& t:p.worker.clusterProject()->tracks)if(t.clusterMaster.masterTrack==host)bus=t.id;p.wait([&]{return p.ws.channelState(bus)=="synchronized";},"Second render channel synchronized");
            const auto lane=run(p.worker,AddTrack{TrackKind::midi,"Concurrent render MIDI"});run(p.worker,MixerTransaction{{SetSubmixParent{lane,bus}}});const auto notes=run(p.worker,AddMidiClip{lane,{},7680,"Second render notes"});run(p.worker,CreateNotes{notes,{{67,0,3840,100,1}}});run(p.worker,PluginTransaction{{LoadPlugin{lane,0,true,performancePlugin(true,7),identity}}});check(p.ms.setPlayback(host,ClusterPlaybackMode::render).isEmpty(),"Enable second render cache");p.wait([&]{return p.worker.clusterMasterTrack(bus)->clusterPlayback.mode==ClusterPlaybackMode::render;},"Second render mode synchronized");
            factory->stats->holdCreation=true;struct Gate {std::shared_ptr<PerformanceStats> stats;~Gate(){stats->holdCreation=false;}} gate{factory->stats};
            check(p.ms.render(p.host).isEmpty() && p.ms.render(host).isEmpty(),"Two render requests start on the same worker");
            const auto busy=[&](ObjectId root){const auto status=p.ws.status();for(const auto& c:*status["channels"].getArray())if(c["track"].toString()==id(root).toString())return bool(c["rendering"]);return false;};
            p.wait([&]{return busy(p.bus) && busy(bus);},"Independent render jobs are concurrently active");
            run(p.worker,AddTrack{TrackKind::audio,"Unrelated edit during render"});p.cycle();check(busy(p.bus) && busy(bus),"An unrelated project revision does not cancel either render");factory->stats->holdCreation=false;
            p.wait([&]{const auto a=p.worker.clusterMasterTrack(p.bus),b=p.worker.clusterMasterTrack(bus);return a && b && a->clusterPlayback.rendered && b->clusterPlayback.rendered && !busy(p.bus) && !busy(bus);},"Both worker renders commit without cancelling one another",30000);
            p.wait([&]{const auto t=p.master.clusterMasterTrack(host);return t && t->clusterPlayback.rendered.has_value();},"Independent immutable render reaches master",30000);
            const auto fx=run(p.worker,PluginTransaction{{LoadPlugin{p.bus,0,false,performancePlugin(false,0),identity}}});run(p.worker,PluginTransaction{{SetPluginParameter{fx,"gain","Gain",.5},SetPluginCurve{fx,"gain",true,true,{{0,0,.25},{0,7680,.25}}}}});
            auto projection=engine::clusterProcessingProject(*p.worker.clusterProject(),p.bus,true);engine::AssetCache cache;auto graph=engine::buildRenderGraph(projection,1,cache);check(bool(graph.graph),"Root effect automation projection is valid");auto offline=factory->offlineFactory(false);engine::compilePlugins(*graph.graph,projection,offline.get(),48000,{});const auto root=std::find_if(graph.graph->tracks.begin(),graph.graph->tracks.end(),[&](const auto& t){return t.id==p.bus;});check(root!=graph.graph->tracks.end() && root->plugins.size()==1 && root->plugins[0].mode==AutomationMode::read,"Pre-bus render retains worker root FX automation while neutralizing shared bus curves");
            auto offlineAudio=std::make_unique<engine::AudioEngine>();check(offlineAudio->prepare(48000) && offlineAudio->installOfflineGraph(std::move(graph.graph)),"Install automated worker bus projection");offlineAudio->setPlaying(true);std::array<float,512> l{},r{};offlineAudio->render(l.data(),r.data(),512);check(std::abs(l.back()-.05)<1e-5,"Rendered PCM includes root FX parameter automation exactly once");
            check(p.ms.render(p.host).isEmpty(),"Rerender with native bus FX automation");p.wait([&]{const auto t=p.master.clusterMasterTrack(p.host);return t && t->clusterPlayback.rendered && !t->clusterPlayback.rendered->stale && !busy(p.bus);},"Automated bus FX render is validated and adopted",30000);
            const auto automated=*p.master.clusterMasterTrack(p.host)->clusterPlayback.rendered;const auto automatedPcm=engine::readWaveFile(std::filesystem::u8path(automated.path));check(automatedPcm.audio && std::abs(automatedPcm.audio->samples[0]-.05)<1e-5,"Transferred render includes worker bus FX automation");
            const auto previous=p.worker.clusterProject();auto busOnly=*previous;for(auto& t:busOnly.tracks)if(t.id==p.bus)t.mixer.volume=.1;check(control::sameClusterRenderSource(busOnly,*previous,p.bus),"Post-render bus gain does not invalidate pre-bus audio");
            run(p.worker,MixerTransaction{{EditChannelEffect{p.bus,fx,"QA effect","vst3",true}}});check(!control::sameClusterRenderSource(*p.worker.clusterProject(),*previous,p.bus),"Changing root FX bypass invalidates the rendered musical source");check(p.worker.clusterMasterTrack(p.bus)->clusterPlayback.rendered->stale,"Worker marks existing cache stale for root FX bypass");p.wait([&]{const auto t=p.master.clusterMasterTrack(p.host);return t && t->clusterPlayback.rendered && t->clusterPlayback.rendered->stale && t->clusterPlayback.rendered->hash==automated.hash;},"Root FX bypass staleness reaches master without removing prior audio");
        }
        if(mode=="performance_render")
        {
            check(p.ma->prepare(48000) && p.ma->waitForGraph(p.master.snapshot().revision),"Master render graph ready");run(p.master,Play{});std::array<float,512> left{},right{};for(int n=0;n<8;++n)p.ma->render(left.data(),right.data(),512);
            check(std::abs(left.back()-.1)<1e-5 && std::abs(right.back()-.1)<1e-5,"Master plays cached audio once through shared bus controls without local MIDI doubling");
            run(p.master,Stop{});
            p.wait([&]{return p.ms.channelState(p.host)=="synchronized";},"Worker confirms rendered revision");
            const auto before=p.master.clusterProject();
            const auto snapshot=p.master.snapshot();
            engine::AudioExportOptions options;
            options.path=p.root/"cluster-master.wav";
            options.encoding=engine::WaveEncoding::float32;
            const auto waitForExport=[&]
            {
                c32test::wait([&]{return p.master.audioExportStatus().done;},"Cluster export finishes",30000);
                return p.master.audioExportStatus().result;
            };
            options.realtimePacing=true;
            const auto cancelled=p.master.execute(ExportAudio{options});
            check(cancelled.ok() && p.master.cancelAudioExport(cancelled.id),"Start and cancel cluster export");
            check(waitForExport().cancelled && !std::filesystem::exists(options.path),"Cancelled export publishes no WAV");
            options.realtimePacing=false;
            check(p.master.execute(ExportAudio{options}).ok() && waitForExport().ok,"Retry exports the synchronized worker render");
            const auto pcm=engine::readWaveFile(options.path).audio;
            check(pcm && pcm->frames==192000 && pcm->channels==2 && std::abs(pcm->samples[512]-.1f)<1e-5
                && std::abs(pcm->samples[513]-.1f)<1e-5 && std::abs(pcm->samples.back())<1e-5,
                "Stereo export preserves worker instrument, bus gain and note release");
            options.stems=true;
            options.path=p.root/"cluster-stems";
            check(p.master.execute(ExportAudio{options}).ok(),"Start all-stems cluster export");
            const auto stems=waitForExport();
            check(stems.ok && stems.files.size()==1,"Worker bus produces one stem without a duplicate shadow track");
            const auto stem=engine::readWaveFile(options.path/std::filesystem::u8path(stems.files.front())).audio;
            check(stem && stem->samples==pcm->samples,"Worker bus stem contains matching PCM");
            {
                const auto directory=p.root/"mcp-export";
                std::filesystem::create_directory(directory);
                options.directoryAccess=std::make_shared<model::DirectoryAccess>(
                    std::vector<std::filesystem::path>{directory});
                const auto render=std::filesystem::u8path(p.master.clusterMasterTrack(p.host)->clusterPlayback.rendered->path);
                check(!options.directoryAccess->allows(render),"MCP destination scope excludes the private worker cache");
                options.tailSeconds=5;
                options.encoding=engine::WaveEncoding::pcm24;
                for(const bool batch:{false,true})
                {
                    options.stems=batch;
                    options.path=directory/(batch?"stems":"mix.wav");
                    const auto started=p.master.execute(ExportAudio{options});
                    check(started.ok(),"Start scoped command export with the validated worker render");
                    const auto completed=waitForExport();
                    check(completed.ok && p.master.audioExportStatus().id==started.id &&
                        completed.frames==pcm->frames+240000 && completed.files.size()==1,
                        "Scoped export preserves operation ID, five-second tail and no duplicate stem");
                    const auto media=engine::readWaveFile(batch?options.path/std::filesystem::u8path(completed.files.front()):options.path).audio;
                    check(media && media->sampleRate==48000 && media->channels==2 && media->frames==completed.frames &&
                        std::abs(media->samples[512]-pcm->samples[512])<1e-6 && std::abs(media->samples.back())<1e-6,
                        "Scoped PCM matches the GUI-command render with the configured tail");
                    check(!options.directoryAccess->allows(render),"Authorized cache reads cannot publish to the worker cache");
                }
                options.directoryAccess.reset();
            }
            check(p.master.clusterProject()==before && p.master.snapshot().revision==snapshot.revision &&
                  p.master.snapshot().dirty==snapshot.dirty,"Export leaves project and save marker intact");
            check(p.worker.execute(ExportAudio{options}).error==Error::clusterExportUnsynchronized,
                "Worker cannot export the coordinator's complete mix");
            p.mw->disconnected(p.workerId);
            options.stems=false;
            options.path=p.root/"disconnected.wav";
            check(p.master.execute(ExportAudio{options}).error==Error::clusterExportUnsynchronized &&
                  !std::filesystem::exists(options.path),"Disconnected worker cannot produce a seemingly complete export");
        }
        return;
    }
    const auto loopCase=mode.starts_with("performance_live_loop_")?mode.substr(22):std::string{};
    const Tick loopEnd=loopCase=="rapid"?96:960;
    if(!loopCase.empty())
    {
        factory->stats->loopProbe=true;
        if(loopCase=="overlap")
        {
            const auto other=run(p.master,AddMidiClip{track,fromTicks(120,{}),1920,"Overlapping clip"});
            run(p.master,CreateNotes{other,{{65,0,1800,90,1}}});
            p.wait([&]{return p.track(p.worker,remote).clips.size()==2;},"Both overlapping clips reach the worker");
        }
        if(loopCase=="automation")
        {
            run(p.master,MixerTransaction{{AddAutomationPoint{p.host,AutomationTarget::volume,0,.4},
                AddAutomationPoint{p.host,AutomationTarget::volume,loopEnd,.8}}});
            p.wait([&]{return p.wt().automation[0].points.size()==2;},"Worker receives loop automation curve");
        }
        run(p.master,SetLoopRegion{0,loopEnd});
        run(p.master,SetLoopEnabled{true});
        p.cycle();
        p.ma->clusterStream().enableQaTrace();
    }
    if(mode=="performance_live_clock"){factory->stats->clockAware=true;run(p.master,SetTempo{150});p.cycle();}
    check(p.ma->prepare(48000) && p.ma->waitForGraph(p.master.snapshot().revision),"Live master graph ready");
    const bool input=mode=="performance_live_midi" || mode=="performance_live_worker_input";
    if(!input)run(p.master,Play{});std::array<float,512> left{},right{};
    std::uint64_t renderedFrames{},firstAudible=UINT64_MAX,lastAudible{};
    auto block=[&](bool await=true)
    {
        const auto before=p.ma->clusterStream().stats().received;c34Realtime=true;p.ma->render(left.data(),right.data(),512);c34Realtime=false;p.cycle();
        for(unsigned n=0;n<left.size();++n)if(std::abs(left[n])>1e-7){firstAudible=std::min(firstAudible,renderedFrames+n);lastAudible=renderedFrames+n;}renderedFrames+=left.size();
        if(await)p.wait([&]{return p.ma->clusterStream().stats().received>=before+streams;},"Live packet returns through authenticated bounded transport");
    };
    if(!loopCase.empty())
    {
        c34Alloc=c34Free=0;
        for(int n=0;n<26;++n)block();
        const auto before=p.ma->clusterStream().stats();
        const auto epoch=p.ma->clusterStream().routeEpoch(p.host);
        const auto builds=[&]{return value(p.ws.status()["processing"][0]["graphBuilds"]);};
        const auto revision=builds();
        const auto wraps=p.ma->transportDiscontinuity();
        auto& ledger=*factory->stats;
        auto& stream=p.ma->clusterStream();
        auto trace=[&]{std::ofstream out(p.root/"loop-audio-trace.csv");stream.drainQaTrace(out);};
        try
        {
            check(p.ma->sendLiveMidi(track,0x90,72,100,1),"Held live note reaches the cluster input");
            if(loopCase=="multiple")check(p.ma->sendLiveMidi(track,0x90,74,100,1),"Second held note reaches the cluster input");
            for(int n=0;n<2;++n)block();
            check(ledger.liveOns==(loopCase=="multiple"?2u:1u),"Worker received each held key exactly once");
            if(loopCase=="sustain")
            {
                check(p.ma->sendLiveMidi(track,0xb0,64,127,1) && p.ma->sendLiveMidi(track,0x80,72,0,1),"Pedal and note-off enter the worker queue");
                for(int n=0;n<2;++n)block();
                check(ledger.liveOffs==1 && ledger.sustainedLive==1,"Released live note is sustained before wrap");
            }
            float low=1.f,high=0.f;
            const auto measure=[&]
            {
                block();
                for(float sample:left){low=std::min(low,std::abs(sample));high=std::max(high,std::abs(sample));}
            };
            for(int n=0;n<108;++n)
            {
                if(loopCase=="fader" && n%12==0){const auto gain=n%24?.4:.8;p.volume(p.master,p.host,gain);p.equal(gain);}
                measure();
            }
            const auto after=stream.stats();
            check(low>.025f && after.epoch==before.epoch && stream.routeEpoch(p.host)==epoch &&
                  after.resets==before.resets && after.underruns==before.underruns && builds()==revision,
                  "Loop delivers continuous PCM with the same epoch, worker graph and underrun count");
            check(p.ma->transportDiscontinuity()-wraps>=(loopCase=="rapid"?20u:2u),"Transport advanced through the expected natural loops");
            check(!ledger.heldLive && !ledger.sustainedLive && !ledger.duplicates &&
                  ledger.liveOns==(loopCase=="multiple"?2u:1u),"Wrap releases all live voices and never retriggers a stale key");
            if(loopCase=="overlap")check(ledger.overlappingOns>=2,"Overlapping clip plays on successive loop passes");
            if(loopCase=="automation" || loopCase=="fader")check(high-low>.04f,"PCM reflects the gain changes through live loops");
            if(loopCase=="stop")
            {
                check(p.ma->sendLiveMidi(track,0x90,72,100,1),"Hold a fresh key for the explicit Stop");
                block();block();const auto liveEpoch=stream.routeEpoch(p.host);
                run(p.master,Stop{});for(int n=0;n<32;++n)block();
                check(!p.ma->isPlaying() && stream.routeEpoch(p.host)!=liveEpoch &&
                      !ledger.heldLive && !ledger.sustainedLive && std::abs(left.back())<1e-7,
                      "Explicit Stop invalidates the PCM epoch and releases the worker");
            }
            if(loopCase=="reconnect")
            {
                p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);
                for(int n=0;n<32;++n)block(false);
                check(p.ma->isPlaying() && std::abs(left.back())<1e-7,"Offline return goes silent while the loop keeps playing");
                p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
                p.equal(.5);for(int n=0;n<48;++n)block();
                check(p.ma->isPlaying() && stream.routeEpoch(p.host)!=epoch && left.back()>.025f &&
                      !ledger.heldLive && !ledger.sustainedLive && !ledger.duplicates,
                      "Reconnect restores audible PCM in a fresh epoch without stale live notes");
            }
            check(c34Alloc==0 && c34Free==0,"Loop callback neither allocates nor frees heap storage");
        }
        catch(...){trace();throw;}
        trace();return;
    }
    if(input)
    {
        // Activate the stopped master stream before entering a key on either host.
        block();
        if(mode=="performance_live_worker_input")
        {check(p.wa->prepare(48000) && p.wa->waitForGraph(p.worker.snapshot().revision),"Worker input graph ready");check(p.wa->sendLiveMidi(remote,0x90,60,100,1),"Worker physical MIDI accepted");p.wa->render(left.data(),right.data(),512);p.cycle();}
        else check(p.ma->sendLiveMidi(track,0x90,60,100,1),"Master physical MIDI accepted");
    }
    c34Alloc=c34Free=0;for(int n=0;n<48;++n)block();
    const auto expected=mode=="performance_live_clock"?.125:mode=="performance_live_multi"?.15:mode=="performance_live_tls"?.175:.1;
    check(std::abs(left.back()-expected)<1e-5 && std::abs(right.back()-expected)<1e-5,"Worker MIDI and FX reach master at exact shared gain, without double processing");
    check(p.ma->clusterStream().stats().latencyFrames==9728 && factory->stats->clones>0 && factory->stats->midi>0,"Master-clocked lookahead includes bounded network buffer and native latency");
    check(!c34Alloc && !c34Free,"Live audio callback allocates and frees nothing");
    if(mode=="performance_live_tls")
    {
        const auto underruns=p.ma->clusterStream().stats().underruns;std::atomic<bool> finished{};double error{},maxCallbackMs{},totalCallbackMs{},maxPumpMs{};unsigned allocations{},pumps{};const auto networkBefore=p.networkDiagnostics?p.networkDiagnostics():Json{};const auto started=std::chrono::steady_clock::now();
        // Both control owners deliberately pause for 300 ms during live playback.
        // Real hosts have independent control owners. Exclusively hand the fake
        // worker's control state to this thread for the cadence measurement;
        // the parent reads it again only after joining. Native GUI hosts retain
        // their message-thread owner in the separate GUI/LAN fixtures.
        std::exception_ptr workerFailure;std::jthread workerOwner([&](std::stop_token stop){try{while(!stop.stop_requested()){const auto elapsed=std::chrono::steady_clock::now()-started;if(elapsed<std::chrono::milliseconds(300) || elapsed>std::chrono::milliseconds(600))p.ws.pump();std::this_thread::sleep_for(std::chrono::milliseconds(10));}}catch(...){workerFailure=std::current_exception();}});
        PerformanceCallbackThread realtime([&]{auto deadline=std::chrono::steady_clock::now();std::array<float,512> l{},r{};c34Alloc=c34Free=0;c34Realtime=true;for(int n=0;n<120;++n){const auto begin=std::chrono::steady_clock::now();p.ma->render(l.data(),r.data(),512);const auto duration=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();totalCallbackMs+=duration;maxCallbackMs=std::max(maxCallbackMs,duration);error=std::max(error,std::abs(double(l.back())-expected));deadline+=std::chrono::nanoseconds(10666667);std::this_thread::sleep_until(deadline);}c34Realtime=false;allocations=c34Alloc+c34Free;finished=true;});
        check(realtime.startAudio(),"Start the same JUCE audio scheduling class used by device callbacks");
        while(!finished){const auto begin=std::chrono::steady_clock::now();const auto elapsed=begin-started;if(elapsed<std::chrono::milliseconds(300) || elapsed>std::chrono::milliseconds(600))p.ms.pump();std::this_thread::sleep_for(std::chrono::milliseconds(10));maxPumpMs=std::max(maxPumpMs,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());++pumps;}check(realtime.waitForThreadToExit(5000),"Paced callback terminates");workerOwner.request_stop();workerOwner.join();if(workerFailure)std::rethrow_exception(workerFailure);const auto stats=p.ma->clusterStream().stats();
        std::ofstream(p.root/"four-stream-timing.json")<<encode(object({{"maxError",error},{"callbackAllocations",int(allocations)},{"callbackMaxMs",maxCallbackMs},{"callbackTotalMs",totalCallbackMs},{"ownerMaxMs",maxPumpMs},{"ownerCycles",int(pumps)},{"elapsedMs",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()},{"networkBefore",networkBefore},{"network",p.networkDiagnostics?p.networkDiagnostics():Json{}},{"underrunsBefore",id(underruns)},{"underrunsAfter",id(stats.underruns)},{"late",id(stats.late)},{"received",id(stats.received)},{"worker",p.ws.status()},{"master",p.ms.status()}}));
        if(error>=1e-5 || allocations || stats.underruns!=underruns)std::cerr<<"Four-stream timing evidence: "<<p.root<<" error="<<error<<" allocations="<<allocations<<" underruns="<<stats.underruns-underruns<<'\n';
        check(error<1e-5 && !allocations && stats.underruns==underruns,"Four native worker streams sustain the actual 48 kHz callback cadence through mutual TLS without underruns or callback allocation");
    }
    if(input)
    {
        check(!p.ma->isPlaying(),"Hardware MIDI is audible with the arranger transport stopped");
        p.volume(p.master,p.host,.25);p.equal(.25);for(int n=0;n<48;++n)block();check(std::abs(left.back()-.05)<1e-5,"Held hardware key survives shared bus control changes");
        auto edited=p.track(p.master,track).clips[0].notes[0];edited.pitch=72;run(p.master,UpdateNotes{clip,{edited}});p.wait([&]{return p.track(p.worker,remote).clips[0].notes[0].pitch==72;},"Scheduled clip edit reaches worker while a hardware key is held");for(int n=0;n<48;++n)block();check(std::abs(left.back()-.05)<1e-5,"Held hardware key survives independent scheduled MIDI changes");
        auto& keyboard=mode=="performance_live_worker_input"?*p.wa:*p.ma;const auto route=mode=="performance_live_worker_input"?remote:track;
        check(keyboard.sendLiveMidi(route,0x80,60,0,1),"Matching hardware note-off accepted");if(&keyboard==p.wa.get()){keyboard.render(left.data(),right.data(),512);p.cycle();}
        for(int n=0;n<48;++n)block();check(std::abs(left.back())<1e-7,"Network note-off leaves no hanging worker note");
        check(keyboard.auditionNote(route,64,100,1),"Piano-roll audition accepted for remote instrument");if(&keyboard==p.wa.get()){keyboard.render(left.data(),right.data(),512);p.cycle();}
        for(int n=0;n<48;++n)block();check(std::abs(left.back()-.05)<1e-5,"Piano-roll preview uses the worker instrument on either host");
        keyboard.stopAudition();if(&keyboard==p.wa.get()){keyboard.render(left.data(),right.data(),512);p.cycle();}for(int n=0;n<48;++n)block();check(std::abs(left.back())<1e-7,"Piano-roll release clears worker audition");
        if(&keyboard==p.wa.get())
        {
            check(keyboard.sendLiveMidi(route,0x90,60,100,1),"Worker overload note-on accepted");for(int n=0;n<600;++n)check(keyboard.sendLiveMidi(route,0xb0,1,n%128,1),"Bounded input fixture accepts controller burst");check(keyboard.sendLiveMidi(route,0x80,60,0,1),"Worker overload note-off queued");keyboard.render(left.data(),right.data(),512);p.cycle();check(keyboard.clusterStream().stats().overflows>0,"Worker forwarding overflow exercised");for(int n=0;n<48;++n)block();check(std::abs(left.back())<1e-7,"Lost worker note-off fails closed by resetting independent DSP rather than leaving a stuck note");
        }
    }
    if(mode=="performance_live_timing")
    {
        check(firstAudible==9728,"First sample starts exactly at configured master lookahead with native latency removed");for(int n=0;n<190;++n)block();check(lastAudible==105727 && std::abs(left.back())<1e-7,"Note-off remains sample aligned after more than two seconds of independent worker DSP");
        run(p.master,Seek{480});for(int n=0;n<48;++n)block();check(std::abs(left.back()-.1)<1e-5,"Seek starts a new epoch and chases the held note at the master position");
    }
    if(mode=="performance_live_mixer_continuity")
    {
        const auto initial=p.ma->clusterStream().stats();
        const auto builds=[&]{return value(p.ws.status()["processing"][0]["graphBuilds"]);};
        const auto originalBuilds=builds();
        const auto noteOns=factory->stats->midi.load();
        for(int i=0;i<12;++i)
        {
            const auto gain=i%2?.2:.8;
            p.volume(p.master,p.host,gain);p.equal(gain);
            for(int n=0;n<3;++n){block();check(left.back()>.025f,"Live fader retains actual PCM");}
        }
        run(p.master,MixerTransaction{{AddAutomationPoint{p.host,AutomationTarget::volume,0,.4}}});
        p.wait([&]{return p.wt().automation[0].points.size()==1;},"Playing worker receives updated curve");
        p.volume(p.worker,p.bus,.7);p.equal(.7);
        for(int n=0;n<32;++n){block();check(left.back()>.025f,"Live automation retains actual PCM");}
        const auto after=p.ma->clusterStream().stats();
        check(std::abs(left.back()-.08)<1e-5,"Worker applies automation in its existing mixer exactly once");
        check(builds()==originalBuilds && after.epoch==initial.epoch && after.underruns==initial.underruns,
            "Fader and volume curve use the running graph with no PCM resets or underruns");
        check(factory->stats->midi.load()==noteOns,"Fader and automation neither restart nor duplicate the held note");
    }
    if(mode=="performance_live_edit")
    {
        const auto remoteClip=p.track(p.worker,remote).clips[0].id;auto note=p.track(p.worker,remote).clips[0].notes[0];note.velocity=50;run(p.worker,UpdateNotes{remoteClip,{note}});p.wait([&]{return p.track(p.master,track).clips[0].notes[0].velocity==50;},"Live piano-roll edit reaches master");for(int n=0;n<48;++n)block();check(std::abs(left.back()-.05)<1e-5,"Live graph update keeps worker instrument ownership and adopts edited MIDI");
    }
    if(mode=="performance_live_reconnect")
    {
        p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);for(int n=0;n<32;++n)block(false);check(std::abs(left.back())<1e-7,"Interrupted live stream fades to silence without looping a stale block");
        p.volume(p.worker,p.bus,.25);p.cycle();p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());p.equal(.25);for(int n=0;n<48;++n)block();
        check(std::abs(left.back()-.05)<1e-5,"Reconnect uses current timeline and updated worker state without duplicate gain");
        const auto lateBefore=p.ma->clusterStream().stats().late;engine::ClusterAudioBlock replay{p.host,p.ma->clusterStream().stats().epoch,0};replay.pcm.fill(.8f);check(!p.ma->clusterStream().receive(replay),"Reject a replay that already missed the playback window");for(int n=0;n<4;++n)block();check(std::abs(left.back()-.05)<1e-5 && p.ma->clusterStream().stats().late>lateBefore,"Old live packets never replay after reconnect");
    }
    if(mode=="performance_live_clock")
    {run(p.master,SetTempo{200});p.cycle();for(int n=0;n<48;++n)block();check(std::abs(left.back()-1./6)<1e-5,"Live master tempo change updates independent worker processing");check(p.worker.snapshot().project.tempoBpm==120,"Worker native processing follows master clock without altering worker project settings");}
}
}
