# Audio-Engine, Multicore und Wiedergabeanalyse

## Befund

Der Ausgangsbuild vom 12.12.2026 um 18:04:12 Uhr konnte das vorhandene QA project A-Projekt offline vollständig rendern. Im zeitgesteuerten WASAPI-Lauf überschritten sämtliche 11.090 ausgewerteten Wiedergabe-Callbacks das Blockbudget. Die 180 Sekunden Wandzeit ergaben nur rund 111 Sekunden Projektfortschritt. Das Gerät war `Windows Audio / Lautsprecher (Realtek(R) Audio)`, 48.000 Hz, Stereo, 480 Frames je Block. Das theoretische Budget betrug 10 ms. [Rohdaten Ausgangslauf](out/mcp-audio-qa/full/callback.csv)

| Signalpfad und Teststand | Blöcke | Mittel ms | P95 ms | P99 ms | Maximum ms | Über 10 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Einzelne Kick-SoundFont-Spur, kurzer Kontrolllauf | 2.200 | 1,577 | 1,994 | 2,605 | 4,244 | 0 |
| Alle SoundFonts und der Submix ohne Inserts, kurzer Kontrolllauf | 2.170 | 9,549 | 12,111 | 14,058 | 15,545 | 434 |
| Gesamter Ausgangsgraph, 180 s Wandzeit | 11.090 | 16,168 | 18,285 | 21,255 | 31,097 | 11.090 |
| Gesamter Graph mit der SoundFont-Änderung allein, 180 s Wandzeit | 15.019 | 11,944 | 14,718 | 16,826 | 19,851 | 14.989 |
| Gesamter Graph mit optimiertem DSP, 180 s Projektzeit | 18.000 | 2,362 | 3,294 | 4,247 | 7,032 | 0 |

Die Kontrollen zeigen die kumulierte Kostenlast aus SoundFonts, Mixing und Inserts. Der erste nachgewiesene Engpass im tatsächlichen Echtzeitpfad war die Laufzeit des lokalen Render-Callbacks. Die Kontrolle ohne Inserts lief mit demselben Routing und derselben Automation. Das Entfernen der vier Inserts verringerte die Last und ließ 434 Überschreitungen übrig. Ein einzelner Insert als alleinige Ursache lässt sich daraus nicht ableiten. Im Ausgangslauf enthielten die ausgewerteten Master-Callback-Blöcke Signal. Die technische Messung ergab verspätet berechnete Blöcke statt wiederholter Engine-Nullblöcke. Der Transport-Trace zeigt während der Wiedergabe kein erneutes Stoppereignis. [Vollständige Blockstatistik](out/mcp-audio-qa/live-results.json)

## Änderungen

- SoundFont-Rendering begrenzt die Arbeit auf den Bereich bis zur letzten aktiven Stimme und zum letzten aktiven Ausklang. Bei neuen Noten oder gestohlenen Stimmen wird der Bereich erweitert. Die Mischung behält die ursprüngliche Reihenfolge und die Reserve von 128 Stimmen. Die zusätzliche SF2/SF3-Regression prüft eine Stimme in einem höheren Slot nach dem Leeren niedriger Slots sowie das erneute Anspielen aus der Stille. [SoundFont.cpp](src/instruments/SoundFont.cpp) · [SoundFontStabilityTests.cpp](tests/SoundFontStabilityTests.cpp)
- Automations- und Tempomap-Suchen im Renderpfad greifen auf den vorbereiteten zusammenhängenden Punktespeicher zu. Die Suchordnung, Kurvenfunktionen und Abtastzeitpunkte bleiben erhalten. [Automation.cpp](src/model/Automation.cpp) · [GraphMidi.cpp](src/engine/GraphMidi.cpp) · [MixerRuntime.cpp](src/engine/MixerRuntime.cpp)
- Sieben rechenintensive Übersetzungseinheiten nutzen unter MSVC im Debug-Build `/O2 /Ob2`. Das umfasst Automationssuche, SoundFont, Engine, Mixer, Tempo/MIDI-Graph, Plugin-Graph und nativen VST3-Host. In den betroffenen CMake-Verzeichnissen wird `/RTC` für Debug ausgefiltert, da MSVC die Kombination ablehnt. Andere Übersetzungseinheiten dort erhalten kein zusätzliches `/O2`. Der Build behält Debug-Symbole, Debug-Laufzeitbibliothek und Debug-ABI. Produktionseinstellungen sowie Puffergröße und Priorität des Testgeräts wurden durch die Korrektur nicht verändert. [Build-Regel](cmake/RealtimeDebugDsp.cmake) · [Microsoft-Dokumentation zu /RTC](https://learn.microsoft.com/en-us/cpp/build/reference/rtc-run-time-error-checks)

## Multicore-Architektur

| Bereich | Beobachtung |
| --- | --- |
| Rechner | Intel Core Ultra 9 185H, 16 physische Kerne und 22 logische Prozessoren |
| Lokaler DSP-Graph | **Ein rendernder Audiogeräte-Thread und null lokale Audio-DSP-Worker**. Das Projekt verwendet keine Cluster-Knoten oder isolierten Instrumente. |
| Graphaufbau | Ein Hintergrundthread kompiliert und publiziert Rendergraphen. Dieser Thread mischt beim Abspielen keine Spur. |
| Instrumente und Insert-Ketten | Der Audiogeräte-Callback verarbeitet instrumentbezogene Ereignisse und SoundFonts pro Sample. Die Mischerschleife arbeitet in topologischer Reihenfolge. Submix- und Masterknoten verarbeiten die Ausgaben anschließend. |
| VST3-Scanner | Separate einstellbare Scanner-Prozesse. Der Scanner-Worker-Parameter gehört zur Discovery. |
| Plugin-Isolierung | Eigene Prozesse mit Shared-Memory-Blocktransport. Diese Routingvariante kam in der QA project A-Originaldatei nicht zum Einsatz. |
| Cluster | Separater Netzwerk- und PCM-Pfad für freigegebene entfernte Spuren. Die lokale Messung hatte keine aktiven Remote-Streams. |

Der gesicherte Quellstand vor der Transport-Stopp-Korrektur enthält denselben seriellen lokalen Renderpfad. Die Stopp-Korrektur hat also keinen lokalen Mehrkern-Scheduler durch eine serielle Schleife ersetzt. Der verfügbare lokale Audiopfad bietet keine Einstellung für 2, 4, 8 oder automatische DSP-Worker. Für diesen Pfad wurden keine konkurrierenden Instrumentenausführungen nachgewiesen. Die vorliegende Korrektur reduziert die Blockzeit im bestehenden Scheduler. Die Einführung eines lokalen parallelen DSP-Schedulers bleibt offen. [Quellarchiv vor dem Transport-Stopp](out/transport-stop-baseline.zip) · [AudioEngine.cpp](src/engine/AudioEngine.cpp) · [JuceAudioService.cpp](src/devices/JuceAudioService.cpp) · [MixerRuntime.cpp](src/engine/MixerRuntime.cpp)

Die frühere Debug-EXE spielte dieselbe Projektkopie im regulären GUI-Modus ab. Zwischen zwei bestätigten Spielpositionen überschritten 1.782 von 1.782 Gerätecallbacks ihr 10-ms-Budget. 32,30 Sekunden Wandzeit entsprachen 17,82 Sekunden Songzeit. Im regulären neu gebauten Debug-Build ergaben 2.900 Callbacks im ersten Gegencheck null Überschreitungen. Die höchste bis dahin gemeldete Callback-Zeit betrug 8,080 ms. Beide Läufe verwendeten dasselbe Windows-Gerät mit 48 kHz und 480 Frames sowie Statusabfragen über MCP. [Frühere EXE während der Wiedergabe](out/mcp-audio-qa/prior-real/realtime.ndjson) · [Regulärer Debug-Build während der Wiedergabe](out/mcp-audio-qa/managed-48160/realtime.ndjson)

Der reguläre Build erreichte in diesem Lauf auch die Position hinter Takt 96. Dort fiel der Master-Peak erwartungsgemäß auf null. Der Deadline-Zähler lag bis zum letzten erfassten Spielzustand weiter bei null. Der Prozess durfte alle 22 logischen Prozessoren nutzen. Die Audio-Engine wies seinen lokalen Instrumenten keine eigene CPU-Affinität zu. [Telemetrie am Songende](out/mcp-audio-qa/managed-48160/final-song-end.ndjson)

Die CPU-Stichprobe im korrigierten Lauf erfasste 34 systemweite Messungen je logischem Prozessor. Die Gesamtauslastung lag im Mittel bei 26,21 Prozent und erreichte 51 Prozent. Ein OpenDAW-Thread mit Windows-Priorität 24 verbrauchte über 32 Stichproben rund 40,08 Sekunden CPU-Zeit. Die übrigen stark aktiven Threads desselben Prozesses lagen zwischen 2,55 und 8,41 Sekunden. Die logischen Prozessoren lagen je nach Core im Mittel zwischen 2,47 und 45,71 Prozent. Das enthält Hintergrundlast und erlaubt keine eindeutige Zuordnung eines Instrumentes zu einem Kern. Systemweite CPU-Last und Callback-Zeit sind getrennte Größen. [CPU-Stichproben](out/mcp-audio-qa/windows-cpu.ndjson)

## Geräteblockgrößen

Im privaten Profil wurden 64, 128, 256, 512 und 1.024 Frames angefordert. Windows Audio meldete in jedem Fall weiterhin 480 tatsächliche Frames. Damit entstanden fünf kurze Wiederholungen mit der tatsächlichen Gerätekonfiguration und keine fünf Messungen mit unterschiedlichen Puffergrößen. Je Lauf lagen die P99-Callback-Zeiten zwischen 3,508 und 4,297 ms. Während der kurzen Wiedergabefenster gab es null Budgetüberschreitungen. Die zugehörigen Gerätestatistiken erfassten bei jedem Öffnen und Konfigurieren zusätzlich je eine Überschreitung außerhalb des ausgewerteten Wiedergabefensters. ASIO und WASAPI-Exklusivmodus wurden nicht abgenommen. [Messwerte der angeforderten Blockgrößen](out/mcp-audio-qa/buffer-results.json)

## Zähler und Grenzen der Messung

- Die Engine meldete im vollständigen korrigierten Durchlauf 6.942 überlaufene MIDI-**Diagnoseeinträge**. Der Test entleerte den 2.048 Einträge großen Recorder-Ring während der Wiedergabe nicht. 4.495 Note-Ons und dieselbe Anzahl Note-Offs ergeben 8.990 Einträge. Die Differenz zur Ringkapazität beträgt 6.942. Der separate Event-Recorder, unbehandelte MIDI-Ereignisse und Streaming-Unterläufe standen bei null. Diese Diagnosezählung weist keinen Verlust des MIDI-Signals am Instrument aus. [AudioEngine.cpp](src/engine/AudioEngine.cpp) · [Probelauf](out/mcp-audio-qa/dsp-final/probe.log)
- Alle vier geladenen VST3-Inserts meldeten im Hauptlauf null `skipped` und jeweils 80 `droppedMidi`. Dieser Sammelzähler umfasst abgewiesene oder nicht geroutete MIDI-Ereignisse, nicht verarbeitete VST3-MIDI-Ausgaben und nicht übersetzbare Controller. Die früheren Werte 480, 608 und 1.076 stammen aus anderen Instrumentenläufen. Ohne deren Einzelereignisse lassen sie sich keiner Unterkategorie zuordnen. [Vst3Host.cpp](src/plugins/Vst3Host.cpp) · [PatchJuceMidi.cmake](cmake/PatchJuceMidi.cmake)
- Sample- und Blockzeitmessung erfolgten im tatsächlichen Windows-Gerätecallback. Eine separate instrumentierte Messung der Treiber-/Hardwarelatenz, der Core-Affinität pro Callback und einer Wartezeit je Effekt liegt für diesen Lauf nicht vor. Die maximale Blockzeit von 7,032 ms gilt für die 18.000 Wiedergabeblöcke. Die im Textlog ausgewiesenen 9,615 ms schlossen Start und Leerlauf ein.
- Der Testgraph hatte 14 SoundFont-Instrumente und vier VST3-Inserts. Er enthält keinen nativen Sampler, kein VST3-Instrument, keine Master-Inserts und keinen isolierten Audio-Worker. Dafür sind separate Regressionen erforderlich. [Projektvergleich](QA project A-Audio-Regressionsvergleich.md)

## Zusätzliche Instrument- und Plugin-Regressionen

Alle 18 installierten VSTi-FX-Module wurden einzeln über den OpenDAW-VST3-Host geladen. Mit jeweils 24.000 Stereoframes Testsignal bei 48 kHz lieferten alle 18 endliches PCM mit Pegel und meldeten einen gesunden Laufzeitstatus. Diese Prüfung verwendete die Standardparameter der Plugins. Sie ist getrennt von den vier tatsächlich angewendeten Projekt-Inserts. [18 VSTi-FX-Ergebnisse](out/mcp-audio-qa/fx-smoke/effects.json)

Die vier VST3-Transport-Stopp-Tests mit nativer und isolierter Ausführung sowie einem MIDI-gesteuerten und einem Transport-Arpeggiator bestanden im regulären Debug-Build. Je Test lag der letzte Nicht-null-Frame des Stoppnachlaufs bei 5 ms. Ein erneuter Stopp und ein schneller Neustart an leerer Spielposition lieferten null PCM. [Nativ](out/build/x64-debug/tests/transport-stop-native/stop-pcm.txt) · [Isoliert](out/build/x64-debug/tests/transport-stop-isolated/stop-pcm.txt) · [Arpeggiator nativ](out/build/x64-debug/tests/transport-stop-arp-native/stop-pcm.txt) · [Arpeggiator isoliert](out/build/x64-debug/tests/transport-stop-arp-isolated/stop-pcm.txt)

Der breite CTest-Lauf bestand 179 von 183 Fällen. Der Sampler-Budgettest bestand im seriellen Nachlauf. Zwei Cluster-Compute-Tests bestanden nach Neubau ihrer Test-EXE und Wiederholung mit kürzerem Arbeitsverzeichnis. Der MCP-Berechtigungsdialog meldete im Testablauf PASS und endete mit einer bereits im Ausgangsbuild und im isolierten Nachlauf reproduzierten JUCE-Leak-Assertion. Der zusätzliche native Track-FX-GUI-Test bestand im isolierten Nachlauf. Die separate MCP-Plugin-Editor-Regression bestand ebenfalls. [Breiter Testlauf](out/mcp-audio-qa/regressions.xml) · [Serieller Nachlauf und Plugin-Editor](out/mcp-audio-qa/extra-regressions.xml) · [Track-FX-GUI-Nachlauf](out/mcp-audio-qa/track-fx-gui-retry.xml) · [Cluster Parallelbetrieb](out/mcp-audio-qa/cluster-retry-parallel_jobs.log) · [Verlust eines Cluster-Workers](out/mcp-audio-qa/cluster-retry-other_worker_loss.log)

Der reguläre Windows-x64-Debug-Build liegt unter [OpenDAW.exe](out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe). Die letzte Überarbeitung betrifft die MCP-Bereitschaftsprobe. [Build des DSP-Pfads](out/mcp-audio-qa/build-delivery.log) · [Abschließender Build](out/mcp-audio-qa/build-mcp-health.log) · [Prüfsummen](out/mcp-audio-qa/delivery-sha256.csv) · [QA-Quelle der Gerätemessung](out/mcp-audio-qa/NeonProbe.h)
