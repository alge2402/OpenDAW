#include <opendaw/ui/SessionView.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
namespace opendaw::ui
{
using namespace control;using namespace model;
namespace {template<class T,class F> std::vector<T> collect(F q){std::vector<T> out;for(std::size_t at=0;;){auto p=q(at);if(!p.result.ok())break;out.insert(out.end(),p.items.begin(),p.items.end());if(!p.nextOffset)break;at=*p.nextOffset;}return out;}}
SessionView::SessionView(CommandService& api):commands_(api)
{
    for(auto* c:std::initializer_list<juce::Component*>{&scene_,&track_,&pattern_,&quant_,&name_,&create_,&rename_,&duplicate_,&remove_,&assign_,&clear_,&play_,&stop_,&playScene_,&stopAll_,&arranger_,&status_})addAndMakeVisible(c);
    quant_.addItem("Sofort",1);quant_.addItem("1/4 Note",2);quant_.addItem("1 Beat",3);quant_.addItem("1 Takt",4);quant_.setTooltip(juce::String::fromUTF8("Launch-Quantisierung für Start, Stop und Moduswechsel"));
    quant_.onChange=[this]{if(!syncing_)edit(SetLaunchQuantization{static_cast<LaunchQuantization>(quant_.getSelectedId()-1)});};
    scene_.onChange=[this]{if(syncing_)return;const auto i=scene_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(rows_.size())){sceneId_=rows_[i].scene.id;controls();repaint();}};
    track_.onChange=[this]{if(syncing_)return;const auto i=track_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(tracks_.size())){trackId_=tracks_[i].id;controls();repaint();}};
    create_.onClick=[this]{auto r=edit(CreateScene{name_.getText().isEmpty()?"Scene":name_.getText().toStdString()});if(r.ok()){sceneId_=r.id;controls();}};
    rename_.onClick=[this]{edit(RenameScene{sceneId_,name_.getText().toStdString()});};duplicate_.onClick=[this]{auto r=edit(DuplicateScene{sceneId_,name_.getText().toStdString()+" Kopie"});if(r.ok()){sceneId_=r.id;controls();}};remove_.onClick=[this]{edit(DeleteScene{sceneId_});};
    assign_.onClick=[this]{const auto i=pattern_.getSelectedId()-1;if(i>=0 && i<static_cast<int>(available_.size()))edit(AssignSceneSlot{sceneId_,trackId_,available_[i].id});};
    clear_.onClick=[this]{if(auto* c=selectedSlot())edit(ClearSceneSlot{c->id});};play_.onClick=[this]{if(auto* c=selectedSlot())send(LaunchSlot{c->id});};stop_.onClick=[this]{if(auto* c=selectedSlot())send(StopSlot{c->id});};playScene_.onClick=[this]{send(LaunchScene{sceneId_});};stopAll_.onClick=[this]{send(StopSession{});};arranger_.onClick=[this]{send(ReturnToArranger{});};
    setSize(1000,600);refresh();startTimerHz(15);
}
Result SessionView::send(const Command& command){const auto r=onCommand?onCommand(command):commands_.execute(command);refresh();if(!r.ok())status_.setText(juce::String::fromUTF8(errorMessage(r.error)),juce::dontSendNotification);return r;}
Result SessionView::edit(SessionEdit e){return send(SessionTransaction{{std::move(e)}});}
const SceneSlot* SessionView::selectedSlot() const{for(const auto& row:rows_)if(row.scene.id==sceneId_)for(const auto& c:row.slots)if(c.trackId==trackId_)return &c;return nullptr;}
void SessionView::refresh()
{
    const auto snapshot=commands_.snapshot();if(revision_!=snapshot.revision)
    {
        revision_=snapshot.revision;tracks_=collect<TrackSummary>([&](auto at){return commands_.tracks(at,128,revision_);});std::erase_if(tracks_,[](const auto& t){return t.kind!=TrackKind::midi;});
        patterns_=collect<PatternSummary>([&](auto at){return commands_.patterns(at,128,revision_);});rows_.clear();for(const auto& s:collect<SceneSummary>([&](auto at){return commands_.scenes(at,128,revision_);}))rows_.push_back({s,commands_.sceneSlots(s.id,0,128,revision_).items});
        if(std::none_of(rows_.begin(),rows_.end(),[&](const auto& r){return r.scene.id==sceneId_;}))sceneId_=rows_.empty()?0:rows_[0].scene.id;
        if(std::none_of(tracks_.begin(),tracks_.end(),[&](const auto& t){return t.id==trackId_;}))trackId_=tracks_.empty()?0:tracks_[0].id;controls();
    }
    live_=collect<engine::LiveTrackState>([&](auto at){return commands_.liveTracks(at,128,revision_);});const auto status=commands_.sessionStatus();const auto mode=status.mode==engine::PlaybackMode::session?"SESSION":"ARRANGER";
    status_.setText(juce::String("Wiedergabe: ")+mode+" | Ansicht allein schaltet die Wiedergabe nicht um. Doppelklick: Start / Rechtsklick: Stop | Mausrad: Scenes, Shift: Spuren",juce::dontSendNotification);if(status.last.phase==engine::LaunchPhase::queued)status_.setText(juce::String(mode)+" | Launch/Wechsel wartet bei Tick "+juce::String(status.last.tick,2),juce::dontSendNotification);else if(status.last.phase==engine::LaunchPhase::rejected)status_.setText(juce::String(mode)+juce::String::fromUTF8(" | Launch verworfen (Revision, Stop oder Kapazität)"),juce::dontSendNotification);repaint();
}
void SessionView::timerCallback(){if(isShowing())refresh();}
void SessionView::controls()
{
    syncing_=true;scene_.clear(juce::dontSendNotification);for(std::size_t i=0;i<rows_.size();++i){scene_.addItem(juce::String::fromUTF8(rows_[i].scene.name.c_str()),static_cast<int>(i+1));if(rows_[i].scene.id==sceneId_){scene_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);name_.setText(juce::String::fromUTF8(rows_[i].scene.name.c_str()),false);}}
    track_.clear(juce::dontSendNotification);for(std::size_t i=0;i<tracks_.size();++i){track_.addItem(juce::String::fromUTF8(tracks_[i].name.c_str()),static_cast<int>(i+1));if(tracks_[i].id==trackId_)track_.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);}
    available_.clear();pattern_.clear(juce::dontSendNotification);for(const auto& a:patterns_)for(const auto& l:commands_.patternLanes(a.id,0,16,revision_).items)if(l.trackId==trackId_){available_.push_back(a);pattern_.addItem(juce::String::fromUTF8(a.name.c_str()),static_cast<int>(available_.size()));break;}
    if(!available_.empty())pattern_.setSelectedId(1,juce::dontSendNotification);quant_.setSelectedId(static_cast<int>(commands_.launchQuantization())+1,juce::dontSendNotification);
    for(auto* b:{&rename_,&duplicate_,&remove_,&playScene_})b->setEnabled(sceneId_!=0);assign_.setEnabled(sceneId_ && trackId_ && !available_.empty());for(auto* b:{&clear_,&play_,&stop_})b->setEnabled(selectedSlot()!=nullptr);syncing_=false;
}
void SessionView::resized()
{
    auto a=getLocalBounds().reduced(6);auto top=a.removeFromTop(32);for(auto* c:std::initializer_list<juce::Component*>{&scene_,&name_,&create_,&rename_,&duplicate_,&remove_,&quant_})c->setBounds(top.removeFromLeft(c==&scene_?170:c==&name_?140:110).reduced(2));top=a.removeFromTop(32);for(auto* c:std::initializer_list<juce::Component*>{&track_,&pattern_,&assign_,&clear_,&play_,&stop_,&playScene_})c->setBounds(top.removeFromLeft(c==&track_ || c==&pattern_?170:110).reduced(2));top=a.removeFromTop(30);stopAll_.setBounds(top.removeFromLeft(150).reduced(2));arranger_.setBounds(top.removeFromLeft(190).reduced(2));status_.setBounds(top);
}
void SessionView::paint(juce::Graphics& g)
{
    g.fillAll(theme::panel);const int header=108,left=170,cell=155,rowHeight=54;
    g.setFont(juce::FontOptions(12));for(int col=columnScroll_;col<static_cast<int>(tracks_.size());++col){const auto x=left+(col-columnScroll_)*cell;if(x>=getWidth())break;g.setColour(theme::header);g.fillRect(x,header,cell-3,28);g.setColour(theme::text);g.drawFittedText(juce::String::fromUTF8(tracks_[col].name.c_str()),x+6,header,cell-12,28,juce::Justification::centredLeft,1);}
    for(int row=rowScroll_;row<static_cast<int>(rows_.size());++row)
    {
        const auto y=header+32+(row-rowScroll_)*rowHeight;if(y>=getHeight())break;const auto& r=rows_[row];g.setColour(r.scene.id==sceneId_?theme::header.brighter(0.15f):theme::header);g.fillRoundedRectangle(juce::Rectangle<float>(6,float(y),158,48),4);g.setColour(theme::text);g.drawFittedText(">  "+juce::String::fromUTF8(r.scene.name.c_str()),14,y,145,48,juce::Justification::centredLeft,1);
        for(int col=columnScroll_;col<static_cast<int>(tracks_.size());++col)
        {
            const auto x=left+(col-columnScroll_)*cell;if(x>=getWidth())break;const auto& t=tracks_[col];const auto c=std::find_if(r.slots.begin(),r.slots.end(),[&](const auto& s){return s.trackId==t.id;});juce::String label="leer";auto colour=theme::header;
            if(c!=r.slots.end())
            {
                for(const auto& a:patterns_)if(a.id==c->patternId)label=juce::String::fromUTF8(a.name.c_str());auto prefix=juce::String("Gestoppt: ");for(const auto& state:live_)if(state.trackId==t.id){if(state.activeSlot==c->id){colour=theme::accent;prefix="Aktiv: ";}if(state.queuedSlot==c->id || (state.activeSlot==c->id && state.queuedStop)){colour=juce::Colour(0xffe1ad54);prefix=state.queuedStop?"Stop wartet: ":"Wartet: ";}}
                label=prefix+label;
            }
            auto box=juce::Rectangle<int>(x,y,cell-4,48);g.setColour(colour);g.fillRoundedRectangle(box.toFloat(),4);if(r.scene.id==sceneId_ && t.id==trackId_){g.setColour(theme::text);g.drawRoundedRectangle(box.toFloat().reduced(.5f),4,1.5f);}g.setColour(theme::text);g.drawFittedText(label,box.reduced(6),juce::Justification::centred,2);
        }
    }
    if(rows_.empty()){g.setColour(theme::muted);g.drawText("Scene erstellen und Pattern-Lanes pro Spur zuweisen.",20,160,getWidth()-40,40,juce::Justification::centred);}
}
void SessionView::selectCell(int row,int column){if(row<0 || row>=static_cast<int>(rows_.size()))return;sceneId_=rows_[row].scene.id;if(column>=0 && column<static_cast<int>(tracks_.size()))trackId_=tracks_[column].id;controls();repaint();}
void SessionView::mouseDown(const juce::MouseEvent& e){if(e.y<140)return;const auto row=(e.y-140)/54+rowScroll_,col=e.x<170?-1:(e.x-170)/155+columnScroll_;if(col>=static_cast<int>(tracks_.size()))return;selectCell(row,col);if(row<0 || row>=static_cast<int>(rows_.size()))return;if(col<0)send(LaunchScene{sceneId_});else if(e.mods.isRightButtonDown())if(const auto* c=selectedSlot())send(StopSlot{c->id});}
void SessionView::mouseDoubleClick(const juce::MouseEvent& e){if(e.y<140 || e.x<170)return;const auto column=(e.x-170)/155+columnScroll_;if(column>=static_cast<int>(tracks_.size()))return;selectCell((e.y-140)/54+rowScroll_,column);if(const auto* c=selectedSlot())send(LaunchSlot{c->id});}
void SessionView::mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& d){if(e.mods.isShiftDown())columnScroll_=juce::jlimit(0,std::max(0,static_cast<int>(tracks_.size())-1),columnScroll_-juce::roundToInt(d.deltaY*5));else rowScroll_=juce::jlimit(0,std::max(0,static_cast<int>(rows_.size())-1),rowScroll_-juce::roundToInt(d.deltaY*5));repaint();}
}
