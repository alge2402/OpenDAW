# OpenDAW 1.0.1 MCP-Referenz

[Handbuch / Manual](README.md)

Alle 461 registrierten Werkzeuge sind alphabetisch aufgeführt. Die 13 DSP-Werkzeuge haben außerdem Ausgabeschemas. Die englischen Standardbeschreibungen stammen wörtlich aus dem veröffentlichten Schema. Feldnamen, Typen und zulässige Werte entsprechen der Schnittstelle. [Vollständiges JSON](../reference/tools.json)

## Transport, Freigaben und Fehler

Initialisiere die Clientverbindung, prüfe `ping` und folge bei `tools/list` jedem `nextCursor`. Ein Beispiel zeigt das Argumentobjekt für `tools/call` mit dem jeweiligen Namen. Ersetze Beispielwerte durch aktuelle IDs, Datei- und Objektnamen. `expected_revision` und `bridge_epoch` kommen aus der laufenden Anwendung. Erzeuge für eine neue Änderung eine neue `request_id`. Benutze bei der Wiederholung derselben ausdrücklich genehmigten Anfrage die identischen Werte.

`READ_ONLY=1` legt die Transportgrenze fest. Mit Wert `0` entscheidet weiterhin OpenDAW über Gruppenfreigabe, Zielhost, erlaubte Verzeichnisse und eine mögliche Einzelbestätigung. Schreibgruppen können bei verschachtelten Aufrufen von deren Argumenten abhängen. Cluster- und externe Dateioperationen haben zusätzliche Prüfungen. Die Beispiele führen keine Aktionen selbst aus.

| Meldung | Prüfung |
| --- | --- |
| `invalid_arguments` | Typ, Pflichtfelder, Wertebereich und erlaubte Felder im Schema prüfen. |
| `permission_denied`, `transport_read_only` | Transportmodus, Sitzung oder freigegebene Gruppen prüfen. |
| `approval_required` | Exakte Aktion in der DAW prüfen und gegebenenfalls bestätigen. Dann dieselbe Anfrage innerhalb der Frist wiederholen. |
| `path_denied` | Zielpfad und lokal freigegebene Verzeichnisse prüfen. |
| `stale_revision`, `request_id_conflict` | Zustand neu lesen oder für eine andere Aktion eine neue ID verwenden. |
| `not_found`, `busy`, `command_failed` | Existenz des Ziels, Geräte- und Jobstatus sowie die konkrete Meldung prüfen. |
| `not_supported` | Vier Light-Guide-Einträge werden aus Kompatibilitätsgründen geführt. |
| HTTP 401 / 403 | Authentifizierung sowie Host- und Origin-Konfiguration prüfen. |

Die Fehler sind Beispiele aus dem Produkt. Einzelne Befehle können zusätzliche fachliche Meldungen liefern. Für Datei- und Renderoperationen die ausgegebene Operations-ID verwenden und den Status abfragen. Die vier `get/set_light_guide_…`-Einträge bleiben ohne Gerätezugriff.

## Werkzeuge A

### add_automation_point

Insert exactly one point; duplicate ticks fail. Default outgoing shape is Linear. Enables/shows the target lane by default. One Undo step.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `target_id` · Pflicht · string [1–1024] chars
- `tick` · Pflicht · integer [0.0–3840000000.0]
- `value` · Pflicht · number [-1.0–16383.0]
- `curve_type` · optional · integer [0.0–5.0]
- `enabled` · optional · boolean
- `visible` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "target_id": "example", "tick": 1, "value": 1}`

### add_marker

Add a marker at a mapped musical position.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars
- `bar` · Pflicht · integer [1.0–1000000.0]
- `beat` · optional · integer [1.0–32.0]
- `tick` · optional · integer [0.0–3839.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example", "bar": 1}`

### add_midi_note

Create a note, preserving independent MIDI channel.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `pitch` · Pflicht · integer [0.0–127.0]
- `start_tick` · Pflicht · integer [0.0–3840000000.0]
- `length_ticks` · Pflicht · integer [1.0–3840000000.0]
- `velocity` · Pflicht · integer [1.0–127.0]
- `channel` · optional · integer [1.0–16.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "pitch": 1, "start_tick": 1, "length_ticks": 1, "velocity": 1}`

### add_style_pattern_note

Add one style note through validated undoable project editing.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `section` · Pflicht · integer [0.0–7.0]
- `part` · Pflicht · integer [0.0–4.0]
- `tick` · Pflicht · integer [0.0–30719.0]
- `length` · Pflicht · integer [1.0–30720.0]
- `degree` · Pflicht · integer [0.0–127.0]
- `octave` · Pflicht · integer [-2.0–2.0]
- `chromatic` · Pflicht · integer [0.0–11.0]
- `velocity` · Pflicht · integer [1.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "section": 1, "part": 1, "tick": 1, "length": 1, "degree": 1, "octave": 1, "chromatic": 1, "velocity": 1}`

### add_track_fx

Append a validated VST3 audio effect asynchronously on the existing graph worker. Returns its new slot ID; poll get_track_fx for actual readiness. One Undo step.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `plugin_class_id` · Pflicht · string [1–32] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "plugin_class_id": "example"}`

### analyze_sample

Queue decoded format metadata, peak and RMS analysis for one sample. Poll get_sample_index_status and then read get_sample_info.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `library_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sample_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "library_id": "1", "sample_id": "1"}`

### arranger_record_start

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### arranger_record_stop

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### arranger_start

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### arranger_stop

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### arranger_sync_start

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### arranger_trigger_break

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### arranger_trigger_ending

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### arranger_trigger_fill

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### arranger_trigger_intro

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### assign_sampler_instrument

Insert an empty native sampler on a MIDI track with no SoundFont or VST3 instrument. An existing native sampler is retained.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1"}`

### assign_soundfont_instrument

Assign a prepared project SoundFont by ID. font_id 0 uses the prepared default; existing plugins require destructive permission.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `font_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · Pflicht · integer [0.0–16383.0]
- `program` · Pflicht · integer [0.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "font_id": "1", "bank": 1, "program": 1}`

### attach_vst3_instrument

Attach one exact scanner entry to an existing empty MIDI instrument slot, or reuse the matching instance. Never replaces an assigned instrument.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `plugin_key` · Pflicht · string [1–256] chars
- `class_id` · Pflicht · string [1–32] chars
- `version` · Pflicht · string [1–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "plugin_key": "example", "class_id": "example", "version": "example"}`

### audio_input_route

Set the existing owner audio-input route and monitoring state. Track 0 explicitly clears the route. Does not open files or start recording. Runtime-only singleton, never part of an atomic model batch.

**Schreibzugriff · lokale Freigabe · Spuren und Transport, Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `first_input` · Pflicht · integer [0.0–127.0]
- `channels` · Pflicht · integer [1.0–2.0]
- `monitor` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "first_input": 1, "channels": 1, "monitor": false}`

### audio_set_clip

Set existing audio-clip gain and enabled state atomically without changing its file.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `gain` · Pflicht · number [0.0–4.0]
- `enabled` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "gain": 1, "enabled": false}`

### automation_delete_range

Remove the explicit inclusive automation range, preserving the existing model's curve semantics.

**Schreibzugriff · lokale Freigabe · Mixer und Automation · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `first_tick` · Pflicht · integer [0.0–3840000000.0]
- `last_tick` · Pflicht · integer [0.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "first_tick": 1, "last_tick": 1}`

### automation_put_points

Insert up to 128 native channel/master automation points with explicit curves atomically; duplicate ticks are rejected.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `points` · Pflicht · array [1–128] items → object {tick: integer [0.0–3840000000.0], value: number [-1–4], curve_type: integer [0.0–5.0]}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "points": [{"tick": 1, "value": 1, "curve_type": 1}]}`

### automation_remove_points

Delete only the explicit existing channel/master automation point IDs, atomically; no implicit lane or range deletion.

**Schreibzugriff · lokale Freigabe · Mixer und Automation · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `point_ids` · Pflicht · array [1–128] items, unique → string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "point_ids": ["1"]}`

### automation_set_lane

Set channel/master volume/pan/mute lane switches and Read/Write/Off mode through the existing mixer. Master channel is 0; unsupported master mute is rejected.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `enabled` · Pflicht · boolean
- `visible` · Pflicht · boolean
- `mode` · optional · integer [0.0–2.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "enabled": false, "visible": false}`

### automation_update_points

Move/update channel or master automation points by stable ID, including curve and shape amount. One atomic Undo step.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `points` · Pflicht · array [1–128] items → object {point_id: string, UInt64 decimal, tick: integer [0.0–3840000000.0], value: number [-1–2], curve_type: integer [0.0–5.0], curve_amount: number [1–1]}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "points": [{"point_id": "1", "tick": 1, "value": 1, "curve_type": 1, "curve_amount": 1}]}`

## Werkzeuge C

### cancel_analysis

Request cancellation of this client's analysis job. No project changes. Permission epoch changes also revoke handles and cancel their jobs.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"analysis_id": "1"}`

### cancel_cluster_job

Cancel this client's offline job and its isolated computation; late results are rejected.

**Schreibzugriff · lokale Freigabe · Cluster**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `job_id` · Pflicht · string [1–32] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "job_id": "example"}`

### cancel_export

Cancel this client's active export; staged data is removed before terminal cancellation.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `operation_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "operation_id": "1"}`

### cancel_operation

Cancel queued/read preparation before commit. An in-progress filesystem write cannot be cancelled; poll its result.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `operation_id` · Pflicht · string [1–96] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "operation_id": "example"}`

### cancel_sample_scan

Cancel this client's active sample scan or analysis.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### clip_duplicate

Duplicate a regular MIDI/audio clip at an explicit owner-local track/time, with fresh content IDs. Audio media remains shared; no file or format change.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `start_tick` · Pflicht · integer [0.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "track_id": "1", "start_tick": 1}`

### clip_resize

Resize/trim a regular clip using the existing GUI transaction. Optional source offsets are type-specific. Audio is not stretched.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `start_tick` · Pflicht · integer [0.0–3840000000.0]
- `length_ticks` · Pflicht · integer [1.0–3840000000.0]
- `source_offset_ticks` · optional · integer [0.0–3840000000.0]
- `source_offset_frames` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "start_tick": 1, "length_ticks": 1}`

### close_project

Close the current song and return to an empty project. A clean local song needs normal edit permission. Unsaved changes require explicit discard approval.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### cluster_assign_host

Assign an unbound controller cluster track to an explicit paired online worker, then request the existing binding workflow. A pending offer is not an accepted binding. Never changes a live binding or migrates content implicitly.

**Schreibzugriff · lokale Freigabe · Cluster**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `worker_id` · Pflicht · string [1–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "worker_id": "example"}`

### cluster_get_audio_status

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### cluster_get_connections

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### cluster_get_gateway_status

Read the central MCP entry, authenticated peers, locally saved rights and known actual worker authorization state. Unknown remote rights remain unknown until an owner view is ready. No private keys, permission changes or capability tokens.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### cluster_get_host_status

Read one exact local or paired host identity and current connection state.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars

Beispielargumente · `{"host_id": "example"}`

### cluster_get_operation

Poll this client's C3.9 host edit, resource, editor or coordinated song operation. Pending is never completed success.

**Leseannotation · zulässige Sitzung**

- `operation_id` · Pflicht · string [1–96] chars

Beispielargumente · `{"operation_id": "example"}`

### cluster_get_sync_status

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### cluster_get_transfer_progress

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### cluster_list_bindings

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### cluster_list_hosts

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### cluster_list_tracks

Read bounded host-owned track catalog with revision, generation and song ID. Use refresh once then poll without refresh until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### cluster_request_binding

Request the existing GUI master-track binding, or accept the supplied current offer. Existing host authorization applies.

**Schreibzugriff · lokale Freigabe · Cluster**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offer_id` · optional · string [1–64] chars
- `offer_generation` · optional · string [1–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1"}`

### cluster_select_host

Select the same remote editing replica as the GUI. Use the exact local ID to return Home. No implicit local fallback.

**Schreibzugriff · lokale Freigabe · Cluster**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example"}`

### cluster_set_playback

Set a controller cluster track's existing live/render/off mode. Render remains asynchronous; read sync/render status, never assume cached audio is ready.

**Schreibzugriff · lokale Freigabe · Cluster**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `mode` · Pflicht · string ∈ live, render, off [1–8] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "mode": "live"}`

### commit_arranger_to_midi

Atomically convert a complete stopped take into input/control and generated drum/bass/chord clips. Reject incomplete/overflowed takes; disable live generation to prevent doubling.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### copy_clips

Copy 1..64 regular MIDI/audio clips into the shared in-process clipboard. Does not change project revision/history.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_ids` · Pflicht · array [1–64] items, unique → string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_ids": ["1"]}`

### create_audio_track

Create one named audio track, one Undo step.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example"}`

### create_keyboard_zone

Create one of at most four zones. Without track_id, allocate one MIDI instrument track. No track is created by key presses.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example"}`

### create_midi_clip

Create a MIDI clip at a musical position.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · Pflicht · string [1–128] chars
- `bar` · Pflicht · integer [1.0–1000000.0]
- `beat` · optional · integer [1.0–32.0]
- `tick` · optional · integer [0.0–3839.0]
- `length_ticks` · Pflicht · integer [1.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "name": "QA example", "bar": 1, "length_ticks": 1}`

### create_midi_track

Create one named MIDI track, one Undo step.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA MIDI"}`

### create_style

Create an editable version-2 style with eight independent blank sections and five parts. Existing project history is undoable.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example"}`

### create_submix_group

Atomically create a Unicode-named bus, optional opaque ARGB colour, root sibling position and initial MIDI/audio members. One revision/Undo step; invalid members reject the entire operation.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars
- `colour` · optional · integer [4278190080.0–4294967295.0]
- `index` · optional · integer [0.0–255.0]
- `track_ids` · optional · array […–60] items, unique → string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example"}`

### cut_clips

Copy and remove 1..64 clips as one atomic Undo step.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_ids` · Pflicht · array [1–64] items, unique → string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_ids": ["1"]}`

## Werkzeuge D

### delete_audio_clip

Delete an audio clip instance; retain the external source file.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1"}`

### delete_keyboard_zone

Remove zone routing, retain its DAW track and clips.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `zone_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "zone_id": "1"}`

### delete_marker

Delete one marker; undoable.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `marker_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "marker_id": "1"}`

### delete_midi_clip

Delete a MIDI clip instance, undoably.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1"}`

### delete_sampler_zone

Delete an undoable native sampler zone while leaving its source file intact.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `zone_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "zone_id": "1"}`

### discard_arranger_take

Queue bounded arranger control on the existing audio engine. Stop is immediate; section transitions use bar boundaries. Check get_arranger_status for acknowledgement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### dj_add_fx

Append filter, delay, reverb or a validated catalog vst3 effect. Both decks must be paused; native instances remain independent of DAW inserts.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `kind` · Pflicht · string [1–12] chars
- `plugin_class_id` · optional · string [1–32] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "kind": "example", "expected_dj_revision": "1"}`

### dj_add_library_folder

Add an approved folder reference and scan asynchronously. Every configured root must be inside the current grant.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw", "expected_dj_revision": "1"}`

### dj_analyze_bpm

Reanalyse an approved source asynchronously; reports confidence and half/double ambiguity.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "expected_dj_revision": "1"}`

### dj_cancel_job

Cancel this client's pending DJ file operation before commit.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_configure_outputs

Configure active outputs on the existing device service. Only mono/stereo or even multichannel counts are valid; poll actual device readiness.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `output_start` · Pflicht · integer [0.0–126.0]
- `output_channels` · Pflicht · integer [1.0–32.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "output_start": 1, "output_channels": 1, "expected_dj_revision": "1"}`

### dj_create_playlist

Create an empty named DJ playlist in one undoable owner-thread transaction.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–256] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example", "expected_dj_revision": "1"}`

### dj_cue

Return the selected deck to source zero, paused; exits its loop.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "expected_dj_revision": "1"}`

### dj_delete_hot_cue

Clear one stored hot cue.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `slot` · Pflicht · integer [0.0–7.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "slot": 1, "expected_dj_revision": "1"}`

### dj_delete_playlist

Remove a playlist reference and its entries, never audio files; undoable.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `playlist_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "playlist_id": "1", "expected_dj_revision": "1"}`

### dj_duplicate_playlist

Duplicate an approved playlist with fresh stable IDs in one undoable transaction.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `playlist_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · Pflicht · string [1–256] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "playlist_id": "1", "name": "QA example", "expected_dj_revision": "1"}`

### dj_edit_automix_queue

Actions add library track_ids, replace from playlist_id, move/next/remove entry_id, or clear. Removing/replacing additionally requires Destructive. All are undoable.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `action` · Pflicht · string [1–16] chars
- `playlist_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_ids` · optional · array […–64] items, unique → string, UInt64 decimal
- `entry_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `index` · optional · integer [0.0–63.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "action": "example", "expected_dj_revision": "1"}`

### dj_edit_hot_cue

Rename or recolor an existing cue without moving or requantizing it.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `slot` · Pflicht · integer [0.0–7.0]
- `name` · optional · string [0–256] chars
- `colour` · optional · integer [0.0–4294967295.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "slot": 1, "expected_dj_revision": "1"}`

### dj_export_mix

Convert a completed approved WAV to fresh WAV/FLAC/MP3 with the existing encoders and real high-rate SRC.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `source` · Pflicht · string [1–4096] chars
- `path` · Pflicht · string [1–4096] chars
- `format` · Pflicht · string [1–4] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "source": "example", "path": "QA/example.opendaw", "format": "exam", "expected_dj_revision": "1"}`

### dj_get_recording_status

Actual post-master WAV writer state, written frames and errors; cue is excluded.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### dj_get_workspace_status

Asynchronous DJ file operation and separate session dirty state.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### dj_open_playlist

Open an independent .odplaylist as a fresh undoable playlist. Revalidate all referenced paths, epoch and DJ revision at commit. Does not fill queue/start playback; use existing dj_edit_automix_queue replace then dj_start_automix. Poll workspace status for playlist_id.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw", "expected_dj_revision": "1"}`

### dj_open_session

Parse bounded .odj on worker, recheck all media/library references and permission epoch before paused commit. Dirty DJ replacement requires destructive permission.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw", "expected_dj_revision": "1"}`

### dj_pause

Pause only the selected independent deck.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "expected_dj_revision": "1"}`

### dj_pause_automix

Pause the automix and its owned deck transports; retains positions and fader.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_play

Play one prepared deck on an actually running shared audio device.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "expected_dj_revision": "1"}`

### dj_playlist_add_tracks

Append up to 64 approved library track IDs atomically; no changes to source audio.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `playlist_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_ids` · optional · array […–64] items, unique → string, UInt64 decimal
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "playlist_id": "1", "expected_dj_revision": "1"}`

### dj_playlist_move_track

Move a stable playlist entry to its new index; one Undo step.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `playlist_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `entry_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `index` · Pflicht · integer [0.0–63.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "playlist_id": "1", "entry_id": "1", "index": 1, "expected_dj_revision": "1"}`

### dj_playlist_remove_tracks

Remove specified stable entries without deleting files; one Undo step.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `playlist_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `entry_ids` · optional · array […–64] items, unique → string, UInt64 decimal
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "playlist_id": "1", "expected_dj_revision": "1"}`

### dj_redo_library_edit

Redo one persistent DJ collection/settings transaction after validating restored paths.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_relink_deck

Relink a failed DJ session reference while retaining cues, grid, loop and mixer.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `path` · Pflicht · string [1–4096] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "path": "QA/example.opendaw", "expected_dj_revision": "1"}`

### dj_remove_fx

Remove one DJ insert while both decks are paused.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "slot_id": "1", "expected_dj_revision": "1"}`

### dj_remove_library_folder

Remove a folder reference only; never deletes media.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `index` · Pflicht · integer [0.0–63.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "index": 1, "expected_dj_revision": "1"}`

### dj_rename_playlist

Rename a DJ playlist, preserving stable identities and order; undoable.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `playlist_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · Pflicht · string [1–256] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "playlist_id": "1", "name": "QA example", "expected_dj_revision": "1"}`

### dj_rescan_library

Rescan approved roots with bounded recursion and no junction/symlink traversal.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_reset_deck_meters

Clear this deck's actual pre-fader stereo peak-hold/clip memory on the next audio block. Meter samples do not dirty the DAW or DJ data history.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "expected_dj_revision": "1"}`

### dj_resume_automix

Explicitly resume a paused unchanged owned mix after rechecking all media permissions.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_save_playlist

Save a whole approved playlist independently as versioned .odplaylist. Same worker/checkpoint as GUI. Default no overwrite; explicit overwrite requires Destructive. Poll dj_get_workspace_status.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `playlist_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `path` · Pflicht · string [1–4096] chars
- `overwrite` · optional · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "playlist_id": "1", "path": "QA/example.opendaw", "expected_dj_revision": "1"}`

### dj_save_session

Capture paused native effect state, write separate .odj versions 1/2 asynchronously, including playlists, queue and automix settings. Overwrite additionally requires destructive permission.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `overwrite` · optional · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw", "expected_dj_revision": "1"}`

### dj_seek

Seek the selected source in seconds, rounded to its source sample frame.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `seconds` · Pflicht · number [0.0–86400.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "seconds": 1, "expected_dj_revision": "1"}`

### dj_set_automix_settings

Patch automix settings atomically and undoably. Profiles simple_fade, beatmatch, outro_intro, loop, energy. Beat lengths 4/8/16/32. Active plans must be paused first.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `profile` · optional · string [1–24] chars
- `beats` · optional · integer [4.0–32.0]
- `seconds` · optional · number [0.1–120.0]
- `seconds_mode` · optional · boolean
- `tempo_limit` · optional · number [0.0–0.25]
- `match_tempo` · optional · boolean
- `beat_sync` · optional · boolean
- `match_energy` · optional · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_set_bpm

Manual BPM correction; does not move existing cue positions.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `bpm` · Pflicht · number [20.0–400.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "bpm": 20.0, "expected_dj_revision": "1"}`

### dj_set_channel_gain

DJ channel pre-fader gain.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `value` · Pflicht · number [0.0–4.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "value": 1, "expected_dj_revision": "1"}`

### dj_set_channel_volume

DJ channel fader; independent prelisten remains available.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `value` · Pflicht · number [0.0–1.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "value": 1.0, "expected_dj_revision": "1"}`

### dj_set_crossfader

Smoothed crossfader; optional linear or equal_power curve, endpoints isolate A/B.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `value` · Pflicht · number [0.0–1.0]
- `curve` · optional · string [1–16] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "value": 1.0, "expected_dj_revision": "1"}`

### dj_set_eq

Smoothed low/mid/high linear gain; zero kills that complementary band.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `band` · Pflicht · integer [0.0–2.0]
- `value` · Pflicht · number [0.0–4.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "band": 1, "value": 1, "expected_dj_revision": "1"}`

### dj_set_fx_bypass

Latency-preserving smoothed host bypass on the independent DJ instance.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bypass` · Pflicht · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "slot_id": "1", "bypass": false, "expected_dj_revision": "1"}`

### dj_set_fx_parameter

Set a normalized generic DJ effect parameter through existing RT-safe plugin controls.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `parameter` · Pflicht · string [1–128] chars
- `value` · Pflicht · number [0.0–1.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "slot_id": "1", "parameter": "example", "value": 1.0, "expected_dj_revision": "1"}`

### dj_set_grid

Set the first beat of a fixed-tempo grid; variable-tempo grids are not supported.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `first_beat_seconds` · Pflicht · number [-60.0–86400.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "first_beat_seconds": 1, "expected_dj_revision": "1"}`

### dj_set_headphone_cue

Select pre-fader/pre-crossfader deck cue on genuinely separate active outputs.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `enabled` · Pflicht · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "enabled": false, "expected_dj_revision": "1"}`

### dj_set_headphone_volume

Smoothed independent headphone bus gain.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `value` · Pflicht · number [0.0–1.5]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "value": 1, "expected_dj_revision": "1"}`

### dj_set_hot_cue

Set one of eight source-frame cues, optional UTF8 name and ARGB color.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `slot` · Pflicht · integer [0.0–7.0]
- `seconds` · Pflicht · number [0.0–86400.0]
- `name` · optional · string [0–256] chars
- `colour` · optional · integer [0.0–4294967295.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "slot": 1, "seconds": 1, "expected_dj_revision": "1"}`

### dj_set_loop

Actions set, in, out, beats, scale, enabled or exit. Required action fields are checked before mutation.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `action` · Pflicht · string [1–16] chars
- `in_seconds` · optional · number [0.0–86400.0]
- `out_seconds` · optional · number [0.0–86400.0]
- `beats` · optional · number [0.25–32.0]
- `factor` · optional · number [0.5–2.0]
- `enabled` · optional · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "action": "example", "expected_dj_revision": "1"}`

### dj_set_master

Smoothed DJ master gain, independent of the saved DAW mixer.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `value` · Pflicht · number [0.0–1.5]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "value": 1, "expected_dj_revision": "1"}`

### dj_set_midi_crossfader

Prepare shared MIDI CC crossfader mapping; channel 0 omni, controller -1 disabled, no DAW notes or project-format changes.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel` · Pflicht · integer [0.0–16.0]
- `controller` · Pflicht · integer [-1.0–127.0]
- `reversed` · optional · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel": 1, "controller": 1, "expected_dj_revision": "1"}`

### dj_set_quantize

Enable source-grid quantization for new cues and loops.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `enabled` · Pflicht · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "enabled": false, "expected_dj_revision": "1"}`

### dj_set_routing

Assign distinct active stereo output pairs. No independent cue is claimed on stereo-only hardware.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `master_pair` · Pflicht · integer [0.0–15.0]
- `cue_pair` · Pflicht · integer [0.0–15.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "master_pair": 1, "cue_pair": 1, "expected_dj_revision": "1"}`

### dj_set_sync

One-way tempo/beat sync, no cycles. Off retains rate and position.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `slave` · Pflicht · integer [0.0–1.0]
- `master` · Pflicht · integer [0.0–1.0]
- `enabled` · Pflicht · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "slave": 1, "master": 1, "enabled": false, "expected_dj_revision": "1"}`

### dj_set_tempo

Set varispeed (.5..2) or preserve_pitch (.75..1.5). Genuine worker time stretch preserves pitch within documented limits.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `speed` · Pflicht · number [0.5–2.0]
- `mode` · optional · string [1–24] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "speed": 1, "expected_dj_revision": "1"}`

### dj_skip_automix_next

Skip the next queue entry and prepare the following approved file; refuses during an active fade.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_start_automix

Explicitly start the approved queue using the existing decks, real shared device, asynchronous analysis and audio-clock crossfader. Refuses manually occupied decks.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_start_recording

Create a fresh WAV inside the approved folder and record the actual post-master stereo mix asynchronously. Never overwrites.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw", "expected_dj_revision": "1"}`

### dj_stop_automix

Stop automation and freeze the fader. Existing deck playback stays under manual control.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_stop_recording

Stop the DJ WAV writer without blocking the GUI; poll recording status for completion.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_take_over_automix

Immediately relinquish automation without changing deck playback or jumping the crossfader.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### dj_trigger_hot_cue

Trigger a stored cue on actual audio hardware; exits the deck loop.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `slot` · Pflicht · integer [0.0–7.0]
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "slot": 1, "expected_dj_revision": "1"}`

### dj_undo_library_edit

Undo one persistent DJ collection/settings transaction after validating restored paths. DAW Undo history is independent.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dj_revision": "1"}`

### duplicate_clips

Duplicate a group after its common end, preserving relative timing and tracks, as one Undo step.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_ids` · Pflicht · array [1–64] items, unique → string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_ids": ["1"]}`

### duplicate_performance_preset

Duplicate one library preset, never overwrite.

**Schreibzugriff · lokale Freigabe · Instrumente, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars
- `new_name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example", "new_name": "example"}`

### duplicate_sampler_zone

Duplicate a zone with a fresh ID. The copy starts disabled for safe mapping.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `zone_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "zone_id": "1"}`

### duplicate_style

Duplicate the current style with new identity; bundled files remain untouched.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example"}`

## Werkzeuge E

### edit_arranger_part

Shared dynamic arranger command, 1..16 parts: add/remove/duplicate/move/update, route (section enabled/target/channel/velocity), drum_map. Remove needs Destructive. Roles drums/bass/chord/pad/phrase/melodic = 0..5. Returns created track ID; existing track instrument tools assign SF/Sampler/VST. Reorders all eight section patterns and routes atomically, one Undo step.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `action` · Pflicht · string [1–16] chars
- `part` · optional · integer [0.0–15.0]
- `index` · optional · integer [0.0–15.0]
- `name` · optional · string [0–256] chars
- `role` · optional · integer [0.0–5.0]
- `enabled` · optional · boolean
- `channel` · optional · integer [0.0–16.0]
- `volume` · optional · number [0.0–2.0]
- `pan` · optional · number [-1.0–1.0]
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `register` · optional · integer [0.0–127.0]
- `low` · optional · integer [0.0–127.0]
- `high` · optional · integer [0.0–127.0]
- `instrument_hint` · optional · string [0–256] chars
- `section` · optional · integer [0.0–7.0]
- `target` · optional · integer [-1.0–15.0]
- `velocity_percent` · optional · integer [1.0–200.0]
- `source_key` · optional · integer [0.0–127.0]
- `destination_key` · optional · integer [0.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "action": "example"}`

### edit_clips

Atomic 1..64 move/resize/delete records. Delete additionally requires Destructive. Same commands as Arranger gestures; reject incompatible tracks/ranges without partial writes.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `edits` · Pflicht · array [1–64] items → object {clip_id: string, UInt64 decimal, action: string […–12] chars, track_id: string, UInt64 decimal, start_tick: integer [0–3840000000.0], length_ticks: integer [0–3840000000.0], source_offset_ticks: integer [0–3840000000.0], source_offset_frames: integer [0–9007199254740991.0], length_frames: integer [0–9007199254740991.0]}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "edits": [{"clip_id": "1", "action": "example"}]}`

### edit_dynamic_style_pattern

Existing style-pattern engine for all dynamic parts. Actions add/update/remove/replace/clear/duplicate/quantize/import. Stable note IDs; replace/clear/duplicate/import require Destructive when the addressed pattern contains notes. Remove always requires Destructive. All mutations use common DAW revision/history.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `action` · Pflicht · string [1–16] chars
- `part` · Pflicht · integer [0.0–15.0]
- `section` · Pflicht · integer [0.0–7.0]
- `note_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · integer [0.0–122879.0]
- `length` · optional · integer [1.0–122880.0]
- `degree` · optional · integer [0.0–6.0]
- `octave` · optional · integer [-8.0–8.0]
- `velocity` · optional · integer [1.0–127.0]
- `chromatic` · optional · integer [-127.0–127.0]
- `source_part` · optional · integer [0.0–15.0]
- `source_section` · optional · integer [0.0–7.0]
- `grid` · optional · integer [1.0–3840.0]
- `clip_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `reference_midi` · optional · integer [0.0–127.0]
- `chord_type` · optional · integer [0.0–8.0]
- `allow_chromatic` · optional · boolean
- `notes` · optional · array […–512] items → object {tick: integer [0.0–122879.0], length: integer [1.0–122880.0], degree: integer [0.0–6.0], octave: integer [-8.0–8.0], velocity: integer [1.0–127.0], chromatic: integer [-127.0–127.0]}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "action": "example", "part": 1, "section": 1}`

### edit_soundfont_editor

Same undoable SoundFont edits as GUI. scope project: new/metadata/undo/redo/return; instrument: put/delete/duplicate; preset: put/delete/duplicate; zone: put/delete/duplicate/move; sample: rename/delete/purge. ID 0 creates. Put patches existing fields, preset instrument_ids assigns instruments. Destructive permission for delete/purge and explicit dirty discard. Frame end/loop_end are exclusive; envelope times are SF2 timecents. No MIDI capture or preview ownership changes.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_editor_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `scope` · Pflicht · string [1–16] chars
- `action` · Pflicht · string [1–16] chars
- `id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `instrument_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sample_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [0–256] chars
- `author` · optional · string [0–256] chars
- `description` · optional · string [0–4096] chars
- `discard` · optional · boolean
- `remove_references` · optional · boolean
- `instrument_ids` · optional · array […–256] items, unique → string, UInt64 decimal
- `index` · optional · integer [0.0–2047.0]
- `bank` · optional · integer [0.0–128.0]
- `program` · optional · integer [0.0–127.0]
- `enabled` · optional · boolean
- `key_low` · optional · integer [0.0–127.0]
- `key_high` · optional · integer [0.0–127.0]
- `velocity_low` · optional · integer [0.0–127.0]
- `velocity_high` · optional · integer [0.0–127.0]
- `root_key` · optional · integer [0.0–127.0]
- `coarse_tune` · optional · integer [-120.0–120.0]
- `fine_tune` · optional · integer [-99.0–99.0]
- `attenuation` · optional · integer [0.0–1440.0]
- `pan` · optional · integer [-500.0–500.0]
- `start` · optional · integer [0.0–9007199254740991.0]
- `end` · optional · integer [0.0–9007199254740991.0]
- `loop_start` · optional · integer [0.0–9007199254740991.0]
- `loop_end` · optional · integer [0.0–9007199254740991.0]
- `loop_mode` · optional · integer [0.0–3.0]
- `delay` · optional · integer [-12000.0–5000.0]
- `attack` · optional · integer [-12000.0–8000.0]
- `hold` · optional · integer [-12000.0–5000.0]
- `decay` · optional · integer [-12000.0–8000.0]
- `sustain` · optional · integer [0.0–1440.0]
- `release` · optional · integer [-12000.0–8000.0]
- `generators` · optional · array […–64] items → object {kind: integer [0–60], amount: integer [-32768–32767]}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_editor_revision": "1", "scope": "example", "action": "example"}`

### edit_submix

One-level audio submix groups. Actions create (name), assign (track_id, group_id; 0 = master), collapse (group_id, collapsed), move (track_id, sibling index), dissolve (group_id; refuse bus FX/automation), remove (group_id; explicitly discard bus FX/automation); both retain children and require Destructive. Read via list_tracks/get_track. Existing mixer, automation and FX tools accept group IDs. Uses common revision, epoch, request ID and writer lease.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `action` · Pflicht · string [1–16] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `group_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars
- `collapsed` · optional · boolean
- `index` · optional · integer [0.0–255.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "action": "example"}`

### effect_reorder

Reorder an existing FX insert on track or master channel 0. Preserve its plugin slot and native state.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `effect_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `index` · Pflicht · integer [0.0–63.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "effect_id": "1", "index": 1}`

### export_audio

Start one independent WAV/FLAC/MP3 master export with embedded project metadata. WAV 16/24/float32; FLAC 16/24; MP3 stereo CBR 128/192/256/320 or VBR Q0..9 at 44100/48000 Hz. Approved directory only; never overwrite. Poll operation_id.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `format` · optional · string [1–4] chars
- `region` · optional · boolean
- `sample_rate` · optional · integer [44100.0–96000.0]
- `channels` · optional · integer [1.0–2.0]
- `bits` · optional · integer [16.0–32.0]
- `bitrate` · optional · integer [128.0–320.0]
- `vbr` · optional · boolean
- `vbr_quality` · optional · integer [0.0–9.0]
- `flac_compression` · optional · integer [0.0–8.0]
- `tail_seconds` · optional · number [0.0–60.0]
- `realtime_pacing` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw"}`

### export_stems

Render selected/all tracks to a fresh atomic output directory inside the approved root. Common start/end, no silence trimming. processing dry/track/master; default track includes inserts/mixer/automation and bypasses master. Master-processed stems may not sum to the master mix. Status reports normalized progress units for this batch.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `format` · optional · string [1–4] chars
- `region` · optional · boolean
- `sample_rate` · optional · integer [44100.0–96000.0]
- `channels` · optional · integer [1.0–2.0]
- `bits` · optional · integer [16.0–32.0]
- `bitrate` · optional · integer [128.0–320.0]
- `vbr` · optional · boolean
- `vbr_quality` · optional · integer [0.0–9.0]
- `flac_compression` · optional · integer [0.0–8.0]
- `tail_seconds` · optional · number [0.0–60.0]
- `realtime_pacing` · optional · boolean
- `track_ids` · optional · array […–256] items, unique → string, UInt64 decimal
- `processing` · optional · string [1–16] chars
- `respect_mute_solo` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw"}`

## Werkzeuge G

### get_analysis_finding

Read one finding, reasoning, uncertainty and optional suggestion. Does not apply the suggestion.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `finding_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"analysis_id": "1", "finding_id": "1"}`

### get_analysis_series

Read bounded compact level/loudness/band-energy and optional monophonic pitch windows. Times are seconds relative to the measured region; summary reports its global start.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"analysis_id": "1", "track_id": "1"}`

### get_analysis_status

Read this client's analysis progress, completion/cancellation/error and source revision. Stale results are explicit.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"analysis_id": "1"}`

### get_analysis_summary

Read compact measured metrics, key hypotheses and finding counts for this client's report. Musical assessments are suggestions, not definite errors.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"analysis_id": "1"}`

### get_analyzer_capabilities

Read analysis methods, uncertainty, processing scope, resource limits and supported options. Never changes the song.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_application_info

Application/API versions, permissions, bridge epoch and connection. No private paths.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_arranger_chord

Read detected root/type/bass, ambiguity and held-last-chord state. Right-hand notes are excluded.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_arranger_status

Read actual live arranger state, shared-clock section, pending transition, take status and errors. No invented hardware success.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_automation_curve_types

Six fixed standard interpolation shapes; curve_amount is reserved at 1. Mute and discrete plugin parameters use steps.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_automation_segment

Read one segment by its left point ID. Last points have no outgoing segment.

**Leseannotation · zulässige Sitzung**

- `channel_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · optional · integer [0.0–2.0]
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `parameter` · optional · string [1–128] chars
- `first_point_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"first_point_id": "1"}`

### get_clip_editing_info

Read clip owner, visible/source time, content extent and audio frame metadata without exposing paths.

**Leseannotation · zulässige Sitzung**

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `revision` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"clip_id": "1"}`

### get_cluster_job

Read one job owned by this client and permission epoch.

**Leseannotation · zulässige Sitzung**

- `job_id` · Pflicht · string [1–32] chars

Beispielargumente · `{"job_id": "example"}`

### get_cluster_job_result

Read a completed independently validated result description/metrics for this client; no arbitrary worker path is accepted.

**Leseannotation · zulässige Sitzung**

- `job_id` · Pflicht · string [1–32] chars

Beispielargumente · `{"job_id": "example"}`

### get_cluster_worker_capabilities

Read authenticated paired offline worker capabilities, slots and budgets; never grants trust.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_cpu_topology

Read CPU topology and process-visible limits from the local audio engine.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

Ausgabefelder · `cpu_model`, `physical_cores`, `logical_processors`, `processor_groups`, `available_cores`, `available_logical_processors`, `available_processor_groups`, `realtime_worker_limit`, `offline_worker_limit`

### get_default_soundfont_status

Read preparation phase, filename only, budgets and shared usage.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_dj_automix_queue

Read a bounded ordered automix queue, current cursor and selected transition plan.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0.0–64.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{}`

### get_dj_automix_settings

Read stored profile, beat/second length, tempo limit and optional synchronization/energy preferences.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_dj_automix_status

Read actual controller state, progress, deck, completed transitions and redacted current/next tracks; never initiates playback.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_dj_deck

One deck, source position, grid, eight cues and loop; no full waveform arrays.

**Leseannotation · zulässige Sitzung**

- `deck` · Pflicht · integer [0.0–1.0]

Beispielargumente · `{"deck": 1}`

### get_dj_fx_parameters

Bounded generic normalized controls; native DSP metadata, no DAW automation edits.

**Leseannotation · zulässige Sitzung**

- `deck` · Pflicht · integer [0.0–1.0]
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0.0–128.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"deck": 1, "slot_id": "1"}`

### get_dj_mix_suggestions

Read scored bounded suggestions, measured source times, effective duration/ratio and fallback reasons. Confidence is no musical quality guarantee.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0.0–8.0]
- `limit` · optional · integer [1.0–8.0]

Beispielargumente · `{}`

### get_dj_planned_transition

Read the selected transition with actual source positions, effective profile, confidence, speed and bounded energy attenuation.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_dj_playlist

Read ordered stable entries. Sorting the library never changes playlist order.

**Leseannotation · zulässige Sitzung**

- `playlist_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0.0–64.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"playlist_id": "1"}`

### get_dj_status

Actual independent deck, mixer, device routing, buffering and FX readiness. Private paths are redacted outside the approved folder.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_dsp_diagnostics

Read DSP warnings and a bounded sampled history. Native VST3 state-lock conflicts are reported when observed.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0.0–64.0]
- `limit` · optional · integer [1.0–32.0]
- `history_version` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{}`

Ausgabefelder · `measurement_generation`, `pool_generation`, `render_fault`, `change`, `last_stop_reason`, `late_dsp_nodes`, `callback_deadlines`, `worker_deadlines`, `history_version`, `native_vst3_state_lock_conflicts`, `history_size`, `next_offset`, `events`

### get_dsp_engine_status

Read requested and active DSP modes and worker counts, transport state and device timing.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

Ausgabefelder · `requested_mode`, `active_mode`, `change`, `offline_mode`, `last_stop_reason`, `active_graph_revision`, `settings_revision`, `active_realtime_workers`, `offline_estimated_workers`, `offline_effective_workers`, `buffer_frames`, `offline_export_running`, `playing`, `device_running`, `sample_rate_hz`, `callback_budget_us`

### get_dsp_graph_info

Page through prepared DSP graph nodes or the full dependencies of one node. Pin graph_version when continuing.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–32.0]
- `graph_version` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `node_id` · optional · integer [0.0–65535.0]
- `edge_type` · optional · string ∈ audio, prerequisite [1–16] chars

Beispielargumente · `{}`

Ausgabefelder · `graph_version`, `graph_revision`, `active_graph_revision`, `edge_type`, `same_project_revision_as_active`, `node_count`, `dependency_groups`, `parallel_eligible_nodes`, `largest_worker_group`, `node_id`, `next_offset`, `items`

### get_dsp_mode_transition_status

Check current or recent DSP operation status. Poll until the result is terminal.

**Leseannotation · zulässige Sitzung**

- `operation_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{}`

Ausgabefelder · `operation_id`, `status`, `reason`, `requested_mode`, `active_mode`, `offline_mode`, `active_realtime_revision`, `terminal`

### get_dsp_performance

Read shared rolling callback quantiles, worker and driver counters. A new measurement needs callback samples.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

Ausgabefelder · `measurement_generation`, `pool_generation`, `sampled_at_us`, `callbacks_since_reset`, `callback_deadlines`, `worker_deadlines`, `discarded_node_frames`, `muted_frames`, `processed_nodes`, `parallel_starts`, `lost_samples`, `first_callback_us`, `last_callback_us`, `driver_dropouts`, `window_ms`, `sample_count`, `callback_load_percent`, `mean_callback_us`, `callback_budget_us`, `p50_us`, `p95_us`, `p99_us`, `max_callback_us`

### get_dsp_settings

Read the shared profile DSP settings, effective worker counts and DSP settings revision.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

Ausgabefelder · `settings_revision`, `preference_state`, `saved_configuration`, `realtime`, `offline`, `categories`, `allow_live_change`

### get_dsp_worker_status

Read active-pool worker states, utilization and processing times. Worker IDs are generation-local, not CPU IDs.

**Leseannotation · zulässige Sitzung**

- `worker_id` · optional · integer [1.0–32.0]

Beispielargumente · `{}`

Ausgabefelder · `pool_generation`, `sampled_at_us`, `effective_workers`, `workers`

### get_dynamic_style_pattern

Existing revision-safe style pattern reader extended to dynamic part indices, without changing the old five-part input schema.

**Leseannotation · zulässige Sitzung**

- `part` · Pflicht · integer [0.0–15.0]
- `section` · Pflicht · integer [0.0–7.0]
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"part": 1, "section": 1}`

### get_export_formats

Read actual encoder availability, sample rates, depths/bitrates, metadata and cover support. MP3 requires the bundled replaceable LAME encoder DLL.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_export_status

Poll this client's export; terminal status includes frames, peak and clipping, no private file paths.

**Leseannotation · zulässige Sitzung**

- `operation_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"operation_id": "1"}`

### get_frequency_conflicts

Read potential spectral overlaps between simultaneously active measured stems. Overlap is not proof of audible masking.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"analysis_id": "1"}`

### get_harmony_analysis

Read bounded chord hypotheses including alternatives, inversion bass, confidence and global tick windows. Drums are excluded.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"analysis_id": "1"}`

### get_keyboard_performance_status

Read performance mode, four-zone limit, routing and single-zone recording strategy.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_light_guide_colors

NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; no LED color state.

**Kompatibilitätseintrag · NOT SUPPORTED**

Beispielargumente · `{}`

### get_light_guide_status

NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; no HID access.

**Kompatibilitätseintrag · NOT SUPPORTED**

Beispielargumente · `{}`

### get_loop_region

Read IN/OUT absolute ticks, loop state and content end. OUT zero means no content/region yet.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_metronome

Read owner metronome enabled/local output state. Count-in is not implemented. May be read through host_gateway_read.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_midi_audio_diagnosis

Read a bounded page of this client's signal diagnosis and current physical audio-device status separately. Offline audio does not prove hardware audibility.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0.0–256.0]
- `limit` · optional · integer [1.0–16.0]

Beispielargumente · `{"analysis_id": "1"}`

### get_midi_clip_notes

Read a revision-checked page of notes.

**Leseannotation · zulässige Sitzung**

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"clip_id": "1"}`

### get_operation

Poll an asynchronous file operation belonging to this client.

**Leseannotation · zulässige Sitzung**

- `operation_id` · Pflicht · string [1–96] chars

Beispielargumente · `{"operation_id": "example"}`

### get_project_info

Compact project state, revision, modified flag, counts and current musical time.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_project_modified_state

Read the current dirty state.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_project_path

Read the current project's file path if it is in a directory approved for this client's file access.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_sample_index_status

Poll the state and progress of this client's latest sample scan or analysis.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_sample_info

Read one indexed sample including its approved source path and measured metadata when available.

**Leseannotation · zulässige Sitzung**

- `library_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sample_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"library_id": "1", "sample_id": "1"}`

### get_sample_library_info

Inspect one approved local sample library.

**Leseannotation · zulässige Sitzung**

- `library_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"library_id": "1"}`

### get_sampler_info

Inspect the native sampler's mapping, voice limit, and most recent graph readiness for one MIDI track.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"track_id": "1"}`

### get_sampler_preset_status

Poll the caller's last app-managed sampler preset operation.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_song_metadata

Read UTF-8 song fields and cover summary. Default returns up to 1024 characters per field with explicit truncation. Use field/offset/limit to read a long field completely; no private paths or image blobs.

**Leseannotation · zulässige Sitzung**

- `field` · optional · string [1–32] chars
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–4096.0]

Beispielargumente · `{}`

### get_soundfont_editor

Shared standalone SoundFont editor. Sections status/project/samples/instruments/presets/zones/inspection/inspection_samples/inspection_presets/inspection_zones. Paged metadata only, never PCM. Private project origins are protected by the approved folder.

**Leseannotation · zulässige Sitzung**

- `section` · optional · string [1–32] chars
- `editor_revision` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `instrument_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### get_style_pattern

Read a revision-checked bounded page of style notes. Follow next_offset; note IDs and 960-PPQ local positions are stable.

**Leseannotation · zulässige Sitzung**

- `section` · Pflicht · integer [0.0–7.0]
- `part` · Pflicht · integer [0.0–4.0]
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"section": 1, "part": 1}`

### get_style_sections

Read current metadata and all eight section configurations.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_submix_group

Read one submix bus, colour, mixer state and actual stable member IDs. Discover groups with list_tracks (kind submix). FX and automation use this same group ID.

**Leseannotation · zulässige Sitzung**

- `group_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"group_id": "1"}`

### get_tempo_map

Read a revision-checked page of the active tempo map.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### get_time_signature_map

Read a page of the active meter map.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### get_track

Read one track, instrument and compact plugin status.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"track_id": "1"}`

### get_track_audio_metrics

Read measured audio statistics and compact FFT spectrum. Track 0 is master or the external file; processing explicitly distinguishes pre-master and master-processed stems.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"analysis_id": "1", "track_id": "1"}`

### get_track_fx

Read one insert's assignment, bypass, stable class identity and actual runtime status.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `revision` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"track_id": "1", "slot_id": "1"}`

### get_track_fx_parameters

Read stable VST3 parameter IDs and existing automation target IDs. Values are normalized 0..1, DSP changes use the existing 32-frame quantum. Missing plugins expose stored parameters only.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"track_id": "1", "slot_id": "1"}`

### get_track_fx_state

Read bounded hex chunks of the last saved host state (component and controller envelope), CRC and size. Read-only; does not invoke native state capture.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0.0–2097152.0]
- `limit` · optional · integer [1.0–4096.0]
- `revision` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"track_id": "1", "slot_id": "1"}`

### get_track_instrument

Read one track's concrete instrument assignment.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"track_id": "1"}`

### get_transport

Read playback, tick, tempo, musical position and timecode.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### get_vst3_capabilities

Inspect the live local VST3 instrument, available host programs, native editor and state support. Returns an instance ID for writes.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"track_id": "1", "slot_id": "1"}`

### get_vst3_current_preset

Read the current named program when exposed and compare native state with the state stored in the project. Does not infer internal browser or file preset names.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"track_id": "1", "slot_id": "1"}`

### get_vst3_preset_info

Read a matching entry and validate a bounded immutable file snapshot in the background. Poll to ready before using its preset token.

**Leseannotation · zulässige Sitzung**

- `preset_id` · Pflicht · string [1–32] chars

Beispielargumente · `{"preset_id": "example"}`

## Werkzeuge H

### host_add_automation_point

Host-aware add_automation_point through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `target_id` · Pflicht · string [1–1024] chars
- `tick` · Pflicht · integer [0.0–3840000000.0]
- `value` · Pflicht · number [-1.0–16383.0]
- `curve_type` · optional · integer [0.0–5.0]
- `enabled` · optional · boolean
- `visible` · optional · boolean
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "target_id": "example", "tick": 1, "value": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_add_midi_note

Host-aware add_midi_note through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `pitch` · Pflicht · integer [0.0–127.0]
- `start_tick` · Pflicht · integer [0.0–3840000000.0]
- `length_ticks` · Pflicht · integer [1.0–3840000000.0]
- `velocity` · Pflicht · integer [1.0–127.0]
- `channel` · optional · integer [1.0–16.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "pitch": 1, "start_tick": 1, "length_ticks": 1, "velocity": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_audio_input_route

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set the existing owner audio-input route and monitoring state. Track 0 explicitly clears the route. Does not open files or start recording. Runtime-only singleton, never part of an atomic model batch.

**Schreibzugriff · lokale Freigabe · Spuren und Transport, Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `first_input` · Pflicht · integer [0.0–127.0]
- `channels` · Pflicht · integer [1.0–2.0]
- `monitor` · Pflicht · boolean
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "first_input": 1, "channels": 1, "monitor": false, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_audio_set_clip

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set existing audio-clip gain and enabled state atomically without changing its file.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `gain` · Pflicht · number [0.0–4.0]
- `enabled` · Pflicht · boolean
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "gain": 1, "enabled": false, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_automation_delete_range

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Remove the explicit inclusive automation range, preserving the existing model's curve semantics.

**Schreibzugriff · lokale Freigabe · Mixer und Automation · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `first_tick` · Pflicht · integer [0.0–3840000000.0]
- `last_tick` · Pflicht · integer [0.0–3840000000.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "first_tick": 1, "last_tick": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_automation_put_points

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Insert up to 128 native channel/master automation points with explicit curves atomically; duplicate ticks are rejected.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `points` · Pflicht · array [1–128] items → object {tick: integer [0.0–3840000000.0], value: number [-1–4], curve_type: integer [0.0–5.0]}
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "points": [{"tick": 1, "value": 1, "curve_type": 1}], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_automation_remove_points

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Delete only the explicit existing channel/master automation point IDs, atomically; no implicit lane or range deletion.

**Schreibzugriff · lokale Freigabe · Mixer und Automation · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `point_ids` · Pflicht · array [1–128] items, unique → string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "point_ids": ["1"], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_automation_set_lane

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set channel/master volume/pan/mute lane switches and Read/Write/Off mode through the existing mixer. Master channel is 0; unsupported master mute is rejected.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `enabled` · Pflicht · boolean
- `visible` · Pflicht · boolean
- `mode` · optional · integer [0.0–2.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "enabled": false, "visible": false, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_automation_update_points

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Move/update channel or master automation points by stable ID, including curve and shape amount. One atomic Undo step.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · Pflicht · integer [0.0–2.0]
- `points` · Pflicht · array [1–128] items → object {point_id: string, UInt64 decimal, tick: integer [0.0–3840000000.0], value: number [-1–2], curve_type: integer [0.0–5.0], curve_amount: number [1–1]}
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "target": 1, "points": [{"point_id": "1", "tick": 1, "value": 1, "curve_type": 1, "curve_amount": 1}], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_clip_duplicate

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Duplicate a regular MIDI/audio clip at an explicit owner-local track/time, with fresh content IDs. Audio media remains shared; no file or format change.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `start_tick` · Pflicht · integer [0.0–3840000000.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "track_id": "1", "start_tick": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_clip_resize

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Resize/trim a regular clip using the existing GUI transaction. Optional source offsets are type-specific. Audio is not stretched.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `start_tick` · Pflicht · integer [0.0–3840000000.0]
- `length_ticks` · Pflicht · integer [1.0–3840000000.0]
- `source_offset_ticks` · optional · integer [0.0–3840000000.0]
- `source_offset_frames` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "start_tick": 1, "length_ticks": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_create_audio_track

Host-aware create_audio_track through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_create_midi_clip

Host-aware create_midi_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · Pflicht · string [1–128] chars
- `bar` · Pflicht · integer [1.0–1000000.0]
- `beat` · optional · integer [1.0–32.0]
- `tick` · optional · integer [0.0–3839.0]
- `length_ticks` · Pflicht · integer [1.0–3840000000.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "name": "QA example", "bar": 1, "length_ticks": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_create_midi_track

Host-aware create_midi_track through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_delete_audio_clip

Host-aware delete_audio_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_delete_batch

Apply up to 32 whitelisted musical commands as ONE owner transaction and Undo step. operations=[{tool,arguments}]; arguments omit request/epoch/host guards. An ID string $0 refers to operation zero's returned ID. Edit batch excludes destructive/file/transport/permission commands. Delete batch requires exact GUI confirmation. Use mcp_search_tools for supported operations.

**Schreibzugriff · lokale Freigabe · Gruppen aus den enthaltenen Befehlen · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `operations` · Pflicht · array [1–32] items → object {tool: string [1–96] chars, arguments: object}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example", "operations": [{"tool": "example", "arguments": {}}]}`

### host_delete_midi_clip

Host-aware delete_midi_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_edit_batch

Apply up to 32 whitelisted musical commands as ONE owner transaction and Undo step. operations=[{tool,arguments}]; arguments omit request/epoch/host guards. An ID string $0 refers to operation zero's returned ID. Edit batch excludes destructive/file/transport/permission commands. Delete batch requires exact GUI confirmation. Use mcp_search_tools for supported operations.

**Schreibzugriff · lokale Freigabe · Gruppen aus den enthaltenen Befehlen**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `operations` · Pflicht · array [1–32] items → object {tool: string [1–96] chars, arguments: object}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example", "operations": [{"tool": "example", "arguments": {}}]}`

### host_edit_clips

Host-aware edit_clips through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `edits` · Pflicht · array [1–64] items → object {clip_id: string, UInt64 decimal, action: string […–12] chars, track_id: string, UInt64 decimal, start_tick: integer [0–3840000000.0], length_ticks: integer [0–3840000000.0], source_offset_ticks: integer [0–3840000000.0], source_offset_frames: integer [0–9007199254740991.0], length_frames: integer [0–9007199254740991.0]}
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "edits": [{"clip_id": "1", "action": "example"}], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_effect_reorder

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Reorder an existing FX insert on track or master channel 0. Preserve its plugin slot and native state.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `effect_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `index` · Pflicht · integer [0.0–63.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "channel_id": "1", "effect_id": "1", "index": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_gateway_call

Route one existing tool through the authenticated owner control channel. Select the exact host and use host_get_context.gateway_guards. arguments omit request/epoch/host guards; the owner supplies its own verified guards. Read accepts only existing read tools; call accepts mutations and inherits all nested action groups and critical confirmation. Poll the returned controller operation, then any explicit owner-operation poll hint; pending never means completed. No recursive gateway, third-host fallback, SSH or HTTP MCP.

**Schreibzugriff · lokale Freigabe · Gruppen aus den enthaltenen Befehlen**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `song_generation` · Pflicht · string [0–64] chars
- `tool_name` · Pflicht · string [1–96] chars
- `arguments` · Pflicht · object

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example", "song_generation": "example", "tool_name": "example", "arguments": {}}`

### host_gateway_read

Route one existing tool through the authenticated owner control channel. Select the exact host and use host_get_context.gateway_guards. arguments omit request/epoch/host guards; the owner supplies its own verified guards. Read accepts only existing read tools; call accepts mutations and inherits all nested action groups and critical confirmation. Poll the returned controller operation, then any explicit owner-operation poll hint; pending never means completed. No recursive gateway, third-host fallback, SSH or HTTP MCP.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `song_generation` · Pflicht · string [0–64] chars
- `tool_name` · Pflicht · string [1–96] chars
- `arguments` · Pflicht · object

Beispielargumente · `{"host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example", "song_generation": "example", "tool_name": "example", "arguments": {}}`

### host_get_clip_editing_info

Host-aware get_clip_editing_info through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Leseannotation · zulässige Sitzung**

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `revision` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"clip_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_get_context

Read actual selected owner revision, project generation, song ID, undo/redo and available worker-bus bindings. Local and remote IDs are distinct. Select a remote host first; never falls back.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars

Beispielargumente · `{"host_id": "example"}`

### host_get_midi_clip_notes

Host-aware get_midi_clip_notes through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Leseannotation · zulässige Sitzung**

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"clip_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_get_track

Host-aware get_track through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"track_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_import_audio

Import approved coordinator-local audio through the GUI's model-only importer and verified media transfer. Poll the operation; owner CAS rejects changed host/song revisions. Source files are never modified.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `path` · Pflicht · string [1–4096] chars
- `start_tick` · Pflicht · integer [0.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example", "track_id": "1", "path": "QA/example.opendaw", "start_tick": 1}`

### host_list_audio_clips

Host-aware list_audio_clips through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"track_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_list_automation_points

Host-aware list_automation_points through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Leseannotation · zulässige Sitzung**

- `target_id` · Pflicht · string [1–1024] chars
- `start_tick` · optional · integer [0.0–3840000000.0]
- `end_tick` · optional · integer [0.0–3840000000.0]
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"target_id": "example", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_list_automation_targets

Host-aware list_automation_targets through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Leseannotation · zulässige Sitzung**

- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target_type` · optional · string [1–32] chars
- `offset` · optional · integer [0–16777216]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_list_midi_clips

Host-aware list_midi_clips through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"track_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_list_tracks

Host-aware list_tracks through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_marker_delete

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Remove one existing marker by exact stable ID.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `marker_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "marker_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_marker_put

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Create marker_id=0 or replace an existing marker's time/name/colour in one owner transaction.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `marker_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · Pflicht · integer [0.0–3840000000.0]
- `name` · Pflicht · string [1–128] chars
- `colour` · optional · integer [0.0–4294967295.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "marker_id": "1", "tick": 1, "name": "QA example", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_create_events

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Create up to 256 MIDI events atomically. CC/pitch bend/aftertouch/program use actual model validation; binary payload is optional hex, never interpreted as code.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `events` · Pflicht · array [1–256] items → object {kind: integer [0.0–7.0], tick: integer [0.0–3840000000.0], channel: integer [1.0–16.0], number: integer [0.0–127.0], value: integer [0.0–16383.0], order: integer [0.0–4294967295.0], payload_hex: string [0–4096] chars}
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "events": [{"kind": 1, "tick": 1, "channel": 1, "number": 1, "value": 1}], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_create_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Create up to 512 notes/chords in one atomic Undo step. MIDI pitch is the exact 0..127 wire value, start_tick is clip-local at 960 PPQ; no octave conversion.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `notes` · Pflicht · array [1–512] items → object {pitch: integer [0.0–127.0], start_tick: integer [0.0–3840000000.0], length_ticks: integer [1.0–3840000000.0], velocity: integer [1.0–127.0], channel: integer [1.0–16.0]}
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "notes": [{"pitch": 1, "start_tick": 1, "length_ticks": 1, "velocity": 1, "channel": 1}], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_delete_events

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Remove exactly the selected event IDs in one Undo step.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `event_ids` · Pflicht · array [1–256] items, unique → string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "event_ids": ["1"], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_delete_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_ids` · Pflicht · array [1–512] items, unique → string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_ids": ["1"], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_list_events

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Read exact CC, bend, program, channel/poly aftertouch, SysEx/meta/raw events. Kinds 0..7 match the existing data model; payload_hex is bounded and never a filesystem path.

**Leseannotation · zulässige Sitzung**

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"clip_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_quantize_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_ids` · Pflicht · array [1–512] items, unique → string, UInt64 decimal
- `grid_ticks` · Pflicht · integer [1.0–3840000000.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_ids": ["1"], "grid_ticks": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_scale_clip

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Scale MIDI source time by an explicit rational factor. Retain IDs, pitch, velocity, channels and global clip start; scale note/event times, lengths and source offsets together. Reject collapsed notes or out-of-range results atomically.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `numerator` · Pflicht · integer [1.0–64.0]
- `denominator` · Pflicht · integer [1.0–64.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "numerator": 1, "denominator": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_transform_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_ids` · Pflicht · array [1–512] items, unique → string, UInt64 decimal
- `tick_delta` · Pflicht · integer [-3840000000.0–3840000000.0]
- `pitch_delta` · Pflicht · integer [-127.0–127.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_ids": ["1"], "tick_delta": 1, "pitch_delta": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_update_events

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Atomically update complete existing MIDI-event records by stable ID.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `events` · Pflicht · array [1–256] items → object {kind: integer [0.0–7.0], tick: integer [0.0–3840000000.0], channel: integer [1.0–16.0], number: integer [0.0–127.0], value: integer [0.0–16383.0], order: integer [0.0–4294967295.0], payload_hex: string [0–4096] chars, event_id: string, UInt64 decimal}
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "events": [{"event_id": "1", "kind": 1, "tick": 1, "channel": 1, "number": 1, "value": 1}], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_midi_update_notes

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Atomically replace full fields of up to 512 existing notes by stable ID; no partial success on an invalid note.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `notes` · Pflicht · array [1–512] items → object {pitch: integer [0.0–127.0], start_tick: integer [0.0–3840000000.0], length_ticks: integer [1.0–3840000000.0], velocity: integer [1.0–127.0], channel: integer [1.0–16.0], note_id: string, UInt64 decimal}
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "notes": [{"note_id": "1", "pitch": 1, "start_tick": 1, "length_ticks": 1, "velocity": 1, "channel": 1}], "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_move_audio_clip

Host-aware move_audio_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `start_tick` · Pflicht · integer [0.0–3840000000.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "track_id": "1", "start_tick": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_move_midi_clip

Host-aware move_midi_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `start_tick` · Pflicht · integer [0.0–3840000000.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "track_id": "1", "start_tick": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_redo

Execute the owner's own Undo/Redo history. Never modifies the controller's unrelated local history. Refuses a stale owner revision.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### host_remove_automation_point

Host-aware remove_automation_point through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · Mixer und Automation · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `target_id` · Pflicht · string [1–1024] chars
- `point_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "target_id": "example", "point_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_remove_midi_note

Host-aware remove_midi_note through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_resize_audio_clip

Host-aware resize_audio_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `length_ticks` · optional · integer [1.0–3840000000.0]
- `start_tick` · optional · integer [0.0–3840000000.0]
- `source_offset_frames` · optional · integer [0.0–9007199254740991.0]
- `length_frames` · optional · integer [1.0–9007199254740991.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_resize_midi_clip

Host-aware resize_midi_clip through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `length_ticks` · Pflicht · integer [1.0–3840000000.0]
- `start_tick` · optional · integer [0.0–3840000000.0]
- `source_offset_ticks` · optional · integer [0.0–3840000000.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "length_ticks": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_set_midi_note_velocity

Host-aware set_midi_note_velocity through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `velocity` · Pflicht · integer [1.0–127.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_id": "1", "velocity": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_set_time_signature

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set the existing initial meter (denominator must be a supported power of two).

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `numerator` · Pflicht · integer [1.0–32.0]
- `denominator` · Pflicht · integer [1.0–32.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "numerator": 1, "denominator": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_set_track_mute

Host-aware set_track_mute through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `value` · Pflicht · boolean
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "value": false, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_set_track_pan

Host-aware set_track_pan through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `value` · Pflicht · number [-1.0–1.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "value": 1.0, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_set_track_solo

Host-aware set_track_solo through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `value` · Pflicht · boolean
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "value": false, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_set_track_volume

Host-aware set_track_volume through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `value` · Pflicht · number [0.0–2.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "value": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_track_create

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Create exactly one MIDI/audio/submix/cluster track on this actual owner. parent_id is mandatory: 0 explicitly means this host's root; use the worker bus ID plus binding_id for the Windows cluster projection. No fallback, no implicit assignment.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · Cluster-Freigabe bei Cluster-Spuren**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `kind` · Pflicht · string ∈ midi, audio, submix, cluster [1–16] chars
- `name` · Pflicht · string [1–128] chars
- `parent_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `binding_id` · optional · string [1–64] chars
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "kind": "midi", "name": "QA example", "parent_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_track_delete

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Delete one ordinary leaf track. Bound buses and parents require a reviewed cluster deletion plan. No cascade or deletion of external files.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_track_duplicate

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Duplicate one unbound track with fresh clip/note/event/automation/plugin IDs. Retain resource references and routing. Never duplicate a binding or its children.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · Pflicht · string [1–128] chars
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "name": "QA example", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_track_record_arm

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Arm this exact owner's MIDI or audio track using its existing record-arm command. Track 0 explicitly disarms. Runtime-only action, not allowed inside an atomic model batch; recording requires a separate authorized action.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `source` · Pflicht · integer [1.0–2.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "source": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_track_reorder

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Move a track within its current routing siblings using the same GUI command.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `index` · Pflicht · integer [0.0–4095.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "index": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_track_route

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Explicitly route a track to a submix/cluster bus, or to this owner's root (0). Ownership is still this exact host; cross-host moves use a separate reviewed operation.

**Schreibzugriff · lokale Freigabe · Spuren und Transport, Cluster**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `parent_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `binding_id` · optional · string [1–64] chars
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "parent_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_track_set_transpose

C3.10 exact-owner command; host_get_context supplies guards. Remote mutation is pending until owner ACK; Undo stays at owner. Set explicit semitone transpose; MIDI pitches and octave display are otherwise unchanged.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `semitones` · Pflicht · integer [-48.0–48.0]
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "semitones": 1, "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

### host_undo

Execute the owner's own Undo/Redo history. Never modifies the controller's unrelated local history. Refuses a stale owner revision.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### host_update_automation_point

Host-aware update_automation_point through the GUI replica and owner transaction. Select host, wait ready, read guards. Mutations return pending until the owner acknowledges.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `target_id` · Pflicht · string [1–1024] chars
- `point_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · integer [0.0–3840000000.0]
- `value` · optional · number [-1.0–16383.0]
- `curve_type` · optional · integer [0.0–5.0]
- `enabled` · optional · boolean
- `visible` · optional · boolean
- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string [1–64] chars
- `host_generation` · Pflicht · string [1–64] chars
- `song_id` · Pflicht · string [0–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "target_id": "example", "point_id": "1", "host_id": "example", "host_revision": "example", "host_generation": "example", "song_id": "example"}`

## Werkzeuge I

### import_clip_to_style

Import clip-local notes using an explicit tonic/chord reference, preserving original clips and controller data.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `section` · Pflicht · integer [0.0–7.0]
- `part` · Pflicht · integer [0.0–4.0]
- `reference_midi` · Pflicht · integer [0.0–127.0]
- `chord_type` · Pflicht · integer [0.0–9.0]
- `allow_chromatic` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "section": 1, "part": 1, "reference_midi": 1, "chord_type": 1}`

### import_midi_song

Asynchronously import a full SMF as new tracks, including configured GM assignment. One Undo step; existing tracks retained.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `import_maps` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw"}`

## Werkzeuge J

### jump_to_marker

Seek to an existing marker.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `marker_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "marker_id": "1"}`

## Werkzeuge K

### kontakt8_attach

Attach Kontakt 8 to an existing empty MIDI instrument slot, or reuse the verified Kontakt 8 slot. Poll kontakt8_get_status.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1"}`

### kontakt8_find_plugin

Find the validated Native Instruments Kontakt 8 instrument class on this host.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### kontakt8_finish_load

Verify the instrument reported by Kontakt from the staged operation and capture the target plugin state into the project.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `operation_id` · Pflicht · string [1–32] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "operation_id": "example"}`

### kontakt8_get_status

Inspect the local Kontakt 8 slot and last content confirmed through the Kontakt Lua API.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"track_id": "1"}`

### kontakt8_list_snapshots

List on-disk Kontakt snapshots whose folder identifies the selected instrument.

**Leseannotation · zulässige Sitzung**

- `instrument_id` · Pflicht · string [1–32] chars
- `query` · optional · string [1–128] chars
- `offset` · optional · integer [0.0–30000.0]
- `limit` · optional · integer [1.0–32.0]

Beispielargumente · `{"instrument_id": "example"}`

### kontakt8_prepare_load

Prepare a fixed Kontakt 8 Lua request and open the verified local editor. A user must run the generated script. Does not report the instrument loaded.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `instrument_id` · Pflicht · string [1–32] chars
- `snapshot_id` · optional · string [1–32] chars
- `snapshot_only` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "instrument_id": "example"}`

### kontakt8_search_instruments

Scan approved local Kontakt library files on a background worker; poll when scanning. Filesystem availability does not verify licenses.

**Leseannotation · zulässige Sitzung**

- `root` · Pflicht · string [1–4096] chars
- `query` · optional · string [1–128] chars
- `library` · optional · string [1–128] chars
- `category` · optional · string [1–64] chars
- `offset` · optional · integer [0.0–5000.0]
- `limit` · optional · integer [1.0–32.0]
- `refresh` · optional · boolean

Beispielargumente · `{"root": "example"}`

## Werkzeuge L

### list_analysis_findings

Read bounded findings with traceable track/clip/note IDs, song tick, bar/beat, reasons and confidence. Never returns raw PCM or source paths.

**Leseannotation · zulässige Sitzung**

- `analysis_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `category` · optional · string [1–32] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"analysis_id": "1"}`

### list_approved_directories

Read session-only approved local directories. Requires Read and External, never grants access. UNC, mapped network drives and reparse points are refused.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_arranger_styles

List validated local data-authored styles; no arbitrary paths.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### list_audio_clips

Read audio clip summaries without source paths.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"track_id": "1"}`

### list_automation_points

Read stable point IDs, global song ticks, values and outgoing shapes, including empty lanes. Bounds are inclusive; revision-safe pagination.

**Leseannotation · zulässige Sitzung**

- `target_id` · Pflicht · string [1–1024] chars
- `start_tick` · optional · integer [0.0–3840000000.0]
- `end_tick` · optional · integer [0.0–3840000000.0]
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"target_id": "example"}`

### list_automation_segments

List adjacent stable point IDs and outgoing curve metadata. Channel 0 is master; slot_id selects a VST3 parameter instead.

**Leseannotation · zulässige Sitzung**

- `channel_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · optional · integer [0.0–2.0]
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `parameter` · optional · string [1–128] chars
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_automation_targets

Discover exact opaque target_id values for master, tracks, loaded VST3 parameters and MIDI CC/pitch bend. Values use the reported domain; never guess parameter IDs.

**Leseannotation · zulässige Sitzung**

- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target_type` · optional · string [1–32] chars
- `offset` · optional · integer [0–16777216]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_available_fx_plugins

Read scanner-validated mono/stereo audio effects, with class ID, vendor and availability. Instruments are excluded. Revision refers to the plugin catalog generation.

**Leseannotation · zulässige Sitzung**

- `search` · optional · string [1–128] chars
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_cluster_jobs

Read bounded offline C2 job status pages; no trust or network configuration changes.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0.0–64.0]
- `limit` · optional · integer [1.0–16.0]

Beispielargumente · `{}`

### list_dj_filtered_tracks

Filter approved library rows by genre, key, BPM bounds and analysis reliability. Plain text search remains available through list_dj_library.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0.0–20000.0]
- `limit` · optional · integer [1.0–64.0]
- `search` · optional · string [1–256] chars
- `genre` · optional · string [1–256] chars
- `key` · optional · string [1–32] chars
- `min_bpm` · optional · number [0.0–400.0]
- `max_bpm` · optional · number [0.0–400.0]
- `analyzed` · optional · boolean

Beispielargumente · `{}`

### list_dj_fx

Up to four inserts per deck, true readiness, host bypass and shared PDC latency.

**Leseannotation · zulässige Sitzung**

- `deck` · Pflicht · integer [0.0–1.0]

Beispielargumente · `{"deck": 1}`

### list_dj_library

Bounded title/artist/album/BPM/key-tag rows from allowed library roots only.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0.0–20000.0]
- `limit` · optional · integer [1.0–64.0]
- `search` · optional · string [1–256] chars

Beispielargumente · `{}`

### list_dj_library_roots

DJ library folder references within the current local folder grant.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### list_dj_playlists

Page playlist identities and track counts. Private collections are excluded.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0.0–32.0]
- `limit` · optional · integer [1.0–32.0]

Beispielargumente · `{}`

### list_exportable_tracks

List audio/MIDI tracks for stems by stable ID; muted/solo states are explicit. Silent sections are retained.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_keyboard_zones

List all keyboard zones with inclusive MIDI ranges, target track IDs and per-zone controls.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### list_markers

Read marker ticks, musical positions and tempo-map timecodes.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_midi_clips

Read MIDI clip summaries.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"track_id": "1"}`

### list_performance_presets

List up to 256 local performance library names; no private file paths.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### list_sample_libraries

List user-approved local directories available to this file-authorized session.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### list_sampler_presets

Read the current app-managed sampler preset catalog.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_sampler_zones

List native sampler zones, with absolute MIDI notes and source-frame loop boundaries.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"track_id": "1"}`

### list_selected_clips

Read the shared Arranger clip selection; revision-safe paging.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_soundfont_presets

Read already prepared presets; omitted/zero font_id selects the default. Never loads an arbitrary file.

**Leseannotation · zulässige Sitzung**

- `font_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_styles

List validated bundled and user styles, without paths.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### list_track_fx

Read the ordered insert chain by stable slot ID, including unavailable placeholders and effective chain latency. Track 0 is not a track.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"track_id": "1"}`

### list_tracks

Read bounded track summaries; file paths and plugin blobs are excluded.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_vst3_instruments

Search the local scanner catalog by name, vendor, stable identity, kind, category and availability. Defaults to instruments. Revision is the catalog generation.

**Leseannotation · zulässige Sitzung**

- `query` · optional · string [1–128] chars
- `vendor` · optional · string [1–128] chars
- `class_id` · optional · string [1–32] chars
- `plugin_key` · optional · string [1–256] chars
- `version` · optional · string [1–64] chars
- `kind` · optional · string [1–12] chars
- `category` · optional · string [1–128] chars
- `installed` · optional · boolean
- `available` · optional · boolean
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### list_vst3_programs

List named programs exposed by the active JUCE VST3 program selector. Program indices are zero-based.

**Leseannotation · zulässige Sitzung**

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `query` · optional · string [1–128] chars
- `offset` · optional · integer [0.0–2048.0]
- `limit` · optional · integer [1.0–32.0]

Beispielargumente · `{"track_id": "1", "slot_id": "1"}`

### load_arranger_style

Load a validated style from the local style directory. Embedded in projects/presets. Existing clips are retained; new_parts allocates fresh accompaniment tracks.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `style_id` · Pflicht · string [1–128] chars
- `new_parts` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "style_id": "example"}`

### load_dj_deck

Queue a WAV/FLAC/MP3 reference inside the approved folder. Read status for actual decoding readiness.

**Schreibzugriff · lokale Freigabe · Spuren und Transport, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `deck` · Pflicht · integer [0.0–1.0]
- `path` · Pflicht · string [1–4096] chars
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "deck": 1, "path": "QA/example.opendaw", "expected_dj_revision": "1"}`

### load_performance_preset

Load local performance configuration. Check instrument/build status; missing assets fail before applying. Retains DAW clips.

**Schreibzugriff · lokale Freigabe · Instrumente, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example"}`

### load_sampler_sample

Load a sample into a new zone, or replace a named zone. An optional MIDI note maps the new sample to that note. Poll get_operation.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `path` · Pflicht · string [1–4096] chars
- `zone_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note` · optional · integer [0.0–127.0]
- `one_shot` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "path": "QA/example.opendaw"}`

### load_sampler_samples

Load multiple approved samples as one undoable zone edit. Optional first_note maps successive paths to consecutive MIDI notes. Poll get_operation.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `paths` · Pflicht · array [1–32] items → string [1–4096] chars
- `first_note` · optional · integer [0.0–127.0]
- `one_shot` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "paths": ["example"]}`

### load_vst3_preset

Load a class-compatible validated file snapshot obtained with get_vst3_preset_info while stopped. Captures state and reports the limits of preset identity verification.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `instance_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `preset_token` · Pflicht · string [1–32] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "slot_id": "1", "instance_id": "1", "preset_token": "example"}`

### load_vst3_program

Apply and verify a named VST3 program on the specified active instance while stopped. Captures state in an undoable project edit.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `instance_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `program_index` · Pflicht · integer [0.0–2047.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "slot_id": "1", "instance_id": "1", "program_index": 1}`

## Werkzeuge M

### marker_delete

Remove one existing marker by exact stable ID.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `marker_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "marker_id": "1"}`

### marker_put

Create marker_id=0 or replace an existing marker's time/name/colour in one owner transaction.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `marker_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · Pflicht · integer [0.0–3840000000.0]
- `name` · Pflicht · string [1–128] chars
- `colour` · optional · integer [0.0–4294967295.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "marker_id": "1", "tick": 1, "name": "QA example"}`

### mcp_access_ping

Explicitly ask the local OpenDAW user for MCP access. Opens the KI / MCP permissions dialog without granting access or editing the project. When the local bridge is disabled, enable it in the dialog and send the tool again to register the session. Use only on request, never as a periodic keep-alive.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### mcp_describe_tool

Read one exact published schema, access and owner-batch capability without injecting the entire inventory into model context.

**Leseannotation · zulässige Sitzung**

- `name` · Pflicht · string [1–96] chars

Beispielargumente · `{"name": "QA example"}`

### mcp_search_tools

Search the published catalog by name, description or musical group: tracks, midi, mixer, instruments, cluster, files. Returns names, access and whether supported by an atomic owner batch; fetch exact schemas with mcp_describe_tool.

**Leseannotation · zulässige Sitzung**

- `query` · optional · string [1–256] chars
- `group` · optional · string [1–32] chars
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–32.0]

Beispielargumente · `{}`

### midi_create_events

Create up to 256 MIDI events atomically. CC/pitch bend/aftertouch/program use actual model validation; binary payload is optional hex, never interpreted as code.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `events` · Pflicht · array [1–256] items → object {kind: integer [0.0–7.0], tick: integer [0.0–3840000000.0], channel: integer [1.0–16.0], number: integer [0.0–127.0], value: integer [0.0–16383.0], order: integer [0.0–4294967295.0], payload_hex: string [0–4096] chars}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "events": [{"kind": 1, "tick": 1, "channel": 1, "number": 1, "value": 1}]}`

### midi_create_notes

Create up to 512 notes/chords in one atomic Undo step. MIDI pitch is the exact 0..127 wire value, start_tick is clip-local at 960 PPQ; no octave conversion.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `notes` · Pflicht · array [1–512] items → object {pitch: integer [0.0–127.0], start_tick: integer [0.0–3840000000.0], length_ticks: integer [1.0–3840000000.0], velocity: integer [1.0–127.0], channel: integer [1.0–16.0]}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "notes": [{"pitch": 1, "start_tick": 1, "length_ticks": 1, "velocity": 1, "channel": 1}]}`

### midi_delete_events

Remove exactly the selected event IDs in one Undo step.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `event_ids` · Pflicht · array [1–256] items, unique → string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "event_ids": ["1"]}`

### midi_delete_notes

Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_ids` · Pflicht · array [1–512] items, unique → string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_ids": ["1"]}`

### midi_list_events

Read exact CC, bend, program, channel/poly aftertouch, SysEx/meta/raw events. Kinds 0..7 match the existing data model; payload_hex is bounded and never a filesystem path.

**Leseannotation · zulässige Sitzung**

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{"clip_id": "1"}`

### midi_quantize_notes

Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_ids` · Pflicht · array [1–512] items, unique → string, UInt64 decimal
- `grid_ticks` · Pflicht · integer [1.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_ids": ["1"], "grid_ticks": 1}`

### midi_scale_clip

Scale MIDI source time by an explicit rational factor. Retain IDs, pitch, velocity, channels and global clip start; scale note/event times, lengths and source offsets together. Reject collapsed notes or out-of-range results atomically.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `numerator` · Pflicht · integer [1.0–64.0]
- `denominator` · Pflicht · integer [1.0–64.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "numerator": 1, "denominator": 1}`

### midi_transform_notes

Edit an explicit bounded note-ID set atomically using the existing Piano Roll command. No implicit all-notes selection.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_ids` · Pflicht · array [1–512] items, unique → string, UInt64 decimal
- `tick_delta` · Pflicht · integer [-3840000000.0–3840000000.0]
- `pitch_delta` · Pflicht · integer [-127.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_ids": ["1"], "tick_delta": 1, "pitch_delta": 1}`

### midi_update_events

Atomically update complete existing MIDI-event records by stable ID.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `events` · Pflicht · array [1–256] items → object {kind: integer [0.0–7.0], tick: integer [0.0–3840000000.0], channel: integer [1.0–16.0], number: integer [0.0–127.0], value: integer [0.0–16383.0], order: integer [0.0–4294967295.0], payload_hex: string [0–4096] chars, event_id: string, UInt64 decimal}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "events": [{"event_id": "1", "kind": 1, "tick": 1, "channel": 1, "number": 1, "value": 1}]}`

### midi_update_notes

Atomically replace full fields of up to 512 existing notes by stable ID; no partial success on an invalid note.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `notes` · Pflicht · array [1–512] items → object {pitch: integer [0.0–127.0], start_tick: integer [0.0–3840000000.0], length_ticks: integer [1.0–3840000000.0], velocity: integer [1.0–127.0], channel: integer [1.0–16.0], note_id: string, UInt64 decimal}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "notes": [{"note_id": "1", "pitch": 1, "start_tick": 1, "length_ticks": 1, "velocity": 1, "channel": 1}]}`

### move_audio_clip

Move one audio clip; preserve physical source frames and gain.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `start_tick` · Pflicht · integer [0.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "track_id": "1", "start_tick": 1}`

### move_marker

Move a marker to an absolute tick.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `marker_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · Pflicht · integer [0.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "marker_id": "1", "tick": 1}`

### move_midi_clip

Move one regular MIDI clip; preserve source-local notes and controllers.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `start_tick` · Pflicht · integer [0.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "track_id": "1", "start_tick": 1}`

### move_track_fx

Move an insert to a zero-based chain index, preserving its instance, state and automation. One Undo step.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `index` · Pflicht · integer [0.0–31.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "slot_id": "1", "index": 1}`

## Werkzeuge N

### new_project

Create an empty project; requires DAW discard permission when dirty. Not undoable across the project boundary.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

## Werkzeuge O

### open_project

Asynchronously open a project inside the user-approved directory. Dirty projects additionally require discard permission.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw"}`

### open_style

Open/migrate a bounded style inside the approved directory; project changes remain undoable.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw"}`

## Werkzeuge P

### paste_clips

Paste snapshots with fresh clip/note/event IDs and relative timing. Optional track anchors original row offsets; otherwise preserve source tracks. All-or-nothing.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `start_tick` · Pflicht · integer [0.0–3840000000.0]
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "start_tick": 1}`

### play

Start the existing DAW transport.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### plugin_add_to_track

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### plugin_capture_state

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### plugin_close_remote_window

End this client's plugin-window grant; retain the plugin instance and track.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `operation_id` · Pflicht · string [1–96] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "operation_id": "example"}`

### plugin_delete_automation_point

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### plugin_get_parameters

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `search` · optional · string [1–256] chars
- `sha256` · optional · string [1–64] chars
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### plugin_get_remote_window_status

Read this client's authorized window state. approval_required means local target confirmation is pending. No pixels or input token.

**Leseannotation · zulässige Sitzung**

- `operation_id` · Pflicht · string [1–96] chars

Beispielargumente · `{"operation_id": "example"}`

### plugin_get_state

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `search` · optional · string [1–256] chars
- `sha256` · optional · string [1–64] chars
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### plugin_list_automation

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `search` · optional · string [1–256] chars
- `sha256` · optional · string [1–64] chars
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### plugin_list_available

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `search` · optional · string [1–256] chars
- `sha256` · optional · string [1–64] chars
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### plugin_list_hosts

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### plugin_list_presets

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `search` · optional · string [1–256] chars
- `sha256` · optional · string [1–64] chars
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### plugin_put_automation_point

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### plugin_remote_window_frame_info

Read dimensions, latest frame and acknowledged input sequence of this client's approved remote-plugin window. No private capability token or desktop image is returned.

**Leseannotation · zulässige Sitzung**

- `operation_id` · Pflicht · string [1–64] chars

Beispielargumente · `{"operation_id": "example"}`

### plugin_remote_window_get_frame

Read a fresh JPEG as MCP image content from this session's approved local or cluster plugin editor. Optional after_frame_id waits for a newer frame by polling. Logical dimensions are input coordinates. Requires a writable authorized session and window approval.

**Leseannotation · zulässige Sitzung**

- `operation_id` · Pflicht · string [1–64] chars
- `after_frame_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"operation_id": "example"}`

### plugin_remote_window_input

Queue scoped move/down/up/wheel/key_down/key_up/release on this client's currently approved remote-plugin surface and exact latest frame. Local window approval is still required. Returns queued; frame_info.input_sequence confirms actual delivery. No desktop or permission injection.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `operation_id` · Pflicht · string [1–64] chars
- `frame_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `action` · Pflicht · string ∈ move, down, up, wheel, key_down, key_up, release [1–16] chars
- `x` · optional · number [0.0–8192.0]
- `y` · optional · number [0.0–8192.0]
- `button` · optional · integer [0.0–3.0]
- `wheel_x` · optional · number [-10.0–10.0]
- `wheel_y` · optional · number [-10.0–10.0]
- `key` · optional · integer [0.0–16777215.0]
- `modifiers` · optional · integer [0.0–15.0]
- `text` · optional · string [1–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "operation_id": "example", "frame_id": "1", "action": "move"}`

### plugin_remove_from_track

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### plugin_request_remote_window

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### plugin_save_preset

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### plugin_scan_host

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### plugin_set_parameter

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### plugin_set_preset

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### preview_style

Preview an unsaved section on the existing engine. Refuses existing playback/recording; play=false stops only this editor's preview.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `play` · Pflicht · boolean
- `section` · optional · integer [0.0–7.0]
- `root` · optional · integer [0.0–11.0]
- `chord_type` · optional · integer [0.0–9.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "play": false}`

## Werkzeuge R

### redo

Redo one existing DAW history step.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### refresh_sampler_presets

Refresh the app-managed preset catalog in the background. Poll get_sampler_preset_status.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### remove_automation_point

Remove exactly the addressed point, undoably. Requires Edit and Destructive permissions; no other target changes.

**Schreibzugriff · lokale Freigabe · Mixer und Automation · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `target_id` · Pflicht · string [1–1024] chars
- `point_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "target_id": "example", "point_id": "1"}`

### remove_midi_note

Delete exactly one existing note; undoable.

**Schreibzugriff · lokale Freigabe · MIDI und Clips · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_id": "1"}`

### remove_style_pattern_note

Remove exactly one style note; undoable.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `section` · Pflicht · integer [0.0–7.0]
- `part` · Pflicht · integer [0.0–4.0]
- `note_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "section": 1, "part": 1, "note_id": "1"}`

### remove_track_fx

Remove one insert and its automation; capture native state for Undo. Other instances retain their IDs.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "slot_id": "1"}`

### rename_marker

Rename one marker.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `marker_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "marker_id": "1", "name": "QA example"}`

### rename_performance_preset

Rename one library preset, never overwrite.

**Schreibzugriff · lokale Freigabe · Instrumente, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars
- `new_name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example", "new_name": "example"}`

### rename_track

Rename a track by stable ID.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "name": "QA example"}`

### replace_track_fx

Replace at the same chain position with a fresh instance/slot ID. Old automation is restored only by Undo and cannot address the replacement.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `plugin_class_id` · Pflicht · string [1–32] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "slot_id": "1", "plugin_class_id": "example"}`

### reset_dsp_performance_counters

Start a new DSP measurement generation and clear sampled warnings. Requires exact local approval.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

Ausgabefelder · `measurement_generation`

### resize_audio_clip

Non-destructive audio trim, exact source frames or tempo-aware tick length; reject source overruns. No file writes or implicit looping.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `length_ticks` · optional · integer [1.0–3840000000.0]
- `start_tick` · optional · integer [0.0–3840000000.0]
- `source_offset_frames` · optional · integer [0.0–9007199254740991.0]
- `length_frames` · optional · integer [1.0–9007199254740991.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1"}`

### resize_midi_clip

Non-destructive visible MIDI window; preserve hidden notes/events. No implicit looping.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `length_ticks` · Pflicht · integer [1.0–3840000000.0]
- `start_tick` · optional · integer [0.0–3840000000.0]
- `source_offset_ticks` · optional · integer [0.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "length_ticks": 1}`

### retry_cluster_job_locally

Retry a failed/cancelled/lost job locally with a fresh ID and staging destination, preserving existing exports.

**Schreibzugriff · lokale Freigabe · Cluster, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `job_id` · Pflicht · string [1–32] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "job_id": "example"}`

### retry_plugin_slot

Retry the last failed preparation for one assigned local VST3 slot. The project assignment remains the same. Read get_track for status and the native operation ID.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "slot_id": "1"}`

## Werkzeuge S

### save_performance_preset

Save a fresh local performance preset with instrument states. Never overwrite. No arbitrary paths.

**Schreibzugriff · lokale Freigabe · Instrumente, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "name": "QA example"}`

### save_project

Asynchronously save the current project. Existing targets require DAW overwrite permission.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### save_project_as

Asynchronously save a snapshot inside the approved directory; never silently overwrite.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/Example.opendaw"}`

### save_project_copy

Save a copy of the song to a new approved .opendaw path without changing the open project's path or saved revision. Poll get_operation.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw"}`

### save_sampler_preset

Save the assigned sampler as a new app-managed preset. Poll get_sampler_preset_status.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "name": "QA example"}`

### save_style

Atomically save/export a style within the local approved directory. Existing file overwrite also requires destructive permission; bundled files protected.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `overwrite` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw"}`

### scan_sample_library

Refresh the local sample index recursively. Existing analyzed rows keep their analysis while the underlying file is unchanged.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `library_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "library_id": "1"}`

### search_samples

Search indexed file names and folders with optional format and estimated category filters. Results are paginated.

**Leseannotation · zulässige Sitzung**

- `library_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `query` · optional · string [1–256] chars
- `format` · optional · string [1–16] chars
- `category` · optional · string [1–32] chars
- `offset` · optional · integer [0.0–2000000.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"library_id": "1"}`

### search_vst3_presets

Search approved local VST3 preset files in the background. Use refresh once, then poll the same root and class. Categories come from file metadata.

**Leseannotation · zulässige Sitzung**

- `root` · Pflicht · string [1–4096] chars
- `class_id` · Pflicht · string [1–32] chars
- `query` · optional · string [1–128] chars
- `category` · optional · string [1–128] chars
- `offset` · optional · integer [0.0–4096.0]
- `limit` · optional · integer [1.0–32.0]
- `refresh` · optional · boolean

Beispielargumente · `{"root": "example", "class_id": "example"}`

### set_arranger_chord_control_region

Set inclusive chord region and deterministic release policy. Channel zero accepts all inputs.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `low` · Pflicht · integer [0.0–127.0]
- `high` · Pflicht · integer [0.0–127.0]
- `input_channel` · optional · integer [0.0–16.0]
- `hold_last` · optional · boolean
- `stop_on_release` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "low": 1, "high": 1}`

### set_arranger_mode

Enable/disable Keyboard Arranger, retaining DAW and performance instruments.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `enabled` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "enabled": false}`

### set_arranger_part_instrument

Assign existing SoundFont or configured default GM font to a part. Sampler/VST3 use existing target-track tools/GUI. No budget override.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `part` · Pflicht · integer [0.0–4.0]
- `soundfont_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · Pflicht · integer [0.0–16383.0]
- `program` · Pflicht · integer [0.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "part": 1, "bank": 1, "program": 1}`

### set_arranger_part_volume

Set one accompaniment part gain and enabled flag through the existing mixer.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `part` · Pflicht · integer [0.0–4.0]
- `volume` · Pflicht · number [0.0–2.0]
- `enabled` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "part": 1, "volume": 1}`

### set_arranger_variation

Choose Main A/B/C/D. During playback applied at the next bar boundary.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `variation` · Pflicht · integer [0.0–3.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "variation": 1}`

### set_arranger_volume

Set global accompaniment gain; existing master processing retained.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `volume` · Pflicht · number [0.0–1.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "volume": 1.0}`

### set_auto_stop_at_out

Persist automatic stop at OUT during linear arranger playback. OUT defaults to the end of the song content when no marker is saved. Read the setting with get_transport.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `enabled` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "enabled": false}`

### set_automation_points

Atomic insert/update/replace_range, max 128 points. update requires point_id on every record. replace_range requires inclusive bounds and Destructive permission; empty array explicitly clears only that range. One revision and one Undo step.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `target_id` · Pflicht · string [1–1024] chars
- `strategy` · Pflicht · string [1–24] chars
- `start_tick` · optional · integer [0.0–3840000000.0]
- `end_tick` · optional · integer [0.0–3840000000.0]
- `enabled` · optional · boolean
- `visible` · optional · boolean
- `points` · Pflicht · array […–128] items → object {point_id: string, UInt64 decimal, tick: integer [0–3840000000.0], value: number [-1–16383], curve_type: integer [0–5]}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "target_id": "example", "strategy": "example", "points": []}`

### set_automation_segment_curve

Set only an adjacent segment's shape as one undoable edit. Requires current revision, bridge epoch and request ID. Rejects mute/discrete targets.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `channel_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `target` · optional · integer [0.0–2.0]
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `parameter` · optional · string [1–128] chars
- `first_point_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `last_point_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `curve_type` · Pflicht · integer [0.0–5.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "first_point_id": "1", "last_point_id": "1", "curve_type": 1}`

### set_dj_mode

Switch the shared engine safely; refuses active DAW recording and pauses decks on exit.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `enabled` · Pflicht · boolean
- `expected_dj_revision` · Pflicht · string, UInt64 decimal

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "enabled": false, "expected_dj_revision": "1"}`

### set_dsp_category_enabled

Change eligibility for one DSP category at a safe boundary. Requires exact approval in the DAW.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dsp_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `category` · Pflicht · string ∈ audio_tracks, sampler, soundfont, vsti, vst_fx [1–12] chars
- `enabled` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dsp_revision": "1", "category": "audio_tracks", "enabled": false}`

Ausgabefelder · `operation_id`, `status`, `transition`, `settings`

### set_dsp_processing_mode

Request a processing mode for realtime or offline. Requires exact approval in the DAW. Realtime activation can be deferred.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dsp_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `scope` · Pflicht · string ∈ realtime, offline [1–8] chars
- `mode` · Pflicht · string ∈ SERIAL, AUTO, MANUAL [1–6] chars
- `allow_live_change` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dsp_revision": "1", "scope": "offline", "mode": "SERIAL"}`

Ausgabefelder · `operation_id`, `status`, `transition`, `settings`

### set_dsp_settings

Validate and atomically persist one DSP settings patch. Requires exact local approval. Poll a pending activation by operation_id.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dsp_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `realtime_mode` · optional · string ∈ SERIAL, AUTO, MANUAL [1–6] chars
- `offline_mode` · optional · string ∈ SERIAL, AUTO, MANUAL [1–6] chars
- `realtime_workers` · optional · integer [1.0–32.0]
- `offline_workers` · optional · integer [1.0–32.0]
- `audio_tracks` · optional · boolean
- `sampler` · optional · boolean
- `soundfont` · optional · boolean
- `vsti` · optional · boolean
- `vst_fx` · optional · boolean
- `allow_live_change` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dsp_revision": "1"}`

Ausgabefelder · `operation_id`, `status`, `transition`, `settings`

### set_dsp_worker_count

Set the manual worker count for one scope, within the engine limit. Does not select MANUAL mode. Requires exact local approval.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_dsp_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `scope` · Pflicht · string ∈ realtime, offline [1–8] chars
- `worker_count` · Pflicht · integer [1.0–32.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_dsp_revision": "1", "scope": "offline", "worker_count": 2}`

Ausgabefelder · `operation_id`, `status`, `transition`, `settings`

### set_keyboard_mode

Switch DAW/Keyboard safely; preserves project tracks and releases live notes.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `enabled` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "enabled": false}`

### set_keyboard_split

First zone ends at S-1; all remaining zones start at S. Requires two zones.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `note` · Pflicht · integer [1.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "note": 1}`

### set_light_guide_enabled

NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; no HID access.

**Kompatibilitätseintrag · NOT SUPPORTED**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `enabled` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "enabled": false}`

### set_light_guide_zone_colors

NOT SUPPORTED: Light Guide retired. Compatibility entry returns not_supported; settings are ignored.

**Kompatibilitätseintrag · NOT SUPPORTED**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `background` · optional · integer [0.0–63.0]
- `chord` · optional · integer [0.0–63.0]
- `layer1` · optional · integer [0.0–63.0]
- `layer2` · optional · integer [0.0–63.0]
- `layer3` · optional · integer [0.0–63.0]
- `layer4` · optional · integer [0.0–63.0]
- `highlight` · optional · boolean
- `sustain` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### set_loop_enabled

Enable/disable arranger loop. Recording remains linear with loop temporarily suspended.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `enabled` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "enabled": false}`

### set_loop_region

Set valid IN/OUT in one undoable transaction; OUT must follow IN.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `in_tick` · Pflicht · integer [0.0–3840000000.0]
- `out_tick` · Pflicht · integer [1.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "in_tick": 1, "out_tick": 1}`

### set_metronome

Set actual owner metronome without changing the song revision. Remote use: host_gateway_call with owner confirmation.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `enabled` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "enabled": false}`

### set_metronome_output

Explicitly permit or mute click on this owner hardware output. Never sends click over cluster audio or exports. Remote use: host_gateway_call.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `local` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "local": false}`

### set_midi_note_velocity

Edit velocity without changing other note fields.

**Schreibzugriff · lokale Freigabe · MIDI und Clips**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `clip_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `velocity` · Pflicht · integer [1.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "clip_id": "1", "note_id": "1", "velocity": 1}`

### set_sampler_settings

Patch native sampler polyphony and mapping. Overlap is layer, round_robin, or exclusive.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `voices` · optional · integer [1.0–64.0]
- `drumkit` · optional · boolean
- `overlap` · optional · string [1–16] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1"}`

### set_song_metadata

Patch supplied song fields atomically; empty strings clear fields. One Undo step. Cover selection is local GUI only; optional clear_cover removes the embedded project cover undoably. Original files are never changed.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `title` · optional · string [0–4096] chars
- `artist` · optional · string [0–4096] chars
- `album` · optional · string [0–4096] chars
- `album_artist` · optional · string [0–4096] chars
- `date` · optional · string [0–64] chars
- `genre` · optional · string [0–4096] chars
- `track_number` · optional · string [0–32] chars
- `disc_number` · optional · string [0–32] chars
- `composer` · optional · string [0–4096] chars
- `comment` · optional · string [0–16384] chars
- `copyright` · optional · string [0–4096] chars
- `isrc` · optional · string [0–12] chars
- `clear_cover` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### set_song_position

Seek to an absolute song tick (960 PPQ).

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `tick` · Pflicht · integer [0.0–3840000000.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "tick": 1}`

### set_style_drum_mapping

Map a source drum note to plugin MIDI note, or -1 to omit. Mapping never guesses the plugin's drum kit.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `part` · Pflicht · integer [0.0–4.0]
- `source` · Pflicht · integer [0.0–127.0]
- `destination` · Pflicht · integer [-1.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "part": 1, "source": 1, "destination": 1}`

### set_style_pattern

Replace one selected pattern atomically. Empty notes clears it. Harmonic degree 0..5; drums use MIDI pitch 0..127.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `section` · Pflicht · integer [0.0–7.0]
- `part` · Pflicht · integer [0.0–4.0]
- `notes` · Pflicht · array […–512] items → object {tick: integer [0–30719], length: integer [1–30720], degree: integer [0–127], octave: integer [-2–2], chromatic: integer [0–11], velocity: integer [1–127]}

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "section": 1, "part": 1, "notes": []}`

### set_style_section

Configure length, allowed launch quantum, and automatic/repeat/stop/explicit-next transition. Rejects truncation of existing notes.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `section` · Pflicht · integer [0.0–7.0]
- `bars` · Pflicht · integer [1.0–8.0]
- `quantization` · Pflicht · integer [120.0–3840.0]
- `transition` · Pflicht · integer [0.0–3.0]
- `next` · optional · integer [-1.0–7.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "section": 1, "bars": 1, "quantization": 120, "transition": 1}`

### set_tempo

Set the project's initial tempo using the existing tempo command.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `bpm` · Pflicht · number [20.0–400.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "bpm": 120}`

### set_time_signature

Set the existing initial meter (denominator must be a supported power of two).

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `numerator` · Pflicht · integer [1.0–32.0]
- `denominator` · Pflicht · integer [1.0–32.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "numerator": 1, "denominator": 1}`

### set_track_fx_bypass

Set latency-preserving host bypass with a 5 ms wet/dry transition; keeps native state and uses the same state as the GUI.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bypass` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "slot_id": "1", "bypass": false}`

### set_track_mute

Set track mute.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `value` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "value": false}`

### set_track_pan

Set track pan (-1 left, +1 right).

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `value` · Pflicht · number [-1.0–1.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "value": 1.0}`

### set_track_solo

Set track solo.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `value` · Pflicht · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "value": false}`

### set_track_volume

Set linear track gain (1 = unity).

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `value` · Pflicht · number [0.0–2.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "value": 1}`

### song_get_dirty_state

C3.9 alias of get_project_modified_state. Cluster lifecycle is coordinated; poll returned operation_id to completion.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### song_get_info

C3.9 alias of get_project_info. Cluster lifecycle is coordinated; poll returned operation_id to completion.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### song_list_tracks

C3.9 alias of list_tracks. Cluster lifecycle is coordinated; poll returned operation_id to completion.

**Leseannotation · zulässige Sitzung**

- `offset` · optional · integer [0–65536]
- `limit` · optional · integer [1–64]
- `revision` · optional · string, UInt64 decimal

Beispielargumente · `{}`

### song_new

C3.9 alias of new_project. Cluster lifecycle is coordinated; poll returned operation_id to completion.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### song_open

C3.9 alias of open_project. Cluster lifecycle is coordinated; poll returned operation_id to completion.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw"}`

### song_save

C3.9 alias of save_project. Cluster lifecycle is coordinated; poll returned operation_id to completion.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### song_save_as

C3.9 alias of save_project_as. Cluster lifecycle is coordinated; poll returned operation_id to completion.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw"}`

### soundfont_assign_to_track

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### soundfont_editor_preview

Prepare a preset, send note_on or note_off, send all_notes_off or stop. Preview shares the GUI audio engine and does not edit the song.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_editor_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `action` · Pflicht · string [1–16] chars
- `preset_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `note` · optional · integer [0.0–127.0]
- `velocity` · optional · integer [1.0–127.0]
- `channel` · optional · integer [1.0–16.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_editor_revision": "1", "action": "example"}`

### soundfont_file

One cancellable shared SoundFont worker. Actions open/save (.odsfproj), export (.sf2), inspect (read-only .sf2/.sf3), import_font (editable SF2/SF3 copy preserving foreign HYDRA data), import (audio sample), cancel (only this client's job). Returns job_id; read editor status for completion. Paths and origins must be within the grant. Never replaces files unless overwrite is explicit and Destructive is granted; dirty open needs explicit discard and Destructive. Commit rechecks owner epoch and revisions.

**Schreibzugriff · lokale Freigabe · Instrumente, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_editor_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `action` · Pflicht · string [1–16] chars
- `path` · optional · string [1–4096] chars
- `instrument_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `discard` · optional · boolean
- `overwrite` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_editor_revision": "1", "action": "example"}`

### soundfont_get_preset_info

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `search` · optional · string [1–256] chars
- `sha256` · optional · string [1–64] chars
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### soundfont_get_track_assignment

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `search` · optional · string [1–256] chars
- `sha256` · optional · string [1–64] chars
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### soundfont_import_samples

Import approved audio files into the GUI SoundFont editor in one undo step. Optional first_note maps successive files to consecutive MIDI notes. Poll get_soundfont_editor.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `expected_editor_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `paths` · Pflicht · array [1–32] items → string [1–4096] chars
- `instrument_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `first_note` · optional · integer [0.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "expected_editor_revision": "1", "paths": ["example"]}`

### soundfont_list_hosts

Read authenticated cluster state. Stable node IDs; no pairing, trust or permission changes.

**Leseannotation · zulässige Sitzung**

Beispielargumente · `{}`

### soundfont_list_libraries

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `search` · optional · string [1–256] chars
- `sha256` · optional · string [1–64] chars
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### soundfont_scan_library

Use the existing host resource command, with local permission epoch and exact target revision/generation/song guards. Poll cluster_get_operation. Remote windows require the target's GUI approval; MCP cannot approve or inject input.

**Schreibzugriff · lokale Freigabe · Instrumente**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `host_id` · Pflicht · string [1–64] chars
- `host_revision` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `host_generation` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `song_id` · Pflicht · string [0–64] chars
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `sha256` · optional · string [1–64] chars
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `plugin_key` · optional · string [1–256] chars
- `class_id` · optional · string [1–64] chars
- `parameter` · optional · string [1–128] chars
- `value` · optional · number [0.0–1.0]
- `preset_id` · optional · string [1–64] chars
- `point_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "host_id": "example", "host_revision": "1", "host_generation": "1", "song_id": "example"}`

### soundfont_search_presets

Read bounded host-owned metadata, never binaries, arbitrary paths, screenshots or input tokens. Use refresh once then poll until busy is false.

**Leseannotation · zulässige Sitzung**

- `host_id` · Pflicht · string [1–64] chars
- `refresh` · optional · boolean
- `search` · optional · string [1–256] chars
- `sha256` · optional · string [1–64] chars
- `slot_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_id` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `bank` · optional · integer [0.0–16383.0]
- `program` · optional · integer [0.0–127.0]
- `offset` · optional · integer [0.0–65536.0]
- `limit` · optional · integer [1.0–64.0]

Beispielargumente · `{"host_id": "example"}`

### start_audio_analysis

Start one asynchronous read-only snapshot analysis. Returns analysis_id; poll status. Never edits project/Undo/revision. External path (audio only) needs External permission and the approved directory. See capabilities for scope and limits.

**Leseannotation · zulässige Sitzung**

- `revision` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_ids` · optional · array […–16] items, unique → string, UInt64 decimal
- `master` · optional · boolean
- `include_tracks` · optional · boolean
- `region` · optional · boolean
- `include_master_effects` · optional · boolean
- `respect_mute_solo` · optional · boolean
- `pitch` · optional · boolean
- `path` · optional · string [1–4096] chars
- `key_root` · optional · integer [-1.0–11.0]
- `minor` · optional · boolean
- `timing_mode` · optional · integer [0.0–3.0]
- `grid_ticks` · optional · integer [1.0–3840.0]
- `tolerance_ticks` · optional · integer [0.0–960.0]
- `range_low` · optional · integer [0.0–127.0]
- `range_high` · optional · integer [0.0–127.0]

Beispielargumente · `{}`

### start_combined_analysis

Start one asynchronous read-only snapshot analysis. Returns analysis_id; poll status. Never edits project/Undo/revision. External path (audio only) needs External permission and the approved directory. See capabilities for scope and limits.

**Leseannotation · zulässige Sitzung**

- `revision` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_ids` · optional · array […–16] items, unique → string, UInt64 decimal
- `master` · optional · boolean
- `include_tracks` · optional · boolean
- `region` · optional · boolean
- `include_master_effects` · optional · boolean
- `respect_mute_solo` · optional · boolean
- `pitch` · optional · boolean
- `path` · optional · string [1–4096] chars
- `key_root` · optional · integer [-1.0–11.0]
- `minor` · optional · boolean
- `timing_mode` · optional · integer [0.0–3.0]
- `grid_ticks` · optional · integer [1.0–3840.0]
- `tolerance_ticks` · optional · integer [0.0–960.0]
- `range_low` · optional · integer [0.0–127.0]
- `range_high` · optional · integer [0.0–127.0]

Beispielargumente · `{}`

### start_midi_analysis

Start one asynchronous read-only snapshot analysis. Returns analysis_id; poll status. Never edits project/Undo/revision. External path (audio only) needs External permission and the approved directory. See capabilities for scope and limits.

**Leseannotation · zulässige Sitzung**

- `revision` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `track_ids` · optional · array […–16] items, unique → string, UInt64 decimal
- `master` · optional · boolean
- `include_tracks` · optional · boolean
- `region` · optional · boolean
- `include_master_effects` · optional · boolean
- `respect_mute_solo` · optional · boolean
- `pitch` · optional · boolean
- `path` · optional · string [1–4096] chars
- `key_root` · optional · integer [-1.0–11.0]
- `minor` · optional · boolean
- `timing_mode` · optional · integer [0.0–3.0]
- `grid_ticks` · optional · integer [1.0–3840.0]
- `tolerance_ticks` · optional · integer [0.0–960.0]
- `range_low` · optional · integer [0.0–127.0]
- `range_high` · optional · integer [0.0–127.0]

Beispielargumente · `{}`

### start_midi_audio_diagnosis

Start one bounded read-only detached MIDI/audio signal diagnosis. No project/assignment changes, user files or live playback. Reports actual instrument/pre-insert/post-insert/mixer/master measurements and bank/program conflicts. Default 5 seconds. Poll get_analysis_status, then get_midi_audio_diagnosis; cancel_analysis cancels the private job.

**Leseannotation · zulässige Sitzung**

- `start_tick` · optional · number [0.0–3840000000.0]
- `seconds` · optional · number [0.1–30.0]

Beispielargumente · `{}`

### stop

Stop the existing DAW transport.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### stop_isolated_plugin

Request a controlled stop of the isolated local process for this slot. The assignment and saved state are preserved. Read get_track for status and use retry_plugin_slot to restart.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `slot_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "slot_id": "1"}`

### submit_cluster_analysis

Analyze one approved local audio file with the existing analyzer. execution: local, auto or worker; worker requires worker_id. Auto may fall back locally. No project edits or output overwrite.

**Schreibzugriff · lokale Freigabe · Cluster, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `execution` · Pflicht · string [1–6] chars
- `worker_id` · optional · string [1–32] chars
- `pitch` · optional · boolean
- `timeout_seconds` · optional · integer [1.0–300.0]
- `priority` · optional · integer [-10.0–10.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw", "execution": "exampl"}`

### submit_cluster_render

Render an approved saved .opendaw snapshot with all approved SoundFont/sample dependencies. Explicit WAV/FLAC, pcm16/pcm24/float32, rate, channels, range and tail. Unsupported plugins/shared FX reject distribution. Result stays in private staging.

**Schreibzugriff · lokale Freigabe · Cluster, Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `path` · Pflicht · string [1–4096] chars
- `execution` · Pflicht · string [1–6] chars
- `worker_id` · optional · string [1–32] chars
- `format` · Pflicht · string [1–4] chars
- `encoding` · Pflicht · string [1–7] chars
- `sample_rate` · Pflicht · integer [44100.0–96000.0]
- `channels` · Pflicht · integer [1.0–2.0]
- `region` · Pflicht · boolean
- `tail_seconds` · Pflicht · number [0.0–60.0]
- `timeout_seconds` · optional · integer [1.0–300.0]
- `priority` · optional · integer [-10.0–10.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "path": "QA/example.opendaw", "execution": "exampl", "format": "exam", "encoding": "example", "sample_rate": 44100, "channels": 1, "region": false, "tail_seconds": 1}`

## Werkzeuge T

### track_create

Create exactly one MIDI/audio/submix/cluster track on this actual owner. parent_id is mandatory: 0 explicitly means this host's root; use the worker bus ID plus binding_id for the Windows cluster projection. No fallback, no implicit assignment.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · Cluster-Freigabe bei Cluster-Spuren**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `kind` · Pflicht · string ∈ midi, audio, submix, cluster [1–16] chars
- `name` · Pflicht · string [1–128] chars
- `parent_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `binding_id` · optional · string [1–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "kind": "midi", "name": "QA example", "parent_id": "1"}`

### track_delete

Delete one ordinary leaf track. Bound buses and parents require a reviewed cluster deletion plan. No cascade or deletion of external files.

**Schreibzugriff · lokale Freigabe · Spuren und Transport · kritische Aktion**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1"}`

### track_duplicate

Duplicate one unbound track with fresh clip/note/event/automation/plugin IDs. Retain resource references and routing. Never duplicate a binding or its children.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · Pflicht · string [1–128] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "name": "QA example"}`

### track_record_arm

Arm this exact owner's MIDI or audio track using its existing record-arm command. Track 0 explicitly disarms. Runtime-only action, not allowed inside an atomic model batch; recording requires a separate authorized action.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `source` · Pflicht · integer [1.0–2.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "source": 1}`

### track_reorder

Move a track within its current routing siblings using the same GUI command.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `index` · Pflicht · integer [0.0–4095.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "index": 1}`

### track_route

Explicitly route a track to a submix/cluster bus, or to this owner's root (0). Ownership is still this exact host; cross-host moves use a separate reviewed operation.

**Schreibzugriff · lokale Freigabe · Spuren und Transport, Cluster**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `parent_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `binding_id` · optional · string [1–64] chars

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "parent_id": "1"}`

### track_set_transpose

Set explicit semitone transpose; MIDI pitches and octave display are otherwise unchanged.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `semitones` · Pflicht · integer [-48.0–48.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "semitones": 1}`

## Werkzeuge U

### undo

Undo one existing DAW history step.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.


Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch"}`

### update_automation_point

Patch a stable point ID without replacing other points. Omitted tick/value/shape remain unchanged; reject collisions and discrete nonlinear curves.

**Schreibzugriff · lokale Freigabe · Mixer und Automation**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `target_id` · Pflicht · string [1–1024] chars
- `point_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · optional · integer [0.0–3840000000.0]
- `value` · optional · number [-1.0–16383.0]
- `curve_type` · optional · integer [0.0–5.0]
- `enabled` · optional · boolean
- `visible` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "target_id": "example", "point_id": "1"}`

### update_keyboard_zone

Atomically update a zone. Held-note destinations remain fixed; channel zero means any input/preserve output.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `zone_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars
- `enabled` · optional · boolean
- `low` · optional · integer [0.0–127.0]
- `high` · optional · integer [0.0–127.0]
- `octave` · optional · integer [-4.0–4.0]
- `transpose` · optional · integer [-48.0–48.0]
- `volume` · optional · number [0.0–2.0]
- `pan` · optional · number [-1.0–1.0]
- `velocity_low` · optional · integer [1.0–127.0]
- `velocity_high` · optional · integer [1.0–127.0]
- `velocity_curve` · optional · integer [0.0–3.0]
- `velocity_gain` · optional · integer [1.0–200.0]
- `fixed_velocity` · optional · integer [1.0–127.0]
- `input_channel` · optional · integer [0.0–16.0]
- `output_channel` · optional · integer [0.0–16.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "zone_id": "1"}`

### update_sampler_zone

Patch a zone atomically. Gain is linear, pan is -1 to 1, fine tune is cents, loop frames are unsigned IDs with an exclusive end.

**Schreibzugriff · lokale Freigabe · Instrumente, Instrumentenbearbeitung**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `track_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `zone_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `root_note` · optional · integer [0.0–127.0]
- `key_low` · optional · integer [0.0–127.0]
- `key_high` · optional · integer [0.0–127.0]
- `velocity_low` · optional · integer [1.0–127.0]
- `velocity_high` · optional · integer [1.0–127.0]
- `transpose` · optional · integer [-48.0–48.0]
- `fine_tune` · optional · number [-100.0–100.0]
- `gain` · optional · number [0.0–2.0]
- `pan` · optional · number [-1.0–1.0]
- `one_shot` · optional · boolean
- `loop` · optional · boolean
- `loop_start` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `loop_end` · optional · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `round_robin_group` · optional · integer [0.0–32.0]
- `variant` · optional · integer [0.0–127.0]
- `priority` · optional · integer [-128.0–127.0]
- `choke_group` · optional · integer [0.0–127.0]
- `enabled` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "track_id": "1", "zone_id": "1"}`

### update_style_pattern_note

Replace fields of one stable style note ID.

**Schreibzugriff · lokale Freigabe · Dateien und Projekte**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `section` · Pflicht · integer [0.0–7.0]
- `part` · Pflicht · integer [0.0–4.0]
- `note_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `tick` · Pflicht · integer [0.0–30719.0]
- `length` · Pflicht · integer [1.0–30720.0]
- `degree` · Pflicht · integer [0.0–127.0]
- `octave` · Pflicht · integer [-2.0–2.0]
- `chromatic` · Pflicht · integer [0.0–11.0]
- `velocity` · Pflicht · integer [1.0–127.0]

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "section": 1, "part": 1, "note_id": "1", "tick": 1, "length": 1, "degree": 1, "octave": 1, "chromatic": 1, "velocity": 1}`

### update_submix_group

Atomically patch bus configuration in one Undo step. Membership uses existing edit_submix assign (group_id 0 detaches); FX and automation tools accept the bus ID. edit_submix dissolve protects existing bus processing; remove explicitly discards bus FX/automation. Both retain every member and require Destructive.

**Schreibzugriff · lokale Freigabe · Spuren und Transport**

Pflicht für Schreibaufrufe · `expected_revision`, `request_id`, `bridge_epoch`.

- `group_id` · Pflicht · string, UInt64 decimal · Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.
- `name` · optional · string [1–128] chars
- `colour` · optional · integer [4278190080.0–4294967295.0]
- `index` · optional · integer [0.0–255.0]
- `volume` · optional · number [0.0–2.0]
- `pan` · optional · number [-1.0–1.0]
- `mute` · optional · boolean
- `solo` · optional · boolean

Beispielargumente · `{"request_id": "qa-request-001", "expected_revision": "1", "bridge_epoch": "example-epoch", "group_id": "1"}`
