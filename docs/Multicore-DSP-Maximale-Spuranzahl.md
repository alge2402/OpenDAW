# OpenDAW 1.0.1 · Spuranzahl und Echtzeitgrenzen

Die zulässige Spuranzahl im Projektmodell beträgt 256 einschließlich Submix-Bussen. Das Modell begrenzt reine native Sampler- und SoundFont-Projekte auf jeweils 16 Spuren. Maximal 64 VST3-Slots stehen gemeinsam für Instrumente und Insert-Effekte zur Verfügung. Beim G-Profil zählen vier Submix-Busse zur Gesamtspuranzahl. Von den übrigen Spuren kommt das Signal aus Audio-Clips, MIDI-Instrumenten, Sampler oder SoundFont. [Modellgrenzen](../src/model/include/opendaw/model/ProjectState.h) · [Generatorprotokoll](../out/qa/dsp-h/projects/projects.json)

| Profil | Höchste angelegte und wieder eingelesene Spurzahl | Last an der Obergrenze des Profils |
|---|---:|---|
| A · Audio | 256 | 256 Audio-Spuren mit gemeinsam genutzter WAV-Quelle |
| B · Sampler | 16 | 16 native Sampler, MIDI-Wiedergabe |
| C · SoundFont | 16 | 16 SoundFont-Spuren, reale GM-Bank |
| D · VSTi-Synth | 64 | 64 native Instrument-Instanzen |
| E · VST3 gemischt | 64 | 64 Instrumente aus mehreren Sammlungen |
| F · Audio und Instrumente | 256 | 192 Audio-Spuren, 32 VST3-Instrumente, je 16 Sampler und SoundFont |
| G · Inserts, Busse und Automation | 256 | 208 Audio-Spuren, 12 VST3-Instrumente, je 16 Sampler und SoundFont, vier Busse, 18 Inserts |
| H · VST3 nativ und isoliert | 256 | 192 Audio-Spuren, 32 VST3-Instrumente, je 16 Sampler und SoundFont |

Die Echtzeitgrenze hängt vom Profil, von der tatsächlichen Geräte- und Callback-Konfiguration und von der Hintergrundlast ab. Die Kapazitätsläufe bilden ab, welche Kombinationen unter ihrer jeweiligen Messlast durchlaufen, Signal liefern und das Budget einhalten. Als eigener Nachweis für Dauerbetrieb zählt nur eine dafür protokollierte Langzeitmessung. [Kapazitäts- und Wiederholungsmessungen](Multicore-DSP-Benchmarkmatrix.csv) · [Langzeittests](Multicore-DSP-Langzeittests.md)

Die gezielten Grenzwiederholungen verwenden pro Modus drei lineare 12-Sekunden-Messungen. Ausgangspunkt ist je Profil die größte Spurzahl, die im ersten AUTO-Durchlauf im Budget blieb. Die Messung geht von dort zum nächsten größeren Projekt, solange alle drei Wiederholungen im Budget bleiben. Bei einem Ausfall auf der Ausgangsstufe wird die nächstkleinere Spurzahl geprüft. Nach einem Schutzstopp werden Durchläufe mit gesperrtem Worker-Pfad in einer frischen QA-Sitzung nachgeholt. Die Zeitmarken des Langzeittests gelten für das dort gemessene Projekt. [Echtzeit-Dispatch](../src/engine/AudioEngine.cpp) · [Modi und Spurenzahlen im CSV](Multicore-DSP-Benchmarkmatrix.csv)

Zum Beginn der Grenzprüfung liefen zwei QA-Steuerprozesse parallel. Die zugehörigen OpenDAW-Testprozesse erhielten den regulären Stoppbefehl. Die betroffenen Zeilen tragen im CSV den Messkontext `überlappende QA-Sitzungen`. Für die bestätigten Grenzen zählen die anschließenden Einzelmessungen des exklusiv gestarteten QA-Steuerprozesses. [Protokoll des Neustarts](../out/qa/dsp-h/capacity-supervisor-restart.json)

<!-- phase-h-results-start -->
## Gemessene Kurzgrenzen je Profil

| Build | Profil | Fälle | Größter geprüft | Status dort | Größter im Budget | P99 dort, µs |
| --- | --- | --- | --- | --- | --- | --- |
| Debug | A | 6 | 256 | CALLBACK_OVERRUN | 128 | 6148 |
| Debug | B | 2 | 16 | COMPLETED | 16 | 3368 |
| Debug | C | 2 | 16 | COMPLETED | 16 | 5676 |
| Debug | D | 4 | 64 | OVERLOAD | 16 | 3854 |
| Debug | E | 4 | 64 | OVERLOAD | 8 | 2652 |
| Debug | F | 6 | 256 | OVERLOAD | 16 | 3323 |
| Debug | G | 6 | 256 | OVERLOAD | 16 | 8031 |
| Debug | H | 6 | 256 | OVERLOAD | 32 | 4088 |
| Release | A | 6 | 256 | COMPLETED | 256 | 7719 |
| Release | B | 2 | 16 | COMPLETED | 16 | 1202 |
| Release | C | 2 | 16 | COMPLETED | 16 | 5195 |
| Release | D | 4 | 64 | OVERLOAD | 32 | 5791 |
| Release | E | 4 | 64 | OVERLOAD | 32 | 6684 |
| Release | F | 6 | 256 | OVERLOAD | 64 | 7287 |
| Release | G | 6 | 256 | OVERLOAD | 16 | 5822 |
| Release | H | 6 | 256 | OVERLOAD | 64 | 6147 |

## Bestätigte Kurzgrenzen

| Build | Profil | Größtes Projekt mit drei bestandenen AUTO-Läufen | Weitere bestandene Grenzkonfigurationen |
| --- | --- | --- | --- |
| Debug | A | 256 | – |
| Debug | B | 16 | – |
| Debug | C | 16 | – |
| Debug | D | 8 | – |
| Debug | E | 8 | – |
| Debug | F | 16 | – |
| Debug | G | 8 | – |
| Debug | H | 32 | – |
| Release | A | 256 | – |
| Release | B | 16 | – |
| Release | C | 16 | – |
| Release | D | 32 | – |
| Release | E | 32 | – |
| Release | F | 32 | 64 in MANUAL 6, 64 in MANUAL 8 |
| Release | G | 16 | – |
| Release | H | 64 | – |

## Wiederholte Grenzmessungen

| Build | Projekt | Modus | Läufe | Im Budget | P99-Spanne, µs | Status |
| --- | --- | --- | --- | --- | --- | --- |
| Debug | A-128 | AUTO | 3 | 3 | 3553–4119 | COMPLETED × 3 |
| Debug | A-256 | AUTO | 3 | 3 | 6424–6627 | COMPLETED × 3 |
| Debug | B-16 | AUTO | 3 | 3 | 2685–2846 | COMPLETED × 3 |
| Debug | C-16 | AUTO | 3 | 3 | 4000–4133 | COMPLETED × 3 |
| Debug | D-8 | AUTO | 3 | 3 | 1854–1893 | COMPLETED × 3 |
| Debug | D-16 | AUTO | 3 | 0 | 2902–3140 | CALLBACK_OVERRUN × 3 |
| Debug | E-8 | AUTO | 3 | 3 | 2188–2363 | COMPLETED × 3 |
| Debug | E-16 | AUTO | 3 | 1 | 3429–5381 | CALLBACK_OVERRUN × 2, COMPLETED × 1 |
| Debug | F-16 | AUTO | 3 | 3 | 2602–2948 | COMPLETED × 3 |
| Debug | F-32 | AUTO | 3 | 0 | 4450–4880 | CALLBACK_OVERRUN × 3 |
| Debug | G-8 | AUTO | 3 | 3 | 4653–5417 | COMPLETED × 3 |
| Debug | G-16 | AUTO | 3 | 2 | 5497–5823 | CALLBACK_OVERRUN × 1, COMPLETED × 2 |
| Debug | H-32 | AUTO | 3 | 3 | 3292–3818 | COMPLETED × 3 |
| Debug | H-64 | AUTO | 3 | 0 | 6318–6812 | CALLBACK_OVERRUN × 2, OVERLOAD × 1 |
| Release | A-256 | AUTO | 3 | 3 | 5686–5850 | COMPLETED × 3 |
| Release | B-16 | AUTO | 3 | 3 | 1124–1320 | COMPLETED × 3 |
| Release | C-16 | AUTO | 3 | 3 | 4010–4482 | COMPLETED × 3 |
| Release | D-32 | AUTO | 3 | 3 | 4227–4736 | COMPLETED × 3 |
| Release | D-64 | AUTO | 3 | 1 | 7099–8010 | CALLBACK_OVERRUN × 1, COMPLETED × 1, OVERLOAD × 1 |
| Release | D-64 | MANUAL 6 | 3 | 2 | 6069–6969 | CALLBACK_OVERRUN × 1, COMPLETED × 2 |
| Release | D-64 | MANUAL 8 | 3 | 2 | 5594–5911 | CALLBACK_OVERRUN × 1, COMPLETED × 2 |
| Release | E-32 | AUTO | 3 | 3 | 4594–5306 | COMPLETED × 3 |
| Release | E-64 | AUTO | 5 | 0 | 9391–25022 | FALLBACK_AFTER_OVERLOAD × 2, OVERLOAD × 3 |
| Release | F-32 | AUTO | 3 | 3 | 3576–4380 | COMPLETED × 3 |
| Release | F-64 | AUTO | 3 | 2 | 5853–6784 | COMPLETED × 2, OVERLOAD × 1 |
| Release | F-64 | MANUAL 6 | 3 | 3 | 5115–5694 | COMPLETED × 3 |
| Release | F-64 | MANUAL 8 | 3 | 3 | 5070–5596 | COMPLETED × 3 |
| Release | G-16 | AUTO | 3 | 3 | 4556–5000 | COMPLETED × 3 |
| Release | G-32 | AUTO | 3 | 1 | 6522–7363 | CALLBACK_OVERRUN × 2, COMPLETED × 1 |
| Release | H-64 | AUTO | 3 | 3 | 4896–5364 | COMPLETED × 3 |
| Release | H-128 | AUTO | 3 | 1 | 8102–10074 | CALLBACK_OVERRUN × 1, COMPLETED × 1, OVERLOAD × 1 |
<!-- phase-h-results-end -->
