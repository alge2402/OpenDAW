#pragma once
inline void c310Hotfix7Case(Pair& p,const std::string& mode)
{
    check(p.master.snapshot().trackCount==0 && p.worker.snapshot().trackCount==0,"No cluster tracks required");
    unsigned rights=191;
    p.ws.setRemoteAuthorization([&](const auto&,unsigned groups){return (rights&groups)==groups;},[](const auto&){return true;});
    p.ms.setRemoteAuthorization([](const auto&,unsigned){return true;},[](const auto&){return true;});
    check(p.ms.selectRemoteHost(p.workerId).isEmpty() && p.ws.selectRemoteHost(p.masterId).isEmpty(),"Both direct views selected");
    p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && bool(p.ws.remoteStatus()["ready"]);},"Both owner snapshots ready",15000);
    const auto send=[&](MasterSync& sync,const Command& command)
    {
        p.wait([&]{return bool(sync.remoteStatus()["ready"]);},"Ready before owner command",15000);
        const auto request=sync.submitRemoteUiCommand(command,value(sync.remoteStatus()["revision"]));check(request.isNotEmpty(),"Typed owner command queued");
        p.wait([&]{return bool(sync.remoteStatus()["ready"]) && sync.remoteStatus()["commandResult"]["request"].toString()==request;},"Owner ACK received",15000);
        check(bool(sync.remoteStatus()["commandResult"]["reply"]["ok"]),"Actual owner accepted command");
    };
    const auto before=p.worker.snapshot().revision,local=p.master.snapshot().revision;
    if(mode=="h7_rights")
    {
        rights=0;p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && int(p.ms.remoteStatus()["ownerContext"]["ui_groups"])==0;},"Read-only advertised");
        check(p.ms.submitRemoteUiCommand(SetMetronome{true},before).isEmpty(),"Read-only metronome denied");
        check(!p.worker.metronomeEnabled(),"Denied command does not enable owner");return;
    }
    p.worker.configureMetronomePreference(p.root/"metronome.txt");
    struct ResetInterceptor{CommandService& commands;~ResetInterceptor(){commands.transportCommand={};}} reset{p.worker};
    unsigned executed{};p.worker.transportCommand=[&](const Command& c)->std::optional<Result>{if(std::holds_alternative<SetMetronome>(c))++executed;return {};};
    send(p.ms,SetMetronome{true});send(p.ms,SetMetronomeOutput{true});
    check(p.worker.metronomeEnabled() && p.worker.metronomeLocalOutput() && !p.master.metronomeEnabled(),"Only selected owner changes; controller remains silent");
    check(executed==1 && p.worker.snapshot().revision==before && p.master.snapshot().revision==local,"Exactly one owner execution, no song revision");
    p.wait([&]{return bool(p.ms.remoteStatus()["transport"]["metronome"]);},"Local runtime state published without song revision");
    run(p.worker,SetMetronome{false});
    p.wait([&]{return !bool(p.ms.remoteStatus()["transport"]["metronome"]);},"Owner-local change visible remotely");
    send(p.ws,SetMetronome{true});check(p.master.metronomeEnabled() && !p.worker.metronomeEnabled(),"Reverse command acts on master");
    if(mode=="h7_reconnect")
    {
        const auto view=p.ms.remoteStatus()["view"].toString();p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
        check(!bool(p.ms.remoteStatus()["ready"]),"Offline cannot command or follow");
        p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
        p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && p.ms.remoteStatus()["view"].toString()!=view && p.ms.remoteStatus()["transport"].isObject();},"New view receives current owner clock",15000);
        check(!bool(p.ms.remoteStatus()["transport"]["metronome"]),"No stale pre-disconnect metronome replay");return;
    }
    send(p.ms,SetTempo{151});send(p.ms,SetTimeSignature{{7,8}});
    check(p.worker.snapshot().project.tempoBpm==151 && p.worker.snapshot().project.timeSignature==TimeSignature{7,8},"Tempo/meter executed on owner without routing");
    send(p.ms,Seek{96000});send(p.ms,Play{});
    p.wait([&]{return bool(p.ms.remoteStatus()["transport"]["playing"]);},"Owner playing confirmed even when controller engine is stopped");
    check(!p.ma->isPlaying() && p.wa->isPlaying(),"Remote transport never starts replica audio");
    send(p.ms,Stop{});p.wait([&]{return !bool(p.ms.remoteStatus()["transport"]["playing"]);},"Confirmed stop reaches view");
    p.worker.transportCommand={};
}
