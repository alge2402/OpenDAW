#include <opendaw/engine/DspDispatch.h>
#include <algorithm>
#include <cassert>
#include <utility>

namespace opendaw::engine
{
DspDispatch::~DspDispatch()
{
    for (const auto& job : jobs_)
        assert(!job.lease);
}

bool DspDispatch::reserve(DspExecution& execution, std::size_t node, std::span<const std::size_t> successors) noexcept
{
    if (reserved_ >= jobs_.size())
        return false;
    auto task = execution.tryClaim(node);
    if (!task)
        return false;
    auto& job = jobs_[reserved_++];
    assert(!job.lease);
    const auto& plan = execution.plan();
    const auto& details = plan.nodes[node];
    job.identity = {plan.revision, details.slot, node, details.track, details.processorIndex};
    job.lease.emplace(std::move(task));
    job.successors = successors;
    job.completed = false;
    return true;
}

void DspDispatch::discardReserved() noexcept
{
    while (reserved_)
        jobs_[--reserved_].lease.reset();
}

void DspDispatch::processJob(void* context, unsigned index) noexcept
{
    auto& dispatch = *static_cast<DspDispatch*>(context);
    auto& job = dispatch.jobs_[index];
    auto task = std::move(*job.lease);
    job.lease.reset();
    const auto process = [&](std::size_t node, DspExecution::Task& current) noexcept
    {
        if (current.cancelled())
            return false;
        current.sumAudioInputs();
        dispatch.process_(dispatch.context_, node, current);
        if (current.cancelled())
            return false;
        current.complete();
        return true;
    };
    if (!process(job.identity.node, task))
        return;
    const auto& plan = dispatch.execution_->plan();
    for (const auto node : job.successors)
    {
        const auto& details = plan.nodes[node];
        if (!dispatch.pool_->beginContinuation({plan.revision, details.slot, node, details.track, details.processorIndex}))
            return;
        auto next = dispatch.execution_->tryClaim(node);
        if (!next || !process(node, next))
            return;
    }
    job.completed = true;
}

DspTaskIdentity DspDispatch::identifyJob(const void* context, unsigned index) noexcept
{
    return static_cast<const DspDispatch*>(context)->jobs_[index].identity;
}

bool DspDispatch::runReserved(DspExecution& execution, DspWorkerPool& pool, Process process, void* context,
                              DspWorkerPool::Clock::time_point deadline, DspWorkerPool::WaitPolicy policy, std::stop_token stop) noexcept
{
    if (!reserved_ || !pool.idle() || !process)
    {
        discardReserved();
        execution.abandonBlock();
        return false;
    }
    execution_ = &execution;
    pool_ = &pool;
    process_ = process;
    context_ = context;
    const auto batch = pool.run(reserved_, processJob, this, deadline, policy, stop, identifyJob);
    const auto complete = batch.complete && std::all_of(jobs_.begin(), jobs_.begin() + reserved_,
        [](const Job& job) { return job.completed; });
    if (!complete)
        execution.abandonBlock();
    while (reserved_ > batch.claimed)
        jobs_[--reserved_].lease.reset();
    reserved_ = 0;
    return complete;
}

bool DspDispatch::runPlan(DspExecution& execution, std::size_t frames, DspWorkerPool* pool,
                          Process process, void* context, DspWorkerPool::Clock::time_point deadline) noexcept
{
    if (!process || (pool && !pool->idle()) || !execution.beginBlock(frames))
        return false;

    for (const auto& group : execution.plan().groups)
    {
        std::size_t prepared = 0;
        for (const auto node : group)
        {
            if (DspWorkerPool::Clock::now() >= deadline)
                break;
            if (pool && !execution.plan().nodes[node].coordinatorOnly)
            {
                if (!reserve(execution, node))
                    break;
            }
            else
            {
                auto task = execution.tryClaim(node);
                if (!task)
                    break;
                task.sumAudioInputs();
                process(context, node, task);
                task.complete();
            }
            ++prepared;
        }
        if (prepared != group.size() || DspWorkerPool::Clock::now() >= deadline)
        {
            discardReserved();
            execution.abandonBlock();
            return false;
        }
        if (reserved_ && !runReserved(execution, *pool, process, context, deadline))
            return false;
    }
    return !execution.result().empty();
}
}
