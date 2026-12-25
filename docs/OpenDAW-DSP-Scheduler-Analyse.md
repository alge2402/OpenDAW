# DSP-Scheduler-Analyse

Der JUCE-Audiogerätecallback misst seine Laufzeit in `JuceAudioService` und übergibt das PCM an `AudioEngine`. Im regulären Echtzeitpfad setzt die Engine eine Worker-Frist bei 90 Prozent des Blockbudgets. Bei 48 kHz und 480 Frames sind das 9 ms von insgesamt 10 ms. Der Renderplan arbeitet in Quanten von höchstens 64 Frames. Tempo-, MIDI-, Loop- und OUT-Grenzen können ein Quantum verkürzen. Die Übergabe und die vorausgehende Arbeit verbrauchen einen Teil derselben Frist.

```mermaid
flowchart LR
    A[Audiogerätecallback] --> B[Transport und Ereignisse]
    B --> C[Vorbereiteter Renderplan]
    C --> D[Worker für unabhängige Quellen und Inserts]
    D --> E[Deterministische Mischung]
    C --> E
    E --> F[Submix, Master und Geräteausgabe]
```

Der Graphbau ermittelt Reihenfolge und Ressourcenabhängigkeiten vorab. Eine Instanz, die mehrere Knoten benutzen, kann dadurch nicht gleichzeitig auf mehreren Workern laufen. Residentes Audio, Sampler, SoundFont und geeignete VST3-Instrumente und Inserts können auf Worker verteilt werden. Mixerreduktion, Master, einige Submix- und Cluster-Abhängigkeiten bleiben auf dem Koordinator. Die Breite einer gleichzeitig bereitstehenden Insert-Gruppe unterscheidet sich von der Gesamtzahl der Inserts. Ein langer Insert-Strang auf einer Spur erhöht die Zahl seriell abhängiger Schritte.

## Diagnosefelder

`get_dsp_worker_status` liefert Worker-ID, Betriebssystem-Thread-ID, Graphrevision, Slot-ID, Spurindex, Insert-Position sowie Start, Publikationszeit, Ende und Frist des letzten verspätet beendeten Worker-Auftrags. Ein noch laufender Auftrag hat kein Enddatum. Name und Spur-ID werden aus der passenden Projektversion auf der Steuerseite ergänzt. Die Queue-Latenz ist die Zeit zwischen Publikation und Start. Sie umfasst zusätzlich zur OS-Planung beispielsweise die Wartezeit auf einen freien Worker. Die Knotenausführungszeit enthält das Summieren seiner Eingänge und bei Plugins gegebenenfalls mehrere DSP-Teilaufrufe. Der Worker-Zähler `starts_with_other_worker_active` zählt Starts bei gleichzeitig laufender Arbeit eines anderen Workers. Der Test `dsp_worker.live_recovery` prüft darüber hinaus separat, dass dieselbe Plugin-Instanz nie zwei Aufrufe gleichzeitig verarbeitet.

`get_dsp_diagnostics` unterscheidet ausgeschöpftes Poll-Kontingent, abgelaufene Uhrzeit, schon vor der Übergabe verstrichene Frist und Abbruch. Ein verspäteter Callback bei zeitgerecht abgeschlossenen Worker-Aufträgen spricht für weitere Arbeit oder Verzögerung auf dem Koordinator. VST3-State-Lock-Konflikte werden zusätzlich gezählt. Zeit innerhalb eines Knotens allein trennt CPU-Ausführung und Präemption nicht. Die QA-Traces enthalten dafür je nach Messlauf zusätzliche CPU-Zeit, Callback-Aufweckverspätung und VST3-Zähler.

Jeder Worker publiziert höchstens einen aktuellen Auftrag und den letzten verspätet beendeten Auftrag in vorab angelegten atomaren Feldern. Der Leser versucht höchstens zwei konsistente Abfragen. Dateiausgabe, Plugin-Namen, Formatierung und die Abfrage des Projektmodells liegen auf der Steuerseite. Die bisherigen RT-Allokationsprüfungen decken den Graph- und Worker-Pfad weiter ab. Die gesonderte VST3-Adapter-Spur speichert beim Windows-Techno-Diagnoselauf 262.144 ausgewählte Datensätze. 1.360.557 ältere oder fehlende Datensätze sind im Spurenkopf ausgewiesen. Diese Messung erfasst berichtete Locks und Allokationen im instrumentierten Adapter. Sie deckt nicht sämtliche internen Speicherzugriffe des VST3-Moduls ab. In dieser Messreihe bestätigte Windows die Echtzeitpriorität für die vier Worker. Im Ubuntu-Gast meldeten die vier Worker keine Echtzeitpriorität.

## Beobachtungen

Phase F.1 beobachtete bis zu 448 stummgeschaltete Frames unter Windows sowie Pool-Ausfälle unter Windows und Ubuntu. Die früher angegebenen 768 Frames gehörten zum Phase-F-Lauf. Die VM reproduzierte den Befund auch nach dem Entfernen der Pitch-Instanz aus der Projektkopie. Pitch ist damit keine notwendige Bedingung für den gemeinsamen Fehler. Die K.2-Messwerte und ihre jeweilige Laufzeit stehen in der Benchmarkmatrix.

Auf Windows QA traten bei Techno, AUTO und echten 480-Frame-Callbacks zwei Worker-Fristverletzungen auf. Im ersten betroffenen Callback hatten Delay (Slot 220), Ducking (221), Equalizer (222) und Filter (226) bei Übergabe noch 491 µs bis zur Worker-Frist. Die Worker starteten nach 463 bis 490 µs. Die Knoten benötigten anschließend 2 bis 36 µs. Im zweiten Callback liefen zwei Pitch-Instanzen (Slots 190 und 211) jeweils etwa 0,5 ms. Sie hatten bis zum Start 211 bzw. 414 µs gewartet. Beide Aufträge überschritten ihre Worker-Frist. Die beiden Gerätecallbacks dauerten 9,016 und 9,010 ms. Sie blieben unter der Gerätefrist von 10 ms. Im selben 65-Sekunden-Lauf gab es zusätzlich 2.381 andere Gerätecallbacks über 10 ms. Unter SERIAL gab es 4.170 Überschreitungen ohne Worker-Beteiligung. Damit sind die beiden Ursachen im gleichen Projekt getrennt beobachtbar. Auf dem Ubuntu worker trafen dieselben Pitch-Slots 190 und 211 ebenfalls die Frist auf physischer Hardware. Die Knotenzeiten der verspäteten Pitch-Aufträge lagen zwischen 1.066 und 1.229 µs. Bei einem zweiten Typ von Fristverletzung waren die Knoten schnell. Equalizer, Saturation, Ducking, Reverb und DeEsser warteten vor ihrem Start 436 bis 538 µs. Im isolierten Gegenlauf auf dem Ubuntu worker trafen DeEsser, Chorus, Transient und Compressor bei noch 323 µs Restbudget auf Queue-Latenzen von 309 bis 321 µs. Die Knoten benötigten 5 bis 17 µs. Der auslösende Gerätecallback blieb mit 9,016 ms unter 10 ms. Lange DSP-Aufrufe und geringe Restbudgets mit später Task-Übernahme sind damit als verschiedene Muster belegt. Eine langsame Scheduling-Phase lässt sich ohne Kernel-Trace nicht eindeutig dem Betriebssystem zuweisen.
