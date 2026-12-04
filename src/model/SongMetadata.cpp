#include <opendaw/model/SongMetadata.h>
#include <algorithm>
#include <cstring>
namespace opendaw::model
{
std::array<std::string*,songMetadataFieldCount> metadataFields(SongMetadata& m) noexcept
{return {&m.title,&m.artist,&m.album,&m.albumArtist,&m.date,&m.genre,&m.trackNumber,&m.discNumber,&m.composer,&m.comment,&m.copyright,&m.isrc};}
std::array<const std::string*,songMetadataFieldCount> metadataFields(const SongMetadata& m) noexcept
{return {&m.title,&m.artist,&m.album,&m.albumArtist,&m.date,&m.genre,&m.trackNumber,&m.discNumber,&m.composer,&m.comment,&m.copyright,&m.isrc};}
namespace
{
bool text(const std::string& s,bool multiline) noexcept
{
    for(std::size_t i=0;i<s.size();)
    {
        const auto first=static_cast<unsigned char>(s[i++]);
        if(first<32 || first==127){if(multiline && (first==9 || first==10 || first==13))continue;return false;}
        if(first<128)continue;
        const int extra=first>=0xc2 && first<=0xdf?1:first>=0xe0 && first<=0xef?2:first>=0xf0 && first<=0xf4?3:-1;
        if(extra<0 || i+extra>s.size())return false;std::uint32_t code=first&(0x7f>>(extra+1));
        for(int j=0;j<extra;++j){const auto c=static_cast<unsigned char>(s[i++]);if((c&0xc0)!=0x80)return false;code=(code<<6)|(c&0x3f);}
        if((extra==1 && code<0x80)||(extra==2 && code<0x800)||(extra==3 && code<0x10000)||code>0x10ffff||(code>=0xd800 && code<=0xdfff)||(code>=0x80 && code<=0x9f))return false;
    }
    return true;
}
bool number(const std::string& s) noexcept
{
    if(s.empty())return true;bool slash=false,digit=false;
    for(char c:s){if(c=='/' && !slash && digit){slash=true;digit=false;}else if(c>='0' && c<='9')digit=true;else return false;}
    return digit && s.size()<=32;
}
std::uint32_t big(const std::uint8_t* p){return (std::uint32_t(p[0])<<24)|(std::uint32_t(p[1])<<16)|(std::uint32_t(p[2])<<8)|p[3];}
bool dimensions(unsigned w,unsigned h){return w && h && w<=4096 && h<=4096 && std::uint64_t(w)*h<=16*1024*1024;}
std::uint32_t crc(std::span<const std::uint8_t> bytes)
{
    std::uint32_t v=0xffffffffu;for(auto b:bytes){v^=b;for(int j=0;j<8;++j)v=(v>>1)^(0xedb88320u&std::uint32_t(-std::int32_t(v&1)));}return ~v;
}
}
bool validSongMetadata(const SongMetadata& m) noexcept
{
    std::size_t total=0;const auto fields=metadataFields(m);
    for(std::size_t i=0;i<fields.size();++i){const auto& s=*fields[i];if(s.size()>(i==9?maxMetadataCommentBytes:maxMetadataFieldBytes)||!text(s,i==9))return false;total+=s.size();}
    if(total>maxSongMetadataBytes || m.date.size()>64 || !number(m.trackNumber) || !number(m.discNumber))return false;
    if(!m.isrc.empty())
    {
        if(m.isrc.size()!=12)return false;
        for(std::size_t i=0;i<12;++i){const char c=m.isrc[i];const bool alpha=c>='A' && c<='Z',digit=c>='0' && c<='9';if(!(i<2?alpha:i<5?alpha||digit:digit))return false;}
    }
    return !m.cover || (m.cover->data().size()<=maxCoverBytes && dimensions(m.cover->width(),m.cover->height()));
}
bool SongMetadata::operator==(const SongMetadata& other) const
{
    const auto a=metadataFields(*this),b=metadataFields(other);for(std::size_t i=0;i<a.size();++i)if(*a[i]!=*b[i])return false;
    return cover==other.cover || (cover && other.cover && *cover==*other.cover);
}
bool emptySongMetadata(const SongMetadata& m) noexcept
{if(m.cover)return false;for(auto* field:metadataFields(m))if(!field->empty())return false;return true;}
std::size_t metadataBytes(const SongMetadata& m) noexcept
{std::size_t n=0;for(auto* field:metadataFields(m))n+=field->capacity();if(m.cover)n+=m.cover->data().capacity()+m.cover->mime().capacity();return n;}
std::shared_ptr<const CoverImage> makeCoverImage(std::vector<std::uint8_t> bytes)
{
    if(bytes.empty() || bytes.size()>maxCoverBytes)return {};unsigned width=0,height=0,depth=24,colors=0,colorType=0;std::string mime;
    constexpr unsigned char png[]{137,80,78,71,13,10,26,10};
    if(bytes.size()>=33 && std::memcmp(bytes.data(),png,8)==0)
    {
        bool header=false,data=false,end=false;std::size_t at=8;
        while(at+12<=bytes.size())
        {
            const auto n=big(bytes.data()+at);if(n>bytes.size()-at-12)return {};
            const auto* kind=bytes.data()+at+4;
            if(crc(std::span(bytes.data()+at+4,std::size_t(n)+4))!=big(bytes.data()+at+8+n))return {};
            if(!header){if(n!=13 || std::memcmp(kind,"IHDR",4))return {};width=big(kind+4);height=big(kind+8);if(!dimensions(width,height))return {};const auto bits=kind[12];colorType=kind[13];if(kind[14] || kind[15] || kind[16]>1)return {};if(colorType!=0 && colorType!=2 && colorType!=3 && colorType!=4 && colorType!=6)return {};if(bits!=1 && bits!=2 && bits!=4 && bits!=8 && bits!=16)return {};if((colorType==2 || colorType==4 || colorType==6) && bits<8)return {};if(colorType==3 && bits==16)return {};depth=bits*(colorType==2?3:colorType==4?2:colorType==6?4:1);header=true;}
            else if(!std::memcmp(kind,"IHDR",4))return {};
            if(!std::memcmp(kind,"IDAT",4))data=true;
            if(!std::memcmp(kind,"PLTE",4)){if(!n || n%3 || n>768)return {};if(colorType==3)colors=n/3;}
            if(!std::memcmp(kind,"IEND",4)){if(n || at+12!=bytes.size())return {};end=true;break;}
            at+=std::size_t(n)+12;
        }
        if(!header || !data || !end || (colorType==3 && !colors))return {};mime="image/png";
    }
    else if(bytes.size()>=12 && bytes[0]==0xff && bytes[1]==0xd8 && bytes[bytes.size()-2]==0xff && bytes.back()==0xd9)
    {
        std::size_t at=2;bool scan=false;
        while(at+4<=bytes.size())
        {
            if(bytes[at++]!=0xff)return {};while(at<bytes.size() && bytes[at]==0xff)++at;if(at>=bytes.size())return {};const auto marker=bytes[at++];
            if(marker==0xda){scan=true;break;}if(marker==0xd9 || marker==0 || marker==0xd8)return {};
            if(marker>=0xd0 && marker<=0xd7)continue;
            if(at+2>bytes.size())return {};const auto n=(unsigned(bytes[at])<<8)|bytes[at+1];if(n<2 || n>bytes.size()-at)return {};
            if(marker==0xc0 || marker==0xc1 || marker==0xc2){if(n<8 || bytes[at+2]!=8 || !bytes[at+7] || bytes[at+7]>4)return {};height=(unsigned(bytes[at+3])<<8)|bytes[at+4];width=(unsigned(bytes[at+5])<<8)|bytes[at+6];depth=8*bytes[at+7];if(!dimensions(width,height))return {};}
            at+=n;
        }
        if(!scan || !dimensions(width,height))return {};mime="image/jpeg";
    }
    else return {};
    auto cover=std::shared_ptr<CoverImage>(new CoverImage);cover->bytes_=std::move(bytes);cover->mime_=std::move(mime);cover->width_=width;cover->height_=height;cover->depth_=depth;cover->colors_=colors;return cover;
}
}
