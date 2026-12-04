#pragma once
#include <filesystem>
#include <fstream>
#include <vector>
#include <bit>
#include <cstdint>
#include <stdexcept>

namespace fixtures
{
inline void put(std::ostream& out,std::uint64_t value,unsigned bytes)
{for(unsigned i=0;i<bytes;++i)out.put(static_cast<char>((value>>(i*8))&255));}
inline void wave(const std::filesystem::path& path,unsigned rate,unsigned channels,const std::vector<float>& data,unsigned bits=32,bool floating=true)
{
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    const auto bytes=data.size()*(bits/8);out.write("RIFF",4);put(out,36+bytes+(bytes&1),4);out.write("WAVEfmt ",8);
    put(out,16,4);put(out,floating?3:1,2);put(out,channels,2);put(out,rate,4);put(out,rate*channels*(bits/8),4);put(out,channels*(bits/8),2);put(out,bits,2);
    out.write("data",4);put(out,bytes,4);
    for(auto value:data)
    {
        if(floating){if(bits==32)put(out,std::bit_cast<std::uint32_t>(value),4);else put(out,std::bit_cast<std::uint64_t>(double(value)),8);}
        else if(bits==8)put(out,static_cast<unsigned>((value+1)*128),1);
        else {const auto signedValue=static_cast<std::int64_t>(double(value)*(std::uint64_t{1}<<(bits-1)));put(out,static_cast<std::uint64_t>(signedValue),bits/8);}
    }
    if(bytes&1)out.put(0);
    if(!out)throw std::runtime_error("Could not write WAV fixture");
}
inline std::string utf8(const std::filesystem::path& path)
{const auto text=std::filesystem::absolute(path).u8string();return {reinterpret_cast<const char*>(text.data()),text.size()};}
}
