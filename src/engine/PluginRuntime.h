#pragma once
#include <opendaw/engine/RenderGraph.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace opendaw::engine
{
// The live render-plan compiler can publish MIDI and routing while one native
// slot is preparing. Only this worker runs regular live instantiation.
class PluginRuntime
{
    struct Load
    {
        model::PluginSlot slot;
        std::shared_ptr<PluginFactory> factory;
        double rate{};
        std::stop_source stop;
        PreparedPlugin result{{},{},true};
        bool started{},retry{};
    };
    using Loads=std::unordered_map<model::ObjectId,std::shared_ptr<Load>>;
public:
    using Snapshot=std::unordered_map<model::ObjectId,PreparedPlugin>;
    ~PluginRuntime(){shutdown();}

    void shutdown()
    {
        cancel();
        worker_.request_stop();
        wake_.notify_all();
        if(worker_.joinable())worker_.join();
        // Load records carry the factory even after a slot has finished. Drop
        // them before the application waits for that host's scanner to stop.
        Loads retired;
        std::vector<std::shared_ptr<Load>> retiredOrder;
        {
            std::lock_guard lock(mutex_);
            retired.swap(loads_);
            retiredOrder.swap(ordered_);
        }
    }

    void cancel()
    {
        std::lock_guard lock(mutex_);
        for(const auto& [id,load]:loads_)load->stop.request_stop();
    }

    void update(const std::shared_ptr<const model::ProjectState>& project,const std::shared_ptr<PluginFactory>& factory,
        double rate,std::uint64_t session,const std::vector<model::ObjectId>& retries)
    {
        Loads next;
        std::vector<std::shared_ptr<Load>> ordered;
        std::lock_guard lock(mutex_);
        for(const auto& slot:project->plugins)
        {
            const bool retry=std::find(retries.begin(),retries.end(),slot.id)!=retries.end();
            auto old=loads_.find(slot.id);
            if(session_==session && old!=loads_.end() && matches(*old->second,slot,factory,rate)
                && !(retry && !old->second->result.pending &&
                    (!old->second->result.processor || old->second->result.processor->runtimeUnavailable())))
            {
                next.emplace(slot.id,old->second);
                ordered.push_back(old->second);
                continue;
            }
            auto entry=std::make_shared<Load>();
            entry->slot=slot;
            for(auto& parameter:entry->slot.parameters)parameter.automation={};
            entry->factory=factory;entry->rate=rate;entry->retry=retry;
            if(factory)if(auto existing=factory->existingLive(slot,rate))
            {
                entry->result={std::move(existing),{},false};
                entry->started=true;
            }
            ordered.push_back(entry);
            next.emplace(slot.id,std::move(entry));
        }
        for(const auto& [id,entry]:loads_)
        {
            const auto still=next.find(id);
            if(still==next.end() || still->second!=entry)entry->stop.request_stop();
        }
        session_=session;
        loads_.swap(next);
        ordered_.swap(ordered);
        if(!ordered_.empty() && !worker_.joinable())worker_=std::jthread([this](std::stop_token stop){run(stop);});
        wake_.notify_one();
    }

    std::uint64_t version() const noexcept{return version_.load(std::memory_order_acquire);}
    Snapshot snapshot(std::uint64_t& version)
    {
        std::lock_guard lock(mutex_);
        Snapshot result;
        for(const auto& [id,load]:loads_)result.emplace(id,load->result);
        version=this->version();
        return result;
    }

private:
    static bool matches(const Load& entry,const model::PluginSlot& slot,const std::shared_ptr<PluginFactory>& factory,double rate)
    {
        const auto& old=entry.slot;
        return !entry.stop.stop_requested() && entry.factory==factory && entry.rate==rate &&
            old.channel==slot.channel && old.description==slot.description && old.classId==slot.classId &&
            old.inputs==slot.inputs && old.outputs==slot.outputs && old.state==slot.state &&
            (!entry.result.processor || !entry.result.processor->needsReconfiguration());
    }

    void run(std::stop_token stop)
    {
        for(;;)
        {
            std::shared_ptr<Load> load;
            {
                std::unique_lock lock(mutex_);
                wake_.wait(lock,[&]{
                    return stop.stop_requested() || std::any_of(ordered_.begin(),ordered_.end(),
                        [](const auto& entry){return !entry->started && !entry->stop.stop_requested();});
                });
                if(stop.stop_requested())return;
                const auto next=std::find_if(ordered_.begin(),ordered_.end(),
                    [](const auto& entry){return !entry->started && !entry->stop.stop_requested();});
                load=*next;
                load->started=true;
            }

            const auto& slot=load->slot;
            PreparedPlugin result;
            diagnostics::Operation operation("project_restore");
            operation.phase("PLUGIN_SLOT_PREPARING","slot="+std::to_string(slot.id));
            try
            {
                if(load->factory)
                {
                    if(load->retry)result.processor=load->factory->retryLive(slot,load->rate,result.error,load->stop.get_token());
                    else result.processor=load->factory->create(slot,load->rate,result.error,load->stop.get_token());
                }
                else result.error="VST3 host unavailable";
            }
            catch(const std::exception& e){result.error=e.what();}
            catch(...){result.error="Plugin initialization failed";}
            if(!result.processor && result.error.empty())result.error="Plugin initialization failed";
            const auto current=load->stop.get_token();
            if(current.stop_requested())continue;
            operation.phase(result.processor?"PLUGIN_RESTORED":"PLUGIN_RESTORE_FAILED",
                slot.description.name+" [slot="+std::to_string(slot.id)+"] "+result.error);
            {
                std::lock_guard lock(mutex_);
                if(current.stop_requested())continue;
                load->result=std::move(result);
                version_.fetch_add(1,std::memory_order_release);
            }
        }
    }

    std::mutex mutex_;
    std::condition_variable wake_;
    Loads loads_;
    std::vector<std::shared_ptr<Load>> ordered_;
    std::uint64_t session_{};
    std::atomic<std::uint64_t> version_{};
    std::jthread worker_;
};
}
