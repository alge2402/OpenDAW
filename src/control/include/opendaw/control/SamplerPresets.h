#pragma once
#include <opendaw/control/InstrumentPresets.h>
namespace opendaw::control
{
inline constexpr std::size_t maxSavedSamplerPresets=512;
struct SamplerPreset {std::uint32_t schemaVersion{1};std::string id,name,savedUtc;model::SamplerSettings settings;};
struct SavedSamplerPreset {std::string id,name;Result result;std::size_t missingFiles{};};
struct ListSamplerPresets {};
struct SaveSamplerPreset {model::ObjectId trackId{};std::string name;};
struct LoadSamplerPreset {std::string presetId;model::ObjectId trackId{};};
struct RenameSamplerPreset {std::string presetId,name,expectedName;};
struct DeleteSamplerPreset {std::string presetId,expectedName;};
using SamplerPresetCommand=std::variant<ListSamplerPresets,SaveSamplerPreset,LoadSamplerPreset,RenameSamplerPreset,DeleteSamplerPreset>;
struct SamplerPresetStatus {std::uint64_t operationId{},startedMs{},finishedMs{};PluginOperationState state{PluginOperationState::idle};Result result;std::string phase,message,presetId;model::ObjectId trackId{};};
struct SamplerPresetBinding {std::string id,name;bool dirty{true};};
std::filesystem::path defaultSamplerPresetDirectory();
// All store methods perform bounded disk I/O and belong on a worker.
class SamplerPresetStore final
{
public:
 explicit SamplerPresetStore(std::filesystem::path root):root_(std::move(root)){}
 const std::filesystem::path& directory() const noexcept{return root_;}
 Result save(SamplerPreset&,std::stop_token={});
 Result read(const std::string&,SamplerPreset&) const;
 std::vector<SavedSamplerPreset> list(std::stop_token={}) const;
 Result rename(const RenameSamplerPreset&,std::stop_token={});
 Result remove(const DeleteSamplerPreset&,std::stop_token={});
private:
 Result write(const SamplerPreset&,bool replace,std::stop_token);
 std::filesystem::path root_;
};
class SamplerPresetWorker final
{
public:
 struct Job {std::uint64_t id{};SamplerPresetCommand command;SamplerPreset preset;};
 struct Completion {Job job;Result result;std::vector<SavedSamplerPreset> entries;};
 explicit SamplerPresetWorker(std::filesystem::path);
 ~SamplerPresetWorker();
 bool submit(Job);
 std::optional<Completion> take();
 const std::filesystem::path& directory() const noexcept{return store_.directory();}
private:
 void run(std::stop_token);
 SamplerPresetStore store_;std::mutex mutex_;std::condition_variable_any ready_;
 std::optional<Job> pending_;std::optional<Completion> completion_;bool running_{};
 std::jthread thread_;
};
}
