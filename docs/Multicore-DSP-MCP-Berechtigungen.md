# OpenDAW 1.0.1 – MCP-Berechtigungen für Multicore-DSP

Die acht lesenden Werkzeuge verwenden den vorhandenen Lesezugriff der aktivierten AI Bridge. Eine Read-only-STDIO- oder HTTP-Sitzung kann die CPU-, DSP- und Graphdaten abfragen. Die Graphansicht enthält Knoten und Kanten ohne Pfade, Plugin-State oder Audiodaten. Die beiden Diagnoseansichten liefern begrenzte Informationen über den lokalen Host. [API](Multicore-DSP-MCP-API.md)

Die fünf schreibenden Werkzeuge ändern globale DSP-Einstellungen oder Diagnosezähler des Hosts. Sie benötigen eine identifizierte, schreibfähige MCP-Sitzung und **Bestätigung der konkreten Anfrage im vorhandenen DAW-Dialog**. Projekt-, Mixer- und Instrumentrechte alleine geben diese Host-Änderungen nicht frei. Auch eine gespeicherte schreibfähige Identität verwendet die Einzelbestätigung. Sitzungen mit Read-only-Transport, Read-only-Profil oder Lesemodus der DAW erhalten eine Ablehnung.

1. Der Client liest `get_application_info` für die Bridge-Epoche sowie bei Einstellungen `get_dsp_settings` für die DSP-Einstellungsrevision.
2. Er sendet die gewünschte Änderung mit `request_id`, `bridge_epoch`, `expected_revision` und gegebenenfalls `expected_dsp_revision`.
3. Die Bridge antwortet mit `approval_required`. Der Benutzer sieht die konkrete Anfrage unter **Optionen → KI / MCP**.
4. Nach der Zustimmung wiederholt der Client binnen 60 Sekunden dieselbe Anfrage. Die Bridge prüft die Sitzung, die Identität des Auftrags, die Epoche und die Revisionen erneut.
5. Bei einer anstehenden Echtzeit-Änderung folgt der Client der `operation_id` bis zu einem terminalen Status.

Ablehnung, Widerruf, Read-only und konkurrierende Einstellungen haben die üblichen unterschiedlichen Fehlercodes. Bereits verarbeitete IDs sind gegen doppeltes Ausführen abgesichert. Rechtewechsel und alte Projekt- oder DSP-Revisionen erzwingen ein erneutes Lesen vor einem neuen Auftrag. Projekt-Batches übernehmen keine globalen DSP-Schreibaktionen. Authentifizierte Remote-Clients nutzen denselben Endpoint-Vertrag wie lokale Clients. Der Cluster-Gateway delegiert keine DSP-Schreibaktionen an Worker-Hosts. [Bridge-Berechtigungen](../src/bridge/McpPermissions.h) · [Cluster-Gateway](../src/bridge/Hotfix2Tools.cpp)

Die Tests nutzen private Profile und temporär gebundene Testports. Listener, produktive Profile, projektbezogene Rechte und bestehende Zugangsdaten sind getrennt von den Prüfaufbauten.
