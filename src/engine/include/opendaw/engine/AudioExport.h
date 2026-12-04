#pragma once
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/AudioExportFormat.h>
#include <filesystem>
#include <functional>
namespace opendaw::engine
{
model::ProjectState clusterProcessingProject(const model::ProjectState&,model::ObjectId,bool preBus);
// Blocking worker operation; never call on message/audio threads. Independent engine and graph.
AudioExportResult exportAudio(const model::ProjectState&,const AudioExportOptions&,PluginFactory*,std::stop_token={},std::function<void(std::uint64_t,std::uint64_t)> progress={},StreamingConfig=defaultStreamingConfig());
}
