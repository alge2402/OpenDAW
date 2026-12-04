#pragma once
#include <opendaw/control/Result.h>
#include <opendaw/model/ProjectState.h>
#include <variant>
namespace opendaw::control
{
// Channel ID 0 denotes the singleton master, never a removable track.
struct SetAutomationMode {model::ObjectId channel;model::AutomationMode mode;};
struct SetAutomationLane {model::ObjectId channel;model::AutomationTarget target;bool enabled,visible;};
struct AddAutomationPoint {model::ObjectId channel;model::AutomationTarget target;model::Tick tick;double value;std::optional<model::AutomationCurveType> curveType;double curveAmount{1};};
struct SetAutomationSegmentCurve {model::ObjectId channel;model::AutomationTarget target;model::ObjectId first,last;model::AutomationCurveType type;double amount{1};};
struct SetAutomationPointCurve {model::ObjectId channel;model::AutomationTarget target;model::ObjectId point;model::AutomationCurveType type;double amount{1};};
struct EditAutomationPoint {model::ObjectId channel;model::AutomationTarget target;model::ObjectId point;model::Tick tick;double value;};
struct DeleteAutomationPoint {model::ObjectId channel;model::AutomationTarget target;model::ObjectId point;};
struct CopyAutomationPoint {model::ObjectId channel;model::AutomationTarget target;model::ObjectId point;model::Tick tick;};
struct WritePoint {model::Tick tick;double value;std::optional<model::AutomationCurveType> curveType;double curveAmount{1};};
struct ReplaceAutomationRange {model::ObjectId channel;model::AutomationTarget target;model::Tick first,last;std::vector<WritePoint> points;bool restoreAfter{true};};
struct DeleteAutomationRange {model::ObjectId channel;model::AutomationTarget target;model::Tick first,last;};
struct AddChannelEffect {model::ObjectId channel;std::string name,identifier;};
struct EditChannelEffect {model::ObjectId channel,effect;std::string name,identifier;bool bypass;};
struct MoveChannelEffect {model::ObjectId channel,effect;std::size_t index;};
struct DeleteChannelEffect {model::ObjectId channel,effect;};
struct SetChannelColour {model::ObjectId channel;std::uint32_t colour;};
struct SetMixerLayout {model::MixerLayout layout;};
struct SetSubmixParent {model::ObjectId track,group{};};
struct SetSubmixCollapsed {model::ObjectId group;bool collapsed{};};
// Internal typed transactions. No MCP schema or arbitrary remote command dispatch.
struct SetClusterMasterLink {model::ObjectId channel;model::ClusterMasterLink link;};
struct SetClusterPlayback {model::ObjectId channel;model::ClusterPlayback value;};
struct ReplaceClusterMasterState
{
    model::ObjectId channel;model::MixerState mixer;model::AutomationMode mode;
    std::array<model::AutomationCurve,3> automation;
    std::vector<model::ClusterPointIdentity> identities;
    std::optional<model::ClusterPlayback> playback;
    std::optional<std::uint32_t> colour;
    std::optional<std::string> name;
};
struct MoveTrack {model::ObjectId track;std::size_t index{};}; // Index among siblings in their current group.
// IDs in these bounded wire projections index identities (1-based), never local objects.
struct SharedTrack {std::string key,parent;model::Track state;};
struct ReplaceClusterTracks
{
    model::ObjectId channel{};
    std::vector<SharedTrack> tracks;
    std::vector<std::string> identities;
    std::string localNode;
    std::uint64_t sequence{};
    bool contents{};
};
using MixerEdit=std::variant<SetSubmixParent,SetSubmixCollapsed,MoveTrack,SetAutomationMode,SetAutomationLane,AddAutomationPoint,EditAutomationPoint,DeleteAutomationPoint,CopyAutomationPoint,ReplaceAutomationRange,AddChannelEffect,EditChannelEffect,MoveChannelEffect,DeleteChannelEffect,SetChannelColour,SetMixerLayout,SetAutomationSegmentCurve,SetAutomationPointCurve,SetClusterMasterLink,ReplaceClusterMasterState,DeleteAutomationRange,ReplaceClusterTracks,SetClusterPlayback>;
struct MixerTransaction {std::vector<MixerEdit> edits;};
struct BeginAutomationWrite {model::ObjectId channel;model::AutomationTarget target;double value;};
struct UpdateAutomationWrite {std::uint64_t token;double value;};
struct EndAutomationWrite {std::uint64_t token;bool holdUntilCommit{false};};
struct CancelAutomationWrite {};
struct ResetMeterClipping {model::ObjectId channel;};
struct ChannelAutomationInfo
{
    model::ObjectId id{};model::AutomationMode mode{};std::array<bool,3> enabled{},visible{};
    std::array<std::size_t,3> pointCount{};std::size_t effectCount{};std::uint32_t colour{};
};
enum class AutomationWritePhase {idle,recording,finishing,committed,cancelled};
struct AutomationWriteStatus {std::uint64_t token{};AutomationWritePhase phase{};Result result;};
struct ChannelInfoResult {Result result;ChannelAutomationInfo info;std::uint64_t revision{};};
Result applyMixerTransaction(model::ProjectState&,const MixerTransaction&);
}
