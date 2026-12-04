#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "CursorInputTests.h"
#include <opendaw/control/CommandService.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/ui/PluginUtilityWindow.h>
#include <opendaw/model/InputDiagnostics.h>
#include <opendaw/model/Diagnostics.h>
#include <fstream>
#include <iostream>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#include "OwnedWindowActivation.h"
#endif
namespace
{
std::vector<juce::Component*> scrollDescendants(juce::Component& root){std::vector<juce::Component*> out;for(auto* c:root.getChildren()){out.push_back(c);auto nested=scrollDescendants(*c);out.insert(out.end(),nested.begin(),nested.end());}return out;}

#if JUCE_WINDOWS
using namespace opendaw;
using State=control::PluginOperationState;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
HWND native(juce::Component& component){return component.getPeer()?static_cast<HWND>(component.getPeer()->getNativeHandle()):nullptr;}
bool active(State state){return state==State::running || state==State::cancelling;}
std::uint64_t now(){return diagnostics::monotonicMicroseconds()/1000;}
struct Window:juce::DocumentWindow
{
    juce::TextButton button{"QA raw click acknowledgement"};juce::Slider velocity;unsigned clicks{};
    explicit Window():DocumentWindow("OpenDAW cursor/input QA",juce::Colours::darkgrey,closeButton)
    {
        setUsingNativeTitleBar(true);auto content=std::make_unique<juce::Component>();content->setSize(440,240);
        content->addAndMakeVisible(button);button.setBounds(25,60,380,60);button.onClick=[this]{++clicks;};
        content->addAndMakeVisible(velocity);velocity.setBounds(25,150,380,45);velocity.setRange(0,1);velocity.setValue(.5);velocity.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);velocity.setVelocityBasedMode(true);
        setContentOwned(content.release(),true);setBounds(40,40,460,310);setVisible(true);
    }
    void closeButtonPressed() override{setVisible(false);}
};
// Restores ONLY the exact count changes introduced by this QA fault. There is
// no ShowCursor loop, no production repair, and no mutation on a foreign thread.
struct HiddenFault
{
    unsigned calls{};int lastCount{};
    void hide(){do{lastCount=ShowCursor(FALSE);++calls;}while(lastCount>=0 && calls<16);check(lastCount<0,"QA could not establish a hidden cursor within its bound");}
    void restore(){while(calls){ShowCursor(TRUE);--calls;}}
    ~HiddenFault(){restore();}
};
class Session final:public CursorInputTest,private juce::Timer
{
public:
    Session(juce::StringArray args,std::function<void(bool)> finished):args_(std::move(args)),finished_(std::move(finished))
    {start_=now();startTimer(20);}
    ~Session() override
    {
        stopTimer();releaseButton();hidden_.restore();
        if(externalWindow_ && external_.hProcess){DWORD pid{};GetWindowThreadProcessId(externalWindow_,&pid);if(pid==external_.dwProcessId)PostMessageW(externalWindow_,WM_CLOSE,0,0);}
        if(external_.hProcess){if(WaitForSingleObject(external_.hProcess,1500)==WAIT_TIMEOUT)TerminateProcess(external_.hProcess,91);CloseHandle(external_.hProcess);CloseHandle(external_.hThread);}
        browser_.reset();if(host_){host_->closeEditors();host_->connect(nullptr);commands_->setPluginController(nullptr);engine_->setPluginFactory({});engine_->shutdown();host_->drainDisposals();}
        main_.reset();
    }
private:
    void setup()
    {
        check(args_.size()==6,"Expected cursor mode, sine, hang, external probe, output directory");
        mode_=args_[1];source_=args_[2].unquoted().toStdString();hang_=args_[3].unquoted().toStdString();
        directory_=std::filesystem::absolute(std::filesystem::u8path(args_[5].unquoted().toStdString())).lexically_normal();
        const auto relative=directory_.lexically_relative(std::filesystem::u8path(OPENDAW_PROJECT_DIRECTORY));
        check(!relative.empty() && *relative.begin()!="..","Cursor QA output must stay inside OpenDAW");
        std::filesystem::create_directories(directory_);diagnostics::configure(directory_/"diagnostics");
        guiThread_=GetCurrentThreadId();engine_=std::make_unique<engine::AudioEngine>();commands_=std::make_unique<control::CommandService>(*engine_);
        const auto scanner=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("OpenDAWPluginScanner.exe");
        host_=std::make_shared<plugins::Vst3Host>(directory_/"host",std::filesystem::u8path(scanner.getFullPathName().toStdString()));
        host_->connect(commands_.get());commands_->setPluginController(host_.get());engine_->setPluginFactory(host_);engine_->prepare(48000);
        track_=commands_->execute(control::AddTrack{model::TrackKind::midi,"Cursor QA"}).id;
        main_=std::make_unique<Window>();mainRegistration_.set(reinterpret_cast<std::uintptr_t>(native(*main_)),diagnostics::InputWindowRole::main);
        chooseRenderer(*main_);
        if(mode_=="baseline"){stage_=9;return;}
        auto content=std::make_unique<ui::PluginBrowser>(*commands_,track_);browserView_=content.get();
        browser_=std::make_unique<ui::PluginUtilityWindow>("OpenDAW Cursor QA Browser",std::move(content),*main_);
        chooseRenderer(*browser_);
        browser_->setTopLeftPosition(520,40);main_->toFront(true);
        if(mode_=="browser_baseline"){stage_=9;return;}
        if(mode_=="classifications" || mode_=="focus")startExternal();
        if(mode_=="classifications"){stage_=20;return;}
        if(mode_=="drag_capture"){stage_=30;return;}
        if(mode_=="scan_cancel" || mode_=="preflight_timeout")
        {
            host_->scanTimeout(std::chrono::seconds(8));host_->preflightTimeout(std::chrono::milliseconds(1200));
            if(mode_=="scan_cancel")scan({hang_},true);
            else{model::PluginDescription d{"vst3:qa:cursor-hang","QA cursor preflight","OpenDAW QA",hang_,"Instrument",1,true,0,2};load(d);}
            stage_=10;return;
        }
        if(mode_=="scan_full" || mode_=="scan_incremental")
        {
            const auto root=directory_/"scan-modules";std::filesystem::create_directories(root);
            for(unsigned n=0;n<16;++n)
            {
                const auto destination=root/("QA-"+std::to_string(n)+".vst3");
                for(const auto& file:std::filesystem::recursive_directory_iterator(std::filesystem::u8path(source_)))if(file.is_regular_file() && file.path().extension()!=".ilk")
                {const auto target=destination/file.path().lexically_relative(std::filesystem::u8path(source_));std::filesystem::create_directories(target.parent_path());std::error_code ec;std::filesystem::create_hard_link(file.path(),target,ec);if(ec && !std::filesystem::exists(target))std::filesystem::copy_file(file.path(),target);}
            }
            scanSource_=root.string();
        }
        else scanSource_=source_;
        scan({scanSource_},true);stage_=1;
    }
    void scan(std::vector<std::string> paths,bool force)
    {check(host_->action({force?control::PluginActionKind::rescan:control::PluginActionKind::scan,0,std::move(paths)},commands_->snapshot().revision).ok(),"Cursor QA scan rejected");}
    void chooseRenderer(juce::Component& root)
    {
        if(juce::SystemStats::getEnvironmentVariable("OPENDAW_CURSOR_QA_RENDERER",{})=="software")
            if(auto* peer=root.getPeer())peer->setCurrentRenderingEngine(0);
    }
    void load(const model::PluginDescription& d)
    {const auto result=commands_->execute(control::PluginTransaction{{control::LoadPlugin{track_,0,true,d}}});check(result.ok(),"Cursor QA load rejected");slot_=result.id;}
    control::PluginLoadProgress loadState()
    {for(const auto& p:*host_->loadProgress())if(p.slot==slot_)return p;return {};}
    void startExternal()
    {
        // Use native wide strings; no shell or command interpreter is involved.
        std::wstring text=L"\""+std::wstring(args_[4].unquoted().toWideCharPointer())+L"\" \""+directory_.wstring()+L"\"";
        STARTUPINFOW startup{sizeof(startup)};startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_SHOWNOACTIVATE;
        check(CreateProcessW(nullptr,text.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&external_)!=FALSE,"Safe external QA process failed to start");
    }
    void findExternal()
    {
        if(externalWindow_)return;
        std::ifstream ready(directory_/"external-ready.txt");DWORD pid{};std::uintptr_t window{};ready>>pid>>window;
        if(pid==external_.dwProcessId && window){DWORD actual{};const auto handle=reinterpret_cast<HWND>(window);GetWindowThreadProcessId(handle,&actual);if(actual==pid)externalWindow_=handle;}
    }
    void releaseButton() noexcept
    {if(buttonHeld_){INPUT up{};up.type=INPUT_MOUSE;up.mi.dwFlags=MOUSEEVENTF_LEFTUP;SendInput(1,&up,sizeof(up));buttonHeld_=false;}}
    POINT point(juce::Component& root,juce::Component& target,juce::Point<int> location)
    {
        const auto local=root.getLocalPoint(&target,location);RECT client{};check(GetClientRect(native(root),&client)!=FALSE,"QA client geometry unavailable");
        POINT p{MulDiv(local.x,client.right,std::max(1,root.getWidth())),MulDiv(local.y,client.bottom,std::max(1,root.getHeight()))};
        check(ClientToScreen(native(root),&p)!=FALSE,"QA point mapping failed");return p;
    }
    void move(HWND root,POINT p)
    {
        check(GetAncestor(GetForegroundWindow(),GA_ROOT)==GetAncestor(root,GA_ROOT),"Refused input: owned QA target is not foreground");
        INPUT input{};input.type=INPUT_MOUSE;input.mi.dx=MulDiv(p.x-GetSystemMetrics(SM_XVIRTUALSCREEN),65535,GetSystemMetrics(SM_CXVIRTUALSCREEN)-1);
        input.mi.dy=MulDiv(p.y-GetSystemMetrics(SM_YVIRTUALSCREEN),65535,GetSystemMetrics(SM_CYVIRTUALSCREEN)-1);input.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
        check(SendInput(1,&input,sizeof(input))==1,"QA SendInput move failed");
    }
    // Separate down/up timer turns use the application's NORMAL GetMessage
    // loop. No runDispatchLoopUntil, posted mouse substitutes or UIA Invoke.
    void interact()
    {
        if(now()<nextInput_)return;nextInput_=now()+60;
        if(inputPhase_==0)
        {
            if(!fixtures::requestOwnedForeground(*main_))return;
            expectedClicks_=main_->clicks+1;
            target_=native(*main_);targetPoint_=point(*main_,main_->button,{120+static_cast<int>(clicks_%2)*30,25});inputPhase_=1;return;
        }
        if(inputPhase_==1){move(target_,targetPoint_);inputPhase_=2;return;}
        if(inputPhase_==2)
        {
            POINT actual{};GetCursorPos(&actual);const auto hit=WindowFromPoint(actual);
            check(hit==target_ || IsChild(target_,hit),"Refused click: pointer does not hit the owned QA control");
            const auto snapshot=diagnostics::inputSnapshot(guiThread_);diagnostics::recordInputSnapshot("CURSOR_QA_BEFORE_CLICK",snapshot);
            check(snapshot.visible && !snapshot.nullCursor && !snapshot.clipRestricted,"Cursor unexpectedly invisible or clipped during QA operation");
            check((GetAsyncKeyState(VK_LBUTTON)&0x8000)==0,"Refused input: mouse button already physically held");
            INPUT down{};down.type=INPUT_MOUSE;down.mi.dwFlags=MOUSEEVENTF_LEFTDOWN;check(SendInput(1,&down,sizeof(down))==1,"QA SendInput down failed");buttonHeld_=true;inputPhase_=3;return;
        }
        if(inputPhase_==3){diagnostics::record("cursor_qa","QA_RAW_DOWN_STATE","button_down="+std::to_string((GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0));releaseButton();ackDeadline_=now()+1000;inputPhase_=4;return;}
        if(main_->clicks>=expectedClicks_){++clicks_;inputPhase_=0;return;}
        check(now()<ackDeadline_,"Real SendInput click was not acknowledged by owned JUCE control");
    }
    void finish(bool success,const char* error="")
    {
        stopTimer();releaseButton();hidden_.restore();diagnostics::inputCheckpoint(success?"CURSOR_QA_COMPLETED":"CURSOR_QA_FAILED");
        std::ofstream(directory_/"result.json")<<"{\"passed\":"<<(success?"true":"false")<<",\"raw_click_acks\":"<<clicks_<<",\"max_timer_gap_ms\":"<<maxGap_<<",\"nested_dispatch\":false,\"fault_hidden_detected\":"<<(hiddenDetected_?"true":"false")<<",\"external_visible\":"<<(externalVisible_?"true":"false")<<",\"fault_blocked_detected\":"<<(blockedDetected_?"true":"false")<<"}\n";
        std::cout<<(success?"PASS":"FAIL")<<" cursor "<<mode_<<" raw_click_acks="<<clicks_<<" max_timer_gap_ms="<<maxGap_<<" "<<error<<std::endl;
        finished_(success);
    }
    void advance()
    {
        findExternal();
        if(stage_==30)
        {main_->toFront(true);target_=native(*main_);targetPoint_=point(*main_,main_->velocity,{180,20});stage_=31;stageStart_=now();return;}
        if(stage_==31)
        {if(now()-stageStart_<100)return;move(target_,targetPoint_);stage_=32;stageStart_=now();return;}
        if(stage_==32)
        {if(now()-stageStart_<100)return;INPUT down{};down.type=INPUT_MOUSE;down.mi.dwFlags=MOUSEEVENTF_LEFTDOWN;check(SendInput(1,&down,sizeof(down))==1,"QA drag down failed");buttonHeld_=true;stage_=33;stageStart_=now();return;}
        if(stage_==33)
        {if(now()-stageStart_<100)return;targetPoint_=point(*main_,main_->velocity,{230,20});move(target_,targetPoint_);stage_=34;stageStart_=now();return;}
        if(stage_==34)
        {
            if(now()-stageStart_<150)return;
            const auto s=diagnostics::inputSnapshot(guiThread_);diagnostics::recordInputSnapshot("QA_DRAG_CURSOR_HIDDEN",s);
            check(juce::Desktop::getInstance().getMainMouseSource().isUnboundedMouseMovementEnabled() && s.captureOwned && (!s.visible || s.nullCursor),"QA velocity drag did not establish owned hidden/capture state");
            scan({source_},true);stage_=35;return;
        }
        if(stage_==35)
        {if(active(host_->scanProgress().state))return;stage_=351;stageStart_=now();return;}
        if(stage_==351)
        {if(now()-stageStart_<500)return;releaseButton();stage_=36;stageStart_=now();return;}
        if(stage_==36)
        {
            if(now()-stageStart_<500)return;
            const auto s=diagnostics::inputSnapshot(guiThread_);diagnostics::recordInputSnapshot("QA_DRAG_CURSOR_RELEASED",s);
            check(s.visible && !s.nullCursor && !s.capture && !juce::Desktop::getInstance().getMainMouseSource().isUnboundedMouseMovementEnabled(),"Cursor/capture remained stuck after real mouse-up across catalog refresh");
            finish(true);return;
        }
        if(stage_==20)
        {
            if(!externalWindow_)return;main_->toFront(true);target_=native(*main_);targetPoint_=point(*main_,main_->button,{140,25});stage_=21;return;
        }
        if(stage_==21){move(target_,targetPoint_);stage_=22;return;}
        if(stage_==22)
        {
            if(now()-stageStart_<300)return;hidden_.hide();diagnostics::record("cursor_qa","QA_SHOWCURSOR_FAULT","owned_calls="+std::to_string(hidden_.calls)+" returned_count="+std::to_string(hidden_.lastCount));stage_=23;stageStart_=now();return;
        }
        if(stage_==23)
        {
            if(now()-stageStart_<300)return;const auto s=diagnostics::inputSnapshot(guiThread_);hiddenDetected_=!s.visible && s.pointOwned;
            check(hiddenDetected_,"Read-only diagnostic missed controlled ShowCursor fault");diagnostics::recordInputSnapshot("QA_HIDDEN_RESPONSIVE",s);
            // Keep the host thread's negative count while checking an actually
            // different process/input queue. No AttachThreadInput is used.
            stage_=24;return;
        }
        if(stage_==24)
        {
            ShowWindow(externalWindow_,SW_SHOWNORMAL);SetForegroundWindow(externalWindow_);stage_=241;stageStart_=now();return;
        }
        if(stage_==241){if(now()-stageStart_<100)return;POINT p{80,80};ClientToScreen(externalWindow_,&p);move(externalWindow_,p);stage_=25;stageStart_=now();return;}
        if(stage_==25)
        {
            if(now()-stageStart_<300)return;const auto s=diagnostics::inputSnapshot(guiThread_);externalVisible_=s.visible && !s.pointOwned;check(externalVisible_,"Cursor missing over safe external process");diagnostics::recordInputSnapshot("QA_EXTERNAL_CURSOR",s);
            main_->toFront(true);stage_=26;return;
        }
        if(stage_==26)
        {
            move(native(*main_),point(*main_,main_->button,{170,25}));stage_=27;return;
        }
        if(stage_==27)
        {
            // This finite, intentional stall is the diagnostic positive control.
            hidden_.hide();diagnostics::GuiOperation op("QA_CURSOR_INTENTIONAL_BLOCK",0,{},true);const auto before=diagnostics::monotonicMicroseconds();
            std::this_thread::sleep_for(std::chrono::milliseconds(2300));const auto s=diagnostics::inputSnapshot(guiThread_,before);
            diagnostics::flush();
            for(const auto& line:diagnostics::recent())if(line.find("CURSOR_NOT_VISIBLE")!=line.npos)
            {const auto at=line.find("heartbeat_ms=");if(at!=line.npos && std::strtoull(line.c_str()+at+13,nullptr,10)>=2000)blockedDetected_=true;}
            diagnostics::recordInputSnapshot("QA_HIDDEN_BLOCKED",s);hidden_.restore();
            check(blockedDetected_,"Blocked hidden-cursor positive control failed");finish(true);return;
        }
        if(stage_==1)
        {
            if(active(host_->scanProgress().state))return;
            for(const auto& e:host_->catalog())if(e.status=="OK" && e.description.instrument)description_=e.description;
            check(!description_.key.empty(),"QA cursor scan did not produce sine");
            if(mode_=="scan_full"){stage_=9;return;}
            if(mode_=="scan_incremental"){scan({scanSource_},false);stage_=2;return;}
            load(description_);stage_=3;return;
        }
        if(stage_==2)
        {if(active(host_->scanProgress().state))return;check(host_->scanProgress().cached==16,"Incremental cursor test missed cache hits");stage_=9;return;}
        if(stage_==3)
        {
            if(loadState().state!=State::completed || inputPhase_!=0)return;
            if(mode_=="load_remove")
            {
                check(commands_->execute(control::PluginTransaction{{control::RemovePlugin{slot_}}}).ok(),"QA cursor remove rejected");
                check(commands_->execute(control::DeleteTrack{track_}).ok(),"QA cursor track removal rejected");stage_=37;stageStart_=now();return;
            }
            const auto previous=juce::SystemStats::getEnvironmentVariable("OPENDAW_QA_CURSOR_NO_CURSOR",{});
            if(mode_=="editor_cursor")SetEnvironmentVariableW(L"OPENDAW_QA_CURSOR_NO_CURSOR",L"1");
            const auto result=host_->action({control::PluginActionKind::editor,slot_},commands_->snapshot().revision);
            if(mode_=="editor_cursor")SetEnvironmentVariableW(L"OPENDAW_QA_CURSOR_NO_CURSOR",previous.isEmpty()?nullptr:previous.toWideCharPointer());
            check(result.ok(),"QA cursor editor open failed");stage_=4;stageStart_=now();return;
        }
        if(stage_==4)
        {
            if(now()-stageStart_<400)return;
            for(int i=0;i<juce::Desktop::getInstance().getNumComponents();++i)if(auto* w=dynamic_cast<juce::DocumentWindow*>(juce::Desktop::getInstance().getComponent(i));w && w->getName()=="OpenDAW QA Sine")editor_=w;
            check(editor_!=nullptr,"QA native editor window missing");
            chooseRenderer(*editor_);
            editor_->toFront(true);move(native(*editor_),point(*editor_,*editor_->getContentComponent(),{100,80}));stage_=5;stageStart_=now();return;
        }
        if(stage_==5)
        {
            if(now()-stageStart_<300)return;const auto s=diagnostics::inputSnapshot(guiThread_);diagnostics::recordInputSnapshot("QA_EDITOR_CURSOR",s);
            if(mode_=="editor_cursor")
            {
                check((!s.visible || s.nullCursor) && s.role==diagnostics::InputWindowRole::editor,"Read-only monitor changed or missed the plugin-owned hidden cursor");
                hiddenDetected_=true;main_->toFront(true);stage_=52;stageStart_=now();return;
            }
            check(s.visible && !s.nullCursor,"Cursor hidden over QA native editor");
            if(mode_=="focus" && !externalWindow_)return;
            if(mode_=="focus"){ShowWindow(externalWindow_,SW_SHOWNORMAL);SetForegroundWindow(externalWindow_);stage_=51;stageStart_=now();return;}
            editor_->closeButtonPressed();host_->closeEditors();editor_=nullptr;stage_=9;return;
        }
        if(stage_==51){if(now()-stageStart_<100)return;POINT p{80,80};ClientToScreen(externalWindow_,&p);move(externalWindow_,p);stage_=6;stageStart_=now();return;}
        if(stage_==52){if(now()-stageStart_<100)return;move(native(*main_),point(*main_,main_->button,{150,25}));stage_=53;stageStart_=now();return;}
        if(stage_==53)
        {if(now()-stageStart_<200)return;const auto s=diagnostics::inputSnapshot(guiThread_);check(s.visible && !s.nullCursor,"Plugin-local cursor persisted over the host control");host_->closeEditors();editor_=nullptr;stage_=9;return;}
        if(stage_==37)
        {
            if(now()-stageStart_<250)return;
            bool selected=false;juce::TextButton* loadButton=nullptr;
            for(auto* child:scrollDescendants(*browserView_))
            {
                if(auto* box=dynamic_cast<juce::ComboBox*>(child))for(int n=0;n<box->getNumItems();++n)if(box->getItemText(n).startsWith("OpenDAW QA Sine |")){box->setSelectedItemIndex(n,juce::sendNotificationSync);selected=true;break;}
                if(auto* button=dynamic_cast<juce::TextButton*>(child);button && button->getButtonText()=="Laden / zuordnen")loadButton=button;
            }
            check(selected && loadButton && loadButton->isEnabled(),"QA browser selection missing after track removal");
            bool received=false;model::ObjectId channel=~model::ObjectId{};
            browserView_->onCommand=[&](const control::Command& command)
            {
                if(const auto* transaction=std::get_if<control::PluginTransaction>(&command))for(const auto& edit:transaction->edits)if(const auto* load=std::get_if<control::LoadPlugin>(&edit)){received=true;channel=load->channel;}
                return control::Result{};
            };
            // Inspect the actual command emitted by the production button;
            // do not load an instrument into the master bus for this check.
            const auto click=loadButton->onClick;click();browserView_->onCommand={};
            check(received && channel==0,"Browser retained a deleted channel after notification-free refresh");stage_=9;return;
        }
        if(stage_==6)
        {
            if(now()-stageStart_<200)return;check(diagnostics::inputSnapshot(guiThread_).visible,"Cursor hidden after external focus switch");
            browser_->toFront(true);move(native(*browser_),point(*browser_,*browserView_,{150,160}));stage_=7;stageStart_=now();return;
        }
        if(stage_==7)
        {
            if(now()-stageStart_<200)return;check(diagnostics::inputSnapshot(guiThread_).visible,"Cursor hidden after browser focus switch");host_->closeEditors();editor_=nullptr;stage_=9;return;
        }
        if(stage_==10)
        {
            if(mode_=="scan_cancel")
            {if(now()-start_<1000)return;check(host_->action({control::PluginActionKind::cancel},0).ok(),"QA cursor cancel rejected");stage_=11;return;}
            if(loadState().state!=State::failed)return;check(!loadState().reportId.empty(),"Preflight timeout missing structured report");stage_=9;return;
        }
        if(stage_==11){if(active(host_->scanProgress().state))return;check(host_->scanProgress().state==State::cancelled,"Scan cancel not confirmed");stage_=9;return;}
        if(stage_==9 && clicks_>=3 && inputPhase_==0){check(maxGap_<2000,"Cursor QA GUI timer exceeded watchdog outside intentional positive control");finish(true);}
    }
    void timerCallback() override
    {
        try
        {
            const auto current=now();if(lastTick_)maxGap_=std::max(maxGap_,current-lastTick_);lastTick_=current;
            check(current-start_<45000,"Cursor test exceeded bounded normal-loop deadline");
            if(!stage_){setup();stageStart_=now();return;}
            if(mode_!="classifications" && (stage_<=3 || stage_==9 || (stage_>=10 && stage_<20)))interact();
            advance();
        }catch(const std::exception& e){finish(false,e.what());}
    }
    juce::StringArray args_;std::function<void(bool)> finished_;juce::String mode_;
    std::filesystem::path directory_;std::string source_,scanSource_,hang_;std::uint64_t start_{},stageStart_{},lastTick_{},maxGap_{},nextInput_{},ackDeadline_{};
    int stage_{},inputPhase_{};unsigned clicks_{},expectedClicks_{};bool buttonHeld_{},hiddenDetected_{},externalVisible_{},blockedDetected_{};
    DWORD guiThread_{};HWND target_{},externalWindow_{};POINT targetPoint_{};PROCESS_INFORMATION external_{};HiddenFault hidden_;
    std::unique_ptr<engine::AudioEngine> engine_;std::unique_ptr<control::CommandService> commands_;std::shared_ptr<plugins::Vst3Host> host_;
    std::unique_ptr<Window> main_;diagnostics::InputWindowRegistration mainRegistration_;std::unique_ptr<ui::PluginUtilityWindow> browser_;
    ui::PluginBrowser* browserView_{};juce::Component::SafePointer<juce::DocumentWindow> editor_;model::ObjectId track_{},slot_{};model::PluginDescription description_;
};
#endif
}
std::unique_ptr<CursorInputTest> startCursorInputTest(const juce::StringArray& args,std::function<void(bool)> finished)
{
#if JUCE_WINDOWS
    return std::make_unique<Session>(args,std::move(finished));
#else
    (void)args;finished(false);return {};
#endif
}
