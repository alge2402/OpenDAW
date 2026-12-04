#pragma once
#include "../src/bridge/RemoteHostControl.h"
#include "../src/bridge/RemoteUiCommands.h"

inline void c310Hotfix5Case(Pair& p,const std::string& mode)
{
    if(mode=="h5_long_profile_path")
    {
        const auto length=p.root.string().size();check(length<182,"Bounded isolated long-path regression root");
        const auto folder=p.root/std::string(183-length,'x');std::filesystem::create_directory(folder);
        const auto target=folder/(std::string(32,'a')+".opendaw");
        check(target.string().size()==225,"Exact reported Windows snapshot path length");
        const auto legacy=target.string()+".tmp-"+std::string(32,'b');check(legacy.size()==262,"Legacy staging exceeded MAX_PATH");
        detail::writePrivate(target,"OPENDAW_PROJECT 9\n");
        check(detail::readPrivate(target,false,4096)=="OPENDAW_PROJECT 9\n","Private, exclusive snapshot staging works in the portable profile");return;
    }
    SharedAssets masterAssets(p.root/"h5-master-assets"),workerAssets(p.root/"h5-worker-assets");
    std::uint64_t connection=1;
    struct Packet{bool toWorker;std::uint64_t connection;Json value;};std::deque<Packet> packets;
    RemoteHostControl master(p.master,masterAssets,p.root/"h5-master-codec",[&](const auto&,const auto& v){packets.push_back({true,connection,v.clone()});return true;},[&](const auto&){return connection;},p.masterId);
    RemoteHostControl worker(p.worker,workerAssets,p.root/"h5-worker-codec",[&](const auto&,const auto& v){packets.push_back({false,connection,v.clone()});return true;},[&](const auto&){return connection;},p.workerId);
    Json lastSnapshot,lastCommand;bool duplicate{},mutateFirst=mode=="h5_snapshot_recovery";unsigned rights=255;
    worker.setCommandAuthorization([&](const auto&,unsigned groups){return (rights&groups)==groups;});
    const auto cycle=[&]
    {
        master.pump();worker.pump();
        for(unsigned count=0;!packets.empty() && count<256;++count)
        {
            const auto packet=packets.front();packets.pop_front();auto value=packet.value;
            if(value["kind"].toString()=="remote-snapshot")
            {
                lastSnapshot=value.clone();
                if(mutateFirst && !packet.toWorker){value.getDynamicObject()->removeProperty("snapshotMeta");value.getDynamicObject()->setProperty("data","OPENDAW_PROJECT 999\n");mutateFirst=false;}
            }
            if(value["kind"].toString()=="remote-ui-command")lastCommand=value.clone();
            auto& receiver=packet.toWorker?worker:master;const auto sender=packet.toWorker?p.masterId:p.workerId;
            receiver.receive(sender,packet.connection,value);
            if(duplicate && value["kind"].toString()=="remote-ui-command")receiver.receive(sender,packet.connection,value);
        }
    };
    const auto wait=[&](auto condition,const char* label){c32test::wait([&]{cycle();return condition();},label,20000);};
    const auto target=run(p.worker,AddTrack{TrackKind::midi,"Frühling – macOS owner"});
    const auto clip=run(p.worker,AddMidiClip{target,{},3840,"MIDI remains intact"});
    run(p.worker,CreateNotes{clip,{{60,0,960,96,1},{67,960,480,91,1}}});
    const auto localBefore=p.master.clusterProject();
    check(master.select(p.workerId).isEmpty(),"Select authenticated owner");
    wait([&]{return bool(master.status()["ready"]);},"Validated first snapshot or automatic recovery");
    check(master.project()->tracks==p.worker.clusterProject()->tracks,"View contains the actual owner's notes and tracks");
    const auto ownerRevision=p.worker.snapshot().revision;
    if(mode=="h5_ui_disconnect")
    {
        const auto serial=value(master.status()["ownSerial"]);
        const auto request=master.submitUiCommand(AddTrack{TrackKind::midi,"Never replay an interrupted GUI mutation"},ownerRevision);check(request.isNotEmpty(),"Pending exact-owner GUI operation");
        master.pump();connection=0;master.pump();check(master.status()["state"].toString()=="offline","Authenticated connection lost");
        connection=2;master.pump();worker.pump();wait([&]{return bool(master.status()["ready"]);},"Fresh validated read resumes on the new authenticated connection");
        check(master.status()["interrupted_request"].toString()==request && value(master.status()["ownSerial"])>serial,"GUI can leave its pending state while retaining the unknown request identity");
        check(p.worker.snapshot().revision==ownerRevision && p.worker.snapshot().trackCount==1,"Neither queued old-TLS packets nor reconnect replay the mutation");return;
    }
    if(mode=="h5_snapshot_recovery" || mode=="h5_snapshot_stale" || mode=="h5_snapshot_identity")
    {
        if(mode=="h5_snapshot_recovery")check(value(master.status()["snapshots_recovered"])>=1,"Initial parser failure automatically recovers");
        const auto before=master.project();auto invalid=lastSnapshot.clone();
        if(mode=="h5_snapshot_recovery")invalid.getDynamicObject()->setProperty("data","corrupted in transit");
        if(mode=="h5_snapshot_stale")invalid.getDynamicObject()->setProperty("revision",id(ownerRevision-1));
        if(mode=="h5_snapshot_identity")invalid["snapshotMeta"].getDynamicObject()->setProperty("song",juce::Uuid().toString());
        master.receive(p.workerId,1,invalid);
        wait([&]{return master.status()["error"].toString().isNotEmpty();},"Precise validation error");
        check(master.project()==before && !bool(master.status()["ready"]),"Invalid snapshot never replaces the last validated model");
        const auto reason=master.status()["error"].toString();check(reason==(mode=="h5_snapshot_recovery"?"snapshotIntegrityMismatch":mode=="h5_snapshot_stale"?"staleSnapshot":"snapshotIdentityMismatch"),"Schema, identity and revision errors are distinct");
        wait([&]{return bool(master.status()["ready"]);},"Same-revision owner snapshot re-encoded and recovered");
        check(master.status()["error"].toString().isEmpty() && master.project()->tracks==before->tracks,"A successful validated recovery clears the error");
        check(p.worker.snapshot().revision==ownerRevision && p.master.clusterProject()==localBefore,"Recovery never edits either owner");return;
    }
    if(mode=="h5_ui_permissions")
    {
        rights=0;wait([&]{return int(master.status()["ownerContext"]["worker_groups"])==0 && bool(master.status()["ready"]);},"Read-only rights published separately from snapshots");
        check(master.submitUiCommand(AddTrack{TrackKind::midi,"denied"},ownerRevision).isEmpty(),"Read-only client cannot enqueue mutation");
        rights=31;wait([&]{return int(master.status()["ownerContext"]["worker_groups"])==31 && bool(master.status()["ready"]);},"Musical rights restored");
        check(master.submitUiCommand(DeleteTrack{target},ownerRevision).isEmpty(),"Critical action requires a separate owner grant");
        const auto request=master.submitUiCommand(AddTrack{TrackKind::midi,"revoked before delivery"},ownerRevision);check(request.isNotEmpty(),"Queue while allowed");rights=0;
        wait([&]{return bool(master.status()["ready"]) && master.status()["commandResult"]["request"].toString()==request;},"Owner confirms rejection after rights revoked");
        check(master.status()["commandResult"]["reply"]["code"].toString()=="worker_permission_denied" && p.worker.snapshot().revision==ownerRevision,"Owner rechecks rights and reports a permission error");return;
    }
    const auto send=[&](const Command& c)
    {
        wait([&]{return bool(master.status()["ready"]);},"Owner ready before GUI dispatch");
        const auto request=master.submitUiCommand(c,value(master.status()["revision"]));check(request.isNotEmpty(),"Typed GUI command enqueued");
        wait([&]{return bool(master.status()["ready"]) && master.status()["commandResult"]["request"].toString()==request;},"Actual owner command result and snapshot");
        const auto result=master.status()["commandResult"]["reply"];check(bool(result["ok"]),encode(result).toStdString().c_str());return value(result["data"]["id"]);
    };
    duplicate=true;const auto created=send(AddTrack{TrackKind::midi,"GUI created on owner"});
    check(p.worker.snapshot().revision==ownerRevision+1 && p.worker.snapshot().trackCount==2,"Duplicate request executes exactly once on owner");
    const auto madeClip=send(AddMidiClip{created,{},3840,"Remote GUI clip"});
    send(CreateNotes{madeClip,{{64,120,480,103,1}}});send(MixerTransaction{{AddAutomationPoint{created,AutomationTarget::pan,960,.4}}});
    send(SetMasterParameter{MasterParameter::volume,.625});send(Undo{});
    check(p.worker.clusterProject()->master.volume==1,"Undo runs in real owner history");send(Redo{});
    check(p.worker.clusterProject()->master.volume==.625,"Redo runs in real owner history");
    send(SetRecordArm{created,0});check(p.worker.midiRecordingStatus().armedTrack==created,"Runtime record arm executes on owner");
    send(SetRecordArm{0,0});
    check(p.master.clusterProject()==localBefore,"Remote UI never creates local fallback tracks");
    if(mode=="h5_ui_stale")
    {
        auto stale=lastCommand.clone();stale.getDynamicObject()->setProperty("request",juce::Uuid().toString());
        stale.getDynamicObject()->setProperty("revision",id(ownerRevision));const auto revision=p.worker.snapshot().revision;
        worker.receive(p.masterId,1,stale);cycle();check(p.worker.snapshot().revision==revision,"Stale GUI revision never mutates the owner");return;
    }
    check(worker.select(p.masterId).isEmpty(),"Worker selects actual Windows owner");wait([&]{return bool(worker.status()["ready"]);},"Reverse direction snapshot");
    const auto request=worker.submitUiCommand(AddTrack{TrackKind::audio,"Worker creates Windows audio"},value(worker.status()["revision"]));check(request.isNotEmpty(),"Reverse GUI command queued");
    wait([&]{return bool(worker.status()["ready"]) && worker.status()["commandResult"]["request"].toString()==request;},"Reverse owner ACK");
    check(p.master.snapshot().trackCount==1 && p.master.clusterProject()->tracks.front().kind==TrackKind::audio,"Worker command mutates only Windows owner");
    const auto packet=encodeRemoteUiCommand(MixerTransaction{{SetClusterMasterLink{target,{}}}});
    check(!packet.isObject(),"Internal cluster authority edits have no UI wire encoder");
    auto forged=encodeRemoteUiCommand(AddTrack{TrackKind::midi,"forged"});forged.getDynamicObject()->setProperty("version",2);
    check(!decodeRemoteUiCommand(forged),"Unknown UI schema rejected");
}
