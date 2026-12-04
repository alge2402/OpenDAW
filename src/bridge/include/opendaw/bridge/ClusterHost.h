#pragma once
#include <opendaw/bridge/ClusterJobs.h>

namespace opendaw::bridge::cluster
{
enum class HostRole { standalone, master, worker };
const char* hostRoleName(HostRole) noexcept;
struct HostSettings
{
    HostRole role{HostRole::standalone};
    std::uint64_t generation{1};
    JobLimits limits;
    int workerAudioOutput{}; // 0 automatic, 1 always local, 2 cluster only.
    int couplingStrategy{1}; // 0 manual, 1 restore known project links, 2 offer new links for confirmation.
};
Json hostSettingsJson(const HostSettings&);
bool parseHostSettings(const Json&, HostSettings&);
// Presentation of authenticated advertisements; never grants trust or execution.
Json computeReadiness(const Json& node,const Json& capabilities);
}
