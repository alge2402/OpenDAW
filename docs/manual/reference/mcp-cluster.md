# Cluster und Hosts / Cluster and hosts

[Werkzeugreferenz / Tool reference](README.md) · [JSON-Schemas](tools.json)

## Werkzeuge / Tools

- [`cancel_cluster_job`](#cancel_cluster_job)
- [`cluster_assign_host`](#cluster_assign_host)
- [`cluster_get_audio_status`](#cluster_get_audio_status)
- [`cluster_get_connections`](#cluster_get_connections)
- [`cluster_get_gateway_status`](#cluster_get_gateway_status)
- [`cluster_get_host_status`](#cluster_get_host_status)
- [`cluster_get_operation`](#cluster_get_operation)
- [`cluster_get_sync_status`](#cluster_get_sync_status)
- [`cluster_get_transfer_progress`](#cluster_get_transfer_progress)
- [`cluster_list_bindings`](#cluster_list_bindings)
- [`cluster_list_hosts`](#cluster_list_hosts)
- [`cluster_list_tracks`](#cluster_list_tracks)
- [`cluster_request_binding`](#cluster_request_binding)
- [`cluster_select_host`](#cluster_select_host)
- [`cluster_set_playback`](#cluster_set_playback)
- [`get_cluster_job`](#get_cluster_job)
- [`get_cluster_job_result`](#get_cluster_job_result)
- [`get_cluster_worker_capabilities`](#get_cluster_worker_capabilities)
- [`list_cluster_jobs`](#list_cluster_jobs)
- [`retry_cluster_job_locally`](#retry_cluster_job_locally)
- [`submit_cluster_analysis`](#submit_cluster_analysis)
- [`submit_cluster_render`](#submit_cluster_render)

### cancel_cluster_job

Cancel this client's offline job and its isolated computation; late results are rejected.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `job_id` | `string` | ja / yes |

### cluster_assign_host

Assign an unbound controller cluster track to an explicit paired online worker, then request the existing binding workflow. A pending offer is not an accepted binding. Never changes a live binding or migrates content implicitly.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `worker_id` | `string` | ja / yes |

### cluster_get_audio_status

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### cluster_get_connections

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### cluster_get_gateway_status

Read the central MCP entry, authenticated peers, locally saved rights and known actual worker authorization state. Unknown remote rights remain unknown until an owner view is ready. No private keys, permission changes or capability tokens.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### cluster_get_host_status

Read one exact local or paired host identity and current connection state.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |

### cluster_get_operation

Poll this client's C3.9 host edit, resource, editor or coordinated song operation. Pending is never completed success.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `operation_id` | `string` | ja / yes |

### cluster_get_sync_status

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### cluster_get_transfer_progress

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### cluster_list_bindings

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### cluster_list_hosts

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### cluster_list_tracks

Read bounded host-owned track catalog with revision, generation and song ID. Use refresh once then poll without refresh until busy is false.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `host_id` | `string` | ja / yes |
| `refresh` | `boolean` | – |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### cluster_request_binding

Request the existing GUI master-track binding, or accept the supplied current offer. Existing host authorization applies.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `offer_id` | `string` | – |
| `offer_generation` | `string` | – |

### cluster_select_host

Select the same remote editing replica as the GUI. Use the exact local ID to return Home. No implicit local fallback.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `host_id` | `string` | ja / yes |

### cluster_set_playback

Set a controller cluster track's existing live/render/off mode. Render remains asynchronous; read sync/render status, never assume cached audio is ready.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `track_id` | `string` | ja / yes |
| `mode` | `string` | ja / yes |

### get_cluster_job

Read one job owned by this client and permission epoch.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `job_id` | `string` | ja / yes |

### get_cluster_job_result

Read a completed independently validated result description/metrics for this client; no arbitrary worker path is accepted.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `job_id` | `string` | ja / yes |

### get_cluster_worker_capabilities

Read authenticated paired offline worker capabilities, slots and budgets; never grants trust.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

Ohne Eingabeparameter. / No input parameters.

### list_cluster_jobs

Read bounded offline C2 job status pages; no trust or network configuration changes.

Schema annotations / Schema-Annotationen

`readOnlyHint=true`, `destructiveHint=false`, `openWorldHint=false`, `idempotentHint=true`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `offset` | `integer` | – |
| `limit` | `integer` | – |

### retry_cluster_job_locally

Retry a failed/cancelled/lost job locally with a fresh ID and staging destination, preserving existing exports.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `job_id` | `string` | ja / yes |

### submit_cluster_analysis

Analyze one approved local audio file with the existing analyzer. execution: local, auto or worker; worker requires worker_id. Auto may fall back locally. No project edits or output overwrite.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `execution` | `string` | ja / yes |
| `worker_id` | `string` | – |
| `pitch` | `boolean` | – |
| `timeout_seconds` | `integer` | – |
| `priority` | `integer` | – |

### submit_cluster_render

Render an approved saved .opendaw snapshot with all approved SoundFont/sample dependencies. Explicit WAV/FLAC, pcm16/pcm24/float32, rate, channels, range and tail. Unsupported plugins/shared FX reject distribution. Result stays in private staging.

Schema annotations / Schema-Annotationen

`readOnlyHint=false`, `destructiveHint=false`, `openWorldHint=true`, `idempotentHint=false`

| Feld / Field | JSON-Typ / type | Pflicht / Required |
| --- | --- | --- |
| `request_id` | `string` | ja / yes |
| `expected_revision` | `string` | ja / yes |
| `bridge_epoch` | `string` | ja / yes |
| `path` | `string` | ja / yes |
| `execution` | `string` | ja / yes |
| `worker_id` | `string` | – |
| `format` | `string` | ja / yes |
| `encoding` | `string` | ja / yes |
| `sample_rate` | `integer` | ja / yes |
| `channels` | `integer` | ja / yes |
| `region` | `boolean` | ja / yes |
| `tail_seconds` | `number` | ja / yes |
| `timeout_seconds` | `integer` | – |
| `priority` | `integer` | – |

