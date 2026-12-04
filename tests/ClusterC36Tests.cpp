#include "ClusterMasterFixture.h"
#include "ClusterLifecycleCases.h"
#include "ClusterProjectSaveCases.h"
#include "ClusterProjectOpenCases.h"
#include "ClusterMembershipCases.h"
using namespace opendaw::tests::c34;
#include "ClusterPerformanceCases.h"
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"case and isolated QA directory required");
        const std::string mode=argv[1];const auto root=std::filesystem::absolute(argv[2])/juce::Uuid().toString().toStdString();
        std::filesystem::create_directories(root);
        if(mode=="membership_rejection")membershipRejectionCase(root);
        else if(mode=="metadata")
        {
            check(projectFileName(ProjectType::singleHost)=="MeinSong.opendaw","local default");
            check(projectFileName(ProjectType::cluster)=="MeinSong-Cluster.opendaw","cluster default");
            check(projectFileName(ProjectType::cluster,"Song-Cluster.opendaw")=="Song-Cluster.opendaw","no duplicate suffix");
            ProjectState song;song.identity={ProjectType::cluster,juce::Uuid().toString().toStdString(),juce::Uuid().toString().toStdString(),juce::Uuid().toString().toStdString(),{}};
            song.identity.participants={song.identity.coordinator,juce::Uuid().toString().toStdString()};
            check(validProject(song),"valid cluster identity");
            check(writeProjectFile(root/"renamed.opendaw",song,song.nextId).ok(),"write cluster metadata");
            ProjectState loaded;check(readProjectFile(root/"renamed.opendaw",loaded).ok() && loaded==song,"type survives rename and roundtrip");
            {
                auto audio=std::make_unique<engine::AudioEngine>();CommandService local(*audio);
                run(local,AddTrack{TrackKind::midi,"Preserve local song"});const auto before=local.clusterProject();
                check(!local.execute(LoadProject{root/"renamed.opendaw"}).ok() && local.clusterProject()==before,"cluster file cannot activate locally");
            }
            song.identity.participants.push_back(song.identity.coordinator);check(!validProject(song),"duplicate participants rejected");
            song.identity={};check(writeProjectFile(root/"legacy.opendaw",song,song.nextId).ok(),"legacy write");
            check(readProjectFile(root/"legacy.opendaw",loaded).ok() && loaded.identity.type==ProjectType::singleHost,"legacy local migration");
        }
        else if(mode=="single")
        {
            Pair p(root);p.link();const auto before=*p.worker.clusterProject();
            run(p.master,NewProject{});
            check(p.master.snapshot().trackCount==0 && projectUuid(p.master.clusterProject()->identity.songId),"local new song identity");
            p.cycle(10);
            check(*p.worker.clusterProject()==before,"local new does not reset peer");
            const auto first=p.master.clusterProject()->identity;run(p.master,NewProject{});
            check(p.master.clusterProject()->identity.songGeneration!=first.songGeneration,"unique local generations");
        }
        else if(mode=="cache_generation")
        {
            auto audio=std::make_unique<engine::AudioEngine>();CommandService commands(*audio);const auto path=root/"same-stamp.wav";
            fixtures::wave(path,48000,1,std::vector<float>(480,.1f));const auto stamp=std::filesystem::last_write_time(path);const auto bytes=std::filesystem::file_size(path);
            const auto track=run(commands,AddTrack{TrackKind::audio,"Cache collision"});AudioClip clip;clip.name="Same timestamp and size";clip.position={};clip.lengthTicks=20;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.sourceFrames=480;clip.sourcePath=fixtures::utf8(path);run(commands,AttachAudioClip{track,clip});
            check(audio->prepare(48000),"Prepare software callback");
            const auto wait=[&]{c32test::wait([&]{return !audio->buildStatus()->building && audio->buildStatus()->revision==commands.snapshot().revision;},"Current graph prepared",5000);};wait();
            std::array<float,512> l{},r{};audio->render(l.data(),r.data(),0);run(commands,Play{});audio->render(l.data(),r.data(),512);const auto first=*std::max_element(l.begin(),l.end());check(first>.01,"Original cached audio is audible");run(commands,Stop{});
            fixtures::wave(path,48000,1,std::vector<float>(480,.5f));std::filesystem::last_write_time(path,stamp);check(std::filesystem::file_size(path)==bytes && std::filesystem::last_write_time(path)==stamp,"Fixture preserves path, size and timestamp while changing content");
            auto replacement=std::make_shared<ProjectState>(*commands.clusterProject());const auto node=juce::Uuid().toString().toStdString();replacement->identity={ProjectType::cluster,juce::Uuid().toString().toStdString(),juce::Uuid().toString().toStdString(),node,{node}};
            commands.setProjectLifecycleLocked(true);check(commands.installCoordinatedProject(replacement,commands.snapshot().revision).ok(),"Install fresh coordinated generation");wait();audio->render(l.data(),r.data(),0);commands.setProjectLifecycleLocked(false);run(commands,Play{});audio->render(l.data(),r.data(),512);
            check(*std::max_element(l.begin(),l.end())>first*3,"New generation cannot reuse a PCM cache proven only by timestamp and size");
        }
        else if(mode=="transport_after_new")
        {
            Pair p(root,true);p.link();check(p.ma->prepare(48000) && p.wa->prepare(48000),"Prepare both transport callbacks");std::array<float,256> left{},right{};
            p.secondary=[&]{p.ma->render(left.data(),right.data(),256);p.wa->render(left.data(),right.data(),256);};
            const auto ready=[&]{return p.ms.status()["transport"]["state"].toString()=="synchronized" && p.ws.status()["transport"]["state"].toString()=="synchronized";};
            p.wait(ready,"Initial stopped transport acknowledges its sequence domain");run(p.master,Play{});
            p.wait([&]{return p.master.snapshot().playing && p.worker.snapshot().playing && ready();},"Both hosts played the preceding generation");startNew(p);confirmNew(p);
            p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]);},"New stopped generation activated");
            check(!p.master.snapshot().playing && !p.worker.snapshot().playing,"Old scheduled play cannot cross reset");p.link();
            p.wait(ready,"Rebound transport accepts sequence zero after an earlier Play");run(p.master,Play{});
            p.wait([&]{return p.master.snapshot().playing && p.worker.snapshot().playing && ready();},"New generation independently resumes synchronized playback");
        }
        else if(mode=="live_reconnect_after_new")
        {
            Pair p(root,true);p.link();startNew(p);confirmNew(p);
            p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]);},"New cluster generation active");
            p.link();
            const auto local=run(p.master,AddTrack{TrackKind::midi,"Local sustained source"});
            const auto localClip=run(p.master,AddMidiClip{local,{},15360,"Local note"});
            run(p.master,CreateNotes{localClip,{{60,0,15360,75,1}}});
            const auto remote=p.shared(p.worker,TrackKind::midi,"Sustained worker source");
            const auto remoteClip=run(p.worker,AddMidiClip{remote,{},15360,"Worker note"});
            run(p.worker,CreateNotes{remoteClip,{{67,0,15360,100,1}}});
            p.wait([&]{return p.named(p.master,"Sustained worker source")!=0;},"Worker score on master");
            check(p.ms.setPlayback(p.host,ClusterPlaybackMode::live).isEmpty(),"Enable shared live return");
            p.wait([&]{return p.wt().clusterPlayback.mode==ClusterPlaybackMode::live;},"Worker accepts live return");
            check(p.ma->prepare(48000) && p.wa->prepare(48000) && p.ma->waitForGraph(p.master.snapshot().revision),
                "Prepare both transport clocks and master graph");
            std::array<float,256> left{},right{};
            std::array<float,256> workerLeft{},workerRight{};
            const auto block=[&]{p.ma->render(left.data(),right.data(),256);p.wa->render(workerLeft.data(),workerRight.data(),256);};
            const auto pace=[&]{p.cycle(1);block();std::this_thread::sleep_for(std::chrono::milliseconds(6));};
            const auto wait=[&](auto condition,const char* why)
            {c32test::wait([&]{for(int n=0;n<3;++n)pace();return condition();},why,7000);};
            auto& stream=p.ma->clusterStream();
            wait([&]{return stream.state(p.host)==engine::ClusterAudioState::ready;},"Stopped return can prefill");
            check(!stream.playbackReady(p.host),"Stopped prefill is not playback readiness");
            run(p.master,Play{});
            wait([&]{return stream.playbackReady(p.host) && stream.stats().outputPeak>.01;},"Active worker PCM consumed");
            const auto before=p.ma->telemetry().positionTicks;
            const auto epoch=stream.stats().epoch,oldRoute=stream.routeEpoch(p.host);
            const auto drops=stream.stats().underruns;
            p.mw->disconnected(p.workerId);p.ww->disconnected(p.masterId);
            for(int n=0;n<24;++n)pace();
            check(p.master.projectLifecycleLocked() && !p.ma->projectBarrier() && !stream.playbackReady(p.host),
                "Offline project keeps edits gated and clears playback readiness without stopping local audio");
            check(p.ma->isPlaying() && p.ma->telemetry().positionTicks>before && p.ma->telemetry().peakLeft>.01,
                "Master transport and local note continue through the worker outage");
            p.mw->connected(p.workerId,p.ww->capabilities());p.ww->connected(p.masterId,p.mw->capabilities());
            wait([&]{return stream.playbackReady(p.host) && stream.stats().outputPeak>.01;},"Reconnected route is actually consumed while playing");
            check(!p.master.projectLifecycleLocked() && p.ma->telemetry().positionTicks>before &&
                stream.stats().epoch==epoch && stream.routeEpoch(p.host)!=oldRoute &&
                stream.stats().recoveries==1 && stream.stats().underruns==drops,
                "Confirmed new connection has a fresh return epoch while the master timeline stays continuous");
        }
        else if(mode=="live_after_new" || mode=="render_after_new")
        {
            Pair p(root);p.link();startNew(p);confirmNew(p);
            p.wait([&]{return bool(lifecycle(p.ms)["synchronized"]) && bool(lifecycle(p.ws)["synchronized"]);},"New cluster generation active before DSP regression");
            p.link();ProjectSaveSnapshot snapshot;
            check(!p.worker.prepareProjectSave(snapshot).ok(),"An ordinary local save still cannot bypass the common checkpoint protocol");
            check(p.worker.captureProjectForProcessing(snapshot).ok(),"A synchronized cluster can capture its own DSP state");
            p.worker.setProjectLifecycleLocked(true);check(!p.worker.captureProjectForProcessing(snapshot).ok(),"Unresolved generations cannot start DSP capture");p.worker.setProjectLifecycleLocked(false);
            performanceCase(p,mode=="live_after_new"?"performance_live":"performance_render");
        }
        else if(mode.starts_with("open_") || mode.starts_with("close_"))projectOpenCase(mode,root);
        else if(mode.starts_with("save_") && mode!="save_rejected")projectSaveCase(mode,root);
        else lifecycleCase(mode,root);
        std::cout<<"PASS C3.6 "<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
