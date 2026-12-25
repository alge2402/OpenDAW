# Multicore-DSP über MCP

Die acht lesenden Werkzeuge melden Host- und DSP-Messwerte. Die fünf schreibenden Werkzeuge verwenden die OpenDAW-Berechtigungsverwaltung. Eine Schreibanfrage enthält `request_id`, `bridge_epoch` und `expected_revision`. Für Änderungen der DSP-Einstellungen wird zusätzlich `expected_dsp_revision` aus `get_dsp_settings` übergeben.

| Zugriff | Werkzeuge |
| --- | --- |
| Lesen | `get_cpu_topology`, `get_dsp_engine_status`, `get_dsp_settings`, `get_dsp_worker_status`, `get_dsp_performance`, `get_dsp_graph_info`, `get_dsp_diagnostics`, `get_dsp_mode_transition_status` |
| Schreiben | `set_dsp_processing_mode`, `set_dsp_worker_count`, `set_dsp_category_enabled`, `set_dsp_settings`, `reset_dsp_performance_counters` |

Verwende `tools/list` mit `nextCursor` oder öffne den [vollständigen Katalog mit Eingabe- und Ausgabeschemas](tools.json). Die Statusfelder unterscheiden Werte großer Zähler als Dezimalstrings und Zeitwerte in Mikrosekunden. Prüfe bei einem Moduswechsel den tatsächlichen Aktivierungsstatus mit `get_dsp_mode_transition_status`.

## Multicore DSP over MCP

The eight read tools report host and DSP measurements. The five write tools require OpenDAW authorization. Write requests carry `request_id`, `bridge_epoch`, and `expected_revision`. DSP settings changes also use `expected_dsp_revision` from `get_dsp_settings`.

Use `tools/list` with `nextCursor` or consult the [full catalog, including input and output schemas](tools.json). Large counters appear as decimal strings and timings use microseconds. Check the activation status after a change with `get_dsp_mode_transition_status`.
