#include <opendaw/instruments/Sf2Writer.h>
#include <opendaw/instruments/SoundFont.h>
#include <opendaw/engine/SoundFontSampleImport.h>
#include <opendaw/model/Diagnostics.h>
#include "SamplerFixtures.h"
#include "SoundFontFixtures.h"
#include "StreamingFixtures.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <limits>
#include <numbers>
using namespace opendaw;using namespace instruments;
namespace
{
void check(bool good,const char* message){if(!good)throw std::runtime_error(message);}
Sf2Project project(bool stereo=false,unsigned rate=48000)
{
    Sf2Project p;p.author="OpenDAW QA";p.description="Own generated samples";auto pcm=std::make_shared<Sf2Pcm>();pcm->channels=stereo?2:1;pcm->sampleRate=rate;pcm->frames=rate/10;
    for(std::uint64_t n=0;n<pcm->frames;++n)for(unsigned ch=0;ch<pcm->channels;++ch)pcm->interleaved.push_back(static_cast<std::int16_t>(8000*std::sin(2*std::numbers::pi*(ch?660:440)*double(n)/rate)));
    p.samples.push_back({1,"Tone",{},pcm});Sf2Zone zone;zone.id=3;zone.sampleId=1;zone.name="Zone A";zone.rootKey=69;zone.end=pcm->frames;zone.envelope.release=-12000;p.instruments.push_back({2,"Instrument A",{zone}});p.presets.push_back({4,"Preset A",0,0,{2}});p.nextId=5;return p;
}
void save(const std::filesystem::path& path,const std::vector<std::uint8_t>& bytes)
{std::ofstream file(path,std::ios::binary|std::ios::trunc);file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());check(bool(file),"write own fixture");}
Sf2Inspection roundTrip(const Sf2Project& p,const std::filesystem::path& path)
{
    const auto encoded=encodeSf2(p);check(encoded.status.ok(),encoded.status.detail.c_str());check(encoded.bytes.size()>12 && std::string(encoded.bytes.begin(),encoded.bytes.begin()+4)=="RIFF" && std::string(encoded.bytes.begin()+8,encoded.bytes.begin()+12)=="sfbk","real binary RIFF sfbk output");save(path,encoded.bytes);auto read=inspectSf2(path);check(read.status.ok(),read.status.detail.c_str());check(read.readOnly && read.name==p.name && read.author==p.author && read.description==p.description,"inspected metadata and immutable import policy");return read;
}
int generator(const Sf2InspectedZone& z,int key)
{for(const auto& g:z.generators)if(g.kind==key)return g.amount;throw std::runtime_error("missing expected generator");}
void structure(const std::filesystem::path& dir)
{
    const auto result=roundTrip(project(),dir/"structure.sf2");check(result.presets.size()==1 && result.instruments.size()==1 && result.samples.size()==1 && result.zones.size()==1,"HYDRA record counts");check(result.presets[0].instruments==std::vector<std::size_t>{0} && result.zones[0].sample==0,"preset to instrument to sample references");check(result.samples[0].end-result.samples[0].start==4800 && result.samplePoints==4846,"exclusive sample end and 46 zero guards");check(!result.hasModulators && result.unsupportedGenerators.empty(),"terminal modulators and known generators");
}
void zones(const std::filesystem::path& dir)
{
    auto p=project();auto& a=p.instruments[0].zones[0];a.keyLow=36;a.keyHigh=60;a.velocityLow=1;a.velocityHigh=63;a.coarseTune=2;a.fineTune=-13;a.attenuation=60;a.pan=-250;a.start=48;a.end=4600;a.envelope={-12000,-6000,-5000,-4000,120,-3000};a.generators={{8,12000},{9,40},{57,2}};
    auto b=a;b.id=p.nextId++;b.keyLow=61;b.keyHigh=96;b.velocityLow=64;b.velocityHigh=127;b.rootKey=72;p.instruments[0].zones.push_back(b);auto result=roundTrip(p,dir/"zones.sf2");check(result.zones.size()==2,"all zones exported");
    for(std::size_t n=0;n<2;++n){const auto& original=p.instruments[0].zones[n];const auto& z=result.zones[n];check(generator(z,43)==(original.keyLow|(original.keyHigh<<8)) && generator(z,44)==(original.velocityLow|(original.velocityHigh<<8)),"range byte order");check(generator(z,58)==original.rootKey && generator(z,51)==2 && generator(z,52)==-13 && generator(z,48)==60 && generator(z,17)==-250,"root, tuning, gain and pan");check(generator(z,34)==-6000 && generator(z,37)==120 && generator(z,38)==-3000 && generator(z,8)==12000 && generator(z,57)==2,"envelope and advanced generators");const auto& s=result.samples[z.sample];check(s.end-s.start==original.end-original.start,"trimmed sample range written in frames");}
}
void loops(const std::filesystem::path& dir)
{
    auto p=project();auto& z=p.instruments[0].zones[0];z.start=100;z.end=4500;z.loopStart=800;z.loopEnd=4000;z.loopMode=3;auto read=roundTrip(p,dir/"loop.sf2");check(read.samples[0].loopStart==700 && read.samples[0].loopEnd==3900 && generator(read.zones[0],54)==3,"source-relative exclusive loop boundaries");
    const auto correct=z;for(auto wrong:{0,1,2,3}){z=correct;if(wrong==0)z.loopStart=z.start+7;if(wrong==1)z.loopEnd=z.end-7;if(wrong==2)z.loopEnd=z.loopStart+31;if(wrong==3)z.loopMode=2;check(encodeSf2(p).status.error==Sf2Error::loop,"invalid loop metadata rejected");}
}
void stereo(const std::filesystem::path& dir)
{
    auto p=project(true);const auto result=roundTrip(p,dir/"stereo.sf2");check(result.samples.size()==2 && result.zones.size()==2,"stereo represented by two mono headers and zones");check(result.samples[0].type==4 && result.samples[0].link==1 && result.samples[1].type==2 && result.samples[1].link==0,"reciprocal stereo header links");check(generator(result.zones[0],17)==-500 && generator(result.zones[1],17)==500,"explicit stereo pan generators");
    auto loaded=loadSoundFont(dir/"stereo.sf2",false);check(bool(loaded.bank),loaded.error.c_str());SoundFontSynth synth(loaded.bank,0,0);synth.sampleRate(48000);check(synth.noteOn(1,1,69,100),"stereo bank playable");double difference=0,left=0,right=0;for(int n=0;n<3000;++n){const auto s=synth.render();left+=s[0]*s[0];right+=s[1]*s[1];difference+=std::abs(s[0]-s[1]);}check(left>.001 && right>.001 && difference>1,"real distinct stereo PCM");synth.noteOff(1);
}
void rates(const std::filesystem::path& dir)
{
    for(unsigned rate:{22050u,44100u,48000u,96000u}){auto p=project(false,rate);const auto path=dir/(std::to_string(rate)+".sf2");const auto read=roundTrip(p,path);check(read.samples[0].sampleRate==rate,"native sample rate retained");auto loaded=loadSoundFont(path,false);check(bool(loaded.bank),loaded.error.c_str());SoundFontSynth synth(loaded.bank,0,0);synth.sampleRate(48000);check(synth.noteOn(1,1,69,100),"sample rate bank playable");unsigned crosses=0;float previous=0;double energy=0;for(int n=0;n<3000;++n){const auto value=synth.render()[0];if(n>=512){energy+=value*value;if(previous<=0 && value>0)++crosses;}previous=value;}const auto hz=crosses*48000.0/(3000-512);check(energy>.001 && std::abs(hz-440)<25,"PCM pitch follows header rate rather than assuming output rate");}
}
void invalid()
{
    const auto good=project();for(int mode=0;mode<10;++mode){auto p=good;switch(mode){case 0:p.instruments[0].zones[0].keyHigh=128;break;case 1:p.instruments[0].zones[0].velocityLow=0;break;case 2:p.instruments[0].zones[0].rootKey=128;break;case 3:p.instruments[0].zones[0].fineTune=100;break;case 4:p.instruments[0].zones[0].sampleId=999;break;case 5:p.presets[0].instruments={999};break;case 6:p.instruments[0].zones[0].generators={{60,0}};break;case 7:p.instruments[0].zones[0].generators={{8,12000},{8,12000}};break;case 8:p.instruments[0].zones[0].envelope.attack=9000;break;case 9:p.nextId=1;break;}check(!encodeSf2(p).status.ok(),"malformed export rejected");}
    auto duplicate=good;auto preset=duplicate.presets[0];preset.id=duplicate.nextId++;duplicate.presets.push_back(preset);check(encodeSf2(duplicate).status.error==Sf2Error::bankCollision,"bank/program collision explicit");auto large=good;auto pcm=std::make_shared<Sf2Pcm>(*large.samples[0].pcm);pcm->frames=std::numeric_limits<std::uint64_t>::max();large.samples[0].pcm=pcm;check(!encodeSf2(large).status.ok(),"oversized arithmetic rejected before allocation");std::stop_source cancel;cancel.request_stop();check(encodeSf2(good,cancel.get_token()).status.error==Sf2Error::cancelled,"cancelled export produces no bytes");
}
void importSample(const std::filesystem::path& dir)
{
    const auto path=dir/"Original.wav";const auto tone=samplerqa::tone(44100,2,9600);samplerqa::wave(path,*tone,24,false);const auto before=sfFixtures::read(path);auto decoded=engine::importSoundFontSample(path);check(decoded.status.ok() && decoded.sample.pcm && decoded.sample.pcm->channels==2 && decoded.sample.pcm->sampleRate==44100 && decoded.sample.pcm->frames==9600,"existing WAV decoder imports immutable stereo PCM");check(sfFixtures::read(path)==before,"sample original bytes unchanged");check(engine::importSoundFontSample(path,{},100).status.error==Sf2Error::limit,"import byte budget before decode allocation");{diagnostics::RealtimeScope scope;check(engine::importSoundFontSample(path).status.error==Sf2Error::unsupported,"no decoder I/O on audio thread");}
    auto p=project();decoded.sample.id=1;p.samples[0]=decoded.sample;p.instruments[0].zones[0].end=9600;roundTrip(p,dir/"import.sf2");check(sfFixtures::read(path)==before,"SF2 export leaves original sample unchanged");
}
void malformed(const std::filesystem::path& dir)
{
    const auto good=encodeSf2(project()).bytes;for(std::size_t length:{std::size_t{0},std::size_t{12},good.size()-1}){auto b=good;b.resize(length);save(dir/"bad.sf2",b);check(!inspectSf2(dir/"bad.sf2").status.ok(),"truncated RIFF rejected");}auto bad=good;bad[8]='W';save(dir/"bad.sf2",bad);check(!inspectSf2(dir/"bad.sf2").status.ok(),"non-SF2 RIFF rejected");
    auto unsupported=good;const std::array<std::uint8_t,4> igen{'i','g','e','n'};const auto where=std::search(unsupported.begin(),unsupported.end(),igen.begin(),igen.end());check(where!=unsupported.end(),"own IGEN table found");const auto at=std::size_t(where-unsupported.begin())+8+8;unsupported[at]=60;unsupported[at+1]=0;save(dir/"unsupported.sf2",unsupported);const auto inspected=inspectSf2(dir/"unsupported.sf2");check(inspected.status.ok() && inspected.readOnly && inspected.unsupportedGenerators==std::vector<int>{60},"unsupported imported generator remains visible in read-only inspection");
}
void importCodecs(const std::filesystem::path& dir)
{
    unsigned n=0;for(const auto extension:{".aiff",".flac"})for(unsigned channels:{1u,2u})for(unsigned bits:{16u,24u})
    {
        const auto rate=bits==16?22050u:96000u;const auto name=std::string("codec-")+std::to_string(++n)+extension;const auto path=dir/std::filesystem::u8path(u8"Grüße-")/name;std::filesystem::create_directories(path.parent_path());streamingqa::encodedFixture(path,channels,bits,rate,9600);const auto before=sfFixtures::read(path);const auto imported=engine::importSoundFontSample(path);check(imported.status.ok() && imported.sample.pcm,imported.status.detail.c_str());check(imported.sample.pcm->sampleRate==rate && imported.sample.pcm->channels==channels && imported.sample.pcm->frames==9600,"AIFF/FLAC metadata and rate preserved");check(std::any_of(imported.sample.pcm->interleaved.begin(),imported.sample.pcm->interleaved.end(),[](auto x){return std::abs(int(x))>1000;}),"decoded codec PCM is nonzero");auto p=project();p.samples[0]=imported.sample;p.samples[0].id=1;p.instruments[0].zones[0].end=9600;roundTrip(p,dir/(std::to_string(n)+".sf2"));check(sfFixtures::read(path)==before,"AIFF/FLAC Unicode source remains byte-identical");
    }
}
}
int main(int argc,char** argv)
{
    try{check(argc==3,"case directory");const auto dir=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(dir);const std::string test=argv[1];if(test=="structure")structure(dir);else if(test=="zones")zones(dir);else if(test=="loops")loops(dir);else if(test=="stereo")stereo(dir);else if(test=="rates")rates(dir);else if(test=="invalid")invalid();else if(test=="import")importSample(dir);else if(test=="import_codecs")importCodecs(dir);else if(test=="malformed")malformed(dir);else throw std::runtime_error("unknown case");std::cout<<"PASS SF2 writer "<<test<<'\n';return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
