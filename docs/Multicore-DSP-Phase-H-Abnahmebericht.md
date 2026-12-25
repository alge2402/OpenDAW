# OpenDAW 1.0.1 · Phase H

<!-- phase-h-current -->
**Teilabnahme. Die automatisierten Phase-H-Reihen sind ausgewertet. Die offenen manuellen Abnahmen stehen unten.**

Auf Windows QA liegen die regulären Windows-x64-Testbuilds für Debug und Release aus demselben Quellmanifest vor. Die isolierte Linux-Kompilierungsprobe war mit GCC und Clang erfolgreich. [Windows-Builds](Multicore-DSP-Debug-Release-Vergleich.md) · [Linux-Vorbereitung](Multicore-DSP-Linux-Vorbereitung.md)

## Prüfbilanz

| Prüfgebiet | Ergebnisstand |
|---|---|
| Windows Debug und Release | Beide Testbuilds erfolgreich erstellt und per SHA-256 identifiziert |
| 222 Regressionen je Konfiguration | Debug 222/222 und Release 222/222 bestanden |
| Belastungsprofile A–H | 36 QA-Projekte geschrieben und erfolgreich wieder eingelesen |
| Eigene VST3-Sammlungen | Zehn VSTi-Synths und 18 VSTi-FX im QA-Katalog und in den Profilen |
| Audiogerät | 112 Wünsche geprüft, 44 exakt vom Gerät übernommene Kombinationen |
| Echtzeit und Offline | Gerätetraces, wiederholte Worker-Vergleiche, WAV- und State-Prüfung |
| QA project B und AUTO | Referenzläufe, Schutzstopps und instrumentierte Knotenmessungen |
| Dauerlauf | F-32 mit Loop und F-16 mit tatsächlicher Worker-Verarbeitung sowie separate OUT-Prüfungen |
| Transport, Lebenszyklus und MCP | Je 120 Transportzyklen, fünf Projekt- und Plugin-Zyklen sowie beide lokalen MCP-Transporte |
| GCC und Clang | Je 10 erfolgreiche Übersetzungseinheiten im Linux-QA-Verzeichnis |

Die Phase-H-Testprofile nutzen eigene OpenDAW-Profile, Projektkopien und private MCP-Kanäle. Die Vorher-Inventur erfasste 85 Module und 2.382 Dateien ohne Lesefehler. Sie umfasst zusätzlich 23 Originalprojekte und die externe SoundFont-Datei. [VST3- und Installationsinventar](../out/qa/dsp-h/sha256-before.json) · [Originalprojekt-Inventar](../out/qa/dsp-h/original-projects-before.json) · [SoundFont-Referenz](../out/qa/dsp-h/soundfont-source.json)

## Grenzen der Teilabnahme

- F-16 lief in Release vier Stunden mit 103.103.119 parallelen Aufgabenstarts und ohne erfasste Audio-Fristverletzung. Im F-32-Vierstundenloop blieb der vorhandene DSP-Pool unbenutzt. Dort wurden 138.250 Callback-Budgetüberschreitungen erfasst. Beide Programme hielten beim separaten OUT-Lauf korrekt an. [Dauertests](Multicore-DSP-Langzeittests.md)
- In beiden Release-Dauerläufen war im GUI-Heartbeat dieselbe Unterbrechung von rund 1,96 s erfasst. Die Windows-Nachrichtenverarbeitung setzte wieder ein. Die Ursache bleibt offen. [GUI-Protokoll](../out/qa/dsp-h/gui-pause-investigation.json)
- DirectSound lieferte bei 48 kHz mit 64 und 128 Frames eine zu schnelle musikalische Zeitbasis. Bei 64 Frames meldete der Treiber zusätzlich in jedem Lauf mehr als 1.500 XRuns. Die Einordnung gilt für den geprüften Windows QA und den Realtek-Treiber. [Gerätedaten](Multicore-DSP-Belastungstests.md)
- QA project B reproduzierte in MANUAL 2 den Schutzstopp im regulären Debug- und Release-Build auch unter reduzierter Hintergrundlast. Die Testbuilds verwenden die vorhandene Schutzschwelle und AUTO-Heuristik. [Worker-Diagnose und Einstellungsvergleich](Multicore-DSP-AUTO-Optimierung.md)

## Noch offene manuelle Abnahmen

| Prüfung | Stand |
|---|---|
| Windows-DPI mit 125, 150 und 200 Prozent | Manuelle Einstellung und Sichtprüfung noch offen. G.2 belegt 100 Prozent bei 96 DPI. |
| Massive X und Massive XL | Factory-Preset-Auswahl im Herstellereditor und anschließende Hörprüfung offen |
| Komplete Kontrol | Auswahl eines Instruments und anschließende Hörprüfung offen |
| Maschine 3 | Auswahl eines Kits oder Instruments und anschließende Hörprüfung offen |
| ChatGPT Desktop | Clientprozesse vorhanden. Der Zugriff auf den nativen Desktop-Client über Computer Use war blockiert. Der End-to-End-Test ist offen. |

[Windows-DPI-Abnahme](Multicore-DSP-Windows-DPI-Abnahme.md) · [Plugin-Lebenszyklus](Multicore-DSP-Plugin-Lebenszyklus.md) · [Abnahme G.2](Multicore-DSP-Phase-G2-Abnahmebericht.md)

## Testmaterial und Messprotokolle

- [Debug-Testbuild](../out/qa/dsp-h/delivery-debug) und [Release-Testbuild](../out/qa/dsp-h/delivery-release) mit [SHA-256 und Build-IDs](../out/qa/dsp-h/build-metadata.json)
- [QA-Projekte und Assets](../out/qa/dsp-h/projects) mit [Belastungsprofilen und Geräteprüfung](Multicore-DSP-Belastungstests.md)
- [Benchmarkmatrix als CSV](Multicore-DSP-Benchmarkmatrix.csv) und [Benchmark-Rohdaten](../out/qa/dsp-h/runs)
- [Referenz-WAVs für Ducking](../out/qa/dsp-h/ducking), [Master- und Stem-Exporte](../out/qa/dsp-h/runs) und [Numerische PCM-Auswertung](../out/qa/dsp-h/offline-analysis)
- [Langzeitmessung](Multicore-DSP-Langzeittests.md), [Spuranzahlen](Multicore-DSP-Maximale-Spuranzahl.md) und [AUTO-/QA project B-Diagnose](Multicore-DSP-AUTO-Optimierung.md)
- [Isolierte Linux-Vorbereitung](Multicore-DSP-Linux-Vorbereitung.md)

Die Programmversion ist 1.0.1. Die Build-Artefakte sind lokale Testbuilds. Phase I und J warten auf eine separate Freigabe.

<!-- phase-h-results-start -->
## Gemessener Stand vom 2026-12-19T14:46:10+01:00

| Build | Bestanden | Gesamt | Fehlgeschlagen | Übersprungen | Nachweis |
| --- | --- | --- | --- | --- | --- |
| Debug | 222 | 222 | 0 | 0 | [JUnit](../out/qa/dsp-h/regression-debug/results.xml) |
| Release | 222 | 222 | 0 | 0 | [JUnit](../out/qa/dsp-h/regression-release/results.xml) |

| Build | Transportzyklen | Projektzyklen | Pluginzyklen | STDIO-Katalog | HTTP-Katalog | MCP erfolgreich | MCP gesamt | OpenCode |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Debug | 120 | 5 | 5 | 461 | 461 | 240 | 240 | beide verbunden |
| Release | 120 | 5 | 5 | 461 | 461 | 240 | 240 | beide verbunden |

| Build | Kapazitätsprojekte | Worker-Kurzläufe | Geräteläufe | Grenzwiederholungen | Vollständige Exportzeilen |
| --- | --- | --- | --- | --- | --- |
| Debug | 36 | 175 | 47 | 42 | 92 |
| Release | 36 | 163 | 44 | 53 | 175 |

Die abschließende SHA-256-Nachprüfung erfasste 2382 unveränderte Dateien, 0 Abweichungen sowie 23 unveränderte Originalprojekte. [Integritätsprotokoll](../out/qa/dsp-h/integrity.json) · [Originalprojekte](../out/qa/dsp-h/project-integrity.json)
<!-- phase-h-results-end -->
