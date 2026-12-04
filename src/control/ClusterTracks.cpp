#include <opendaw/control/ClusterTracks.h>
#include "PatternCommands.h"
#include <algorithm>
#include <map>
#include <set>
#include <limits>
#include <unordered_set>

namespace opendaw::control
{
using namespace model;
namespace
{
Track* find(ProjectState& p,ObjectId id){for(auto& t:p.tracks)if(t.id==id)return &t;return nullptr;}
struct Failure {};
}
std::vector<ObjectId> clusterTrackIds(const ProjectState& p,ObjectId channel)
{
    const Track* root=nullptr;for(const auto& t:p.tracks)if(t.id==channel)root=&t;
    std::vector<ObjectId> ids;if(!root || root->clusterMaster.id.empty())return ids;
    for(const auto& t:p.tracks)if(t.id!=channel && (root->clusterMaster.worker?trackDescendsFrom(p,t.id,channel):t.clusterHostId==channel))ids.push_back(t.id);
    return ids;
}
void visitClusterObjects(const Track& t,const std::function<void(ObjectId)>& f)
{
    f(t.id);for(const auto& c:t.clips){f(c.id);for(const auto& n:c.notes)f(n.id);for(const auto& e:c.events)f(e.id);}
    for(const auto& c:t.audioClips)f(c.id);
    for(const auto& a:t.automation)for(const auto& point:a.points)f(point.id);
}
Result registerClusterObjects(ProjectState& p,ObjectId channel,const std::string& node)
{
    auto* root=find(p,channel);if(!root || root->clusterMaster.id.empty())return {Error::invalidProject};
    if(node!=root->clusterMaster.masterNode && node!=root->clusterMaster.workerNode)return {Error::invalidProject};
    const auto ids=clusterTrackIds(p,channel);auto& ledger=root->clusterMaster.objects;
    std::unordered_set<ObjectId> known;for(const auto& a:ledger)known.insert(a.localId);
    for(const auto& t:p.tracks)if(std::find(ids.begin(),ids.end(),t.id)!=ids.end())visitClusterObjects(t,[&](ObjectId id)
    {if(known.insert(id).second)ledger.push_back({id,node+":"+std::to_string(id)});});
    return {ledger.size()<=maxClusterObjects?Error::none:Error::limitExceeded};
}
void retainClusterLedgers(ProjectState& next,const ProjectState& old)
{
    for(auto& t:next.tracks)if(!t.clusterMaster.id.empty())for(const auto& before:old.tracks)if(t.clusterMaster.id==before.clusterMaster.id)
    {
        t.clusterMaster.sequence=std::max(t.clusterMaster.sequence,before.clusterMaster.sequence);
        std::unordered_set<std::string> known;for(const auto& a:t.clusterMaster.objects)known.insert(a.key);
        for(const auto& a:before.clusterMaster.objects)if(known.insert(a.key).second)t.clusterMaster.objects.push_back(a);
        if(!t.clusterMaster.objects.empty())next.nextId=std::max(next.nextId,old.nextId);
    }
}
bool sameClusterRenderSource(const ProjectState& next,const ProjectState& old,ObjectId channel)
{
    const auto root=std::find_if(next.tracks.begin(),next.tracks.end(),[&](const auto& t){return t.id==channel;});
    const auto before=std::find_if(old.tracks.begin(),old.tracks.end(),[&](const auto& t){return t.id==channel;});
    if(root==next.tracks.end() || before==old.tracks.end() || root->kind!=before->kind || root->effects!=before->effects || (!root->effects.empty() && root->automationMode!=before->automationMode))return false;
    if(root->clusterMaster.worker && next.master!=old.master)return false;
    if(root->clusterMaster.worker)
    {
        const auto solos=[](const ProjectState& p){std::vector<ObjectId> ids;for(const auto& t:p.tracks)if(t.mixer.solo)ids.push_back(t.id);std::sort(ids.begin(),ids.end());return ids;};
        if(solos(next)!=solos(old))return false;
    }
    const auto ownedIds=[&](const ProjectState& p){std::vector<ObjectId> ids;for(const auto& t:p.tracks)if(t.id!=channel && (root->kind==TrackKind::clusterHost?t.clusterHostId==channel:trackDescendsFrom(p,t.id,channel)))ids.push_back(t.id);return ids;};
    const auto normalize=[&](const ProjectState& p)
    {
        std::vector<Track> content;const auto ids=ownedIds(p);
        for(const auto& source:p.tracks)if(std::find(ids.begin(),ids.end(),source.id)!=ids.end())
        {auto t=source;t.colour=0;t.submixCollapsed=false;t.cluster={};t.clusterMaster={};t.clusterPlayback={};t.mixer.solo=false;for(auto& c:t.automation)c.visible=false;content.push_back(std::move(t));}
        return content;
    };
    const auto owned=[&](const ProjectState& p){std::vector<PluginSlot> slots;const auto ids=ownedIds(p);for(const auto& slot:p.plugins)if(slot.channel==channel || std::find(ids.begin(),ids.end(),slot.channel)!=ids.end())slots.push_back(slot);return slots;};
    return next.tempoBpm==old.tempoBpm && next.tempoMap==old.tempoMap && next.timeSignature==old.timeSignature && next.meterMap==old.meterMap && normalize(next)==normalize(old) && owned(next)==owned(old);
}
void invalidateClusterRenders(ProjectState& next,const ProjectState& old)
{
    for(auto& root:next.tracks)if(root.clusterPlayback.rendered && !root.clusterPlayback.rendered->stale)
    {
        const auto before=std::find_if(old.tracks.begin(),old.tracks.end(),[&](const auto& t){return t.id==root.id;});
        if(before==old.tracks.end() || !before->clusterPlayback.rendered || before->clusterPlayback.rendered->hash!=root.clusterPlayback.rendered->hash)continue;
        if(!sameClusterRenderSource(next,old,root.id))root.clusterPlayback.rendered->stale=true;
    }
}
Result applyClusterTracks(ProjectState& p,const ReplaceClusterTracks& tx)
{
    try
    {
        auto* root=find(p,tx.channel);if(!root || root->clusterMaster.id.empty() || tx.tracks.size()>maxTracks || tx.identities.size()>maxClusterObjects)return {Error::invalidProject};
        const auto link=root->clusterMaster;
        if(tx.localNode!=link.masterNode && tx.localNode!=link.workerNode)return {Error::invalidProject};
        const auto oldIds=clusterTrackIds(p,tx.channel);
        const auto registered=registerClusterObjects(p,tx.channel,tx.localNode);if(!registered.ok())return registered;
        auto ledger=find(p,tx.channel)->clusterMaster.objects;
        std::map<std::string,ObjectId> mapped;for(const auto& a:ledger)mapped.emplace(a.key,a.localId);
        std::set<std::string> unique;std::vector<ObjectId> ids;
        for(const auto& key:tx.identities)
        {
            const auto split=key.find(':');
            if(split!=32 || key.size()<34 || key.size()>53 || (key.substr(0,32)!=link.masterNode && key.substr(0,32)!=link.workerNode) || key[33]=='0' || !std::all_of(key.begin()+33,key.end(),[](char c){return c>='0' && c<='9';}) || !unique.insert(key).second)throw Failure{};
            auto at=mapped.find(key);
            if(at==mapped.end())
            {
                if(ledger.size()>=maxClusterObjects || p.nextId==std::numeric_limits<ObjectId>::max())return {Error::limitExceeded};
                const auto id=p.nextId++;ledger.push_back({id,key});at=mapped.emplace(key,id).first;
            }
            ids.push_back(at->second);
        }
        const auto remap=[&](ObjectId id){if(!id || id>ids.size())throw Failure{};return ids[std::size_t(id-1)];};
        std::vector<Track> replacement;std::set<std::string> keys;
        for(const auto& row:tx.tracks)
        {
            if(!keys.insert(row.key).second || !mapped.contains(row.key))throw Failure{};
            auto t=row.state;t.id=remap(t.id);if(t.id!=mapped.at(row.key) || t.id==tx.channel || (t.kind!=TrackKind::audio && t.kind!=TrackKind::midi && t.kind!=TrackKind::submix))throw Failure{};
            // Native instruments, effects and local presentation stay on their owning host.
            if(const auto* old=find(p,t.id))
            {
                if(std::find(oldIds.begin(),oldIds.end(),t.id)==oldIds.end())throw Failure{};
                t.instrument=old->instrument;t.effects=old->effects;t.instances=old->instances;t.colour=old->colour;t.submixCollapsed=old->submixCollapsed;
                t.mixer.solo=old->mixer.solo;
                for(std::size_t lane=0;lane<3;++lane)t.automation[lane].visible=old->automation[lane].visible || (old->automation[lane].points.empty() && !t.automation[lane].points.empty());
                if(!tx.contents){t.clips=old->clips;t.audioClips=old->audioClips;t.mixer=old->mixer;t.automation=old->automation;t.automationMode=old->automationMode;t.midiTranspose=old->midiTranspose;}
            }
            t.clusterHostId=link.worker?0:tx.channel;
            if(!find(p,t.id))for(auto& curve:t.automation)curve.visible=!curve.points.empty();
            t.submixId=row.parent.empty()?(link.worker?tx.channel:0):mapped.contains(row.parent)?mapped.at(row.parent):0;
            if(!row.parent.empty() && !t.submixId)throw Failure{};
            if(tx.contents)
            {
                for(auto& c:t.clips){c.id=remap(c.id);for(auto& n:c.notes)n.id=remap(n.id);for(auto& e:c.events)e.id=remap(e.id);}
                for(auto& c:t.audioClips)c.id=remap(c.id);
                for(auto& a:t.automation)for(auto& point:a.points)point.id=remap(point.id);
            }
            replacement.push_back(std::move(t));
        }
        for(const auto& row:tx.tracks)if(!row.parent.empty() && !keys.contains(row.parent))throw Failure{};
        // Removal uses the normal reference cleanup, including pattern/scene assignments.
        std::set<ObjectId> kept;for(const auto& t:replacement)kept.insert(t.id);
        for(auto id:oldIds)if(!kept.contains(id))removeTrackPatternReferences(p,id);
        for(auto& t:p.tracks)if(std::find(oldIds.begin(),oldIds.end(),t.id)==oldIds.end() && std::find(oldIds.begin(),oldIds.end(),t.submixId)!=oldIds.end())t.submixId=link.worker?tx.channel:0;
        std::size_t insert=p.tracks.size();for(std::size_t i=0;i<p.tracks.size();++i)if(std::find(oldIds.begin(),oldIds.end(),p.tracks[i].id)!=oldIds.end()){insert=i;break;}
        std::erase_if(p.tracks,[&](const auto& t){return std::find(oldIds.begin(),oldIds.end(),t.id)!=oldIds.end();});
        insert=std::min(insert,p.tracks.size());p.tracks.insert(p.tracks.begin()+static_cast<std::ptrdiff_t>(insert),replacement.begin(),replacement.end());
        root=find(p,tx.channel);root->clusterMaster.sequence=ledger.empty()?0:tx.sequence;root->clusterMaster.objects=std::move(ledger);
        return {};
    }
    catch(const Failure&){return {Error::invalidProject};}
}
}
