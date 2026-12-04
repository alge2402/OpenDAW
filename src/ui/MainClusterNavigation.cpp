#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/RemoteHostView.h>

namespace opendaw::ui
{
void MainComponent::chooseClusterHost()
{
    struct Entry {juce::String peer,label;};std::vector<Entry> entries;
    juce::PopupMenu menu;menu.addSectionHeader(l10n::tr("cluster.home.choose_host").render());
    menu.addItem(10000,"Lokal - "+juce::SystemStats::getComputerName(),true,!remoteView_);menu.addSeparator();
    const auto nodes=aiBridge_.clusterStatus()["nodes"];
    if(nodes.isArray())for(const auto& node:*nodes.getArray())if(bool(node["trusted"]) && bool(node["registered"]))
    {
        const auto peer=node["nodeId"].toString();auto label=node["name"].toString();const auto os=node["capabilities"]["os"].toString();
        if(os.isNotEmpty())label+=" ("+os+")";label+=" | "+node["authorizedRole"].toString();
        entries.push_back({peer,label});menu.addItem(int(entries.size()),label+" | "+(bool(node["online"])?"Verbunden":node["state"].toString()),bool(node["online"]));
    }
    if(entries.empty())menu.addItem(999,l10n::tr("cluster.home.no_hosts").render(),false);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&clusterNavigate_),[safe=juce::Component::SafePointer<MainComponent>(this),entries=std::move(entries)](int selected)
    {
        if(!safe)return;
        if(selected==10000){safe->homeNavigate_.onClick();return;}
        if(selected<1 || selected>int(entries.size()))return;
        const auto& entry=entries[std::size_t(selected-1)];const auto error=safe->activateClusterHostContext(entry.peer,entry.label);
        if(error.isNotEmpty()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Cluster-Kontext",error);return;}
    });
}
juce::String MainComponent::activateClusterHostContext(const juce::String& peer,const juce::String& label)
{
    const auto error=aiBridge_.clusterMasterSync().selectRemoteHost(peer);if(error.isNotEmpty())return error;
    const auto safe=juce::Component::SafePointer<MainComponent>(this);
    remoteView_=std::make_unique<RemoteHostView>(aiBridge_,peer,label);remoteView_->setAutomationPreference(workspacePreference_.empty()?std::filesystem::path{}:workspacePreference_.parent_path()/("arranger-automation-"+peer.toStdString()+".json"));remoteView_->onChooseHost=[safe]{if(safe)safe->chooseClusterHost();};addAndMakeVisible(*remoteView_);
    homeNavigate_.setEnabled(true);hostContext_.setText("Cluster: "+label,juce::dontSendNotification);hostContext_.setTooltip(l10n::tr("h3.remote.scope").render());resized();remoteView_->grabKeyboardFocus();return {};
}
bool MainComponent::runClusterRemoteNavigationTest()
{
    if(!mixer_.runHostSelectionSmokeTest())return false;
    const auto preferenceRevision=commands_.snapshot().revision;const auto previousStrategy=aiBridge_.clusterHostSettings().couplingStrategy;
    for(int mode=0;mode<3;++mode)
    {
        if(aiBridge_.setClusterCouplingStrategy(mode).isNotEmpty() || commands_.snapshot().revision!=preferenceRevision)return false;
        bridge::Bridge reopened(commands_,workspacePreference_.parent_path()/"cluster-node-id");
        if(reopened.clusterHostSettings().couplingStrategy!=mode || commands_.snapshot().revision!=preferenceRevision)return false;
    }
    if(aiBridge_.setClusterCouplingStrategy(3).isEmpty() || aiBridge_.setClusterCouplingStrategy(previousStrategy).isNotEmpty() || commands_.snapshot().revision!=preferenceRevision)return false;
    const auto resourceRevision=commands_.snapshot().revision;
    instrumentNavigate_.onClick();
    if(!instrumentWindow_ || commands_.snapshot().revision!=resourceRevision)return false;
    delete instrumentWindow_.getComponent();
    const auto before=commands_.snapshot().master.volume;setSize(1280,900);
    remoteView_=std::make_unique<RemoteHostView>(aiBridge_,juce::Uuid().toString(),"Offline QA host");addAndMakeVisible(*remoteView_);
    homeNavigate_.setEnabled(true);hostContext_.setText("Cluster: Offline QA host",juce::dontSendNotification);resized();
    if(!menuBar_.isEnabled() || menuEnabled(addMidi) || menuEnabled(saveSong) || !menuEnabled(languageSettingsAction) || !menuEnabled(aboutApp)
       || mixer_.isVisible() || !homeNavigate_.isEnabled() || !clusterNavigate_.isVisible())return false;
    const auto pluginRevision=commands_.snapshot().revision;pluginNavigate_.onClick();
    if(!pluginWindow_ || commands_.snapshot().revision!=pluginRevision)return false;
    delete pluginWindow_.getComponent();
    if(dispatch(control::SetMasterParameter{model::MasterParameter::volume,.123}).ok() || commands_.snapshot().master.volume!=before)return false;
    menuItemSelected(addMidi,0);if(commands_.snapshot().trackCount)return false;
    homeNavigate_.onClick();if(remoteView_ || !menuBar_.isEnabled() || !hostContext_.getText().startsWith("Home: "))return false;
    return dispatch(control::SetMasterParameter{model::MasterParameter::volume,.625}).ok() && commands_.snapshot().master.volume==.625;
}
}
