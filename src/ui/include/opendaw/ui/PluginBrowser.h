#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/ui/PluginProgressView.h>
#include <opendaw/ui/InstrumentPresetPanel.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::bridge {class Bridge;}
namespace opendaw::ui
{
class HostResourceView;
class PluginBrowser final:public juce::Component,private juce::Timer
{
public:
    PluginBrowser(control::CommandService&,model::ObjectId channel=0,model::ObjectId effect=0,bool effectsOnly=false,bool append=false);
    ~PluginBrowser() override;
    void setClusterBridge(bridge::Bridge&,const juce::String& selectedHost={});
    void selectInstrumentTarget(model::ObjectId channel){channel_=channel;effect_=slot_=0;instrument_.setToggleState(true,juce::dontSendNotification);refresh();}
    std::function<control::Result(const control::Command&)> onCommand;
    void resized() override;void paint(juce::Graphics&) override;
private:
    std::unique_ptr<HostResourceView> hostCatalog_;
    juce::TextButton hostTab_{"Plugins / Hosts"},localTab_{"Lokale Verwaltung / Presets"};
    bool hostsVisible_{true};
    void showPresets(bool);
    l10n::TextButton pluginsTab_{"VST3-Plugins"},presetsTab_{l10n::tr("plugins.my_presets")};
    InstrumentPresetPanel presetsPanel_;
    bool showingPresets_{},effectsOnly_{},append_{};
    juce::Component content_;juce::Viewport viewport_;
    void mouseDown(const juce::MouseEvent&) override;
    void timerCallback() override;void refresh();void filter();void selection();void parameterPage();
    control::Result send(const control::Command&);
    PluginProgressView scanProgress_,loadProgress_;
    control::CommandService& commands_;model::ObjectId channel_{},effect_{},slot_{};
    std::string parameterOperation_;model::ObjectId pendingEditor_{};
    std::size_t parameterOffset_{};bool moreParameters_{};
    l10n::TextButton previousParameters_{"< Parameter"},nextParameters_{"Parameter >"};
    l10n::TextButton rescanAll_{l10n::tr("plugins.full_scan")};
    std::uint64_t generation_{},revision_{},catalogRevision_{};bool refreshing_{},dragging_{};
    std::vector<control::PluginEntry> entries_,filtered_;
    std::vector<model::ObjectId> channels_,slots_;
    std::vector<control::PluginParameterInfo> parameters_;
    l10n::TextEditor search_,paths_;l10n::ComboBox vendor_,type_,category_,list_,channelBox_,slotBox_,parameter_;
    l10n::ToggleButton favourites_{l10n::tr("plugins.favourites")},instrument_{l10n::tr("plugins.as_instrument")},enabled_{l10n::tr("plugins.enabled")};
    l10n::TextButton scan_{l10n::tr("plugins.scan_default")},directory_{l10n::tr("plugins.folder")},scanPath_{l10n::tr("plugins.scan_path")},cancel_{l10n::tr("plugins.scan_cancel")},rescan_{l10n::tr("plugins.rescan")},favourite_{l10n::tr("plugins.favourite")},load_{l10n::tr("plugins.assign")},remove_{l10n::tr("common.remove")},editor_{l10n::tr("plugins.open_editor")},state_{l10n::tr("plugins.save_state")};
    l10n::Slider value_;l10n::Label status_,details_;std::unique_ptr<juce::FileChooser> chooser_;
};
}
