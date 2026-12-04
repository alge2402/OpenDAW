#pragma once
inline void c38MissingMediaCase(Pair& p)
{
    const auto track=run(p.worker,AddTrack{TrackKind::audio,"Offline media stays visible"});
    AudioClip clip;clip.name="Present clip, absent bytes";clip.sourcePath=fixtures::utf8(p.root/"never-existed.wav");clip.sourceFrames=48000;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=1920;
    const auto id=run(p.worker,AttachAudioClip{track,clip});
    check(p.ms.selectRemoteHost(p.workerId).isEmpty(),"Open host with missing audio");
    p.wait([&]{return bool(p.ms.remoteStatus()["ready"]);},"Missing media cannot hide remote arrangement",10000);
    auto audio=std::make_unique<engine::AudioEngine>();CommandService view(*audio);view.enableRemoteView();
    check(view.installRemoteView(p.ms.remoteProject()).ok(),"Install metadata without audio bytes");
    check(view.audioClips(track).items.front().id==id && view.audioClips(track).items.front().sourcePath.starts_with("remote-media-unavailable:"),"Clip identity survives unavailable data");
    run(view,RenameTrack{track,"Missing audio edited"});
    check(p.ms.submitRemoteProject(view.clusterProject(),value(p.ms.remoteStatus()["revision"])),"Submit metadata-only edit");
    p.wait([&]{return bool(p.ms.remoteStatus()["ready"]);},"Missing media permits safe owner edits",10000);
    check(p.track(p.worker,track).name=="Missing audio edited" && p.track(p.worker,track).audioClips.front().sourcePath==clip.sourcePath,"Owner retains its original missing path");
    const auto retained=p.ms.remoteProject();p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();
    check(p.ms.remoteProject()==retained && !bool(p.ms.remoteStatus()["ready"]),"Disconnect retains visible tracks and locks edits");
}
inline void c38WaveformCase(Pair& p)
{
    const auto track=run(p.worker,AddTrack{TrackKind::audio,"Remote waveform"});const auto path=p.root/"peaks.wav";
    fixtures::wave(path,48000,1,std::vector<float>(4800,.375f));AudioClip c;c.name="Known peaks";c.sourcePath=fixtures::utf8(path);c.sourceFrames=4800;c.sourceSampleRate=48000;c.sourceChannels=1;c.lengthTicks=192;
    const auto clip=run(p.worker,AttachAudioClip{track,c});check(p.ms.selectRemoteHost(p.workerId).isEmpty(),"Select waveform host");
    p.wait([&]{const auto project=p.ms.remoteProject();if(!project)return false;for(const auto& t:project->tracks)for(const auto& c:t.audioClips)if(c.id==clip)return !c.sourcePath.starts_with("remote-media-unavailable:");return false;},"Background asset hydration",15000);
    auto audio=std::make_unique<engine::AudioEngine>();CommandService view(*audio);view.enableRemoteView();check(view.installRemoteView(p.ms.remoteProject()).ok(),"Install media-ready replica");
    p.wait([&]{const auto s=view.audioBuildStatus();return s->revision==view.snapshot().revision && !s->audioClips.empty();},"Model-only waveform decoding",10000);
    const auto& info=view.audioBuildStatus()->audioClips.front();check(info.clipId==clip && info.error.empty() && std::abs(info.peaks[1][1]-.375f)<.001f,"Actual waveform extrema survive display projection");
    check(audio->mixerChannelCount()==0 && !audio->isPlaying(),"Waveforms do not install a second processing graph");
    check(view.mixerChannels().items.size()==p.worker.snapshot().trackCount+1,"Replica exposes every track and actual master even without DSP");
}
inline void c38MetersCase(Pair& p)
{
    check(p.wa->prepare(48000),"Prepare owner audio");const auto track=run(p.worker,AddTrack{TrackKind::audio,"Metered owner"});const auto path=p.root/"meters.wav";
    fixtures::wave(path,48000,1,std::vector<float>(48000,.2f));AudioClip c;c.name="Meter source";c.sourcePath=fixtures::utf8(path);c.sourceFrames=48000;c.sourceSampleRate=48000;c.sourceChannels=1;c.lengthTicks=1920;
    run(p.worker,AttachAudioClip{track,c});check(p.wa->waitForGraph(p.worker.snapshot().revision),"Owner graph ready");p.wa->setPlaying(true);
    check(p.ms.selectRemoteHost(p.workerId).isEmpty(),"Select metered host");
    std::array<float,512> l{},r{};p.wait([&]{p.wa->render(l.data(),r.data(),512);const auto channel=p.ms.remoteChannel(track);return channel && channel->meter.peak[0]>.1f;},"Real worker track meter reaches controller",10000);
    const auto master=p.ms.remoteChannel(0);check(master && master->meter.peak[0]>.1f,"Actual worker master meter reaches controller");
    p.direct=false;std::this_thread::sleep_for(std::chrono::milliseconds(300));check(!p.ms.remoteChannel(track),"Stale remote levels expire");
    p.mw->disconnected(p.workerId);check(!p.ms.remoteChannel(0),"Disconnect immediately suppresses master meter");
    p.wa->setPlaying(false);
}
