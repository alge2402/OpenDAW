# Native Sampler und SoundFont-Engine

**OpenDAW 1.0.1 · Phase G · Windows QA · Windows x64 Debug**

Die Samplerspur enthält drei WAV-Zonen des vorhandenen EDM-Mappings. MIDI 39 verwendet Clap 909, 42 ClosedHH 909 1 und 46 OpenHH 909 1. Die Dateien werden über die unveränderten Originalpfade im freigegebenen Battery-Library-Ordner referenziert. Das QA-Projekt und der Stem enthalten keine Kopien der ursprünglichen WAV-Dateien.

Die SoundFont-Spur verwendet das projektlokale generierte SF2-Testfixture `GM test 0`, Bank 0, Programm 0. Der EDM-Export erreicht auf beiden nativen Instrumentenspuren einen von null verschiedenen Peak. QA project A verwendet mehrere vorhandene SoundFonts auf getrennten Spuren und dient als Referenz für die größere SoundFont-Session.

Eine reine SoundFont-Session mit 16 MIDI-Spuren und gemeinsamem SF2 sowie eine Session mit acht Samplern wurden gespeichert, wieder geöffnet und in allen fünf DSP-Konfigurationen offline gerendert. Die Sampler-Session referenziert die vorhandenen Zonen 36, 39, 42 und 46. [16 SoundFont-Spuren](../out/qa/dsp-g/native-resources-soundfont/metrics.json) · [Acht Sampler-Spuren](../out/qa/dsp-g/native-resources-sampler/metrics.json)

Die Windows-Regression umfasst vorhandene Tests für Sampler-Layer und -Zonen, Dateiformate, Offline- und Echtzeit-Rendering, Presets, SoundFont-Bänke, SF3, Controller und Transport. Die Sampler-Editor-Nachläufe verwendeten gezielt aktivierte Vordergrundfenster. Vier Sampler-Testprozesse endeten mit Windows-Ausnahmecode `0xc00000fd`. Dieselben Fälle bestanden in einer Kopie der Test-EXE mit 8 MiB statt 1 MiB Stackreserve. [Kontrolllauf mit angepasstem Testprozess](../out/qa/dsp-g/sampler-stack-check/results.json)

[Zonenpfade, SHA-256 und SoundFont-Preset](../out/qa/dsp-g/edm-native/tracks.json) · [Sampler- und SoundFont-Stems](../out/qa/dsp-g/wave-metrics.json) · [Regression](../out/qa/dsp-g/regression.xml)
