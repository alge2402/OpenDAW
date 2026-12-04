#pragma once
#include <vector>
#include <array>
#include <cstdint>
#include <string>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <numbers>
namespace sfFixtures
{
using Data=std::vector<std::uint8_t>;
inline void number(Data& b,std::uint32_t n,unsigned bytes){for(unsigned i=0;i<bytes;++i)b.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
inline void text(Data& b,const std::string& s,std::size_t bytes){for(std::size_t i=0;i<bytes;++i)b.push_back(i<s.size()?static_cast<std::uint8_t>(s[i]):0);}
inline void append(Data& a,const Data& b){a.insert(a.end(),b.begin(),b.end());}
inline Data chunk(const std::string& name,Data b){Data out; text(out,name,4);number(out,static_cast<std::uint32_t>(b.size()),4);append(out,b);if(b.size()%2)out.push_back(0);return out;}
inline Data list(const char* kind,Data body){Data out;text(out,kind,4);append(out,body);return chunk("LIST",out);}
inline Data read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
inline void write(const std::filesystem::path& path,const Data& b){std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size());}
inline Data font(bool sf3,const std::filesystem::path& source,int brightBank=1)
{
    Data smpl,sh;std::array<std::uint32_t,2> start{},end{};
    for(int sample=0;sample<2;++sample)
    {
        start[sample]=static_cast<std::uint32_t>(smpl.size()/(sf3?1:2));
        if(sf3)append(smpl,read(source/("tone"+std::to_string(sample)+".ogg")));
        else for(int i=0;i<2400;++i)number(smpl,static_cast<std::uint16_t>(static_cast<std::int16_t>(10000*std::sin(2*std::numbers::pi*(sample+1)*i/100))),2);
        end[sample]=static_cast<std::uint32_t>(smpl.size()/(sf3?1:2));if(!sf3)for(int n=0;n<46;++n)number(smpl,0,2);
        text(sh,"Generated tone",20);number(sh,start[sample],4);number(sh,end[sample],4);number(sh,sf3?0:start[sample],4);number(sh,sf3?2399:start[sample]+2399,4);number(sh,24000,4);number(sh,60,1);number(sh,0,1);number(sh,0,2);number(sh,sf3?0x11:1,2);
    }
    text(sh,"EOS",20);for(int i=0;i<26;++i)sh.push_back(0);
    Data ph,pb,pg,pm(10),ins,ib,ig,im(10);const int presets=130;
    for(int i=0;i<presets;++i)
    {
        const int bank=i<128?0:i==128?brightBank:128,program=i<128?i:i==128?5:0,instrument=i<128?0:i==128?1:2;
        text(ph,i<128?"GM test "+std::to_string(i):i==128?"Bright test":"Drum test",20);number(ph,program,2);number(ph,bank,2);number(ph,i,2);for(int n=0;n<3;++n)number(ph,0,4);
        number(pb,i,2);number(pb,0,2);number(pg,41,2);number(pg,instrument,2);
    }
    text(ph,"EOP",20);number(ph,0,2);number(ph,0,2);number(ph,presets,2);for(int n=0;n<3;++n)number(ph,0,4);number(pb,presets,2);number(pb,0,2);number(pg,0,4);
    int generators=0;
    for(int i=0;i<3;++i)
    {
        text(ins,"Instrument "+std::to_string(i),20);number(ins,i,2);number(ib,generators,2);number(ib,0,2);
        auto gen=[&](int kind,int value){number(ig,kind,2);number(ig,static_cast<std::uint16_t>(value),2);++generators;};
        gen(54,1);gen(58,i==2?36:60);gen(38,-6773);if(i==2)gen(43,36|36<<8);gen(53,i==0?0:1);
    }
    text(ins,"EOI",20);number(ins,3,2);number(ib,generators,2);number(ib,0,2);number(ig,0,4);
    Data pd;append(pd,chunk("phdr",ph));append(pd,chunk("pbag",pb));append(pd,chunk("pmod",pm));append(pd,chunk("pgen",pg));append(pd,chunk("inst",ins));append(pd,chunk("ibag",ib));append(pd,chunk("imod",im));append(pd,chunk("igen",ig));append(pd,chunk("shdr",sh));
    Data info,version;number(version,sf3?3:2,2);number(version,1,2);append(info,chunk("ifil",version));Data body;append(body,list("INFO",info));append(body,list("sdta",chunk("smpl",smpl)));append(body,list("pdta",pd));Data riff;text(riff,"sfbk",4);append(riff,body);return chunk("RIFF",riff);
}
}
