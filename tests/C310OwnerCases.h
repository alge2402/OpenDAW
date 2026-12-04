#pragma once
#include "../src/bridge/C310OwnerEdits.h"
inline void c310OwnerCase(Pair& p,const std::string& mode)
{
    check(p.ms.selectRemoteHost(p.workerId).isEmpty(),"Select the authenticated actual owner");
    p.wait([&]{return bool(p.ms.remoteStatus()["ready"]);},"C310 actual owner view ready");
    check(int(p.ms.remoteStatus()["ownerContext"]["owner_commands"])==1,"C310 capability comes from owner snapshot");
    if(mode=="c310_owner_binding_revoke")
    {
        auto allowed=std::make_shared<bool>(true);const auto link=p.wt().clusterMaster.id;
        p.ws.setBindingAuthorization([allowed,master=p.masterId,link](const auto& peer,const auto& binding,bool fresh){return *allowed && !fresh && peer==master && binding.id==link;},{});
        const auto before=p.wt().mixer.volume;*allowed=false;p.volume(p.master,p.host,.25);
        p.cycle(200);check(p.wt().mixer.volume==before,"Revoked exact binding blocks the older parallel controller state path");
        *allowed=true;p.wait([&]{return p.wt().mixer.volume==.25 && p.ws.channelState(p.bus)=="synchronized";},"Independent local reauthorization resumes the same binding",10000);
        p.wait([&]{const auto view=p.ms.remoteProject();return bool(p.ms.remoteStatus()["ready"]) && view && value(p.ms.remoteStatus()["revision"])==p.worker.snapshot().revision && std::any_of(view->tracks.begin(),view->tracks.end(),[&](const auto& track){return track.id==p.bus && track.mixer.volume==.25;});},"A temporary authorization loss restores a fresh owner view even on the same TLS connection",10000);
        check(p.worker.snapshot().trackCount==1 && p.wt().clusterMaster.id==link,"Revocation and regrant never create a duplicate bus");return;
    }
    if(mode=="c310_owner_gateway")
    {
        auto calls=std::make_shared<unsigned>(0);
        p.ws.setGatewayHandler([&p,calls](const juce::String& peer,const Json& packet)
        {
            check(peer==p.masterId && packet["gatewayClient"].toString()=="verified-fixture","Delegation uses actual authenticated master scope");++*calls;
            if(packet["operations"][0]["tool"].toString()=="get_project_info")return object({{"ok",true},{"data",object({{"actual_owner",p.workerId},{"revision",id(p.worker.snapshot().revision)}})}});
            return executeOwnerBatch(p.worker,p.workerId,packet["operations"],value(packet["revision"]),false);
        });
        p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && int(p.ms.remoteStatus()["ownerContext"]["gateway_version"])==2;},"Actual owner advertises gateway only after handler installation");
        auto context=p.ms.remoteStatus();const auto song=juce::String(p.worker.clusterProject()->identity.songId);
        const auto request=p.ms.submitRemoteGateway("get_project_info",object({}),"verified-fixture",value(context["revision"]),value(context["ownerContext"]["project_generation"]),song,false);
        check(request.isNotEmpty() && *calls==0,"Forwarded read is pending before owner execution");
        p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && p.ms.remoteStatus()["commandResult"]["request"].toString()==request;},"Actual delegated read reply");
        check(p.ms.remoteStatus()["commandResult"]["reply"]["data"]["actual_owner"].toString()==p.workerId && *calls==1,"Read result came from exact owner");
        context=p.ms.remoteStatus();const auto changed=p.ms.submitRemoteGateway("set_time_signature",object({{"numerator",3},{"denominator",4}}),"verified-fixture",value(context["revision"]),value(context["ownerContext"]["project_generation"]),song,false);
        p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && p.ms.remoteStatus()["commandResult"]["request"].toString()==changed;},"Actual delegated mutation ACK");
        check(bool(p.ms.remoteStatus()["commandResult"]["reply"]["ok"]) && p.worker.clusterProject()->timeSignature.numerator==3 && *calls==2,"Gateway uses existing owner CommandService");return;
    }
    auto operations=array();operations.append(object({{"tool","track_create"},{"arguments",object({{"kind","midi"},{"name",juce::String::fromUTF8("Flöte – Frühling ÄÖÜ äöü ß")},{"parent_id",id(p.bus)},{"binding_id",juce::String(p.wt().clusterMaster.id)}})}}));
    operations.append(object({{"tool","create_midi_clip"},{"arguments",object({{"track_id","$0"},{"name",juce::String::fromUTF8("Klaviergröße")},{"bar",1},{"length_ticks",3840}})}}));
    auto notes=array();for(int pitch:{60,64,67})notes.append(object({{"pitch",pitch},{"start_tick",0},{"length_ticks",960},{"velocity",100},{"channel",1}}));
    operations.append(object({{"tool","midi_create_notes"},{"arguments",object({{"clip_id","$1"},{"notes",notes}})}}));
    const auto original=p.worker.clusterProject();const auto revision=p.worker.snapshot().revision;const auto status=p.ms.remoteStatus();
    if(mode=="c310_owner_worker_rights")
    {
        auto rights=std::make_shared<unsigned>(0);p.ws.setCommandAuthorization([rights,peer=p.masterId](const juce::String& actual,unsigned required){return actual==peer && (*rights&required)==required;});
        const auto send=[&](const Json& ops)
        {
            const auto context=p.ms.remoteStatus();const auto request=p.ms.submitRemoteCommands(ops,value(context["revision"]),value(context["ownerContext"]["project_generation"]),juce::String(original->identity.songId),false);check(request.isNotEmpty(),"Permission test dispatches only actual owner");
            p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && p.ms.remoteStatus()["commandResult"]["request"].toString()==request;},"Actual owner permission response");return p.ms.remoteStatus()["commandResult"]["reply"];
        };
        check(send(operations)["code"]==Json("worker_permission_denied") && p.worker.snapshot().trackCount==1,"TLS pairing alone grants no worker write authority");
        *rights=2;check(send(operations)["code"]==Json("worker_permission_denied") && p.worker.snapshot().noteCount==0,"Every group in a bound track/MIDI batch is required");
        *rights=31;check(bool(send(operations)["ok"]) && p.worker.snapshot().noteCount==3,"Independently authorized master can execute musical operations");
        *rights=0;auto undo=array();undo.append(object({{"tool","undo"},{"arguments",object({})}}));check(send(undo)["code"]==Json("worker_permission_denied") && p.worker.snapshot().noteCount==3,"Revocation prevents subsequent owner history mutation");return;
    }
    const auto request=p.ms.submitRemoteCommands(operations,value(status["revision"]),value(status["ownerContext"]["project_generation"]),juce::String(original->identity.songId),false);check(request.isNotEmpty(),"Owner batch is queued only for exact scope");
    check(p.worker.snapshot().trackCount==1,"Enqueue is not an owner completion");
    p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && p.ms.remoteStatus()["commandResult"]["request"].toString()==request;},"Owner ACK and actual revised view",10000);
    const auto reply=p.ms.remoteStatus()["commandResult"]["reply"];check(bool(reply["ok"]),encode(reply).toStdString().c_str());
    const auto key=value(reply["data"]["results"][0]["id"]);check(p.track(p.worker,key).submixId==p.bus,"Worker MIDI is inside the selected worker bus, not root");
    check(p.worker.snapshot().noteCount==3 && p.worker.snapshot().revision==revision+1,"One owner transaction creates track, clip and chord");
    p.wait([&]{return p.master.snapshot().noteCount==3 && p.master.snapshot().trackCount==2;},"Windows cluster projection includes the bus-owned MIDI");
    if(mode=="c310_owner_stale")
    {
        const auto scope=p.ms.remoteStatus();run(p.worker,RenameTrack{key,"Owner changed"});
        const auto bad=p.ms.submitRemoteCommands(operations,value(scope["revision"]),value(scope["ownerContext"]["project_generation"]),juce::String(original->identity.songId),false);check(bad.isNotEmpty(),"Stale network operation accepted only as pending");
        p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && p.ms.remoteStatus()["commandResult"]["request"].toString()==bad;},"Stale owner revision is acknowledged as failure");check(!bool(p.ms.remoteStatus()["commandResult"]["reply"]["ok"]) && p.worker.snapshot().trackCount==2,"Stale batch creates no replacement/local tracks");return;
    }
    const auto undo=[&](const char* tool){auto ops=array();ops.append(object({{"tool",tool},{"arguments",object({})}}));const auto context=p.ms.remoteStatus();const auto queued=p.ms.submitRemoteCommands(ops,value(context["revision"]),value(context["ownerContext"]["project_generation"]),juce::String(original->identity.songId),false);check(queued.isNotEmpty(),"Owner history operation queued");p.wait([&]{return bool(p.ms.remoteStatus()["ready"]) && p.ms.remoteStatus()["commandResult"]["request"].toString()==queued;},"Owner history ACK");check(bool(p.ms.remoteStatus()["commandResult"]["reply"]["ok"]),"Actual owner Undo/Redo succeeds");};
    undo("undo");check(p.worker.snapshot().trackCount==1 && p.worker.snapshot().noteCount==0,"Undo affects entire owner batch only");
    p.wait([&]{return p.master.snapshot().trackCount==1;},"Projection removes undone MIDI");
    p.wait([&]{return bool(p.ms.remoteStatus()["ready"]);},"Undo replica stable");undo("redo");check(p.worker.snapshot().noteCount==3 && p.track(p.worker,key).submixId==p.bus,"Redo restores original IDs and hierarchy");
    p.wait([&]{return p.master.snapshot().noteCount==3;},"Redo synchronizes back to Windows");
    p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();check(p.ms.submitRemoteCommands(operations,p.worker.snapshot().revision,p.worker.projectGeneration(),juce::String(original->identity.songId),false).isEmpty(),"Offline owner never redirects to local host");
}
