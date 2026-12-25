#pragma once

#include <cstddef>
#include <vector>

namespace opendaw::engine
{
struct CpuCore
{
    unsigned group{};
    std::vector<unsigned> logicalProcessors;
    unsigned performanceClass{};
};

struct CpuTopology
{
    unsigned systemLogical{};
    unsigned systemPhysical{};
    unsigned systemGroups{};
    unsigned processLogical{};
    unsigned processGroups{};
    bool affinityKnown{};
    bool physicalKnown{};
    bool smt{};
    bool heterogeneous{};
    std::vector<CpuCore> processCores;
};

// Queries the operating system. Call during setup, never from a DSP callback.
CpuTopology queryCpuTopology();
}
