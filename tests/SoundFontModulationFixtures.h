#pragma once
#include "SoundFontFixtures.h"
#include <optional>
#include <algorithm>
#include <stdexcept>
namespace sfModFixtures
{
using sfFixtures::Data;using sfFixtures::number;using sfFixtures::text;using sfFixtures::append;
inline Data table(const Data& b,const std::string& tag)
{
    auto it=std::search(b.begin(),b.end(),tag.begin(),tag.end());if(it==b.end())throw std::runtime_error("Missing fixture table");
    const auto at=std::size_t(it-b.begin());std::size_t size=0;for(int n=0;n<4;++n)size|=std::size_t(b.at(at+4+n))<<(n*8);
    return {b.begin()+at+8,b.begin()+at+8+size};
}
inline Data font(const std::filesystem::path& source,bool compressed=false,std::optional<int> instrumentGlobal={},std::optional<int> instrumentLocal={},std::optional<int> presetGlobal={},std::optional<int> presetLocal={})
{
    const auto original=sfFixtures::font(compressed,source);
    Data ph,pb,pg,pm,inst,ib,ig,im;
    auto mod=[](Data& b,int amount){number(b,0x81,2);number(b,6,2);number(b,std::uint16_t(amount),2);number(b,0,4);};
    auto ibag=[&](std::optional<int> amount){number(ib,unsigned(ig.size()/4),2);number(ib,unsigned(im.size()/10),2);if(amount)mod(im,*amount);};
    for(int i=0;i<2;++i)
    {
        text(inst,i?"Explicit opt out":"Controlled tone",20);number(inst,unsigned(ib.size()/4),2);
        if(!i && instrumentGlobal)ibag(instrumentGlobal);
        ibag(i?std::optional<int>(0):instrumentLocal);
        auto gen=[&](int op,int value){number(ig,op,2);number(ig,std::uint16_t(value),2);};
        gen(54,1);gen(58,60);gen(38,-6773);gen(24,-800);gen(23,-12000);gen(53,i);
    }
    text(inst,"EOI",20);number(inst,unsigned(ib.size()/4),2);ibag({});number(ig,0,4);im.resize(im.size()+10);
    auto pbag=[&](std::optional<int> amount){number(pb,unsigned(pg.size()/4),2);number(pb,unsigned(pm.size()/10),2);if(amount)mod(pm,*amount);};
    for(int i=0;i<2;++i)
    {
        text(ph,i?"No wheel vibrato":"Wheel vibrato",20);number(ph,i,2);number(ph,0,2);number(ph,unsigned(pb.size()/4),2);number(ph,0,4);number(ph,0,4);number(ph,0,4);
        if(!i && presetGlobal)pbag(presetGlobal);
        pbag(i?std::optional<int>{}:presetLocal);number(pg,41,2);number(pg,i,2);
    }
    text(ph,"EOP",20);number(ph,0,4);number(ph,unsigned(pb.size()/4),2);number(ph,0,4);number(ph,0,4);number(ph,0,4);pbag({});number(pg,0,4);pm.resize(pm.size()+10);
    Data pd;for(const auto& [tag,b]:std::vector<std::pair<std::string,Data>>{{"phdr",ph},{"pbag",pb},{"pmod",pm},{"pgen",pg},{"inst",inst},{"ibag",ib},{"imod",im},{"igen",ig},{"shdr",table(original,"shdr")}})append(pd,sfFixtures::chunk(tag,b));
    Data version;number(version,compressed?3:2,2);number(version,1,2);Data body;text(body,"sfbk",4);append(body,sfFixtures::list("INFO",sfFixtures::chunk("ifil",version)));append(body,sfFixtures::list("sdta",sfFixtures::chunk("smpl",table(original,"smpl"))));append(body,sfFixtures::list("pdta",pd));return sfFixtures::chunk("RIFF",body);
}
}
