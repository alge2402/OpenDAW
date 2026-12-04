#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include "SoundFontModulationFixtures.h"
#include "SoundFontAllocationAudit.h"
#include <iostream>
#include <cmath>
#include <stdexcept>
#include <memory>
using namespace opendaw;using K=model::MidiEventKind;
namespace
{
void check(bool b,const std::string& why){if(!b)throw std::runtime_error(why);}
auto load(const std::filesystem::path& path){auto r=instruments::loadSoundFont(path,false);check(bool(r.bank),r.error);return r.bank;}
std::vector<float> render(instruments::SoundFontSynth& synth,int frames)
{
    std::vector<float> result(frames);fontRealtime=true;for(auto& x:result)x=synth.render()[0];fontRealtime=false;
    for(auto x:result)check(std::isfinite(x),"Finite modulated PCM");return result;
}
auto capture(const std::shared_ptr<instruments::SoundFontBank>& bank,int wheel,int program=0,int channel=1,int pitch=60)
{
    instruments::SoundFontSynth synth(bank,0,program);synth.sampleRate(48000);
    fontRealtime=true;synth.midi(K::cc,channel,1,wheel);const auto on=synth.noteOn(1,channel,pitch,100);fontRealtime=false;check(on,"Note-on handled");return render(synth,96000);
}
double difference(const std::vector<float>& a,const std::vector<float>& b)
{check(a.size()==b.size(),"PCM sizes");double delta=0,power=0;for(std::size_t n=0;n<a.size();++n){delta+=std::pow(a[n]-b[n],2);power+=a[n]*a[n];}return std::sqrt(delta/std::max(power,1e-30));}
double depth(const std::vector<float>& pcm)
{
    std::vector<double> crossings,frequencies;
    for(std::size_t n=12000;n<pcm.size();++n)if(pcm[n-1]<0 && pcm[n]>=0)crossings.push_back(double(n-1)-pcm[n-1]/double(pcm[n]-pcm[n-1]));
    for(std::size_t n=1;n<crossings.size();++n)frequencies.push_back(48000/(crossings[n]-crossings[n-1]));
    check(frequencies.size()>100,"Enough measured wave periods");std::sort(frequencies.begin(),frequencies.end());
    return 600*std::log2(frequencies[frequencies.size()*95/100]/frequencies[frequencies.size()*5/100]);
}
void defaults(const std::filesystem::path& dir,const std::filesystem::path& source)
{
    for(bool compressed:{false,true})
    {
        const auto path=dir/(compressed?"wheel.sf3":"wheel.sf2");sfFixtures::write(path,sfModFixtures::font(source,compressed));auto bank=load(path);
        const auto zero=capture(bank,0),half=capture(bank,64),full=capture(bank,127);const auto d0=depth(zero),d64=depth(half),d127=depth(full);
        std::cout<<"compressed="<<compressed<<" depth_cents_0="<<d0<<" depth_cents_64="<<d64<<" depth_cents_127="<<d127<<'\n';
        check(d0<(compressed?10:3) && d64>18 && d64<30 && d127>40 && d127<55 && d127>d64*1.6,"Measured SF2 default vibrato depth follows CC1 0/64/127 (SF3 includes codec period jitter)");
        const auto disabledPath=dir/(compressed?"disabled.sf3":"disabled.sf2");sfFixtures::write(disabledPath,sfModFixtures::font(source,compressed,{},0));auto disabled=load(disabledPath);
        check(zero==capture(disabled,127),"Wheel zero equals explicitly disabled modulation, including SF3 codec artifacts");
        check(capture(bank,0,1)==capture(bank,127,1),"Explicit zero-modulator preset has no forced vibrato");
        instruments::SoundFontSynth a(bank,0,0),b(bank,0,0);a.sampleRate(48000);b.sampleRate(48000);a.noteOn(1,1,60,100);b.noteOn(1,1,60,100);
        check(render(a,12000)==render(b,12000),"Wheel zero preserves existing PCM");
        a.midi(K::cc,1,1,127);check(difference(render(b,12000),render(a,12000))>.01,"Wheel affects an already held note");
        a.silence();a.midi(K::cc,1,1,127);a.midi(K::cc,1,121,0);a.noteOn(2,1,60,100);
        check(std::abs(depth(render(a,96000))-d0)<1,"Reset All Controllers restores unmodulated measured pitch variation");
        a.silence();a.midi(K::cc,1,1,127);a.noteOn(3,1,60,100);render(a,24000);a.midi(K::cc,1,121,0);check(depth(render(a,96000))<d0+3,"Controller reset clears CC1 on an already sounding voice");
        instruments::SoundFontSynth isolated(bank,0,0);isolated.sampleRate(48000);isolated.midi(K::cc,2,1,127);isolated.noteOn(1,1,60,100);check(render(isolated,96000)==zero,"CC1 remains per MIDI channel");
        instruments::SoundFontSynth bend(bank,0,0);bend.sampleRate(48000);bend.midi(K::cc,1,1,127);bend.midi(K::pitchBend,1,0,16383);bend.noteOn(1,1,60,100);check(difference(full,render(bend,96000))>.1,"Pitch bend and CC1 coexist");
        bend.midi(K::programChange,1,0,1);bend.silence();bend.noteOn(2,1,60,100);instruments::SoundFontSynth chosen(bank,0,1);chosen.sampleRate(48000);chosen.midi(K::pitchBend,1,0,16383);chosen.noteOn(2,1,60,100);
        check(render(bend,96000)==render(chosen,96000),"Program change chooses the preset's own modulation behavior");bend.noteOff(2);render(bend,48000);const auto tail=render(bend,4096);check(std::all_of(tail.begin(),tail.end(),[](float x){return x==0;}),"Note-off releases modulated note");
    }
}
void inheritance(const std::filesystem::path& dir,const std::filesystem::path& source)
{
    struct Case{std::optional<int> ig,il,pg,pl;double expected;};
    const std::array<Case,8> cases{{{{},{},{},{},50},{0,{},{},{},0},{200,0,{},{},0},{0,100,{},{},100},{100,{},50,{},150},{100,{},50,0,100},{100,{},50,25,125},{{},{},-50,{},0}}};
    for(std::size_t n=0;n<cases.size();++n)
    {
        const auto& c=cases[n];auto path=dir/"inherit.sf2";sfFixtures::write(path,sfModFixtures::font(source,false,c.ig,c.il,c.pg,c.pl));auto bank=load(path);auto zero=capture(bank,0),full=capture(bank,127);const auto measured=depth(full);
        std::cout<<"case="<<n<<" expected_amount="<<c.expected<<" measured_depth_cents="<<measured<<'\n';
        if(c.expected==0)check(zero==full,"Zero and cancellation overrides must preserve PCM");else check(measured>c.expected*.74 && measured<c.expected*1.1,"Global/local replacement and preset addition");
    }
}
model::ProjectState project(const std::filesystem::path& path,int wheel=127,bool afterOn=false)
{
    model::ProjectState p;p.nextId=10;model::Track track;track.id=1;track.name="CC1";track.instrument={model::InstrumentKind::soundFont,2,0,0};model::MidiClip clip;clip.id=3;clip.name="Wheel";clip.lengthTicks=9600;model::MidiNote note;note.id=4;note.pitch=60;note.velocity=100;note.channel=1;note.lengthTicks=9000;clip.notes.push_back(note);model::MidiEvent event;event.id=5;event.kind=K::cc;event.number=1;event.value=wheel;event.tick=afterOn?480:0;clip.events.push_back(event);track.clips.push_back(clip);p.tracks.push_back(track);p.soundFonts.push_back({2,"CC1 fixture",path.string()});return p;
}
struct Engine
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();std::array<float,256> l{},r{};
    explicit Engine(const model::ProjectState& p,std::shared_ptr<engine::PluginFactory> factory={}){if(factory)audio->setPluginFactory(std::move(factory));check(audio->prepare(48000) && audio->submitProject(std::make_shared<model::ProjectState>(p),1) && audio->waitForGraph(1),"Prepare CC1 engine graph");audio->render(l.data(),r.data(),0);}
    auto render(int frames){std::vector<float> out;out.reserve(frames);while(frames){const auto n=std::min(frames,256);fontRealtime=true;audio->render(l.data(),r.data(),n);fontRealtime=false;out.insert(out.end(),l.begin(),l.begin()+n);frames-=n;}return out;}
};
void pluginRouting()
{
    struct Spy:engine::PluginProcessor
    {
        struct Message{std::uint8_t status{},first{},second{};};std::array<Message,64> events{};std::size_t count{};
        int parameterIndex(const std::string&)const override{return -1;}void parameter(int,double)noexcept override{}
        void midi(std::uint8_t status,std::span<const std::uint8_t> data)noexcept override{if(count<events.size() && !data.empty())events[count++]={status,data[0],data.size()>1?data[1]:std::uint8_t{}};}
        void process(float& l,float& r,const engine::PluginContext&)noexcept override{l=r=0;}void stop()noexcept override{}int latency()const noexcept override{return 0;}
    };
    struct Factory:engine::PluginFactory{std::shared_ptr<Spy> spy=std::make_shared<Spy>();std::shared_ptr<engine::PluginProcessor> create(const model::PluginSlot&,double,std::string&,std::stop_token)override{return spy;}};
    auto p=model::ProjectState{};p.nextId=3;model::Track track;track.id=1;track.name="VST3 CC1 route";p.tracks.push_back(track);
    model::PluginSlot slot;slot.id=2;slot.channel=1;slot.instrument=true;slot.inputs=0;slot.outputs=2;slot.description={"vst3:cc1-qa","CC1 routing spy","OpenDAW QA","cc1-qa.vst3","Instrument",1,true,0,2};p.plugins.push_back(slot);
    auto factory=std::make_shared<Factory>();Engine engine(p,factory);factory->spy->count=0;
    for(int value:{0,64,127}){check(engine.audio->sendLiveMidi(1,0xb0,1,std::uint8_t(value),1),"VST3 input CC1");engine.render(256);}
    check(factory->spy->count==3,"Exactly three CC1 messages reach VST3 processor");
    for(std::size_t n=0;n<3;++n){const auto& e=factory->spy->events[n];check(e.status==0xb0 && e.first==1 && e.second==std::array<int,3>{0,64,127}[n],"VST3 CC1 bytes preserved unchanged");}
}
void engineTest(const std::filesystem::path& dir,const std::filesystem::path& source)
{
    const auto path=dir/"engine.sf2";sfFixtures::write(path,sfModFixtures::font(source));auto p=project(path);Engine a(p),b(project(path,0));a.audio->setPlaying(true);b.audio->setPlaying(true);
    check(difference(b.render(48000),a.render(48000))>.01,"Arranger CC1 is applied to SoundFont audio");check(a.audio->telemetry().unhandledMidiEvents==0,"CC1 is marked handled");
    Engine sought(p),atZero(project(path,0));sought.audio->seek(960);atZero.audio->seek(960);sought.audio->setPlaying(true);atZero.audio->setPlaying(true);
    check(difference(atZero.render(48000),sought.render(48000))>.01,"Seek restores CC1 before chasing a held note");
    check(sought.audio->seek(0),"Seek back");const auto restart=sought.render(24000);Engine fresh(p);fresh.audio->setPlaying(true);check(restart==fresh.render(24000),"Seek restart preserves deterministic CC1 state and phase");
    Engine live(project(path,0)),plain(project(path,0));for(auto* e:{&live,&plain})check(e->audio->sendLiveMidi(1,0x90,60,100,1),"Physical-source input queue Note On");check(live.render(12000)==plain.render(12000),"Live baseline");
    check(live.audio->sendLiveMidi(1,0xb0,1,127,1),"Physical-source CC1 accepted");check(difference(plain.render(24000),live.render(24000))>.01,"Live CC1 changes actual mixer PCM");
    check(live.audio->sendLiveMidi(1,0x80,60,0,1),"Physical-source Note Off");live.render(48000);const auto off=live.render(1024);check(std::all_of(off.begin(),off.end(),[](float x){return x==0;}),"Live note off remains functional");
    check(control::writeProjectFile(dir/"wheel.opendaw",p,p.nextId).ok(),"Save CC1 project");model::ProjectState restored;check(control::readProjectFile(dir/"wheel.opendaw",restored).ok() && restored==p,"CC1 project roundtrip");
}
void real(const std::filesystem::path& path,const std::filesystem::path& dir)
{
    auto bank=load(path);check(std::any_of(bank->presets.begin(),bank->presets.end(),[](auto& p){return p.bank==0 && p.program==73;}),"Reference Flute preset exists");
    auto zero=capture(bank,0,73,1,72),half=capture(bank,64,73,1,72),full=capture(bank,127,73,1,72);
    const auto d64=difference(zero,half),d127=difference(zero,full),distinct=difference(half,full);std::cout<<"reference="<<path.filename().string()<<" bank=0 program=73 note=72 delta_rms_0_64="<<d64<<" delta_rms_0_127="<<d127<<" delta_rms_64_127="<<distinct<<'\n';
    check(d64>.01 && d127>.01 && distinct>.01,"Reference SF2-defined CC1 default modulator changes actual Flute PCM at 0/64/127");
    std::filesystem::create_directories(dir);std::ofstream out(dir/"cc1-measurements.txt");out<<"bank=0 program=73 note=72\ndelta_0_64="<<d64<<"\ndelta_0_127="<<d127<<"\ndelta_64_127="<<distinct<<'\n';
    instruments::SoundFontSynth synth(bank,0,73);synth.sampleRate(48000);synth.noteOn(1,1,72,100);render(synth,24000);synth.midi(K::cc,1,1,127);render(synth,24000);synth.midi(K::pitchBend,1,0,16383);render(synth,24000);synth.midi(K::programChange,1,0,40);check(synth.program(1)==40,"Real bank program change");synth.noteOff(1);render(synth,480000);const auto off=render(synth,4800);check(std::all_of(off.begin(),off.end(),[](float x){return x==0;}),"Real reference Note Off releases after CC1 and bend");
}
}
int main(int argc,char** argv)
{
    try
    {
        std::cout<<std::unitbuf;check(argc==4,"mode, output directory and source directory, or --real bank output directory");const std::string mode=argv[1];
        if(mode=="--real")real(std::filesystem::u8path(argv[2]),std::filesystem::u8path(argv[3]));
        else{const auto dir=std::filesystem::u8path(argv[2]),source=std::filesystem::u8path(argv[3]);std::filesystem::create_directories(dir);if(mode=="defaults")defaults(dir,source);else if(mode=="inheritance")inheritance(dir,source);else if(mode=="engine")engineTest(dir,source);else if(mode=="routing")pluginRouting();else throw std::runtime_error("Unknown test mode");}
        check(fontAllocations==0 && fontFrees==0,"CC1 render and dispatch have no audio-thread heap operations");std::cout<<"PASS CC1 "<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){fontRealtime=false;std::cerr<<"FAIL CC1: "<<e.what()<<'\n';return 1;}
}
