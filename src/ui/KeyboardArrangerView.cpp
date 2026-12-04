#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/KeyboardArrangerView.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/devices/MidiDevices.h>
#include <algorithm>
namespace opendaw::ui
{
KeyboardArrangerView::KeyboardArrangerView(control::CommandService& c,MidiInputRouter& r):commands_(c),router_(r),partControls_(c),keyboard_(keys_,c)
{
    addAndMakeVisible(viewport_);viewport_.setViewedComponent(&content_,false);addAndMakeVisible(keyboard_);
    content_.addAndMakeVisible(partControls_);
    partControls_.onResult=[this](const auto& result){status_.setText(result.ok()?l10n::tr("parts.applied"):l10n::errorText(result.error),juce::dontSendNotification);refresh();};
    partControls_.onInstrument=[this](auto id){if(onInstrument)onInstrument(id);};partControls_.onSampler=[this](auto id){if(onSampler)onSampler(id);};partControls_.onVst=[this](auto id){if(onVst)onVst(id);};
    for(auto* x:std::initializer_list<juce::Component*>{&editStyle_,&chord_,&transport_,&status_,&hint_,&midiStatus_,&styles_,&inputs_,&load_,&custom_,&newParts_,&styleTempo_,&start_,&stop_,&sync_,&intro_,&fill_,&break_,&ending_,&record_,&endRecord_,&commit_,&discard_,&daw_,&performance_,&midiScan_,&low_,&high_,&channel_,&volume_,&tempo_,&hold_,&release_,&introDefault_,&syncDefault_})content_.addAndMakeVisible(x);
    chord_.setFont(juce::FontOptions(28));for(auto* l:{&chord_,&transport_,&status_,&hint_,&midiStatus_})l->setColour(l10n::Label::textColourId,theme::text);
    const l10n::Text labels[]{l10n::tr("keyboard.chord_low"),l10n::tr("keyboard.chord_high"),l10n::tr("keyboard.all_channels"),l10n::tr("keyboard.accompaniment_volume"),l10n::tr("keyboard.song_tempo")};int i=0;
    for(auto* s:{&low_,&high_,&channel_,&volume_,&tempo_}){controlLabels_[i].setText(labels[i],juce::dontSendNotification);content_.addAndMakeVisible(controlLabels_[i]);s->setTitle(labels[i++]);s->setSliderStyle(l10n::Slider::IncDecButtons);s->setTextBoxStyle(l10n::Slider::TextBoxLeft,false,65,26);s->onValueChange=[this]{if(!updating_)edit();};}
    low_.setRange(0,127,1);high_.setRange(0,127,1);channel_.setRange(0,16,1);volume_.setRange(0,1,.01);tempo_.setRange(20,400,.1);tempo_.onValueChange=[this]{if(!updating_)send(control::SetTempo{tempo_.getValue()});};
    for(auto* b:{&hold_,&release_,&introDefault_,&syncDefault_})b->onClick=[this]{edit();};
    auto action=[this](engine::ArrangerOperation op){send(control::ArrangerAction{op});};
    start_.onClick=[action]{action(engine::ArrangerOperation::start);};stop_.onClick=[action]{action(engine::ArrangerOperation::stop);};sync_.onClick=[action]{action(engine::ArrangerOperation::syncStart);};intro_.onClick=[action]{action(engine::ArrangerOperation::intro);};fill_.onClick=[action]{action(engine::ArrangerOperation::fill);};break_.onClick=[action]{action(engine::ArrangerOperation::breakSection);};ending_.onClick=[action]{action(engine::ArrangerOperation::ending);};
    record_.onClick=[action]{action(engine::ArrangerOperation::captureStart);};endRecord_.onClick=[action]{action(engine::ArrangerOperation::captureStop);};discard_.onClick=[action]{action(engine::ArrangerOperation::discardTake);};commit_.onClick=[this]{send(control::CommitArrangerToMidi{});};daw_.onClick=[this]{if(onDaw)onDaw();};performance_.onClick=[this]{if(onPerformance)onPerformance();};
    for(int n=0;n<4;++n){mains_[n].setButtonText("Main "+juce::String::charToString(juce::juce_wchar('A'+n)));mains_[n].onClick=[this,n]{auto a=commands_.arrangerSettings();a.variation=n;send(control::ArrangerEdit{a});};content_.addAndMakeVisible(mains_[n]);}
    load_.onClick=[this]{const int i=styles_.getSelectedId()-1;if(i>=0&&i<int(catalog_.size()))send(control::LoadArrangerStyle{catalog_[i].path});};
    editStyle_.onClick=[this]{if(onStyleEditor)onStyleEditor();};
    newParts_.onClick=[this]{send(control::LoadArrangerStyle{{},true});};
    styleTempo_.onClick=[this]{if(!commands_.arrangerSettings().style.id.empty())send(control::SetTempo{commands_.arrangerSettings().style.tempo});};
    custom_.onClick=[this]{chooser_=std::make_unique<juce::FileChooser>("OpenDAW Style laden",juce::File{},"*.odstyle");juce::Component::SafePointer<KeyboardArrangerView> safe(this);chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const auto& chooser){if(safe&&chooser.getResult().existsAsFile())safe->send(control::LoadArrangerStyle{std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString())});});};
    for(int n=0;n<int(model::maxArrangerParts);++n)
    {
        for(auto* x:std::initializer_list<juce::Component*>{&partLabels_[n],&partVolume_[n],&partEnabled_[n],&fontButtons_[n],&samplerButtons_[n],&vstButtons_[n]})content_.addAndMakeVisible(x);
        partVolume_[n].setRange(0,2,.01);partVolume_[n].setSliderStyle(l10n::Slider::LinearHorizontal);partVolume_[n].setTextBoxStyle(l10n::Slider::TextBoxRight,false,55,26);partVolume_[n].onDragStart=[this]{partDragging_=true;};partVolume_[n].onDragEnd=[this]{partDragging_=false;edit();};partVolume_[n].onValueChange=[this]{if(!updating_&&!partDragging_)edit();};partEnabled_[n].setButtonText(l10n::tr("common.enabled"));partEnabled_[n].onClick=[this]{edit();};
        fontButtons_[n].setButtonText("SoundFont");samplerButtons_[n].setButtonText("Sampler");vstButtons_[n].setButtonText("VST3");
        fontButtons_[n].onClick=[this,n]{if(onInstrument)onInstrument(commands_.arrangerSettings().parts[n].trackId);};samplerButtons_[n].onClick=[this,n]{if(onSampler)onSampler(commands_.arrangerSettings().parts[n].trackId);};vstButtons_[n].onClick=[this,n]{if(onVst)onVst(commands_.arrangerSettings().parts[n].trackId);};
    }
    midiScan_.onClick=[this]{devices_=devices::availableMidiInputs();inputs_.clear(juce::dontSendNotification);inputs_.addItem(l10n::tr("keyboard.no_midi"),1);inputs_.setSelectedId(1,juce::dontSendNotification);for(int n=0;n<devices_.size();++n){inputs_.addItem(devices_[n].name,n+2);if(devices_[n].identifier==router_.identifier())inputs_.setSelectedId(n+2,juce::dontSendNotification);}};
    inputs_.onChange=[this]{const int i=inputs_.getSelectedId()-2;if(!router_.open(i>=0&&i<devices_.size()?devices_[i].identifier:juce::String{}))status_.setText(l10n::tr("keyboard.port_error"),juce::dontSendNotification);};midiScan_.onClick();
    hint_.setText(juce::String::fromUTF8("4/4 | Akkorde links, Performance-Zonen rechts | Wechsel auf Taktgrenze | Aufnahme danach in MIDI-Clips übernehmen"),juce::dontSendNotification);
    keys_.addListener(this);refresh();setSize(950,650);startTimerHz(30);
}
KeyboardArrangerView::~KeyboardArrangerView(){stopTimer();keys_.removeListener(this);viewport_.setViewedComponent(nullptr,false);}
void KeyboardArrangerView::send(const control::Command& command)
{
    const auto result=commands_.execute(command);juce::String message=result.ok()?juce::String::fromUTF8("Anforderung übernommen."):l10n::errorText(result.error);
    if(result.ok()&&std::holds_alternative<control::CommitArrangerToMidi>(command)){auto info=commands_.arrangerCommitInfo();message=juce::String(int(info.generatedNotes))+" Begleitnoten, "+juce::String(int(info.inputNotes))+" Eingangsnoten in "+juce::String(int(info.clips))+" MIDI-Clips; Live-Arranger gestoppt.";}
    status_.setText(message,juce::dontSendNotification);refresh();
}
void KeyboardArrangerView::edit()
{
    if(updating_)return;auto a=commands_.arrangerSettings();a.low=int(low_.getValue());a.high=int(high_.getValue());a.inputChannel=int(channel_.getValue());a.volume=volume_.getValue();a.holdLast=hold_.getToggleState();a.stopOnRelease=release_.getToggleState();a.startWithIntro=introDefault_.getToggleState();a.syncStart=syncDefault_.getToggleState();for(std::size_t i=0;i<a.style.parts.size();++i){a.parts[i].volume=partVolume_[i].getValue();a.parts[i].enabled=partEnabled_[i].getToggleState();}send(control::ArrangerEdit{a});
}
void KeyboardArrangerView::refresh()
{
    const juce::ScopedValueSetter<bool> guard(updating_,true);revision_=commands_.snapshot().revision;const auto& a=commands_.arrangerSettings();
    catalog_=commands_.arrangerStyles();styles_.clear(juce::dontSendNotification);for(std::size_t i=0;i<catalog_.size();++i){styles_.addItem(juce::String::fromUTF8(catalog_[i].name.c_str()),int(i+1));if(catalog_[i].id==a.style.id)styles_.setSelectedId(int(i+1),juce::dontSendNotification);}
    if(!styles_.getSelectedId()){if(a.style.id.empty()&&!catalog_.empty())styles_.setSelectedId(1,juce::dontSendNotification);else styles_.setText(juce::String::fromUTF8(a.style.name.c_str()),juce::dontSendNotification);}
    low_.setValue(a.low,juce::dontSendNotification);high_.setValue(a.high,juce::dontSendNotification);channel_.setValue(a.inputChannel,juce::dontSendNotification);volume_.setValue(a.volume,juce::dontSendNotification);tempo_.setValue(commands_.snapshot().project.tempoBpm,juce::dontSendNotification);
    hold_.setToggleState(a.holdLast,juce::dontSendNotification);release_.setToggleState(a.stopOnRelease,juce::dontSendNotification);introDefault_.setToggleState(a.startWithIntro,juce::dontSendNotification);syncDefault_.setToggleState(a.syncStart,juce::dontSendNotification);
    for(std::size_t i=0;i<model::maxArrangerParts;++i){const bool exists=i<a.style.parts.size();for(auto* child:std::initializer_list<juce::Component*>{&partLabels_[i],&partVolume_[i],&partEnabled_[i],&fontButtons_[i],&samplerButtons_[i],&vstButtons_[i]})child->setVisible(exists);partVolume_[i].setValue(a.parts[i].volume,juce::dontSendNotification);partEnabled_[i].setToggleState(a.parts[i].enabled,juce::dontSendNotification);for(auto* b:{&fontButtons_[i],&samplerButtons_[i],&vstButtons_[i]})b->setEnabled(exists&&a.parts[i].trackId);}
    partControls_.refresh();resized();
}
void KeyboardArrangerView::timerCallback()
{
    if(!isShowing())return;
    if(revision_!=commands_.snapshot().revision&&!partDragging_)refresh();
    const auto project=commands_.clusterProject();
    const auto& a=project->arranger;
    const auto status=commands_.arrangerStatus();
    const l10n::Text roots[]{"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
    chord_.setText(status.chord.valid?juce::String(roots[status.chord.root])+model::chordSuffix(status.chord.type)+(status.chord.ambiguous?"  (mehrdeutig)":"")+(status.chordHeld?"  (gehalten)":""):l10n::tr("keyboard.chord_none"),juce::dontSendNotification);
    transport_.setText(juce::String(status.running?l10n::tr("keyboard.running"):status.syncArmed?l10n::tr("keyboard.sync_ready"):l10n::tr("keyboard.stopped"))+" | "+model::arrangerSectionName(status.section)+" | "+juce::String(tempo_.getValue(),1)+" BPM | 4/4"+(status.pending>=0?juce::String::fromUTF8(" | Nächster Abschnitt: ")+juce::String(model::arrangerSectionName(static_cast<model::ArrangerSection>(status.pending))):""),juce::dontSendNotification);
    for(int i=0;i<4;++i)mains_[i].setToggleState(status.variation==i,juce::dontSendNotification);
    for(int i=0;i<int(a.style.parts.size());++i)
    {
        juce::String label=i<int(a.style.parts.size())?juce::String::fromUTF8(a.style.parts[i].name.c_str()):"--";label+=" | MIDI "+juce::String(i<int(a.style.parts.size())?a.style.parts[i].channel:0)+" | "+juce::String(status.activity[i])+" Noten";
        const auto track=std::find_if(project->tracks.begin(),project->tracks.end(),
            [&](const auto& candidate){return candidate.id==a.parts[i].trackId;});
        if(track!=project->tracks.end())
        {
            const auto& instrument=track->instrument;
            label+=instrument.kind==model::InstrumentKind::soundFont?" | SF "+juce::String(instrument.bank)+":"+juce::String(instrument.program):
                instrument.kind==model::InstrumentKind::sampler?" | Sampler":juce::String::fromUTF8(" | Sinus / VST3 prüfen");
        }
        partLabels_[i].setText(label,juce::dontSendNotification);
    }
    commit_.setEnabled(status.takeReady&&!status.captureFailed&&!status.recording);record_.setEnabled(!status.recording&&!status.takeReady);endRecord_.setEnabled(status.recording);discard_.setEnabled(status.takeReady&&!status.recording);
    partControls_.setEnabled(!status.recording&&!status.takeReady);
    if(status.error){const l10n::Text errors[]{"",u8"Style benötigt durchgehend 4/4.",u8"Kein gültiger Style geladen.",u8"Ereignis-/Aufnahmegrenze erreicht. Take wird nicht unvollständig übernommen.",u8"Kein gültiger Akkord.",u8"Aktive Keyboard-/Begleitspuren enthalten Clips. Für einen neuen Live-Take leere Zielspuren verwenden.",u8"MIDI-Gerät verloren.",u8"Vorhandenen Take übernehmen oder verwerfen.","Aufnahme durch Zeitsprung unterbrochen; Take verwerfen."};status_.setText(errors[std::clamp(status.error,1,8)],juce::dontSendNotification);}
    midiStatus_.setText((router_.identifier().isEmpty()?"Kein Hardware-MIDI; virtuelle Tastatur aktiv":"MIDI: "+router_.identifier())+" | Aufgezeichnete Ereignisse: "+juce::String(status.recordedEvents),juce::dontSendNotification);
    for(int n=0;n<128;++n){bool down=commands_.keyboardKeyDown(n);if(down!=shown_[n]){shown_[n]=down;if(down)keys_.noteOn(16,n,.8f);else keys_.noteOff(16,n,0);}}
}
void KeyboardArrangerView::handleNoteOn(juce::MidiKeyboardState*,int ch,int n,float v){if(ch!=16)router_.virtualNote(n,int(v*127),true);}
void KeyboardArrangerView::handleNoteOff(juce::MidiKeyboardState*,int ch,int n,float v){if(ch!=16)router_.virtualNote(n,int(v*127),false);}
void KeyboardArrangerView::paint(juce::Graphics& g){g.fillAll(theme::background);}
void KeyboardArrangerView::resized()
{
    auto area=getLocalBounds();keyboard_.setBounds(area.removeFromBottom(88).reduced(8,0));area.removeFromBottom(8);viewport_.setBounds(area);const int count=int(commands_.arrangerSettings().style.parts.size()),footer=470+count*61;content_.setSize(std::max(1120,getWidth()-18),footer+158);int w=content_.getWidth();
    chord_.setBounds(12,8,w-250,42);daw_.setBounds(w-230,12,90,28);performance_.setBounds(w-132,12,120,28);transport_.setBounds(12,54,w-230,30);editStyle_.setBounds(w-210,54,198,30);
    styles_.setBounds(12,92,w-570,30);load_.setBounds(w-550,92,120,30);custom_.setBounds(w-422,92,120,30);newParts_.setBounds(w-294,92,170,30);styleTempo_.setBounds(w-116,92,104,30);
    int x=12;for(auto* b:{&start_,&stop_,&sync_,&intro_,&fill_,&break_,&ending_}){b->setBounds(x,136,(w-36)/7,32);x+=(w-24)/7;}
    for(int i=0;i<4;++i)mains_[i].setBounds(12+i*(w-24)/4,180,(w-40)/4,32);
    int index=0;for(auto* s:{&low_,&high_,&channel_,&volume_,&tempo_}){int col=index%3,row=index/3;int px=12+col*(w-24)/3,py=224+row*56;controlLabels_[index].setBounds(px,py,(w-30)/3,22);s->setBounds(px,py+22,(w-42)/3,28);++index;}
    hold_.setBounds(12,342,210,28);release_.setBounds(224,342,190,28);introDefault_.setBounds(420,342,155,28);syncDefault_.setBounds(580,342,210,28);
    partControls_.setBounds(12,386,w-24,66);
    for(int i=0;i<count;++i){const int y=462+i*61;partLabels_[i].setBounds(12,y,w-24,23);partEnabled_[i].setBounds(12,y+25,55,28);partVolume_[i].setBounds(72,y+25,w-440,28);fontButtons_[i].setBounds(w-350,y+25,120,28);samplerButtons_[i].setBounds(w-222,y+25,112,28);vstButtons_[i].setBounds(w-102,y+25,90,28);}
    inputs_.setBounds(12,footer,w-210,28);midiScan_.setBounds(w-190,footer,178,28);midiStatus_.setBounds(12,footer+33,w-24,26);
    record_.setBounds(12,footer+67,190,30);endRecord_.setBounds(210,footer+67,165,30);commit_.setBounds(383,footer+67,215,30);discard_.setBounds(606,footer+67,165,30);status_.setBounds(12,footer+102,w-24,28);hint_.setBounds(12,footer+131,w-24,20);
}
bool KeyboardArrangerView::runSmokeTest()
{
    refresh();const auto count=commands_.arrangerSettings().style.parts.size();
    for(auto size:{juce::Point<int>{800,500},juce::Point<int>{1280,760}})
    {
        setSize(size.x,size.y);if(viewport_.getHeight()<=0||!getLocalBounds().contains(keyboard_.getBounds())||!content_.getLocalBounds().contains(commit_.getBounds()))return false;
        for(std::size_t n=0;n<count;++n)if(!partLabels_[n].isVisible() || !partVolume_[n].isVisible() || !content_.getLocalBounds().contains(partVolume_[n].getBounds()))return false;
        if(count){viewport_.setViewPosition(0,100000);if(!viewport_.getViewArea().contains(partEnabled_[count-1].getBounds()))return false;viewport_.setViewPosition(0,0);}
    }
    if(count==model::maxArrangerParts && commands_.arrangerSettings().style.version==3)
    {
        partVolume_[count-1].setValue(.37,juce::sendNotificationSync);if(std::abs(commands_.arrangerSettings().parts[count-1].volume-.37)>1e-9)return false;
        partEnabled_[count-1].setToggleState(false,juce::dontSendNotification);partEnabled_[count-1].onClick();if(commands_.arrangerSettings().parts[count-1].enabled)return false;
    }
    return true;
}
}
