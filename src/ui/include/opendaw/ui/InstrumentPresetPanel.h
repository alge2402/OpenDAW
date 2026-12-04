#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/PluginProgressView.h>
namespace opendaw::ui
{
class InstrumentPresetPanel final:public juce::Component,private juce::Timer
{
public:
    explicit InstrumentPresetPanel(control::CommandService&);
    ~InstrumentPresetPanel() override{stopTimer();}
    std::function<control::Result(const control::Command&)> onCommand;
    void setTarget(model::ObjectId);
    void resized() override;
private:
    void timerCallback() override;
    control::Result send(const control::Command&);
    void refresh();void filter();void selected();void loadSelected();void updateActions();
    control::CommandService& commands_;
    PluginProgressView hostProgress_;
    model::ObjectId target_{};
    std::vector<model::ObjectId> tracks_;
    std::vector<control::SavedInstrumentPreset> entries_,filtered_;
    std::vector<std::string> pluginKeys_;
    std::uint64_t revision_{~std::uint64_t{}},finished_{};
    bool refreshing_{};
    l10n::Label title_,targetLabel_,hint_,details_,progress_;
    l10n::ComboBox targetBox_,pluginFilter_,presets_;
    l10n::TextEditor name_,library_,search_;
    l10n::TextButton save_{"Aktuelles Instrument speichern"},load_{"Preset auf Zielspur laden"},rename_{"Umbenennen..."},remove_{juce::String::fromUTF8("Löschen...")},refresh_{"Liste aktualisieren"},cancel_{"Vorgang abbrechen"};
};
}
