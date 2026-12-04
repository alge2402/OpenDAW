#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#if JUCE_MAC
#include <array>
#include <cstring>
#endif
#if (JUCE_LINUX || JUCE_MAC)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#if JUCE_WINDOWS
#include <windows.h>
#endif
namespace opendaw::plugins
{
// Only phase/heartbeat counters cross the process boundary. No paths or states.
class ScanActivity
{
    struct Shared
    {
        std::atomic<std::uint64_t> phase{},heartbeat{};
#if JUCE_MAC
        struct Phase {std::array<char,4096> data;std::size_t size;};
        std::array<Phase,2> recent{};
        std::atomic<unsigned> published{};
#endif
    };
public:
    ScanActivity(const std::string& nonce,bool owner)
    {
#if JUCE_WINDOWS
        const auto name=L"Local\\OpenDAW.ScanActivity."+std::wstring(nonce.begin(),nonce.end());
        mapping_=owner?CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Shared),name.c_str()):OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name.c_str());
        if(mapping_)data_=static_cast<Shared*>(MapViewOfFile(mapping_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared)));
        if(owner && data_)new(data_)Shared;
#elif (JUCE_LINUX || JUCE_MAC)
        static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
        if(nonce.empty() || nonce.size()>128 || nonce.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_")!=nonce.npos)return;
#if JUCE_MAC
        // Darwin limits POSIX shared-memory names to 31 bytes. A deterministic
        // hash retains the full nonce identity across independently started helpers.
        std::uint64_t hash=14695981039346656037ull;
        for(const unsigned char c:nonce){hash^=c;hash*=1099511628211ull;}
        name_="/odsa-"+std::to_string(hash);
#else
        name_="/OpenDAW.ScanActivity."+nonce;
#endif
        descriptor_=shm_open(name_.c_str(),owner?O_CREAT|O_EXCL|O_RDWR:O_RDWR,0600);
        if(descriptor_<0)return;
        owner_=owner;
        if(owner && ftruncate(descriptor_,sizeof(Shared))!=0)return;
        struct stat state{};
        auto expectedSize=static_cast<off_t>(sizeof(Shared));
#if JUCE_MAC
        // Darwin reports the page-rounded allocation as the POSIX shm size.
        // Still require the exact expected allocation, not an arbitrary prefix.
        const auto pageSize=sysconf(_SC_PAGESIZE);if(pageSize<=0)return;
        expectedSize=((expectedSize+pageSize-1)/pageSize)*pageSize;
#endif
        if(fstat(descriptor_,&state)!=0 || state.st_size!=expectedSize)return;
        const auto mapped=mmap(nullptr,sizeof(Shared),PROT_READ|PROT_WRITE,MAP_SHARED,descriptor_,0);
        if(mapped==MAP_FAILED)return;
        data_=static_cast<Shared*>(mapped);
        if(owner)new(data_)Shared;
#else
        (void)nonce;(void)owner;
#endif
    }
    ~ScanActivity(){
#if JUCE_WINDOWS
        if(data_)UnmapViewOfFile(data_);if(mapping_)CloseHandle(mapping_);
#elif (JUCE_LINUX || JUCE_MAC)
        if(data_)munmap(data_,sizeof(Shared));
        if(descriptor_>=0)::close(descriptor_);
        if(owner_)shm_unlink(name_.c_str());
#endif
    }
    void phase() noexcept{if(data_)data_->phase.fetch_add(1,std::memory_order_relaxed);}
    void pulse() noexcept{if(data_)data_->heartbeat.fetch_add(1,std::memory_order_relaxed);}
    bool connected() const noexcept{return data_!=nullptr;}
    std::uint64_t phases() const noexcept{return data_?data_->phase.load(std::memory_order_relaxed):0;}
    std::uint64_t heartbeats() const noexcept{return data_?data_->heartbeat.load(std::memory_order_relaxed):0;}
#if JUCE_MAC
    // Single child writer. Publish a completed slot so a killed child still
    // leaves its last complete phase. The owner reads only after reaping it.
    bool publishPhase(std::string_view text) noexcept
    {
        if(!data_ || text.size()>data_->recent[0].data.size())return false;
        const auto previous=data_->published.load(std::memory_order_relaxed);
        const unsigned next=previous==1?2:1;
        auto& slot=data_->recent[next-1];
        std::memcpy(slot.data.data(),text.data(),text.size());
        slot.size=text.size();
        data_->published.store(next,std::memory_order_release);
        return true;
    }
    std::string lastPhaseAfterExit() const
    {
        if(!data_)return {};
        const auto index=data_->published.load(std::memory_order_acquire);
        if(index<1 || index>data_->recent.size())return {};
        const auto& slot=data_->recent[index-1];
        return slot.size<=slot.data.size()?std::string(slot.data.data(),slot.size):std::string{};
    }
#endif
private:
    Shared* data_{};
#if JUCE_WINDOWS
    HANDLE mapping_{};
#elif (JUCE_LINUX || JUCE_MAC)
    int descriptor_{-1};bool owner_{};std::string name_;
#endif
};
// CPU movement is evidence of activity, not proof of useful work. The total
// deadline is never extended by a busy loop or an idle GUI heartbeat.
class ActivityWatch
{
public:
    explicit ActivityWatch(ScanActivity& shared):shared_(shared){}
    void sample(std::uint64_t cpu)
    {
        const auto now=std::chrono::steady_clock::now();const auto phase=shared_.phases();
        bool cpuProgress=cpu!=cpu_;
#if JUCE_MAC
        // Darwin exposes sub-millisecond housekeeping that Linux's process
        // clock ticks do not. Require 1 ms cumulative CPU work to renew activity;
        // retain the exact counter for reports and the unchanged total deadline.
        cpuProgress=cpu<cpuActivity_ || cpu-cpuActivity_>=10000;
        if(cpuProgress)cpuActivity_=cpu;
#endif
        if(cpuProgress){lastCpu_=now;}
        if(phase!=phase_){lastPhase_=now;}
        const auto heartbeat=shared_.heartbeats();
        if(heartbeat!=heartbeat_){lastHeartbeat_=now;heartbeatSeen_=true;}
        heartbeat_=heartbeat;
        if(cpuProgress || phase!=phase_)lastProgress_=now;
        cpu_=cpu;phase_=phase;
    }
    std::chrono::milliseconds idleFor() const{return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-lastProgress_);}
    bool active() const noexcept{return (cpu_!=0 || phase_!=0) && idleFor()<std::chrono::milliseconds(500);}
    std::string detail() const
    {
        const auto now=std::chrono::steady_clock::now();
        auto age=[&](const auto& value){return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(now-value).count());};
        return "ipc_connected="+std::to_string(shared_.connected())+" phase_sequence="+std::to_string(phase_)
            +" phase_age_ms="+age(lastPhase_)+" heartbeat="+std::to_string(heartbeat_)
            +" message_heartbeat_age_ms="+(heartbeatSeen_?age(lastHeartbeat_):"unseen")
            +" cpu_100ns="+std::to_string(cpu_)+" cpu_age_ms="+age(lastCpu_)+" idle_ms="+std::to_string(idleFor().count());
    }
private:
    ScanActivity& shared_;std::uint64_t cpu_{},phase_{},heartbeat_{};bool heartbeatSeen_{};
#if JUCE_MAC
    std::uint64_t cpuActivity_{};
#endif
    std::chrono::steady_clock::time_point lastProgress_{std::chrono::steady_clock::now()};
    std::chrono::steady_clock::time_point lastCpu_{lastProgress_},lastPhase_{lastProgress_},lastHeartbeat_{lastProgress_};
};
}
