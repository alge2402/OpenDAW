#pragma once
#include <opendaw/control/Result.h>
#include <opendaw/instruments/Sf2Writer.h>
#include <optional>
#include <functional>
#include <variant>
namespace opendaw::engine{class AudioEngine;}
namespace opendaw::control
{
struct SfSetMetadata{std::string name,author,description;};
struct SfPutInstrument{model::ObjectId id{};std::string name;};
struct SfDeleteInstrument{model::ObjectId id{};bool removePresetReferences{};};
struct SfDuplicateInstrument{model::ObjectId id{};std::string name;};
struct SfPutPreset{instruments::Sf2Preset preset;}; // ID 0 creates a preset.
struct SfDeletePreset{model::ObjectId id{};};
struct SfDuplicatePreset{model::ObjectId id{};std::string name;int bank{},program{};};
struct SfPutZone{model::ObjectId instrument{};instruments::Sf2Zone zone;}; // Zone ID 0 creates.
struct SfDeleteZone{model::ObjectId instrument{},zone{};};
struct SfDuplicateZone{model::ObjectId instrument{},zone{};};
struct SfMoveZone{model::ObjectId instrument{},zone{};std::size_t index{};};
struct SfRenameSample{model::ObjectId id{};std::string name;};
struct SfDeleteSample{model::ObjectId id{};};
struct SfPurgeSamples{};
using SoundFontEdit=std::variant<SfSetMetadata,SfPutInstrument,SfDeleteInstrument,SfDuplicateInstrument,SfPutPreset,SfDeletePreset,SfDuplicatePreset,SfPutZone,SfDeleteZone,SfDuplicateZone,SfMoveZone,SfRenameSample,SfDeleteSample,SfPurgeSamples>;
struct SoundFontEditorStatus
{
    std::uint64_t revision{},job{};
    bool dirty{},readOnly{},busy{},canUndo{},canRedo{},previewReady{},previewMidi{};
    unsigned progress{};
    std::vector<std::string> warnings;
    std::string operation;
    instruments::Sf2Status lastError;
    std::filesystem::path file,inspectedFile;
    std::uint64_t lastJob{},previewJob{};
};
// One control owner; disk/decoder/SF2 preparation runs on its cancellable worker.
class SoundFontEditor final
{
public:
    explicit SoundFontEditor(engine::AudioEngine&,std::filesystem::path scratch={});
    ~SoundFontEditor();
    const instruments::Sf2Project& project() const noexcept;
    const std::optional<instruments::Sf2Inspection>& inspection() const noexcept;
    SoundFontEditorStatus status() const;
    Result edit(const SoundFontEdit&,std::optional<std::uint64_t> expected={});
    using ProjectGuard=std::function<bool(const instruments::Sf2Project&)>;
    Result undo(std::optional<std::uint64_t> expected={},const ProjectGuard& validate={});
    Result redo(std::optional<std::uint64_t> expected={},const ProjectGuard& validate={});
    // Owner-thread guard for a prepared read/import result, before replacing UI data.
    bool setJobCommitGuard(std::uint64_t job,ProjectGuard);
    Result newProject(const std::string&,bool discard=false,std::optional<std::uint64_t> expected={});
    Result importSample(const std::filesystem::path&,model::ObjectId instrument=0,std::optional<std::uint64_t> expected={});
    Result importSamples(std::vector<std::filesystem::path>,model::ObjectId instrument=0,
        std::optional<std::uint64_t> expected={},std::optional<int> firstNote={});
    Result openProject(const std::filesystem::path&,bool discard=false,std::optional<std::uint64_t> expected={});
    Result saveProject(const std::filesystem::path&,bool replace=false,std::optional<std::uint64_t> expected={});
    Result exportSf2(const std::filesystem::path&,bool replace=false,std::optional<std::uint64_t> expected={});
    Result importFontCopy(const std::filesystem::path&,bool discard=false,std::optional<std::uint64_t> expected={});
    Result inspect(const std::filesystem::path&,std::optional<std::uint64_t> expected={});
    Result returnToEditing(std::optional<std::uint64_t> expected={});
    Result preparePreview(model::ObjectId preset,std::optional<std::uint64_t> expected={});
    bool previewMidi(int status,int first,int second) noexcept;
    bool captureMidi(bool) noexcept;
    void stopPreview() noexcept;
    void closePreview();
    void cancel();
    bool poll();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
