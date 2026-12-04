#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/midi/MidiFile.h>
#include <opendaw/instruments/SoundFont.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <tuple>

using namespace opendaw;using namespace model;using namespace control;
namespace
{
using Bytes=std::vector<std::uint8_t>;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::string utf8(const char8_t* s){return reinterpret_cast<const char*>(s);}
struct Event{unsigned tick{};Bytes bytes;};using Events=std::vector<Event>;
void be(Bytes& b,unsigned n,int count){for(int i=count-1;i>=0;--i)b.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void vlq(Bytes& b,unsigned n){Bytes tmp{static_cast<std::uint8_t>(n&127)};while((n>>=7))tmp.push_back(static_cast<std::uint8_t>((n&127)|128));b.insert(b.end(),tmp.rbegin(),tmp.rend());}
void meta(Events& e,unsigned tick,int type,const Bytes& payload){Bytes b{255,static_cast<std::uint8_t>(type)};vlq(b,static_cast<unsigned>(payload.size()));b.insert(b.end(),payload.begin(),payload.end());e.push_back({tick,b});}
void text(Events& e,unsigned tick,int type,const std::string& s){meta(e,tick,type,Bytes(s.begin(),s.end()));}
const std::array<unsigned,5> sourceTicks{0,39168,39744,40128,40512};
const std::array<std::uint32_t,5> micros{722891,750000,779220,952380,722891};
const std::array<int,7> programs{49,49,46,75,9,52,80};
void tempos(Events& e){for(std::size_t i=0;i<5;++i){Bytes b;be(b,micros[i],3);meta(e,sourceTicks[i],81,b);}}
void part(Events& e,int channel,int program,const std::string& name={})
{
    const auto c=static_cast<std::uint8_t>(channel-1);
    if(!name.empty())text(e,0,3,name);
    e.push_back({0,{static_cast<std::uint8_t>(0xb0|c),0,0}});e.push_back({0,{static_cast<std::uint8_t>(0xb0|c),32,0}});
    if(program>=0)e.push_back({0,{static_cast<std::uint8_t>(0xc0|c),static_cast<std::uint8_t>(program)}});
    e.push_back({384,{static_cast<std::uint8_t>(0x90|c),60,100}});e.push_back({576,{static_cast<std::uint8_t>(0x80|c),60,0}});
}
void write(const std::filesystem::path& path,unsigned format,std::vector<Events> tracks)
{
    Bytes bytes{'M','T','h','d'};be(bytes,6,4);be(bytes,format,2);be(bytes,static_cast<unsigned>(tracks.size()),2);be(bytes,192,2);
    for(auto& events:tracks)
    {
        std::stable_sort(events.begin(),events.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});Bytes body;unsigned last=0;
        for(const auto& e:events){vlq(body,e.tick-last);body.insert(body.end(),e.bytes.begin(),e.bytes.end());last=e.tick;}
        vlq(body,41000-last);body.insert(body.end(),{255,47,0});bytes.insert(bytes.end(),{'M','T','r','k'});be(bytes,static_cast<unsigned>(body.size()),4);bytes.insert(bytes.end(),body.begin(),body.end());
    }
    std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());check(bool(f),"Write own synthetic fixture");
}
std::filesystem::path fixture(const std::filesystem::path& dir)
{auto path=dir/"synthetic-seven.mid";Events e;text(e,0,1,"LEISE_RI");tempos(e);for(int i=0;i<7;++i)part(e,i+2,programs[i]);write(path,0,{e});return path;}
ProjectState read(const std::filesystem::path& path)
{auto r=midi::readSmf(path,midi::TrackLayout::song);check(r.report.ok(),r.report.message.c_str());return r.project;}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService api{*audio};
    ObjectId send(const Command& c){auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
    ProjectState state(){ProjectSaveSnapshot s;check(api.prepareProjectSave(s).ok(),"Snapshot");return *s.project;}
    void seek(Tick tick){send(Seek{tick});std::array<float,1> l{},r{};audio->render(l.data(),r.data(),0);}
};
std::vector<ProjectState::TempoPoint> expectedMap(){std::vector<ProjectState::TempoPoint> p;for(int i=0;i<5;++i)p.push_back({Tick(sourceTicks[i])*5,micros[i]});return p;}
double expectedSeconds(Tick tick)
{
    double seconds=0;for(std::size_t i=0;i<5;++i){const Tick start=Tick(sourceTicks[i])*5,end=i+1<5?std::min(tick,Tick(sourceTicks[i+1])*5):tick;if(end>start)seconds+=double(end-start)*micros[i]/960000000.0;if(end==tick)break;}return seconds;
}
void naming(const std::filesystem::path& dir)
{
    const auto p=read(fixture(dir));check(p.tracks.size()==7,"Seven channels");
    for(int i=0;i<7;++i){check(p.tracks[i].name==utf8(u8"Kanal ")+std::to_string(i+2)+utf8(u8" – ")+instruments::gmName(programs[i]),"Correct GM indices and one-based channels");check(p.tracks[i].instrument.kind==InstrumentKind::sine,"No automatic font/plugin assignment");}
    auto test=[&](Events e){write(dir/"name.mid",0,{e});return read(dir/"name.mid").tracks.front().name;};
    for(int program:{0,127}){Events e;part(e,1,program);check(test(e).find(instruments::gmName(program))!=std::string::npos,"GM boundary index");}
    {Events e;part(e,10,0);check(test(e).find("Drums")!=std::string::npos && test(e).find("Piano")==std::string::npos,"Channel10 not a melodic program");}
    {Events e;part(e,3,-1);check(test(e).find("nicht vorhanden")!=std::string::npos,"Missing program neutral");}
    {Events e;part(e,3,49);e.insert(e.begin(),{0,{0xb2,0,5}});e[1].bytes={0xb2,0,5};check(test(e).find("nicht GM")!=std::string::npos,"Non-GM bank not mislabeled as GM strings");}
    {Events e;part(e,3,49);e.push_back({1000,{0xc2,9}});check(test(e).find("Programmwechsel")!=std::string::npos,"Changing sound is not a permanent instrument label");}
    {Events e;part(e,3,-1);e.push_back({500,{0xc2,9}});check(test(e).find("Programmwechsel")!=std::string::npos,"Program after first note has unknown initial sound");}
    Fixture f;f.send(ImportMidiFile{fixture(dir)});auto id=f.api.tracks().items.front().id;f.send(RenameTrack{id,utf8(u8"Meine Streicher – 日本")});f.send(ImportMidiFile{fixture(dir)});check(f.api.tracks().items.front().name==utf8(u8"Meine Streicher – 日本"),"Later import does not overwrite manual name");
}
void format1(const std::filesystem::path& dir)
{
    Events conductor,a,b;text(conductor,0,3,utf8(u8"Dirigent – Grüße"));tempos(conductor);part(a,2,49,utf8(u8"Streicher 鼓"));part(b,3,9);
    write(dir/"type1.mid",1,{conductor,a,b});const auto p=read(dir/"type1.mid");check(p.tracks.size()==2 && p.tracks[0].name==utf8(u8"Streicher 鼓"),"Format1 UTF8 track title preferred");
    check(p.tracks[1].name.find("Glockenspiel")!=std::string::npos && p.midiImports.front().sourceTracks==3,"Unnamed format1 lane and original conductor count");
    check(midi::songInformation(p).find(utf8(u8"Dirigent – Grüße"))!=std::string::npos,"Conductor title remains in provenance");
}
void texts(const std::filesystem::path& dir)
{
    Events e;part(e,1,0);text(e,0,1,utf8(u8"Titel – Grüße 日本"));text(e,100,6,"Intro");text(e,200,7,"Cue");meta(e,0,2,{0xff,0,10});
    write(dir/"texts.mid",0,{e});const auto p=read(dir/"texts.mid");const auto info=midi::songInformation(p);
    check(info.find(utf8(u8"Titel – Grüße 日本"))!=info.npos && info.find("Marker: Intro")!=info.npos && info.find("Cue: Cue")!=info.npos,"Actual text/marker/cue metadata visible");
    check(info.find("\\xFF\\x00\\x0A")!=info.npos,"Invalid UTF8/control bytes shown without guessed encoding");
    check(info.find("Explizite Tracknamen: nicht vorhanden")!=info.npos && info.find("Explizite Taktartinformationen: nicht vorhanden")!=info.npos,"Missing metadata explicitly distinguished from defaults");
    check(p.tracks.front().clips.front().events.size()>=7,"Original meta/channel events preserved");
}
void tempo(const std::filesystem::path& dir)
{
    Fixture f;f.send(ImportMidiFile{fixture(dir)});const auto p=f.state();check(p.tempoMap==expectedMap(),"All five exact tempo microseconds and PPQ192->960 ticks");
    check(std::abs(f.api.musicalTempo(0)-83)<.001,"83 BPM at beginning");
    for(int i=0;i<5;++i){const auto tick=Tick(sourceTicks[i])*5;f.send(AddMarker{tick,"Tempo boundary"});f.seek(tick);check(std::abs(f.api.musicalTempo(tick)-60000000.0/micros[i])<1e-7,"Local tempo after Seek");check(f.api.timecode(double(tick))==timecodeFromSeconds(expectedSeconds(tick),25),"Marker/transport timecode integrates full map");check(f.api.musicalPosition(tick)==mappedPosition(p,tick),"Musical position after Seek");}
}
void persistence(const std::filesystem::path& dir)
{
    Fixture f;f.send(ImportMidiFile{fixture(dir)});f.send(AddMarker{202560,"End"});f.send(SetTimecodeRate{30});auto before=f.state();f.send(SaveProject{dir/"metadata.opendaw"});
    {std::ifstream file(dir/"metadata.opendaw");std::string line;std::getline(file,line);check(line=="OPENDAW_PROJECT 16","Provenance requires format16");}
    Fixture restarted;restarted.send(LoadProject{dir/"metadata.opendaw"});const auto after=restarted.state();
    check(after.midiImports==before.midiImports && after.tempoMap==before.tempoMap && after.tracks==before.tracks && after.markers==before.markers && after.timecodeFps==30,"Fresh engine/session project roundtrip exact");
    restarted.seek(200640);check(std::abs(restarted.api.musicalTempo(200640)-63)<.001 && restarted.api.timecode(202560)==timecodeFromSeconds(expectedSeconds(202560),30),"Tempo/timecode correct after project restart");
    Fixture legacy;legacy.send(AddMarker{100,"Format15"});legacy.send(SaveProject{dir/"format15.opendaw"});ProjectState old;check(readProjectFile(dir/"format15.opendaw",old).ok() && old.midiImports.empty() && old.markers.size()==1,"Existing format15 remains readable");
    legacy.send(NewProject{});legacy.send(SaveProject{dir/"empty.opendaw"});
    auto empty=legacy.state();check(!empty.identity.songId.empty()&&!empty.identity.songGeneration.empty(),"New song identity is preserved independently of MIDI metadata");
    {std::ifstream file(dir/"empty.opendaw");std::string line;std::getline(file,line);check(line=="OPENDAW_PROJECT 31","New song identity requires format31");}
    empty.identity={};check(writeProjectFile(dir/"anonymous.opendaw",empty,empty.nextId).ok(),"Write anonymous metadata-free project");
    {std::ifstream file(dir/"anonymous.opendaw");std::string line;std::getline(file,line);check(line=="OPENDAW_PROJECT 9","No needless format bump for anonymous project without provenance/markers");}
}
void exportRoundtrip(const std::filesystem::path& dir)
{
    const auto p=read(fixture(dir));for(unsigned format:{0,1})for(unsigned ppq:{192,960})
    {
        const auto path=dir/("export-"+std::to_string(format)+"-"+std::to_string(ppq)+".mid");check(midi::writeSmf(path,p,format,ppq).ok(),"Export");const auto back=read(path);
        check(back.tempoMap==p.tempoMap && back.tracks.size()==7 && noteCount(back)==noteCount(p),"Export/import preserves complete maps/channels/notes");
        check(midi::songInformation(back).find("Text: LEISE_RI")!=std::string::npos,"Text retained in exported MIDI");
    }
}
void merge(const std::filesystem::path& dir)
{
    const auto path=fixture(dir);for(bool useMaps:{false,true})
    {
        Fixture f;auto id=f.send(AddTrack{TrackKind::midi,"Existing"});f.send(AddMidiClip{id,{3,1,0},3840});f.send(SetTempo{137});f.send(AddMarker{202560,"Existing marker"});const auto before=f.state();
        f.send(ImportMidiFile{path,false,0,useMaps});const auto after=f.state();check(after.tracks.front()==before.tracks.front() && after.markers==before.markers,"Import preserves old tracks/clips/markers");
        check(after.midiImports.size()==1 && after.midiImports[0].mapsImported==useMaps,"Import map choice persisted");
        check(useMaps?after.tempoMap==expectedMap():after.tempoMap.empty() && f.api.musicalTempo(0)==137,"Active maps reflect actual choice");
        check(f.api.timecode(202560)==timecodeFromSeconds(useMaps?expectedSeconds(202560):202560.0*60/(137*960),25),"Marker timecode follows chosen project basis");
        for(std::size_t i=0;i<7;++i)check(after.midiImports[0].tracks[i]==after.tracks[i+1].id,"Historical track references remapped without ID aliasing");
        f.send(Undo{});check(f.state().midiImports.empty() && f.state().tempoMap==before.tempoMap,"Undo includes provenance and maps");f.send(Redo{});check(f.state().midiImports==after.midiImports,"Redo includes provenance");
    }
    Fixture shifted;shifted.send(ImportMidiFile{path,false,3840,true});check(shifted.state().tempoMap.front().tick==3840 && shifted.state().midiImports.front().offset==3840,"Offset stored independently from source ticks");
}
void validation(const std::filesystem::path& dir)
{
    auto p=read(fixture(dir));auto bad=p;bad.midiImports[0].ppq=0;check(!validProject(bad),"Invalid original PPQ rejected");bad=p;bad.midiImports[0].offset=-1;check(!validProject(bad),"Invalid import offset rejected");bad=p;bad.midiImports[0].tracks.push_back(bad.nextId);check(!validProject(bad),"Invalid historical reference rejected");bad=p;bad.midiImports[0].events[1].payload.clear();check(!validProject(bad),"Malformed source tempo rejected");
    check(writeProjectFile(dir/"valid.opendaw",p,p.nextId).ok(),"Valid provenance write");std::ifstream in(dir/"valid.opendaw",std::ios::binary);std::string file((std::istreambuf_iterator<char>(in)),{});const auto at=file.find("MIDI_IMPORTS 1");check(at!=file.npos,"Metadata section");file.replace(at,14,"MIDI_IMPORTS 999999999");{std::ofstream out(dir/"bad.opendaw",std::ios::binary);out<<file;}ProjectState unchanged=p;check(!readProjectFile(dir/"bad.opendaw",unchanged).ok() && unchanged==p,"Bounded parser atomic on malformed provenance");
}
void playback(const std::filesystem::path& dir)
{
    Fixture f;f.send(ImportMidiFile{fixture(dir)});check(f.audio->prepare(48000) && f.audio->waitForGraph(f.api.snapshot().revision),"Playback graph");std::array<float,256> l{},r{};f.audio->render(l.data(),r.data(),0);
    for(int i=1;i<5;++i)
    {
        const Tick boundary=Tick(sourceTicks[i])*5;f.seek(boundary-1);f.send(Play{});f.audio->render(l.data(),r.data(),256);const auto tick=f.audio->telemetry().positionTicks;
        const auto secondsBefore=micros[i-1]/960000000.0;const auto expected=boundary+(256.0/48000-secondsBefore)*960000000.0/micros[i];
        check(std::abs(tick-expected)<.01 && tick>boundary,"Playback crosses tempo boundary with exact map integration");f.send(Stop{});
    }
}
void reference(const std::filesystem::path& dir,const std::filesystem::path& path)
{
    const auto p=read(path);check(p.tracks.size()==7 && noteCount(p)==652,"LEISERIE seven channels, 652 notes");check(p.tempoMap==expectedMap(),"LEISERIE exact five-tempo map");
    const auto& info=p.midiImports.front();check(info.format==0 && info.sourceTracks==1 && info.ppq==192 && info.channelMask==254 && info.events.size()==6,"LEISERIE original metadata");
    check(info.events.front().type==1 && std::string(info.events.front().payload.begin(),info.events.front().payload.end())=="LEISE_RI","Actual LEISE_RI text");
    for(int i=0;i<7;++i)check(p.tracks[i].name=="Kanal "+std::to_string(i+2)+utf8(u8" – ")+instruments::gmName(programs[i]),"LEISERIE program-derived names");
    check(writeProjectFile(dir/"LEISERIE-validated.opendaw",p,p.nextId).ok(),"Reference project write under QA only");ProjectState restored;check(readProjectFile(dir/"LEISERIE-validated.opendaw",restored).ok() && restored.midiImports==p.midiImports && restored.tempoMap==p.tempoMap,"Reference project roundtrip");
    check(midi::writeSmf(dir/"LEISERIE-export.mid",restored,1,192).ok() && read(dir/"LEISERIE-export.mid").tempoMap==p.tempoMap,"Real-reference export roundtrip");
    std::cout<<midi::songInformation(p);
}
}
int main(int argc,char** argv)
{
    try{check(argc>=3,"Group/output required");const auto dir=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(dir);const std::string group=argv[1];
        if(group=="naming")naming(dir);else if(group=="format1")format1(dir);else if(group=="texts")texts(dir);else if(group=="tempo")tempo(dir);else if(group=="persistence")persistence(dir);else if(group=="export")exportRoundtrip(dir);else if(group=="merge")merge(dir);else if(group=="validation")validation(dir);else if(group=="playback")playback(dir);else if(group=="reference"){check(argc==4,"Read-only reference required");reference(dir,std::filesystem::u8path(argv[3]));}else throw std::runtime_error("Unknown group");std::cout<<group<<": passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
