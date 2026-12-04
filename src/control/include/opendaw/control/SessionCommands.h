#pragma once
#include <opendaw/model/ProjectState.h>
#include <filesystem>
#include <variant>
namespace opendaw::control
{
struct LoadSoundFont {std::filesystem::path path;std::string name;};
struct BindSoundFontIdentity {model::ObjectId id{};std::string host,hash;};
struct UnloadSoundFont {model::ObjectId id;bool useFallback{false};};
struct AssignInstrument {model::ObjectId trackId;model::InstrumentState instrument;};
struct SelectPreset {model::ObjectId trackId;int bank,program;};
struct AddSamplerZone {model::ObjectId trackId;model::SamplerZone zone;};
struct UpdateSamplerZone {model::ObjectId trackId;model::SamplerZone zone;};
struct RemoveSamplerZone {model::ObjectId trackId,zoneId;};
struct DuplicateSamplerZone {model::ObjectId trackId,zoneId;};
struct SetSamplerMapping {model::ObjectId trackId;bool drumkit;model::SamplerOverlap overlap;};
struct CreateScene {std::string name;};
struct RenameScene {model::ObjectId sceneId;std::string name;};
struct DuplicateScene {model::ObjectId sceneId;std::string name;};
struct DeleteScene {model::ObjectId sceneId;};
struct AssignSceneSlot {model::ObjectId sceneId,trackId,patternId;};
struct ClearSceneSlot {model::ObjectId slotId;};
struct SetLaunchQuantization {model::LaunchQuantization value;};
// Replace a library's file while retaining its ID and every track/slot assignment.
struct RelinkSoundFont {model::ObjectId id;std::filesystem::path path;};
using SessionEdit=std::variant<BindSoundFontIdentity,LoadSoundFont,UnloadSoundFont,AssignInstrument,SelectPreset,CreateScene,RenameScene,DuplicateScene,DeleteScene,AssignSceneSlot,ClearSceneSlot,SetLaunchQuantization,RelinkSoundFont,AddSamplerZone,UpdateSamplerZone,RemoveSamplerZone,DuplicateSamplerZone,SetSamplerMapping>;
struct SessionTransaction {std::vector<SessionEdit> edits;};
struct LaunchScene {model::ObjectId sceneId;};
struct LaunchSlot {model::ObjectId slotId;};
struct StopSlot {model::ObjectId slotId;};
struct ReturnToArranger {};
struct StopSession {};
struct ReloadSoundFonts {};
struct SceneSummary {model::ObjectId id;std::string name;std::size_t slotCount;};
}
