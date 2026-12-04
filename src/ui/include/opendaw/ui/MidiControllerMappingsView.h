#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/MidiControllers.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class MidiControllerMappingsView final:public juce::Component,private juce::ListBoxModel
{
public:
    MidiControllerMappingsView(control::CommandService&,control::MidiControllers&);
    void refresh();void selectTarget(const control::ControlTarget&);
    void resized() override;
private:
    int getNumRows() override;void paintListBoxItem(int,juce::Graphics&,int,int,bool) override;
    void selectedRowsChanged(int) override;
    void targets();void slots();void parameters();control::MidiControlTarget target() const;
    void showResult(control::Result,const juce::String&);
    control::CommandService& commands_;control::MidiControllers& controllers_;
    l10n::Label title_,status_,hint_;l10n::ComboBox channel_,cc_,kind_,mode_,track_,slot_,parameter_;
    l10n::ToggleButton consume_{juce::String::fromUTF8("CC vom Instrument und der MIDI-Aufnahme ausschließen")};
    l10n::TextButton learn_{"MIDI Learn"},assign_{l10n::tr("common.apply")},cancel_{"Lernen abbrechen"},remove_{l10n::tr("common.remove")},reset_{"Standard: leer"},save_{l10n::tr("common.save")},load_{l10n::tr("common.refresh")},adopt_{juce::String::fromUTF8("Gerät neu verbinden")},previous_{"< Parameter"},next_{"Parameter >"};
    juce::ListBox list_{"Controller-Zuordnungen",this};
    std::vector<model::ObjectId> tracks_;std::vector<model::PluginSlot> slots_;std::vector<control::PluginParameterInfo> parameters_;
    std::uint64_t revision_{~std::uint64_t{}},received_{},candidateEpoch_{};std::size_t parameterOffset_{};bool updating_{},more_{};
    std::optional<model::ObjectId> selectedChannel_;
};
}
