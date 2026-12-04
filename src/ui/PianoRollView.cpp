#include <opendaw/ui/Localization.h>
#include <opendaw/ui/PianoRollView.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/model/MidiPitch.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <opendaw/ui/TimelineGrid.h>

namespace opendaw::ui
{
namespace
{
bool blackKey(int pitch){const auto p=pitch%12;return p==1 || p==3 || p==6 || p==8 || p==10;}
}
juce::String PianoRollView::displayedNote(int pitch) const {return juce::String(model::midiNoteName(pitch,commands_.middleCOctave()));}
PianoRollView::PianoRollView(control::CommandService& commands):commands_(commands),controllers_(commands)
{
    timeline_.onChange=[this]{timelineChanged();};timeline_.onManual=[this]{if(follow)follow->manual(transportPlaying_);};
    controllers_.bindTimeline(&timeline_,0);
    controllers_.onCommand=[this](const control::Command& command){return send(command);};
    addAndMakeVisible(showControllers_);addChildComponent(controllers_);showControllers_.onClick=[this]{controllers_.setVisible(showControllers_.getToggleState());if(onLayoutRequirementsChanged)onLayoutRequirementsChanged();resized();repaint();};
    setWantsKeyboardFocus(true);setTitle(l10n::tr("piano.title"));
    for(auto* c:std::initializer_list<juce::Component*>{&back_,&all_,&copy_,&paste_,&remove_,&quantize_,&addBar_,&octaveDown_,&downButton_,&upButton_,&octaveUp_,&title_,&snapLabel_,&zoomLabel_,&velocityLabel_,&channelLabel_,&snap_,&channel_,&zoom_,&velocity_,&horizontal_,&vertical_})addAndMakeVisible(c);
    for(auto* label:{&title_,&snapLabel_,&zoomLabel_,&velocityLabel_,&channelLabel_}){label->setColour(l10n::Label::textColourId,theme::text);label->setFont(juce::FontOptions(12.0f));}
    snapLabel_.setText(l10n::tr("piano.snap"),juce::dontSendNotification);zoomLabel_.setText("Zoom",juce::dontSendNotification);
    velocityLabel_.setText("Velocity",juce::dontSendNotification);channelLabel_.setText(l10n::tr("piano.channel"),juce::dontSendNotification);
    int id=1;for(const auto& text:std::initializer_list<l10n::Text>{l10n::tr("common.disabled"),"1/1","1/2","1/4","1/8","1/16","1/32","1/64"})snap_.addItem(text,id++);
    snap_.setSelectedId(6,juce::dontSendNotification);snap_.setTitle("Noten-Snap und Quantisierungsraster");
    snap_.onChange=[this]{updateControls();controllers_.refresh(clipId_,viewStart_,pixelsPerTick(),snapTicks());repaint();};
    zoom_.setRange(12,192,1);zoom_.setValue(64,juce::dontSendNotification);zoom_.setSliderStyle(l10n::Slider::LinearHorizontal);
    zoom_.setTextBoxStyle(l10n::Slider::NoTextBox,false,0,0);zoom_.setTitle("Piano-Roll-Zoom");zoom_.onValueChange=[this]{if(follow)follow->manual(transportPlaying_);timeline_.zoom(zoom_.getValue(),timeline_.left());};
    velocity_.setRange(1,127,1);velocity_.setValue(100,juce::dontSendNotification);velocity_.setSliderStyle(l10n::Slider::IncDecButtons);
    velocity_.setTextBoxStyle(l10n::Slider::TextBoxLeft,false,64,24);velocity_.setTitle(l10n::tr("style.note_velocity"));
    velocity_.onDragStart=[this]{velocityEditing_=true;};
    velocity_.onValueChange=[this]{if(!velocityEditing_)changeVelocity(static_cast<int>(velocity_.getValue()));};
    velocity_.onDragEnd=[this]{velocityEditing_=false;changeVelocity(static_cast<int>(velocity_.getValue()));};
    for(int ch=1;ch<=16;++ch)channel_.addItem(juce::String(ch),ch);
    channel_.setSelectedId(1,juce::dontSendNotification);channel_.setTextWhenNothingSelected("Mix");channel_.setTitle("MIDI-Kanal 1 bis 16");
    channel_.onChange=[this]{changeChannel(channel_.getSelectedId());};
    back_.onClick=[this]{if(onClose)onClose();};all_.onClick=[this]{selectAll();};copy_.onClick=[this]{copySelection();};
    paste_.onClick=[this]{paste();};remove_.onClick=[this]{deleteSelection();};quantize_.onClick=[this]{quantizeSelection();};
    octaveDown_.onClick=[this]{transpose(-12);};downButton_.onClick=[this]{transpose(-1);};upButton_.onClick=[this]{transpose(1);};octaveUp_.onClick=[this]{transpose(12);};
    addBar_.onClick=[this]{if(!hasClip())return;const auto length=std::min(model::maxTimelineTicks-clip_.sourceOffsetTicks,clip_.lengthTicks+model::ticksPerBar(meter_));if(!clip_.sourceOffsetTicks && clip_.contentLengthTicks==clip_.lengthTicks)send(control::ResizeMidiClip{clipId_,length});else send(control::ClipTransaction{{{control::ClipChangeKind::resize,clipId_,0,model::toTicks(clip_.position,meter_).value_or(0),length}}});};
    all_.setTooltip(u8"Alle Noten auswählen (Ctrl+A)");copy_.setTooltip("Auswahl intern kopieren (Ctrl+C)");paste_.setTooltip(u8"Am Einfügecursor einfügen (Ctrl+V); Cursor per Klick im Zeitlineal setzen");
    quantize_.setTooltip(u8"Auswahl oder alle Noten auf das Snap-Raster quantisieren; Längen bleiben erhalten");
    horizontal_.addListener(this);vertical_.addListener(this);updateControls();
    for(auto* c:std::initializer_list<juce::Component*>{&audition_,&auditionOptions_,&auditionVelocity_,&verticalZoom_,&auditionStatus_})addAndMakeVisible(c);
    audition_.onClick=[this]{auto p=commands_.dawViewPreferences();p.audition=audition_.getToggleState();if(!p.audition)stopAudition();if(onViewPreferences)onViewPreferences(p);else commands_.setDawViewPreferences(p);};
    auditionOptions_.onClick=[this]{auditionOptions();};
    auditionVelocity_.setRange(1,127,1);auditionVelocity_.setSliderStyle(juce::Slider::IncDecButtons);auditionVelocity_.setTextBoxStyle(juce::Slider::TextBoxLeft,false,48,24);auditionVelocity_.setTooltip(l10n::tr("piano.audition_velocity"));
    auditionVelocity_.onValueChange=[this]{auto p=commands_.dawViewPreferences();p.auditionVelocity=int(auditionVelocity_.getValue());if(onViewPreferences)onViewPreferences(p);else commands_.setDawViewPreferences(p);};
    verticalZoom_.setRange(8,40,1);verticalZoom_.setSliderStyle(juce::Slider::LinearHorizontal);verticalZoom_.setTextBoxStyle(juce::Slider::TextBoxRight,false,38,24);verticalZoom_.setTooltip(l10n::tr("piano.vertical_zoom"));
    verticalZoom_.onValueChange=[this]{auto p=commands_.dawViewPreferences();p.noteRowHeight=int(verticalZoom_.getValue());if(onViewPreferences)onViewPreferences(p);else{commands_.setDawViewPreferences(p);applyViewPreferences();}};
    applyViewPreferences();
}
PianoRollView::~PianoRollView(){stopAudition();}
void PianoRollView::visibilityChanged(){if(!isShowing())stopAudition();}
void PianoRollView::focusLost(FocusChangeType){if(!hasKeyboardFocus(true))stopAudition();}
void PianoRollView::applyViewPreferences()
{
    const auto& p=commands_.dawViewPreferences();if(rowHeight!=p.noteRowHeight){const double centre=(scrollY_+grid().getHeight()/2.)/rowHeight;rowHeight=p.noteRowHeight;scrollY_=std::max(0.,centre*rowHeight-grid().getHeight()/2.);updateScrollbars();}
    audition_.setToggleState(p.audition,juce::dontSendNotification);auditionVelocity_.setValue(p.auditionVelocity,juce::dontSendNotification);verticalZoom_.setValue(p.noteRowHeight,juce::dontSendNotification);repaint();
}
void PianoRollView::auditionOptions()
{
    const auto& p=commands_.dawViewPreferences();juce::PopupMenu menu;
    menu.addItem(1,l10n::tr("piano.audition_create"),true,p.auditionCreate);menu.addItem(2,l10n::tr("piano.audition_move"),true,p.auditionMove);menu.addItem(3,l10n::tr("piano.audition_select"),true,p.auditionSelect);
    juce::Component::SafePointer<PianoRollView> safe(this);menu.showMenuAsync({},[safe](int id){if(!safe || !id)return;auto v=safe->commands_.dawViewPreferences();if(id==1)v.auditionCreate=!v.auditionCreate;if(id==2)v.auditionMove=!v.auditionMove;if(id==3)v.auditionSelect=!v.auditionSelect;if(safe->onViewPreferences)safe->onViewPreferences(v);else safe->commands_.setDawViewPreferences(v);});
}
void PianoRollView::startAudition(int pitch,int channel)
{
    if(!hasClip() || !commands_.dawViewPreferences().audition)return;if(auditionPitch_==pitch && auditionChannel_==channel)return;
    stopAudition();auditionChannel_=channel;
    if(commands_.auditionNote(commands_.sequenceTrack(clipId_),pitch,commands_.dawViewPreferences().auditionVelocity,channel)){auditionPitch_=pitch;auditionStatus_.setText(displayedNote(pitch)+" / MIDI "+juce::String(pitch),juce::dontSendNotification);}
    else auditionStatus_.setText(l10n::tr("piano.audition_unavailable"),juce::dontSendNotification);repaint();
}
void PianoRollView::stopAudition(){commands_.stopAudition();auditionPitch_=-1;keyAudition_=false;repaint();}
control::Result PianoRollView::send(const control::Command& command)
{
    if(follow)follow->manual(transportPlaying_);
    if(onActivated)onActivated();
    const auto result=onCommand ? onCommand(command) : commands_.execute(command,revision_);
    if(!onCommand)refresh();
    return result;
}
bool PianoRollView::focusAnalysisNote(model::ObjectId id,double songTick)
{
    auto found=std::find_if(notes_.begin(),notes_.end(),[&](const auto& n){return n.id==id;});if(found==notes_.end())return false;
    selection_.clear();selection_.insert(id);centrePitch_=found->pitch;timeline_.setStart(std::max(0.,songTick-480));updateScrollbars();repaint();return true;
}
bool PianoRollView::openClip(model::ObjectId id)
{
    stopAudition();
    const auto result=commands_.clip(id);if(!result.result.ok())return false;
    controllers_.refresh(0,0,pixelsPerTick(),snapTicks());
    clipId_=id;clip_=result.clip;selection_.clear();gesture_=Gesture::none;viewStart_=double(clip_.sourceOffsetTicks);cursor_=clip_.sourceOffsetTicks;centrePitch_.reset();
    refresh();centrePitch_=notes_.empty()?60:notes_.front().pitch;
    if(clip_.eventCount){showControllers_.setToggleState(true,juce::dontSendNotification);controllers_.setVisible(true);}
    if(getWidth()>0 && getHeight()>0)resized();
    if(onActivated)onActivated();return true;
}
void PianoRollView::clearClip()
{
    stopAudition();
    controllers_.refresh(0,0,pixelsPerTick(),snapTicks());
    clipId_=0;notes_.clear();selection_.clear();preview_.clear();gesture_=Gesture::none;updateControls();repaint();
}
void PianoRollView::refresh()
{
    if(!hasClip()){updateControls();return;}
    const auto state=commands_.snapshot();const auto metadata=commands_.clip(clipId_,state.revision);
    if(!metadata.result.ok())
    {
        if(metadata.result.error==control::Error::clipNotFound){clearClip();if(onClose)onClose();}
        return;
    }
    std::vector<model::MidiNote> replacement;
    for(std::size_t offset=0;;)
    {
        auto page=commands_.notes(clipId_,offset,control::CommandService::maxPageSize,state.revision);if(!page.result.ok())return;
        for(const auto& note:page.items)replacement.push_back(note);
        if(!page.nextOffset)break;offset=*page.nextOffset;
    }
    std::erase_if(replacement,[&](const auto& n){return n.startTick>=metadata.clip.sourceOffsetTicks+metadata.clip.lengthTicks || n.startTick+n.lengthTicks<=metadata.clip.sourceOffsetTicks;});
    notes_.swap(replacement);clip_=metadata.clip;cursor_=std::clamp(cursor_,clip_.sourceOffsetTicks,clip_.sourceOffsetTicks+clip_.lengthTicks-1);meter_=state.project.timeSignature;revision_=state.revision;
    std::unordered_set<model::ObjectId> existing;for(const auto& note:notes_)existing.insert(note.id);
    std::erase_if(selection_,[&](auto id){return !existing.contains(id);});
    gesture_=Gesture::none;preview_.clear();updateControls();updateScrollbars();controllers_.refresh(clipId_,viewStart_,pixelsPerTick(),snapTicks());repaint();
}
std::vector<model::ObjectId> PianoRollView::selectedIds() const
{
    std::vector<model::ObjectId> ids;for(const auto& note:notes_)if(selection_.contains(note.id))ids.push_back(note.id);return ids;
}
std::vector<model::MidiNote> PianoRollView::selectedNotes() const
{
    std::vector<model::MidiNote> notes;for(const auto& note:notes_)if(selection_.contains(note.id))notes.push_back(note);return notes;
}
void PianoRollView::updateControls()
{
    title_.setText(hasClip() ? juce::String::fromUTF8(clip_.name.c_str())+" | "+juce::String(static_cast<int>(notes_.size()))+" Noten / "+juce::String(static_cast<int>(selection_.size()))+juce::String(u8" gewählt") : "MIDI-Clip im Arranger doppelklicken",juce::dontSendNotification);
    for(auto* c:std::initializer_list<juce::Component*>{&all_,&addBar_,&velocity_,&channel_})c->setEnabled(hasClip());
    for(auto* b:{&copy_,&remove_,&octaveDown_,&downButton_,&upButton_,&octaveUp_})b->setEnabled(hasSelection());
    paste_.setEnabled(hasClip() && hasClipboard());quantize_.setEnabled(canQuantize());
    const auto chosen=selectedNotes();
    if(!velocityEditing_)velocity_.setValue(chosen.empty() ? insertVelocity_ : chosen.front().velocity,juce::dontSendNotification);
    int channel=chosen.empty() ? insertChannel_ : chosen.front().channel;
    for(const auto& note:chosen)if(note.channel!=channel){channel=0;break;}
    channel_.setSelectedId(channel,juce::dontSendNotification);
}
void PianoRollView::selectAll(){if(onActivated)onActivated();selection_.clear();for(const auto& note:notes_)selection_.insert(note.id);updateControls();repaint();}
void PianoRollView::copySelection()
{
    const auto notes=selectedNotes();if(notes.empty())return;
    const auto first=std::min_element(notes.begin(),notes.end(),[](const auto& a,const auto& b){return a.startTick<b.startTick;})->startTick;
    clipboard_.clear();for(const auto& note:notes){auto data=static_cast<const model::NoteData&>(note);data.startTick-=first;clipboard_.push_back(data);}updateControls();
}
void PianoRollView::paste()
{
    if(!hasClip() || clipboard_.empty())return;
    auto data=clipboard_;for(auto& note:data)note.startTick+=cursor_;
    const auto count=data.size();const auto result=send(control::CreateNotes{clipId_,std::move(data)});
    if(result.ok()){selection_.clear();for(std::size_t i=0;i<count;++i)selection_.insert(result.id+i);updateControls();repaint();}
}
void PianoRollView::deleteSelection(){if(hasSelection())send(control::DeleteNotes{clipId_,selectedIds()});}
void PianoRollView::quantizeSelection()
{
    if(!canQuantize())return;auto ids=selectedIds();if(ids.empty())for(const auto& note:notes_)ids.push_back(note.id);
    send(control::QuantizeNotes{clipId_,std::move(ids),snapTicks()});
}
void PianoRollView::transpose(int semitones){if(hasSelection())send(control::TransformNotes{clipId_,selectedIds(),0,semitones});}
void PianoRollView::changeVelocity(int value)
{
    insertVelocity_=value;auto notes=selectedNotes();if(notes.empty())return;for(auto& note:notes)note.velocity=value;send(control::UpdateNotes{clipId_,std::move(notes)});
}
void PianoRollView::changeChannel(int value)
{
    if(value<1 || value>16)return;insertChannel_=value;auto notes=selectedNotes();if(notes.empty())return;
    for(auto& note:notes)note.channel=value;send(control::UpdateNotes{clipId_,std::move(notes)});
}
juce::Rectangle<int> PianoRollView::grid() const{return {keyWidth,toolbarHeight+rulerHeight,std::max(1,getWidth()-keyWidth-scrollbarSize),std::max(1,getHeight()-toolbarHeight-rulerHeight-64-scrollbarSize-(controllers_.isVisible()?std::min({240,getHeight()/2,std::max(0,getHeight()-toolbarHeight-rulerHeight-64-scrollbarSize-48)}):0))};}
juce::Rectangle<int> PianoRollView::velocities() const{return {keyWidth,grid().getBottom()+16,grid().getWidth(),48};}
double PianoRollView::clipOrigin() const{return hasClip()?double(model::toTicks(clip_.position,meter_).value_or(0)-clip_.sourceOffsetTicks):0.;}
void PianoRollView::setTimelineGutter(int width){if(keyWidth==width)return;keyWidth=width;resized();repaint();}
void PianoRollView::timelineChanged()
{
    if(syncingTimeline_)return;
    viewStart_=timeline_.start()-clipOrigin();zoom_.setValue(timeline_.quarterPixels(),juce::dontSendNotification);
    updateScrollbars();controllers_.setTimeline(viewStart_,pixelsPerTick());repaint();if(onTimelineChanged)onTimelineChanged();
}
double PianoRollView::pixelsPerTick() const{return timeline_.scale();}
model::Tick PianoRollView::tickAt(int x) const{return std::clamp(static_cast<model::Tick>(timeline_.tick(double(x))-clipOrigin()),model::Tick{0},model::maxTimelineTicks);}
model::Tick PianoRollView::snapTicks() const
{
    static constexpr model::Tick steps[]{0,3840,1920,960,480,240,120,60};return steps[juce::jlimit(0,7,snap_.getSelectedId()-1)];
}
model::Tick PianoRollView::snap(model::Tick tick) const
{
    tick=std::clamp(tick,model::Tick{0},model::maxTimelineTicks);const auto step=snapTicks();return step ? std::min(model::maxTimelineTicks,((tick+step/2)/step)*step) : tick;
}
int PianoRollView::pitchAt(int y) const{return juce::jlimit(0,127,127-static_cast<int>(std::floor((y-grid().getY()+scrollY_)/rowHeight)));}
int PianoRollView::noteX(model::Tick tick) const{return juce::roundToInt(std::clamp(timeline_.x(clipOrigin()+double(tick)),-1000.0,static_cast<double>(getWidth()+1000)));}
juce::Rectangle<int> PianoRollView::noteBounds(const model::MidiNote& note) const
{
    const auto left=noteX(note.startTick),right=noteX(note.startTick+note.lengthTicks);
    return juce::Rectangle<int>(left,grid().getY()+(127-note.pitch)*rowHeight-juce::roundToInt(scrollY_)+1,std::max(3,right-left),rowHeight-2).getIntersection({noteX(clip_.sourceOffsetTicks),-100000,std::max(1,noteX(clip_.sourceOffsetTicks+clip_.lengthTicks)-noteX(clip_.sourceOffsetTicks)),200000});
}
const model::MidiNote* PianoRollView::hitNote(juce::Point<int> point) const
{
    for(auto note=notes_.rbegin();note!=notes_.rend();++note)if(noteBounds(*note).contains(point))return &*note;return nullptr;
}
void PianoRollView::updateScrollbars()
{
    if(syncingTimeline_)return;syncingTimeline_=true;
    timeline_.setGeometry(keyWidth,grid().getWidth());timeline_.setStart(clipOrigin()+viewStart_);viewStart_=timeline_.start()-clipOrigin();
    horizontal_.setRangeLimits(0,std::max({clipOrigin()+double(hasClip()?clip_.sourceOffsetTicks+clip_.lengthTicks:3840),timeline_.width()/pixelsPerTick(),timeline_.end()}),juce::dontSendNotification);
    horizontal_.setCurrentRange(timeline_.start(),timeline_.width()/pixelsPerTick(),juce::dontSendNotification);
    controllers_.bindTimeline(&timeline_,clipOrigin());syncingTimeline_=false;
    if(onTimelineChanged)onTimelineChanged();
    vertical_.setRangeLimits(0,std::max(128.0*rowHeight,static_cast<double>(grid().getHeight())),juce::dontSendNotification);
    if(centrePitch_){scrollY_=std::max(0.0,(127-*centrePitch_)*rowHeight-grid().getHeight()/2.0);centrePitch_.reset();}
    vertical_.setCurrentRange(scrollY_,grid().getHeight(),juce::dontSendNotification);scrollY_=vertical_.getCurrentRangeStart();
}
void PianoRollView::resized()
{
    auto top=getLocalBounds().removeFromTop(30).reduced(4,2);
    back_.setBounds(top.removeFromLeft(80));title_.setBounds(top.removeFromLeft(250));snapLabel_.setBounds(top.removeFromLeft(38));snap_.setBounds(top.removeFromLeft(82));
    zoomLabel_.setBounds(top.removeFromLeft(42));zoom_.setBounds(top.removeFromLeft(130));addBar_.setBounds(top.removeFromLeft(100));
    showControllers_.setBounds(top.removeFromLeft(150));
    auto row=juce::Rectangle<int>(4,34,getWidth()-8,26);
    for(auto* b:{&all_,&copy_,&paste_,&remove_,&quantize_})b->setBounds(row.removeFromLeft(68).reduced(2,0));
    for(auto* b:{&octaveDown_,&downButton_,&upButton_,&octaveUp_})b->setBounds(row.removeFromLeft(44).reduced(2,0));
    velocityLabel_.setBounds(row.removeFromLeft(58));velocity_.setBounds(row.removeFromLeft(108));channelLabel_.setBounds(row.removeFromLeft(44));channel_.setBounds(row.removeFromLeft(60));
    auto preview=juce::Rectangle<int>(4,66,std::max(0,getWidth()-8),26);audition_.setBounds(preview.removeFromLeft(110));auditionOptions_.setBounds(preview.removeFromLeft(150));auditionVelocity_.setBounds(preview.removeFromLeft(94));verticalZoom_.setBounds(preview.removeFromLeft(150));auditionStatus_.setBounds(preview);
    horizontal_.setBounds(keyWidth,getHeight()-scrollbarSize,grid().getWidth(),scrollbarSize);
    vertical_.setBounds(getWidth()-scrollbarSize,grid().getY(),scrollbarSize,grid().getHeight());updateScrollbars();
    controllers_.setBounds(0,velocities().getBottom(),getWidth(),controllers_.isVisible()?std::min({240,getHeight()/2,std::max(0,getHeight()-toolbarHeight-rulerHeight-64-scrollbarSize-48)}):0);controllers_.refresh(clipId_,viewStart_,pixelsPerTick(),snapTicks());
}
void PianoRollView::scrollBarMoved(juce::ScrollBar* bar,double start){
    if(follow)follow->manual(transportPlaying_);if(bar==&horizontal_){timeline_.setStart(start);viewStart_=timeline_.start()-clipOrigin();}else scrollY_=start;controllers_.refresh(clipId_,viewStart_,pixelsPerTick(),snapTicks());repaint();}
void PianoRollView::paint(juce::Graphics& g)
{
    g.fillAll(theme::background);g.setFont(juce::FontOptions(11.0f));
    if(!hasClip()){g.setColour(theme::muted);g.drawText("MIDI-Clip im Arranger doppelklicken",getLocalBounds(),juce::Justification::centred);return;}
    const auto body=grid();
    {juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(0,body.getY(),getWidth()-scrollbarSize,body.getHeight());
        for(int pitch=0;pitch<128;++pitch)
        {
            const auto y=body.getY()+(127-pitch)*rowHeight-juce::roundToInt(scrollY_);if(y+rowHeight<body.getY() || y>body.getBottom())continue;
            g.setColour(blackKey(pitch)?juce::Colour(0xff191d25):juce::Colour(0xff252b35));g.fillRect(keyWidth,y,body.getWidth(),rowHeight);
            const bool active=(pitch==auditionPitch_ && commands_.auditionState()==engine::AuditionState::playing) || (transportPlaying_ && std::any_of(notes_.begin(),notes_.end(),[&](const auto& n){const auto source=playhead_+clip_.sourceOffsetTicks;return n.pitch==pitch && source>=n.startTick && source<n.startTick+n.lengthTicks;}));
            g.setColour(active?theme::accent:juce::Colour(0xffd3d8e1));g.fillRect(0,y,keyWidth,rowHeight);
            const auto width=blackKey(pitch)?keyWidth*2/3:keyWidth;
            g.setColour(active?theme::accent: blackKey(pitch)?juce::Colour(0xff252a32):juce::Colour(0xffd3d8e1));g.fillRect(0,y,width,rowHeight-1);
            g.setColour(blackKey(pitch)?theme::text:theme::background);g.drawText(displayedNote(pitch),4,y,width-8,rowHeight,juce::Justification::centredLeft);
        }
    }
    {juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(keyWidth,toolbarHeight,body.getWidth(),body.getHeight()+rulerHeight+64);
        drawTimelineGrid(g,commands_,timeline_,{keyWidth,toolbarHeight,body.getWidth(),velocities().getBottom()-toolbarHeight},toolbarHeight,rulerHeight);
        g.setColour(theme::muted);g.drawText("Velocity",keyWidth+4,body.getBottom(),120,16,juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff090b10).withAlpha(0.65f));g.fillRect(juce::Rectangle<int>(noteX(clip_.sourceOffsetTicks+clip_.lengthTicks),body.getY(),getWidth(),body.getHeight()+64));
        g.setColour(theme::accent.withAlpha(0.7f));g.drawVerticalLine(noteX(cursor_),static_cast<float>(toolbarHeight),static_cast<float>(velocities().getBottom()));
    }
    {juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(body);
        auto draw=[&](const model::MidiNote& note,bool preview)
        {
            const auto bounds=noteBounds(note);if(!bounds.intersects(body))return;
            g.setColour(theme::accent.withAlpha(preview?0.45f:selection_.contains(note.id)?0.95f:0.35f+0.5f*note.velocity/127.0f));g.fillRect(bounds);
            g.setColour(selection_.contains(note.id)?theme::text:theme::accent);g.drawRect(bounds);
            if(bounds.getWidth()>35){g.setColour(theme::background);g.drawText(displayedNote(note.pitch),bounds.reduced(3,0),juce::Justification::centredLeft);}
        };
        for(const auto& note:notes_)draw(note,false);for(const auto& note:preview_)draw(note,true);
        if(gesture_==Gesture::marquee){g.setColour(theme::accent.withAlpha(0.15f));g.fillRect(marquee_);g.setColour(theme::accent);g.drawRect(marquee_);}
    }
    if(playhead_>=0)
    {
        juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(keyWidth,toolbarHeight,grid().getWidth(),velocities().getBottom()-toolbarHeight);
        g.setColour(juce::Colours::orange);g.drawVerticalLine(juce::roundToInt(timeline_.x(clipOrigin()+playhead_)),float(toolbarHeight),float(velocities().getBottom()));
    }
    {juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(velocities());
        auto draw=[&](const model::MidiNote& note,bool preview)
        {
            const auto x=noteX(note.startTick);const auto h=std::max(1,velocities().getHeight()*note.velocity/127);
            g.setColour(preview?theme::text:selection_.contains(note.id)?theme::accent:theme::muted.withAlpha(0.5f));g.fillRect(x,velocities().getBottom()-h,6,h);
        };
        for(const auto& note:notes_)draw(note,false);for(const auto& note:preview_)draw(note,true);
    }
}
void PianoRollView::mouseDown(const juce::MouseEvent& event)
{
    if(follow)follow->manual(transportPlaying_);
    if(event.mods.isMiddleButtonDown()){panning_=true;down_=event.getPosition();panStart_=timeline_.start();return;}
    if(!hasClip())return;grabKeyboardFocus();if(onActivated)onActivated();gesture_=Gesture::none;preview_.clear();down_=event.getPosition();
    if(event.x<keyWidth && event.x>=0 && event.y>=grid().getY() && event.y<grid().getBottom() && !event.mods.isPopupMenu()){startAudition(pitchAt(event.y),insertChannel_);keyAudition_=true;return;}
    if(event.y>=toolbarHeight && event.y<grid().getY() && event.x>=keyWidth){cursor_=snap(tickAt(event.x));repaint();return;}
    const auto additive=event.mods.isCtrlDown() || event.mods.isCommandDown();
    if(velocities().contains(down_))
    {
        const model::MidiNote* hit=nullptr;
        for(const auto& note:notes_)if(std::abs(noteX(note.startTick)-event.x)<8 && (!hit || selection_.contains(note.id)))hit=&note;
        if(!hit)return;
        if(!selection_.contains(hit->id)){if(!additive)selection_.clear();selection_.insert(hit->id);}
        anchor_=*hit;original_=selectedNotes();preview_=original_;gesture_=Gesture::velocity;updateControls();repaint();return;
    }
    if(!grid().contains(down_))return;
    if(const auto* note=hitNote(down_))
    {
        const auto copied=*note;
        if(additive && selection_.contains(copied.id)){selection_.erase(copied.id);updateControls();repaint();return;}
        if(!selection_.contains(copied.id)){if(!additive)selection_.clear();selection_.insert(copied.id);}
        cursor_=copied.startTick;anchor_=copied;original_=selectedNotes();preview_=original_;
        if(event.mods.isRightButtonDown()){deleteSelection();return;}
        const auto bounds=noteBounds(copied);
        const auto handle=std::min(6,std::max(1,bounds.getWidth()/3));
        gesture_=event.x>=bounds.getRight()-handle?Gesture::resize:Gesture::move;
        if(commands_.dawViewPreferences().auditionSelect)startAudition(copied.pitch,copied.channel);
    }
    else if(event.mods.isShiftDown() || additive)
    {
        selectionBefore_=additive?selection_:std::unordered_set<model::ObjectId>{};selection_=selectionBefore_;gesture_=Gesture::marquee;marquee_={down_.x,down_.y,0,0};
    }
    else if(!event.mods.isRightButtonDown())
    {
        if(timeline_.tick(event.x)<clipOrigin())return;
        const auto start=snap(tickAt(event.x));if(start<clip_.sourceOffsetTicks || start>=clip_.sourceOffsetTicks+clip_.lengthTicks)return;
        selection_.clear();cursor_=start;
        anchor_={{pitchAt(event.y),start,std::min(snapTicks()>0?snapTicks():model::ticksPerQuarter/4,clip_.sourceOffsetTicks+clip_.lengthTicks-start),insertVelocity_,insertChannel_},0};
        preview_={anchor_};gesture_=Gesture::create;
        if(commands_.dawViewPreferences().auditionCreate)startAudition(anchor_.pitch,anchor_.channel);
    }
    updateControls();repaint();
}
void PianoRollView::mouseDrag(const juce::MouseEvent& event)
{
    if(keyAudition_){startAudition(pitchAt(juce::jlimit(grid().getY(),grid().getBottom()-1,event.y)),insertChannel_);keyAudition_=true;return;}
    if(panning_){timeline_.setStart(panStart_-(event.x-down_.x)/pixelsPerTick());return;}
    if(gesture_==Gesture::none || !event.mouseWasDraggedSinceMouseDown())return;
    if(gesture_==Gesture::marquee)
    {
        marquee_=juce::Rectangle<int>(down_,event.getPosition()).getIntersection(grid());selection_=selectionBefore_;
        for(const auto& note:notes_)if(noteBounds(note).intersects(marquee_))selection_.insert(note.id);
        updateControls();repaint();return;
    }
    if(gesture_==Gesture::create)
    {
        preview_[0].lengthTicks=std::clamp(snap(tickAt(event.x))-anchor_.startTick,model::Tick{1},clip_.contentLengthTicks-anchor_.startTick);repaint();return;
    }
    preview_=original_;
    if(gesture_==Gesture::velocity)
    {
        const auto value=juce::jlimit(1,127,juce::roundToInt(127.0*(velocities().getBottom()-event.y)/velocities().getHeight()));
        int delta=value-anchor_.velocity,lo=-126,hi=126;
        for(const auto& note:original_){lo=std::max(lo,1-note.velocity);hi=std::min(hi,127-note.velocity);}
        delta=juce::jlimit(lo,hi,delta);for(auto& note:preview_)note.velocity+=delta;
    }
    else
    {
        const auto raw=static_cast<model::Tick>((event.x-down_.x)/pixelsPerTick());
        model::Tick minStart=model::maxTimelineTicks,maxEnd=0,minLength=model::maxTimelineTicks;int minPitch=127,maxPitch=0;
        for(const auto& note:original_){minStart=std::min(minStart,note.startTick);maxEnd=std::max(maxEnd,note.startTick+note.lengthTicks);minLength=std::min(minLength,note.lengthTicks);minPitch=std::min(minPitch,note.pitch);maxPitch=std::max(maxPitch,note.pitch);}
        if(gesture_==Gesture::resize)
        {
            auto delta=snap(anchor_.startTick+anchor_.lengthTicks+raw)-anchor_.startTick-anchor_.lengthTicks;
            delta=std::clamp(delta,1-minLength,clip_.contentLengthTicks-maxEnd);for(auto& note:preview_)note.lengthTicks+=delta;
        }
        else
        {
            auto delta=snap(anchor_.startTick+raw)-anchor_.startTick;delta=std::clamp(delta,-minStart,clip_.contentLengthTicks-maxEnd);
            const auto pitch=juce::jlimit(-minPitch,127-maxPitch,juce::roundToInt((down_.y-event.y)/static_cast<double>(rowHeight)));
            for(auto& note:preview_){note.startTick+=delta;note.pitch+=pitch;}
            if(commands_.dawViewPreferences().auditionMove)startAudition(anchor_.pitch+pitch,anchor_.channel);
        }
    }
    repaint();
}
void PianoRollView::commitGesture()
{
    const auto gesture=gesture_;auto draft=preview_;gesture_=Gesture::none;preview_.clear();
    if(gesture==Gesture::create && !draft.empty())
    {
        const auto result=send(control::CreateNotes{clipId_,{static_cast<const model::NoteData&>(draft[0])}});
        if(result.ok()){selection_.clear();selection_.insert(result.id);}
    }
    else if(gesture==Gesture::move || gesture==Gesture::resize || gesture==Gesture::velocity)send(control::UpdateNotes{clipId_,std::move(draft)});
    updateControls();repaint();
}
void PianoRollView::mouseUp(const juce::MouseEvent&){stopAudition();panning_=false;if(gesture_!=Gesture::none)commitGesture();}
void PianoRollView::mouseWheelMove(const juce::MouseEvent& event,const juce::MouseWheelDetails& wheel)
{
    if(follow)follow->manual(transportPlaying_);
    if(event.mods.isAltDown())verticalZoom_.setValue(rowHeight+wheel.deltaY*10,juce::sendNotificationSync);
    else if(event.mods.isCtrlDown() || event.mods.isCommandDown())timeline_.zoom(timeline_.quarterPixels()+wheel.deltaY*40,event.position.x);
    else if(event.mods.isShiftDown() || std::abs(wheel.deltaX)>std::abs(wheel.deltaY))timeline_.scrollPixels(-(wheel.deltaX!=0?wheel.deltaX:wheel.deltaY)*240);
    else vertical_.setCurrentRangeStart(scrollY_-wheel.deltaY*rowHeight*10);
}
bool PianoRollView::keyPressed(const juce::KeyPress& key)
{
    if(controllers_.isVisible() && controllers_.hasKeyboardFocus(true) && controllers_.keyPressed(key))return true;
    const auto mod=key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown();const auto letter=juce::CharacterFunctions::toLowerCase(static_cast<juce::juce_wchar>(key.getKeyCode()));
    if(mod && letter=='a'){selectAll();return true;}if(mod && letter=='c'){copySelection();return true;}if(mod && letter=='v'){paste();return true;}
    if(mod && letter=='x'){copySelection();deleteSelection();return true;}
    if(!mod && letter=='q'){quantizeSelection();return true;}
    if(key.getKeyCode()==juce::KeyPress::escapeKey){stopAudition();gesture_=Gesture::none;preview_.clear();repaint();return true;}
    if(key.getKeyCode()==juce::KeyPress::deleteKey || key.getKeyCode()==juce::KeyPress::backspaceKey){deleteSelection();return true;}
    if(key.getKeyCode()==juce::KeyPress::pageUpKey || key.getKeyCode()==juce::KeyPress::pageDownKey || key.getKeyCode()==juce::KeyPress::homeKey)
    {if(follow)follow->manual(transportPlaying_);if(key.getKeyCode()==juce::KeyPress::homeKey)timeline_.setStart(clipOrigin());else timeline_.scrollPixels((key.getKeyCode()==juce::KeyPress::pageUpKey?-1:1)*timeline_.width()*.8);return true;}
    if(hasSelection() && (key.getKeyCode()==juce::KeyPress::upKey || key.getKeyCode()==juce::KeyPress::downKey))
    {transpose((key.getKeyCode()==juce::KeyPress::upKey?1:-1)*(key.getModifiers().isShiftDown()?12:1));return true;}
    if(hasSelection() && (key.getKeyCode()==juce::KeyPress::leftKey || key.getKeyCode()==juce::KeyPress::rightKey))
    {send(control::TransformNotes{clipId_,selectedIds(),(key.getKeyCode()==juce::KeyPress::leftKey?-1:1)*std::max(model::Tick{1},snapTicks()),0});return true;}
    return false;
}
}
