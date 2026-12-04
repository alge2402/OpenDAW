#pragma once
#include "../src/bridge/ClusterProjectStore.h"
// A deterministic controller tests routing, scopes and state transactions.
// Actual VST3/DSP is covered separately by the desktop native fixture.
class C38PluginController:public PluginController
{
public:
    CommandService& commands;std::vector<PluginEntry> entries;
    explicit C38PluginController(CommandService& c,const std::filesystem::path& root):commands(c)
    {
        PluginEntry instrument;instrument.description={"vst3:c38:instrument","QA Instrument","OpenDAW",fixtures::utf8(root/"owner-instrument.vst3"),"Synth",101,true,0,2};instrument.classId="11111111111111111111111111111111";instrument.version="1.2.3";instrument.status="OK";instrument.metadataValidated=instrument.processValidated=true;
        auto effect=instrument;effect.description={"vst3:c38:effect","QA Effect","OpenDAW",fixtures::utf8(root/"owner-effect.vst3"),"Effect",102,false,2,2};effect.classId="22222222222222222222222222222222";entries={instrument,effect};
    }
    std::vector<PluginEntry> catalog() const override{return entries;}
    std::uint64_t generation() const noexcept override{return 1;}
    std::string scanStatus() const override{return "QA model controller";}
    Result action(const PluginAction&,std::uint64_t) override{return {};}
    std::vector<PluginStatus> statuses() const override
    {std::vector<PluginStatus> result;for(const auto& p:commands.clusterProject()->plugins)result.push_back({p.id,"Model controller",true,false});return result;}
    std::size_t parameterCount(ObjectId) const override{return 1;}
    std::vector<PluginParameterInfo> parameters(ObjectId slot,std::size_t offset,std::size_t limit) const override
    {
        if(offset || !limit)return {};double value=.5;for(const auto& s:commands.clusterProject()->plugins)if(s.id==slot)for(const auto& p:s.parameters)if(p.id=="gain")value=p.value;
        return {{"gain","Gain",value,true,false}};
    }
    std::optional<PluginParameterInfo> parameterInfo(ObjectId slot,const std::string& parameter) const override
    {return parameter=="gain"?std::optional(parameters(slot,0,1).front()):std::nullopt;}
    Result capture(ObjectId slot,std::vector<std::uint8_t>& bytes) override
    {bytes={0xc3,0x38,std::uint8_t(std::lround(parameters(slot,0,1).front().value*255))};return {};}
    std::vector<PluginWriteResult> pollWrites() override{return {};}
};
inline void c38PluginModelCase(Pair& p)
{
    C38PluginController backend(p.worker,p.root);p.worker.setPluginController(&backend);
    struct Reset {CommandService& c;~Reset(){c.setPluginController(nullptr);}} reset{p.worker};
    const auto midi=run(p.worker,AddTrack{TrackKind::midi,"Remote native instrument target"});
    auto& controller=p.ms.hostResources();check(controller.refresh(p.workerId,"plugins").isEmpty(),"Request worker plugin catalogue");
    p.wait([&]{return !bool(controller.catalog(p.workerId,"plugins")["busy"]);},"Receive worker plugin metadata",10000);
    const auto catalog=controller.catalog(p.workerId,"plugins")["rows"];
    check(catalog.size()==2 && catalog[0]["version"].toString()=="1.2.3" && !catalog[0].hasProperty("path"),"Catalogue includes real scanned version/class and excludes binary paths");
    const auto send=[&](Json action,bool success=true)
    {
        check(controller.refresh(p.workerId,"tracks").isEmpty(),"Refresh exact owner generation/revision");
        p.wait([&]{return !bool(controller.catalog(p.workerId,"tracks")["busy"]);},"Resource command scope",10000);
        const auto request=controller.command(p.workerId,action);check(request.isNotEmpty(),"Queue plugin action with exact owner scope");
        p.wait([&]{return controller.operation(request)["state"].toString()!="pending";},"Owner plugin response",10000);
        const auto result=controller.operation(request);
        if(result["state"].toString()!=(success?"assigned":"failed"))std::cerr<<action["op"].toString()<<": "<<encode(result)<<'\n';
        check(result["state"].toString()==(success?"assigned":"failed"),"Owner validates every plugin operation");return result;
    };
    const auto add=[&](int i,ObjectId channel)
    {return send(object({{"op","pluginAdd"},{"channel",id(channel)},{"key",catalog[i]["key"]},{"classId",catalog[i]["classId"]},{"path","untrusted-foreign-binary.vst3"}}));};
    const auto synth=value(add(0,midi)["slot"]),fx=value(add(1,0)["slot"]);
    check(p.worker.clusterProject()->plugins.size()==2 && p.master.clusterProject()->plugins.empty() && p.worker.clusterProject()->master.effects.front().id==fx,"Native instances and true master insert belong exclusively to selected worker");
    check(p.worker.clusterProject()->plugins.front().description.path==backend.entries.front().description.path,"Controller-supplied binary paths have no authority");
    (void)send(object({{"op","pluginParameter"},{"slot",id(fx)},{"parameter","gain"},{"value",.37}}));
    (void)send(object({{"op","pluginAutomationPut"},{"slot",id(fx)},{"parameter","gain"},{"tick","0"},{"value",.25}}));
    (void)send(object({{"op","pluginAutomationPut"},{"slot",id(fx)},{"parameter","gain"},{"tick","960"},{"value",.9}}));
    (void)send(object({{"op","pluginBypass"},{"slot",id(fx)},{"enabled",false}}));
    const auto find=[&](ObjectId id)->PluginSlot{for(const auto& slot:p.worker.clusterProject()->plugins)if(slot.id==id)return slot;throw std::runtime_error("Exact worker slot missing");};
    check(!find(fx).enabled && find(fx).parameters.front().automation.points.size()==2,"Remote bypass and parameter automation affect actual target slot");
    const auto points=find(fx).parameters.front().automation.points;
    const auto preset=send(object({{"op","pluginPresetSave"},{"slot",id(fx)},{"name","Worker state"}}))["preset"];
    (void)send(object({{"op","pluginParameter"},{"slot",id(fx)},{"parameter","gain"},{"value",.81}}));
    (void)send(object({{"op","pluginPresetLoad"},{"slot",id(fx)},{"preset",preset}}));
    check(find(fx).parameters.front().value==.37 && find(fx).parameters.front().automation.points==points && !find(fx).state.empty(),"Loading state restores base values without deleting automation or stable point IDs");
    const auto parameterType="parameter:"+id(fx).toString()+":gain";check(controller.refresh(p.workerId,parameterType).isEmpty(),"Request actual parameter feedback");
    p.wait([&]{return !bool(controller.catalog(p.workerId,parameterType)["busy"]);},"Owner parameter feedback",10000);
    check(std::abs(double(controller.catalog(p.workerId,parameterType)["rows"][0]["value"])-.37)<1e-9,"Feedback reports owner value rather than an optimistic controller value");
    const ProjectIdentity identity{ProjectType::singleHost,juce::Uuid().toString().toStdString(),juce::Uuid().toString().toStdString()};
    auto saved=captureCheckpoint(p.worker.clusterProject(),p.workerId,identity,p.worker.snapshot().revision,p.root/"plugins-checkpoint");
    p.wait([&]{return saved->done.load();},"Capture native slot state and automation",10000);check(saved->error.isEmpty(),"Plugin checkpoint capture");
    auto restored=verifyCheckpoint(saved->checkpoint,identity,p.root/"plugins-restore",true);
    p.wait([&]{return restored->done.load();},"Read centrally stored owner checkpoint",10000);
    check(restored->error.isEmpty() && restored->project->plugins==p.worker.clusterProject()->plugins && restored->project->master.effects==p.worker.clusterProject()->master.effects,"Central checkpoint retains exact owner plugin/class/state/automation/master association");
    (void)send(object({{"op","pluginAdd"},{"channel",id(midi)},{"key",catalog[0]["key"]},{"classId","FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF"}}),false);
    (void)send(object({{"op","pluginParameter"},{"slot",id(fx)},{"parameter","missing"},{"value",.5}}),false);
    (void)send(object({{"op","pluginRemove"},{"slot",id(synth)}}));(void)send(object({{"op","pluginRemove"},{"slot",id(fx)}}));
    check(p.worker.clusterProject()->plugins.empty() && p.worker.clusterProject()->master.effects.empty() && p.master.snapshot().master.volume==1,"Remote removals do not remove or modify local master state");
}
