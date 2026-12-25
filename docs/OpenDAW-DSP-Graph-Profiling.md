# DSP-Graph-Profiling · Phase K.3.1

## Tatsächlicher Signalweg

Der Gerätetreiber ruft `JuceAudioService` auf. Dessen Messung umfasst den Gerätecallback. `AudioEngine::renderInternal` und `renderSegment` übernehmen Transportzustand, Graphwechsel, MIDI, Quellenausführung und die weitere Ausgabe. Der Graph wird auf dem Steuerthread topologisch aufgebaut. Die Kanten bilden Signalreihenfolge und die exklusive Nutzung gemeinsam referenzierter Plugin-Ressourcen ab.

Der Echtzeitpfad übergibt geeignete residente Audioclips und exklusive Insert-Ketten sowie unterstützte unabhängige Instrumente in Quanten von höchstens 64 Frames an den gemeinsamen Worker-Pool. K.3 führt die Inserts einer geeigneten Spur mit ihrer Quelle in einem Auftrag aus. MIDI-Grenzen, Loop und weitere Graphzustände können Quanten verkürzen oder einen seriellen Pfad erfordern. `finishMixerSample` verarbeitet verbleibende Track-Inserts, Bus-Routing, Cluster-Rückgaben und die Master-Kette auf dem Koordinator.

| Phase | Messung |
| --- | --- |
| Gerätecallback | Wandzeit und Budget aus dem bestehenden Gerätecallback-Monitor |
| Engine-Render | Gemeinsamer monotoner Zeitstempel, Revision, Startframe und Framezahl pro Renderaufruf |
| Transport, MIDI und DSP-Plan | Transportvorbereitung und Auftragsvorbereitung über die jeweiligen Abschnitte. Sampleweises MIDI wird stichprobenartig gemessen. |
| Worker 1 bis 32 | Zeitstempel der Auftragsfreigabe, Rückkehr aus dem Weckvorgang soweit beobachtet, Start, Ende, Deadline und erster und letzter DSP-Knoten |
| Koordinator-Warten | Wandzeit des synchronen Dispatch-Aufrufs einschließlich Arbeit, Weckvorgängen, Abschlussprüfung und Warteanteilen |
| Serielle Inserts, Bus-Summierung, Master und Ausgabe | Stichprobe jedes 64. Frames. Buszeit umfasst die tatsächliche Weiterleitung zum Summenpuffer, separate Track-Insert-Zeit umfasst die Effektkette auf dem Koordinator. |
| Isoliertes VST3 | Hostseitige Ringoperationen für Senden und Empfangen sowie das Signalisieren des Helfers, als getrennte Zähler und Zeitwerte |

Der Profilmodus ist für die QA-Ausführung opt-in. Er verwendet feste SPSC-Puffer, die über einen Kontrollthread geleert werden. Der Audiothread schreibt keine CSV-Dateien. Die Zeitwerte überlappen sich, weil die Worker parallel zur Koordinator-Wartezeit arbeiten. Aus `callback-worker-join.csv` lassen sich die Aufträge je Callback und die längste gemessene Worker-Kette entnehmen. Die strukturelle Kettenlänge in der Graphmatrix zählt Insert-Knoten. Die Laufzeit einer gesamten gemischten Abhängigkeitskette einschließlich Koordinator, Bus und Master kann aus den unterschiedlich skalierten Spuren nur näherungsweise bestimmt werden.

Die Worker-Wandzeit enthält mögliche Unterbrechungen durch das Betriebssystem. Die Worker-Wartezeit zwischen Freigabe und Start enthält sowohl Wecken als auch Warteschlangenverzögerung. Ein beobachteter Rückkehrzeitpunkt aus dem Semaphor oder Event lässt sich separat auswerten. IPC-Zeiten beziehen sich auf das Verhalten im Hostprozess. Kernel- und Helfer-DSP-Zeit benötigen zusätzliche Betriebssystemdaten. Der getaktete Host protokolliert auf Wunsch die Thread-CPU-Zeit, den CPU-Index und die verspätete Rückkehr des Callback-Threads. [QA-Harness](../out/qa/dsp-k31/harness/GraphProfileFiles.h)

## Aufwand der Instrumentierung

Auf Windows QA wurden bei 480 Frames je drei gegenläufig angeordnete Messpaare mit und ohne Profiling bei sonst gleichem K.3.1-Build gefahren. Der Median der drei Callback-p95-Werte stieg im gleichmäßigen 16er-Graphen von 2,488 auf 2,606 ms und im gleichmäßigen 32er-Graphen von 4,277 auf 4,291 ms. Alle zwölf Fenster waren frei von Callback- und Worker-Fristverletzungen. Diese Werte betreffen das Phasenprofil mit aktivierter Auftrags- und IPC-Erfassung. Der separat zuschaltbare VST3-Adaptertrace war in dieser Gegenprobe deaktiviert. [Messmatrix mit sechs A/B-Paaren](../out/qa/dsp-k31/Benchmarkmatrix.csv) · [Task-Zeitmessungen](../out/qa/dsp-k31/DSP-Task-Zeitmessungen.csv)
