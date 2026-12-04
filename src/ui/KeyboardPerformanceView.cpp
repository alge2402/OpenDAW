#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/KeyboardPerformanceView.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/devices/MidiDevices.h>
#include <opendaw/model/MidiPitch.h>
namespace opendaw::ui
{
KeyboardPerformanceView::KeyboardPerformanceView(control::CommandService& c,MidiInputRouter& r):commands_(c),router_(r),keyboard_(keys_,c)
{
    addAndMakeVisible(viewport_);viewport_.setViewedComponent(&content_,false);
    for(auto* x:std::initializer_list<juce::Component*>{&map_,&templates_,&newName_,&keyboard_,&zones_,&inputs_,&presets_,&curve_,&name_,&zoneName_,&enabled_,&add_,&remove_,&instrument_,&sampler_,&vst_,&save_,&load_,&rename_,&duplicate_,&daw_,&panic_,&learn_,&rescan_,&arm_,&low_,&high_,&octave_,&transpose_,&volume_,&pan_,&velocityLow_,&velocityHigh_,&velocityGain_,&fixed_,&inputChannel_,&outputChannel_,&split_,&status_,&inputStatus_,&summary_,&instrumentStatus_})content_.addAndMakeVisible(x);
    addAndMakeVisible(map_);addAndMakeVisible(keyboard_);
    int index=0;
    for(auto item:{std::pair{&low_,l10n::tr("keyboard.low")}, {&high_,l10n::tr("keyboard.high")}, {&octave_,l10n::tr("style.octave")},{&transpose_,l10n::tr("keyboard.semitones")},{&volume_,l10n::tr("automation.volume")},{&pan_,l10n::tr("automation.pan")},{&velocityLow_,l10n::tr("keyboard.velocity_low")},{&velocityHigh_,l10n::tr("keyboard.velocity_high")},{&velocityGain_,"Velocity %"},{&fixed_,l10n::tr("keyboard.fixed_velocity")},{&inputChannel_,l10n::tr("keyboard.input_channel")},{&outputChannel_,l10n::tr("keyboard.output_channel")},{&split_,l10n::tr("keyboard.split_note")}})
    {
        auto label=std::make_unique<l10n::Label>();label->setText(item.second,juce::dontSendNotification);label->setColour(l10n::Label::textColourId,theme::text);content_.addAndMakeVisible(*label);labels_.push_back(std::move(label));
        item.first->setTitle(item.second);item.first->setSliderStyle(l10n::Slider::IncDecButtons);item.first->setTextBoxStyle(l10n::Slider::TextBoxLeft,false,65,26);
        item.first->onValueChange=[this]{if(!updating_)commit();};++index;
    }
    low_.setRange(0,127,1);high_.setRange(0,127,1);octave_.setRange(-4,4,1);transpose_.setRange(-48,48,1);
    volume_.setRange(0,2,.01);pan_.setRange(-1,1,.01);velocityLow_.setRange(1,127,1);velocityHigh_.setRange(1,127,1);velocityGain_.setRange(1,200,1);fixed_.setRange(1,127,1);inputChannel_.setRange(0,16,1);outputChannel_.setRange(0,16,1);split_.setRange(1,127,1);split_.setValue(60,juce::dontSendNotification);
    split_.onValueChange=[this]{if(!updating_){control::KeyboardCommand c;c.action=control::KeyboardCommand::Action::split;c.split=int(split_.getValue());send(c);}};
    curve_.addItemList({l10n::tr("keyboard.linear"),l10n::tr("keyboard.soft"),l10n::tr("keyboard.hard"),l10n::tr("keyboard.fixed")},1);curve_.setTitle(l10n::tr("keyboard.velocity_curve"));curve_.onChange=[this]{if(!updating_)commit();};
    zones_.setTitle(l10n::tr("keyboard.zones"));zones_.onChange=[this]{refresh();};
    zoneName_.setTitle(l10n::tr("keyboard.zone_name"));zoneName_.onReturnKey=[this]{commit();};enabled_.onClick=[this]{commit();};
    add_.onClick=[this]{control::KeyboardCommand c;c.action=control::KeyboardCommand::Action::create;c.zone.name="Zone "+std::to_string(model_.zones.size()+1);send(c);zones_.setSelectedId(int(model_.zones.size()));};
    remove_.onClick=[this]{if(auto* z=selected()){control::KeyboardCommand c;c.action=control::KeyboardCommand::Action::remove;c.zone=*z;send(c);}};
    instrument_.onClick=[this]{if(auto* z=selected())if(onInstrument)onInstrument(z->trackId);};
    sampler_.onClick=[this]{if(auto* z=selected())if(onSampler)onSampler(z->trackId);};
    vst_.onClick=[this]{if(auto* z=selected())if(onVst)onVst(z->trackId);};
    daw_.onClick=[this]{if(onDaw)onDaw();};panic_.onClick=[this]{keys_.reset();commands_.panicLiveMidi();};
    arm_.onClick=[this]{if(auto* z=selected()){router_.setTrack(z->trackId);send(control::SetRecordArm{z->trackId,router_.identifier().isEmpty()?std::uint8_t{0}:std::uint8_t{1}});}};
    learn_.onClick=[this]{learning_=true;learnedBefore_=int(commands_.keyboardInputSerial());status_.setText(juce::String::fromUTF8("Nächste Taste legt die erste Note der oberen Zone fest."),juce::dontSendNotification);};
    rescan_.onClick=[this]{devices_=devices::availableMidiInputs();inputs_.clear(juce::dontSendNotification);inputs_.addItem(l10n::tr("keyboard.no_midi"),1);inputs_.setSelectedId(1,juce::dontSendNotification);for(int i=0;i<devices_.size();++i){inputs_.addItem(devices_[i].name,i+2);if(devices_[i].identifier==router_.identifier())inputs_.setSelectedId(i+2,juce::dontSendNotification);}};
    inputs_.onChange=[this]{int i=inputs_.getSelectedId()-2;bool ok=router_.open(i>=0 && i<devices_.size()?devices_[i].identifier:juce::String{});status_.setText(ok?"MIDI-Eingang umgeschaltet.":juce::String::fromUTF8("MIDI-Eingang nicht geöffnet. Musikalischen Port statt DAW-Port wählen."),juce::dontSendNotification);};rescan_.onClick();
    auto preset=[this](control::PerformancePreset::Action action){send(control::PerformancePreset{action,name_.getText().toStdString(),action==control::PerformancePreset::Action::rename || action==control::PerformancePreset::Action::duplicate?newName_.getText().toStdString():std::string{}});};
    save_.onClick=[preset]{preset(control::PerformancePreset::Action::save);};load_.onClick=[preset]{preset(control::PerformancePreset::Action::load);};rename_.onClick=[preset]{preset(control::PerformancePreset::Action::rename);};duplicate_.onClick=[preset]{preset(control::PerformancePreset::Action::duplicate);};
    presets_.onChange=[this]{name_.setText(presets_.getText(),false);};name_.setTitle("Performance-Presetname");name_.setText("Live Performance",false);
    newName_.setText("Neuer Presetname",false);newName_.setTitle(juce::String::fromUTF8("Neuer Name für Umbenennen / Duplizieren"));
    rename_.setTooltip("Presetname ist Quelle; neuer Presetname ist Ziel.");duplicate_.setTooltip(rename_.getTooltip());
    for(auto* l:{&status_,&inputStatus_,&summary_,&instrumentStatus_}){l->setColour(l10n::Label::textColourId,theme::text);l->setFont(juce::FontOptions(13));}
    templates_.addItemList({"Grand Piano","Piano & Strings","Bass / Piano Split","Live Performance"},1);templates_.setText("Vorlage anlegen",juce::dontSendNotification);
    templates_.onChange=[this]
    {
        const int choice=templates_.getSelectedId();if(choice<1)return;
        const auto font=commands_.defaultSoundFont();
        if(!font.bank){status_.setText("Zuerst Standard-SoundFont im Instrumentbrowser laden.",juce::dontSendNotification);return;}
        const int count=choice==1?1:choice==4?3:2;
        while(int(commands_.keyboardPerformance().zones.size())>count){control::KeyboardCommand c;c.action=control::KeyboardCommand::Action::remove;c.zone=commands_.keyboardPerformance().zones.back();if(!commands_.execute(c).ok())return;}
        while(int(commands_.keyboardPerformance().zones.size())<count){control::KeyboardCommand c;c.action=control::KeyboardCommand::Action::create;c.zone.name="Zone "+std::to_string(commands_.keyboardPerformance().zones.size()+1);if(!commands_.execute(c).ok())return;}
        for(int i=0;i<count;++i)
        {
            auto z=commands_.keyboardPerformance().zones[i];z.enabled=true;z.low=0;z.high=127;z.octave=z.transpose=0;z.inputChannel=z.outputChannel=0;z.volume=1;z.pan=0;z.curve=model::VelocityCurve::linear;z.velocityLow=1;z.velocityHigh=127;z.velocityGain=100;
            int program=0;if(choice==2 && i==1){z.name="Strings";program=48;z.volume=.6;}
            else if(choice>=3 && i==0){z.name="Bass";program=32;z.high=59;}
            else if(choice==4 && i==2){z.name="Pad";program=88;z.low=60;z.volume=.5;}
            else {z.name="Piano";if(choice>=3)z.low=60;}
            control::KeyboardCommand c;c.action=control::KeyboardCommand::Action::update;c.zone=z;
            auto result=commands_.execute(c);if(result.ok())result=commands_.execute(control::AssignDefaultSoundFont{z.trackId,0,program});
            if(!result.ok()){status_.setText(l10n::errorText(result.error),juce::dontSendNotification);refresh();return;}
        }
        name_.setText(templates_.getText(),false);control::KeyboardCommand c;c.action=control::KeyboardCommand::Action::rename;c.name=templates_.getText().toStdString();send(c);
    };
    keys_.addListener(this);keyboard_.setTitle("Live-Keyboard, MIDI 0 bis 127");setSize(900,640);refresh();startTimerHz(30);
}
KeyboardPerformanceView::~KeyboardPerformanceView(){stopTimer();keys_.removeListener(this);viewport_.setViewedComponent(nullptr,false);}
model::KeyboardZone* KeyboardPerformanceView::selected(){const auto i=zones_.getSelectedId()-1;return i>=0 && i<int(model_.zones.size())?&model_.zones[i]:nullptr;}
void KeyboardPerformanceView::send(const control::Command& c)
{
    const auto result=commands_.execute(c);status_.setText(result.ok()?juce::String::fromUTF8("Konfiguration übernommen; Instrumentbereitschaft siehe Status."):l10n::errorText(result.error),juce::dontSendNotification);refresh();
}
void KeyboardPerformanceView::commit()
{
    if(updating_)return;auto* z=selected();if(!z)return;auto v=*z;
    v.name=zoneName_.getText().toStdString();v.enabled=enabled_.getToggleState();v.low=int(low_.getValue());v.high=int(high_.getValue());v.octave=int(octave_.getValue());v.transpose=int(transpose_.getValue());v.volume=volume_.getValue();v.pan=pan_.getValue();v.velocityLow=int(velocityLow_.getValue());v.velocityHigh=int(velocityHigh_.getValue());v.velocityGain=int(velocityGain_.getValue());v.fixedVelocity=int(fixed_.getValue());v.inputChannel=int(inputChannel_.getValue());v.outputChannel=int(outputChannel_.getValue());v.curve=static_cast<model::VelocityCurve>(curve_.getSelectedId()-1);
    control::KeyboardCommand c;c.action=control::KeyboardCommand::Action::update;c.zone=v;send(c);
}
void KeyboardPerformanceView::refresh()
{
    const juce::ScopedValueSetter<bool> guard(updating_,true);model_=commands_.keyboardPerformance();revision_=commands_.snapshot().revision;
    auto selection=zones_.getSelectedId();zones_.clear(juce::dontSendNotification);
    for(std::size_t i=0;i<model_.zones.size();++i){const auto& z=model_.zones[i];zones_.addItem(juce::String(z.enabled?"ON  ":"OFF ")+juce::String::fromUTF8(z.name.c_str())+"  ["+juce::String(z.low)+".."+juce::String(z.high)+"]",int(i+1));}
    zones_.setSelectedId(std::clamp(selection,1,std::max(1,int(model_.zones.size()))),juce::dontSendNotification);
    add_.setEnabled(model_.zones.size()<model::maxKeyboardZones);add_.setTooltip(juce::String::fromUTF8("Vier Zonen maximal; vorhandene Track-, Stimmen- und Speicherbudgets gelten zusätzlich."));
    const auto* z=selected();for(auto* b:{&remove_,&instrument_,&sampler_,&vst_,&arm_})b->setEnabled(z!=nullptr);
    if(z)
    {
        zoneName_.setText(juce::String::fromUTF8(z->name.c_str()),false);enabled_.setToggleState(z->enabled,juce::dontSendNotification);
        for(auto item:{std::pair{&low_,double(z->low)},{&high_,double(z->high)},{&octave_,double(z->octave)},{&transpose_,double(z->transpose)},{&volume_,z->volume},{&pan_,z->pan},{&velocityLow_,double(z->velocityLow)},{&velocityHigh_,double(z->velocityHigh)},{&velocityGain_,double(z->velocityGain)},{&fixed_,double(z->fixedVelocity)},{&inputChannel_,double(z->inputChannel)},{&outputChannel_,double(z->outputChannel)}})item.first->setValue(item.second,juce::dontSendNotification);
        curve_.setSelectedId(int(z->curve)+1,juce::dontSendNotification);
    }
    presets_.clear(juce::dontSendNotification);int i=1;for(const auto& n:commands_.performancePresets())presets_.addItem(juce::String::fromUTF8(n.c_str()),i++);
    if(model_.zones.size()>1)split_.setValue(model_.zones[1].low,juce::dontSendNotification);
    repaint();
}
void KeyboardPerformanceView::timerCallback()
{
    if(!isShowing())return;if(revision_!=commands_.snapshot().revision)refresh();
    if(learning_ && int(commands_.keyboardInputSerial())!=learnedBefore_ && commands_.keyboardInputNote()>0){learning_=false;split_.setValue(commands_.keyboardInputNote());}
    for(int n=0;n<128;++n){bool down=commands_.keyboardKeyDown(n);if(down!=shown_[n]){shown_[n]=down;if(down)keys_.noteOn(16,n,.75f);else keys_.noteOff(16,n,0);}}
    juce::String text="Zonen "+juce::String(int(model_.zones.size()))+(model_.zones.size()==model::maxKeyboardZones?"/4 (Limit erreicht) | ":"/4 | ");for(std::size_t i=0;i<model_.zones.size();++i)text+=juce::String::fromUTF8(model_.zones[i].name.c_str())+": "+juce::String(commands_.keyboardZoneActivity(i))+"  ";summary_.setText(text,juce::dontSendNotification);
    inputStatus_.setText((router_.identifier().isEmpty()?"Hardware-MIDI getrennt | Virtuelle Tastatur bereit":"MIDI verbunden: "+router_.identifier())+" | Letzte MIDI-Note "+juce::String(commands_.keyboardInputNote()),juce::dontSendNotification);
    const auto build=commands_.audioBuildStatus();juce::String state=build->building?"Instrumente werden vorbereitet...":build->error.empty()?"Audio-Graph bereit":"Audio-Fehler: "+juce::String::fromUTF8(build->error.c_str());
    if(!build->warnings.empty())state="Instrumentwarnung: "+juce::String::fromUTF8(build->warnings.front().c_str());
    for(const auto& s:commands_.pluginStatuses())if(!s.loaded)state="VST3 nicht bereit: "+juce::String::fromUTF8(s.message.c_str());
    instrumentStatus_.setText(state,juce::dontSendNotification);map_.repaint();
}
void KeyboardPerformanceView::handleNoteOn(juce::MidiKeyboardState*,int channel,int note,float velocity){if(channel!=16)router_.virtualNote(note,int(velocity*127),true);}
void KeyboardPerformanceView::handleNoteOff(juce::MidiKeyboardState*,int channel,int note,float velocity){if(channel!=16)router_.virtualNote(note,int(velocity*127),false);}
void KeyboardPerformanceView::ZoneMap::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff171c27));const auto& zones=commands.keyboardPerformance().zones;const float unit=getWidth()/128.0f;
    for(int n=0;n<128;++n)if(commands.keyboardKeyDown(n)){g.setColour(juce::Colour(0x5585e5ad));g.fillRect(n*unit,0.0f,unit,float(getHeight()));}
    for(std::size_t i=0;i<zones.size();++i)
    {
        const auto& z=zones[i];const float y=2+float(i)*21;g.setColour(juce::Colour::fromHSV(float(i)*.19f,.5f,.85f,z.enabled?.85f:.2f));
        g.fillRoundedRectangle(z.low*unit,y,(z.high-z.low+1)*unit,18,3);g.setColour(juce::Colours::white);g.setFont(12);
        g.drawText(juce::String::fromUTF8(z.name.c_str())+"  "+juce::String(z.low)+".."+juce::String(z.high)+"  "+juce::String(z.octave*12+z.transpose)+" HT",int(z.low*unit)+4,int(y),std::max(1,int((z.high-z.low+1)*unit)-8),18,juce::Justification::centredLeft);
    }
    g.setColour(juce::Colours::lightgrey);for(int n=0;n<128;n+=12)g.drawText(juce::String(n),int(n*unit),87,30,20,juce::Justification::centredLeft);
}
void KeyboardPerformanceView::paint(juce::Graphics& g){g.fillAll(theme::background);}
void KeyboardPerformanceView::resized()
{
    auto editor=getLocalBounds();keyboard_.setBounds(editor.removeFromBottom(86).reduced(8,0));editor.removeFromBottom(8);map_.setBounds(editor.removeFromBottom(110).reduced(8,0));editor.removeFromBottom(8);viewport_.setBounds(editor);content_.setSize(std::max(760,getWidth()-18),620);const int w=content_.getWidth();
    presets_.setBounds(12,12,210,28);name_.setBounds(230,12,200,28);save_.setBounds(438,12,100,28);load_.setBounds(546,12,88,28);daw_.setBounds(w-112,12,100,28);
    newName_.setBounds(12,48,210,28);rename_.setBounds(230,48,120,28);duplicate_.setBounds(358,48,120,28);templates_.setBounds(486,48,w-610,28);panic_.setBounds(w-112,48,100,28);
    inputs_.setBounds(12,88,w-210,28);rescan_.setBounds(w-190,88,178,28);inputStatus_.setBounds(12,120,w-24,28);
    zones_.setBounds(12,158,w-300,30);add_.setBounds(w-280,158,90,30);remove_.setBounds(w-182,158,170,30);
    summary_.setBounds(12,194,w-24,28);zoneName_.setBounds(12,232,180,28);enabled_.setBounds(200,232,115,28);curve_.setBounds(323,232,120,28);arm_.setBounds(451,232,150,28);
    int i=0;for(auto* slider:{&low_,&high_,&octave_,&transpose_,&volume_,&pan_,&velocityLow_,&velocityHigh_,&velocityGain_,&fixed_,&inputChannel_,&outputChannel_})
    {int col=i%3,row=i/3,x=12+col*(w-24)/3,y=278+row*49;labels_[i]->setBounds(x,y,(w-24)/3,20);slider->setBounds(x,y+20,(w-42)/3,26);++i;}
    labels_[12]->setBounds(12,484,130,24);split_.setBounds(145,484,145,28);learn_.setBounds(300,484,140,28);
    instrument_.setBounds(12,527,190,30);sampler_.setBounds(210,527,110,30);vst_.setBounds(328,527,110,30);instrumentStatus_.setBounds(450,521,w-462,42);
    status_.setBounds(12,574,w-24,42);
}
bool KeyboardPerformanceView::runSmokeTest()
{
    for(auto size:{juce::Point<int>{760,550},juce::Point<int>{1200,700}}){setSize(size.x,size.y);if(viewport_.getHeight()<=0 || keyboard_.getWidth()<700 || !getLocalBounds().contains(keyboard_.getBounds()) || !content_.getLocalBounds().contains(status_.getBounds()))return false;}
    return true;
}
}
