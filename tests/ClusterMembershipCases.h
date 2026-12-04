#pragma once
#include "ClusterProjectSaveCases.h"
namespace opendaw::tests::c34
{
inline void membershipRejectionCase(const std::filesystem::path& root)
{
    Pair p(root);p.link();startNew(p);confirmNew(p);
    p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]);},"Original two-host generation active");
    const auto original=p.master.clusterProject()->identity;p.link();
    auto audio=std::make_unique<engine::AudioEngine>();CommandService third(*audio);const auto id=juce::Uuid().toString();
    auto wire=std::make_shared<MasterSyncWire>(true);MasterSync sync(third,id,true,root/"third-conflicts",wire);
    p.mw->connected(id,wire->capabilities());wire->connected(p.masterId,p.mw->capabilities());
    p.secondary=[&]{sync.pump();p.transfer(p.mw,wire,id,p.masterId);p.transfer(wire,p.mw,p.masterId,id);};
    const auto host=run(p.master,AddTrack{TrackKind::clusterHost,"Additional worker"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=id.toStdString();run(p.master,ConfigureClusterTrack{host,assignment,{}});
    check(p.ms.offer(host).isEmpty(),"Explicit offer to additional worker");
    p.wait([&]{return sync.status()["offers"].size()==1;},"Additional worker receives binding");
    check(sync.accept(sync.status()["offers"][0]["id"].toString()).isEmpty(),"Additional worker explicitly accepts binding");
    p.wait([&]{return sync.channelState(third.tracks().items.front().id)=="synchronized" && third.projectSwitchBlocker().empty();},"Additional channel ready");
    readyProject(p);
    const auto beforeMaster=*p.master.clusterProject(),beforeWorker=*p.worker.clusterProject(),beforeThird=*third.clusterProject();
    p.master.setProjectFileBusy(true);
    const auto refused=p.ms.saveClusterProject(root/"three-host.opendaw",true);
    check(refused.isNotEmpty(),"Busy file operation rejects save before prepare");
    p.cycle(20);
    check(lifecycle(p.ms)["state"].toString()=="Active" && lifecycle(p.ws)["state"].toString()=="Active","Rejected membership extension must retain the original active participants");
    check(!p.master.projectLifecycleLocked() && !p.worker.projectLifecycleLocked(),"Rejected save cannot lock the existing generation");
    check(*p.master.clusterProject()==beforeMaster && *p.worker.clusterProject()==beforeWorker && *third.clusterProject()==beforeThird,"Rejected save retains all three projects exactly");
    p.master.setProjectFileBusy(false);readyProject(p);
    check(p.ms.saveClusterProject(root/"three-host.opendaw",true).isEmpty(),"Explicit retry accepts current three-host membership");
    p.wait([&]{return bool(lifecycle(p.ms)["saveWritten"]) && bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]) && bool(lifecycle(sync)["synchronized"]);},"All three save and acknowledge the new common generation",10000);
    const auto saved=p.master.clusterProject()->identity;
    check(saved.participants.size()==3 && saved.songId==original.songId && saved.songGeneration!=original.songGeneration,"Joining participant updates the generation while preserving song identity");
    check(saved==p.worker.clusterProject()->identity && saved==third.clusterProject()->identity,"All three owners confirm exact saved identity");
}
}
