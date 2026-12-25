# OpenDAW 1.0.1 – DSP-GUI-Testbericht

**Phase E · Windows QA · Windows x64 Debug · 18. Dezember 2026**

## Prüfumfang

| Bereich | Prüfpunkte |
| --- | --- |
| Audio-Einstellungen | Aufruf aus dem Audio-Menü, drei Modi, unabhängige Echtzeit- und Offline-Auswahl, gesicherte Einstellungen erneut laden, Abbrechen, Wiederherstellen der Standards und Änderung der Worker-Zahl. |
| Moduswechsel | Aufgeschobener Wechsel während der Wiedergabe, bestätigter Live-Wechsel, Rückstellung bei verspätetem Worker aus den Phase-D-Regressionsfällen. |
| Leistungsmonitor | Ansichtsmenü, Statusleiste, nichtmodales Fenster, echte Worker-Zeilen, drei Verlaufszeiten, eigener Testtreiber-Dropout-Zähler, Abschluss der Erfassung nach dem Schließen. |
| MCP und Transport | Der vorhandene MCP-Listener wird bei geöffnetem Monitor geprüft. Zentraler Transportstopp und automatischer OUT-Stopp laufen in den wiederholten Bestandsfällen. |
| Darstellung | Getrennte JUCE-Farbpaletten für Dark und Light. Windows-Skalierung über die nativen DPI-Werte der Testfenster. |
| Linux | Isolierte Übersetzung der acht betroffenen Engine-, Geräte- und GUI-Übersetzungseinheiten mit GCC 13.3 und Clang 17. Die endgültige Worker-Tabelle und das endgültige Einstellungsfenster wurden mit beiden Compilern erneut übersetzt. Die Linux-GUI- und Audioabnahme ist für nach Phase H vorgesehen. [Kompilierprotokoll](../out/qa/dsp-e/linux-validation.txt) |

## Grenzen des Gerätetests

Der Windows-WASAPI-Ausgabepfad des Windows QA lieferte keinen Treiber-XRun-Zähler. Mit dem Testtreiber wurde die getrennte Anzeige eines bekannten Zählerstands geprüft. Die Referenzprojekte liefen auf dem regulären Audiogerät und auf privaten Kopien. Die Plugin-State-Probleme von Massive und Kontakt bleiben getrennt dokumentiert. [Benchmarks](Multicore-DSP-Benchmarks.md#phase-e--monitor-geschlossen-und-geöffnet) · [Plugin-Kompatibilität](Multicore-DSP-Kompatibilitaet.md)

## Ergebnisse des Windows-Lieferbuilds

**78 von 78 CTest-Fällen bestanden** in 194,69 s. Darin enthalten sind dieselben 76 Fälle aus Phase D und die beiden zusätzlichen Fälle für den DSP-Dialog und MCP bei offenem Monitor. Ein separater Gerätelauf wechselte bei geöffnetem Monitor von MANUAL mit zwei Workern über SERIAL und AUTO zu MANUAL mit vier Workern, während der Transport lief. Ein neuer Prozess hat die vom Dialog geschriebene Konfiguration geladen und QA project A mit AUTO und vier Workern wiedergegeben. [CTest](../out/qa/dsp-e/tests-all.xml) · [Neustart](../out/qa/dsp-e/neon-monitor-new-process/metrics.json) · [Live-Wechsel](../out/qa/dsp-e/neon-monitor-live-switch/switches.json)

In acht Öffnen-und-Schließen-Zyklen wurden das Fenster und die Monitor-Komponente jedes Mal freigegeben. Die Callback-Aufzeichnung blieb nach jedem Schließen leer, während das Gerät weitere Callbacks ausführte. Private Bytes lagen nach dem Schließen zwischen 128,00 und 128,04 MiB. Der letzte Wert war 128,04 MiB, die Differenz gegenüber dem ersten Zyklus 0,05 MiB. Die Messung erfasst diesen Lifecycle-Test und die JUCE-Assertions. [Speicherstichproben](../out/qa/dsp-e/monitor-lifecycle-memory.json)

Ein vorheriger Lauf nach den DPI-Prüfungen meldete beim Beenden von fünf Bestands-GUI-Tests JUCE-Leak-Assertions. Drei abhängige Restore-Fälle wurden in diesem Lauf übersprungen. Der dokumentierte vollständige Nachlauf startete nach dem Beenden der Windows-Automationssitzung mit einem frischen Testprofil und den bestehenden Assertion-Kriterien. [Voriger Lauf](../out/qa/dsp-e/tests-with-native-ui-session.xml) · [Nachlauf](../out/qa/dsp-e/tests-verification.xml)

Die neuen Ansichten wurden mit der dunklen und hellen JUCE-Palette gerendert. Die Anwendung verwendet ihre vorhandene Standard-Darstellung. [Helle Einstellungen](../out/qa/dsp-e/dpi-100/multicore-dsp-settings-light.png) · [Heller Leistungsmonitor](../out/qa/dsp-e/dpi-100/dsp-monitor-light.png)

## Native Windows-DPI

Die Skalierung wurde in den Windows-Anzeigeeinstellungen gesetzt und pro Testfenster über `GetDpiForWindow` geprüft. Der globale JUCE-Zoom war bei allen vier Durchläufen 1,0. Nach Abschluss wurde die Windows-Anzeige auf die ursprünglichen 100 % zurückgestellt.

| Windows-Skalierung | Fenster-DPI | JUCE-Zoom | Beleg |
| --- | ---: | ---: | --- |
| 100 % | 96 | 1,0 | [Dialog](../out/qa/dsp-e/dpi-100/multicore-dsp-settings.png) · [Test](../out/qa/dsp-e/dpi-100.xml) |
| 125 % | 120 | 1,0 | [Dialog](../out/qa/dsp-e/dpi-125/multicore-dsp-settings.png) · [Test](../out/qa/dsp-e/dpi-125.xml) |
| 150 % | 144 | 1,0 | [Dialog](../out/qa/dsp-e/dpi-150/multicore-dsp-settings.png) · [Test](../out/qa/dsp-e/dpi-150.xml) |
| 200 % | 192 | 1,0 | [Dialog](../out/qa/dsp-e/dpi-200/multicore-dsp-settings.png) · [Test](../out/qa/dsp-e/dpi-200.xml) |

## Screenshots

- [Multicore-DSP-Einstellungen](../out/qa/dsp-e/screenshots/01-multicore-dsp-einstellungen.png)
- [DSP-Leistungsmonitor in SERIAL](../out/qa/dsp-e/screenshots/02-dsp-leistungsmonitor-serial.png)
- [DSP-Leistungsmonitor in AUTO](../out/qa/dsp-e/screenshots/03-dsp-leistungsmonitor-auto.png)
- [DSP-Leistungsmonitor in MANUAL](../out/qa/dsp-e/screenshots/04-dsp-leistungsmonitor-manual.png)
- [DSP-Statusleiste](../out/qa/dsp-e/screenshots/05-dsp-statusleiste.png)
- [QA project B Phase 06 während der Multicore-Wiedergabe](../out/qa/dsp-e/screenshots/06-QA project B-phase-06-multicore.png)
