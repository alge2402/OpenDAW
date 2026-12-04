#pragma once
inline void c310Hotfix3InstrumentCase(Pair& p)
{
    const auto directory=c38FontSource(p);const auto track=run(p.worker,AddTrack{TrackKind::midi,"Scoped instrument QA"});
    auto& owner=p.ws.hostResources();auto& controller=p.ms.hostResources();c38Scan(owner,p,directory);
    auto rights=std::make_shared<unsigned>(159u);p.ws.setCommandAuthorization([rights,peer=p.masterId](const juce::String& actual,unsigned required){return actual==peer && (*rights&required)==required;});
    check(controller.refresh(p.workerId,"tracks").isEmpty(),"Receive exact remote owner revision");
    p.wait([&]{return !bool(controller.catalog(p.workerId,"tracks")["busy"]);},"Current resource scope");
    juce::String hash;for(const auto& row:*owner.catalog(p.workerId,"soundfonts")["rows"].getArray())if(int(row["bank"])==37)hash=row["sha256"].toString();
    const auto action=object({{"op","assignSoundFont"},{"track",id(track)},{"sha256",hash},{"bank",37},{"program",5}});
    auto request=controller.command(p.workerId,action);
    p.wait([&]{return controller.operation(request)["state"].toString()!="pending";},"Assignment with only independent musical/instrument rights",15000);
    check(controller.operation(request)["state"]==Json("assigned") && p.track(p.worker,track).instrument.kind==InstrumentKind::soundFont,"No destructive permission or folder grant needed");
    const auto assignment=p.track(p.worker,track).instrument;
    run(p.worker,Undo{});check(p.track(p.worker,track).instrument.kind!=InstrumentKind::soundFont,"Whole instrument transaction supports undo");
    run(p.worker,Redo{});check(p.track(p.worker,track).instrument==assignment,"Redo restores exact font and preset");
    check(controller.refresh(p.workerId,"tracks").isEmpty(),"Refresh post-history scope");
    p.wait([&]{return !bool(controller.catalog(p.workerId,"tracks")["busy"]);},"Post-history scope received");
    // Deliver the authentic command synchronously, revoke after acceptance and
    // before the owner's pump can commit the background loader result.
    p.direct=false;request=controller.command(p.workerId,action);Json packet;
    while(auto frame=p.mw->outgoing(p.workerId))if(frame->operator[]("type")==Json("c34") && int(frame->operator[]("count"))==1){auto body=juce::JSON::parse(frame->operator[]("data").toString());if(body["kind"]==Json("resource-command"))packet=body;}
    check(packet.isObject(),"Capture authentic revision-scoped command");
    const auto revision=p.worker.snapshot().revision;
    owner.receive(p.masterId,p.ww->connection(p.masterId),packet);*rights=0;p.direct=true;
    p.wait([&]{return controller.operation(request)["state"]==Json("failed");},"Revoke accepted load before commit",15000);
    check(controller.operation(request)["error"]==Json("worker_permission_denied") && p.worker.snapshot().revision==revision && p.track(p.worker,track).instrument==assignment,"Revoked background load has no project mutation");
}
