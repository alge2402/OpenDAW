# OpenDAW 1.0.1 – Phase K.3.3 Abnahmebericht

## Ergebnis

**Phase K.3.3 ist nicht abgenommen.** Die native 64er-Submix-Variante reproduzierte nach 65,006 s eine interne Worker-Fristverletzung und genau 256 verworfene Frames. Der Gerätecallback blieb innerhalb seiner 42,667-ms-Frist. Die isolierte Vergleichsvariante bestand 30,004 s. Eine Engine-Korrektur wurde nicht vorgenommen: Die Messung belegt den Ablauf, aber nicht, dass eine Änderung des globalen 10-%-Reserves für Master- und Mischpfade sicher wäre.

## Ausgangsstand und Unversehrtheit

Die acht für K.3.2 relevanten Quelldateien stimmen bytegenau mit den vorherigen SHA-256-Werten überein. `Source-Hash-Before.csv` dokumentiert alle acht Treffer. Während K.3.3 wurden keine Produktquelldateien, VSTi-FX- oder VSTi-Synth-Quellen geändert. Es gab keinen Zugriff auf produktive Projekte; verwendet wurden QA-Kopien.

## Physische Audioergebnisse

Windows QA, Windows Audio Exclusive, Realtek, 48 kHz, 2.048 Frames, MANUAL 4, vier Worker:

| Lauf | Dauer | Callbacks | Callback-Fristfehler | Worker-Fristfehler | verworfene Frames | Max. Callback | Ergebnis |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| Nativ, ohne Profiling | 30,007 s | 704 | 0 | 0 | 0 | 34,194 ms | PASS für diesen Lauf |
| Nativ, Profiling | 30,000 s | 703 | 0 | 0 | 0 | 35,751 ms | PASS für diesen Lauf |
| Nativ, Profiling | 65,006 s | 1.523 | 0 | 1 | 256 | 38,427 ms | **FAIL** |
| Isoliert, ohne Profiling | 30,009 s | 703 | 0 | 0 | 0 | 7,346 ms | PASS für diesen Lauf |
| Isoliert, Profiling | 30,004 s | 704 | 0 | 0 | 0 | 8,629 ms | PASS für diesen Lauf |

Einzelne kurze PASS-Läufe ersetzen die fehlende 15-Minuten-Abnahme nicht. Für native Wiedergabe bleiben die abschließenden Tests A und die davon abhängigen Korrekturprüfungen offen. Die Profilierung erhöhte das Maximum in je einem gepaarten Lauf um 1,557 ms nativ und 1,283 ms isoliert; diese Ein-Paar-Differenzen sind keine statistische Schätzung.

## Regressionen und Systeme

Alle 26 registrierten DSP-Worker- und DSP-Scheduler-CTest-Fälle bestanden in den vorhandenen Windows-Debug- und Windows-Release-Builds. Das bestätigt die vorhandenen Schutz- und Schedulerfälle, nicht die hier reproduzierte physische Last. Es wurden keine neuen Regressionstests hinzugefügt, da die Korrektur nicht umgesetzt wurde.

Die Ubuntu-Hyper-V-VM konnte nicht geprüft werden: Der Zugriff auf die VM-Liste wurde vom Windows-Host mit fehlender Berechtigung verweigert. Für `Ubuntu worker` liegt in dieser Arbeitsumgebung kein erreichbarer, autorisierter Endpunkt vor. Diese Plattformprüfungen sind **BLOCKED**, nicht PASS. Keine physische Linux-Audioabnahme wurde behauptet.

## Abnahmeentscheidung

K.3.3 bleibt offen. Der nächste sichere Schritt ist eine gezielte Messung, die die maximale nachgelagerte Mixer-/Masterzeit des betroffenen Graphen gegen den reservierten Rest quantifiziert, oder eine nachweislich arbeitssenkende Korrektur am DSP-Ausführungspfad. Erst danach sind Debug-/Release-Neubauten, neue gezielte Regressionen und die physischen 15-Minuten-Tests A und B sinnvoll. Phase K.4 wurde nicht begonnen.

## Belege

- Rohmessungen und Profiltraces: `../out/qa/dsp-k33-deadline-20261223/`
- Zusammenfassung der Messläufe: [`../out/qa/dsp-k33-deadline-20261223/Benchmarkmatrix-K33.csv`](../out/qa/dsp-k33-deadline-20261223/Benchmarkmatrix-K33.csv)
- Timeline und Task-Ereignis: [`../out/qa/dsp-k33-deadline-20261223/reports/Callback-Timeline.md`](../out/qa/dsp-k33-deadline-20261223/reports/Callback-Timeline.md)
- Vollständige Paketprüfsummen: [`../out/qa/dsp-k33-deadline-20261223/SHA256SUMS.txt`](../out/qa/dsp-k33-deadline-20261223/SHA256SUMS.txt)
