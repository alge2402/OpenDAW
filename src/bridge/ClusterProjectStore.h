#pragma once
#include <opendaw/bridge/Cluster.h>
#include <opendaw/model/ProjectState.h>
#include <atomic>
#include <memory>
#include <filesystem>
#include <stop_token>

namespace opendaw::bridge::cluster
{
struct CheckpointTask
{
    std::atomic<bool> done{false};
    std::stop_source stop;
    model::ClusterCheckpoint checkpoint;
    std::shared_ptr<model::ProjectState> project;
    juce::String error;
};
std::shared_ptr<CheckpointTask> captureCheckpoint(std::shared_ptr<const model::ProjectState>,const juce::String& node,
    const model::ProjectIdentity&,std::uint64_t localRevision,const std::filesystem::path& scratch);
std::shared_ptr<CheckpointTask> verifyCheckpoint(model::ClusterCheckpoint,const model::ProjectIdentity&,
    const std::filesystem::path& scratch,bool verifyLocalMedia);
Json checkpointJson(const model::ClusterCheckpoint&);
bool parseCheckpoint(const Json&,model::ClusterCheckpoint&);
juce::String checkpointHash(const std::string& data,const std::string& assets);
}
