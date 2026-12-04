#include <opendaw/control/MidiControllers.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace opendaw::control
{
namespace
{
bool text(const std::string& s,std::size_t limit){return s.size()<=limit && std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32 || c==127;});}
bool valid(const MidiControllerProfile& profile)
{
    if(!text(profile.identifier,4096) || !text(profile.name,256) || profile.bindings.size()>MidiControllers::maxBindings || (!profile.bindings.empty() && profile.identifier.empty()))return false;
    std::array<bool,16*128> keys{};
    for(const auto& b:profile.bindings){if(!validMidiBinding(b) || !text(b.target.pluginKey,1024) || !text(b.target.parameter,1024))return false;const auto i=(b.channel-1)*128+b.cc;if(keys[i])return false;keys[i]=true;}return true;
}
std::uint32_t crc(const std::string& text){return model::pluginStateCrc(std::vector<std::uint8_t>(text.begin(),text.end()));}
}
std::filesystem::path defaultMidiControllerProfile()
{
#ifdef _WIN32
    std::array<wchar_t,32768> buffer{};const auto size=GetEnvironmentVariableW(L"APPDATA",buffer.data(),static_cast<DWORD>(buffer.size()));
    if(size && size<buffer.size())return std::filesystem::path(buffer.data())/L"OpenDAW"/L"MidiControllers"/L"s61-mk2.map";
#endif
    return {}; // No implicit fallback to a different user's directory.
}
Result readMidiControllerProfile(const std::filesystem::path& path,MidiControllerProfile& result)
{
    try
    {
        if(path.empty() || !std::filesystem::exists(path)){result={};return {};}
        if(std::filesystem::file_size(path)>65536)return {Error::limitExceeded};
        std::ifstream file(path,std::ios::binary);std::string header,payload;std::getline(file,header);payload.assign(std::istreambuf_iterator<char>(file),{});
        std::istringstream h(header);std::string magic;unsigned version{},checksum{};if(!(h>>magic>>version>>checksum) || magic!="OPENDAW_MIDI_CONTROLLERS" || version!=1 || checksum!=crc(payload))return {Error::invalidProject};h>>std::ws;if(!h.eof())return {Error::invalidProject};
        MidiControllerProfile next;std::istringstream data(payload);std::size_t count{};if(!(data>>std::quoted(next.identifier)>>std::quoted(next.name)>>count) || count>MidiControllers::maxBindings)return {Error::invalidProject};
        for(std::size_t i=0;i<count;++i)
        {
            unsigned channel{},cc{},mode{},consume{},kind{},instrument{};MidiControlBinding b;
            if(!(data>>channel>>cc>>mode>>consume>>kind>>instrument>>std::quoted(b.target.pluginKey)>>std::quoted(b.target.parameter)) || channel<1 || channel>16 || cc>127 || mode>3 || consume>1 || kind>7 || instrument>1)return {Error::invalidProject};
            b.channel=static_cast<std::uint8_t>(channel);b.cc=static_cast<std::uint8_t>(cc);b.mode=static_cast<MidiControlMode>(mode);b.consume=consume!=0;b.target.kind=static_cast<ControlKind>(kind);b.target.instrument=instrument!=0;next.bindings.push_back(std::move(b));
        }
        data>>std::ws;if(!data.eof() || !valid(next))return {Error::invalidProject};result=std::move(next);return {};
    }catch(...){return {Error::ioFailure};}
}
Result writeMidiControllerProfile(const std::filesystem::path& path,const MidiControllerProfile& profile)
{
    if(path.empty() || !valid(profile))return {Error::invalidProject};
    std::filesystem::path stage;
    struct Cleanup {std::filesystem::path& p;~Cleanup(){if(!p.empty()){std::error_code ec;std::filesystem::remove(p/"profile.tmp",ec);std::filesystem::remove(p,ec);}}} cleanup{stage};
    try
    {
        std::ostringstream payload;payload<<std::quoted(profile.identifier)<<' '<<std::quoted(profile.name)<<'\n'<<profile.bindings.size()<<'\n';
        for(const auto& b:profile.bindings)payload<<unsigned(b.channel)<<' '<<unsigned(b.cc)<<' '<<unsigned(b.mode)<<' '<<b.consume<<' '<<unsigned(b.target.kind)<<' '<<b.target.instrument<<' '<<std::quoted(b.target.pluginKey)<<' '<<std::quoted(b.target.parameter)<<'\n';
        const auto bytes=payload.str();if(bytes.size()>65000)return {Error::limitExceeded};
        if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());static std::atomic<unsigned> sequence{};
        for(unsigned n=0;n<8 && stage.empty();++n){auto candidate=path;candidate+=".saving-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(sequence++);if(std::filesystem::create_directory(candidate))stage=std::move(candidate);}if(stage.empty())return {Error::ioFailure};
        const auto temp=stage/"profile.tmp";std::ofstream file(temp,std::ios::binary);file<<"OPENDAW_MIDI_CONTROLLERS 1 "<<crc(bytes)<<'\n'<<bytes;file.close();if(!file)return {Error::ioFailure};
#ifdef _WIN32
        if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return {Error::ioFailure};
#else
        std::filesystem::rename(temp,path);
#endif
        return {};
    }catch(...){return {Error::ioFailure};}
}
}
