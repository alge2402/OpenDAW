# OpenDAW 1.0.1 · Phase G.2

Windows QA · Windows x64 Debug · 19. Dezember 2026

**Teilabnahme. Der reguläre Windows-Build besteht 222 von 222 Regressionstests.** Die Ergebnisse stammen aus einer zusammenhängenden CTest-Ausführung mit den regulären Debug-Zielen. Offene Abnahmepunkte sind der Echtzeitstopp von QA project B mit MANUAL 2, die höheren Windows-DPI-Stufen sowie die im Plugin-Bericht genannten NI-Befunde. [Windows-Testbuild](../out/qa/dsp-g2/delivery/OpenDAW.exe) · [CTest-JUnit](../out/qa/dsp-g2/regression-final.xml) · [Build-Prüfsummen](../out/qa/dsp-g2/regression-final-build.json)

## Sampler und Freigabe der Plugins

Die 13 Sampler-Fensterfehler aus Phase G.1 blieben in den einzelnen Gegenläufen mit der bisherigen EXE aus. Die alten Protokolle zeigen für alle 13 einen Treffer des Testtreibers auf ein anderes Fenster vor dem ersten Funktionsklick. Der G.2-Treiber überprüft den tatsächlichen Mauszeiger und protokolliert Fenster und Prozess am Zielpunkt. Mit dem regulären G.2-Build bestanden alle 13 Fälle. Die Korrektur betrifft den Testtreiber. Der G.1-Sampler-Stackfix bleibt in Verwendung. [Sampler-GUI-Analyse](Multicore-DSP-Sampler-GUI-Analyse.md)

## Factory-Presets und Zeitbasis des Ducking-Inserts

Zwei Herstellerpresets je Instrument ergaben **20 von 20 bestandene Stichproben**. Jede Probe lieferte hörbare, endliche PCM-Werte, bestätigte dieselbe Preset-ID und gab nach dem Speichern und Wiederherstellen des States samplegenau dieselbe Ausgabe aus. Alle 20 Stopps wurden verarbeitet. Die vollständige Abnahme aus G.1 bleibt die Referenz mit 990 von 990 Fällen. Die reguläre G.2-Änderung liegt im Sampler-Testtreiber. [G.2-Stichproben](../out/qa/dsp-g2/factory/) · [G.1-Presetabnahme](Multicore-DSP-VSTi-Synth-Presetabnahme.csv)

Die ausgerichtete Master-PCM der Ducking-Probe mit OpenDAW QA Sine ist im nativen und isolierten VST3-Pfad bitidentisch. Das gilt sowohl mit Stereo- als auch mit Mono-Ausgang des Instruments. Die rohe Signalstrecke enthält pro Vergleich 261.818 Stereo-Frames. [Stereo nativ](../out/qa/dsp-g2/signal-sine-native-auto/stages.tsv) · [Stereo isoliert](../out/qa/dsp-g2/signal-sine-isolated-auto/stages.tsv) · [Mono nativ](../out/qa/dsp-g2/signal-sine-mono-native-auto/stages.tsv) · [Mono isoliert](../out/qa/dsp-g2/signal-sine-mono-isolated-auto/stages.tsv)

### 64-Takt-EDM-Referenz

Der native SERIAL-Lauf und der isolierte AUTO-Lauf stoppten automatisch am OUT-Marker bei Tick 245.760. Jeder Export enthält 5.585.455 Stereo-Frames bei 48 kHz. Beide Master erreichten denselben Peak von 0,308992 FS und enthielten ausschließlich endliche PCM-Werte. Der isolierte RMS liegt rund 0,000239 % unter dem nativen RMS. Beide Echtzeitläufe meldeten 0 Callback- und 0 Worker-Fristverletzungen. [Nativ SERIAL](../out/qa/dsp-g2/edm-final-native-serial/metrics.json) · [Isoliert AUTO](../out/qa/dsp-g2/edm-final-iso-auto/metrics.json)

Die 14 korrespondierenden Einzelspuren sind über die vollständige Exportlänge im nativen und isolierten Pfad bitidentisch. Die maximale Sampleabweichung im Master beträgt 0,000475325 FS. Die nativen Offline-Master in SERIAL, AUTO, MANUAL 2, MANUAL 4 und MANUAL 8 sind bitidentisch. Echtzeit und OUT-Stopp wurden in nativem SERIAL, nativem AUTO und isoliertem AUTO gemessen. Der gesonderte zentrale Transportstopp bestand im regulären CTest-Lauf für VST3-Instrument und Arpeggiator, jeweils nativ und isoliert. [PCM-Vergleiche](../out/qa/dsp-g2/g2-measurements.json) · [Nativ AUTO](../out/qa/dsp-g2/edm-final-native-auto/metrics.json) · [MANUAL 2](../out/qa/dsp-g2/edm-final-native-manual2/metrics.json) · [MANUAL 4](../out/qa/dsp-g2/edm-final-native-manual4/metrics.json) · [MANUAL 8](../out/qa/dsp-g2/edm-final-native-manual8/metrics.json) · [Transporttests](../out/qa/dsp-g2/regression-final.xml)

### QA project A

Der native AUTO-Lauf mit geöffnetem DSP-Monitor stoppte automatisch bei Tick 368.640 an der aus dem Songinhalt ermittelten OUT-Grenze. Er meldete 0 Callback- und 0 Worker-Fristverletzungen. Der Offline-Export enthielt 8.640.000 Stereo-Frames bei 48 kHz, einen Peak von 0,837535 FS und ausschließlich endliche PCM-Werte. Der PCM-Hash entspricht dem G.1-Export aus der identischen Projektquelle. [Echtzeit- und Exportdaten](../out/qa/dsp-g2/reference-neon-final/metrics.json) · [DSP-Monitor](../out/qa/dsp-g2/reference-neon-final/gui-state.json) · [G.1-Referenz](../out/qa/dsp-g1/reference-neon-final/metrics.json)

### QA project B Phase 06

Der vollständige AUTO-Lauf erreichte OUT bei Tick 491.520 und 232,727 Sekunden Songzeit. Der Stereo-Export enthielt 11.170.909 Frames bei 48 kHz und ausschließlich endliche Werte. Der Peak lag bei 0,83126 FS. Während der Wiedergabe meldete die Messung zwei Callback- und keine Worker-Fristverletzung. P99 der Callbacks lag bei 5,202 ms bei 10 ms Pufferbudget. Der längste Callback dauerte 11,925 ms. [Echtzeit- und Exportdaten](../out/qa/dsp-g2/reference-electric-auto/metrics.json)

Die vier Worker meldeten Echtzeitpriorität. Ihre mittlere Bearbeitungszeit pro Aufgabe lag zwischen 65,8 und 78,8 µs, ihre mittlere Wartezeit bis zur Ausführung zwischen 91,4 und 103,3 µs. Die Dispatch-Phase einschließlich Warten dauerte durchschnittlich 347,5 µs pro Quantum. Die Systemlast lag im Mittel bei 14,1 %, der Testprozess beanspruchte durchschnittlich 1,64 logische Kerne. Slot 64 hatte beim Start und nach dem Stoppen denselben State-Lock-Zähler von 47. Die übrigen Slots blieben bei null. [Worker-Zähler](../out/qa/dsp-g2/reference-electric-auto/dsp-counters-after.json) · [State-Lock vor Start](../out/qa/dsp-g2/reference-electric-auto/plugin-counters-before.json) · [State-Lock nach Stopp](../out/qa/dsp-g2/reference-electric-auto/plugin-counters-after.json) · [Laststichproben](../out/qa/dsp-g2/reference-electric-auto/live-diagnostics.json)

Die Zusatzläufe verwendeten für alle Modi den Anfang derselben Projektkopie bis Takt 64, jeweils frisch geladen und mit 48 kHz, Stereo und 480 Frames je Gerätecallback. Das gemeinsame OUT bei Tick 245.760 wurde nur im Testlauf gesetzt. Zur Kontrolle der Hintergrundlast protokollierte die Prüfung CPU-Stichproben im Fünf-Sekunden-Abstand und die Summen vor und nach Wiedergabe. Die beiden in G.1 versuchsweise seriell zugeteilten Slots 64 und 65 enthalten das Plugin **Massive**. Die G.2-Läufe verwendeten die normale Scheduler-Zuordnung. [G.1-Vergleich](Multicore-DSP-Phase-G1-Abnahmebericht.md) · [G.2-Messdaten](../out/qa/dsp-g2/g2-measurements.json)

| Lauf | Callback-Fristverletzungen | Worker-Fristverletzungen | Callback-P99 | Stopp |
| --- | ---: | ---: | ---: | --- |
| AUTO · vollständiges Projekt | 2 | 0 | 5,202 ms | OUT, Takt 129 |
| AUTO · 64 Takte, Lauf 1 | 4 | 0 | 5,339 ms | OUT, Takt 65 |
| AUTO · 64 Takte, Lauf 2 | 2 | 0 | 5,093 ms | OUT, Takt 65 |
| MANUAL 2 · 64-Takt-Fenster, Lauf 1 | 1 | 3 | 6,550 ms | Engine-Schutzstopp bei Takt 47 |
| MANUAL 2 · 64-Takt-Fenster, Lauf 2 | 1 | 3 | 6,316 ms | Engine-Schutzstopp bei Takt 30 |
| MANUAL 4 · 64 Takte, Lauf 1 | 2 | 0 | 5,238 ms | OUT, Takt 65 |
| MANUAL 4 · 64 Takte, Lauf 2 | 1 | 0 | 5,102 ms | OUT, Takt 65 |
| MANUAL 8 · 64 Takte | 2 | 0 | 5,240 ms | OUT, Takt 65 |

Beim ersten MANUAL-2-Start wies die Bridge die Änderung der OUT-Grenze wegen einer zwischenzeitlich geänderten Projektrevision ab. Dieser Start erzeugte keine Audiomessung. Nach Frischlesen der Revision stoppten zwei MANUAL-2-Messläufe jeweils mit drei Worker-Fristverletzungen und `engine_fault`, bei 84,04 beziehungsweise 53,35 Sekunden Songzeit. Im ersten Lauf bestätigte der Transport den zentralen Stopp und setzte sieben aktive Noten zurück. Das längste Gerätecallback dauerte 18,276 ms im ersten und 21,011 ms im zweiten Lauf. [Abgewiesener Start](../out/qa/dsp-g2/reference-electric-manual2/mcp-writes.ndjson) · [MANUAL 2, Lauf 1](../out/qa/dsp-g2/reference-electric-manual2-retry/metrics.json) · [MANUAL 2, Lauf 2](../out/qa/dsp-g2/reference-electric-manual2-confirm/metrics.json)

In MANUAL 2 warteten Aufgaben im Mittel 179–193 µs bis zur Ausführung. In den MANUAL-4-Läufen lag der höchste Worker-Mittelwert bei 103 µs. Die Dispatch-Phase benötigte im Mittel 487–504 µs pro Quantum mit zwei Workern, gegenüber 343–349 µs mit vier Workern. Die mittlere Systemlast in den beiden fehlgeschlagenen Läufen betrug 14,25 % und 14,89 %. Die State-Lock-Zähler blieben während der Wiedergabe unverändert. Zwei separate Einspur-Messungen der gespeicherten Massive-States ergaben bei 256 Frames je Block Callback-P99 von 0,454 und 0,540 ms. Diese Werte umfassen den gesamten Callback des Einspurprojekts. Der messbare Rückstau mit zwei Workern grenzt das Problem ein. Der Auslöser der einzelnen Spitzen und der Anteil einzelner Plugins bleiben offen. [Messdaten mit Callback- und CPU-Zeitstempeln](../out/qa/dsp-g2/g2-measurements.json) · [Massive-Einspurproben](../out/qa/dsp-g2/electric-slot-timing.log) · [Schutzpfad](../src/engine/AudioEngine.cpp)

Mehrere Gerätecallback-Fristverletzungen in den erfolgreichen Läufen lagen nahe der Wiedergabeaufnahme oder OUT. Die Callback-Zeitstempel und die Worker-Ereignisse stammen aus unterschiedlichen Messpfaden. Der vollständige G.2-Export und der G.1-Export aus derselben Projektquelle haben dieselbe Länge und einen RMS-Unterschied von rund −0,025 %. Die maximale Sampleabweichung liegt bei 0,186 FS. Dem G.1-Export ging ein bei 87,7 Sekunden beendeter Echtzeitlauf mit `engine_fault` voraus. [PCM-Vergleich](../out/qa/dsp-g2/g2-measurements.json) · [G.1-Ausgangslauf](../out/qa/dsp-g1/reference-electric-auto/metrics.json)

## Status der GUI- und NI-Abnahme

Bei tatsächlich gemessenen **100 % Windows-Skalierung** öffneten alle zehn VSTi-Synth-Editoren und alle sieben nativen Oberflächen. Native Titelleisten ließen sich verschieben. In jedem VSTi-Synth-Editor bestätigten reale Mausklicks die Factory-Auswahl, Laden und mindestens eine Regleränderung. Bei den internen Plugin-Faktoren 1,25, 1,50 und 2,00 meldete Windows weiter 96 DPI. Die echten Windows-Stufen **125 %, 150 % und 200 % sind BLOCKED**. Die ursprüngliche Windows-Stufe blieb im gesamten Test unverändert. [Windows-DPI-Abnahme](Multicore-DSP-Windows-DPI-Abnahme.md)

**Battery 4 und Kontakt 8** lieferten mit geladenem Inhalt PCM, das nach dem Wiederöffnen des Testprojekts bitidentisch war. **Massive X, Massive XL, Komplete Kontrol und Maschine 3** initialisierten, öffneten den Editor und stellten ihre State-Datei wieder her. Die Hörprüfung bleibt für diese vier Instrumente ohne manuell ausgewählten Factory-Inhalt **BLOCKED**. Für alle sechs NI-Instrumente ist der vollständige Modulabbau vor Prozessende **PARTIAL**. Die frühere JUCE-Assertion bei `plugins.load_release` blieb im Gesamtlauf und zehn gezielten Wiederholungen aus. [Plugin-Lebenszyklus](Multicore-DSP-Plugin-Lebenszyklus.md) · [Kompatibilitätsmatrix](Multicore-DSP-Plugin-Kompatibilitaetsmatrix.md)

## Build und Linux

Die Windows-EXE meldet die Produkt- und Dateiversion `1.0.1`. Programm, Scanner, MCP-Server, Cluster-Helfer, MP3-Encoder und Lokalisierungen liegen gemeinsam im Debug-Ausgabeordner. Der reguläre Windows-Gesamtlauf dauerte 712,75 Sekunden. [Build-Protokoll](../out/qa/dsp-g2/build.log) · [Windows-Testprotokoll](../out/qa/dsp-g2/regression-final.console.log)

Auf dem Ubuntu worker kompilierte die geänderte Testdatei isoliert mit GCC 13.3 und Clang 17. Der Windows-Testtreiber bleibt durch `JUCE_WINDOWS` abgegrenzt. Clang meldete bereits im eingebundenen SoundFont-Header vorhandene `override`-Warnungen. Die produktive Linux-Installation wurde für diese Prüfung nicht verändert. Die praktische Linux-Abnahme bleibt für den vorgesehenen Zeitpunkt nach Phase H offen. [Linux-Kompilierprotokoll](../out/qa/dsp-g2/linux-validation.txt)

Das Dateiinventar bestätigt 2.382 unveränderte Prüfsummen für die erfassten Plugins, Ressourcen, Produktionsdateien und Projektquellen. Die separat erfassten NI-Testprojektquellen waren ebenfalls unverändert. Die Prüfsummen des ausgelieferten Testsatzes stimmen mit dem regulären 222er-Lauf überein. Phase H wurde nicht begonnen. [Dateiinventar](../out/qa/dsp-g2/integrity.json) · [NI-Projektquellen](../out/qa/dsp-g2/ni-originals-after.json) · [Build-Abgleich](../out/qa/dsp-g2/delivery-final-hashes.json)
