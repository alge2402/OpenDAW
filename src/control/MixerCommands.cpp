#include <opendaw/control/MixerCommands.h>
#include <opendaw/control/ClusterTracks.h>
#include <algorithm>
#include <limits>
namespace opendaw::control
{
namespace
{
using namespace model;
struct Failure {Error error;};
void require(bool b,Error e){if(!b)throw Failure{e};}
ObjectId allocate(ProjectState& p){require(p.nextId<std::numeric_limits<ObjectId>::max(),Error::idExhausted);return p.nextId++;}
Track& track(ProjectState& p,ObjectId id){for(auto& t:p.tracks)if(t.id==id)return t;throw Failure{Error::trackNotFound};}
AutomationCurve& curve(ProjectState& p,ObjectId id,AutomationTarget target)
{
    const auto n=static_cast<unsigned>(target);require(n<(id?3u:2u),Error::invalidAutomationPoint);
    return id?track(p,id).automation[n]:p.master.automation[n];
}
std::vector<EffectSlot>& effects(ProjectState& p,ObjectId id){return id?track(p,id).effects:p.master.effects;}
void pointValue(AutomationTarget target,Tick tick,double value){require(tick>=0 && tick<=maxTimelineTicks && validAutomationValue(target,value),Error::invalidAutomationPoint);}
ObjectId add(ProjectState& p,AutomationCurve& c,Tick tick,double value)
{
    require(c.points.size()<maxAutomationPointsPerCurve,Error::limitExceeded);
    require(std::none_of(c.points.begin(),c.points.end(),[&](const auto& a){return a.tick==tick;}),Error::automationConflict);
    const auto id=allocate(p);c.points.push_back(automationPointForInsert(c.points,id,tick,value));std::sort(c.points.begin(),c.points.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});return id;
}
}
Result applyMixerTransaction(model::ProjectState& p,const MixerTransaction& tx)
{
    if(tx.edits.size()>64)return {Error::batchTooLarge};
    try
    {
        Result result;
        for(const auto& edit:tx.edits)result=std::visit([&](const auto& v)->Result
        {
            using T=std::decay_t<decltype(v)>;
            if constexpr(std::is_same_v<T,ReplaceClusterTracks>)return applyClusterTracks(p,v);
            else if constexpr(std::is_same_v<T,SetClusterPlayback>)
            {
                auto& t=track(p,v.channel);require(t.kind==TrackKind::clusterHost || t.kind==TrackKind::submix && !t.clusterMaster.id.empty(),Error::invalidTrackKind);
                t.clusterPlayback=v.value;if(t.clusterPlayback.rendered && !t.clusterPlayback.rendered->id)t.clusterPlayback.rendered->id=allocate(p);
            }
            else if constexpr(std::is_same_v<T,SetClusterMasterLink>)
            {
                auto& t=track(p,v.channel);require(t.kind==TrackKind::clusterHost || t.kind==TrackKind::submix,Error::invalidTrackKind);
                require(validClusterMasterLink(v.link),Error::invalidProject);t.clusterMaster=v.link;
            }
            else if constexpr(std::is_same_v<T,ReplaceClusterMasterState>)
            {
                auto& t=track(p,v.channel);require(!t.clusterMaster.id.empty(),Error::invalidTrackKind);
                const auto solo=t.mixer.solo;t.mixer=v.mixer;t.mixer.solo=solo;t.automationMode=v.mode;
                if(v.colour){require(!*v.colour || (*v.colour>>24)==255,Error::invalidMixerParameter);t.colour=*v.colour;}
                if(v.name){require(validName(*v.name),Error::invalidName);t.name=*v.name;}
                if(v.playback){const auto previous=t.clusterPlayback.rendered;t.clusterPlayback=*v.playback;if(t.clusterPlayback.rendered)t.clusterPlayback.rendered->id=previous && previous->hash==t.clusterPlayback.rendered->hash?previous->id:allocate(p);}
                auto curves=v.automation;std::vector<ClusterPointIdentity> identities;
                std::size_t index{};
                for(unsigned lane=0;lane<3;++lane)
                {
                    curves[lane].visible=t.automation[lane].visible || (t.automation[lane].points.empty() && !curves[lane].points.empty());
                    for(auto& a:curves[lane].points)
                    {
                        require(index<v.identities.size(),Error::invalidAutomationPoint);const auto& key=v.identities[index++].key;
                        const auto old=std::find_if(t.clusterMaster.points.begin(),t.clusterMaster.points.end(),[&](const auto& x){return x.key==key;});
                        const auto exists=old!=t.clusterMaster.points.end() && std::any_of(t.automation[lane].points.begin(),t.automation[lane].points.end(),[&](const auto& x){return x.id==old->localId;});
                        // A local point's default wire key also preserves its ordinary ID on acknowledgement.
                        ObjectId local=exists?old->localId:0;
                        if(!local && a.id && std::any_of(t.automation[lane].points.begin(),t.automation[lane].points.end(),[&](const auto& x){return x.id==a.id;}))local=a.id;
                        a.id=local?local:allocate(p);identities.push_back({a.id,key});
                    }
                }
                require(index==v.identities.size(),Error::invalidAutomationPoint);
                t.automation=std::move(curves);t.clusterMaster.points=std::move(identities);
            }
            else if constexpr(std::is_same_v<T,SetSubmixParent>)
            {
                auto& member=track(p,v.track);require(member.kind==TrackKind::audio || member.kind==TrackKind::midi || member.kind==TrackKind::submix && member.clusterMaster.id.empty(),Error::invalidTrackKind);
                if(v.group)require(v.group!=v.track && (track(p,v.group).kind==TrackKind::submix || track(p,v.group).kind==TrackKind::clusterHost),Error::invalidTrackKind);
                require(!v.group || !trackDescendsFrom(p,v.group,v.track),Error::invalidTrackKind);
                const bool host=v.group && track(p,v.group).kind==TrackKind::clusterHost;
                member.submixId=host?0:v.group;
                if(v.group)
                {
                    const auto owner=host?v.group:track(p,v.group).clusterHostId;member.clusterHostId=owner;
                    // Moving a populated local bus into a cluster adopts its
                    // complete subtree atomically, including nested routing.
                    if(member.kind==TrackKind::submix)for(auto& child:p.tracks)if(trackDescendsFrom(p,child.id,member.id))child.clusterHostId=owner;
                }
            }
            else if constexpr(std::is_same_v<T,SetSubmixCollapsed>){auto& group=track(p,v.group);require(group.kind==TrackKind::submix || group.kind==TrackKind::clusterHost,Error::invalidTrackKind);group.submixCollapsed=v.collapsed;}
            else if constexpr(std::is_same_v<T,MoveTrack>)
            {
                const auto parent=track(p,v.track).submixId;std::vector<std::size_t> positions;std::vector<Track> siblings;
                for(std::size_t i=0;i<p.tracks.size();++i)if(p.tracks[i].submixId==parent){positions.push_back(i);siblings.push_back(p.tracks[i]);}
                require(v.index<siblings.size(),Error::invalidPage);const auto it=std::find_if(siblings.begin(),siblings.end(),[&](const auto& t){return t.id==v.track;});
                auto moved=std::move(*it);siblings.erase(it);siblings.insert(siblings.begin()+v.index,std::move(moved));
                for(std::size_t i=0;i<positions.size();++i)p.tracks[positions[i]]=std::move(siblings[i]);
            }
            else if constexpr(std::is_same_v<T,SetMixerLayout>){require(v.layout.height>=180 && v.layout.height<=900,Error::invalidMixerParameter);p.mixerLayout=v.layout;}
            else if constexpr(std::is_same_v<T,SetChannelColour>){require(v.channel!=0 && (v.colour>>24)==255,Error::invalidMixerParameter);track(p,v.channel).colour=v.colour;}
            else if constexpr(std::is_same_v<T,SetAutomationMode>){require(static_cast<unsigned>(v.mode)<=2,Error::invalidMixerParameter);(v.channel?track(p,v.channel).automationMode:p.master.automationMode)=v.mode;}
            else if constexpr(std::is_same_v<T,SetAutomationLane>){auto& c=curve(p,v.channel,v.target);c.enabled=v.enabled;c.visible=v.visible;}
            else if constexpr(std::is_same_v<T,AddAutomationPoint>){pointValue(v.target,v.tick,v.value);auto& c=curve(p,v.channel,v.target);const auto id=add(p,c,v.tick,v.value);if(v.curveType){require(validAutomationShape(*v.curveType,v.curveAmount) && (v.target!=AutomationTarget::mute || *v.curveType==AutomationCurveType::linear),Error::invalidAutomationPoint);for(auto& a:c.points)if(a.id==id){a.curveType=*v.curveType;a.curveAmount=v.curveAmount;}}return {Error::none,id};}
            else if constexpr(std::is_same_v<T,SetAutomationPointCurve>)
            {auto& c=curve(p,v.channel,v.target);require(validAutomationShape(v.type,v.amount) && (v.target!=AutomationTarget::mute || v.type==AutomationCurveType::linear && v.amount==1),Error::invalidAutomationPoint);auto a=std::find_if(c.points.begin(),c.points.end(),[&](const auto& x){return x.id==v.point;});require(a!=c.points.end(),Error::pointNotFound);a->curveType=v.type;a->curveAmount=v.amount;return {Error::none,a->id};}
            else if constexpr(std::is_same_v<T,SetAutomationSegmentCurve>)
            {auto& c=curve(p,v.channel,v.target);require(v.target!=AutomationTarget::mute && validAutomationShape(v.type,v.amount),Error::invalidAutomationPoint);auto a=std::find_if(c.points.begin(),c.points.end(),[&](const auto& x){return x.id==v.first;});require(a!=c.points.end(),Error::pointNotFound);require(std::next(a)!=c.points.end() && std::next(a)->id==v.last,Error::automationConflict);a->curveType=v.type;a->curveAmount=v.amount;return {Error::none,a->id};}
            else if constexpr(std::is_same_v<T,DeleteAutomationRange>)
            {
                require(v.first>=0 && v.last>=v.first && v.last<=maxTimelineTicks,Error::invalidAutomationPoint);
                auto& c=curve(p,v.channel,v.target);std::erase_if(c.points,[&](const auto& a){return a.tick>=v.first && a.tick<=v.last;});
            }
            else if constexpr(std::is_same_v<T,ReplaceAutomationRange>)
            {
                require(v.first>=0 && v.last>=v.first && v.last<=maxTimelineTicks && !v.points.empty(),Error::invalidAutomationPoint);
                require(v.points.size()<=maxAutomationPointsPerCurve,Error::limitExceeded);
                auto& c=curve(p,v.channel,v.target);const auto old=c;
                const auto base=v.channel?(v.target==AutomationTarget::volume?track(p,v.channel).mixer.volume:v.target==AutomationTarget::pan?track(p,v.channel).mixer.pan:double(track(p,v.channel).mixer.mute)):(v.target==AutomationTarget::volume?p.master.volume:p.master.pan);
                std::erase_if(c.points,[&](const auto& a){return a.tick>=v.first && a.tick<=v.last;});
                auto guard=[&](Tick tick){if(std::none_of(c.points.begin(),c.points.end(),[&](const auto& a){return a.tick==tick;}))add(p,c,tick,automationValue(old,v.target,double(tick),base));};
                if(v.first>0)guard(v.first-1);if(v.restoreAfter && v.last<maxTimelineTicks)guard(v.last+1);
                Tick previous=-1;for(const auto& a:v.points)
                {
                    pointValue(v.target,a.tick,a.value);require(a.tick>=v.first && a.tick<=v.last && a.tick>previous,Error::invalidAutomationPoint);
                    const auto id=add(p,c,a.tick,a.value);
                    if(a.curveType){require(validAutomationShape(*a.curveType,a.curveAmount) && (v.target!=AutomationTarget::mute || *a.curveType==AutomationCurveType::linear),Error::invalidAutomationPoint);for(auto& point:c.points)if(point.id==id){point.curveType=*a.curveType;point.curveAmount=a.curveAmount;}}
                    previous=a.tick;
                }
                c.enabled=true;
            }
            else if constexpr(std::is_same_v<T,EditAutomationPoint> || std::is_same_v<T,DeleteAutomationPoint> || std::is_same_v<T,CopyAutomationPoint>)
            {
                auto& c=curve(p,v.channel,v.target);auto it=std::find_if(c.points.begin(),c.points.end(),[&](const auto& a){return a.id==v.point;});require(it!=c.points.end(),Error::pointNotFound);
                if constexpr(std::is_same_v<T,DeleteAutomationPoint>)c.points.erase(it);
                else if constexpr(std::is_same_v<T,CopyAutomationPoint>){pointValue(v.target,v.tick,it->value);const auto source=*it;const auto id=add(p,c,v.tick,source.value);for(auto& a:c.points)if(a.id==id){a.curveType=source.curveType;a.curveAmount=source.curveAmount;}return {Error::none,id};}
                else {pointValue(v.target,v.tick,v.value);require(std::none_of(c.points.begin(),c.points.end(),[&](const auto& a){return a.id!=v.point && a.tick==v.tick;}),Error::automationConflict);it->tick=v.tick;it->value=v.value;std::sort(c.points.begin(),c.points.end(),[](const auto& a,const auto& b){return a.tick<b.tick;});}
            }
            else if constexpr(std::is_same_v<T,AddChannelEffect>)
            {
                auto& list=effects(p,v.channel);require(validName(v.name) && validName(v.identifier),Error::invalidName);require(list.size()<maxMasterEffects,Error::limitExceeded);const auto id=allocate(p);list.push_back({id,v.name,v.identifier,false});return {Error::none,id};
            }
            else
            {
                auto& list=effects(p,v.channel);auto it=std::find_if(list.begin(),list.end(),[&](const auto& a){return a.id==v.effect;});require(it!=list.end(),Error::effectNotFound);
                if constexpr(std::is_same_v<T,DeleteChannelEffect>)list.erase(it);
                else if constexpr(std::is_same_v<T,EditChannelEffect>){require(validName(v.name) && validName(v.identifier),Error::invalidName);it->name=v.name;it->identifier=v.identifier;it->bypassed=v.bypass;for(auto& s:p.plugins)if(s.id==v.effect)s.enabled=!v.bypass;}
                else if constexpr(std::is_same_v<T,MoveChannelEffect>){require(v.index<list.size(),Error::invalidPage);auto moved=*it;list.erase(it);list.insert(list.begin()+static_cast<std::ptrdiff_t>(v.index),std::move(moved));}
            }
            return {};
        },edit);
        return result;
    }
    catch(const Failure& e){return {e.error};}
}
}
