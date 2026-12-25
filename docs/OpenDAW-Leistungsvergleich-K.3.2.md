# Leistungsvergleich · OpenDAW 1.0.1 · K.3.2

Die physische Vergleichsmessung verwendet Windows QA, das Realtek-Ausgabegerät mit WASAPI und 48 kHz. Die Tests protokollieren die tatsächlich geöffneten Geräteparameter, jede gemessene Callback-Dauer, das Minimum aktiver Worker, die internen Worker-Fristen und erzwungene Stummframes. Ein negativer Treiber-Dropoutwert bedeutet, dass der Treiber für diesen Lauf keinen Zähler liefert.

| 64er-Submix, Original-QA-Datei | Frames | Modus | Zeitfenster | Gerätefristen verfehlt | Worker-Fristen verfehlt | Maximalzeit |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| K.3.1 nativ | 2.048 | MANUAL 4 | 15 s | 273 von 279 | 0 | 68,545 ms |
| K.3.2, 64-Frame-Quantum, nativ | 2.048 | MANUAL 4 | 15 s | 0 von 352 | 2, mit Schutzstopp | 38,408 ms |
| K.3.2, 256-Frame-Quantum, nativ | 2.048 | MANUAL 4 | 15 s | 0 von 352 | 0 | 33,248 ms |
| K.3.2, 256-Frame-Quantum, nativ | 2.048 | AUTO | 65 s | 0 von 1.524 | 0 | 37,260 ms |
| K.3.2, 256-Frame-Quantum, nativ | 1.024 | MANUAL 4 | 15 s | 0 von 704 | 0 | 18,499 ms |
| K.3.2, 256-Frame-Quantum, isoliert | 2.048 | MANUAL 4 | 65 s | 0 von 1.524 | 0 | 8,177 ms |
| K.3.2, 256-Frame-Quantum, isoliert | 2.048 | MANUAL 4 | 600 s | 0 von 14.063 | 0 | 10,354 ms |

Die Callback-Budgets betragen bei 480, 1.024 und 2.048 Frames 10,000 ms, 21,333 ms und 42,667 ms. Der kürzere Worker-Zeitrahmen lässt Raum für die restliche Arbeit des Audio-Threads. Der native MANUAL-4-Lauf bei 2.048 Frames hatte im 65-Sekunden-Eingangstor eine interne Fristverletzung und 256 Stummframes. Der separate native AUTO-Dauerlauf wurde nach 6,4 Sekunden aus demselben Grund abgebrochen. [Abnahmeprotokoll der Dauerläufe](../out/qa/dsp-k32/Langzeit-Abnahme.jsonl)

Im direkten 15-Sekunden-Vergleich des 64er-Submix bei 2.048 Frames sank p95 nativ von 58,419 auf 31,713 ms und isoliert von 11,769 auf 6,931 ms. Für 64 unabhängige Effekte bei 1.024 Frames liegt p95 im K.3.1-Kurzlauf bei 11,106 ms und in der K.3.2-Kontrolle bei 10,988 ms. Beide Läufe bestanden. Die längere K.3.2-Kontrolle verzeichnete eine höhere maximale Callback-Zeit. Eine höhere Leistungsreserve für den unabhängigen 64er-Graph ist damit offen. [Callback-Perzentile](../out/qa/dsp-k32/Benchmarkmatrix.csv)

| Kontrolle, 65 Sekunden | Frames | Modus | Maximalzeit | Ergebnis |
| --- | ---: | --- | ---: | --- |
| 16 unabhängige Effekte, nativ | 480 | MANUAL 4 | 4,613 ms | PASS, 6.501 Callbacks |
| 32 unabhängige Effekte, nativ | 480 | MANUAL 4 | 6,563 ms | PASS, 6.502 Callbacks |
| 64 unabhängige Effekte, nativ | 1.024 | MANUAL 4 | 19,867 ms | PASS, 3.047 Callbacks |
| 32 Master-Inserts, nativ | 1.024 | SERIAL | 22,000 ms | FAIL, eine Gerätefrist in 3.047 Callbacks |
| 32 Master-Inserts, nativ | 2.048 | SERIAL | 33,499 ms | PASS, 1.523 Callbacks |

Die 32 unabhängigen nativen Effekte bestanden bei 480 Frames und MANUAL 4 auch zehn Minuten. Die 60.001 erfassten Callbacks blieben innerhalb der Gerätefrist. Alle vier Worker blieben aktiv und jeder erledigte mindestens 3.491.687 Aufträge. Die maximale Callback-Dauer betrug 8,224 ms. [Dauerlauf 32 unabhängiger Effekte](../out/qa/dsp-k32/windows-long/independent32/device/K3.1-06-independent-native-480-4-shared/device-summary.csv) · [Rohdatenabgleich](../out/qa/dsp-k32/Langzeit-Rohdatenabgleich.csv)

Die Matrix führt die synthetischen getakteten Graph-Läufe und physischen Geräteläufe getrennt auf. Für 64 alleinige Master-Inserts gilt die Projektgrenze von 32. Die QA-Quellprojekte erfassen die Inserts je Spur und Bus sowie die tatsächlich dargestellten Topologien. [Benchmarkmatrix](../out/qa/dsp-k32/Benchmarkmatrix.csv) · [Graphmatrix und QA-Projekte](../out/qa/dsp-k32/projects/Graphmatrix.csv)

Die seriellen Fälle mit 16 und 32 Inserts verwenden je eine lange Spurkette. Der 64er-Fall verwendet zwei Ketten mit je 32 Inserts, weil dieselbe Kettenlänge pro Spur gilt. Das gemischte Routing kombiniert direkte Spuren, drei Submix-Busse und eine Masterkette. Das frühe native Abbruchprotokoll enthält 150 Callback-Zeitzeilen für 151 gezählte Callbacks. Die Abnahme dieses Laufs basiert auf den erfassten Worker-Frist- und Stummzählern. Der finale QA-Host leert den Zeitpuffer vor einem solchen Abbruch.

Das getaktete Ein-Sekunden-Screening erfasste alle 252 darstellbaren Kombinationen. Die 21 Fälle ohne Ausgangssignal im ersten Fenster wurden mit einem Ziel von fünf Sekunden wiederholt. Mit diesen Wiederholungen umfasst die Matrix 219 bestandene und 33 fehlgeschlagene Kurzläufe. Der native 64er-Submix bestand bei 2.048 Frames in AUTO und allen vier MANUAL-Modi. Bei 1.024 Frames bestanden MANUAL 2, 4 und 6. Bei 480 Frames scheiterten alle sechs Modi. Mehrere Wiederholungen endeten vor dem Fünf-Sekunden-Ziel nach einer DSP-Fristverletzung und einem Schutzstopp. Die physischen 15-, 65- und 600-Sekunden-Messungen des 64er-Submix sind eigene Läufe. Die 18 Kombinationen für eine einzelne Kette mit 64 Master-Inserts sind als `UNSUPPORTED_CAPACITY` erfasst. Die Matrix endet bei 64 Effekten. [Vollständigkeit der Matrix](../out/qa/dsp-k32/Benchmarkmatrix-Vollstaendigkeit.json)

Das 75-Sekunden-Eingangstor für den kombinierten Dauerlauf bei 2.048 Frames bestand mit 1.759 physisch erfassten Callbacks und vier aktiven Workern. Die Messung erfasste 18 Loop-Umschläge und eine automatisierte Lautstärke von 0,389 bis 0,800 auf dem Bus. Drei Worker-Aufträge überlappten zeitlich. Jeder Worker erledigte mindestens 5.735 Aufträge. [Eingangstor mit Automations- und Worker-Zählern](../out/qa/dsp-k32/windows-duration-probes/device/K3.2-16-automation-loop-native-2048-4-exclusive/physical-progress.csv)

Das native EDM-Projekt bestand bei 1.024 Frames und AUTO 30 Minuten mit 84.376 erfassten Callbacks. Es gab weder Geräte- oder Worker-Fristverletzungen noch Stummframes oder einen Schutzstopp. Vier Worker blieben aktiv. Die maximale Callback-Dauer betrug 19,805 ms. Der größte Abstand zwischen zwei Callbacks betrug 25,743 ms. [EDM-Dauerlauf bei 1.024 Frames](../out/qa/dsp-k32/windows-long/edm/device/EDM-native-1024-auto-exclusive/device-summary.csv)

## Gemischter Release-Dauerlauf

`K3.2-16-automation-loop` kombiniert direkte Spuren, Submix- und Master-Inserts, eine stumme Zuspielspur und einen automatisierten Bus. Die Release-Engine lief im QA-Host über das physische Realtek-Gerät mit 48 kHz, 2.048 Frames und MANUAL 4 in nativer VST3-Ausführung. Die Prüfpunkte gehören zu einem durchgehenden Lauf. Die Tabelle nennt die kleinste kumulierte Auftragszahl unter den vier Workern.

| Prüfpunkt | Laufzeit | Callbacks | Gezählte Loop-Umschläge | Mindestzahl Aufträge je Worker | Größte Callback-Lücke |
| --- | ---: | ---: | ---: | ---: | ---: |
| Gemischtes Routing | 30 min | 42.188 | 449 | 113.166 | 47,015 ms |
| Automation und Loop | 60 min | 84.376 | 900 | 228.420 | 47,323 ms |
| Multicore-DSP | 120 min | 168.751 | 1.800 | 458.186 | 47,323 ms |
| Release-Konfiguration | 240 min | 337.501 | 3.600 | 904.838 | 47,323 ms |

Über alle 240 Minuten erfasste der Host null Geräte- und Worker-Fristverletzungen, null erzwungene Stummframes, null Schutzstopps und null verlorene Telemetriedaten. Alle vier Worker blieben aktiv. Bis zu drei Aufträge überlappten zeitlich. Die automatisierte Buslautstärke bewegte sich von 0,352 bis 0,800. Die höchste Callback-Dauer betrug 25,865 ms bei einem Budget von 42,667 ms. [Fortlaufende physische Messwerte](../out/qa/dsp-k32/windows-long/combined/device/K3.2-16-automation-loop-native-2048-4-exclusive/physical-progress.csv) · [Geräteprotokoll](../out/qa/dsp-k32/windows-long/combined/device/K3.2-16-automation-loop-native-2048-4-exclusive/device-summary.csv) · [Rohdatenabgleich](../out/qa/dsp-k32/Langzeit-Rohdatenabgleich.csv)

## Ubuntu Hyper-V

Die VM prüfte fünf native Graphen mit MANUAL 4 ohne physisches Audioausgabegerät. Bei 480 Frames bestanden die unabhängigen 16er- und 32er-Graphen je 801 getaktete Callbacks. Die Maxima lagen bei 6,098 und 6,327 ms. Bei 2.048 Frames scheiterten die drei 64er-Graphen für unabhängige Spuren, Submix und gemischtes Routing. Sie meldeten drei, zwei und zwei interne Fristverletzungen. Diese Ergebnisse beschreiben den getakteten Graph-Host unter Hyper-V. [VM-Messdaten](../out/qa/dsp-k32/vm-gcc-release/trial)
