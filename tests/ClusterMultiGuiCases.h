#pragma once
namespace opendaw::ui {
inline void ClusterSettingsTestAccess::multiCase(ClusterSettings& p,bridge::Bridge& bridge,const juce::String& mode,const std::filesystem::path& root)
{
    using namespace bridge;using namespace bridge::cluster;
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    auto pump=[](auto done){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(8);do{juce::MessageManager::getInstance()->runDispatchLoopUntil(5);if(done())return;}while(std::chrono::steady_clock::now()<end);throw std::runtime_error("C3.2 GUI deadline");};
    juce::LookAndFeel::getDefaultLookAndFeel().setUsingNativeAlertWindows(false);
    const auto id=bridge.localNodeId(),pin=bridge.clusterService().pairingCard()["sha256"].toString();
    auto settings=bridge.clusterHostSettings();settings.role=HostRole::master;require(bridge.setClusterHostSettings(settings,bridge.epoch(),true).isEmpty(),"Local master role selection");
    p.initialized_=false;auto& service=bridge.clusterService();pump([&]{return bool(service.status()["initialized"]);});
    Service first(root/"first-public",juce::Uuid().toString(),Role::worker,false),second(root/"second-public",juce::Uuid().toString(),Role::worker,false);
    pump([&]{return bool(first.status()["initialized"])&&bool(second.status()["initialized"]);});
    const auto interfaces=lanInterfaces();require(!interfaces.empty(),"Native LAN interface available for route-checked local GUI fixture");
    const auto local=interfaces.front();std::vector<juce::String> ips;
    // Disabled fixture peers use unassigned test candidates on the selected interface.
    const auto hostPrefix=local.address.upToLastOccurrenceOf(".",true,false);
    for(int octet=20;octet<255 && ips.size()<2;++octet)
    {
        const auto candidate=hostPrefix+juce::String(octet);
        if(local.address!=candidate && directLanRoute(local,candidate))ips.push_back(candidate);
    }
    require(ips.size()>=2,"Two directly reachable LAN addresses for scoped GUI confirmation");
    auto peer=[&](Service& other,const juce::String& ip){Peer result;juce::String error;const auto card=other.pairingCard();require(confirmPeer(card,Role::worker,card["sha256"].toString(),ip,result,error),"Public fixture card and independent pin");result.enabled=false;return result;};
    auto c=service.configuration();c.interfaceName=local.name;c.bindAddress=local.address;c.lanReviewed=true;c.peers={peer(first,ips[0]),peer(second,ips[1])};c.allowedSubnets={ips[0]+"/32"};
    require(service.configure(c,c.revision),"Queue two disabled trusted GUI records");pump([&]{return service.configuration().peers.size()==2&&!bool(service.status()["configurationPending"]);});p.timerCallback();p.tabs_.setCurrentTabIndex(1);p.nodes_.setSelectedId(2,juce::dontSendNotification);
    require(p.nodes_.getNumItems()==2&&p.nodeIds_[1]==c.peers[1].id&&p.allowPeer_.isVisible(),"GUI exposes both workers and scoped allowlist action");
    require(p.nodes_.getItemText(1).contains(l10n::Localization::instance().translate("cluster.multi.notAllowed")),"Blocked IP is visibly distinguished from trust");
    if(mode=="gui")
    {
        auto& localization=l10n::Localization::instance();const auto language=localization.language();
        for(const auto& catalog:localization.catalogs())
        {
            require(localization.setLanguage(catalog.locale),"Select each supported GUI language");
            require(p.copyFingerprint_.getButtonText()==localization.translate("cluster.pairing.copyHash")&&p.allowPeer_.getButtonText()==localization.translate("cluster.multi.allow"),"Existing pairing and new allowlist labels update before language selection returns");
        }
        require(localization.setLanguage(language),"Restore initial GUI language");
        const auto chosen=c.peers[1].id;auto reversed=service.configuration();std::reverse(reversed.peers.begin(),reversed.peers.end());require(service.configure(reversed,reversed.revision),"Reorder current records");pump([&]{return service.configuration().peers[0].id==chosen;});p.timerCallback();
        require(p.nodeIds_[std::size_t(p.nodes_.getSelectedId()-1)]==chosen,"GUI selection follows node identity across reordering");
        const auto image=p.createComponentSnapshot(p.getLocalBounds());juce::FileOutputStream out(juce::File(juce::String::fromUTF8((root/"multi-worker-gui.png").string().c_str())));require(out.openedOk()&&juce::PNGImageFormat().writeImageToStream(image,out),"Render two-worker GUI evidence");return;
    }
    p.allowPeer_.onClick();pump([&]{return juce::Component::getCurrentlyModalComponent()!=nullptr;});auto* dialog=dynamic_cast<juce::AlertWindow*>(juce::Component::getCurrentlyModalComponent());require(dialog!=nullptr,"Allowlist expansion requires explicit local modal confirmation");
    require(service.configuration().allowedSubnets.size()==1,"Opening confirmation never grants access");
    if(mode=="allow_stale")
    {auto newer=service.configuration();newer.peers[0].name="Changed elsewhere";require(service.configure(newer,newer.revision),"Commit concurrent GUI edit");pump([&]{return service.configuration().peers[0].name=="Changed elsewhere";});}
    const auto button=l10n::Localization::instance().translate(mode=="allow_cancel"?"cluster.pairing.cancel":"cluster.multi.allowAction");require(dialog->getButton(button)!=nullptr,"Translated local allow/cancel action");dialog->getButton(button)->triggerClick();pump([&]{return juce::Component::getCurrentlyModalComponent()==nullptr&&!bool(service.status()["configurationPending"]);});
    // Ending the modal component precedes JUCE's asynchronous completion
    // callback. Wait for the actual outcome, not that intermediate idle gap.
    if(mode=="allow_confirm")pump([&]{return service.configuration().allowedSubnets.size()==2;});
    if(mode=="allow_stale")pump([&]{return p.localError_.isNotEmpty();});
    bool drained{};juce::MessageManager::callAsync([&]{drained=true;});pump([&]{return drained;});
    const auto result=service.configuration();
    if(mode=="allow_confirm")require(result.allowedSubnets.size()==2&&result.allowedSubnets[1]==ips[1]+"/32","Only the confirmed exact private /32 is added");
    else require(result.allowedSubnets.size()==1,"Cancellation or stale confirmation never widens access");
    require(!result.enabled&&!result.peers[0].enabled&&!result.peers[1].enabled,"Allowlist edit cannot activate a host or listener");require(bridge.localNodeId()==id&&service.pairingCard()["sha256"].toString()==pin,"GUI edits preserve active node identity and certificate");
}
}
