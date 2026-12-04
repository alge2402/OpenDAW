#include <opendaw/control/CommandService.h>
#include <algorithm>
#include <set>
namespace opendaw::control {
using namespace model;
std::vector<ObjectId> CommandService::clipSelection() const
{
    auto out=clipSelection_;const auto& p=*history_.current();std::erase_if(out,[&](auto id){for(const auto& t:p.tracks){for(const auto& c:t.clips)if(c.id==id)return false;for(const auto& c:t.audioClips)if(c.id==id)return false;for(const auto& c:t.instances)if(c.id==id)return false;}return true;});return out;
}
void CommandService::selectClips(std::vector<ObjectId> ids){clipSelection_=std::move(ids);clipSelection_=clipSelection();}
Result CommandService::executeClipClipboard(const ClipClipboard& command)
{
    const auto& p=*history_.current();const auto& tracks=p.tracks;std::vector<ClipCopy> copies;
    if(command.kind==ClipClipboardKind::paste){copies=clipClipboard_;if(copies.empty())return {Error::clipNotFound};}
    else{
        if(command.ids.empty() || command.ids.size()>maxClipEditBatch)return {Error::batchTooLarge};std::set<ObjectId> seen;
        for(auto id:command.ids){if(!seen.insert(id).second)return {Error::clipNotFound};bool found=false;for(std::size_t row=0;row<tracks.size();++row){const auto& t=tracks[row];for(const auto& c:t.clips)if(c.id==id){copies.push_back({t.id,row,c,toTicks(c.position,p.timeSignature).value_or(0)});found=true;}for(const auto& c:t.audioClips)if(c.id==id){copies.push_back({t.id,row,c,toTicks(c.position,p.timeSignature).value_or(0)});found=true;}}if(!found)return {Error::clipNotFound};}
    }
    if(command.kind==ClipClipboardKind::copy){clipClipboard_=std::move(copies);return {Error::none,command.ids.front()};}
    ClipTransaction tx;
    if(command.kind==ClipClipboardKind::cut){for(auto id:command.ids)tx.changes.push_back({ClipChangeKind::remove,id});}
    else{
        Tick first=maxTimelineTicks,last=0;std::size_t firstRow=maxTracks;
        for(const auto& copy:copies)std::visit([&](const auto& c){const auto start=copy.sourceTick;first=std::min(first,start);last=std::max(last,start+c.lengthTicks);firstRow=std::min(firstRow,copy.row);},copy.data);
        const auto anchor=command.kind==ClipClipboardKind::duplicate && command.tick<0?last:command.tick;
        std::size_t targetRow{};if(command.track){const auto at=std::find_if(tracks.begin(),tracks.end(),[&](const auto& t){return t.id==command.track;});if(at==tracks.end())return {Error::trackNotFound};targetRow=std::size_t(at-tracks.begin());}
        for(const auto& copy:copies){ObjectId target=copy.track;if(command.track){const auto row=targetRow+copy.row-firstRow;if(row>=tracks.size())return {Error::trackNotFound};target=tracks[row].id;}const auto source=copy.sourceTick;if(source<0 || anchor<0 || source-first>maxTimelineTicks-anchor)return {Error::invalidPosition};tx.insertions.push_back({copy,target,anchor+source-first});}
    }
    const auto before=nextId_;const auto result=execute(tx);if(!result.ok())return result;
    if(command.kind==ClipClipboardKind::cut){clipClipboard_=std::move(copies);selectClips({});}
    else{std::vector<ObjectId> ids;for(const auto& t:history_.current()->tracks){for(const auto& c:t.clips)if(c.id>=before)ids.push_back(c.id);for(const auto& c:t.audioClips)if(c.id>=before)ids.push_back(c.id);}selectClips(std::move(ids));}
    return result;
}
}
