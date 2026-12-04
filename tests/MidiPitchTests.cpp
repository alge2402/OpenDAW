#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/control/WorkspaceSettings.h>
#include <opendaw/model/MidiPitch.h>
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

thread_local bool inAudio=false;std::atomic<unsigned> audioAllocations{},audioFrees{};
void* operator new(std::size_t size){if(inAudio)++audioAllocations;if(auto* p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {if(inAudio && p)++audioFrees;std::free(p);}
void* operator new[](std::size_t size){return ::operator new(size);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Message {std::uint8_t status{},first{},second{};};
struct Capture:engine::MidiSink
{
    std::array<Message,8192> messages{};std::size_t count{};
    void processMidi(const engine::MidiOutput& m) noexcept override {if(count<messages.size() && !m.data.empty())messages[count++]={m.status,m.data[0],m.data.size()>1?m.data[1]:std::uint8_t{}};}
    bool has(int kind,int pitch) const {return std::any_of(messages.begin(),messages.begin()+count,[&](auto m){return (m.status&0xf0)==kind && m.first==pitch && (kind!=0x90 || m.second!=0);});}
    void clear(){count=0;}
};
struct Spy:engine::PluginProcessor
{
    Capture received;unsigned stops{};std::array<bool,128> gates{};
    int parameterIndex(const std::string&) const override{return -1;}void parameter(int,double) noexcept override{}
    void midi(std::uint8_t status,std::span<const std::uint8_t> data) noexcept override
    {received.processMidi({0,0,1,status,false,data});if(data.size()<2)return;const auto kind=status&0xf0;if(kind==0x90 || kind==0x80)gates[data[0]]=kind==0x90 && data[1]!=0;if(kind==0xb0 && (data[0]==120 || data[0]==123))gates={};}
    void process(float& l,float& r,const engine::PluginContext&) noexcept override{l=r=std::any_of(gates.begin(),gates.end(),[](bool x){return x;})?.05f:0;}
    void stop() noexcept override {++stops;gates={};}
    int latency() const noexcept override{return 0;}
};
struct Factory:engine::PluginFactory
{
    std::shared_ptr<Spy> spy=std::make_shared<Spy>();
    std::shared_ptr<engine::PluginProcessor> create(const PluginSlot&,double,std::string&,std::stop_token) override{return spy;}
};
struct Fixture
{
    Capture capture;std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();
    std::unique_ptr<CommandService> api;std::shared_ptr<Factory> factory=std::make_shared<Factory>();
    ObjectId track{},clip{},slot{};std::array<float,256> l{},r{};
    Fixture(bool plugin=false)
    {
        check(audio->setMidiSink(&capture),"Attach MIDI observation");audio->setPluginFactory(factory);check(audio->prepare(48000),"Prepare");api=std::make_unique<CommandService>(*audio);
        track=command(AddTrack{TrackKind::midi,"Pitch"});clip=command(AddMidiClip{track,{1,1,0},3840});
        if(plugin){PluginDescription d{"vst3:pitch-qa","Pitch QA","OpenDAW QA","pitch-qa.vst3","Instrument",1,true,0,2};slot=command(PluginTransaction{{LoadPlugin{track,0,true,d}}});}
        ready();capture.clear();factory->spy->received.clear();
    }
    ObjectId command(const Command& c){const auto result=api->execute(c);check(result.ok(),errorMessage(result.error));return result.id;}
    void ready(){check(audio->waitForGraph(api->snapshot().revision),"Graph ready");audio->render(l.data(),r.data(),0);}
    void render(int samples=256){while(samples>0){const auto n=std::min(samples,256);audio->render(l.data(),r.data(),n);samples-=n;}}
    void note(int pitch=60,int channel=1){command(CreateNotes{clip,{{pitch,0,240,100,channel}}});ready();}
    void live(int status,int first,int second,int source=0){check(audio->sendLiveMidi(track,static_cast<std::uint8_t>(status),static_cast<std::uint8_t>(first),static_cast<std::uint8_t>(second),static_cast<std::uint8_t>(source)),"Live MIDI accepted");}
};
void names()
{
    check(midiNoteName(60,4)=="C4" && midiNoteName(60,3)=="C3","Middle C conventions");
    check(midiNoteName(0,4)=="C-1" && midiNoteName(127,3)=="G8" && midiNoteName(61,3)=="C#3","Full MIDI range and accidentals");
    check(midiNoteName(-1)=="?" && midiNoteName(128)=="?" && !validMiddleCOctave(5),"Invalid display arguments");
    Fixture f;f.note();const auto revision=f.api->snapshot().revision;const auto dirty=f.api->snapshot().dirty;
    for(int octave:{3,4,3,4}){check(f.api->setMiddleCOctave(octave),"Set display convention");check(f.api->snapshot().revision==revision && f.api->snapshot().dirty==dirty && f.api->notes(f.clip).items[0].pitch==60,"Display does not edit project or history");f.command(Seek{0});f.command(Play{});f.render(7000);check(f.capture.has(0x90,60) && f.capture.has(0x80,60),"Unchanged playback Note-On/Off");f.command(Stop{});f.render();f.capture.clear();}
}
void storage(const std::filesystem::path& dir)
{
    Fixture f(true);f.note();const auto path=dir/"pitch.opendaw";f.command(SaveProject{path});{std::ifstream in(path);std::string header;std::getline(in,header);check(header=="OPENDAW_PROJECT 9","Zero transpose retains format 9");}
    for(int value:{-24,-12,0,12,24}){f.command(SetTrackMidiTranspose{f.track,value});check(f.api->tracks().items[0].midiTranspose==value,"Track command");}
    f.command(SetPluginMidiTranspose{f.slot,-12});check(f.api->pluginSlots().items[0].midiTranspose==-12,"Slot query includes offset");
    f.command(Undo{});check(f.api->pluginSlots().items[0].midiTranspose==0,"Undo instrument offset");f.command(Redo{});
    check(!f.api->execute(SetTrackMidiTranspose{f.track,49}).ok() && !f.api->execute(SetPluginMidiTranspose{f.slot,-49}).ok(),"Bounded transpose commands");
    f.command(SaveProject{path});ProjectState loaded;check(readProjectFile(path,loaded).ok() && loaded.tracks[0].midiTranspose==24 && loaded.plugins[0].midiTranspose==-12 && loaded.tracks[0].clips[0].notes[0].pitch==60,"Persist offsets and raw notes");
    {std::ifstream in(path);std::string header;std::getline(in,header);check(header=="OPENDAW_PROJECT 10","Nonzero transpose has explicit new schema");}
    f.command(SetTrackMidiTranspose{f.track,0});f.command(LoadProject{path});check(f.api->tracks().items[0].midiTranspose==24,"Reopen project via command service");
    const auto preference=dir/"midi.preference";check(writeWorkspacePreference(preference,Workspace::pattern,3).ok(),"Save display preference");const auto p=readWorkspacePreference(preference);check(p.result.ok() && p.workspace==Workspace::pattern && p.middleCOctave==3,"Restore preference outside song");
    {std::ofstream out(preference);out<<"OPENDAW_WORKSPACE 1 0\n";}check(readWorkspacePreference(preference).middleCOctave==4,"Old preference uses existing C4 convention");
    loaded.tracks[0].midiTranspose=100;check(!validProject(loaded),"Reject malformed serialized transpose");
}
void clip()
{
    for(int value:{-24,-12,0,12,24})
    {Fixture f(true);f.note();f.command(SetTrackMidiTranspose{f.track,value});f.ready();f.command(Play{});f.render(7000);check(f.capture.has(0x90,60+value) && f.capture.has(0x80,60+value),"Clip On/Off transposed equally");check(f.factory->spy->received.has(0x90,60+value),"Plugin receives exact same final pitch");check(f.api->notes(f.clip).items[0].pitch==60,"Source stays unmodified");}
    Fixture f(true);f.note();f.command(SetTrackMidiTranspose{f.track,12});f.command(SetPluginMidiTranspose{f.slot,12});f.ready();f.command(Play{});f.render(7000);check(f.factory->spy->received.has(0x90,84) && !f.factory->spy->received.has(0x90,96),"Track and instrument offsets sum once");
    for(auto [pitch,offset]:{std::pair{0,-12},std::pair{127,12}}){Fixture edge;edge.note(pitch);edge.command(SetTrackMidiTranspose{edge.track,offset});edge.ready();edge.command(Play{});edge.render(7000);check(std::none_of(edge.capture.messages.begin(),edge.capture.messages.begin()+edge.capture.count,[](auto m){return (m.status&0xf0)==0x90;}),"Out-of-range notes omitted, no clamping/wrapping");}
}
void live()
{
    for(int value:{-24,-12,0,12,24}){Fixture f(true);f.command(SetTrackMidiTranspose{f.track,value});f.ready();f.live(0x90,60,100,1);f.render();check(f.capture.has(0x90,60+value) && f.factory->spy->received.has(0x90,60+value),"Live input exact transpose while stopped");f.live(0x80,60,37,1);f.render();check(f.capture.has(0x80,60+value),"Mapped live release");}
    Fixture f;f.command(SetTrackMidiTranspose{f.track,12});f.ready();f.live(0xb0,64,127);f.live(0x90,60,100);f.render(1024);f.live(0x80,60,0);f.render(1024);check(std::any_of(f.l.begin(),f.l.end(),[](auto x){return std::abs(x)>.001f;}),"Sustain retains live sine sound");f.live(0xb0,64,0);f.render(4096);check(std::all_of(f.l.begin(),f.l.end(),[](auto x){return std::abs(x)<1e-6f;}),"Pedal up releases sustained voice");
    f.capture.clear();f.live(0x90,127,100);f.live(0x80,127,0);f.render();check(!f.capture.has(0x90,127) && !f.capture.has(0x90,0),"Out-of-range live note ignored with its release");
    f.live(0x91,60,100,1);f.render();f.live(0x91,60,0,1);f.render();check(std::any_of(f.capture.messages.begin(),f.capture.messages.begin()+f.capture.count,[](auto m){return m.status==0x91 && m.first==72 && m.second==0;}),"Zero-velocity Note-On releases original translated key");
}
void changes()
{
    {
        Fixture stop;stop.live(0x90,60,100);stop.render();stop.capture.clear();stop.command(Stop{});stop.render();
        check(stop.capture.has(0x80,60),"Stop emits an explicit Note-Off for a live-only track without clip channels");
    }
    Fixture f(true);f.note();f.live(0xb0,64,127);f.live(0x90,64,100);f.render();f.live(0x80,64,0);f.render();f.command(Play{});f.render(1000);f.live(0xb0,64,127);f.live(0x90,64,100);f.render();const auto stops=f.factory->spy->stops;
    f.command(SetTrackMidiTranspose{f.track,12});f.ready();f.render();check(f.factory->spy->stops>stops && !f.factory->spy->gates[60] && !f.factory->spy->gates[64] && f.factory->spy->gates[72],"Graph change stops old plugin notes then chases new clip pitch");
    f.live(0x80,64,0);f.render();check(f.factory->spy->gates[72],"Old live release does not stop unrelated chased note");f.command(Stop{});f.render();check(std::none_of(f.factory->spy->gates.begin(),f.factory->spy->gates.end(),[](bool v){return v;}),"Stop clears all plugin gates");
    f.live(0x90,60,100);f.render();f.command(DeleteTrack{f.track});f.ready();f.render();check(std::none_of(f.factory->spy->gates.begin(),f.factory->spy->gates.end(),[](bool v){return v;}),"Deleting live target cannot leave plugin notes");
    Fixture overflow;overflow.live(0x90,60,100);overflow.render();for(int i=0;i<1100;++i)overflow.audio->sendLiveMidi(overflow.track,0xb0,1,0);overflow.render(4096);check(overflow.audio->telemetry().activeVoices==0,"Overflow fails closed, missing Note-Off cannot hang");
}
void session()
{
    ProjectState p;p.nextId=20;Track t;t.id=1;t.name="Session";t.midiTranspose=-12;p.tracks.push_back(t);Pattern pattern;pattern.id=2;pattern.name="Pattern";PatternLane lane;lane.trackId=1;lane.sequence.id=3;MidiNote n;n.id=4;n.pitch=60;n.lengthTicks=240;lane.sequence.notes.push_back(n);pattern.lanes.push_back(lane);p.patterns.push_back(pattern);p.scenes.push_back({5,"Scene",{{6,1,2}}});p.launchQuantization=LaunchQuantization::immediate;
    check(validProject(p),"Session fixture");engine::AssetCache cache;const auto graph=engine::buildRenderGraph(p,1,cache);check(graph.graph && graph.graph->sessionSources[0].data->notes[0].pitch==48,"Session sources transpose once");
    Capture capture;auto audio=std::make_unique<engine::AudioEngine>();audio->setMidiSink(&capture);audio->prepare(48000);audio->submitProject(std::make_shared<ProjectState>(p),1);check(audio->waitForGraph(1),"Session graph");std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);audio->launch(engine::LaunchAction::clip,6,1,LaunchQuantization::immediate);audio->setPlaying(true);for(int i=0;i<30;++i)audio->render(l.data(),r.data(),256);check(capture.has(0x90,48) && capture.has(0x80,48),"Session runtime Note-On/Off");
    p.tracks[0].midiTranspose=12;audio->submitProject(std::make_shared<ProjectState>(p),2);check(audio->waitForGraph(2),"Session changed graph");audio->render(l.data(),r.data(),256);audio->setPlaying(false);audio->render(l.data(),r.data(),256);
}
void smf(const std::filesystem::path& dir)
{
    Fixture f;f.note();f.command(SetTrackMidiTranspose{f.track,24});ProjectSaveSnapshot saved;check(f.api->prepareProjectSave(saved).ok(),"Project snapshot");
    for(unsigned format:{0,1}){const auto path=dir/("raw-"+std::to_string(format)+".mid");check(midi::writeSmf(path,*saved.project,format,960).ok() && saved.project->tracks[0].clips[0].notes[0].pitch==60,"SMF export leaves source project unchanged");const auto imported=midi::readSmf(path);check(imported.report.ok() && noteCount(imported.project)==1,"SMF import");for(const auto& t:imported.project.tracks){check(t.midiTranspose==0,"SMF carries no host transpose metadata");for(const auto& c:t.clips)for(const auto& n:c.notes)check(n.pitch==84,"SMF bakes effective transpose once; reimport needs no offset");}}
    ProjectState p=*saved.project;MidiEvent pressure;pressure.id=p.nextId++;pressure.kind=MidiEventKind::polyPressure;pressure.number=60;pressure.value=90;p.tracks[0].clips[0].events.push_back(pressure);MidiEvent raw;raw.id=p.nextId++;raw.kind=MidiEventKind::rawChannel;raw.number=0x80;raw.payload={60,0};p.tracks[0].clips[0].events.push_back(raw);engine::AssetCache cache;const auto graph=engine::buildRenderGraph(p,1,cache);check(graph.graph && graph.graph->midi[0].number==84 && graph.graph->midiBytes[graph.graph->midi[1].offset]==84,"Poly pressure and unmatched raw release follow transpose exactly once");
}
void realtime()
{
    Fixture f(true);f.note();f.command(SetTrackMidiTranspose{f.track,12});f.ready();f.live(0x90,60,100);f.live(0x80,60,0);f.live(0xb0,64,0);
    inAudio=true;f.audio->render(f.l.data(),f.r.data(),256);inAudio=false;
    f.command(SetPluginMidiTranspose{f.slot,12});check(f.audio->waitForGraph(f.api->snapshot().revision),"New graph built");
    inAudio=true;f.audio->render(f.l.data(),f.r.data(),256);inAudio=false;
    check(audioAllocations==0 && audioFrees==0,"No audio callback allocation/free for live queue and transpose graph adoption");
}
}
int main(int argc,char** argv)
{
    try{check(argc==3,"mode directory");const std::string mode=argv[1];const std::filesystem::path dir=argv[2];std::filesystem::create_directories(dir);
        if(mode=="names")names();else if(mode=="storage")storage(dir);else if(mode=="clip")clip();else if(mode=="live")live();else if(mode=="changes")changes();else if(mode=="session")session();else if(mode=="smf")smf(dir);else if(mode=="realtime")realtime();else throw std::runtime_error("Unknown pitch test");
        std::cout<<"PASS MIDI pitch "<<mode<<'\n';return 0;
    }catch(const std::exception& e){inAudio=false;std::cerr<<e.what()<<'\n';return 1;}
}
