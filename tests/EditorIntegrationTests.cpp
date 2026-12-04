#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "EditorIntegrationTests.h"
#include <opendaw/devices/JuceAudioService.h>
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#include "OwnedWindowActivation.h"
namespace
{
std::vector<juce::Component*> descendants(juce::Component* root){std::vector<juce::Component*> out;for(auto* c:root->getChildren()){out.push_back(c);auto nested=descendants(c);out.insert(out.end(),nested.begin(),nested.end());}return out;}

using namespace opendaw;
bool rawInputMode{};HWND keyboardTarget{};
// Test-only observation of message-class traffic. No message payloads, window
// titles, key codes or text are retained, and the hook never changes dispatch.
struct QueueProbe
{
    inline static thread_local QueueProbe* current{};
    std::uint64_t paint{},mouse{},keyboard{},timer{},custom{},other{};
    struct CustomType{UINT type{};std::uint64_t count{};};CustomType customTypes[16]{};
    HHOOK hook{};
    QueueProbe(){current=this;hook=SetWindowsHookExW(WH_GETMESSAGE,observe,nullptr,GetCurrentThreadId());}
    ~QueueProbe()
    {
        if(hook)UnhookWindowsHookEx(hook);current=nullptr;
        std::cout<<"QA_QUEUE_COUNTS paint="<<paint<<" mouse="<<mouse<<" keyboard="<<keyboard
                 <<" timer="<<timer<<" custom="<<custom<<" other="<<other<<std::endl;
        for(const auto& row:customTypes)if(row.count)std::cout<<"QA_QUEUE_CUSTOM type="<<row.type<<" count="<<row.count<<std::endl;
    }
    static LRESULT CALLBACK observe(int code,WPARAM removed,LPARAM parameter)
    {
        if(code>=0 && removed==PM_REMOVE && current)
        {
            const auto type=reinterpret_cast<const MSG*>(parameter)->message;
            if(type==WM_PAINT || type==WM_NCPAINT)++current->paint;
            else if(type>=WM_MOUSEFIRST && type<=WM_MOUSELAST)++current->mouse;
            else if(type>=WM_KEYFIRST && type<=WM_KEYLAST)++current->keyboard;
            else if(type==WM_TIMER)++current->timer;
            else if(type>=WM_USER)
            {
                ++current->custom;
                for(auto& row:current->customTypes)if(row.type==type || row.count==0){row.type=type;++row.count;break;}
            }
            else ++current->other;
        }
        return CallNextHookEx(nullptr,code,removed,parameter);
    }
};
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void pump(int ms){check(juce::MessageManager::getInstance()->runDispatchLoopUntil(ms),"Nested test message loop was stopped");}
template<class F> void until(F ready,int ms=30000)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
    while(!ready() && std::chrono::steady_clock::now()<end)pump(5);
    check(ready(),"Editor fixture exceeded its bounded wait");
}
struct Pulse:juce::Timer
{
    unsigned ticks{};double last=juce::Time::getMillisecondCounterHiRes(),maximum{};
    Pulse(){startTimer(5);}~Pulse() override{stopTimer();}
    void timerCallback() override{const auto now=juce::Time::getMillisecondCounterHiRes();maximum=std::max(maximum,now-last);last=now;++ticks;}
};
juce::String handle(HWND h){return juce::String::toHexString(reinterpret_cast<juce::int64>(h));}
juce::var nativeWindow(HWND h)
{
    auto* o=new juce::DynamicObject;juce::var value(o);wchar_t name[128]{};GetClassNameW(h,name,128);RECT r{};GetWindowRect(h,&r);
    DWORD pid{};const auto tid=GetWindowThreadProcessId(h,&pid);
    o->setProperty("hwnd",handle(h));o->setProperty("parent",handle(GetParent(h)));o->setProperty("owner",handle(GetWindow(h,GW_OWNER)));
    o->setProperty("class",juce::String(name));o->setProperty("thread",static_cast<juce::int64>(tid));o->setProperty("process",static_cast<juce::int64>(pid));
    o->setProperty("visible",IsWindowVisible(h)!=FALSE);o->setProperty("enabled",IsWindowEnabled(h)!=FALSE);o->setProperty("minimized",IsIconic(h)!=FALSE);
    o->setProperty("style",static_cast<juce::int64>(GetWindowLongPtrW(h,GWL_STYLE)));o->setProperty("ex_style",static_cast<juce::int64>(GetWindowLongPtrW(h,GWL_EXSTYLE)));
    o->setProperty("x",static_cast<int>(r.left));o->setProperty("y",static_cast<int>(r.top));o->setProperty("width",static_cast<int>(r.right-r.left));o->setProperty("height",static_cast<int>(r.bottom-r.top));return value;
}
HWND native(juce::Component& component){auto* peer=component.getPeer();return peer?static_cast<HWND>(peer->getNativeHandle()):nullptr;}
juce::var snapshot(juce::DocumentWindow& editor,const char* phase,Pulse& pulse)
{
    auto* o=new juce::DynamicObject;juce::var value(o);const auto root=native(editor);juce::Array<juce::var> windows;
    windows.add(nativeWindow(root));EnumChildWindows(root,[](HWND h,LPARAM p)->BOOL{auto& rows=*reinterpret_cast<juce::Array<juce::var>*>(p);if(rows.size()<128)rows.add(nativeWindow(h));return TRUE;},reinterpret_cast<LPARAM>(&windows));
    GUITHREADINFO info{sizeof(info)};GetGUIThreadInfo(GetWindowThreadProcessId(root,nullptr),&info);
    o->setProperty("phase",phase);o->setProperty("modal_count",juce::Component::getNumCurrentlyModalComponents());
    o->setProperty("editor_blocked",editor.isCurrentlyBlockedByAnotherModalComponent());o->setProperty("foreground",handle(GetForegroundWindow()));
    o->setProperty("active",handle(info.hwndActive));o->setProperty("focus",handle(info.hwndFocus));o->setProperty("capture",handle(info.hwndCapture));o->setProperty("native_gui_flags",static_cast<int>(info.flags));
    o->setProperty("heartbeat_ticks",static_cast<int>(pulse.ticks));o->setProperty("heartbeat_max_ms",pulse.maximum);o->setProperty("windows",windows);return value;
}
struct MainWindow final:juce::DocumentWindow
{
    explicit MainWindow(control::CommandService& commands):DocumentWindow("OpenDAW Editor Integration QA",juce::Colours::darkgrey,closeButton)
    {setUsingNativeTitleBar(true);setContentOwned(new ui::MainComponent(commands),true);setBounds(30,30,1100,760);setVisible(true);}
    void closeButtonPressed() override{setVisible(false);}
};
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> engine=std::make_unique<engine::AudioEngine>();
    control::CommandService commands{*engine};std::shared_ptr<plugins::Vst3Host> host;std::unique_ptr<MainWindow> main;
    model::PluginDescription description;model::ObjectId track{},slot{};unsigned mouseChecks{},keyboardChecks{};juce::Component::SafePointer<juce::DialogWindow> effectsWindow;
    Fixture(const std::filesystem::path& directory,const juce::String& plugin)
    {
        const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("OpenDAWPluginScanner.exe");
        host=std::make_shared<plugins::Vst3Host>(directory/"host",std::filesystem::u8path(scanner.getFullPathName().toStdString()));
        check(host->action({control::PluginActionKind::rescan,0,{plugin.toStdString()}},0).ok(),"Isolated editor fixture scan failed");
        until([&]{for(const auto& entry:host->catalog())if(entry.status=="OK" && entry.description.instrument && juce::File(entry.description.path)==juce::File(plugin)){description=entry.description;return true;}return false;});
        commands.setPluginController(host.get());host->connect(&commands);engine->setPluginFactory(host);
        track=commands.execute(control::AddTrack{model::TrackKind::midi,"Editor QA"}).id;load();main=std::make_unique<MainWindow>(commands);
    }
    ~Fixture(){main.reset();host->closeEditors();host->connect(nullptr);commands.setPluginController(nullptr);engine->setPluginFactory({});engine->shutdown();host->drainDisposals();}
    void load()
    {
        diagnostics::GuiOperation operation("QA_MODEL_LOAD_BEGIN",0,{},true);
        const auto result=commands.execute(control::PluginTransaction{{control::LoadPlugin{track,0,true,description}}});check(result.ok(),"Instrument model load failed");slot=result.id;operation.phase("QA_GRAPH_WAIT");
        until([&]{const auto status=engine->buildStatus();return status->revision==commands.snapshot().revision && !status->building && host->parameterCount(slot)>0;});
    }
    juce::DialogWindow* browser()
    {
        auto* content=dynamic_cast<ui::MainComponent*>(main->getContentComponent());check(content!=nullptr,"Main UI missing");
        const auto menu=content->getMenuForIndex(7,"Plugins");int action{};
        for(juce::PopupMenu::MenuItemIterator i(menu,true);i.next();)if(i.getItem().text.contains("VST3-Browser"))action=i.getItem().itemID;
        check(action!=0,"Production VST3 browser menu action missing");content->menuItemSelected(action,7);pump(50);
        auto& desktop=juce::Desktop::getInstance();for(int i=0;i<desktop.getNumComponents();++i)if(auto* d=dynamic_cast<juce::DialogWindow*>(desktop.getComponent(i));d && d->getName()==opendaw::ui::l10n::tr("plugins.browser").render())return d;
        throw std::runtime_error("Production browser window missing");
    }
    juce::DialogWindow* channelBrowser(bool nested)
    {
        auto* content=main->getContentComponent();ui::MixerView* mixer=nullptr;
        for(auto* child:content->getChildren())if(auto* candidate=dynamic_cast<ui::MixerView*>(child))mixer=candidate;
        check(mixer!=nullptr,"Production mixer missing");mixer->showEffects(track);pump(50);
        auto& desktop=juce::Desktop::getInstance();for(int i=0;i<desktop.getNumComponents();++i)if(auto* d=dynamic_cast<juce::DialogWindow*>(desktop.getComponent(i));d && d->getName()=="Spur-Inserts")effectsWindow=d;
        check(effectsWindow!=nullptr,"Production channel inserts missing");if(!nested)return effectsWindow.getComponent();
        juce::TextButton* launch=nullptr;for(auto* child:descendants(effectsWindow->getContentComponent()))if(auto* b=dynamic_cast<juce::TextButton*>(child);b && b->getButtonText()=="VST3 laden / Parameter")launch=b;
        check(launch!=nullptr,"Channel VST3 launch button missing");const auto click=launch->onClick;click();pump(60);
        for(int i=0;i<desktop.getNumComponents();++i)if(auto* d=dynamic_cast<juce::DialogWindow*>(desktop.getComponent(i));d && d->getName()=="VST3-FX ersetzen / Parameter")return d;
        throw std::runtime_error("Production channel VST3 browser missing");
    }
    juce::DocumentWindow* open()
    {
        check(host->action({control::PluginActionKind::editor,slot},commands.snapshot().revision).ok(),"Native editor action failed");pump(600);return editorWindow();
    }
    juce::DocumentWindow* editorWindow()
    {
        auto& desktop=juce::Desktop::getInstance();for(int i=0;i<desktop.getNumComponents();++i)if(auto* w=dynamic_cast<juce::DocumentWindow*>(desktop.getComponent(i));w && w->getName()==juce::String(description.name))return w;
        throw std::runtime_error("Native editor window missing");
    }
    double gain(){for(const auto& p:host->parameters(slot,0,128))if(p.name=="Gain")return p.value;throw std::runtime_error("QA gain parameter missing");}
};
void press(INPUT down,INPUT up)
{
    check(SendInput(1,&down,sizeof(INPUT))==1,"QA input down failed");
    struct Release{INPUT up;bool held{true};~Release(){if(held)SendInput(1,&up,sizeof(INPUT));}}release{up};
    // The fixture injects on the GUI thread. Dispatch the down transition while
    // the physical button/key is still held; batching down+up before pumping
    // allows Windows pointer messages to coalesce the click away.
    pump(30);check(SendInput(1,&up,sizeof(INPUT))==1,"QA input up failed");release.held=false;pump(100);
}
HWND inputTarget(juce::DocumentWindow& editor,juce::Point<int> screen)
{
    const auto root=native(editor);check(!editor.isCurrentlyBlockedByAnotherModalComponent(),"QA input blocked by genuine modality");
    auto target=root;for(unsigned depth=0;depth<16;++depth){POINT point{screen.x,screen.y};ScreenToClient(target,&point);
        const auto child=ChildWindowFromPointEx(target,point,CWP_SKIPINVISIBLE|CWP_SKIPDISABLED|CWP_SKIPTRANSPARENT);if(!child || child==target)break;target=child;}
    check(IsChild(root,target) && GetWindowThreadProcessId(target,nullptr)==GetCurrentThreadId(),"QA native child HWND/thread mismatch");return target;
}
void mouseClick(juce::DocumentWindow& editor,unsigned trial)
{
    const auto root=native(editor);const auto point=editor.getContentComponent()->localPointToGlobal(juce::Point<int>{130+static_cast<int>(trial%2)*40,169});
    keyboardTarget=inputTarget(editor,point);
    // JUCE's native mouse-up hit test consults the actual desktop pointer as
    // well as the posted coordinates. Keep it inside the controlled QA pad.
    editor.toFront(true);check(SetCursorPos(point.x,point.y)!=FALSE,"QA pointer placement failed");pump(20);
    if(!rawInputMode)
    {
          SetWindowPos(root,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);pump(20);
          const POINT ownedPoint{point.x,point.y};const auto hit=WindowFromPoint(ownedPoint);
          check(hit==root || IsChild(root,hit),"Posted QA pointer is occluded; no input sent");
        // Native HWND queue integration, independent of unrelated desktop focus.
        // The parameter callback below is the acknowledgement, not PostMessage.
        POINT local{point.x,point.y};ScreenToClient(keyboardTarget,&local);const auto position=MAKELPARAM(local.x,local.y);
        check(PostMessageW(keyboardTarget,WM_MOUSEMOVE,0,position)!=FALSE,"Native QA mouse move enqueue failed");pump(10);
        check(PostMessageW(keyboardTarget,WM_LBUTTONDOWN,MK_LBUTTON,position)!=FALSE,"Native QA mouse down enqueue failed");pump(30);
        check(PostMessageW(keyboardTarget,WM_LBUTTONUP,0,position)!=FALSE,"Native QA mouse up enqueue failed");pump(100);return;
    }
      const auto activationDeadline=juce::Time::getMillisecondCounterHiRes()+1500;
      while(!fixtures::requestOwnedForeground(editor) && juce::Time::getMillisecondCounterHiRes()<activationDeadline)pump(20);
      pump(40);
    check(GetAncestor(GetForegroundWindow(),GA_ROOT)==root,"Raw QA input refused: editor is not foreground");
    const auto left=GetSystemMetrics(SM_XVIRTUALSCREEN),top=GetSystemMetrics(SM_YVIRTUALSCREEN);
    INPUT move{};move.type=INPUT_MOUSE;move.mi.dx=MulDiv(point.x-left,65535,GetSystemMetrics(SM_CXVIRTUALSCREEN)-1);move.mi.dy=MulDiv(point.y-top,65535,GetSystemMetrics(SM_CYVIRTUALSCREEN)-1);
    move.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;check(SendInput(1,&move,sizeof(INPUT))==1,"Raw QA pointer injection failed");
    POINT actual{};GetCursorPos(&actual);const auto hit=WindowFromPoint(actual);
    check(std::abs(actual.x-point.x)<=2 && std::abs(actual.y-point.y)<=2 && (hit==root || IsChild(root,hit)),"Raw pointer missed owned editor; no click sent");
    INPUT down{},up{};down.type=up.type=INPUT_MOUSE;down.mi.dwFlags=MOUSEEVENTF_LEFTDOWN;up.mi.dwFlags=MOUSEEVENTF_LEFTUP;pump(20);press(down,up);
}
void keyboard(juce::DocumentWindow& editor)
{
    const auto root=native(editor);check(IsWindow(keyboardTarget) && IsChild(root,keyboardTarget),"Native QA keyboard target expired");
    if(!rawInputMode)
    {
        // A fixed QA Return character exercises native WM_CHAR -> JUCE control
        // dispatch. This is not an OS-wide physical keyboard simulation.
        check(PostMessageW(keyboardTarget,WM_CHAR,VK_RETURN,1)!=FALSE,"Native QA keyboard enqueue failed");pump(150);return;
    }
    GUITHREADINFO info{sizeof(info)};GetGUIThreadInfo(GetWindowThreadProcessId(root,nullptr),&info);
    check(GetAncestor(GetForegroundWindow(),GA_ROOT)==root && (info.hwndFocus==root || IsChild(root,info.hwndFocus)),"Raw keyboard refused: editor does not own foreground/focus");
    INPUT down{},up{};down.type=up.type=INPUT_KEYBOARD;down.ki.wVk=up.ki.wVk=VK_RETURN;up.ki.dwFlags=KEYEVENTF_KEYUP;press(down,up);
}
void input(Fixture& fixture,juce::DocumentWindow& editor)
{
    const auto before=fixture.gain();mouseClick(editor,fixture.mouseChecks);std::cout<<"QA mouse trial="<<(fixture.mouseChecks+1)<<" before="<<before<<" after="<<fixture.gain()<<std::endl;check(std::abs(before-fixture.gain())>.1,"QA mouse did not change the native plugin parameter");++fixture.mouseChecks;
    const auto clicked=fixture.gain();keyboard(editor);std::cout<<"QA keyboard trial="<<(fixture.keyboardChecks+1)<<" before="<<clicked<<" after="<<fixture.gain()<<std::endl;check(std::abs(clicked-fixture.gain())>.1,"QA keyboard did not change the native plugin parameter");++fixture.keyboardChecks;
}
}
#endif
bool runEditorIntegrationTests(const juce::StringArray& args)
{
#if JUCE_WINDOWS
    using namespace opendaw;
    try
    {
        check(args.size()==4,"Expected editor mode, plugin path and output directory");
        const auto mode=args[1].unquoted();rawInputMode=mode=="qa_raw_input" || mode=="qa_raw_devices";const bool fm8=mode.contains("fm8");const auto directory=std::filesystem::u8path(args[3].unquoted().toStdString());std::filesystem::create_directories(directory);
        diagnostics::configure(directory/"diagnostics");QueueProbe queueProbe;Pulse pulse;Fixture fixture(directory,args[2].unquoted());juce::Array<juce::var> snapshots;
        std::unique_ptr<devices::JuceAudioService> devicePoll;
        if(mode=="qa_raw_devices")
        {
            // Real production 5-ms polling, no physical device is opened.
            devicePoll=std::make_unique<devices::JuceAudioService>(*fixture.engine);pump(300);diagnostics::flush();
            for(const auto& line:diagnostics::recent())check(line.find("boundary=AUDIO_DEVICE_TIMER")==line.npos,"Fast device polling flooded native cursor-boundary diagnostics");
        }
        const auto volume=fixture.host->parameterInfo(fixture.slot,"116");const auto volumeBefore=volume?volume->value:-1.0;double volumeAfter=volumeBefore;
        bool inspected=false;
        auto save=[&]{auto* o=new juce::DynamicObject;juce::var result(o);o->setProperty("snapshots",snapshots);o->setProperty("input_transport",fm8?"lifecycle_only":rawInputMode?"send_input_diagnostic":"native_hwnd_queue");o->setProperty("heartbeat_max_ms",pulse.maximum);o->setProperty("qa_mouse_checks",static_cast<int>(fixture.mouseChecks));o->setProperty("qa_keyboard_checks",static_cast<int>(fixture.keyboardChecks));o->setProperty("fm8_controls_verified",fm8 && inspected && std::abs(volumeAfter-volumeBefore)>1e-5);o->setProperty("fm8_master_volume_before",volumeBefore);o->setProperty("fm8_master_volume_after",volumeAfter);o->setProperty("heartbeat_over_watchdog",pulse.maximum>=2000);std::ofstream(directory/"windows.json")<<juce::JSON::toString(result).toStdString();};
        auto* browser=mode=="qa_effects"?fixture.channelBrowser(false):mode.startsWith("qa_channel")?fixture.channelBrowser(true):fixture.browser();auto* editor=fixture.open();const auto first=native(*editor);snapshots.add(snapshot(*editor,"first_open",pulse));save();
        const bool blocked=editor->isCurrentlyBlockedByAnotherModalComponent();const auto before=pulse.ticks;pump(150);check(pulse.ticks>before+5,"GUI heartbeat stopped while editor was open");
        if(blocked){browser->closeButtonPressed();pump(100);if(fixture.effectsWindow){fixture.effectsWindow->closeButtonPressed();pump(80);}snapshots.add(snapshot(*editor,"browser_dismissed",pulse));save();if(!fm8)input(fixture,*editor);save();throw std::runtime_error(fm8?"Production browser is modal and blocks the FM8 editor; native controls not yet verified":"Production browser is modal and blocks the separate native editor; input works after browser dismissal");}
        if(!fm8)input(fixture,*editor);
        if(mode=="qa_modal_guard")
        {
            juce::DialogWindow::LaunchOptions options;options.dialogTitle="QA genuine modal dialog";auto* content=new juce::Component;content->setSize(200,100);options.content.setOwned(content);
            juce::Component::SafePointer<juce::DialogWindow> dialog=options.launchAsync();pump(40);check(editor->isCurrentlyBlockedByAnotherModalComponent(),"Host bypassed a genuine modal dialog");dialog->closeButtonPressed();pump(50);check(!editor->isCurrentlyBlockedByAnotherModalComponent(),"Editor remained blocked after modal dismissal");input(fixture,*editor);
        }
        if(mode=="qa_minimize"){editor->setMinimised(true);pump(50);snapshots.add(snapshot(*editor,"minimized",pulse));editor=fixture.open();snapshots.add(snapshot(*editor,"reopened_minimized",pulse));check(!editor->isMinimised(),"Reopened editor remained minimized");input(fixture,*editor);}
        for(int cycle=0;cycle<(mode=="qa_lifecycle" || fm8?3:1);++cycle)
        {
            // SC_CLOSE is the Windows system/taskbar close route, WM_CLOSE the direct route.
            {
                check(PostMessageW(native(*editor),cycle%2?WM_CLOSE:WM_SYSCOMMAND,cycle%2?0:SC_CLOSE,0)!=FALSE,"Close message was rejected");pump(100);
                snapshots.add(snapshot(*editor,"system_close",pulse));check(!editor->isVisible(),"System close did not hide editor");
            }
            editor=fixture.open();snapshots.add(snapshot(*editor,"reopened",pulse));check(native(*editor)==first,"Hide/reopen unexpectedly replaced the editor HWND");check(!editor->isCurrentlyBlockedByAnotherModalComponent(),"Reopened editor is modal-blocked");
            if(cycle==0 && (mode=="inspect_qa" || mode=="inspect_fm8"))
            {save();std::ofstream(directory/"ready.txt")<<GetCurrentProcessId();pump(180000);inspected=true;const auto observed=fixture.host->parameterInfo(fixture.slot,"116");if(observed)volumeAfter=observed->value;snapshots.add(snapshot(*editor,"inspection_end",pulse));save();}
            if(!fm8)input(fixture,*editor);
        }
        if(mode=="qa_channel_close")
        {
            fixture.host->closeEditors();pump(50);
            juce::TextButton* launch=nullptr;for(auto* child:descendants(browser->getContentComponent()))if(auto* b=dynamic_cast<juce::TextButton*>(child);b && b->getButtonText().contains("Editor"))launch=b;
            check(launch!=nullptr,"Channel browser editor button missing");
            struct RestoreEnv{juce::String previous=juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_EDITOR_PUMP",{});~RestoreEnv(){SetEnvironmentVariableW(L"OPENDAW_QA_EDITOR_PUMP",previous.isEmpty()?nullptr:previous.toWideCharPointer());}}restore;
            SetEnvironmentVariableW(L"OPENDAW_QA_EDITOR_PUMP",L"1");const auto parent=fixture.effectsWindow;juce::Component::SafePointer<juce::DialogWindow> child(browser);
            auto* browserView=dynamic_cast<ui::PluginBrowser*>(browser->getContentComponent());check(browserView!=nullptr,"Production browser content missing");const auto handler=browserView->onCommand;
            browserView->onCommand=[handler,parent](const control::Command& command){
                if(const auto* action=std::get_if<control::PluginAction>(&command);action && action->kind==control::PluginActionKind::editor)
                    juce::Timer::callAfterDelay(5,[parent]{if(parent)parent->closeButtonPressed();});
                return handler(command);
            };
            const auto click=launch->onClick;click();until([&]{return !parent && !child;},2000);
            check(!parent && !child,"Insert/browser caller survived queued close during native constructor");
            editor=fixture.editorWindow();snapshots.add(snapshot(*editor,"caller_closed_during_native_create",pulse));input(fixture,*editor);
        }
        if(mode=="qa_lifecycle")
        {
            const auto browserHandle=native(*browser);browser->closeButtonPressed();pump(50);check(!IsWindow(browserHandle),"Modeless browser HWND survived close");
            browser=fixture.browser();check(browser->isShowing() && !browser->isCurrentlyModal(),"Browser did not reopen modelessly");input(fixture,*editor);
        }
        save();const auto last=native(*editor);fixture.host->closeEditors();check(!IsWindow(last),"Editor HWND survived explicit closeEditors");
        check(fixture.commands.execute(control::PluginTransaction{{control::RemovePlugin{fixture.slot}}}).ok(),"Remove instrument failed");pump(100);fixture.load();editor=fixture.open();snapshots.add(snapshot(*editor,"reloaded",pulse));check(!editor->isCurrentlyBlockedByAnotherModalComponent(),"Reloaded editor is modal-blocked");if(!fm8)input(fixture,*editor);save();
        if(pulse.maximum>=2000)diagnostics::event(diagnostics::Level::warn,"editor_qa","EDITOR_QA_HEARTBEAT_GAP","max_ms="+std::to_string(pulse.maximum)+"; recorded separately from functional editor checks; production threshold unchanged");
        std::cout<<"PASS native editor "<<mode<<" heartbeat_max_ms="<<pulse.maximum<<" QA_mouse_keyboard="<<(!fm8)<<std::endl;return true;
    }
    catch(const std::exception& error){std::cerr<<"FAIL native editor: "<<error.what()<<std::endl;return false;}
#else
    (void)args;return false;
#endif
}
