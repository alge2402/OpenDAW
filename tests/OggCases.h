#pragma once
#include "../src/engine/AudioFileDecoder.h"
#include <opendaw/control/SamplerPresets.h>
namespace oggqa
{
using namespace opendaw;using namespace model;using namespace control;using samplerqa::check;
inline const std::filesystem::path files=std::filesystem::u8path(OPENDAW_OGG_FIXTURE_DIR);
inline std::shared_ptr<const engine::WaveData> ram(const std::filesystem::path& path)
{return mp3qa::ram(path);}
inline SamplerSettings settings(const std::filesystem::path& path)
{return mp3qa::settings(path);}
inline void run(const std::string& c,const std::filesystem::path& d)
{
 if(c=="formats" || c=="quality" || c=="comments" || c=="short" || c=="seek" || c=="boundaries")
 {
  for(const auto& entry:std::filesystem::directory_iterator(files))
  {
   const auto path=entry.path();const auto name=path.stem().string();
   if(path.extension()!=".ogg" || !(name.starts_with("vorbis-") || name.starts_with("short") || name=="high-quality" || name=="gesture"))continue;
   const auto data=ram(path);check(!data->stream && data->format=="OGG Vorbis","Vorbis mono/stereo RAM format");
   const auto original=ram(files/(name+"-source.wav"));
   check(data->sampleRate==original->sampleRate && data->channels==original->channels && data->frames==original->frames,"Vorbis identification and final granule preserve exact original duration, including tiny clips");
   const auto reference=ram(files/(name+"-reference.wav"));
   // FFmpeg can emit a different tail length for tiny Ogg files; compare the
   // common decoded prefix, and validate the full logical length against source.
   const auto common=std::min(data->samples.size(),reference->samples.size());double error{};
   check(common>0,"independent Vorbis PCM exists");
   for(std::size_t n=0;n<common;++n){const auto v=data->samples[n];check(std::isfinite(v) && std::abs(v)<=1,"finite bounded Vorbis PCM");error+=(v-reference->samples[n])*(v-reference->samples[n]);}
   check(std::sqrt(error/common)<.00015,"Vorbis PCM versus independent FFmpeg decoder");
   if(c=="seek" || c=="boundaries")
   {
    auto decoder=engine::openAudioFile(path,{});check(bool(decoder.decoder),"Vorbis seek decoder");
    std::array<float,514> pcm{};const auto length=std::min<std::uint64_t>(257,data->frames);
    for(const auto frame:std::array<std::uint64_t,7>{data->frames-length,1,data->frames/2,0,data->frames/3,data->frames-length,0})
    {const auto count=std::min(length,data->frames-frame);check(decoder.decoder->read(frame,count,pcm.data(),{}),(name+" frame="+std::to_string(frame)+" count="+std::to_string(count)+": Vorbis PCM seek succeeds including end and backwards").c_str());for(std::size_t n=0;n<count*data->channels;++n)check(std::abs(pcm[n]-data->samples[frame*data->channels+n])<.00001,"Vorbis seek aligned with linear PCM within 1e-5");}
   }
  }
  return;
 }
 if(c=="corruption" || c=="codecs" || c=="cancellation")
 {
  if(c=="cancellation"){std::stop_source stop;stop.request_stop();check(!engine::inspectSamplerFile(files/"gesture.ogg",stop.get_token()).ok(),"cancelled Vorbis probe");return;}
  diagnostics::configure(d/"diagnostics");
  for(const auto* name:{"opus.ogg","ogg-flac.ogg","chained.ogg","unsupported-surround.ogg"})
  {const auto result=engine::openAudioFile(files/name,{});check(!result.decoder,"non-Vorbis, chained and multichannel streams rejected");if(std::string(name)=="opus.ogg")check(result.error==engine::MediaError::unsupported && result.message.find("Opus")!=std::string::npos,"Opus explicitly distinguished from Vorbis");}
  std::ifstream in(files/"gesture.ogg",std::ios::binary);const std::vector<char> bytes((std::istreambuf_iterator<char>(in)),{});
  for(int kind=0;kind<6;++kind)
  {auto broken=bytes;if(kind==0)broken.resize(12);if(kind==1)broken.resize(broken.size()/2);if(kind==2)broken.pop_back();if(kind==3)broken[broken.size()/2]^=1;if(kind==4)std::fill(broken.begin(),broken.end(),0);if(kind==5)broken.push_back(0);const auto path=d/("broken-"+std::to_string(kind)+".ogg");{std::ofstream out(path,std::ios::binary);out.write(broken.data(),broken.size());}check(!engine::inspectSamplerFile(path).ok(),"truncation, CRC and trailing garbage rejected safely");}
  check(diagnostics::flush(),"Vorbis diagnostics flush");const auto events=diagnostics::recent();check(std::any_of(events.begin(),events.end(),[](const auto& e){return e.find("VORBIS_PREPARE_FAILED")!=std::string::npos;}),"persistent Vorbis failures");return;
 }
 if(c=="zones" || c=="drums" || c=="velocity" || c=="round_robin" || c=="rates")
 {
  const auto path=files/"gesture.ogg";auto data=ram(path);auto state=settings(path);state.rootKey=60;
  if(c=="rates")
  {streamingqa::Fixture f(d);state.semitones=12;f.assign(state);f.send(Play{});check(f.api.sendLiveMidi(f.track,0x90,60,100),"Vorbis transposed MIDI");f.render();check(f.peak()>.001,"Vorbis pitch playback");f.audio->suspend();check(f.audio->prepare(44100),"Vorbis device rate change");check(f.api.sendLiveMidi(f.track,0x90,60,100),"Vorbis MIDI after rate change");f.render();check(f.peak()>.001,"Vorbis resampling");return;}
  std::vector<engine::PreparedSamplerZone> prepared;state.nextZoneId=3;
  for(int i=0;i<2;++i){auto z=legacySamplerZone(state);z.id=i+1;z.variant=i;z.rootKey=60;
   if(c=="zones" || c=="drums"){z.keyLow=z.keyHigh=z.rootKey=36+i;z.mode=SamplerMode::oneShot;state.drumkit=true;}
   if(c=="velocity"){z.velocityLow=i?65:1;z.velocityHigh=i?127:64;}
   if(c=="round_robin"){state.overlap=SamplerOverlap::roundRobin;z.roundRobinGroup=1;}
   state.zones.push_back(z);prepared.push_back({z,data});}
  check(validSampler(state),"Vorbis zone model valid");engine::SamplerSynth synth(prepared,state);synth.sampleRate(48000);
  for(int i=0;i<4;++i){synth.silence();const auto pitch=state.drumkit?36+i%2:60;const auto velocity=c=="velocity"?(i%2?100:50):100;synth.noteOn(i+1,1,pitch,velocity);if(c!="round_robin")check(synth.voiceZone(i+1)==static_cast<ObjectId>(i%2+1),"Vorbis key/velocity selection");bool audible=false;for(int n=0;n<512;++n)audible|=std::abs(synth.render()[0])>.001;check(audible,"Vorbis mapped PCM over MIDI");if(state.drumkit){synth.noteOff(i+1);check(synth.activeVoices()==1,"Vorbis one-shot survives noteoff");}}
  if(c=="round_robin"){synth.silence();for(int i=0;i<6;++i){synth.noteOn(i+10,1,60,100);check(synth.voiceZone(i+10)==static_cast<ObjectId>(i%2+1),"Vorbis RR cycles distinct variants");}}
  return;
 }
 if(c=="streaming" || c=="realtime")
 {
  if(c=="streaming")diagnostics::configure(d/"diagnostics");
  const auto path=files/"long-vbr.ogg";arrangerqa::Fixture f(d,engine::StreamingConfig{8*1024*1024,0});const auto id=f.load(path);f.ready();
  auto status=f.audio->buildStatus();check(status->audioClips[0].streaming && status->audioClips[0].format=="OGG Vorbis","five minute VBR OGG Vorbis streams directly in arranger");
  check(status->audioClips[0].peaks[1][1]>.01f,"Vorbis waveform pyramid contains source peaks");
  f.send(Play{});f.render();check(f.peak()>.001,"OGG Vorbis arranger audible");
  if(c=="streaming")
  {
   const auto stream=status->audioClips[0].streamResource.lock();check(bool(stream),"stream alive");
   check(f.audio->streamingCache()->warm(*stream,48000*180),"prepare arbitrary VBR position");f.send(Seek{1920*180});f.render();
   auto reference=engine::openAudioFile(files/"long-vbr-reference.wav",{});std::array<float,512> samples{};check(reference.decoder && reference.decoder->read(48000*180,256,samples.data(),{}),"long independent seek reference");
   for(int n=0;n<256;++n)check(std::abs(f.l[n]-samples[n*2])<.0002,"long VBR song time maps to exact decoded PCM position");
   f.send(Seek{1920*100});const auto before=f.audio->samplerStreamingStats().underruns;f.render();check(f.audio->samplerStreamingStats().underruns>before && f.audio->isPlaying(),"cold OGG Vorbis cache miss is counted without blocking transport");
   f.audio->shutdown();check(diagnostics::flush(),"flush streaming diagnostics");const auto events=diagnostics::recent();
   check(std::any_of(events.begin(),events.end(),[](const auto& event){return event.find("STREAMING_UNDERRUN")!=std::string::npos;}),"streaming underrun logged by worker, never the callback");return;
  }
  std::array<double,400> times{};for(auto& us:times){const auto start=std::chrono::steady_clock::now();f.render();us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();std::this_thread::sleep_until(start+std::chrono::microseconds(5333));}
  std::sort(times.begin(),times.end());const auto stats=f.audio->samplerStreamingStats();std::uint64_t workingSet{};
#if defined(_WIN32)
  PROCESS_MEMORY_COUNTERS memory{};GetProcessMemoryInfo(GetCurrentProcess(),&memory,sizeof(memory));workingSet=memory.WorkingSetSize;
#endif
  std::cout<<"OGG_RT p99_us="<<times[396]<<" max_us="<<times.back()<<" cache_bytes="<<stats.cacheBytes<<" resident_bytes="<<stats.residentBytes<<" underruns="<<stats.underruns<<" working_set="<<workingSet<<" allocations="<<allocations<<" frees="<<frees<<" file_io="<<engine::samplerIoThreadViolations()<<'\n';
  check(times[396]<256e6/48000 && stats.underruns==0 && !allocations && !frees && !engine::samplerIoThreadViolations(),"OGG Vorbis software RT budget/read-ahead/allocation/I/O safety");return;
 }
 const auto path=files/"gesture.ogg";const auto reference=ram(path);
 if(c=="arranger" || c=="storage" || c=="missing" || c=="mixer")
 {
  arrangerqa::Fixture f(d);const auto id=f.load(path,1920);f.send(TrimAudioClip{id,{1,3,0},1234,48000});f.ready();f.send(Seek{1920});f.send(Play{});f.render();
  for(int n=0;n<256;++n)check(std::abs(f.l[n]-reference->samples[(1234+n)*2])<.00001,"OGG Vorbis trimmed clip starts at exact source offset");
  const auto copy=f.send(CopyAudioClip{id,f.track,{2,1,0}});f.send(MoveAudioClip{copy,f.track,{3,1,0}});f.send(DeleteAudioClip{copy});f.send(Undo{});f.send(Redo{});
  if(c=="mixer"){f.send(SetAudioClip{id,.5,true});f.send(MixerTransaction{{AddAutomationPoint{0,AutomationTarget::volume,0,.5}}});f.ready();f.send(Seek{1920});f.render();for(int n=0;n<256;++n)check(std::abs(f.l[n]-reference->samples[(1234+n)*2]*.25)<.00001,"OGG Vorbis clip gain and master automation");f.send(SetAudioClip{id,.5,false});f.ready();f.send(Seek{1920});f.render();check(f.peak()<1e-6,"Vorbis clip mute");f.send(SetAudioClip{id,.5,true});f.ready();f.send(Stop{});f.render();check(f.peak()<1e-6,"Vorbis transport stop");}
  f.send(SaveProject{d/"ogg.opendaw"});const auto before=f.clip(id);arrangerqa::Fixture reopen(d/"reopen");reopen.send(LoadProject{d/"ogg.opendaw"});reopen.track=f.track;check(reopen.clip(id)==before,"OGG Vorbis project keeps external reference, stable ID and sample trim");reopen.ready();
  if(c=="missing")
  {auto local=before;local.sourcePath=fixtures::utf8(d/"absent.ogg");local.id=0;const auto missing=f.send(AttachAudioClip{f.track,local});f.ready();check(!f.audio->buildStatus()->audioClips.back().error.empty(),"missing OGG Vorbis shown");f.load(path,0,missing);f.ready();check(f.audio->buildStatus()->audioClips.back().error.empty(),"missing OGG Vorbis relink");}
  return;
 }
 if(c=="sampler" || c=="multisample" || c=="loops" || c=="presets" || c=="recording")
 {
  streamingqa::Fixture f(d,engine::StreamingConfig{8*1024*1024,0});auto state=settings(path);state.rootKey=60;
  if(c=="multisample" || c=="presets")
  {state.zones={legacySamplerZone(state)};state.zones[0].id=1;state.zones[0].keyLow=state.zones[0].keyHigh=36;state.zones[0].rootKey=36;state.zones[0].mode=SamplerMode::oneShot;state.drumkit=true;state.nextZoneId=2;}
  if(c=="loops"){state.loop=true;state.loopStart=8190;state.loopEnd=16390;}
  f.assign(state);const auto zone=f.audio->buildStatus()->samplers[0].zones[0];check(zone.format=="OGG Vorbis" && zone.streaming,"OGG Vorbis sampler uses shared streaming pipeline");
  const auto note=(c=="multisample" || c=="presets")?36:60;f.send(Play{});check(f.api.sendLiveMidi(f.track,0x90,note,100),"OGG Vorbis sampler MIDI");f.render();check(f.peak()>.001,"OGG Vorbis sample sounds over MIDI");
  if(c=="loops")
  {check(f.audio->streamingCache()->warm(*zone.streamResource.lock(),state.loopStart),"loop source warm");for(int n=0;n<100;++n)f.render();check(f.peak()>.001,"OGG Vorbis loop survives page boundaries");check(f.api.sendLiveMidi(f.track,0x80,note,0),"OGG Vorbis loop note off");for(int n=0;n<20;++n)f.render();check(f.peak()<1e-6,"OGG Vorbis gate loop releases");}
  if(c=="sampler")
  {state.semitones=12;f.assign(state);check(f.api.sendLiveMidi(f.track,0x90,60,100),"OGG Vorbis transpose MIDI");f.render();check(f.peak()>.001,"OGG Vorbis sampler transposition");f.audio->suspend();check(f.audio->prepare(44100),"OGG Vorbis changed device rate");check(f.api.sendLiveMidi(f.track,0x90,60,100),"OGG Vorbis MIDI after device rate change");f.render();check(f.peak()>.001,"OGG Vorbis sampler different device rate");}
  if(c=="recording")
  {
   f.send(Stop{});for(int n=0;n<20;++n)f.render();f.send(Seek{0});f.api.setMidiInputRoute(f.track,true);f.send(SetRecordArm{f.track,1});f.send(Record{});f.render();
   check(f.audio->sendLiveMidi(f.track,0x90,60,101,1),"OGG Vorbis recording note on");for(int n=0;n<12;++n)f.render();
   check(f.audio->sendLiveMidi(f.track,0x80,60,0,1),"OGG Vorbis recording note off");f.render();const auto clip=f.send(Stop{});f.ready();
   const auto notes=f.api.notes(clip).items;check(notes.size()==1 && notes[0].pitch==60 && notes[0].velocity==101,"OGG Vorbis sampler records raw MIDI normally");
   f.send(Seek{0});f.send(Play{});for(int n=0;n<6;++n)f.render();check(f.peak()>.001,"recorded MIDI replays through OGG Vorbis sampler");
  }
  if(c=="presets")
  {SamplerPreset p;p.name="OGG Vorbis drum QA";p.settings=state;SamplerPresetStore store(d/"library");check(store.save(p).ok() && p.schemaVersion==2,"OGG Vorbis preset reuses schema 2");SamplerPreset loaded;check(store.read(p.id,loaded).ok() && loaded.settings==state,"OGG Vorbis multisample preset exact round trip");}
  check(!allocations && !frees && !engine::samplerIoThreadViolations(),"OGG Vorbis sampler RT safety");return;
 }
 throw std::runtime_error("unknown OGG Vorbis case");
}
}
