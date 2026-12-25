# OpenDAW 1.0.1 · Belastungstests auf Windows QA

Phase H verwendet 36 eigenständige QA-Projekte mit Audio-Clips, Native-Instruments- und VSTi-Synth-Plugins, nativen Samplern oder SoundFont-Spuren. Das Projektmodell erlaubt bis zu 256 Spuren einschließlich Submix-Bussen, bis zu 16 native Sampler-Spuren, bis zu 16 SoundFont-Spuren und bis zu 64 VST3-Slots einschließlich Inserts. Der Katalog enthält 31 geprüfte Scanner-Einträge für zehn VSTi-Synths, 18 VSTi-FX und drei Instrumente von Native Instruments. [QA-Projekte](../out/qa/dsp-h/projects) · [Testprofile](../out/qa/dsp-h/projects/projects.json) · [Plugin-Katalog](../out/qa/dsp-h/projects/catalogue.json)

| Profil | Angelegte Spuranzahlen | Signalquelle und Verarbeitung |
|---|---|---|
| A | 8, 16, 32, 64, 128, 256 | Zeitlich überlappende Audio-Clips, gemeinsam genutzter WAV-Cache |
| B | 8, 16 | Native Sampler mit eigenen MIDI-Sequenzen |
| C | 8, 16 | Native SoundFont-Spuren mit 580.195.370 Byte großer GM-Bank |
| D | 8, 16, 32, 64 | Zehn VSTi-Synth-Instrumente und wiederholte Instanzen |
| E | 8, 16, 32, 64 | VSTi-Synth, Battery 4, Kontakt 8 und Massive |
| F | 8, 16, 32, 64, 128, 256 | Audio, native Sampler, SoundFont und gemischte VST3-Instrumente |
| G | 8, 16, 32, 64, 128, 256 | Vier Busse, alle 18 VSTi-FX-Inserts und Lautstärkeautomation |
| H | 8, 16, 32, 64, 128, 256 | Gemischte native Verarbeitung und Isolation ausgewählter VST3-Klassen |

Die Presetauswahl baut auf den 990 abgenommenen Presets und Kits der Phase G.1 auf. Für jedes der zehn eigenen Instrumente verwendet der Projektgenerator ein belegtes Factory-Preset und dessen Testnoten. Die kommerziellen drei Instrumente nutzen dokumentierte Projekt-States mit gemessenem Signal. Der Pegel am Geräteausgang der QA-Anwendung wird je Callback erfasst. [G.1-Presetabnahme](Multicore-DSP-VSTi-Synth-Presetabnahme.csv) · [Projektgenerator](../out/qa/dsp-h/PhaseHProjects.h)

In G-32 bestätigte der separate QA-Link in Debug und Release native `processBlock()`-Aufrufe für alle 28 eigenen Klassen und alle 30 belegten Instanzen. Pro Instanz waren mindestens 16.465 Aufrufe in Debug und 16.125 in Release erfasst. Beide Läufe lieferten messbares Signal. [Nachweis pro Klasse und Slot](../out/qa/dsp-h/plugin-processing-coverage.json)

## Gerät und Prozessor

Windows QA X Series hat einen Intel Core Ultra 9 185H mit 16 physischen Kernen, 22 logischen Prozessoren in einer Gruppe und 102.575.325.184 Byte RAM. Der Prozess darf alle 22 logischen Prozessoren nutzen. Windows meldet sechs SMT-Paare mit Performance-Klasse 1 und zehn Einzelkerne mit Performance-Klasse 0. OpenDAW begrenzt die Worker-Auswahl auf 20 für Echtzeit und 21 für Offline. Windows 11 Pro Build 26300 lief im ausgeglichenen Energieprofil. Der Ausgang war `Lautsprecher (Realtek(R) Audio)`, Realtek High Definition Audio 6.0.9661.1. [Hostinventar](../out/qa/dsp-h/system.json) · [Topologie](../out/qa/dsp-h/device-inventory/topology.json)

Von 112 angefragten Kombinationen geöffnet und exakt bestätigt waren 44. Die Pufferangaben beziehen sich auf die im QA-Host gemeldete Gerätekonfiguration. Die praktische DSP-Matrix verwendet nur exakt bestätigte Kombinationen und erfasst zusätzlich den tatsächlichen Callback.

| Backend | 44.100 Hz | 48.000 Hz | 88.200 Hz | 96.000 Hz |
|---|---|---|---|---|
| Shared-WASAPI | – | 480 | – | – |
| Low-Latency-WASAPI | – | 480 | – | – |
| Exclusive-WASAPI | 256, 480, 512, 1024, 2048 | 256, 480, 512, 1024, 2048 | – | 480, 512, 1024, 2048 |
| DirectSound | 64, 128, 256, 480, 512, 1024, 2048 | 64, 128, 256, 480, 512, 1024, 2048 | 64, 128, 256, 480, 512, 1024, 2048 | 64, 128, 256, 480, 512, 1024, 2048 |

DirectSound meldete bei 64 Frames je nach Rate 1.054–1.453 Treiber-XRuns während des Inventarlaufs. Bei 128 Frames meldete es 1.103 XRuns für 88,2 kHz und 1.106 bei 96 kHz. WASAPI liefert im verwendeten Treiberpfad keinen XRun-Zähler. Jede entsprechende CSV-Zeile verwendet `nicht gemeldet`. Callback-Budgetüberschreitungen und Worker-Fristverletzungen sind eigene Messgrößen. [Geräteinventar mit allen 112 Kombinationen](../out/qa/dsp-h/device-inventory/device.json)

In den praktischen Tests mit DirectSound bei 48 kHz lief A-8 bei 64 Frames in allen acht Versuchen zu schnell. Der OUT-Punkt lag bei 16 Songsekunden und wurde nach etwa vier Sekunden Messzeit beobachtet. Der Treiber meldete 1.531–1.711 XRuns je Lauf. Bei 128 Frames lieferte der Gerätetrace 76.650–77.241 Callback-Frames pro Sekunde, und die Songposition lief rund 1,6-mal so schnell wie die Messuhr. Die 128-Frame-Fälle meldeten je nach Lauf null bis zwei XRuns. Beide Puffer gelten für diese Kombination aus Gerät und Backend als nicht echtzeitstabil. Die übrigen praktisch gemessenen Puffer lagen beim Callback-Takt nahe ihrer jeweiligen Sollrate. [Debug-Rohdaten](../out/qa/dsp-h/runs/debug/A-8) · [Release-Rohdaten](../out/qa/dsp-h/runs/release/A-8)

Die praktische Matrix umfasst 44 Durchläufe je Build. Drei Debug-Läufe mit C-16 fielen nach einem vorherigen Schutzstopp in den seriellen Pfad und wurden mit frischer Worker-Konfiguration wiederholt. Zwei der drei Wiederholungen blieben im Budget. MANUAL 8 bei 96 kHz und 512 Frames meldete weiterhin eine Callback-Budgetüberschreitung. [Gezielte Wiederholungen](../out/qa/dsp-h/device-fallback-retests.json)

## Messmethode und Daten

Die Echtzeitmatrix enthält Gerät, Puffer, Modus, aktive Worker, CPU- und RAM-Werte und die Perzentile aus den vollständig geschriebenen Gerätetraces. Die beste kurze Wiederholung dient nicht als Langzeitnachweis. Ein Callback-Budget beträgt beispielsweise 10 ms bei 48 kHz und 480 Frames. Ein Prozentwert zur Systemlast stammt aus den Systemzeiten. Die Last des OpenDAW-Prozesses wird in ausgelasteten logischen Kernen ausgedrückt. Die Hintergrundlast ist die systemweite Last abzüglich der Hostlast und enthält bei isolierten VST3-Tests auch Helferprozesse. Prozessbaum und Ressourcen stehen zusätzlich in den JSON-Samples.

Die Echtzeitspalte `worker_pool` gibt die beobachtete Poolgröße an. `worker_aktiv` zählt Worker, deren Aufgabenzähler im Messintervall gestiegen ist. Offline meldet die Exportdiagnose die effektive Poolgröße. Die Spalten zu Takt und ACPI-Zonen referenzieren einen zeitnahen Windows-Hardware-Samplepunkt. Leere Felder kennzeichnen fehlende Messwerte.

| Ergebnis in der CSV | Bedeutung |
|---|---|
| `COMPLETED` | Messzeit oder OUT erreicht, messbares Signal, keine erfasste Budget- oder Worker-Verletzung |
| `CALLBACK_OVERRUN` | Durchlauf abgeschlossen, Callback-Zeitbudget mindestens einmal überschritten |
| `DRIVER_XRUN` | Treiber hat im betrachteten Durchlauf XRuns gemeldet |
| `DEVICE_PACING` | Die im mindestens drei Sekunden langen Gerätetrace gelieferte Framerate weicht um mehr als fünf Prozent von der geöffneten Samplerate ab |
| `OVERLOAD` | Worker-Fristverletzung oder Schutzstopp der Engine beobachtet |
| `FALLBACK_AFTER_OVERLOAD` | Nach einem früheren Schutzstopp wurde weitergespielt, während der angeforderte Worker-Pfad gesperrt blieb |
| `TRACE_INCOMPLETE` | Telemetrieverlust oder unvollständiger Callback-Trace |
| `HARNESS_OR_CASE_FAILURE` | Prüfablauf konnte kein vollständiges Messergebnis schreiben |

[Benchmarkmatrix](Multicore-DSP-Benchmarkmatrix.csv) · [Echtzeit- und Offline-Rohdaten](../out/qa/dsp-h/runs) · [Zeitprotokoll der Hostlast](../out/qa/dsp-h/host-activity.log)

Nach einem frühen Schutzstopp kann die zeitlich nachlaufende Diagnosesicht eine Worker-Fristverletzung erfassen, die im ersten Performance-Snapshot noch fehlt. Die CSV berücksichtigt beide Zähler derselben Messgeneration. Die früh beobachteten Stopps gehen damit auch dann in die Bilanz ein, wenn der Graph vor dem ersten hörbaren Block gesperrt wurde. Der Modusvergleich verwendet erfolgreich abgeschlossene Wiederholungen mit der tatsächlich beobachteten Worker-Verarbeitung.

Für jedes der acht Worker-Vergleichsprojekte liegen in beiden Builds je Modus mindestens zwei auswertbare Versuche vor. Die 18 Wiederholungen in frischen QA-Sitzungen ergaben 15 Fälle mit Worker-Fristverletzung oder Schutzstopp und drei abgeschlossene Durchläufe mit Callback-Budgetüberschreitungen. Die Wiederholungen begannen nach dem F-32-Dauerlauf. [Einzelbelege der frischen Sitzungen](../out/qa/dsp-h/worker-fallback-retests.json)

## Ducking und synthetische Überlast

Die deterministische Ducking-Probe lieferte pro Fall 261.818 ausgerichtete Stereo-Frames. In der Stereo-Signalkette sind der Bass-Bus mit Insert und die Master-Effekte aktiv. Der Bass-Bus lag beispielsweise bei 0,01111 RMS vor und 0,005410 RMS nach dem Insert. Debug und Release lieferten dafür in SERIAL und AUTO sowie mit nativem und isoliertem QA-Instrument bitidentisches Master-PCM. Der eigene Mono-Kontrollpfad lieferte in denselben acht Kombinationen ebenfalls bitidentisches PCM. Alle 16 Ergebnisse enthielten messbares Signal und null nicht endliche Samples. [Signalstufen für Stereo](../out/qa/dsp-h/ducking/debug/stereo-native-auto/stages.tsv) · [Ergebnisse und PCM-Prüfsummen](../out/qa/dsp-h/ducking/results.json)

Die fünf gezielten CTest-Fälle `dsp_worker.overload`, `dsp_worker.deferred`, `dsp_worker.late_engine`, `dsp_worker.live_recovery` und `plugins.load_release` bestanden in Debug und Release je dreimal. Die synthetische Überlast prüft die Sicherheitsmechanismen für ausstehende Worker-Aufgaben, verworfene Ausgaben, den Stopp und die Wiederaufnahme. Die frühere JUCE-Assertion trat in diesen Läufen nicht auf. [Debug-Wiederholungen](../out/qa/dsp-h/overload-debug/console.log) · [Release-Wiederholungen](../out/qa/dsp-h/overload-release/console.log)

## Transport, Plugin-State und MCP

Debug und Release absolvierten auf D-8 je 120 Start-Stopp-Zyklen. Die Endpunkte aller Zyklen meldeten null aktive Noten, null ausstehende Live-MIDI-Ereignisse und Ausgangspegel null. Die Stichproben der Plugin-Instanz-ID blieben im jeweiligen Lauf gleich. Ein anschließender Durchlauf ohne Loop hielt bei OUT an. Je Konfiguration wurden fünf Speichern-Schließen-Wiederöffnen-Zyklen sowie fünf Instrumentzyklen mit Factory-Preset, Editor, MIDI-Wiedergabe, State-Speicherung und expliziter Spurlöschung durchgeführt. Der abgefragte native Plugin-State entsprach in allen zehn Instrumentzyklen dem Projekt-State. [Debug Transport](../out/qa/dsp-h/runs/debug/D-8/transport-stress-retry2) · [Release Transport](../out/qa/dsp-h/runs/release/D-8/transport-stress) · [Debug Lebenszyklus](../out/qa/dsp-h/runs/debug/D-8/transport-stress-retry4) · [Release Lebenszyklus](../out/qa/dsp-h/runs/release/D-8/transport-stress-retry3)

OpenDAW QA Sine protokollierte in vier weiteren Läufen jeweils genau 120 Note-On- und 120 Note-Off-Ereignisse. Debug und Release waren im nativen und isolierten VST3-Pfad vertreten. Es gab keinen doppelten Note-On, kein unbeantwortetes Note-On und keinen Trace-Überlauf. Die Auswertung liest die MIDI-Eingänge aus dem gespeicherten Plugin-State. [Debug nativ](../out/qa/dsp-h/runs/debug/A-8/midi-count-native/midi-count-result.json) · [Debug isoliert](../out/qa/dsp-h/runs/debug/A-8/midi-count-isolated/midi-count-result.json) · [Release nativ](../out/qa/dsp-h/runs/release/A-8/midi-count-native/midi-count-result.json) · [Release isoliert](../out/qa/dsp-h/runs/release/A-8/midi-count-isolated/midi-count-result.json)

In den D-8-Transportreihen lagen die Prozess-Handles vor und nach den 120 Zyklen in Debug bei 765 und 766 sowie in Release bei 764 und 769. Die Threadzahl betrug 85 und 82 beziehungsweise 85 und 85. Nach den fünf expliziten Plugin-Entfernungen lagen die Handle-Messungen bei 653–655 in Debug und durchgehend 652 in Release. Nach jeder Entfernung waren 69 Threads und ein Prozess im DAW-Prozessbaum erfasst. Jeder Testhost wurde geordnet beendet. Native Instruments kann Module bis zum Prozessende geladen halten. G.2 erfasste diese Modulresidenz separat. [Transport Debug](../out/qa/dsp-h/runs/debug/D-8/transport-stress-retry2/transport-summary.json) · [Transport Release](../out/qa/dsp-h/runs/release/D-8/transport-stress/transport-summary.json) · [NI-Lebenszyklus](Multicore-DSP-Plugin-Lebenszyklus.md)

Beide Build-Konfigurationen lieferten über STDIO und lokales HTTP denselben Katalog mit 461 Werkzeugschemata. Alle 480 Lastabfragen während der Wiedergabe mit offenem DSP-Monitor und Plugin-Editor waren erfolgreich. Die lokale DSP-Einzelbestätigung wurde für den gewünschten Worker-Wechsel benutzt. Die Engine hielt AUTO bis zum Stopp und übernahm danach MANUAL mit vier aktiven Workern. MIDI- und Automationsänderungen wurden in QA-Kopien gespeichert. [Debug MCP-Lastfall](../out/qa/dsp-h/runs/debug/F-16/mcp-transports-retry2) · [Release MCP-Lastfall](../out/qa/dsp-h/runs/release/F-16/mcp-transports-retry2)

OpenCode 2.4.5 meldete beide Transporte in beiden Build-Konfigurationen als verbunden. Die erfolgreiche Prüfung verwendete einen eigenen OpenCode-Server auf Loopback mit temporärer Authentifizierung und isolierten Konfigurationsdateien. In früheren Versuchen blieb `mcp list --standalone` trotz registrierter Server leer. Der produktive OpenCode-Dienst hatte während der QA seinen eigenen Port und seine eigene Konfiguration. [Debug OpenCode](../out/qa/dsp-h/runs/debug/A-8/opencode-standalone-retry5/opencode-result.json) · [Release OpenCode](../out/qa/dsp-h/runs/release/A-8/opencode-standalone-retry5/opencode-result.json) · [OpenCode-Dokumentation](https://opencode.ai/docs/cli/web)

## Offline-Pilot und Exportabbruch

Im Release-Piloten hatte A-8 bei 48 kHz in SERIAL, AUTO und MANUAL 4 jeweils 768.000 Stereo-Frames. Die drei Float32-WAVs waren bitidentisch. Der RMS betrug −25,783 dBFS und der True Peak −20,818 dBTP. NaN und Infinity waren jeweils null. Beim G-16-Piloten wurde ein laufender Export nach 1.344 gerenderten Frames abgebrochen. Die Wiedergabe blieb aktiv. Das Ziel blieb leer, und DSP-Monitor und zwei Plugin-Editoren waren während der Abfragen geöffnet. [A-8-WAVs](../out/qa/dsp-h/runs/release/A-8/offline-pilot-retry2) · [PCM-Vergleich](../out/qa/dsp-h/offline-analysis/pcm-comparison.json) · [True-Peak-Werte](../out/qa/dsp-h/offline-analysis/true-peak.json) · [Abbruchprotokoll](../out/qa/dsp-h/runs/release/G-16/offline-mcp-pilot-retry2/cancel.json)

Beim ersten Offline-Piloten griff das Projekt auf eine Audiodatei außerhalb des für den Export freigegebenen QA-Verzeichnisses zu. Das Prüfskript legt Kopien der benötigten Medien im eigenen Fallverzeichnis ab und passt nur den jeweiligen QA-Projektpfad an. Damit nutzt der Export die reguläre Verzeichnisfreigabe. [Exportmedien und freigegebene Pfade](../out/qa/dsp-h/runs/release/A-8/offline-pilot-retry2/export-input-manifest.json)

Die vollständigen G-16-Lastfälle bestätigten den Exportabbruch in beiden Builds. Debug hatte 5.344 Frames und Release 4.960 Frames verarbeitet. Beide meldeten `cancelled`, spielten weiter und ließen den Zielpfad leer. [Debug-Abbruch](../out/qa/dsp-h/runs/debug/G-16/offline-mcp-stress/cancel.json) · [Release-Abbruch](../out/qa/dsp-h/runs/release/G-16/offline-mcp-stress/cancel.json)

In A-128, B-16, C-16, D-16 und H-16 waren alle 60 PCM-Wiederholungsvergleiche bei gleicher Konfiguration, gleichem Projekt und gleichem Modus bitidentisch. Zusätzlich waren alle 61 paarweise zugeordneten Master-Exporte in Debug und Release bei gleicher Framezahl bitidentisch. Die Vergleiche arbeiten direkt auf den Float32-Samples. [Wiederholbarkeit](../out/qa/dsp-h/offline-analysis/pcm-repeatability.json) · [Debug und Release](../out/qa/dsp-h/offline-analysis/pcm-debug-release.json)

Alle 30 paarweise erzeugten Stems von D-16 und EDM waren zwischen nativem und isoliertem Pfad bitidentisch. Der EDM-Master hatte bei 5.585.455 Frames eine maximale absolute Abweichung von 0,0004753 und eine RMS-Abweichung von 0,00003605. In allen 267 mit dem OpenDAW-Analyzer geprüften WAV-Dateien waren die Samples endlich und der True Peak lag höchstens bei 0 dBTP. [Native und isolierte PCM-Paare](../out/qa/dsp-h/offline-analysis/pcm-comparison.json) · [Vollständige True-Peak-Werte](../out/qa/dsp-h/offline-analysis/true-peak.json)

QA project B wurde über den gesamten gespeicherten Bereich von 232,727 s exportiert. SERIAL renderte die 11.170.909 Stereo-Frames in 383,80 s bei −1,611 dBTP. AUTO benötigte mit 14 effektiven Workern 152,90 s bei −1,720 dBTP. Die RMS-PCM-Abweichung zwischen den Modi betrug 0,02059. Zwei getrennte SERIAL-Exporte desselben Snapshots unterschieden sich bereits um 0,01602 RMS. Der Vergleich erfasst damit die Variation des Projekts auch innerhalb eines Modus. [Vollsong-WAVs und Laufzeiten](../out/qa/dsp-h/runs/release/electric/offline-progress-final) · [SERIAL-Wiederholungsvergleich](../out/qa/dsp-h/offline-analysis/electric-serial-repeat.json)

Von 33 State-Vergleichsreihen mit mindestens einem vollständigen Export waren 32 bytegleich. Bei QA project B änderten sich die gespeicherten Native-Instruments-Zustände in den Slots 24, 46, 47, 49 und 56. Eine separate Kontrolle mit fünf Speichervorgängen bei gestopptem Transport und ohne Export zeigte ab dem zweiten Speichervorgang dieselben fünf wechselnden Slots. Die Abweichung tritt bereits bei der nativen State-Erfassung auf. [Electric State vor und nach Export](../out/qa/dsp-h/runs/release/electric/offline-progress-final/state-retention.json) · [State-Kontrolle ohne Export](../out/qa/dsp-h/runs/release/electric/state-capture-control/state-control.json)

<!-- phase-h-results-start -->
## Protokollierte Messergebnisse

| Benchmarkstatus | Zeilen |
| --- | --- |
| CALLBACK_OVERRUN | 97 |
| COMPLETED | 427 |
| DEVICE_PACING | 3 |
| DRIVER_XRUN | 13 |
| FALLBACK_AFTER_OVERLOAD | 23 |
| HARNESS_OR_CASE_FAILURE | 20 |
| HARNESS_RECOVERED | 4 |
| OVERLOAD | 94 |
| completed | 267 |
| failed | 4 |

| Build | Transportzyklen | Projektzyklen | Pluginzyklen | STDIO-Katalog | HTTP-Katalog | MCP erfolgreich | MCP gesamt | OpenCode |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Debug | 120 | 5 | 5 | 461 | 461 | 240 | 240 | beide verbunden |
| Release | 120 | 5 | 5 | 461 | 461 | 240 | 240 | beide verbunden |

267 von 271 Exportzeilen sind als vollständig abgeschlossen erfasst. Eine Zeile entspricht einer Masterdatei beziehungsweise einem einzelnen Stem oder einem Ausfall des Exports.

## Praktische Gerätemessungen

| Build | Projekt | Gerätetreiber | Hz | Frames | Modus | Läufe | P99-Spanne, µs | Callback-Frames/s im Trace | Gemeldete XRuns je Lauf | Status |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Debug | A-8 | DirectSound | 48000 | 64 | AUTO | 2 | 104–114 | 262028–262291 | 1711, 1619 | DRIVER_XRUN × 2 |
| Debug | A-8 | DirectSound | 48000 | 64 | SERIAL | 2 | 102–104 | 260541–264873 | 1631, 1654 | DRIVER_XRUN × 2 |
| Debug | A-8 | DirectSound | 48000 | 128 | AUTO | 2 | 177–178 | 76976–77014 | 1 | DRIVER_XRUN × 2 |
| Debug | A-8 | DirectSound | 48000 | 128 | SERIAL | 2 | 180–190 | 77050–77241 | 0, 1 | DEVICE_PACING × 1, DRIVER_XRUN × 1 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | AUTO | 2 | 2375–2426 | 47983–47994 | nicht gemeldet | COMPLETED × 2 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | MANUAL 12 | 2 | 1804–1956 | 48005–48012 | nicht gemeldet | COMPLETED × 2 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | MANUAL 16 | 3 | 1567–5055 | 47983–48026 | nicht gemeldet | COMPLETED × 1, FALLBACK_AFTER_OVERLOAD × 1, OVERLOAD × 1 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | MANUAL 4 | 2 | 2221–2261 | 47977–48004 | nicht gemeldet | COMPLETED × 2 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | MANUAL 8 | 2 | 1755–1897 | 47969–47999 | nicht gemeldet | CALLBACK_OVERRUN × 2 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | AUTO | 2 | 4087–4367 | 95956–95978 | nicht gemeldet | OVERLOAD × 2 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 12 | 3 | 2852–9359 | 76926–95977 | nicht gemeldet | COMPLETED × 1, FALLBACK_AFTER_OVERLOAD × 1, OVERLOAD × 1 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 16 | 2 | 2733–2830 | 95941–95986 | nicht gemeldet | CALLBACK_OVERRUN × 1, COMPLETED × 1 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 4 | 2 | 3899–4170 | 95948–95949 | nicht gemeldet | CALLBACK_OVERRUN × 1, COMPLETED × 1 |
| Debug | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 8 | 3 | 3020–9653 | 76452–95986 | nicht gemeldet | CALLBACK_OVERRUN × 1, FALLBACK_AFTER_OVERLOAD × 1, OVERLOAD × 1 |
| Debug | F-16 | DirectSound | 44100 | 2048 | AUTO | 2 | 10632–11575 | 44222–44261 | 0 | COMPLETED × 2 |
| Debug | F-16 | DirectSound | 44100 | 2048 | MANUAL 4 | 2 | 10157–12260 | 43966–44209 | 0 | COMPLETED × 2 |
| Debug | F-16 | DirectSound | 88200 | 1024 | AUTO | 2 | 4907–5312 | 88148–88194 | 0 | COMPLETED × 2 |
| Debug | F-16 | DirectSound | 88200 | 1024 | MANUAL 4 | 2 | 4700–5037 | 88056–88138 | 0 | COMPLETED × 2 |
| Debug | F-16 | Windows Audio (Exclusive Mode) | 44100 | 256 | AUTO | 2 | 1450–1677 | 44078–44078 | nicht gemeldet | COMPLETED × 2 |
| Debug | F-16 | Windows Audio (Exclusive Mode) | 44100 | 256 | MANUAL 4 | 2 | 1490–1507 | 44100–44108 | nicht gemeldet | COMPLETED × 2 |
| Debug | F-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | AUTO | 2 | 2519–2783 | 95945–95956 | nicht gemeldet | CALLBACK_OVERRUN × 2 |
| Debug | F-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 4 | 2 | 2374–2544 | 96000–96026 | nicht gemeldet | CALLBACK_OVERRUN × 1, OVERLOAD × 1 |
| Release | A-8 | DirectSound | 48000 | 64 | AUTO | 2 | 77–80 | 260963–263657 | 1613, 1626 | DRIVER_XRUN × 2 |
| Release | A-8 | DirectSound | 48000 | 64 | SERIAL | 2 | 78–81 | 261250–262656 | 1618, 1531 | DRIVER_XRUN × 2 |
| Release | A-8 | DirectSound | 48000 | 128 | AUTO | 2 | 154–154 | 76783–77000 | 0, 2 | DEVICE_PACING × 1, DRIVER_XRUN × 1 |
| Release | A-8 | DirectSound | 48000 | 128 | SERIAL | 2 | 152–153 | 76650–76692 | 2, 0 | DEVICE_PACING × 1, DRIVER_XRUN × 1 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | AUTO | 2 | 2206–2234 | 48002–48013 | nicht gemeldet | COMPLETED × 2 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | MANUAL 12 | 2 | 1633–1697 | 47976–48004 | nicht gemeldet | CALLBACK_OVERRUN × 2 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | MANUAL 16 | 2 | 1539–1684 | 47981–47995 | nicht gemeldet | CALLBACK_OVERRUN × 1, COMPLETED × 1 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | MANUAL 4 | 2 | 2085–2179 | 47988–47990 | nicht gemeldet | COMPLETED × 2 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 48000 | 256 | MANUAL 8 | 2 | 1668–1767 | 47993–48017 | nicht gemeldet | COMPLETED × 2 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | AUTO | 2 | 3935–4277 | 95924–95980 | nicht gemeldet | CALLBACK_OVERRUN × 1, COMPLETED × 1 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 12 | 2 | 2534–2678 | 95955–96028 | nicht gemeldet | CALLBACK_OVERRUN × 1, COMPLETED × 1 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 16 | 2 | 2567–2657 | 95943–95968 | nicht gemeldet | CALLBACK_OVERRUN × 1, COMPLETED × 1 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 4 | 2 | 3961–4036 | 95845–95955 | nicht gemeldet | CALLBACK_OVERRUN × 1, OVERLOAD × 1 |
| Release | C-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 8 | 2 | 3194–3318 | 95948–95973 | nicht gemeldet | CALLBACK_OVERRUN × 1, COMPLETED × 1 |
| Release | F-16 | DirectSound | 44100 | 2048 | AUTO | 2 | 7563–8210 | 44088–44112 | 0 | COMPLETED × 2 |
| Release | F-16 | DirectSound | 44100 | 2048 | MANUAL 4 | 2 | 8174–8208 | 44016–44251 | 0 | COMPLETED × 2 |
| Release | F-16 | DirectSound | 88200 | 1024 | AUTO | 2 | 4102–4378 | 88131–88219 | 0 | COMPLETED × 2 |
| Release | F-16 | DirectSound | 88200 | 1024 | MANUAL 4 | 2 | 3944–3984 | 88183–88261 | 0 | COMPLETED × 2 |
| Release | F-16 | Windows Audio (Exclusive Mode) | 44100 | 256 | AUTO | 2 | 1228–1311 | 44098–44106 | nicht gemeldet | COMPLETED × 2 |
| Release | F-16 | Windows Audio (Exclusive Mode) | 44100 | 256 | MANUAL 4 | 2 | 1221–1316 | 44072–44073 | nicht gemeldet | COMPLETED × 2 |
| Release | F-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | AUTO | 2 | 2069–2678 | 95958–95961 | nicht gemeldet | COMPLETED × 2 |
| Release | F-16 | Windows Audio (Exclusive Mode) | 96000 | 512 | MANUAL 4 | 2 | 1995–2023 | 96012–96027 | nicht gemeldet | COMPLETED × 2 |
<!-- phase-h-results-end -->
