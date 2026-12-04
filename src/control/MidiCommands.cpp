#include "MidiCommands.h"
#include <algorithm>
#include <limits>
#include <unordered_set>
#include <unordered_map>
#include <type_traits>
#include <tuple>

namespace opendaw::control
{
Result applyMidiCommand(model::ProjectState& project,const Command& command)
{
    return std::visit([&](const auto& value)->Result
    {
        using T=std::decay_t<decltype(value)>;
        if constexpr(std::is_same_v<T,CreateNotes> || std::is_same_v<T,UpdateNotes> || std::is_same_v<T,DeleteNotes>
                     || std::is_same_v<T,TransformNotes> || std::is_same_v<T,QuantizeNotes>)
        {
            auto* clip=model::findSequence(project,value.clipId);
            if(!clip)return {Error::clipNotFound};
            const auto count=[&]{if constexpr(std::is_same_v<T,CreateNotes> || std::is_same_v<T,UpdateNotes>)return value.notes.size();else return value.noteIds.size();}();
            if(count>CommandService::maxNoteBatchSize)return {Error::batchTooLarge};
            if constexpr(std::is_same_v<T,QuantizeNotes>)
                if(value.gridTicks<1 || value.gridTicks>model::maxTimelineTicks)return {Error::invalidQuantization};
            if(count==0)return {};
            if constexpr(std::is_same_v<T,CreateNotes>)
            {
                if(count>model::maxNotesPerClip-clip->notes.size() || count>model::maxSongNotes-model::noteCount(project))return {Error::limitExceeded};
                if(count>std::numeric_limits<model::ObjectId>::max()-project.nextId)return {Error::idExhausted};
                for(const auto& note:value.notes)if(!model::validNote(note,model::midiContentTicks(*clip)))return {Error::invalidNote};
                const auto first=count ? project.nextId : 0;
                for(const auto& data:value.notes)clip->notes.push_back({data,project.nextId++});
                std::sort(clip->notes.begin(),clip->notes.end(),[](const auto& a,const auto& b){return std::tie(a.startTick,a.pitch,a.id)<std::tie(b.startTick,b.pitch,b.id);});
                return {Error::none,first}; // New IDs are contiguous in request order, before sorting.
            }
            else
            {
                std::unordered_set<model::ObjectId> ids;
                ids.reserve(count);
                std::unordered_map<model::ObjectId,std::size_t> existing;
                existing.reserve(clip->notes.size());
                for(std::size_t i=0;i<clip->notes.size();++i)existing.emplace(clip->notes[i].id,i);
                std::vector<std::size_t> indexes;
                indexes.reserve(count);
                for(std::size_t i=0;i<count;++i)
                {
                    const auto id=[&]{if constexpr(std::is_same_v<T,UpdateNotes>)return value.notes[i].id;else return value.noteIds[i];}();
                    if(!ids.insert(id).second)return {Error::duplicateNoteId};
                    const auto found=existing.find(id);
                    if(found==existing.end())return {Error::noteNotFound};
                    indexes.push_back(found->second);
                }
                if constexpr(std::is_same_v<T,UpdateNotes>)
                {
                    for(const auto& note:value.notes)if(!model::validMidiNote(note,model::midiContentTicks(*clip)))return {Error::invalidNote};
                    for(std::size_t i=0;i<count;++i)clip->notes[indexes[i]]=value.notes[i];
                }
                else if constexpr(std::is_same_v<T,DeleteNotes>)
                    std::erase_if(clip->notes,[&](const auto& note){return ids.contains(note.id);});
                else if constexpr(std::is_same_v<T,TransformNotes>)
                {
                    for(auto i:indexes)
                    {
                        const auto& note=clip->notes[i];
                        if(value.tickDelta < -note.startTick || value.tickDelta > model::midiContentTicks(*clip)-note.startTick-note.lengthTicks
                            || value.pitchDelta < -note.pitch || value.pitchDelta > 127-note.pitch)return {Error::invalidNote};
                    }
                    for(auto i:indexes){clip->notes[i].startTick+=value.tickDelta;clip->notes[i].pitch+=value.pitchDelta;}
                }
                else if constexpr(std::is_same_v<T,QuantizeNotes>)
                {
                    for(auto i:indexes)clip->notes[i].startTick=*model::quantizedStart(clip->notes[i].startTick,clip->notes[i].lengthTicks,model::midiContentTicks(*clip),value.gridTicks);
                }
                std::sort(clip->notes.begin(),clip->notes.end(),[](const auto& a,const auto& b){return std::tie(a.startTick,a.pitch,a.id)<std::tie(b.startTick,b.pitch,b.id);});
                return {Error::none,value.clipId};
            }
        }
        return {Error::internalFailure};
    },command);
}
}
