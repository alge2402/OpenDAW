#include <opendaw/ui/Localization.h>
#include <opendaw/ui/TrackAutomationView.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/TimelineGrid.h>
#include <opendaw/ui/ChannelColours.h>
#include <algorithm>
#include <cmath>
#include <iostream>
namespace opendaw::ui
{
TrackAutomationView::TrackAutomationView(control::CommandService& api):commands_(api),pluginLane_(api)
{
    startTimerHz(20);
    addAndMakeVisible(curveTools_);curveTools_.onCurve=[this](model::AutomationCurveType type){if(segment_.index(points_[selectedLane_])>=0)send(control::SetAutomationSegmentCurve{channel_,static_cast<model::AutomationTarget>(selectedLane_),segment_.first,segment_.last,type});};
    addChildComponent(masterLabel_);masterLabel_.setText(l10n::tr("hotfix.automation.master"),juce::dontSendNotification);
    addChildComponent(pluginLane_);addAndMakeVisible(pluginMode_);pluginMode_.onClick=[this]{pluginLane_.setVisible(pluginMode_.getToggleState());if(inline_ && onInlineViewChanged)onInlineViewChanged(inlineVisible_,pluginMode_.getToggleState());refresh();};pluginLane_.onCommand=[this](const control::Command& c){return onCommand?onCommand(c):commands_.execute(c,revision_);};
    setWantsKeyboardFocus(true);for(auto* c:std::initializer_list<juce::Component*>{&channelBox_,&copy_,&paste_,&delete_,&close_})addAndMakeVisible(c);
    const l10n::Text names[]{"Volume",l10n::tr("automation.pan"),"Mute"};for(unsigned n=0;n<3;++n){visible_[n].setButtonText(names[n]);enabled_[n].setButtonText(l10n::tr("common.active"));addAndMakeVisible(visible_[n]);addAndMakeVisible(enabled_[n]);visible_[n].onClick=[this,n]{if(inline_){inlineVisible_[n]=visible_[n].getToggleState();if(onInlineViewChanged)onInlineViewChanged(inlineVisible_,pluginMode_.getToggleState());resized();repaint();return;}send(control::SetAutomationLane{channel_,static_cast<model::AutomationTarget>(n),info_.enabled[n],visible_[n].getToggleState()});};enabled_[n].onClick=[this,n]{send(control::SetAutomationLane{channel_,static_cast<model::AutomationTarget>(n),enabled_[n].getToggleState(),info_.visible[n]});};}
    channelBox_.onChange=[this]{const auto n=channelBox_.getSelectedId()-1;if(n>=0 && n<static_cast<int>(channels_.size()))setChannel(channels_[n]);};copy_.onClick=[this]{copy();};paste_.onClick=[this]{paste();};delete_.onClick=[this]{erase();};close_.onClick=[this]{if(onClose)onClose();};refresh();
}
void TrackAutomationView::configureInline(model::ObjectId id,std::array<bool,3> visible,bool plugins)
{
    if(inline_ && id==channel_ && visible==inlineVisible_ && plugins==pluginMode_.getToggleState())return;
    pluginLane_.onWheel=[this](const auto& event,const auto& wheel){mouseWheelMove(event.getEventRelativeTo(this),wheel);};
    inline_=true;inlineVisible_=visible;pluginMode_.setToggleState(plugins,juce::dontSendNotification);pluginLane_.setVisible(plugins);channelBox_.setVisible(false);setChannel(id);
}
void TrackAutomationView::bindTimeline(TimelineTransform* view){timeline_=view;pluginLane_.bindTimeline(view);timelineChanged();}
void TrackAutomationView::timelineChanged(){if(timeline_){start_=timeline_->start();quarterPixels_=timeline_->quarterPixels();}repaint();pluginLane_.repaint();}
void TrackAutomationView::mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& w)
{
    if(onWheel && !timeline_){onWheel(e,w);return;}
    if(!timeline_)return;timeline_->manual();
    if(e.mods.isCtrlDown()||e.mods.isCommandDown())timeline_->zoom(timeline_->quarterPixels()+w.deltaY*40,e.position.x);
    else if(e.mods.isShiftDown() || std::abs(w.deltaX)>std::abs(w.deltaY))timeline_->scrollPixels(-(w.deltaX!=0?w.deltaX:w.deltaY)*240);
}
void TrackAutomationView::setChannel(model::ObjectId id){if(id!=channel_){selected_=0;segment_.clear();dragging_=false;range_.reset();rangeDragging_=false;}channel_=id;refresh();}
control::Result TrackAutomationView::send(control::MixerEdit edit)
{
    const control::Command command=control::MixerTransaction{{std::move(edit)}};const auto r=onCommand?onCommand(command):commands_.execute(command,revision_);refresh();return r;
}
void TrackAutomationView::refresh()
{
    if(selectionGeneration_!=commands_.projectGeneration()){selectionGeneration_=commands_.projectGeneration();segment_.clear();selected_=0;}
    if(revision_!=commands_.snapshot().revision)dragging_=false;revision_=commands_.snapshot().revision;const auto info=commands_.channelAutomation(channel_,revision_);if(!info.result.ok()){channel_=0;info_=commands_.channelAutomation(0).info;}else info_=info.info;
    channelBox_.clear(juce::dontSendNotification);channels_={0};channelBox_.addItem("MASTER Automation",1);if(!channel_)channelBox_.setSelectedId(1,juce::dontSendNotification);
    if(channel_)info_.colour=groupColour(*commands_.clusterProject(),channel_).getARGB();
    for(std::size_t at=0;;){const auto page=commands_.tracks(at,128,revision_);if(!page.result.ok())break;for(const auto& t:page.items){channels_.push_back(t.id);const auto n=static_cast<int>(channels_.size());channelBox_.addItem(juce::String::fromUTF8(t.name.c_str()),n);if(t.id==channel_)channelBox_.setSelectedId(n,juce::dontSendNotification);}if(!page.nextOffset)break;at=*page.nextOffset;}
    for(unsigned n=0;n<3;++n)
    {
        points_[n].clear();if(n<(channel_?3u:2u))for(std::size_t at=0;;){const auto p=commands_.automationPoints(channel_,static_cast<model::AutomationTarget>(n),at,128,revision_);if(!p.result.ok())break;points_[n].insert(points_[n].end(),p.items.begin(),p.items.end());if(!p.nextOffset)break;at=*p.nextOffset;}
        visible_[n].setEnabled(channel_ || n<2);visible_[n].setToggleState(laneVisible(n),juce::dontSendNotification);enabled_[n].setToggleState(info_.enabled[n],juce::dontSendNotification);
    }
    if(pluginMode_.getToggleState())pluginLane_.refresh(channel_,timeline_?timeline_->start():start_);
    const auto selectedSegment=segment_.index(points_[selectedLane_]);if(selectedSegment<0)segment_.clear();curveTools_.setVisible(getHeight()>=120 && (inline_ || !pluginMode_.getToggleState()));curveTools_.select(selectedSegment>=0 && selectedLane_<2?std::optional(points_[selectedLane_][selectedSegment].curveType):std::nullopt);
    bool found=false;for(const auto& p:points_)for(const auto& a:p)if(a.id==selected_)found=true;if(!found)selected_=0;delete_.setEnabled(selected_!=0);copy_.setEnabled(selected_!=0 || range_.has_value());delete_.setEnabled(selected_!=0 || range_.has_value());paste_.setEnabled(clipboard_.has_value() || !rangeClipboard_.empty());resized();repaint();
}
juce::Rectangle<int> TrackAutomationView::laneBounds(unsigned lane) const
{
    int row=0,total=0;for(unsigned n=0;n<(channel_?3u:2u);++n)if(laneVisible(n)){if(n<lane)++row;++total;}
    if(!laneVisible(lane) || total==0)return {};const int top=getHeight()<120?34:68;
    const auto h=std::max(4,(getHeight()-top-22-(inline_ && pluginMode_.getToggleState()?std::max(110,(getHeight()-70)/2):0))/total);
    const auto left=timeline_?juce::roundToInt(timeline_->left()):184;
    return {left,top+row*h,timeline_?int(timeline_->width()):std::max(1,getWidth()-196),h-3};
}
int TrackAutomationView::laneAt(int y) const{for(unsigned n=0;n<(channel_?3u:2u);++n){const auto bounds=laneBounds(n);if(!bounds.isEmpty() && y>=bounds.getY() && y<bounds.getBottom())return static_cast<int>(n);}return -1;}
model::Tick TrackAutomationView::tickAt(int x) const{const auto raw=std::max(0.0,timeline_?timeline_->tick(double(x)):start_+(x-184)*model::ticksPerQuarter/quarterPixels_);const auto step=model::ticksPerBeat(commands_.musicalMeter(static_cast<model::Tick>(raw)));return std::clamp(static_cast<model::Tick>(std::llround(raw/step))*step,model::Tick{0},model::maxTimelineTicks);}
double TrackAutomationView::valueAt(unsigned lane,int y) const{const auto r=laneBounds(lane);const auto v=std::clamp(1.0-(y-r.getY())/double(r.getHeight()),0.0,1.0);return lane==0?v*2:lane==1?v*2-1:v>=.5?1:0;}
juce::Point<float> TrackAutomationView::position(unsigned lane,const model::AutomationPoint& p) const{const auto r=laneBounds(lane);const auto v=lane==0?p.value/2:lane==1?(p.value+1)/2:p.value;return {float(songX(double(p.tick))),float(r.getBottom()-v*r.getHeight())};}
void TrackAutomationView::paint(juce::Graphics& g)
{
    g.fillAll(theme::panel);g.setFont(juce::FontOptions(11));const l10n::Text names[]{"Volume",l10n::tr("automation.pan"),"Mute (diskret)"};bool any=false;
    for(unsigned n=0;n<(channel_?3u:2u);++n)
    {
        const auto r=laneBounds(n);if(r.isEmpty())continue;any=true;g.setColour(theme::background);g.fillRect(r);
        if(range_ && n==selectedLane_){const auto first=std::min(range_->first,range_->second),last=std::max(range_->first,range_->second);g.setColour(theme::accent.withAlpha(.18f));g.fillRect(juce::Rectangle<float>(float(songX(first)),float(r.getY()),float(std::max(1.,songX(last)-songX(first))),float(r.getHeight())).getIntersection(r.toFloat()));}
        g.setColour(theme::muted);g.drawText(names[n],8,r.getY(),std::max(0,r.getX()-16),20,juce::Justification::centredLeft);
        TimelineTransform standalone(quarterPixels_);standalone.setGeometry(184,r.getWidth());standalone.setStart(start_);
        drawTimelineGrid(g,commands_,timeline_?*timeline_:standalone,r,r.getY(),14);
        if(playhead_>=0){const auto x=juce::roundToInt(songX(playhead_));if(r.contains(x,r.getY())){g.setColour(juce::Colours::orange);g.drawVerticalLine(x,float(r.getY()),float(r.getBottom()));}}
        juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(r.expanded(0,4));auto display=points_[n];if(dragging_ && selectedLane_==n){if(copyDrag_)display.push_back(preview_);else for(auto& p:display)if(p.id==selected_)p=preview_;std::sort(display.begin(),display.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});}
        drawAutomationSegments(g,display,[&](const auto& p){return position(n,p);},r,info_.enabled[n]?channelColour(channel_,info_.colour):theme::muted,n==selectedLane_?segment_:AutomationSegmentSelection{},n==2);
        for(const auto& a:display){const auto p=position(n,a);g.setColour(a.id==selected_?theme::text:channelColour(channel_,info_.colour));g.fillEllipse(p.x-3,p.y-3,6,6);}
    }
    g.setColour(theme::muted);g.drawText(any?l10n::Localization::instance().translate("cluster.sync.rangeHint"):"Lanes oben einblenden. Automation folgt der globalen Songposition, auch in Session.",8,getHeight()-20,getWidth()-16,18,juce::Justification::centredLeft);g.setColour(theme::line);g.drawRect(getLocalBounds());
}
void TrackAutomationView::resized()
{
    const bool compact=getHeight()<120;
    curveTools_.setVisible(!compact && (inline_ || !pluginMode_.getToggleState()));
    curveTools_.setBounds(184,34,std::min(228,std::max(0,getWidth()-196)),28);
    auto row=getLocalBounds().removeFromTop(30).reduced(4,2);close_.setBounds(row.removeFromRight(30));
    masterLabel_.setVisible(inline_ && !channel_);masterLabel_.setBounds(row.removeFromLeft(inline_ && !channel_?180:0));channelBox_.setBounds(row.removeFromLeft(inline_?0:180));
    pluginMode_.setBounds(row.removeFromLeft(160));
    if(inline_){const auto h=std::max(110,(getHeight()-70)/2);pluginLane_.setBounds(0,getHeight()-h-20,getWidth(),h);}else pluginLane_.setBounds(getLocalBounds().withTrimmedTop(32));
    for(unsigned n=0;n<3;++n){visible_[n].setVisible(channel_ || n<2);visible_[n].setBounds(row.removeFromLeft(channel_ || n<2?100:0));}
    if(row.getWidth()<264 && !compact)row=juce::Rectangle<int>(420,34,std::max(0,getWidth()-424),28);
    for(auto* button:{&copy_,&paste_,&delete_}){button->setBounds(row.removeFromLeft(88));button->setVisible(button->getWidth()>=60);}
    for(unsigned n=0;n<3;++n){const auto r=laneBounds(n);enabled_[n].setVisible((inline_ || !pluginMode_.getToggleState()) && r.getHeight()>=40);if(!r.isEmpty())enabled_[n].setBounds(8,r.getY()+20,std::min(110,std::max(0,r.getX()-16)),20);}
}
void TrackAutomationView::mouseDown(const juce::MouseEvent& e){grabKeyboardFocus();if(timeline_)timeline_->manual();if(timeline_ && e.mods.isMiddleButtonDown()){panning_=true;panX_=e.x;panStart_=timeline_->start();return;}dragging_=false;const auto lane=laneAt(e.y);if(lane<0 || e.x<laneBounds(static_cast<unsigned>(lane)).getX())return;selectedLane_=static_cast<unsigned>(lane);pasteTick_=tickAt(e.x);if(e.mods.isShiftDown()){rangeDragging_=true;range_=std::make_pair(pasteTick_,pasteTick_);selected_=0;segment_.clear();repaint();return;}range_.reset();selected_=0;segment_.clear();for(const auto& a:points_[selectedLane_])if(position(selectedLane_,a).getDistanceFrom(e.position)<9){selected_=a.id;preview_=a;dragging_=true;copyDrag_=e.mods.isCtrlDown() || e.mods.isCommandDown();break;}if(!selected_ && selectedLane_<2)segment_=hitAutomationSegment(points_[selectedLane_],[&](const auto& p){return position(selectedLane_,p);},laneBounds(selectedLane_),e.position);refresh();}
void TrackAutomationView::mouseDoubleClick(const juce::MouseEvent& e){const auto lane=laneAt(e.y);if(lane>=0 && e.x>=laneBounds(static_cast<unsigned>(lane)).getX()){dragging_=false;selectedLane_=static_cast<unsigned>(lane);const auto r=send(control::AddAutomationPoint{channel_,static_cast<model::AutomationTarget>(lane),tickAt(e.x),valueAt(selectedLane_,e.y)});if(r.ok()){selected_=r.id;refresh();}}}
void TrackAutomationView::mouseDrag(const juce::MouseEvent& e){if(rangeDragging_ && range_){range_->second=tickAt(e.x);repaint();return;}if(panning_ && timeline_){timeline_->setStart(panStart_-(e.x-panX_)/timeline_->scale());return;}if(dragging_ && e.mouseWasDraggedSinceMouseDown()){preview_.tick=tickAt(e.x);preview_.value=valueAt(selectedLane_,e.y);repaint();}}
void TrackAutomationView::mouseUp(const juce::MouseEvent& e){panning_=false;if(rangeDragging_){rangeDragging_=false;refresh();return;}if(!dragging_)return;dragging_=false;if(!e.mouseWasDraggedSinceMouseDown())return;if(commands_.snapshot().revision!=revision_){refresh();return;}if(copyDrag_)send(control::CopyAutomationPoint{channel_,static_cast<model::AutomationTarget>(selectedLane_),selected_,preview_.tick});else send(control::EditAutomationPoint{channel_,static_cast<model::AutomationTarget>(selectedLane_),selected_,preview_.tick,preview_.value});}
void TrackAutomationView::erase(){if(range_){send(control::DeleteAutomationRange{channel_,static_cast<model::AutomationTarget>(selectedLane_),std::min(range_->first,range_->second),std::max(range_->first,range_->second)});return;}if(selected_)send(control::DeleteAutomationPoint{channel_,static_cast<model::AutomationTarget>(selectedLane_),selected_});}
void TrackAutomationView::copy(){if(range_){rangeClipboard_.clear();clipboard_.reset();rangeTarget_=static_cast<model::AutomationTarget>(selectedLane_);const auto first=std::min(range_->first,range_->second),last=std::max(range_->first,range_->second);rangeLength_=last-first;for(const auto& a:points_[selectedLane_])if(a.tick>=first && a.tick<=last)rangeClipboard_.push_back({a.tick-first,a.value,a.curveType,a.curveAmount});paste_.setEnabled(!rangeClipboard_.empty());return;}rangeClipboard_.clear();for(const auto& a:points_[selectedLane_])if(a.id==selected_){clipboard_=std::make_pair(static_cast<model::AutomationTarget>(selectedLane_),a);paste_.setEnabled(true);}}
void TrackAutomationView::cut(){copy();if(!rangeClipboard_.empty() || clipboard_)erase();}
void TrackAutomationView::paste(){if(!rangeClipboard_.empty()){auto points=rangeClipboard_;for(auto& p:points)p.tick+=pasteTick_;send(control::ReplaceAutomationRange{channel_,rangeTarget_,pasteTick_,pasteTick_+rangeLength_,std::move(points)});return;}if(clipboard_)send(control::AddAutomationPoint{channel_,clipboard_->first,pasteTick_,clipboard_->second.value,clipboard_->second.curveType,clipboard_->second.curveAmount});}
bool TrackAutomationView::keyPressed(const juce::KeyPress& key){if(timeline_ && (key.getKeyCode()==juce::KeyPress::pageUpKey || key.getKeyCode()==juce::KeyPress::pageDownKey || key.getKeyCode()==juce::KeyPress::homeKey)){timeline_->manual();if(key.getKeyCode()==juce::KeyPress::homeKey)timeline_->setStart(0);else timeline_->scrollPixels((key.getKeyCode()==juce::KeyPress::pageUpKey?-1:1)*timeline_->width()*.8);return true;}const auto modified=key.getModifiers().isCtrlDown() || key.getModifiers().isCommandDown();if(modified && (key.getKeyCode()=='X' || key.getKeyCode()=='x')){cut();return true;}if(modified && (key.getKeyCode()=='C' || key.getKeyCode()=='c')){copy();return true;}if(modified && (key.getKeyCode()=='V' || key.getKeyCode()=='v')){paste();return true;}if(key.getKeyCode()==juce::KeyPress::deleteKey || key.getKeyCode()==juce::KeyPress::backspaceKey){erase();return true;}return false;}
bool TrackAutomationView::runSmokeTest(model::ObjectId id)
{
    setChannel(id);for(unsigned n=0;n<3;++n)send(control::SetAutomationLane{id,static_cast<model::AutomationTarget>(n),true,true});
    auto event=[this](juce::Point<float> p,bool drag,bool ctrl=false){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p,juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier|(ctrl?juce::ModifierKeys::ctrlModifier:0)),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),p,juce::Time::getCurrentTime(),1,drag);};
    const auto r=laneBounds(0);mouseDoubleClick(event({212.0f,float(r.getCentreY())},false));if(points_[0].empty())return false;const auto p=position(0,points_[0][0]);const auto revision=commands_.snapshot().revision;
    mouseDown(event(p,false));mouseDrag(event(p.translated(28,-3),true));if(commands_.snapshot().revision!=revision)return false;mouseUp(event(p.translated(28,-3),true));if(commands_.snapshot().revision!=revision+1)return false;
    mouseDown(event(position(0,points_[0][0]),false,true));mouseDrag(event(position(0,points_[0][0]).translated(28,0),true,true));mouseUp(event(position(0,points_[0][0]).translated(28,0),true,true));if(points_[0].size()!=2)return false;selectedLane_=0;selected_=points_[0][0].id;erase();return points_[0].size()==1;
}
bool TrackAutomationView::runRangeSmokeTest(model::ObjectId id)
{
    setChannel(id);selectedLane_=0;
    if(!send(control::AddAutomationPoint{id,model::AutomationTarget::volume,960,.25,model::AutomationCurveType::sCurve}).ok() || !send(control::AddAutomationPoint{id,model::AutomationTarget::volume,1920,.75}).ok())return false;
    range_=std::make_pair(model::Tick(960),model::Tick(1920));copy();
    if(rangeClipboard_.size()!=2 || rangeClipboard_[0].curveType!=model::AutomationCurveType::sCurve)return false;
    cut();if(!points_[0].empty())return false;
    const auto r=onCommand?onCommand(control::Undo{}):commands_.execute(control::Undo{});refresh();if(!r.ok() || points_[0].size()!=2)return false;
    range_.reset();pasteTick_=3840;paste();
    return std::any_of(points_[0].begin(),points_[0].end(),[](const auto& p){return p.tick==3840 && p.value==.25 && p.curveType==model::AutomationCurveType::sCurve;});
}
bool TrackAutomationView::runCurveSmokeTest()
{
    setChannel(0);selectedLane_=0;send(control::SetAutomationLane{0,model::AutomationTarget::volume,true,true});
    const auto a=send(control::AddAutomationPoint{0,model::AutomationTarget::volume,0,.2}).id;
    const auto b=send(control::AddAutomationPoint{0,model::AutomationTarget::volume,3840,1.8}).id;
    if(!a || !b || !curveTools_.allDisabled())return false;
    auto event=[this](juce::Point<float> p){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p,juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,this,this,juce::Time::getCurrentTime(),p,juce::Time::getCurrentTime(),1,false);};
    for(unsigned type=0;type<model::automationCurveTypeCount;++type)
    {
        model::AutomationPoint mid{0,1920,.2+1.6*model::automationShape(points_[0][0].curveType,.5)};
        mouseDown(event(position(0,mid)));if(segment_.first!=a || segment_.last!=b || selected_)return false;
        const auto before=points_[0];auto* button=dynamic_cast<juce::Button*>(curveTools_.getChildComponent(int(type)));if(!button || !button->isEnabled())return false;button->onClick();
        if(!button->getToggleState() || points_[0][0].curveType!=static_cast<model::AutomationCurveType>(type))return false;
        for(std::size_t i=0;i<before.size();++i)if(points_[0][i].id!=before[i].id || points_[0][i].tick!=before[i].tick || points_[0][i].value!=before[i].value)return false;
    }
    setTimelineScale(56);setTimeline(480);setSize(420,220);resized();if(curveTools_.getRight()>getWidth() || curveTools_.getNumChildComponents()!=6)return false;
    mouseDown(event(position(0,points_[0][1])));if(!selected_ || !curveTools_.allDisabled())return false;
    setTimeline(0);setTimelineScale(28);
    // The MCP drag driver must use the same transform as the visible editor.
    // A standalone 28px quarter is less than half a beat at these shared zooms.
    TimelineTransform shared(84);shared.setGeometry(184,std::max(1,getWidth()-196));
    auto* previousTimeline=timeline_;
    struct RestoreTimeline{TrackAutomationView& view;TimelineTransform* previous;~RestoreTimeline(){view.bindTimeline(previous);}} restore{*this,previousTimeline};
    bindTimeline(&shared);
    for(const auto left:{64.,184.})for(const auto zoom:{84.,112.})
    {
        shared.setGeometry(left,std::max(1.,getWidth()-left-12));
        shared.zoom(zoom,shared.left());shared.setStart(0);
        const auto original=points_[0];const auto point=original.front();
        if(!editMcpPointForTest(point.id))return false;
        const auto moved=std::find_if(points_[0].begin(),points_[0].end(),[&](const auto& p){return p.id==point.id;});
        if(moved==points_[0].end() || moved->tick!=point.tick+model::ticksPerQuarter || moved->curveType!=point.curveType)return false;
        const auto undone=onCommand?onCommand(control::Undo{}):commands_.execute(control::Undo{});refresh();
        if(!undone.ok() || points_[0]!=original)return false;
    }
    return true;
}

bool TrackAutomationView::matchesMcpState() const
{
    if(revision_!=commands_.snapshot().revision)return false;if(pluginMode_.getToggleState())return pluginLane_.matchesMcpState();
    for(unsigned n=0;n<(channel_?3u:2u);++n){std::vector<model::AutomationPoint> expected;for(std::size_t at=0;;){auto p=commands_.automationPoints(channel_,static_cast<model::AutomationTarget>(n),at,128);if(!p.result.ok())return false;expected.insert(expected.end(),p.items.begin(),p.items.end());if(!p.nextOffset)break;at=*p.nextOffset;}if(expected!=points_[n])return false;}return true;
}
bool TrackAutomationView::editMcpPointForTest(model::ObjectId id)
{
    std::cerr<<"MCP_DRAG_STATE requested="<<id<<" channel="<<channel_<<" points="<<points_[0].size()<<" revision="<<revision_<<std::endl;for(const auto& point:points_[0])std::cerr<<"MCP_DRAG_POINT id="<<point.id<<" tick="<<point.tick<<std::endl;
    for(const auto& p:points_[0])if(p.id==id)
    {
        const auto before=p;const auto at=position(0,p);
        const juce::Point<float> to{float(songX(double(before.tick+model::ticksPerQuarter))),at.y-5};
        std::cout<<"MCP_DRAG point_x="<<at.x<<" lane_left="<<laneBounds(0).getX()<<" timeline_left="<<(timeline_?timeline_->left():184)<<" target_x="<<to.x<<std::endl;
        auto event=[&](juce::Point<float> point,bool drag){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point,juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,this,this,juce::Time::getCurrentTime(),at,juce::Time::getCurrentTime(),1,drag);};
        mouseDown(event(at,false));std::cerr<<"MCP_DRAG_DOWN selected="<<selected_<<" dragging="<<dragging_<<" x="<<at.x<<" y="<<at.y<<" lane="<<selectedLane_<<std::endl;mouseDrag(event(to,true));mouseUp(event(to,true));std::cerr<<"MCP_DRAG_UP revision="<<commands_.snapshot().revision<<" channel="<<channel_<<std::endl;for(const auto& v:commands_.automationPoints(channel_,model::AutomationTarget::volume).items)if(v.id==id)return v.tick!=before.tick && v.curveType==before.curveType;return false;
    }return false;
}

}
