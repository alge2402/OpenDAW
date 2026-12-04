#pragma once
#include <opendaw/ui/ArrangerView.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/engine/RenderGraph.h>
#include <fstream>

namespace opendaw::ui
{
struct ArrangerClusterTestAccess
{
    static void run34(ArrangerView&,bridge::Bridge&,const juce::String&,const std::filesystem::path&);
    static bool runLan(const std::filesystem::path& planFile)
    {
        using namespace bridge;using namespace bridge::cluster;
        std::filesystem::path output;
        auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
        auto write=[](const std::filesystem::path& path,const Json& data){std::ofstream f(path);f<<encode(data);if(!f)throw std::runtime_error("Write C3.3 LAN evidence");};
        try
        {
            std::ifstream f(planFile);const std::string bytes((std::istreambuf_iterator<char>(f)),{});Json plan;require(bytes.size()<262144 && decode(juce::String::fromUTF8(bytes.c_str()),plan),"Bounded local LAN plan");
            output=std::filesystem::u8path(plan["output"].toString().toStdString());require(output.is_absolute() && !std::filesystem::exists(output),"New isolated C3.3 LAN evidence");std::filesystem::create_directories(output);
            const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());require(profile.is_absolute() && std::filesystem::is_regular_file(profile/"cluster-node-id"),"Copied existing local profile required");
            engine::AudioEngine audio;control::CommandService commands(audio,output/"instruments",output/"samplers");Bridge bridge(commands,profile/"cluster-node-id");
            const bool master=plan["role"].toString()=="master";require(bridge.clusterHostSettings().role==(master?HostRole::master:HostRole::worker),"Preserve existing confirmed role");
            auto& service=bridge.clusterService();
            auto pump=[](){juce::MessageManager::getInstance()->runDispatchLoopUntil(10);};
            auto wait=[&](auto done,const char* why,int seconds=60){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);while(std::chrono::steady_clock::now()<end){pump();if(done())return;}write(output/"failure-status.json",bridge.clusterStatus());throw std::runtime_error(why);};
            wait([&]{return bool(service.status()["initialized"]);},"Existing local identity initializes");
            require(service.pairingCard()["nodeId"].toString()==plan["expectedNodeId"].toString() && service.pairingCard()["sha256"].toString()==plan["expectedFingerprint"].toString(),"Recorded node identity and public pin preserved");
            Configuration config;require(parseConfiguration(plan["configuration"],config),"Existing LAN configuration");config.enabled=true;
            require(service.configure(config),"Start copied existing configuration");wait([&]{return !bool(service.status()["configurationPending"]);},"LAN configuration applied");require(service.status()["configurationError"].toString().isEmpty(),"Existing physical LAN policy valid");
            if(!master)
            {
                bool authenticated{};const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(300);
                while(std::chrono::steady_clock::now()<end && !std::filesystem::exists(output/"stop.json"))
                {pump();const auto rows=bridge.clusterStatus()["nodes"];if(rows.isArray())for(const auto& node:*rows.getArray())authenticated=authenticated || bool(node["online"]);}
                write(output/"worker.json",object({{"authenticated",authenticated},{"network",bridge.clusterStatus()},{"jobs",bridge.clusterJobsStatus()}}));return authenticated;
            }
            wait([&]{const auto choices=ArrangerView::clusterChoices(bridge.clusterStatus());return std::count_if(choices.begin(),choices.end(),[](const auto& c){return c.available;})>=2;},"Both C3.3 workers authenticate and advertise compatible C2 compute");
            ArrangerView view(commands);view.setClusterBridge(&bridge);view.setSize(1280,650);
            auto execute=[&](const control::Command& c){const auto r=commands.execute(c);require(r.ok(),"C3.3 LAN arranger command");view.refresh();return r.id;};
            const auto first=execute(control::AddTrack{model::TrackKind::clusterHost,"Cluster Linux"});const auto second=execute(control::AddTrack{model::TrackKind::clusterHost,"Cluster macOS"});
            require(view.setClusterWorker(first,model::ClusterExecution::worker,plan["firstId"].toString()),"Select paired Linux through arranger handler");
            require(view.setClusterWorker(second,model::ClusterExecution::worker,plan["secondId"].toString()),"Select paired macOS through arranger handler");
            auto sessions=[&]{auto rows=array();const auto nodes=bridge.clusterStatus()["nodes"];if(nodes.isArray())for(const auto& n:*nodes.getArray())rows.append(object({{"nodeId",n["nodeId"]},{"sessionId",n["sessionId"]},{"online",n["online"]},{"authentications",n["authentications"]}}));return encode(rows);};
            const auto before=sessions();
            const auto file=output/"source.wav";std::vector<float> samples(96000);for(std::size_t i=0;i<samples.size();++i)samples[i]=float(.2*std::sin(i*440.0*6.283185307179586/48000));fixtures::wave(file,48000,1,samples);
            const auto hash=contentHash(file,1<<20);std::vector<juce::String> jobs;
            for(const auto host:{first,second})
            {
                const auto track=execute(control::AddTrack{model::TrackKind::audio,"LAN source"});execute(control::ConfigureClusterTrack{track,{},host});
                model::AudioClip clip;clip.name="LAN sine";clip.sourcePath=fixtures::utf8(file);clip.sourceFrames=96000;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=3840;
                const auto id=execute(control::AttachAudioClip{track,clip});jobs.push_back(view.submitClusterAnalysis(id));require(jobs.back().isNotEmpty(),"Arranger submits real remote C2 analysis");
            }
            const auto revision=commands.snapshot().revision;const auto start=std::chrono::steady_clock::now();
            wait([&]{require(sessions()==before,"Both exact TLS sessions remain connected during arranger jobs");for(const auto& id:jobs){const auto row=bridge.clusterJobs().get(id);require(row["state"].toString()!="Failed" && row["state"].toString()!="WorkerLost","Remote analysis must succeed");if(row["state"].toString()!="Completed")return false;}return std::chrono::steady_clock::now()-start>std::chrono::seconds(15);},"Both remote analyses validate without disconnects",90);
            auto results=array();for(const auto& id:jobs){const auto row=bridge.clusterJobs().get(id);require(!bool(row["local"]) && !bridge.clusterJobs().resultFile(id).empty(),"Remote results validated with no local fallback");results.append(row);}
            require(commands.snapshot().revision==revision && contentHash(file,1<<20)==hash,"Jobs preserve project and source");
            control::ProjectSaveSnapshot saved;require(commands.prepareProjectSave(saved).ok() && control::writeProjectFile(output/"arranger.opendaw",*saved.project,saved.nextId).ok(),"Save LAN host assignments");
            model::ProjectState loaded;require(control::readProjectFile(output/"arranger.opendaw",loaded).ok() && loaded==*saved.project,"Reload LAN host assignments");
            juce::FileOutputStream screenshot(juce::File(fixtures::utf8(output/"arranger.png")));juce::PNGImageFormat{}.writeImageToStream(view.createComponentSnapshot(view.getLocalBounds()),screenshot);
            write(output/"accepted.json",object({{"accepted",true},{"network",bridge.clusterStatus()},{"jobs",results},{"exactSessionsPreserved",true},{"projectRoundtrip",true},{"originalUnchanged",true}}));return true;
        }
        catch(const std::exception& e){if(!output.empty() && std::filesystem::is_directory(output))write(output/"failure.json",object({{"accepted",false},{"error",juce::String(e.what())}}));std::cerr<<e.what()<<'\n';return false;}
    }
    static void run(ArrangerView& view,bridge::Bridge& bridge,const juce::String& mode,const std::filesystem::path& root)
    {
        using namespace bridge;using namespace model;using namespace control;
        auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
        auto execute=[&](const Command& command){const auto r=view.commands_.execute(command);require(r.ok(),"Cluster model command accepted");view.refresh();return r.id;};
        auto all=[&]{return view.commands_.tracks(0,128).items;};
        view.setClusterBridge(&bridge);view.setSize(1280,650);
        const auto audio=execute(AddTrack{TrackKind::audio,"Original Audio"});
        const auto midi=execute(AddTrack{TrackKind::midi,"Original MIDI"});
        const auto original=all();
        view.addCluster_.onClick();const auto host=view.selectedTrack_;view.addCluster_.onClick();const auto second=view.selectedTrack_;
        require(host && second && host!=second && all().size()==4,"Independent stable host tracks");
        require(all()[0].id==audio && all()[1].id==midi && all()[0].kind==TrackKind::audio && all()[1].kind==TrackKind::midi,"Original tracks retain identities and kinds");
        if(mode=="button" || mode=="layout")
        {
            for(const auto width:{640,800,1024,1280,1920})
            {
                view.setSize(width,650);
                require(view.addCluster_.isVisible() && view.addCluster_.getX()>view.addMidi_.getRight() && view.trackName_.getX()>view.addCluster_.getRight(),"Audio MIDI Cluster name order at each width");
                require(view.addCluster_.getHeight()==view.addMidi_.getHeight() && view.addCluster_.getY()==view.addMidi_.getY(),"Consistent button height and baseline");
                for(auto* component:{static_cast<juce::Component*>(&view.addCluster_),static_cast<juce::Component*>(&view.trackName_),static_cast<juce::Component*>(&view.arm_)})require(view.getLocalBounds().contains(component->getBounds()),"Toolbar bounds remain visible");
                require(view.addClip_.getBottom()<=view.headerHeight-24,"Wrapped actions avoid IN OUT controls");
                if(mode=="layout")
                {
                    juce::FileOutputStream image(juce::File(fixtures::utf8(root/("arranger-"+std::to_string(width)+".png"))));
                    require(juce::PNGImageFormat{}.writeImageToStream(view.createComponentSnapshot(view.getLocalBounds()),image),"Render arranger layout screenshot");
                }
            }
            return;
        }
        if(mode=="create" || mode=="multiple")return;
        const auto nodeId=juce::Uuid().toString();
        ClusterAssignment assignment;assignment.mode=ClusterExecution::worker;assignment.nodeId=nodeId.toStdString();assignment.displayName="Paired worker";
        execute(ConfigureClusterTrack{host,assignment,{}});execute(ConfigureClusterTrack{second,assignment,{}});
        execute(ConfigureClusterTrack{audio,{},host});
        if(mode=="undo")
        {
            execute(Undo{});require(!all()[0].clusterHostId,"Undo link");execute(Redo{});require(all()[0].clusterHostId==host,"Redo link");
            execute(DeleteTrack{host});require(!all()[0].clusterHostId,"Deleting host unlinks metadata");execute(Undo{});require(all()[0].clusterHostId==host && all()[2].cluster==assignment,"Undo deletion restores assignment");
            execute(RenameTrack{host,"Edited cluster"});execute(Undo{});require(all()[2].name=="Cluster 1","Undo rename");return;
        }
        if(mode=="persist" || mode=="old_project" || mode=="invalid")
        {
            ProjectSaveSnapshot saved;require(view.commands_.prepareProjectSave(saved).ok(),"Snapshot for persistence");
            const auto file=root/"cluster-project.opendaw";require(writeProjectFile(file,*saved.project,saved.nextId).ok(),"Write cluster format");
            ProjectState loaded;require(readProjectFile(file,loaded).ok() && loaded==*saved.project,"Exact project roundtrip");
            std::ifstream f(file);std::string header;std::getline(f,header);require(header=="OPENDAW_PROJECT 26","Conditional migration version 26");
            if(mode=="old_project")
            {
                ProjectState old;old.nextId=2;old.tracks.push_back({1,TrackKind::midi,"Legacy MIDI"});
                require(writeProjectFile(root/"legacy.opendaw",old,old.nextId).ok(),"Legacy write");
                std::ifstream legacy(root/"legacy.opendaw");std::getline(legacy,header);require(header=="OPENDAW_PROJECT 9","Unchanged projects retain old format");
                require(readProjectFile(root/"legacy.opendaw",loaded).ok() && loaded==old,"Older project migrates to empty cluster defaults");
            }
            if(mode=="invalid")
            {
                loaded=*saved.project;loaded.tracks[2].cluster.version=99;require(!validProject(loaded),"Reject unknown assignment version");
                loaded=*saved.project;loaded.tracks[2].cluster.nodeId="192.168.50.21";require(!validProject(loaded),"Reject IP as node identity");
                loaded=*saved.project;loaded.tracks[0].clusterHostId=midi;require(!validProject(loaded),"Reject non-host metadata link");
                const auto revision=view.commands_.snapshot().revision;
                require(!view.commands_.execute(MixerTransaction{{SetSubmixParent{host,audio}}}).ok() && view.commands_.snapshot().revision==revision,"Host cannot silently become routed audio");
            }
            return;
        }
        auto snapshotNode=object({{"nodeId",nodeId},{"name","Peer name"},{"registered",true},{"trusted",true},{"pairingState","Trusted"},{"authorizedRole","worker"},{"authenticatedRole","worker"},{"authenticatedNodeId",nodeId},{"online",true},{"computeCompatible",true},{"freeWorkerSlots",2},{"capabilities",object({{"os","Test OS"}})}});
        auto status=object({{"nodes",juce::var(juce::Array<juce::var>{snapshotNode})}});
        if(mode=="peers" || mode=="trust" || mode=="identity")
        {
            auto choices=view.clusterChoices(status);require(choices.size()==1 && choices[0].nodeId==nodeId && choices[0].label.contains("Test OS") && choices[0].available,"Dynamic trusted peer identity OS role and state");
            snapshotNode.getDynamicObject()->setProperty("name","Renamed");snapshotNode.getDynamicObject()->setProperty("address","192.168.50.99");
            status=object({{"nodes",juce::var(juce::Array<juce::var>{snapshotNode})}});choices=view.clusterChoices(status);require(choices[0].nodeId==nodeId && choices[0].name=="Renamed","Rename and IP changes retain node identity");
            for(const auto* property:{"registered","trusted","online","computeCompatible"})
            {
                auto invalid=snapshotNode.clone();invalid.getDynamicObject()->setProperty(property,false);require(!view.clusterWorkerAvailable(invalid),"Incomplete trust or compute prevents execution");
                auto options=view.clusterChoices(object({{"nodes",juce::var(juce::Array<juce::var>{invalid})}}));if(juce::String(property)=="trusted" || juce::String(property)=="registered")require(options.empty(),"Unknown/untrusted peers excluded");
            }
            auto invalid=snapshotNode.clone();invalid.getDynamicObject()->setProperty("authenticatedNodeId",juce::Uuid().toString());require(!view.clusterWorkerAvailable(invalid),"Authenticated identity must match");
            invalid=snapshotNode.clone();invalid.getDynamicObject()->setProperty("authenticatedRole","master");require(!view.clusterWorkerAvailable(invalid),"Master is not an execution worker");
            return;
        }
        if(mode=="offline" || mode=="same_worker")
        {
            const auto before=bridge.clusterStatus();
            require(view.clusterTrackState(all()[2]).contains("Paired worker"),"Missing worker keeps cached display name");
            require(all()[2].cluster.nodeId==all()[3].cluster.nodeId,"Multiple hosts share worker metadata");
            execute(DeleteTrack{host});require(all()[2].cluster==assignment,"Deleting one host preserves other assignment");
            require(bridge.clusterStatus()["state"]==before["state"] && !bool(bridge.clusterStatus()["enabled"]),"Host edits do not initialize or disconnect networking");return;
        }
        if(mode=="menu")
        {
            view.selectTrack(host);view.showTrackMenu(host);
            require(juce::PopupMenu::dismissAllActiveMenus(),"Right-click host opens actual popup menu");return;
        }
        if(mode=="languages")
        {
            const auto before=all()[2].name;auto& l=l10n::Localization::instance();
            for(const auto* locale:{"de-DE","en-US","fr-FR","es-ES","it-IT","pt-BR","nl-NL","pl-PL"})
            {
                require(l.setLanguage(locale),"Runtime language available");
                require(view.addCluster_.getButtonText()==l.translate("cluster.arranger.add"),"Cluster button switches synchronously");
                for(const auto* key:{"host","selectWorker","automatic","local","connected","offline","unavailable","analysis","jobs","rejected"})require(!l.translate("cluster.arranger."+juce::String(key)).startsWith("cluster.arranger."),"All cluster texts translated");
                require(all()[2].name==before,"Language switch preserves user name");
            }
            return;
        }
        if(mode=="move")
        {
            execute(MixerTransaction{{MoveTrack{host,0}}});require(all()[0].id==host && all()[0].cluster==assignment,"Move preserves host assignment");return;
        }
        if(mode=="stems")
        {
            const auto clip=execute(AddMidiClip{midi,{1,1,0},1920,"Local source"});execute(CreateNotes{clip,{{60,0,480,100,1}}});
            ProjectSaveSnapshot saved;require(view.commands_.prepareProjectSave(saved).ok(),"Stem source snapshot");
            engine::AudioExportOptions options;options.stems=true;options.path=root/"stems";options.encoding=engine::WaveEncoding::float32;
            engine::AudioExportResult exported;{std::jthread task([&]{exported=engine::exportAudio(*saved.project,options,nullptr);});}
            require(exported.ok && exported.files.size()==2,"Cluster metadata does not add stems or invalidate ordinary stem isolation");
            for(const auto& file:exported.files)require(file.find("Cluster")==std::string::npos,"Host metadata excluded from output files");
            require(model::validProject(*saved.project) && saved.project->tracks[2].cluster==assignment,"Stem export preserves host assignment");
            options.path=root/"invalid-host-stem";options.tracks={host};
            {std::jthread task([&]{exported=engine::exportAudio(*saved.project,options,nullptr);});}
            require(!exported.ok && !std::filesystem::exists(options.path),"Explicit host stem rejected without publishing output");return;
        }
        if(mode=="unchanged_audio")
        {
            ProjectSaveSnapshot saved;require(view.commands_.prepareProjectSave(saved).ok(),"Audio snapshot");
            engine::AssetCache cache;const auto graph=engine::buildRenderGraph(*saved.project,1,cache);
            require(bool(graph.graph),"Local render graph accepts host metadata");
            require(all()[0].mixer==original[0].mixer && !all()[0].submixId && !all()[1].submixId,"Local routing unchanged");return;
        }
        if(mode=="analysis" || mode=="parallel" || mode=="stale_result" || mode=="local_alternative")
        {
            const auto file=root/"source.wav";std::vector<float> samples(48000);for(std::size_t i=0;i<samples.size();++i)samples[i]=float(.25*std::sin(i*440.0*6.283185307179586/48000));fixtures::wave(file,48000,1,samples);
            const auto hash=cluster::contentHash(file,1<<20);
            AudioClip clip;clip.name="Source clip";clip.sourcePath=fixtures::utf8(file);clip.sourceFrames=48000;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=1920;
            const auto id=execute(AttachAudioClip{audio,clip});view.selectClip(id);
            if(mode=="local_alternative")
            {
                auto& look=juce::LookAndFeel::getDefaultLookAndFeel();const bool native=look.isUsingNativeAlertWindows();look.setUsingNativeAlertWindows(false);
                require(view.submitClusterAnalysis(id).isEmpty() && bridge.clusterJobsStatus()["jobs"].size()==0,"Unavailable explicit worker cannot silently fall back or queue a local job");
                for(int i=0;i<100 && !juce::Component::getCurrentlyModalComponent();++i)juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
                auto* alert=dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent());require(alert!=nullptr,"Unavailable worker produces visible asynchronous warning");alert->exitModalState(0);
                juce::MessageManager::getInstance()->runDispatchLoopUntil(10);look.setUsingNativeAlertWindows(native);
            }
            // Explicit local alternative is a per-job choice and preserves host identity.
            if(mode!="local_alternative")require(view.setClusterWorker(host,ClusterExecution::automatic),"Automatic selection through real UI handler");
            const auto revision=view.commands_.snapshot().revision;
            const auto job=view.submitClusterAnalysis(id,mode=="local_alternative");require(job.isNotEmpty(),"Existing C2 engine accepts clip job");
            juce::String other;if(mode=="parallel")other=view.submitClusterAnalysis(id);
            auto wait=[&](auto predicate){const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(45);while(std::chrono::steady_clock::now()<deadline){juce::MessageManager::getInstance()->runDispatchLoopUntil(10);if(predicate())return;}throw std::runtime_error("Real C2 clip analysis deadline");};
            wait([&]{const auto state=bridge.clusterJobs().get(job)["state"].toString();return state=="Completed" || state=="Failed";});
            require(bridge.clusterJobs().get(job)["state"].toString()=="Completed" && !bridge.clusterJobs().resultFile(job).empty(),"Real analyzer result passes existing C2 validation");
            require(view.clusterJobLinks_.back().clip==id && view.clusterJobLinks_.back().host==host,"Job linked to correct host and clip IDs");
            if(other.isNotEmpty()){wait([&]{return bridge.clusterJobs().get(other)["state"].toString()=="Completed";});require(other!=job && view.clusterJobLinks_.size()==2,"Concurrent job IDs remain distinct");}
            require(cluster::contentHash(file,1<<20)==hash && view.commands_.snapshot().revision==revision,"Offline analysis preserves original file and project revision");
            if(mode=="local_alternative")require(all()[2].cluster==assignment && bool(bridge.clusterJobs().get(job)["local"]),"Local alternative does not rewrite explicit assignment");
            if(mode=="stale_result")
            {
                execute(SetAudioClip{id,.5,true});require(view.clusterJobText(view.clusterJobLinks_[0],true).contains(l10n::Localization::instance().translate("cluster.arranger.staleResult")),"Changed clip keeps historical result without misapplication");
                execute(NewProject{});require(view.clusterJobLinks_.empty(),"New project clears session-bound associations");
            }
            return;
        }
        throw std::runtime_error("Unknown C3.3 case");
    }
};
}
