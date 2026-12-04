#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include "SoundFontFixtures.h"
#include "SoundFontAllocationAudit.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <map>
#include <thread>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#endif
using namespace opendaw;
using Clock=std::chrono::steady_clock;
namespace
{
void check(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
unsigned get(const sfFixtures::Data& b,std::size_t p,int n=2){unsigned v=0;for(int i=0;i<n;++i)v|=unsigned(b.at(p+i))<<(8*i);return v;}
void put(sfFixtures::Data& b,std::size_t p,unsigned v,int n=2){for(int i=0;i<n;++i)b.at(p+i)=std::uint8_t(v>>(8*i));}
std::size_t table(const sfFixtures::Data& b,const std::string& name)
{
    auto i=std::search(b.begin(),b.end(),name.begin(),name.end());check(i!=b.end(),"Fixture table "+name);return std::size_t(i-b.begin())+8;
}
sfFixtures::Data replaceChunks(const sfFixtures::Data& b,std::size_t begin,std::size_t end,const std::map<std::string,sfFixtures::Data>& replacements)
{
    sfFixtures::Data result;
    for(auto p=begin;p<end;)
    {
        const std::string name(b.begin()+p,b.begin()+p+4);auto n=get(b,p+4,4);sfFixtures::Data body(b.begin()+p+8,b.begin()+p+8+n);
        if(name=="LIST")
        {
            const std::string type(body.begin(),body.begin()+4);auto children=replaceChunks(body,4,body.size(),replacements);body.resize(4);sfFixtures::append(body,children);
        }
        else if(auto i=replacements.find(name);i!=replacements.end())body=i->second;
        sfFixtures::append(result,sfFixtures::chunk(name,body));p+=8+n+(n&1);
    }
    return result;
}
sfFixtures::Data replace(const sfFixtures::Data& b,const std::map<std::string,sfFixtures::Data>& replacements)
{
    sfFixtures::Data body;sfFixtures::text(body,"sfbk",4);sfFixtures::append(body,replaceChunks(b,12,b.size(),replacements));return sfFixtures::chunk("RIFF",body);
}
sfFixtures::Data firstZones(sfFixtures::Data b,const std::vector<std::vector<std::pair<int,int>>>& zones)
{
    auto ig=table(b,"igen"),ib=table(b,"ibag"),ins=table(b,"inst");const auto oldEnd=get(b,ib+4);sfFixtures::Data gen,bags;
    for(const auto& zone:zones){sfFixtures::number(bags,unsigned(gen.size()/4),2);sfFixtures::number(bags,0,2);for(auto [op,v]:zone){sfFixtures::number(gen,op,2);sfFixtures::number(gen,std::uint16_t(v),2);}}
    const auto delta=int(gen.size()/4)-int(oldEnd);
    gen.insert(gen.end(),b.begin()+ig+oldEnd*4,b.begin()+ig+get(b,ig-4,4));
    for(std::size_t p=ib+4;p<ib+get(b,ib-4,4);p+=4){sfFixtures::number(bags,get(b,p)+delta,2);sfFixtures::number(bags,get(b,p+2),2);}
    sfFixtures::Data inst(b.begin()+ins,b.begin()+ins+get(b,ins-4,4));
    for(std::size_t p=22;p<inst.size();p+=22)put(inst,p+20,get(inst,p+20)+unsigned(zones.size()-1));
    return replace(b,{{"igen",gen},{"ibag",bags},{"inst",inst}});
}
double energy(const std::vector<float>& pcm){double e=0;for(auto x:pcm){check(std::isfinite(x),"Finite audio");e+=double(x)*x;}return e;}
std::vector<float> render(instruments::SoundFontSynth& synth,int frames)
{
    std::vector<float> pcm;pcm.reserve(frames*2);for(int n=0;n<frames;++n){auto s=synth.render();pcm.push_back(s[0]);pcm.push_back(s[1]);}return pcm;
}
auto load(const std::filesystem::path& path){auto r=instruments::loadSoundFont(path);check(bool(r.bank),"Load: "+r.error);return r.bank;}
void generated(const std::string& mode,const std::filesystem::path& dir,const std::filesystem::path& source)
{
    auto bytes=sfFixtures::font(mode=="sf3",source);auto path=dir/(mode=="sf3"?"own-tone.sf3":"own-tone.sf2");
    if(mode=="validation")
    {
        check(instruments::isPercussionPreset({128,0,"Standard"}) && instruments::isPercussionPreset({120,0,"Standard Kit"})
            && !instruments::isPercussionPreset({120,0,"Piano"}) && !instruments::isPercussionPreset({0,114,"Steel Drums"}),"Drum banks and kit aliases retain GM melodic percussion semantics");
        for(int scenario=0;scenario<7;++scenario)
        {
            auto bad=bytes;const auto sh=table(bad,"shdr"),ig=table(bad,"igen"),ph=table(bad,"phdr");
            if(scenario==0)put(bad,sh+24,0xffffffff,4);
            if(scenario==1)put(bad,ph+24,65535);
            if(scenario==2){put(bad,ig,0);put(bad,ig+2,65535);} // signed start before PCM
            if(scenario==3){put(bad,ig,1);put(bad,ig+2,32767);} // end beyond PCM
            if(scenario==4)put(bad,sh+44,0x8001);
            if(scenario==5)put(bad,4,13,4);
            if(scenario==6)bad.resize(25);
            sfFixtures::write(path,bad);auto r=instruments::loadSoundFont(path,false);check(!r.bank && r.code==instruments::FontError::invalid,"Reject malformed case "+std::to_string(scenario));
        }
        auto global=firstZones(bytes,{{{43,60|(60<<8)}},{{54,1},{58,60},{38,-6773},{53,0}},{{43,10<<8},{53,1}}});
        const auto pg=table(global,"pgen"),pb=table(global,"pbag"),ph=table(global,"phdr");
        sfFixtures::Data gens,bags,headers(global.begin()+ph,global.begin()+ph+get(global,ph-4,4));
        sfFixtures::number(gens,43,2);sfFixtures::number(gens,60|(60<<8),2);gens.insert(gens.end(),global.begin()+pg,global.begin()+pg+get(global,pg-4,4));
        sfFixtures::number(bags,0,4);for(auto p=pb;p<pb+get(global,pb-4,4);p+=4){sfFixtures::number(bags,get(global,p)+1,2);sfFixtures::number(bags,get(global,p+2),2);}
        for(std::size_t p=38;p<headers.size();p+=38)put(headers,p+24,get(headers,p+24)+1);
        global=replace(global,{{"phdr",headers},{"pbag",bags},{"pgen",gens}});
        sfFixtures::write(path,global);auto bank=load(path);instruments::SoundFontSynth s(bank,0,0);s.sampleRate(48000);
        check(s.noteOn(1,1,10,100) && energy(render(s,4800))==0,"Inherited global key range consumes unmapped keys silently");
        check(s.noteOn(2,1,60,100) && energy(render(s,4800))>.001,"Global zone audio");
        model::ProjectState project;project.nextId=3;model::Track track;track.id=1;track.name="Restricted keys";track.instrument={model::InstrumentKind::soundFont,2,0,0};project.tracks.push_back(track);project.soundFonts.push_back({2,"Restricted bank",path.string()});
        auto audio=std::make_unique<engine::AudioEngine>();check(audio->prepare(48000) && audio->submitProject(std::make_shared<model::ProjectState>(project),1) && audio->waitForGraph(1),"Prepare restricted-key SoundFont graph");
        std::array<float,256> left{},right{};audio->render(left.data(),right.data(),256);audio->sendLiveMidi(1,0x90,10,100);audio->render(left.data(),right.data(),256);
        check(std::all_of(left.begin(),left.end(),[](float x){return x==0;}) && audio->telemetry().fontFallbackStarts==0,"Unmapped SoundFont key must not trigger sine fallback through mixer");
        return;
    }
    if(mode=="loops")
    {
        // Header loops in real banks can be irrelevant to one-shot zones or
        // repaired by local offsets. Invalid effective loops use safe one-shot playback.
        auto sh=table(bytes,"shdr");put(bytes,sh+28,2300,4);put(bytes,sh+32,100,4);
        sfFixtures::write(path,bytes);auto bank=load(path);check(!bank->warnings.empty(),"Broken loop warning");instruments::SoundFontSynth s(bank,0,0);s.sampleRate(48000);check(s.noteOn(1,1,60,100),"Safe one-shot starts");check(energy(render(s,4800))>.001 && energy(render(s,4800))==0,"Broken loop cannot read adjacent sample");
        bytes=sfFixtures::font(false,source);auto stereo=firstZones(bytes,{{{17,-500},{54,1},{58,60},{53,0}},{{17,500},{54,1},{58,60},{53,1}}});
        sh=table(stereo,"shdr");put(stereo,sh+42,1);put(stereo,sh+44,4);put(stereo,sh+46+42,0);put(stereo,sh+46+44,2);sfFixtures::write(path,stereo);
        bank=instruments::loadSoundFont(path,false).bank;check(bool(bank),"Stereo linked samples");instruments::SoundFontSynth pair(bank,0,0);pair.sampleRate(48000);pair.noteOn(1,1,60,100);auto pcm=render(pair,12000);double diff=0,left=0,right=0;for(std::size_t p=0;p<pcm.size();p+=2){left+=pcm[p]*pcm[p];right+=pcm[p+1]*pcm[p+1];diff+=std::abs(pcm[p]-pcm[p+1]);}check(left>.001 && right>.001 && diff>1,"Stereo links retain two distinct panned sample zones");return;
    }
    sfFixtures::write(path,bytes);auto bank=load(path);
    if(mode=="realtime")
    {
        instruments::SoundFontSynth synth(bank,0,0);synth.sampleRate(48000);double sum=0;
        fontRealtime=true;
        for(int n=0;n<160;++n)
        {
            synth.noteOn(n+1,1,48+n%24,100);synth.midi(model::MidiEventKind::cc,1,64,127);
            synth.noteOff(n+1);synth.midi(model::MidiEventKind::pitchBend,1,0,8192+n);
            for(int frame=0;frame<64;++frame){auto pcm=synth.render();sum+=std::abs(pcm[0]);}
        }
        synth.midi(model::MidiEventKind::cc,1,64,0);synth.releaseAll();for(int frame=0;frame<48000;++frame)synth.render();synth.silence();
        fontRealtime=false;check(sum>1 && fontAllocations==0 && fontFrees==0,"SoundFont voices/controllers/stealing render without heap operations");return;
    }
    if(mode=="sf3")
    {
        check(bank->presets.size()==130,"SF3 enumerates decoded presets");instruments::SoundFontSynth s(bank,0,0);s.sampleRate(48000);s.noteOn(1,1,60,100);check(energy(render(s,240000))>1,"SF3 loops beyond compressed sample end");s.noteOff(1);render(s,48000);check(energy(render(s,4800))==0,"SF3 release ends");
        auto pos=table(bytes,"shdr");put(bytes,pos+24,0xffffffff,4);sfFixtures::write(path,bytes);check(!instruments::loadSoundFont(path,false).bank,"SF3 compressed byte boundary validation");return;
    }
    if(mode=="lifecycle")
    {
        std::weak_ptr<instruments::SoundFontBank> weak=bank;check(load(path)==bank,"Weak cache shares live decoded samples");bank.reset();check(weak.expired(),"Weak cache releases samples");
        for(int i=0;i<4;++i){bank=load(path);weak=bank;bank.reset();check(weak.expired(),"Repeated load/unload releases bank");}
        // Fonts allocated on distinct worker threads must have distinct budget generations.
        std::shared_ptr<instruments::SoundFontBank> a,b;
        std::thread t([&]{a=instruments::loadSoundFont(path,false).bank;});t.join();std::thread u([&]{b=instruments::loadSoundFont(path,false).bank;a.reset();});u.join();check(bool(b),"Cross-thread bank release");return;
    }
    instruments::SoundFontSynth s(bank,0,0);s.sampleRate(48000);using K=model::MidiEventKind;
    check(!s.noteOn(1,1,-1,100) && !s.noteOn(1,1,60,0),"Reject invalid note data");
    s.noteOn(1,1,60,40);auto quiet=render(s,2400);s.silence();s.noteOn(2,1,60,120);auto loud=render(s,2400);check(energy(loud)>energy(quiet)*2,"Velocity controls amplitude");
    s.midi(K::cc,1,64,127);s.noteOff(2);check(energy(render(s,12000))>.001,"Sustain holds note");s.midi(K::cc,1,64,0);render(s,24000);check(energy(render(s,2400))==0,"Pedal release ends note");
    s.silence();s.noteOn(3,1,60,100);auto normal=render(s,4800);s.silence();s.noteOn(4,1,60,100);s.midi(K::pitchBend,1,0,16383);auto bent=render(s,4800);check(normal!=bent && energy(bent)>.001,"Pitch bend changes audio");
    s.silence();s.defaults();s.midi(K::cc,1,0,0);s.midi(K::cc,1,32,1);s.midi(K::programChange,1,0,5);check(s.bank(1)==1 && s.program(1)==5,"CC0/CC32 and program select exact preset");s.noteOn(5,1,60,100);check(render(s,4800)!=normal,"Preset switch changes audio");
    s.midi(K::cc,1,0,1);s.midi(K::cc,1,32,0);s.midi(K::programChange,1,0,0);check(s.bank(1)==128,"Bank MSB participates in 14-bit bank");
    s.select(1,127,127);check(s.bank(1)==-1 && !s.noteOn(6,1,60,100),"Missing program cannot play previous preset");s.select(1,0,0);
    check(s.bank(10)==128 && s.noteOn(7,10,36,100),"MIDI channel 10 uses drum bank");
    s.silence();for(int n=0;n<160;++n)check(s.noteOn(100+n,1,48+n%24,100),"Bounded polyphony and stealing");check(energy(render(s,4800))>.001,"Polyphonic audio");
}
void realBank(const std::filesystem::path& path,const std::filesystem::path& dir)
{
    const auto begin=Clock::now();auto bank=load(path);const auto loadMs=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
    std::cout<<"file="<<path.filename().string()<<" load_ms="<<loadMs<<" decoded_bytes="<<bank->bytes<<" presets="<<bank->presets.size()<<'\n';
    std::map<int,int> banks;for(auto& p:bank->presets)++banks[p.bank];for(auto [b,n]:banks)std::cout<<"bank="<<b<<" presets="<<n<<'\n';for(auto& w:bank->warnings)std::cout<<"warning="<<w<<'\n';
    std::ofstream catalog(dir/"presets.tsv");catalog<<"bank\tprogram\tname\tpeak\n";
    instruments::SoundFontSynth s(bank,0,0);s.sampleRate(48000);std::size_t audible=0;model::ObjectId id=1;
    for(const auto& p:bank->presets)
    {
        s.silence();s.select(1,p.bank,p.program);check(s.bank(1)==p.bank && s.program(1)==p.program,"Exact preset selection");double peak=0;
        for(int pitch:p.bank==128?std::vector<int>{36,38,42,49,60,72}:std::vector<int>{36,60,84})
        {
            s.noteOn(id++,1,pitch,100);auto pcm=render(s,4800);energy(pcm);for(auto x:pcm)peak=std::max(peak,double(std::abs(x)));s.silence();
        }
        if(peak<=1e-6)
        {
            // Some real presets deliberately expose only a single unusual key
            // (DSoundFont Church Org.3: key 3). Probe actual zones before calling
            // such a catalog entry silent or blaming the decoder.
            for(int pitch=0;pitch<128 && peak<=1e-6;++pitch)
            {
                s.silence();if(!s.noteOn(id++,1,pitch,100))continue;
                auto pcm=render(s,4800);energy(pcm);for(auto x:pcm)peak=std::max(peak,double(std::abs(x)));
                if(peak>1e-6)std::cout<<"extended_probe="<<p.bank<<":"<<p.program<<" key="<<pitch<<" peak="<<peak<<'\n';
            }
        }
        catalog<<p.bank<<'\t'<<p.program<<'\t'<<p.name<<'\t'<<peak<<'\n';if(peak>1e-6)++audible;else std::cout<<"silent_probe="<<p.bank<<":"<<p.program<<" "<<p.name<<'\n';
    }
    std::cout<<"audible_presets="<<audible<<"/"<<bank->presets.size()<<'\n';check(audible==bank->presets.size(),"A catalog preset produced no PCM in the extended key probe; inspect presets.tsv");
    s.silence();s.defaults();s.noteOn(id++,1,60,40);auto quiet=render(s,4800);s.silence();s.noteOn(id++,1,60,120);auto loud=render(s,4800);check(energy(loud)>energy(quiet),"Real piano velocity");
    s.silence();s.defaults();s.noteOn(id++,1,60,100);auto plain=render(s,4800);s.silence();s.noteOn(id++,1,60,100);s.midi(model::MidiEventKind::pitchBend,1,0,16383);check(render(s,4800)!=plain,"Real piano bend");
    s.silence();s.defaults();s.noteOn(id++,1,60,100);s.noteOn(id++,1,64,100);s.noteOn(id++,1,67,100);check(energy(render(s,4800))>.001,"Real bank chord");s.silence();
    check(s.bank(10)==128 && s.noteOn(id++,10,36,100),"Real GM drum starts");check(energy(render(s,4800))>.001,"Real GM drum audio");s.silence();
    s.select(1,0,48);const auto held=id++;s.noteOn(held,1,60,100);s.midi(model::MidiEventKind::cc,1,64,127);s.noteOff(held);render(s,48000);check(energy(render(s,4800))>.00001,"Real sustain after note off");s.midi(model::MidiEventKind::cc,1,64,0);render(s,480000);check(energy(render(s,4800))<1e-8,"Real note release finishes");
    auto audio=std::make_unique<engine::AudioEngine>();control::CommandService api(*audio);check(audio->prepare(48000),"Prepare real graph");
    const auto track=api.execute(control::AddTrack{model::TrackKind::midi,"SoundFont QA"}).id;
    const auto font=api.execute(control::SessionTransaction{{control::LoadSoundFont{path,"Read-only bank"}}}).id;check(font!=0,"Register real bank");
    check(api.execute(control::SessionTransaction{{control::AssignInstrument{track,{model::InstrumentKind::soundFont,font,0,0}}}}).ok(),"Assign real piano");check(audio->waitForGraph(api.snapshot().revision,std::chrono::seconds(30)),"Real graph ready");
    std::array<float,256> l{},r{};audio->render(l.data(),r.data(),256);check(audio->beginMidiCapture(track,1),"Capture physical-source MIDI queue");
    check(audio->sendLiveMidi(track,0x90,60,100,1),"Live input note");double peak=0,maxMs=0;
    for(int block=0;block<64;++block){const auto t=Clock::now();fontRealtime=true;audio->render(l.data(),r.data(),256);fontRealtime=false;maxMs=std::max(maxMs,std::chrono::duration<double,std::milli>(Clock::now()-t).count());for(auto x:l){check(std::isfinite(x),"Real mixer PCM finite");peak=std::max(peak,double(std::abs(x)));}}
    check(fontAllocations==0 && fontFrees==0,"Real-bank audio callback has no heap operations");
    check(peak>1e-6 && audio->telemetry().fontFallbackStarts==0,"Actual live SoundFont mixer output without sine fallback");
    for(auto message:std::array<std::array<std::uint8_t,3>,7>{{{0xb0,64,127},{0xe0,127,127},{0xb0,0,0},{0xb0,32,0},{0xc0,1,0},{0x80,60,0},{0xb0,64,0}}}){check(audio->sendLiveMidi(track,message[0],message[1],message[2],1),"Live controller ingress");audio->render(l.data(),r.data(),256);}
    std::array<engine::MidiInputRecord,32> records{};check(audio->drainMidiCapture(records)>=8,"Raw MIDI recording includes notes/controllers/program/bank");audio->endMidiCapture();audio->panicLiveMidi();audio->render(l.data(),r.data(),256);
    api.setMidiInputRoute(track,true);
    check(api.execute(control::SetTrackMidiTranspose{track,12}).ok() && audio->waitForGraph(api.snapshot().revision),"Prepare transposed SoundFont recording");
    audio->render(l.data(),r.data(),0); // Adopt the prepared revision before checking recording readiness.
    const auto armed=api.execute(control::SetRecordArm{track,1});check(armed.ok(),"Arm SoundFont recording: "+std::string(control::errorMessage(armed.error)));
    const auto started=api.execute(control::Record{});check(started.ok(),"Start SoundFont recording: "+std::string(control::errorMessage(started.error)));
    check(api.sendLiveMidi(track,0x90,48,100,1),"Record raw pitch before track transpose");
    for(int block=0;block<8;++block)audio->render(l.data(),r.data(),256);
    check(api.sendLiveMidi(track,0xb0,64,127,1) && api.sendLiveMidi(track,0x80,48,0,1),"Record pedal and note off");audio->render(l.data(),r.data(),256);
    check(api.sendLiveMidi(track,0xb0,64,0,1),"Record pedal up");audio->render(l.data(),r.data(),256);
    const auto recorded=api.execute(control::Stop{});check(recorded.ok() && recorded.id,"Commit SoundFont MIDI clip");
    const auto notes=api.notes(recorded.id).items;check(notes.size()==1 && notes[0].pitch==48 && api.midiEvents(recorded.id).items.size()>=2,"SoundFont recording preserves raw pitch and sustain events");
    check(audio->waitForGraph(api.snapshot().revision) && api.execute(control::Seek{0}).ok() && api.execute(control::Play{}).ok(),"Replay recorded SoundFont clip");
    std::array<engine::MidiRecord,1024> playback{};(void)audio->drainMidi(playback);
    double recordedPeak=0;for(int block=0;block<16;++block){audio->render(l.data(),r.data(),256);for(auto x:l)recordedPeak=std::max(recordedPeak,double(std::abs(x)));}
    const auto playbackCount=audio->drainMidi(playback);check(std::any_of(playback.begin(),playback.begin()+playbackCount,[](auto& e){return e.on && e.pitch==60;}),"Track transpose applied exactly once on recorded playback");
    check(recordedPeak>1e-6 && audio->telemetry().fontFallbackStarts==0,"Recorded SoundFont clip replays through transposed track and mixer");check(api.execute(control::Stop{}).ok(),"Stop recorded playback");
    const auto project=dir/"roundtrip.opendaw";check(api.execute(control::SaveProject{project}).ok(),"Save real project");model::ProjectState restored;check(control::readProjectFile(project,restored).ok() && restored.soundFonts.size()==1 && restored.tracks[0].instrument.bank==0 && restored.tracks[0].instrument.program==0,"Real project reference roundtrip");
    check(api.execute(control::LoadProject{project}).ok() && audio->waitForGraph(api.snapshot().revision,std::chrono::seconds(30)),"Restore real project graph");audio->render(l.data(),r.data(),256);audio->sendLiveMidi(track,0x90,60,100,1);audio->render(l.data(),r.data(),256);check(audio->telemetry().fontFallbackStarts==0,"Restored project uses real bank");
    std::cout<<"mixer_peak="<<peak<<" max_256_frame_ms="<<maxMs<<" budget_ms="<<256000.0/48000<<" midi_capture=PASS project_roundtrip=PASS sustain=PASS bend=PASS drums=PASS\n";
    // A measured software deadline, independent of hardware/audio driver claims.
    check(maxMs<256000.0/48000,"Real single-piano callback deadline");
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX mem{};GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem));std::cout<<"peak_working_set="<<mem.PeakWorkingSetSize<<" private_bytes="<<mem.PrivateUsage<<'\n';
#endif
    // CommandService borrows AudioEngine through its destructor as well.
    // Keep the engine alive until the service has left this scope.
    std::cout<<"PASS real-bank\n";
}
}
int main(int argc,char** argv)
{
    try
    {
        std::cout<<std::unitbuf;
        check(argc>=4,"mode directory fixture-source, or --bank file output-directory");const std::string mode=argv[1];
        if(mode=="--bank"){const auto dir=std::filesystem::u8path(argv[3]);std::filesystem::create_directories(dir);realBank(std::filesystem::u8path(argv[2]),dir);}
        else if(mode=="--reload")
        {
            const auto path=std::filesystem::u8path(argv[2]);
#ifdef _WIN32
            PROCESS_MEMORY_COUNTERS_EX baseline{};GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&baseline),sizeof(baseline));
#endif
            for(int n=0;n<3;++n)
            {
                auto bank=load(path);std::weak_ptr<instruments::SoundFontBank> weak=bank;bank.reset();check(weak.expired(),"Real decoded bank released on unload");
#ifdef _WIN32
                PROCESS_MEMORY_COUNTERS_EX memory{};GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory));
                std::cout<<"reload_cycle="<<n+1<<" private_after_unload="<<memory.PrivateUsage<<" baseline_private="<<baseline.PrivateUsage<<'\n';
                check(memory.PrivateUsage<=baseline.PrivateUsage+64ull*1024*1024,"Large decoded samples are not retained after unload");
#endif
            }
        }
#ifdef _WIN32
        else if(mode=="--memory-limit")
        {
            const auto job=CreateJobObjectW(nullptr,nullptr);check(job!=nullptr,"Create isolated memory-test job");
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_PROCESS_MEMORY;limits.ProcessMemoryLimit=384ull*1024*1024;
            check(SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits)) && AssignProcessToJobObject(job,GetCurrentProcess()),"Apply isolated 384 MiB memory limit");
            const auto result=instruments::loadSoundFont(std::filesystem::u8path(argv[2]),false);check(!result.bank && result.code==instruments::FontError::memory,"Low-memory load returns structured memory error");CloseHandle(job);
        }
#endif
        else{auto dir=std::filesystem::u8path(argv[2]);std::filesystem::create_directories(dir);generated(mode,dir,std::filesystem::u8path(argv[3]));}
        std::cout<<"PASS soundfont."<<mode<<'\n';return 0;
    }
    catch(const std::exception& e){fontRealtime=false;std::cerr<<"FAIL soundfont: "<<e.what()<<'\n';return 1;}
}
