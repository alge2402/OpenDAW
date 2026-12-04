#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/midi/MidiFile.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <stdexcept>
#if defined(_MSC_VER)
#include <malloc.h>
#endif

thread_local bool realtime=false,failAllocation=false;
std::atomic<unsigned> allocations{},frees{};
void* operator new(std::size_t size){if(failAllocation)throw std::bad_alloc();if(realtime)++allocations;if(auto* p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {if(realtime && p)++frees;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
void* operator new(std::size_t size,std::align_val_t alignment)
{
    if(failAllocation)throw std::bad_alloc();if(realtime)++allocations;
    const auto a=static_cast<std::size_t>(alignment);
#if defined(_MSC_VER)
    auto* p=_aligned_malloc(size?size:1,a);
#else
    auto* p=std::aligned_alloc(a,((std::max(size,std::size_t{1})+a-1)/a)*a);
#endif
    if(!p)throw std::bad_alloc();return p;
}
void operator delete(void* p,std::align_val_t) noexcept
{
    if(realtime && p)++frees;
#if defined(_MSC_VER)
    _aligned_free(p);
#else
    std::free(p);
#endif
}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete[](void* p,std::align_val_t a) noexcept{::operator delete(p,a);}
void operator delete(void* p,std::size_t,std::align_val_t a) noexcept{::operator delete(p,a);}
void operator delete[](void* p,std::size_t,std::align_val_t a) noexcept{::operator delete(p,a);}

// Included after the allocation hooks shared with the MIDI realtime tests.
#include <opendaw/control/MidiControllers.h>
#include <chrono>
#include <thread>
#include <sstream>
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void close(double a,double b,const char* why){check(std::abs(a-b)<1e-5,why);}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService commands;
    std::unique_ptr<MidiControllers> controls;ObjectId track{};std::array<float,256> l{},r{};double clock{};
    explicit Fixture(const std::filesystem::path& path):commands(*audio,path/"presets")
    {
        std::filesystem::create_directories(path);std::error_code ec;std::filesystem::remove(path/"controller.map",ec);
        check(audio->prepare(48000),"prepare");track=commands.execute(AddTrack{TrackKind::midi,"Learn QA"}).id;ready();commands.setControllerChannel(track);
        controls=std::make_unique<MidiControllers>(commands,path/"controller.map");controls->configure("KOMPLETE KONTROL - 1","test-main-midi11",true,false);controls->poll(0);
    }
    void ready()
    {
        const auto revision=commands.snapshot().revision;
        check(audio->waitForGraph(revision),"graph ready");
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        do {audio->render(l.data(),r.data(),0);if(audio->telemetry().activeRevision==revision)break;render();std::this_thread::sleep_for(std::chrono::milliseconds(1));}
        while(std::chrono::steady_clock::now()<deadline);
        check(audio->telemetry().activeRevision==revision,"prepared controller graph adopted by audio consumer");
    }
    void render(int frames=256){while(frames>0){const auto n=std::min(frames,256);audio->render(l.data(),r.data(),n);frames-=n;}}
    bool cc(int number,int value,int channel=1,bool musical=false)
    {const std::array<std::uint8_t,3> bytes{static_cast<std::uint8_t>(0xb0+channel-1),static_cast<std::uint8_t>(number),static_cast<std::uint8_t>(value)};const auto consumed=controls->receive(bytes);if(musical && !consumed)check(commands.sendLiveMidi(track,bytes[0],bytes[1],bytes[2],1),"musical CC accepted");return consumed;}
    void poll(){controls->poll(clock+=.01);}
    void finish(){controls->poll(clock+=1);ready();}
    void bind(int cc,ControlKind kind,MidiControlMode mode=MidiControlMode::absolute,bool consume=false)
    {MidiControlBinding b;b.cc=static_cast<std::uint8_t>(cc);b.mode=mode;b.target.kind=kind;b.consume=consume;check(controls->assign(b).ok(),"assign");}
    double value(ControlKind kind){return commands.controlValue({kind,track}).value;}
};
void learn(const std::filesystem::path& path)
{
    Fixture f(path);check(f.controls->profile().bindings.empty(),"empty default including unidentified buttons");
    for(int cc=14;cc<=29;++cc){f.controls->beginLearn();f.cc(cc,7);f.poll();const auto& s=f.controls->status();check(s.candidate && !s.learning && s.learned.cc==cc && s.learned.channel==1,"learn all 16 CCs");check(f.controls->profile().bindings.size()==std::size_t(cc-14),"learn never auto-overwrites/assigns");f.bind(cc,cc<22?ControlKind::trackVolume:ControlKind::trackPan);}
    f.cc(14,64);f.poll();const auto volume=f.value(ControlKind::trackVolume);f.cc(22,127);f.poll();close(f.value(ControlKind::trackVolume),volume,"page 2 cannot change page 1 volume");close(f.value(ControlKind::trackPan),1,"page 2 separate controller");
    MidiControlBinding duplicate;duplicate.cc=14;check(f.controls->assign(duplicate).error==Error::busy,"duplicate key never silently replaced");
}
void absoluteValues(const std::filesystem::path& path)
{
    Fixture f(path);f.bind(14,ControlKind::trackVolume);f.bind(15,ControlKind::trackPan);f.bind(16,ControlKind::masterVolume);f.bind(17,ControlKind::masterPan);
    const auto rev=f.commands.snapshot().revision;const auto serial=f.audio->buildStatus()->serial;
    for(int v=0;v<128;++v){f.cc(14,v);f.poll();f.render();close(f.value(ControlKind::trackVolume),v*2.0/127,"absolute gain");}
    f.cc(15,0);f.cc(16,127);f.cc(17,127);f.poll();f.render(4096);close(f.value(ControlKind::trackPan),-1,"left pan");close(f.commands.controlValue({ControlKind::masterVolume}).value,2,"master gain");close(f.commands.controlValue({ControlKind::masterPan}).value,1,"master pan");
    check(f.commands.snapshot().revision==rev && f.audio->buildStatus()->serial==serial,"no graph or undo step per CC");
    f.cc(15,64);f.poll();close(f.value(ControlKind::trackPan),0,"CC64 exact pan centre");
    f.finish();check(f.commands.snapshot().revision==rev+1,"one graph and history commit for four controls");
    const std::array<std::uint8_t,3> bend{0xe0,0,0},pressure{0xa0,60,77};check(!f.controls->receive(bend) && !f.controls->receive(pressure),"bend/pressure never map to fader");close(f.value(ControlKind::trackVolume),2,"pitch cannot change fader");
}
void relativeValues(const std::filesystem::path& path)
{
    Fixture f(path);f.bind(14,ControlKind::trackVolume,MidiControlMode::relativeTwosComplement);f.bind(22,ControlKind::trackPan,MidiControlMode::relativeOffset);
    f.cc(14,1);f.cc(14,1);f.cc(14,127);f.cc(22,65);f.cc(22,63);f.cc(22,64);f.poll();close(f.value(ControlKind::trackVolume),1+2.0/127,"relative deltas accumulated before coalescing");close(f.value(ControlKind::trackPan),0,"offset centre and inverse steps");
    for(int i=0;i<200;++i)f.cc(14,127);f.poll();close(f.value(ControlKind::trackVolume),0,"relative clamp");
    f.controls->remove(0);f.bind(14,ControlKind::trackVolume,MidiControlMode::absolute);f.cc(14,7);f.poll();close(f.value(ControlKind::trackVolume),14.0/127,"explicit mode change, no guessed auto detection");
}
void buttons(const std::filesystem::path& path)
{
    Fixture f(path);for(int cc=112;cc<=119;++cc)f.bind(cc,cc%2?ControlKind::trackSolo:ControlKind::trackMute,MidiControlMode::toggle);
    for(int cc=112;cc<=119;++cc){const auto kind=cc%2?ControlKind::trackSolo:ControlKind::trackMute;const auto before=f.value(kind);f.cc(cc,127);f.cc(cc,127);f.cc(cc,0);f.poll();close(f.value(kind),before>=.5?0:1,"only rising edge toggles");f.cc(cc,0);f.poll();close(f.value(kind),before>=.5?0:1,"release never toggles");}
    const auto before=f.value(ControlKind::trackMute);f.cc(112,127);f.poll();const auto held=f.value(ControlKind::trackMute);f.controls->beginLearn();f.cc(14,5);f.poll();f.cc(112,127);f.poll();close(f.value(ControlKind::trackMute),held,"learning cannot invent a repeated button edge");f.cc(112,0);f.cc(112,127);f.poll();close(f.value(ControlKind::trackMute),before,"release rearms the real edge");
    f.finish();
}
void history(const std::filesystem::path& path)
{
    Fixture f(path);f.bind(14,ControlKind::trackVolume);f.bind(22,ControlKind::trackPan);const auto rev=f.commands.snapshot().revision;
    for(int i=0;i<100;++i){f.cc(14,i);f.cc(22,i);f.poll();f.render();}f.finish();check(f.commands.snapshot().revision==rev+1,"one gesture undo");const auto end=f.value(ControlKind::trackVolume);
    check(f.commands.execute(Undo{}).ok(),"undo");f.ready();close(f.value(ControlKind::trackVolume),1,"undo restores gain");close(f.value(ControlKind::trackPan),0,"undo restores pan");check(f.commands.execute(Redo{}).ok(),"redo");f.ready();close(f.value(ControlKind::trackVolume),end,"redo final gain");
    f.cc(14,0);f.poll();f.render();check(f.commands.execute(ControlGesture{ControlGestureAction::cancel}).ok(),"cancel live gesture");f.render();close(f.value(ControlKind::trackVolume),end,"cancel restores base");
    f.cc(14,127);f.poll();f.render();check(f.commands.execute(RenameTrack{f.track,"After gesture"}).ok(),"unrelated edit finishes previous gesture first");f.ready();check(f.commands.execute(Undo{}).ok(),"undo rename");f.ready();close(f.value(ControlKind::trackVolume),2,"undo rename preserves controller gesture");check(f.commands.execute(Undo{}).ok(),"undo preceding gesture");f.ready();close(f.value(ControlKind::trackVolume),end,"second undo restores pre-gesture value");
}
void recording(const std::filesystem::path& path)
{
    Fixture f(path);f.bind(14,ControlKind::trackVolume);f.bind(22,ControlKind::trackPan);f.commands.setMidiInputRoute(f.track,true);check(f.commands.execute(SetRecordArm{f.track,1}).ok(),"arm musical recording");f.ready();check(f.commands.execute(Record{}).ok(),"start musical recording");f.render();
    check(f.commands.sendLiveMidi(f.track,0x90,60,103,1),"note on");f.cc(64,127,1,true);f.cc(14,100,1,true);f.cc(22,20,1,true);f.poll();f.render(4096);check(f.commands.sendLiveMidi(f.track,0x80,60,23,1),"note off");f.cc(64,0,1,true);f.render();f.controls->poll(2);
    check(f.commands.midiRecordingStatus().recording && f.commands.controlGesturePending(),"idle commit deferred without interrupting take");
    const auto stop=f.commands.execute(Stop{});check(stop.ok() && stop.id && !f.commands.controlGesturePending(),"stop saves take and controller gesture");f.ready();
    const auto notes=f.commands.notes(stop.id).items;check(notes.size()==1 && notes[0].pitch==60 && notes[0].velocity==103 && notes[0].releaseVelocity==23,"notes preserved");const auto events=f.commands.midiEvents(stop.id).items;
    for(int cc:{14,22,64})check(std::any_of(events.begin(),events.end(),[&](const auto& e){return e.kind==MidiEventKind::cc && e.number==cc;}),"CC passthrough recorded");
    check(f.commands.execute(Undo{}).ok(),"undo controller edit after stop");f.ready();check(f.commands.notes(stop.id).items.size()==1,"undo controller cannot remove recorded notes");close(f.value(ControlKind::trackVolume),1,"controller undo retains musical take");
}
void devices(const std::filesystem::path& path)
{
    Fixture f(path);f.bind(14,ControlKind::trackVolume);f.cc(14,127);f.controls->configure("KOMPLETE KONTROL EXT - 1","ext",true,false);f.poll();close(f.value(ControlKind::trackVolume),1,"queued old device never rerouted");check(!f.cc(14,0),"EXT never consumed");
    f.controls->configure("Komplete Kontrol DAW - 1","daw",true,false);f.poll();check(!f.controls->status().eligible,"DAW excluded");f.controls->configure("Renamed musical port","test-main-midi11",true,false);f.cc(14,127);f.poll();close(f.value(ControlKind::trackVolume),2,"stable identifier survives name change");f.finish();
    f.controls->configure("KOMPLETE KONTROL - 1","new-main-id",true,false);check(!f.controls->status().identityMatches,"new identity requires explicit adoption");f.cc(14,0);f.poll();close(f.value(ControlKind::trackVolume),2,"no automatic rebind");check(f.controls->adoptDevice().ok(),"explicit rebind");f.cc(14,0);f.poll();close(f.value(ControlKind::trackVolume),0,"rebound mapping works");f.finish();
    ProjectSaveSnapshot saved;check(f.commands.prepareProjectSave(saved).ok(),"project snapshot");f.cc(14,127);check(f.commands.installLoadedProject({},saved.project,f.commands.snapshot().revision).ok(),"new song generation");f.ready();f.poll();check(!f.commands.controllerChannel(),"new song never reuses target ID silently");close(f.commands.tracks().items[0].mixer.volume,0,"queued old project cannot change reused track");
}
void persistence(const std::filesystem::path& path)
{
    Fixture f(path);f.bind(14,ControlKind::trackVolume);f.bind(112,ControlKind::trackMute,MidiControlMode::toggle,true);check(f.controls->save().ok(),"save profile");const auto saved=f.controls->profile();MidiControllerProfile read;check(readMidiControllerProfile(path/"controller.map",read).ok() && read==saved,"profile exact roundtrip");
    check(f.controls->reset().ok() && f.controls->profile().bindings.empty() && f.controls->reload().ok() && f.controls->profile()==saved,"explicit reset and reload");
    std::fstream file(path/"controller.map",std::ios::in|std::ios::out|std::ios::binary);file.seekp(-2,std::ios::end);file.put('X');file.close();check(!f.controls->reload().ok() && f.controls->profile()==saved,"corrupt profile never replaces active map");
    auto invalid=saved;invalid.bindings.push_back(invalid.bindings[0]);check(!writeMidiControllerProfile(path/"bad.map",invalid).ok(),"duplicate CC rejected");invalid=saved;invalid.bindings[0].channel=17;check(!writeMidiControllerProfile(path/"bad.map",invalid).ok(),"range validated");
    std::ofstream(path/"not-a-directory")<<"x";check(!writeMidiControllerProfile(path/"not-a-directory"/"profile.map",saved).ok(),"IO failure structured");
}
void overflow(const std::filesystem::path& path)
{
    Fixture f(path);f.bind(14,ControlKind::trackVolume);f.bind(112,ControlKind::trackMute,MidiControlMode::toggle,true);
    for(unsigned i=0;i<2000;++i)f.cc(14,i%128);f.poll();check(f.controls->status().overflows==2000-MidiControllers::queueCapacity,"bounded overflow counted");
    f.cc(112,127);f.poll();close(f.value(ControlKind::trackMute),0,"overflow disarms buttons until release");f.cc(112,0);f.cc(112,127);f.cc(14,127);f.poll();close(f.value(ControlKind::trackMute),1,"button recovers after release");close(f.value(ControlKind::trackVolume),2,"absolute CC recovers after overflow");
    f.controls->beginLearn();f.cc(15,5);f.controls->beginLearn();f.poll();check(!f.controls->status().candidate,"old queued event cannot satisfy a new learn session");
}
void realtimeTest(const std::filesystem::path& path)
{
    Fixture f(path);f.bind(14,ControlKind::trackVolume);check(f.commands.execute(Play{}).ok() && f.commands.sendLiveMidi(f.track,0x90,69,100,1),"active audio under load");f.render();f.cc(14,60);f.poll();f.render();const auto revision=f.commands.snapshot().revision;const auto serial=f.audio->buildStatus()->serial;
    allocations=0;frees=0;std::atomic<bool> running{true};std::jthread producer([&]{const std::array<std::uint8_t,3> bytes{0xb0,14,100};realtime=true;while(running.load())f.controls->receive(bytes);realtime=false;});
    double maxUs{};unsigned missed{};const auto start=std::chrono::steady_clock::now();
    for(unsigned block=0;block<2000;++block)
    {
        f.controls->poll(std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());const auto before=std::chrono::steady_clock::now();realtime=true;f.audio->render(f.l.data(),f.r.data(),256);realtime=false;
        const auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-before).count();maxUs=std::max(maxUs,us);if(us>256e6/48000)++missed;
    }
    running=false;producer.join();f.poll();check(allocations==0 && frees==0,"MIDI receive and audio callback allocate/free nothing");
    check(f.commands.snapshot().revision==revision && f.audio->buildStatus()->serial==serial,"spam causes no per-event graph builds");
    f.cc(14,127);f.poll();f.render(4096);close(f.value(ControlKind::trackVolume),2,"flood recovery");
    const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();const auto& status=f.controls->status();std::cout<<"CC_LOAD received="<<status.received<<" overflows="<<status.overflows<<" contention="<<status.contention<<" seconds="<<elapsed<<" audio_blocks=2000 frames_per_block=256 rate=48000 max_render_us="<<maxUs<<" render_budget_misses="<<missed<<" alloc="<<allocations<<" frees="<<frees<<'\n';
}
}
int main(int argc,char** argv)
{
    try{check(argc==3,"group and isolated directory");const std::string group=argv[1];const std::filesystem::path path=argv[2];if(group=="learn")learn(path);else if(group=="absolute")absoluteValues(path);else if(group=="relative")relativeValues(path);else if(group=="buttons")buttons(path);else if(group=="history")history(path);else if(group=="recording")recording(path);else if(group=="devices")devices(path);else if(group=="persistence")persistence(path);else if(group=="overflow")overflow(path);else if(group=="realtime")realtimeTest(path);else throw std::runtime_error("unknown group");std::cout<<"PASS MIDI controller "<<group<<'\n';return 0;}catch(const std::exception& e){realtime=false;std::cerr<<"FAIL MIDI controller: "<<e.what()<<'\n';return 1;}
}

