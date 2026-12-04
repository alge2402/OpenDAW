#include "MidiEventCommands.h"
#include <algorithm>
#include <limits>
#include <unordered_set>
#include <unordered_map>
#include <tuple>
namespace opendaw::control
{
namespace
{
template<class T> Result applyEvents(model::ProjectState& p,const T& value)
{
            auto* clip=model::findSequence(p,value.clipId);
            if(!clip)return {Error::clipNotFound};
            const auto count=[&]{if constexpr(std::is_same_v<T,DeleteMidiEvents>)return value.ids.size();else return value.events.size();}();
            if(count>model::maxMidiBatch)return {Error::batchTooLarge};
            std::unordered_set<model::ObjectId> seen;std::size_t bytes=0;model::ObjectId first=0;
            if constexpr(std::is_same_v<T,CreateMidiEvents>)
            {
                if(count>model::maxMidiEventsPerClip-clip->events.size() || count>model::maxSongMidiEvents-model::midiEventCount(p))return {Error::limitExceeded};
                if(count>std::numeric_limits<model::ObjectId>::max()-p.nextId)return {Error::idExhausted};
                for(const auto& data:value.events){if(!model::validMidiEvent(data,model::midiContentTicks(*clip)))return {Error::invalidMidiEvent};bytes+=data.payload.size();}
                if(bytes>model::maxMidiBatchBytes)return {Error::batchTooLarge};
                for(const auto& data:value.events){model::MidiEvent e;static_cast<model::MidiEventData&>(e)=data;e.id=p.nextId++;if(!first)first=e.id;clip->events.push_back(std::move(e));}
            }
            else if constexpr(std::is_same_v<T,UpdateMidiEvents>)
            {
                for(const auto& event:value.events)
                {
                    if(!seen.insert(event.id).second)return {Error::duplicateMidiEventId};
                    if(!model::validMidiEvent(event,model::midiContentTicks(*clip)))return {Error::invalidMidiEvent};bytes+=event.payload.size();if(bytes>model::maxMidiBatchBytes)return {Error::batchTooLarge};
                    const auto found=std::find_if(clip->events.begin(),clip->events.end(),[&](const auto& e){return e.id==event.id;});
                    if(found==clip->events.end())return {Error::midiEventNotFound};*found=event;
                }
                if(bytes>model::maxMidiBatchBytes)return {Error::batchTooLarge};
            }
            else
            {
                for(auto id:value.ids){if(!seen.insert(id).second)return {Error::duplicateMidiEventId};if(std::none_of(clip->events.begin(),clip->events.end(),[&](const auto& e){return e.id==id;}))return {Error::midiEventNotFound};}
                std::erase_if(clip->events,[&](const auto& e){return seen.contains(e.id);});
            }
            std::size_t clipBytes=0;for(const auto& e:clip->events)clipBytes+=e.payload.size();
            if(clipBytes>model::maxClipMidiBytes || model::midiPayloadBytes(p)>model::maxSongMidiBytes)return {Error::limitExceeded};
            std::sort(clip->events.begin(),clip->events.end(),[](const auto& a,const auto& b){return std::tie(a.tick,a.order,a.id)<std::tie(b.tick,b.order,b.id);});
            return {Error::none,first};
}
}
Result applyMidiEventCommand(model::ProjectState& p,const Command& command)
{
    if(const auto* map=std::get_if<SetTempoMap>(&command))
    {if(map->points.size()>model::maxMapPoints)return {Error::limitExceeded};p.tempoMap=map->points;if(!model::validMaps(p))return {Error::invalidTempoMap};return {model::updateAudioLengths(p)?Error::none:Error::invalidLength};}
    if(const auto* map=std::get_if<SetMeterMap>(&command))
    {if(map->points.size()>model::maxMapPoints)return {Error::limitExceeded};p.meterMap=map->points;return {model::validMaps(p)?Error::none:Error::invalidTempoMap};}
    if(const auto* v=std::get_if<CreateMidiEvents>(&command))return applyEvents(p,*v);
    if(const auto* v=std::get_if<UpdateMidiEvents>(&command))return applyEvents(p,*v);
    if(const auto* v=std::get_if<DeleteMidiEvents>(&command))return applyEvents(p,*v);
    return {};
}

Result mergeMidiImport(model::ProjectState& p,model::ProjectState imported,const ImportMidiFile& command,midi::FileReport& report)
{
    if(command.offset<0 || command.offset>model::maxTimelineTicks)return {Error::invalidPosition};
    const auto highWater=p.nextId;
    if(command.replaceSong){p=model::ProjectState{};p.nextId=highWater;p.name=imported.name;p.tempoBpm=imported.tempoBpm;p.timeSignature=imported.timeSignature;}
    if(p.tracks.size()+imported.tracks.size()>model::maxTracks)return {Error::limitExceeded};
    auto allocate=[&]()->model::ObjectId{if(p.nextId==std::numeric_limits<model::ObjectId>::max())return 0;return p.nextId++;};
    std::unordered_map<model::ObjectId,model::ObjectId> importedIds;
    for(auto& t:imported.tracks)
    {
        const auto oldId=t.id;t.id=allocate();if(!t.id)return {Error::idExhausted};
        importedIds.emplace(oldId,t.id);
        for(auto& c:t.clips)
        {
            const auto start=*model::toTicks(c.position,imported.timeSignature);
            if(start>model::maxTimelineTicks-command.offset || c.lengthTicks>model::maxTimelineTicks-start-command.offset)return {Error::invalidLength};
            c.position=model::fromTicks(start+command.offset,p.timeSignature);c.id=allocate();if(!c.id)return {Error::idExhausted};
            for(auto& n:c.notes){n.id=allocate();if(!n.id)return {Error::idExhausted};}
            for(auto& e:c.events){e.id=allocate();if(!e.id)return {Error::idExhausted};}
        }
        p.tracks.push_back(std::move(t));
    }
    if(command.importMaps)
    {
        if(!command.replaceSong && report.warnings.size()<32)report.warnings.push_back("Importierte Tempo-/Taktart-Maps werden hinzugefügt; an gleichen Ticks haben Importwerte Vorrang (gesamter Import ist Undo-fähig)");
        if(imported.tempoMap.empty() || imported.tempoMap.front().tick!=0)imported.tempoMap.insert(imported.tempoMap.begin(),{0,500000});
        if(imported.meterMap.empty() || imported.meterMap.front().tick!=0)imported.meterMap.insert(imported.meterMap.begin(),{0,{4,4},24,8});
        auto merge=[&](auto& destination,auto& source)
        {
            for(auto v:source)
            {
                if(v.tick>model::maxTimelineTicks-command.offset)return false;v.tick+=command.offset;
                auto found=std::lower_bound(destination.begin(),destination.end(),v.tick,[](const auto& a,auto tick){return a.tick<tick;});
                if(found!=destination.end() && found->tick==v.tick){*found=v;++report.mapConflicts;}else destination.insert(found,v);
                if(destination.size()>model::maxMapPoints)return false;
            }
            return true;
        };
        if(!merge(p.tempoMap,imported.tempoMap) || !merge(p.meterMap,imported.meterMap))return {Error::limitExceeded};
    }
    else if(report.warnings.size()<32)report.warnings.push_back("Tempo-/Taktart-Map auf ausdrücklichen Importparameter nicht übernommen");
    if(p.midiImports.size()+imported.midiImports.size()>model::maxMidiImports)return {Error::limitExceeded};
    for(auto& info:imported.midiImports){for(auto& id:info.tracks)id=importedIds.at(id);info.offset=command.offset;info.mapsImported=command.importMaps;p.midiImports.push_back(std::move(info));}
    if(model::clipCount(p)>model::maxClips || model::noteCount(p)>model::maxSongNotes || model::midiEventCount(p)>model::maxSongMidiEvents || model::midiPayloadBytes(p)>model::maxSongMidiBytes)return {Error::limitExceeded};
    if(!model::updateAudioLengths(p))return {Error::invalidLength};
    return {model::validProject(p)?Error::none:Error::invalidProject};
}
}
