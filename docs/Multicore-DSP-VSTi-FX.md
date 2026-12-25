# VSTi-FX und serielle Insert-Ketten

**OpenDAW 1.0.1 · Phase G · Windows QA · Windows x64 Debug**

Die Systeminstallation enthält 18 Effekte einschließlich Meter, Oscilloscope und Spectrum. Sieben Benutzerkopien befinden sich im Paketordner `VSTi-FX-Abnahme-0.1.0`. Die Versionswerte in der Matrix stammen aus den Modulmetadaten. Für die sieben doppelten Class-IDs melden beide Kopien 0.1.0.

**18 Systemeffekte** wurden einzeln auf MIDI-Spuren mit derselben nativen SoundFont-Eingabe im parallelen Testprojekt geladen. Je zwei Projektgruppen hielten die Zahl der gleichzeitig zugewiesenen Ressourcen innerhalb des vom Host akzeptierten Bereichs.

| Systemeffekt | Hostparameter | Automation geschrieben | SERIAL Peak | AUTO Peak | MANUAL 4 Peak | Bypass Peak |
| --- | --- | --- | --- | --- | --- | --- |
| Chorus | 10 | ja | 0,016353 | 0,016353 | 0,016353 | 0,017872 |
| Compressor | 17 | ja | 0,017490 | 0,017490 | 0,017490 | 0,017872 |
| DeEsser | 10 | ja | 0,017872 | 0,017872 | 0,017872 | 0,017872 |
| Delay | 16 | offen | 0,016553 | 0,016553 | 0,016553 | 0,017872 |
| Ducking | 2115 | ja | 0,016294 | 0,016294 | 0,016294 | 0,017872 |
| Equalizer | 57 | ja | 0,017872 | 0,017872 | 0,017872 | 0,017872 |
| Filter | 16 | ja | 0,017814 | 0,017814 | 0,017814 | 0,017872 |
| Gate | 29 | ja | 0,017872 | 0,017872 | 0,017872 | 0,017872 |
| Limiter | 9 | ja | 0,105726 | 0,105726 | 0,105726 | 0,017872 |
| Meter | 2 | offen | 0,017872 | 0,017872 | 0,017872 | 0,017872 |
| Multiband | 48 | ja | 0,017896 | 0,017896 | 0,017896 | 0,017872 |
| Oscilloscope | 9 | ja | 0,017872 | 0,017872 | 0,017872 | 0,017872 |
| Pitch | 10 | ja | 0,017872 | 0,017872 | 0,017872 | 0,017872 |
| Reverb | 13 | offen | 0,015074 | 0,015074 | 0,015074 | 0,017872 |
| Saturation | 10 | ja | 0,034419 | 0,034419 | 0,034419 | 0,017872 |
| Spectrum | 7 | offen | 0,017872 | 0,017872 | 0,017872 | 0,017872 |
| Stereo | 11 | ja | 0,017609 | 0,017609 | 0,017609 | 0,017872 |
| Transient | 8 | ja | 0,017872 | 0,017872 | 0,017872 | 0,017872 |

Drum Bus enthält Equalizer und Compressor hintereinander. Bass Bus verwendet Ducking. Atmosphere Bus und FX Bus verwenden Reverb beziehungsweise Delay. Der Limiter liegt am Master. `add_track_fx` meldete für Kanal 0 `Track not found`. Der private Host setzte den Master-Insert über denselben CommandService wie die GUI.

Offline-Stems messen den Insert-Pfad mit Automation beziehungsweise Host-Bypass. Im nativen Einzeltest öffneten 18 Editoren nach dem Schließen erneut. Bei 18 Effekten stimmt der gespeicherte State-CRC nach dem Projektwechsel überein. Je neun Systemeffekte wurden außerdem in zwei parallelen Spurgruppen im isolierten SERIAL-Export mit aktivem Insert und Bypass geprüft. Factory-Presets, die Benutzerkopien als Live-Effekte und die isolierte Echtzeit je Effekt bleiben offen.

[Systemeffekte A](../out/qa/dsp-g/fx-inserts-a/renders.json) · [Systemeffekte B](../out/qa/dsp-g/fx-inserts-b/renders.json) · [Insert-Zuordnung und MCP-Masterbefund](../out/qa/dsp-g/edm-native/effects.json) · [Isolierte Gruppe A](../out/qa/dsp-g/fx-isolated-a/renders.json) · [Isolierte Gruppe B](../out/qa/dsp-g/fx-isolated-b/renders.json) · [Editoren A](../out/qa/dsp-g/fx-editors-a/results.json) · [Editoren B](../out/qa/dsp-g/fx-editors-b/results.json)
