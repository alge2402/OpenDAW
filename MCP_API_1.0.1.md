# OpenDAW MCP 1.0.1

Der Server meldet `serverInfo.version: 1.0.1`. Die neuen Werkzeuge ergänzen den bestehenden Katalog. [Die vom Server ausgegebenen JSON-Schemas](docs/mcp/schemas-1.0.1.json) enthalten alle neuen Eingaben und Grenzen. Für bestehende Werkzeuge gelten die bisherigen Schemas aus `tools/list`.

Schreibvorgänge brauchen `request_id`, `expected_revision` und `bridge_epoch`. Ermittle Revision und Epoch über den Projektstatus. Nach einem Verbindungsabbruch prüfe den Zustand des ursprünglichen Aufrufs anhand seiner Auftrags-ID.

| Bereich | Werkzeuge und Verhalten |
|---|---|
| Projekt | `close_project` und die vorhandenen `new_project`/`song_new` behandeln den Wechsel eines sauberen lokalen Songs als reguläre Bearbeitung. Ein ungespeicherter Song erfordert die explizite Verwerfen-Freigabe. `get_project_path` ist an die wirksame Dateifreigabe gebunden. `save_project_copy` liefert eine `operation_id` und legt eine neue Datei an. `get_operation` liefert zusätzlich `outcome`. |
| Transport | `set_auto_stop_at_out` schaltet den automatischen Stopp ein oder aus. `get_transport` gibt den gesetzten Marker, den Loop-Zustand und den letzten Stoppgrund zurück. |
| Sample-Index | `list_sample_libraries` und `get_sample_library_info` liefern Bibliotheks-IDs aus bestehenden Ordnerfreigaben. `scan_sample_library`, `cancel_sample_scan` und `get_sample_index_status` verwalten den asynchronen Index. `search_samples`, `get_sample_info` und `analyze_sample` liefern Treffer und analysierte Metadaten. |
| Nativer Sampler | `assign_sampler_instrument`, `get_sampler_info` und `set_sampler_settings` arbeiten auf einer MIDI-Spur. `load_sampler_sample` und `load_sampler_samples` liefern eine `operation_id`. `list_sampler_zones`, `update_sampler_zone`, `duplicate_sampler_zone` und `delete_sampler_zone` bearbeiten das Mapping. Die Preset-Werkzeuge listen, aktualisieren oder speichern Presets und melden den Auftragszustand. |
| SoundFont-Editor | `soundfont_import_samples` importiert mehrere Dateien in einem Editorauftrag. `soundfont_editor_preview` unterstützt Vorbereitung, Noten, All Notes Off und Stopp. `get_soundfont_editor` liefert die eigene `editor_revision` und den Auftragszustand. Die bestehenden Editor-, Inspektions- und Dateiwerkzeuge bleiben verfügbar. |

Für den Sampler liegen Tonhöhen im MIDI-Bereich 0–127, die Velocity im Bereich 1–127, Panorama zwischen −1 und +1 und die lineare Verstärkung zwischen 0 und 2. Loop-Grenzen sind Frames der Quelldatei mit exklusivem Ende. Choke-Gruppe 0 deaktiviert die Gruppierung.

Datei- und Metadatenzugriffe sind sitzungsgebunden. Die Sample-Index-Suche ist auf die jeweilige Bibliotheksfreigabe beschränkt. Ein SoundFont-Editorauftrag und eine MCP-Vorschau bleiben ihrem jeweiligen Client zugeordnet.
