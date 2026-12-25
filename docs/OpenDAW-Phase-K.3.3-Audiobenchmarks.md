# Audiobenchmarks – Phase K.3.3

## Testbedingungen

Windows QA, Windows 11 x64, Realtek WASAPI Exclusive, 48 kHz, 2.048 Frames, MANUAL 4, vier Worker. Verwendet wurde eine Kopie von `K3.1-08-submix.opendaw` mit 64 Inserts, vier Submix-Bussen und 16 seriellen Inserts je Bus. Die native und isolierte QA-Projektkopie stammen aus demselben gespeicherten Projektzustand. Jeder Einzeltest lag deutlich unter 15 Minuten.

Die vollständige zeilenweise Zusammenfassung steht in [`Benchmarkmatrix-K33.csv`](../out/qa/dsp-k33-deadline-20261223/Benchmarkmatrix-K33.csv). Frühere K.3.2-Messungen bleiben historische Referenzwerte; es wurden keine 30-, 60-, 120- oder 240-Minuten-Wiederholungen angesetzt.

## Kernergebnisse

| Variante | Dauer | Calls | Callback-Misses | Worker-Misses | Stummframes | max. Callback |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| K.3.2 Referenz nativ, 256 Quantum | 15 s | 352 | 0 | 0 | 0 | 33,248 ms |
| K.3.3 nativ, ohne Profiling | 30,007 s | 704 | 0 | 0 | 0 | 34,194 ms |
| K.3.3 nativ, Profiling | 30,000 s | 703 | 0 | 0 | 0 | 35,751 ms |
| K.3.3 nativ, Profiling | 65,006 s | 1.523 | 0 | 1 | 256 | 38,427 ms |
| K.3.3 isoliert, ohne Profiling | 30,009 s | 703 | 0 | 0 | 0 | 7,346 ms |
| K.3.3 isoliert, Profiling | 30,004 s | 704 | 0 | 0 | 0 | 8,629 ms |

Die K.3.2-15-Sekunden-Referenz und die K.3.3-30-Sekunden-Läufe zeigen, weshalb kurze bestandene Läufe keine stabile native Abnahme belegen. Das native Profiling erfasste im 65-Sekunden-Lauf 48.768 Worker-Aufzeichnungen ohne Drops. Isoliert wurden 22.496 Worker-Aufzeichnungen und ebenfalls null Drops im profilierten 30-Sekunden-Lauf.

Die beiden historischen MANUAL-4-Referenz-WAVs für den nativen und isolierten K.3.1-08-Submix liegen separat unter `out/qa/dsp-k33-deadline-20261223/references/wav/`. Die K.3.3-Geräteläufe protokollierten Fristen und DSP-Telemetrie; sie erzeugten keine neue WAV-Ausgabedatei.

## Außerhalb der bestätigten Korrekturmatrix

Die vollständige Kombination aus 480/1.024/2.048 Frames, allen DSP-Modi und allen Graphvarianten wurde nicht wiederholt. Ohne Korrektur wären weitere Kurzvarianten keine Abnahmeprüfung. K.3.2-Werte bleiben in den existierenden Berichten und QA-Ausgaben erhalten. Die abschließenden Tests A–F aus dem Auftrag stehen nach Korrektur weiterhin aus.
