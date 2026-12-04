#pragma once
#include "ClusterMasterFixture.h"
namespace opendaw::tests::c34
{
inline Json lifecycle(MasterSync& sync){return sync.status()["projectLifecycle"];}
inline void startNew(Pair& p,bool fromWorker=false)
{
    p.wait([&]{return p.master.projectSwitchBlocker().empty() && p.worker.projectSwitchBlocker().empty() && (fromWorker?p.ws:p.ms).newSong().isEmpty();},"New song accepted after readiness and authenticated generation handshake");
    p.wait([&]{return lifecycle(p.ms)["state"].toString()=="Prepared" && lifecycle(p.ws)["state"].toString()=="Prepared";},"All participants prepared without discarding content");
}
inline void confirmNew(Pair& p,bool fromWorker=false,int choice=2)
{
    auto& owner=fromWorker?p.ws:p.ms;
    p.wait([&]{return bool(lifecycle(owner)["decisionRequired"]);},"Decision routed to initiating host");
    check(owner.decideNewSong(lifecycle(owner)["operation"].toString(),choice).isEmpty() || choice==1,"Explicit decision accepted");
}
inline void lifecycleCase(const std::string& mode,const std::filesystem::path& root)
{
    Pair p(root);
    if(mode=="new_unbound"){run(p.master,AddTrack{TrackKind::midi,"Current master song"});run(p.worker,AddTrack{TrackKind::midi,"Current worker song"});}
    else p.link();
    std::unique_ptr<engine::AudioEngine> thirdAudio;
    std::unique_ptr<CommandService> thirdCommands;
    std::shared_ptr<MasterSyncWire> thirdWire;
    std::unique_ptr<MasterSync> thirdSync;
    std::unique_ptr<c32test::Fixture> tls;
    const auto thirdId=juce::Uuid().toString();
    if(mode=="new_three" || mode=="new_tls" || mode=="offline_freezes_three")
    {
        thirdAudio=std::make_unique<engine::AudioEngine>();thirdCommands=std::make_unique<CommandService>(*thirdAudio);thirdWire=std::make_shared<MasterSyncWire>(true);
        thirdSync=std::make_unique<MasterSync>(*thirdCommands,thirdId,true,p.root/"third-conflicts",thirdWire);
        if(mode=="new_tls")
        {
            std::filesystem::create_directory(p.root/"tls");p.direct=false;
            tls=std::make_unique<c32test::Fixture>(p.root/"tls",std::array<juce::String,3>{p.masterId,p.workerId,thirdId},std::array<std::shared_ptr<Extension>,3>{p.mw,p.ww,thirdWire});
            tls->both();
        }
        else{p.mw->connected(thirdId,thirdWire->capabilities());thirdWire->connected(p.masterId,p.mw->capabilities());}
        p.secondary=[&]{thirdSync->pump();if(p.direct){p.transfer(p.mw,thirdWire,thirdId,p.masterId);p.transfer(thirdWire,p.mw,p.masterId,thirdId);}};
        const auto host=run(p.master,AddTrack{TrackKind::clusterHost,"Second QA worker"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=thirdId.toStdString();run(p.master,ConfigureClusterTrack{host,assignment,{}});
        check(p.ms.offer(host).isEmpty(),"Offer second worker binding");
        p.wait([&]{return thirdSync->status()["offers"].size()==1;},"Second worker receives authenticated offer");
        check(thirdSync->accept(thirdSync->status()["offers"][0]["id"].toString()).isEmpty(),"Second worker explicitly accepts binding");
        p.wait([&]{return thirdSync->channelState(thirdCommands->tracks().items.front().id)=="synchronized";},"Second worker state confirmed");
        p.wait([&]{return thirdCommands->projectSwitchBlocker().empty();},"Second worker graph matches its prepared model revision");
    }
    if(mode=="audio_barrier")
    {
        const auto track=run(p.master,AddTrack{TrackKind::midi,"Old audible song"});
        const auto clip=run(p.master,AddMidiClip{track,{},3840,"Old notes"});run(p.master,CreateNotes{clip,{{60,0,3840,100,1}}});
        check(p.ma->prepare(48000),"Prepare software audio callback");
        run(p.master,Play{});std::array<float,256> l{},r{};bool audible=false;
        p.wait([&]{p.ma->render(l.data(),r.data(),256);audible=audible || std::any_of(l.begin(),l.end(),[](float x){return std::abs(x)>.001f;});return audible;},"Original song produces real audio");
    }
    p.wait([&]{return !p.master.audioBuildStatus()->building && !p.worker.audioBuildStatus()->building;},"Initial graphs available");
    const auto masterBefore=*p.master.clusterProject(),workerBefore=*p.worker.clusterProject();
    if(mode=="prepare_timeout")
    {
        p.wait([&]{return p.ms.newSong().isEmpty();},"Master begins bounded prepare");p.direct=false;
        p.wait([&]{return lifecycle(p.ms)["state"].toString()=="Aborted";},"Prepare deadline is bounded",7000);
        check(*p.master.clusterProject()==masterBefore && *p.worker.clusterProject()==workerBefore,"Timed out prepare retains both projects");return;
    }
    if(mode=="recording")
    {
        const auto track=run(p.worker,AddTrack{TrackKind::midi,"Active recording"});p.worker.setMidiInputRoute(track,false);run(p.worker,SetRecordArm{track,0});check(p.wa->prepare(48000),"Prepare recording engine");
        std::array<float,256> l{},r{};p.secondary=[&]{p.wa->render(l.data(),r.data(),256);p.worker.pollMidiRecording();};
        p.wait([&]{return p.worker.midiRecordingStatus().ready;},"Recording input ready");run(p.worker,Record{});
        p.wait([&]{return p.ms.newSong().isEmpty();},"Master begins prepare while remote recording is active");
        p.wait([&]{return lifecycle(p.ms)["state"].toString()=="Aborted";},"Recording participant refuses preparation");
        check(p.worker.midiRecordingStatus().recording && p.worker.clusterProject()->tracks.size()==workerBefore.tracks.size()+1,"Prepare rejection never stops or discards an active recording");run(p.worker,Stop{});return;
    }
    if(mode=="render_busy")
    {
        check(p.ms.setPlayback(p.host,ClusterPlaybackMode::render).isEmpty(),"Select existing remote render path");
        p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Render mode confirmed");
        check(p.ms.render(p.host).isEmpty(),"Start actual render request");
        check(bool(p.ms.status()["channels"][0]["rendering"]),"Real render request remains pending");
        const auto refusal=p.ms.newSong();check(refusal.isNotEmpty(),"Outstanding render prevents a destructive boundary");
        check(lifecycle(p.ms)["state"].toString()=="Idle","Rejected render overlap never starts prepare");return;
    }
    Json stalePrepare;
    if(mode=="stale")
    {
        p.direct=false;p.secondary=[&]
        {
            for(int n=0;n<256;++n){auto frame=p.mw->outgoing(p.workerId);if(!frame)break;if((*frame)["body"]["kind"].toString()=="prepare")stalePrepare=frame->clone();check(p.ww->receive(p.masterId,*frame),"Intercept project frame");}
            p.transfer(p.ww,p.mw,p.masterId,p.workerId);
        };
    }
    if(mode=="busy")
    {
        p.worker.setProjectFileBusy(true);
        p.wait([&]{return p.ms.newSong().isEmpty();},"Master begins prepare");
        p.wait([&]{return lifecycle(p.ms)["state"].toString()=="Aborted";},"Worker rejects active file operation");
        check(*p.master.clusterProject()==masterBefore && *p.worker.clusterProject()==workerBefore,"Busy refusal retains all data");
        check(lifecycle(p.ms)["error"].toString().contains("Ladeoperation"),"Concrete worker refusal reason retained");p.worker.setProjectFileBusy(false);return;
    }
    const bool fromWorker=mode=="new_worker" || mode=="new_unbound";
    startNew(p,fromWorker);
    check(*p.master.clusterProject()==masterBefore && *p.worker.clusterProject()==workerBefore,"Prepare retains complete original project");
    check(!p.master.execute(Play{}).ok() && !p.worker.execute(AddTrack{TrackKind::midi,"forbidden"}).ok(),"Generation lock blocks playback and edits");
    if(mode=="audio_barrier")
    {
        std::array<float,256> l{},r{};p.ma->setPlaying(true);p.ma->render(l.data(),r.data(),256);
        check(std::all_of(l.begin(),l.end(),[](float x){return x==0;}) && std::all_of(r.begin(),r.end(),[](float x){return x==0;}) && !p.ma->isPlaying(),"Unresolved generation cannot emit old audio even through direct transport calls");
    }
    if(mode=="duplicate")
    {
        p.direct=false;p.secondary=[&]{p.transfer(p.mw,p.ww,p.workerId,p.masterId,true);p.transfer(p.ww,p.mw,p.masterId,p.workerId,true);};
    }
    if(mode=="cancel" || mode=="save_rejected" || mode=="stale")
    {
        confirmNew(p,false,mode=="save_rejected"?1:0);
        if(mode=="save_rejected")
        {
            p.wait([&]{return bool(lifecycle(p.ms)["fileChoiceRequired"]);},"Save before new selects a central destination");
            check(p.ms.setClusterSavePath(lifecycle(p.ms)["operation"].toString(),p.root/"missing-parent"/"fail.opendaw").isEmpty(),"Choose an unavailable QA save destination");
        }
        p.wait([&]{return !p.master.projectLifecycleLocked() && !p.worker.projectLifecycleLocked();},"Abort released all prepared participants");
        check(*p.master.clusterProject()==masterBefore && *p.worker.clusterProject()==workerBefore,"Cancel/failed save cannot discard project content");
        check(lifecycle(p.ms)["state"].toString()=="Aborted" && !bool(lifecycle(p.ms)["synchronized"]),"Aborted operation never reports success");
        if(mode=="stale"){check(stalePrepare.isObject(),"Captured genuine authenticated prepare");check(p.ww->receive(p.masterId,stalePrepare),"Replay reaches bounded mailbox");p.cycle(10);check(!p.worker.projectLifecycleLocked() && *p.worker.clusterProject()==workerBefore,"Aborted prepare cannot be replayed into another boundary");}return;
    }
    if(mode=="prepare_disconnect")
    {
        p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
        check(lifecycle(p.ms)["state"].toString()=="Aborted","Prepare disconnect aborts before data loss");
        check(*p.master.clusterProject()==masterBefore && *p.worker.clusterProject()==workerBefore,"Prepare disconnect retains content");
        p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
        p.wait([&]{return !p.worker.projectLifecycleLocked();},"Master abort reconciled on reconnect");return;
    }
    if(mode=="journal_restart")
    {
        auto audio=std::make_unique<engine::AudioEngine>();CommandService restored(*audio);auto wire=std::make_shared<MasterSyncWire>(true);
        MasterSync restart(restored,p.workerId,true,p.root/"worker-conflicts",wire);
        check(lifecycle(restart)["state"].toString()=="RecoveryRequired" && restored.projectLifecycleLocked(),"Unfinished journal requires actual generation reconciliation after restart");
        check(!restored.execute(Play{}).ok(),"Restart cannot play an unknown generation");return;
    }
    if(mode=="commit_disconnect")
    {
        confirmNew(p);
        // Deliver exactly the queued Commit, then remove the connection before acknowledgement.
        p.transfer(p.mw,p.ww,p.workerId,p.masterId);p.ws.pump();
        p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
        check(lifecycle(p.ms)["state"].toString()=="RecoveryRequired" && !bool(lifecycle(p.ms)["synchronized"]),"Commit loss never promises rollback or success");
        check(p.master.projectLifecycleLocked() && p.worker.projectLifecycleLocked(),"Unresolved commit remains silent and immutable");
        p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
    }
    else confirmNew(p,fromWorker);
    p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]);},"All activated generations confirmed before synchronized status",10000);
    const auto target=p.master.clusterProject()->identity;
    check(target==p.worker.clusterProject()->identity && target.type==ProjectType::cluster,"All hosts activate the exact common song identity");
    if(thirdSync)
    {
        p.wait([&]{return bool(lifecycle(*thirdSync)["synchronized"]);},"Second worker released only after common commit");
        check(thirdCommands->clusterProject()->identity==target && target.participants.size()==3 && thirdCommands->clusterProject()->tracks.empty(),"Three exact generations and complete reset");
    }
    check(target.songId!=masterBefore.identity.songId && target.songGeneration!=masterBefore.identity.songGeneration,"New globally unique song and generation");
    for(auto* commands:{&p.master,&p.worker})
    {
        const auto& state=*commands->clusterProject();
        check(state.tracks.empty() && state.plugins.empty() && state.markers.empty() && state.tempoMap.empty() && state.meterMap.empty() && state.songRegion==SongRegion{} && state.tempoBpm==120 && state.timeSignature==TimeSignature{},"Full project reset to new-song defaults");
        check(!commands->snapshot().canUndo && !commands->snapshot().dirty && !commands->snapshot().playing,"No old undo or playback state");
    }
    check(p.mw->online(p.workerId) && p.ww->online(p.masterId),"Authenticated connections survive the reset");
    if(mode=="offline_freezes_three")
    {
        p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);
        p.wait([&]{return p.master.projectLifecycleLocked() && thirdCommands->projectLifecycleLocked() && !bool(lifecycle(*thirdSync)["synchronized"]);},"One missing participant freezes the still-connected worker too");
        Json delayedOffline;
        c32test::wait([&]
        {
            p.ms.pump();for(unsigned i=0;i<256;++i){auto frame=p.mw->outgoing(thirdId);if(!frame)break;
                if((*frame)["body"]["kind"].toString()=="hello" && (*frame)["body"]["phase"].toString()=="Offline")delayedOffline=frame->clone();
                else check(thirdWire->receive(p.masterId,*frame),"Deliver recovery frame while holding one Offline hello");}
            return delayedOffline.isObject();
        },"Capture an authenticated pre-activation Offline hello",2000);
        p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
        p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]) && bool(lifecycle(*thirdSync)["synchronized"]);},"Global release waits for all actual generations and ready graphs",10000);
        check(p.master.clusterProject()->identity==target && thirdCommands->clusterProject()->identity==target,"Recovery never invents a new song or promises rollback");
        check(thirdWire->receive(p.masterId,delayedOffline),"Delayed coordinator status admitted on the unchanged authenticated session");thirdSync->pump();
        check(thirdCommands->projectLifecycleLocked(),"Late Offline status safely freezes the affected worker");
        p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]) && bool(lifecycle(*thirdSync)["synchronized"]);},"Master re-confirms activation instead of claiming synchronization with a locked worker",10000);
    }
    if(mode=="repeat")
    {
        const auto first=target;
        run(p.worker,AddTrack{TrackKind::midi,"next generation"});
        startNew(p,true);confirmNew(p,true);
        p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]);},"Second reset after old track bindings removed");
        check(p.worker.clusterProject()->identity==p.master.clusterProject()->identity && p.master.clusterProject()->identity.songGeneration!=first.songGeneration,"Persistent membership supports subsequent worker requests");
    }
}
}
