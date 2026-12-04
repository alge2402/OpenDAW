#pragma once
inline void c37DuplicateStagingCase(Pair& p)
{
    const auto seed=p.shared(p.worker,TrackKind::audio,"Existing rendered audio");
    const auto seedFile=p.root/"seed.wav";fixtures::wave(seedFile,48000,1,std::vector<float>(4800,.12f));AudioClip first;first.name="Seed";first.sourcePath=fixtures::utf8(seedFile);first.sourceFrames=4800;first.sourceSampleRate=48000;first.sourceChannels=1;first.lengthTicks=192;run(p.worker,AttachAudioClip{seed,first});
    p.wait([&]{const auto remote=p.named(p.master,"Existing rendered audio");return remote && p.track(p.master,remote).audioClips.size()==1;},"Seed shared audio");
    check(p.ms.setPlayback(p.host,ClusterPlaybackMode::render).isEmpty(),"Prepare cached render before import");p.wait([&]{return p.wt().clusterPlayback.mode==ClusterPlaybackMode::render;},"Render mode synchronized");check(p.ms.render(p.host).isEmpty(),"Render existing source");p.wait([&]{return p.mt().clusterPlayback.rendered && !bool(p.ms.status()["channels"][0]["rendering"]);},"Validated cached render exists",30000);
    check(p.ms.setPlayback(p.host,ClusterPlaybackMode::disabled).isEmpty(),"Import while return is Off");p.wait([&]{return p.wt().clusterPlayback.mode==ClusterPlaybackMode::disabled;},"Off synchronized");
    p.cycle(8);p.direct=false;p.volume(p.master,p.host,.7);p.ms.pump();
    std::vector<Json> repeated;
    while(auto frame=p.mw->outgoing(p.workerId)){repeated.push_back(frame->clone());check(p.ww->receive(p.masterId,*frame),"Deliver actual master state");}
    check(!repeated.empty(),"Captured an actual canonical state envelope");p.ws.pump();check(p.wt().mixer.volume==.7,"Worker accepted the captured canonical revision");
    const auto file=p.root/"staging-duplicate.wav";fixtures::wave(file,48000,1,std::vector<float>(262144,.13f));
    const auto track=p.shared(p.worker,TrackKind::audio,"Unproposed local audio");AudioClip clip;clip.name="Preserve staging edit";clip.sourcePath=fixtures::utf8(file);clip.sourceFrames=262144;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=10486;
    run(p.worker,AttachAudioClip{track,clip});
    // A periodic retransmission arrives before observe() can prepare the local asset.
    for(const auto& frame:repeated)check(p.ww->receive(p.masterId,frame),"Repeat authenticated canonical frames during local staging");
    p.ws.pump();p.direct=true;
    p.wait([&]{for(const auto& frame:repeated)check(p.ww->receive(p.masterId,frame),"Repeat canonical state while staging/transfer proceeds");const auto remote=p.named(p.master,"Unproposed local audio");return remote && p.track(p.master,remote).audioClips.size()==1 && p.ws.channelState(p.bus)=="synchronized";},"Repeated acknowledged state cannot discard an unproposed local import",15000);
    check(int(p.ws.status()["conflicts"])==0 && p.ws.channelState(p.bus)=="synchronized","Duplicate state is idempotent while local media stages");
}
inline void c37ExternalOutputCase(Pair& p)
{
    const auto track=p.shared(p.worker,TrackKind::audio,"External mixer source");
    const auto file=p.root/"external.wav";fixtures::wave(file,48000,1,std::vector<float>(48000,.2f));
    AudioClip clip;clip.name="External";clip.lengthTicks=1920;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.sourceFrames=48000;clip.sourcePath=fixtures::utf8(file);
    run(p.worker,AttachAudioClip{track,clip});
    p.wait([&]{const auto t=p.named(p.master,"External mixer source");return t && p.track(p.master,t).audioClips.size()==1;},"Worker audio exists as a master projection");
    const auto midi=p.shared(p.master,TrackKind::midi,"Must never fall back locally");const auto notes=run(p.master,AddMidiClip{midi,{},1920,"No sine fallback"});
    run(p.master,CreateNotes{notes,{{60,0,1920,100,1}}});
    p.wait([&]{const auto t=p.named(p.worker,"Must never fall back locally");return t && p.track(p.worker,t).clips.size()==1;},"MIDI remains synchronized while Off");
    check(p.ma->prepare(48000) && p.wa->prepare(48000),"Prepare separate master and worker outputs");p.wa->setWorkerAudioOutput(0);
    const auto select=[&](ClusterPlaybackMode mode)
    {
        check(p.ms.setPlayback(p.host,mode).isEmpty(),"Mode changes through existing accepted link");
        p.wait([&]{p.ma->render(nullptr,nullptr,0);p.wa->render(nullptr,nullptr,0);return p.wt().clusterPlayback.mode==mode && p.ma->telemetry().activeRevision==p.master.snapshot().revision && p.wa->telemetry().activeRevision==p.worker.snapshot().revision;},"Mode and graph publication converge");
    };
    select(ClusterPlaybackMode::render);check(p.ms.render(p.host).isEmpty(),"Prepare actual render for Off gating");
    p.wait([&]{return p.mt().clusterPlayback.rendered && !bool(p.ms.status()["channels"][0]["rendering"]);},"Render has validated immutable bytes",30000);
    run(p.master,Play{});run(p.worker,Play{});std::array<float,512> ml{},mr{},wl{},wr{};
    const auto silence=[](const auto& a){return std::all_of(a.begin(),a.end(),[](float sample){return sample==0.f;});};
    for(auto mode:{ClusterPlaybackMode::disabled,ClusterPlaybackMode::live,ClusterPlaybackMode::disabled,ClusterPlaybackMode::render,ClusterPlaybackMode::disabled,ClusterPlaybackMode::render,ClusterPlaybackMode::live,ClusterPlaybackMode::render,ClusterPlaybackMode::live,ClusterPlaybackMode::disabled})
    {
        const auto old=p.ma->clusterStream().stats().epoch;select(mode);
        check(p.wa->warmOfflineBlock(512,{}),"Warm actual local worker source");check(p.ma->warmOfflineBlock(512,{}),"Warm master render if needed");
        p.ma->render(ml.data(),mr.data(),512);p.wa->render(wl.data(),wr.data(),512);
        if(mode==ClusterPlaybackMode::disabled)
        {
            check(silence(ml) && silence(mr),"Off has neither PCM, cached render, local copy nor sine fallback");
            check(!silence(wl),"Automatic Off keeps the real worker output audible");
            engine::ClusterAudioBlock stale{p.host,old,0};check(!p.ma->clusterStream().receive(stale),"Disabled return rejects old buffered epochs");
        }
        else check(silence(wl) && silence(wr),"Automatic Live/Render avoids duplicate hardware output");
    }
    select(ClusterPlaybackMode::live);p.wa->setWorkerAudioOutput(1);check(p.wa->warmOfflineBlock(512,{}),"Warm explicit local output");p.wa->render(wl.data(),wr.data(),512);check(!silence(wl),"Explicit local output is independent of network return mode");
    select(ClusterPlaybackMode::disabled);p.wa->setWorkerAudioOutput(2);p.wa->render(wl.data(),wr.data(),512);check(silence(wl),"Only explicit cluster-only choice suppresses local Off output");
    p.wa->setWorkerAudioOutput(0);run(p.worker,SetAudioClip{p.track(p.worker,track).audioClips.front().id,.4,true});
    p.wait([&]{return p.mt().clusterPlayback.rendered && p.mt().clusterPlayback.rendered->stale;},"Changing source marks retained render stale");
    select(ClusterPlaybackMode::render);p.ma->render(ml.data(),mr.data(),512);check(silence(ml) && silence(mr),"Stale render stays silent until explicitly refreshed");
}
inline void c37AssetProgressCase(Pair& p)
{
    const auto file=p.root/"progress.wav";fixtures::wave(file,48000,1,std::vector<float>(262144,.25f));
    SharedAssets sender(p.root/"progress-send"),receiver(p.root/"progress-receive");Json descriptor;
    c32test::wait([&]{descriptor=sender.prepare(fixtures::utf8(file),"scope");return descriptor.isObject();},"Prepare large progress source");
    const auto total=std::filesystem::file_size(file);bool measured{};
    const auto cycle=[&]
    {
        (void)receiver.resolve(descriptor,"scope");
        for(auto& packet:receiver.drain())sender.receive("scope",packet.body);
        for(auto& packet:sender.drain())receiver.receive("scope",packet.body);
    };
    c32test::wait([&]
    {
        cycle();const auto rows=receiver.progress();
        for(const auto& row:*rows.getArray())if(value(row["bytes"])>0 && value(row["bytes"])<total)
        {check(value(row["total"])==total && value(row["bytes"])%chunkBytes==0,"Progress uses actual bounded file writes");check(std::abs(double(row["fraction"])-double(value(row["bytes"]))/total)<1e-12,"Percentage is measured bytes / total");measured=true;return true;}
        return false;
    },"Observe measured partial progress",10000);
    receiver.pause("scope",true);std::this_thread::sleep_for(std::chrono::milliseconds(150));
    const auto paused=receiver.progress();check(paused.size()==1 && paused[0]["state"].toString()=="paused","Safe pause is observable");
    const auto bytes=value(paused[0]["bytes"]);std::this_thread::sleep_for(std::chrono::milliseconds(120));
    check(value(receiver.progress()[0]["bytes"])==bytes,"Paused transfer has no artificial progress");
    receiver.pause("scope",false);
    c32test::wait([&]{cycle();return !receiver.resolve(descriptor,"scope").empty();},"Resume at retained partial offset",15000);
    c32test::wait([&]{cycle();const auto rows=sender.progress();for(const auto& row:*rows.getArray())if(row["direction"].toString()=="send" && row["state"].toString()=="complete")return true;return false;},"Sender completes only after receiver verification",5000);
    check(measured && value(receiver.progress()[0]["bytes"])==total,"Completion equals exact file size");
}
inline void c37AssetRecoveryCase(Pair& p)
{
    const auto file=p.root/"recovery.wav";fixtures::wave(file,48000,1,std::vector<float>(4800,.2f));
    SharedAssets sender(p.root/"send"),receiver(p.root/"receive");Json descriptor;
    c32test::wait([&]{descriptor=sender.prepare(fixtures::utf8(file),"scope");return descriptor.isObject();},"Prepare recovery source");
    bool damaged{},failed{},completed{};
    c32test::wait([&]
    {
        const auto path=receiver.resolve(descriptor,"scope");completed=!path.empty();
        for(auto& packet:receiver.drain())sender.receive("scope",packet.body);
        for(auto& packet:sender.drain())
        {
            if(!damaged && packet.body["op"].toString()=="part")
            {
                auto text=packet.body["data"].toString();text=text.substring(0,text.length()-4)+"AAAA";
                packet.body.getDynamicObject()->setProperty("data",text);damaged=true;
            }
            receiver.receive("scope",packet.body);
        }
        // Observe the failed corrupt transfer once. A subsequent verified retry
        // may publish its correct file between error() and exists(); the sticky
        // previous error is not evidence that the newly published file is corrupt.
        if(!failed && receiver.error("scope").isNotEmpty())
        {failed=true;check(!std::filesystem::exists(p.root/"receive"/descriptor["sha256"].toString().toStdString()),"Corrupt media never activated");}
        return completed;
    },"Failed integrity check restarts safely with correct bytes",10000);
    check(damaged && failed && completed,"Recovery exercised an actual corrupt transfer");
    check(receiver.error("scope").isEmpty(),"Successful retry clears error");
    const auto recovered=receiver.resolve(descriptor,"scope");
    std::ifstream actual(recovered,std::ios::binary),expected(file,std::ios::binary);
    check(actual && expected && std::equal(std::istreambuf_iterator<char>(actual),std::istreambuf_iterator<char>{},std::istreambuf_iterator<char>(expected),std::istreambuf_iterator<char>{}),"Verified retry publishes exactly the original bytes");
}
// Uses the production MasterSync, ordinary commands and immutable media store.
inline void c37AudioCase(Pair& p, bool workerOrigin)
{
    auto& source=workerOrigin?p.worker:p.master;auto& target=workerOrigin?p.master:p.worker;
    const auto track=p.shared(source,TrackKind::audio,"C37 imported audio");
    p.wait([&]{return p.named(target,"C37 imported audio")!=0;},"Audio track crosses in either direction");
    const auto remote=p.named(target,"C37 imported audio");
    const auto file=p.root/"Worker-FluidDrums.wav";fixtures::wave(file,48000,2,std::vector<float>(96000,.2f));
    AudioClip clip;clip.name="C37 PCM";clip.sourcePath=fixtures::utf8(file);clip.sourceFrames=48000;clip.sourceSampleRate=48000;clip.sourceChannels=2;clip.lengthTicks=1920;
    const auto local=run(source,AttachAudioClip{track,clip});
    p.wait([&]{return p.track(target,remote).audioClips.size()==1;},"Import publishes only after verified bytes");
    const auto received=p.track(target,remote).audioClips.front();
    check(received.mediaHash==contentHash(file,512ull<<20).toStdString() && received.mediaBytes==std::filesystem::file_size(file),"Stable cryptographic asset identity in destination model");
    check(received.sourcePath!=clip.sourcePath,"Destination owns its immutable media");
    run(target,TrimAudioClip{received.id,fromTicks(960,{}),12000,24000});
    p.wait([&]{const auto c=p.track(source,track).audioClips.front();return c.id==local && c.sourceOffsetFrames==12000 && c.sourceLengthFrames==24000;},"Reverse trim preserves clip identity");
    run(target,SetAudioClip{received.id,.35,true});
    p.wait([&]{return p.track(source,track).audioClips.front().gain==.35;},"Reverse gain converges");
    run(target,Undo{});p.wait([&]{return p.track(source,track).audioClips.front().gain==1.;},"Audio Undo crosses foreign command barrier safely");
    run(target,Redo{});p.wait([&]{return p.track(source,track).audioClips.front().gain==.35;},"Audio Redo retains identity");
    run(source,CopyAudioClip{local,track,fromTicks(3840,{})});
    p.wait([&]{return p.track(target,remote).audioClips.size()==2;},"Copy has separate stable identity");
    const auto copies=p.track(target,remote).audioClips;
    check(copies[0].id!=copies[1].id && copies[0].sourcePath==copies[1].sourcePath,"Copy reuses verified bytes");
    const auto group=run(source,AddTrack{TrackKind::submix,"C37 audio group",workerOrigin?p.bus:p.host});
    run(source,MixerTransaction{{SetSubmixParent{track,group}}});
    p.wait([&]{return p.track(target,remote).submixId==p.named(target,"C37 audio group");},"Audio nested submix mapping");
    run(target,RenameTrack{remote,"C37 renamed"});p.wait([&]{return p.named(source,"C37 renamed")==track;},"Reverse rename retains track identity");
    for(auto* c:{&p.master,&p.worker})
    {
        ProjectSaveSnapshot save;check(c->prepareProjectSave(save).ok(),"Capture audio project");
        const auto path=p.root/(c==&p.master?"MeinSong-Cluster.opendaw":"worker.opendaw");
        check(writeProjectFile(path,*save.project,save.nextId).ok(),"Write audio project");
        ProjectState restored;check(readProjectFile(path,restored).ok() && restored==*save.project,"IDs, source windows and immutable media persist");
    }
    run(target,DeleteTrack{remote});p.wait([&]{return !p.named(source,"C37 renamed");},"Reverse audio track deletion converges");
    check(std::filesystem::exists(file) && std::filesystem::exists(std::filesystem::u8path(received.sourcePath)),"Track deletion retains original and cached sources");
    const auto a=p.master.snapshot().revision,b=p.worker.snapshot().revision;p.cycle(50);
    check(a==p.master.snapshot().revision && b==p.worker.snapshot().revision,"Idle synchronization has no feedback loop");
}
