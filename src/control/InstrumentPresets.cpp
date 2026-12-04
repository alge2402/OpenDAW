#include <opendaw/control/InstrumentPresets.h>
#include "PresetFiles.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace opendaw::control
{
namespace
{
using namespace presetfiles;
constexpr std::size_t fileLimit=model::maxPluginStateBytes+16384;
constexpr char magic[]="ODIPRST1";



bool validMetadata(const InstrumentPreset& p)
{
    return p.schemaVersion==1 && validInstrumentPresetId(p.id) && model::validName(p.name)
        && (p.library.empty() || model::validName(p.library)) && model::validPluginDescription(p.plugin)
        && p.plugin.instrument && validVst3ClassId(p.identity.classId)
        && (p.identity.version.empty() || model::validName(p.identity.version))
        && p.savedUtc.size()==20 && p.savedUtc[4]=='-' && p.savedUtc[7]=='-' && p.savedUtc[10]=='T' && p.savedUtc.back()=='Z'
        && !p.state.empty() && p.state.size()<=model::maxPluginStateBytes
        && p.stateBytes==p.state.size() && p.stateCrc==model::pluginStateCrc(p.state);
}
void number(std::vector<std::uint8_t>& out,std::uint32_t n)
{for(unsigned i=0;i<4;++i)out.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void string(std::vector<std::uint8_t>& out,const std::string& s)
{number(out,static_cast<std::uint32_t>(s.size()));out.insert(out.end(),s.begin(),s.end());}
struct Reader
{
    const std::vector<std::uint8_t>& bytes;std::size_t at{8};bool ok{true};
    std::uint32_t number(){if(at+4>bytes.size()){ok=false;return 0;}std::uint32_t n{};for(unsigned i=0;i<4;++i)n|=std::uint32_t(bytes[at++])<<(8*i);return n;}
    std::string string(std::size_t cap=model::maxNameBytes){const auto n=number();if(!ok || n>cap || n>bytes.size()-at){ok=false;return {};}std::string s(bytes.begin()+at,bytes.begin()+at+n);at+=n;return s;}
};
std::vector<std::uint8_t> encode(const InstrumentPreset& p)
{
    std::vector<std::uint8_t> b(magic,magic+8);b.reserve(p.state.size()+2048);number(b,1);
    for(const auto* s:{&p.id,&p.name,&p.library,&p.savedUtc,&p.plugin.key,&p.plugin.name,&p.plugin.vendor,&p.plugin.path,&p.plugin.category,&p.identity.classId,&p.identity.version})string(b,*s);
    number(b,static_cast<std::uint32_t>(p.plugin.uid));number(b,static_cast<std::uint32_t>(p.plugin.inputs));number(b,static_cast<std::uint32_t>(p.plugin.outputs));
    number(b,static_cast<std::uint32_t>(p.state.size()));number(b,p.stateCrc);b.insert(b.end(),p.state.begin(),p.state.end());number(b,model::pluginStateCrc(b));return b;
}
Result decode(const std::vector<std::uint8_t>& b,InstrumentPreset& p)
{
    if(b.size()<16 || std::memcmp(b.data(),magic,8))return {Error::pluginStateInvalid};
    Reader r{b};p.schemaVersion=r.number();if(p.schemaVersion!=1)return {Error::unsupportedVersion};
    p.id=r.string();p.name=r.string();p.library=r.string();p.savedUtc=r.string();p.plugin.key=r.string();p.plugin.name=r.string();p.plugin.vendor=r.string();p.plugin.path=r.string(model::maxSourcePathBytes);p.plugin.category=r.string();p.identity.classId=r.string();p.identity.version=r.string();
    p.plugin.uid=static_cast<std::int32_t>(r.number());p.plugin.inputs=static_cast<int>(r.number());p.plugin.outputs=static_cast<int>(r.number());p.plugin.instrument=true;
    p.stateBytes=r.number();p.stateCrc=r.number();
    if(!r.ok || !p.stateBytes || p.stateBytes>model::maxPluginStateBytes || r.at+p.stateBytes+4!=b.size())return {Error::pluginStateInvalid};
    p.state.assign(b.begin()+r.at,b.begin()+r.at+p.stateBytes);r.at+=p.stateBytes;const auto crc=r.number();
    std::vector<std::uint8_t> content(b.begin(),b.end()-4);
    if(crc!=model::pluginStateCrc(content) || !validMetadata(p))return {Error::pluginStateInvalid};
    return {};
}

}
bool validInstrumentPresetId(const std::string& s) noexcept
{return s.size()==32 && std::all_of(s.begin(),s.end(),[](char c){return (c>='0' && c<='9') || (c>='a' && c<='f');});}
bool validVst3ClassId(const std::string& s) noexcept
{return s.size()==32 && std::any_of(s.begin(),s.end(),[](char c){return c!='0';}) && std::all_of(s.begin(),s.end(),[](char c){return (c>='0' && c<='9') || (c>='A' && c<='F');});}
std::filesystem::path defaultInstrumentPresetDirectory()
{
#ifdef _WIN32
    // Read the Unicode environment; do not route non-ASCII Windows usernames through ANSI.
    const auto size=GetEnvironmentVariableW(L"APPDATA",nullptr,0);if(!size)return {};
    std::wstring value(size,L'\0');GetEnvironmentVariableW(L"APPDATA",value.data(),size);value.resize(size-1);
    return std::filesystem::path(value)/L"OpenDAW"/L"InstrumentPresets";
#elif defined(__APPLE__)
    const auto* home=std::getenv("HOME");return home?std::filesystem::path(home)/"Library/Application Support/OpenDAW/InstrumentPresets":std::filesystem::path{};
#else
    if(const auto* xdg=std::getenv("XDG_DATA_HOME"))return std::filesystem::path(xdg)/"OpenDAW/InstrumentPresets";
    const auto* home=std::getenv("HOME");return home?std::filesystem::path(home)/".local/share/OpenDAW/InstrumentPresets":std::filesystem::path{};
#endif
}
Result InstrumentPresetStore::read(const std::string& id,InstrumentPreset& out) const
{
    if(!validInstrumentPresetId(id))return {Error::invalidPresetId};
    const auto path=root_/(id+".odipreset");std::error_code ec;
    if(!std::filesystem::exists(path,ec))return {ec?Error::ioFailure:Error::presetNotFound};
    if(!safeEntry(root_) || !safeEntry(path) || !std::filesystem::is_regular_file(path))return {Error::ioFailure};
    const auto size=std::filesystem::file_size(path,ec);if(ec)return {Error::ioFailure};if(size>fileLimit)return {Error::limitExceeded};
    std::ifstream in(path,std::ios::binary);std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)) || in.peek()!=std::char_traits<char>::eof())return {Error::ioFailure};
    InstrumentPreset candidate;const auto result=decode(bytes,candidate);if(!result.ok())return result;if(candidate.id!=id)return {Error::invalidPresetId};out=std::move(candidate);return {};
}
Result InstrumentPresetStore::write(const InstrumentPreset& p,bool replace,std::stop_token stop)
{
    if(!validMetadata(p))return {Error::pluginStateInvalid};if(root_.empty() || !root_.is_absolute())return {Error::ioFailure};
    std::error_code ec;std::filesystem::create_directories(root_,ec);if(ec || !safeEntry(root_))return {Error::ioFailure};
    const auto target=root_/(p.id+".odipreset");if(std::filesystem::exists(target,ec) && !safeEntry(target))return {Error::ioFailure};
    const auto bytes=encode(p);return atomicFile(target,bytes,replace,stop);
}
Result InstrumentPresetStore::save(InstrumentPreset& p,std::stop_token stop)
{
    if(p.state.size()>model::maxPluginStateBytes)return {Error::limitExceeded};
    // Names are labels, IDs distinguish duplicates. Never silently overwrite by name.
    std::error_code ec;std::size_t count=0,examined=0;
    if(std::filesystem::exists(root_,ec))for(const auto& e:std::filesystem::directory_iterator(root_)){if(++examined>4096 || (e.path().extension()==".odipreset" && ++count>=maxSavedInstrumentPresets))return {Error::limitExceeded};}
    p.id=newId();p.savedUtc=utcNow();p.stateBytes=p.state.size();p.stateCrc=model::pluginStateCrc(p.state);return write(p,false,stop);
}
std::vector<SavedInstrumentPreset> InstrumentPresetStore::list(std::stop_token stop) const
{
    std::vector<SavedInstrumentPreset> entries;std::error_code ec;
    if(!std::filesystem::exists(root_,ec)){if(ec)throw std::filesystem::filesystem_error("Preset directory",root_,ec);return entries;}
    if(!safeEntry(root_))throw std::filesystem::filesystem_error("Unsafe preset directory",root_,std::make_error_code(std::errc::permission_denied));
    std::size_t examined=0;
    for(const auto& e:std::filesystem::directory_iterator(root_))
    {
        if(stop.stop_requested())break;if(++examined>4096)throw std::length_error("Preset directory entry limit");
        if(e.path().extension()!=".odipreset")continue;if(entries.size()>=maxSavedInstrumentPresets)throw std::length_error("Preset count limit");
        SavedInstrumentPreset item;item.preset.id=e.path().stem().string();item.preset.name=item.preset.id;
        item.result=read(item.preset.id,item.preset);item.message=item.result.ok()?"Geprüft":errorMessage(item.result.error);item.preset.state.clear();entries.push_back(std::move(item));
    }
    std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b){return std::tie(a.preset.name,a.preset.id)<std::tie(b.preset.name,b.preset.id);});return entries;
}
Result InstrumentPresetStore::rename(const RenameInstrumentPreset& c,std::stop_token stop)
{
    if(!model::validName(c.name))return {Error::invalidName};InstrumentPreset p;const auto r=read(c.presetId,p);if(!r.ok())return r;
    if(p.name!=c.expectedName)return {Error::staleRevision};p.name=c.name;return write(p,true,stop);
}
Result InstrumentPresetStore::remove(const DeleteInstrumentPreset& c,std::stop_token stop)
{
    if(!validInstrumentPresetId(c.presetId))return {Error::invalidPresetId};
    InstrumentPreset p;const auto r=read(c.presetId,p);
    // Damaged entries can be removed by stable ID, with the ID as confirmation label.
    if(!r.ok() && r.error!=Error::pluginStateInvalid && r.error!=Error::unsupportedVersion && r.error!=Error::invalidPresetId && r.error!=Error::limitExceeded)return r;
    if((r.ok()?p.name:c.presetId)!=c.expectedName)return {Error::staleRevision};
    if(stop.stop_requested())return {Error::operationCancelled};std::error_code ec;
    const bool removed=std::filesystem::remove(root_/(c.presetId+".odipreset"),ec);return {ec?Error::ioFailure:removed?Error::none:Error::presetNotFound};
}
InstrumentPresetWorker::InstrumentPresetWorker(std::filesystem::path root):store_(std::move(root)),thread_([this](std::stop_token stop){run(stop);}){}
InstrumentPresetWorker::~InstrumentPresetWorker(){thread_.request_stop();cancel();ready_.notify_all();if(thread_.joinable())thread_.join();}
bool InstrumentPresetWorker::submit(Job job)
{std::lock_guard lock(mutex_);if(running_ || pending_ || completion_)return false;cancellation_=std::stop_source{};pending_=std::move(job);ready_.notify_all();return true;}
void InstrumentPresetWorker::cancel(){std::lock_guard lock(mutex_);cancellation_.request_stop();}
std::optional<InstrumentPresetWorker::Completion> InstrumentPresetWorker::take()
{std::lock_guard lock(mutex_);auto result=std::move(completion_);completion_.reset();return result;}
void InstrumentPresetWorker::run(std::stop_token shutdown)
{
    while(!shutdown.stop_requested())
    {
        Completion done;std::stop_token stop;
        {std::unique_lock lock(mutex_);ready_.wait(lock,shutdown,[&]{return pending_.has_value();});if(shutdown.stop_requested())break;done.job=std::move(*pending_);pending_.reset();running_=true;stop=cancellation_.get_token();}
        try
        {
            if(stop.stop_requested())done.result={Error::operationCancelled};
            else std::visit([&](const auto& c){using T=std::decay_t<decltype(c)>;
                if constexpr(std::is_same_v<T,ListSavedInstrumentPresets>)done.entries=store_.list(stop);
                else if constexpr(std::is_same_v<T,SaveInstrumentPreset>)done.result=store_.save(done.job.preset,stop);
                else if constexpr(std::is_same_v<T,LoadInstrumentPreset>)done.result=store_.read(c.presetId,done.job.preset);
                else if constexpr(std::is_same_v<T,RenameInstrumentPreset>)done.result=store_.rename(c,stop);
                else if constexpr(std::is_same_v<T,DeleteInstrumentPreset>)done.result=store_.remove(c,stop);
            },done.job.command);
            // An atomic write/delete that has already committed is successful even
            // when cancellation races its commit; never report a false rollback.
            done.cancelled=done.result.error==Error::operationCancelled || (stop.stop_requested() && (std::holds_alternative<ListSavedInstrumentPresets>(done.job.command) || std::holds_alternative<LoadInstrumentPreset>(done.job.command)));
        }
        catch(const std::bad_alloc&){done.result={Error::allocationFailure};}
        catch(const std::length_error&){done.result={Error::limitExceeded};}
        catch(const std::filesystem::filesystem_error&){done.result={Error::ioFailure};}
        catch(...){done.result={Error::internalFailure};}
        {std::lock_guard lock(mutex_);running_=false;completion_=std::move(done);}
    }
}
}
