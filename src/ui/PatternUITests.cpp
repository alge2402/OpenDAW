#include <opendaw/ui/MainComponent.h>
#include <iostream>
namespace opendaw::ui
{
bool PatternWorkspace::runSmokeTest()
{
    auto check=[](bool ok,const char* text){if(!ok)std::cerr<<"Pattern UI: "<<text<<'\n';return ok;};
    auto event=[this](juce::Point<int> p,juce::Point<int> down,bool dragged,bool right=false){return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),p.toFloat(),juce::ModifierKeys(right?juce::ModifierKeys::rightButtonModifier:juce::ModifierKeys::leftButtonModifier),1,0,0,0,0,this,this,juce::Time::getCurrentTime(),down.toFloat(),juce::Time::getCurrentTime(),1,dragged);};
    auto click=[&](int row,int step){auto p=juce::Point<int>(grid().getX()+juce::roundToInt((step+0.5)*grid().getWidth()/16.0),grid().getY()+row*52+24);mouseDown(event(p,p,false));mouseUp(event(p,p,false));};
    velocity_.setValue(100,juce::dontSendNotification);page_.setValue(1,juce::dontSendNotification);length_.setText("3840",false);
    if(groupsMode_)
    {
        groupName_.setText("Group A",false);newGroup_.onClick();if(!check(groupId_!=0,"create group"))return false;
        soundName_.setText("Kick",false);drum_.onClick();if(!check(slots_.size()==1 && slots_[0].pitch==36 && slots_[0].channel==10,"group sound slot"))return false;
        const juce::Point<int> pad{50,grid().getY()+20};mouseDown(event(pad,pad,false));soundName_.setText("Bass Drum",false);editSound_.onClick();if(!check(slots_[0].name=="Bass Drum","rename slot"))return false;
        patternName_.setText("Group beat",false);newPattern_.onClick();overviewButton_.onClick();
    }
    else {patternName_.setText("Rack beat",false);newPattern_.onClick();soundName_.setText("Kick",false);drum_.onClick();}
    page_.setValue(1,juce::dontSendNotification);
    if(!check(page_.isConstant() && page_.getValue()==1,"single page is a constant selection"))return false;
    if(!check(selectedPattern() && rows_.size()==1 && rows_[0].pitch==36,"real lane using MIDI track"))return false;
    click(0,0);if(!check(rows_[0].notes.size()==1 && rows_[0].notes[0].velocity==100 && rows_[0].notes[0].pitch==36 && rows_[0].notes[0].channel==10,"draw step"))return false;
    const auto point=juce::Point<int>(grid().getX()+grid().getWidth()/32,grid().getY()+24),to=point.translated(0,-20);const auto rev=commands_.snapshot().revision;
    mouseDown(event(point,point,false,true));mouseDrag(event(to,point,true,true));if(!check(commands_.snapshot().revision==rev,"velocity drag preview"))return false;mouseUp(event(to,point,true,true));
    if(!check(rows_[0].notes[0].velocity==120,"velocity per step"))return false;
    const auto selectRevision=commands_.snapshot().revision;velocity_.setValue(50,juce::dontSendNotification);
    mouseDown(event(point,point,false,true));mouseUp(event(point,point,false,true));if(!check(rows_[0].notes[0].velocity==120 && commands_.snapshot().revision==selectRevision,"right click selects without velocity change"))return false;
    click(0,4);click(0,4);if(!check(rows_[0].notes.size()==1,"toggle step off"))return false;
    if(!check(send(control::Undo{}).ok() && rows_[0].notes.size()==2,"undo step"))return false;
    const auto mute=juce::Point<int>(20,grid().getY()+24);mouseDown(event(mute,mute,false));if(!check(rows_[0].track.mixer.mute,"real mixer mute"))return false;send(control::Undo{});
    length_.setText("7680",false);applyLength_.onClick();resolution_.setSelectedId(120,juce::sendNotificationSync);page_.setValue(2,juce::sendNotificationSync);click(0,0);
    if(!check(rows_[0].notes.back().startTick==1920 && selectedPattern()->lengthTicks==7680,"page and resolution"))return false;
    if(!check(!page_.isConstant() && page_.getMaximum()==4 && page_.getValue()==2,"discrete page bounds"))return false;
    length_.setText("3840",false);applyLength_.onClick();resolution_.setSelectedId(240,juce::sendNotificationSync);
    if(!check(page_.isConstant() && page_.getValue()==1,"shrinking to one page clamps selection without a range"))return false;
    if(!check(send(control::Undo{}).ok() && !page_.isConstant() && page_.getMaximum()==2,"undo restores page choices"))return false;
    if(!check(send(control::Redo{}).ok() && page_.isConstant(),"redo restores constant page"))return false;
    place_.onClick();if(!check(commands_.patternInstances(rows_[0].track.id).items.size()==1,"place arrangement instance"))return false;
    const auto original=patternId_;copyPattern_.onClick();if(!check(patternId_!=original && rows_[0].notes.size()==3,"independent pattern copy"))return false;deletePattern_.onClick();
    if(!check(patternId_==original,"delete unreferenced copy"))return false;
    deletePattern_.onClick();if(!check(patternId_==original,"referenced delete does not destroy data"))return false;
    const auto directory=juce::SystemStats::getEnvironmentVariable("OPENDAW_GUI_TEST_SNAPSHOTS",{});
    if(directory.isNotEmpty())
    {
        juce::File folder(directory);if(!check(folder.createDirectory().wasOk(),"snapshot dir"))return false;
        auto snapshot=[&](const char* file)
        {juce::FileOutputStream out(folder.getChildFile(file));if(!out.openedOk() || !out.setPosition(0) || !out.truncate().wasOk())return false;juce::PNGImageFormat png;return png.writeImageToStream(createComponentSnapshot(getLocalBounds()),out);};
        if(!check(snapshot(groupsMode_?"groups-editor.png":"channel-rack.png"),"editor snapshot"))return false;
        if(groupsMode_){overviewButton_.onClick();if(!check(overview_ && snapshot("groups-overview.png"),"group overview snapshot"))return false;overviewButton_.onClick();}
    }
    return true;
}
bool MainComponent::runPatternWorkspaceSmokeTest()
{
    auto check=[](bool ok,const char* text){if(!ok)std::cerr<<"Workspace: "<<text<<'\n';return ok;};
    if(!check(!workspacePreference_.empty(),"persistent workspace configured at construction"))return false;
    // Pump the production timer deliberately: the old fixture changed only the
    // view path after constructing a bridge without a persistent identity.
    timerCallback();
    const auto initial=commands_.snapshot();menuItemSelected(workspacePattern,2);if(!check(workspace()==control::Workspace::pattern && commands_.snapshot().revision==initial.revision && hasValidLayout(),"pattern view without song mutation"))return false;
    if(!patternWorkspace_.runSmokeTest())return false;
    const auto track=commands_.tracks().items[0].id;const auto instance=commands_.patternInstances(track).items[0].id;const auto revision=commands_.snapshot().revision;
    if(!commands_.execute(control::Play{}).ok())return false;menuItemSelected(workspaceGroups,2);menuItemSelected(workspaceClassic,2);menuItemSelected(workspacePattern,2);
    if(!check(commands_.snapshot().revision==revision && commands_.snapshot().playing,"view switch keeps transport and song"))return false;if(!commands_.execute(control::Stop{}).ok())return false;
    menuItemSelected(workspaceClassic,2);if(!arranger_.runPatternSmokeTest(instance))return false;
    menuItemSelected(makeIndependentAction,4);if(!check(commands_.patternInstances(track).items[0].patternId!=commands_.patterns().items[0].id,"unlink via menu"))return false;
    menuItemSelected(undoEdit,1);getMenuForIndex(4,"Clips");if(!linkPatternIds_.empty())menuItemSelected(4000,4);
    menuItemSelected(workspaceGroups,2);if(!patternWorkspace_.runSmokeTest())return false;
    const auto lanes=commands_.patternLanes(patternWorkspace_.currentPattern());if(lanes.items.empty())return false;
    openPiano(lanes.items[0].sequenceId);if(!check(pianoActive_ && hasValidLayout(),"pattern opens common piano roll"))return false;
    if(!check(pianoRoll_.runControllerSmokeTest(),"controller lanes edit pattern sequence"))return false;
    showArranger();if(!check(workspace()==control::Workspace::groups && hasValidLayout(),"return to Groups"))return false;
    const auto finalRevision=commands_.snapshot().revision;
    {MainComponent restored(commands_,workspacePreference_);if(!check(restored.workspace()==control::Workspace::groups && restored.hasValidLayout() && commands_.snapshot().revision==finalRevision,"preferred workspace restored without song edit"))return false;}
    return true;
}
}
