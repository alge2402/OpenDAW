# OpenDAW 1.0.1 · Kontinuierliche Wiedergabe

Der Release-Dauertest verwendet F-32 mit zwölf Audio-Spuren, zwei nativen Samplern, zwei SoundFont-Spuren und 16 VST3-Instanzen. Der Geräteausgang läuft mit 48 kHz und 480 Frames über Shared-WASAPI. OpenDAW spielt im Modus AUTO mit aktiviertem Loop. Der Trace enthält Markierungen für Start und Ende. Die Zeitpunkte nach 30 Minuten, einer Stunde, zwei Stunden und vier Stunden werden innerhalb derselben fortlaufenden Wiedergabe protokolliert. Ein anschließender Durchlauf mit deaktiviertem Loop prüft OUT getrennt. [Projekt](../out/qa/dsp-h/projects/F-32.opendaw) · [Dauertest-Rohdaten](../out/qa/dsp-h/runs/release/F-32/soak-240m) · [Runner](../out/qa/dsp-h/harness.py)

Beim F-32-Loop bereitete AUTO einen Pool mit vier Workern vor. Die Zähler für parallele Starts und verarbeitete Worker-Knoten blieben bei null. Der Echtzeitpfad setzt für den parallelen Quellenpfad `!loop` voraus. Auch in den Loop-Referenzen kann ein vorhandener Pool deshalb unbenutzt bleiben. Die CSV führt die beobachtete Poolgröße und die aus Task-Zählern ermittelte Zahl tatsächlich arbeitender Worker getrennt. [Echtzeit-Dispatch](../src/engine/AudioEngine.cpp) · [F-32-Samples](../out/qa/dsp-h/runs/release/F-32/soak-240m/continuous-samples.ndjson)

Im gepaarten F-32-Kurztest blieb AUTO bei derselben Geräteöffnung eingestellt. Release startete in zwei linearen Durchläufen 220.276 und 221.252 parallele Aufgaben. In den beiden Loop-Durchläufen waren es jeweils null. Die Callback-P99-Spanne lag linear bei 5,986–6,527 ms und mit Loop bei 11,954–14,353 ms, bei einem Budget von 10 ms. Debug zeigte denselben Wechsel der Aufgabenzähler. Diese Messungen trennen den Loop-Pfad vom linearen Multicore-Pfad unter der protokollierten QA-Last. [Release-Wechseltest](../out/qa/dsp-h/runs/release/F-32/loop-pair) · [Debug-Wechseltest](../out/qa/dsp-h/runs/debug/F-32/loop-pair)

Der ergänzende lineare Release-Lauf verwendet F-16 mit sechs Audio-Spuren, einem nativen Sampler, einer SoundFont-Spur und acht VST3-Instrumenten. Der Projektverlauf ist 14.432 Sekunden lang, der Loop ist aus. Die sechs Audio-Spuren streamen dieselbe lange rhythmische Testdatei. Native Instrumente erhalten 18.040 MIDI-Noten über das Arrangement verteilt. Im ersten 30-Sekunden-Sample waren 215.810 parallele Aufgabenstarts erfasst. [Linearer Projektaufbau](../out/qa/dsp-h/projects/linear-fixture.json) · [Linearer F-16-Dauerlauf](../out/qa/dsp-h/runs/release/F-16-linear/soak-linear-240m-retry2)

## Messmethode

Ein Datensatz alle 15 Sekunden enthält Arbeitsspeicher, Prozess- und System-CPU-Zähler, Prozessbaum, Threads, Handles, Callback- und Worker-Statistik und gemessene MCP-Antwortzeiten. Ein Hintergrund-Sampler erhebt Windows-Prozessorwerte ungefähr einmal pro Minute. Die WMI-ACPI-Schnittstelle meldete bis zum ersten Zwischenstand keine Temperaturzonen. Die GUI wird am jeweiligen Meilenstein über einen Message-Thread-Heartbeat geprüft. Das Laufprotokoll führt die parallelen Regressions- und QA-Aktivitäten auf dem Host. [Hostaktivität](../out/qa/dsp-h/host-activity.log) · [15-Sekunden-Samples](../out/qa/dsp-h/runs/release/F-32/soak-240m/continuous-samples.ndjson) · [Hardware-Samples](../out/qa/dsp-h/runs/release/F-32/soak-240m/hardware.ndjson)

Die maximale QA-Heartbeat-Lücke lag im F-32-Loop und im linearen Release-Lauf jeweils bei 1,961 s. Um 11:12:41 Uhr Ortszeit fiel die Zahl der gezählten benutzerdefinierten Windows-Nachrichten in beiden gleichzeitig laufenden QA-Fenstern von mehreren hundert auf jeweils eine pro Sekunde. Die Verarbeitung kehrte in beiden Fenstern auf das vorherige Niveau zurück. Die benachbarten F-16-Samples meldeten null Audio-Fristverletzungen. Die übereinstimmenden Zeitpunkte und Heartbeat-Werte belegen eine gemeinsame Unterbrechung der beiden QA-GUI-Schleifen. Die Protokolle erlauben keine eindeutige Ursachenzuordnung. [Windows-Nachrichten und zeitnahe Audio-Samples](../out/qa/dsp-h/gui-pause-investigation.json)

Nach 18 Minuten spielte F-32 mit null Worker-Fristverletzungen. Seit dem Start waren 374 Callback-Budgetüberschreitungen erfasst. Der private Speicher lag am ersten 15-Sekunden-Sample bei rund 2.299 MiB und nach 18 Minuten bei rund 2.307 MiB. Der WASAPI-Treiber meldet keine tatsächlichen XRuns. Diese frühen Werte bewerten den ersten Abschnitt des laufenden Tests. [15-Sekunden-Samples](../out/qa/dsp-h/runs/release/F-32/soak-240m/continuous-samples.ndjson)

Die optionale Achtstundenprüfung wurde angesichts der erfassten Callback-Budgetüberschreitungen im F-32-Loop ausgelassen.

QA project A, QA project B Phase 06, das EDM-QA-Projekt und der große SoundFont werden als eigene QA-Snapshots geführt. Dauerwerte werden der tatsächlich laufenden Projekt- und Gerätekombination zugeordnet. [QA-Projekte](../out/qa/dsp-h/projects)

<!-- phase-h-results-start -->
## Messstand der Zeitmarken

| Soll | Ist, s | Callback-Fristen | Worker-Fristen | Parallele Starts | Privat, MiB | Threads | Handles | Max. GUI-Pause, ms |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 30 min | 1800,01 | 4335 | 0 | 0 | 2308,0 | 154 | 2690 | 41,1 |
| 60 min | 3600,00 | 27529 | 0 | 0 | 2307,7 | 153 | 2678 | 41,1 |
| 120 min | 7200,01 | 119906 | 0 | 0 | 2308,0 | 153 | 2668 | 47,4 |
| 240 min | 14400,00 | 138250 | 0 | 0 | 2308,0 | 153 | 2668 | 1961,0 |

Die vollständige Trace-Auswertung umfasst 1.431.873 Callbacks. P50, P95 und P99 lagen bei 7417, 10824 und 12771 µs. Das Maximum lag bei 24425 µs. Der separate Prüflauf meldete als Stoppgrund `out_marker`. Im separaten Lauf lagen 1 Callback-Budgetüberschreitungen und 0 Worker-Fristverletzungen vor.

Der letzte verfügbare Sample-Zeitpunkt liegt bei 239,75 Minuten. Min./Median/Max. des privaten Speichers ab Minute fünf liegen bei 2304,0, 2307,8 und 2308,2 MiB. Die 2.640 gemessenen MCP-Aufrufe lagen bei median 5,59 ms und maximal 31,56 ms.

| Projekt | Dauer, s | Verlauf | Callback-Fristen | Worker-Fristen | Separater OUT-Lauf | Beleg |
| --- | --- | --- | --- | --- | --- | --- |
| C-16 | 1800,01 | Dauer erreicht | 39362 | 0 | out_marker | [Rohdaten](../out/qa/dsp-h/runs/release/C-16/soak-30m/continuous-result.json) |
| neon | 1800,00 | Dauer erreicht | 0 | 0 | out_marker | [Rohdaten](../out/qa/dsp-h/runs/release/neon/soak-30m-retry2/continuous-result.json) |
| edm | 1800,02 | Dauer erreicht | 0 | 0 | out_marker | [Rohdaten](../out/qa/dsp-h/runs/release/edm/soak-30m/continuous-result.json) |
| electric | 1800,00 | Dauer erreicht | 48538 | 0 | out_marker | [Rohdaten](../out/qa/dsp-h/runs/release/electric/soak-30m/continuous-result.json) |

Im linearen F-16-Fall (Release) sind nach 239,75 Minuten 102.996.759 gestartete parallele Aufgaben erfasst. Die Engine meldete 4 Pool-Worker und 0 Worker-Fristverletzungen. Der private Speicher lag ab Minute fünf bei 1928,1 bis 1931,8 MiB. [Lineare Dauerlauf-Rohdaten](../out/qa/dsp-h/runs/release/F-16-linear/soak-linear-240m-retry2)

Im linearen F-16-Fall (Debug) sind nach 29,75 Minuten 12.864.977 gestartete parallele Aufgaben erfasst. Die Engine meldete 4 Pool-Worker und 0 Worker-Fristverletzungen. Der private Speicher lag ab Minute fünf bei 1976,9 bis 1979,4 MiB. [Lineare Dauerlauf-Rohdaten](../out/qa/dsp-h/runs/debug/F-16-linear/soak-linear-30m)

| Build | Soll, min | Ist, s | Parallele Starts | Worker-Fristen | Callback-Fristen | Privat, MiB | Threads | Handles | Max. GUI-Pause, ms | Beleg |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Release | 30 | 1800,00 | 12.950.108 | 0 | 0 | 1931,2 | 119 | 2413 | 48,7 | [Rohdaten](../out/qa/dsp-h/runs/release/F-16-linear/soak-linear-240m-retry2) |
| Release | 60 | 3600,02 | 25.907.224 | 0 | 0 | 1930,8 | 119 | 2404 | 48,7 | [Rohdaten](../out/qa/dsp-h/runs/release/F-16-linear/soak-linear-240m-retry2) |
| Release | 120 | 7200,01 | 51.784.878 | 0 | 0 | 1931,2 | 119 | 2399 | 1961,2 | [Rohdaten](../out/qa/dsp-h/runs/release/F-16-linear/soak-linear-240m-retry2) |
| Release | 240 | 14400,02 | 103.103.119 | 0 | 0 | 1931,3 | 119 | 2423 | 1961,2 | [Rohdaten](../out/qa/dsp-h/runs/release/F-16-linear/soak-linear-240m-retry2) |
| Debug | 30 | 1800,00 | 12.973.647 | 0 | 0 | 1979,4 | 119 | 2420 | 106,7 | [Rohdaten](../out/qa/dsp-h/runs/debug/F-16-linear/soak-linear-30m) |

| Build | P50, µs | P95, µs | P99, µs | Max., µs | MCP-Max., ms | OpenDAW-Kerne | System-CPU, % | Separater OUT-Lauf |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Release | 1414 | 2019 | 2294 | 7337 | 32,51 | 0,81 | 25,70 | out_marker |
| Debug | 2101 | 2700 | 3058 | 7993 | 51,43 | 1,59 | 34,14 | out_marker |
<!-- phase-h-results-end -->
