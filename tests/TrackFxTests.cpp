#include <opendaw/bridge/Bridge.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/AudioExport.h>
#include "WaveFixtures.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <mutex>
#include <map>
#include <cstdlib>
#include <new>
#include <utility>
thread_local bool fxRealtime=false;std::atomic<int> fxAlloc{},fxFree{};
void* operator new(std::size_t n){if(fxRealtime)++fxAlloc;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{if(fxRealtime && p)++fxFree;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
namespace
{
using namespace opendaw;using namespace model;using namespace control;using namespace bridge;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
const std::string identity="0123456789ABCDEF0123456789ABCDEF";
PluginDescription description(int latency=0){return {"fx:core:"+std::to_string(latency),"QA affine effect","OpenDAW QA","missing-test.vst3","Fx",latency,false,2,2};}
struct Processor:engine::PluginProcessor
{
    double gain{.5},offset{};int delay{};std::array<std::array<float,2>,32> samples{};int at{};
    int parameterIndex(const std::string& id) const override{return id=="gain"?0:id=="offset"?1:-1;}
    void parameter(int i,double v) noexcept override{if(i==0)gain=v;if(i==1)offset=v;}
    void midi(std::uint8_t,std::span<const std::uint8_t>) noexcept override{}
    void process(float& l,float& r,const engine::PluginContext&) noexcept override{l=float(l*gain*2+offset*.1);r=float(r*gain*2+offset*.1);if(delay){const auto previous=samples[at];samples[at]={l,r};l=previous[0];r=previous[1];at=(at+1)%delay;}}
    void stop() noexcept override{}
    int latency() const noexcept override{return delay;}
};
struct Factory:engine::PluginFactory
{
    std::map<ObjectId,std::pair<PluginSlot,std::shared_ptr<Processor>>> nodes;std::mutex mutex;
    std::shared_ptr<engine::PluginProcessor> create(const PluginSlot& s,double,std::string&,std::stop_token) override{std::lock_guard lock(mutex);auto& node=nodes[s.id];if(node.second && node.first.description==s.description && node.first.state==s.state)return node.second;node.first=s;node.second=std::make_shared<Processor>();node.second->delay=s.description.uid;return node.second;}
    std::shared_ptr<engine::PluginFactory> offlineFactory(bool) override{return std::make_shared<Factory>();}
};
struct Controller:PluginController
{
    mutable unsigned catalogCopies{};std::shared_ptr<const std::vector<PluginEntry>> entries;std::function<void()> duringCapture;
    std::vector<PluginEntry> catalog() const override{++catalogCopies;return entries?*entries:std::vector<PluginEntry>{};}
    std::shared_ptr<const std::vector<PluginEntry>> catalogSnapshot() const override{return entries;}
    std::uint64_t generation() const noexcept override{return 0;}
    std::string scanStatus() const override{return {};}
    Result action(const PluginAction&,std::uint64_t) override{return {};}
    std::vector<PluginStatus> statuses() const override{return {};}
    std::size_t parameterCount(ObjectId) const override{return 0;}
    std::vector<PluginParameterInfo> parameters(ObjectId,std::size_t,std::size_t) const override{return {};}
    std::optional<PluginParameterInfo> parameterInfo(ObjectId,const std::string&) const override{return {};}
    Result capture(ObjectId,std::vector<std::uint8_t>&) override{return {Error::pluginUnavailable};}
    Result capturePresetState(ObjectId,std::vector<std::uint8_t>& out) override{if(duringCapture){auto callback=std::exchange(duringCapture,{});callback();}out={9,8,7,6,5};return {};}
    std::vector<PluginWriteResult> pollWrites() override{return {};}
};
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();
    CommandService api;std::filesystem::path dir;ObjectId track{};std::shared_ptr<Factory> factory=std::make_shared<Factory>();
    explicit Fixture(std::filesystem::path root):api(*audio,root/"instruments",root/"samplers"),dir(std::move(root)){std::filesystem::create_directories(dir);check(audio->prepare(48000),"Prepare");audio->setPluginFactory(factory);track=run(AddTrack{TrackKind::audio,"FX audio"});const auto path=dir/"input.wav";fixtures::wave(path,48000,1,std::vector<float>(48000,.1f));AudioClip clip;clip.name="Constant";clip.sourcePath=fixtures::utf8(path);clip.sourceFrames=48000;clip.sourceSampleRate=48000;clip.sourceChannels=1;clip.lengthTicks=1920;run(AttachAudioClip{track,clip});}
    ObjectId run(const Command& c){const auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
    ObjectId add(int latency=0){return run(PluginTransaction{{LoadPlugin{track,0,false,description(latency),identity}}});}
    void parameter(ObjectId slot,const char* key,double value){run(PluginTransaction{{SetPluginParameter{slot,key,key,value}}});}
    void ready(){check(audio->waitForGraph(api.snapshot().revision,std::chrono::seconds(10)),"Graph ready");audio->render(nullptr,nullptr,0);}
    std::vector<float> render(int frames=2048,bool seek=true){ready();if(seek){run(Stop{});run(Seek{0});audio->render(nullptr,nullptr,0);run(Play{});}std::vector<float> out(frames);std::array<float,256> right{};for(int at=0;at<frames;at+=256)audio->render(out.data()+at,right.data(),std::min(256,frames-at));return out;}
    ProjectState project(){ProjectSaveSnapshot s;check(api.prepareProjectSave(s).ok(),"Snapshot");return *s.project;}
};
void test(const std::string& name,Fixture& f)
{
    if(name=="schemas")
    {
        const auto frozen=juce::JSON::parse(juce::File(OPENDAW_PRE_TRACK_FX_SCHEMAS).loadFileAsString());check(frozen.isArray()&&frozen.size()==144,"144 actual release schemas captured before changes");
        for(const auto& t:*frozen.getArray()){const auto* current=tool(t["name"].toString());check(current && encode(current->schema)==encode(t["inputSchema"]),"Every published schema preserved");}
        for(const auto* name:{"list_track_fx","get_track_fx","list_available_fx_plugins","add_track_fx","remove_track_fx",
            "replace_track_fx","move_track_fx","set_track_fx_bypass","get_track_fx_parameters","get_track_fx_state"})
            check(tool(name)!=nullptr,"Required track FX tool is available");
        int retired=0;for(const auto& t:tools())if(retiredLightGuideTool(t.name))++retired;check(retired==4,"Four disabled LED tools");return;
    }
    if(name=="empty"){auto pcm=f.render();check(f.api.channelEffects(f.track).items.empty() && std::abs(pcm.back()-.1)<1e-6,"Empty chain unity");return;}
    const auto first=f.add();f.parameter(first,"gain",.25);
    if(name=="single"){auto pcm=f.render();check(std::abs(pcm.back()-.05)<1e-6,"Single insert before track fader");f.run(SetTrackMixerParameter{f.track,MixerParameter::volume,.5});pcm=f.render();check(std::abs(pcm.back()-.025)<1e-6,"Gain after insert");return;}
    const auto second=f.add();f.parameter(second,"offset",.5);
    if(name=="capture_reentrant")
    {
        Controller controller;controller.duringCapture=[&]{f.run(SetTempo{123});};f.api.setPluginController(&controller);
        const auto result=f.api.execute(MixerTransaction{{DeleteChannelEffect{f.track,first}}});check(result.error==Error::staleRevision,"Native state capture cannot overwrite a reentrant edit");
        check(f.api.snapshot().project.tempoBpm==123 && f.api.channelEffects(f.track).items.size()==2,"Nested edit preserved; stale FX removal rejected atomically");f.api.setPluginController(nullptr);return;
    }
    if(name=="catalog_snapshot")
    {
        Controller controller;PluginEntry entry;entry.description=description();entry.classId=identity;entry.metadataValidated=true;controller.entries=std::make_shared<const std::vector<PluginEntry>>(std::vector<PluginEntry>{entry});f.api.setPluginController(&controller);
        f.parameter(first,"gain",.3);check(controller.catalogCopies==0,"Parameter edits never copy the plugin catalog");
        const auto added=f.run(PluginTransaction{{LoadPlugin{f.track,0,false,description()}}});check(controller.catalogCopies==0,"New assignments use shared scanner snapshot");
        const auto slots=f.api.pluginSlots().items;const auto found=std::find_if(slots.begin(),slots.end(),[&](const auto& s){return s.id==added;});check(found!=slots.end() && found->classId==identity,"Snapshot FUID attached to new assignment");f.api.setPluginController(nullptr);return;
    }
    if(name=="monitoring")
    {
        f.audio->setAudioInputCount(2);check(f.api.configureAudioRecording(f.track,0,2,true).ok(),"Use existing input monitor route");f.ready();f.run(Stop{});
        std::array<float,256> inputL{},inputR{},left{},right{};inputL.fill(.2f);inputR.fill(.4f);const float* inputs[]{inputL.data(),inputR.data()};
        fxRealtime=true;f.audio->render(left.data(),right.data(),256,inputs,2);fxRealtime=false;
        check(std::abs(left.back()-.15)<1e-6 && std::abs(right.back()-.25)<1e-6,"Stopped input monitoring passes through both ordered FX before mixer");check(fxAlloc==0 && fxFree==0,"Monitoring performs no host callback allocations");return;
    }
    if(name=="multiple"||name=="reorder"||name=="realtime")
    {
        auto pcm=f.render();check(std::abs(pcm.back()-.1)<1e-6,"Serial affine composition");auto node=f.factory->nodes.at(first).second;
        f.run(MixerTransaction{{MoveChannelEffect{f.track,second,0}}});f.ready();fxRealtime=true;std::array<float,256> l{},r{};f.audio->render(l.data(),r.data(),256);fxRealtime=false;
        check(fxAlloc==0 && fxFree==0,"No allocations/destruction on graph adoption");check(f.factory->nodes.at(first).second==node,"Reordering reuses instance");check(std::abs(l.back()-.075)<1e-6,"Reorder changes actual serial DSP order");
        f.run(Undo{});pcm=f.render();check(std::abs(pcm.back()-.1)<1e-6,"Undo reorders render graph");f.run(Redo{});pcm=f.render();check(std::abs(pcm.back()-.075)<1e-6,"Redo reorders render graph");
        if(name=="realtime"){const auto start=std::chrono::steady_clock::now();for(int i=0;i<300;++i){fxRealtime=true;f.audio->render(l.data(),r.data(),256);fxRealtime=false;}check(std::chrono::steady_clock::now()-start<std::chrono::seconds(2),"Bounded callback budget for 300 blocks");check(fxAlloc==0 && fxFree==0,"No allocations/frees in sustained callback");}return;
    }
    if(name=="bypass")
    {
        f.render();f.run(PluginTransaction{{EnablePlugin{first,false}}});auto slots=f.api.channelEffects(f.track).items;check(slots[0].bypassed,"Runtime enable updates GUI bypass");
        auto pcm=f.render(1024,false);check(pcm.front()>.099 && pcm.front()<.102 && std::abs(pcm.back()-.15)<1e-6,"5 ms smooth bypass at active graph swap");
        f.run(MixerTransaction{{EditChannelEffect{f.track,first,slots[0].name,slots[0].identifier,false}}});check(f.api.pluginSlots().items[0].enabled,"GUI bypass updates plugin enabled");pcm=f.render(1024,false);check(std::abs(pcm.back()-.1)<1e-6,"Host bypass restores wet path");return;
    }
    if(name=="duplicates"||name=="automation"||name=="curves")
    {
        f.parameter(second,"gain",.75);f.parameter(second,"offset",0);
        for(unsigned shape=0;shape<automationCurveTypeCount;++shape)
        {
            const auto type=static_cast<AutomationCurveType>(shape);
            f.run(PluginTransaction{{SetPluginCurve{first,"gain",true,true,{{0,0,.1,type},{0,960,.9}}},SetPluginCurve{second,"gain",true,true,{{0,0,.9},{0,960,.3}}}}});
            const auto pcm=f.render(24000);const auto points=f.api.pluginPoints(first,"gain").items;const auto other=f.api.pluginPoints(second,"gain").items;
            for(int at:{2500,6000,15000,21000}){const double tick=at/25.;const auto g1=automationValue({true,points},AutomationTarget::volume,tick,0),g2=automationValue({true,other},AutomationTarget::volume,tick,0);check(std::abs(pcm[at]-.4*g1*g2)<1e-6,"Two same-class instances follow independent shaped curves");}
            f.run(MixerTransaction{{MoveChannelEffect{f.track,first,1}}});check(f.api.pluginPoints(first,"gain").items==points && f.api.pluginPoints(second,"gain").items==other,"Reorder preserves point IDs and curve ownership");f.run(Undo{});
        }return;
    }
    if(name=="replace"||name=="remove"||name=="undo_state")
    {
        f.run(PluginTransaction{{SetPluginCurve{first,"gain",true,true,{{0,0,.2},{0,960,.8}}},SetPluginState{first,{1,2,3}}}});
        const auto points=f.api.pluginPoints(first,"gain").items;Controller controller;if(name=="undo_state")f.api.setPluginController(&controller);
        ObjectId replacement{};if(name=="replace")replacement=f.run(PluginTransaction{{LoadPlugin{f.track,first,false,description(),identity}}});else f.run(MixerTransaction{{DeleteChannelEffect{f.track,first}}});
        check(!f.api.pluginPoints(first,"gain").result.ok(),"Old automation ID cannot reach replacement");if(replacement)check(replacement!=first && f.api.channelEffects(f.track).items[0].id==replacement && f.api.pluginPoints(replacement,"gain").items.empty(),"Fresh instance preserves chain position without automation retargeting");
        f.run(Undo{});check(f.api.pluginPoints(first,"gain").items==points,"Undo restores automation identity and shape");
        check(f.api.pluginState(first).items==(name=="undo_state"?std::vector<std::uint8_t>{9,8,7,6,5}:std::vector<std::uint8_t>{1,2,3}),"Undo restores captured opaque native state");f.run(Redo{});check(!f.api.pluginPoints(first,"gain").result.ok(),"Redo removes old target");f.api.setPluginController(nullptr);return;
    }
    if(name=="persistence"||name=="missing"||name=="compatibility")
    {
        f.run(PluginTransaction{{SetPluginState{first,{0,255,2,4}},SetPluginCurve{first,"gain",true,true,{{0,0,.2,AutomationCurveType::sCurve},{0,960,.8}}},EnablePlugin{second,false}}});f.run(MixerTransaction{{MoveChannelEffect{f.track,second,0}}});
        auto p=f.project();check(writeProjectFile(f.dir/"fx.opendaw",p,p.nextId).ok(),"Write full FX chain");ProjectState restored;check(readProjectFile(f.dir/"fx.opendaw",restored).ok()&&restored==p,"State, class, order, bypass, all point IDs survive reload");
        f.audio->setPluginFactory({});check(f.api.installLoadedProject(f.dir/"fx.opendaw",std::make_shared<ProjectState>(restored),f.api.snapshot().revision).ok(),"Load unavailable placeholders");f.ready();check(f.api.pluginState(first).items==std::vector<std::uint8_t>({0,255,2,4}) && f.api.pluginSlots().items[0].classId==identity,"Missing plugin state not discarded or substituted");
        check(f.audio->buildStatus()->warnings.size()==2,"Explicit unavailable runtime status");
        if(name=="compatibility"){ProjectState old;check(readProjectFile(std::filesystem::path(OPENDAW_FIXTURES)/"pre-lightguide-removal-project-v19.opendaw",old).ok(),"Old v19 project readable");check(validProject(old),"Old project remains valid");}return;
    }
    if(name=="bus")
    {
        const auto revision=f.api.snapshot().revision;auto bad=description();bad.instrument=true;check(!f.api.execute(PluginTransaction{{LoadPlugin{f.track,0,false,bad}}}).ok(),"Instrument rejected as effect");bad=description();bad.inputs=0;check(f.api.execute(PluginTransaction{{LoadPlugin{f.track,0,false,bad}}}).error==Error::unsupportedPluginBus,"No input rejected");bad.inputs=8;check(!f.api.execute(PluginTransaction{{LoadPlugin{f.track,0,false,bad}}}).ok(),"Multichannel bus rejected");check(f.api.snapshot().revision==revision,"Invalid bus leaves graph state unchanged");auto mono=description();mono.inputs=mono.outputs=1;check(f.api.execute(PluginTransaction{{LoadPlugin{f.track,0,false,mono}}}).ok(),"Mono bus model accepted");return;
    }
    if(name=="latency")
    {
        f.run(PluginTransaction{{RemovePlugin{first},RemovePlugin{second}}});const auto a=f.add(8),b=f.add(16);f.parameter(a,"gain",.5);f.parameter(b,"gain",.5);
        const auto clean=f.run(AddTrack{TrackKind::audio,"Parallel dry"});auto source=f.api.audioClips(f.track).items[0];source.id=0;f.run(AttachAudioClip{clean,source});const auto master=f.run(PluginTransaction{{LoadPlugin{0,0,false,description(4),identity}}});f.parameter(master,"gain",.5);
        const auto pcm=f.render();for(int i=0;i<28;++i)check(pcm[i]==0,"Both tracks aligned to chain plus master latency");check(std::abs(pcm[28]-.2)<1e-6,"Serial delays sum; master applied once");
        auto p=f.project();engine::AudioExportOptions options;options.path=f.dir/("latency-"+juce::Uuid().toString().toStdString()+".wav");options.encoding=engine::WaveEncoding::float32;Factory offline;auto result=engine::exportAudio(p,options,&offline);check(result.ok,"Latency-aware offline render");const auto decoded=engine::readWaveFile(options.path);check(decoded.audio && std::abs(decoded.audio->samples[0]-.2)<1e-6,"Offline export trims summed latency exactly");return;
    }
    if(name=="limits")
    {
        while(f.api.channelEffects(f.track).items.size()<maxMasterEffects)f.add();const auto revision=f.api.snapshot().revision;check(f.api.execute(PluginTransaction{{LoadPlugin{f.track,0,false,description(),identity}}}).error==Error::limitExceeded,"Existing 32-insert resource limit enforced");check(f.api.snapshot().revision==revision,"Limit failure atomic");const auto old=f.api.channelEffects(f.track).items.front().id;check(f.api.execute(PluginTransaction{{LoadPlugin{f.track,old,false,description(),identity}}}).ok(),"Replacement allowed at existing chain limit");return;
    }
    throw std::runtime_error("Unknown FX core test");
}
}
int main(int argc,char** argv)
{
    try{check(argc==3,"Mode and directory");Fixture fixture(std::filesystem::u8path(argv[2]));test(argv[1],fixture);std::cout<<"PASS track FX "<<argv[1]<<'\n';return 0;}catch(const std::exception& e){fxRealtime=false;std::cerr<<"FAIL track FX: "<<e.what()<<'\n';return 1;}
}
