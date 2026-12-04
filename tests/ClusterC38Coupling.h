#pragma once
#include <opendaw/bridge/ClusterHost.h>
inline void c38CouplingCase(Pair& p,const std::string& mode)
{
    if(mode=="c38_coupling_settings")
    {
        HostSettings settings;auto encoded=hostSettingsJson(settings);encoded.getDynamicObject()->removeProperty("couplingStrategy");
        HostSettings decoded;check(parseHostSettings(encoded,decoded) && decoded.couplingStrategy==1,"Legacy settings preserve exact-known-link reconnect behavior");
        for(int strategy=0;strategy<3;++strategy){settings.couplingStrategy=strategy;check(parseHostSettings(hostSettingsJson(settings),decoded) && decoded.couplingStrategy==strategy,"All three user preferences roundtrip separately from song data");}
        encoded=hostSettingsJson(settings);encoded.getDynamicObject()->setProperty("couplingStrategy",3);check(!parseHostSettings(encoded,decoded),"Unknown coupling policy rejected");
        encoded.getDynamicObject()->setProperty("couplingStrategy","1");check(!parseHostSettings(encoded,decoded),"Policy must be a bounded integer");
        const auto revision=p.master.snapshot().revision;p.ms.setCouplingStrategy(0);p.ms.setCouplingStrategy(2);check(p.master.snapshot().revision==revision,"Preference changes do not edit a song");return;
    }
    p.ms.setCouplingStrategy(0);p.ws.setCouplingStrategy(0);p.link();
    const auto masterTracks=p.master.snapshot().trackCount,workerTracks=p.worker.snapshot().trackCount;const auto savedMaster=p.mt().clusterMaster,savedWorker=p.wt().clusterMaster;
    p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
    check(p.ms.status()["channels"].size()==0 && p.ws.status()["channels"].size()==0,"Manual policy revokes in-memory coupling on disconnect");
    check(p.mt().clusterMaster==savedMaster && p.wt().clusterMaster==savedWorker,"Manual disconnect preserves saved project mappings");
    const auto connect=[&]{p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());};
    if(mode=="c38_coupling_manual" || mode=="c38_coupling_confirm")
    {
        p.ws.setCouplingStrategy(mode=="c38_coupling_confirm"?2:0);
        // A new offer has no saved worker-side mapping in this part of the test.
        if(mode=="c38_coupling_confirm")run(p.worker,MixerTransaction{{SetClusterMasterLink{p.bus,{}}}});
        connect();p.cycle(12);check(p.ms.status()["channels"].size()==0,"Manual master does not recreate an offer on reconnect");
        const auto workerRevision=p.worker.snapshot().revision;check(p.ms.offer(p.host).isEmpty(),"User explicitly selects known worker and host track");
        p.wait([&]{return p.ws.status()["offers"].size()==1;},"Manual/new confirmation offer shown");
        check(p.worker.snapshot().revision==workerRevision && p.worker.snapshot().trackCount==workerTracks,"New offer alone never creates or overwrites a track");
        const auto offer=p.ws.status()["offers"][0];check(p.ws.accept(offer["id"].toString(),p.bus,juce::Uuid().toString()).isNotEmpty(),"Stale offer generation cannot confirm a changed offer");
        check(p.ws.accept(offer["id"].toString(),p.bus,offer["generation"].toString()).isEmpty(),"Explicit exact mapping confirmed");
        p.wait([&]{return p.ws.channelState(p.bus)=="synchronized";},"Confirmed channel resumes");
        check(p.master.snapshot().trackCount==masterTracks && p.worker.snapshot().trackCount==workerTracks,"Reconnect/confirmation does not duplicate master or worker tracks");return;
    }
    if(mode=="c38_coupling_ambiguous")
    {
        const auto other=run(p.worker,AddTrack{TrackKind::submix,"Ambiguous saved link"});
        const auto inserted=p.worker.execute(MixerTransaction{{SetClusterMasterLink{other,savedWorker}}});
        if(!inserted.ok()){check(inserted.error==Error::invalidProject,"Model may reject ambiguous saved identity before resume");return;}
        p.ms.setCouplingStrategy(1);p.ws.setCouplingStrategy(1);connect();p.cycle(24);
        check(p.ws.status()["channels"].size()==0 && p.ws.status()["couplingError"].toString().isNotEmpty(),"Ambiguous saved links are never selected automatically");
        check(p.worker.snapshot().trackCount==workerTracks+1 && p.wt().clusterMaster==savedWorker,"Ambiguity reporting preserves both local tracks");
        if(p.ws.status()["offers"].size()){const auto offer=p.ws.status()["offers"][0];check(p.ws.accept(offer["id"].toString(),0,offer["generation"].toString()).isNotEmpty(),"Explicit accept still cannot choose between duplicate object identities silently");}return;
    }
    if(mode=="c38_coupling_identity")
    {
        connect();auto replacement=savedMaster;replacement.id=juce::Uuid().toString().toStdString();run(p.master,MixerTransaction{{SetClusterMasterLink{p.host,replacement}}});
        check(p.ms.offer(p.host).isEmpty(),"An explicitly changed master link can be offered");
        p.wait([&]{return p.ws.status()["offers"].size()==1;},"Conflicting duplicate offer is visible");
        const auto offer=p.ws.status()["offers"][0];
        check(p.ws.accept(offer["id"].toString(),0,offer["generation"].toString())=="duplicate","Same actual host master cannot be coupled twice under a different link UUID");
        check(p.worker.snapshot().trackCount==workerTracks && p.wt().clusterMaster==savedWorker,"Duplicate offer preserves the original mapping");
        p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();check(p.ws.status()["offers"].size()==0,"Offline offers cannot be accepted");
        const auto unknown=juce::Uuid().toString();check(!p.ww->receive(unknown,object({{"type","c34"},{"transfer",juce::Uuid().toString()},{"index",0},{"count",1},{"data","{}"}})),"Unregistered identity cannot introduce a coupling offer");return;
    }
    check(mode=="c38_coupling_known","Known policy test name");
    const auto masterFile=p.root/"master-mapping.opendaw",workerFile=p.root/"worker-mapping.opendaw";
    check(writeProjectFile(masterFile,*p.master.clusterProject(),p.master.nextClusterObjectId()).ok() && writeProjectFile(workerFile,*p.worker.clusterProject(),p.worker.nextClusterObjectId()).ok(),"Concrete host/track mappings are saved in the two project documents");
    run(p.master,NewProject{});run(p.worker,NewProject{});p.cycle();
    run(p.master,LoadProject{masterFile});run(p.worker,LoadProject{workerFile});p.cycle();
    check(p.mt().clusterMaster==savedMaster && p.wt().clusterMaster==savedWorker,"Opening songs restores exact host IDs and object mappings");
    p.ms.setCouplingStrategy(1);p.ws.setCouplingStrategy(1);connect();
    p.wait([&]{return p.ms.channelState(p.host)=="synchronized" && p.ws.channelState(p.bus)=="synchronized";},"Known unique saved mapping resumes automatically after open");
    check(p.master.snapshot().trackCount==masterTracks && p.worker.snapshot().trackCount==workerTracks && p.ws.status()["offers"].size()==0,"Known restore creates neither duplicate tracks nor new confirmation offers");
}
