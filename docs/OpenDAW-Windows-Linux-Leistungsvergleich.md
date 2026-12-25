# Windows-Linux-Leistungsvergleich

Echte 480-Frame-Gerätecallbacks und der getaktete Rendergraph werden separat bewertet. Das Primärbudget beträgt 10 ms bei 48 kHz. Ergebnisse des Hyper-V-Gasts sind Rendergraph- und Exportbefunde.

| System | K.2-Gegenprobe · Techno isoliert · MANUAL 4 | Callbacks | Über Budget | Worker-Fristen | Stumme Frames | Maximum |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Windows QA | PASS | 6.500 | 0 | 0 | 0 | 5,876 ms |
| Ubuntu worker | FAIL | 6.500 | 2.015 | 0 | 0 | 13,683 ms |

Die Gegenprobe reproduziert den Unterschied ohne Worker-Fristverletzung oder stummgeschaltete Frames. Der Befund trennt die Außenfrist des Gerätecallbacks von der engeren internen Worker-Frist. Er belegt keine alleinige Ursache.

## Testsysteme

| System | Betriebssystem | Prozessor | Arbeitsspeicher laut Betriebssystem | Compiler |
| --- | --- | --- | ---: | --- |
| Windows QA X Series | Windows 11 Pro, Build 26300 | Core Ultra 9 185H, 16 Kerne und 22 logische CPUs | 95,5 GiB | MSVC 19.52 |
| Ubuntu worker | Ubuntu 24.04.5 LTS | Ryzen Threadripper 2950X, 16 Kerne und 32 logische CPUs | 125,7 GiB | GCC 13.3 und Clang 17.0.6 |
| Hyper-V-Gast | Ubuntu 24.04.5 LTS | 8 vCPUs, Gasttopologie mit 4 Kernen | 15,6 GiB | GCC 13.3 und Clang 17.0.6 |

[Windows-Inventar](../out/qa/dsp-k3/logs/windows-hardware.json) · [Ubuntu worker-Inventar](../out/qa/dsp-k3/logs/ai-hardware.log) · [VM-Inventar](../out/qa/dsp-k3/logs/vm-hardware.log)

## Gerätemessung nach K.3

| System und Verarbeitung · Techno | Modus | Callbacks | Über 10 ms | Worker-Fristen | Stumme Frames | Maximum |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Windows QA · isoliert | MANUAL 4 | 6.501 | 0 | 0 | 0 | 6,295 ms |
| Windows QA · isoliert | AUTO, 4 effektiv | 6.501 | 0 | 0 | 0 | 5,627 ms |
| Windows QA · nativ | MANUAL 4 | 6.501 | 465 | 1 | 32 | 15,475 ms |
| Windows QA · nativ | AUTO, 4 effektiv | 6.501 | 436 | 0 | 0 | 14,727 ms |
| Ubuntu worker · isoliert · PulseAudio | MANUAL 4 | 6.501 | 945 | 1 | 32 | 13,634 ms |
| Ubuntu worker · isoliert · PulseAudio | AUTO, 4 effektiv | 6.500 | 1.611 | 1 | 96 | 12,570 ms |
| Ubuntu worker · isoliert · direktes ALSA | MANUAL 4 | 6.501 | 1.267 | 0 | 0 | 12,693 ms |
| Ubuntu worker · nativ · PulseAudio | MANUAL 4 | 5.528 | 5.178 | 2 | 64 | 23,244 ms |
| Ubuntu worker · nativ · PulseAudio | AUTO, 4 effektiv | 5.266 | 4.971 | 3 | 352 | 15,944 ms |

Der abschließende Windows QA-Test mit dem finalen K.3-Build wiederholte Techno isoliert unter MANUAL 4. Alle 6.501 Realtek-Callbacks blieben mit maximal 6,176 ms im Budget. Die vier Worker blieben aktiv. [Geräterohdaten](../out/qa/dsp-k3/results/k3-windows-final-device/device/Techno-isolated-480-4/physical-callbacks.csv)

Die frische native K.2-Kontrolle auf demselben G935 verzeichnete 5.018 Überschreitungen bei 5.363 Callbacks, drei Worker-Fristverletzungen und 160 stumme Frames. Unter MANUAL 4 überschritten in beiden Versionen rund 94 % der nativen Callbacks das Budget. Der geringere Druck durch isolierte Hilfsprozesse behebt diese native Lastgrenze nicht.

Am G935 empfing PulseAudio während der Messung einen OpenDAW-Stream mit Float-PCM bei 48 kHz. Der Hardware-Sink arbeitete mit 44,1 kHz, der Stream meldete `speex-float-1`. Das direkte 48-kHz-ALSA-Gerät umging diesen Pfad und verfehlte die Frist weiterhin. Der beobachtete Resampler ist damit keine notwendige Bedingung für die Überschreitungen.

[Callback-Zeitmessungen](../out/qa/dsp-k3/Callback-Zeitmessungen.csv) · [Gerätecallback-Diagramm](../out/qa/dsp-k3/charts/Geraete-Callback-Zeiten.png)

## Getakteter Rendergraph

| Blockgröße bei 48 kHz | Callback-Budget |
| ---: | ---: |
| 64 | 1,333 ms |
| 128 | 2,667 ms |
| 256 | 5,333 ms |
| 480 | 10,000 ms |
| 512 | 10,667 ms |
| 1.024 | 21,333 ms |
| 2.048 | 42,667 ms |

Die Laufprotokolle der drei Systeme weisen für die Techno-Kopie denselben SHA-256-Wert aus. Die Versions- und Graphprüfung bestätigt auf allen drei Systemen die lokalen VSTi-FX-Bundles. Die Matrix umfasst SERIAL, AUTO und MANUAL 2, 4, 6, 8, 12 und 16. In der VM waren für das getaktete Rendering MANUAL 2, 4 und 6 verfügbar. Jeder Abschluss mit PASS erreichte das volle 65-Sekunden-Ziel. Ein Abbruch beim ersten Fehlkriterium zählt als FAIL.


Auf dem Ubuntu worker verfehlten alle 112 Techno-Konfigurationen die Kurzzeitprüfung. Der Hyper-V-Gast führte 70 Konfigurationen aus. Drei isolierte 1.024-Frame-Läufe bestanden mit MANUAL 2, MANUAL 4 und AUTO. 67 liefen in eine Fristverletzung und 42 weitere benötigten mehr Worker, als der Acht-vCPU-Gast bereitstellte. Die Windows- und VM-Last teilen sich physischen Prozessor und Speicher. Ein Unterschied zwischen beiden Testumgebungen kann daher auch von gleichzeitiger Hostlast stammen. [Benchmarkmatrix](../out/qa/dsp-k3/Benchmarkmatrix.csv)

| Windows QA · Techno | Nativ PASS / FAIL | Isoliert PASS / FAIL |
| ---: | ---: | ---: |
| 64 Frames | 0 / 8 | 0 / 8 |
| 128 Frames | 0 / 8 | 4 / 4 |
| 256 Frames | 0 / 8 | 5 / 3 |
| 480 Frames | 0 / 8 | 8 / 0 |
| 512 Frames | 0 / 8 | 8 / 0 |
| 1.024 Frames | 0 / 8 | 8 / 0 |
| 2.048 Frames | 0 / 8 | 8 / 0 |
