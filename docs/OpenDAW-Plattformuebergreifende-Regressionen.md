# OpenDAW 1.0.1 – Plattformübergreifende Regressionen · Phase J

Vier Phase-I-Fehlfälle ließen sich auf Ubuntu und mit den Windows-H.1-Binärdateien reproduzieren. Die folgenden Analysen und Tests gelten für den gemeinsamen Quellstand.

| Phase-I-Fall | Befund und Phase-J-Prüfung |
| --- | --- |
| `engine.render` | Der WAV-Seek lief nach einem Callback, an dessen Ende das automatisch aus der Clipdauer ermittelte OUT bereits erreicht war. Der Test setzt einen ausdrücklichen späteren OUT-Punkt und prüft den links und rechts unterschiedlichen Quellsamplewert bei laufendem Transport. |
| `markers.seek` | Der Zielmarker lag jenseits des impliziten OUT-Punkts. Die Fixture setzt einen ausdrücklichen späteren OUT-Punkt. Der Test löscht das frühere MIDI-Sink-Flag vor dem Seek und prüft die MIDI-Freigabe, Zielposition und den erhaltenen Play-Zustand. |
| `instrument_presets.audio` | Die Fixture erwartete Nullsamples ab dem ersten Frame nach Stop. Der Test prüft nun den vorhandenen 5-ms-Entklickungsrampenverlauf auf beiden Kanälen, die freigegebene Pluginnote und exakte Stille im restlichen und folgenden Callback. |
| `instrument_presets.qa_success` | Die erste Messung enthielt QA-Offset-PCM vor dem ersten Note-On. Nach Stop unterdrückt die vorhandene MIDI-Ausgangssperre diesen Anteil bis zum nächsten Note-On. Der Test stellt für beide Läufe denselben Startzustand her, vergleicht den gespeicherten mit dem erfassten nativen State und prüft das erwartete Skalieren jedes PCM-Samples durch den Mixer. |

## Weitere Phase-I-Befunde

- Die sprachübergreifende Such- und Persistenzprüfung liest die vollständigen Sprachkataloge mehrmals. Der Linux-Debug-Watchdog für diesen Funktionsfall liegt bei 90 Sekunden. Die Assertions und die übrigen Timeouts gelten weiter. Die aktuelle Clang-Debug-Prüfung benötigte 52,34 Sekunden.
- Vier unabhängige Export-Metadatenprüfungen verwenden Mutagen 1.46.0 aus dem privaten QA-Python-Pfad. Phase-I-Fehler ohne Mutagen sind ein Abhängigkeitsbefund.
- Unter Linux bricht CHOWTapeModel auch in Phase J bei beiden Debug-Scannern in JUCEs `restartComponent`-Nachrichtenthread-Assertion ab. Die beiden Release-Scanner erkennen die vollständige Klasse. Die Debug-Assertion blieb aktiv.

## Linux-Erstläufe

Jeder CTest-Erstlauf enthält genau 1.705 Fälle. Die Nachtests haben eigene Verzeichnisse und verändern ihre Bilanz nicht.

| Build | Bestanden | Fehlgeschlagen | Übersprungen | Fehlfälle | JUnit |
| --- | --- | --- | --- | --- | --- |
| GCC Debug | 1701/1705 | 4 | 0 | `sampler.realtime`, `sampler_c.sharing`, `sampler_c.mapping`, `sampler_c.realtime` | [Rohdaten](../out/qa/dsp-j/evidence/results/ctest/gcc-debug-full/ctest.xml) |
| GCC Release | 1705/1705 | 0 | 0 | — | [Rohdaten](../out/qa/dsp-j/evidence/results/ctest/gcc-release-full/ctest.xml) |
| Clang Debug | 1701/1705 | 4 | 0 | `sampler.realtime`, `sampler_c.sharing`, `sampler_c.mapping`, `sampler_c.realtime` | [Rohdaten](../out/qa/dsp-j/evidence/results/ctest/clang-debug-full/ctest.xml) |
| Clang Release | 1704/1705 | 1 | 0 | `ogg.streaming` | [Rohdaten](../out/qa/dsp-j/evidence/results/ctest/clang-release-full/ctest.xml) |

## Gezielte Nachläufe

| Lauf | Bestanden | Fälle | Fehlfälle | JUnit |
| --- | --- | --- | --- | --- |
| gcc-debug-triage | 11 | 11 | — | [JUnit](../out/qa/dsp-j/evidence/results/ctest/gcc-debug-triage/ctest.xml) |
| gcc-release-triage | 11 | 11 | — | [JUnit](../out/qa/dsp-j/evidence/results/ctest/gcc-release-triage/ctest.xml) |
| clang-debug-triage | 10 | 11 | sampler_c.realtime | [JUnit](../out/qa/dsp-j/evidence/results/ctest/clang-debug-triage/ctest.xml) |
| clang-release-triage | 11 | 11 | — | [JUnit](../out/qa/dsp-j/evidence/results/ctest/clang-release-triage/ctest.xml) |
| clang-release-ogg-retest | 2 | 2 | — | [JUnit](../out/qa/dsp-j/evidence/results/ctest/clang-release-ogg-retest/ctest.xml) |

## Vollständige Wiederholungen mit einem CTest-Job

| Build | Bestanden | Fälle | Fehlfälle | JUnit |
| --- | --- | --- | --- | --- |
| GCC Debug | 1701 | 1705 | sampler.realtime, sampler_c.sharing, sampler_c.mapping, sampler_c.realtime | [JUnit](../out/qa/dsp-j/evidence/results/ctest/gcc-debug-full-retest/ctest.xml) |
| Clang Debug | 1701 | 1705 | sampler.realtime, sampler_c.sharing, sampler_c.mapping, sampler_c.realtime | [JUnit](../out/qa/dsp-j/evidence/results/ctest/clang-debug-full-retest/ctest.xml) |
| Clang Release | 1705 | 1705 | — | [JUnit](../out/qa/dsp-j/evidence/results/ctest/clang-release-full-retest/ctest.xml) |

Clang Release meldete im vollständigen Erstlauf einen Ogg-Streamingfehler. Der getrennte Nachlauf wiederholte sowohl die zugehörige Fixture als auch die Streaming-Prüfung zehnmal erfolgreich. CTest zählt dabei zwei Fälle, die 20 Ausführungen sind im Konsolenprotokoll sichtbar. [Ogg-Nachlauf](../out/qa/dsp-j/evidence/logs/clang-release-ogg-retest.log)

## Sampler-Fristprüfung

Die unveränderte Streaming-Fixture verwendet 128 Zonen und 64 Stimmen mit einer gemeinsam genutzten oder 64 getrennten Quellen. Der RAM-Sampler prüft ebenfalls 64 Stimmen. Die Frist beträgt 5.333 µs. Die Debug-Fehlfälle meldeten null Allokationen. Die Streaming-Befunde meldeten zusätzlich null Decoder-Underruns und null Datei-I/O im Callback. Beide optimierten Release-Builds bestanden diese Fälle. Die Debug-Builds verwenden die CMake-Debug-Flags und SCHED_OTHER im Testbetrieb. Die Zeitüberschreitungen wurden mit dem unveränderten Budget reproduziert.

| Erstlauf | Test | P99 µs | Maximum µs | Fristverletzungen |
| --- | --- | --- | --- | --- |
| GCC Debug | sampler.realtime | 6.511,49 | 6.559,79 | 172 |
| GCC Debug | sampler_c.sharing | 6.497,22 | 7.512,69 | 172 |
| GCC Debug | sampler_c.mapping | 5.685,59 | 5.710,05 | 32 |
| GCC Debug | sampler_c.realtime | 6.317,47 | 6.647,16 | 187 |
| Clang Debug | sampler.realtime | 5.809,73 | 5.844,76 | 59 |
| Clang Debug | sampler_c.sharing | 6.483,21 | 6.596,36 | 57 |
| Clang Debug | sampler_c.mapping | 6.876,40 | 7.045,92 | 229 |
| Clang Debug | sampler_c.realtime | 6.286,17 | 6.344,76 | 201 |

| Build | Nachtest | PASS | FAIL | P99 µs | Fristverletzungen |
| --- | --- | --- | --- | --- | --- |
| Clang Debug | sampler.realtime | 0 | 5 | 6.018,91–6.665,62 | 87–314 |
| Clang Debug | sampler_c.mapping | 0 | 5 | 5.964,80–6.942,09 | 78–215 |
| Clang Debug | sampler_c.realtime | 0 | 5 | 6.276,94–7.023,07 | 95–313 |
| Clang Debug | sampler_c.sharing | 0 | 5 | 6.203,99–6.802,42 | 46–143 |
| GCC Debug | sampler.realtime | 0 | 5 | 5.766,07–6.368,04 | 25–150 |
| GCC Debug | sampler_c.mapping | 0 | 5 | 5.433,23–5.690,19 | 10–34 |
| GCC Debug | sampler_c.realtime | 0 | 5 | 5.798,34–6.569,52 | 23–193 |
| GCC Debug | sampler_c.sharing | 0 | 5 | 5.981,23–6.635,09 | 106–158 |

Je Debug-Konfiguration wurden fünf getrennte Nachläufe mit einem CTest-Job angesetzt. Die JUnit-Dateien erhalten auch die unveränderten Zeitbudgets, Prozessausgaben und die Fälle für Mapping, Sharing und den RAM-Sampler. Die produktiven Prozesse liefen während der Messung weiter. [Nachlaufprotokolle](../out/qa/dsp-j/evidence/results/ctest)

## Windows-Gegenprüfung

Die regulären Windows-x64-Builds verwenden MSVC Debug und Release aus demselben Quellmanifest. In beiden Konfigurationen bestanden 222 von 222 H.1-Vergleichsfällen und acht getrennt ausgewiesene zusätzliche Fälle. Die Auswahl enthält die vier gemeinsamen Regressionen, die zusätzlichen H.1-Transport- und Loop-Fälle und den DSP-MCP-Test. [Debug](../out/qa/dsp-j/windows-debug-regression/ctest.xml) · [Release](../out/qa/dsp-j/windows-release-regression/ctest.xml)

Die Windows-Gegenprüfung der Ducking-Zeitbasis verwendete die H.1-Stereo-Fixture mit aktivem VSTi-FX Ducking. Zwölf Stereo-Läufe und acht Mono-Kontrollläufe mit QA-Sine lieferten bytegleiches Float32-PCM zum zugehörigen H.1-Nachweis. Vier der Stereo-Läufe isolierten zusätzlich das Ducking-Modul. Getestet wurden Debug und Release in SERIAL und AUTO. Das native Linux-Modul fehlt weiterhin. [Windows-Ducking-PCM-Vergleich](../out/qa/dsp-j/windows-ducking/comparison.json)

[Vollständige Linux-Fallliste](../out/qa/dsp-j/evidence/results/linux-case-results.csv) · [Linux-Laufbilanzen](../out/qa/dsp-j/evidence/results/linux-regression-summary.json) · [Windows-Debug-Auswahl](../out/qa/dsp-j/windows-debug-regression/selection.json) · [Windows-Release-Auswahl](../out/qa/dsp-j/windows-release-regression/selection.json)
