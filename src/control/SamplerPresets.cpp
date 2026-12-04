#include <opendaw/control/SamplerPresets.h>
#include "PresetFiles.h"
#include <algorithm>
#include <bit>
#include <fstream>
#include <cstring>
namespace opendaw::control
{
namespace
{
constexpr std::size_t fileLimit=1024*1024;
constexpr char magic[]="ODSPRS01";
std::uint32_t crc32(const std::uint8_t* data,std::size_t size)
{std::uint32_t crc=~0u;for(std::size_t i=0;i<size;++i){crc^=data[i];for(int bit=0;bit<8;++bit)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1)));}return ~crc;}
struct Writer
{
 std::vector<std::uint8_t> b;
 template<class T> void field(T value)
 {
  if constexpr(std::is_same_v<T,std::string>){field(static_cast<std::uint32_t>(value.size()));b.insert(b.end(),value.begin(),value.end());}
  else if constexpr(std::is_same_v<T,double>)field(std::bit_cast<std::uint64_t>(value));
  else {constexpr auto size=std::is_same_v<T,std::uint64_t>?8:4;for(int i=0;i<size;++i)b.push_back(static_cast<std::uint8_t>(static_cast<std::uint64_t>(value)>>(8*i)));}
 }
 template<class... T> void fields(T&... values){(field(values),...);}
};
struct Reader
{
 const std::vector<std::uint8_t>& b;std::size_t at{8};bool ok{true};
 template<class T> void field(T& value)
 {
  if constexpr(std::is_same_v<T,std::string>){std::uint32_t n{};field(n);if(!ok || n>model::maxSourcePathBytes || n>b.size()-at){ok=false;return;}value.assign(b.begin()+at,b.begin()+at+n);at+=n;}
  else if constexpr(std::is_same_v<T,double>){std::uint64_t n{};field(n);value=std::bit_cast<double>(n);}
  else {constexpr auto size=std::is_same_v<T,std::uint64_t>?8:4;if(at+size>b.size()){ok=false;return;}std::uint64_t n{};for(int i=0;i<size;++i)n|=std::uint64_t(b[at++])<<(8*i);if constexpr(std::is_same_v<T,bool>){if(n>1)ok=false;value=n!=0;}else value=static_cast<T>(n);}
 }
 template<class... T> void fields(T&... values){(field(values),...);}
};
template<class IO,class S> void common(IO& io,S& s)
{io.fields(s.path,s.frames,s.loopStart,s.loopEnd,s.loadSerial,s.sampleRate,s.channels,s.rootKey,s.semitones,s.gain,s.mode,s.loop);}
template<class IO> void content(IO& io,SamplerPreset& p)
{
 io.fields(p.schemaVersion,p.id,p.name,p.savedUtc);auto& s=p.settings;common(io,s);io.fields(s.voices,s.nextZoneId,s.overlap,s.drumkit);
 std::uint32_t count=static_cast<std::uint32_t>(s.zones.size());io.field(count);
 if constexpr(std::is_same_v<IO,Reader>){if(count>model::maxSamplerZones){io.ok=false;return;}s.zones.resize(count);}
 for(auto& z:s.zones){io.field(z.id);common(io,z);io.fields(z.keyLow,z.keyHigh,z.velocityLow,z.velocityHigh,z.pan,z.fineTune,z.enabled,z.roundRobinGroup,z.variant,z.priority);}
}
bool valid(const SamplerPreset& p)
{
 if((p.schemaVersion!=1 && p.schemaVersion!=2) || !validInstrumentPresetId(p.id) || !model::validName(p.name) || p.savedUtc.size()!=20 || !model::validSampler(p.settings))return false;
 auto path=[](const std::string& s){return s.empty() || (s.find('\0')==std::string::npos && std::filesystem::u8path(s).is_absolute());};
 if(!path(p.settings.path))return false;for(const auto& z:p.settings.zones)if(!path(z.path))return false;return true;
}
}
std::filesystem::path defaultSamplerPresetDirectory()
{const auto other=defaultInstrumentPresetDirectory();return other.empty()?other:other.parent_path()/"SamplerPresets";}
Result SamplerPresetStore::read(const std::string& id,SamplerPreset& out) const
{
 if(!validInstrumentPresetId(id))return {Error::invalidPresetId};if(root_.empty() || !root_.is_absolute())return {Error::ioFailure};
 const auto path=root_/(id+".odsampler");std::error_code ec;
 if(!std::filesystem::exists(path,ec))return {ec?Error::ioFailure:Error::presetNotFound};
 if(!presetfiles::safeEntry(root_) || !presetfiles::safeEntry(path) || !std::filesystem::is_regular_file(path))return {Error::ioFailure};
 const auto size=std::filesystem::file_size(path,ec);if(ec)return {Error::ioFailure};if(size>fileLimit)return {Error::limitExceeded};if(size<20)return {Error::invalidSamplerPreset};
 std::ifstream in(path,std::ios::binary);std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
 if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)) || in.peek()!=std::char_traits<char>::eof())return {Error::ioFailure};
 if(std::memcmp(bytes.data(),magic,8))return {Error::invalidSamplerPreset};
 Reader tail{bytes,bytes.size()-4};std::uint32_t crc{};tail.field(crc);if(crc!=crc32(bytes.data(),bytes.size()-4))return {Error::invalidSamplerPreset};
 Reader r{bytes};SamplerPreset p;content(r,p);if((p.schemaVersion!=1 && p.schemaVersion!=2))return {Error::unsupportedVersion};
 if(!r.ok || r.at+4!=bytes.size() || !valid(p))return {Error::invalidSamplerPreset};if(p.id!=id)return {Error::invalidPresetId};out=std::move(p);return {};
}
Result SamplerPresetStore::write(const SamplerPreset& p,bool replace,std::stop_token stop)
{
 if(!valid(p))return {Error::invalidSamplerPreset};if(root_.empty() || !root_.is_absolute())return {Error::ioFailure};
 std::error_code ec;std::filesystem::create_directories(root_,ec);if(ec || !presetfiles::safeEntry(root_))return {Error::ioFailure};
 const auto target=root_/(p.id+".odsampler");if(std::filesystem::exists(target,ec) && !presetfiles::safeEntry(target))return {Error::ioFailure};
 auto copy=p;Writer w;w.b.assign(magic,magic+8);content(w,copy);w.field(crc32(w.b.data(),w.b.size()));if(w.b.size()>fileLimit)return {Error::limitExceeded};
 return presetfiles::atomicFile(target,w.b,replace,stop);
}
Result SamplerPresetStore::save(SamplerPreset& p,std::stop_token stop)
{
 if(root_.empty() || !root_.is_absolute())return {Error::ioFailure};
 std::error_code ec;std::size_t count=0,examined=0;
 if(std::filesystem::exists(root_,ec))for(const auto& e:std::filesystem::directory_iterator(root_)){if(++examined>4096 || (e.path().extension()==".odsampler" && ++count>=maxSavedSamplerPresets))return {Error::limitExceeded};}
 p.schemaVersion=model::samplerNeedsPhaseCFormat(p.settings)?2u:1u;p.id=presetfiles::newId();p.savedUtc=presetfiles::utcNow();return write(p,false,stop);
}
std::vector<SavedSamplerPreset> SamplerPresetStore::list(std::stop_token stop) const
{
 std::vector<SavedSamplerPreset> entries;std::error_code ec;
 if(!std::filesystem::exists(root_,ec)){if(ec)throw std::filesystem::filesystem_error("Sampler presets",root_,ec);return entries;}
 if(!presetfiles::safeEntry(root_))throw std::filesystem::filesystem_error("Sampler presets",root_,std::make_error_code(std::errc::permission_denied));
 std::size_t examined=0;
 for(const auto& e:std::filesystem::directory_iterator(root_))
 {
  if(stop.stop_requested())break;if(++examined>4096)throw std::length_error("Sampler preset directory limit");if(e.path().extension()!=".odsampler")continue;if(entries.size()>=maxSavedSamplerPresets)throw std::length_error("Sampler preset count limit");
  SamplerPreset p;SavedSamplerPreset item;item.id=e.path().stem().string();item.name=item.id;item.result=read(item.id,p);
  if(item.result.ok())
  {
   item.name=p.name;auto missing=[&](const std::string& path){std::error_code error;return !path.empty() && !std::filesystem::is_regular_file(std::filesystem::u8path(path),error);};
   if(model::samplerHasMapping(p.settings)){for(const auto& z:p.settings.zones)if(missing(z.path))++item.missingFiles;}else if(missing(p.settings.path))++item.missingFiles;
  }
  entries.push_back(std::move(item));
 }
 std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b){return std::tie(a.name,a.id)<std::tie(b.name,b.id);});return entries;
}
Result SamplerPresetStore::rename(const RenameSamplerPreset& c,std::stop_token stop)
{if(!model::validName(c.name))return {Error::invalidName};SamplerPreset p;auto r=read(c.presetId,p);if(!r.ok())return r;if(p.name!=c.expectedName)return {Error::staleRevision};p.name=c.name;return write(p,true,stop);}
Result SamplerPresetStore::remove(const DeleteSamplerPreset& c,std::stop_token stop)
{
 if(!validInstrumentPresetId(c.presetId))return {Error::invalidPresetId};SamplerPreset p;auto r=read(c.presetId,p);
 if(!r.ok() && r.error!=Error::invalidSamplerPreset && r.error!=Error::unsupportedVersion && r.error!=Error::invalidPresetId && r.error!=Error::limitExceeded)return r;
 if((r.ok()?p.name:c.presetId)!=c.expectedName)return {Error::staleRevision};if(stop.stop_requested())return {Error::operationCancelled};
 std::error_code ec;const bool removed=std::filesystem::remove(root_/(c.presetId+".odsampler"),ec);return {ec?Error::ioFailure:removed?Error::none:Error::presetNotFound};
}
SamplerPresetWorker::SamplerPresetWorker(std::filesystem::path root):store_(std::move(root)),thread_([this](std::stop_token stop){run(stop);}){}
SamplerPresetWorker::~SamplerPresetWorker(){thread_.request_stop();ready_.notify_all();if(thread_.joinable())thread_.join();}
bool SamplerPresetWorker::submit(Job job)
{std::lock_guard lock(mutex_);if(running_ || pending_ || completion_)return false;pending_=std::move(job);ready_.notify_all();return true;}
std::optional<SamplerPresetWorker::Completion> SamplerPresetWorker::take()
{std::lock_guard lock(mutex_);auto result=std::move(completion_);completion_.reset();return result;}
void SamplerPresetWorker::run(std::stop_token shutdown)
{
    while(!shutdown.stop_requested())
    {
        Completion done;std::stop_token stop;
        {std::unique_lock lock(mutex_);ready_.wait(lock,shutdown,[&]{return pending_.has_value();});if(shutdown.stop_requested())break;done.job=std::move(*pending_);pending_.reset();running_=true;stop=shutdown;}
        try
        {
            if(stop.stop_requested())done.result={Error::operationCancelled};
            else std::visit([&](const auto& c){using T=std::decay_t<decltype(c)>;
                if constexpr(std::is_same_v<T,ListSamplerPresets>)done.entries=store_.list(stop);
                else if constexpr(std::is_same_v<T,SaveSamplerPreset>)done.result=store_.save(done.job.preset,stop);
                else if constexpr(std::is_same_v<T,LoadSamplerPreset>)done.result=store_.read(c.presetId,done.job.preset);
                else if constexpr(std::is_same_v<T,RenameSamplerPreset>)done.result=store_.rename(c,stop);
                else if constexpr(std::is_same_v<T,DeleteSamplerPreset>)done.result=store_.remove(c,stop);
            },done.job.command);

        }
        catch(const std::bad_alloc&){done.result={Error::allocationFailure};}
        catch(const std::length_error&){done.result={Error::limitExceeded};}
        catch(const std::filesystem::filesystem_error&){done.result={Error::ioFailure};}
        catch(...){done.result={Error::internalFailure};}
        {std::lock_guard lock(mutex_);running_=false;completion_=std::move(done);}
    }
}
}
