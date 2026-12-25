#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include "WaveFixtures.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService api{*audio};
    ObjectId send(const Command& c){const auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
    ProjectState state(){ProjectSaveSnapshot s;check(api.prepareProjectSave(s).ok(),"snapshot");return *s.project;}
    void flush(){std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);}
    void seek(Tick t){send(Seek{t});std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);}
};
void crud()
{
    Fixture f;const auto track=f.send(AddTrack{TrackKind::midi,"Keep"});const auto clip=f.send(AddMidiClip{track,{2,1,0},3840});const auto before=f.state().tracks;
    const auto a=f.send(AddMarker{1000,"Later"}),b=f.send(AddMarker{0,"Intro"});check(a!=b && f.api.markers().items.front().id==b,"Stable IDs and chronological sort");
    auto m=f.api.markers().items.back();m.tick=500;m.name="Renamed";m.colour=0xff123456;f.send(UpdateMarker{m});check(f.api.markers().items.back()==m,"Rename/move/colour");
    f.send(DeleteMarker{a});check(f.api.markers().items.size()==1 && f.state().tracks==before && f.api.clip(clip).result.ok(),"Markers do not move or delete clips");
    f.send(Undo{});check(f.api.markers().items.back()==m,"Undo deletion");f.send(Redo{});check(f.api.markers().items.size()==1,"Redo deletion");
}
void navigation(bool duplicates)
{
    Fixture f;check(f.audio->prepare(48000),"prepare");if(duplicates){f.send(AddMarker{2000,"A"});f.send(AddMarker{2000,"B"});f.send(AddMarker{4000,"C"});}
    else {f.send(AddMarker{4000,"Last"});f.send(AddMarker{2000,"First"});}
    check(f.audio->waitForGraph(f.api.snapshot().revision),"graph");f.seek(2000);const auto rev=f.api.snapshot().revision;
    f.send(NavigateMarker{true});f.flush();check(f.audio->telemetry().positionTicks==4000,"Next strictly after exact marker, skip duplicates");
    f.send(NavigateMarker{true});f.flush();check(f.audio->telemetry().positionTicks==4000,"No next stays put");
    f.send(NavigateMarker{false});f.flush();check(f.audio->telemetry().positionTicks==2000,"Previous strictly before current");
    f.send(NavigateMarker{false});f.flush();check(f.audio->telemetry().positionTicks==0 && f.api.snapshot().revision==rev,"No previous seeks origin without song edit");
}
void emptyNavigation()
{
    Fixture f;check(f.audio->prepare(48000),"prepare");f.seek(2500);f.send(NavigateMarker{true});f.flush();check(f.audio->telemetry().positionTicks==2500,"No-marker forward unchanged");
    f.send(NavigateMarker{false});f.flush();check(f.audio->telemetry().positionTicks==0,"No-marker previous origin");
}
void roundtrip(const std::filesystem::path& dir)
{
    Fixture f;const auto a=f.send(AddMarker{1234,"Intro"});auto m=f.api.markers().items[0];const std::u8string unicodeName=u8"Änderungen – 日本 🥁";m.name=std::string(unicodeName.begin(),unicodeName.end());m.colour=0xffaabbcc;f.send(UpdateMarker{m});f.send(SetTimecodeRate{30});
    const auto p=dir/std::filesystem::path(u8"Grüße.opendaw");f.send(SaveProject{p});ProjectState loaded;check(readProjectFile(p,loaded).ok() && loaded.markers==f.state().markers && loaded.timecodeFps==30,"Unicode marker/colour/rate exact persistence");
    {std::ifstream in(p);std::string header;std::getline(in,header);check(header=="OPENDAW_PROJECT 15","New fields require format15");}
    f.send(DeleteMarker{a});f.send(LoadProject{p});check(f.api.markers().items[0]==m,"Reload restores exact position and ID");
    f.send(NewProject{});f.send(SaveProject{dir/"new-project.opendaw"});
    auto empty=f.state();check(!empty.identity.songId.empty()&&!empty.identity.songGeneration.empty(),"New project carries persistent identity");
    {std::ifstream in(dir/"new-project.opendaw");std::string header;std::getline(in,header);check(header=="OPENDAW_PROJECT 31","Persistent project identity requires format31");}
    empty.identity={};check(writeProjectFile(dir/"legacy-compatible.opendaw",empty,empty.nextId).ok(),"Write anonymous legacy project");
    {std::ifstream in(dir/"legacy-compatible.opendaw");std::string header;std::getline(in,header);check(header=="OPENDAW_PROJECT 9","Anonymous empty project still uses compatible format9");}
}
void newSong(const std::filesystem::path& dir)
{
    Fixture f;const auto external=dir/"external.wav";fixtures::wave(external,48000,1,std::vector<float>(4800,.1f));
    const auto id=f.send(AddTrack{TrackKind::audio,"Recorded"});f.send(AttachAudioClip{id,{0,"External",{1,1,0},0,48000,1,4800,fixtures::utf8(external)}});
    const auto marker=f.send(AddMarker{8000,"Outro"});f.send(SetTimecodeRate{24});f.send(SetTempo{140});const auto old=dir/"old.opendaw";f.send(SaveProject{old});
    f.send(NewProject{});const auto p=f.state();check(p.tracks.empty() && p.markers.empty() && p.tempoBpm==120 && p.timeSignature==TimeSignature{} && p.timecodeFps==25 && p.name=="Untitled","New project resets content and settings");
    check(!f.api.snapshot().dirty && !f.api.snapshot().canUndo && !f.api.snapshot().canRedo && f.api.snapshot().filePath.empty(),"New session is clean; old history cannot resurrect it");
    check(std::filesystem::exists(external) && std::filesystem::exists(old),"New project never deletes external media or old file");check(f.send(AddMarker{0,"Fresh"})>marker,"No stale-ID reuse across new project");
}
void timecode(bool rates)
{
    if(rates){for(int fps:{24,25,30}){check(timecodeFromSeconds(1.0/fps,fps)=="00:00:00:01","Exact frame boundary");check(timecodeFromSeconds(60, fps)=="00:01:00:00","Minute transition is non-drop");check(timecodeFromSeconds(3600,fps)=="01:00:00:00","Hours");}check(timecodeFromSeconds(1,29)=="--:--:--:--","No fake 29.97 or drop frame");return;}
    check(timecodeFromSeconds(0,25)=="00:00:00:00" && timecodeFromSeconds(1.039,25)=="00:00:01:00" && timecodeFromSeconds(1.04,25)=="00:00:01:01","Frame floor and fraction");
    Fixture f;f.send(SetTempoMap{{{0,500000},{960,1000000}}});check(f.api.timecode(1920)=="00:00:01:12","Tempo-map integrated timecode (1.5s at25fps)");
    f.send(SetTimecodeRate{24});check(f.api.timecode(1920)=="00:00:01:12","Rate changes display only");f.send(SetTimecodeRate{30});check(f.api.timecode(1920)=="00:00:01:15","30fps NDF");
}
void tempo()
{
    Fixture f;f.send(AddMarker{9600,"Stable"});f.send(SetTempoMap{{{0,600000},{3840,300000}}});f.send(SetMeterMap{{{0,{4,4},24,8},{3840,{3,4},24,8}}});
    check(f.api.markers().items[0].tick==9600 && f.api.musicalPosition(9600)==MusicalPosition{4,1,0},"Absolute musical marker tick survives tempo/meter maps");
    check(f.api.musicalTick({4,1,0})==9600 && f.api.timecode(9600)=="00:00:04:05","Mapped position and timecode from real tempo");
}
void invalid(const std::filesystem::path& dir)
{
    Fixture f;const auto rev=f.api.snapshot().revision;check(!f.api.execute(AddMarker{-1,"Bad"}).ok() && !f.api.execute(AddMarker{maxTimelineTicks+1,"Bad"}).ok(),"Marker tick bounds");
    check(!f.api.execute(AddMarker{0,std::string("\xc0\xaf")}).ok() && !f.api.execute(SetTimecodeRate{29}).ok() && f.api.snapshot().revision==rev,"Invalid UTF8/rates atomic");
    f.send(AddMarker{0,"Valid"});auto p=f.state();p.markers.push_back(p.markers.front());check(!validProject(p),"Duplicate marker IDs rejected");
    p=f.state();p.markers[0].id=p.nextId;check(!validProject(p),"Marker global ID high-water enforced");
    const auto path=dir/"bad-rate.opendaw";f.send(SaveProject{path});{std::fstream file(path,std::ios::in|std::ios::out|std::ios::binary);std::string text((std::istreambuf_iterator<char>(file)),{});const auto pos=text.find("TIMECODE_FPS 25");check(pos!=text.npos,"Saved rate token");text.replace(pos,15,"TIMECODE_FPS 29");file.clear();file.seekp(0);file<<text;}
    ProjectState out;check(!readProjectFile(path,out).ok(),"Malformed persisted rate rejected");
}
void scale()
{
    Fixture f;for(int i=0;i<300;++i)f.send(AddMarker{Tick((299-i)*960),"Marker "+std::to_string(i)});
    std::vector<SongMarker> all;for(std::size_t at=0;;){auto p=f.api.markers(at,128);check(p.result.ok(),"paged markers");all.insert(all.end(),p.items.begin(),p.items.end());if(!p.nextOffset)break;at=*p.nextOffset;}
    check(all.size()==300 && all.front().tick==0 && all.back().tick==299*960,"No small arbitrary marker limit; sorted pages");
    check(f.api.markers(0,129).result.error==Error::invalidPage && f.api.markers(0,128,0).result.error==Error::staleRevision,"Bounded revision queries");
}
void midiImport(const std::filesystem::path& dir)
{
    Fixture f;f.send(AddMarker{5000,"Keep after import"});const auto original=f.api.markers().items;
    Fixture source;const auto t=source.send(AddTrack{TrackKind::midi,"Import"});const auto c=source.send(AddMidiClip{t,{1,1,0},3840});source.send(CreateNotes{c,{{60,0,960,100,10}}});source.send(SetTempoMap{{{0,750000},{960,500000}}});source.send(SetMeterMap{{{0,{3,4},24,8}}});source.send(ExportMidiFile{dir/"source.mid"});
    f.send(ImportMidiFile{dir/"source.mid"});check(f.api.markers().items==original && f.api.tempoMap().items[0].microseconds==750000,"Existing marker tick and imported maps preserved");
    f.send(AddMarker{6000,"New in imported song"});check(f.api.markers().items.size()==2,"Markers in imported song");f.send(Undo{});f.send(Undo{});check(f.api.markers().items==original && f.api.snapshot().trackCount==0,"Undo import does not remove existing markers");
}
struct Sink:engine::MidiSink
{
    bool on{},off{};void processMidi(const engine::MidiOutput& m)noexcept override{if((m.status&0xf0)==0x90 && m.data.size()>1 && m.data[1])on=true;if((m.status&0xf0)==0x80 || ((m.status&0xf0)==0xb0 && !m.data.empty() && (m.data[0]==120 || m.data[0]==123)))off=true;}
};
void seek(const std::filesystem::path& dir)
{
    Fixture f;Sink sink;f.audio->setMidiSink(&sink);check(f.audio->prepare(48000),"prepare");const auto t=f.send(AddTrack{TrackKind::midi,"Seek"});const auto c=f.send(AddMidiClip{t,{1,1,0},20000});f.send(CreateNotes{c,{{60,0,19000,100,1}}});
    const auto wave=dir/"seek.wav";fixtures::wave(wave,48000,1,std::vector<float>(48000,.1f));const auto audio=f.send(AddTrack{TrackKind::audio,"Audio"});f.send(AttachAudioClip{audio,{0,"Wave",{1,1,0},0,48000,1,48000,fixtures::utf8(wave)}});f.send(AddMarker{24000,"After notes"});f.send(SetLoopRegion{0,30000});check(f.audio->waitForGraph(f.api.snapshot().revision),"graph");std::array<float,256> l{},r{};f.audio->render(l.data(),r.data(),0);f.send(Play{});f.audio->render(l.data(),r.data(),256);check(sink.on,"Initial MIDI note");
    sink.off=false;f.send(NavigateMarker{true});f.audio->render(l.data(),r.data(),256);check(sink.off && f.audio->telemetry().positionTicks>=24000 && f.audio->telemetry().playing,"Marker Seek releases notes and preserves Play");check(engine::samplerIoThreadViolations()==0,"No sample file IO in callback");f.send(Stop{});
}
}
int main(int argc,char** argv)
{
    try{check(argc==3,"Group/output required");auto dir=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(dir);const std::string g=argv[1];
        if(g=="crud")crud();else if(g=="navigation")navigation(false);else if(g=="duplicates")navigation(true);else if(g=="empty_navigation")emptyNavigation();else if(g=="roundtrip")roundtrip(dir);else if(g=="new_song")newSong(dir);else if(g=="timecode")timecode(false);else if(g=="framerates")timecode(true);else if(g=="tempo")tempo();else if(g=="invalid")invalid(dir);else if(g=="scale")scale();else if(g=="midi_import")midiImport(dir);else if(g=="seek")seek(dir);else throw std::runtime_error("Unknown group");std::cout<<g<<": passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
