# OpenDAW 1.0.1 – Linux-Langzeittests · Phase J

Die Fälle spielen das jeweilige Projekt tatsächlich über den Gerätetreiber ab. Erfasste Callbacks, steigende lineare Transportposition oder gezählte Loop-Umläufe und das beobachtete Audiosignal belegen die Messdauer. Die isolierte Oberfläche erfasst GUI-Heartbeat und die lokale MCP-Sitzung beantwortet lesende Zeitproben. Die Erfassung führt Callback-, Worker-, Schutzstopp-, Speicher-, Thread- und Prozessdaten.

Für die zwei Vier-Stunden-Hauptläufe wurden getrennte Routen verwendet. Der lineare Lauf verwendet direktes ALSA am ALC1220, der Loop-Lauf verwendet den G935-Pfad über ALSA und PulseAudio. Die überlappende Laufzeit ist Teil des protokollierten Host-Lastprofils. Die produktive PulseAudio-Instanz blieb bestehen. Die Zusatzläufe am getakteten virtuellen Sink verwendeten eine eigene PulseAudio-Instanz mit privatem Unix-Socket und D-Bus.

## Laufbilanz

| Lauf | Build | Route | Sekunden | Callbacks | Umläufe | Parallele Tasks | Status |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [10 min](../out/qa/dsp-j/evidence/results/cases/soak-10m-verified/benchmark.json) | Clang Release | G935 über PulseAudio | 600,014 | 28.126 | 37 | 4 | PASS |
| [30 min](../out/qa/dsp-j/evidence/results/cases/soak-30m-clang/benchmark.json) | Clang Release | ALC1220 direkt | 1.800,001 | 84.379 | 112 | 4 | PASS |
| [1 h](../out/qa/dsp-j/evidence/results/cases/soak-1h-virtual/benchmark.json) | GCC Release | Virtueller PulseAudio-Null-Sink | 3.600,011 | 168.767 | 225 | 4 | PASS |
| [2 h](../out/qa/dsp-j/evidence/results/cases/soak-2h-virtual/benchmark.json) | GCC Release | Virtueller PulseAudio-Null-Sink | 7.200,007 | 337.526 | 450 | 4 | PASS |
| [4 h linear](../out/qa/dsp-j/evidence/results/cases/soak-4h-linear-multicore/benchmark.json) | GCC Release | ALC1220 direkt | 14.400,001 | 674.996 | 0 | 4 | PASS |
| [4 h Loop](../out/qa/dsp-j/evidence/results/cases/soak-4h-loop/benchmark.json) | GCC Release | G935 über PulseAudio | 14.400,010 | 674.934 | 899 | 4 | PASS |

| Lauf | P50 µs | P95 µs | P99 µs | Max µs | Budget | Worker-Frist | Verworfene Frames | Stumme Frames | Treiber-XRuns |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 10 min | 2.958 | 3.536 | 4.033 | 6.990 | 0 | 0 | 0 | 0 | 0 |
| 30 min | 2.811 | 3.249 | 3.704 | 12.597 | 0 | 0 | 0 | 0 | 0 |
| 1 h | 3.017 | 3.700 | 4.120 | 7.765 | 0 | 0 | 0 | 0 | 0 |
| 2 h | 3.031 | 3.678 | 4.168 | 6.980 | 0 | 0 | 0 | 0 | 0 |
| 4 h linear | 2.807 | 3.804 | 4.277 | 11.630 | 0 | 0 | 0 | 0 | 0 |
| 4 h Loop | 2.921 | 3.568 | 3.995 | 9.765 | 0 | 0 | 0 | 0 | 0 |

## Qualifizierung der Messung

Der erste lineare Entwurf verwendete ausschließlich gestreamte Audioclips. Die Engine meldete vier aktive Worker, aber keine parallel gestarteten Tasks. Dieser Vorlauf wurde nach etwa 22 Minuten beendet und bleibt als Rohbefund erhalten. Der Vier-Stunden-Linearlauf verwendet zusätzlich native SoundFont-Spuren im Submix. Der vorherige 22-Sekunden-Pilot bestätigte vier gleichzeitig arbeitende DSP-Tasks.

Der erste 10-Minuten-Loop lieferte 28.128 Callbacks, 37 tatsächliche Umläufe und null Callback- oder Worker-Fristverletzungen. Nach Abschluss der Audiomessung meldete das Startskript 126. Der Wiederholungslauf prüfte den Abschluss auf Clang Release in einem neuen privaten Profil.

| Lauf | CPU %¹ | HWM KiB | RSS nach Aufwärmen KiB | RSS Ende KiB | Threads max. | Prozesse max.² | GUI max. ms | MCP Antworten | MCP P95 ms | MCP max. ms | Load1 Median |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 10 min | 48,98 | 70.324 | 70.060 | 70.324 | 29 | 1 | 36,025 | 120 | 18,323 | 44,611 | 5,44 |
| 30 min | 47,58 | 71.072 | 69.664 | 71.072 | 28 | 1 | 27,381 | 360 | 18,025 | 28,213 | 2,99 |
| 1 h | 52,67 | 75.440 | 70.996 | 75.440 | 29 | 1 | 29,810 | 720 | 20,425 | 39,318 | 5,63 |
| 2 h | 53,06 | 75.576 | 70.524 | 75.576 | 29 | 1 | 45,767 | 1.437 | 19,724 | 53,538 | 5,06 |
| 4 h linear | 87,12 | 147.400 | 137.048 | 147.400 | 29 | 1 | 31,225 | 2.871 | 20,124 | 33,161 | 5,00 |
| 4 h Loop | 51,79 | 81.488 | 70.828 | 81.488 | 29 | 1 | 44,637 | 2.871 | 19,162 | 58,340 | 4,83 |

¹ Bezogen auf einen logischen Prozessor. ² Messprozess und direkte Kinder laut /proc. Xvfb und separat gestartete private Hilfsprozesse liegen außerhalb dieses Zählers. RSS nach der Aufwärmphase stammt aus der Messprobe nach rund fünf Minuten. Der GUI-Heartbeat verwendet 15-ms-Timer. MCP-Lesen wurde in den Langzeitfällen in Dreiergruppen in etwa 15-Sekunden-Abständen beprobt.

**10 min.** Start des Wrappers `2026-12-20T07:00:59+01:00`, PCM-Peak 0,053927, maximale GUI-Lücke 36,025 ms. [Checkpoints](../out/qa/dsp-j/evidence/results/cases/soak-10m-verified/checkpoints.jsonl) · [Ressourcen](../out/qa/dsp-j/evidence/results/cases/soak-10m-verified/resources.csv) · [MCP-Antworten](../out/qa/dsp-j/evidence/results/cases/soak-10m-verified/mcp-latency.jsonl) · [Prozessausgang](../out/qa/dsp-j/evidence/results/cases/soak-10m-verified/exit.txt)

**30 min.** Start des Wrappers `2026-12-20T11:05:40+01:00`, PCM-Peak 0,053927, maximale GUI-Lücke 27,381 ms. [Checkpoints](../out/qa/dsp-j/evidence/results/cases/soak-30m-clang/checkpoints.jsonl) · [Ressourcen](../out/qa/dsp-j/evidence/results/cases/soak-30m-clang/resources.csv) · [MCP-Antworten](../out/qa/dsp-j/evidence/results/cases/soak-30m-clang/mcp-latency.jsonl) · [Prozessausgang](../out/qa/dsp-j/evidence/results/cases/soak-30m-clang/exit.txt)

**1 h.** Start des Wrappers `2026-12-20T07:08:35+01:00`, PCM-Peak 0,053927, maximale GUI-Lücke 29,810 ms. [Checkpoints](../out/qa/dsp-j/evidence/results/cases/soak-1h-virtual/checkpoints.jsonl) · [Ressourcen](../out/qa/dsp-j/evidence/results/cases/soak-1h-virtual/resources.csv) · [MCP-Antworten](../out/qa/dsp-j/evidence/results/cases/soak-1h-virtual/mcp-latency.jsonl) · [Prozessausgang](../out/qa/dsp-j/evidence/results/cases/soak-1h-virtual/exit.txt)

**2 h.** Start des Wrappers `2026-12-20T08:08:43+01:00`, PCM-Peak 0,053927, maximale GUI-Lücke 45,767 ms. [Checkpoints](../out/qa/dsp-j/evidence/results/cases/soak-2h-virtual/checkpoints.jsonl) · [Ressourcen](../out/qa/dsp-j/evidence/results/cases/soak-2h-virtual/resources.csv) · [MCP-Antworten](../out/qa/dsp-j/evidence/results/cases/soak-2h-virtual/mcp-latency.jsonl) · [Prozessausgang](../out/qa/dsp-j/evidence/results/cases/soak-2h-virtual/exit.txt)

**4 h linear.** Start des Wrappers `2026-12-20T07:05:11+01:00`, PCM-Peak 0,054419, maximale GUI-Lücke 31,225 ms. [Checkpoints](../out/qa/dsp-j/evidence/results/cases/soak-4h-linear-multicore/checkpoints.jsonl) · [Ressourcen](../out/qa/dsp-j/evidence/results/cases/soak-4h-linear-multicore/resources.csv) · [MCP-Antworten](../out/qa/dsp-j/evidence/results/cases/soak-4h-linear-multicore/mcp-latency.jsonl) · [Prozessausgang](../out/qa/dsp-j/evidence/results/cases/soak-4h-linear-multicore/exit.txt)

**4 h Loop.** Start des Wrappers `2026-12-20T07:31:53+01:00`, PCM-Peak 0,053927, maximale GUI-Lücke 44,637 ms. [Checkpoints](../out/qa/dsp-j/evidence/results/cases/soak-4h-loop/checkpoints.jsonl) · [Ressourcen](../out/qa/dsp-j/evidence/results/cases/soak-4h-loop/resources.csv) · [MCP-Antworten](../out/qa/dsp-j/evidence/results/cases/soak-4h-loop/mcp-latency.jsonl) · [Prozessausgang](../out/qa/dsp-j/evidence/results/cases/soak-4h-loop/exit.txt)

Die drei Windows-Worker-Fristverletzungen und 274 stummgeschalteten Frames aus dem F-32-Vierstundenlauf bleiben ein eigener Vergleichsbefund. Die Linux-Langzeittests verwenden abweichende native Instrumente und Audiotreiber.

[Lineare WAV-Quelle und SHA-256](../out/qa/dsp-j/evidence/assets/linear-stream.json) · [Virtueller PulseAudio-Pfad](../out/qa/dsp-j/evidence/logs/virtual-pulse-route.log) · [Linearlauf-Konsolenprotokoll](../out/qa/dsp-j/evidence/logs/long-linear.log) · [Loop-Lauf-Konsolenprotokoll](../out/qa/dsp-j/evidence/logs/long-loop.log)
