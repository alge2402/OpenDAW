#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/midi/MidiFile.h>
#include <array>
#include <cmath>

namespace opendaw::ui
{
namespace
{
class MidiSongInformation final:public juce::Component,private juce::Timer
{
public:
    explicit MidiSongInformation(control::CommandService& c):commands(c)
    {
        addAndMakeVisible(body);addAndMakeVisible(position);
        body.setMultiLine(true);body.setReadOnly(true);body.setScrollbarsShown(true);body.setCaretVisible(false);
        body.setTitle("MIDI-Song-Informationen");body.setColour(l10n::TextEditor::backgroundColourId,theme::panel);
        body.setColour(l10n::TextEditor::textColourId,theme::text);body.setFont(juce::FontOptions(15.0f));
        position.setColour(l10n::Label::textColourId,theme::text);setSize(850,620);timerCallback();startTimerHz(10);
    }
    void resized() override{auto area=getLocalBounds().reduced(10);position.setBounds(area.removeFromBottom(28));body.setBounds(area);}
    l10n::TextEditor body;
private:
    void timerCallback() override
    {
        const auto revision=commands.snapshot().revision;
        if(revision!=shown){shown=revision;const auto scroll=body.getCaretPosition();body.setText(juce::String::fromUTF8(commands.midiSongInformation().c_str()),false);body.setCaretPosition(scroll);}
        const auto tick=static_cast<model::Tick>(commands.engineTelemetry().positionTicks);const auto p=commands.musicalPosition(tick);
        position.setText("Position "+juce::String(p.bar)+":"+juce::String(p.beat)+":"+juce::String(p.tick)+" | "+juce::String(commands.musicalTempo(tick),3)+" BPM | "+juce::String::fromUTF8(commands.timecode(double(tick)).c_str()),juce::dontSendNotification);
    }
    control::CommandService& commands;l10n::Label position;std::uint64_t shown{~std::uint64_t{}};
};
}
void MainComponent::showMidiInformation()
{
    if(!midiInformationWindow_){midiInformationWindow_=new PluginUtilityWindow("OpenDAW - MIDI-Song-Informationen",std::make_unique<MidiSongInformation>(commands_),*this,true);midiInformationWindow_->setResizeLimits(640,360,2400,1800);}
    if(midiInformationWindow_)midiInformationWindow_->toFront(true);
}
bool MainComponent::runMidiMetadataSmokeTest(engine::AudioEngine& audio,const std::filesystem::path& reference)
{
    std::filesystem::path path=reference;juce::File fixture;
    if(path.empty())
    {
        fixture=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("OpenDAW-metadata-ui",".mid",false);
        path=std::filesystem::u8path(fixture.getFullPathName().toStdString());
        model::ProjectState source;source.nextId=5;model::Track track;track.id=1;track.name="UI Metadata";
        model::MidiClip clip;clip.id=2;clip.lengthTicks=210000;model::MidiNote note;note.id=3;note.channel=2;note.startTick=1920;clip.notes.push_back(note);
        model::MidiEvent program;program.id=4;program.kind=model::MidiEventKind::programChange;program.channel=2;program.value=49;clip.events.push_back(program);
        track.clips.push_back(clip);source.tracks.push_back(track);source.tempoMap={{0,722891},{195840,750000},{198720,779220},{200640,952380},{202560,722891}};
        if(!midi::writeSmf(path,source,0,192).ok())return false;
    }
    const auto imported=commands_.execute(control::ImportMidiFile{path});if(fixture.existsAsFile())fixture.deleteFile();if(!imported.ok() || !audio.prepare(48000) || !audio.waitForGraph(commands_.snapshot().revision))return false;
    std::array<float,1> left{},right{};audio.render(left.data(),right.data(),0);refresh();
    for(const auto [tick,bpm]:std::array<std::pair<model::Tick,double>,5>{{{0,83},{195840,80},{198720,77},{200640,63},{202560,83}}})
    {
        if(!commands_.execute(control::Seek{tick}).ok())return false;audio.render(left.data(),right.data(),0);
        if(!transport_.matchesMappedTempo(bpm))return false;
    }
    const auto modals=juce::Component::getNumCurrentlyModalComponents();showMidiInformation();
    if(!midiInformationWindow_ || juce::Component::getNumCurrentlyModalComponents()!=modals)return false;
    auto* panel=dynamic_cast<MidiSongInformation*>(midiInformationWindow_->getContentComponent());
    if(!panel || !panel->body.getText().contains("Original-PPQ: 192") || !panel->body.getText().contains("Tempoereignisse: 5"))return false;
    delete midiInformationWindow_.getComponent();
    if(!commands_.execute(control::NewProject{}).ok())return false;refresh();return hasValidLayout();
}
}
