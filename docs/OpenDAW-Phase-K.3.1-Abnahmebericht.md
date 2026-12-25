# OpenDAW 1.0.1 · Abnahme Phase K.3.1

Windows QA bestand die 30-Minuten-EDM-Abnahme mit 48 kHz, 2.048 Frames und AUTO mit vier Workern über Windows Audio Exclusive. Das Original aus der K.3-32er-Stufe bestand am selben Rechner 65 Sekunden mit 480 Frames. 64 unabhängige native Effekte bestanden 65 Sekunden mit 1.024 Frames und MANUAL 4. Die physische Abnahme auf dem Ubuntu worker bleibt wegen seiner Unerreichbarkeit offen.

Bei 32 nativen Effekten erreichten getaktete Windows-Kurzläufe auf Windows QA 3,72 ms p95 für unabhängige Spuren und 4,29 ms für gleichmäßig verteilte Ketten. Mit demselben Effektbestand überschritten Master und Submix die 10-ms-Frist. 64 verteilte Effekte bestanden das dreisekündige Vergleichsfenster bei 1.024 Frames. Die Ergebnisse begründen einen topologieabhängigen Prüfpfad für die Geräteabnahme.

Phase K.3.1 umfasst 46 lauffähige Graphprojekte, sieben musikalische Referenzkopien und zwei aufgrund der Projektgrenze nicht darstellbare Master-Stufen. Die Diagnose zeichnet Koordinatorphasen, Workeraufträge und hostseitige Shared-Memory-Operationen auf. Die Produktversion lautet 1.0.1 und das gespeicherte Projektformat 35. Für VSTi-FX verwendet das Testmaterial Version 0.3.0.

## Geräteabnahme auf Windows QA

| Fall | Konfiguration | Messdauer | Callback-/Worker-Fristverletzungen | Stumme Frames | Maximal |
| --- | --- | ---: | --- | ---: | ---: |
| 16 gleichmäßig verteilt | Windows Audio, 48 kHz, 480 Frames, MANUAL 4 | 65,00 s | 0 / 0 | 0 | 6,044 ms |
| 32 unabhängige Spuren | Windows Audio, 48 kHz, 480 Frames, MANUAL 4 | 65,01 s | 0 / 0 | 0 | 8,041 ms |
| Ursprünglicher K.3-32er-Graph | Windows Audio, 48 kHz, 480 Frames, MANUAL 4 | 65,01 s | 0 / 0 | 0 | 7,328 ms |
| 64 unabhängige Spuren | Windows Audio Exclusive, 48 kHz, 1.024 Frames, MANUAL 4 | 65,01 s | 0 / 0 | 0 | 19,355 ms |
| VSTi-FX EDM nativ | Windows Audio Exclusive, 48 kHz, 1.024 Frames, AUTO mit vier Workern | 65,01 s | 0 / 0 | 0 | 16,674 ms |
| VSTi-FX EDM nativ, erster Langlauf | Windows Audio Exclusive, 48 kHz, 2.048 Frames, AUTO mit vier Workern | 1.800,01 s | 1 / 0 | 0 | 42,723 ms |
| VSTi-FX EDM nativ, ruhige Wiederholung | Windows Audio Exclusive, 48 kHz, 2.048 Frames, AUTO mit vier Workern | 1.800,01 s | 0 / 0 | 0 | 32,696 ms |

Die Treiberschnittstelle dieses Windows-Audio-Backends liefert im Test den Sentinelwert −1 für den Dropout-Zähler. Plugin-Status sowie Callback- und Worker-Fristen wurden zusätzlich erfasst. [Gerätedaten](../out/qa/dsp-k31/windows-k31/qualification/)

Der erste EDM-Langlauf spielte die vollständige Projektkopie im bestehenden Loop 30 Minuten lang ab. Ein Callback überschritt das 42,667-ms-Budget um 56 µs. Bei der strikten Fristabnahme ergibt das FAIL. Die korrespondierenden Worker- und Plugin-Zähler meldeten null Ausfälle. Der Live-Audiopfad blieb während des Fensters aktiv. [Erster EDM-Langlauf](../out/qa/dsp-k31/windows-long/duration/EDM-native-2048-auto-exclusive/device-summary.csv)

Die Wiederholung nach Abschluss der begleitenden QA-Builds und Benchmarks meldete 42.188 Gerätecallbacks, null Fristverletzungen und null stumme Frames. Die 95. und 99. Perzentile der Callback-Zeit lagen bei 23,590 und 24,186 ms. Der Schutzstopp blieb aktiv und löste im Messfenster nicht aus. Die native Projektkopie spielte den gesamten vorhandenen EDM-Loop wiederholt ab. [Ruhiger EDM-Langlauf](../out/qa/dsp-k31/windows-long-quiet/duration/EDM-native-2048-auto-exclusive/device-summary.csv)

## Berichte und Nachweise

- [DSP-Engpassanalyse](OpenDAW-DSP-Engpassanalyse.md) und [Benchmarkmatrix](../out/qa/dsp-k31/Benchmarkmatrix.csv)
- [DSP-Graph-Profiling](OpenDAW-DSP-Graph-Profiling.md), [DSP-Task-Zeitmessungen](../out/qa/dsp-k31/DSP-Task-Zeitmessungen.csv) und [Worker-Auslastung am Audiogerät](../out/qa/dsp-k31/charts/Worker-Auslastung-Geraet.png)
- [Scheduler-Untersuchung](OpenDAW-Scheduler-Optimierung-K.3.1.md) und [Audioprofile](OpenDAW-Empfohlene-Audioprofile.md)
- [Linux-Echtzeitmessung](OpenDAW-Linux-Echtzeitoptimierung.md) und [Regression](OpenDAW-Regression-K.3.1.md)
- [QA-Projekte](../out/qa/dsp-k31/projects/) und [WAV-Dateiliste](../out/qa/dsp-k31/Referenz-WAVs.csv)

## Testbuilds und Dateiintegrität

- [Windows Release](../out/qa/dsp-k31/OpenDAW-1.0.1-K31-Windows-Release.zip) und [Windows Debug](../out/qa/dsp-k31/OpenDAW-1.0.1-K31-Windows-Debug.zip)
- [Linux GCC Release](../out/qa/dsp-k31/OpenDAW-1.0.1-K31-Linux-gcc-Release.tar.gz) und [Linux Clang Release](../out/qa/dsp-k31/OpenDAW-1.0.1-K31-Linux-clang-Release.tar.gz)
- [QA-Projekte als ZIP](../out/qa/dsp-k31/OpenDAW-K31-QA-Projekte.zip) und [SHA-256-Prüfsummen](../out/qa/dsp-k31/SHA256SUMS)

Der Quellabgleich nutzt das K.3-Manifest als Vergleichsbasis. Die Änderungen betreffen das optionale Profiling im OpenDAW-Host, die Zuordnung der Worker-Aufträge sowie die Format-35-Erwartung im DJ-GUI-Test. Die musikalischen Originale wurden als Lesequelle für separate Testkopien verwendet. [Quellcodeabgleich](../out/qa/dsp-k31/Quellcodeabgleich.json)
