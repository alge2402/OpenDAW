#pragma once
#include "../src/engine/AudioFileDecoder.h"
#include <opendaw/control/SamplerPresets.h>
namespace mp3qa
{
using namespace opendaw;using namespace model;using namespace control;using samplerqa::check;
inline const std::filesystem::path files=std::filesystem::u8path(OPENDAW_MP3_FIXTURE_DIR);
inline std::vector<std::filesystem::path> matrix(bool vbr)
{std::vector<std::filesystem::path> result;for(const auto& f:std::filesystem::directory_iterator(files))if(f.path().extension()==".mp3" && f.path().filename().string().starts_with("mpeg") && (f.path().stem().string().ends_with("vbr")==vbr))result.push_back(f.path());return result;}
inline std::shared_ptr<const engine::WaveData> ram(const std::filesystem::path& path)
{auto cache=std::make_shared<engine::StreamingCache>(engine::StreamingConfig{8*1024*1024,64*1024*1024});const auto decoded=engine::readSamplerFile(path,cache);check(decoded.ok(),(path.filename().string()+": "+decoded.message).c_str());return decoded.audio;}
inline SamplerSettings settings(const std::filesystem::path& path)
{auto data=engine::inspectSamplerFile(path);check(data.ok(),(path.filename().string()+": "+data.message).c_str());return samplerqa::settings(*data.audio,path);}
inline void compare(const std::vector<float>& a,const std::vector<float>& b,double tolerance,const char* reason)
{check(a.size()==b.size(),"MP3 reference length");double energy{};for(std::size_t n=0;n<a.size();++n){check(std::isfinite(a[n]) && std::abs(a[n])<=1,"finite bounded MP3 PCM");energy+=(a[n]-b[n])*(a[n]-b[n]);}check(std::sqrt(energy/std::max(std::size_t{1},a.size()))<tolerance,reason);}
inline void run(const std::string& c,const std::filesystem::path& d)
{
 if(c=="cbr" || c=="vbr" || c=="quality")
 {
  for(const auto& path:matrix(c=="vbr"))
  {
   const auto data=ram(path);check(!data->stream && data->format=="MP3","MP3 format and RAM strategy");
   const auto reference=ram(path.parent_path()/(path.stem().string()+"-reference.wav"));
   check(data->sampleRate==reference->sampleRate && data->channels==reference->channels && data->frames==reference->frames,"CBR/VBR geometry, all MPEG rates, channels and bitrates");
   compare(data->samples,reference->samples,.00015,"MP3 synthesis against independent FFmpeg reference");
  }return;
 }
 if(c=="gapless" || c=="tags" || c=="short")
 {
  for(const auto* name:{"short","short-stereo","short-mpeg25","mpeg1-44100-2-vbr","mpeg2-22050-1-vbr","mpeg25-8000-2-cbr24"})
  {
   const auto path=files/(std::string(name)+".mp3");auto decoded=engine::openAudioFile(path,{});check(bool(decoded.decoder),(std::string(name)+": "+decoded.message).c_str());
   const auto reference=ram(files/(std::string(name)+"-reference.wav"));const auto& info=decoded.decoder->info;
   check(info.frames==reference->frames && info.encoderDelayFrames>0 && info.endPaddingFrames>0,"LAME/Info gapless delay and end padding accounted in frame positions");
   check(info.seekIndexBytes<=4096*24,"bounded seek index");
   std::vector<float> begin(static_cast<std::size_t>(std::min<std::uint64_t>(info.frames,256))*info.channels);
   check(decoded.decoder->read(0,begin.size()/info.channels,begin.data(),{}),"short MP3 first frames");
   for(std::size_t n=0;n<begin.size();++n)check(std::abs(begin[n]-reference->samples[n])<.0002,"gapless start is aligned to independent reference");
  }
  if(c=="tags")
  {const auto raw=ram(files/"untagged.mp3");check(raw->frames>44100*2+137,"untagged stream preserves unknowable encoder padding rather than guessing");}
  return;
 }
 if(c=="seek")
 {
  for(const auto& path:matrix(true))
  {
   const auto reference=ram(path);auto decoder=engine::openAudioFile(path,{});check(bool(decoder.decoder),"seek decoder");
   std::array<float,512> samples{};
   for(const auto frame:std::array<std::uint64_t,7>{reference->frames-257,1,577,reference->frames/2,1151,reference->frames/3,0})
   {check(decoder.decoder->read(frame,256,samples.data(),{}),"VBR indexed random seek");for(std::size_t n=0;n<256*reference->channels;++n)check(std::abs(samples[n]-reference->samples[frame*reference->channels+n])<.00001,"sample accurate VBR seek versus linear decoding");}
  }return;
 }
 if(c=="corruption" || c=="cancellation")
 {
  const auto source=files/"mpeg1-44100-2-vbr.mp3";
  if(c=="cancellation"){std::stop_source stop;stop.request_stop();check(!engine::inspectSamplerFile(source,stop.get_token()).ok(),"cancelled MP3 probe");return;}
  diagnostics::configure(d/"diagnostics");
  std::ifstream in(source,std::ios::binary);const std::vector<char> bytes((std::istreambuf_iterator<char>(in)),{});
  for(int kind=0;kind<4;++kind)
  {auto damaged=bytes;if(kind==0)damaged.resize(8);else if(kind==1)damaged.resize(damaged.size()/2);else if(kind==2)std::fill(damaged.begin(),damaged.end(),0);else {damaged[6]=char(127);damaged[7]=char(127);damaged[8]=char(127);damaged[9]=char(127);}const auto file=d/("damaged-"+std::to_string(kind)+".mp3");{std::ofstream out(file,std::ios::binary|std::ios::trunc);out.write(damaged.data(),damaged.size());}check(!engine::inspectSamplerFile(file).ok(),"malformed/truncated MP3 rejected safely");}
  check(diagnostics::flush(),"flush MP3 error diagnostics");const auto events=diagnostics::recent();
  check(std::any_of(events.begin(),events.end(),[](const auto& event){return event.find("MP3_PREPARE_FAILED")!=std::string::npos;}),"MP3 preparation failures persist in diagnostics");
  return;
 }
 if(c=="streaming" || c=="realtime")
 {
  if(c=="streaming")diagnostics::configure(d/"diagnostics");
  const auto path=files/"long-vbr.mp3";arrangerqa::Fixture f(d,engine::StreamingConfig{8*1024*1024,0});const auto id=f.load(path);f.ready();
  auto status=f.audio->buildStatus();check(status->audioClips[0].streaming && status->audioClips[0].format=="MP3","five minute VBR MP3 streams directly in arranger");
  f.send(Play{});f.render();check(f.peak()>.001,"MP3 arranger audible");
  if(c=="streaming")
  {
   const auto stream=status->audioClips[0].streamResource.lock();check(bool(stream),"stream alive");
   check(f.audio->streamingCache()->warm(*stream,48000*180),"prepare arbitrary VBR position");f.send(Seek{1920*180});f.render();
   auto reference=engine::openAudioFile(files/"long-vbr-reference.wav",{});std::array<float,512> samples{};check(reference.decoder && reference.decoder->read(48000*180,256,samples.data(),{}),"long independent seek reference");
   for(int n=0;n<256;++n)check(std::abs(f.l[n]-samples[n*2])<.0002,"long VBR song time maps to exact decoded PCM position");
   f.send(Seek{1920*100});const auto before=f.audio->samplerStreamingStats().underruns;f.render();check(f.audio->samplerStreamingStats().underruns>before && f.audio->isPlaying(),"cold MP3 cache miss is counted without blocking transport");
   f.audio->shutdown();check(diagnostics::flush(),"flush streaming diagnostics");const auto events=diagnostics::recent();
   check(std::any_of(events.begin(),events.end(),[](const auto& event){return event.find("STREAMING_UNDERRUN")!=std::string::npos;}),"streaming underrun logged by worker, never the callback");return;
  }
  std::array<double,400> times{};for(auto& us:times){const auto start=std::chrono::steady_clock::now();f.render();us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();std::this_thread::sleep_until(start+std::chrono::microseconds(5333));}
  std::sort(times.begin(),times.end());const auto stats=f.audio->samplerStreamingStats();std::uint64_t workingSet{};
#if defined(_WIN32)
  PROCESS_MEMORY_COUNTERS memory{};GetProcessMemoryInfo(GetCurrentProcess(),&memory,sizeof(memory));workingSet=memory.WorkingSetSize;
#endif
  std::cout<<"MP3_RT p99_us="<<times[396]<<" max_us="<<times.back()<<" cache_bytes="<<stats.cacheBytes<<" resident_bytes="<<stats.residentBytes<<" underruns="<<stats.underruns<<" working_set="<<workingSet<<" allocations="<<allocations<<" frees="<<frees<<" file_io="<<engine::samplerIoThreadViolations()<<'\n';
  check(times[396]<256e6/48000 && stats.underruns==0 && !allocations && !frees && !engine::samplerIoThreadViolations(),"MP3 software RT budget/read-ahead/allocation/I/O safety");return;
 }
 const auto path=files/"gesture.mp3";const auto reference=ram(path);
 if(c=="arranger" || c=="storage" || c=="missing" || c=="mixer")
 {
  arrangerqa::Fixture f(d);const auto id=f.load(path,1920);f.send(TrimAudioClip{id,{1,3,0},1234,48000});f.ready();f.send(Seek{1920});f.send(Play{});f.render();
  for(int n=0;n<256;++n)check(std::abs(f.l[n]-reference->samples[(1234+n)*2])<.00001,"MP3 trimmed clip starts at exact source offset");
  const auto copy=f.send(CopyAudioClip{id,f.track,{2,1,0}});f.send(MoveAudioClip{copy,f.track,{3,1,0}});f.send(DeleteAudioClip{copy});f.send(Undo{});f.send(Redo{});
  if(c=="mixer"){f.send(SetAudioClip{id,.5,true});f.send(MixerTransaction{{AddAutomationPoint{0,AutomationTarget::volume,0,.5}}});f.ready();f.send(Seek{1920});f.render();for(int n=0;n<256;++n)check(std::abs(f.l[n]-reference->samples[(1234+n)*2]*.25)<.00001,"MP3 clip gain and master automation");}
  f.send(SaveProject{d/"mp3.opendaw"});const auto before=f.clip(id);arrangerqa::Fixture reopen(d/"reopen");reopen.send(LoadProject{d/"mp3.opendaw"});reopen.track=f.track;check(reopen.clip(id)==before,"MP3 project keeps external reference, stable ID and sample trim");reopen.ready();
  if(c=="missing")
  {auto local=before;local.sourcePath=fixtures::utf8(d/"absent.mp3");local.id=0;const auto missing=f.send(AttachAudioClip{f.track,local});f.ready();check(!f.audio->buildStatus()->audioClips.back().error.empty(),"missing MP3 shown");f.load(path,0,missing);f.ready();check(f.audio->buildStatus()->audioClips.back().error.empty(),"missing MP3 relink");}
  return;
 }
 if(c=="sampler" || c=="multisample" || c=="loops" || c=="presets" || c=="recording")
 {
  streamingqa::Fixture f(d,engine::StreamingConfig{8*1024*1024,0});auto state=settings(path);state.rootKey=60;
  if(c=="multisample" || c=="presets")
  {state.zones={legacySamplerZone(state)};state.zones[0].id=1;state.zones[0].keyLow=state.zones[0].keyHigh=36;state.zones[0].rootKey=36;state.zones[0].mode=SamplerMode::oneShot;state.drumkit=true;state.nextZoneId=2;}
  if(c=="loops"){state.loop=true;state.loopStart=8190;state.loopEnd=16390;}
  f.assign(state);const auto zone=f.audio->buildStatus()->samplers[0].zones[0];check(zone.format=="MP3" && zone.streaming,"MP3 sampler uses shared streaming pipeline");
  const auto note=(c=="multisample" || c=="presets")?36:60;f.send(Play{});check(f.api.sendLiveMidi(f.track,0x90,note,100),"MP3 sampler MIDI");f.render();check(f.peak()>.001,"MP3 sample sounds over MIDI");
  if(c=="loops")
  {check(f.audio->streamingCache()->warm(*zone.streamResource.lock(),state.loopStart),"loop source warm");for(int n=0;n<100;++n)f.render();check(f.peak()>.001,"MP3 loop survives page boundaries");check(f.api.sendLiveMidi(f.track,0x80,note,0),"MP3 loop note off");for(int n=0;n<20;++n)f.render();check(f.peak()<1e-6,"MP3 gate loop releases");}
  if(c=="sampler")
  {state.semitones=12;f.assign(state);check(f.api.sendLiveMidi(f.track,0x90,60,100),"MP3 transpose MIDI");f.render();check(f.peak()>.001,"MP3 sampler transposition");f.audio->suspend();check(f.audio->prepare(44100),"MP3 changed device rate");check(f.api.sendLiveMidi(f.track,0x90,60,100),"MP3 MIDI after device rate change");f.render();check(f.peak()>.001,"MP3 sampler different device rate");}
  if(c=="recording")
  {
   f.send(Stop{});for(int n=0;n<20;++n)f.render();f.send(Seek{0});f.api.setMidiInputRoute(f.track,true);f.send(SetRecordArm{f.track,1});f.send(Record{});f.render();
   check(f.audio->sendLiveMidi(f.track,0x90,60,101,1),"MP3 recording note on");for(int n=0;n<12;++n)f.render();
   check(f.audio->sendLiveMidi(f.track,0x80,60,0,1),"MP3 recording note off");f.render();const auto clip=f.send(Stop{});f.ready();
   const auto notes=f.api.notes(clip).items;check(notes.size()==1 && notes[0].pitch==60 && notes[0].velocity==101,"MP3 sampler records raw MIDI normally");
   f.send(Seek{0});f.send(Play{});for(int n=0;n<6;++n)f.render();check(f.peak()>.001,"recorded MIDI replays through MP3 sampler");
  }
  if(c=="presets")
  {SamplerPreset p;p.name="MP3 drum QA";p.settings=state;SamplerPresetStore store(d/"library");check(store.save(p).ok() && p.schemaVersion==2,"MP3 preset reuses schema 2");SamplerPreset loaded;check(store.read(p.id,loaded).ok() && loaded.settings==state,"MP3 multisample preset exact round trip");}
  check(!allocations && !frees && !engine::samplerIoThreadViolations(),"MP3 sampler RT safety");return;
 }
 throw std::runtime_error("unknown MP3 case");
}
}
