#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <opendaw/plugins/Vst3Host.h>
#include <opendaw/plugins/ParameterDomain.h>
#include <opendaw/plugins/StereoPairBuffer.h>
#include <opendaw/engine/DjEffects.h>
#include <opendaw/engine/SpscRing.h>
#include "PluginScanner.h"
#include "PluginDescription.h"
#include "PluginPreparation.h"
#include "Vst3Identity.h"
#include "PluginPreflight.h"
#include "ScanMetrics.h"
#include "EditorDiagnostics.h"
#include "NativeEditorService.h"
#include "PluginLoadProgress.h"
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <condition_variable>
#include <cmath>
#include <map>
#include <limits>
#include <mutex>
#include <optional>
#include <bit>
#include <set>
#include <unordered_map>

namespace opendaw::plugins
{
namespace
{
thread_local bool renderingPlugin=false;
std::atomic<std::uint64_t> nextInstance{1};
class Node;
thread_local Node* currentNode=nullptr;
struct Gesture {int index{};double value{};unsigned phase{};std::uint64_t revision{};};
struct WriteRecord {int index{};double tick{},value{};unsigned phase{};std::uint64_t revision{};};
class Node final:public engine::PluginProcessor,private juce::AudioProcessorListener
{
public:
    Node(model::PluginSlot s,double rate,std::unique_ptr<juce::AudioPluginInstance> p,int blockSize,const std::function<void(const char*)>& progress,bool nonRealtime=false):reservation(p->getParameters().size()),operationId(diagnostics::Operation::currentId()),slot(std::move(s)),sampleRate(rate),plugin(std::move(p))
    {
        diagnostics::GuiOperation guiPreparation("NATIVE_PREPARATION_BEGIN",0,operationId,true);
        diagnostics::Operation preparation("plugin_load",operationId);std::string previousPhase;
        plugin->setNonRealtime(nonRealtime);
        auto prepared=preparePlugin(*plugin,slot,rate,&playHead,[&](const char* phase)
        {
            if(!previousPhase.empty())guiPreparation.phase("NATIVE_"+previousPhase+"_OK");
            progress(phase);previousPhase=phase;guiPreparation.phase("NATIVE_"+previousPhase+"_BEGIN");preparation.phase(phase);
        });
        guiPreparation.phase("NATIVE_"+previousPhase+"_OK");guiPreparation.phase("HOST_PARAMETER_CACHE_BEGIN");
        info.reserve(prepared.parameters.size());for(auto& p:prepared.parameters)info.push_back({std::move(p.id),std::move(p.name),p.value,p.automatable,p.discrete,p.defaultValue,p.steps});
        std::vector<PreparedPlugin::Parameter>{}.swap(prepared.parameters);
        count=info.size();values=std::make_unique<std::atomic<float>[]>(count);dirty=std::make_unique<std::atomic<unsigned>[]>(count);userValues=std::make_unique<std::atomic<float>[]>(count);
        baseValues=std::make_unique<std::atomic<float>[]>(count);
        desired=std::move(prepared.desired);pendingFlags.resize(count);activeFlags.resize(count);
        pendingIndices.reserve(count);activeIndices.reserve(count);indices.reserve(count);
        nativeIndices=std::move(prepared.nativeIndices);hostIndices=std::move(prepared.hostIndices);
        for(std::size_t i=0;i<count;++i)
        {
            baseValues[i].store(static_cast<float>(info[i].value));values[i].store(desired[i]);userValues[i].store(desired[i]);dirty[i].store(0);indices.emplace(info[i].id,static_cast<int>(i));
        }
        pairProcessing=prepared.pairProcessing;blockProcessing=!pairProcessing && blockSize==32;adapterLatency=pairProcessing?2:blockProcessing?32:0;
        diagnostics::record("plugin_load","DSP_QUANTUM","frames="+std::to_string(pairProcessing?2:blockProcessing?32:1)+" adapter_latency="+std::to_string(adapterLatency));
        programCount=prepared.programs;initialProgram=prepared.initialProgram;latency_=prepared.latency+adapterLatency;reportedLatency.store(latency_);if(latency_>65536)throw std::runtime_error("Plugin und Blockadapter überschreiten das Latenzbudget");
        midiBuffer.ensureSize(256*1024+8192*16);scratch.resize(model::maxMidiPayload+2);plugin->addListener(this);guiPreparation.phase("PLUGIN_PREPARED_OK");
    }
    ~Node() override{diagnostics::GuiOperation guiOperation("NATIVE_RELEASE_RESOURCES_BEGIN",0,operationId,true);diagnostics::Operation operation("plugin_load",operationId);operation.phase("RELEASE_RESOURCES_BEGIN");plugin->removeListener(this);plugin->setPlayHead(nullptr);plugin->releaseResources();guiOperation.phase("NATIVE_RELEASE_RESOURCES_OK");operation.phase("PLUGIN_DESTROY_BEGIN");guiOperation.phase("NATIVE_PLUGIN_DESTROY_BEGIN");plugin.reset();guiOperation.phase("NATIVE_PLUGIN_DESTROY_OK");operation.phase("PLUGIN_RELEASED");}
    NativeInstrumentIdentity identity;
    int parameterIndex(const std::string& id) const override{const auto i=indices.find(id);return i==indices.end()?-1:i->second;}
    std::vector<engine::DjEffectParameter> effectParameters(std::size_t offset,std::size_t limit) const override
    {
        std::vector<engine::DjEffectParameter> result;if(offset>info.size() || limit>128)return result;
        for(auto n=offset;n<std::min(info.size(),offset+limit);++n){const auto& p=info[n];result.push_back({p.id,p.name,values[n].load(),p.defaultValue,p.discrete,p.steps});}return result;
    }
    bool captureEffectState(std::vector<std::uint8_t>& state,std::string& error) override
    {
        JUCE_ASSERT_MESSAGE_THREAD;
        if(!juce::MessageManager::getInstance()->isThisTheMessageThread()){error="Native effect state requires the message thread";return false;}
        std::lock_guard lock(stateMutex);juce::MemoryBlock data;
        try{plugin->getStateInformation(data);}catch(...){error="Effect state capture failed";return false;}
        if(data.getSize()>engine::DjEffects::maxStateBytes){error="Effect state exceeds the size limit";return false;}
        const auto* bytes=static_cast<const std::uint8_t*>(data.getData());if(data.isEmpty())state.clear();else state.assign(bytes,bytes+data.getSize());error.clear();return true;
    }
    bool parameterIsDiscrete(int index) const noexcept override{return index>=0 && static_cast<std::size_t>(index)<info.size() && info[index].discrete;}
    void changed(int index) noexcept{if(!pendingFlags[index]){pendingFlags[index]=1;pendingIndices.push_back(index);}}
    void resetParameters() noexcept override{for(const auto i:activeIndices){desired[i]=baseValues[i].load(std::memory_order_relaxed);activeFlags[i]=0;changed(i);}activeIndices.clear();}
    void resetMidi() noexcept override{if(programCount>1){const std::array<std::uint8_t,1> program{static_cast<std::uint8_t>(std::clamp(initialProgram.load(std::memory_order_relaxed),0,127))};midi(0xc0,program);}}
    void parameter(int index,double value) noexcept override
    {
        if(index<0 || static_cast<std::size_t>(index)>=count || !validNormalizedParameterValue(value))return;
        if(!activeFlags[index]){activeFlags[index]=1;activeIndices.push_back(index);}
        const auto next=static_cast<float>(value);if(desired[index]!=next){desired[index]=next;changed(index);}
    }
    void midi(std::uint8_t status,std::span<const std::uint8_t> data) noexcept override
    {
        if(((status&0xf0)==0xc0 && programCount<=1) || status==0xf7){dropped.fetch_add(1);return;}
        if(data.size()>model::maxMidiPayload || midiBytes+data.size()+2>256*1024 || midiCount>=2048){dropped.fetch_add(1);return;}
        scratch[0]=status;std::copy(data.begin(),data.end(),scratch.begin()+1);auto length=data.size()+1;
        if(status==0xf0 && (data.empty() || data.back()!=0xf7))scratch[length++]=0xf7;
        midiBuffer.addEvent(scratch.data(),static_cast<int>(length),pairProcessing?pairBuffer.offset():blockProcessing?blockBuffer.offset():0);midiBytes+=length;++midiCount;
    }
    void stop() noexcept override
    {
        const std::array<std::uint8_t,2> sustain{64,0},notes{123,0};
        for(int ch=0;ch<16;++ch){midi(static_cast<std::uint8_t>(0xb0+ch),sustain);midi(static_cast<std::uint8_t>(0xb0+ch),notes);}
    }
    void process(float& l,float& r,const engine::PluginContext& context) noexcept override
    {
        std::unique_lock lock(stateMutex,std::try_to_lock);if(!lock.owns_lock()){skipped.fetch_add(1);if(slot.instrument)l=r=0;midiBuffer.clear();midiBytes=midiCount=0;return;}
        if(context.sampleRate!=sampleRate){skipped.fetch_add(1);if(slot.instrument)l=r=0;midiBuffer.clear();midiBytes=midiCount=0;return;}
        // Dynamic layouts/parameter lists require a new prepared graph. Never
        // index stale metadata or send more than our two prepared audio channels.
        if(plugin->getTotalNumInputChannels()!=slot.inputs || plugin->getTotalNumOutputChannels()!=slot.outputs || plugin->getParameters().size()!=static_cast<int>(hostIndices.size()))
        {failed.store(true);if(slot.instrument)l=r=0;midiBuffer.clear();midiBytes=midiCount=0;return;}
        renderingPlugin=true;currentNode=this;
        if(writeActive && (context.revision!=writeRevision || context.tick<previousTick || context.tick-previousTick>context.tempo*16/context.sampleRate*4)){record(context,4);writeActive=false;}
        previousTick=context.tick;
        Gesture g;while(gestures.pop(g))
        {
            if(g.phase==1){writeActive=true;writeIndex=g.index;writeValue=g.value;writeRevision=g.revision;writeFrame=0;record(context,1);}
            else if(writeActive && g.index==writeIndex){writeValue=g.value;if(g.phase==3){record(context,3);writeActive=false;}else record(context,2);}
        }
        if(writeActive && !context.playing){record(context,3);writeActive=false;}
        if(writeActive && context.frame>=writeFrame){record(context,2);writeFrame=context.frame+static_cast<std::uint64_t>(sampleRate*.02);}
        const auto& list=plugin->getParameters();
        if(writeActive){const auto value=static_cast<float>(writeValue);if(desired[writeIndex]!=value){desired[writeIndex]=value;changed(writeIndex);}}
        for(const auto i:pendingIndices){list[nativeIndices[i]]->setValue(desired[i]);values[i].store(desired[i],std::memory_order_relaxed);pendingFlags[i]=0;}pendingIndices.clear();
        float a=l,b=r;if(slot.inputs==1)a=b=(l+r)*.5f;if(slot.instrument)a=b=0;
        auto render=[&](float* left,float* right,int samples)
        {
            float* ptrs[]{left,right};juce::AudioBuffer<float> audio(ptrs,2,samples);
            try{plugin->processBlock(audio,midiBuffer);}catch(...){failed.store(true);audio.clear();}
            midiBuffer.clear();midiBytes=midiCount=0;
        };
        if(failed.load()){a=slot.instrument?0:l;b=slot.instrument?0:r;midiBuffer.clear();midiBytes=midiCount=0;}
        else if(pairProcessing)
        {
            if(pairBuffer.offset()==0)playHead.context=context;
            pairBuffer.process(a,b,[&](auto& block){render(block[0].data(),block[1].data(),2);});
        }
        else if(blockProcessing)
        {
            if(blockBuffer.offset()==0)playHead.context=context;
            blockBuffer.process(a,b,[&](auto& block){render(block[0].data(),block[1].data(),32);});
        }
        else{playHead.context=context;render(&a,&b,1);}
        renderingPlugin=false;currentNode=nullptr;
        l=std::isfinite(a)?a:0;r=slot.outputs==1?l:std::isfinite(b)?b:0;
    }
    bool exportHealthy() const noexcept override{return !failed.load() && !skipped.load() && !latencyChanged.load();}
    int latency() const noexcept override{return latency_;}
    void record(const engine::PluginContext& c,unsigned phase) noexcept
    {if(!records.push({writeIndex,c.tick,writeValue,phase,writeRevision})){overflow.store(true);writeOverflows.fetch_add(1);writeActive=false;}}
    void audioProcessorParameterChanged(juce::AudioProcessor*,int index,float value) override
    {
        if(!validNormalizedParameterValue(value))
        {invalidCallbackIndex.store(index);invalidCallbackValue.store(value);invalidCallbacks.fetch_add(1);return;}
        index=hostIndex(index);
        if(index<0)return;values[index].store(value);if(renderingPlugin || changingPreset.load())return;userValues[index].store(value);dirty[index].fetch_or(1);
    }
    int hostIndex(int native) const noexcept{return native>=0 && static_cast<std::size_t>(native)<hostIndices.size()?hostIndices[native]:-1;}
    void reportInvalidCallbacks()
    {
        if(const auto rejected=invalidCallbacks.exchange(0))
            diagnostics::record("plugin_load","PARAMETER_CALLBACK_REJECTED","count="+std::to_string(rejected)
                +" native_index="+std::to_string(invalidCallbackIndex.load())
                +" policy=ignore_keep_last_valid",slot.description.key);
    }
    void audioProcessorChanged(juce::AudioProcessor*,const juce::AudioProcessor::ChangeDetails& details) override
    {if(details.latencyChanged){reportedLatency.store(plugin->getLatencySamples()+adapterLatency);latencyChanged.store(true);}if(!capturingState.load() && (details.programChanged || details.nonParameterStateChanged))stateChanged.store(true);}
    void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*,int index) override{index=hostIndex(index);if(!renderingPlugin && !changingPreset.load() && index>=0)dirty[index].fetch_or(2|8);}
    void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*,int index) override{index=hostIndex(index);if(!renderingPlugin && !changingPreset.load() && index>=0)dirty[index].fetch_or(4);}
    struct PlayHead:juce::AudioPlayHead
    {
        engine::PluginContext context;
        juce::Optional<PositionInfo> getPosition() const override
        {PositionInfo p;p.setBpm(context.tempo);p.setTimeSignature(TimeSignature{context.meter.numerator,context.meter.denominator});p.setPpqPosition(context.tick/960);p.setTimeInSamples(static_cast<juce::int64>(std::llround(context.songSeconds*context.sampleRate)));p.setTimeInSeconds(context.songSeconds);p.setIsPlaying(context.playing);p.setIsLooping(context.looping);if(context.looping)p.setLoopPoints(LoopPoints{context.loopStartTick/960,context.loopEndTick/960});p.setPpqPositionOfLastBarStart(std::floor(context.tick/model::ticksPerBar(context.meter))*model::ticksPerBar(context.meter)/960);return p;}
    } playHead;
    ParameterReservation reservation;std::string operationId;model::PluginSlot slot;double sampleRate{};std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::vector<control::PluginParameterInfo> info;
    std::unique_ptr<std::atomic<float>[]> values,userValues,baseValues;
    std::unique_ptr<std::atomic<unsigned>[]> dirty;
    std::vector<float> desired;
    std::vector<unsigned char> pendingFlags,activeFlags;
    std::vector<int> pendingIndices,activeIndices;
    std::unordered_map<std::string_view,int> indices;
    std::size_t uiCursor{};
    std::vector<int> nativeIndices,hostIndices;
    StereoPairBuffer pairBuffer;StereoBlockBuffer blockBuffer;bool pairProcessing{},blockProcessing{};int adapterLatency{};
    std::atomic<std::uint64_t> invalidCallbacks{};
    std::atomic<int> invalidCallbackIndex{-1};std::atomic<float> invalidCallbackValue{};
    const std::uint64_t instance=nextInstance.fetch_add(1,std::memory_order_relaxed);
    std::size_t count{},midiBytes{},midiCount{};int latency_{},programCount{};
    std::atomic<int> initialProgram{};
    std::mutex stateMutex;juce::MidiBuffer midiBuffer;std::vector<std::uint8_t> scratch;
    engine::SpscRing<Gesture,128> gestures;engine::SpscRing<WriteRecord,1024> records;
    std::atomic<int> reportedLatency{};
    std::atomic<std::uint64_t> skipped{},dropped{},writeOverflows{};std::atomic<bool> failed{},overflow{},latencyChanged{};
    std::atomic<bool> stateChanged{},capturingState{},changingPreset{};std::uint64_t captureDue{};
    bool writeActive{};int writeIndex{};double writeValue{},previousTick{};std::uint64_t writeRevision{},writeFrame{};
};
}
extern "C" void opendawVst3ReportMetadata(const char*,const char*,const char*,const char*) noexcept {}
extern "C" void opendawVst3DiagnosticPhase(const char* phase) noexcept
{try{diagnostics::Operation::currentPhase(phase);}catch(...){}}
extern "C" void opendawVst3HostEvent(int kind,int count) noexcept
{if(currentNode){if(kind==2)currentNode->skipped.fetch_add(static_cast<std::uint64_t>(count));else currentNode->dropped.fetch_add(static_cast<std::uint64_t>(count));}}
namespace
{
struct Disposal
{
    std::mutex mutex;std::vector<Node*> nodes;std::vector<std::unique_ptr<Vst3Host>> hosts;
    void drain(){std::vector<Node*> old;std::vector<std::unique_ptr<Vst3Host>> retired;{std::lock_guard lock(mutex);old.swap(nodes);retired.swap(hosts);}for(auto* node:old)delete node;}
};
class EditorWindow final:public juce::DocumentWindow
{
public:
    explicit EditorWindow(std::shared_ptr<Node> node):DocumentWindow(node->plugin->getName(),juce::Colour(0xff20242d),closeButton),node_(std::move(node))
    {
        diagnostics::Operation operation("plugin_load",node_->operationId);operation.phase("EDITOR_OPEN_BEGIN");
        ScanMetric editorCost("EDITOR_MESSAGE_COST","plugin_metrics");
        setUsingNativeTitleBar(true);auto* editor=node_->plugin->createEditorIfNeeded();
        if(!editor)
        {
            // JUCE's generic editor reads every native parameter. Its normalised
            // sliders cannot represent a quarantined value safely.
            if(node_->count>model::maxPluginParameters)throw std::runtime_error("Generischer Editor für diese Parametermenge nicht verfügbar; nativen Editor verwenden");
            if(node_->nativeIndices.size()!=node_->hostIndices.size())throw std::runtime_error("Generischer Editor wegen ungültiger nativer Parameter nicht verfügbar");
            editor=new juce::GenericAudioProcessorEditor(*node_->plugin);
        }
        setContentOwned(editor,true);setResizable(editor->isResizable(),false);centreWithSize(editor->getWidth(),editor->getHeight());setVisible(true);diagnostics_=std::make_unique<EditorDiagnostics>(*this,node_->operationId);diagnostics_->checkpoint("EDITOR_NATIVE_OPENED",true);operation.phase("EDITOR_OPENED");
    }
    ~EditorWindow() override{diagnostics::GuiOperation guiOperation("NATIVE_EDITOR_CLOSE_BEGIN",0,node_->operationId,true);diagnostics::Operation operation("plugin_load",node_->operationId);operation.phase("EDITOR_CLOSE_BEGIN");checkpoint("EDITOR_DESTROYING");clearContentComponent();if(diagnostics_){diagnostics_->checkpoint("EDITOR_NATIVE_CONTENT_REMOVED",true);diagnostics_->observeDestruction();}diagnostics_.reset();guiOperation.phase("NATIVE_EDITOR_CLOSE_OK");operation.phase("EDITOR_CLOSED");}
    void closeButtonPressed() override{checkpoint("EDITOR_CLOSE_REQUESTED");diagnostics::Operation operation("plugin_load",node_->operationId);operation.phase("EDITOR_HIDDEN");setVisible(false);checkpoint("EDITOR_NATIVE_HIDDEN");}
    void activeWindowStatusChanged() override{DocumentWindow::activeWindowStatusChanged();checkpoint("EDITOR_ACTIVATION_CHANGED");}
    void focusOfChildComponentChanged(FocusChangeType type) override{DocumentWindow::focusOfChildComponentChanged(type);checkpoint("EDITOR_COMPONENT_FOCUS_CHANGED");}
    void checkpoint(const char* code,bool tree=false){if(diagnostics_)diagnostics_->checkpoint(code,tree);}
    std::shared_ptr<Node> instance() const{return node_;}
private:
    std::shared_ptr<Node> node_;std::unique_ptr<EditorDiagnostics> diagnostics_;
};
}
struct Vst3Host::Impl
{
    Impl(std::filesystem::path d,std::filesystem::path e):scanner(d,e),directory(std::move(d)),executable(std::move(e)){format.addFormat(std::make_unique<juce::VST3PluginFormat>());}
    LoadProgress progress;std::uint64_t progressModelRevision{~std::uint64_t{0}};
    std::uint64_t restoreCatalogGeneration{};
    Scanner scanner;juce::AudioPluginFormatManager format;control::CommandService* commands{};
    std::filesystem::path directory,executable;
    bool nonRealtime{};
    std::atomic<int> processingFrames{32};
    std::atomic<int> preflightTimeoutMs{60000},loadTimeoutMs{60000},inactivityMs{20000};std::atomic<std::uint32_t> loadPid{};
    std::mutex preflightMutex;std::map<std::string,std::string> blockedLoads;std::atomic<bool> retryLoads{};
    std::shared_ptr<Disposal> disposal=std::make_shared<Disposal>();
    mutable std::mutex mutex;
    std::map<model::ObjectId,std::shared_ptr<Node>> nodes;
    std::map<model::ObjectId,control::PluginStatus> failures;
    std::map<model::ObjectId,std::unique_ptr<EditorWindow>> editors;
    std::unique_ptr<NativeEditorService> remoteEditors;
    std::map<model::ObjectId,model::PluginSlot> presetReservations;
    std::set<model::ObjectId> openingEditors;std::uint64_t editorEpoch{};
    std::map<model::ObjectId,control::PluginWriteResult> captures;
    std::map<model::ObjectId,int> editorGestures;
};
Vst3Host::Vst3Host(std::filesystem::path d,std::filesystem::path e):impl_(std::make_shared<Impl>(std::move(d),std::move(e)))
{
    const std::weak_ptr<Impl> owner=impl_;
    impl_->remoteEditors=std::make_unique<NativeEditorService>([owner](model::ObjectId slot)->NativeEditorHandle
    {
        const auto impl=owner.lock();if(!impl)return {};
        std::lock_guard lock(impl->mutex);const auto node=impl->nodes.find(slot),unused=impl->nodes.end();
        const auto window=impl->editors.find(slot);
        if(node==unused || window==impl->editors.end() || window->second->instance()!=node->second || node->second->failed.load())return {};
        // A speculative graph build can temporarily populate failures while
        // the already approved, healthy instance and its native window remain
        // current. Its progress is not the lifetime of this owned surface.
        // Model removal/replacement and an actual instance swap still revoke.
        if(impl->commands)
        {
            const auto project=impl->commands->clusterProject();const auto current=std::find_if(project->plugins.begin(),project->plugins.end(),[&](const auto& p){return p.id==slot;});
            if(current==project->plugins.end() || current->description.key!=node->second->slot.description.key || current->classId!=node->second->slot.classId)return {};
        }
        return {node->second,window->second->getContentComponent(),juce::String(node->second->slot.description.key)+":"+juce::String(node->second->slot.classId)};
    });
    startTimerHz(30);
}
Vst3Host::~Vst3Host(){stopTimer();closeEditors();decltype(impl_->nodes) retired;{std::lock_guard lock(impl_->mutex);retired.swap(impl_->nodes);}retired.clear();drainDisposals();}
void Vst3Host::connect(control::CommandService* c){impl_->commands=c;}
void Vst3Host::closeEditors(){if(impl_->remoteEditors)impl_->remoteEditors->closeAll();++impl_->editorEpoch;impl_->editors.clear();}
control::Result Vst3Host::requestRemoteEditor(model::ObjectId slot,const std::string& request,const std::string& peer)
{const auto result=action({control::PluginActionKind::editor,slot},0);return result.ok()?impl_->remoteEditors->request(slot,request,peer):result;}
control::Result Vst3Host::requestRemoteEditorAuthorized(model::ObjectId slot,const std::string& request,const std::string& peer,const std::string& fingerprint,const std::string& session,control::EditorRequester requester)
{const auto result=action({control::PluginActionKind::editor,slot},0);return result.ok()?impl_->remoteEditors->requestAuthorized(slot,request,peer,fingerprint,session,impl_->commands?&impl_->commands->remotePluginPreferences:nullptr,std::move(requester)):result;}
std::vector<control::EditorStatus> Vst3Host::activeRemoteEditors() const{return impl_->remoteEditors->activeEditors();}
control::EditorStatus Vst3Host::remoteEditorStatus(const std::string& request) const{return impl_->remoteEditors->status(request);}
std::shared_ptr<const control::EditorFrame> Vst3Host::remoteEditorFrame(const std::string& request) const{return impl_->remoteEditors->frame(request);}
control::Result Vst3Host::remoteEditorInput(const std::string& request,const std::string& token,const control::EditorInput& input)
{
    const auto result=impl_->remoteEditors->input(request,token,input);
    if(result.ok() && (input.kind==control::EditorInputKind::up || input.kind==control::EditorInputKind::keyUp || input.kind==control::EditorInputKind::wheel))
    {const auto slot=impl_->remoteEditors->status(request).slot;std::lock_guard lock(impl_->mutex);if(const auto at=impl_->nodes.find(slot);at!=impl_->nodes.end())at->second->stateChanged.store(true);}
    return result;
}
void Vst3Host::closeRemoteEditor(const std::string& request){impl_->remoteEditors->close(request);}
void Vst3Host::dismissRemoteEditor(const std::string& request){impl_->remoteEditors->close(request,true);}
bool Vst3Host::approveRemoteEditorForTest(const std::string& request){return impl_->remoteEditors->approveForTest(request);}
void Vst3Host::drainDisposals(){impl_->disposal->drain();}
std::vector<control::PluginEntry> Vst3Host::catalog() const{return impl_->scanner.entries();}
std::shared_ptr<const std::vector<control::PluginEntry>> Vst3Host::catalogSnapshot() const{return impl_->scanner.entriesView();}
std::uint64_t Vst3Host::catalogGeneration() const noexcept{return impl_->scanner.catalogGeneration();}
std::uint64_t Vst3Host::generation() const noexcept{return impl_->scanner.generation();}
std::string Vst3Host::scanStatus() const{return impl_->scanner.status();}
control::PluginScanProgress Vst3Host::scanProgress() const{return impl_->scanner.progress();}
std::shared_ptr<const control::PluginLoadProgressSnapshot> Vst3Host::loadProgress() const{return impl_->progress.snapshot();}
void Vst3Host::loadRequested(model::ObjectId slot,const std::string& name,std::uint64_t revision){impl_->progress.queued(slot,name,revision);}
void Vst3Host::slotsChanged(const model::ProjectState& project){impl_->progress.model(project);}
void Vst3Host::editorQueued(model::ObjectId slot,bool cancelled){impl_->progress.editor(slot,cancelled?"EDITOR_CANCELLED":"EDITOR_REQUESTED",cancelled?control::PluginOperationState::cancelled:control::PluginOperationState::running);}
void Vst3Host::scanTimeout(std::chrono::milliseconds t){impl_->scanner.setTimeout(t);}
void Vst3Host::scanParallelism(int count){impl_->scanner.setParallelism(count);}
void Vst3Host::serialScanPlugins(std::vector<std::string> names){impl_->scanner.setSerialPlugins(std::move(names));}
void Vst3Host::loadTimeout(std::chrono::milliseconds t){preflightTimeout(t);instanceTimeout(t);}
void Vst3Host::preflightTimeout(std::chrono::milliseconds t){impl_->preflightTimeoutMs=static_cast<int>(std::clamp(t,std::chrono::milliseconds(250),std::chrono::milliseconds(300000)).count());}
void Vst3Host::instanceTimeout(std::chrono::milliseconds t){impl_->loadTimeoutMs=static_cast<int>(std::clamp(t,std::chrono::milliseconds(250),std::chrono::milliseconds(300000)).count());}
void Vst3Host::inactivityTimeout(std::chrono::milliseconds t){impl_->inactivityMs=static_cast<int>(std::clamp(t,std::chrono::milliseconds(0),std::chrono::milliseconds(300000)).count());impl_->scanner.setInactivityTimeout(t);}
void Vst3Host::processingBlockSize(int frames){impl_->processingFrames=frames==1?1:32;}
std::uint32_t Vst3Host::activeLoadProcessId() const noexcept{return impl_->loadPid.load();}
std::shared_ptr<engine::PluginFactory> Vst3Host::offlineFactory(bool realtimePacing)
{
    auto host=std::shared_ptr<Vst3Host>(new Vst3Host(impl_->directory/"offline-export",impl_->executable),[disposal=impl_->disposal](Vst3Host* value)
    {
        // The last snapshot/factory reference may belong to an export or Live
        // worker. Native modules, editors and queued node disposals have GUI
        // affinity on macOS as well as Windows/Linux.
        if(juce::MessageManager::getInstance()->isThisTheMessageThread())delete value;
        else{std::lock_guard lock(disposal->mutex);disposal->hosts.emplace_back(value);}
    });
    host->processingBlockSize(impl_->processingFrames.load());host->impl_->nonRealtime=!realtimePacing;return host;
}
std::shared_ptr<engine::PluginProcessor> Vst3Host::create(const model::PluginSlot& slot,double rate,std::string& error,std::stop_token stop)
{return createInternal(slot,rate,error,stop,{});}
std::shared_ptr<engine::PluginProcessor> Vst3Host::createIndependentEffect(const model::PluginSlot& slot,double rate,std::string& error,std::stop_token stop)
{
    if(slot.instrument || slot.description.instrument){error="DJ inserts require an effect, not an instrument";return {};}
    auto independent=slot;independent.id=std::numeric_limits<model::ObjectId>::max();independent.channel=independent.id;
    // DJ session descriptors cannot nominate a new executable module. Resolve
    // only through the same locally validated catalog used by the FX picker.
    const auto entries=impl_->scanner.entriesView();bool known=false;
    if(entries)for(const auto& entry:*entries)if(entry.metadataValidated && entry.processValidated && !entry.skipAutomatic && !entry.description.instrument
        && ((!slot.classId.empty() && !entry.classId.empty())?slot.classId==entry.classId:slot.description.key==entry.description.key))
    {independent.description=entry.description;independent.classId=entry.classId;known=true;break;}
    if(!known){error="DJ effect is absent from the validated local catalog";return {};}
    return createInternal(independent,rate,error,stop,independent.classId,true);
}
std::shared_ptr<engine::PluginProcessor> Vst3Host::createVerified(const model::PluginSlot& slot,double rate,std::string& error,std::stop_token stop,const std::string& classId)
{return createInternal(slot,rate,error,stop,classId);}
void Vst3Host::reservePresetSlot(const model::PluginSlot& slot,std::uint64_t revision)
{impl_->presetReservations[slot.id]=slot;impl_->progress.queued(slot.id,slot.description.name,revision);}
void Vst3Host::releasePresetSlot(model::ObjectId id){impl_->presetReservations.erase(id);}
std::shared_ptr<engine::PluginProcessor> Vst3Host::createInternal(const model::PluginSlot& savedSlot,double rate,std::string& error,std::stop_token stop,const std::string& requestedClassId,bool independent)
{
    auto slot=savedSlot;
    const auto expectedClassId=requestedClassId.empty()?slot.classId:requestedClassId;
    // Resolve the current installation by stable identity. Keep the original
    // descriptor in the project as a diagnostic and for later recovery.
    auto resolve=[&]
    {
        const auto entries=impl_->scanner.entriesView();if(!entries)return false;
        for(const auto& entry:*entries)if(entry.metadataValidated
            && ((!slot.classId.empty() && !entry.classId.empty())?entry.classId==slot.classId:entry.description.key==slot.description.key)
            && entry.description.instrument==slot.instrument)
        {std::error_code ec;if(std::filesystem::exists(std::filesystem::u8path(entry.description.path),ec) && !ec){slot.description.path=entry.description.path;return true;}}
        return false;
    };
    resolve();
    diagnostics::Operation operation("plugin_load");operation.phase("INSTANCE_REQUESTED",slot.description.key);
    if(juce::MessageManager::getInstance()->isThisTheMessageThread())
    {operation.failure("HOST_THREAD_VIOLATION","creation requested on the message thread");error="Plugin-Aufbau muss auf dem Graph-Worker gestartet werden";return {};}
    auto compatible=[&](const auto& n){return n->slot.description==slot.description && n->slot.state==slot.state
        && n->slot.inputs==slot.inputs && n->slot.outputs==slot.outputs && n->sampleRate==rate && n->reportedLatency.load()==n->latency_ && (expectedClassId.empty() || n->identity.classId==expectedClassId);};
    if(!independent){
        std::lock_guard lock(impl_->mutex);const auto existing=impl_->nodes.find(slot.id);
        if(existing!=impl_->nodes.end() && compatible(existing->second)){impl_->failures.erase(slot.id);impl_->progress.reused(slot.id);error.clear();return existing->second;}
    }
    impl_->progress.begin(slot.id,slot.description.name,operation.id());
    std::string progressReport;bool terminationConfirmed=true;
    struct Outcome
    {
        std::shared_ptr<Impl> impl;const model::PluginSlot& slot;const std::string id;std::string& error;std::string& report;bool& terminationConfirmed;std::stop_token stop;
        ~Outcome()
        {
            if(!error.empty() && (!stop.stop_requested() || !terminationConfirmed))
            {
                if(report.empty()){ScanFailureReport failure(std::filesystem::u8path(slot.description.path),"host_load");failure.report.pluginName=slot.description.name;failure.report.proven=error.find("Gesamtzeitlimit")!=std::string::npos?"Configured host load deadline exceeded; synchronous native call may still be running":"Host plugin load failed";report=failure.finish(error.find("Gesamtzeitlimit")!=std::string::npos?diagnostics::FailureKind::timeout:diagnostics::FailureKind::hostError,0);}
                impl->progress.fail(slot.id,id,error,report);
            }
            impl->progress.workerEnded(slot.id,id,stop.stop_requested());
        }
    } outcome{impl_,slot,operation.id(),error,progressReport,terminationConfirmed,stop};
    if(stop.stop_requested()){error="Plugin-Aufbau abgebrochen";return {};}
    // A project may arrive while its registry is being populated. Waiting is
    // confined to the cancellable graph worker; the message thread keeps running.
    {std::error_code ec;if(!std::filesystem::exists(std::filesystem::u8path(slot.description.path),ec))
    {while(impl_->scanner.running() && !stop.stop_requested())
        {impl_->progress.phase(slot.id,operation.id(),"WAITING_FOR_PLUGIN_SCAN");if(resolve())break;std::this_thread::sleep_for(std::chrono::milliseconds(20));}
     resolve();}}
    if(stop.stop_requested()){error="Plugin-Aufbau abgebrochen";return {};}
    std::error_code fileError;
    if(!std::filesystem::exists(std::filesystem::u8path(slot.description.path),fileError))
    {operation.failure("PLUGIN_ID_NOT_FOUND","stable identity unavailable in current registry");error="Plugin nicht installiert oder Plugin-ID nicht gefunden; gespeicherter Zustand bleibt erhalten";if(!independent){std::lock_guard lock(impl_->mutex);impl_->failures[slot.id]={slot.id,error,false,true};}return {};}
    {
        if(!independent){std::lock_guard lock(impl_->mutex);impl_->failures[slot.id]={slot.id,"Plugin wird vorbereitet (isolierte Vorabprüfung)",false,false};}
        // Serialize only sacrificial helpers. No UI operation ever takes this gate.
        impl_->progress.phase(slot.id,operation.id(),"PREFLIGHT_GATE_WAIT");
        std::unique_lock gate(impl_->preflightMutex,std::defer_lock);
        {ScanMetric wait("PREFLIGHT_GATE_WAIT","plugin_metrics");while(!gate.try_lock()){if(stop.stop_requested()){error="Plugin-Aufbau abgebrochen";return {};}std::this_thread::sleep_for(std::chrono::milliseconds(5));}}
        if(impl_->retryLoads.exchange(false))impl_->blockedLoads.clear();
        auto fingerprint=slot.description.key+":"+slot.description.path+":"+std::to_string(model::pluginStateCrc(slot.state))+":"+std::to_string(rate)
            +":"+std::to_string(slot.inputs)+":"+std::to_string(slot.outputs)+":"+expectedClassId;
        for(const auto& parameter:slot.parameters)fingerprint+=":"+parameter.id+"="+std::to_string(std::bit_cast<std::uint64_t>(parameter.value));
        const auto blocked=impl_->blockedLoads.find(fingerprint);
        if(blocked!=impl_->blockedLoads.end())error=blocked->second+"; erneuter Versuch nach explizitem Rescan";
        else
        {
            operation.phase("PREFLIGHT_BEGIN");impl_->progress.phase(slot.id,operation.id(),"PREFLIGHT_BEGIN");error=preflightPlugin(impl_->directory/"preflight",impl_->executable,slot,rate,
                std::chrono::milliseconds(impl_->preflightTimeoutMs.load()),stop,impl_->loadPid,std::chrono::milliseconds(impl_->inactivityMs.load()),&progressReport,&terminationConfirmed,expectedClassId);
            if(!error.empty() && !stop.stop_requested())
            {if(impl_->blockedLoads.size()>=256)impl_->blockedLoads.clear();impl_->blockedLoads[fingerprint]=error;}
        }
        if(!error.empty())
        {
            if(!independent){std::lock_guard lock(impl_->mutex);impl_->failures[slot.id]={slot.id,error,false,false};}return {};
        }
    }
    operation.phase("PREFLIGHT_COMPLETED");
    struct Job{std::mutex mutex;std::condition_variable ready;bool done{},cancelled{},started{};std::shared_ptr<Node> result;std::string error;};
    auto job=std::make_shared<Job>();
    // Host-owned description conversion is safe on the graph worker. Native
    // construction, state, preparation and editor calls retain JUCE affinity.
    const auto description=nativeDescription(slot.description);
    const auto queuedAt=std::make_shared<std::atomic<std::uint64_t>>(0);
    // A cancelled callback may outlive its host without being dispatched.
    // Keep ownership only while a live callback actually uses the host.
    auto task=[owner=std::weak_ptr<Impl>(impl_),job,slot,rate,description,id=operation.id(),queuedAt,expectedClassId,independent]
    {
        diagnostics::GuiOperation guiOperation("PLUGIN_INSTANCE_CALLBACK",queuedAt->load(std::memory_order_acquire),id,true);
        diagnostics::Operation messageOperation("plugin_load",id);messageOperation.phase("MESSAGE_THREAD_ENTERED");
        ScanMetric instanceCost("INSTANCE_MESSAGE_COST","plugin_metrics");
        std::shared_ptr<Impl> impl;
        {
            std::lock_guard jobLock(job->mutex);
            if(job->cancelled)return;
            impl=owner.lock();
            if(!impl)
            {
                job->error="Plugin-Aufbau abgebrochen: Host beendet";
                job->done=true;job->ready.notify_one();return;
            }
            job->started=true;
        }
        impl->progress.native(slot.id,id,true);
        std::shared_ptr<Node> created;
        try
        {
            if(!independent){std::lock_guard lock(impl->mutex);auto existing=impl->nodes.find(slot.id);
            if(existing!=impl->nodes.end())
            {const auto& n=existing->second;if(n->slot.description==slot.description && n->slot.state==slot.state && n->slot.inputs==slot.inputs && n->slot.outputs==slot.outputs && n->sampleRate==rate && n->reportedLatency.load()==n->latency_ && (expectedClassId.empty() || n->identity.classId==expectedClassId)){created=n;}}}
            if(!created)
            {
            messageOperation.phase("PLUGIN_CREATE_BEGIN");impl->progress.phase(slot.id,id,"PLUGIN_CREATE_BEGIN");
            guiOperation.phase("PLUGIN_CREATE_BEGIN");
            juce::String message;auto p=impl->format.createPluginInstance(description,rate,32,message);
            if(!p)throw std::runtime_error(message.isNotEmpty()?message.toStdString():"VST3 konnte nicht geladen werden");
            messageOperation.phase("PLUGIN_CREATED");
            guiOperation.phase("PLUGIN_CREATE_OK");
            NativeInstrumentIdentity identity;
            if(!expectedClassId.empty())
            {
                impl->progress.phase(slot.id,id,"PRESET_CLASS_VALIDATION");
                identity=nativeInstrumentIdentity(*p);
                if(identity.classId!=expectedClassId)throw std::runtime_error("VST3-Klassen-ID stimmt nicht mit dem gespeicherten Preset überein");
            }
            const auto disposal=impl->disposal;auto node=std::shared_ptr<Node>(new Node(slot,rate,std::move(p),impl->processingFrames.load(),[&](const char* phase){impl->progress.phase(slot.id,id,phase);},impl->nonRealtime),[disposal](Node* ptr){if(juce::MessageManager::getInstance()->isThisTheMessageThread())delete ptr;else{std::lock_guard lock(disposal->mutex);disposal->nodes.push_back(ptr);}});
            node->identity=std::move(identity);created=std::move(node);messageOperation.phase("PLUGIN_PREPARED");
            }
        }
        catch(const std::exception& e){messageOperation.failure("PLUGIN_CREATE_FAILED","native plugin creation or preparation rejected");std::lock_guard jobLock(job->mutex);job->error=e.what();}
        std::shared_ptr<Node> retired;std::unique_ptr<EditorWindow> editor;
        {
            std::lock_guard jobLock(job->mutex);
            if(!job->cancelled)
            {
                std::lock_guard lock(impl->mutex);
                if(created){if(!independent){const auto i=impl->nodes.find(slot.id);if(i!=impl->nodes.end() && i->second!=created){retired=std::move(i->second);editor=std::move(impl->editors[slot.id]);}impl->nodes[slot.id]=created;impl->failures.erase(slot.id);}job->result=created;messageOperation.phase("GRAPH_NODE_READY");}
                else if(!independent){impl->failures[slot.id]={slot.id,job->error,false,true};}
            }
            job->done=true;job->ready.notify_one();
        }
        editor.reset();retired.reset();impl->progress.native(slot.id,id,false);
    };
    operation.phase("MAIN_THREAD_QUEUED");impl_->progress.phase(slot.id,operation.id(),"MAIN_THREAD_QUEUED");
    queuedAt->store(diagnostics::monotonicMicroseconds(),std::memory_order_release);
    if(!juce::MessageManager::callAsync(std::move(task))){operation.failure("MESSAGE_THREAD_ENQUEUE_FAILED","callback rejected");error="Plugin-Initialisierung konnte nicht eingeplant werden";return {};}
    const auto loadDeadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(impl_->loadTimeoutMs.load());
    bool loadExpired=false;std::unique_lock lock(job->mutex);
    while(!job->done && !stop.stop_requested())
    {
        if(!loadExpired && std::chrono::steady_clock::now()>=loadDeadline)
        {
            loadExpired=true;operation.failure(job->started?"HOST_LOAD_DEADLINE_ACTIVE":"HOST_LOAD_QUEUE_TIMEOUT","host instance budget exceeded; native calls are not forcibly interrupted");
            job->cancelled=true;error="Plugin-Laden: Gesamtzeitlimit überschritten";return {};
        }
        job->ready.wait_for(lock,std::chrono::milliseconds(5));
    }
    if(!job->done){job->cancelled=true;error="Plugin-Aufbau abgebrochen";return {};}error=job->error;if(job->result){operation.phase("GRAPH_HANDOFF");impl_->progress.phase(slot.id,operation.id(),"GRAPH_HANDOFF");}return job->result;
}
std::vector<control::PluginStatus> Vst3Host::statuses() const
{
    std::lock_guard lock(impl_->mutex);std::vector<control::PluginStatus> out;for(const auto& [id,n]:impl_->nodes)if(!impl_->failures.contains(id))out.push_back({id,n->writeOverflows.load()?"Write verworfen: begrenzte Warteschlange voll":n->failed.load()?"Plugin meldete eine Ausnahme":n->latencyChanged.load()?"Plugin-Latenz geändert: erneutes Laden erforderlich":"Bereit",true,false,n->latency(),n->skipped.load(),n->dropped.load()});for(const auto& [id,s]:impl_->failures)out.push_back(s);return out;
}
std::size_t Vst3Host::parameterCount(model::ObjectId id) const
{
    std::lock_guard lock(impl_->mutex);const auto i=impl_->nodes.find(id);return i==impl_->nodes.end() || impl_->failures.contains(id)?0:i->second->count;
}
std::vector<control::PluginParameterInfo> Vst3Host::parameters(model::ObjectId id,std::size_t offset,std::size_t limit) const
{
    std::lock_guard lock(impl_->mutex);const auto i=impl_->nodes.find(id);
    if(i==impl_->nodes.end() || impl_->failures.contains(id) || offset>i->second->count || limit>model::maxPluginParameters)return {};
    const auto& node=*i->second;const auto end=offset+std::min(limit,node.count-offset);
    std::vector<control::PluginParameterInfo> out;out.reserve(end-offset);
    for(auto j=offset;j<end;++j){out.push_back(node.info[j]);out.back().value=node.values[j].load();}return out;
}
int Vst3Host::parameterIndex(model::ObjectId slot,const std::string& id) const
{
    std::lock_guard lock(impl_->mutex);const auto found=impl_->nodes.find(slot);
    return found==impl_->nodes.end() || impl_->failures.contains(slot)?-1:found->second->parameterIndex(id);
}
std::optional<control::PluginParameterInfo> Vst3Host::parameterInfo(model::ObjectId id,const std::string& key) const
{
    std::lock_guard lock(impl_->mutex);const auto i=impl_->nodes.find(id);if(i==impl_->nodes.end() || impl_->failures.contains(id))return {};
    const auto index=i->second->parameterIndex(key);if(index<0)return {};auto result=i->second->info[index];result.value=i->second->values[index].load();return result;
}

control::Result Vst3Host::instrumentIdentity(model::ObjectId id,control::InstrumentPluginIdentity& out)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    diagnostics::GuiOperation operation("PRESET_PLUGIN_IDENTITY",0,{},true);
    std::shared_ptr<Node> node;{std::lock_guard lock(impl_->mutex);const auto i=impl_->nodes.find(id);if(i==impl_->nodes.end() || impl_->failures.contains(id))return {control::Error::pluginUnavailable};node=i->second;}
    std::lock_guard lock(node->stateMutex);
    try{if(node->identity.classId.empty())node->identity=nativeInstrumentIdentity(*node->plugin);out={node->identity.classId,node->identity.version};return {};}
    catch(...){return {control::Error::pluginIdentityMismatch};}
}
namespace
{
constexpr int maxVst3Programs=2048;
juce::String selectableProgram(juce::AudioPluginInstance& plugin,int index)
{
    const auto name=plugin.getProgramName(index).trim();
    if(name.isEmpty() || name=="<disabled>" || name.equalsIgnoreCase("disabled")
        || name.startsWithIgnoreCase("MIDI channel ") || name.endsWithIgnoreCase(" (disabled)"))
        return {};
    return name;
}
}

std::uint64_t Vst3Host::vst3Instance(model::ObjectId id) const
{
    std::lock_guard lock(impl_->mutex);
    const auto node=impl_->nodes.find(id);
    if(node==impl_->nodes.end() || impl_->failures.contains(id) || node->second->failed.load()
        || !node->second->slot.instrument)return 0;
    return node->second->instance;
}

control::Result Vst3Host::inspectVst3(model::ObjectId id,control::Vst3InstrumentView& out)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    std::shared_ptr<Node> owner;
    {
        std::lock_guard lock(impl_->mutex);
        const auto node=impl_->nodes.find(id);
        if(node==impl_->nodes.end() || impl_->failures.contains(id))return {control::Error::pluginUnavailable};
        owner=node->second;
    }
    std::unique_lock lock(owner->stateMutex,std::try_to_lock);
    if(!lock)return {control::Error::busy};
    auto& plugin=*owner->plugin;
    if(!owner->slot.instrument || owner->failed.load() || !plugin.getVST3Client())
        return {control::Error::pluginUnavailable};
    try
    {
        out={};
        out.instance=owner->instance;
        out.parameterCount=owner->count;
        out.editor=plugin.hasEditor();
        const auto count=plugin.getNumPrograms();
        out.truncated=count>maxVst3Programs;
        const auto current=plugin.getCurrentProgram();
        for(int index=0;index<std::min(count,maxVst3Programs);++index)
        {
            const auto name=selectableProgram(plugin,index);
            if(name.isEmpty())continue;
            out.programs.push_back({index,name.substring(0,128).toStdString()});
            if(index==current)out.currentProgram=index;
        }
        return {};
    }
    catch(...){return {control::Error::pluginUnavailable};}
}

control::Result Vst3Host::changeVst3Preset(const control::Vst3PresetChange& change,
    control::Vst3PresetResult& outcome,const control::Vst3PresetCommit& commit)
{
    using control::Error;
    JUCE_ASSERT_MESSAGE_THREAD;
    std::shared_ptr<Node> owner;
    {
        std::lock_guard lock(impl_->mutex);
        const auto node=impl_->nodes.find(change.slot);
        if(node==impl_->nodes.end() || impl_->failures.contains(change.slot))return {Error::pluginUnavailable};
        owner=node->second;
    }
    auto& node=*owner;
    std::unique_lock lock(node.stateMutex,std::try_to_lock);
    if(!lock)return {Error::busy};
    auto& plugin=*node.plugin;
    auto* vst3=plugin.getVST3Client();
    if(!vst3 || !node.slot.instrument || node.instance!=change.instance || node.failed.load())
        return {Error::pluginIdentityMismatch};

    diagnostics::GuiOperation operation("VST3_PRESET_CHANGE",0,node.operationId,true);
    const auto capture=[&]()
    {
        juce::MemoryBlock state;
        plugin.getStateInformation(state);
        return state;
    };
    const auto flushProgram=[&]()
    {
        // JUCE queues the program parameter for the processor. Deliver it in a
        // silent, discarded block before capturing component state.
        juce::AudioBuffer<float> silent(std::max(plugin.getTotalNumInputChannels(),plugin.getTotalNumOutputChannels()),32);
        silent.clear();
        juce::MidiBuffer midi;
        plugin.processBlock(silent,midi);
    };
    const auto compatibleLayout=[&]()
    {
        return plugin.getTotalNumInputChannels()==node.slot.inputs && plugin.getTotalNumOutputChannels()==node.slot.outputs
            && plugin.getParameters().size()==static_cast<int>(node.hostIndices.size());
    };
    juce::MemoryBlock before;
    int oldProgram{};
    try
    {
        if(change.program)
        {
            if(*change.program<0 || *change.program>=std::min(maxVst3Programs,plugin.getNumPrograms())
                || selectableProgram(plugin,*change.program).isEmpty())return {Error::pluginProgramUnavailable};
            oldProgram=plugin.getCurrentProgram();
        }
        else
        {
            if(change.file.empty() || change.file.size()>model::maxPluginStateBytes+16384)
                return {Error::pluginStateInvalid};
            if(node.identity.classId.empty())node.identity=nativeInstrumentIdentity(plugin);
            if(node.identity.classId!=change.classId)return {Error::pluginIdentityMismatch};
        }
        before=capture();
        if(before.isEmpty() || before.getSize()>model::maxPluginStateBytes)return {Error::pluginStateInvalid};
    }
    catch(...){return {Error::pluginStateInvalid};}

    node.changingPreset.store(true);
    node.capturingState.store(true);
    struct Reset
    {
        Node& node;
        ~Reset(){node.capturingState.store(false);node.changingPreset.store(false);}
    } reset{node};
    const auto restore=[&](Error error)
    {
        try
        {
            if(change.program && plugin.getCurrentProgram()!=oldProgram)
            {
                plugin.setCurrentProgram(oldProgram);
                flushProgram();
            }
            plugin.setStateInformation(before.getData(),static_cast<int>(before.getSize()));
            if(compatibleLayout() && capture()==before)
            {
                for(std::size_t index=0;index<node.count;++index)
                    node.values[index].store(plugin.getParameters()[node.nativeIndices[index]]->getValue());
                return control::Result{error};
            }
        }
        catch(...){}
        return control::Result{Error::pluginPresetRollbackFailed};
    };
    try
    {
        if(change.program)
        {
            if(oldProgram!=*change.program)
            {
                plugin.setCurrentProgram(*change.program);
                flushProgram();
            }
            if(plugin.getCurrentProgram()!=*change.program)return restore(Error::pluginPresetUnconfirmed);
        }
        else
        {
            if(!vst3->setPreset(juce::MemoryBlock(change.file.data(),change.file.size())))
                return restore(Error::pluginPresetRejected);
            // The JUCE preset extension restores the native streams directly.
            // State restore also resynchronizes JUCE's parameter mirrors.
            const auto applied=capture();
            if(applied.isEmpty() || applied.getSize()>model::maxPluginStateBytes)return restore(Error::pluginStateInvalid);
            plugin.setStateInformation(applied.getData(),static_cast<int>(applied.getSize()));
        }
        if(!compatibleLayout())return restore(Error::unsupportedPluginBus);
        const auto after=capture();
        if(after.isEmpty() || after.getSize()>model::maxPluginStateBytes)return restore(Error::pluginStateInvalid);
        const auto stateChanged=after!=before;
        if(change.program && oldProgram!=*change.program && !stateChanged)
            return restore(Error::pluginPresetUnconfirmed);

        const auto bytes=[](const juce::MemoryBlock& block)
        {
            const auto* start=static_cast<const std::uint8_t*>(block.getData());
            return std::vector<std::uint8_t>(start,start+block.getSize());
        };
        auto currentBytes=bytes(after);
        std::vector<control::PluginParameterValue> values;
        const auto& parameters=plugin.getParameters();
        for(std::size_t index=0;index<node.count;++index)
        {
            const auto value=parameters[node.nativeIndices[index]]->getValue();
            if(!validNormalizedParameterValue(value))return restore(Error::invalidPluginParameter);
            values.push_back({node.info[index].id,node.info[index].name,value});
        }
        const auto program=plugin.getCurrentProgram();
        if(vst3Instance(change.slot)!=change.instance)return restore(Error::pluginIdentityMismatch);
        const auto committed=commit(bytes(before),currentBytes,values);
        if(!committed.ok())return restore(committed.error);
        const auto crc=model::pluginStateCrc(currentBytes);
        {
            std::lock_guard mapLock(impl_->mutex);
            node.slot.state=std::move(currentBytes);
            node.slot.stateCrc=crc;
        }
        for(std::size_t index=0;index<values.size();++index)
        {
            const auto value=static_cast<float>(values[index].value);
            node.values[index].store(value);
            node.userValues[index].store(value);
            node.baseValues[index].store(value);
            node.dirty[index].store(0);
        }
        node.initialProgram.store(program);
        node.stateChanged.store(false);
        node.captureDue=0;
        outcome={stateChanged,change.program.has_value(),crc};
        return {};
    }
    catch(const std::bad_alloc&){return restore(Error::allocationFailure);}
    catch(...){return restore(Error::pluginStateInvalid);}
}

control::Result Vst3Host::capture(model::ObjectId id,std::vector<std::uint8_t>& out)
{return captureInternal(id,out,true);}
control::Result Vst3Host::capturePresetState(model::ObjectId id,std::vector<std::uint8_t>& out)
{return captureInternal(id,out,false);}
control::Result Vst3Host::captureInternal(model::ObjectId id,std::vector<std::uint8_t>& out,bool promote)
{
    JUCE_ASSERT_MESSAGE_THREAD;
    diagnostics::GuiOperation guiOperation("PLUGIN_STATE_CAPTURE",0,{},true);
    std::shared_ptr<Node> owner;{std::lock_guard mapLock(impl_->mutex);const auto i=impl_->nodes.find(id);if(i==impl_->nodes.end() || impl_->failures.contains(id))return {control::Error::pluginUnavailable};owner=i->second;}auto& n=*owner;
    diagnostics::Operation captureOperation("plugin_load",n.operationId);captureOperation.phase("STATE_CAPTURE_BEGIN");
    guiOperation.phase("PLUGIN_STATE_LOCK_WAIT");
    if(n.changingPreset.load())return {control::Error::busy};
    std::lock_guard lock(n.stateMutex);guiOperation.phase("NATIVE_STATE_CAPTURE_BEGIN");
    n.capturingState.store(true);struct CaptureGuard{Node& node;~CaptureGuard(){node.capturingState.store(false);}} guard{n};
    juce::MemoryBlock state;try{n.plugin->getStateInformation(state);}catch(...){captureOperation.failure("STATE_CAPTURE_FAILED","native state capture rejected");return {control::Error::pluginStateInvalid};}
    guiOperation.phase("NATIVE_STATE_CAPTURE_OK");
    if(state.getSize()>model::maxPluginStateBytes)
    {
        auto message=control::pluginStateSizeMessage(state.getSize());
        captureOperation.failure("STATE_SIZE_LIMIT",message);
        return {control::Error::limitExceeded,0,std::move(message)};
    }
    const auto* bytes=static_cast<const std::uint8_t*>(state.getData());
    if(state.isEmpty())out.clear();else out.assign(bytes,bytes+state.getSize());
    if(promote){std::lock_guard mapLock(impl_->mutex);n.slot.state=out;n.slot.stateCrc=model::pluginStateCrc(out);}
    captureOperation.phase("STATE_CAPTURED","bytes="+std::to_string(state.getSize()));
    return {};
}
control::Result Vst3Host::action(const control::PluginAction& a,std::uint64_t revision)
{
    using A=control::PluginActionKind;
    if(a.kind==A::scan || a.kind==A::rescan){const auto result=impl_->scanner.start(a.paths,a.kind==A::rescan);if(result.ok() && a.kind==A::rescan)impl_->retryLoads.store(true);return result;}
    if(a.kind==A::cancel){impl_->scanner.cancel();return {};}
    if(a.kind==A::skipAutomatic){impl_->scanner.skipAutomatic(a.parameter,a.value!=0);return {};}
    if(a.kind==A::favourite){impl_->scanner.favourite(a.parameter,a.value!=0);return {};}
    std::shared_ptr<Node> n;{std::lock_guard lock(impl_->mutex);const auto i=impl_->nodes.find(a.slot);if(i==impl_->nodes.end() || impl_->failures.contains(a.slot)){if(a.kind==A::editor)impl_->progress.editor(a.slot,"EDITOR_FAILED",control::PluginOperationState::failed);return {control::Error::pluginUnavailable};}n=i->second;}
    if(a.kind==A::editor)
    {
        diagnostics::GuiOperation guiOperation("PLUGIN_EDITOR",0,n->operationId,true);
        diagnostics::Operation editorOperation("plugin_load",n->operationId);editorOperation.phase("EDITOR_REQUESTED");impl_->progress.editor(a.slot,"EDITOR_REQUESTED",control::PluginOperationState::running);
        std::unique_ptr<EditorWindow> window;const auto epoch=impl_->editorEpoch;
        {std::lock_guard lock(impl_->mutex);if(!impl_->openingEditors.insert(a.slot).second)return {control::Error::busy};
            const auto found=impl_->editors.find(a.slot);if(found!=impl_->editors.end()){window=std::move(found->second);impl_->editors.erase(found);}}
        struct OpeningGuard{Impl& impl;model::ObjectId id;std::unique_ptr<EditorWindow>& window;
            ~OpeningGuard(){window.reset();std::lock_guard lock(impl.mutex);impl.openingEditors.erase(id);}} guard{*impl_,a.slot,window};
        try
        {
            diagnostics::record("plugin_load","open_editor",{},n->slot.description.key);
            // A plugin may dispatch nested UI callbacks from createEditor(). Do
            // not keep a reference to a map entry across that foreign call.
            guiOperation.phase("NATIVE_EDITOR_CREATE_BEGIN");
            impl_->progress.editor(a.slot,"NATIVE_EDITOR_CREATE",control::PluginOperationState::running);
            if(window && window->instance()!=n)window.reset();
            if(!window)window=std::make_unique<EditorWindow>(n);
            guiOperation.phase("NATIVE_EDITOR_CREATE_OK");
            window->checkpoint("EDITOR_SHOW_REQUESTED");window->setVisible(true);window->toFront(true);window->checkpoint("EDITOR_ACTIVATED",true);bool retain=false;
            {std::lock_guard lock(impl_->mutex);const auto current=impl_->nodes.find(a.slot);
                if(epoch==impl_->editorEpoch && current!=impl_->nodes.end() && current->second==n){impl_->editors[a.slot]=std::move(window);retain=true;}}
            if(!retain){impl_->progress.editor(a.slot,"EDITOR_CANCELLED",control::PluginOperationState::cancelled);return {control::Error::pluginUnavailable};}
            impl_->progress.editor(a.slot,"EDITOR_READY",control::PluginOperationState::completed);diagnostics::record("plugin_load","editor_ready",{},n->slot.description.key);return {};
        }
        catch(const std::exception&){impl_->progress.editor(a.slot,"EDITOR_FAILED",control::PluginOperationState::failed);diagnostics::record("plugin_load","EDITOR_FAILED",{},n->slot.description.key);return {control::Error::pluginUnavailable};}
    }
    if(a.kind!=A::beginWrite && a.kind!=A::updateWrite && a.kind!=A::endWrite)return {control::Error::invalidPlugin};
    const auto index=n->parameterIndex(a.parameter);if(index<0 || !n->info[index].automatable || !std::isfinite(a.value) || a.value<0 || a.value>1)return {control::Error::invalidPluginParameter};
    if(a.kind==A::beginWrite && impl_->commands)
    {
        const auto info=impl_->commands->channelAutomation(n->slot.channel);if(!info.result.ok() || info.info.mode!=model::AutomationMode::write || !impl_->commands->engineTelemetry().playing)return {control::Error::invalidAutomationPoint};
    }
    const auto phase=a.kind==A::beginWrite?1u:a.kind==A::endWrite?3u:2u;return {n->gestures.push({index,a.value,phase,revision})?control::Error::none:control::Error::busy};
}
std::vector<control::PluginWriteResult> Vst3Host::pollWrites()
{
    std::lock_guard lock(impl_->mutex);std::vector<control::PluginWriteResult> completed;
    for(const auto& [id,n]:impl_->nodes)
    {
        WriteRecord r;while(n->records.pop(r))
        {
            if(r.index<0 || static_cast<std::size_t>(r.index)>=n->count)continue;
            if(r.phase==1){control::PluginWriteResult c;c.slot=id;c.parameter=n->info[r.index].id;c.revision=r.revision;impl_->captures[id]=std::move(c);}
            auto i=impl_->captures.find(id);if(i==impl_->captures.end())continue;auto& capture=i->second;
            if(capture.points.size()>=model::maxAutomationPointsPerCurve-2)capture.overflow=true;
            else if(!capture.points.empty() && std::llround(capture.points.back().tick)==std::llround(r.tick))capture.points.back()={r.tick,r.value};else capture.points.push_back({r.tick,r.value});
            if(r.phase==3 || r.phase==4){capture.cancelled=r.phase==4;capture.overflow=capture.overflow || n->overflow.exchange(false);completed.push_back(std::move(capture));impl_->captures.erase(i);}
        }
        if(n->overflow.exchange(false)){const auto i=impl_->captures.find(id);if(i!=impl_->captures.end()){i->second.overflow=true;completed.push_back(std::move(i->second));impl_->captures.erase(i);}}
    }
    return completed;
}
void Vst3Host::timerCallback()
{
    diagnostics::GuiOperation guiOperation("PLUGIN_HOST_TIMER");
    impl_->scanner.acknowledgeUi();
    guiOperation.phase("PLUGIN_DISPOSALS_BEGIN");drainDisposals();guiOperation.phase("PLUGIN_DISPOSALS_OK");
    {std::vector<std::shared_ptr<Node>> nodes;{std::lock_guard lock(impl_->mutex);for(const auto& [id,node]:impl_->nodes)nodes.push_back(node);}for(const auto& node:nodes)node->reportInvalidCallbacks();}
    auto* commands=impl_->commands;if(!commands)return;
    auto slots=commands->pluginSlots();const auto rev=commands->snapshot().revision;
    const auto catalogRevision=impl_->scanner.catalogGeneration();
    if(!impl_->scanner.running() && catalogRevision!=impl_->restoreCatalogGeneration && !commands->audioBuildStatus()->building)
    {
        impl_->restoreCatalogGeneration=catalogRevision;
        const auto catalog=impl_->scanner.entriesView();model::ObjectId retry{};
        if(catalog){std::lock_guard lock(impl_->mutex);for(const auto& s:slots.items)
            if(impl_->failures.contains(s.id) && impl_->failures.at(s.id).missing && std::any_of(catalog->begin(),catalog->end(),[&](const auto& e){return e.metadataValidated && ((!s.classId.empty() && !e.classId.empty())?e.classId==s.classId:e.description.key==s.description.key);})){retry=s.id;break;}}
        if(retry)for(const auto& s:slots.items)if(s.id==retry)
            (void)commands->execute(control::PluginTransaction{{control::RelinkPlugin{s.id,s.description}}});
    }
    for(const auto& [id,slot]:impl_->presetReservations)if(std::none_of(slots.items.begin(),slots.items.end(),[&](const auto& s){return s.id==id;}))slots.items.push_back(slot);
    if(impl_->progressModelRevision!=rev){impl_->progress.model(slots.items);impl_->progressModelRevision=rev;}
    std::vector<std::shared_ptr<Node>> nodes,retired;std::vector<std::unique_ptr<EditorWindow>> editors;
    {std::lock_guard lock(impl_->mutex);auto absent=[&](const auto& item){return std::none_of(slots.items.begin(),slots.items.end(),[&](const auto& s){return s.id==item.first;});};std::erase_if(impl_->failures,absent);std::erase_if(impl_->captures,absent);std::erase_if(impl_->editorGestures,absent);for(auto i=impl_->nodes.begin();i!=impl_->nodes.end();){if(absent(*i)){retired.push_back(std::move(i->second));const auto editor=impl_->editors.find(i->first);if(editor!=impl_->editors.end()){editors.push_back(std::move(editor->second));impl_->editors.erase(editor);}i=impl_->nodes.erase(i);}else{nodes.push_back(i->second);++i;}}}
    editors.clear();retired.clear();
    const auto graph=commands->audioBuildStatus();std::vector<model::ObjectId> ready;for(const auto& n:nodes)ready.push_back(n->slot.id);
    if(!graph->staged)impl_->progress.published(graph->revision,graph->building,graph->error,ready);
    for(const auto& n:nodes)if(!commands->nativePluginNotificationsHeld(n->slot.id) && !impl_->presetReservations.contains(n->slot.id) && n->latencyChanged.exchange(false))(void)commands->execute(control::PluginAction{control::PluginActionKind::capture,n->slot.id});
    const auto stateTime=control::pluginProgressClock();unsigned stateBudget=2;
    for(const auto& n:nodes)
    {
        if(commands->nativePluginNotificationsHeld(n->slot.id) || impl_->presetReservations.contains(n->slot.id))continue;
        if(n->stateChanged.exchange(false))n->captureDue=stateTime+200;
        if(n->captureDue && stateTime>=n->captureDue && stateBudget)
        {--stateBudget;n->captureDue=0;const auto result=commands->execute(control::PluginAction{control::PluginActionKind::capture,n->slot.id});if(result.error==control::Error::busy)n->captureDue=stateTime+200;}
    }
    unsigned commandBudget=16;
    for(const auto& n:nodes)for(std::size_t inspected=0;inspected<std::min<std::size_t>(256,n->count);++inspected)
    {
        if(commandBudget==0 || commands->nativePluginNotificationsHeld(n->slot.id) || impl_->presetReservations.contains(n->slot.id))break;
        const auto i=n->uiCursor++%n->count;
        const auto flags=n->dirty[i].exchange(0);if(!flags)continue;
        if((flags&8) && !(flags&4))n->dirty[i].fetch_or(8);
        const auto& p=n->info[i];const auto value=n->userValues[i].load();const auto channel=commands->channelAutomation(n->slot.channel);
        const auto writing=channel.result.ok() && channel.info.mode==model::AutomationMode::write && commands->engineTelemetry().playing;
        if(writing)
        {
            --commandBudget;
            auto& active=impl_->editorGestures[n->slot.id];if((flags&2) || !active){(void)commands->execute(control::PluginAction{control::PluginActionKind::beginWrite,n->slot.id,{},p.id,value},rev);active=static_cast<int>(i)+1;}
            if(flags&1)(void)commands->execute(control::PluginAction{control::PluginActionKind::updateWrite,n->slot.id,{},p.id,value},rev);
            if(flags&4){(void)commands->execute(control::PluginAction{control::PluginActionKind::endWrite,n->slot.id,{},p.id,value},rev);active=0;}
        }
        else if(flags&1)
        {
            // A native preset may notify thousands of values without gestures.
            // Preserve it in opaque state (captured on save), rather than turn
            // every value into a persistent model override or GUI command.
            const auto slot=std::find_if(slots.items.begin(),slots.items.end(),[&](const auto& s){return s.id==n->slot.id;});
            const bool tracked=slot!=slots.items.end() && std::any_of(slot->parameters.begin(),slot->parameters.end(),[&](const auto& a){return a.id==p.id;});
            if(!(flags&(2|4|8)) && !tracked)continue;
            if(!tracked && slot!=slots.items.end() && slot->parameters.size()>=model::maxStoredPluginParameters)continue;
            --commandBudget;(void)commands->execute(control::PluginTransaction{{control::SetPluginParameter{n->slot.id,p.id,p.name,value}}},commands->snapshot().revision);
        }
    }
}
}
