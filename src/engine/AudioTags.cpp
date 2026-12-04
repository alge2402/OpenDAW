#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/model/NumberParsing.h>
#include "AudioTags.h"
#include <opendaw/model/Diagnostics.h>
#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <span>
#include <vector>
namespace opendaw::engine
{
namespace
{
constexpr std::size_t maxTag=8*1024*1024,maxText=4096;
std::atomic<std::uint64_t> violations{};
using Bytes=std::vector<unsigned char>;
std::uint32_t be(const unsigned char* p,unsigned n=4){std::uint32_t value=0;for(unsigned i=0;i<n;++i)value=(value<<8)|p[i];return value;}
std::uint32_t le(const unsigned char* p){return p[0]|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);}
bool sync(const unsigned char* p,std::uint32_t& value){value=0;for(unsigned n=0;n<4;++n){if(p[n]&128)return false;value=(value<<7)|p[n];}return true;}
void append(std::string& text,std::uint32_t cp)
{
    if(cp<32 || cp==127)cp=' ';
    if(cp<128)text.push_back(char(cp));else if(cp<2048){text.push_back(char(0xc0|(cp>>6)));text.push_back(char(0x80|(cp&63)));}
    else if(cp<65536){text.push_back(char(0xe0|(cp>>12)));text.push_back(char(0x80|((cp>>6)&63)));text.push_back(char(0x80|(cp&63)));}
    else {text.push_back(char(0xf0|(cp>>18)));text.push_back(char(0x80|((cp>>12)&63)));text.push_back(char(0x80|((cp>>6)&63)));text.push_back(char(0x80|(cp&63)));}
}
std::string decode(std::span<const unsigned char> data,unsigned encoding)
{
    if(data.empty())return {};
    std::string result;result.reserve(std::min(maxText,data.size()));
    if(encoding==3)
    {
        auto count=std::find(data.begin(),data.end(),0)-data.begin();if(count>std::ptrdiff_t(maxText))return {};
        const auto* text=reinterpret_cast<const char*>(data.data());if(!juce::CharPointer_UTF8::isValidString(text,int(count)))return {};
        result.assign(text,std::size_t(count));for(auto& c:result)if(static_cast<unsigned char>(c)<32 || c==127)c=' ';
    }
    else if(encoding==0){for(auto cp:data){if(!cp)break;if(result.size()+2>maxText)break;append(result,cp);}}
    else if(encoding==1 || encoding==2)
    {
        bool big=encoding==2;std::size_t offset=0;
        if(data.size()>=2 && data[0]==255 && data[1]==254){big=false;offset=2;}else if(data.size()>=2 && data[0]==254 && data[1]==255){big=true;offset=2;}else if(encoding==1)return {};
        const auto word=[&](std::size_t n){return big?(std::uint32_t(data[n])<<8)|data[n+1]:data[n]|(std::uint32_t(data[n+1])<<8);};
        while(offset+1<data.size() && result.size()+4<=maxText)
        {
            auto cp=word(offset);offset+=2;if(!cp)break;
            if(cp>=0xd800 && cp<=0xdbff){if(offset+1>=data.size())return {};const auto low=word(offset);offset+=2;if(low<0xdc00 || low>0xdfff)return {};cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);}
            else if(cp>=0xdc00 && cp<=0xdfff)return {};append(result,cp);
        }
    }
    while(!result.empty() && result.back()==' ')result.pop_back();const auto first=result.find_first_not_of(' ');return first==std::string::npos?std::string{}:result.substr(first);
}
void assign(AudioTags& tags,const std::string& id,std::string value)
{
    if(value.empty())return;tags.present=true;
    if(id=="TITLE" || id=="INAM" || id=="TIT2" || id=="TT2")tags.title=std::move(value);
    else if(id=="ARTIST" || id=="IART" || id=="TPE1" || id=="TP1")tags.artist=std::move(value);
    else if(id=="ALBUM" || id=="IPRD" || id=="TALB" || id=="TAL")tags.album=std::move(value);
    else if(id=="GENRE" || id=="IGNR" || id=="TCON" || id=="TCO")tags.genre=std::move(value);
    else if(id=="DATE" || id=="YEAR" || id=="ICRD" || id=="TYER" || id=="TDRC" || id=="TYE")tags.year=std::move(value);
    else if(id=="COMMENT" || id=="DESCRIPTION" || id=="ICMT")tags.comment=std::move(value);
    else if(id=="KEY" || id=="INITIALKEY" || id=="TKEY" || id=="TKE"){if(value.size()<=32)tags.key=std::move(value);}
    else if(id=="BPM" || id=="TBPM" || id=="TBP"){double bpm{};if(model::parseNumber(value,bpm) && std::isfinite(bpm) && bpm>=20 && bpm<=400)tags.bpm=bpm;}
}
Bytes unsync(std::span<const unsigned char> data)
{Bytes result;result.reserve(data.size());for(std::size_t n=0;n<data.size();++n){result.push_back(data[n]);if(data[n]==255 && n+1<data.size() && data[n+1]==0)++n;}return result;}
void id3(AudioTags& tags,std::span<const unsigned char> data)
{
    if(data.size()<10 || std::memcmp(data.data(),"ID3",3))return;const unsigned version=data[3],flags=data[5];std::uint32_t size{};
    if(version<2 || version>4 || !sync(data.data()+6,size) || size>maxTag || size>data.size()-10){tags.limited=true;return;}
    auto frames=data.subspan(10,size);Bytes clean;
    if(version<4 && (flags&128)){clean=unsync(frames);frames=clean;}
    std::size_t offset=0;
    if(version==2 && (flags&64)){tags.limited=true;return;}
    if(version>=3 && (flags&64))
    {
        if(frames.size()<4)return;std::uint32_t extended{};if(version==4){if(!sync(frames.data(),extended))return;}else extended=be(frames.data())+4;
        if(extended<4 || extended>frames.size())return;offset=extended;
    }
    for(unsigned frame=0;frame<512;++frame)
    {
        const unsigned header=version==2?6:10,idLength=version==2?3:4;if(offset+header>frames.size() || !frames[offset])break;
        const auto* p=frames.data()+offset;bool valid=true;for(unsigned n=0;n<idLength;++n)if((p[n]<'A' || p[n]>'Z') && (p[n]<'0' || p[n]>'9'))valid=false;if(!valid)break;
        std::uint32_t length{};if(version==4){if(!sync(p+4,length))break;}else length=be(p+idLength,version==2?3:4);
        offset+=header;if(length>frames.size()-offset)break;auto payload=frames.subspan(offset,length);offset+=length;
        const std::string id(reinterpret_cast<const char*>(p),idLength);if(id!="TCON" && id!="TCO" && id!="TYER" && id!="TDRC" && id!="TYE" && id!="TIT2" && id!="TPE1" && id!="TALB" && id!="TBPM" && id!="TKEY" && id!="TT2" && id!="TP1" && id!="TAL" && id!="TBP" && id!="TKE")continue;
        const unsigned format=version==2?0:p[9];if((version==3 && (format&0xc0)) || (version==4 && (format&0x0c))){tags.limited=true;continue;}
        if((version==3 && (format&0x20)) || (version==4 && (format&0x40))){if(payload.empty())continue;payload=payload.subspan(1);}
        if(version==4 && (format&1)){if(payload.size()<4)continue;payload=payload.subspan(4);}
        Bytes decoded;if(version==4 && ((flags&128) || (format&2))){decoded=unsync(payload);payload=decoded;}
        if(!payload.empty())assign(tags,id,decode(payload.subspan(1),payload[0]));
    }
}
class Input
{
public:
    Input(const std::filesystem::path& path,std::stop_token stop):file_(path,std::ios::binary),stop_(stop){std::error_code ec;size=std::filesystem::file_size(path,ec);if(ec)size=0;}
    bool read(std::uint64_t offset,std::span<unsigned char> target)
    {
        if(stop_.stop_requested() || offset>size || target.size()>size-offset)return false;file_.clear();file_.seekg(std::streamoff(offset));if(!file_)return false;
        std::size_t done=0;while(done<target.size()){if(stop_.stop_requested())return false;const auto count=std::min(std::size_t{65536},target.size()-done);if(!file_.read(reinterpret_cast<char*>(target.data()+done),std::streamsize(count)))return false;done+=count;}return true;
    }
    std::uint64_t size{};
private:std::ifstream file_;std::stop_token stop_;
};
void riff(AudioTags& tags,Input& input)
{
    std::uint64_t at=12;std::size_t consumed=0;
    for(unsigned count=0;count<4096 && at+8<=input.size;++count)
    {
        std::array<unsigned char,8> header{};if(!input.read(at,header))break;const auto length=le(header.data()+4);at+=8;if(length>input.size-at)break;
        if((!std::memcmp(header.data(),"LIST",4) || !std::memcmp(header.data(),"id3 ",4) || !std::memcmp(header.data(),"ID3 ",4)) && length>=4)
        {
            if(length>maxTag-consumed){tags.limited=true;}else{
                Bytes data(length);if(!input.read(at,data))break;consumed+=length;
                if(!std::memcmp(header.data(),"LIST",4) && !std::memcmp(data.data(),"INFO",4))for(std::size_t n=4;n+8<=data.size();)
                {const std::string name(reinterpret_cast<const char*>(data.data()+n),4);const auto bytes=le(data.data()+n+4);n+=8;if(bytes>data.size()-n)break;auto text=decode(std::span(data).subspan(n,bytes),3);if(text.empty())text=decode(std::span(data).subspan(n,bytes),0);assign(tags,name,std::move(text));n+=bytes+(bytes&1u);}
                else id3(tags,data);
            }
        }
        at+=std::uint64_t(length)+(length&1u);
    }
}
void flac(AudioTags& tags,Input& input)
{
    std::uint64_t at=4;std::size_t consumed=0;
    for(unsigned count=0;count<4096 && at+4<=input.size;++count)
    {
        std::array<unsigned char,4> header{};if(!input.read(at,header))break;const auto length=be(header.data()+1,3);at+=4;if(length>input.size-at)break;
        if((header[0]&127)==4)
        {
            if(length>maxTag-consumed){tags.limited=true;break;}Bytes data(length);if(!input.read(at,data) || data.size()<8)break;consumed+=length;
            const auto vendor=le(data.data());if(vendor>data.size()-8)break;std::size_t n=4+vendor;const auto entries=le(data.data()+n);n+=4;if(entries>10000){tags.limited=true;break;}
            for(std::uint32_t entry=0;entry<entries && n+4<=data.size();++entry){const auto bytes=le(data.data()+n);n+=4;if(bytes>data.size()-n)break;const auto text=std::span(data).subspan(n,bytes);n+=bytes;const auto equal=std::find(text.begin(),text.end(),'=');if(equal==text.end() || equal-text.begin()>32)continue;
                std::string key(reinterpret_cast<const char*>(text.data()),std::size_t(equal-text.begin()));for(auto& c:key)if(c>='a' && c<='z')c=char(c-'a'+'A');assign(tags,key,decode(text.subspan(std::size_t(equal-text.begin()+1)),3));}
        }
        at+=length;if(header[0]&128)break;
    }
}
}
std::uint64_t audioTagIoThreadViolations() noexcept{return violations.load();}
AudioTags readAudioTags(const std::filesystem::path& path,std::stop_token stop) noexcept
{
    if(diagnostics::isRealtimeThread()){++violations;return {};}
    try
    {
        const auto sourcePin=model::DirectoryAccess::pinRead(path);
        AudioTags tags;Input input(path,stop);std::array<unsigned char,12> header{};if(!input.read(0,header))return tags;
        if(!std::memcmp(header.data(),"RIFF",4) && !std::memcmp(header.data()+8,"WAVE",4))riff(tags,input);
        else if(!std::memcmp(header.data(),"fLaC",4))flac(tags,input);
        else
        {
            if(!std::memcmp(header.data(),"ID3",3)){std::uint32_t size{};if(sync(header.data()+6,size) && size<=maxTag && size<=input.size-10){Bytes data(size+10);if(input.read(0,data))id3(tags,data);}else tags.limited=true;}
            if(input.size>=128){std::array<unsigned char,128> legacy{};if(input.read(input.size-128,legacy) && !std::memcmp(legacy.data(),"TAG",3)){if(tags.title.empty())assign(tags,"TITLE",decode(std::span(legacy).subspan(3,30),0));if(tags.artist.empty())assign(tags,"ARTIST",decode(std::span(legacy).subspan(33,30),0));if(tags.album.empty())assign(tags,"ALBUM",decode(std::span(legacy).subspan(63,30),0));}}
        }
        return tags;
    }
    catch(...){return {};}
}
}
