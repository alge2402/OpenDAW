// Included in ClusterGuiTests.cpp after the friend accessor declaration.
namespace opendaw::ui
{
void ClusterSettingsTestAccess::pairingCase(ClusterSettings& p,bridge::Bridge& bridge,const juce::String& mode,const std::filesystem::path& root)
{
    using namespace bridge;using namespace bridge::cluster;
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    auto pump=[&](auto predicate){for(int n=0;n<1000;++n){juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(predicate())return;}throw std::runtime_error("Pairing GUI deadline");};
    auto putClipboard=[&](const juce::String& text)
    {
        for(int n=0;n<20;++n)
        {
            juce::SystemClipboard::copyTextToClipboard(text);juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
            if(juce::SystemClipboard::getTextFromClipboard()==text)return;
        }
        throw std::runtime_error("OS clipboard fixture unavailable");
    };
    struct ClipboardRestore{juce::String text=juce::SystemClipboard::getTextFromClipboard();~ClipboardRestore(){juce::SystemClipboard::copyTextToClipboard(text);}} restore;
    juce::LookAndFeel::getDefaultLookAndFeel().setUsingNativeAlertWindows(false);
    const auto own=bridge.clusterService().pairingCard();const auto ownId=bridge.localNodeId();
    if(mode=="worker"||mode=="master")
    {
        auto settings=bridge.clusterHostSettings();settings.role=mode=="worker"?HostRole::worker:HostRole::master;
        require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Select host role using existing local security component");
        p.initialized_=false;pump([&]{return bool(bridge.clusterService().status()["initialized"]);});p.timerCallback();
    }
    Service other(root/"disposable-fixture",juce::Uuid().toString(),mode=="worker"?Role::controller:Role::worker,false);
    pump([&]{return bool(other.status()["initialized"]);});const auto card=other.pairingCard();
    require(card.isObject(),"Disposable public certificate fixture ready");
    auto peerAddress=[&]
    {
        for(const auto& local:p.interfaces_)
        {
            const auto prefix=local.address.upToLastOccurrenceOf(".",true,false);
            for(int n=20;n<240;++n){const auto ip=prefix+juce::String(n);if(directLanRoute(local,ip))return ip;}
        }
        throw std::runtime_error("A real physical LAN route is required for the pairing GUI tests");
    };
    auto unchanged=[&]{require(bridge.clusterService().configuration().peers.empty(),"Import or invalid/cancelled pairing must not grant trust");require(bridge.localNodeId()==ownId&&bridge.clusterService().pairingCard()["sha256"]==own["sha256"],"Pairing preserves active local identity");};
    auto prepare=[&]
    {
        require(p.importPairing(encode(card)),"Import valid public card");
        p.address_.setText("192.168.50.21",false);p.fingerprint_.setText(card["sha256"].toString(),false);
        p.invalidatePairing();p.independent_.setToggleState(true,juce::dontSendNotification);
    };
    if(mode.startsWith("p4_"))
    {
        const auto configuration=encode(configurationJson(bridge.clusterService().configuration()));
        require(!p.interfaces_.empty(),"Physical interface available");p.interface_.setSelectedId(1,juce::dontSendNotification);
        if(mode=="p4_export")
        {
            Json exported;require(decode(p.publicPairingJson(),exported),"Export from selected interface before Apply");
            require(exported["address"].toString()==p.interfaces_[0].address&&exported["interface"].toString()==p.interfaces_[0].name,"Export actual selected physical address and interface");
            require(exported["protocolVersion"].toString()=="1.0"&&exported["name"].isString(),"Explicit compatible protocol and hostname");
            p.interface_.setSelectedId(0,juce::dontSendNotification);require(p.publicPairingJson().isEmpty()&&p.localError_.isNotEmpty(),"No incomplete card when physical interface is unselected");
        }
        else
        {
            const auto ip=peerAddress();auto extended=card.clone();extended.getDynamicObject()->setProperty("address",ip);extended.getDynamicObject()->setProperty("interface","remote-interface-never-a-local-bind");
            if(mode=="p4_legacy")
            {
                for(const auto* field:{"address","interface","protocolVersion","sha256"})extended.getDynamicObject()->removeProperty(field);
                require(p.importPairing(encode(extended)),"Original pairing card without network metadata or hash remains accepted");
                require(p.address_.getText().isEmpty()&&p.remoteFingerprint_.getText()==card["sha256"].toString(),"Legacy certificate still supplies displayed hash without invented IP");
            }
            else if(mode=="p4_import")
            {
                p.subnets_.setText(ip.upToLastOccurrenceOf(".",true,false)+"0/24",false);
                const juce::File file(juce::String::fromUTF8((root/"import.json").string().c_str()));require(file.replaceWithText(encode(extended))&&p.importPairingFile(file),"Open public exported JSON");
                require(p.address_.getText()==ip&&p.subnets_.getText().contains(ip+"/32"),"Exact peer CIDR proposed even alongside existing wider subnet");
                require(p.remoteFingerprint_.isReadOnly()&&p.remoteFingerprint_.getText()==card["sha256"].toString()&&p.fingerprint_.getText().isEmpty(),"Computed field is visible and separate from independent pin");
                require(p.preview_.getText().contains(card["nodeId"].toString())&&p.preview_.getText().contains(card["name"].toString()),"Identity shown immediately");
                const auto local=p.interface_.getSelectedId()-1;require(local>=0&&directLanRoute(p.interfaces_[std::size_t(local)],ip),"Actual local physical interface suggested");
                p.independent_.setToggleState(true,juce::dontSendNotification);p.add_.onClick();require(!juce::Component::getCurrentlyModalComponent(),"Computed hash plus checkbox cannot replace independent fingerprint entry");
                putClipboard(encode(extended));p.pasteJson_.onClick();pump([&]{return !p.independent_.getToggleState()&&p.address_.getText()==ip;});
                auto noHash=extended.clone();noHash.getDynamicObject()->removeProperty("sha256");p.card_.setText(encode(noHash),true);pump([&]{return p.remoteFingerprint_.getText()==card["sha256"].toString()&&p.card_.getText()==encode(noHash);});
                require(p.fingerprint_.getText().isEmpty(),"Direct JSON paste also computes without granting trust");
            }
            else if(mode=="p4_network")
            {
                require(p.importPairing(encode(extended)),"Valid network preview");const auto before=p.card_.getText(),address=p.address_.getText();
                for(const auto& badIp:{juce::String("999.1.2.3"),juce::String("0.0.0.0"),juce::String("8.8.8.8"),p.interfaces_[0].address,juce::String("10.255.254.253")})
                {auto bad=extended.clone();bad.getDynamicObject()->setProperty("address",badIp);require(!p.importPairing(encode(bad))&&p.localError_.isNotEmpty()&&p.card_.getText()==before&&p.address_.getText()==address,"Invalid or unreachable address fails atomically with visible error");}
                auto bad=extended.clone();bad.getDynamicObject()->removeProperty("certificate");require(!p.importPairing(encode(bad)),"Missing certificate rejected");
                bad=extended.clone();bad.getDynamicObject()->setProperty("protocolVersion","99.0");require(!p.importPairing(encode(bad)),"Unknown protocol rejected");
                p.subnets_.setText("192.168.50.0/99",false);require(!p.importPairing(encode(extended)),"Malformed existing CIDR must be corrected, never silently replaced");
                juce::StringArray full;for(int n=1;n<=int(maxNodes);++n)full.add("10.0.0."+juce::String(n)+"/32");p.subnets_.setText(full.joinIntoString(", "),false);require(!p.importPairing(encode(extended)),"Full allowlist is preserved and reported");
            }
            else throw std::runtime_error("Unknown P4 pairing case");
        }
        require(encode(configurationJson(bridge.clusterService().configuration()))==configuration,"Export/import neither persist network settings nor overwrite peers");
    }
    else if(mode=="copy_hash")
    {
        p.copyFingerprint_.onClick();pump([&]{return juce::SystemClipboard::getTextFromClipboard()==bridge.clusterService().pairingCard()["sha256"].toString()&&p.feedback_.getText().isNotEmpty();});
        require(p.feedback_.getText().isNotEmpty(),"Copy success feedback");
    }
    else if(mode=="copy_json")
    {
        require(!p.interfaces_.empty(),"Physical interface for public JSON");p.interface_.setSelectedId(1,juce::dontSendNotification);p.copy_.onClick();Json copied;
        try{pump([&]{return decode(juce::SystemClipboard::getTextFromClipboard(),copied)&&p.feedback_.getText().isNotEmpty();});}
        catch(...){throw std::runtime_error("Copy JSON acknowledgement: "+p.localError_.toStdString());}
        require(encode(copied)==p.publicPairingJson()&&!encode(copied).contains("PRIVATE KEY"),"Copy validated public export with optional LAN metadata and no secrets");
    }
    else if(mode=="paste_hash")
    {
        putClipboard(" \r\n"+card["sha256"].toString().toUpperCase()+"\t");p.pasteFingerprint_.onClick();pump([&]{return p.fingerprint_.getText()==card["sha256"].toString().toUpperCase();});
        require(p.fingerprint_.getText()==card["sha256"].toString().toUpperCase(),"Trim and accept exactly 64 hexadecimal characters");
        const auto before=p.fingerprint_.getText();
        for(const auto& bad:{juce::String{},juce::String::repeatedString("a",63),juce::String::repeatedString("a",65),juce::String::repeatedString("g",64),juce::String::repeatedString("ab:",32),juce::String::repeatedString("a",16384)})
        {p.localError_.clear();putClipboard(bad);p.pasteFingerprint_.onClick();pump([&]{return p.localError_.isNotEmpty();});require(p.fingerprint_.getText()==before,"Reject invalid clipboard SHA without changing field");}
    }
    else if(mode=="paste_json")
    {
        const auto ip=peerAddress();auto extended=card.clone();extended.getDynamicObject()->setProperty("address",ip);extended.getDynamicObject()->setProperty("os","Fixture OS");
        p.fingerprint_.setText("independent value",false);p.address_.setText("192.168.50.21",false);
        putClipboard(encode(extended));p.pasteJson_.onClick();pump([&]{return p.card_.getText()==encode(extended);});
        require(p.card_.getText()==encode(extended)&&p.preview_.getText().contains(card["sha256"].toString())&&p.preview_.getText().contains("Fixture OS"),"Validated JSON displayed in preview");
        require(p.fingerprint_.getText().isEmpty()&&p.remoteFingerprint_.getText()==card["sha256"].toString()&&p.address_.getText()==ip&&!p.independent_.getToggleState(),"JSON prefills peer address and clears independent confirmation without granting trust");
        require(p.subnets_.getText().contains(ip+"/32"),"Import proposes exact peer CIDR without applying configuration");
        auto computed=extended.clone();computed.getDynamicObject()->removeProperty("sha256");
        require(p.importPairing(encode(computed)) && p.preview_.getText().contains(card["sha256"].toString()),"Fingerprint computed from certificate when JSON omits hash");
        auto invalidAddress=extended.clone();invalidAddress.getDynamicObject()->setProperty("address","0.0.0.0");
        require(!p.importPairing(encode(invalidAddress)),"Reject invalid imported peer address");
    }
    else if(mode=="file")
    {
        juce::File file(juce::String::fromUTF8((root/"public.json").string().c_str()));require(file.replaceWithText(encode(card)),"Write disposable public card");
        const auto original=file.loadFileAsString();const auto modified=file.getLastModificationTime();require(p.importPairingFile(file),"Read public JSON file through file-import handler");require(file.loadFileAsString()==original&&file.getLastModificationTime()==modified,"Import opens file read only");
        require(!p.importPairingFile(file.getSiblingFile("missing.json")),"Missing JSON fails clearly");
        require(file.replaceWithText(juce::String::repeatedString("x",12289)),"Oversized fixture");require(!p.importPairingFile(file),"Reject oversized file");
        require(file.replaceWithText("{broken"),"Invalid JSON fixture");require(!p.importPairingFile(file),"Reject invalid file JSON");
        const unsigned char invalid[]={0xff,0xfe,0x00};require(file.replaceWithData(invalid,sizeof(invalid)),"Invalid UTF-8 fixture");require(!p.importPairingFile(file),"Reject non UTF-8 file");
        require(!p.importPairingFile(file.withFileExtension("txt")),"Only JSON files accepted");
    }
    else if(mode=="invalid_json"||mode=="certificate"||mode=="node_id"||mode=="role"||mode=="sha"||mode=="oversized"||mode=="private_fields"||mode=="version")
    {
        require(p.importPairing(encode(card)),"Valid initial preview");const auto previous=p.card_.getText();auto bad=card.clone();juce::String text;
        if(mode=="certificate")bad.getDynamicObject()->setProperty("certificate","-----BEGIN CERTIFICATE-----\nbroken\n-----END CERTIFICATE-----");
        if(mode=="node_id")bad.getDynamicObject()->setProperty("nodeId",juce::Uuid().toString());
        if(mode=="role")bad.getDynamicObject()->setProperty("role","controller");
        if(mode=="sha")bad.getDynamicObject()->setProperty("sha256",juce::String::repeatedString("0",64));
        if(mode=="version")bad.getDynamicObject()->setProperty("format","OpenDAW-C1-Pairing-2");
        if(mode=="private_fields")bad.getDynamicObject()->setProperty("privateKey","disposable sentinel; never real key material");
        text=mode=="invalid_json"?"{broken":mode=="oversized"?juce::String::repeatedString(" ",12289):encode(bad);
        require(!p.importPairing(text)&&p.card_.getText()==previous&&p.localError_.isNotEmpty(),"Invalid import rejected without replacing validated text or trust");
        require(p.pairingError_.isVisible()&&p.pairingError_.getParentComponent()==&p.content_&&p.pairingError_.getText()==p.localError_&&p.viewport_.getViewArea().intersects(p.pairingError_.getBounds()),"Pairing errors are visible in the pairing tab without switching to jobs");
        if(mode=="oversized")
        {
            require(!p.importPairing(juce::String::repeatedString(juce::String::charToString(0x00e4),6145)),"Limit UTF-8 bytes, not characters");
            p.localError_.clear();putClipboard(text);p.pasteJson_.onClick();pump([&]{return p.localError_.isNotEmpty();});require(p.card_.getText()==previous,"Oversized JSON clipboard rejected before assignment");
        }
        if(mode=="invalid_json")require(!p.importPairing(juce::String::repeatedString("{",64)),"Bound JSON nesting before parser");
        if(mode=="private_fields")
        {
            bad=card.clone();bad.getDynamicObject()->setProperty("name","-----BEGIN PRIVATE KEY----- disposable sentinel");
            require(!p.importPairing(encode(bad)),"Private PEM marker rejected in all public string fields");
        }
    }
    else if(mode=="independent")
    {
        prepare();p.independent_.setToggleState(false,juce::dontSendNotification);p.add_.onClick();
        require(!juce::Component::getCurrentlyModalComponent()&&p.localError_.isNotEmpty(),"Matching clipboard JSON and SHA alone cannot open trust confirmation");
        p.independent_.setToggleState(true,juce::dontSendNotification);p.fingerprint_.setText(juce::String::repeatedString("0",64),false);p.add_.onClick();
        require(!juce::Component::getCurrentlyModalComponent(),"Independent mismatched fingerprint rejected");
        p.card_.setText("{}",true);pump([&]{return !p.independent_.getToggleState();});
    }
    else if(mode=="layout"||mode=="keyboard"||mode=="translations")
    {
        auto& l=l10n::Localization::instance();const auto initial=l.language();
        require(l.catalogs().size()==40,"All forty shipped language catalogs available");
        for(const auto& catalog:l.catalogs())
        {
            require(l.setLanguage(catalog.locale),"Switch supported language");juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
            require(p.copyFingerprint_.getButtonText()==l.translate("cluster.pairing.copyHash")&&!p.copyFingerprint_.getButtonText().startsWith("cluster."),"Live translated button label");
            require(p.importPairing(encode(card)),"Localized validated preview");
            for(const auto scale:{1.0f,1.5f,2.0f})
            {
                p.setTransform(juce::AffineTransform::scale(scale));p.setSize(int(1100/scale),int(800/scale));
                p.tabs_.setCurrentTabIndex(0);
                require(p.viewport_.getVerticalScrollBar().isVisible()&&p.operations_.getLocalBounds().contains(p.status_.getBounds())&&p.status_.getHeight()>=120,"Scrollable high DPI layout retains job/status controls");
                require(!p.fingerprint_.getBounds().intersects(p.pasteFingerprint_.getBounds())&&p.ownFingerprint_.getWidth()>=640,"Full SHA display and separate paste button");
                p.tabs_.setCurrentTabIndex(1);p.resized();
                require(p.operations_.getLocalBounds().contains(p.save_.getBounds()) && p.save_.getY()>=p.jobs_.getBottom(),"Job action stays inside the operations content below its job selector");
                // Binding and coupling controls now precede jobs. At 200% DPI
                // both axes need scrolling; require the whole action to be reachable.
                p.operationsViewport_.setViewPosition(std::max(0,p.save_.getRight()-p.operationsViewport_.getViewWidth()),std::max(0,p.save_.getBottom()-p.operationsViewport_.getViewHeight()));
                require(p.operationsViewport_.getViewArea().contains(p.save_.getBounds()),"Job action fully reachable with scrolling on narrow high DPI displays");
                if(mode=="layout"&&scale==1.0f)
                {
                    p.tabs_.setCurrentTabIndex(0);p.viewport_.setViewPosition(0,0);juce::File file(juce::String::fromUTF8((root/(catalog.locale.toStdString()+"-pairing.png")).string().c_str()));
                    juce::FileOutputStream out(file);juce::PNGImageFormat png;require(out.openedOk()&&png.writeImageToStream(p.createComponentSnapshot(p.getLocalBounds()),out),"Write GUI layout evidence");
                }
            }
        }
        p.setTransform({});l.setLanguage(initial);p.tabs_.setCurrentTabIndex(0);
        require(p.card_.getExplicitFocusOrder()<p.pasteJson_.getExplicitFocusOrder()&&p.verify_.getExplicitFocusOrder()<p.independent_.getExplicitFocusOrder()&&p.independent_.getExplicitFocusOrder()<p.add_.getExplicitFocusOrder(),"Explicit logical tab order");
        if(mode=="keyboard")
        {
            juce::Process::makeForegroundProcess();p.addToDesktop(juce::ComponentPeer::windowHasTitleBar);p.toFront(true);
            p.tabs_.setCurrentTabIndex(1);p.resized();
            try{pump([&]{p.save_.grabKeyboardFocus();return p.save_.hasKeyboardFocus(false)&&p.operationsViewport_.getViewArea().intersects(p.save_.getBounds());});}
            catch(...){std::cerr<<"PAIRING_FOCUS save focused="<<p.save_.hasKeyboardFocus(false)<<" showing="<<p.save_.isShowing()<<" foreground="<<juce::Process::isForegroundProcess()<<" view="<<p.operationsViewport_.getViewArea().toString()<<" control="<<p.save_.getBounds().toString()<<std::endl;throw;}
            require(p.operationsViewport_.getViewArea().intersects(p.save_.getBounds()),"Keyboard focus scrolls job controls into view");
            p.tabs_.setCurrentTabIndex(0);p.resized();
            try{pump([&]{p.ownFingerprint_.grabKeyboardFocus();return p.ownFingerprint_.hasKeyboardFocus(false)&&p.viewport_.getViewArea().intersects(p.ownFingerprint_.getBounds());});}
            catch(...){std::cerr<<"PAIRING_FOCUS hash focused="<<p.ownFingerprint_.hasKeyboardFocus(false)<<" showing="<<p.ownFingerprint_.isShowing()<<" foreground="<<juce::Process::isForegroundProcess()<<" view="<<p.viewport_.getViewArea().toString()<<" control="<<p.ownFingerprint_.getBounds().toString()<<std::endl;throw;}
            require(p.viewport_.getViewArea().intersects(p.ownFingerprint_.getBounds()),"Keyboard focus scrolls back to own fingerprint");
            p.ownFingerprint_.moveKeyboardFocusToSibling(true);require(p.copyFingerprint_.hasKeyboardFocus(false),"Tab reaches adjacent SHA copy button");
        }
        putClipboard("keyboard shortcut text");p.card_.selectAll();p.card_.keyPressed(juce::KeyPress('v',juce::ModifierKeys::commandModifier,0));require(p.card_.getText()=="keyboard shortcut text","Text editor keyboard paste remains available");
    }
    else if(mode=="cancel"||mode=="trust"||mode=="duplicate"||mode=="master"||mode=="worker"||mode=="stale")
    {
        prepare();p.add_.onClick();pump([&]{return juce::Component::getCurrentlyModalComponent()!=nullptr;});
        auto* dialog=dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent());require(dialog!=nullptr,"Explicit local trust dialog");
        const bool cancel=mode=="cancel";
        if(mode=="stale"){p.address_.setText("192.168.50.27",false);p.invalidatePairing();}
        const auto button=l10n::Localization::instance().translate(cancel?"cluster.pairing.cancel":"cluster.pairing.trustAction");require(dialog->getButton(button)!=nullptr,"Localized trust or cancel button");dialog->getButton(button)->triggerClick();
        pump([&]{return juce::Component::getCurrentlyModalComponent()==nullptr;});
        if(!cancel&&mode!="stale")
        {
            pump([&]{return bridge.clusterService().configuration().peers.size()==1;});const auto peer=bridge.clusterService().configuration().peers.front();
            require(peer.id==card["nodeId"].toString()&&!peer.enabled,"Trust saves exact identity but does not auto-connect");
            prepare();p.add_.onClick();require(!juce::Component::getCurrentlyModalComponent()&&bridge.clusterService().configuration().peers.size()==1,"Already paired host cannot be duplicated");
            require(bridge.localNodeId()==ownId&&bridge.clusterService().pairingCard()["sha256"]==own["sha256"],"Trust preserves own identity");return;
        }
    }
    else throw std::runtime_error("Unknown C3.1 GUI case");
    unchanged();
}
}
