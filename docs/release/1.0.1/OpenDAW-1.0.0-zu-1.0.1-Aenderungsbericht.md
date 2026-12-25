# OpenDAW 1.0.0 → 1.0.1 · Technischer Änderungsbericht

Vergleich des veröffentlichten Tags `v1.0.0` (`1cb9755d8b19d554360342df202ada37ba62cd45`) mit `v1.0.1` (`0d866987e57ea9d71d7630059fb0dde38109c9fb`). Die Zuordnung unten beruht auf dem Git-Diff mit ignorierten Zeilenendeänderungen, dem Final-Katalog sowie den Build-, Installations-, Cluster- und Regressionsnachweisen. Der Release-Tag fixiert die Binärprovenienz. Der Dokumentationsstand wird separat auf `main` fortgeschrieben.

| Bereich | Bereits in 1.0.0 | Änderungen in 1.0.1 und Grenzen |
| --- | --- | --- |
| Audio-Engine | Audio-Callback, Spur- und Busgraph, Plugin-Hosting und Export | **Neu und leistungsoptimiert:** lokaler, persistenter Worker-Pool mit einem abhängigkeitsbasierten DSP-Plan für unabhängige Spuren und geeignete Submix-Busse. Stimmen und Inserts desselben Signalpfads bleiben geordnet, Busbeiträge werden in fester Reihenfolge summiert, Plugin-Instanzen sind vor gleichzeitigen Aufrufen geschützt. **Korrigiert:** Fristfehler werden erfasst und begrenzen weitere parallele Verarbeitung. Der Effekt auf die Callback-Last hängt von Routing, Gerät und Puffer ab. |
| Multicore-DSP | Audio-Engine und Offline-Export ohne die neuen lokalen Worker-Modi | **Neu:** SERIAL, AUTO und MANUAL mit einstellbarer Worker-Anzahl sowie getrennten Einstellungen für Wiedergabe und Export. DSP-Dialog, Leistungsmonitor, Status und kontrollierte Moduswechsel. 13 MCP-Werkzeuge für Konfiguration, Status und Messwerte. |
| Transport und MIDI | Wiedergabeposition, Location-Marker, Loop und Transportbefehle | **Neu:** automatischer OUT-Stopp für lineare Wiedergabe, standardmäßig aktiv. **Erweitert und korrigiert:** zentrale Stopplogik räumt gehaltene Noten und Plugin-Töne auf, behandelt Loop- und Positionsgrenzen und gleicht Projektwechsel ab. Einzelne VST3-Controller-Meldungen wurden weiterhin beobachtet. |
| Cluster | Windows-/Linux-Master und -Worker, Cluster-Spuren, MIDI-/Clip-Synchronisation, Piano Roll, SoundFont-Zuweisung, Live-Audio, Renderjobs, Routing und Projektablage waren angelegt. | **Erweitert und korrigiert:** Verarbeitung und Abgleich zwischen Master und Worker, DSP-Zuweisung, Wiederverbindung und Wiederherstellung sowie Freigabeabläufe. Mixer-, Submix- und Live-Reconnect-Fälle bleiben in der Regression sichtbar. Die Anwenderabnahme auf physischem Windows-Master und Ubuntu-Worker bestätigt den gesamten Workflow mit 20/20 PASS. Im Master vor dem WAV-Export aktuelle Cluster-Render abwarten. Der bidirektionale VM-Lauf bleibt blockiert. |
| VST3 | Scanprozess, VST3-Hosting, Plugin-Zustand und Export | **Neu:** optional isolierter lokaler VST3-Prozess für geeignete Slots. **Erweitert und korrigiert:** Scanner-Timeout-Phasen, kontrollierte Wiederholung nach Fehlern, Factory-Freigabe vor dem Warten auf Prozessende, Zustandswiederherstellung, Plugin-Lebenszyklus und Aufräumen. Plattformübergreifende Zuordnung verwendet Versionsidentität und lokal aufgelöste Plugin-Pfade beim Offline-Export. Kompatible Klassen müssen auf dem Ziel installiert sein. |
| Sampler und SoundFonts | Nativer Sampler, Zonen und Presets sowie SoundFont-Editor mit Import, Export und Instrumentenzuweisung | **Neu:** SQLite-basierter Sampleindex und Browser mit Hintergrundscan, paginierter Suche und gezielter Analyse. **Erweitert:** MCP-Zuweisung des Samplers, Einzel- und Mehrfachimport sowie Zonen-, Preset- und Choke-Steuerung. Der SoundFont-Editor erhält atomaren Mehrfachimport, fortlaufende Drum-Zuordnung und MIDI-Vorschau. |
| MCP und OpenCode | STDIO, HTTP, HTTPS, OpenCode-Anbindung, Zugriffsdialog mit Ping, Sitzungszeitlimits, persistente Client-/Hostfreigaben und Cluster-Werkzeuge | **Erweitert:** 461 registrierte Werkzeuge einschließlich 13 DSP-Werkzeugen und vier aus Kompatibilitätsgründen sichtbarer Einträge mit `not_supported`. Neue Sampler-, Such- und DSP-Werkzeuge sowie Ergänzungen für SoundFont, Projekt und Transport. Die Lade- und Freigabeabläufe halten die GUI reaktionsfähig. Die OpenCode-CLI-Verbindung wurde auf beiden Plattformen geprüft. Vollständige Desktop-Ende-zu-Ende-Abnahme steht aus. |
| Projekte | Projektformat 33, gespeicherte Plugin-Zustände und Host-/Hash-Identitäten für SoundFonts | **Erweitert:** Format 34 brachte Choke-Gruppen, Format 35 ergänzt VST3-Versionsidentitäten. 1.0.1 liest Formate 1–35. Format-35-Transfer mit 48 Plugin-Identitäten und Zuständen sowie Automationsdaten geprüft. Sichere Wechsel sauberer lokaler Projekte, Speichern einer Projektkopie und getrennte Ergebnisse für Erfolg, Fehler und Abbruch. Alte Programme können neu gespeicherte Formate außerhalb ihres Lesebereichs ablehnen. |
| Installation | Windows-Installer und Ubuntu-DEB, Startskripte | **Neu und erweitert:** getrennt angebotene Voll-, Update- und Portable-Downloads für beide Plattformen. Windows verwendet NSIS und schützt das Ersetzen von Dateien mit einer transaktionalen Sicherung. Ubuntu verwendet für Installation und Update dasselbe DEB (1.0.1-1). Kontrolliertes Prozessende sowie Updates von 1.0.0, älteren 1.0.1-Builds und RC1 mit Rückwegen geprüft. Beide NSIS-Dateien und die DEBs sind unsigniert. |
| Dokumentation | Deutsche und englische Kapitel, darunter Keyboard und DJ auf dem 1.0.0-Zweig | **Erweitert:** zweisprachige Offline-HTML-Hilfe und Markdown, je ein Handbuch, Schnellstart und MCP-Referenz als PDF, technischer Katalog mit 461 Werkzeugen. DSP, Installationsvarianten und Testgrenzen sind dokumentiert. |

## Quellbelege

- Audio und DSP · `src/engine/AudioEngine.cpp`, `DspScheduler.cpp`, `DspDispatch.cpp`, `DspWorkerPool.cpp`, `src/ui/DspSettings.cpp`, `DspMonitor.cpp`, `src/bridge/DspTools.cpp`.
- Transport, Projekt und Cluster · `src/bridge/Bridge.cpp`, `ProjectLifecycle.cpp`, `ClusterMasterSync.cpp`, `ClusterWorker.cpp`, `ClusterTransport.cpp`, `src/control/include/opendaw/control/ProjectFile.h`, `src/control/AudioExportService.cpp`.
- VST3 · `src/plugins/PluginScanner.cpp`, `ScannerMain.cpp`, `Vst3Host.cpp`, `LocalVst3Worker.h`, `src/control/PluginService.cpp`, `src/engine/PluginGraph.cpp`.
- Sampler, SoundFonts und MCP · `src/engine/SampleCatalog.cpp`, `SamplerSynth.cpp`, `src/bridge/SampleTools.cpp`, `SamplerTools.cpp`, `McpPermissions.h`, `McpHttpServer.cpp`, `src/control/SoundFontEditor.cpp`.
- Installation und Hilfe · `scripts/OpenDAW.nsi`, `OpenDAWUpdate.nsi`, `update-linux.sh`, `update-windows.ps1`, `docs/manual`.

## Technische Abnahme

| Prüfung | Ergebnis |
| --- | --- |
| Builds | 6/6 · Windows MSVC, Ubuntu GCC und Ubuntu Clang, jeweils Debug und Release |
| Windows MSVC Release | 1.831/1.839 bestätigt, 8 offene Altfälle |
| Windows MSVC Debug | 1.833/1.839 bestätigt, 6 offene Altfälle |
| Ubuntu GCC Release | 1.690/1.696 bestätigt, 2 Altfälle und 4 durch das LAN blockierte Fälle |
| Ubuntu GCC Debug, Clang Debug und Clang Release | Je 31/31 gezielte Fälle nach Wiederholung |
| Installation und Rollback | Windows-Sandbox und Ubuntu mit getrennten dpkg-Wurzeln, einschließlich der drei Update-Ausgangsstände |

Auf Windows QA (Windows 11 x64, Realtek, Windows Audio Exclusive, 48 kHz, 2.048 Frames, MANUAL 4) zeigte der etwa 65 Sekunden lange native 64-Submix-Insert-Lauf fünf Callback- und zwei Worker-Fristverletzungen sowie 1.024 verworfene Frames. Der isolierte Lauf meldete keine Fristverletzung. IPC-Latenz und unterschiedliche Arbeitsmengen nach dem Schutzereignis begrenzen den Vergleich. Für die native Lastkonfiguration gilt keine Echtzeitfreigabe. Die QA-VM hatte kein ALSA-Gerät. Ergebnisse für Treiber, DPI und Drittanbieter-Plugins gelten für die geprüfte Umgebung.

Native Instruments ist im lokalen QA-Bestand mit einzelnen Plugin- und Projektfällen belegt. Im vollständigen OUT-Lauf protokollierten Raum, Replika, Driver und Choral zusätzliche nicht zugeordnete MIDI-Controller-Ereignisse. Kompatibilität bleibt plugin-, versions- und plattformabhängig.


[Vergleich der Tags](https://github.com/alge2402/OpenDAW/compare/v1.0.0...v1.0.1) · [Release 1.0.0](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.0)
