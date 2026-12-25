# OpenDAW 1.0.1 · Sampler-Fenster unter Windows

Phase G.2 · Windows QA · Windows x64 Debug

## Einzelne Reproduktionsversuche mit dem unveränderten G.1-Build

Alle 13 ursprünglich fehlgeschlagenen Fälle wurden vor den Änderungen einzeln gestartet. Jeder Fall erhielt einen eigenen CTest-Aufruf und lief in einer seriellen Folge mit einem separaten Testprofil. Die vier `sampler_c`-Fälle führten ihre CTest-Dateivorbereitung erneut aus. Die Zeiten in der Tabelle beziehen sich jeweils auf den eigentlichen Fenstertest.

| Test | Fehler in G.1 | Gegenlauf mit G.1 | Prüfprotokoll |
| --- | --- | --- | --- |
| `sampler.windows.file_load` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 7,15 s | [JUnit](../out/qa/dsp-g2/baseline-sampler.windows.file_load.xml) |
| `sampler.windows.lifetime` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 8,88 s | [JUnit](../out/qa/dsp-g2/baseline-sampler.windows.lifetime.xml) |
| `sampler.windows.switches` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 7,09 s | [JUnit](../out/qa/dsp-g2/baseline-sampler.windows.switches.xml) |
| `sampler.windows.close_loading` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 5,60 s | [JUnit](../out/qa/dsp-g2/baseline-sampler.windows.close_loading.xml) |
| `sampler.windows.dialog_close` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 7,05 s | [JUnit](../out/qa/dsp-g2/baseline-sampler.windows.dialog_close.xml) |
| `sampler.windows.stale_dialog` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 5,85 s | [JUnit](../out/qa/dsp-g2/baseline-sampler.windows.stale_dialog.xml) |
| `sampler.windows.multisample` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 8,41 s | [JUnit](../out/qa/dsp-g2/baseline-sampler.windows.multisample.xml) |
| `sampler.windows.multi_cancel` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 5,41 s | [JUnit](../out/qa/dsp-g2/baseline-sampler.windows.multi_cancel.xml) |
| `sampler.windows.multi_load` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 7,06 s | [JUnit](../out/qa/dsp-g2/baseline-sampler.windows.multi_load.xml) |
| `sampler_c.windows_aiff` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 7,58 s | [JUnit](../out/qa/dsp-g2/baseline-sampler_c.windows_aiff.xml) |
| `sampler_c.windows_flac` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 7,70 s | [JUnit](../out/qa/dsp-g2/baseline-sampler_c.windows_flac.xml) |
| `sampler_c.windows_underflow` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 7,61 s | [JUnit](../out/qa/dsp-g2/baseline-sampler_c.windows_underflow.xml) |
| `sampler_c.windows_close` | 0 Klicks, fremdes Fenster am Zielpunkt | PASS · 8,53 s | [JUnit](../out/qa/dsp-g2/baseline-sampler_c.windows_close.xml) |

Der Fehlertext `Raw click hit another window` kam aus der Win32-Trefferprüfung am Instrumentenbrowser. Der Treiber brach ab, bevor er den ersten Klick zur Sampler-Navigation gezählt hatte. Die größte Lücke zwischen Timer-Aufrufen in diesen Fehlerfällen lag je nach Test zwischen 382 und 585 ms. Das Protokoll enthält weder Fenster-Handle noch Prozess-ID des tatsächlichen Treffers. Ein verdecktes Fenster oder ein temporär verlorenes Ziel ist mit den Daten vereinbar. Der ursprüngliche Auslöser blieb beim Einzelgegenlauf aus. [G.1-Nachprüfung](../out/qa/dsp-g1/regression-final-recheck.xml)

## Einordnung und Korrektur

| Kategorie | Befund |
| --- | --- |
| Programmfehler | Der historische Abbruch erreichte die Wiedergabe-, Datei- und Schließaktionen des Samplers nicht. Die jeweiligen Einzelgegenläufe übten Öffnen, Laden, Dialogbesitz, Fokus, asynchrone Rückrufe, Formatdekodierung, Unterlauf oder Aufräumen tatsächlich aus. |
| Testtreiber | Der alte Treiber prüfte Position und Treffer einmal vor der Mausbewegung. Der eigentliche Tastendruck folgte bei einem späteren Timer-Aufruf ohne erneute Kontrolle des tatsächlichen Mauszeigers. Die Sofortprüfung konnte außerdem beim ersten vorübergehenden Fehlziel abbrechen. |
| Zeitlimit | Alle 13 G.1-Fehler meldeten die Trefferprüfung. Das vorhandene 20-Sekunden-Limit pro Schritt bleibt auch in G.2 aktiv. |
| Testumgebung | Die Einzelreihenfolge mit freiem Testdesktop lief auf derselben G.1-EXE durch. Eine belastbare Zuordnung des früheren Treffers zu einem konkreten Programm ist ohne die damaligen HWND- und PID-Daten offen. |

Der Testtreiber liest bei jedem Versuch Fenstergeometrie, Vordergrund und Zieltreffer neu aus. Vor `SendInput` für den Tastendruck prüft er zusätzlich den tatsächlichen Mauszeiger sowie den eigenen Prozess. Bei vorübergehendem Fokusverlust oder verdecktem Ziel wartet er innerhalb derselben Frist. Die bereits vorgesehene Aktivierung bleibt auf test-eigene Fenster und die dafür markierten Schritte beschränkt. Ein erneuter Abbruch protokolliert Schritt, Zielpunkt, Grenzen, DPI, Handles und Prozess-IDs. Native Mausereignisse, fachliche Assertions, Heartbeat und das ursprüngliche Zeitlimit bleiben Teil der Prüfung. [Testtreiber](../tests/SamplerWindowTests.cpp)

Die Testfälle prüfen weiterhin JUCE-Fokus bei Sampleröffnung, den Host und Fokus des nativen Dateidialogs, Wiederherstellung der Eingabe nach dessen Ende, veraltete Dialogrückrufe sowie das Zerstören von Fenster und Editor während laufender Arbeit. Die Sequenz räumt ihren Timer, gehaltene Eingaben, Render-Thread, MIDI-Router, Hauptfenster und Plugin-Ressourcen auf. Die beiden Heap-Allokationen der G.1-Stackkorrektur werden weiterhin verwendet. [Stackanalyse](Multicore-DSP-Sampler-Stackanalyse.md) · [Windows-Gesamtlauf](../out/qa/dsp-g2/regression-final.xml)

Alle 13 betroffenen Fälle bestanden im Gesamtlauf des regulären G.2-Builds. Sie registrierten jeweils 4 bis 14 echte Mausklicks. Die größte Timer-Lücke unter diesen Fällen lag bei 476,321 ms im Multisample-Ladetest. [Windows-Gesamtlauf](../out/qa/dsp-g2/regression-final.xml)
