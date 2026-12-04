#include <opendaw/instruments/Sf2Writer.h>
#include <opendaw/instruments/SoundFont.h>
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <limits>
#include <stdexcept>
namespace opendaw::instruments
{
namespace
{
using Data=std::vector<std::uint8_t>;
std::uint16_t word(const Data& b,std::size_t at){if(at+2>b.size())throw std::runtime_error("Truncated metadata");return b[at]|(std::uint16_t(b[at+1])<<8);}
std::uint32_t dword(const Data& b,std::size_t at){return word(b,at)|(std::uint32_t(word(b,at+2))<<16);}
std::string label(const Data& b,std::size_t at,std::size_t count){if(at+count>b.size())throw std::runtime_error("Truncated name");const auto end=std::find(b.begin()+at,b.begin()+at+count,0);return {b.begin()+at,end};}
Data read(std::ifstream& in,std::uint64_t at,std::size_t count){Data b(count);in.seekg(static_cast<std::streamoff>(at));if(!in.read(reinterpret_cast<char*>(b.data()),count))throw std::runtime_error("Cannot read SF2 metadata");return b;}
bool supported(int n)
{switch(n){case 5:case 6:case 7:case 8:case 9:case 10:case 11:case 13:case 15:case 16:case 17:case 21:case 22:case 23:case 24:case 25:case 26:case 27:case 28:case 29:case 30:case 31:case 32:case 33:case 34:case 35:case 36:case 37:case 38:case 39:case 40:case 41:case 43:case 44:case 46:case 47:case 48:case 51:case 52:case 53:case 54:case 56:case 57:case 58:return true;default:return false;}}
}
Sf2Inspection inspectSf2(const std::filesystem::path& path,std::stop_token stop)
{
    Sf2Inspection result;std::uint64_t sampleBytes{};
    try
    {
        std::error_code ec;result.fileBytes=std::filesystem::file_size(path,ec);if(ec){result.status={Sf2Error::io,"SF2 file is not readable"};return result;}
        if(result.fileBytes<12 || result.fileBytes>maxFontFileBytes){result.status={Sf2Error::limit,"SF2 file size is outside supported limits"};return result;}
        std::ifstream in(path,std::ios::binary);const auto head=read(in,0,12);if(label(head,0,4)!="RIFF" || label(head,8,4)!="sfbk" || std::uint64_t(dword(head,4))+8!=result.fileBytes)throw std::runtime_error("Invalid RIFF/sfbk size");
        std::map<std::string,Data> metadata;std::set<std::string> lists;std::size_t chunks=0,metadataBytes=0;
        for(std::uint64_t offset=12;offset<result.fileBytes;)
        {
            if(stop.stop_requested()){result.status={Sf2Error::cancelled,"SF2 inspection cancelled"};return result;}
            if(result.fileBytes-offset<8 || ++chunks>4096)throw std::runtime_error("Invalid chunk count or boundary");const auto h=read(in,offset,8);const auto length=std::uint64_t(dword(h,4)),start=offset+8;if(length>result.fileBytes-start)throw std::runtime_error("Truncated RIFF chunk");
            if(label(h,0,4)=="LIST")
            {
                if(length<4)throw std::runtime_error("Empty SF2 LIST");const auto list=label(read(in,start,4),0,4);const bool known=list=="INFO" || list=="sdta" || list=="pdta";if(known && !lists.insert(list).second)throw std::runtime_error("Duplicate SF2 LIST");
                for(std::uint64_t at=start+4;at<start+length;)
                {
                    if(stop.stop_requested()){result.status={Sf2Error::cancelled,"SF2 inspection cancelled"};return result;}
                    if(start+length-at<8 || ++chunks>4096)throw std::runtime_error("Invalid SF2 subchunk");const auto sub=read(in,at,8);const auto size=std::uint64_t(dword(sub,4)),payload=at+8;const auto tag=label(sub,0,4);if(size>start+length-payload)throw std::runtime_error("Truncated SF2 subchunk");
                    const auto key=list+"/"+tag;
                    if((list=="INFO" && (tag=="ifil" || tag=="INAM" || tag=="IENG" || tag=="ICMT")) || list=="pdta")
                    {
                        if(size>4*1024*1024 || metadataBytes+size>16*1024*1024)throw std::runtime_error("SF2 metadata budget exceeded");metadataBytes+=static_cast<std::size_t>(size);if(!metadata.emplace(key,read(in,payload,static_cast<std::size_t>(size))).second)throw std::runtime_error("Duplicate SF2 metadata chunk");
                    }
                    else if(list=="sdta" && tag=="smpl"){if(result.samplePoints)throw std::runtime_error("Invalid sample pool");result.samplePoints=size/2;sampleBytes=size;}
                    at=payload+size+(size&1);if(at>start+length)throw std::runtime_error("Invalid subchunk alignment");
                }
            }
            offset=start+length+(length&1);if(offset>result.fileBytes)throw std::runtime_error("Invalid RIFF alignment");
        }
        if(lists.size()!=3 || !metadata.contains("INFO/ifil") || metadata.at("INFO/ifil").size()!=4)throw std::runtime_error("Missing INFO, sdta, pdta or version");
        if(word(metadata.at("INFO/ifil"),0)!=2 && word(metadata.at("INFO/ifil"),0)!=3){result.status={Sf2Error::unsupported,"Inspection supports uncompressed SF2; other versions remain unchanged"};return result;}
        const auto info=[&](const char* key){const auto i=metadata.find(std::string("INFO/")+key);return i==metadata.end()?std::string{}:label(i->second,0,i->second.size());};result.name=info("INAM");result.author=info("IENG");result.description=info("ICMT");
        const auto table=[&](const char* key,std::size_t record,std::size_t minimum)->const Data&{const auto i=metadata.find(std::string("pdta/")+key);if(i==metadata.end() || i->second.size()%record || i->second.size()<minimum*record || i->second.size()/record>65536)throw std::runtime_error("Missing or invalid HYDRA table");return i->second;};
        const auto& ph=table("phdr",38,2);const auto& pb=table("pbag",4,2);const auto& pm=table("pmod",10,1);const auto& pg=table("pgen",4,2);const auto& inst=table("inst",22,2);const auto& ib=table("ibag",4,2);const auto& im=table("imod",10,1);const auto& ig=table("igen",4,2);const auto& sh=table("shdr",46,2);
        result.hasModulators=pm.size()>10 || im.size()>10;
        if(label(ph,ph.size()-38,20)!="EOP" || label(inst,inst.size()-22,20)!="EOI" || label(sh,sh.size()-46,20)!="EOS")throw std::runtime_error("Missing SF2 terminal header");
        if(word(pb,pb.size()-4)!=pg.size()/4-1 || word(ib,ib.size()-4)!=ig.size()/4-1 || word(pb,pb.size()-2)!=pm.size()/10-1 || word(ib,ib.size()-2)!=im.size()/10-1 || word(ph,ph.size()-38+24)!=pb.size()/4-1 || word(inst,inst.size()-2)!=ib.size()/4-1)throw std::runtime_error("Invalid terminal HYDRA indices");
        for(std::size_t i=0;i+46<sh.size();i+=46)
        {
            Sf2InspectedSample s;s.name=label(sh,i,20);s.start=dword(sh,i+20);s.end=dword(sh,i+24);s.loopStart=dword(sh,i+28);s.loopEnd=dword(sh,i+32);s.sampleRate=dword(sh,i+36);s.rootKey=sh[i+40];s.correction=static_cast<std::int8_t>(sh[i+41]);s.link=word(sh,i+42);s.type=word(sh,i+44);
            if(s.start>=s.end || !s.sampleRate || (!(s.type&0x8000) && s.end>((s.type&0x10)?sampleBytes:result.samplePoints)))throw std::runtime_error("Invalid sample header bounds");if((s.type&6) && s.link>=int(sh.size()/46-1))throw std::runtime_error("Invalid stereo sample link");result.samples.push_back(std::move(s));
        }
        const auto generators=[&](const Data& bags,const Data& mods,const Data& gens,std::size_t bag)
        {
            if(bag+1>=bags.size()/4)throw std::runtime_error("Bag reference outside table");const auto begin=word(bags,bag*4),end=word(bags,(bag+1)*4),modBegin=word(bags,bag*4+2),modEnd=word(bags,(bag+1)*4+2);if(begin>end || end>gens.size()/4-1 || modBegin>modEnd || modEnd>mods.size()/10-1)throw std::runtime_error("Generator/modulator index outside table");
            std::vector<Sf2Generator> values;for(std::size_t n=begin;n<end;++n){const int kind=word(gens,n*4);const auto raw=word(gens,n*4+2);const int amount=(kind==43 || kind==44 || kind==41 || kind==53)?int(raw):int(static_cast<std::int16_t>(raw));values.push_back({kind,amount});if(!supported(kind))result.unsupportedGenerators.push_back(kind);}return values;
        };
        for(std::size_t i=0;i+22<inst.size();i+=22)
        {
            result.instruments.push_back(label(inst,i,20));const auto begin=word(inst,i+20),end=word(inst,i+42);if(begin>end || end>ib.size()/4-1)throw std::runtime_error("Invalid instrument bag reference");
            for(std::size_t bag=begin;bag<end;++bag){Sf2InspectedZone z;z.instrument=i/22;z.generators=generators(ib,im,ig,bag);z.global=z.generators.empty() || z.generators.back().kind!=53;if(!z.global){z.sample=static_cast<std::size_t>(z.generators.back().amount);if(z.sample>=result.samples.size())throw std::runtime_error("Instrument references invalid sample");}else if(bag!=begin)throw std::runtime_error("Only first instrument zone may be global");result.zones.push_back(std::move(z));}
        }
        for(std::size_t i=0;i+38<ph.size();i+=38)
        {
            Sf2InspectedPreset p;p.name=label(ph,i,20);p.program=word(ph,i+20);p.bank=word(ph,i+22);const auto begin=word(ph,i+24),end=word(ph,i+62);if(begin>end || end>pb.size()/4-1)throw std::runtime_error("Invalid preset bag reference");
            for(std::size_t bag=begin;bag<end;++bag){Sf2InspectedPresetZone z;z.generators=generators(pb,pm,pg,bag);if(!z.generators.empty() && z.generators.back().kind==41){z.instrument=z.generators.back().amount;if(z.instrument<0 || z.instrument>=int(result.instruments.size()))throw std::runtime_error("Preset references invalid instrument");p.instruments.push_back(static_cast<std::size_t>(z.instrument));}else if(bag!=begin)throw std::runtime_error("Only first preset zone may be global");p.zones.push_back(std::move(z));}result.presets.push_back(std::move(p));
        }
        std::sort(result.unsupportedGenerators.begin(),result.unsupportedGenerators.end());result.unsupportedGenerators.erase(std::unique(result.unsupportedGenerators.begin(),result.unsupportedGenerators.end()),result.unsupportedGenerators.end());return result;
    }
    catch(const std::bad_alloc&){result.status={Sf2Error::limit,"SF2 inspection metadata memory limit exceeded"};}
    catch(const std::exception& e){result.status={Sf2Error::invalidRiff,e.what()};}
    return result;
}
}
