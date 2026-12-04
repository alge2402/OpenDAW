#include "AutomationLayoutTests.h"
#include "Languages40Tests.h"
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/RemoteHostView.h>
#include <opendaw/ui/MasterTrackView.h>
#include <opendaw/control/ProjectFile.h>
#include "../src/bridge/RemoteUiCommands.h"
#include <iostream>

namespace opendaw::ui
{
struct AutomationLayoutTestAccess
{
    static void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
    template<class T> static T* child(juce::Component& owner)
    {for(auto* c:owner.getChildren())if(auto* result=dynamic_cast<T*>(c))return result;return nullptr;}
    static ArrangerView& arranger(MainComponent& main)
    {if(main.remoteView_){auto* view=child<ArrangerView>(*main.remoteView_);check(view,"Remote arranger");return *view;}return main.arranger_;}
    static TrackAutomationView& automation(MainComponent& main)
    {if(main.remoteView_){auto* view=child<TrackAutomationView>(*main.remoteView_);check(view,"Remote master dock");return *view;}return main.automationView_;}
    static MixerView& mixer(MainComponent& main)
    {if(main.remoteView_){auto* view=child<MixerView>(*main.remoteView_);check(view,"Remote mixer");return *view;}return main.mixer_;}
    static MixerResizeHandle& grip(MainComponent& main)
    {if(main.remoteView_){auto* view=child<MixerResizeHandle>(*main.remoteView_);check(view,"Remote dock grip");return *view;}return main.automationResize_;}
    static void open(MainComponent& main,bool value)
    {auto& dock=automation(main);if(dock.isVisible()!=value)arranger(main).masterAutomation_.onClick();main.resized();}
    static bridge::Json bounds(juce::Rectangle<int> r)
    {return bridge::object({{"x",r.getX()},{"y",r.getY()},{"width",r.getWidth()},{"height",r.getHeight()}});}
    static bridge::Json validate(MainComponent& main)
    {
        auto& a=arranger(main);auto& dock=automation(main);auto& mix=mixer(main);
        auto& owner=main.remoteView_?static_cast<juce::Component&>(*main.remoteView_):static_cast<juce::Component&>(main);
        if(auto* bar=child<TransportBar>(owner))for(auto* button:{&bar->metronome_,&bar->clickOutput_,&bar->followButton_})
            check(bar->getLocalBounds().contains(button->getBounds()) && button->getWidth()>=70,"Metronome/output/follow stay usable down to the 800-pixel window minimum");
        if(auto* bar=child<TransportBar>(owner))check(bar->numerator_.getWidth()>=52 && bar->denominator_.getWidth()>=52,"Actual time signature values retain readable fields in compact transport");
        check(!child<MasterTrackView>(owner),"No obsolete MasterTrackView in the production hierarchy");
        auto* piano=child<PianoRollView>(owner);check(piano,"Piano component");
        const bool editorVisible=piano->isVisible() || a.isVisible(),mixerVisible=mix.isVisible();
        const auto editor=editorVisible?(piano->isVisible()?piano->getBounds():a.getBounds()):juce::Rectangle<int>{};
        if(editorVisible && mixerVisible){check(editor.getWidth()==mix.getWidth(),"Editor retains the entire mixer width");check(!editor.intersects(mix.getBounds()),"Editor and mixer do not overlap");}
        if(editorVisible)check(owner.getLocalBounds().contains(editor),"Editor inside window");
        if(mixerVisible)check(owner.getLocalBounds().contains(mix.getBounds()),"Mixer inside window");
        if(dock.isVisible())
        {
            check(dock.channel()==0 && dock.inline_ && !dock.channelBox_.isVisible(),"The bottom dock is the single master automation editor");
            if(editorVisible)check(dock.getY()>=editor.getBottom(),"Master automation is below editor");
            if(mixerVisible)check(dock.getBottom()<=mix.getY(),"Master automation is above mixer");
            const auto aligned=editorVisible?editor:mix.getBounds();check(dock.getX()==aligned.getX() && dock.getWidth()==aligned.getWidth(),"Dock shares the musical gutter and full width");
            check(owner.getLocalBounds().contains(dock.getBounds()),"Dock inside window");
            check(!dock.laneBounds(0).isEmpty() && !dock.laneBounds(1).isEmpty(),"Master volume and pan are visible without project edits");
            check(dock.matchesMcpState(),"Dock shows the command model automation without duplicated points");
            if(a.isVisible())
            {check(dock.songX(a.viewStartTick()+960)==184+ a.timelineZoom(),"Automation uses arranger zoom, scroll and canonical musical ticks");}
        }
        return bridge::object({{"editor",bounds(editor)},{"editorVisible",editorVisible},{"mixerVisible",mixerVisible},{"automation",bounds(dock.getBounds())},{"automationOpen",dock.isVisible()},{"mixer",bounds(mix.getBounds())},{"remote",bool(main.remoteView_)},{"piano",piano->isVisible()},{"rightEditor",false},{"revision",bridge::id(main.commands_.snapshot().revision)}});
    }
    static bridge::Json action(MainComponent& main,const bridge::Json& request,const juce::File& directory)
    {
        const auto operation=request["operation"].toString();
        if(operation=="language" || operation=="about" || operation=="closeLanguageDialogs")return language40GuiAction(main,request,directory);
        if(operation=="transport")
        {
            auto& owner=main.remoteView_?static_cast<juce::Component&>(*main.remoteView_):static_cast<juce::Component&>(main);
            auto* bar=child<TransportBar>(owner);check(bar,"Production transport exists");const auto control=request["control"].toString();
            juce::TextButton* button=control=="metronome"?&bar->metronome_:control=="output"?&bar->clickOutput_:control=="follow"?&bar->followButton_:control=="play"?&bar->play_:control=="stop"?&bar->stop_:control=="record"?&bar->record_:nullptr;
            if(button){check(button->isEnabled() && bool(button->onClick),"Actual transport control enabled");button->onClick();}
            else if(control=="tempo"){bar->tempo_.setValue(double(request["value"]),juce::sendNotificationSync);}
            else if(control=="meter"){bar->numerator_.setSelectedId(int(request["numerator"]),juce::dontSendNotification);bar->denominator_.setSelectedId(int(request["denominator"]),juce::dontSendNotification);bar->numerator_.onChange();}
            else if(control=="seek"){bar->seek_.setText(request["position"].toString(),false);bar->seek_.onReturnKey();}
            else if(control=="loop"){bar->loop_.onClick();}
            else if(control=="scroll"){if(auto* piano=child<PianoRollView>(owner);piano && piano->isVisible()){piano->timeline_.manual();piano->timeline_.scrollPixels(240);}else{auto& a=arranger(main);a.scrollBarMoved(&a.horizontal_,a.viewStart_+960);}}
            else if(control=="zoom"){auto* piano=child<PianoRollView>(owner);check(piano && piano->isVisible(),"Piano zoom visible");piano->zoom_.setValue(double(request["value"]),juce::sendNotificationSync);}
            else check(control=="status","Known transport control");
        }
        else if(operation=="remoteFile")
        {
            check(bool(main.remoteView_),"Remote file action uses selected host");const auto caption=l10n::tr(bool(request["load"])?"common.open":"common.save").render();
            const auto click=[&](auto&& self,juce::Component& parent)->bool
            {for(auto* child:parent.getChildren()){if(auto* button=dynamic_cast<juce::TextButton*>(child);button && button->getButtonText()==caption){check(button->isEnabled() && bool(button->onClick),"Actual remote file button enabled");button->onClick();return true;}if(self(self,*child))return true;}return false;};
            check(click(click,*main.remoteView_),"Actual remote file button found");
        }
        else if(operation=="remoteFileChoice")
        {
            check(main.externalLifecycleDecisionsForTest_ && bool(main.remoteFileChoiceForTest_),"An actual owner file choice is pending in this isolated QA instance");
            const auto leaf=request["filename"].toString();const auto path=std::filesystem::u8path(leaf.toStdString());check(!leaf.isEmpty() && path==path.filename() && path!="." && path!="..","QA file selection stays in isolated output");
            auto choose=std::exchange(main.remoteFileChoiceForTest_,{});choose(std::filesystem::u8path(directory.getChildFile(leaf).getFullPathName().toStdString()));
        }
        else if(operation=="open")open(main,true);
        else if(operation=="close")open(main,false);
        else if(operation=="resize")
        {const auto w=int(request["width"]),h=int(request["height"]);check(w>=800 && w<=2560 && h>=600 && h<=1800,"Bounded GUI size");if(auto* top=main.getTopLevelComponent();top!=&main)top->setSize(w,h);else main.setSize(w,h);main.resized();}
        else if(operation=="drag")
        {auto& handle=grip(main);handle.onBegin();handle.onResize(int(request["delta"]),true);}
        else if(operation=="inline")
        {std::uint64_t id{};check(bridge::unsignedId(request["track"],id),"Track ID");arranger(main).setAutomationExpanded(id,request["open"].isBool()?bool(request["open"]):true);if(request["height"].isInt())arranger(main).setAutomationHeight(id,int(request["height"]));}
        else if(operation=="view")
        {check(!main.remoteView_,"Local DAW view preference");const auto mode=int(request["mode"]);check(mode>=0 && mode<=2,"Existing arranger/mixer/combined view");main.setDawView(static_cast<control::DawView>(mode));}
        else if(operation=="revealTrack")
        {
            std::uint64_t id{};check(bridge::unsignedId(request["track"],id),"Reveal track ID");auto& a=arranger(main);
            const auto row=std::find_if(a.tracks_.begin(),a.tracks_.end(),[&](const auto& t){return t.info.id==id;});check(row!=a.tracks_.end(),"Existing track to reveal");
            a.vertical_.setCurrentRangeStart(a.trackTop(std::size_t(row-a.tracks_.begin())),juce::dontSendNotification);a.scrollBarMoved(&a.vertical_,a.vertical_.getCurrentRangeStart());
        }
        else if(operation=="scrollMaster")
        {
            juce::Viewport* viewport{};for(auto* c:mixer(main).getChildren())if(auto* v=child<juce::Viewport>(*c))viewport=v;
            check(viewport,"Existing master channel scroll viewport");viewport->setViewPosition(0,std::clamp(int(request["y"]),0,440));
        }
        else if(operation=="piano")
        {std::uint64_t id{};check(bridge::unsignedId(request["clip"],id),"Clip ID");if(main.remoteView_)arranger(main).onOpenMidiClip(id);else main.openPiano(id);}
        else if(operation=="arranger")
        {if(main.remoteView_){auto* piano=child<PianoRollView>(*main.remoteView_);piano->onClose();}else main.showArranger();}
        else if(operation=="point")
        {
            auto* view=&automation(main);std::uint64_t track{};
            if(request.hasProperty("track")){check(bridge::unsignedId(request["track"],track),"Point track ID");if(track){arranger(main).setAutomationExpanded(track,true);view=arranger(main).automationEditorForTest(track);}}
            check(view,"Actual automation editor");const auto lane=int(request["lane"]);check(lane>=0 && lane<2,"Volume or pan");
            model::AutomationPoint point{0,model::Tick(int(request["tick"])),double(request["value"])};const auto position=view->position(unsigned(lane),point);
            const auto range=view->laneBounds(unsigned(lane));check(range.contains(position.roundToInt()),"GUI point inside visible musical timeline");
            juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(),position,juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,view,view,juce::Time::getCurrentTime(),position,juce::Time::getCurrentTime(),2,false);
            view->mouseDoubleClick(event);
        }
        else if(operation=="createTrack")arranger(main).createTrack(static_cast<model::TrackKind>(int(request["kind"])));
        else if(operation=="renameTrack")
        {auto& a=arranger(main);std::uint64_t track{};check(bridge::unsignedId(request["track"],track),"Rename target");a.selectTrack(track);a.trackName_.setText(request["name"].toString());a.rename_.onClick();}
        else if(operation=="deleteTrack")
        {auto& a=arranger(main);std::uint64_t track{};check(bridge::unsignedId(request["track"],track),"Delete target");a.selectTrack(track);a.deleteTrack_.onClick();}
        else if(operation=="createClip")
        {auto& a=arranger(main);std::uint64_t track{};check(bridge::unsignedId(request["track"],track),"Clip target");a.selectTrack(track);a.addClip_.onClick();}
        else if(operation=="command")
        {const auto command=bridge::decodeRemoteUiCommand(request["command"]);check(bool(command),"Known bounded GUI command");const auto result=arranger(main).send(*command);check(result.ok(),control::errorMessage(result.error));}
        else if(operation=="midiGesture")
        {
            auto& owner=main.remoteView_?static_cast<juce::Component&>(*main.remoteView_):static_cast<juce::Component&>(main);
            auto* piano=child<PianoRollView>(owner);check(piano && piano->hasClip(),"Open actual Piano Roll");
            model::MidiNote note;note.pitch=int(request["pitch"]);note.startTick=model::Tick(int(request["tick"]));note.lengthTicks=240;
            const auto point=piano->noteBounds(note).getCentre();check(piano->grid().contains(point),"MIDI gesture inside actual Piano Roll");
            const auto event=juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point.toFloat(),juce::ModifierKeys::leftButtonModifier,1,0,0,0,0,piano,piano,juce::Time::getCurrentTime(),point.toFloat(),juce::Time::getCurrentTime(),1,false);
            piano->mouseDown(event);piano->mouseUp(event);
        }
        else if(operation=="undo" || operation=="redo")
        {auto& a=arranger(main);check(a.send(operation=="undo"?control::Command{control::Undo{}}:control::Command{control::Redo{}}).ok(),"GUI history dispatch");}
        else check(operation=="status","Known layout operation");
        auto result=validate(main);result.getDynamicObject()->setProperty("remoteFileChoicePending",bool(main.remoteFileChoiceForTest_));
        const auto project=arranger(main).commands_.clusterProject();auto tracks=bridge::array();
        for(const auto& t:project->tracks)
        {auto clips=bridge::array();for(const auto& c:t.clips){auto notes=bridge::array();for(const auto& n:c.notes)notes.append(bridge::object({{"id",bridge::id(n.id)},{"pitch",n.pitch},{"tick",double(n.startTick)},{"length",double(n.lengthTicks)}}));clips.append(bridge::object({{"id",bridge::id(c.id)},{"name",juce::String::fromUTF8(c.name.c_str())},{"notes",notes}}));}tracks.append(bridge::object({{"id",bridge::id(t.id)},{"kind",int(t.kind)},{"name",juce::String::fromUTF8(t.name.c_str())},{"volume",t.mixer.volume},{"pan",t.mixer.pan},{"clips",clips}}));}
        result.getDynamicObject()->setProperty("visibleTracks",tracks);
        auto& owner=main.remoteView_?static_cast<juce::Component&>(*main.remoteView_):static_cast<juce::Component&>(main);
        if(auto* bar=child<TransportBar>(owner))
        {
            auto* piano=child<PianoRollView>(owner);auto& a=arranger(main);const auto tick=a.isVisible()?a.playhead_:piano->timeline_.tick(piano->timeline_.x(piano->playhead_+piano->clipOrigin()));
            const auto width=a.isVisible()?a.timeline().getWidth():piano->timeline_.width();const auto x=a.isVisible()?(tick-a.viewStart_)*a.pixelsPerTick():piano->timeline_.x(tick)-piano->timeline_.left();
            result.getDynamicObject()->setProperty("transport",bridge::object({{"clock",bar->synchronization_},{"metronome",bar->metronome_.getToggleState()},{"output",bar->clickOutput_.getToggleState()},{"follow",bar->follow && bar->follow->active()},{"suspended",bar->follow && bar->follow->suspended},{"tick",tick},{"playheadX",x},{"timelineWidth",width},{"start",a.isVisible()?a.viewStart_:piano->timeline_.start()},{"masterX",automation(main).songX(tick)},{"controlsInside",bar->getLocalBounds().contains(bar->followButton_.getBounds())}}));
        }
        auto* view=&automation(main);std::uint64_t track{};
        if(request.hasProperty("track") && bridge::unsignedId(request["track"],track) && track)view=arranger(main).automationEditorForTest(track);
        if(view)
        {
            view->refresh();auto curves=bridge::array();for(unsigned lane=0;lane<2;++lane){auto points=bridge::array();for(const auto& p:view->points_[lane])points.append(bridge::object({{"id",bridge::id(p.id)},{"tick",double(p.tick)},{"value",p.value},{"curve",int(p.curveType)}}));curves.append(bridge::object({{"enabled",view->info_.enabled[lane]},{"points",points}}));}
            result.getDynamicObject()->setProperty("curves",curves);result.getDynamicObject()->setProperty("mode",int(view->info_.mode));
        }
        const auto leaf=request["screenshot"].toString();
        if(leaf.isNotEmpty())
        {
            check(leaf==juce::File::createLegalFileName(leaf) && leaf.endsWith(".png"),"Bounded PNG filename");
            const auto file=directory.getChildFile(leaf);auto stream=file.createOutputStream();check(bool(stream),"Screenshot output");stream->setPosition(0);stream->truncate();
            check(juce::PNGImageFormat().writeImageToStream(main.createComponentSnapshot(main.getLocalBounds()),*stream),"Actual native GUI screenshot");
            result.getDynamicObject()->setProperty("screenshot",leaf);
        }
        return result;
    }
    static void run(const juce::File& directory)
    {
        const auto root=std::filesystem::u8path(directory.getFullPathName().toStdString());
        std::filesystem::remove(root/"arranger-automation.json.master");std::filesystem::remove(root/"remote.json.master");
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService commands(*audio);
        std::vector<model::ObjectId> tracks;
        for(const auto kind:{model::TrackKind::midi,model::TrackKind::audio,model::TrackKind::submix,model::TrackKind::clusterHost})
        {const auto created=commands.execute(control::AddTrack{kind,"Layout QA"});check(created.ok(),"Create each track kind");tracks.push_back(created.id);}
        const auto clip=commands.execute(control::AddMidiClip{tracks[0],{1,1,0},15360,"Automation QA"});check(clip.ok(),"MIDI clip");
        check(commands.execute(control::AddMasterAutomationPoint{model::MasterParameter::volume,960,.4}).ok(),"Existing master volume");
        check(commands.execute(control::AddMasterAutomationPoint{model::MasterParameter::pan,1920,-.3}).ok(),"Existing master pan");
        const auto before=commands.clusterProject();const auto revision=commands.snapshot().revision;int savedHeight{};
        {
        MainComponent main(commands,root/"workspace.pref");main.setSize(1680,1500);main.setVisible(true);main.setDawView(control::DawView::combined);
        main.arranger_.refresh();
        for(const auto id:tracks)
        {main.arranger_.setAutomationExpanded(id,true);check(!main.arranger_.automationBounds(id).isEmpty(),"Inline lane exists for MIDI, audio, submix and cluster");main.arranger_.setAutomationExpanded(id,false);}
        for(const auto size:{juce::Point<int>{800,600},{1280,800},{1680,1500},{2560,1600}})
        {main.setSize(size.x,size.y);open(main,true);validate(main);open(main,false);validate(main);}
        main.setSize(1680,1500);open(main,true);main.automationResize_.onBegin();main.automationResize_.onResize(90,true);validate(main);
        savedHeight=main.automationHeight_;
        main.openPiano(clip.id);validate(main);
        const auto start=main.pianoRoll_.timeline().start();juce::MouseWheelDetails wheel{};wheel.deltaX=-.7f;
        juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(),{400,100},juce::ModifierKeys(),1,0,0,0,0,&main.automationView_,&main.automationView_,juce::Time::getCurrentTime(),{400,100},juce::Time::getCurrentTime(),1,false);
        main.automationView_.mouseWheelMove(event,wheel);check(main.pianoRoll_.timeline().start()>start,"Master dock wheel also scrolls the bound piano timeline");
        main.setSize(1000,800);validate(main);check(main.automationView_.getHeight()>=140 && main.pianoRoll_.getHeight()>=270,"Small piano window retains both editor minima");
        main.setSize(1680,1500);main.showArranger();validate(main);
        for(const auto view:{control::DawView::arranger,control::DawView::mixer,control::DawView::combined}){main.setDawView(view);validate(main);}
        main.arranger_.revealAnalysisTick(4320);validate(main);
        check(commands.clusterProject()==before && commands.snapshot().revision==revision,"Toggle, resize and piano changes preserve exact model and revision");
        {
            RemoteHostView remote(main.aiBridge_,"offline-layout-host","Offline QA");remote.setAutomationPreference(root/"remote.json");remote.setSize(1280,1000);remote.setVisible(true);
            auto* a=child<ArrangerView>(remote);auto* dock=child<TrackAutomationView>(remote);auto* mix=child<MixerView>(remote);auto* handle=child<MixerResizeHandle>(remote);
            check(a && dock && mix && handle && !child<MasterTrackView>(remote),"Remote hierarchy contains no right master editor");
            for(const auto size:{juce::Point<int>{800,600},{1280,800},{2560,1600}})
            {remote.setSize(size.x,size.y);if(!dock->isVisible())a->masterAutomation_.onClick();remote.resized();check(a->getWidth()==remote.getWidth() && dock->getWidth()==a->getWidth(),"Remote arranger retains all horizontal space");check(a->getBottom()<=dock->getY() && dock->getBottom()<=mix->getY() && remote.getLocalBounds().contains(mix->getBounds()),"Remote vertical stacking at each window size");}
            handle->onBegin();handle->onResize(75,true);const auto expected=dock->getHeight();
            RemoteHostView reopened(main.aiBridge_,"offline-layout-host","Offline QA");reopened.setSize(2560,1600);reopened.setVisible(true);reopened.setAutomationPreference(root/"remote.json");check(child<TrackAutomationView>(reopened)->isVisible() && child<TrackAutomationView>(reopened)->getHeight()==expected,"Remote restart restores host preference");
            RemoteHostView other(main.aiBridge_,"other-host","Other QA");other.setAutomationPreference(root/"other.json");check(!child<TrackAutomationView>(other)->isVisible(),"Different host does not inherit automation state");
        }
        check(commands.clusterProject()==before && commands.snapshot().revision==revision,"Remote presentation never edits local song");
        }
        {MainComponent reopened(commands,root/"workspace.pref");reopened.setSize(1680,1500);reopened.setVisible(true);check(reopened.showAutomation_ && reopened.automationHeight_==savedHeight,"Restart restores local open state and requested height");validate(reopened);}
        const auto settings=AutomationDockPreference{500,true,root/"invalid.json"};settings.save();AutomationDockPreference loaded;loaded.load(settings.path);check(loaded.height==500 && loaded.open,"Standalone preference roundtrip");
        std::cout<<"PASS automation layout: inline kinds, local/remote stacking, full width, resize, restart, host isolation, piano, timeline, data and revision invariance\n";
    }
};
}
bool runAutomationLayoutTests(const juce::File& directory)
{try{opendaw::ui::AutomationLayoutTestAccess::run(directory);return true;}catch(const std::exception& e){std::cerr<<"FAIL automation layout: "<<e.what()<<'\n';return false;}}
opendaw::bridge::Json performAutomationLayoutGuiAction(opendaw::ui::MainComponent& main,const opendaw::bridge::Json& request,const juce::File& directory)
{return opendaw::ui::AutomationLayoutTestAccess::action(main,request,directory);}
