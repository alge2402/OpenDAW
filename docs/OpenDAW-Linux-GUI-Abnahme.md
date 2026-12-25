# OpenDAW 1.0.1 – Linux-GUI-Abnahme · Phase J

Der reguläre GCC-Release-Build lief in privaten Xvfb-Sitzungen mit Xfwm bei 96 und 144 DPI. Die Fenstertests forderten 920 × 660, 1.200 × 800 und 1.500 × 980 an. Das Hauptfenster begrenzte die kleinste Anforderung entsprechend seiner Mindestgröße. Der GUI-Nachweis nutzt native X11-Maus- und Tastaturereignisse innerhalb der virtuellen Sitzung.

| Prüfung | Ergebnis |
| --- | --- |
| Hauptfenster, Arranger, Mixer und Statusleiste | PASS. Das gespeicherte Linux-Projekt wurde über den Open-Dialog geladen. Acht Spuren und acht Clips waren im Hauptfenster sichtbar. |
| Piano Roll | PASS. Doppelklick auf den MIDI-Clip öffnete die Ansicht mit 32 Noten. |
| Sampler | PASS. Die native Oberfläche zeigte die Key- und Velocity-Zonen, 48 kHz, 16 Stimmen und die Loop-Grenze. Das neue Multisample-Preset wurde im privaten Profil gespeichert. |
| SoundFont-Editor | PASS im regulären GUI-Regressionstest mit Bank-, Zonen- und Importansichten. |
| Audio-Einstellungen, Multicore-DSP-Einstellungen, Leistungsmonitor | PASS. Audio- und DSP-Seiten wurden per Menü und Tab geöffnet. Der Leistungsmonitor zeigte Callback-, Worker- und Frame-Zähler. |
| MCP-Berechtigungsdialog | PASS. Eine reguläre lokale Bridge-Anfrage öffnete den Dialog. |
| Dark Mode und Skalierung | PASS im vorhandenen Theme. Fenster bei beiden DPI-Werten wurden geöffnet, skaliert und regulär geschlossen. |
| Light Mode | NOT SUPPORTED. Der aktuelle gemeinsame Oberflächenstand bietet keine Light-Mode-Umschaltung. |
| Physische Desktop-Beurteilung | NOT TESTED. Alle dokumentierten Interaktionen fanden in privaten Xvfb-Sitzungen statt. |

Dexed und CHOWTapeModel meldeten erfolgreiche Editoröffnung für je zwei Instanzen, nativ und lokal isoliert. Der kombinierte Lastlauf hielt den VST3-Editor und DSP-Leistungsmonitor während Loop-Wiedergabe und Export geöffnet. [Native Editoren](../out/qa/dsp-j/evidence/results/plugin-functional-retest/functional.log) · [Isolierte Editoren](../out/qa/dsp-j/evidence/results/plugin-isolated/functional.log)

Der 15-ms-Heartbeat meldete im ersten kombinierten Lastlauf maximal 93,01 ms, im zweiten maximal 62,191 ms. Das sind beobachtete Maximalabstände des Message Threads. Für die Langzeitfälle stehen die Maxima je Lauf in der Laufbilanz. Der historische Windows-H.1-Befund von 942 ms bleibt getrennt dokumentiert. [Langzeitdaten](OpenDAW-Linux-Langzeittests.md)

[Desktop 96 DPI](../out/qa/dsp-j/evidence/results/desktop-96) · [Desktop 144 DPI](../out/qa/dsp-j/evidence/results/desktop-144) · [Interaktionen und Screenshots](../out/qa/dsp-j/evidence/results/desktop-native) · [SoundFont-Zonen](../out/qa/dsp-j/evidence/results/gui-fixtures/soundfont-zones.png) · [DSP-Leistungsmonitor](../out/qa/dsp-j/evidence/results/desktop-native/dsp-monitor.png) · [MCP-Berechtigungsdialog](../out/qa/dsp-j/evidence/results/desktop-native/mcp-permissions.png)
