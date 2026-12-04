#pragma once
#include <filesystem>
#include <fstream>
#include <string_view>
#include <atomic>
#include <chrono>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#endif
namespace opendaw::plugins
{
inline bool writeRegistry(const std::filesystem::path& target,std::string_view text)
{
    static std::atomic<unsigned> serial{};
    auto temporary=target;temporary+=".tmp."+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"."+std::to_string(++serial);
    {std::ofstream file(temporary,std::ios::binary|std::ios::trunc);file.write(text.data(),static_cast<std::streamsize>(text.size()));file.flush();if(!file)return false;}
#if JUCE_WINDOWS
    bool ok=MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
    if(!ok)
    {
        // Indexers/readers may briefly deny replacement. Keep the old registry
        // intact and retry only sharing/locking/access errors within one bound.
        auto error=GetLastError();const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(80);
        while((error==ERROR_SHARING_VIOLATION || error==ERROR_LOCK_VIOLATION || error==ERROR_ACCESS_DENIED)
              && std::chrono::steady_clock::now()<deadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
            ok=MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
            if(ok)break;error=GetLastError();
        }
        if(!ok)SetLastError(error);
    }
#else
    std::error_code ec;std::filesystem::rename(temporary,target,ec);const bool ok=!ec;
#endif
    if(!ok){std::error_code ec;std::filesystem::remove(temporary,ec);}return ok;
}
}
