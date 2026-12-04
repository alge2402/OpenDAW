#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/engine/DjEngine.h>
#include <functional>

namespace opendaw::control {class CommandService;}
namespace opendaw::engine {class DjWorkspace;}
namespace opendaw::ui
{
class DjView final:public juce::Component,private juce::Timer
{
public:
    explicit DjView(engine::DjEngine&,control::CommandService* =nullptr,std::filesystem::path layoutPreference={});
    ~DjView() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool layoutValid() const;
    void setLayoutMode(unsigned);
    unsigned layoutMode() const noexcept{return layoutMode_;}
    void setLayoutSplits(double browser,double left,double mixer);
    std::function<void()> onDaw;
    std::function<void()> onKeyboard;
    std::function<void()> onAudioSettings;
private:
    class Deck;
    class Splitter;
    void saveLayout();void loadLayout();
    std::filesystem::path layoutPreference_;
    unsigned layoutMode_{};
    double browserRatio_{.32},leftRatio_{.36},mixerRatio_{.28};
    l10n::ComboBox layout_;
    l10n::TextButton keyboard_{l10n::tr("keyboard.mode")};
    l10n::Label masterBpm_,nowNext_;
    juce::Component mixerPanel_,mixer_,channels_[2],channelFaders_[2];
    juce::Viewport deckViewport_[2],mixerViewport_;
    std::unique_ptr<juce::Component> browser_;
    std::unique_ptr<juce::Component> automixPanel_;
    std::array<std::unique_ptr<Splitter>,3> splitters_;
    void timerCallback() override;
    engine::DjEngine& engine_;
    control::CommandService* commands_{};engine::DjWorkspace* workspace_{};
    void chooseSession(bool save);void chooseRecording();void chooseExport();void showPanel(int kind,unsigned deck=0);
    std::unique_ptr<juce::FileChooser> chooser_;
    std::array<juce::Component::SafePointer<juce::DialogWindow>,4> windows_;
    l10n::TextButton open_{l10n::tr("common.open")},save_{l10n::tr("common.save")},library_{l10n::tr("dj.library")},settings_{l10n::tr("dj.audio_settings")};
    l10n::TextButton record_{l10n::tr("dj.record_mix")},stopRecord_{l10n::tr("common.stop")},export_{l10n::tr("dj.export_mix")},routing_{l10n::tr("dj.routing")};
    l10n::Label phonesLabel_;l10n::Slider phones_;
    bool localError_{};
    juce::Viewport viewport_;
    juce::Component content_;
    std::array<std::unique_ptr<Deck>,2> decks_;
    l10n::Label title_,crossLabel_,masterLabel_,meter_,hint_,tempoMasterLabel_;
    l10n::TextButton daw_{"DAW"};
    l10n::Slider cross_,master_;
    l10n::ComboBox curve_,tempoMaster_;
    bool updating_{};
};
}
