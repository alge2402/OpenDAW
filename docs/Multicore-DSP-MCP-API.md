# OpenDAW 1.0.1 – Multicore-DSP über MCP

**Phase F · MCP-API-Version 1**

Die DSP-Werkzeuge liegen im normalen paginierten MCP-Katalog. Verwende `tools/list` und folge `nextCursor`. Die Definitionen veröffentlichen Eingabe- und Ausgabeschemas. Die Tabellen beschreiben die fachlichen Felder in `structuredContent.data`. Der bestehende JSON-RPC-Rahmen enthält bei einem Toolfehler `ok: false` und `code` sowie eine Meldung. Ungültige Eingabetypen oder Enum-Werte werden als JSON-RPC `-32602` abgewiesen. [Katalog und Validierung](../src/bridge/Protocol.cpp)

## Lesen

| Werkzeug | Optionale Eingaben | Ergebnis |
| --- | --- | --- |
| `get_cpu_topology` | Keine | CPU-Modell, physische Kerne, logische Prozessoren, Prozessorgruppen, prozessverfügbare Ressourcen und beide Worker-Grenzen. Unbekannte Topologiewerte sind `null`. |
| `get_dsp_engine_status` | Keine | Angeforderter und aktiver Echtzeitmodus, aktive Worker, Offline-Modus, Worker-Schätzung und tatsächliche Zahl des letzten oder laufenden Exports, Transport, Stop-Grund, Gerätestatus und Samplerate, Frames pro Callback, Callback-Budget in µs sowie Graph- und DSP-Einstellungsrevision. |
| `get_dsp_settings` | Keine | Gewünschte und effektive Werte für Echtzeit und Offline, fünf Kategorien, Live-Wechsel-Option, Einstellungsrevision und die validierten Profilwerte. `preference_state` unterscheidet `saved`, `defaults`, `invalid` und `unavailable`. `saved_configuration` ist nur im Zustand `saved` ein Objekt. |
| `get_dsp_worker_status` | `worker_id`, ganze Zahl ab 1 bis 32. Ohne ID alle Worker des aktuellen Pools. | Pool-Generation, effektive Worker, Stichprobenzeit, Zustand und Last je Worker, verarbeitete Aufgaben, mittlere und maximale Dauer in µs, verspätete Aufträge und Priorität. IDs gelten innerhalb der Pool-Generation. `worker_not_found` meldet eine ID außerhalb des aktuellen Pools. |
| `get_dsp_performance` | Keine | Rollendes Callback-Fenster von bis zu 1.000 ms, Stichprobenzahl und erster und letzter Zeitstempel, Last, Mittelwert, Budget, P50, P95, P99 und Maximum in µs. Dazu seit Reset gezählte Gerätefristverletzungen, vom Treiber gemeldete Dropouts sowie Zähler des aktuellen Pools. `null` bezeichnet eine noch fehlende Stichprobe oder einen nicht verfügbaren Treiberzähler. |
| `get_dsp_graph_info` | `offset` ab 0, `limit` 1–32, optional `graph_version`. Für genau einen Knoten `node_id` und `edge_type` mit `audio` oder `prerequisite`. | Version des vorbereiteten Plans, Projekt- und aktive Audio-Revision, Knoten- und Gruppenzahl, Worker-Eignung, Koordinator-Bindung, vorgeordnete Knoten, Bus-Eingänge, die Ressourceneigentümer-ID und `next_offset`. Pro Knoten werden bis zu acht Kanten jeder Art direkt geliefert. Für den Rest sind die Kanten eines Knotens einzeln paginierbar. |
| `get_dsp_diagnostics` | `offset` ab 0, `limit` 1–32, optional `history_version`. | Aktueller Audiofehler, Wechselstatus und Stop-Grund, erfasste Deadline-Verletzungen und native VST3-State-Lock-Konflikte. Die abgetastete Historie führt bis zu 64 Ereignisse. Seite 0 enthält die neuesten. |
| `get_dsp_mode_transition_status` | `operation_id` als Dezimalstring. Ohne ID aktueller Vorgang. | `pending`, `deferred`, `completed`, `failed` oder `superseded`, Grund, `terminal`, angeforderter und derzeit aktiver Modus. Die letzten 32 beobachteten Einstellungen bleiben während der laufenden Sitzung abfragbar. |

Bei einer weiteren Seite können `graph_version` und `history_version` mitgeschickt werden. `stale_graph` beziehungsweise `stale_diagnostics` fordert bei einem veränderten Stand den Neustart der Paginierung an. `graph_unavailable` gilt während des Aufbaus ohne fertigen Plan. `node_not_found` kennzeichnet einen ungültigen Knoten im ausgewählten Plan. Die Graphdaten beschreiben geplante Abhängigkeiten und Einschränkungen. Der tatsächliche Auftragseinsatz steht in den Pool-Zählern.

Zeiten mit dem Suffix `_us` sind Mikrosekunden. Zeitstempel laufen monoton auf dem DAW-Host. Große Zähler, Generationen und Operationen werden als Dezimalstrings übertragen. Die Worker-Auslastung bezieht sich auf die seit der letzten Stichprobe belegte Worker-Zeit. Die pro Worker ausgegebenen Aufgaben und Maxima gelten für dessen gesamte Pool-Laufzeit. Der Leistungs-Reset setzt die Messgeneration und die Baselines der aggregierten Zähler zurück. Die Poolrate kann bei sehr kurzen Stichproben schwanken. Audio-Dropouts hängen vom tatsächlichen Treiberzähler ab.

## Schreiben

Alle Schreibaufrufe übernehmen `request_id`, `bridge_epoch` und `expected_revision` aus dem vorhandenen Bridge-Vertrag. Einstellungsänderungen brauchen zusätzlich `expected_dsp_revision` aus `get_dsp_settings`. Sämtliche Werte einer Anfrage werden vor dem atomaren Schreiben der bestehenden `dsp.json` geprüft. [Berechtigungen](Multicore-DSP-MCP-Berechtigungen.md)

| Werkzeug | Zusätzliche Eingaben | Ergebnis |
| --- | --- | --- |
| `set_dsp_processing_mode` | `scope` gleich `realtime` oder `offline`, `mode` gleich `SERIAL`, `AUTO` oder `MANUAL`. Optional `allow_live_change` bei `realtime`. | Gemeinsames Setting-Ergebnis mit Vorgang und aktivem Zustand. |
| `set_dsp_worker_count` | `scope` und `worker_count` als ganze Zahl ab 1. Obergrenze ist das von `get_cpu_topology` gemeldete Limit für den jeweiligen Einsatz. | Gemeinsames Setting-Ergebnis. Der angegebene Worker-Wert wird beim MANUAL-Modus verwendet. |
| `set_dsp_category_enabled` | `category` gleich `audio_tracks`, `sampler`, `soundfont`, `vsti` oder `vst_fx`, `enabled` als Boolean. | Gemeinsames Setting-Ergebnis. Deaktivierte Kategorien bleiben im seriellen Pfad. |
| `set_dsp_settings` | Mindestens ein Feld aus `realtime_mode`, `offline_mode`, `realtime_workers`, `offline_workers`, `audio_tracks`, `sampler`, `soundfont`, `vsti`, `vst_fx`, `allow_live_change`. Modi, Zahlen und Booleans entsprechen den Einzelwerkzeugen. | Eine gemeinsame validierte und persistierte Änderung. Unveränderte Felder bleiben in der gespeicherten Konfiguration erhalten. |
| `reset_dsp_performance_counters` | Keine weiteren Felder. | `measurement_generation` der neuen Messung. Die Profilkonfiguration, Worker und Projektdaten laufen weiter. Das persistente Diagnoseprotokoll bleibt als Nachweis verfügbar. |

Das gemeinsame Setting-Ergebnis besteht aus `operation_id`, `status`, `transition` und `settings`. `ok: true` bestätigt die Konfigurationsanfrage. Erst `status: completed` bestätigt die aktivierte Echtzeiteinstellung. Eine reine Offline-Einstellung wird für den nächsten Export übernommen. Ein laufender Export rendert mit seiner beim Start übernommenen Konfiguration weiter. Bei ausgeschaltetem Audiogerät oder ausstehender Worker-Freigabe kann `deferred` anstehen. Der Wechsel wird an einer sicheren Callback-Grenze übernommen.

Weitere Fehler neben den Standard-Bridge-Fehlern sind `stale_dsp_revision` bei einer konkurrierenden Änderung, `invalid_worker_count` mit beiden Ressourcenlimits, `invalid_arguments` bei einer leeren Änderung oder einer Live-Option im Offline-Ziel, `dsp_save_failed` bei gescheiterter Persistenz und `operation_not_found` für eine abgelaufene Vorgangs-ID. Nach `outcome_unknown` oder einem Transportabbruch zuerst aktuellen Stand und Vorgang lesen.

## Beispiele

Anfrage zur kombinierten Änderung. Die Revisionswerte, Epoche und Request-ID sind Beispielwerte.

```json
{
  "name": "set_dsp_settings",
  "arguments": {
    "request_id": "dsp-config-17",
    "bridge_epoch": "demo-epoch",
    "expected_revision": "71",
    "expected_dsp_revision": "4",
    "realtime_mode": "MANUAL",
    "realtime_workers": 4,
    "offline_mode": "AUTO",
    "vst_fx": true,
    "allow_live_change": false
  }
}
```

Bei `approval_required` wird diese konkrete Anfrage im DAW-Dialog bestätigt und mit identischen Argumenten wiederholt. Ein ausstehendes Ergebnis lässt sich so lesen.

```json
{"name":"get_dsp_mode_transition_status","arguments":{"operation_id":"5"}}
```

Die Tabelle zeigt das jeweilige Objekt unter `arguments`. Ergänze bei den Schreibwerkzeugen die aktuellen Revisionswerte, die Bridge-Epoche und eine eindeutige Request-ID wie im vollständigen Beispiel.

| Werkzeug | Beispielargumente |
| --- | --- |
| `get_cpu_topology` | `{}` |
| `get_dsp_engine_status` | `{}` |
| `get_dsp_settings` | `{}` |
| `get_dsp_worker_status` | `{"worker_id":2}` |
| `get_dsp_performance` | `{}` |
| `get_dsp_graph_info` | `{"graph_version":"22","node_id":15,"edge_type":"audio","offset":0,"limit":16}` |
| `get_dsp_diagnostics` | `{"offset":0,"limit":10}` |
| `get_dsp_mode_transition_status` | `{"operation_id":"5"}` |
| `set_dsp_processing_mode` | `{"scope":"realtime","mode":"AUTO","allow_live_change":false}` |
| `set_dsp_worker_count` | `{"scope":"offline","worker_count":4}` |
| `set_dsp_category_enabled` | `{"category":"soundfont","enabled":false}` |
| `set_dsp_settings` | `{"realtime_mode":"MANUAL","realtime_workers":4,"offline_mode":"AUTO"}` |
| `reset_dsp_performance_counters` | `{}` gemeinsam mit den drei Standardfeldern. |
