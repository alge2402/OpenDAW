#pragma once
#include <opendaw/model/Diagnostics.h>
#include <opendaw/model/InputDiagnostics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <sstream>
#if JUCE_WINDOWS
#include <windows.h>
#endif

namespace opendaw::plugins
{
// Observe this editor only. No window-procedure replacement, global input hook,
// keystroke contents, synchronous disk access, or calls into the plugin.
class EditorDiagnostics final:private juce::Timer
{
public:
    EditorDiagnostics(juce::Component& editor,std::string parent):editor_(editor),parent_(std::move(parent)),id_(diagnostics::newOperationId())
    {
#if JUCE_WINDOWS
        thread_=GetCurrentThreadId();next_=head_;head_=this;
        if(auto* peer=editor.getPeer())inputWindow_.set(reinterpret_cast<std::uintptr_t>(peer->getNativeHandle()),diagnostics::InputWindowRole::editor);
        if(!hook_)hook_=SetWindowsHookExW(WH_GETMESSAGE,messageHook,nullptr,thread_);
        if(!hook_)emit("EDITOR_INPUT_OBSERVATION_UNAVAILABLE","error="+std::to_string(GetLastError()));
#endif
        startTimer(250);
    }
    ~EditorDiagnostics() override
    {
        stopTimer();flushInput();
#if JUCE_WINDOWS
        auto** link=&head_;while(*link && *link!=this)link=&(*link)->next_;if(*link)*link=next_;
        if(!head_ && hook_){UnhookWindowsHookEx(hook_);hook_=nullptr;}
#endif
    }
    void checkpoint(const char* code,bool tree=false)
    {
        flushInput();
#if JUCE_WINDOWS
        const auto* peer=editor_.getPeer();root_=peer?static_cast<HWND>(peer->getNativeHandle()):nullptr;
        GUITHREADINFO info{sizeof(info)};const bool queried=GetGUIThreadInfo(thread_,&info)!=FALSE;
        std::ostringstream detail;detail<<"root="<<handle(root_)<<" focus="<<handle(info.hwndFocus)<<" active="<<handle(info.hwndActive)
            <<" capture="<<handle(info.hwndCapture)<<" foreground="<<handle(GetForegroundWindow())<<" native_flags="<<info.flags<<" thread="<<thread_<<" queried="<<queried
            <<" modal_count="<<juce::Component::getNumCurrentlyModalComponents()<<" blocked="<<editor_.isCurrentlyBlockedByAnotherModalComponent()
            <<" visible="<<editor_.isShowing()<<" enabled="<<bool(root_ && IsWindowEnabled(root_))<<" minimized="<<bool(root_ && IsIconic(root_));
        emit(code,detail.str());lastFocus_=info.hwndFocus;lastActive_=info.hwndActive;lastForeground_=GetForegroundWindow();lastBlocked_=editor_.isCurrentlyBlockedByAnotherModalComponent();
        if(tree && root_)
        {
            emitWindow(root_);unsigned count{};struct Context{EditorDiagnostics* self;unsigned* count;} context{this,&count};
            EnumChildWindows(root_,[](HWND h,LPARAM p)->BOOL{auto& c=*reinterpret_cast<Context*>(p);if((*c.count)++<16)c.self->emitWindow(h);return TRUE;},reinterpret_cast<LPARAM>(&context));
            if(count>16)emit("EDITOR_NATIVE_TREE_TRUNCATED","children="+std::to_string(count));
        }
#else
        (void)tree;emit(code,"native_windows=unavailable modal_count="+std::to_string(juce::Component::getNumCurrentlyModalComponents()));
#endif
    }
    void observeDestruction()
    {
#if JUCE_WINDOWS
        const auto root=root_;const auto parent=parent_,id=id_;
        // No Component/Node pointer crosses this deferred check. A missing
        // callback at shutdown is not claimed as an observed HWND destruction.
        juce::MessageManager::callAsync([root,parent,id]{
            diagnostics::Operation operation("plugin_editor",{},parent);
            diagnostics::record("plugin_editor","EDITOR_NATIVE_DESTROY_CHECK","editor_id="+id+" root="+handle(root)+" handle_still_valid="+std::to_string(IsWindow(root)!=FALSE));
        });
#endif
    }
private:
    void emit(const char* code,const std::string& detail)
    {
        diagnostics::Operation operation("plugin_editor",{},parent_);
        diagnostics::record("plugin_editor",code,"editor_id="+id_+" "+detail);
    }
    void flushInput()
    {
#if JUCE_WINDOWS
        if(mouse_ || mouseUp_ || pointerDown_ || pointerUp_ || doubles_ || keys_ || wheel_ || close_)
        {
            emit("EDITOR_INPUT_QUEUED","mouse_down="+std::to_string(mouse_)+" mouse_up="+std::to_string(mouseUp_)+" pointer_down="+std::to_string(pointerDown_)+" pointer_up="+std::to_string(pointerUp_)+" double_click="+std::to_string(doubles_)+" key_down="+std::to_string(keys_)+" wheel="+std::to_string(wheel_)+" close="+std::to_string(close_)+" observation=queued_not_control_ack");
            mouse_=mouseUp_=pointerDown_=pointerUp_=doubles_=keys_=wheel_=close_=0;
        }
#endif
    }
    void timerCallback() override
    {
        flushInput();
#if JUCE_WINDOWS
        GUITHREADINFO info{sizeof(info)};if(!GetGUIThreadInfo(thread_,&info))return;
        if(info.hwndFocus!=lastFocus_ || info.hwndActive!=lastActive_ || GetForegroundWindow()!=lastForeground_ || editor_.isCurrentlyBlockedByAnotherModalComponent()!=lastBlocked_)checkpoint("EDITOR_FOCUS_CHANGED");
#endif
    }
#if JUCE_WINDOWS
    static std::string handle(HWND h){std::ostringstream out;out<<"0x"<<std::hex<<reinterpret_cast<std::uintptr_t>(h);return out.str();}
    void emitWindow(HWND h)
    {
        char type[64]{};GetClassNameA(h,type,static_cast<int>(sizeof(type)));RECT r{};GetWindowRect(h,&r);DWORD pid{};const auto tid=GetWindowThreadProcessId(h,&pid);
        std::ostringstream detail;detail<<"hwnd="<<handle(h)<<" parent="<<handle(GetParent(h))<<" owner="<<handle(GetWindow(h,GW_OWNER))<<" class="<<type
            <<" pid="<<pid<<" tid="<<tid<<" visible="<<(IsWindowVisible(h)!=FALSE)<<" enabled="<<(IsWindowEnabled(h)!=FALSE)
            <<" style="<<GetWindowLongPtrW(h,GWL_STYLE)<<" ex_style="<<GetWindowLongPtrW(h,GWL_EXSTYLE)
            <<" rect="<<r.left<<","<<r.top<<","<<(r.right-r.left)<<","<<(r.bottom-r.top);
        emit("EDITOR_NATIVE_HWND",detail.str());
    }
    static LRESULT CALLBACK messageHook(int code,WPARAM removed,LPARAM parameter)
    {
        if(code>=0 && removed==PM_REMOVE)
        {
            const auto& message=*reinterpret_cast<const MSG*>(parameter);
            for(auto* observer=head_;observer;observer=observer->next_)
            {
                if(!observer->root_ || (message.hwnd!=observer->root_ && !IsChild(observer->root_,message.hwnd)))continue;
                // Classify only. Never copy a key code, text, mouse position,
                // pointer payload or plugin data; never log from a native hook.
                switch(message.message)
                {
                    case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:case WM_MBUTTONDOWN:++observer->mouse_;break;
                    case WM_LBUTTONUP:case WM_RBUTTONUP:case WM_MBUTTONUP:++observer->mouseUp_;break;
                    case WM_POINTERDOWN:++observer->pointerDown_;break;
                    case WM_POINTERUP:++observer->pointerUp_;break;
                    case WM_LBUTTONDBLCLK:case WM_RBUTTONDBLCLK:case WM_MBUTTONDBLCLK:++observer->doubles_;break;
                    case WM_KEYDOWN:case WM_SYSKEYDOWN:++observer->keys_;break;
                    case WM_MOUSEWHEEL:++observer->wheel_;break;
                    case WM_CLOSE:++observer->close_;break;
                    case WM_SYSCOMMAND:if((message.wParam&0xfff0)==SC_CLOSE)++observer->close_;break;
                    default:break;
                }
            }
        }
        return CallNextHookEx(nullptr,code,removed,parameter);
    }
    inline static thread_local EditorDiagnostics* head_{};
    inline static thread_local HHOOK hook_{};
    EditorDiagnostics* next_{};HWND root_{},lastFocus_{},lastActive_{},lastForeground_{};DWORD thread_{};
    unsigned mouse_{},mouseUp_{},pointerDown_{},pointerUp_{},doubles_{},keys_{},wheel_{},close_{};bool lastBlocked_{};
#endif
    juce::Component& editor_;std::string parent_,id_;
    diagnostics::InputWindowRegistration inputWindow_;
};
}
