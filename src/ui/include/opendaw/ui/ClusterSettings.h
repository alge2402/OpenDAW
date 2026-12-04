#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/ui/Localization.h>
#include <thread>
#include <set>
namespace opendaw::ui
{
class ClusterSettings final:public juce::Component,private juce::Timer,private juce::ChangeListener,private juce::FocusChangeListener
{
public:
    explicit ClusterSettings(bridge::Bridge&);
    ~ClusterSettings()override{stopTimer();tabs_.getTabbedButtonBar().removeChangeListener(this);juce::Desktop::getInstance().removeFocusChangeListener(this);}
    void resized()override;
private:
    friend struct ClusterSettingsTestAccess;
    friend struct Hotfix1TestAccess;
    bridge::Bridge& bridge_;bool initialized_{};
    juce::TabbedComponent tabs_{juce::TabbedButtonBar::TabsAtTop};
    juce::Viewport viewport_;
    juce::Component content_;
    juce::Viewport operationsViewport_;
    juce::Component operations_;
    juce::Component remotePlugins_;
    juce::ComboBox remoteApproval_,remoteGrants_,remoteFps_,remoteScale_;
    juce::Label remoteTitle_,remoteHint_,remoteFeedback_;
    juce::TextEditor remoteActive_;
    juce::TextButton remoteRevoke_{"Freigabe widerrufen"};
    juce::ToggleButton remoteAutoOpen_{l10n::tr("cluster.remote.auto_open")};
    juce::StringArray remoteGrantKeys_;
    void refreshRemoteGrants();
    juce::Component remoteControl_;
    juce::ComboBox controlHosts_;
    juce::StringArray controlHostIds_;
    juce::Label controlTitle_,controlHint_,controlFeedback_;
    juce::ToggleButton controlView_{"Remote-Ansicht erlauben"},controlEdit_{"Remote-Bearbeitung erlauben"};
    juce::ToggleButton controlCritical_{u8"Kritische Aktionen erlauben (z. B. Löschen)"},controlFiles_{u8"Projekt speichern und öffnen erlauben"};
    juce::ToggleButton controlPersist_{"Berechtigungen dauerhaft speichern"},controlRestore_{u8"Beim nächsten Start automatisch wiederherstellen"};
    juce::TextButton controlSave_{"Freigabe anwenden"},controlRevoke_{"Berechtigungen widerrufen"};
    void refreshControlHosts();void loadControlHost();
    l10n::Label ownLabel_,preview_,feedback_,pairingError_,remoteFieldsLabel_,trustFieldsLabel_;
    l10n::TextEditor ownFingerprint_,remoteFingerprint_;
    l10n::TextButton copyFingerprint_,pasteFingerprint_,pasteJson_,savePairing_,openPairing_,verify_;
    l10n::ToggleButton independent_;
    std::unique_ptr<juce::FileChooser> pairingChooser_;
    std::unique_ptr<juce::FileChooser> pairingSaveChooser_;
    bool pairingSavePending_{};
    std::uint64_t pairingRevision_{};
    std::uint64_t clipboardOperation_{};
    int pairingRole_{-1};
    std::uint64_t formRevision_{};
    juce::String formSignature_,pendingTrustId_;
    std::vector<juce::String> nodeIds_;
    l10n::TextButton allowPeer_;
    l10n::TextButton syncAccept_{l10n::tr("cluster.sync.accept")};
    juce::TextButton bindingAllow_,bindingRevoke_;
    juce::ComboBox couplingStrategy_;juce::Label couplingHint_;
    bool couplingPrompt_{};std::set<juce::String> couplingSeen_;
    void acceptMasterOffer();
    void allowSelectedPeer();
    bool commitConfiguration(bridge::cluster::Configuration);
    static constexpr int pairingLimit=12288;
    void copyPairing(bool fingerprintOnly);
    void pasteFingerprint();
    void readClipboard(std::function<void(const juce::String&)>,int attempt=0,std::uint64_t operation=0);
    void writeClipboard(const juce::String&,const l10n::Text&,int attempt=0,std::uint64_t operation=0);
    bool importPairing(const juce::String&);
    bool importPairingFile(const juce::File&);
    void openPairingFile();
    juce::String publicPairingJson();
    static juce::String pairingFileName(const juce::String&,bridge::cluster::HostRole);
    void savePairingFile();
    void finishPairingSave(const juce::File&,const juce::String&);
    bool writePairingFile(const juce::File&,const juce::String&,bool overwriteConfirmed);
    bool inspectPairing(bridge::cluster::Peer&);
    void invalidatePairing();
    void focusOfChildComponentChanged(FocusChangeType)override;
    void globalFocusChanged(juce::Component*)override{focusOfChildComponentChanged(focusChangedDirectly);}
    void changeListenerCallback(juce::ChangeBroadcaster*)override{resized();}
    juce::ComboBox role_;
    juce::ComboBox workerOutput_;
    juce::Label workerOutputLabel_;
    juce::Label limitsLabel_;
    juce::TextEditor slots_,cpu_,ram_,totalRam_;
    juce::TextButton roleApply_{juce::String::fromUTF8("Rolle / Limits bestätigen")},workerStart_{"Worker starten"},workerStop_{"Worker stoppen"},workerRestart_{"Worker neu starten"};
    void changeRole();void startWorker();
    std::vector<bridge::cluster::LanInterface> interfaces_;
    l10n::Label title_,identity_,networkLabel_,timingLabel_,pairingLabel_,nodesLabel_,error_;
    juce::ToggleButton enabled_{"Cluster aktivieren"},reviewed_{juce::String::fromUTF8("LAN-Interface, direkte Routen und lokale Firewall geprüft")};
    juce::ComboBox interface_,nodes_;
    l10n::TextEditor port_,subnets_,heartbeat_,timeout_,address_,fingerprint_,card_,status_;
    l10n::TextButton apply_{"Einstellungen anwenden"},copy_,add_,remove_{"Entfernen"},connect_{"Verbinden"},disconnect_{"Trennen"};
    juce::String localError_;
    juce::ComboBox execution_,jobs_;
    juce::TextButton reconnect_{"Wiederverbinden"},analysis_{"Audiodatei analysieren"},render_{"Projekt offline rendern"},cancel_{"Job abbrechen"},retry_{juce::String::fromUTF8("Lokal erneut ausführen")},save_{"Ergebnis speichern"};
    std::unique_ptr<juce::FileChooser> chooser_;
    std::vector<juce::String> jobIds_;
    std::jthread publication_;
    void submitJob(bool render);void saveResult();
    void showError(const juce::String& s)
    {
        localError_=s;error_.setText(s,juce::dontSendNotification);pairingError_.setText(s,juce::dontSendNotification);
        if(s.isNotEmpty()&&tabs_.getCurrentTabIndex()==0&&!viewport_.getViewArea().intersects(pairingError_.getBounds()))
            viewport_.setViewPosition(viewport_.getViewPositionX(),std::max(0,pairingError_.getBottom()-viewport_.getViewHeight()));
    }
    void timerCallback()override;void populate();void apply();void add();void peerAction(int);
};
}
