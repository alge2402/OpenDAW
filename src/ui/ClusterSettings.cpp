#include <opendaw/ui/Localization.h>
#include <opendaw/ui/ClusterSettings.h>
#include <opendaw/bridge/ClusterAudio.h>
#include <cstring>
namespace opendaw::ui
{
using namespace bridge;using namespace bridge::cluster;
using l10n::tr;
namespace
{
juce::String translated(const char* key){return l10n::Localization::instance().translate(key);}
bool fingerprintValid(const juce::String& value)
{return value.length()==64&&value.containsOnly("0123456789abcdefABCDEF");}
juce::String networkSignature(Configuration c){c.peers.clear();return encode(configurationJson(c));}
bool publicFieldsOnly(const Json& card)
{
    if(!card.isObject()||encode(card).contains("PRIVATE KEY"))return false;
    for(const auto& property:card.getDynamicObject()->getProperties())
        if(!juce::StringArray{"format","nodeId","name","role","certificate","sha256","os","address","interface","protocolVersion"}.contains(property.name.toString()))return false;
    for(const auto* field:{"os","address","interface","protocolVersion"})
        if(card.hasProperty(field)&&(!card[field].isString()||card[field].toString().getNumBytesAsUTF8()>256))return false;
    const auto certificate=card["certificate"].toString().trim();
    return certificate.startsWith("-----BEGIN CERTIFICATE-----")&&certificate.endsWith("-----END CERTIFICATE-----")
        &&!certificate.contains("PRIVATE KEY")&&!certificate.containsChar(0);
}
bool validatePairingText(const juce::String& text,Role role,Json& card,Peer& peer,juce::String& error)
{
    auto fail=[&](const char* key){error=translated(key);return false;};
    if(text.getNumBytesAsUTF8()>12288)return fail("cluster.pairing.tooLarge");
    if(text.containsChar(0)||!decode(text,card))return fail("cluster.pairing.invalidJson");
    if(!card["format"].isString()||card["format"].toString()!="OpenDAW-C1-Pairing-1")return fail("cluster.pairing.invalidVersion");
    if(card.hasProperty("protocolVersion")&&card["protocolVersion"].toString()!=juce::String(wireMajor)+"."+juce::String(wireMinor))return fail("cluster.pairing.invalidVersion");
    if(!card["role"].isString()||card["role"].toString()!=(role==Role::controller?"controller":"worker"))return fail("cluster.pairing.invalidRole");
    if(!card["certificate"].isString()||card["certificate"].toString().isEmpty())return fail("cluster.pairing.invalidCertificate");
    if(!publicFieldsOnly(card))return fail("cluster.pairing.publicOnly");
    if(!parseCard(card,role,peer,error))return fail("cluster.pairing.invalidCertificate");
    if(card.hasProperty("address") && !privateIPv4(card["address"].toString()))return fail("cluster.pairing.invalidAddress");
    return true;
}
}
ClusterSettings::ClusterSettings(Bridge& bridge):bridge_(bridge),interfaces_(lanInterfaces())
{
    addAndMakeVisible(viewport_);viewport_.setViewedComponent(&content_,false);
    viewport_.setScrollBarsShown(true,true);
    for(auto* c:std::initializer_list<juce::Component*>{&title_,&identity_,&networkLabel_,&timingLabel_,&pairingLabel_,&nodesLabel_,&error_,&enabled_,&reviewed_,&interface_,&nodes_,&port_,&subnets_,&heartbeat_,&timeout_,&address_,&fingerprint_,&card_,&status_,&apply_,&copy_,&add_,&remove_,&connect_,&disconnect_})addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&role_,&limitsLabel_,&slots_,&cpu_,&ram_,&totalRam_,&roleApply_,&workerStart_,&workerStop_,&workerRestart_})addAndMakeVisible(c);
    limitsLabel_.setText("Betriebsart | Slots | CPU % | RAM/Job MiB | RAM gesamt MiB",juce::dontSendNotification);
    role_.addItem("Standalone",1);role_.addItem("Master-Host",2);role_.addItem("Worker-Host",3);
    role_.setSelectedId(int(bridge_.clusterHostSettings().role)+1,juce::dontSendNotification);
    addAndMakeVisible(workerOutput_);addAndMakeVisible(workerOutputLabel_);workerOutputLabel_.setText("Lokaler Worker-Audioausgang",juce::dontSendNotification);
    workerOutput_.addItem("Automatisch: lokal bei Aus",1);workerOutput_.addItem("Immer lokal (externes Mischpult)",2);workerOutput_.addItem(juce::String::fromUTF8("Nur Cluster-Rückweg"),3);
    workerOutput_.setSelectedId(bridge_.clusterHostSettings().workerAudioOutput+1,juce::dontSendNotification);
    workerOutput_.setTooltip("Automatisch: Aus spielt lokal, Live/Render nur am Master. Immer lokal: Masterspur auf Aus stellen, wenn beide Soundkarten am Mischpult angeschlossen sind.");
    workerOutput_.onChange=[this]{showError(bridge_.setWorkerAudioOutput(workerOutput_.getSelectedId()-1));};
    const auto limits=bridge_.clusterHostSettings().limits;
    slots_.setText(juce::String(limits.slots));cpu_.setText(juce::String(limits.cpuPercent));ram_.setText(juce::String(limits.ramPerJob>>20));totalRam_.setText(juce::String(limits.totalRam>>20));
    slots_.setTooltip("Compute-Slots (1-4)");cpu_.setTooltip("CPU-Budget in Prozent (1-75)");ram_.setTooltip("RAM je Job in MiB");totalRam_.setTooltip("RAM insgesamt in MiB");
    for(auto* field:{&slots_,&cpu_,&ram_,&totalRam_})field->setInputRestrictions(6,"0123456789");
    roleApply_.onClick=[this]{changeRole();};workerStart_.onClick=[this]{startWorker();};
    workerStop_.onClick=[this]{showError(bridge_.stopClusterWorker());initialized_=false;};
    workerRestart_.onClick=[this]{auto config=bridge_.clusterService().configuration();config.enabled=true;const auto issue=validateConfiguration(config,Role::worker,lanInterfaces());if(issue.isNotEmpty()){showError(issue);return;}const auto error=bridge_.stopClusterWorker();if(error.isNotEmpty()){showError(error);return;}initialized_=false;if(!bridge_.clusterService().configure(std::move(config)))showError("Worker-Neustart abgewiesen");else localError_.clear();};
    title_.setText("Cluster - LAN / Offline-Analyse und Rendering",juce::dontSendNotification);title_.setFont(juce::FontOptions(21));
    for(auto* component:std::initializer_list<juce::Component*>{&execution_,&jobs_,&reconnect_,&analysis_,&render_,&cancel_,&retry_,&save_})addAndMakeVisible(component);
    execution_.addItem(l10n::tr("cluster.arranger.local"),1);execution_.addItem(l10n::tr("cluster.arranger.automatic"),2);execution_.addItem(juce::String::fromUTF8("Auf ausgewähltem Worker ausführen"),3);execution_.setSelectedId(1);
    reconnect_.onClick=[this]{const auto i=nodes_.getSelectedId()-1;if(i<0||std::size_t(i)>=nodeIds_.size()||!bridge_.clusterService().reconnect(nodeIds_[std::size_t(i)]))showError(translated("cluster.multi.selectPeer"));};analysis_.onClick=[this]{submitJob(false);};render_.onClick=[this]{submitJob(true);};
    cancel_.onClick=[this]{const auto i=jobs_.getSelectedId()-1;if(i>=0&&std::size_t(i)<jobIds_.size())bridge_.clusterJobs().cancel(jobIds_[std::size_t(i)]);};
    retry_.onClick=[this]{const auto i=jobs_.getSelectedId()-1;if(i>=0&&std::size_t(i)<jobIds_.size()&&bridge_.clusterJobs().retryLocal(jobIds_[std::size_t(i)]).isEmpty())showError(juce::String::fromUTF8("Nur fehlgeschlagene, abgebrochene oder verlorene Jobs können lokal erneut starten"));};save_.onClick=[this]{saveResult();};
    networkLabel_.setText("LAN-Interface | TCP-Port | erlaubte Peer-IP/CIDRs (mit Komma trennen)",juce::dontSendNotification);
    timingLabel_.setText("Heartbeat (ms) | Timeout (ms) - keine Audio-Clock",juce::dontSendNotification);
    pairingLabel_.setText(tr("cluster.pairing.other"),juce::dontSendNotification);
    nodesLabel_.setText(tr("cluster.pairing.connected"),juce::dontSendNotification);
    int index=1;for(const auto& i:interfaces_)interface_.addItem(i.name+" | "+i.address+"/"+juce::String(i.prefix),index++);
    for(auto* field:{&port_,&heartbeat_,&timeout_})field->setInputRestrictions(6,"0123456789");
    for(auto* field:{&address_,&fingerprint_,&subnets_})field->setInputRestrictions(field==&fingerprint_?128:512);
    port_.setText("47500");heartbeat_.setText("1000");timeout_.setText("5000");
    address_.setTextToShowWhenEmpty(tr("cluster.pairing.address"),juce::Colours::grey);fingerprint_.setTextToShowWhenEmpty(tr("cluster.pairing.independentHash"),juce::Colours::grey);
    card_.setMultiLine(true);card_.setScrollbarsShown(true);card_.setTextToShowWhenEmpty(tr("cluster.pairing.jsonHint"),juce::Colours::grey);card_.setInputRestrictions(pairingLimit+1);
    status_.setMultiLine(true);status_.setReadOnly(true);status_.setScrollbarsShown(true);status_.setFont(juce::FontOptions(12));
    apply_.onClick=[this]{apply();};copy_.onClick=[this]{copyPairing(false);};
    add_.onClick=[this]{add();};remove_.onClick=[this]{peerAction(0);};connect_.onClick=[this]{peerAction(1);};disconnect_.onClick=[this]{peerAction(2);};
    for(auto* c:std::initializer_list<juce::Component*>{&ownLabel_,&ownFingerprint_,&copyFingerprint_,&pasteFingerprint_,&pasteJson_,&savePairing_,&openPairing_,&verify_,&preview_,&independent_,&feedback_,&pairingError_,&remoteFieldsLabel_,&trustFieldsLabel_,&remoteFingerprint_})addAndMakeVisible(c);
    remoteFieldsLabel_.setText(tr("cluster.pairing.remoteFields"),juce::dontSendNotification);
    trustFieldsLabel_.setText(tr("cluster.pairing.independentHash"),juce::dontSendNotification);
    remoteFingerprint_.setReadOnly(true);remoteFingerprint_.setTitle(tr("cluster.pairing.computedHash"));remoteFingerprint_.setTooltip(tr("cluster.pairing.warning"));
    ownLabel_.setText(tr("cluster.pairing.own"),juce::dontSendNotification);
    ownFingerprint_.setReadOnly(true);ownFingerprint_.setFont(juce::FontOptions(14));
    ownFingerprint_.setTitle("SHA-256");fingerprint_.setTitle(tr("cluster.pairing.independentHash"));
    fingerprint_.setTooltip(tr("cluster.pairing.independentHash"));card_.setTitle(tr("cluster.pairing.jsonHint"));address_.setTitle(tr("cluster.pairing.address"));
    copyFingerprint_.setButtonText(tr("cluster.pairing.copyHash"));copy_.setButtonText(tr("cluster.pairing.copyJson"));
    savePairing_.setButtonText(tr("cluster.pairing.save"));savePairing_.onClick=[this]{savePairingFile();};
    pasteFingerprint_.setButtonText(tr("cluster.pairing.paste"));pasteJson_.setButtonText(tr("cluster.pairing.pasteJson"));
    openPairing_.setButtonText(tr("cluster.pairing.open"));verify_.setButtonText(tr("cluster.pairing.verify"));add_.setButtonText(tr("cluster.pairing.trust"));
    independent_.setButtonText(tr("cluster.pairing.independent"));independent_.setTooltip(tr("cluster.pairing.warning"));
    preview_.setFont(juce::FontOptions(13));preview_.setMinimumHorizontalScale(1.0f);
    error_.setFont(juce::FontOptions(13));error_.setMinimumHorizontalScale(1.0f);
    pairingError_.setFont(juce::FontOptions(13));pairingError_.setMinimumHorizontalScale(1.0f);
    copyFingerprint_.onClick=[this]{copyPairing(true);};pasteFingerprint_.onClick=[this]{pasteFingerprint();};
    pasteJson_.onClick=[this]{readClipboard([this](const auto& text){importPairing(text);});};openPairing_.onClick=[this]{openPairingFile();};
    verify_.onClick=[this]
    {
        Peer peer;if(!inspectPairing(peer))return;
        const auto hash=fingerprint_.getText().trim();
        if(hash.isNotEmpty()&&(!fingerprintValid(hash)||hash.toLowerCase()!=peer.fingerprint)){showError(translated("cluster.pairing.hashMismatch"));return;}
        feedback_.setText(tr("cluster.pairing.checked"),juce::dontSendNotification);
    };
    for(auto* field:{&card_,&fingerprint_,&address_})field->onTextChange=[this]{invalidatePairing();};
    card_.onTextChange=[this]{preview_.setText(tr("cluster.pairing.warning"),juce::dontSendNotification);invalidatePairing();if(card_.getText().isNotEmpty())importPairing(card_.getText());};
    independent_.onClick=[this]{++pairingRevision_;};
    // Separate scroll areas keep worker/job controls directly reachable while
    // pairing grows. Text editors retain their standard keyboard shortcuts.
    const auto children=getChildren();for(auto* c:children)if(c!=&viewport_)content_.addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&nodesLabel_,&nodes_,&connect_,&disconnect_,&remove_,&error_,&execution_,&analysis_,&render_,&reconnect_,&jobs_,&cancel_,&retry_,&save_,&status_})operations_.addAndMakeVisible(c);
    operations_.addAndMakeVisible(allowPeer_);allowPeer_.setButtonText(tr("cluster.multi.allow"));allowPeer_.onClick=[this]{allowSelectedPeer();};allowPeer_.setExplicitFocusOrder(45);
    operations_.addAndMakeVisible(syncAccept_);syncAccept_.onClick=[this]{acceptMasterOffer();};syncAccept_.setTooltip(tr("cluster.sync.acceptWarning"));
    operations_.addAndMakeVisible(bindingAllow_);operations_.addAndMakeVisible(bindingRevoke_);
    bindingAllow_.setButtonText(tr("hotfix.binding.allow"));bindingRevoke_.setButtonText(tr("hotfix.binding.revoke"));
    bindingAllow_.onClick=[this]{const int index=nodes_.getSelectedId()-1;if(index<0 || std::size_t(index)>=nodeIds_.size()){showError(translated("cluster.multi.selectPeer"));return;}showError(bridge_.setAutoBindingPermission(nodeIds_[std::size_t(index)],true,true));};
    bindingRevoke_.onClick=[this]{showError(bridge_.revokeAutoBindingPermissions(true));};
    operations_.addAndMakeVisible(couplingStrategy_);operations_.addAndMakeVisible(couplingHint_);
    couplingStrategy_.addItem("Manuell",1);couplingStrategy_.addItem("Automatisch - bekannte Worker",2);couplingStrategy_.addItem(l10n::tr("cluster.binding.auto_confirm"),3);
    couplingStrategy_.setSelectedId(bridge_.clusterHostSettings().couplingStrategy+1,juce::dontSendNotification);
    couplingStrategy_.onChange=[this]{const auto error=bridge_.setClusterCouplingStrategy(couplingStrategy_.getSelectedId()-1);showError(error);if(error.isNotEmpty())couplingStrategy_.setSelectedId(bridge_.clusterHostSettings().couplingStrategy+1,juce::dontSendNotification);couplingSeen_.clear();};
    couplingHint_.setText(l10n::tr("cluster.binding.assignment_hint"),juce::dontSendNotification);
    operationsViewport_.setViewedComponent(&operations_,false);operationsViewport_.setScrollBarsShown(true,true);
    addAndMakeVisible(tabs_);
    tabs_.addTab(translated("cluster.pairing.pairingTab"),juce::Colour(0xff20242c),&viewport_,false);
    tabs_.addTab(translated("cluster.pairing.operationsTab"),juce::Colour(0xff20242c),&operationsViewport_,false);
    for(auto* c:std::initializer_list<juce::Component*>{&remoteApproval_,&remoteGrants_,&remoteFps_,&remoteScale_,&remoteTitle_,&remoteHint_,&remoteFeedback_,&remoteRevoke_,&remoteAutoOpen_,&remoteActive_})remotePlugins_.addAndMakeVisible(c);
    remoteTitle_.setText("Remote-Plugin-Freigabe",juce::dontSendNotification);
    remoteActive_.setTitle("Aktive Fensterfreigaben");
    remoteActive_.setMultiLine(true);
    remoteActive_.setReadOnly(true);
    remoteHint_.setText(juce::String::fromUTF8("Regeln gelten nur für Pluginfenster und begrenzte Eingaben. Host-ID, Zertifikat und Plugin-ID müssen übereinstimmen.\nUnbekannte Kombinationen benötigen eine lokale Bestätigung am ausführenden Host."),juce::dontSendNotification);
    remoteApproval_.addItem("Manuell",1);remoteApproval_.addItem(l10n::tr("cluster.remote.auto_trusted"),2);remoteApproval_.addItem(l10n::tr("cluster.remote.auto_confirm"),3);
    auto& rp=bridge_.remotePluginPreferences();remoteApproval_.setSelectedId(rp.mode+1,juce::dontSendNotification);
    for(int fps:{5,10,15})remoteFps_.addItem(juce::String(fps)+" FPS Zielbildrate",fps);
    remoteFps_.setSelectedId(rp.fps,juce::dontSendNotification);
    for(int zoom:{100,125,150,175,200})remoteScale_.addItem("Standardskalierung "+juce::String(zoom)+" %",zoom);
    remoteScale_.setSelectedId(rp.scale,juce::dontSendNotification);remoteAutoOpen_.setToggleState(rp.autoOpen,juce::dontSendNotification);
    const auto persistRemote=[this]{remoteFeedback_.setText(bridge_.remotePluginPreferences().save()?"Gespeichert":"Einstellungen konnten nicht gespeichert werden",juce::dontSendNotification);};
    remoteApproval_.onChange=[this,persistRemote]{auto& p=bridge_.remotePluginPreferences();p.mode=remoteApproval_.getSelectedId()-1;++p.revocation;persistRemote();};
    remoteFps_.onChange=[this,persistRemote]{bridge_.remotePluginPreferences().fps=remoteFps_.getSelectedId();persistRemote();};
    remoteScale_.onChange=[this,persistRemote]{bridge_.remotePluginPreferences().scale=remoteScale_.getSelectedId();persistRemote();};
    remoteAutoOpen_.onClick=[this,persistRemote]{bridge_.remotePluginPreferences().autoOpen=remoteAutoOpen_.getToggleState();persistRemote();};
    remoteRevoke_.onClick=[this]{const int at=remoteGrants_.getSelectedId()-1;if(at>=0 && at<remoteGrantKeys_.size()){const bool saved=bridge_.remotePluginPreferences().revoke(remoteGrantKeys_[at]);remoteFeedback_.setText(saved?"Freigabe widerrufen; aktive Fenster beendet":"Aktiv widerrufen; Speicherung fehlgeschlagen",juce::dontSendNotification);refreshRemoteGrants();}};
    tabs_.addTab("Remote-Plugins",juce::Colour(0xff20242c),&remotePlugins_,false);refreshRemoteGrants();
    for(auto* c:std::initializer_list<juce::Component*>{&controlHosts_,&controlTitle_,&controlHint_,&controlFeedback_,&controlView_,&controlEdit_,&controlCritical_,&controlFiles_,&controlPersist_,&controlRestore_,&controlSave_,&controlRevoke_})remoteControl_.addAndMakeVisible(c);
    controlTitle_.setText("Remote-Steuerung",juce::dontSendNotification);
    controlHint_.setText(juce::String::fromUTF8("Freigabe auf diesem Zielhost: Host-ID und geprüftes TLS-Zertifikat.\nNeue Hosts erhalten nur Lesezugriff. Bearbeitung erfordert eine ausdrückliche Freigabe.\nMCP-Clients, Pluginfenster und musikalisches Cluster-Routing haben eigene Freigaben."),juce::dontSendNotification);
    controlHosts_.setTextWhenNothingSelected(u8"Berechtigten Host auswählen");
    controlHosts_.onChange=[this]{loadControlHost();};
    controlSave_.onClick=[this]
    {
        const int at=controlHosts_.getSelectedId()-1;if(at<0 || at>=controlHostIds_.size())return;
        const bool view=controlView_.getToggleState();unsigned groups=view&&controlEdit_.getToggleState()?159u:0u;
        if(view&&controlCritical_.getToggleState())groups|=64;if(view&&controlFiles_.getToggleState())groups|=32;
        const bool saved=bridge_.setRemotePermission(controlHostIds_[at],view,groups,controlPersist_.getToggleState(),controlRestore_.getToggleState());
        controlFeedback_.setText(saved?u8"Freigabe angewendet":u8"Freigabe fehlgeschlagen: authentifizierte Verbindung und Speicherung prüfen",juce::dontSendNotification);
    };
    controlRevoke_.onClick=[this]
    {
        const int at=controlHosts_.getSelectedId()-1;if(at<0 || at>=controlHostIds_.size())return;
        const bool saved=bridge_.revokeRemotePermission(controlHostIds_[at]);loadControlHost();
        controlFeedback_.setText(saved?"Freigabe widerrufen":"Widerruf konnte nicht dauerhaft gespeichert werden",juce::dontSendNotification);
    };
    tabs_.addTab("Remote-Steuerung",juce::Colour(0xff20242c),&remoteControl_,false);refreshControlHosts();
    tabs_.getTabbedButtonBar().addChangeListener(this);
    juce::Desktop::getInstance().addFocusChangeListener(this);
    int tab=1;for(auto* c:std::initializer_list<juce::Component*>{&ownFingerprint_,&copyFingerprint_,&copy_,&savePairing_,&enabled_,&reviewed_,&role_,&slots_,&cpu_,&ram_,&totalRam_,&roleApply_,&workerStart_,&workerStop_,&workerRestart_,&interface_,&port_,&subnets_,&heartbeat_,&timeout_,&apply_,&address_,&remoteFingerprint_,&fingerprint_,&pasteFingerprint_,&card_,&pasteJson_,&openPairing_,&verify_,&independent_,&add_,&nodes_,&connect_,&disconnect_,&remove_,&execution_,&analysis_,&render_,&reconnect_,&jobs_,&cancel_,&retry_,&save_,&status_})c->setExplicitFocusOrder(tab++);
    const auto screen=juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    setSize(screen?std::min(1100,screen->userArea.getWidth()-60):1100,screen?std::min(940,screen->userArea.getHeight()-100):800);startTimer(250);timerCallback();
}
void ClusterSettings::populate()
{
    const auto c=bridge_.clusterService().configuration();enabled_.setToggleState(c.enabled,juce::dontSendNotification);reviewed_.setToggleState(c.lanReviewed,juce::dontSendNotification);
    formRevision_=c.revision;formSignature_=networkSignature(c);
    port_.setText(juce::String(c.port));heartbeat_.setText(juce::String(c.heartbeatMs));timeout_.setText(juce::String(c.timeoutMs));
    juce::StringArray subnets;for(const auto& subnet:c.allowedSubnets)subnets.add(subnet);subnets_.setText(subnets.joinIntoString(", "));
    for(std::size_t i=0;i<interfaces_.size();++i)if(interfaces_[i].name==c.interfaceName&&interfaces_[i].address==c.bindAddress)interface_.setSelectedId(int(i+1),juce::dontSendNotification);
    if(interface_.getSelectedId()==0&&interfaces_.size()==1)interface_.setSelectedId(1,juce::dontSendNotification);
}
void ClusterSettings::timerCallback()
{
    refreshControlHosts();
    refreshRemoteGrants();
    for(int i=0;i<2;++i){const auto name=translated(i==0?"cluster.pairing.pairingTab":"cluster.pairing.operationsTab");if(tabs_.getTabNames()[i]!=name)tabs_.setTabName(i,name);}
    const auto hostRole=int(bridge_.clusterHostSettings().role);
    if(pairingRole_!=hostRole){pairingRole_=hostRole;invalidatePairing();}
    const auto status=bridge_.clusterStatus(),card=bridge_.clusterService().pairingCard();
    if(!initialized_&&bool(status["initialized"])){populate();initialized_=true;}
    identity_.setText(juce::SystemStats::getComputerName()+" | Node-ID: "+status["nodeId"].toString()+" | "+status["hostRole"].toString(),juce::dontSendNotification);
    const auto hash=card["sha256"].toString();if(ownFingerprint_.getText()!=hash)ownFingerprint_.setText(hash,false);
    const auto configuration=bridge_.clusterService().configuration();if(networkSignature(configuration)==formSignature_)formRevision_=configuration.revision;
    if(pendingTrustId_.isNotEmpty()&&!bool(status["configurationPending"]))
    {
        const auto found=std::find_if(configuration.peers.begin(),configuration.peers.end(),[&](const auto& p){return p.id==pendingTrustId_;});
        if(found!=configuration.peers.end())
        {const bool allowed=std::any_of(configuration.allowedSubnets.begin(),configuration.allowedSubnets.end(),[&](const auto& s){return inSubnet(found->address,s);});card_.clear();fingerprint_.clear();invalidatePairing();feedback_.setText(tr(allowed?"cluster.pairing.trusted":"cluster.multi.trustedBlocked"),juce::dontSendNotification);}
        pendingTrustId_.clear();
    }
    const auto selected=nodes_.getSelectedId();const auto selectedNode=selected>0&&std::size_t(selected)<=nodeIds_.size()?nodeIds_[std::size_t(selected-1)]:juce::String{};const auto rows=status["nodes"];juce::StringArray labels;std::vector<juce::String> nodeIds;
    if(rows.isArray())for(const auto& r:*rows.getArray()){nodeIds.push_back(r["nodeId"].toString());labels.add(r["name"].toString()+" | "+r["address"].toString()+" | "+r["pairingState"].toString()+" | "+r["state"].toString()+(bool(r["allowlistAllowed"])?"":" | "+translated("cluster.multi.notAllowed")));}
    bool changed=nodes_.getNumItems()!=labels.size();for(int i=0;!changed&&i<labels.size();++i)changed=nodes_.getItemText(i)!=labels[i];
    if(changed){nodes_.clear(juce::dontSendNotification);for(int i=0;i<labels.size();++i)nodes_.addItem(labels[i],i+1);const auto found=std::find(nodeIds.begin(),nodeIds.end(),selectedNode);if(!labels.isEmpty())nodes_.setSelectedId(found==nodeIds.end()?1:int(found-nodeIds.begin())+1,juce::dontSendNotification);}nodeIds_=std::move(nodeIds);
    juce::String text="Rolle: "+status["hostRole"].toString()+" | Generation: "+status["hostGeneration"].toString()+" | Host: "+juce::SystemStats::getComputerName()+" / "+juce::SystemStats::getOperatingSystemName()+"\nWorker: integriert; Audioarbeit in OpenDAW-Cluster-Compute\nStatus: "+status["state"].toString()+" | TCP "+status["port"].toString()+(bool(status["listening"])?" lauscht":" geschlossen")+"\nInterface: "+status["interface"].toString()+" | Bind-Adresse: "+status["bind"].toString()+"\nC1-Protokoll "+status["wireMajor"].toString()+"."+status["wireMinor"].toString()+juce::String::fromUTF8(" | gegenseitiges TLS | C2 ausschließlich offline\n");
    if(rows.isArray())for(const auto& node:*rows.getArray())
    {
        const auto capability=node["capabilities"];
        text+="\nCompute: "+node["computeState"].toString()+" | Grund: "+node["computeReason"].toString()+"\nC2 Engine Ist / Soll: "+node["compute"]["engineRevision"].toString()+" / "+node["expectedCompute"]["engineRevision"].toString()+"\nJobversion Ist / Soll: "+node["compute"]["version"].toString()+" / "+node["expectedCompute"]["version"].toString()+" | Worker: "+node["compute"]["worker"].toString()+"\nRessourcenmeldung: "+node["resourceAnnouncementReceived"].toString()+" | MasterSync: "+node["masterSyncState"].toString()+"\nMasterSync-Capabilities: "+bridge::encode(node["authenticatedCapabilities"]["c34MasterSync"])+"\n";

        text+="\n"+node["name"].toString()+" - "+node["state"].toString()+" | "+node["address"].toString()+":"+node["port"].toString()+"\nNode-ID: "+node["nodeId"].toString()+"\nRolle (gepaart / authentifiziert): "+node["authorizedRole"].toString()+" / "+node["authenticatedRole"].toString()+"\nAuthentifiziert: "+node["authenticatedNodeId"].toString()+" | Handshake: "+node["handshake"].toString()+"\nSystem: "+capability["os"].toString()+" / "+capability["architecture"].toString()+" | Version: "+capability["applicationVersion"].toString()+"\nCPU-Kerne: "+capability["cpuCores"].toString()+juce::String::fromUTF8(" | RAM verfügbar/gesamt (Byte): ")+capability["availableRam"].toString()+" / "+capability["totalRam"].toString()+"\nLetzter Heartbeat (UTC-ms): "+node["lastHeartbeatUtcMs"].toString()+" | RTT: "+node["rttMs"].toString()+" ms | Verbindungsversuche: "+node["reconnectAttempts"].toString()+juce::String::fromUTF8("\nC1-Fähigkeiten: Status, Heartbeats | Ausführungs-Slots: 0\nLetzter Fehler: ")+node["lastError"].toString()+"\n";
    }
    text+="\n"+translated("cluster.multi.restartNotice")+"\n"+status["configurationChange"].toString()+"\n";
    if(rows.isArray())for(const auto& node:*rows.getArray())
    {const auto compute=node["compute"],limits=compute["limits"];text+="\n"+node["name"].toString()+" | Registered: "+node["registered"].toString()+" | Trusted: "+node["trusted"].toString()+" | "+node["activationState"].toString()+" | Allowlist: "+(bool(node["allowlistAllowed"])?"allowed":"blocked")+"\nCompute: "+node["computeState"].toString()+" | Slots: "+node["workerSlots"].toString()+" | frei: "+node["freeWorkerSlots"].toString()+" | CPU: "+limits["cpuPercent"].toString()+"% | RAM/Job: "+limits["ramPerJob"].toString()+" | RAM gesamt: "+limits["totalRam"].toString()+"\n";}
    text+="\nWorker-/DAW-Programm: "+juce::File::getSpecialLocation(juce::File::currentExecutableFile).getFullPathName()+"\nCompute: lokal neben diesem Programm; isolierte Kindprozesse\n";
    const auto offline=bridge_.clusterJobsStatus();text+="\nAktiver / autorisierter Master: "+status["projectControl"]["ownerNodeId"].toString()+"\nC2-Jobs: "+juce::String(offline["jobs"].size())+" | lokale Slots frei: "+offline["freeSlots"].toString()+"\n";
    const auto workers=offline["workers"];if(workers.isArray())for(const auto& worker:*workers.getArray()){const auto caps=worker["capabilities"],limits=caps["limits"];text+="Worker "+worker["nodeId"].toString()+" | freie Slots: "+caps["freeSlots"].toString()+" | CPU-Budget: "+limits["cpuPercent"].toString()+"% | RAM/Job: "+limits["ramPerJob"].toString()+" Byte | RAM gesamt: "+limits["totalRam"].toString()+" Byte | Analyse, WAV/FLAC-Rendering | "+(caps["c3Control"].isObject()?"C3-Autorisierung":"C2 ohne C3-Besitzschutz")+"\n";}
    const auto selectedJob=jobs_.getSelectedId();juce::StringArray jobLabels;jobIds_.clear();const auto jobRows=offline["jobs"];if(jobRows.isArray())for(const auto& job:*jobRows.getArray()){jobIds_.push_back(job["jobId"].toString());jobLabels.add(job["jobType"].toString()+" | "+job["state"].toString()+" | "+job["phase"].toString()+" | "+juce::String(int(double(job["progress"])*100))+"% | "+job["jobId"].toString());text+="\n"+jobLabels[jobLabels.size()-1]+"\nWorker: "+job["workerId"].toString()+"\nLetzter Fehler: "+job["error"].toString()+"\n";}
    bool jobsChanged=jobs_.getNumItems()!=jobLabels.size();for(int i=0;!jobsChanged&&i<jobLabels.size();++i)jobsChanged=jobs_.getItemText(i)!=jobLabels[i];if(jobsChanged){jobs_.clear(juce::dontSendNotification);for(int i=0;i<jobLabels.size();++i)jobs_.addItem(jobLabels[i],i+1);if(!jobLabels.isEmpty())jobs_.setSelectedId(std::clamp(selectedJob,1,jobLabels.size()),juce::dontSendNotification);}
    const auto sync=bridge_.clusterMasterSyncStatus();
    text+="\nLive audio (network return; offline jobs separate):\n"+bridge::encode(sync["liveAudio"])+"\nWorker DSP:\n"+bridge::encode(sync["processing"])+"\n";
    if(sync["couplingError"].toString().isNotEmpty())text+="\nKopplung: "+translated(("cluster.sync."+sync["couplingError"].toString()).toRawUTF8());
    if(bridge_.clusterHostSettings().couplingStrategy==2 && bridge_.clusterHostSettings().role==HostRole::worker && operations_.isShowing() && !couplingPrompt_ && sync["offers"].isArray())
    {
        juce::String signature;for(const auto& offer:*sync["offers"].getArray())signature+=offer["id"].toString()+":"+offer["generation"].toString()+";";
        if(signature.isNotEmpty() && !couplingSeen_.contains(signature))
        {
            if(couplingSeen_.size()>=128)couplingSeen_.erase(couplingSeen_.begin());couplingSeen_.insert(signature);couplingPrompt_=true;
            juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Neue Host-Masterspur-Angebote")
                .withMessage(juce::String(sync["offers"].size())+juce::String::fromUTF8(" kompatible Angebote von bereits authentifizierten Hosts. Zielspur im nächsten Schritt auswählen. Bestehende Kopplungen werden nicht ersetzt."))
                .withButton(l10n::tr("cluster.binding.choose").render()).withButton(juce::String::fromUTF8("Später")),[safe=juce::Component::SafePointer<ClusterSettings>(this)](int answer){if(!safe)return;safe->couplingPrompt_=false;if(answer==1)safe->acceptMasterOffer();});
        }
    }
    bindingAllow_.setEnabled(bridge_.clusterHostSettings().role==HostRole::worker && selectedNode.isNotEmpty());bindingRevoke_.setEnabled(bridge_.clusterHostSettings().role==HostRole::worker);
    if(bridge_.autoBindingPermission(selectedNode))text+="\n"+translated("hotfix.binding.authorized");
    syncAccept_.setEnabled(bridge_.clusterHostSettings().role==HostRole::worker && sync["offers"].size()>0);
    if(sync["channels"].isArray())for(const auto& channel:*sync["channels"].getArray())
        text+="\n"+translated("cluster.sync.masterTrack")+" "+channel["track"].toString()+" | "+l10n::Localization::instance().translate("cluster.sync."+channel["state"].toString())+" | "+channel["peer"].toString();
    if(int(sync["conflicts"])>0)text+="\n"+translated("cluster.sync.conflict")+"\n"+sync["conflictDirectory"].toString();
    if(status_.getText()!=text)status_.setText(text,false);
    const bool worker=bridge_.clusterHostSettings().role==HostRole::worker;
    workerStart_.setEnabled(worker&&initialized_&&!bool(status["enabled"]));workerStop_.setEnabled(worker&&bool(status["enabled"]));workerRestart_.setEnabled(worker&&initialized_);
    analysis_.setEnabled(!worker);render_.setEnabled(!worker);retry_.setEnabled(!worker);
    copy_.setEnabled(card.isObject());copyFingerprint_.setEnabled(card.isObject()&&fingerprintValid(hash));apply_.setEnabled(initialized_&&!bool(status["configurationPending"]));add_.setEnabled(initialized_&&!bool(status["configurationPending"]));error_.setText(localError_.isNotEmpty()?localError_:status["configurationError"].toString().isNotEmpty()?status["configurationError"].toString():status["lastError"].toString(),juce::dontSendNotification);
    pairingError_.setText(error_.getText(),juce::dontSendNotification);
}
void ClusterSettings::apply()
{
    localError_.clear();
    auto c=bridge_.clusterService().configuration();if(c.revision!=formRevision_){populate();showError(translated("cluster.multi.stale"));return;}c.enabled=enabled_.getToggleState();c.lanReviewed=reviewed_.getToggleState();c.port=port_.getText().getIntValue();c.heartbeatMs=heartbeat_.getText().getIntValue();c.timeoutMs=timeout_.getText().getIntValue();
    c.allowedSubnets.clear();for(const auto& s:juce::StringArray::fromTokens(subnets_.getText(),",",""))if(s.trim().isNotEmpty())c.allowedSubnets.push_back(s.trim());
    const auto selected=interface_.getSelectedId()-1;if(selected>=0&&std::size_t(selected)<interfaces_.size()){c.interfaceName=interfaces_[std::size_t(selected)].name;c.bindAddress=interfaces_[std::size_t(selected)].address;}
    if(bridge_.clusterHostSettings().role==HostRole::standalone&&c.enabled){showError(juce::String::fromUTF8("Zuerst Master-Host oder Worker-Host ausdrücklich bestätigen"));return;}
    const auto error=validateConfiguration(c,bridge_.clusterHostSettings().role==HostRole::worker?Role::worker:Role::controller,interfaces_);if(error.isNotEmpty()){showError(error);return;}if(commitConfiguration(c)){formSignature_=networkSignature(c);}
}
void ClusterSettings::add()
{
    localError_.clear();
    Json card;Peer peer;juce::String error;
    if(!inspectPairing(peer))return;
    if(!independent_.getToggleState()){showError(translated("cluster.pairing.confirmIndependent"));return;}
    const auto fingerprint=fingerprint_.getText().trim();
    if(!fingerprintValid(fingerprint)||fingerprint.toLowerCase()!=peer.fingerprint){showError(translated("cluster.pairing.hashMismatch"));return;}
    if(!decode(card_.getText(),card)||!confirmPeer(card,bridge_.clusterHostSettings().role==HostRole::worker?Role::controller:Role::worker,fingerprint,address_.getText().trim(),peer,error)){showError(translated("cluster.pairing.invalidAddress"));return;}
    if(peer.id==bridge_.localNodeId()){showError(translated("cluster.pairing.self"));return;}
    const auto c=bridge_.clusterService().configuration();if(c.peers.size()>=(bridge_.clusterHostSettings().role==HostRole::worker?1:maxNodes)||std::any_of(c.peers.begin(),c.peers.end(),[&](const auto& p){return p.id==peer.id||p.address==peer.address;})){showError(translated("cluster.pairing.duplicate"));return;}
    const auto epoch=bridge_.epoch();const auto role=bridge_.clusterHostSettings().role;const auto revision=pairingRevision_;const auto configurationRevision=c.revision;
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(translated("cluster.pairing.trustTitle"))
        .withMessage(translated("cluster.pairing.warning")+"\n\n"+peer.name+"\n"+peer.id+"\n"+peer.address+"\n"+juce::String(role==HostRole::worker?"Master-Host":"Worker-Host")+"\nSHA-256: "+peer.fingerprint)
        .withButton(translated("cluster.pairing.trustAction")).withButton(translated("cluster.pairing.cancel")),[safe=juce::Component::SafePointer<ClusterSettings>(this),peer,epoch,role,revision,configurationRevision](int result)mutable
        {
            if(!safe||result!=1)return;
            if(safe->bridge_.epoch()!=epoch||safe->bridge_.clusterHostSettings().role!=role||safe->pairingRevision_!=revision){safe->showError(translated("cluster.pairing.changed"));return;}
            auto next=safe->bridge_.clusterService().configuration();
            if(next.revision!=configurationRevision){safe->showError(translated("cluster.multi.stale"));return;}
            if(next.peers.size()>=(role==HostRole::worker?1:maxNodes)||std::any_of(next.peers.begin(),next.peers.end(),[&](const auto& p){return p.id==peer.id||p.address==peer.address;})){safe->showError(translated("cluster.pairing.duplicate"));return;}
            peer.enabled=false;next.peers.push_back(peer);
            if(!safe->commitConfiguration(std::move(next)))return;
            safe->pendingTrustId_=peer.id;
        });
}
void ClusterSettings::peerAction(int action)
{
    auto c=bridge_.clusterService().configuration();const auto index=nodes_.getSelectedId()-1;if(index<0||std::size_t(index)>=nodeIds_.size()){showError(translated("cluster.multi.selectPeer"));return;}
    const auto found=std::find_if(c.peers.begin(),c.peers.end(),[&](const auto& p){return p.id==nodeIds_[std::size_t(index)];});if(found==c.peers.end()){showError(translated("cluster.multi.stale"));return;}
    const bool blocked=action==1&&peerAccessError(c,*found,lanInterfaces()).isNotEmpty();
    if(action==0)c.peers.erase(found);else found->enabled=action==1;if(commitConfiguration(std::move(c))&&blocked)showError(translated("cluster.multi.notAllowed"));
}
bool ClusterSettings::commitConfiguration(Configuration c)
{
    const auto revision=c.revision;
    if(!bridge_.clusterService().configure(std::move(c),revision)){showError(translated("cluster.multi.stale"));return false;}
    localError_.clear();feedback_.setText(tr("cluster.multi.queued"),juce::dontSendNotification);return true;
}
void ClusterSettings::allowSelectedPeer()
{
    auto c=bridge_.clusterService().configuration();const auto i=nodes_.getSelectedId()-1;
    if(i<0||std::size_t(i)>=nodeIds_.size()){showError(translated("cluster.multi.selectPeer"));return;}
    const auto found=std::find_if(c.peers.begin(),c.peers.end(),[&](const auto& p){return p.id==nodeIds_[std::size_t(i)];});
    if(found==c.peers.end()){showError(translated("cluster.multi.stale"));return;}const auto peer=*found;
    const auto interfaces=lanInterfaces();const auto local=std::find_if(interfaces.begin(),interfaces.end(),[&](const auto& l){return l.name==c.interfaceName&&l.address==c.bindAddress;});
    if(!privateIPv4(peer.address)||local==interfaces.end()||!directLanRoute(*local,peer.address)||c.allowedSubnets.size()>=maxNodes){showError(translated("cluster.multi.allowDenied"));return;}
    if(std::any_of(c.allowedSubnets.begin(),c.allowedSubnets.end(),[&](const auto& s){return inSubnet(peer.address,s);})){showError({});return;}
    const auto epoch=bridge_.epoch();const auto revision=c.revision;
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withTitle(translated("cluster.multi.allowTitle")).withMessage(translated("cluster.multi.allowMessage")+"\n\n"+peer.name+"\n"+peer.id+"\n"+peer.address+"/32\nSHA-256: "+peer.fingerprint)
        .withButton(translated("cluster.multi.allowAction")).withButton(translated("cluster.pairing.cancel")),[safe=juce::Component::SafePointer<ClusterSettings>(this),peer,epoch,revision](int result)
        {
            if(!safe||result!=1)return;auto next=safe->bridge_.clusterService().configuration();
            if(safe->bridge_.epoch()!=epoch||next.revision!=revision){safe->showError(translated("cluster.multi.stale"));return;}
            const auto found=std::find_if(next.peers.begin(),next.peers.end(),[&](const auto& p){return p.id==peer.id&&p.address==peer.address&&p.fingerprint==peer.fingerprint;});
            if(found==next.peers.end()){safe->showError(translated("cluster.multi.stale"));return;}
            auto proposed=next;proposed.allowedSubnets.push_back(peer.address+"/32");
            if(peerAccessError(proposed,peer,lanInterfaces()).isNotEmpty()){safe->showError(translated("cluster.multi.allowDenied"));return;}
            safe->commitConfiguration(std::move(proposed));
        });
}
void ClusterSettings::resized()
{
    tabs_.setBounds(getLocalBounds());
    auto control=remoteControl_.getLocalBounds().reduced(16);controlTitle_.setBounds(control.removeFromTop(30));controlHint_.setBounds(control.removeFromTop(80));controlHosts_.setBounds(control.removeFromTop(34));
    for(auto* c:std::initializer_list<juce::Component*>{&controlView_,&controlEdit_,&controlCritical_,&controlFiles_,&controlPersist_,&controlRestore_,&controlSave_,&controlRevoke_})c->setBounds(control.removeFromTop(34));
    controlFeedback_.setBounds(control.removeFromTop(90));
    auto remote=remotePlugins_.getLocalBounds().reduced(16);remoteTitle_.setBounds(remote.removeFromTop(28));remoteApproval_.setBounds(remote.removeFromTop(32));remoteHint_.setBounds(remote.removeFromTop(70));remoteGrants_.setBounds(remote.removeFromTop(32));remoteRevoke_.setBounds(remote.removeFromTop(32));remoteAutoOpen_.setBounds(remote.removeFromTop(32));remoteFps_.setBounds(remote.removeFromTop(32));remoteScale_.setBounds(remote.removeFromTop(32));remoteFeedback_.setBounds(remote.removeFromTop(36));
    remoteActive_.setBounds(remote.removeFromTop(94));
    content_.setSize(std::max(940,viewport_.getWidth()-viewport_.getScrollBarThickness()),1100);
    auto r=content_.getLocalBounds().reduced(12);title_.setBounds(r.removeFromTop(30));ownLabel_.setBounds(r.removeFromTop(24));identity_.setBounds(r.removeFromTop(30));
    auto row=r.removeFromTop(32);copyFingerprint_.setBounds(row.removeFromRight(190).reduced(3,0));ownFingerprint_.setBounds(row);
    row=r.removeFromTop(32);copy_.setBounds(row.removeFromLeft(row.getWidth()/2).reduced(2,0));savePairing_.setBounds(row.reduced(2,0));feedback_.setBounds(r.removeFromTop(28));row=r.removeFromTop(32);enabled_.setBounds(row.removeFromLeft(190));reviewed_.setBounds(row);
    limitsLabel_.setBounds(r.removeFromTop(24));row=r.removeFromTop(32);role_.setBounds(row.removeFromLeft(170));slots_.setBounds(row.removeFromLeft(55).reduced(3,0));cpu_.setBounds(row.removeFromLeft(55).reduced(3,0));ram_.setBounds(row.removeFromLeft(85).reduced(3,0));totalRam_.setBounds(row.removeFromLeft(85).reduced(3,0));roleApply_.setBounds(row);
    row=r.removeFromTop(32);workerStart_.setBounds(row.removeFromLeft(190));workerStop_.setBounds(row.removeFromLeft(190));workerRestart_.setBounds(row.removeFromLeft(220));
    row=r.removeFromTop(32);workerOutputLabel_.setBounds(row.removeFromLeft(250));workerOutput_.setBounds(row);
    networkLabel_.setBounds(r.removeFromTop(24));row=r.removeFromTop(30);interface_.setBounds(row.removeFromLeft(390));port_.setBounds(row.removeFromLeft(80).reduced(4,0));subnets_.setBounds(row);
    timingLabel_.setBounds(r.removeFromTop(24));row=r.removeFromTop(30);heartbeat_.setBounds(row.removeFromLeft(100));timeout_.setBounds(row.removeFromLeft(100).reduced(4,0));apply_.setBounds(row.removeFromLeft(240));
    r.removeFromTop(8);pairingLabel_.setBounds(r.removeFromTop(26));remoteFieldsLabel_.setBounds(r.removeFromTop(24));row=r.removeFromTop(32);address_.setBounds(row.removeFromLeft(150));remoteFingerprint_.setBounds(row.reduced(4,0));
    trustFieldsLabel_.setBounds(r.removeFromTop(24));row=r.removeFromTop(32);pasteFingerprint_.setBounds(row.removeFromRight(125).reduced(3,0));fingerprint_.setBounds(row);
    pairingError_.setBounds(r.removeFromTop(48));card_.setBounds(r.removeFromTop(100));row=r.removeFromTop(34);pasteJson_.setBounds(row.removeFromLeft(190).reduced(2,1));openPairing_.setBounds(row.removeFromLeft(240).reduced(2,1));verify_.setBounds(row.reduced(2,1));
    preview_.setBounds(r.removeFromTop(112));independent_.setBounds(r.removeFromTop(38));add_.setBounds(r.removeFromTop(32));
    operations_.setSize(std::max(940,operationsViewport_.getWidth()-operationsViewport_.getScrollBarThickness()),std::max(760,operationsViewport_.getHeight()));
    r=operations_.getLocalBounds().reduced(12);
    nodesLabel_.setBounds(r.removeFromTop(26));row=r.removeFromTop(32);remove_.setBounds(row.removeFromRight(120));disconnect_.setBounds(row.removeFromRight(120));connect_.setBounds(row.removeFromRight(120));nodes_.setBounds(row);
    allowPeer_.setBounds(r.removeFromTop(32));couplingStrategy_.setBounds(r.removeFromTop(32));couplingHint_.setBounds(r.removeFromTop(32));syncAccept_.setBounds(r.removeFromTop(32));bindingAllow_.setBounds(r.removeFromTop(32));bindingRevoke_.setBounds(r.removeFromTop(32));error_.setBounds(r.removeFromTop(60));row=r.removeFromTop(32);execution_.setBounds(row.removeFromLeft(300));analysis_.setBounds(row.removeFromLeft(210));render_.setBounds(row.removeFromLeft(230));reconnect_.setBounds(row);
    jobs_.setBounds(r.removeFromTop(30));row=r.removeFromTop(30);cancel_.setBounds(row.removeFromLeft(180));retry_.setBounds(row.removeFromLeft(240));save_.setBounds(row.removeFromLeft(200));status_.setBounds(r);
}
void ClusterSettings::refreshControlHosts()
{
    if(controlHosts_.isPopupActive())return;
    const auto nodes=bridge_.clusterStatus()["nodes"];juce::StringArray ids,labels;
    if(nodes.isArray())for(const auto& row:*nodes.getArray())if(row["nodeId"].toString()!=bridge_.localNodeId())
    {ids.add(row["nodeId"].toString());labels.add(row["name"].toString()+" | "+row["nodeId"].toString().substring(0,8)+(bool(row["online"])?" | verbunden":" | offline"));}
    bool changed=ids!=controlHostIds_ || labels.size()!=controlHosts_.getNumItems();for(int i=0;!changed&&i<labels.size();++i)changed=labels[i]!=controlHosts_.getItemText(i);
    if(!changed)return;
    const int old=controlHosts_.getSelectedId()-1;const auto peer=old>=0&&old<controlHostIds_.size()?controlHostIds_[old]:juce::String{};
    controlHosts_.clear(juce::dontSendNotification);controlHostIds_=ids;for(int i=0;i<labels.size();++i)controlHosts_.addItem(labels[i],i+1);
    if(!ids.isEmpty())controlHosts_.setSelectedId(ids.contains(peer)?ids.indexOf(peer)+1:1,juce::dontSendNotification);loadControlHost();
}
void ClusterSettings::loadControlHost()
{
    const int at=controlHosts_.getSelectedId()-1;const auto peer=at>=0&&at<controlHostIds_.size()?controlHostIds_[at]:juce::String{};
    bool view=true,persist=false,restore=false;unsigned groups{};juce::String pin;
    const auto grants=bridge_.remotePermissionStatus();for(const auto& row:*grants.getArray())if(row["peer"].toString()==peer){view=bool(row["view"]);groups=unsigned(int(row["groups"]));persist=bool(row["saved"]);restore=bool(row["restore"]);pin=row["fingerprint"].toString();}
    controlView_.setToggleState(view,juce::dontSendNotification);controlEdit_.setToggleState((groups&159)==159,juce::dontSendNotification);controlCritical_.setToggleState(bool(groups&64),juce::dontSendNotification);controlFiles_.setToggleState(bool(groups&32),juce::dontSendNotification);
    controlPersist_.setToggleState(persist,juce::dontSendNotification);controlRestore_.setToggleState(restore,juce::dontSendNotification);
    controlSave_.setEnabled(peer.isNotEmpty());controlRevoke_.setEnabled(peer.isNotEmpty());controlFeedback_.setText(pin.isEmpty()?"Nur Lesezugriff: keine gespeicherte Bearbeitungsfreigabe":"Zertifikat SHA-256: "+pin,juce::dontSendNotification);
}
void ClusterSettings::refreshRemoteGrants()
{
    juce::StringArray active;
    for(const auto& editor:bridge_.activeRemoteEditors())
    {
        const auto scope=editor.approval=="persistent"?"Dauerhaft":editor.approval=="session"?"Sitzung":"Einmalig";
        active.add(juce::String(scope)+" | "+juce::String(editor.host)+" | "+juce::String(editor.name)
                   +" | Slot "+juce::String(juce::int64(editor.slot)));
    }
    const auto status=active.isEmpty()?juce::String("Keine aktive Fensterfreigabe"):active.joinIntoString("\n");
    if(remoteActive_.getText()!=status)remoteActive_.setText(status,false);
    const auto keys=bridge_.remotePluginPreferences().entries();if(keys==remoteGrantKeys_)return;
    remoteGrantKeys_=keys;remoteGrants_.clear(juce::dontSendNotification);
    for(int i=0;i<keys.size();++i)remoteGrants_.addItem(keys[i].replace("\n"," | "),i+1);
    if(!keys.isEmpty())remoteGrants_.setSelectedId(1,juce::dontSendNotification);
    remoteRevoke_.setEnabled(!keys.isEmpty());
}
void ClusterSettings::acceptMasterOffer()
{
    const auto state=bridge_.clusterMasterSyncStatus();const auto offers=state["offers"],submixes=state["submixes"];
    if(!offers.isArray())return;
    const auto projectGeneration=bridge_.clusterProjectGeneration(),revision=bridge_.clusterProjectRevision();
    struct Choice {juce::String id,generation;model::ObjectId track{};juce::String description;};std::vector<Choice> choices;
    juce::PopupMenu menu;menu.addSectionHeader(translated("cluster.sync.acceptWarning"));
    for(const auto& offer:*offers.getArray())
    {
        juce::PopupMenu targets;int saved{};
        if(submixes.isArray())for(const auto& target:*submixes.getArray())if(target["link"]==offer["id"])++saved;
        if(saved>1){menu.addItem("Mehrdeutige gespeicherte Kopplung: "+offer["name"].toString(),false,{},{});continue;}
        if(!saved){choices.push_back({offer["id"].toString(),offer["generation"].toString(),0,offer["name"].toString()+" | Host "+offer["peer"].toString()+" -> "+translated("cluster.sync.newSubmix")});targets.addItem(int(choices.size()),translated("cluster.sync.newSubmix"));}
        if(submixes.isArray())for(const auto& target:*submixes.getArray())
        {
            std::uint64_t track{};if(!unsignedId(target["track"],track))continue;
            if(target["link"].toString().isNotEmpty() && target["link"]!=offer["id"])continue;
            if(saved && target["link"]!=offer["id"])continue;
            choices.push_back({offer["id"].toString(),offer["generation"].toString(),track,offer["name"].toString()+" | Host "+offer["peer"].toString()+" -> "+target["name"].toString()});targets.addItem(int(choices.size()),target["name"].toString()+(target["link"].toString().isNotEmpty()?" (gespeicherte Zuordnung)":""));
        }
        menu.addSubMenu(offer["name"].toString()+" | "+offer["peer"].toString(),targets);
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(syncAccept_),[safe=juce::Component::SafePointer<ClusterSettings>(this),choices,projectGeneration,revision](int choice)
    {
        if(!safe || choice<1 || std::size_t(choice)>choices.size())return;const auto& c=choices[std::size_t(choice-1)];
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Host-Masterspur koppeln")
            .withMessage(c.description+juce::String::fromUTF8("\n\nDiese konkrete Zuordnung bestätigen? Vorhandene Spur-Inhalte werden vor der ersten Synchronisierung als Konfliktprojekt gesichert."))
            .withButton(l10n::tr("cluster.binding.confirm").render()).withButton("Abbrechen"),[safe,c,projectGeneration,revision](int answer)
        {
            if(!safe || answer!=1)return;
            if(safe->bridge_.clusterProjectGeneration()!=projectGeneration || safe->bridge_.clusterProjectRevision()!=revision){safe->showError(l10n::tr("cluster.binding.stale").render());return;}
            const auto error=safe->bridge_.clusterMasterSync().accept(c.id,c.track,c.generation);
            safe->showError(error.isEmpty()?juce::String{}:error=="duplicate"?juce::String::fromUTF8("Diese Host-Masterspur ist bereits gekoppelt. Vorhandene Zuordnung zuerst ausdrücklich lösen."):l10n::Localization::instance().translate("cluster.sync."+error));
        });
    });
}
void ClusterSettings::invalidatePairing()
{
    ++pairingRevision_;independent_.setToggleState(false,juce::dontSendNotification);
    feedback_.setText({},juce::dontSendNotification);
}
void ClusterSettings::focusOfChildComponentChanged(FocusChangeType)
{
    const auto* focused=juce::Component::getCurrentlyFocusedComponent();
    if(!focused)return;
    const bool pairing=content_.isParentOf(focused);if(!pairing&&!operations_.isParentOf(focused))return;
    auto& viewport=pairing?viewport_:operationsViewport_;auto& content=pairing?content_:operations_;
    const auto bounds=content.getLocalArea(focused,focused->getLocalBounds());const auto view=viewport.getViewArea();
    auto x=view.getX(),y=view.getY();
    if(bounds.getY()<y)y=bounds.getY();else if(bounds.getBottom()>view.getBottom())y=bounds.getBottom()-view.getHeight();
    if(bounds.getX()<x)x=bounds.getX();else if(bounds.getRight()>view.getRight())x=bounds.getRight()-view.getWidth();
    viewport.setViewPosition(std::max(0,x),std::max(0,y));
}
void ClusterSettings::copyPairing(bool fingerprintOnly)
{
    const auto card=bridge_.clusterService().pairingCard();Peer peer;juce::String error;
    const auto role=bridge_.clusterHostSettings().role==HostRole::worker?Role::worker:Role::controller;
    if(!publicFieldsOnly(card)||!parseCard(card,role,peer,error)||peer.id!=bridge_.localNodeId()){showError(translated("cluster.pairing.notReady"));return;}
    const auto text=fingerprintOnly?peer.fingerprint:publicPairingJson();if(text.isEmpty())return;
    writeClipboard(text,tr(fingerprintOnly?"cluster.pairing.hashCopied":"cluster.pairing.jsonCopied"));
}
void ClusterSettings::pasteFingerprint()
{
    readClipboard([this](const juce::String& raw)
    {
        if(raw.getNumBytesAsUTF8()>256||!fingerprintValid(raw.trim())){showError(translated("cluster.pairing.invalidHash"));return;}
        fingerprint_.setText(raw.trim(),false);invalidatePairing();showError({});feedback_.setText(tr("cluster.pairing.hashPasted"),juce::dontSendNotification);
    });
}
void ClusterSettings::readClipboard(std::function<void(const juce::String&)> action,int attempt,std::uint64_t operation)
{
    if(attempt==0)operation=++clipboardOperation_;
    if(operation!=clipboardOperation_)return;
    const auto text=juce::SystemClipboard::getTextFromClipboard();
    if(text.isNotEmpty()){action(text);return;}
    if(attempt>=10){showError(translated("cluster.pairing.clipboardError"));return;}
    const auto revision=pairingRevision_;
    juce::Timer::callAfterDelay(50,[safe=juce::Component::SafePointer<ClusterSettings>(this),action=std::move(action),attempt,operation,revision]()mutable
    {if(safe&&safe->pairingRevision_==revision)safe->readClipboard(std::move(action),attempt+1,operation);});
}
void ClusterSettings::writeClipboard(const juce::String& text,const l10n::Text& feedback,int attempt,std::uint64_t operation)
{
    if(attempt==0)operation=++clipboardOperation_;
    if(operation!=clipboardOperation_)return;
    // Verify after clipboard listeners have released the OS clipboard. Rewriting
    // on every verification would continually wake clipboard-sync listeners.
    if(attempt>0&&juce::SystemClipboard::getTextFromClipboard()==text){showError({});feedback_.setText(feedback,juce::dontSendNotification);return;}
    if(attempt>=10){showError(translated("cluster.pairing.clipboardError"));return;}
    if(attempt%3==0)juce::SystemClipboard::copyTextToClipboard(text);
    juce::Timer::callAfterDelay(50,[safe=juce::Component::SafePointer<ClusterSettings>(this),text,feedback,attempt,operation]
    {if(safe)safe->writeClipboard(text,feedback,attempt+1,operation);});
}
bool ClusterSettings::importPairing(const juce::String& text)
{
    Json card;Peer peer;juce::String error;
    if(!validatePairingText(text,bridge_.clusterHostSettings().role==HostRole::worker?Role::controller:Role::worker,card,peer,error)){showError(error);return false;}
    if(peer.id==bridge_.localNodeId()){showError(translated("cluster.pairing.self"));return false;}
    auto suggestions=juce::StringArray::fromTokens(subnets_.getText(),",","");suggestions.trim();suggestions.removeEmptyStrings();
    auto selected=interface_.getSelectedId()-1;
    if(card["address"].isString())
    {
        const auto address=card["address"].toString();
        for(const auto& value:suggestions)if(!inSubnet(value.upToFirstOccurrenceOf("/",false,false),value)||!privateIPv4(value.upToFirstOccurrenceOf("/",false,false).upToLastOccurrenceOf(".",true,false)+"1")){showError(translated("cluster.pairing.invalidCidrs"));return false;}
        if(!suggestions.contains(address+"/32"))
        {if(suggestions.size()>=int(maxNodes)){showError(translated("cluster.pairing.cidrLimit"));return false;}suggestions.add(address+"/32");}
        // Suggest a real local interface with a direct route, never the
        // imported peer address as a local bind address. Apply remains explicit.
        if(selected<0 || std::size_t(selected)>=interfaces_.size() || !directLanRoute(interfaces_[std::size_t(selected)],address))
        {selected=-1;for(std::size_t i=0;i<interfaces_.size();++i)if(directLanRoute(interfaces_[i],address)){selected=int(i);break;}}
        if(selected<0){showError(translated("cluster.pairing.noRoute"));return false;}
    }
    card_.setText(encode(card),false);fingerprint_.setText({},false);
    address_.setText(card["address"].toString(),false);remoteFingerprint_.setText(peer.fingerprint,false);
    subnets_.setText(suggestions.joinIntoString(", "),false);
    if(selected>=0)interface_.setSelectedId(selected+1,juce::dontSendNotification);
    invalidatePairing();return inspectPairing(peer);
}
bool ClusterSettings::inspectPairing(Peer& peer)
{
    Json card;juce::String error;
    if(!validatePairingText(card_.getText(),bridge_.clusterHostSettings().role==HostRole::worker?Role::controller:Role::worker,card,peer,error)){showError(error);return false;}
    if(peer.id==bridge_.localNodeId()){showError(translated("cluster.pairing.self"));return false;}
    remoteFingerprint_.setText(peer.fingerprint,false);
    showError({});
    preview_.setText(tr("cluster.pairing.preview",{{"name",peer.name},{"id",peer.id},{"role",card["role"].toString()},{"os",card["os"].toString()},{"hash",peer.fingerprint},{"address",card["address"].toString()}}),juce::dontSendNotification);
    return true;
}
bool ClusterSettings::importPairingFile(const juce::File& file)
{
    std::error_code ec;
    if(!file.hasFileExtension("json")||!std::filesystem::is_regular_file(std::filesystem::u8path(file.getFullPathName().toStdString()),ec)||ec){showError(translated("cluster.pairing.fileError"));return false;}
    juce::FileInputStream stream(file);
    if(!stream.openedOk()){showError(translated("cluster.pairing.fileError"));return false;}
    if(stream.getTotalLength()>pairingLimit){showError(translated("cluster.pairing.tooLarge"));return false;}
    juce::MemoryBlock bytes;stream.readIntoMemoryBlock(bytes,pairingLimit+1);
    if(bytes.getSize()>pairingLimit){showError(translated("cluster.pairing.tooLarge"));return false;}
    const auto* data=static_cast<const char*>(bytes.getData());
    if(bytes.getSize()==0||!juce::CharPointer_UTF8::isValidString(data,int(bytes.getSize()))||std::memchr(data,0,bytes.getSize())){showError(translated("cluster.pairing.invalidJson"));return false;}
    return importPairing(juce::String::fromUTF8(data,int(bytes.getSize())));
}
void ClusterSettings::openPairingFile()
{
    pairingChooser_=std::make_unique<juce::FileChooser>(translated("cluster.pairing.open"),juce::File{},"*.json");
    pairingChooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe=juce::Component::SafePointer<ClusterSettings>(this)](const juce::FileChooser& chooser)
    {if(safe&&chooser.getResult()!=juce::File{})safe->importPairingFile(chooser.getResult());});
}
juce::String ClusterSettings::publicPairingJson()
{
    // Read the confirmed host settings, never the unconfirmed role combobox.
    auto card=bridge_.clusterService().pairingCard();Peer peer;juce::String error;
    const auto role=bridge_.clusterHostSettings().role==HostRole::worker?Role::worker:Role::controller;
    if(!card.isObject()){showError(translated("cluster.pairing.notReady"));return {};}
    card.getDynamicObject()->setProperty("os",juce::SystemStats::getOperatingSystemName());
    const auto selected=interface_.getSelectedId()-1;const auto current=lanInterfaces();
    if(selected<0||std::size_t(selected)>=interfaces_.size()){showError(translated("cluster.pairing.selectInterface"));return {};}
    const auto& choice=interfaces_[std::size_t(selected)];
    const auto local=std::find_if(current.begin(),current.end(),[&](const auto& i){return i.name==choice.name&&i.address==choice.address;});
    if(local==current.end()){showError(translated("cluster.pairing.selectInterface"));return {};}
    card.getDynamicObject()->setProperty("address",local->address);card.getDynamicObject()->setProperty("interface",local->name);
    const auto text=encode(card);Json parsed;
    if(!validatePairingText(text,role,parsed,peer,error)||peer.id!=bridge_.localNodeId())
    {showError(translated("cluster.pairing.notReady"));return {};}
    return text;
}
juce::String ClusterSettings::pairingFileName(const juce::String& host,HostRole role)
{
    juce::String name;
    for(auto c:host.substring(0,80))name+=c<32||juce::String("<>:\"/\\|?*").containsChar(c)?juce::String("_"):juce::String::charToString(c);
    name=name.trim().trimCharactersAtEnd(". ");if(name.isEmpty())name="OpenDAW";
    while(name.getNumBytesAsUTF8()>180)name=name.dropLastCharacters(1);
    return name+"-"+(role==HostRole::worker?"Worker":role==HostRole::master?"Master":"Standalone")+".json";
}
void ClusterSettings::savePairingFile()
{
    if(pairingSavePending_)return;const auto text=publicPairingJson();if(text.isEmpty())return;
    const auto name=pairingFileName(juce::SystemStats::getComputerName(),bridge_.clusterHostSettings().role);
    pairingSavePending_=true;savePairing_.setEnabled(false);
    pairingSaveChooser_=std::make_unique<juce::FileChooser>(translated("cluster.pairing.save"),juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(name),"*.json",true);
    // The explicit confirmation below also covers a .json suffix added after
    // selection. Do not rely on a platform dialog's extension/overwrite policy.
    pairingSaveChooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles,[safe=juce::Component::SafePointer<ClusterSettings>(this),text](const juce::FileChooser& chooser)
    {if(safe)safe->finishPairingSave(chooser.getResult(),text);});
}
void ClusterSettings::finishPairingSave(const juce::File& chosen,const juce::String& text)
{
    if(chosen==juce::File{}){pairingSavePending_=false;savePairing_.setEnabled(true);return;}
    const auto target=chosen.getFileExtension().isEmpty()?chosen.withFileExtension(".json"):chosen;
    if(target.existsAsFile())
    {
        juce::AlertWindow::showAsync(juce::MessageBoxOptions().withTitle(translated("cluster.pairing.overwriteTitle"))
            .withMessage(l10n::Localization::instance().translate("cluster.pairing.overwriteMessage",{{"name",target.getFileName()}}))
            .withButton(translated("cluster.pairing.overwrite")).withButton(translated("cluster.pairing.cancel")),
            [safe=juce::Component::SafePointer<ClusterSettings>(this),target,text](int result)
            {if(safe){safe->pairingSavePending_=false;safe->savePairing_.setEnabled(true);if(result==1)safe->writePairingFile(target,text,true);}});
        return;
    }
    pairingSavePending_=false;savePairing_.setEnabled(true);writePairingFile(target,text,false);
}
bool ClusterSettings::writePairingFile(const juce::File& target,const juce::String& text,bool overwriteConfirmed)
{
    if(text!=publicPairingJson()){showError(translated("cluster.pairing.exportChanged"));return false;}
    auto failed=[&]{showError(translated("cluster.pairing.saveError"));return false;};
    if(text.isEmpty()||!target.hasFileExtension("json")||!target.getParentDirectory().isDirectory()
        ||target.isDirectory()||(target.exists()&&(!overwriteConfirmed||!target.hasWriteAccess())))return failed();
    juce::TemporaryFile temporary(target,juce::TemporaryFile::useHiddenFile);
    {
        juce::FileOutputStream stream(temporary.getFile());
        if(!stream.openedOk()||!stream.write(text.toRawUTF8(),text.getNumBytesAsUTF8()))return failed();
        stream.flush();if(stream.getStatus().failed())return failed();
    }
    // Publish only the complete UTF-8 bytes. No BOM, trailing hash or other text.
    if(temporary.getFile().getSize()!=juce::int64(text.getNumBytesAsUTF8())||(!overwriteConfirmed&&target.exists()))return failed();
    // Unlike JUCE's POSIX move helper, rename has no copy-on-failure fallback
    // that could leave a partially written destination on an external volume.
    std::error_code ec;
    std::filesystem::rename(std::filesystem::u8path(temporary.getFile().getFullPathName().toStdString()),
        std::filesystem::u8path(target.getFullPathName().toStdString()),ec);if(ec)return failed();
    showError({});feedback_.setText(tr("cluster.pairing.saved",{{"path",target.getFullPathName()}}),juce::dontSendNotification);return true;
}
void ClusterSettings::submitJob(bool render)
{
    localError_.clear();juce::String worker="local";const auto mode=execution_.getSelectedId();const auto capabilities=bridge_.clusterJobsStatus()["workers"];
    const auto nodes=bridge_.clusterStatus()["nodes"];
    auto compatible=[&](const juce::String& id){if(nodes.isArray())for(const auto& node:*nodes.getArray())if(node["nodeId"].toString()==id)return bool(node["online"])&&bool(node["computeCompatible"]);return false;};
    if(mode==3){const auto selected=nodes_.getSelectedId()-1;if(selected<0||std::size_t(selected)>=nodeIds_.size()||!compatible(nodeIds_[std::size_t(selected)])){showError(translated("cluster.multi.selectPeer"));return;}worker=nodeIds_[std::size_t(selected)];}
    if(mode==2&&capabilities.isArray())for(const auto& peer:*capabilities.getArray())if(compatible(peer["nodeId"].toString())&&int(peer["capabilities"]["freeSlots"])>0){worker=peer["nodeId"].toString();break;}
    chooser_=std::make_unique<juce::FileChooser>(render?"Gespeichertes Projekt offline rendern (WAV Float32, 48 kHz, Stereo)":"Audiodatei offline analysieren",juce::File{},render?"*.opendaw":"*.wav;*.rf64;*.flac;*.ogg;*.oga;*.mp3;*.aif;*.aiff;*.aifc");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe=juce::Component::SafePointer<ClusterSettings>(this),worker,render,mode](const juce::FileChooser& chooser)
    {
        if(!safe||chooser.getResult()==juce::File{})return;const auto path=std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString());JobRequest request;request.type=render?"render":"analysis";request.worker=worker;request.inputs={path};request.localFallback=mode==2;request.parameters=object({{"pitch",false}});
        if(render){request.parameters=object({{"format","WAV"},{"encoding","float32"},{"sampleRate",48000},{"channels",2},{"region",false},{"tailSeconds",0.0}});request.prepare=[path,worker,options=request.parameters.clone()](JobRequest& target){auto expanded=renderJobRequest(path,worker,options.clone());target.inputs=std::move(expanded.inputs);target.parameters=std::move(expanded.parameters);};}
        request.projectRevision=safe->bridge_.clusterProjectRevision();
        if(safe->bridge_.clusterJobs().submit(std::move(request)).isEmpty())safe->showError(juce::String::fromUTF8("C2-Job abgewiesen: Worker nicht verfügbar oder Warteschlange voll"));
    });
}
void ClusterSettings::saveResult()
{
    const auto index=jobs_.getSelectedId()-1;if(index<0||std::size_t(index)>=jobIds_.size())return;const auto id=jobIds_[std::size_t(index)];const auto source=bridge_.clusterJobs().resultFile(id);if(source.empty()){showError(juce::String::fromUTF8("Abgeschlossenes validiertes Ergebnis auswählen"));return;}
    const bool analysis=bridge_.clusterJobs().get(id)["jobType"].toString()=="analysis";chooser_=std::make_unique<juce::FileChooser>("Validiertes Ergebnis als neue Datei speichern",juce::File{},analysis?"*.json":"*.wav;*.flac");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles,[safe=juce::Component::SafePointer<ClusterSettings>(this),source](const juce::FileChooser& chooser){if(!safe||chooser.getResult()==juce::File{})return;const auto target=std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString());safe->publication_=std::jthread([safe,source,target]{juce::String error;const auto staged=target.parent_path()/(".opendaw-c2-"+juce::Uuid().toString().toStdString());try{std::filesystem::copy_file(source,staged,std::filesystem::copy_options::none);std::filesystem::create_hard_link(staged,target);}catch(...){error="Ergebnis konnte nicht gespeichert werden; Ziel muss neu und beschreibbar sein";}std::error_code ec;std::filesystem::remove(staged,ec);juce::MessageManager::callAsync([safe,error]{if(safe&&error.isNotEmpty())safe->showError(error);});});});
}
}

namespace opendaw::ui
{
void ClusterSettings::changeRole()
{
    auto next=bridge_.clusterHostSettings();next.role=HostRole(role_.getSelectedId()-1);
    next.limits.slots=unsigned(slots_.getText().getIntValue());next.limits.cpuPercent=unsigned(cpu_.getText().getIntValue());
    next.limits.ramPerJob=std::uint64_t(ram_.getText().getLargeIntValue())<<20;next.limits.totalRam=std::uint64_t(totalRam_.getText().getLargeIntValue())<<20;
    const auto epoch=bridge_.epoch();
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withTitle(juce::String::fromUTF8("Cluster-Rolle lokal bestätigen")).withMessage("Rolle: "+juce::String(hostRoleName(next.role))+juce::String::fromUTF8("\nAktive Jobs müssen vorher beendet sein. Die Netzwerkverbindungen werden geschlossen. Eine neue Worker-Verbindung benötigt ausdrückliches Master-Pairing.\nNode-ID und Zertifikat bleiben erhalten.")).withButton(juce::String::fromUTF8("Bestätigen")).withButton("Abbrechen"),[safe=juce::Component::SafePointer<ClusterSettings>(this),next,epoch](int result){if(!safe||result!=1)return;safe->showError(safe->bridge_.setClusterHostSettings(next,epoch,true));safe->initialized_=false;});
}
void ClusterSettings::startWorker()
{
    if(bridge_.clusterHostSettings().role!=HostRole::worker){showError(juce::String::fromUTF8("Zuerst Worker-Host lokal bestätigen"));return;}
    auto config=bridge_.clusterService().configuration();config.enabled=true;
    const auto issue=validateConfiguration(config,Role::worker,lanInterfaces());if(issue.isNotEmpty()){showError(issue);return;}
    commitConfiguration(std::move(config));
}
}
