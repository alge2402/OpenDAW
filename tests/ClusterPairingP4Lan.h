#pragma once
// Native GUI import/export and TLS persistence on three physical hosts. Only
// explicitly authorized, isolated QA plans may drive security confirmations.
namespace opendaw::ui
{
inline bool ClusterSettingsTestAccess::p4Lan(const std::filesystem::path& planFile)
{
    using namespace bridge;using namespace bridge::cluster;
    std::filesystem::path output;
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    auto read=[&](const std::filesystem::path& f){require(std::filesystem::file_size(f)<262144,"Bounded public plan");Json v;std::ifstream s(f);const std::string t((std::istreambuf_iterator<char>(s)),{});require(decode(juce::String::fromUTF8(t.c_str()),v),"Valid QA JSON");return v;};
    auto write=[&](const std::string& name,const Json& v){std::ofstream s(output/name);s<<encode(v);require(bool(s),"Write sanitized QA evidence");};
    try
    {
        const auto plan=read(planFile);require(plan["authorized"].isBool()&&bool(plan["authorized"]),"Explicit disposable QA authorization");
        output=std::filesystem::u8path(plan["output"].toString().toStdString());const auto profile=std::filesystem::u8path(plan["profile"].toString().toStdString());
        require(output.is_absolute()&&profile.is_absolute()&&!std::filesystem::exists(output),"New isolated evidence directory");std::filesystem::create_directories(output);std::filesystem::create_directories(profile);
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio,output/"instruments",output/"samplers");Bridge bridge(commands,profile/"cluster-node-id");
        struct Shutdown {Bridge& b;~Shutdown(){b.shutdown();}} shutdown{bridge};
        const bool master=plan["role"].toString()=="master";auto settings=bridge.clusterHostSettings();settings.role=master?HostRole::master:HostRole::worker;
        require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Confirmed isolated host role");auto& service=bridge.clusterService();
        auto pump=[](){juce::MessageManager::getInstance()->runDispatchLoopUntil(5);std::this_thread::sleep_for(std::chrono::milliseconds(5));};
        auto wait=[&](auto done,const char* why){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(60);do{pump();if(done())return;}while(std::chrono::steady_clock::now()<end);write("failure-status.json",service.status());throw std::runtime_error(why);};
        wait([&]{return bool(service.status()["initialized"]);},"Initialize QA identity");ClusterSettings panel(bridge);panel.setVisible(true);wait([&]{return panel.initialized_;},"Pairing form initialized");
        const auto ownAddress=plan["address"].toString();bool selected{};for(std::size_t i=0;i<panel.interfaces_.size();++i)if(panel.interfaces_[i].address==ownAddress){panel.interface_.setSelectedId(int(i+1),juce::dontSendNotification);selected=true;}
        require(selected,"Exact physical local interface selected");Json own;require(decode(panel.publicPairingJson(),own)&&own["address"].toString()==ownAddress,"GUI export includes actual selected physical IP before Apply");write("public-card.json",own);
        if(plan["command"].toString()=="prepare"){write("result.json",object({{"passed",true},{"manualAcceptance",false}}));return true;}
        require(own["sha256"].toString()==plan["expectedFingerprint"].toString(),"Unchanged independently recorded local identity");
        auto settle=[&]{wait([&]{return !bool(service.status()["configurationPending"]);},"Configuration committed");require(service.status()["configurationError"].toString().isEmpty(),"Physical configuration valid");panel.timerCallback();};
        const auto peers=plan["peers"];require(peers.isArray()&&peers.size()==(master?2:1),"Explicit pair of real LAN workers");
        if(plan["command"].toString()=="run")
        {
            require(service.configuration().peers.empty(),"First pairing run uses a fresh QA profile");
            juce::LookAndFeel::getDefaultLookAndFeel().setUsingNativeAlertWindows(false);
            for(const auto& entry:*peers.getArray())
            {
                const auto card=read(std::filesystem::u8path(entry["cardFile"].toString().toStdString()));const auto saved=encode(configurationJson(service.configuration()));
                const juce::File file(entry["cardFile"].toString());require(panel.importPairingFile(file),"Import actual other-host GUI export from JSON file");
                require(panel.address_.getText()==card["address"].toString()&&panel.subnets_.getText().contains(card["address"].toString()+"/32"),"Automatic remote IP and exact CIDR");
                require(panel.remoteFingerprint_.getText()==entry["fingerprint"].toString()&&panel.fingerprint_.getText().isEmpty()&&!panel.independent_.getToggleState(),"Computed certificate hash displayed without trust");
                require(encode(configurationJson(service.configuration()))==saved,"Import preserves every existing trusted peer and network configuration");
                require(panel.importPairing(encode(card)),"Pasted public JSON uses the same automatic fields");
                require(panel.interfaces_[std::size_t(panel.interface_.getSelectedId()-1)].address==ownAddress,"Suggestion never binds the remote interface");
                panel.independent_.setToggleState(true,juce::dontSendNotification);panel.add();require(!juce::Component::getCurrentlyModalComponent(),"Imported hash cannot substitute independent pin entry");
                panel.enabled_.setToggleState(false,juce::dontSendNotification);panel.reviewed_.setToggleState(true,juce::dontSendNotification);panel.port_.setText(plan["port"].toString(),false);panel.apply();settle();
                const auto priorCount=service.configuration().peers.size();panel.fingerprint_.setText(entry["fingerprint"].toString(),false);panel.invalidatePairing();panel.independent_.setToggleState(true,juce::dontSendNotification);panel.add();
                wait([&]{return juce::Component::getCurrentlyModalComponent()!=nullptr;},"Explicit identity confirmation opens");auto* dialog=dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent());const auto action=l10n::Localization::instance().translate("cluster.pairing.trustAction");require(dialog&&dialog->getButton(action),"Actual local confirmation dialog");dialog->getButton(action)->triggerClick();wait([&]{return juce::Component::getCurrentlyModalComponent()==nullptr;},"Confirmation completes");wait([&]{return service.configuration().peers.size()==priorCount+1;},"Confirmed peer persisted");settle();
            }
        }
        else require(plan["command"].toString()=="resume","Only prepare/run/resume plans are supported");
        auto configuration=service.configuration();require(configuration.peers.size()==std::size_t(peers.size()),"All exact trusted records persisted");
        for(const auto& entry:*peers.getArray())
        {
            const auto card=read(std::filesystem::u8path(entry["cardFile"].toString().toStdString()));
            const auto found=std::find_if(configuration.peers.begin(),configuration.peers.end(),[&](const auto& p){return p.id==card["nodeId"].toString()&&p.address==card["address"].toString()&&p.fingerprint==entry["fingerprint"].toString()&&p.certificate==card["certificate"].toString();});
            require(found!=configuration.peers.end(),"Restart preserves exact identity, certificate, IP and independent pin");
            require(std::find(configuration.allowedSubnets.begin(),configuration.allowedSubnets.end(),found->address+"/32")!=configuration.allowedSubnets.end(),"Exact CIDR persists");
        }
        configuration.enabled=true;configuration.lanReviewed=true;for(auto& peer:configuration.peers)peer.enabled=true;require(service.configure(configuration),"Explicit QA local network/connection approval");settle();
        auto online=[&]{const auto rows=service.status()["nodes"];if(rows.size()!=peers.size())return false;for(const auto& n:*rows.getArray())if(!bool(n["online"]))return false;return true;};
        wait(online,"Both directions mutually authenticate over the physical LAN");write("connected.json",service.status());
        if(master)
        {
            for(const auto& peer:service.configuration().peers)
            {
                juce::String previous;const auto nodes=service.status()["nodes"];for(const auto& n:*nodes.getArray())if(n["nodeId"].toString()==peer.id)previous=n["sessionId"].toString();
                require(previous.isNotEmpty()&&service.reconnect(peer.id),"Explicit independent reconnect");
                wait([&]{const auto rows=service.status()["nodes"];for(const auto& n:*rows.getArray())if(n["nodeId"].toString()==peer.id&&bool(n["online"])&&n["sessionId"].toString()!=previous)return true;return false;},"Fresh TLS session with same persisted trust");
            }
            require(online(),"Both workers online after reconnects");write("result.json",object({{"passed",true},{"manualAcceptance",false},{"peers",peers.size()},{"phase",plan["command"]},{"reconnect",true}}));
        }
        else
        {
            write("ready.json",object({{"passed",true}}));const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(180);while(!std::filesystem::exists(output/"stop.json")&&std::chrono::steady_clock::now()<end)pump();require(std::filesystem::exists(output/"stop.json"),"Controlled worker stop");write("result.json",object({{"passed",true},{"manualAcceptance",false},{"phase",plan["command"]}}));
        }
        write("final-configuration.json",configurationJson(service.configuration()));return true;
    }
    catch(const std::exception& e){if(!output.empty()&&std::filesystem::is_directory(output))write("failure.json",object({{"passed",false},{"error",juce::String(e.what())}}));std::cerr<<e.what()<<'\n';return false;}
}
}
