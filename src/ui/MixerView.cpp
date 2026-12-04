#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MixerView.h>
#include <opendaw/ui/ChannelEffectsView.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include <opendaw/ui/ChannelColours.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
#include <cmath>
#include <iostream>
namespace opendaw::ui
{
namespace
{
double db(float value){return value>0?20*std::log10(value):-120;}
class StereoMeterView final : public juce::Component,public juce::SettableTooltipClient
{
public:
    engine::StereoMeter value;std::function<void()> reset;
    void mouseDown(const juce::MouseEvent&) override{if(reset)reset();}
    void paint(juce::Graphics& g) override
    {
        const auto body=getLocalBounds().reduced(2).withTrimmedBottom(12);if(body.getHeight()<8)return;
        auto y=[&](double d){return static_cast<float>(body.getBottom()-(std::clamp(d,-60.0,6.0)+60)/66*body.getHeight());};
        g.setFont(juce::FontOptions(9));
        for(const int level:{0,-6,-12,-24,-48,-60}){g.setColour(theme::muted);g.drawText(juce::String(level),0,juce::roundToInt(y(level))-5,20,10,juce::Justification::centredRight);g.setColour(theme::line);g.drawHorizontalLine(juce::roundToInt(y(level)),22,float(getWidth()));}
        for(unsigned ch=0;ch<2;++ch)
        {
            const auto x=24+int(ch)*12;const auto top=y(db(value.peak[ch]));g.setColour(juce::Colour(0xff10151a));g.fillRect(x,body.getY(),9,body.getHeight());
            for(int row=juce::roundToInt(top);row<body.getBottom();++row){const auto level=6.0-(row-body.getY())*66.0/body.getHeight();g.setColour(level>=0?juce::Colour(0xffed6a68):level>=-6?juce::Colour(0xffe8bf63):juce::Colour(0xff51c5a5));g.fillRect(x,row,9,1);}
            g.setColour(juce::Colours::white.withAlpha(.45f));const auto rms=y(db(value.rms[ch]));g.fillRect(float(x+2),rms,3.0f,float(body.getBottom())-rms);
            g.setColour(theme::text);g.drawHorizontalLine(juce::roundToInt(y(db(value.hold[ch]))),float(x),float(x+9));
            g.setColour(value.clipping[ch]?juce::Colour(0xffff5555):theme::line);g.fillRect(x,body.getY(),9,3);
            g.setColour(theme::muted);g.drawText(ch?"R":"L",x,body.getBottom(),9,12,juce::Justification::centred);
        }
    }
};
}
class MixerView::ChannelStrip final : public juce::Component
{
public:
    model::ObjectId id{};l10n::Slider volume,pan;l10n::ToggleButton mute{"M"},solo{"S"};
    std::function<void(model::MixerParameter,double)> commit;std::function<void()> select,automation,editEffects,arm;
    std::function<control::Result(const control::Command&)> send;
    std::function<void(control::ControlKind)> learn;
    explicit ChannelStrip(bool master):master_(master)
    {
        addAndMakeVisible(scroll_);scroll_.setViewedComponent(&body_,false);scroll_.setScrollBarsShown(true,false);
        for(auto* c:std::initializer_list<juce::Component*>{&name_,&source_,&inserts_,&insertNames_,&edit_,&eq_,&volume,&pan,&mute,&solo,&arm_,&modeBox_,&meter_,&readout_})body_.addAndMakeVisible(c);
        for(auto* label:{&name_,&source_,&insertNames_,&eq_,&readout_}){label->setJustificationType(juce::Justification::centred);label->setInterceptsMouseClicks(false,false);label->setColour(l10n::Label::textColourId,theme::muted);}
        name_.setColour(l10n::Label::textColourId,theme::text);name_.setFont(juce::FontOptions(14,juce::Font::bold));source_.setFont(juce::FontOptions(10));insertNames_.setFont(juce::FontOptions(11));readout_.setFont(juce::FontOptions(10));
        eq_.setText(l10n::tr("mixer.eq_planned"),juce::dontSendNotification);eq_.setFont(juce::FontOptions(10));eq_.setEnabled(false);
        inserts_.setButtonText(l10n::tr("plugins.effects_type"));inserts_.setToggleState(true,juce::dontSendNotification);inserts_.onClick=[this]{resized();};edit_.setButtonText(l10n::tr("mixer.edit"));edit_.onClick=[this]{if(editEffects)editEffects();};
        volume.setRange(0,2,.0001);volume.setSkewFactorFromMidPoint(.25);volume.setSliderStyle(l10n::Slider::LinearVertical);volume.setTextBoxStyle(l10n::Slider::TextBoxBelow,false,82,22);volume.setDoubleClickReturnValue(true,1);
        volume.textFromValueFunction=[](double v){return v<=0?juce::String("-inf dB"):juce::String(20*std::log10(v),1)+" dB";};volume.valueFromTextFunction=[](const juce::String& text){return text.containsIgnoreCase("inf")?0.0:std::pow(10.0,text.getDoubleValue()/20);};
        pan.setRange(-1,1,.001);pan.setSliderStyle(l10n::Slider::RotaryHorizontalVerticalDrag);pan.setTextBoxStyle(l10n::Slider::TextBoxRight,false,54,18);pan.setDoubleClickReturnValue(true,0);
        volume.setTooltip("Post-Fader-Gain. Doppelklick: 0 dB. Zahl anklicken: dB eingeben. Read folgt der Automation.");pan.setTooltip("Panorama -1 links / 0 Mitte / +1 rechts; Zahl editierbar. Doppelklick: Mitte.");mute.setTooltip("Mute; diskret automatisierbar");solo.setTooltip(juce::String::fromUTF8("Solo; alle anderen Spuren werden unterdrückt"));arm_.setTooltip("MIDI Record-Arm. Eingang: Optionen > MIDI. Audioaufnahme nicht implementiert.");arm_.onClick=[this]{if(arm)arm();};arm_.setColour(l10n::ToggleButton::tickColourId,juce::Colours::red);arm_.setEnabled(false);meter_.setTooltip(juce::String::fromUTF8("Post-Fader Peak / RMS (100 ms), 1 s Hold. Klick: Clip/Hold zurücksetzen."));
        modeBox_.addItem(l10n::tr("automation.off"),1);modeBox_.addItem(l10n::tr("automation.read"),2);modeBox_.addItem(l10n::tr("automation.write"),3);modeBox_.setTooltip("Off: Basiswerte. Read: Kurven. Write: nur bewusste Benutzergesten aufnehmen.");modeBox_.onChange=[this]{if(send)send(control::MixerTransaction{{control::SetAutomationMode{id,static_cast<model::AutomationMode>(modeBox_.getSelectedId()-1)}}});};
        auto bind=[this](l10n::Slider& slider,model::MixerParameter p,bool& editing)
        {
            slider.onDragStart=[this,&slider,p,&editing]{editing=true;if(select)select();if(mode_==model::AutomationMode::write && playing_ && send){const auto r=send(control::BeginAutomationWrite{id,static_cast<model::AutomationTarget>(p),slider.getValue()});if(r.ok())writeToken_=r.id;}};
            slider.onValueChange=[this,&slider,p,&editing]{if(editing){if(writeToken_ && send)send(control::UpdateAutomationWrite{writeToken_,slider.getValue()});}else userValue(p,slider.getValue());};
            slider.onDragEnd=[this,&slider,p,&editing]{if(writeToken_ && send){send(control::UpdateAutomationWrite{writeToken_,slider.getValue()});const auto r=send(control::EndAutomationWrite{writeToken_});if(!r.ok())send(control::CancelAutomationWrite{});writeToken_=0;}else if(commit)commit(p,slider.getValue());editing=false;};
        };
        volume.setPopupMenuEnabled(false);pan.setPopupMenuEnabled(false);volume.addMouseListener(this,false);pan.addMouseListener(this,false);
        bind(volume,model::MixerParameter::volume,volumeEditing_);bind(pan,model::MixerParameter::pan,panEditing_);
        mute.onClick=[this]{userValue(model::MixerParameter::mute,mute.getToggleState()?1:0);};solo.onClick=[this]{if(commit)commit(model::MixerParameter::solo,solo.getToggleState()?1:0);};
        mute.setVisible(!master);solo.setVisible(!master);arm_.setVisible(!master);
        meter_.reset=[this]{if(send)send(control::ResetMeterClipping{id});};
    }
    void userValue(model::MixerParameter p,double value)
    {
        if(p==model::MixerParameter::mute && readMute_)return;
        if(select)select();
        if(mode_==model::AutomationMode::write && playing_ && p!=model::MixerParameter::solo && send)
        {const auto r=send(control::BeginAutomationWrite{id,static_cast<model::AutomationTarget>(p),value});if(r.ok()){const auto end=send(control::EndAutomationWrite{r.id,true});if(!end.ok())send(control::CancelAutomationWrite{});}return;}
        if(commit)commit(p,value);
    }
    void sync(const juce::String& name,const juce::String& source,const model::MixerState& base,const control::ChannelAutomationInfo& info,const std::vector<model::EffectSlot>& effects,bool expanded)
    {
        name_.setText(name,juce::dontSendNotification);source_.setText(source,juce::dontSendNotification);colour_=master_?theme::accent:channelColour(id,info.colour);mode_=info.mode;modeBox_.setSelectedId(static_cast<int>(info.mode)+1,juce::dontSendNotification);
        if(!volumeEditing_)volume.setValue(base.volume,juce::dontSendNotification);if(!panEditing_)pan.setValue(base.pan,juce::dontSendNotification);mute.setToggleState(base.mute,juce::dontSendNotification);solo.setToggleState(base.solo,juce::dontSendNotification);
        readMute_=info.mode==model::AutomationMode::read && info.enabled[2] && info.pointCount[2]>0;
        mute.setEnabled(!readMute_);
        mute.setTooltip(readMute_?juce::String::fromUTF8("Mute folgt der Read-Automation. Zum manuellen Schalten Automation auf Off stellen oder die Mute-Kurve deaktivieren; Write zeichnet bewusste Änderungen auf."):juce::String::fromUTF8("Mute; diskret automatisierbar. Off verwendet den Basiswert, Write zeichnet bewusste Änderungen auf."));
        juce::String names;for(std::size_t i=0;i<std::min(effects.size(),std::size_t{2});++i)names+=juce::String::fromUTF8(effects[i].name.c_str())+(effects[i].bypassed?" [B]":"")+"\n";if(names.isEmpty())insertNames_.setText(l10n::tr("mixer.no_slots"),juce::dontSendNotification);else insertNames_.setText(names,juce::dontSendNotification);expanded_=expanded;resized();repaint();
    }
    void proxy(bool value){solo.setEnabled(!value);arm_.setVisible(!value);edit_.setButtonText(l10n::tr(value?"cluster.sync.automation":"mixer.edit"));editEffects=value?automation:normalEffects_;}
    std::function<void()> normalEffects_;
    void recording(const control::MidiRecordingStatus& status,bool midi,const control::AudioRecordingStatus& audio)
    {
        const auto armed=midi?status.armedTrack==id:audio.armedTrack==id;
        arm_.setEnabled(!status.recording && !audio.busy);
        arm_.setToggleState(armed,juce::dontSendNotification);
        arm_.setButtonText(armed && (status.recording || audio.busy)?"REC":"R");
    }
    void live(const engine::MixerChannelState& value,bool playing)
    {
        playing_=playing;if(!volumeEditing_)volume.setValue(value.volume,juce::dontSendNotification);if(!panEditing_)pan.setValue(value.pan,juce::dontSendNotification);mute.setToggleState(value.mute,juce::dontSendNotification);
        const auto changed=readout_.getText().isEmpty() || meter_.value.peak!=value.meter.peak || meter_.value.rms!=value.meter.rms || meter_.value.hold!=value.meter.hold || meter_.value.clipping!=value.meter.clipping;
        if(!changed)return;meter_.value=value.meter;meter_.repaint();
        const auto peak=std::max(value.meter.peak[0],value.meter.peak[1]),rms=std::max(value.meter.rms[0],value.meter.rms[1]);readout_.setText("Pk "+(peak>0?juce::String(db(peak),1):"-inf")+" | RMS "+(rms>0?juce::String(db(rms),1):"-inf"),juce::dontSendNotification);
    }
    void selected(bool selected){if(selected_!=selected){selected_=selected;repaint();}}
    void resized() override
    {
        scroll_.setBounds(getLocalBounds().reduced(4,6));const auto bodyHeight=std::max(scroll_.getHeight(),expanded_?440:290);body_.setSize(std::max(1,scroll_.getWidth()-(bodyHeight>scroll_.getHeight()?scroll_.getScrollBarThickness():0)),bodyHeight);
        auto r=body_.getLocalBounds().reduced(2,0);name_.setBounds(r.removeFromTop(22));source_.setBounds(r.removeFromTop(18));const auto detailed=expanded_;
        for(auto* c:std::initializer_list<juce::Component*>{&inserts_,&insertNames_,&edit_,&eq_})c->setVisible(detailed);
        if(detailed){inserts_.setBounds(r.removeFromTop(24));const bool open=inserts_.getToggleState();insertNames_.setVisible(open);edit_.setVisible(open);if(open){insertNames_.setBounds(r.removeFromTop(34));edit_.setBounds(r.removeFromTop(22));}eq_.setBounds(r.removeFromTop(17));}
        pan.setBounds(r.removeFromTop(detailed?40:32));auto buttons=r.removeFromTop(22);mute.setBounds(buttons.removeFromLeft(buttons.getWidth()/3));solo.setBounds(buttons.removeFromLeft(buttons.getWidth()/2));arm_.setBounds(buttons);modeBox_.setBounds(r.removeFromTop(24));r.removeFromTop(3);readout_.setBounds(r.removeFromBottom(16));meter_.setBounds(r.removeFromRight(50));volume.setBounds(r);
    }
    void paint(juce::Graphics& g) override{g.fillAll(selected_?theme::header:theme::panel);g.setColour(colour_);g.fillRect(0,0,getWidth(),4);g.setColour(selected_?colour_:theme::line);g.drawRect(getLocalBounds(),selected_?2:1);}
    void mouseDown(const juce::MouseEvent& event) override
    {
        if(select)select();if(!event.mods.isPopupMenu())return;
        juce::PopupMenu menu;menu.addItem(5,l10n::tr("mixer.learn_volume"));menu.addItem(6,l10n::tr("mixer.learn_pan"));menu.addItem(1,l10n::tr("mixer.volume_reset"));menu.addItem(2,l10n::tr("mixer.automation"));menu.addItem(3,"FX-Inserts / Automation...");menu.addItem(4,l10n::tr("mixer.reset_peak"));if(!master_){juce::PopupMenu colours;for(int n=0;n<8;++n)colours.addColouredItem(10+n,"Farbe "+juce::String(n+1),channelColour(n));menu.addSubMenu(l10n::tr("mixer.track_colour"),colours);}
        juce::Component::SafePointer<ChannelStrip> safe(this);menu.showMenuAsync({},[safe](int action){if(!safe)return;if(action==5 && safe->learn)safe->learn(safe->master_?control::ControlKind::masterVolume:control::ControlKind::trackVolume);if(action==6 && safe->learn)safe->learn(safe->master_?control::ControlKind::masterPan:control::ControlKind::trackPan);if(action==1)safe->userValue(model::MixerParameter::volume,1);if(action==2 && safe->automation)safe->automation();if(action==3 && safe->editEffects)safe->editEffects();if(action==4 && safe->send)safe->send(control::ResetMeterClipping{safe->id});if(action>=10 && action<18 && safe->send)safe->send(control::MixerTransaction{{control::SetChannelColour{safe->id,channelColour(action-10).getARGB()}}});});
    }
private:
    juce::Component body_;
    juce::Viewport scroll_;
    l10n::Label name_,source_,insertNames_,eq_,readout_;l10n::ToggleButton inserts_,arm_{"R"};l10n::TextButton edit_;l10n::ComboBox modeBox_;
    StereoMeterView meter_;model::AutomationMode mode_{model::AutomationMode::read};
    juce::Colour colour_{theme::accent};bool master_{},expanded_{true},selected_{},volumeEditing_{},panEditing_{},playing_{},readMute_{};std::uint64_t writeToken_{};
};
MixerView::MixerView(control::CommandService& api):commands_(api),master_(std::make_unique<ChannelStrip>(true))
{
    layout_.setButtonText(l10n::tr("mixer.layout"));
    addAndMakeVisible(host_);host_.onClick=[this]{if(onChooseHost)onChooseHost();};
    host_.setTooltip(l10n::tr("cluster.home.choose_host")+" | "+l10n::tr("h3.remote.scope"));
    addAndMakeVisible(viewport_);addAndMakeVisible(*master_);addAndMakeVisible(layout_);viewport_.setViewedComponent(&content_,false);viewport_.setScrollBarsShown(false,true);
    master_->send=[this](const control::Command& c){return send(c);};master_->select=[this]{selectChannel(0);if(onChannelSelected)onChannelSelected(0);};master_->automation=[this]{if(onAutomationRequested)onAutomationRequested(0);};master_->editEffects=[this]{showEffects(0);};
    master_->learn=[this](control::ControlKind kind){if(onMidiLearnRequested)onMidiLearnRequested({kind,0});};
    master_->commit=[this](model::MixerParameter p,double value){if(onChannelSelected)onChannelSelected(0);send(control::SetMasterParameter{p==model::MixerParameter::volume?model::MasterParameter::volume:model::MasterParameter::pan,value});};
    layout_.onClick=[this]{auto value=layout();value.expanded=!value.expanded;if(onExpandedChanged)onExpandedChanged(value.expanded);else send(control::MixerTransaction{{control::SetMixerLayout{value}}});};
    addAndMakeVisible(width_);width_.setRange(112,260,1);width_.setValue(156,juce::dontSendNotification);width_.setSliderStyle(juce::Slider::LinearHorizontal);width_.setTextBoxStyle(juce::Slider::TextBoxRight,false,44,22);width_.setTooltip(l10n::tr("view.channel_width"));width_.onValueChange=[this]{if(onWidthChanged)onWidthChanged(int(width_.getValue()));};refresh();startTimerHz(30);
}
MixerView::~MixerView(){stopTimer();delete effectsWindow_.getComponent();viewport_.setViewedComponent(nullptr,false);}
control::Result MixerView::send(const control::Command& c)
{
    if(const auto* tx=std::get_if<control::MixerTransaction>(&c))for(const auto& edit:tx->edits)if(const auto* colour=std::get_if<control::SetChannelColour>(&edit))
    {
        const auto group=colourGroup(*commands_.clusterProject(),colour->channel);
        if(group!=colour->channel){auto grouped=*tx;for(auto& change:grouped.edits)if(auto* value=std::get_if<control::SetChannelColour>(&change))value->channel=colourGroup(*commands_.clusterProject(),value->channel);return send(control::Command{std::move(grouped)});}
    }
    if(onCommand)return onCommand(c);const auto r=commands_.execute(c);if(std::holds_alternative<control::MixerTransaction>(c) || std::holds_alternative<control::SetTrackMixerParameter>(c) || std::holds_alternative<control::SetMasterParameter>(c))refresh();return r;
}
void MixerView::selectChannel(model::ObjectId id){commands_.setControllerChannel(id);selected_=id;for(auto& c:channels_)c->selected(c->id==id);master_->selected(id==0);}
void MixerView::showEffects(model::ObjectId id)
{
    delete effectsWindow_.getComponent();auto view=std::make_unique<ChannelEffectsView>(commands_,id);view->onCommand=[this](const control::Command& c){return send(c);};effectsWindow_=new PluginUtilityWindow(id?"Spur-Inserts":"Master-Inserts",std::move(view),*this,true);
}
void MixerView::refresh()
{
    const auto snapshot=commands_.snapshot();std::vector<control::TrackSummary> tracks;
    for(std::size_t offset=0;;){auto page=commands_.tracks(offset,128,snapshot.revision);if(!page.result.ok())return;tracks.insert(tracks.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;offset=*page.nextOffset;}
    {const auto project=commands_.clusterProject();for(auto& t:tracks)t.colour=groupColour(*project,t.id).getARGB();}
    {auto all=tracks;tracks.clear();const auto append=[&](const auto& self,const auto& row)->void{tracks.push_back(row);for(const auto& child:all)if(child.submixId==row.id)self(self,child);};for(const auto& root:all)if(!root.submixId)append(append,root);}
    bool rebuild=tracks.size()!=channels_.size();for(std::size_t i=0;i<tracks.size() && !rebuild;++i)rebuild=tracks[i].id!=channels_[i]->id;
    if(rebuild)
    {
        channels_.clear();for(const auto& track:tracks)
        {
            auto strip=std::make_unique<ChannelStrip>(false);strip->id=track.id;const auto id=track.id;
            strip->learn=[this,id](control::ControlKind kind){if(onMidiLearnRequested)onMidiLearnRequested({kind,id});};
            strip->arm=[this,id]{if(onRecordArm)onRecordArm(id);};strip->send=[this](const control::Command& c){return send(c);};strip->select=[this,id]{selectChannel(id);if(onChannelSelected)onChannelSelected(id);};strip->automation=[this,id]{if(onAutomationRequested)onAutomationRequested(id);};strip->editEffects=[this,id]{showEffects(id);};strip->normalEffects_=strip->editEffects;strip->commit=[this,id](model::MixerParameter p,double value){if(onChannelSelected)onChannelSelected(id);send(control::SetTrackMixerParameter{id,p,value});};content_.addAndMakeVisible(*strip);channels_.push_back(std::move(strip));
        }
    }
    const auto expanded=layout().expanded;
    const auto pluginSlots=commands_.pluginSlots().items;
    for(std::size_t i=0;i<tracks.size();++i){const auto& t=tracks[i];auto automationInfo=commands_.channelAutomation(t.id).info;automationInfo.colour=t.colour;juce::String source=t.kind==model::TrackKind::audio?"Audio -> Master":t.instrument.kind==model::InstrumentKind::sine?"Sinus -> Master":t.instrument.kind==model::InstrumentKind::sampler?"OpenDAW Sampler":"SF B "+juce::String(t.instrument.bank)+" / P "+juce::String(t.instrument.program);for(const auto& p:pluginSlots)if(p.channel==t.id && p.instrument)source="VST3: "+juce::String::fromUTF8(p.description.name.c_str());if(t.kind==model::TrackKind::clusterHost)source=l10n::Localization::instance().translate("cluster.sync.masterTrack");else if(t.kind==model::TrackKind::submix)source="SUBMIX -> Master";else if(t.submixId)for(const auto& group:tracks)if(group.id==t.submixId)source="-> "+juce::String::fromUTF8(group.name.c_str());auto effects=commands_.channelEffects(t.id).items;for(auto& e:effects)for(const auto& p:pluginSlots)if(p.id==e.id)e.name=p.description.name;channels_[i]->sync((t.submixId?juce::String("    "):t.kind==model::TrackKind::submix?juce::String("[G] "):juce::String{})+juce::String::fromUTF8(t.name.c_str()),source,t.mixer,automationInfo,effects,expanded);channels_[i]->recording(commands_.midiRecordingStatus(),t.kind==model::TrackKind::midi,commands_.audioRecordingStatus());channels_[i]->proxy(t.kind==model::TrackKind::clusterHost);}
    master_->sync("MASTER",hostLabel_,{snapshot.master.volume,snapshot.master.pan,false,false},commands_.channelAutomation(0).info,commands_.channelEffects(0).items,expanded);
    displayedRevision_=snapshot.revision;
    if(selected_)selectChannel(*selected_);resized();liveGeneration_=~std::uint64_t{};updateLive();repaint();
}
void MixerView::timerCallback(){if(displayedRevision_!=commands_.snapshot().revision)refresh();if(isShowing()){updateLive();const auto scroll=viewport_.getViewPositionX();if(scroll!=lastScroll_){lastScroll_=scroll;if(onScrollChanged)onScrollChanged(scroll);}}}
void MixerView::setUiLayout(std::optional<model::MixerLayout> value,int width,int scroll)
{
    const bool changed=uiLayout_!=value || channelWidth_!=width;uiLayout_=value;channelWidth_=width;width_.setValue(width,juce::dontSendNotification);if(changed)refresh();viewport_.setViewPosition(scroll,0);lastScroll_=viewport_.getViewPositionX();
}
void MixerView::updateLive()
{
    const auto first=commands_.mixerChannels();if(!first.result.ok())return; // Remote meters/expiry also change while the device callback is idle.
    std::vector<engine::MixerChannelState> states=first.items;auto next=first.nextOffset;while(next){auto page=commands_.mixerChannels(*next,128,first.revision,first.runtimeGeneration);if(!page.result.ok())return;states.insert(states.end(),page.items.begin(),page.items.end());next=page.nextOffset;}
    liveGeneration_=first.runtimeGeneration;const auto playing=commands_.engineTelemetry().playing;
    for(const auto& state:states){if(!state.id)master_->live(state,playing);else for(auto& strip:channels_)if(strip->id==state.id){strip->live(state,playing);break;}}
}
void MixerView::resized()
{
    auto r=getLocalBounds();host_.setBounds(r.removeFromTop(26).reduced(2,0));auto header=r.removeFromTop(26);layout_.setBounds(header.removeFromRight(160).reduced(1));width_.setBounds(header.removeFromRight(std::min(140,header.getWidth())).reduced(1));const int width=layout().expanded?channelWidth_:std::max(112,channelWidth_-24);
    master_->setBounds(r.removeFromRight(std::min(width,r.getWidth())));r.removeFromRight(5);viewport_.setBounds(r);content_.setSize(std::max(r.getWidth(),static_cast<int>(channels_.size())*width),std::max(1,r.getHeight()-16));for(std::size_t i=0;i<channels_.size();++i)channels_[i]->setBounds(static_cast<int>(i)*width,0,width,content_.getHeight());
}
void MixerView::paint(juce::Graphics& g){g.fillAll(theme::background);g.setColour(theme::muted);g.setFont(juce::FontOptions(11));g.drawText("MIXER | Post-Fader | Peak / RMS 100 ms | dBFS",8,26,std::max(1,getWidth()-310),26,juce::Justification::centredLeft);}
bool MixerView::runHostSelectionSmokeTest()
{
    const auto before=commands_.clusterProject();const auto revision=commands_.snapshot().revision;
    auto previous=onChooseHost;int choices{};onChooseHost=[&]{++choices;};
    setHostLabel("Lokal: QA");host_.onClick();onChooseHost=std::move(previous);
    return choices==1 && commands_.clusterProject()==before && commands_.snapshot().revision==revision && host_.getButtonText().contains("Lokal: QA");
}
bool MixerView::runClusterHostSmokeTest(model::ObjectId id)
{
    refresh();for(auto& c:channels_)if(c->id==id)
    {
        if(c->solo.isEnabled() || !c->volume.isVisible())return false;
        c->volume.setValue(.5,juce::sendNotificationSync);c->editEffects();
        if(commands_.clusterMasterTrack(id)->mixer.volume!=.5)return false;
        if(!commands_.execute(control::SetTrackMixerParameter{id,model::MixerParameter::volume,.375}).ok())return false;
        timerCallback();return c->volume.getValue()==.375;
    }
    return false;
}
bool MixerView::runMuteHotfixSmokeTest()
{
    const auto check=[](bool ok,const char* reason){if(!ok)std::cerr<<"Mute GUI: "<<reason<<'\n';return ok;};
    const auto host=commands_.execute(control::AddTrack{model::TrackKind::clusterHost,"Mute QA host"});
    const auto child=commands_.execute(control::AddTrack{model::TrackKind::midi,"Mute QA external"});
    if(!host.ok() || !child.ok() || !commands_.execute(control::ConfigureClusterTrack{child.id,{},host.id}).ok())return false;
    if(!commands_.execute(control::MixerTransaction{{control::SetClusterPlayback{host.id,{model::ClusterPlaybackMode::live,{}}}}}).ok())return false;
    refresh();ChannelStrip* strip=nullptr;for(auto& c:channels_)if(c->id==child.id)strip=c.get();if(!strip)return false;
    auto& audio=commands_.clusterAudioEngine();if(!audio.prepare(48000))return false;
    std::array<float,256> left{},right{};
    const auto settle=[&]{if(!audio.waitForGraph(commands_.snapshot().revision))return false;audio.render(left.data(),right.data(),256);refresh();updateLive();return true;};
    for(int repeat=0;repeat<3;++repeat)for(const bool muteValue:{true,false,true,false})
    {
        if(!settle() || !check(strip->mute.isEnabled(),"Manual M is enabled without an active Read curve"))return false;
        strip->mute.setToggleState(muteValue,juce::dontSendNotification);strip->mute.onClick();
        if(!settle() || !check(strip->mute.getToggleState()==muteValue,"External routing never overwrites repeated M clicks"))return false;
        if(!check(commands_.clusterProject()->tracks.back().mixer.mute==muteValue,"Click changes the user model"))return false;
    }
    if(!send(control::MixerTransaction{{control::SetAutomationMode{child.id,model::AutomationMode::read},control::AddAutomationPoint{child.id,model::AutomationTarget::mute,0,1}}}).ok() || !settle())return false;
    if(!check(strip->mute.getToggleState() && !strip->mute.isEnabled() && strip->mute.getTooltip().contains("Read"),"Read visibly owns M and explains how to edit manually"))return false;
    const auto revision=commands_.snapshot().revision;updateLive();
    if(!check(commands_.snapshot().revision==revision,"Remote/effective GUI refresh has no command echo"))return false;
    if(!send(control::MixerTransaction{{control::SetAutomationMode{child.id,model::AutomationMode::off}}}).ok() || !settle())return false;
    if(!check(strip->mute.isEnabled() && !strip->mute.getToggleState(),"Off restores unmuted base despite stored Read curve"))return false;
    if(!send(control::MixerTransaction{{control::SetAutomationMode{child.id,model::AutomationMode::read},control::SetAutomationLane{child.id,model::AutomationTarget::mute,false,true}}}).ok() || !settle())return false;
    return check(strip->mute.isEnabled() && !strip->mute.getToggleState(),"Disabling Read curve restores editable base mute");
}
bool MixerView::runInteractionSmokeTest(model::ObjectId id)
{
    ChannelStrip* strip=nullptr;
    for(auto& channel:channels_) if(channel->id==id) strip=channel.get();
    if(!strip) return false;
    const auto revision=commands_.snapshot().revision;
    strip->volume.onDragStart(); strip->volume.setValue(0.6,juce::sendNotificationSync); strip->volume.setValue(0.5,juce::sendNotificationSync);
    if(commands_.snapshot().revision!=revision) return false;
    strip->volume.onDragEnd();
    if(commands_.snapshot().revision!=revision+1) return false;
    strip->pan.setValue(-0.25,juce::sendNotificationSync);
    strip->mute.setToggleState(true,juce::dontSendNotification); strip->mute.onClick();
    strip->solo.setToggleState(true,juce::dontSendNotification); strip->solo.onClick();
    master_->volume.setValue(1.25,juce::sendNotificationSync); master_->pan.setValue(0.4,juce::sendNotificationSync);
    for(const auto& track:commands_.tracks().items)
        if(track.id==id) return track.mixer.volume==0.5 && track.mixer.pan==-0.25 && track.mixer.mute && track.mixer.solo
            && std::abs(commands_.snapshot().master.volume-1.25)<1.0e-9 && std::abs(commands_.snapshot().master.pan-0.4)<1.0e-9;
    return false;
}
bool MixerView::runAutomationSmokeTest(engine::AudioEngine& audio,model::ObjectId id)
{
    auto check=[](bool ok,const char* text){if(!ok)std::cerr<<"Mixer UI: "<<text<<'\n';return ok;};
    ChannelStrip* strip=nullptr;for(auto& c:channels_)if(c->id==id)strip=c.get();if(!strip)return false;
    control::MixerTransaction setup;
    for(const auto target:{model::AutomationTarget::volume,model::AutomationTarget::pan,model::AutomationTarget::mute})for(const auto& point:commands_.automationPoints(id,target).items)setup.edits.push_back(control::DeleteAutomationPoint{id,target,point.id});
    setup.edits.push_back(control::SetAutomationMode{id,model::AutomationMode::read});
    setup.edits.push_back(control::AddAutomationPoint{id,model::AutomationTarget::volume,0,.25});setup.edits.push_back(control::AddAutomationPoint{id,model::AutomationTarget::volume,960,1});
    setup.edits.push_back(control::AddAutomationPoint{id,model::AutomationTarget::pan,0,-1});setup.edits.push_back(control::AddAutomationPoint{id,model::AutomationTarget::pan,960,1});
    setup.edits.push_back(control::AddAutomationPoint{id,model::AutomationTarget::mute,450,1});setup.edits.push_back(control::AddAutomationPoint{id,model::AutomationTarget::mute,600,0});
    setup.edits.push_back(control::AddAutomationPoint{0,model::AutomationTarget::volume,0,.8});setup.edits.push_back(control::AddAutomationPoint{0,model::AutomationTarget::volume,960,2});
    if(!send(setup).ok() || !audio.waitForGraph(commands_.snapshot().revision))return false;
    send(control::Seek{0});send(control::Play{});std::array<float,4096> l{},r{};const auto revision=commands_.snapshot().revision;bool seenMute=false,seenMove=false;
    for(int n=0;n<16;++n)
    {
        audio.render(l.data(),r.data(),2048);updateLive();const auto state=commands_.mixerChannels();if(!check(state.result.ok(),"Meter snapshot"))return false;
        for(const auto& channel:state.items)
        {
            auto* c=channel.id==id?strip:channel.id==0?master_.get():nullptr;if(!c)continue;
            if(!check(std::abs(c->volume.getValue()-channel.volume)<.0002 && std::abs(c->pan.getValue()-channel.pan)<.0011 && c->mute.getToggleState()==channel.mute,"Actual volume, pan and mute follow published values"))return false;
            if(channel.id==id){seenMute|=channel.mute;seenMove|=channel.volume>.7;}
        }
    }
    if(!check(seenMove && seenMute && commands_.snapshot().revision==revision,"Automatic fader movement creates no song edits"))return false;
    if(channels_.size()>10){viewport_.setViewPosition(600,0);if(!check(viewport_.getViewPositionX()>0 && master_->getRight()==getWidth(),"Horizontal scroll retains fixed master"))return false;viewport_.setViewPosition(0,0);}
    if(!send(control::MixerTransaction{{control::SetAutomationMode{id,model::AutomationMode::write}}}).ok() || !audio.waitForGraph(commands_.snapshot().revision))return false;
    audio.render(l.data(),r.data(),1);updateLive();const auto before=commands_.snapshot().revision;const auto points=commands_.automationPoints(id,model::AutomationTarget::volume).items;
    strip->volume.onDragStart();strip->volume.setValue(.65,juce::sendNotificationSync);audio.render(l.data(),r.data(),960);commands_.pollAutomationWrites();strip->volume.setValue(.85,juce::sendNotificationSync);audio.render(l.data(),r.data(),960);commands_.pollAutomationWrites();
    if(!check(commands_.snapshot().revision==before,"Write preview is transient"))return false;strip->volume.onDragEnd();audio.render(l.data(),r.data(),1);
    if(!check(commands_.pollAutomationWrites() && commands_.snapshot().revision==before+1,"Completed write gesture is one Undo edit"))return false;
    refresh();if(!send(control::Undo{}).ok() || !check(commands_.automationPoints(id,model::AutomationTarget::volume).items==points,"Undo restores preceding curve"))return false;
    return true;
}

}
