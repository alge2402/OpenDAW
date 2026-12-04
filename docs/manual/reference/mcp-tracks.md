# Spuren und Transport / Tracks and transport

[Werkzeugreferenz / Tool reference](README.md) · [JSON-Schemas](tools.json)

## Werkzeuge / Tools

- [`add_marker`](#add_marker)
- [`add_track_fx`](#add_track_fx)
- [`arranger_record_start`](#arranger_record_start)
- [`arranger_record_stop`](#arranger_record_stop)
- [`arranger_start`](#arranger_start)
- [`arranger_stop`](#arranger_stop)
- [`arranger_sync_start`](#arranger_sync_start)
- [`arranger_trigger_break`](#arranger_trigger_break)
- [`arranger_trigger_ending`](#arranger_trigger_ending)
- [`arranger_trigger_fill`](#arranger_trigger_fill)
- [`arranger_trigger_intro`](#arranger_trigger_intro)
- [`audio_input_route`](#audio_input_route)
- [`cancel_analysis`](#cancel_analysis)
- [`cancel_operation`](#cancel_operation)
- [`create_audio_track`](#create_audio_track)
- [`create_keyboard_zone`](#create_keyboard_zone)
- [`create_midi_track`](#create_midi_track)
- [`create_submix_group`](#create_submix_group)
- [`delete_keyboard_zone`](#delete_keyboard_zone)
- [`delete_marker`](#delete_marker)
- [`discard_arranger_take`](#discard_arranger_take)
- [`edit_arranger_part`](#edit_arranger_part)
- [`edit_submix`](#edit_submix)
- [`get_analysis_finding`](#get_analysis_finding)
- [`get_analysis_series`](#get_analysis_series)
- [`get_analysis_status`](#get_analysis_status)
- [`get_analysis_summary`](#get_analysis_summary)
- [`get_analyzer_capabilities`](#get_analyzer_capabilities)
- [`get_application_info`](#get_application_info)
- [`get_arranger_chord`](#get_arranger_chord)
- [`get_arranger_status`](#get_arranger_status)
- [`get_dj_automix_queue`](#get_dj_automix_queue)
- [`get_dj_automix_settings`](#get_dj_automix_settings)
- [`get_dj_automix_status`](#get_dj_automix_status)
- [`get_dj_deck`](#get_dj_deck)
- [`get_dj_fx_parameters`](#get_dj_fx_parameters)
- [`get_dj_mix_suggestions`](#get_dj_mix_suggestions)
- [`get_dj_planned_transition`](#get_dj_planned_transition)
- [`get_dj_playlist`](#get_dj_playlist)
- [`get_dj_status`](#get_dj_status)
- [`get_frequency_conflicts`](#get_frequency_conflicts)
- [`get_harmony_analysis`](#get_harmony_analysis)
- [`get_keyboard_performance_status`](#get_keyboard_performance_status)
- [`get_light_guide_colors`](#get_light_guide_colors)
- [`get_light_guide_status`](#get_light_guide_status)
- [`get_loop_region`](#get_loop_region)
- [`get_metronome`](#get_metronome)
- [`get_operation`](#get_operation)
- [`get_song_metadata`](#get_song_metadata)
- [`get_submix_group`](#get_submix_group)
- [`get_tempo_map`](#get_tempo_map)
- [`get_time_signature_map`](#get_time_signature_map)
- [`get_track`](#get_track)
- [`get_track_audio_metrics`](#get_track_audio_metrics)
- [`get_track_fx`](#get_track_fx)
- [`get_track_fx_parameters`](#get_track_fx_parameters)
- [`get_track_fx_state`](#get_track_fx_state)
- [`get_transport`](#get_transport)
- [`host_audio_input_route`](#host_audio_input_route)
- [`host_create_audio_track`](#host_create_audio_track)
- [`host_create_midi_track`](#host_create_midi_track)
- [`host_delete_batch`](#host_delete_batch)
- [`host_edit_batch`](#host_edit_batch)
- [`host_gateway_call`](#host_gateway_call)
- [`host_gateway_read`](#host_gateway_read)
- [`host_get_context`](#host_get_context)
- [`host_get_track`](#host_get_track)
- [`host_list_tracks`](#host_list_tracks)
- [`host_marker_delete`](#host_marker_delete)
- [`host_marker_put`](#host_marker_put)
- [`host_redo`](#host_redo)
- [`host_set_time_signature`](#host_set_time_signature)
- [`host_track_create`](#host_track_create)
- [`host_track_delete`](#host_track_delete)
- [`host_track_duplicate`](#host_track_duplicate)
- [`host_track_record_arm`](#host_track_record_arm)
- [`host_track_reorder`](#host_track_reorder)
- [`host_track_route`](#host_track_route)
- [`host_track_set_transpose`](#host_track_set_transpose)
- [`host_undo`](#host_undo)
- [`jump_to_marker`](#jump_to_marker)
- [`list_analysis_findings`](#list_analysis_findings)
- [`list_approved_directories`](#list_approved_directories)
- [`list_dj_filtered_tracks`](#list_dj_filtered_tracks)
- [`list_dj_fx`](#list_dj_fx)
- [`list_dj_library`](#list_dj_library)
- [`list_dj_library_roots`](#list_dj_library_roots)
- [`list_dj_playlists`](#list_dj_playlists)
- [`list_keyboard_zones`](#list_keyboard_zones)
- [`list_markers`](#list_markers)
- [`list_track_fx`](#list_track_fx)
- [`list_tracks`](#list_tracks)
- [`load_dj_deck`](#load_dj_deck)
- [`marker_delete`](#marker_delete)
- [`marker_put`](#marker_put)
- [`mcp_describe_tool`](#mcp_describe_tool)
- [`mcp_search_tools`](#mcp_search_tools)
- [`move_marker`](#move_marker)
- [`move_track_fx`](#move_track_fx)
- [`play`](#play)
- [`redo`](#redo)
- [`remove_track_fx`](#remove_track_fx)
- [`rename_marker`](#rename_marker)
- [`rename_track`](#rename_track)
- [`replace_track_fx`](#replace_track_fx)
- [`set_arranger_chord_control_region`](#set_arranger_chord_control_region)
- [`set_arranger_mode`](#set_arranger_mode)
- [`set_arranger_variation`](#set_arranger_variation)
- [`set_dj_mode`](#set_dj_mode)
- [`set_keyboard_mode`](#set_keyboard_mode)
- [`set_keyboard_split`](#set_keyboard_split)
- [`set_light_guide_enabled`](#set_light_guide_enabled)
- [`set_light_guide_zone_colors`](#set_light_guide_zone_colors)
- [`set_loop_enabled`](#set_loop_enabled)
- [`set_loop_region`](#set_loop_region)
- [`set_metronome`](#set_metronome)
- [`set_metronome_output`](#set_metronome_output)
- [`set_song_metadata`](#set_song_metadata)
- [`set_song_position`](#set_song_position)
- [`set_tempo`](#set_tempo)
- [`set_time_signature`](#set_time_signature)
- [`set_track_fx_bypass`](#set_track_fx_bypass)
- [`start_audio_analysis`](#start_audio_analysis)
- [`start_combined_analysis`](#start_combined_analysis)
- [`stop`](#stop)
- [`track_create`](#track_create)
- [`track_delete`](#track_delete)
- [`track_duplicate`](#track_duplicate)
- [`track_record_arm`](#track_record_arm)
- [`track_reorder`](#track_reorder)
- [`track_route`](#track_route)
- [`track_set_transpose`](#track_set_transpose)
- [`undo`](#undo)
- [`update_keyboard_zone`](#update_keyboard_zone)
- [`update_submix_group`](#update_submix_group)

### add_marker

Add a marker at a mapped musical position.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `bar` | `integer` | ja / yes |
| `beat` | `integer` | – |
| `tick` | `integer` | – |

### add_track_fx

Append a validated VST3 audio effect asynchronously on the existing graph worker. Returns its new slot ID; poll get_track_fx for actual readiness. One Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `plugin_class_id` | `string` | ja / yes |

### arranger_record_start

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### arranger_record_stop

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### arranger_start

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### arranger_stop

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### arranger_sync_start

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### arranger_trigger_break

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### arranger_trigger_ending

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### arranger_trigger_fill

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### arranger_trigger_intro

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### audio_input_route

Set the existing owner audio-input route and monitoring state. Track 0 explicitly clears the route. Does not open files or start recording. Runtime-only singleton, never part of an atomic model batch.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `first_input` | `integer` | ja / yes |
| `channels` | `integer` | ja / yes |
| `monitor` | `boolean` | ja / yes |

### cancel_analysis

Request cancellation of this client's analysis job. No project changes. Permission epoch changes also revoke handles and cancel their jobs.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |

### cancel_operation

Cancel queued/read preparation before commit. An in-progress filesystem write cannot be cancelled; poll its result.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `operation_id` | `string` | ja / yes |

### create_audio_track

Create one named audio track, one Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |

### create_keyboard_zone

Create one of at most four zones. Without track_id, allocate one MIDI instrument track. No track is created by key presses.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `track_id` | `string` | – |

### create_midi_track

Create one named MIDI track, one Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |

### create_submix_group

Atomically create a Unicode-named bus, optional opaque ARGB colour, root sibling position and initial MIDI/audio members. One revision/Undo step; invalid members reject the entire operation.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `colour` | `integer` | – |
| `index` | `integer` | – |
| `track_ids` | `array` | – |

### delete_keyboard_zone

Remove zone routing, retain its DAW track and clips.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `zone_id` | `string` | ja / yes |

### delete_marker

Delete one marker; undoable.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `marker_id` | `string` | ja / yes |

### discard_arranger_take

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### edit_arranger_part

Shared dynamic arranger command, 1..16 parts: add/remove/duplicate/move/update, route (section enabled/target/channel/velocity), drum_map. Remove needs Destructive. Roles drums/bass/chord/pad/phrase/melodic = 0..5. Returns created track ID; existing track instrument tools assign SF/Sampler/VST. Reorders all eight section patterns and routes atomically, one Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `action` | `string` | ja / yes |
| `part` | `integer` | – |
| `index` | `integer` | – |
| `name` | `string` | – |
| `role` | `integer` | – |
| `enabled` | `boolean` | – |
| `channel` | `integer` | – |
| `volume` | `number` | – |
| `pan` | `number` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `register` | `integer` | – |
| `low` | `integer` | – |
| `high` | `integer` | – |
| `instrument_hint` | `string` | – |
| `section` | `integer` | – |
| `target` | `integer` | – |
| `velocity_percent` | `integer` | – |
| `source_key` | `integer` | – |
| `destination_key` | `integer` | – |

### edit_submix

One-level audio submix groups. Actions create (name), assign (track_id, group_id; 0 = master), collapse (group_id, collapsed), move (track_id, sibling index), dissolve (group_id; refuse bus FX/automation), remove (group_id; explicitly discard bus FX/automation); both retain children and require Destructive. Read via list_tracks/get_track. Existing mixer, automation and FX tools accept group IDs. Uses common revision, epoch, request ID and writer lease.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `action` | `string` | ja / yes |
| `track_id` | `string` | – |
| `group_id` | `string` | – |
| `name` | `string` | – |
| `collapsed` | `boolean` | – |
| `index` | `integer` | – |

### get_analysis_finding

Read one finding, reasoning, uncertainty and optional suggestion. Does not apply the suggestion.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |
| `finding_id` | `string` | ja / yes |

### get_analysis_series

Read bounded compact level/loudness/band-energy and optional monophonic pitch windows. Times are seconds relative to the measured region; summary reports its global start.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_analysis_status

Read this client's analysis progress, completion/cancellation/error and source revision. Stale results are explicit.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |

### get_analysis_summary

Read compact measured metrics, key hypotheses and finding counts for this client's report. Musical assessments are suggestions, not definite errors.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |

### get_analyzer_capabilities

Read analysis methods, uncertainty, processing scope, resource limits and supported options. Never changes the song.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_application_info

Application/API versions, permissions, bridge epoch and connection. No private paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_arranger_chord

Read detected root/type/bass, ambiguity and held-last-chord state. Right-hand notes are excluded.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_arranger_status

Read actual live arranger state, shared-clock section, pending transition, take status and errors. No invented hardware success.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_dj_automix_queue

Read a bounded ordered automix queue, current cursor and selected transition plan.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### get_dj_automix_settings

Read stored profile, beat/second length, tempo limit and optional synchronization/energy preferences.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_dj_automix_status

Read actual controller state, progress, deck, completed transitions and redacted current/next tracks; never initiates playback.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_dj_deck

One deck, source position, grid, eight cues and loop; no full waveform arrays.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `deck` | `integer` | ja / yes |

### get_dj_fx_parameters

Bounded generic normalized controls; native DSP metadata, no DAW automation edits.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `deck` | `integer` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### get_dj_mix_suggestions

Read scored bounded suggestions, measured source times, effective duration/ratio and fallback reasons. Confidence is no musical quality guarantee.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### get_dj_planned_transition

Read the selected transition with actual source positions, effective profile, confidence, speed and bounded energy attenuation.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_dj_playlist

Read ordered stable entries. Sorting the library never changes playlist order.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `playlist_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### get_dj_status

Actual independent deck, mixer, device routing, buffering and FX readiness. Private paths are redacted outside the approved folder.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_frequency_conflicts

Read potential spectral overlaps between simultaneously active measured stems. Overlap is not proof of audible masking.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |
| `track_id` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_harmony_analysis

Read bounded chord hypotheses including alternatives, inversion bass, confidence and global tick windows. Drums are excluded.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_keyboard_performance_status

Read performance mode, four-zone limit, routing and single-zone recording strategy.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_light_guide_colors

NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; no LED color state.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_light_guide_status

NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; no HID access.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_loop_region

Read IN/OUT absolute ticks, loop state and content end. OUT zero means no content/region yet.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_metronome

Read owner metronome enabled/local output state. Count-in is not implemented. May be read through host_gateway_read.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_operation

Poll an asynchronous file operation belonging to this client.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `operation_id` | `string` | ja / yes |

### get_song_metadata

Read UTF-8 song fields and cover summary. Default returns up to 1024 characters per field with explicit truncation. Use field/offset/limit to read a long field completely; no private paths or image blobs.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `field` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### get_submix_group

Read one submix bus, colour, mixer state and actual stable member IDs. Discover groups with list_tracks (kind submix). FX and automation use this same group ID.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `group_id` | `string` | ja / yes |

### get_tempo_map

Read a revision-checked page of the active tempo map.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_time_signature_map

Read a page of the active meter map.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_track

Read one track, instrument and compact plugin status.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |

### get_track_audio_metrics

Read measured audio statistics and compact FFT spectrum. Track 0 is master or the external file; processing explicitly distinguishes pre-master and master-processed stems.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |

### get_track_fx

Read one insert's assignment, bypass, stable class identity and actual runtime status.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `revision` | `string` | – |

### get_track_fx_parameters

Read stable VST3 parameter IDs and existing automation target IDs. Values are normalized 0..1, DSP changes use the existing 32-frame quantum. Missing plugins expose stored parameters only.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_track_fx_state

Read bounded hex chunks of the last saved host state (component and controller envelope), CRC and size. Read-only; does not invoke native state capture.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_transport

Read playback, tick, tempo, musical position and timecode.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### host_audio_input_route

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set the existing owner audio-input route and monitoring state. Track 0 explicitly clears the route. Does not open files or start recording. Runtime-only singleton, never part of an atomic model batch.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `first_input` | `integer` | ja / yes |
| `channels` | `integer` | ja / yes |
| `monitor` | `boolean` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_create_audio_track

Host-aware create_audio_track through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_create_midi_track

Host-aware create_midi_track through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_delete_batch

Apply up to 32 whitelisted musical commands as ONE owner transaction and Undo step. operations=[{tool,arguments}]; arguments omit request/epoch/host guards. An ID string $0 refers to operation zero's returned ID. Edit batch excludes destructive/file/transport/permission commands. Delete batch requires exact GUI confirmation. Use mcp_search_tools for supported operations.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |
| `operations` | `array` | ja / yes |

### host_edit_batch

Apply up to 32 whitelisted musical commands as ONE owner transaction and Undo step. operations=[{tool,arguments}]; arguments omit request/epoch/host guards. An ID string $0 refers to operation zero's returned ID. Edit batch excludes destructive/file/transport/permission commands. Delete batch requires exact GUI confirmation. Use mcp_search_tools for supported operations.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |
| `operations` | `array` | ja / yes |

### host_gateway_call

Route one existing tool through the authenticated owner control channel. Select the exact host and use host_get_context.gateway_guards. arguments omit request/epoch/host guards; the owner supplies its own verified guards. Read accepts only existing read tools; call accepts mutations and inherits all nested action groups and critical confirmation. Poll the returned controller operation, then any explicit owner-operation poll hint; pending never means completed. No recursive gateway, third-host fallback, SSH or HTTP MCP.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |
| `song_generation` | `string` | ja / yes |
| `tool_name` | `string` | ja / yes |
| `arguments` | `object` | ja / yes |

### host_gateway_read

Route one existing tool through the authenticated owner control channel. Select the exact host and use host_get_context.gateway_guards. arguments omit request/epoch/host guards; the owner supplies its own verified guards. Read accepts only existing read tools; call accepts mutations and inherits all nested action groups and critical confirmation. Poll the returned controller operation, then any explicit owner-operation poll hint; pending never means completed. No recursive gateway, third-host fallback, SSH or HTTP MCP.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |
| `song_generation` | `string` | ja / yes |
| `tool_name` | `string` | ja / yes |
| `arguments` | `object` | ja / yes |

### host_get_context

Read actual selected owner revision, project generation, song ID, undo/redo and available worker-bus bindings. Local and remote IDs are distinct. Select a remote host first; never falls back.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |

### host_get_track

Host-aware get_track through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_list_tracks

Host-aware list_tracks through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_marker_delete

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Remove one existing marker by exact stable ID.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `marker_id` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_marker_put

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Create marker_id=0 or replace an existing marker's time/name/colour in one owner transaction.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `marker_id` | `string` | ja / yes |
| `tick` | `integer` | ja / yes |
| `name` | `string` | ja / yes |
| `colour` | `integer` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_redo

Execute the owner's own Undo/Redo history. Never modifies the controller's unrelated local history. Refuses a stale owner revision.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_set_time_signature

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set the existing initial meter (denominator must be a supported power of two).

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `numerator` | `integer` | ja / yes |
| `denominator` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_track_create

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Create exactly one MIDI/audio/submix/cluster track on this actual owner. parent_id is mandatory: 0 explicitly means this host's root; use the worker bus ID plus binding_id for the Windows cluster projection. No fallback, no implicit assignment.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `kind` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `parent_id` | `string` | ja / yes |
| `binding_id` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_track_delete

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Delete one ordinary leaf track. Bound buses and parents require a reviewed cluster deletion plan. No cascade or deletion of external files.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_track_duplicate

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Duplicate one unbound track with fresh clip/note/event/automation/plugin IDs. Retain resource references and routing. Never duplicate a binding or its children.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_track_record_arm

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Arm this exact owner's MIDI or audio track using its existing record-arm command. Track 0 explicitly disarms. Runtime-only action, not allowed inside an atomic model batch; recording requires a separate authorized action.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `source` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_track_reorder

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Move a track within its current routing siblings using the same GUI command.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `index` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_track_route

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Explicitly route a track to a submix/cluster bus, or to this owner's root (0). Ownership is still this exact host; cross-host moves use a separate reviewed operation.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `parent_id` | `string` | ja / yes |
| `binding_id` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_track_set_transpose

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set explicit semitone transpose; MIDI pitches and octave display are otherwise unchanged.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `semitones` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_undo

Execute the owner's own Undo/Redo history. Never modifies the controller's unrelated local history. Refuses a stale owner revision.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### jump_to_marker

Seek to an existing marker.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `marker_id` | `string` | ja / yes |

### list_analysis_findings

Read bounded findings with traceable track/clip/note IDs, song tick, bar/beat, reasons and confidence. Never returns raw PCM or source paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |
| `category` | `string` | – |
| `track_id` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_approved_directories

Read session-only approved local directories. Requires Read and External, never grants access. UNC, mapped network drives and reparse points are refused.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_dj_filtered_tracks

Filter approved library rows by genre, key, BPM bounds and analysis reliability. Plain text search remains available through list_dj_library.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `search` | `string` | – |
| `genre` | `string` | – |
| `key` | `string` | – |
| `min_bpm` | `number` | – |
| `max_bpm` | `number` | – |
| `analyzed` | `boolean` | – |

### list_dj_fx

Up to four inserts per deck, true readiness, host bypass and shared PDC latency.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `deck` | `integer` | ja / yes |

### list_dj_library

Bounded title/artist/album/BPM/key-tag rows from allowed library roots only.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `search` | `string` | – |

### list_dj_library_roots

DJ library folder references within the current local folder grant.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### list_dj_playlists

Page playlist identities and track counts. Private collections are excluded.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### list_keyboard_zones

List all keyboard zones with inclusive MIDI ranges, target track IDs and per-zone controls.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### list_markers

Read marker ticks, musical positions and tempo-map timecodes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_track_fx

Read the ordered insert chain by stable slot ID, including unavailable placeholders and effective chain latency. Track 0 is not a track.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_tracks

Read bounded track summaries; file paths and plugin blobs are excluded.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### load_dj_deck

Queue a WAV/FLAC/MP3 reference inside the approved folder. Read status for actual decoding readiness.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `path` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### marker_delete

Remove one existing marker by exact stable ID.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `marker_id` | `string` | ja / yes |

### marker_put

Create marker_id=0 or replace an existing marker's time/name/colour in one owner transaction.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `marker_id` | `string` | ja / yes |
| `tick` | `integer` | ja / yes |
| `name` | `string` | ja / yes |
| `colour` | `integer` | – |

### mcp_describe_tool

Read one exact published schema, access and owner-batch capability without injecting the entire inventory into model context.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `name` | `string` | ja / yes |

### mcp_search_tools

Search the published catalog by name, description or musical group: tracks, midi, mixer, instruments, cluster, files. Returns names, access and whether supported by an atomic owner batch; fetch exact schemas with mcp_describe_tool.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `query` | `string` | – |
| `group` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### move_marker

Move a marker to an absolute tick.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `marker_id` | `string` | ja / yes |
| `tick` | `integer` | ja / yes |

### move_track_fx

Move an insert to a zero-based chain index, preserving its instance, state and automation. One Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `index` | `integer` | ja / yes |

### play

Start the existing DAW transport.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### redo

Redo one existing DAW history step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### remove_track_fx

Remove one insert and its automation; capture native state for Undo. Other instances retain their IDs.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |

### rename_marker

Rename one marker.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `marker_id` | `string` | ja / yes |
| `name` | `string` | ja / yes |

### rename_track

Rename a track by stable ID.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `name` | `string` | ja / yes |

### replace_track_fx

Replace at the same chain position with a fresh instance/slot ID. Old automation is restored only by Undo and cannot address the replacement.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `plugin_class_id` | `string` | ja / yes |

### set_arranger_chord_control_region

Set inclusive chord region and deterministic release policy. Channel zero accepts all inputs.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `low` | `integer` | ja / yes |
| `high` | `integer` | ja / yes |
| `input_channel` | `integer` | – |
| `hold_last` | `boolean` | – |
| `stop_on_release` | `boolean` | – |

### set_arranger_mode

Enable/disable Keyboard Arranger, retaining DAW and performance instruments.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `enabled` | `boolean` | ja / yes |

### set_arranger_variation

Choose Main A/B/C/D. During playback applied at the next bar boundary.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `variation` | `integer` | ja / yes |

### set_dj_mode

Switch the shared engine safely; refuses active DAW recording and pauses decks on exit.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `enabled` | `boolean` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### set_keyboard_mode

Switch DAW/Keyboard safely; preserves project tracks and releases live notes.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `enabled` | `boolean` | ja / yes |

### set_keyboard_split

First zone ends at S-1; all remaining zones start at S. Requires two zones.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `note` | `integer` | ja / yes |

### set_light_guide_enabled

NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; no HID access.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `enabled` | `boolean` | ja / yes |

### set_light_guide_zone_colors

NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; settings are ignored.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `background` | `integer` | – |
| `chord` | `integer` | – |
| `layer1` | `integer` | – |
| `layer2` | `integer` | – |
| `layer3` | `integer` | – |
| `layer4` | `integer` | – |
| `highlight` | `boolean` | – |
| `sustain` | `boolean` | – |

### set_loop_enabled

Enable/disable arranger loop. Recording remains linear with loop temporarily suspended.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `enabled` | `boolean` | ja / yes |

### set_loop_region

Set valid IN/OUT in one undoable transaction; OUT must follow IN.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `in_tick` | `integer` | ja / yes |
| `out_tick` | `integer` | ja / yes |

### set_metronome

Set actual owner metronome without changing the song revision. Remote use: host_gateway_call with owner confirmation.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `enabled` | `boolean` | ja / yes |

### set_metronome_output

Explicitly permit or mute click on this owner hardware output. Never sends click over cluster audio or exports. Remote use: host_gateway_call.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `local` | `boolean` | ja / yes |

### set_song_metadata

Patch supplied song fields atomically; empty strings clear fields. One Undo step. Cover selection is local GUI only; optional clear_cover removes the embedded project cover undoably. Original files are never changed.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `title` | `string` | – |
| `artist` | `string` | – |
| `album` | `string` | – |
| `album_artist` | `string` | – |
| `date` | `string` | – |
| `genre` | `string` | – |
| `track_number` | `string` | – |
| `disc_number` | `string` | – |
| `composer` | `string` | – |
| `comment` | `string` | – |
| `copyright` | `string` | – |
| `isrc` | `string` | – |
| `clear_cover` | `boolean` | – |

### set_song_position

Seek to an absolute song tick (960 PPQ).

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `tick` | `integer` | ja / yes |

### set_tempo

Set the project's initial tempo using the existing tempo command.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `bpm` | `number` | ja / yes |

### set_time_signature

Set the existing initial meter (denominator must be a supported power of two).

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `numerator` | `integer` | ja / yes |
| `denominator` | `integer` | ja / yes |

### set_track_fx_bypass

Set latency-preserving host bypass with a 5 ms wet/dry transition; keeps native state and uses the same state as the GUI.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `bypass` | `boolean` | ja / yes |

### start_audio_analysis

Start one asynchronous read-only snapshot analysis. Returns analysis_id; poll status. Never edits project/Undo/revision. External path (audio only) needs External permission and the approved directory. See capabilities for scope and limits.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `revision` | `string` | – |
| `track_ids` | `array` | – |
| `master` | `boolean` | – |
| `include_tracks` | `boolean` | – |
| `region` | `boolean` | – |
| `include_master_effects` | `boolean` | – |
| `respect_mute_solo` | `boolean` | – |
| `pitch` | `boolean` | – |
| `path` | `string` | – |
| `key_root` | `integer` | – |
| `minor` | `boolean` | – |
| `timing_mode` | `integer` | – |
| `grid_ticks` | `integer` | – |
| `tolerance_ticks` | `integer` | – |
| `range_low` | `integer` | – |
| `range_high` | `integer` | – |

### start_combined_analysis

Start one asynchronous read-only snapshot analysis. Returns analysis_id; poll status. Never edits project/Undo/revision. External path (audio only) needs External permission and the approved directory. See capabilities for scope and limits.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `revision` | `string` | – |
| `track_ids` | `array` | – |
| `master` | `boolean` | – |
| `include_tracks` | `boolean` | – |
| `region` | `boolean` | – |
| `include_master_effects` | `boolean` | – |
| `respect_mute_solo` | `boolean` | – |
| `pitch` | `boolean` | – |
| `path` | `string` | – |
| `key_root` | `integer` | – |
| `minor` | `boolean` | – |
| `timing_mode` | `integer` | – |
| `grid_ticks` | `integer` | – |
| `tolerance_ticks` | `integer` | – |
| `range_low` | `integer` | – |
| `range_high` | `integer` | – |

### stop

Stop the existing DAW transport.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### track_create

Create exactly one MIDI/audio/submix/cluster track on this actual owner. parent_id is mandatory: 0 explicitly means this host's root; use the worker bus ID plus binding_id for the Windows cluster projection. No fallback, no implicit assignment.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `kind` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `parent_id` | `string` | ja / yes |
| `binding_id` | `string` | – |

### track_delete

Delete one ordinary leaf track. Bound buses and parents require a reviewed cluster deletion plan. No cascade or deletion of external files.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |

### track_duplicate

Duplicate one unbound track with fresh clip/note/event/automation/plugin IDs. Retain resource references and routing. Never duplicate a binding or its children.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `name` | `string` | ja / yes |

### track_record_arm

Arm this exact owner's MIDI or audio track using its existing record-arm command. Track 0 explicitly disarms. Runtime-only action, not allowed inside an atomic model batch; recording requires a separate authorized action.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `source` | `integer` | ja / yes |

### track_reorder

Move a track within its current routing siblings using the same GUI command.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `index` | `integer` | ja / yes |

### track_route

Explicitly route a track to a submix/cluster bus, or to this owner's root (0). Ownership is still this exact host; cross-host moves use a separate reviewed operation.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `parent_id` | `string` | ja / yes |
| `binding_id` | `string` | – |

### track_set_transpose

Set explicit semitone transpose; MIDI pitches and octave display are otherwise unchanged.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `semitones` | `integer` | ja / yes |

### undo

Undo one existing DAW history step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### update_keyboard_zone

Atomically update a zone. Held-note destinations remain fixed; channel zero means any input/preserve output.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `zone_id` | `string` | ja / yes |
| `name` | `string` | – |
| `enabled` | `boolean` | – |
| `low` | `integer` | – |
| `high` | `integer` | – |
| `octave` | `integer` | – |
| `transpose` | `integer` | – |
| `volume` | `number` | – |
| `pan` | `number` | – |
| `velocity_low` | `integer` | – |
| `velocity_high` | `integer` | – |
| `velocity_curve` | `integer` | – |
| `velocity_gain` | `integer` | – |
| `fixed_velocity` | `integer` | – |
| `input_channel` | `integer` | – |
| `output_channel` | `integer` | – |

### update_submix_group

Atomically patch bus configuration in one Undo step. Membership uses existing edit_submix assign (group_id 0 detaches); FX and automation tools accept the bus ID. edit_submix dissolve protects existing bus processing; remove explicitly discards bus FX/automation. Both retain every member and require Destructive.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `group_id` | `string` | ja / yes |
| `name` | `string` | – |
| `colour` | `integer` | – |
| `index` | `integer` | – |
| `volume` | `number` | – |
| `pan` | `number` | – |
| `mute` | `boolean` | – |
| `solo` | `boolean` | – |

