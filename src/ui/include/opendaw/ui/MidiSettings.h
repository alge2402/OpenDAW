#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/control/MidiInputDiagnostics.h>
#include <opendaw/control/MidiControllers.h>
#include <opendaw/ui/MidiControllerMappingsView.h>
#include <opendaw/model/MidiPitch.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <mutex>

namespace opendaw::ui
{
// Owned by the main window, so closing MIDI options does not disconnect input.
// MIDI bytes never traverse the JUCE message queue or project history.
class MidiInputRouter final : public juce::MidiInputCallback,private juce::Timer
{
public:
    explicit MidiInputRouter(control::CommandService& commands,std::filesystem::path profile=control::defaultMidiControllerProfile()):commands_(commands),controllers_(commands,std::move(profile)){startTimerHz(30);}
    ~MidiInputRouter() override;
    bool open(const juce::String& identifier);
    bool setDiagnosticOnly(bool);
    bool diagnosticOnly() const noexcept{return diagnosticOnly_.load();}
    control::MidiInputDiagnostics& diagnostics() noexcept{return diagnostics_;}
    control::MidiControllers& controllers() noexcept{return controllers_;}
    juce::String identifier() const {return input_?input_->getIdentifier():juce::String{};}
    void setTrack(model::ObjectId);
    bool routeCurrent() const noexcept{return routeGeneration_.load()==commands_.midiRouteGeneration();}
    model::ObjectId track() const noexcept {return track_.load();}
    bool virtualNote(int pitch,int velocity,bool on);
    void handleIncomingMidiMessage(juce::MidiInput*,const juce::MidiMessage&) override;
private:
    void timerCallback() override;
    control::CommandService& commands_;
    std::atomic<model::ObjectId> track_{};
    std::atomic<std::uint64_t> routeGeneration_{};
    std::mutex routing_;
    std::unique_ptr<juce::MidiInput> input_;
    std::atomic<bool> diagnosticOnly_{};
    control::MidiInputDiagnostics diagnostics_;
    control::MidiControllers controllers_;
    unsigned timerTicks_{};
};
class NamedMidiKeyboard final : public juce::MidiKeyboardComponent,public juce::SettableTooltipClient
{
public:
    NamedMidiKeyboard(juce::MidiKeyboardState& state,control::CommandService& commands)
        :MidiKeyboardComponent(state,horizontalKeyboard),commands_(commands){setAvailableRange(0,127);setLowestVisibleKey(48);}
    juce::String displayedNote(int pitch) const {return juce::String(model::midiNoteName(pitch,commands_.middleCOctave()));}
    juce::String getWhiteNoteText(int pitch) override {return pitch%12==0?displayedNote(pitch):juce::String{};}
private:control::CommandService& commands_;
};
class MidiSettings final : public juce::Component,private juce::MidiKeyboardState::Listener,private juce::Timer
{
public:
    MidiSettings(control::CommandService&,MidiInputRouter&);
    ~MidiSettings() override;
    std::function<void()> onDisplayChanged;
    std::function<control::Result(const control::Command&)> onCommand;
    void resized() override;
    void paint(juce::Graphics&) override;
    bool runSmokeTest();
    void showMidiLearn(const control::ControlTarget&);
private:
    void timerCallback() override;
    void refresh();
    void commit(bool plugin);
    void refreshMonitor();
    void showMappings();
    void handleNoteOn(juce::MidiKeyboardState*,int,int,float) override;
    void handleNoteOff(juce::MidiKeyboardState*,int,int,float) override;
    control::CommandService& commands_;MidiInputRouter& router_;
    juce::MidiKeyboardState keys_;
    NamedMidiKeyboard keyboard_;
    l10n::ComboBox octave_,tracks_,input_,recordSource_;
    l10n::Slider trackTranspose_,pluginTranspose_;
    l10n::TextButton rescan_{juce::String::fromUTF8("MIDI-Eingänge aktualisieren")},panic_{"Live-Noten beenden"};
    l10n::Label info_,effective_,status_;
    l10n::ToggleButton monitorEnabled_{"MIDI-Diagnosemonitor"},diagnosticOnly_{"Nur Diagnose: keine Instrumentenweiterleitung / Hardware-Aufnahme"};
    l10n::TextEditor monitor_;
    l10n::Label monitorInfo_;
    std::unique_ptr<MidiControllerMappingsView> mappings_;
    l10n::TextButton mappingsButton_{"Controller-Zuordnungen / MIDI Learn"};
    bool showingMappings_{};
    std::shared_ptr<const control::MidiInputDiagnosticSnapshot> monitorSnapshot_;
    std::vector<model::ObjectId> trackIds_;
    juce::Array<juce::MidiDeviceInfo> inputs_;
    model::ObjectId slot_{};
    std::uint64_t revision_{~std::uint64_t{}};
    bool updating_{},trackDragging_{},pluginDragging_{};
};
}
