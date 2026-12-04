#include <opendaw/instruments/Sf2Import.h>
#include <opendaw/instruments/SoundFont.h>
#include <opendaw/control/SoundFontEditor.h>
#include <opendaw/control/SoundFontProjectFile.h>
#include <opendaw/control/CommandService.h>
#include "SoundFontFixtures.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>
using namespace opendaw;using namespace instruments;using namespace control;
namespace
{
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
Sf2Project source(bool stereo=false)
{
    Sf2Project p;p.name="Source bank";p.author="Own QA";auto pcm=std::make_shared<Sf2Pcm>();pcm->frames=4800;pcm->sampleRate=48000;pcm->channels=stereo?2:1;
    for(unsigned n=0;n<4800;++n)for(unsigned ch=0;ch<pcm->channels;++ch)pcm->interleaved.push_back(std::int16_t(7000*std::sin(2*std::numbers::pi*(ch?660:440)*n/48000.)));
    p.samples.push_back({1,"Tone",{},pcm});Sf2Zone z;z.id=3;z.sampleId=1;z.name="Tone";z.end=4800;z.loopStart=800;z.loopEnd=4000;z.loopMode=1;z.keyLow=36;z.keyHigh=96;z.velocityLow=4;z.rootKey=69;z.coarseTune=2;z.fineTune=-12;z.attenuation=12;z.pan=-100;z.envelope={-12000,-6000,-8000,-4000,200,-5000};z.generators={{8,12000},{57,2}};
    p.instruments.push_back({2,"Strings",{z}});p.presets.push_back({4,"Violin",8,42,{2}});p.nextId=5;return p;
}
std::size_t tag(const sfFixtures::Data& b,const char* name){const auto it=std::search(b.begin(),b.end(),name,name+4);check(it!=b.end(),"Expected RIFF table");return std::size_t(it-b.begin());}
unsigned u16(const sfFixtures::Data& b,std::size_t at){return b[at]|unsigned(b[at+1])<<8;}
unsigned u32(const sfFixtures::Data& b,std::size_t at){return u16(b,at)|u16(b,at+2)<<16;}
void put(sfFixtures::Data& b,std::size_t at,unsigned value,unsigned n){for(unsigned i=0;i<n;++i)b[at+i]=std::uint8_t(value>>(i*8));}
sfFixtures::Data payload(const sfFixtures::Data& b,const char* name){const auto at=tag(b,name);return {b.begin()+at+8,b.begin()+at+8+u32(b,at+4)};}
void play(const std::filesystem::path& file,int bank,int program)
{
    auto loaded=loadSoundFont(file,false);check(bool(loaded.bank),loaded.error.c_str());SoundFontSynth synth(loaded.bank,bank,program);check(synth.valid(),"Independent synth loads reimported preset");synth.sampleRate(48000);check(synth.noteOn(1,1,69,100),"MIDI note accepted");double energy=0;for(int n=0;n<8192;++n){const auto pcm=synth.render();check(std::isfinite(pcm[0]) && std::isfinite(pcm[1]),"Finite decoded PCM");energy+=pcm[0]*pcm[0]+pcm[1]*pcm[1];}check(energy>1e-5,"Actual nonzero SoundFont PCM playback");
}
}
int main(int argc,char** argv)
{
 try
 {
    check(argc==3 || argc==4,"case and own QA path");const std::string mode=argv[1];const auto dir=std::filesystem::absolute(argv[2])/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());std::filesystem::create_directories(dir);const auto original=mode=="external"?std::filesystem::path(argv[3]):dir/(mode=="sf3"?"original.sf3":"original.sf2");auto encoded=encodeSf2(source(mode=="stereo"));check(encoded.status.ok(),encoded.status.detail.c_str());
    if(mode=="sf3")encoded.bytes=sfFixtures::font(true,OPENDAW_FIXTURES);
    if(mode=="short_sample"){const auto sh=tag(encoded.bytes,"shdr")+8;put(encoded.bytes,sh+24,26,4);const auto ig=tag(encoded.bytes,"igen")+8;for(std::size_t n=ig;n<ig+u32(encoded.bytes,ig-4);n+=4){if(u16(encoded.bytes,n)==54)put(encoded.bytes,n+2,0,2);if(u16(encoded.bytes,n)==34)put(encoded.bytes,n+2,32768,2);}}
    if(mode=="tuning_100" || mode=="loop_domain"){const auto ig=tag(encoded.bytes,"igen")+8;for(std::size_t n=ig;n<ig+u32(encoded.bytes,ig-4);n+=4){if(mode=="tuning_100" && u16(encoded.bytes,n)==52)put(encoded.bytes,n+2,100,2);if(mode=="loop_domain" && u16(encoded.bytes,n)==57){put(encoded.bytes,n,0,2);put(encoded.bytes,n+2,3000,2);}}}
    if(mode=="unknown") {const auto at=tag(encoded.bytes,"igen")+8;for(std::size_t n=at;n<at+u32(encoded.bytes,at-4);n+=4)if(u16(encoded.bytes,n)==57){put(encoded.bytes,n,60,2);break;}}
    if(mode=="modulators")
    {
        const auto at=tag(encoded.bytes,"imod");sfFixtures::Data record{2,0,48,0,24,0,0,0,0,0};encoded.bytes.insert(encoded.bytes.begin()+at+8,record.begin(),record.end());put(encoded.bytes,at+4,20,4);const auto pdta=tag(encoded.bytes,"pdta");put(encoded.bytes,pdta-4,u32(encoded.bytes,pdta-4)+10,4);put(encoded.bytes,4,unsigned(encoded.bytes.size()-8),4);const auto ib=tag(encoded.bytes,"ibag")+8;put(encoded.bytes,ib+6,1,2);
    }
    if(mode!="external")sfFixtures::write(original,encoded.bytes);const auto immutable=sfFixtures::read(original);
    if(mode=="sf3"){const auto inspected=inspectSf2(original);check(inspected.status.ok() && inspected.presets.size()==130,"SF3 read-only metadata inspection");}
    if(mode=="cancel") {std::stop_source stop;stop.request_stop();Sf2Project out;const auto result=importSf2(original,out,stop.get_token());check(result.error==Sf2Error::cancelled && !out.archive,"Cancellation leaves destination unchanged");return 0;}
    if(mode=="malformed") {auto bad=encoded.bytes;bad.resize(bad.size()-1);sfFixtures::write(dir/"bad.sf2",bad);Sf2Project out;check(!importSf2(dir/"bad.sf2",out).ok() && !out.archive,"Malformed source cannot replace project");return 0;}
    if(mode=="limits") {auto bad=dir/"oversized.sf2";sfFixtures::write(bad,{});std::filesystem::resize_file(bad,maxSf2OutputBytes+1);Sf2Project out;check(importSf2(bad,out).error==Sf2Error::limit,"Source bound checked before allocation");return 0;}
    Sf2Project p;unsigned progress=0;const auto imported=importSf2(original,p,{},[&](unsigned v){check(v>=progress && v<=100,"Monotonic bounded import progress");progress=v;});check(imported.ok(),imported.detail.c_str());check(p.archive && progress==100 && !p.samples.empty() && p.samples[0].pcm,"Editable copy and decoded samples");
    if(mode=="external")std::cout<<"External bank: presets="<<p.presets.size()<<" instruments="<<p.instruments.size()<<" samples="<<p.samples.size()<<" zones="<<p.archive->bags.size()<<'\n';
    else if(mode=="sf3")check(p.presets.size()==130 && p.samples.size()==2,"Every SF3 preset and decoded sample imported");
    else if(mode!="short_sample" && mode!="tuning_100"){const auto& z=p.instruments[0].zones[0];check(p.presets[0].bank==8 && p.presets[0].program==42 && z.keyLow==36 && z.keyHigh==96 && z.velocityLow==4 && z.rootKey==69 && z.coarseTune==2 && z.fineTune==-12 && z.attenuation==12,"Preset, address, ranges, tuning and gain");check(z.envelope.attack==-6000 && z.envelope.sustain==200 && z.loopStart==800 && z.loopEnd==4000 && z.loopMode==1,"Envelope and source-relative loop data");}
    if(mode=="short_sample")check(p.samples[0].pcm->frames==26,"Foreign short PCM preserved without padding");
    if(mode=="tuning_100")check(p.instruments[0].zones[0].coarseTune==3 && p.instruments[0].zones[0].fineTune==0,"100 cents normalized for display, original generator retained");
    if(mode=="loop_domain")check(p.instruments[0].zones[0].start==3000 && p.instruments[0].zones[0].loopStart==800,"Loop can precede an imported start offset");
    if(mode=="structure") {p.instruments[0].zones.clear();check(!encodeSf2(p).status.ok(),"Unsupported structural edit explicitly blocks export");return 0;}
    if(mode=="editor" || mode=="guard" || mode=="protection")
    {
        auto audio=std::make_unique<engine::AudioEngine>();check(audio->prepare(48000),"Prepare independent editor");CommandService commands(*audio,dir/"presets",dir/"samplers");auto& editor=commands.soundFontEditor();check(editor.importFontCopy(original,false,editor.status().revision).ok(),"Shared background font import job");
        if(mode=="guard")check(editor.setJobCommitGuard(editor.status().job,[](const auto&){return false;}),"Install revocable owner guard");
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(editor.status().busy && std::chrono::steady_clock::now()<deadline){editor.poll();std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(!editor.status().busy,"Bounded asynchronous import");
        if(mode=="guard"){check(!editor.status().lastError.ok() && !editor.project().archive,"Revoked owner cannot commit prepared data");return 0;}
        check(editor.status().lastError.ok() && editor.status().dirty && !editor.status().readOnly && editor.status().file.empty(),"Imported copy is independent and requires Save As");check(commands.snapshot().revision==0,"Import never edits the DAW");
        if(mode=="protection"){check(!exportSoundFont(original,editor.project(),true).ok() && sfFixtures::read(original)==immutable,"Original SF2 protected even with explicit overwrite");return 0;}
        const auto zone=editor.project().instruments[0].zones[0];auto changed=zone;changed.keyHigh=90;check(editor.edit(SfPutZone{editor.project().instruments[0].id,changed}).ok(),"Edit existing imported zone");check(editor.undo().ok() && editor.project().instruments[0].zones[0].keyHigh==96 && editor.redo().ok(),"Imported edit Undo/Redo");return 0;
    }
    const auto targetHigh=mode=="external"?std::max(p.instruments[0].zones[0].keyLow,p.instruments[0].zones[0].keyHigh-1):90;p.instruments[0].zones[0].keyHigh=targetHigh;
    if(mode=="project") {const auto saved=dir/"copy.odsfproj";const auto result=writeSoundFontProject(saved,p,false);check(result.ok(),result.detail.c_str());Sf2Project reopened;const auto read=readSoundFontProject(saved,reopened);check(read.ok(),read.detail.c_str());check(reopened.archive && reopened.instruments[0].zones[0].keyHigh==90 && reopened.archive->bytes==p.archive->bytes,"Version 2 editing project preserves full archive and edits");p=std::move(reopened);}
    const auto output=dir/"edited.sf2";const auto result=exportSoundFont(output,p,false);check(result.ok(),result.detail.c_str());auto inspect=inspectSf2(output);check(inspect.status.ok(),inspect.status.detail.c_str());check(inspect.presets.size()==p.presets.size() && inspect.samples.size()==p.samples.size(),"Independent HYDRA reimport preserves all presets and samples");
    Sf2Project again;const auto back=importSf2(output,again);check(back.ok(),back.detail.c_str());check(again.instruments[0].zones[0].keyHigh==targetHigh,"Edited key zone survives new SF2 and reimport");
    if(mode=="short_sample"){const auto sh=tag(encoded.bytes,"shdr")+8;put(encoded.bytes,sh+24,26,4);const auto ig=tag(encoded.bytes,"igen")+8;for(std::size_t n=ig;n<ig+u32(encoded.bytes,ig-4);n+=4){if(u16(encoded.bytes,n)==54)put(encoded.bytes,n+2,0,2);if(u16(encoded.bytes,n)==34)put(encoded.bytes,n+2,32768,2);}}
    if(mode=="tuning_100" || mode=="loop_domain"){const auto ig=tag(encoded.bytes,"igen")+8;for(std::size_t n=ig;n<ig+u32(encoded.bytes,ig-4);n+=4){if(mode=="tuning_100" && u16(encoded.bytes,n)==52)put(encoded.bytes,n+2,100,2);if(mode=="loop_domain" && u16(encoded.bytes,n)==57){put(encoded.bytes,n,0,2);put(encoded.bytes,n+2,3000,2);}}}
    if(mode=="unknown")check(inspect.unsupportedGenerators==std::vector<int>{60} && !p.archive->warnings.empty(),"Unknown generator preserved and warning exposed");
    if(mode=="modulators")check(inspect.hasModulators && payload(sfFixtures::read(output),"imod")==payload(immutable,"imod"),"Modulator records and routing preserved verbatim");
    if(mode=="stereo")check(inspect.samples.size()==2 && inspect.samples[0].link==1 && inspect.samples[1].link==0 && inspect.samples[0].type==4 && inspect.samples[1].type==2,"Reciprocal stereo sample links preserved");
    play(output,p.presets[0].bank,p.presets[0].program);check(sfFixtures::read(original)==immutable,"Original source byte-identical after import/edit/export");std::cout<<"PASS SoundFont import "<<mode<<'\n';return 0;
 }
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
