#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "SamplerFixtures.h"
#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <new>
#include <vector>
#if defined(_MSC_VER)
#include <malloc.h>
#endif
#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#endif
thread_local bool realtime=false;
std::atomic<unsigned> allocations{},frees{};
void* operator new(std::size_t size){if(realtime)++allocations;if(auto* p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {if(realtime && p)++frees;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
void* operator new(std::size_t size,std::align_val_t alignment)
{
    if(realtime)++allocations;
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

using namespace opendaw;using namespace model;using namespace control;using namespace samplerqa;
namespace
{
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio=std::make_unique<engine::AudioEngine>();CommandService api{*audio};ObjectId track{};std::array<float,256> l{},r{};SamplerSettings state;
    explicit Fixture(const std::filesystem::path& dir,unsigned channels=1)
    {auto a=tone(48000,channels);const auto path=dir/"sample.wav";wave(path,*a);state=settings(*a,path);check(audio->prepare(48000),"prepare");track=command(AddTrack{TrackKind::midi,"Sampler QA"});assign(state);}
    ObjectId command(const Command& c){const auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
    void assign(SamplerSettings s){state=s;InstrumentState i;i.kind=InstrumentKind::sampler;i.sampler=std::move(s);command(SessionTransaction{{AssignInstrument{track,i}}});ready();}
    void ready(){check(audio->waitForGraph(api.snapshot().revision),"graph ready");check(audio->buildStatus()->error.empty(),"build error");realtime=true;audio->render(l.data(),r.data(),0);realtime=false;for(int i=0;i<64 && audio->telemetry().activeRevision!=api.snapshot().revision;++i)render();check(audio->telemetry().activeRevision==api.snapshot().revision,"latest graph adopted after transition");}
    void live(int status,int first,int second){check(audio->sendLiveMidi(track,static_cast<std::uint8_t>(status),static_cast<std::uint8_t>(first),static_cast<std::uint8_t>(second),1),"live accepted");}
    void render(int n=256){while(n>0){const auto count=std::min(n,256);realtime=true;audio->render(l.data(),r.data(),count);realtime=false;n-=count;}}
    double peak(){double p=0;for(auto x:l)p=std::max(p,std::abs(static_cast<double>(x)));return p;}
};
void decode(const std::filesystem::path& d)
{
    for(unsigned channels:{1u,2u})for(unsigned bits:{8u,16u,24u,32u,64u})for(bool ieee:{false,true})
    {if((ieee && bits<32)||(!ieee && bits==64))continue;const auto a=tone(44100,channels,4410);const auto path=d/"format.wav";wave(path,*a,bits,ieee);const auto result=engine::readWaveFile(path);check(result.ok(),"PCM/IEEE WAV decoded");check(result.audio->channels==channels && result.audio->frames==4410 && result.audio->sampleRate==44100,"WAV metadata");check(std::abs(result.audio->samples[123]-a->samples[123])<(bits==8?.009f:.0001f),"decoded sample values");}
}
void pitches(const std::string& which)
{
    // Own the fixture values. A conditional initializer_list only copies a
    // view of temporary backing arrays whose lifetime ends before these loops.
    const auto rates=which=="rates"?std::vector<unsigned>{22050,44100,96000}:std::vector<unsigned>{48000};
    const auto notes=which=="root"?std::vector<int>{60}:std::vector<int>{48,60,72};
    for(unsigned rate:rates)
    {
        const auto a=tone(rate,2,rate*3);auto s=settings(*a,"pitch.wav");
        for(int note:notes)
        {engine::SamplerSynth synth(a,s);synth.sampleRate(48000);synth.noteOn(1,1,note,100);check(std::abs(frequency(synth)-220*std::exp2((note-60)/12.0))<3,"root/octave/sample-rate pitch");}
        s.rootKey=72;s.semitones=12;engine::SamplerSynth tuned(a,s);tuned.noteOn(1,1,60,100);check(std::abs(frequency(tuned)-220)<3,"root and tuning cancel once");
        for(int n:{0,127}){engine::SamplerSynth edge(a,s);edge.noteOn(1,1,n,100);for(int i=0;i<1000;++i){auto x=edge.render();check(std::isfinite(x[0]) && std::abs(x[0])<=1,"full MIDI range finite");}}
    }
}
void polyphony()
{auto a=tone();auto s=settings(*a,"poly.wav");s.voices=4;engine::SamplerSynth synth(a,s);for(int i=1;i<=8;++i){synth.noteOn(i,1,50+i,127);check(synth.activeVoices()==std::min(i,4),"bounded polyphony and stealing");}synth.noteOn(8,1,58,127);check(synth.activeVoices()==4,"graph chase does not duplicate existing ID");synth.noteOff(1);check(synth.activeVoices()==4,"stolen old ID cannot release new note");for(int i=5;i<=8;++i)synth.noteOff(i);for(int i=0;i<2000;++i)synth.render();check(!synth.activeVoices(),"all retained gates release");s.voices=64;s.gain=2;engine::SamplerSynth loud(a,s);for(int i=1;i<=64;++i)loud.noteOn(i,1,60,127);for(int i=0;i<5000;++i){auto x=loud.render();check(std::isfinite(x[0]) && std::abs(x[0])<=1,"safe polyphonic output");}}
void interpolation()
{
    auto a=tone(48000,2,4096);for(std::size_t f=0;f<a->frames;++f){a->samples[f*2]=(f%2?.1f:-.1f);a->samples[f*2+1]=a->samples[f*2]*-.5f;}auto s=settings(*a,"interpolate.wav");s.semitones=-12;engine::SamplerSynth synth(a,s);synth.noteOn(1,1,60,127);
    for(int i=0;i<3000;++i){const auto x=synth.render();if(i>300){check(std::abs(x[1]+x[0]*.5f)<1e-7,"stereo channels preserved");if(i%2)check(std::abs(x[0])<1e-7,"linear interpolation at half a source frame");else check(std::abs(std::abs(x[0])-.1f)<1e-6,"integer source frames");}}
    auto mono=tone();s=settings(*mono,"mono.wav");engine::SamplerSynth dup(mono,s);dup.noteOn(2,1,60,127);for(int i=0;i<1000;++i){auto x=dup.render();check(x[0]==x[1],"mono duplicated equally");}
}
void memory(const std::filesystem::path& d)
{
    ProjectState p;p.nextId=20;engine::AssetCache cache;
    for(int i=0;i<5;++i)
    {
        auto a=std::make_shared<engine::WaveData>();a->channels=1;a->sampleRate=48000;a->frames=i<4?engine::maxWaveDecodedBytes/sizeof(float):2;a->samples.assign(static_cast<std::size_t>(a->frames),.01f);
        const auto path=d/("budget-"+std::to_string(i)+".wav");{std::ofstream file(path);file<<"cache fixture";}auto state=settings(*a,path);cache.entries.emplace(engine::waveResourceKey(state.path),engine::AssetCache::Entry{std::filesystem::last_write_time(path),std::filesystem::file_size(path),a});Track t;t.id=i+1;t.name="Budget sampler";t.instrument.kind=InstrumentKind::sampler;t.instrument.sampler=state;p.tracks.push_back(t);
    }
    auto result=engine::buildRenderGraph(p,1,cache);check(result.graph && result.graph->samplers.size()==5,"bounded memory graph prepared");for(int i=0;i<4;++i)check(result.graph->samplers[i].error.empty(),"256 MiB admitted");check(!result.graph->samplers[4].error.empty(),"aggregate PCM budget rejects fifth resource");result.graph->tracks[4].instrument->noteOn(1,1,60,127);check(result.graph->tracks[4].instrument->render()[0]==0,"over-budget instrument stays silent");
    p.tracks[4].instrument.sampler=p.tracks[0].instrument.sampler;result=engine::buildRenderGraph(p,2,cache);check(result.graph && result.graph->samplers[4].error.empty(),"shared sample counted once");
}
void velocity()
{auto a=tone();auto s=settings(*a,"velocity.wav");engine::SamplerSynth full(a,s),soft(a,s);full.noteOn(1,1,60,127);soft.noteOn(1,1,60,64);for(int i=0;i<1000;++i){auto x=full.render(),y=soft.render();check(std::abs(y[0]-x[0]*64/127)<1e-6,"velocity scales amplitude");}full.midi(MidiEventKind::cc,1,7,0);check(std::abs(full.render()[0])<1e-8,"channel volume");}
void gates(const std::string& which)
{auto a=tone();auto s=settings(*a,"gates.wav");if(which=="oneshot")s.mode=SamplerMode::oneShot;engine::SamplerSynth synth(a,s);synth.noteOn(1,1,60,100);for(int i=0;i<1000;++i)synth.render();if(which=="sustain")synth.midi(MidiEventKind::cc,1,64,127);synth.noteOff(1);for(int i=0;i<2000;++i)synth.render();check(synth.activeVoices()==(which=="gate"?0:1),"gate vs sustain vs one shot");if(which=="sustain"){synth.midi(MidiEventKind::cc,2,64,0);check(synth.activeVoices()==1,"sustain channel isolation");synth.midi(MidiEventKind::cc,1,64,0);}for(int i=0;i<100000;++i)synth.render();check(!synth.activeVoices(),"finite end/release");synth.noteOn(2,1,60,100);synth.midi(MidiEventKind::cc,1,120,0);check(!synth.activeVoices(),"all sound off");}
void loops()
{auto a=tone(48000,1,64);auto s=settings(*a,"loop.wav");s.loop=true;s.loopStart=8;s.loopEnd=24;check(validSampler(s),"valid half-open loop");engine::SamplerSynth synth(a,s);synth.noteOn(1,1,127,127);for(int i=0;i<10000;++i)check(std::isfinite(synth.render()[0]),"high-rate wrap bounded");check(synth.activeVoices()==1,"forward loop stays active");synth.noteOff(1);for(int i=0;i<2000;++i)synth.render();check(!synth.activeVoices(),"loop releases");for(auto pair:{std::pair{24ull,24ull},std::pair{63ull,65ull},std::pair{8ull,9ull}}){auto bad=s;bad.loopStart=pair.first;bad.loopEnd=pair.second;check(!validSampler(bad),"reject unsafe loop");}s.mode=SamplerMode::oneShot;check(!validSampler(s),"one shot loop cannot hang");}
void stopSustainLoop(const std::filesystem::path& directory)
{
    Fixture f(directory);
    auto loop=f.state;loop.loop=true;loop.loopStart=64;loop.loopEnd=1024;
    f.assign(loop);
    const auto clip=f.command(AddMidiClip{f.track,{1,1,0},3840});
    f.command(CreateNotes{clip,{{60,0,96,110,1}}});
    f.command(CreateMidiEvents{clip,{{MidiEventKind::cc,0,1,64,127}}});
    f.ready();f.command(Play{});f.render(8192);
    check(f.peak()>.01,"Sampler sustain loop still audible after the MIDI note end");
    f.command(Stop{});f.render();
    check(f.peak()==0 && f.audio->stoppedNotes()==1,"Stop ends the pedal-held sampler loop");
    f.live(0x90,60,100);f.render(1024);
    check(f.peak()>.01,"Fresh live sampler note after stop");
    f.live(0x80,60,0);f.render(4096);
    check(f.peak()==0,"Old sustain does not latch the next live note");
    check(allocations==0 && frees==0,"Sampler stop remains heap-free");
}
void missing(const std::filesystem::path& d)
{Fixture f(d);std::filesystem::remove(std::filesystem::u8path(f.state.path));++f.state.loadSerial;f.assign(f.state);auto b=f.audio->buildStatus();check(b->samplers.size()==1 && !b->samplers[0].error.empty(),"missing sample warning");f.live(0x90,60,100);f.render(2000);check(f.peak()==0 && f.audio->telemetry().fontFallbackStarts==0,"missing sampler silent without sine fallback");check(!engine::readWaveFile(d/"absent.wav").ok(),"missing WAV error");{std::ofstream o(d/"broken.wav");o<<"RIFF garbage";}check(!engine::readWaveFile(d/"broken.wav").ok(),"corrupt WAV error");auto a=tone();a->samples[1]=std::numeric_limits<float>::quiet_NaN();wave(d/"nan.wav",*a);check(!engine::readWaveFile(d/"nan.wav").ok(),"NaN WAV rejected");}
void swap(const std::filesystem::path& d)
{Fixture f(d);f.live(0xb0,64,127);f.live(0x90,60,110);f.render(2000);check(f.peak()>.01,"old sample audible");auto a=tone(44100,2,44100);wave(d/"replacement.wav",*a);auto s=settings(*a,d/"replacement.wav");f.assign(s);f.live(0x80,60,0);f.render(4000);check(f.peak()<1e-6,"sample replacement flushes old sustained gates");f.live(0x90,72,100);f.render(2000);check(f.peak()>.01,"replacement plays");f.command(Stop{});f.render(4000);check(f.peak()<1e-6,"panic clears replacement");const auto stamp=std::filesystem::last_write_time(std::filesystem::u8path(s.path));std::fill(a->samples.begin(),a->samples.end(),0.0f);wave(std::filesystem::u8path(s.path),*a);std::filesystem::last_write_time(std::filesystem::u8path(s.path),stamp);++s.loadSerial;f.assign(s);f.live(0x90,60,100);f.render(2000);check(f.peak()==0,"explicit same-path reload replaces PCM even with unchanged stamp/size");check(allocations==0 && frees==0,"no callback allocation/free including graph swap");}
void storage(const std::filesystem::path& d)
{Fixture f(d,2);auto s=f.state;s.rootKey=48;s.semitones=-12;s.gain=.4;s.voices=7;s.loop=true;s.loopStart=20;s.loopEnd=4000;f.assign(s);f.command(SetTrackMidiTranspose{f.track,12});const auto path=d/"sampler.opendaw";f.command(SaveProject{path});{std::ifstream in(path);std::string h;std::getline(in,h);check(h=="OPENDAW_PROJECT 11","explicit sampler format migration");}ProjectState p;check(readProjectFile(path,p).ok() && p.tracks[0].instrument.sampler==s && p.tracks[0].midiTranspose==12,"roundtrip all settings");f.command(LoadProject{path});f.ready();f.live(0x90,60,100);f.render(2000);check(f.peak()>.001,"reopened external resource playable");f.command(Stop{});f.render();std::filesystem::remove(std::filesystem::u8path(s.path));f.command(LoadProject{path});f.ready();check(f.api.tracks().items[0].instrument.sampler==s && !f.audio->buildStatus()->samplers[0].error.empty(),"missing external reference retained on reopen");}
void recording(const std::filesystem::path& d)
{Fixture f(d);f.command(SetTrackMidiTranspose{f.track,12});f.ready();f.api.setMidiInputRoute(f.track,true);f.command(SetRecordArm{f.track,1});f.command(Record{});f.render(256);f.live(0x90,60,101);f.live(0x90,64,80);f.render(10000);f.live(0xb0,64,127);f.live(0x80,60,0);f.live(0x80,64,0);f.render(2000);check(f.peak()>.001,"recording monitor sustain");f.live(0xb0,64,0);f.render(1500);const auto clip=f.command(Stop{});f.ready();const auto n=f.api.notes(clip).items;check(n.size()==2 && n[0].pitch==60 && n[0].velocity==101 && n[1].pitch==64,"piano-roll raw notes and velocity");check(f.api.midiEvents(clip).items.size()>=2,"sustain events recorded");f.command(Seek{0});f.command(Play{});f.render(3000);check(f.peak()>.001,"recorded MIDI replay audible");std::array<engine::MidiRecord,1024> midi{};auto count=f.audio->drainMidi(midi);check(std::any_of(midi.begin(),midi.begin()+count,[](const auto& x){return x.on && x.pitch==72;}),"track transpose applied exactly once");f.command(Stop{});f.render(4000);check(f.peak()<1e-6,"stop silences playback");}
void workflows(const std::filesystem::path& d)
{auto a=tone();wave(d/"pattern.wav",*a);ProjectState p;p.nextId=20;Track t;t.id=1;t.name="Sampler Pattern";t.midiTranspose=-12;t.instrument.kind=InstrumentKind::sampler;t.instrument.sampler=settings(*a,d/"pattern.wav");p.tracks.push_back(t);Pattern pattern;pattern.id=2;pattern.name="Pattern";PatternLane lane;lane.trackId=1;lane.sequence.id=3;MidiNote n;n.id=4;n.pitch=60;n.velocity=100;n.lengthTicks=240;lane.sequence.notes.push_back(n);pattern.lanes.push_back(lane);p.patterns.push_back(pattern);p.scenes.push_back({5,"Scene",{{6,1,2}}});p.launchQuantization=LaunchQuantization::immediate;check(validProject(p),"pattern sampler model");auto audio=std::make_unique<engine::AudioEngine>();audio->prepare(48000);audio->submitProject(std::make_shared<ProjectState>(p),1);check(audio->waitForGraph(1),"pattern graph");std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);audio->launch(engine::LaunchAction::clip,6,1,LaunchQuantization::immediate);audio->setPlaying(true);bool heard=false;for(int i=0;i<25;++i){audio->render(l.data(),r.data(),256);for(float x:l)heard|=std::abs(x)>.001;}check(heard,"session sampler routing");audio->setPlaying(false);for(int i=0;i<20;++i)audio->render(l.data(),r.data(),256);check(std::all_of(l.begin(),l.end(),[](float x){return std::abs(x)<1e-6;}),"session stop silences");}
void limits(const std::filesystem::path& d)
{auto a=tone();auto s=settings(*a,d/"limit.wav");s.frames=engine::maxWaveDecodedBytes/4+1;s.loopEnd=s.frames;check(validSampler(s),"large sampler metadata can be streamed");s.frames=maxSamplerDecodedBytes/4+1;s.loopEnd=s.frames;check(!validSampler(s),"1 TiB sampler metadata cap");s={};s.voices=65;check(!validSampler(s),"voice cap");s={};s.gain=std::numeric_limits<double>::infinity();check(!validSampler(s),"finite gain");std::ofstream o(d/"oversized.wav",std::ios::binary|std::ios::trunc);o.seekp(128ull*1024*1024);o.put(0);o.close();const auto big=engine::readWaveFile(d/"oversized.wav");check(big.error==engine::MediaError::tooLarge,"existing 128 MiB source cap");std::filesystem::remove(d/"oversized.wav");
    {std::ofstream file(d/"decoded-limit.wav",std::ios::binary|std::ios::trunc);auto put=[&](std::uint32_t n,int bytes){for(int i=0;i<bytes;++i)file.put(static_cast<char>(n>>(8*i)));};const auto size=static_cast<std::uint32_t>(engine::maxWaveDecodedBytes/sizeof(float)+2);file.write("RIFF",4);put(36+size,4);file.write("WAVEfmt ",8);put(16,4);put(1,2);put(1,2);put(48000,4);put(48000,4);put(1,2);put(8,2);file.write("data",4);put(size,4);file.seekp(44ull+size-1);file.put(0);}
    check(engine::readWaveFile(d/"decoded-limit.wav").error==engine::MediaError::tooLarge,"PCM8 expansion respects decoder 64 MiB limit");std::filesystem::remove(d/"decoded-limit.wav");
    ProjectState p;p.nextId=100;for(std::size_t i=0;i<=maxSamplerTracks;++i){Track t;t.id=i+1;t.name="Bounded sampler";t.instrument.kind=InstrumentKind::sampler;p.tracks.push_back(t);}check(!validProject(p),"sampler track cap");
}
void budget(const std::filesystem::path& d)
{
    Fixture f(d);auto s=f.state;s.loop=true;s.voices=64;f.assign(s);for(int i=0;i<64;++i)f.live(0x90,36+i,40);f.render(1024);std::array<double,400> times{};
    for(auto& us:times){const auto start=std::chrono::steady_clock::now();f.render();us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();}
    check(!allocations && !frees,"no RT allocation/deallocation");std::sort(times.begin(),times.end());const auto p99=times[396];const auto max=times.back();const auto misses=std::count_if(times.begin(),times.end(),[](double x){return x>256e6/48000;});
    std::cout<<"SAMPLER_RT voices=64 frames=256 rate=48000 p99_us="<<p99<<" max_us="<<max<<" budget_misses="<<misses<<" allocations="<<allocations<<" frees="<<frees<<'\n';check(p99<256e6/48000,"sampler p99 callback exceeds device budget");
}
}
#if defined(_WIN32)
namespace
{
void windowsLongPaths(const std::filesystem::path& directory)
{
    const auto root = std::filesystem::absolute(directory);
    check(root.root_name().native().size() == 2, "Use a local drive for the Windows path fixture");
    const auto source = tone(44100, 2, 4410);
    for (const auto length : {250u, 320u})
    {
        const auto parent = root / std::wstring(32, L'd');
        const auto suffix = L".wav";
        const auto occupied = parent.native().size() + 1 + std::wcslen(suffix);
        check(occupied < length && length - occupied <= 251, "Windows path fixture component length");
        const auto logical = parent / (std::wstring(length - occupied, L's') + suffix);
        auto file = logical;
        if (length >= MAX_PATH)
            file = L"\\\\?\\" + logical.native();
        std::filesystem::create_directories(file.parent_path());
        wave(file, *source);
        const auto info = engine::inspectSamplerFile(file, {});
        check(info.ok() && info.audio->channels == 2 && info.audio->frames == 4410 &&
              info.audio->sampleRate == 44100, "Sampler inspects WAV metadata at long Windows path");
        const auto decoded = engine::readSamplerFile(file, {}, {});
        check(decoded.ok() && decoded.audio->samples == source->samples,
              "Sampler decodes WAV at long Windows path");
        check(std::filesystem::remove(file), "Remove long-path WAV fixture");
        std::cout << "WAV Windows path UTF-16 length=" << logical.native().size()
                  << " extended=" << (length >= MAX_PATH) << '\n';
    }
}
}
#endif
#include "MultisampleCases.h"
#include "SamplerPresetCases.h"
#include "StreamingCases.h"
#include "ArrangerAudioCases.h"
#include "Mp3Cases.h"
#include "OggCases.h"
int main(int argc,char** argv)
{
    try{streamingqa::codecQaLog();check(argc==3,"case and directory");const std::string c=argv[1];const std::filesystem::path d=argv[2];std::filesystem::create_directories(d);
        #if defined(_WIN32)
        if (c == "windows_long_paths") windowsLongPaths(d); else
        #endif
        if(c.starts_with("ogg_"))oggqa::run(c.substr(4),d);else if(c.starts_with("mp3_"))mp3qa::run(c.substr(4),d);else if(c.starts_with("arranger_"))arrangerqa::run(c.substr(9),d);else if(c.starts_with("c_"))streamingqa::run(c.substr(2),d);else if(c.starts_with("preset_"))samplerpresetqa::run(c.substr(7),d);else if(c.starts_with("b_"))multisampleqa::run(c.substr(2),d);else if(c=="decode")decode(d);else if(c=="root"||c=="octaves"||c=="rates")pitches(c);else if(c=="polyphony")polyphony();else if(c=="interpolation")interpolation();else if(c=="memory")memory(d);else if(c=="velocity")velocity();else if(c=="gate"||c=="sustain"||c=="oneshot")gates(c);else if(c=="loops"){loops();stopSustainLoop(d);}else if(c=="missing")missing(d);else if(c=="swap")swap(d);else if(c=="storage")storage(d);else if(c=="recording")recording(d);else if(c=="workflows")workflows(d);else if(c=="limits")limits(d);else if(c=="realtime")budget(d);else throw std::runtime_error("unknown case");std::cout<<"PASS sampler "<<c<<'\n';return 0;
    }catch(const std::exception& e){realtime=false;std::cerr<<e.what()<<'\n';return 1;}
}
