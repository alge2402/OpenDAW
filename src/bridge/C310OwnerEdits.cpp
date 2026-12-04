#include "C310OwnerEdits.h"
#include <algorithm>
#include <set>
#include <stdexcept>
namespace opendaw::bridge
{
namespace
{
using namespace control;using namespace model;
std::uint64_t uid(const Json& a,const char* field){std::uint64_t v{};if(!unsignedId(a[field],v))throw std::runtime_error(std::string("Invalid ID: ")+field);return v;}
std::vector<ObjectId> idList(const Json& a,const char* field){std::vector<ObjectId> rows;for(const auto& v:*a[field].getArray()){std::uint64_t n{};if(!unsignedId(v,n))throw std::runtime_error("Invalid ID list");rows.push_back(n);}return rows;}
const Track& track(const ProjectState& p,ObjectId id){for(const auto& t:p.tracks)if(t.id==id)return t;throw std::runtime_error("Track not found");}
void checkBinding(const ProjectState& p,const Json& a,const juce::String& owner)
{
    const auto parent=uid(a,"parent_id");if(parent)(void)track(p,parent);
    if(!a.hasProperty("binding_id"))return;
    const auto binding=a["binding_id"].toString().toStdString();auto at=parent;
    for(std::size_t i=0;at && i<=p.tracks.size();++i)
    {const auto& t=track(p,at);if(t.clusterMaster.id==binding && !binding.empty() && (t.clusterMaster.worker?t.clusterMaster.workerNode:t.clusterMaster.masterNode)==owner.toStdString())return;at=t.submixId?t.submixId:t.clusterHostId;}
    throw std::runtime_error("Parent does not belong to this exact owner and binding");
}
NoteData note(const Json& a){return {int(a["pitch"]),Tick(double(a["start_tick"])),Tick(double(a["length_ticks"])),int(a["velocity"]),a.hasProperty("channel")?int(a["channel"]):1};}
MidiEventData event(const Json& a)
{
    MidiEventData e;e.kind=static_cast<MidiEventKind>(int(a["kind"]));e.tick=Tick(double(a["tick"]));e.channel=int(a["channel"]);e.number=int(a["number"]);e.value=int(a["value"]);e.order=std::uint32_t(double(a["order"]));
    const auto hex=a["payload_hex"].toString();if(hex.length()%2 || !hex.containsOnly("0123456789abcdefABCDEF"))throw std::runtime_error("Invalid MIDI payload hex");
    for(int i=0;i<hex.length();i+=2)e.payload.push_back(std::uint8_t(hex.substring(i,i+2).getHexValue32()));return e;
}
Json resolve(const Json& value,const std::vector<Result>& results,const juce::String& field={},int depth=0)
{
    if(depth>16)throw std::runtime_error("Batch argument nesting limit");
    if(value.isString() && (field.endsWith("_id") || field.endsWith("_ids")) && field!="binding_id" && value.toString().startsWithChar('$'))
    {
        const auto index=value.toString().substring(1);if(index.isEmpty() || !index.containsOnly("0123456789") || index.length()>2)throw std::runtime_error("Invalid batch result reference");
        const auto n=std::size_t(index.getIntValue());if(n>=results.size() || !results[n].id)throw std::runtime_error("Reference must name an earlier created object");return id(results[n].id);
    }
    if(value.isArray()){if(value.size()>512)throw std::runtime_error("Batch array limit");auto out=array();for(const auto& v:*value.getArray())out.append(resolve(v,results,field,depth+1));return out;}
    if(value.isObject()){if(value.getDynamicObject()->getProperties().size()>64)throw std::runtime_error("Batch object limit");auto out=object({});for(const auto& p:value.getDynamicObject()->getProperties())out.getDynamicObject()->setProperty(p.name,resolve(p.value,results,p.name.toString(),depth+1));return out;}
    return value;
}
Command command(const juce::String& n,const Json& a,const ProjectState& p,const juce::String& owner)
{
    if(n=="track_create")
    {checkBinding(p,a,owner);const auto kind=a["kind"].toString();return AddTrack{kind=="midi"?TrackKind::midi:kind=="audio"?TrackKind::audio:kind=="submix"?TrackKind::submix:TrackKind::clusterHost,a["name"].toString().toStdString(),uid(a,"parent_id")};}
    if(n=="create_midi_track" || n=="create_audio_track")return AddTrack{n=="create_midi_track"?TrackKind::midi:TrackKind::audio,a["name"].toString().toStdString()};
    if(n=="rename_track")return RenameTrack{uid(a,"track_id"),a["name"].toString().toStdString()};
    if(n=="track_duplicate")return DuplicateTrack{uid(a,"track_id"),a["name"].toString().toStdString()};
    if(n=="track_delete")
    {
        const auto key=uid(a,"track_id");const auto& t=track(p,key);
        if(t.kind==TrackKind::clusterHost || !t.clusterMaster.id.empty())throw std::runtime_error("Bound bus requires a reviewed cluster deletion plan");
        if(std::any_of(p.tracks.begin(),p.tracks.end(),[&](const auto& v){return v.submixId==key || v.clusterHostId==key;}))throw std::runtime_error("Dependent tracks require an explicit deletion plan");
        return DeleteTrack{key};
    }
    if(n=="track_reorder")return MixerTransaction{{MoveTrack{uid(a,"track_id"),std::size_t(int(a["index"]))}}};
    if(n=="track_route")
    {checkBinding(p,a,owner);const auto key=uid(a,"track_id"),parent=uid(a,"parent_id");if(!track(p,key).clusterMaster.id.empty())throw std::runtime_error("Cannot reroute a bound bus");if(!parent && track(p,key).clusterHostId)return ConfigureClusterTrack{key,{},ObjectId(0)};return MixerTransaction{{SetSubmixParent{key,parent}}};}
    if(n=="track_set_transpose")return SetTrackMidiTranspose{uid(a,"track_id"),int(a["semitones"])};
    if(n=="create_midi_clip")return AddMidiClip{uid(a,"track_id"),{a["bar"].toString().getLargeIntValue(),a.hasProperty("beat")?int(a["beat"]):1,int(a["tick"])},Tick(double(a["length_ticks"])),a["name"].toString().toStdString()};
    if(n=="midi_create_notes" || n=="add_midi_note")
    {CreateNotes out{uid(a,"clip_id"),{}};if(n=="add_midi_note")out.notes.push_back(note(a));else for(const auto& row:*a["notes"].getArray())out.notes.push_back(note(row));return out;}
    if(n=="midi_update_notes")
    {UpdateNotes out{uid(a,"clip_id"),{}};for(const auto& row:*a["notes"].getArray()){MidiNote item;static_cast<NoteData&>(item)=note(row);item.id=uid(row,"note_id");for(const auto& t:p.tracks)for(const auto& c:t.clips)if(c.id==out.clipId)for(const auto& old:c.notes)if(old.id==item.id){item.onOrder=old.onOrder;item.offOrder=old.offOrder;item.releaseVelocity=old.releaseVelocity;item.zeroVelocityOff=old.zeroVelocityOff;}out.notes.push_back(item);}return out;}
    if(n=="midi_delete_notes")return DeleteNotes{uid(a,"clip_id"),idList(a,"note_ids")};
    if(n=="remove_midi_note")return DeleteNotes{uid(a,"clip_id"),{uid(a,"note_id")}};
    if(n=="midi_transform_notes")return TransformNotes{uid(a,"clip_id"),idList(a,"note_ids"),Tick(double(a["tick_delta"])),int(a["pitch_delta"])};
    if(n=="midi_quantize_notes")return QuantizeNotes{uid(a,"clip_id"),idList(a,"note_ids"),Tick(double(a["grid_ticks"]))};
    if(n=="midi_create_events"){CreateMidiEvents out{uid(a,"clip_id"),{}};for(const auto& row:*a["events"].getArray())out.events.push_back(event(row));return out;}
    if(n=="midi_update_events"){UpdateMidiEvents out{uid(a,"clip_id"),{}};for(const auto& row:*a["events"].getArray()){MidiEvent item;static_cast<MidiEventData&>(item)=event(row);item.id=uid(row,"event_id");out.events.push_back(std::move(item));}return out;}
    if(n=="midi_delete_events")return DeleteMidiEvents{uid(a,"clip_id"),idList(a,"event_ids")};
    if(n.startsWith("set_track_"))return SetTrackMixerParameter{uid(a,"track_id"),n=="set_track_volume"?MixerParameter::volume:n=="set_track_pan"?MixerParameter::pan:n=="set_track_mute"?MixerParameter::mute:MixerParameter::solo,a["value"].isBool()?(bool(a["value"])?1.:0.):double(a["value"])};
    if(n=="set_tempo")return SetTempo{double(a["bpm"])};
    if(n=="set_time_signature")return SetTimeSignature{{int(a["numerator"]),int(a["denominator"])}};
    if(n=="set_loop_region")return SetLoopRegion{Tick(double(a["in_tick"])),Tick(double(a["out_tick"]))};
    if(n=="set_loop_enabled")return SetLoopEnabled{bool(a["enabled"])};
    if(n=="audio_set_clip")return SetAudioClip{uid(a,"clip_id"),double(a["gain"]),bool(a["enabled"])};
    if(n=="midi_scale_clip")return ScaleMidiClip{uid(a,"clip_id"),unsigned(int(a["numerator"])),unsigned(int(a["denominator"]))};
    if(n=="clip_duplicate")
    {for(const auto& t:p.tracks){for(const auto& c:t.clips)if(c.id==uid(a,"clip_id"))return CopyMidiClip{c.id,uid(a,"track_id"),model::fromTicks(Tick(double(a["start_tick"])),p.timeSignature)};for(const auto& c:t.audioClips)if(c.id==uid(a,"clip_id"))return CopyAudioClip{c.id,uid(a,"track_id"),model::fromTicks(Tick(double(a["start_tick"])),p.timeSignature)};}throw std::runtime_error("Regular clip not found");}
    if(n=="clip_resize")
    {ClipChange edit;edit.kind=ClipChangeKind::resize;edit.id=uid(a,"clip_id");edit.tick=Tick(double(a["start_tick"]));edit.length=Tick(double(a["length_ticks"]));if(a.hasProperty("source_offset_ticks"))edit.sourceOffset=Tick(double(a["source_offset_ticks"]));if(a.hasProperty("source_offset_frames"))edit.offsetFrames=uid(a,"source_offset_frames");return ClipTransaction{{edit},{}};}
    if(n=="marker_put")
    {const auto key=uid(a,"marker_id");const auto colour=a.hasProperty("colour")?std::uint32_t(double(a["colour"])):0xffd5ae60;if(!key)return AddMarker{Tick(double(a["tick"])),a["name"].toString().toStdString(),colour};for(auto marker:p.markers)if(marker.id==key){marker.tick=Tick(double(a["tick"]));marker.name=a["name"].toString().toStdString();if(a.hasProperty("colour"))marker.colour=colour;return UpdateMarker{marker};}throw std::runtime_error("Marker not found");}
    if(n=="marker_delete")return DeleteMarker{uid(a,"marker_id")};
    if(n=="effect_reorder")return MixerTransaction{{MoveChannelEffect{uid(a,"channel_id"),uid(a,"effect_id"),std::size_t(int(a["index"]))}}};
    if(n=="automation_update_points")
    {MixerTransaction tx;const auto channel=uid(a,"channel_id");const auto target=static_cast<AutomationTarget>(int(a["target"]));for(const auto& v:*a["points"].getArray()){const auto point=uid(v,"point_id");tx.edits.push_back(EditAutomationPoint{channel,target,point,Tick(double(v["tick"])),double(v["value"])});tx.edits.push_back(SetAutomationPointCurve{channel,target,point,static_cast<AutomationCurveType>(int(v["curve_type"])),double(v["curve_amount"])});}return tx;}
    if(n=="automation_remove_points")
    {MixerTransaction tx;for(const auto key:idList(a,"point_ids"))tx.edits.push_back(DeleteAutomationPoint{uid(a,"channel_id"),static_cast<AutomationTarget>(int(a["target"])),key});return tx;}
    if(n=="delete_midi_clip")return DeleteMidiClip{uid(a,"clip_id")};
    if(n=="delete_audio_clip")return DeleteAudioClip{uid(a,"clip_id")};
    if(n=="move_midi_clip" || n=="move_audio_clip")
    {const auto position=model::fromTicks(Tick(double(a["start_tick"])),p.timeSignature);if(n=="move_midi_clip")return MoveMidiClip{uid(a,"clip_id"),uid(a,"track_id"),position};return MoveAudioClip{uid(a,"clip_id"),uid(a,"track_id"),position};}
    if(n=="automation_set_lane")
    {MixerTransaction tx{{SetAutomationLane{uid(a,"channel_id"),static_cast<AutomationTarget>(int(a["target"])),bool(a["enabled"]),bool(a["visible"])}}};if(a.hasProperty("mode"))tx.edits.push_back(SetAutomationMode{uid(a,"channel_id"),static_cast<AutomationMode>(int(a["mode"]))});return tx;}
    if(n=="automation_put_points")
    {MixerTransaction tx;for(const auto& v:*a["points"].getArray())tx.edits.push_back(AddAutomationPoint{uid(a,"channel_id"),static_cast<AutomationTarget>(int(a["target"])),Tick(double(v["tick"])),double(v["value"]),static_cast<AutomationCurveType>(int(v["curve_type"]))});return tx;}
    if(n=="automation_delete_range")return MixerTransaction{{DeleteAutomationRange{uid(a,"channel_id"),static_cast<AutomationTarget>(int(a["target"])),Tick(double(a["first_tick"])),Tick(double(a["last_tick"]))}}};
    throw std::runtime_error("Not an owner model command");
}
Json failed(Result r){auto out=failure(r.error==Error::staleRevision?"stale_host_revision":r.error==Error::busy?"owner_busy":"owner_command_failed",juce::String::fromUTF8(errorMessage(r.error)));out.getDynamicObject()->setProperty("control_code",int(r.error));return out;}
}
bool ownerBatchTool(const juce::String& n)
{
    static const juce::StringArray names{"clip_duplicate","clip_resize","midi_scale_clip","marker_put","marker_delete","effect_reorder","automation_update_points","automation_remove_points","track_create","track_duplicate","track_delete","track_reorder","track_route","track_set_transpose","midi_create_notes","midi_update_notes","midi_delete_notes","midi_transform_notes","midi_quantize_notes","midi_create_events","midi_update_events","midi_delete_events","set_time_signature","audio_set_clip","automation_set_lane","automation_put_points","automation_delete_range","create_midi_track","create_audio_track","rename_track","create_midi_clip","add_midi_note","remove_midi_note","set_track_volume","set_track_pan","set_track_mute","set_track_solo","set_tempo","set_loop_region","set_loop_enabled","move_midi_clip","move_audio_clip","delete_midi_clip","delete_audio_clip"};return names.contains(n);
}
bool ownerDestructiveTool(const juce::String& n){const auto* t=tool(n);return t && bool(t->access&destructive) || n=="remove_midi_note" || n.startsWith("delete_");}
bool ownerRuntimeTool(const juce::String& n){return n=="track_record_arm" || n=="audio_input_route";}
Json executeOwnerBatch(control::CommandService& commands,const juce::String& owner,const Json& operations,std::uint64_t expected,bool allowDestructive)
{
    if(expected!=commands.snapshot().revision)return failure("stale_host_revision","Owner changed; read host_get_context again");
    if(!operations.isArray() || operations.size()<1 || operations.size()>32 || encode(operations).getNumBytesAsUTF8()>maxMessageBytes-2048)return failure("invalid_batch","Expected 1..32 bounded owner operations");
    try
    {
        for(const auto& row:*operations.getArray())if(!row.isObject() || row.getDynamicObject()->getProperties().size()!=2 || !row["tool"].isString() || !row["arguments"].isObject())return failure("invalid_batch","Each operation contains exactly tool and arguments");
        if(operations.size()==1 && ownerRuntimeTool(operations[0]["tool"].toString()))
        {
            const auto n=operations[0]["tool"].toString();const auto& a=operations[0]["arguments"];
            if(!a.isObject())return failure("invalid_arguments","Runtime arguments must be an object");
            for(const auto* key:{"request_id","expected_revision","bridge_epoch","host_id","host_revision","host_generation","song_id"})if(a.hasProperty(key))return failure("invalid_batch","Nested runtime guards are forbidden");
            auto checked=a.clone();checked.getDynamicObject()->setProperty("request_id","owner-runtime");checked.getDynamicObject()->setProperty("expected_revision",id(expected));checked.getDynamicObject()->setProperty("bridge_epoch","owner-runtime");
            const auto issue=validate(*tool(n),checked);if(issue.isNotEmpty())return failure("invalid_arguments",issue);
            if(commands.projectLifecycleLocked())return failure("owner_busy","Project lifecycle is locked");
            const auto r=n=="track_record_arm"?commands.execute(SetRecordArm{uid(a,"track_id"),std::uint8_t(int(a["source"]))},expected):commands.configureAudioRecording(uid(a,"track_id"),unsigned(int(a["first_input"])),unsigned(int(a["channels"])),bool(a["monitor"]));
            return r.ok()?object({{"ok",true},{"data",object({{"owner_revision",id(commands.snapshot().revision)},{"runtime_applied",true},{"midi_armed_track",id(commands.midiRecordingStatus().armedTrack)},{"audio_armed_track",id(commands.audioRecordingStatus().armedTrack)},{"audio_monitor",commands.audioRecordingStatus().monitor}})}}):failed(r);
        }
        if(operations.size()==1 && (operations[0]["tool"].toString()=="undo" || operations[0]["tool"].toString()=="redo"))
        {if(operations[0]["arguments"].getDynamicObject()->getProperties().size())return failure("invalid_arguments","Owner Undo/Redo accepts no nested arguments");const auto r=operations[0]["tool"].toString()=="undo"?commands.execute(control::Undo{},expected):commands.execute(control::Redo{},expected);return r.ok()?object({{"ok",true},{"data",object({{"results",array()},{"owner_revision",id(commands.snapshot().revision)}})}}):failed(r);}
        // Speculation uses no device, file service, native plugin or DSP instance.
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService preview(*audio);preview.enableRemoteView();
        auto source=std::make_shared<model::ProjectState>(*commands.clusterProject());source->nextId=commands.nextClusterObjectId();
        if(!preview.installRemoteView(source).ok())return failure("owner_view_unavailable","Cannot prepare the current owner model");
        std::vector<control::Command> edits;std::vector<control::Result> predicted;
        for(const auto& operation:*operations.getArray())
        {
            const auto name=operation["tool"].toString();if(!ownerBatchTool(name))return failure("unsupported_batch_tool","Tool is not a whitelisted owner model command: "+name);
            if(ownerDestructiveTool(name) && !allowDestructive)return failure("destructive_batch_required","Use host_delete_batch and approve the exact scope");
            auto args=resolve(operation["arguments"],predicted);if(!args.isObject())return failure("invalid_batch","Operation arguments must be an object");
            for(const auto* key:{"request_id","expected_revision","bridge_epoch","host_id","host_revision","host_generation","song_id"})if(args.hasProperty(key))return failure("invalid_batch","Nested guards are forbidden; the batch has one exact owner revision");
            auto checked=args.clone();checked.getDynamicObject()->setProperty("request_id","owner-batch");checked.getDynamicObject()->setProperty("expected_revision",id(expected));checked.getDynamicObject()->setProperty("bridge_epoch","owner-batch");
            const auto issue=validate(*tool(name),checked);if(issue.isNotEmpty())return failure("invalid_arguments",name+": "+issue);
            auto edit=command(name,args,*preview.clusterProject(),owner);const auto r=preview.execute(edit);if(!r.ok())return failed(r);predicted.push_back(r);edits.push_back(std::move(edit));
        }
        std::vector<control::Result> applied;const auto committed=commands.executeAtomicEdits(edits,expected,applied);if(!committed.ok())return failed(committed);
        auto rows=array();for(std::size_t i=0;i<applied.size();++i)rows.append(object({{"index",int(i)},{"tool",operations[int(i)]["tool"]},{"id",id(applied[i].id)}}));
        return object({{"ok",true},{"data",object({{"results",rows},{"owner_revision",id(commands.snapshot().revision)},{"atomic",true},{"undo_steps",commands.snapshot().revision==expected?0:1}})}});
    }
    catch(const std::exception& e){return failure("invalid_owner_operation",juce::String::fromUTF8(e.what()));}
}
Json readOwnerEvents(control::CommandService& commands,const Json& a,std::optional<std::uint64_t> ownerRevision)
{
    try
    {
        const auto revision=ownerRevision.value_or(commands.snapshot().revision);const auto key=uid(a,"clip_id");if(a.hasProperty("revision") && uid(a,"revision")!=revision)return failure("stale_revision","Project changed");
        for(const auto& t:commands.clusterProject()->tracks)for(const auto& clip:t.clips)if(clip.id==key)
        {
            const auto offset=std::size_t(int(a["offset"])),limit=a.hasProperty("limit")?std::size_t(int(a["limit"])):64;auto rows=array();const auto end=std::min(clip.events.size(),offset+limit);
            for(auto i=offset;i<end;++i){const auto& e=clip.events[i];const auto bytes=std::min(e.payload.size(),std::size_t(2048));rows.append(object({{"event_id",id(e.id)},{"kind",int(e.kind)},{"tick",double(e.tick)},{"channel",e.channel},{"number",e.number},{"value",e.value},{"order",double(e.order)},{"payload_hex",juce::String::toHexString(e.payload.data(),int(bytes),0)},{"payload_bytes",double(e.payload.size())},{"payload_truncated",bytes<e.payload.size()}}));}
            return object({{"ok",true},{"data",object({{"items",rows},{"revision",id(revision)},{"next_offset",end<clip.events.size()?Json(int(end)):Json()}})}});
        }
        return failure("not_found","MIDI clip not found");
    }
    catch(...){return failure("invalid_arguments","Invalid MIDI-event page");}
}
}
