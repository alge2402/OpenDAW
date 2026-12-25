#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stop_token>

namespace opendaw::engine
{
class DspProfiler;

struct DspTaskIdentity
{
    std::uint64_t revision{}, slot{};
    std::size_t node{}, track{}, insert{};
};

struct DspTaskTiming
{
    DspTaskIdentity identity;
    std::uint64_t submittedUs{}, startedUs{}, finishedUs{}, deadlineUs{};
};

enum class DspWaitFailure { none, beforeDispatch, deadline, pollLimit, cancelled };

struct DspWorkerStats
{
    std::uint64_t tasks{}, busyNanoseconds{}, queueNanoseconds{};
    bool realtimePriority{}, active{};
    std::uint64_t maxNanoseconds{}, overdue{}, overlappingStarts{}, threadId{};
    DspTaskTiming currentTask, lateTask;
};

struct DspWorkerBatch
{
    unsigned claimed{};
    bool complete{};
};

class DspWorkerPool final
{
public:
    using Clock = std::chrono::steady_clock;
    using Work = void (*)(void*, unsigned) noexcept;
    using Identify = DspTaskIdentity (*)(const void*, unsigned) noexcept;
    enum class WaitPolicy { realtime, offline };
    static constexpr unsigned maxWorkers = 32;
    static constexpr unsigned maxTasks = 65535;

    explicit DspWorkerPool(unsigned workers, bool realtimePriority = true);
    ~DspWorkerPool();
    void shutdown() noexcept; // Detached coordinator only. Joins outside the audio callback.
    DspWorkerPool(const DspWorkerPool&) = delete;
    DspWorkerPool& operator=(const DspWorkerPool&) = delete;

    unsigned size() const noexcept { return size_; }
    DspWorkerStats stats(unsigned worker) const noexcept;
    unsigned peakParallelism() const noexcept { return peak_.load(std::memory_order_relaxed); }
    std::uint64_t deadlineMisses() const noexcept { return misses_.load(std::memory_order_relaxed); }
    std::uint64_t lateTasks() const noexcept { return late_.load(std::memory_order_relaxed); }
    DspWaitFailure lastWaitFailure() const noexcept { return lastWaitFailure_.load(std::memory_order_relaxed); }

    // One coordinator owns run/idle. The context lives until idle(), including
    // after a miss. Only indices [0, claimed) may touch that context after run().
    // Successful completion also waits for all worker-side accesses to finish.
    bool idle() const noexcept;
    DspWorkerBatch run(unsigned count, Work, void* context, Clock::time_point deadline,
                       WaitPolicy = WaitPolicy::realtime, std::stop_token = {}, Identify = nullptr) noexcept;
private:
    friend class DspDispatch;
    // Within a dispatched chain, keep the visible timing attached to the
    // actual insert and decline to start another insert after the deadline.
    bool beginContinuation(DspTaskIdentity) noexcept;
    struct Worker;
    static thread_local Worker* currentWorker_;
    void work(Worker&) noexcept;
    void wake() noexcept;

    const unsigned size_;
    const bool realtimePriority_;
    std::unique_ptr<Worker[]> workers_;
    std::atomic<bool> stop_{};
    // The generation, exclusive claim cursor and claim limit share one CAS.
    // A worker stalled before claiming cannot access a superseded batch.
    std::atomic<std::uint64_t> publication_{};
    std::atomic<unsigned> finished_{}, active_{}, peak_{};
    std::atomic<std::uint64_t> misses_{}, late_{};
    std::atomic<DspWaitFailure> lastWaitFailure_{};
    Work function_{};
    Identify identify_{};
    void* context_{};
    Clock::time_point submitted_{}, deadline_{};
    DspProfiler* profile_{};
    std::uint64_t profileCallbackNs_{};
};
}
