#pragma once
#include <opendaw/model/ProjectState.h>
#include <opendaw/control/Result.h>
#include <opendaw/control/PluginProgress.h>
#include <opendaw/control/RemoteEditor.h>
#include <variant>
#include <span>
#include <optional>
#include <memory>
#include <functional>
namespace opendaw::control
{
struct LoadPlugin {model::ObjectId channel{},effect{};bool instrument{};model::PluginDescription description;std::string classId;};
struct RemovePlugin {model::ObjectId slot{};bool keepMetadata{};};
struct RelinkPlugin {model::ObjectId slot{};model::PluginDescription description;};
struct EnablePlugin {model::ObjectId slot{};bool enabled{true};};
struct SetPluginState {model::ObjectId slot{};std::vector<std::uint8_t> bytes;};
struct SetPluginParameter {model::ObjectId slot{};std::string parameter,name;double value{};};
struct PluginParameterValue {std::string id,name;double value{};};
// Restore preset base values without deleting existing automation curves.
struct SetPluginParameterValues {model::ObjectId slot{};std::vector<PluginParameterValue> values;};
struct SetPluginCurve {model::ObjectId slot{};std::string parameter;bool enabled{true},visible{true};std::vector<model::AutomationPoint> points;};
struct SetPluginSegmentCurve {model::ObjectId slot{};std::string parameter;model::ObjectId first{},last{};model::AutomationCurveType type{};double amount{1};};
using PluginEdit=std::variant<LoadPlugin,RemovePlugin,RelinkPlugin,EnablePlugin,SetPluginState,SetPluginParameter,SetPluginCurve,SetPluginSegmentCurve,SetPluginParameterValues>;
struct PluginTransaction {std::vector<PluginEdit> edits;};
enum class PluginActionKind {scan,cancel,rescan,editor,capture,favourite,beginWrite,updateWrite,endWrite,skipAutomatic,stopIsolated};
struct PluginAction {PluginActionKind kind{};model::ObjectId slot{};std::vector<std::string> paths;std::string parameter;double value{};};
struct InstrumentPluginIdentity;
struct PluginEntry {model::PluginDescription description;std::string status;bool favourite{};bool metadataValidated{},processValidated{};std::string fileSignature,lastScanUtc;std::string reportId,lastFailureUtc;std::uint32_t failureCount{};bool skipAutomatic{};std::string classId,version;bool operator==(const PluginEntry&) const=default;};
struct PluginParameterInfo {std::string id,name;double value{};bool automatable{};bool discrete{};std::optional<double> defaultValue;int steps{};};
struct PluginStatus {model::ObjectId slot{};std::string message;bool loaded{},missing{};int latency{};std::uint64_t skipped{},droppedMidi{};std::string mode{"native"};std::uint32_t processId{};std::string hostState;};
struct Vst3Program {int index{};std::string name;};
struct Vst3InstrumentView
{
    std::uint64_t instance{};
    std::vector<Vst3Program> programs;
    int currentProgram{-1};
    std::size_t parameterCount{};
    bool editor{}, truncated{};
};
struct Vst3PresetChange
{
    model::ObjectId slot{};
    std::uint64_t instance{};
    std::optional<int> program;
    std::string classId;
    std::span<const std::uint8_t> file;
};
struct Vst3PresetResult
{
    bool stateChanged{}, programConfirmed{};
    std::uint32_t stateCrc{};
};
using Vst3PresetCommit = std::function<Result(const std::vector<std::uint8_t>& before,
    const std::vector<std::uint8_t>& after, const std::vector<PluginParameterValue>& values)>;
struct PluginWritePoint {double tick{},value{};};
struct PluginWriteResult {model::ObjectId slot{};std::string parameter;std::uint64_t revision{};std::vector<PluginWritePoint> points;bool cancelled{},overflow{};};
// All methods are control-thread only. Implementations keep runtime internals out of the Core.
class PluginController
{
public:
    virtual ~PluginController()=default;
    virtual std::vector<PluginEntry> catalog() const=0; // Bounded implementation, paged by CommandService.
    virtual std::shared_ptr<const std::vector<PluginEntry>> catalogSnapshot() const{return {};}
    virtual std::uint64_t catalogGeneration() const noexcept{return generation();}
    virtual std::uint64_t generation() const noexcept=0;
    virtual std::string scanStatus() const=0;
    virtual PluginScanProgress scanProgress() const{return {};}
    virtual std::shared_ptr<const PluginLoadProgressSnapshot> loadProgress() const{return {};}
    virtual void loadRequested(model::ObjectId,const std::string&,std::uint64_t) {}
    virtual void slotsChanged(const model::ProjectState&) {}
    virtual void resetProjectSlots() {}
    virtual void closeProjectEditors() {} // Control/message thread, before releasing a project session.
    virtual void editorQueued(model::ObjectId,bool) {}
    virtual Result requestRemoteEditor(model::ObjectId,const std::string&,const std::string&){return {Error::pluginUnavailable};}
    virtual Result requestRemoteEditorAuthorized(model::ObjectId slot,const std::string& request,const std::string& peer,const std::string&,const std::string&,EditorRequester={}){return requestRemoteEditor(slot,request,peer);}
    virtual std::vector<EditorStatus> activeRemoteEditors() const{return {};}
    virtual EditorStatus remoteEditorStatus(const std::string&) const{return {};}
    virtual std::shared_ptr<const EditorFrame> remoteEditorFrame(const std::string&) const{return {};}
    virtual Result remoteEditorInput(const std::string&,const std::string&,const EditorInput&){return {Error::pluginUnavailable};}
    virtual void closeRemoteEditor(const std::string&) {}
    virtual void dismissRemoteEditor(const std::string& request){closeRemoteEditor(request);}

    virtual Result action(const PluginAction&,std::uint64_t revision)=0;
    virtual std::vector<PluginStatus> statuses() const=0;
    virtual std::optional<std::uint64_t> dspStateLockConflicts() const{return std::nullopt;}
    virtual std::size_t parameterCount(model::ObjectId) const=0;
    virtual std::vector<PluginParameterInfo> parameters(model::ObjectId,std::size_t offset=0,std::size_t limit=model::maxPluginParameters) const=0;
    virtual std::optional<PluginParameterInfo> parameterInfo(model::ObjectId,const std::string&) const=0;
    virtual int parameterIndex(model::ObjectId slot,const std::string& id) const
    {int index=0;for(std::size_t at=0;at<parameterCount(slot);at+=128)for(const auto& p:parameters(slot,at,128)){if(p.id==id)return index;++index;}return -1;}
    virtual Result capture(model::ObjectId,std::vector<std::uint8_t>&)=0;
    // Snapshot for library/Undo preparation: do not promote the runtime's
    // model-state reuse fingerprint until the caller commits a project change.
    virtual Result capturePresetState(model::ObjectId,std::vector<std::uint8_t>&){return {Error::pluginUnavailable};}
    virtual Result instrumentIdentity(model::ObjectId,InstrumentPluginIdentity&){return {Error::pluginUnavailable};}
    virtual std::uint64_t vst3Instance(model::ObjectId) const {return 0;}
    virtual Result inspectVst3(model::ObjectId,Vst3InstrumentView&) {return {Error::pluginUnavailable};}
    virtual Result changeVst3Preset(const Vst3PresetChange&,Vst3PresetResult&,const Vst3PresetCommit&)
    {return {Error::pluginUnavailable};}
    virtual void reservePresetSlot(const model::PluginSlot&,std::uint64_t) {}
    virtual void releasePresetSlot(model::ObjectId) {}
    virtual std::vector<PluginWriteResult> pollWrites()=0;
};
Result applyPluginTransaction(model::ProjectState&,const PluginTransaction&);
std::string pluginStateSizeMessage(std::size_t bytes);
Result describePluginStateFailure(const model::ProjectState&,const model::PluginSlot&,Result);
Result countPluginStateBytes(const model::ProjectState&,const model::PluginSlot&,std::size_t size,std::size_t& total);
void removeOrphanPlugins(model::ProjectState&);
}
