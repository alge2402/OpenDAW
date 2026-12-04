#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class SamplerZonesView final:public juce::Component,private juce::ListBoxModel
{
public:
    SamplerZonesView(control::CommandService&,model::ObjectId);
    ~SamplerZonesView() override {list_.setModel(nullptr);}
    std::function<control::Result(const control::Command&)> onCommand;
    std::function<void()> onAdd;
    std::function<void(model::ObjectId)> onSelection;
    void refresh(const model::SamplerSettings&,const engine::SamplerInfo*);
    model::ObjectId selectedZone() const noexcept{return selected_;}
    void selectZone(model::ObjectId);
    bool hasUnappliedChanges() const;
    void resized() override;void paint(juce::Graphics&) override;
private:
    int getNumRows() override{return static_cast<int>(settings_.zones.size());}
    void paintListBoxItem(int,juce::Graphics&,int,int,bool) override;
    void selectedRowsChanged(int) override;
    void editControls();void apply();control::Result send(control::SessionEdit);
    control::CommandService& commands_;model::ObjectId track_,selected_{};bool syncing_{};
    model::SamplerSettings settings_;std::vector<engine::SamplerZoneInfo> info_;
    juce::ListBox list_{"Sample-Zonen",this};
    l10n::TextButton add_{juce::String::fromUTF8("Samples hinzufügen...")},remove_{l10n::tr("keyboard.remove_zone")},duplicate_{l10n::tr("common.duplicate")},apply_{"Zone anwenden"};
    l10n::ToggleButton drum_{"Drumkit (ein Key je Zone)"},enabled_{"Zone aktiviert"};l10n::ComboBox overlap_;
    std::array<l10n::Slider,9> fields_;
    std::array<l10n::Label,9> labels_;l10n::Label hint_,error_;
    struct Overview:juce::Component {model::SamplerSettings settings;model::ObjectId selected{};void paint(juce::Graphics&) override;} overview_;
};
}
