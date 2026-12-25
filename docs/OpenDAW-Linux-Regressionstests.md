# OpenDAW 1.0.1 – Linux-Regressionstests

Die vollständige Phase-I-Suite lief auf Ubuntu 24.04 x86-64 mit GCC 13.3 und Clang 17, jeweils Debug und Release. CTest verwendete private Profile und Xvfb. Die Build-Verzeichnisse enthalten die registrierten Testkataloge. JUnit und CTest-Textprotokolle halten Fehlermeldungen und Laufzeiten fest. Die Debug-Konfiguration lässt JUCE-Assertions aktiv.

## Vollständige CTest-Läufe auf dem finalen Stand

| Konfiguration | Build | Tests | PASS im Volllauf | FAIL im Volllauf | BLOCKED in CTest | Ergebnis des Nachtests |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| GCC Debug | PASS | 1.705 | 1.698 | 7 | 0 | Bilanz gemäß Volllauf |
| GCC Release | PASS | 1.705 | 1.701 | 4 | 0 | Bilanz gemäß Volllauf |
| Clang Debug | PASS | 1.705 | 1.700 | 5 | 0 | Bilanz gemäß Volllauf |
| Clang Release | PASS | 1.705 | 1.697 | 8 | 0 | 4 Exportprüfungen im Nachtest PASS. Insgesamt 1.701 PASS und 4 offen. |

Jeder Build endete mit Status 0. Die vollständigen CTest-Läufe endeten wegen der ausgewiesenen Fehler mit Status 8. Alle 1.705 Einträge pro Build haben ein Ergebnis. CTest meldete jeweils null deaktivierte und null übersprungene Einträge. [GCC Debug](../out/qa/dsp-i/evidence/results/gcc-debug-final/ctest.xml) · [GCC Release](../out/qa/dsp-i/evidence/results/gcc-release-final/ctest.xml) · [Clang Debug](../out/qa/dsp-i/evidence/results/clang-debug-final/ctest.xml) · [Clang Release](../out/qa/dsp-i/evidence/results/clang-release-final/ctest.xml)

## Vergleich mit Phase H.1 auf Windows QA

Die vorhandenen Windows-H.1-Nachweise umfassen je 222 bestandene Tests in Debug und Release. 200 davon sind auf Linux registriert. Die übrigen 22 sind Windows-spezifische Projektwiederherstellungs- und Sampler-Fälle. Für sie ist der Linux-Status **Windows-spezifisch**. Zusätzliche Fälle aus Phase H.1 sind `devices.directsound_timing`, `dsp_worker.loop_audio` und `dsp_worker.loop_midi`. Der DirectSound-Test auf Linux prüft die gemeinsame Guard-Logik mit einem Mock. Die Windows-Geräteroute bleibt eine Windows-Prüfung.

| H.1-Vergleich | GCC Debug | GCC Release | Clang Debug | Clang Release |
| --- | ---: | ---: | ---: | ---: |
| Gemeinsame Fälle der 222er-Auswahl | 198/200 PASS | 200/200 PASS | 200/200 PASS | 200/200 PASS |
| Zusätzliche H.1-Fälle | 3/3 PASS | 3/3 PASS | 3/3 PASS | 3/3 PASS |

Die beiden Abweichungen zur 222er-Auswahl unter GCC Debug sind `sampler_c.mapping` und `sampler_c.realtime`.

Der Abgleich der vollständigen Registrierungen umfasst 1.836 Windows- und 1.705 Linux-Testnamen. 1.676 Namen sind gemeinsam registriert, 160 nur in den vorliegenden Windows-Katalogen und 29 nur in den Linux-Katalogen. Von den 29 Linux-Einträgen sind zwölf hostabhängige Font- und SoundFont-Prüfungen. [Plattformvergleich der Kataloge](../out/qa/dsp-i/evidence/results/platform-catalogue-comparison.json)

Die übrigen 17 ausdrücklich Linux-spezifischen Testnamen umfassen UTF-8-Audioaufnahme, Lebensdauer von Datei- und Callback-Deskriptoren, UTF-8 im VST3-Scanner und 14 Linux-IPC-Fälle. Der komplette Vergleich weist jeden Fall pro Konfiguration aus. [CTest-Vergleich (CSV)](../out/qa/dsp-i/evidence/results/regression-comparison.csv) · [Maschinenlesbarer Bericht](../out/qa/dsp-i/evidence/results/regression-summary.json)

## Fehler und Abhängigkeiten

Die folgenden vier Befunde ließen sich mit den originalen Windows-H.1-Binärdateien zusätzlich außerhalb der 222er-Auswahl reproduzieren. [Engine und Preset-Audio](../out/qa/dsp-i/windows-regression-comparison/ctest.log) · [Marker-Seek](../out/qa/dsp-i/windows-regression-comparison/markers.xml) · [Preset-Rundlauf](../out/qa/dsp-i/windows-regression-comparison/preset-qa.xml)

| Test | Reproduzierter Befund |
| --- | --- |
| `engine.render` | Beim Seek stimmt der erwartete Quelloffset des WAV-Clips nicht. |
| `markers.seek` | Der Test meldet, dass Marker-Seek Noten freigeben und den Play-Zustand erhalten muss. |
| `instrument_presets.audio` | Nach Stop bleiben Noten aktiv. |
| `instrument_presets.qa_success` | Speichern befördert den Wiederverwendungs-Fingerprint und verliert bei einer unabhängigen Editierung nativen State. |

**Sprachsuche, beide Linux-Debug-Builds.** `localization.language_search` überschritt den CTest-Watchdog von 30 Sekunden. Dieselben fachlichen Assertions bestanden im isolierten GCC-Debug-Diagnoselauf bei 35,7 Sekunden. Der Windows-H.1-Debug-Vergleich bestand innerhalb des Limits. Der CTest-Timeout bleibt in beiden Linux-Debug-Bilanzen als FAIL erhalten. [Linux-Diagnoselauf](../out/qa/dsp-i/evidence/results/debug-language-search-diagnostics/console.log) · [Windows-Vergleich](../out/qa/dsp-i/windows-regression-comparison/debug-sampler-localization/results.json)

**Sampler-Streaming, GCC Debug.** Bei 64 Stimmen, 256 Samples und 48 kHz beträgt das Zeitbudget 5.333 µs. `sampler_c.mapping` meldete ein p99 von 5.370 µs und fünf Budgetüberschreitungen. `sampler_c.realtime` meldete ein p99 von 5.646 µs und 249 Überschreitungen. Beide Läufe meldeten null Underruns, null Allokationen und null Datei-I/O im Echtzeitpfad. Unter Clang Debug, GCC Release, Clang Release und im Vergleichslauf mit den ursprünglichen Windows-Debug-Binärdateien bestanden beide Fälle. Da Betriebssystem, Compiler und Rechner im Vergleich variieren, bleibt die Ursache der Zeitdifferenz offen. [Linux-JUnit](../out/qa/dsp-i/evidence/results/gcc-debug-final/ctest.xml) · [Windows-Mapping](../out/qa/dsp-i/windows-regression-comparison/debug-sampler-localization/sampler_c.mapping/stdout.log) · [Windows-Echtzeit](../out/qa/dsp-i/windows-regression-comparison/debug-sampler-localization/sampler_c.realtime/stdout.log)

Vier unabhängige Export-Metadatenprüfungen benötigen Python Mutagen. Der letzte vollständige Clang-Release-Lauf hatte den privaten Python-Pfad beim Start noch nicht geerbt. Die vier Fälle meldeten `ModuleNotFoundError`. Im Nachtest mit derselben Build-Konfiguration, den originalen CTest-Befehlen und Mutagen 1.46.0 bestanden sie alle. Die Rohbilanz des vollständigen Laufs bleibt im JUnit erhalten. [Clang-Release-Nachtest](../out/qa/dsp-i/evidence/results/clang-release-mutagen/ctest.xml)

Die optionale externe MIDI-Referenz `LEISERIE.MID` war auf Linux nicht vorhanden. Ihr optionaler datensatzgebundener Anteil bleibt **BLOCKED**. Die gewöhnlichen MIDI- und Loop-Prüfungen bleiben davon unabhängig.

## Gezielte Nachweise

- **DSP und Schutzpfade.** 21 ausgewählte Testfälle bestanden in GCC Debug. Sie decken Worker-Pool, Scheduler, Leases, Fristen, Überlast, Ressourcenfreigabe, Bus-Summation, Moduswechsel, Audio- und MIDI-Loop sowie Offline-Rendern ab. [DSP-JUnit](../out/qa/dsp-i/evidence/results/dsp-early/ctest.xml)
- **MCP und IPC.** 21 ausgewählte Testfälle bestanden in GCC Debug. Die abschließende Prüfung aller 13 DSP-Werkzeuge umfasst Einstellungen, Moduswechsel, Worker-Snapshots und Fehlerantworten sowie die Lesezugriffe über HTTP. [IPC-JUnit](../out/qa/dsp-i/evidence/results/mcp-ipc-early/ctest.xml) · [DSP-MCP-Nachweis](../out/qa/dsp-i/evidence/results/dsp-mcp-targeted/console.log)
- **Geräte-Voreinstellungen.** Der neue Test ersetzt die DSP-Einstellungsdatei innerhalb derselben Sekunde. GCC Release verarbeitet die Änderung mit der vollen Dateisystem-Zeitauflösung. [Portabilitäts-JUnit](../out/qa/dsp-i/evidence/results/gcc-release-portability-retest/ctest.xml)
- **VST3-Worker.** Ein absichtlich blockierter Helper wurde beendet. Die nächste isolierte Instanz lieferte ein PCM-Signal und 22.606 Bytes Plugin-State. [Wiederanlaufprotokoll](../out/qa/dsp-i/evidence/results/local-vst3-lifetime-retest/app.log)

## Compilerwarnungen

Die Zahlen zählen aufgezeichnete Warnzeilen aus Erstbuilds und Wiederholungen. Wiederholte Warnungen aus denselben Headern sind enthalten.

| Konfiguration | Warnzeilen | Häufigste Kategorien |
| --- | ---: | --- |
| GCC Debug | 1.524 | `-Wdeprecated-declarations`, `-Wunused-result` |
| GCC Release | 1.555 | `-Wdeprecated-declarations`, `-Wunused-result` |
| Clang Debug | 7.404 | `-Winconsistent-missing-override`, `-Wdeprecated-declarations`, `-Wunused-result`, `-Wswitch`, `-Wshift-negative-value` |
| Clang Release | 7.400 | `-Winconsistent-missing-override`, `-Wdeprecated-declarations`, `-Wunused-result`, `-Wswitch`, `-Wshift-negative-value` |

GCC Release meldete außerdem einmal `-Wstringop-overflow` am von `OggVorbisDecoder::validatePages` verwendeten `pread`-Pfad. Der betreffende Quellpfad gehört zum unveränderten H.1-Bestand. Der Warnbefund bleibt dokumentiert. [Warnstatistik und Beispiele](../out/qa/dsp-i/evidence/results/compiler-warnings.json) · [GCC-Release-Buildprotokoll](../out/qa/dsp-i/evidence/logs/gcc-release-build.log)
