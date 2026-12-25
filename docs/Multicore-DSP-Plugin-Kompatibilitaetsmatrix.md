# Windows-Kompatibilitätsmatrix für Phase G bis G.2

Phase G.1 bestätigt den regulären Bundle-Scan für alle zehn VSTi-Synth-Instrumente und prüft jedes Factory-Preset einzeln. [Presetabnahme](Multicore-DSP-VSTi-Synth-Presetabnahme.csv)

Phase G.2 bestätigt für jedes der zehn VSTi-Synth-Instrumente zwei hörbare Factory-Stichproben mit identischem State und PCM nach dem Wiederladen. Alle zehn Editoren öffneten bei gemessenen 96 DPI. Die Spalten zum Audioverhalten beschreiben die gemessenen Inhalte. Die vollständige GUI-Abnahme bleibt separat dokumentiert. [Stichproben](../out/qa/dsp-g2/factory/) · [Windows-DPI-Abnahme](Multicore-DSP-Windows-DPI-Abnahme.md) · [Plugin-Lebenszyklus](Multicore-DSP-Plugin-Lebenszyklus.md)

Eine Zeile pro VST3-Klasse und Installationspfad. Die CSV enthält sämtliche Prüffelder, Pfade und SHA-256-Werte.
PARTIAL kennzeichnet einen bestätigten Teiltest. NOT TESTED kennzeichnet fehlende Messungen.
Der Scannerstatus umfasst den sauberen Helper-Exit. Soweit ein abweichender Katalogbefund vorliegt, steht er in derselben Zeile.

[Vollständige CSV](Multicore-DSP-Plugin-Kompatibilitaetsmatrix.csv) · [Doppelte Class-IDs](../out/qa/dsp-g/duplicate-class-ids.json)

## VSTi-Synth

| Plugin | Version | Class-ID | Scanner | Preflight | Audio | Offline | Status | Nachweis |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| VSTi-Synth Analog | 0.6.0 | 90339936356D43F1BD7953B8000671AF | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/076-VSTi-Synth%20Analog/scan.json) |
| VSTi-Synth Atmosphere | 0.10.0 | 49484706FE5748DCA8F9FB252415EB5F | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/077-VSTi-Synth%20Atmosphere/scan.json) |
| VSTi-Synth Drums | 0.7.0 | EB7E5BDCEED14D2E92C6A9421D43356F | PASS | PASS | PASS | PARTIAL | PARTIAL | [Regulärer Bundle-Scan](../out/qa/dsp-g1/bundle-validation-final/078-VSTi-Synth%20Drums/test.log) |
| VSTi-Synth FM | 0.8.0 | B21C0990EB5F4CA3BE359C43CEA94665 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/079-VSTi-Synth%20FM/scan.json) |
| VSTi-Synth Kick | 0.4.0 | 0B93547885E94785A1DF33FE827BFEA3 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/080-VSTi-Synth%20Kick/scan.json) |
| VSTi-Synth Pluck | 0.5.0 | 7D7D7317C9A34ABB9BD77D1D28373137 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/081-VSTi-Synth%20Pluck/scan.json) |
| VSTi-Synth Riser | 0.11.0 | E2D35072EFD146818B1507088DEEA637 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/082-VSTi-Synth%20Riser/scan.json) |
| VSTi-Synth Sub Bass | 0.3.0 | 38CBF4CB68BA4081925E06E7672AE93D | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/083-VSTi-Synth%20Sub%20Bass/scan.json) |
| VSTi-Synth SuperSaw | 0.3.0 | DA6F3537A1A64551B5F6AB34EF833D40 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/084-VSTi-Synth%20SuperSaw/scan.json) |
| VSTi-Synth Wavetable | 0.9.0 | 7B15290E5F2046E6BEF483996518ABE7 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/085-VSTi-Synth%20Wavetable/scan.json) |

## VSTi-FX

| Plugin | Version | Class-ID | Scanner | Preflight | Audio | Offline | Status | Nachweis |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| VSTi-FX Chorus | 0.1.0 | ABCDEF019182FAEB5666785356666368 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/051-VSTi-FX%20Chorus/scan.json) |
| VSTi-FX Compressor | 0.1.0 | ABCDEF019182FAEB5666785356666370 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/052-VSTi-FX%20Compressor/scan.json) |
| VSTi-FX Compressor | 0.1.0 | ABCDEF019182FAEB5666785356666370 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/069-VSTi-FX%20Compressor/scan.json) |
| VSTi-FX DeEsser | 0.1.0 | ABCDEF019182FAEB5666785356666473 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/053-VSTi-FX%20DeEsser/scan.json) |
| VSTi-FX Delay | 0.1.0 | ABCDEF019182FAEB5666785356666479 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/054-VSTi-FX%20Delay/scan.json) |
| VSTi-FX Delay | 0.1.0 | ABCDEF019182FAEB5666785356666479 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/070-VSTi-FX%20Delay/scan.json) |
| VSTi-FX Ducking | 0.1.0 | ABCDEF019182FAEB566678535666646B | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/055-VSTi-FX%20Ducking/scan.json) |
| VSTi-FX Ducking | 0.1.0 | ABCDEF019182FAEB566678535666646B | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/071-VSTi-FX%20Ducking/scan.json) |
| VSTi-FX Equalizer | 0.1.0 | ABCDEF019182FAEB5666785356666571 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/056-VSTi-FX%20Equalizer/scan.json) |
| VSTi-FX Equalizer | 0.1.0 | ABCDEF019182FAEB5666785356666571 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/072-VSTi-FX%20Equalizer/scan.json) |
| VSTi-FX Filter | 0.1.0 | ABCDEF019182FAEB566678535666666C | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/057-VSTi-FX%20Filter/scan.json) |
| VSTi-FX Gate | 0.1.0 | ABCDEF019182FAEB5666785356666774 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/058-VSTi-FX%20Gate/scan.json) |
| VSTi-FX Limiter | 0.1.0 | ABCDEF019182FAEB5666785356666C6D | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/059-VSTi-FX%20Limiter/scan.json) |
| VSTi-FX Limiter | 0.1.0 | ABCDEF019182FAEB5666785356666C6D | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/073-VSTi-FX%20Limiter/scan.json) |
| VSTi-FX Meter | 0.1.0 | ABCDEF019182FAEB5666785356666D74 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/060-VSTi-FX%20Meter/scan.json) |
| VSTi-FX Meter | 0.1.0 | ABCDEF019182FAEB5666785356666D74 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/074-VSTi-FX%20Meter/scan.json) |
| VSTi-FX Multiband | 0.1.0 | ABCDEF019182FAEB5666785356666D62 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/061-VSTi-FX%20Multiband/scan.json) |
| VSTi-FX Oscilloscope | 0.1.0 | ABCDEF019182FAEB5666785356666F73 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/062-VSTi-FX%20Oscilloscope/scan.json) |
| VSTi-FX Pitch | 0.1.0 | ABCDEF019182FAEB5666785356667074 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/063-VSTi-FX%20Pitch/scan.json) |
| VSTi-FX Reverb | 0.1.0 | ABCDEF019182FAEB5666785356667262 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/064-VSTi-FX%20Reverb/scan.json) |
| VSTi-FX Reverb | 0.1.0 | ABCDEF019182FAEB5666785356667262 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/075-VSTi-FX%20Reverb/scan.json) |
| VSTi-FX Saturation | 0.1.0 | ABCDEF019182FAEB5666785356667374 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/065-VSTi-FX%20Saturation/scan.json) |
| VSTi-FX Spectrum | 0.1.0 | ABCDEF019182FAEB5666785356667370 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/066-VSTi-FX%20Spectrum/scan.json) |
| VSTi-FX Stereo | 0.1.0 | ABCDEF019182FAEB5666785356667372 | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/067-VSTi-FX%20Stereo/scan.json) |
| VSTi-FX Transient | 0.1.0 | ABCDEF019182FAEB566678535666746E | PASS | PASS | PASS | PARTIAL | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/068-VSTi-FX%20Transient/scan.json) |

## Native Instruments

| Plugin | Version | Class-ID | Scanner | Preflight | Audio | Offline | Status | Nachweis |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Absynth 6 | 6.2.1 | ABCDEF019182FAEB2D4E492D4E69245A | PASS | PASS | PASS | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/002-Absynth%206/scan.json) |
| Absynth 6 FX | 6.2.1 | ABCDEF019182FAEB2D4E492D4E69245B | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/001-Absynth%206%20FX/scan.json) |
| Battery 4 | 4.3 | 5653544E426134626174746572792034 | PASS | PASS | PASS | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/003-Battery%204/scan.json) |
| Bite | 1.3.7 (R34) | 5653544E69244D626974650000000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/004-Bite/scan.json) |
| Choral | 1.3.7 (R34) | 5653544E69244963686F72616C000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/011-Choral/scan.json) |
| Dirt | 1.3.7 (R34) | 5653544E69244C646972740000000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/012-Dirt/scan.json) |
| Driver | 1.4.11 (R34) | 5653544E69243D647269766572000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/013-Driver/scan.json) |
| Enhanced EQ | 1.4.12 (R36) | 5653544E69243A656E68616E63656420 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/014-Enhanced%20EQ/scan.json) |
| Flair | 1.3.7 (R34) | 5653544E69244B666C61697200000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/015-Flair/scan.json) |
| FM8 | 1.4.6 (R3) | 5653544E696638666D38000000000000 | PASS | PASS | PASS | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/016-FM8/scan.json) |
| FM8 FX | 1.4.6 (R3) | 5653544E698638666D38206678000000 | PASS | PASS | PASS | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/016-FM8/scan.json) |
| Freak | 1.3.7 (R34) | 5653544E69244E667265616B00000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/017-Freak/scan.json) |
| Guitar Rig 7 | 7.0.2 (R0) | 5653544E692454677569746172207269 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/018-Guitar%20Rig%207/scan.json) |
| Komplete Kontrol | 3.5.5 (R0) | 5653544E694B4B6B6F6D706C65746520 | PASS | PASS | BLOCKED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/026-Komplete%20Kontrol/scan.json) |
| Kontakt 8 | 8.15.0 | 5653544E694B386B6F6E74616B742038 | PASS | PASS | PASS · gespeicherter Sub Bass | NOT TESTED | PARTIAL | [G.2-Lebenszyklus](Multicore-DSP-Plugin-Lebenszyklus.md) |
| Maschine 3 | 3.7.2 (R0) | 5653544E694D336D61736368696E6520 | PASS | PASS | BLOCKED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/028-Maschine%203/scan.json) |
| Massive | 1.7.0 (R0) | 5653544E694D616D6173736976650000 | PASS | PASS | PASS | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/031-Massive/scan.json) |
| Massive X | 1.7.2 (R12) | 5653544E6924486D6173736976652078 | PASS | PASS | BLOCKED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/029-Massive%20X/scan.json) |
| Massive XL | 2.0.1 (R0) | 81866FA9E7AD4783861A764DDAC18F9B | PASS | PASS | BLOCKED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/030-Massive%20XL/scan.json) |
| Monark |  |  | NOT SUPPORTED |  |  |  | NOT TESTED | — |
| Passive EQ | 1.4.12 (R36) | 5653544E692439706173736976652065 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/032-Passive%20EQ/scan.json) |
| Phasis | 1.3.7 (R34) | 5653544E69244A706861736973000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/033-Phasis/scan.json) |
| Prism |  |  | NOT SUPPORTED |  |  |  | NOT TESTED | — |
| Raum | 1.3.7 (R34) | 5653544E6924517261756D0000000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/034-Raum/scan.json) |
| Razor |  |  | NOT SUPPORTED |  |  |  | NOT TESTED | — |
| RC 24 | 1.4.11 (R34) | 5653544E69243E726320323400000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/035-RC%2024/scan.json) |
| RC 48 | 1.4.11 (R34) | 5653544E69243F726320343800000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/036-RC%2048/scan.json) |
| Reaktor 6 | 6.5.0 | 5653544E6952367265616B746F722036 | PASS | PASS | BLOCKED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/037-Reaktor%206/scan.json) |
| Reaktor 6 FX | 6.5.0 | 5653544E52366A7265616B746F722036 | PASS | PASS | BLOCKED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/037-Reaktor%206/scan.json) |
| Replika | 1.6.7 (R34) | 5653544E6924427265706C696B610000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/039-Replika/scan.json) |
| Replika XT | 1.3.7 (R34) | 5653544E6924437265706C696B612078 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/038-Replika%20XT/scan.json) |
| Solid Bus Comp | 1.4.11 (R34) | 5653544E692436736F6C696420627573 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/040-Solid%20Bus%20Comp/scan.json) |
| Solid Dynamics | 1.4.11 (R34) | 5653544E692437736F6C69642064796E | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/041-Solid%20Dynamics/scan.json) |
| Solid EQ | 1.4.11 (R34) | 5653544E692438736F6C696420657100 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/042-Solid%20EQ/scan.json) |
| Supercharger GT | 1.4.11 (R34) | 5653544E692441737570657263686172 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/045-Supercharger%20GT/scan.json) |
| Transient Master | 1.4.11 (R34) | 5653544E6924357472616E7369656E74 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/046-Transient%20Master/scan.json) |
| TRK-01 |  |  | NOT SUPPORTED |  |  |  | NOT TESTED | — |
| Vari Comp | 1.4.12 (R36) | 5653544E69243B7661726920636F6D70 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/047-Vari%20Comp/scan.json) |
| VC 160 | 1.4.11 (R34) | 5653544E692432766320313630000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/048-VC%20160/scan.json) |
| VC 2A | 1.4.11 (R34) | 5653544E692433766320326100000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/049-VC%202A/scan.json) |
| VC 76 | 1.4.12 (R38) | 5653544E692434766320373600000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/050-VC%2076/scan.json) |

## Sonstige

| Plugin | Version | Class-ID | Scanner | Preflight | Audio | Offline | Status | Nachweis |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| bx_clipper | 1.1.0.0 | 5653546278386A62785F636C69707065 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/005-bx_clipper/scan.json) |
| bx_console AMEK 200 | 1.1.1.0 | 56535462616D6362785F636F6E736F6C | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/006-bx_console%20AMEK%20200/scan.json) |
| bx_enhancer | 1.1.1.0 | 5653546278456E62785F656E68616E63 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/007-bx_enhancer/scan.json) |
| bx_glue | 1.1.0.0 | 5653546278676C62785F676C75650000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/008-bx_glue/scan.json) |
| bx_masterdesk Pro | 1.3.0.0 | 56535462786D5062785F6D6173746572 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/009-bx_masterdesk%20Pro/scan.json) |
| bx_XL V3 | 3.1.0.0 | 56535442584C3362785F786C20763300 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/010-bx_XL%20V3/scan.json) |
| FXEQ | 1.0.0 | 56535446584551465845510000000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/019-FXEQ/scan.json) |
| Nectar 4 Elements | 4.2.0 | 5653544E4354454E6563746172203420 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/020-Nectar%204%20Elements/scan.json) |
| Neutron 5 Elements | 5.2.0 | 5653545A4E4C354E657574726F6E2035 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/021-Neutron%205%20Elements/scan.json) |
| Ozone 10 | 10.4.0 | 5653545A6E4F5A4F7A6F6E652050726F | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/022-Ozone%2010/scan.json) |
| Ozone 12 Elements | 12.2.0 | 5653545A42454C4F7A6F6E6520313120 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/023-Ozone%2012%20Elements/scan.json) |
| Stimmwerk | 0.1.0 | B81D0D986C2341A28B41A027B1F7251F | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/043-Stimmwerk/scan.json) |
| Super 8 | 2.1.0 (R26) | 5653544E495338737570657220380000 | PASS | PASS | PASS | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/044-Super%208/scan.json) |
| Trash | 1.3.0 | 56535454727368547261736800000000 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/024-Trash/scan.json) |
| VocalSynth 2 | 2.7.0 | 56535456785332566F63616C53796E74 | PASS | PASS | NOT TESTED | NOT TESTED | PARTIAL | [Scanner](../out/qa/dsp-g/scanner/025-VocalSynth%202/scan.json) |
