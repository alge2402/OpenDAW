// C3.10 is append-only: all 322 earlier definitions remain exact.
const auto c310First=out.size();
const auto enumField310=[&](const char* field,std::initializer_list<const char*> values){auto a=array();for(auto v:values)a.append(v);out.back().schema["properties"][field].getDynamicObject()->setProperty("enum",a);};
const auto arrayField310=[&](const char* field,Json properties,Json required,int maximum){
    out.back().schema["properties"].getDynamicObject()->setProperty(field,object({{"type","array"},{"minItems",1},{"maxItems",maximum},{"items",object({{"type","object"},{"properties",properties},{"required",required},{"additionalProperties",false}})}}));
    out.back().schema["required"].getArray()->add(field);
};
const auto required310=[](std::initializer_list<const char*> fields){auto a=array();for(auto f:fields)a.append(f);return a;};
const auto number310=[](double lo,double hi){return object({{"type","integer"},{"minimum",lo},{"maximum",hi}});};
const auto id310=[](){return object({{"type","string"},{"pattern","^(0|[1-9][0-9]{0,19})$"}});};
add("track_create",edit,{str("kind",true,16),str("name"),ref("parent_id"),str("binding_id",false,64)},"Create exactly one MIDI/audio/submix/cluster track on this actual owner. parent_id is mandatory: 0 explicitly means this host's root; use the worker bus ID plus binding_id for the Windows cluster projection. No fallback, no implicit assignment.");
enumField310("kind",{"midi","audio","submix","cluster"});
add("track_duplicate",edit,{ref("track_id"),str("name")},"Duplicate one unbound track with fresh clip/note/event/automation/plugin IDs. Retain resource references and routing. Never duplicate a binding or its children.");
add("track_delete",edit|destructive,{ref("track_id")},"Delete one ordinary leaf track. Bound buses and parents require a reviewed cluster deletion plan. No cascade or deletion of external files.");
add("track_reorder",edit,{ref("track_id"),integer("index",0,4095)},"Move a track within its current routing siblings using the same GUI command.");
add("track_route",edit,{ref("track_id"),ref("parent_id"),str("binding_id",false,64)},"Explicitly route a track to a submix/cluster bus, or to this owner's root (0). Ownership is still this exact host; cross-host moves use a separate reviewed operation.");
add("track_set_transpose",edit,{ref("track_id"),integer("semitones",-48,48)},"Set explicit semitone transpose; MIDI pitches and octave display are otherwise unchanged.");
add("midi_create_notes",edit,{ref("clip_id")},"Create up to 512 notes/chords in one atomic Undo step. MIDI pitch is the exact 0..127 wire value, start_tick is clip-local at 960 PPQ; no octave conversion.");
auto noteProps310=object({{"pitch",number310(0,127)},{"start_tick",number310(0,3840000000.0)},{"length_ticks",number310(1,3840000000.0)},{"velocity",number310(1,127)},{"channel",number310(1,16)}});
arrayField310("notes",noteProps310,required310({"pitch","start_tick","length_ticks","velocity","channel"}),512);
add("midi_update_notes",edit,{ref("clip_id")},"Atomically replace full fields of up to 512 existing notes by stable ID; no partial success on an invalid note.");
auto updatedNote310=noteProps310.clone();updatedNote310.getDynamicObject()->setProperty("note_id",id310());arrayField310("notes",updatedNote310,required310({"note_id","pitch","start_tick","length_ticks","velocity","channel"}),512);
for(const auto* name:{"midi_delete_notes","midi_transform_notes","midi_quantize_notes"})
{
    add(name,edit|(juce::String(name)=="midi_delete_notes"?destructive:0),{ref("clip_id"),ids("note_ids",512)},"Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.");
    out.back().schema["required"].getArray()->add("note_ids");out.back().schema["properties"]["note_ids"].getDynamicObject()->setProperty("minItems",1);
    if(juce::String(name)=="midi_transform_notes")for(const auto& pair:std::initializer_list<std::pair<const char*,Json>>{{"tick_delta",number310(-3840000000.0,3840000000.0)},{"pitch_delta",number310(-127,127)}}){out.back().schema["properties"].getDynamicObject()->setProperty(pair.first,pair.second);out.back().schema["required"].getArray()->add(pair.first);}
    if(juce::String(name)=="midi_quantize_notes"){out.back().schema["properties"].getDynamicObject()->setProperty("grid_ticks",number310(1,3840000000.0));out.back().schema["required"].getArray()->add("grid_ticks");}
}
page("midi_list_events",{ref("clip_id")},"Read exact CC, bend, program, channel/poly aftertouch, SysEx/meta/raw events. Kinds 0..7 match the existing data model; payload_hex is bounded and never a filesystem path.");
auto eventProps310=object({{"kind",number310(0,7)},{"tick",number310(0,3840000000.0)},{"channel",number310(1,16)},{"number",number310(0,127)},{"value",number310(0,16383)},{"order",number310(0,4294967295.0)},{"payload_hex",object({{"type","string"},{"minLength",0},{"maxLength",4096}})}});
add("midi_create_events",edit,{ref("clip_id")},"Create up to 256 MIDI events atomically. CC/pitch bend/aftertouch/program use actual model validation; binary payload is optional hex, never interpreted as code.");arrayField310("events",eventProps310,required310({"kind","tick","channel","number","value"}),256);
add("midi_update_events",edit,{ref("clip_id")},"Atomically update complete existing MIDI-event records by stable ID.");auto updatedEvent310=eventProps310.clone();updatedEvent310.getDynamicObject()->setProperty("event_id",id310());arrayField310("events",updatedEvent310,required310({"event_id","kind","tick","channel","number","value"}),256);
add("midi_delete_events",edit|destructive,{ref("clip_id"),ids("event_ids",256)},"Remove exactly the selected event IDs in one Undo step.");out.back().schema["required"].getArray()->add("event_ids");out.back().schema["properties"]["event_ids"].getDynamicObject()->setProperty("minItems",1);
add("set_time_signature",edit,{integer("numerator",1,32),integer("denominator",1,32)},"Set the existing initial meter (denominator must be a supported power of two).");
add("audio_set_clip",edit,{ref("clip_id"),num("gain",0,4),boolean("enabled")},"Set existing audio-clip gain and enabled state atomically without changing its file.");
add("automation_set_lane",edit,{ref("channel_id"),integer("target",0,2),boolean("enabled"),boolean("visible"),integer("mode",0,2,false)},"Set channel/master volume/pan/mute lane switches and Read/Write/Off mode through the existing mixer. Master channel is 0; unsupported master mute is rejected.");
add("automation_put_points",edit,{ref("channel_id"),integer("target",0,2)},"Insert up to 128 native channel/master automation points with explicit curves atomically; duplicate ticks are rejected.");
arrayField310("points",object({{"tick",number310(0,3840000000.0)},{"value",object({{"type","number"},{"minimum",-1},{"maximum",4}})},{"curve_type",number310(0,5)}}),required310({"tick","value","curve_type"}),128);
add("automation_delete_range",edit|destructive,{ref("channel_id"),integer("target",0,2),integer("first_tick",0,3840000000.0),integer("last_tick",0,3840000000.0)},"Remove the explicit inclusive automation range, preserving the existing model's curve semantics.");
add("clip_duplicate",edit,{ref("clip_id"),ref("track_id"),integer("start_tick",0,3840000000.0)},"Duplicate a regular MIDI/audio clip at an explicit owner-local track/time, with fresh content IDs. Audio media remains shared; no file or format change.");
add("clip_resize",edit,{ref("clip_id"),integer("start_tick",0,3840000000.0),integer("length_ticks",1,3840000000.0),integer("source_offset_ticks",0,3840000000.0,false),ref("source_offset_frames",false)},"Resize/trim a regular clip using the existing GUI transaction. Optional source offsets are type-specific. Audio is not stretched.");
add("midi_scale_clip",edit,{ref("clip_id"),integer("numerator",1,64),integer("denominator",1,64)},"Scale MIDI source time by an explicit rational factor. Retain IDs, pitch, velocity, channels and global clip start; scale note/event times, lengths and source offsets together. Reject collapsed notes or out-of-range results atomically.");
add("marker_put",edit,{ref("marker_id"),integer("tick",0,3840000000.0),str("name"),integer("colour",0,4294967295.0,false)},"Create marker_id=0 or replace an existing marker's time/name/colour in one owner transaction.");
add("marker_delete",edit|destructive,{ref("marker_id")},"Remove one existing marker by exact stable ID.");
add("effect_reorder",edit,{ref("channel_id"),ref("effect_id"),integer("index",0,63)},"Reorder an existing FX insert on track or master channel 0. Preserve its plugin slot and native state.");
add("automation_update_points",edit,{ref("channel_id"),integer("target",0,2)},"Move/update channel or master automation points by stable ID, including curve and shape amount. One atomic Undo step.");
arrayField310("points",object({{"point_id",id310()},{"tick",number310(0,3840000000.0)},{"value",object({{"type","number"},{"minimum",-1},{"maximum",2}})},{"curve_type",number310(0,5)},{"curve_amount",object({{"type","number"},{"minimum",1},{"maximum",1}})}}),required310({"point_id","tick","value","curve_type","curve_amount"}),128);
add("automation_remove_points",edit|destructive,{ref("channel_id"),integer("target",0,2),ids("point_ids",128)},"Delete only the explicit existing channel/master automation point IDs, atomically; no implicit lane or range deletion.");out.back().schema["required"].getArray()->add("point_ids");out.back().schema["properties"]["point_ids"].getDynamicObject()->setProperty("minItems",1);
add("track_record_arm",edit,{ref("track_id"),integer("source",1,2)},"Arm this exact owner's MIDI or audio track using its existing record-arm command. Track 0 explicitly disarms. Runtime-only action, not allowed inside an atomic model batch; recording requires a separate authorized action.");
add("audio_input_route",edit,{ref("track_id"),integer("first_input",0,127),integer("channels",1,2),boolean("monitor")},"Set the existing owner audio-input route and monitoring state. Track 0 explicitly clears the route. Does not open files or start recording. Runtime-only singleton, never part of an atomic model batch.");
// Owner mirrors are separate definitions. No pre-C3.10 schema is extended.
std::vector<Tool> mirrors310;
for(std::size_t i=c310First;i<out.size();++i)
{
    auto alias=out[i];alias.name="host_"+alias.name;alias.schema=alias.schema.clone();
    for(const auto* field:{"host_id","host_revision","host_generation","song_id"})
    {alias.schema["properties"].getDynamicObject()->setProperty(field,object({{"type","string"},{"minLength",juce::String(field)=="song_id"?0:1},{"maxLength",64}}));alias.schema["required"].getArray()->add(field);}
    alias.description="C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. "+alias.description;mirrors310.push_back(std::move(alias));
}
for(auto& t:mirrors310)out.push_back(std::move(t));
add("host_get_context",read,{str("host_id",true,64)},"Read actual selected owner revision, project generation, song ID, undo/redo and available worker-bus bindings. Local and remote IDs are distinct. Select a remote host first; never falls back.");
for(const auto* name:{"host_edit_batch","host_delete_batch"})
{
    add(name,edit|(juce::String(name)=="host_delete_batch"?destructive:0),{str("host_id",true,64),ref("host_revision"),ref("host_generation"),Field{"song_id","string",true,0,64}},"Apply up to 32 whitelisted musical commands as ONE owner transaction and Undo step. operations=[{tool,arguments}]; arguments omit request/epoch/host guards. An ID string $0 refers to operation zero's returned ID. Edit batch excludes destructive/file/transport/permission commands. Delete batch requires exact GUI confirmation. Use mcp_search_tools for supported operations.");
    arrayField310("operations",object({{"tool",object({{"type","string"},{"minLength",1},{"maxLength",96}})},{"arguments",object({{"type","object"},{"properties",object({})},{"additionalProperties",true}})}}),required310({"tool","arguments"}),32);
}
for(const auto* name:{"host_undo","host_redo"})add(name,edit,{str("host_id",true,64),ref("host_revision"),ref("host_generation"),Field{"song_id","string",true,0,64}},"Execute the owner's own Undo/Redo history. Never modifies the controller's unrelated local history. Refuses a stale owner revision.");
add("mcp_search_tools",read,{str("query",false,256),str("group",false,32),integer("offset",0,65536,false),integer("limit",1,32,false)},"Search the published catalog by name, description or musical group: tracks, midi, mixer, instruments, cluster, files. Returns names, access and whether supported by an atomic owner batch; fetch exact schemas with mcp_describe_tool.");
add("mcp_describe_tool",read,{str("name",true,96)},"Read one exact published schema, access and owner-batch capability without injecting the entire inventory into model context.");
add("cluster_assign_host",edit,{ref("track_id"),str("worker_id",true,64)},"Assign an unbound controller cluster track to an explicit paired online worker, then request the existing binding workflow. A pending offer is not an accepted binding. Never changes a live binding or migrates content implicitly.");
add("cluster_set_playback",edit,{ref("track_id"),str("mode",true,8)},"Set a controller cluster track's existing live/render/off mode. Render remains asynchronous; read sync/render status, never assume cached audio is ready.");enumField310("mode",{"live","render","off"});
add("plugin_remote_window_frame_info",read,{str("operation_id",true,64)},"Read dimensions, latest frame and acknowledged input sequence of this client's approved remote-plugin window. No private capability token or desktop image is returned.");
add("plugin_remote_window_input",edit,{str("operation_id",true,64),ref("frame_id"),str("action",true,16),num("x",0,8192,false),num("y",0,8192,false),integer("button",0,3,false),num("wheel_x",-10,10,false),num("wheel_y",-10,10,false),integer("key",0,16777215,false),integer("modifiers",0,15,false),str("text",false,64)},"Queue scoped move/down/up/wheel/key_down/key_up/release on this client's currently approved remote-plugin surface and exact latest frame. Local window approval is still required. Returns queued; frame_info.input_sequence confirms actual delivery. No desktop or permission injection.");enumField310("action",{"move","down","up","wheel","key_down","key_up","release"});
