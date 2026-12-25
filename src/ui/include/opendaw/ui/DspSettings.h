#pragma once

#include <opendaw/control/CommandService.h>
#include <opendaw/ui/Localization.h>

namespace opendaw::ui
{
class DspSettingsPanel final : public juce::Component, private juce::Timer
{
public:
    explicit DspSettingsPanel(control::CommandService&);
    void resized() override;
    void visibilityChanged() override;
    void paint(juce::Graphics&) override;

private:
    struct ModeControls
    {
        explicit ModeControls(const char* label, const char* id);
        l10n::Label heading;
        l10n::Label modeLabel{{},l10n::tr("dsp.mode")}, workerLabel{{},l10n::tr("dsp.workers")};
        l10n::ComboBox mode, workers;
        l10n::Label active;
        engine::DspModeConfig value() const;
        void load(engine::DspModeConfig, unsigned limit);
        void resized(juce::Rectangle<int>);
    };
    void timerCallback() override;
    void load(engine::DspConfiguration, bool allow);
    engine::DspConfiguration draft() const;
    void refresh();
    void revert();

    control::CommandService& commands_;
    const engine::DspCapabilities capabilities_;
    engine::DspConfiguration saved_;
    bool savedLive_{}, saveFailed_{};
    juce::Component body_;
    juce::Viewport viewport_;
    ModeControls realtime_{"dsp.realtime","dsp.realtime"}, offline_{"dsp.offline","dsp.offline"};
    l10n::Label system_{{},l10n::tr("dsp.system")}, hardware_, device_, change_;
    l10n::Label categories_{{},l10n::tr("dsp.categories")};
    l10n::ToggleButton clips_{l10n::tr("dsp.audio_tracks")}, sampler_{l10n::tr("dsp.sampler")},
        soundFont_{l10n::tr("dsp.soundfont")}, vsti_{l10n::tr("dsp.vsti")}, fx_{l10n::tr("dsp.vst_fx")},
        live_{l10n::tr("dsp.allow_live")};
    l10n::TextButton apply_{l10n::tr("dsp.apply")}, cancel_{l10n::tr("common.cancel")},
        defaults_{l10n::tr("dsp.defaults")};
};
}
