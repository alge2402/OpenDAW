#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class SamplerPresetBar final:public juce::Component,private juce::Timer
{
public:
 SamplerPresetBar(control::CommandService&,model::ObjectId);
 ~SamplerPresetBar() override{stopTimer();}
 std::function<control::Result(const control::Command&)> onCommand;
 std::function<bool()> hasDraft;
 void resized() override;
private:
 void timerCallback() override;void refresh();void prompt(bool rename);void remove();
 control::Result send(const control::Command&);
 control::CommandService& commands_;model::ObjectId track_;
 std::vector<control::SavedSamplerPreset> entries_;std::string selectedId_,localError_;
 l10n::ComboBox presets_;l10n::Label status_,binding_;
 l10n::TextButton save_{"Sampler-Preset speichern unter..."},load_{"Preset laden"},rename_{"Umbenennen..."},remove_{juce::String::fromUTF8("Löschen...")},refresh_{"Liste neu lesen"};
 std::uint64_t operation_{};control::PluginOperationState state_{control::PluginOperationState::idle};bool initial_{true};
};
}
