#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <shellapi.h>
namespace
{
LRESULT CALLBACK windowProcedure(HWND window,UINT message,WPARAM word,LPARAM parameter)
{
    if(message==WM_CLOSE){DestroyWindow(window);return 0;}
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    return DefWindowProcW(window,message,word,parameter);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int)
{
    int count{};auto** arguments=CommandLineToArgvW(GetCommandLineW(),&count);
    if(count!=2){if(arguments)LocalFree(arguments);return 2;}
    const std::filesystem::path directory=arguments[1];LocalFree(arguments);
    WNDCLASSW type{};type.lpfnWndProc=windowProcedure;type.hInstance=instance;type.lpszClassName=L"OpenDAWCursorQAExternal";
    type.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));type.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    if(!RegisterClassW(&type))return 3;
    const auto window=CreateWindowW(type.lpszClassName,L"OpenDAW safe external cursor QA",WS_OVERLAPPEDWINDOW,40,40,420,260,nullptr,nullptr,instance,nullptr);
    if(!window)return 4;
    // It stays hidden until the parent explicitly starts the focus experiment.
    // Parent supplies a new, bounded QA directory inside OpenDAW. No user files.
    std::ofstream(directory/"external-ready.txt")<<GetCurrentProcessId()<<' '<<reinterpret_cast<std::uintptr_t>(window);
    MSG message{};while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}
    UnregisterClassW(type.lpszClassName,instance);return 0;
}
