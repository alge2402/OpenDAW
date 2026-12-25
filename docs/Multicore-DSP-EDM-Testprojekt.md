# EDM-QA-Projekt und technische Audiomessung

**OpenDAW 1.0.1 · Phase G · Windows QA · Windows x64 Debug**

**OpenDAW - VSTi-Synth Multicore Compatibility Test** · 132 BPM · 4/4 · F#-Moll · 64 Takte. IN liegt bei Takt 1, OUT bei Takt 65. Loop war deaktiviert und Auto-Stopp aktiviert. Die Projektdauer beträgt 116,363636 s bei 960 PPQ. [Gespeichertes OpenDAW-Projekt](../out/qa/dsp-g/edm-native/OpenDAW%20-%20VSTi-Synth%20Multicore%20Compatibility%20Test.opendaw)

Das Originalstück verwendet die Folge F#m–D–A–E, zwei Drops, einen Break und zwei mehrtaktige Riser. Es enthält 2.920 MIDI-Noten, Modulationspunkte, Mixerautomation und 14 musikalische Spuren. Die fünf Submix-Busse führen zum Master.

**14 von 14** exportierten Einzelspuren enthalten ein messbares Signal. Die fünf Bus-Stichproben verwenden ein acht Takte langes Solo-Fenster und die nachgelagerte Master-Kette, sofern die Messungen vorliegen. Die WAV-Dateien sind 48-kHz-Float32. True Peak ist eine 4-fach oversampelte Schätzung. Die integrierte Lautheit nutzt K-Gewichtung mit absolutem und relativem Gate.

| Spur bzw. Bus | Peak linear | RMS linear | True Peak linear | LUFS |
| --- | --- | --- | --- | --- |
| 001 - 01 - Kick - 6 | 0,032603 | 0,005253 | 0,032614 | -44,83 |
| 002 - 02 - Drums - 233 | 0,145893 | 0,007112 | 0,159528 | -35,92 |
| 003 - 03 - Sub Bass - 656 | 0,077677 | 0,031202 | 0,077678 | -30,41 |
| 004 - 04 - Analog Bass - 848 | 0,011421 | 0,002079 | 0,011422 | -50,12 |
| 005 - 05 - Supersaw L - 1040 | 0,031919 | 0,003693 | 0,031952 | -43,44 |
| 006 - 06 - Supersaw R - 1162 | 0,028756 | 0,003628 | 0,028850 | -42,99 |
| 007 - 07 - Main Lead - 1284 | 0,041751 | 0,007434 | 0,041873 | -36,78 |
| 008 - 08 - FM Lead - 1442 | 0,023287 | 0,006174 | 0,023287 | -38,55 |
| 009 - 09 - Pluck - 1600 | 0,003556 | 0,000366 | 0,003558 | -66,31 |
| 010 - 10 - Arpeggio - 2088 | 0,029272 | 0,007620 | 0,029312 | -39,56 |
| 011 - 11 - Atmosphere - 2576 | 0,025080 | 0,005725 | 0,025083 | -39,88 |
| 012 - 12 - Riser - 2602 | 0,024051 | 0,001406 | 0,025920 | -41,32 |
| 013 - 13 - Sampler - 2612 | 0,187761 | 0,010660 | 0,187761 | -32,61 |
| 014 - 14 - SoundFont - 2890 | 0,005792 | 0,001822 | 0,005792 | -49,52 |
| Atmosphere Bus | 0,012537 | 0,002651 | 0,012537 | -45,92 |
| Bass Bus | 0,066948 | 0,019470 | 0,066949 | -35,93 |
| Drum Bus | 0,278784 | 0,016168 | 0,281649 | -30,90 |
| FX Bus | 0,022169 | 0,002292 | 0,023153 | -43,64 |
| Synth Bus | 0,078336 | 0,016142 | 0,078390 | -33,27 |

| Modus | Aktive Worker | OUT | Laufzeit s | P50 µs | P95 µs | P99 µs | Max µs | Callback-Budget | Worker-Frist | Verworfene Frames | CPU % eines Kerns | Export s |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| SERIAL | 0 | Takt 65 (out_marker) | 116,872 | 4019 | 5971 | 7453 | 11171 | 2 | 0 | 0 | 98,0 | 62,875 |
| AUTO | 4 | Takt 65 (out_marker) | 116,710 | 3631 | 4860 | 5310 | 12014 | 1 | 0 | 0 | 142,8 | 51,104 |
| MANUAL 2 | 2 | Takt 65 (out_marker) | 116,855 | 3621 | 4989 | 5853 | 8229 | 0 | 0 | 0 | 121,5 | 52,633 |
| MANUAL 4 | 4 | Takt 65 (out_marker) | 116,574 | 2707 | 3271 | 3715 | 9039 | 0 | 0 | 0 | 108,5 | 51,447 |
| MANUAL 8 | 8 | Takt 65 (out_marker) | 116,520 | 2874 | 3743 | 4150 | 9009 | 0 | 1 | 0 | 125,3 | 39,603 |

Unter den **5 vorliegenden vollständigen Master-Exporten** sind die WAVs bytegleich. Der WASAPI-Treiber meldet keinen XRun-Zähler. Callback-Fristen stammen aus OpenDAW. Die Messläufe überschnitten sich teilweise mit den laufenden QA-Regressionen. Die Werte sind technische Stichproben auf Windows QA.

[Rohdaten, Hashes und Transport](../out/qa/dsp-g/benchmark-summary.json) · [Peak, RMS, True Peak und LUFS](../out/qa/dsp-g/wave-metrics.json) · [14 Einzelspur-WAVs](../out/qa/dsp-g/edm-native/serial-stems)
