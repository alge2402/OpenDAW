#include "ClusterAudioFields.h"
#include "ClusterMeters.h"
#include "ClusterAudioJson.h"
#include <opendaw/bridge/ClusterMasterSync.h>
#include <opendaw/bridge/ClusterJobs.h>
#include "ClusterSecurity.h"
#include "ClusterTrackState.h"
#include "ClusterSharedAssets.h"
#include "ClusterStatePatch.h"
#include "ClusterProcessing.h"
#include "ClusterTransport.h"
#include "ProjectLifecycle.h"
#include "RemoteHostControl.h"
#include <bit>
#include <opendaw/control/ProjectFile.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <mbedtls/sha256.h>
#include <mbedtls/base64.h>

namespace opendaw::bridge::cluster
{
namespace
{
constexpr int chunkSize=7000,maxChunks=64;
constexpr std::size_t maxContentBytes=32*1024*1024,maxExtendedBudget=64*1024*1024;
constexpr int maxContentChunks=4800;
constexpr std::size_t maxChannels=16,maxInbox=256,maxPeerQueue=128;
bool uuid(const Json& v){const auto s=v.toString();return v.isString() && s.length()==32 && s.containsOnly("0123456789abcdef");}
bool number(const Json& v,double low,double high){return (v.isInt() || v.isInt64() || v.isDouble()) && std::isfinite(double(v)) && double(v)>=low && double(v)<=high;}
juce::String encodeState(const Json& value){return detail::encodeJson(value,17);}
bool same(const Json& a,const Json& b)
{
    if(const auto* object=a.getDynamicObject();object && object==b.getDynamicObject())return true;
    if(const auto* list=a.getArray();list && list==b.getArray())return true;
    return encodeState(a)==encodeState(b);
}
Json stateSummary(const Json& value)
{
    if(!value.isObject())return value;auto summary=object({});const auto& properties=value.getDynamicObject()->getProperties();
    for(int i=0;i<properties.size();++i)
    {
        const auto name=properties.getName(i);summary.getDynamicObject()->setProperty(name,(name.toString()=="tracks" || name.toString()=="curves")?object({{"$digest",stateDigest(properties.getValueAt(i))}}):properties.getValueAt(i));
    }
    return summary;
}
// Three-way field merge. Collections remain atomic conflict units: unrelated
// channel controls can never discard a local clip merely because its asset is staging.
bool mergeState(const Json& base,const Json& local,const Json& remote,Json& result)
{
    if(base.isObject() && base["$digest"].isString())
    {
        if(stateDigest(local)==base["$digest"].toString()){result=remote;return true;}
        if(stateDigest(remote)==base["$digest"].toString() || same(local,remote)){result=local;return true;}
        return false;
    }
    if(same(local,base)){result=remote.clone();return true;}
    if(same(remote,base) || same(local,remote)){result=local.clone();return true;}
    if(!base.getDynamicObject() || !local.getDynamicObject() || !remote.getDynamicObject())return false;
    std::set<juce::String> keys;
    for(const auto* v:{&base,&local,&remote}){const auto& properties=v->getDynamicObject()->getProperties();for(int i=0;i<properties.size();++i)keys.insert(properties.getName(i).toString());}
    result=object({});for(const auto& key:keys)
    {
        const juce::Identifier name(key);Json value;if(!mergeState(base[name],local[name],remote[name],value))return false;
        if(!value.isVoid())result.getDynamicObject()->setProperty(name,value);
    }
    return true;
}
bool mergeEdits(const Json& base,const Json& local,const Json& remote,Json& result)
{
    if(const auto patch=makeStatePatch(base,local);patch && applyStatePatch(remote,*patch,result,true))return true;
    return mergeState(base,local,remote,result);
}
bool decodeState(const juce::String& data,Json& value,std::size_t maximum=std::size_t(chunkSize*maxChunks))
{
    // This private document limit is independent of the unchanged MCP/frame limit.
    if(data.getNumBytesAsUTF8()>maximum)return false;
    int depth{};bool quoted{},escaped{};
    for(auto ch:data)
    {
        if(quoted){if(escaped)escaped=false;else if(ch=='\\')escaped=true;else if(ch=='"')quoted=false;}
        else if(ch=='"')quoted=true;
        else if(ch=='{' || ch=='['){if(++depth>16)return false;}
        else if(ch=='}' || ch==']'){if(--depth<0)return false;}
    }
    return !depth && !quoted && juce::JSON::parse(data,value).wasOk() && value.isObject();
}
Json payload(const model::Track& t,const juce::String& local)
{
    auto curves=array();
    for(const auto& curve:t.automation)
    {
        auto points=array();
        for(const auto& p:curve.points)
        {
            const auto at=std::find_if(t.clusterMaster.points.begin(),t.clusterMaster.points.end(),[&](const auto& x){return x.localId==p.id;});
            const auto key=at==t.clusterMaster.points.end()?local+":"+id(p.id).toString():juce::String(at->key);
            points.append(array());auto row=array();row.append(key);row.append(id(std::uint64_t(p.tick)));row.append(p.value);row.append(int(p.curveType));row.append(p.curveAmount);points.getArray()->getReference(points.size()-1)=row;
        }
        curves.append(object({{"enabled",curve.enabled},{"points",points}}));
    }
    return object({{"volume",t.mixer.volume},{"pan",t.mixer.pan},{"mute",t.mixer.mute},{"mode",int(t.automationMode)},{"curves",curves}});
}
bool parsePayload(const Json& value,const model::ClusterMasterLink& link,const juce::String& local,control::ReplaceClusterMasterState& out)
{
    if(!value.isObject() || !number(value["volume"],0,2) || !number(value["pan"],-1,1) || !value["mute"].isBool() || !value["mode"].isInt() || int(value["mode"])<0 || int(value["mode"])>2)return false;
    out.mixer.volume=double(value["volume"]);out.mixer.pan=double(value["pan"]);out.mixer.mute=bool(value["mute"]);out.mode=model::AutomationMode(int(value["mode"]));
    const auto curves=value["curves"];if(!curves.isArray() || curves.size()!=3)return false;
    std::set<juce::String> keys;
    for(unsigned lane=0;lane<3;++lane)
    {
        const auto curve=curves[int(lane)],points=curve["points"];
        if(!curve["enabled"].isBool() || !points.isArray() || points.size()>int(model::maxAutomationPointsPerCurve))return false;
        auto& target=out.automation[lane];target.enabled=bool(curve["enabled"]);std::int64_t previous=-1;
        for(const auto& row:*points.getArray())
        {
            if(!row.isArray() || row.size()!=5 || !row[0].isString() || !row[3].isInt() || !number(row[2],lane==1?-1:0,lane==0?2:1) || !number(row[4],1,1))return false;
            const auto key=row[0].toString();const auto origin=key.upToFirstOccurrenceOf(":",false,false);const auto suffix=key.fromFirstOccurrenceOf(":",false,false);
            std::uint64_t source{},tick{};
            if((origin.toStdString()!=link.masterNode && origin.toStdString()!=link.workerNode) || !unsignedId(Json(suffix),source) || !source || suffix!=id(source).toString() || !keys.insert(key).second || !unsignedId(row[1],tick) || tick>std::uint64_t(model::maxTimelineTicks) || std::int64_t(tick)<=previous)return false;
            const auto type=model::AutomationCurveType(int(row[3]));const auto targetKind=model::AutomationTarget(lane);
            if(!model::validAutomationValue(targetKind,double(row[2])) || !model::validAutomationShape(type,double(row[4])) || (lane==2 && type!=model::AutomationCurveType::linear))return false;
            target.points.push_back({origin==local?source:0,model::Tick(tick),double(row[2]),type,double(row[4])});
            out.identities.push_back({source,key.toStdString()});previous=std::int64_t(tick);
        }
    }
    return true;
}
Json linkJson(const model::ClusterMasterLink& l)
{return object({{"id",juce::String(l.id)},{"master",juce::String(l.masterNode)},{"worker",juce::String(l.workerNode)},{"track",id(l.masterTrack)}});}
bool parseLink(const Json& v,model::ClusterMasterLink& l)
{
    if(!uuid(v[audioKeys::id]) || !uuid(v[audioKeys::master]) || !uuid(v[audioKeys::worker]) || !unsignedId(v[audioKeys::track],l.masterTrack))return false;
    l.id=v[audioKeys::id].toString().toStdString();l.masterNode=v[audioKeys::master].toString().toStdString();l.workerNode=v[audioKeys::worker].toString().toStdString();return model::validClusterMasterLink(l);
}
bool parseLoopFrame(const Json& value,std::uint64_t frame,std::uint64_t& loopFrame)
{
    if(!value.hasProperty(audioKeys::loopFrame))return true;
    return bool(value[audioKeys::playing]) && unsignedId(value[audioKeys::loopFrame],loopFrame) &&
           loopFrame && loopFrame<=frame && frame-loopFrame<engine::clusterBlockFrames;
}
bool audioEnvelope(const Json& v)
{
    // A fixed schema proves the 7,000-byte bound without serializing PCM twice.
    // Reject unknown fields too: a short valid payload cannot conceal a large extra value.
    const auto* body=v.getDynamicObject();if(!body || body->getProperties().size()>16)return false;
    const auto kind=v[audioKeys::kind].toString();if(kind!="audio-block" && kind!="audio-request" && kind!="audio-midi")return false;
    const auto& fields=body->getProperties();for(int i=0;i<fields.size();++i)
    {
        const auto name=fields.getName(i).toString();
        if(name=="version" || name=="kind" || name=="origin" || name=="link" || name=="generation" || name=="request" || name=="sequence" || name=="epoch" || name=="frame")continue;
        if(kind=="audio-block" && name=="pcm" || kind=="audio-request" && (name=="tick" || name=="rate" || name=="playing" || name=="loopFrame") || kind=="audio-midi" && (name=="object" || name=="status" || name=="first" || name=="second" || name=="source"))continue;return false;
    }
    std::uint64_t sequence{},epoch{},frame{};model::ClusterMasterLink link;
    if(!v[audioKeys::version].isInt() || int(v[audioKeys::version])!=1 || !uuid(v[audioKeys::origin]) || !uuid(v[audioKeys::generation]) || !v[audioKeys::request].isString() || v[audioKeys::request].toString().isNotEmpty() && !uuid(v[audioKeys::request]) || !unsignedId(v[audioKeys::sequence],sequence) || !unsignedId(v[audioKeys::epoch],epoch) || !epoch || !unsignedId(v[audioKeys::frame],frame) || !parseLink(v[audioKeys::link],link))return false;
    if(v[audioKeys::link].getDynamicObject()->getProperties().size()!=4)return false;
    if(kind=="audio-block")
    {
        const auto pcm=v[audioKeys::pcm].toString();if(!v[audioKeys::pcm].isString() || pcm.getNumBytesAsUTF8()!=5464)return false;
        const auto* data=pcm.toRawUTF8();for(unsigned i=0;i<5464;++i){const auto ch=data[i];if(!(ch>='A' && ch<='Z' || ch>='a' && ch<='z' || ch>='0' && ch<='9' || ch=='+' || ch=='/' || ch=='='))return false;}return true;
    }
    if(kind=="audio-request")
    {
        std::uint64_t loopFrame{};
        return number(v[audioKeys::tick],0,model::maxTimelineTicks) && v[audioKeys::rate].isInt() &&
               (int(v[audioKeys::rate])==44100 || int(v[audioKeys::rate])==48000 || int(v[audioKeys::rate])==96000) &&
               v[audioKeys::playing].isBool() && parseLoopFrame(v,frame,loopFrame);
    }
    return v[audioKeys::object].isString() && v[audioKeys::object].toString().length()<=64 && v[audioKeys::object].toString().containsOnly("0123456789abcdef:") && v[audioKeys::status].isInt() && int(v[audioKeys::status])>=0x80 && int(v[audioKeys::status])<=0xef && v[audioKeys::first].isInt() && number(v[audioKeys::first],0,127) && v[audioKeys::second].isInt() && number(v[audioKeys::second],0,127) && v[audioKeys::source].isInt() && int(v[audioKeys::source])>=0 && int(v[audioKeys::source])<=2;
}
std::optional<engine::ClusterAudioBlock> audioBlock(const Json& v,model::ObjectId track)
{
    engine::ClusterAudioBlock block;block.track=track;
    if(!unsignedId(v[audioKeys::epoch],block.epoch) || !unsignedId(v[audioKeys::frame],block.frame) || !v[audioKeys::pcm].isString())return {};
    const auto pcm=v[audioKeys::pcm].toString();if(pcm.getNumBytesAsUTF8()!=5464)return {};std::array<unsigned char,engine::clusterBlockFrames*8> decoded{};std::size_t count{};
    if(mbedtls_base64_decode(decoded.data(),decoded.size(),&count,reinterpret_cast<const unsigned char*>(pcm.toRawUTF8()),5464)!=0 || count!=decoded.size())return {};
    const auto* data=decoded.data();for(std::size_t i=0;i<block.pcm.size();++i){const auto n=i*4;const auto bits=std::uint32_t(data[n]) | std::uint32_t(data[n+1])<<8 | std::uint32_t(data[n+2])<<16 | std::uint32_t(data[n+3])<<24;block.pcm[i]=std::bit_cast<float>(bits);if(!std::isfinite(block.pcm[i]) || std::abs(block.pcm[i])>64)return {};}return block;
}
bool sendAudioBlock(const std::shared_ptr<MasterSyncWire>& wire,const juce::String& peer,const Json& base,const engine::ClusterAudioBlock& block,std::uint64_t connection=0)
{
    std::array<unsigned char,engine::clusterBlockFrames*8> bytes{};for(std::size_t i=0;i<block.pcm.size();++i){const auto bits=std::bit_cast<std::uint32_t>(block.pcm[i]);for(unsigned n=0;n<4;++n)bytes[i*4+n]=std::uint8_t(bits>>(n*8));}
    std::array<unsigned char,5465> encoded{};std::size_t count{};if(mbedtls_base64_encode(encoded.data(),encoded.size(),&count,bytes.data(),bytes.size())!=0 || count!=5464)return false;
    auto v=base.clone();v.getDynamicObject()->setProperty(audioKeys::epoch,id(block.epoch));v.getDynamicObject()->setProperty(audioKeys::frame,id(block.frame));v.getDynamicObject()->setProperty(audioKeys::pcm,juce::String::fromUTF8(reinterpret_cast<const char*>(encoded.data()),int(count)));return wire->send(peer,v,connection);
}
}
Json MasterSyncWire::capabilities() const
{
    auto caps=offline_?offline_->capabilities():object({{"version",1}});
    caps.getDynamicObject()->setProperty(audioKeys::c34MasterSync,object({{"version",1},{"worker",worker_},{"tracks",1},{"contents",1},{"performance",1},{"loopFrame",1},{"presentation",1},{"transport",1},{"meters",1},{"projectLifecycle",1},{"remoteHost",1},{"unifiedHost",1},{"remoteEditorWire",1},{"engineRevision",jobEngineRevision()}}));return caps;
}
void MasterSyncWire::connected(const juce::String& peer,const Json& caps)
{
    if(offline_)offline_->connected(peer,caps);
    const auto c=caps[audioKeys::c34MasterSync];
    std::lock_guard lock(mutex_);
    if(performanceErrors_.size()>=maxChannels && !performanceErrors_.contains(peer))return;
    audio_.erase(peer);audioConnections_.erase(peer);audioTimings_.erase(peer);connections_.erase(peer);
    displayOut_.erase(peer);remotePeers_.erase(peer);projectPeers_.erase(peer);projectsOut_.erase(peer);std::erase_if(projectsIn_,[&](const auto& m){return m.peer==peer;});meterPeers_.erase(peer);metersIn_.erase(peer);metersOut_.erase(peer);peers_.erase(peer);trackPeers_.erase(peer);contentPeers_.erase(peer);performancePeers_.erase(peer);loopFramePeers_.erase(peer);presentationPeers_.erase(peer);transportPeers_.erase(peer);
    performanceErrors_[peer]="missingCapability";
    if(c[audioKeys::version].isInt() && int(c[audioKeys::version])==1 && c[audioKeys::worker].isBool() && bool(c[audioKeys::worker])!=worker_ && peers_.size()<maxChannels){peers_.insert(peer);if(c[audioKeys::tracks].isInt() && int(c[audioKeys::tracks])==1)trackPeers_.insert(peer);if(c[audioKeys::contents].isInt() && int(c[audioKeys::contents])==1 && trackPeers_.contains(peer))contentPeers_.insert(peer);}
    if(contentPeers_.contains(peer) && c[audioKeys::performance].isInt() && int(c[audioKeys::performance])==1)
    {
        const auto revision=c.hasProperty("engineRevision")?c["engineRevision"]:caps["engineRevision"];
        if(revision.isString() && revision.toString()==jobEngineRevision()){performancePeers_.insert(peer);performanceErrors_[peer].clear();}
        else performanceErrors_[peer]="incompatibleRevision";
    }
    if(trackPeers_.contains(peer) && c["presentation"].isInt() && int(c["presentation"])==1)presentationPeers_.insert(peer);
    if(peers_.contains(peer) && c["transport"].isInt() && int(c["transport"])==1)transportPeers_.insert(peer);
    if(performancePeers_.contains(peer) && c[audioKeys::loopFrame].isInt() && int(c[audioKeys::loopFrame])==1)loopFramePeers_.insert(peer);
    if(performancePeers_.contains(peer) && c["meters"].isInt() && int(c["meters"])==1)meterPeers_.insert(peer);
    if(performancePeers_.contains(peer) && int(c["projectLifecycle"])==1)projectPeers_.insert(peer);
    if(peers_.contains(peer) && c["remoteHost"].isInt() && int(c["remoteHost"])==1)remotePeers_.insert(peer);
    unifiedPeers_.erase(peer);if(remotePeers_.contains(peer) && c["unifiedHost"].isInt() && int(c["unifiedHost"])==1)unifiedPeers_.insert(peer);
    editorPeers_.erase(peer);if(unifiedPeers_.contains(peer) && c["remoteEditorWire"].isInt() && int(c["remoteEditorWire"])==1)editorPeers_.insert(peer);
    if(peers_.contains(peer))connections_[peer]=++connectionSerial_;
}
void MasterSyncWire::disconnected(const juce::String& peer)
{
    {std::lock_guard lock(mutex_);audioTimings_.erase(peer);editorPeers_.erase(peer);editorControl_.erase(peer);editorFrames_.erase(peer);std::erase_if(editorImagesIn_,[&](const auto& message){return message.peer==peer;});}
    if(offline_)offline_->disconnected(peer);
    std::lock_guard lock(mutex_);unifiedPeers_.erase(peer);displayOut_.erase(peer);remotePeers_.erase(peer);projectPeers_.erase(peer);projectsOut_.erase(peer);std::erase_if(projectsIn_,[&](const auto& m){return m.peer==peer;});meterPeers_.erase(peer);metersIn_.erase(peer);metersOut_.erase(peer);peers_.erase(peer);connections_.erase(peer);performanceErrors_.erase(peer);audioConnections_.erase(peer);trackPeers_.erase(peer);contentPeers_.erase(peer);performancePeers_.erase(peer);loopFramePeers_.erase(peer);presentationPeers_.erase(peer);transportPeers_.erase(peer);audio_.erase(peer);outgoing_.erase(peer);if(auto at=extended_.find(peer);at!=extended_.end()){extendedBytes_-=at->second.bytes;extended_.erase(at);}
    std::erase_if(incoming_,[&](const auto& m){return m.peer==peer;});
}
bool MasterSyncWire::unifiedSupported(const juce::String& peer) const{std::lock_guard lock(mutex_);return unifiedPeers_.contains(peer);}
bool MasterSyncWire::editorSupported(const juce::String& peer) const{std::lock_guard lock(mutex_);return editorPeers_.contains(peer);}
bool MasterSyncWire::remoteSupported(const juce::String& peer) const{std::lock_guard lock(mutex_);return remotePeers_.contains(peer);}
bool MasterSyncWire::online(const juce::String& peer) const{std::lock_guard lock(mutex_);return peers_.contains(peer);}
std::uint64_t MasterSyncWire::connection(const juce::String& peer) const{std::lock_guard lock(mutex_);const auto at=connections_.find(peer);return at==connections_.end()?0:at->second;}
bool MasterSyncWire::tracksSupported(const juce::String& peer) const{std::lock_guard lock(mutex_);return trackPeers_.contains(peer);}
bool MasterSyncWire::contentsSupported(const juce::String& peer) const{std::lock_guard lock(mutex_);return contentPeers_.contains(peer);}
bool MasterSyncWire::performanceSupported(const juce::String& peer) const{std::lock_guard lock(mutex_);return performancePeers_.contains(peer);}
bool MasterSyncWire::loopFrameSupported(const juce::String& peer) const{std::lock_guard lock(mutex_);return loopFramePeers_.contains(peer);}
juce::String MasterSyncWire::performanceError(const juce::String& peer) const{std::lock_guard lock(mutex_);const auto at=performanceErrors_.find(peer);return at==performanceErrors_.end()?juce::String("offline"):at->second;}
bool MasterSyncWire::presentationSupported(const juce::String& peer) const{std::lock_guard lock(mutex_);return presentationPeers_.contains(peer);}
bool MasterSyncWire::transportSupported(const juce::String& peer) const{std::lock_guard lock(mutex_);return transportPeers_.contains(peer);}
void MasterSyncWire::setAudioTransport(AudioReceiver receiver,AudioProducer producer){std::lock_guard lock(mutex_);audioReceiver_=std::move(receiver);audioProducer_=std::move(producer);audioConnections_=connections_;}
bool MasterSyncWire::canReceive(const juce::String&) const{std::lock_guard lock(mutex_);return incoming_.size()<maxInbox;}
bool MasterSyncWire::receive(const juce::String& peer,const Json& v)
{
    const auto type=v[audioKeys::type].toString();
    if(type=="c38-editor")
    {
        const auto body=v["body"];const auto kind=body["kind"].toString();
        if(!body.isObject() || !kind.startsWith("editor-") || encodeState(v).getNumBytesAsUTF8()>6200)return true;
        std::lock_guard lock(mutex_);if(!editorPeers_.contains(peer))return true;
        editorJsonReceived_+=encodeState(v).getNumBytesAsUTF8();
        if(kind=="editor-frame"){if(editorImagesIn_.size()<128)editorImagesIn_.push_back({peer,body.clone(),connections_[peer]});return true;}
        if(kind=="editor-input" && body["input"]["kind"].isInt() && int(body["input"]["kind"])==int(control::EditorInputKind::move) && !incoming_.empty())
        {auto& previous=incoming_.back();if(previous.peer==peer && previous.connection==connections_[peer] && previous.body["kind"].toString()==kind && previous.body["request"]==body["request"] && previous.body["input"]["kind"].isInt() && int(previous.body["input"]["kind"])==int(control::EditorInputKind::move)){previous.body=body.clone();return true;}}
        if(incoming_.size()>=maxInbox)return true;
        incoming_.push_back({peer,body.clone(),connections_[peer]});return true;
    }
    if(type=="c36-project")
    {
        if(!v.isObject() || !v["body"].isObject() || encodeState(v).getNumBytesAsUTF8()>7000)return false;
        std::lock_guard lock(mutex_);if(!projectPeers_.contains(peer) || projectsIn_.size()>=128)return false;
        projectsIn_.push_back({peer,v["body"].clone(),connections_[peer]});return true;
    }
    if(type=="c38-display")
    {
        const auto body=v["body"];if(body["kind"].toString()!="remote-meters" || !body["part"].isInt() || int(body["part"])<0 || int(body["part"])>32 || encodeState(v).getNumBytesAsUTF8()>12000)return true;
        std::lock_guard lock(mutex_);if(!unifiedPeers_.contains(peer) || incoming_.size()>=maxInbox)return true;
        incoming_.push_back({peer,body.clone(),connections_[peer]});return true;
    }
    if(type=="c35-meters")
    {
        if(worker_ || !v.isObject() || v.getDynamicObject()->getProperties().size()>3 || !meterEnvelope(v["body"]))return true;
        const auto body=v["body"];std::lock_guard lock(mutex_);if(!meterPeers_.contains(peer))return true;
        const auto key=body["link"]["id"].toString()+":"+body["part"].toString();auto& queue=metersIn_[peer];if(queue.size()>=256 && !queue.contains(key))return true;
        queue[key]={body.clone(),juce::Time::getMillisecondCounterHiRes(),connections_[peer]};++metersReceived_;return true;
    }
    if(type=="c34-audio")
    {
        const auto* frame=v.getDynamicObject();if(!frame || frame->getProperties().size()>3 || !audioEnvelope(v[audioKeys::body]))return false;
        std::lock_guard lock(mutex_);if(!performancePeers_.contains(peer))return false;
        if(!audioConnections_.contains(peer) || audioConnections_[peer]!=connections_[peer])return true;
        const auto kind=v[audioKeys::body][audioKeys::kind].toString();if(kind!="audio-request" && kind!="audio-block" && kind!="audio-midi")return false;
        if(!worker_ && kind=="audio-block")
        {
            const auto body=v[audioKeys::body];std::uint64_t epoch{},frame{};
            if(unsignedId(body[audioKeys::epoch],epoch) && unsignedId(body[audioKeys::frame],frame))
            {
                auto& timing=audioTimings_[peer];const AudioStamp key{body[audioKeys::generation].toString(),body[audioKeys::link][audioKeys::id].toString(),epoch,frame};
                if(const auto at=timing.pending.find(key);at!=timing.pending.end())
                {
                    const auto elapsed=juce::Time::getMillisecondCounterHiRes()-at->second;timing.pending.erase(at);
                    if(elapsed>=0 && elapsed<300000){if(!timing.count)timing.minimum=elapsed;timing.minimum=std::min(timing.minimum,elapsed);timing.maximum=std::max(timing.maximum,elapsed);timing.sum+=elapsed;++timing.count;timing.samples.push_back(elapsed);if(timing.samples.size()>2048)timing.samples.pop_front();}
                }
            }
        }
        if(audioReceiver_ && audioReceiver_(peer,v[audioKeys::body]))return true;
        if(kind=="audio-block")return true;
        if(incoming_.size()>=maxInbox)return false;incoming_.push_back({peer,v[audioKeys::body].clone()});return true;
    }
    if(type!="c34" && type!="c34-content")return offline_ && offline_->receive(peer,v);
    std::lock_guard lock(mutex_);const bool extended=type=="c34-content";
    if(extended && !contentPeers_.contains(peer))return false;
    if(!peers_.contains(peer) || incoming_.size()>=maxInbox || !uuid(v[audioKeys::transfer]) || !v[audioKeys::index].isInt() || !v[audioKeys::count].isInt() || int(v[audioKeys::count])<1 || int(v[audioKeys::count])>(extended?maxContentChunks:maxChunks) || int(v[audioKeys::index])<0 || int(v[audioKeys::index])>=int(v[audioKeys::count]) || !v[audioKeys::data].isString() || v[audioKeys::data].toString().getNumBytesAsUTF8()>std::size_t(chunkSize))return false;
    incoming_.push_back({peer,v.clone(),connections_[peer]});return true;
}
Json MasterSyncWire::meterDiagnostics() const
{
    std::lock_guard lock(mutex_);auto timings=array();
    for(const auto& [peer,t]:audioTimings_)if(t.count && !t.samples.empty())
    {std::vector<double> values(t.samples.begin(),t.samples.end());std::sort(values.begin(),values.end());timings.append(object({{"peer",peer},{"samples",id(t.count)},{"windowSamples",int(values.size())},{"minimumMs",t.minimum},{"meanMs",t.sum/double(t.count)},{"p50Ms",values[(values.size()-1)/2]},{"p95Ms",values[(values.size()-1)*95/100]},{"maximumMs",t.maximum}}));}
    return object({{"sent",id(metersSent_)},{"bytes",id(metersBytes_)},{"received",id(metersReceived_)},{"intervalMs",meterIntervalMs},{"expiryMs",meterExpiryMs},{"lastSample",lastMeterSample_},{"editorJsonSentBytes",id(editorJsonSent_)},{"editorJsonReceivedBytes",id(editorJsonReceived_)},{"editorImageChunksSent",id(editorChunksSent_)},{"editorImageChunksDropped",id(editorChunksDropped_)},{"editorByteScope","c38-editor JSON envelopes; excludes TLS, socket framing and Ethernet"},{"audioRequestReply",timings},{"audioTimingScope","same-clock request enqueue/reply RTT including output queue and worker processing; separate from stream buffering and physical device latency"}});
}
void MasterSyncWire::measureAudioRequest(const juce::String& peer,const Json& body)
{
    if(worker_ || body[audioKeys::kind].toString()!="audio-request")return;
    std::uint64_t epoch{},frame{};if(!unsignedId(body[audioKeys::epoch],epoch) || !unsignedId(body[audioKeys::frame],frame))return;
    auto& timing=audioTimings_[peer];if(timing.pending.size()>=2048)timing.pending.erase(std::min_element(timing.pending.begin(),timing.pending.end(),[](const auto& a,const auto& b){return a.second<b.second;}));
    timing.pending[{body[audioKeys::generation].toString(),body[audioKeys::link][audioKeys::id].toString(),epoch,frame}]=juce::Time::getMillisecondCounterHiRes();
}
bool MasterSyncWire::sendMeters(const juce::String& peer,const Json& message,std::uint64_t expectedConnection)
{
    if(!worker_ || !meterEnvelope(message))return false;
    std::unique_lock lock(mutex_,std::try_to_lock);if(!lock || !meterPeers_.contains(peer) || connections_[peer]!=expectedConnection)return false;
    const auto key=message["link"]["id"].toString()+":"+message["part"].toString();auto& queue=metersOut_[peer];if(queue.size()>=256 && !queue.contains(key))return false;
    queue[key]={message,juce::Time::getMillisecondCounterHiRes(),expectedConnection};lastMeterSample_=message;return true;
}
std::vector<MasterSyncWire::MeterMessage> MasterSyncWire::drainMeters()
{
    std::lock_guard lock(mutex_);std::vector<MeterMessage> result;const auto now=juce::Time::getMillisecondCounterHiRes();
    for(auto& [peer,queue]:metersIn_)for(auto& [key,p]:queue)if(now-p.time<meterExpiryMs && connections_.contains(peer) && connections_[peer]==p.connection)result.push_back({peer,std::move(p.body),p.time,p.connection});
    metersIn_.clear();return result;
}
bool MasterSyncWire::send(const juce::String& peer,const Json& message,std::uint64_t expectedConnection)
{
    const auto kind=message[audioKeys::kind].toString();
    if(kind.startsWith("editor-"))
    {
        if(encodeState(message).getNumBytesAsUTF8()>6000 || !uuid(message["request"]))return false;
        std::lock_guard lock(mutex_);if(!editorPeers_.contains(peer) || expectedConnection && connections_[peer]!=expectedConnection)return false;
        if(kind=="editor-status" && message["status"]["state"].toString()!="active")editorFrames_[peer].erase(message["request"].toString());
        MeterMessage packet{peer,message,juce::Time::getMillisecondCounterHiRes(),connections_[peer]};
        if(kind=="editor-frame")
        {
            auto& windows=editorFrames_[peer];const auto key=message["request"].toString();if(windows.size()>=4 && !windows.contains(key))return false;
            auto& queue=windows[key];if(int(message["part"])==0){editorChunksDropped_+=queue.size();queue.clear();}if(queue.size()>=26)return false;queue.push_back(std::move(packet));return true;
        }
        auto& queue=editorControl_[peer];
        if(kind=="editor-input" && message["input"]["kind"].isInt() && int(message["input"]["kind"])==int(control::EditorInputKind::move) && !queue.empty())
        {auto& previous=queue.back();if(previous.body["kind"].toString()==kind && previous.body["request"]==message["request"] && previous.body["input"]["kind"].isInt() && int(previous.body["input"]["kind"])==int(control::EditorInputKind::move)){previous=std::move(packet);return true;}}
        if(queue.size()>=128)return false;queue.push_back(std::move(packet));return true;
    }
    if(kind=="remote-meters")
    {
        if(!message["part"].isInt() || int(message["part"])<0 || int(message["part"])>32 || encodeState(message).getNumBytesAsUTF8()>12000)return false;
        std::lock_guard lock(mutex_);if(!unifiedPeers_.contains(peer))return false;
        displayOut_[peer][int(message["part"])]=MeterPacket{message,juce::Time::getMillisecondCounterHiRes(),connections_[peer]};return true;
    }
    if(kind=="audio-request" || kind=="audio-block" || kind=="audio-midi")
    {
        if(!audioEnvelope(message))return false;auto frame=audioKeys::make({{audioKeys::type,"c34-audio"},{audioKeys::body,message}});
        std::lock_guard lock(mutex_);if(!performancePeers_.contains(peer) || expectedConnection && connections_[peer]!=expectedConnection || audio_[peer].size()>=64)return false;measureAudioRequest(peer,message);audio_[peer].push_back(std::move(frame));return true;
    }
    const auto data=encodeState(message);const auto total=data.getNumBytesAsUTF8();if(total>maxContentBytes)return false;
    std::vector<juce::String> chunks;chunks.reserve((total+chunkSize-1)/chunkSize);const auto* utf8=data.toRawUTF8();
    for(std::size_t offset=0;offset<total;)
    {
        auto bytes=std::min(std::size_t(chunkSize),total-offset);
        // End before a UTF-8 code point, never inside its continuation bytes.
        if(offset+bytes<total)while(bytes && (static_cast<unsigned char>(utf8[offset+bytes])&0xc0)==0x80)--bytes;
        if(!bytes)return false;chunks.push_back(juce::String::fromUTF8(utf8+offset,int(bytes)));offset+=bytes;
    }
    const auto count=int(chunks.size());
    if(count<1 || count>maxContentChunks)return false;
    std::lock_guard lock(mutex_);if(!peers_.contains(peer) || expectedConnection && connections_[peer]!=expectedConnection)return false;
    auto& queue=outgoing_[peer];
    if(count>maxChunks)
    {
        if(!contentPeers_.contains(peer) || extended_.contains(peer) || !queue.empty() || extendedBytes_>maxExtendedBudget-total)return false;
        extendedBytes_+=total;extended_.emplace(peer,Extended{juce::Uuid().toString(),std::move(chunks),0,total});return true;
    }
    if(queue.size()+std::size_t(count)>maxPeerQueue)return false;
    const auto transfer=juce::Uuid().toString();
    for(int i=0;i<count;++i)queue.push_back(object({{"type","c34"},{"transfer",transfer},{"index",i},{"count",count},{"data",chunks[std::size_t(i)]}}));
    return true;
}
std::optional<Json> MasterSyncWire::outgoing(const juce::String& peer)
{
    {std::lock_guard lock(mutex_);auto& queue=projectsOut_[peer];if(!queue.empty()){auto v=std::move(queue.front());queue.pop_front();return object({{"type","c36-project"},{"body",v}});}}

    {std::lock_guard lock(mutex_);if(audioProducer_)audioProducer_([&](const juce::String& destination,const Json& body){if(!performancePeers_.contains(destination) || !audioConnections_.contains(destination) || audioConnections_[destination]!=connections_[destination] || audio_[destination].size()>=64 || !audioEnvelope(body))return false;measureAudioRequest(destination,body);audio_[destination].push_back(audioKeys::make({{audioKeys::type,"c34-audio"},{audioKeys::body,body}}));return true;});audioTurn_=!audioTurn_;auto& audio=audio_[peer];if(audioTurn_ && !audio.empty()){auto result=std::move(audio.front());audio.pop_front();return result;}}
    turn_=!turn_;if(turn_ && offline_)if(auto v=offline_->outgoing(peer))return v;
    {std::lock_guard lock(mutex_);
        auto& audio=audio_[peer];const auto takeAudio=[&]()->std::optional<Json>{if(audio.empty())return {};auto result=std::move(audio.front());audio.pop_front();return result;};
        // Inputs/status are bounded interactive control, ahead of bulk content.
        auto& interactive=editorControl_[peer];const auto now=juce::Time::getMillisecondCounterHiRes();
        while(!interactive.empty()){auto packet=std::move(interactive.front());interactive.pop_front();if(packet.connection==connections_[peer] && now-packet.received<1000){auto frame=object({{"type","c38-editor"},{"body",packet.body}});editorJsonSent_+=encodeState(frame).getNumBytesAsUTF8();return frame;}}
        if(auto at=extended_.find(peer);at!=extended_.end())
        {
            auto& t=at->second;auto frame=object({{"type","c34-content"},{"transfer",t.transfer},{"index",int(t.next)},{"count",int(t.chunks.size())},{"data",t.chunks[t.next]}});
            if(++t.next==t.chunks.size()){extendedBytes_-=t.bytes;extended_.erase(at);}return frame;
        }
        auto it=outgoing_.find(peer);if(it!=outgoing_.end() && !it->second.empty()){auto result=std::move(it->second.front());it->second.pop_front();return result;}if(auto result=takeAudio())return result;}
    if(!turn_ && offline_)if(auto v=offline_->outgoing(peer))return v;
    // Meter frames use idle connection capacity only; coalesce and expire them.
    {std::lock_guard lock(mutex_);auto& queue=metersOut_[peer];const auto now=juce::Time::getMillisecondCounterHiRes();
        while(!queue.empty()){auto it=queue.begin();auto packet=std::move(it->second);queue.erase(it);if(now-packet.time<meterExpiryMs && connections_.contains(peer) && connections_[peer]==packet.connection){auto frame=object({{"type","c35-meters"},{"body",packet.body}});++metersSent_;metersBytes_+=encodeState(frame).getNumBytesAsUTF8();return frame;}}}
    {std::lock_guard lock(mutex_);auto& queue=displayOut_[peer];const auto now=juce::Time::getMillisecondCounterHiRes();
        while(!queue.empty()){auto it=queue.begin();auto packet=std::move(it->second);queue.erase(it);if(now-packet.time<250 && connections_.contains(peer) && connections_[peer]==packet.connection)return object({{"type","c38-display"},{"body",packet.body}});}}
    // Images use only idle capacity. Replace an unfinished old frame on each
    // new frame and expire queued parts; audio/control/transport always win.
    {std::lock_guard lock(mutex_);auto& windows=editorFrames_[peer];const auto now=juce::Time::getMillisecondCounterHiRes();
        for(auto at=windows.begin();at!=windows.end();){auto& queue=at->second;while(!queue.empty()){auto packet=std::move(queue.front());queue.pop_front();if(packet.connection==connections_[peer] && now-packet.received<250){auto frame=object({{"type","c38-editor"},{"body",packet.body}});editorJsonSent_+=encodeState(frame).getNumBytesAsUTF8();++editorChunksSent_;return frame;}++editorChunksDropped_;}at=windows.erase(at);}}
    return {};
}
std::vector<MasterSyncWire::Message> MasterSyncWire::drain()
{std::lock_guard lock(mutex_);std::vector<Message> result;result.reserve(incoming_.size()+editorImagesIn_.size());while(!incoming_.empty()){result.push_back(std::move(incoming_.front()));incoming_.pop_front();}while(!editorImagesIn_.empty()){result.push_back(std::move(editorImagesIn_.front()));editorImagesIn_.pop_front();}return result;}

bool MasterSyncWire::projectSupported(const juce::String& peer) const
{std::lock_guard lock(mutex_);return projectPeers_.contains(peer);}
std::vector<juce::String> MasterSyncWire::projectPeerIds(bool compatibleOnly) const
{std::lock_guard lock(mutex_);const auto& peers=compatibleOnly?projectPeers_:peers_;return {peers.begin(),peers.end()};}
bool MasterSyncWire::sendProject(const juce::String& peer,const Json& body)
{
    if(!body.isObject() || encodeState(body).getNumBytesAsUTF8()>6800)return false;
    std::lock_guard lock(mutex_);auto& queue=projectsOut_[peer];if(!projectPeers_.contains(peer) || queue.size()>=32)return false;
    queue.push_back(body.clone());return true;
}
std::vector<MasterSyncWire::ProjectMessage> MasterSyncWire::drainProjects()
{
    std::lock_guard lock(mutex_);std::vector<ProjectMessage> result;
    while(!projectsIn_.empty()){auto message=std::move(projectsIn_.front());projectsIn_.pop_front();if(connections_.contains(message.peer) && connections_[message.peer]==message.connection)result.push_back(std::move(message));}
    return result;
}
void MasterSyncWire::invalidateProjectAudio()
{std::lock_guard lock(mutex_);audio_.clear();audioConnections_.clear();metersIn_.clear();metersOut_.clear();audioReceiver_={};audioProducer_={};}

struct MasterSync::Impl
{
    control::CommandService& commands;juce::String node;bool worker;std::filesystem::path storage;std::shared_ptr<MasterSyncWire> wire;
    std::uint64_t projectGeneration;
    SharedAssets assets;
    Processing processing;
    std::unique_ptr<TransportSync> transport;
    std::unique_ptr<ProjectLifecycle> lifecycle;bool lifecycleAudioSuspended{};
    std::unique_ptr<RemoteHostControl> remote;
    std::unique_ptr<HostResources> resources;
    std::uint64_t inputOverflows{};
    std::array<double,5> pumpMaxMs{};
    struct AudioBinding
    {
        juce::String peer,generation,link,master,worker,masterTrack,clock;model::ObjectId track{};std::string token;std::uint64_t connection{};
        std::vector<std::pair<model::ObjectId,juce::String>> inputs;bool loopFrame{};
        bool operator==(const AudioBinding&) const=default;
    };
    std::vector<AudioBinding> audioBindings;
    std::vector<engine::ClusterAudioRoute> audioRoutes;
    ~Impl(){commands.setClusterExportValidator({});if(!worker){commands.setClusterMeterProvider({});commands.clusterAudioEngine().clusterStream().publishRoutes({});}wire->setAudioTransport({});}
    void publishAudioReceiver()
    {
        std::vector<AudioBinding> next;
        auto* stream=&commands.clusterAudioEngine().clusterStream();
        for(auto& [key,c]:channels)if(c.ready && c.performance)
        {
            auto project=commands.clusterProject();const auto active=std::find_if(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==c.track;});
            if(active!=project->tracks.end() && active->clusterPlayback.mode!=c.audioMode)
            {
                c.audioMode=active->clusterPlayback.mode;c.renderError.clear();
                if(c.audioMode!=model::ClusterPlaybackMode::render)
                {
                    if(worker && c.renderBusy){processing.revoke(token(c));c.processingRevision=UINT64_MAX;c.liveFactory.reset();}
                    c.renderBusy=false;c.renderSource.reset();c.renderRequest.clear();c.renderFingerprint.clear();
                    if(!c.renderPath.empty()){std::error_code ec;std::filesystem::remove(std::filesystem::u8path(c.renderPath),ec);c.renderPath.clear();}
                }
            }
            if(active==project->tracks.end() || active->clusterPlayback.mode!=model::ClusterPlaybackMode::live || wire->performanceError(c.peer).isNotEmpty())
            {if(worker && !c.renderBusy && c.processingRevision!=UINT64_MAX){processing.revoke(token(c));c.processingRevision=UINT64_MAX;c.liveFactory.reset();}continue;}
            if(worker && !configureProcessing(c))continue;
            project=commands.clusterProject();
            if(c.inputRevision!=commands.snapshot().revision)
            {
                std::set<model::ObjectId> midi;for(const auto& t:project->tracks)if(t.kind==model::TrackKind::midi && (worker?model::trackDescendsFrom(*project,t.id,c.track):t.clusterHostId==c.track))midi.insert(t.id);
                c.inputBindings.clear();for(const auto& t:project->tracks)if(t.id==c.track)for(const auto& identity:t.clusterMaster.objects)if(midi.contains(identity.localId))c.inputBindings.emplace_back(identity.localId,juce::String(identity.key));
                c.inputRevision=commands.snapshot().revision;
            }
            next.push_back({c.peer,c.generation,juce::String(c.link.id),juce::String(c.link.masterNode),juce::String(c.link.workerNode),id(c.link.masterTrack),c.processingClock,c.track,token(c),wire->connection(c.peer),c.inputBindings,wire->loopFrameSupported(c.peer)});
        }
        if(!worker)
        {
            std::vector<engine::ClusterAudioRoute> routes;
            for(const auto& track:commands.clusterProject()->tracks)
                if(track.kind==model::TrackKind::clusterHost && track.clusterPlayback.mode==model::ClusterPlaybackMode::live &&
                   routes.size()<engine::clusterStreamSlots)
                {
                    const auto binding=std::find_if(next.begin(),next.end(),[&](const auto& b){return b.track==track.id;});
                    routes.push_back({track.id,binding!=next.end()?binding->connection:0,wire->online(juce::String(track.cluster.nodeId))});
                }
            if(routes!=audioRoutes){audioRoutes=std::move(routes);stream->publishRoutes(audioRoutes);}
        }
        if(next==audioBindings)return;
        audioBindings=next;if(next.empty()){wire->setAudioTransport({});return;}
        const auto receiver=[bindings=next,stream,backend=&processing,isWorker=worker](const juce::String& peer,const Json& v)
        {
            const auto kind=v[audioKeys::kind].toString();if(!isWorker && kind!="audio-block" || isWorker && kind!="audio-request" && kind!="audio-midi")return false;
            if(v[audioKeys::origin].toString()!=peer)return true;const auto link=v[audioKeys::link];
            for(const auto& b:bindings)if(b.peer==peer && b.generation==v[audioKeys::generation].toString() && b.link==link[audioKeys::id].toString() && b.master==link[audioKeys::master].toString() && b.worker==link[audioKeys::worker].toString() && b.masterTrack==link[audioKeys::track].toString())
            {
                if(!isWorker){if(auto block=audioBlock(v,b.track)){block->connection=b.connection;stream->receive(*block);}return true;}
                if(kind=="audio-request")
                {
                    engine::ClusterAudioRequest r;if(!unsignedId(link[audioKeys::track],r.track) || !unsignedId(v[audioKeys::epoch],r.epoch) || !unsignedId(v[audioKeys::frame],r.frame) || r.frame%engine::clusterBlockFrames || r.frame>UINT64_MAX-engine::clusterBlockFrames)return true;
                    r.tick=double(v[audioKeys::tick]);r.sampleRate=int(v[audioKeys::rate]);r.playing=bool(v[audioKeys::playing]);
                    if(!parseLoopFrame(v,r.frame,r.loopFrame))return true;
                    return backend->live(b.token,r);
                }
                engine::ClusterMidiMessage event;event.owner=b.track;if(!unsignedId(v[audioKeys::epoch],event.epoch) || !unsignedId(v[audioKeys::frame],event.frame))return true;
                for(const auto& [local,key]:b.inputs)if(key==v[audioKeys::object].toString()){event.track=local;break;}if(!event.track)return true;
                event.status=std::uint8_t(int(v[audioKeys::status]));event.first=std::uint8_t(int(v[audioKeys::first]));event.second=std::uint8_t(int(v[audioKeys::second]));event.source=std::uint8_t(int(v[audioKeys::source]));return backend->midi(b.token,event);
            }
            return true;
        };
        if(worker){wire->setAudioTransport(receiver);return;}
        const auto producer=[bindings=std::move(next),stream,origin=node](const MasterSyncWire::AudioEnqueue& enqueue)
        {
            const auto base=[&](const AudioBinding& b,const char* kind){return audioKeys::make({{audioKeys::version,1},{audioKeys::kind,kind},{audioKeys::origin,origin},{audioKeys::link,audioKeys::make({{audioKeys::id,b.link},{audioKeys::master,b.master},{audioKeys::worker,b.worker},{audioKeys::track,b.masterTrack}})},{audioKeys::generation,b.generation},{audioKeys::sequence,"0"},{audioKeys::request,""}});};
            engine::ClusterMidiMessage midi;for(unsigned budget=0;budget<512 && stream->midi(midi);++budget)
            {
                if(midi.epoch!=stream->routeEpoch(midi.owner))continue;const auto found=std::find_if(bindings.begin(),bindings.end(),[&](const auto& b){return b.track==midi.owner && b.connection==midi.connection;});if(found==bindings.end())continue;
                juce::String key;for(const auto& [local,identity]:found->inputs)if(local==midi.track){key=identity;break;}if(key.isEmpty()){stream->failMidi();continue;}
                auto v=base(*found,"audio-midi");v.getDynamicObject()->setProperty(audioKeys::object,key);v.getDynamicObject()->setProperty(audioKeys::epoch,id(midi.epoch));v.getDynamicObject()->setProperty(audioKeys::frame,id(midi.frame));v.getDynamicObject()->setProperty(audioKeys::status,int(midi.status));v.getDynamicObject()->setProperty(audioKeys::first,int(midi.first));v.getDynamicObject()->setProperty(audioKeys::second,int(midi.second));v.getDynamicObject()->setProperty(audioKeys::source,int(midi.source));if(!enqueue(found->peer,v))stream->failMidi();
            }
            engine::ClusterAudioRequest request;for(unsigned budget=0;budget<128 && stream->request(request);++budget)
            {
                if(request.epoch!=stream->routeEpoch(request.track))continue;const auto found=std::find_if(bindings.begin(),bindings.end(),[&](const auto& b){return b.track==request.track && b.connection==request.connection;});if(found==bindings.end())continue;
                auto v=base(*found,"audio-request");v.getDynamicObject()->setProperty(audioKeys::epoch,id(request.epoch));v.getDynamicObject()->setProperty(audioKeys::frame,id(request.frame));v.getDynamicObject()->setProperty(audioKeys::tick,request.tick);v.getDynamicObject()->setProperty(audioKeys::rate,int(request.sampleRate));v.getDynamicObject()->setProperty(audioKeys::playing,request.playing);
                if(found->loopFrame && request.loopFrame)v.getDynamicObject()->setProperty(audioKeys::loopFrame,id(request.loopFrame));
                enqueue(found->peer,v);
            }
        };
        wire->setAudioTransport(receiver,producer);
    }
    struct Channel
    {
        std::uint64_t bindingConnection{};
        model::ObjectId track{};model::ClusterMasterLink link;juce::String generation,peer,request,lastRequest;
        std::uint64_t sequence{},base{};bool ready{},conflict{},tracks{},contents{},resumed{},resumeCheck{};Json canonical,observed,pending,deferred,basePayload;
        std::optional<std::uint64_t> acknowledgedSequence;
        std::uint64_t acknowledgedConnection{};
        std::map<std::uint64_t,Json> history;std::size_t historyBytes{};
        std::deque<juce::String> acceptedRequests;
        std::uint64_t capturedRevision{UINT64_MAX};Json captured;
        bool patches{};
        std::map<std::uint64_t,juce::String> historyDigests;
        bool performance{},presentation{};std::uint64_t processingRevision{UINT64_MAX},processingConnection{},renderRevision{};std::shared_ptr<const model::ProjectState> renderSource,processingSource;
        std::shared_ptr<std::atomic<std::uint64_t>> processingMeterSequence;
        std::uint64_t startEpoch{},startConnection{},startSequence{};
        juce::String startPhase,startProblem;
        juce::String renderRequest,renderFingerprint,renderError;std::string renderPath;double renderProgress{};
        bool renderBusy{};double renderSent{};
        model::ClusterPlaybackMode audioMode{model::ClusterPlaybackMode::disabled};
        std::deque<juce::String> renderRequestsSeen;bool processingRendering{};std::shared_ptr<engine::PluginFactory> liveFactory;juce::String processingClock;Json processingClockState;
        std::uint64_t inputRevision{UINT64_MAX};std::vector<std::pair<model::ObjectId,juce::String>> inputBindings;
        struct RemoteMeter {engine::StereoMeter value;double received{},measured{};std::uint64_t epoch{},frame{},connection{},sequence{},project{};juce::String state;};
        std::map<model::ObjectId,RemoteMeter> meters;
        std::uint64_t meterDigestRevision{UINT64_MAX},meterDigestSequence{UINT64_MAX};juce::String meterDigest;
        double sent{};juce::String error,bindingError;
    };
    struct Offer {model::ClusterMasterLink link;juce::String generation,peer,name;double received{};bool patches{};std::uint64_t connection{},project{};double replied{};juce::String replyError;};
    struct Assembly {juce::String transfer,data;int count{},next{};double started{};bool extended{};std::size_t bytes{};std::uint64_t connection{};};
    std::size_t assemblyBytes{};
    std::map<std::string,Channel> channels;std::map<std::string,Offer> offers;std::map<juce::String,Assembly> assemblies;
    std::map<model::ObjectId,juce::String> pendingAssignments;
    std::size_t conflicts{};
    int couplingStrategy{1};juce::String couplingError;
    std::function<bool(const juce::String&,const model::ClusterMasterLink&,bool)> bindingAuthorization;
    std::function<void(const juce::String&,const model::ClusterMasterLink&)> bindingAccepted;
    std::deque<juce::String> retiredGenerations;
    Impl(control::CommandService& c,juce::String n,bool w,std::filesystem::path p,std::shared_ptr<MasterSyncWire> io,bool enableTransport):commands(c),node(std::move(n)),worker(w),storage(std::move(p)),wire(std::move(io)),projectGeneration(c.projectGeneration()),assets(storage.parent_path()/(storage.filename().string()+"-assets")),processing(storage.parent_path()/(storage.filename().string()+"-processing"))
    {
        resources=std::make_unique<HostResources>(commands,node,storage.parent_path()/(storage.filename().string()+"-resources"),
            [this](const juce::String& peer,const Json& body){return wire->unifiedSupported(peer) && wire->online(peer) && wire->send(peer,body);},
            [this](const juce::String& peer){return wire->unifiedSupported(peer) && wire->online(peer)?wire->connection(peer):0;});
        lifecycle=std::make_unique<ProjectLifecycle>(commands,node,worker,storage.parent_path()/(storage.filename().string()+"-project"),wire);
        lifecycle->setSharedAssets(assets);
        remote=std::make_unique<RemoteHostControl>(commands,assets,storage.parent_path()/(storage.filename().string()+"-remote"),
            [this](const juce::String& peer,const Json& body)
            {
                const bool revoked=body["kind"].toString()=="remote-error" && body["error"].toString()=="owner_authorization_lost";
                if(!remoteConnection(peer) && !revoked)return false;
                return wire->online(peer) && wire->remoteSupported(peer) && wire->send(peer,body,wire->connection(peer));
            },[this](const juce::String& peer){return remoteConnection(peer);},node);
        if(!worker)commands.setClusterMeterProvider([this](model::ObjectId track){return remoteMeter(track);});
        if(std::filesystem::exists(storage))
        {
            detail::secureDirectory(storage);
            for(const auto& entry:std::filesystem::directory_iterator(storage))if(entry.path().extension()==".json"){if(++conflicts>=32)break;}
        }
        if(enableTransport)transport=std::make_unique<TransportSync>(commands,node,worker,storage.parent_path()/"c35-conflicts",[this](const juce::String& peer,const Json& body)
        {
            for(auto& [key,channel]:channels)if(channel.ready && channel.peer==peer && wire->transportSupported(peer))
            {auto v=envelope(channel,"transport");v.getDynamicObject()->setProperty("payload",body);return wire->send(peer,v);}return false;
        },[this](model::ObjectId track){return audioRouteStatus(track);});
        commands.setClusterExportValidator([this](const model::ProjectState& project,model::DirectoryAccess* access)
        {return validateExport(project,access);});
    }
    TransportSync::AudioRoute audioRouteStatus(model::ObjectId track) const
    {
        const auto model=commands.clusterMasterTrack(track);
        if(!model)return {};
        const auto peer=juce::String(model->cluster.nodeId);
        if(!wire->online(peer))return {"workerOffline",{}};
        const auto channel=channels.find(model->clusterMaster.id);
        const auto reason=wire->performanceError(peer);
        if(reason.isNotEmpty())return {"networkAudioUnavailable",reason};
        if(channel==channels.end() || !channel->second.ready)return {"channelSync",{}};
        const auto& c=channel->second;
        const auto connection=wire->connection(peer);
        const auto epoch=commands.clusterAudioEngine().clusterStream().routeEpoch(track);
        if(epoch && c.startEpoch==epoch && c.startConnection==connection && c.startSequence==c.sequence)
            return {c.startPhase,c.startProblem,connection,epoch};
        return {"pcmPrefill",{},connection,epoch};
    }
    control::Result validateExport(const model::ProjectState& project,model::DirectoryAccess* access)
    {
        using control::Error;
        if(worker || (project.identity.type==model::ProjectType::cluster && project.identity.coordinator!=node.toStdString()))
            return {Error::clusterExportUnsynchronized};
        for(const auto& track:project.tracks)
        {
            if(track.kind!=model::TrackKind::clusterHost || track.clusterPlayback.mode==model::ClusterPlaybackMode::disabled)continue;
            const auto channel=channels.find(track.clusterMaster.id);
            if(channel==channels.end())return {Error::clusterExportUnsynchronized};
            const auto& c=channel->second;
            const auto connection=wire->connection(c.peer);
            if(c.track!=track.id || !c.ready || !c.performance || !wire->online(c.peer) || !connection ||
               c.acknowledgedConnection!=connection || c.acknowledgedSequence!=c.sequence ||
               !c.pending.isVoid() || !c.deferred.isVoid() || c.conflict || c.renderBusy ||
               c.error.isNotEmpty() || assets.error(token(c)).isNotEmpty() ||
               c.capturedRevision!=commands.snapshot().revision || !c.canonical.isObject() ||
               !c.captured.isObject() || musicalDigest(c.captured)!=musicalDigest(c.canonical))
                return {Error::clusterExportUnsynchronized};
            const auto& render=track.clusterPlayback.rendered;
            if(!render || render->stale || render->sourceDigest!=musicalDigest(c.canonical).toStdString())
                return {Error::clusterExportRenderRequired};
            const auto descriptor=object({{"sha256",juce::String(render->hash)},{"bytes",id(render->bytes)},
                {"frames",id(render->frames)},{"rate",id(render->sampleRate)},{"channels",id(render->channels)}});
            const auto cached=assets.resolve(descriptor,token(c));
            if(cached.empty() || cached!=render->path)
                return {Error::clusterExportRenderRequired};
            if(access && !access->allowVerifiedRead(std::filesystem::u8path(cached)))
                return {Error::clusterExportRenderRequired};
        }
        return {};
    }
    bool currentMeterFrame(std::uint64_t frame) const
    {
        const auto& stream=commands.clusterAudioEngine().clusterStream();const auto current=stream.publishedFrame();
        return frame<=current+engine::clusterBlockFrames && (current<=stream.latencyFrames() || frame+engine::clusterBlockFrames>current-stream.latencyFrames());
    }
    engine::StereoMeter remoteMeter(model::ObjectId track)
    {
        if(commands.projectLifecycleLocked())return {};
        const auto now=juce::Time::getMillisecondCounterHiRes();
        for(auto& [key,c]:channels)if(const auto it=c.meters.find(track);it!=c.meters.end())
        {
            const auto& m=it->second;const auto root=commands.clusterMasterTrack(c.track);
            if(!c.ready || !root || root->clusterPlayback.mode!=model::ClusterPlaybackMode::live || !wire->online(c.peer) || wire->connection(c.peer)!=m.connection || commands.projectGeneration()!=m.project || c.sequence!=m.sequence || now-m.received>=meterExpiryMs || commands.clusterAudioEngine().clusterStream().routeEpoch(c.track)!=m.epoch || !currentMeterFrame(m.frame))return {};
            const auto project=commands.clusterProject();if(std::none_of(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==track && t.kind==model::TrackKind::midi && t.clusterHostId==c.track;}))return {};
            return m.value; // The worker already applies the local Peak/Hold/RMS ballistics.
        }
        return {};
    }
    void receiveMeters(const MasterSyncWire::MeterMessage& packet)
    {
        const auto& v=packet.body;if(worker || v["origin"].toString()!=packet.peer)return;
        const auto link=v["link"];const auto at=channels.find(link["id"].toString().toStdString());if(at==channels.end())return;auto& c=at->second;
        const auto root=commands.clusterMasterTrack(c.track);std::uint64_t epoch{},frame{},sequence{};
        if(!c.ready || !c.performance || !root || root->clusterPlayback.mode!=model::ClusterPlaybackMode::live || c.peer!=packet.peer || c.generation!=v["generation"].toString() || link["master"].toString()!=juce::String(c.link.masterNode) || link["worker"].toString()!=juce::String(c.link.workerNode) || link["track"].toString()!=id(c.link.masterTrack).toString() || packet.connection!=wire->connection(c.peer) || !unsignedId(v["epoch"],epoch) || epoch!=commands.clusterAudioEngine().clusterStream().routeEpoch(c.track) || !unsignedId(v["frame"],frame) || !currentMeterFrame(frame) || !unsignedId(v["sequence"],sequence) || sequence!=c.sequence)return;
        if(c.meterDigestRevision!=commands.snapshot().revision || c.meterDigestSequence!=c.sequence)
        {c.meterDigest=musicalDigest(capture(c));c.meterDigestRevision=commands.snapshot().revision;c.meterDigestSequence=c.sequence;}
        if(v["state"].toString()!=c.meterDigest)return;
        const auto project=commands.clusterProject();
        for(const auto& row:*v["rows"].getArray())
        {
            model::ObjectId local{};for(const auto& identity:root->clusterMaster.objects)if(juce::String(identity.key)==row[0].toString()){local=identity.localId;break;}
            if(!local || std::none_of(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==local && t.kind==model::TrackKind::midi && t.clusterHostId==c.track;}))continue;
            auto& m=c.meters[local];if(m.connection==packet.connection && m.epoch==epoch && frame<=m.frame && m.received)continue;
            m={};m.received=packet.received;m.measured=double(v["measuredMs"]);m.epoch=epoch;m.frame=frame;m.connection=packet.connection;m.sequence=sequence;m.project=commands.projectGeneration();m.state=v["state"].toString();
            if(bool(v["valid"]))for(unsigned n=0;n<2;++n){m.value.peak[n]=float(row[1+int(n)]);m.value.rms[n]=float(row[3+int(n)]);m.value.hold[n]=float(row[5+int(n)]);m.value.clipping[n]=bool(row[7+int(n)]);}
        }
    }
    std::string token(const Channel& c) const{return c.link.id+":"+c.generation.toStdString()+":"+c.peer.toStdString();}
    std::uint64_t remoteConnection(const juce::String& peer) const
    {
        if(commands.projectLifecycleLocked() || !wire->remoteSupported(peer) || !wire->online(peer))return 0;
        return wire->connection(peer);
    }
    Channel savedChannel(const model::Track& track,const juce::String& generation)
    {
        Channel c;c.track=track.id;c.link=track.clusterMaster;c.peer=worker?c.link.masterNode:c.link.workerNode;c.generation=generation;c.bindingConnection=wire->connection(c.peer);
        c.sequence=worker?0:c.link.sequence;c.tracks=wire->tracksSupported(c.peer);c.contents=wire->contentsSupported(c.peer);
        c.performance=wire->performanceSupported(c.peer);c.presentation=wire->presentationSupported(c.peer);c.resumed=true;c.resumeCheck=worker;
        c.observed=capture(c);if(!worker)c.canonical=c.observed;return c;
    }
    bool resumeWorker(const model::ClusterMasterLink& incoming,const juce::String& peer,const juce::String& generation,bool patches)
    {
        if(!worker || couplingStrategy==0 || !wire->online(peer) || std::find(retiredGenerations.begin(),retiredGenerations.end(),generation)!=retiredGenerations.end())return false;
        if(bindingAuthorization && !bindingAuthorization(peer,incoming,false))
        {
            if(couplingStrategy==2)couplingError="manualBindingRequired";
            else if(!bindingAuthorization(peer,incoming,true))couplingError="automaticBindingPermissionRequired";
            return false;
        }
        const auto project=commands.clusterProject();
        const auto candidates=std::count_if(project->tracks.begin(),project->tracks.end(),[&](const auto& t){const auto& saved=t.clusterMaster;return !saved.id.empty() && (saved.id==incoming.id || saved.worker && saved.masterNode==incoming.masterNode && saved.workerNode==incoming.workerNode && saved.masterTrack==incoming.masterTrack);});
        if(candidates>1){couplingError=juce::String::fromUTF8("Mehrdeutige gespeicherte Masterspur-Zuordnung; manuell prüfen");return false;}
        for(const auto& track:project->tracks)
        {
            const auto& saved=track.clusterMaster;
            // A TLS peer alone never authorizes a project binding. Only this
            // exact previously accepted local submix may resume automatically.
            if(track.kind!=model::TrackKind::submix || !saved.worker || saved.id!=incoming.id || saved.masterNode!=peer.toStdString() || saved.workerNode!=node.toStdString() || saved.masterTrack!=incoming.masterTrack || saved.masterNode!=incoming.masterNode || saved.workerNode!=incoming.workerNode)continue;
            if(auto old=channels.find(saved.id);old!=channels.end())
            {
                if(old->second.generation==generation)return true;
                retiredGenerations.push_back(old->second.generation);while(retiredGenerations.size()>128)retiredGenerations.pop_front();
                release(old->second);channels.erase(old);
            }
            auto c=savedChannel(track,generation);c.bindingConnection=wire->connection(peer);c.patches=c.contents && patches;
            if(!c.observed.isObject())return false;
            channels.emplace(saved.id,std::move(c));return true;
        }
        return false;
    }
    void resumeMasters()
    {
        if(worker || couplingStrategy==0)return;
        const auto project=commands.clusterProject();
        for(const auto& track:project->tracks)
        {
            const auto& link=track.clusterMaster;
            if(channels.size()>=maxChannels)break;
            if(track.kind!=model::TrackKind::clusterHost || link.id.empty() || link.worker || link.masterNode!=node.toStdString() || link.masterTrack!=track.id || track.cluster.mode!=model::ClusterExecution::worker || track.cluster.nodeId!=link.workerNode || channels.contains(link.id) || !wire->online(link.workerNode))continue;
            if(std::count_if(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.clusterMaster.id==link.id;})!=1){couplingError=juce::String::fromUTF8("Doppelte gespeicherte Kopplungs-ID; manuell prüfen");continue;}
            auto c=savedChannel(track,juce::Uuid().toString());
            c.bindingConnection=wire->connection(link.workerNode);
            if(c.canonical.isObject())channels.emplace(link.id,std::move(c));
        }
    }
    void release(Channel& c)
    {
        processing.revoke(token(c));assets.revoke(token(c));
        if(!c.renderPath.empty()){std::error_code ec;std::filesystem::remove(std::filesystem::u8path(c.renderPath),ec);c.renderPath.clear();}
    }
    void disableLive(Channel& c)
    {
        const auto t=commands.clusterMasterTrack(c.track);if(!t || t->clusterPlayback.mode!=model::ClusterPlaybackMode::live)return;
        control::ReplaceClusterMasterState tx;tx.channel=c.track;
        if(parsePayload(payload(*t,node),t->clusterMaster,node,tx)){auto playback=t->clusterPlayback;playback.mode=model::ClusterPlaybackMode::disabled;tx.playback=std::move(playback);commands.acceptClusterMasterState(tx,true);}
    }
    bool contentsReady(Channel& c,const Json& value)
    {
        if(!c.contents)return true;const auto rows=value[audioKeys::tracks];if(!rows.isArray() || rows.size()>int(model::maxTracks))return true;
        bool ready=true;std::size_t count{};
        if(c.performance && value[audioKeys::performance]["rendered"].isObject() && assets.resolve(value[audioKeys::performance]["rendered"]["asset"],token(c)).empty())ready=false;
        for(const auto& row:*rows.getArray())
        {
            const auto list=row["content"]["audio"];if(!list.isArray() || list.size()>int(model::maxAudioClips))continue;
            for(const auto& a:*list.getArray()){if(++count>model::maxAudioClips)return true;if(assets.resolve(a["asset"],token(c)).empty())ready=false;}
        }
        return ready;
    }
    Json capture(Channel& c)
    {
        if(c.captured.isObject() && c.capturedRevision==commands.snapshot().revision)
        {
            for(const auto& t:commands.clusterProject()->tracks)if(t.id==c.track && !t.clusterMaster.objects.empty() && t.clusterMaster.sequence<c.sequence)(void)commands.prepareClusterIdentities(c.track,node.toStdString(),c.sequence);
            return c.captured;
        }
        if(c.tracks)
        {
            const auto result=commands.prepareClusterIdentities(c.track,node.toStdString(),c.sequence);
            if(!result.ok()){c.error="limit";return {};}
        }
        const auto t=commands.clusterMasterTrack(c.track);if(!t)return {};
        auto value=payload(*t,node);model::ProjectState clock;const model::ProjectState* musicalClock=nullptr;
        if(c.presentation)value.getDynamicObject()->setProperty("presentation",object({{"name",juce::String(t->name)},{"colour",id(t->colour)}}));
        if(c.performance && worker && c.canonical["clock"].isObject()){if(!applyClock(clock,c.canonical["clock"]))return {};musicalClock=&clock;}
        if(c.tracks)
        {
            const auto p=commands.clusterProject();const auto ids=control::clusterTrackIds(*p,c.track);
            for(const auto& member:p->tracks)if(std::find(ids.begin(),ids.end(),member.id)!=ids.end() && member.submixId && member.submixId!=c.track && std::find(ids.begin(),ids.end(),member.submixId)==ids.end()){c.error="invalid";return {};}
            try
            {
                value.getDynamicObject()->setProperty(audioKeys::tracks,trackPayload(*p,c.track,c.contents,[&](const model::AudioClip& clip)
                {
                    const auto expected=clip.mediaHash.empty()?Json():object({{"sha256",juce::String(clip.mediaHash)},{"bytes",id(clip.mediaBytes)},{"frames",id(clip.sourceFrames)},{"rate",id(clip.sourceSampleRate)},{"channels",id(clip.sourceChannels)}});
                    auto descriptor=assets.prepare(clip.sourcePath,token(c),expected);
                    if(descriptor.isVoid() && expected.isObject()){descriptor=expected;assets.resolve(descriptor,token(c));}
                    if(descriptor.isObject())
                    {
                        std::uint64_t frames{},rate{},channels{};
                        if(!unsignedId(descriptor["frames"],frames) || !unsignedId(descriptor[audioKeys::rate],rate) || !unsignedId(descriptor["channels"],channels) || frames!=clip.sourceFrames || rate!=clip.sourceSampleRate || channels!=clip.sourceChannels)return Json();
                        const auto path=assets.resolve(descriptor,token(c));std::uint64_t bytes{};
                        if(!path.empty() && unsignedId(descriptor["bytes"],bytes))(void)commands.rememberClusterMedia(clip.id,clip.sourcePath,path,descriptor["sha256"].toString().toStdString(),bytes);
                    }
                    return descriptor;
                },musicalClock));
            }
            catch(...){c.error="syncing";return {};}
        }
        if(c.performance)
        {
            const auto masterDigest=worker?workerMasterDigest(*commands.clusterProject()):validContentHash(c.canonical["workerMaster"].toString())?c.canonical["workerMaster"].toString():workerMasterDigest(model::ProjectState{});
            value.getDynamicObject()->setProperty("workerMaster",masterDigest);
            auto performance=object({{"mode",int(t->clusterPlayback.mode)}});
            if(t->clusterPlayback.rendered)
            {
                const auto& r=*t->clusterPlayback.rendered;auto descriptor=object({{"sha256",juce::String(r.hash)},{"bytes",id(r.bytes)},{"frames",id(r.frames)},{"rate",id(r.sampleRate)},{"channels",id(r.channels)}});
                assets.prepare(r.path,token(c),descriptor);
                performance.getDynamicObject()->setProperty("rendered",object({{"source",juce::String(r.sourceDigest)},{"stale",r.stale},{"asset",descriptor}}));
            }
            value.getDynamicObject()->setProperty(audioKeys::performance,performance);
            value.getDynamicObject()->setProperty("clock",worker && c.canonical["clock"].isObject()?c.canonical["clock"]:clockPayload(*commands.clusterProject()));
        }
        if(encodeState(value).getNumBytesAsUTF8()>(c.contents?maxContentBytes:std::size_t(chunkSize*maxChunks))-4096){c.error="limit";return {};}
        if(c.error=="limit" || c.error=="invalid" || c.error=="syncing")c.error.clear();
        c.capturedRevision=commands.snapshot().revision;c.captured=value;
        return value;
    }
    bool validate(Channel& c,const Json& value,control::ReplaceClusterMasterState& tx,control::ReplaceClusterTracks& group,std::uint64_t sequence)
    {
        if(!parsePayload(value,c.link,node,tx))return false;
        if(c.performance && value.hasProperty("workerMaster") && !validContentHash(value["workerMaster"].toString()))return false;
        if(c.presentation)
        {
            const auto presentation=value["presentation"];std::uint64_t colour{};
            if(!presentation.isObject() || !presentation["name"].isString() || !model::validName(presentation["name"].toString().toStdString()) || !unsignedId(presentation["colour"],colour) || colour>UINT32_MAX || colour && (colour>>24)!=255)return false;
            tx.name=presentation["name"].toString().toStdString();tx.colour=std::uint32_t(colour);
        }
        if(c.tracks)
        {
            group.channel=c.track;group.localNode=node.toStdString();group.sequence=sequence;
            group.contents=c.contents;
            if(!parseTracks(value[audioKeys::tracks],group,commands.clusterProject()->timeSignature,[&](const Json& descriptor){return assets.resolve(descriptor,token(c));},c.performance?commands.clusterProject().get():nullptr))return false;
        }
        if(c.performance && value.hasProperty("performance"))
        {
            const auto v=value[audioKeys::performance];if(!v["mode"].isInt() || int(v["mode"])<0 || int(v["mode"])>2)return false;
            model::ClusterPlayback playback;playback.mode=static_cast<model::ClusterPlaybackMode>(int(v["mode"]));
            const auto r=v["rendered"];if(!r.isVoid())
            {
                const auto asset=r["asset"];model::ClusterRender result;
                if(!r.isObject() || !validContentHash(r[audioKeys::source].toString()) || !r["stale"].isBool() || !validContentHash(asset["sha256"].toString()) || !unsignedId(asset["bytes"],result.bytes) || !unsignedId(asset["frames"],result.frames) || !asset[audioKeys::rate].isInt() && !asset[audioKeys::rate].isString())return false;
                std::uint64_t rate{},channels{};if(!unsignedId(asset[audioKeys::rate],rate) || !unsignedId(asset["channels"],channels) || rate>96000 || channels!=2)return false;
                result.path=assets.resolve(asset,token(c));result.hash=asset["sha256"].toString().toStdString();result.sourceDigest=r[audioKeys::source].toString().toStdString();result.sampleRate=unsigned(rate);result.channels=unsigned(channels);// Transfer integrity does not prove that the render belongs to the
                // current musical revision after merging concurrent edits.
                result.stale=bool(r["stale"]) || result.sourceDigest!=musicalDigest(value).toStdString();if(result.path.empty())return false;playback.rendered=std::move(result);
            }
            tx.playback=std::move(playback);
            if(value.hasProperty("clock")){model::ProjectState clock;if(!applyClock(clock,value["clock"]))return false;}
        }
        return true;
    }
    bool apply(Channel& c,const Json& value,bool foreign,std::uint64_t sequence)
    {
        control::ReplaceClusterMasterState tx;tx.channel=c.track;
        control::ReplaceClusterTracks group;
        if(!validate(c,value,tx,group,sequence)){c.error="invalid";return false;}
        const auto r=commands.acceptClusterMasterState(tx,foreign,c.tracks?&group:nullptr);if(!r.ok()){c.error=r.error==control::Error::busy?"busy":"invalid";return false;}
        if(!worker && value["workerMaster"].isString())
        {c.canonical=c.canonical.clone();c.canonical.getDynamicObject()->setProperty("workerMaster",value["workerMaster"]);}
        c.capturedRevision=UINT64_MAX;c.error.clear();c.observed=capture(c);return true;
    }
    bool preserve(Channel& c,const Json& rejected,const juce::String& reason)
    {
        // No silent overwrite if the conflict cannot be durably retained.
        if(conflicts>=32){c.error="conflictStorage";return false;}
        try
        {
            detail::secureDirectory(storage);const auto file=storage/(juce::Uuid().toString().toStdString()+".json");
            // Structural conflicts may remove a track with local clips/plugins. Keep a
            // reopenable snapshot as well as the narrow wire proposal before overwriting.
            const auto local=commands.clusterProject();
            const bool content=std::any_of(local->tracks.begin(),local->tracks.end(),[&](const auto& t){return t.clusterHostId==c.track || model::trackDescendsFrom(*local,t.id,c.track);});
            if(c.tracks && content)
            {
                auto projectFile=file;projectFile.replace_extension(".opendaw");const auto snapshot=commands.clusterProject();
                if(!control::writeProjectFile(projectFile,*snapshot,snapshot->nextId).ok()){c.error="conflictStorage";return false;}
            }
            detail::writePrivate(file,encodeState(object({{"version",1},{"link",linkJson(c.link)},{"generation",c.generation},{"sequence",id(c.sequence)},{"reason",reason},{"rejected",rejected},{"canonical",c.canonical},{"pending",c.pending},{"base",c.basePayload}})).toStdString());
            ++conflicts;c.conflict=true;return true;
        }
        catch(...){c.error="conflictStorage";return false;}
    }
    Json envelope(Channel& c,const char* kind)
    {
        auto v=object({{"version",1},{"kind",kind},{"origin",node},{"link",linkJson(c.link)},{"generation",c.generation},{"sequence",id(c.sequence)},{"request",c.request}});
        if(worker && c.performance && juce::String(kind)=="accept")v.getDynamicObject()->setProperty("workerMaster",workerMasterDigest(*commands.clusterProject()));
        if(c.contents && (!worker && juce::String(kind)=="offer" || worker && juce::String(kind)=="accept" && c.patches))v.getDynamicObject()->setProperty("patches",1);
        return v;
    }
    std::shared_ptr<const engine::AudioEngine::OfflineTrackMixer> liveMixerChange(const Channel& c,const model::ProjectState& next) const
    {
        if(!c.processingSource)return {};
        const auto& previous=*c.processingSource;
        const auto locate=[&](auto& project)
        {
            return std::find_if(project.tracks.begin(),project.tracks.end(),[&](const auto& t){return t.id==c.track;});
        };
        auto normalized=next;
        const auto before=locate(previous), root=locate(next);
        const auto copy=locate(normalized);
        if(before==previous.tracks.end() || root==next.tracks.end())return {};
        copy->mixer.volume=before->mixer.volume;
        copy->mixer.pan=before->mixer.pan;
        copy->mixer.mute=before->mixer.mute;
        copy->automation=before->automation;
        copy->clusterMaster.sequence=before->clusterMaster.sequence;
        copy->clusterMaster.points=before->clusterMaster.points;
        copy->clusterMaster.objects=before->clusterMaster.objects;
        normalized.nextId=previous.nextId;
        if(normalized!=previous)return {};
        auto parameters=std::make_shared<engine::AudioEngine::OfflineTrackMixer>(
            engine::AudioEngine::OfflineTrackMixer{c.track,root->mixer,root->automation});
        const auto selected=[&](const auto& t)
        {return t.mixer.solo && (t.id==c.track || model::trackDescendsFrom(next,t.id,c.track) || model::trackDescendsFrom(next,c.track,t.id));};
        if(std::any_of(next.tracks.begin(),next.tracks.end(),[](const auto& t){return t.mixer.solo;}) &&
           std::none_of(next.tracks.begin(),next.tracks.end(),selected))
        {
            parameters->mix.mute=true;
            parameters->automation[2].enabled=false;
        }
        return parameters;
    }
    bool configureProcessing(Channel& c,bool rendering=false)
    {
        const auto connection=wire->connection(c.peer);
        if(c.processingConnection==connection && c.processingRevision==commands.snapshot().revision && c.processingRendering==rendering && same(c.processingClockState,c.canonical["clock"]))
        {c.processingClockState=c.canonical["clock"];return true;}
        const auto clock=stateDigest(c.canonical["clock"]);
        if(c.processingConnection==connection && c.processingRevision==commands.snapshot().revision && c.processingRendering==rendering && c.processingClock==clock){c.processingClockState=c.canonical["clock"];return true;}
        if(!rendering && !c.processingRendering && connection==c.processingConnection &&
           c.processingRevision!=UINT64_MAX && clock==c.processingClock)
        {
            const auto next=commands.clusterProject();
            if(const auto mix=liveMixerChange(c,*next);mix && processing.updateMixer(token(c),mix,c.sequence))
            {
                c.processingSource=next;
                c.processingMeterSequence->store(c.sequence,std::memory_order_relaxed);
                c.processingRevision=commands.snapshot().revision;
                c.processingClockState=c.canonical["clock"];
                return true;
            }
        }
        control::ProjectSaveSnapshot snapshot;if(!commands.captureProjectForProcessing(snapshot).ok()){c.renderError="busy";return false;}
        auto project=std::make_shared<model::ProjectState>(*snapshot.project);
        if(c.canonical["clock"].isObject() && !applyClock(*project,c.canonical["clock"])){c.renderError="clock";return false;}
        std::shared_ptr<engine::PluginFactory> factory;
        const auto owned=control::clusterTrackIds(*project,c.track);
        for(const auto& carrier:project->tracks)for(const auto& instance:carrier.instances)for(const auto& pattern:project->patterns)if(pattern.id==instance.patternId && std::any_of(pattern.lanes.begin(),pattern.lanes.end(),[&](const auto& lane){return std::find(owned.begin(),owned.end(),lane.trackId)!=owned.end();})){c.renderError="unsupportedContent";return false;}
        const bool native=std::any_of(project->plugins.begin(),project->plugins.end(),[&](const auto& p){return p.channel==c.track || std::find(owned.begin(),owned.end(),p.channel)!=owned.end();});
        if(native){if(!rendering && !c.liveFactory)c.liveFactory=commands.clusterAudioEngine().offlinePluginFactory(true);factory=rendering?commands.clusterAudioEngine().offlinePluginFactory(false):c.liveFactory;if(!factory){c.renderError="pluginUnavailable";return false;}}
        const auto state=capture(c);if(!state.isObject())return false;
        Processing::Configuration configuration{project,std::move(factory),c.track,musicalDigest(state)};
        configuration.qaTrace=commands.clusterAudioEngine().clusterStream().qaTraceEnabled();
        configuration.connection=connection;
        configuration.channelSequence=c.sequence;
        if(!rendering){const auto base=envelope(c,"audio-block");configuration.audioSink=[transport=wire,peer=c.peer,base,connection](const engine::ClusterAudioBlock& block){return sendAudioBlock(transport,peer,base,block,connection);};}
        auto meterSequence=std::make_shared<std::atomic<std::uint64_t>>(c.sequence);
        if(!rendering)
        {
            std::map<model::ObjectId,juce::String> identities;for(const auto& t:project->tracks)if(t.id==c.track)for(const auto& identity:t.clusterMaster.objects)
                if(std::any_of(project->tracks.begin(),project->tracks.end(),[&](const auto& child){return child.id==identity.localId && child.kind==model::TrackKind::midi && model::trackDescendsFrom(*project,child.id,c.track);}))identities.emplace(identity.localId,juce::String(identity.key));
            auto base=envelope(c,"track-meters");base.getDynamicObject()->setProperty("state",configuration.fingerprint);
            configuration.meterSink=[transport=wire,peer=c.peer,base,connection,meterSequence,identities=std::move(identities)](const Processing::Meters& meters)
            {
                auto rows=array();int part{};
                const auto send=[&]{auto v=base.clone();auto* o=v.getDynamicObject();o->setProperty(audioKeys::sequence,id(meterSequence->load(std::memory_order_relaxed)));o->setProperty("epoch",id(meters.epoch));o->setProperty("frame",id(meters.frame));o->setProperty("measuredMs",meters.measuredMs);o->setProperty("valid",meters.valid);o->setProperty("part",part++);o->setProperty("rows",rows);transport->sendMeters(peer,v,connection);rows=array();};
                for(const auto& channel:meters.channels)if(const auto it=identities.find(channel.id);it!=identities.end())
                {auto row=array();row.append(it->second);for(auto v:channel.meter.peak)row.append(v);for(auto v:channel.meter.rms)row.append(v);for(auto v:channel.meter.hold)row.append(v);for(auto v:channel.meter.clipping)row.append(v);rows.append(row);if(rows.size()==16)send();}
                if(rows.size())send();
            };
        }
        if(!processing.configure(token(c),std::move(configuration))){c.renderError="limit";return false;}
        c.processingSource=std::move(snapshot.project);
        c.processingMeterSequence=std::move(meterSequence);
        c.processingRevision=commands.snapshot().revision;c.processingConnection=connection;c.processingRendering=rendering;c.processingClock=clock;c.processingClockState=c.canonical["clock"];return true;
    }
    void renderStatus(Channel& c)
    {
        auto v=envelope(c,"render-status");v.getDynamicObject()->setProperty("renderRequest",c.renderRequest);v.getDynamicObject()->setProperty("progress",c.renderProgress);v.getDynamicObject()->setProperty("busy",c.renderBusy);v.getDynamicObject()->setProperty("error",c.renderError);wire->send(c.peer,v);
    }
    bool beginRender(Channel& c,const juce::String& request,const juce::String& fingerprint)
    {
        if(c.renderRequest==request){renderStatus(c);return true;}
        if(std::find(c.renderRequestsSeen.begin(),c.renderRequestsSeen.end(),request)!=c.renderRequestsSeen.end())return false;
        if(c.renderBusy){c.renderError="busy";renderStatus(c);return false;}
        c.renderRequest=request;c.renderFingerprint=fingerprint;c.renderProgress=0;c.renderError.clear();
        c.renderRequestsSeen.push_back(request);while(c.renderRequestsSeen.size()>32)c.renderRequestsSeen.pop_front();
        if(!configureProcessing(c,true) || musicalDigest(capture(c))!=fingerprint){c.renderError=c.renderError.isNotEmpty()?c.renderError:juce::String("stale");renderStatus(c);return false;}
        if(!processing.render(token(c),request)){c.renderError="busy";renderStatus(c);return false;}
        c.renderRevision=commands.snapshot().revision;c.renderSource=commands.clusterProject();c.renderBusy=true;renderStatus(c);return true;
    }
    void performanceMessage(Channel& c,const juce::String& kind,const Json& v)
    {
        if(!c.ready || !c.performance)return;
        if(kind=="audio-start-status" && !worker)
        {
            const auto track=commands.clusterMasterTrack(c.track);
            if(!track || track->clusterPlayback.mode!=model::ClusterPlaybackMode::live)return;
            std::uint64_t epoch{},sequence{};
            const auto phase=v["phase"].toString(), problem=v["error"].toString();
            if(!unsignedId(v["epoch"],epoch) || !epoch || epoch!=commands.clusterAudioEngine().clusterStream().routeEpoch(c.track) ||
               !unsignedId(v[audioKeys::sequence],sequence) || sequence!=c.sequence || !v["error"].isString() ||
               problem.length()>64 || !problem.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") ||
               (phase!="workerGraphBuilding" && phase!="workerGraphReady" && phase!="workerGraphFailed"))return;
            c.startEpoch=epoch;c.startConnection=wire->connection(c.peer);c.startSequence=sequence;
            c.startPhase=phase;c.startProblem=problem;
            return;
        }
        if(kind=="render-status" && !worker)
        {
            const auto current=commands.clusterMasterTrack(c.track);const bool live=current && current->clusterPlayback.mode==model::ClusterPlaybackMode::live;
            if(!v["busy"].isBool() || !number(v["progress"],0,1) || !v["error"].isString() || v["error"].toString().length()>64)return;
            if(v["renderRequest"].toString()!=c.renderRequest)
            {
                const auto request=v["renderRequest"].toString();if(live || c.renderBusy || !bool(v["busy"]) || !current || current->clusterPlayback.mode!=model::ClusterPlaybackMode::render || !uuid(v["renderRequest"]) || std::find(c.renderRequestsSeen.begin(),c.renderRequestsSeen.end(),request)!=c.renderRequestsSeen.end())return;
                c.renderRequest=request;c.renderRequestsSeen.push_back(request);while(c.renderRequestsSeen.size()>32)c.renderRequestsSeen.pop_front();
            }
            c.renderBusy=bool(v["busy"]);c.renderProgress=double(v["progress"]);c.renderError=v["error"].toString();return;
        }
        const auto t=commands.clusterMasterTrack(c.track);if(!t)return;
        if(kind=="audio-midi" && worker && t->clusterPlayback.mode==model::ClusterPlaybackMode::live)
        {
            engine::ClusterMidiMessage event;event.owner=c.track;
            if(!unsignedId(v[audioKeys::epoch],event.epoch) || !event.epoch || !unsignedId(v[audioKeys::frame],event.frame) || !v[audioKeys::object].isString() || !v[audioKeys::status].isInt() || int(v[audioKeys::status])<0x80 || int(v[audioKeys::status])>0xef || !number(v[audioKeys::first],0,127) || !number(v[audioKeys::second],0,127) || !v[audioKeys::first].isInt() || !v[audioKeys::second].isInt() || !v[audioKeys::source].isInt() || int(v[audioKeys::source])<0 || int(v[audioKeys::source])>2)return;
            const auto key=v[audioKeys::object].toString().toStdString();for(const auto& a:t->clusterMaster.objects)if(a.key==key){event.track=a.localId;break;}
            const auto project=commands.clusterProject();if(std::none_of(project->tracks.begin(),project->tracks.end(),[&](const auto& member){return member.id==event.track && member.kind==model::TrackKind::midi && model::trackDescendsFrom(*project,member.id,c.track);}))return;
            event.status=std::uint8_t(int(v[audioKeys::status]));event.first=std::uint8_t(int(v[audioKeys::first]));event.second=std::uint8_t(int(v[audioKeys::second]));event.source=std::uint8_t(int(v[audioKeys::source]));
            if(!configureProcessing(c) || !processing.midi(token(c),event)){c.renderError="midiOverflow";processing.revoke(token(c));c.processingRevision=UINT64_MAX;renderStatus(c);}return;
        }
        if(kind=="render" && worker)
        {
            if(t->clusterPlayback.mode!=model::ClusterPlaybackMode::render || !uuid(v["renderRequest"]) || !validContentHash(v[audioKeys::source].toString()))return;
            beginRender(c,v["renderRequest"].toString(),v[audioKeys::source].toString());return;
        }
        if(kind=="audio-request" && worker && t->clusterPlayback.mode==model::ClusterPlaybackMode::live)
        {
            engine::ClusterAudioRequest request;request.track=c.link.masterTrack;
            if(!unsignedId(v[audioKeys::epoch],request.epoch) || !request.epoch || !unsignedId(v[audioKeys::frame],request.frame) || request.frame%engine::clusterBlockFrames || request.frame>UINT64_MAX-engine::clusterBlockFrames || !number(v[audioKeys::tick],0,model::maxTimelineTicks) || !v[audioKeys::rate].isInt())return;
            if(!v[audioKeys::playing].isBool() || !parseLoopFrame(v,request.frame,request.loopFrame))return;request.playing=bool(v[audioKeys::playing]);request.tick=double(v[audioKeys::tick]);request.sampleRate=int(v[audioKeys::rate]);if(request.sampleRate!=44100 && request.sampleRate!=48000 && request.sampleRate!=96000)return;
            if(configureProcessing(c) && !processing.live(token(c),request))c.renderError="liveOverflow";return;
        }
        // PCM has one producer per stream: the authenticated wire callback.
        // Never admit it through the owner/control-fragment path as well.
    }
    void record(Channel& c)
    {
        if(!c.contents || !c.canonical.isObject())return;
        if(const auto at=c.history.find(c.sequence);at!=c.history.end())c.historyBytes-=encodeState(at->second).getNumBytesAsUTF8();
        auto summary=stateSummary(c.canonical);c.historyBytes+=encodeState(summary).getNumBytesAsUTF8();c.history[c.sequence]=std::move(summary);
        c.historyDigests[c.sequence]=stateDigest(c.canonical);
        while(c.history.size()>64 || c.historyBytes>8*1024*1024){c.historyDigests.erase(c.history.begin()->first);c.historyBytes-=encodeState(c.history.begin()->second).getNumBytesAsUTF8();c.history.erase(c.history.begin());}
    }
    void accepted(Channel& c,const juce::String& request)
    {c.lastRequest=request;c.acceptedRequests.push_back(request);while(c.acceptedRequests.size()>128)c.acceptedRequests.pop_front();}
    void state(Channel& c,const juce::String& request={},bool rejected=false)
    {
        if(!c.canonical.isObject())return;
        record(c);
        auto v=envelope(c,"state");v.getDynamicObject()->setProperty("payload",c.canonical);v.getDynamicObject()->setProperty(audioKeys::request,request);v.getDynamicObject()->setProperty("rejected",rejected);
        if(wire->send(c.peer,v))c.sent=juce::Time::getMillisecondCounterHiRes();
    }
    void bindingStatus(Offer& offer,const juce::String& error)
    {
        const auto now=juce::Time::getMillisecondCounterHiRes();if(offer.replyError==error && offer.replied && now-offer.replied<2000)return;
        if(offer.connection!=wire->connection(offer.peer) || offer.project!=commands.projectGeneration())return;
        Channel pending;pending.link=offer.link;pending.generation=offer.generation;pending.peer=offer.peer;auto reply=envelope(pending,"binding-status");reply.getDynamicObject()->setProperty("error",error);
        if(wire->send(offer.peer,reply)){offer.replied=now;offer.replyError=error;}
    }
    void traceFader(const Channel& c,const Json& before,const Json& after)
    {
        auto& audio=commands.clusterAudioEngine();
        auto& stream=audio.clusterStream();
        if(!stream.qaTraceEnabled() || before["volume"]==after["volume"] && before["pan"]==after["pan"] &&
           before["mute"]==after["mute"] && same(before["curves"],after["curves"]))return;
        const auto stats=stream.stats();
        const auto telemetry=audio.telemetry();
        engine::QaAudioTraceEntry row{engine::QaAudioTraceEntry::Stage::fader,engine::AudioEngine::transportMicroseconds(),
            stream.routeEpoch(c.track),stream.publishedFrame(),c.track};
        row.connection=wire->connection(c.peer);row.change=c.sequence;row.graphRevision=telemetry.activeRevision;
        row.underruns=stats.underruns;row.bufferedFrames=stats.bufferedFrames;row.tick=telemetry.positionTicks;
        row.gainBefore=double(before["volume"]);row.gainAfter=double(after["volume"]);
        stream.traceFader(row);
    }
    void observe(Channel& c)
    {
        if(worker && !c.pending.isVoid())return;
        const auto t=commands.clusterMasterTrack(c.track);if(!t)return;
        const auto now=capture(c);if(now.isVoid())return;
        if(!c.ready){if(!worker){c.canonical=now;c.observed=now;}return;}
        if(same(now,c.observed)){c.observed=now;return;}
        if(worker)
        {
            if(c.pending.isVoid()){c.base=c.sequence;c.basePayload=c.canonical;c.request=juce::Uuid().toString();c.pending=now;c.sent=0;}
            // Later local edits remain in the ordinary model and are proposed after this ack.
        }
        else
        {
            if(c.sequence==UINT64_MAX){c.error="versionLimit";return;}
            record(c);
            ++c.sequence;traceFader(c,c.canonical,now);c.canonical=now;c.observed=now;c.sent=0;c.lastRequest.clear();if(c.tracks)(void)commands.prepareClusterIdentities(c.track,node.toStdString(),c.sequence);
        }
    }
    void message(const juce::String& peer,const Json& v,std::uint64_t connection=0)
    {
        if(v["kind"].toString().startsWith("resource-") || v["kind"].toString().startsWith("editor-")){resources->receive(peer,connection,v);return;}
        if(v["kind"].toString().startsWith("project-")){lifecycle->receivePayload(peer,v);return;}
        if(v["kind"].toString().startsWith("remote-"))
        {
            // Connection is captured by the authenticated wire mailbox, never supplied by the peer.
            if(connection && connection==wire->connection(peer) && wire->remoteSupported(peer))remote->receive(peer,connection,v);
            return;
        }
        if(!v[audioKeys::version].isInt() || int(v[audioKeys::version])!=1 || !uuid(v[audioKeys::generation]) || v[audioKeys::origin].toString()!=peer)return;
        model::ClusterMasterLink link;if(!parseLink(v[audioKeys::link],link))return;
        if(worker ? link.masterNode!=peer.toStdString() || link.workerNode!=node.toStdString() : link.workerNode!=peer.toStdString() || link.masterNode!=node.toStdString())return;
        const auto kind=v[audioKeys::kind].toString(),generation=v[audioKeys::generation].toString();
        if(worker && std::find(retiredGenerations.begin(),retiredGenerations.end(),generation)!=retiredGenerations.end())return;
        if(worker && kind=="offer")
        {
            const auto at=channels.find(link.id);if(at!=channels.end() && at->second.generation==generation)return;
            if(resumeWorker(link,peer,generation,v["patches"].isInt() && int(v["patches"])==1)){auto& c=channels.at(link.id);wire->send(peer,envelope(c,"accept"));return;}
            if(offers.size()>=maxChannels && !offers.contains(link.id))return;
            const auto name=v["name"].toString();if(!model::validName(name.toStdString()))return;
            offers[link.id]={link,generation,peer,name,juce::Time::getMillisecondCounterHiRes(),v["patches"].isInt() && int(v["patches"])==1,connection,commands.projectGeneration()};
            Channel pending;pending.link=link;pending.generation=generation;pending.peer=peer;
            auto reply=envelope(pending,"binding-status");reply.getDynamicObject()->setProperty("error",couplingStrategy!=1?"manualBindingRequired":bindingAuthorization && !bindingAuthorization(peer,link,true)?"automaticBindingPermissionRequired":"");wire->send(peer,reply);return;
        }
        if(worker && kind=="state" && !channels.contains(link.id))(void)resumeWorker(link,peer,generation,v.hasProperty("payloadPatch"));
        const auto at=channels.find(link.id);if(at==channels.end())return;auto& c=at->second;
        if(couplingStrategy==0 && c.bindingConnection!=connection)return;
        if(c.generation!=generation || c.peer!=peer || c.link.masterNode!=link.masterNode || c.link.workerNode!=link.workerNode || c.link.masterTrack!=link.masterTrack)return;
        const auto t=commands.clusterMasterTrack(c.track);if(!t || t->clusterMaster.id!=c.link.id)return;
        if(kind=="close"){disableLive(c);release(c);channels.erase(at);return;}
        if(worker && bindingAuthorization && !bindingAuthorization(peer,c.link,false) && !bindingAuthorization(peer,c.link,true))
        {c.ready=false;c.error="bindingPermissionRevoked";return;}
        if(c.error=="bindingPermissionRevoked")c.error.clear();
        if(kind=="transport"){if(transport && c.ready && wire->transportSupported(peer))transport->receive(peer,v["payload"]);return;}
        if(kind=="audio-start-status" && connection!=wire->connection(peer))return;
        if(kind=="render" || kind=="render-status" || kind=="audio-start-status" || kind=="audio-request" || kind=="audio-block" || kind=="audio-midi"){performanceMessage(c,kind,v);return;}
        if(kind.startsWith("remote-") && wire->remoteSupported(peer)){remote->receive(peer,remoteConnection(peer),v);return;}
        if(c.contents && kind=="asset"){assets.receive(token(c),v["payload"]);return;}
        std::uint64_t sequence{};if(!unsignedId(v[audioKeys::sequence],sequence))return;
        if(!worker && kind=="binding-status")
        {
            const auto reason=v["error"].toString();if(reason.isEmpty() || reason=="manualBindingRequired" || reason=="automaticBindingPermissionRequired" || reason=="identity" || reason=="duplicate" || reason=="busy" || reason=="unavailable" || reason=="invalid" || reason=="limit" || reason=="stale" || reason=="conflictStorage")c.bindingError=reason;return;
        }
        if(!worker && kind=="ack")
        {
            if(c.ready && sequence==c.sequence){c.acknowledgedSequence=sequence;c.acknowledgedConnection=wire->connection(peer);}return;
        }
        if(!worker && kind=="accept")
        {
            c.bindingError.clear();
            // The worker owns this opaque DSP fingerprint. Recover it before
            // the first state of a saved binding, rather than substituting the
            // overall master's settings or a default after a checkpoint barrier.
            if(!c.ready && c.performance && v.hasProperty("workerMaster"))
            {
                if(!validContentHash(v["workerMaster"].toString()))return;
                c.canonical=c.canonical.clone();c.canonical.getDynamicObject()->setProperty("workerMaster",v["workerMaster"]);c.capturedRevision=UINT64_MAX;
                c.observed=capture(c);if(!c.observed.isObject())return;c.canonical=c.observed;
            }
            c.patches=c.contents && v["patches"].isInt() && int(v["patches"])==1;c.ready=true;state(c);return;
        }
        if(!worker && kind=="propose" && c.ready)
        {
            if(!uuid(v[audioKeys::request]))return;const auto request=v[audioKeys::request].toString();
            if(std::find(c.acceptedRequests.begin(),c.acceptedRequests.end(),request)!=c.acceptedRequests.end()){state(c,request);return;}
            if(capture(c).isVoid()){c.deferred=v.clone();return;}
            Json proposed=v["payload"].clone();const bool patched=c.patches && v["payloadPatch"].isObject();
            if(patched)
            {
                const auto expected=sequence==c.sequence?stateDigest(c.canonical):(c.historyDigests.contains(sequence)?c.historyDigests.at(sequence):juce::String{});
                if(expected.isEmpty() || v["payloadPatch"]["base"].toString()!=expected || !applyStatePatch(c.canonical,v["payloadPatch"],proposed,sequence!=c.sequence)){state(c,request,true);return;}
            }
            if(!contentsReady(c,proposed)){c.deferred=v.clone();return;}
            if(sequence!=c.sequence && !patched)
            {
                const auto before=c.history.find(sequence);Json merged;
                if(!c.contents || before==c.history.end() || !same(before->second,v["base"]) || !mergeState(before->second,proposed,c.canonical,merged)){state(c,request,true);return;}
                proposed=merged;
            }
            control::ReplaceClusterMasterState check;control::ReplaceClusterTracks group;
            if(!validate(c,proposed,check,group,c.sequence)){state(c,request,true);return;}
            if(same(proposed,c.canonical)){accepted(c,request);state(c,request);return;}
            if(c.sequence==UINT64_MAX){state(c,request,true);return;}
            if(!apply(c,proposed,true,c.sequence+1))return;
            ++c.sequence;traceFader(c,c.canonical,c.observed);c.canonical=c.observed;accepted(c,request);state(c,request);return;
        }
        if(worker && kind=="state")
        {
            if(sequence<c.sequence || !v["rejected"].isBool())return;
            // A periodic retransmission is an acknowledgement, not a new edit.
            // Local assets can finish preparing between observe() and this drain;
            // do not overwrite those not-yet-proposed changes with the old state.
            if(c.ready && !c.resumeCheck && c.pending.isVoid() && sequence==c.sequence && same(c.canonical,v["payload"]))
            {auto ack=envelope(c,"ack");wire->send(c.peer,ack);return;}
            if(!contentsReady(c,v["payload"])){c.deferred=v.clone();return;}
            control::ReplaceClusterMasterState check;control::ReplaceClusterTracks group;if(!validate(c,v["payload"],check,group,sequence))return;
            if(c.ready && sequence==c.sequence && !same(c.canonical,v["payload"]))return;
            const bool pending=!c.pending.isVoid();const auto current=capture(c);
            if(current.isVoid()){c.deferred=v.clone();return;}
            if(c.resumeCheck)
            {
                auto before=current.clone(),after=v["payload"].clone();
                for(auto* value:{&before,&after})if(auto* performance=(*value)["performance"].getDynamicObject())performance->removeProperty("mode");
                if(!same(before,after) && !preserve(c,current,"savedBindingResume"))return;
                c.resumeCheck=false;
            }
            const bool noOp=pending && v[audioKeys::request].toString()==c.request && !bool(v["rejected"]) && same(v["payload"],c.pending);
            if(c.ready && pending && sequence==c.sequence && (v[audioKeys::request].toString()!=c.request || !bool(v["rejected"])) && !noOp)return;
            const bool acknowledged=pending && v[audioKeys::request].toString()==c.request && !bool(v["rejected"]) && same(v["payload"],c.pending);
            if(pending && !acknowledged)
            {
                Json merged;
                if(c.contents && mergeEdits(c.basePayload,current,v["payload"],merged) && (same(current,merged) || apply(c,merged,true,sequence)))
                {
                    c.pending=Json();c.request.clear();c.canonical=v["payload"].clone();c.capturedRevision=UINT64_MAX;c.sequence=sequence;c.ready=true;c.observed=v["payload"].clone();
                    (void)capture(c);
                    auto ack=envelope(c,"ack");wire->send(c.peer,ack);return;
                }
                if(c.error=="busy"){c.deferred=v.clone();return;}
                if(!preserve(c,current,"concurrentEdit"))return;
                if(!apply(c,v["payload"],true,sequence))return;
                c.pending=Json();c.request.clear();
            }
            else if(acknowledged)
            {
                // Preserve edits made while the previous proposal was in flight.
                c.observed=same(current,c.pending)?current:v["payload"];c.pending=Json();c.request.clear();
            }
            else if(!same(current,v["payload"]))
            {
                if(!same(current,c.observed) && !preserve(c,current,"concurrentEdit"))return;
                if(!apply(c,v["payload"],true,sequence))return;
            }
            c.canonical=v["payload"].clone();c.capturedRevision=UINT64_MAX;c.sequence=sequence;c.ready=true;
            if(!acknowledged)c.observed=capture(c);else (void)capture(c);
            auto ack=envelope(c,"ack");wire->send(c.peer,ack);return;
        }
    }
    void drainMessages()
    {
        const auto now=juce::Time::getMillisecondCounterHiRes();
        for(auto& incoming:wire->drain())
        {
            const auto& v=incoming.body;if(v[audioKeys::kind].isString()){if(!commands.projectLifecycleLocked() || v["kind"].toString().startsWith("project-"))message(incoming.peer,v,incoming.connection);continue;}auto& a=assemblies[incoming.peer];const bool extended=v[audioKeys::type].toString()=="c34-content";
            if(int(v[audioKeys::index])==0){assemblyBytes-=a.bytes;a={v[audioKeys::transfer].toString(),{},int(v[audioKeys::count]),0,now,extended,0,incoming.connection};}
            const auto discard=[&]{assemblyBytes-=a.bytes;assemblies.erase(incoming.peer);};
            if(a.connection!=incoming.connection || a.connection!=wire->connection(incoming.peer) || a.transfer!=v[audioKeys::transfer].toString() || a.count!=int(v[audioKeys::count]) || a.next!=int(v[audioKeys::index]) || a.extended!=extended || now-a.started>(extended?300000:5000)){discard();continue;}
            const auto bytes=v[audioKeys::data].toString().getNumBytesAsUTF8();
            if(a.bytes+bytes>(extended?maxContentBytes:std::size_t(chunkSize*maxChunks)) || assemblyBytes+bytes>maxExtendedBudget){discard();continue;}
            a.data+=v[audioKeys::data].toString();++a.next;a.bytes+=bytes;assemblyBytes+=bytes;
            if(a.next==a.count){const auto connection=a.connection;Json body;const bool valid=decodeState(a.data,body,extended?maxContentBytes:std::size_t(chunkSize*maxChunks));discard();if(valid && (!commands.projectLifecycleLocked() || body["kind"].toString().startsWith("project-")))message(incoming.peer,body,connection);}
        }
    }
    void drainAssets()
    {
        for(auto& packet:assets.drain())
        {
            if(lifecycle->sendAsset(packet.token,packet.body))continue;
            if(remote->sendAsset(packet.token,packet.body))continue;
            for(auto& [key,c]:channels)if(token(c)==packet.token)
            {auto v=envelope(c,"asset");v.getDynamicObject()->setProperty("payload",packet.body);wire->send(c.peer,v);break;}
        }
    }
    void pump()
    {
        std::vector<juce::String> projectPeers;for(const auto& [key,c]:channels)projectPeers.push_back(c.peer);
        lifecycle->participants(std::move(projectPeers),[this]() -> juce::String
        {
            if(transport){const auto state=transport->status()["state"].toString();if(state!="synchronized" && state!="inactive")return juce::String::fromUTF8("Transport- oder Timeline-Synchronisierung noch nicht bestätigt");}
            if(!offers.empty() || !assemblies.empty())return "Bindung oder Synchronisierungsnachricht noch nicht abgeschlossen";
            for(auto& [key,c]:channels)
            {
                if(c.renderBusy)return "Renderauftrag aktiv: "+c.peer;
                if(c.conflict || c.error.isNotEmpty() || assets.error(token(c)).isNotEmpty())return "Synchronisierungskonflikt oder Assetfehler: "+c.peer;
                if(!c.ready || !c.pending.isVoid() || !c.deferred.isVoid() || !worker && (c.acknowledgedSequence!=c.sequence || c.acknowledgedConnection!=wire->connection(c.peer)))return juce::String::fromUTF8("Spuränderungen noch nicht bestätigt: ")+c.peer;
                if(!same(capture(c),c.observed))return juce::String::fromUTF8("Ausstehende lokale Spuränderungen: ")+c.peer;
            }
            return {};
        });
        lifecycle->pump();
        if(commands.projectLifecycleLocked())
        {
            if(!lifecycleAudioSuspended)
            {
                wire->invalidateProjectAudio();audioBindings.clear();
                if(!worker)
                {
                    for(auto& route:audioRoutes){route.connection=0;route.online=false;}
                    commands.clusterAudioEngine().clusterStream().publishRoutes(audioRoutes);
                }
                processing.revoke();
                for(auto& [key,c]:channels){c.meters.clear();c.processingRevision=UINT64_MAX;c.processingConnection=0;}
                lifecycleAudioSuspended=true;
            }
            drainMessages();remote->pump();resources->pump();drainAssets();(void)wire->drainMeters();return;
        }
        lifecycleAudioSuspended=false;
        auto timing=juce::Time::getMillisecondCounterHiRes();const auto checkpoint=[&](unsigned index){const auto current=juce::Time::getMillisecondCounterHiRes();pumpMaxMs[index]=std::max(pumpMaxMs[index],current-timing);timing=current;};
        if(projectGeneration!=commands.projectGeneration()){for(auto& [key,c]:channels)release(c);channels.clear();offers.clear();pendingAssignments.clear();assemblies.clear();assemblyBytes=0;assets.revoke();processing.revoke();projectGeneration=commands.projectGeneration();}
        resumeMasters();
        for(auto it=channels.begin();it!=channels.end();)
        {
            if(couplingStrategy==0 && (!wire->online(it->second.peer) || wire->connection(it->second.peer)!=it->second.bindingConnection))
            {release(it->second);it=channels.erase(it);continue;}
            const auto t=commands.clusterMasterTrack(it->second.track);
            if(!t || t->clusterMaster.id!=it->first || !worker && (t->cluster.mode!=model::ClusterExecution::worker || t->cluster.nodeId!=it->second.link.workerNode))
            {wire->send(it->second.peer,envelope(it->second,"close"));release(it->second);it=channels.erase(it);continue;}
            observe(it->second);++it;
        }
        const auto now=juce::Time::getMillisecondCounterHiRes();
        publishAudioReceiver();
        if(transport)
        {
            std::map<juce::String,TransportSync::Peer> peers;
            for(const auto& [key,c]:channels)if(c.ready && (wire->transportSupported(c.peer) || !wire->online(c.peer)))
                peers[c.peer]={c.peer,c.generation+":"+id(wire->connection(c.peer)).toString(),wire->online(c.peer)};
            std::vector<TransportSync::Peer> rows;for(auto& [key,p]:peers)rows.push_back(std::move(p));
            transport->peers(std::move(rows));
        }
        checkpoint(0);
        drainMessages();
        if(transport)transport->pump();
        std::erase_if(assemblies,[&](const auto& entry){if(now-entry.second.started>(entry.second.extended?300000:5000)){assemblyBytes-=entry.second.bytes;return true;}return false;});
        std::erase_if(offers,[&](const auto& entry){return now-entry.second.received>10000 || !wire->online(entry.second.peer);});
        for(const auto& packet:wire->drainMeters())receiveMeters(packet);
        checkpoint(1);
        remote->pump();resources->pump();drainAssets();
        for(auto& result:processing.drain())for(auto& [key,c]:channels)if(token(c)==result.token)
        {
            if(result.liveEpoch)
            {
                const auto t=commands.clusterMasterTrack(c.track);
                if(!worker || !t || t->clusterPlayback.mode!=model::ClusterPlaybackMode::live ||
                   result.connection!=wire->connection(c.peer) || result.channelSequence!=c.sequence)break;
                auto status=envelope(c,"audio-start-status");
                auto* fields=status.getDynamicObject();
                fields->setProperty("epoch",id(result.liveEpoch));
                fields->setProperty("phase",result.livePhase);
                fields->setProperty("error",result.error);
                wire->send(c.peer,status,result.connection);
                break;
            }
            if(result.audio)
            {
                const auto t=commands.clusterMasterTrack(c.track);if(!t || t->clusterPlayback.mode!=model::ClusterPlaybackMode::live)break;
                if(!sendAudioBlock(wire,c.peer,envelope(c,"audio-block"),*result.audio))c.renderError="liveOverflow";else c.renderError.clear();break;
            }
            if(result.request.isEmpty()){const auto t=commands.clusterMasterTrack(c.track);if(t && t->clusterPlayback.mode==model::ClusterPlaybackMode::live){c.renderError=result.error;renderStatus(c);}break;}
            if(!c.renderBusy || result.request!=c.renderRequest || result.fingerprint!=c.renderFingerprint)
            {if(!result.path.empty()){std::error_code ec;std::filesystem::remove(std::filesystem::u8path(result.path),ec);}break;}
            c.renderProgress=result.progress;
            if(result.error.isNotEmpty()){c.renderError=result.error;c.renderBusy=false;c.renderSource.reset();}
            if(!result.path.empty())c.renderPath=std::move(result.path);
            renderStatus(c);break;
        }
        checkpoint(2);
        engine::ClusterMidiMessage midi;
        if(worker)
        {
            const auto overflows=commands.clusterAudioEngine().clusterStream().stats().overflows;
            if(overflows!=inputOverflows)
            {
                inputOverflows=overflows;while(commands.clusterAudioEngine().clusterStream().midi(midi)){}
                for(auto& [key,c]:channels)if(c.performance){processing.revoke(token(c));c.processingRevision=UINT64_MAX;c.renderError="midiOverflow";renderStatus(c);}
            }
        }
        for(unsigned budget=0;worker && budget<512 && commands.clusterAudioEngine().clusterStream().midi(midi);++budget)
            for(auto& [key,c]:channels)if(c.track==midi.owner && c.ready && c.performance)
            {
                if(worker)
                {if(wire->online(c.peer) && (!configureProcessing(c) || !processing.midi(token(c),midi,true))){c.renderError="midiOverflow";processing.revoke(token(c));c.processingRevision=UINT64_MAX;renderStatus(c);}break;}
                if(midi.epoch!=commands.clusterAudioEngine().clusterStream().routeEpoch(c.track))break;
                if(!wire->online(c.peer)){commands.clusterAudioEngine().clusterStream().failMidi();break;}
                const auto root=commands.clusterMasterTrack(c.track);juce::String identity;
                if(root)for(const auto& object:root->clusterMaster.objects)if(object.localId==midi.track){identity=object.key;break;}
                if(identity.isEmpty()){commands.clusterAudioEngine().clusterStream().failMidi();break;}
                auto v=envelope(c,"audio-midi");v.getDynamicObject()->setProperty(audioKeys::object,identity);v.getDynamicObject()->setProperty(audioKeys::epoch,id(midi.epoch));v.getDynamicObject()->setProperty(audioKeys::frame,id(midi.frame));v.getDynamicObject()->setProperty(audioKeys::status,int(midi.status));v.getDynamicObject()->setProperty(audioKeys::first,int(midi.first));v.getDynamicObject()->setProperty(audioKeys::second,int(midi.second));v.getDynamicObject()->setProperty(audioKeys::source,int(midi.source));
                if(!wire->send(c.peer,v)){c.renderError="midiOverflow";commands.clusterAudioEngine().clusterStream().failMidi();}break;
            }
        checkpoint(3);
        for(auto& [key,c]:channels)
        {
            if(worker && c.renderBusy)
            {
                const auto current=capture(c);const auto t=commands.clusterMasterTrack(c.track);const auto revision=commands.snapshot().revision;
                const bool sourceCurrent=revision==c.renderRevision || c.renderSource && control::sameClusterRenderSource(*commands.clusterProject(),*c.renderSource,c.track);
                if(sourceCurrent)c.renderRevision=revision;
                if(!t || t->clusterPlayback.mode!=model::ClusterPlaybackMode::render || !sourceCurrent || !current.isObject() || musicalDigest(current)!=c.renderFingerprint)
                {
                    processing.revoke(token(c));c.processingRevision=UINT64_MAX;c.renderBusy=false;c.renderSource.reset();c.renderError="stale";
                    if(!c.renderPath.empty()){std::error_code ec;std::filesystem::remove(std::filesystem::u8path(c.renderPath),ec);c.renderPath.clear();}renderStatus(c);
                }
                else if(!c.renderPath.empty())
                {
                    c.renderRevision=commands.snapshot().revision;const auto descriptor=assets.prepare(c.renderPath,token(c));
                    if(descriptor.isObject())
                    {
                        model::ClusterRender rendered;std::uint64_t rate{},channels{};
                        if(unsignedId(descriptor["bytes"],rendered.bytes) && unsignedId(descriptor["frames"],rendered.frames) && unsignedId(descriptor[audioKeys::rate],rate) && unsignedId(descriptor["channels"],channels))
                        {
                            rendered.path=assets.resolve(descriptor,token(c));rendered.hash=descriptor["sha256"].toString().toStdString();rendered.sourceDigest=c.renderFingerprint.toStdString();rendered.sampleRate=unsigned(rate);rendered.channels=unsigned(channels);
                            auto playback=t->clusterPlayback;playback.rendered=rendered;
                            const auto accepted=commands.execute(control::MixerTransaction{{control::SetClusterPlayback{c.track,std::move(playback)}}});
                            c.renderError=accepted.ok()?juce::String{}:juce::String("renderRejected");c.renderBusy=false;c.renderSource.reset();c.renderProgress=1;
                            std::error_code ec;std::filesystem::remove(std::filesystem::u8path(c.renderPath),ec);c.renderPath.clear();renderStatus(c);
                        }
                    }
                    else if(assets.error(token(c)).isNotEmpty()){c.renderError="mediaUnavailable";c.renderBusy=false;c.renderSource.reset();std::error_code ec;std::filesystem::remove(std::filesystem::u8path(c.renderPath),ec);c.renderPath.clear();renderStatus(c);}
                }
            }
            if(!worker && c.renderBusy && now-c.renderSent>=1000 && wire->online(c.peer))
            {auto v=envelope(c,"render");v.getDynamicObject()->setProperty("renderRequest",c.renderRequest);v.getDynamicObject()->setProperty(audioKeys::source,c.renderFingerprint);if(wire->send(c.peer,v))c.renderSent=now;}
            if(!c.deferred.isVoid()){const auto messageBody=c.deferred;c.deferred=Json();message(c.peer,messageBody);}
            observe(c);if(now-c.sent<1000 || !wire->online(c.peer))continue;
            if(!c.ready)
            {
                auto v=envelope(c,worker?"accept":"offer");if(!worker)v.getDynamicObject()->setProperty("name",juce::String(commands.clusterMasterTrack(c.track)->name));
                if(wire->send(c.peer,v))c.sent=now;
            }
            else if(worker)
            {
                if(!c.pending.isVoid())
                {
                    auto v=envelope(c,"propose");v.getDynamicObject()->setProperty(audioKeys::sequence,id(c.base));v.getDynamicObject()->setProperty("payload",c.pending);if(c.contents)v.getDynamicObject()->setProperty("base",stateSummary(c.basePayload));
                    if(c.patches)if(const auto patch=makeStatePatch(c.basePayload,c.pending);patch && encodeState(*patch).getNumBytesAsUTF8()*4<encodeState(c.pending).getNumBytesAsUTF8()*3)
                    {v.getDynamicObject()->removeProperty("payload");v.getDynamicObject()->setProperty("payloadPatch",*patch);}
                    if(wire->send(c.peer,v))c.sent=now;
                }
                else {auto v=envelope(c,"ack");if(wire->send(c.peer,v))c.sent=now;}
            }
            else state(c,c.lastRequest);
        }
        checkpoint(4);
        publishAudioReceiver();
    }
};
MasterSync::MasterSync(control::CommandService& c,juce::String n,bool w,std::filesystem::path p,std::shared_ptr<MasterSyncWire> io,bool transport):impl_(std::make_unique<Impl>(c,std::move(n),w,std::move(p),std::move(io),transport)){}
MasterSync::~MasterSync()=default;
void MasterSync::setBindingAuthorization(std::function<bool(const juce::String&,const model::ClusterMasterLink&,bool)> allow,std::function<void(const juce::String&,const model::ClusterMasterLink&)> accepted)
{impl_->bindingAuthorization=std::move(allow);impl_->bindingAccepted=std::move(accepted);}
void MasterSync::pump()
{
    auto& s=*impl_;s.pump();if(s.couplingStrategy==0 || s.commands.projectLifecycleLocked())return;
    if(s.worker && s.bindingAuthorization && s.couplingStrategy==1)
    {
        const auto offers=s.offers;
        for(const auto& [id,offer]:offers)
        {
            if(!s.bindingAuthorization(offer.peer,offer.link,true)){s.couplingError="automaticBindingPermissionRequired";continue;}
            const auto error=accept(juce::String(id),0,offer.generation);s.couplingError=error;if(error.isNotEmpty()){const auto pending=s.offers.find(id);if(pending!=s.offers.end())s.bindingStatus(pending->second,error);}
        }
    }
    else if(!s.worker)
    {
        std::vector<model::ObjectId> pending;
        for(auto at=s.pendingAssignments.begin();at!=s.pendingAssignments.end();)
        {
            const auto track=s.commands.clusterMasterTrack(at->first);
            if(!track || track->kind!=model::TrackKind::clusterHost || track->cluster.mode!=model::ClusterExecution::worker || track->cluster.nodeId!=at->second.toStdString()){at=s.pendingAssignments.erase(at);continue;}
            if(s.wire->online(at->second))pending.push_back(at->first);++at;
        }
        for(const auto track:pending){const auto error=offer(track);if(error.isNotEmpty())s.couplingError=error;}
    }
}
void MasterSync::pauseAssetTransfers(bool value){for(const auto& [key,c]:impl_->channels)impl_->assets.pause(impl_->token(c),value);impl_->lifecycle->pauseAssets(value);impl_->remote->pauseAssets(value);}
juce::String MasterSync::selectRemoteHost(const juce::String& peer){return impl_->remote->select(peer);}
HostResources& MasterSync::hostResources(){return *impl_->resources;}
const HostResources& MasterSync::hostResources() const{return *impl_->resources;}
void MasterSync::home(){impl_->remote->home();}
void MasterSync::prepareShutdown(){impl_->lifecycle->prepareShutdown();}
std::optional<engine::MixerChannelState> MasterSync::remoteChannel(model::ObjectId id) const{return impl_->remote->channel(id);}
Json MasterSync::remoteStatus() const{return impl_->remote->status();}
Json MasterSync::lifecycleStatus() const{return impl_->lifecycle->status();}
Json MasterSync::transportStatus() const{return impl_->transport?impl_->transport->status():Json();}
std::shared_ptr<const model::ProjectState> MasterSync::remoteProject() const{return impl_->remote->project();}
bool MasterSync::submitRemoteProject(std::shared_ptr<const model::ProjectState> p,std::uint64_t expected){return impl_->remote->submit(std::move(p),expected);}
juce::String MasterSync::submitRemoteCommands(Json operations,std::uint64_t revision,std::uint64_t generation,const juce::String& song,bool destructive){return impl_->remote->submitCommands(std::move(operations),revision,generation,song,destructive);}
juce::String MasterSync::submitRemoteUiCommand(const control::Command& command,std::uint64_t revision){return impl_->remote->submitUiCommand(command,revision);}
Json MasterSync::assetProgress() const
{
    auto rows=impl_->assets.progress();
    for(auto& row:*rows.getArray())
    {
    auto peer=impl_->lifecycle->assetPeer(row["token"].toString().toStdString());if(peer.isEmpty())peer=impl_->remote->assetPeer(row["token"].toString().toStdString());
    if(peer.isNotEmpty())
    {
        const bool receive=row["direction"].toString()=="receive";
        row.getDynamicObject()->setProperty("source",receive?peer:impl_->node);row.getDynamicObject()->setProperty("target",receive?impl_->node:peer);
        row.getDynamicObject()->setProperty("name","Projekt-Audio");row.getDynamicObject()->removeProperty("token");continue;
    }
    for(const auto& [key,c]:impl_->channels)if(row["token"].toString()==juce::String(impl_->token(c)))
    {
        const bool receive=row["direction"].toString()=="receive",local=row["direction"].toString()=="import";
        row.getDynamicObject()->setProperty("source",receive?c.peer:impl_->node);
        row.getDynamicObject()->setProperty("target",receive || local?impl_->node:c.peer);
        for(const auto& state:{c.canonical,c.pending,c.deferred["payload"]})if(state["tracks"].isArray())
            for(const auto& t:*state["tracks"].getArray())if(t["content"]["audio"].isArray())for(const auto& clip:*t["content"]["audio"].getArray())
                if(clip["asset"]["sha256"].toString()==row["sha256"].toString())row.getDynamicObject()->setProperty("name",clip["name"].toString().substring(0,128));
        row.getDynamicObject()->removeProperty("token");break;
    }
    }
    return rows;
}
control::Result MasterSync::setTimeDisplay(int format){return impl_->transport?impl_->transport->setTimeDisplay(format):control::Result{control::Error::busy};}
juce::String MasterSync::offer(model::ObjectId host)
{
    auto& s=*impl_;s.pump();if(s.worker)return "role";
    const auto t=s.commands.clusterMasterTrack(host);
    if(!t || t->kind!=model::TrackKind::clusterHost || t->cluster.mode!=model::ClusterExecution::worker){s.pendingAssignments.erase(host);return "unavailable";}
    if(!s.wire->online(t->cluster.nodeId))
    {
        if(s.pendingAssignments.size()>=maxChannels && !s.pendingAssignments.contains(host))return "limit";
        s.pendingAssignments[host]=juce::String(t->cluster.nodeId);return "unavailable";
    }
    s.pendingAssignments.erase(host);
    if(s.channels.size()>=maxChannels && !s.channels.contains(t->clusterMaster.id))return "limit";
    if(!t->clusterMaster.id.empty() && s.channels.contains(t->clusterMaster.id))return {};
    auto link=t->clusterMaster;
    if(!link.id.empty() && (link.workerNode!=t->cluster.nodeId || link.masterTrack!=host))return "identity";
    if(link.id.empty())link={1,juce::Uuid().toString().toStdString(),s.node.toStdString(),t->cluster.nodeId,host,false,{}};
    if(link.masterNode!=s.node.toStdString())return "identity";
    const auto result=s.commands.execute(control::MixerTransaction{{control::SetClusterMasterLink{host,link}}});if(!result.ok())return "invalid";
    Impl::Channel c;c.track=host;c.link=link;c.generation=juce::Uuid().toString();c.peer=link.workerNode;c.tracks=s.wire->tracksSupported(c.peer);c.contents=s.wire->contentsSupported(c.peer);c.performance=s.wire->performanceSupported(c.peer);c.presentation=s.wire->presentationSupported(c.peer);c.sequence=link.sequence;c.observed=s.capture(c);c.canonical=c.observed;
    c.bindingConnection=s.wire->connection(c.peer);s.channels[link.id]=std::move(c);s.pump();return {};
}
juce::String MasterSync::accept(const juce::String& id,model::ObjectId target,const juce::String& expectedGeneration)
{
    auto& s=*impl_;s.pump();const auto at=s.offers.find(id.toStdString());if(!s.worker || at==s.offers.end() || !s.wire->online(at->second.peer))return "unavailable";
    if(s.commands.projectLifecycleLocked())return "busy";
    if(at->second.connection!=s.wire->connection(at->second.peer) || at->second.project!=s.commands.projectGeneration())return "stale";
    if(s.channels.size()>=maxChannels && !s.channels.contains(id.toStdString()))return "limit";
    if(expectedGeneration.isNotEmpty() && expectedGeneration!=at->second.generation)return "stale";
    auto link=at->second.link;link.worker=true;
    for(const auto& row:s.commands.clusterProject()->tracks)
        if(!row.clusterMaster.id.empty() && row.clusterMaster.worker && row.clusterMaster.masterNode==link.masterNode && row.clusterMaster.workerNode==link.workerNode && row.clusterMaster.masterTrack==link.masterTrack && row.clusterMaster.id!=link.id)return "duplicate";
    // Rejoining an existing saved binding never creates a duplicate submix.
    for(std::size_t offset=0;;){const auto page=s.commands.tracks(offset);for(const auto& row:page.items)if(const auto t=s.commands.clusterMasterTrack(row.id);t && t->clusterMaster.id==link.id){if(t->clusterMaster.masterNode!=link.masterNode || t->clusterMaster.workerNode!=link.workerNode || t->clusterMaster.masterTrack!=link.masterTrack || !t->clusterMaster.worker)return "identity";if(target && target!=t->id)return "identity";target=t->id;}if(!page.nextOffset)break;offset=*page.nextOffset;}
    if(target)
    {
        const auto t=s.commands.clusterMasterTrack(target);if(!t || t->kind!=model::TrackKind::submix || (!t->clusterMaster.id.empty() && t->clusterMaster.id!=link.id))return "invalid";
    }
    else
    {
        const auto name=juce::String("Host Master - ")+at->second.name;
        const auto result=s.commands.execute(control::AddTrack{model::TrackKind::submix,name.substring(0,40).toStdString()});if(!result.ok())return "invalid";target=result.id;
    }
    const auto previous=s.commands.clusterMasterTrack(target);
    if(previous->clusterMaster.worker && previous->clusterMaster.id==link.id && previous->clusterMaster.masterNode==link.masterNode && previous->clusterMaster.workerNode==link.workerNode && previous->clusterMaster.masterTrack==link.masterTrack)
    {
        // An explicitly confirmed manual rejoin uses the same first-checkpoint
        // comparison as a known automatic rejoin. Preserve divergent offline
        // edits there; an unchanged saved link is not itself a conflict.
        auto c=s.savedChannel(*previous,at->second.generation);c.patches=c.contents && at->second.patches;
        if(!c.observed.isObject())return "invalid";
        if(s.bindingAccepted)s.bindingAccepted(at->second.peer,link);s.couplingError.clear();s.channels[link.id]=std::move(c);s.offers.erase(at);s.pump();return {};
    }
    if(!previous->clusterMaster.id.empty()){link.points=previous->clusterMaster.points;link.objects=previous->clusterMaster.objects;link.sequence=previous->clusterMaster.sequence;}
    Impl::Channel c;c.track=target;c.link=link;c.peer=at->second.peer;c.generation=at->second.generation;c.tracks=s.wire->tracksSupported(c.peer);c.contents=s.wire->contentsSupported(c.peer);c.performance=s.wire->performanceSupported(c.peer);c.presentation=s.wire->presentationSupported(c.peer);c.patches=c.contents && at->second.patches;c.observed=payload(*previous,s.node);if(c.tracks)c.observed.getDynamicObject()->setProperty(audioKeys::tracks,trackPayload(*s.commands.clusterProject(),target));
    const auto local=s.commands.clusterProject();
    const bool content=std::any_of(local->tracks.begin(),local->tracks.end(),[&](const auto& t){return model::trackDescendsFrom(*local,t.id,target);});
    if((c.tracks && content || !previous->clusterMaster.id.empty() || previous->mixer!=model::MixerState{} || previous->automation!=std::array<model::AutomationCurve,3>{}) && !s.preserve(c,c.observed,"explicitRejoin"))return "conflictStorage";
    const auto result=s.commands.execute(control::MixerTransaction{{control::SetClusterMasterLink{target,link}}});if(!result.ok())return "invalid";
    // Compare the first checkpoint against the full negotiated schema. The
    // narrow pre-link payload lacks performance/clock fields and would turn
    // an ordinary initial fader transfer into a false concurrent-edit conflict.
    c.observed=s.capture(c);
    c.bindingConnection=s.wire->connection(c.peer);if(s.bindingAccepted)s.bindingAccepted(at->second.peer,link);s.couplingError.clear();s.channels[link.id]=std::move(c);s.offers.erase(at);s.pump();return {};
}
void MasterSync::setCouplingStrategy(int value)
{if(value>=0 && value<=2){impl_->couplingStrategy=value;impl_->couplingError.clear();}}
void MasterSync::setAutomaticRecovery(bool enabled){impl_->lifecycle->setAutomaticRecovery(enabled);}
void MasterSync::detach(model::ObjectId track)
{
    auto& s=*impl_;s.pendingAssignments.erase(track);if(const auto t=s.commands.clusterMasterTrack(track))
    {const auto at=s.channels.find(t->clusterMaster.id);if(at!=s.channels.end()){s.wire->send(at->second.peer,s.envelope(at->second,"close"));s.release(at->second);s.channels.erase(at);}auto value=t->clusterPlayback;if(value.mode==model::ClusterPlaybackMode::live)value.mode=model::ClusterPlaybackMode::disabled;(void)s.commands.execute(control::MixerTransaction{{control::SetClusterPlayback{track,value},control::SetClusterMasterLink{track,{}}}});}
}
juce::String MasterSync::channelState(model::ObjectId track) const
{
    if(impl_->commands.projectLifecycleLocked())return impl_->lifecycle->status()["state"].toString();
    const auto project=impl_->commands.clusterProject();
    for(const auto& t:project->tracks)if(t.id==track && t.clusterHostId){track=t.clusterHostId;break;}
    for(const auto& [key,c]:impl_->channels)if(model::trackDescendsFrom(*project,track,c.track)){track=c.track;break;}
    for(const auto& [key,c]:impl_->channels)if(c.track==track)
    {
        if(impl_->assets.error(impl_->token(c)).isNotEmpty())return "unavailable";
        if(c.error.isNotEmpty())return c.error;if(c.conflict)return "conflict";
        const auto reason=impl_->wire->performanceError(c.peer);
        if(!impl_->wire->online(c.peer))return reason.isEmpty()?juce::String("offline"):reason;
        const auto local=impl_->commands.clusterMasterTrack(c.track);
        if(local && local->clusterPlayback.mode==model::ClusterPlaybackMode::live)
        {if(reason.isNotEmpty())return reason;if(c.renderError.isNotEmpty())return "audioStartFailed";}
        if(!c.ready && c.bindingError.isNotEmpty())return c.bindingError;
        return !c.ready || !c.pending.isVoid() || !c.deferred.isVoid() || !impl_->worker && (c.acknowledgedSequence!=c.sequence || c.acknowledgedConnection!=impl_->wire->connection(c.peer))?"syncing":"synchronized";
    }
    return "inactive";
}
juce::String MasterSync::setPlayback(model::ObjectId track,model::ClusterPlaybackMode mode)
{
    auto& s=*impl_;s.pump();
    const auto local=s.commands.clusterMasterTrack(track);if(!local || static_cast<unsigned>(mode)>2)return "invalid";
    // Cached playback and return to local editing remain available while offline.
    if(mode==model::ClusterPlaybackMode::disabled || mode==model::ClusterPlaybackMode::render && local->clusterPlayback.rendered)
    {auto value=local->clusterPlayback;value.mode=mode;return s.commands.execute(control::MixerTransaction{{control::SetClusterPlayback{track,std::move(value)}}}).ok()?juce::String{}:juce::String("busy");}
    for(auto& [key,c]:s.channels)if(c.track==track)
    {
        const auto reason=s.wire->performanceError(c.peer);if(reason.isNotEmpty())return reason;
        if(!c.performance)return "missingCapability";
        if(!c.ready && !c.resumed)return "bindingUnconfirmed";
        if(c.link.id!=local->clusterMaster.id || c.link.masterNode!=local->clusterMaster.masterNode || c.link.workerNode!=local->clusterMaster.workerNode)return "identity";
        const auto t=s.commands.clusterMasterTrack(track);if(!t || static_cast<unsigned>(mode)>2)return "invalid";
        auto value=t->clusterPlayback;value.mode=mode;
        return s.commands.execute(control::MixerTransaction{{control::SetClusterPlayback{track,std::move(value)}}}).ok()?juce::String{}:juce::String("busy");
    }
    const auto peer=s.worker?local->clusterMaster.masterNode:local->cluster.nodeId;
    const auto reason=s.wire->performanceError(peer);return reason.isEmpty()?juce::String("bindingUnconfirmed"):reason;
}
juce::String MasterSync::render(model::ObjectId track)
{
    auto& s=*impl_;s.pump();for(auto& [key,c]:s.channels)if(c.track==track)
    {
        const auto reason=s.wire->performanceError(c.peer);if(reason.isNotEmpty())return reason;
        if(!c.performance)return "missingCapability";if(!c.ready)return "bindingUnconfirmed";
        const auto t=s.commands.clusterMasterTrack(track);if(!t || t->clusterPlayback.mode!=model::ClusterPlaybackMode::render)return "invalid";
        if(c.renderBusy)return "busy";const auto value=s.capture(c);if(!value.isObject())return "syncing";
        const auto request=juce::Uuid().toString(),fingerprint=musicalDigest(value);
        if(s.worker)return s.beginRender(c,request,fingerprint)?juce::String{}:c.renderError;
        c.renderRequest=request;c.renderRequestsSeen.push_back(request);while(c.renderRequestsSeen.size()>32)c.renderRequestsSeen.pop_front();c.renderFingerprint=fingerprint;c.renderProgress=0;c.renderError.clear();c.renderBusy=true;c.renderSent=0;s.pump();return {};
    }
    const auto t=s.commands.clusterMasterTrack(track);if(!t)return "invalid";
    const auto reason=s.wire->performanceError(s.worker?t->clusterMaster.masterNode:t->cluster.nodeId);return reason.isEmpty()?juce::String("bindingUnconfirmed"):reason;
}
juce::String MasterSync::newSong()
{impl_->pump();return impl_->lifecycle->newSong();}
juce::String MasterSync::decideNewSong(const juce::String& operation,int choice)
{return impl_->lifecycle->decide(operation,choice);}
juce::String MasterSync::saveClusterProject(std::filesystem::path path,bool saveAs)
{impl_->pump();return impl_->lifecycle->saveProject(std::move(path),saveAs);}
juce::String MasterSync::setClusterSavePath(const juce::String& operation,std::filesystem::path path)
{return impl_->lifecycle->savePath(operation,std::move(path));}
juce::String MasterSync::openClusterProject(std::filesystem::path path)
{impl_->pump();return impl_->lifecycle->openProject(std::move(path));}
juce::String MasterSync::setClusterOpenPath(const juce::String& operation,std::filesystem::path path)
{return impl_->lifecycle->openPath(operation,std::move(path));}
juce::String MasterSync::closeClusterProject()
{impl_->pump();return impl_->lifecycle->closeProject();}
Json MasterSync::status() const
{
    auto rows=array(),pending=array(),submixes=array(),returns=array();
    auto& audioEngine=impl_->commands.clusterAudioEngine();
    if(!impl_->worker)for(const auto& route:impl_->audioRoutes)
    {
        const auto ready=audioEngine.clusterStream().state(route.track);
        const char* name=!route.online?"offline":ready==engine::ClusterAudioState::ready?"ready":"buffering";
        returns.append(object({{"track",id(route.track)},{"state",name},{"connection",id(route.connection)},
            {"epoch",id(audioEngine.clusterStream().routeEpoch(route.track))},
            {"playback_ready",audioEngine.clusterStream().playbackReady(route.track)}}));
    }
    for(const auto& [key,c]:impl_->channels)rows.append(object({{"masterTrack",id(c.link.masterTrack)},{"localTrack",id(c.track)},{"workerNode",juce::String(c.link.workerNode)},{"masterNode",juce::String(c.link.masterNode)},{"confirmedSequence",c.acknowledgedSequence?Json(id(*c.acknowledgedSequence)):Json()},{"confirmedConnection",id(c.acknowledgedConnection)},{"connection",id(impl_->wire->connection(c.peer))},{"performance",c.performance},{"rendering",c.renderBusy},{"renderProgress",c.renderProgress},{"renderError",c.renderError},{"track",id(c.track)},{"link",juce::String(key)},{"peer",c.peer},{"generation",c.generation},{"sequence",id(c.sequence)},{"contents",c.contents},{"assetError",impl_->assets.error(impl_->token(c))},{"state",channelState(c.track)}}));
    for(const auto& [key,o]:impl_->offers)pending.append(object({{"id",juce::String(key)},{"peer",o.peer},{"name",o.name},{"generation",o.generation},{"masterTrack",id(o.link.masterTrack)}}));
    for(const auto& t:impl_->commands.clusterProject()->tracks)if(t.kind==model::TrackKind::submix)submixes.append(object({{"track",id(t.id)},{"name",juce::String(t.name)},{"link",juce::String(t.clusterMaster.id)},{"masterNode",juce::String(t.clusterMaster.masterNode)},{"masterTrack",id(t.clusterMaster.masterTrack)}}));
    const auto path=impl_->storage.u8string();auto timings=array();for(auto ms:impl_->pumpMaxMs)timings.append(ms);
    const auto stream=audioEngine.clusterStream().stats();const auto timing=audioEngine.deviceCallbackStats();const auto audio=audioEngine.telemetry();
    auto meters=array();for(std::size_t i=0;i<audioEngine.mixerChannelCount();++i){if(i>=31 && i+1!=audioEngine.mixerChannelCount())continue;engine::MixerChannelState channel;if(audioEngine.mixerChannel(i,channel)){auto peak=array(),rms=array();for(unsigned ch=0;ch<2;++ch){peak.append(channel.meter.peak[ch]);rms.append(channel.meter.rms[ch]);}meters.append(object({{"channel",id(channel.id)},{"volume",channel.volume},{"peak",peak},{"rms",rms}}));}}
    const auto live=object({{"mode","live_network_return"},{"offline_rendering_included",false},{"sample_rate",stream.sampleRate},{"block_frames",int(engine::clusterBlockFrames)},{"playing",stream.playing},{"active_streams",int(stream.activeStreams)},
        {"received_blocks",id(stream.received)},{"missing_blocks",id(stream.missing)},{"underruns",id(stream.underruns)},
        {"offline_blocks",id(stream.offlineBlocks)},{"buffering_blocks",id(stream.bufferingBlocks)},
        {"disconnects",id(stream.disconnects)},{"reconnects",id(stream.reconnects)},{"recoveries",id(stream.recoveries)},{"returns",returns},
        {"late_or_duplicate_blocks",id(stream.late)},{"overflows",id(stream.overflows)},{"discarded_on_epoch_reset",id(stream.discardedOnReset)},{"stream_resets",id(stream.resets)},
        {"buffered_frames",int(stream.bufferedFrames)},{"buffer_capacity_frames",int(stream.bufferCapacityFrames)},{"buffer_scope","approximate sum of queued frames; excludes currently consumed block"},
        {"input_peak",stream.inputPeak},{"input_rms",stream.inputRms},{"input_scope","last received stereo PCM block"},{"output_peak",stream.outputPeak},{"output_rms",stream.outputRms},{"output_scope","last 512 delivered network-return frames before local master"},
        {"arrival_jitter_ms",stream.arrivalJitterMs},{"request_return_ms",stream.roundTripMs},{"max_request_return_ms",stream.maxRoundTripMs},{"latency_scope","same-clock request/return includes network and worker DSP; not one-way latency"},
        {"buffer_latency_ms",stream.sampleRate>0?1000.0*stream.latencyFrames/stream.sampleRate:0.0},{"callback_observed",timing.calls!=0},{"callback_count",id(timing.calls)},{"callback_last_us",id(timing.lastUs)},{"callback_max_us",id(timing.maxUs)},{"callback_deadline_misses",id(timing.deadlineMisses)},{"callback_frames",int(timing.frames)},
        {"master_peak_left",audio.peakLeft},{"master_peak_right",audio.peakRight},{"mixer_meters",meters},{"mixer_meters_truncated",audioEngine.mixerChannelCount()>32},{"clock_scope","PCM is rendered on the master frame timeline; transport clock drift is reported separately"}});
    return object({{"version",1},{"liveAudio",live},{"couplingStrategy",impl_->couplingStrategy},{"couplingError",impl_->couplingError},{"assetProgress",assetProgress()},{"remoteContext",remoteStatus()},{"projectLifecycle",lifecycleStatus()},{"channels",rows},{"offers",pending},{"submixes",submixes},{"conflicts",int(impl_->conflicts)},{"conflictDirectory",juce::String::fromUTF8(reinterpret_cast<const char*>(path.c_str()))},{"meterTelemetry",impl_->wire->meterDiagnostics()},{"networkAudio",true},{"liveBlockFrames",int(engine::clusterBlockFrames)},{"pumpMaxMs",timings},{"processing",impl_->processing.diagnostics()},{"latencyFrames",int(impl_->commands.clusterAudioEngine().clusterStream().stats().latencyFrames)},{"underruns",id(impl_->commands.clusterAudioEngine().clusterStream().stats().underruns)},{"transport",transportStatus()}});
}
void MasterSync::drainQaAudioTrace(std::ostream& out)
{
    impl_->commands.clusterAudioEngine().clusterStream().drainQaTrace(out);
    impl_->processing.drainQaTrace(out);
}
void MasterSync::setCommandAuthorization(std::function<bool(const juce::String&,unsigned)> check){impl_->remote->setCommandAuthorization(check);impl_->resources->setCommandAuthorization(std::move(check));}
void MasterSync::setRemoteFileHandler(RemoteFileHandler handler){impl_->remote->setRemoteFileHandler(std::move(handler));}
juce::String MasterSync::submitRemoteFile(bool open){return impl_->remote->submitRemoteFile(open);}
void MasterSync::setRemoteAuthorization(std::function<bool(const juce::String&,unsigned)> edit,std::function<bool(const juce::String&)> view)
{impl_->remote->setRemoteAuthorization(std::move(edit),std::move(view));}
void MasterSync::setGatewayHandler(std::function<Json(const juce::String&,const Json&)> handler){impl_->remote->setGatewayHandler(std::move(handler));}
juce::String MasterSync::submitRemoteGateway(const juce::String& toolName,Json arguments,const juce::String& client,std::uint64_t revision,std::uint64_t generation,const juce::String& song,bool criticalApproved)
{return impl_->remote->submitGateway(toolName,std::move(arguments),client,revision,generation,song,criticalApproved);}

}
