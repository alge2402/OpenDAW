#include <opendaw/ui/Localization.h>
#include <opendaw/ui/PatternWorkspace.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/model/MidiPitch.h>
#include <algorithm>
namespace opendaw::ui
{
using namespace model;using namespace control;
namespace
{
template<class T,class F> std::vector<T> collect(F&& query)
{std::vector<T> result;for(std::size_t at=0;;){auto page=query(at);if(!page.result.ok())break;result.insert(result.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;at=*page.nextOffset;}return result;}
void number(l10n::Slider& s,double low,double high,double value){s.setSliderStyle(l10n::Slider::IncDecButtons);s.setTextBoxStyle(l10n::Slider::TextBoxLeft,false,48,22);s.setRange(low,high,1);s.setValue(value,juce::dontSendNotification);}
}
PatternWorkspace::PatternWorkspace(CommandService& api):commands_(api)
{
    for(auto* c:std::initializer_list<juce::Component*>{&patternBox_,&groupBox_,&trackBox_,&resolution_,&bars_,&patternName_,&groupName_,&soundName_,&length_,&page_,&velocity_,&pitch_,&channel_,&newPattern_,&copyPattern_,&renamePattern_,&deletePattern_,&place_,&applyLength_,&applyVelocity_,&piano_,&addLane_,&removeLane_,&drum_,&instrument_,&newGroup_,&renameGroup_,&deleteGroup_,&editSound_,&deleteSound_,&overviewButton_})addAndMakeVisible(c);
    page_.setRange(1,1,1);number(velocity_,1,127,100);number(pitch_,0,127,60);number(channel_,1,16,1);
    page_.setTextValueSuffix(" Seite");page_.setTooltip("16 Steps pro Seite");velocity_.setTextValueSuffix(" Vel");pitch_.setTextValueSuffix(" Note");pitch_.setTextBoxStyle(l10n::Slider::TextBoxLeft,false,68,22);channel_.setTextValueSuffix(" Ch");
    length_.setInputRestrictions(10,"0123456789");length_.setText("3840");length_.setTooltip(juce::String::fromUTF8("Pattern-Länge in Ticks (960 PPQ). Verkürzung schneidet keine Noten/Ereignisse ab."));
    for(const auto& v:std::initializer_list<std::pair<const char*,int>>{{"1/4",960},{"1/8",480},{"1/16",240},{"1/32",120}})resolution_.addItem(v.first,v.second);
    resolution_.setSelectedId(240,juce::dontSendNotification);resolution_.setTooltip(juce::String::fromUTF8("Step-Auflösung. Vorhandene Noten bleiben an ihren exakten Ticks."));
    for(int n:{1,2,4,8,16,32,64})bars_.addItem(juce::String(n)+" Takte",n);bars_.setTextWhenNothingSelected("Takte...");
    bars_.onChange=[this]{if(!syncing_ && bars_.getSelectedId())length_.setText(juce::String(static_cast<juce::int64>(bars_.getSelectedId()*ticksPerBar(commands_.musicalMeter(static_cast<Tick>(commands_.engineTelemetry().positionTicks))))));};
    patternBox_.onChange=[this]{if(syncing_)return;const auto index=patternBox_.getSelectedId()-1;if(index>=0 && index<static_cast<int>(patterns_.size())){patternId_=patterns_[index].id;selectedStep_=-1;page_.setValue(1,juce::dontSendNotification);refresh();}};
    groupBox_.onChange=[this]{if(syncing_)return;const auto i=groupBox_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(groups_.size())){groupId_=groups_[i].id;patternId_=selectedTrack_=0;refresh();}};
    page_.onValueChange=[this]{selectedStep_=-1;repaint();};
    newPattern_.onClick=[this]{auto r=edit(CreatePattern{patternName_.isEmpty()?"Pattern":patternName_.getText().toStdString(),std::max<Tick>(1,length_.getText().getLargeIntValue()),groupsMode_?groupId_:0});if(r.ok()){patternId_=r.id;refresh();}};
    copyPattern_.onClick=[this]{auto r=edit(CopyPattern{patternId_,patternName_.getText().isEmpty()?"Pattern Kopie":patternName_.getText().toStdString()+" Kopie"});if(r.ok()){patternId_=r.id;refresh();}};
    renamePattern_.onClick=[this]{edit(RenamePattern{patternId_,patternName_.getText().toStdString()});};
    deletePattern_.onClick=[this]{edit(DeletePattern{patternId_});};
    applyLength_.onClick=[this]{edit(ConfigurePattern{patternId_,length_.getText().getLargeIntValue(),resolution_.getSelectedId()});};
    resolution_.onChange=[this]{if(!syncing_){if(const auto* p=selectedPattern())edit(ConfigurePattern{patternId_,p->lengthTicks,resolution_.getSelectedId()});}};
    place_.onClick=[this]{const auto* p=selectedPattern();if(!p || rows_.empty())return;const auto pos=fromTicks(static_cast<Tick>(commands_.engineTelemetry().positionTicks),commands_.snapshot().project.timeSignature);edit(PlacePattern{patternId_,selectedTrack_?selectedTrack_:rows_[0].track.id,pos,p->lengthTicks});};
    drum_.onClick=[this]{createSound(true);};instrument_.onClick=[this]{createSound(false);};
    addLane_.onClick=[this]
    {
        const auto i=trackBox_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(tracks_.size()))return;const auto t=tracks_[i];
        const auto routeGroup=selectedPattern()?selectedPattern()->groupId:(groupsMode_?groupId_:0);const auto sounds=routeGroup?commands_.soundSlots(routeGroup,0,16).items:std::vector<SoundSlot>{};PatternTransaction tx;if(routeGroup && std::none_of(sounds.begin(),sounds.end(),[&](const auto& s){return s.trackId==t.id;}))tx.edits.push_back(AddSoundSlot{routeGroup,t.id,t.name,static_cast<int>(pitch_.getValue()),static_cast<int>(channel_.getValue())});
        if(patternId_)tx.edits.push_back(AddPatternLane{patternId_,t.id});if(!tx.edits.empty()){send(tx);selectedTrack_=t.id;refresh();}
    };
    removeLane_.onClick=[this]{edit(RemovePatternLane{patternId_,selectedTrack_});};
    piano_.onClick=[this]{openSelected();};
    applyVelocity_.onClick=[this]{if(selectedStep_<0)return;for(std::size_t i=0;i<rows_.size();++i)if(rows_[i].track.id==selectedTrack_)applyStep(static_cast<int>(i),selectedStep_%16,true,static_cast<int>(velocity_.getValue()));};
    newGroup_.onClick=[this]{auto r=edit(CreateGroup{groupName_.getText().isEmpty()?"Group":groupName_.getText().toStdString()});if(r.ok()){groupId_=r.id;patternId_=selectedTrack_=0;refresh();}};
    renameGroup_.onClick=[this]{edit(RenameGroup{groupId_,groupName_.getText().toStdString()});};deleteGroup_.onClick=[this]{edit(DeleteGroup{groupId_});};
    editSound_.onClick=[this]{for(const auto& s:slots_)if(s.trackId==selectedTrack_){const auto key=s.id;edit(EditSoundSlot{groupId_,key,soundName_.getText().toStdString(),static_cast<int>(pitch_.getValue()),static_cast<int>(channel_.getValue())});break;}};
    deleteSound_.onClick=[this]{for(const auto& s:slots_)if(s.trackId==selectedTrack_){const auto key=s.id;edit(DeleteSoundSlot{groupId_,key});break;}};
    overviewButton_.onClick=[this]{overview_=!overview_;overviewButton_.setButtonText(overview_?"Pattern-Editor":juce::String::fromUTF8("Group-Übersicht"));repaint();};
    velocity_.setTooltip(juce::String::fromUTF8("Velocity des ausgewählten Steps; mit Step-Velocity anwenden oder rechts am Step ziehen."));pitch_.setTooltip(juce::String::fromUTF8("MIDI-Pitch für neue Steps / Sound-Slot"));channel_.setTooltip("MIDI-Kanal 1..16");
    auto soundChange=[this]{if(!syncing_ && !groupsMode_ && patternId_ && selectedTrack_)edit(SetPatternLaneSound{patternId_,selectedTrack_,static_cast<int>(pitch_.getValue()),static_cast<int>(channel_.getValue())});};
    pitch_.onValueChange=soundChange;channel_.onValueChange=soundChange;
    refresh();
}
const PatternSummary* PatternWorkspace::selectedPattern() const{for(const auto& p:patterns_)if(p.id==patternId_)return &p;return nullptr;}
Result PatternWorkspace::send(const Command& c){const auto r=onCommand?onCommand(c):commands_.execute(c);refresh();return r;}
Result PatternWorkspace::edit(PatternEdit e){return send(PatternTransaction{{std::move(e)}});}
void PatternWorkspace::createSound(bool drum)
{
    const auto name=soundName_.getText().isEmpty()?(drum?"Drum":"Instrument"):soundName_.getText().toStdString();const auto value=drum?36:static_cast<int>(pitch_.getValue());
    const auto routeGroup=selectedPattern()?selectedPattern()->groupId:(groupsMode_?groupId_:0);auto r=edit(CreatePatternSound{patternId_,routeGroup,name,value,drum?10:static_cast<int>(channel_.getValue())});if(r.ok()){selectedTrack_=r.id;pitch_.setValue(value,juce::dontSendNotification);channel_.setValue(drum?10:1,juce::dontSendNotification);refresh();}
}
void PatternWorkspace::setGroupsMode(bool mode){dragVelocity_=false;if(groupsMode_==mode)return;groupsMode_=mode;rowScroll_=0;patternId_=0;selectedStep_=-1;refresh();resized();}
void PatternWorkspace::refresh()
{
    const auto state=commands_.snapshot();syncing_=true;if(revision_!=state.revision)dragVelocity_=false;revision_=state.revision;
    groups_=collect<GroupSummary>([&](auto at){return commands_.groups(at,128,revision_);});
    if(std::none_of(groups_.begin(),groups_.end(),[&](const auto& g){return g.id==groupId_;}))groupId_=groups_.empty()?0:groups_[0].id;
    groupBox_.clear(juce::dontSendNotification);for(std::size_t i=0;i<groups_.size();++i){groupBox_.addItem(juce::String::fromUTF8(groups_[i].name.c_str()),static_cast<int>(i+1));if(groups_[i].id==groupId_){groupBox_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);groupName_.setText(juce::String::fromUTF8(groups_[i].name.c_str()),false);}}
    slots_=groupId_?commands_.soundSlots(groupId_,0,16,revision_).items:std::vector<SoundSlot>{};
    patterns_=collect<PatternSummary>([&](auto at){return commands_.patterns(at,128,revision_);});if(groupsMode_)std::erase_if(patterns_,[&](const auto& p){return p.groupId!=groupId_;});
    if(!selectedPattern())patternId_=patterns_.empty()?0:patterns_[0].id;
    patternBox_.clear(juce::dontSendNotification);for(std::size_t i=0;i<patterns_.size();++i){patternBox_.addItem(juce::String::fromUTF8(patterns_[i].name.c_str()),static_cast<int>(i+1));if(patterns_[i].id==patternId_)patternBox_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);}
    tracks_=collect<TrackSummary>([&](auto at){return commands_.tracks(at,128,revision_);});std::erase_if(tracks_,[](const auto& t){return t.kind!=TrackKind::midi;});trackBox_.clear(juce::dontSendNotification);for(std::size_t i=0;i<tracks_.size();++i)trackBox_.addItem(juce::String::fromUTF8(tracks_[i].name.c_str()),static_cast<int>(i+1));if(!tracks_.empty())trackBox_.setSelectedId(1,juce::dontSendNotification);
    rows_.clear();if(!selectedPattern())page_.setRange(1,1,1);
    if(const auto* p=selectedPattern())
    {
        patternName_.setText(juce::String::fromUTF8(p->name.c_str()),false);length_.setText(juce::String(static_cast<juce::int64>(p->lengthTicks)),false);resolution_.setSelectedId(static_cast<int>(p->stepTicks),juce::dontSendNotification);
        const auto pages=static_cast<int>((p->lengthTicks+p->stepTicks*16-1)/(p->stepTicks*16));const auto old=page_.getValue();
        page_.setRange(1,pages,1);page_.setValue(std::clamp(old,1.0,double(pages)),juce::dontSendNotification);
        const auto lanes=commands_.patternLanes(p->id,0,16,revision_);for(const auto& l:lanes.items)
        {
            auto t=std::find_if(tracks_.begin(),tracks_.end(),[&](const auto& v){return v.id==l.trackId;});if(t==tracks_.end())continue;
            Row row{*t,l.sequenceId,collect<MidiNote>([&](auto at){return commands_.notes(l.sequenceId,at,128,revision_);})};row.pitch=l.stepPitch;row.channel=l.stepChannel;
            for(const auto& slot:slots_)if(slot.trackId==l.trackId){row.pitch=slot.pitch;row.channel=slot.channel;row.track.name=slot.name;}
rows_.push_back(std::move(row));
        }
    }
    if(std::none_of(rows_.begin(),rows_.end(),[&](const auto& r){return r.track.id==selectedTrack_;}) && !rows_.empty())selectedTrack_=rows_[0].track.id;
    const bool pattern=selectedPattern()!=nullptr;for(auto* b:{&copyPattern_,&renamePattern_,&deletePattern_,&applyLength_,&place_})b->setEnabled(pattern);
    newPattern_.setEnabled(!groupsMode_ || groupId_!=0);addLane_.setEnabled(!tracks_.empty() && (pattern || (groupsMode_ && groupId_)));piano_.setEnabled(pattern && !rows_.empty());removeLane_.setEnabled(pattern && !rows_.empty());applyVelocity_.setEnabled(pattern && selectedStep_>=0);
    for(auto* c:std::initializer_list<juce::Component*>{&groupBox_,&groupName_,&newGroup_,&renameGroup_,&deleteGroup_,&editSound_,&deleteSound_,&overviewButton_})c->setVisible(groupsMode_);
    renameGroup_.setEnabled(groupId_!=0);deleteGroup_.setEnabled(groupId_!=0);editSound_.setEnabled(groupId_!=0 && selectedTrack_!=0);deleteSound_.setEnabled(groupId_!=0 && selectedTrack_!=0);
    syncing_=false;repaint();
}
void PatternWorkspace::openSelected(){for(const auto& r:rows_)if(r.track.id==selectedTrack_){if(onOpenSequence)onOpenSequence(r.sequence);return;}}
juce::Rectangle<int> PatternWorkspace::grid() const{return {280,groupsMode_?188:152,std::max(0,getWidth()-296),std::max(0,getHeight()-(groupsMode_?196:160))};}
int PatternWorkspace::rowAt(int y) const{const auto area=grid();if(y<area.getY() || y>=area.getBottom())return -1;const auto row=(y-area.getY())/52+rowScroll_;return row>=0 && row<static_cast<int>(rows_.size())?row:-1;}
void PatternWorkspace::resized()
{
    auto a=getLocalBounds().reduced(6);auto top=a.removeFromTop(32);for(auto* c:std::initializer_list<juce::Component*>{&patternBox_,&patternName_,&newPattern_,&copyPattern_,&renamePattern_,&deletePattern_,&place_}){const auto w=c==&patternBox_?180:c==&patternName_?130:c==&place_?144:84;c->setBounds(top.removeFromLeft(w).reduced(2));}
    top=a.removeFromTop(32);for(auto* c:std::initializer_list<juce::Component*>{&length_,&bars_,&resolution_,&applyLength_,&page_,&velocity_,&applyVelocity_,&piano_})c->setBounds(top.removeFromLeft(c==&applyVelocity_?118:102).reduced(2));
    top=a.removeFromTop(32);for(auto* c:std::initializer_list<juce::Component*>{&trackBox_,&addLane_,&removeLane_,&soundName_,&pitch_,&channel_,&drum_,&instrument_})c->setBounds(top.removeFromLeft(c==&trackBox_?160:c==&pitch_?102:c==&channel_?78:112).reduced(2));
    if(groupsMode_){top=a.removeFromTop(32);for(auto* c:std::initializer_list<juce::Component*>{&groupBox_,&groupName_,&newGroup_,&renameGroup_,&deleteGroup_,&editSound_,&deleteSound_,&overviewButton_})c->setBounds(top.removeFromLeft(c==&groupBox_?130:110).reduced(2));}
}
void PatternWorkspace::paint(juce::Graphics& g)
{
    g.fillAll(theme::panel);g.setColour(theme::text);g.setFont(juce::FontOptions(12.0f));
    g.drawText(groupsMode_?"GROUPS | Sounds sind normale MIDI-Spuren":"CHANNEL RACK | Drums / Instrumente",8,groupsMode_?138:106,360,20,juce::Justification::centredLeft);
    const auto* p=selectedPattern();g.setColour(theme::muted);g.drawText("Nur platzierte Instanzen spielen. Kein Live-Launch. Doppelklick auf Kanal: Piano Roll mit Controller-Lanes.",8,groupsMode_?158:126,getWidth()-16,20,juce::Justification::centredLeft);
    const auto area=grid();
    if(groupsMode_ && overview_)
    {
        const auto side=std::min(110,std::max(32,area.getHeight()/4));for(int i=0;i<16;++i){auto box=juce::Rectangle<int>(20+(i%4)*180,area.getY()+(i/4)*side,172,side-6);const bool filled=i<static_cast<int>(slots_.size());g.setColour(filled && slots_[i].trackId==selectedTrack_?theme::accent:theme::header);g.fillRoundedRectangle(box.toFloat(),5);g.setColour(theme::text);g.drawFittedText(juce::String(i+1)+(filled?"  "+juce::String::fromUTF8(slots_[i].name.c_str()):"  leer"),box.reduced(8),juce::Justification::centred,2);}return;
    }
    if(!p || rows_.empty()){g.setColour(theme::muted);g.drawFittedText(juce::String::fromUTF8("Pattern erstellen, dann + Drum / + Instrument oder eine vorhandene MIDI-Spur zuordnen.\nPattern anschließend im Song platzieren."),getLocalBounds().withTrimmedTop(area.getY()).reduced(24),juce::Justification::centred,3);return;}
    juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(0,area.getY(),getWidth(),area.getHeight());const auto cell=area.getWidth()/16.0;
    for(int row=rowScroll_;row<static_cast<int>(rows_.size());++row)
    {
        const auto y=area.getY()+(row-rowScroll_)*52;if(y>=area.getBottom())break;const auto& r=rows_[row];g.setColour(r.track.id==selectedTrack_?theme::header.brighter(0.12f):theme::header);g.fillRect(0,y,274,48);
        g.setColour(r.track.mixer.mute?juce::Colours::orange:theme::muted);g.drawText("M",8,y,28,48,juce::Justification::centred);g.setColour(r.track.mixer.solo?juce::Colours::yellow:theme::muted);g.drawText("S",40,y,28,48,juce::Justification::centred);
        g.setColour(theme::text);g.drawFittedText(juce::String::fromUTF8(r.track.name.c_str()),78,y+2,190,23,juce::Justification::centredLeft,1);g.setColour(theme::muted);g.drawText(juce::String(model::midiNoteName(r.pitch,commands_.middleCOctave()))+" ("+juce::String(r.pitch)+") / Ch "+juce::String(r.channel),78,y+25,190,20,juce::Justification::centredLeft);
        for(int step=0;step<16;++step)
        {
            const auto index=(static_cast<Tick>(page_.getValue())-1)*16+step;const auto tick=index*p->stepTicks;const auto note=std::find_if(r.notes.begin(),r.notes.end(),[&](const auto& n){return n.startTick==tick && n.pitch==r.pitch && n.channel==r.channel;});const auto active=note!=r.notes.end();auto box=juce::Rectangle<float>(float(area.getX()+step*cell+2),float(y+5),float(cell-4),38);
            g.setColour(tick>=p->lengthTicks?theme::background:active?theme::accent.withAlpha(0.35f+0.65f*note->velocity/127.0f):(step%4==0?theme::line.brighter(0.2f):theme::line));g.fillRoundedRectangle(box,3);
            if(active){g.setColour(theme::background);g.drawText(juce::String(note->velocity),box.toNearestInt(),juce::Justification::centred);}
            if(r.track.id==selectedTrack_ && selectedStep_==index){g.setColour(theme::text);g.drawRoundedRectangle(box,3,1.5f);}
        }
    }
}
void PatternWorkspace::applyStep(int row,int cell,bool enabled,int value)
{
    if(row<0 || row>=static_cast<int>(rows_.size()) || cell<0 || cell>=16)return;const auto* p=selectedPattern();if(!p)return;const auto r=rows_[row];const auto index=(static_cast<std::uint32_t>(page_.getValue())-1)*16+static_cast<std::uint32_t>(cell);selectedTrack_=r.track.id;selectedStep_=static_cast<int>(index);edit(SetPatternSteps{p->id,r.track.id,{{index,enabled,value,r.pitch,r.channel}}});
}
void PatternWorkspace::mouseDown(const juce::MouseEvent& e)
{
    const auto area=grid();if(groupsMode_ && overview_){const auto side=std::min(110,std::max(32,area.getHeight()/4));const auto x=(e.x-20)/180,y=(e.y-area.getY())/side;if(e.x>=20 && e.y>=area.getY() && x<4 && y>=0 && y<4){const auto i=y*4+x;if(i<static_cast<int>(slots_.size())){const auto s=slots_[i];selectedTrack_=s.trackId;soundName_.setText(juce::String::fromUTF8(s.name.c_str()),false);pitch_.setValue(s.pitch,juce::dontSendNotification);channel_.setValue(s.channel,juce::dontSendNotification);repaint();}}return;}
    const auto row=rowAt(e.y);if(row<0)return;selectedTrack_=rows_[row].track.id;
    if(e.x<72){const auto parameter=e.x<36?MixerParameter::mute:MixerParameter::solo;const auto value=parameter==MixerParameter::mute?rows_[row].track.mixer.mute:rows_[row].track.mixer.solo;send(SetTrackMixerParameter{selectedTrack_,parameter,value?0.0:1.0});return;}
    pitch_.setValue(rows_[row].pitch,juce::dontSendNotification);channel_.setValue(rows_[row].channel,juce::dontSendNotification);
    if(!area.contains(e.getPosition())){repaint();return;}const auto step=std::clamp((e.x-area.getX())*16/std::max(1,area.getWidth()),0,15);const auto* p=selectedPattern();if(!p)return;
    const auto index=(static_cast<int>(page_.getValue())-1)*16+step;const auto tick=static_cast<Tick>(index)*p->stepTicks;if(tick>=p->lengthTicks)return;
    const auto& r=rows_[row];const auto n=std::find_if(r.notes.begin(),r.notes.end(),[&](const auto& v){return v.startTick==tick && v.pitch==r.pitch && v.channel==r.channel;});selectedStep_=index;
    if(e.mods.isRightButtonDown()){dragVelocity_=true;dragRow_=row;dragStep_=step;dragStartY_=e.y;dragValue_=n==r.notes.end()?static_cast<int>(velocity_.getValue()):n->velocity;dragRevision_=revision_;velocity_.setValue(dragValue_,juce::dontSendNotification);}
    else applyStep(row,step,n==r.notes.end(),static_cast<int>(velocity_.getValue()));repaint();
}
void PatternWorkspace::mouseDoubleClick(const juce::MouseEvent& e){if(e.x<grid().getX() && rowAt(e.y)>=0){selectedTrack_=rows_[rowAt(e.y)].track.id;openSelected();}}
void PatternWorkspace::mouseDrag(const juce::MouseEvent& e){if(dragVelocity_ && dragRevision_==commands_.snapshot().revision)velocity_.setValue(juce::jlimit(1,127,dragValue_+dragStartY_-e.y),juce::dontSendNotification);}
void PatternWorkspace::mouseUp(const juce::MouseEvent&){if(!dragVelocity_)return;dragVelocity_=false;if(dragRevision_==commands_.snapshot().revision)applyStep(dragRow_,dragStep_,true,static_cast<int>(velocity_.getValue()));}
void PatternWorkspace::mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails& d){rowScroll_=juce::jlimit(0,std::max(0,static_cast<int>(rows_.size())-1),rowScroll_-juce::roundToInt(d.deltaY*5));repaint();}
}
