#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/model/Diagnostics.h>
#include "SoundFontFixtures.h"
#include "SamplerFixtures.h"
#include <iostream>
#include <thread>
#include <cstdlib>
#include <atomic>
#include <fstream>
#include <new>
thread_local bool keyboardRealtime=false;
std::atomic<unsigned> keyboardAllocations{},keyboardFrees{};
void* operator new(std::size_t n){if(keyboardRealtime)++keyboardAllocations;if(auto p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{if(p && keyboardRealtime)++keyboardFrees;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Event{ObjectId track{};int status{},a{},b{};};
struct Sink:engine::MidiSink
{
    std::array<Event,32768> events{};std::size_t count{};
    void processMidi(const engine::MidiOutput& m) noexcept override{if(count<events.size() && !m.data.empty())events[count++]={m.trackId,m.status,m.data[0],m.data.size()>1?m.data[1]:0};}
    int matches(ObjectId t,int kind,int a=-1,int b=-1,int channel=-1)const{int n=0;for(std::size_t i=0;i<count;++i){const auto& e=events[i];if((!t || e.track==t) && (e.status&0xf0)==kind && (a<0 || e.a==a) && (b<0 || e.b==b) && (channel<0 || (e.status&15)+1==channel))++n;}return n;}
};
struct F
{
    Sink sink;std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();std::unique_ptr<CommandService> api;
    std::filesystem::path dir;std::array<float,256> l{},r{};
    explicit F(std::filesystem::path d):dir(std::move(d)/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())){std::filesystem::create_directories(dir);check(audio->setMidiSink(&sink),"MIDI sink");check(audio->prepare(48000),"Prepare");api=std::make_unique<CommandService>(*audio,dir/"instruments",dir/"samplers");KeyboardCommand c;c.enabled=true;command(c);ready();}
    ObjectId command(const Command& c){auto r=api->execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
    void ready(){check(audio->waitForGraph(api->snapshot().revision),"Graph ready");audio->render(l.data(),r.data(),0);}
    void render(int blocks=1){for(int i=0;i<blocks;++i)audio->render(l.data(),r.data(),256);}
    KeyboardZone zone(int low=0,int high=127){KeyboardCommand c;c.action=KeyboardCommand::Action::create;c.zone.name="Zone "+std::to_string(api->keyboardPerformance().zones.size()+1);c.zone.low=low;c.zone.high=high;command(c);ready();return api->keyboardPerformance().zones.back();}
    void update(KeyboardZone z){KeyboardCommand c;c.action=KeyboardCommand::Action::update;c.zone=z;command(c);ready();}
    void midi(int status,int a,int b=0,int source=0){check(api->sendLiveMidi(0,std::uint8_t(status),std::uint8_t(a),std::uint8_t(b),std::uint8_t(source)),"Performance input accepted");render();}
    void clear(){sink.count=0;}
};
void run(const std::string& mode,F& f)
{
    auto a=f.zone();f.clear();
#ifdef _WIN32
    if(mode=="legacy_led_settings")
    {
        const auto fixtures=std::filesystem::u8path(OPENDAW_REMOVAL_FIXTURES);
        const std::string legacy="OPENDAW_LIGHT_GUIDE_1\n1 1 1 4 44 24 52 16 4 \"retired-path\"\n";
        {std::ofstream file(f.dir/"s61-light-guide.txt",std::ios::binary);file<<legacy;}
        ProjectState old;
        check(readProjectFile(fixtures/"pre-lightguide-removal-project-v19.opendaw",old).ok(),"Actual pre-removal project remains readable");
        check(old.keyboard.zones.size()==2 && old.keyboard.zones.front().transpose==7 && old.keyboard.zones.front().octave==-1,"Old performance routing preserved");
        check(writeProjectFile(f.dir/"roundtrip.opendaw",old,old.nextId).ok(),"Save legacy project after LED removal");
        ProjectState roundtrip;
        check(readProjectFile(f.dir/"roundtrip.opendaw",roundtrip).ok() && roundtrip.keyboard==old.keyboard && roundtrip.arranger==old.arranger,"Performance and Arranger survive project roundtrip");
        const auto presets=f.api->performancePresetDirectory();std::filesystem::create_directories(presets);
        std::filesystem::copy_file(fixtures/"pre-lightguide-removal-performance-v19.opendaw-performance",presets/"Legacy.opendaw-performance");
        f.command(PerformancePreset{PerformancePreset::Action::load,"Legacy"});f.ready();
        check(f.api->keyboardPerformance().zones.size()==2 && f.api->keyboardPerformance().zones.front().transpose==7,"Actual pre-removal preset loads both layers");
        const auto keyboard=f.api->keyboardPerformance();const auto arranger=f.api->arrangerSettings();
        f.command(PerformancePreset{PerformancePreset::Action::save,"Preserved"});
        f.command(PerformancePreset{PerformancePreset::Action::load,"Preserved"});f.ready();
        check(f.api->keyboardPerformance().zones==keyboard.zones && f.api->arrangerSettings()==arranger,"Preset re-save retains musical settings");
        f.clear();f.midi(0x90,60,100);f.midi(0x80,60,42);f.midi(0xe0,0,96);f.midi(0xb0,1,99);f.midi(0xb0,64,127);f.midi(0xb0,64,0);
        check(f.sink.matches(0,0x90)==2 && f.sink.matches(0,0x80)==2 && f.sink.matches(0,0xe0)==2 && f.sink.matches(0,0xb0,1,99)==2 && f.sink.matches(0,0xb0,64,0)==2,"Both restored layers retain notes, wheels and sustain");
        std::ifstream file(f.dir/"s61-light-guide.txt",std::ios::binary);const std::string bytes((std::istreambuf_iterator<char>(file)),{});
        check(bytes==legacy,"Legacy LED settings are ignored, never rewritten/deleted");
    }
    else
#endif
    if(mode=="single"){f.midi(0x90,60,100);check(f.sink.matches(a.trackId,0x90,60,100)==1,"Single raw MIDI pitch");f.midi(0x80,60,42);check(f.sink.matches(a.trackId,0x80,60,42)==1,"Release velocity");}
    else if(mode=="split")
    {a.high=59;f.update(a);auto b=f.zone(60);f.clear();for(int n:{0,59,60,127})f.midi(0x90,n,100);check(f.sink.matches(a.trackId,0x90)==2 && f.sink.matches(b.trackId,0x90)==2,"Inclusive/exclusive split boundaries");}
    else if(mode=="layers" || mode=="overlap" || mode=="simultaneous")
    {auto b=f.zone(mode=="overlap"?60:0,mode=="overlap"?72:127);auto c=f.zone();auto d=f.zone();f.clear();for(int n:{60,64,67})f.midi(0x90,n,99);check(f.sink.matches(0,0x90)==12,"Four layers times chord");for(int n:{60,64,67})f.midi(0x80,n,0);check(f.sink.matches(0,0x80)==12,"All four destinations receive exact offs");check(f.api->snapshot().trackCount==4,"Key presses never create tracks");}
    else if(mode=="velocity")
    {a.velocityLow=50;a.velocityHigh=100;a.curve=VelocityCurve::fixed;a.fixedVelocity=77;f.update(a);f.clear();f.midi(0x90,59,49);f.midi(0x90,60,50);f.midi(0x90,61,101);check(f.sink.matches(0,0x90)==1 && f.sink.matches(a.trackId,0x90,60,77)==1,"Velocity filter and fixed curve");a.curve=VelocityCurve::soft;check(keyboardVelocity(a,64)>64,"Soft curve");a.curve=VelocityCurve::hard;check(keyboardVelocity(a,64)<64,"Hard curve");}
    else if(mode=="transpose" || mode=="octave")
    {a.transpose=mode=="transpose"?7:0;a.octave=mode=="octave"?-2:0;f.update(a);f.clear();f.midi(0x90,60,100);f.midi(0x80,60);int pitch=60+a.transpose+12*a.octave;check(f.sink.matches(a.trackId,0x90,pitch)==1 && f.sink.matches(a.trackId,0x80,pitch)==1,"Mapped On/Off");f.midi(0x90,mode=="octave"?0:127,100);check(f.sink.matches(0,0x90)==1,"Out-of-range pitch is dropped");}
    else if(mode=="channels")
    {a.inputChannel=2;a.outputChannel=5;f.update(a);f.clear();f.midi(0x90,60,100);f.midi(0x91,60,100);f.midi(0x81,60);check(f.sink.matches(a.trackId,0x90,60,100,5)==1 && f.sink.matches(a.trackId,0x80,60,-1,5)==1,"Input filter and output mapping");}
    else if(mode=="pitchbend" || mode=="modulation")
    {auto b=f.zone();f.clear();if(mode=="pitchbend"){f.midi(0xe0,0,96);check(f.sink.matches(a.trackId,0xe0,0,96)==1 && f.sink.matches(b.trackId,0xe0,0,96)==1,"Pitch bend to both instruments");}else {f.midi(0xb0,1,111);check(f.sink.matches(a.trackId,0xb0,1,111)==1 && f.sink.matches(b.trackId,0xb0,1,111)==1,"CC1 to both instruments");}}
    else if(mode=="sustain")
    {f.midi(0x90,60,100);f.midi(0xb0,64,127);f.midi(0x80,60);a.enabled=false;a.inputChannel=2;f.update(a);f.clear();f.midi(0xb0,64,0);check(f.sink.matches(a.trackId,0xb0,64,0,1)==1,"Pedal-off retains old filter/channel route");f.render(50);check(f.audio->telemetry().activeVoices==0,"Sustain releases all voices");std::vector<ObjectId> previousTargets;for(int n=0;n<80;++n)previousTargets.push_back(f.command(AddTrack{TrackKind::midi,"Prior target "+std::to_string(n)}));f.ready();a.enabled=true;a.inputChannel=0;f.update(a);f.midi(0xb0,64,127);for(auto track:previousTargets){a.trackId=track;f.update(a);f.midi(0x90,60,100);f.midi(0x80,60);}f.clear();f.midi(0xb0,64,0);check(f.sink.matches(0,0xb0,64,0)==81,"Sustain-off reaches every historical destination, beyond current four-zone capacity");}
    else if(mode=="all_notes_off")
    {f.midi(0x90,60,100);f.midi(0xb0,123,0);f.midi(0x90,64,100);f.midi(0xb0,120,0);f.render(50);check(f.audio->telemetry().activeVoices==0,"Both panic controls release ledger and voices");}
    else if(mode=="held_split" || mode=="held_split_playing" || mode=="held_transpose")
    {auto b=f.zone(60);a.high=59;f.update(a);if(mode=="held_split_playing"){f.command(Play{});f.render();}f.clear();f.midi(0x90,55,100);f.clear();if(mode=="held_split" || mode=="held_split_playing"){KeyboardCommand c;c.action=KeyboardCommand::Action::split;c.split=50;f.command(c);f.ready();}else {a.transpose=12;f.update(a);}check(f.sink.matches(a.trackId,0x80)==0,"Held note survives routing edit");f.midi(0x80,55,21);check(f.sink.matches(a.trackId,0x80,55,21)==1 && f.sink.matches(b.trackId,0x80)==0,"Original note-off association survives edit");}
    else if(mode=="mode" || mode=="device_loss" || mode=="audio_device")
    {f.midi(0x90,60,100);f.midi(0xb0,64,127);f.clear();if(mode=="mode"){KeyboardCommand c;c.enabled=false;f.command(c);f.ready();}else if(mode=="audio_device"){f.audio->suspend();check(f.audio->prepare(44100),"Device restart");}else f.api->midiInputLost();f.render(50);check(f.sink.matches(a.trackId,0x80,60)>=1 && f.audio->telemetry().activeVoices==0,"Lifecycle releases held note and sustain");check(f.api->tracks().items.size()==1,"Mode switch retains project");}
    else if(mode=="limits")
    {f.zone();f.zone();f.zone();KeyboardCommand c;c.action=KeyboardCommand::Action::create;c.zone.name="Fifth";check(f.api->execute(c).error==Error::limitExceeded,"Four-zone limit");c.action=KeyboardCommand::Action::update;c.zone=a;c.zone.low=100;c.zone.high=50;check(!f.api->execute(c).ok(),"Invalid ranges rejected atomically");check(f.api->keyboardPerformance().zones.front()==a,"Rejected edit preserves zone");for(int n=0;n<128;++n)f.midi(0x90,n,100);for(int n=0;n<128;++n)f.midi(0x80,n,0);f.render(50);check(f.audio->telemetry().activeVoices==0,"Four-layer routing overflow releases all original and remaining targets");}
    else if(mode=="storage" || mode=="presets" || mode=="held_preset" || mode=="missing")
    {a.transpose=7;a.octave=-1;a.curve=VelocityCurve::soft;a.pan=.25;f.update(a);auto b=f.zone();f.command(PerformancePreset{PerformancePreset::Action::save,"Piano & Strings"});check(f.api->performancePresets().size()==1,"Preset library list");if(mode=="storage"){ProjectSaveSnapshot s;check(f.api->prepareProjectSave(s).ok(),"Snapshot");check(writeProjectFile(f.dir/"test.opendaw",*s.project,s.nextId).ok(),"Write project");ProjectState p;check(readProjectFile(f.dir/"test.opendaw",p).ok() && p.keyboard==f.api->keyboardPerformance(),"Project 19 roundtrip");return;}
    if(mode=="missing"){check(!f.api->execute(PerformancePreset{PerformancePreset::Action::load,"Missing"}).ok(),"Missing preset fails");check(!f.api->execute(PerformancePreset{PerformancePreset::Action::save,"../escape"}).ok(),"Library path traversal denied");return;}
    if(mode=="held_preset")f.midi(0x90,60,100);f.clear();a.transpose=0;f.update(a);f.command(PerformancePreset{PerformancePreset::Action::load,"Piano & Strings"});f.ready();check(f.api->keyboardPerformance().zones.front().transpose==7,"Preset restores zones");if(mode=="held_preset")check(f.sink.matches(a.trackId,0x80)>=1,"Preset switch terminates original held target");check(f.api->tracks().items.size()==2,"Repeated preset load reuses zone tracks");f.command(PerformancePreset{PerformancePreset::Action::duplicate,"Piano & Strings","Copy"});f.command(PerformancePreset{PerformancePreset::Action::rename,"Copy","Renamed"});check(f.api->performancePresets().size()==2,"Duplicate and rename");f.command(PerformancePreset{PerformancePreset::Action::load,"Renamed"});check(f.api->keyboardPerformance().name=="Renamed","Renamed preset persists its display name");}
    else if(mode=="recording")
    {a.transpose=7;a.octave=1;f.update(a);f.api->setMidiInputRoute(a.trackId,false);f.command(SetRecordArm{a.trackId,0});f.command(Record{});f.midi(0x90,60,100);f.render(20);f.midi(0xb0,1,90);f.midi(0x80,60,19);f.command(Stop{});auto clips=f.api->clips(a.trackId);check(clips.items.size()==1,"One captured clip");auto notes=f.api->notes(clips.items.front().id);check(notes.items.size()==1 && notes.items[0].pitch==79 && notes.items[0].releaseVelocity==19,"Zone-mapped MIDI recording pitch and off");check(f.api->midiEvents(clips.items.front().id).items.size()==1,"Controller recording");auto unrelated=f.command(AddTrack{TrackKind::midi,"Not a performance target"});f.ready();f.api->setMidiInputRoute(unrelated,false);f.command(SetRecordArm{unrelated,0});check(f.api->execute(Record{}).error==Error::engineUnavailable,"Performance recording requires an enabled zone target");}
    else if(mode=="controller_inheritance")
    {a.enabled=false;f.update(a);f.midi(0xe0,0,96);f.midi(0xb0,1,99);f.midi(0xb0,64,127);a.enabled=true;f.update(a);f.clear();f.midi(0x90,60,100);check(f.sink.matches(a.trackId,0xe0,0,96)==1 && f.sink.matches(a.trackId,0xb0,1,99)==1 && f.sink.matches(a.trackId,0xb0,64,127)==1,"New target inherits wheels and pedal");}
    else if(mode=="missing_font")
    {auto file=f.dir/"missing.sf2";sfFixtures::write(file,sfFixtures::font(false,{}));auto font=f.command(SessionTransaction{{LoadSoundFont{file,"Missing"}}});f.command(SessionTransaction{{AssignInstrument{a.trackId,{InstrumentKind::soundFont,font,0,0}}}});f.ready();f.command(PerformancePreset{PerformancePreset::Action::save,"Missing font"});std::filesystem::rename(file,f.dir/"moved.sf2");auto revision=f.api->snapshot().revision;check(!f.api->execute(PerformancePreset{PerformancePreset::Action::load,"Missing font"}).ok() && f.api->snapshot().revision==revision,"Missing instrument file fails before replacing performance");}
    else if(mode=="soundfont")
    {auto file=f.dir/"shared.sf2";sfFixtures::write(file,sfFixtures::font(false,{}));auto font=f.command(SessionTransaction{{LoadSoundFont{file,"Shared"}}});auto b=f.zone();f.command(SessionTransaction{{AssignInstrument{a.trackId,{InstrumentKind::soundFont,font,0,0}},AssignInstrument{b.trackId,{InstrumentKind::soundFont,font,0,0}}}});f.ready();check(f.audio->buildStatus()->fonts.size()==1,"Layers share one bank catalog");f.clear();f.midi(0x90,60,100);double energy=0;for(float v:f.l)energy+=v*v;check(energy>0 && f.sink.matches(0,0x90)==2,"Two SoundFont layers render PCM");}
    else if(mode=="sampler")
    {auto data=samplerqa::tone();auto file=f.dir/"tone.wav";samplerqa::wave(file,*data);InstrumentState s;s.kind=InstrumentKind::sampler;s.sampler=samplerqa::settings(*data,file);f.command(SessionTransaction{{AssignInstrument{a.trackId,s}}});f.ready();f.midi(0x90,60,100);double energy=0;for(float v:f.l)energy+=v*v;check(energy>0,"Sampler zone renders PCM");}
    else if(mode=="realtime")
    {f.zone();f.zone();f.zone();f.render(5);auto before=diagnostics::realtimeViolations();double maximum=0;for(int i=0;i<128;++i){check(f.api->sendLiveMidi(0,0x90,60+i%12,100),"Queue RT note");auto start=std::chrono::steady_clock::now();keyboardRealtime=true;f.render();keyboardRealtime=false;maximum=std::max(maximum,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());check(f.api->sendLiveMidi(0,0x80,60+i%12,0),"Queue RT off");f.render();}check(keyboardAllocations==0 && keyboardFrees==0 && diagnostics::realtimeViolations()==before,"No RT allocation/deallocation/diagnostics I/O");check(maximum<1000.0*256/48000,"Four-zone callback deadline");std::cout<<"keyboard_max_callback_ms="<<maximum<<'\n';}
    else throw std::runtime_error("Unknown test");
}
}
int main(int argc,char** argv)
{try{check(argc==3,"Case and directory");auto f=std::make_unique<F>(std::filesystem::absolute(std::filesystem::u8path(argv[2])));run(argv[1],*f);std::cout<<"PASS keyboard."<<argv[1]<<'\n';return 0;}catch(const std::exception& e){keyboardRealtime=false;std::cerr<<"FAIL keyboard: "<<e.what()<<'\n';return 1;}}
