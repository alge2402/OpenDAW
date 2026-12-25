# Thread-Prioritäten

| Prüfpunkt | Windows QA | Ubuntu worker | Hyper-V-Gast |
| --- | --- | --- | --- |
| Geräteweg | Realtek über Windows Audio, 48 kHz / 480 Frames | Logitech G935 über ALSA/PulseAudio, 48 kHz / 480 Frames | Keine ALSA-Soundkarte |
| DSP-Worker | Registrierung bei MMCSS `Pro Audio`, angeforderte Priorität `LOW` | Host versucht `SCHED_RR` mit der niedrigsten Echtzeitpriorität. Das QA-Konto meldete `ulimit -r = 0` | QA-Konto meldete ebenfalls `ulimit -r = 0` |
| OS-Einstellung | Aktiven Windows-Energieplan im Inventar aufgezeichnet | `schedutil` im CPU-Frequenzinventar. PulseAudio-Sitzung mit G935 als Standardausgang | vCPU-Verfügbarkeit und Gast-Audiogeräte getrennt erhoben |

Die Priorität des Gerätecallbacks stammt aus dem jeweiligen JUCE-Backend. Die Priorität der Renderer-Worker und die Priorität der isolierten Hilfsprozesse sind davon getrennt. Das Linux-Konto meldete `perf_event_paranoid = 4`. Zähler für Cache-Misses werden nur ausgewiesen, wenn sie im Test tatsächlich erhoben werden konnten. CPU-Affinität, Energiepläne, Scheduler-Rechte und Sicherheitsrichtlinien wurden für K.3 global unverändert gelassen.

Die Linux-Prozessstichproben zeigen für die isolierten Helfer und den überwachten Host `SCHED_OTHER`. Im 16-Instanzen-Lauf bei MANUAL 4 meldeten alle vier Worker auf Windows QA aktive MMCSS-Priorisierung. Auf beiden Ubuntu-Systemen zeigten die vier Worker im selben Lauf keine Echtzeitpriorisierung. Der Ubuntu worker erlaubte CPUs 0–31, der Gast vCPUs 0–7. Der `perf stat`-Versuch für CPU-Zyklen, Kontextwechsel und Cache-Misses scheiterte mit den Nutzerrechten. Verwendet wurden deshalb die pro Thread lesbaren `schedstat`- und CPU-Zeitstichproben. Cache-Miss-Zahlen und Plugin-interne Parallelität einzelner Hersteller wurden nicht geschätzt.
