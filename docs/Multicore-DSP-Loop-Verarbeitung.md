# OpenDAW 1.0.1 · Multicore-DSP bei Loop-Wiedergabe

Vor Phase H.1 schloss die Dispatch-Bedingung jeden Callback mit aktivem Song-Loop aus. AUTO meldete im F-32-Vierstundenlauf einen vorbereiteten Pool mit vier Workern. Der Pool führte während der Wiedergabe keine Aufgaben aus. [Phase-H-Rohdaten](../out/qa/dsp-h/runs/release/F-32/soak-240m/continuous-result.json)

## Verarbeitung im Audio-Callback

Der Koordinator teilt die DSP-Aufträge am ersten Sample bei oder nach OUT. Die Quanten auf beiden Seiten der Grenze verwenden dieselbe Callback-Frist. Die bereits vorhandenen Grenzen für MIDI-Ereignisse und das Ende eines Offline-Renders gelten für zustandsbehaftete Knoten weiter. Ein Rest von einem Sample läuft auf dem Koordinator.

Sobald der ausgehende Abschnitt ausgegeben ist, übernimmt der bestehende Loop-Rücksprung. Er erhält den gebrochenen Sample-Überhang, setzt Clip-Cursor und Mixer-Automation zurück und stellt Controller und erreichbare Noten für IN wieder her. Der Geräteframe zählt durchgehend weiter. Plugin-Kontexte tragen den Song-Tick des jeweiligen Samples, Tempo, Taktart und Loop-Grenzen. Submix- und Master-Verarbeitung laufen in der bestehenden Mixer-Reihenfolge weiter. Der natürliche Rücksprung erhält Rücklauf und Latenzkompensation für Ducking. [Renderpfad](../src/engine/AudioEngine.cpp) · [Mixer](../src/engine/MixerRuntime.cpp)

Task-Leases bleiben pro Knoten und Ressourcenbesitzer exklusiv. Der Koordinator übernimmt nur abgeschlossene Ausgaben. Bei einem Fristfehler gilt der bestehende Schutzpfad für laufende zustandsbehaftete Tasks. Derselbe Plugin-Prozessor kann nacheinander in mehreren Quanten des Callbacks arbeiten. Session-, Arranger- und Mehrtempo-Graphen behalten ihre bisherige Dispatch-Eignung. [Dispatch](../src/engine/DspDispatch.cpp) · [Scheduler](../src/engine/DspScheduler.cpp)

## Automatisierte Nachweise

| Prüfgebiet | Nachweis |
|---|---|
| Resident Audio, Automation, tempoabhängiger Insert, Submix, Master | Identische Float-Bits im SERIAL-Vergleich für MANUAL 2/4/6/8. Die kurzen Loops von 1, 7 und 29 Ticks bei 137 BPM schneiden 127-Frame-Callbacks. Die Endposition entspricht dem berechneten Sample-Überhang. |
| MIDI | Zehn erwartete Note-On/Off-Datensätze an festen Geräteframes, u. a. am Rücksprung bei Frame 175 und 350. Die gehaltenen Noten werden beim Rücksprung beziehungsweise beim zentralen Stop bei Frame 381 freigegeben. |
| Native Sampler und SoundFont | PCM stimmt vor, nach und über MIDI- und Loop-Grenzen bitgenau mit SERIAL überein. |
| VST3-Rendervertrag und Inserts | Die Regression prüft die exklusive Verarbeitung der Testprozessoren und das Transportkontext-Intervall im Loop. Phase-H.1-Geräteläufe prüfen die installierten Plugin-Instanzen. |
| Moduswechsel | Der DSP-Test überprüft den weiterlaufenden Playhead über OUT beim ausdrücklich freigegebenen Wechsel. Der Gerätetest prüft zusätzlich den auf Stop wartenden Wechsel und die GUI-Anzeige. |

[Dauer, Resultate und Rohdaten](Multicore-DSP-Phase-H1-Abnahmebericht.md) · [Benchmarkmatrix](Multicore-DSP-Benchmarkmatrix.csv)

## Grenzen der Echtzeitmessung

Die 30 parallelen F-32-Matrixläufe in Release blieben bei 48 kHz und 480 Frames ohne Callback- oder Worker-Fristverletzung. AUTO lag je nach Loop-Länge bei einem Callback-P99 von 3,554 bis 5,746 ms. Im sehr kurzen Loop überschritt SERIAL das Budget in 288 Callbacks. [Release-Messreihen](../out/qa/dsp-h1/runs/release) · [Benchmarkmatrix](Multicore-DSP-Benchmarkmatrix.csv)

In F-32 Debug erreichten mehrere parallele Läufe den Schutzpfad. MANUAL 8 hielt etwa im Ein-Takt-Test schon vor dem ersten erwarteten Rücksprung an. Der Rücksprung allein erklärt diesen Messbefund daher nicht. Bereits Phase H erfasste Worker-Fristverletzungen bei linearer F-32-Wiedergabe in Debug. [H.1-Debug-Messreihe](../out/qa/dsp-h1/runs/debug/F-32-loop-1bar/loop-matrix) · [Phase-H-Debugvergleich](../out/qa/dsp-h/runs/debug/F-32/loop-pair)

Sechs zusätzliche instrumentierte Ein-Takt-Läufe erfassten 15 Rücksprünge. Der Reset dauerte 0,982 bis 1,453 ms. Drei der vier Worker-Fristverletzungen traten im ersten Play-Callback auf. Die vierte lag rund 2,009 s nach Play in einem späteren Callback. Bei den erfassten verspäteten Tasks lagen die Wartezeiten bei rund 3,83–8,45 ms und die Verarbeitungszeiten bei rund 0,80–4,50 ms. Die Profile weisen auf knappe Echtzeitreserve in Debug hin. Eine Zuordnung zu einzelnen Betriebssystem- oder Plugin-Ursachen erfordert weitere Messbelege. [Rücksprung-Zeitstempel und Task-Profile](../out/qa/dsp-h1/runs/debug/F-32-loop-1bar/profile-loop-boundary)

Im ersten QA project A-Loop startete die Wiedergabe noch mit Graphrevision 2. Der asynchron übernommene Loop stand im Projekt bereits auf Revision 3. Der alte Graph erreichte den OUT-Stopp, bevor der Loop im Audiographen aktiv war. Der korrigierte QA-Runner wartet vor Play auf die aktive Projektrevision. Mit dieser Wartebedingung wurde der Loop in Debug und im Release-Wiederholungslauf durchlaufen. [Erste Stichprobe](../out/qa/dsp-h1/runs/release/neon/reference-loop/auto-1-samples.ndjson) · [Release-Wiederholung](../out/qa/dsp-h1/runs/release/neon/reference-loop-settled/auto-1-result.json)

Im F-32-Gerätetest in Release ließ die Engine einen während der Loop-Wiedergabe beantragten Wechsel zunächst ausstehen und arbeitete in AUTO mit vier Workern weiter. Nach der ausdrücklichen Live-Freigabe wechselte sie zu MANUAL 6 und erfasste weitere parallele Aufgabenstarts. Die Nummer der letzten Stop-Anforderung blieb gleich. [Live-Moduswechsel](../out/qa/dsp-h1/runs/release/F-32/reference-loop/live-mode-switch.json)

Die jeweils acht Ducking-Referenzen in Debug und Release enthalten je 261.818 PCM-Frames. In Mono und Stereo, bei nativer und isolierter VST3-Verarbeitung sowie in SERIAL und AUTO betrugen die maximale und die quadratische mittlere Differenz gegenüber Phase H jeweils null. Damit stimmen alle 8.378.176 Werte der beiden PCM-Kanäle überein. Alle Samples waren endlich. [Debug-Vergleich](../out/qa/dsp-h1/ducking/debug/comparison.json) · [Release-Vergleich](../out/qa/dsp-h1/ducking/release/comparison.json)

<!-- phase-h1-measured-start -->
## Gerätetestmatrix F-32

| Build | Loop | Modus | Pool | Worker mit Aufgaben | Parallele Starts | P99, ms | Callback-Fristen | Worker-Fristen | Status | Beleg |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Debug | 1bar | AUTO | 4 | 4 | 116032 | 5,740 | 1 | 3 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-1bar/loop-matrix/auto-result.json>) |
| Debug | 1bar | MANUAL2 | 2 | 2 | 111583 | 7,430 | 1 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-1bar/loop-matrix/manual2-result.json>) |
| Debug | 1bar | MANUAL4 | 4 | 4 | 51517 | 5,180 | 2 | 2 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-1bar/loop-matrix/manual4-result.json>) |
| Debug | 1bar | MANUAL6 | 6 | 6 | 4939 | 9,011 | 1 | 2 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-1bar/loop-matrix/manual6-result.json>) |
| Debug | 1bar | MANUAL8 | 8 | 8 | 13 | 17,170 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-1bar/loop-matrix/manual8-result.json>) |
| Debug | 1bar | SERIAL | 0 | 0 | 0 | 10,784 | 16 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-1bar/loop-matrix/serial-result.json>) |
| Debug | 2bars | AUTO | 4 | 4 | 117930 | 4,548 | 1 | 2 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-2bars/loop-matrix/auto-result.json>) |
| Debug | 2bars | MANUAL2 | 2 | 2 | 112976 | 7,114 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-2bars/loop-matrix/manual2-result.json>) |
| Debug | 2bars | MANUAL4 | 4 | 4 | 115658 | 4,386 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-2bars/loop-matrix/manual4-result.json>) |
| Debug | 2bars | MANUAL6 | 6 | 6 | 4947 | 9,007 | 1 | 2 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-2bars/loop-matrix/manual6-result.json>) |
| Debug | 2bars | MANUAL8 | 8 | 8 | 24 | 17,589 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-2bars/loop-matrix/manual8-result.json>) |
| Debug | 2bars | SERIAL | 0 | 0 | 0 | 10,730 | 37 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-2bars/loop-matrix/serial-result.json>) |
| Debug | 32bars | AUTO | 4 | 4 | 115012 | 4,536 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-32bars/loop-matrix/auto-result.json>) |
| Debug | 32bars | MANUAL2 | 2 | 2 | 114176 | 5,718 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-32bars/loop-matrix/manual2-result.json>) |
| Debug | 32bars | MANUAL4 | 4 | 4 | 112904 | 4,218 | 1 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-32bars/loop-matrix/manual4-result.json>) |
| Debug | 32bars | MANUAL6 | 6 | 6 | 4465 | 9,006 | 1 | 2 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-32bars/loop-matrix/manual6-result.json>) |
| Debug | 32bars | MANUAL8 | 8 | 8 | 14 | 16,132 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-32bars/loop-matrix/manual8-result.json>) |
| Debug | 32bars | SERIAL | 0 | 0 | 0 | 11,056 | 33 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-32bars/loop-matrix/serial-result.json>) |
| Debug | 4bars | AUTO | 4 | 4 | 117881 | 4,409 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-4bars/loop-matrix-retry2/auto-result.json>) |
| Debug | 4bars | MANUAL2 | 2 | 2 | 111742 | 6,275 | 1 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-4bars/loop-matrix-retry2/manual2-result.json>) |
| Debug | 4bars | MANUAL4 | 4 | 4 | 116617 | 4,851 | 1 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-4bars/loop-matrix-retry2/manual4-result.json>) |
| Debug | 4bars | MANUAL6 | 6 | 6 | 4954 | 9,009 | 1 | 2 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-4bars/loop-matrix-retry2/manual6-result.json>) |
| Debug | 4bars | MANUAL8 | 8 | 8 | 25 | 17,447 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-4bars/loop-matrix-retry2/manual8-result.json>) |
| Debug | 4bars | SERIAL | 0 | 0 | 0 | 10,876 | 29 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-4bars/loop-matrix-retry2/serial-result.json>) |
| Debug | 8bars | AUTO | 4 | 4 | 116651 | 4,952 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-8bars/loop-matrix/auto-result.json>) |
| Debug | 8bars | MANUAL2 | 2 | 2 | 111761 | 5,736 | 1 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-8bars/loop-matrix/manual2-result.json>) |
| Debug | 8bars | MANUAL4 | 4 | 4 | 115124 | 5,180 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-8bars/loop-matrix/manual4-result.json>) |
| Debug | 8bars | MANUAL6 | 6 | 6 | 4908 | 9,009 | 1 | 2 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-8bars/loop-matrix/manual6-result.json>) |
| Debug | 8bars | MANUAL8 | 8 | 8 | 26 | 16,380 | 1 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-8bars/loop-matrix/manual8-result.json>) |
| Debug | 8bars | SERIAL | 0 | 0 | 0 | 10,886 | 39 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-8bars/loop-matrix/serial-result.json>) |
| Debug | short | AUTO | 4 | 4 | 337 | 17,638 | 2 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-short/loop-matrix/auto-result.json>) |
| Debug | short | MANUAL2 | 2 | 2 | 1102 | 9,617 | 2 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-short/loop-matrix/manual2-result.json>) |
| Debug | short | MANUAL4 | 4 | 4 | 974 | 16,445 | 4 | 1 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-short/loop-matrix/manual4-result.json>) |
| Debug | short | MANUAL6 | 6 | 6 | 203 | 18,213 | 0 | 2 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-short/loop-matrix/manual6-result.json>) |
| Debug | short | MANUAL8 | 8 | 8 | 219 | 16,276 | 1 | 2 | OVERLOAD | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-short/loop-matrix/manual8-result.json>) |
| Debug | short | SERIAL | 0 | 0 | 0 | 21,230 | 304 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/debug/F-32-loop-short/loop-matrix/serial-result.json>) |
| Release | 1bar | AUTO | 4 | 4 | 112504 | 3,700 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-1bar/loop-matrix/auto-result.json>) |
| Release | 1bar | MANUAL2 | 2 | 2 | 106911 | 4,595 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-1bar/loop-matrix/manual2-result.json>) |
| Release | 1bar | MANUAL4 | 4 | 4 | 114102 | 3,308 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-1bar/loop-matrix/manual4-result.json>) |
| Release | 1bar | MANUAL6 | 6 | 6 | 113641 | 3,086 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-1bar/loop-matrix/manual6-result.json>) |
| Release | 1bar | MANUAL8 | 8 | 8 | 114894 | 3,166 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-1bar/loop-matrix/manual8-result.json>) |
| Release | 1bar | SERIAL | 0 | 0 | 0 | 8,631 | 1 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-1bar/loop-matrix/serial-result.json>) |
| Release | 2bars | AUTO | 4 | 4 | 111357 | 3,665 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-2bars/loop-matrix/auto-result.json>) |
| Release | 2bars | MANUAL2 | 2 | 2 | 107174 | 4,932 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-2bars/loop-matrix/manual2-result.json>) |
| Release | 2bars | MANUAL4 | 4 | 4 | 111847 | 3,363 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-2bars/loop-matrix/manual4-result.json>) |
| Release | 2bars | MANUAL6 | 6 | 6 | 112164 | 3,196 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-2bars/loop-matrix/manual6-result.json>) |
| Release | 2bars | MANUAL8 | 8 | 8 | 112921 | 3,125 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-2bars/loop-matrix/manual8-result.json>) |
| Release | 2bars | SERIAL | 0 | 0 | 0 | 8,949 | 1 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-2bars/loop-matrix/serial-result.json>) |
| Release | 32bars | AUTO | 4 | 4 | 111023 | 3,554 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-32bars/loop-matrix/auto-result.json>) |
| Release | 32bars | MANUAL2 | 2 | 2 | 110202 | 4,417 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-32bars/loop-matrix/manual2-result.json>) |
| Release | 32bars | MANUAL4 | 4 | 4 | 113977 | 3,529 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-32bars/loop-matrix/manual4-result.json>) |
| Release | 32bars | MANUAL6 | 6 | 6 | 112572 | 2,984 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-32bars/loop-matrix/manual6-result.json>) |
| Release | 32bars | MANUAL8 | 8 | 8 | 113295 | 3,133 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-32bars/loop-matrix/manual8-result.json>) |
| Release | 32bars | SERIAL | 0 | 0 | 0 | 8,976 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-32bars/loop-matrix/serial-result.json>) |
| Release | 4bars | AUTO | 4 | 4 | 113457 | 3,624 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-4bars/loop-matrix/auto-result.json>) |
| Release | 4bars | MANUAL2 | 2 | 2 | 112118 | 4,563 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-4bars/loop-matrix/manual2-result.json>) |
| Release | 4bars | MANUAL4 | 4 | 4 | 113979 | 3,283 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-4bars/loop-matrix/manual4-result.json>) |
| Release | 4bars | MANUAL6 | 6 | 6 | 112557 | 3,184 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-4bars/loop-matrix/manual6-result.json>) |
| Release | 4bars | MANUAL8 | 8 | 8 | 112055 | 2,919 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-4bars/loop-matrix/manual8-result.json>) |
| Release | 4bars | SERIAL | 0 | 0 | 0 | 8,271 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-4bars/loop-matrix/serial-result.json>) |
| Release | 8bars | AUTO | 4 | 4 | 112787 | 3,710 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-8bars/loop-matrix/auto-result.json>) |
| Release | 8bars | MANUAL2 | 2 | 2 | 108523 | 4,749 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-8bars/loop-matrix/manual2-result.json>) |
| Release | 8bars | MANUAL4 | 4 | 4 | 114026 | 3,217 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-8bars/loop-matrix/manual4-result.json>) |
| Release | 8bars | MANUAL6 | 6 | 6 | 114099 | 3,017 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-8bars/loop-matrix/manual6-result.json>) |
| Release | 8bars | MANUAL8 | 8 | 8 | 114738 | 3,125 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-8bars/loop-matrix/manual8-result.json>) |
| Release | 8bars | SERIAL | 0 | 0 | 0 | 8,726 | 1 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-8bars/loop-matrix/serial-result.json>) |
| Release | short | AUTO | 4 | 4 | 124804 | 5,746 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-short/loop-matrix/auto-result.json>) |
| Release | short | MANUAL2 | 2 | 2 | 120221 | 7,130 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-short/loop-matrix/manual2-result.json>) |
| Release | short | MANUAL4 | 4 | 4 | 125687 | 5,128 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-short/loop-matrix/manual4-result.json>) |
| Release | short | MANUAL6 | 6 | 6 | 125822 | 4,717 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-short/loop-matrix/manual6-result.json>) |
| Release | short | MANUAL8 | 8 | 8 | 125454 | 4,681 | 0 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-short/loop-matrix/manual8-result.json>) |
| Release | short | SERIAL | 0 | 0 | 0 | 14,098 | 288 | 0 | PASS | [Rohdaten](<../out/qa/dsp-h1/runs/release/F-32-loop-short/loop-matrix/serial-result.json>) |
<!-- phase-h1-measured-end -->
