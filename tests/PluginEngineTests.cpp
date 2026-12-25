#include <opendaw/engine/AudioEngine.h>
#include "WaveFixtures.h"
#include <atomic>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <cmath>
#include <new>
#include <thread>
thread_local bool pluginRealtime=false;std::atomic<int> rtAlloc{},rtFree{};
void* operator new(std::size_t n){if(pluginRealtime)++rtAlloc;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{if(pluginRealtime && p)++rtFree;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
using namespace opendaw;
static void check(bool ok,const char* s){if(!ok)throw std::runtime_error(s);}
struct Processor:engine::PluginProcessor
{
    bool instrument{},gate{};double gain{.5};int delay{},at{};std::array<std::array<float,2>,8> samples{};
    int parameterIndex(const std::string& id) const override{return id=="gain"?0:-1;}
    void parameter(int i,double value) noexcept override{if(i==0)gain=value;}
    void midi(std::uint8_t status,std::span<const std::uint8_t> data) noexcept override{if((status&0xf0)==0x90)gate=data.size()>1 && data[1];if((status&0xf0)==0x80 || (status&0xf0)==0xb0 && data.size()>1 && data[0]==123)gate=false;}
    void process(float& l,float& r,const engine::PluginContext&) noexcept override{l=static_cast<float>((instrument?(gate?.1:0):l)*gain);r=static_cast<float>((instrument?(gate?.1:0):r)*gain);if(delay){const auto old=samples[at];samples[at]={l,r};l=old[0];r=old[1];at=(at+1)%delay;}}
    void stop() noexcept override{gate=false;}
    int latency() const noexcept override{return delay;}
};
struct Factory:engine::PluginFactory
{
    std::atomic<int> instances{},failures{};
    std::atomic<bool> release{};
    std::shared_ptr<engine::PluginProcessor> create(const model::PluginSlot& s,double,std::string& error,std::stop_token stop) override
    {
        if(s.description.uid==9)
        {
            ++failures;
            while(!release.load() && !stop.stop_requested())std::this_thread::sleep_for(std::chrono::milliseconds(1));
            error="Test slot timed out";
            return {};
        }
        ++instances;
        auto p=std::make_shared<Processor>();p->instrument=s.instrument;p->delay=s.description.uid==8?8:0;return p;
    }
};
struct StopProcessor final:engine::PluginProcessor
{
    explicit StopProcessor(bool effect):effect(effect){}
    bool effect{},gate{},stoppedContext{};
    float tail{};
    unsigned released{};
    int parameterIndex(const std::string&) const override{return -1;}
    void parameter(int,double) noexcept override{}
    void midi(std::uint8_t status,std::span<const std::uint8_t> data) noexcept override
    {
        if((status&0xf0)==0x90 && data[1])gate=true;
        if((status&0xf0)==0x80){gate=false;++released;}
    }
    void process(float& l,float& r,const engine::PluginContext& context) noexcept override
    {
        stoppedContext=!context.playing;
        if(effect){if(l!=0)tail=l;l=r=tail;}
        else l=r=gate?.25f:0.f;
    }
    void stop() noexcept override{}
    int latency() const noexcept override{return 0;}
};
struct StopFactory final:engine::PluginFactory
{
    std::shared_ptr<StopProcessor> synth=std::make_shared<StopProcessor>(false),effect=std::make_shared<StopProcessor>(true);
    std::shared_ptr<engine::PluginProcessor> create(const model::PluginSlot& slot,double,std::string&,std::stop_token) override
    {return slot.instrument?synth:effect;}
};
struct PcmStats
{
    float peak{};
    double energy{};
    unsigned nonzero{},last{};
    void add(float left,float right,unsigned frame)
    {
        peak=std::max({peak,std::abs(left),std::abs(right)});
        energy+=double(left)*left+double(right)*right;
        nonzero+=unsigned(left!=0)+unsigned(right!=0);
        if(left!=0 || right!=0)last=frame+1;
    }
    void print(const char* label,unsigned frames) const
    {std::cout<<label<<" peak="<<peak<<" rms="<<std::sqrt(energy/(2*frames))<<" nonzero="<<nonzero<<" last_ms="<<last/48.0<<std::endl;}
};
static void transportStop()
{
    auto project=std::make_shared<model::ProjectState>();project->nextId=8;
    model::Track track;track.id=1;track.name="Stop regression";
    model::MidiClip clip;clip.id=2;clip.name="Held note";clip.lengthTicks=1920;
    model::MidiNote note;note.id=3;note.pitch=60;note.velocity=100;note.channel=2;note.lengthTicks=1920;
    clip.notes.push_back(note);track.clips.push_back(clip);project->tracks.push_back(track);
    model::PluginSlot slot;slot.id=4;slot.channel=1;slot.instrument=true;slot.inputs=0;
    slot.description={"vst3:stop-synth","Held fixture","OpenDAW QA","fixture.vst3","Instrument",1,true,0,2};
    project->plugins.push_back(slot);
    slot={};slot.id=5;slot.description={"vst3:stop-fx","Tail fixture","OpenDAW QA","fixture.vst3","Fx",2,false,2,2};
    project->master.effects.push_back({5,"Tail fixture","vst3",false});project->plugins.push_back(slot);
    check(model::validProject(*project),"Valid transport stop fixture");
    auto factory=std::make_shared<StopFactory>();auto audio=std::make_unique<engine::AudioEngine>();
    audio->setPluginFactory(factory);check(audio->prepare(48000),"Prepare stop fixture");
    check(audio->submitProject(project,1) && audio->waitForGraph(1),"Prepare stop graph");
    std::array<float,256> l{},r{};
    auto measure=[&](unsigned blocks)
    {
        PcmStats stats;
        for(unsigned block=0;block<blocks;++block)
        {
            pluginRealtime=true;audio->render(l.data(),r.data(),int(l.size()));pluginRealtime=false;
            for(unsigned i=0;i<l.size();++i)stats.add(l[i],r[i],block*unsigned(l.size())+i);
        }
        return stats;
    };
    audio->setPlaying(true);
    const auto before=measure(4);before.print("before",1024);
    check(before.peak>.1 && factory->synth->gate,"Playback has real PCM and an active instrument note");
    audio->setPlaying(false);
    const auto after=measure(24);after.print("after",6144);
    std::cout<<"released="<<factory->synth->released<<" active="<<audio->telemetry().activeVoices<<std::endl;
    check(after.last<=4800,"Plugin track and master effect must be silent within 100 ms");
    check(factory->synth->released==1 && !factory->synth->gate && factory->synth->stoppedContext,"Plugin receives its note off and stopped context");
    check(measure(1).nonzero==0,"No old buffers after stop");
    check(rtAlloc==0 && rtFree==0,"Transport stop stays allocation-free");
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==2,"directory");transportStop();const std::filesystem::path dir=argv[1];std::filesystem::create_directories(dir);const auto wave=dir/"pdc.wav";fixtures::wave(wave,48000,1,std::vector<float>(20000,.1f));
        auto p=std::make_shared<model::ProjectState>();p->nextId=20;for(model::ObjectId id:{1,2}){model::Track t;t.id=id;t.kind=model::TrackKind::audio;t.name="Audio";model::AudioClip c;c.id=id+2;c.name="Constant";c.sourcePath=fixtures::utf8(wave);c.sourceFrames=20000;c.sourceOffsetFrames=8190;c.sourceLengthFrames=4096;c.sourceSampleRate=48000;c.sourceChannels=1;c.lengthTicks=*model::audioDurationTicks(4096,48000,120);t.audioClips.push_back(c);p->tracks.push_back(t);}
        p->tracks[0].effects.push_back({5,"Gain","vst3",false});model::PluginSlot slot;slot.id=5;slot.channel=1;slot.description={"vst3:fake","Core test processor","OpenDAW QA","core-fixture.vst3","Fx",8,false,2,2};slot.parameters.push_back({"gain","Gain",.5,{}});p->plugins.push_back(slot);check(model::validProject(*p),"Valid fixture");
        auto engine=std::make_unique<engine::AudioEngine>(engine::StreamingConfig{8*1024*1024,0});auto factory=std::make_shared<Factory>();engine->setPluginFactory(factory);engine->prepare(48000);check(engine->submitProject(p,1) && engine->waitForGraph(1),"Worker prepares plugin abstraction");std::array<float,1024> l{},r{};
        engine->render(l.data(),r.data(),0);engine->setPlaying(true);pluginRealtime=true;engine->render(l.data(),r.data(),1024);pluginRealtime=false;
        check(rtAlloc.load()==0 && rtFree.load()==0,"No host allocations/frees in callback including graph adoption and plugin routing");check(std::all_of(l.begin(),l.begin()+8,[](float x){return x==0;}),"Parallel tracks both delayed by PDC");check(std::abs(l[8]-.15f)<1e-6,"Delayed effect and dry track sum aligned");
        // Same immutable graph, another device block division must produce identical samples.
        engine->seek(0);engine->render(l.data(),r.data(),0);std::array<float,1024> split{};for(int n=0;n<4;++n)engine->render(split.data()+n*256,r.data(),256);check(std::abs(split[100]-.15f)<1e-6,"Device block boundaries do not affect processing");
        auto changed=std::make_shared<model::ProjectState>(*p);changed->tracks[0].effects[0].bypassed=true;check(engine->submitProject(changed,2) && engine->waitForGraph(2),"Prepared graph swap");pluginRealtime=true;engine->render(l.data(),r.data(),1024);pluginRealtime=false;check(rtAlloc.load()==0 && rtFree.load()==0,"No callback destruction on graph swap");check(std::abs(l.back()-.2f)<1e-6,"Bypass aligned dry path");
        check(factory->instances==1,"Bypass and immutable graph publication reuse the processor");
        auto blocked=std::make_shared<model::ProjectState>(*changed);
        auto failedSlot=slot;failedSlot.id=6;failedSlot.description.uid=9;
        blocked->tracks[0].effects.push_back({6,"Slow","vst3",false});
        blocked->plugins.push_back(failedSlot);
        check(engine->submitProject(blocked,3),"Queue a slow independent slot");
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        auto waitActive=[&](std::uint64_t revision)
        {
            while(std::chrono::steady_clock::now()<until)
            {
                engine->render(l.data(),r.data(),1);
                if(engine->telemetry().activeRevision==revision)return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return false;
        };
        check(waitActive(3),"Pending plugin does not prevent publishing the render plan");
        auto edit=std::make_shared<model::ProjectState>(*blocked);
        edit->tracks[1].mixer.volume=.45;
        check(engine->submitProject(edit,4) && waitActive(4),"Unrelated edits publish during a slow plugin load");
        factory->release=true;
        check(engine->waitForGraph(4) && factory->failures==1,"Superseding render plans do not cancel the slot load");
        check(engine->submitProject(edit,5) && engine->waitForGraph(5),"Publish after a slot failure");
        check(factory->instances==1 && factory->failures==1,"Failed slot is retained without reloading");
        engine::PreparedAsset retry;retry.retryPlugins.push_back(6);
        check(engine->submitProject(edit,6,std::move(retry)) && engine->waitForGraph(6),"Only the selected slot is retried");
        check(factory->instances==1 && factory->failures==2,"Exactly one controlled retry");
        engine->setPlaying(false);engine->render(l.data(),r.data(),32);engine->suspend();engine->shutdown();engine->shutdown();std::cout<<"Plugin abstraction / PDC / real PCM / bypass / RT allocation / graph swap / idempotent shutdown passed\n";return 0;
    }catch(const std::exception& e){pluginRealtime=false;std::cerr<<e.what()<<'\n';return 1;}
}
