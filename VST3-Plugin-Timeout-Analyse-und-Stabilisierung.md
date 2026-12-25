# VST3-Plugin-Timeout-Analyse und Stabilisierung

OpenDAW **1.0.1**, Windows x64, 11. Dezember 2026

## Ausgangsstand und Prüfgrenzen

Der Entwicklungsordner ist ein Dateiexport ohne Git-Metadaten. Der mitgelieferte [Standortbericht](out/qa/BERICHT_CODESTAND_OPENDAW_1.0.1_2026-12-09.md) ordnet die Herkunft dem Commit 512f25cb7aee5e6776b9f847a136a215113764eb zu. Das öffentliche Manifest enthält 7.849 vorhandene Dateien. 147 wichen vor dieser Arbeit auch nach CRLF-Normalisierung ab. Beim finalen Manifest mit 8.211 Einträgen fehlten 371 und 152 vorhandene Einträge wichen ab. Die Manifeste dokumentieren frühere Paketstände. Ein bytegleicher Checkout des genannten Commits lässt sich damit nicht belegen.

SHA-256 der drei untersuchten Dateien vor den Änderungen:

| Datei | SHA-256 |
| --- | --- |
| src/plugins/ScannerMain.cpp | 59d8a768a3ce9bbcb303e095f635e0aa457599c6805c321a3e37df6f25e44626 |
| src/plugins/PluginScanner.cpp | 9f6e85ac9860c27a923267a2928e27dcb55e21912c6c8fe83a9263e85140 |
| src/plugins/Vst3Host.cpp | ba067ee53a2d11761536a086991359276d5debd395654ad334e44d6e828144a7 |

Die lokale Prüfkonfiguration verwendet Visual Studio 2026 Insiders, MSVC 14.52, Ninja, das Preset x64-debug, BUILD_TESTING und GUI-Tests. Der Export enthält außerdem x64-release-Presets und ältere QA-Nachweise. Die Installation mit dem historisch dokumentierten Build 42fab4007a90, die Referenz 1.0.0 DEBUG, die Anbieterinstallation und bestehende Nutzerprojekte wurden für diese Arbeit nicht bearbeitet. Die Testprozesse nutzten eigene Profile, Verzeichnisse und MCP-Pipes im Entwicklungsordner.

## Bereits vorhandene Korrekturen

- Der Scanner konnte Klassenmetadaten vor dem regulären Prozessende sichern. Der übernommene Code akzeptierte einen Discovery-Checkpoint nur bei bestimmten Abbauphasen und verlangte weiterhin ein erfolgreiches Helper-Ende für die vollständige Freigabe. Die frühere Factory-Freigabe vor dem Scanner-Wait und die Freigabe abgeschlossener Offline-Export-Hosts waren vorhanden. [Standortbericht](out/qa/BERICHT_CODESTAND_OPENDAW_1.0.1_2026-12-09.md)
- Die frühere Korrektur mit 32 **Testblöcken** war im tatsächlichen Ausgangsstand nicht enthalten. Die Vorabprüfung rief processBlock einmal mit 32 Samples beziehungsweise zwei Samples für die bestehende FM8-Anpassung auf. Die historische Messreihe ordnete 1, 2, 4 und 8 Blöcken einen Stillstand beim Instanzabbau zu. Bei 16 und 32 Blöcken erreichte sie den Modulausstieg. Dieser Befund war kein Nachweis für erfolgreiches ExitDll.
- Der vorherige Bericht belegt bei vier Native-Instruments-Modulen Wartepositionen im Aufruf von InitDll. Bei Massive X und XL belegt er in Stichproben den Join auf einen Plugin-Thread innerhalb von ExitDll. Bei den erfassten Warteketten wurde kein Zyklus nachgewiesen. Die Signalgeber der unbenannten Warteobjekte und die interne Beendigungsbedingung der Anbieterthreads sind offen. [Windows-Kompatibilitätsbericht](out/qa/vst-compat/TEST_REPORT_1.0.1_VST3_COMPATIBILITY.md)

## Ladekette und Befunde

| Abschnitt | Verhalten und Aussage |
| --- | --- |
| Modulerkennung | Der Scanner traversiert Standard- und explizite Wurzeln, bildet eine Dateisignatur, schreibt vor dem Start einen Wiederherstellungsmarker und startet je Kandidat einen separaten Helper. Der Helper lädt das Modul, ruft auf Windows LoadLibrary und InitDll auf und liest Factory- und Klassenmetadaten. |
| Discovery und Klassenvalidierung | JUCE kann ein Modul für die Erkennung laden und freigeben. Der Scanner versucht danach, die erkannten Klassen einzeln zu instanziieren, prüft die tatsächlichen Busse und das Parameterbudget und gibt jede Instanz frei. Ein späterer Moduleinstieg kann folglich nach einem erfolgreichen Discovery-Checkpoint blockieren. |
| Component und Controller | Die JUCE-Schicht erstellt und initialisiert das Component, verbindet den EditController und die Connection Points und ermittelt Audio- sowie Eventbusse. Die OpenDAW-Vorabprüfung und der eigentliche Host verwenden zudem dieselbe Hauptbus-, State- und Parameteraufbereitung. |
| Start der Verarbeitung | OpenDAW handelt Hauptbusse aus und übergibt State, Parameter, Sample-Rate, maximale Blockgröße und bei Live-Instanzen den Playhead. JUCE übernimmt VST3-Setup, Aktivierung und Start der Verarbeitung. Die Vorabprüfung verarbeitet begrenzt leere Blöcke und prüft auf endliche PCM-Werte. |
| Native Laufzeit | Nach erfolgreicher Vorabprüfung erzeugt der Hauptprozess eine neue Instanz auf seinem JUCE-Message-Thread. Die DSP-Aufrufe bleiben Teil der nativen Audiokette. Ein synchroner Anbietercall kann die GUI oder den Audiopfad weiterhin blockieren. Eine abgelaufene Wartefrist der Graphseite kann diesen Call nicht beenden. |
| Isolierte Laufzeit | Die konfigurierte Zuordnung startet über denselben Helper einen separaten Laufzeitprozess. Dieser bereitet die Instanz vor, verarbeitet einen endlichen Testblock und validiert die IPC-Metadaten. Zwischen GUI und Worker liegen begrenzte Steuer- und Audio-/MIDI-Kanäle. Der Live-Audiopfad wartet nicht auf den Worker. Offline-Verarbeitung darf auf einen erwarteten Ausgabeblock warten. |
| Abbau | Freigabe der DSP-Ressourcen, Stoppen und Deaktivieren, Trennen der Verbindungen, Terminierung von Controller und Component, Freigabe der Referenzen, ExitDll, Entladen des Moduls und Prozessende sind unterschiedliche Schritte. Die letzte Protokollphase ist die letzte Beobachtung. Beispielsweise verortet COMPONENT_TERMINATE_OK den Hänger nach der Rückkehr aus terminate, lässt aber die konkrete folgende Referenzfreigabe offen. |

[Scanner-Helper](src/plugins/ScannerMain.cpp) · [Vorabprüfung](src/plugins/PluginPreflight.h) · [Gemeinsame Instanzaufbereitung](src/plugins/PluginPreparation.h) · [Laufzeithost](src/plugins/Vst3Host.cpp) · [JUCE-VST3-Implementierung](out/vendor/juce/modules/juce_audio_processors_headless/format_types/juce_VST3PluginFormatImpl.h)

## Gezielte Änderungen

| Datei | Änderung |
| --- | --- |
| [ScannerMain.cpp](src/plugins/ScannerMain.cpp) | Die Vorabprüfung führt bei weiterhin begrenzter Laufzeit 32 Testblöcke aus. Sie leert Audio und MIDI vor jedem Block und prüft jeden Ausgabeblock. Discovery und Laufzeit-Audio behalten ihren jeweiligen Ablauf. |
| [PluginScanner.cpp](src/plugins/PluginScanner.cpp) | Kann bei einem Timeout nach bestätigter Windows-Job-Bereinigung einen vorhandenen, validierten Checkpoint für die Metadaten übernehmen. Die Dateisignatur bleibt eine Voraussetzung. Ein Timeout bleibt ein fehlgeschlagener Scan. |
| [ScanProcess.h](src/plugins/ScanProcess.h) | Bestätigt unter Windows die Beendigung des gesamten Job-Objekts, auch wenn der erste Prozess bereits zurückgekehrt ist. Die bisherige Bereinigungsfrist von zwei Sekunden bleibt bestehen. |
| [PluginPreflight.h](src/plugins/PluginPreflight.h) · [Vst3Host.cpp](src/plugins/Vst3Host.cpp) | Cache speichert nur erfolgreiche Vorabprüfungen. Nach einer fehlgeschlagenen Anwendung erhält eine neue Ladeoperation einen frischen Helper. Native Queue- und Call-Timeouts sind unterscheidbar. |
| [LocalVst3Processor.h](src/plugins/LocalVst3Processor.h) · [LocalVst3Worker.h](src/plugins/LocalVst3Worker.h) | Eine Startoperation besitzt genau einen Start-Watchdog und räumt den Helper vor Bestätigung des Fehlers auf. Laufzeitberichte unterscheiden GUI-Heartbeat, Audiofortschritt und Prozessende. Eine State-Abfrage erhält immer eine neue Sequenznummer. Der Elternprozess validiert Parameter anhand des bestehenden Speicherbudgets, des IPC-Indexbereichs und der 2-MiB-XML-Grenze. |
| [PluginLoadProgress.h](src/plugins/PluginLoadProgress.h) · [Vst3Host.cpp](src/plugins/Vst3Host.cpp) | Ein erneuter Link auf dieselbe vorbereitete Instanz kann nach bestätigter Graphveröffentlichung abgeschlossen werden. Ein Pending- oder Fehlerzustand der Graphbereitschaft gilt auch für isolierte Instanzen. |
| [ScanFailureReport.h](src/plugins/ScanFailureReport.h) · [Diagnostics.h](src/model/include/opendaw/model/Diagnostics.h) · [Diagnostics.cpp](src/model/Diagnostics.cpp) · [DiagnosticReports.h](src/ui/include/opendaw/ui/DiagnosticReports.h) | Diagnoseberichte ergänzen die beobachtete Phase und Dauer um Zeitlimit, Ausführungsmodus, Timeout-Art und Bereinigungsstatus. Zusammenfassung und Berichts-ID bleiben über die vorhandenen GUI- und MCP-Fortschrittsdaten erreichbar. Die JSONL- und Export-Validierung behalten ihre vorhandenen Grenzen. |
| [PluginLoadStabilityTests.cpp](tests/PluginLoadStabilityTests.cpp) · [FailureReportTests.h](tests/FailureReportTests.h) · [Tests-CMakeLists.txt](tests/CMakeLists.txt) | Gezielte Tests für den Wiederholungsversuch nach Preflight-Fehler, einen erneuten Moduleinstieg nach einem Discovery-Checkpoint sowie Bereinigung, Audio und Parameterzugriff nach fehlgeschlagenem isoliertem Start. |
| [McpAutomationGuiTests.cpp](tests/McpAutomationGuiTests.cpp) · [MidiControllerIntegrationTests.cpp](tests/MidiControllerIntegrationTests.cpp) | Die MCP-Automations- und MIDI-Learn-Fixtures warten zusätzlich zur Graphveröffentlichung auf die fertige Plugin-Vorbereitung. Erst dann fragen sie die Automationsparameter ab. |

### Nachgewiesene Fehlerbilder im OpenDAW-Code

1. Der In-Memory-Preflight-Cache speicherte Fehlschläge anhand der Plugin-Datei und Slot-Konfiguration. Der nächste passende Ladeversuch bekam den alten Fehler mit der alten Berichtsreferenz. Ein expliziter Rescan oder Retry konnte den Eintrag löschen. Einen abgelaufenen Timer zwischen einzelnen Helper-Aufrufen gibt es nicht. Der Slot-Gate und das Preflight-Gate teilen jedoch bewusst die Frist der *aktuellen* Anfrage.
2. Ein im Scanner gesicherter Discovery-Checkpoint ging für einen Fehler in MODULE_ENTRY_BEGIN verloren, obwohl ein Live-Log und die Checkpoint-Datei den vorherigen Metadatenerfolg belegten. Kontakt 8 und Komplete Kontrol zeigten diesen Ablauf im aktuellen Vergleichslauf.
3. Der Erstlauf von Battery 4 im isolierten Modus belegte mit ISOLATED_PROBE_PROCESS_OK die Rückkehr aus dem Prozessaufruf. Der Worker meldete 4.145 native Parameter. Der Elternprozess wies die Antwort mit seiner separaten Grenze von 4.096 zurück. Das fällt unter Metadatenvalidierung, auch wenn andere Aufrufe desselben Plugins einen echten Moduleinstiegs-Timeout hatten.
4. Eine verzögerte State-Antwort konnte die nächste Capture-Anfrage mit der früheren Sequenz beantworten. Damit konnte gespeicherter Zustand älter sein als die aktuelle Abfrage. Vollständiges musikalisches Restore eines Anbieter-Presets bleibt separat zu messen.
5. Die erste Windows-Testrunde reproduzierte in progress.load einen ausstehenden Ladefortschritt nach einem Relink mit unveränderter Beschreibung. Der Audiograph wurde publiziert und behielt die vorhandene Instanz. Der Fortschritt wartete auf ein Handoff einer Factory, die bei dieser Wiederverwendung nicht aufgerufen wurde.

### Zeitlimits

| Mechanismus | Standard und Reichweite |
| --- | --- |
| Scan und native Vorabprüfung | Je 60 s absolute Frist. Die separate Inaktivitätsprüfung verwendet standardmäßig 20 s ohne beobachtbare native CPU- oder Phasenaktivität. Ein GUI-Heartbeat allein hält sie nicht offen. |
| Native Instanziierung | Standardmäßig 60 s für den auf dem Message-Thread eingeplanten Aufbau. Ein noch nicht gestarteter Callback kann ausfallen, ohne das Plugin aufzurufen. Bei einem bereits aktiven synchronen Call kann der Host nur seine eigene Warteoperation abbrechen. |
| Isolierter Start | Eigenes Startbudget aus der Instanzkonfiguration. Helper-Start, Vorbereitung, IPC-Kommunikation und Bestätigung des Prozessendes besitzen beobachtbare Phasen. Der Wiederholungsversuch nutzt einen neuen Prozess. |
| Isolierter Laufzeit-Watchdog | Je 3 s ohne GUI-Heartbeat beziehungsweise erwarteten DSP-Fortschritt. Beim Stopp kann der Helper regulär aufräumen. Nach 1,5 s folgt die erzwungene Windows-Job-Bereinigung. Die unbestätigte Prozessbeendigung wird ausgewiesen. |
| GUI des Hauptprozesses | Der Diagnose-Heartbeat beobachtet Message-Thread-Stillstand. Er ersetzt keine Laufzeitisolierung nativer Calls. |
| Plugin-State | Isoliert bis 60 ms je Capture. Nur die Antwort zur aktuellen Sequenz kann übernommen werden. Native State-Aufrufe bleiben synchron. Fehlende State-Antworten sind von einem fehlerhaften oder stummen Restore zu unterscheiden. |
| Audio-Export | Eigener abbrechbarer Job und eigener Offline-Host. Der isolierte Offline-Leser begrenzt die Wartezeit je erwarteten Block auf zwei Sekunden. Der Live-Audiopfad wartet an dieser Stelle nicht. |
| MCP | Die Dispatch-Warteschlange hat pro Anfrage eine eigene Frist bis zur Aufnahme und meldet bei verspäteter, schon begonnener Ausführung den unbekannten Ausgang. Dateioperationen haben eigene Status-IDs und 120-s-Fristen. Die Inaktivitätsfrist der MCP-Sitzung ist eine weitere, unabhängige Frist. |

Bei der Untersuchung wurden keine produktiven Zeitbudgets erhöht. Ein stabil signierter Scanfehler kann weiterhin bis zum ausdrücklichen Rescan in der Registry erscheinen. Das ist die vorhandene Scanner-Quarantäne und vom Cache einer Laufzeit-Vorabprüfung verschieden.

## Kompatibilitätsstatus und Freigabegrenze

Die vorhandene Registry trennt metadataValidated und processValidated und enthält Version, Class-ID, Fehlerhistorie sowie Berichts-ID. Die Registry-Schaltflächen und MCP-Zuweisung verlangen weiterhin die bestehende Zulassung. Ein Checkpoint mit passender Signatur liefert Identität und Diagnose, auch wenn späteres Laden scheitert. Er belegt weder volle Initialisierung noch Audio, musikalischen State-Roundtrip oder regulären Modulausstieg.

Ein isolierter Prozess kann nach erfolgreicher Vorbereitung und endlichem Testblock weiterarbeiten. Bei den historischen Massive-Proben lieferte eine im privaten Editor manuell aufgebaute Signalroute messbare PCM-Daten. Ein neuer Worker stellte diese hörbare Route nach State-Restore nicht wieder her. Ein Windows-Prozess lässt sich kontrolliert beenden, während der interne Herstellerabbau weiter offen ist. Diese Ergebnisse reichen für keine pauschale Freigabe der betroffenen Instrumente. [Musikalischer Vorbericht](out/qa/ni-music/TEST_REPORT_1.0.1_NI_VST3_MUSIKALISCHE_ABNAHME.md)

## Neue Scan- und Vorabprüfungen

Jeweils 75 Module aus den auf diesem Rechner vorhandenen Standardwurzeln wurden mit einem Beobachtungsfenster von 12 s je Helper geprüft. Die Zählung enthält identische Namen an verschiedenen Installationsorten als separate Module. Der lesende Abgleich mit der vorhandenen OpenDAW-Plugin-Registry unter Windows ergab keine zusätzlichen Scanwurzeln oder installierten Module außerhalb des Inventars. [Registry-Abgleich](out/qa/timeout-20261211/inventory-registry-check.json) Alle gestarteten Diagnose-Job-Objekte wurden leer bestätigt. Eine Serie ist eine Momentaufnahme. Die getrennte Vorabprüfung verwendete ein 20-s-Fenster und 48 kHz.

| Plugin | Ausgangs-Scanner | Kandidaten-Scanner | Vorabprüfung mit 1 Block | Vorabprüfung mit 32 Blöcken |
| --- | --- | --- | --- | --- |
| Battery 4 | 10,613 s, Exit 0 | Timeout bei MODULE_ENTRY_BEGIN | 4,821 s, Exit 0 | 4,023 s, Exit 0 |
| Komplete Kontrol | Timeout bei MODULE_ENTRY_BEGIN, Checkpoint vorhanden | Timeout nach PLUGIN_METADATA_AVAILABLE, ohne Checkpoint | 7,073 s, Exit 0 | 6,071 s, Exit 0 |
| Kontakt 8 | Timeout bei MODULE_ENTRY_BEGIN, Checkpoint vorhanden | Timeout bei MODULE_ENTRY_BEGIN, Checkpoint vorhanden | 5,773 s, Exit 0 | 9,213 s, Exit 0 |
| Maschine 3 | Timeout nach PLUGIN_METADATA_AVAILABLE, ohne Checkpoint | Timeout nach PLUGIN_METADATA_AVAILABLE, ohne Checkpoint | Kein belastbarer Klassen-Deskriptor | Kein belastbarer Klassen-Deskriptor |
| Massive X | Timeout bei MODULE_EXIT_BEGIN, Checkpoint vorhanden | Timeout bei MODULE_EXIT_BEGIN, Checkpoint vorhanden | Timeout nach COMPONENT_TERMINATE_OK | 9,867 s, Exit 0 |
| Massive XL | Timeout nach HELPER_SHUTDOWN_COMPLETED, Ergebnisdatei vorhanden | Timeout bei MODULE_EXIT_BEGIN, Checkpoint vorhanden | Timeout nach COMPONENT_TERMINATE_OK | 8,762 s, Exit 0 |
| Gesamt | 70 reguläre Ausgänge, 5 Timeouts | 69 reguläre Ausgänge, 6 Timeouts | 3 von 5 regulär, 2 Timeouts | Erste Runde 5 von 5 regulär |

[Ausgangsscan und Klassen-IDs](out/qa/timeout-20261211/baseline/results.json) · [Kandidatenscan](out/qa/timeout-20261211/candidate-scan/results.json) · [Vorabprüfung mit 1 Block](out/qa/timeout-20261211/baseline-preflight/results.json) · [Vorabprüfung mit 32 Blöcken](out/qa/timeout-20261211/candidate-preflight/results.json)

## Wiederholung des Massive-Vergleichs

Zwei weitere Reihen verwendeten je Plugin und Blockzahl denselben Klassen-Deskriptor, dieselben 48 kHz und 20 s je Prozess. In der zweiten Reihe wurde die Reihenfolge der Varianten umgedreht. Alle acht Helper erreichten die Beobachtungsgrenze. Mit einem Block blieb die letzte Phase jeweils COMPONENT_TERMINATE_OK. Mit 32 Blöcken erreichten alle vier Prozesse MODULE_EXIT_BEGIN. Die erste Runde mit zwei regulären Prozessenden ist damit als intermittierender Erfolg einzuordnen. In den Wiederholungen war die spätere Abbauphase reproduzierbar. Reguläres ExitDll war es nicht. [Wiederholvergleich mit PID, Phase und Laufzeit](out/qa/timeout-20261211/preflight-repeat/results.json)

Maschine 3 wurde zusätzlich mit einer 60-s-Beobachtungsgrenze geprüft. Der Helper stand zuletzt in MODULE_ENTRY_BEGIN, nach DLL_LOADED. In diesem Versuch lag weder ein Abschlussdokument noch ein Discovery-Checkpoint vor. [Maschine-3-Nachweis](out/qa/timeout-20261211/maschine-60/results.json)

Eine zusätzliche Windows-Wait-Chain-Stichprobe reproduzierte nach 20 s bei Battery 4, Komplete Kontrol, Kontakt 8 und Maschine 3 MODULE_ENTRY_BEGIN. WCT zeigte bei deren Message-Threads jeweils einen wartenden Thread ohne aufgelösten Besitzer. Massive X und XL standen erneut in MODULE_EXIT_BEGIN. Ihre Message-Threads warteten auf TID 6448 beziehungsweise 16008 im selben Prozess. WCT meldete keinen Wartezyklus. Die sechs Helper-Jobs wurden anschließend leer bestätigt. [Phasen und Prozess-IDs](out/qa/timeout-20261211/wct-scan/results.json) · [Wait Chain Massive X](out/qa/timeout-20261211/wct-scan/005/wait-chain.txt) · [Wait Chain Massive XL](out/qa/timeout-20261211/wct-scan/006/wait-chain.txt)

## MIDI, PCM und State

Die [Kompatibilitätsmatrix](out/qa/timeout-20261211/Kompatibilitaetsmatrix-20261211.csv) enthält Namen, Modulpfade, Klassen-IDs, Versionen, Scanphasen und die Daten der Laufzeitproben. 76 Klassen ließen sich aus 74 Modulen identifizieren. Für jede dieser Klassen wurden vier Proben ausgeführt. Maschine 3 bleibt als 75. Modul ohne verwertbaren Deskriptor sichtbar. Die Matrix verbindet die Scans mit den Laufzeitmessungen des ersten Testbuilds. Battery 4 und die QA-Kontrollen wurden zusätzlich mit dem aktualisierten Parameter-Parser geprüft.

Die Laufzeitprobe lief in einem privaten Prozess mit dem OpenDAW-Host, ohne Editor und mit Stereo-PCM bei 48 kHz. Instrumente erhielten zwei zeitversetzte Note-On/Off-Paare. Effekte erhielten ein standardisiertes Sinussignal. Die zeitgesteuerte Probe enthält je Kanal 49.152 Frames. Bei der Offline-Probe wurde, sofern vorhanden, der zuvor gespeicherte State zur neuen Instanz übertragen. Für jede Probe wurden Peak, RMS, Anzahl nicht-stummer Samples, Health-Flag und tatsächlicher Prozessausgang ausgewertet. Das Audiogerät selbst war in diesem Lauf nicht Teil der Signalkette.

| Modus | Nicht-stumm | Endlich und stumm | Keine PCM | Export-Health bestätigt | Regulärer Host-Ausgang |
| --- | ---: | ---: | ---: | ---: | ---: |
| Nativ, zeitgesteuert | 69 | 2 | 5 | 71 | 70 |
| Nativ, offline | 69 | 3 | 4 | 72 | 72 |
| Isoliert, zeitgesteuert | 69 | 4 | 3 | 55 | 73 |
| Isoliert, offline | 67 | 4 | 5 | 71 | 71 |

Nicht-stumme Audioeffekt-Ausgabe belegt Signalpassage und keinen akustisch korrekten Effekt in jeder Einstellung. Ein normales Ende des isolierten *Elternprozesses* kann eine erzwungene, separat protokollierte Worker-Beendigung einschließen. Der private Windows-Job war nach allen 304 Laufzeitproben leer. Die Echtzeitprobe hatte für einzelne Klassen verlorene Blöcke. Der isolierte Offline-Pfad behielt im Vergleich mehr bestätigte Health-Ergebnisse. [Zusammenfassung](out/qa/timeout-20261211/matrix-summary.json) · [Einzelbelege](out/qa/timeout-20261211/installed-audio/evidence.json)

| Plugin | Aktueller Laufzeitbefund |
| --- | --- |
| Battery 4 | Ein nativer Offline-Lauf lieferte endliche, stumme PCM. Der erste isolierte Live-Versuch schaffte die Audioprobe und scheiterte am bisherigen Metadatenlimit. Im späteren Lauf mit korrigiertem Limit erreichten alle vier Versuche den Moduleinstiegs-Timeout. Die neue Parametergrenze wurde mit einem QA-Instrument geprüft. Hörbare Battery-Wiedergabe bleibt offen. |
| Komplete Kontrol | Native und isolierte Live-/Offline-Proben erreichten vor der Instanzbereitschaft MODULE_ENTRY_BEGIN. |
| Kontakt 8 | Native und isolierte Live-/Offline-Proben erreichten vor der Instanzbereitschaft MODULE_ENTRY_BEGIN. |
| Maschine 3 | Kein verwertbarer Klassen-Deskriptor für den Laufzeittest. |
| Massive X | Native Vorabprüfung blieb beim Instanz- oder Modulabbau stehen. Isoliert lieferten beide Modi endliche, stumme PCM. State mit 34.009 Bytes wurde übergeben, der Worker-Stopp bestätigt. |
| Massive XL | Native Vorabprüfung blieb beim Modulabbau stehen. Isoliert lieferten beide Modi endliche, stumme PCM. State mit 34.091 Bytes wurde übergeben, der Worker-Stopp bestätigt. |
| Massive | Nicht-stumme PCM in allen vier Varianten. Ein nativer Host musste nach erfolgreichem Audio und Capture beim Abbau extern beendet werden. |
| FM8 | Nicht-stumme PCM in allen vier Varianten. Isolierter Live-Lauf meldete 23 verlorene Ausgabeblöcke. Die isolierte Offline-Probe mit erfasstem State war vollständig und nicht-stumm. |
| Stimmwerk | Alle vier Proben lieferten Peak 0,308627, meldeten Health und kehrten regulär zurück. |

[Detailnachweis zur Fokusgruppe](out/qa/timeout-20261211/focus-audio/evidence.json) · [Battery-Wiederholung](out/qa/timeout-20261211/battery-final/evidence.json)

Der abschließende Sine-Kontrolllauf lieferte in allen vier Varianten denselben Peak von 0,08346457, RMS 0,02419996 und 22.108 Nicht-null-Samples. Beide isolierten Läufe meldeten null verlorene Blöcke und bestätigten den Worker-Stopp. Der gespeicherte State mit 214 Bytes ging in beide Offline-Proben ein. QA Gain lieferte endliche Ausgabe mit Peak 0,05 und bestätigtem Cleanup. Ein früherer paralleler Live-Kontrolllauf unter Build-Last hatte verlorene Blöcke. [Kontrollmessungen](out/qa/timeout-20261211/control-audio-final/evidence.json)

## Abnahmeszenarien A–L

MCP-Tests liefen mit eigenem Host-Prozess, eigenem stdio-Server, privaten Profilen und mit den vorhandenen Revision-, Epoch- und Request-ID-Prüfungen. Direkte Audio-Prüfungen verwendeten denselben Hostpfad. Der kontrollierte Fehler war das absichtlich hängende Modul OpenDAWQAHang.

| Fall | Geprüftes Szenario und belegtes Ergebnis |
| --- | --- |
| A | Nach frischem Hoststart QA Sine zugewiesen. Exportiertes PCM bei 48 kHz, Peak 0,08350. |
| B | Slot per MCP entfernt und auf derselben Spur erneut zugewiesen. Der Worker wechselte, das exportierte PCM erreichte Peak 0,08350. |
| C | Zwei QA-Sine-Instanzen mit unterschiedlichen Worker-PIDs. Beide Spuren erhielten MIDI. Mix-Peak 0,16693. |
| D | QA Sine und FM8 gleichzeitig geladen, beide im aktiven Graph geprüft. Mix-Peak 0,25894. |
| E | Privates Projekt gespeichert, im laufenden Host wieder geöffnet sowie alle drei Instanzen und den Mix geprüft. Mix-Peak 0,25894. |
| F | Neues Projekt über MCP erzeugt. QA Sine neu zugewiesen und mit zeitgesteuerter Offline-Verarbeitung exportiert. PCM-Peak 0,08350. |
| G | Nach Plugin-Nutzung einen Scan über MCP ausgelöst. Der Export während des Folgescans erreichte Peak 0,08350. Das zugehörige Scanner-Ereignis SCAN_FINISHED bestätigte das Ende nach 237,454 s. |
| H | Timeout eines absichtlich blockierenden Scan-Helpers protokolliert. Im selben Host anschließend funktionierendes QA Sine geladen und nicht-stumme PCM erzeugt. Separater Regressionstest für Timeout, bestätigte isolierte Bereinigung und erneutes Laden desselben Slots. |
| I | Testhost ohne Windows-Neustart beendet, neuen Prozess gestartet und das Testprojekt geöffnet. Identitäten und drei spielende Instanzen geprüft. Mix-Peak 0,25894. |
| J | Der echte lokale MCP-stdio-Server bearbeitete 111 mitgemessene Aufrufe für Projekt, Instrumente, Export und den Folgescan. Jeder Schreibaufruf trug eine eigene Request-ID und den aktuellen Revisionskontext. Der absichtlich hängende Scan für H startete im Testhost. |
| K | Native und isolierte Hostproben mit 76 Klassen und derselben MIDI- bzw. Audioanregung. Fehlerphasen und PCM werden pro Modus ausgewiesen. |
| L | Zeitgesteuerte Live-Verarbeitung sowie Offline-Rendern im Testhost und WAV-Export aus der Engine. Die aktuellen Prüfungen erfassen keine physische Windows-Audioschleife. |

Der projektspezifische State-Nachweis gilt für die eingesetzten QA-Instrumente und die konkret aufgezeichneten FM8-Dateien. Die erfolgreichen Prozess- und State-Übertragungen bei Massive X und XL bestätigen keine musikalische Wiederherstellung ihrer Factory-Presets. [MCP-Projekt-, Status- und Audio-Nachweise](out/qa/timeout-20261211/mcp-g-complete/result.json)

Der reguläre Scan aus Fall G verwendete die Standardbudgets. Battery 4 erreichte das Inaktivitätslimit im Moduleinstieg, bei insgesamt 25,372 s Helper-Laufzeit. Komplete Kontrol, Kontakt 8 und Maschine 3 erreichten im Moduleinstieg das Gesamtlimit von 60 s. Massive X und XL erreichten das Gesamtlimit im Modulausstieg. Beide blieben mit vollständiger Class-ID als Metadateneinträge sichtbar, mit processValidated gleich 0. [Registry-Nachweis des MCP-Folgescans](out/qa/timeout-20261211/mcp-scan-registry.json)

Eine zusätzliche MCP-Prüfung stoppte einen laufenden isolierten Sine-Slot. Das während des Stopps gespeicherte Projekt enthielt dieselben 214 State-Bytes und dieselbe CRC wie vor dem Stopp. Der manuelle Retry startete einen neuen Worker. Auch das erneute Öffnen des im gestoppten Zustand gespeicherten Projekts lieferte hörbare PCM mit Peak 0,08350. [Speichern, Retry und Wiederöffnen des gestoppten Slots](out/qa/timeout-20261211/mcp-recovery/result.json)

## Build und Regressionstests

Der Debug-Testbuild für Windows x64 wurde aus dem vorgegebenen Quellordner gebaut. BuildInfo weist 1.0.1 aus. Im Export bleibt das Feld developmentBuild leer, weil der Build kein Git-Repository vorfindet. Der Testbuild ist im Build-Verzeichnis lauffähig. Ein Windows-Installationspaket wurde für diese Prüfungen nicht benötigt. [SHA-256 der Testbinärdateien](out/qa/timeout-20261211/final-binaries.sha256)

| Nachtest am aktualisierten Build | Ergebnis |
| --- | --- |
| plugins.load_prepare | Bestanden. Nach Timeout im Prepare-/SetActive-Pfad wurde dieselbe Konfiguration mit einem neuen Helper erfolgreich geladen. |
| plugins.load_invalid | Bestanden. Ungültiges Modul endete mit PLUGIN_CREATE_FAILED. |
| plugins.load_isolated_prepare | Bestanden. Start-Timeout, weiterlaufende GUI-Pulses, bestätigte Prozessbereinigung, erfolgreicher Wiederholungsversuch, Zugriff oberhalb von 4.096 Parametern, Peak 0,0787402 und 22.606 gespeicherte State-Bytes. |
| diagnostics.vst3_discovery_entry | Bestanden. Der Timeout nach einem bereits geschriebenen Discovery-Checkpoint lieferte Klassen-ID und Fehlerphase. Der Registry-Roundtrip behielt den unvollständigen Status. |
| progress.load | Bestanden. Relink derselben Beschreibung lieferte nach Graphveröffentlichung einen abgeschlossenen Ladefortschritt. |
| plugins.scanner_multicore_4 | Bestanden im gezielten Nachlauf. Der erste Gesamtlauf hatte den Test unter paralleler Last als fehlgeschlagen gemeldet. |
| plugins.vst3_integration | Bestanden. Der Test deckt die normalen Projekt-, Audio- und VST3-Integrationspfade ab. |

[Vollständige Nachtest-Messdatei](out/qa/timeout-20261211/final-targeted/results.json) · [Konsolennachweis zu isoliertem Retry und PCM](out/qa/timeout-20261211/final-targeted/plugins.load_isolated_prepare/output.log) · [Build-Protokoll](out/qa/timeout-20261211/final-all-build.log)

Die nativen MCP-Automationsfälle seed, reopen und native bestanden nach der Präzisierung der Bereitschaftsprüfung. Der Wiederöffnungsfall verglich die gerenderte PCM mit dem zuvor gespeicherten Testprojekt. Die Scanner-Nachläufe mit einem Worker und für die Wurzelverwaltung bestanden ebenfalls. Für den Signaturtest bestätigte die Wiederholung im kürzeren privaten Testpfad zwei gleichzeitig aktive Helper. [MCP- und Scanner-Nachläufe](out/qa/timeout-20261211/extra-regression/results.json) · [Signatur-Nachlauf](out/qa/timeout-20261211/sig/output.log)

Der vollständige CTest-Lauf für 1.803 registrierte Fälle dauerte 79 min 3 s. Der ursprüngliche Lauf meldete 1.695 bestandene Fälle, 37 fehlgeschlagene Fälle, sechs Zeitlimits, vier Prozessabstürze und 61 aufgrund fehlgeschlagener Fixtures zunächst nicht ausgeführte Fälle. Er verwendete die in CMake vorgegebenen Serialisierungs- und Desktop-Ressourcenregeln. [CTest-Inventur](out/qa/timeout-20261211/ctest-inventory.json) · [Gesamtlauf](out/qa/timeout-20261211/full-ctest.log) · [JUnit](out/qa/timeout-20261211/full-ctest.xml)

- Die MP3- und Ogg-Fixture-Generatoren scheiterten zunächst am fehlenden FFmpeg. Alle 61 MP3-/Ogg-Fälle und vier zusätzliche Cluster-Codec-Fälle bestanden im Nachlauf mit einer per Anbieter-SHA-256 geprüften, portablen FFmpeg-Kopie. Die vier unabhängigen Metadatenprüfungen bestanden mit derselben FFmpeg-Kopie und Mutagen 1.47.0 im privaten Python-Suchpfad. [MP3 und Ogg](out/qa/timeout-20261211/codecs-retry.log) · [Cluster-Codecs](out/qa/timeout-20261211/cluster-codecs-retry.log) · [Export-Metadaten](out/qa/timeout-20261211/export-metadata-all-retry.log) · [FFmpeg-Downloadseite](https://ffmpeg.org/download.html)
- Die integrierte Standard-SoundFont-Option war in der Ausgangskonfiguration leer. Deshalb gab die Piano-Fixture am SoundFont-Zuweisungspunkt den allgemeinen Busy-Text „Audio job queue is full“ aus. Der Nachlauf verwendete die per SHA-256 geprüfte FluidR3-GM-Datei aus dem Debian-Datenpaket als privaten Testeingang. Sieben Fälle bestanden einschließlich Piano mit drei VST3-Inserts, MCP-Verzeichnis-Stdio und Analyzer-Projekt-Restore. track_fx_native.stdio erreichte nach funktionalen FX-Prüfungen die weiterhin abweichende fest codierte Anzahl aktiver Tools. [SoundFont-Nachläufe](out/qa/timeout-20261211/font-tests/results.json) · [Debian-Paket und SHA-256](https://packages.debian.org/de/sid/all/fluid-soundfont-gm/download)
- Der von mir für den Gesamtlauf gewählte TEMP-Ordner war für die Längenbegrenzung des nativen Windows-Mehrfachauswahldialogs zu lang. Mit einem kürzeren privaten Verzeichnis innerhalb des Quellordners bestand der Test. Auch app.ui_lifetime und diagnostics.gui_block bestanden in diesem Nachlauf. midi_recording.history erreichte erneut das Zeitlimit. [GUI- und TEMP-Nachlauf](out/qa/timeout-20261211/ui-retry.log)
- Weitere Fehler betrafen unter anderem die im Export fehlende Datei scripts/german-ui-spelling.json, eine Stelle in SampleBrowser.cpp, feste MCP-Toolanzahlen und vier Sampler-Prozessabstürze. Der MIDI-Learn-Test mit echtem QA-VST3 bestand nach der Bereitschaftskorrektur. mcp.permissions_gui erreichte im Nachlauf erneut das 90-s-Limit. [MIDI-Learn- und MCP-GUI-Nachlauf](out/qa/timeout-20261211/midi-qa-retry.log)

Nach Zusammenführung des ursprünglichen CTest-Laufs und der gezielten Nachläufe sind **1.782 von 1.803 Fällen bestanden**. Für 21 Fälle bleiben 14 fehlgeschlagene Prüfungen, drei Zeitlimits und vier Prozessabstürze dokumentiert. Alle 61 zunächst durch Fixtures blockierten Fälle wurden in den Nachläufen ausgeführt. Die zusammengeführte Bilanz verwendet pro Test den letzten dokumentierten Lauf. Im ursprünglichen CTest-Protokoll bleiben die ersten Ergebnisse erhalten. [Zusammengeführte CTest-Bilanz mit offenen Fällen](out/qa/timeout-20261211/ctest-summary.json)

Bridge-Warteschlange, Abbruch von Bridge-Jobs, Lebenszyklus, Echtzeitpfad und Worker-Stopp bestanden fünf weitere gezielte Prüfungen. export_metadata.jobs bestand im Gesamtlauf. Editor- und Render-Integrationen, der absichtlich fehlerhafte Helper, das Freigeben und Wiederanlegen eines isolierten Slots, der Cache-Wiederholungsfall und die Projektwiederherstellung über MCP sind durch die verlinkten Einzeltests abgedeckt. [Warteschlangen- und Stopp-Nachweise](out/qa/timeout-20261211/queues/results.json) Bei synchronem Fremdcode im nativen Hauptprozess bleibt die beobachtete GUI-/Audio-Frist eine Diagnosegrenze.

## Reproduktion

In einer x64 Visual Studio Developer Shell aus dem Entwicklungsordner:

~~~powershell
cmake --build out/build/x64-debug --parallel 10
ctest --test-dir out/build/x64-debug -j 12 --output-on-failure
~~~

Das QA-Verzeichnis enthält den unveränderten Baseline-Helper, die Eingabedeskriptoren und die Request-/Ergebnisdateien. Die Python-Runner können aus dem Entwicklungsordner mit einem neuen Ausgabenamen ausgeführt werden. Der Scan-Runner startet die fertige, jeweils angegebene Scanner-EXE. Der Audiolabor-Runner eignet sich auch für Einzelmodule. Die MCP-Projektmatrix verwendet den Testhost OpenDAWBridgeTests und den zur Build-Ausgabe gehörenden lokalen MCP-Server.

[Scan und Checkpoint](out/qa/timeout-20261211/probe.py) · [Massive-Vergleich](out/qa/timeout-20261211/compare.py) · [Audio-Matrix](out/qa/timeout-20261211/matrix.py) · [MCP-Matrix](out/qa/timeout-20261211/mcp_matrix.py)

## Verbleibende Einschränkungen und Freigabe

- Kontakt 8, Komplete Kontrol und Maschine 3 können schon bei der Moduleinführung blockieren. Battery 4 zeigte sowohl reguläre als auch blockierte Starts. Die Korrektur des isolierten Parameterlimits adressiert den zusätzlich gefundenen OpenDAW-Fehler bei der Übernahme der Metadaten.
- Massive X und XL konnten bei effektiv blockierendem Anbieterabbau isoliert sauber vom Elternprozess getrennt werden. Der interne Herstellerabbau sowie das hörbare Laden und Wiederherstellen der Factory-Presets bleiben offen. Der native Pfad kann bei einem weiteren, anders verlaufenden Aufruf nach erfolgreicher Vorabprüfung weiter blockieren.
- Die Prozessisolierung begrenzt den Schaden im zugeordneten Worker und dessen Windows-Job. Eine private Prozessprobe bestätigte, dass ein über CreateProcess gestarteter Kindprozess nach Beendigung des eigentlichen Helpers im Job erkannt und anschließend beendet wurde. Ein über die Windows-Shell gestarteter Testprozess lief trotz leerem Job bis zum Ende seines begrenzten Testprogramms weiter. Außerhalb des Jobs gestartete Prozesse und externe Anbieterdienste liegen außerhalb dieser Bestätigung. [Direkter Kindprozess](out/qa/timeout-20261211/job-tree-direct.log) · [Shell-Stichprobe](out/qa/timeout-20261211/job-tree.log)
- Der Testbuild ist für die weitere Abnahme geeignet. Eine produktive Freigabe der sechs betroffenen Instrumente ist anhand der gemessenen Ausfälle, stillen Preset-Läufe und Einzelfehler beim Modulabbau nicht zu empfehlen.
