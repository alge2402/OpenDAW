#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MidiSettings.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/devices/MidiDevices.h>
#include <algorithm>
#include <cmath>
#include <iostream>

namespace opendaw::ui
{
MidiInputRouter::~MidiInputRouter(){stopTimer();open({});commands_.panicLiveMidi();}
void MidiInputRouter::timerCallback()
{
    const auto stop=pendingTransportStop_.exchange(0,std::memory_order_acq_rel);
    if(stop && stop-1==commands_.midiRouteGeneration() && !diagnosticOnly())
    {
        if(onTransportStop)onTransportStop();
        else (void)commands_.execute(control::Stop{});
    }
    controllers_.poll(juce::Time::getMillisecondCounterHiRes()*.001);
    if(++timerTicks_%15)return;
    diagnostics_.poll();
    if(!input_)return;
    const auto devices=opendaw::devices::availableMidiInputs();
    if(std::none_of(devices.begin(),devices.end(),[this](const auto& d){return d.identifier==identifier();}))
    {commands_.midiInputLost();open({});}
}
bool MidiInputRouter::open(const juce::String& identifier)
{
    // Never feed a DAW control port's note-shaped transport messages to a song.
    // Resolve names before disturbing a currently connected musical input.
    juce::String name;
    if(identifier.isNotEmpty())for(const auto& device:opendaw::devices::availableMidiInputs())if(device.identifier==identifier){name=device.name;break;}
    if(!diagnosticOnly() && name.containsIgnoreCase("DAW"))return false;
    if(input_){commands_.midiInputLost();input_->stop();input_.reset();}pendingTransportStop_.store(0);commands_.panicLiveMidi();
    commands_.setMidiInputRoute(track(),false);
    diagnostics_.configure(name.toStdString(),identifier.toStdString(),false,diagnosticOnly());
    controllers_.configure(name.toStdString(),identifier.toStdString(),false,diagnosticOnly());
    if(identifier.isEmpty())return true;
    input_=juce::MidiInput::openDevice(identifier,this);
    if(!input_)return false;
    diagnostics_.configure(name.toStdString(),identifier.toStdString(),true,diagnosticOnly());
    controllers_.configure(name.toStdString(),identifier.toStdString(),true,diagnosticOnly());
    input_->start();commands_.setMidiInputRoute(track(),!diagnosticOnly());return true;
}
bool MidiInputRouter::setDiagnosticOnly(bool only)
{
    if(only==diagnosticOnly())return true;
    if(commands_.midiRecordingStatus().recording||commands_.arrangerStatus().recording)return false;
    // Stop/join callback delivery before changing the role. No hardware mode change.
    if(input_)input_->stop();
    diagnosticOnly_.store(only);pendingTransportStop_.store(0);
    if(!only && input_ && input_->getName().containsIgnoreCase("DAW"))return open({});
    commands_.panicLiveMidi();commands_.setMidiInputRoute(track(),input_ && !only);
    diagnostics_.configure(input_?input_->getName().toStdString():"",identifier().toStdString(),bool(input_),only);
    controllers_.configure(input_?input_->getName().toStdString():"",identifier().toStdString(),bool(input_),only);
    if(input_)input_->start();
    return true;
}
void MidiInputRouter::setTrack(model::ObjectId track)
{
    commands_.setMidiInputRoute(track,input_!=nullptr && !diagnosticOnly());
    std::lock_guard lock(routing_);
    routeGeneration_.store(commands_.midiRouteGeneration());
    if(track_.exchange(track)!=track && !commands_.keyboardPerformance().enabled)commands_.panicLiveMidi();
}
bool MidiInputRouter::virtualNote(int pitch,int velocity,bool on)
{return routeGeneration_.load()==commands_.midiRouteGeneration() && pitch>=0 && pitch<=127 && commands_.sendLiveMidi(track(),on?0x90:0x80,static_cast<std::uint8_t>(pitch),static_cast<std::uint8_t>(std::clamp(velocity,0,127)),0);}
void MidiInputRouter::handleIncomingMidiMessage(juce::MidiInput*,const juce::MidiMessage& message)
{
    using Route=control::MidiDiagnosticRoute;
    const auto size=message.getRawDataSize();const auto* bytes=message.getRawData();
    const auto generation=diagnostics_.generation();
    const auto observe=[&](Route route){diagnostics_.observe({bytes,static_cast<std::size_t>(size)},message.getTimeStamp(),route,generation);};
    if(diagnosticOnly()){observe(Route::diagnosticOnly);return;}
    if(message.isMidiStop() || (message.isMidiMachineControlMessage() && message.getMidiMachineControlCommand()==juce::MidiMessage::mmc_stop))
    {
        const auto route=routeGeneration_.load();
        if(route!=commands_.midiRouteGeneration()){observe(Route::rejected);return;}
        pendingTransportStop_.store(route+1,std::memory_order_release);
        observe(Route::controllerConsumed);return;
    }
    if(controllers_.receive({bytes,static_cast<std::size_t>(size)})){observe(Route::controllerConsumed);return;}
    if(size<2 || size>3 || bytes[0]<0x80 || bytes[0]>=0xf0){observe(Route::unsupported);return;}
    std::unique_lock lock(routing_,std::try_to_lock);
    if(!lock){commands_.panicLiveMidi();observe(Route::rejected);return;}
    const bool sent=routeGeneration_.load()==commands_.midiRouteGeneration() && commands_.sendLiveMidi(track(),bytes[0],bytes[1],size==3?bytes[2]:0,1,message.getTimeStamp()>0?std::max(0.0,juce::Time::getMillisecondCounterHiRes()*0.001-message.getTimeStamp()):0.0);
    observe(sent?Route::forwarded:Route::rejected);
}
MidiSettings::MidiSettings(control::CommandService& commands,MidiInputRouter& router)
    :commands_(commands),router_(router),keyboard_(keys_,commands)
{
    setSize(780,500);
    for(auto* c:std::initializer_list<juce::Component*>{&recordSource_,&octave_,&tracks_,&input_,&trackTranspose_,&pluginTranspose_,&rescan_,&panic_,&info_,&effective_,&status_,&keyboard_})addAndMakeVisible(c);
    for(auto* label:{&info_,&effective_,&status_}){label->setColour(l10n::Label::textColourId,theme::text);label->setFont(juce::FontOptions(13));}
    for(auto* c:std::initializer_list<juce::Component*>{&monitorEnabled_,&diagnosticOnly_,&monitor_,&monitorInfo_})addAndMakeVisible(c);
    monitorInfo_.setFont(juce::FontOptions(12));monitorInfo_.setColour(l10n::Label::textColourId,theme::text);
    diagnosticOnly_.setButtonText("Nur Diagnose: kein Instrument / keine Aufnahme");
    mappings_=std::make_unique<MidiControllerMappingsView>(commands_,router_.controllers());addChildComponent(*mappings_);addAndMakeVisible(mappingsButton_);mappingsButton_.onClick=[this]{showMappings();};
    monitor_.setMultiLine(true);monitor_.setReadOnly(true);monitor_.setScrollbarsShown(true);monitor_.setFont(juce::FontOptions(12));
    monitorEnabled_.setToggleState(router_.diagnostics().enabled(),juce::dontSendNotification);
    diagnosticOnly_.setToggleState(router_.diagnosticOnly(),juce::dontSendNotification);
    monitorEnabled_.onClick=[this]{if(showingMappings_)showMappings();router_.diagnostics().setEnabled(monitorEnabled_.getToggleState());monitorSnapshot_.reset();refreshMonitor();setSize(780,monitorEnabled_.getToggleState()?750:500);if(auto* window=dynamic_cast<juce::ResizableWindow*>(getTopLevelComponent()))window->centreWithSize(window->getWidth(),window->getHeight());};
    diagnosticOnly_.onClick=[this]{if(!router_.setDiagnosticOnly(diagnosticOnly_.getToggleState()))status_.setText("Eingangsrolle erst nach Aufnahmeende wechseln.",juce::dontSendNotification);diagnosticOnly_.setToggleState(router_.diagnosticOnly(),juce::dontSendNotification);rescan_.onClick();};
    info_.setText(juce::String::fromUTF8("Oktavbezeichnung ändert nur die Anzeige. MIDI 60 bleibt MIDI 60.\nPlugin-Oktavnamen werden nicht automatisch erkannt."),juce::dontSendNotification);
    octave_.addItem("MIDI 60 = C4 (bisheriger Standard)",4);octave_.addItem("MIDI 60 = C3",3);
    octave_.setTitle("Oktavnummerierung: reine Anzeige");
    octave_.onChange=[this]{if(!updating_ && commands_.setMiddleCOctave(octave_.getSelectedId())){keyboard_.repaint();if(onDisplayChanged)onDisplayChanged();refresh();}};
    recordSource_.addItem("Aufnahmeeingang: Hardware-MIDI",2);recordSource_.addItem("Aufnahmeeingang: Virtuelle Tastatur",1);
    recordSource_.setTitle("Eindeutiger MIDI-Aufnahmeeingang; Arm im Arranger");
    recordSource_.setSelectedId(commands_.midiRecordingStatus().source+1,juce::dontSendNotification);
    recordSource_.onChange=[this]{const auto state=commands_.midiRecordingStatus();const auto result=commands_.execute(control::SetRecordArm{state.armedTrack,static_cast<std::uint8_t>(recordSource_.getSelectedId()-1)});if(!result.ok())recordSource_.setSelectedId(state.source+1,juce::dontSendNotification);};
    tracks_.setTitle(juce::String::fromUTF8("MIDI-Zielspur für virtuelle Tastatur und MIDI-Eingang"));
    tracks_.onChange=[this]{if(updating_)return;keys_.reset();const auto i=tracks_.getSelectedItemIndex();router_.setTrack(i>=0 && i<static_cast<int>(trackIds_.size())?trackIds_[i]:0);revision_=~std::uint64_t{};refresh();};
    for(auto* slider:{&trackTranspose_,&pluginTranspose_})
    {
        slider->setRange(-48,48,1);slider->setSliderStyle(l10n::Slider::IncDecButtons);slider->setTextBoxStyle(l10n::Slider::TextBoxLeft,false,95,26);
        slider->textFromValueFunction=[](double v){return juce::String(v>0?"+":"")+juce::String(static_cast<int>(v))+" HT";};
    }
    trackTranspose_.setTitle(juce::String::fromUTF8(u8"Spurtransposition in Halbtönen"));pluginTranspose_.setTitle(juce::String::fromUTF8(u8"Zusätzlicher VST3-Instrumentoffset in Halbtönen"));
    trackTranspose_.onDragStart=[this]{trackDragging_=true;};pluginTranspose_.onDragStart=[this]{pluginDragging_=true;};
    trackTranspose_.onValueChange=[this]{if(!updating_ && !trackDragging_)commit(false);};pluginTranspose_.onValueChange=[this]{if(!updating_ && !pluginDragging_)commit(true);};
    trackTranspose_.onDragEnd=[this]{trackDragging_=false;commit(false);};pluginTranspose_.onDragEnd=[this]{pluginDragging_=false;commit(true);};
    rescan_.onClick=[this]
    {
        inputs_=opendaw::devices::availableMidiInputs();input_.clear(juce::dontSendNotification);input_.addItem("Kein Hardware-MIDI-Eingang",1);input_.setSelectedId(1,juce::dontSendNotification);
        for(int i=0;i<inputs_.size();++i){input_.addItem(inputs_[i].name,i+2);if(inputs_[i].identifier==router_.identifier())input_.setSelectedId(i+2,juce::dontSendNotification);}
    };
    input_.setTitle("Hardware-MIDI-Eingang");input_.onChange=[this]
    {
        const auto i=input_.getSelectedId()-2;const auto identifier=i>=0 && i<inputs_.size()?inputs_[i].identifier:juce::String{};
        const bool ok=router_.open(identifier);
        status_.setText(!ok?juce::String::fromUTF8("Eingang nicht geöffnet. DAW-Port erfordert Nur Diagnose; belegten Port freigeben."):identifier.isEmpty()?juce::String::fromUTF8("Hardware-MIDI getrennt; die virtuelle Tastatur bleibt verfügbar."):router_.diagnosticOnly()?juce::String::fromUTF8("Eingang nur für Diagnose verbunden; keine Hardware-Aufnahme."):juce::String::fromUTF8("MIDI-Eingang verbunden; bleibt nach Schließen dieses Fensters aktiv."),juce::dontSendNotification);
    };
    panic_.onClick=[this]{keys_.reset();commands_.panicLiveMidi();};
    keyboard_.setKeyPressBaseOctave(5);keyboard_.setTitle(juce::String::fromUTF8("Virtuelle MIDI-Tastatur, unveränderte Notennummern"));keyboard_.setTooltip(juce::String::fromUTF8("Maus oder Computertasten: A spielt MIDI 60. Die Oktavbezeichnung verändert diese Zuordnung nicht."));keys_.addListener(this);
    rescan_.onClick();refresh();refreshMonitor();if(monitorEnabled_.getToggleState())setSize(780,750);startTimerHz(10);
}
MidiSettings::~MidiSettings(){stopTimer();keys_.reset();keys_.removeListener(this);}
void MidiSettings::handleNoteOn(juce::MidiKeyboardState*,int,int note,float velocity)
{if(!router_.virtualNote(note,juce::roundToInt(127*velocity),true))status_.setText(juce::String::fromUTF8("Kein MIDI-Audioziel bereit. Audiogerät starten und MIDI-Spur wählen."),juce::dontSendNotification);}
void MidiSettings::handleNoteOff(juce::MidiKeyboardState*,int,int note,float){router_.virtualNote(note,0,false);}
void MidiSettings::timerCallback(){if(revision_!=commands_.snapshot().revision && !trackDragging_ && !pluginDragging_)refresh();refreshMonitor();if(showingMappings_)mappings_->refresh();}
void MidiSettings::showMappings()
{
    showingMappings_=!showingMappings_;mappings_->setVisible(showingMappings_);
    for(auto* c:std::initializer_list<juce::Component*>{&octave_,&info_,&trackTranspose_,&pluginTranspose_,&effective_,&keyboard_})c->setVisible(!showingMappings_);
    mappingsButton_.setButtonText(showingMappings_?juce::String::fromUTF8("Zuordnungen schließen"):"Controller-Zuordnungen / MIDI Learn");
    monitorSnapshot_.reset();refreshMonitor();setSize(780,showingMappings_?680:router_.diagnostics().enabled()?750:500);resized();mappings_->refresh();if(auto* window=dynamic_cast<juce::ResizableWindow*>(getTopLevelComponent()))window->centreWithSize(window->getWidth(),window->getHeight());
}
void MidiSettings::showMidiLearn(const control::ControlTarget& target){if(!showingMappings_)showMappings();mappings_->selectTarget(target);}
void MidiSettings::refreshMonitor()
{
    router_.diagnostics().poll();const auto state=router_.diagnostics().snapshot();
    monitor_.setVisible(state->enabled && !showingMappings_);monitorInfo_.setVisible(state->enabled && !showingMappings_);if(state==monitorSnapshot_)return;monitorSnapshot_=state;
    juce::String text="Eingang: "+juce::String::fromUTF8(state->deviceName.c_str())+" | "+(state->connected?juce::String::fromUTF8("geöffnet"):juce::String::fromUTF8("nicht geöffnet"))+"\nID: "+juce::String::fromUTF8(state->identifier.c_str());
    text+="\nEmpfangen "+juce::String(state->received)+juce::String::fromUTF8(" | Queue-Überlauf ")+juce::String(state->queueOverflows)+" | Produzent belegt "+juce::String(state->producerContention)+" | alte Epoche "+juce::String(state->staleEvents)+"\n";
    monitorInfo_.setText(text,juce::dontSendNotification);monitorInfo_.setTooltip(text);text.clear();
    for(const auto& e:state->events)
    {
        text+=juce::String(e.sequence)+" t="+juce::String(e.inputTimestamp,6)+" arrival_us="+juce::String(e.arrivalUs)+" Ch "+juce::String(e.channel)+" "+control::midiDiagnosticKindName(e.kind)+" Nr "+juce::String(e.number)+" Wert "+juce::String(e.value)+" Bytes "+juce::String(e.messageBytes)+" | "+control::midiDiagnosticRouteName(e.route)+"\n";
    }
    monitor_.setText(text,false);monitor_.moveCaretToEnd();
}
void MidiSettings::refresh()
{
    updating_=true;revision_=commands_.snapshot().revision;trackIds_.clear();tracks_.clear(juce::dontSendNotification);
    int transpose=0;for(std::size_t at=0;;){const auto page=commands_.tracks(at);for(const auto& t:page.items)if(t.kind==model::TrackKind::midi){trackIds_.push_back(t.id);tracks_.addItem(juce::String::fromUTF8(t.name.c_str()),static_cast<int>(trackIds_.size()));if(t.id==router_.track()){tracks_.setSelectedId(static_cast<int>(trackIds_.size()),juce::dontSendNotification);transpose=t.midiTranspose;}}if(!page.nextOffset)break;at=*page.nextOffset;}
    if(tracks_.getSelectedId()==0 && router_.track()){keys_.reset();router_.setTrack(0);}
    octave_.setSelectedId(commands_.middleCOctave(),juce::dontSendNotification);slot_=0;int offset=0;
    for(const auto& s:commands_.pluginSlots().items)if(s.instrument && s.channel==router_.track()){slot_=s.id;offset=s.midiTranspose;break;}
    trackTranspose_.setValue(transpose,juce::dontSendNotification);pluginTranspose_.setValue(offset,juce::dontSendNotification);
    trackTranspose_.setEnabled(tracks_.getSelectedId()!=0);pluginTranspose_.setEnabled(slot_!=0);keyboard_.setEnabled(tracks_.getSelectedId()!=0);
    const auto total=transpose+offset;const auto pitch=model::transposedMidiPitch(60,total);
    effective_.setText("Spur "+juce::String(transpose)+" HT + VST3 "+juce::String(offset)+" HT = wirksam "+juce::String(total>0?"+":"")+juce::String(total)+" HT\nMIDI 60 -> "+(pitch<0?juce::String(juce::String::fromUTF8("außerhalb 0..127: ausgelassen")):"MIDI "+juce::String(pitch)+" ("+juce::String(model::midiNoteName(pitch,commands_.middleCOctave()))+")"),juce::dontSendNotification);
    keyboard_.repaint();updating_=false;
}
void MidiSettings::commit(bool plugin)
{
    control::Command command=plugin?control::Command(control::SetPluginMidiTranspose{slot_,static_cast<int>(pluginTranspose_.getValue())}):control::Command(control::SetTrackMidiTranspose{router_.track(),static_cast<int>(trackTranspose_.getValue())});
    const auto result=onCommand?onCommand(command):commands_.execute(command);
    if(!result.ok())status_.setText(l10n::errorText(result.error),juce::dontSendNotification);
    refresh();
}
void MidiSettings::paint(juce::Graphics& g)
{
    g.fillAll(theme::background);g.setColour(theme::text);g.setFont(14);
    if(showingMappings_)return;
    g.drawText("Spurtransposition",18,152,180,28,juce::Justification::centredLeft);
    g.drawText("VST3-Instrumentoffset",380,152,205,28,juce::Justification::centredLeft);
}
void MidiSettings::resized()
{
    octave_.setBounds(18,12,350,28);info_.setBounds(18,46,getWidth()-36,48);
    tracks_.setBounds(18,103,320,28);panic_.setBounds(360,103,220,28);
    trackTranspose_.setBounds(200,152,150,28);pluginTranspose_.setBounds(590,152,150,28);
    effective_.setBounds(18,186,getWidth()-36,48);input_.setBounds(18,244,420,28);rescan_.setBounds(450,244,290,28);
    status_.setBounds(18,280,getWidth()-36,35);keyboard_.setBounds(18,365,getWidth()-36,88);recordSource_.setBounds(18,325,420,28);
    monitorEnabled_.setBounds(450,325,290,28);diagnosticOnly_.setBounds(18,462,420,28);mappingsButton_.setBounds(450,462,290,28);monitorInfo_.setBounds(18,495,getWidth()-36,70);monitor_.setBounds(18,570,getWidth()-36,161);if(mappings_)mappings_->setBounds(18,501,getWidth()-36,460);
    if(showingMappings_){input_.setBounds(18,12,420,28);rescan_.setBounds(450,12,290,28);status_.setBounds(18,46,getWidth()-36,35);tracks_.setBounds(18,85,420,28);panic_.setBounds(450,85,290,28);recordSource_.setBounds(18,120,420,28);monitorEnabled_.setBounds(450,120,290,28);diagnosticOnly_.setBounds(18,160,420,28);mappingsButton_.setBounds(450,160,290,28);mappings_->setBounds(18,200,getWidth()-36,460);}
}
bool MidiSettings::runSmokeTest()
{
    const auto fail=[](const char* text){std::cerr<<"MIDI settings: "<<text<<'\n';return false;};
    if(trackIds_.empty())return fail("MIDI fixture missing");
    tracks_.setSelectedId(1,juce::dontSendNotification);tracks_.onChange();
    const auto before=commands_.snapshot();
    for(int octave:{3,4})
    {
        octave_.setSelectedId(octave,juce::dontSendNotification);octave_.onChange();
        if(keyboard_.getWhiteNoteText(60)!=(octave==3?"C3":"C4") || commands_.snapshot().revision!=before.revision)return fail("Display changes pitch/history or virtual label differs");
        keys_.noteOn(1,60,.8f);keys_.noteOff(1,60,0);
    }
    for(int value:{-24,-12,0,12,24})
    {
        trackTranspose_.setValue(value,juce::dontSendNotification);commit(false);
        if(commands_.tracks().items[0].midiTranspose!=value)return fail("UI transpose command");
    }
    if(!commands_.execute(control::Undo{}).ok() || commands_.tracks().items[0].midiTranspose!=12)return fail("UI transpose undo");
    if(!commands_.execute(control::Redo{}).ok() || commands_.tracks().items[0].midiTranspose!=24)return fail("UI transpose redo");
    trackTranspose_.setValue(0,juce::dontSendNotification);commit(false);
    if(pluginTranspose_.isEnabled())return fail("Plugin offset enabled without plugin");
    refresh();return true;
}
}
