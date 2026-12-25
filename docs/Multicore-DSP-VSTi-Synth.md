# VSTi-Synth aus dem Mixcraft-Testverzeichnis

**OpenDAW 1.0.1 · Phase G · Windows QA · Windows x64 Debug**

Die Bestandserfassung ergibt **990 Factory-Presets und Kits**. Fünf Editoren zeigen die Anzahl direkt. Für die übrigen Module wurden Factory-ID-Zeichenketten aus den installierten Binärdateien ausgewertet und bekannte Editor-Kennungen herausgefiltert. Für die Mehrzahl der Presets steht der individuelle Audio- und State-Durchlauf offen.

| Instrument | Erwartet | Erfasst | Nachweis | Editor |
| --- | --- | --- | --- | --- |
| Analog | 120 | 120 | Factory-IDs der installierten Binärdatei | [Screenshot](../out/qa/dsp-g/lifecycle/076-VSTi-Synth%20Analog/editor.jpeg) |
| Atmosphere | 100 | 100 | Factory-IDs der installierten Binärdatei | [Screenshot](../out/qa/dsp-g/lifecycle/077-VSTi-Synth%20Atmosphere/editor.jpeg) |
| Drums | 30 | 30 | Factory-IDs der installierten Binärdatei | [Screenshot](../out/qa/dsp-g/lifecycle/078-VSTi-Synth%20Drums-binary/editor-midi-map.jpeg) |
| FM | 120 | 120 | Factory-IDs der installierten Binärdatei | [Screenshot](../out/qa/dsp-g/lifecycle/079-VSTi-Synth%20FM/editor.jpeg) |
| Kick | 80 | 80 | Editor-Anzeige; 81 übereinstimmende Binär-IDs | [Screenshot](../out/qa/dsp-g/lifecycle/080-VSTi-Synth%20Kick/editor.jpeg) |
| Pluck | 100 | 100 | Editor-Anzeige; 101 übereinstimmende Binär-IDs | [Screenshot](../out/qa/dsp-g/lifecycle/081-VSTi-Synth%20Pluck/editor.jpeg) |
| Riser | 80 | 80 | Factory-IDs der installierten Binärdatei | [Screenshot](../out/qa/dsp-g/lifecycle/082-VSTi-Synth%20Riser/editor.jpeg) |
| Sub Bass | 60 | 60 | Editor-Anzeige; 62 übereinstimmende Binär-IDs | [Screenshot](../out/qa/dsp-g/lifecycle/083-VSTi-Synth%20Sub%20Bass/editor.jpeg) |
| SuperSaw | 150 | 150 | Editor-Anzeige | [Screenshot](../out/qa/dsp-g/lifecycle/084-VSTi-Synth%20SuperSaw/editor.jpeg) |
| Wavetable | 150 | 150 | Editor-Anzeige; 150 übereinstimmende Binär-IDs | [Screenshot](../out/qa/dsp-g/lifecycle/085-VSTi-Synth%20Wavetable/editor.jpeg) |

Die 12 EDM-Synth-Instanzen laden die zehn Instrumente mit eindeutiger Class-ID. Hinzu kommen je eine zweite SuperSaw- und Wavetable-Instanz. Die Windows-Modulliste des QA-Prozesses enthält die binären Dateipfade des Mixcraft-Ordners und ihre SHA-256-Werte. Die Editor-Einzeltests dokumentieren Öffnen, Laden, erneutes Öffnen, MIDI-Stichprobe, Zustandsaufnahme, Neuanlage und kontrollierten Prozessabschluss. Einzelne Hosts überschritten im parallelen QA-Betrieb die GUI-Pulsgrenze.

Die Plugin-eigenen Browser bestätigten unter anderem Granite Floor, Cedar Veil, Dry Circuit und Aluminum Fold als geladene Presets. Drums zeigt die Pads auf MIDI 35, 36, 38, 39, 42 und 46. Die EDM-Drumspur nutzt 38, 42 und 46. Die Riser-Spur verwendet lange Noten passend zur sichtbaren Acht-Beat-Einstellung. Die Atmosphere-Spur enthält mehrtaktige Noten mit anschließender Ausklangzeit.

Bei den Synths meldet der MCP-VST3-Programmselektor keine benannten Programme. Die internen Browser bieten eigene Factory-Presets. Der automatisierte Durchlauf der 990 Zustände über diese MCP-Oberfläche war damit blockiert. Die Echtzeit-Varianten der Einzel- und Mehrinstanztests und die vollständige Windows-DPI-Matrix bei 100, 125, 150 und 200 Prozent bleiben offen. Die Screenshots zeigen die Editoren bei regulärer Skalierung des Testrechners.

Die MIDI-Stichprobe verwendet pro Instrument dessen Werkszustand und vergleicht jeweils eine Eingangsänderung mit dem gleichen Baseline-Render. Gleiche PCM-Daten weisen auf fehlende hörbare Reaktion in dieser Konfiguration hin. Eine andere Preset-Konfiguration kann anders reagieren.

| Synth | MIDI-Renders | Render erfolgreich | Abweichung zum Basissignal | Beleg |
| --- | --- | --- | --- | --- |
| Analog | 13 | 13 | 9 | [Controller und Noten](../out/qa/dsp-g/midi-check-final/Analog/results.json) |
| Atmosphere | 13 | 13 | 7 | [Controller und Noten](../out/qa/dsp-g/midi-check-recheck/Atmosphere/results.json) |
| Drums | 13 | 13 | 4 | [Controller und Noten](../out/qa/dsp-g/midi-check-final/Drums/results.json) |
| FM | 13 | 13 | 7 | [Controller und Noten](../out/qa/dsp-g/midi-check-final/FM/results.json) |
| Kick | 13 | 13 | 3 | [Controller und Noten](../out/qa/dsp-g/midi-check-final/Kick/results.json) |
| Pluck | 13 | 13 | 8 | [Controller und Noten](../out/qa/dsp-g/midi-check-final/Pluck/results.json) |
| Riser | 13 | 13 | 6 | [Controller und Noten](../out/qa/dsp-g/midi-check-final/Riser/results.json) |
| Sub Bass | 13 | 13 | 7 | [Controller und Noten](../out/qa/dsp-g/midi-check-final/Sub%20Bass/results.json) |
| SuperSaw | 13 | 13 | 7 | [Controller und Noten](../out/qa/dsp-g/midi-check-final/SuperSaw/results.json) |
| Wavetable | 13 | 13 | 7 | [Controller und Noten](../out/qa/dsp-g/midi-check-final/Wavetable/results.json) |

Die native Offline-Matrix erhöht die Zahl geladener Instanzen je Instrument nacheinander auf 1, 2, 4 und 8. Pro Stufe vergleichen die Läufe SERIAL, AUTO, MANUAL 2, MANUAL 4 und MANUAL 8. Die Spalte Neuladungen zählt Änderungen der Live-Ladeoperationen nach der jeweiligen Umschaltung. Die Audiografen für den Offline-Export sind unabhängige Instanzen.

| Synth | Instanzzahlen | Exporte OK | Läufe | Bytegleiche PCM-Sätze | Vollständige Sätze | Neuladungen | Beleg |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Analog | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/Analog/matrix.json) |
| Atmosphere | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/Atmosphere/matrix.json) |
| Drums | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/Drums/matrix.json) |
| FM | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/FM/matrix.json) |
| Kick | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/Kick/matrix.json) |
| Pluck | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/Pluck/matrix.json) |
| Riser | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/Riser/matrix.json) |
| Sub Bass | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/Sub%20Bass/matrix.json) |
| SuperSaw | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/SuperSaw/matrix.json) |
| Wavetable | 1, 2, 4, 8 | 20 | 20 | 4 | 4 | 0 | [Messungen](../out/qa/dsp-g/instance-matrix/Wavetable/matrix.json) |

Isoliert liefen im 18-Takt-Ausschnitt 12 Synth-Instanzen. Der Host meldete `local_isolated` für alle zugehörigen Slots. Die drei Offline-Exporte sind bytegleich. Das komplette isolierte EDM-Projekt erreichte in AUTO out_marker bei Takt 65. Die isolierte Editorprüfung bleibt offen.

| Modus | Effektive Worker | Renderzeit s | Frames | SHA-256 |
| --- | --- | --- | --- | --- |
| serial | 0 | 19,196 | 1570909 | 41f4c451b476f848be2c279a03907aaf28e58cdd830454848355fc58e8458eb2 |
| auto | 12 | 18,439 | 1570909 | 41f4c451b476f848be2c279a03907aaf28e58cdd830454848355fc58e8458eb2 |
| manual4 | 4 | 17,842 | 1570909 | 41f4c451b476f848be2c279a03907aaf28e58cdd830454848355fc58e8458eb2 |

| Isolierter Mehrinstanztest | Läufe | Erfolgreich | Beleg |
| --- | --- | --- | --- |
| SuperSaw | 12 | 12 | [Messungen](../out/qa/dsp-g/instance-matrix-isolated/SuperSaw/matrix.json) |
| Wavetable | 12 | 12 | [Messungen](../out/qa/dsp-g/instance-matrix-isolated/Wavetable/matrix.json) |

Im Vergleich zum nativen Master-Präfix desselben Projekts liegt der isolierte 18-Takt-Ausschnitt bei einem RMS von 0,024489 gegenüber 0,022171. Im vollständigen Vergleich liegen natives und isoliertes RMS bei 0,026264 und 0,028810. Die Abweichung bleibt Gegenstand der Kompatibilitätsprüfung. [Sampleweiser Vergleich](../out/qa/dsp-g/pcm-comparisons.json)

[Factory-Bestand und aufgelöste IDs](../out/qa/dsp-g/synth-factory-inventory.json) · [Isolierte Slot-Zustände](../out/qa/dsp-g/edm-isolated/track-health.json) · [Editor-Screenshots und Einzelprotokolle](../out/qa/dsp-g/lifecycle)
