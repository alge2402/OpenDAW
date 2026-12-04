#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MidiControllerView.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/model/MidiPitch.h>
#include <algorithm>
#include <opendaw/ui/TimelineGrid.h>
namespace opendaw::ui
{
using K=model::MidiEventKind;
namespace
{
juce::String title(K kind,int n,int octave)
{
    switch(kind){case K::cc:return "CC "+juce::String(n);case K::pitchBend:return "Pitch Bend";case K::programChange:return "Program";case K::channelPressure:return "Channel Pressure";case K::polyPressure:return "Poly AT "+juce::String(model::midiNoteName(n,octave))+" ("+juce::String(n)+")";case K::sysEx:return n==0xf0?"SysEx F0":"SysEx F7";case K::meta:return "Meta "+juce::String(n);case K::rawChannel:return "Raw Note "+juce::String::toHexString(n);}return {};
}
}
MidiControllerView::MidiControllerView(control::CommandService& commands):commands_(commands)
{
    setWantsKeyboardFocus(true);
    for(auto* c:std::initializer_list<juce::Component*>{&lane_,&kind_,&channel_,&number_,&value_,&position_,&hex_,&add_,&remove_,&apply_,&erase_,&status_,&vertical_})addAndMakeVisible(c);
    for(int i=0;i<128;++i)kind_.addItem("CC "+juce::String(i),i+1);
    int n=129;for(const auto* text:{"Pitch Bend (0..16383)","Program Change","Channel Pressure","Poly Aftertouch","SysEx F0","SysEx F7","Meta (erhalten)","Raw Note-Off","Raw Note-On"})kind_.addItem(text,n++);
    for(int i=1;i<=16;++i)channel_.addItem(juce::String(i),i);
    for(auto* slider:{&number_,&value_}){slider->setSliderStyle(l10n::Slider::IncDecButtons);slider->setTextBoxStyle(l10n::Slider::TextBoxLeft,false,60,24);slider->setRange(0,127,1);}
    position_.setText("0",false);position_.setTitle("Cliprelativer Tick der Auswahl");position_.setInputRestrictions(12,"0123456789");
    hex_.setText("7e 7f 09 01 f7",false);hex_.setTitle("Payload in Hex (SysEx ohne F0/F7-Status, mit originalem Nachrichtenende)");hex_.setInputRestrictions(static_cast<int>(model::maxMidiPayload*3));
    position_.setTooltip("Cliprelativer Tick; Werte setzen verschiebt die Auswahl gemeinsam");value_.setTooltip("Rohwert: CC/Pressure/Program 0..127, Pitch Bend 0..16383 (8192 = Mitte)");channel_.setTooltip("Kanalfilter der Lane (1..16)");hex_.setTooltip("Hex-Payload: Bei SysEx ohne F0/F7-Status; Paket-Ende F7 bleibt Teil des Payloads");
    lane_.onChange=[this]{syncControls();};kind_.onChange=channel_.onChange=[this]{configureLane();};number_.onValueChange=[this]{configureLane();};
    add_.onClick=[this]{if(lanes_.size()<8){lanes_.push_back(lanes_[static_cast<std::size_t>(std::max(0,lane_.getSelectedItemIndex()))]);lane_.clear(juce::dontSendNotification);resized();syncControls();repaint();}};
    remove_.onClick=[this]{if(lanes_.size()>1){lanes_.erase(lanes_.begin()+std::max(0,lane_.getSelectedItemIndex()));lane_.clear(juce::dontSendNotification);resized();syncControls();repaint();}};
    erase_.onClick=[this]{eraseSelection();};apply_.onClick=[this]{applySelection();};position_.onReturnKey=hex_.onReturnKey=apply_.onClick;
    status_.setColour(l10n::Label::textColourId,theme::muted);status_.setFont(juce::FontOptions(11));vertical_.addListener(this);syncControls();
}
void MidiControllerView::refresh(model::ObjectId id,double start,double scale,model::Tick snap)
{
    if(id!=clipId_){selection_.clear();draft_.clear();dragging_=false;}
    const auto revision=commands_.snapshot().revision;if(revision_!=revision){dragging_=false;draft_.clear();original_.clear();}
    clipId_=id;start_=start;scale_=scale;snap_=snap;events_.clear();revision_=revision;
    const auto clip=commands_.clip(id,revision_);firstTick_=clip.result.ok()?clip.clip.sourceOffsetTicks:0;length_=clip.result.ok()?clip.clip.lengthTicks+firstTick_:0;
    if(length_)for(std::size_t at=0;;)
    {
        auto page=commands_.midiEvents(id,at,control::CommandService::maxPageSize,revision_);if(!page.result.ok())break;
        events_.insert(events_.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;at=*page.nextOffset;
    }
    std::erase_if(events_,[&](const auto& e){return e.tick<firstTick_ || e.tick>=length_;});
    std::erase_if(selection_,[this](auto id){return std::none_of(events_.begin(),events_.end(),[id](const auto& e){return e.id==id;});});
    syncControls();repaint();
}
bool MidiControllerView::matches(const Lane& lane,const model::MidiEventSummary& event) const
{return lane.kind==event.kind && lane.number==event.number && lane.channel==event.channel;}
int MidiControllerView::maximum(K kind) const{return kind==K::pitchBend?16383:kind==K::sysEx || kind==K::meta || kind==K::rawChannel?0:127;}
int MidiControllerView::x(model::Tick t) const{return juce::roundToInt(std::clamp(timeline_?timeline_->x(origin_+double(t)):keyWidth+(t-start_)*scale_,-1000.0,double(getWidth()+1000)));}
model::Tick MidiControllerView::tick(int px) const
{auto t=static_cast<model::Tick>(std::max(0.0,timeline_?timeline_->tick(double(px))-origin_:start_+(px-keyWidth)/scale_));if(snap_>0)t=((t+snap_/2)/snap_)*snap_;return std::clamp(t,firstTick_,std::max(firstTick_,length_-1));}
juce::Rectangle<int> MidiControllerView::laneBounds(int row) const{return {keyWidth,header+row*laneHeight-juce::roundToInt(scroll_),std::max(1,getWidth()-keyWidth-14),laneHeight};}
int MidiControllerView::laneAt(int y) const{if(y<header || y>=getHeight())return -1;const auto row=static_cast<int>((y-header+scroll_)/laneHeight);return row>=0 && row<static_cast<int>(lanes_.size())?row:-1;}
juce::Point<int> MidiControllerView::eventPoint(const model::MidiEventSummary& e,int row) const
{const auto area=laneBounds(row).reduced(0,9);return {x(e.tick),maximum(e.kind)?area.getBottom()-juce::roundToInt(double(e.value)*area.getHeight()/maximum(e.kind)):area.getCentreY()};}
void MidiControllerView::syncControls()
{
    const auto current=std::clamp(lane_.getSelectedItemIndex(),0,static_cast<int>(lanes_.size())-1);
    lane_.clear(juce::dontSendNotification);for(std::size_t i=0;i<lanes_.size();++i)lane_.addItem("Lane "+juce::String(static_cast<int>(i+1)),static_cast<int>(i+1));lane_.setSelectedItemIndex(current,juce::dontSendNotification);
    const auto& l=lanes_[static_cast<std::size_t>(current)];int kind=1;
    switch(l.kind){case K::cc:kind=l.number+1;break;case K::pitchBend:kind=129;break;case K::programChange:kind=130;break;case K::channelPressure:kind=131;break;case K::polyPressure:kind=132;break;case K::sysEx:kind=l.number==0xf0?133:134;break;case K::meta:kind=135;break;case K::rawChannel:kind=l.number==0x80?136:137;break;}
    kind_.setSelectedId(kind,juce::dontSendNotification);channel_.setSelectedId(l.channel?l.channel:1,juce::dontSendNotification);channel_.setEnabled(l.channel!=0);
    number_.setEnabled(l.kind==K::polyPressure || l.kind==K::meta);number_.setValue(std::min(127,l.number),juce::dontSendNotification);
    value_.setRange(0,std::max(1,maximum(l.kind)),1);value_.setEnabled(maximum(l.kind)>0);hex_.setEnabled(maximum(l.kind)==0);
    apply_.setEnabled(!selection_.empty());erase_.setEnabled(!selection_.empty());add_.setEnabled(lanes_.size()<8);remove_.setEnabled(lanes_.size()>1);
    const auto audible=l.kind==K::pitchBend || l.kind==K::channelPressure || l.kind==K::polyPressure || (l.kind==K::cc && (l.number==7 || l.number==10 || l.number==11 || l.number==64 || l.number==120 || l.number==121 || l.number==123));
    status_.setTooltip(audible?"Testsynth setzt diese Lane um. Pitch Bend: +/- 2 Halbtone. Druck: Gain-Modulation.":juce::String::fromUTF8("Keine Testsynth-Klangwirkung. Daten bleiben erhalten, werden exportiert und als MIDI-Nachrichten an den Sink übergeben. Meta ist nur Dateiinformation."));
    status_.setText((audible?juce::String("Sinus: aktiv | "):juce::String("Sinus: keine Wirkung | "))+"Ctrl-Klick: Mehrfachauswahl | Ziehen: Tick/Wert | leere Lane: zeichnen | Payload: Hex | "+juce::String(static_cast<int>(events_.size()))+" Events",juce::dontSendNotification);
}
void MidiControllerView::configureLane()
{
    const auto row=lane_.getSelectedItemIndex();if(row<0)return;auto& l=lanes_[static_cast<std::size_t>(row)];const auto id=kind_.getSelectedId();
    l.channel=channel_.getSelectedId();l.number=0;
    if(id<=128){l.kind=K::cc;l.number=id-1;}
    else if(id==129)l.kind=K::pitchBend;else if(id==130)l.kind=K::programChange;else if(id==131)l.kind=K::channelPressure;
    else if(id==132){l.kind=K::polyPressure;l.number=static_cast<int>(number_.getValue());}
    else if(id==133 || id==134){l.kind=K::sysEx;l.number=id==133?0xf0:0xf7;l.channel=0;}
    else if(id==135){l.kind=K::meta;l.number=static_cast<int>(number_.getValue());l.channel=0;}
    else {l.kind=K::rawChannel;l.number=id==136?0x80:0x90;}
    selection_.clear();draft_.clear();dragging_=false;syncControls();repaint();
}
std::optional<std::vector<std::uint8_t>> MidiControllerView::payloadText() const
{
    auto text=hex_.getText().removeCharacters(" \t\r\n");if(text.length()%2 || text.length()>static_cast<int>(model::maxMidiPayload*2))return {};
    std::vector<std::uint8_t> bytes;auto digit=[](juce::juce_wchar c){if(c>='0' && c<='9')return int(c-'0');if(c>='a' && c<='f')return int(c-'a'+10);if(c>='A' && c<='F')return int(c-'A'+10);return -1;};
    for(int i=0;i<text.length();i+=2){const auto a=digit(text[i]),b=digit(text[i+1]);if(a<0 || b<0)return {};bytes.push_back(static_cast<std::uint8_t>(a*16+b));}return bytes;
}
std::vector<model::MidiEvent> MidiControllerView::selectedData()
{
    if(selection_.size()>model::maxMidiBatch){status_.setText("Maximal 4096 Events pro Batch",juce::dontSendNotification);return {};}
    std::vector<model::MidiEvent> result;std::size_t bytes=0;
    for(const auto& e:events_)if(selection_.contains(e.id))
    {
        bytes+=e.payloadBytes;if(bytes>model::maxMidiBatchBytes){status_.setText("Payload-Batch maximal 256 KiB",juce::dontSendNotification);return {};}
        model::MidiEvent event;event.id=e.id;event.kind=e.kind;event.tick=e.tick;event.channel=e.channel;event.number=e.number;event.value=e.value;event.order=e.order;
        for(std::size_t at=0;at<e.payloadBytes;){auto page=commands_.midiPayload(clipId_,e.id,at,4096,revision_);if(!page.result.ok())return {};event.payload.insert(event.payload.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;at=*page.nextOffset;}
        result.push_back(std::move(event));
    }
    return result;
}
control::Result MidiControllerView::send(const control::Command& command)
{const auto r=onCommand?onCommand(command):commands_.execute(command,revision_);if(!onCommand)refresh(clipId_,start_,scale_,snap_);if(!r.ok())status_.setText(l10n::errorText(r.error),juce::dontSendNotification);return r;}
void MidiControllerView::eraseSelection(){std::vector<model::ObjectId> ids(selection_.begin(),selection_.end());send(control::DeleteMidiEvents{clipId_,std::move(ids)});}
void MidiControllerView::applySelection()
{
    auto data=selectedData();if(data.empty())return;const auto at=position_.getText().getLargeIntValue();const auto delta=at-data.front().tick;auto payload=payloadText();
    for(auto& e:data){e.tick+=delta;if(maximum(e.kind))e.value=static_cast<int>(value_.getValue());else {if(!payload){status_.setText(juce::String::fromUTF8("Ungültiger Hex-Payload"),juce::dontSendNotification);return;}e.payload=*payload;}}
    send(control::UpdateMidiEvents{clipId_,std::move(data)});
}
void MidiControllerView::resized()
{
    auto row=getLocalBounds().removeFromTop(28).reduced(2,1);lane_.setBounds(row.removeFromLeft(84));kind_.setBounds(row.removeFromLeft(210));channel_.setBounds(row.removeFromLeft(58));number_.setBounds(row.removeFromLeft(86));add_.setBounds(row.removeFromLeft(72));remove_.setBounds(row.removeFromLeft(72));
    row={2,30,getWidth()-20,26};position_.setBounds(row.removeFromLeft(100));value_.setBounds(row.removeFromLeft(100));apply_.setBounds(row.removeFromLeft(100));erase_.setBounds(row.removeFromLeft(74));hex_.setBounds(row.removeFromLeft(std::max(100,row.getWidth()/2)));status_.setBounds(row);
    vertical_.setBounds(getWidth()-14,header,14,std::max(1,getHeight()-header));vertical_.setRangeLimits(0,std::max(double(lanes_.size()*laneHeight),double(getHeight()-header)),juce::dontSendNotification);vertical_.setCurrentRange(scroll_,std::max(1,getHeight()-header),juce::dontSendNotification);scroll_=vertical_.getCurrentRangeStart();
}
void MidiControllerView::mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& w)
{
    if(timeline_)timeline_->manual();
    if(timeline_ && (e.mods.isCtrlDown()||e.mods.isCommandDown()))timeline_->zoom(timeline_->quarterPixels()+w.deltaY*40,e.position.x);
    else if(timeline_ && (e.mods.isShiftDown()||std::abs(w.deltaX)>std::abs(w.deltaY)))timeline_->scrollPixels(-(w.deltaX!=0?w.deltaX:w.deltaY)*240);
    else vertical_.setCurrentRangeStart(scroll_-w.deltaY*72);
}
void MidiControllerView::scrollBarMoved(juce::ScrollBar*,double start){scroll_=start;repaint();}
void MidiControllerView::paint(juce::Graphics& g)
{
    g.fillAll(theme::panel);g.setFont(juce::FontOptions(11));juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(0,header,getWidth()-14,std::max(1,getHeight()-header));
    for(std::size_t i=0;i<lanes_.size();++i)
    {
        const auto area=laneBounds(static_cast<int>(i));const auto& l=lanes_[i];g.setColour(theme::line);g.drawRect(area);g.setColour(theme::text);g.drawFittedText(title(l.kind,l.number,commands_.middleCOctave())+"\nCh "+juce::String(l.channel),2,area.getY(),60,area.getHeight(),juce::Justification::centredLeft,3);
        if(timeline_)drawTimelineGrid(g,commands_,*timeline_,area,area.getY(),0);
        g.setColour(theme::line.withAlpha(0.4f));g.drawHorizontalLine(area.getCentreY(),float(area.getX()),float(area.getRight()));
        for(const auto& e:events_)if(matches(l,e))
        {
            const auto point=eventPoint(e,static_cast<int>(i));if(!area.contains(point))continue;
            g.setColour(selection_.contains(e.id)?theme::text:theme::accent);g.drawLine(float(point.x),float(point.y),float(point.x),float(area.getBottom()-8));g.fillEllipse(float(point.x-4),float(point.y-4),8,8);
        }
        for(const auto& e:draft_)if(l.kind==e.kind && l.number==e.number && l.channel==e.channel)
        {const auto p=eventPoint({e.id,e.kind,e.tick,e.channel,e.number,e.value,e.order,e.payload.size()},static_cast<int>(i));g.setColour(juce::Colours::orange);g.fillEllipse(float(p.x-4),float(p.y-4),8,8);}
    }
    if(playhead_>=0){juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(keyWidth,header,std::max(1,getWidth()-keyWidth-14),std::max(1,getHeight()-header));g.setColour(juce::Colours::orange);g.drawVerticalLine((timeline_?juce::roundToInt(timeline_->x(origin_+playhead_)):x(static_cast<model::Tick>(playhead_))),float(header),float(getHeight()));}

}
void MidiControllerView::mouseDown(const juce::MouseEvent& event)
{
    const auto row=laneAt(event.y);if(row<0 || event.x<keyWidth || !length_)return;grabKeyboardFocus();gestureLane_=row;lane_.setSelectedItemIndex(row,juce::sendNotificationSync);down_=event.getPosition();draft_.clear();original_.clear();dragging_=false;creating_=false;
    const auto& lane=lanes_[static_cast<std::size_t>(row)];const model::MidiEventSummary* hit=nullptr;
    for(const auto& e:events_)if(matches(lane,e) && eventPoint(e,row).getDistanceFrom(event.getPosition())<9)hit=&e;
    const auto additive=event.mods.isCtrlDown() || event.mods.isCommandDown();
    if(hit)
    {
        if(additive && selection_.contains(hit->id)){selection_.erase(hit->id);syncControls();repaint();return;}
        if(!selection_.contains(hit->id)){if(!additive)selection_.clear();selection_.insert(hit->id);}
        position_.setText(juce::String(hit->tick),false);value_.setValue(hit->value,juce::dontSendNotification);original_=selectedData();if(!original_.empty())position_.setText(juce::String(original_.front().tick),false);draft_=original_;dragging_=!draft_.empty();
        if(hit->payloadBytes){auto data=selectedData();if(!data.empty())hex_.setText(juce::String::toHexString(data.front().payload.data(),static_cast<int>(data.front().payload.size()),1),false);}
        if(event.mods.isRightButtonDown()){eraseSelection();return;}
    }
    else if(!event.mods.isRightButtonDown())
    {
        if(timeline_ && event.x<x(0))return;
        selection_.clear();model::MidiEvent e;e.kind=lane.kind;e.channel=lane.channel;e.number=lane.number;e.tick=tick(event.x);
        const auto area=laneBounds(row).reduced(0,9);e.value=maximum(e.kind)?juce::jlimit(0,maximum(e.kind),juce::roundToInt(double(area.getBottom()-event.y)*maximum(e.kind)/area.getHeight())):0;
        if(!maximum(e.kind)){auto payload=payloadText();if(!payload){status_.setText(juce::String::fromUTF8("Ungültiger Hex-Payload"),juce::dontSendNotification);return;}e.payload=std::move(*payload);}
        draft_.push_back(std::move(e));creating_=dragging_=true;
    }
    syncControls();repaint();
}
void MidiControllerView::mouseDrag(const juce::MouseEvent& event)
{
    if(!dragging_ || !event.mouseWasDraggedSinceMouseDown())return;const auto& lane=lanes_[static_cast<std::size_t>(gestureLane_)];const auto area=laneBounds(gestureLane_).reduced(0,9);
    if(creating_)
    {
        const auto at=tick(event.x);auto found=std::find_if(draft_.begin(),draft_.end(),[&](const auto& e){return e.tick==at;});
        if(found==draft_.end()){if(draft_.size()>=model::maxMidiBatch || (!draft_.front().payload.empty() && draft_.front().payload.size()>model::maxMidiBatchBytes/(draft_.size()+1))){dragging_=false;draft_.clear();status_.setText(juce::String::fromUTF8("Zeichnung abgebrochen: Batch größer als 4096 Events / 256 KiB"),juce::dontSendNotification);repaint();return;}draft_.push_back(draft_.front());draft_.back().tick=at;found=draft_.end()-1;}
        if(maximum(lane.kind))found->value=juce::jlimit(0,maximum(lane.kind),juce::roundToInt(double(area.getBottom()-event.y)*maximum(lane.kind)/area.getHeight()));
    }
    else
    {
        draft_=original_;auto delta=tick(event.x)-tick(down_.x);model::Tick minimum=length_,maximumTick=0;for(const auto& e:original_){minimum=std::min(minimum,e.tick);maximumTick=std::max(maximumTick,e.tick);}delta=std::clamp(delta,-minimum,length_-1-maximumTick);
        for(auto& e:draft_){e.tick+=delta;if(maximum(e.kind))e.value=juce::jlimit(0,maximum(e.kind),e.value+juce::roundToInt(double(down_.y-event.y)*maximum(e.kind)/area.getHeight()));}
    }
    repaint();
}
void MidiControllerView::mouseUp(const juce::MouseEvent&)
{
    if(!dragging_)return;dragging_=false;auto draft=std::move(draft_);draft_.clear();
    if(creating_){std::vector<model::MidiEventData> data;for(auto& e:draft)data.push_back(std::move(static_cast<model::MidiEventData&>(e)));const auto count=data.size();const auto result=send(control::CreateMidiEvents{clipId_,std::move(data)});if(result.ok()){selection_.clear();for(std::size_t i=0;i<count;++i)selection_.insert(result.id+i);}}
    else send(control::UpdateMidiEvents{clipId_,std::move(draft)});
    syncControls();repaint();
}
bool MidiControllerView::keyPressed(const juce::KeyPress& key)
{
    if(key.getKeyCode()==juce::KeyPress::escapeKey){dragging_=false;draft_.clear();repaint();return true;}
    if(key.getKeyCode()==juce::KeyPress::deleteKey || key.getKeyCode()==juce::KeyPress::backspaceKey){eraseSelection();return true;}
    if((key.getModifiers().isCtrlDown() || key.getModifiers().isCommandDown()) && juce::CharacterFunctions::toLowerCase(static_cast<juce::juce_wchar>(key.getKeyCode()))=='a'){selection_.clear();for(const auto& e:events_)selection_.insert(e.id);syncControls();repaint();return true;}return false;
}
}
