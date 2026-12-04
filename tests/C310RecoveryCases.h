#pragma once
#include "ClusterProjectSaveCases.h"
#include "../src/bridge/ClusterSecurity.h"
inline void c310RecoveryCase(Pair& p,const std::string& mode)
{
    const auto midi=p.shared(p.worker,TrackKind::midi,"Worker survives restart");const auto clip=run(p.worker,AddMidiClip{midi,{},3840,"Frühling"});run(p.worker,CreateNotes{clip,{{60,0,960,100,1},{64,0,960,100,1},{67,0,960,100,1}}});
    run(p.worker,MixerTransaction{{AddAutomationPoint{midi,AutomationTarget::volume,960,.7}}});
    saveProject(p,p.root/"Frühling-Cluster.opendaw");
    p.wait([&]{const auto worker=p.ws.status()["projectLifecycle"]["restartCheckpoint"],known=p.ms.status()["projectLifecycle"]["restartPeers"];return bool(worker["ready"]) && known.size()==1 && known[0]["sha256"].toString()==worker["sha256"].toString();},"Both hosts agree on the latest durable restart checkpoint",10000);
    if(mode=="c310_restart_pending")
    {run(p.worker,RenameTrack{midi,"Committed immediately before crash"});check(!bool(p.ws.status()["projectLifecycle"]["restartCheckpoint"]["ready"]),"History commit durably invalidates old checkpoint before any pump or acknowledgement");}
    else p.ws.prepareShutdown();const auto expected=p.worker.clusterProject();const auto binding=p.wt().clusterMaster.id;
    const auto restart=p.root/"worker-conflicts-project/restart";
    if(mode=="c310_restart_corrupt")
    {
        auto body=juce::JSON::parse(juce::String::fromUTF8(detail::readPrivate(restart/"checkpoint.json",false,32*1024*1024).c_str()));body["checkpoint"].getDynamicObject()->setProperty("sha256",juce::String::repeatedString("0",64));detail::writePrivate(restart/"checkpoint.json",encode(body).toStdString());
    }
    if(mode=="c310_restart_divergent")
    {
        auto changed=std::make_shared<ProjectState>(*expected);changed->tracks.push_back({changed->nextId++,TrackKind::midi,"Unconfirmed foreign checkpoint change"});
        auto task=captureCheckpoint(changed,p.workerId,changed->identity,p.worker.snapshot().revision,p.root/"divergent");p.wait([&]{return task->done.load();},"Prepare intentionally divergent but internally valid checkpoint");check(task->error.isEmpty(),"Divergent checkpoint is valid data, not a checksum failure");
        auto metadata=juce::JSON::parse(juce::String::fromUTF8(detail::readPrivate(restart/"state.json").c_str()));metadata.getDynamicObject()->setProperty("sha256",juce::String(task->checkpoint.sha256));detail::writePrivate(restart/"state.json",encode(metadata).toStdString());detail::writePrivate(restart/"checkpoint.json",encode(object({{"serial",metadata["serial"]},{"checkpoint",checkpointJson(task->checkpoint)}})).toStdString());
    }
    p.direct=false;p.pumpWorker=false;p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
    auto audio=std::make_unique<engine::AudioEngine>();CommandService boot(*audio);auto wire=std::make_shared<MasterSyncWire>(true);MasterSync sync(boot,p.workerId,true,p.root/"worker-conflicts",wire);
    sync.setBindingAuthorization([&](const juce::String& peer,const ClusterMasterLink& link,bool fresh){return !fresh && peer==p.masterId && link.id==binding && link.workerNode==p.workerId.toStdString();},{});
    p.mw->connected(p.workerId,wire->capabilities());wire->connected(p.masterId,p.mw->capabilities());
    p.secondary=[&]{sync.pump();p.transfer(p.mw,wire,p.workerId,p.masterId);p.transfer(wire,p.mw,p.masterId,p.workerId);};
    if(mode=="c310_restart")
    {
        p.wait([&]{return bool(p.ms.status()["projectLifecycle"]["synchronized"]) && bool(sync.status()["projectLifecycle"]["synchronized"]) && sync.channelState(p.bus)=="synchronized";},"Worker automatically restores, authenticates generation and rebinds without reopening",15000);
        check(boot.snapshot().trackCount==2 && boot.snapshot().noteCount==3 && boot.clusterMasterTrack(p.bus)->clusterMaster.id==binding,"Restart retains exact binding and object IDs without duplicate tracks");
        check(boot.clusterProject()->identity==expected->identity && p.track(boot,midi).clips[0].id==clip,"Song generation and original clip ID survive process state reconstruction");
        const auto count=p.master.snapshot().trackCount;p.cycle(100);check(p.master.snapshot().trackCount==count && boot.snapshot().trackCount==2,"Late recovery messages do not create a second bus");
    }
    else
    {
        p.wait([&]{return sync.status()["projectLifecycle"]["restartError"].toString().isNotEmpty() || bool(sync.status()["projectLifecycle"]["restartRestored"]);},"Invalid or divergent recovery is resolved without silent overwrite",10000);
        p.cycle(40);check(!bool(p.ms.status()["projectLifecycle"]["synchronized"]) && p.master.snapshot().noteCount==3,"Master rejects an unconfirmed restart checkpoint and preserves its data");
        check(mode=="c310_restart_divergent"?boot.snapshot().trackCount==3:boot.snapshot().trackCount==0,"Pending/corrupt state is never installed; divergent local data remains protected");
    }
    p.secondary={};
}
