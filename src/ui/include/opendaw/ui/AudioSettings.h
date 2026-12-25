#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/DspSettings.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
namespace opendaw::ui
{
class AudioSettings final : public juce::Component, private juce::Timer
{
public:
    explicit AudioSettings(control::CommandService&);
    void resized() override;
    void paint(juce::Graphics&) override;
    bool runInteractionSmokeTest();
private:
    void timerCallback() override;
    void selectPage(bool dsp);
    void rebuildDevices();void rebuildOptions();void rebuildInputs();void rebuildInputChannels();
    control::CommandService& commands_;
    std::shared_ptr<const engine::DeviceState> state_;
    std::uint64_t seenRequest_{};
    std::array<l10n::Label,7> labels_;
    l10n::ComboBox backend_,device_,outputs_,input_,inputChannels_,rate_,buffer_;
    l10n::TextButton apply_{l10n::tr("common.apply")},start_{l10n::tr("audio.start_engine")},stop_{l10n::tr("audio.stop_engine")},scan_{l10n::tr("common.refresh")};
    l10n::Label status_;
    juce::Component devicePage_;
    DspSettingsPanel dspSettings_;
    l10n::TextButton deviceTab_{l10n::tr("dsp.device_tab")},dspTab_{l10n::tr("dsp.title")};
};
}
