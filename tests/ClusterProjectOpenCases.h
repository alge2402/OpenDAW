#pragma once
#include <opendaw/bridge/ClusterJobs.h>
#include "ClusterProjectSaveCases.h"
namespace opendaw::tests::c34
{
inline void projectOpenCase(const std::string& mode,const std::filesystem::path& root)
{
    Pair p(root);p.ma->setPluginFactory(std::make_shared<opendaw::tests::CheckpointFactory>());p.wa->setPluginFactory(std::make_shared<opendaw::tests::CheckpointFactory>());p.link();
    const auto workerTrack=p.shared(p.worker,TrackKind::midi,"Restore worker MIDI");const auto clip=run(p.worker,AddMidiClip{workerTrack,{},3840,"Saved worker notes"});run(p.worker,CreateNotes{clip,{{36,0,240,100,1},{72,960,960,80,1}}});
    run(p.worker,MixerTransaction{{AddAutomationPoint{workerTrack,AutomationTarget::volume,0,.6}}});
    const auto masterTrack=run(p.master,AddTrack{TrackKind::midi,"Restore local master MIDI"});const auto masterClip=run(p.master,AddMidiClip{masterTrack,{},3840,"Master local notes"});run(p.master,CreateNotes{masterClip,{{65,480,480,90,1}}});
    const auto audioTrack=p.shared(p.worker,TrackKind::audio,"Restore worker audio");const auto wave=p.root/"restore.wav";fixtures::wave(wave,48000,1,std::vector<float>(480,.1f));
    AudioClip audio;audio.name="Saved audio";audio.position={};audio.lengthTicks=20;audio.sourceSampleRate=48000;audio.sourceChannels=1;audio.sourceFrames=480;audio.sourcePath=fixtures::utf8(wave);run(p.worker,AttachAudioClip{audioTrack,audio});
    checkpointPlugin(p.worker,audioTrack,p.root);
    p.wait([&]{const auto track=p.named(p.master,"Restore worker audio");return track && p.track(p.master,track).audioClips.size()==1;},"Media copied through existing secure transfer");
    for(auto* c:{&p.master,&p.worker}){run(*c,SetTempo{126});run(*c,SetTimeSignature{{3,4}});run(*c,SetLoopRegion{0,5760});run(*c,SetLoopEnabled{true});}
    const auto file=p.root/"MeinSong-Cluster.opendaw";saveProject(p,file);readyProject(p);
    ProjectState document;check(readProjectFile(file,document).ok(),"Read complete saved document");
    std::map<std::string,std::shared_ptr<CheckpointTask>> expected;
    for(const auto& cp:document.clusterCheckpoints)expected[cp.nodeId]=verifyCheckpoint(cp,document.identity,p.root/"expected",false);
    p.wait([&]{return std::all_of(expected.begin(),expected.end(),[](const auto& v){return v.second->done.load(std::memory_order_acquire);});},"All saved checkpoints structurally validated");
    if(mode=="close_master" || mode=="close_worker")
    {
        p.wait([&]{return (mode=="close_worker"?p.ws:p.ms).closeClusterProject().isEmpty();},"Bidirectional common close accepted");
        p.wait([&]{return bool(lifecycle(p.ms)["closed"]) && bool(lifecycle(p.ws)["closed"]);},"All participants leave cluster project together");
        check(p.master.clusterProject()->identity.type==ProjectType::singleHost && p.worker.clusterProject()->identity.type==ProjectType::singleHost && p.master.clusterProject()->tracks.empty() && p.worker.clusterProject()->tracks.empty(),"Close returns each host to an empty independent local project");
        run(p.worker,AddTrack{TrackKind::midi,"Independent after close"});p.cycle(10);check(p.master.clusterProject()->tracks.empty(),"Later independent local edits remain local");check(std::filesystem::exists(file) && p.mw->online(p.workerId),"Saved project and authenticated connection retained");return;
    }
    if(mode=="open_recovery" || mode=="open_recovery_cancel")
    {
        p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);
        auto ma=std::make_unique<engine::AudioEngine>(),wa=std::make_unique<engine::AudioEngine>();ma->setPluginFactory(std::make_shared<opendaw::tests::CheckpointFactory>());wa->setPluginFactory(std::make_shared<opendaw::tests::CheckpointFactory>());CommandService master(*ma),worker(*wa);
        if(mode=="open_recovery_cancel"){run(master,AddTrack{TrackKind::midi,"Recovered unsaved local state"});run(worker,AddTrack{TrackKind::midi,"Recovered unsaved worker state"});}
        auto mw=std::make_shared<MasterSyncWire>(false),ww=std::make_shared<MasterSyncWire>(true);
        MasterSync ms(master,p.masterId,false,p.root/"master-conflicts",mw),ws(worker,p.workerId,true,p.root/"worker-conflicts",ww);
        mw->connected(p.workerId,ww->capabilities());ww->connected(p.masterId,mw->capabilities());
        check(master.projectLifecycleLocked() && worker.projectLifecycleLocked(),"Restarted generation starts in recovery");
        const auto cycle=[&]{ms.pump();ws.pump();p.transfer(mw,ww,p.workerId,p.masterId);p.transfer(ww,mw,p.masterId,p.workerId);};
        const auto wait=[&](auto condition,const char* reason){c32test::wait([&]{cycle();return condition();},reason,15000);};
        check(ms.openClusterProject(file).isEmpty(),"Explicit central open can reconcile a restarted cluster");
        if(mode=="open_recovery_cancel")
        {
            wait([&]{return bool(lifecycle(ms)["decisionRequired"]);},"Recovered dirty contents require explicit decision");
            check(ms.decideNewSong(lifecycle(ms)["operation"].toString(),0).isEmpty(),"Cancel recovery replacement");
            wait([&]{return lifecycle(ws)["state"].toString()=="RecoveryRequired";},"Worker retains unresolved state after cancellation");
            check(master.projectLifecycleLocked() && worker.projectLifecycleLocked() && master.clusterProject()->tracks.size()==1 && worker.clusterProject()->tracks.size()==1,"Cancel does not unlock an unresolved generation or discard recovered content");return;
        }
        wait([&]{return bool(lifecycle(ms)["synchronized"]) && bool(lifecycle(ws)["synchronized"]);},"Restarted hosts activate exactly the selected common state");
        check(master.clusterProject()->identity==worker.clusterProject()->identity && master.clusterProject()->identity.songId==document.identity.songId,"Recovery uses actual common activation, not journal-only claims");return;
    }
    const auto previous=p.master.clusterProject()->identity;
    p.wait([&]{return p.ms.newSong().isEmpty();},"Clean common reset accepted");
    p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]) && p.master.clusterProject()->identity!=previous;},"New empty song activated before reopening");
    readyProject(p);const auto beforeMaster=p.master.clusterProject(),beforeWorker=p.worker.clusterProject();
    if(mode=="open_master_missing_media" || mode=="open_master_corrupt_media" || mode=="open_missing_everywhere")
    {
        for(const auto& t:expected[p.masterId.toStdString()]->project->tracks)for(const auto& c:t.audioClips)
        {
            const auto path=std::filesystem::u8path(c.sourcePath),relative=path.lexically_relative(p.root);check(!relative.empty() && !relative.is_absolute() && *relative.begin()!="..","Master media mutation stays in QA root");
            if(mode=="open_master_corrupt_media"){std::ofstream damaged(path,std::ios::binary|std::ios::trunc);damaged<<"CORRUPTED QA CACHE";}else std::filesystem::remove(path);
        }
        if(mode=="open_missing_everywhere")for(const auto& t:expected[p.workerId.toStdString()]->project->tracks)for(const auto& c:t.audioClips)
        {const auto path=std::filesystem::u8path(c.sourcePath),relative=path.lexically_relative(p.root);check(!relative.empty() && !relative.is_absolute() && *relative.begin()!="..","Worker cache mutation stays in QA root");std::filesystem::remove(path);}
    }
    if(mode=="open_missing_media")
    {
        const auto& saved=*expected[p.workerId.toStdString()]->project;const auto track=std::find_if(saved.tracks.begin(),saved.tracks.end(),[&](const auto& t){return t.id==audioTrack;});check(track!=saved.tracks.end(),"Saved audio track identity");
        const auto source=std::filesystem::u8path(track->audioClips.front().sourcePath);const auto relative=source.lexically_relative(p.root);check(!relative.empty() && !relative.is_absolute() && *relative.begin()!="..","Fixture deletion stays in isolated QA root");std::filesystem::remove(source);
    }
    if(mode=="open_corrupt")
    {
        auto broken=document;broken.clusterCheckpoints.front().data+="CORRUPTION";const auto bad=p.root/"Corrupted.opendaw";check(writeProjectFile(bad,broken,broken.nextId).ok(),"Create owned corrupted checkpoint fixture");
        check(p.ms.openClusterProject(bad).isEmpty(),"Read selected fixture");p.wait([&]{return lifecycle(p.ms)["error"].toString().contains(juce::String::fromUTF8("Prüfsumme"));},"Corrupt checkpoint rejected before preparation");check(p.master.clusterProject()==beforeMaster && p.worker.clusterProject()==beforeWorker,"Corrupt file cannot mutate any participant");return;
    }
    if(mode=="open_offline")
    {
        p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);p.cycle();check(p.ms.openClusterProject(file).isEmpty(),"Inspect central file while mandatory worker is offline");
        p.wait([&]{return lifecycle(p.ms)["error"].toString().contains("offline");},"Mandatory offline participant explicitly identified");
        check(!bool(lifecycle(p.ms)["synchronized"]) && p.master.clusterProject()==beforeMaster,"Offline worker is never silently omitted");return;
    }
    if(mode=="open_cancel" || mode=="open_save_before"){run(p.master,AddTrack{TrackKind::midi,"Unsaved current project"});readyProject(p);}
    const auto dirtyMaster=p.master.clusterProject(),dirtyWorker=p.worker.clusterProject();
    if(mode=="open_worker")
    {
        check(!p.ws.openClusterProject(p.root/"unchecked-worker-file.opendaw").isEmpty(),"Worker local path cannot become master path");
        check(p.ws.openClusterProject().isEmpty(),"Worker requests central project chooser");
        p.wait([&]{return bool(lifecycle(p.ms)["openFileChoiceRequired"]);},"File selection stays on coordinator");check(p.ms.setClusterOpenPath(lifecycle(p.ms)["openOperation"].toString(),file).isEmpty(),"Master selects its own central file");
    }
    else check(p.ms.openClusterProject(file).isEmpty(),"Master initiates common file activation");
    if(mode=="open_cancel" || mode=="open_save_before")
    {
        p.wait([&]{return bool(lifecycle(p.ms)["decisionRequired"]);},"Opening over dirty source requires common decision");
        check(p.ms.decideNewSong(lifecycle(p.ms)["operation"].toString(),mode=="open_cancel"?0:1).isEmpty(),"Resolve opening decision");
        if(mode=="open_cancel")
        {
            p.wait([&]{return !p.master.projectLifecycleLocked() && !p.worker.projectLifecycleLocked();},"Abort released unchanged source generation");check(p.master.clusterProject()==dirtyMaster && p.worker.clusterProject()==dirtyWorker,"Cancelled opening preserves both complete current projects");return;
        }
        p.wait([&]{return bool(lifecycle(p.ms)["fileChoiceRequired"]);},"Choose safe destination for previous unsaved cluster");check(p.ms.setClusterSavePath(lifecycle(p.ms)["operation"].toString(),p.root/"Previous-Cluster.opendaw").isEmpty(),"Save previous source centrally before opening target");
    }
    if(mode=="open_missing_everywhere")
    {
        p.wait([&]{return lifecycle(p.ms)["error"].toString().contains("fehlt");},"No verified copy fails before activation",10000);
        check(p.master.clusterProject()==beforeMaster && p.worker.clusterProject()==beforeWorker && !p.master.projectLifecycleLocked() && !p.worker.projectLifecycleLocked(),"Unrecoverable media preserves both current projects");return;
    }
    bool progress{};
    p.wait([&]{progress|=p.ms.assetProgress().size()>0 || p.ws.assetProgress().size()>0;return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]) && p.master.clusterProject()->identity.songId==document.identity.songId;},"All restored generations and resources confirmed",15000);
    if(mode=="open_master_missing_media" || mode=="open_master_corrupt_media")
    {
        check(progress,"Recovery is visible while opening the central project");
        for(const auto& t:expected[p.masterId.toStdString()]->project->tracks)for(const auto& c:t.audioClips)check(contentHash(std::filesystem::u8path(c.sourcePath),512ull<<20).toStdString()==c.mediaHash,"Master recovers exact bytes from verified worker cache");
    }
    if(mode=="open_missing_media")
    {
        const auto& saved=*expected[p.workerId.toStdString()]->project;
        for(const auto& t:saved.tracks)for(const auto& c:t.audioClips)
            check(contentHash(std::filesystem::u8path(c.sourcePath),512ull<<20).toStdString()==c.mediaHash,"C3.7 restores exact missing worker cache bytes before activation");
    }
    check(p.master.clusterProject()->identity==p.worker.clusterProject()->identity && p.master.clusterProject()->identity.songGeneration!=document.identity.songGeneration,"Fresh activation generation excludes previous packets");
    for(const auto& [node,task]:expected)
    {
        const auto& current=*(node==p.masterId.toStdString()?p.master.clusterProject():p.worker.clusterProject());const auto& saved=*task->project;
        check(current.plugins==saved.plugins,"Plugin identities, binary states, parameters and automation restored exactly");
        check(current.tempoBpm==saved.tempoBpm && current.timeSignature==saved.timeSignature && current.songRegion==saved.songRegion && current.tracks.size()==saved.tracks.size(),"Tempo, meter, loop and track count restored");
        for(const auto& track:saved.tracks)
        {
            const auto found=std::find_if(current.tracks.begin(),current.tracks.end(),[&](const auto& t){return t.id==track.id;});
            check(found!=current.tracks.end() && found->clips==track.clips && found->audioClips==track.audioClips && found->automation==track.automation && found->mixer==track.mixer && found->submixId==track.submixId,"Exact local track IDs, clips, automation, mixer and bindings restored");
        }
    }
    if(mode=="open_save_before"){ProjectState old;check(readProjectFile(p.root/"Previous-Cluster.opendaw",old).ok() && std::any_of(old.tracks.begin(),old.tracks.end(),[](const auto& t){return t.name=="Unsaved current project";}),"Save before opening includes previous source content");}
}
}
