#pragma once
#include <opendaw/engine/PluginProcessor.h>
#include <opendaw/engine/SpscRing.h>
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <new>
#include <chrono>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#elif JUCE_LINUX
#include <cerrno>
#include <fcntl.h>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace opendaw::plugins::localVst3
{
inline constexpr unsigned frames=512,delayBlocks=4,delayFrames=frames*delayBlocks;
inline constexpr unsigned minQuantum=2,defaultQuantum=32;
inline constexpr std::uint32_t protocol=4;
enum class Stage : unsigned { starting, prepared, stopping, failed };

struct Input
{
    struct Midi {std::uint16_t frame,offset,size;std::uint64_t noteKey;};
    struct Parameter {std::uint16_t frame,index;float value;};
    std::array<engine::PluginContext,frames/minQuantum> contexts{};
    engine::PluginContext stopContext;
    std::uint64_t block{},epoch{};
    std::array<float,frames> left{},right{};
    std::array<Midi,256> events{};
    std::array<std::uint8_t,16384> midi{};
    std::array<Parameter,4096> parameters{};
    std::uint16_t eventCount{},midiBytes{},parameterCount{};
};

struct Output
{
    std::uint64_t block{},epoch{};
    std::array<float,frames> left{},right{};
};

struct Shared
{
    std::uint32_t version{protocol};
    std::atomic<Stage> stage{Stage::starting};
    std::atomic<std::uint64_t> heartbeat{},submitted{},completed{},audioEpoch{};
    std::atomic<bool> stop{},showEditor{},hideEditor{};
    std::atomic<std::uint32_t> capture{},captured{},stateSize{};
#if JUCE_LINUX
    alignas(4) std::atomic<std::uint32_t> inputSignal{};
#endif
    std::array<std::uint8_t,model::maxPluginStateBytes> state{};
    engine::SpscRing<Input,8> input;
    engine::SpscRing<Output,8> output;
};
static_assert(std::atomic<float>::is_always_lock_free);
static_assert(std::atomic<Stage>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<std::uint32_t>::is_always_lock_free);

class Mapping final
{
public:
    Mapping(const std::string& token,bool owner)
    {
        if(token.size()!=32 || token.find_first_not_of("0123456789abcdef")!=token.npos)return;
#if JUCE_WINDOWS
        const auto key=L"Local\\OpenDAW.VST3."+std::wstring(token.begin(),token.end());
        handle_=owner?CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Shared),key.c_str()):
            OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,key.c_str());
        if(!handle_ || (owner && GetLastError()==ERROR_ALREADY_EXISTS))return;
        shared_=static_cast<Shared*>(MapViewOfFile(handle_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared)));
#elif JUCE_LINUX
        name_="/OpenDAW.VST3."+token;
        descriptor_=shm_open(name_.c_str(),owner?O_CREAT|O_EXCL|O_RDWR:O_RDWR,0600);
        if(descriptor_<0)return;
        owner_=owner;
        if(owner && ftruncate(descriptor_,sizeof(Shared))!=0)return;
        struct stat info{};
        if(fstat(descriptor_,&info)!=0 || info.st_size!=sizeof(Shared))return;
        const auto memory=mmap(nullptr,sizeof(Shared),PROT_READ|PROT_WRITE,MAP_SHARED,descriptor_,0);
        if(memory!=MAP_FAILED)shared_=static_cast<Shared*>(memory);
#else
        (void)owner;
#endif
#if JUCE_LINUX
        // Both processes already hold descriptors after the worker attaches.
        if(!owner && shared_)shm_unlink(name_.c_str());
#endif
        if(owner && shared_)new(shared_) Shared;
    }
    ~Mapping()
    {
#if JUCE_WINDOWS
        if(shared_)UnmapViewOfFile(shared_);
        if(handle_)CloseHandle(handle_);
#elif JUCE_LINUX
        if(shared_)munmap(shared_,sizeof(Shared));
        if(descriptor_>=0)close(descriptor_);
        if(owner_)shm_unlink(name_.c_str());
#endif
    }
    Mapping(const Mapping&)=delete;
    Mapping& operator=(const Mapping&)=delete;
    Shared* get() const noexcept{return shared_;}

    std::uint32_t audioInputSignal() const noexcept
    {
#if JUCE_LINUX
        return shared_->inputSignal.load(std::memory_order_acquire);
#else
        return 0;
#endif
    }

    void notifyAudioInput() noexcept
    {
#if JUCE_LINUX
        auto& signal=shared_->inputSignal;
        signal.fetch_add(1,std::memory_order_release);
        syscall(SYS_futex,&signal,FUTEX_WAKE,1,nullptr,nullptr,0);
#endif
    }

    void waitForAudioInput(std::uint32_t observed) noexcept
    {
#if JUCE_LINUX
        static_assert(sizeof(Shared::inputSignal)==sizeof(std::uint32_t));
        // Sample before checking the ring, so a push between the empty check
        // and the kernel wait changes the word and cannot lose a wakeup.
        const timespec limit{0,10000000};
        const auto result=syscall(SYS_futex,&shared_->inputSignal,FUTEX_WAIT,observed,&limit,nullptr,0);
        if(result==0 || errno==EAGAIN || errno==EINTR || errno==ETIMEDOUT)
            return;
#else
        (void)observed;
#endif
        std::this_thread::sleep_for(std::chrono::microseconds(250));
    }
private:
    Shared* shared_{};
#if JUCE_WINDOWS
    HANDLE handle_{};
#elif JUCE_LINUX
    int descriptor_{-1};
    std::string name_;
    bool owner_{};
#endif
};
}
