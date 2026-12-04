#include <opendaw/engine/DjEffects.h>
#include <opendaw/engine/SpscRing.h>
#include <opendaw/AtomicSharedPtr.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <set>
#include <thread>
namespace opendaw::engine
{
struct DjEffects::Impl
{
    struct Controls
    {
        std::array<std::string,maxControls> ids;
        std::array<int,maxControls> indices{};
        std::array<std::atomic<double>,maxControls> values{};
        std::atomic<unsigned> count{};std::atomic<bool> bypassed{},ready{},fault{};
        std::shared_ptr<PluginProcessor> processor;std::vector<DjEffectParameter> descriptors;
    };
    struct Request {DjEffectSlot slot;std::shared_ptr<Controls> controls;};
    struct Slot {RenderPlugin render;std::shared_ptr<Controls> controls;};
    struct Graph
    {
        double rate{};std::uint64_t serial{};int latency{};
        std::array<std::vector<Slot>,2> decks;std::array<StereoDelay,2> compensation;
    };
    mutable std::mutex control;std::array<std::vector<Request>,2> requests;
    std::shared_ptr<PluginFactory> factory;double rate{48000};std::stop_source cancel;
    std::atomic<std::uint64_t> serial{1},prepared{},applied{},failed{};
    std::atomic<unsigned> requestedSlots{},activeSlots{};std::atomic<int> latency{};
    std::atomic<bool> stopped{},audioFault{};
    std::string error;std::jthread worker;
    std::atomic<Graph*> pending{};SpscRing<Graph*,8> retired;
    Graph* current{}; // Callback consumer only, destroyed after device detach.
    std::array<std::array<float,2>,2> last{},tail{};std::array<unsigned,2> transition{};

    static DjEffectSlot snapshot(const Request& request,bool binary)
    {
        const auto& source=request.slot;DjEffectSlot result;result.id=source.id;result.kind=source.kind;result.bypassed=request.controls->bypassed.load();
        result.plugin.id=source.plugin.id;result.plugin.channel=source.plugin.channel;result.plugin.instrument=source.plugin.instrument;result.plugin.enabled=source.plugin.enabled;
        result.plugin.description=source.plugin.description;result.plugin.inputs=source.plugin.inputs;result.plugin.outputs=source.plugin.outputs;result.plugin.classId=source.plugin.classId;result.plugin.stateCrc=source.plugin.stateCrc;
        if(binary)result.plugin.state=source.plugin.state;
        if(request.controls->ready.load(std::memory_order_acquire))
        {const auto count=request.controls->count.load(std::memory_order_acquire);for(unsigned n=0;n<count;++n)result.plugin.parameters.push_back({request.controls->ids[n],request.controls->ids[n],request.controls->values[n].load(),{}});}
        else result.plugin.parameters=source.plugin.parameters;
        return result;
    }
    void rebuild() // control held, replace every control block to avoid cross-graph index races.
    {
        cancel.request_stop();
        for(auto& deck:requests)for(auto& request:deck){auto slot=snapshot(request,true);auto controls=std::make_shared<Controls>();controls->bypassed=slot.bypassed;request={std::move(slot),std::move(controls)};}
        unsigned count=0;for(const auto& deck:requests)count+=unsigned(deck.size());requestedSlots=count;
        error.clear();++serial;
    }
    void run(std::stop_token stop)
    {
        std::uint64_t previous=0;
        while(!stop.stop_requested())
        {
            Graph* dead=nullptr;while(retired.pop(dead))delete dead;
            const auto wanted=serial.load(std::memory_order_acquire);
            if(previous==wanted){std::this_thread::sleep_for(std::chrono::milliseconds(5));continue;}previous=wanted;
            std::array<std::vector<Request>,2> source;std::shared_ptr<PluginFactory> host;double sampleRate{};std::stop_source job;
            {std::lock_guard lock(control);if(wanted!=serial.load())continue;source=requests;host=factory;sampleRate=rate;cancel=job;}
            std::stop_callback shutdown(stop,[job]()mutable{job.request_stop();});
            try
            {
                auto graph=std::make_unique<Graph>();graph->rate=sampleRate;graph->serial=wanted;std::array<int,2> latency{};
                for(unsigned deck=0;deck<2;++deck)for(auto& request:source[deck])
                {
                    if(job.stop_requested())throw std::runtime_error("FX preparation cancelled");
                    errorForWorker_.clear();auto processor=request.slot.kind==DjEffectKind::vst3?(host?host->createIndependentEffect(request.slot.plugin,sampleRate,errorForWorker_,job.get_token()):nullptr):makeDjEffect(request.slot.kind,sampleRate);
                    if(!processor)throw std::runtime_error(errorForWorker_.empty()?"Effect could not be prepared":errorForWorker_);
                    const int delay=processor->latency();if(delay<0 || delay>int(maxLatency) || latency[deck]+delay>int(maxLatency))throw std::runtime_error("DJ effect latency exceeds 8192 frames");
                    latency[deck]+=delay;auto& controls=*request.controls;controls.processor=processor;controls.descriptors=processor->effectParameters(0,128);
                    auto parameters=request.slot.plugin.parameters;
                    if(parameters.empty() && request.slot.kind!=DjEffectKind::vst3)for(const auto& p:controls.descriptors)parameters.push_back({p.id,p.name,p.value,{}});
                    unsigned count=0;for(const auto& p:parameters){const auto index=processor->parameterIndex(p.id);if(index<0)throw std::runtime_error("Stored effect parameter no longer exists");controls.ids[count]=p.id;controls.indices[count]=index;controls.values[count]=p.value;++count;}
                    controls.count.store(count,std::memory_order_release);controls.ready.store(true,std::memory_order_release);
                    Slot slot;slot.controls=request.controls;slot.render.id=request.slot.id;slot.render.processor=std::move(processor);slot.render.dry.prepare(std::size_t(delay));slot.render.wet=controls.bypassed.load()?0:1;
                    graph->decks[deck].push_back(std::move(slot));
                }
                graph->latency=std::max(latency[0],latency[1]);for(unsigned deck=0;deck<2;++deck)graph->compensation[deck].prepare(std::size_t(graph->latency-latency[deck]));
                std::unique_ptr<Graph> obsolete;
                {std::lock_guard lock(control);if(wanted!=serial.load() || job.stop_requested())continue;obsolete.reset(pending.exchange(graph.release(),std::memory_order_acq_rel));error.clear();prepared.store(wanted,std::memory_order_release);}
            }
            catch(const std::exception& e){std::lock_guard lock(control);if(wanted==serial.load() && !job.stop_requested()){error=e.what();failed=wanted;}}
            catch(...){std::lock_guard lock(control);if(wanted==serial.load()){error="Effect preparation failed";failed=wanted;}}
        }
    }
    std::string errorForWorker_; // One worker only; never exposed or read by callback.
};
DjEffects::DjEffects():impl_(std::make_unique<Impl>()){impl_->worker=std::jthread([this](std::stop_token stop){impl_->run(stop);});}
DjEffects::~DjEffects(){shutdown();}
void DjEffects::shutdown()
{
    if(impl_->stopped.exchange(true))return;impl_->worker.request_stop();{std::lock_guard lock(impl_->control);impl_->cancel.request_stop();}
    if(impl_->worker.joinable())impl_->worker.join();delete impl_->pending.exchange(nullptr);delete impl_->current;impl_->current=nullptr;
    Impl::Graph* dead=nullptr;while(impl_->retired.pop(dead))delete dead;
    std::array<std::vector<Impl::Request>,2> released;std::shared_ptr<PluginFactory> factory;
    {std::lock_guard lock(impl_->control);released.swap(impl_->requests);factory=std::move(impl_->factory);}
    released={};factory.reset(); // Native destruction can dispatch; never hold our control lock.
}
void DjEffects::prepare(double rate)
{if(impl_->stopped.load() || !std::isfinite(rate) || rate<1 || rate>384000)return;std::lock_guard lock(impl_->control);if(impl_->rate!=rate){impl_->rate=rate;impl_->rebuild();}}
void DjEffects::setFactory(std::shared_ptr<PluginFactory> factory)
{if(impl_->stopped.load())return;std::lock_guard lock(impl_->control);if(impl_->factory!=factory){impl_->factory=std::move(factory);impl_->rebuild();}}
bool DjEffects::replace(unsigned deck,std::vector<DjEffectSlot> slots)
{
    if(deck>=2 || slots.size()>maxSlots || impl_->stopped.load())return false;std::set<std::uint64_t> ids;
    for(const auto& slot:slots)
    {
        if(!slot.id || !ids.insert(slot.id).second || slot.kind<DjEffectKind::filter || slot.kind>DjEffectKind::vst3 || slot.plugin.parameters.size()>maxControls || slot.plugin.state.size()>maxStateBytes)return false;
        if(!slot.plugin.state.empty() && slot.plugin.stateCrc!=model::pluginStateCrc(slot.plugin.state))return false;
        if(slot.kind==DjEffectKind::vst3 && (slot.plugin.instrument || slot.plugin.description.instrument || !model::validPluginDescription(slot.plugin.description) || slot.plugin.inputs<1 || slot.plugin.inputs>2 || slot.plugin.outputs<1 || slot.plugin.outputs>2))return false;
        std::set<std::string> parameters;for(const auto& p:slot.plugin.parameters)if(p.id.empty() || p.id.size()>128 || !parameters.insert(p.id).second || !std::isfinite(p.value) || p.value<0 || p.value>1)return false;
    }
    std::lock_guard lock(impl_->control);
    std::vector<Impl::Request> next;for(auto& slot:slots){auto controls=std::make_shared<Impl::Controls>();controls->bypassed=slot.bypassed;next.push_back({std::move(slot),std::move(controls)});}impl_->requests[deck]=std::move(next);impl_->rebuild();return true;
}
bool DjEffects::setParameter(unsigned deck,std::uint64_t id,const std::string& parameter,double value)
{
    if(deck>=2 || !std::isfinite(value) || value<0 || value>1 || parameter.empty() || parameter.size()>128)return false;
    std::lock_guard lock(impl_->control);if(impl_->prepared.load()!=impl_->serial.load())return false;
    for(auto& request:impl_->requests[deck])if(request.slot.id==id)
    {
        auto& controls=*request.controls;if(!controls.ready.load())return false;const auto count=controls.count.load();
        for(unsigned n=0;n<count;++n)if(controls.ids[n]==parameter){controls.values[n]=value;return true;}
        if(count>=maxControls)return false;const auto index=controls.processor->parameterIndex(parameter);if(index<0)return false;
        controls.ids[count]=parameter;controls.indices[count]=index;controls.values[count]=value;controls.count.store(count+1,std::memory_order_release);return true;
    }
    return false;
}
bool DjEffects::setBypassed(unsigned deck,std::uint64_t id,bool bypassed)
{if(deck>=2)return false;std::lock_guard lock(impl_->control);for(auto& request:impl_->requests[deck])if(request.slot.id==id){request.controls->bypassed=bypassed;return true;}return false;}
bool DjEffects::ready() const noexcept{return (!impl_->requestedSlots.load() && !impl_->activeSlots.load()) || impl_->prepared.load(std::memory_order_acquire)==impl_->serial.load(std::memory_order_acquire);}
bool DjEffects::blockReady() const noexcept{return (!impl_->requestedSlots.load() && !impl_->activeSlots.load()) || impl_->applied.load(std::memory_order_acquire)==impl_->serial.load(std::memory_order_acquire);}
DjEffectsStatus DjEffects::status() const
{
    DjEffectsStatus result;std::lock_guard lock(impl_->control);result.revision=impl_->serial.load();result.preparedRevision=impl_->prepared.load();result.appliedRevision=impl_->applied.load();
    result.preparing=impl_->requestedSlots.load() && result.revision!=result.preparedRevision && impl_->failed.load()!=result.revision;result.waitingForDevice=result.preparedRevision==result.revision && result.appliedRevision!=result.revision;
    result.error=impl_->error;result.fault=impl_->audioFault.load();result.latency=impl_->latency.load();
    for(unsigned deck=0;deck<2;++deck)for(const auto& request:impl_->requests[deck])
    {
        DjEffectInfo info;info.slot=Impl::snapshot(request,false);info.available=request.controls->ready.load();
        if(info.available){info.latency=request.controls->processor->latency();info.parameters=request.controls->descriptors;for(auto& p:info.parameters){const auto count=request.controls->count.load();for(unsigned n=0;n<count;++n)if(request.controls->ids[n]==p.id)p.value=request.controls->values[n].load();}}
        result.decks[deck].push_back(std::move(info));
    }
    return result;
}
bool DjEffects::captureStates(std::array<std::vector<DjEffectSlot>,2>& output,std::string& error)
{
    std::array<std::vector<Impl::Request>,2> requests;std::uint64_t revision{};
    {std::lock_guard lock(impl_->control);revision=impl_->serial.load();if(impl_->requests[0].empty() && impl_->requests[1].empty()){output={};error.clear();return true;}if(impl_->prepared.load()!=revision && impl_->failed.load()!=revision){error="Effects are not prepared";return false;}requests=impl_->requests;}
    std::array<std::vector<DjEffectSlot>,2> captured;std::size_t bytes=0;
    for(unsigned deck=0;deck<2;++deck)for(const auto& request:requests[deck])
    {
        auto slot=Impl::snapshot(request,true);if(request.controls->ready.load() && request.controls->processor && !request.controls->processor->captureEffectState(slot.plugin.state,error))return false;
        slot.plugin.stateCrc=model::pluginStateCrc(slot.plugin.state);bytes+=slot.plugin.state.size();if(bytes>maxSessionStateBytes){error="DJ effect state exceeds 8 MiB";return false;}captured[deck].push_back(std::move(slot));
    }
    if(revision!=impl_->serial.load()){error="Effects changed during state capture";return false;}output=std::move(captured);error.clear();return true;
}
void DjEffects::beginBlock(double rate) noexcept
{
    if(impl_->current && !impl_->retired.canPush())return;auto* next=impl_->pending.exchange(nullptr,std::memory_order_acq_rel);if(!next)return;
    auto* old=impl_->current;impl_->current=next;impl_->tail=impl_->last;impl_->transition={256,256};impl_->audioFault=false;
    impl_->activeSlots=unsigned(next->decks[0].size()+next->decks[1].size());
    impl_->latency=next->latency;impl_->applied.store(next->serial,std::memory_order_release);if(old)impl_->retired.push(old);
}
void DjEffects::process(unsigned deck,float& left,float& right,const PluginContext& context) noexcept
{
    if(deck>=2)return;auto* graph=impl_->current;
    if(graph && graph->rate==context.sampleRate)
    {
        for(auto& slot:graph->decks[deck])
        {
            const auto& controls=*slot.controls;const unsigned count=controls.count.load(std::memory_order_acquire);slot.render.controlCount=count;
            for(unsigned n=0;n<count;++n)slot.render.controlParameters[n]={controls.indices[n],controls.values[n].load(std::memory_order_relaxed)};
            const bool healthy=slot.render.processor->exportHealthy();if(!healthy)impl_->audioFault=true;
            slot.render.controlEnabled=controls.bypassed.load(std::memory_order_relaxed) || !healthy?0:1;slot.render.process(left,right,context);
        }
        const auto compensated=graph->compensation[deck].process(left,right);left=compensated[0];right=compensated[1];
    }
    if(impl_->transition[deck]){const float old=float(impl_->transition[deck]--)/256;left=left*(1-old)+impl_->tail[deck][0]*old;right=right*(1-old)+impl_->tail[deck][1]*old;}
    impl_->last[deck]={left,right};
}
}
