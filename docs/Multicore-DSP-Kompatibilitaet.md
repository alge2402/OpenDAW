# OpenDAW 1.0.1 – Multicore-DSP-Kompatibilität

**Phase A · serieller Referenzpfad und Abnahmegrenzen**

Die Phase-A-Sonde verwendet aktuelle Windows-x64-Debug-Audioobjekte und den dazugehörigen unveränderten Scanner. Sie weist keine Multicore-Freigabe nach. Vor dem Anheben einer Kategorie muss der Vergleich von serieller und paralleler Ausführung die Audioausgabe und den normalen VST3-Lebenszyklus abdecken.

| Kategorie | Stand der Referenz und Einschränkung |
| --- | --- |
| SoundFont | QA project A referenziert neun Banken für 14 MIDI-Spuren. Die neun Banken wurden ohne Ladefehler gemeldet. Die verfügbare komplette Referenz deckt Bank-Sharing unter serieller Ausführung ab. Die Parallelabnahme soll unabhängige Stimmenzustände, Bank-Sharing, Program Changes, Sustain, Loop und Graphwechsel prüfen. [Neon-Protokoll](../out/qa/dsp-a-20261218/neon/probe.log) · [SoundFont.cpp](../src/instruments/SoundFont.cpp) |
| Nativer Sampler | Bestehende Sampler- und Export-Fixtures sowie historisches Windows QA-Drumkit zeigen den seriellen Grundpfad. Die beiden ausgewählten Referenzsongs enthalten keine nativen Sampler-Spuren. Paralleltest für eigenständige und geteilte Streamquellen, Consumer-Exhaustion, Choke, Round Robin und Stop separat erforderlich. [SamplerTests.cpp](../tests/SamplerTests.cpp) · [Windows QA-Testbericht](../TEST_REPORT_1.0.1.md) |
| Native VST3-FX im Referenzsong | QA project A lud Raum, Replika, Driver und Choral. Host meldete je Slot 32 Samples Latenz, null `skipped` und 80 `droppedMidi` nach dem Live-Lauf. `droppedMidi` ist ein Host-Sammelzähler und kein Nachweis verlorener Instrumentennoten. Der Offline-Export gelang. [Neon-Protokoll](../out/qa/dsp-a-20261218/neon/probe.log) · [Vst3Host.cpp](../src/plugins/Vst3Host.cpp) |
| Isolierte VST3 | Bestehende QA-Plugins decken nativ und isoliert Stop sowie Arpeggiator ab. Windows-IPC-Proxy und Laufzeithelper haben einen eigenen Datenpfad. Der Phase-A-Neon-Song nutzt native Slots. Playback kann Worker-Blöcke verlieren, wenn ein Helper verspätet antwortet. Das muss im späteren Vergleich getrennt von lokalen DSP-Deadlines gezählt werden. [Transport-Tests](../OpenDAW-1.0.1-Transport-Stop-MIDI-Panic.md) · [LocalVst3Processor.h](../src/plugins/LocalVst3Processor.h) |
| VSTi-Synth | Lokal vorhanden: SuperSaw, Sub Bass, Kick, Pluck, Analog, Drums, FM, Wavetable, Atmosphere, Riser. Die separate Phase 14A belegt SDK-Host-PCM, State und Stop in je Debug/Release, einschließlich mehrerer Vorläufe mit Debug-Deadline-Verletzungen für SuperSaw bei 96 kHz/128 Frames. Für OpenDAW ist Phase G noch offen. [Herstellerprojekt Phase 14A](../../VSTi-Synth/docs/phase-14a-isolated-compatibility.md) · [OpenDAW-Inventar](OpenDAW-1.0.1-Aktueller-Entwicklungsstand.md#eigene-plugin-sammlungen) |
| VSTi-FX | Lokal vorhanden: Chorus, Compressor, DeEsser, Delay, Ducking, Equalizer, Filter, Gate, Limiter, Meter, Multiband, Oscilloscope, Pitch, Reverb, Saturation, Spectrum, Stereo, Transient. Alle 18 lieferten früher endliches PCM im seriellen OpenDAW-Einzeltest. Mehrinstanz, Parallelität, Recall und Sidechain-Busse bleiben Phase-G-Abnahmen. [Einzeltestdaten](../out/mcp-audio-qa/fx-smoke/effects.json) |

## Native Instruments

| Plugin | Aus vorhandenen Belegen und Phase-A-Bezug |
| --- | --- |
| Battery 4 | Historisch wechselnder Moduleinstieg, stummes Default und früheres Host-Metadatenlimit bei 4.145 Parametern. Im QA project B-Zwischenstand als Drumslot vorhanden. |
| Kontakt 8 | Historisch Moduleinstieg-/Preflight-Probleme und stumme bzw. nicht vollständig instanziierte Läufe. Der Electric-Zwischenstand verwendet zwei Kontakt-Slots. Der Produktionsbericht belegt ein früheres Piano ohne hörbares Audio. |
| Massive X / Massive XL | Historisch Timeout beim Modulabbau, manuell geroutetes PCM bei einzelnen isolierten Läufen, stummer bzw. unzureichend belegter Factory-Restore. Kein Massive-X-/XL-Slot in den beiden Phase-A-Referenzen. |
| Massive | Historisch seriell spielbares QA-Instrument, mit dokumentiertem nativem Abbau-Timeout in einer älteren Probe. Massive ist im Electric-Zwischenstand vertreten. |
| Komplete Kontrol | Historisch Moduleinstieg-Timeout bzw. stummes Default. Kein Slot in den gewählten Phase-A-Referenzen. |
| Maschine 3 | Historisch Scanner-Timeout und kein spielbares internes Pattern in der Stopp-QA. Kein Slot in den gewählten Phase-A-Referenzen. |

Im Phase-A-Lauf von QA project B meldete der Host alle 14 nativen Slots als bereit, darunter Battery 4 und beide Kontakt-Instanzen. Der Master-Export gelang und der Testprozess beendete sich mit Exit 0. Kontakt meldete Warnungen zum Restore und beim Abbau. Massive auf Spur „Synth Bass“ (Slot 65) meldete 67 übersprungene Verarbeitungen. Die Mastermessung allein belegt kein hörbares Ergebnis für das einzelne Piano. [Phase-A-Lauflog](../out/qa/dsp-a-20261218/electric/probe.log)

Maßgeblich für frühere Reproduktionen sind die [Timeout-Matrix](../VST3-Plugin-Timeout-Analyse-und-Stabilisierung.md), die [NI-Musikabnahme](../out/qa/ni-music/TEST_REPORT_1.0.1_NI_VST3_MUSIKALISCHE_ABNAHME.md) und die [Stopp-Regression](../OpenDAW-1.0.1-Transport-Stop-MIDI-Panic.md).

## Freigabekriterien je Plugin und Modus

Pro Bundle Version, Klasse, Modulhash, Preset/State-Hash, Spur, Betriebsart, Samplerate, Puffer und genaue Audio-Kopie erfassen. Scan, Instanziierung, aktive Noten mit Note-Off/Sustain, Offline-PCM, Automation, PDC, Save/Reopen, Editor-Anheften/-Schließen, zwei Instanzen sowie normaler Abbau sind einzeln bewertet werden. Deterministische Fixtures zuerst samplegenau prüfen und nach Möglichkeit die Zustellsequenz der MIDI-Events vergleichen. Für nachweislich nicht deterministische Effekte wiederholte Serien messen und Toleranzen für Peak, RMS, Ereignisversatz und PCM-Differenz aus dokumentierten Wiederholungen begründen. Fehlende Presets und blockierte Initialisierung einzeln ausweisen.

Scanner, Editor, Modulabbau, State-Management und Parameter-UI bleiben in ihrem dokumentierten Lifecycle-Kontext. Linux benötigt seine eigenen nativen Bundles und einen dortigen Abnahmenachweis. Windows-Stichproben lassen keine Aussage zu Linux-Kompatibilität der konkreten Herstellerplugins zu. [Steinberg VST3-Threading](https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical%2BDocumentation/API%2BDocumentation/Index.html) · [Threading-Analyse](Multicore-DSP-Threading.md)
