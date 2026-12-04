#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/PluginAutomationLane.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
#include <cmath>
#include <opendaw/ui/TimelineGrid.h>
namespace opendaw::ui
{
PluginAutomationLane::PluginAutomationLane(control::CommandService& c):commands_(c)
{
    addAndMakeVisible(curveTools_);curveTools_.onCurve=[this](model::AutomationCurveType type){const auto n=parameterBox_.getSelectedId()-1;if(n<0 || n>=int(parameters_.size()) || segment_.index(points_)<0)return;const control::Command c=control::PluginTransaction{{control::SetPluginSegmentCurve{slot_,parameters_[n].id,segment_.first,segment_.last,type}}};if(onCommand)onCommand(c);else commands_.execute(c,revision_);refresh(channel_,start_);};
    setWantsKeyboardFocus(true);for(auto* p:std::initializer_list<juce::Component*>{&previousParameters_,&nextParameters_,&slotsBox_,&parameterBox_,&enabled_,&remove_})addAndMakeVisible(p);
    slotsBox_.onChange=[this]{if(!refreshing_){parameterOffset_=0;selectSlot();}};previousParameters_.onClick=[this]{if(parameterOffset_>=128){parameterOffset_-=128;selectSlot();}};nextParameters_.onClick=[this]{if(moreParameters_){parameterOffset_+=128;selectSlot();}};parameterBox_.onChange=[this]{if(!refreshing_)selectParameter();};enabled_.onClick=[this]{commit();};remove_.onClick=[this]{erase();};
}
void PluginAutomationLane::refresh(model::ObjectId channel,double start)
{
    if(selectionGeneration_!=commands_.projectGeneration()){selectionGeneration_=commands_.projectGeneration();segment_.clear();selected_=0;}
    start_=start;const auto revision=commands_.snapshot().revision;if(revision!=revision_)dragging_=false;revision_=revision;refreshing_=true;if(channel!=channel_){slot_=selected_=0;parameterOffset_=0;channel_=channel;}
    const auto old=slot_;slots_.clear();slotsBox_.clear(juce::dontSendNotification);for(const auto& s:commands_.pluginSlots().items)if(s.channel==channel_){slots_.push_back(s);slotsBox_.addItem(juce::String::fromUTF8(s.description.name.c_str())+" #"+juce::String(s.id),static_cast<int>(slots_.size()));if(s.id==old)slotsBox_.setSelectedId(static_cast<int>(slots_.size()),juce::dontSendNotification);}
    if(!slotsBox_.getSelectedId() && !slots_.empty())slotsBox_.setSelectedId(1,juce::dontSendNotification);refreshing_=false;selectSlot();
}
void PluginAutomationLane::selectPlugin(model::ObjectId slot)
{
    for(std::size_t i=0;i<slots_.size();++i)if(slots_[i].id==slot){slotsBox_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);selectSlot();return;}
}
void PluginAutomationLane::selectSlot()
{
    const auto i=slotsBox_.getSelectedId()-1;const auto previous=parameterBox_.getSelectedId()-1;const auto oldId=previous>=0 && previous<static_cast<int>(parameters_.size())?parameters_[previous].id:std::string{};refreshing_=true;parameterBox_.clear(juce::dontSendNotification);parameters_.clear();
    if(i>=0 && i<static_cast<int>(slots_.size()))
    {
        if(slot_!=slots_[i].id)parameterOffset_=0;slot_=slots_[i].id;auto page=commands_.pluginParameters(slot_,parameterOffset_,128);moreParameters_=page.nextOffset.has_value();for(auto& a:page.items)if(a.automatable)parameters_.push_back(std::move(a));previousParameters_.setEnabled(parameterOffset_!=0);nextParameters_.setEnabled(moreParameters_);
        for(const auto& a:slots_[i].parameters)if(std::none_of(parameters_.begin(),parameters_.end(),[&](const auto& p){return p.id==a.id;}))parameters_.push_back({a.id,a.name,a.value,true});
        for(std::size_t n=0;n<parameters_.size();++n){parameterBox_.addItem(parameters_[n].name,static_cast<int>(n+1));if(parameters_[n].id==oldId)parameterBox_.setSelectedId(static_cast<int>(n+1),juce::dontSendNotification);}if(!parameterBox_.getSelectedId() && !parameters_.empty())parameterBox_.setSelectedId(1,juce::dontSendNotification);
    }
    else slot_=0;refreshing_=false;selectParameter();
}
void PluginAutomationLane::selectParameter()
{
    points_.clear();enabled_.setToggleState(true,juce::dontSendNotification);const auto i=parameterBox_.getSelectedId()-1;
    if(i>=0 && i<static_cast<int>(parameters_.size()))
    {
        const auto& id=parameters_[i].id;if(selectionSlot_!=slot_ || selectionParameter_!=id){selected_=0;segment_.clear();selectionSlot_=slot_;selectionParameter_=id;}for(const auto& s:slots_)if(s.id==slot_)for(const auto& a:s.parameters)if(a.id==id)enabled_.setToggleState(a.automation.enabled,juce::dontSendNotification);
        for(std::size_t at=0;;){auto p=commands_.pluginPoints(slot_,id,at);points_.insert(points_.end(),p.items.begin(),p.items.end());if(!p.nextOffset)break;at=*p.nextOffset;}
    }
    if(std::none_of(points_.begin(),points_.end(),[&](const auto& p){return p.id==selected_;}))selected_=0;
    const auto segment=segment_.index(points_);if(segment<0)segment_.clear();curveTools_.select(segment>=0 && !parameters_[i].discrete?std::optional(points_[segment].curveType):std::nullopt);
    remove_.setEnabled(selected_!=0);repaint();
}
void PluginAutomationLane::commit()
{
    const auto i=parameterBox_.getSelectedId()-1;if(i<0 || i>=static_cast<int>(parameters_.size()))return;const auto& p=parameters_[i];control::PluginTransaction tx;
    bool stored=false;for(const auto& s:slots_)if(s.id==slot_)for(const auto& a:s.parameters)if(a.id==p.id)stored=true;
    if(!stored)tx.edits.push_back(control::SetPluginParameter{slot_,p.id,p.name,p.value});
    std::sort(points_.begin(),points_.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});tx.edits.push_back(control::SetPluginCurve{slot_,p.id,enabled_.getToggleState(),true,points_});
    const auto r=onCommand?onCommand(tx):commands_.execute(tx,revision_);if(!r.ok())juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,l10n::tr("automation.plugin"),l10n::errorText(r.error));refresh(channel_,start_);
}
void PluginAutomationLane::resized(){curveTools_.setBounds(184,34,std::min(228,std::max(0,getWidth()-196)),28);auto r=getLocalBounds().removeFromTop(30).reduced(4);slotsBox_.setBounds(r.removeFromLeft(250));previousParameters_.setBounds(8,60,78,24);nextParameters_.setBounds(94,60,78,24);parameterBox_.setBounds(r.removeFromLeft(300));enabled_.setBounds(r.removeFromLeft(130));remove_.setBounds(r.removeFromLeft(140));}
model::Tick PluginAutomationLane::tickAt(float x) const{return std::clamp(static_cast<model::Tick>(std::llround((timeline_?timeline_->tick(x):start_+(x-184)*960/quarterPixels_)/960))*960,model::Tick{},model::maxTimelineTicks);}
double PluginAutomationLane::valueAt(float y) const{return std::clamp(1-(y-70)/std::max(1.0,double(getHeight()-95)),0.0,1.0);}
juce::Point<float> PluginAutomationLane::position(const model::AutomationPoint& p) const{return {float(timeline_?double(juce::roundToInt(timeline_->x(double(p.tick)))):184+(p.tick-start_)*quarterPixels_/960),float(70+(1-p.value)*(getHeight()-95))};}
void PluginAutomationLane::paint(juce::Graphics& g)
{
    g.fillAll(theme::panel);g.setColour(theme::muted);g.setFont(juce::FontOptions(11));g.drawText("Plugin 0..1",8,40,170,18,juce::Justification::centredLeft);g.drawText(juce::String::fromUTF8("Doppelklick: Punkt | Ziehen: Zeit/Wert | Entf: löschen | Song-Ticks / 960 PPQ"),8,getHeight()-20,getWidth()-16,18,juce::Justification::centredLeft);
    const auto area=juce::Rectangle<int>(184,70,timeline_?int(timeline_->width()):std::max(1,getWidth()-196),std::max(1,getHeight()-95));g.setColour(theme::background);g.fillRect(area);juce::Graphics::ScopedSaveState save(g);g.reduceClipRegion(area.expanded(0,4));
    TimelineTransform standalone(quarterPixels_);standalone.setGeometry(184,area.getWidth());standalone.setStart(start_);drawTimelineGrid(g,commands_,timeline_?*timeline_:standalone,area,area.getY(),14);
    if(playhead_>=0){g.setColour(juce::Colours::orange);g.drawVerticalLine(juce::roundToInt(timeline_?timeline_->x(playhead_):184+(playhead_-start_)*quarterPixels_/960),float(area.getY()),float(area.getBottom()));}
    auto points=points_;if(dragging_)for(auto& p:points)if(p.id==selected_)p=preview_;std::sort(points.begin(),points.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});drawAutomationSegments(g,points,[&](const auto& p){return position(p);},area,enabled_.getToggleState()?theme::accent:theme::muted,segment_,parameterBox_.getSelectedId()>0 && parameters_[parameterBox_.getSelectedId()-1].discrete);for(const auto& p:points){const auto xy=position(p);g.setColour(p.id==selected_?theme::text:theme::accent);g.fillEllipse(xy.x-4,xy.y-4,8,8);}
}
void PluginAutomationLane::mouseDown(const juce::MouseEvent& e){grabKeyboardFocus();if(timeline_)timeline_->manual();if(timeline_ && e.mods.isMiddleButtonDown()){panning_=true;panX_=e.x;panStart_=timeline_->start();return;}dragging_=false;selected_=0;segment_.clear();for(const auto& p:points_)if(position(p).getDistanceFrom(e.position)<9){selected_=p.id;preview_=p;dragging_=true;break;}if(!selected_)segment_=hitAutomationSegment(points_,[&](const auto& p){return position(p);},{184,70,timeline_?int(timeline_->width()):std::max(1,getWidth()-196),std::max(1,getHeight()-95)},e.position);const auto index=segment_.index(points_);curveTools_.select(index>=0 && parameterBox_.getSelectedId()>0 && !parameters_[parameterBox_.getSelectedId()-1].discrete?std::optional(points_[index].curveType):std::nullopt);remove_.setEnabled(selected_!=0);if(e.mods.isPopupMenu())erase();repaint();}
void PluginAutomationLane::mouseDoubleClick(const juce::MouseEvent& e){if(e.x<184 || e.y<70)return;points_.push_back(model::automationPointForInsert(points_,0,tickAt(e.position.x),valueAt(e.position.y)));dragging_=false;commit();}
void PluginAutomationLane::mouseDrag(const juce::MouseEvent& e){if(panning_ && timeline_){timeline_->setStart(panStart_-(e.x-panX_)/timeline_->scale());return;}if(dragging_){preview_.tick=tickAt(e.position.x);preview_.value=valueAt(e.position.y);repaint();}}
void PluginAutomationLane::mouseUp(const juce::MouseEvent& e){panning_=false;if(!dragging_)return;dragging_=false;if(e.mouseWasDraggedSinceMouseDown()){for(auto& p:points_)if(p.id==selected_)p=preview_;commit();}}
void PluginAutomationLane::erase(){if(!selected_)return;std::erase_if(points_,[&](const auto& p){return p.id==selected_;});selected_=0;commit();}
void PluginAutomationLane::mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& w)
{if(onWheel){onWheel(e,w);return;}if(!timeline_)return;timeline_->manual();if(e.mods.isCtrlDown()||e.mods.isCommandDown())timeline_->zoom(timeline_->quarterPixels()+w.deltaY*40,e.position.x);else if(e.mods.isShiftDown() || std::abs(w.deltaX)>std::abs(w.deltaY))timeline_->scrollPixels(-(w.deltaX!=0?w.deltaX:w.deltaY)*240);}
bool PluginAutomationLane::keyPressed(const juce::KeyPress& key){if(key.getKeyCode()==juce::KeyPress::deleteKey || key.getKeyCode()==juce::KeyPress::backspaceKey){erase();return true;}return false;}
bool PluginAutomationLane::runCurveSmokeTest()
{
    if(!slot_ || parameters_.empty())return false;
    auto param=std::find_if(parameters_.begin(),parameters_.end(),[](const auto& p){return !p.discrete;});if(param==parameters_.end())return false;
    parameterBox_.setSelectedId(int(param-parameters_.begin())+1,juce::dontSendNotification);selectParameter();points_={{0,0,.1},{0,3840,.9}};commit();
    if(points_.size()!=2 || !curveTools_.allDisabled())return false;const auto first=points_[0].id,last=points_[1].id;
    auto event=[this](juce::Point<float> p){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p,juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,this,this,juce::Time::getCurrentTime(),p,juce::Time::getCurrentTime(),1,false);};
    for(unsigned type=0;type<model::automationCurveTypeCount;++type)
    {
        mouseDown(event(position({0,1920,.1+.8*model::automationShape(points_[0].curveType,.5)})));if(segment_.first!=first || segment_.last!=last || selected_)return false;
        auto* button=dynamic_cast<juce::Button*>(curveTools_.getChildComponent(int(type)));if(!button || !button->isEnabled())return false;button->onClick();if(points_[0].curveType!=static_cast<model::AutomationCurveType>(type) || !button->getToggleState())return false;
    }
    mouseDown(event(position(points_[0])));if(!selected_ || !curveTools_.allDisabled())return false;return true;
}

bool PluginAutomationLane::matchesMcpState() const
{const auto i=parameterBox_.getSelectedId()-1;if(i<0 || i>=int(parameters_.size()) || revision_!=commands_.snapshot().revision)return false;std::vector<model::AutomationPoint> expected;for(std::size_t at=0;;){auto p=commands_.pluginPoints(slot_,parameters_[i].id,at,128);if(!p.result.ok())return false;expected.insert(expected.end(),p.items.begin(),p.items.end());if(!p.nextOffset)break;at=*p.nextOffset;}return expected==points_;}

}
