# Native und isolierte VST3-Audioverarbeitung

Die Phase-G-Masterdateien des 64-Takt-EDM-Projekts hatten RMS 0,026264071508 nativ und 0,028809843941 isoliert. Die Differenz von 9,69 % trat in den aktiven Bassabschnitten ab Takt 9 auf. Die Gegenprobe isolierte ausschließlich VSTi-Synth Sub Bass und verwendete in beiden Läufen denselben Projektstand, dieselbe MIDI-Sequenz und dieselben Effektzustände. [Phase-G-Messwerte](../out/qa/dsp-g/pcm-comparisons.json)

## Signalweg im Diagnosefenster

Die Messung verwendet die 261.818 exportierten Frames von Takt 9 bis einschließlich Takt 11 bei 48 kHz. Die Offline-Diagnose zählt akzeptierte MIDI-Noten und misst Kanalpegel vor und nach den Inserts sowie am Mixerausgang. Die tabellierten Werte sind RMS links. Pro Messspur ist die Latenz am jeweiligen Abgriff unterschiedlich, deshalb kann im selben Masterfenster ein anderer Rand der Einzelspur enthalten sein.

| Messpunkt | Vor Korrektur nativ | Vor Korrektur nur Sub Bass isoliert | Nach Korrektur nativ | Nach Korrektur nur Sub Bass isoliert |
| --- | ---: | ---: | ---: | ---: |
| Sub Bass, akzeptierte MIDI-Noten | 12 | 12 | 12 | 12 |
| Sub Bass, Instrument | 0,11499336 | 0,11506853 | 0,11499336 | 0,11506853 |
| Bass-Bus, vor Ducking | 0,03689480 | 0,03691887 | 0,03689480 | 0,03691887 |
| Bass-Bus, nach Ducking | 0,01947848 | 0,02388412 | 0,01936871 | 0,01936891 |
| Master, nach Limiter | 0,02617181 | 0,02962317 | 0,02609331 | 0,02609331 |

Die kompensierten Sub-Bass-Einzelspurdateien vor dem Bus waren bereits vor der Korrektur samplegenau gleich. Die Stereo-Masterdateien desselben Fensters hatten dagegen RMS 0,026480832389 und 0,029895022436. Diese Gegenprobe grenzt den Unterschied auf den Weg hinter dem Instrument und der Shared-Memory-Ausgabe ein. Sie erfasst keine getrennte Kopie der herstellerinternen Rohdaten. [Native Bus-Messung](../out/qa/dsp-g1/signal-native-auto-v2/stages.tsv) · [Isolierte Bus-Messung](../out/qa/dsp-g1/signal-subbass-auto-v2/stages.tsv) · [Einzelspuren vor dem Bus](../out/qa/dsp-g1/edm-stems-iso)

## Korrektur und Gegenproben

Der Bass-Bus empfing das verzögerte Signal mit der unverschobenen Transportposition. VSTi-FX Ducking moduliert anhand des Songrasters und traf dadurch im isolierten Lauf eine andere Stelle der Basswellenform. OpenDAW bestimmt jetzt am Eingang jedes Inserts die Transportposition aus der kumulierten Eingangsverzögerung. Mixerautomation verwendet die Position des Signals hinter dem Latenzausgleich. Der isolierte Prozess erhält den genauen Hostkontext jedes VST3-Quantums über Shared Memory, einschließlich Tempo, Taktart und Sampleposition. [Plugin-Graph](../src/engine/PluginGraph.cpp) · [Mixer](../src/engine/MixerRuntime.cpp) · [IPC](../src/plugins/LocalVst3Ipc.h)

| Vergleich nach Korrektur | Natives RMS | Isoliertes RMS | Maximale Sampledifferenz |
| --- | ---: | ---: | ---: |
| OpenDAW QA Sine über Bass-Bus und Master, 261.818 Frames | 0,005409887234 | 0,005409887234 | 0 |
| EDM, nur Sub Bass isoliert, 261.818 Frames | 0,026403236546 | 0,026403236546 | 0 |
| EDM, alle zwölf VST3-Instrumenteninstanzen isoliert, 261.818 Frames | 0,026403236546 | 0,026403261500 | 0,000075772 |

Die reine Sub-Bass-Gegenprobe und das deterministische QA-Instrument stimmen kanal- und samplegenau überein. Bei allen isolierten Instanzen bleibt im Diagnosefenster eine RMS-Differenz von rund 0,000095 % und ein kleiner Sample-Rest. Eine konkrete Zufallsursache für diesen Rest ist nicht nachgewiesen. Die Testdateien stufen Nicht-Endlichkeit, Kanalzuordnung, State-Roundtrip und Transportstopp getrennt ein. [Deterministischer Vergleich](../out/qa/dsp-g1/signal-sine-isolated-auto-v3/stages.tsv) · [Alle isolierten Instanzen](../out/qa/dsp-g1/signal-all-isolated-auto-fixed/stages.tsv)

Die separate Probe mit Mono-Hauptausgang von OpenDAW QA Sine spiegelt denselben Samplewert auf beide Stereokanäle. Alle 261.818 Frames sind auch zwischen nativem und isoliertem Modus identisch, bei RMS 0,011107137050. [Mono nativ](../out/qa/dsp-g1/signal-sine-mono-native-auto/stages.tsv) · [Mono isoliert](../out/qa/dsp-g1/signal-sine-mono-isolated-auto/stages.tsv)

## Vollständige EDM-Exporte

| 64-Takt-Master | RMS | Peak FS | Frames |
| --- | ---: | ---: | ---: |
| Nativ SERIAL | 0,026207479711 | 0,308991909027 | 5.585.455 |
| Isoliert AUTO | 0,026207417096 | 0,308991909027 | 5.585.455 |

Die RMS-Abweichung fiel von +9,69 % auf −0,000239 %. Über den gesamten Master beträgt die maximale Sampledifferenz 0,000475325 FS, der RMS der Sampledifferenz 0,0000360503 FS. Beide Dateien bestehen aus endlichen Samples. Der verbleibende Rest ist im Vergleichsprotokoll ausgewiesen. [Messwerte und PCM-Vergleich](../out/qa/dsp-g1/phase-g1-measurements.json)

Alle 14 nativen SERIAL- und isolierten AUTO-Stems lieferten messbares Audio. Die SHA-256-Werte der 14 jeweils zugehörigen PCM-Dateien stimmen paarweise überein. Damit liegt der messbare Master-Rest hinter den Einzelspurabgriffen im gemeinsamen Bus- und Masterpfad. Beide vollständigen Läufe stoppten bei Takt 65 mit null aktiven Noten, leerer Live-MIDI-Warteschlange und einem Ausgangspeak von 0 FS. [Native Stems](../out/qa/dsp-g1/edm-final-native-serial/stems.json) · [Isolierte Stems](../out/qa/dsp-g1/edm-final-iso-auto/stems.json)
