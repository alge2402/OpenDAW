#include <opendaw/model/InputDiagnostics.h>
#include <opendaw/model/Diagnostics.h>
#include <atomic>
#include <array>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <sstream>
#include <thread>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace opendaw::diagnostics
{
namespace
{
struct WindowEntry {std::uintptr_t window{};InputWindowRole role{};};
std::mutex windowsMutex;
std::array<WindowEntry,128> windows;
std::atomic<std::uint64_t> pulseUs{};
#if defined(_WIN32)
bool owned(HWND window) noexcept
{DWORD pid{};if(window)GetWindowThreadProcessId(window,&pid);return pid==GetCurrentProcessId();}
std::uintptr_t identity(HWND h) noexcept{return reinterpret_cast<std::uintptr_t>(h);}
InputWindowRole roleOf(HWND window)
{
    if(!owned(window))return InputWindowRole::unknown;
    std::lock_guard lock(windowsMutex);
    for(unsigned depth=0;window && depth<24;++depth)
    {
        for(const auto& entry:windows)if(entry.window==identity(window))return entry.role;
        window=GetAncestor(window,GA_PARENT);
    }
    return InputWindowRole::unknown;
}
#endif
}
const char* inputWindowRoleName(InputWindowRole role) noexcept
{
    switch(role){case InputWindowRole::main:return "main";case InputWindowRole::browser:return "browser_or_insert";
        case InputWindowRole::editor:return "native_editor";case InputWindowRole::qaExternal:return "qa_external";case InputWindowRole::midi:return "midi_options";default:return "unregistered_or_foreign";}
}
InputSnapshot inputSnapshot(std::uint32_t guiThread,std::uint64_t lastPulse) noexcept
{
    InputSnapshot result;result.guiThread=guiThread;
    if(lastPulse){const auto now=monotonicMicroseconds();result.heartbeatAgeMs=now>lastPulse?(now-lastPulse)/1000:0;}
#if defined(_WIN32)
    CURSORINFO cursor{sizeof(cursor)};result.cursorQuery=GetCursorInfo(&cursor)!=FALSE;
    if(result.cursorQuery)
    {
        result.visible=(cursor.flags&CURSOR_SHOWING)!=0;result.suppressed=(cursor.flags&CURSOR_SUPPRESSED)!=0;
        result.cursor=reinterpret_cast<std::uintptr_t>(cursor.hCursor);result.nullCursor=cursor.hCursor==nullptr;
        result.waitCursor=cursor.hCursor && (cursor.hCursor==LoadCursorW(nullptr,MAKEINTRESOURCEW(32514)) || cursor.hCursor==LoadCursorW(nullptr,MAKEINTRESOURCEW(32650)));
        const auto window=WindowFromPoint(cursor.ptScreenPos);result.pointOwned=owned(window);
        // Foreign process window identities/geometry are deliberately omitted.
        if(result.pointOwned){result.underPointer=identity(window);result.parent=identity(GetParent(window));result.owner=identity(GetWindow(window,GW_OWNER));result.pointerThread=GetWindowThreadProcessId(window,nullptr);result.role=roleOf(window);}
    }
    GUITHREADINFO gui{sizeof(gui)};result.guiQuery=guiThread && GetGUIThreadInfo(guiThread,&gui)!=FALSE;
    if(result.guiQuery){result.focus=identity(gui.hwndFocus);result.active=identity(gui.hwndActive);result.capture=identity(gui.hwndCapture);result.captureOwned=owned(gui.hwndCapture);}
    const auto foreground=GetForegroundWindow();result.foregroundOwned=owned(foreground);if(result.foregroundOwned)result.foreground=identity(foreground);
    RECT clip{};result.clipQuery=GetClipCursor(&clip)!=FALSE;
    if(result.clipQuery){const auto x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);result.clipRestricted=clip.left!=x || clip.top!=y || clip.right!=x+GetSystemMetrics(SM_CXVIRTUALSCREEN) || clip.bottom!=y+GetSystemMetrics(SM_CYVIRTUALSCREEN);}
#endif
    return result;
}
void InputWindowRegistration::set(std::uintptr_t window,InputWindowRole role)
{
    std::lock_guard lock(windowsMutex);
    for(auto& entry:windows)if(entry.window==window_ && window_){entry={};break;}
    window_=0;if(!window)return;
    for(auto& entry:windows)if(!entry.window){entry={window,role};window_=window;return;}
}
InputWindowRegistration::~InputWindowRegistration(){set(0,InputWindowRole::unknown);}

struct InputMonitor::Impl
{
    std::atomic<std::uint64_t> last{monotonicMicroseconds()};
    std::atomic<std::uint64_t> moves{},down{},up{},pointerMoves{},pointerDown{},pointerUp{},keys{},custom{},setcursor{},cursorNullAfter{},captureChanges{},focusChanges{},cancels{};
    std::uint32_t thread{};std::mutex mutex;std::condition_variable wake;bool stop{};std::thread worker;
#if defined(_WIN32)
    HHOOK queueHook{},sentHook{},returnHook{};
    inline static thread_local Impl* current{};
    static LRESULT CALLBACK queued(int code,WPARAM removed,LPARAM data)
    {
        if(code>=0 && removed==PM_REMOVE && current)
        {
            const auto type=reinterpret_cast<const MSG*>(data)->message;
            if(type==WM_MOUSEMOVE || type==WM_NCMOUSEMOVE)++current->moves;
            else if(type==WM_LBUTTONDOWN || type==WM_RBUTTONDOWN || type==WM_MBUTTONDOWN)++current->down;
            else if(type==WM_LBUTTONUP || type==WM_RBUTTONUP || type==WM_MBUTTONUP)++current->up;
            else if(type==WM_POINTERUPDATE || type==WM_NCPOINTERUPDATE)++current->pointerMoves;
            else if(type==WM_POINTERDOWN || type==WM_NCPOINTERDOWN)++current->pointerDown;
            else if(type==WM_POINTERUP || type==WM_NCPOINTERUP)++current->pointerUp;
            else if(type==WM_KEYDOWN || type==WM_SYSKEYDOWN)++current->keys;
            else if(type>=WM_USER)++current->custom;
        }
        return CallNextHookEx(nullptr,code,removed,data);
    }
    static LRESULT CALLBACK sent(int code,WPARAM flag,LPARAM data)
    {
        if(code>=0 && current)
        {
            const auto type=reinterpret_cast<const CWPSTRUCT*>(data)->message;
            if(type==WM_SETCURSOR)++current->setcursor;
            else if(type==WM_CAPTURECHANGED)++current->captureChanges;
            else if(type==WM_CANCELMODE)++current->cancels;
            else if(type==WM_SETFOCUS || type==WM_KILLFOCUS || type==WM_ACTIVATE || type==WM_ACTIVATEAPP)++current->focusChanges;
        }
        return CallNextHookEx(nullptr,code,flag,data);
    }
    static LRESULT CALLBACK returned(int code,WPARAM flag,LPARAM data)
    {
        if(code>=0 && current && reinterpret_cast<const CWPRETSTRUCT*>(data)->message==WM_SETCURSOR && !GetCursor())++current->cursorNullAfter;
        return CallNextHookEx(nullptr,code,flag,data);
    }
#endif
    void traffic()
    {
        const auto m=moves.exchange(0),d=down.exchange(0),u=up.exchange(0),pm=pointerMoves.exchange(0),pd=pointerDown.exchange(0),pu=pointerUp.exchange(0),k=keys.exchange(0),c=custom.exchange(0),s=setcursor.exchange(0),n=cursorNullAfter.exchange(0),a=captureChanges.exchange(0),f=focusChanges.exchange(0),x=cancels.exchange(0);
        if(!(m+d+u+pm+pd+pu+k+c+s+n+a+f+x))return;
        event(Level::info,"windows_input","INPUT_MESSAGE_COUNTS","move="+std::to_string(m)+" down="+std::to_string(d)+" up="+std::to_string(u)+" pointer_move="+std::to_string(pm)+" pointer_down="+std::to_string(pd)+" pointer_up="+std::to_string(pu)+" key_events="+std::to_string(k)+" custom="+std::to_string(c)+" setcursor="+std::to_string(s)+" null_after_setcursor="+std::to_string(n)+" capture_changes="+std::to_string(a)+" focus_changes="+std::to_string(f)+" cancelmode="+std::to_string(x)+" observation=message_class_only_not_control_ack");
    }
};
InputMonitor::InputMonitor():impl_(std::make_unique<Impl>())
{
#if defined(_WIN32)
    auto* p=impl_.get();p->thread=GetCurrentThreadId();
    if(Impl::current){event(Level::warn,"windows_input","INPUT_MONITOR_DUPLICATE");return;}
    Impl::current=p;pulseUs=p->last.load();
    p->queueHook=SetWindowsHookExW(WH_GETMESSAGE,Impl::queued,nullptr,p->thread);
    p->sentHook=SetWindowsHookExW(WH_CALLWNDPROC,Impl::sent,nullptr,p->thread);
    p->returnHook=SetWindowsHookExW(WH_CALLWNDPROCRET,Impl::returned,nullptr,p->thread);
    record("windows_input","INPUT_MONITOR_STARTED","queue="+std::to_string(bool(p->queueHook))+" sent="+std::to_string(bool(p->sentHook))+" returned="+std::to_string(bool(p->returnHook))+" showcursor_count=not_readable_without_mutation policy=observe_only");
    p->worker=std::thread([p]
    {
        InputSnapshot previous;bool first=true;unsigned ticks{};
        for(;;)
        {
            {std::unique_lock lock(p->mutex);if(p->wake.wait_for(lock,std::chrono::milliseconds(100),[p]{return p->stop;}))break;}
            const auto s=inputSnapshot(p->thread,p->last.load());
            const bool changed=first || s.visible!=previous.visible || s.suppressed!=previous.suppressed || s.cursor!=previous.cursor || s.underPointer!=previous.underPointer || s.focus!=previous.focus || s.capture!=previous.capture || s.foreground!=previous.foreground || s.clipRestricted!=previous.clipRestricted || (s.heartbeatAgeMs>=2000)!=(previous.heartbeatAgeMs>=2000);
            if(changed || ++ticks>=20){recordInputSnapshot(s.cursorQuery && s.pointOwned && (!s.visible || s.nullCursor)?"CURSOR_NOT_VISIBLE":"CURSOR_STATE",s);ticks=0;}
            if(ticks%10==0)p->traffic();previous=s;first=false;
        }
        p->traffic();
    });
#endif
}
InputMonitor::~InputMonitor()
{
    auto* p=impl_.get();{std::lock_guard lock(p->mutex);p->stop=true;}p->wake.notify_all();if(p->worker.joinable())p->worker.join();
#if defined(_WIN32)
    if(p->returnHook)UnhookWindowsHookEx(p->returnHook);if(p->sentHook)UnhookWindowsHookEx(p->sentHook);if(p->queueHook)UnhookWindowsHookEx(p->queueHook);
    if(Impl::current==p)Impl::current=nullptr;
#endif
}
void InputMonitor::pulse() noexcept{const auto now=monotonicMicroseconds();impl_->last=now;pulseUs=now;}
void inputCheckpoint(std::string_view boundary) noexcept
{
#if defined(_WIN32)
    recordInputSnapshot("CURSOR_NATIVE_BOUNDARY",inputSnapshot(GetCurrentThreadId(),pulseUs.load()),boundary);
#else
    (void)boundary;
#endif
}
}
