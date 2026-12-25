#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/ui/FollowPlayhead.h>
#include <opendaw/ui/RemotePlayhead.h>
#include <opendaw/model/Diagnostics.h>
#include "WaveFixtures.h"
#include "SoundFontFixtures.h"
#include "SoundFontAllocationAudit.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <thread>
using namespace opendaw;using namespace model;using namespace control;
namespace
{
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
struct Fixture
{
    std::unique_ptr<engine::AudioEngine> audio;CommandService api;
    explicit Fixture(bool streaming=false):audio(std::make_unique<engine::AudioEngine>(streaming?engine::StreamingConfig{8*1024*1024,0}:engine::defaultStreamingConfig())),api(*audio){}
    ObjectId send(const Command& c){const auto r=api.execute(c);check(r.ok(),errorMessage(r.error));return r.id;}
    ProjectState state(){ProjectSaveSnapshot snapshot;check(api.prepareProjectSave(snapshot).ok(),"Snapshot");return *snapshot.project;}
    ObjectId noteTrack(const char* name="Piano",int pitch=60,Tick start=0,Tick length=3840)
    {const auto t=send(AddTrack{TrackKind::midi,name}),c=send(AddMidiClip{t,fromTicks(start,{4,4}),length});send(CreateNotes{c,{{pitch,0,length,100,1}}});return t;}
    void ready(){check(audio->prepare(48000) && audio->waitForGraph(api.snapshot().revision),"Ready graph");audio->render(nullptr,nullptr,0);}
};
void region(const std::string& mode,const std::filesystem::path& dir)
{
    Fixture f;check(f.api.loopRegion()==SongRegion{} && f.api.songContentEnd()==0,"Empty region is explicitly undefined");
    f.noteTrack();check(f.api.loopRegion().out==3840,"OUT suggestion is content end");
    if(mode=="region")
    {
        auto rev=f.api.snapshot().revision;check(!f.api.execute(SetLoopRegion{2000,2000}).ok() && !f.api.execute(SetLoopRegion{-1,9000}).ok() && f.api.snapshot().revision==rev,"Invalid regions atomic");
        f.send(SetLoopRegion{960,2880});f.send(SetLoopEnabled{true});check(f.api.loopRegion()==SongRegion{960,2880,true},"Region set");
        f.send(SetTimeSignature{{7,8}});check(f.api.loopRegion().in==960,"Absolute ticks independent of meter");return;
    }
    f.send(SetLoopRegion{960,2880});f.send(SetLoopEnabled{true});
    if(mode=="history")
    {f.send(Undo{});check(!f.api.loopRegion().loop,"Undo loop");f.send(Undo{});check(f.api.loopRegion()==SongRegion{0,3840,false},"Undo region uses content");f.send(Redo{});f.send(Redo{});check(f.api.loopRegion()==SongRegion{960,2880,true},"Redo");return;}
    const auto file=dir/"region.opendaw";f.send(SaveProject{file});ProjectState restored;check(readProjectFile(file,restored).ok() && restored.songRegion==SongRegion{960,2880,true},"Format17 exact region roundtrip");
    std::ifstream in(file);std::string line;std::getline(in,line);check(line=="OPENDAW_PROJECT 17","Conditional format17");
    f.send(NewProject{});f.send(LoadProject{file});check(f.api.loopRegion()==restored.songRegion,"Command reload");
    restored.songRegion={};check(writeProjectFile(dir/"legacy.opendaw",restored,restored.nextId).ok(),"Legacy write");ProjectState legacy;check(readProjectFile(dir/"legacy.opendaw",legacy).ok() && legacy.songRegion==SongRegion{} && effectiveSongRegion(legacy).out==3840,"Legacy suggestion does not alter state");
}
void metronome(const std::filesystem::path& dir,bool persistence)
{
    Fixture f;const auto revision=f.api.snapshot().revision;
    f.api.configureMetronomePreference(dir/"metronome.txt");f.send(SetMetronomeOutput{false});f.send(SetMetronome{true});
    check(!f.api.metronomeLocalOutput(),"Enabled is silent until explicit output selection");
    f.send(SetMetronomeOutput{true});check(f.api.snapshot().revision==revision && !f.api.snapshot().dirty,"Host preference outside song history");
    if(persistence)
    {
        Fixture restarted;restarted.api.configureMetronomePreference(dir/"metronome.txt");
        check(restarted.api.metronomeEnabled() && restarted.api.metronomeLocalOutput(),"Exact host settings restored on restart");
        std::ofstream(dir/"metronome.txt")<<"corrupt";Fixture corrupt;corrupt.api.configureMetronomePreference(dir/"metronome.txt");
        check(!corrupt.api.metronomeEnabled() && !corrupt.api.metronomeLocalOutput(),"Corrupt preference never enables clicks");return;
    }
    f.send(SetTempoMap{{{0,500000},{1920,250000}}});f.send(SetMeterMap{{{0,{4,4}},{1920,{3,8}}}});
    f.ready();f.send(Play{});std::array<float,256> l{},r{};std::vector<std::uint64_t> clicks;bool inClick=false;std::uint64_t frame=0;
    const auto violations=diagnostics::realtimeViolations();
    for(int block=0;block<380;++block)
    {
        fontRealtime=true;f.audio->render(l.data(),r.data(),256);fontRealtime=false;
        for(int i=0;i<256;++i,++frame){const bool signal=std::abs(l[i])>.01;if(signal && !inClick){if(clicks.empty() || frame-clicks.back()>2000)clicks.push_back(frame);}inClick=signal;check(std::isfinite(l[i]) && l[i]==r[i],"Finite stereo click");}
    }
    check(clicks.size()>=9,"Click continues across tempo and meter maps");
    check(clicks[0]<10 && std::abs(double(clicks[1])-24000)<10 && std::abs(double(clicks[2])-48000)<10 && std::abs(double(clicks[3])-54000)<10,"Sample accurate map-aware beat boundaries, including eighth-note meter");
    check(fontAllocations==0 && fontFrees==0 && diagnostics::realtimeViolations()==violations,"Click render performs no heap allocation or I/O");
    f.send(SetMetronomeOutput{false});f.audio->render(l.data(),r.data(),256);for(auto x:l)check(x==0,"Explicit mute removes the click immediately");
    f.send(SetMetronomeOutput{true});f.send(Stop{});f.audio->render(l.data(),r.data(),256);for(auto x:l)check(x==0,"Stopped transport never clicks");
    f.send(SetLoopRegion{0,960});f.send(SetLoopEnabled{true});check(f.audio->waitForGraph(f.api.snapshot().revision),"Loop graph ready");f.audio->render(l.data(),r.data(),0);
    const auto epoch=f.audio->transportDiscontinuity();f.send(Seek{5000});f.send(Play{});f.audio->render(l.data(),r.data(),256);
    check(f.audio->transportDiscontinuity()>=epoch+2,"Seek and out-of-region loop entry publish separate discontinuities");unsigned pulses{};
    for(int b=0;b<200;++b){f.audio->render(l.data(),r.data(),256);for(auto x:l)if(std::abs(x)>.01)++pulses;}
    check(pulses>100,"Loop continues generating click pulses");
}
void remoteJitter()
{
    ProjectState project;project.tempoMap={{0,500000},{960,250000}};ui::RemotePlayhead view;
    auto at=view.position(project,900,true,1,0,1,.1);check(at>1100,"Prediction integrates tempo map crossing");
    auto next=view.position(project,880,true,2,0,1,0);check(next>=at,"Late sample never jumps backwards");
    check(view.position(project,0,true,1,0,1,0)==next,"Reordered packet ignored");
    check(view.position(project,100,true,3,1,1,0)==100,"Confirmed seek epoch permits backwards movement");
    const auto capped=view.position(project,100,true,4,1,1,100);check(capped<1000,"Loss prediction bounded to 250ms");
    project.songRegion={0,960,true};ui::RemotePlayhead loop;check(loop.position(project,950,true,1,1,1,.2)<960,"No speculative reverse loop before confirmation");
    check(loop.position(project,10,true,2,2,1,0)==10,"Confirmed loop wraps cleanly");
    check(loop.position(project,30,false,3,2,1,.2)==30,"Stopped owner position is exact");
    view.reset();check(view.position(project,1800,true,1,0,1,0)==1800,"A new authenticated view resets its sequence even with the same project generation");
    check(view.lastPosition()==1800,"Unavailable clock can freeze the last display without fabricating a stop");
}
void follow()
{
    ui::FollowPlayhead follow;check(follow.active(),"Follow defaults on");
    for(auto width:{100.,400.,1200.,4000.})for(auto scale:{7./960,28./960,192./960,224./960})
    {
        double start=0;for(auto tick:{0.,1.,1000.,60000.,3.8e9,0.})
        {
            start=follow.start(tick,start,scale,width,true);check(std::abs(start-std::max(0.,tick-width*.5/scale))<1e-5,"Playhead centred except at song start");check(start>=0 && (tick-start)*scale>=-1e-5 && (tick-start)*scale<width,"Seek/loop/long-song cursor remains visible");
            check(follow.start(tick+5000,start,scale,width,false)==start,"Stopped view stable");check(follow.start(tick+5000,start,scale,width,true,true)==start,"Drag blocks follow");
        }
    }
    follow.manual(true);check(follow.suspended && follow.start(100000,0,1,1000,true)==0,"Manual pause survives view switch");follow.click();check(follow.active(),"One click resumes");follow.click();check(!follow.enabled && follow.start(100000,0,1,1000,true)==0,"Toggle off transport independent");follow.click();check(follow.active(),"Toggle on");
}
void loops(const std::string& mode,const std::filesystem::path& dir)
{
    Fixture f(mode=="streaming");f.noteTrack("MIDI",60,0,3840);
    if(mode=="tempo"){f.send(SetTempoMap{{{0,500000},{960,750000},{1920,250000}}});f.send(SetMeterMap{{{0,{4,4}},{1920,{3,4}}}});}
    if(mode=="soundfont")
    {
        const auto bank=dir/"loop.sf2";sfFixtures::write(bank,sfFixtures::font(false,{}));auto project=f.state();const auto id=project.nextId++;project.soundFonts.push_back({id,"QA",fixtures::utf8(bank)});project.tracks[0].instrument={InstrumentKind::soundFont,id,0,0};
        check(writeProjectFile(dir/"font.opendaw",project,project.nextId).ok(),"Font project");f.send(LoadProject{dir/"font.opendaw"});
    }
    if(mode=="streaming")
    {const auto path=dir/"loop-source.wav";fixtures::wave(path,48000,2,std::vector<float>(48000*4,.125f));const auto t=f.send(AddTrack{TrackKind::audio,"Stream"});f.send(AttachAudioClip{t,{0,"Wave",{1,1,0},0,48000,2,96000,fixtures::utf8(path)}});}
    f.send(SetLoopRegion{960,1920});f.send(SetLoopEnabled{true});f.ready();f.send(Seek{0});f.send(Play{});
    std::array<float,256> l{},r{};double energy=0;const auto duration=f.api.songSeconds(1920)-f.api.songSeconds(960);
    for(int i=0;i<1500;++i)
    {
        if(mode=="streaming"){check(f.audio->warmOfflineBlock(256,{}),"Warm streamed loop");}
        f.audio->render(l.data(),r.data(),256);const auto position=f.audio->telemetry().positionTicks;check(position>=960-1e-4 && position<1920,"Wrapped position always IN..OUT");for(auto x:l)energy+=std::abs(x);
    }
    const auto expected=secondsToTick(f.state(),f.api.songSeconds(960)+std::fmod(1500.*256/48000,duration));check(std::abs(expected-f.audio->telemetry().positionTicks)<.002,"Sample-accurate multi-cycle phase with fractional overshoot");
    check(energy>1 && f.audio->telemetry().fault==engine::RenderFault::none,"Audible loop without render fault");
    if(mode=="midi")
    {std::array<engine::MidiRecord,2048> records{};const auto n=f.audio->drainMidi(records);std::size_t on=0,off=0;for(std::size_t i=0;i<n;++i)(records[i].on?on:off)++;check(on>5 && off>=on-1,"Chased notes get note-off at each OUT");}
    f.send(Stop{});
    f.audio->render(l.data(),r.data(),256);
    check(std::all_of(l.begin(),l.end(),[](float x){return x==0;}) &&
          std::all_of(r.begin(),r.end(),[](float x){return x==0;}),"Manual stop silences the active loop on both channels");
    check(f.audio->stoppedNotes()>=1 && f.audio->telemetry().activeVoices==0,"Manual loop stop clears the held notes");
    f.send(Play{});
    f.send(SetLoopEnabled{false});check(f.audio->waitForGraph(f.api.snapshot().revision),"Loop-off graph");f.audio->render(l.data(),r.data(),256);for(int i=0;i<250;++i)f.audio->render(l.data(),r.data(),256);
    check(f.audio->telemetry().positionTicks==1920 && !f.audio->isPlaying(),"Leaving loop stops at OUT");
    f.send(SetAutoStopAtOut{false});f.send(Play{});f.audio->render(l.data(),r.data(),256);
    check(f.audio->telemetry().positionTicks>1920,"Disabling auto stop continues linear");
}
void outMarker(const std::filesystem::path& dir)
{
    Fixture f;
    f.noteTrack();
    const auto source=dir/"linear.wav";
    fixtures::wave(source,48000,2,std::vector<float>(48000*2,.125f));
    const auto audio=f.send(AddTrack{TrackKind::audio,"Audio spans OUT"});
    f.send(AttachAudioClip{audio,{0,"Linear",{1,1,0},0,48000,2,48000,fixtures::utf8(source)}});
    f.send(SetTempoMap{{{0,500000},{960,400000}}});
    f.send(SetMeterMap{{{0,{4,4}},{960,{3,8}}}});
    f.send(SetLoopRegion{0,1440});
    f.ready();f.send(Play{});
    const auto boundary=std::uint64_t(std::llround(f.api.songSeconds(1440)*48000));
    std::array<float,511> l{},r{};
    std::uint64_t frame{};
    for(unsigned block=0;frame<boundary+1024;++block)
    {
        const auto size=std::array{137,511,79}[block%3];
        f.audio->render(l.data(),r.data(),size);
        for(int i=0;i<size;++i,++frame)
        {
            if(frame+5>=boundary && frame<boundary)check(std::abs(l[i])>.001f,"Audio reaches OUT");
            if(frame>=boundary)check(l[i]==0 && r[i]==0,"Audio source stops at OUT");
        }
    }
    check(f.api.lastStopReason()==engine::TransportStopReason::outMarker && !f.audio->isPlaying()
        && f.audio->telemetry().positionTicks==1440,"OUT position and reason held after the stop");
    std::array<engine::MidiRecord,16> records{};
    const auto count=f.audio->drainMidi(records);
    check(count==2 && records[0].on && !records[1].on && records[1].sampleFrame==boundary,
        "MIDI note and audio sources stop on the same frame");
    f.send(Play{});f.audio->render(l.data(),r.data(),79);
    check(!f.audio->isPlaying() && f.audio->telemetry().positionTicks==1440,"Play at OUT does not rewind or emit song notes");
    f.send(Undo{});check(f.audio->waitForGraph(f.api.snapshot().revision),"Graph after clearing OUT");
    f.send(Seek{3838});f.send(Play{});f.audio->render(l.data(),r.data(),511);
    check(!f.audio->isPlaying() && f.audio->telemetry().positionTicks==3840
        && f.api.lastStopReason()==engine::TransportStopReason::outMarker,
        "Auto-stop uses the displayed OUT at the content end when no region was saved");
    check(f.audio->telemetry().activeVoices==0 && l.back()==0 && r.back()==0,
        "Implicit OUT clears the held note and audio");
    check(f.api.sharedTimeline().region==SongRegion{},"Automatic OUT leaves the saved region untouched");

    const auto preference=dir/"auto-stop-preference.txt";
    f.api.configureMetronomePreference(preference);
    f.send(SetAutoStopAtOut{false});
    f.send(Seek{3838});f.send(Play{});f.audio->render(l.data(),r.data(),511);
    check(f.audio->isPlaying() && f.audio->telemetry().positionTicks>3840,"Disabled auto-stop allows playing past implicit OUT");
    Fixture restarted;
    restarted.api.configureMetronomePreference(preference);
    check(!restarted.api.autoStopAtOut(),"Disabled auto-stop restored on restart");
    restarted.send(SetAutoStopAtOut{true});
    f.api.configureMetronomePreference(preference);
    check(f.api.autoStopAtOut(),"Enabled auto-stop restored on restart");

    restarted.ready();restarted.send(Play{});restarted.audio->render(l.data(),r.data(),79);
    check(restarted.audio->isPlaying() && restarted.audio->telemetry().positionTicks>0,
        "An empty arrangement has no effective OUT");
}
ProjectState song()
{Fixture f;f.noteTrack("Piano");return f.state();}
std::filesystem::path output(const std::filesystem::path& dir,const char* name="export.wav")
{const auto p=dir/name;std::filesystem::remove(p);return p;}
engine::AudioExportResult render(const ProjectState& project,const std::filesystem::path& path,engine::WaveEncoding encoding=engine::WaveEncoding::float32,unsigned rate=48000,bool region=false,double tail=0,engine::PluginFactory* factory=nullptr,engine::StreamingConfig config=engine::defaultStreamingConfig())
{engine::AudioExportOptions options;options.path=path;options.sampleRate=rate;options.encoding=encoding;options.region=region;options.tailSeconds=tail;auto result=engine::exportAudio(project,options,factory,{}, {},config);check(result.ok,result.message);return result;}
void exports(const std::string& mode,const std::filesystem::path& dir)
{
    auto project=song();const auto path=output(dir);
    if(mode=="preroll")
    {
        project.tempoBpm=123;const auto full=output(dir,"full.wav");render(project,full,engine::WaveEncoding::float32,44100);
        project.songRegion={961,1919,false};const auto result=render(project,path,engine::WaveEncoding::float32,44100,true);
        const auto a=engine::readWaveFile(full),b=engine::readWaveFile(path);const auto first=static_cast<std::size_t>(std::llround(tickToSeconds(project,961)*44100));const auto last=static_cast<std::size_t>(std::llround(tickToSeconds(project,1919)*44100));
        check(a.ok() && b.ok() && result.frames==last-first,"Independent endpoint sample rounding");
        for(std::size_t i=0;i<b.audio->samples.size();++i)check(b.audio->samples[i]==a.audio->samples[first*2+i],"Preroll preserves oscillator/instrument history exactly");return;
    }
    if(mode=="tail")
    {
        auto& clip=project.tracks[0].clips[0];MidiNote future;future.id=project.nextId++;future.pitch=72;future.startTick=2400;future.lengthTicks=960;clip.notes.push_back(future);project.songRegion={0,1920,false};
        const auto result=render(project,path,engine::WaveEncoding::float32,48000,true,1);const auto wave=engine::readWaveFile(path);check(result.frames==96000 && wave.ok(),"Explicit tail extends exactly one second");
        float last=0;for(std::size_t i=90000*2;i<wave.audio->samples.size();++i)last=std::max(last,std::abs(wave.audio->samples[i]));check(last<1e-6,"No future notes after OUT, released voices decay");return;
    }
    if(mode=="controls")
    {
        project={};const auto source=dir/"level.wav";fixtures::wave(source,48000,2,std::vector<float>(96000,.25f));
        for(int i=0;i<2;++i){Track t;t.id=project.nextId++;t.kind=TrackKind::audio;t.name=i?"Right":"Left";t.mixer.volume=i?1:.5;t.mixer.pan=i?1:-1;AudioClip c{project.nextId++,"Level",{1,1,0},1920,48000,2,48000,fixtures::utf8(source)};c.gain=i?1:.5;t.audioClips.push_back(c);project.tracks.push_back(t);}
        render(project,path);auto wave=engine::readWaveFile(path);check(wave.ok() && std::abs(wave.audio->samples[2000]-.0625)<1e-6 && std::abs(wave.audio->samples[2001]-.25)<1e-6,"Clip gain/track gain/stereo pan");
        project.tracks[0].mixer.solo=true;std::filesystem::remove(path);render(project,path);wave=engine::readWaveFile(path);check(std::abs(wave.audio->samples[2001])<1e-6,"Solo excludes other track");
        project.tracks[0].mixer.mute=true;std::filesystem::remove(path);render(project,path);wave=engine::readWaveFile(path);check(std::abs(wave.audio->samples[2000])<1e-6 && std::abs(wave.audio->samples[2001])<1e-6,"Mute and solo honored");return;
    }
    if(mode=="soundfont")
    {
        const auto bank=dir/"export.sf2";sfFixtures::write(bank,sfFixtures::font(false,{}));const auto id=project.nextId++;project.soundFonts.push_back({id,"QA",fixtures::utf8(bank)});project.tracks[0].instrument={InstrumentKind::soundFont,id,0,0};const auto result=render(project,path);check(result.frames==96000 && result.peak>.001,"SoundFont actual export");
        auto bytes=sfFixtures::font(false,{});const std::array<std::uint8_t,4> tag{'s','h','d','r'};const auto found=std::search(bytes.begin(),bytes.end(),tag.begin(),tag.end());check(found!=bytes.end(),"Sample-header fixture table");const auto sh=static_cast<std::size_t>(found-bytes.begin())+8;
        auto put=[&](std::size_t at,std::uint32_t value){for(unsigned n=0;n<4;++n)bytes[at+n]=static_cast<std::uint8_t>(value>>(8*n));};put(sh+28,2300);put(sh+32,100);
        const auto warningBank=dir/"advisory.sf2";sfFixtures::write(warningBank,bytes);project.soundFonts[0].path=fixtures::utf8(warningBank);std::filesystem::remove(path);
        const auto warned=render(project,path);check(warned.peak>.001 && warned.message.find("SoundFont-Hinweis")!=std::string::npos,"Validated SoundFont metadata warnings remain visible but do not block actual mix export");
        std::filesystem::remove(path);project.tracks[0].instrument.bank=999;engine::AudioExportOptions options;options.path=path;
        const auto missing=engine::exportAudio(project,options,nullptr);check(!missing.ok && !std::filesystem::exists(path),"Missing playable preset still rejects incomplete export");return;
    }
    if(mode=="formats")
    {
        for(auto encoding:{engine::WaveEncoding::pcm16,engine::WaveEncoding::pcm24,engine::WaveEncoding::float32})for(auto rate:{44100u,48000u,96000u})
        {std::filesystem::remove(path);const auto result=render(project,path,encoding,rate);const auto wave=engine::readWaveFile(path);check(wave.ok() && wave.audio->channels==2 && wave.audio->sampleRate==rate && wave.audio->frames==rate*2 && wave.audio->bits==(encoding==engine::WaveEncoding::pcm16?16:encoding==engine::WaveEncoding::pcm24?24:32) && result.peak>.01,"Formats/rates/frames/non-silent");}return;
    }
    if(mode=="range")
    {
        project.tempoMap={{0,500000},{960,750000},{1920,250000}};project.meterMap={{0,{4,4}},{1920,{3,4}}};project.songRegion={960,2880,true};
        auto result=render(project,path,engine::WaveEncoding::float32,48000,true,.125);check(result.frames==54000,"Map-aware region exactly 1+0.125 seconds");return;
    }
    if(mode=="mix" || mode=="automation")
    {
        Fixture f;const auto a=f.noteTrack("Piano",60),b=f.noteTrack("Bass",36);f.send(SetTrackMixerParameter{a,MixerParameter::pan,-1});f.send(SetTrackMixerParameter{b,MixerParameter::pan,1});
        if(mode=="automation"){f.send(AddMasterAutomationPoint{MasterParameter::volume,0,0});f.send(AddMasterAutomationPoint{MasterParameter::volume,1920,1});}
        const auto result=render(f.state(),path);const auto wave=engine::readWaveFile(path);check(wave.ok() && result.peak>.01,"Master mix audible");
        double first=0,last=0,diff=0;for(std::size_t n=0;n<wave.audio->frames;++n){auto l=wave.audio->samples[n*2],r=wave.audio->samples[n*2+1];diff+=std::abs(l-r);if(n<4800)first+=std::abs(l);if(n>=48000 && n<52800)last+=std::abs(l);}check(diff>1,"Pan keeps independent stereo sources");if(mode=="automation")check(last>first*3,"Master automation preserved");return;
    }
    if(mode=="streaming" || mode=="sampler")
    {
        const auto source=dir/"source.wav";fixtures::wave(source,44100,2,std::vector<float>(44100*4,.125f));
        project={};Track t;t.id=project.nextId++;t.kind=TrackKind::audio;t.name="Streaming";
        if(mode=="streaming"){AudioClip c;c.id=project.nextId++;c.name="Source";c.sourcePath=fixtures::utf8(source);c.sourceSampleRate=44100;c.sourceChannels=2;c.sourceFrames=88200;c.lengthTicks=3840;t.audioClips.push_back(c);}
        else{t.kind=TrackKind::midi;t.instrument.kind=InstrumentKind::sampler;auto& s=t.instrument.sampler;s.path=fixtures::utf8(source);s.frames=88200;s.loopEnd=88200;s.sampleRate=44100;s.channels=2;s.rootKey=60;MidiClip c;c.id=project.nextId++;MidiNote n;n.id=project.nextId++;n.lengthTicks=3840;c.notes.push_back(n);t.clips.push_back(c);}
        project.tracks.push_back(t);auto result=render(project,path,engine::WaveEncoding::float32,48000,false,0,nullptr,engine::StreamingConfig{8*1024*1024,0});check(result.frames==96000 && result.peak>.01,"Streaming and resampling without missing pages");return;
    }
    if(mode=="cancel")
    {
        engine::AudioExportOptions options;options.path=path;std::stop_source stop;std::uint64_t progressed=0;
        const auto result=engine::exportAudio(project,options,nullptr,stop.get_token(),[&](auto n,auto){progressed=n;stop.request_stop();});
        check(progressed>0 && result.cancelled && !result.ok && !std::filesystem::exists(path),"Cancel mid-render does not publish");
        for(const auto& entry:std::filesystem::directory_iterator(dir))check(entry.path().extension()!=".tmp","No staged file after cancellation");return;
    }
    if(mode=="io")
    {
        const auto first=render(project,path);const auto size=std::filesystem::file_size(path);engine::AudioExportOptions options;options.path=path;auto result=engine::exportAudio(project,options,nullptr);
        check(!result.ok && std::filesystem::file_size(path)==size,"Existing destination preserved");options.path=dir/"missing-parent"/"cannot.wav";result=engine::exportAudio(project,options,nullptr);check(!result.ok && !std::filesystem::exists(options.path),"Write/open failure");
        options.path=output(dir,"outside.wav");options.allowedDirectory=dir/"allowed";std::filesystem::create_directories(options.allowedDirectory);result=engine::exportAudio(project,options,nullptr);check(!result.ok && !std::filesystem::exists(options.path),"Worker rechecks approved root");return;
    }
    if(mode=="jobs")
    {
        Fixture f;f.noteTrack();f.ready();f.send(Play{});const auto before=f.audio->telemetry();engine::AudioExportOptions options;options.path=path;options.realtimePacing=true;
        const auto id=f.send(ExportAudio{options});check(!f.api.execute(ExportAudio{options}).ok(),"One bounded job");f.send(CancelAudioExport{id});
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(f.api.audioExportStatus().running && std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(1));const auto status=f.api.audioExportStatus();check(status.done && status.result.cancelled && !std::filesystem::exists(path),"Async terminal cancellation");check(f.audio->telemetry().playing && f.audio->telemetry().positionTicks==before.positionTicks,"Live engine state unchanged by independent export");return;
    }
    if(mode=="clipping")
    {
        const auto source=dir/"hot.wav";fixtures::wave(source,48000,2,std::vector<float>(96000,.5f));project={};Track t;t.id=project.nextId++;t.name="Hot";t.kind=TrackKind::audio;t.mixer.volume=2;project.master.volume=2;t.audioClips.push_back({project.nextId++,"Hot",{1,1,0},1920,48000,2,48000,fixtures::utf8(source)});project.tracks.push_back(t);
        const auto floating=render(project,path);check(floating.peak>1 && floating.clippedSamples==0,"Float retains headroom without mastering");std::filesystem::remove(path);const auto pcm=render(project,path,engine::WaveEncoding::pcm16);const auto wave=engine::readWaveFile(path);check(pcm.clippedSamples>0 && wave.ok() && *std::max_element(wave.audio->samples.begin(),wave.audio->samples.end())<1,"PCM saturation counted");return;
    }
    throw std::runtime_error("Unknown export mode");
}
void recording()
{
    Fixture f;const auto track=f.noteTrack();f.send(SetLoopRegion{0,960});f.send(SetLoopEnabled{true});f.ready();f.api.setMidiInputRoute(track,true);f.send(SetRecordArm{track,0});f.send(Record{});
    check(f.audio->sendLiveMidi(track,0x90,64,100,0),"Input note");std::array<float,256> l{},r{};
    for(int i=0;i<300;++i)f.audio->render(l.data(),r.data(),256);
    check(f.audio->telemetry().positionTicks>960 && f.api.loopRegion().loop,"MIDI take linear while loop preference retained");
    check(f.audio->sendLiveMidi(track,0x80,64,0,0),"Input off");f.api.pollMidiRecording();f.send(Stop{});check(f.api.midiRecordingStatus().clipId!=0 && f.api.loopRegion().loop,"Take safely committed, loop retained");
}
void audioRecording(const std::filesystem::path& dir)
{
    Fixture f;const auto track=f.send(AddTrack{TrackKind::audio,"Input"});f.send(SetLoopRegion{0,960});f.send(SetLoopEnabled{true});f.ready();f.audio->setAudioInputCount(2);f.api.setRecordingDirectory(dir/"Recordings");f.send(SetRecordArm{track});
    check(f.api.configureAudioRecording(track,0,2,false).ok(),"Audio route");f.send(Record{});
    auto wait=[&](auto condition){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!condition()){check(std::chrono::steady_clock::now()<end,"Audio async deadline");std::this_thread::sleep_for(std::chrono::milliseconds(1));}};
    wait([&]{f.api.pollAudioRecording();return f.audio->isPlaying();});
    std::array<float,256> l{},r{},input{};input.fill(.2f);const float* inputs[]{input.data(),input.data()};
    for(int i=0;i<150;++i){f.audio->render(l.data(),r.data(),256,inputs,2);if((i%16)==0)std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    check(f.audio->telemetry().positionTicks>960 && f.api.loopRegion().loop,"Audio recording stays linear with loop retained");f.send(Stop{});
    wait([&]{f.api.pollImports();f.api.pollAudioRecording();return !f.api.audioRecordingStatus().busy;});check(f.api.audioRecordingStatus().clipId!=0,"Audio take imported");
    const auto recording=engine::readWaveFile(f.api.audioRecordingStatus().file);check(recording.ok() && recording.audio->frames==38400,"Recorded sample count unchanged");
}
void prepareGui(const std::filesystem::path& dir)
{
    const auto* profile=std::getenv("USERPROFILE");check(profile!=nullptr,"Windows QA profile");
    const auto bank=std::filesystem::path(profile)/"Downloads/GeneralUser_GS_v2.0.3--doc_r6/GeneralUser-GS/GeneralUser-GS.sf2";check(std::filesystem::is_regular_file(bank),"Original read-only GeneralUser bank available");
    ProjectState project;project.name="Loop Export Follow QA";const auto font=project.nextId++;project.soundFonts.push_back({font,"GeneralUser GS (Original, nur lesend)",fixtures::utf8(bank)});
    for(int n=0;n<3;++n)
    {
        Track t;t.id=project.nextId++;t.name=n==0?"Piano":n==1?"Bass":"Drums";t.instrument={InstrumentKind::soundFont,font,n==2?128:0,n==1?32:0};t.mixer.volume=.35;
        MidiClip clip;clip.id=project.nextId++;clip.name=t.name+" - langer Song";clip.lengthTicks=384000;
        for(int beat=0;beat<400;++beat){MidiNote note;note.id=project.nextId++;note.startTick=beat*960;note.lengthTicks=n==2?120:720;note.pitch=n==0?60+(beat%4)*2:n==1?36+(beat%2)*7:beat%2?38:36;note.velocity=n==2?90:80;note.channel=n==2?10:n+1;clip.notes.push_back(note);}
        t.clips.push_back(clip);project.tracks.push_back(t);
    }
    project.tempoMap={{0,500000},{61440,666667},{122880,400000}};project.meterMap={{0,{4,4}},{61440,{3,4}}};project.songRegion={0,15360,false};project.markers.push_back({project.nextId++,"Refrain",61440});
    check(writeProjectFile(dir/"Loop-Export-Follow-QA.opendaw",project,project.nextId).ok(),"Prepare real GUI project");
}
void realtime()
{
    Fixture f;f.noteTrack();f.send(SetLoopRegion{0,24});f.send(SetLoopEnabled{true});f.ready();f.send(Play{});std::array<float,256> l{},r{};double maxMs=0;auto before=diagnostics::realtimeViolations();
    for(int i=0;i<200;++i){const auto start=std::chrono::steady_clock::now();fontRealtime=true;f.audio->render(l.data(),r.data(),256);fontRealtime=false;maxMs=std::max(maxMs,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}
    check(fontAllocations==0 && fontFrees==0 && diagnostics::realtimeViolations()==before,"Loop RT no heap/diagnostics/I/O");check(maxMs<256000./48000,"256-frame realtime deadline unchanged");std::cout<<"loop_max_callback_ms="<<maxMs<<'\n';
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc==3,"Case and directory");const std::string mode=argv[1];const auto dir=std::filesystem::absolute(std::filesystem::u8path(argv[2]));std::filesystem::create_directories(dir);
        if(mode=="prepare_gui")prepareGui(dir);else if(mode=="region" || mode=="storage" || mode=="history")region(mode,dir);
        else if(mode=="recording_audio")audioRecording(dir);else if(mode=="recording")recording();else if(mode=="follow")follow();else if(mode=="realtime")realtime();
        else if(mode=="metronome" || mode=="metronome_persistence")metronome(dir,mode=="metronome_persistence");
        else if(mode=="remote_jitter")remoteJitter();
        else if(mode=="out_marker")outMarker(dir);
        else if(mode.starts_with("loop_"))loops(mode.substr(5),dir);
        else if(mode.starts_with("export_"))exports(mode.substr(7),dir);
        else throw std::runtime_error("Unknown mode");
        std::cout<<"PASS loop_export_follow."<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){fontRealtime=false;std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
