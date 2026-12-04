#include <opendaw/engine/AudioEngine.h>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include "WaveFixtures.h"
#include "SoundFontFixtures.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <cstdlib>
#include <new>
#include <numbers>
#ifdef _WIN32
#include <malloc.h>
#endif

// Instrument this thread only: the graph compiler is allowed to allocate/free.
thread_local bool realtime=false;
thread_local std::size_t rtAllocations=0,rtFrees=0;
void* operator new(std::size_t n){if(realtime)++rtAllocations;if(auto* p=std::malloc(std::max(n,std::size_t{1})))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(realtime && p)++rtFrees;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
void* operator new(std::size_t n,std::align_val_t alignment)
{
    if(realtime)++rtAllocations;const auto a=static_cast<std::size_t>(alignment);
#ifdef _WIN32
    auto* p=_aligned_malloc(std::max(n,std::size_t{1}),a);
#else
    auto* p=std::aligned_alloc(a,((std::max(n,std::size_t{1})+a-1)/a)*a);
#endif
    if(p)return p;throw std::bad_alloc();
}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p,std::align_val_t) noexcept
{
    if(realtime && p)++rtFrees;
#ifdef _WIN32
    _aligned_free(p);
#else
    std::free(p);
#endif
}
void operator delete[](void* p,std::align_val_t a) noexcept{::operator delete(p,a);}
void operator delete(void* p,std::size_t,std::align_val_t a) noexcept{::operator delete(p,a);}
void operator delete[](void* p,std::size_t,std::align_val_t a) noexcept{::operator delete(p,a);}

using namespace opendaw;
using namespace opendaw::model;
using namespace opendaw::engine;
namespace
{
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void near(double a,double b,const char* message,double tolerance=1e-5){check(std::abs(a-b)<tolerance,message);}
MidiNote note(ObjectId id,Tick start,Tick length,int pitch=60,int velocity=100,int channel=1)
{MidiNote n;n.id=id;n.startTick=start;n.lengthTicks=length;n.pitch=pitch;n.velocity=velocity;n.channel=channel;return n;}
ProjectState midiSong()
{
    ProjectState p;p.tempoBpm=60;p.nextId=100000;
    p.tracks.push_back({1,TrackKind::midi,"Keys",{{2,"Clip",{1,1,0},10000,{note(3,10,20,69,127,7),note(4,20,20,69,63,16)}}}});
    return p;
}
void publish(AudioEngine& e,const ProjectState& p,std::uint64_t revision=1,double rate=9600)
{check(validProject(p),"Valid fixture song");check(e.prepare(rate),"Prepare offline engine");check(e.submitProject(std::make_shared<ProjectState>(p),revision),"Submit graph");check(e.waitForGraph(revision),"Compile render graph");}
std::vector<MidiRecord> drain(AudioEngine& e)
{std::array<MidiRecord,2048> records;const auto count=e.drainMidi(records);return {records.begin(),records.begin()+count};}
void scheduling()
{
    auto song=midiSong();AudioEngine e;publish(e,song);e.setPlaying(true);
    std::array<float,512> l{},r{};e.render(l.data(),r.data(),100);check(drain(e).empty(),"Event exactly on next buffer boundary is deferred");
    e.render(l.data(),r.data(),101);auto records=drain(e);check(records.size()==2,"Two overlapping Note Ons");
    check(records[0].sampleFrame==100 && records[0].on && records[0].velocity==127 && records[0].channel==7,"Sample accurate first onset and MIDI data");
    check(records[1].sampleFrame==200 && records[1].noteId==4 && records[1].channel==16,"Second onset channel 16");
    check(e.telemetry().activeVoices==2,"Overlaps have independent voices");
    e.render(l.data(),r.data(),200);records=drain(e);check(records.size()==2 && !records[0].on && records[0].sampleFrame==300 && records[0].noteId==3 && records[1].sampleFrame==400,"Independent exact Note Offs across blocks");
    check(e.telemetry().activeVoices==0,"No held MIDI gates after note lengths (release tails may continue)");
    check(e.seek(25),"Seek active overlap");e.render(l.data(),r.data(),1);check(e.telemetry().activeVoices==2,"Chase notes containing seek position");
    drain(e);e.setPlaying(false);e.render(l.data(),r.data(),32);records=drain(e);
    check(records.size()==2 && !records[0].on && !records[1].on && e.telemetry().activeVoices==0,"Stop sends Note Off to all active IDs");
    check(std::all_of(l.begin(),l.begin()+32,[](auto v){return v==0;}),"Stop produces silence");
    e.setPlaying(true);e.render(l.data(),r.data(),1);check(e.telemetry().activeVoices==2,"Resume at current position chases notes");
    check(!e.seek(-1) && !e.seek(maxTimelineTicks+1),"Seek bounds");

    // Clip start and 7/8 meter are converted to absolute PPQ ticks, not wall-clock beats.
    song=midiSong();song.timeSignature={7,8};song.tracks[0].clips[0].position={2,3,5};
    AudioEngine offset;publish(offset,song);check(offset.seek(4325),"Seek arbitrary BBT position");offset.setPlaying(true);offset.render(l.data(),r.data(),101);
    records=drain(offset);check(records.size()==1 && records[0].sampleFrame==100,"Clip start position plus relative note tick");

    song=midiSong();song.tracks[0].clips[0].notes={note(3,100,100)};
    AudioEngine tempo;publish(tempo,song);tempo.setPlaying(true);tempo.render(l.data(),r.data(),500);near(tempo.telemetry().positionTicks,50,"Tick position at 60 BPM");
    song.tempoBpm=120;check(tempo.submitProject(std::make_shared<ProjectState>(song),2) && tempo.waitForGraph(2),"Compile live tempo edit");
    tempo.render(l.data(),r.data(),251);records=drain(tempo);check(records.size()==1 && records[0].sampleFrame==750,"Live tempo edit changes remaining sample offset");
    near(tempo.telemetry().positionTicks,100.2,"Tempo edit preserves musical position");

    song=midiSong();song.tracks[0].clips[0].notes={note(3,0,10),note(4,10,10)};
    AudioEngine adjacent;publish(adjacent,song);adjacent.setPlaying(true);adjacent.render(l.data(),r.data(),101);records=drain(adjacent);
    check(records.size()==3 && records[1].sampleFrame==100 && !records[1].on && records[2].on,"Off before On at equal tick");
    song=midiSong();song.tempoBpm=123; song.tracks[0].clips[0].notes={note(3,1,2)};
    AudioEngine fractional;publish(fractional,song,1,44100);fractional.setPlaying(true);fractional.render(l.data(),r.data(),100);records=drain(fractional);
    check(records.size()==2 && records[0].sampleFrame==23 && records[1].sampleFrame==68,"Fractional sample events round to first eligible sample");
}
ProjectState waveSong(const std::filesystem::path& path,unsigned rate,unsigned channels,std::uint64_t frames)
{
    ProjectState p;p.nextId=100000;p.tracks.push_back({1,TrackKind::audio,"Audio",{}});
    p.tracks[0].audioClips.push_back({2,"Wave",{1,1,0},*audioDurationTicks(frames,rate,p.tempoBpm),rate,channels,frames,fixtures::utf8(path)});return p;
}
void renderTests(const std::filesystem::path& dir)
{
    const auto mono=dir/"mono.wav";fixtures::wave(mono,4,1,{0,0.25f,0.5f,0.75f});
    auto song=waveSong(mono,4,1,4);AudioEngine e;publish(e,song,1,8);e.setPlaying(true);std::array<float,32> l{},r{};
    e.render(l.data(),r.data(),10);
    const std::array<float,10> expected{0,0.125f,0.25f,0.375f,0.5f,0.625f,0.75f,0.75f,0,0};
    for(std::size_t i=0;i<expected.size();++i){near(l[i],expected[i],"Mono resampling and end boundary");near(r[i],l[i],"Mono goes to both master outputs");}
    const auto stereo=dir/"stereo.wav";fixtures::wave(stereo,8,2,std::vector<float>{0.1f,0.2f,0.1f,0.2f,0.1f,0.2f,0.1f,0.2f});
    song=waveSong(stereo,8,2,4);auto second=song.tracks[0];second.id=3;second.name="Second";second.audioClips[0].id=4;song.tracks.push_back(second);
    auto renderFirst=[&](const ProjectState& p){AudioEngine test;publish(test,p,1,8);test.setPlaying(true);test.render(l.data(),r.data(),1);return std::array<float,2>{l[0],r[0]};};
    auto v=renderFirst(song);near(v[0],0.2,"Mixer sums tracks L");near(v[1],0.4,"Mixer sums tracks R");
    song.tracks[0].mixer.volume=0.5;song.tracks[0].mixer.pan=-1;song.tracks[1].mixer.mute=true;
    v=renderFirst(song);near(v[0],0.05,"Track gain");near(v[1],0,"Track pan full left and mute");
    song.tracks[1].mixer.mute=false;song.tracks[1].mixer.solo=true;
    v=renderFirst(song);near(v[0],0.1,"Solo excludes non solo");near(v[1],0.2,"Solo stereo");
    song.master.volume=0.5;song.master.pan=1;v=renderFirst(song);near(v[0],0,"Master pan right");near(v[1],0.1,"Master gain on actual sum");
    song.master.pan=0;song.master.automation[0].points={{5,0,0},{6,480,1}};song.master.automation[1].points={{7,0,-1},{8,480,1}};
    AudioEngine automation;publish(automation,song,1,8);automation.setPlaying(true);automation.render(l.data(),r.data(),3);
    near(l[0],0,"Automation first point");near(r[0],0,"Automation initial pan");near(l[1],0.05,"Gain/pan curves interpolate sample by sample");near(r[1],0.1,"Automation midpoint");near(l[2],0,"Master automation right edge");near(r[2],0.2,"Master automation overrides base gain");

    song=waveSong(stereo,8,2,4);song.tracks[0].audioClips[0].position={1,2,0};AudioEngine delayed;publish(delayed,song,1,8);delayed.setPlaying(true);delayed.render(l.data(),r.data(),8);
    near(l[3],0,"Audio waits for clip position");near(l[4],0.1,"Audio starts at exact clip position");
    delayed.seek(1200);delayed.render(l.data(),r.data(),1);near(r[0],0.2,"Seek enters WAV at correct source offset");

    // Synth output must be deterministic regardless of callback partitioning.
    song=midiSong();song.tracks[0].clips[0].notes={note(3,0,960,69,127)};
    auto synth=[&](int block)
    {
        // Include the 20 ms release and a final silent sample after the MIDI Off.
        AudioEngine test;publish(test,song,1,48000);test.setPlaying(true);std::vector<float> result(48961),right(48961);
        for(int at=0;at<48961;at+=block)test.render(result.data()+at,right.data()+at,std::min(block,48961-at));return result;
    };
    const auto baseline=synth(4096);check(baseline==synth(17) && baseline==synth(1),"Synth and note boundaries independent of audio buffer size");
    check(*std::max_element(baseline.begin(),baseline.end())>0.07f && baseline.back()==0,"Test instrument produces nonzero finite audio and stops");
    fixtures::wave(dir/"OpenDAW-synth-offline.wav",48000,1,baseline,16,false);
    const auto longFile=dir/"multi-chunk.wav";std::vector<float> samples(44101);
    for(std::size_t i=0;i<samples.size();++i)samples[i]=i%2?0.25f:-0.5f;
    fixtures::wave(longFile,44100,1,samples,24,false);const auto decoded=readWaveFile(longFile);
    check(decoded.ok() && decoded.audio->samples==samples,"PCM24 decoder spans multiple 64 KiB packets without dropped frames");
    song=waveSong(longFile,44100,1,samples.size());
    auto audio=[&](int block)
    {
        AudioEngine test;publish(test,song,1,48000);test.setPlaying(true);std::vector<float> result(48004),right(48004);
        for(int at=0;at<48004;at+=block)test.render(result.data()+at,right.data()+at,std::min(block,48004-at));return result;
    };
    check(audio(4096)==audio(17),"Noninteger WAV rate conversion keeps cursor across callback boundaries");
}
void errors(const std::filesystem::path& dir)
{
    AudioEngine e;check(!e.prepare(0) && !e.prepare(std::numeric_limits<double>::quiet_NaN()),"Reject invalid device sample rate");
    check(!e.submitProject({},1),"Reject null graph source safely");
    std::array<float,16> l{},r{};e.setPlaying(true);e.render(l.data(),r.data(),16);check(l[0]==0,"Unprepared engine remains silent");
    e.prepare(48000);e.render(nullptr,r.data(),16);check(e.telemetry().fault==RenderFault::invalidBuffer && !e.isPlaying(),"Invalid buffer fails safely");e.suspend();check(!e.telemetry().prepared && !e.isPlaying(),"Shutdown resets transport");
    check(readWaveFile(dir/"missing.wav").error==MediaError::io,"Missing WAV error");
    const auto bad=dir/"bad.wav";{std::ofstream file(bad);file<<"RIFF invalid";}check(!readWaveFile(bad).ok(),"Malformed WAV error");
    const auto nan=dir/"nan.wav";fixtures::wave(nan,48000,1,{std::numeric_limits<float>::infinity()});check(!readWaveFile(nan).ok(),"Nonfinite PCM rejected");
    for(unsigned bits:{8,16,24,32})
    {const auto path=dir/("pcm"+std::to_string(bits)+".wav");fixtures::wave(path,44100,2,{-0.5f,0.25f},bits,false);const auto read=readWaveFile(path);check(read.ok(),"PCM format decoded");near(read.audio->samples[0],-0.5,"PCM sign conversion");near(read.audio->samples[1],0.25,"PCM right channel");}
    fixtures::wave(bad,48000,1,{0.125f},64,true);near(readWaveFile(bad).audio->samples[0],0.125,"Float64 decode");
    std::stop_source cancelled;cancelled.request_stop();check(readWaveFile(bad,cancelled.get_token()).error==MediaError::cancelled,"Decode cancellation");
    const auto oversized=dir/"oversized.wav";
    {
        constexpr std::uint32_t dataSize=17*1024*1024;
        std::ofstream file(oversized,std::ios::binary);file.write("RIFF",4);fixtures::put(file,36+dataSize,4);file.write("WAVEfmt ",8);
        fixtures::put(file,16,4);fixtures::put(file,1,2);fixtures::put(file,1,2);fixtures::put(file,48000,4);fixtures::put(file,48000,4);fixtures::put(file,1,2);fixtures::put(file,8,2);
        file.write("data",4);fixtures::put(file,dataSize,4);file.seekp(43+dataSize);file.put(0);
    }
    check(readWaveFile(oversized).error==MediaError::tooLarge,"Decoded memory limit checked before sample allocation");
    auto invalid=midiSong();invalid.tempoBpm=0;AssetCache cache;check(!buildRenderGraph(invalid,1,cache).graph,"Invalid song returns structured graph error");
    auto missing=waveSong(dir/"gone.wav",48000,1,48);check(e.submitProject(std::make_shared<ProjectState>(missing),3),"Missing-source submit accepted asynchronously");
    check(e.waitForGraph(3) && e.buildStatus()->error.empty() && !e.buildStatus()->audioClips[0].error.empty(),"Missing-source clip reports error without rejecting other tracks");
    e.render(l.data(),r.data(),16);check(l[0]==0,"Missing media stays silent safely");

    auto dense=midiSong();dense.tracks[0].clips[0].notes.clear();
    for(int i=0;i<4096;++i)dense.tracks[0].clips[0].notes.push_back(note(10+i,0,1));
    auto another=dense.tracks[0].clips[0];another.id=5000;another.notes={note(5001,0,1)};dense.tracks[0].clips.push_back(another);
    publish(e,dense,4,9600);e.setPlaying(true);e.seek(0);e.render(l.data(),r.data(),16);
    check(e.telemetry().fault==RenderFault::eventOverload && !e.isPlaying() && e.telemetry().activeVoices==0,"Dense event budget stops without stuck notes");
}
void realtimeTests(const std::filesystem::path& dir)
{
    realtime=true;auto* measured=::operator new(16);::operator delete(measured);realtime=false;
    check(rtAllocations==1 && rtFrees==1,"Allocation instrumentation sanity check");rtAllocations=rtFrees=0;
    auto song=midiSong();song.tracks[0].clips[0].notes={note(3,0,9000)};AudioEngine e;publish(e,song);std::array<float,128> l{},r{};e.setPlaying(true);
    realtime=true;e.render(l.data(),r.data(),128);realtime=false;
    check(e.telemetry().activeVoices==1,"Initial RT graph adoption");drain(e);
    for(std::uint64_t revision=2;revision<40;++revision)
    {
        song.tracks[0].mixer.pan=revision%2?0.5:-0.5;
        check(e.submitProject(std::make_shared<ProjectState>(song),revision) && e.waitForGraph(revision),"Publish repeated graph edits");
        realtime=true;e.render(l.data(),r.data(),128);realtime=false;
        check(e.telemetry().activeRevision==revision,"Revision adopted on block boundary");
        check(drain(e).empty(),"Mixer edits preserve existing synth voice without retrigger");
    }
    realtime=true;e.seek(20);e.render(l.data(),r.data(),1);e.setPlaying(false);e.render(l.data(),r.data(),1);realtime=false;
    const auto file=dir/"lifetime.wav";fixtures::wave(file,9600,1,std::vector<float>(9600,0.25f));
    auto pcm=waveSong(file,9600,1,9600);check(e.submitProject(std::make_shared<ProjectState>(pcm),100) && e.waitForGraph(100),"Prepare PCM lifetime graph");
    e.seek(0);e.setPlaying(true);realtime=true;e.render(l.data(),r.data(),128);realtime=false;near(l[0],0.25,"PCM graph adoption");
    std::filesystem::remove(file);realtime=true;e.render(l.data(),r.data(),128);realtime=false;near(l[0],0.25,"Playback uses immutable RAM after source removed");
    check(e.submitProject(std::make_shared<ProjectState>(song),101) && e.waitForGraph(101),"Retire last PCM reference");
    realtime=true;e.render(l.data(),r.data(),128);realtime=false;
    check(rtAllocations==0 && rtFrees==0,"No heap allocation or destruction in graph adoption, render, seek, stop");
    e.suspend();check(!e.telemetry().prepared,"Suspend after render consumer detached");
    for(int i=0;i<8;++i){AudioEngine lifecycle;publish(lifecycle,midiSong());lifecycle.setPlaying(true);lifecycle.render(l.data(),r.data(),128);lifecycle.suspend();}
    AudioEngine concurrent;publish(concurrent,song);concurrent.setPlaying(true);
    std::atomic<bool> done{false};std::size_t concurrentAllocations=0,concurrentFrees=0;
    std::jthread callback([&](std::stop_token stop)
    {
        std::array<float,128> left{},right{};realtime=true;
        while(!done.load() && !stop.stop_requested())concurrent.render(left.data(),right.data(),128);
        realtime=false;concurrentAllocations=rtAllocations;concurrentFrees=rtFrees;
    });
    for(std::uint64_t revision=2;revision<=200;++revision)
    {
        song.master.pan=revision%2?0.2:-0.2;check(concurrent.submitProject(std::make_shared<ProjectState>(song),revision),"Concurrent publication");
        if(revision%8==0)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const auto compiled=concurrent.waitForGraph(200);
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(concurrent.telemetry().activeRevision!=200 && std::chrono::steady_clock::now()<until)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    done.store(true);callback.join();concurrent.suspend();
    check(compiled && concurrent.telemetry().activeRevision==200,"Latest graph survives concurrent publication and reclamation");
    check(concurrentAllocations==0 && concurrentFrees==0,"Concurrent render callback remains heap free");
}
struct SynthCapture {std::vector<float> samples;std::vector<MidiRecord> events;EngineTelemetry telemetry;};
SynthCapture capture(const ProjectState& song,int frames,double rate,int block=128)
{
    AudioEngine engine;publish(engine,song,1,rate);engine.setPlaying(true);
    SynthCapture result;result.samples.resize(frames);std::vector<float> right(frames);
    const auto allocations=rtAllocations,frees=rtFrees;
    for(int at=0;at<frames;at+=block)
    {
        realtime=true;engine.render(result.samples.data()+at,right.data()+at,std::min(block,frames-at));realtime=false;
    }
    check(rtAllocations==allocations && rtFrees==frees,"Envelope and stealing render paths allocate/free no heap memory");
    result.events=drain(engine);result.telemetry=engine.telemetry();return result;
}
double oscillator(int sample,double rate,int pitch=69)
{return std::sin(2*std::numbers::pi*440*std::pow(2.0,(pitch-69)/12.0)*sample/rate);}
double maxJump(const std::vector<float>& samples)
{double jump=0;for(std::size_t i=1;i<samples.size();++i)jump=std::max(jump,std::abs(double(samples[i])-samples[i-1]));return jump;}
void envelopes(const std::filesystem::path& dir)
{
    auto song=midiSong();song.tracks[0].clips[0].notes={note(3,0,31,69,127)};
    constexpr int off=1550,attack=240,release=960;
    const auto held=capture(song,off+release+32,48000);
    auto changeSong=song;changeSong.tracks[0].clips[0].notes.push_back(note(4,31,41,72,100));
    const auto change=capture(changeSong,5000,48000);
    auto bank=song;bank.master.volume=1.0/128;bank.tracks[0].clips[0].notes.clear();
    for(int i=0;i<128;++i)bank.tracks[0].clips[0].notes.push_back(note(3+i,0,500,69,127));
    const auto reference=capture(bank,4000,48000);
    auto stolenSong=bank;stolenSong.tracks[0].clips[0].notes.push_back(note(131,31,200,72,127));
    const auto stolen=capture(stolenSong,4000,48000);
    const auto offJump=std::abs(held.samples[off]-held.samples[off-1]);
    const auto stealResidual=std::abs(stolen.samples[off]-reference.samples[off]);
    fixtures::wave(dir/"note-off.wav",48000,1,held.samples,16,false);
    fixtures::wave(dir/"note-change.wav",48000,1,change.samples,16,false);
    fixtures::wave(dir/"voice-steal.wav",48000,1,stolen.samples,16,false);
    {std::ofstream report(dir/"transitions.txt");report<<"note_off_jump="<<offJump<<"\nvoice_steal_boundary_error="<<stealResidual<<"\nmax_note_change_jump="<<maxJump(change.samples)<<'\n';}
    std::cout<<"Note-Off jump="<<offJump<<", steal boundary error="<<stealResidual<<'\n';
    check(offJump<0.005,"Note-Off near sine peak must not abruptly cut the signal");
    near(stolen.samples[off],reference.samples[off],"Voice stealing continues victim phase at the replacement sample",2e-7);
    check(stolen.telemetry.voiceSteals==1 && stolen.telemetry.activeVoices==128,"Bounded 128 logical voices with a retiring stolen tail");
    const auto victimOff=std::find_if(stolen.events.begin(),stolen.events.end(),[](const auto& e){return e.noteId==3 && !e.on;});
    check(victimOff!=stolen.events.end() && victimOff->sampleFrame==off,"Stolen voice emits exactly timed logical Off");
    check(std::count_if(stolen.events.begin(),stolen.events.end(),[](const auto& e){return e.noteId==3 && !e.on;})==1,"No duplicate Off when stolen tail finishes");
    for(int elapsed:{120,480,960,995})
    {
        const auto oldLevel=std::max(0.0,1.0-double(elapsed)/release),newLevel=std::min(1.0,double(elapsed)/attack);
        const auto expected=0.08/128*((127+oldLevel)*oscillator(off+elapsed,48000)+newLevel*oscillator(elapsed,48000,72));
        near(stolen.samples[off+elapsed],expected,"Stolen oscillator keeps phase, fades for 20 ms and fully terminates",2e-7);
    }
    for(int sample:{1,60,120,239,240,500,1549,1550,1600,2000,2509})
    {
        const auto level=sample<off?std::min(1.0,double(sample)/attack):std::max(0.0,1.0-double(sample-off)/release);
        near(held.samples[sample],0.08*level*oscillator(sample,48000),"5 ms attack / 20 ms release follow sample clock and continuous phase",2e-7);
    }
    check(std::all_of(held.samples.begin()+off+release,held.samples.end(),[](auto value){return value==0;}),"Release ends at zero after exactly 20 ms");
    check(held.telemetry.activeVoices==0,"No MIDI gate remains after release");
    check(held.events.size()==2 && held.events[0].sampleFrame==0 && held.events[1].sampleFrame==off,"Envelope does not delay MIDI events");
    check(held.samples==capture(song,static_cast<int>(held.samples.size()),48000,1).samples
        && held.samples==capture(song,static_cast<int>(held.samples.size()),48000,17).samples
        && held.samples==capture(song,static_cast<int>(held.samples.size()),48000,4096).samples,"Attack and release independent of callback partition");
    check(stolen.samples==capture(stolenSong,4000,48000,17).samples && stolen.samples==capture(stolenSong,4000,48000,4096).samples,"Stolen tails independent of block size");
    check(maxJump(change.samples)<0.012,"Adjacent notes have only expected oscillator/envelope sample slopes");

    for(double rate:{44100,96000})
    {
        const auto startOff=static_cast<int>(std::ceil(31*rate/960));
        const auto attackFrames=static_cast<int>(std::llround(rate*0.005)),releaseFrames=static_cast<int>(std::llround(rate*0.020));
        const auto samples=capture(song,startOff+releaseFrames+2,rate,17).samples;
        for(int sample:{attackFrames/2,attackFrames,startOff,startOff+releaseFrames/2,startOff+releaseFrames})
        {
            const auto level=sample<startOff?std::min(1.0,double(sample)/attackFrames):std::max(0.0,1.0-double(sample-startOff)/releaseFrames);
            near(samples[sample],0.08*level*oscillator(sample,rate),"Envelope times scale with sample rate, not fixed sample counts",3e-7);
        }
    }
    auto shortSong=song;shortSong.tracks[0].clips[0].notes[0].lengthTicks=1;
    const auto shortNote=capture(shortSong,1100,48000).samples;
    near(shortNote[50],0.08*(50.0/240)*oscillator(50,48000),"Off during Attack releases from current amplitude",2e-7);
    near(shortNote[530],0.08*(50.0/240)*0.5*oscillator(530,48000),"Short-note release never jumps back to full gain",2e-7);
    check(shortNote[1010]==0,"Short-note release terminates");

    auto overlap=song;overlap.tracks[0].clips[0].notes.push_back(note(4,10,41,69,127,1));
    const auto together=capture(overlap,3600,48000).samples;
    auto second=song;second.tracks[0].clips[0].notes={note(4,10,41,69,127,1)};
    const auto alone=capture(second,3600,48000).samples,first=capture(song,3600,48000).samples;
    for(std::size_t i=0;i<together.size();++i)near(together[i],first[i]+alone[i],"Overlapping equal-pitch IDs release independently",2e-7);

    // Repeated full-bank replacement before earlier tails have finished exercises the bounded overflow path.
    auto dense=bank;
    for(int round=0;round<3;++round)
    {
        const auto before=capture(dense,4000,48000);
        for(int i=0;i<128;++i)dense.tracks[0].clips[0].notes.push_back(note(131+round*128+i,31+round*4,200,69,127));
        const auto after=capture(dense,4000,48000);
        const auto boundary=off+round*200;
        near(after.samples[boundary],before.samples[boundary],"Repeated stolen-tail replacement preserves boundary amplitude",5e-7);
        check(maxJump(after.samples)<0.02,"Tail saturation has no unexpected discontinuous output jump");
        check(after.samples==capture(dense,4000,48000,17).samples,"Tail overflow remains sample-based across buffers");
    }
    auto releasing=bank;for(auto& note:releasing.tracks[0].clips[0].notes)note.lengthTicks=31;
    const auto releaseBank=capture(releasing,2700,48000);
    releasing.tracks[0].clips[0].notes.push_back(note(131,31,100,72,127));
    const auto reused=capture(releasing,2700,48000);
    near(reused.samples[off],releaseBank.samples[off],"Reusing a releasing slot keeps its existing tail",3e-7);
    check(std::count_if(reused.events.begin(),reused.events.end(),[](const auto& e){return !e.on;})==128,"Releasing-slot reuse does not emit a second MIDI Off");
    near(reused.samples[off+release+5],0.08/128*oscillator(release+5,48000,72),"Reused releases end on time without stuck tails",2e-7);

    AudioEngine edited;publish(edited,song,1,48000);edited.setPlaying(true);std::vector<float> left(off+release+32),right(left.size());
    edited.render(left.data(),right.data(),off+100);drain(edited);
    check(edited.submitProject(std::make_shared<ProjectState>(song),2) && edited.waitForGraph(2),"Publish graph during release");
    edited.render(left.data()+off+100,right.data()+off+100,static_cast<int>(left.size())-off-100);
    check(left==held.samples && drain(edited).empty(),"Graph refresh preserves release phase without retrigger or duplicate Off");
    auto removedSong=song;removedSong.tracks[0].clips[0].notes[0].lengthTicks=500;removedSong.tracks[0].mixer.pan=1;
    AudioEngine removed;publish(removed,removedSong,1,48000);removed.setPlaying(true);
    std::array<float,1000> deletedLeft{},deletedRight{};removed.render(deletedLeft.data(),deletedRight.data(),1000);drain(removed);
    removedSong.tracks.clear();check(removed.submitProject(std::make_shared<ProjectState>(removedSong),2) && removed.waitForGraph(2),"Publish deleted track");
    realtime=true;removed.render(deletedLeft.data(),deletedRight.data(),1000);realtime=false;
    check(std::all_of(deletedLeft.begin(),deletedLeft.end(),[](auto value){return value==0;}) && std::abs(deletedRight[0])>0.01f
        && deletedRight[960]==0 && drain(removed).size()==1,"Removed-track release retains safe routing and terminates without graph pointers");
}
void midiEventsPlayback(const std::filesystem::path& dir)
{
    using K=model::MidiEventKind;
    struct Sink final : MidiSink
    {
        struct Row {std::uint64_t frame{};model::ObjectId id{};std::uint8_t status{};bool chased{};std::uint32_t bytes{},hash{};std::array<std::uint8_t,3> first{};};
        std::array<Row,1024> rows{};std::size_t count{};bool overflow{};
        void processMidi(const MidiOutput& e) noexcept override
        {
            if(count==rows.size()){overflow=true;return;}auto& r=rows[count++];r.frame=e.sampleFrame;r.id=e.id;r.status=e.status;r.chased=e.chased;r.bytes=static_cast<std::uint32_t>(e.data.size());r.hash=2166136261u;
            for(std::size_t i=0;i<e.data.size();++i){r.hash=(r.hash^e.data[i])*16777619u;if(i<r.first.size())r.first[i]=e.data[i];}
        }
    };
    auto song=midiSong();song.tempoMap={{0,500000},{960,1000000}};song.meterMap={{960,{3,4},36,8}};
    song.tracks[0].clips[0].notes={note(3,0,2880,69,127)};song.tracks[0].clips[0].notes[0].releaseVelocity=33;
    auto control=[&](model::ObjectId id,K kind,Tick at,int n,int value,int channel=1)
    {model::MidiEvent e;e.id=id;e.kind=kind;e.tick=at;e.number=n;e.value=value;e.channel=channel;song.tracks[0].clips[0].events.push_back(e);};
    control(10,K::cc,480,11,0);control(11,K::pitchBend,960,0,12288);control(12,K::cc,1440,11,127);
    control(13,K::programChange,1920,0,5);control(14,K::channelPressure,2040,0,64);control(15,K::polyPressure,2100,69,100);
    control(16,K::sysEx,2160,0xf0,0,0);song.tracks[0].clips[0].events.back().payload={0x7d,1,2,0xf7};
    control(17,K::meta,2220,0x7f,0,0);song.tracks[0].clips[0].events.back().payload={1,0xff,0x80};
    control(18,K::cc,2280,10,127);control(19,K::cc,2400,64,127);control(20,K::cc,3360,64,0);
    auto sink=std::make_unique<Sink>();AudioEngine e;check(e.setMidiSink(sink.get()),"Attach quiescent MIDI sink");publish(e,song,1,48000);check(!e.setMidiSink(nullptr),"Sink cannot be changed with prepared consumer");e.setPlaying(true);
    std::vector<float> l(145000),r(l.size());const auto allocations=rtAllocations,frees=rtFrees;
    for(std::size_t at=0;at<l.size();at+=257){realtime=true;e.render(l.data()+at,r.data()+at,static_cast<int>(std::min(std::size_t{257},l.size()-at)));realtime=false;}
    check(rtAllocations==allocations && rtFrees==frees && !sink->overflow,"Tempo maps, controller dispatch, SysEx and sink stay heap free");
    auto source=[&](model::ObjectId id)->const Sink::Row&{for(std::size_t i=0;i<sink->count;++i)if(sink->rows[i].id==id && !sink->rows[i].chased)return sink->rows[i];throw std::runtime_error("Scheduled MIDI message missing");};
    check(source(10).frame==12000 && source(11).frame==24000 && source(12).frame==48000 && source(13).frame==72000,"Sample accurate events across tempo change inside blocks");
    check(std::any_of(sink->rows.begin(),sink->rows.begin()+static_cast<std::ptrdiff_t>(sink->count),[](const auto& row){return !row.chased && row.id==3 && row.status==0x80 && row.frame==120000 && row.first[1]==33;}),"Note-Off timing across tempo map and release velocity transmitted");
    check(source(14).frame==78000 && source(15).frame==81000 && source(16).frame==84000 && source(18).frame==90000,"Pressure, SysEx and pan scheduling");
    check(source(11).status==0xe0 && source(11).first[0]==0 && source(11).first[1]==96,"14-bit bend bytes LSB first");
    check(source(13).status==0xc0 && source(13).first[0]==5 && source(13).bytes==1,"Program Change transmitted, not only drawn");
    check(source(16).status==0xf0 && source(16).bytes==4 && source(16).first[0]==0x7d,"SysEx body transmitted at sample offset");
    check(std::none_of(sink->rows.begin(),sink->rows.begin()+static_cast<std::ptrdiff_t>(sink->count),[](const auto& row){return row.status==0xff;}),"Meta is retained without sending unsafe MIDI reset FF");
    check(std::all_of(l.begin()+12000,l.begin()+48000,[](auto v){return v==0;}),"CC11 affects actual rendered signal");
    const auto phase=2*std::numbers::pi*(440*0.5+440*std::pow(2.0,1.0/12)*(50000-24000)/48000.0);
    near(l[50000],0.08*std::sin(phase),"Pitch Bend changes oscillator frequency without reset",3e-7);
    check(std::all_of(l.begin()+90000,l.end(),[](auto v){return v==0;}),"CC10 pans actual synth to right");
    check(*std::max_element(r.begin()+120000,r.begin()+143000)>0.07f && std::all_of(r.begin()+144960,r.end(),[](auto v){return v==0;}),"Sustain holds after Note Off and releases for 20 ms after pedal up");
    check(e.telemetry().activeVoices==0 && e.telemetry().unhandledMidiEvents>=3,"No stuck gates; unsupported program/SysEx/meta observable");
    std::array<MidiEventRecord,128> records{};const auto count=e.drainMidiEvents(records);check(count==11 && std::any_of(records.begin(),records.begin()+static_cast<std::ptrdiff_t>(count),[](const auto& v){return v.kind==K::meta && !v.handledBySynth;}),"Structured playback diagnostics for unsupported events");
    e.seek(3000);std::array<float,1024> seekL{},seekR{};realtime=true;e.render(seekL.data(),seekR.data(),1024);realtime=false;
    check(*std::max_element(seekR.begin(),seekR.end())>0.01f && e.telemetry().activeVoices==0,"Seek chases sustained notes whose original MIDI gates ended");
    e.seek(3500);e.render(seekL.data(),seekR.data(),1024);check(std::all_of(seekR.begin(),seekR.end(),[](auto v){return v==0;}),"Seek after pedal release does not resurrect finished notes");
    check(l==capture(song,static_cast<int>(l.size()),48000,17).samples && l==capture(song,static_cast<int>(l.size()),48000,4096).samples,"Controller and tempo-map output is independent of callback partition");
    e.suspend();check(e.setMidiSink(nullptr),"Detach sink after shutdown");
    fixtures::wave(dir/"controllers-and-tempo.wav",48000,2,[&]{std::vector<float> out;out.reserve(l.size()*2);for(std::size_t i=0;i<l.size();++i){out.push_back(l[i]);out.push_back(r[i]);}return out;}(),16,false);

    auto isolated=midiSong();isolated.tracks[0].clips[0].notes={note(3,0,200,69,127,2)};
    auto render=[&](ProjectState p,int block){return capture(p,4000,48000,block).samples;};
    const auto unchanged=render(isolated,128);model::MidiEvent c;c.id=10;c.kind=K::cc;c.number=7;c.value=0;c.channel=1;isolated.tracks[0].clips[0].events={c};
    check(render(isolated,17)==unchanged,"Controller channels remain isolated");
    c.channel=2;isolated.tracks[0].clips[0].events={c};const auto muted=render(isolated,128);check(std::all_of(muted.begin(),muted.end(),[](auto v){return v==0;}),"CC7 addresses the matching channel");

    auto kill=midiSong();kill.tracks[0].clips[0].notes={note(3,0,500,69,127)};
    for(auto [id,at,number,value]:std::array<std::array<int,4>,3>{{{10,0,64,127},{11,10,123,0},{12,25,120,0}}}){model::MidiEvent event;event.id=id;event.tick=at;event.number=number;event.value=value;kill.tracks[0].clips[0].events.push_back(event);}
    AudioEngine modes;publish(modes,kill,1,9600);modes.setPlaying(true);modes.seek(20);modes.render(seekL.data(),seekR.data(),16);check(modes.telemetry().activeVoices==0,"All Notes Off obeys sustain when chasing");
    modes.seek(26);modes.render(seekL.data(),seekR.data(),16);check(std::all_of(seekL.begin(),seekL.begin()+16,[](auto v){return v==0;}),"All Sound Off is respected by note chase");

    const auto wave=dir/"tempo-wave.wav";fixtures::wave(wave,8,1,std::vector<float>(8,0.25f));auto waves=waveSong(wave,8,1,8);waves.tempoMap={{0,500000},{960,1000000}};
    check(updateAudioLengths(waves) && waves.tracks[0].audioClips[0].lengthTicks==1440,"WAV duration through tempo segment boundary");AudioEngine waveEngine;publish(waveEngine,waves,1,8);waveEngine.setPlaying(true);
    waveEngine.render(seekL.data(),seekR.data(),10);check(std::all_of(seekL.begin(),seekL.begin()+8,[](auto value){return value==0.25f;}) && seekL[8]==0,"WAV retains physical duration while map changes mid-clip");
    auto huge=midiSong();huge.tracks[0].clips[0].notes.clear();for(int n=0;n<5;++n){model::MidiEvent event;event.id=10+n;event.kind=K::sysEx;event.channel=0;event.number=0xf0;event.payload.assign(65536,0x7d);huge.tracks[0].clips[0].events.push_back(std::move(event));}
    AudioEngine budget;publish(budget,huge,1,48000);budget.setPlaying(true);realtime=true;budget.render(seekL.data(),seekR.data(),32);realtime=false;
    check(budget.telemetry().fault==RenderFault::eventOverload && !budget.isPlaying(),"SysEx byte budget fails explicitly without unbounded callback copies");
    auto stopped=std::make_unique<AudioEngine>();sink->count=0;check(stopped->setMidiSink(sink.get()),"Attach stopped sink");publish(*stopped,song,1,48000);stopped->seek(3000);
    realtime=true;stopped->render(seekL.data(),seekR.data(),16);realtime=false;
    check(std::none_of(sink->rows.begin(),sink->rows.begin()+static_cast<std::ptrdiff_t>(sink->count),[](const auto& row){return row.id!=0;}),"Stopped seek/graph adoption emits no musical source/chase events");
    stopped->suspend();stopped->setMidiSink(nullptr);
    check(rtAllocations==allocations && rtFrees==frees,"Additional controller/chase/error renders remain heap free");
}
void patternPlayback(const std::filesystem::path& dir)
{
    ProjectState p;p.tempoBpm=120;p.nextId=100;p.tracks.push_back({1,TrackKind::midi,"Pattern synth",{}});
    Pattern pattern;pattern.id=2;pattern.name="Loop";pattern.lengthTicks=960;
    MidiClip sequence;sequence.id=3;sequence.name="Sound";sequence.lengthTicks=960;sequence.notes={note(4,0,960,69,100,16)};sequence.notes[0].onOrder=1;sequence.notes[0].offOrder=10;
    MidiEvent cc;cc.id=5;cc.kind=MidiEventKind::cc;cc.tick=240;cc.channel=16;cc.number=11;cc.value=64;
    MidiEvent bend;static_cast<MidiEventData&>(bend)={MidiEventKind::pitchBend,480,16,0,8192};bend.id=6;
    MidiEvent sysex;sysex.id=7;sysex.kind=MidiEventKind::sysEx;sysex.tick=900;sysex.channel=0;sysex.number=0xf0;sysex.payload={0x7e,0x7f,9,1,0xf7};
    sequence.events={cc,bend,sysex};pattern.lanes.push_back({1,sequence});p.patterns.push_back(pattern);
    p.tracks[0].instances={{8,2,{1,1,0},2500},{9,2,fromTicks(480,p.timeSignature),960}};p.tempoMap={{0,500000},{960,1000000}};p.meterMap={{1440,{3,8},24,8}};
    check(validProject(p),"Pattern fixture valid");
    const auto a=capture(p,104000,48000,17),b=capture(p,104000,48000,4096);check(a.samples==b.samples,"Pattern loops independent of block size");
    check(a.events.size()==8,"Overlapping instance notes have independent gates");
    auto at=[&](std::uint64_t frame,bool on){return std::count_if(a.events.begin(),a.events.end(),[&](const auto& e){return e.sampleFrame==frame && e.on==on;});};
    check(at(0,true)==1 && at(12000,true)==1 && at(24000,false)==1 && at(24000,true)==1 && at(48000,false)==1 && at(72000,false)==1 && at(72000,true)==1 && at(101000,false)==1,"Loop, overlap and partial-cycle sample positions across tempo map");
    const auto boundary=std::find_if(a.events.begin(),a.events.end(),[](const auto& e){return e.sampleFrame==24000;});check(boundary!=a.events.end() && !boundary->on && (boundary+1)->on,"Previous loop Off precedes next On even with imported source orders");
    for(std::size_t i=0;i<a.events.size();++i)if(a.events[i].on)for(std::size_t j=i+1;j<a.events.size();++j)if(a.events[j].on)check(a.events[i].noteId!=a.events[j].noteId,"Every instance/cycle voice has unique ID");
    check(std::all_of(a.samples.begin()+101960,a.samples.end(),[](float x){return x==0;}),"Final cropped note releases completely");
    AudioEngine engine;publish(engine,p,1,48000);engine.setPlaying(true);std::array<float,4096> left{},right{};std::vector<MidiEventRecord> records;
    for(int frame=0;frame<104000;frame+=4096){realtime=true;engine.render(left.data(),right.data(),std::min(4096,104000-frame));realtime=false;std::array<MidiEventRecord,128> events;const auto n=engine.drainMidiEvents(events);records.insert(records.end(),events.begin(),events.begin()+n);}
    check(std::count_if(records.begin(),records.end(),[](const auto& e){return !e.chased && e.kind==MidiEventKind::cc;})==4,"Controller repeats through same scheduler");
    check(std::count_if(records.begin(),records.end(),[](const auto& e){return !e.chased && e.kind==MidiEventKind::sysEx;})==3,"SysEx preserved through full and cropped loops");
    auto expected=a.samples;AudioEngine refresh;publish(refresh,p,1,48000);refresh.setPlaying(true);std::array<float,256> first{},second{};
    realtime=true;refresh.render(first.data(),second.data(),128);realtime=false;
    check(refresh.submitProject(std::make_shared<ProjectState>(p),2) && refresh.waitForGraph(2),"Rebuild immutable pattern graph");
    realtime=true;refresh.render(first.data()+128,second.data()+128,128);realtime=false;check(std::equal(first.begin(),first.end(),expected.begin()),"Stable playback IDs preserve phase across graph replacement");
    refresh.setPlaying(false);realtime=true;refresh.render(left.data(),right.data(),32);realtime=false;check(refresh.telemetry().activeVoices==0 && std::all_of(left.begin(),left.begin()+32,[](float x){return x==0;}),"Stop terminates pattern voices");
    check(rtAllocations==0 && rtFrees==0,"Pattern render and graph adoption allocate/free nothing");
    fixtures::wave(dir/"patterns-and-tempo.wav",48000,1,a.samples,16,false);
}

void soundFontRendering(const std::filesystem::path& dir)
{
    using K=MidiEventKind;const auto fixture=std::filesystem::path(OPENDAW_TEST_FIXTURE_DIR);
    auto renderOne=[](instruments::SoundFontSynth& synth){realtime=true;const auto x=synth.render();realtime=false;return x[0];};
    for(const bool compressed:{false,true})
    {
        const auto path=dir/(compressed?"generated.sf3":"generated.sf2");sfFixtures::write(path,sfFixtures::font(compressed,fixture));auto font=instruments::loadSoundFont(path);check(font.bank!=nullptr,"Decode SF2/SF3 source");
        instruments::SoundFontSynth synth(font.bank,0,0);synth.sampleRate(48000);
        realtime=true;check(synth.noteOn(1,1,60,127),"Font Note On");realtime=false;double peak=0;
        for(int n=0;n<2000;++n)peak=std::max(peak,double(std::abs(renderOne(synth))));check(peak>0.005,"SoundFont produces real audio");
        realtime=true;synth.midi(K::cc,1,64,127);synth.noteOff(1);realtime=false;peak=0;for(int n=0;n<2000;++n)peak=std::max(peak,double(std::abs(renderOne(synth))));check(peak>0.005,"Sustain holds SoundFont note");
        realtime=true;synth.midi(K::pitchBend,1,0,16383);realtime=false;
        float previous=renderOne(synth);int crossings=0;for(int n=0;n<4800;++n){const auto x=renderOne(synth);if(previous<0 && x>=0)++crossings;previous=x;}check(crossings>=25 && crossings<=29,"SoundFont Pitch Bend raises frequency by two semitones");
        realtime=true;synth.midi(K::cc,1,64,0);realtime=false;for(int n=0;n<4000;++n)renderOne(synth);check(renderOne(synth)==0,"Pedal-Up releases to exact silence");
        realtime=true;synth.midi(K::cc,1,0,0);synth.midi(K::cc,1,32,1);realtime=false;check(synth.bank(1)==0 && synth.program(1)==0,"Bank Select waits for Program Change");
        realtime=true;synth.midi(K::programChange,1,0,5);realtime=false;check(synth.bank(1)==1 && synth.program(1)==5,"Program Change resolves selected bank");
        realtime=true;synth.noteOn(2,10,36,127);realtime=false;check(synth.bank(10)==128,"GM percussion on channel 10");peak=0;for(int n=0;n<1500;++n)peak=std::max(peak,double(std::abs(renderOne(synth))));check(peak>0.005,"Channel 10 drum zone produces audio");
        realtime=true;synth.silence();realtime=false;check(renderOne(synth)==0,"All Sound Off");
        instruments::SoundFontSynth plain(font.bank,0,0),pressure(font.bank,0,0);plain.sampleRate(48000);pressure.sampleRate(48000);plain.noteOn(7,1,60,100);pressure.noteOn(7,1,60,100);
        for(int n=0;n<1000;++n){renderOne(plain);renderOne(pressure);}realtime=true;pressure.midi(K::channelPressure,1,0,127);pressure.midi(K::polyPressure,1,60,127);realtime=false;
        double a=0,b=0;for(int n=0;n<1000;++n){a+=std::abs(renderOne(plain));b+=std::abs(renderOne(pressure));}check(b>a*1.4,"Channel and poly aftertouch affect SoundFont audio");
        instruments::SoundFontSynth overlapping(font.bank,0,0),reference(font.bank,0,0);overlapping.sampleRate(48000);reference.sampleRate(48000);overlapping.noteOn(11,1,60,127);reference.noteOn(11,1,60,127);
        for(int n=0;n<100;++n){renderOne(overlapping);renderOne(reference);}overlapping.noteOn(12,1,60,60);for(int n=0;n<100;++n){renderOne(overlapping);renderOne(reference);}overlapping.noteOff(12);
        for(int n=0;n<2000;++n){renderOne(overlapping);renderOne(reference);}for(int n=0;n<256;++n)near(renderOne(overlapping),renderOne(reference),"Overlapping same-pitch notes release by stable ID",1e-6);
        realtime=true;for(int n=0;n<300;++n)overlapping.noteOn(100+n,1,60,100);overlapping.silence();realtime=false;check(renderOne(overlapping)==0,"Fixed voice pool saturation is safe");
    }
    auto p=midiSong();p.tempoBpm=120;p.tracks[0].clips[0].notes={note(3,0,9600,60,127,1)};const auto path=dir/"generated.sf2";p.soundFonts={{99,"Generated QA",fixtures::utf8(path)}};p.tracks[0].instrument={InstrumentKind::soundFont,99,0,0};
    auto delayed=p;delayed.tracks[0].clips[0].notes[0].startTick=1;
    const auto delayedAudio=capture(delayed,256,48000,17);check(std::all_of(delayedAudio.samples.begin(),delayedAudio.samples.begin()+25,[](float x){return x==0;}) && std::abs(delayedAudio.samples[26])>1e-6,"SF note starts at frame 25, independent of a 64-sample internal block");
    const auto audio=capture(p,6000,48000,17);check(audio.samples==capture(p,6000,48000,4096).samples,"SoundFont output independent of caller block size");check(*std::max_element(audio.samples.begin(),audio.samples.end())>0.005,"Graph instrument produces audio");fixtures::wave(dir/"soundfont-offline.wav",48000,1,audio.samples,16,false);
    auto automated=p;MidiEvent pc;pc.id=100;pc.kind=K::programChange;pc.tick=100;pc.value=5;MidiEvent bankMsb;bankMsb.id=101;bankMsb.kind=K::cc;bankMsb.tick=99;bankMsb.number=32;bankMsb.value=1;MidiEvent pressureEvent;pressureEvent.id=102;pressureEvent.kind=K::polyPressure;pressureEvent.tick=100;pressureEvent.number=60;pressureEvent.value=127;automated.tracks[0].clips[0].events={bankMsb,pc,pressureEvent};
    AudioEngine seekFont;publish(seekFont,automated,1,48000);seekFont.setPlaying(true);std::array<float,4096> sl{},sr{};realtime=true;seekFont.render(sl.data(),sr.data(),4096);realtime=false;seekFont.seek(0);realtime=true;seekFont.render(sl.data(),sr.data(),128);realtime=false;const auto original=capture(automated,128,48000,17).samples;check(std::equal(original.begin(),original.end(),sl.begin()),"Seek restores assigned preset and clears future poly pressure");
    AudioEngine engine;publish(engine,p,1,48000);engine.setPlaying(true);std::array<float,4096> l{},r{};realtime=true;engine.render(l.data(),r.data(),4096);realtime=false;
    auto changed=p;changed.tracks[0].instrument.bank=1;changed.tracks[0].instrument.program=5;check(engine.submitProject(std::make_shared<ProjectState>(changed),2) && engine.waitForGraph(2),"Prepare replacement instrument off RT");
    realtime=true;engine.render(l.data(),r.data(),4096);realtime=false;check(engine.telemetry().activeRevision==2 && *std::max_element(l.begin()+1000,l.end())>0.005,"Instrument graph switch keeps active note sounding");
    changed.tracks[0].mixer.mute=true;check(engine.submitProject(std::make_shared<ProjectState>(changed),3) && engine.waitForGraph(3),"Mixer graph with same instrument");realtime=true;engine.render(l.data(),r.data(),4096);realtime=false;check(std::all_of(l.begin(),l.end(),[](float x){return x==0;}),"SoundFont obeys track mixer mute");
    check(engine.prepare(96000),"Quiescent sample rate change");engine.setPlaying(false);realtime=true;engine.render(l.data(),r.data(),64);realtime=false;check(std::all_of(l.begin(),l.begin()+64,[](float x){return x==0;}),"Engine stop silences font");check(rtAllocations==0 && rtFrees==0,"SF2/SF3 render, controllers, steals and graph swaps are heap-free");
}
ProjectState sessionSong()
{
    auto p=midiSong();p.tempoBpm=120;p.tracks[0].clips.clear();Pattern a;a.id=10;a.name="Live";a.lengthTicks=960;
    MidiClip c;c.id=11;c.name="Lane";c.lengthTicks=960;c.notes={note(12,0,960,60,127,1)};MidiEvent cc;cc.id=13;cc.kind=MidiEventKind::cc;cc.tick=240;cc.number=11;cc.value=100;c.events.push_back(cc);a.lanes.push_back({1,c});p.patterns.push_back(a);p.scenes={{20,"Scene",{{21,1,10}}}};return p;
}
void sessionRendering(const std::filesystem::path& dir)
{
    auto p=sessionSong();AudioEngine engine;publish(engine,p,1,48000);std::array<float,4096> l{},r{};engine.seek(100);engine.setPlaying(true);engine.render(l.data(),r.data(),1);drain(engine);
    const auto request=engine.launch(LaunchAction::scene,20,1,LaunchQuantization::quarter);check(request!=0,"Launch queue accepts scene");
    std::vector<float> audio;audio.reserve(80000);for(int frame=0;frame<80000;frame+=128){realtime=true;engine.render(l.data(),r.data(),128);realtime=false;audio.insert(audio.end(),l.begin(),l.begin()+128);}
    auto midi=drain(engine);const auto first=std::find_if(midi.begin(),midi.end(),[](const auto& e){return e.on;});check(first!=midi.end() && first->sampleFrame==21500,"Quarter launch starts at exact sample, not callback boundary");
    check(engine.sessionStatus().mode==PlaybackMode::session && engine.liveTrack(0).activeSlot==21,"Active slot status");
    check(std::count_if(midi.begin(),midi.end(),[](const auto& e){return e.on;})>=3,"Session loops repeat");const auto boundary=std::find_if(midi.begin(),midi.end(),[](const auto& e){return e.sampleFrame==45500;});check(boundary!=midi.end() && !boundary->on && (boundary+1)->on,"Session loop Off before next On");
    check(engine.launch(LaunchAction::stopClip,21,1,LaunchQuantization::beat)!=0,"Quantized stop accepted");realtime=true;engine.render(l.data(),r.data(),4096);realtime=false;check(engine.liveTrack(0).queuedStop,"Queued stop status");for(int i=0;i<10;++i){realtime=true;engine.render(l.data(),r.data(),4096);realtime=false;}check(engine.liveTrack(0).activeSlot==0 && std::all_of(l.begin(),l.end(),[](float x){return x==0;}),"Stop releases session notes");
    // Multiple scene tracks start on the same sample and suppress the arranged MIDI source.
    auto two=sessionSong();two.tracks.push_back({2,TrackKind::midi,"Second",{}});auto lane=two.patterns[0].lanes[0];lane.trackId=2;lane.sequence.id=30;lane.sequence.notes[0].id=31;lane.sequence.events[0].id=32;two.patterns[0].lanes.push_back(lane);two.scenes[0].slots.push_back({22,2,10});two.tracks[0].clips={{40,"Arranger",{1,1,0},9600,{note(41,0,9600,72,127,1)}}};
    AudioEngine multi;publish(multi,two,1,48000);check(multi.launch(LaunchAction::scene,20,1,LaunchQuantization::immediate)!=0,"Queue stopped scene");multi.setPlaying(true);realtime=true;multi.render(l.data(),r.data(),16);realtime=false;auto events=drain(multi);
    check(std::count_if(events.begin(),events.end(),[](const auto& e){return e.on && e.sampleFrame==0 && e.pitch==60;})==2 && std::none_of(events.begin(),events.end(),[](const auto& e){return e.on && e.pitch==72;}),"Atomic scene start excludes arranger double-trigger");
    check(multi.launch(LaunchAction::arranger,0,1,LaunchQuantization::immediate)!=0,"Return to arranger");realtime=true;multi.render(l.data(),r.data(),16);realtime=false;events=drain(multi);check(multi.sessionStatus().mode==PlaybackMode::arranger && std::any_of(events.begin(),events.end(),[](const auto& e){return e.on && e.pitch==72;}),"Arranger return chases current song position");
    multi.setPlaying(false);realtime=true;multi.render(l.data(),r.data(),32);realtime=false;check(multi.liveTrack(0).activeSlot==0,"Transport stop clears live state");
    check(multi.launch(LaunchAction::scene,20,0,LaunchQuantization::immediate)!=0,"Enqueue old revision");multi.setPlaying(true);realtime=true;multi.render(l.data(),r.data(),16);realtime=false;check(multi.sessionStatus().last.phase==LaunchPhase::rejected,"Render rejects stale launch revision");
    auto odd=sessionSong();odd.timeSignature={3,8};odd.meterMap={{480,{5,8},24,8}};AudioEngine meter;publish(meter,odd,1,48000);meter.seek(100);meter.setPlaying(true);meter.render(l.data(),r.data(),1);check(meter.launch(LaunchAction::scene,20,1,LaunchQuantization::bar)!=0,"Bar launch");realtime=true;meter.render(l.data(),r.data(),16);realtime=false;near(meter.liveTrack(0).queuedTick,480,"Meter change begins next partial-bar boundary");
    for(int n=0;n<5;++n){realtime=true;meter.render(l.data(),r.data(),4096);realtime=false;}check(meter.liveTrack(0).activeSlot==21,"Quantized launch across meter change");
    AudioEngine quarter;publish(quarter,odd,1,48000);quarter.seek(100);quarter.setPlaying(true);quarter.render(l.data(),r.data(),1);check(quarter.launch(LaunchAction::scene,20,1,LaunchQuantization::quarter)!=0,"Quarter-note quantization");realtime=true;quarter.render(l.data(),r.data(),16);realtime=false;near(quarter.liveTrack(0).queuedTick,960,"Quarter note does not become an eighth note at meter change");
    AudioEngine beat;publish(beat,odd,1,48000);beat.seek(100);beat.setPlaying(true);beat.render(l.data(),r.data(),1);check(beat.launch(LaunchAction::scene,20,1,LaunchQuantization::beat)!=0,"Denominator-beat quantization");realtime=true;beat.render(l.data(),r.data(),16);realtime=false;near(beat.liveTrack(0).queuedTick,480,"Beat quantization follows eighth-note meter");
    auto refresh=sessionSong();check(engine.submitProject(std::make_shared<ProjectState>(refresh),2) && engine.waitForGraph(2),"Compile live graph");check(engine.launch(LaunchAction::clip,21,2,LaunchQuantization::immediate)!=0,"Relaunch after graph");realtime=true;engine.render(l.data(),r.data(),64);realtime=false;const auto previous=engine.liveTrack(0).activeSlot;
    refresh.name="Renamed";check(engine.submitProject(std::make_shared<ProjectState>(refresh),3) && engine.waitForGraph(3),"Nonmusical live graph edit");realtime=true;engine.render(l.data(),r.data(),64);realtime=false;check(engine.liveTrack(0).activeSlot==previous,"Live clip survives unrelated graph replacement");
    check(engine.launch(LaunchAction::scene,20,3,LaunchQuantization::bar)!=0,"Queue scene before model edit");realtime=true;engine.render(l.data(),r.data(),16);realtime=false;
    auto edited=refresh;edited.name="Revision fence";check(engine.submitProject(std::make_shared<ProjectState>(edited),4),"Submit next revision");for(int i=0;i<8;++i){realtime=true;engine.render(l.data(),r.data(),4096);realtime=false;}check(engine.sessionStatus().last.phase==LaunchPhase::rejected,"New model revision cancels pending launches");
    engine.resetPlaybackToArranger();check(engine.sessionStatus().mode==PlaybackMode::arranger,"Project reset advertises arranger before next callback");realtime=true;engine.render(l.data(),r.data(),16);realtime=false;check(engine.sessionStatus().mode==PlaybackMode::arranger && engine.liveTrack(0).activeSlot==0,"Project reset clears session sources");
    check(rtAllocations==0 && rtFrees==0,"Session launching, looping, stopping and graph changes allocate/free nothing");fixtures::wave(dir/"session-offline.wav",48000,1,audio,16,false);
}

#include "MixerEngineCases.h"

}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"Group and project-local fixture directory required");const std::filesystem::path dir=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(dir);
        const std::string group=argv[1];
        if(group=="realtime")opendaw::diagnostics::configure(dir/"diagnostics");
        if(group=="scheduling")scheduling();else if(group=="render")renderTests(dir);else if(group=="errors")errors(dir);else if(group=="realtime")realtimeTests(dir);else if(group=="envelopes")envelopes(dir);else if(group=="midi_events")midiEventsPlayback(dir);else if(group=="patterns")patternPlayback(dir);else if(group=="soundfont")soundFontRendering(dir);else if(group=="session")sessionRendering(dir);else if(group=="mixer_automation")mixerAutomationRendering(dir);else check(false,"Unknown group");
        check(opendaw::diagnostics::realtimeViolations()==0,"No diagnostics from audio render callbacks");
        opendaw::diagnostics::shutdown();std::cout<<group<<": passed\n";return 0;
    }
    catch(const std::exception& error){realtime=false;std::cerr<<error.what()<<'\n';return 1;}
}
