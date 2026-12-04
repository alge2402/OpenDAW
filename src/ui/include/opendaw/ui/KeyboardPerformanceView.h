#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MidiSettings.h>
namespace opendaw::ui
{
class KeyboardPerformanceView final : public juce::Component,private juce::Timer,private juce::MidiKeyboardState::Listener
{
public:
    KeyboardPerformanceView(control::CommandService&,MidiInputRouter&);
    ~KeyboardPerformanceView() override;
    std::function<void(model::ObjectId)> onInstrument,onSampler,onVst;
    std::function<void()> onDaw;
    void resized() override;
    void paint(juce::Graphics&) override;
    bool runSmokeTest();
private:
    void timerCallback() override;
    void refresh();void commit();void send(const control::Command&);
    model::KeyboardZone* selected();
    void handleNoteOn(juce::MidiKeyboardState*,int,int,float) override;
    void handleNoteOff(juce::MidiKeyboardState*,int,int,float) override;
    control::CommandService& commands_;MidiInputRouter& router_;
    juce::Viewport viewport_;juce::Component content_;
    juce::MidiKeyboardState keys_;NamedMidiKeyboard keyboard_;
    l10n::ComboBox zones_,inputs_,presets_,curve_;
    l10n::TextEditor name_,zoneName_,newName_;
    l10n::ComboBox templates_;
    class ZoneMap final : public juce::Component
    {
    public:
        explicit ZoneMap(control::CommandService& c):commands(c){}
        void paint(juce::Graphics&) override;
        control::CommandService& commands;
    } map_{commands_};
    l10n::ToggleButton enabled_{l10n::tr("keyboard.zone_active")};
    l10n::TextButton add_{l10n::tr("keyboard.add_zone")},remove_{l10n::tr("keyboard.remove_zone")},instrument_{"SoundFont / Presets"},sampler_{"Sampler"},vst_{"VST3"};
    l10n::TextButton save_{l10n::tr("common.save")},load_{l10n::tr("common.load")},rename_{l10n::tr("common.rename")},duplicate_{l10n::tr("common.duplicate")},daw_{"DAW"},panic_{"Panic"},learn_{l10n::tr("keyboard.learn_split")},rescan_{l10n::tr("keyboard.refresh_midi")},arm_{l10n::tr("keyboard.record_zone")};
    l10n::Slider low_,high_,octave_,transpose_,volume_,pan_,velocityLow_,velocityHigh_,velocityGain_,fixed_,inputChannel_,outputChannel_,split_;
    l10n::Label status_,inputStatus_,summary_,instrumentStatus_;
    std::vector<std::unique_ptr<l10n::Label>> labels_;
    juce::Array<juce::MidiDeviceInfo> devices_;
    model::KeyboardPerformance model_;
    std::uint64_t revision_{~std::uint64_t{}};bool updating_{},learning_{};
    int learnedBefore_{-1};std::array<bool,128> shown_{};
};
}
