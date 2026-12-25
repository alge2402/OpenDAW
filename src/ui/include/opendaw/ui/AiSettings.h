#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/bridge/Bridge.h>
#include <opendaw/bridge/Cluster.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class AiSettings final:public juce::Component,private juce::Timer,private juce::ListBoxModel
{
public:
    explicit AiSettings(bridge::Bridge&);
    void resized() override;
    void selectMcpSession(const juce::String& session);
private:
    friend struct Hotfix1TestAccess;
    juce::ComboBox mode_,sessions_,pending_,peers_,profile_,httpClients_;
    l10n::Label sessionTimeoutLabel_;
    l10n::Slider sessionTimeout_;
    l10n::ToggleButton effects_{l10n::tr("plugins.effects_type")},render_{l10n::tr("export.title")},saveProject_{l10n::tr("file.save")},createFiles_{l10n::tr("mcp.profile.create")},overwriteFiles_{l10n::tr("mcp.profile.overwrite")};
    l10n::TextButton revokeClient_{l10n::tr("mcp.profile.revoke")};
    unsigned actionGroups() const;
    unsigned profileFeatures() const;
    void selectProfile(bool applyPreset = true);
    bool grantProfile(bool persist);
    void saveSettingsAndPermissions();
    void syncPolicy();
    l10n::ToggleButton full_{l10n::tr("mcp.permissions.group_mode")},automatic_{l10n::tr("mcp.permissions.cluster_start")},
        recoverProject_{l10n::tr("mcp.permissions.cluster_recovery")},bindings_{l10n::tr("h2.mcp.bindings")};
    l10n::TextButton save_{l10n::tr("mcp.permissions.save")},savePeer_{l10n::tr("mcp.permissions.save_host")},
        revokePeer_{l10n::tr("mcp.permissions.revoke_host")},revokeSession_{l10n::tr("mcp.permissions.revoke_session")};
    bool saveSelectedPeer();
    void loadSelection(const bridge::Json& session, const bridge::Json& peer, const bridge::Json& http);
    void confirmCredentialGrant();
    l10n::Label savedStatus_, generalHeading_, sessionHeading_, savedHeading_, activeStatus_;
    juce::String displayedPermission_;
    bool editingClient_{}, editingPeer_{}, writableSession_{}, editingHttp_{};
    bridge::Json selectedCredential_;
    bool selectedStdio_{};
    juce::StringArray httpIds_;
    l10n::ToggleButton httpExternal_{l10n::tr("mcp.client.external")},httpDestructive_{l10n::tr("mcp.client.destructive")};
    l10n::TextButton issueStdio_{l10n::tr("mcp.stdio.issue")}, issueHttp_{l10n::tr("mcp.http.issue")},copyHttp_{l10n::tr("mcp.http.copy")},
        authorizeHttp_{l10n::tr("mcp.http.authorize")},revokeHttp_{l10n::tr("mcp.http.revoke")};
    l10n::Label httpStatus_;
    juce::String savedMessage_;
    juce::StringArray peerIds_;
    static constexpr unsigned groupBit(unsigned i){return i==6?128u:1u<<i;}
    std::array<l10n::ToggleButton,7> groups_;
    l10n::TextButton grant_,approve_,reject_;
    juce::StringArray sessionIds_,pendingIds_;
    void refreshPermissions(const bridge::Json& permissions, const bridge::Json& saved, const bridge::Json& nodes);
    bridge::Bridge& bridge_;bridge::cluster::Node node_;
    l10n::ToggleButton enabled_{"AI Bridge aktiv (lokales Lesen)"},destructive_{l10n::tr("mcp.destructive")},external_{"Dateizugriffe in freigegebenen Ordnern erlauben"};
    l10n::TextButton directory_{l10n::tr("mcp.add_directory")},remove_{"Ordner entfernen"},clear_{"Alle Ordner widerrufen"},revoke_{"Schreib-Controller widerrufen"};
    l10n::Label heading_,folder_,cluster_;l10n::TextEditor status_;
    class ToolListModel final : public juce::ListBoxModel
    {
        int getNumRows() override;
        juce::String getNameForRow(int row) override;
        void paintListBoxItem(int row, juce::Graphics&, int width, int height, bool selected) override;
    };
    ToolListModel toolListModel_;
    juce::ListBox toolList_{"MCP", &toolListModel_};
    l10n::ToggleButton showTools_{u8"Verfügbare Tools"};
    juce::String folderMessage_;std::vector<std::filesystem::path> roots_;juce::ListBox directories_{"Freigegebene Ordner",this};
    std::unique_ptr<juce::FileChooser> chooser_;
    int getNumRows()override{return int(roots_.size());}
    void paintListBoxItem(int,juce::Graphics&,int,int,bool)override;
    juce::String getTooltipForRow(int)override;
    void apply();void timerCallback()override;
};
}
