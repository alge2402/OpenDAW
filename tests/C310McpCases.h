#pragma once
#include "../src/bridge/C310OwnerEdits.h"
#include <opendaw/model/MidiPitch.h>
namespace
{
Json c310Scope(Environment& e)
{auto r=e.call("host_get_context",object({{"host_id",e.bridge.localNodeId()}}));good(r);auto a=object({});for(const auto* k:{"host_id","host_revision","host_generation","song_id"})a.getDynamicObject()->setProperty(k,r["data"][k]);return a;}
Json c310Notes(int count=3)
{auto rows=array();for(int i=0;i<count;++i)rows.append(object({{"pitch",60+i%3*4},{"start_tick",i/3*960},{"length_ticks",480},{"velocity",90},{"channel",1}}));return rows;}
void c310Case(Environment& e,const std::string& mode)
{
    if(mode=="c310_schema")
    {
        const auto baseline=juce::JSON::parse(juce::File(OPENDAW_C310_BASELINE).loadFileAsString());check(baseline.isArray() && baseline.size()==322,"Frozen 322-tool baseline");
        std::map<juce::String,Json> current;for(std::size_t offset=0;;){std::size_t next{};const auto page=toolList(offset,&next);for(const auto& row:*page.getArray())current[row["name"].toString()]=row;if(!next)break;offset=next;}
        for(const auto& row:*baseline.getArray())check(encode(current.at(row["name"].toString()))==encode(row),"Every complete pre-C3.10 tool definition unchanged: "+row["name"].toString().toStdString());
        check(current.size()>322,"New tools appended");
        const auto found=e.call("mcp_search_tools",object({{"query","midi_create_notes"}}));good(found);check(found["data"]["items"].size()>=2,"Discovery finds local and owner MIDI batch tools");good(e.call("mcp_describe_tool",object({{"name","host_edit_batch"}})));return;
    }
    auto a=c310Scope(e);auto ops=array();
    ops.append(object({{"tool","track_create"},{"arguments",object({{"kind","midi"},{"name",juce::String::fromUTF8("Flöte – $0 ÄÖÜ äöü ß")},{"parent_id","0"}})}}));
    ops.append(object({{"tool","create_midi_clip"},{"arguments",object({{"track_id","$0"},{"name",juce::String::fromUTF8("Frühling")},{"bar",1},{"length_ticks",3840}})}}));
    ops.append(object({{"tool","midi_create_notes"},{"arguments",object({{"clip_id","$1"},{"notes",c310Notes()}})}}));
    a.getDynamicObject()->setProperty("operations",ops);const auto before=e.commands.snapshot().revision;
    auto request=e.request("host_edit_batch",a);auto pending=e.bridge.post(request);e.bridge.pump(8);const auto created=pending->wait();good(created);
    check(e.commands.snapshot().revision==before+1 && e.commands.snapshot().trackCount==1 && e.commands.snapshot().noteCount==3,"Complete musical batch commits once");
    check(e.commands.clusterProject()->tracks[0].name=="Flöte – $0 ÄÖÜ äöü ß","Symbolic IDs never rewrite visible user text");
    const auto track=created["data"]["results"][0]["id"],clip=created["data"]["results"][1]["id"];
    if(mode=="c310_arrangement")
    {
        const auto original=e.commands.notes(numberIdForTest(clip)).items;
        good(e.call("track_record_arm",object({{"track_id",track},{"source",1}})));check(e.commands.midiRecordingStatus().armedTrack==numberIdForTest(track),"Record arm is applied at the actual owner");
        auto runtimeBatch=c310Scope(e);auto runtimeOps=array();runtimeOps.append(object({{"tool","track_record_arm"},{"arguments",object({{"track_id","0"},{"source",1}})}}));runtimeBatch.getDynamicObject()->setProperty("operations",runtimeOps);check(!bool(e.call("host_edit_batch",runtimeBatch)["ok"]) && e.commands.midiRecordingStatus().armedTrack==numberIdForTest(track),"Atomic model batch never runs runtime side effects");
        good(e.call("midi_scale_clip",object({{"clip_id",clip},{"numerator",2},{"denominator",1}})));
        const auto scaled=e.commands.notes(numberIdForTest(clip)).items;check(scaled[0].id==original[0].id && scaled[0].pitch==original[0].pitch && scaled[0].lengthTicks==original[0].lengthTicks*2,"Scaling retains stable musical identity and exact pitch");
        auto copy=e.call("clip_duplicate",object({{"clip_id",clip},{"track_id",track},{"start_tick",7680}}));good(copy);const auto copied=copy["data"]["results"][0]["id"];check(copied!=clip && e.commands.notes(numberIdForTest(copied)).items[0].id!=original[0].id,"Duplicate allocates fresh clip/note IDs");
        good(e.call("clip_resize",object({{"clip_id",copied},{"start_tick",7680},{"length_ticks",1920},{"source_offset_ticks",0}})));
        good(e.call("marker_put",object({{"marker_id","0"},{"tick",7680},{"name",juce::String::fromUTF8("Überleitung")}})));check(e.commands.clusterProject()->markers.size()==1,"Unicode marker created on owner");
        auto points=array();points.append(object({{"tick",0},{"value",.5},{"curve_type",0}}));points.append(object({{"tick",960},{"value",.8},{"curve_type",1}}));good(e.call("automation_put_points",object({{"channel_id",track},{"target",0},{"points",points}})));
        const auto point=e.commands.clusterProject()->tracks[0].automation[0].points[0].id;auto changed=array();changed.append(object({{"point_id",id(point)},{"tick",120},{"value",.6},{"curve_type",4},{"curve_amount",1}}));good(e.call("automation_update_points",object({{"channel_id",track},{"target",0},{"points",changed}})));
        const auto& lane=e.commands.clusterProject()->tracks[0].automation[0];check(lane.points[0].id==point && lane.points[0].tick==120 && int(lane.points[0].curveType)==4,"Automation updates time/value/curve while retaining ID");
        auto invalid=array();invalid.append(object({{"point_id",id(point)},{"tick",960},{"value",.9},{"curve_type",0},{"curve_amount",1}}));const auto beforeInvalid=e.commands.clusterProject();check(!bool(e.call("automation_update_points",object({{"channel_id",track},{"target",0},{"points",invalid}}))["ok"]) && e.commands.clusterProject()==beforeInvalid,"Conflicting automation point has no partial edit");
        good(e.call("host_undo",c310Scope(e)));check(e.commands.clusterProject()->tracks[0].automation[0].points[0].tick==0,"Owner Undo restores the whole curve edit");
        check(e.call("plugin_remote_window_input",object({{"operation_id","foreign-window"},{"frame_id","1"},{"action","down"},{"x",10},{"y",10}}))["code"].toString()=="not_found","No injection into an unknown or foreign plugin window");
        control::UndoHistory history(e.commands.clusterProject());bool allow=true;int invalidations{};history.setBeforeChange([&]{++invalidations;return allow;});auto next=std::make_shared<model::ProjectState>(*history.current());next->name="Recovery guard";history.commit(next);allow=false;check(!history.undo() && history.current()==next,"Failed durable invalidation blocks Undo before changing the project");
        control::UndoHistory staged(history);auto last=std::make_shared<model::ProjectState>(*next);last->name="Staged";const auto count=invalidations;staged.commit(last);check(invalidations==count,"Speculative history does not invalidate a published checkpoint");bool rejected=false;try{history=std::move(staged);}catch(...){rejected=true;}check(rejected && history.current()==next,"History replacement also refuses publication when recovery cannot be invalidated");allow=true;check(history.undo(),"The guard stays attached after rejected replacement");return;
    }
    if(mode=="c310_atomic")
    {
        const auto source=e.commands.clusterProject();auto again=e.bridge.post(request);e.bridge.pump(8);good(again->wait());check(e.commands.clusterProject()==source,"MCP batch idempotency preserves IDs and content");
        good(e.call("host_undo",c310Scope(e)));check(e.commands.snapshot().trackCount==0,"One owner Undo reverses the entire batch");good(e.call("host_redo",c310Scope(e)));check(e.commands.snapshot().noteCount==3,"One owner Redo restores the whole batch");
        auto invalid=c310Scope(e);auto edits=array();edits.append(object({{"tool","rename_track"},{"arguments",object({{"track_id",track},{"name","Should roll back"}})}}));auto notes=c310Notes();notes.getArray()->getReference(2).getDynamicObject()->setProperty("pitch",128);edits.append(object({{"tool","midi_create_notes"},{"arguments",object({{"clip_id",clip},{"notes",notes}})}}));invalid.getDynamicObject()->setProperty("operations",edits);
        const auto revision=e.commands.snapshot().revision;const auto state=e.commands.clusterProject();check(!bool(e.call("host_edit_batch",invalid)["ok"]) && e.commands.snapshot().revision==revision && e.commands.clusterProject()==state,"Invalid final action has no partial earlier rename");
        edits.getArray()->getReference(1)=object({{"tool","track_delete"},{"arguments",object({{"track_id",track}})}});invalid=c310Scope(e);invalid.getDynamicObject()->setProperty("operations",edits);check(e.call("host_edit_batch",invalid)["code"].toString()=="destructive_batch_required","Non-destructive batch cannot conceal deletion");
        edits.getArray()->getReference(1)=object({{"tool","save_project_as"},{"arguments",object({{"path","untrusted"}})}});invalid=c310Scope(e);invalid.getDynamicObject()->setProperty("operations",edits);check(e.call("host_edit_batch",invalid)["code"].toString()=="unsupported_batch_tool","Batch cannot smuggle file or permission operations");
        return;
    }
    if(mode=="c310_midi")
    {
        check(e.commands.setMiddleCOctave(3),"Existing octave convention");const auto notes=e.commands.notes(numberIdForTest(clip)).items;check(notes[0].pitch==60 && model::midiNoteName(notes[0].pitch,e.commands.middleCOctave())=="C3","C3 stays MIDI 60 with the configured Piano Roll convention");
        auto notesToUpdate=array();notesToUpdate.append(object({{"note_id",id(notes[0].id)},{"pitch",72},{"start_tick",121},{"length_ticks",720},{"velocity",55},{"channel",2}}));good(e.call("midi_update_notes",object({{"clip_id",clip},{"notes",notesToUpdate}})));
        auto selected=array();selected.append(id(notes[0].id));good(e.call("midi_quantize_notes",object({{"clip_id",clip},{"note_ids",selected},{"grid_ticks",120}})));const auto quantized=e.commands.notes(numberIdForTest(clip)).items;const auto same=std::find_if(quantized.begin(),quantized.end(),[&](const auto& n){return n.id==notes[0].id;});check(same!=quantized.end() && same->startTick==120,"Existing quantizer uses exact ticks and retains note ID after sorting");
        auto events=array();for(const auto kind:{0,1,2,3,4})events.append(object({{"kind",kind},{"tick",0},{"channel",2},{"number",kind==0?11:kind==4?60:0},{"value",kind==1?8192:64}}));good(e.call("midi_create_events",object({{"clip_id",clip},{"events",events}})));const auto page=e.call("midi_list_events",object({{"clip_id",clip}}));good(page);check(page["data"]["items"].size()==5,"CC, pitch bend, program change and both aftertouch forms read back");
        auto audio=std::make_unique<engine::AudioEngine>();control::CommandService view(*audio);view.enableRemoteView();check(view.installRemoteView(e.commands.clusterProject()).ok(),"Prepare an actual model-only owner view");const auto ownerRevision=e.commands.snapshot().revision;check(view.snapshot().revision!=ownerRevision,"Replica and owner revisions are deliberately different");const auto remote=readOwnerEvents(view,object({{"clip_id",clip},{"revision",id(ownerRevision)}}),ownerRevision);good(remote);check(numberIdForTest(remote["data"]["revision"])==ownerRevision && remote["data"]["items"].size()==5,"Remote event page carries actual owner revision, never the view's private revision");check(readOwnerEvents(view,object({{"clip_id",clip},{"revision",id(ownerRevision-1)}}),ownerRevision)["code"].toString()=="stale_revision","Remote event pagination rejects a stale page revision instead of rewriting it");return;
    }
    if(mode=="c310_permissions")
    {
        McpPermissions gate;Request r;r.clientId="c310";r.requestId="batch";r.name="host_edit_batch";r.arguments=a;r.peerPid=42;r.session=object({{"token",juce::String::repeatedString("a",64)},{"name","C310 batch session"},{"readOnly",false}});gate.generation(1);const auto session=gate.observe(r);check(gate.grant(session,McpPermissions::tracks),"Grant only track group");check(gate.authorize(r,*tool(r.name),2,1,1)["code"].toString()=="permission_denied","Track grant does not authorize concealed MIDI batch edits");check(gate.grant(session,McpPermissions::tracks|McpPermissions::midi),"Grant both required groups");check(gate.authorize(r,*tool(r.name),2,1,1).isVoid(),"All batch groups allow ordinary MIDI transaction");gate.revoke();check(gate.authorize(r,*tool(r.name),2,1,1)["code"].toString()=="permission_denied","Revocation blocks the complete batch");return;
    }
    throw std::runtime_error("Unknown C310 test");
}
}
