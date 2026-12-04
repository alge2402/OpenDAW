#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#if JUCE_WINDOWS
#include <windows.h>
namespace fixtures
{
// A background test runner is not entitled to steal foreground via Win32.
// Activate only our own unobscured native caption using genuine mouse input.
// Callers keep their original foreground, hit-test and input acknowledgements.
// This function never pumps a nested message loop or changes global settings.
inline bool requestOwnedForeground(juce::Component& component)
{
    auto* root=component.getTopLevelComponent();auto* peer=root->getPeer();if(!peer)return false;
    const auto window=static_cast<HWND>(peer->getNativeHandle());DWORD process{};GetWindowThreadProcessId(window,&process);
    if(process!=GetCurrentProcessId())return false;
    const auto ownsForeground=[&]{return GetAncestor(GetForegroundWindow(),GA_ROOT)==GetAncestor(window,GA_ROOT);};
    root->toFront(true);if(ownsForeground())return true;
    if(GetAsyncKeyState(VK_LBUTTON)&0x8000)return false;
    static HWND previous{};static DWORD lastClick{};const auto now=GetTickCount();
    if(previous==window && now-lastClick<GetDoubleClickTime()+100)return false;
    SetWindowPos(window,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    TITLEBARINFO title{};title.cbSize=sizeof(title);if(!GetTitleBarInfo(window,&title))return false;
    const POINT point{(title.rcTitleBar.left+title.rcTitleBar.right)/2,(title.rcTitleBar.top+title.rcTitleBar.bottom)/2};
    const auto hit=WindowFromPoint(point);DWORD targetProcess{};GetWindowThreadProcessId(hit,&targetProcess);
    if(targetProcess!=GetCurrentProcessId() || GetAncestor(hit,GA_ROOT)!=GetAncestor(window,GA_ROOT))return false;
    DWORD_PTR region{};
    if(!SendMessageTimeoutW(window,WM_NCHITTEST,0,MAKELPARAM(point.x,point.y),SMTO_ABORTIFHUNG,50,&region) || region!=HTCAPTION)return false;
    INPUT events[3]{};for(auto& event:events)event.type=INPUT_MOUSE;
    events[0].mi.dx=MulDiv(point.x-GetSystemMetrics(SM_XVIRTUALSCREEN),65535,GetSystemMetrics(SM_CXVIRTUALSCREEN)-1);
    events[0].mi.dy=MulDiv(point.y-GetSystemMetrics(SM_YVIRTUALSCREEN),65535,GetSystemMetrics(SM_CYVIRTUALSCREEN)-1);
    events[0].mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
    events[1].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;events[2].mi.dwFlags=MOUSEEVENTF_LEFTUP;
    if(SendInput(3,events,sizeof(INPUT))!=3)return false;
    previous=window;lastClick=now;return ownsForeground();
}
}
#endif
