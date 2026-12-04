#pragma once
#include <opendaw/control/PluginCommands.h>
#include <filesystem>
#include <thread>
#include <mutex>
#include <condition_variable>

namespace opendaw::control
{
inline constexpr std::size_t maxSavedInstrumentPresets=512;
struct InstrumentPluginIdentity {std::string classId,version;};
struct InstrumentPreset
{
    std::uint32_t schemaVersion{1};
    std::string id,name,library,savedUtc;
    model::PluginDescription plugin;
    InstrumentPluginIdentity identity;
    std::uint32_t stateCrc{};
    std::size_t stateBytes{};
    std::vector<std::uint8_t> state;
};
struct SavedInstrumentPreset
{
    InstrumentPreset preset; // State omitted from list/status snapshots.
    Result result;
    std::string message;
    bool available{};
};
struct ListSavedInstrumentPresets {};
struct SaveInstrumentPreset {model::ObjectId slotId{};std::string name,library;};
struct LoadInstrumentPreset {std::string presetId;model::ObjectId trackId{};};
// expectedName prevents a stale confirmation from renaming/deleting another revision.
struct RenameInstrumentPreset {std::string presetId,name,expectedName;};
struct DeleteInstrumentPreset {std::string presetId,expectedName;};
struct CancelInstrumentPreset {std::uint64_t operationId{};};
using InstrumentPresetCommand=std::variant<ListSavedInstrumentPresets,SaveInstrumentPreset,LoadInstrumentPreset,RenameInstrumentPreset,DeleteInstrumentPreset,CancelInstrumentPreset>;
struct InstrumentPresetStatus
{
    std::uint64_t operationId{},startedMs{},finishedMs{};
    PluginOperationState state{PluginOperationState::idle};
    Result result;
    std::string phase,message,presetId,reportId;
    model::ObjectId trackId{},slotId{};
    bool nativeCallActive{};
};
bool validInstrumentPresetId(const std::string&) noexcept;
bool validVst3ClassId(const std::string&) noexcept;
std::filesystem::path defaultInstrumentPresetDirectory();

// JUCE-free, bounded local store. These methods perform I/O: worker threads only.
class InstrumentPresetStore final
{
public:
    explicit InstrumentPresetStore(std::filesystem::path root):root_(std::move(root)){}
    const std::filesystem::path& directory() const noexcept{return root_;}
    Result save(InstrumentPreset&,std::stop_token={});
    Result read(const std::string&,InstrumentPreset&) const;
    std::vector<SavedInstrumentPreset> list(std::stop_token={}) const;
    Result rename(const RenameInstrumentPreset&,std::stop_token={});
    Result remove(const DeleteInstrumentPreset&,std::stop_token={});
private:
    Result write(const InstrumentPreset&,bool replace,std::stop_token);
    std::filesystem::path root_;
};

// A single serialized disk worker; never invokes plugins or CommandService.
class InstrumentPresetWorker final
{
public:
    struct Job {std::uint64_t id{};InstrumentPresetCommand command;InstrumentPreset preset;};
    struct Completion {Job job;Result result;std::vector<SavedInstrumentPreset> entries;bool cancelled{};};
    explicit InstrumentPresetWorker(std::filesystem::path);
    ~InstrumentPresetWorker();
    bool submit(Job);
    void cancel();
    std::optional<Completion> take();
    const std::filesystem::path& directory() const noexcept{return store_.directory();}
private:
    void run(std::stop_token);
    InstrumentPresetStore store_;
    std::mutex mutex_;
    std::condition_variable_any ready_;
    std::optional<Job> pending_;
    std::optional<Completion> completion_;
    std::stop_source cancellation_;
    bool running_{};
    std::jthread thread_;
};
}
