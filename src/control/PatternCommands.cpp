#include "PatternCommands.h"
#include <algorithm>
#include <limits>
#include <set>
#include <tuple>
#include <stdexcept>
namespace opendaw::control
{
using namespace model;
namespace
{
struct Failure {Error error;};
void require(bool test,Error error){if(!test)throw Failure{error};}
ObjectId id(ProjectState& p){require(p.nextId<std::numeric_limits<ObjectId>::max(),Error::idExhausted);return p.nextId++;}
Pattern& pattern(ProjectState& p,ObjectId key){for(auto& a:p.patterns)if(a.id==key)return a;throw Failure{Error::patternNotFound};}
Group& group(ProjectState& p,ObjectId key){for(auto& g:p.groups)if(g.id==key)return g;throw Failure{Error::groupNotFound};}
Track& track(ProjectState& p,ObjectId key){for(auto& t:p.tracks)if(t.id==key){require(t.kind==TrackKind::midi,Error::midiTrackRequired);return t;}throw Failure{Error::trackNotFound};}
std::pair<Track*,std::size_t> instance(ProjectState& p,ObjectId key){for(auto& t:p.tracks)for(std::size_t i=0;i<t.instances.size();++i)if(t.instances[i].id==key)return {&t,i};throw Failure{Error::instanceNotFound};}
PatternLane& lane(Pattern& p,ObjectId key){for(auto& l:p.lanes)if(l.trackId==key)return l;throw Failure{Error::trackNotFound};}
Pattern clone(ProjectState& p,const Pattern& original)
{
    std::size_t notes=0,events=0,bytes=0;
    for(const auto& l:original.lanes){notes+=l.sequence.notes.size();events+=l.sequence.events.size();for(const auto& e:l.sequence.events)bytes+=e.payload.size();}
    require(notes<=maxSongNotes-noteCount(p) && events<=maxSongMidiEvents-midiEventCount(p) && bytes<=maxSongMidiBytes-midiPayloadBytes(p) && original.lanes.size()<=maxClips-clipCount(p),Error::limitExceeded);
    auto result=original;result.id=id(p);
    for(auto& l:result.lanes){l.sequence.id=id(p);for(auto& n:l.sequence.notes)n.id=id(p);for(auto& e:l.sequence.events)e.id=id(p);}return result;
}
// Keep step editing outside the generic visitor: MSVC 19.51 otherwise
// raises C1001 while instantiating its nested lambdas. Same validation/edit order.
Result applySteps(ProjectState& p,const SetPatternSteps& v)
{
    require(v.steps.size()<=maxMidiBatch,Error::batchTooLarge);auto& a=pattern(p,v.patternId);auto& c=lane(a,v.trackId).sequence;
    std::set<std::tuple<std::uint32_t,int,int>> seen;
    for(const auto& step:v.steps)
    {
        require(seen.emplace(step.index,step.pitch,step.channel).second,Error::duplicateStep);
        const auto tick=static_cast<Tick>(step.index)*a.stepTicks;
        require(tick<a.lengthTicks && step.pitch>=0 && step.pitch<=127 && step.channel>=1 && step.channel<=16 && step.velocity>=1 && step.velocity<=127,Error::invalidNote);
        auto match=[&](const MidiNote& n){return n.startTick==tick && n.pitch==step.pitch && n.channel==step.channel;};
        auto found=std::find_if(c.notes.begin(),c.notes.end(),match);
        if(!step.enabled)std::erase_if(c.notes,match);
        else if(found!=c.notes.end())found->velocity=step.velocity;
        else {require(c.notes.size()<maxNotesPerClip,Error::limitExceeded);c.notes.push_back({{step.pitch,tick,std::min(a.stepTicks,a.lengthTicks-tick),step.velocity,step.channel},id(p)});}
    }
    std::sort(c.notes.begin(),c.notes.end(),[](const MidiNote& x,const MidiNote& y){return std::tie(x.startTick,x.pitch,x.id)<std::tie(y.startTick,y.pitch,y.id);});return {};
}
Result applyEdit(ProjectState& p,const PatternEdit& edit)
{
    return std::visit([&](const auto& v)->Result
    {
        using T=std::decay_t<decltype(v)>;
        if constexpr(std::is_same_v<T,CreatePatternSound>)
        {
            require(validName(v.name),Error::invalidName);require(v.pitch>=0 && v.pitch<=127 && v.channel>=1 && v.channel<=16,Error::invalidNote);require(p.tracks.size()<maxTracks,Error::limitExceeded);
            Group* g=v.groupId?&group(p,v.groupId):nullptr;Pattern* a=v.patternId?&pattern(p,v.patternId):nullptr;
            if(g)require(g->slots.size()<maxSoundSlots,Error::limitExceeded);
            if(a){require(a->lanes.size()<maxPatternLanes,Error::limitExceeded);require(a->groupId==v.groupId,Error::invalidPattern);}
            const auto key=id(p);p.tracks.push_back({key,TrackKind::midi,v.name,{}});
            if(g)g->slots.push_back({id(p),key,v.name,v.pitch,v.channel});
            if(a){MidiClip c;c.id=id(p);c.name=v.name;c.lengthTicks=a->lengthTicks;a->lanes.push_back({key,std::move(c),v.pitch,v.channel});}return {Error::none,key};
        }
        else if constexpr(std::is_same_v<T,CreatePattern>)
        {
            require(validName(v.name),Error::invalidName);require(v.lengthTicks>0 && v.lengthTicks<=maxTimelineTicks,Error::invalidLength);
            require(p.patterns.size()<maxPatterns,Error::limitExceeded);if(v.groupId)(void)group(p,v.groupId);
            Pattern a;a.id=id(p);a.name=v.name;a.lengthTicks=v.lengthTicks;a.groupId=v.groupId;
            if(v.groupId)for(const auto& s:group(p,v.groupId).slots){MidiClip c;c.id=id(p);c.name=s.name;c.lengthTicks=a.lengthTicks;a.lanes.push_back({s.trackId,std::move(c),s.pitch,s.channel});}
            const auto key=a.id;p.patterns.push_back(std::move(a));return {Error::none,key};
        }
        else if constexpr(std::is_same_v<T,RenamePattern>) {require(validName(v.name),Error::invalidName);pattern(p,v.patternId).name=v.name;return {Error::none,v.patternId};}
        else if constexpr(std::is_same_v<T,DeletePattern>)
        {
            (void)pattern(p,v.patternId);for(auto& s:p.scenes){require(v.deleteInstances || std::none_of(s.slots.begin(),s.slots.end(),[&](const auto& c){return c.patternId==v.patternId;}),Error::patternInUse);if(v.deleteInstances)std::erase_if(s.slots,[&](const auto& c){return c.patternId==v.patternId;});}for(auto& t:p.tracks){require(v.deleteInstances || std::none_of(t.instances.begin(),t.instances.end(),[&](const auto& i){return i.patternId==v.patternId;}),Error::patternInUse);if(v.deleteInstances)std::erase_if(t.instances,[&](const auto& i){return i.patternId==v.patternId;});}
            std::erase_if(p.patterns,[&](const auto& a){return a.id==v.patternId;});return {};
        }
        else if constexpr(std::is_same_v<T,CopyPattern>)
        {require(validName(v.name),Error::invalidName);require(p.patterns.size()<maxPatterns,Error::limitExceeded);auto copy=clone(p,pattern(p,v.patternId));copy.name=v.name;const auto key=copy.id;p.patterns.push_back(std::move(copy));return {Error::none,key};}
        else if constexpr(std::is_same_v<T,ConfigurePattern>)
        {
            require(v.lengthTicks>0 && v.lengthTicks<=maxTimelineTicks && validStepTicks(v.stepTicks),Error::invalidPattern);auto& a=pattern(p,v.patternId);
            for(auto& l:a.lanes){for(const auto& n:l.sequence.notes)require(validMidiNote(n,v.lengthTicks),Error::invalidLength);for(const auto& e:l.sequence.events)require(validMidiEvent(e,v.lengthTicks),Error::invalidLength);l.sequence.lengthTicks=v.lengthTicks;if(l.sequence.endOfTrackTick && *l.sequence.endOfTrackTick>v.lengthTicks)l.sequence.endOfTrackTick=v.lengthTicks;}
            a.lengthTicks=v.lengthTicks;a.stepTicks=v.stepTicks;return {Error::none,a.id};
        }
        else if constexpr(std::is_same_v<T,AddPatternLane>)
        {
            auto& a=pattern(p,v.patternId);auto& t=track(p,v.trackId);for(const auto& l:a.lanes)if(l.trackId==v.trackId)return {Error::none,l.sequence.id};require(a.lanes.size()<maxPatternLanes,Error::limitExceeded);
            if(a.groupId){const auto& g=group(p,a.groupId);require(std::any_of(g.slots.begin(),g.slots.end(),[&](const auto& s){return s.trackId==v.trackId;}),Error::slotNotFound);}
            MidiClip c;c.id=id(p);c.name=t.name;c.lengthTicks=a.lengthTicks;const auto key=c.id;int pitch=60,channel=1;if(a.groupId)for(const auto& s:group(p,a.groupId).slots)if(s.trackId==v.trackId){pitch=s.pitch;channel=s.channel;}a.lanes.push_back({v.trackId,std::move(c),pitch,channel});return {Error::none,key};
        }
        else if constexpr(std::is_same_v<T,SetPatternLaneSound>) {require(v.pitch>=0 && v.pitch<=127 && v.channel>=1 && v.channel<=16,Error::invalidNote);auto& l=lane(pattern(p,v.patternId),v.trackId);l.stepPitch=v.pitch;l.stepChannel=v.channel;return {};}
        else if constexpr(std::is_same_v<T,RemovePatternLane>) {auto& a=pattern(p,v.patternId);(void)lane(a,v.trackId);for(const auto& s:p.scenes)require(std::none_of(s.slots.begin(),s.slots.end(),[&](const auto& c){return c.patternId==v.patternId && c.trackId==v.trackId;}),Error::patternInUse);std::erase_if(a.lanes,[&](const auto& l){return l.trackId==v.trackId;});return {};}
        else if constexpr(std::is_same_v<T,PlacePattern>)
        {
            const auto& a=pattern(p,v.patternId);auto& t=track(p,v.trackId);const auto length=v.lengthTicks?v.lengthTicks:a.lengthTicks;require(validClipRange(v.position,length,p.timeSignature),Error::invalidLength);require(instanceCount(p)<maxPatternInstances,Error::limitExceeded);
            const auto key=id(p);t.instances.push_back({key,a.id,v.position,length});return {Error::none,key};
        }
        else if constexpr(std::is_same_v<T,MovePatternInstance> || std::is_same_v<T,CopyPatternInstance>)
        {
            auto [source,index]=instance(p,v.instanceId);auto value=source->instances[index];auto& target=track(p,v.targetTrackId);require(validClipRange(v.position,value.lengthTicks,p.timeSignature),Error::invalidPosition);value.position=v.position;
            if constexpr(std::is_same_v<T,CopyPatternInstance>)
            {
                require(instanceCount(p)<maxPatternInstances,Error::limitExceeded);value.id=id(p);
                if(v.independent){require(p.patterns.size()<maxPatterns,Error::limitExceeded);auto a=clone(p,pattern(p,value.patternId));value.patternId=a.id;p.patterns.push_back(std::move(a));}
            }
            else source->instances.erase(source->instances.begin()+static_cast<std::ptrdiff_t>(index));
            target.instances.push_back(value);return {Error::none,value.id};
        }
        else if constexpr(std::is_same_v<T,ResizePatternInstance>) {auto [t,i]=instance(p,v.instanceId);auto& value=t->instances[i];require(validClipRange(value.position,v.lengthTicks,p.timeSignature),Error::invalidLength);value.lengthTicks=v.lengthTicks;return {Error::none,value.id};}
        else if constexpr(std::is_same_v<T,MakePatternIndependent>)
        {auto [t,i]=instance(p,v.instanceId);require(p.patterns.size()<maxPatterns,Error::limitExceeded);auto a=clone(p,pattern(p,t->instances[i].patternId));t->instances[i].patternId=a.id;const auto key=a.id;p.patterns.push_back(std::move(a));return {Error::none,key};}
        else if constexpr(std::is_same_v<T,LinkPatternInstance>) {auto [t,i]=instance(p,v.instanceId);t->instances[i].patternId=pattern(p,v.patternId).id;return {Error::none,v.instanceId};}
        else if constexpr(std::is_same_v<T,DeletePatternInstance>) {auto [t,i]=instance(p,v.instanceId);t->instances.erase(t->instances.begin()+static_cast<std::ptrdiff_t>(i));return {};}
        else if constexpr(std::is_same_v<T,SetPatternSteps>)return applySteps(p,v);
        else if constexpr(std::is_same_v<T,CreateGroup>) {require(validName(v.name),Error::invalidName);require(p.groups.size()<maxGroups,Error::limitExceeded);const auto key=id(p);p.groups.push_back({key,v.name,{}});return {Error::none,key};}
        else if constexpr(std::is_same_v<T,RenameGroup>) {require(validName(v.name),Error::invalidName);group(p,v.groupId).name=v.name;return {Error::none,v.groupId};}
        else if constexpr(std::is_same_v<T,DeleteGroup>) {(void)group(p,v.groupId);for(auto& a:p.patterns)if(a.groupId==v.groupId)a.groupId=0;std::erase_if(p.groups,[&](const auto& g){return g.id==v.groupId;});return {};}
        else if constexpr(std::is_same_v<T,AddSoundSlot>)
        {
            auto& g=group(p,v.groupId);(void)track(p,v.trackId);require(validName(v.name),Error::invalidName);require(g.slots.size()<maxSoundSlots,Error::limitExceeded);require(v.pitch>=0 && v.pitch<=127 && v.channel>=1 && v.channel<=16,Error::invalidNote);require(std::none_of(g.slots.begin(),g.slots.end(),[&](const auto& s){return s.trackId==v.trackId;}),Error::invalidPattern);
            const auto key=id(p);g.slots.push_back({key,v.trackId,v.name,v.pitch,v.channel});return {Error::none,key};
        }
        else if constexpr(std::is_same_v<T,EditSoundSlot> || std::is_same_v<T,DeleteSoundSlot>)
        {
            auto& g=group(p,v.groupId);auto found=std::find_if(g.slots.begin(),g.slots.end(),[&](const auto& s){return s.id==v.slotId;});require(found!=g.slots.end(),Error::slotNotFound);
            if constexpr(std::is_same_v<T,EditSoundSlot>){require(validName(v.name),Error::invalidName);require(v.pitch>=0 && v.pitch<=127 && v.channel>=1 && v.channel<=16,Error::invalidNote);found->name=v.name;found->pitch=v.pitch;found->channel=v.channel;for(auto& a:p.patterns)if(a.groupId==g.id)for(auto& l:a.lanes)if(l.trackId==found->trackId){l.stepPitch=v.pitch;l.stepChannel=v.channel;}}
            else {const auto route=found->trackId;for(const auto& a:p.patterns)if(a.groupId==g.id)require(std::none_of(a.lanes.begin(),a.lanes.end(),[&](const auto& l){return l.trackId==route;}),Error::patternInUse);g.slots.erase(found);}return {};
        }
        return {};
    },edit);
}
}
Result applyPatternTransaction(ProjectState& p,const PatternTransaction& transaction)
{
    if(transaction.edits.size()>64)return {Error::batchTooLarge};
    std::size_t steps=0;for(const auto& edit:transaction.edits)if(const auto* s=std::get_if<SetPatternSteps>(&edit))steps+=s->steps.size();if(steps>maxMidiBatch)return {Error::batchTooLarge};
    try {Result last;for(const auto& edit:transaction.edits){last=applyEdit(p,edit);if(!last.ok())return last;if(clipCount(p)>maxClips || noteCount(p)>maxSongNotes || midiEventCount(p)>maxSongMidiEvents || midiPayloadBytes(p)>maxSongMidiBytes)return {Error::limitExceeded};}if(clipCount(p)>maxClips || noteCount(p)>maxSongNotes || midiEventCount(p)>maxSongMidiEvents || midiPayloadBytes(p)>maxSongMidiBytes)return {Error::limitExceeded};if(!validPatternPlaybackBudget(p))return {Error::limitExceeded};return {validProject(p)?Error::none:Error::invalidProject,last.id};}
    catch(const Failure& e){return {e.error};}
}
void removeTrackPatternReferences(ProjectState& p,ObjectId key)
{
    for(auto& s:p.scenes)std::erase_if(s.slots,[&](const auto& c){return c.trackId==key;});
    for(auto& a:p.patterns)std::erase_if(a.lanes,[&](const auto& l){return l.trackId==key;});
    for(auto& g:p.groups)std::erase_if(g.slots,[&](const auto& s){return s.trackId==key;});
}
}
