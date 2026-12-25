# OpenDAW 1.0.1 · Phase B

Ein sauberer lokaler Songwechsel über `new_project`, `song_new` oder `close_project` verwendet dieselbe Bearbeitungsberechtigung wie Transport- und Spurbedienung. Die Entscheidung fällt auf dem Message-Thread für den tatsächlich geöffneten Song. Revision und Bridge-Epoch bleiben Bestandteil der Prüfung. Die Bridge prüft unmittelbar vor dem Ersatz erneut auf ungespeicherte Daten, aktive Aufnahmen, Exporte, Importe und Dateioperationen. Dirty-Wechsel behalten die bestehende destruktive Sitzungsprüfung. Ein Cluster-Wechsel verwendet weiterhin das koordinierte Verfahren.

Die Audio-Engine stoppt die lineare Wiedergabe am ersten Sample an oder nach dem gesetzten OUT und hält die Position exakt auf dem Marker. Bei einem Start an oder nach OUT hält der Transport ebenfalls dort. Ohne gesetzten OUT läuft der lineare Transport über das berechnete Inhaltsende hinaus. Loop-Wrap, Aufnahme, unabhängige Performance-Wiedergabe und der getrennte Offline-Renderbereich behalten ihre individuellen Grenzen. Offline-Exporte können ihren Effekt-Ausklang über OUT rendern. Beim Transportstopp werden aktive Stimmen zurückgesetzt, Sustain gelöst und der Plugin-Playhead erhält den gestoppten Zustand. Der Cluster-Master bestätigt den in der Audio-Engine eingetretenen Stopp über die vorhandene Transport-Synchronisierung.

Die standardmäßig aktive Einstellung befindet sich unter **Optionen → Wiedergabe am OUT-Marker automatisch stoppen**. Sie wird gemeinsam mit den lokalen Metronom-Einstellungen gespeichert. Das alte Einstellungsformat bleibt lesbar. Songformat und Cluster-Protokollnummer bleiben unverändert.

## MCP

Bestehende Eingabeschemas bleiben gültig. `get_transport` liefert zusätzlich `in_tick`, `out_tick`, `out_marker_set`, `loop_enabled`, `recording`, `auto_stop_at_out`, `auto_stop_preference` und `last_stop_reason`. Der Stoppgrund lautet `none`, `requested`, `out_marker`, `timeline_limit` oder `engine_fault`.

Die vier neuen Werkzeuge verwenden die bestehenden MCP-Schreibwachen. `request_id`, `expected_revision` und `bridge_epoch` sind bei Schreibwerkzeugen erforderlich. Alle Eingabeobjekte lehnen zusätzliche Felder ab.

| Werkzeug | Eingabe neben den Schreibwachen | Ergebnis |
|---|---|---|
| `set_auto_stop_at_out` | `enabled` als Pflichtwert vom Typ Boolean | Speichert die Einstellung auf dem lokalen Host. |
| `close_project` | Keine | Wechselt zu einem leeren lokalen Projekt oder startet die koordinierte Cluster-Schließung. |
| `save_project_copy` | `path` als Pflichtwert vom Typ String, höchstens 4096 Zeichen | Schreibt eine neue Datei und liefert eine `operation_id`. Der geöffnete Song behält Pfad und Änderungsstatus. |
| `get_project_path` | Keine | Liefert den freigegebenen Pfad oder `null` für einen namenlosen Song. |

`get_operation` liefert nach Abschluss weiterhin `status: completed` und das ursprüngliche `result`, ergänzt um `outcome: succeeded | failed | cancelled`.

## Prüfung

| Prüfung | Status |
|---|---|
| Windows x64 Release, erster Build der Projekt-/Transportänderungen | PASS |
| Windows, Regressionssuite zum finalen Stand der Phase | PASS |
| Linux x86_64 Release und 35 ausgewählte Tests zum Stand der Phase | PASS |
| Reale Windows-/Linux-Cluster-Audioabnahme | NOT TESTED |
| Vollinstallation und Update | NOT TESTED |
| Performance- und Speicher-Messreihe | NOT TESTED |

Erweiterte Projektvalidierung, Listen fehlender Ressourcen und die gleichzeitige Sicherung einer Cluster-Projektkopie sind noch offen.
