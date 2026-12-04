#include <opendaw/control/InstrumentPresets.h>
#include <opendaw/model/DirectoryAccess.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include "PresetFiles.h"
#include <opendaw/model/Diagnostics.h>
#include <thread>
namespace opendaw::control::presetfiles
{
bool safeEntry(const std::filesystem::path& path)
{
    std::error_code ec;const auto status=std::filesystem::symlink_status(path,ec);
    if(ec || std::filesystem::is_symlink(status))return false;
#ifdef _WIN32
    const auto attrs=GetFileAttributesW(path.c_str());
    if(attrs==INVALID_FILE_ATTRIBUTES || (attrs&FILE_ATTRIBUTE_REPARSE_POINT))return false;
#endif
    return std::filesystem::is_directory(status) || std::filesystem::is_regular_file(status);
}
std::string newId()
{
    std::random_device random;std::ostringstream out;out<<std::hex<<std::setfill('0');
    for(int n=0;n<4;++n)out<<std::setw(8)<<static_cast<std::uint32_t>(random());
    return out.str();
}
std::string utcNow()
{
    const auto now=std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm,&now);
#else
    gmtime_r(&now,&tm);
#endif
    std::ostringstream out;out<<std::put_time(&tm,"%Y-%m-%dT%H:%M:%SZ");return out.str();
}
Result atomicFile(const std::filesystem::path& target,const std::vector<std::uint8_t>& bytes,bool replace,std::stop_token stop)
{
    model::DirectoryAccess::require(target);
    const auto temp=target.parent_path()/std::filesystem::u8path("."+newId()+".tmp");
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove(path,ec);}} cleanup{temp};
#ifdef _WIN32
    const auto file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return {Error::ioFailure};
    DWORD written{};const bool good=WriteFile(file,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr) && written==bytes.size() && FlushFileBuffers(file);CloseHandle(file);
    if(!good)return {Error::ioFailure};if(stop.stop_requested())return {Error::operationCancelled};
    // Brief external readers may omit FILE_SHARE_DELETE. Retry only the
    // documented transient sharing/access cases, on this disk worker, at most 100 ms.
    for(unsigned attempt=0;;++attempt)
    {
        if(stop.stop_requested())return {Error::operationCancelled};
        auto publication=model::DirectoryAccess::publication(target);
        if(MoveFileExW(temp.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0)))break;
        const auto error=GetLastError();
        if(attempt>=20 || (error!=ERROR_SHARING_VIOLATION && error!=ERROR_ACCESS_DENIED))return {Error::ioFailure};
        if(!attempt)diagnostics::record("preset_file","ATOMIC_MOVE_RETRY","win32="+std::to_string(error));
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
#else
    const auto file=::open(temp.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);if(file<0)return {Error::ioFailure};
    std::size_t at=0;while(at<bytes.size()){const auto n=::write(file,bytes.data()+at,bytes.size()-at);if(n<=0)break;at+=static_cast<std::size_t>(n);}const bool good=at==bytes.size() && ::fsync(file)==0;::close(file);
    if(!good)return {Error::ioFailure};if(stop.stop_requested())return {Error::operationCancelled};
    if(replace){if(::rename(temp.c_str(),target.c_str()))return {Error::ioFailure};}
    else{if(::link(temp.c_str(),target.c_str()))return {Error::ioFailure};}
#endif
    return {};
}
}
