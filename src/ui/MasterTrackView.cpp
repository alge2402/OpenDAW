#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MasterTrackView.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
#include <cmath>

namespace opendaw::ui
{
MasterTrackView::MasterTrackView(control::CommandService& commands):commands_(commands)
{
    enabled_.setButtonText(l10n::tr("common.active"));deletePoint_.setButtonText(l10n::tr("automation.delete_point"));
    addAndMakeVisible(curveTools_);curveTools_.onCurve=[this](model::AutomationCurveType type){if(segment_.index(points_)>=0)send(control::MixerTransaction{{control::SetAutomationSegmentCurve{0,static_cast<model::AutomationTarget>(parameter()),segment_.first,segment_.last,type}}});};
    setWantsKeyboardFocus(true); setTitle("Master-Spur und Automationseditor");
    for(auto* c:std::initializer_list<juce::Component*>{&volume_,&pan_,&mode_,&enabled_,&deletePoint_,&effectList_,&effectName_,&effectIdentifier_,&bypass_,&addFx_,&applyFx_,&removeFx_,&upFx_,&downFx_}) addAndMakeVisible(c);
    volume_.setRange(0,2,0.001); pan_.setRange(-1,1,0.001);
    for(auto* slider:{&volume_,&pan_}) {slider->setSliderStyle(l10n::Slider::IncDecButtons);slider->setTextBoxStyle(l10n::Slider::TextBoxLeft,false,116,26);}
    volume_.setTextValueSuffix(" Gain");pan_.setTextValueSuffix(" Pan");
    volume_.setTitle(juce::String::fromUTF8("Master-Lautstärke, linearer Gain"));pan_.setTitle("Master-Panorama");
    volume_.onDragStart=[this]{volumeEditing_=true;};
    volume_.onValueChange=[this]{if(!volumeEditing_)send(control::SetMasterParameter{model::MasterParameter::volume,volume_.getValue()});};
    volume_.onDragEnd=[this]{volumeEditing_=false;send(control::SetMasterParameter{model::MasterParameter::volume,volume_.getValue()});};
    pan_.onDragStart=[this]{panEditing_=true;};
    pan_.onValueChange=[this]{if(!panEditing_)send(control::SetMasterParameter{model::MasterParameter::pan,pan_.getValue()});};
    pan_.onDragEnd=[this]{panEditing_=false;send(control::SetMasterParameter{model::MasterParameter::pan,pan_.getValue()});};
    mode_.addItem(l10n::tr("automation.volume"),1);mode_.addItem(l10n::tr("automation.pan"),2);mode_.addItem("Effekt-Slots",3);
    mode_.setSelectedId(1,juce::dontSendNotification);mode_.setTitle("Master-Automationsziel oder Effekt-Slots");
    mode_.onChange=[this]{selectedPoint_=0;segment_.clear();refresh();};
    enabled_.onClick=[this]{send(control::SetMasterAutomationEnabled{parameter(),enabled_.getToggleState()});};
    deletePoint_.onClick=[this]{deletePoint();};
    effectName_.setTextToShowWhenEmpty(l10n::tr("fx.name_hint"),theme::muted);effectIdentifier_.setTextToShowWhenEmpty("Kennung (nur Metadaten)",theme::muted);
    effectName_.setTitle("Effekt-Slot-Name");effectIdentifier_.setTitle("Effekt-Slot-Kennung");
    effectName_.setInputRestrictions(128);effectIdentifier_.setInputRestrictions(128);
    effectList_.onChange=[this]
    {
        const auto index=effectList_.getSelectedId()-1;
        selectedEffect_=index>=0 && index<static_cast<int>(effects_.size()) ? effects_[static_cast<std::size_t>(index)].id : 0;
        updateControls();
    };
    addFx_.onClick=[this]{send(control::AddMasterEffect{effectName_.getText().toStdString(),effectIdentifier_.getText().toStdString()});};
    applyFx_.onClick=[this]{send(control::EditMasterEffect{selectedEffect_,effectName_.getText().toStdString(),effectIdentifier_.getText().toStdString(),bypass_.getToggleState()});};
    bypass_.onClick=[this]{if(const auto* effect=selectedEffect())send(control::EditMasterEffect{effect->id,effect->name,effect->identifier,bypass_.getToggleState()});};
    removeFx_.onClick=[this]{send(control::DeleteMasterEffect{selectedEffect_});};
    upFx_.onClick=[this]{const auto i=effectList_.getSelectedId()-1;if(i>0)send(control::MoveMasterEffect{selectedEffect_,static_cast<std::size_t>(i-1)});};
    downFx_.onClick=[this]{const auto i=effectList_.getSelectedId()-1;if(i>=0 && i+1<static_cast<int>(effects_.size()))send(control::MoveMasterEffect{selectedEffect_,static_cast<std::size_t>(i+1)});};
    refresh();
}
model::MasterParameter MasterTrackView::parameter() const {return mode_.getSelectedId()==2 ? model::MasterParameter::pan : model::MasterParameter::volume;}
control::Result MasterTrackView::send(const control::Command& command)
{
    if(onSelected)onSelected();
    const auto result=onCommand ? onCommand(command) : commands_.execute(command,revision_);
    if(!onCommand)refresh();
    if(result.ok())
    {
        if(std::holds_alternative<control::AddMasterAutomationPoint>(command))selectedPoint_=result.id;
        if(std::holds_alternative<control::AddMasterEffect>(command))selectedEffect_=result.id;
    }
    updateControls();repaint();return result;
}
void MasterTrackView::refresh()
{
    if(selectionGeneration_!=commands_.projectGeneration()){selectionGeneration_=commands_.projectGeneration();segment_.clear();selectedPoint_=0;}
    const auto state=commands_.snapshot();
    std::vector<model::AutomationPoint> points;
    for(std::size_t offset=0;;)
    {
        auto page=commands_.masterPoints(parameter(),offset,control::CommandService::maxPageSize,state.revision);
        if(!page.result.ok())return;
        for(auto p:page.items)points.push_back(p);
        if(!page.nextOffset)break;offset=*page.nextOffset;
    }
    auto effects=commands_.masterEffects(0,control::CommandService::maxPageSize,state.revision);
    if(!effects.result.ok())return;
    master_=state.master;meter_=state.project.timeSignature;revision_=state.revision;
    points_.swap(points);effects_.swap(effects.items);dragging_=false;
    if(std::none_of(points_.begin(),points_.end(),[this](const auto& p){return p.id==selectedPoint_;}))selectedPoint_=0;
    if(!selectedEffect())selectedEffect_=effects_.empty() ? 0 : effects_.front().id;
    updateControls();repaint();
}
const model::EffectSlot* MasterTrackView::selectedEffect() const
{
    for(const auto& effect:effects_)if(effect.id==selectedEffect_)return &effect;
    return nullptr;
}
void MasterTrackView::updateControls()
{
    if(!volumeEditing_)volume_.setValue(master_.volume,juce::dontSendNotification);
    if(!panEditing_)pan_.setValue(master_.pan,juce::dontSendNotification);
    const auto fx=mode_.getSelectedId()==3;
    const auto index=segment_.index(points_);if(index<0)segment_.clear();curveTools_.setVisible(!fx);curveTools_.select(index>=0?std::optional(points_[index].curveType):std::nullopt);
    enabled_.setVisible(!fx);deletePoint_.setVisible(!fx);
    enabled_.setToggleState(master_.automationEnabled[static_cast<std::size_t>(parameter())],juce::dontSendNotification);
    deletePoint_.setEnabled(selectedPoint_!=0);
    for(auto* c:std::initializer_list<juce::Component*>{&effectList_,&effectName_,&effectIdentifier_,&bypass_,&addFx_,&applyFx_,&removeFx_,&upFx_,&downFx_})c->setVisible(fx);
    effectList_.clear(juce::dontSendNotification);
    int selected=0;
    for(std::size_t i=0;i<effects_.size();++i)
    {
        effectList_.addItem(juce::String(static_cast<int>(i+1))+". "+juce::String::fromUTF8(effects_[i].name.c_str()),static_cast<int>(i+1));
        if(effects_[i].id==selectedEffect_)selected=static_cast<int>(i+1);
    }
    effectList_.setSelectedId(selected,juce::dontSendNotification);
    const auto* effect=selectedEffect();
    if(effect){effectName_.setText(juce::String::fromUTF8(effect->name.c_str()),false);effectIdentifier_.setText(juce::String::fromUTF8(effect->identifier.c_str()),false);bypass_.setToggleState(effect->bypassed,juce::dontSendNotification);}
    for(auto* c:std::initializer_list<juce::Component*>{&applyFx_,&removeFx_,&bypass_})c->setEnabled(effect!=nullptr);
    upFx_.setEnabled(selected>1);downFx_.setEnabled(selected>0 && selected<static_cast<int>(effects_.size()));
}
void MasterTrackView::setTimeline(double tick){viewStart_=tick;repaint();}
void MasterTrackView::showEffects(){selectedPoint_=0;mode_.setSelectedId(3,juce::dontSendNotification);updateControls();repaint();}
juce::Rectangle<int> MasterTrackView::graph() const{return {184,66,std::max(1,getWidth()-198),std::max(1,getHeight()-86)};}
model::Tick MasterTrackView::tickAt(int x) const
{
    const auto beat=model::ticksPerBeat(meter_);
    const auto raw=static_cast<model::Tick>(viewStart_+(x-184)*model::ticksPerQuarter/quarterPixels_);
    return std::clamp(((std::max(model::Tick{0},raw)+beat/2)/beat)*beat,model::Tick{0},model::maxTimelineTicks);
}
double MasterTrackView::valueAt(int y) const
{
    const auto normal=std::clamp(1.0-(y-graph().getY())/static_cast<double>(graph().getHeight()),0.0,1.0);
    return parameter()==model::MasterParameter::volume ? normal*2 : normal*2-1;
}
juce::Point<float> MasterTrackView::pointPosition(const model::AutomationPoint& p) const
{
    const auto normal=parameter()==model::MasterParameter::volume ? p.value/2 : (p.value+1)/2;
    return {static_cast<float>(184+(p.tick-viewStart_)*quarterPixels_/model::ticksPerQuarter),static_cast<float>(graph().getBottom()-normal*graph().getHeight())};
}
void MasterTrackView::paint(juce::Graphics& g)
{
    g.fillAll(theme::panel);g.setColour(theme::accent);g.drawRect(getLocalBounds());
    g.setFont(juce::FontOptions(14.0f,juce::Font::bold));g.drawText("MASTER",10,0,170,30,juce::Justification::centredLeft);
    g.setColour(theme::muted);g.setFont(juce::FontOptions(11.0f));
    if(mode_.getSelectedId()==3)
    {
        g.drawText("VST3 laden / Editor / Parameter: FX im Master-Mixerkanal. Unbelegte Slots bleiben Metadaten.",192,getHeight()-20,getWidth()-200,18,juce::Justification::centredLeft);return;
    }
    g.drawText(juce::String::fromUTF8("Doppelklick: Punkt | Ziehen: Zeit/Wert | Entf: Punkt löschen | Raster: Beat"),192,getHeight()-20,getWidth()-200,18,juce::Justification::centredLeft);
    juce::Graphics::ScopedSaveState saved(g);g.reduceClipRegion(graph().expanded(0,5));
    g.setColour(theme::background);g.fillRect(graph());
    for(int i=0;i<=4;++i){g.setColour(theme::line);g.drawHorizontalLine(graph().getY()+graph().getHeight()*i/4,static_cast<float>(graph().getX()),static_cast<float>(graph().getRight()));}
    const auto beat=model::ticksPerBeat(meter_);
    const auto end=viewStart_+graph().getWidth()*model::ticksPerQuarter/quarterPixels_;
    for(auto tick=static_cast<model::Tick>(viewStart_)/beat*beat;tick<=end;tick+=beat)
    {
        g.setColour(tick%model::ticksPerBar(meter_)==0 ? theme::line.brighter(0.3f) : theme::line);
        g.drawVerticalLine(juce::roundToInt(184+(tick-viewStart_)*quarterPixels_/model::ticksPerQuarter),static_cast<float>(graph().getY()),static_cast<float>(graph().getBottom()));
    }
    auto display=points_;
    if(dragging_){for(auto& p:display)if(p.id==preview_.id)p=preview_;std::sort(display.begin(),display.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});}
    drawAutomationSegments(g,display,[&](const auto& p){return pointPosition(p);},graph(),master_.automationEnabled[static_cast<std::size_t>(parameter())]?theme::accent:theme::muted,segment_);
    for(const auto& point:display)
    {
        const auto xy=pointPosition(point);if(xy.x<graph().getX()-5 || xy.x>graph().getRight()+5)continue;
        g.setColour(point.id==selectedPoint_ ? theme::text : theme::accent);g.fillEllipse(xy.x-4,xy.y-4,8,8);
    }
}
void MasterTrackView::resized()
{
    curveTools_.setBounds(184,34,std::min(228,std::max(0,getWidth()-198)),28);
    volume_.setBounds(8,34,168,28);pan_.setBounds(8,70,168,28);
    mode_.setBounds(184,3,190,26);enabled_.setBounds(384,3,78,26);deletePoint_.setBounds(470,3,122,26);
    effectList_.setBounds(190,36,180,26);effectName_.setBounds(378,36,180,26);effectIdentifier_.setBounds(566,36,std::max(100,getWidth()-580),26);
    int x=190;for(auto* b:{&addFx_,&applyFx_,&removeFx_,&upFx_,&downFx_}){b->setBounds(x,70,100,26);x+=106;}bypass_.setBounds(x,70,90,26);
}
void MasterTrackView::mouseDown(const juce::MouseEvent& event)
{
    grabKeyboardFocus();if(onSelected)onSelected();dragging_=false;
    if(mode_.getSelectedId()==3 || !graph().expanded(0,5).contains(event.getPosition()))return;
    selectedPoint_=0;segment_.clear();
    for(const auto& p:points_)if(pointPosition(p).getDistanceFrom(event.position)<9.0f){selectedPoint_=p.id;preview_=p;dragging_=true;break;}
    if(!selectedPoint_)segment_=hitAutomationSegment(points_,[&](const auto& p){return pointPosition(p);},graph(),event.position);
    updateControls();repaint();
}
void MasterTrackView::mouseDoubleClick(const juce::MouseEvent& event)
{
    dragging_=false;if(mode_.getSelectedId()!=3 && graph().contains(event.getPosition()))send(control::AddMasterAutomationPoint{parameter(),tickAt(event.x),valueAt(event.y)});
}
void MasterTrackView::mouseDrag(const juce::MouseEvent& event)
{
    if(!dragging_ || !event.mouseWasDraggedSinceMouseDown())return;
    preview_.tick=tickAt(event.x);preview_.value=valueAt(event.y);repaint();
}
void MasterTrackView::mouseUp(const juce::MouseEvent& event)
{
    if(!dragging_)return;dragging_=false;
    if(event.mouseWasDraggedSinceMouseDown())send(control::EditMasterAutomationPoint{parameter(),preview_.id,preview_.tick,preview_.value});
    repaint();
}
void MasterTrackView::deletePoint(){if(selectedPoint_ && mode_.getSelectedId()!=3)send(control::DeleteMasterAutomationPoint{parameter(),selectedPoint_});}
bool MasterTrackView::keyPressed(const juce::KeyPress& key)
{
    if(key.getKeyCode()==juce::KeyPress::deleteKey || key.getKeyCode()==juce::KeyPress::backspaceKey){deletePoint();return true;}return false;
}
bool MasterTrackView::runInteractionSmokeTest()
{
    mode_.setSelectedId(1,juce::dontSendNotification);refresh();
    auto event=[this](juce::Point<int> p,bool drag){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p.toFloat(),juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,this,this,juce::Time::getCurrentTime(),p.toFloat(),juce::Time::getCurrentTime(),1,drag);};
    const juce::Point<int> initial{240,graph().getCentreY()};
    mouseDoubleClick(event(initial,false));if(points_.size()!=1)return false;
    const auto id=points_[0].id;const auto start=pointPosition(points_[0]).roundToInt();
    mouseDown(event(start,false));const auto before=commands_.snapshot().revision;
    mouseDrag(event(start.translated(56,-10),true));if(commands_.snapshot().revision!=before)return false;
    mouseUp(event(start.translated(56,-10),true));
    if(points_.size()!=1 || points_[0].id!=id || commands_.snapshot().revision!=before+1)return false;
    const auto tick=points_[0].tick;deletePoint();if(!points_.empty())return false;
    if(!send(control::Undo{}).ok() || points_.size()!=1 || points_[0].tick!=tick)return false;
    showEffects();effectName_.setText("Metadata Slot",false);effectIdentifier_.setText("future:processor",false);addFx_.onClick();
    return effects_.size()==1 && commands_.snapshot().master.effectCount==1;
}
bool MasterTrackView::runCurveSmokeTest()
{
    mode_.setSelectedId(2,juce::dontSendNotification);segment_.clear();refresh();
    const auto a=send(control::AddMasterAutomationPoint{model::MasterParameter::pan,0,-1}).id;
    const auto b=send(control::AddMasterAutomationPoint{model::MasterParameter::pan,3840,1}).id;
    selectedPoint_=0;updateControls();
    auto event=[this](juce::Point<float> p){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p,juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,this,this,juce::Time::getCurrentTime(),p,juce::Time::getCurrentTime(),1,false);};
    for(unsigned type=0;type<model::automationCurveTypeCount;++type)
    {
        mouseDown(event(pointPosition({0,1920,-1+2*model::automationShape(points_[0].curveType,.5)})));if(segment_.first!=a || segment_.last!=b || selectedPoint_)return false;
        auto* button=dynamic_cast<juce::Button*>(curveTools_.getChildComponent(int(type)));if(!button || !button->isEnabled())return false;button->onClick();if(points_[0].curveType!=static_cast<model::AutomationCurveType>(type) || !button->getToggleState())return false;
    }
    setTimelineScale(56);setTimeline(480);setSize(420,180);resized();if(curveTools_.getRight()>getWidth())return false;
    mouseDown(event(pointPosition(points_[1])));if(!selectedPoint_ || !curveTools_.allDisabled())return false;setTimeline(0);setTimelineScale(28);return true;
}

}
