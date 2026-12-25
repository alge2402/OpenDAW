#pragma once

#include <opendaw/engine/AudioEngine.h>

namespace opendaw::control
{
struct DspDiagnosticEvent
{
    std::uint64_t timeUs{}, count{};
    const char* code{};
};

struct DspTelemetry
{
    std::uint64_t generation{}, sampledAtUs{}, firstCallbackUs{}, lastCallbackUs{};
    std::size_t sampleCount{};
    double load{}, meanUs{}, budgetUs{};
    std::uint64_t p50Us{}, p95Us{}, p99Us{}, maxUs{};
    std::uint64_t callbacks{}, callbackMisses{}, missingSamples{};
    std::uint64_t workerMisses{}, lateNodes{}, discardedFrames{}, mutedFrames{}, tasks{}, parallelStarts{};
    std::optional<std::uint64_t> driverDropouts, stateLockConflicts;
    engine::DspMonitorSnapshot pool;
    std::array<double, engine::DspWorkerPool::maxWorkers> workerLoad{};
    std::array<DspDiagnosticEvent,64> events{};
    std::size_t nextEvent{}, eventCount{};
};

struct DspTelemetryState
{
    DspTelemetry snapshot;
    bool monitor{}, capturing{}, initialized{};
    std::uint64_t clientUntilUs{}, cutoffUs{}, nextPluginPollUs{};
    engine::DeviceCallbackStats baseCallback, previousCallback;
    engine::DspMonitorSnapshot basePool;
    int baseDropouts{-1}, previousDropouts{-1};
    std::optional<std::uint64_t> basePluginLocks, previousPluginLocks;
    engine::RenderFault previousFault{};
    engine::DspChangeState previousChange{engine::DspChangeState::applied};
    std::uint64_t previousStop{};
    std::vector<engine::DspCallbackSample> batch, recent;
    std::vector<std::uint64_t> durations;
};
}
