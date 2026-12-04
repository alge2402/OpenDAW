# MIDI und Clips / MIDI and clips

[Werkzeugreferenz / Tool reference](README.md) · [JSON-Schemas](tools.json)

## Werkzeuge / Tools

- [`add_midi_note`](#add_midi_note)
- [`audio_set_clip`](#audio_set_clip)
- [`clip_duplicate`](#clip_duplicate)
- [`clip_resize`](#clip_resize)
- [`commit_arranger_to_midi`](#commit_arranger_to_midi)
- [`copy_clips`](#copy_clips)
- [`create_midi_clip`](#create_midi_clip)
- [`cut_clips`](#cut_clips)
- [`delete_audio_clip`](#delete_audio_clip)
- [`delete_midi_clip`](#delete_midi_clip)
- [`duplicate_clips`](#duplicate_clips)
- [`edit_clips`](#edit_clips)
- [`get_clip_editing_info`](#get_clip_editing_info)
- [`get_midi_audio_diagnosis`](#get_midi_audio_diagnosis)
- [`get_midi_clip_notes`](#get_midi_clip_notes)
- [`host_add_midi_note`](#host_add_midi_note)
- [`host_audio_set_clip`](#host_audio_set_clip)
- [`host_clip_duplicate`](#host_clip_duplicate)
- [`host_clip_resize`](#host_clip_resize)
- [`host_create_midi_clip`](#host_create_midi_clip)
- [`host_delete_audio_clip`](#host_delete_audio_clip)
- [`host_delete_midi_clip`](#host_delete_midi_clip)
- [`host_edit_clips`](#host_edit_clips)
- [`host_get_clip_editing_info`](#host_get_clip_editing_info)
- [`host_get_midi_clip_notes`](#host_get_midi_clip_notes)
- [`host_list_audio_clips`](#host_list_audio_clips)
- [`host_list_midi_clips`](#host_list_midi_clips)
- [`host_midi_create_events`](#host_midi_create_events)
- [`host_midi_create_notes`](#host_midi_create_notes)
- [`host_midi_delete_events`](#host_midi_delete_events)
- [`host_midi_delete_notes`](#host_midi_delete_notes)
- [`host_midi_list_events`](#host_midi_list_events)
- [`host_midi_quantize_notes`](#host_midi_quantize_notes)
- [`host_midi_scale_clip`](#host_midi_scale_clip)
- [`host_midi_transform_notes`](#host_midi_transform_notes)
- [`host_midi_update_events`](#host_midi_update_events)
- [`host_midi_update_notes`](#host_midi_update_notes)
- [`host_move_audio_clip`](#host_move_audio_clip)
- [`host_move_midi_clip`](#host_move_midi_clip)
- [`host_remove_midi_note`](#host_remove_midi_note)
- [`host_resize_audio_clip`](#host_resize_audio_clip)
- [`host_resize_midi_clip`](#host_resize_midi_clip)
- [`host_set_midi_note_velocity`](#host_set_midi_note_velocity)
- [`list_audio_clips`](#list_audio_clips)
- [`list_midi_clips`](#list_midi_clips)
- [`list_selected_clips`](#list_selected_clips)
- [`midi_create_events`](#midi_create_events)
- [`midi_create_notes`](#midi_create_notes)
- [`midi_delete_events`](#midi_delete_events)
- [`midi_delete_notes`](#midi_delete_notes)
- [`midi_list_events`](#midi_list_events)
- [`midi_quantize_notes`](#midi_quantize_notes)
- [`midi_scale_clip`](#midi_scale_clip)
- [`midi_transform_notes`](#midi_transform_notes)
- [`midi_update_events`](#midi_update_events)
- [`midi_update_notes`](#midi_update_notes)
- [`move_audio_clip`](#move_audio_clip)
- [`move_midi_clip`](#move_midi_clip)
- [`paste_clips`](#paste_clips)
- [`remove_midi_note`](#remove_midi_note)
- [`resize_audio_clip`](#resize_audio_clip)
- [`resize_midi_clip`](#resize_midi_clip)
- [`set_midi_note_velocity`](#set_midi_note_velocity)
- [`start_midi_analysis`](#start_midi_analysis)
- [`start_midi_audio_diagnosis`](#start_midi_audio_diagnosis)

### add_midi_note

Create a note, preserving independent MIDI channel.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `pitch` | `integer` | ja / yes |
| `start_tick` | `integer` | ja / yes |
| `length_ticks` | `integer` | ja / yes |
| `velocity` | `integer` | ja / yes |
| `channel` | `integer` | – |

### audio_set_clip

Set existing audio-clip gain and enabled state atomically without changing its file.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `gain` | `number` | ja / yes |
| `enabled` | `boolean` | ja / yes |

### clip_duplicate

Duplicate a regular MIDI/audio clip at an explicit owner-local track/time, with fresh content IDs. Audio media remains shared; no file or format change.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |

### clip_resize

Resize/trim a regular clip using the existing GUI transaction. Optional source offsets are type-specific. Audio is not stretched.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |
| `length_ticks` | `integer` | ja / yes |
| `source_offset_ticks` | `integer` | – |
| `source_offset_frames` | `string` | – |

### commit_arranger_to_midi

Atomically convert a complete stopped take into input/control and generated drum/bass/chord clips. Reject incomplete/overflowed takes; disable live generation to prevent doubling.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |

### copy_clips

Copy 1..64 regular MIDI/audio clips into the shared in-process clipboard. Does not change project revision/history.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_ids` | `array` | ja / yes |

### create_midi_clip

Create a MIDI clip at a musical position.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `bar` | `integer` | ja / yes |
| `beat` | `integer` | – |
| `tick` | `integer` | – |
| `length_ticks` | `integer` | ja / yes |

### cut_clips

Copy and remove 1..64 clips as one atomic Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_ids` | `array` | ja / yes |

### delete_audio_clip

Delete an audio clip instance; retain the external source file.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |

### delete_midi_clip

Delete a MIDI clip instance, undoably.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |

### duplicate_clips

Duplicate a group after its common end, preserving relative timing and tracks, as one Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_ids` | `array` | ja / yes |

### edit_clips

Atomic 1..64 move/resize/delete records. Delete additionally requires Destructive. Same commands as Arranger gestures; reject incompatible tracks/ranges without partial writes.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `edits` | `array` | ja / yes |

### get_clip_editing_info

Read clip owner, visible/source time, content extent and audio frame metadata without exposing paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `clip_id` | `string` | ja / yes |
| `revision` | `string` | – |

### get_midi_audio_diagnosis

Read a bounded page of this client's signal diagnosis and current physical audio-device status separately. Offline audio does not prove hardware audibility.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `analysis_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### get_midi_clip_notes

Read a revision-checked page of notes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `clip_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### host_add_midi_note

Host-aware add_midi_note through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `pitch` | `integer` | ja / yes |
| `start_tick` | `integer` | ja / yes |
| `length_ticks` | `integer` | ja / yes |
| `velocity` | `integer` | ja / yes |
| `channel` | `integer` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_audio_set_clip

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set existing audio-clip gain and enabled state atomically without changing its file.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `gain` | `number` | ja / yes |
| `enabled` | `boolean` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_clip_duplicate

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Duplicate a regular MIDI/audio clip at an explicit owner-local track/time, with fresh content IDs. Audio media remains shared; no file or format change.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_clip_resize

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Resize/trim a regular clip using the existing GUI transaction. Optional source offsets are type-specific. Audio is not stretched.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |
| `length_ticks` | `integer` | ja / yes |
| `source_offset_ticks` | `integer` | – |
| `source_offset_frames` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_create_midi_clip

Host-aware create_midi_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `name` | `string` | ja / yes |
| `bar` | `integer` | ja / yes |
| `beat` | `integer` | – |
| `tick` | `integer` | – |
| `length_ticks` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_delete_audio_clip

Host-aware delete_audio_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_delete_midi_clip

Host-aware delete_midi_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_edit_clips

Host-aware edit_clips through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `edits` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_get_clip_editing_info

Host-aware get_clip_editing_info through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `clip_id` | `string` | ja / yes |
| `revision` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_get_midi_clip_notes

Host-aware get_midi_clip_notes through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `clip_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_list_audio_clips

Host-aware list_audio_clips through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_list_midi_clips

Host-aware list_midi_clips through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_create_events

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Create up to 256 MIDI events atomically. CC/pitch bend/aftertouch/program use actual model validation; binary payload is optional hex, never interpreted as code.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `events` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_create_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Create up to 512 notes/chords in one atomic Undo step. MIDI pitch is the exact 0..127 wire value, start_tick is clip-local at 960 PPQ; no octave conversion.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `notes` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_delete_events

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Remove exactly the selected event IDs in one Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `event_ids` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_delete_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_ids` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_list_events

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Read exact CC, bend, program, channel/poly aftertouch, SysEx/meta/raw events. Kinds 0..7 match the existing data model; payload_hex is bounded and never a filesystem path.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `clip_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_quantize_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_ids` | `array` | ja / yes |
| `grid_ticks` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_scale_clip

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Scale MIDI source time by an explicit rational factor. Retain IDs, pitch, velocity, channels and global clip start; scale note/event times, lengths and source offsets together. Reject collapsed notes or out-of-range results atomically.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `numerator` | `integer` | ja / yes |
| `denominator` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_transform_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_ids` | `array` | ja / yes |
| `tick_delta` | `integer` | ja / yes |
| `pitch_delta` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_update_events

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Atomically update complete existing MIDI-event records by stable ID.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `events` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_midi_update_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Atomically replace full fields of up to 512 existing notes by stable ID; no partial success on an invalid note.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `notes` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_move_audio_clip

Host-aware move_audio_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_move_midi_clip

Host-aware move_midi_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_remove_midi_note

Host-aware remove_midi_note through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_id` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_resize_audio_clip

Host-aware resize_audio_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `length_ticks` | `integer` | – |
| `start_tick` | `integer` | – |
| `source_offset_frames` | `integer` | – |
| `length_frames` | `integer` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_resize_midi_clip

Host-aware resize_midi_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `length_ticks` | `integer` | ja / yes |
| `start_tick` | `integer` | – |
| `source_offset_ticks` | `integer` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_set_midi_note_velocity

Host-aware set_midi_note_velocity through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_id` | `string` | ja / yes |
| `velocity` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### list_audio_clips

Read audio clip summaries without source paths.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_midi_clips

Read MIDI clip summaries.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_selected_clips

Read the shared Arranger clip selection; revision-safe paging.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### midi_create_events

Create up to 256 MIDI events atomically. CC/pitch bend/aftertouch/program use actual model validation; binary payload is optional hex, never interpreted as code.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `events` | `array` | ja / yes |

### midi_create_notes

Create up to 512 notes/chords in one atomic Undo step. MIDI pitch is the exact 0..127 wire value, start_tick is clip-local at 960 PPQ; no octave conversion.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `notes` | `array` | ja / yes |

### midi_delete_events

Remove exactly the selected event IDs in one Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `event_ids` | `array` | ja / yes |

### midi_delete_notes

Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_ids` | `array` | ja / yes |

### midi_list_events

Read exact CC, bend, program, channel/poly aftertouch, SysEx/meta/raw events. Kinds 0..7 match the existing data model; payload_hex is bounded and never a filesystem path.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `clip_id` | `string` | ja / yes |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### midi_quantize_notes

Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_ids` | `array` | ja / yes |
| `grid_ticks` | `integer` | ja / yes |

### midi_scale_clip

Scale MIDI source time by an explicit rational factor. Retain IDs, pitch, velocity, channels and global clip start; scale note/event times, lengths and source offsets together. Reject collapsed notes or out-of-range results atomically.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `numerator` | `integer` | ja / yes |
| `denominator` | `integer` | ja / yes |

### midi_transform_notes

Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_ids` | `array` | ja / yes |
| `tick_delta` | `integer` | ja / yes |
| `pitch_delta` | `integer` | ja / yes |

### midi_update_events

Atomically update complete existing MIDI-event records by stable ID.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `events` | `array` | ja / yes |

### midi_update_notes

Atomically replace full fields of up to 512 existing notes by stable ID; no partial success on an invalid note.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `notes` | `array` | ja / yes |

### move_audio_clip

Move one audio clip; preserve physical source frames and gain.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |

### move_midi_clip

Move one regular MIDI clip; preserve source-local notes and controllers.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |

### paste_clips

Paste snapshots with fresh clip/note/event IDs and relative timing. Optional track anchors original row offsets; otherwise preserve source tracks. All-or-nothing.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `start_tick` | `integer` | ja / yes |
| `track_id` | `string` | – |

### remove_midi_note

Delete exactly one existing note; undoable.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_id` | `string` | ja / yes |

### resize_audio_clip

Non-destructive audio trim, exact source frames or tempo-aware tick length; reject source overruns. No file writes or implicit looping.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `length_ticks` | `integer` | – |
| `start_tick` | `integer` | – |
| `source_offset_frames` | `integer` | – |
| `length_frames` | `integer` | – |

### resize_midi_clip

Non-destructive visible MIDI window; preserve hidden notes/events. No implicit looping.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `length_ticks` | `integer` | ja / yes |
| `start_tick` | `integer` | – |
| `source_offset_ticks` | `integer` | – |

### set_midi_note_velocity

Edit velocity without changing other note fields.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `clip_id` | `string` | ja / yes |
| `note_id` | `string` | ja / yes |
| `velocity` | `integer` | ja / yes |

### start_midi_analysis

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

### start_midi_audio_diagnosis

Start one bounded read-only detached MIDI/audio signal diagnosis. No project/assignment changes, user files or live playback. Reports actual instrument/pre-insert/post-insert/mixer/master measurements and bank/program conflicts. Default 5 seconds. Poll get_analysis_status, then get_midi_audio_diagnosis; cancel_analysis cancels the private job.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `start_tick` | `number` | – |
| `seconds` | `number` | – |

