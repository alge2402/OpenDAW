#pragma once

#include <cstdint>

namespace opendaw::engine
{
struct CpuTopology;
inline constexpr unsigned offlineDspBlockFrames = 64;

enum class DspMode { serial, automatic, manual };

struct DspCategories
{
    bool audioTracks{true}, sampler{true}, soundFont{true}, vst3Instruments{true}, vst3Effects{true};
    bool operator==(const DspCategories&) const = default;
};

struct DspModeConfig
{
    DspMode mode{DspMode::serial};
    unsigned manualWorkers{4};
    bool operator==(const DspModeConfig&) const = default;
};

struct DspConfiguration
{
    DspModeConfig realtime, offline;
    DspCategories categories;
    bool operator==(const DspConfiguration&) const = default;
};

enum class DspChangeState { applied, pending, awaitingStop, awaitingWorker, poolUnavailable, deadlineMiss, suspended };

struct DspStatus
{
    DspMode requestedMode{DspMode::serial}, appliedMode{DspMode::serial};
    unsigned effectiveWorkers{}, manualLimit{};
    DspChangeState change{DspChangeState::applied};
    std::uint64_t settingsRevision{}, requestedRealtimeRevision{}, activeRealtimeRevision{};
};

struct DspWorkload
{
    unsigned nodes{}, audioTracks{}, sampler{}, soundFont{}, vst3Instruments{}, vst3Effects{};
};

unsigned dspWorkerLimit(const CpuTopology&, bool offline) noexcept;
DspModeConfig validateDspMode(DspModeConfig, const CpuTopology&, bool offline) noexcept;
unsigned selectDspWorkers(DspModeConfig, DspCategories, const CpuTopology&, DspWorkload,
                          double sampleRate, unsigned bufferFrames, bool offline) noexcept;
}
