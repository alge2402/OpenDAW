# Windows-DPI der VSTi-Synth-Editoren

Alle zehn installierten VSTi-Synth-Instrumente öffneten am Windows QA einen nativen Editor. `GetDpiForWindow` meldete an jedem geöffneten Fenster 96 DPI, entsprechend der tatsächlichen Windows-Skalierung von 100 Prozent. Die gemessenen Clientabmessungen stimmen bei diesem Faktor mit den logischen Editorabmessungen überein. [Einzelmessungen](../out/qa/dsp-g1/editor-dpi)

| VSTi-Synth | Gemessene Editorgröße bei 100 % | 125 % | 150 % | 200 % |
| --- | ---: | --- | --- | --- |
| Analog | 1160 × 770 | Offen | Offen | Offen |
| Atmosphere | 804 × 510 | Offen | Offen | Offen |
| Drums | 880 × 560 | Offen | Offen | Offen |
| FM | 900 × 590 | Offen | Offen | Offen |
| Kick | 884 × 636 | Offen | Offen | Offen |
| Pluck | 964 × 640 | Offen | Offen | Offen |
| Riser | 792 × 478 | Offen | Offen | Offen |
| Sub Bass | 794 × 552 | Offen | Offen | Offen |
| SuperSaw | 1000 × 640 | Offen | Offen | Offen |
| Wavetable | 876 × 630 | Offen | Offen | Offen |

Die Windows-Computersteuerung meldete fehlende Laufzeitmodule `@oai/sky` und `@oai/cua/tinyskyAlt`. Die Betriebssystemskalierung blieb während der Messung bei den vorgefundenen 100 Prozent. Die Prüfung per Mausklick an Ladebuttons, Reglern und Trefferflächen bleibt offen. Die Preset-CSV belegt das Laden der nativen Preset-Dateien über die VST3-Schnittstelle. [Presetabnahme](Multicore-DSP-VSTi-Synth-Presetabnahme.csv)

## VST3-Inhaltsvergrößerung

Bei 96 DPI übermittelte der Host die Inhaltsfaktoren 1,00, 1,25, 1,50 und 2,00 an jeden VST3-Editor. Alle zehn Editoren änderten ihre Abmessungen entsprechend und kehrten beim anschließenden Faktor 1,00 zu ihrer ursprünglichen Größe zurück. Das Windows-Fenster meldete bei jedem Schritt weiter 96 DPI. [Messwerte je Editor](../out/qa/dsp-g1/editor-content-scale)
