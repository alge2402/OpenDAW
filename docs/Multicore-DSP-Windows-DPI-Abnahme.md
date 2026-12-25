# OpenDAW 1.0.1 · Windows-DPI-Abnahme

Phase G.2 · Windows QA · Windows x64 Debug

## Tatsächliche Windows-Anzeigeskalierung

Die Messung verwendet `GetDpiForWindow` am tatsächlich geöffneten Fenster. Das Testdesktop-Arbeitsfeld bei der Ausgangsstufe war 3440 × 1392 physische Pixel. Die reguläre Regression bestätigte 96 DPI am nativen Audio-Einstellungsfenster. Der separate Fensterlauf protokolliert Fenstergrenzen, Abmessungen und den Win32-Treffer am Mittelpunkt. [Reguläres CTest-Protokoll](../out/qa/dsp-g2/regression-final.xml) · [Native Fensterdaten](../out/qa/dsp-g2/native-dpi-96/native-dpi.json)

| Windows-Skalierung | Erwartete Fenster-DPI | Befund |
| --- | ---: | --- |
| 100 % | 96 | Zehn VSTi-Synth-Editoren und sieben native OpenDAW-Oberflächen geöffnet, gemessen und per realer Mauseingabe verschoben. |
| 125 % | 120 | **BLOCKED** · keine geprüfte Umstellung der Windows-Anzeige |
| 150 % | 144 | **BLOCKED** · keine geprüfte Umstellung der Windows-Anzeige |
| 200 % | 192 | **BLOCKED** · keine geprüfte Umstellung der Windows-Anzeige |

Die lokale Desktop-Schnittstelle zum Bedienen der Anzeigeeinstellungen konnte in dieser Sitzung nicht geladen werden. Die Windows-Anzeige wurde im Testverlauf nicht umgestellt. Die 100-%-Ausgangsstufe erforderte deshalb keine Rückstellung. [Fensterlauf 96 DPI](../out/qa/dsp-g2/dpi-96.log)

## VSTi-Synth-Editoren bei 96 DPI

| Editor | Clientgröße bei 100 % | Ausgewählter Factory-Inhalt | Per Maus veränderter Regler |
| --- | ---: | --- | --- |
| Analog | 1160 × 770 | Underbridge | Output Level |
| Atmosphere | 804 × 510 | Cedar Veil | Foundation Level |
| Drums | 880 × 560 | Dry Circuit | Sub Kick Level |
| FM | 900 × 590 | Linen Current | Op 1 Ratio |
| Kick | 884 × 636 | Floor Anchor | Root Frequency |
| Pluck | 964 × 640 | Cinder Grid | Pick Position |
| Riser | 792 × 478 | Antenna Lift | Output Level |
| Sub Bass | 794 × 552 | Still Water | Output Level |
| SuperSaw | 1000 × 640 | Amber Afterglow | Oscillator 1 Level |
| Wavetable | 876 × 630 | Slate Keel | Output Level |

Bei 96 DPI bestätigte ein separater Eingabelauf für jedes Instrument einen echten Mausklick auf einen Factory-Listeneintrag und auf dessen Ladebutton. Die Markierung eines Eintrags ließ den aktiven State unverändert. Der Klick auf Laden änderte ihn in allen zehn Editoren. OpenDAW las die Bedienelemente über Windows UI Automation im eigenen Testfenster aus und prüfte den physischen Zielpunkt vor dem nativen Mausereignis. Der Factory-Dateitest lief unabhängig davon über die VST3-Schnittstelle. [Editor-Eingaben](../out/qa/dsp-g2/editor-dpi-96-controls/) · [SuperSaw und gezielte Gegenläufe](../out/qa/dsp-g2/editor-dpi-96-controls-recheck/) · [Preset-Stichproben](../out/qa/dsp-g2/factory/)

In jedem Editor änderte ein echtes Ziehen den Wert mindestens eines Reglers. Beim Gegenlauf für Analog, Riser, Sub Bass und Wavetable lag der Startpunkt auf der Reglerbahn links neben dem numerischen Eingabefeld. Der VST3-Host sah jeweils die entsprechende Änderung am Parameter `Output Level`. [Gegenläufe auf der Reglerbahn](../out/qa/dsp-g2/editor-dpi-96-controls-track/)

Beim ersten Versuch erfasste der Prüfer die Plugin-Fenster vor der Vordergrundaktivierung. Nach Aktivierung und Ablauf des Windows-Doppelklickintervalls folgte eine getrennte Mausbewegung mit Klick und Ziehen in der nativen Titelleiste. Die physischen Fenstergrenzen änderten sich bei allen zehn Plugin-Editoren sowie beim Hauptfenster mit Mixer und Piano Roll und bei den fünf separaten OpenDAW-Fenstern. Im nativen separaten Gegenlauf lag der Mittelpunkt aller erfassten Oberflächen im jeweils eigenen Fenster. [Plugin-Fenster mit Ziehen](../out/qa/dsp-g2/editor-dpi-96-drag/) · [Native Fenster mit Ziehen](../out/qa/dsp-g2/native-dpi-96-drag/native-dpi.json)

## Native Oberflächen bei 96 DPI

| Oberfläche | Sichtbar und mit 96 DPI gemessen | Bediennachweis |
| --- | --- | --- |
| Sampler | PASS | Native Klicks auf Browser- und Ladebuttons sowie Eingaben in den Dateidialogen im regulären CTest-Lauf |
| SoundFont-Editor | PASS | Fensterposition und Clientgröße gemessen |
| Mixer | PASS | Eingebettete Oberfläche am Hauptfenster gemessen |
| Piano Roll | PASS | Regulärer Piano-Roll-Test mit Koordinatentransformation, Zoom und Ziehen im Inhalt bestanden |
| Audio-Einstellungen | PASS | Regulärer DSP-Einstellungstest mit Wechsel der Modi bestanden |
| DSP-Leistungsmonitor | PASS | Regulärer Monitor-Test mit Auswahl der Messfenster und wiederholtem Öffnen und Schließen bestanden |
| KI/MCP-Berechtigungsdialog | PASS | Regulärer Test mit Öffnen, Ändern und Wiederherstellen der Berechtigungen bestanden |

## Interne Plugin-Vergrößerung

Alle zehn Editoren reagierten auf die VST3-Inhaltsskalierung in der Folge 1,00 → 1,25 → 1,50 → 2,00 → 1,00. Die Fenster meldeten an jedem Messpunkt 96 DPI. Nach der Rückkehr auf 1,00 entsprachen die Clientmaße wieder dem Anfangswert. Analog erreichte bei Faktor 2 einen Client von 2320 × 1540 Pixeln und überschritt damit die Höhe des Arbeitsfelds um 148 Pixel. Der vollständige Zugriff auf alle Bedienelemente bei diesem Faktor ist offen. [Messwerte der Inhaltsskalierung](../out/qa/dsp-g2/editor-content-scale/)
