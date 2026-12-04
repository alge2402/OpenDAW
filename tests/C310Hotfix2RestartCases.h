#pragma once
#include "ClusterProjectSaveCases.h"
#include "../src/bridge/ClusterSecurity.h"
inline void c310Hotfix2RestartCase(Pair& p,const std::string& mode)
{
    p.ms.setAutomaticRecovery(true);
    const auto midi=p.shared(p.worker,TrackKind::midi,"Flöte");const auto clip=run(p.worker,AddMidiClip{midi,{},3840,"Frühling"});
    run(p.worker,CreateNotes{clip,{{60,0,960,100,1},{64,960,960,90,1}}});
    saveProject(p,p.root/"Frühling-Hotfix2.opendaw");
    p.wait([&]{const auto master=p.ms.status()["projectLifecycle"],worker=p.ws.status()["projectLifecycle"];return bool(master["restartCheckpoint"]["ready"]) && bool(worker["restartCheckpoint"]["ready"]) && master["restartPeers"].size()==1 && master["restartPeers"][0]["sha256"].toString()==worker["restartCheckpoint"]["sha256"].toString();},"Both durable owner checkpoints and their confirmed hashes are ready",15000);
    p.ms.prepareShutdown();p.ws.prepareShutdown();const auto expected=p.master.clusterProject()->identity;const auto binding=p.wt().clusterMaster.id;
    if(mode=="h2_restart_master_corrupt")
    {
        const auto path=p.root/"master-conflicts-project/restart/checkpoint.json";auto data=juce::JSON::parse(juce::String::fromUTF8(detail::readPrivate(path,false,32*1024*1024).c_str()));data["checkpoint"].getDynamicObject()->setProperty("sha256",juce::String::repeatedString("0",64));detail::writePrivate(path,encode(data).toStdString());
    }
    if(mode=="h2_restart_divergent")
    {
        auto changed=std::make_shared<ProjectState>(*p.worker.clusterProject());changed->tracks.push_back({changed->nextId++,TrackKind::midi,"Unconfirmed offline work"});
        auto task=captureCheckpoint(changed,p.workerId,changed->identity,p.worker.snapshot().revision,p.root/"changed-worker");p.wait([&]{return task->done.load();},"Prepare divergent but internally valid worker checkpoint");check(task->error.isEmpty(),"Valid divergent data");
        const auto root=p.root/"worker-conflicts-project/restart";auto meta=juce::JSON::parse(juce::String::fromUTF8(detail::readPrivate(root/"state.json").c_str()));meta.getDynamicObject()->setProperty("sha256",juce::String(task->checkpoint.sha256));detail::writePrivate(root/"state.json",encode(meta).toStdString());detail::writePrivate(root/"checkpoint.json",encode(object({{"serial",meta["serial"]},{"checkpoint",checkpointJson(task->checkpoint)}})).toStdString());
    }
    p.direct=false;p.pumpWorker=false;
    auto ma=std::make_unique<engine::AudioEngine>(),wa=std::make_unique<engine::AudioEngine>();CommandService master(*ma),worker(*wa);
    auto mw=std::make_shared<MasterSyncWire>(false),ww=std::make_shared<MasterSyncWire>(true);
    MasterSync ms(master,p.masterId,false,p.root/"master-conflicts",mw),ws(worker,p.workerId,true,p.root/"worker-conflicts",ww);
    if(mode!="h2_restart_disabled")ms.setAutomaticRecovery(true);
    ws.setBindingAuthorization([&](const auto& peer,const auto& link,bool fresh){return !fresh && peer==p.masterId && link.id==binding;},{});
    mw->connected(p.workerId,ww->capabilities());ww->connected(p.masterId,mw->capabilities());
    const auto cycle=[&]{ms.pump();ws.pump();p.transfer(mw,ww,p.workerId,p.masterId);p.transfer(ww,mw,p.masterId,p.workerId);std::this_thread::sleep_for(std::chrono::milliseconds(5));};
    const auto wait=[&](auto ready,const char* reason){c32test::wait([&]{cycle();return ready();},reason,15000);};
    if(mode=="h2_restart_both")
    {
        try{wait([&]{return bool(ms.status()["projectLifecycle"]["synchronized"]) && bool(ws.status()["projectLifecycle"]["synchronized"]) && ws.channelState(p.bus)=="synchronized";},"Master and worker resume their exact confirmed generation without project reopen or new binding");}
        catch(...){std::ofstream(p.root/"h2-restart-failure.json")<<juce::JSON::toString(object({{"master",ms.status()},{"worker",ws.status()}}),true,17);throw;}
        check(master.clusterProject()->identity==expected && worker.clusterProject()->identity==expected,"Shared identity survives both process reconstructions");
        check(master.snapshot().noteCount==2 && worker.snapshot().noteCount==2 && master.snapshot().trackCount==2 && worker.snapshot().trackCount==2,"Exact musical content restored without duplicate buses");
        check(worker.clusterMasterTrack(p.bus)->clusterMaster.id==binding && p.track(worker,midi).clips[0].id==clip,"Original binding, track and clip identities retained");
    }
    else
    {
        wait([&]{return mode=="h2_restart_master_corrupt"?ms.status()["projectLifecycle"]["restartError"].toString().isNotEmpty():bool(ws.status()["projectLifecycle"]["restartRestored"]);},"Negative recovery reaches a verifiable terminal validation state");
        for(int i=0;i<100;++i)cycle();
        check(!bool(ms.status()["projectLifecycle"]["synchronized"]),"Corruption, divergence or disabled auto recovery cannot activate a cluster");
        check(master.snapshot().trackCount==(mode=="h2_restart_divergent"?2:0),"Invalid or disabled master state is never silently installed");
        if(mode=="h2_restart_divergent")check(worker.snapshot().trackCount==3,"Unconfirmed worker data is preserved for explicit recovery");
    }
}
