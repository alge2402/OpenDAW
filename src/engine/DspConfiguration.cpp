#include <opendaw/engine/DspConfiguration.h>
#include <opendaw/engine/CpuTopology.h>
#include <opendaw/engine/DspWorkerPool.h>
#include <algorithm>

namespace opendaw::engine
{
unsigned dspWorkerLimit(const CpuTopology& cpu, bool offline) noexcept
{
    auto logical = cpu.processLogical;
#ifdef _WIN32
    // Win32 threads can inherit their creator's group. Stay within a single
    // eligible group unless the host explicitly distributes the pool.
    if (cpu.processGroups > 1)
    {
        unsigned smallestGroup = logical;
        for (const auto& core : cpu.processCores)
        {
            unsigned inGroup = 0;
            for (const auto& peer : cpu.processCores)
                if (peer.group == core.group)
                    inGroup += static_cast<unsigned>(peer.logicalProcessors.size());
            smallestGroup = std::min(smallestGroup, inGroup);
        }
        logical = smallestGroup;
    }
#endif
    const auto reserve = offline ? 1u : 2u;
    return std::min(DspWorkerPool::maxWorkers, logical > reserve ? logical - reserve : 0u);
}

DspModeConfig validateDspMode(DspModeConfig config, const CpuTopology& cpu, bool offline) noexcept
{
    if (config.mode != DspMode::manual && config.mode != DspMode::automatic)
        config.mode = DspMode::serial;
    const auto limit = dspWorkerLimit(cpu, offline);
    config.manualWorkers = limit ? std::clamp(config.manualWorkers, 1u, limit) : 0u;
    return config;
}

unsigned selectDspWorkers(DspModeConfig config, DspCategories enabled, const CpuTopology& cpu,
                          DspWorkload work, double rate, unsigned frames, bool offline) noexcept
{
    config = validateDspMode(config, cpu, offline);
    if (config.mode == DspMode::serial)
        return 0;
    if (config.mode == DspMode::manual)
        return config.manualWorkers;
    const auto cheap = enabled.audioTracks ? work.audioTracks : 0u;
    const auto internal = (enabled.sampler ? work.sampler : 0u) + (enabled.soundFont ? work.soundFont : 0u);
    const auto native = enabled.vst3Instruments ? work.vst3Instruments : 0u;
    const auto effects = enabled.vst3Effects ? work.vst3Effects : 0u;
    const auto width = std::max(cheap + internal + native, effects);
    if (width < 2 || !(rate > 0) || (!offline && frames / rate < .001))
        return 0;
    // Favor coarse work. For a small number of cheap sources, dispatching
    // each 64-frame quantum costs more than rendering on the coordinator.
    const auto weight = cheap + 4 * internal + 8 * (native + effects);
    if (weight < (offline ? 8u : 16u) || work.nodes < (offline ? 6u : 12u))
        return 0;
    auto physical = cpu.physicalKnown && !cpu.processCores.empty()
        ? static_cast<unsigned>(cpu.processCores.size()) : (cpu.processLogical + 1) / 2;
    const auto groups = std::max(1u, cpu.processGroups);
    physical /= groups;
    const auto reserve = offline ? 1u : 2u;
    const auto physicalLimit = physical > reserve ? physical - reserve : 0u;
    auto useful = weight >= 32 && frames / rate >= .004 ? 4u : 2u;
    if (offline)
    {
        // Resident test sources lost throughput as wakeups increased.
        // Leave wider offline pools for multiple heavy native jobs.
        const auto nativeWidth = std::max(native, effects);
        useful = nativeWidth >= 2 ? std::max(4u, nativeWidth) : internal ? 4u : 0u;
    }
    return std::min({dspWorkerLimit(cpu, offline), physicalLimit, useful, width});
}
}
