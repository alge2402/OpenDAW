#include <opendaw/model/PatternPlayback.h>
#include <algorithm>
#include <limits>
#include <unordered_set>
namespace opendaw::model
{
namespace
{
ObjectId mix(ObjectId x) noexcept{x+=0x9e3779b97f4a7c15ull;x=(x^(x>>30))*0xbf58476d1ce4e5b9ull;x=(x^(x>>27))*0x94d049bb133111ebull;return x^(x>>31);}
}
bool validPatternPlaybackBudget(const ProjectState& source) noexcept
{
    std::uint64_t cycles=0,clips=0,notes=0,events=0,bytes=0;
    for(const auto& t:source.tracks){clips+=t.clips.size()+t.audioClips.size();for(const auto& c:t.clips){notes+=c.notes.size();events+=c.events.size();for(const auto& e:c.events)bytes+=e.payload.size();}}
    auto within=[&]{return clips<=maxClips && notes<=maxSongNotes && events<=maxSongMidiEvents && bytes<=maxSongMidiBytes;};
    if(!within())return false;
    for(const auto& t:source.tracks)for(const auto& instance:t.instances)
    {
        const Pattern* a=nullptr;for(const auto& p:source.patterns)if(p.id==instance.patternId)a=&p;
        if(!a || a->lengthTicks<1 || a->lengthTicks>maxTimelineTicks || instance.lengthTicks<1 || instance.lengthTicks>maxTimelineTicks)return false;
        const auto full=instance.lengthTicks/a->lengthTicks,partial=instance.lengthTicks%a->lengthTicks;
        const auto repeats=static_cast<std::uint64_t>(full+(partial?1:0));if(repeats>maxExpandedCycles-cycles)return false;cycles+=repeats;
        for(const auto& lane:a->lanes)
        {
            clips+=repeats;notes+=lane.sequence.notes.size()*static_cast<std::uint64_t>(full);events+=lane.sequence.events.size()*static_cast<std::uint64_t>(full);
            for(const auto& e:lane.sequence.events)bytes+=e.payload.size()*static_cast<std::uint64_t>(full);
            if(partial){for(const auto& n:lane.sequence.notes)if(n.startTick<partial)++notes;for(const auto& e:lane.sequence.events)if(e.tick<partial){++events;bytes+=e.payload.size();}}
            if(!within())return false;
        }
    }
    return true;
}
PatternExpansion expandPatterns(const ProjectState& source)
{
    try
    {
        if(!validProject(source))return {nullptr,"Ungültiges Pattern-Projekt"};
        auto out=std::make_unique<ProjectState>(source);out->patterns.clear();out->groups.clear();out->scenes.clear();for(auto& t:out->tracks)t.instances.clear();
        std::unordered_set<ObjectId> ids;ids.insert(std::numeric_limits<ObjectId>::max());
        for(const auto& f:out->soundFonts)ids.insert(f.id);
        for(const auto& t:out->tracks){ids.insert(t.id);for(const auto& c:t.audioClips)ids.insert(c.id);for(const auto& e:t.effects)ids.insert(e.id);for(const auto& c:t.automation)for(const auto& a:c.points)ids.insert(a.id);}
        forEachSequence(*out,[&](const auto& c){ids.insert(c.id);for(const auto& n:c.notes)ids.insert(n.id);for(const auto& e:c.events)ids.insert(e.id);});
        for(const auto& e:out->master.effects)ids.insert(e.id);for(const auto& c:out->master.automation)for(const auto& p:c.points)ids.insert(p.id);
        for(const auto& s:out->plugins){ids.insert(s.id);for(const auto& a:s.parameters)for(const auto& p:a.automation.points)ids.insert(p.id);}
        auto renderId=[&](ObjectId instance,ObjectId object,Tick cycle){auto result=(mix(instance)^mix(object+0x100000001b3ull)^mix(static_cast<ObjectId>(cycle)))|0x8000000000000000ull;while(result==0 || !ids.insert(result).second)++result;return result;};
        std::size_t cycles=0,notes=noteCount(*out),events=midiEventCount(*out),bytes=midiPayloadBytes(*out),clips=clipCount(*out);
        for(const auto& host:source.tracks)for(const auto& instance:host.instances)
        {
            const Pattern* pattern=nullptr;for(const auto& a:source.patterns)if(a.id==instance.patternId)pattern=&a;
            if(!pattern)return {nullptr,"Pattern-Referenz fehlt"};
            const auto repeats=(instance.lengthTicks+pattern->lengthTicks-1)/pattern->lengthTicks;
            if(static_cast<std::uint64_t>(repeats)>maxExpandedCycles-cycles)return {nullptr,"Pattern-Wiedergabe: mehr als 4096 vorberechnete Zyklen"};cycles+=static_cast<std::size_t>(repeats);
            const auto start=*toTicks(instance.position,source.timeSignature);
            for(Tick cycle=0;cycle<repeats;++cycle)
            {
                const auto offset=cycle*pattern->lengthTicks;const auto length=std::min(pattern->lengthTicks,instance.lengthTicks-offset);
                for(const auto& lane:pattern->lanes)
                {
                    auto target=std::find_if(out->tracks.begin(),out->tracks.end(),[&](const auto& t){return t.id==lane.trackId;});if(target==out->tracks.end())return {nullptr,"Pattern-Soundspur fehlt"};
                    if(++clips>maxClips)return {nullptr,"Pattern-Wiedergabe: Clip-Grenze 4096"};
                    MidiClip c;c.id=renderId(instance.id,lane.sequence.id,cycle);c.name=pattern->name;c.position=fromTicks(start+offset,source.timeSignature);c.lengthTicks=length;
                    for(const auto& n:lane.sequence.notes)if(n.startTick<length)
                    {
                        if(++notes>maxSongNotes)return {nullptr,"Pattern-Wiedergabe: mehr als 65536 expandierte Noten"};
                        auto copy=n;copy.id=renderId(instance.id,n.id,cycle);copy.lengthTicks=std::min(n.lengthTicks,length-n.startTick);if(copy.startTick+copy.lengthTicks==length)copy.offOrder=0;c.notes.push_back(copy);
                    }
                    for(const auto& e:lane.sequence.events)if(e.tick<length)
                    {
                        if(++events>maxSongMidiEvents || e.payload.size()>maxSongMidiBytes-bytes)return {nullptr,"Pattern-Wiedergabe: MIDI-/Payload-Grenze"};bytes+=e.payload.size();auto copy=e;copy.id=renderId(instance.id,e.id,cycle);c.events.push_back(std::move(copy));
                    }
                    target->clips.push_back(std::move(c));
                }
            }
        }
        // Ephemeral graph IDs use a deterministic namespace, never saved to the song.
        out->nextId=std::numeric_limits<ObjectId>::max();
        if(!validProject(*out))return {nullptr,"Expandierter Pattern-Graph ist ungültig"};return {std::move(out),{}};
    }
    catch(const std::bad_alloc&){return {nullptr,"Nicht genug Speicher für Pattern-Graph"};}
}
}
