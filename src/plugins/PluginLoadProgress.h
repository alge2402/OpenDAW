#pragma once
#include <opendaw/AtomicSharedPtr.h>
#include <opendaw/control/PluginProgress.h>
#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <span>
#include <mutex>
namespace opendaw::plugins
{
// Projection of existing host lifecycle phases. No jobs, timers, plugin calls,
// filesystem operations or audio callbacks run under this snapshot mutex.
class LoadProgress
{
    using State=control::PluginOperationState;
    struct Record{control::PluginLoadProgress value;bool worker{},cancel{};};
    mutable std::mutex mutex_;std::map<model::ObjectId,Record> records_;
    opendaw::AtomicSharedPtr<const control::PluginLoadProgressSnapshot> snapshot_{std::make_shared<const control::PluginLoadProgressSnapshot>()};
    void publish() noexcept
    try
    {auto next=std::make_shared<control::PluginLoadProgressSnapshot>();next->reserve(records_.size());for(const auto& [id,r]:records_)next->push_back(r.value);snapshot_.store(std::move(next));} catch(...) {}
    void cancelled(Record& r)
    {r.value.state=State::cancelled;r.value.phase="LOAD_CANCELLED";r.value.finishedMs=control::pluginProgressClock();}
public:
    auto snapshot() const{return snapshot_.load();}
    void queued(model::ObjectId slot,const std::string& name,std::uint64_t revision) noexcept
    try
    {
        std::lock_guard lock(mutex_);
        if(records_.size()>=4096 && !records_.contains(slot))std::erase_if(records_,[](const auto& item){return !item.second.worker && !item.second.value.nativeCallActive;});
        auto& r=records_[slot];
        if((r.worker || r.value.nativeCallActive) && r.value.revision==revision)return;
        r={};r.value.slot=slot;r.value.name=name;r.value.revision=revision;
        r.value.operationId="queued-"+std::to_string(slot)+"-"+std::to_string(revision);r.value.startedMs=control::pluginProgressClock();r.value.state=State::running;r.value.phase="INSTANCE_REQUESTED";publish();
    } catch(...) {}
    void begin(model::ObjectId slot,const std::string& name,const std::string& id) noexcept
    try
    {
        std::lock_guard lock(mutex_);auto& r=records_[slot];const auto revision=r.value.revision;const auto started=r.value.phase=="INSTANCE_REQUESTED"?r.value.startedMs:control::pluginProgressClock();
        r={};r.worker=true;r.value.slot=slot;r.value.name=name;r.value.operationId=id;r.value.revision=revision;r.value.startedMs=started;r.value.state=State::running;r.value.phase="INSTANCE_REQUESTED";publish();
    } catch(...) {}
    void reused(model::ObjectId slot) noexcept
    try
    {std::lock_guard lock(mutex_);auto i=records_.find(slot);if(i!=records_.end() && i->second.value.phase=="INSTANCE_REQUESTED"){i->second.value.phase="GRAPH_HANDOFF";publish();}} catch(...) {}
    void phase(model::ObjectId slot,const std::string& id,const std::string& phase) noexcept
    try
    {std::lock_guard lock(mutex_);auto i=records_.find(slot);if(i==records_.end() || i->second.value.operationId!=id)return;auto& r=i->second;if(r.value.state==State::failed || r.value.state==State::cancelled)return;r.value.phase=phase;publish();} catch(...) {}
    void native(model::ObjectId slot,const std::string& id,bool active) noexcept
    try
    {std::lock_guard lock(mutex_);auto i=records_.find(slot);if(i==records_.end() || i->second.value.operationId!=id)return;auto& r=i->second;r.value.nativeCallActive=active;if(!active && r.cancel && !r.worker && r.value.state!=State::failed)cancelled(r);publish();} catch(...) {}
    void fail(model::ObjectId slot,const std::string& id,const std::string& message,const std::string& report) noexcept
    try
    {std::lock_guard lock(mutex_);auto i=records_.find(slot);if(i==records_.end() || i->second.value.operationId!=id)return;auto& p=i->second.value;p.state=State::failed;p.message=message;p.reportId=report;p.finishedMs=control::pluginProgressClock();publish();} catch(...) {}
    void workerEnded(model::ObjectId slot,const std::string& id,bool stop) noexcept
    try
    {std::lock_guard lock(mutex_);auto i=records_.find(slot);if(i==records_.end() || i->second.value.operationId!=id)return;auto& r=i->second;r.worker=false;r.cancel|=stop;if(r.cancel && r.value.state!=State::failed){r.value.state=State::cancelling;if(!r.value.nativeCallActive)cancelled(r);}publish();} catch(...) {}
    void model(const model::ProjectState& project) noexcept{model(std::span<const model::PluginSlot>(project.plugins));}
    void model(std::span<const model::PluginSlot> slots) noexcept
    try
    {
        std::lock_guard lock(mutex_);bool changed=false;
        for(auto& [id,r]:records_)if(r.value.state==State::running && std::none_of(slots.begin(),slots.end(),[&](const auto& s){return s.id==id && s.enabled;}))
        {r.cancel=true;r.value.state=State::cancelling;if(!r.worker && !r.value.nativeCallActive)cancelled(r);changed=true;}
        if(changed)publish();
    } catch(...) {}
    void published(std::uint64_t revision,bool building,const std::string& error,const std::vector<model::ObjectId>& ready) noexcept
    try
    {
        if(building)return;std::lock_guard lock(mutex_);bool changed=false;
        // A no-op relink can publish an already prepared instance without
        // asking the factory to create it. The published graph confirms reuse.
        for(auto& [id,r]:records_)if(r.value.state==State::running &&
            (r.value.phase=="GRAPH_HANDOFF" || (r.value.phase=="INSTANCE_REQUESTED" && !r.worker && !r.value.nativeCallActive)) &&
            revision>=r.value.revision && std::find(ready.begin(),ready.end(),id)!=ready.end())
        {r.value.state=error.empty()?State::completed:State::failed;r.value.message=error;r.value.phase=error.empty()?"GRAPH_PUBLISHED":"GRAPH_FAILED";r.value.finishedMs=control::pluginProgressClock();changed=true;}
        if(changed)publish();
    } catch(...) {}
    void editor(model::ObjectId slot,const std::string& phase,State state) noexcept
    try
    {
        std::lock_guard lock(mutex_);auto i=records_.find(slot);if(i==records_.end())return;auto& p=i->second.value;
        const bool starting=state==State::running && p.editorState!=State::running;p.editorPhase=phase;p.editorState=state;if(starting){p.editorStartedMs=control::pluginProgressClock();p.editorFinishedMs=0;}else if(state!=State::running)p.editorFinishedMs=control::pluginProgressClock();publish();
    } catch(...) {}
};
}
