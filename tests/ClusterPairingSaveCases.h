// Public-export GUI cases, including the optional validated OS/LAN metadata.
namespace opendaw::ui
{
void ClusterSettingsTestAccess::savePairingCase(ClusterSettings& p,bridge::Bridge& bridge,const juce::String& mode,const std::filesystem::path& root)
{
    using namespace bridge;using namespace bridge::cluster;
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    auto pump=[&](auto done){for(int n=0;n<1000;++n){juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(done())return;}throw std::runtime_error("Pairing save GUI deadline");};
    const auto before=bridge.clusterService().pairingCard();const auto node=bridge.localNodeId();
    auto role=[&](HostRole r){auto settings=bridge.clusterHostSettings();settings.role=r;require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Existing confirmed role API");pump([&]{return bool(bridge.clusterService().status()["initialized"])&&bridge.clusterService().pairingCard()["role"].toString()==(r==HostRole::worker?"worker":"controller");});p.timerCallback();};
    if(mode=="worker")role(HostRole::worker);
    else if(mode=="master"||mode=="roundtrip")role(HostRole::master);
    require(!p.interfaces_.empty(),"Physical LAN interface exists for complete public export");p.interface_.setSelectedId(1,juce::dontSendNotification);
    const auto payload=p.publicPairingJson();require(payload.isNotEmpty(),"Current public export ready");
    const auto path=root/std::filesystem::u8path("Öffentliches Pairing mit Leerzeichen.json");juce::File file(juce::String::fromUTF8(reinterpret_cast<const char*>(path.u8string().c_str())));
    auto validate=[&]
    {
        juce::MemoryBlock bytes;require(file.loadFileAsData(bytes),"Read saved bytes");
        require(bytes.getSize()==payload.getNumBytesAsUTF8()&&std::memcmp(bytes.getData(),payload.toRawUTF8(),bytes.getSize())==0,"Exact UTF-8 JSON, no BOM or appended lines");
        Json card;Peer parsed;juce::String error;require(decode(file.loadFileAsString(),card),"Saved JSON parses");
        const auto ownRole=bridge.clusterHostSettings().role==HostRole::worker?Role::worker:Role::controller;
        require(parseCard(card,ownRole,parsed,error)&&parsed.id==node,"Same public node and existing parser");
        require(card["role"].toString()==(ownRole==Role::worker?"worker":"controller"),"Confirmed role and compatible wire role");
        require(card["certificate"]==before["certificate"]&&card["sha256"]==before["sha256"],"Certificate and fingerprint unchanged");
        require(encode(card)==p.publicPairingJson(),"Exactly the public export used by Copy JSON");
        require(!payload.contains("PRIVATE KEY")&&!card.hasProperty("privateKey"),"Public card only, no private key fields");
        require(card["address"].toString()==p.interfaces_[0].address&&card["interface"].toString()==p.interfaces_[0].name&&card["protocolVersion"].toString()=="1.0","Saved card includes selected physical LAN and protocol before network Apply");
        for(const auto& field:card.getDynamicObject()->getProperties())require(juce::StringArray{"format","nodeId","name","role","certificate","sha256","os","address","interface","protocolVersion"}.contains(field.name.toString()),"Only public identity and LAN metadata exported");
    };
    if(mode=="filename")
    {
        require(p.pairingFileName("WindowsMaster",HostRole::master)=="WindowsMaster-Master.json","Master default name");
        require(p.pairingFileName("OpenDAWs-iPro",HostRole::worker)=="OpenDAWs-iPro-Worker.json","Worker default name");
        const auto name=p.pairingFileName(" ../Bad<>:\"/\\|?*\r\n. ",HostRole::standalone);
        require(!name.containsAnyOf("<>:\"/\\|?*\r\n")&&name.endsWith("-Standalone.json")&&!name.startsWithChar(' '),"Portable sanitized leaf name");
        require(p.pairingFileName("... ",HostRole::worker)=="OpenDAW-Worker.json","Empty sanitized hostname fallback");
        require(p.pairingFileName(juce::String::repeatedString(juce::String::charToString(0x1f3b5),100),HostRole::master).getNumBytesAsUTF8()<=200,"Unicode filename stays below filesystem byte limits");
    }
    else if(mode=="cancel")
    {
        const auto error=p.localError_,feedback=p.feedback_.getText();p.pairingSavePending_=true;p.savePairing_.setEnabled(false);p.finishPairingSave({},payload);
        require(!file.exists()&&p.localError_==error&&p.feedback_.getText()==feedback&&!p.pairingSavePending_&&p.savePairing_.isEnabled(),"Cancel creates no file, error or changed feedback");
    }
    else if(mode=="invalid_path")
    {
        require(!p.writePairingFile(file.getChildFile("missing.json"),payload,false)&&!file.exists(),"Missing parent does not create output");
        require(!p.writePairingFile(file.withFileExtension("txt"),payload,false),"Only compatible JSON extension");
        require(!p.writePairingFile(file,"{broken",false)&&!file.exists(),"Unvalidated payload never written");
        require(file.replaceWithText("preserve"),"Existing destination fixture");
        require(!p.writePairingFile(file,payload,false)&&file.loadFileAsString()=="preserve","No overwrite without confirmation");
        require(file.setReadOnly(true),"Read-only fixture");const auto result=p.writePairingFile(file,payload,true);file.setReadOnly(false);
        require(!result&&file.loadFileAsString()=="preserve","Write failure preserves original contents");
        const auto directory=file.getSiblingFile("directory.json");require(directory.createDirectory().wasOk(),"Directory fixture");require(!p.writePairingFile(directory,payload,true)&&directory.isDirectory(),"Directory never replaced");
    }
    else if(mode=="overwrite_cancel"||mode=="overwrite_confirm")
    {
        juce::LookAndFeel::getDefaultLookAndFeel().setUsingNativeAlertWindows(false);require(file.replaceWithText("preserve"),"Existing overwrite fixture");
        p.pairingSavePending_=true;p.finishPairingSave(file,payload);pump([&]{return juce::Component::getCurrentlyModalComponent()!=nullptr;});
        require(file.loadFileAsString()=="preserve","No write before explicit confirmation");
        juce::Component::getCurrentlyModalComponent()->exitModalState(mode=="overwrite_confirm"?1:0);pump([&]{return !p.pairingSavePending_;});
        if(mode=="overwrite_cancel")require(file.loadFileAsString()=="preserve"&&p.localError_.isEmpty(),"Decline preserves old file without error");else validate();
    }
    else if(mode=="stale")
    {
        role(HostRole::worker);require(!p.writePairingFile(file,payload,false)&&!file.exists()&&p.localError_.isNotEmpty(),"Confirmed role change during save rejects stale card");
    }
    else if(mode=="translations")
    {
        auto& l=l10n::Localization::instance();const auto initial=l.language();require(l.catalogs().size()==40,"Forty installed languages");
        for(const auto& c:l.catalogs())
        {
            require(l.setLanguage(c.locale),"Change language");require(p.savePairing_.getButtonText()==l.translate("cluster.pairing.save")&&!p.savePairing_.getButtonText().startsWith("cluster."),"Immediate localized save button");
            for(const auto* key:{"save","saved","saveError","overwriteTitle","overwriteMessage","overwrite","exportChanged"})require(!l.translate(juce::String("cluster.pairing.")+key).startsWith("cluster."),"All save messages translated");
            for(const auto scale:{1.0f,1.5f,2.0f}){p.setSize(int(1100/scale),int(800/scale));require(!p.copy_.getBounds().intersects(p.savePairing_.getBounds())&&p.content_.getLocalBounds().contains(p.savePairing_.getBounds())&&p.savePairing_.getWidth()>=400,"Save control reachable in existing scrollable layout");}
        }
        l.setLanguage(initial);
    }
    else if(mode=="external_import")
    {
        role(HostRole::worker);const auto native=(root.parent_path()/"external.json").u8string();juce::File external(juce::String::fromUTF8(reinterpret_cast<const char*>(native.c_str())));
        require(p.importPairingFile(external),"Import another physical host's exported public file");Json card;require(decode(external.loadFileAsString(),card),"External JSON valid");
        require(p.card_.getText()==encode(card)&&p.fingerprint_.getText().isEmpty()&&!p.independent_.getToggleState(),"Independent SHA and trust confirmation remain mandatory on another host");
    }
    else
    {
        if(mode=="pending_role")p.role_.setSelectedId(3,juce::dontSendNotification);
        require(p.writePairingFile(file,payload,false),"Public pairing card saved");validate();
        if(mode=="roundtrip")
        {
            std::filesystem::create_directories(root/"importer");auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio,root/"other-instruments",root/"other-samplers");Bridge other(commands,root/"importer/cluster-node-id");auto settings=other.clusterHostSettings();settings.role=HostRole::worker;
            // Both panels are on the same physical host. The new address must
            // be rejected as local; cross-host exports are covered by lan_p4.
            ClusterSettings importer(other);pump([&]{return bool(other.clusterService().status()["initialized"]);});
            require(other.setClusterHostSettings(settings,other.epoch(),true).isEmpty(),"Opposite confirmed importer role");pump([&]{return bool(other.clusterService().status()["initialized"])&&other.clusterService().pairingCard()["role"].toString()=="worker";});
            require(!importer.importPairingFile(file)&&importer.localError_.isNotEmpty(),"Same-host exported IP cannot be mistaken for a remote LAN endpoint");
            Json legacy;require(decode(payload,legacy),"Public export decodes");for(const auto* key:{"address","interface","protocolVersion"})legacy.getDynamicObject()->removeProperty(key);
            const auto legacyFile=file.getSiblingFile("legacy-public.json");require(legacyFile.replaceWithText(encode(legacy)),"Separate original-format public card");
            require(importer.importPairingFile(legacyFile)&&!importer.independent_.getToggleState()&&importer.fingerprint_.getText().isEmpty()&&importer.remoteFingerprint_.getText()==before["sha256"].toString()&&other.clusterService().configuration().peers.empty(),"Legacy file roundtrip displays computed SHA without granting trust");
        }
    }
    require(bridge.localNodeId()==node&&bridge.clusterService().pairingCard()["certificate"]==before["certificate"]&&bridge.clusterService().pairingCard()["sha256"]==before["sha256"],"No identity or certificate generation on export");
    require(bridge.clusterService().configuration().peers.empty(),"Export never modifies trust");
}
}
