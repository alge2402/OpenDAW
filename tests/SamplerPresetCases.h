#pragma once
#include <opendaw/control/SamplerPresets.h>
namespace samplerpresetqa
{
using namespace opendaw;using namespace model;using namespace control;using samplerqa::check;
inline SamplerSettings kit(const std::filesystem::path& d)
{
 SamplerSettings s;s.drumkit=true;s.overlap=SamplerOverlap::roundRobin;s.nextZoneId=100;s.voices=32;
 for(int n=0;n<4;++n){auto a=samplerqa::tone(48000,1,48000);std::fill(a->samples.begin(),a->samples.end(),.04f*(n+1));const auto path=d/("808-"+std::to_string(n)+".wav");samplerqa::wave(path,*a);auto z=legacySamplerZone(samplerqa::settings(*a,path));z.id=10+n*10;z.rootKey=z.keyLow=z.keyHigh=n==3?38:36;z.velocityLow=n==2?64:1;z.velocityHigh=n<2?63:127;z.mode=SamplerMode::oneShot;z.roundRobinGroup=n==3?0:1;z.variant=n==1?1:0;z.priority=n-2;z.fineTune=n;z.pan=n==3?.2:0;s.zones.push_back(z);}check(validSampler(s),"valid 808 kit");return s;
}
struct CaptureController final:PluginController
{
 std::vector<PluginEntry> catalog() const override{return {};}
 std::uint64_t generation() const noexcept override{return 1;}
 std::string scanStatus() const override{return {};}
 Result action(const PluginAction&,std::uint64_t) override{return {};}
 std::vector<PluginStatus> statuses() const override{return {};}
 std::size_t parameterCount(ObjectId) const override{return 0;}
 std::vector<PluginParameterInfo> parameters(ObjectId,std::size_t,std::size_t) const override{return {};}
 std::optional<PluginParameterInfo> parameterInfo(ObjectId,const std::string&) const override{return {};}
 Result capture(ObjectId,std::vector<std::uint8_t>&) override{return {Error::pluginUnavailable};}
 Result capturePresetState(ObjectId,std::vector<std::uint8_t>& out) override{out.assign(maxPluginStateBytes,42);return {};}
 std::vector<PluginWriteResult> pollWrites() override{return {};}
};
struct Environment
{
 std::unique_ptr<engine::AudioEngine> engine=std::make_unique<engine::AudioEngine>();CommandService api;ObjectId track{};std::array<float,256> left{},right{};
 explicit Environment(const std::filesystem::path& d):api(*engine,d/"vst-presets",d/"library") {check(engine->prepare(48000),"audio prepare");track=send(AddTrack{TrackKind::midi,"808 target"});ready();}
 ObjectId send(const Command& c){auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
 void render(){realtime=true;engine->render(left.data(),right.data(),256);realtime=false;}
 void ready(){check(engine->waitForGraph(api.snapshot().revision),"graph build");for(int i=0;i<64 && engine->telemetry().activeRevision!=api.snapshot().revision;++i)render();check(engine->telemetry().activeRevision==api.snapshot().revision,"graph adopted");}
 void wait(bool audio=true){const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(15);while(api.samplerPresetBusy()){api.pollSamplerPresets();if(audio)render();check(std::chrono::steady_clock::now()<limit,"sampler operation timeout");std::this_thread::sleep_for(std::chrono::milliseconds(1));}auto s=api.samplerPresetStatus();check(s.state==PluginOperationState::completed,errorMessage(s.result.error));}
 void assign(const SamplerSettings& s){InstrumentState i;i.kind=InstrumentKind::sampler;i.sampler=s;send(SessionTransaction{{AssignInstrument{track,i}}});ready();}
 SamplerSettings state(){for(auto& t:api.tracks().items)if(t.id==track)return t.instrument.sampler;throw std::runtime_error("missing target");}
 std::string save(std::string name="808 QA"){send(SaveSamplerPreset{track,std::move(name)});wait();return api.samplerPresetStatus().presetId;}
 double note(int key,int velocity){send(Stop{});for(int i=0;i<10;++i)render();check(api.sendLiveMidi(track,0x90,key,velocity),"MIDI accepted");for(int i=0;i<3;++i)render();return *std::max_element(left.begin(),left.end());}
};
inline void run(const std::string& c,const std::filesystem::path& d)
{
 auto settings=kit(d);SamplerPresetStore store(d/"store");SamplerPreset p;p.name="My 808";p.settings=settings;
 if(c=="roundtrip")
 {
  p.settings.gain=.73;p.settings.rootKey=42;p.settings.semitones=-4;p.settings.loadSerial=7;p.settings.zones[0].loadSerial=9;p.settings.zones[0].mode=SamplerMode::gate;p.settings.zones[0].loop=true;p.settings.zones[0].loopStart=10;p.settings.zones[0].loopEnd=100;p.settings.zones[1].enabled=false;
  check(store.save(p).ok(),"save all fields");SamplerPreset out;check(store.read(p.id,out).ok() && out.settings==p.settings && out.name==p.name && out.id==p.id,"all sampler fields roundtrip");return;
 }
 if(c=="corruption")
 {
  check(store.save(p).ok(),"save corrupt fixture");const auto path=store.directory()/(p.id+".odsampler");std::ifstream in(path,std::ios::binary);std::vector<char> bytes((std::istreambuf_iterator<char>(in)),{});in.close();
  for(std::size_t n=0;n<bytes.size();++n){auto copy=bytes;copy[n]^=1;{std::ofstream out(path,std::ios::binary|std::ios::trunc);out.write(copy.data(),copy.size());}SamplerPreset previous;previous.name="unchanged";check(!store.read(p.id,previous).ok() && previous.name=="unchanged","checksum rejects every single-byte corruption without replacing output");}
  auto entries=store.list();check(std::any_of(entries.begin(),entries.end(),[&](const auto& e){return e.id==p.id && !e.result.ok();}),"damaged entry remains visible");check(store.remove({p.id,p.id}).ok(),"delete damaged entry with stable ID");return;
 }
 if(c=="names")
 {
  check(store.save(p).ok(),"first name");auto other=p;check(store.save(other).ok() && p.id!=other.id,"same name distinct IDs");check(store.rename({p.id,"Renamed","stale"}).error==Error::staleRevision,"stale rename");check(store.rename({p.id,"Renamed",p.name}).ok(),"rename");check(store.remove({p.id,p.name}).error==Error::staleRevision,"stale delete");check(store.remove({p.id,"Renamed"}).ok(),"delete");SamplerPreset read;check(store.read(other.id,read).ok(),"other duplicate survives");return;
 }
 if(c=="validation")
 {
  p.settings.zones[0].gain=std::numeric_limits<double>::quiet_NaN();check(!store.save(p).ok(),"NaN rejected");p.settings=settings;p.settings.zones[1].id=p.settings.zones[0].id;check(!store.save(p).ok(),"duplicate zone IDs");p.settings=settings;p.settings.zones[0].path="../relative.wav";check(!store.save(p).ok(),"v1 relative paths rejected");check(store.read("../../escape",p).error==Error::invalidPresetId,"no traversal");p.settings=settings;p.name="";check(store.save(p).error==Error::invalidSamplerPreset,"empty name");return;
 }
 if(c=="atomic")
 {
  check(store.save(p).ok(),"atomic seed");std::stop_source stop;stop.request_stop();check(store.rename({p.id,"No commit",p.name},stop.get_token()).error==Error::operationCancelled,"cancel before rename commit");SamplerPreset out;check(store.read(p.id,out).ok() && out.name==p.name,"previous file intact");for(const auto& e:std::filesystem::directory_iterator(store.directory()))check(e.path().extension()!=".tmp","no orphan temp files");
#if defined(_WIN32)
  const auto path=store.directory()/(p.id+".odsampler");auto lockFile=[&]{const auto h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);check(h!=INVALID_HANDLE_VALUE,"open QA sharing lock");return h;};
  auto handle=lockFile();std::jthread release([handle]{std::this_thread::sleep_for(std::chrono::milliseconds(50));CloseHandle(handle);});const auto started=std::chrono::steady_clock::now();check(store.rename({p.id,"After transient lock",p.name}).ok(),"bounded atomic replacement recovers from transient sharing lock");release.join();check(store.read(p.id,out).ok() && out.name=="After transient lock","recovered rename content");
  handle=lockFile();const auto blocked=std::chrono::steady_clock::now();const auto failed=store.rename({p.id,"Never committed","After transient lock"});const auto duration=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-blocked).count();CloseHandle(handle);check(failed.error==Error::ioFailure && duration<500 && store.read(p.id,out).ok() && out.name=="After transient lock","permanent lock remains a bounded failure with old file intact");
  std::cout<<"PRESET_FILE_LOCK recovered=1 blocked_ms="<<duration<<" total_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<'\n';
  for(const auto& entry:std::filesystem::directory_iterator(store.directory()))check(entry.path().extension()!=".tmp","lock retry leaves no temp file");
#endif
  return;
 }
 if(c=="paths")
 {
  auto actual=defaultSamplerPresetDirectory();check(actual.is_absolute() && actual.filename()=="SamplerPresets" && actual.parent_path().filename()=="OpenDAW","user library location");
#if defined(_WIN32)
  check(actual.wstring().find(L"AppData")!=std::wstring::npos,"Windows APPDATA root");
#endif
  SamplerPresetStore relative("relative-build-dir");check(relative.save(p).error==Error::ioFailure,"no relative/build fallback");check(store.save(p).ok(),"external refs");check(std::filesystem::file_size(store.directory()/(p.id+".odsampler"))<8192,"metadata only, no WAV copies");return;
 }
 Environment f(d);f.assign(settings);auto id=f.save();
 if(c=="reset")
 {
  auto first=f.note(36,40);check(first>.005,"old gate audible");f.send(LoadSamplerPreset{id,f.track});f.wait();for(int n=0;n<24;++n)f.render();check(std::all_of(f.left.begin(),f.left.end(),[](float v){return std::abs(v)<1e-7;}),"identical preset ends old one-shot voices");check(f.api.sendLiveMidi(f.track,0x90,36,40),"new note");for(int n=0;n<3;++n)f.render();check(std::abs(*std::max_element(f.left.begin(),f.left.end())-first)<1e-6,"same preset resets RR cursor");return;
 }
 if(c=="failure")
 {
  const auto rev=f.api.snapshot().revision;{std::ofstream out(d/"library"/(id+".odsampler"),std::ios::binary|std::ios::trunc);out<<"damaged";}
  f.send(LoadSamplerPreset{id,f.track});const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(f.api.samplerPresetBusy()){f.api.pollSamplerPresets();f.render();check(std::chrono::steady_clock::now()<limit,"failure completion");std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(f.api.samplerPresetStatus().result.error==Error::invalidSamplerPreset && f.api.snapshot().revision==rev && f.state()==settings && f.note(38,100)>.01,"bad preset leaves current instrument audible and history unchanged");
  const auto goodId=f.save("Budget test");ProjectSaveSnapshot snapshot;check(f.api.prepareProjectSave(snapshot).ok(),"snapshot for budget fixture");auto project=std::make_shared<ProjectState>(*snapshot.project);
  PluginDescription description{"vst3:1234:qa","QA","OpenDAW QA","qa.vst3","Effect",1234,false,2,2};
  constexpr auto effectCount=maxSongPluginStateBytes/maxPluginStateBytes;
  for(std::size_t n=0;n<effectCount;++n){auto added=applyPluginTransaction(*project,PluginTransaction{{LoadPlugin{f.track,0,false,description}}});check(added.ok(),"effect budget setup");check(applyPluginTransaction(*project,PluginTransaction{{SetPluginState{added.id,std::vector<std::uint8_t>(maxPluginStateBytes,7)}}}).ok(),"effect state setup");}
  description.instrument=true;description.inputs=0;description.category="Instrument";check(applyPluginTransaction(*project,PluginTransaction{{LoadPlugin{f.track,0,true,description}}}).ok() && validProject(*project),"valid current song exactly at state budget");check(f.api.installLoadedProject({},project,f.api.snapshot().revision).ok(),"install budget fixture");f.ready();
  CaptureController backend;f.api.setPluginController(&backend);const auto before=f.api.snapshot().revision;f.send(LoadSamplerPreset{goodId,f.track});const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
  while(f.api.samplerPresetBusy()){f.api.pollSamplerPresets();f.render();check(std::chrono::steady_clock::now()<deadline,"budget validation timeout");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
  f.api.setPluginController(nullptr);check(f.api.samplerPresetStatus().result.error==Error::limitExceeded && f.api.snapshot().revision==before && f.api.pluginSlots().items.size()==effectCount+1,"captured native state cannot install an invalid Undo snapshot");return;
 }
 if(c=="save_generation")
 {
  f.send(SaveSamplerPreset{f.track,"Old project snapshot"});auto project=std::make_shared<ProjectState>();project->nextId=50;Track t;t.id=f.track;t.name="New project same track ID";t.instrument.kind=InstrumentKind::sampler;project->tracks.push_back(t);
  check(f.api.installLoadedProject({},project,f.api.snapshot().revision).ok(),"replace project during background save");f.wait();check(f.api.samplerPresetBinding(f.track).id.empty(),"late save cannot bind another project with reused track IDs");return;
 }
 if(c=="commands")
 {
  f.send(ListSamplerPresets{});f.wait();check(!f.api.savedSamplerPresets().items.empty(),"list command");check(f.api.savedSamplerPresets(0,0).result.error==Error::invalidPage,"bounded list");check(f.api.execute(LoadSamplerPreset{id,999999}).error==Error::trackNotFound,"stable target validation");f.send(RenameSamplerPreset{id,"808 renamed","808 QA"});f.wait();check(f.api.samplerPresetBinding(f.track).name=="808 renamed","binding renamed");f.send(DeleteSamplerPreset{id,"808 renamed"});f.wait();check(f.state()==settings && f.api.samplerPresetBinding(f.track).id.empty(),"delete leaves instrument");return;
 }
 if(c=="adoption")
 {
  f.send(LoadSamplerPreset{id,f.track});check(f.api.execute(StartAudioEngine{}).error==Error::busy,"audio start cannot supersede a graph still being prepared");const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(10);
  while(f.api.samplerPresetStatus().phase!="SAMPLER_GRAPH_UPDATE"){f.api.pollSamplerPresets();check(std::chrono::steady_clock::now()<limit,"publication timeout");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
  check(f.api.samplerPresetBusy() && f.engine->telemetry().activeRevision!=f.api.snapshot().revision,"publication is not audio adoption");check(f.api.execute(SetTempo{90}).error==Error::busy,"no intervening edits during load");f.wait();check(!f.api.samplerPresetBinding(f.track).dirty,"binding clean only after adoption");return;
 }
 if(c=="history")
 {
  auto changed=settings;changed.zones[0].gain=.3;f.assign(changed);f.send(LoadSamplerPreset{id,f.track});f.wait();check(f.state()==settings,"loaded mapping");f.send(Undo{});f.ready();check(f.state()==changed && f.api.samplerPresetBinding(f.track).dirty,"one undo restores previous settings");f.send(Redo{});f.ready();check(f.state()==settings && !f.api.samplerPresetBinding(f.track).dirty,"redo restores preset");return;
 }
 if(c=="clips")
 {
  const auto clip=f.send(AddMidiClip{f.track,{1,1,0},960,"Keep me"});f.send(CreateNotes{clip,{{24,0,960,110,1}}});f.send(SetTrackMidiTranspose{f.track,12});f.ready();const auto before=f.api.notes(clip).items;f.send(Play{});for(int n=0;n<3;++n)f.render();check(*std::max_element(f.left.begin(),f.left.end())>.01,"clip playing before preset switch");
  f.send(LoadSamplerPreset{id,f.track});f.wait();check(f.api.clips(f.track).items.size()==1 && f.api.clips(f.track).items[0].id==clip && f.api.notes(clip).items==before && f.api.tracks().items[0].midiTranspose==12 && f.api.snapshot().playing,"running clip and raw notes/transpose survive preset switch");f.send(Seek{0});for(int n=0;n<4;++n)f.render();check(*std::max_element(f.left.begin(),f.left.end())>.01,"clip replays through restored mapping with transpose once");return;
 }
 if(c=="missing")
 {
  const auto file=std::filesystem::u8path(settings.zones[0].path);std::filesystem::remove(file);f.send(ListSamplerPresets{});f.wait();bool listed=false;for(const auto& e:f.api.savedSamplerPresets().items)if(e.id==id)listed=e.result.ok() && e.missingFiles==1;check(listed,"missing WAV preset listed");f.send(LoadSamplerPreset{id,f.track});f.wait();auto b=f.engine->buildStatus();check(!b->samplers[0].zones[0].error.empty(),"missing zone warning");check(f.note(38,100)>.01,"healthy zone still audible");auto z=settings.zones[0];z.path=settings.zones[3].path;++z.loadSerial;f.send(SessionTransaction{{UpdateSamplerZone{f.track,z}}});f.ready();check(f.engine->buildStatus()->samplers[0].zones[0].error.empty(),"relink restores missing zone");return;
 }
 if(c=="fast")
 {for(int n=0;n<12;++n){const auto next=f.save("rapid "+std::to_string(n));f.send(LoadSamplerPreset{next,f.track});f.wait();check(f.state()==settings,"rapid save/reload");}return;}
 if(c=="shutdown")
 {f.send(LoadSamplerPreset{id,f.track});for(int n=0;n<20 && f.api.samplerPresetStatus().phase=="SAMPLER_READ";++n){f.api.pollSamplerPresets();std::this_thread::sleep_for(std::chrono::milliseconds(1));}return;}
 if(c=="audio" || c=="realtime")
 {
  f.send(LoadSamplerPreset{id,f.track});f.wait();auto before=f.note(36,40);check(before>.005,"loaded velocity layer audible");check(f.api.sendLiveMidi(f.track,0x80,36,0),"off");check(f.api.sendLiveMidi(f.track,0x90,36,40),"second RR");for(int n=0;n<3;++n)f.render();auto after=*std::max_element(f.left.begin(),f.left.end());check(after>before*2.8 && after<before*3.2,"restored RR alternates variants");check(f.note(36,110)>before*2,"restored high velocity layer");
  std::array<double,400> times{};for(auto& t:times){const auto start=std::chrono::steady_clock::now();f.render();t=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();}std::sort(times.begin(),times.end());std::cout<<"PRESET_RT p99_us="<<times[396]<<" max_us="<<times.back()<<" allocations="<<allocations<<" frees="<<frees<<'\n';check(!allocations && !frees && times[396]<256e6/48000,"restored preset RT budget");return;
 }
 throw std::runtime_error("unknown preset case");
}
}
