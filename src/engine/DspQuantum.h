#pragma once

#include <opendaw/engine/DspScheduler.h>

namespace opendaw::engine
{
inline constexpr std::size_t dspSubmixQuantumFrames = 4 * dspQuantumFrames;

inline std::size_t dspQuantumCapacity(const DspExecutionPlan& plan) noexcept
{
    return plan.residentSubmixes.size() >= 2 ? dspSubmixQuantumFrames : dspQuantumFrames;
}
}
