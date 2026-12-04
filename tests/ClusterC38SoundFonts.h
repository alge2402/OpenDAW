#pragma once
#include "SoundFontFixtures.h"
#include "../src/bridge/ClusterProjectStore.h"
inline std::filesystem::path c38FontSource(Pair& p)
{
    const auto directory=p.root/"fonts"/"Unrelated filename category";std::filesystem::create_directories(directory);
    sfFixtures::write(directory/"Arbitrary.sf2",sfFixtures::font(false,{},37));return directory;
}
inline void c38Scan(HostResources& resources,Pair& p,const std::filesystem::path& directory)
{
    check(resources.addSoundFontDirectory(directory).isEmpty(),"Register a local source without modifying its files");
    check(resources.scanSoundFonts().isEmpty(),"Start local background metadata/hash scan");
    p.wait([&]{return !bool(resources.localSoundFontSources()["scanning"]);},"Finish bounded local scan",15000);
}
inline void c38CatalogCase(Pair& p)
{
    const auto directory=c38FontSource(p);std::ofstream(directory/"Broken.sf2")<<"not a soundfont";
    auto& resources=p.ws.hostResources();const auto before=instruments::fontUsage().ram;
    c38Scan(resources,p,directory);const auto local=resources.catalog(p.workerId,"soundfonts");
    check(local["rows"].size()==131,"Every true preset and every corrupt file has its own catalogue evidence");
    bool exact{},broken{};for(const auto& row:*local["rows"].getArray())
    {
        exact|=int(row["bank"])==37 && int(row["program"])==5 && row["preset"].toString()=="Bright test";
        broken|=!bool(row["available"]) && row["file"].toString()=="Broken.sf2";
        check(!row.hasProperty("path"),"Published rows never carry authority to choose a filesystem path");
    }
    check(exact && broken && instruments::fontUsage().ram==before,"Read real HYDRA numbers without decoding sample banks");
    auto& controller=p.ms.hostResources();check(controller.refresh(p.workerId,"soundfonts").isEmpty(),"Request authenticated worker catalogue");
    p.wait([&]{return !bool(controller.catalog(p.workerId,"soundfonts")["busy"]);},"Paged remote catalogue",10000);
    check(controller.catalog(p.workerId,"soundfonts")["rows"].size()==131,"TLS catalogue transfers metadata for all presets");
    p.mw->disconnected(p.workerId);check(!bool(controller.catalog(p.workerId,"soundfonts")["online"]) && controller.catalog(p.workerId,"soundfonts")["rows"].size()==131,"Offline catalogue survives, availability is explicit");
}
inline void c38FontAssignCase(Pair& p,bool restore)
{
    const auto directory=c38FontSource(p);const auto track=run(p.worker,AddTrack{TrackKind::midi,"Worker owns its SoundFont"});
    auto& owner=p.ws.hostResources();auto& controller=p.ms.hostResources();c38Scan(owner,p,directory);
    for(const auto* type:{"soundfonts","tracks"})check(controller.refresh(p.workerId,type).isEmpty(),"Query exact target host");
    p.wait([&]{return !bool(controller.catalog(p.workerId,"tracks")["busy"]) && !bool(controller.catalog(p.workerId,"soundfonts")["busy"]);},"Receive command scope and catalogue",10000);
    juce::String hash;for(const auto& row:*controller.catalog(p.workerId,"soundfonts")["rows"].getArray())if(int(row["bank"])==37)hash=row["sha256"].toString();
    check(!hash.isEmpty(),"Resolve selected catalogue identity");
    const auto request=controller.command(p.workerId,object({{"op","assignSoundFont"},{"track",id(track)},{"sha256",hash},{"bank",37},{"program",5}}));
    check(!request.isEmpty(),"Queue exact host/track/hash/preset command");
    p.wait([&]{return controller.operation(request)["state"].toString()!="pending";},"Owner validates and loads its local bank",15000);
    check(controller.operation(request)["state"].toString()=="assigned","Remote assignment acknowledged by actual owner");
    const auto assignment=p.track(p.worker,track).instrument;check(assignment.kind==InstrumentKind::soundFont && assignment.bank==37 && assignment.program==5,"Owner commits actual MIDI assignment");
    const auto reference=p.worker.clusterProject()->soundFonts.front();check(reference.hostId==p.workerId.toStdString() && reference.contentHash==hash.toStdString() && p.master.clusterProject()->soundFonts.empty(),"Libraries remain physically and logically owned by the target");
    if(restore)
    {
        const ProjectIdentity identity{ProjectType::singleHost,juce::Uuid().toString().toStdString(),juce::Uuid().toString().toStdString()};
        auto checkpoint=captureCheckpoint(p.worker.clusterProject(),p.workerId,identity,p.worker.snapshot().revision,p.root/"checkpoint");
        p.wait([&]{return checkpoint->done.load();},"Capture centrally stored identity without font bytes",15000);check(checkpoint->error.isEmpty(),"Capture verified SoundFont checkpoint");
        const auto moved=directory/"Relocated.sf2";std::filesystem::rename(directory/"Arbitrary.sf2",moved);check(owner.scanSoundFonts().isEmpty(),"Rescan moved QA font");
        p.wait([&]{return !bool(owner.localSoundFontSources()["scanning"]);},"Reindex stable content identity",15000);
        auto verified=verifyCheckpoint(checkpoint->checkpoint,identity,p.root/"verify",true);
        p.wait([&]{return verified->done.load();},"Restore checkpoint using local hash catalogue",15000);
        if(verified->error.isNotEmpty())std::cerr<<"Restore error: "<<verified->error<<'\n';
        check(verified->error.isEmpty(),"Project restore validates the exact moved SoundFont identity");
        check(verified->project && std::filesystem::equivalent(std::filesystem::u8path(verified->project->soundFonts.front().path),moved),"Project restore finds the exact moved local file, independently of slash spelling");
        const auto song=p.root/"identity.opendaw";check(writeProjectFile(song,*verified->project,verified->project->nextId).ok(),"Write C3.8 identity format");
        ProjectState decoded;check(readProjectFile(song,decoded).ok() && decoded.soundFonts==verified->project->soundFonts,"SoundFont host/hash/bank/program roundtrip");
        auto standalone=*verified->project;standalone.identity={};const auto standaloneFile=p.root/"standalone-identity.opendaw";
        check(writeProjectFile(standaloneFile,standalone,standalone.nextId).ok() && readProjectFile(standaloneFile,decoded).ok() && decoded.soundFonts==standalone.soundFonts,"Hash references also roundtrip without a cluster identity or embedded checkpoints");
        return;
    }
    const auto oldRevision=p.worker.snapshot().revision;
    // The old catalogue scope cannot overwrite an intervening owner edit.
    run(p.worker,SetMasterParameter{MasterParameter::pan,.25});
    const auto stale=controller.command(p.workerId,object({{"op","assignSoundFont"},{"track",id(track)},{"sha256",hash},{"bank",0},{"program",0}}));
    p.wait([&]{return controller.operation(stale)["state"].toString()=="failed";},"Reject old owner revision",10000);
    check(controller.operation(stale)["error"].toString()=="staleRevision" && p.worker.snapshot().revision==oldRevision+1 && p.track(p.worker,track).instrument==assignment,"Stale resource command has no musical effect");
    p.mw->disconnected(p.workerId);check(controller.command(p.workerId,object({{"op","assignSoundFont"}})).isEmpty(),"Disconnect locks commands instead of choosing local host");
}
inline void c38NoFallbackCase(Pair& p)
{
    const auto directory=c38FontSource(p);const auto track=run(p.worker,AddTrack{TrackKind::midi,"Missing means silent"});const auto font=run(p.worker,SessionTransaction{{LoadSoundFont{directory/"Arbitrary.sf2","QA"}}});
    run(p.worker,SessionTransaction{{AssignInstrument{track,{InstrumentKind::soundFont,font,37,5}}}});
    const auto clip=run(p.worker,AddMidiClip{track,{},1920,"No replacement"});run(p.worker,CreateNotes{clip,{{60,0,960,100,1}}});
    std::filesystem::rename(directory/"Arbitrary.sf2",directory/"unavailable.sf2");
    auto audio=std::make_unique<engine::AudioEngine>();check(audio->prepare(48000),"Prepare missing font proof");check(audio->submitProject(p.worker.clusterProject(),42),"Submit selected missing backend");
    check(audio->waitForGraph(42),"Build graph with explicit asset error");audio->setPlaying(true);std::array<float,512> l{},r{};audio->render(l.data(),r.data(),512);
    check(std::all_of(l.begin(),l.end(),[](float v){return v==0;}) && audio->telemetry().fontFallbackStarts==0,"A missing SoundFont produces no sine replacement");
    check(!audio->buildStatus()->readiness.failure.empty(),"Missing backend is visible in graph readiness");
}
inline void c38ResourceReplayCase(Pair& p)
{
    const auto directory=c38FontSource(p);const auto track=run(p.worker,AddTrack{TrackKind::midi,"Replay must stay silent"});
    auto& owner=p.ws.hostResources();auto& controller=p.ms.hostResources();c38Scan(owner,p,directory);
    check(controller.refresh(p.workerId,"tracks").isEmpty(),"Get current command grant without a mixer coupling");
    p.wait([&]{return !bool(controller.catalog(p.workerId,"tracks")["busy"]);},"Receive server-minted connection grant",10000);
    juce::String hash;for(const auto& row:*owner.catalog(p.workerId,"soundfonts")["rows"].getArray())if(int(row["bank"])==37)hash=row["sha256"].toString();
    p.direct=false;const auto request=controller.command(p.workerId,object({{"op","assignSoundFont"},{"track",id(track)},{"sha256",hash},{"bank",37},{"program",5}}));
    Json captured;while(auto frame=p.mw->outgoing(p.workerId))
        if(frame->operator[]("type").toString()=="c34" && int(frame->operator[]("count"))==1){auto body=juce::JSON::parse(frame->operator[]("data").toString());if(body["kind"].toString()=="resource-command")captured=body;}
    check(captured.isObject() && captured["grant"].toString().isNotEmpty(),"Capture the actual old granted request before execution");
    p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.ms.pump();p.ws.pump();
    p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
    const auto connection=p.ww->connection(p.masterId),revision=p.worker.snapshot().revision;
    owner.receive(p.masterId,connection,object({{"kind","resource-query"},{"origin",p.masterId},{"session",captured["session"]},{"request",juce::Uuid().toString()},{"type","tracks"},{"offset",0},{"generation","0"}}));
    owner.receive(p.masterId,connection,captured);owner.pump();
    check(p.worker.snapshot().revision==revision && p.track(p.worker,track).instrument.kind==InstrumentKind::sine,"Replaying both query and command after reconnect cannot reuse the old server grant");
    check(controller.operation(request)["state"].toString()=="failed","Disconnected in-flight operation is explicitly failed");
}
