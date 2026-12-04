#pragma once
#include <filesystem>
#include <string>
#if JUCE_WINDOWS
#include <windows.h>
#include <dbghelp.h>
#endif
namespace opendaw::plugins
{
#if JUCE_WINDOWS
inline std::filesystem::path crashDumpPath;
inline LONG WINAPI crashDumpFilter(EXCEPTION_POINTERS* pointers)
{
    struct Request {EXCEPTION_POINTERS* pointers;DWORD thread;} request{pointers,GetCurrentThreadId()};
    const auto worker=CreateThread(nullptr,0,[](void* opaque)->DWORD{
        const auto& r=*static_cast<Request*>(opaque);
        const auto file=CreateFileW(crashDumpPath.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return 1;
        MINIDUMP_EXCEPTION_INFORMATION exception{r.thread,r.pointers,FALSE};
        const auto ok=MiniDumpWriteDump(GetCurrentProcess(),GetCurrentProcessId(),file,MiniDumpNormal,&exception,nullptr,nullptr);
        LARGE_INTEGER size{};GetFileSizeEx(file,&size);CloseHandle(file);
        if(!ok || size.QuadPart>8*1024*1024)DeleteFileW(crashDumpPath.c_str());
        return 0;
    },&request,0,nullptr);
    // Only the already-faulted thread waits. The parent retains its deadline.
    if(worker){WaitForSingleObject(worker,INFINITE);CloseHandle(worker);}
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif
inline void configureCrashDump(const std::filesystem::path& directory,const std::string& operationId)
{
#if JUCE_WINDOWS
    if(juce::SystemStats::getEnvironmentVariable("OPENDAW_DIAGNOSTIC_DUMPS",{})!="1"
        || juce::SystemStats::getEnvironmentVariable("OPENDAW_ALLOW_DIAGNOSTIC_DUMPS",{})!="1")return;
    if(operationId.empty() || operationId.size()>128 || operationId.find_first_not_of("0123456789-")!=operationId.npos)return;
    const auto project=std::filesystem::u8path(OPENDAW_PROJECT_DIRECTORY).lexically_normal();
    const auto normalized=std::filesystem::absolute(directory).lexically_normal();const auto relative=normalized.lexically_relative(project);
    if(relative.empty() || relative.is_absolute() || *relative.begin()=="..")return;
    std::error_code ec;std::filesystem::create_directories(normalized,ec);if(ec)return;
    crashDumpPath=normalized/(operationId+".dmp.tmp");SetUnhandledExceptionFilter(crashDumpFilter);
#else
    (void)directory;(void)operationId;
#endif
}
}
