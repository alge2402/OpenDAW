# OpenDAW 1.0.1 · Audio-Timing

DirectSound lieferte auf Windows QA mit Realtek bei nominell 48 kHz mit 64 Frames rund 261.000 bis 265.000 Callback-Frames pro Sekunde. Eine Strecke von 16 Songsekunden erreichte OUT in rund vier Sekunden Messzeit. Bei 128 Frames wurden ungefähr 76.650 bis 77.241 Callback-Frames pro Sekunde erfasst. Der Treiber meldete dabei teilweise null XRuns. [Phase-H-Gerätevergleich](Multicore-DSP-Belastungstests.md)

JUCE meldet für DirectSound die beim Öffnen gespeicherte Samplerate und die auf ein Vielfaches von acht abgerundete Blockgröße. Die Anzahl übergebener Samples folgt dieser Blockgröße. Der JUCE-Ausgabepfad fordert einen sekundären Ringpuffer mit 16 Blöcken an. Bei 16-Bit-Stereo entsprechen 64 Callback-Frames 1.024 Ringpuffer-Frames beziehungsweise 4.096 Bytes. Bei 128 Callback-Frames sind es 2.048 Frames beziehungsweise 8.192 Bytes. Der Backend-Thread fragt die Puffer-Cursor ab, berücksichtigt verstrichene Zeit und synchronisiert bei Überschreiten seiner Wartefrist nach. Die interne Hardware-Samplerate, der Kernel-Puffer und der konkrete Resync-Verlauf erfordern eine Treiber- oder Loopback-Messung. [JUCE-DirectSound](../out/vendor/juce/modules/juce_audio_devices/native/juce_DirectSound_windows.cpp)

In den historischen 16 Aufzeichnungen liegt der Median der Callback-Abstände je Lauf bei 30–42 µs für 64 Frames und 61–84 µs für 128 Frames. Der Sollabstand bei regelmäßiger Zustellung wäre 1.333 bzw. 2.667 µs. Die Aufrufe traten in Gruppen auf. Für die Rate zählt deshalb die Summe der gelieferten Frames über das gesamte Zeitfenster. [Auswertung der Callback-Zeitstempel](../out/qa/dsp-h1/device-timing-comparison.json)

Eine separate, stumme DirectSound-Messung am selben Realtek-Endpunkt bestätigt mit `GetCaps` die sekundären Puffergrößen von 4.096, 8.192, 16.384 und 32.768 Bytes. `GetFormat` liefert für Primär- und Sekundärpuffer jeweils 48.000 Hz. Bei der 128-Frame-Geometrie zeigte der DirectSound-Abspielcursor rund 48.008 Frames/s, während JUCE in Phase H rund 77.000 Callback-Frames/s lieferte. Bei 64 Frames war auch die Cursor-Messung auffällig. Der Cursorwert ist aus dem sekundären Ringpuffer abgeleitet und misst den Hardware-DAC-Takt nicht unmittelbar. [DirectSound-Puffer und Cursor](../out/qa/dsp-h1/device-inventory/directsound-buffers.csv)

Die Engine führt ihre musikalische Zeit aus den verarbeiteten Samples und der beim Start gemeldeten Samplerate fort. Dieselbe Zeit steuert MIDI und Transportposition. Phase H.1 lehnt DirectSound bis 64 Frames sowie bis 128 Frames bei 48 kHz und darüber ab. Eine automatische Ratenwahl mit so kleinem Puffer wird ebenfalls abgelehnt. Die Prüfung deckt die Anfrage und die nach dem Öffnen gemeldete Geometrie ab. Die Meldung in der Geräteverwaltung nennt einen Puffer ab 256 Samples oder WASAPI. [Geräteverwaltung](../src/devices/JuceAudioService.cpp)

Der Gerätetest injiziert einen JUCE-Testtreiber. Er prüft die Ablehnung der beiden kleinen Puffer, eine unerwartet klein ausgehandelte Geometrie und den erfolgreichen 256-Frame-Callback bei 48 kHz mit einem Budget von 5.333 µs. Mit dieser Geometrie erreicht der Transport OUT genau bei Tick 192. [Regression](../tests/DeviceThreadTests.cpp)

Der Hardwarevergleich protokolliert Anforderung, effektive Rate und Puffer, verarbeitete Frames, Callback-Zeitabstände, Transportposition und OUT. Für die Zeit bis OUT wird bei nachgewiesenem `out_marker` die Spanne vom Wechsel zu Play bis zum zugehörigen Reset im Callback-Trace ausgewertet. Das Testprojekt definiert 16 Songsekunden bis OUT. Bei fehlendem XRun-Zähler erscheint „nicht gemeldet“ in der Benchmarkmatrix. [Hardware-Rohdaten](../out/qa/dsp-h1/device-inventory) · [Benchmarkmatrix](Multicore-DSP-Benchmarkmatrix.csv)

<!-- phase-h1-measured-start -->
## Windows QA in Phase H.1

| Build | Treiber | Hz | Frames | Frames je Sekunde | Median Abstand, µs | Max. Abstand, µs | XRuns | Stopp | Start bis OUT, s | Beleg |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Debug | DirectSound | 48000.0 | 256 | 48 016 | 8 896 | 11 871 | 0 | out_marker | 15,991 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/A-8/device-DirectSound-256/serial-1-result.json>) |
| Debug | DirectSound | 48000.0 | 512 | 48 001 | 10 025 | 21 652 | 0 | out_marker | 15,991 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/A-8/device-DirectSound-512/serial-1-result.json>) |
| Debug | Windows Audio (Exclusive Mode) | 48000.0 | 256 | 48 000 | 5 332 | 7 584 | nicht gemeldet | out_marker | 15,995 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/A-8/device-Windows Audio (Exclusive Mode)-256/serial-1-result.json>) |
| Debug | Windows Audio (Low Latency Mode) | 48000.0 | 480 | 48 000 | 10 003 | 13 735 | nicht gemeldet | out_marker | 15,990 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/A-8/device-Windows Audio (Low Latency Mode)-480/serial-1-result.json>) |
| Debug | Windows Audio | 48000.0 | 480 | 48 000 | 10 004 | 13 739 | nicht gemeldet | out_marker | 15,990 | [Rohdaten](<../out/qa/dsp-h1/runs/debug/A-8/device-Windows Audio-480/serial-1-result.json>) |
| Release | DirectSound | 48000.0 | 256 | 48 291 | 8 440 | 14 457 | 2 | out_marker | 15,870 | [Rohdaten](<../out/qa/dsp-h1/runs/release/A-8/device-DirectSound-256/serial-1-result.json>) |
| Release | DirectSound | 48000.0 | 512 | 48 018 | 10 091 | 21 925 | 0 | out_marker | 15,991 | [Rohdaten](<../out/qa/dsp-h1/runs/release/A-8/device-DirectSound-512/serial-1-result.json>) |
| Release | Windows Audio (Exclusive Mode) | 48000.0 | 256 | 48 000 | 5 333 | 7 474 | nicht gemeldet | out_marker | 15,995 | [Rohdaten](<../out/qa/dsp-h1/runs/release/A-8/device-Windows Audio (Exclusive Mode)-256/serial-1-result.json>) |
| Release | Windows Audio (Low Latency Mode) | 48000.0 | 480 | 48 000 | 10 004 | 14 033 | nicht gemeldet | out_marker | 15,990 | [Rohdaten](<../out/qa/dsp-h1/runs/release/A-8/device-Windows Audio (Low Latency Mode)-480/serial-1-result.json>) |
| Release | Windows Audio | 48000.0 | 480 | 48 000 | 10 004 | 10 880 | nicht gemeldet | out_marker | 15,990 | [Rohdaten](<../out/qa/dsp-h1/runs/release/A-8/device-Windows Audio-480/serial-1-result.json>) |

| Build | DirectSound-Anfrage bei 48 kHz | Gerät läuft | Gerätemeldung | Beleg |
| --- | --- | --- | --- | --- |
| Debug | 64 | nein | DirectSound: Für diese Samplerate ist der kleine Audiopuffer unzuverlässig. 256 Samples oder mehr bzw. WASAPI wählen. | [Geräteinventar](<../out/qa/dsp-h1/device-inventory/debug/device.json>) |
| Debug | 128 | nein | DirectSound: Für diese Samplerate ist der kleine Audiopuffer unzuverlässig. 256 Samples oder mehr bzw. WASAPI wählen. | [Geräteinventar](<../out/qa/dsp-h1/device-inventory/debug/device.json>) |
| Release | 64 | nein | DirectSound: Für diese Samplerate ist der kleine Audiopuffer unzuverlässig. 256 Samples oder mehr bzw. WASAPI wählen. | [Geräteinventar](<../out/qa/dsp-h1/device-inventory/release/device.json>) |
| Release | 128 | nein | DirectSound: Für diese Samplerate ist der kleine Audiopuffer unzuverlässig. 256 Samples oder mehr bzw. WASAPI wählen. | [Geräteinventar](<../out/qa/dsp-h1/device-inventory/release/device.json>) |
<!-- phase-h1-measured-end -->
