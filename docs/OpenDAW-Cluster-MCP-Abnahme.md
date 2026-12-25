# OpenDAW 1.0.1 – MCP-Cluster-Abnahme

Auf beiden Rechnern wurde der reguläre MCP-Server über die bestehende lokale STDIO-/IPC-Anbindung in einem privaten Nur-Lese-Testprofil gestartet. Der aufgelistete Katalog umfasst **461 eindeutige Werkzeuge**. Ein struktureller Vergleich mit den archivierten Phase-J-Katalogen ergab für alle sechs Phase-K-Builds vollständige Gleichheit der Namen, Beschreibungen, Anmerkungen und Eingabeschemata. Die Diagnose ist über die vorhandenen Funktionen abrufbar. Die 13 Werkzeuge zur lokalen Multicore-DSP bleiben Teil des Katalogs.

| Praktisch per MCP abgefragt | Aussage |
|---|---|
| `get_application_info` | Version, Werkzeugzahl und Modus des lokalen Profils |
| `cluster_list_hosts`, `cluster_get_connections` | Verbindung und Rollen der Gegenseite |
| `get_transport` | Antwort während der Cluster-Wiedergabe |
| `get_dsp_engine_status`, `get_dsp_performance` | Lokale DSP- und Laufzeitwerte des abgefragten Hosts |
| `get_project_info` | Projektstatus des abgefragten Hosts |

Die JSONL-Dateien `mcp-samples.jsonl` enthalten pro Methode Laufzeit und Ergebnis. Die physischen Cluster-Läufe führten die lesenden Abfragen wiederholt bei fortlaufender Audiobearbeitung aus. Der Nachweis der parallelen Rückgabe-DSP nimmt zusätzlich den produktiven Cluster-Status `processing` und den Worker-Block-Trace heran.

Die Langzeitprofile meldeten `read=true` und `edit=false`. In einem separaten Wegwerfprojekt wurde der verweigerte entfernte Schreibversuch erfasst. Nach Besitzerfreigabe über die bestehende GUI und Speichern der benötigten Peer-Aktionsgruppen wurden Besitzeränderungen in beiden Richtungen nachgewiesen. Danach folgte der Widerruf in beiden Profilen. Einrichtung, lokale Moduswechsel und Transportsteuerung in der physischen LAN-QA nutzten die vorhandene lokale Steuerung. Die MCP-Schreib- und Bestätigungsfälle werden in der Regression separat ausgewiesen. Die ChatGPT-Desktop-End-to-End-Abnahme und die vollständige Matrix der Mixer- und Automationsbefehle direkt per MCP bleiben offen.

## Schreibversuche in einer gebundenen Sitzung

Im gesonderten Projekt auf TCP 48773 verweigerten beide lokalen Bridges die erste Spur-Erstellung im Lesemodus. Der anschließende Lauf nutzte den produktiven Modus mit Einzelbestätigung im örtlichen Dialog. Spur-Erstellung, Umbenennung und Lautstärke-Automationspunkte gelangen auf beiden Besitzern. Der Master änderte 7/8, Tempo, Marker und Transport per bestätigtem MCP-Aufruf. Die Gegenstelle spielte beim Tempowechsel und wies den synchronisierten Modellstand aus. Nach Abschluss wurden die Freigaben widerrufen.

Die bestätigte DSP-Einstellungsanforderung meldete im Software-QA-Treiber `dsp_save_failed`. Dieser Treiber setzt in diesem Aufbau keinen persistierenden Gerätekonfigurationsservice. Im regulären GUI-Prüfaufbau werden DSP-Änderung und Persistenz über die vorhandenen `dsp.mcp_tools`-Fälle geprüft. Die tatsächlich eingesetzten DSP-Worker in den LAN-Läufen wurden mit der lokalen DSP-Steuerung konfiguriert und aus der Laufzeitdiagnose nachgewiesen.

In Richtung A wurde die lokale Linux-Bridge im privaten QA-Profil am regulären Einstellungsdialog für Lesen aktiviert. Nach diesem Schritt bestätigte der MCP-Server 461 eindeutige Werkzeuge sowie Lesezugriff ohne Schreibfreigabe. Der Windows-Master lieferte die zeitlich erfassten Transportabfragen im 600-Sekunden-Messfenster. Der Linux-Worker bestätigte laufenden Transport über dieselben lesenden Werkzeuge. Die anfänglichen IPC-Ablehnungen bei deaktivierter Bridge und der erfolgreiche Leselauf liegen getrennt in den Nachweisen.
