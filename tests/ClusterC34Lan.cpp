// Explicitly invoked real-LAN fixture. Uses only new disposable QA profiles.
// Shipping physical-interface validation, TLS, roles, Jobs and sync are unchanged.
#include <opendaw/bridge/Bridge.h>
#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/control/ProjectFile.h>
#include "WaveFixtures.h"
#include <fstream>
#include <iostream>
#include <thread>

using namespace opendaw;using namespace bridge;using namespace bridge::cluster;
namespace
{
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
Json readPlan(const std::filesystem::path& path)
{
    require(std::filesystem::file_size(path)<262144,"Bounded local QA plan");std::ifstream input(path);const std::string bytes((std::istreambuf_iterator<char>(input)),{});Json value;
    require(juce::JSON::parse(juce::String::fromUTF8(bytes.c_str()),value).wasOk() && value.isObject(),"Local QA plan object");return value;
}
void write(const std::filesystem::path& path,const Json& value){std::ofstream output(path);output<<juce::JSON::toString(value,true,17);require(bool(output),"Write real-LAN evidence");}
model::ObjectId execute(control::CommandService& commands,const control::Command& command){const auto r=commands.execute(command);require(r.ok(),control::errorMessage(r.error));return r.id;}
Json node(Bridge& b,const juce::String& id){const auto rows=b.clusterStatus()["nodes"];if(rows.isArray())for(const auto& r:*rows.getArray())if(r["nodeId"].toString()==id)return r;return {};}
}
int main(int argc,char** argv)
{
    std::filesystem::path output;
    try
    {
        require(argc==3,"prepare/run and local plan required");const auto plan=readPlan(std::filesystem::u8path(argv[2]));
        const bool master=plan["role"].toString()=="master";
        output=std::filesystem::u8path(plan["output"].toString().toStdString());const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());
        require(output.is_absolute() && profile.is_absolute(),"Absolute isolated QA paths");std::filesystem::create_directories(output);std::filesystem::create_directories(profile);
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio);Bridge bridge(commands,profile/"cluster-node-id");
        auto settings=bridge.clusterHostSettings();settings.role=master?HostRole::master:HostRole::worker;
        require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Explicit fixture role");auto& service=bridge.clusterService();
        auto pump=[&]{bridge.pump();std::this_thread::sleep_for(std::chrono::milliseconds(5));};
        auto wait=[&](auto done,const char* why,int seconds=30){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);do{pump();if(done())return;}while(std::chrono::steady_clock::now()<end);write(output/"failure-network.json",bridge.clusterStatus());write(output/"failure-sync.json",bridge.clusterMasterSyncStatus());throw std::runtime_error(why);};
        wait([&]{return bool(service.status()["initialized"]);},"Local disposable TLS identity initializes");
        if(std::string(argv[1])=="prepare")
        {
            auto interfaces=array();for(const auto& i:lanInterfaces())interfaces.append(object({{"name",i.name},{"address",i.address},{"prefix",int(i.prefix)}}));
            write(output/"public.json",object({{"card",service.pairingCard()},{"interfaces",interfaces},{"identity",bridge.localNodeId()}}));bridge.shutdown();std::cout<<"Prepared disposable C3.4 LAN identity\n";return 0;
        }
        require(std::string(argv[1])=="run" && bool(plan["authorized"]),"Explicitly authorized private run required");
        require(service.pairingCard()["sha256"].toString()==plan["expectedFingerprint"].toString(),"Independent QA fingerprint matches locally generated identity");
        Configuration config;require(parseConfiguration(plan["configuration"],config) && config.enabled && config.lanReviewed,"Reviewed physical LAN configuration parses");
        require(service.configure(config),"Queue isolated physical LAN configuration");wait([&]{return !bool(service.status()["configurationPending"]);},"Physical LAN configuration finishes");
        require(service.status()["configurationError"].toString().isEmpty(),"Physical LAN interface, pins and route validated");
        auto& sync=bridge.clusterMasterSync();
        if(!master)
        {
            const auto unrelated=execute(commands,control::AddTrack{model::TrackKind::audio,"Unrelated QA track"});
            execute(commands,control::SetTrackMixerParameter{unrelated,model::MixerParameter::volume,.9});
            const auto selectedBus=execute(commands,control::AddTrack{model::TrackKind::submix,"Selected QA submix"});
            int stage{};bool changedOffline{};model::ObjectId bus{};double lastProgress{};const auto peer=config.peers.at(0).id;
            const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(180);
            while(std::chrono::steady_clock::now()<end && !std::filesystem::exists(output/"stop.json"))
            {
                pump();const auto local=commands.tracks().items;const auto unchanged=std::find_if(local.begin(),local.end(),[&](const auto& t){return t.id==unrelated;});require(unchanged!=local.end() && unchanged->mixer.volume==.9,"Unrelated local track remains unchanged");const auto status=sync.status();
                if(!stage && status["offers"].size())
                {
                    require(commands.snapshot().trackCount==2,"Offer never creates or changes local tracks");
                    require(sync.accept(status["offers"][0]["id"].toString(),selectedBus,status["offers"][0]["generation"].toString()).isEmpty(),"Scripted explicit local acceptance in disposable worker profile");
                    bus=selectedBus;require(commands.clusterMasterTrack(bus)->clusterMaster.masterTrack!=bus,"Different host and worker local IDs use the shared binding");stage=1;
                }
                if(bus)
                {
                    const auto track=*commands.clusterMasterTrack(bus);
                    if(stage==1 && track.mixer.volume==.5 && track.mixer.pan==-.625 && track.mixer.mute && track.automation[0].points.size()==1)
                    {
                        execute(commands,control::SetTrackMixerParameter{bus,model::MixerParameter::volume,.25});
                        execute(commands,control::SetTrackMixerParameter{bus,model::MixerParameter::pan,.375});
                        execute(commands,control::SetTrackMixerParameter{bus,model::MixerParameter::mute,0});
                        execute(commands,control::MixerTransaction{{control::EditAutomationPoint{bus,model::AutomationTarget::volume,track.automation[0].points[0].id,18*3840,.7}}});stage=2;
                    }
                    else if(stage==2 && track.automation[0].points.size()==2)
                    {
                        execute(commands,control::MixerTransaction{{control::DeleteAutomationPoint{bus,model::AutomationTarget::volume,track.automation[0].points[0].id}}});
                        execute(commands,control::SetTrackMixerParameter{bus,model::MixerParameter::volume,.375});stage=3;
                    }
                    const bool editOffline=!plan.hasProperty("offlineEditOnReconnect") || bool(plan["offlineEditOnReconnect"]);
                    if(stage>=3 && editOffline && !bool(node(bridge,peer)["online"]) && !changedOffline)
                    {execute(commands,control::SetTrackMixerParameter{bus,model::MixerParameter::volume,.4375});changedOffline=true;}
                    const auto now=juce::Time::getMillisecondCounterHiRes();
                    if(stage>=3 && now-lastProgress>=250)
                    {
                        lastProgress=now;
                        execute(commands,control::SaveProject{output/"worker.opendaw"});
                        write(output/"worker-progress.json",object({{"stage",stage},{"offlineEdit",changedOffline},{"track",id(bus)},{"volume",commands.clusterMasterTrack(bus)->mixer.volume},{"sync",sync.status()},{"network",bridge.clusterStatus()}}));
                    }
                }
            }
            write(output/"worker-result.json",object({{"accepted",stage==3},{"offlineEdit",changedOffline},{"trackCount",int(commands.snapshot().trackCount)},{"sync",sync.status()}}));bridge.shutdown();return stage==3?0:1;
        }
        require(config.peers.size()==2,"Exactly two physical workers in A acceptance");
        wait([&]{return bool(node(bridge,config.peers[0].id)["online"]) && bool(node(bridge,config.peers[1].id)["online"]) && bridge.clusterJobsStatus()["workers"].size()==2 && bool(node(bridge,config.peers[0].id)["computeCompatible"]) && bool(node(bridge,config.peers[1].id)["computeCompatible"]) && bool(node(bridge,config.peers[0].id)["masterSyncReady"]) && bool(node(bridge,config.peers[1].id)["masterSyncReady"]);},"Both physical workers authenticate and advertise compute",60);
        const auto start=std::chrono::steady_clock::now();std::vector<model::ObjectId> hosts;std::vector<juce::String> sessions;
        for(const auto& peer:config.peers)
        {
            sessions.push_back(node(bridge,peer.id)["sessionId"].toString());const auto host=execute(commands,control::AddTrack{model::TrackKind::clusterHost,"Cluster - "+peer.name.toStdString()});hosts.push_back(host);
            model::ClusterAssignment assignment;assignment.mode=model::ClusterExecution::worker;assignment.nodeId=peer.id.toStdString();assignment.displayName=peer.name.toStdString();
            execute(commands,control::ConfigureClusterTrack{host,assignment,{}});
            execute(commands,control::SetTrackMixerParameter{host,model::MixerParameter::volume,.5});
            execute(commands,control::SetTrackMixerParameter{host,model::MixerParameter::pan,-.625});
            execute(commands,control::SetTrackMixerParameter{host,model::MixerParameter::mute,1});
            execute(commands,control::MixerTransaction{{control::AddAutomationPoint{host,model::AutomationTarget::volume,12*3840,.4}}});require(sync.offer(host).isEmpty(),"Offer actual paired worker channel");
        }
        wait([&]{for(auto host:hosts){const auto t=commands.clusterMasterTrack(host);if(t->mixer.volume!=.25 || t->mixer.pan!=.375 || t->mixer.mute || t->automation[0].points.size()!=1 || t->automation[0].points[0].tick!=18*3840)return false;}return true;},"Master gain and automation arrive; worker changes return identically",60);
        for(auto host:hosts)execute(commands,control::MixerTransaction{{control::AddAutomationPoint{host,model::AutomationTarget::volume,24*3840,.2}}});
        wait([&]{for(auto host:hosts){const auto t=commands.clusterMasterTrack(host);if(t->mixer.volume!=.375 || t->automation[0].points.size()!=1 || t->automation[0].points[0].tick!=24*3840)return false;}return true;},"Worker point deletion and second gain return",60);
        require(service.reconnect(config.peers[0].id),"Explicit isolated reconnect of first worker");
        wait([&]{return bool(node(bridge,config.peers[0].id)["online"]) && node(bridge,config.peers[0].id)["sessionId"].toString()!=sessions[0] && commands.clusterMasterTrack(hosts[0])->mixer.volume==.4375;},"Real reconnect replays offline edit",60);
        require(node(bridge,config.peers[1].id)["sessionId"].toString()==sessions[1] && commands.clusterMasterTrack(hosts[1])->mixer.volume==.375,"Second TLS session and host gain remain independent");
        wait([&]{const auto rows=bridge.clusterJobsStatus()["workers"];for(const auto& peer:config.peers){bool found{};if(rows.isArray())for(const auto& row:*rows.getArray())found|=row["nodeId"].toString()==peer.id && bool(row["capabilities"]["worker"]);if(!found)return false;}return true;},"C2 coordinator observes the reauthenticated peers");
        std::vector<juce::String> jobs;const auto wave=output/"analysis.wav";fixtures::wave(wave,48000,1,std::vector<float>(48000,.1f));
        for(const auto& peer:config.peers){JobRequest request;request.type="analysis";request.worker=peer.id;request.inputs={wave};request.parameters=object({{"pitch",false}});request.projectRevision=commands.snapshot().revision;jobs.push_back(bridge.clusterJobs().submit(std::move(request)));require(jobs.back().isNotEmpty(),"Parallel existing C2 analysis submitted");}
        wait([&]{for(const auto& job:jobs)if(bridge.clusterJobs().get(job)["state"].toString()!="Completed")return false;return true;},"Both existing C2 jobs validate alongside shared parameters",60);
        for(std::size_t i=0;i<jobs.size();++i)
        {
            const auto row=bridge.clusterJobs().get(jobs[i]);bool ran{};const auto history=row["history"];
            if(history.isArray())for(const auto& state:*history.getArray())ran|=state.toString()=="Running";
            require(!bool(row["local"]) && row["workerId"].toString()==config.peers[i].id && ran,"Each result ran on its explicitly assigned physical worker");
        }
        wait([&]{return std::chrono::steady_clock::now()-start>=std::chrono::seconds(45);},"Sustained independent physical heartbeats",60);
        wait([&]{for(auto host:hosts)if(sync.channelState(host)!="synchronized")return false;return true;},"Both physical workers confirm the current sequence");
        execute(commands,control::SaveProject{output/"master.opendaw"});model::ProjectState restored;require(control::readProjectFile(output/"master.opendaw",restored).ok() && restored.tracks.size()==2,"Coupled project loads offline with both identities");
        write(output/"result.json",object({{"accepted",true},{"passed",true},{"panMuteBothDirections",true},{"differentLocalTrackIds",true},{"workerConfirmedSequences",true},{"masterToWorkerGain",true},{"workerToMasterGain",true},{"automationBothDirections",true},{"pointDeletion",true},{"reconnectOfflineEdit",true},{"secondSessionPreserved",true},{"parallelC2Jobs",2},{"sustainedSeconds",45},{"manualUiAcceptance",false},{"networkAudio",false},{"sync",sync.status()},{"network",bridge.clusterStatus()},{"jobs",bridge.clusterJobsStatus()}}));
        bridge.shutdown();std::cout<<"C3.4 real three-host LAN PASS\n";return 0;
    }
    catch(const std::exception& e){if(!output.empty() && std::filesystem::exists(output))write(output/"failure.json",object({{"accepted",false},{"error",juce::String(e.what())}}));std::cerr<<e.what()<<'\n';return 1;}
}
