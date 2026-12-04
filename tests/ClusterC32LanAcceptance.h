#pragma once
namespace opendaw::c32acceptance {
using namespace bridge;using namespace bridge::cluster;
inline bool run(const std::filesystem::path& planFile)
{
    std::filesystem::path output;bool ownsOutput{};
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    auto write=[](const std::filesystem::path& file,const Json& data){std::ofstream stream(file);stream<<encode(data);if(!stream)throw std::runtime_error("Write bounded LAN evidence");};
    auto read=[&](const std::filesystem::path& path){Json value;require(std::filesystem::file_size(path)<=262144,"Bounded LAN plan/card");std::ifstream stream(path);const std::string bytes((std::istreambuf_iterator<char>(stream)),{});require(decode(juce::String::fromUTF8(bytes.c_str()),value),"Valid local LAN JSON");return value;};
    try
    {
        const auto plan=read(planFile);output=std::filesystem::u8path(plan["output"].toString().toStdString());require(output.is_absolute()&&!std::filesystem::exists(output),"New isolated LAN output required");std::filesystem::create_directories(output);ownsOutput=true;
        const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());require(profile.is_absolute()&&std::filesystem::is_regular_file(profile/"cluster-node-id"),"Existing copied local node identity required");
        const bool master=plan["role"].toString()=="master";
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio,output/"instruments",output/"samplers");Bridge bridge(commands,profile/"cluster-node-id");
        const auto projectRevision=commands.snapshot().revision;
        auto settings=bridge.clusterHostSettings();settings.role=master?HostRole::master:HostRole::worker;require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Explicit local isolated test role");
        auto& service=bridge.clusterService();auto pump=[](){juce::MessageManager::getInstance()->runDispatchLoopUntil(5);std::this_thread::sleep_for(std::chrono::milliseconds(5));};
        auto wait=[&](auto done,const char* why,int seconds=30){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);do{pump();if(done())return;}while(std::chrono::steady_clock::now()<end);write(output/"failure-status.json",bridge.clusterStatus());throw std::runtime_error(why);};
        wait([&]{return bool(service.status()["initialized"]);},"Existing identity initializes");const auto own=service.pairingCard();
        require(own["nodeId"].toString()==plan["expectedNodeId"].toString()&&own["sha256"].toString()==plan["expectedFingerprint"].toString(),"Active identity equals independently recorded pre-test public pin");write(output/"public-card.json",own);
        Configuration configuration;require(parseConfiguration(plan["configuration"],configuration),"Parse existing bounded peer configuration");configuration.enabled=true;for(auto& peer:configuration.peers)peer.enabled=true;
        require(service.configure(configuration),"Queue validated initial LAN configuration");wait([&]{return !bool(service.status()["configurationPending"]);},"Initial LAN configuration finishes");require(service.status()["configurationError"].toString().isEmpty(),"Initial LAN configuration valid");
        auto node=[&](const juce::String& id){const auto rows=service.status()["nodes"];if(rows.isArray())for(const auto& row:*rows.getArray())if(row["nodeId"].toString()==id)return row;return Json{};};
        auto trace=array();auto sample=[&]{trace.append(object({{"utcMs",id(std::uint64_t(juce::Time::getCurrentTime().toMilliseconds()))},{"network",bridge.clusterStatus()},{"offline",bridge.clusterJobsStatus()}}));require(trace.size()<=360,"Bounded LAN trace");write(output/"latest.json",trace[trace.size()-1]);};
        if(!master)
        {
            const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(300);auto next=std::chrono::steady_clock::now();bool authenticated{};
            while(std::chrono::steady_clock::now()<end&&!std::filesystem::exists(output/"stop.json"))
            {pump();if(std::chrono::steady_clock::now()>=next){sample();next+=std::chrono::seconds(1);const auto rows=service.status()["nodes"];if(rows.isArray()&&rows.size())authenticated=authenticated||bool(rows[0]["online"]);}}
            write(output/"trace.json",trace);write(output/"worker-finished.json",object({{"authenticated",authenticated},{"nodeId",bridge.localNodeId()},{"jobs",bridge.clusterJobsStatus()}}));bridge.shutdown();return authenticated;
        }
        const auto firstId=plan["firstId"].toString(),secondId=plan["secondId"].toString();
        wait([&]{return bool(node(firstId)["online"])&&bridge.clusterJobsStatus()["workers"].size()==1;},"First worker authenticates and advertises compute",60);
        const auto firstSession=node(firstId)["sessionId"].toString(),firstAuthentications=node(firstId)["authentications"].toString(),listener=service.status()["listenerGeneration"].toString();
        bool monitorFirst=true,monitorSecond=false;juce::String secondSession;
        auto preserve=[&]{require(bool(service.status()["listening"])&&service.status()["listenerGeneration"].toString()==listener,"Master listener never restarted");if(monitorFirst)require(bool(node(firstId)["online"])&&node(firstId)["sessionId"].toString()==firstSession&&node(firstId)["authentications"].toString()==firstAuthentications,"First worker TLS session interrupted by unrelated peer edit/outage");if(monitorSecond)require(bool(node(secondId)["online"])&&node(secondId)["sessionId"].toString()==secondSession,"Second worker interrupted by first worker outage");};
        auto monitoredWait=[&](auto done,const char* why,int seconds=60){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);auto next=std::chrono::steady_clock::now();do{pump();preserve();if(std::chrono::steady_clock::now()>=next){sample();next+=std::chrono::seconds(1);}if(done())return;}while(std::chrono::steady_clock::now()<end);throw std::runtime_error(why);};
        auto analysis=[&](const juce::String& worker,bool longJob)
        {
            const auto file=output/(longJob?"long-analysis.wav":"parallel-analysis.wav");if(!std::filesystem::exists(file)){std::vector<float> data(48000*(longJob?120:2));for(std::size_t n=0;n<data.size();++n)data[n]=float(.1*std::sin(double(n)*6.283185307179586*997/48000));fixtures::wave(file,48000,1,data);}
            JobRequest request;request.type="analysis";request.worker=worker;request.inputs={file};request.parameters=object({{"pitch",longJob}});request.projectRevision=projectRevision;return bridge.clusterJobs().submit(request);
        };
        std::vector<juce::String> jobs;const auto firstJob=analysis(firstId,true);require(firstJob.isNotEmpty(),"Start first real Linux analysis job");jobs.push_back(firstJob);
        monitoredWait([&]{return bridge.clusterJobs().get(firstJob)["state"].toString()=="Running";},"First remote analysis reaches Running",120);
        ui::ClusterSettings panel(bridge);panel.setVisible(true);juce::LookAndFeel::getDefaultLookAndFeel().setUsingNativeAlertWindows(false);
        auto confirm=[&](const char* key){wait([&]{return juce::Component::getCurrentlyModalComponent()!=nullptr;},"Local confirmation opens");auto* dialog=dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent());const auto button=ui::l10n::Localization::instance().translate(key);require(dialog&&dialog->getButton(button),"Expected local confirmation action");dialog->getButton(button)->triggerClick();wait([&]{return juce::Component::getCurrentlyModalComponent()==nullptr;},"Local confirmation closes");};
        const auto secondCard=read(std::filesystem::u8path(plan["secondCardFile"].toString().toStdString()));Peer parsed;juce::String issue;require(parseCard(secondCard,Role::worker,parsed,issue)&&parsed.id==secondId&&parsed.fingerprint==plan["secondFingerprint"].toString(),"Second live public card matches independently recorded node and pin");
        ui::ClusterSettingsTestAccess::pair(panel,secondCard,plan["secondAddress"].toString());confirm("cluster.pairing.trustAction");
        monitoredWait([&]{return service.configuration().peers.size()==2;},"Second peer trusted through actual GUI");
        require(bridge.clusterJobs().get(firstJob)["state"].toString()=="Running","First Linux job must still be active when second trust record commits");
        const auto registered=node(secondId);require(!bool(registered["connectionEnabled"])&&!bool(registered["allowlistAllowed"]),"Trust does not enable or implicitly allow the second worker");
        ui::ClusterSettingsTestAccess::selectId(panel,secondId);ui::ClusterSettingsTestAccess::allow(panel);confirm("cluster.multi.allowAction");
        monitoredWait([&]{return bool(node(secondId)["allowlistAllowed"]);},"Confirmed exact second-worker allowlist entry commits");
        ui::ClusterSettingsTestAccess::selectedAction(panel,1);
        monitoredWait([&]{return bool(node(secondId)["online"])&&bridge.clusterJobsStatus()["workers"].size()==2;},"Both workers authenticate with independent compute capabilities");
        jobs.push_back(analysis(firstId,false));jobs.push_back(analysis(secondId,false));for(const auto& job:jobs)require(job.isNotEmpty(),"Independent remote job IDs");
        const auto dualStart=std::chrono::steady_clock::now();std::uint64_t firstBeat{},secondBeat{};unsignedId(node(firstId)["lastHeartbeatUtcMs"],firstBeat);unsignedId(node(secondId)["lastHeartbeatUtcMs"],secondBeat);
        monitoredWait([&]{for(const auto& job:jobs)if(bridge.clusterJobs().get(job)["state"].toString()!="Completed")return false;return std::chrono::steady_clock::now()-dualStart>=std::chrono::seconds(65);},"Both workers sustain heartbeats and return validated results",180);
        std::uint64_t firstLast{},secondLast{};unsignedId(node(firstId)["lastHeartbeatUtcMs"],firstLast);unsignedId(node(secondId)["lastHeartbeatUtcMs"],secondLast);require(firstLast-firstBeat>=45000&&secondLast-secondBeat>=45000,"Each worker advances its own heartbeat for at least 45 seconds");
        secondSession=node(secondId)["sessionId"].toString();ui::ClusterSettingsTestAccess::selectId(panel,secondId);ui::ClusterSettingsTestAccess::selectedAction(panel,2);monitoredWait([&]{return !bool(node(secondId)["online"]);},"Disconnect only macOS");
        ui::ClusterSettingsTestAccess::selectedAction(panel,1);monitoredWait([&]{return bool(node(secondId)["online"])&&node(secondId)["sessionId"].toString()!=secondSession;},"macOS reconnects with fresh TLS while Linux session survives");
        secondSession=node(secondId)["sessionId"].toString();monitorFirst=false;monitorSecond=true;ui::ClusterSettingsTestAccess::selectId(panel,firstId);ui::ClusterSettingsTestAccess::selectedAction(panel,2);monitoredWait([&]{return !bool(node(firstId)["online"]);},"Disconnect only Linux");
        ui::ClusterSettingsTestAccess::selectedAction(panel,1);monitoredWait([&]{return bool(node(firstId)["online"])&&node(firstId)["sessionId"].toString()!=firstSession;},"Linux reconnects with fresh TLS while macOS session survives");
        auto results=array();for(const auto& job:jobs){const auto row=bridge.clusterJobs().get(job);require(row["state"].toString()=="Completed"&&!bool(row["local"])&&row["controllerId"].toString()==bridge.localNodeId(),"Remote result validated without local fallback");results.append(row);}
        require(commands.snapshot().revision==projectRevision,"All configuration, pairing, jobs and reconnects preserve project revision");require(service.pairingCard()["sha256"].toString()==plan["expectedFingerprint"].toString(),"Master identity preserved");sample();write(output/"trace.json",trace);write(output/"jobs.json",results);
        write(output/"accepted.json",object({{"accepted",true},{"firstSessionPreservedDuringAdd",true},{"firstJobActiveAtPeerCommit",true},{"listenerPreserved",true},{"bothWorkersAuthenticated",true},{"independentReconnects",true},{"firstHeartbeatSpanMs",id(firstLast-firstBeat)},{"secondHeartbeatSpanMs",id(secondLast-secondBeat)},{"remoteJobs",int(jobs.size())},{"projectRevisionUnchanged",true},{"identityUnchanged",true}}));bridge.shutdown();return true;
    }
    catch(const std::exception& e){if(ownsOutput)write(output/"failure.json",object({{"accepted",false},{"error",juce::String(e.what())}}));std::cerr<<e.what()<<'\n';return false;}
}
}
