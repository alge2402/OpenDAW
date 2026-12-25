#include <opendaw/engine/CpuTopology.h>
#include <algorithm>
#include <set>
#include <thread>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <cerrno>
#include <fstream>
#include <map>
#include <memory>
#include <sched.h>
#include <string>
#endif

namespace opendaw::engine
{
CpuTopology queryCpuTopology()
{
    CpuTopology topology;
    topology.systemLogical = std::thread::hardware_concurrency();
    topology.processLogical = topology.systemLogical;
#if defined(_WIN32)
    topology.systemGroups = GetActiveProcessorGroupCount();
    topology.systemLogical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    const auto process = GetCurrentProcess();
    USHORT groupCount = static_cast<USHORT>(topology.systemGroups);
    std::vector<USHORT> groups(groupCount);
    const bool haveGroups = groupCount && GetProcessGroupAffinity(process, &groupCount, groups.data());
    if (haveGroups)
        groups.resize(groupCount);
    DWORD_PTR affinity{}, systemMask{};
    const bool haveMask = haveGroups && groupCount == 1 &&
        GetProcessAffinityMask(process, &affinity, &systemMask) && affinity;

    // CPU sets express process-wide selections even on a multi-group system.
    // Resolve these functions at runtime to preserve the SDK's legacy target.
    using CpuSetsFn = BOOL (WINAPI*)(PSYSTEM_CPU_SET_INFORMATION, ULONG, PULONG, HANDLE, ULONG);
    using DefaultsFn = BOOL (WINAPI*)(HANDLE, PULONG, ULONG, PULONG);
    const auto kernel = GetModuleHandleW(L"kernel32.dll");
    const auto cpuSets = reinterpret_cast<CpuSetsFn>(GetProcAddress(kernel, "GetSystemCpuSetInformation"));
    const auto defaults = reinterpret_cast<DefaultsFn>(GetProcAddress(kernel, "GetProcessDefaultCpuSets"));
    ULONG defaultCount{};
    if (defaults)
        defaults(process, nullptr, 0, &defaultCount);
    std::vector<ULONG> selected(defaultCount);
    if (defaultCount && !defaults(process, selected.data(), defaultCount, &defaultCount))
        selected.clear();
    std::set<std::pair<unsigned, unsigned>> excluded, selectedCpus;
    ULONG setBytes{};
    if (cpuSets)
        cpuSets(nullptr, 0, &setBytes, process, 0);
    std::vector<unsigned char> sets(setBytes);
    const bool haveSets = setBytes && cpuSets(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(sets.data()),
                                              setBytes, &setBytes, process, 0);
    if (haveSets)
        for (ULONG offset = 0; offset < setBytes;)
        {
            const auto& set = *reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(sets.data() + offset);
            if (!set.Size || set.Size > setBytes - offset)
                break;
            if (set.Type == CpuSetInformation)
            {
                const auto& cpu = set.CpuSet;
                const auto key = std::pair<unsigned, unsigned>{cpu.Group, cpu.LogicalProcessorIndex};
                if (cpu.Allocated && !cpu.AllocatedToTargetProcess)
                    excluded.insert(key);
                if (std::find(selected.begin(), selected.end(), cpu.Id) != selected.end())
                    selectedCpus.insert(key);
            }
            offset += set.Size;
        }

    DWORD bytes{};
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bytes);
    std::vector<unsigned char> data(bytes);
    if (bytes && GetLogicalProcessorInformationEx(RelationProcessorCore,
            reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(data.data()), &bytes))
    {
        std::set<unsigned> activeGroups, classes;
        unsigned available = 0;
        for (DWORD offset = 0; offset < bytes;)
        {
            const auto& entry = *reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(data.data() + offset);
            if (!entry.Size || entry.Size > bytes - offset)
                break;
            offset += entry.Size;
            if (entry.Relationship != RelationProcessorCore)
                continue;
            ++topology.systemPhysical;
            const auto& core = entry.Processor;
            topology.smt |= (core.Flags & LTP_PC_SMT) != 0;
            classes.insert(core.EfficiencyClass);
            for (WORD i = 0; i < core.GroupCount; ++i)
            {
                const auto& mask = core.GroupMask[i];
                if (haveGroups && std::find(groups.begin(), groups.end(), mask.Group) == groups.end())
                    continue;
                CpuCore result{mask.Group, {}, core.EfficiencyClass};
                for (unsigned bit = 0; bit < sizeof(KAFFINITY) * 8; ++bit)
                {
                    const auto flag = KAFFINITY{1} << bit;
                    const auto key = std::pair<unsigned, unsigned>{mask.Group, bit};
                    if (!(mask.Mask & flag) || (haveMask && !(affinity & flag)) ||
                        excluded.contains(key) || (!selectedCpus.empty() && !selectedCpus.contains(key)))
                        continue;
                    result.logicalProcessors.push_back(bit);
                }
                if (!result.logicalProcessors.empty())
                {
                    available += static_cast<unsigned>(result.logicalProcessors.size());
                    activeGroups.insert(mask.Group);
                    topology.processCores.push_back(std::move(result));
                }
            }
        }
        topology.physicalKnown = topology.systemPhysical != 0;
        topology.heterogeneous = classes.size() > 1;
        topology.affinityKnown = haveMask || (haveGroups && haveSets && !selectedCpus.empty());
        topology.processGroups = static_cast<unsigned>(activeGroups.size());
        if (available)
            topology.processLogical = available;
    }
#elif defined(__linux__)
    topology.systemGroups = 1;
    topology.processGroups = 1;
    std::set<unsigned> allowed;
    for (unsigned capacity = CPU_SETSIZE; capacity <= 1024 * 1024; capacity *= 2)
    {
        const auto freeMask = [](cpu_set_t* mask) noexcept { CPU_FREE(mask); };
        std::unique_ptr<cpu_set_t, decltype(freeMask)> mask(CPU_ALLOC(capacity), freeMask);
        if (!mask)
            break;
        const auto size = CPU_ALLOC_SIZE(capacity);
        CPU_ZERO_S(size, mask.get());
        if (!sched_getaffinity(0, size, mask.get()))
        {
            for (unsigned i = 0; i < capacity; ++i)
                if (CPU_ISSET_S(i, size, mask.get()))
                    allowed.insert(i);
            break;
        }
        if (errno != EINVAL)
            break;
    }
    if (!allowed.empty())
    {
        topology.affinityKnown = true;
        topology.processLogical = static_cast<unsigned>(allowed.size());
    }
    // The online list may be sparse. Read core siblings instead of inferring
    // SMT from the ratio of logical to physical processor counts.
    std::ifstream online("/sys/devices/system/cpu/online");
    std::string ranges;
    std::getline(online, ranges);
    std::vector<unsigned> cpus;
    for (std::size_t start = 0; start < ranges.size();)
    {
        const auto end = ranges.find(',', start);
        const auto part = ranges.substr(start, end - start);
        const auto dash = part.find('-');
        const auto lo = std::stoul(part);
        const auto hi = dash == std::string::npos ? lo : std::stoul(part.substr(dash + 1));
        if (hi < lo || hi >= 1024 * 1024)
            break;
        for (auto cpu = lo; cpu <= hi; ++cpu)
            cpus.push_back(static_cast<unsigned>(cpu));
        start = end == std::string::npos ? ranges.size() : end + 1;
    }
    std::set<std::string> physical;
    std::set<unsigned> classes;
    std::map<std::string, CpuCore> cores;
    bool complete = !cpus.empty(), haveClasses = complete;
    if (!cpus.empty())
        topology.systemLogical = static_cast<unsigned>(cpus.size());
    for (auto cpu : cpus)
    {
        const auto path = "/sys/devices/system/cpu/cpu" + std::to_string(cpu);
        std::string siblings;
        std::ifstream(path + "/topology/thread_siblings_list") >> siblings;
        if (siblings.empty())
        {
            complete = false;
            siblings = std::to_string(cpu);
        }
        physical.insert(siblings);
        topology.smt |= siblings.find_first_of(",-") != std::string::npos;
        unsigned capacity{};
        if (std::ifstream(path + "/cpu_capacity") >> capacity)
            classes.insert(capacity);
        else
            haveClasses = false;
        if (!topology.affinityKnown || allowed.contains(cpu))
        {
            auto& core = cores[siblings];
            core.logicalProcessors.push_back(cpu);
            core.performanceClass = capacity;
        }
    }
    topology.physicalKnown = complete;
    topology.systemPhysical = complete ? static_cast<unsigned>(physical.size()) : 0;
    topology.heterogeneous = haveClasses && classes.size() > 1;
    for (auto& [key, core] : cores)
    {
        if (!haveClasses)
            core.performanceClass = 0;
        topology.processCores.push_back(std::move(core));
    }
#endif
    return topology;
}
}
