#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/midi/MidiFile.h>
#include "SoundFontFixtures.h"
#include "SamplerFixtures.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <map>
#include <atomic>
#include <cstdlib>
#include <new>
thread_local bool arrangerRT=false;std::atomic<unsigned> arrangerAllocations{},arrangerFrees{};
void* operator new(std::size_t n){if(arrangerRT)++arrangerAllocations;if(auto p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{if(arrangerRT&&p)++arrangerFrees;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct E{ObjectId track{},id{};std::uint64_t frame{};int status{},pitch{},velocity{};};
struct Sink:engine::MidiSink
{
    std::array<E,32768> data{};std::size_t count{};
    void processMidi(const engine::MidiOutput& e) noexcept override{if(count<data.size()&&!e.data.empty())data[count++]={e.trackId,e.id,e.sampleFrame,e.status,e.data[0],e.data.size()>1?e.data[1]:0};}
    int ons(ObjectId track=0,int pitch=-1)const{int n=0;for(std::size_t i=0;i<count;++i){auto e=data[i];if((!track||e.track==track)&&(e.status&0xf0)==0x90&&e.velocity&&(pitch<0||e.pitch==pitch))++n;}return n;}
};
struct F
{
    Sink sink;std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();std::unique_ptr<CommandService> api;std::filesystem::path dir,assets;std::array<float,256> l{},r{};
    F(std::filesystem::path d,std::filesystem::path a):dir(d/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())),assets(a)
    {std::filesystem::create_directories(dir);check(audio->setMidiSink(&sink),"Sink");check(audio->prepare(48000),"Prepare");api=std::make_unique<CommandService>(*audio,dir/"presets",dir/"samplers");api->setArrangerStyleDirectory(assets);command(LoadArrangerStyle{assets/"pop.odstyle"});command(SetTempo{400});ready();}
    ObjectId command(const Command& c){auto result=api->execute(c);check(result.ok(),errorMessage(result.error));return result.id;}
    void ready(){check(audio->waitForGraph(api->snapshot().revision),"Graph ready");audio->render(l.data(),r.data(),0);}
    void render(int blocks=1){for(int i=0;i<blocks;++i)audio->render(l.data(),r.data(),256);}
    // Do not render an extra block after reaching the requested clock position: it can cross the next section boundary.
    void until(double tick){int limit=0;while(audio->telemetry().positionTicks<tick&&limit++<20000)render();check(limit<20000,"Shared song clock advances");}
    void midi(int status,int a,int b=0){check(api->sendLiveMidi(0,std::uint8_t(status),std::uint8_t(a),std::uint8_t(b),1),"Input");}
    void chord(std::initializer_list<int> notes){for(int n:notes)midi(0x90,n,100);render();}
    void release(std::initializer_list<int> notes){for(int n:notes)midi(0x80,n);render();}
    void action(engine::ArrangerOperation o){command(ArrangerAction{o});render();}
    ArrangerSettings config()const{return api->arrangerSettings();}
    void config(ArrangerSettings a){command(ArrangerEdit{a});ready();}
};
void chords(const std::string& mode)
{
    if(mode=="harmony")
    {Chord major{0,0,ChordType::major,0,true},minor=major;minor.type=ChordType::minor;check(harmonizePitch(major,1,60,48,84)==64&&harmonizePitch(minor,1,60,48,84)==63,"Quality-aware thirds");minor.type=ChordType::minor7;check(harmonizePitch(minor,3,60,48,84)==70,"Minor seventh");major.root=11;check(harmonizePitch(major,0,36,28,42)==35,"Bass register folds by octaves");return;}
    std::array<bool,128> notes{};
    if(mode=="ambiguity"){notes[48]=notes[52]=notes[56]=true;auto c=recognizeChord(notes,0,59);check(c.valid&&c.ambiguous&&c.type==ChordType::augmented,"Augmented ambiguity shown");auto prev=c;prev.root=4;check(recognizeChord(notes,0,59,prev).root==4,"Previous interpretation wins");return;}
    if(mode=="incomplete"){notes[48]=notes[52]=notes[60]=true;auto c=recognizeChord(notes,0,64);check(c.valid&&c.ambiguous&&c.type==ChordType::major,"Doubled root/third partial voicing explicit ambiguity");notes[60]=false;check(!recognizeChord(notes,0,64).valid,"Bare third is not a guessed chord");return;}
    constexpr int intervals[10][4]={{0,4,7,-1},{0,3,7,-1},{0,4,7,11},{0,3,7,10},{0,4,7,10},{0,2,7,-1},{0,5,7,-1},{0,3,6,-1},{0,4,8,-1},{0,7,-1,-1}};
    for(int type=0;type<10;++type)for(int root=0;root<12;++root)
    {notes={};for(int i=0;i<4;++i)if(intervals[type][i]>=0)notes[36+root+intervals[type][i]]=true;Chord previous{root,root,static_cast<ChordType>(type),0,true};auto c=recognizeChord(notes,0,80,previous);check(c.valid&&c.root==root&&int(c.type)==type,"All ten types in twelve keys");if(mode=="inversions"){for(int i=0;i<4;++i)if(intervals[type][i]>=0){notes={};for(int j=0;j<4;++j)if(intervals[type][j]>=0)notes[36+root+intervals[type][j]+(j<i?12:0)]=true;c=recognizeChord(notes,0,90,previous);check(c.valid&&c.root==root&&int(c.type)==type,"Inversion/octave stable interpretation");}}}
}
void run(const std::string& mode,F& f)
{
    using O=engine::ArrangerOperation;
    if(mode=="styles"||mode=="corruption")
    {
        auto styles=f.api->arrangerStyles();check(styles.size()==5,"Five original styles discovered");std::vector<std::vector<StyleEvent>> rhythms;
        for(const auto& e:styles){std::ifstream in(e.path);ArrangerStyle s;check(readArrangerStyle(in,s),"Read style");std::stringstream out;check(writeArrangerStyle(out,s),"Write style");ArrangerStyle copy;check(readArrangerStyle(out,copy)&&copy==s,"Style roundtrip");rhythms.push_back(s.sections[1].events);s.name="Quoted \"name\"";std::stringstream quoted;check(writeArrangerStyle(quoted,s)&&readArrangerStyle(quoted,copy)&&copy==s,"Quoted style name roundtrip");}
        for(std::size_t i=0;i<rhythms.size();++i)for(std::size_t j=0;j<i;++j)check(rhythms[i]!=rhythms[j],"Audibly distinct rhythm events");
        auto bad=f.config().style;bad.sections[1].events[0].length=std::numeric_limits<int>::max();check(!validArrangerStyle(bad),"Event arithmetic overflow rejected");bad=f.config().style;bad.denominator=8;check(!validArrangerStyle(bad),"Only tested 4/4 accepted");std::istringstream hostile("OPENDAW_STYLE 1 STYLE \"x\" \"x\" \"x\" \"x\" 100 4 4 PARTS 999999999");check(!readArrangerStyle(hostile,bad),"Bounded parser");return;
    }
    if(mode=="right_hand"||mode=="release"||mode=="sustain")
    {f.chord({48,52,55});auto c=f.api->arrangerStatus().chord;check(c.valid&&c.root==0&&c.type==ChordType::major,"C major");f.chord({72,75,79});check(f.api->arrangerStatus().chord==c,"Right hand isolated");if(mode=="sustain"){f.midi(0xb0,64,127);f.release({48,52,55});check(f.api->arrangerStatus().chord.valid,"Pedal retains chord");f.midi(0xb0,64,0);f.render();}else f.release({48,52,55});check(f.api->arrangerStatus().chord.valid&&f.api->arrangerStatus().chordHeld,"Hold last chord documented");return;}
    if(mode=="sync")
    {f.command(ArrangerAction{O::syncStart});f.chord({72,76,79});check(f.api->arrangerStatus().syncArmed&&!f.api->arrangerStatus().running,"Right hand cannot sync-start");f.chord({48,52,55});f.render(3);check(f.api->arrangerStatus().running&&f.audio->telemetry().playing,"First left chord starts shared transport");return;}
    f.chord({48,52,55});f.action(O::start);f.render(2);
    if(mode=="generated"||mode=="drums"||mode=="polyphony")
    {f.until(3840);const auto a=f.config();check(f.sink.ons(a.parts[0].trackId)>3&&f.sink.ons(a.parts[1].trackId,36)>0&&f.sink.ons(a.parts[2].trackId,64)>0,"Drums bass and major harmony emitted");for(std::size_t i=0;i<f.sink.count;++i)if(f.sink.data[i].track==a.parts[0].trackId)check((f.sink.data[i].status&15)==9,"GM drum channel ten");return;}
    if(mode=="variation")
    {auto c=f.config();c.variation=3;f.config(c);f.until(3800);std::cout<<"boundary_target=3800 actual_tick="<<f.audio->telemetry().positionTicks<<" published_section="<<int(f.api->arrangerStatus().section)<<'\n';check(f.api->arrangerStatus().section==ArrangerSection::mainA,"Variation deferred until bar");f.until(3900);check(f.api->arrangerStatus().section==ArrangerSection::mainD,"Main D on bar");return;}
    if(mode=="intro"||mode=="fill"||mode=="break"||mode=="ending")
    {auto op=mode=="intro"?O::intro:mode=="fill"?O::fill:mode=="break"?O::breakSection:O::ending;f.action(op);f.until(3900);int expected=mode=="intro"?0:mode=="fill"?5:mode=="break"?6:7;check(int(f.api->arrangerStatus().section)==expected,"Transition on next bar");f.until(7800);if(mode=="ending")check(!f.api->arrangerStatus().running,"Ending stops accompaniment");else check(f.api->arrangerStatus().section==ArrangerSection::mainA,"Return to selected main");return;}
    if(mode=="rapid")
    {f.until(1100);f.release({48,52,55});f.chord({45,48,52});f.release({45,48,52});f.chord({48,52,55});f.sink.count=0;f.until(2200);check(f.sink.ons(f.config().parts[2].trackId,64)>0&&f.sink.ons(f.config().parts[2].trackId,69)==0,"Obsolete pending chord cancelled before boundary");return;}
    if(mode=="seek")
    {f.until(1000);f.command(Seek{3840*8+1000});f.render(3);check(f.api->arrangerStatus().running,"Seek keeps generator synchronized");auto status=f.api->arrangerStatus();check(status.originTick>=3840*8&&status.originTick<3840*9,"Seek phase uses shared absolute bar");return;}
    if(mode=="capture_loss")
    {f.action(O::captureStart);f.until(2000);f.api->midiInputLost();f.render(3);auto state=f.api->arrangerStatus();check(!state.running&&state.captureFailed&&state.takeReady&&state.error==6,"Device loss marks an interrupted take");check(!f.api->execute(CommitArrangerToMidi{}).ok(),"Interrupted take never silently committed");return;}
    if(mode=="chord_change")
    {f.until(1000);f.release({48,52,55});f.chord({45,48,52});f.until(2200);check(f.api->arrangerStatus().chord.root==9&&f.api->arrangerStatus().chord.type==ChordType::minor,"A minor detected");check(f.sink.ons(f.config().parts[2].trackId,69)>0||f.sink.ons(f.config().parts[2].trackId,72)>0,"Harmonic revoice");return;}
    if(mode=="split")
    {auto cfg=f.config();cfg.high=47;cfg.holdLast=false;f.config(cfg);f.render();check(!f.api->arrangerStatus().chord.valid,"Existing held keys reevaluated after split change");f.chord({36,40,43});check(f.api->arrangerStatus().chord.valid,"New split accepts low chord");return;}
    if(mode=="stop_release")
    {auto cfg=f.config();cfg.stopOnRelease=true;f.config(cfg);f.release({48,52,55});f.render();check(!f.api->arrangerStatus().running,"Optional release stops accompaniment");return;}
    if(mode=="capture_guards")
    {f.command(SetLoopRegion{0,3840});f.command(SetLoopEnabled{true});f.ready();check(!f.api->execute(ArrangerAction{O::captureStart}).ok(),"Loop recording explicitly rejected");f.command(SetLoopEnabled{false});f.ready();f.command(ArrangerAction{O::captureStart});check(!f.api->execute(SetTrackMixerParameter{f.config().parts[0].trackId,MixerParameter::volume,.5}).ok(),"Pending record request locks configuration immediately");f.render();f.action(O::captureStop);f.render();check(!f.api->execute(LoadArrangerStyle{f.assets/"dance.odstyle"}).ok(),"Completed take cannot be silently discarded by style edit");return;}
    if(mode=="tempo"||mode=="loop")
    {f.until(800);if(mode=="tempo"){const auto rh=f.api->keyboardPerformance().zones.front().trackId;f.chord({76});f.midi(0xb0,64,127);f.render();f.sink.count=0;f.command(SetTempo{200});f.ready();f.render(3);for(std::size_t i=0;i<f.sink.count;++i){const auto e=f.sink.data[i];check(!(e.track==rh&&e.pitch==76&&(e.status&0xf0)==0x80),"Held right hand survives tempo graph replacement");}f.release({76});f.midi(0xb0,64,0);f.render();}else {f.command(SetLoopRegion{0,3840});f.command(SetLoopEnabled{true});f.ready();}f.render(600);check(f.api->arrangerStatus().running&&f.audio->telemetry().fault==engine::RenderFault::none,"Clock edit remains safe");f.action(O::stop);f.render(50);return;}
    if(mode=="style_change")
    {f.until(600);f.command(LoadArrangerStyle{f.assets/"dance.odstyle"});f.ready();f.until(4000);check(f.api->arrangerStatus().running&&f.config().style.id=="dance","Style handoff continues on song clock");return;}
    if(mode=="mode"||mode=="loss"||mode=="stop")
    {if(mode=="mode"){KeyboardCommand c;c.enabled=true;f.command(c);f.ready();}else if(mode=="loss")f.api->midiInputLost();else f.action(O::stop);f.render(50);check(!f.api->arrangerStatus().running,"Mode/loss/stop releases arranger");if(mode=="mode"){const auto part=f.config().parts[1].trackId;f.command(DeleteTrack{part});f.ready();check(!f.config().parts[1].trackId&&!f.config().parts[1].enabled&&!f.config().style.id.empty(),"Deleting a part retains style and disables its reference");f.command(PerformancePreset{PerformancePreset::Action::save,"Removed part"});f.command(PerformancePreset{PerformancePreset::Action::load,"Removed part"});f.ready();check(!f.config().parts[1].trackId,"Disabled missing part survives preset");f.command(LoadArrangerStyle{f.assets/"pop.odstyle"});f.ready();check(f.config().parts[1].trackId!=0,"Reloading style repairs deleted part destination");}return;}
    if(mode=="meter")
    {f.command(SetTimeSignature{{3,4}});f.ready();f.render();check(!f.api->arrangerStatus().running&&f.api->arrangerStatus().error==1,"Incompatible time signature rejected");return;}
    if(mode=="recording"||mode=="commit"||mode=="storage"||mode=="presets")
    {
        if(mode=="storage"){ProjectSaveSnapshot saved;check(f.api->prepareProjectSave(saved).ok(),"Snapshot");check(writeProjectFile(f.dir/"p.opendaw",*saved.project,saved.nextId).ok(),"Project save");ProjectState restored;check(readProjectFile(f.dir/"p.opendaw",restored).ok()&&restored.arranger==f.config(),"Project format 20 roundtrip");return;}
        if(mode=="presets"){f.command(PerformancePreset{PerformancePreset::Action::save,"Arranger"});f.command(PerformancePreset{PerformancePreset::Action::load,"Arranger"});f.ready();check(f.config().style.id=="pop"&&f.api->keyboardPerformance().zones.size()==1,"Extended performance preset restores full style and parts");return;}
        f.action(O::captureStart);f.chord({72,76,79});f.until(1000);auto variation=f.config();variation.variation=1;f.config(variation);f.until(3800);std::cout<<"boundary_target=3800 actual_tick="<<f.audio->telemetry().positionTicks<<" published_section="<<int(f.api->arrangerStatus().section)<<'\n';check(f.api->arrangerStatus().section==ArrangerSection::mainA,"Recorded variation remains bar-quantized");f.until(4000);check(f.api->arrangerStatus().section==ArrangerSection::mainB&&f.api->arrangerStatus().recording,"Main B changes during a protected live take");f.until(8000);f.release({72,76,79});f.action(O::captureStop);f.render(3);check(f.api->arrangerStatus().takeReady&&!f.api->arrangerStatus().captureFailed,"Complete take acknowledged");f.command(CommitArrangerToMidi{});f.ready();auto info=f.api->arrangerCommitInfo();check(info.generatedNotes>10&&info.inputNotes>=6&&info.keyboardNotes>=3&&info.clips>=5,"Input and accompaniment committed separately");check(!f.config().enabled&&!f.api->arrangerStatus().running,"Commit prevents live/playback doubling");for(std::size_t i=0;i<5;++i)check(!f.api->clips(f.config().parts[i].trackId).items.empty()||i>2,"Generated parts are ordinary clips");f.command(ExportMidiFile{f.dir/"take.mid",1,960});check(std::filesystem::file_size(f.dir/"take.mid")>50,"Committed MIDI exports");auto exported=midi::readSmf(f.dir/"take.mid");check(exported.report.ok(),"Read real exported SMF");std::size_t exportedNotes=0;for(const auto& t:exported.project.tracks)for(const auto& clip:t.clips)exportedNotes+=clip.notes.size();check(exportedNotes==info.generatedNotes+info.keyboardNotes,"Raw annotation notes do not double exported performance");ProjectSaveSnapshot take;check(f.api->prepareProjectSave(take).ok()&&writeProjectFile(f.dir/"take.opendaw",*take.project,take.nextId).ok(),"Save committed performance");ProjectState reopened;check(readProjectFile(f.dir/"take.opendaw",reopened).ok()&&reopened==*take.project,"Reopen keeps editable notes, control flags and instruments");return;
    }
    if(mode=="realtime")
    {auto before=diagnostics::realtimeViolations();double maximum=0;for(int i=0;i<500;++i){const auto start=std::chrono::steady_clock::now();arrangerRT=true;f.render();arrangerRT=false;maximum=std::max(maximum,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}check(!arrangerAllocations&&!arrangerFrees&&diagnostics::realtimeViolations()==before,"No RT allocation/free/IO");check(maximum<256000.0/48000,"Arranger callback deadline");std::cout<<"arranger_max_callback_ms="<<maximum<<'\n';return;}
    if(mode=="soundfont_guard")
    {f.action(O::stop);const auto track=f.config().parts[1].trackId;const auto path=f.dir/"required.sf2";sfFixtures::write(path,sfFixtures::font(false,{}));const auto font=f.command(SessionTransaction{{LoadSoundFont{path,"Required base"}}});f.command(SessionTransaction{{AssignInstrument{track,{InstrumentKind::soundFont,font,0,0}}}});f.ready();std::filesystem::rename(path,f.dir/"missing-required.sf2");f.command(SetTempo{399});f.ready();check(f.api->execute(ArrangerAction{O::start}).error==Error::invalidInstrument,"Required SoundFont remains strictly validated when no VSTi replaces it");return;}
    if(mode=="missing")
    {f.action(O::stop);auto file=f.dir/"missing.wav";auto data=samplerqa::tone();samplerqa::wave(file,*data);InstrumentState s;s.kind=InstrumentKind::sampler;s.sampler=samplerqa::settings(*data,file);const auto track=f.config().parts[1].trackId;f.command(SessionTransaction{{AssignInstrument{track,s}}});f.ready();std::filesystem::rename(file,f.dir/"moved.wav");f.command(SessionTransaction{{AssignInstrument{track,InstrumentState{}}}});f.command(SessionTransaction{{AssignInstrument{track,s}}});f.ready();check(!f.api->execute(ArrangerAction{O::start}).ok(),"Missing sampler is not reported ready");return;}
    if(mode=="sampler"||mode=="soundfont")
    {
        f.action(O::stop);const auto track=f.config().parts[1].trackId;
        if(mode=="sampler"){auto data=samplerqa::tone();auto file=f.dir/"bass.wav";samplerqa::wave(file,*data);InstrumentState s;s.kind=InstrumentKind::sampler;s.sampler=samplerqa::settings(*data,file);f.command(SessionTransaction{{AssignInstrument{track,s}}});}
        else {auto path=f.dir/"font.sf2";sfFixtures::write(path,sfFixtures::font(false,{}));auto font=f.command(SessionTransaction{{LoadSoundFont{path,"Style SF"}}});f.command(SessionTransaction{{AssignInstrument{track,{InstrumentKind::soundFont,font,0,0}}}});}
        f.ready();f.action(O::start);f.render(20);double energy=0;for(float v:f.l)energy+=v*v;check(energy>0,"Existing instrument produces PCM");return;
    }
    throw std::runtime_error("Unknown arranger case");
}
}
int main(int argc,char** argv)
{try{check(argc==4,"Case directory assets");std::string mode=argv[1];if(mode=="chords"||mode=="inversions"||mode=="ambiguity"||mode=="incomplete"||mode=="harmony")chords(mode);else {auto f=std::make_unique<F>(std::filesystem::absolute(std::filesystem::u8path(argv[2])),std::filesystem::u8path(argv[3]));run(mode,*f);}std::cout<<"PASS arranger."<<mode<<'\n';return 0;}catch(const std::exception& e){arrangerRT=false;std::cerr<<"FAIL arranger: "<<e.what()<<'\n';return 1;}}
