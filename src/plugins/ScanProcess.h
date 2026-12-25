#pragma once
#include <chrono>
#include <filesystem>
#include <juce_core/juce_core.h>
#if JUCE_LINUX || JUCE_MAC
#include "PosixScanProcess.h"
#endif
#if JUCE_WINDOWS
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#endif
namespace opendaw::plugins
{
#if JUCE_LINUX || JUCE_MAC
using ScanProcess=PosixScanProcess;
#else
class ScanProcess
{
public:
    ~ScanProcess()
    {
#if JUCE_WINDOWS
        if(process_ && !assigned_ && running())TerminateProcess(process_,90);
        if(job_)CloseHandle(job_);
        if(process_)CloseHandle(process_);
#else
        if(child_.isRunning())child_.kill();
#endif
    }
    bool start(const juce::StringArray& args,const std::filesystem::path& directory)
    {
#if JUCE_WINDOWS
        job_=CreateJobObjectW(nullptr,nullptr);if(!job_)return false;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!SetInformationJobObject(job_,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))return false;
        std::wstring command;
        for(const auto& arg:args)
        {
            command+=L'"';unsigned slashes=0;
            for(const auto ch:std::wstring(arg.toWideCharPointer()))
            {
                if(ch==L'\\'){++slashes;continue;}
                command.append(ch==L'"'?slashes*2+1:slashes,L'\\');slashes=0;command+=ch;
            }
            command.append(slashes*2,L'\\');command+=L"\" ";
        }
        if(!command.empty())command.pop_back();
        STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION info{};
        if(!CreateProcessW(args[0].toWideCharPointer(),command.data(),nullptr,nullptr,FALSE,
            CREATE_SUSPENDED|CREATE_NO_WINDOW|CREATE_UNICODE_ENVIRONMENT|BELOW_NORMAL_PRIORITY_CLASS,nullptr,directory.c_str(),&startup,&info))return false;
        process_=info.hProcess;pid_=info.dwProcessId;
        if(!AssignProcessToJobObject(job_,process_))
        {CloseHandle(info.hThread);return false;}
        assigned_=true;
        const auto resumed=ResumeThread(info.hThread);CloseHandle(info.hThread);
        if(resumed==static_cast<DWORD>(-1))return false;
        return true;
#else
        (void)directory;return child_.start(args,0);
#endif
    }
    bool running() const
    {
#if JUCE_WINDOWS
        return process_ && WaitForSingleObject(process_,0)==WAIT_TIMEOUT;
#else
        return child_.isRunning();
#endif
    }
    bool kill()
    {
#if JUCE_WINDOWS
        if(!process_)return true;
        constexpr auto cleanupBudget=std::chrono::milliseconds(2000);
        const auto deadline=std::chrono::steady_clock::now()+cleanupBudget;
        if(!assigned_)
        {
            if(running())TerminateProcess(process_,90);
            return WaitForSingleObject(process_,static_cast<DWORD>(cleanupBudget.count()))==WAIT_OBJECT_0;
        }
        // The helper may have exited before its descendants. Confirm the
        // entire job is empty before reporting cleanup or starting a retry.
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
        const auto empty=[&]
        {
            return QueryInformationJobObject(job_,JobObjectBasicAccountingInformation,&accounting,sizeof(accounting),nullptr)
                && accounting.ActiveProcesses==0 && WaitForSingleObject(process_,0)==WAIT_OBJECT_0;
        };
        if(empty())return true;
        TerminateJobObject(job_,92);
        while(std::chrono::steady_clock::now()<deadline)
        {
            if(empty())return true;
            Sleep(5);
        }
        return empty();
#else
        return child_.kill();
#endif
    }
    std::uint32_t exitCode() const
    {
#if JUCE_WINDOWS
        DWORD code=0;return process_ && GetExitCodeProcess(process_,&code)?code:93;
#else
        return child_.getExitCode();
#endif
    }
    std::uint64_t cpuTime() const noexcept
    {
#if JUCE_WINDOWS
        FILETIME created{},ended{},kernel{},user{};if(!process_ || !GetProcessTimes(process_,&created,&ended,&kernel,&user))return 0;
        ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;return k.QuadPart+u.QuadPart;
#else
        return 0;
#endif
    }
    std::uint32_t id() const noexcept
    {
#if JUCE_WINDOWS
        return pid_;
#else
        return 0;
#endif
    }
    std::vector<std::uint32_t> threadIds() const
    {
        std::vector<std::uint32_t> ids;
#if JUCE_WINDOWS
        if(!pid_)return ids;
        const auto snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
        if(snapshot!=INVALID_HANDLE_VALUE){THREADENTRY32 e{};e.dwSize=sizeof(e);if(Thread32First(snapshot,&e))do{
            if(e.th32OwnerProcessID==pid_)ids.push_back(e.th32ThreadID);
        }while(ids.size()<128 && Thread32Next(snapshot,&e));CloseHandle(snapshot);}
#endif
        return ids;
    }
    std::uint64_t peakMemory() const noexcept
    {
#if JUCE_WINDOWS
        PROCESS_MEMORY_COUNTERS memory{};memory.cb=sizeof(memory);
        if(process_ && K32GetProcessMemoryInfo(process_,&memory,sizeof(memory)))return memory.PeakWorkingSetSize;
#endif
        return 0;
    }
private:
#if JUCE_WINDOWS
    HANDLE process_{},job_{};DWORD pid_{};bool assigned_{};
#else
    mutable juce::ChildProcess child_;
#endif
};
#endif
}
