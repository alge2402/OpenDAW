# OpenDAW 1.0.1 · Phase H.1

**Teilabnahme.** Umsetzung und Prüfserie sind abgeschlossen. Der Vierstundenlauf erreichte die volle Messdauer. Seine drei Worker-Fristverletzungen mit zusammen 274 stummgeschalteten Frames halten die DSP-Langzeitfreigabe offen. [Prüfstatus](../out/qa/dsp-h1/validation-status.json) · [Dauerlauf](../out/qa/dsp-h1/runs/release/F-32/soak-240m/continuous-result.json)

Der Windows-x64-Teststand aktiviert den vorhandenen DSP-Pool im geeigneten Song-Loop und begrenzt seine Aufträge an der Loop-Grenze. Die DirectSound-Geräteverwaltung lehnt die auf Windows QA auffälligen kleinen Puffer kontrolliert ab. [Loop-Verarbeitung](Multicore-DSP-Loop-Verarbeitung.md) · [Audio-Timing](Multicore-DSP-Audio-Timing.md)

## F-32 auf Windows QA

| Release, WASAPI 48 kHz / 480 Frames | Dauer | Worker verwendet | Parallele Starts | Callback-P99 | Budgetüberschreitungen | Worker-Fristen |
|---|---:|---:|---:|---:|---:|---:|
| Phase H, AUTO mit Loop | 4 h | 0 | 0 | 12,771 ms | 138.250 | 0 |
| H.1, SERIAL mit Loop | 12 s | 0 | 0 | 8,259 ms | 1 | 0 |
| H.1, AUTO mit Loop | 22 s | 4 | 494.714 | 4,149 ms | 0 | 0 |
| H.1, AUTO mit Loop | 4 h | 4 | 322.472.041 | 3,698 ms | 0 | 3 |

Pilot und Dauerlauf verwenden dasselbe F-32-Projekt und dieselbe Gerätegeometrie mit einem Callback-Budget von 10 ms. Phase H erfasste zeitweise parallele QA-Last, Phase H.1 lief mit einer einzelnen QA-Audioinstanz. WASAPI meldet hier keinen XRun-Zähler. [Phase-H-Langlauf](../out/qa/dsp-h/runs/release/F-32/soak-240m/continuous-result.json) · [SERIAL-Pilot](../out/qa/dsp-h1/runs/release/F-32/pilot-serial-loop/serial-1-result.json) · [AUTO-Pilot](../out/qa/dsp-h1/runs/release/F-32/pilot-auto-loop/auto-1-result.json)

Im ersten Zehn-Minuten-Lauf reagierte der Schutzpfad auf eine Worker-Fristverletzung. Im zweiten Versuch und in den anschließenden 30- und 60-Minuten-Läufen blieben die Callback- und Worker-Fristzähler jeweils bei null. Der anschließende Vierstundenlauf hatte unter 1.440.024 erfassten Callbacks ein Maximum von 9,729 ms. Nach Ende der Loop-Messung erreichte der separate lineare Lauf den automatischen OUT-Stopp genau bei Tick 30.720. Der zentrale Stop des Loops meldete null aktive Noten und null ausstehende Live-MIDI-Ereignisse. [Stufenprotokoll](../out/qa/dsp-h1/soak-stages.json) · [Abschließender OUT-Stopp](../out/qa/dsp-h1/runs/release/F-32/soak-240m/out-stop-result.json)

## QA project B und AUTO

Phase H hat für QA project B Phase 06 die Leistungsgrenze von MANUAL 2 unter Debug und Release bestätigt. AUTO, MANUAL 4 und MANUAL 8 erreichten den vorgesehenen QA-OUT-Punkt. Eine Meldung am Schutzstopp könnte den angeforderten MANUAL-Modus und die gewählte Worker-Anzahl zusammen mit der Fristüberschreitung anzeigen und zur Prüfung der Anzahl anregen. Eine belastbare Empfehlung stützt sich auf wiederholte Läufe desselben Projekts. Der DSP-Monitor zeigt bereits Modus, Pool und Friststatus. Die Engine verwendet die bestehende AUTO-Heuristik und Schutzschwelle sowie den manuell gewählten Wert. [QA project B-Diagnose und F-64](Multicore-DSP-AUTO-Optimierung.md)

In F-64 erreichten MANUAL 6 und MANUAL 8 in Phase H jeweils drei erfolgreiche Kurzläufe, AUTO zwei von drei Läufen im Budget. Die geeignete Worker-Anzahl hängt von Projekt, Gerät und Renderlast ab. [Phase-H-Messreihen](Multicore-DSP-AUTO-Optimierung.md)

## Verifikation und Auslieferung

- [Windows-x64-Debug-Testbuild](../out/qa/dsp-h1/delivery-debug) und [Windows-x64-Release-Testbuild](../out/qa/dsp-h1/delivery-release) mit [Versions-, Quell- und Dateihashes](../out/qa/dsp-h1/build-metadata.json).
- [QA-Projekte](../out/qa/dsp-h1/projects), [Benchmarkmatrix](Multicore-DSP-Benchmarkmatrix.csv) und [Echtzeit-Rohdaten](../out/qa/dsp-h1/runs).
- [Debug-Tests für Loop, GUI und Gerät](../out/qa/dsp-h1/targeted-debug.xml) und [Release-Tests](../out/qa/dsp-h1/targeted-release.xml). Die separaten MIDI-Grenztests stehen im [Debug-JUnit](../out/qa/dsp-h1/midi-debug.xml) und im [Release-JUnit](../out/qa/dsp-h1/midi-release.xml).
- Die zwei geänderten Produktionsdateien und die zwei C++-Testdateien wurden auf `Ubuntu worker` mit GCC 13.3 und Clang 17 übersetzt. Die acht Objektdateien liegen im neu erstellten Verzeichnis unter `/tmp`. [Compilerprotokoll](../out/qa/dsp-h1/linux-compile.txt)
- Die abschließende Integritätsprüfung verglich 2.382 Dateien und 23 Originalprojekte sowie die externe SoundFont-Datei ohne Abweichungen. [Installations- und Plugin-Inventar](../out/qa/dsp-h1/integrity.json) · [Originalprojekte und SoundFont](../out/qa/dsp-h1/project-integrity.json)

## Offene Abnahmen

- Die drei Worker-Fristverletzungen im Vierstundenlauf sowie die Echtzeitgrenzen der Debug-Lastprofile bleiben offen. Die historische GUI-Pause von 1,961 s trat in Phase H.1 in dieser Dauer nicht erneut auf. Die größte gemessene GUI-Lücke betrug 942,4 ms. [Dauerteststatus](../out/qa/dsp-h1/soak-stages.json) · [GUI- und Langzeitstabilität](Multicore-DSP-GUI-Langzeitstabilitaet.md)
- Native Windows-DPI mit 125, 150 und 200 Prozent, Hörprüfung über Massive X, Massive XL, Komplete Kontrol und Maschine 3 sowie der End-to-End-Test in ChatGPT Desktop bleiben offene manuelle Abnahmen. [Abnahme Phase H](Multicore-DSP-Phase-H-Abnahmebericht.md)
- Phase I und J benötigen eine separate Freigabe.

<!-- phase-h1-measured-start -->
## Regression und MCP

| Windows x64 | Bestanden | Fehler | Übersprungen | Beleg |
| --- | --- | --- | --- | --- |
| Debug | 222/222 | 0 | 0 | [JUnit](<../out/qa/dsp-h1/regression-debug/results.xml>) |
| Release | 222/222 | 0 | 0 | [JUnit](<../out/qa/dsp-h1/regression-release/results.xml>) |

Debug meldet 461 Werkzeuge über STDIO und 461 über HTTPS. Namensgleichheit mit Phase H bestätigt. [Katalogprüfung](<../out/qa/dsp-h1/runs/debug/F-16/mcp-catalogues/catalogues.json>)

Release meldet 461 Werkzeuge über STDIO und 461 über HTTPS. Namensgleichheit mit Phase H bestätigt. [Katalogprüfung](<../out/qa/dsp-h1/runs/release/F-16/mcp-catalogues/catalogues.json>)

## Referenzprojekte

| Build | Projekt | Verlauf | Modus | Stoppgrund | Status | Worker-Fristen | Parallele Starts | Beleg |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Debug | A-256 | Loop | AUTO | none | PASS | 0 | 2390228 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/A-256/reference-loop/auto-1-result.json>) |
| Debug | A-256 | OUT | AUTO | out_marker | PASS | 0 | 3196150 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/A-256/reference-out/auto-1-result.json>) |
| Debug | edm | Loop | AUTO | none | PASS | 0 | 125948 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/edm/reference-loop/auto-1-result.json>) |
| Debug | edm | OUT | AUTO | out_marker | PASS | 0 | 1225149 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/edm/reference-out/auto-1-result.json>) |
| Debug | electric | Loop | AUTO | none | PASS | 0 | 125266 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/electric/reference-loop/auto-1-result.json>) |
| Debug | electric | OUT | AUTO | out_marker | PASS | 0 | 1230597 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/electric/reference-out/auto-1-result.json>) |
| Debug | electric | OUT | MANUAL2 | out_marker | OVERLOAD | 1 | 1225325 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/electric/reference-out/manual2-1-result.json>) |
| Debug | electric | OUT | MANUAL4 | out_marker | PASS | 0 | 1230200 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/electric/reference-out/manual4-1-result.json>) |
| Debug | electric | OUT | MANUAL8 | out_marker | PASS | 0 | 1230845 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/electric/reference-out/manual8-1-result.json>) |
| Debug | F-16 | Loop | AUTO | none | PASS | 0 | 126799 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-16/reference-loop/auto-1-result.json>) |
| Debug | F-16 | OUT | AUTO | out_marker | PASS | 0 | 173010 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-16/reference-out/auto-1-result.json>) |
| Debug | F-32 | Loop | AUTO | none | PASS | 0 | 277303 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32/reference-loop/auto-1-result.json>) |
| Debug | F-32 | OUT | AUTO | out_marker | PASS | 0 | 370556 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32/reference-out/auto-1-result.json>) |
| Debug | F-64 | Loop | AUTO | engine_fault | OVERLOAD | 1 | 106 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/reference-loop/auto-1-result.json>) |
| Debug | F-64 | OUT | AUTO | out_marker | OVERLOAD | 1 | 781651 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/reference-out/auto-1-result.json>) |
| Debug | neon | Loop | AUTO | none | PASS | 0 | 105823 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/neon/reference-loop/auto-1-result.json>) |
| Debug | neon | OUT | AUTO | out_marker | PASS | 0 | 1714923 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/neon/reference-out/auto-1-result.json>) |
| Release | A-256 | Loop | AUTO | none | PASS | 0 | 2382223 | [Rohdaten](<../out/qa/dsp-h1/runs/release/A-256/reference-loop/auto-1-result.json>) |
| Release | A-256 | OUT | AUTO | out_marker | PASS | 0 | 3142004 | [Rohdaten](<../out/qa/dsp-h1/runs/release/A-256/reference-out/auto-1-result.json>) |
| Release | edm | Loop | AUTO | none | PASS | 0 | 126083 | [Rohdaten](<../out/qa/dsp-h1/runs/release/edm/reference-loop/auto-1-result.json>) |
| Release | edm | OUT | AUTO | out_marker | PASS | 0 | 1221488 | [Rohdaten](<../out/qa/dsp-h1/runs/release/edm/reference-out/auto-1-result.json>) |
| Release | electric | Loop | AUTO | none | PASS | 0 | 125135 | [Rohdaten](<../out/qa/dsp-h1/runs/release/electric/reference-loop/auto-1-result.json>) |
| Release | electric | OUT | AUTO | out_marker | PASS | 0 | 1229334 | [Rohdaten](<../out/qa/dsp-h1/runs/release/electric/reference-out/auto-1-result.json>) |
| Release | electric | OUT | MANUAL2 | engine_fault | OVERLOAD | 2 | 935249 | [Rohdaten](<../out/qa/dsp-h1/runs/release/electric/reference-out/manual2-1-result.json>) |
| Release | electric | OUT | MANUAL4 | out_marker | PASS | 0 | 1229693 | [Rohdaten](<../out/qa/dsp-h1/runs/release/electric/reference-out/manual4-1-result.json>) |
| Release | electric | OUT | MANUAL8 | out_marker | PASS | 0 | 1229504 | [Rohdaten](<../out/qa/dsp-h1/runs/release/electric/reference-out/manual8-1-result.json>) |
| Release | F-16 | Loop | AUTO | none | PASS | 0 | 123330 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-16/reference-loop/auto-1-result.json>) |
| Release | F-16 | OUT | AUTO | out_marker | PASS | 0 | 166431 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-16/reference-out/auto-1-result.json>) |
| Release | F-32 | Loop | AUTO | none | PASS | 0 | 269079 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32/reference-loop/auto-1-result.json>) |
| Release | F-32 | OUT | AUTO | out_marker | PASS | 0 | 367704 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32/reference-out/auto-1-result.json>) |
| Release | F-64 | Loop | AUTO | none | OVERLOAD | 1 | 575836 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-64/reference-loop/auto-1-result.json>) |
| Release | F-64 | OUT | AUTO | out_marker | PASS | 0 | 769915 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-64/reference-out/auto-1-result.json>) |
| Release | neon | Loop | AUTO | out_marker | EARLY_STOP | 0 | 3628 | [Rohdaten](<../out/qa/dsp-h1/runs/release/neon/reference-loop/auto-1-result.json>) |
| Release | neon | Loop | AUTO | none | PASS | 0 | 106478 | [Rohdaten](<../out/qa/dsp-h1/runs/release/neon/reference-loop-settled/auto-1-result.json>) |
| Release | neon | OUT | AUTO | out_marker | PASS | 0 | 1691183 | [Rohdaten](<../out/qa/dsp-h1/runs/release/neon/reference-out/auto-1-result.json>) |

## F-64 · Wiederholungen im Callback-Budget

| Build | Verlauf | Modus | Ohne Callback- und Worker-Fristverletzung | Beleg |
| --- | --- | --- | --- | --- |
| Debug | Loop | AUTO | 0/3 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/f64-loop-workers>) |
| Debug | Loop | MANUAL6 | 0/3 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/f64-loop-workers>) |
| Debug | Loop | MANUAL8 | 0/3 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/f64-loop-workers>) |
| Debug | Linear | AUTO | 0/3 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/f64-workers>) |
| Debug | Linear | MANUAL6 | 0/3 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/f64-workers>) |
| Debug | Linear | MANUAL8 | 0/3 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/f64-workers>) |
| Debug | Linear, frischer Pool | AUTO | 0/3 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/f64-workers-retry>) |
| Debug | Linear, frischer Pool | MANUAL6 | 0/3 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/f64-workers-retry>) |
| Debug | Linear, frischer Pool | MANUAL8 | 0/3 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-64/f64-workers-retry>) |
| Release | Loop | AUTO | 1/3 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-64/f64-loop-workers>) |
| Release | Loop | MANUAL6 | 3/3 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-64/f64-loop-workers>) |
| Release | Loop | MANUAL8 | 3/3 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-64/f64-loop-workers>) |
| Release | Linear | AUTO | 3/3 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-64/f64-workers>) |
| Release | Linear | MANUAL6 | 3/3 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-64/f64-workers>) |
| Release | Linear | MANUAL8 | 3/3 | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-64/f64-workers>) |
<!-- phase-h1-measured-end -->
