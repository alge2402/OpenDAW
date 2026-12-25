# OpenDAW 1.0.1 ? Transport-Stopp und MIDI-Panic

Windows x64 Debug ? 12. Dezember 2026

Der reproduzierte Dauerton am Host-Ausgang hatte zwei Ursachen. Der bisherige Stopp leerte das Stimmenverzeichnis der Engine, w?hrend sein VST3-Pfad ohne einzelne Note-Offs auf CC64 und CC123 setzte. Anschlie?end renderte der Host Instrumente und Insert-Ketten im gestoppten Zustand weiter. Effektzust?nde sowie bereits aufgebaute Audio- und Latenzpuffer blieben dabei bestehen.

## Ausgangsfehler und Nachweis

Ein Testprozessor hielt einen MIDI-Ton bis zum expliziten Note-Off. Ein Master-Insert gab sein zuletzt empfangenes Signal weiter aus. Der unver?nderte Quellstand lieferte nach dem Stopp w?hrend s?mtlicher 6.144 gemessenen Stereoframes unver?ndert PCM. Der Testprozessor hatte **0 Note-Offs** empfangen, w?hrend das Stimmenverzeichnis der Engine bereits **0 aktive Stimmen** meldete. Die Reproduktion belegt zwei Fehler im Host und l?sst die genaue Ursache des urspr?nglich verwendeten propriet?ren Instruments offen. [Ausgangsmessung](out/transport-stop-baseline-pcm.log)

## Gemeinsamer Stopp

- GUI-Stopp, Leertaste im Hauptfenster, eingehendes MIDI Realtime Stop und MMC Stop sowie MCP `stop` verwenden den vorhandenen `control::Stop`-Pfad. Der MIDI-Callback stellt den Auftrag f?r den UI-Thread bereit. Der Diagnosemodus und die Behandlung von dedizierten DAW-Steuerports behalten ihre bestehenden Grenzen.
- OUT-Marker, geplante Cluster-Transportstopps, Projektwechsel und -laden sowie das kontrollierte Schlie?en laufen auf denselben Audio-Stopp. Transportstatus und Stopp-Seriennummer wechseln atomar. Die Verarbeitung der Seriennummer beendet auch die vorherige Wiedergabe, wenn Stop und Play vor demselben Audio-Callback eintreffen.
- Die Engine beendet Arrangement-, Session-, Live- und Sampler-Stimmen, verwirft veraltete Live-MIDI-Ereignisse und setzt gehaltene Pedale zur?ck. SoundFont- und Sampler-Stimmen werden beendet. Audio-Clips, Audio-Loops und gerenderte Cluster-Spuren laufen ?ber die gew?hnliche Audio-Region-Verarbeitung, die mit dem Transport anh?lt.
- Der native und isolierte VST3-Host verwenden eine pro Instanz und Eingangsbus gef?hrte Liste bereits ausgelieferter Note-Ons. Note-Offs behalten den VST3-`noteId` desselben Events. Die Engine liefert die interne Notenidentit?t samt bereits transponiertem Zielton. MIDI ohne eine solche Identit?t wird pro Kanal und Ton in Eingangsreihenfolge zugeordnet. OpenDAW routet VST3-Noten derzeit auf Eingangsbus 0. Die Liste ist auf 512 gleichzeitig verfolgte Noten pro Instanz begrenzt.
- Vor der n?chsten normalen Plugin-Verarbeitung bekommt VST3 einen kurzen verarbeiteten Block mit gestopptem, feststehendem Playhead. Er enth?lt explizite Note-Offs und CC64, CC66, CC69, CC123 und CC120, soweit die vorhandenen Zuordnungen des Instruments die Controller abbilden. F?r den DSP-Zustand folgt danach `IAudioProcessor::setProcessing(false)` und `setProcessing(true)`. Instanz, Aktivierung und gespeicherter Komponenten-State bleiben erhalten. [Steinberg VST3 SDK](https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical%2BDocumentation/Workflow%2BDiagrams/Audio%2BProcessor%2BCall%2BSequence.html)
- Hostseitige Plugin-, Dry-, Latenzausgleichs- und Shared-Memory-Ausgabepuffer werden invalidiert. Gepufferte MIDI-Events aus dem alten Block entfallen. Isolierte Jobs und Antworten tragen eine Audio-Generation. Cluster-Live-Wiedergabe nutzt die vorhandene Stream-Generation, um nach einem Transportwechsel alte R?ckgaben abzuweisen und den Worker auf den neuen Transportzustand zu setzen. Die unabh?ngigen DJ-Decks haben eigene Transporte.
- Unterdr?cktes VST3-Signal ?ffnet f?r ein MIDI-Instrument bei einer neuen Note, f?r ein rein transportgesteuertes Instrument ?ber Play und f?r Effekte bei neuem Eingangssignal. Beim Stopp blendet der Host die letzte Plugin-Mischerausgabe ?ber h?chstens 5 ms aus. Das Fade endet beim Neustart, damit Stopp-Samples den neuen Lauf nicht ?berlagern. Laufende Eingangskontrolle und neu gestartetes manuelles Spiel bleiben m?glich.
- Das vorhandene MCP-Werkzeug `get_transport` meldet unter `stop` Auftrag, Host-Best?tigung, aktive und beim Stopp erfasste Noten, Host-Pedalreset, wartende Live-MIDI-Ereignisse, Cluster-Pufferst?nde und den gemessenen Block-Peak. Die Host-Best?tigung kennzeichnet die verarbeitete Stopp-Grenze. Worker und Plugin-eigene Tail-Laufzeiten haben dort keine separate Best?tigung. MCP-Berechtigungen und der bestehende Timeout- und Diagnosepfad bleiben ?ber die vorhandenen Einstiegspunkte wirksam.

## PCM-Messung

Gemessen wurde die Stereo-PCM-Ausgabe des tats?chlichen Renderpfads bei 48 kHz. Die Anzahl z?hlt beide Kan?le. Der Nachlauf beginnt an der Host-Stoppgrenze. Ein vorher durch das Betriebssystem oder einen Audiotreiber gepufferter Block ist in dieser Zeitangabe nicht enthalten.

| Szenario | Peak vorher | RMS vorher | Nicht-null vorher | Peak nachher | RMS nachher | Nicht-null nachher | Letzter Nicht-null-Frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reproduktion, Ausgangsstand | 0,25 | 0,25 | 2.048 | 0,25 | 0,25 | 12.288 | ? 128 ms |
| Reproduktion mit Fix | 0,25 | 0,25 | 2.048 | 0,25 | 0,0286164 | 480 | 5 ms |

Der neue PCM-Test best?tigt ein explizites Note-Off, null verbleibende Stimmen und null Speicherallokationen oder Freigaben im instrumentierten Engine-Callback. Das kontrollierte Fade setzt mit dem letzten Samplewert ein und f?llt bis auf null. Ein eigener H?rtest ?ber physische Lautsprecher wurde nicht durchgef?hrt. Die VST3-PCM-Protokolle enthalten au?erdem den gr??ten benachbarten Samplesprung im Stoppfenster.

### Messwerte mit VST3-Instrumenten

Vor dem Stopp wurden 12.288 und nach dem Stopp 8.192 Stereoframes erfasst. Unter ?Peak / RMS / Samples? stehen die beiden Amplitudenma?e sowie die Zahl der Samples ungleich null. Beim schnellen Stop?Seek?Play ohne MIDI im Zielbereich lieferten alle unten aufgef?hrten Instrumente **0 Nicht-null-Samples**. Das QA-Instrument lieferte vor und nach Stopp **214 byteidentische State-Bytes**, nativ und isoliert.

| Instrument und Pfad | Peak / RMS / Samples vorher | Peak / RMS / Samples nachher | Ruhe nach | Erfasste Noten | Gr??ter Samplesprung im Stoppfenster |
| --- | ---: | ---: | ---: | ---: | ---: |
| [QA Sinus ? nativ](out/build/x64-debug/tests/transport-stop-native/stop-pcm.txt) | 0,232187 / 0,0929704 / 24510 | 0,0230824 / 0,00228816 / 480 | 5 ms | 4 | 9,61777e-05 |
| [QA Sinus ? isoliert](out/build/x64-debug/tests/transport-stop-isolated/stop-pcm.txt) | 0,232187 / 0,0839884 / 20478 | 0,150651 / 0,0149341 / 480 | 5 ms | 4 | 0,000627719 |
| [QA Arpeggiator ? nativ](out/build/x64-debug/tests/transport-stop-arp-native/stop-pcm.txt) | 0,0834646 / 0,0556171 / 24510 | 0,0823885 / 0,00816716 / 480 | 5 ms | 4 | 0,000343286 |
| [QA Arpeggiator ? isoliert](out/build/x64-debug/tests/transport-stop-arp-isolated/stop-pcm.txt) | 0,0834646 / 0,0511727 / 20478 | 0,0661839 / 0,00656081 / 480 | 5 ms | 4 | 0,000275768 |
| [Massive ? nativ](<out/transport-stop-ni/20261212-175657/Massive-native/stop-pcm.txt>) | 0,800149 / 0,23941 / 24448 | 0,0277693 / 0,00275277 / 480 | 5 ms | 4 | 0,000115706 |
| [Massive ? isoliert](<out/transport-stop-ni/20261212-175657/Massive-isolated/stop-pcm.txt>) | 0,691409 / 0,20863 / 20416 | 0,00196195 / 0,000194488 / 480 | 5 ms | 4 | 8,17492e-06 |
| [Super 8 ? nativ](<out/transport-stop-ni/20261212-175657/Super 8-native/stop-pcm.txt>) | 0,398664 / 0,226657 / 23254 | 0,000874238 / 8,66633e-05 / 480 | 5 ms | 4 | 3,64269e-06 |
| [Super 8 ? isoliert](<out/transport-stop-ni/20261212-175657/Super 8-isolated/stop-pcm.txt>) | 0,39787 / 0,205768 / 19266 | 0,0728869 / 0,00722528 / 480 | 5 ms | 4 | 0,000303697 |
| [FM8 ? nativ](<out/transport-stop-ni/20261212-175657/FM8-native/stop-pcm.txt>) | 0,343183 / 0,135396 / 24570 | 0,0795088 / 0,0078817 / 480 | 5 ms | 4 | 0,00033129 |
| [FM8 ? isoliert](<out/transport-stop-ni/20261212-175657/FM8-isolated/stop-pcm.txt>) | 0,266468 / 0,101791 / 20396 | 0,151061 / 0,0149747 / 480 | 5 ms | 4 | 0,000629425 |
| [Absynth 6 ? nativ](<out/transport-stop-ni/20261212-175657/Absynth 6-native/stop-pcm.txt>) | 0,0223048 / 0,00663398 / 24511 | 0,00495493 / 0,000491181 / 480 | 5 ms | 4 | 2,06456e-05 |
| [Absynth 6 ? isoliert](<out/transport-stop-ni/20261212-175657/Absynth 6-isolated/stop-pcm.txt>) | 0,0211896 / 0,00540851 / 20479 | 0,0026397 / 0,000256251 / 480 | 5 ms | 4 | 1,09988e-05 |

Der erste NI-Lauf zeigte bei Super 8 und Absynth 6 nach Stopp und sofortigem Play an einer leeren Position noch Signal bis zum Ende des 192-ms-Messfensters. Die Wiederholungsmessung mit der Freigabe ?ber neue Noten ergab dort in beiden Betriebsarten jeweils exakt null PCM. [Erstlauf](<out/transport-stop-ni/20261212-174655/results.json>) ? [Wiederholungsmessung](<out/transport-stop-ni/20261212-175657/results.json>)

### Instrumenten-Kompatibilit?t

| Instrument | Nativ | Isoliert |
| --- | --- | --- |
| QA-Sinus und QA-Arpeggiator | PASS | PASS |
| Massive, Super 8, FM8, Absynth 6 | PASS | PASS |
| Battery 4 | BLOCKED, geladenes Default ohne PCM | BLOCKED, geladenes Default ohne PCM |
| Kontakt 8 | BLOCKED, der Lauf endete w?hrend der nativen Instanziierung | BLOCKED, geladenes Default ohne PCM |
| Massive X / Massive XL | BLOCKED, geladene Defaults ohne PCM | BLOCKED, geladene Defaults ohne PCM |
| Komplete Kontrol | BLOCKED, geladenes Default ohne PCM | BLOCKED, geladenes Default ohne PCM |
| Maschine 3 | BLOCKED, kein spielbares internes Pattern | BLOCKED, kein spielbares internes Pattern |
| OpenDAW-Sampler und SoundFont | PASS, eingebaute Engine | Eingebaute Engine hat keinen isolierten VST3-Modus |

F?r die mit BLOCKED markierten Instrumente belegen die Messungen entweder fehlendes Eingangssignal f?r die Abnahme oder eine gescheiterte Instanziierung. Dedizierte Host-Versuche mit geladenen NI-Kits, Kontakt-Libraries und Maschine-Patterns stehen aus. Die vier spielbaren NI-Produkte wurden mit dem jeweils geladenen Default getestet. [Instrumentenprotokolle](<out/transport-stop-ni/20261212-174655/results.json>)

## Abnahmeszenarien

| Test | Ergebnis |
| --- | --- |
| A / B / C | Lange Einzelnote im PCM-Regressionsinstrument, ?berlappender Akkord auf zwei Kan?len im QA-VST3 und gestoppte Sustain-Wiedergabe. |
| D / E / F | Manuell gestoppte MIDI- und gestreamte Audio-Loops. Sampler-Sustain-Loop ?ber das regul?re MIDI-Note-Off hinaus, danach Stopp und erneute Live-Note. |
| G | BLOCKED f?r ein internes Maschine-3-Pattern. |
| H | QA-VST3-Arpeggiator mit echter PCM-Ausgabe, nativ und isoliert. |
| I | OUT-Marker beendet die gehaltene Note. Der QA-VST3-Nachlauf endet 5 ms nach der Markergrenze. |
| J | MCP-Stop bleibt bis zum Audio-Callback als ausstehend sichtbar. Stereo-PCM und Stimmen sind danach null. |
| K / L | Mehrfach-Stopp bleibt stumm. Play nach Stopp funktioniert. Play an leerer Position liefert exakt null PCM. |
| M | In beiden QA-VST3-Modi getesteter Wechsel aus aktivem Projekt. Die vorherige Ausgabe endet an der Stoppgrenze innerhalb des 5-ms-Fades. |
| N | Isoliertes QA-Instrument und vier spielbare NI-Instrumente gepr?ft. |
| O | Cluster-Live-Test verwirft den bisherigen PCM-Epoch, beendet die Worker-Noten und liefert am Master Ruhe. Der gesonderte Puffer-Test best?tigt 64 verworfene alte Bl?cke und keine abgewiesenen neuen Bl?cke. |
| P | Live-MIDI nach Stopp in beiden VST3-Modi und im Sampler erfolgreich. Die SoundFont-Vorschau wird separat gepr?ft. |
| Q | Master-Insert mit fortlaufendem PCM im Regressionstest und Pufferlatenz eines realen QA-VST3 gepr?ft. Eine eigene Messreihe mit konkreten Hall- und Delay-Produkten steht aus. |
| R | Vollst?ndiger QA-VST3-State vor und nach Stop byteidentisch, nativ und isoliert. |

## Regressionen und verbleibende Grenzen

- Der erste breitere CTest-Lauf ergab 117 bestandene von 124 ausgew?hlten Tests. VST3-Integration, Scanner-Checkpoint, Sampler-Echtzeitbudget und MIDI-Recording-Fehlerinjektion wurden separat nachgepr?ft. Drei Compute-Tests liefen nach Neubau ihrer Test-Executables in k?rzerem Arbeitsverzeichnis erfolgreich. Der erste Compute-Lauf endete mit `invalid_manifest`. [Drei erneute Compute-L?ufe](out/t/stop-c32/) [Erster CTest-Lauf](out/build/x64-debug/out/transport-stop-regression.xml)
- Der MIDI-Recording-Test simuliert im Debug-Build gezielt eine fehlgeschlagene Allokation beim Commit und pr?ft das Erhalten und Wiederaufnehmen des Takes. Die urspr?ngliche dauerhaft ausgel?ste Fehler-Injektion schlug zus?tzlich bei der Konstruktion des Debug-Fehlerobjekts fehl. Der Stack lokalisiert den Abbruch im MSVC-Iterator-Proxy einer leeren Zeichenkette. [Stack des Debug-Testprozesses](out/midi-history-stack.txt)
- Der gezielte Nachlauf mit den vier echten QA-VST3-Routen und den Stopp-Regressionen bestand **13 von 13** Tests. Die erneute VST3-Integration, der Scanner-Timeout, der Discovery-Checkpoint, die MCP-GUI-Berechtigungen, das Sampler-Echtzeitbudget und der Cluster-Epoch-Wechsel bestanden ebenfalls. [Nachlauf](out/build/x64-debug/out/transport-stop-extended-ctest.xml) ? [Gezielte Regression](out/build/x64-debug/out/transport-stop-final-ctest.xml)
- Der Lebenszyklus-Nachlauf bestand **8 von 8** Tests. Darunter sind Laden/Wiederherstellung, verwalteter MCP-Transport, SoundFont-Vorschau, native VST3-MIDI-Aufnahme, Audio-Ger?teabschaltung und kontrolliertes Beenden der Oberfl?che. [Lebenszyklus-Nachlauf](out/build/x64-debug/out/transport-stop-lifecycle-ctest.xml)
- Die abschlie?ende Pr?fung der ausgelieferten Bin?rdatei bestand **5 von 5** Tests mit nativem und isoliertem VST3, MCP-Stop, Engine-PCM und unterbrochenem MIDI-Recording-Commit. [Pr?fung des ausgelieferten Builds](out/transport-stop-delivery.xml)
- Der separate Quelltext-Linter meldet zwei unver?nderte JUCE-Stringliterale in `AiSettings.h` und `SampleBrowser.cpp`. Beide Dateien stimmen mit dem gesicherten Quellstand bytegenau ?berein.
- Propriet?rer DSP kann internen Restzustand ?ber den standardisierten VST3-Reset hinaus behalten. Die zus?tzliche Signalfreigabe wurde f?r Neustart ohne neue MIDI-Noten gemessen. Eine separate Messung des Anteil alter Tails bei gleichzeitig neu eintreffendem Signal auf solchen Plugins steht aus.
- Der Sample Browser dieses Quellstands bietet Suche und Vorschau-Datei-Kennzeichnung. Ein eigener Browser-Player war in diesem Pfad nicht vorhanden. Die separate Instrumenten-Vorschau wurde ?ber ihren vorhandenen Pfad gepr?ft.

## Ge?nderte Quelldateien

| Bereich | Dateien |
| --- | --- |
| Engine, MIDI, Session | `src/engine/AudioEngine.cpp`, `Arranger.cpp`, `LiveMidi.cpp`, `MidiPlayback.cpp`, `MixerRuntime.cpp`, `OfflineSupport.cpp`, `PluginGraph.cpp`, `SessionPlayback.cpp`, `include/opendaw/engine/AudioEngine.h`, `include/opendaw/engine/PluginProcessor.h` |
| VST3 und Shared Memory | `cmake/PatchJuceMidi.cmake`, `src/plugins/Vst3Host.cpp`, `LocalVst3Ipc.h`, `LocalVst3Processor.h`, `LocalVst3Worker.h`, `include/opendaw/plugins/StereoPairBuffer.h`, `include/opendaw/plugins/Vst3Block.h` |
| GUI, Projekt, Cluster, MCP | `src/app/Main.cpp`, `src/ui/MainComponent.cpp`, `src/ui/MidiSettings.cpp`, `src/ui/include/opendaw/ui/MidiSettings.h`, `src/control/CommandService.cpp`, `src/bridge/ClusterProcessing.cpp`, `src/bridge/Bridge.cpp` |
| QA | `tests/CMakeLists.txt`, `BridgeTests.cpp`, `LoopExportTests.cpp`, `MidiPitchIntegrationTests.cpp`, `MidiRecordingTests.cpp`, `PluginEngineTests.cpp`, `SamplerTests.cpp`, `plugins/TestPlugin.cpp` |

## Windows-x64-Debug-Build

- [OpenDAW.exe](out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe) und [Build-Protokoll](out/transport-stop-build-delivery.log)
- SHA-256 von `OpenDAW.exe` `1ad9923fb72d0f612d5212a418b421ec0ea19f748ef51a4d2dd60accfbd1fc0b`
- [Quellstand vor ?nderungen](out/transport-stop-baseline.zip) mit 3.486 per ZIP-Pr?fsumme gepr?ften Dateien und [gesicherten Debug-Bin?rdateien](out/transport-stop-baseline-bin/)

Der Testbuild verwendet die nebenliegende neue Version von `OpenDAWPluginScanner.exe`, da beide denselben Stand des Shared-Memory-Protokolls ben?tigen. Die produktive OpenDAW-Installation, QA project B und die installierten NI-Programmdateien wurden nicht bearbeitet. Messdaten und Profile liegen unter `out/`.


Zum Starten mit separatem Profil aus dem Entwicklungsordner in PowerShell

```powershell
$stopTestProfile = New-Item -ItemType Directory -Force -Path 'out/transport-stop-manual-profile'
$env:OPENDAW_PROFILE_DIRECTORY = $stopTestProfile.FullName
& './out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe'
```
