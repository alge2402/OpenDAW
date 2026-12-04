#include <opendaw/plugins/LinuxFdCallbacks.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>

namespace
{
struct Registration
{
    // A callback may unregister itself. A different thread cannot complete
    // unregistration while the callback still uses its owner's state.
    std::recursive_mutex gate;
    bool active{true};
    std::function<void(int)> callback;
};
struct Registry
{
    std::mutex mutex;
    std::map<int,std::shared_ptr<Registration>> entries;
    std::atomic<std::uint64_t> dropped{};
};
Registry& registry()
{
    // JUCE/platform teardown may unregister FDs during static destruction.
    // Entries are erased normally; the small registry lives for the process.
    static auto* value=new Registry;return *value;
}
void revoke(const std::shared_ptr<Registration>& entry)
{
    if(entry){std::lock_guard lock(entry->gate);entry->active=false;}
}
}

extern "C" void opendawOriginalRegisterFd(int,std::function<void(int)>,short)
    asm("__real__ZN4juce14LinuxEventLoop18registerFdCallbackEiSt8functionIFviEEs");
extern "C" void opendawOriginalUnregisterFd(int)
    asm("__real__ZN4juce14LinuxEventLoop20unregisterFdCallbackEi");
extern "C" void opendawRegisterFd(int,std::function<void(int)>,short)
    asm("__wrap__ZN4juce14LinuxEventLoop18registerFdCallbackEiSt8functionIFviEEs");
extern "C" void opendawUnregisterFd(int)
    asm("__wrap__ZN4juce14LinuxEventLoop20unregisterFdCallbackEi");

void opendawRegisterFd(int fd,std::function<void(int)> callback,short events)
{
    auto current=std::make_shared<Registration>();current->callback=std::move(callback);
    std::shared_ptr<Registration> previous;
    auto& state=registry();
    {std::lock_guard lock(state.mutex);previous=std::move(state.entries[fd]);state.entries[fd]=current;}
    revoke(previous);
    opendawOriginalRegisterFd(fd,[current](int descriptor)
    {
        // Keep both the gate and callable alive even when nested dispatch
        // unregisters this FD and releases JUCE's stored callback object.
        const auto retained=current;
        std::lock_guard lock(retained->gate);
        if(retained->active)retained->callback(descriptor);
        else registry().dropped.fetch_add(1,std::memory_order_relaxed);
    },events);
}
void opendawUnregisterFd(int fd)
{
    std::shared_ptr<Registration> previous;auto& state=registry();
    {std::lock_guard lock(state.mutex);const auto found=state.entries.find(fd);
        if(found!=state.entries.end()){previous=std::move(found->second);state.entries.erase(found);}}
    // Revoke before JUCE releases its registered function. JUCE may already
    // hold a copy for this poll cycle, which must not call a retired owner.
    revoke(previous);
    opendawOriginalUnregisterFd(fd);
}
std::uint64_t opendaw::plugins::staleLinuxFdCallbacksDropped() noexcept
{
    return registry().dropped.load(std::memory_order_relaxed);
}
