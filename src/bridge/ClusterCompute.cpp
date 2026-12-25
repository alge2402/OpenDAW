#include <opendaw/bridge/ClusterAudio.h>
#include <opendaw/UpdateGate.h>
#include <iostream>
#include <map>
#include <fstream>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#if JUCE_LINUX
#include <sched.h>
#include <sys/prctl.h>
#endif
#if JUCE_MAC
#include <mach/mach.h>
#include <sys/event.h>
#include <sys/wait.h>
#endif
#include <signal.h>
#endif
using namespace opendaw::bridge::cluster;
using namespace opendaw::bridge;
int main(int argc,char** argv)
{
    if(opendaw::update::pending())return 75;
    std::filesystem::path workspace;const char* phase="process_start";
    auto failed=[&](Json diagnostic,int code)
    {
        // Bounded application-owned data only. The parent reads this once after
        // exit; stderr is never piped, accumulated or exposed to GUI/MCP.
        try{if(!workspace.empty()&&!std::filesystem::exists(workspace/"diagnostic.json")){std::ofstream out(workspace/"diagnostic.json",std::ios::binary);out<<encode(diagnostic);}}catch(...){}
        std::cerr<<jobDiagnosticText(diagnostic)<<'\n';return code;
    };
    try
    {
        std::map<std::string,std::string> args;for(int i=1;i<argc;i+=2){if(i+1>=argc||!args.emplace(argv[i],argv[i+1]).second)throw std::runtime_error("Invalid computation arguments");}
        if(args.size()!=6)throw std::runtime_error("Explicit process limits required");
        workspace=std::filesystem::u8path(args.at("--job"));if(!workspace.is_absolute()||!std::filesystem::is_directory(workspace))throw std::runtime_error("Absolute computation workspace required");
        const auto ram=std::stoull(args.at("--ram")),bytes=std::stoull(args.at("--bytes"));const auto cpu=std::stoul(args.at("--cpu")),seconds=std::stoul(args.at("--seconds"));
        if(ram<(64ull<<20)||ram>(4ull<<30)||bytes>(2ull<<30)||cpu<1||cpu>75||seconds<1||seconds>1800)throw std::runtime_error("Invalid process budget");
        phase="resource_limits";
       #if JUCE_WINDOWS
        HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,DWORD(std::stoul(args.at("--parent"))));if(!parent)throw std::runtime_error("Compute parent is unavailable");
        std::jthread parentWatcher([parent](std::stop_token stop){while(!stop.stop_requested()){if(WaitForSingleObject(parent,50)!=WAIT_TIMEOUT)ExitProcess(2);}CloseHandle(parent);});
        HANDLE job=CreateJobObjectW(nullptr,nullptr);if(!job)throw std::runtime_error("Cannot create compute resource boundary");
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION memory{};memory.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_PROCESS_MEMORY|JOB_OBJECT_LIMIT_ACTIVE_PROCESS|JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;memory.BasicLimitInformation.ActiveProcessLimit=1;memory.ProcessMemoryLimit=SIZE_T(ram);
        JOBOBJECT_CPU_RATE_CONTROL_INFORMATION rate{};rate.ControlFlags=JOB_OBJECT_CPU_RATE_CONTROL_ENABLE|JOB_OBJECT_CPU_RATE_CONTROL_HARD_CAP;rate.CpuRate=DWORD(cpu*100);
        if(!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&memory,sizeof(memory))||!SetInformationJobObject(job,JobObjectCpuRateControlInformation,&rate,sizeof(rate))||!AssignProcessToJobObject(job,GetCurrentProcess()))throw std::runtime_error("Cannot enforce compute resource limits");
        SetPriorityClass(GetCurrentProcess(),BELOW_NORMAL_PRIORITY_CLASS);
       #elif JUCE_LINUX
        if(prctl(PR_SET_PDEATHSIG,SIGKILL)||getppid()!=pid_t(std::stoul(args.at("--parent"))))throw std::runtime_error("Compute parent lifetime could not be constrained");
        rlimit mem{rlim_t(ram),rlim_t(ram)},file{rlim_t(bytes),rlim_t(bytes)},time{rlim_t(seconds),rlim_t(seconds+1)},core{0,0};
        if(setrlimit(RLIMIT_AS,&mem)||setrlimit(RLIMIT_FSIZE,&file)||setrlimit(RLIMIT_CPU,&time)||setrlimit(RLIMIT_CORE,&core))throw std::runtime_error("Cannot enforce compute resource limits");
        cpu_set_t available,allowed;CPU_ZERO(&allowed);if(sched_getaffinity(0,sizeof(available),&available))throw std::runtime_error("Cannot inspect CPU allocation");const auto count=std::max(1,CPU_COUNT(&available)*int(cpu)/100);int selected{};for(int i=0;i<CPU_SETSIZE&&selected<count;++i)if(CPU_ISSET(i,&available)){CPU_SET(i,&allowed);++selected;}
        if(sched_setaffinity(0,sizeof(allowed),&allowed))throw std::runtime_error("Cannot constrain compute CPU allocation");(void)nice(15);
       #elif JUCE_MAC
        const auto parent=pid_t(std::stoul(args.at("--parent"))),computation=getpid();
        if(getppid()!=parent)throw std::runtime_error("Compute parent is unavailable");
        // An independent guardian can kill a CPU-throttled (SIGSTOP) child
        // when its GUI/worker parent dies. No shell or executable is involved.
        const auto guardian=fork();if(guardian<0)throw std::runtime_error("Cannot guard compute lifetime");
        if(guardian==0)
        {
            const int queue=kqueue();if(queue<0){kill(computation,SIGKILL);_exit(2);}
            struct kevent changes[2],event{};
            EV_SET(&changes[0],uintptr_t(parent),EVFILT_PROC,EV_ADD|EV_ONESHOT,NOTE_EXIT,0,nullptr);
            EV_SET(&changes[1],uintptr_t(computation),EVFILT_PROC,EV_ADD|EV_ONESHOT,NOTE_EXIT,0,nullptr);
            if(kevent(queue,changes,2,nullptr,0,nullptr)<0){kill(computation,SIGKILL);_exit(2);}
            for(;;){const auto n=kevent(queue,nullptr,0,&event,1,nullptr);if(n<0&&errno==EINTR)continue;if(n<=0||(event.flags&EV_ERROR)||event.ident==uintptr_t(parent))kill(computation,SIGKILL);_exit(0);}
        }
        struct Guardian{pid_t pid;~Guardian(){kill(pid,SIGTERM);while(waitpid(pid,nullptr,0)<0&&errno==EINTR){}}} guard{guardian};
        rlimit file{rlim_t(bytes),rlim_t(bytes)},time{rlim_t(seconds),rlim_t(seconds+1)},core{0,0};
        if(setrlimit(RLIMIT_FSIZE,&file)||setrlimit(RLIMIT_CPU,&time)||setrlimit(RLIMIT_CORE,&core)||setpriority(PRIO_PROCESS,0,15))throw std::runtime_error("Cannot enforce compute limits");
        std::jthread memoryWatcher([ram,parent](std::stop_token stop){while(!stop.stop_requested()){
            if(getppid()!=parent)std::_Exit(2);
            mach_task_basic_info_data_t info{};mach_msg_type_number_t count=MACH_TASK_BASIC_INFO_COUNT;
            if(task_info(mach_task_self(),MACH_TASK_BASIC_INFO,reinterpret_cast<task_info_t>(&info),&count)!=KERN_SUCCESS)std::_Exit(4);
            if(info.resident_size>ram)std::_Exit(4);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));}});
       #else
        throw std::runtime_error("C2 compute is supported on Windows and Linux only");
       #endif
        std::jthread deadline([seconds](std::stop_token stop){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);while(!stop.stop_requested()){if(std::chrono::steady_clock::now()>=end)std::_Exit(3);std::this_thread::sleep_for(std::chrono::milliseconds(50));}});
        phase="decoding";computeAudioJob(workspace);return 0;
    }
    catch(const JobFailure& error){return failed(error.diagnostic,1);}
    catch(const std::bad_alloc&){return failed(jobDiagnostic("memory_limit",phase),4);}
    catch(const std::exception&){return failed(jobDiagnostic(juce::String(phase)=="resource_limits"?"resource_limit_failed":"invalid_manifest",phase),1);}
}
