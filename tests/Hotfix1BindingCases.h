#pragma once
#include "../src/bridge/BindingPermissions.h"
inline void hotfix1BindingCase(Pair& p,const std::string& mode)
{
    BindingPermissions permissions;const auto file=p.root/"binding-permissions.json";
    permissions.initialise(file,p.workerId);juce::String pin=juce::String::repeatedString("a",64);
    p.ws.setBindingAuthorization([&](const auto& peer,const auto& link,bool fresh){return permissions.allows(peer,pin,link,fresh);},[&](const auto& peer,const auto& link){check(permissions.remember(peer,pin,link),"Persist exact locally accepted binding");});
    if(mode=="hotfix1_binding_offline")
    {
        p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
        p.host=run(p.master,AddTrack{TrackKind::clusterHost,"Explicit offline selection"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=p.workerId.toStdString();run(p.master,ConfigureClusterTrack{p.host,assignment,{}});
        check(permissions.setCreate(p.masterId,pin,true),"Preauthorize authenticated identity before deferred selection");
        check(p.ms.offer(p.host)=="unavailable","Explicit selection records an offline retry intent");p.cycle(8);
        check(p.mt().clusterMaster.id.empty() && p.worker.snapshot().trackCount==0,"Offline selection creates no phantom binding");
        p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
        p.wait([&]{return p.worker.snapshot().trackCount==1;},"Explicit offline selection automatically continues after reconnect without another offer action");p.bus=p.worker.tracks().items[0].id;
        p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Deferred selection synchronizes");
        p.ms.detach(p.host);p.cycle(16);
        check(p.mt().clusterMaster.id.empty() && p.ms.status()["channels"].size()==0 && p.ws.status()["channels"].size()==0 && p.worker.snapshot().trackCount==1,"Explicit detach cancels automatic retry and retains worker data");
        return;
    }
    p.host=run(p.master,AddTrack{TrackKind::clusterHost,"Authorized worker"});ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=p.workerId.toStdString();
    run(p.master,ConfigureClusterTrack{p.host,assignment,{}});check(p.ms.offer(p.host).isEmpty(),"Selecting worker offers binding");
    p.wait([&]{return p.ws.status()["offers"].size()==1;},"New binding offer arrives");
    const auto initial=p.worker.snapshot().revision;p.cycle(12);
    check(p.worker.snapshot().revision==initial && p.worker.snapshot().trackCount==0,"TLS-ready peer without explicit automatic permission cannot create a bus");
    p.wait([&]{return p.ms.channelState(p.host)=="automaticBindingPermissionRequired";},"Master sees the actual worker permission cause");
    if(mode=="hotfix1_binding_foreign")
    {
        const auto bus=run(p.worker,AddTrack{TrackKind::submix,"Foreign binding"});auto foreign=p.mt().clusterMaster;foreign.worker=true;foreign.masterNode=juce::Uuid().toString().toStdString();
        run(p.worker,MixerTransaction{{SetClusterMasterLink{bus,foreign}}});const auto before=p.worker.clusterProject();
        check(permissions.setCreate(p.masterId,pin,true),"Explicit create permission saved");p.cycle(16);
        check(p.worker.clusterProject()==before && p.ws.status()["channels"].size()==0 && p.ws.status()["couplingError"].toString()=="identity","Automatic acceptance cannot overwrite a foreign binding even with a colliding ID");
        foreign.masterNode=p.masterId.toStdString();foreign.id=juce::Uuid().toString().toStdString();run(p.worker,MixerTransaction{{SetClusterMasterLink{bus,foreign}}});const auto duplicate=p.worker.clusterProject();
        p.wait([&]{return p.ms.channelState(p.host)=="duplicate";},"Master receives the concrete automatic-binding failure cause");
        check(p.worker.clusterProject()==duplicate && p.worker.snapshot().trackCount==1 && p.ws.status()["channels"].size()==0,"A conflicting binding ID never causes a duplicate bus or an implicit takeover");return;
    }
    if(mode=="hotfix1_binding_once")
    {
        p.ws.setCouplingStrategy(2);check(permissions.setCreate(p.masterId,pin,true),"Prior broad creation permission exists before selecting one-time mode");p.cycle(12);
        check(p.worker.snapshot().trackCount==0,"One-time mode still requires a new explicit acceptance despite prior broad permission");
        const auto offer=p.ws.status()["offers"][0];check(p.ws.accept(offer["id"].toString(),0,offer["generation"].toString()).isEmpty(),"One explicit local acceptance");
        check(permissions.setCreate(p.masterId,pin,false),"Revoke broad creation while retaining the exact one-time accepted binding");
    }
    else check(permissions.setCreate(p.masterId,pin,true),"Explicit GUI-equivalent automatic permission saved");
    p.wait([&]{return p.worker.snapshot().trackCount==1;},"Authorized new binding creates bus without accept callback");p.bus=p.worker.tracks().items[0].id;
    p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Authorized binding synchronizes both sides");
    BindingPermissions restored;restored.initialise(file,p.workerId);auto link=p.mt().clusterMaster;
    check(restored.allows(p.masterId,pin,link,false),"Permission survives local profile restart");
    check(!restored.allows(p.masterId,juce::String::repeatedString("b",64),link,false),"A replaced certificate never inherits permission");
    check(!restored.allows(juce::Uuid().toString(),pin,link,false),"Another node never inherits permission");
    if(mode=="hotfix1_binding_once")check(!restored.allows(p.masterId,pin,link,true),"One-time approval does not grant creation of future bindings");
    p.ms.setCouplingStrategy(0);p.ws.setCouplingStrategy(0);p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
    p.ms.setCouplingStrategy(1);p.ws.setCouplingStrategy(1);p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
    p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Exact authorized binding resumes without a new approval");
    check(p.master.snapshot().trackCount==1 && p.worker.snapshot().trackCount==1,"Reconnect never duplicates either track");
    p.volume(p.worker,p.bus,.37);p.equal(.37);
    run(p.master,MixerTransaction{{AddAutomationPoint{p.host,AutomationTarget::pan,1920,.2}}});
    p.wait([&]{return p.wt().automation[1].points.size()==1;},"Inline automation uses existing master-to-worker data path");
    run(p.worker,MixerTransaction{{AddAutomationPoint{p.bus,AutomationTarget::volume,2880,.6}}});
    p.wait([&]{return p.mt().automation[0].points.size()==1;},"Worker-to-master automation remains bidirectional");
    if(mode=="hotfix1_binding_certificate")
    {
        p.ms.setCouplingStrategy(0);p.ws.setCouplingStrategy(0);p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();pin=juce::String::repeatedString("b",64);
        p.ms.setCouplingStrategy(1);p.ws.setCouplingStrategy(1);p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());p.cycle(20);
        check(p.ws.status()["channels"].size()==0 && p.worker.snapshot().trackCount==1,"Changed certificate blocks automatic restoration while preserving song data");
    }
}
