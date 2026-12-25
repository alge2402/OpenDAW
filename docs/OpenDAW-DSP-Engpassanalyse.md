# DSP-Engpassanalyse · Phase K.3.1

## Vergleichsprojekt und Messmethode

Die acht Stufen enthalten 8, 16, 20, 24, 28, 32, 48 und 64 Effektinstanzen. Jede Stufe verwendet denselben Anteil an VSTi-FX Equalizer, Chorus, Reverb und Pitch. Die Zustände stammen aus der K.3-Techno-Kopie. Die Topologien nutzen einen wiederholbaren 48-kHz-Audioclip. Fünf Topologien haben acht Audioquellen. Bei den unabhängigen Spuren steigt die Anzahl der Audioquellen mit der Effektzahl. Gleichmäßige und ungleichmäßige Anordnung verteilen denselben Plugin-Bestand auf acht Spuren. Die ungleichmäßige Anordnung gruppiert gleiche Effekttypen auf denselben Spuren.

Für 48 und 64 Master-Inserts greift die Grenze von 32 Inserts je Kette. Für die serielle Topologie laufen oberhalb von 32 Effekten zwei lange Ketten. Die Submix-Variante verteilt alle Inserts auf vier Busse. Die weiteren 46 Kombinationen wurden mit dem Projektparser geschrieben und erneut eingelesen. [Graphmatrix](../out/qa/dsp-k31/projects/Graphmatrix.csv)

## K.3-Vergleich auf Windows QA

Jede Zeile enthält einen dreisekündigen getakteten Rendergraphlauf mit nativen Effekten, 48 kHz und MANUAL 4. Die Tabelle zeigt das 95. Perzentil der Callback-Wandzeit in Millisekunden. Das Budget bei 480 Frames beträgt 10 ms. Bei 1.024 Frames beträgt es 21,333 ms. Fristverletzungen, Schutzstopps und stummgeschaltete Frames stehen in der Rohmatrix.

| Effekte | Frames | Unabhängig | Lange Ketten | Submix | Master | Gleichmäßig | Ungleichmäßig |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 16 | 480 | 3,10 | 4,52 | 4,65 | 4,59 | 2,92 | 2,64 |
| 32 | 480 | 3,72 | 8,75 | 9,03 | 8,79 | 4,29 | 3,94 |
| 64 | 1.024 | 13,76 | 18,59 | 31,92 | Grenze 32 | 13,63 | 14,23 |

Bei 32 Effekten verfehlten Master und Submix die Frist trotz eines p95 von unter 10 ms. Der Master meldete eine und der Submix drei Überschreitungen. Die unabhängigen Spuren, die lange Kette und beide Verteilungstypen bestanden das kurze Fenster. Bei 64 Effekten bestanden die unabhängige und beide verteilten Varianten. Die langen Ketten meldeten zwei Worker-Fristverletzungen und 320 stumme Frames. Der Submix meldete 99 Callback-Überschreitungen. Die 70 Vergleichsläufe ergaben 42 PASS und 28 FAIL. [Benchmarkmatrix](../out/qa/dsp-k31/Benchmarkmatrix.csv) · [Topologien](../out/qa/dsp-k31/charts/Topologien-p95.png)

Mit 32 gleichmäßig verteilten Effekten belegten die vier Worker jeweils rund 16–20 % des Messfensters mit aktiven Aufträgen. Im Master-, Submix- und Ein-Ketten-Fall lag die ausgewiesene Worker-Task-Wandzeit je Worker unter 1 %. Dort verarbeitet der Koordinator die Effekte zum größten Teil im sampleweisen Mixer. Dieser Befund erklärt, warum zusätzliche Worker die Engstelle dieser Graphen kaum beeinflussen. [Worker-Auslastung](../out/qa/dsp-k31/charts/Worker-Auslastung.png)

Der getaktete 65-Sekunden-Kontrolllauf mit dem ursprünglichen K.3-16er-Projekt bestand auf dem K.3.1-Build mit 2,979 ms p95. Das ursprüngliche K.3-32er-Projekt lag im K.3.1-Kontrolllauf bei 4,743 ms p95 und 12,384 ms Maximum. Drei von 6.501 Callbacks überschritten das Budget. Worker-Deadlines und stumme Frames blieben bei null. Dieselbe Projektkopie bestand am echten Windows-Audiogerät mit 6.501 Callbacks, 7,328 ms Maximum und null Fristverletzungen. [Getaktete K.3-Kontrollen](../out/qa/dsp-k31/windows-k31/control/) · [Gerätegegenprobe der ursprünglichen 32er-Stufe](../out/qa/dsp-k31/windows-k31/device/K3-Kapazitaet-32-native-480-4-shared/device-summary.csv)
