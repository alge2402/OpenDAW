#include <opendaw/engine/AudioEngine.h>
#include "WaveFixtures.h"
#include <atomic>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <new>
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
    std::shared_ptr<engine::PluginProcessor> create(const model::PluginSlot& s,double,std::string&,std::stop_token) override{auto p=std::make_shared<Processor>();p->instrument=s.instrument;p->delay=s.description.uid==8?8:0;return p;}
};
int main(int argc,char** argv)
{
    try
    {
        check(argc==2,"directory");const std::filesystem::path dir=argv[1];std::filesystem::create_directories(dir);const auto wave=dir/"pdc.wav";fixtures::wave(wave,48000,1,std::vector<float>(20000,.1f));
        auto p=std::make_shared<model::ProjectState>();p->nextId=20;for(model::ObjectId id:{1,2}){model::Track t;t.id=id;t.kind=model::TrackKind::audio;t.name="Audio";model::AudioClip c;c.id=id+2;c.name="Constant";c.sourcePath=fixtures::utf8(wave);c.sourceFrames=20000;c.sourceOffsetFrames=8190;c.sourceLengthFrames=4096;c.sourceSampleRate=48000;c.sourceChannels=1;c.lengthTicks=*model::audioDurationTicks(4096,48000,120);t.audioClips.push_back(c);p->tracks.push_back(t);}
        p->tracks[0].effects.push_back({5,"Gain","vst3",false});model::PluginSlot slot;slot.id=5;slot.channel=1;slot.description={"vst3:fake","Core test processor","OpenDAW QA","core-fixture.vst3","Fx",8,false,2,2};slot.parameters.push_back({"gain","Gain",.5,{}});p->plugins.push_back(slot);check(model::validProject(*p),"Valid fixture");
        auto engine=std::make_unique<engine::AudioEngine>(engine::StreamingConfig{8*1024*1024,0});engine->setPluginFactory(std::make_shared<Factory>());engine->prepare(48000);check(engine->submitProject(p,1) && engine->waitForGraph(1),"Worker prepares plugin abstraction");std::array<float,1024> l{},r{};
        engine->render(l.data(),r.data(),0);engine->setPlaying(true);pluginRealtime=true;engine->render(l.data(),r.data(),1024);pluginRealtime=false;
        check(rtAlloc.load()==0 && rtFree.load()==0,"No host allocations/frees in callback including graph adoption and plugin routing");check(std::all_of(l.begin(),l.begin()+8,[](float x){return x==0;}),"Parallel tracks both delayed by PDC");check(std::abs(l[8]-.15f)<1e-6,"Delayed effect and dry track sum aligned");
        // Same immutable graph, another device block division must produce identical samples.
        engine->seek(0);engine->render(l.data(),r.data(),0);std::array<float,1024> split{};for(int n=0;n<4;++n)engine->render(split.data()+n*256,r.data(),256);check(std::abs(split[100]-.15f)<1e-6,"Device block boundaries do not affect processing");
        auto changed=std::make_shared<model::ProjectState>(*p);changed->tracks[0].effects[0].bypassed=true;check(engine->submitProject(changed,2) && engine->waitForGraph(2),"Prepared graph swap");pluginRealtime=true;engine->render(l.data(),r.data(),1024);pluginRealtime=false;check(rtAlloc.load()==0 && rtFree.load()==0,"No callback destruction on graph swap");check(std::abs(l.back()-.2f)<1e-6,"Bypass aligned dry path");
        engine->setPlaying(false);engine->render(l.data(),r.data(),32);engine->suspend();engine->shutdown();engine->shutdown();std::cout<<"Plugin abstraction / PDC / real PCM / bypass / RT allocation / graph swap / idempotent shutdown passed\n";return 0;
    }catch(const std::exception& e){pluginRealtime=false;std::cerr<<e.what()<<'\n';return 1;}
}
