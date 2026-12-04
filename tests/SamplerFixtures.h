#pragma once
#include <opendaw/engine/SamplerSynth.h>
#include <bit>
#include <cmath>
#include <fstream>
#include <numbers>
namespace samplerqa
{
inline void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline std::shared_ptr<opendaw::engine::WaveData> tone(unsigned rate=48000,unsigned channels=1,unsigned frames=96000)
{
    auto a=std::make_shared<opendaw::engine::WaveData>();a->sampleRate=rate;a->channels=channels;a->frames=frames;a->samples.resize(static_cast<std::size_t>(frames)*channels);
    for(unsigned f=0;f<frames;++f)for(unsigned ch=0;ch<channels;++ch)a->samples[f*channels+ch]=static_cast<float>(.1*std::sin(2*std::numbers::pi*220*f/rate))*(ch?-.5f:1.0f);return a;
}
inline opendaw::model::SamplerSettings settings(const opendaw::engine::WaveData& a,const std::filesystem::path& path)
{opendaw::model::SamplerSettings s;const auto p=std::filesystem::absolute(path).u8string();s.path.assign(p.begin(),p.end());s.frames=a.frames;s.sampleRate=a.sampleRate;s.channels=a.channels;s.loopEnd=s.frames;return s;}
inline void wave(const std::filesystem::path& path,const opendaw::engine::WaveData& a,unsigned bits=32,bool ieee=true)
{
    std::ofstream o(path,std::ios::binary|std::ios::trunc);auto put=[&](std::uint64_t n,unsigned bytes){for(unsigned i=0;i<bytes;++i)o.put(static_cast<char>(n>>(8*i)));};const auto size=static_cast<unsigned>(a.frames*a.channels*bits/8);
    o.write("RIFF",4);put(36+size,4);o.write("WAVEfmt ",8);put(16,4);put(ieee?3:1,2);put(a.channels,2);put(a.sampleRate,4);put(a.sampleRate*a.channels*bits/8,4);put(a.channels*bits/8,2);put(bits,2);o.write("data",4);put(size,4);
    for(float x:a.samples){if(ieee)put(bits==32?std::bit_cast<std::uint32_t>(x):std::bit_cast<std::uint64_t>(static_cast<double>(x)),bits/8);else if(bits==8)put(static_cast<unsigned>((x+1)*128),1);else put(static_cast<std::uint64_t>(static_cast<std::int64_t>(std::round(x*static_cast<double>((std::uint64_t{1}<<(bits-1))-1)))),bits/8);}
    check(static_cast<bool>(o),"write WAV fixture");
}
inline double frequency(opendaw::instruments::InternalInstrument& synth,unsigned samples=24000,unsigned rate=48000)
{int crosses=0;float previous=0;for(unsigned i=0;i<samples+1024;++i){auto x=synth.render()[0];if(i>=1024 && previous<=0 && x>0)++crosses;previous=x;}return static_cast<double>(crosses)*rate/samples;}
}
