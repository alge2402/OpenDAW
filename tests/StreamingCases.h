#pragma once
#include "StreamingFixtures.h"
#include <opendaw/model/Diagnostics.h>
#if defined(_WIN32)
#include <winioctl.h>
#endif
namespace streamingqa
{
using namespace opendaw;using namespace model;using namespace control;using samplerqa::check;
inline void sparseWave(const std::filesystem::path& path,std::uint64_t frames=40ull*1024*1024,unsigned channels=1,unsigned rate=48000,bool rf64=false)
{
 std::ofstream o(path,std::ios::binary|std::ios::trunc);
#if defined(_WIN32)
 const auto handle=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(handle!=INVALID_HANDLE_VALUE){DWORD returned{};DeviceIoControl(handle,FSCTL_SET_SPARSE,nullptr,0,nullptr,0,&returned,nullptr);CloseHandle(handle);}
#endif
 auto put=[&](std::uint64_t n,int bytes){for(int i=0;i<bytes;++i)o.put(static_cast<char>(n>>(8*i)));};const auto bytes=frames*channels*4;
 o.write(rf64?"RF64":"RIFF",4);put(rf64?0xffffffffu:36+bytes,4);o.write("WAVE",4);
 if(rf64){o.write("ds64",4);put(28,4);put(bytes+72,8);put(bytes,8);put(frames,8);put(0,4);}
 o.write("fmt ",4);put(16,4);put(3,2);put(channels,2);put(rate,4);put(rate*channels*4,4);put(channels*4,2);put(32,2);o.write("data",4);put(rf64?0xffffffffu:bytes,4);const auto start=o.tellp();
 const auto head=std::min<std::uint64_t>(frames,engine::streamBlockFrames*8);
 for(std::uint64_t n=0;n<head;++n)for(unsigned c=0;c<channels;++c)put(std::bit_cast<std::uint32_t>(static_cast<float>(.1*std::sin(2*std::numbers::pi*220*n/rate))*(c?-.5f:1.f)),4);
 if(frames>head){o.seekp(static_cast<std::streamoff>(start)+static_cast<std::streamoff>(bytes-1));o.put(0);}check(static_cast<bool>(o),"sparse QA wave");
}
struct Fixture
{
 std::unique_ptr<engine::AudioEngine> audio;CommandService api;ObjectId track{};std::array<float,256> left{},right{};SamplerSettings state;
 Fixture(const std::filesystem::path& dir,engine::StreamingConfig config={}):audio(std::make_unique<engine::AudioEngine>(config)),api(*audio,dir/"plugins",dir/"presets"){check(audio->prepare(48000),"prepare");track=send(AddTrack{TrackKind::midi,"Streaming QA"});ready();}
 ObjectId send(const Command& c){auto result=api.execute(c);check(result.ok(),errorMessage(result.error));return result.id;}
 void ready(){check(audio->waitForGraph(api.snapshot().revision,std::chrono::seconds(30)),"stream graph ready");for(int i=0;i<64 && audio->telemetry().activeRevision!=api.snapshot().revision;++i)render();check(audio->telemetry().activeRevision==api.snapshot().revision,"stream graph adopted");}
 void assign(SamplerSettings s){state=std::move(s);InstrumentState instrument;instrument.kind=InstrumentKind::sampler;instrument.sampler=state;send(SessionTransaction{{AssignInstrument{track,instrument}}});ready();check(audio->buildStatus()->samplers[0].error.empty(),"sample prepared");}
 void render(){realtime=true;audio->render(left.data(),right.data(),256);realtime=false;}
 double peak() const{double result=0;for(auto x:left)result=std::max(result,std::abs(static_cast<double>(x)));return result;}
};
inline void run(const std::string& c,const std::filesystem::path& d)
{
 if(c=="ram")
 {for(unsigned channels:{1u,2u}){auto a=samplerqa::tone(44100,channels,4096);auto path=d/"small.wav";samplerqa::wave(path,*a);auto result=engine::readSamplerFile(path);check(result.ok() && !result.audio->stream && result.audio->samples.size()==a->samples.size(),"small WAV RAM strategy");for(std::size_t i=0;i<a->samples.size();++i)check(std::abs(a->samples[i]-result.audio->samples[i])<1e-7,"RAM PCM preserved");}return;}
 if(c=="wav_formats")
 {
  for(unsigned channels:{1u,2u})for(unsigned bits:{8u,16u,24u,32u,64u})for(bool floating:{false,true}){if((floating && bits<32)||(!floating && bits==64))continue;auto a=samplerqa::tone(96000,channels,4096);const auto file=d/"format.wav";samplerqa::wave(file,*a,bits,floating);auto cache=std::make_shared<engine::StreamingCache>(engine::StreamingConfig{8*1024*1024,0});auto sample=engine::readSamplerFile(file,cache);check(sample.ok() && sample.audio->stream,"streaming WAV PCM/float bit depth");engine::StreamCursor cursor;std::array<float,2>x{},y{};check(cursor.read(*sample.audio->stream,123,124,0,x,y),"format page ready");check(std::abs(x[0]-a->samples[123*channels])<(bits==8?.009f:.00005f),"streaming WAV sample values");}return;
 }
 if(c=="audio_clip_sharing")
 {
  const auto file=d/"shared.wav";sparseWave(file,576000,2);auto metadata=engine::inspectSamplerFile(file);check(metadata.ok(),"shared metadata");Fixture f(d,engine::StreamingConfig{32*1024*1024,0});f.assign(samplerqa::settings(*metadata.audio,file));check(f.audio->buildStatus()->samplers[0].zones[0].streaming,"sampler initially streams");const auto track=f.send(AddTrack{TrackKind::audio,"RAM clip sharing source"});AudioClip clip;clip.name="Shared";clip.position={1,1,0};clip.lengthTicks=1920;clip.sourcePath=file.string();clip.sourceFrames=metadata.audio->frames;clip.sourceChannels=metadata.audio->channels;clip.sourceSampleRate=metadata.audio->sampleRate;f.send(AttachAudioClip{track,clip});f.ready();check(f.audio->buildStatus()->samplers[0].zones[0].streaming && f.audio->buildStatus()->samplers[0].decodedBytes==0,"audio clip and sampler retain shared streaming resource");f.send(Play{});check(f.api.sendLiveMidi(f.track,0x90,60,100),"shared sampler note");for(int n=0;n<4;++n)f.render();check(f.peak()>.001 && !allocations && !frees && !engine::samplerIoThreadViolations(),"clip and sampler play shared PCM without invalid access or RT allocation");f.send(Stop{});ProjectSaveSnapshot snapshot;check(f.api.prepareProjectSave(snapshot).ok(),"clip sharing snapshot");engine::AssetCache direct;engine::PreparedAsset prepared;prepared.path=file.string();prepared.audio=metadata.audio;auto graph=engine::buildRenderGraph(*snapshot.project,snapshot.project->nextId,direct,{},prepared);check(graph.graph && (graph.graph->audio[0].audio->stream || graph.graph->audio[0].audio->samples.size()==metadata.audio->frames*2),"metadata-only preparation must be decoded or streamed");return;
 }
 if(c=="aiff" || c=="flac" || c=="formats_stream")
 {
  for(const auto& ext:c=="aiff"?std::vector<std::string>{".aif",".aiff"}:c=="flac"?std::vector<std::string>{".flac"}:std::vector<std::string>{".aiff",".flac"})for(unsigned channels:{1u,2u})for(unsigned bits:{16u,24u})
  {const auto path=d/("format-"+std::to_string(channels)+"-"+std::to_string(bits)+ext);encodedFixture(path,channels,bits,44100,20000);auto cache=std::make_shared<engine::StreamingCache>(engine::StreamingConfig{8*1024*1024,c=="formats_stream"?0u:8u*1024*1024});auto result=engine::readSamplerFile(path,cache);check(result.ok(),"AIFF/FLAC read");check(result.audio->channels==channels && result.audio->sampleRate==44100 && result.audio->frames==20000,"format metadata");check(static_cast<bool>(result.audio->stream)==(c=="formats_stream"),"format strategy");
   std::array<float,2>x{},y{};engine::StreamCursor cursor;for(std::uint64_t f:{0ull,111ull,8191ull,8192ull,19999ull}){if(result.audio->stream){check(cache->warm(*result.audio->stream,f),"format seek warm");check(cursor.read(*result.audio->stream,f,f,0,x,y),"format stream seek");}else {x[0]=result.audio->samples[f*channels];x[1]=result.audio->samples[f*channels+channels-1];}const auto expected=static_cast<float>(.1*std::sin(2*std::numbers::pi*220*f/44100));check(std::abs(x[0]-expected)<.00005f,"format sample value");if(channels==2)check(std::abs(x[1]+expected*.5f)<.00005f,"format stereo preserved");}
  }return;
 }
 if(c=="pitch" || c=="loops" || c=="sustain")
 {
  auto a=samplerqa::tone(96000,2,16384);const auto path=d/"boundary.wav";samplerqa::wave(path,*a);auto cache=std::make_shared<engine::StreamingCache>(engine::StreamingConfig{8*1024*1024,0});auto result=engine::readSamplerFile(path,cache);check(result.ok() && result.audio->stream,"force streaming");auto settings=samplerqa::settings(*a,path);if(c=="loops"){settings.loop=true;settings.loopStart=8189;settings.loopEnd=8197;}if(c=="sustain"){settings.loop=true;settings.loopEnd=16384;}settings.semitones=c=="pitch"?12:0;
  // Allocate voice storage during setup, as the render graph does.
  for(int pitch:c=="pitch"?std::vector<int>{36,60,72}:std::vector<int>{60}){auto ram=std::make_unique<engine::SamplerSynth>(a,settings);auto stream=std::make_unique<engine::SamplerSynth>(result.audio,settings);ram->noteOn(1,1,pitch,100);stream->noteOn(1,1,pitch,100);for(int n=0;n<20000;++n){diagnostics::RealtimeScope scope;realtime=true;const auto x=ram->render(),y=stream->render();realtime=false;check(std::abs(x[0]-y[0])<1e-6f && std::abs(x[1]-y[1])<1e-6f,"stream interpolation/rate/pitch/loop matches RAM PCM");}if(c=="sustain"){ram->midi(MidiEventKind::cc,1,64,127);stream->midi(MidiEventKind::cc,1,64,127);ram->noteOff(1);stream->noteOff(1);check(stream->activeVoices()==1,"stream sustained gate remains active");ram->midi(MidiEventKind::cc,1,64,0);stream->midi(MidiEventKind::cc,1,64,0);}else{ram->noteOff(1);stream->noteOff(1);}for(int n=0;n<4000;++n)stream->render();check(!stream->activeVoices(),"stream gates release");}
  check(!cache->statistics().underruns && !allocations && !frees && !engine::samplerIoThreadViolations(),"ready stream no RT IO/allocation or misses");return;
 }
 if(c=="corruption")
 {
  for(const auto& ext:{".wav",".aiff",".flac"}){const auto path=d/(std::string("broken")+ext);{std::ofstream file(path);file<<"invalid data";}check(!engine::readSamplerFile(path).ok(),"invalid header rejected");}
  encodedFixture(d/"truncated.aiff",2,24,48000,20000);std::filesystem::resize_file(d/"truncated.aiff",100);check(!engine::readSamplerFile(d/"truncated.aiff").ok(),"truncated AIFF rejected");
  encodedFixture(d/"truncated.flac",2,24,48000,20000);std::filesystem::resize_file(d/"truncated.flac",200);check(!engine::readSamplerFile(d/"truncated.flac").ok(),"truncated FLAC rejected");return;
 }
 if(c=="fixtures")
 {sparseWave(d/"large.wav");encodedFixture(d/"instrument.aiff",2,24,44100,3*1024*1024);encodedFixture(d/"instrument.flac",2,24,48000,3*1024*1024);return;}
 const auto path=d/"large.wav";sparseWave(path);auto cache=std::make_shared<engine::StreamingCache>(engine::StreamingConfig{8*1024*1024,0});auto source=engine::readSamplerFile(path,cache);check(source.ok() && source.audio->stream && source.audio->samples.empty(),"large WAV never fully decoded");
 if(c=="large" || c=="budget" || c=="seek")
 {
  engine::StreamCursor cursor;std::array<float,2>x{},y{};const auto count=c=="budget"?256:4;
  for(int n=0;n<count;++n){const std::uint64_t at=(std::uint64_t(n)*17713)%(source.audio->frames-1);cursor.reset();check(cache->warm(*source.audio->stream,at),"seek/background fill");check(cursor.read(*source.audio->stream,at,at,0,x,y),"prepared seek page");check(std::isfinite(x[0]),"bounded PCM");}
  const auto stats=cache->statistics();check(stats.residentBytes<=stats.cacheBytes && stats.cacheBytes==8*1024*1024 && stats.diskReads>0,"fixed shared cache budget and background reads");std::cout<<"STREAM_CACHE decoded_bytes="<<source.audio->frames*source.audio->channels*4<<" resident_bytes="<<stats.residentBytes<<" cap="<<stats.cacheBytes<<" decoder_reads="<<stats.decoderReads<<" disk_reads="<<stats.diskReads<<" underruns="<<stats.underruns<<'\n';return;
 }
 if(c=="rf64")
 {sparseWave(d/"huge.rf64",(1ull<<30)+100,1,48000,true);auto large=engine::readSamplerFile(d/"huge.rf64",cache);check(large.ok() && large.audio->frames==(1ull<<30)+100 && large.audio->stream,"RF64 metadata above 4 GiB");engine::StreamCursor cursor;std::array<float,2>x{},y{};check(cache->warm(*large.audio->stream,(1ull<<30)+10),"64-bit seek beyond 4 GiB");check(cursor.read(*large.audio->stream,(1ull<<30)+10,(1ull<<30)+11,1,x,y) && x[0]==0,"64-bit seek PCM");return;}
 if(c=="miss" || c=="delay")
 {
  auto slow=std::make_shared<engine::StreamingCache>(engine::StreamingConfig{8*1024*1024,0,100});auto loaded=engine::readSamplerFile(path,slow);check(loaded.ok(),"slow source warm");engine::StreamCursor cursor;std::array<float,2>x{},y{};const auto at=10ull*1024*1024;const auto before=std::chrono::steady_clock::now();
  diagnostics::RealtimeScope scope;realtime=true;const bool ready=cursor.read(*loaded.audio->stream,at,at+1,1,x,y);realtime=false;
  const auto micros=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-before).count();check(!ready && micros<1000 && slow->statistics().underruns>0 && !allocations && !frees && !engine::samplerIoThreadViolations(),"cache miss returns without waiting for slow I/O");
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(4);while(!cursor.read(*loaded.audio->stream,at,at+1,1,x,y)){check(std::chrono::steady_clock::now()<deadline,"slow worker recovery");std::this_thread::sleep_for(std::chrono::milliseconds(1));}std::cout<<"STREAM_MISS return_us="<<micros<<" injected_delay_ms=100 underruns="<<slow->statistics().underruns<<" disk_reads="<<slow->statistics().diskReads<<'\n';return;
 }
 if(c=="removed" || c=="truncate")
 {
  if(c=="removed")std::filesystem::remove(path);else std::filesystem::resize_file(path,44);
  engine::StreamCursor cursor;std::array<float,2>x{},y{};const auto at=10ull*1024*1024;const auto ok=cache->warm(*source.audio->stream,at);if(c=="truncate")check(!ok && source.audio->stream->failed() && cache->statistics().decodeErrors,"truncated file becomes controlled stream failure");else check(ok && cursor.read(*source.audio->stream,at,at+1,1,x,y),"unlinked file keeps valid open handle until retirement");check(!engine::readSamplerFile(path).ok(),"reopen removed/truncated resource fails");return;
 }
 if(c=="shutdown")
 {
  auto slow=std::make_shared<engine::StreamingCache>(engine::StreamingConfig{8*1024*1024,0,200});auto loaded=engine::readSamplerFile(path,slow);engine::StreamCursor cursor;std::array<float,2>x{},y{};cursor.read(*loaded.audio->stream,10*1024*1024,10*1024*1024+1,2,x,y);cursor.reset();std::this_thread::sleep_for(std::chrono::milliseconds(5));const auto started=std::chrono::steady_clock::now();loaded.audio.reset();slow.reset();const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();check(ms<500,"shutdown cancels artificial disk delay");std::cout<<"STREAM_SHUTDOWN ms="<<ms<<'\n';return;
 }
 if(c=="storage")
 {
  auto settings=samplerqa::settings(*source.audio,path);InstrumentState instrument;instrument.kind=InstrumentKind::sampler;instrument.sampler=settings;ProjectState project;project.nextId=2;Track t;t.id=1;t.name="Large";t.instrument=instrument;project.tracks.push_back(t);check(writeProjectFile(d/"stream.opendaw",project,project.nextId).ok(),"format13 write");{std::ifstream file(d/"stream.opendaw");std::string magic;int version{};file>>magic>>version;check(version==13,"new resources use format13");}ProjectState restored;check(readProjectFile(d/"stream.opendaw",restored).ok() && restored==project,"large project roundtrip");SamplerPresetStore store(d/"library");SamplerPreset p;p.name="Stream kit";p.settings=settings;check(store.save(p).ok() && p.schemaVersion==2,"new resources use sampler preset schema2");SamplerPreset read;check(store.read(p.id,read).ok() && read.settings==settings,"stream preset roundtrip");return;
 }
 if(c=="midi_recording")
 {
  Fixture f(d,engine::StreamingConfig{32*1024*1024,0});auto settings=samplerqa::settings(*source.audio,path);f.assign(settings);f.api.setMidiInputRoute(f.track,true);f.send(SetTrackMidiTranspose{f.track,12});f.ready();f.send(SetRecordArm{f.track,1});f.send(Record{});check(f.api.sendLiveMidi(f.track,0x90,48,110,1),"record stream note on");for(int n=0;n<8;++n)f.render();check(f.peak()>.001,"stream recording monitor");check(f.api.sendLiveMidi(f.track,0x80,48,0,1),"record stream note off");for(int n=0;n<8;++n)f.render();const auto clip=f.send(Stop{});f.ready();check(f.api.notes(clip).items.size()==1 && f.api.notes(clip).items[0].pitch==48,"recorded stream MIDI remains raw");f.send(Seek{0});f.send(Play{});for(int n=0;n<4;++n)f.render();check(f.peak()>.001,"recorded clip replays stream with transpose once");f.send(Stop{});return;
 }
 if(c=="preset_stream")
 {
  Fixture first(d);auto settings=samplerqa::settings(*source.audio,path);first.assign(settings);first.send(SaveSamplerPreset{first.track,"Large independent preset"});const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
  while(first.api.samplerPresetBusy()){first.api.pollSamplerPresets();first.render();check(std::chrono::steady_clock::now()<deadline,"save stream preset");std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(first.api.samplerPresetStatus().result.ok(),"stream preset saved");const auto id=first.api.samplerPresetStatus().presetId;
  Fixture restored(d);restored.track=restored.send(AddTrack{TrackKind::midi,"Another MIDI target"});const auto clip=restored.send(AddMidiClip{restored.track,{1,1,0},960,"Keep clip"});restored.send(CreateNotes{clip,{{48,0,960,100,1}}});restored.send(SetTrackMidiTranspose{restored.track,12});restored.ready();restored.send(LoadSamplerPreset{id,restored.track});
  while(restored.api.samplerPresetBusy()){restored.api.pollSamplerPresets();restored.render();check(std::chrono::steady_clock::now()<deadline,"restore stream preset");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
  check(restored.api.samplerPresetStatus().result.ok() && restored.audio->telemetry().activeRevision==restored.api.snapshot().revision && restored.audio->buildStatus()->samplers[0].decodedBytes==0,"fresh engine adopts schema2 stream");restored.send(Play{});for(int n=0;n<4;++n)restored.render();check(restored.peak()>.001 && restored.api.notes(clip).items[0].pitch==48,"restored preset plays existing MIDI clip with raw notes preserved");restored.send(Stop{});restored.send(Undo{});restored.ready();restored.send(Redo{});restored.ready();check(restored.api.clips(restored.track).items.size()==1,"preset undo/redo preserves clips");return;
 }
 if(c=="sharing" || c=="mapping" || c=="device" || c=="realtime")
 {
  Fixture f(d,engine::StreamingConfig{32*1024*1024,0});auto settings=samplerqa::settings(*source.audio,path);settings.voices=64;settings.loop=true;settings.loopStart=0;settings.loopEnd=8192;
  if(c=="mapping" || c=="realtime")
  {settings.drumkit=true;settings.overlap=SamplerOverlap::roundRobin;settings.nextZoneId=129;
   for(int n=0;n<128;++n){const auto file=d/("zone-"+std::to_string(n%64)+".wav");if(!std::filesystem::exists(file))std::filesystem::create_hard_link(path,file);auto z=legacySamplerZone(settings);z.id=n+1;z.path=file.string();z.rootKey=z.keyLow=z.keyHigh=n%64;z.velocityLow=n<64?1:64;z.velocityHigh=n<64?63:127;z.roundRobinGroup=n%32+1;z.variant=n<64?0:1;settings.zones.push_back(z);}}
  else {settings.nextZoneId=129;for(int n=0;n<128;++n){auto z=legacySamplerZone(settings);z.id=n+1;z.keyLow=z.keyHigh=n%128;settings.zones.push_back(z);}}
  source.audio.reset();cache.reset();f.assign(settings);
  std::size_t measuredVoices{};
  {
   auto probeCache=std::make_shared<engine::StreamingCache>(engine::StreamingConfig{32*1024*1024,0});std::unordered_map<std::string,std::shared_ptr<const engine::WaveData>> resources;std::vector<engine::PreparedSamplerZone> prepared;
   for(const auto& z:settings.zones){auto& data=resources[z.path];if(!data){auto result=engine::readSamplerFile(std::filesystem::u8path(z.path),probeCache);check(result.ok(),"voice probe resource");data=std::move(result.audio);}prepared.push_back({z,data});}
   auto probe=std::make_unique<engine::SamplerSynth>(std::move(prepared),settings);realtime=true;for(int n=0;n<64;++n)probe->noteOn(n+1,1,n,100);measuredVoices=probe->activeVoices();realtime=false;check(measuredVoices==64,"64 actual simultaneous sampler voices");
   if(c=="mapping" || c=="realtime")for(int n=0;n<64;++n)check(probe->voiceZone(n+1)==static_cast<ObjectId>(n+65),"64 distinct mapped streaming zones");
  }
  const auto stats=f.audio->samplerStreamingStats();check(stats.sources==(c=="mapping" || c=="realtime"?64:1),"common resources, not one cache per voice/zone");
  for(int n=0;n<64;++n)check(f.api.sendLiveMidi(f.track,0x90,n,100),"64 stream notes");for(int n=0;n<16;++n)f.render();check(f.peak()>.001 && f.audio->buildStatus()->samplers[0].decodedBytes==0,"64 voices stream with zero whole-file PCM");
  if(c=="device"){f.audio->prepare(96000);f.ready();f.send(Stop{});for(int n=0;n<20;++n)f.render();check(f.peak()<1e-6,"device/rate change releases streams");return;}
  std::array<double,400> times{};for(auto& us:times){const auto start=std::chrono::steady_clock::now();f.render();us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();}std::sort(times.begin(),times.end());const auto after=f.audio->samplerStreamingStats();const auto misses=std::count_if(times.begin(),times.end(),[](double t){return t>256e6/48000;});
  std::cout<<"STREAM_RT zones=128 voices="<<measuredVoices<<" sources="<<after.sources<<" p99_us="<<times[396]<<" max_us="<<times.back()<<" budget_misses="<<misses<<" cache_bytes="<<after.cacheBytes<<" resident_bytes="<<after.residentBytes<<" underruns="<<after.underruns<<" decoder_reads="<<after.decoderReads<<" disk_reads="<<after.diskReads<<" allocations="<<allocations<<" frees="<<frees<<" rt_io="<<engine::samplerIoThreadViolations()<<'\n';
#if defined(_WIN32)
  PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof(memory);if(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory)))std::cout<<"STREAM_PROCESS private_bytes="<<memory.PrivateUsage<<" working_set_bytes="<<memory.WorkingSetSize<<" peak_working_set_bytes="<<memory.PeakWorkingSetSize<<'\n';
#endif
  check(times[396]<256e6/48000 && !allocations && !frees && !engine::samplerIoThreadViolations(),"stream RT budget, no allocation/IO");return;
 }
 throw std::runtime_error("unknown streaming case");
}
}
