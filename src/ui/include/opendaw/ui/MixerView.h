#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace opendaw::ui
{
class MixerView final : public juce::Component,private juce::Timer
{
public:
    explicit MixerView(control::CommandService&);
    ~MixerView() override;
    std::function<control::Result(const control::Command&)> onCommand;
    std::function<void()> onChooseHost;
    void setHostLabel(juce::String label){hostLabel_=std::move(label);host_.setButtonText(l10n::Text("MASTER | ")+hostLabel_+l10n::tr("hotfix.host.change"));}
    std::function<void(model::ObjectId)> onChannelSelected; // 0 identifies the fixed master view, not a track ID.
    std::function<void(model::ObjectId)> onAutomationRequested;
    std::function<void(model::ObjectId)> onRecordArm;
    std::function<void(const control::ControlTarget&)> onMidiLearnRequested;
    void refresh();
    std::function<void(bool)> onExpandedChanged;
    std::function<void(int)> onWidthChanged,onScrollChanged;
    void setUiLayout(std::optional<model::MixerLayout>,int width=156,int scroll=0);
    void updateLive();
    void selectChannel(model::ObjectId);
    void showEffects(model::ObjectId);
    bool runAutomationSmokeTest(engine::AudioEngine&,model::ObjectId);
    void paint(juce::Graphics&) override;
    void resized() override;
    bool runInteractionSmokeTest(model::ObjectId trackId);
    bool runClusterHostSmokeTest(model::ObjectId);
    bool runHostSelectionSmokeTest();
    bool runMuteHotfixSmokeTest();
private:
    friend struct Languages40TestAccess;
    void timerCallback() override;
    control::Result send(const control::Command&);
    class ChannelStrip;
    control::CommandService& commands_;
    juce::Viewport viewport_;
    juce::Component content_;
    std::vector<std::unique_ptr<ChannelStrip>> channels_;
    std::unique_ptr<ChannelStrip> master_;
    std::optional<model::ObjectId> selected_;
    std::uint64_t displayedRevision_{~std::uint64_t{}};
    std::uint64_t liveGeneration_{~std::uint64_t{}};
    juce::Component::SafePointer<juce::DialogWindow> effectsWindow_;
    l10n::TextButton host_{l10n::tr("cluster.home.choose_host")};juce::String hostLabel_;
    l10n::TextButton layout_{"Kompakt / Erweitert"};
    l10n::Slider width_;
    std::optional<model::MixerLayout> uiLayout_;
    int channelWidth_{156},lastScroll_{};
    model::MixerLayout layout() const{return uiLayout_.value_or(commands_.mixerLayout());}
};
}
