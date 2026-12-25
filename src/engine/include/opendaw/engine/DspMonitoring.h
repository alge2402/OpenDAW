#pragma once

#include <opendaw/engine/DspConfiguration.h>
#include <opendaw/engine/DspWorkerPool.h>
#include <array>

namespace opendaw::engine
{
struct DspCapabilities
{
    unsigned physicalCores{}, logicalProcessors{}, processorGroups{};
    unsigned availableCores{}, availableProcessors{}, availableGroups{};
    unsigned realtimeWorkerLimit{}, offlineWorkerLimit{};
};

struct DspCallbackSample
{
    std::uint64_t timeUs{}, elapsedUs{}, budgetUs{};
};

struct DspMonitorSnapshot
{
    DspStatus status;
    std::uint64_t poolId{}, deadlineMisses{}, lateNodes{}, droppedNodeFrames{}, mutedFrames{};
    std::uint64_t totalTasks{}, overlappingStarts{}, lostSamples{};
    unsigned peakParallelism{}, workers{};
    DspWaitFailure lastWaitFailure{};
    std::array<DspWorkerStats, DspWorkerPool::maxWorkers> worker;
};
}
