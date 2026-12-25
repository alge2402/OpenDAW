#include <opendaw/bridge/Protocol.h>
#include <charconv>
#include <cmath>
#include <algorithm>

namespace opendaw::bridge
{
namespace
{
struct Field{juce::String name,type;bool required{true};double min{},max{};};
Field str(juce::String n,bool required=true,int max=128){return {n,"string",required,1,double(max)};}
Field ref(juce::String n,bool required=true){return {n,"id",required,0,0};}
Field num(juce::String n,double min,double max,bool required=true){return {n,"number",required,min,max};}
Field integer(juce::String n,double min,double max,bool required=true){return {n,"integer",required,min,max};}
Field boolean(juce::String n,bool required=true){return {n,"boolean",required,0,0};}
Field metadataText(juce::String n,int cap=4096){return {n,"string",false,0,double(cap)};}
Field ids(juce::String n,int cap=256){return {n,"id_array",false,0,double(cap)};}
}
const std::vector<Tool>& tools()
{
    static const auto result=[]
    {
        std::vector<Tool> out;
        auto add=[&](const char* name,unsigned access,std::initializer_list<Field> fields,const char* description)
        {
            auto properties=object({});auto required=array();
            auto field=[&](const Field& f)
            {
                auto p=object({{"type",f.type=="id"?juce::String("string"):f.type=="id_array"?juce::String("array"):f.type}});
                if(f.type=="id"){p.getDynamicObject()->setProperty("pattern","^(0|[1-9][0-9]{0,19})$");p.getDynamicObject()->setProperty("description","Unsigned 64-bit ID/revision as decimal string.");}
                else if(f.type=="string"){p.getDynamicObject()->setProperty("minLength",int(f.min));p.getDynamicObject()->setProperty("maxLength",int(f.max));}
                else if(f.type=="integer"||f.type=="number"){p.getDynamicObject()->setProperty("minimum",f.min);p.getDynamicObject()->setProperty("maximum",f.max);}
                else if(f.type=="id_array"){p.getDynamicObject()->setProperty("items",object({{"type","string"},{"pattern","^[1-9][0-9]{0,19}$"}}));p.getDynamicObject()->setProperty("maxItems",int(f.max));p.getDynamicObject()->setProperty("uniqueItems",true);}
                properties.getDynamicObject()->setProperty(f.name,p);if(f.required)required.append(f.name);
            };
            if(access){field(str("request_id",true,96));field(ref("expected_revision"));field(str("bridge_epoch",true,64));}
            for(const auto& f:fields)field(f);
            out.push_back({name,description,access,object({{"type","object"},{"properties",properties},{"required",required},{"additionalProperties",false}})});
        };
        auto page=[&](const char* name,std::initializer_list<Field> extra,const char* description){
            add(name,read,extra,description);
            auto& schema=out.back().schema;auto props=schema["properties"];
            props.getDynamicObject()->setProperty("offset",object({{"type","integer"},{"minimum",0},{"maximum",65536}}));
            props.getDynamicObject()->setProperty("limit",object({{"type","integer"},{"minimum",1},{"maximum",int(maxPageSize)}}));
            props.getDynamicObject()->setProperty("revision",object({{"type","string"},{"pattern","^(0|[1-9][0-9]{0,19})$"}}));
        };
        add("get_application_info",read,{},"Application/API versions, permissions, bridge epoch and connection. No private paths.");
        add("get_project_info",read,{},"Compact project state, revision, modified flag, counts and current musical time.");
        add("get_arranger_status",read,{},"Read actual live arranger state, shared-clock section, pending transition, take status and errors. No invented hardware success.");
        add("get_arranger_chord",read,{},"Read detected root/type/bass, ambiguity and held-last-chord state. Right-hand notes are excluded.");
        add("list_arranger_styles",read,{},"List validated local data-authored styles; no arbitrary paths.");
        add("load_arranger_style",edit,{str("style_id"),boolean("new_parts",false)},"Load a validated style from the local style directory. Embedded in projects/presets. Existing clips are retained; new_parts allocates fresh accompaniment tracks.");
        add("set_arranger_mode",edit,{boolean("enabled")},"Enable/disable Keyboard Arranger, retaining DAW and performance instruments.");
        add("set_arranger_chord_control_region",edit,{integer("low",0,127),integer("high",0,127),integer("input_channel",0,16,false),boolean("hold_last",false),boolean("stop_on_release",false)},"Set inclusive chord region and deterministic release policy. Channel zero accepts all inputs.");
        add("set_arranger_variation",edit,{integer("variation",0,3)},"Choose Main A/B/C/D. During playback applied at the next bar boundary.");
        add("set_arranger_part_volume",edit,{integer("part",0,4),num("volume",0,2),boolean("enabled",false)},"Set one accompaniment part gain and enabled flag through the existing mixer.");
        add("set_arranger_volume",edit,{num("volume",0,1)},"Set global accompaniment gain; existing master processing retained.");
        add("set_arranger_part_instrument",edit,{integer("part",0,4),ref("soundfont_id",false),integer("bank",0,16383),integer("program",0,127)},"Assign existing SoundFont or configured default GM font to a part. Sampler/VST3 use existing target-track tools/GUI. No budget override.");
        for(const auto* name:{"arranger_start","arranger_stop","arranger_sync_start","arranger_trigger_intro","arranger_trigger_fill","arranger_trigger_break","arranger_trigger_ending","arranger_record_start","arranger_record_stop","discard_arranger_take"})add(name,edit,{},"Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.");
        add("commit_arranger_to_midi",edit,{},"Atomically convert a complete stopped take into input/control and generated drum/bass/chord clips. Reject incomplete/overflowed takes; disable live generation to prevent doubling.");
        add("get_keyboard_performance_status",read,{},"Read performance mode, four-zone limit, routing and single-zone recording strategy.");
        add("list_keyboard_zones",read,{},"List all keyboard zones with inclusive MIDI ranges, target track IDs and per-zone controls.");
        add("set_keyboard_mode",edit,{boolean("enabled")},"Switch DAW/Keyboard safely; preserves project tracks and releases live notes.");
        add("create_keyboard_zone",edit,{str("name"),ref("track_id",false)},"Create one of at most four zones. Without track_id, allocate one MIDI instrument track. No track is created by key presses.");
        add("update_keyboard_zone",edit,{ref("zone_id"),str("name",false),boolean("enabled",false),integer("low",0,127,false),integer("high",0,127,false),integer("octave",-4,4,false),integer("transpose",-48,48,false),num("volume",0,2,false),num("pan",-1,1,false),integer("velocity_low",1,127,false),integer("velocity_high",1,127,false),integer("velocity_curve",0,3,false),integer("velocity_gain",1,200,false),integer("fixed_velocity",1,127,false),integer("input_channel",0,16,false),integer("output_channel",0,16,false)},"Atomically update a zone. Held-note destinations remain fixed; channel zero means any input/preserve output.");
        add("delete_keyboard_zone",edit|destructive,{ref("zone_id")},"Remove zone routing, retain its DAW track and clips.");
        add("set_keyboard_split",edit,{integer("note",1,127)},"First zone ends at S-1; all remaining zones start at S. Requires two zones.");
        add("list_performance_presets",read,{},"List up to 256 local performance library names; no private file paths.");
        add("save_performance_preset",edit|external,{str("name")},"Save a fresh local performance preset with instrument states. Never overwrite. No arbitrary paths.");
        add("load_performance_preset",edit|external,{str("name")},"Load local performance configuration. Check instrument/build status; missing assets fail before applying. Retains DAW clips.");
        add("rename_performance_preset",edit|external,{str("name"),str("new_name")},"Rename one library preset, never overwrite.");
        add("duplicate_performance_preset",edit|external,{str("name"),str("new_name")},"Duplicate one library preset, never overwrite.");
        add("get_project_modified_state",read,{},"Read the current dirty state.");
        add("new_project",edit|destructive,{},"Create an empty project; requires DAW discard permission when dirty. Not undoable across the project boundary.");
        add("open_project",edit|external,{str("path",true,4096)},"Asynchronously open a project inside the user-approved directory. Dirty projects additionally require discard permission.");
        add("save_project",edit|external,{},"Asynchronously save the current project. Existing targets require DAW overwrite permission.");
        add("save_project_as",edit|external,{str("path",true,4096)},"Asynchronously save a snapshot inside the approved directory; never silently overwrite.");
        add("get_loop_region",read,{},"Read IN/OUT absolute ticks, loop state and content end. OUT zero means no content/region yet.");
        add("set_loop_region",edit,{integer("in_tick",0,3840000000.0),integer("out_tick",1,3840000000.0)},"Set valid IN/OUT in one undoable transaction; OUT must follow IN.");
        add("set_loop_enabled",edit,{boolean("enabled")},"Enable/disable arranger loop. Recording remains linear with loop temporarily suspended.");
        add("get_song_metadata",read,{str("field",false,32),integer("offset",0,65536,false),integer("limit",1,4096,false)},"Read UTF-8 song fields and cover summary. Default returns up to 1024 characters per field with explicit truncation. Use field/offset/limit to read a long field completely; no private paths or image blobs.");
        add("set_song_metadata",edit,{metadataText("title"),metadataText("artist"),metadataText("album"),metadataText("album_artist"),metadataText("date",64),metadataText("genre"),metadataText("track_number",32),metadataText("disc_number",32),metadataText("composer"),metadataText("comment",16384),metadataText("copyright"),metadataText("isrc",12),boolean("clear_cover",false)},"Patch supplied song fields atomically; empty strings clear fields. One Undo step. Cover selection is local GUI only; optional clear_cover removes the embedded project cover undoably. Original files are never changed.");
        add("get_export_formats",read,{},"Read actual encoder availability, sample rates, depths/bitrates, metadata and cover support. MP3 requires the bundled replaceable LAME encoder DLL.");
        page("list_exportable_tracks",{},"List audio/MIDI tracks for stems by stable ID; muted/solo states are explicit. Silent sections are retained.");
        const auto exportFields={str("path",true,4096),str("format",false,4),boolean("region",false),integer("sample_rate",44100,96000,false),integer("channels",1,2,false),integer("bits",16,32,false),integer("bitrate",128,320,false),boolean("vbr",false),integer("vbr_quality",0,9,false),integer("flac_compression",0,8,false),num("tail_seconds",0,60,false),boolean("realtime_pacing",false)};
        add("export_audio",edit|external,exportFields,"Start one independent WAV/FLAC/MP3 master export with embedded project metadata. WAV 16/24/float32; FLAC 16/24; MP3 stereo CBR 128/192/256/320 or VBR Q0..9 at 44100/48000 Hz. Approved directory only; never overwrite. Poll operation_id.");
        add("export_stems",edit|external,{str("path",true,4096),str("format",false,4),boolean("region",false),integer("sample_rate",44100,96000,false),integer("channels",1,2,false),integer("bits",16,32,false),integer("bitrate",128,320,false),boolean("vbr",false),integer("vbr_quality",0,9,false),integer("flac_compression",0,8,false),num("tail_seconds",0,60,false),boolean("realtime_pacing",false),ids("track_ids"),str("processing",false,16),boolean("respect_mute_solo",false)},"Render selected/all tracks to a fresh atomic output directory inside the approved root. Common start/end, no silence trimming. processing dry/track/master; default track includes inserts/mixer/automation and bypasses master. Master-processed stems may not sum to the master mix. Status reports normalized progress units for this batch.");
        add("get_export_status",read,{ref("operation_id")},"Poll this client's export; terminal status includes frames, peak and clipping, no private file paths.");
        add("cancel_export",edit,{ref("operation_id")},"Cancel this client's active export; staged data is removed before terminal cancellation.");
        add("get_transport",read,{},"Read playback, tick, tempo, musical position and timecode.");
        add("play",edit,{},"Start the existing DAW transport.");add("stop",edit,{},"Stop the existing DAW transport.");
        add("set_song_position",edit,{integer("tick",0,3840000000.0)},"Seek to an absolute song tick (960 PPQ).");
        add("set_tempo",edit,{num("bpm",20,400)},"Set the project's initial tempo using the existing tempo command.");
        page("get_tempo_map",{},"Read a revision-checked page of the active tempo map.");page("get_time_signature_map",{},"Read a page of the active meter map.");
        page("list_tracks",{},"Read bounded track summaries; file paths and plugin blobs are excluded.");
        add("get_track",read,{ref("track_id")},"Read one track, instrument and compact plugin status.");
        add("get_track_instrument",read,{ref("track_id")},"Read one track's concrete instrument assignment.");
        add("create_midi_track",edit,{str("name")},"Create one named MIDI track, one Undo step.");
        add("create_audio_track",edit,{str("name")},"Create one named audio track, one Undo step.");
        add("rename_track",edit,{ref("track_id"),str("name")},"Rename a track by stable ID.");
        add("set_track_mute",edit,{ref("track_id"),boolean("value")},"Set track mute.");add("set_track_solo",edit,{ref("track_id"),boolean("value")},"Set track solo.");
        add("set_track_volume",edit,{ref("track_id"),num("value",0,2)},"Set linear track gain (1 = unity).");add("set_track_pan",edit,{ref("track_id"),num("value",-1,1)},"Set track pan (-1 left, +1 right).");
        add("import_midi_song",edit|external,{str("path",true,4096),boolean("import_maps",false)},"Asynchronously import a full SMF as new tracks, including configured GM assignment. One Undo step; existing tracks retained.");
        page("list_midi_clips",{ref("track_id")},"Read MIDI clip summaries.");page("list_audio_clips",{ref("track_id")},"Read audio clip summaries without source paths.");
        page("get_midi_clip_notes",{ref("clip_id")},"Read a revision-checked page of notes.");
        add("create_midi_clip",edit,{ref("track_id"),str("name"),integer("bar",1,1000000),integer("beat",1,32,false),integer("tick",0,3839,false),integer("length_ticks",1,3840000000.0)},"Create a MIDI clip at a musical position.");
        add("add_midi_note",edit,{ref("clip_id"),integer("pitch",0,127),integer("start_tick",0,3840000000.0),integer("length_ticks",1,3840000000.0),integer("velocity",1,127),integer("channel",1,16,false)},"Create a note, preserving independent MIDI channel.");
        add("remove_midi_note",edit|destructive,{ref("clip_id"),ref("note_id")},"Delete exactly one existing note; undoable.");
        add("set_midi_note_velocity",edit,{ref("clip_id"),ref("note_id"),integer("velocity",1,127)},"Edit velocity without changing other note fields.");
        add("get_default_soundfont_status",read,{},"Read preparation phase, filename only, budgets and shared usage.");
        page("list_soundfont_presets",{ref("font_id",false)},"Read already prepared presets; omitted/zero font_id selects the default. Never loads an arbitrary file.");
        add("assign_soundfont_instrument",edit,{ref("track_id"),ref("font_id"),integer("bank",0,16383),integer("program",0,127)},"Assign a prepared project SoundFont by ID. font_id 0 uses the prepared default; existing plugins require destructive permission.");
        page("list_markers",{},"Read marker ticks, musical positions and tempo-map timecodes.");
        add("add_marker",edit,{str("name"),integer("bar",1,1000000),integer("beat",1,32,false),integer("tick",0,3839,false)},"Add a marker at a mapped musical position.");
        add("rename_marker",edit,{ref("marker_id"),str("name")},"Rename one marker.");add("move_marker",edit,{ref("marker_id"),integer("tick",0,3840000000.0)},"Move a marker to an absolute tick.");
        add("delete_marker",edit|destructive,{ref("marker_id")},"Delete one marker; undoable.");add("jump_to_marker",edit,{ref("marker_id")},"Seek to an existing marker.");
        add("undo",edit,{},"Undo one existing DAW history step.");add("redo",edit,{},"Redo one existing DAW history step.");
        add("get_operation",read,{str("operation_id",true,96)},"Poll an asynchronous file operation belonging to this client.");
        add("cancel_operation",edit,{str("operation_id",true,96)},"Cancel queued/read preparation before commit. An in-progress filesystem write cannot be cancelled; poll its result.");
        // Append only: the original 89 names and parameter schemas are frozen.
        add("get_light_guide_status",read,{},"NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; no HID access.");
        add("set_light_guide_enabled",edit,{boolean("enabled")},"NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; no HID access.");
        add("get_light_guide_colors",read,{},"NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; no LED color state.");
        add("set_light_guide_zone_colors",edit,{integer("background",0,63,false),integer("chord",0,63,false),integer("layer1",0,63,false),integer("layer2",0,63,false),integer("layer3",0,63,false),integer("layer4",0,63,false),boolean("highlight",false),boolean("sustain",false)},"NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; settings are ignored.");
        add("list_styles",read,{},"List validated bundled and user styles, without paths.");
        add("create_style",edit,{str("name")},"Create an editable version-2 style with eight independent blank sections and five parts. Existing project history is undoable.");
        add("duplicate_style",edit,{str("name")},"Duplicate the current style with new identity; bundled files remain untouched.");
        add("get_style_sections",read,{},"Read current metadata and all eight section configurations.");
        page("get_style_pattern",{integer("section",0,7),integer("part",0,4)},"Read a revision-checked bounded page of style notes. Follow next_offset; note IDs and 960-PPQ local positions are stable.");
        add("set_style_pattern",edit|destructive,{integer("section",0,7),integer("part",0,4)},"Replace one selected pattern atomically. Empty notes clears it. Harmonic degree 0..5; drums use MIDI pitch 0..127.");
        auto noteProperties=object({{"tick",object({{"type","integer"},{"minimum",0},{"maximum",30719}})},{"length",object({{"type","integer"},{"minimum",1},{"maximum",30720}})},{"degree",object({{"type","integer"},{"minimum",0},{"maximum",127}})},{"octave",object({{"type","integer"},{"minimum",-2},{"maximum",2}})},{"chromatic",object({{"type","integer"},{"minimum",0},{"maximum",11}})},{"velocity",object({{"type","integer"},{"minimum",1},{"maximum",127}})}});
        auto requiredNotes=array();for(const auto* k:{"tick","length","degree","octave","chromatic","velocity"})requiredNotes.append(k);
        auto noteSchema=object({{"type","object"},{"properties",noteProperties},{"required",requiredNotes},{"additionalProperties",false}});
        out.back().schema["properties"].getDynamicObject()->setProperty("notes",object({{"type","array"},{"maxItems",512},{"items",noteSchema}}));out.back().schema["required"].getArray()->add("notes");
        add("add_style_pattern_note",edit,{integer("section",0,7),integer("part",0,4),integer("tick",0,30719),integer("length",1,30720),integer("degree",0,127),integer("octave",-2,2),integer("chromatic",0,11),integer("velocity",1,127)},"Add one style note through validated undoable project editing.");
        add("update_style_pattern_note",edit,{integer("section",0,7),integer("part",0,4),ref("note_id"),integer("tick",0,30719),integer("length",1,30720),integer("degree",0,127),integer("octave",-2,2),integer("chromatic",0,11),integer("velocity",1,127)},"Replace fields of one stable style note ID.");
        add("remove_style_pattern_note",edit|destructive,{integer("section",0,7),integer("part",0,4),ref("note_id")},"Remove exactly one style note; undoable.");
        add("save_style",edit|external,{str("path",true,4096),boolean("overwrite",false)},"Atomically save/export a style within the local approved directory. Existing file overwrite also requires destructive permission; bundled files protected.");
        add("open_style",edit|external,{str("path",true,4096)},"Open/migrate a bounded style inside the approved directory; project changes remain undoable.");
        add("preview_style",edit,{boolean("play"),integer("section",0,7,false),integer("root",0,11,false),integer("chord_type",0,9,false)},"Preview an unsaved section on the existing engine. Refuses existing playback/recording; play=false stops only this editor's preview.");
        add("import_clip_to_style",edit,{ref("clip_id"),integer("section",0,7),integer("part",0,4),integer("reference_midi",0,127),integer("chord_type",0,9),boolean("allow_chromatic",false)},"Import clip-local notes using an explicit tonic/chord reference, preserving original clips and controller data.");
        add("set_style_section",edit,{integer("section",0,7),integer("bars",1,8),integer("quantization",120,3840),integer("transition",0,3),integer("next",-1,7,false)},"Configure length, allowed launch quantum, and automatic/repeat/stop/explicit-next transition. Rejects truncation of existing notes.");
        add("set_style_drum_mapping",edit,{integer("part",0,4),integer("source",0,127),integer("destination",-1,127)},"Map a source drum note to plugin MIDI note, or -1 to omit. Mapping never guesses the plugin's drum kit.");
        add("get_automation_curve_types",read,{},"Six fixed standard interpolation shapes; curve_amount is reserved at 1. Mute and discrete plugin parameters use steps.");
        page("list_automation_segments",{ref("channel_id",false),integer("target",0,2,false),ref("slot_id",false),str("parameter",false)},"List adjacent stable point IDs and outgoing curve metadata. Channel 0 is master; slot_id selects a VST3 parameter instead.");
        add("get_automation_segment",read,{ref("channel_id",false),integer("target",0,2,false),ref("slot_id",false),str("parameter",false),ref("first_point_id")},"Read one segment by its left point ID. Last points have no outgoing segment.");
        add("set_automation_segment_curve",edit,{ref("channel_id",false),integer("target",0,2,false),ref("slot_id",false),str("parameter",false),ref("first_point_id"),ref("last_point_id"),integer("curve_type",0,5)},"Set only an adjacent segment's shape as one undoable edit. Requires current revision, bridge epoch and request ID. Rejects mute/discrete targets.");
        page("list_automation_targets",{ref("track_id",false),str("target_type",false,32)},"Discover exact opaque target_id values for master, tracks, loaded VST3 parameters and MIDI CC/pitch bend. Values use the reported domain; never guess parameter IDs.");
        out.back().schema["properties"]["offset"].getDynamicObject()->setProperty("maximum",16777216);
        page("list_automation_points",{str("target_id",true,1024),integer("start_tick",0,3840000000.0,false),integer("end_tick",0,3840000000.0,false)},"Read stable point IDs, global song ticks, values and outgoing shapes, including empty lanes. Bounds are inclusive; revision-safe pagination.");
        add("add_automation_point",edit,{str("target_id",true,1024),integer("tick",0,3840000000.0),num("value",-1,16383),integer("curve_type",0,5,false),boolean("enabled",false),boolean("visible",false)},"Insert exactly one point; duplicate ticks fail. Default outgoing shape is Linear. Enables/shows the target lane by default. One Undo step.");
        add("update_automation_point",edit,{str("target_id",true,1024),ref("point_id"),integer("tick",0,3840000000.0,false),num("value",-1,16383,false),integer("curve_type",0,5,false),boolean("enabled",false),boolean("visible",false)},"Patch a stable point ID without replacing other points. Omitted tick/value/shape remain unchanged; reject collisions and discrete nonlinear curves.");
        add("remove_automation_point",edit|destructive,{str("target_id",true,1024),ref("point_id")},"Remove exactly the addressed point, undoably. Requires Edit and Destructive permissions; no other target changes.");
        add("set_automation_points",edit,{str("target_id",true,1024),str("strategy",true,24),integer("start_tick",0,3840000000.0,false),integer("end_tick",0,3840000000.0,false),boolean("enabled",false),boolean("visible",false)},"Atomic insert/update/replace_range, max 128 points. update requires point_id on every record. replace_range requires inclusive bounds and Destructive permission; empty array explicitly clears only that range. One revision and one Undo step.");
        auto pointProps=object({{"point_id",object({{"type","string"},{"pattern","^[1-9][0-9]{0,19}$"}})},{"tick",object({{"type","integer"},{"minimum",0},{"maximum",3840000000.0}})},{"value",object({{"type","number"},{"minimum",-1},{"maximum",16383}})},{"curve_type",object({{"type","integer"},{"minimum",0},{"maximum",5}})}});
        auto pointRequired=array();pointRequired.append("tick");pointRequired.append("value");
        out.back().schema["properties"].getDynamicObject()->setProperty("points",object({{"type","array"},{"maxItems",128},{"items",object({{"type","object"},{"properties",pointProps},{"required",pointRequired},{"additionalProperties",false}})}}));
        out.back().schema["required"].getArray()->add("points");
        page("list_selected_clips",{},"Read the shared Arranger clip selection; revision-safe paging.");
        add("get_clip_editing_info",read,{ref("clip_id"),ref("revision",false)},"Read clip owner, visible/source time, content extent and audio frame metadata without exposing paths.");
        add("move_midi_clip",edit,{ref("clip_id"),ref("track_id"),integer("start_tick",0,3840000000.0)},"Move one regular MIDI clip; preserve source-local notes and controllers.");
        add("move_audio_clip",edit,{ref("clip_id"),ref("track_id"),integer("start_tick",0,3840000000.0)},"Move one audio clip; preserve physical source frames and gain.");
        add("resize_midi_clip",edit,{ref("clip_id"),integer("length_ticks",1,3840000000.0),integer("start_tick",0,3840000000.0,false),integer("source_offset_ticks",0,3840000000.0,false)},"Non-destructive visible MIDI window; preserve hidden notes/events. No implicit looping.");
        add("resize_audio_clip",edit,{ref("clip_id"),integer("length_ticks",1,3840000000.0,false),integer("start_tick",0,3840000000.0,false),integer("source_offset_frames",0,9007199254740991.0,false),integer("length_frames",1,9007199254740991.0,false)},"Non-destructive audio trim, exact source frames or tempo-aware tick length; reject source overruns. No file writes or implicit looping.");
        add("delete_midi_clip",edit|destructive,{ref("clip_id")},"Delete a MIDI clip instance, undoably.");
        add("delete_audio_clip",edit|destructive,{ref("clip_id")},"Delete an audio clip instance; retain the external source file.");
        add("copy_clips",edit,{ids("clip_ids")},"Copy 1..64 regular MIDI/audio clips into the shared in-process clipboard. Does not change project revision/history.");
        add("cut_clips",edit|destructive,{ids("clip_ids")},"Copy and remove 1..64 clips as one atomic Undo step.");
        add("paste_clips",edit,{integer("start_tick",0,3840000000.0),ref("track_id",false)},"Paste snapshots with fresh clip/note/event IDs and relative timing. Optional track anchors original row offsets; otherwise preserve source tracks. All-or-nothing.");
        add("duplicate_clips",edit,{ids("clip_ids")},"Duplicate a group after its common end, preserving relative timing and tracks, as one Undo step.");
        for(auto& entry:out)if(entry.name=="copy_clips" || entry.name=="cut_clips" || entry.name=="duplicate_clips"){entry.schema["required"].getArray()->add("clip_ids");entry.schema["properties"]["clip_ids"].getDynamicObject()->setProperty("maxItems",64);entry.schema["properties"]["clip_ids"].getDynamicObject()->setProperty("minItems",1);}
        add("edit_clips",edit,{},"Atomic 1..64 move/resize/delete records. Delete additionally requires Destructive. Same commands as Arranger gestures; reject incompatible tracks/ranges without partial writes.");
        auto editProperties=object({
            {"clip_id",object({{"type","string"},{"pattern","^[1-9][0-9]{0,19}$"}})},
            {"action",object({{"type","string"},{"maxLength",12}})},
            {"track_id",object({{"type","string"},{"pattern","^[1-9][0-9]{0,19}$"}})}});
        for(const auto* key:{"start_tick","length_ticks","source_offset_ticks","source_offset_frames","length_frames"})editProperties.getDynamicObject()->setProperty(key,object({{"type","integer"},{"minimum",0},{"maximum",juce::String(key).contains("frames")?9007199254740991.0:3840000000.0}}));
        auto editRequired=array();editRequired.append("clip_id");editRequired.append("action");
        out.back().schema["properties"].getDynamicObject()->setProperty("edits",object({{"type","array"},{"minItems",1},{"maxItems",64},{"items",object({{"type","object"},{"properties",editProperties},{"required",editRequired},{"additionalProperties",false}})}}));out.back().schema["required"].getArray()->add("edits");
        add("get_analyzer_capabilities",read,{},"Read analysis methods, uncertainty, processing scope, resource limits and supported options. Never changes the song.");
        for(const auto* name:{"start_audio_analysis","start_midi_analysis","start_combined_analysis"})
        {
            add(name,read,{ref("revision",false),ids("track_ids"),boolean("master",false),boolean("include_tracks",false),boolean("region",false),boolean("include_master_effects",false),boolean("respect_mute_solo",false),boolean("pitch",false),str("path",false,4096),integer("key_root",-1,11,false),boolean("minor",false),integer("timing_mode",0,3,false),integer("grid_ticks",1,3840,false),integer("tolerance_ticks",0,960,false),integer("range_low",0,127,false),integer("range_high",0,127,false)},"Start one asynchronous read-only snapshot analysis. Returns analysis_id; poll status. Never edits project/Undo/revision. External path (audio only) needs External permission and the approved directory. See capabilities for scope and limits.");
            out.back().schema["properties"]["track_ids"].getDynamicObject()->setProperty("maxItems",16);
        }
        add("get_analysis_status",read,{ref("analysis_id")},"Read this client's analysis progress, completion/cancellation/error and source revision. Stale results are explicit.");
        add("get_analysis_summary",read,{ref("analysis_id")},"Read compact measured metrics, key hypotheses and finding counts for this client's report. Musical assessments are suggestions, not definite errors.");
        page("list_analysis_findings",{ref("analysis_id"),str("category",false,32),ref("track_id",false)},"Read bounded findings with traceable track/clip/note IDs, song tick, bar/beat, reasons and confidence. Never returns raw PCM or source paths.");
        add("get_analysis_finding",read,{ref("analysis_id"),ref("finding_id")},"Read one finding, reasoning, uncertainty and optional suggestion. Does not apply the suggestion.");
        add("get_track_audio_metrics",read,{ref("analysis_id"),ref("track_id")},"Read measured audio statistics and compact FFT spectrum. Track 0 is master or the external file; processing explicitly distinguishes pre-master and master-processed stems.");
        page("get_harmony_analysis",{ref("analysis_id")},"Read bounded chord hypotheses including alternatives, inversion bass, confidence and global tick windows. Drums are excluded.");
        page("get_frequency_conflicts",{ref("analysis_id"),ref("track_id",false)},"Read potential spectral overlaps between simultaneously active measured stems. Overlap is not proof of audible masking.");
        add("cancel_analysis",read,{ref("analysis_id")},"Request cancellation of this client's analysis job. No project changes. Permission epoch changes also revoke handles and cancel their jobs.");
        page("get_analysis_series",{ref("analysis_id"),ref("track_id")},"Read bounded compact level/loudness/band-energy and optional monophonic pitch windows. Times are seconds relative to the measured region; summary reports its global start.");
        // Track FX extends the catalog without changing any published input schema.
        page("list_track_fx",{ref("track_id")},"Read the ordered insert chain by stable slot ID, including unavailable placeholders and effective chain latency. Track 0 is not a track.");
        add("get_track_fx",read,{ref("track_id"),ref("slot_id"),ref("revision",false)},"Read one insert's assignment, bypass, stable class identity and actual runtime status.");
        page("list_available_fx_plugins",{str("search",false)},"Read scanner-validated mono/stereo audio effects, with class ID, vendor and availability. Instruments are excluded. Revision refers to the plugin catalog generation.");
        add("add_track_fx",edit,{ref("track_id"),str("plugin_class_id",true,32)},"Append a validated VST3 audio effect asynchronously on the existing graph worker. Returns its new slot ID; poll get_track_fx for actual readiness. One Undo step.");
        add("remove_track_fx",edit|destructive,{ref("track_id"),ref("slot_id")},"Remove one insert and its automation; capture native state for Undo. Other instances retain their IDs.");
        add("replace_track_fx",edit|destructive,{ref("track_id"),ref("slot_id"),str("plugin_class_id",true,32)},"Replace at the same chain position with a fresh instance/slot ID. Old automation is restored only by Undo and cannot address the replacement.");
        add("move_track_fx",edit,{ref("track_id"),ref("slot_id"),integer("index",0,31)},"Move an insert to a zero-based chain index, preserving its instance, state and automation. One Undo step.");
        add("set_track_fx_bypass",edit,{ref("track_id"),ref("slot_id"),boolean("bypass")},"Set latency-preserving host bypass with a 5 ms wet/dry transition; keeps native state and uses the same state as the GUI.");
        page("get_track_fx_parameters",{ref("track_id"),ref("slot_id")},"Read stable VST3 parameter IDs and existing automation target IDs. Values are normalized 0..1, DSP changes use the existing 32-frame quantum. Missing plugins expose stored parameters only.");
        add("get_track_fx_state",read,{ref("track_id"),ref("slot_id"),integer("offset",0,2097152,false),integer("limit",1,4096,false),ref("revision",false)},"Read bounded hex chunks of the last saved host state (component and controller envelope), CRC and size. Read-only; does not invoke native state capture.");
        // Additive DJ registry: all existing descriptors above remain exact.
        auto dj=[&](const char* name,unsigned access,std::initializer_list<Field> fields,const char* description)
        {add(name,access,fields,description);if(access){auto& schema=out.back().schema;schema["properties"].getDynamicObject()->setProperty("expected_dj_revision",object({{"type","string"},{"pattern","^(0|[1-9][0-9]{0,19})$"}}));auto required=schema["required"];required.append("expected_dj_revision");schema.getDynamicObject()->setProperty("required",required);}};
        dj("get_dj_status",read,{},"Actual independent deck, mixer, device routing, buffering and FX readiness. Private paths are redacted outside the approved folder.");
        dj("get_dj_deck",read,{integer("deck",0,1)},"One deck, source position, grid, eight cues and loop; no full waveform arrays.");
        dj("dj_get_recording_status",read,{},"Actual post-master WAV writer state, written frames and errors; cue is excluded.");
        dj("dj_get_workspace_status",read,{},"Asynchronous DJ file operation and separate session dirty state.");
        dj("list_dj_library",read,{integer("offset",0,20000,false),integer("limit",1,64,false),str("search",false,256)},"Bounded title/artist/album/BPM/key-tag rows from allowed library roots only.");
        dj("list_dj_library_roots",read,{},"DJ library folder references within the current local folder grant.");
        dj("list_dj_fx",read,{integer("deck",0,1)},"Up to four inserts per deck, true readiness, host bypass and shared PDC latency.");
        dj("get_dj_fx_parameters",read,{integer("deck",0,1),ref("slot_id"),integer("offset",0,128,false),integer("limit",1,64,false)},"Bounded generic normalized controls; native DSP metadata, no DAW automation edits.");
        dj("set_dj_mode",edit,{boolean("enabled")},"Switch the shared engine safely; refuses active DAW recording and pauses decks on exit.");
        dj("load_dj_deck",edit|external,{integer("deck",0,1),str("path",true,4096)},"Queue a WAV/FLAC/MP3 reference inside the approved folder. Read status for actual decoding readiness.");
        dj("dj_relink_deck",edit|external,{integer("deck",0,1),str("path",true,4096)},"Relink a failed DJ session reference while retaining cues, grid, loop and mixer.");
        dj("dj_play",edit,{integer("deck",0,1)},"Play one prepared deck on an actually running shared audio device.");
        dj("dj_pause",edit,{integer("deck",0,1)},"Pause only the selected independent deck.");
        dj("dj_cue",edit,{integer("deck",0,1)},"Return the selected deck to source zero, paused; exits its loop.");
        dj("dj_seek",edit,{integer("deck",0,1),num("seconds",0,86400)},"Seek the selected source in seconds, rounded to its source sample frame.");
        dj("dj_set_tempo",edit,{integer("deck",0,1),num("speed",.5,2),str("mode",false,24)},"Set varispeed (.5..2) or preserve_pitch (.75..1.5). Genuine worker time stretch preserves pitch within documented limits.");
        dj("dj_set_bpm",edit,{integer("deck",0,1),num("bpm",20,400)},"Manual BPM correction; does not move existing cue positions.");
        dj("dj_set_grid",edit,{integer("deck",0,1),num("first_beat_seconds",-60,86400)},"Set the first beat of a fixed-tempo grid; variable-tempo grids are not supported.");
        dj("dj_set_quantize",edit,{integer("deck",0,1),boolean("enabled")},"Enable source-grid quantization for new cues and loops.");
        dj("dj_set_crossfader",edit,{num("value",0,1),str("curve",false,16)},"Smoothed crossfader; optional linear or equal_power curve, endpoints isolate A/B.");
        dj("dj_set_master",edit,{num("value",0,1.5)},"Smoothed DJ master gain, independent of the saved DAW mixer.");
        dj("dj_set_channel_gain",edit,{integer("deck",0,1),num("value",0,4)},"DJ channel pre-fader gain.");
        dj("dj_set_channel_volume",edit,{integer("deck",0,1),num("value",0,1)},"DJ channel fader; independent prelisten remains available.");
        dj("dj_set_eq",edit,{integer("deck",0,1),integer("band",0,2),num("value",0,4)},"Smoothed low/mid/high linear gain; zero kills that complementary band.");
        dj("dj_set_hot_cue",edit,{integer("deck",0,1),integer("slot",0,7),num("seconds",0,86400),metadataText("name",256),integer("colour",0,4294967295.,false)},"Set one of eight source-frame cues, optional UTF8 name and ARGB color.");
        dj("dj_edit_hot_cue",edit,{integer("deck",0,1),integer("slot",0,7),metadataText("name",256),integer("colour",0,4294967295.,false)},"Rename or recolor an existing cue without moving or requantizing it.");
        dj("dj_delete_hot_cue",edit|destructive,{integer("deck",0,1),integer("slot",0,7)},"Clear one stored hot cue.");
        dj("dj_trigger_hot_cue",edit,{integer("deck",0,1),integer("slot",0,7)},"Trigger a stored cue on actual audio hardware; exits the deck loop.");
        dj("dj_set_loop",edit,{integer("deck",0,1),str("action",true,16),num("in_seconds",0,86400,false),num("out_seconds",0,86400,false),num("beats",.25,32,false),num("factor",.5,2,false),boolean("enabled",false)},"Actions set, in, out, beats, scale, enabled or exit. Required action fields are checked before mutation.");
        dj("dj_set_sync",edit,{integer("slave",0,1),integer("master",0,1),boolean("enabled")},"One-way tempo/beat sync, no cycles. Off retains rate and position.");
        dj("dj_analyze_bpm",edit|external,{integer("deck",0,1)},"Reanalyse an approved source asynchronously; reports confidence and half/double ambiguity.");
        dj("dj_set_routing",edit,{integer("master_pair",0,15),integer("cue_pair",0,15)},"Assign distinct active stereo output pairs. No independent cue is claimed on stereo-only hardware.");
        dj("dj_set_headphone_cue",edit,{integer("deck",0,1),boolean("enabled")},"Select pre-fader/pre-crossfader deck cue on genuinely separate active outputs.");
        dj("dj_set_headphone_volume",edit,{num("value",0,1.5)},"Smoothed independent headphone bus gain.");
        dj("dj_start_recording",edit|external,{str("path",true,4096)},"Create a fresh WAV inside the approved folder and record the actual post-master stereo mix asynchronously. Never overwrites.");
        dj("dj_stop_recording",edit,{},"Stop the DJ WAV writer without blocking the GUI; poll recording status for completion.");
        dj("dj_export_mix",edit|external,{str("source",true,4096),str("path",true,4096),str("format",true,4)},"Convert a completed approved WAV to fresh WAV/FLAC/MP3 with the existing encoders and real high-rate SRC.");
        dj("dj_save_session",edit|external,{str("path",true,4096),boolean("overwrite",false)},"Capture paused native effect state, write separate .odj versions 1/2 asynchronously, including playlists, queue and automix settings. Overwrite additionally requires destructive permission.");
        dj("dj_open_session",edit|external,{str("path",true,4096)},"Parse bounded .odj on worker, recheck all media/library references and permission epoch before paused commit. Dirty DJ replacement requires destructive permission.");
        dj("dj_cancel_job",edit,{},"Cancel this client's pending DJ file operation before commit.");
        dj("dj_add_library_folder",edit|external,{str("path",true,4096)},"Add an approved folder reference and scan asynchronously. Every configured root must be inside the current grant.");
        dj("dj_remove_library_folder",edit,{integer("index",0,63)},"Remove a folder reference only; never deletes media.");
        dj("dj_rescan_library",edit|external,{},"Rescan approved roots with bounded recursion and no junction/symlink traversal.");
        dj("dj_add_fx",edit,{integer("deck",0,1),str("kind",true,12),str("plugin_class_id",false,32)},"Append filter, delay, reverb or a validated catalog vst3 effect. Both decks must be paused; native instances remain independent of DAW inserts.");
        dj("dj_remove_fx",edit|destructive,{integer("deck",0,1),ref("slot_id")},"Remove one DJ insert while both decks are paused.");
        dj("dj_set_fx_parameter",edit,{integer("deck",0,1),ref("slot_id"),str("parameter",true,128),num("value",0,1)},"Set a normalized generic DJ effect parameter through existing RT-safe plugin controls.");
        dj("dj_set_fx_bypass",edit,{integer("deck",0,1),ref("slot_id"),boolean("bypass")},"Latency-preserving smoothed host bypass on the independent DJ instance.");
        dj("dj_set_midi_crossfader",edit,{integer("channel",0,16),integer("controller",-1,127),boolean("reversed",false)},"Prepare shared MIDI CC crossfader mapping; channel 0 omni, controller -1 disabled, no DAW notes or project-format changes.");
        dj("dj_configure_outputs",edit|external,{integer("output_start",0,126),integer("output_channels",1,32)},"Configure active outputs on the existing device service. Only mono/stereo or even multichannel counts are valid; poll actual device readiness.");
        // Phase 4 is additive: the 203 preceding input schemas remain exact.
        dj("list_dj_playlists",read,{integer("offset",0,32,false),integer("limit",1,32,false)},"Page playlist identities and track counts. Private collections are excluded.");
        dj("get_dj_playlist",read,{ref("playlist_id"),integer("offset",0,64,false),integer("limit",1,64,false)},"Read ordered stable entries. Sorting the library never changes playlist order.");
        dj("dj_create_playlist",edit,{str("name",true,256)},"Create an empty named DJ playlist in one undoable owner-thread transaction.");
        dj("dj_rename_playlist",edit,{ref("playlist_id"),str("name",true,256)},"Rename a DJ playlist, preserving stable identities and order; undoable.");
        dj("dj_delete_playlist",edit|destructive,{ref("playlist_id")},"Remove a playlist reference and its entries, never audio files; undoable.");
        dj("dj_duplicate_playlist",edit,{ref("playlist_id"),str("name",true,256)},"Duplicate an approved playlist with fresh stable IDs in one undoable transaction.");
        dj("dj_playlist_add_tracks",edit|external,{ref("playlist_id"),ids("track_ids")},"Append up to 64 approved library track IDs atomically; no changes to source audio.");
        dj("dj_playlist_remove_tracks",edit|destructive,{ref("playlist_id"),ids("entry_ids")},"Remove specified stable entries without deleting files; one Undo step.");
        dj("dj_playlist_move_track",edit,{ref("playlist_id"),ref("entry_id"),integer("index",0,63)},"Move a stable playlist entry to its new index; one Undo step.");
        dj("get_dj_automix_queue",read,{integer("offset",0,64,false),integer("limit",1,64,false)},"Read a bounded ordered automix queue, current cursor and selected transition plan.");
        dj("dj_edit_automix_queue",edit|external,{str("action",true,16),ref("playlist_id",false),ids("track_ids"),ref("entry_id",false),integer("index",0,63,false)},"Actions add library track_ids, replace from playlist_id, move/next/remove entry_id, or clear. Removing/replacing additionally requires Destructive. All are undoable.");
        dj("get_dj_automix_status",read,{},"Read actual controller state, progress, deck, completed transitions and redacted current/next tracks; never initiates playback.");
        dj("get_dj_automix_settings",read,{},"Read stored profile, beat/second length, tempo limit and optional synchronization/energy preferences.");
        dj("dj_set_automix_settings",edit,{str("profile",false,24),integer("beats",4,32,false),num("seconds",.1,120,false),boolean("seconds_mode",false),num("tempo_limit",0,.25,false),boolean("match_tempo",false),boolean("beat_sync",false),boolean("match_energy",false)},"Patch automix settings atomically and undoably. Profiles simple_fade, beatmatch, outro_intro, loop, energy. Beat lengths 4/8/16/32. Active plans must be paused first.");
        dj("dj_start_automix",edit|external,{},"Explicitly start the approved queue using the existing decks, real shared device, asynchronous analysis and audio-clock crossfader. Refuses manually occupied decks.");
        dj("dj_pause_automix",edit,{},"Pause the automix and its owned deck transports; retains positions and fader.");
        dj("dj_resume_automix",edit|external,{},"Explicitly resume a paused unchanged owned mix after rechecking all media permissions.");
        dj("dj_stop_automix",edit,{},"Stop automation and freeze the fader. Existing deck playback stays under manual control.");
        dj("dj_skip_automix_next",edit|destructive,{},"Skip the next queue entry and prepare the following approved file; refuses during an active fade.");
        dj("dj_take_over_automix",edit,{},"Immediately relinquish automation without changing deck playback or jumping the crossfader.");
        dj("get_dj_mix_suggestions",read,{integer("offset",0,8,false),integer("limit",1,8,false)},"Read scored bounded suggestions, measured source times, effective duration/ratio and fallback reasons. Confidence is no musical quality guarantee.");
        dj("get_dj_planned_transition",read,{},"Read the selected transition with actual source positions, effective profile, confidence, speed and bounded energy attenuation.");
        dj("dj_undo_library_edit",edit,{},"Undo one persistent DJ collection/settings transaction after validating restored paths. DAW Undo history is independent.");
        dj("dj_redo_library_edit",edit,{},"Redo one persistent DJ collection/settings transaction after validating restored paths.");
        dj("list_dj_filtered_tracks",read,{integer("offset",0,20000,false),integer("limit",1,64,false),str("search",false,256),str("genre",false,256),str("key",false,32),num("min_bpm",0,400,false),num("max_bpm",0,400,false),boolean("analyzed",false)},"Filter approved library rows by genre, key, BPM bounds and analysis reliability. Plain text search remains available through list_dj_library.");
        for(std::size_t n=203;n<out.size();++n)for(const auto* key:{"track_ids","entry_ids"})if(out[n].schema["properties"].hasProperty(key))out[n].schema["properties"][key].getDynamicObject()->setProperty("maxItems",64);
        // Phase 5: append only. The 228 previously published input schemas stay exact.
        page("get_soundfont_editor",{str("section",false,32),ref("editor_revision",false),ref("instrument_id",false)},"Shared standalone SoundFont editor. Sections status/project/samples/instruments/presets/zones/inspection/inspection_samples/inspection_presets/inspection_zones. Paged metadata only, never PCM. Private project origins are protected by the approved folder.");
        add("edit_soundfont_editor",edit,{ref("expected_editor_revision"),str("scope",true,16),str("action",true,16),ref("id",false),ref("instrument_id",false),ref("sample_id",false),metadataText("name",256),metadataText("author",256),metadataText("description",4096),boolean("discard",false),boolean("remove_references",false),ids("instrument_ids"),integer("index",0,2047,false),integer("bank",0,128,false),integer("program",0,127,false),boolean("enabled",false),integer("key_low",0,127,false),integer("key_high",0,127,false),integer("velocity_low",0,127,false),integer("velocity_high",0,127,false),integer("root_key",0,127,false),integer("coarse_tune",-120,120,false),integer("fine_tune",-99,99,false),integer("attenuation",0,1440,false),integer("pan",-500,500,false),integer("start",0,9007199254740991.0,false),integer("end",0,9007199254740991.0,false),integer("loop_start",0,9007199254740991.0,false),integer("loop_end",0,9007199254740991.0,false),integer("loop_mode",0,3,false),integer("delay",-12000,5000,false),integer("attack",-12000,8000,false),integer("hold",-12000,5000,false),integer("decay",-12000,8000,false),integer("sustain",0,1440,false),integer("release",-12000,8000,false)},"Same undoable SoundFont edits as GUI. scope project: new/metadata/undo/redo/return; instrument: put/delete/duplicate; preset: put/delete/duplicate; zone: put/delete/duplicate/move; sample: rename/delete/purge. ID 0 creates. Put patches existing fields, preset instrument_ids assigns instruments. Destructive permission for delete/purge and explicit dirty discard. Frame end/loop_end are exclusive; envelope times are SF2 timecents. No MIDI capture or preview ownership changes.");
        {auto props=object({{"kind",object({{"type","integer"},{"minimum",0},{"maximum",60}})},{"amount",object({{"type","integer"},{"minimum",-32768},{"maximum",32767}})}});auto req=array();req.append("kind");req.append("amount");out.back().schema["properties"].getDynamicObject()->setProperty("generators",object({{"type","array"},{"maxItems",64},{"items",object({{"type","object"},{"properties",props},{"required",req},{"additionalProperties",false}})}}));}
        add("soundfont_file",edit|external,{ref("expected_editor_revision"),str("action",true,16),str("path",false,4096),ref("instrument_id",false),boolean("discard",false),boolean("overwrite",false)},"One cancellable shared SoundFont worker. Actions open/save (.odsfproj), export (.sf2), inspect (read-only .sf2/.sf3), import_font (editable SF2/SF3 copy preserving foreign HYDRA data), import (audio sample), cancel (only this client's job). Returns job_id; read editor status for completion. Paths and origins must be within the grant. Never replaces files unless overwrite is explicit and Destructive is granted; dirty open needs explicit discard and Destructive. Commit rechecks owner epoch and revisions.");
        add("edit_arranger_part",edit,{str("action",true,16),integer("part",0,15,false),integer("index",0,15,false),metadataText("name",256),integer("role",0,5,false),boolean("enabled",false),integer("channel",0,16,false),num("volume",0,2,false),num("pan",-1,1,false),integer("bank",0,16383,false),integer("program",0,127,false),integer("register",0,127,false),integer("low",0,127,false),integer("high",0,127,false),metadataText("instrument_hint",256),integer("section",0,7,false),integer("target",-1,15,false),integer("velocity_percent",1,200,false),integer("source_key",0,127,false),integer("destination_key",0,127,false)},"Shared dynamic arranger command, 1..16 parts: add/remove/duplicate/move/update, route (section enabled/target/channel/velocity), drum_map. Remove needs Destructive. Roles drums/bass/chord/pad/phrase/melodic = 0..5. Returns created track ID; existing track instrument tools assign SF/Sampler/VST. Reorders all eight section patterns and routes atomically, one Undo step.");
        page("get_dynamic_style_pattern",{integer("part",0,15),integer("section",0,7)},"Existing revision-safe style pattern reader extended to dynamic part indices, without changing the old five-part input schema.");
        add("edit_dynamic_style_pattern",edit,{str("action",true,16),integer("part",0,15),integer("section",0,7),ref("note_id",false),integer("tick",0,122879,false),integer("length",1,122880,false),integer("degree",0,6,false),integer("octave",-8,8,false),integer("velocity",1,127,false),integer("chromatic",-127,127,false),integer("source_part",0,15,false),integer("source_section",0,7,false),integer("grid",1,3840,false),ref("clip_id",false),integer("reference_midi",0,127,false),integer("chord_type",0,8,false),boolean("allow_chromatic",false)},"Existing style-pattern engine for all dynamic parts. Actions add/update/remove/replace/clear/duplicate/quantize/import. Stable note IDs; replace/clear/duplicate/import require Destructive when the addressed pattern contains notes. Remove always requires Destructive. All mutations use common DAW revision/history.");
        {auto props=object({});for(const auto* key:{"tick","length","degree","octave","velocity","chromatic"})props.getDynamicObject()->setProperty(key,out.back().schema["properties"][key]);auto req=array();for(const auto* key:{"tick","length","degree","octave","velocity","chromatic"})req.append(key);out.back().schema["properties"].getDynamicObject()->setProperty("notes",object({{"type","array"},{"maxItems",512},{"items",object({{"type","object"},{"properties",props},{"required",req},{"additionalProperties",false}})}}));}
        dj("dj_save_playlist",edit|external,{ref("playlist_id"),str("path",true,4096),boolean("overwrite",false)},"Save a whole approved playlist independently as versioned .odplaylist. Same worker/checkpoint as GUI. Default no overwrite; explicit overwrite requires Destructive. Poll dj_get_workspace_status.");
        dj("dj_open_playlist",edit|external,{str("path",true,4096)},"Open an independent .odplaylist as a fresh undoable playlist. Revalidate all referenced paths, epoch and DJ revision at commit. Does not fill queue/start playback; use existing dj_edit_automix_queue replace then dj_start_automix. Poll workspace status for playlist_id.");
        dj("dj_reset_deck_meters",edit,{integer("deck",0,1)},"Clear this deck's actual pre-fader stereo peak-hold/clip memory on the next audio block. Meter samples do not dirty the DAW or DJ data history.");
        page("list_approved_directories",{},"Read session-only approved local directories. Requires Read and External, never grants access. UNC, mapped network drives and reparse points are refused.");
        add("get_submix_group",read,{ref("group_id")},"Read one submix bus, colour, mixer state and actual stable member IDs. Discover groups with list_tracks (kind submix). FX and automation use this same group ID.");
        add("create_submix_group",edit,{str("name",true,128),integer("colour",4278190080.,4294967295.,false),integer("index",0,255,false),ids("track_ids",60)},"Atomically create a Unicode-named bus, optional opaque ARGB colour, root sibling position and initial MIDI/audio members. One revision/Undo step; invalid members reject the entire operation.");
        add("update_submix_group",edit,{ref("group_id"),str("name",false,128),integer("colour",4278190080.,4294967295.,false),integer("index",0,255,false),num("volume",0,2,false),num("pan",-1,1,false),boolean("mute",false),boolean("solo",false)},"Atomically patch bus configuration in one Undo step. Membership uses existing edit_submix assign (group_id 0 detaches); FX and automation tools accept the bus ID. edit_submix dissolve protects existing bus processing; remove explicitly discards bus FX/automation. Both retain every member and require Destructive.");
        add("edit_submix",edit,{str("action",true,16),ref("track_id",false),ref("group_id",false),str("name",false,128),boolean("collapsed",false),integer("index",0,255,false)},"One-level audio submix groups. Actions create (name), assign (track_id, group_id; 0 = master), collapse (group_id, collapsed), move (track_id, sibling index), dissolve (group_id; refuse bus FX/automation), remove (group_id; explicitly discard bus FX/automation); both retain children and require Destructive. Read via list_tracks/get_track. Existing mixer, automation and FX tools accept group IDs. Uses common revision, epoch, request ID and writer lease.");
        add("list_cluster_jobs",read,{integer("offset",0,64,false),integer("limit",1,16,false)},"Read bounded offline C2 job status pages; no trust or network configuration changes.");
        add("get_cluster_job",read,{str("job_id",true,32)},"Read one job owned by this client and permission epoch.");
        add("get_cluster_worker_capabilities",read,{},"Read authenticated paired offline worker capabilities, slots and budgets; never grants trust.");
        add("submit_cluster_analysis",edit|external,{str("path",true,4096),str("execution",true,6),str("worker_id",false,32),boolean("pitch",false),integer("timeout_seconds",1,300,false),integer("priority",-10,10,false)},"Analyze one approved local audio file with the existing analyzer. execution: local, auto or worker; worker requires worker_id. Auto may fall back locally. No project edits or output overwrite.");
        add("submit_cluster_render",edit|external,{str("path",true,4096),str("execution",true,6),str("worker_id",false,32),str("format",true,4),str("encoding",true,7),integer("sample_rate",44100,96000),integer("channels",1,2),boolean("region"),num("tail_seconds",0,60),integer("timeout_seconds",1,300,false),integer("priority",-10,10,false)},"Render an approved saved .opendaw snapshot with all approved SoundFont/sample dependencies. Explicit WAV/FLAC, pcm16/pcm24/float32, rate, channels, range and tail. Unsupported plugins/shared FX reject distribution. Result stays in private staging.");
        add("cancel_cluster_job",edit,{str("job_id",true,32)},"Cancel this client's offline job and its isolated computation; late results are rejected.");
        add("get_cluster_job_result",read,{str("job_id",true,32)},"Read a completed independently validated result description/metrics for this client; no arbitrary worker path is accepted.");
        add("retry_cluster_job_locally",edit|external,{str("job_id",true,32)},"Retry a failed/cancelled/lost job locally with a fresh ID and staging destination, preserving existing exports.");
        #include "C39ToolDefinitions.inc"
#include "C310ToolDefinitions.inc"
#include "Hotfix2ToolDefinitions.inc"
        add("get_metronome",read,{},"Read owner metronome enabled/local output state. Count-in is not implemented. May be read through host_gateway_read.");
        add("set_metronome",edit,{boolean("enabled")},"Set actual owner metronome without changing the song revision. Remote use: host_gateway_call with owner confirmation.");
        add("set_metronome_output",edit,{boolean("local")},"Explicitly permit or mute click on this owner hardware output. Never sends click over cluster audio or exports. Remote use: host_gateway_call.");
        add("start_midi_audio_diagnosis",read,{num("start_tick",0,3840000000.0,false),num("seconds",.1,30,false)},"Start one bounded read-only detached MIDI/audio signal diagnosis. No project/assignment changes, user files or live playback. Reports actual instrument/pre-insert/post-insert/mixer/master measurements and bank/program conflicts. Default 5 seconds. Poll get_analysis_status, then get_midi_audio_diagnosis; cancel_analysis cancels the private job.");
        add("get_midi_audio_diagnosis",read,{ref("analysis_id"),integer("offset",0,256,false),integer("limit",1,16,false)},"Read a bounded page of this client's signal diagnosis and current physical audio-device status separately. Offline audio does not prove hardware audibility.");
        add("kontakt8_find_plugin",read,{},"Find the validated Native Instruments Kontakt 8 instrument class on this host.");
        add("kontakt8_attach",edit,{ref("track_id")},"Attach Kontakt 8 to an existing empty MIDI instrument slot, or reuse the verified Kontakt 8 slot. Poll kontakt8_get_status.");
        add("kontakt8_get_status",read,{ref("track_id")},"Inspect the local Kontakt 8 slot and last content confirmed through the Kontakt Lua API.");
        add("kontakt8_search_instruments",read,{str("root",true,4096),str("query",false,128),str("library",false,128),str("category",false,64),integer("offset",0,5000,false),integer("limit",1,32,false),boolean("refresh",false)},"Scan approved local Kontakt library files on a background worker; poll when scanning. Filesystem availability does not verify licenses.");
        add("kontakt8_list_snapshots",read,{str("instrument_id",true,32),str("query",false,128),integer("offset",0,30000,false),integer("limit",1,32,false)},"List on-disk Kontakt snapshots whose folder identifies the selected instrument.");
        add("kontakt8_prepare_load",edit,{ref("track_id"),str("instrument_id",true,32),str("snapshot_id",false,32),boolean("snapshot_only",false)},"Prepare a fixed Kontakt 8 Lua request and open the verified local editor. A user must run the generated script. Does not report the instrument loaded.");
        add("kontakt8_finish_load",edit,{ref("track_id"),str("operation_id",true,32)},"Verify the instrument reported by Kontakt from the staged operation and capture the target plugin state into the project.");
        page("list_vst3_instruments",{str("query",false),str("vendor",false),str("class_id",false,32),str("plugin_key",false,256),str("version",false,64),str("kind",false,12),str("category",false,128),boolean("installed",false),boolean("available",false)},"Search the local scanner catalog by name, vendor, stable identity, kind, category and availability. Defaults to instruments. Revision is the catalog generation.");
        add("attach_vst3_instrument",edit,{ref("track_id"),str("plugin_key",true,256),str("class_id",true,32),str("version",true,64)},"Attach one exact scanner entry to an existing empty MIDI instrument slot, or reuse the matching instance. Never replaces an assigned instrument.");
        add("get_vst3_capabilities",read,{ref("track_id"),ref("slot_id")},"Inspect the live local VST3 instrument, available host programs, native editor and state support. Returns an instance ID for writes.");
        add("list_vst3_programs",read,{ref("track_id"),ref("slot_id"),str("query",false),integer("offset",0,2048,false),integer("limit",1,32,false)},"List named programs exposed by the active JUCE VST3 program selector. Program indices are zero-based.");
        add("search_vst3_presets",read,{str("root",true,4096),str("class_id",true,32),str("query",false),str("category",false),integer("offset",0,4096,false),integer("limit",1,32,false),boolean("refresh",false)},"Search approved local VST3 preset files in the background. Use refresh once, then poll the same root and class. Categories come from file metadata.");
        add("get_vst3_preset_info",read,{str("preset_id",true,32)},"Read a matching entry and validate a bounded immutable file snapshot in the background. Poll to ready before using its preset token.");
        add("load_vst3_program",edit,{ref("track_id"),ref("slot_id"),ref("instance_id"),integer("program_index",0,2047)},"Apply and verify a named VST3 program on the specified active instance while stopped. Captures state in an undoable project edit.");
        add("load_vst3_preset",edit|external,{ref("track_id"),ref("slot_id"),ref("instance_id"),str("preset_token",true,32)},"Load a class-compatible validated file snapshot obtained with get_vst3_preset_info while stopped. Captures state and reports the limits of preset identity verification.");
        add("get_vst3_current_preset",read,{ref("track_id"),ref("slot_id")},"Read the current named program when exposed and compare native state with the state stored in the project. Does not infer internal browser or file preset names.");
        add(getEditorFrameTool,read,{str("operation_id",true,64),ref("after_frame_id",false)},"Read a fresh JPEG as MCP image content from this session's approved local or cluster plugin editor. Optional after_frame_id waits for a newer frame by polling. Logical dimensions are input coordinates. Requires a writable authorized session and window approval.");
        add(mcpAccessPingTool, read, {}, "Explicitly ask the local OpenDAW user for MCP access. Opens the KI / MCP permissions dialog without granting access or editing the project. When the local bridge is disabled, enable it in the dialog and send the tool again to register the session. Use only on request, never as a periodic keep-alive.");
        add("set_auto_stop_at_out",edit,{boolean("enabled")},"Persist automatic stop at OUT during linear arranger playback. OUT defaults to the end of the song content when no marker is saved. Read the setting with get_transport.");
        add("close_project",edit|destructive,{},"Close the current song and return to an empty project. A clean local song needs normal edit permission. Unsaved changes require explicit discard approval.");
        add("save_project_copy",edit|external,{str("path",true,4096)},"Save a copy of the song to a new approved .opendaw path without changing the open project's path or saved revision. Poll get_operation.");
        add("get_project_path",read,{},"Read the current project's file path if it is in a directory approved for this client's file access.");
        add("list_sample_libraries",read,{},"List user-approved local directories available to this file-authorized session.");
        add("get_sample_library_info",read,{ref("library_id")},"Inspect one approved local sample library.");
        add("get_sample_index_status",read,{},"Poll the state and progress of this client's latest sample scan or analysis.");
        add("scan_sample_library",edit,{ref("library_id")},"Refresh the local sample index recursively. Existing analyzed rows keep their analysis while the underlying file is unchanged.");
        add("cancel_sample_scan",edit,{},"Cancel this client's active sample scan or analysis.");
        add("search_samples",read,{ref("library_id"),str("query",false,256),str("format",false,16),str("category",false,32),integer("offset",0,2000000,false),integer("limit",1,64,false)},"Search indexed file names and folders with optional format and estimated category filters. Results are paginated.");
        add("get_sample_info",read,{ref("library_id"),ref("sample_id")},"Read one indexed sample including its approved source path and measured metadata when available.");
        add("analyze_sample",edit,{ref("library_id"),ref("sample_id")},"Queue decoded format metadata, peak and RMS analysis for one sample. Poll get_sample_index_status and then read get_sample_info.");
        add("get_sampler_info",read,{ref("track_id")},"Inspect the native sampler's mapping, voice limit, and most recent graph readiness for one MIDI track.");
        page("list_sampler_zones",{ref("track_id")},"List native sampler zones, with absolute MIDI notes and source-frame loop boundaries.");
        add("assign_sampler_instrument",edit,{ref("track_id")},"Insert an empty native sampler on a MIDI track with no SoundFont or VST3 instrument. An existing native sampler is retained.");
        add("set_sampler_settings",edit,{ref("track_id"),integer("voices",1,64,false),boolean("drumkit",false),str("overlap",false,16)},"Patch native sampler polyphony and mapping. Overlap is layer, round_robin, or exclusive.");
        add("load_sampler_sample",edit|external,{ref("track_id"),str("path",true,4096),ref("zone_id",false),integer("note",0,127,false),boolean("one_shot",false)},"Load a sample into a new zone, or replace a named zone. An optional MIDI note maps the new sample to that note. Poll get_operation.");
        add("load_sampler_samples",edit|external,{ref("track_id"),Field{"paths","array",true},integer("first_note",0,127,false),boolean("one_shot",false)},"Load multiple approved samples as one undoable zone edit. Optional first_note maps successive paths to consecutive MIDI notes. Poll get_operation.");
        out.back().schema["properties"].getDynamicObject()->setProperty("paths",object({{"type","array"},{"minItems",1},{"maxItems",32},
            {"items",object({{"type","string"},{"minLength",1},{"maxLength",4096}})}}));
        add("update_sampler_zone",edit,{ref("track_id"),ref("zone_id"),integer("root_note",0,127,false),
            integer("key_low",0,127,false),integer("key_high",0,127,false),integer("velocity_low",1,127,false),
            integer("velocity_high",1,127,false),integer("transpose",-48,48,false),num("fine_tune",-100,100,false),
            num("gain",0,2,false),num("pan",-1,1,false),boolean("one_shot",false),boolean("loop",false),
            ref("loop_start",false),ref("loop_end",false),integer("round_robin_group",0,32,false),
            integer("variant",0,127,false),integer("priority",-128,127,false),integer("choke_group",0,127,false),boolean("enabled",false)},
            "Patch a zone atomically. Gain is linear, pan is -1 to 1, fine tune is cents, loop frames are unsigned IDs with an exclusive end.");
        add("duplicate_sampler_zone",edit,{ref("track_id"),ref("zone_id")},"Duplicate a zone with a fresh ID. The copy starts disabled for safe mapping.");
        add("delete_sampler_zone",edit,{ref("track_id"),ref("zone_id")},"Delete an undoable native sampler zone while leaving its source file intact.");
        page("list_sampler_presets",{},"Read the current app-managed sampler preset catalog.");
        add("refresh_sampler_presets",edit,{},"Refresh the app-managed preset catalog in the background. Poll get_sampler_preset_status.");
        add("save_sampler_preset",edit,{ref("track_id"),str("name")},"Save the assigned sampler as a new app-managed preset. Poll get_sampler_preset_status.");
        add("get_sampler_preset_status",read,{},"Poll the caller's last app-managed sampler preset operation.");
        add("soundfont_import_samples",edit|external,{ref("expected_editor_revision"),Field{"paths","array",true},
            ref("instrument_id",false),integer("first_note",0,127,false)},
            "Import approved audio files into the GUI SoundFont editor in one undo step. Optional first_note maps successive files to consecutive MIDI notes. Poll get_soundfont_editor.");
        out.back().schema["properties"].getDynamicObject()->setProperty("paths",object({{"type","array"},{"minItems",1},{"maxItems",32},
            {"items",object({{"type","string"},{"minLength",1},{"maxLength",4096}})}}));
        add("soundfont_editor_preview",edit,{ref("expected_editor_revision"),str("action",true,16),ref("preset_id",false),
            integer("note",0,127,false),integer("velocity",1,127,false),integer("channel",1,16,false)},
            "Prepare a preset, send note_on or note_off, send all_notes_off or stop. Preview shares the GUI audio engine and does not edit the song.");
        add("retry_plugin_slot",edit,{ref("slot_id")},
            "Retry the last failed preparation for one assigned local VST3 slot. The project assignment remains the same. Read get_track for status and the native operation ID.");
        add("stop_isolated_plugin",edit,{ref("slot_id")},
            "Request a controlled stop of the isolated local process for this slot. The assignment and saved state are preserved. Read get_track for status and use retry_plugin_slot to restart.");
        const auto constraint=[&](const char* name,std::initializer_list<const char*> values)
        {
            auto list=array();
            for(const auto* value:values) list.append(value);
            out.back().schema["properties"][name].getDynamicObject()->setProperty("enum",list);
        };
        add("get_cpu_topology",read,{},"Read CPU topology and process-visible limits from the local audio engine.");
        add("get_dsp_engine_status",read,{},"Read requested and active DSP modes and worker counts, transport state and device timing.");
        add("get_dsp_settings",read,{},"Read the shared profile DSP settings, effective worker counts and DSP settings revision.");
        add("get_dsp_worker_status",read,{integer("worker_id",1,32,false)},"Read active-pool worker states, utilization and processing times. Worker IDs are generation-local, not CPU IDs.");
        add("get_dsp_performance",read,{},"Read shared rolling callback quantiles, worker and driver counters. A new measurement needs callback samples.");
        add("get_dsp_graph_info",read,{integer("offset",0,65536,false),integer("limit",1,32,false),ref("graph_version",false),
            integer("node_id",0,65535,false),str("edge_type",false,16)},"Page through prepared DSP graph nodes or the full dependencies of one node. Pin graph_version when continuing.");
        constraint("edge_type",{"audio","prerequisite"});
        add("get_dsp_diagnostics",read,{integer("offset",0,64,false),integer("limit",1,32,false),ref("history_version",false)},
            "Read DSP warnings and a bounded sampled history. Native VST3 state-lock conflicts are reported when observed.");
        add("get_dsp_mode_transition_status",read,{ref("operation_id",false)},"Check current or recent DSP operation status. Poll until the result is terminal.");
        const auto revision=ref("expected_dsp_revision");
        const auto scope=str("scope",true,8);
        const auto workers=integer("worker_count",1,32);
        add("set_dsp_processing_mode",edit,{revision,scope,str("mode",true,6),boolean("allow_live_change",false)},
            "Request a processing mode for realtime or offline. Requires exact approval in the DAW. Realtime activation can be deferred.");
        constraint("scope",{"realtime","offline"});
        constraint("mode",{"SERIAL","AUTO","MANUAL"});
        add("set_dsp_worker_count",edit,{revision,scope,workers},
            "Set the manual worker count for one scope, within the engine limit. Does not select MANUAL mode. Requires exact local approval.");
        constraint("scope",{"realtime","offline"});
        add("set_dsp_category_enabled",edit,{revision,str("category",true,12),boolean("enabled")},
            "Change eligibility for one DSP category at a safe boundary. Requires exact approval in the DAW.");
        constraint("category",{"audio_tracks","sampler","soundfont","vsti","vst_fx"});
        add("set_dsp_settings",edit,{revision,str("realtime_mode",false,6),str("offline_mode",false,6),
            integer("realtime_workers",1,32,false),integer("offline_workers",1,32,false),
            boolean("audio_tracks",false),boolean("sampler",false),boolean("soundfont",false),boolean("vsti",false),
            boolean("vst_fx",false),boolean("allow_live_change",false)},
            "Validate and atomically persist one DSP settings patch. Requires exact local approval. Poll a pending activation by operation_id.");
        constraint("realtime_mode",{"SERIAL","AUTO","MANUAL"});
        constraint("offline_mode",{"SERIAL","AUTO","MANUAL"});
        add("reset_dsp_performance_counters",edit,{},"Start a new DSP measurement generation and clear sampled warnings. Requires exact local approval.");
        return out;
    }();return result;
}
const Tool* tool(const juce::String& name){for(const auto& t:tools())if(t.name==name)return &t;return nullptr;}
namespace
{
bool deletionAction(const Json& value,int depth=0)
{
    if(depth>16)return true;
    if(const auto* object=value.getDynamicObject())for(const auto& p:object->getProperties())
    {
        const auto key=p.name.toString(),action=p.value.toString();
        if((key=="action" || key=="op" || key=="operation") && (action=="delete" || action=="remove" || action=="dissolve" || action=="clear"))return true;
        if((p.value.isObject() || p.value.isArray()) && deletionAction(p.value,depth+1))return true;
    }
    if(value.isArray())for(const auto& row:*value.getArray())if(deletionAction(row,depth+1))return true;
    return false;
}
}
bool soundFontAssignment(const juce::String& name)
{return name=="assign_soundfont_instrument" || name=="soundfont_assign_to_track" || name=="set_arranger_part_instrument";}
unsigned effectiveToolAccess(const Tool& definition,const Json& arguments,bool instrumentEditing)
{
    auto access=definition.access;if(!access)return access;
    // Keep the 396 published definitions immutable. Only a separately granted
    // instrument capability can narrow runtime access for these ID/hash tools.
    // They accept no filesystem path, installation or security operation.
    if(instrumentEditing && soundFontAssignment(definition.name))access&=~destructive;
    if(definition.name=="host_gateway_call")
    {
        const auto* child=tool(arguments["tool_name"].toString());
        if(child && !child->name.startsWith("host_gateway_") && child->name!="cluster_get_gateway_status")access|=effectiveToolAccess(*child,arguments["arguments"],instrumentEditing);
        else access|=destructive|external;
    }
    if(deletionAction(arguments))access|=destructive;
    return access;
}
juce::String validate(const Tool& t,const Json& args)
{
    if(!args.getDynamicObject())return "arguments must be an object";
    const auto properties=t.schema["properties"];
    if(t.schema["required"].isArray())for(const auto& key:*t.schema["required"].getArray())if(!args.hasProperty(key.toString()))return "missing parameter: "+key.toString();
    for(const auto& p:args.getDynamicObject()->getProperties())
    {
        const auto key=p.name.toString();if(!properties.hasProperty(key)){if(bool(t.schema["additionalProperties"]))continue;return "unknown parameter: "+key;}
        const auto rule=properties[p.name];const auto type=rule["type"].toString();const auto& v=p.value;
        if(rule["enum"].isArray() && std::none_of(rule["enum"].getArray()->begin(),rule["enum"].getArray()->end(),[&](const auto& allowed){return allowed==v;}))return "invalid enum: "+key;
        if(type=="object")
        {const Tool nested{"object","",0,rule};const auto error=validate(nested,v);if(error.isNotEmpty())return key+": "+error;}
        else if(type=="string")
        {
            const auto byteLimit=std::max(4096,int(rule["maxLength"]));
            if(!v.isString()||v.toString().containsChar(0)||v.toString().getNumBytesAsUTF8()>std::size_t(byteLimit))return "invalid string: "+key;
            if(rule.hasProperty("pattern")){std::uint64_t n;if(!unsignedId(v,n) || (rule["pattern"].toString()=="^[1-9][0-9]{0,19}$" && !n))return "invalid unsigned decimal ID: "+key;}
            else if(v.toString().length()<int(rule["minLength"])||v.toString().length()>int(rule["maxLength"]))return "string length: "+key;
        }
        else if(type=="boolean"){if(!v.isBool())return "invalid boolean: "+key;}
        else if(type=="array")
        {
            if(!v.isArray() || v.size()>int(rule["maxItems"]) || rule.hasProperty("minItems") && v.size()<int(rule["minItems"]))return "invalid array: "+key;
            if(rule["items"]["type"].toString()=="object"){
                const Tool nested{"style_note","",0,rule["items"]};
                for(const auto& item:*v.getArray()){const auto error=validate(nested,item);if(error.isNotEmpty())return key+": "+error;}
                continue;
            }
            const auto items=rule["items"];
            if(items["type"].toString()=="string" && !items.hasProperty("pattern"))
            {
                for(const auto& item:*v.getArray())
                {
                    if(!item.isString())return "invalid string item: "+key;
                    const auto value=item.toString();
                    if(value.containsChar(0) || value.length()<int(items["minLength"])
                        || value.getNumBytesAsUTF8()>std::size_t(int(items["maxLength"])))
                        return "invalid string item: "+key;
                }
                continue;
            }
            std::vector<std::uint64_t> seen;for(const auto& item:*v.getArray()){std::uint64_t value;if(!unsignedId(item,value) || !value || std::find(seen.begin(),seen.end(),value)!=seen.end())return "invalid/duplicate ID: "+key;seen.push_back(value);}
        }
        else
        {
            if(!(v.isInt()||v.isInt64()||v.isDouble()))return "invalid number: "+key;
            const double n=v;if(!std::isfinite(n)||n<double(rule["minimum"])||n>double(rule["maximum"])||(type=="integer"&&std::floor(n)!=n))return "number out of range: "+key;
        }
    }
    return {};
}

namespace
{
Json dspOutputSchema(const juce::String& name)
{
    auto properties=object({});
    auto add=[&](const char* type,std::initializer_list<const char*> names,bool nullable=false)
    {
        auto types=array();
        if(nullable){types.append(type);types.append("null");}
        for(const auto* field:names)
            properties.getDynamicObject()->setProperty(field,object({{"type",nullable?types:Json(type)}}));
    };
    if(name=="get_cpu_topology")
    {
        add("string",{"cpu_model"},true);
        add("integer",{"physical_cores","logical_processors","processor_groups","available_cores",
            "available_logical_processors","available_processor_groups"},true);
        add("integer",{"realtime_worker_limit","offline_worker_limit"});
    }
    else if(name=="get_dsp_engine_status")
    {
        add("string",{"requested_mode","active_mode","change","offline_mode","last_stop_reason","active_graph_revision","settings_revision"});
        add("integer",{"active_realtime_workers","offline_estimated_workers"});
        add("integer",{"offline_effective_workers","buffer_frames"},true);
        add("boolean",{"offline_export_running","playing","device_running"});
        add("number",{"sample_rate_hz","callback_budget_us"},true);
    }
    else if(name=="get_dsp_settings")
    {
        add("string",{"settings_revision","preference_state"});
        add("object",{"saved_configuration"},true);
        add("object",{"realtime","offline","categories"});
        add("boolean",{"allow_live_change"});
    }
    else if(name=="get_dsp_worker_status")
    {
        add("string",{"pool_generation","sampled_at_us"});
        add("integer",{"effective_workers"});
        add("array",{"workers"});
    }
    else if(name=="get_dsp_performance")
    {
        add("string",{"measurement_generation","pool_generation","sampled_at_us","callbacks_since_reset","callback_deadlines",
            "worker_deadlines","discarded_node_frames","muted_frames","processed_nodes","parallel_starts","lost_samples"});
        add("string",{"first_callback_us","last_callback_us","driver_dropouts"},true);
        add("integer",{"window_ms","sample_count"});
        add("number",{"callback_load_percent","mean_callback_us","callback_budget_us","p50_us","p95_us","p99_us","max_callback_us"},true);
    }
    else if(name=="get_dsp_graph_info")
    {
        add("string",{"graph_version","graph_revision","active_graph_revision","edge_type"});
        add("boolean",{"same_project_revision_as_active"});
        add("integer",{"node_count","dependency_groups","parallel_eligible_nodes","largest_worker_group","node_id"});
        add("integer",{"next_offset"},true);
        add("array",{"items"});
    }
    else if(name=="get_dsp_diagnostics")
    {
        add("string",{"measurement_generation","pool_generation","render_fault","change","last_stop_reason",
            "late_dsp_nodes","callback_deadlines","worker_deadlines","history_version"});
        add("string",{"native_vst3_state_lock_conflicts"},true);
        add("integer",{"history_size"});
        add("integer",{"next_offset"},true);
        add("array",{"events"});
    }
    else if(name=="get_dsp_mode_transition_status")
    {
        add("string",{"operation_id","status","reason","requested_mode","active_mode","offline_mode","active_realtime_revision"});
        add("boolean",{"terminal"});
    }
    else if(name=="reset_dsp_performance_counters")add("string",{"measurement_generation"});
    else
    {
        add("string",{"operation_id","status"});
        add("object",{"transition","settings"});
    }
    return object({{"type","object"},{"required",juce::Array<Json>{"ok"}},{"properties",object({
        {"ok",object({{"type","boolean"}})},{"code",object({{"type","string"}})},
        {"data",object({{"type","object"},{"properties",properties}})}})}});
}
}
Json toolList(std::size_t offset,std::size_t* next){
    auto a=array();std::size_t bytes=2,index=offset;
    for(;index<tools().size();++index){const auto& t=tools()[index];auto value=object({{"name",t.name},{"description",t.description},{"inputSchema",t.schema},{"annotations",object({{"readOnlyHint",t.access==read},{"destructiveHint",bool(t.access&destructive)},{"openWorldHint",bool(t.access&external)},{"idempotentHint",t.access==read && t.name!=mcpAccessPingTool && t.name!="start_audio_analysis" && t.name!="start_midi_analysis" && t.name!="start_combined_analysis" && t.name!="start_midi_audio_diagnosis"}})}});
        if(dspTool(t.name))value.getDynamicObject()->setProperty("outputSchema",dspOutputSchema(t.name));
        const auto size=encode(value).getNumBytesAsUTF8()+2;if(bytes+size>maxMessageBytes-2048)break;a.append(value);bytes+=size;}
    if(next)*next=index<tools().size()?index:0;return a;
}
bool parseRequest(const Json& j,Request& r,juce::String& error)
{
    if(!j.isObject()||!j["apiVersion"].isInt()||int(j["apiVersion"])!=apiVersion){error="unsupported API version";return false;}
    for(const auto& p:j.getDynamicObject()->getProperties()){const auto k=p.name.toString();if(k!="apiVersion"&&k!="clientId"&&k!="requestId"&&k!="command"&&k!="arguments"&&k!="session"){error="unknown envelope field";return false;}}
    if(!j["clientId"].isString()||!j["requestId"].isString()||!j["command"].isString()){error="envelope identities must be strings";return false;}
    r.clientId=j["clientId"].toString();r.requestId=j["requestId"].toString();r.name=j["command"].toString();r.arguments=j["arguments"];
    if(r.clientId.length()<1||r.clientId.length()>96||r.requestId.length()<1||r.requestId.length()>96){error="invalid identity";return false;}
    if(j.hasProperty("session"))
    {
        const auto meta=j["session"];if(!meta.isObject() || encode(meta).getNumBytesAsUTF8()>1024 || !meta["token"].isString() || !meta["readOnly"].isBool() || !meta["name"].isString()){error="invalid session metadata";return false;}
        for (const auto& property : meta.getDynamicObject()->getProperties())
        {
            const auto key = property.name.toString();
            if (key == "token" || key == "readOnly" || key == "name") continue;
            if (key == "remote" && property.value.isBool()) continue;
            if (key == "httpTransport" && bool(meta["remote"]) && property.value.isString())
            {
                const auto type = property.value.toString();
                if (type == "https" || type == "lan-http" || type == "loopback-http-token" || type == "loopback-http-session")
                    continue;
            }
            if (key == "stdioCredential" && !bool(meta["remote"]) && property.value.isString()
                && property.value.toString().length() <= 64)
                continue;
            if (key == "httpAuthorization" && bool(meta["remote"]) && !bool(meta["readOnly"])
                && meta["httpTransport"].toString() == "loopback-http-token" && property.value.isObject())
            {
                const auto& authorization = property.value;
                const auto hex = [&](const char* field, int length)
                {
                    if (!authorization[field].isString()) return false;
                    const auto value = authorization[field].toString();
                    return value.length() == length && value.containsOnly("0123456789abcdef");
                };
                const auto reference = authorization["reference"].toString();
                if (authorization.getDynamicObject()->getProperties().size() == 3 && hex("verifier",64)
                    && hex("proof",64) && authorization["reference"].isString()
                    && reference.length() == 38 && reference.startsWith("token-")
                    && reference.substring(6).containsOnly("0123456789abcdef"))
                    continue;
            }
            error="unknown session metadata";return false;
        }
        r.session=meta.clone();
    }
    if(((r.name==closeRemoteMcp && remoteMcp(r)) || (r.name==closeLocalMcp && !remoteMcp(r)))
        && r.session.isObject() && r.arguments.isObject() &&
        r.arguments.getDynamicObject()->getProperties().size()==0)return true;
    const auto* t=tool(r.name);if(!t){error="unknown command";return false;}error=validate(*t,r.arguments);if(error.isNotEmpty())return false;
    if(t->access){std::uint64_t n;if(!unsignedId(r.arguments["expected_revision"],n)){error="invalid revision";return false;}r.revision=n;r.epoch=r.arguments["bridge_epoch"].toString();if(r.requestId!=r.arguments["request_id"].toString()){error="request ID mismatch";return false;}}
    return true;
}
Json requestJson(const Request& r)
{
    auto value=object({{"apiVersion",apiVersion},{"clientId",r.clientId},{"requestId",r.requestId},{"command",r.name},{"arguments",r.arguments}});
    if (r.session.isObject())
    {
        auto session = r.session;
        if (session.hasProperty("verifiedHttp") || session.hasProperty("verifiedStdio"))
        {
            session = session.clone();
            session.getDynamicObject()->removeProperty("verifiedHttp");
            session.getDynamicObject()->removeProperty("verifiedStdio");
        }
        value.getDynamicObject()->setProperty("session",session);
    }
    return value;
}
}
