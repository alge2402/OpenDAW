#pragma once
#include "ClusterLifecycleCases.h"
#include "WaveFixtures.h"
#include "ClusterCheckpointPlugin.h"
#include "../src/bridge/ClusterProjectStore.h"
namespace opendaw::tests::c34
{
inline void checkpointPlugin(CommandService& commands,ObjectId track,const std::filesystem::path& root)
{
    PluginDescription description{"c36-checkpoint-effect","C36 checkpoint effect","OpenDAW QA",fixtures::utf8(root/"owned-disabled-metadata.vst3"),"Fx",1,false,2,2};
    const auto slot=run(commands,PluginTransaction{{LoadPlugin{track,0,false,description,"0123456789ABCDEF0123456789ABCDEF"}}});
    run(commands,PluginTransaction{{EnablePlugin{slot,false},SetPluginState{slot,{0,1,127,128,255,0,42}},SetPluginParameter{slot,"gain","Gain",.375},SetPluginCurve{slot,"gain",true,true,{{0,0,.25},{0,960,.75}}}}});
}
inline void readyProject(Pair& p)
{
    std::shared_ptr<const ProjectState> master,worker;double stable{};
    p.wait([&]
    {
        const auto m=p.master.clusterProject(),w=p.worker.clusterProject();
        if(m!=master || w!=worker){master=m;worker=w;stable=juce::Time::getMillisecondCounterHiRes();}
        return juce::Time::getMillisecondCounterHiRes()-stable>100 && p.master.projectSwitchBlocker().empty() && p.worker.projectSwitchBlocker().empty()
        && (p.ms.status()["channels"].size()==0 || p.ms.channelState(p.host)=="synchronized")
        && (p.ws.status()["channels"].size()==0 || p.ws.channelState(p.bus)=="synchronized");},"Complete project and resource synchronization");
}
inline void saveProject(Pair& p,const std::filesystem::path& file,bool worker=false,bool saveAs=false)
{
    readyProject(p);
    p.wait([&]{return worker?p.ws.saveClusterProject({},saveAs).isEmpty():p.ms.saveClusterProject(file,true).isEmpty();},"Shared save accepted");
    if(worker && saveAs)
    {
        p.wait([&]{return bool(lifecycle(p.ms)["fileChoiceRequired"]);},"Worker Save As opens central chooser on master");
        check(p.ms.setClusterSavePath(lifecycle(p.ms)["operation"].toString(),file).isEmpty(),"Only master supplies central destination");
    }
    p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]) && bool(lifecycle(p.ms)["saveWritten"]);},"All frozen worker checkpoints atomically saved and acknowledged",15000);
}
inline void projectSaveCase(const std::string& mode,const std::filesystem::path& root)
{
    Pair p(root);p.ma->setPluginFactory(std::make_shared<opendaw::tests::CheckpointFactory>());p.wa->setPluginFactory(std::make_shared<opendaw::tests::CheckpointFactory>());p.link();
    const auto track=p.shared(p.worker,TrackKind::midi,"Worker notes and automation");const auto clip=run(p.worker,AddMidiClip{track,{},3840,"Keyswitch sequence"});
    run(p.worker,CreateNotes{clip,{{24,0,120,100,1},{60,480,960,95,1}}});run(p.worker,SetTrackMixerParameter{track,MixerParameter::pan,-.3});
    run(p.worker,MixerTransaction{{AddAutomationPoint{track,AutomationTarget::volume,0,.65}}});
    const auto audioTrack=p.shared(p.worker,TrackKind::audio,"Worker media");const auto wave=p.root/"worker-source.wav";
    fixtures::wave(wave,48000,1,std::vector<float>(480,.125f));AudioClip audio;audio.name="Worker source";audio.position={};audio.lengthTicks=20;audio.sourceSampleRate=48000;audio.sourceChannels=1;audio.sourceFrames=480;audio.sourcePath=fixtures::utf8(wave);
    run(p.worker,AttachAudioClip{audioTrack,audio});
    checkpointPlugin(p.worker,audioTrack,p.root);
    p.wait([&]{const auto id=p.named(p.master,"Worker media");return id && p.track(p.master,id).audioClips.size()==1;},"Existing secure asset transfer publishes media on master");
    if(mode=="save_worker_master")
    {
        run(p.worker,SetMasterParameter{MasterParameter::volume,.61});run(p.worker,SetMasterParameter{MasterParameter::pan,-.21});run(p.worker,AddMasterAutomationPoint{MasterParameter::volume,960,.62});readyProject(p);

    }
    readyProject(p);
    const auto masterBefore=p.master.clusterProject(),workerBefore=p.worker.clusterProject();const auto file=p.root/"MeinSong-Cluster.opendaw";
    if(mode=="save_legacy_then_new")
    {
        startNew(p,true);confirmNew(p,true,1);
        p.wait([&]{return bool(lifecycle(p.ms)["fileChoiceRequired"]);},"Legacy project asks master for complete common save destination");
        check(p.ms.setClusterSavePath(lifecycle(p.ms)["operation"].toString(),file).isEmpty(),"Master authorizes central save");
        p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]) && p.master.clusterProject()->tracks.empty();},"Save legacy distributed project before switching",15000);
        ProjectState old;check(readProjectFile(file,old).ok() && old.clusterCheckpoints.size()==2 && old.tracks==masterBefore->tracks && old.identity!=p.master.clusterProject()->identity,"Full previous content saved with a distinct common identity before new song");return;
    }
    if(mode=="save_missing_media")
    {
        const auto referenced=std::filesystem::u8path(p.track(p.worker,audioTrack).audioClips.front().sourcePath);
        const auto relative=referenced.lexically_relative(p.root);
        check(!relative.empty() && !relative.is_absolute() && *relative.begin()!="..","Missing-media fixture stays inside its isolated QA directory");
        std::filesystem::remove(referenced);
        p.wait([&]{return p.ms.saveClusterProject(file,true).isEmpty();},"Begin consistent save");
        p.wait([&]{return lifecycle(p.ms)["state"].toString()=="Aborted";},"Missing worker medium refuses incomplete save");
        check(!std::filesystem::exists(file) && p.master.clusterProject()==masterBefore && p.worker.clusterProject()==workerBefore && p.worker.snapshot().dirty,"Missing media never yields success or discards dirty content");return;
    }
    if(mode=="save_failure")
    {
        p.wait([&]{return p.ms.saveClusterProject(p.root/"nonexistent-directory"/"fail.opendaw",true).isEmpty();},"Begin save to failing central destination");
        p.wait([&]{return lifecycle(p.ms)["state"].toString()=="Aborted";},"Atomic publication failure aborts save");
        check(p.master.clusterProject()==masterBefore && p.worker.clusterProject()==workerBefore && p.master.snapshot().dirty && p.worker.snapshot().dirty,"Failed save never installs conversion or marks incomplete states saved");return;
    }
    saveProject(p,file);
    if(mode=="save_worker_master")
    {
        readyProject(p);check(int(p.ws.status()["conflicts"])==0,"Central Save rebinds without a false worker-master conflict");
        check(p.worker.clusterProject()->master.volume==.61 && p.worker.clusterProject()->master.pan==-.21 && p.worker.clusterProject()->master.automation[0].points.size()==1 && p.master.clusterProject()->master.volume==1.,"Actual worker master/automation and independent overall master survive save");
    }
    check(p.master.clusterProject()->tracks==masterBefore->tracks && p.worker.clusterProject()->tracks==workerBefore->tracks,"Save As Cluster preserves all musical content and local IDs");
    check(!p.master.snapshot().dirty && !p.worker.snapshot().dirty && p.master.snapshot().filePath==file,"Only complete common save marks all participants clean");
    ProjectState central;check(readProjectFile(file,central).ok() && central.identity.type==ProjectType::cluster && central.clusterCheckpoints.size()==2 && projectUuid(central.clusterSaveRevision),"Central schema contains every node in one save revision");
    const auto found=std::find_if(central.clusterCheckpoints.begin(),central.clusterCheckpoints.end(),[&](const auto& c){return c.nodeId==p.workerId.toStdString();});check(found!=central.clusterCheckpoints.end(),"Worker checkpoint identified by device UUID");
    auto verified=verifyCheckpoint(*found,central.identity,p.root/"verify",true);
    p.wait([&]{return verified->done.load(std::memory_order_acquire);},"Worker state and every media identity validated");
    check(verified->error.isEmpty() && verified->project && verified->project->tracks==workerBefore->tracks,"Complete MIDI/audio/mixer/automation worker roundtrip");
    check(verified->project->plugins==workerBefore->plugins && !verified->project->plugins.empty(),"Exact plugin identity, binary state, parameters and automation checkpoint");
    const auto masterMedia=p.track(p.master,p.named(p.master,"Worker media")).audioClips[0].sourcePath;
    check(masterMedia!=fixtures::utf8(wave),"Worker file paths are never adopted as local master paths");
    if(mode=="save_tamper")
    {
        auto changed=*found;changed.data+="CORRUPTION";auto rejected=verifyCheckpoint(std::move(changed),central.identity,p.root/"tamper",false);
        p.wait([&]{return rejected->done.load(std::memory_order_acquire);},"Checkpoint verification finishes");check(rejected->error.isNotEmpty(),"Corrupted worker snapshot cannot activate");return;
    }
    if(mode=="save_worker" || mode=="save_as_worker")
    {
        run(p.worker,SetTrackMixerParameter{track,MixerParameter::volume,.45});readyProject(p);
        const auto destination=mode=="save_as_worker"?p.root/"Other-Cluster.opendaw":file;
        check(!p.ws.saveClusterProject(p.root/"unchecked-worker-path.opendaw",true).isEmpty(),"Worker paths are not forwarded to master");
        saveProject(p,destination,true,mode=="save_as_worker");
        ProjectState again;check(readProjectFile(destination,again).ok() && again.clusterSaveRevision!=central.clusterSaveRevision,"Worker command writes complete new central revision without local path forwarding");return;
    }
    if(mode=="save_then_new")
    {
        const auto originalIdentity=p.master.clusterProject()->identity;run(p.worker,CreateNotes{clip,{{67,1920,480,88,1}}});readyProject(p);
        startNew(p,true);confirmNew(p,true,1);
        p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]) && p.master.clusterProject()->identity!=originalIdentity;},"Save and continue waits for complete central snapshot before common reset",15000);
        ProjectState saved;check(readProjectFile(file,saved).ok() && saved.identity==originalIdentity && saved.clusterSaveRevision!=central.clusterSaveRevision,"Old song is completely saved before switching generation");
        check(p.master.clusterProject()->tracks.empty() && p.worker.clusterProject()->tracks.empty(),"Save then new resets only after shared success");return;
    }
}
}
