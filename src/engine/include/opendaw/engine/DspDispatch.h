#pragma once

#include <opendaw/engine/DspScheduler.h>
#include <opendaw/engine/DspWorkerPool.h>
#include <optional>

namespace opendaw::engine
{
// Owned by one coordinator. Preallocate once on its control thread. A processor
// and its context must outlive the batch, including any late call.
class DspDispatch final
{
public:
    using Process = void (*)(void*, std::size_t, DspExecution::Task&) noexcept;
    explicit DspDispatch(std::size_t capacity) : jobs_(capacity) {}
    ~DspDispatch();
    DspDispatch(const DspDispatch&) = delete;
    DspDispatch& operator=(const DspDispatch&) = delete;

    // Full topological execution. Only bounded coordinator nodes may run
    // inline. For zero workers the caller explicitly requests serial QA.
    bool runPlan(DspExecution&, std::size_t frames, DspWorkerPool*, Process, void*,
                 DspWorkerPool::Clock::time_point deadline) noexcept;
    // Reserve a ready node and optionally give that worker its exclusive
    // same-track successors. All other nodes keep their original owners.
    bool reserve(DspExecution&, std::size_t node, std::span<const std::size_t> successors = {}) noexcept;
    bool runReserved(DspExecution&, DspWorkerPool&, Process, void*,
                     DspWorkerPool::Clock::time_point deadline,
                     DspWorkerPool::WaitPolicy = DspWorkerPool::WaitPolicy::realtime, std::stop_token = {}) noexcept;
    void discardReserved() noexcept;

private:
    struct Job
    {
        std::optional<DspExecution::Task> lease;
        DspTaskIdentity identity;
        std::span<const std::size_t> successors;
        bool completed{};
    };
    static void processJob(void*, unsigned) noexcept;
    static DspTaskIdentity identifyJob(const void*, unsigned) noexcept;
    std::vector<Job> jobs_;
    unsigned reserved_{};
    DspExecution* execution_{};
    DspWorkerPool* pool_{};
    Process process_{};
    void* context_{};
};
}
