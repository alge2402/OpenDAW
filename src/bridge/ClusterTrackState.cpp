#include "ClusterTrackState.h"
#include <algorithm>
#include <set>
#include <cmath>
#include <limits>
#include <unordered_map>
namespace opendaw::bridge::cluster
{
namespace
{
struct Invalid {};
void require(bool b){if(!b)throw Invalid{};}
std::uint64_t whole(const Json& v,std::uint64_t max=std::numeric_limits<std::uint64_t>::max())
{std::uint64_t n{};require(unsignedId(v,n) && n<=max);return n;}
int integer(const Json& v,int low,int high){require(v.isInt() && int(v)>=low && int(v)<=high);return int(v);}
double real(const Json& v,double low,double high){require((v.isInt() || v.isInt64() || v.isDouble()) && std::isfinite(double(v)) && double(v)>=low && double(v)<=high);return double(v);}
bool boolean(const Json& v){require(v.isBool());return bool(v);}
std::string name(const Json& v){require(v.isString() && model::validName(v.toString().toStdString()));return v.toString().toStdString();}
const juce::Array<Json>& list(const Json& v,std::size_t max){require(v.isArray() && std::size_t(v.size())<=max);return *v.getArray();}
Json tuple(std::initializer_list<Json> values){auto a=array();for(const auto& v:values)a.append(v);return a;}
}
Json trackPayload(const model::ProjectState& p,model::ObjectId channel,bool contents,const AssetEncoder& assets,const model::ProjectState* musicalClock)
{
    const auto& root=*std::find_if(p.tracks.begin(),p.tracks.end(),[&](const auto& t){return t.id==channel;});
    std::unordered_map<model::ObjectId,juce::String> keys;for(const auto& a:root.clusterMaster.objects)keys.emplace(a.localId,a.key);
    const auto key=[&](model::ObjectId id)->juce::String
    {const auto at=keys.find(id);return at==keys.end()?juce::String{}:at->second;};
    auto rows=array();
    const auto ids=control::clusterTrackIds(p,channel);
    for(const auto& t:p.tracks)if(std::find(ids.begin(),ids.end(),t.id)!=ids.end())
    {
        auto row=object({{"id",key(t.id)},{"kind",int(t.kind)},{"name",juce::String(t.name)},{"parent",t.submixId==channel?juce::String{}:t.submixId?key(t.submixId):juce::String{}}});
        if(contents)
        {
            auto curves=array(),clips=array(),audio=array();
            for(const auto& a:t.automation)
            {
                auto points=array();for(const auto& v:a.points)points.append(tuple({key(v.id),id(std::uint64_t(v.tick)),v.value,int(v.curveType),v.curveAmount}));
                curves.append(object({{"enabled",a.enabled},{"points",points}}));
            }
            for(const auto& c:t.clips)
            {
                auto notes=array(),events=array();
                for(const auto& n:c.notes)notes.append(tuple({key(n.id),n.pitch,id(std::uint64_t(n.startTick)),id(std::uint64_t(n.lengthTicks)),n.velocity,n.channel,id(n.onOrder),id(n.offOrder),n.releaseVelocity,n.zeroVelocityOff}));
                for(const auto& e:c.events)events.append(tuple({key(e.id),int(e.kind),id(std::uint64_t(e.tick)),e.channel,e.number,e.value,id(e.order),juce::Base64::toBase64(e.payload.data(),e.payload.size())}));
                clips.append(object({{"id",key(c.id)},{"name",juce::String(c.name)},{"tick",id(std::uint64_t(*model::toTicks(c.position,p.timeSignature)))},{"length",id(std::uint64_t(c.lengthTicks))},{"offset",id(std::uint64_t(c.sourceOffsetTicks))},{"content",id(std::uint64_t(c.contentLengthTicks))},{"end",c.endOfTrackTick?id(std::uint64_t(*c.endOfTrackTick)):Json()},{"notes",notes},{"events",events}}));
            }
            for(const auto& c:t.audioClips)
            {
                if(!assets)throw Invalid{};const auto asset=assets(c);if(!asset.isObject())throw Invalid{};
                const auto tick=*model::toTicks(c.position,p.timeSignature);auto length=c.lengthTicks;
                if(musicalClock){const auto normalized=model::audioDurationTicks(*musicalClock,model::fromTicks(tick,musicalClock->timeSignature),model::audioClipFrames(c),c.sourceSampleRate);if(!normalized)throw Invalid{};length=*normalized;}
                audio.append(object({{"id",key(c.id)},{"name",juce::String(c.name)},{"tick",id(std::uint64_t(tick))},{"length",id(std::uint64_t(length))},{"rate",id(c.sourceSampleRate)},{"channels",id(c.sourceChannels)},{"frames",id(c.sourceFrames)},{"offset",id(c.sourceOffsetFrames)},{"sourceLength",id(c.sourceLengthFrames)},{"gain",c.gain},{"enabled",c.enabled},{"asset",asset}}));
            }
            row.getDynamicObject()->setProperty("content",object({{"version",1},{"volume",t.mixer.volume},{"pan",t.mixer.pan},{"mute",t.mixer.mute},{"mode",int(t.automationMode)},{"transpose",t.midiTranspose},{"curves",curves},{"midi",clips},{"audio",audio}}));
        }
        rows.append(row);
    }
    return rows;
}
bool parseTracks(const Json& rows,control::ReplaceClusterTracks& out,model::TimeSignature meter,const AssetDecoder& assets,const model::ProjectState* localClock)
{
    try
    {
        std::set<std::string> keys;std::size_t totalNotes{},totalEvents{},totalBytes{},totalClips{},totalAudio{},totalPoints{};
        const auto identity=[&](const Json& v)->model::ObjectId
        {
            require(v.isString());const auto key=v.toString().toStdString();require(keys.insert(key).second && out.identities.size()<262144);
            out.identities.push_back(key);return out.identities.size();
        };
        for(const auto& row:list(rows,model::maxTracks))
        {
            require(row.isObject() && row["parent"].isString());control::SharedTrack stored;stored.key=row["id"].toString().toStdString();stored.parent=row["parent"].toString().toStdString();
            auto& t=stored.state;t.id=identity(row["id"]);t.name=name(row["name"]);t.kind=model::TrackKind(integer(row["kind"],0,2));
            if(out.contents)
            {
                const auto value=row["content"];require(value.isObject() && integer(value["version"],1,1)==1);
                t.mixer.volume=real(value["volume"],0,2);t.mixer.pan=real(value["pan"],-1,1);t.mixer.mute=boolean(value["mute"]);t.automationMode=model::AutomationMode(integer(value["mode"],0,2));t.midiTranspose=integer(value["transpose"],-48,48);
                const auto& curves=list(value["curves"],3);require(curves.size()==3);
                for(int lane=0;lane<3;++lane)
                {
                    auto& a=t.automation[std::size_t(lane)];a.enabled=boolean(curves[lane]["enabled"]);
                    for(const auto& point:list(curves[lane]["points"],model::maxAutomationPointsPerCurve))
                    {
                        require(point.isArray() && point.size()==5);model::AutomationPoint v;v.id=identity(point[0]);v.tick=model::Tick(whole(point[1],model::maxTimelineTicks));v.value=real(point[2],lane==1?-1:0,lane==0?2:1);v.curveType=model::AutomationCurveType(integer(point[3],0,255));v.curveAmount=real(point[4],1,1);a.points.push_back(v);require(++totalPoints<=model::maxSongAutomationPoints);
                    }
                }
                for(const auto& clip:list(value["midi"],model::maxClips))
                {
                    require(++totalClips<=model::maxClips && clip.isObject());model::MidiClip c;c.id=identity(clip["id"]);c.name=name(clip["name"]);c.position=model::fromTicks(model::Tick(whole(clip["tick"],model::maxTimelineTicks)),meter);c.lengthTicks=model::Tick(whole(clip["length"],model::maxTimelineTicks));c.sourceOffsetTicks=model::Tick(whole(clip["offset"],model::maxTimelineTicks));c.contentLengthTicks=model::Tick(whole(clip["content"],model::maxTimelineTicks));if(!clip["end"].isVoid())c.endOfTrackTick=model::Tick(whole(clip["end"],model::maxTimelineTicks));
                    for(const auto& rowNote:list(clip["notes"],model::maxNotesPerClip))
                    {
                        require(++totalNotes<=model::maxSongNotes && rowNote.isArray() && rowNote.size()==10);model::MidiNote n;n.id=identity(rowNote[0]);n.pitch=integer(rowNote[1],0,127);n.startTick=model::Tick(whole(rowNote[2],model::maxTimelineTicks));n.lengthTicks=model::Tick(whole(rowNote[3],model::maxTimelineTicks));n.velocity=integer(rowNote[4],1,127);n.channel=integer(rowNote[5],1,16);n.onOrder=std::uint32_t(whole(rowNote[6],UINT32_MAX));n.offOrder=std::uint32_t(whole(rowNote[7],UINT32_MAX));n.releaseVelocity=integer(rowNote[8],0,127);n.zeroVelocityOff=boolean(rowNote[9]);c.notes.push_back(n);
                    }
                    std::size_t bytes{};
                    for(const auto& rowEvent:list(clip["events"],model::maxMidiEventsPerClip))
                    {
                        require(++totalEvents<=model::maxSongMidiEvents && rowEvent.isArray() && rowEvent.size()==8);model::MidiEvent e;e.id=identity(rowEvent[0]);e.kind=model::MidiEventKind(integer(rowEvent[1],0,7));e.tick=model::Tick(whole(rowEvent[2],model::maxTimelineTicks));e.channel=integer(rowEvent[3],0,16);e.number=integer(rowEvent[4],0,255);e.value=integer(rowEvent[5],0,16383);e.order=std::uint32_t(whole(rowEvent[6],UINT32_MAX));require(rowEvent[7].isString() && rowEvent[7].toString().length()<=int(model::maxMidiPayload*4/3+4));juce::MemoryOutputStream body;require(juce::Base64::convertFromBase64(body,rowEvent[7].toString()) && body.getDataSize()<=model::maxMidiPayload);const auto* start=static_cast<const std::uint8_t*>(body.getData());e.payload.assign(start,start+body.getDataSize());bytes+=e.payload.size();totalBytes+=e.payload.size();require(bytes<=model::maxClipMidiBytes && totalBytes<=model::maxSongMidiBytes);c.events.push_back(std::move(e));
                    }
                    t.clips.push_back(std::move(c));
                }
                for(const auto& clip:list(value["audio"],model::maxAudioClips))
                {
                    require(++totalAudio<=model::maxAudioClips && clip.isObject() && bool(assets));model::AudioClip c;c.id=identity(clip["id"]);c.name=name(clip["name"]);c.position=model::fromTicks(model::Tick(whole(clip["tick"],model::maxTimelineTicks)),meter);c.lengthTicks=model::Tick(whole(clip["length"],model::maxTimelineTicks));c.sourceFrames=whole(clip["frames"]);c.sourceSampleRate=std::uint32_t(whole(clip["rate"],384000));c.sourceChannels=std::uint32_t(whole(clip["channels"],2));c.sourceOffsetFrames=whole(clip["offset"]);c.sourceLengthFrames=whole(clip["sourceLength"]);c.gain=real(clip["gain"],0,16);c.enabled=boolean(clip["enabled"]);require(whole(clip["asset"]["frames"])==c.sourceFrames && whole(clip["asset"]["rate"])==c.sourceSampleRate && whole(clip["asset"]["channels"])==c.sourceChannels);c.sourcePath=assets(clip["asset"]);require(!c.sourcePath.empty());c.mediaHash=clip["asset"]["sha256"].toString().toStdString();c.mediaBytes=whole(clip["asset"]["bytes"]);if(localClock){const auto length=model::audioDurationTicks(*localClock,c.position,model::audioClipFrames(c),c.sourceSampleRate);require(length.has_value());c.lengthTicks=*length;}t.audioClips.push_back(std::move(c));
                }
            }
            out.tracks.push_back(std::move(stored));
        }
        return true;
    }
    catch(const Invalid&){return false;}
}
}
