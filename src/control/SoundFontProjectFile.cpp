#include <opendaw/control/SoundFontProjectFile.h>
#include <opendaw/instruments/Sf2Import.h>
#include <opendaw/model/Diagnostics.h>
#include "PresetFiles.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>
namespace opendaw::control
{
namespace
{
using namespace instruments;
using Bytes=std::vector<std::uint8_t>;
constexpr char magic[]="ODSFPR01";
constexpr auto maximumFile=maxSf2EditorPcmBytes+maxSf2OutputBytes+4*1024*1024;
constexpr auto crcTable=[]
{
    std::array<std::uint32_t,256> table{};
    for(unsigned n=0;n<256;++n){auto c=n;for(int bit=0;bit<8;++bit)c=(c>>1)^(0xedb88320u&(0u-(c&1)));table[n]=c;}
    return table;
}();
std::uint32_t crc(std::span<const std::uint8_t> bytes)
{std::uint32_t c=~0u;for(const auto byte:bytes)c=crcTable[(c^byte)&255]^(c>>8);return ~c;}
struct Writer
{
    Bytes bytes;
    void number(std::uint64_t n,unsigned size=4){for(unsigned i=0;i<size;++i)bytes.push_back(static_cast<std::uint8_t>(n>>(8*i)));}
    void text(const std::string& value){number(value.size());bytes.insert(bytes.end(),value.begin(),value.end());}
    void integer(int value){number(static_cast<std::uint32_t>(value));}
};
struct Reader
{
    const Bytes& bytes;std::size_t at{8};
    std::uint64_t number(unsigned size=4){if(size>bytes.size()-at)throw std::runtime_error("Truncated SoundFont project");std::uint64_t n=0;for(unsigned i=0;i<size;++i)n|=std::uint64_t(bytes[at++])<<(8*i);return n;}
    std::size_t count(std::uint64_t maximum){const auto n=number();if(n>maximum)throw std::runtime_error("SoundFont project object limit exceeded");return static_cast<std::size_t>(n);}
    int integer(){return static_cast<std::int32_t>(number());}
    bool boolean(){const auto n=number();if(n>1)throw std::runtime_error("Invalid SoundFont project boolean");return n!=0;}
    std::string text(std::size_t maximum){const auto n=count(maximum);if(n>bytes.size()-at)throw std::runtime_error("Truncated SoundFont project string");std::string s(bytes.begin()+at,bytes.begin()+at+n);at+=n;return s;}
};
void writeZone(Writer& w,const Sf2Zone& z)
{
    w.number(z.id,8);w.number(z.sampleId,8);w.text(z.name);w.number(z.enabled);
    for(int n:{z.keyLow,z.keyHigh,z.velocityLow,z.velocityHigh,z.rootKey,z.coarseTune,z.fineTune,z.attenuation,z.pan})w.integer(n);
    for(auto n:{z.start,z.end,z.loopStart,z.loopEnd})w.number(n,8);w.integer(z.loopMode);
    for(int n:{z.envelope.delay,z.envelope.attack,z.envelope.hold,z.envelope.decay,z.envelope.sustain,z.envelope.release})w.integer(n);
    w.number(z.generators.size());for(const auto& g:z.generators){w.integer(g.kind);w.integer(g.amount);}
}
Sf2Zone readZone(Reader& r)
{
    Sf2Zone z;z.id=r.number(8);z.sampleId=r.number(8);z.name=r.text(255);z.enabled=r.boolean();
    for(auto* n:{&z.keyLow,&z.keyHigh,&z.velocityLow,&z.velocityHigh,&z.rootKey,&z.coarseTune,&z.fineTune,&z.attenuation,&z.pan})*n=r.integer();
    for(auto* n:{&z.start,&z.end,&z.loopStart,&z.loopEnd})*n=r.number(8);z.loopMode=r.integer();
    for(auto* n:{&z.envelope.delay,&z.envelope.attack,&z.envelope.hold,&z.envelope.decay,&z.envelope.sustain,&z.envelope.release})*n=r.integer();
    const auto count=r.count(32);for(std::size_t i=0;i<count;++i){Sf2Generator g;g.kind=r.integer();g.amount=r.integer();z.generators.push_back(g);}return z;
}
bool extension(const std::filesystem::path& path,const char* expected)
{auto text=path.extension().string();std::transform(text.begin(),text.end(),text.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});return text==expected;}
Sf2Status outputPath(const std::filesystem::path& target,const Sf2Project& p,bool replace)
{
    if(target.empty() || !target.is_absolute() || !presetfiles::safeEntry(target.parent_path()))return {Sf2Error::io,"Output needs an existing, non-reparse parent directory"};
    std::error_code ec;const auto exists=std::filesystem::exists(target,ec);if(ec || (exists && (!replace || !presetfiles::safeEntry(target) || !std::filesystem::is_regular_file(target))))return {Sf2Error::io,"Output exists or is unsafe; replacement requires explicit authorization"};
    if(exists)for(const auto& s:p.samples)if(!s.sourcePath.empty()){ec.clear();if(std::filesystem::equivalent(target,std::filesystem::u8path(s.sourcePath),ec) && !ec)return {Sf2Error::io,"An original sample must never be overwritten"};}return {};
}
Sf2Status atomic(const std::filesystem::path& path,const Bytes& bytes,bool replace,std::stop_token stop)
{const auto result=presetfiles::atomicFile(path,bytes,replace,stop);return result.ok()?Sf2Status{}:Sf2Status{result.error==Error::operationCancelled?Sf2Error::cancelled:Sf2Error::io,errorMessage(result.error)};}
}
instruments::Sf2Status writeSoundFontProject(const std::filesystem::path& path,const instruments::Sf2Project& p,bool replace,std::stop_token stop)
{
    if(diagnostics::isRealtimeThread())return {Sf2Error::unsupported,"Project I/O is forbidden in the audio callback"};
    if(!extension(path,".odsfproj"))return {Sf2Error::metadata,"Editing projects use .odsfproj; SF2 export is a separate operation"};
    const auto valid=validateSf2Project(p);if(!valid.ok())return valid;const auto safe=outputPath(path,p,replace);if(!safe.ok())return safe;
    try
    {
        Writer w;w.bytes.assign(magic,magic+8);w.number(p.archive?2:1);w.text(p.name);w.text(p.author);w.text(p.description);w.number(p.nextId,8);w.number(p.samples.size());
        for(const auto& sample:p.samples)
        {
            if(stop.stop_requested())return {Sf2Error::cancelled,"Project save cancelled"};w.number(sample.id,8);w.text(sample.name);w.text(sample.sourcePath);w.number(bool(sample.pcm));
            if(sample.pcm){const auto& pcm=*sample.pcm;w.number(pcm.sampleRate);w.number(pcm.channels);w.number(pcm.frames,8);w.number(pcm.interleaved.size(),8);for(std::size_t i=0;i<pcm.interleaved.size();++i){if((i&8191)==0 && stop.stop_requested())return {Sf2Error::cancelled,"Project save cancelled"};w.number(static_cast<std::uint16_t>(pcm.interleaved[i]),2);}}
        }
        w.number(p.instruments.size());for(const auto& i:p.instruments){w.number(i.id,8);w.text(i.name);w.number(i.zones.size());for(const auto& z:i.zones)writeZone(w,z);}
        w.number(p.presets.size());for(const auto& preset:p.presets){w.number(preset.id,8);w.text(preset.name);w.integer(preset.bank);w.integer(preset.program);w.number(preset.instruments.size());for(auto id:preset.instruments)w.number(id,8);}
        if(p.archive){w.number(p.archive->bytes.size());w.bytes.insert(w.bytes.end(),p.archive->bytes.begin(),p.archive->bytes.end());}
        w.number(crc(w.bytes));if(w.bytes.size()>maximumFile)return {Sf2Error::limit,"Editing project file budget exceeded"};return atomic(path,w.bytes,replace,stop);
    }
    catch(const std::bad_alloc&){return {Sf2Error::limit,"Insufficient memory for editing project"};}
    catch(...){return {Sf2Error::io,"Cannot save SoundFont editing project"};}
}
instruments::Sf2Status readSoundFontProject(const std::filesystem::path& path,instruments::Sf2Project& out,std::stop_token stop)
{
    if(diagnostics::isRealtimeThread())return {Sf2Error::unsupported,"Project I/O is forbidden in the audio callback"};
    try
    {
        if(stop.stop_requested())return {Sf2Error::cancelled,"Project open cancelled"};std::error_code ec;const auto size=std::filesystem::file_size(path,ec);if(ec || !presetfiles::safeEntry(path))return {Sf2Error::io,"Cannot read editing project"};if(size<24 || size>maximumFile)return {Sf2Error::limit,"Editing project file size outside supported limits"};
        Bytes bytes(static_cast<std::size_t>(size));std::ifstream file(path,std::ios::binary);if(!file.read(reinterpret_cast<char*>(bytes.data()),bytes.size()) || std::memcmp(bytes.data(),magic,8))return {Sf2Error::metadata,"Not an OpenDAW SoundFont editing project"};Reader tail{bytes,bytes.size()-4};if(tail.number()!=crc(std::span<const std::uint8_t>{bytes}.first(bytes.size()-4)))return {Sf2Error::metadata,"Editing project checksum mismatch"};
        Reader r{bytes};const auto version=r.number();if(version<1 || version>2)return {Sf2Error::unsupported,"Unsupported SoundFont editing project version"};Sf2Project p;p.name=r.text(255);p.author=r.text(255);p.description=r.text(4095);p.nextId=r.number(8);std::uint64_t totalPcm=0;
        const auto sampleCount=r.count(maxSf2EditorSamples);
        for(std::size_t i=0;i<sampleCount;++i)
        {
            if(stop.stop_requested())return {Sf2Error::cancelled,"Project open cancelled"};Sf2Sample sample;sample.id=r.number(8);sample.name=r.text(255);sample.sourcePath=r.text(model::maxSourcePathBytes);
            if(r.boolean())
            {
                auto pcm=std::make_shared<Sf2Pcm>();pcm->sampleRate=static_cast<std::uint32_t>(r.number());pcm->channels=static_cast<std::uint32_t>(r.number());pcm->frames=r.number(8);const auto count=r.number(8);
                if(pcm->channels<1 || pcm->channels>2 || pcm->frames>maxSf2EditorPcmBytes/2/pcm->channels || count!=pcm->frames*pcm->channels || count>(bytes.size()-r.at)/2 || count*2>maxSf2EditorPcmBytes-totalPcm)throw std::runtime_error("Embedded PCM exceeds bounds");totalPcm+=count*2;pcm->interleaved.resize(static_cast<std::size_t>(count));
                for(std::size_t n=0;n<count;++n){if((n&8191)==0 && stop.stop_requested())return {Sf2Error::cancelled,"Project open cancelled"};const auto value=static_cast<std::int16_t>(r.number(2));pcm->interleaved[n]=value;auto& peak=sample.peaks[std::min<std::size_t>(511,(n/pcm->channels)*512/std::max<std::uint64_t>(1,pcm->frames))];const float v=value/32768.f;peak[0]=std::min(peak[0],v);peak[1]=std::max(peak[1],v);}sample.pcm=std::move(pcm);
            }
            p.samples.push_back(std::move(sample));
        }
        const auto instrumentCount=r.count(maxSf2EditorInstruments);std::size_t totalZones=0;
        for(std::size_t n=0;n<instrumentCount;++n){Sf2Instrument i;i.id=r.number(8);i.name=r.text(255);const auto zones=r.count(maxSf2EditorZones-totalZones);totalZones+=zones;for(std::size_t z=0;z<zones;++z)i.zones.push_back(readZone(r));p.instruments.push_back(std::move(i));}
        const auto presetCount=r.count(maxSf2EditorPresets);
        for(std::size_t n=0;n<presetCount;++n){Sf2Preset preset;preset.id=r.number(8);preset.name=r.text(255);preset.bank=r.integer();preset.program=r.integer();const auto refs=r.count(maxSf2EditorInstruments);for(std::size_t i=0;i<refs;++i)preset.instruments.push_back(r.number(8));p.presets.push_back(std::move(preset));}
        if(version>=2){const auto size=r.count(maxSf2OutputBytes);if(r.at>bytes.size()-4 || size>bytes.size()-4-r.at)throw std::runtime_error("Truncated preserved SoundFont archive");Bytes archive(bytes.begin()+r.at,bytes.begin()+r.at+size);r.at+=size;const auto restored=restoreSf2Archive(std::move(archive),p,stop);if(!restored.ok())return restored;}
        if(r.at!=bytes.size()-4)return {Sf2Error::metadata,"Unexpected editing project payload"};const auto valid=validateSf2Project(p);if(!valid.ok())return valid;if(stop.stop_requested())return {Sf2Error::cancelled,"Project open cancelled"};out=std::move(p);return {};
    }
    catch(const std::bad_alloc&){return {Sf2Error::limit,"Insufficient memory for editing project"};}
    catch(const std::exception& e){return {Sf2Error::metadata,e.what()};}
}
instruments::Sf2Status exportSoundFont(const std::filesystem::path& path,const instruments::Sf2Project& p,bool replace,std::stop_token stop)
{
    if(diagnostics::isRealtimeThread())return {Sf2Error::unsupported,"SF2 file I/O is forbidden in the audio callback"};if(!extension(path,".sf2"))return {Sf2Error::metadata,"SoundFont export requires .sf2"};const auto safe=outputPath(path,p,replace);if(!safe.ok())return safe;
    const auto encoded=encodeSf2(p,stop);if(!encoded.status.ok())return encoded.status;return atomic(path,encoded.bytes,replace,stop);
}
}
