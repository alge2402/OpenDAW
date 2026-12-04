# Instrumente und Plugins / Instruments and plugins

[Werkzeugreferenz / Tool reference](README.md) · [JSON-Schemas](tools.json)

## Werkzeuge / Tools

- [`assign_soundfont_instrument`](#assign_soundfont_instrument)
- [`attach_vst3_instrument`](#attach_vst3_instrument)
- [`duplicate_performance_preset`](#duplicate_performance_preset)
- [`edit_soundfont_editor`](#edit_soundfont_editor)
- [`get_default_soundfont_status`](#get_default_soundfont_status)
- [`get_soundfont_editor`](#get_soundfont_editor)
- [`get_track_instrument`](#get_track_instrument)
- [`get_vst3_capabilities`](#get_vst3_capabilities)
- [`get_vst3_current_preset`](#get_vst3_current_preset)
- [`get_vst3_preset_info`](#get_vst3_preset_info)
- [`kontakt8_attach`](#kontakt8_attach)
- [`kontakt8_find_plugin`](#kontakt8_find_plugin)
- [`kontakt8_finish_load`](#kontakt8_finish_load)
- [`kontakt8_get_status`](#kontakt8_get_status)
- [`kontakt8_list_snapshots`](#kontakt8_list_snapshots)
- [`kontakt8_prepare_load`](#kontakt8_prepare_load)
- [`kontakt8_search_instruments`](#kontakt8_search_instruments)
- [`list_available_fx_plugins`](#list_available_fx_plugins)
- [`list_performance_presets`](#list_performance_presets)
- [`list_soundfont_presets`](#list_soundfont_presets)
- [`list_vst3_instruments`](#list_vst3_instruments)
- [`list_vst3_programs`](#list_vst3_programs)
- [`load_performance_preset`](#load_performance_preset)
- [`load_vst3_preset`](#load_vst3_preset)
- [`load_vst3_program`](#load_vst3_program)
- [`plugin_add_to_track`](#plugin_add_to_track)
- [`plugin_capture_state`](#plugin_capture_state)
- [`plugin_close_remote_window`](#plugin_close_remote_window)
- [`plugin_delete_automation_point`](#plugin_delete_automation_point)
- [`plugin_get_parameters`](#plugin_get_parameters)
- [`plugin_get_remote_window_status`](#plugin_get_remote_window_status)
- [`plugin_get_state`](#plugin_get_state)
- [`plugin_list_automation`](#plugin_list_automation)
- [`plugin_list_available`](#plugin_list_available)
- [`plugin_list_hosts`](#plugin_list_hosts)
- [`plugin_list_presets`](#plugin_list_presets)
- [`plugin_put_automation_point`](#plugin_put_automation_point)
- [`plugin_remote_window_frame_info`](#plugin_remote_window_frame_info)
- [`plugin_remote_window_get_frame`](#plugin_remote_window_get_frame)
- [`plugin_remote_window_input`](#plugin_remote_window_input)
- [`plugin_remove_from_track`](#plugin_remove_from_track)
- [`plugin_request_remote_window`](#plugin_request_remote_window)
- [`plugin_save_preset`](#plugin_save_preset)
- [`plugin_scan_host`](#plugin_scan_host)
- [`plugin_set_parameter`](#plugin_set_parameter)
- [`plugin_set_preset`](#plugin_set_preset)
- [`rename_performance_preset`](#rename_performance_preset)
- [`save_performance_preset`](#save_performance_preset)
- [`search_vst3_presets`](#search_vst3_presets)
- [`set_arranger_part_instrument`](#set_arranger_part_instrument)
- [`soundfont_assign_to_track`](#soundfont_assign_to_track)
- [`soundfont_file`](#soundfont_file)
- [`soundfont_get_preset_info`](#soundfont_get_preset_info)
- [`soundfont_get_track_assignment`](#soundfont_get_track_assignment)
- [`soundfont_list_hosts`](#soundfont_list_hosts)
- [`soundfont_list_libraries`](#soundfont_list_libraries)
- [`soundfont_scan_library`](#soundfont_scan_library)
- [`soundfont_search_presets`](#soundfont_search_presets)

### assign_soundfont_instrument

Assign a prepared project SoundFont by ID. font_id 0 uses the prepared default; existing plugins require destructive permission.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `font_id` | `string` | ja / yes |
| `bank` | `integer` | ja / yes |
| `program` | `integer` | ja / yes |

### attach_vst3_instrument

Attach one exact scanner entry to an existing empty MIDI instrument slot, or reuse the matching instance. Never replaces an assigned instrument.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `plugin_key` | `string` | ja / yes |
| `class_id` | `string` | ja / yes |
| `version` | `string` | ja / yes |

### duplicate_performance_preset

Duplicate one library preset, never overwrite.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `new_name` | `string` | ja / yes |

### edit_soundfont_editor

Same undoable SoundFont edits as GUI. scope project: new/metadata/undo/redo/return; instrument: put/delete/duplicate; preset: put/delete/duplicate; zone: put/delete/duplicate/move; sample: rename/delete/purge. ID 0 creates. Put patches existing fields, preset instrument_ids assigns instruments. Destructive permission for delete/purge and explicit dirty discard. Frame end/loop_end are exclusive; envelope times are SF2 timecents. No MIDI capture or preview ownership changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_editor_revision` | `string` | ja / yes |
| `scope` | `string` | ja / yes |
| `action` | `string` | ja / yes |
| `id` | `string` | – |
| `instrument_id` | `string` | – |
| `sample_id` | `string` | – |
| `name` | `string` | – |
| `author` | `string` | – |
| `description` | `string` | – |
| `discard` | `boolean` | – |
| `remove_references` | `boolean` | – |
| `instrument_ids` | `array` | – |
| `index` | `integer` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `enabled` | `boolean` | – |
| `key_low` | `integer` | – |
| `key_high` | `integer` | – |
| `velocity_low` | `integer` | – |
| `velocity_high` | `integer` | – |
| `root_key` | `integer` | – |
| `coarse_tune` | `integer` | – |
| `fine_tune` | `integer` | – |
| `attenuation` | `integer` | – |
| `pan` | `integer` | – |
| `start` | `integer` | – |
| `end` | `integer` | – |
| `loop_start` | `integer` | – |
| `loop_end` | `integer` | – |
| `loop_mode` | `integer` | – |
| `delay` | `integer` | – |
| `attack` | `integer` | – |
| `hold` | `integer` | – |
| `decay` | `integer` | – |
| `sustain` | `integer` | – |
| `release` | `integer` | – |
| `generators` | `array` | – |

### get_default_soundfont_status

Read preparation phase, filename only, budgets and shared usage.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_soundfont_editor

Shared standalone SoundFont editor. Sections status/project/samples/instruments/presets/zones/inspection/inspection_samples/inspection_presets/inspection_zones. Paged metadata only, never PCM. Private project origins are protected by the approved folder.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `section` | `string` | – |
| `editor_revision` | `string` | – |
| `instrument_id` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_track_instrument

Read one track's concrete instrument assignment.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |

### get_vst3_capabilities

Inspect the live local VST3 instrument, available host programs, native editor and state support. Returns an instance ID for writes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |

### get_vst3_current_preset

Read the current named program when exposed and compare native state with the state stored in the project. Does not infer internal browser or file preset names.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |

### get_vst3_preset_info

Read a matching entry and validate a bounded immutable file snapshot in the background. Poll to ready before using its preset token.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `preset_id` | `string` | ja / yes |

### kontakt8_attach

Attach Kontakt 8 to an existing empty MIDI instrument slot, or reuse the verified Kontakt 8 slot. Poll kontakt8_get_status.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |

### kontakt8_find_plugin

Find the validated Native Instruments Kontakt 8 instrument class on this host.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### kontakt8_finish_load

Verify the instrument reported by Kontakt from the staged operation and capture the target plugin state into the project.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `operation_id` | `string` | ja / yes |

### kontakt8_get_status

Inspect the local Kontakt 8 slot and last content confirmed through the Kontakt Lua API.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |

### kontakt8_list_snapshots

List on-disk Kontakt snapshots whose folder identifies the selected instrument.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `instrument_id` | `string` | ja / yes |
| `query` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### kontakt8_prepare_load

Prepare a fixed Kontakt 8 Lua request and open the verified local editor. A user must run the generated script. Does not report the instrument loaded.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `instrument_id` | `string` | ja / yes |
| `snapshot_id` | `string` | – |
| `snapshot_only` | `boolean` | – |

### kontakt8_search_instruments

Scan approved local Kontakt library files on a background worker; poll when scanning. Filesystem availability does not verify licenses.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `root` | `string` | ja / yes |
| `query` | `string` | – |
| `library` | `string` | – |
| `category` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `refresh` | `boolean` | – |

### list_available_fx_plugins

Read scanner-validated mono/stereo audio effects, with class ID, vendor and availability. Instruments are excluded. Revision refers to the plugin catalog generation.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `search` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_performance_presets

List up to 256 local performance library names; no private file paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### list_soundfont_presets

Read already prepared presets; omitted/zero font_id selects the default. Never loads an arbitrary file.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `font_id` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_vst3_instruments

Search the local scanner catalog by name, vendor, stable identity, kind, category and availability. Defaults to instruments. Revision is the catalog generation.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `query` | `string` | – |
| `vendor` | `string` | – |
| `class_id` | `string` | – |
| `plugin_key` | `string` | – |
| `version` | `string` | – |
| `kind` | `string` | – |
| `category` | `string` | – |
| `installed` | `boolean` | – |
| `available` | `boolean` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_vst3_programs

List named programs exposed by the active JUCE VST3 program selector. Program indices are zero-based.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `query` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### load_performance_preset

Load local performance configuration. Check instrument/build status; missing assets fail before applying. Retains DAW clips.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |

### load_vst3_preset

Load a class-compatible validated file snapshot obtained with get_vst3_preset_info while stopped. Captures state and reports the limits of preset identity verification.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `instance_id` | `string` | ja / yes |
| `preset_token` | `string` | ja / yes |

### load_vst3_program

Apply and verify a named VST3 program on the specified active instance while stopped. Captures state in an undoable project edit.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `instance_id` | `string` | ja / yes |
| `program_index` | `integer` | ja / yes |

### plugin_add_to_track

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### plugin_capture_state

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### plugin_close_remote_window

End this client's plugin-window grant; retain the plugin instance and track.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `operation_id` | `string` | ja / yes |

### plugin_delete_automation_point

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### plugin_get_parameters

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `search` | `string` | – |
| `sha256` | `string` | – |
| `slot_id` | `string` | – |
| `track_id` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### plugin_get_remote_window_status

Read this client's authorized window state. approval_required means local target confirmation is pending. No pixels or input token.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `operation_id` | `string` | ja / yes |

### plugin_get_state

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `search` | `string` | – |
| `sha256` | `string` | – |
| `slot_id` | `string` | – |
| `track_id` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### plugin_list_automation

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `search` | `string` | – |
| `sha256` | `string` | – |
| `slot_id` | `string` | – |
| `track_id` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### plugin_list_available

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `search` | `string` | – |
| `sha256` | `string` | – |
| `slot_id` | `string` | – |
| `track_id` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### plugin_list_hosts

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### plugin_list_presets

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `search` | `string` | – |
| `sha256` | `string` | – |
| `slot_id` | `string` | – |
| `track_id` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### plugin_put_automation_point

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### plugin_remote_window_frame_info

Read dimensions, latest frame and acknowledged input sequence of this client's approved remote-plugin window. No private capability token or desktop image is returned.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `operation_id` | `string` | ja / yes |

### plugin_remote_window_get_frame

Read a fresh JPEG as MCP image content from this session's approved local or cluster plugin editor. Optional after_frame_id waits for a newer frame by polling. Logical dimensions are input coordinates. Requires a writable authorized session and window approval.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `operation_id` | `string` | ja / yes |
| `after_frame_id` | `string` | – |

### plugin_remote_window_input

Queue scoped move/down/up/wheel/key_down/key_up/release on this client's currently approved remote-plugin surface and exact latest frame. Local window approval is still required. Returns queued; frame_info.input_sequence confirms actual delivery. No desktop or permission injection.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `operation_id` | `string` | ja / yes |
| `frame_id` | `string` | ja / yes |
| `action` | `string` | ja / yes |
| `x` | `number` | – |
| `y` | `number` | – |
| `button` | `integer` | – |
| `wheel_x` | `number` | – |
| `wheel_y` | `number` | – |
| `key` | `integer` | – |
| `modifiers` | `integer` | – |
| `text` | `string` | – |

### plugin_remove_from_track

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### plugin_request_remote_window

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### plugin_save_preset

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### plugin_scan_host

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### plugin_set_parameter

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### plugin_set_preset

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### rename_performance_preset

Rename one library preset, never overwrite.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `new_name` | `string` | ja / yes |

### save_performance_preset

Save a fresh local performance preset with instrument states. Never overwrite. No arbitrary paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |

### search_vst3_presets

Search approved local VST3 preset files in the background. Use refresh once, then poll the same root and class. Categories come from file metadata.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `root` | `string` | ja / yes |
| `class_id` | `string` | ja / yes |
| `query` | `string` | – |
| `category` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `refresh` | `boolean` | – |

### set_arranger_part_instrument

Assign existing SoundFont or configured default GM font to a part. Sampler/VST3 use existing target-track tools/GUI. No budget override.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `part` | `integer` | ja / yes |
| `soundfont_id` | `string` | – |
| `bank` | `integer` | ja / yes |
| `program` | `integer` | ja / yes |

### soundfont_assign_to_track

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### soundfont_file

One cancellable shared SoundFont worker. Actions open/save (.odsfproj), export (.sf2), inspect (read-only .sf2/.sf3), import_font (editable SF2/SF3 copy preserving foreign HYDRA data), import (audio sample), cancel (only this client's job). Returns job_id; read editor status for completion. Paths and origins must be within the grant. Never replaces files unless overwrite is explicit and Destructive is granted; dirty open needs explicit discard and Destructive. Commit rechecks owner epoch and revisions.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_editor_revision` | `string` | ja / yes |
| `action` | `string` | ja / yes |
| `path` | `string` | – |
| `instrument_id` | `string` | – |
| `discard` | `boolean` | – |
| `overwrite` | `boolean` | – |

### soundfont_get_preset_info

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `search` | `string` | – |
| `sha256` | `string` | – |
| `slot_id` | `string` | – |
| `track_id` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### soundfont_get_track_assignment

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `search` | `string` | – |
| `sha256` | `string` | – |
| `slot_id` | `string` | – |
| `track_id` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### soundfont_list_hosts

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### soundfont_list_libraries

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `search` | `string` | – |
| `sha256` | `string` | – |
| `slot_id` | `string` | – |
| `track_id` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### soundfont_scan_library

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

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
| `track_id` | `string` | – |
| `slot_id` | `string` | – |
| `sha256` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `plugin_key` | `string` | – |
| `class_id` | `string` | – |
| `parameter` | `string` | – |
| `value` | `number` | – |
| `preset_id` | `string` | – |
| `point_id` | `string` | – |
| `tick` | `string` | – |
| `name` | `string` | – |

### soundfont_search_presets

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `search` | `string` | – |
| `sha256` | `string` | – |
| `slot_id` | `string` | – |
| `track_id` | `string` | – |
| `bank` | `integer` | – |
| `program` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

