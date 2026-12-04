# Projekte und Dateien / Projects and files

[Werkzeugreferenz / Tool reference](README.md) · [JSON-Schemas](tools.json)

## Werkzeuge / Tools

- [`add_style_pattern_note`](#add_style_pattern_note)
- [`cancel_export`](#cancel_export)
- [`create_style`](#create_style)
- [`dj_add_fx`](#dj_add_fx)
- [`dj_add_library_folder`](#dj_add_library_folder)
- [`dj_analyze_bpm`](#dj_analyze_bpm)
- [`dj_cancel_job`](#dj_cancel_job)
- [`dj_configure_outputs`](#dj_configure_outputs)
- [`dj_create_playlist`](#dj_create_playlist)
- [`dj_cue`](#dj_cue)
- [`dj_delete_hot_cue`](#dj_delete_hot_cue)
- [`dj_delete_playlist`](#dj_delete_playlist)
- [`dj_duplicate_playlist`](#dj_duplicate_playlist)
- [`dj_edit_automix_queue`](#dj_edit_automix_queue)
- [`dj_edit_hot_cue`](#dj_edit_hot_cue)
- [`dj_export_mix`](#dj_export_mix)
- [`dj_get_recording_status`](#dj_get_recording_status)
- [`dj_get_workspace_status`](#dj_get_workspace_status)
- [`dj_open_playlist`](#dj_open_playlist)
- [`dj_open_session`](#dj_open_session)
- [`dj_pause`](#dj_pause)
- [`dj_pause_automix`](#dj_pause_automix)
- [`dj_play`](#dj_play)
- [`dj_playlist_add_tracks`](#dj_playlist_add_tracks)
- [`dj_playlist_move_track`](#dj_playlist_move_track)
- [`dj_playlist_remove_tracks`](#dj_playlist_remove_tracks)
- [`dj_redo_library_edit`](#dj_redo_library_edit)
- [`dj_relink_deck`](#dj_relink_deck)
- [`dj_remove_fx`](#dj_remove_fx)
- [`dj_remove_library_folder`](#dj_remove_library_folder)
- [`dj_rename_playlist`](#dj_rename_playlist)
- [`dj_rescan_library`](#dj_rescan_library)
- [`dj_reset_deck_meters`](#dj_reset_deck_meters)
- [`dj_resume_automix`](#dj_resume_automix)
- [`dj_save_playlist`](#dj_save_playlist)
- [`dj_save_session`](#dj_save_session)
- [`dj_seek`](#dj_seek)
- [`dj_set_automix_settings`](#dj_set_automix_settings)
- [`dj_set_bpm`](#dj_set_bpm)
- [`dj_set_channel_gain`](#dj_set_channel_gain)
- [`dj_set_channel_volume`](#dj_set_channel_volume)
- [`dj_set_crossfader`](#dj_set_crossfader)
- [`dj_set_eq`](#dj_set_eq)
- [`dj_set_fx_bypass`](#dj_set_fx_bypass)
- [`dj_set_fx_parameter`](#dj_set_fx_parameter)
- [`dj_set_grid`](#dj_set_grid)
- [`dj_set_headphone_cue`](#dj_set_headphone_cue)
- [`dj_set_headphone_volume`](#dj_set_headphone_volume)
- [`dj_set_hot_cue`](#dj_set_hot_cue)
- [`dj_set_loop`](#dj_set_loop)
- [`dj_set_master`](#dj_set_master)
- [`dj_set_midi_crossfader`](#dj_set_midi_crossfader)
- [`dj_set_quantize`](#dj_set_quantize)
- [`dj_set_routing`](#dj_set_routing)
- [`dj_set_sync`](#dj_set_sync)
- [`dj_set_tempo`](#dj_set_tempo)
- [`dj_skip_automix_next`](#dj_skip_automix_next)
- [`dj_start_automix`](#dj_start_automix)
- [`dj_start_recording`](#dj_start_recording)
- [`dj_stop_automix`](#dj_stop_automix)
- [`dj_stop_recording`](#dj_stop_recording)
- [`dj_take_over_automix`](#dj_take_over_automix)
- [`dj_trigger_hot_cue`](#dj_trigger_hot_cue)
- [`dj_undo_library_edit`](#dj_undo_library_edit)
- [`duplicate_style`](#duplicate_style)
- [`edit_dynamic_style_pattern`](#edit_dynamic_style_pattern)
- [`export_audio`](#export_audio)
- [`export_stems`](#export_stems)
- [`get_dynamic_style_pattern`](#get_dynamic_style_pattern)
- [`get_export_formats`](#get_export_formats)
- [`get_export_status`](#get_export_status)
- [`get_project_info`](#get_project_info)
- [`get_project_modified_state`](#get_project_modified_state)
- [`get_style_pattern`](#get_style_pattern)
- [`get_style_sections`](#get_style_sections)
- [`host_import_audio`](#host_import_audio)
- [`import_clip_to_style`](#import_clip_to_style)
- [`import_midi_song`](#import_midi_song)
- [`list_arranger_styles`](#list_arranger_styles)
- [`list_exportable_tracks`](#list_exportable_tracks)
- [`list_styles`](#list_styles)
- [`load_arranger_style`](#load_arranger_style)
- [`new_project`](#new_project)
- [`open_project`](#open_project)
- [`open_style`](#open_style)
- [`preview_style`](#preview_style)
- [`remove_style_pattern_note`](#remove_style_pattern_note)
- [`save_project`](#save_project)
- [`save_project_as`](#save_project_as)
- [`save_style`](#save_style)
- [`set_style_drum_mapping`](#set_style_drum_mapping)
- [`set_style_pattern`](#set_style_pattern)
- [`set_style_section`](#set_style_section)
- [`song_get_dirty_state`](#song_get_dirty_state)
- [`song_get_info`](#song_get_info)
- [`song_list_tracks`](#song_list_tracks)
- [`song_new`](#song_new)
- [`song_open`](#song_open)
- [`song_save`](#song_save)
- [`song_save_as`](#song_save_as)
- [`update_style_pattern_note`](#update_style_pattern_note)

### add_style_pattern_note

Add one style note through validated undoable project editing.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `section` | `integer` | ja / yes |
| `part` | `integer` | ja / yes |
| `tick` | `integer` | ja / yes |
| `length` | `integer` | ja / yes |
| `degree` | `integer` | ja / yes |
| `octave` | `integer` | ja / yes |
| `chromatic` | `integer` | ja / yes |
| `velocity` | `integer` | ja / yes |

### cancel_export

Cancel this client's active export; staged data is removed before terminal cancellation.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `operation_id` | `string` | ja / yes |

### create_style

Create an editable version-2 style with eight independent blank sections and five parts. Existing project history is undoable.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |

### dj_add_fx

Append filter, delay, reverb or a validated catalog vst3 effect. Both decks must be paused; native instances remain independent of DAW inserts.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `kind` | `string` | ja / yes |
| `plugin_class_id` | `string` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_add_library_folder

Add an approved folder reference and scan asynchronously. Every configured root must be inside the current grant.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_analyze_bpm

Reanalyse an approved source asynchronously; reports confidence and half/double ambiguity.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_cancel_job

Cancel this client's pending DJ file operation before commit.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_configure_outputs

Configure active outputs on the existing device service. Only mono/stereo or even multichannel counts are valid; poll actual device readiness.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `output_start` | `integer` | ja / yes |
| `output_channels` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_create_playlist

Create an empty named DJ playlist in one undoable owner-thread transaction.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_cue

Return the selected deck to source zero, paused; exits its loop.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_delete_hot_cue

Clear one stored hot cue.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `slot` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_delete_playlist

Remove a playlist reference and its entries, never audio files; undoable.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `playlist_id` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_duplicate_playlist

Duplicate an approved playlist with fresh stable IDs in one undoable transaction.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `playlist_id` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_edit_automix_queue

Actions add library track_ids, replace from playlist_id, move/next/remove entry_id, or clear. Removing/replacing additionally requires Destructive. All are undoable.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `action` | `string` | ja / yes |
| `playlist_id` | `string` | – |
| `track_ids` | `array` | – |
| `entry_id` | `string` | – |
| `index` | `integer` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_edit_hot_cue

Rename or recolor an existing cue without moving or requantizing it.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `slot` | `integer` | ja / yes |
| `name` | `string` | – |
| `colour` | `integer` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_export_mix

Convert a completed approved WAV to fresh WAV/FLAC/MP3 with the existing encoders and real high-rate SRC.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `source` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `format` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_get_recording_status

Actual post-master WAV writer state, written frames and errors; cue is excluded.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### dj_get_workspace_status

Asynchronous DJ file operation and separate session dirty state.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### dj_open_playlist

Open an independent .odplaylist as a fresh undoable playlist. Revalidate all referenced paths, epoch and DJ revision at commit. Does not fill queue/start playback; use existing dj_edit_automix_queue replace then dj_start_automix. Poll workspace status for playlist_id.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_open_session

Parse bounded .odj on worker, recheck all media/library references and permission epoch before paused commit. Dirty DJ replacement requires destructive permission.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_pause

Pause only the selected independent deck.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_pause_automix

Pause the automix and its owned deck transports; retains positions and fader.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_play

Play one prepared deck on an actually running shared audio device.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_playlist_add_tracks

Append up to 64 approved library track IDs atomically; no changes to source audio.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `playlist_id` | `string` | ja / yes |
| `track_ids` | `array` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_playlist_move_track

Move a stable playlist entry to its new index; one Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `playlist_id` | `string` | ja / yes |
| `entry_id` | `string` | ja / yes |
| `index` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_playlist_remove_tracks

Remove specified stable entries without deleting files; one Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `playlist_id` | `string` | ja / yes |
| `entry_ids` | `array` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_redo_library_edit

Redo one persistent DJ collection/settings transaction after validating restored paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_relink_deck

Relink a failed DJ session reference while retaining cues, grid, loop and mixer.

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

### dj_remove_fx

Remove one DJ insert while both decks are paused.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_remove_library_folder

Remove a folder reference only; never deletes media.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `index` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_rename_playlist

Rename a DJ playlist, preserving stable identities and order; undoable.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `playlist_id` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_rescan_library

Rescan approved roots with bounded recursion and no junction/symlink traversal.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_reset_deck_meters

Clear this deck's actual pre-fader stereo peak-hold/clip memory on the next audio block. Meter samples do not dirty the DAW or DJ data history.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_resume_automix

Explicitly resume a paused unchanged owned mix after rechecking all media permissions.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_save_playlist

Save a whole approved playlist independently as versioned .odplaylist. Same worker/checkpoint as GUI. Default no overwrite; explicit overwrite requires Destructive. Poll dj_get_workspace_status.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `playlist_id` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `overwrite` | `boolean` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_save_session

Capture paused native effect state, write separate .odj versions 1/2 asynchronously, including playlists, queue and automix settings. Overwrite additionally requires destructive permission.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `overwrite` | `boolean` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_seek

Seek the selected source in seconds, rounded to its source sample frame.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `seconds` | `number` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_automix_settings

Patch automix settings atomically and undoably. Profiles simple_fade, beatmatch, outro_intro, loop, energy. Beat lengths 4/8/16/32. Active plans must be paused first.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `profile` | `string` | – |
| `beats` | `integer` | – |
| `seconds` | `number` | – |
| `seconds_mode` | `boolean` | – |
| `tempo_limit` | `number` | – |
| `match_tempo` | `boolean` | – |
| `beat_sync` | `boolean` | – |
| `match_energy` | `boolean` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_bpm

Manual BPM correction; does not move existing cue positions.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `bpm` | `number` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_channel_gain

DJ channel pre-fader gain.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `value` | `number` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_channel_volume

DJ channel fader; independent prelisten remains available.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `value` | `number` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_crossfader

Smoothed crossfader; optional linear or equal_power curve, endpoints isolate A/B.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `value` | `number` | ja / yes |
| `curve` | `string` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_eq

Smoothed low/mid/high linear gain; zero kills that complementary band.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `band` | `integer` | ja / yes |
| `value` | `number` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_fx_bypass

Latency-preserving smoothed host bypass on the independent DJ instance.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `bypass` | `boolean` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_fx_parameter

Set a normalized generic DJ effect parameter through existing RT-safe plugin controls.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `slot_id` | `string` | ja / yes |
| `parameter` | `string` | ja / yes |
| `value` | `number` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_grid

Set the first beat of a fixed-tempo grid; variable-tempo grids are not supported.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `first_beat_seconds` | `number` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_headphone_cue

Select pre-fader/pre-crossfader deck cue on genuinely separate active outputs.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `enabled` | `boolean` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_headphone_volume

Smoothed independent headphone bus gain.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `value` | `number` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_hot_cue

Set one of eight source-frame cues, optional UTF8 name and ARGB color.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `slot` | `integer` | ja / yes |
| `seconds` | `number` | ja / yes |
| `name` | `string` | – |
| `colour` | `integer` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_loop

Actions set, in, out, beats, scale, enabled or exit. Required action fields are checked before mutation.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `action` | `string` | ja / yes |
| `in_seconds` | `number` | – |
| `out_seconds` | `number` | – |
| `beats` | `number` | – |
| `factor` | `number` | – |
| `enabled` | `boolean` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_master

Smoothed DJ master gain, independent of the saved DAW mixer.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `value` | `number` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_midi_crossfader

Prepare shared MIDI CC crossfader mapping; channel 0 omni, controller -1 disabled, no DAW notes or project-format changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel` | `integer` | ja / yes |
| `controller` | `integer` | ja / yes |
| `reversed` | `boolean` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_quantize

Enable source-grid quantization for new cues and loops.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `enabled` | `boolean` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_routing

Assign distinct active stereo output pairs. No independent cue is claimed on stereo-only hardware.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `master_pair` | `integer` | ja / yes |
| `cue_pair` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_sync

One-way tempo/beat sync, no cycles. Off retains rate and position.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `slave` | `integer` | ja / yes |
| `master` | `integer` | ja / yes |
| `enabled` | `boolean` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_set_tempo

Set varispeed (.5..2) or preserve_pitch (.75..1.5). Genuine worker time stretch preserves pitch within documented limits.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `speed` | `number` | ja / yes |
| `mode` | `string` | – |
| `expected_dj_revision` | `string` | ja / yes |

### dj_skip_automix_next

Skip the next queue entry and prepare the following approved file; refuses during an active fade.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_start_automix

Explicitly start the approved queue using the existing decks, real shared device, asynchronous analysis and audio-clock crossfader. Refuses manually occupied decks.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_start_recording

Create a fresh WAV inside the approved folder and record the actual post-master stereo mix asynchronously. Never overwrites.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_stop_automix

Stop automation and freeze the fader. Existing deck playback stays under manual control.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_stop_recording

Stop the DJ WAV writer without blocking the GUI; poll recording status for completion.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_take_over_automix

Immediately relinquish automation without changing deck playback or jumping the crossfader.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_trigger_hot_cue

Trigger a stored cue on actual audio hardware; exits the deck loop.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `deck` | `integer` | ja / yes |
| `slot` | `integer` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### dj_undo_library_edit

Undo one persistent DJ collection/settings transaction after validating restored paths. DAW Undo history is independent.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `expected_dj_revision` | `string` | ja / yes |

### duplicate_style

Duplicate the current style with new identity; bundled files remain untouched.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `name` | `string` | ja / yes |

### edit_dynamic_style_pattern

Existing style-pattern engine for all dynamic parts. Actions add/update/remove/replace/clear/duplicate/quantize/import. Stable note IDs; replace/clear/duplicate/import require Destructive when the addressed pattern contains notes. Remove always requires Destructive. All mutations use common DAW revision/history.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `action` | `string` | ja / yes |
| `part` | `integer` | ja / yes |
| `section` | `integer` | ja / yes |
| `note_id` | `string` | – |
| `tick` | `integer` | – |
| `length` | `integer` | – |
| `degree` | `integer` | – |
| `octave` | `integer` | – |
| `velocity` | `integer` | – |
| `chromatic` | `integer` | – |
| `source_part` | `integer` | – |
| `source_section` | `integer` | – |
| `grid` | `integer` | – |
| `clip_id` | `string` | – |
| `reference_midi` | `integer` | – |
| `chord_type` | `integer` | – |
| `allow_chromatic` | `boolean` | – |
| `notes` | `array` | – |

### export_audio

Start one independent WAV/FLAC/MP3 master export with embedded project metadata. WAV 16/24/float32; FLAC 16/24; MP3 stereo CBR 128/192/256/320 or VBR Q0..9 at 44100/48000 Hz. Approved directory only; never overwrite. Poll operation_id.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `format` | `string` | – |
| `region` | `boolean` | – |
| `sample_rate` | `integer` | – |
| `channels` | `integer` | – |
| `bits` | `integer` | – |
| `bitrate` | `integer` | – |
| `vbr` | `boolean` | – |
| `vbr_quality` | `integer` | – |
| `flac_compression` | `integer` | – |
| `tail_seconds` | `number` | – |
| `realtime_pacing` | `boolean` | – |

### export_stems

Render selected/all tracks to a fresh atomic output directory inside the approved root. Common start/end, no silence trimming. processing dry/track/master; default track includes inserts/mixer/automation and bypasses master. Master-processed stems may not sum to the master mix. Status reports normalized progress units for this batch.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `format` | `string` | – |
| `region` | `boolean` | – |
| `sample_rate` | `integer` | – |
| `channels` | `integer` | – |
| `bits` | `integer` | – |
| `bitrate` | `integer` | – |
| `vbr` | `boolean` | – |
| `vbr_quality` | `integer` | – |
| `flac_compression` | `integer` | – |
| `tail_seconds` | `number` | – |
| `realtime_pacing` | `boolean` | – |
| `track_ids` | `array` | – |
| `processing` | `string` | – |
| `respect_mute_solo` | `boolean` | – |

### get_dynamic_style_pattern

Existing revision-safe style pattern reader extended to dynamic part indices, without changing the old five-part input schema.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `part` | `integer` | ja / yes |
| `section` | `integer` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_export_formats

Read actual encoder availability, sample rates, depths/bitrates, metadata and cover support. MP3 requires the bundled replaceable LAME encoder DLL.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_export_status

Poll this client's export; terminal status includes frames, peak and clipping, no private file paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `operation_id` | `string` | ja / yes |

### get_project_info

Compact project state, revision, modified flag, counts and current musical time.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_project_modified_state

Read the current dirty state.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_style_pattern

Read a revision-checked bounded page of style notes. Follow next_offset; note IDs and 960-PPQ local positions are stable.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `section` | `integer` | ja / yes |
| `part` | `integer` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### get_style_sections

Read current metadata and all eight section configurations.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### host_import_audio

Import approved coordinator-local audio through the GUI's model-only importer and verified media transfer. Poll the operation; owner CAS rejects changed host/song revisions. Source files are never modified.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |

### import_clip_to_style

Import clip-local notes using an explicit tonic/chord reference, preserving original clips and controller data.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `section` | `integer` | ja / yes |
| `part` | `integer` | ja / yes |
| `reference_midi` | `integer` | ja / yes |
| `chord_type` | `integer` | ja / yes |
| `allow_chromatic` | `boolean` | – |

### import_midi_song

Asynchronously import a full SMF as new tracks, including configured GM assignment. One Undo step; existing tracks retained.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `import_maps` | `boolean` | – |

### list_arranger_styles

List validated local data-authored styles; no arbitrary paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### list_exportable_tracks

List audio/MIDI tracks for stems by stable ID; muted/solo states are explicit. Silent sections are retained.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_styles

List validated bundled and user styles, without paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### load_arranger_style

Load a validated style from the local style directory. Embedded in projects/presets. Existing clips are retained; new_parts allocates fresh accompaniment tracks.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `style_id` | `string` | ja / yes |
| `new_parts` | `boolean` | – |

### new_project

Create an empty project; requires DAW discard permission when dirty. Not undoable across the project boundary.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### open_project

Asynchronously open a project inside the user-approved directory. Dirty projects additionally require discard permission.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |

### open_style

Open/migrate a bounded style inside the approved directory; project changes remain undoable.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |

### preview_style

Preview an unsaved section on the existing engine. Refuses existing playback/recording; play=false stops only this editor's preview.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `play` | `boolean` | ja / yes |
| `section` | `integer` | – |
| `root` | `integer` | – |
| `chord_type` | `integer` | – |

### remove_style_pattern_note

Remove exactly one style note; undoable.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `section` | `integer` | ja / yes |
| `part` | `integer` | ja / yes |
| `note_id` | `string` | ja / yes |

### save_project

Asynchronously save the current project. Existing targets require DAW overwrite permission.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### save_project_as

Asynchronously save a snapshot inside the approved directory; never silently overwrite.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |

### save_style

Atomically save/export a style within the local approved directory. Existing file overwrite also requires destructive permission; bundled files protected.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `overwrite` | `boolean` | – |

### set_style_drum_mapping

Map a source drum note to plugin MIDI note, or -1 to omit. Mapping never guesses the plugin's drum kit.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `part` | `integer` | ja / yes |
| `source` | `integer` | ja / yes |
| `destination` | `integer` | ja / yes |

### set_style_pattern

Replace one selected pattern atomically. Empty notes clears it. Harmonic degree 0..5; drums use MIDI pitch 0..127.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `section` | `integer` | ja / yes |
| `part` | `integer` | ja / yes |
| `notes` | `array` | ja / yes |

### set_style_section

Configure length, allowed launch quantum, and automatic/repeat/stop/explicit-next transition. Rejects truncation of existing notes.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `section` | `integer` | ja / yes |
| `bars` | `integer` | ja / yes |
| `quantization` | `integer` | ja / yes |
| `transition` | `integer` | ja / yes |
| `next` | `integer` | – |

### song_get_dirty_state

C3.9 alias of get_project_modified_state. Cluster lifecycle is coordinated; poll returned operation_id to completion.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### song_get_info

C3.9 alias of get_project_info. Cluster lifecycle is coordinated; poll returned operation_id to completion.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### song_list_tracks

C3.9 alias of list_tracks. Cluster lifecycle is coordinated; poll returned operation_id to completion.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### song_new

C3.9 alias of new_project. Cluster lifecycle is coordinated; poll returned operation_id to completion.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### song_open

C3.9 alias of open_project. Cluster lifecycle is coordinated; poll returned operation_id to completion.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |

### song_save

C3.9 alias of save_project. Cluster lifecycle is coordinated; poll returned operation_id to completion.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### song_save_as

C3.9 alias of save_project_as. Cluster lifecycle is coordinated; poll returned operation_id to completion.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |

### update_style_pattern_note

Replace fields of one stable style note ID.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `section` | `integer` | ja / yes |
| `part` | `integer` | ja / yes |
| `note_id` | `string` | ja / yes |
| `tick` | `integer` | ja / yes |
| `length` | `integer` | ja / yes |
| `degree` | `integer` | ja / yes |
| `octave` | `integer` | ja / yes |
| `chromatic` | `integer` | ja / yes |
| `velocity` | `integer` | ja / yes |

### mcp_access_ping

Öffnet den KI/MCP-Freigabedialog für die lokale Bestätigung. / Opens the local AI/MCP permission dialog for confirmation.

- Argumente / Arguments: keine / none, `{}`.
- Siehe / See [Deutsch](../de/16-mcp-server.md#temporäre-sitzung-und-zugriffsping) · [English](../en/16-mcp-server.md#temporary-sessions-and-access-ping).
