#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/midi/MidiFile.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <tuple>
using namespace opendaw;
using namespace opendaw::model;
using namespace opendaw::control;
namespace
{
using Bytes=std::vector<std::uint8_t>;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::string utf8(const char8_t* s){return reinterpret_cast<const char*>(s);}
void be(Bytes& b,unsigned v,int n){for(int i=n-1;i>=0;--i)b.push_back(static_cast<std::uint8_t>(v>>(8*i)));}
void vlq(Bytes& b,unsigned v){Bytes t{static_cast<std::uint8_t>(v&127)};while((v>>=7))t.push_back(static_cast<std::uint8_t>((v&127)|128));b.insert(b.end(),t.rbegin(),t.rend());}
void event(Bytes& b,unsigned delta,std::initializer_list<std::uint8_t> bytes){vlq(b,delta);b.insert(b.end(),bytes);}
void title(Bytes& b,const std::string& text){event(b,0,{0xff,3});vlq(b,static_cast<unsigned>(text.size()));b.insert(b.end(),text.begin(),text.end());}
void smf(const std::filesystem::path& p,unsigned format,unsigned ppq,const std::vector<Bytes>& tracks)
{
    Bytes b{'M','T','h','d'};be(b,6,4);be(b,format,2);be(b,static_cast<unsigned>(tracks.size()),2);be(b,ppq,2);
    for(const auto& t:tracks){b.insert(b.end(),{'M','T','r','k'});be(b,static_cast<unsigned>(t.size()),4);b.insert(b.end(),t.begin(),t.end());}
    std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size());check(bool(f),"Write generated QA SMF");
}
const std::array<std::string,5> names{utf8(u8"Flügel – Rückgängig"),utf8(u8"Bässe"),utf8(u8"Streicher"),utf8(u8"Gitarré"),utf8(u8"Schlagzeug 鼓 🥁")};
Bytes music(const std::string& name,int channel,unsigned ppq)
{
    const auto c=static_cast<std::uint8_t>(channel-1);Bytes b;title(b,name);
    event(b,0,{static_cast<std::uint8_t>(0xb0|c),0,1});event(b,0,{static_cast<std::uint8_t>(0xb0|c),32,2});
    event(b,0,{static_cast<std::uint8_t>(0xc0|c),24});event(b,0,{static_cast<std::uint8_t>(0xb0|c),1,70});event(b,0,{static_cast<std::uint8_t>(0xb0|c),64,127});
    event(b,0,{static_cast<std::uint8_t>(0xe0|c),1,65});event(b,0,{static_cast<std::uint8_t>(0xd0|c),50});event(b,0,{static_cast<std::uint8_t>(0xa0|c),60,60});
    event(b,ppq/2,{static_cast<std::uint8_t>(0x90|c),60,101});event(b,0,{static_cast<std::uint8_t>(0x90|c),64,99});
    event(b,ppq/2,{static_cast<std::uint8_t>(0x80|c),60,33});event(b,0,{static_cast<std::uint8_t>(0x90|c),64,0});
    event(b,0,{static_cast<std::uint8_t>(0xb0|c),64,0});event(b,ppq/2,{0xff,0x2f,0});return b;
}
void song(const std::filesystem::path& p,unsigned ppq=480)
{
    Bytes conductor;title(conductor,"Conductor");event(conductor,0,{0xff,0x51,3,0x09,0x27,0xc0}); // 100 BPM
    event(conductor,0,{0xff,0x58,4,4,2,24,8});event(conductor,ppq,{0xff,0x51,3,0x0b,0x71,0xb0}); // 80 BPM
    event(conductor,0,{0xff,0x58,4,3,2,24,8});event(conductor,ppq,{0xff,0x2f,0});
    std::vector<Bytes> tracks{conductor,{0,0xff,0x2f,0}};
    for(int i=0;i<5;++i)tracks.push_back(music(names[i],i==4?10:i+1,ppq));
    smf(p,1,ppq,tracks);
}
ProjectState read(const std::filesystem::path& p)
{auto r=midi::readSmf(p,midi::TrackLayout::song);check(r.report.ok(),r.report.message.c_str());return std::move(r.project);}
ProjectState current(CommandService& api)
{ProjectSaveSnapshot s;check(api.prepareProjectSave(s).ok(),"Snapshot");return *s.project;}
void format0(const std::filesystem::path& dir)
{
    for(unsigned ppq:{96,480,960})
    {
        Bytes b;title(b,utf8(u8"Kanalstück"));
        for(int c:{0,1,9}){event(b,0,{static_cast<std::uint8_t>(0xc0|c),5});event(b,0,{static_cast<std::uint8_t>(0xb0|c),1,80});}
        event(b,ppq/2,{0x90,60,100});event(b,0,{0x90,64,100});event(b,0,{0x91,48,90});event(b,0,{0x99,36,110});
        event(b,ppq/2,{0x80,60,10});event(b,0,{0x80,64,20});event(b,0,{0x81,48,0});event(b,0,{0x89,36,0});event(b,ppq,{0xff,0x2f,0});
        const auto path=dir/"channels.midi";smf(path,0,ppq,{b});const auto p=read(path);
        check(p.tracks.size()==3 && noteCount(p)==4,"Type0 creates three occupied-channel tracks, no voice guessing");
        for(int i=0;i<3;++i){const auto ch=i==2?10:i+1;const auto& clip=p.tracks[i].clips[0];check(clip.notes[0].channel==ch && clip.notes[0].startTick==480 && clip.notes[0].lengthTicks==480,"Channels and absolute PPQ positions");check(p.tracks[i].instrument.kind==InstrumentKind::sine,"No automatic instrument assignment");}
        check(p.tracks[0].clips[0].notes.size()==2 && p.tracks[2].name.find("Drums")!=std::string::npos,"Same-channel chord stays together; drums identifiable");
        check(midi::readSmf(path).project.tracks.size()==1,"Legacy lossless file-track API preserved");
    }
}
void format1(const std::filesystem::path& dir)
{
    const auto path=dir/"five.mid";song(path);const auto p=read(path);
    check(p.tracks.size()==5 && noteCount(p)==10 && clipCount(p)==5,"Five musical lanes, no empty conductor or empty file lane");
    for(int i=0;i<5;++i)check(p.tracks[i].name==names[i] && p.tracks[i].clips[0].name==names[i],"UTF-8 file-track names preserved");
    auto same=music("Same channel",1,480);smf(path,1,480,{same,same});check(read(path).tracks.size()==2,"Type1 same-channel tracks stay separate");
}
void maps(const std::filesystem::path& dir)
{
    const auto path=dir/"maps.mid";song(path,240);const auto p=read(path);
    check(p.tempoBpm==100 && p.tempoMap==std::vector<ProjectState::TempoPoint>{{0,600000},{960,750000}},"Full tempo map, no reduction to120");
    check(p.meterMap.size()==2 && p.meterMap[1].tick==960 && p.meterMap[1].meter==TimeSignature{3,4},"Meter changes preserved");
    check(std::abs(tickToSeconds(p,1920)-1.35)<1e-9 && std::abs(secondsToTick(p,1.35)-1920)<1e-9,"Piecewise tempo timing and inverse");
    check(p.tracks[0].clips[0].endOfTrackTick==1920,"Conductor song duration retained");
}
void events(const std::filesystem::path& dir)
{
    const auto path=dir/"events.mid";song(path);auto imported=midi::readSmf(path,midi::TrackLayout::song);const auto& p=imported.project;
    check(imported.report.ok() && imported.report.programs.size()==5,"Instrument hints for each lane");
    for(const auto& t:p.tracks)
    {
        const auto& c=t.clips[0];check(c.notes[0].velocity==101 && c.notes[0].releaseVelocity==33 && c.notes[1].zeroVelocityOff,"Velocity, NoteOff and zero-velocity encoding");
        auto has=[&](MidiEventKind k,int n,int v){return std::any_of(c.events.begin(),c.events.end(),[&](const auto& e){return e.kind==k && e.number==n && e.value==v;});};
        check(has(MidiEventKind::cc,0,1)&&has(MidiEventKind::cc,32,2)&&has(MidiEventKind::cc,1,70)&&has(MidiEventKind::cc,64,127)&&has(MidiEventKind::pitchBend,0,8321)&&has(MidiEventKind::programChange,0,24)&&has(MidiEventKind::channelPressure,0,50)&&has(MidiEventKind::polyPressure,60,60),"All supported musical channel events retained");
    }
    check(imported.report.programs[0].bankMsb==1 && imported.report.programs[0].bankLsb==2 && imported.report.programs.back().channel==10,"Bank/program hints and drum channel");
}
void undo(const std::filesystem::path& dir)
{
    const auto path=dir/"import.mid";song(path);auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio);
    const auto id=api.execute(AddTrack{TrackKind::midi,"Existing"}).id;api.execute(AddMidiClip{id,{2,1,0},3840});api.execute(SetTempoMap{{{0,400000}}});
    const auto before=current(api);const auto revision=api.snapshot().revision;
    check(api.execute(ImportMidiFile{path}).ok() && api.snapshot().revision==revision+1,"Whole import one transaction");const auto after=current(api);
    check(after.tracks.size()==6 && after.tracks[0]==before.tracks[0] && after.plugins.empty() && after.soundFonts.empty(),"Existing track intact, no VST or font loaded");
    check(api.execute(Undo{}).ok() && current(api).tracks==before.tracks && current(api).tempoMap==before.tempoMap,"Single Undo restores existing song and maps");
    check(api.execute(Redo{}).ok() && current(api).tracks==after.tracks && current(api).tempoMap==after.tempoMap,"Single Redo restores every imported lane");
    api.execute(Undo{});check(api.execute(ImportMidiFile{path,false,3840,false}).ok(),"Keep project tempo and offset");const auto kept=current(api);
    check(kept.tempoMap==before.tempoMap && kept.tracks[1].clips[0].position==MusicalPosition{2,1,0},"Explicit keep-map choice and correct offset");
}
void unicode(const std::filesystem::path& dir)
{
    const auto folder=dir/std::filesystem::path(u8"Änderungen 日本 🎵");std::filesystem::create_directories(folder);
    const auto path=folder/std::filesystem::path(u8"Öffnen – Grüße.midi");song(path);auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio);
    check(api.execute(ImportMidiFile{path}).ok(),"Import Unicode filename and parent path");const auto p=current(api);
    const auto saved=folder/std::filesystem::path(u8"Rückgängig – Löschen.opendaw");check(api.execute(SaveProject{saved}).ok(),"Unicode project filename");
    ProjectState loaded;check(readProjectFile(saved,loaded).ok() && loaded.tracks==p.tracks,"Project UTF-8 names, notes and controller roundtrip");
    check(validName(utf8(u8"Schließen Lautstärke Aufnahme Änderungen ß € 日本 🎹")),"Unicode scalar validation accepts multilingual text");
    check(!validName("\xc0\xaf") && !validName("\xed\xa0\x80") && !validName("\xf4\x90\x80\x80"),"Reject overlong, surrogate and out-of-range UTF-8");
    const auto exportPath=folder/std::filesystem::path(u8"Spuren – Öffnen.mid");check(midi::writeSmf(exportPath,loaded).ok() && read(exportPath).tracks[4].name==names[4],"Unicode MIDI track and filename export/import");
}
struct Capture:engine::MidiSink
{
    struct Message{int status{},first{},second{};ObjectId track{};};std::array<Message,4096> data{};std::size_t count{};
    void processMidi(const engine::MidiOutput& m) noexcept override{if(count<data.size() && !m.data.empty())data[count++]={m.status,m.data[0],m.data.size()>1?m.data[1]:0,m.trackId};}
    bool has(int status,int first,ObjectId track)const{return std::any_of(data.begin(),data.begin()+count,[&](auto m){return m.status==status && m.first==first && m.track==track;});}
};
void playback(const std::filesystem::path& dir)
{
    const auto path=dir/"play.mid";song(path);Capture sink;auto audio=std::make_unique<engine::AudioEngine>();audio->setMidiSink(&sink);check(audio->prepare(48000),"Prepare existing engine");CommandService api(*audio);
    check(api.execute(ImportMidiFile{path}).ok(),"Playback import");const auto tracks=api.tracks().items;
    check(api.execute(SetTrackMidiTranspose{tracks[0].id,12}).ok(),"Imported track transpose");
    check(api.execute(SetTrackMixerParameter{tracks[1].id,MixerParameter::mute,1}).ok(),"Imported track mute");
    check(audio->waitForGraph(api.snapshot().revision),"Import graph built");std::array<float,256> l{},r{};audio->render(l.data(),r.data(),0);api.execute(Play{});
    for(int i=0;i<190;++i)audio->render(l.data(),r.data(),256);
    check(sink.has(0x90,72,tracks[0].id) && sink.has(0x80,72,tracks[0].id),"Imported notes scheduled and transposed once");
    check(!sink.has(0x91,60,tracks[1].id) && sink.has(0x99,36+24,tracks[4].id),"Muted lane silent, drum channel preserved");
    check(sink.has(0xb0,1,tracks[0].id) && sink.has(0xc0,24,tracks[0].id),"Imported CC/program delivered by existing scheduler");api.execute(Stop{});
}
void invalid(const std::filesystem::path& dir)
{
    const auto path=dir/"bad.mid";auto audio=std::make_unique<engine::AudioEngine>();CommandService api(*audio);api.execute(AddTrack{TrackKind::midi,"Keep"});const auto before=current(api);const auto rev=api.snapshot().revision;
    for(const auto& bytes:std::vector<Bytes>{{0,0x90,60},{0,0x90,60,100},{0,0xff,0x51,3,0,0,0,0,0xff,0x2f,0}})
    {smf(path,0,480,{bytes});check(!api.execute(ImportMidiFile{path}).ok() && api.snapshot().revision==rev && current(api).tracks==before.tracks,"Malformed import is atomic and leaves project unchanged");}
    for(auto [format,ppq]:{std::pair{2u,480u},std::pair{0u,0xe728u}})
    {smf(path,format,ppq,{{0,0xff,0x2f,0}});check(api.execute(ImportMidiFile{path}).error==Error::unsupportedMidiFile && !api.midiFileReport().message.empty(),"Format2 and SMPTE rejected with explicit diagnostics");}
    Bytes legacy=music("Legacy",1,480);legacy[4]=0xff;smf(path,1,480,{legacy});const auto r=midi::readSmf(path,midi::TrackLayout::song);
    check(r.report.ok() && r.project.tracks[0].name=="MIDI 1" && !r.report.warnings.empty(),"Invalid text uses a diagnostic fallback without rewriting original SMF");
}
void roundtrip(const std::filesystem::path& dir)
{
    const auto path=dir/"source.mid";song(path);const auto p=read(path);
    for(unsigned ppq:{240,480,960,1920})
    {
        const auto out=dir/("round-"+std::to_string(ppq)+".mid");check(midi::writeSmf(out,p,1,ppq).ok(),"Type1 export");const auto back=read(out);
        check(back.tracks.size()==5 && back.tempoMap==p.tempoMap && back.meterMap==p.meterMap,"Roundtrip track mapping and full maps");
        for(int i=0;i<5;++i)
        {
            const auto& a=p.tracks[i].clips[0];const auto& b=back.tracks[i].clips[0];check(back.tracks[i].name==p.tracks[i].name && a.notes.size()==b.notes.size(),"Track names and chord size");
            for(std::size_t n=0;n<a.notes.size();++n)check(static_cast<const NoteData&>(a.notes[n])==static_cast<const NoteData&>(b.notes[n]) && a.notes[n].releaseVelocity==b.notes[n].releaseVelocity,"Note/channel/position/velocity roundtrip");
            check(a.events.size()==b.events.size(),"All channel and meta events survive");
            for(std::size_t n=0;n<a.events.size();++n){auto x=static_cast<MidiEventData>(a.events[n]),y=static_cast<MidiEventData>(b.events[n]);x.order=y.order=0;check(x==y,"Controller and metadata payload roundtrip");}
        }
    }
}
}
int main(int argc,char** argv)
{
    try{check(argc==3,"Group and output directory required");const auto dir=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(dir);const std::string mode=argv[1];
        if(mode=="format0")format0(dir);else if(mode=="format1")format1(dir);else if(mode=="maps")maps(dir);else if(mode=="events")events(dir);else if(mode=="undo")undo(dir);else if(mode=="unicode")unicode(dir);else if(mode=="playback")playback(dir);else if(mode=="invalid")invalid(dir);else if(mode=="roundtrip")roundtrip(dir);else throw std::runtime_error("Unknown group");
        std::cout<<mode<<": passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
