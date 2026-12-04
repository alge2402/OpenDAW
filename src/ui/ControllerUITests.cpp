#include <opendaw/ui/PianoRollView.h>
#include <iostream>
namespace opendaw::ui
{
using K=model::MidiEventKind;
bool MidiControllerView::runInteractionSmokeTest()
{
    auto check=[](bool v,const char* text){if(!v)std::cerr<<"Controller UI: "<<text<<'\n';return v;};
    auto event=[this](juce::Point<int> point,juce::Point<int> down,bool dragged,bool ctrl=false)
    {return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point.toFloat(),juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier|(ctrl?juce::ModifierKeys::ctrlModifier:0)),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),down.toFloat(),juce::Time::getCurrentTime(),1,dragged);};
    if(!check(lanes_.size()==3 && laneBounds(0).getIntersection(getLocalBounds()).getHeight()>50 && laneBounds(1).getIntersection(getLocalBounds()).getHeight()>50,"simultaneously visible lanes"))return false;
    const auto p=juce::Point<int>(keyWidth+32,laneBounds(0).getCentreY());mouseDown(event(p,p,false));mouseUp(event(p,p,false));
    if(!check(events_.size()==1 && events_[0].kind==K::cc && events_[0].number==1,"mouse draw CC"))return false;
    const auto id=events_[0].id;const auto old=events_[0];const auto from=eventPoint(old,0),to=from.translated(16,-8);const auto revision=commands_.snapshot().revision;
    mouseDown(event(from,from,false));mouseDrag(event(to,from,true));if(!check(commands_.snapshot().revision==revision,"drag is preview only"))return false;
    mouseUp(event(to,from,true));if(!check(events_[0].id==id && events_[0].tick>old.tick && events_[0].value>old.value,"drag commits tick and value"))return false;
    const auto bend=juce::Point<int>(keyWidth+80,laneBounds(1).getCentreY());mouseDown(event(bend,bend,false));mouseUp(event(bend,bend,false));
    if(!check(events_.size()==2 && std::any_of(events_.begin(),events_.end(),[](const auto& e){return e.kind==K::pitchBend && e.value>1000;}),"14-bit pitch bend lane"))return false;
    keyPressed(juce::KeyPress('A',juce::ModifierKeys::ctrlModifier,0));if(!check(selection_.size()==2,"controller multiselection"))return false;
    erase_.onClick();if(!check(events_.empty(),"batch delete"))return false;
    if(!check(send(control::Undo{}).ok() && events_.size()==2,"Undo controller delete"))return false;
    lane_.setSelectedId(1,juce::sendNotificationSync);kind_.setSelectedId(133,juce::sendNotificationSync);hex_.setText("7e 7f 09 01 f7",false);
    mouseDown(event(p,p,false));mouseUp(event(p,p,false));
    const auto sysex=std::find_if(events_.begin(),events_.end(),[](const auto& e){return e.kind==K::sysEx;});if(!check(sysex!=events_.end(),"SysEx drawing"))return false;
    const auto bytes=commands_.midiPayload(clipId_,sysex->id).items;if(!check(bytes==std::vector<std::uint8_t>{0x7e,0x7f,9,1,0xf7},"SysEx exact payload"))return false;
    hex_.setText("zz",false);const auto before=commands_.snapshot().revision;const auto empty=p.translated(64,0);mouseDown(event(empty,empty,false));mouseUp(event(empty,empty,false));
    if(!check(commands_.snapshot().revision==before,"invalid payload does not mutate song"))return false;
    hex_.setText("7e 7f 09 01 f7",false);kind_.setSelectedId(2,juce::sendNotificationSync);
    const auto count=lanes_.size();add_.onClick();if(!check(lanes_.size()==count+1,"add selectable lane"))return false;remove_.onClick();
    return check(lanes_.size()==count,"remove lane keeps song events");
}
bool PianoRollView::runControllerSmokeTest()
{
    const auto before=commands_.snapshot();showControllers_.setToggleState(true,juce::dontSendNotification);showControllers_.onClick();
    if(commands_.snapshot().revision!=before.revision || commands_.snapshot().dirty!=before.dirty)return false;
    if(!controllers_.runInteractionSmokeTest())return false;
    if(const auto dir=juce::SystemStats::getEnvironmentVariable("OPENDAW_GUI_TEST_SNAPSHOTS",{});dir.isNotEmpty())
    {
        const juce::File folder(dir);if(!folder.createDirectory().wasOk())return false;
        juce::FileOutputStream out(folder.getChildFile("midi-controllers.png"));juce::PNGImageFormat png;
        if(!out.openedOk() || !out.setPosition(0) || !out.truncate().wasOk() || !png.writeImageToStream(createComponentSnapshot(getLocalBounds()),out))return false;
    }
    return true;
}
}
