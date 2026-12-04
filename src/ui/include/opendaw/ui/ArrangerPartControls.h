#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>

namespace opendaw::ui
{
// Shared part operations in the performance view and existing style editor.
class ArrangerPartControls final:public juce::Component
{
public:
    explicit ArrangerPartControls(control::CommandService&);
    ~ArrangerPartControls() override;
    void refresh(int selected=-1);
    void resized() override;
    int selectedPart() const noexcept{return selected_;}
    std::function<void(int)> onSelect;
    std::function<void(const control::Result&)> onResult;
    std::function<void(model::ObjectId)> onInstrument,onSampler,onVst;
    bool runSmokeTest();
private:
    void structural(control::ArrangerPartsEdit::Action);
    void update(bool nameOnly=false);
    void finish(const control::Result&,int selected);
    control::CommandService& commands_;
    int selected_{};
    std::uint64_t revision_{},nameRevision_{};
    bool syncing_{true},dragging_{};
    l10n::ComboBox parts_,role_;
    l10n::TextEditor name_;
    l10n::TextButton add_{l10n::tr("parts.add")},duplicate_{l10n::tr("common.duplicate")},remove_{l10n::tr("common.delete")},up_{l10n::tr("parts.up")},down_{l10n::tr("parts.down")};
    l10n::ToggleButton enabled_{l10n::tr("common.enabled")};
    l10n::Label channelLabel_,volumeLabel_,panLabel_;
    l10n::Slider channel_,volume_,pan_;
    l10n::TextButton font_{"SoundFont"},sampler_{"Sampler"},vst_{"VST3"};
};
}
