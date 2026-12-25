# OpenDAW 1.0.1 – Cluster-Langzeittests

Die physischen Laufreihen verwenden den Linux-Master auf Ubuntu worker und den entfernten Windows-Worker auf Windows QA. Beide DSP-Engines sind auf MANUAL 4 konfiguriert. Je acht SoundFont-Signalspuren halten die DSP-Arbeit auf den jeweiligen Besitzern aktiv. Der Master verifiziert sowohl nichtstummes Audio als auch ansteigende PCM-Rückgabe, bevor die jeweilige Stoppuhr beginnt. Die Beobachtung verwendet eine monotone Uhr.

- Die lineare Reihe verwendet die ALSA-Anbindung an PulseAudio bei 48 kHz und 1.024 Geräteframes. Die große QA-Timeline ermöglicht die Prüfung ohne Loop. Jede Dauer erhält einen neuen Seek zum Start und eine eigene Messdatei.
- Der Vierstundenlauf nutzt den unabhängigen ALC1220-Ausgang bei 48 kHz und 1.024 Frames und wiederholt acht Takte. Kontinuierliche Wiedergabe und gleichzeitig empfangene PCM-Samples werden getrennt anhand von Zustands- und Rückgabezählern verfolgt.
- Beide Messreihen zeichnen Geräte-, DSP-, Netzwerk- und Prozesswerte auf. Beim Worker beruht das Audio-Timing auf den tatsächlich berechneten Rückgabeblöcken. Der Software-Callback des QA-Treibers bildet eine eigene Trace-Stufe. Der Windows-Worker nutzt in diesem Routing keine physische Ausgabe.
- CPU- und Speicherdaten werden pro Prozess protokolliert. Die GUI-Pump-Grenze ist eine Ereignisschleifen-Messung, und MCP-Antworten stammen aus dem lokalen STDIO-Client. Der beobachtete Netzwerkdurchsatz verwendet die PCM-Nutzlast, ohne Zusatzbytes der Verbindung.
- Mehrere private Testinstanzen, Regressionen und Builds liefen teilweise parallel. Die Rohdaten halten Unterläufe, verspätete Blöcke und echte Geräte-XRuns getrennt. Eine Korrelation in dieser Testumgebung weist allein keine Ursache nach.

| Soll | Wiedergabe | Status |
|---:|---|---|
| 10 Minuten | Linear | **PASS.** 600,001 s, 28.060 Geräte-Callbacks, 56.120 PCM-Blöcke. Keine Änderung der Fehlerzähler im Messfenster. |
| 30 Minuten | Linear | **PARTIAL.** 1.800,001 s, 84.370 Geräte-Callbacks, 168.660 PCM-Blöcke. 80 späte oder doppelte Blöcke und 112 PCM-Unterläufe, bei unveränderten Geräte-XRun- und lokalen DSP-Fristzählern. |
| 1 Stunde | Linear | **PARTIAL.** 3.600,001 s, 168.717 Geräte-Callbacks und 337.430 PCM-Blöcke. Fünf Master-Callbacks überschritten die Frist. Die PCM-Late-, Missing- und Unterlaufzähler, Geräte-XRuns und lokalen DSP-Fristzähler stiegen während dieses Messfensters nicht an. |
| 2 Stunden | Linear | **PASS.** 7.200,001 s, 337.389 Geräte-Callbacks, 674.782 PCM-Blöcke. Die Zähler für fehlende oder verspätete PCM-Blöcke, Über- und Unterläufe, lokale DSP-Fristen, Geräte-XRuns und Callback-Fristen blieben im Messfenster unverändert. |
| 4 Stunden | Acht-Takt-Loop | **PARTIAL.** 14.400,001 s, 674.962 Geräte-Callbacks und 1.349.866 PCM-Blöcke. Fünf Master-Callback-Fristüberschreitungen, 56 verspätete oder doppelte Blöcke, 80 fehlende Blöcke und 80 Unterläufe. Keine zusätzlichen Geräte-XRuns oder lokalen DSP-Worker-Fristverletzungen. |

## Vierstundenlauf im Detail

| Messung | Linux-Master | Windows-Worker |
|---|---:|---:|
| Audio P95 / P99 | 3,310 / 3,804 ms je realem Geräte-Callback | 1,128 / 1,418 ms je stetigem Rückgabeblock |
| Blockgröße und Budget | 1.024 Frames und 21,333 ms | 512 Frames und 10,667 ms |
| Aktive lokale DSP-Worker, höchste Parallelität | 4 / 4 | 4 / 4 |
| Maximale beobachtete GUI-Pump-Lücke über die Instanzlaufzeit | 183 ms | 755 ms |
| Peak des aufgezeichneten Prozessspeichers | 104,4 MiB RSS | 246,6 MiB Working Set |
| Lokaler MCP-Aufruf `get_transport`, P95 | 15,21 ms | 201,72 ms |
| Erfolgreiche `get_transport`-Antworten | 970 von 973 | 922 von 922 |

Die Windows-Worker-Diagnose meldete vor dem Stop mehr als 85 Millionen lokale DSP-Tasks, vier gleichzeitig arbeitende Tasks und keine Worker-Fristverletzung. Das Median-Ergebnis der Windows-Clock-Schätzung betrug rund +12,07 ppm zur Master-Zeitbasis. Die Request/Rückgabe-Zeit lag in diesem Lauf bei 19,835 ms im Median und 30,863 ms im 95. Perzentil. Der Ankunftsjitter lag im Median bei 9,416 ms und im 95. Perzentil bei 10,365 ms. Unter den regulären Beobachtungsintervallen gab es in keiner der fünf Dauerprüfungen ein Intervall ohne zusätzliche empfangene PCM-Blöcke. Gemeldete Unterläufe bleiben eigenständige Befunde.

Die Laufzeitstatistik des Linux-Masters summiert 11.838 Prozess-CPU-Sekunden. Windows meldet 6.016 Prozess-CPU-Sekunden. Die Werte beziehen sich auf die volle Instanzlaufzeit mit Vorbereitung und Abschluss. Die Rohdaten führen CPU und Speicher mit separaten Zeitstempeln. Die linearen Prüfungen und der Loop behalten jeweils ihre eigenen Zählerdifferenzen.

## Zehnminütiger Loop mit Windows-Master

Richtung A lief zusätzlich **600,012 s** im Acht-Takt-Loop mit MANUAL 4/4. Der physische Windows-Master verarbeitete 59.960 weitere Geräte-Callbacks und empfing 56.212 Worker-Blöcke. Der Stand der Fehlerzähler für fehlende oder verspätete PCM-Blöcke, Unterläufe, Überläufe und Callback-Fristverletzungen blieb gleich. Die 300 Messpunkte sowie die Differenzen zwischen den aufeinanderfolgenden Stichproben belegen fortlaufende Ausgabe und Rückgabe. P95 und P99 der Windows-Geräte-Callbacks betrugen 1.380 bzw. 1.765 µs bei einem Budget von 10.000 µs. Das Windows-Audio-Backend lieferte keinen separaten XRun-Zähler.

Der Linux-Worker meldete über sein eigenes 599,846-s-Beobachtungsfenster 3.210.137 zusätzliche DSP-Tasks, bis zu vier parallele Aufgaben, 56.235 gesendete PCM-Blöcke und keine zusätzlichen Verarbeitungsfehler, DSP-Fristverletzungen oder stummgeschalteten Frames. Die Sendestichprobe und das Master-Empfangsfenster verwenden getrennte Uhren. Windows meldete über 59 Ressourcenstichproben 308,53–308,59 MiB Working Set. Die Anforderungs- und Rückgabezeit lag im Median bei 6,285 ms, der Ankunftsjitter bei 2,552 ms. 39 Windows-MCP-Transportabfragen im Messfenster waren erfolgreich, P95 132,013 ms. Der Linux-Worker protokollierte 41 erfolgreiche MCP-Transportabfragen mit laufendem Transport in der A-Sitzung.
