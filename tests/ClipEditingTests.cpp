#include <opendaw/bridge/Bridge.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/RenderGraph.h>
#include "WaveFixtures.h"
#include <fstream>
#include <iostream>
#include <set>
#include <atomic>
#include <cstdlib>
#include <new>
thread_local bool clipRealtime{};std::atomic<unsigned> clipAllocations{},clipFrees{};
void* operator new(std::size_t n){if(clipRealtime)++clipAllocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{if(clipRealtime&&p)++clipFrees;std::free(p);}void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
using namespace opendaw;using namespace model;using namespace control;using namespace bridge;
namespace {
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Fixture {
 std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService api;ObjectId m1{},m2{},a1{},a2{},midi{},sound{};std::filesystem::path directory,wave;
 Fixture(std::filesystem::path dir):api(*audio,dir/"presets",dir/"samplers"),directory(dir),wave(dir/"original.wav"){
  std::filesystem::create_directories(dir);check(audio->prepare(48000),"Prepare");m1=run(AddTrack{TrackKind::midi,"MIDI 1"});m2=run(AddTrack{TrackKind::midi,"MIDI 2"});a1=run(AddTrack{TrackKind::audio,"Audio 1"});a2=run(AddTrack{TrackKind::audio,"Audio 2"});
  midi=run(AddMidiClip{m1,{1,1,0},7680,"Retained source"});run(CreateNotes{midi,{{60,0,960,100,1},{64,1920,1920,90,1},{67,6000,960,85,2}}});MidiEventData e;e.kind=MidiEventKind::cc;e.number=1;e.tick=5000;e.value=75;run(CreateMidiEvents{midi,{e}});
  fixtures::wave(wave,48000,1,std::vector<float>(192000,.125f));AudioClip c;c.name="Original audio";c.sourcePath=fixtures::utf8(wave);c.sourceFrames=192000;c.sourceSampleRate=48000;c.sourceChannels=1;c.gain=.5;sound=run(AttachAudioClip{a1,c});
 }
 ObjectId run(const Command& c){auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
 ProjectState project(){ProjectSaveSnapshot s;check(api.prepareProjectSave(s).ok(),"Snapshot");return *s.project;}
 MidiClip clip(){auto p=project();for(const auto& t:p.tracks)for(const auto& c:t.clips)if(c.id==midi)return c;throw std::runtime_error("Clip absent");}
 void ready(){check(audio->waitForGraph(api.snapshot().revision),"Graph deadline");audio->render(nullptr,nullptr,0);check(audio->buildStatus()->error.empty(),"Graph error");}
};
void test(Fixture& f,const std::string& mode){
 const auto original=f.project();
 if(mode=="schemas"){
  const auto text=juce::File(OPENDAW_PRE_CLIP_SCHEMAS).loadFileAsString();
  const auto frozen=juce::JSON::parse(text);
  check(frozen.isArray() && frozen.size()==118,"Complete frozen schema fixture");
  for(const auto& row:*frozen.getArray())
  {
   const auto* entry=tool(row["name"].toString());
   check(entry && encode(entry->schema)==encode(row["inputSchema"]),"Existing schema unchanged");
  }
  std::set<juce::String> names;
  for(const auto& entry:tools())
  {
   check(entry.name.isNotEmpty() && names.insert(entry.name).second,"Catalog tool names are unique");
   check(tool(entry.name)==&entry && entry.schema["properties"].isObject(),"Catalog entry resolves to its schema");
  }
  for(const auto* name:{"get_clip_editing_info","edit_clips","clip_duplicate","clip_resize"})
  {
   const auto* entry=tool(name);
   check(entry && entry->schema["type"].toString()=="object","Required clip editing tool is advertised");
  }
  return;
 }
 if(mode=="move_midi" || mode=="move_audio"){
  f.run(AddMasterAutomationPoint{MasterParameter::volume,960,.7});const auto beforeMove=f.project();auto id=mode=="move_midi"?f.midi:f.sound;auto target=mode=="move_midi"?f.m2:f.a2;const auto revision=f.api.snapshot().revision;f.run(ClipTransaction{{{ClipChangeKind::move,id,target,960}}});check(f.api.snapshot().revision==revision+1,"One revision");if(mode=="move_midi"){check(f.api.clips(f.m1).items.empty() && f.api.clips(f.m2).items[0].id==id,"Stable cross-track MIDI ID");check(f.clip().notes==original.tracks[0].clips[0].notes,"Source notes unchanged");}else check(f.api.audioClips(f.a2).items[0].sourceOffsetFrames==0 && f.api.audioClips(f.a2).items[0].gain==.5,"Audio reference and gain preserved");check(f.project().master.automation==beforeMove.master.automation,"Global master automation remains at its song ticks");f.run(Undo{});check(f.project()==beforeMove,"Undo move");f.run(Redo{});return;
 }
 if(mode=="midi_window" || mode=="projection"){
  auto old=f.clip();f.run(ClipTransaction{{{ClipChangeKind::resize,f.midi,0,0,2000}}});auto c=f.clip();check(c.notes==old.notes && c.events==old.events,"Hidden content retained");auto visible=visibleMidiClip(c);check(visible.notes.size()==2 && visible.notes[1].lengthTicks==80 && visible.events.empty(),"Visible note tails clipped; hidden CC omitted");
  f.run(ClipTransaction{{{ClipChangeKind::resize,f.midi,0,960,6720,960}}});visible=visibleMidiClip(f.clip());check(visible.notes.size()==2 && visible.notes[0].startTick==960,"Left trim source-local transform");
  f.run(ClipTransaction{{{ClipChangeKind::resize,f.midi,0,0,7680,0}}});check(f.clip().notes==old.notes && visibleMidiClip(f.clip()).notes==old.notes,"Extend restores original notes and IDs");
  if(mode=="projection"){MidiEventData hidden;hidden.tick=100;hidden.number=1;hidden.value=25;f.run(CreateMidiEvents{f.midi,{hidden}});f.run(ClipTransaction{{{ClipChangeKind::resize,f.midi,0,3840,6720,960}}});AutomationAddress address;address.domain=AutomationDomain::midiCC;address.clip=f.midi;address.controller=1;auto points=f.api.automationPoints(address);check(points.result.ok() && points.items.size()==1 && points.items[0].tick==7880,"MIDI automation follows clip/source offset globally");AutomationPointsEdit edit;edit.address=address;edit.strategy=AutomationEditStrategy::update;edit.points={{points.items[0].id,7880,100,{}}};f.run(edit);check(f.api.midiEvents(f.midi).items.size()==2 && f.api.midiEvents(f.midi).items[0].value==25,"Visible controller edit retains hidden source events");}
  return;
 }
 if(mode=="audio_window"){
  auto bytes=[](auto path){std::ifstream in(path,std::ios::binary);return std::vector<char>(std::istreambuf_iterator<char>(in),{});};const auto source=bytes(f.wave);
  ClipChange trim{ClipChangeKind::resize,f.sound,0,960,-1};trim.offsetFrames=48000;trim.frames=48000;f.run(ClipTransaction{{trim}});auto c=f.api.audioClips(f.a1).items[0];check(c.sourceOffsetFrames==48000 && audioClipFrames(c)==48000,"Exact physical frame trim");trim.frames=144000;f.run(ClipTransaction{{trim}});const auto revision=f.api.snapshot().revision;trim.frames=144001;check(!f.api.execute(ClipTransaction{{trim}}).ok() && f.api.snapshot().revision==revision,"Reject source overrun atomically");check(bytes(f.wave)==source,"Original audio bytes unchanged");return;
 }
 if(mode=="clipboard" || mode=="cut" || mode=="paste" || mode=="duplicate"){
  if(mode=="clipboard")f.run(MoveMidiClip{f.midi,f.m1,{2,1,0}});const auto revision=f.api.snapshot().revision;f.run(ClipClipboard{ClipClipboardKind::copy,{f.midi,f.sound}});check(f.api.snapshot().revision==revision && f.api.clipClipboardSize()==2,"Copy is shared ephemeral state");if(mode=="clipboard")f.run(SetTimeSignature{{3,4}});
  if(mode=="cut"){f.run(ClipClipboard{ClipClipboardKind::cut,{f.midi,f.sound}});check(f.api.snapshot().clipCount==0 && f.api.snapshot().revision==revision+1,"Atomic cut");f.run(Undo{});check(f.project()==original,"Undo cut exact source metadata");}
  const auto before=f.project();f.run(ClipClipboard{mode=="duplicate"?ClipClipboardKind::duplicate:ClipClipboardKind::paste,mode=="duplicate"?std::vector<ObjectId>{f.midi,f.sound}:std::vector<ObjectId>{},mode=="duplicate"?-1:15360,mode=="duplicate"?0:f.m2});check(f.api.snapshot().clipCount==4 && f.api.clipSelection().size()==2,"Group copied with fresh selection");
  auto p=f.project();if(mode=="clipboard")check(toTicks(p.tracks[1].clips[0].position,p.timeSignature)==19200,"Clipboard retains relative song ticks across meter changes");std::set<ObjectId> ids;for(const auto& t:p.tracks){for(const auto& c:t.clips){check(ids.insert(c.id).second,"Unique clips");for(const auto& n:c.notes)check(ids.insert(n.id).second,"Deep unique note IDs");for(const auto& e:c.events)check(ids.insert(e.id).second,"Unique event IDs");}for(const auto& c:t.audioClips)check(ids.insert(c.id).second,"Unique audio IDs");}
  f.run(Undo{});check(f.project()==before,"Group one Undo");f.run(Redo{});check(f.api.snapshot().clipCount==4,"Redo group");if(mode=="paste"){f.run(NewProject{});auto target=f.run(AddTrack{TrackKind::midi,"New MIDI"});f.run(AddTrack{TrackKind::midi,"Spacer"});f.run(AddTrack{TrackKind::audio,"New Audio"});check(!f.api.execute(ClipClipboard{ClipClipboardKind::paste,{},0,0}).ok(),"Cross-song paste cannot reuse stale source IDs");f.run(ClipClipboard{ClipClipboardKind::paste,{},0,target});check(f.api.snapshot().clipCount==2,"Explicit compatible cross-song anchor");}return;
 }
 if(mode=="batch"){
  const auto rev=f.api.snapshot().revision;check(!f.api.execute(ClipTransaction{{{ClipChangeKind::move,f.midi,f.m2,960},{ClipChangeKind::move,f.sound,9999,960}}}).ok(),"Invalid target rejects group");check(f.project()==original && f.api.snapshot().revision==rev,"No partial move or revision");
  check(!f.api.execute(ClipTransaction{{{ClipChangeKind::move,f.midi,f.a1,960}}}).ok(),"Reject MIDI on audio track");check(!f.api.execute(ClipTransaction{{{ClipChangeKind::move,f.sound,f.m1,960}}}).ok(),"Reject audio on MIDI track");check(!f.api.execute(ClipTransaction{{{ClipChangeKind::move,f.midi,f.m2,-1}}}).ok(),"Negative position");
  f.run(ClipClipboard{ClipClipboardKind::copy,{f.midi,f.sound}});check(!f.api.execute(ClipClipboard{ClipClipboardKind::paste,{},0,f.a1}).ok() && f.project()==original,"Invalid mixed paste all-or-nothing");return;
 }
 if(mode=="overlap"){
  f.run(CopyMidiClip{f.midi,f.m1,{1,1,0}});f.run(CopyAudioClip{f.sound,f.a1,{1,1,0}});check(f.api.snapshot().clipCount==4,"Same start supported without replacement");f.run(SetTrackMixerParameter{f.m1,MixerParameter::mute,1});f.ready();f.run(Play{});std::array<float,256> l{},r{};f.audio->render(l.data(),r.data(),256);check(std::abs(l[128]-.125f)<1e-5,"Overlapping audio clips mix additively");return;
 }
 if(mode=="persistence"){
  f.run(ClipTransaction{{{ClipChangeKind::resize,f.midi,0,960,1920,960}}});auto state=f.project();const auto path=f.directory/"window.opendaw";f.run(SaveProject{path});std::ifstream in(path);std::string line;std::getline(in,line);check(line=="OPENDAW_PROJECT 24","Conditional format 24");Fixture fresh(f.directory/"fresh");fresh.run(LoadProject{path});check(fresh.project()==state,"Independent reopen all clip fields");return;
 }
 if(mode=="permissions"){
  Bridge b(f.api);b.setPolicy({true,false,false,false,f.directory});unsigned serial=0;
  auto request=[&](const char* toolName,Json args){const auto name="clip-test-"+juce::String(++serial);args.getDynamicObject()->setProperty("request_id",name);args.getDynamicObject()->setProperty("expected_revision",id(f.api.snapshot().revision));args.getDynamicObject()->setProperty("bridge_epoch",b.epoch());Request r;r.clientId="clip-test";r.requestId=name;r.name=toolName;r.arguments=args;return requestJson(r);};
  auto call=[&](Json v){auto p=b.post(v);b.pump();return p->wait();};auto move=request("move_midi_clip",object({{"clip_id",id(f.midi)},{"track_id",id(f.m2)},{"start_tick",960}}));check(!bool(call(move)["ok"]),"Edit permission required");b.setPolicy({true,true,false,false,f.directory});move=request("move_midi_clip",object({{"clip_id",id(f.midi)},{"track_id",id(f.m2)},{"start_tick",960}}));check(bool(call(move)["ok"]),"Authorized move");auto revision=f.api.snapshot().revision;check(bool(call(move)["ok"]) && f.api.snapshot().revision==revision,"Idempotent retry");
  auto remove=request("delete_midi_clip",object({{"clip_id",id(f.midi)}}));check(!bool(call(remove)["ok"]),"Destructive permission required");auto stale=request("move_midi_clip",object({{"clip_id",id(f.midi)},{"track_id",id(f.m1)},{"start_tick",0}}));stale["arguments"].getDynamicObject()->setProperty("expected_revision","0");check(call(stale)["code"]==Json("stale_revision"),"Stale revision");auto epoch=request("move_midi_clip",object({{"clip_id",id(f.midi)},{"track_id",id(f.m1)},{"start_tick",0}}));epoch["arguments"].getDynamicObject()->setProperty("bridge_epoch","old");check(call(epoch)["code"]==Json("stale_epoch"),"Stale epoch");b.shutdown();return;
 }
 if(mode=="render" || mode=="noteoff" || mode=="realtime"){
  f.run(SetTrackMixerParameter{f.m1,MixerParameter::mute,mode=="render"?1.:0.});if(mode!="render")f.run(SetAudioClip{f.sound,.5,false});
  if(mode=="render"){ClipChange trim{ClipChangeKind::resize,f.sound,0,1920,-1};trim.offsetFrames=48000;trim.frames=48000;f.run(ClipTransaction{{trim}});f.run(Seek{1920});}
  f.ready();f.run(Play{});std::array<float,256> l{},r{};f.audio->render(l.data(),r.data(),256);if(mode=="render")check(std::abs(l[128]-.0625f)<1e-5,"Actual trimmed audio gain/source PCM");
  if(mode=="noteoff"){f.run(ClipTransaction{{{ClipChangeKind::remove,f.midi}}});f.ready();for(int i=0;i<300;++i)f.audio->render(l.data(),r.data(),256);check(std::all_of(l.begin(),l.end(),[](float x){return std::abs(x)<1e-5;}),"Removed playing clip leaves no stuck notes");}
  if(mode=="realtime"){const auto a=clipAllocations.load(),d=clipFrees.load();for(int i=0;i<200;++i){clipRealtime=true;f.audio->render(l.data(),r.data(),256);clipRealtime=false;}check(clipAllocations==a && clipFrees==d,"No callback allocations/frees");}return;
 }
 throw std::runtime_error("Unknown case");
}
}
int main(int argc,char** argv){try{check(argc==3,"Case and own directory");Fixture fixture(std::filesystem::u8path(argv[2]));test(fixture,argv[1]);std::cout<<"PASS clip_edit."<<argv[1]<<'\n';return 0;}catch(const std::exception& e){clipRealtime=false;std::cerr<<"FAIL clip editing: "<<e.what()<<'\n';return 1;}}
