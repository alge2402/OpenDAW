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
#include <chrono>
#include <thread>
#include <utility>
#if defined(_MSC_VER)
#include <malloc.h>
#endif

thread_local bool realtime=false,failAllocation=false;
std::atomic<unsigned> allocations{},frees{};
void* operator new(std::size_t size){if(std::exchange(failAllocation,false))throw std::bad_alloc();if(realtime)++allocations;if(auto* p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {if(realtime && p)++frees;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
void* operator new(std::size_t size,std::align_val_t alignment)
{
    if(std::exchange(failAllocation,false))throw std::bad_alloc();if(realtime)++allocations;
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
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Spy:engine::PluginProcessor
{
    std::array<bool,128> gates{};std::array<unsigned,128> ons{},offs{};
    int parameterIndex(const std::string&) const override{return -1;}void parameter(int,double) noexcept override{}
    void midi(std::uint8_t status,std::span<const std::uint8_t> d) noexcept override
    {if(d.size()<2)return;const auto k=status&0xf0;if(k==0x90 && d[1]){gates[d[0]]=true;++ons[d[0]];}if(k==0x80 || (k==0x90 && !d[1])){gates[d[0]]=false;++offs[d[0]];}}
    void process(float& l,float& r,const engine::PluginContext&) noexcept override{l=r=std::any_of(gates.begin(),gates.end(),[](bool b){return b;})?.05f:0;}
    void stop() noexcept override{gates={};}int latency() const noexcept override{return 0;}
};
struct Factory:engine::PluginFactory
{
    std::shared_ptr<Spy> spy=std::make_shared<Spy>();
    std::shared_ptr<engine::PluginProcessor> create(const PluginSlot&,double,std::string&,std::stop_token) override{return spy;}
};
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();
    CommandService commands{*audio};std::shared_ptr<Factory> factory=std::make_shared<Factory>();
    ObjectId track{},slot{},clip{};std::array<float,256> l{},r{};
    Fixture(bool plugin=false)
    {
        audio->setPluginFactory(factory);check(audio->prepare(48000),"prepare");track=command(AddTrack{TrackKind::midi,"Recording"});
        if(plugin){PluginDescription d{"vst3:recording-qa","Recording QA","OpenDAW QA","recording-qa.vst3","Instrument",1,true,0,2};slot=command(PluginTransaction{{LoadPlugin{track,0,true,d}}});}
        ready();commands.setMidiInputRoute(track,true);command(SetRecordArm{track,1});
    }
    ObjectId command(const Command& c){const auto result=commands.execute(c);check(result.ok(),errorMessage(result.error));return result.id;}
    void ready()
    {
        const auto revision=commands.snapshot().revision;
        check(audio->waitForGraph(revision),"graph ready");
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        do {audio->render(l.data(),r.data(),0);if(audio->telemetry().activeRevision==revision)break;render();std::this_thread::sleep_for(std::chrono::milliseconds(1));}
        while(std::chrono::steady_clock::now()<deadline);
        check(audio->telemetry().activeRevision==revision,"prepared recording graph adopted by audio consumer");
    }
    void render(int samples=256){while(samples>0){auto n=std::min(samples,256);audio->render(l.data(),r.data(),n);samples-=n;}}
    void input(int status,int first,int second,int source=1,double age=0)
    {audio->render(l.data(),r.data(),0);check(audio->sendLiveMidi(track,static_cast<std::uint8_t>(status),static_cast<std::uint8_t>(first),static_cast<std::uint8_t>(second),static_cast<std::uint8_t>(source),age),"input accepted");}
    void start(){ready();command(Record{});audio->render(l.data(),r.data(),0);check(commands.midiRecordingStatus().recording,"recording active");}
    void stop(){clip=command(Stop{});check(!commands.midiRecordingStatus().recording,"stop finished");ready();}
    std::vector<MidiNote> notes(){return commands.notes(clip).items;}
};
void notes()
{
    Fixture f;f.start();f.input(0x91,60,109);f.render(12000);f.input(0x81,60,37);f.stop();const auto n=f.notes();
    check(n.size()==1 && n[0].pitch==60 && n[0].velocity==109 && n[0].channel==2 && n[0].releaseVelocity==37,"raw note attributes");
    check(n[0].startTick<=2 && std::abs(n[0].lengthTicks-480)<=2,"sample timeline positions and lengths");
    check(f.commands.clip(f.clip).clip.noteCount==1,"ordinary piano roll clip query");
}
void overlaps()
{
    Fixture f;f.start();f.input(0x90,60,90);f.render(2400);f.input(0x90,64,70);f.render(2400);f.input(0x80,60,0);f.render(2400);f.input(0x90,64,0);f.stop();const auto n=f.notes();
    check(n.size()==2 && n[0].startTick<n[1].startTick && n[0].lengthTicks>n[1].startTick,"overlapping gates");
    check(n[1].zeroVelocityOff && n[1].releaseVelocity==0 && n[1].velocity==70,"velocity zero release");
    Fixture same;same.start();same.input(0x90,60,100);same.render(2400);same.input(0x90,60,80);same.render(2400);same.input(0x80,60,50);same.stop();check(same.notes().size()==2,"same-key retrigger retained");
}
void controllers()
{
    Fixture f;f.start();f.input(0xb2,64,127);f.input(0x92,60,100);f.render(2400);f.input(0x82,60,23);f.render(2400);
    f.input(0xb2,1,77);f.input(0xe2,0,80);f.input(0xc2,9,0);f.input(0xd2,42,0);f.input(0xa2,60,44);f.stop();
    const auto events=f.commands.midiEvents(f.clip).items;check(events.size()==7,"all channel controllers and terminal sustain release");
    check(events.front().kind==MidiEventKind::cc && events.front().value==127,"sustain down");check(events.back().kind==MidiEventKind::cc && events.back().number==64 && !events.back().value,"terminal pedal up");
    check(f.notes()[0].lengthTicks<events.back().tick,"physical gate length independent of sustain");
    for(const auto& e:events)if(e.kind==MidiEventKind::pitchBend)check(e.value==10240 && e.number==0,"14 bit bend");
}
void boundaries()
{
    Fixture f;const auto audio=f.command(AddTrack{TrackKind::audio,"Audio"});
    check(f.commands.execute(SetRecordArm{audio,1}).ok(),"audio arm supported by Phase A");
    check(!f.commands.midiRecordingStatus().armedTrack && f.commands.audioRecordingStatus().armedTrack==audio
        && !f.commands.audioRecordingStatus().ready && !f.commands.execute(Record{}).ok(),"audio arm excludes MIDI and requires an active input");
    f.command(SetRecordArm{f.track,1});f.ready();
    check(!f.commands.audioRecordingStatus().armedTrack && f.commands.midiRecordingStatus().ready,"MIDI arm restores the unchanged MIDI recording path");
    f.input(0x90,50,100);f.start();f.input(0x80,50,0);f.input(0x90,60,100);f.render(4800);
    check(!f.commands.execute(Seek{960}).ok() && !f.commands.execute(SetTempo{80}).ok() && !f.commands.execute(Undo{}).ok(),"time mapping and history protected during capture");
    f.stop();check(f.notes().size()==1 && f.notes()[0].pitch==60 && f.notes()[0].lengthTicks>0,"pre-roll filtered and held gate closed on stop");
    f.input(0x90,64,100);check(f.notes().size()==1,"post-stop input is monitoring only");
    Fixture empty;empty.start();empty.render(256);empty.stop();check(!empty.clip && empty.commands.snapshot().clipCount==0,"empty take does not create undo edit");
    f.commands.setMidiInputRoute(0,false);check(!f.commands.midiRecordingStatus().ready && !f.commands.execute(Record{}).ok(),"missing readiness rejected");
}
void monitoring(int transpose=0,int offset=0)
{
    Fixture f(true);f.command(SetTrackMidiTranspose{f.track,transpose});f.command(SetPluginMidiTranspose{f.slot,offset});f.ready();f.start();
    f.input(0x90,60,101);f.render(4800);const auto pitch=60+transpose+offset;
    check(f.factory->spy->ons[pitch]==1 && std::any_of(f.l.begin(),f.l.end(),[](float x){return std::abs(x)>.001f;}),"simultaneous plugin monitoring and PCM");
    f.input(0x80,60,33);f.render(256);check(f.factory->spy->offs[pitch]==1,"monitored release same pitch");f.stop();
    check(f.notes()[0].pitch==60,"capture remains raw");const auto before=f.factory->spy->ons[pitch];f.command(Seek{0});f.command(Play{});f.render(6000);
    check(f.factory->spy->ons[pitch]==before+1,"record/playback transposition exactly once");f.command(Stop{});f.render();
}
void history()
{
    Fixture f;f.start();f.input(0x90,60,100);f.render(2400);f.input(0x90,60,0);f.stop();const auto id=f.clip;
    check(f.commands.snapshot().clipCount==1,"take exists");f.command(Undo{});check(f.commands.snapshot().clipCount==0,"one undo removes complete take");
    f.command(Redo{});check(f.commands.clip(id).result.ok() && f.notes()[0].zeroVelocityOff,"redo restores exact clip");
    Fixture retry;retry.start();retry.input(0x90,60,100);retry.render(2400);retry.commands.pollMidiRecording();
    // Fail the take commit once. Error reporting and the retry have their
    // normal allocator, including MSVC Debug's string iterator proxies.
    failAllocation=true;const auto failed=retry.commands.execute(Stop{});
    const bool failureInjected=!std::exchange(failAllocation,false);
    check(failureInjected && failed.error==Error::allocationFailure && retry.commands.midiRecordingStatus().recording && !retry.audio->isPlaying(),"failed commit preserves take while transport stops");
    retry.stop();check(retry.notes().size()==1 && retry.commands.midiEvents(retry.clip).items.empty(),"Stop retry preserves the captured note");
}
void storage(const std::filesystem::path& dir)
{
    Fixture f;f.start();f.input(0x90,60,99);f.input(0xb0,64,127);f.render(2400);f.stop();const auto notes=f.notes();
    const auto path=dir/"recording.opendaw";f.command(SaveProject{path});std::ifstream in(path);std::string header;std::getline(in,header);check(header=="OPENDAW_PROJECT 9","capture needs no format change");
    f.command(LoadProject{path});check(f.notes()==notes && f.commands.midiEvents(f.clip).items.size()==2,"save/load notes and sustain");check(!f.commands.midiRecordingStatus().armedTrack,"load disarms");
    const auto smf=dir/"recording.mid";f.command(SetTrackMidiTranspose{f.track,12});f.command(ExportMidiFile{smf});const auto parsed=midi::readSmf(smf);check(parsed.report.ok(),"SMF export");for(const auto& t:parsed.project.tracks)for(const auto& c:t.clips)for(const auto& n:c.notes)check(n.pitch==72,"SMF bakes transpose once");
}
void loss()
{
    Fixture f(true);f.start();f.input(0x90,60,100);f.input(0xb0,64,127);f.render(2400);f.commands.midiInputLost();f.render(2400);
    const auto s=f.commands.midiRecordingStatus();f.clip=s.clipId;check(!s.recording && s.interrupted && !s.ready && f.notes().size()==1,"loss commits partial take and removes readiness");
    check(std::none_of(f.factory->spy->gates.begin(),f.factory->spy->gates.end(),[](bool x){return x;}),"loss silences plugin");
    Fixture project;ProjectSaveSnapshot saved;check(project.commands.prepareProjectSave(saved).ok(),"save snapshot");project.start();project.input(0x90,60,100);project.render(2400);
    check(project.commands.installLoadedProject({},saved.project,project.commands.snapshot().revision).ok(),"project install ends active recording");check(!project.commands.midiRecordingStatus().recording && !project.commands.midiRecordingStatus().armedTrack,"project switch ends and disarms take");
    Fixture device;device.start();device.input(0x90,60,100);device.render();device.audio->suspend();check(device.commands.pollMidiRecording() && !device.commands.midiRecordingStatus().recording,"audio device shutdown finalizes");
}
void overflow()
{
    Fixture f;f.start();f.input(0x90,60,100);f.render();unsigned rejected=0;
    for(int i=0;i<9000;++i)if(!f.audio->sendLiveMidi(f.track,0xb0,1,50,1))++rejected;
    check(rejected && f.commands.pollMidiRecording(),"bounded overflow detected and capture ended");const auto s=f.commands.midiRecordingStatus();check(s.interrupted && !s.result.ok() && s.clipId,"overflow preserves partial clip and reports failure");f.render(4096);check(!f.audio->telemetry().activeVoices,"no stuck notes after overload");
}
void timing()
{
    Fixture f;f.start();f.render(12000);f.input(0x90,60,100,1,.125);f.render(12000);f.input(0x80,60,0,1,.125);f.stop();const auto n=f.notes();
    check(std::abs(n[0].startTick-240)<=2 && std::abs(n[0].lengthTicks-480)<=2,"timestamp age compensates delayed packets");
    Fixture late;late.start();late.render(12000);late.input(0xb0,1,40);late.input(0xb0,1,41,1,.25);late.stop();check(late.commands.midiRecordingStatus().lateEvents>=1,"late arrival clamped and counted");
    Fixture mapped;mapped.command(SetTempoMap{{{0,500000},{960,1000000}}});mapped.ready();mapped.start();mapped.render(12000);mapped.input(0x90,60,100);mapped.render(24000);mapped.input(0x80,60,0);mapped.stop();
    check(std::abs(mapped.notes()[0].startTick-480)<=2 && std::abs(mapped.notes()[0].lengthTicks-720)<=2,"recording crosses tempo map with correct musical timing");
    Fixture offset;offset.command(Seek{3840});offset.ready();offset.start();offset.input(0x90,60,100);offset.render(12000);offset.input(0x80,60,0);offset.stop();
    check(offset.commands.clip(offset.clip).clip.position==MusicalPosition{2,1,0} && offset.notes()[0].startTick<=2 && std::abs(offset.notes()[0].lengthTicks-480)<=2,"take at nonzero arranger position");
    Fixture route;route.start();route.input(0x90,60,100,0);route.render(2400);route.input(0x80,60,0,0);route.stop();check(!route.clip,"unselected source excluded");
}
void stopCompletion(const std::string& mode,const std::filesystem::path& dir)
{
    Fixture f(true);
    if(mode=="stop_loop_boundary")
    {f.command(SetLoopRegion{0,960});f.command(SetLoopEnabled{true});f.ready();}
    f.start();
    if(mode=="stop_sustain")f.input(0xb0,64,127);
    f.input(0x90,60,101);
    f.render(mode=="stop_loop_boundary"?24000:4800);
    if(mode=="stop_sustain")f.input(0x80,60,37);
    if(mode=="stop_pending")
    {
        // Queue the physical release and next key without another audio callback.
        f.input(0x80,60,37);f.input(0x90,64,91);f.input(0x80,64,42);
        f.input(0x90,67,81);
    }
    const auto boundary=f.audio->telemetry().positionTicks;
    f.stop();
    const auto notes=f.notes();
    check(notes.size()==(mode=="stop_pending"?3u:1u),"Stop drains every accepted input and creates exactly one note per key");
    const auto first=std::find_if(notes.begin(),notes.end(),[](const auto& note){return note.pitch==60;});
    check(first!=notes.end() && first->velocity==101 && first->startTick<=2 &&
          std::abs(double(first->startTick+first->lengthTicks)-boundary)<=2,
          "Held gate ends at the recorded stop tick");
    for(const auto& note:notes)check(note.lengthTicks>0 && note.startTick>=0,"Complete positive note lengths");
    if(mode=="stop_pending")
    {
        const auto middle=std::find_if(notes.begin(),notes.end(),[](const auto& note){return note.pitch==64;});
        check(first->releaseVelocity==37 && middle!=notes.end() && middle->releaseVelocity==42,
              "Queued Note-Off velocities survive finalization");
    }
    if(mode=="stop_sustain")
    {
        const auto events=f.commands.midiEvents(f.clip).items;
        check(events.size()==2 && events.front().number==64 && events.front().value==127 &&
              events.back().number==64 && events.back().value==0 &&
              std::abs(double(events.back().tick)-boundary)<=2,"Stop publishes one terminal sustain release at its boundary");
    }
    const auto clip=f.clip,revision=f.commands.snapshot().revision;
    f.command(Stop{});f.commands.pollMidiRecording();f.render(12000);
    check(f.commands.snapshot().clipCount==1 && f.commands.snapshot().revision==revision &&
          f.commands.midiRecordingStatus().clipId==clip && f.notes()==notes,"Repeated Stop finalizes exactly once");
    check(std::none_of(f.factory->spy->gates.begin(),f.factory->spy->gates.end(),[](bool held){return held;}),
          "Stop leaves no held monitoring key");
    if(mode=="stop_save_open")
    {
        const auto events=f.commands.midiEvents(clip).items;
        const auto path=dir/"completed-stop.opendaw";
        f.command(SaveProject{path});f.command(LoadProject{path});
        check(f.notes()==notes && f.commands.midiEvents(clip).items.size()==events.size() && f.commands.snapshot().clipCount==1,
              "Save/Open preserves the complete single take and its exact ticks");
    }
}
void rt()
{
    Fixture f(true);f.start();allocations=0;frees=0;
    const auto begin=std::chrono::steady_clock::now();
    for(int i=0;i<1000;++i)
    {
        realtime=true;const auto a=f.audio->sendLiveMidi(f.track,0x90,60,100,1);const auto b=f.audio->sendLiveMidi(f.track,0x80,60,0,1);f.audio->render(f.l.data(),f.r.data(),256);realtime=false;check(a&&b,"RT input");
        if(i%8==0)f.commands.pollMidiRecording();
    }
    const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
    check(!allocations && !frees,"no allocation/free in input or render callback");check(elapsed<5.333,"1000 blocks render faster than audio duration");f.stop();check(f.notes().size()==128 && f.commands.midiRecordingStatus().notes==1000,"bounded note paging and capture count");
    std::cout<<"callback_allocations="<<allocations<<" callback_frees="<<frees<<" elapsed_seconds="<<elapsed<<" audio_seconds=5.333\n";
}
}
int main(int argc,char** argv)
{
    try{check(argc==3,"arguments");const std::string group=argv[1];const auto dir=std::filesystem::path(argv[2]);std::filesystem::create_directories(dir);
        if(group=="notes")notes();else if(group=="overlaps")overlaps();else if(group=="controllers")controllers();else if(group=="boundaries")boundaries();else if(group=="monitoring")monitoring();
        else if(group=="transpose")for(int t:{-24,-12,12,24})monitoring(t);else if(group=="combined")for(auto v:{std::pair{-24,12},std::pair{24,-12},std::pair{12,12}})monitoring(v.first,v.second);
        else if(group=="history")history();else if(group=="storage")storage(dir);else if(group=="loss")loss();else if(group=="overflow")overflow();else if(group=="timing")timing();else if(group=="realtime")rt();else if(group.starts_with("stop_"))stopCompletion(group,dir);else check(false,"unknown group");
        std::cout<<"PASS recording "<<group<<'\n';return 0;
    }catch(const std::exception& e){realtime=false;std::cerr<<"Recording: "<<e.what()<<'\n';return 1;}
}
