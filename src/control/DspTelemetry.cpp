#include <opendaw/control/CommandService.h>
#include <algorithm>
#include <cmath>

namespace opendaw::control
{
namespace
{
constexpr std::uint64_t samplePeriodUs = 100000, windowUs = 1000000, clientHoldUs = 3000000;

std::uint64_t delta(std::uint64_t value,std::uint64_t baseline) noexcept
{
    return value>=baseline ? value-baseline : 0;
}
}

void CommandService::monitorDeviceCallbacks(bool enabled) noexcept
{
    auto& state=dspTelemetry_;
    state.monitor=enabled;
    const bool capture=enabled || engine::AudioEngine::transportMicroseconds()<state.clientUntilUs;
    if (capture!=state.capturing)
    {
        engine_.monitorDeviceCallbacks(capture);
        state.capturing=capture;
    }
}

const DspTelemetry& CommandService::dspTelemetry(bool fromClient)
{
    if (fromClient)
        dspTelemetry_.clientUntilUs=engine::AudioEngine::transportMicroseconds()+clientHoldUs;
    pollDspTelemetry();
    return dspTelemetry_.snapshot;
}

void CommandService::pollDspTelemetry()
{
    auto& state=dspTelemetry_;
    auto& snapshot=state.snapshot;
    const auto now=engine::AudioEngine::transportMicroseconds();
    monitorDeviceCallbacks(state.monitor);
    if (now<snapshot.sampledAtUs+samplePeriodUs)
        return;

    const auto event=[&](const char* code,std::uint64_t count=1)
    {
        if (!count) return;
        snapshot.events[snapshot.nextEvent]={now,count,code};
        snapshot.nextEvent=(snapshot.nextEvent+1)%snapshot.events.size();
        snapshot.eventCount=std::min(snapshot.eventCount+1,snapshot.events.size());
    };
    const auto callbacks=engine_.deviceCallbackStats();
    const auto stats=engine_.dspMonitorSnapshot();
    const auto samePool=snapshot.pool.poolId==stats.poolId;
    const auto driver=audioDeviceDropouts();
    const auto fault=engine_.telemetry().fault;
    const auto stop=engine_.requestedStop();
    if (state.initialized)
    {
        event("callback_deadline",delta(callbacks.deadlineMisses,state.previousCallback.deadlineMisses));
        event("worker_deadline",samePool ? delta(stats.deadlineMisses,snapshot.pool.deadlineMisses) : stats.deadlineMisses);
        event("late_dsp_node",samePool ? delta(stats.lateNodes,snapshot.pool.lateNodes) : stats.lateNodes);
        if (stats.status.change!=state.previousChange)
        {
            if (stats.status.change==engine::DspChangeState::awaitingWorker) event("worker_still_running");
            if (stats.status.change==engine::DspChangeState::poolUnavailable) event("pool_unavailable");
            if (stats.status.change==engine::DspChangeState::suspended) event("pool_suspended");
        }
        if (fault!=engine::RenderFault::none && fault!=state.previousFault) event("render_fault");
        if (stop!=state.previousStop && engine_.lastStopReason()==engine::TransportStopReason::engineFault)
            event("controlled_engine_stop");
    }
    state.initialized=true;
    state.previousFault=fault;
    state.previousChange=stats.status.change;
    state.previousStop=stop;
    state.previousCallback=callbacks;

    snapshot.workerLoad.fill(0.);
    if (samePool && snapshot.sampledAtUs && now>snapshot.sampledAtUs)
        for (unsigned index=0;index<stats.workers;++index)
            snapshot.workerLoad[index]=std::clamp(double(delta(stats.worker[index].busyNanoseconds,
                snapshot.pool.worker[index].busyNanoseconds))/(1000.*double(now-snapshot.sampledAtUs)),0.,1.);

    if (now>=state.nextPluginPollUs)
    {
        state.nextPluginPollUs=now+windowUs;
        if (const auto conflicts=plugins_?plugins_->dspStateLockConflicts():std::nullopt)
        {
            if (state.previousPluginLocks && *conflicts<*state.previousPluginLocks)
                state.basePluginLocks=0;
            event("native_vst3_state_lock",delta(*conflicts,state.previousPluginLocks.value_or(*conflicts)));
            state.previousPluginLocks=conflicts;
            snapshot.stateLockConflicts=delta(*conflicts,state.basePluginLocks.value_or(0));
        }
        else if (!plugins_)
            snapshot.stateLockConflicts.reset();
    }

    if (driver<0)
    {
        snapshot.driverDropouts.reset();
        state.baseDropouts=-1;
    }
    else
    {
        if (driver<state.previousDropouts) state.baseDropouts=0;
        snapshot.driverDropouts=delta(driver,std::max(0,state.baseDropouts));
    }
    state.previousDropouts=driver;

    snapshot.pool=stats;
    const auto base=stats.poolId==state.basePool.poolId ? state.basePool : engine::DspMonitorSnapshot{};
    snapshot.callbacks=delta(callbacks.calls,state.baseCallback.calls);
    snapshot.callbackMisses=delta(callbacks.deadlineMisses,state.baseCallback.deadlineMisses);
    snapshot.missingSamples=delta(stats.lostSamples,state.basePool.lostSamples);
    snapshot.workerMisses=delta(stats.deadlineMisses,base.deadlineMisses);
    snapshot.lateNodes=delta(stats.lateNodes,base.lateNodes);
    snapshot.discardedFrames=delta(stats.droppedNodeFrames,base.droppedNodeFrames);
    snapshot.mutedFrames=delta(stats.mutedFrames,base.mutedFrames);
    snapshot.tasks=delta(stats.totalTasks,base.totalTasks);
    snapshot.parallelStarts=delta(stats.overlappingStarts,base.overlappingStarts);
    snapshot.sampledAtUs=now;

    if (state.capturing && state.batch.empty())
    {
        state.batch.resize(4096);
        state.recent.reserve(8192);
        state.durations.reserve(8192);
    }
    if (!state.capturing) state.recent.clear();
    const auto count=state.capturing?engine_.drainDeviceCallbacks(state.batch):0;
    const auto earliest=std::max(state.cutoffUs,now>windowUs?now-windowUs:0);
    std::erase_if(state.recent,[&](const auto& sample){return sample.timeUs<earliest;});
    const auto excess=state.recent.size()+count>8192 ? state.recent.size()+count-8192 : 0;
    state.recent.erase(state.recent.begin(),state.recent.begin()+static_cast<std::ptrdiff_t>(excess));
    for (std::size_t i=0;i<count;++i)
        if (state.batch[i].timeUs>=earliest)
            state.recent.push_back(state.batch[i]);

    auto& durations=state.durations;
    durations.clear();
    double elapsed=0,budget=0;
    for (const auto& sample:state.recent)
    {
        elapsed+=double(sample.elapsedUs);
        budget+=double(sample.budgetUs);
        durations.push_back(sample.elapsedUs);
    }
    std::sort(durations.begin(),durations.end());
    const auto quantile=[&](double fraction)
    {
        return durations.empty()?std::uint64_t{}:
            durations[std::size_t(std::ceil(fraction*double(durations.size())))-1];
    };
    snapshot.sampleCount=durations.size();
    snapshot.firstCallbackUs=state.recent.empty()?0:state.recent.front().timeUs;
    snapshot.lastCallbackUs=state.recent.empty()?0:state.recent.back().timeUs;
    snapshot.load=budget>0?elapsed/budget:0.;
    snapshot.meanUs=durations.empty()?0.:elapsed/double(durations.size());
    snapshot.budgetUs=durations.empty()?0.:budget/double(durations.size());
    snapshot.p50Us=quantile(.50);
    snapshot.p95Us=quantile(.95);
    snapshot.p99Us=quantile(.99);
    snapshot.maxUs=durations.empty()?0:durations.back();
}

std::uint64_t CommandService::resetDspTelemetry()
{
    pollDspTelemetry();
    auto& state=dspTelemetry_;
    const auto generation=state.snapshot.generation+1;
    const auto now=engine::AudioEngine::transportMicroseconds();
    state.cutoffUs=now;
    state.recent.clear();
    state.baseCallback=state.previousCallback=engine_.deviceCallbackStats();
    state.basePool=engine_.dspMonitorSnapshot();
    state.baseDropouts=state.previousDropouts=audioDeviceDropouts();
    state.basePluginLocks=state.previousPluginLocks;
    state.nextPluginPollUs=0;
    state.previousFault=engine_.telemetry().fault;
    state.previousChange=state.basePool.status.change;
    state.previousStop=engine_.requestedStop();
    state.snapshot={};
    state.snapshot.generation=generation;
    state.snapshot.pool=state.basePool;
    state.snapshot.sampledAtUs=now;
    if (state.baseDropouts>=0) state.snapshot.driverDropouts=0;
    if (state.basePluginLocks) state.snapshot.stateLockConflicts=0;
    return generation;
}
}
