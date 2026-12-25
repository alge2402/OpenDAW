#include <opendaw/engine/DspWorkerPool.h>
#include "DspProfiler.h"
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <optional>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <avrt.h>
#elif defined(__linux__)
#include <cerrno>
#include <pthread.h>
#include <semaphore.h>
#include <sys/syscall.h>
#include <unistd.h>
#else
#include <semaphore>
#endif

#if defined(_M_X64) || defined(__x86_64__)
#include <immintrin.h>
#endif

namespace opendaw::engine
{
namespace
{
constexpr std::uint64_t cursorMask = DspWorkerPool::maxTasks;
constexpr std::uint64_t limitMask = cursorMask << 16;
constexpr std::uint64_t generationStep = std::uint64_t{1} << 32;

unsigned cursor(std::uint64_t publication) noexcept
{
    return static_cast<unsigned>(publication & cursorMask);
}

unsigned limit(std::uint64_t publication) noexcept
{
    return static_cast<unsigned>((publication & limitMask) >> 16);
}

void pauseDsp() noexcept
{
#if defined(_M_X64) || defined(__x86_64__)
    _mm_pause();
#elif defined(__aarch64__)
    asm volatile("yield" ::: "memory");
#endif
}

std::uint64_t microseconds(DspWorkerPool::Clock::time_point time) noexcept
{
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(time.time_since_epoch()).count());
}

std::uint64_t currentThreadId() noexcept
{
#ifdef _WIN32
    return GetCurrentThreadId();
#elif defined(__linux__)
    return static_cast<std::uint64_t>(syscall(SYS_gettid));
#else
    return 0;
#endif
}

class TaskTrace
{
public:
    void publish(const DspTaskTiming& value) noexcept
    {
        sequence_.fetch_add(1, std::memory_order_acq_rel);
        const std::uint64_t fields[] = {value.identity.revision, value.identity.slot, value.identity.node,
            value.identity.track, value.identity.insert, value.submittedUs, value.startedUs, value.finishedUs, value.deadlineUs};
        for (std::size_t i = 0; i < fields_.size(); ++i)
            fields_[i].store(fields[i], std::memory_order_relaxed);
        sequence_.fetch_add(1, std::memory_order_release);
    }

    DspTaskTiming read() const noexcept
    {
        for (unsigned attempt = 0; attempt < 2; ++attempt)
        {
            const auto begin = sequence_.load(std::memory_order_acquire);
            if (begin & 1)
                continue;
            std::uint64_t fields[9];
            for (std::size_t i = 0; i < fields_.size(); ++i)
                fields[i] = fields_[i].load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (begin == sequence_.load(std::memory_order_relaxed))
                return {{fields[0], fields[1], static_cast<std::size_t>(fields[2]), static_cast<std::size_t>(fields[3]),
                    static_cast<std::size_t>(fields[4])}, fields[5], fields[6], fields[7], fields[8]};
        }
        return {};
    }

private:
    std::atomic<std::uint64_t> sequence_{};
    std::array<std::atomic<std::uint64_t>, 9> fields_{};
};

struct WorkerPriority
{
#ifdef _WIN32
    HANDLE registration{};
    DWORD task{};
    WorkerPriority() noexcept
    {
        registration = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task);
        if (registration)
            AvSetMmThreadPriority(registration, AVRT_PRIORITY_LOW);
    }
    ~WorkerPriority() { if (registration) AvRevertMmThreadCharacteristics(registration); }
    bool enabled() const noexcept { return registration != nullptr; }
#elif defined(__linux__)
    const bool registered = [] {
        const auto priority = sched_get_priority_min(SCHED_RR);
        const sched_param request{priority};
        return priority >= 0 && !pthread_setschedparam(pthread_self(), SCHED_RR, &request);
    }();
    bool enabled() const noexcept { return registered; }
#else
    bool enabled() const noexcept { return false; }
#endif
};
}

struct alignas(64) DspWorkerPool::Worker
{
#ifdef _WIN32
    HANDLE bell = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    Worker() { if (!bell) throw std::runtime_error("DSP worker event creation failed"); }
    ~Worker() { CloseHandle(bell); }
    void signal() noexcept { SetEvent(bell); }
    void sleep() noexcept { WaitForSingleObject(bell, INFINITE); }
#else
    std::atomic<bool> signalled{};
#ifdef __linux__
    sem_t bell;
    Worker() { if (sem_init(&bell, 0, 0)) throw std::runtime_error("DSP worker semaphore creation failed"); }
    ~Worker() { sem_destroy(&bell); }
    void signal() noexcept { if (!signalled.exchange(true, std::memory_order_acq_rel)) sem_post(&bell); }
    void sleep() noexcept
    {
        while (sem_wait(&bell) && errno == EINTR) {}
        signalled.exchange(false, std::memory_order_acq_rel);
    }
#else
    std::binary_semaphore bell{0};
    void signal() noexcept { if (!signalled.exchange(true, std::memory_order_acq_rel)) bell.release(); }
    void sleep() noexcept { bell.acquire(); signalled.exchange(false, std::memory_order_acq_rel); }
#endif
#endif
    std::thread thread;
    std::atomic<std::uint64_t> tasks{}, busy{}, queued{};
    std::atomic<bool> realtime{}, working{};
    std::atomic<std::uint64_t> maximum{}, overdue{}, overlapping{}, threadId{};
    TaskTrace currentTask, lateTask;
    DspTaskTiming timing;
};

thread_local DspWorkerPool::Worker* DspWorkerPool::currentWorker_ = nullptr;

DspWorkerPool::DspWorkerPool(unsigned workers, bool realtimePriority)
    : size_(std::min(workers, maxWorkers)), realtimePriority_(realtimePriority), workers_(std::make_unique<Worker[]>(size_))
{
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    static_assert(std::atomic<bool>::is_always_lock_free);
    try
    {
        for (unsigned i = 0; i < size_; ++i)
            workers_[i].thread = std::thread([this, i] { work(workers_[i]); });
    }
    catch (...)
    {
        shutdown();
        throw;
    }
}

DspWorkerPool::~DspWorkerPool()
{
    shutdown();
}

void DspWorkerPool::shutdown() noexcept
{
    stop_.store(true, std::memory_order_release);
    wake();
    for (unsigned i = 0; i < size_; ++i)
        if (workers_[i].thread.joinable())
            workers_[i].thread.join();
}

void DspWorkerPool::wake() noexcept
{
    for (unsigned i = 0; i < size_; ++i)
        workers_[i].signal();
}

bool DspWorkerPool::idle() const noexcept
{
    return finished_.load(std::memory_order_acquire) ==
        cursor(publication_.load(std::memory_order_relaxed));
}

DspWorkerBatch DspWorkerPool::run(unsigned count, Work function, void* context, Clock::time_point deadline,
                                 WaitPolicy policy, std::stop_token stop, Identify identify) noexcept
{
    if (!size_ || !count || count > maxTasks || !function || !idle() || stop.stop_requested())
        return {};
    if (Clock::now() >= deadline)
    {
        lastWaitFailure_.store(DspWaitFailure::beforeDispatch, std::memory_order_relaxed);
        misses_.fetch_add(1, std::memory_order_relaxed);
        return {};
    }
    const auto previous = publication_.load(std::memory_order_relaxed);
    const auto generation = (previous & ~(generationStep - 1)) + generationStep;
    if (!generation)
        return {};
    function_ = function;
    identify_ = identify;
    context_ = context;
    submitted_ = Clock::now();
    deadline_ = deadline;
    profile_ = DspProfiler::owner();
    profileCallbackNs_ = profile_ ? DspProfiler::current()->startedNs : 0;
    finished_.store(0, std::memory_order_relaxed);
    publication_.store(generation | (std::uint64_t{count} << 16), std::memory_order_release);
    wake();
    bool complete = false;
    auto failure = DspWaitFailure::pollLimit;
    // The clock caps both waits. The device owner also caps active polls.
    // A detached offline consumer can yield its timeslice to unfinished DSP.
    for (unsigned poll = 0; policy == WaitPolicy::offline || poll < 262144; ++poll)
    {
        if (stop.stop_requested())
        {
            failure = DspWaitFailure::cancelled;
            break;
        }
        if (Clock::now() >= deadline)
        {
            failure = DspWaitFailure::deadline;
            break;
        }
        if (finished_.load(std::memory_order_acquire) == count)
        {
            complete = true;
            break;
        }
        if (policy == WaitPolicy::offline && poll >= 1024)
            std::this_thread::yield();
        else
            pauseDsp();
    }
    const auto claimed = cursor(publication_.fetch_and(~limitMask, std::memory_order_acq_rel));
    if (!complete)
    {
        lastWaitFailure_.store(failure, std::memory_order_relaxed);
        misses_.fetch_add(1, std::memory_order_relaxed);
        const auto finished = std::min(claimed, finished_.load(std::memory_order_acquire));
        late_.fetch_add(claimed - finished, std::memory_order_relaxed);
    }
    return {claimed, complete};
}

bool DspWorkerPool::beginContinuation(DspTaskIdentity identity) noexcept
{
    const auto start = Clock::now();
    if (start >= deadline_)
        return false;
    auto& worker = *currentWorker_;
    worker.timing = {identity, microseconds(start), microseconds(start), 0, microseconds(deadline_)};
    worker.currentTask.publish(worker.timing);
    return true;
}

void DspWorkerPool::work(Worker& worker) noexcept
{
    currentWorker_ = &worker;
    worker.threadId.store(currentThreadId(), std::memory_order_relaxed);
    std::optional<WorkerPriority> priority;
    if (realtimePriority_)
        priority.emplace();
    worker.realtime.store(priority && priority->enabled(), std::memory_order_relaxed);
    Clock::time_point resumed{};
    bool afterSleep = false;
    while (!stop_.load(std::memory_order_acquire))
    {
        auto current = publication_.load(std::memory_order_acquire);
        if (cursor(current) >= limit(current))
        {
            worker.sleep();
            afterSleep = true;
            if (DspProfiler::enabled())
                resumed = Clock::now();
            continue;
        }
        if (!publication_.compare_exchange_weak(current, current + 1,
                std::memory_order_acquire, std::memory_order_relaxed))
            continue;
        const auto start = Clock::now();
        const auto first = identify_ ? identify_(context_, cursor(current)) : DspTaskIdentity{};
        const auto running = active_.fetch_add(1, std::memory_order_relaxed) + 1;
        if (identify_)
        {
            worker.timing = {first, microseconds(submitted_), microseconds(start), 0,
                microseconds(deadline_)};
            worker.currentTask.publish(worker.timing);
        }
        worker.working.store(true, std::memory_order_relaxed);
        if (running > 1)
            worker.overlapping.fetch_add(1, std::memory_order_relaxed);
        auto peak = peak_.load(std::memory_order_relaxed);
        while (peak < running && !peak_.compare_exchange_weak(peak, running, std::memory_order_relaxed)) {}
        DspProfiler::IpcTiming ipcTiming;
        {
            DspProfiler::Worker profileIpc(profile_ ? &ipcTiming : nullptr);
            diagnostics::RealtimeScope realtime;
            function_(context_, cursor(current));
        }
        const auto end = Clock::now();
        if (profile_)
        {
            profile_->record({first, identify_ ? worker.timing.identity : first, profileCallbackNs_,
                DspProfiler::ns(submitted_), afterSleep && resumed >= submitted_ ? DspProfiler::ns(resumed) : 0,
                DspProfiler::ns(start), DspProfiler::ns(end), DspProfiler::ns(deadline_),
                worker.threadId.load(std::memory_order_relaxed), cursor(current),
                static_cast<unsigned>(&worker - workers_.get()), afterSleep, ipcTiming});
        }
        afterSleep = false;
        worker.queued.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(start - submitted_).count(), std::memory_order_relaxed);
        const auto duration = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count());
        worker.busy.fetch_add(duration, std::memory_order_relaxed);
        if (duration > worker.maximum.load(std::memory_order_relaxed))
            worker.maximum.store(duration, std::memory_order_relaxed);
        if (end >= deadline_)
        {
            if (identify_)
            {
                worker.timing.finishedUs = microseconds(end);
                worker.lateTask.publish(worker.timing);
            }
            worker.overdue.fetch_add(1, std::memory_order_relaxed);
        }
        worker.tasks.fetch_add(1, std::memory_order_relaxed);
        worker.working.store(false, std::memory_order_relaxed);
        active_.fetch_sub(1, std::memory_order_relaxed);
        // All uses of the batch descriptor must precede completion. Use a
        // release sequence across workers so the coordinator can recycle it.
        finished_.fetch_add(1, std::memory_order_acq_rel);
    }
}

DspWorkerStats DspWorkerPool::stats(unsigned index) const noexcept
{
    if (index >= size_)
        return {};
    const auto& worker = workers_[index];
    return {worker.tasks.load(std::memory_order_relaxed), worker.busy.load(std::memory_order_relaxed),
            worker.queued.load(std::memory_order_relaxed), worker.realtime.load(std::memory_order_relaxed),
            worker.working.load(std::memory_order_relaxed), worker.maximum.load(std::memory_order_relaxed),
            worker.overdue.load(std::memory_order_relaxed), worker.overlapping.load(std::memory_order_relaxed),
            worker.threadId.load(std::memory_order_relaxed), worker.currentTask.read(), worker.lateTask.read()};
}
}
