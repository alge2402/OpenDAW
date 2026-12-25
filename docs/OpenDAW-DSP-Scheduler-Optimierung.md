# DSP-Scheduler-Optimierung

K.2 bildete separate Worker-Aufträge für residente Quellen und jede Ebene der Insert-Ketten. Die nächste Ebene wartete auch dann auf die gesamte vorherige Ebene, wenn einzelne Spuren bereits fertig und voneinander unabhängig waren. Je 64-Frame-Quantum wiederholten sich damit Publikation, Wecken und gemeinsame Wartephase je Insert-Ebene.

K.3 ordnet jedem geeigneten residenten Clip die Insert-Knoten derselben Spur in Signalreihenfolge zu. Quelle und Inserts laufen im selben Auftrag. Bei abgeschalteter Audioquellen-Parallelisierung bereitet der Koordinator den Clip vor und der Worker übernimmt die Insert-Kette. Aliases, Instrumentenspuren, Cluster-Signalwege und geteilte Ressourcen behalten die bisherigen Abhängigkeiten. Jeder Knoten benötigt weiterhin seine eigene exklusive Lease. Bei einer verspäteten Verarbeitung werden weitere Inserts nicht begonnen, sobald die Frist verstrichen ist oder der Block verworfen wurde.

Der Worker meldet beim Wechsel zum nächsten Insert dessen Slot, Spur und Position. Der erste Knoten enthält die Wartezeit zwischen Publikation und Start. Bei einem direkt folgenden Knoten ist der lokale Bereitstellungszeitpunkt maßgeblich. Eine Kernel- oder Plugin-interne Ursache kann aus einer Knotendauer allein nicht abgeleitet werden. Der Graph wird auf der Steuerseite vorab aufgebaut. Die neue Abarbeitung reserviert im Callback keine dynamischen Container. Die Worker-Taskzahl zählt Aufträge, nicht bearbeitete Plugins. Nach der Bündelung sind Zeitwerte und Auslastung zwischen K.2 und K.3 direkt aussagekräftiger als die absolute Taskzahl.

## Getakteter Graph mit 16 nativen Effektinstanzen

| Rechner | K.2 p95, 25 Sekunden | K.3 p95, 65 Sekunden | K.3 maximale Callbackzeit |
| --- | ---: | ---: | ---: |
| Windows QA | 4,789 ms | 3,169 ms | 5,760 ms |
| Ubuntu worker | 6,543 ms | 6,546 ms | 9,372 ms |
| Hyper-V-Gast | 5,003 ms | 4,038 ms | 8,376 ms |

Die Projekte, DSP-Modi und Puffergrößen stimmen je Rechner überein. Windows QA und der Gast bewegen im K.3-Lauf jeweils rund 5.600 Worker-Aufträge pro Sekunde, in K.2 waren es rund 9.780. Die Reduktion der Aufträge bei gleicher Effektkette entspricht der Bündelung. Die abweichenden Messfenster bleiben bei der Bewertung der Maximalwerte sichtbar.

## 480-Frame-Gerätemessung

Windows QA verzeichnete bei Techno nativ und MANUAL 4 im K.3-Ketten-Build 465 Budgetüberschreitungen und einen verspäteten Worker mit 32 stummgeschalteten Frames. In K.2 waren es beim selben Projekt und Modus 932 Budgetüberschreitungen ohne Worker-Fristverletzung. AUTO im K.3-Build meldete 436 Callback-Überschreitungen ohne Worker-Fristverletzung. Die Kettenplanung verbessert in diesem Messfenster die Anzahl fristgerechter Callbacks, erreicht die Abnahme aber noch nicht.

Auf dem Ubuntu worker stieg die Anzahl überschrittener nativer MANUAL-4-Callbacks im Ketten-Build auf 4.809 von 5.385. K.2 verzeichnete 3.952 von 5.599. Ein reproduzierbarer Leistungsgewinn für den nativen Linux-Referenzlauf ist damit nicht belegt. Bei langen Aufträgen kann eine Kette die Verteilung einzelner Inserts über die Worker einschränken. Ein frischer K.2-Kontrolllauf auf demselben G935 verzeichnete 5.018 Überschreitungen bei 5.363 Callbacks. Der K.3-Lauf mit dem vollständigen Stand verzeichnete 5.178 von 5.528. Damit liegt die native Ausfallquote in dieser Gegenprobe bei beiden Softwareständen bei rund 94 %.

## Aufteilung der Fristverletzungen

Beim verspäteten nativen Windows QA-Callback war VSTi-FX Pitch mit Slot 211 auf der Spur `percussion 49` aktiv. Für diesen Knoten standen beim Start 329 µs zur Verfügung. Beim Ende des Aufrufs nach 471 µs war die interne Frist seit 142 µs verstrichen. In den zwei abschließenden isolierten Ubuntu worker-Läufen bei MANUAL 4 und AUTO lagen die Knoten bei den erfassten Fristverletzungen unter 53 µs. Die Messdaten erfassen jeweils die zu diesem Zeitpunkt aktiven Knoten. Die Summe der vorangegangenen Arbeit und der gesamte Callbackverlauf bleiben für die Zuordnung maßgeblich.

Die Queuezeit misst die Spanne bis zum Worker-Start. Bei einer Fortsetzung im selben Auftrag steht dort 0 µs, weil kein zweiter Auftrag in der Queue lag. Der Knotenzähler erfasst die verstrichene Zeit im Aufruf. Er enthält auch einen möglichen Entzug der CPU durch das Betriebssystem. Nur die aggregierten Linux-Prozessstichproben messen runnable Wartezeit des Kernels. Die Tests erlauben keine pro Callback getrennte Schätzung von Kernel-Wartezeit, State-Lock und Plugin-Allokationen. [Korrelation der physischen Fristverletzungen](../out/qa/dsp-k3/Physische-Worker-Fristverletzungen.csv)

## Windows QA mit Editoren, Analyzern und Automation

Alle vier Läufe verwendeten den nativen Techno-Graphen, MANUAL 4 und 480 Frames. Die Kontroll- und Diagnoseläufe waren auf 25 Sekunden ausgelegt.

| Schicht | Editoren | Gemessene Dauer | Über 10 ms | Worker-Fristen | Stumme Frames | p99 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Ohne Editor | 0 | 25,01 s | 910 | 0 | 0 | 11,835 ms |
| Ohne Analyzer-Editoren | 15 | 3,02 s | 101 | 1 | 4.896 | 18,836 ms |
| Alle Editoren | 18 | 25,00 s | 1.090 | 0 | 0 | 14,517 ms |
| Alle Editoren und Automation | 18 | 25,01 s | 1.037 | 0 | 0 | 14,036 ms |

Der Automationslauf bestätigte 86 Parameteränderungen, elf Automationsänderungen und 21 Fensterbewegungen. Der kürzere Editor-Lauf endete mit dem Transport-Schutzstopp. Schon der Lauf ohne Editor verfehlte die Frist. In den Läufen mit geöffneten Editoren lagen die gemessenen Spitzen höher als im Kontrolllauf. Die genauen Beiträge der einzelnen Oberfläche und des Betriebssystem-Schedulings bleiben offen. [GUI- und Automationsprotokolle](../out/qa/dsp-k3/results/k3-windows-gui/gui/)

Der getrennte Adaptertrace erfasste den längsten aufbewahrten nativen Pitch-Aufruf mit 710,9 µs. Die Stichprobe beginnt bei 4 µs. Im nativen Lauf begrenzte die Ringgröße die aufbewahrten Ereignisse auf 262.144. Die Tracefelder meldeten in den gespeicherten Aufrufen keine vom Adapter gezählten Locks und Allokationen. Allokationen und Sperren im Plugin selbst liegen außerhalb des Traces. [Adapter-Slotdiagnose](../out/qa/dsp-k3/VST3-Adapter-Diagnose.csv) · [Worker-Diagnose](../out/qa/dsp-k3/Worker-Scheduling-Diagnose.csv)

Im isolierten Diagnoselauf nahm der Host die Editoranforderungen an. Der Fensterzähler erfasst ausschließlich Fenster im Hostprozess und kann die tatsächlich sichtbaren Fenster der Hilfsprozesse nicht bestätigen. 96 Parameteränderungen und zwölf Automationsänderungen wurden protokolliert. Alle 2.501 Callbacks blieben im 25-Sekunden-Fenster unter 10 ms. [Isolierte GUI-Diagnose](../out/qa/dsp-k3/results/k3-windows-gui/gui/Techno-isolated-gui/)
