# Mixer und Automation / Mixer and automation

[Werkzeugreferenz / Tool reference](README.md) · [JSON-Schemas](tools.json)

## Werkzeuge / Tools

- [`add_automation_point`](#add_automation_point)
- [`automation_delete_range`](#automation_delete_range)
- [`automation_put_points`](#automation_put_points)
- [`automation_remove_points`](#automation_remove_points)
- [`automation_set_lane`](#automation_set_lane)
- [`automation_update_points`](#automation_update_points)
- [`effect_reorder`](#effect_reorder)
- [`get_automation_curve_types`](#get_automation_curve_types)
- [`get_automation_segment`](#get_automation_segment)
- [`host_add_automation_point`](#host_add_automation_point)
- [`host_automation_delete_range`](#host_automation_delete_range)
- [`host_automation_put_points`](#host_automation_put_points)
- [`host_automation_remove_points`](#host_automation_remove_points)
- [`host_automation_set_lane`](#host_automation_set_lane)
- [`host_automation_update_points`](#host_automation_update_points)
- [`host_effect_reorder`](#host_effect_reorder)
- [`host_list_automation_points`](#host_list_automation_points)
- [`host_list_automation_targets`](#host_list_automation_targets)
- [`host_remove_automation_point`](#host_remove_automation_point)
- [`host_set_track_mute`](#host_set_track_mute)
- [`host_set_track_pan`](#host_set_track_pan)
- [`host_set_track_solo`](#host_set_track_solo)
- [`host_set_track_volume`](#host_set_track_volume)
- [`host_update_automation_point`](#host_update_automation_point)
- [`list_automation_points`](#list_automation_points)
- [`list_automation_segments`](#list_automation_segments)
- [`list_automation_targets`](#list_automation_targets)
- [`remove_automation_point`](#remove_automation_point)
- [`set_arranger_part_volume`](#set_arranger_part_volume)
- [`set_arranger_volume`](#set_arranger_volume)
- [`set_automation_points`](#set_automation_points)
- [`set_automation_segment_curve`](#set_automation_segment_curve)
- [`set_track_mute`](#set_track_mute)
- [`set_track_pan`](#set_track_pan)
- [`set_track_solo`](#set_track_solo)
- [`set_track_volume`](#set_track_volume)
- [`update_automation_point`](#update_automation_point)

### add_automation_point

Insert exactly one point; duplicate ticks fail. Default outgoing shape is Linear. Enables/shows the target lane by default. One Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `target_id` | `string` | ja / yes |
| `tick` | `integer` | ja / yes |
| `value` | `number` | ja / yes |
| `curve_type` | `integer` | – |
| `enabled` | `boolean` | – |
| `visible` | `boolean` | – |

### automation_delete_range

Remove the explicit inclusive automation range, preserving the existing model's curve semantics.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `first_tick` | `integer` | ja / yes |
| `last_tick` | `integer` | ja / yes |

### automation_put_points

Insert up to 128 native channel/master automation points with explicit curves atomically; duplicate ticks are rejected.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `points` | `array` | ja / yes |

### automation_remove_points

Delete only the explicit existing channel/master automation point IDs, atomically; no implicit lane or range deletion.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `point_ids` | `array` | ja / yes |

### automation_set_lane

Set channel/master volume/pan/mute lane switches and Read/Write/Off mode through the existing mixer. Master channel is 0; unsupported master mute is rejected.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `enabled` | `boolean` | ja / yes |
| `visible` | `boolean` | ja / yes |
| `mode` | `integer` | – |

### automation_update_points

Move/update channel or master automation points by stable ID, including curve and shape amount. One atomic Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `points` | `array` | ja / yes |

### effect_reorder

Reorder an existing FX insert on track or master channel 0. Preserve its plugin slot and native state.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `effect_id` | `string` | ja / yes |
| `index` | `integer` | ja / yes |

### get_automation_curve_types

Six fixed standard interpolation shapes; curve_amount is reserved at 1. Mute and discrete plugin parameters use steps.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### get_automation_segment

Read one segment by its left point ID. Last points have no outgoing segment.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `channel_id` | `string` | – |
| `target` | `integer` | – |
| `slot_id` | `string` | – |
| `parameter` | `string` | – |
| `first_point_id` | `string` | ja / yes |

### host_add_automation_point

Host-aware add_automation_point through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `target_id` | `string` | ja / yes |
| `tick` | `integer` | ja / yes |
| `value` | `number` | ja / yes |
| `curve_type` | `integer` | – |
| `enabled` | `boolean` | – |
| `visible` | `boolean` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_automation_delete_range

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Remove the explicit inclusive automation range, preserving the existing model's curve semantics.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `first_tick` | `integer` | ja / yes |
| `last_tick` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_automation_put_points

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Insert up to 128 native channel/master automation points with explicit curves atomically; duplicate ticks are rejected.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `points` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_automation_remove_points

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Delete only the explicit existing channel/master automation point IDs, atomically; no implicit lane or range deletion.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `point_ids` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_automation_set_lane

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set channel/master volume/pan/mute lane switches and Read/Write/Off mode through the existing mixer. Master channel is 0; unsupported master mute is rejected.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `enabled` | `boolean` | ja / yes |
| `visible` | `boolean` | ja / yes |
| `mode` | `integer` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_automation_update_points

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Move/update channel or master automation points by stable ID, including curve and shape amount. One atomic Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `target` | `integer` | ja / yes |
| `points` | `array` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_effect_reorder

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Reorder an existing FX insert on track or master channel 0. Preserve its plugin slot and native state.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | ja / yes |
| `effect_id` | `string` | ja / yes |
| `index` | `integer` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_list_automation_points

Host-aware list_automation_points through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `target_id` | `string` | ja / yes |
| `start_tick` | `integer` | – |
| `end_tick` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_list_automation_targets

Host-aware list_automation_targets through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | – |
| `target_type` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_remove_automation_point

Host-aware remove_automation_point through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `target_id` | `string` | ja / yes |
| `point_id` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_set_track_mute

Host-aware set_track_mute through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `value` | `boolean` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_set_track_pan

Host-aware set_track_pan through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `value` | `number` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_set_track_solo

Host-aware set_track_solo through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `value` | `boolean` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_set_track_volume

Host-aware set_track_volume through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `value` | `number` | ja / yes |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### host_update_automation_point

Host-aware update_automation_point through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `target_id` | `string` | ja / yes |
| `point_id` | `string` | ja / yes |
| `tick` | `integer` | – |
| `value` | `number` | – |
| `curve_type` | `integer` | – |
| `enabled` | `boolean` | – |
| `visible` | `boolean` | – |
| `host_id` | `string` | ja / yes |
| `host_revision` | `string` | ja / yes |
| `host_generation` | `string` | ja / yes |
| `song_id` | `string` | ja / yes |

### list_automation_points

Read stable point IDs, global song ticks, values and outgoing shapes, including empty lanes. Bounds are inclusive; revision-safe pagination.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `target_id` | `string` | ja / yes |
| `start_tick` | `integer` | – |
| `end_tick` | `integer` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_automation_segments

List adjacent stable point IDs and outgoing curve metadata. Channel 0 is master; slot_id selects a VST3 parameter instead.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `channel_id` | `string` | – |
| `target` | `integer` | – |
| `slot_id` | `string` | – |
| `parameter` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### list_automation_targets

Discover exact opaque target_id values for master, tracks, loaded VST3 parameters and MIDI CC/pitch bend. Values use the reported domain; never guess parameter IDs.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `track_id` | `string` | – |
| `target_type` | `string` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |
| `revision` | `string` | – |

### remove_automation_point

Remove exactly the addressed point, undoably. Requires Edit and Destructive permissions; no other target changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=true`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `target_id` | `string` | ja / yes |
| `point_id` | `string` | ja / yes |

### set_arranger_part_volume

Set one accompaniment part gain and enabled flag through the existing mixer.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `part` | `integer` | ja / yes |
| `volume` | `number` | ja / yes |
| `enabled` | `boolean` | – |

### set_arranger_volume

Set global accompaniment gain; existing master processing retained.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `volume` | `number` | ja / yes |

### set_automation_points

Atomic insert/update/replace_range, max 128 points. update requires point_id on every record. replace_range requires inclusive bounds and Destructive permission; empty array explicitly clears only that range. One revision and one Undo step.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `target_id` | `string` | ja / yes |
| `strategy` | `string` | ja / yes |
| `start_tick` | `integer` | – |
| `end_tick` | `integer` | – |
| `enabled` | `boolean` | – |
| `visible` | `boolean` | – |
| `points` | `array` | ja / yes |

### set_automation_segment_curve

Set only an adjacent segment's shape as one undoable edit. Requires current revision, bridge epoch and request ID. Rejects mute/discrete targets.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `channel_id` | `string` | – |
| `target` | `integer` | – |
| `slot_id` | `string` | – |
| `parameter` | `string` | – |
| `first_point_id` | `string` | ja / yes |
| `last_point_id` | `string` | ja / yes |
| `curve_type` | `integer` | ja / yes |

### set_track_mute

Set track mute.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `value` | `boolean` | ja / yes |

### set_track_pan

Set track pan (-1 left, +1 right).

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `value` | `number` | ja / yes |

### set_track_solo

Set track solo.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `value` | `boolean` | ja / yes |

### set_track_volume

Set linear track gain (1 = unity).

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `value` | `number` | ja / yes |

### update_automation_point

Patch a stable point ID without replacing other points. Omitted tick/value/shape remain unchanged; reject collisions and discrete nonlinear curves.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `target_id` | `string` | ja / yes |
| `point_id` | `string` | ja / yes |
| `tick` | `integer` | – |
| `value` | `number` | – |
| `curve_type` | `integer` | – |
| `enabled` | `boolean` | – |
| `visible` | `boolean` | – |

