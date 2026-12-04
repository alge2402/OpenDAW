// Intentionally broken, independently loadable scanner fixtures. No third-party code.
#include <cstdlib>
#include <atomic>
#include <thread>
#include <chrono>
#ifdef _WIN32
#include <windows.h>
#endif
static void fail()
{
#ifdef QA_CRASH
    std::_Exit(77);
#elif defined(QA_BUSY)
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);while(std::chrono::steady_clock::now()<deadline){std::atomic_signal_fence(std::memory_order_seq_cst);}
#elif defined(QA_MODAL) && defined(_WIN32)
    MessageBoxW(nullptr,L"Scanner modal fixture",L"OpenDAW QA",MB_OK);
#else
    std::this_thread::sleep_for(std::chrono::seconds(60));
#endif
}
#ifdef _WIN32
#include <windows.h>
BOOL WINAPI DllMain(HINSTANCE,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH)fail();return TRUE;}
#else
__attribute__((constructor)) static void load(){fail();}
#endif
