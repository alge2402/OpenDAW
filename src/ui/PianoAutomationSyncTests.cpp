#include <opendaw/ui/MainComponent.h>
#include <opendaw/control/ProjectFile.h>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace opendaw::ui
{
namespace
{
void requireSync(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
juce::MouseEvent syncMouse(juce::Component& c,juce::Point<float> p,int modifiers=0,bool dragged=false,juce::Point<float> down={})
{return {juce::Desktop::getInstance().getMainMouseSource(),p,juce::ModifierKeys(modifiers),1,0,0,0,0,&c,&c,juce::Time::getCurrentTime(),down,juce::Time::getCurrentTime(),1,dragged};}
void syncPng(juce::Component& c,const std::filesystem::path& file,float scale=1)
{
    juce::PNGImageFormat png;juce::FileOutputStream out(juce::File(juce::String::fromUTF8(file.string().c_str())));
    requireSync(out.openedOk() && png.writeImageToStream(c.createComponentSnapshot(c.getLocalBounds(),true,scale),out),"Write sync GUI evidence");
}
}
bool PianoRollView::runTimelineSyncTest(const std::string& mode)
{
    const auto snapBefore=snapTicks();const auto revision=commands_.snapshot().revision;const auto notes=notes_;
    auto aligned=[&]
    {
        for(auto local:{model::Tick{0},model::Tick{960},model::Tick{3840}})
        {
            const auto actual=noteX(local),expected=juce::roundToInt(timeline_.x(clipOrigin()+double(local)));
            requireSync(actual==std::clamp(expected,-1000,getWidth()+1000),"Note rendering uses canonical global transform");
            requireSync(controllers_.x(local)==actual,"Velocity, CC and pitch-bend X match note X");
            if(actual>=keyWidth && actual<grid().getRight() && local<clip_.lengthTicks)
            {requireSync(std::abs(double(tickAt(actual)-local))<=std::ceil(1/timeline_.scale()),"Note input is inverse of rendered global X");requireSync(controllers_.tick(actual)==local,"Controller input preserves local clip time");}
        }
    };
    aligned();
    if(mode=="short_clip")
    {
        showControllers_.setToggleState(true,juce::dontSendNotification);controllers_.setVisible(true);resized();
        requireSync(clip_.lengthTicks==1 && controllers_.events_.empty(),"One-tick clip input fixture");
        const auto point=juce::Point<float>{float(noteX(0)),float(MidiControllerView::header+20)};
        controllers_.mouseDown(syncMouse(controllers_,point,juce::ModifierKeys::leftButtonModifier));controllers_.mouseUp(syncMouse(controllers_,point));
        requireSync(controllers_.events_.size()==1 && controllers_.events_[0].tick==0,"One-tick clip retains mouse event creation");
        requireSync(send(control::Undo{}).ok() && controllers_.events_.empty(),"Undo short clip controller draw");
        requireSync(send(control::Redo{}).ok() && controllers_.events_.size()==1,"Redo short clip controller draw");
        requireSync(send(control::Undo{}).ok() && controllers_.events_.empty(),"Restore short clip saved data");return true;
    }
    if(mode=="zoom")
    {
        const float anchor=float(keyWidth+grid().getWidth()*.43);const auto song=timeline_.tick(anchor);
        const auto y=scrollY_;juce::MouseWheelDetails wheel{};wheel.deltaY=.7f;
        mouseWheelMove(syncMouse(*this,{anchor,120},juce::ModifierKeys::ctrlModifier),wheel);
        requireSync(std::abs(timeline_.tick(anchor)-song)<1e-8 && scrollY_==y,"Mouse-anchored zoom preserves song tick and vertical note scroll");
        timeline_.zoom(NAN,anchor);timeline_.setStart(INFINITY);requireSync(std::isfinite(timeline_.scale()) && std::isfinite(timeline_.start()),"Reject nonfinite view inputs");
    }
    if(mode=="scroll")
    {
        const auto y=scrollY_;juce::MouseWheelDetails wheel{};wheel.deltaX=-.8f;
        const auto before=timeline_.start();mouseWheelMove(syncMouse(*this,{350,120}),wheel);
        requireSync(timeline_.start()>before && scrollY_==y,"Horizontal gesture scrolls timeline only");
        horizontal_.setCurrentRangeStart(timeline_.start()+960,juce::dontSendNotification);scrollBarMoved(&horizontal_,horizontal_.getCurrentRangeStart());
        requireSync(horizontal_.getCurrentRangeStart()==timeline_.start(),"Scrollbar and shared song start agree");
        const auto start=timeline_.start();wheel.deltaX=0;wheel.deltaY=.5f;mouseWheelMove(syncMouse(*this,{350,120}),wheel);
        requireSync(timeline_.start()==start,"Vertical note scroll leaves timeline unchanged");
        keyPressed(juce::KeyPress(juce::KeyPress::pageDownKey));requireSync(timeline_.start()>start,"Keyboard page navigation changes shared timeline");
        const auto pan=timeline_.start();mouseDown(syncMouse(*this,{450,120},juce::ModifierKeys::middleButtonModifier));mouseDrag(syncMouse(*this,{400,120},juce::ModifierKeys::middleButtonModifier,true,{450,120}));mouseUp(syncMouse(*this,{400,120}));
        requireSync(timeline_.start()>pan,"Middle-button drag pans shared timeline");
    }
    if(mode=="controllers")
    {
        showControllers_.setToggleState(true,juce::dontSendNotification);controllers_.setVisible(true);resized();
        requireSync(controllers_.lanes_.size()>=3 && controllers_.events_.size()>=2,"Actual CC/pitch bend lanes and data present");
        const auto start=timeline_.start();juce::MouseWheelDetails w{};w.deltaX=-.5f;controllers_.mouseWheelMove(syncMouse(controllers_,{400,100}),w);
        requireSync(timeline_.start()>start,"Controller horizontal wheel changes canonical timeline");
        const auto frozen=timeline_.start();w.deltaX=0;w.deltaY=-.5f;controllers_.mouseWheelMove(syncMouse(controllers_,{400,100}),w);requireSync(timeline_.start()==frozen,"Controller vertical scroll is independent");
        timeline_.setStart(0);const auto count=controllers_.events_.size();
        controllers_.mouseDown(syncMouse(controllers_,{float(keyWidth+1),float(MidiControllerView::header+20)},juce::ModifierKeys::leftButtonModifier));controllers_.mouseUp(syncMouse(controllers_,{float(keyWidth+1),float(MidiControllerView::header+20)}));
        requireSync(controllers_.events_.size()==count,"Click before global clip start creates no misplaced controller event");timeline_.setStart(clipOrigin());
    }
    aligned();requireSync(notes_==notes && snapTicks()==snapBefore && commands_.snapshot().revision==revision,"View navigation preserves notes, snap and project revision");return true;
}

bool MainComponent::runPianoAutomationSyncTest(const std::string& mode,const std::filesystem::path& dir,engine::AudioEngine* engine)
{
    try
    {
        auto send=[&](const control::Command& c){auto r=commands_.execute(c);requireSync(r.ok(),control::errorMessage(r.error));refresh();return r.id;};
        model::ObjectId track{},clip{};
        if(mode=="reopen")
        {
            requireSync(automationHeight_==340,"Fresh process restores user lane height");send(control::LoadProject{dir/"sync.opendaw"});
            track=commands_.tracks().items.front().id;clip=commands_.clips(track).items.front().id;
            model::ProjectState disk;requireSync(control::readProjectFile(dir/"sync.opendaw",disk).ok(),"Read saved sync project");control::ProjectSaveSnapshot saved;
            requireSync(commands_.prepareProjectSave(saved).ok() && *saved.project==disk,"Full project state preserved through independent reopen");
        }
        else
        {
            track=send(control::AddTrack{model::TrackKind::midi,"Piano / Automation QA"});
            clip=send(control::AddMidiClip{track,{3,1,0},15360,"Four bars at bar 3"});
            send(control::CreateNotes{clip,{{60,0,480,100,1},{64,960,480,90,1},{67,3840,960,110,1},{72,11520,960,100,1}}});
            send(control::CreateMidiEvents{clip,{{model::MidiEventKind::cc,960,1,1,64},{model::MidiEventKind::pitchBend,3840,1,0,12000}}});
            for(unsigned i=0;i<7;++i)send(control::MixerTransaction{{control::AddAutomationPoint{track,model::AutomationTarget::volume,7680+model::Tick(i)*1920,i%2?1.7:.3,static_cast<model::AutomationCurveType>(i%6)}}});
            send(control::MixerTransaction{{control::SetAutomationLane{track,model::AutomationTarget::volume,true,true}}});
            send(control::SetTempoMap{{{0,500000},{9600,750000}}});send(control::SetMeterMap{{{0,{4,4}},{11520,{3,4}}}});
        }
        if(mode=="import")
        {
            // Standard MIDI, PPQ 480 -> canonical 960 ticks, nonzero song offset.
            const unsigned char midi[]{'M','T','h','d',0,0,0,6,0,0,0,1,1,224,'M','T','r','k',0,0,0,13,0,0x90,60,100,0x83,0x60,0x80,60,0,0,0xff,0x2f,0};
            {std::ofstream out(dir/"ppq480.mid",std::ios::binary);out.write(reinterpret_cast<const char*>(midi),sizeof(midi));}
            send(control::ImportMidiFile{dir/"ppq480.mid",false,23040,false});
            const auto tracks=commands_.tracks().items;track=tracks.back().id;clip=commands_.clips(track).items.front().id;
            requireSync(commands_.notes(clip).items.front().lengthTicks==960,"MIDI import normalizes source PPQ");
        }
        if(mode=="short_clip")clip=send(control::AddMidiClip{track,{3,1,0},1,"One tick"});
        auto layout=commands_.mixerLayout();layout.visible=false;send(control::MixerTransaction{{control::SetMixerLayout{layout}}});
        openPiano(clip);showChannelAutomation(track);setSize(1280,1050);resized();
        if(mode=="transport"){send(control::SetLoopRegion{7680,11520});send(control::SetLoopEnabled{true});}
        send(control::SaveProject{dir/"view-state-saved.opendaw"});
        const auto revision=commands_.snapshot().revision;const auto dirty=commands_.snapshot().dirty;const auto selected=commands_.notes(clip).items;
        auto alignment=[&]
        {
            requireSync(automationView_.getX()==pianoRoll_.getX(),"Editor component origins agree");
            for(const auto tick:{pianoRoll_.clipOrigin(),pianoRoll_.clipOrigin()+960,pianoRoll_.clipOrigin()+3840})
                requireSync(pianoRoll_.songX(tick)==juce::roundToInt(automationView_.songX(tick)),"Exact global note/automation pixel alignment");
            requireSync(pianoRoll_.runTimelineSyncTest("geometry"),"Note/controller rendering and inverse transform");
        };
        alignment();
        if(mode=="geometry" || mode=="import")
        {
            for(auto width:{1000,1280,1600})for(auto quarter:{12.,64.,192.})
            {setSize(width,1050);resized();pianoRoll_.timeline().zoom(quarter,184);alignment();}
            for(auto factor:{1.f,1.25f,1.5f,2.f})
            {const auto x=pianoRoll_.songX(pianoRoll_.clipOrigin()+960);requireSync(juce::roundToInt(x*factor)==juce::roundToInt(automationView_.songX(pianoRoll_.clipOrigin()+960)*factor),"DPI transform preserves aligned physical pixels");}
            pianoRoll_.timeline().setStart(double(model::maxTimelineTicks)-50000);alignment();
            pianoRoll_.timeline().setStart(pianoRoll_.clipOrigin());
        }
        if(mode=="scroll" || mode=="zoom" || mode=="controllers" || mode=="short_clip")
        {
            requireSync(pianoRoll_.runTimelineSyncTest(mode),"Piano/controller gestures");const auto before=pianoRoll_.timeline().start();
            juce::MouseWheelDetails wheel{};wheel.deltaX=-.7f;automationView_.mouseWheelMove(syncMouse(automationView_,{400,100}),wheel);
            requireSync(pianoRoll_.timeline().start()>before,"Automation scroll updates piano viewport");
            const auto at=pianoRoll_.timeline().tick(400);wheel.deltaX=0;wheel.deltaY=.5f;
            automationView_.mouseWheelMove(syncMouse(automationView_,{400,100},juce::ModifierKeys::ctrlModifier),wheel);
            requireSync(std::abs(pianoRoll_.timeline().tick(400)-at)<1e-8,"Automation mouse zoom preserves anchor");alignment();
        }
        if(mode=="follow")
        {
            follow_.enabled=true;follow_.suspended=false;
            for(auto tick:{7680.25,60000.75,1000000.125,7680.5})
            {pianoRoll_.updateTransport(tick,true);automationView_.setPlayhead(tick);const auto x=pianoRoll_.timeline().x(tick);requireSync(x>=184 && x<184+pianoRoll_.timeline().width(),"Follow and loop return keep shared playhead visible");alignment();}
            follow_.manual(true);const auto start=pianoRoll_.timeline().start();pianoRoll_.updateTransport(2000000,true);requireSync(start==pianoRoll_.timeline().start(),"Manual edit suspends shared follow");
            follow_.click();pianoRoll_.updateTransport(2000000,true);requireSync(start!=pianoRoll_.timeline().start(),"Resume follows once");
            follow_.enabled=false;const auto stopped=pianoRoll_.timeline().start();pianoRoll_.updateTransport(0,true);requireSync(stopped==pianoRoll_.timeline().start(),"Disabled follow is respected");
        }
        if(mode=="transport")
        {
            requireSync(engine && engine->prepare(48000) && engine->waitForGraph(commands_.snapshot().revision),"Actual MIDI transport graph");
            engine->render(nullptr,nullptr,0);send(control::Seek{7680});send(control::Play{});follow_.enabled=true;follow_.suspended=false;
            std::array<float,512> left{},right{};double previous=7680;bool looped=false,audible=false;
            for(int i=0;i<300;++i)
            {
                engine->render(left.data(),right.data(),512);const auto tick=engine->telemetry().positionTicks;
                looped|=tick<previous;previous=tick;for(auto value:left)audible|=std::abs(value)>.00001;
                pianoRoll_.updateTransport(tick,true);automationView_.setPlayhead(tick);alignment();
                requireSync(pianoRoll_.songX(tick)==juce::roundToInt(automationView_.songX(tick)),"Actual transport playhead matches across loop and tempo map");
            }
            requireSync(looped && audible,"Actual loop return and non-silent MIDI playback");send(control::Stop{});send(control::Seek{8640});pianoRoll_.updateTransport(8640,false);automationView_.setPlayhead(8640);alignment();
        }
        if(mode=="splitter" || mode=="curves" || mode=="seed")
        {
            const auto zoom=pianoRoll_.timeline().quarterPixels();
            for(auto height:{800,1000,1300})
            {
                setSize(1000,height);resized();const auto available=pianoRoll_.getHeight()+automationView_.getHeight();
                automationResize_.onBegin();automationResize_.onResize(160,false);requireSync(!pianoRoll_.getBounds().intersects(automationView_.getBounds()) && automationView_.getHeight()>=140 && pianoRoll_.getHeight()>=270,"Splitter retains non-overlapping minimum editor heights");
                requireSync(pianoRoll_.getHeight()+automationView_.getHeight()==available,"Splitter redistributes editor height");automationResize_.onResize(-10000,true);
                requireSync(automationView_.getHeight()>=140 && pianoRoll_.timeline().quarterPixels()==zoom,"Min clamp preserves horizontal zoom");alignment();
            }
            automationHeight_=340;setSize(1280,1200);resized();saveViewPreference();requireSync(control::readWorkspacePreference(workspacePreference_).automationHeight==340,"Lane height stored in user preference");
        }
        if(mode=="curves")
        {
            const auto points=commands_.automationPoints(track,model::AutomationTarget::volume).items;
            for(auto height:{140,220,400}){automationHeight_=height;resized();alignment();requireSync(commands_.automationPoints(track,model::AutomationTarget::volume).items==points,"Resizing preserves all six segment forms and values");}
            const auto chart=double(std::max(1,automationView_.getHeight()-90)-3);
            const float x=float(automationView_.songX(pianoRoll_.clipOrigin()));const float y=float(68+chart*(1-points[0].value/2));
            automationView_.mouseDown(syncMouse(automationView_,{x,y},juce::ModifierKeys::leftButtonModifier));
            automationView_.mouseDrag(syncMouse(automationView_,{x+64,y-5},juce::ModifierKeys::leftButtonModifier,true,{x,y}));
            automationView_.mouseUp(syncMouse(automationView_,{x+64,y-5},juce::ModifierKeys::leftButtonModifier,true,{x,y}));
            requireSync(commands_.automationPoints(track,model::AutomationTarget::volume).items[0].tick!=points[0].tick,"Point drag uses global timeline at enlarged height");send(control::Undo{});
            requireSync(commands_.automationPoints(track,model::AutomationTarget::volume).items==points,"Undo point drag restores IDs, shape and values");
            automationView_.mouseDown(syncMouse(automationView_,{float(automationView_.songX(pianoRoll_.clipOrigin()+960)),float(68+chart*.5)},juce::ModifierKeys::leftButtonModifier));
            auto* toolbar=automationView_.getChildComponent(0);auto* button=dynamic_cast<juce::Button*>(toolbar?toolbar->getChildComponent(5):nullptr);
            requireSync(button && button->isEnabled(),"Segment selection enables curve buttons in synchronized view");button->onClick();
            requireSync(commands_.automationPoints(track,model::AutomationTarget::volume).items[0].curveType==model::AutomationCurveType::logarithmic && commands_.snapshot().dirty,"Curve button edits correct segment and saved marker");send(control::Undo{});
            requireSync(!commands_.snapshot().dirty,"Undo curve edit restores clean saved marker");
            const auto a=points[0].id,b=points[1].id;send(control::MixerTransaction{{control::SetAutomationSegmentCurve{track,model::AutomationTarget::volume,a,b,model::AutomationCurveType::logarithmic}}});send(control::Undo{});requireSync(commands_.automationPoints(track,model::AutomationTarget::volume).items==points,"Undo restores curve after resize");send(control::Redo{});send(control::Undo{});
        }
        else if(mode=="short_clip")requireSync(commands_.snapshot().dirty==dirty && commands_.notes(clip).items==selected,"Short clip Undo restores clean saved data");
        else requireSync(commands_.snapshot().revision==revision && commands_.snapshot().dirty==dirty && commands_.notes(clip).items==selected,"Navigation and split do not edit song or saved marker");
        if(mode=="seed")send(control::SaveProject{dir/"sync.opendaw"});
        if(mode=="heartbeat")
        {
            struct Pulse:juce::Timer{int count{};double last{},max{};void timerCallback()override{auto n=juce::Time::getMillisecondCounterHiRes();if(last)max=std::max(max,n-last);last=n;++count;}} pulse;pulse.startTimer(10);
            for(int i=0;i<60;++i){pianoRoll_.updateTransport(7680+i*960,true);juce::MessageManager::getInstance()->runDispatchLoopUntil(10);}
            requireSync(pulse.count>=25 && pulse.max<150,"GUI heartbeat during synchronized follow");
        }
        if(mode=="geometry" || mode=="splitter" || mode=="curves" || mode=="reopen")
        {pianoRoll_.timeline().setStart(pianoRoll_.clipOrigin());pianoRoll_.timeline().zoom(64,184);syncPng(*this,dir/(mode+".png"));if(mode=="geometry")syncPng(*this,dir/"dpi150.png",1.5f);}
        return true;
    }
    catch(const std::exception& e){std::cerr<<"Piano/automation sync: "<<e.what()<<'\n';return false;}
}
}
