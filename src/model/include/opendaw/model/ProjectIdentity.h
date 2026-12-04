#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace opendaw::model
{
enum class ProjectType { singleHost, cluster };
struct ProjectIdentity
{
    ProjectType type{ProjectType::singleHost};
    std::string songId, songGeneration, coordinator;
    std::vector<std::string> participants; // Public device identities, never trust grants.
    bool operator==(const ProjectIdentity&) const = default;
};
struct ClusterCheckpoint
{
    std::string nodeId,sha256,data,assets;
    std::uint64_t localRevision{};
    bool operator==(const ClusterCheckpoint&) const = default;
};
inline constexpr std::size_t maxClusterCheckpointBytes=8*1024*1024,maxClusterCheckpointTotal=14*1024*1024;
inline bool projectUuid(const std::string& s)
{return s.size()==32 && s.find_first_not_of("0123456789abcdef")==s.npos;}
inline bool validProjectIdentity(const ProjectIdentity& p)
{
    if(p==ProjectIdentity{})return true;
    if(!projectUuid(p.songId) || !projectUuid(p.songGeneration))return false;
    if(p.type==ProjectType::singleHost)return p.coordinator.empty() && p.participants.empty();
    if(p.type!=ProjectType::cluster || !projectUuid(p.coordinator) || p.participants.empty() || p.participants.size()>17)return false;
    auto nodes=p.participants;std::sort(nodes.begin(),nodes.end());
    return std::all_of(nodes.begin(),nodes.end(),projectUuid) && std::adjacent_find(nodes.begin(),nodes.end())==nodes.end()
        && std::find(nodes.begin(),nodes.end(),p.coordinator)!=nodes.end();
}
inline std::string projectFileName(ProjectType type,std::string stem="MeinSong")
{
    if(stem.ends_with(".opendaw"))stem.resize(stem.size()-8);
    if(type==ProjectType::cluster && !stem.ends_with("-Cluster"))stem+="-Cluster";
    return stem+=".opendaw";
}
}
