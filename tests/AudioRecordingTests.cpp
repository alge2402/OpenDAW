#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/midi/MidiFile.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <stdexcept>
#if defined(_MSC_VER)
#include <malloc.h>
#endif

thread_local bool realtime=false,failAllocation=false;
std::atomic<unsigned> allocations{},frees{};
void* operator new(std::size_t size){if(failAllocation)throw std::bad_alloc();if(realtime)++allocations;if(auto* p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {if(realtime && p)++frees;std::free(p);}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
void* operator new(std::size_t size,std::align_val_t alignment)
{
    if(failAllocation)throw std::bad_alloc();if(realtime)++allocations;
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
#include <opendaw/model/Diagnostics.h>
#include <opendaw/engine/WaveFile.h>
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void until(F done,int ms=5000)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
    while(!done()){check(std::chrono::steady_clock::now()<end,"async recording timeout");std::this_thread::sleep_for(std::chrono::milliseconds(1));}
}
struct Fixture
{
    engine::AudioEngine audio;CommandService commands{audio};ObjectId track{};
    std::array<float,1024> left{},right{},inL{},inR{};const float* inputs[2]{inL.data(),inR.data()};
    Fixture(const std::filesystem::path& dir,double rate=48000)
    {
        commands.setRecordingDirectory(dir/"Unsaved");check(audio.prepare(rate),"prepare");audio.setAudioInputCount(2);
        track=command(AddTrack{TrackKind::audio,"Microphone"});ready();command(SetRecordArm{track});
        for(std::size_t n=0;n<inL.size();++n){inL[n]=float(.3*std::sin(n*.071));inR[n]=float(.6*std::cos(n*.041));}
    }
    ObjectId command(const Command& c){const auto r=commands.execute(c);if(!r.ok())throw std::runtime_error(errorMessage(r.error));return r.id;}
    void ready(){check(audio.waitForGraph(commands.snapshot().revision),"graph prepared");audio.render(left.data(),right.data(),0);}
    void start(unsigned channels=1,unsigned first=0)
    {
        check(commands.configureAudioRecording(track,first,channels,false).ok(),"input assignment");check(commands.audioRecordingStatus().ready,"audio ready");command(Record{});
        // Snapshot before polling: readiness first observed after a poll still
        // needs another control-thread poll before transport is activated.
        // Recording itself starts only when the first input block is rendered.
        until([&]{const auto phase=audio.audioRecorder().status().phase;commands.pollAudioRecording();return phase!=engine::RecordingPhase::opening;});
        check(audio.isPlaying(),"asynchronous WAV opened before transport start");
    }
    void render(int n=256){audio.render(left.data(),right.data(),n,inputs,2);}
    ObjectId finish(bool stop=true)
    {
        if(stop)command(Stop{});
        until([&]{commands.pollImports();commands.pollAudioRecording();return !commands.audioRecordingStatus().busy;});ready();return commands.audioRecordingStatus().clipId;
    }
};
void data(const std::filesystem::path& dir,unsigned channels,double rate,unsigned first=0,int size=256)
{
    Fixture f(dir,rate);f.start(channels,first);for(int i=0;i<7;++i)f.render(size);const auto id=f.finish();check(id!=0,"ordinary audio clip created");
    const auto s=f.commands.audioRecordingStatus();check(s.result.ok(),"no recording error");check(s.capture.writtenFrames==7u*size && s.capture.capturedFrames==7u*size,"all samples preserved");
    const auto clips=f.commands.audioClips(f.track).items;check(clips.size()==1 && clips[0].id==id && clips[0].sourceFrames==7u*size && clips[0].sourceChannels==channels && clips[0].sourceSampleRate==rate,"clip source metadata");
    const auto w=engine::readWaveFile(s.file);check(w.ok(),"recorded float WAV decodes");check(w.audio->frames==7u*size && w.audio->channels==channels && w.audio->sampleRate==rate,"WAV header");
    check(std::filesystem::file_size(s.file)==58+7u*size*channels*4,"exact WAV length");
    for(unsigned n=0;n<7u*size;++n)for(unsigned c=0;c<channels;++c)
        check(w.audio->samples[n*channels+c]==(first+c==0?f.inL[n%size]:f.inR[n%size]),"sample exact PCM values and input channel order");
    bool preview=false;for(const auto& info:f.audio.buildStatus()->audioClips)if(info.clipId==id)for(const auto& p:info.peaks)preview|=p[1]>0.01f;check(preview,"non-silent waveform from background import");
    f.command(Seek{0});f.command(Play{});f.audio.render(f.left.data(),f.right.data(),1024);check(std::any_of(f.left.begin(),f.left.end(),[](float v){return std::abs(v)>.01f;}) || std::any_of(f.right.begin(),f.right.end(),[](float v){return std::abs(v)>.01f;}),"recorded ordinary clip plays");
}
void timeline(const std::filesystem::path& dir)
{
    Fixture f(dir);f.command(SetTempoMap{{{0,500000},{4800,1000000}}});f.ready();f.command(Seek{3840});f.start();
    for(int i=0;i<200;++i){f.render(256);if(i%8==0)std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    const auto id=f.finish();const auto c=f.commands.audioClips(f.track).items[0];
    check(id && *toTicks(c.position,f.commands.snapshot().project.timeSignature)==3840,"first input sample anchored to requested tick");
    check(f.commands.audioRecordingStatus().capture.startTick==3840 && c.sourceFrames==51200,"callback start clock and frame duration");
    ProjectState project;project.tempoMap={{0,500000},{4800,1000000}};
    const auto expected=audioDurationTicks(project,c.position,c.sourceFrames,48000);
    check(expected && c.lengthTicks==*expected,"tempo map clip duration follows physical seconds");
    Fixture rolling(dir/"Rolling");rolling.command(Play{});rolling.render(127);
    const auto before=rolling.audio.telemetry().positionTicks;const auto anchor=std::ceil(before-1e-7);
    const auto skipped=static_cast<unsigned>(std::llround((anchor-before)*48000/(120*960/60)));
    rolling.start();rolling.render(256);check(rolling.finish()!=0,"record during existing playback");
    const auto s=rolling.commands.audioRecordingStatus();const auto wav=engine::readWaveFile(s.file);
    check(s.capture.startTick==anchor && s.capture.writtenFrames==256-skipped && wav.ok() && wav.audio->samples[0]==rolling.inL[skipped],"rolling Record aligns first sample to representable PPQ tick without block-size rounding");
}
void history(const std::filesystem::path& dir,std::filesystem::path stem="Song")
{
    auto project=stem;project+=".opendaw";auto media=stem;media+=" Media";
    Fixture f(dir);f.command(SaveProject{dir/project});f.start(2);for(int i=0;i<4;++i)f.render();const auto id=f.finish();const auto path=f.commands.audioRecordingStatus().file;
    check(path.parent_path()==std::filesystem::absolute(dir/media/"Recordings"),"project-related media directory");
    f.command(Undo{});check(f.commands.audioClips(f.track).items.empty() && std::filesystem::exists(path),"undo keeps valuable WAV");
    f.command(Redo{});check(f.commands.audioClips(f.track).items[0].id==id,"redo same clip and media");f.command(SaveProject{dir/project});
    Fixture loaded(dir/"Load");loaded.command(LoadProject{dir/project});loaded.ready();const auto c=loaded.commands.audioClips(f.track).items;
    check(c.size()==1 && c[0].sourcePath==f.commands.audioClips(f.track).items[0].sourcePath,"format 14 project roundtrip");
    loaded.command(Play{});loaded.audio.render(loaded.left.data(),loaded.right.data(),256);check(std::any_of(loaded.left.begin(),loaded.left.begin()+256,[](float v){return std::abs(v)>.01;}),"reopened media plays");
}
class FaultSink final:public engine::AudioRecordingSink
{
public:
    std::shared_ptr<engine::AudioRecordingSink> disk=engine::makeWaveRecordingSink();
    std::atomic<bool> hold{},entered{};bool failOpen{},failWrite{},failClose{},throwWrite{};unsigned channels{};std::uint64_t frames{};
    bool open(const std::filesystem::path& p,unsigned r,unsigned c) override{check(!diagnostics::isRealtimeThread(),"open on writer");channels=c;return !failOpen && disk->open(p,r,c);}
    std::size_t write(std::span<const float> x) override
    {
        check(!diagnostics::isRealtimeThread(),"write on writer");entered=true;while(hold.load())std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if(throwWrite)throw std::runtime_error("disk failure");if(failWrite)x=x.first(std::min(x.size(),std::size_t(channels*13)));
        const auto n=disk->write(x);frames+=n;return n;
    }
    bool finalize(std::uint64_t n) override{check(!diagnostics::isRealtimeThread(),"finalize on writer");return disk->finalize(n) && !failClose;}
};
void failure(const std::filesystem::path& dir,const std::string& mode)
{
    engine::AudioRecorder rec;auto sink=std::make_shared<FaultSink>();
    sink->failOpen=mode=="open_error";sink->failWrite=mode=="disk_full";sink->failClose=mode=="finalize_error";sink->throwWrite=mode=="write_exception";sink->hold=mode=="overflow" || mode=="slow_writer";
    const auto path=dir/(mode+".wav");check(rec.start(path,48000,0,2,sink),"start fault fixture");
    until([&]{const auto p=rec.status().phase;return p==engine::RecordingPhase::ready || p==engine::RecordingPhase::complete;});
    if(!sink->failOpen)
    {
        check(rec.activate(),"activate fault");std::array<float,1024> in{};in.fill(.25f);const float* x[]{in.data(),in.data()};
        rec.capture(x,2,1024,960,true);
        until([&]{return sink->entered.load();});
        if(mode=="overflow")for(int i=0;i<300;++i)rec.capture(x,2,1024,960,true);
        if(mode=="slow_writer")for(int i=0;i<30;++i)rec.capture(x,2,1024,960,true);
        rec.stop();sink->hold=false;rec.waitUntilFinished();
    }
    const auto s=rec.status();
    const auto expected=mode=="open_error"?engine::RecordingError::open:mode=="overflow"?engine::RecordingError::overflow:mode=="finalize_error"?engine::RecordingError::finalize:mode=="slow_writer"?engine::RecordingError::none:engine::RecordingError::write;
    check(s.error==expected,"explicit writer failure status");
    if(mode=="overflow" || mode=="slow_writer" || mode=="disk_full")
    {const auto w=engine::readWaveFile(path);check(w.ok() && w.audio->frames==s.writtenFrames,"partial or buffered WAV finalized to actual complete frames");check(s.writtenFrames>0,"partial audio retained");}
    if(mode=="slow_writer")check(s.capturedFrames==31*1024 && s.writtenFrames==s.capturedFrames,"bounded queue absorbs temporary slow writer without loss");
}
void repeated(const std::filesystem::path& dir)
{
    Fixture f(dir);std::vector<std::filesystem::path> paths;
    for(int i=0;i<8;++i){f.start(i%2+1);f.render(64+i);check(f.finish()!=0,"repeated take");const auto path=f.commands.audioRecordingStatus().file;check(std::find(paths.begin(),paths.end(),path)==paths.end(),"unique file no overwrite");paths.push_back(path);}
    check(f.commands.audioClips(f.track).items.size()==8,"all takes normal clips");
    engine::AudioRecorder rec;const auto before=std::filesystem::file_size(paths[0]);check(rec.start(paths[0],48000,0,1),"collision attempt queued");
    until([&]{return rec.status().phase==engine::RecordingPhase::complete;});check(rec.status().error==engine::RecordingError::open && std::filesystem::file_size(paths[0])==before,"exclusive create protects previous take");
}
void loss(const std::filesystem::path& dir,bool shutdown)
{
    Fixture f(dir);f.start(2);for(int i=0;i<12;++i)f.render();const auto path=f.commands.audioRecordingStatus().file;
    if(shutdown){f.audio.shutdown();check(engine::readWaveFile(path).ok(),"shutdown drains and finalizes WAV");}
    else{f.audio.suspend();check(f.finish(false)!=0,"device loss retains partial clip");check(f.commands.audioRecordingStatus().capture.error==engine::RecordingError::inputLost,"device loss visible");}
}
void boundaries(const std::filesystem::path& dir)
{
    Fixture f(dir);f.command(SetRecordArm{});check(!f.commands.audioRecordingStatus().ready && !f.commands.execute(Record{}).ok(),"unarmed track cannot record");
    f.command(SetRecordArm{f.track});f.start();check(f.commands.execute(Seek{100}).error==Error::busy && f.commands.execute(Undo{}).error==Error::busy,"timeline/history frozen during capture");
    check(f.commands.execute(SaveProject{dir/"During.opendaw"}).error==Error::busy,"save waits for finalized clip");
    f.render();check(f.finish()!=0,"stop after a single block");
    f.start();const auto start=std::chrono::steady_clock::now();f.command(Stop{});check(std::chrono::steady_clock::now()-start<std::chrono::milliseconds(50),"Stop does not wait for writer");f.finish(false);
    check(f.commands.audioRecordingStatus().capture.writtenFrames==0,"stop before first block yields no spurious samples");
    f.start();f.render();auto replacement=std::make_shared<ProjectState>();
    check(f.commands.installLoadedProject(dir/"Replacement.opendaw",replacement,f.commands.snapshot().revision).error==Error::busy,"project close initiates safe take stop before replacement");
    check(f.finish(false)!=0 && f.commands.audioClips(f.track).items.size()==2,"closing project retains finalized clip in original song");
    check(f.commands.installLoadedProject(dir/"Replacement.opendaw",replacement,f.commands.snapshot().revision).ok(),"project can close after take commit");
    engine::AudioRecorder continuous;const auto path=dir/"Continuous.wav";
    check(continuous.start(path,48000,0,1),"continuous writer start");until([&]{return continuous.status().phase==engine::RecordingPhase::ready;});check(continuous.activate(),"continuous writer activate");
    std::array<float,1024> signal{};signal.fill(.2f);const float* input[]{signal.data()};for(int i=0;i<50;++i)continuous.capture(input,1,1024,0,true);
    until([&]{return continuous.status().writtenFrames>=48000;});
    until([&]{return engine::readWaveFile(path).ok();});
    check(continuous.status().phase==engine::RecordingPhase::recording,"WAV data and checkpoint readable while capture still runs");
    continuous.waitUntilFinished();const auto wave=engine::readWaveFile(path);check(wave.ok() && wave.audio->frames==51200 && wave.audio->samples.back()==.2f,"continuous writer final length and last PCM sample");
}
void monitoring(const std::filesystem::path& dir)
{
    Fixture f(dir);f.render();check(f.commands.audioRecordingStatus().peaks[0]>.1 && f.left[20]==0 && f.right[20]==0,"meter without software monitoring");
    check(!f.commands.audioRecordingStatus().monitor,"monitoring default off");
    check(f.commands.configureAudioRecording(f.track,0,2,true).ok(),"monitor on");f.render();check(std::abs(f.right[20])>.01 && f.audio.audioRecorder().status().capturedFrames==0,"stereo monitoring while stopped without recording");
    f.commands.configureAudioRecording(f.track,1,1,true);f.render();check(std::abs(f.left[20]-f.right[20])<1e-6 && std::abs(f.left[20])>.01,"mono monitor to both output channels");
    f.commands.configureAudioRecording(f.track,0,1,false);f.render();check(f.left[20]==0 && f.commands.audioRecordingStatus().peaks[0]>.1,"monitor off preserves meter");
    f.start();f.render();check(f.commands.configureAudioRecording(f.track,0,1,true).ok(),"monitor switch independent during capture");f.render();
    check(std::abs(f.left[20])>.01f && f.commands.configureAudioRecording(f.track,0,1,false).ok(),"monitoring active without changing recording route");f.render();
    check(f.finish()!=0 && f.commands.audioRecordingStatus().capture.writtenFrames==768,"monitor switching preserves contiguous recorded PCM");
}
void playback(const std::filesystem::path& dir,bool streaming)
{
    Fixture f(dir);
    const auto source=dir/"Long.wav";auto disk=engine::makeWaveRecordingSink();check(disk->open(source,48000,1),"playback source");
    std::array<float,4096> signal{};signal.fill(.07f);const unsigned blocks=streaming?2300:10;for(unsigned i=0;i<blocks;++i)check(disk->write(signal)==signal.size(),"source write");check(disk->finalize(std::uint64_t(blocks)*signal.size()),"source finalize");
    const auto job=f.command(ImportWav{f.track,source,{1,1,0}});until([&]{f.commands.pollImports();return f.commands.importStatus(job)->phase!=ImportPhase::queued;});f.ready();
    const auto midi=f.command(AddTrack{TrackKind::midi,"Concurrent MIDI"});const auto clip=f.command(AddMidiClip{midi,{1,1,0},7680,"Notes"});
    f.command(CreateNotes{clip,{{69,0,3840,100,1}}});f.ready();f.start(2);
    double energy=0;for(int i=0;i<100;++i){f.render();for(int n=0;n<256;++n)energy+=std::abs(f.left[n]);if(i%8==0)std::this_thread::sleep_for(std::chrono::milliseconds(2));}
    check(f.finish()!=0 && energy>100,"audio and MIDI playback during recording");
    std::array<engine::MidiRecord,32> events{};check(f.audio.drainMidi(events)>0,"scheduled MIDI still dispatched");
    if(streaming){const auto stats=f.audio.samplerStreamingStats();check(stats.sources>0 && stats.diskReads>0,"long audio uses streaming worker during capture");}
}
void rt(const std::filesystem::path& dir)
{
    Fixture f(dir);f.start(2);f.render();allocations=0;frees=0;const auto io=engine::audioRecordingIoThreadViolations();
    const auto begin=std::chrono::steady_clock::now();double maxUs=0;std::vector<double> times;times.reserve(1000);
    for(int i=0;i<1000;++i)
    {
        const auto b=std::chrono::steady_clock::now();realtime=true;f.render();realtime=false;
        const auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-b).count();times.push_back(us);maxUs=std::max(maxUs,us);
        if(i%8==0)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(!allocations && !frees,"zero callback heap allocation/free");check(engine::audioRecordingIoThreadViolations()==io && !engine::samplerIoThreadViolations(),"zero callback file I/O");
    std::sort(times.begin(),times.end());check(times[989]<5333.333,"recording render p99 meets 256/48k deadline");
    check(f.finish()!=0 && f.commands.audioRecordingStatus().result.ok(),"RT capture complete without overflow");
    std::cout<<"allocations="<<allocations<<" frees="<<frees<<" io_violations="<<engine::audioRecordingIoThreadViolations()-io<<" p99_us="<<times[989]<<" max_us="<<maxUs<<" elapsed="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<'\n';
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"arguments");const std::string group=argv[1];const auto dir=std::filesystem::absolute(argv[2])/diagnostics::newOperationId();std::filesystem::create_directories(dir);
        if(group=="mono")data(dir,1,48000);else if(group=="stereo")data(dir,2,48000);else if(group=="rates")for(auto r:{44100.,48000.})for(auto c:{1u,2u})data(dir,c,r);
        else if(group=="buffers")for(auto n:{1,64,127,256,511,1024})data(dir,2,48000,0,n);
        else if(group=="channels")data(dir,1,44100,1);else if(group=="timing")timeline(dir);else if(group=="history")history(dir);else if(group=="history_utf8")history(dir,std::filesystem::path(u8"Aufn\u00e4hme \u97f3"));else if(group=="repeated")repeated(dir);
        else if(group=="loss")loss(dir,false);else if(group=="shutdown")loss(dir,true);else if(group=="boundaries")boundaries(dir);else if(group=="monitoring")monitoring(dir);
        else if(group=="playback")playback(dir,false);else if(group=="streaming")playback(dir,true);else if(group=="realtime")rt(dir);
        else if(group=="filesystem")
        {
            const auto parent=dir/"FileNotDirectory";{std::ofstream file(parent);file<<"preserve";}
            engine::AudioRecorder rec;check(rec.start(parent/"Take.wav",48000,0,1),"filesystem request");until([&]{return rec.status().phase==engine::RecordingPhase::complete;});
            check(rec.status().error==engine::RecordingError::open && std::filesystem::file_size(parent)==8,"real filesystem failure preserved and reported");
        }
        else if(group=="open_error" || group=="disk_full" || group=="finalize_error" || group=="write_exception" || group=="overflow" || group=="slow_writer")failure(dir,group);else check(false,"unknown test group");
        std::cout<<"PASS audio_recording."<<group<<'\n';return 0;
    }
    catch(const std::exception& e){realtime=false;std::cerr<<"FAIL audio recording: "<<e.what()<<'\n';return 1;}
}
