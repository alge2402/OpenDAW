#pragma once
#include "../src/bridge/RemotePermissions.h"

inline void c310Hotfix6Case(Pair& p,const std::string& mode)
{
    if(mode=="h6_persistence")
    {
        const auto path=p.root/"remote-control.json";const juce::String pin(std::string(64,'a')),changed(std::string(64,'b'));
        RemotePermissions rights;rights.initialise(path,p.workerId);
        check(rights.view(p.masterId,pin) && !rights.allows(p.masterId,pin,1),"New authenticated peer is read-only");
        check(rights.finishMigration(),"Persist first-start marker even with no legacy grants");RemotePermissions empty;empty.initialise(path,p.workerId);check(empty.present() && !empty.allows(p.masterId,pin,1),"Future MCP-only consent cannot trigger legacy import");
        check(rights.set(p.masterId,pin,true,255,true,true),"Local explicit persistent full host grant");
        RemotePermissions restored;restored.initialise(path,p.workerId);
        check(restored.allows(p.masterId,pin,255),"Full GUI host grant restored independently of MCP");
        check(!restored.allows(p.masterId,changed,1) && !restored.view(p.masterId,changed),"Certificate replacement cannot inherit view or edit");
        check(!restored.allows(juce::Uuid().toString(),pin,1),"Another identity cannot inherit certificate grant");
        check(restored.set(p.masterId,pin,true,159,true,false),"Save without automatic edit restoration");
        RemotePermissions manual;manual.initialise(path,p.workerId);
        check(manual.view(p.masterId,pin) && !manual.allows(p.masterId,pin,1),"Automatic restoration is an explicit choice");
        check(restored.set(p.masterId,pin,true,159,false,false),"Session-only grant removes old durable edit grant");
        RemotePermissions session;session.initialise(path,p.workerId);check(!session.allows(p.masterId,pin,1),"Session grant never survives restart");
        check(restored.revoke(p.masterId,pin),"Persist revocation");
        RemotePermissions revoked;revoked.initialise(path,p.workerId);check(!revoked.view(p.masterId,pin) && !revoked.allows(p.masterId,pin,1),"Revocation survives restart");
        detail::writePrivate(path,"{broken");RemotePermissions invalid;invalid.initialise(path,p.workerId);check(!invalid.allows(p.masterId,pin,1),"Corrupt grant cannot authorize writes");return;
    }
    check(p.master.snapshot().trackCount==0 && p.worker.snapshot().trackCount==0,"Start with two genuinely empty projects");
    unsigned rights=255;bool view=true;
    p.ws.setCommandAuthorization([](const auto&,unsigned){return false;});
    p.ms.setCommandAuthorization([](const auto&,unsigned){return false;});
    p.ws.setRemoteAuthorization([&](const auto&,unsigned groups){return (rights&groups)==groups;},[&](const auto&){return view;});
    p.ms.setRemoteAuthorization([](const auto&,unsigned){return true;},[](const auto&){return true;});
    check(p.ms.selectRemoteHost(p.workerId).isEmpty(),"Unbound worker selectable");
    check(p.ws.selectRemoteHost(p.masterId).isEmpty(),"Unbound master selectable");
    const auto ready=[&]{return bool(p.ms.remoteStatus()["ready"]) && bool(p.ws.remoteStatus()["ready"]);};
    p.wait(ready,"Zero-track snapshots cross authenticated host wire",15000);
    check(p.ms.remoteProject()->tracks.empty() && p.ws.remoteProject()->tracks.empty(),"Empty arranger is a valid snapshot");
    check(int(p.ms.remoteStatus()["ownerContext"]["worker_groups"])==0 && int(p.ms.remoteStatus()["ownerContext"]["ui_groups"])==191,"GUI grant does not grant MCP command groups");
    const auto send=[&](MasterSync& sync,const Command& command)
    {
        p.wait([&]{return bool(sync.remoteStatus()["ready"]);},"Fresh owner snapshot before command",15000);
        const auto request=sync.submitRemoteUiCommand(command,value(sync.remoteStatus()["revision"]));check(request.isNotEmpty(),"Typed GUI mutation queued without bus");
        p.wait([&]{return bool(sync.remoteStatus()["ready"]) && sync.remoteStatus()["commandResult"]["request"].toString()==request;},"Owner ACK without bus",15000);
        const auto reply=sync.remoteStatus()["commandResult"]["reply"];check(bool(reply["ok"]),encode(reply).toStdString().c_str());return value(reply["data"]["id"]);
    };
    if(mode=="h6_rights")
    {
        rights=0;p.wait([&]{return ready() && int(p.ms.remoteStatus()["ownerContext"]["ui_groups"])==0;},"Read-only rights advertised without revision change");
        check(p.ms.submitRemoteUiCommand(AddTrack{TrackKind::midi,"denied"},value(p.ms.remoteStatus()["revision"])).isEmpty(),"GUI read-only prevents writes");
        rights=255;p.wait([&]{return ready() && int(p.ms.remoteStatus()["ownerContext"]["ui_groups"])==191;},"Explicit edit grant");
        const auto request=p.ms.submitRemoteUiCommand(AddTrack{TrackKind::midi,"revoked"},value(p.ms.remoteStatus()["revision"]));check(request.isNotEmpty(),"Queue allowed write");rights=0;
        p.wait([&]{return ready() && p.ms.remoteStatus()["commandResult"]["request"].toString()==request;},"Owner rechecks current GUI grant");
        check(!bool(p.ms.remoteStatus()["commandResult"]["reply"]["ok"]) && p.worker.snapshot().trackCount==0,"Revoked queued mutation never executes");
        view=false;p.wait([&]{return !bool(p.ms.remoteStatus()["ready"]);},"View revocation blocks existing session");return;
    }
    if(mode=="h6_file")
    {
        const auto path=p.root/"owner-only.opendaw";unsigned saves{};
        p.ws.setRemoteFileHandler([&](bool open,auto guard,auto done)
        {
            check(guard(),"File operation rechecks actual host rights and revision");check(!open,"Save test action");ProjectSaveSnapshot save;auto result=p.worker.prepareProjectSave(save);
            if(result.ok())result=writeProjectFile(path,*save.project,save.nextId);if(result.ok())result=p.worker.finishProjectSave(path,save);++saves;done(result);
        });
        auto oversized=object({{"kind","remote-file-command"},{"view",p.ms.remoteStatus()["view"]},{"request",juce::Uuid().toString()},{"revision",p.ms.remoteStatus()["revision"]},{"projectGeneration",p.ms.remoteStatus()["ownerContext"]["project_generation"]},{"song",juce::String(p.worker.clusterProject()->identity.songId)},{"songGeneration",juce::String(p.worker.clusterProject()->identity.songGeneration)},{"open",false},{"extra",juce::String(std::string(4097,'x'))}});
        check(p.mw->send(p.workerId,oversized),"Authenticated wire admits bounded negative test");p.cycle(20);check(saves==0,"Noncanonical oversized file action cannot invoke owner handler");
        const auto request=p.ms.submitRemoteFile(false);check(request.isNotEmpty(),"Owner save allowed independently of audio routing");
        p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && p.ms.remoteStatus()["commandResult"]["request"].toString()==request;},"Actual owner file completion");
        check(bool(p.ms.remoteStatus()["commandResult"]["reply"]["ok"]) && std::filesystem::is_regular_file(path) && saves==1,"Exactly one real owner save");
        check(p.master.snapshot().filePath.empty() && p.worker.snapshot().filePath==path,"Controller never saves its own project instead");return;
    }
    const auto local=p.master.clusterProject();const auto track=send(p.ms,AddTrack{TrackKind::midi,"Unbound owner track"});
    const auto clip=send(p.ms,AddMidiClip{track,{},3840,"Unbound clip"});send(p.ms,CreateNotes{clip,{{62,120,480,100,1}}});
    send(p.ms,SetTrackMixerParameter{track,MixerParameter::volume,.5});send(p.ms,MixerTransaction{{AddAutomationPoint{track,AutomationTarget::pan,960,.25}}});
    send(p.ms,SetMasterParameter{MasterParameter::volume,.75});send(p.ms,Undo{});send(p.ms,Redo{});
    check(p.master.clusterProject()==local && p.worker.clusterProject()->tracks.size()==1,"Only selected owner mutates; no local substitute tracks");
    p.wait(ready,"Bidirectional views converge");
    const auto other=send(p.ws,AddTrack{TrackKind::audio,"Created on master"});check(other && p.master.snapshot().trackCount==1,"Reverse direction edits true master");
    if(mode=="h6_reconnect")
    {
        const auto previous=p.ms.remoteStatus()["view"].toString();p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
        check(!bool(p.ms.remoteStatus()["ready"]),"Disconnected view cannot edit");
        p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());p.wait(ready,"Fresh snapshots restored automatically after reconnect",15000);
        check(previous!=p.ms.remoteStatus()["view"].toString(),"Reconnect uses new authenticated view");
        check(p.worker.snapshot().trackCount==1 && p.master.snapshot().trackCount==1,"Reconnect never replays mutations");
    }
    check(p.ms.status()["channels"].size()==0 && p.ws.status()["channels"].size()==0,"No routing bindings created by remote control");
    for(const auto* owner:{&p.master,&p.worker})for(const auto& t:owner->clusterProject()->tracks)check(t.kind!=TrackKind::clusterHost && t.clusterMaster.id.empty(),"No implicit cluster or master track");
}
