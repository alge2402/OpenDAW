#pragma once
#include <opendaw/bridge/ClusterJobs.h>
#include <opendaw/bridge/ClusterJobDiagnostic.h>
#include <opendaw/model/ProjectState.h>

namespace opendaw::bridge::cluster
{
// Uses only the existing analyzer/export engines, inside a bounded child process.
JobExecutor audioJobExecutor(std::filesystem::path computeExecutable,JobLimits={});
Json validateAudioJobResult(const Json& spec,const std::filesystem::path& result);
JobRequest renderJobRequest(const std::filesystem::path& project,juce::String worker,Json options,std::function<bool()> permitted={});
juce::String renderCompatibility(const model::ProjectState&);
void computeAudioJob(const std::filesystem::path& jobDirectory);
// Background coordinator only, after immutable staging and before any offer.
// Uses the same decoder and analyzer input limits as the compute process.
Json validateAnalysisInput(const std::filesystem::path&,bool pitch,std::stop_token={});
}
