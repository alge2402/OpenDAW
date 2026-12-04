#pragma once
namespace
{
engine::MixerChannelState hotfixChannel(Pair& p,CommandService& commands,engine::AudioEngine& audio,ObjectId id)
{
    engine::MixerChannelState found;bool present=false;
    p.wait([&]{
        audio.render(nullptr,nullptr,0);
        if(audio.telemetry().activeRevision!=commands.snapshot().revision)return false;
        for(std::size_t i=0;i<audio.mixerChannelCount();++i){engine::MixerChannelState value;if(audio.mixerChannel(i,value) && value.id==id){found=value;present=true;break;}}
        return present;
    },"Current published mixer channel");
    // Publish at least one evaluated sample; a zero-frame graph adoption only
    // proves the revision, not that the parameter values have been evaluated.
    std::array<float,256> left{},right{};audio.render(left.data(),right.data(),256);
    for(std::size_t i=0;i<audio.mixerChannelCount();++i){engine::MixerChannelState value;if(audio.mixerChannel(i,value) && value.id==id)return value;}
    throw std::runtime_error("Published channel disappeared");
}
void hotfixMuteCase(Pair& p)
{
    const auto child=p.shared(p.master,TrackKind::audio,"Mute hotfix child");
    p.wait([&]{return p.named(p.worker,"Mute hotfix child")!=0;},"Child shared");
    const auto remote=p.named(p.worker,"Mute hotfix child");
    const auto source=p.root/"mute-constant.wav";fixtures::wave(source,48000,1,std::vector<float>(96000,.2f));
    AudioClip sourceClip;sourceClip.name="Mute constant";sourceClip.lengthTicks=3840;sourceClip.sourceSampleRate=48000;sourceClip.sourceChannels=1;sourceClip.sourceFrames=96000;sourceClip.sourcePath=fixtures::utf8(source);
    run(p.master,AttachAudioClip{child,sourceClip});
    p.wait([&]{return p.track(p.worker,remote).audioClips.size()==1 && p.ms.channelState(p.host)=="synchronized";},"Actual mute source transferred");
    check(p.ms.setPlayback(p.host,ClusterPlaybackMode::live).isEmpty(),"Existing accepted binding enables live");
    check(p.ma->prepare(48000) && p.wa->prepare(48000),"Prepare both engines");
    for(const auto pair:{std::pair{p.host,p.bus},std::pair{child,remote}})
    {
        for(const auto mode:{AutomationMode::off,AutomationMode::read,AutomationMode::write})
        {
            run(p.master,MixerTransaction{{SetAutomationMode{pair.first,mode}}});
            p.wait([&]{return p.track(p.worker,pair.second).automationMode==mode;},"Automation mode confirmed");
            for(int repeat=0;repeat<3;++repeat)for(const bool mute:{true,false,true,false})
            {
                const bool fromMaster=repeat%2==0;
                run(fromMaster?p.master:p.worker,SetTrackMixerParameter{fromMaster?pair.first:pair.second,MixerParameter::mute,double(mute)});
                p.wait([&]{return p.track(p.master,pair.first).mixer.mute==mute && p.track(p.worker,pair.second).mixer.mute==mute;},"Bidirectional repeated user mute confirmed");
                check(hotfixChannel(p,p.master,*p.ma,pair.first).mute==mute,"Master publication must expose user mute, never internal external-routing suppression");
                check(hotfixChannel(p,p.worker,*p.wa,pair.second).mute==mute,"Worker publication exposes confirmed user mute");
                check(p.wa->warmOfflineBlock(1024,{}),"Worker source warmed");
                run(p.worker,Seek{0});run(p.worker,Play{});
                std::array<float,1024> left{},right{};p.wa->render(left.data(),right.data(),left.size());
                check(std::abs(left.back()-(mute?0.f:.2f))<1e-5,"Confirmed mute controls actual worker PCM exactly once");
                run(p.worker,Stop{});p.wa->render(left.data(),right.data(),1);
            }
        }
        run(p.master,MixerTransaction{{SetAutomationMode{pair.first,AutomationMode::read},AddAutomationPoint{pair.first,AutomationTarget::mute,0,1}}});
        p.wait([&]{return p.track(p.worker,pair.second).automation[2].points.size()==1;},"Mute Read curve confirmed");
        check(hotfixChannel(p,p.master,*p.ma,pair.first).mute && hotfixChannel(p,p.worker,*p.wa,pair.second).mute,"Read exposes effective curve on master and worker");
        check(!p.track(p.master,pair.first).mixer.mute,"Read does not rewrite user base value");
        run(p.worker,MixerTransaction{{SetAutomationLane{pair.second,AutomationTarget::mute,false,true}}});
        p.wait([&]{return !p.track(p.master,pair.first).automation[2].enabled;},"Disabled mute automation confirmed");
        check(!hotfixChannel(p,p.master,*p.ma,pair.first).mute && !hotfixChannel(p,p.worker,*p.wa,pair.second).mute,"Disabled curve returns to user base mute");
        run(p.master,MixerTransaction{{SetAutomationMode{pair.first,AutomationMode::write},SetAutomationLane{pair.first,AutomationTarget::mute,true,true}}});
        p.wait([&]{return p.track(p.worker,pair.second).automationMode==AutomationMode::write;},"Write mode confirmed");
        run(p.master,Play{});(void)hotfixChannel(p,p.master,*p.ma,pair.first);
        for(const bool mute:{true,false})
        {
            const auto token=run(p.master,BeginAutomationWrite{pair.first,AutomationTarget::mute,double(mute)});
            run(p.master,EndAutomationWrite{token,true});
            check(hotfixChannel(p,p.master,*p.ma,pair.first).mute==mute,"Active Write overrides the published external user mute");
            check(p.master.pollAutomationWrites(),"Explicit mute Write gesture commits");
            p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized" && p.track(p.worker,pair.second).automation[2].points.back().value==double(mute);},"Recorded mute gesture is confirmed on worker");
            (void)hotfixChannel(p,p.master,*p.ma,pair.first);
        }
        run(p.master,Stop{});(void)hotfixChannel(p,p.master,*p.ma,pair.first);
        run(p.master,MixerTransaction{{SetAutomationMode{pair.first,AutomationMode::read},SetAutomationLane{pair.first,AutomationTarget::mute,false,true}}});
        p.wait([&]{return !p.track(p.worker,pair.second).automation[2].enabled;},"Write finishes with editable base mute");
    }
    // The same external routes must stay silent locally, even when user mute is
    // off: remote streams own their DSP. The constant would be audible if doubled.
    (void)hotfixChannel(p,p.master,*p.ma,child);run(p.master,Play{});
    std::array<float,1024> left{},right{};p.ma->render(left.data(),right.data(),left.size());
    check(std::all_of(left.begin(),left.end(),[](float v){return v==0;}) && std::all_of(right.begin(),right.end(),[](float v){return v==0;}),"Unmuted external routes never double local audio");
    run(p.master,Stop{});
    for(auto* commands:{&p.master,&p.worker})
    {
        ProjectSaveSnapshot save;check(commands->prepareProjectSave(save).ok(),"Mute save snapshot");
        const auto file=p.root/(commands==&p.master?"mute-master.opendaw":"mute-worker.opendaw");
        check(writeProjectFile(file,*save.project,save.nextId).ok(),"Mute save");
        ProjectState restored;check(readProjectFile(file,restored).ok() && restored==*save.project,"Mute and automation survive exact save/load roundtrip");
    }
    p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
    p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
    p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Mute reconnect acknowledged");
    check(!hotfixChannel(p,p.master,*p.ma,child).mute && !hotfixChannel(p,p.worker,*p.wa,remote).mute,"Unmute survives reconnect");
}
void hotfixModesCase(Pair& p,bool resume=false,bool failure=false)
{
    const auto track=p.shared(p.master,TrackKind::midi,"Hotfix mode instrument");
    p.wait([&]{return p.named(p.worker,"Hotfix mode instrument")!=0;},"Mode source shared");
    const auto remote=p.named(p.worker,"Hotfix mode instrument");
    const auto clip=run(p.master,AddMidiClip{track,{},7680,"Mode notes"});run(p.master,CreateNotes{clip,{{60,0,3840,100,1}}});
    auto factory=std::make_shared<PerformanceFactory>();p.wa->setPluginFactory(factory);
    run(p.worker,PluginTransaction{{LoadPlugin{remote,0,true,performancePlugin(true,7),"0123456789ABCDEF0123456789ABCDEF"},LoadPlugin{remote,0,false,performancePlugin(false,11),"0123456789ABCDEF0123456789ABCDEF"}}});
    p.volume(p.master,p.host,.5);p.equal(.5);check(p.ma->prepare(48000),"Mode master engine prepared");
    const auto originalLink=p.mt().clusterMaster.id;std::string renderedHash,renderedPath;
    const auto select=[&](ClusterPlaybackMode mode){
        const auto error=p.ms.setPlayback(p.host,mode);
        if(error.isNotEmpty())throw std::runtime_error("Mode transition rejected: "+error.toStdString());
        p.wait([&]{return p.wt().clusterPlayback.mode==mode && p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Mode acknowledged without another offer");
        check(p.mt().clusterMaster.id==originalLink && p.wt().clusterMaster.id==originalLink,"Mode change preserves exact accepted link");
        check(p.ma->waitForGraph(p.master.snapshot().revision),"Mode graph built");p.ma->render(nullptr,nullptr,0);
        if(!renderedHash.empty())check(p.mt().clusterPlayback.rendered && p.mt().clusterPlayback.rendered->hash==renderedHash && std::filesystem::is_regular_file(std::filesystem::u8path(renderedPath)),"Mode change preserves validated render");
    };
    const auto live=[&]{
        select(ClusterPlaybackMode::live);const auto previousEpoch=p.ma->clusterStream().stats().epoch;
        run(p.master,Seek{0});run(p.master,Play{});std::array<float,512> left{},right{};
        for(int n=0;n<26;++n)
        {
            const auto before=p.ma->clusterStream().stats().received;p.ma->render(left.data(),right.data(),left.size());
            p.wait([&]{return p.ma->clusterStream().stats().received>before;},"Fresh Live stream returns PCM after mode switch",10000);
        }
        check(std::abs(left.back()-.1f)<1e-5,"Restarted Live audio has exactly one instrument/effect/bus path");
        engine::ClusterAudioBlock old{p.host,previousEpoch,0};check(!p.ma->clusterStream().receive(old),"Old stream epoch is rejected");
        check(p.ws.status()["processing"].size()==1,"One processing session per accepted channel");
        run(p.master,Stop{});p.ma->render(left.data(),right.data(),1);
    };
    const auto render=[&]{
        select(ClusterPlaybackMode::render);check(p.ms.render(p.host).isEmpty(),"Render through existing binding");
        p.wait([&]{return p.mt().clusterPlayback.rendered && !bool(p.ms.status()["channels"][0]["rendering"]);},"Render result validated and transferred",30000);
        check(p.ms.status()["channels"][0]["renderError"].toString().isEmpty(),"Render completes successfully");
        renderedHash=p.mt().clusterPlayback.rendered->hash;renderedPath=p.mt().clusterPlayback.rendered->path;
    };
    if(failure)
    {
        render();factory->stats->fail=true;select(ClusterPlaybackMode::live);
        run(p.master,Seek{0});run(p.master,Play{});std::array<float,512> left{},right{};
        p.wait([&]{p.ma->render(left.data(),right.data(),left.size());return p.ms.channelState(p.host)=="audioStartFailed";},"Audio startup failure has a distinct confirmed-link status",10000);
        check(p.mt().clusterPlayback.rendered->hash==renderedHash && std::filesystem::is_regular_file(std::filesystem::u8path(renderedPath)),"Failed Live startup retains the rendered result");
        factory->stats->fail=false;run(p.master,Stop{});p.ma->render(left.data(),right.data(),1);
        select(ClusterPlaybackMode::disabled);live();return;
    }
    if(resume)
    {
        live();render();
        const auto file=p.root/"saved-master-binding.opendaw";run(p.master,SaveProject{file});run(p.master,LoadProject{file});
        // Loading a saved, already accepted binding rebuilds the runtime. The
        // ordinary mode action must resume it without asking to pair again.
        live();
        const auto workerFile=p.root/"saved-worker-binding.opendaw";run(p.worker,SaveProject{workerFile});run(p.worker,LoadProject{workerFile});
        p.wait([&]{return p.ws.channelState(p.bus)=="synchronized" && p.ms.channelState(p.host)=="synchronized";},"Saved worker binding resumes after runtime restart",10000);
        render();live();
        for(const auto mode:{ClusterPlaybackMode::live,ClusterPlaybackMode::render})
        {
            select(mode);const auto oldConnection=p.mw->connection(p.workerId);
            p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
            check(p.ms.setPlayback(p.host,ClusterPlaybackMode::live)=="offline","Disconnected mode action reports Offline");
            p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
            p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Mode reconnect acknowledged");
            check(p.mw->connection(p.workerId)!=oldConnection,"Reconnect has a new authenticated connection serial");
            live();
        }
        return;
    }
    for(int repeat=0;repeat<3;++repeat)
    {
        select(ClusterPlaybackMode::disabled);live();render();live();
        select(ClusterPlaybackMode::disabled);live();
        select(ClusterPlaybackMode::render);select(ClusterPlaybackMode::disabled);render();live();
    }
}
void hotfixDiagnosticsCase(Pair& p)
{
    const auto caps=p.ww->capabilities();
    const auto connect=[&](const Json& capability){p.mw->disconnected(p.workerId);p.mw->connected(p.workerId,capability);};
    p.mw->disconnected(p.workerId);
    check(p.ms.setPlayback(p.host,ClusterPlaybackMode::live)=="offline","Offline has a distinct cause");
    auto missing=caps.clone();missing["c34MasterSync"].getDynamicObject()->removeProperty("performance");connect(missing);
    check(p.ms.setPlayback(p.host,ClusterPlaybackMode::live)=="missingCapability","Missing performance capability has a distinct cause");
    auto incompatible=caps.clone();incompatible["c34MasterSync"].getDynamicObject()->setProperty("engineRevision","incompatible-qa-engine");connect(incompatible);
    check(p.ms.setPlayback(p.host,ClusterPlaybackMode::live)=="incompatibleRevision" && !p.mw->performanceSupported(p.workerId),"Different DSP revisions cannot enable audio");
    connect(caps);p.cycle();
    const auto host=run(p.master,AddTrack{TrackKind::clusterHost,"Not yet accepted"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=p.workerId.toStdString();run(p.master,ConfigureClusterTrack{host,assignment,{}});
    check(p.ms.offer(host).isEmpty(),"Offer a distinct new binding");
    check(p.ms.setPlayback(host,ClusterPlaybackMode::live)=="bindingUnconfirmed","A new unaccepted binding never inherits authority from the authenticated peer");
    const auto oldConnection=p.mw->connection(p.workerId);connect(caps);
    auto request=object({{"version",1},{"kind","audio-request"},{"origin",p.masterId},{"link",object({{"id",juce::String(p.mt().clusterMaster.id)},{"master",p.masterId},{"worker",p.workerId},{"track",id(p.host)}})},{"generation",p.ms.status()["channels"][0]["generation"]},{"sequence","0"},{"request",""},{"epoch","1"},{"frame","0"},{"tick",0},{"rate",48000},{"playing",false}});
    check(!p.mw->send(p.workerId,request,oldConnection),"Retired connection cannot enqueue audio onto a new authenticated session");
}
}
