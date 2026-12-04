#pragma once
inline void c37WorkerMasterAudioCase(Pair& p)
{
    const auto track=p.shared(p.worker,TrackKind::audio,"Worker master audio");const auto path=p.root/"worker-master.wav";
    fixtures::wave(path,48000,1,std::vector<float>(48000,.2f));AudioClip c;c.name="Master stage";c.sourcePath=fixtures::utf8(path);c.sourceFrames=48000;c.sourceSampleRate=48000;c.sourceChannels=1;c.lengthTicks=1920;
    run(p.worker,AttachAudioClip{track,c});p.volume(p.worker,p.bus,.5);run(p.worker,SetMasterParameter{MasterParameter::volume,.25});
    p.wait([&]{const auto t=p.named(p.master,"Worker master audio");return t && p.track(p.master,t).audioClips.size()==1 && p.mt().mixer.volume==.5;},"Worker source and submix converge");
    const auto measure=[&](bool preBus,double expected)
    {
        auto project=engine::clusterProcessingProject(*p.worker.clusterProject(),p.bus,preBus);
        auto audio=std::make_unique<engine::AudioEngine>();check(audio->prepare(48000),"Prepare real worker projection");
        engine::AssetCache cache;cache.streaming=audio->streamingCache();auto graph=engine::buildRenderGraph(project,1,cache);
        check(bool(graph.graph),"Build existing live/render graph");check(audio->installOfflineGraph(std::move(graph.graph)),"Install worker projection");
        audio->setPlaying(true);std::array<float,512> left{},right{};check(audio->warmOfflineBlock(512,{}),"Warm worker projection");audio->render(left.data(),right.data(),512);
        check(std::abs(left.back()-expected)<1e-5 && std::abs(right.back()-expected)<1e-5,"Worker master and submix gains apply exactly once");
    };
    measure(false,.025);measure(true,.05);
    run(p.worker,AddMasterAutomationPoint{MasterParameter::volume,0,.125});measure(false,.0125);measure(true,.025);
    const auto solo=run(p.worker,AddTrack{TrackKind::midi,"Other locally soloed worker track"});run(p.worker,SetTrackMixerParameter{solo,MixerParameter::solo,1});measure(false,0);measure(true,0);
    check(p.master.snapshot().master.volume==1 && p.mt().mixer.volume==.5,"Worker master changes never rewrite Windows overall master or hoststrip");
}
inline void c37RemoteCase(Pair& p,bool workerController)
{
    auto& controller=workerController?p.ws:p.ms;auto& target=workerController?p.master:p.worker;
    auto& local=workerController?p.worker:p.master;const auto peer=workerController?p.masterId:p.workerId;
    run(target,SetMasterParameter{MasterParameter::volume,.73});run(local,SetMasterParameter{MasterParameter::volume,.91});
    check(controller.selectRemoteHost(peer).isEmpty(),"Select exact authorized remote host");
    p.wait([&]{return bool(controller.remoteStatus()["ready"]);},"Remote host model received without a second network service",10000);
    check(controller.remoteProject()->master.volume==.73,"Remote master is the actual host master, not its shared submix");
    auto audio=std::make_unique<engine::AudioEngine>();CommandService view(*audio);view.enableRemoteView();
    const auto install=[&](bool own=false){check(view.installRemoteView(controller.remoteProject(),own).ok(),"Install existing CommandService view replica");};
    const auto submit=[&]{check(controller.submitRemoteProject(view.clusterProject(),value(controller.remoteStatus()["revision"])),"Submit one revision-bound remote edit");};
    const auto acknowledged=[&]{p.wait([&]{return bool(controller.remoteStatus()["ready"]);},"Authoritative remote acknowledgement",10000);install(true);};
    install();run(view,SetMasterParameter{MasterParameter::volume,.37});
    const auto before=target.snapshot().revision;submit();
    // Deliver complete serialized messages twice. TLS chunks themselves are ordered.
    p.direct=false;std::vector<Json> frames;bool captured{};
    c32test::wait([&]
    {
        controller.pump();auto sender=workerController?p.ww:p.mw;
        while(auto frame=sender->outgoing(peer)){captured|=frame->operator[]("data").toString().contains("remote-edit");frames.push_back(*frame);}
        return captured;
    },"Capture actual remote edit envelope",10000);
    auto receiver=workerController?p.mw:p.ww;const auto origin=workerController?p.workerId:p.masterId;
    for(int n=0;n<2;++n)for(const auto& frame:frames)check(receiver->receive(origin,frame),"Replay complete authenticated remote request");
    p.direct=true;acknowledged();
    check(target.snapshot().master.volume==.37 && target.snapshot().revision==before+1,"Duplicate remote request commits exactly once");
    check(local.snapshot().master.volume==.91 && p.mt().mixer.volume==1 && p.wt().mixer.volume==1,"Local master, remote master and cluster/submix gains remain independent");
    run(view,AddMasterAutomationPoint{MasterParameter::pan,0,-.25});submit();acknowledged();
    check(target.clusterProject()->master.automation[1].points.size()==1,"Remote master automation belongs to selected host");
    const auto track=run(view,AddTrack{TrackKind::midi,"Remote Piano Roll",workerController?0:p.bus});const auto clip=run(view,AddMidiClip{track,{},1920,"Remote notes"});
    run(view,CreateNotes{clip,{{64,120,480,99,1}}});submit();acknowledged();
    check(p.track(target,track).clips.front().notes.size()==1,"Remote Piano Roll uses the ordinary MIDI commands");
    run(view,SetTrackMixerParameter{track,MixerParameter::solo,1});run(view,SetTrackMixerParameter{track,MixerParameter::pan,.5});submit();acknowledged();
    check(p.track(target,track).mixer.solo && p.track(target,track).mixer.pan==.5,"Remote track controls retain real target IDs");
    run(view,Undo{});submit();acknowledged();check(p.track(target,track).mixer.pan==0,"Own acknowledged remote edit remains undoable in its view");
    run(view,Redo{});submit();acknowledged();check(p.track(target,track).mixer.pan==.5,"Remote Redo is revision checked");
    const auto file=p.root/"remote-import.wav";fixtures::wave(file,48000,1,std::vector<float>(4800,.3f));
    const auto at=run(view,AddTrack{TrackKind::audio,"Remote imported audio"});AudioClip data;data.name="Remote WAV";data.sourcePath=fixtures::utf8(file);data.sourceFrames=4800;data.sourceSampleRate=48000;data.sourceChannels=1;data.lengthTicks=192;
    run(view,AttachAudioClip{at,data});submit();acknowledged();
    const auto received=p.track(target,at).audioClips.front();
    check(received.sourcePath!=data.sourcePath && received.mediaHash==contentHash(file,512ull<<20).toStdString(),"Remote import uses verified target cache bytes, never controller paths");
    // A forged external instrument path cannot cross the owner commit boundary.
    auto forged=std::make_shared<ProjectState>(*view.clusterProject());for(auto& t:forged->tracks)if(t.id==track){t.instrument.kind=InstrumentKind::sampler;t.instrument.sampler.path="/untrusted/remote-source.wav";}
    check(target.acceptRemoteProject(forged,target.snapshot().revision).error==Error::invalidProject,"Native instrument paths are owner-only");
    run(target,SetMasterParameter{MasterParameter::pan,.6});run(view,SetMasterParameter{MasterParameter::volume,.8});submit();
    p.wait([&]{return controller.remoteStatus()["error"].toString()=="staleRevision";},"Concurrent owner edit rejects an obsolete remote model",10000);
    check(target.snapshot().master.volume==.37 && target.snapshot().master.pan==.6 && local.snapshot().master.volume==.91,"Conflict never overwrites owner changes or redirects to Home");
    controller.home();check(controller.remoteStatus()["state"].toString()=="home","Home remains role independent");
    check(controller.selectRemoteHost(peer).isEmpty(),"Explicitly reload after conflict");p.wait([&]{return bool(controller.remoteStatus()["ready"]);},"Fresh remote revision after reload",10000);
    p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
    check(controller.remoteStatus()["state"].toString()=="offline" && !controller.submitRemoteProject(view.clusterProject(),0),"Disconnect locks remote editing and cannot apply to local host");
    controller.home();check(controller.remoteStatus()["state"].toString()=="home" && local.snapshot().master.volume==.91,"Home works even after disconnect");
}
