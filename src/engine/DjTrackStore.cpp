#include "DjTrackStore.h"
#include <juce_core/juce_core.h>
#include <cmath>
#include <iomanip>
#include <sstream>
namespace opendaw::engine
{
namespace
{
juce::String utf(const std::filesystem::path& p){const auto s=p.u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(s.data()),int(s.size()));}
juce::var object(){return new juce::DynamicObject;}
void put(juce::var& o,const char* key,const juce::var& value){o.getDynamicObject()->setProperty(key,value);}
bool number(const juce::var& o,const char* key,double low,double high,double& result)
{const auto v=o[key];if(!v.isDouble() && !v.isInt() && !v.isInt64())return false;result=double(v);return std::isfinite(result) && result>=low && result<=high;}
bool boolean(const juce::var& o,const char* key,bool& result){if(!o[key].isBool())return false;result=bool(o[key]);return true;}
struct Identity{juce::String path;juce::int64 bytes{},modified{};juce::File cache;};
std::optional<Identity> identity(const std::filesystem::path& root,const DjTrack& track)
{
    if(root.empty())return {};std::error_code ec;const auto canonical=std::filesystem::weakly_canonical(track.path,ec);if(ec)return {};
    juce::File source(utf(canonical));if(!source.existsAsFile())return {};
    const auto modified=std::filesystem::last_write_time(canonical,ec);if(ec)return {};
    Identity id{utf(canonical),source.getSize(),juce::int64(modified.time_since_epoch().count()),{}};
    if(std::uint64_t(id.bytes)!=track.fileBytes || id.modified!=track.modifiedStamp)return {};
    const auto key=id.path+":"+juce::String(id.bytes)+":"+juce::String(id.modified);std::uint64_t hash=14695981039346656037ull;
    const auto bytes=key.toRawUTF8();for(int n=0;n<key.getNumBytesAsUTF8();++n){hash^=static_cast<unsigned char>(bytes[n]);hash*=1099511628211ull;}
    std::ostringstream name;name<<std::hex<<std::setw(16)<<std::setfill('0')<<hash;
    id.cache=juce::File(utf(root)).getChildFile(name.str()+".djtrack.json");return id;
}
bool boundedJson(const juce::String& text)
{
    unsigned depth=0;bool string=false,escape=false;
    for(auto c:text){if(string){if(escape)escape=false;else if(c=='\\')escape=true;else if(c=='"')string=false;}else if(c=='"')string=true;else if(c=='{' || c=='['){if(++depth>12)return false;}else if(c=='}' || c==']'){if(!depth)return false;--depth;}}
    return !depth && !string;
}
}
std::optional<DjStoredTrack> readDjTrack(const std::filesystem::path& root,const DjTrack& track)
{
    const auto id=identity(root,track);if(!id || !id->cache.existsAsFile() || id->cache.getSize()>4*1024*1024)return {};
    const auto text=id->cache.loadFileAsString();if(!boundedJson(text))return {};const auto v=juce::JSON::parse(text);
    if(!v.isObject() || v["version"]!=juce::var(1) || v["path"].toString()!=id->path || juce::int64(v["bytes"])!=id->bytes || juce::int64(v["modified"])!=id->modified)return {};
    DjStoredTrack s;
    if(!number(v,"bpm",0,400,s.bpm) || (s.bpm>0 && s.bpm<20) || !number(v,"firstBeat",-60,track.duration,s.firstBeat) || !boolean(v,"manualBpm",s.manualBpm) || !boolean(v,"manualGrid",s.manualGrid) || !boolean(v,"quantize",s.quantize))return {};
    const auto* cues=v["cues"].getArray();if(!cues || cues->size()!=8)return {};
    for(unsigned n=0;n<8;++n){const auto& c=(*cues)[int(n)];auto& cue=s.cues[n];double colour{};
        if(!c.isObject() || !boolean(c,"set",cue.set) || !number(c,"seconds",0,track.duration,cue.seconds) || !c["name"].isString() || c["name"].toString().getNumBytesAsUTF8()>256 || !number(c,"colour",0,4294967295.,colour) || std::floor(colour)!=colour)return {};
        cue.name=c["name"].toString().toStdString();cue.colour=std::uint32_t(colour);if(cue.name.find('\0')!=std::string::npos)return {};}
    const auto loop=v["loop"];
    if(!boolean(loop,"enabled",s.loop.enabled) || !number(loop,"in",0,track.duration,s.loop.inSeconds) || !number(loop,"out",0,track.duration,s.loop.outSeconds) || (s.loop.enabled && s.loop.outSeconds-s.loop.inSeconds<64./track.sampleRate))return {};
    const auto a=v["analysis"];if(!a.isVoid()){
        auto analysis=std::make_shared<DjTempoAnalysis>();if(!number(a,"bpm",0,400,analysis->bpm) || !number(a,"confidence",0,1,analysis->confidence) || !number(a,"firstBeat",-60,track.duration,analysis->firstBeatSeconds) || !number(a,"seconds",0,180,analysis->analyzedSeconds) || !boolean(a,"uncertain",analysis->uncertain) || !boolean(a,"ambiguous",analysis->halfDoubleAmbiguous))return {};
        const auto* candidates=a["candidates"].getArray();if(!candidates || candidates->size()!=3)return {};for(int n=0;n<3;++n){auto value=(*candidates)[n];if(!value.isDouble() && !value.isInt())return {};analysis->candidates[n]=double(value);if(!std::isfinite(analysis->candidates[n]) || analysis->candidates[n]<0 || analysis->candidates[n]>400)return {};}s.analysis=analysis;
    }
    const auto p=v["peaks"];if(!p.isVoid()){
        const auto* bins=p.getArray();if(!bins || bins->size()>65536 || bins->size()%2)return {};auto peaks=std::make_shared<DjPeaks>();peaks->frames=track.frames;peaks->sampleRate=track.sampleRate;peaks->bins.reserve(std::size_t(bins->size()/2));
        for(int n=0;n<bins->size();n+=2){const auto low=(*bins)[n],high=(*bins)[n+1];if((!low.isDouble() && !low.isInt()) || (!high.isDouble() && !high.isInt()))return {};const double l=double(low),h=double(high);if(!std::isfinite(l) || !std::isfinite(h) || l< -16 || h>16 || l>h)return {};peaks->bins.push_back({float(l),float(h)});}s.peaks=peaks;
    }
    return s;
}
std::optional<DjTempoSummary> readDjTempoSummary(const std::filesystem::path& root,const DjTrack& track)
{
    const auto id=identity(root,track);if(!id)return {};const auto file=id->cache.getSiblingFile(id->cache.getFileNameWithoutExtension()+".summary.json");
    if(!file.existsAsFile() || file.getSize()>65536)return {};const auto text=file.loadFileAsString();if(!boundedJson(text))return {};const auto v=juce::JSON::parse(text);
    if(!v.isObject() || v["version"]!=juce::var(1) || v["path"].toString()!=id->path || juce::int64(v["bytes"])!=id->bytes || juce::int64(v["modified"])!=id->modified)return {};
    DjTempoSummary result;if(!number(v,"bpm",0,400,result.bpm) || (result.bpm>0 && result.bpm<20) || !number(v,"confidence",0,1,result.confidence) || !boolean(v,"manual",result.manual) || !boolean(v,"uncertain",result.uncertain))return {};return result;
}
bool writeDjTrack(const std::filesystem::path& root,const DjTrack& track,const DjStoredTrack& s)
{
    const auto id=identity(root,track);if(!id)return false;auto v=object();put(v,"version",1);put(v,"path",id->path);put(v,"bytes",id->bytes);put(v,"modified",id->modified);
    put(v,"bpm",s.bpm);put(v,"firstBeat",s.firstBeat);put(v,"manualBpm",s.manualBpm);put(v,"manualGrid",s.manualGrid);put(v,"quantize",s.quantize);
    juce::Array<juce::var> cues;for(const auto& cue:s.cues){auto c=object();put(c,"set",cue.set);put(c,"seconds",cue.seconds);put(c,"name",juce::String::fromUTF8(cue.name.c_str()));put(c,"colour",double(cue.colour));cues.add(c);}put(v,"cues",cues);
    auto loop=object();put(loop,"enabled",s.loop.enabled);put(loop,"in",s.loop.inSeconds);put(loop,"out",s.loop.outSeconds);put(v,"loop",loop);
    if(s.analysis){const auto& a=*s.analysis;auto x=object();put(x,"bpm",a.bpm);put(x,"confidence",a.confidence);put(x,"firstBeat",a.firstBeatSeconds);put(x,"seconds",a.analyzedSeconds);put(x,"uncertain",a.uncertain);put(x,"ambiguous",a.halfDoubleAmbiguous);juce::Array<juce::var> candidates;for(auto c:a.candidates)candidates.add(c);put(x,"candidates",candidates);put(v,"analysis",x);}
    if(s.peaks && !s.peaks->bins.empty()){juce::Array<juce::var> bins;const auto step=std::max(std::size_t{1},(s.peaks->bins.size()+32767)/32768);for(std::size_t n=0;n<s.peaks->bins.size();n+=step){float low=0,high=0;for(auto k=n;k<std::min(n+step,s.peaks->bins.size());++k){low=std::min(low,s.peaks->bins[k].minimum);high=std::max(high,s.peaks->bins[k].maximum);}bins.add(low);bins.add(high);}put(v,"peaks",bins);}
    if(id->cache.getParentDirectory().createDirectory().failed())return false;juce::TemporaryFile temp(id->cache);if(!temp.getFile().replaceWithText(juce::JSON::toString(v,true)) || !temp.overwriteTargetFileWithTemporary())return false;
    auto summary=object();put(summary,"version",1);put(summary,"path",id->path);put(summary,"bytes",id->bytes);put(summary,"modified",id->modified);put(summary,"bpm",s.bpm);put(summary,"manual",s.manualBpm);put(summary,"confidence",s.analysis?s.analysis->confidence:0);put(summary,"uncertain",s.analysis?s.analysis->uncertain:true);
    const auto file=id->cache.getSiblingFile(id->cache.getFileNameWithoutExtension()+".summary.json");juce::TemporaryFile info(file);return info.getFile().replaceWithText(juce::JSON::toString(summary,true)) && info.overwriteTargetFileWithTemporary();
}
}
