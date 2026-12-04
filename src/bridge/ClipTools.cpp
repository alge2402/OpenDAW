#include <opendaw/bridge/Bridge.h>
#include "McpPermissions.h"
namespace opendaw::bridge {
Json Bridge::dispatchClips(const Request& r)
{
    using namespace control;using namespace model;const auto& a=r.arguments;const auto rev=commands_.snapshot().revision;
    auto uid=[](const Json& v){std::uint64_t n{};unsignedId(v,n);return n;};
    if(a.hasProperty("revision") && uid(a["revision"])!=rev)return failure("stale_revision","Project changed");
    auto info=[&](ObjectId wanted){Json out;
        for(std::size_t at=0;;){auto tracks=commands_.tracks(at,128,rev);for(const auto& t:tracks.items){
            for(std::size_t pos=0;;){auto clips=commands_.clips(t.id,pos,128,rev);for(const auto& c:clips.items)if(c.id==wanted)out=object({{"clip_id",id(c.id)},{"track_id",id(t.id)},{"kind","midi"},{"note_tick_domain","source_local"},{"start_tick",double(commands_.musicalTick(c.position).value_or(0))},{"length_ticks",double(c.lengthTicks)},{"source_offset_ticks",double(c.sourceOffsetTicks)},{"content_length_ticks",double(c.contentLengthTicks)}});if(!clips.nextOffset)break;pos=*clips.nextOffset;}
            for(std::size_t pos=0;;){auto clips=commands_.audioClips(t.id,pos,128,rev);for(const auto& c:clips.items)if(c.id==wanted)out=object({{"clip_id",id(c.id)},{"track_id",id(t.id)},{"kind","audio"},{"start_tick",double(commands_.musicalTick(c.position).value_or(0))},{"length_ticks",double(c.lengthTicks)},{"source_offset_frames",double(c.sourceOffsetFrames)},{"length_frames",double(audioClipFrames(c))},{"source_frames",double(c.sourceFrames)},{"sample_rate",int(c.sourceSampleRate)},{"gain",c.gain},{"enabled",c.enabled}});if(!clips.nextOffset)break;pos=*clips.nextOffset;}
        }if(!tracks.nextOffset)break;at=*tracks.nextOffset;}return out;};
    if(r.name=="get_clip_editing_info"){auto value=info(uid(a["clip_id"]));return value.isObject()?object({{"ok",true},{"data",value}}):failure("not_found","Regular clip not found");}
    if(r.name=="list_selected_clips"){
        auto selected=commands_.clipSelection();const auto offset=a.hasProperty("offset")?int(a["offset"]):0,limit=a.hasProperty("limit")?int(a["limit"]):64;if(std::size_t(offset)>selected.size())return failure("invalid_page","Offset out of range");auto rows=array();std::size_t end=std::min(selected.size(),std::size_t(offset+limit));for(auto i=std::size_t(offset);i<end;++i){auto row=info(selected[i]);if(row.isObject())rows.append(row);}return object({{"ok",true},{"data",object({{"items",rows},{"revision",id(rev)},{"next_offset",end<selected.size()?Json(int(end)):Json()}})}});
    }
    if(r.name=="copy_clips" || r.name=="cut_clips" || r.name=="paste_clips" || r.name=="duplicate_clips"){
        if(r.name=="paste_clips" && a.hasProperty("track_id") && !uid(a["track_id"]))return failure("invalid_arguments","Master is not a clip target track");
        ClipClipboard command;command.kind=r.name=="copy_clips"?ClipClipboardKind::copy:r.name=="cut_clips"?ClipClipboardKind::cut:r.name=="paste_clips"?ClipClipboardKind::paste:ClipClipboardKind::duplicate;
        if(auto* ids=a["clip_ids"].getArray())for(const auto& v:*ids)command.ids.push_back(uid(v));if(a.hasProperty("start_tick"))command.tick=Tick(double(a["start_tick"]));command.track=uid(a["track_id"]);auto response=execute(command,r);if(bool(response["ok"]))response["data"].getDynamicObject()->setProperty("clipboard_clips",int(commands_.clipClipboardSize()));return response;
    }
    ClipTransaction tx;juce::String reason;
    auto record=[&](const Json& v,const juce::String& action,const juce::String& requiredKind){
        const auto metadata=info(uid(v["clip_id"]));if(!metadata.isObject()){reason="Regular clip not found";return;}
        if(requiredKind.isNotEmpty() && metadata["kind"].toString()!=requiredKind){reason="Clip type does not match tool";return;}
        ClipChange c;c.id=uid(v["clip_id"]);c.track=v.hasProperty("track_id")?uid(v["track_id"]):uid(metadata["track_id"]);c.tick=v.hasProperty("start_tick")?Tick(double(v["start_tick"])):Tick(double(metadata["start_tick"]));
        c.kind=action=="move"?ClipChangeKind::move:action=="resize"?ClipChangeKind::resize:ClipChangeKind::remove;
        if(action!="move" && action!="resize" && action!="delete"){reason="action must be move, resize or delete";return;}
        if(action=="delete" && !policy_.allowDestructive && !(policy_.sessionGate && policy_.writeMode==2 && mcpPermissions_->profileAutomatic(r,*tool(r.name)))){reason="Delete requires Destructive permission";return;}
        if(action=="delete" && (v.hasProperty("track_id") || v.hasProperty("start_tick"))){reason="Delete accepts only clip_id and action";return;}
        if(action=="move" && (!v.hasProperty("track_id") || !v.hasProperty("start_tick"))){reason="Move needs track_id and start_tick";return;}
        if(action!="resize" && (v.hasProperty("length_ticks") || v.hasProperty("source_offset_ticks") || v.hasProperty("source_offset_frames") || v.hasProperty("length_frames"))){reason="Trim fields require resize";return;}
        if(action=="resize" && v.hasProperty("track_id") && c.track!=uid(metadata["track_id"])){reason="Resize cannot move between tracks";return;}
        if(v.hasProperty("length_ticks"))c.length=Tick(double(v["length_ticks"]));if(v.hasProperty("source_offset_ticks"))c.sourceOffset=Tick(double(v["source_offset_ticks"]));if(v.hasProperty("source_offset_frames"))c.offsetFrames=std::uint64_t(double(v["source_offset_frames"]));if(v.hasProperty("length_frames"))c.frames=std::uint64_t(double(v["length_frames"]));
        if(c.frames && c.length!=-1){reason="Choose length_frames or length_ticks";return;}tx.changes.push_back(c);
    };
    if(r.name=="edit_clips"){for(const auto& item:*a["edits"].getArray())record(item,item["action"].toString(),{});}
    else record(a,r.name.startsWith("move_")?"move":r.name.startsWith("resize_")?"resize":"delete",r.name.contains("midi")?"midi":"audio");
    if(reason.isNotEmpty())return failure(reason.contains("permission")?"permission_denied":"invalid_arguments",reason);
    return execute(tx,r);
}
}
