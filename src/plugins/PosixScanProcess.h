#pragma once
#include <juce_core/juce_core.h>
#include <algorithm>
#include <chrono>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <spawn.h>
#include <thread>
#include <vector>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#if JUCE_MAC
#include <crt_externs.h>
#include <libproc.h>
#endif

namespace opendaw::plugins
{
// Scanner/preflight workers only. Each helper owns a process group; no shell,
// shared working-directory mutation, or audio-thread process management.
class PosixScanProcess
{
public:
    ~PosixScanProcess()
    {
        if(pid_>0)
        {
            if(running())kill();
            else ::kill(-pid_,SIGKILL); // Also retire descendants of an exited helper.
        }
    }
    bool start(const juce::StringArray& args,const std::filesystem::path& directory)
    {
        if(args.isEmpty() || pid_>0)return false;
        std::vector<std::string> strings;
        strings.reserve(static_cast<std::size_t>(args.size()));
        for(const auto& arg:args)strings.push_back(arg.toStdString());
        std::vector<char*> argv;
        for(auto& arg:strings)argv.push_back(arg.data());
        argv.push_back(nullptr);
        posix_spawnattr_t attributes;
        if(posix_spawnattr_init(&attributes)!=0)return false;
        struct Attributes {posix_spawnattr_t* value;~Attributes(){posix_spawnattr_destroy(value);}} cleanAttributes{&attributes};
        posix_spawn_file_actions_t actions;
        if(posix_spawn_file_actions_init(&actions)!=0)return false;
        struct Actions {posix_spawn_file_actions_t* value;~Actions(){posix_spawn_file_actions_destroy(value);}} cleanActions{&actions};
        if(posix_spawnattr_setflags(&attributes,POSIX_SPAWN_SETPGROUP)!=0
            || posix_spawnattr_setpgroup(&attributes,0)!=0
            || posix_spawn_file_actions_addchdir_np(&actions,directory.c_str())!=0)return false;
        pid_t child{};
        if(posix_spawn(&child,argv.front(),&actions,&attributes,argv.data(),environment())!=0)return false;
        pid_=child;return true;
    }
    bool running() const
    {
        if(pid_<=0 || reaped_)return false;
        int status{};rusage usage{};
        const auto result=wait4(pid_,&status,WNOHANG,&usage);
        if(result==0 || (result<0 && errno==EINTR))return true;
        reaped_=true;
        if(result<0){exit_=93;return false;}
        // Preserve signal evidence separately from ordinary application exits.
        exit_=forced_?92u:WIFSIGNALED(status)?0x80000000u|static_cast<unsigned>(WTERMSIG(status))
            :WIFEXITED(status)?static_cast<unsigned>(WEXITSTATUS(status)):93u;
        cpu_=static_cast<std::uint64_t>(usage.ru_utime.tv_sec+usage.ru_stime.tv_sec)*10000000
            +static_cast<std::uint64_t>(usage.ru_utime.tv_usec+usage.ru_stime.tv_usec)*10;
        peak_=std::max(peak_,static_cast<std::uint64_t>(usage.ru_maxrss)
#if !JUCE_MAC
            *1024
#endif
        );
        return false;
    }
    bool kill()
    {
        if(pid_<=0)return true;
        if(::kill(-pid_,SIGKILL)!=0 && errno!=ESRCH)return false;
        forced_=true;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while(running() && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return !running();
    }
    std::uint32_t exitCode() const {running();return exit_;}
    std::uint32_t id() const noexcept{return static_cast<std::uint32_t>(pid_);}
    std::uint64_t cpuTime() const noexcept
    {
        if(reaped_ || pid_<=0)return cpu_;
#if JUCE_MAC
        proc_taskinfo info{};
        if(proc_pidinfo(pid_,PROC_PIDTASKINFO,0,&info,sizeof info)==sizeof info)
            cpu_=std::max(cpu_,(info.pti_total_user+info.pti_total_system)/100);
#else
        try
        {
            std::ifstream file("/proc/"+std::to_string(pid_)+"/stat");
            std::string line;std::getline(file,line);
            const auto end=line.rfind(')');if(end==line.npos)return cpu_;
            std::istringstream fields(line.substr(end+2));std::string field;std::uint64_t ticks{};
            for(int index=0;index<=12 && fields>>field;++index)
                if(index==11 || index==12)ticks+=std::strtoull(field.c_str(),nullptr,10);
            static const auto frequency=sysconf(_SC_CLK_TCK);
            if(frequency>0)cpu_=std::max(cpu_,ticks*10000000/static_cast<std::uint64_t>(frequency));
        }
        catch(...){}
#endif
        return cpu_;
    }
    std::vector<std::uint32_t> threadIds() const
    {
        std::vector<std::uint32_t> ids;
#if JUCE_MAC
        // Public PROC_PIDLISTTHREADS returns pthread handles, not kernel TIDs.
        // The cooperative helper publishes its real message-thread ID in its
        // nonce-validated phase file; never truncate pointers into fake IDs.
#else
        std::error_code ec;
        for(std::filesystem::directory_iterator it("/proc/"+std::to_string(pid_)+"/task",ec),end;
            !ec && it!=end && ids.size()<128;it.increment(ec))
        {
            const auto name=it->path().filename().string();
            ids.push_back(static_cast<std::uint32_t>(std::strtoul(name.c_str(),nullptr,10)));
        }
#endif
        if(!ids.empty())threads_=std::move(ids);
        return threads_;
    }
    std::uint64_t peakMemory() const noexcept
    {
        if(reaped_ || pid_<=0)return peak_;
#if JUCE_MAC
        proc_taskinfo info{};
        if(proc_pidinfo(pid_,PROC_PIDTASKINFO,0,&info,sizeof info)==sizeof info)
            peak_=std::max(peak_,static_cast<std::uint64_t>(info.pti_resident_size));
#else
        try
        {
            std::ifstream file("/proc/"+std::to_string(pid_)+"/status");std::string line;
            while(std::getline(file,line))if(line.starts_with("VmHWM:"))
                peak_=std::max(peak_,static_cast<std::uint64_t>(std::strtoull(line.c_str()+6,nullptr,10))*1024);
        }
        catch(...){}
#endif
        return peak_;
    }
private:
    static char** environment() noexcept
    {
#if JUCE_MAC
        return *_NSGetEnviron();
#else
        return ::environ;
#endif
    }
    pid_t pid_{};mutable bool reaped_{};bool forced_{};
    mutable std::uint32_t exit_{};
    mutable std::uint64_t cpu_{},peak_{};
    mutable std::vector<std::uint32_t> threads_;
};
}
