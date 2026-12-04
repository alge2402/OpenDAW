#include <opendaw/ui/PianoRollView.h>
#include <iostream>

namespace opendaw::ui
{
bool PianoRollView::runAuditionSmokeTest(engine::AudioEngine& audio)
{
    const auto revision=commands_.snapshot().revision;const auto old=commands_.dawViewPreferences();std::array<float,256> left{},right{};std::array<engine::MidiRecord,512> records{};
    for(int height:{8,14,28,40})
    {
        auto p=old;p.noteRowHeight=height;commands_.setDawViewPreferences(p);applyViewPreferences();
        for(int pitch:{0,12,36,48,60,72,96,127})
        {
            centrePitch_=pitch;updateScrollbars();const auto y=grid().getY()+(127-pitch)*rowHeight-juce::roundToInt(scrollY_)+rowHeight/2;
            if(pitchAt(y)!=pitch)return false;
            auto event=[&](int x){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),juce::Point<float>{float(x),float(y)},juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),juce::Point<float>{float(x),float(y)},juce::Time::getCurrentTime(),1,false);};
            while(audio.drainMidi(records)){}mouseDown(event(8));audio.render(left.data(),right.data(),256);
            const auto n=audio.drainMidi(records);if(!std::any_of(records.begin(),records.begin()+n,[&](const auto& r){return r.on && r.pitch==pitch && r.channel==1;})){std::cerr<<"Audition key "<<pitch<<" row "<<height<<" state "<<int(commands_.auditionState())<<'\n';return false;}
            mouseUp(event(8));audio.render(left.data(),right.data(),256);const auto off=audio.drainMidi(records);if(!std::any_of(records.begin(),records.begin()+off,[&](const auto& r){return !r.on && r.pitch==pitch;}))return false;
        }
    }
    commands_.setDawViewPreferences(old);applyViewPreferences();return commands_.snapshot().revision==revision && notes_.empty();
}
bool PianoRollView::runInteractionSmokeTest()
{
    const auto check=[](bool ok,const char* message){if(!ok)std::cerr<<"Piano Roll: "<<message<<'\n';return ok;};
    if(!check(hasClip() && notes_.empty(),"fresh clip"))return false;
    if(!check(paste_.getButtonText()==juce::String::fromUTF8("Einf\xc3\xbcgen")
              && remove_.getButtonText()==juce::String::fromUTF8("L\xc3\xb6schen"),"UTF-8 button labels"))return false;
    auto event=[this](juce::Point<int> point,juce::Point<int> down,bool dragged,int modifiers=0)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point.toFloat(),
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier|modifiers),1,0,0,0,0,this,this,
            juce::Time::getCurrentTime(),down.toFloat(),juce::Time::getCurrentTime(),1,dragged);
    };
    auto at=[this](model::Tick tick,int pitch){return juce::Point<int>{noteX(tick)+2,grid().getY()+(127-pitch)*rowHeight-juce::roundToInt(scrollY_)+rowHeight/2};};
    auto drag=[&](juce::Point<int> from,juce::Point<int> to)
    {
        mouseDown(event(from,from,false));const auto revision=commands_.snapshot().revision;
        mouseDrag(event(to,from,true));if(commands_.snapshot().revision!=revision)return false;
        mouseUp(event(to,from,true));return commands_.snapshot().revision==revision+1;
    };
    if(!check(drag(at(960,60),at(2880,60)),"draw gesture / commit"))return false;
    if(!check(notes_.size()==1 && notes_[0].pitch==60 && notes_[0].startTick==960 && notes_[0].lengthTicks==1920,"drawn note"))return false;
    const auto second=at(4800,64);mouseDown(event(second,second,false));mouseUp(event(second,second,false));
    if(!check(notes_.size()==2,"second note across bar"))return false;
    selectAll();transpose(-12);
    if(!check(notes_[0].pitch==48 && notes_[1].pitch==52,"transpose group"))return false;
    centrePitch_=52;updateScrollbars();
    const auto original=at(1100,48);
    if(!check(drag(original,original.translated(64,-2*rowHeight)),"move group"))return false;
    if(!check(notes_[0].startTick==1920 && notes_[0].pitch==50 && notes_[1].pitch==54,"group intervals preserved"))return false;
    const auto edge=noteBounds(notes_[0]);const auto end=juce::Point<int>{edge.getRight()-2,edge.getCentreY()};
    if(!check(drag(end,end.translated(16,0)) && notes_[0].lengthTicks==2160,"resize group"))return false;
    const auto vel=juce::Point<int>{noteX(notes_[0].startTick)+2,velocities().getCentreY()};
    if(!check(drag(vel,{vel.x,velocities().getBottom()-12}) && notes_[0].velocity!=100,"velocity lane gesture"))return false;
    const auto firstId=notes_[0].id;
    selection_.clear();selection_.insert(firstId);updateControls();
    const auto other=at(notes_[1].startTick+60,notes_[1].pitch);
    mouseDown(event(other,other,false,juce::ModifierKeys::ctrlModifier));mouseUp(event(other,other,false));
    if(!check(selection_.size()==2,"Ctrl multi-selection"))return false;
    copySelection();cursor_=7680;paste();
    if(!check(notes_.size()==4 && selection_.size()==2 && !selection_.contains(firstId),"copy / paste fresh IDs"))return false;
    if(!check(send(control::Undo{}).ok() && notes_.size()==2 && send(control::Redo{}).ok() && notes_.size()==4,"paste Undo / Redo"))return false;
    selectAll();auto modified=selectedNotes();for(auto& note:modified)note.startTick+=17;
    if(!check(send(control::UpdateNotes{clipId_,modified}).ok(),"off-grid data"))return false;
    quantizeSelection();for(const auto& note:notes_)if(!check(note.startTick%240==0,"quantized note"))return false;
    channel_.setSelectedId(16,juce::sendNotificationSync);for(const auto& note:notes_)if(!check(note.channel==16,"channel selection"))return false;
    const auto revision=commands_.snapshot().revision;zoom_.setValue(96,juce::sendNotificationSync);snap_.setSelectedId(5,juce::sendNotificationSync);
    horizontal_.setCurrentRangeStart(960,juce::dontSendNotification);scrollBarMoved(&horizontal_,horizontal_.getCurrentRangeStart());
    vertical_.setCurrentRangeStart(600,juce::dontSendNotification);scrollBarMoved(&vertical_,vertical_.getCurrentRangeStart());
    if(!check(commands_.snapshot().revision==revision,"zoom / snap / scroll are view state"))return false;
    deleteSelection();if(!check(notes_.empty() && send(control::Undo{}).ok() && notes_.size()==4,"delete selection Undo"))return false;
    centrePitch_=52;updateScrollbars();
    selectAll();const auto data=notes_;const auto point=at(notes_[0].startTick+60,notes_[0].pitch);
    mouseDown(event(point,point,false));mouseDrag(event(point.translated(30,0),point,true));
    if(!check(gesture_==Gesture::move && !preview_.empty(),"active move preview before cancel"))return false;
    keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));mouseUp(event(point.translated(30,0),point,true));
    if(!check(notes_==data,"Escape cancels preview"))return false;
    const auto from=juce::Point<int>{grid().getX()+1,grid().getY()+1},to=juce::Point<int>{grid().getRight()-1,grid().getBottom()-1};
    mouseDown(event(from,from,false,juce::ModifierKeys::shiftModifier));mouseDrag(event(to,from,true,juce::ModifierKeys::shiftModifier));mouseUp(event(to,from,true));
    if(!check(selection_.size()==4,"Shift marquee selects notes"))return false;
    const auto tiny=send(control::CreateNotes{clipId_,{{60,12000,1,100,1}}});
    if(!check(tiny.ok(),"one-tick note"))return false;
    selection_.clear();selection_.insert(tiny.id);updateControls();
    const model::MidiNote* tinyNote=nullptr;for(const auto& note:notes_)if(note.id==tiny.id)tinyNote=&note;
    if(!check(tinyNote!=nullptr,"one-tick note readback"))return false;
    const auto tinyBounds=noteBounds(*tinyNote);const juce::Point<int> tinyPoint{tinyBounds.getX(),tinyBounds.getCentreY()};
    if(!check(drag(tinyPoint,tinyPoint.translated(32,0)),"short notes retain a movable body"))return false;
    for(const auto& note:notes_)if(note.id==tiny.id && !check(note.lengthTicks==1 && note.startTick!=12000,"short-note move keeps length"))return false;
    if(!check(send(control::Undo{}).ok() && send(control::Undo{}).ok() && notes_.size()==4,"restore short-note fixture"))return false;
    selectAll();
    // Optional test artifact; no screenshot files during normal application use.
    const auto directory=juce::SystemStats::getEnvironmentVariable("OPENDAW_GUI_TEST_SNAPSHOTS",{});
    if(directory.isNotEmpty())
    {
        const juce::File folder(directory);if(!check(folder.createDirectory().wasOk(),"snapshot directory"))return false;
        juce::FileOutputStream output(folder.getChildFile("piano-roll.png"));
        if(!check(output.openedOk() && output.setPosition(0),"snapshot output"))return false;
        if(!check(output.truncate().wasOk(),"snapshot truncate"))return false;
        juce::PNGImageFormat png;
        if(!check(png.writeImageToStream(createComponentSnapshot(getLocalBounds()),output),"render snapshot"))return false;
    }
    return true;
}
}
