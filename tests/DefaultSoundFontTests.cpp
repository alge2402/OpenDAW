#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/model/Diagnostics.h>
#include "SoundFontFixtures.h"
#include "SoundFontAllocationAudit.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>
#include <future>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <winioctl.h>
#endif
using namespace opendaw;using namespace control;using namespace model;using namespace instruments;
namespace
{
void check(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
std::string utf8(const std::filesystem::path& p){const auto u=p.u8string();return {u.begin(),u.end()};}
DefaultFontStatus ready(DefaultSoundFont& service)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while(std::chrono::steady_clock::now()<end){auto s=service.status();if(s.phase!=DefaultFontPhase::loading)return s;std::this_thread::sleep_for(std::chrono::milliseconds(2));}throw std::runtime_error("Default preparation timeout");
}
void await(CommandService& api)
{
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while(std::chrono::steady_clock::now()<end){auto s=api.defaultSoundFont();if(s.phase!=DefaultFontPhase::loading){check(s.phase==DefaultFontPhase::ready,s.message);return;}std::this_thread::sleep_for(std::chrono::milliseconds(2));}throw std::runtime_error("Default timeout");
}
ProjectState state(CommandService& api){ProjectSaveSnapshot s;check(api.prepareProjectSave(s).ok(),"Project snapshot");return *s.project;}
std::filesystem::path makeFont(const std::filesystem::path& dir){auto p=dir/std::filesystem::u8path("GM-\xC3\x84.sf2");sfFixtures::write(p,sfFixtures::font(false,{}));return p;}
std::filesystem::path song(const std::filesystem::path& dir,bool drums=false)
{
    ProjectState p;p.tempoMap={{0,722891},{960,750000},{1920,779220},{2880,952380},{3840,722891}};
    for(int i=0;i<3;++i)
    {
        Track t;t.id=p.nextId++;t.name="MIDI part "+std::to_string(i);MidiClip c;c.id=p.nextId++;c.name="GM";c.lengthTicks=7680;const int ch=drums && i==2?10:i+1;
        c.notes.push_back({{ch==10?36:60,0,960,100,ch},p.nextId++});c.notes.push_back({{ch==10?36:64,1920,960,90,ch},p.nextId++});
        c.notes[0].onOrder=100;c.notes[0].offOrder=101;c.notes[1].onOrder=200;c.notes[1].offOrder=201;
        auto event=[&](MidiEventKind kind,Tick tick,int n,int v){MidiEvent e;e.id=p.nextId++;e.kind=kind;e.tick=tick;e.channel=ch;e.number=n;e.value=v;e.order=static_cast<unsigned>(c.events.size());c.events.push_back(e);};
        event(MidiEventKind::cc,0,0,0);event(MidiEventKind::cc,0,32,0);event(MidiEventKind::programChange,0,0,ch==10?0:i*24);
        event(MidiEventKind::cc,100,1,100);event(MidiEventKind::cc,200,64,127);event(MidiEventKind::pitchBend,300,0,10000);event(MidiEventKind::cc,1100,64,0);
        event(MidiEventKind::programChange,1600,0,ch==10?0:5);t.clips.push_back(c);p.tracks.push_back(t);
    }
    auto path=dir/"gm-song.mid";check(midi::writeSmf(path,p,1,960).ok(),"Create synthetic GM song");return path;
}
void configure(CommandService& api,const std::filesystem::path& path){check(api.configureDefaultSoundFont({},path),"Configure default");await(api);}
void settings(const std::filesystem::path& dir)
{
    auto font=makeFont(dir);auto file=dir/"settings.txt";
    std::filesystem::remove(file); // This test owns only this QA preference.
    {DefaultSoundFont s;check(s.configure(file,font),"First configuration");check(ready(s).bank!=nullptr,"Async ready");auto changed=s.status().settings;changed.automatic=false;check(s.set(changed),"Persist disabled automatic");}
    {DefaultSoundFont s;check(s.configure(file,dir/"wrong.sf2"),"Read persisted preference");auto r=ready(s);check(r.settings.path==font && !r.settings.automatic && r.bank,"Persisted Unicode path wins first-run path");auto changed=r.settings;changed.path.clear();check(s.set(changed) && s.status().phase==DefaultFontPhase::none,"None option");}
    DefaultSoundFont s;check(s.configure(file,font) && s.status().settings.path.empty(),"Explicit None survives restart");
}
void missing(const std::filesystem::path& dir)
{
    DefaultSoundFont s;check(s.configure({},dir/"missing.sf2"),"Missing file asynchronously accepted");auto r=ready(s);check(r.phase==DefaultFontPhase::failed && !r.bank && r.message.find("neu zuordnen")!=r.message.npos,"Actionable missing file status");auto settings=r.settings;settings.path=makeFont(dir);check(s.set(settings) && ready(s).bank,"Relink missing default");
    auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio);check(api.execute(AddTrack{TrackKind::midi,"Usable without bank"}).ok(),"App/session remains usable");
}
void importing(const std::filesystem::path& dir,bool drums)
{
    auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio);configure(api,makeFont(dir));auto old=api.execute(AddTrack{TrackKind::midi,"Manual name"}).id;const auto before=state(api);
    check(api.execute(ImportMidiFile{song(dir,drums)}).ok(),"Import with default");const auto p=state(api);check(p.soundFonts.size()==1 && p.tracks.size()==4 && p.tracks[0]==before.tracks[0],"Existing track respected / one bank");
    for(int i=0;i<3;++i){const auto& t=p.tracks[i+1];check(t.instrument.kind==InstrumentKind::soundFont && t.instrument.program==(drums && i==2?0:i*24) && t.instrument.bank==(drums && i==2?128:0),"Bank/program and GM drums assigned");check(t.clips[0].events.size()>=8,"All controllers and later programs preserved");}
    check(api.midiFileReport().warnings.size()>=3 && api.midiSongInformation().find("automatisch")!=std::string::npos,"Visible assignment report");
    check(api.execute(Undo{}).ok() && state(api).tracks==before.tracks && state(api).soundFonts.empty(),"Import plus assignment one Undo");check(api.execute(Redo{}).ok() && state(api).tracks==p.tracks,"Redo exact assignments");
    auto project=dir/"gm.opendaw";check(api.execute(SaveProject{project}).ok(),"Save assignments");auto s=api.defaultSoundFont().settings;s.path.clear();check(api.setDefaultSoundFont(s),"Change global default");
    check(api.execute(LoadProject{project}).ok() && state(api).soundFonts==p.soundFonts && state(api).tracks==p.tracks,"Concrete resource survives global default change and project roundtrip");
    auto exported=dir/"export.mid";check(api.execute(ExportMidiFile{exported}).ok(),"Export assigned song");auto parsed=midi::readSmf(exported,midi::TrackLayout::song);check(parsed.report.ok() && parsed.project.tempoMap==p.tempoMap,"Export preserves maps");
    auto disabled=api.defaultSoundFont().settings;disabled.automatic=false;check(api.setDefaultSoundFont(disabled),"Disable automatic");check(api.execute(ImportMidiFile{song(dir)}).ok(),"Import disabled");auto end=state(api);check(end.tracks.back().instrument.kind==InstrumentKind::sine && end.tracks.front().id==old,"Disabled automatic and old IDs respected");
}
double render(SoundFontSynth& s,int frames){double energy=0;for(int n=0;n<frames;++n){const auto out=s.render();check(std::isfinite(out[0]) && std::isfinite(out[1]),"Finite render");energy+=double(out[0])*out[0]+double(out[1])*out[1];}return energy;}
void controllers(const std::filesystem::path& dir)
{
    auto loaded=loadSoundFont(makeFont(dir));check(bool(loaded.bank),loaded.error);SoundFontSynth a(loaded.bank,0,0),b(loaded.bank,0,48);a.sampleRate(48000);b.sampleRate(48000);
    const auto memory=fontUsage().ram;double energy=0;
    fontRealtime=true;
    {diagnostics::RealtimeScope rt;
    a.noteOn(1,1,60,100);b.noteOn(2,1,60,100);a.midi(MidiEventKind::cc,1,0,0);a.midi(MidiEventKind::cc,1,32,1);a.midi(MidiEventKind::programChange,1,0,5);
    a.midi(MidiEventKind::cc,1,1,127);a.midi(MidiEventKind::pitchBend,1,0,12000);a.midi(MidiEventKind::cc,1,64,127);a.noteOff(1);a.noteOn(3,1,60,90);
    for(int n=0;n<4800;++n){auto x=a.render(),y=b.render();energy+=x[0]*x[0]+y[0]*y[0];}}
    fontRealtime=false;
    check(a.bank(1)==1 && a.program(1)==5 && b.bank(1)==0 && b.program(1)==48,"Independent programs, bank select and later PC");check(energy>1e-5 && fontAllocations==0 && fontFrees==0 && fontUsage().ram==memory && diagnostics::realtimeViolations()==0,"Concurrent notes/controllers: bounded callback, zero allocation/free/IO");
    a.select(10,128,0);check(a.noteOn(4,10,36,100) && render(a,4800)>1e-5,"Percussion preset actual audio");
}
void sharing(const std::filesystem::path& dir)
{
    auto path=makeFont(dir);auto a=loadSoundFont(path);{SoundFontSynth warm(a.bank,0,0);}const auto used=fontUsage();auto b=std::async(std::launch::async,[&]{return loadSoundFont(path);}).get();check(a.bank==b.bank && fontUsage().samples==used.samples && fontUsage().banks==used.banks,"Concurrent cache hit shares PCM");
    std::vector<std::future<void>> jobs;
    for(int i=0;i<4;++i)jobs.push_back(std::async(std::launch::async,[bank=a.bank]{for(int n=0;n<50;++n){SoundFontSynth s(bank,0,n%128);s.sampleRate(48000);check(s.noteOn(n+1,1,60,100) && render(s,64)>0,"Concurrent private synth");}}));
    for(auto& j:jobs)j.get();check(fontUsage().ram==used.ram && fontUsage().samples==used.samples,"All clones released; only one shared bank");
}
void budgets(const std::filesystem::path& dir)
{
    const auto original=fontUsage().limits;auto path=makeFont(dir);check(setFontLimits({32*gib,32*gib,1024}),"Tiny controlled RAM budget");auto denied=loadSoundFont(path);check(!denied.bank && denied.code==FontError::memory && fontUsage().ram==0 && fontUsage().banks==0,"Preflight rejects before PCM allocation and releases ownership");check(setFontLimits(original),"Restore RAM limit");
    {auto font=loadSoundFont(path);check(bool(font.bank),font.error);auto u=fontUsage();check(!setFontLimits({u.files-1,32*gib,2*gib}) && !setFontLimits({32*gib,u.samples-1,2*gib}) && !setFontLimits({32*gib,32*gib,u.ram-1}),"Cannot lower any budget below active resources");}
    check(fontUsage().ram==0 && fontUsage().samples==0 && fontUsage().files==0 && fontUsage().banks==0,"Final owner releases all accounting");check(!setFontLimits({33*gib,32*gib,2*gib}) && !setFontLimits({32*gib,32*gib,0}),"32 GiB absolute ceiling and nonzero budgets");
}
void queued(const std::filesystem::path& dir)
{
    auto font=makeFont(dir);auto midi=song(dir);std::promise<void> entered,release;auto gate=release.get_future().share();
    auto loader=std::async(std::launch::async,[&]{return loadSoundFont(font,false,[&](auto phase){if(phase==FontLoadPhase::decoding){entered.set_value();gate.wait();}});});
    entered.get_future().wait();auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio);const auto before=api.snapshot().revision;
    const auto started=std::chrono::steady_clock::now();const bool configured=api.configureDefaultSoundFont({},font);const auto imported=api.execute(ImportMidiFile{midi});const auto revision=api.snapshot().revision;
    const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();release.set_value();auto bank=loader.get();
    check(configured && imported.error==Error::busy && revision==before && elapsed<250,"In-flight default never blocks GUI/import command or creates partial history");await(api);
    check(api.execute(ImportMidiFile{midi}).ok() && state(api).tracks.size()==3,"Retry after ready imports atomically");check(api.execute(Undo{}).ok() && state(api).tracks.empty(),"One Undo after queued preparation");
}
void bankSemantics(const std::filesystem::path& dir)
{
    auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio);configure(api,makeFont(dir));auto source=midi::readSmf(song(dir),midi::TrackLayout::song);check(source.report.ok(),"Bank fixture read");
    auto& clip=source.project.tracks[0].clips[0];clip.notes[0].startTick=96;
    MidiEvent pending;pending.id=source.project.nextId++;pending.kind=MidiEventKind::cc;pending.tick=48;pending.channel=1;pending.number=32;pending.value=1;pending.order=99;clip.events.push_back(pending);
    auto path=dir/"pending-bank.mid";check(midi::writeSmf(path,source.project).ok(),"Pending bank fixture write");check(api.execute(ImportMidiFile{path}).ok(),"Pending bank import");
    const auto p=state(api);check(p.tracks[0].instrument.bank==0 && p.tracks[0].instrument.program==0,"Bank Select alone does not commit a new preset before first note");
    SoundFontSynth synth(api.defaultSoundFont().bank,0,0);synth.midi(MidiEventKind::cc,1,32,1);check(synth.bank(1)==0,"Pending bank leaves sounding preset unchanged");synth.midi(MidiEventKind::programChange,1,0,5);check(synth.bank(1)==1 && synth.program(1)==5,"Next PC commits pending bank");
}
void library(const std::filesystem::path& dir,int count,char** paths)
{
    check(setFontLimits({32*gib,32*gib,4*gib}),"Four GiB controlled RAM for real library");std::vector<std::shared_ptr<SoundFontBank>> banks;
    std::ofstream csv(dir/"library.csv");csv<<"file_bytes,sample_bytes,bank_ram,total_ram,load_ms,presets\n";
    for(int i=0;i<count;++i)
    {
        const auto started=std::chrono::steady_clock::now();const auto path=std::filesystem::u8path(paths[i]);auto r=loadSoundFont(path);check(bool(r.bank),r.error);const auto duration=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();banks.push_back(r.bank);
        check(loadSoundFont(path).bank==r.bank,"Repeated real bank uses shared decoded PCM");
        {SoundFontSynth synth(r.bank,0,0);synth.sampleRate(48000);check(synth.noteOn(1,1,60,100) && render(synth,4800)>1e-6,"Real library preset renders");synth.select(1,0,40);check(synth.noteOn(2,1,64,100) && render(synth,4800)>1e-6,"Real library instrument switch");}
        csv<<r.bank->fileBytes<<','<<r.bank->sampleBytes<<','<<r.bank->bytes<<','<<fontUsage().ram<<','<<duration<<','<<r.bank->presets.size()<<'\n';
    }
    check(fontUsage().banks==static_cast<std::uint64_t>(count),"Simultaneous unique bank accounting");banks.clear();check(fontUsage().banks==0 && fontUsage().ram==0 && fontUsage().samples==0,"Large real PCM released after final references");check(setFontLimits({}),"Restore default limits");
}
void boundaries(const std::filesystem::path& dir)
{
    for(const auto n:{4ull,8ull,16ull,32ull}){const auto bytes=n*gib;check(fitsFontBudget(bytes-1,1,bytes) && !fitsFontBudget(bytes,1,bytes),"Exact 64-bit boundary");}
    check(!fitsFontBudget(UINT64_MAX-2,8,UINT64_MAX) && !fitsFontBudget(UINT64_MAX,1,32*gib),"Overflow-safe addition");
#ifdef _WIN32
    for(const auto n:{4ull,8ull,16ull,32ull})
    {
        auto path=dir/("sparse-"+std::to_string(n)+"GiB.sf2");auto file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);check(file!=INVALID_HANDLE_VALUE,"Own sparse QA file");DWORD returned{};check(DeviceIoControl(file,FSCTL_SET_SPARSE,nullptr,0,nullptr,0,&returned,nullptr),"Set sparse flag before extending");LARGE_INTEGER size;size.QuadPart=n*gib;check(SetFilePointerEx(file,size,nullptr,FILE_BEGIN) && SetEndOfFile(file),"Extend sparse metadata only");CloseHandle(file);
        const auto before=fontUsage();auto r=loadSoundFont(path);check(!r.bank && r.code==FontError::tooLarge && fontUsage().ram==before.ram,"Reject impossible single RIFF file without allocating sample data");std::filesystem::remove(path);
    }
    // Technically valid >1 GiB RIFF, with two small sample headers and a sparse
    // PCM chunk. A tiny RAM budget must reject it as memory, not as file size.
    auto data=sfFixtures::font(false,{});const std::string smpl="smpl";auto pos=std::search(data.begin(),data.end(),smpl.begin(),smpl.end());const auto offset=std::size_t(pos-data.begin());auto get=[&](std::size_t at){return std::uint32_t(data[at])|std::uint32_t(data[at+1])<<8|std::uint32_t(data[at+2])<<16|std::uint32_t(data[at+3])<<24;};const auto old=get(offset+4);const std::uint32_t large=1100*1024*1024;const auto delta=large-old;auto put=[&](std::size_t at,std::uint32_t value){for(int k=0;k<4;++k)data[at+k]=static_cast<std::uint8_t>(value>>(8*k));};put(4,get(4)+delta);put(offset-8,get(offset-8)+delta);put(offset+4,large);
    auto path=dir/"valid-over-1GiB.sf2";auto file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);check(file!=INVALID_HANDLE_VALUE,"Create sparse valid bank");DWORD out{};check(DeviceIoControl(file,FSCTL_SET_SPARSE,nullptr,0,nullptr,0,&out,nullptr),"Sparse valid flag");check(WriteFile(file,data.data(),static_cast<DWORD>(offset+8),&out,nullptr),"RIFF prefix");LARGE_INTEGER where;where.QuadPart=offset+8+large;check(SetFilePointerEx(file,where,nullptr,FILE_BEGIN) && WriteFile(file,data.data()+offset+8+old,static_cast<DWORD>(data.size()-offset-8-old),&out,nullptr),"Sparse body and real hydra");CloseHandle(file);
    check(setFontLimits({32*gib,32*gib,1024*1024}),"Bound sparse decode");auto r=loadSoundFont(path);check(!r.bank && r.code==FontError::memory,"Old 1 GiB restriction removed; valid large bank reaches RAM preflight");check(setFontLimits({}),"Restore limits");std::filesystem::remove(path);
#endif
}
void reference(const std::filesystem::path& dir,const std::filesystem::path& font,const std::filesystem::path& midiPath)
{
    auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio);configure(api,font);check(api.execute(ImportMidiFile{midiPath,true}).ok(),"Real song automatic import");const auto p=state(api);check(p.tracks.size()==7 && p.soundFonts.size()==1 && p.tempoMap.size()==5 && std::abs(api.musicalTempo(0)-83)<.001,"Seven tracks, five tempos, 83 BPM");
    std::ofstream csv(dir/"leiserie-audio.csv");csv<<"channel,program,peak,rms,fallbacks,sample_bytes\n";const int programs[]{49,49,46,75,9,52,80};
    for(int i=0;i<7;++i)
    {
        check(p.tracks[i].instrument.program==programs[i] && p.tracks[i].instrument.bank==0,"Real GM preset exact");
        auto isolated=p;for(int t=0;t<7;++t)isolated.tracks[t].mixer.mute=t!=i;
        auto renderEngine=std::make_unique<engine::AudioEngine>();check(renderEngine->prepare(48000) && renderEngine->submitProject(std::make_shared<ProjectState>(isolated),1) && renderEngine->waitForGraph(1,std::chrono::seconds(30)),"Offline isolated real graph");
        const auto& first=isolated.tracks[i].clips[0].notes.front();const auto tick=first.startTick+*toTicks(isolated.tracks[i].clips[0].position,isolated.timeSignature);check(renderEngine->seek(tick),"Seek first real note and chase controllers");renderEngine->setPlaying(true);
        std::array<float,256> l{},r{};double peak=0,sum=0;std::uint64_t frames=0;double maxMs=0;
        std::ofstream pcm(dir/("channel-"+std::to_string(i+2)+".f32le"),std::ios::binary);
        for(int block=0;block<375;++block)
        {
            const auto start=std::chrono::steady_clock::now();fontRealtime=true;renderEngine->render(l.data(),r.data(),256);fontRealtime=false;maxMs=std::max(maxMs,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
            for(int n=0;n<256;++n){check(std::isfinite(l[n]) && std::isfinite(r[n]),"Finite real audio");peak=std::max(peak,double(std::max(std::abs(l[n]),std::abs(r[n]))));sum+=double(l[n])*l[n]+double(r[n])*r[n];pcm.write(reinterpret_cast<const char*>(&l[n]),4);pcm.write(reinterpret_cast<const char*>(&r[n]),4);frames+=2;}
        }
        const auto telemetry=renderEngine->telemetry();check(peak>1e-6 && sum>1e-5 && telemetry.fontFallbackStarts==0 && fontAllocations==0 && fontFrees==0,"Each true FluidR3 track non-silent, no sine fallback/RT heap");csv<<i+2<<','<<programs[i]<<','<<peak<<','<<std::sqrt(sum/frames)<<','<<telemetry.fontFallbackStarts<<','<<fontUsage().samples<<'\n';std::cout<<"channel="<<i+2<<" peak="<<peak<<" rms="<<std::sqrt(sum/frames)<<" max_callback_ms="<<maxMs<<'\n';
    }
    check(fontUsage().banks==1,"All seven real tracks share one PCM bank");check(api.execute(SaveProject{dir/"leiserie.opendaw"}).ok(),"Save real reference assignments");
    // A full GM drum song uses the same real FluidR3 bank and import path.
    check(api.execute(ImportMidiFile{song(dir,true),true}).ok(),"Real-bank GM percussion song");const auto drums=state(api);check(drums.tracks[2].instrument.bank==128,"Drum instrument auto bank128");SoundFontSynth drum(api.defaultSoundFont().bank,128,0);drum.sampleRate(48000);check(drum.noteOn(1,10,36,100) && render(drum,48000)>1e-5,"Real FluidR3 drum audio");
}
}
int main(int argc,char** argv)
{
    try
    {
        check(argc>=3,"mode and output directory required");auto dir=std::filesystem::u8path(argv[2]);std::filesystem::create_directories(dir);std::string mode=argv[1];
        if(mode=="settings")settings(dir);else if(mode=="missing")missing(dir);else if(mode=="import")importing(dir,false);else if(mode=="drums")importing(dir,true);else if(mode=="controllers")controllers(dir);else if(mode=="sharing")sharing(dir);else if(mode=="budgets")budgets(dir);else if(mode=="boundaries")boundaries(dir);else if(mode=="queued")queued(dir);else if(mode=="library")library(dir,argc-3,argv+3);
        else if(mode=="banks")bankSemantics(dir);
        else if(mode=="reference"){check(argc==5,"font and MIDI required");reference(dir,std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]));}
        else throw std::runtime_error("Unknown mode");std::cout<<"PASS default_font."<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){fontRealtime=false;std::cerr<<"FAIL default_font: "<<e.what()<<'\n';return 1;}
}
