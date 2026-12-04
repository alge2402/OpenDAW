#pragma once
#include <opendaw/model/ProjectState.h>
#include <variant>
namespace opendaw::control
{
struct CreatePattern {std::string name;model::Tick lengthTicks{3840};model::ObjectId groupId{};};
struct RenamePattern {model::ObjectId patternId;std::string name;};
struct DeletePattern {model::ObjectId patternId;bool deleteInstances{false};};
struct CopyPattern {model::ObjectId patternId;std::string name;};
struct ConfigurePattern {model::ObjectId patternId;model::Tick lengthTicks,stepTicks;};
struct AddPatternLane {model::ObjectId patternId,trackId;};
struct RemovePatternLane {model::ObjectId patternId,trackId;};
struct PlacePattern {model::ObjectId patternId,trackId;model::MusicalPosition position;model::Tick lengthTicks{};};
struct MovePatternInstance {model::ObjectId instanceId,targetTrackId;model::MusicalPosition position;};
struct CopyPatternInstance {model::ObjectId instanceId,targetTrackId;model::MusicalPosition position;bool independent{false};};
struct ResizePatternInstance {model::ObjectId instanceId;model::Tick lengthTicks;};
struct MakePatternIndependent {model::ObjectId instanceId;};
struct LinkPatternInstance {model::ObjectId instanceId,patternId;};
struct DeletePatternInstance {model::ObjectId instanceId;};
struct StepEdit {std::uint32_t index{};bool enabled{true};int velocity{100},pitch{60},channel{1};};
struct SetPatternSteps {model::ObjectId patternId,trackId;std::vector<StepEdit> steps;};
struct CreateGroup {std::string name;};
struct RenameGroup {model::ObjectId groupId;std::string name;};
struct DeleteGroup {model::ObjectId groupId;};
struct AddSoundSlot {model::ObjectId groupId,trackId;std::string name;int pitch{60},channel{1};};
struct EditSoundSlot {model::ObjectId groupId,slotId;std::string name;int pitch{60},channel{1};};
struct DeleteSoundSlot {model::ObjectId groupId,slotId;};
struct CreatePatternSound {model::ObjectId patternId{},groupId{};std::string name;int pitch{60},channel{1};};
struct SetPatternLaneSound {model::ObjectId patternId,trackId;int pitch{60},channel{1};};
using PatternEdit=std::variant<CreatePattern,RenamePattern,DeletePattern,CopyPattern,ConfigurePattern,AddPatternLane,RemovePatternLane,PlacePattern,MovePatternInstance,CopyPatternInstance,ResizePatternInstance,MakePatternIndependent,LinkPatternInstance,DeletePatternInstance,SetPatternSteps,CreateGroup,RenameGroup,DeleteGroup,AddSoundSlot,EditSoundSlot,DeleteSoundSlot,CreatePatternSound,SetPatternLaneSound>;
// One bounded, atomic transaction and one Undo step. Existing executeBatch stays ordered.
struct PatternTransaction {std::vector<PatternEdit> edits;};
struct PatternSummary {model::ObjectId id;std::string name;model::Tick lengthTicks,stepTicks;model::ObjectId groupId;std::size_t laneCount,instanceCount;};
struct PatternLaneSummary {model::ObjectId trackId,sequenceId;std::size_t notes,events;int stepPitch{60},stepChannel{1};};
struct GroupSummary {model::ObjectId id;std::string name;std::size_t slotCount;};
}
