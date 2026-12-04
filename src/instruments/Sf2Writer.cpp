#include <opendaw/BuildInfo.h>
#include <opendaw/instruments/Sf2Writer.h>
#include <opendaw/instruments/Sf2Import.h>
#include <algorithm>
#include <fstream>
#include <limits>
#include <set>
#include <map>
#include <cstring>
namespace opendaw::instruments
{
namespace
{
using Bytes=std::vector<std::uint8_t>;
Sf2Status fail(Sf2Error code,const char* detail,model::ObjectId id=0){return {code,detail,id};}
bool textValid(const std::string& text,std::size_t maximum,bool ascii=false)
{return text.size()<=maximum && std::none_of(text.begin(),text.end(),[&](unsigned char c){return !c || (ascii && (c<32 || c>126));});}
bool generatorValid(const Sf2Generator& g)
{
    const auto n=g.amount;
    switch(g.kind)
    {
        case 5:case 6:case 7:case 10:case 11:return n>=-12000 && n<=12000;
        case 8:return n>=1500 && n<=13500;case 9:return n>=0 && n<=960;case 13:return n>=-960 && n<=960;
        case 15:case 16:return n>=0 && n<=1000;
        case 21:case 23:case 25:case 27:return n>=-12000 && n<=5000;
        case 22:case 24:return n>=-16000 && n<=4500;
        case 26:case 28:case 30:return n>=-12000 && n<=8000;
        case 29:return n>=0 && n<=1000;
        case 31:case 32:case 39:case 40:return n>=-1200 && n<=1200;
        case 46:case 47:return n>=0 && n<=127;
        case 56:return n>=0 && n<=1200;case 57:return n>=0 && n<=127;
        default:return false;
    }
}
void number(Bytes& b,std::uint64_t n,unsigned size){for(unsigned i=0;i<size;++i)b.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void name(Bytes& b,const std::string& text,std::size_t length){for(std::size_t i=0;i<length;++i)b.push_back(i<text.size()?static_cast<std::uint8_t>(text[i]):0);}
void append(Bytes& b,const Bytes& other){b.insert(b.end(),other.begin(),other.end());}
void chunk(Bytes& into,const char* tag,const Bytes& body)
{name(into,tag,4);number(into,body.size(),4);append(into,body);if(body.size()&1)into.push_back(0);}
void list(Bytes& into,const char* tag,const Bytes& body){Bytes b;name(b,tag,4);append(b,body);chunk(into,"LIST",b);}
void stringChunk(Bytes& into,const char* tag,const std::string& text)
{Bytes b(text.begin(),text.end());b.push_back(0);if(b.size()&1)b.push_back(0);chunk(into,tag,b);}
void gen(Bytes& into,int kind,int amount){number(into,kind,2);number(into,static_cast<std::uint16_t>(amount),2);}
const Sf2Sample* sample(const Sf2Project& p,model::ObjectId id){for(const auto& s:p.samples)if(s.id==id)return &s;return nullptr;}
std::uint16_t u16(const Bytes& b,std::size_t at){return std::uint16_t(b[at])|(std::uint16_t(b[at+1])<<8);}
std::uint32_t u32(const Bytes& b,std::size_t at){return u16(b,at)|(std::uint32_t(u16(b,at+2))<<16);}
std::string fixedText(const Bytes& b,std::size_t at,std::size_t n){const auto end=std::find(b.begin()+at,b.begin()+at+n,0);return {b.begin()+at,end};}
}
Sf2Status validateSf2Project(const Sf2Project& p,bool exporting)
{
    if(const auto archive=validateSf2ArchiveEdits(p);!archive.ok())return archive;
    if(p.archive)exporting=false;
    const bool commentAscii=!exporting || std::none_of(p.description.begin(),p.description.end(),[](unsigned char c){return c>126 || (c<32 && c!='\r' && c!='\n' && c!='\t');});
    if(p.name.empty() || !textValid(p.name,255,exporting) || !textValid(p.author,255,exporting) || !textValid(p.description,4095) || !commentAscii)return fail(Sf2Error::metadata,"SF2 metadata requires bounded printable ASCII for export");
    if(p.samples.size()>maxSf2EditorSamples || p.instruments.size()>maxSf2EditorInstruments || p.presets.size()>maxSf2EditorPresets)return fail(Sf2Error::limit,"SoundFont editor object limit exceeded");
    if(exporting && (p.presets.empty() || p.instruments.empty() || p.samples.empty()))return fail(Sf2Error::metadata,"At least one preset, instrument and sample is required");
    std::set<model::ObjectId> ids;std::uint64_t pcmBytes=0,outputBytes=0;std::size_t zones=0,physicalZones=0,presetBags=0;model::ObjectId largest=0;
    const auto identity=[&](model::ObjectId id){if(!id || !ids.insert(id).second)return false;largest=std::max(largest,id);return true;};
    for(const auto& s:p.samples)
    {
        if(!identity(s.id) || s.name.empty() || !textValid(s.name,255) || !textValid(s.sourcePath,model::maxSourcePathBytes))return fail(Sf2Error::metadata,"Invalid sample identity or name",s.id);
        if(!s.pcm){if(exporting)return fail(Sf2Error::missingSample,"Sample PCM is missing",s.id);continue;}
        const auto& pcm=*s.pcm;if(pcm.channels<1 || pcm.channels>2 || pcm.sampleRate<400 || pcm.sampleRate>384000 || pcm.frames<(p.archive?1u:48u) || pcm.frames>maxSf2EditorPcmBytes/2/pcm.channels || pcm.interleaved.size()!=pcm.frames*pcm.channels)return fail(Sf2Error::metadata,"Invalid mono/stereo PCM or sample rate",s.id);
        pcmBytes+=pcm.frames*pcm.channels*2;if(pcmBytes>maxSf2EditorPcmBytes)return fail(Sf2Error::limit,"Decoded project PCM exceeds 128 MiB",s.id);
    }
    for(const auto& instrument:p.instruments)
    {
        if(!identity(instrument.id) || instrument.name.empty() || !textValid(instrument.name,exporting?19:255,exporting))return fail(Sf2Error::metadata,"SF2 instrument names require 1-19 ASCII characters",instrument.id);
        bool any=false;
        for(const auto& z:instrument.zones)
        {
            if(++zones>maxSf2EditorZones)return fail(Sf2Error::limit,"SoundFont zone limit exceeded",z.id);
            if(!identity(z.id) || !textValid(z.name,255))return fail(Sf2Error::metadata,"Invalid zone identity or name",z.id);
            if(z.keyLow<0 || z.keyHigh>127 || z.keyLow>z.keyHigh || z.velocityLow<(p.archive?0:1) || z.velocityHigh>127 || z.velocityLow>z.velocityHigh)return fail(Sf2Error::keyRange,"Invalid key or velocity range",z.id);
            if(z.rootKey<0 || z.rootKey>127 || z.coarseTune<-120 || z.coarseTune>120 || z.fineTune<-99 || z.fineTune>99 || z.attenuation<0 || z.attenuation>1440 || z.pan<-500 || z.pan>500)return fail(Sf2Error::metadata,"Invalid root, tuning, attenuation or pan",z.id);
            const auto& e=z.envelope;if(e.delay<-12000 || e.delay>5000 || e.attack<-12000 || e.attack>8000 || e.hold<-12000 || e.hold>5000 || e.decay<-12000 || e.decay>8000 || e.sustain<0 || e.sustain>1440 || e.release<-12000 || e.release>8000)return fail(Sf2Error::metadata,"Invalid volume envelope generator",z.id);
            if(z.generators.size()>32)return fail(Sf2Error::limit,"Too many zone generators",z.id);std::set<int> kinds;for(const auto& g:z.generators)if(!generatorValid(g) || !kinds.insert(g.kind).second)return fail(Sf2Error::unsupported,"Unsupported, duplicate or out-of-range generator",z.id);
            const auto* s=sample(p,z.sampleId);if(!s)return fail(Sf2Error::missingSample,"Zone references an unknown sample",z.id);
            if(z.loopMode!=0 && z.loopMode!=1 && z.loopMode!=3)return fail(Sf2Error::loop,"SF2 loop mode must be 0, 1 or 3",z.id);
            if(s->pcm)
            {
                if(z.start>=z.end || z.end>s->pcm->frames || z.end-z.start<(p.archive?1u:48u))return fail(Sf2Error::metadata,"Sample range must contain at least 48 source frames",z.id);
                if(z.loopMode && (p.archive?(z.loopEnd>s->pcm->frames || z.loopStart>=z.loopEnd):(z.loopStart<z.start+8 || z.loopEnd>z.end-8 || z.loopStart>=z.loopEnd || z.loopEnd-z.loopStart<32)))return fail(Sf2Error::loop,"Loop needs 32 frames and 8 valid frames before/after its bounds",z.id);
                if(exporting && z.enabled)
                {
                    any=true;physicalZones+=s->pcm->channels;outputBytes+=(z.end-z.start+46)*s->pcm->channels*2;
                    if(outputBytes>maxSf2OutputBytes-2*1024*1024)return fail(Sf2Error::limit,"Expanded SF2 sample pool exceeds export budget",z.id);
                    if(!textValid(s->name,17,true))return fail(Sf2Error::metadata,"Export sample names require at most 17 ASCII characters (stereo suffix reserved)",s->id);
                }
            }
            else if(exporting && z.enabled)return fail(Sf2Error::missingSample,"Zone sample PCM is missing",z.id);
        }
        if(exporting && !any)return fail(Sf2Error::missingSample,"Each exported instrument needs an enabled sample zone",instrument.id);
    }
    std::set<std::pair<int,int>> addresses;
    for(const auto& preset:p.presets)
    {
        if(!identity(preset.id) || preset.name.empty() || !textValid(preset.name,exporting?19:255,exporting) || preset.bank<0 || preset.bank>(p.archive?16383:128) || preset.program<0 || preset.program>127)return fail(Sf2Error::metadata,"Invalid preset name, bank or zero-based MIDI program",preset.id);
        if(!addresses.emplace(preset.bank,preset.program).second)return fail(Sf2Error::bankCollision,"Preset bank/program already used",preset.id);
        std::set<model::ObjectId> refs;for(const auto id:preset.instruments)if(!refs.insert(id).second || std::none_of(p.instruments.begin(),p.instruments.end(),[&](const auto& i){return i.id==id;}))return fail(Sf2Error::metadata,"Preset references an unknown or duplicate instrument",preset.id);
        if(exporting && refs.empty())return fail(Sf2Error::metadata,"Preset has no assigned instrument",preset.id);presetBags+=refs.size();
    }
    if(!p.nextId || p.nextId<=largest)return fail(Sf2Error::metadata,"Object ID sequence is invalid");
    if(physicalZones>=65535 || physicalZones*50>=65535 || presetBags>=65535)return fail(Sf2Error::limit,"SF2 16-bit bag/generator index limit exceeded");return {};
}
Sf2Encoded encodeSf2(const Sf2Project& p,std::stop_token stop)
{
    const auto valid=validateSf2Project(p,true);if(!valid.ok())return {valid,{}};
    if(p.archive)return encodeImportedSf2(p,stop);
    try
    {
        Bytes info,version,smpl,shdr,phdr,pbag,pgen,inst,ibag,igen;number(version,2,2);number(version,1,2);chunk(info,"ifil",version);stringChunk(info,"isng","EMU8000");stringChunk(info,"INAM",p.name);stringChunk(info,"IENG",p.author);stringChunk(info,"ICMT",p.description);stringChunk(info,"ISFT",std::string("OpenDAW ")+build::productVersion+":");
        std::uint16_t sampleIndex=0,zoneIndex=0;std::set<std::string> sampleNames;
        for(const auto& instrument:p.instruments)
        {
            name(inst,instrument.name,20);number(inst,zoneIndex,2);
            for(const auto& z:instrument.zones)if(z.enabled)
            {
                if(stop.stop_requested())return {fail(Sf2Error::cancelled,"SF2 export cancelled"),{}};
                const auto& s=*sample(p,z.sampleId);const auto& pcm=*s.pcm;const auto firstSample=sampleIndex;
                for(unsigned ch=0;ch<pcm.channels;++ch)
                {
                    const auto start=static_cast<std::uint32_t>(smpl.size()/2),frames=static_cast<std::uint32_t>(z.end-z.start);
                    for(std::uint64_t frame=z.start;frame<z.end;++frame){if((frame&4095)==0 && stop.stop_requested())return {fail(Sf2Error::cancelled,"SF2 export cancelled"),{}};number(smpl,static_cast<std::uint16_t>(pcm.interleaved[frame*pcm.channels+ch]),2);}
                    for(int n=0;n<46;++n)number(smpl,0,2);
                    const auto base=s.name+(pcm.channels==2?(ch?" R":" L"):"");auto label=base;unsigned suffix=1;
                    while(!sampleNames.insert(label).second){const auto ending="_"+std::to_string(suffix++);label=base.substr(0,19-ending.size())+ending;}
                    name(shdr,label,20);number(shdr,start,4);number(shdr,start+frames,4);
                    number(shdr,start+(z.loopMode?z.loopStart-z.start:8),4);number(shdr,start+(z.loopMode?z.loopEnd-z.start:frames-8),4);number(shdr,pcm.sampleRate,4);number(shdr,z.rootKey,1);number(shdr,0,1);number(shdr,pcm.channels==2?firstSample+(ch?0:1):0,2);number(shdr,pcm.channels==2?(ch?2:4):1,2);
                    number(ibag,igen.size()/4,2);number(ibag,0,2);
                    gen(igen,43,z.keyLow|(z.keyHigh<<8));gen(igen,44,z.velocityLow|(z.velocityHigh<<8));
                    const auto pan=pcm.channels==2?std::clamp(z.pan+(ch?500:-500),-500,500):z.pan;gen(igen,17,pan);
                    gen(igen,33,z.envelope.delay);gen(igen,34,z.envelope.attack);gen(igen,35,z.envelope.hold);gen(igen,36,z.envelope.decay);gen(igen,37,z.envelope.sustain);gen(igen,38,z.envelope.release);
                    gen(igen,48,z.attenuation);gen(igen,51,z.coarseTune);gen(igen,52,z.fineTune);gen(igen,54,z.loopMode);gen(igen,58,z.rootKey);for(const auto& g:z.generators)gen(igen,g.kind,g.amount);gen(igen,53,sampleIndex++);++zoneIndex;
                }
            }
        }
        name(inst,"EOI",20);number(inst,zoneIndex,2);number(ibag,igen.size()/4,2);number(ibag,0,2);gen(igen,0,0);name(shdr,"EOS",20);for(int n=0;n<26;++n)number(shdr,0,1);
        std::uint16_t presetZone=0;
        for(const auto& preset:p.presets)
        {
            name(phdr,preset.name,20);number(phdr,preset.program,2);number(phdr,preset.bank,2);number(phdr,presetZone,2);for(int n=0;n<3;++n)number(phdr,0,4);
            for(const auto id:preset.instruments){number(pbag,pgen.size()/4,2);number(pbag,0,2);const auto i=std::find_if(p.instruments.begin(),p.instruments.end(),[&](const auto& x){return x.id==id;});gen(pgen,41,static_cast<int>(i-p.instruments.begin()));++presetZone;}
        }
        name(phdr,"EOP",20);number(phdr,0,2);number(phdr,0,2);number(phdr,presetZone,2);for(int n=0;n<3;++n)number(phdr,0,4);number(pbag,pgen.size()/4,2);number(pbag,0,2);gen(pgen,0,0);
        Bytes pdta,sdta,zeroMod(10);chunk(pdta,"phdr",phdr);chunk(pdta,"pbag",pbag);chunk(pdta,"pmod",zeroMod);chunk(pdta,"pgen",pgen);chunk(pdta,"inst",inst);chunk(pdta,"ibag",ibag);chunk(pdta,"imod",zeroMod);chunk(pdta,"igen",igen);chunk(pdta,"shdr",shdr);chunk(sdta,"smpl",smpl);
        Bytes body;name(body,"sfbk",4);list(body,"INFO",info);list(body,"sdta",sdta);list(body,"pdta",pdta);if(body.size()+8>maxSf2OutputBytes || body.size()>std::numeric_limits<std::uint32_t>::max())return {fail(Sf2Error::limit,"RIFF/export size limit exceeded"),{}};Bytes riff;chunk(riff,"RIFF",body);return {{},std::move(riff)};
    }
    catch(const std::bad_alloc&){return {fail(Sf2Error::limit,"Insufficient memory for SF2 export"),{}};}
    catch(...){return {fail(Sf2Error::io,"SF2 encoding failed"),{}};}
}
}
