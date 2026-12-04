#include <opendaw/control/CommandService.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/midi/MidiFile.h>
#include "WaveFixtures.h"
#include <iostream>
#include <algorithm>
#include <fstream>
#include <cmath>
#include <tuple>
using namespace opendaw;
using namespace opendaw::model;
using namespace opendaw::control;
namespace
{
void check(bool v,const char* text){if(!v)throw std::runtime_error(text);}
using Bytes=std::vector<std::uint8_t>;
void be(Bytes& b,std::uint32_t v,int n){for(int i=n-1;i>=0;--i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));}
void variable(Bytes& b,std::uint32_t v){std::array<std::uint8_t,4> temp{};int n=0;temp[n++]=v&127;while((v>>=7)!=0)temp[n++]=(v&127)|128;while(n)b.push_back(temp[--n]);}
void event(Bytes& b,std::uint32_t delta,std::initializer_list<std::uint8_t> data){variable(b,delta);b.insert(b.end(),data);}
void file(const std::filesystem::path& p,unsigned format,unsigned ppq,const std::vector<Bytes>& tracks)
{
    Bytes bytes{'M','T','h','d'};be(bytes,6,4);be(bytes,format,2);be(bytes,static_cast<std::uint32_t>(tracks.size()),2);be(bytes,ppq,2);
    for(const auto& t:tracks){bytes.insert(bytes.end(),{'M','T','r','k'});be(bytes,static_cast<std::uint32_t>(t.size()),4);bytes.insert(bytes.end(),t.begin(),t.end());}
    std::ofstream out(p,std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));check(bool(out),"Write SMF fixture");
}
void fixture(const std::filesystem::path& p)
{
    Bytes map,notes;
    event(map,0,{0xff,0x51,3,0x07,0xa1,0x20});event(map,480,{0xff,0x51,3,0x0f,0x42,0x40});event(map,0,{0xff,0x58,4,3,2,36,8});event(map,480,{0xff,1,3,'A',0x80,0});event(map,0,{0xff,0x2f,0});
    event(notes,0,{0xff,3,4,'K','e','y','s'});event(notes,0,{0xb0,0,2});event(notes,0,{32,5});event(notes,0,{0xcf,5});event(notes,0,{0xdf,64});event(notes,0,{0xaf,60,77});event(notes,0,{0xef,0,96});
    event(notes,0,{0xf0,4,0x7d,1,2,0xf7});event(notes,0,{0xb0,7,100});event(notes,240,{0x90,60,100});event(notes,120,{60,80});event(notes,120,{0x80,60,33});event(notes,120,{60,0});
    event(notes,0,{0xf0,2,0x7d,3});event(notes,60,{0xf7,2,4,0xf7});event(notes,0,{0xf7,3,0xb0,123,0});event(notes,0,{0xff,0x7f,3,1,0xff,0x80});event(notes,0,{0x92,69,101});event(notes,0,{0xff,0x2f,0});file(p,1,480,{map,notes});
}
std::vector<std::tuple<Tick,int,int,Bytes>> sysex(const ProjectState& p)
{std::vector<std::tuple<Tick,int,int,Bytes>> out;for(const auto& t:p.tracks)for(const auto& c:t.clips)for(const auto& e:c.events)if(e.kind==MidiEventKind::sysEx)out.emplace_back(e.tick,e.channel,e.number,e.payload);return out;}
void files(const std::filesystem::path& dir)
{
    const auto path=dir/"source.mid";fixture(path);const auto loaded=midi::readSmf(path);
    check(loaded.report.ok() && validProject(loaded.project),"Import independent SMF type 1 fixture");const auto& p=loaded.project;
    check(p.tracks.size()==2 && p.tracks[1].name=="Keys" && p.tracks[1].clips[0].notes.size()==2,"SMF track structure and names");
    check(p.tempoMap==std::vector<ProjectState::TempoPoint>{{0,500000},{960,1000000}},"Exact microsecond tempo map");
    check(p.meterMap.size()==1 && p.meterMap[0].tick==960 && p.meterMap[0].meter==TimeSignature{3,4} && p.meterMap[0].clocks==36,"Meter change and metronome metadata");
    check(std::abs(tickToSeconds(p,1920)-1.5)<1e-10 && std::abs(secondsToTick(p,1.5)-1920)<1e-10,"Piecewise tempo integration and inverse");
    check(mappedPosition(p,960)==MusicalPosition{2,1,0} && mappedPosition(p,1920)==MusicalPosition{2,2,0} && mappedTick(p,{2,2,0})==1920 && !mappedTick(p,{1,2,0}),"Mapped bars honor meter changes and shortened preceding bars");
    const auto& notes=p.tracks[1].clips[0].notes;
    check(notes[0].startTick==480 && notes[0].lengthTicks==480 && notes[0].releaseVelocity==33 && notes[1].startTick==720 && notes[1].lengthTicks==480,"FIFO overlapping equal pitch and release velocity");
    check(loaded.report.unmatchedNotes==1 && !loaded.report.warnings.empty(),"Unmatched note and playback limits reported");
    check(std::any_of(p.tracks[1].clips[0].events.begin(),p.tracks[1].clips[0].events.end(),[](const auto& e){return e.kind==MidiEventKind::programChange && e.channel==16 && e.value==5;}),"SMF Program Change channel 16");
    check(sysex(p).size()==4 && std::get<3>(sysex(p)[3])==Bytes{0xb0,123,0},"F0, F7 continuation and escape bytes retained");
    for(unsigned format:{0,1})
    {
        const auto out=dir/("roundtrip-"+std::to_string(format)+".mid");auto report=midi::writeSmf(out,p,format,480);check(report.ok(),"Export type 0/1");const auto back=midi::readSmf(out);
        check(back.report.ok() && back.report.format==format && noteCount(back.project)==2,"Reload exported SMF");
        check(back.project.tempoMap==p.tempoMap && back.project.meterMap==p.meterMap && sysex(back.project)==sysex(p),"SMF preserves tempo, meter and SysEx fragments exactly");
        check(back.report.unmatchedNotes==1,"Unmatched raw note survives export");
        std::vector<int> cc;for(const auto& t:back.project.tracks)for(const auto& c:t.clips)for(const auto& e:c.events)if(e.kind==MidiEventKind::cc)cc.push_back(e.number);
        check(cc==std::vector<int>{0,32,7},"Bank/CC ordering preserved");
    }
    Bytes rounding;for(int i=0;i<7;++i)event(rounding,1,{0xb9,1,static_cast<std::uint8_t>(i)});event(rounding,0,{0xff,0x2f,0});file(path,0,7,{rounding});auto round=midi::readSmf(path);
    check(round.report.ok() && round.report.roundedPositions>0 && round.project.tracks[0].clips[0].events.back().tick==960 && round.project.tracks[0].clips[0].events.back().channel==10,"PPQ uses absolute rational positions, no accumulated delta drift");
    Bytes zeroEncoded;event(zeroEncoded,0,{0x9f,60,100});event(zeroEncoded,480,{60,0});event(zeroEncoded,0,{0xff,0x2f,0});file(path,0,960,{zeroEncoded});const auto zeroNote=midi::readSmf(path);
    check(zeroNote.report.ok() && zeroNote.project.tracks[0].clips[0].notes[0].zeroVelocityOff,"Velocity-zero Note-On decoded as explicit preserved Note-Off encoding");
    check(midi::writeSmf(dir/"zero-velocity.mid",zeroNote.project,0,960).ok() && midi::readSmf(dir/"zero-velocity.mid").project.tracks[0].clips[0].notes[0].zeroVelocityOff,"Velocity-zero encoding roundtrip");
    Bytes zero;event(zero,0,{0x90,60,100});event(zero,1,{0x90,60,0});event(zero,0,{0xff,0x2f,0});file(path,0,32767,{zero});auto z=midi::readSmf(path);
    check(z.report.ok() && noteCount(z.project)==0 && z.report.unmatchedNotes==2,"Collapsed notes preserved raw instead of invented note lengths");
    auto tiny=p;tiny.tracks[1].clips[0].notes[0].startTick=1;tiny.tracks[1].clips[0].notes[0].lengthTicks=1;
    {std::ofstream existing(path);existing<<"unchanged";}
    check(midi::writeSmf(path,tiny,0,1).error==midi::FileError::quantization,"Reject zero-length export caused by low PPQ");
    {std::ifstream original(path);std::string text;original>>text;check(text=="unchanged","Failed export never truncates existing target");}
    auto bad=[&](Bytes track,midi::FileError expected){file(path,0,480,{track});check(midi::readSmf(path).report.error==expected,"Malformed/unsupported SMF is explicit error");};
    bad({0,60,100},midi::FileError::invalid);
    bad({0,0x90,60,100,0,0xff,1,0,0,60,0,0,0xff,0x2f,0},midi::FileError::invalid);
    bad({0x81,0x80,0x80,0x80,0,0xff,0x2f,0},midi::FileError::invalid);
    bad({0,0xff,0x51,3,0,0,0,0,0xff,0x2f,0},midi::FileError::invalid);
    bad({0,0xf0,10,1,2},midi::FileError::invalid);
    bad({0,0xff,0x2f,0,0},midi::FileError::invalid);
    file(path,2,480,{{0,0xff,0x2f,0}});check(midi::readSmf(path).report.error==midi::FileError::unsupported,"SMF2 explicitly unsupported");
    file(path,0,0xe728,{{0,0xff,0x2f,0}});check(midi::readSmf(path).report.error==midi::FileError::unsupported,"SMPTE explicitly unsupported");
}
MidiEventData cc(Tick tick,int number,int value,int channel=1){MidiEventData e;e.tick=tick;e.number=number;e.value=value;e.channel=channel;return e;}
void commands(const std::filesystem::path& dir)
{
    engine::AudioEngine engine;CommandService api(engine);const auto track=api.execute(AddTrack{TrackKind::midi,"Events"}).id;const auto clip=api.execute(AddMidiClip{track,{1,1,0},3840}).id;
    const auto revision=api.snapshot().revision;auto invalid=cc(10,128,1);
    check(api.execute(CreateMidiEvents{clip,{cc(0,0,1),invalid}}).error==Error::invalidMidiEvent && api.midiEvents(clip).items.empty() && api.snapshot().revision==revision,"Atomic invalid Create batch");
    std::vector<MidiEventData> data{cc(0,0,1),cc(20,127,127,16)};
    MidiEventData bend;bend.kind=MidiEventKind::pitchBend;bend.tick=30;bend.value=16383;bend.channel=16;data.push_back(bend);
    MidiEventData program;program.kind=MidiEventKind::programChange;program.value=127;data.push_back(program);
    auto pressure=program;pressure.kind=MidiEventKind::channelPressure;pressure.value=80;data.push_back(pressure);
    auto poly=pressure;poly.kind=MidiEventKind::polyPressure;poly.number=127;data.push_back(poly);
    MidiEventData sx;sx.kind=MidiEventKind::sysEx;sx.channel=0;sx.number=0xf0;sx.payload={0x7d,0,127,0xf7};data.push_back(sx);
    const auto added=api.execute(CreateMidiEvents{clip,data});check(added.ok() && api.midiEvents(clip).items.size()==7,"All channel event kinds accepted");
    check(api.execute(Undo{}).ok() && api.midiEvents(clip).items.empty() && api.execute(Redo{}).ok() && api.midiEvents(clip).items.size()==7,"One Undo/Redo for controller batch");
    MidiEvent a;static_cast<MidiEventData&>(a)=data[0];a.id=added.id;a.value=100;MidiEvent b=a;b.id=99999;
    check(api.execute(UpdateMidiEvents{clip,{a,b}}).error==Error::midiEventNotFound && api.midiEvents(clip).items[0].value==1,"Atomic Update rollback");
    check(api.execute(UpdateMidiEvents{clip,{a,a}}).error==Error::duplicateMidiEventId,"Duplicate IDs rejected");
    check(api.execute(DeleteMidiEvents{clip,{a.id,99999}}).error==Error::midiEventNotFound && api.midiEvents(clip).items.size()==7,"Atomic Delete rollback");
    bend.value=16384;check(api.execute(CreateMidiEvents{clip,{bend}}).error==Error::invalidMidiEvent,"Pitch Bend upper bound");
    invalid=cc(0,1,128);check(api.execute(CreateMidiEvents{clip,{invalid}}).error==Error::invalidMidiEvent,"7-bit controller bound");
    invalid=cc(0,1,100,0);check(api.execute(CreateMidiEvents{clip,{invalid}}).error==Error::invalidMidiEvent,"Channel lower bound");
    auto atEnd=cc(3840,1,1);check(api.execute(CreateMidiEvents{clip,{atEnd}}).error==Error::invalidMidiEvent,"Event must fit inside clip");
    sx.payload.resize(maxMidiPayload+1);check(api.execute(CreateMidiEvents{clip,{sx}}).error==Error::invalidMidiEvent,"SysEx per-message bound");
    sx.payload.assign(65536,0x7d);check(api.execute(CreateMidiEvents{clip,std::vector<MidiEventData>(5,sx)}).error==Error::batchTooLarge,"Payload batch budget");
    const auto large=api.execute(CreateMidiEvents{clip,{sx}});check(large.ok(),"Bounded large SysEx");auto page=api.midiPayload(clip,large.id,0,4096);check(page.items.size()==4096 && page.nextOffset==4096,"Payload paginated independently from event summaries");
    check(api.midiPayload(clip,large.id,0,4097).result.error==Error::invalidPage && api.midiEvents(clip,0,128,0).result.error==Error::staleRevision,"Query size and revision validation");
    const auto copy=api.execute(CopyMidiClip{clip,track,{2,1,0}});check(copy.ok() && api.midiEvents(copy.id).items.size()==8 && api.midiEvents(copy.id).items[0].id!=a.id,"Clip copy assigns fresh event IDs");
    check(api.execute(ResizeMidiClip{clip,20}).error==Error::invalidLength,"Resize cannot discard controller events");
    check(api.execute(SetTempoMap{{{960,1000000},{0,500000}}}).error==Error::invalidTempoMap,"Unsorted map rejected");
    check(api.execute(SetTempoMap{{{0,500000},{960,1000000}}}).ok() && api.execute(SetMeterMap{{{0,{4,4},24,8},{960,{3,4},36,8}}}).ok(),"Tempo and meter map commands");
    check(api.execute(Undo{}).ok() && api.meterMap().items.empty() && api.execute(Redo{}).ok(),"Map Undo/Redo");
    const auto wav=dir/"one-second.wav";fixtures::wave(wav,48000,1,std::vector<float>(48000,0.1f));const auto audio=api.execute(AddTrack{TrackKind::audio,"Audio"}).id;
    AudioClip ac{0,"One second",{1,1,0},0,48000,1,48000,fixtures::utf8(wav)};check(api.execute(AttachAudioClip{audio,ac}).ok() && api.audioClips(audio).items[0].lengthTicks==1440,"Natural WAV length integrates the tempo map");
    const auto path=dir/"events-v5.opendaw";check(api.execute(SaveProject{path}).ok(),"Save format 5");ProjectState restored;check(readProjectFile(path,restored).ok() && midiEventCount(restored)==16 && restored.tempoMap.size()==2,"Format 5 all event bytes and maps roundtrip");
    check(api.execute(DeleteMidiEvents{clip,{a.id}}).ok() && api.execute(LoadProject{path}).ok() && api.midiEvents(clip).items.size()==8,"Load restores controller model");
    const auto before=api.snapshot().revision;const auto source=dir/"import.mid";fixture(source);check(api.execute(ImportMidiFile{source,false,3840,true}).ok() && api.snapshot().revision==before+1,"Entire SMF import is one Undo transaction");
    check(api.tempoMap().items.back().tick==4800 && api.execute(Undo{}).ok() && api.tempoMap().items.size()==2,"Undo import restores maps and existing song");
    check(api.execute(Redo{}).ok() && api.execute(ExportMidiFile{dir/"commands.mid",1,960}).ok(),"Export through common API");
    check(api.execute(ImportMidiFile{source,true,0,true}).ok() && api.snapshot().trackCount==1 && api.execute(Undo{}).ok() && api.snapshot().trackCount==3,"Replace import is undoable; conductor metadata joins the musical lane and IDs remain unique");
    check(api.midiFileReport().ok(),"Structured MIDI operation report");
    const auto legacy=dir/"legacy-v4.opendaw";
    {std::ofstream out(legacy);out<<"OPENDAW_PROJECT 4\nPPQ 960\nNAME \"Legacy\"\nTEMPO 120\nMETER 4 4\nNEXT_ID 4\nMASTER 1 0 1\nEFFECTS 0\nAUTOMATION 2\nCURVE 0 1 0\nEND_CURVE\nCURVE 1 1 0\nEND_CURVE\nEND_MASTER\nTRACKS 1\nTRACK 1 1 \"Keys\" 1\nMIXER 1 0 0 0\nCLIP 2 \"Clip\" 1 1 0 3840\nNOTES 1\nNOTE 3 69 0 960 127 1\nAUDIO_CLIPS 0\nEND_TRACK\nEND_PROJECT\n";}
    check(api.execute(LoadProject{legacy}).ok() && api.midiEvents(2).items.empty() && api.tempoMap().items.empty(),"Format 4 compatibility");
}
}
int main(int argc,char** argv)
{try{check(argc==3,"Group and directory required");const auto dir=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(dir);if(std::string(argv[1])=="files")files(dir);else commands(dir);std::cout<<argv[1]<<": passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
