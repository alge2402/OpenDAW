# OpenDAW 1.0.1 · AUTO-Worker und QA project B

AUTO verwendet die dem Prozess verfügbaren logischen Prozessoren und Prozessgruppen, die Zahl physischer Kerne, die Knotenzahl, die DSP-Lastklassen und das aus Samplerate und Frames abgeleitete Callback-Budget. Es schätzt die nutzbare Breite aus der Anzahl parallel verarbeitbarer Quellen und Effekte. Die tatsächlichen Gruppen und seriellen Abhängigkeiten bestimmt der Scheduler aus dem Graphen. Ein zeitgewichteter kritischer Pfad fließt derzeit nicht in die Worker-Auswahl ein. Für kleine oder kurz getaktete Workloads kann AUTO die Worker-Verarbeitung abschalten. Offline gelten andere Grenzen und Schwellwerte. [Auswahlregeln](../src/engine/DspConfiguration.cpp) · [Graph](../src/engine/PluginGraph.cpp) · [Scheduler](../src/engine/DspScheduler.cpp)

| Pilot | DSP-Modus | Aktive Worker | Callback-P99, µs |
|---|---|---:|---:|
| Debug A-8 | SERIAL | 0 | 645 |
| Debug A-8 | AUTO | 0 | 691 |
| Release F-32 | AUTO | 4 | 3494 |

Die Pilotwerte decken zwei voneinander getrennte Workloads ab. Die wiederholten Vergleiche der Worker-Modi benutzen je Projekt denselben Graphen, dieselbe Geräteöffnung und dieselbe Messdauer. Ein niedriger P99 alleine genügt bei Worker- oder Callback-Fristverletzungen nicht für eine Einstellungsempfehlung. [Messmatrix](Multicore-DSP-Benchmarkmatrix.csv)

## QA project B · MANUAL 2

In G.2 beendete OpenDAW die Wiedergabe in MANUAL 2 nach 84,04 beziehungsweise 53,35 Sekunden mit je drei Worker-Fristverletzungen. AUTO, MANUAL 4 und MANUAL 8 erreichten OUT ohne Worker-Fristverletzung. Die durchschnittliche Worker-Wartezeit lag im beobachteten G.2-Pfad bei rund 179–193 µs mit zwei Workern und rund 100–103 µs mit vier Workern. Die Persistenz der Deadline-Schutzfunktion ist Teil der Phase-H-Regression. [Messungen und G.2-Fazit](Multicore-DSP-Phase-G2-Abnahmebericht.md)

Für die Phase-H-Zuordnung erfasst ein separater QA-Link Arbeitszeit pro Worker-Knoten, Wartezeit von der Job-Einreichung bis zum Start sowie die Laufzeit des nativen `processBlock()` pro Plugin-Slot. Hinzu kommen originale Engine-Telemetrie, State-Lock-Zähler, Graphabhängigkeiten und Hintergrundlast. Die Summe zeitgewichteter Worker-Knoten auf einem Abhängigkeitspfad erfasst nur den instrumentierten Anteil. Sie unterschätzt einen Pfad mit zusätzlicher serieller Arbeit und erlaubt allein keine Aussage zur Ursache eines konkreten Stopps. [Instrumentierung](../out/qa/dsp-h/PhaseHTaskProbe.h) · [Graph- und Task-Auswertung](../out/qa/dsp-h/task-profile-summary.json)

Der instrumentierte Debug-Pilot in MANUAL 2 stoppte unter paralleler QA-Last nach 5,83 Sekunden Songzeit wegen `engine_fault`. Im Ausschnitt lagen zwei Worker-Fristverletzungen und vier überfällige Einzelaufgaben vor. Deren Wartezeiten lagen bei 0,497–0,626 ms, die gemessene Verarbeitung bei 0,092–0,239 ms. Beide Worker führten rund 33.000 Aufgaben aus. Die State-Lock- und JUCE-Lock-Zähler der 14 Plugin-Slots blieben bei null. Die Systemlast lag in diesem Ausschnitt bei 48,8 Prozent. In den Referenzläufen mit und ohne Profiling liegt QA-OUT nach 64 Takten bei 116,364 Sekunden Songzeit. Die gesonderte Langzeitreferenz und die Offline-Exporte verwenden das gespeicherte OUT nach 128 Takten. [Instrumentierter Pilot](../out/qa/dsp-h/runs/debug/electric/profile-pilot) · [Langzeitreferenz](Multicore-DSP-Langzeittests.md)

Der vollständige Electric-Debug-Graph enthält 56 Knoten in sieben Abhängigkeitsgruppen, davon 14 parallel nutzbare Instrument-Knoten. Der längste Pfad nach mittlerer gemessener Worker-Arbeit führte in den vier instrumentierten Debug-Referenzen unter paralleler QA-Last über Absynth 6 in Slot 46. Sein erfasster Worker-Anteil lag je nach Modus bei 170–219 µs. Die Worker-Dispatch-Abschnitte beanspruchten insgesamt rund 75–80 Prozent der im Gerätetrace summierten Callback-Zeit. Das schließt die Wartezeit auf die Jobs ein. [Graph, Aufgaben und Callback-Summen](../out/qa/dsp-h/task-profile-summary.json)

```mermaid
flowchart LR
    M["MIDI-Quelle 30"] --> V["Absynth 6 · Knoten 31"]
    V --> T["Spurausgang 32"]
    T --> SI["Submix-Eingang 50"]
    SI --> SO["Bus-Ausgang 51"]
    SO --> MI["Master-Eingang 54"]
    MI --> MO["Master-Ausgang 55"]
```

In MANUAL 2 wartete eine überfällige Aufgabe des Slots 49 rund 1,449 ms auf ihren Start und lief danach rund 0,133 ms. Weitere verspätete Aufgaben betrafen unterschiedliche Slots. Die State-Lock-Zähler stiegen in diesen vier Debug-Referenzmessungen um null. Die Messung spricht für knappe Dispatch-Reserve bei zwei Workern unter der anliegenden Last. Die genaue Zuordnung von OS-Descheduling und nativer Plugin-Rechenzeit erfordert zusätzliche CPU-Ablaufdaten. [Debug-Referenzprofile](../out/qa/dsp-h/runs/debug/electric/profile-background-retry2)

In den regulären Referenzläufen ohne parallele Phase-H-Audiotests stoppte MANUAL 2 bei 56,20 s Songzeit in Debug und 75,11 s in Release. Beide Läufe erfassten zwei Worker-Fristverletzungen. Die mittlere Systemlast lag bei 14,43 und 13,32 Prozent. AUTO, MANUAL 4 und MANUAL 8 erreichten QA-OUT in beiden Builds ohne Worker-Fristverletzung. Release MANUAL 4 hielt in der regulären Referenz zusätzlich das Callback-Budget durchgehend ein. [Reguläre Debug-Referenz](../out/qa/dsp-h/runs/debug/electric/reference) · [Reguläre Release-Referenz](../out/qa/dsp-h/runs/release/electric/reference)

In den instrumentierten Referenzen unter dieser geringeren Last erreichte MANUAL 2 QA-OUT jeweils mit einer Worker-Fristverletzung. Die mittlere Job-Wartezeit lag pro Worker bei 190–195 µs in Debug und 142–151 µs in Release. Mit vier Workern lagen die Mittel bei 91–103 µs beziehungsweise 66–70 µs. Zwei verspätete Release-Jobs in MANUAL 2 warteten 413 und 459 µs und arbeiteten 127 und 140 µs. In allen acht instrumentierten Referenzläufen blieb der native State-Lock-Zähler bei null. MANUAL 2 erhält für QA project B keine Stabilitätsfreigabe. [Instrumentierte Debug-Referenz](../out/qa/dsp-h/runs/debug/electric/profile-electric) · [Instrumentierte Release-Referenz](../out/qa/dsp-h/runs/release/electric/profile-electric)

Die regulären Windows-Testbuilds behalten die bestehende AUTO-Auswahl. In den C-16-Geräteläufen bei 48 kHz und 256 Frames hielt AUTO das 5,33-ms-Budget in beiden Wiederholungen und beiden Builds ein. MANUAL 8 verringerte in Release den P99 von 2,206–2,234 ms auf 1,668–1,767 ms. Debug meldete mit acht Workern je eine Budgetüberschreitung. Bei 96 kHz und 512 Frames meldete Debug in AUTO je eine Worker-Fristverletzung und in MANUAL 4 keine, obwohl beide Einstellungen vier Worker verwendeten. Die Unterschiede zwischen gleich großen Pools und die wechselnden Ausreißer geben keine belastbare Grundlage für eine allgemeine Erhöhung der Workerzahl. [Geräteläufe](Multicore-DSP-Belastungstests.md) · [Benchmarkmatrix](Multicore-DSP-Benchmarkmatrix.csv)

In den beiden Release-Offlinerunden für C-16 sank der Median der Renderzeit von 5,26 s in AUTO auf 3,51 s mit 16 Workern. Die durchschnittliche Hostlast stieg dabei im Mittel der beiden Runden von etwa 3,86 auf 7,33 logische Kerne. Im reinen Audioprojekt A-128 lag AUTO bei 4,73 s mit null Workern und MANUAL 16 bei 5,40 s. Bei den nativen D-16-Instrumenten lagen AUTO und MANUAL 16 nur 0,04 s auseinander. Die Zeitersparnis des größeren Pools bei C-16 hat damit einen eigenen CPU-Preis und lässt sich nicht auf Audio- oder VST3-Profile übertragen. [Offline-Rohdaten](../out/qa/dsp-h/runs/release) · [Benchmarkmatrix](Multicore-DSP-Benchmarkmatrix.csv)

<!-- phase-h-results-start -->
## Wiederholte Worker-Vergleiche

| Build | Projekt | Niedrigster Median-P99 | P99, µs | Spanne, µs | AUTO-P99, µs | Geringste Hostlast bis 5 % über dem besten P99 |
| --- | --- | --- | --- | --- | --- | --- |
| Debug | A-128 | SERIAL | 4013,5 | 3916–4111 | 4458,0 (4/4 Worker) | SERIAL (0,48 Kerne) |
| Debug | A-8 | AUTO | 624,0 | 619–629 | 624,0 (0/0 Worker) | AUTO (0,24 Kerne) |
| Debug | B-16 | MANUAL 16 | 2323,0 | 2306–2340 | 2937,5 (4/4 Worker) | MANUAL 12 (1,17 Kerne) |
| Debug | C-16 | MANUAL 16 | 2952,5 | 2922–2983 | 4643,0 (4/4 Worker) | MANUAL 16 (1,33 Kerne) |
| Debug | D-16 | keine stabile Wiederholung | – | – | – | – |
| Debug | F-32 | keine stabile Wiederholung | – | – | – | – |
| Debug | G-32 | keine stabile Wiederholung | – | – | – | – |
| Debug | H-16 | MANUAL 8 | 2355,5 | 2323–2388 | 2489,5 (4/4 Worker) | MANUAL 4 (0,64 Kerne) |
| Release | A-128 | MANUAL 16 | 3809,0 | 3786–3832 | 4035,5 (4/4 Worker) | SERIAL (0,40 Kerne) |
| Release | A-8 | SERIAL | 525,0 | 516–534 | 525,5 (0/0 Worker) | SERIAL (0,13 Kerne) |
| Release | B-16 | MANUAL 12 | 1220,5 | 1207–1234 | 1273,5 (4/4 Worker) | MANUAL 4 (0,34 Kerne) |
| Release | C-16 | MANUAL 16 | 2773,5 | 2741–2806 | 5046,0 (4/4 Worker) | MANUAL 16 (2,23 Kerne) |
| Release | D-16 | MANUAL 16 | 2283,5 | 2241–2326 | 3010,5 (4/4 Worker) | MANUAL 12 (1,24 Kerne) |
| Release | F-32 | MANUAL 12 | 3420,0 | 3276–3564 | 4492,5 (4/4 Worker) | MANUAL 20 (1,77 Kerne) |
| Release | G-32 | MANUAL 20 | 7016,0 | 7006–7026 | 8721,0 (4/4 Worker) | MANUAL 20 (1,73 Kerne) |
| Release | H-16 | AUTO | 2031,5 | 2016–2047 | 2031,5 (4/4 Worker) | AUTO (0,52 Kerne) |

## Wiederholte Offline-Vergleiche

| Build | Projekt | Pfad | Kürzester Median | Aktive Worker | Renderzeit, s | Faktor ggü. SERIAL | Host-CPU, Kerne |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Debug | A-128 | nativ | AUTO | 0/0 | 7,237 | 1,01 | 1,50 |
| Debug | B-16 | nativ | MANUAL 16 | 16/16 | 4,554 | 2,41 | 3,94 |
| Debug | C-16 | nativ | MANUAL 16 | 16/16 | 5,123 | 3,53 | 5,39 |
| Debug | D-16 | nativ | AUTO | 15/15 | 11,269 | 1,80 | 2,46 |
| Debug | H-16 | isoliert | MANUAL 8 | 8/8 | 9,734 | 1,19 | 1,53 |
| Release | A-128 | nativ | AUTO | 0/0 | 4,731 | 1,02 | 1,31 |
| Release | B-16 | nativ | AUTO | 4/4 | 1,492 | 1,10 | 1,73 |
| Release | C-16 | nativ | MANUAL 16 | 16/16 | 3,505 | 3,65 | 7,32 |
| Release | D-16 | nativ | MANUAL 8 | 8/8 | 6,597 | 1,76 | 2,74 |
| Release | H-16 | isoliert | MANUAL 4 | 4/4 | 5,026 | 1,14 | 1,54 |

## Messungen mit QA project B

| Build | Messweg | Modus | Status | Worker | Messdauer, s | Songposition, s | Stoppgrund | Worker-Fristen | P99, µs | System-CPU, % |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Debug | profile-background-retry2 | AUTO | OVERLOAD | 4 | 120,1 | 116,36 | out_marker | 2 | 8736 | 51,6 |
| Debug | profile-background-retry2 | MANUAL 2 | OVERLOAD | 2 | 25,1 | 23,61 | engine_fault | 4 | 12582 | 48,3 |
| Debug | profile-background-retry2 | MANUAL 4 | OVERLOAD | 4 | 120,1 | 116,36 | out_marker | 2 | 9746 | 56,1 |
| Debug | profile-background-retry2 | MANUAL 8 | CALLBACK_OVERRUN | 8 | 120,1 | 116,36 | out_marker | 0 | 8813 | 56,8 |
| Debug | profile-electric | AUTO | CALLBACK_OVERRUN | 4 | 120,1 | 116,36 | out_marker | 0 | 6438 | 11,8 |
| Debug | profile-electric | MANUAL 2 | OVERLOAD | 2 | 120,1 | 116,36 | out_marker | 1 | 6872 | 13,4 |
| Debug | profile-electric | MANUAL 4 | CALLBACK_OVERRUN | 4 | 120,1 | 116,36 | out_marker | 0 | 6503 | 14,3 |
| Debug | profile-electric | MANUAL 8 | CALLBACK_OVERRUN | 8 | 120,1 | 116,36 | out_marker | 0 | 6198 | 12,5 |
| Debug | profile-pilot | MANUAL 2 | OVERLOAD | 2 | 6,0 | 5,83 | engine_fault | 2 | 12754 | 48,8 |
| Debug | reference | AUTO | CALLBACK_OVERRUN | 4 | 120,1 | 116,36 | out_marker | 0 | 6444 | 12,5 |
| Debug | reference | MANUAL 2 | OVERLOAD | 2 | 60,1 | 56,20 | engine_fault | 2 | 7274 | 14,4 |
| Debug | reference | MANUAL 4 | CALLBACK_OVERRUN | 4 | 120,1 | 116,36 | out_marker | 0 | 6259 | 12,4 |
| Debug | reference | MANUAL 8 | CALLBACK_OVERRUN | 8 | 120,1 | 116,36 | out_marker | 0 | 6306 | 13,7 |
| Release | profile-electric | AUTO | COMPLETED | 4 | 120,1 | 116,36 | out_marker | 0 | 5071 | 10,7 |
| Release | profile-electric | MANUAL 2 | OVERLOAD | 2 | 120,1 | 116,36 | out_marker | 1 | 5873 | 12,3 |
| Release | profile-electric | MANUAL 4 | CALLBACK_OVERRUN | 4 | 120,1 | 116,36 | out_marker | 0 | 5130 | 10,6 |
| Release | profile-electric | MANUAL 8 | COMPLETED | 8 | 120,1 | 116,36 | out_marker | 0 | 5178 | 11,7 |
| Release | reference | AUTO | CALLBACK_OVERRUN | 4 | 120,1 | 116,36 | out_marker | 0 | 5106 | 12,6 |
| Release | reference | MANUAL 2 | OVERLOAD | 2 | 80,1 | 75,11 | engine_fault | 2 | 5890 | 13,3 |
| Release | reference | MANUAL 4 | COMPLETED | 4 | 120,1 | 116,36 | out_marker | 0 | 5144 | 10,7 |
| Release | reference | MANUAL 8 | CALLBACK_OVERRUN | 8 | 120,1 | 116,36 | out_marker | 0 | 5294 | 11,8 |
| Release | reference-background | AUTO | OVERLOAD | 4 | 120,1 | 116,36 | out_marker | 1 | 7251 | 48,8 |
| Release | reference-background | MANUAL 2 | OVERLOAD | 2 | 45,1 | 41,89 | engine_fault | 2 | 10200 | 46,7 |
| Release | reference-background | MANUAL 4 | CALLBACK_OVERRUN | 4 | 120,1 | 116,36 | out_marker | 0 | 9081 | 50,9 |
| Release | reference-background | MANUAL 8 | CALLBACK_OVERRUN | 8 | 120,0 | 116,36 | out_marker | 0 | 6731 | 49,1 |
| Debug | profile-background |  | HARNESS_OR_CASE_FAILURE |  | 0,0 | – | – |  |  | – |
<!-- phase-h-results-end -->
