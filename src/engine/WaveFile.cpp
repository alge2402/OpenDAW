#include <opendaw/engine/WaveFile.h>
#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

namespace opendaw::engine
{
namespace
{
std::uint16_t u16(const unsigned char* p){return p[0]|(p[1]<<8);}
std::uint32_t u32(const unsigned char* p){return p[0]|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);}
bool tag(const unsigned char* p,const char* t){return std::memcmp(p,t,4)==0;}
WaveResult fail(MediaError e,const char* text){return {e,text,{}};}
}
std::string waveResourceKey(const std::string& text)
{auto path=std::filesystem::u8path(text);path.make_preferred();const auto bytes=path.u8string();return {bytes.begin(),bytes.end()};}
WaveResult readWaveFile(const std::filesystem::path& path,std::stop_token stop)
{
    try
    {
        std::error_code ec;const auto size=std::filesystem::file_size(path,ec);
        if(ec)return fail(MediaError::io,"WAV-Datei nicht lesbar");
        if(size>128*1024*1024)return fail(MediaError::tooLarge,"WAV-Datei größer als 128 MiB");
        std::ifstream file(path,std::ios::binary);std::array<unsigned char,64> header{};
        if(!file.read(reinterpret_cast<char*>(header.data()),12) || !tag(header.data(),"RIFF") || !tag(header.data()+8,"WAVE"))return fail(MediaError::invalidFormat,"Keine RIFF/WAVE-Datei");
        const std::uint64_t riffEnd=8ULL+u32(header.data()+4);
        if(riffEnd>size || riffEnd<12)return fail(MediaError::invalidFormat,"Abgeschnittene RIFF-Datei");
        unsigned format=0,channels=0,bits=0,alignment=0;std::uint32_t rate=0;std::uint64_t dataOffset=0,dataSize=0;
        std::uint64_t offset=12;
        while(offset+8<=riffEnd)
        {
            if(stop.stop_requested())return fail(MediaError::cancelled,"WAV-Laden abgebrochen");
            file.seekg(static_cast<std::streamoff>(offset));
            if(!file.read(reinterpret_cast<char*>(header.data()),8))return fail(MediaError::io,"WAV-Chunk nicht lesbar");
            const auto length=u32(header.data()+4);const auto payload=offset+8;
            if(length>riffEnd-payload)return fail(MediaError::invalidFormat,"Ungültige WAV-Chunk-Größe");
            if(tag(header.data(),"fmt "))
            {
                if(length<16 || !file.read(reinterpret_cast<char*>(header.data()),std::min<std::uint32_t>(length,40)))return fail(MediaError::invalidFormat,"Ungültiger WAV-fmt-Block");
                format=u16(header.data());channels=u16(header.data()+2);rate=u32(header.data()+4);alignment=u16(header.data()+12);bits=u16(header.data()+14);
                if(format==0xfffe)
                {
                    static constexpr unsigned char guidTail[]{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
                    if(length<40 || u16(header.data()+16)<22 || u16(header.data()+18)!=bits
                        || std::memcmp(header.data()+28,guidTail,12)!=0)return fail(MediaError::unsupported,"WAV-Extensible-Format nicht unterstützt");
                    format=u32(header.data()+24);
                }
            }
            else if(tag(header.data(),"data")){dataOffset=payload;dataSize=length;}
            offset=payload+length+(length&1U);
        }
        if((format!=1 && format!=3) || (channels!=1 && channels!=2) || rate<1 || rate>384000
            || (format==1 && bits!=8 && bits!=16 && bits!=24 && bits!=32)
            || (format==3 && bits!=32 && bits!=64))return fail(MediaError::unsupported,"WAV: PCM 8/16/24/32 oder Float 32/64, Mono/Stereo erforderlich");
        if(!dataOffset || !dataSize || alignment!=channels*(bits/8) || dataSize%alignment)return fail(MediaError::invalidFormat,"Ungültige WAV-Daten");
        const auto frames=dataSize/alignment;
        if(frames>maxWaveDecodedBytes/(channels*sizeof(float)))return fail(MediaError::tooLarge,"WAV benötigt mehr als 64 MiB PCM-Speicher");
        auto result=std::make_shared<WaveData>();result->channels=channels;result->sampleRate=rate;result->frames=frames;result->sourceBytes=size;result->bits=bits;result->format=format==3?"WAV Float":"WAV PCM";
        result->samples.resize(static_cast<std::size_t>(frames*channels));
        file.clear();file.seekg(static_cast<std::streamoff>(dataOffset));std::array<unsigned char,65536> block{};
        const auto bytes=bits/8;std::uint64_t done=0;
        while(done<frames)
        {
            if(stop.stop_requested())return fail(MediaError::cancelled,"WAV-Laden abgebrochen");
            const auto count=std::min<std::uint64_t>(frames-done,block.size()/alignment);
            if(!file.read(reinterpret_cast<char*>(block.data()),static_cast<std::streamsize>(count*alignment)))return fail(MediaError::io,"WAV-Daten abgeschnitten");
            for(std::size_t i=0;i<count*channels;++i)
            {
                const auto* p=block.data()+i*bytes;double value=0;
                if(format==1)
                {
                    if(bits==8)value=(int(p[0])-128)/128.0;
                    else if(bits==16)value=std::bit_cast<std::int16_t>(u16(p))/32768.0;
                    else if(bits==24){auto v=std::int32_t(p[0]|(p[1]<<8)|(p[2]<<16));if(v&0x800000)v-=0x1000000;value=v/8388608.0;}
                    else value=std::bit_cast<std::int32_t>(u32(p))/2147483648.0;
                }
                else if(bits==32)value=std::bit_cast<float>(u32(p));
                else {const auto raw=std::uint64_t(u32(p))|(std::uint64_t(u32(p+4))<<32);value=std::bit_cast<double>(raw);}
                if(!std::isfinite(value))return fail(MediaError::invalidFormat,"WAV enthält NaN/Infinity");
                result->samples[static_cast<std::size_t>(done*channels+i)]=static_cast<float>(std::clamp(value,-1.0,1.0));
            }
            done+=count;
        }
        return {MediaError::none,{},std::move(result)};
    }
    catch(const std::bad_alloc&){return fail(MediaError::tooLarge,"Nicht genug Speicher für WAV");}
    catch(...){return fail(MediaError::io,"WAV-Dateizugriff fehlgeschlagen");}
}
}
