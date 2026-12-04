// External, read-only UIA probe. All ComPtrs release only references acquired here.
// "none" uses Win32 window enumeration/WM_CLOSE without initializing UI Automation.
#include <windows.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <iostream>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;
struct TargetWindows { DWORD pid; std::vector<HWND> handles; };
struct ProcessHandle
{
    HANDLE handle{};
    ~ProcessHandle(){if(handle)CloseHandle(handle);}
};
static BOOL CALLBACK collect(HWND hwnd, LPARAM data)
{
    auto& windows=*reinterpret_cast<TargetWindows*>(data);
    DWORD pid{};
    GetWindowThreadProcessId(hwnd,&pid);
    if(pid==windows.pid && IsWindowVisible(hwnd))windows.handles.push_back(hwnd);
    return TRUE;
}
int main(int argc,char** argv)
{
    if(argc!=3){std::cerr<<"Usage: opendaw_uia_client PID none|release|hold\n";return 2;}
    const DWORD pid=std::stoul(argv[1]);
    ProcessHandle targetProcess{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid)};
    if(!targetProcess.handle)return 3;
    const std::string mode=argv[2];
    if(mode!="none" && mode!="release" && mode!="hold")return 2;
    TargetWindows windows{pid,{}};
    for(int i=0;i<300 && windows.handles.empty();++i)
    {EnumWindows(collect,reinterpret_cast<LPARAM>(&windows));Sleep(100);}
    if(windows.handles.empty()){std::cerr<<"No target window\n";return 3;}
    Sleep(500);
    const bool useUia=mode!="none";
    if(useUia && FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 4;
    int toggles=0,values=0;
    {
        ComPtr<IUIAutomation> automation;
        std::vector<ComPtr<IUnknown>> held;
        auto queryWindow=[&](HWND hwnd)
            {
                ComPtr<IUIAutomationElement> root;
                if(FAILED(automation->ElementFromHandle(hwnd,&root)))return;
                ComPtr<IUIAutomationCondition> condition;
                automation->CreateTrueCondition(&condition);
                ComPtr<IUIAutomationElementArray> elements;
                if(FAILED(root->FindAll(TreeScope_Subtree,condition.Get(),&elements)))return;
                int count{};elements->get_Length(&count);
                for(int i=0;i<count;++i)
                {
                    ComPtr<IUIAutomationElement> element;
                    elements->GetElement(i,&element);
                    if(!element)continue;
                    ComPtr<IUIAutomationTogglePattern> toggle;
                    ComPtr<IUIAutomationValuePattern> value;
                    if(SUCCEEDED(element->GetCurrentPatternAs(UIA_TogglePatternId,IID_PPV_ARGS(&toggle))) && toggle)
                    {ToggleState state{};if(SUCCEEDED(toggle->get_CurrentToggleState(&state)))++toggles;held.push_back(toggle);}
                    if(SUCCEEDED(element->GetCurrentPatternAs(UIA_ValuePatternId,IID_PPV_ARGS(&value))) && value)
                    {BSTR text=nullptr;if(SUCCEEDED(value->get_CurrentValue(&text)))++values;SysFreeString(text);held.push_back(value);}
                }
            };
        if(useUia)
        {
            const auto hr=CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&automation));
            if(FAILED(hr)){CoUninitialize();return 5;}
            windows.handles.clear();EnumWindows(collect,reinterpret_cast<LPARAM>(&windows));
            for(auto hwnd:windows.handles)queryWindow(hwnd);
        }
        // Identify the main window even when a modal dialog was enumerated first.
        HWND main=nullptr;
        for(auto hwnd:windows.handles)
        {
            wchar_t title[256]{};GetWindowTextW(hwnd,title,256);
            if(std::wstring(title).find(L"OpenDAW - Untitled")==0){main=hwnd;break;}
            if(!main && GetWindow(hwnd,GW_OWNER)==nullptr)main=hwnd;
        }
        if(!main)main=windows.handles.front();
        // JUCE modal dialogs block input to their parent. Exercise their real
        // close callbacks before requesting the main window's WM_CLOSE.
        for(auto hwnd:windows.handles)if(hwnd!=main)PostMessage(hwnd,WM_CLOSE,0,0);
        Sleep(500);
        if(useUia)
        {
            // Once the modal dialog closes, its previously blocked parent can
            // expose its Toggle controls to an external client again.
            if(windows.handles.size()>1)queryWindow(main);
            std::cout<<"Acquired Toggle="<<toggles<<" Value="<<values<<" mode="<<mode<<std::endl;
            if(mode=="release")
            {held.clear();automation.Reset();CoFreeUnusedLibrariesEx(0,0);}
        }
        PostMessage(main,WM_CLOSE,0,0);
        Sleep(1000); // Client lifetime only; no provider-side shutdown delay.
        held.clear();automation.Reset();
    }
    if(useUia)CoUninitialize();
    if(WaitForSingleObject(targetProcess.handle,10000)!=WAIT_OBJECT_0)
    {std::cerr<<"Target did not exit after WM_CLOSE\n";return 7;}
    DWORD exitCode{};
    if(!GetExitCodeProcess(targetProcess.handle,&exitCode))return 8;
    std::cout<<"ApplicationExit="<<exitCode<<std::endl;
    if(exitCode!=0)return 8;
    if(useUia && (toggles==0 || values==0)){std::cerr<<"Both patterns were not exercised\n";return 6;}
    return 0;
}
