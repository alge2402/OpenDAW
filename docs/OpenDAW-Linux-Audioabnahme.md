# OpenDAW 1.0.1 – Linux-Audioabnahme · Phase J

Die praktischen Gerätetests verwendeten das native ALSA-Backend. Der Ausgabepfad über ein PulseAudio-PCM bediente das G935. Am ALC1220 wurden die Pilot- und linearen Langzeitmessungen mit direktem ALSA-Gerätezugriff ausgeführt. Eine separate private PulseAudio-Instanz mit einem getakteten Null-Sink liefert als virtuell gekennzeichnete Zusatzmessungen.

| Backend oder Route | Befund |
| --- | --- |
| ALSA direkt am ALC1220 | Physische Ausgabe, 48 kHz, zwei Ausgänge. Der Kernel meldete 1.024 Frames pro Periode und 4.096 Frames im Treiberpuffer. |
| ALSA mit aktivem PulseAudio und G935 | Physische Wiedergabe. Die Matrix erfasst die im Build tatsächlich aktiven Sample- und Callback-Größen getrennt von den USB-Kernelpuffern. Der Gerätewechsel aktivierte einen Treibereingang und zwei Ausgänge. |
| Separater PulseAudio-Null-Sink | Getakteter virtueller Wiedergabepfad in einer privaten PulseAudio-Instanz. PCM-, Callback- und Langzeitdaten sind separat ausgewiesen. |
| JACK und PipeWire | Laufzeitbibliotheken im Inventar. In den geprüft gestarteten OpenDAW-Builds gibt es keinen aktiven nativen Backendpfad für diese Dienste. |

Von 56 Geräte-Wiederholungen bestanden 52. Die Pufferangaben beziehen sich auf den tatsächlich aktiven OpenDAW-Callback. Für PulseAudio verwendet das USB-Gerät einen eigenen Kernelpuffer. Auf einem aktiven Pfad wurden 44,1 kHz, eine 44.100-Frame-Periode und ein 88.200-Frame-Puffer beobachtet. Der direkte ALSA-Pfad führt die Anwendung mit 48 kHz am 1.024-Frame-Callback. [Aktive Audio-Ein-/Ausgänge](../out/qa/dsp-j/evidence/results/cases/capture-and-output/device.json)

Der private virtuelle ALSA-PulseAudio-Rundlauf nahm das eigene QA-Signal als Mono-Clip bei 48 kHz auf. 96.256 empfangene Frames wurden vollständig geschrieben. Peak 0,073029, RMS 0,042626. [Aufnahmeprotokoll](../out/qa/dsp-j/evidence/results/cases/virtual-capture-loopback-verified/capture.json) · [Referenz-WAV](../out/qa/dsp-j/evidence/results/cases/virtual-capture-loopback-verified/loopback.wav) · [Monitorroute](../out/qa/dsp-j/evidence/logs/virtual-capture-route-verified.log)

| Hz angefragt | Frames | Hz / Frames aktiv | PASS | Callback P99 µs | Intervall P50 µs | Intervall P95 µs | Treiber-XRuns |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 44.100 | 64 | 44.100 / 64 | 2/2 | 133–147 | 104–113 | 8.186–8.217 | 0 |
| 44.100 | 128 | 44.100 / 128 | 2/2 | 234–266 | 247–263 | 8.254–8.259 | 0 |
| 44.100 | 256 | 44.100 / 256 | 2/2 | 440–454 | 4.226–4.251 | 8.247–8.283 | 0 |
| 44.100 | 480 | 44.100 / 480 | 2/2 | 672–858 | 8.239–10.746 | 16.304–16.324 | 0 |
| 44.100 | 512 | 44.100 / 512 | 2/2 | 912–1.091 | 8.217–8.248 | 16.259–16.296 | 0 |
| 44.100 | 1024 | 44.100 / 1024 | 2/2 | 1.412–1.902 | 24.680–24.681 | 30.746–30.807 | 0 |
| 44.100 | 2048 | 44.100 / 2048 | 2/2 | 2.718–2.918 | 38.666–38.740 | 77.108–77.245 | 0 |
| 48.000 | 64 | 48.000 / 64 | 1/2 | 125–131 | 104–110 | 4.262–8.216 | 0–14 |
| 48.000 | 128 | 48.000 / 128 | 2/2 | 199–266 | 144–194 | 8.253–12.164 | 0 |
| 48.000 | 256 | 48.000 / 256 | 2/2 | 454–483 | 4.217–4.242 | 8.246–8.493 | 0 |
| 48.000 | 480 | 48.000 / 480 | 2/2 | 829–879 | 10.194–10.248 | 15.243–15.342 | 0 |
| 48.000 | 512 | 48.000 / 512 | 2/2 | 758–951 | 10.841–10.882 | 16.209–16.244 | 0 |
| 48.000 | 1024 | 48.000 / 1024 | 2/2 | 1.880–1.914 | 20.294–20.306 | 30.395–30.408 | 0 |
| 48.000 | 2048 | 48.000 / 2048 | 2/2 | 2.729–3.484 | 48.889–48.920 | 48.983–49.000 | 0 |
| 88.200 | 64 | 88.200 / 64 | 2/2 | 130–139 | 98–100 | 4.195–4.199 | 0 |
| 88.200 | 128 | 88.200 / 128 | 2/2 | 243–289 | 183–185 | 8.179–8.185 | 0 |
| 88.200 | 256 | 88.200 / 256 | 2/2 | 421–497 | 414–438 | 8.313–8.336 | 0 |
| 88.200 | 480 | 88.200 / 480 | 2/2 | 821–904 | 4.204–4.220 | 8.237–8.241 | 0 |
| 88.200 | 512 | 88.200 / 512 | 2/2 | 862–890 | 4.242–4.264 | 8.266–8.303 | 0 |
| 88.200 | 1024 | 88.200 / 1024 | 2/2 | 1.796–1.888 | 11.815–11.863 | 11.970–11.978 | 0 |
| 88.200 | 2048 | 88.200 / 2048 | 2/2 | 2.552–2.963 | 17.649–17.688 | 35.146–35.197 | 0 |
| 96.000 | 64 | 96.000 / 64 | 0/2 | 159–163 | 99–103 | 4.181–4.331 | 1–2 |
| 96.000 | 128 | 96.000 / 128 | 2/2 | 228–234 | 162–163 | 8.213–8.224 | 0 |
| 96.000 | 256 | 96.000 / 256 | 2/2 | 450–541 | 358–497 | 8.246–8.310 | 0 |
| 96.000 | 480 | 96.000 / 480 | 1/2 | 719–853 | 1.650–4.227 | 8.199–8.277 | 0–1 |
| 96.000 | 512 | 96.000 / 512 | 2/2 | 946–952 | 2.500–8.160 | 8.366–12.223 | 0 |
| 96.000 | 1024 | 96.000 / 1024 | 2/2 | 1.347–1.799 | 10.892–10.959 | 16.237–16.345 | 0 |
| 96.000 | 2048 | 96.000 / 2048 | 2/2 | 3.058–3.527 | 20.314–20.362 | 30.385–30.458 | 0 |

Abweichungen in den Einzelmessungen [rate-gcc-release-48000-64-1](../out/qa/dsp-j/evidence/results/cases/rate-gcc-release-48000-64-1/benchmark.json) (dropouts), [rate-gcc-release-96000-480-1](../out/qa/dsp-j/evidence/results/cases/rate-gcc-release-96000-480-1/benchmark.json) (dropouts), [rate-gcc-release-96000-64-1](../out/qa/dsp-j/evidence/results/cases/rate-gcc-release-96000-64-1/benchmark.json) (dropouts), [rate-gcc-release-96000-64-2](../out/qa/dsp-j/evidence/results/cases/rate-gcc-release-96000-64-2/benchmark.json) (dropouts).

Eine der ursprünglichen MANUAL-4-Messungen am 48-Tick-Loop meldete einen Treiber-XRun. Die beiden Wiederholungen mit identischen 256 Frames erfassen den Befund separat.

| Fall | Modus | Frames | Umläufe | Parallele Tasks | Callbackfristen | Workerfristen | XRuns | Status |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| [loop48-audio-0](../out/qa/dsp-j/evidence/results/cases/loop48-audio-0/benchmark.json) | SERIAL | 256 | 400 | 0 | 0 | 0 | 0 | PASS |
| [loop48-audio-1](../out/qa/dsp-j/evidence/results/cases/loop48-audio-1/benchmark.json) | AUTO | 256 | 400 | 0 | 0 | 0 | 0 | PASS |
| [loop48-audio-2](../out/qa/dsp-j/evidence/results/cases/loop48-audio-2/benchmark.json) | MANUAL | 256 | 404 | 4 | 0 | 0 | 1 | FAIL |
| [loop48-audio-manual4-256-retest-1](../out/qa/dsp-j/evidence/results/cases/loop48-audio-manual4-256-retest-1/benchmark.json) | MANUAL | 256 | 413 | 4 | 0 | 0 | 0 | PASS |
| [loop48-audio-manual4-256-retest-2](../out/qa/dsp-j/evidence/results/cases/loop48-audio-manual4-256-retest-2/benchmark.json) | MANUAL | 256 | 404 | 4 | 0 | 0 | 0 | PASS |
| [loop480-hybrid-0](../out/qa/dsp-j/evidence/results/cases/loop480-hybrid-0/benchmark.json) | SERIAL | 1024 | 32 | 0 | 0 | 0 | 0 | PASS |
| [loop480-hybrid-1](../out/qa/dsp-j/evidence/results/cases/loop480-hybrid-1/benchmark.json) | AUTO | 1024 | 32 | 4 | 0 | 0 | 0 | PASS |
| [loop480-hybrid-2](../out/qa/dsp-j/evidence/results/cases/loop480-hybrid-2/benchmark.json) | MANUAL | 1024 | 32 | 4 | 0 | 0 | 0 | PASS |

| Grenzfall oder Zusatztest | Frames | P99 µs | Callbackfristen | Workerfristen | Treiber-XRuns | Status |
| --- | --- | --- | --- | --- | --- | --- |
| [effect-serial1024-8-1](../out/qa/dsp-j/evidence/results/cases/effect-serial1024-8-1/benchmark.json) | 1024 | 28.901 | 168 | 0 | 0 | FAIL |
| [effect-serial1024-8-2](../out/qa/dsp-j/evidence/results/cases/effect-serial1024-8-2/benchmark.json) | 1024 | 28.929 | 168 | 0 | 0 | FAIL |
| [effects2048-16-1](../out/qa/dsp-j/evidence/results/cases/effects2048-16-1/benchmark.json) | 2048 | 38.407 | 1 | 2 | 0 | FAIL |
| [effects2048-16-2](../out/qa/dsp-j/evidence/results/cases/effects2048-16-2/benchmark.json) | 2048 | 38.405 | 1 | 2 | 0 | FAIL |
| [effects2048-8-1](../out/qa/dsp-j/evidence/results/cases/effects2048-8-1/benchmark.json) | 2048 | 36.712 | 1 | 0 | 0 | FAIL |
| [effects2048-8-2](../out/qa/dsp-j/evidence/results/cases/effects2048-8-2/benchmark.json) | 2048 | 33.267 | 1 | 0 | 0 | FAIL |
| [rate-clang-counter-48000-64-1](../out/qa/dsp-j/evidence/results/cases/rate-clang-counter-48000-64-1/benchmark.json) | 64 | 143 | 0 | 0 | 0 | PASS |
| [rate-clang-counter-48000-64-2](../out/qa/dsp-j/evidence/results/cases/rate-clang-counter-48000-64-2/benchmark.json) | 64 | 125 | 0 | 0 | 1 | FAIL |
| [rate-clang-counter-96000-480-1](../out/qa/dsp-j/evidence/results/cases/rate-clang-counter-96000-480-1/benchmark.json) | 480 | 928 | 0 | 0 | 0 | PASS |
| [rate-clang-counter-96000-480-2](../out/qa/dsp-j/evidence/results/cases/rate-clang-counter-96000-480-2/benchmark.json) | 480 | 742 | 0 | 0 | 0 | PASS |
| [rate-clang-counter-96000-64-1](../out/qa/dsp-j/evidence/results/cases/rate-clang-counter-96000-64-1/benchmark.json) | 64 | 175 | 0 | 0 | 1 | FAIL |
| [rate-clang-counter-96000-64-2](../out/qa/dsp-j/evidence/results/cases/rate-clang-counter-96000-64-2/benchmark.json) | 64 | 177 | 0 | 0 | 5 | FAIL |
| [realtime-mode-sampler-auto](../out/qa/dsp-j/evidence/results/cases/realtime-mode-sampler-auto/benchmark.json) | 1024 | 2.409 | 0 | 0 | 0 | PARTIAL |
| [realtime-mode-sampler-auto-verified](../out/qa/dsp-j/evidence/results/cases/realtime-mode-sampler-auto-verified/benchmark.json) | 1024 | 2.031 | 0 | 0 | 0 | PASS |
| [realtime-mode-sampler-serial](../out/qa/dsp-j/evidence/results/cases/realtime-mode-sampler-serial/benchmark.json) | 1024 | 2.393 | 0 | 0 | 0 | PARTIAL |
| [realtime-mode-sampler-serial-verified](../out/qa/dsp-j/evidence/results/cases/realtime-mode-sampler-serial-verified/benchmark.json) | 1024 | 2.583 | 0 | 0 | 0 | PASS |
| [realtime-mode-soundfont-auto](../out/qa/dsp-j/evidence/results/cases/realtime-mode-soundfont-auto/benchmark.json) | 1024 | 2.569 | 0 | 0 | 0 | PARTIAL |
| [realtime-mode-soundfont-auto-verified](../out/qa/dsp-j/evidence/results/cases/realtime-mode-soundfont-auto-verified/benchmark.json) | 1024 | 2.539 | 0 | 0 | 0 | PASS |
| [realtime-mode-soundfont-serial](../out/qa/dsp-j/evidence/results/cases/realtime-mode-soundfont-serial/benchmark.json) | 1024 | 3.145 | 0 | 0 | 0 | PARTIAL |
| [realtime-mode-soundfont-serial-verified](../out/qa/dsp-j/evidence/results/cases/realtime-mode-soundfont-serial-verified/benchmark.json) | 1024 | 3.606 | 0 | 0 | 0 | PASS |

## Transport und Loop

Im gezielten Mischprojekt mit Audio, Sampler, SoundFont und Dexed bestanden 120 kontrollierte Start-Stopp-Zyklen. Die Prüfung wartet auf die Bestätigung des zentralen Stops und auf stille Callback-Ausgabe ohne gehaltene Stimmen. Die gemeinsame Suite prüft Seek, MIDI-Note-Off und die Kanal-Stopbefehle sowie Projektwechsel und Wiederherstellung. Der WAV-Seek verwendet unterschiedlich belegte Quellsamples, damit korrekte Positionierung auch an den Audiodaten erkennbar ist.

Der kurze Audio-Loop mit 48 Ticks wurde in SERIAL, AUTO und MANUAL ausgeführt. Der MANUAL-4-Lauf zählte 404 Loop-Grenzen, hatte vier gleichzeitig arbeitende DSP-Knoten und meldete null Worker-Fristverletzungen. Der 480-Tick-Loop mit nativen und isolierten VST3-Instanzen zählte in MANUAL 4 32 Grenzen. Der Retest zählt die Transport-Epochen an den tatsächlichen Loop-Grenzen. Der erste GUI-Abtastversuch war für kurze Loops ungeeignet. Die samplegenauen Audio- und MIDI-Grenzen und die Lease- und Schutzpfade sind zusätzlich durch die gezielten gemeinsamen Regressionen abgedeckt.

Der spezifische Windows-Ducking-Effekt der Referenzprojekte bleibt wegen des fehlenden nativen Moduls blockiert. Die Prüfung gemeinsamer Zeit- und Transportpfade bleibt dokumentiert. Die genaue Wiedergabe der Windows-Referenzen mit ihren fehlenden Klassen ist weiterhin blockiert.

## Native Instrumente und PCM-Qualität

Die gemeinsame Suite prüft Einzel- und Multisamples, Drumkits, Key- und Velocity-Zonen, Polyphonie, Sample-Loops, Speicher- und Presetpfade. Die Linux-Messung umfasst mehrere Instanzen in Echtzeit und offline. Die SoundFont-Suite enthält SF2 und SF3, Bank- und Programmauswahl, Controller, Sustain, Pitch Bend, Mehrfachinstanzen, gemeinsam gehaltene Ressourcen und gespeicherte Zustände. Dazu kommen die praktischen 16-Spur-Läufe mit kleiner und 554-MiB-SF2. Für beide reinen SoundFont-Profile begrenzt das Projektmodell die Zahl der zugewiesenen Spuren auf 16. Oberhalb liegende Aufbaubefunde sind als NOT SUPPORTED ausgewiesen.

| Profil | Max. stabile Signalspuren | Gesamtspuren | Stabile Laststufen | P99 am Maximum µs | Profilumfang |
| --- | --- | --- | --- | --- | --- |
| Audio | 128 | 128 | 8, 16, 32, 64, 128 | 14.895–16.261 | Bis zum größten geprüften Umfang |
| Sampler | 16 | 16 | 8, 16 | 3.308–4.210 | 16 Sampler-Spuren gemäß Projektmodell |
| SoundFont SF2 | — | — | keine | nicht erfasst | 16 SoundFont-Spuren gemäß Projektmodell |
| SoundFont SF2, 554 MiB | 16 | 16 | 8, 16 | 10.074–10.179 | 16 SoundFont-Spuren gemäß Projektmodell |
| Dexed nativ | 64 | 64 | 64 | 13.577–14.912 | Testprofil endet bei 64 Signalspuren |
| Dexed isoliert | 32 | 32 | 8, 16, 32 | 8.459–9.235 | Testprofil endet bei 32 isolierten Instanzen |
| Gemischt | 64 | 64 | 8, 16, 32, 64 | 13.133–14.202 | 16 Sampler- und 16 SoundFont-Spuren bei 64 Signalspuren |
| Drei CHOW-Inserts je Spur | — | — | keine | nicht erfasst | Keine stabile Laststufe bei 1.024 Frames und MANUAL 4. 64 VST3-Slots begrenzen größere Projekte mit drei Inserts je Spur. |
| Automatisierter Submix | 32 | 33 | 8, 16, 32 | 5.628–7.022 | Originalprofil mit einer SoundFont-Spur je zwei Signalspuren |
| Vier automatisierte Submixe | 124 | 128 | 32, 64, 128 | 15.586–16.407 | Vier Busse und höchstens 16 SoundFont-Spuren |
| Natives Dexed und isolierte Inserts | 32 | 32 | 8, 16, 32 | 12.461–13.184 | Testprofil bis 32 Signalspuren |

| A-256-Nachtest | Frames | P99 µs | Maximum µs | Callback-Budget | Worker-Frist | Status |
| --- | --- | --- | --- | --- | --- | --- |
| [reference-a256-1024-1](../out/qa/dsp-j/evidence/results/cases/reference-a256-1024-1/benchmark.json) | 1024 | 20.536 | 20.836 | 0 | 0 | PASS |
| [reference-a256-1024-2](../out/qa/dsp-j/evidence/results/cases/reference-a256-1024-2/benchmark.json) | 1024 | 21.730 | 30.255 | 24 | 0 | FAIL |
| [reference-a256-2048-1](../out/qa/dsp-j/evidence/results/cases/reference-a256-2048-1/benchmark.json) | 2048 | 35.460 | 37.811 | 0 | 0 | PASS |
| [reference-a256-2048-2](../out/qa/dsp-j/evidence/results/cases/reference-a256-2048-2/benchmark.json) | 2048 | 39.993 | 47.588 | 1 | 0 | FAIL |

Die sechs weiteren Windows-Projekte bleiben wegen fehlender Linux-Klassen für vollständige Wiedergabe BLOCKED. Die Projektdateien einschließlich VST3-States bestehen den Roundtrip. [Projektinventar](../out/qa/dsp-j/evidence/results/references/project-compatibility.json)

Die CHOWTapeModel-Kette mit drei Inserts je Spur löste bei 48 kHz, 1.024 Frames und MANUAL 4 drei Schutzstopps aus. Die vierte Messung lief vollständig mit einer Callback-Budgetüberschreitung. Bei 2.048 Frames und 16 Spuren stoppten beide Wiederholungen mit je zwei Worker-Fristverletzungen. Die Engine schaltete dabei 1.280 beziehungsweise 1.472 Frames stumm.

| Fall | Erfasste Sekunden | Callbackfristen | Workerfristen | Verworfene Frames | Stumme Frames |
| --- | --- | --- | --- | --- | --- |
| [8 Spuren, Wiederholung 2](../out/qa/dsp-j/evidence/results/cases/capacity-gcc-release-effects-8-2/benchmark.json) | 4,804 | 1 | 1 | 0 | 1152 |
| [16 Spuren, Wiederholung 1](../out/qa/dsp-j/evidence/results/cases/capacity-gcc-release-effects-16-1/benchmark.json) | 0,135 | 1 | 2 | 0 | 896 |
| [16 Spuren, Wiederholung 2](../out/qa/dsp-j/evidence/results/cases/capacity-gcc-release-effects-16-2/benchmark.json) | 0,136 | 1 | 2 | 0 | 960 |

## Offline-Exporte und Stems

| Build | Exporte | PASS | 768.000 Frames | Endliche PCM-Samples | State exakt |
| --- | --- | --- | --- | --- | --- |
| GCC Release | 48 | 48 | 48 | 48 | 48 |
| Clang Release | 32 | 32 | 32 | 32 | 32 |

Die QA-Exporte prüfen den vollständigen 16-Sekunden-Bereich, ein von null verschiedenes PCM-Signal, null geclippte Samples und unveränderte Projekt- und VST3-Zustände vor und nach dem Auftrag. FFmpeg prüfte dekodierten Peak, RMS, True Peak und endliche Samples unabhängig von OpenDAW. Die native und isolierte Stem-Ausgabe wird je Spur-ID mit dem gemessenen PCM-Differenzwert verglichen.

| Stem | Frames nativ | Frames isoliert | Gleiche PCM-SHA-256 | Differenz-Peak | Differenz-RMS |
| --- | --- | --- | --- | --- | --- |
| 1 | 768.000 | 768.000 | nein | 0,0222911 | 0,0073265 |
| 106 | 768.000 | 768.000 | nein | 0,0263858 | 0,0086361 |
| 36 | 768.000 | 768.000 | nein | 0,0235632 | 0,0077449 |
| 71 | 768.000 | 768.000 | nein | 0,0249586 | 0,0081802 |

**Dexed-Stem-Gleichheit PARTIAL.** Die vier Stem-Paare hatten in beiden Ausführungsarten dieselbe Länge. Die isolierte Ausgabe lag je nach Spur um −32 oder +32 Frames zur nativen Ausgabe versetzt. Das entspricht 0,667 ms Betrag bei 48 kHz. Die verschobene Zeitlage war über alle 2-Sekunden-Fenster stabil. Der RMS-Differenzwert nach Ausrichtung lag bei 0,0000000–0,0002370. Die Wiederholungen im jeweils selben Modus zeigten nur Differenzen in der Rundungsgröße. Mit dem deterministischen OpenDAW-QA-Sine-Kontrollinstrument waren 4 von 4 Paaren bytegleich. Der Dexed-Befund bleibt für die native und isolierte Wiedergabe bestehen. [Stem-Ausrichtung und Wiederholbarkeit](../out/qa/dsp-j/evidence/results/stem-timing-analysis.json)

Die Windows-Gegenprüfung der Ducking-Zeitbasis verwendete die H.1-Stereo-Fixture mit aktivem VSTi-FX Ducking. Zwölf Stereo-Läufe und acht Mono-Kontrollläufe mit QA-Sine lieferten bytegleiches Float32-PCM zum zugehörigen H.1-Nachweis. Vier der Stereo-Läufe isolierten zusätzlich das Ducking-Modul. Getestet wurden Debug und Release in SERIAL und AUTO. Das native Linux-Modul fehlt weiterhin. [Windows-Ducking-PCM-Vergleich](../out/qa/dsp-j/windows-ducking/comparison.json)

Die erste unabhängige WAV-Auswertung übergab ein Stem-Ausgabeverzeichnis an FFprobe. Die korrigierte Auswertung verarbeitet die vorhandenen WAV-Dateien dieses unveränderten Exports. [Auswertungs-Wiederholung](../out/qa/dsp-j/evidence/logs/wav-analysis-retest.log)

[Native Stems](../out/qa/dsp-j/evidence/results/cases/stem-vst3/export.json) · [Isolierte Stems](../out/qa/dsp-j/evidence/results/cases/stem-vst3-isolated/export.json) · [WAV-Signalanalyse](../out/qa/dsp-j/evidence/results/wav-analysis.json) · [Stem-Differenzen](../out/qa/dsp-j/evidence/results/stem-comparison.json)

Die gemessenen WAV- und Callback-Signale belegen technische Wiedergabe und Export. Eine subjektive Hörabnahme am realen Ausgang steht aus. Virtuelle Messungen bleiben entsprechend gekennzeichnet.

[Ratenmatrix](../out/qa/dsp-j/evidence/results/rates-gcc-release.jsonl) · [Kapazität](../out/qa/dsp-j/evidence/results/capacity-gcc-release.jsonl) · [GCC-Worker](../out/qa/dsp-j/evidence/results/workers-gcc-release.jsonl) · [Clang-Worker](../out/qa/dsp-j/evidence/results/workers-clang-release.jsonl) · [GCC-Offline](../out/qa/dsp-j/evidence/results/offline-gcc-release.jsonl) · [Clang-Offline](../out/qa/dsp-j/evidence/results/offline-clang-release.jsonl) · [Alle Fälle](../out/qa/dsp-j/evidence/results/cases) · [Linux-CTest](../out/qa/dsp-j/evidence/results/ctest) · [QA-Assets SHA-256](../out/qa/dsp-j/evidence/results/qa-assets.sha256) · [Geräteinventar](../out/qa/dsp-j/evidence/logs/inventory.txt) · [Aktive PCM-Routen](../out/qa/dsp-j/evidence/logs/active-pcm-routes.txt) · [120 Transportzyklen](../out/qa/dsp-j/evidence/results/cases/pilot-transport-verified/benchmark.json)
