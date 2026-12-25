# Untersuchung der Scheduler-Optimierung · Phase K.3.1

Der Windows QA-Vergleich bei 48 kHz und 480 Frames zeigt, wo mehr Worker die Dispatch-Zeit senken können. Die Zahlen sind p95 in Millisekunden und stammen aus jeweils drei Sekunden Wiedergabe.

| 32 Effektinstanzen | SERIAL | MANUAL 2 | MANUAL 4 | MANUAL 6 | AUTO |
| --- | ---: | ---: | ---: | ---: | ---: |
| Unabhängige Spuren | 8,20 FAIL | 4,98 PASS | 3,72 PASS | 3,34 PASS | 3,83 PASS |
| Gleichmäßig | 15,06 FAIL | 8,38 FAIL | 4,29 PASS | 4,12 PASS | 6,46 PASS |
| Lange serielle Kette | 8,59 PASS | 9,78 FAIL | 8,75 PASS | 8,83 FAIL | 8,88 FAIL |
| Master-Kette | 8,86 FAIL | 8,65 FAIL | 8,79 FAIL | 8,72 PASS | 8,75 FAIL |

Der Master-Fall lag in allen Modi annähernd auf demselben p95. Ein einzelnes PASS über drei Sekunden genügt in diesem Bereich wegen der gemessenen Ausreißer nicht als Modusfreigabe. Bei der langen 32er-Kette hatte SERIAL die geringste gemessene p95-Wandzeit. Bei 16 gleichmäßig verteilten Effekten reichten zwei Worker im Kurzlauf aus. Bei 64 gleichmäßig verteilten Effekten und 1.024 Frames lagen vier und sechs Worker mit 13,63 bzw. 13,58 ms nah beieinander. Beide bestanden. MANUAL 2 und AUTO meldeten im selben Profil Worker-Fristverletzungen. [Benchmarkmatrix](../out/qa/dsp-k31/Benchmarkmatrix.csv)

| Ansatz | Befund |
| --- | --- |
| Aufgaben bündeln | K.3 bündelt geeignete Clip- und Insert-Ketten bereits. In Graphen mit nur einem Effektpfad würde weiteres Bündeln dessen Ausführung nicht auf mehrere Instanzen verteilen. |
| Synchronisationsbarrieren und Weckvorgänge | Der Echtzeitpfad synchronisiert pro Quellquantum. Der Pool arbeitet über einen gemeinsamen atomaren Cursor. Mehr Wecksignale waren bei Master und langen Ketten ohne reproduzierbaren Zeitgewinn. |
| Abhängigkeiten vorausberechnen | Topologische Sortierung, Quellenklassifikation und Ressourcen-Ownership werden beim Graphaufbau ermittelt. Der Callback prüft zusätzlich die Laufzeitgrenzen von MIDI, Transport und Loop. |
| Puffer und Kopien | DSP-Node-Puffer sind vorab reserviert. Summierungen und Kopien erhalten die Reihenfolge der Mixerreduktion. Ein Vorteil durch Veränderung dieses Pfads wurde nicht isoliert gemessen. |
| Warteschlange und Lastverteilung | Worker verteilen die bereitgestellten Jobs dynamisch. Die gemessene Unterauslastung bei Master und Submix fällt mit coordinatorgebundenen Effektketten zusammen. |
| Kritische Pfade | Die Priorisierung einer Kette ist nur innerhalb parallel ausführbarer Jobs sinnvoll. Die langen Owner-Ketten benötigen eine Änderung der Signalverarbeitung, deren Nutzen und Audioäquivalenz gesondert zu prüfen sind. |
| Isoliertes VST3 | Der K.3-Code signalisiert neue Pakete auf Linux bereits aktiv. K.3.1 erfasst Host-Push, Host-Pop und das Wecksignal getrennt. |

AUTO bleibt beim K.3-Algorithmus. Er berücksichtigt die Anzahl geeigneter Quellen und Effektketten, das Callbackbudget und die verfügbare CPU-Topologie. Die gemessene Streuung zwischen AUTO und MANUAL mit derselben effektiven Workerzahl liefert noch keine belastbare Schwelle für eine Heuristikänderung. Die K.3.1-Änderungen erfassen Laufzeiten und Laufzeitfehler im Testharness. Sie verändern weder die Dispatch-Reihenfolge noch die Lease-Regeln.

Die fünf gleich aufgebauten Windows-Vorher-/Nachher-Kurzläufe bestanden auf beiden Softwareständen. Bei 32 unabhängigen Inserts betrug p95 3,816 ms in K.3 und 3,537 ms in K.3.1. Bei 64 unabhängigen Inserts waren es 12,834 und 12,734 ms. Die Durchläufe belegen die Stabilität dieser kurzen Vergleichsfenster. Wegen des unveränderten Scheduling-Verfahrens und jeweils eines Messfensters je Stand wird daraus kein Scheduler-Gewinn abgeleitet. [Vorher-/Nachher-Benchmarks](../out/qa/dsp-k31/Vorher-Nachher-screen.csv)
