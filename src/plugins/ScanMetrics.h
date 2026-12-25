#pragma once
#include <opendaw/model/Diagnostics.h>
#include <chrono>
#include <ctime>
#if JUCE_WINDOWS
#include <windows.h>
#endif
namespace opendaw::plugins
{
// MSVC may execute std::async on reusable pool threads. Restore their priority
// before returning the thread to the runtime.
class ScanPriority
{
public:
    ScanPriority(){
#if JUCE_WINDOWS
        previous_=GetThreadPriority(GetCurrentThread());SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
#endif
    }
    ~ScanPriority(){
#if JUCE_WINDOWS
        if(previous_!=THREAD_PRIORITY_ERROR_RETURN)SetThreadPriority(GetCurrentThread(),previous_);
#endif
    }
private:
#if JUCE_WINDOWS
    int previous_{};
#endif
};
inline std::uint64_t scanThreadCpu() noexcept
{
#if JUCE_WINDOWS
    FILETIME created{},ended{},kernel{},user{};
    if(GetThreadTimes(GetCurrentThread(),&created,&ended,&kernel,&user))
    {ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;return (k.QuadPart+u.QuadPart)/10000;}
#elif JUCE_LINUX || JUCE_MAC
    timespec time{};
    if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&time)==0)
        return static_cast<std::uint64_t>(time.tv_sec)*1000+static_cast<std::uint64_t>(time.tv_nsec)/1000000;
#endif
    return 0;
}
// Worker/control threads only; wall minus thread CPU also contains scheduling
// and I/O. It is not claimed to be an OS lock-wait measurement.
class ScanMetric
{
public:
    explicit ScanMetric(const char* phase,const char* component="scanner_metrics"):phase_(phase),component_(component){}
    ~ScanMetric()
    {
        const auto us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start_).count();
        diagnostics::record(component_,phase_,"wall_us="+std::to_string(us)+" wall_ms="+std::to_string(us/1000)
            +" thread_cpu_ms="+std::to_string(scanThreadCpu()-cpu_));
    }
private:
    const char* phase_;const char* component_;std::chrono::steady_clock::time_point start_{std::chrono::steady_clock::now()};std::uint64_t cpu_{scanThreadCpu()};
};
}
