#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MidiSettings.h>
#include <opendaw/ui/ArrangerPartControls.h>
namespace opendaw::ui
{
class KeyboardArrangerView final:public juce::Component,private juce::Timer,private juce::MidiKeyboardState::Listener
{
public:
    KeyboardArrangerView(control::CommandService&,MidiInputRouter&);
    ~KeyboardArrangerView() override;
    std::function<void(model::ObjectId)> onInstrument,onSampler,onVst;
    std::function<void()> onDaw,onPerformance,onStyleEditor;
    void resized() override;void paint(juce::Graphics&) override;
    bool runSmokeTest();
private:
    void timerCallback() override;void refresh();void send(const control::Command&);void edit();
    void handleNoteOn(juce::MidiKeyboardState*,int,int,float) override;void handleNoteOff(juce::MidiKeyboardState*,int,int,float) override;
    control::CommandService& commands_;MidiInputRouter& router_;
    ArrangerPartControls partControls_;
    juce::Viewport viewport_;juce::Component content_;juce::MidiKeyboardState keys_;NamedMidiKeyboard keyboard_;
    l10n::Label chord_,transport_,status_,hint_,midiStatus_;
    l10n::ComboBox styles_,inputs_;std::vector<control::ArrangerStyleEntry> catalog_;juce::Array<juce::MidiDeviceInfo> devices_;
    l10n::TextButton editStyle_{l10n::tr("keyboard.edit_style")};
    l10n::TextButton load_{l10n::tr("keyboard.load_style")},custom_{l10n::tr("keyboard.style_file")},newParts_{l10n::tr("keyboard.new_tracks")},styleTempo_{l10n::tr("keyboard.style_tempo")},start_{l10n::tr("common.start")},stop_{l10n::tr("common.stop")},sync_{"Sync Start"},intro_{"Intro"},fill_{"Fill-in"},break_{"Break"},ending_{"Ending"};
    std::array<l10n::TextButton,4> mains_;
    l10n::TextButton record_{l10n::tr("keyboard.record_performance")},endRecord_{l10n::tr("keyboard.stop_recording")},commit_{l10n::tr("keyboard.commit_take")},discard_{l10n::tr("keyboard.discard_take")},daw_{"DAW"},performance_{"Performance"},midiScan_{l10n::tr("keyboard.refresh_midi")};
    l10n::Slider low_,high_,channel_,volume_,tempo_;
    l10n::ToggleButton hold_{l10n::tr("keyboard.hold")},release_{l10n::tr("keyboard.release_stop")},introDefault_{l10n::tr("keyboard.start_intro")},syncDefault_{l10n::tr("keyboard.sync_default")};
    std::array<l10n::Label,model::maxArrangerParts> partLabels_;
    std::array<l10n::Slider,model::maxArrangerParts> partVolume_;
    std::array<l10n::ToggleButton,model::maxArrangerParts> partEnabled_;
    std::array<l10n::TextButton,model::maxArrangerParts> fontButtons_,samplerButtons_,vstButtons_;
    std::array<l10n::Label,5> controlLabels_;
    std::unique_ptr<juce::FileChooser> chooser_;std::array<bool,128> shown_{};
    std::uint64_t revision_{~std::uint64_t{}};bool updating_{},volumeDragging_{},partDragging_{};
};
}
