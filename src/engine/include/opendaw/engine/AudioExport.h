#pragma once
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/engine/AudioExportFormat.h>
#include <filesystem>
#include <functional>
namespace opendaw::engine
{
model::ProjectState clusterProcessingProject(const model::ProjectState&,model::ObjectId,bool preBus);
// Blocking worker operation; never call on message/audio threads. Independent engine and graph.
AudioExportResult exportAudio(const model::ProjectState&,const AudioExportOptions&,PluginFactory*,std::stop_token={},std::function<void(std::uint64_t,std::uint64_t)> progress={},StreamingConfig=defaultStreamingConfig(),std::function<void(unsigned)> dspReady={});
// In-process QA entry point for the same single-file renderer. Production
// callers do not start a DSP pool or persist a worker configuration.
AudioExportResult exportAudioDspTest(const model::ProjectState&, const AudioExportOptions&, PluginFactory*,
                                    unsigned workers, AudioEngine::DspTestSources);
}
