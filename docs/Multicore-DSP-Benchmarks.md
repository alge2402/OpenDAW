# OpenDAW 1.0.1 – Multicore-DSP-Benchmarks

**Phase F · Windows QA · Windows x64 Debug**

## Phase F – MCP-Abfragen am laufenden DSP

Je 35 Sekunden pro Modus ab derselben Projektposition in bytegleichen Arbeitskopien. Der Monitor war geöffnet. Der Transport und die Einstellungen wurden über lokal bestätigte HTTP-MCP-Aufträge gesteuert. Zwei STDIO-Clients rotierten durch die acht DSP-Lesewerkzeuge und zielten je auf 20 Calls pro Sekunde. Das Gerät lief mit 48 kHz und 480 Frames, also mit 10 ms Callback-Budget. Die CPU-Prozentwerte beziehen sich auf einen logischen Prozessor beziehungsweise das gesamte System.

| Projekt | Modus / Worker | Callback P95 / P99 (ms) | MCP P95 / P99 (ms) | Leseaufrufe / Fehler | Prozess / System-CPU (%) | Working Set / Private Bytes max. (MiB) | Längste GUI-Lücke (ms) | Callback- / Worker-Fristen | Treiber-Dropouts |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| QA project A | SERIAL / 0 | 2,709 / 3,334 | 30,16 / 32,81 | 1148 / 0 | 63,1 / 7,9 | 405,0 / 339,0 | 122,35 | 0 / 0 | nicht gemeldet |
| QA project A | AUTO / 4 | 2,689 / 3,230 | 31,15 / 35,73 | 1150 / 0 | 75,5 / 8,6 | 407,8 / 341,8 | 117,36 | 0 / 0 | nicht gemeldet |
| QA project A | MANUAL / 4 | 2,618 / 3,131 | 31,28 / 36,95 | 1148 / 0 | 75,2 / 8,4 | 408,7 / 342,6 | 117,41 | 0 / 0 | nicht gemeldet |
| QA project B Phase 06 | SERIAL / 0 | 8,918 / 10,129 | 30,23 / 33,98 | 1148 / 0 | 128,0 / 11,9 | 1904,7 / 1769,0 | 116,45 | 47 / 0 | nicht gemeldet |
| QA project B Phase 06 | AUTO / 4 | 4,095 / 4,924 | 32,03 / 38,11 | 1150 / 0 | 162,0 / 13,6 | 1906,7 / 1770,7 | 120,29 | 1 / 0 | nicht gemeldet |
| QA project B Phase 06 | MANUAL / 4 | 4,073 / 5,112 | 33,46 / 41,55 | 1150 / 0 | 157,6 / 13,5 | 1907,8 / 1771,9 | 102,25 | 0 / 0 | nicht gemeldet |

In Phase E und F lief das Audiogerät mit der gleichen Samplerate und Puffergröße. Der Vergleich benutzt AUTO mit vier Workern und offenem Monitor. In Phase E stehen die Mediane der beiden offenen Fenster aus getrennten Prozessen. Die drei Phase-F-Modi liefen je Projekt nacheinander in derselben Projektinstanz unter zusätzlicher kontrollierter MCP-Leselast. Phase E maß die GUI mit einem 30-Hz-Timer, Phase F protokolliert die Lücken im Message-Pump der Prüfanwendung. [Phase-E-Paare](../out/qa/dsp-e/monitor-comparison.json) · [Phase-F-Messskript](../out/qa/dsp-f/reference.py)

| Projekt | Phase E P95 / P99 (ms) | Phase F P95 / P99 (ms) | Prozess-CPU Phase E / F (%) | Beleg |
| --- | ---: | ---: | ---: | --- |
| QA project A | 2,630 / 3,195 | 2,689 / 3,230 | 65,6 / 75,5 | [Phase F](../out/qa/dsp-f/neon-final/metrics.json) |
| QA project B Phase 06 | 3,917 / 4,530 | 4,095 / 4,924 | 153,5 / 162,0 | [Phase F](../out/qa/dsp-f/electric-final-rerun/metrics.json) |

Der Neon-Vorlauf zeigte MCP-P95-Werte bis 292,70 ms und GUI-Lücken bis 605,04 ms. DSP-Leseabfragen rufen die lokale Prozesskettenprüfung seither nicht mehr bei jeder Abfrage auf. Diese Abfragen lesen den vorhandenen Snapshot. Schreibaufrufe durchlaufen den Identitätsnachweis und die Einzelbestätigung. Der Neon-Nachlauf misst MCP-P95 bis 31,28 ms und GUI-Lücken bis 122,35 ms. Der frühere Electric-Exportlauf enthielt einen abgebrochenen Leseaufruf. [Neon-Vorlauf](../out/qa/dsp-f/neon-verified/metrics.json) · [Vorlaufprotokoll](../out/qa/dsp-f/reference-before-read-optimization.log)

### Offline-Export unter MCP-Leselast

Für jede private Projektkopie wurde in allen drei Modi dieselbe Zehn-Takt-Region als 48-kHz-Float32-WAV exportiert. Die beiden Leser blieben während des Exports aktiv. Befristete Antworten wie `graph_unavailable` und `cancelled` sind in den Messdaten enthalten. Für Exportstatus werden nur Leseaufrufe wiederholt. Beim Electric-SERIAL-Export war eine Statusabfrage vorübergehend abgebrochen. Nach erneuter Statusabfrage wurde der Abschluss des laufenden Exports bestätigt. Die WAV-Daten und Laufprotokolle liegen in den jeweiligen Fallverzeichnissen.

| Projekt | Offline-Modus / Worker | Frames | Zeit (s) | Parallele Leseaufrufe / Fehler | MCP P95 / P99 (ms) |
| --- | --- | ---: | ---: | ---: | ---: |
| QA project A | SERIAL / 0 | 900000 | 9,72 | 307 / 16 | 32,46 / 39,21 |
| QA project A | AUTO / 4 | 900000 | 9,18 | 290 / 0 | 33,67 / 41,33 |
| QA project A | MANUAL / 4 | 900000 | 9,37 | 296 / 0 | 32,56 / 44,44 |
| QA project B Phase 06 | SERIAL / 0 | 872727 | 51,76 | 1361 / 2 | 33,50 / 550,48 |
| QA project B Phase 06 | AUTO / 14 | 872727 | 44,83 | 1136 / 0 | 36,96 / 590,08 |
| QA project B Phase 06 | MANUAL / 4 | 872727 | 45,82 | 1168 / 0 | 37,67 / 586,16 |

QA project B hatte in SERIAL bei einem Budget von 10 ms 47 Callback-Überschreitungen. AUTO hatte eine Überschreitung und MANUAL hatte null. In allen gemessenen Live-Fenstern waren die Worker-Fristverletzungen null.

Beide Referenzläufe prüften den zentralen Stopp, einen zurückgestellten Moduswechsel, einen bestätigten Live-Wechsel, den automatischen Stopp am originalen OUT-Marker und das Wiederherstellen der DSP-Einstellungen. [QA project A](../out/qa/dsp-f/neon-final/transition.json) · [QA project B Phase 06](../out/qa/dsp-f/electric-final-rerun/transition.json)

**Phase E · Windows QA · Windows x64 Debug**

## Phase E – Monitor geschlossen und geöffnet

Die Sonde spielte in bytegleichen Projektkopien je zwei 35-Sekunden-Paare ab Songbeginn. Beide Fensterzustände liefen mit sichtbarem OpenDAW-Hauptfenster, 48 kHz, 480 Frames, 10 ms Callback-Budget, AUTO und vier tatsächlich aktiven DSP-Workern. Die Reihenfolge wurde zwischen den Wiederholungen umgekehrt. Der Vergleich benutzt den Geräte-Trace, Prozess- und System-CPU, die maximalen Speicherwerte im Live-Fenster und die längste Lücke eines 30-Hz-GUI-Timers. Die Prozess-CPU ist auf einen logischen Prozessor normiert. [Messskript](../out/qa/dsp-e/measure.py) · [Neon-Wiederholung](../out/qa/dsp-e/measure-recheck.py) · [Build-Zuordnung](../out/qa/dsp-e/provenance.json) · [Paarweise Differenzen](../out/qa/dsp-e/monitor-comparison.json)

| Projekt | Paar / Monitor | Callback P95 / P99 (ms) | Prozess / System-CPU (%) | Working Set / Private Bytes (MiB) | Längste GUI-Lücke (ms) | Callback- / Worker-Fristen | Beleg |
| --- | --- | ---: | ---: | ---: | ---: | ---: | --- |
| QA project A | 2 zu | 2,613 / 3,079 | 60,4 / 6,8 | 397,9 / 333,9 | 39,5 | 0 / 0 | [Messung](../out/qa/dsp-e/delivery-neon-2-closed/metrics.json) |
| QA project A | 2 offen | 2,694 / 3,252 | 64,9 / 7,0 | 398,5 / 334,2 | 44,9 | 0 / 0 | [Messung](../out/qa/dsp-e/delivery-neon-2-open/metrics.json) |
| QA project A | 3 zu | 2,711 / 3,309 | 56,6 / 6,2 | 398,1 / 333,8 | 42,2 | 0 / 0 | [Messung](../out/qa/dsp-e/delivery-neon-3-closed/metrics.json) |
| QA project A | 3 offen | 2,566 / 3,138 | 66,3 / 6,8 | 395,3 / 333,1 | 47,8 | 0 / 0 | [Messung](../out/qa/dsp-e/delivery-neon-3-open/metrics.json) |
| QA project B Phase 06 | 1 zu | 3,886 / 4,617 | 141,6 / 11,0 | 1897,3 / 1764,4 | 52,6 | 0 / 0 | [Messung](../out/qa/dsp-e/delivery-electric-1-closed/metrics.json) |
| QA project B Phase 06 | 1 offen | 3,913 / 4,497 | 152,4 / 11,5 | 1898,5 / 1765,1 | 54,4 | 1 / 0 | [Messung](../out/qa/dsp-e/delivery-electric-1-open/metrics.json) |
| QA project B Phase 06 | 2 zu | 3,857 / 4,512 | 160,1 / 11,8 | 1897,7 / 1765,3 | 51,5 | 0 / 0 | [Messung](../out/qa/dsp-e/delivery-electric-2-closed/metrics.json) |
| QA project B Phase 06 | 2 offen | 3,922 / 4,564 | 154,6 / 11,6 | 1902,9 / 1768,8 | 48,1 | 0 / 0 | [Messung](../out/qa/dsp-e/delivery-electric-2-open/metrics.json) |

Bei QA project A betrug die typische gepaarte Differenz für offen minus geschlossen -0,032 ms bei P95, 0,001 ms bei P99 und 7,05 Prozentpunkte bei der OpenDAW-Prozess-CPU. Die zwei Fenster je Zustand zeigen die Streuung für diese Projektstrecke.

Bei QA project B Phase 06 betrug die typische gepaarte Differenz für offen minus geschlossen 0,046 ms bei P95, -0,034 ms bei P99 und 2,63 Prozentpunkte bei der OpenDAW-Prozess-CPU. Die zwei Fenster je Zustand zeigen die Streuung für diese Projektstrecke.

Beim ersten Neon-Paar lag zwischen den beiden Zuständen das Ende der Windows-Automationssitzung. Dieses Paar bleibt als separater Beleg erhalten. Der Tabellenvergleich verwendet die beiden in der Tabelle protokollierten Neon-Paare aus derselben Desktop-Umgebung. [Neon 1 geschlossen](../out/qa/dsp-e/delivery-neon-1-closed/metrics.json) · [Neon 1 geöffnet](../out/qa/dsp-e/delivery-neon-1-open/metrics.json)

Der WASAPI-Ausgabepfad lieferte in allen Fenstern keinen Treiber-XRun-Zähler. Die Gerätefristwerte stammen aus dem markierten Live-Fenster. Der Monitor zeigt die kumulierten Zähler des laufenden Geräts und des aktiven Pools. Die bekannten Massive-State-Lock-Konflikte und Kontakt-State-Warnungen bleiben in der Plugin-Kompatibilitätsdokumentation erfasst. [Plugin-Kompatibilität](Multicore-DSP-Kompatibilitaet.md)

**Phase D · Windows QA · Windows x64 Debug**

## Phase D – Regulärer Gerätestart und Export

Die Windows-Sonde lädt eine bytegleiche Projektkopie und ein eigenes OpenDAW-Profil. Der JUCE-Gerätedienst liest die Phase-D-Einstellung aus `dsp.json`. Der Gerätestart, der Play-/Stop-Pfad und die Exporte laufen über dieselben Einstiegspunkte wie die Anwendung. Die markierten Callback-Fenster werden bei 48 kHz und 480 Frames ausgewertet. Vor jedem Lauf prüft die Sonde drei aufeinanderfolgende System-CPU-Stichproben unter 15 %. Der Export schreibt Float32-Stereo in das jeweilige QA-Verzeichnis. [Sondenaufbau](../out/qa/dsp-d/PhaseAProbe.h) · [Erste Messreihe](../out/qa/dsp-d/measure.py) · [Nachmessungen](../out/qa/dsp-d/live-switch.py) · [Build-Zuordnung](../out/qa/dsp-d/provenance.json)

### Vollständige Läufe

| Projekt | Modus | Live-Worker | Geräte-P99 | Über 10 ms | System-CPU live | Offline-Worker | Export | Beleg |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| QA project A | SERIAL | 0 | 3,260 ms | 0 | 5,41 % | 0 | 41,9 s | [Messung](../out/qa/dsp-d/neon-serial/metrics.json) |
| QA project A | AUTO | 4 | 3,163 ms | 0 | 5,90 % | 4 | 41,9 s | [Messung](../out/qa/dsp-d/neon-auto/metrics.json) · [Offline-Nachmessung](../out/qa/dsp-d/neon-auto-tuned-offline/metrics.json) |
| QA project A | MANUAL | 4 | 3,202 ms | 0 | 5,73 % | 4 | 41,9 s | [Messung](../out/qa/dsp-d/neon-manual/metrics.json) |
| QA project B, Phase 06 | SERIAL | 0 | 10,295 ms | 407 | 8,80 % | 0 | 203,9 s | [Messung](../out/qa/dsp-d/electric-serial/metrics.json) |
| QA project B, Phase 06 | AUTO | 4 | 5,165 ms | 1 | 10,05 % | 14 | 94,3 s | [Messung](../out/qa/dsp-d/electric-auto-final/metrics.json) |
| QA project B, Phase 06 | MANUAL | 4 | 5,091 ms | 0 | 12,49 % | 4 | 102,1 s | [Messung](../out/qa/dsp-d/electric-manual/metrics.json) |

Die sechs vollständigen Echtzeitläufe endeten am OUT-Marker. QA project A erreichte Tick 368.640, QA project B Tick 491.520. Der finale Electric-AUTO-Lauf hatte 23.273 Blöcke und keine Worker-Fristverletzung. Im Geräte-Rohtrace liegt ein Block mit 11,055 ms über dem nominellen Budget. Der Gerätezähler meldete im Live-Endstatus null. [Electric AUTO](../out/qa/dsp-d/electric-auto-final/metrics.json) · [Rohtrace](../out/qa/dsp-d/electric-auto-final/callback.csv)

Die erste Electric-AUTO-Messung hatte eine Worker-Fristverletzung und stoppte bei Tick 36.678,4. Dieser Teilabschnitt dient der Fehlersuche. Für den Endstand kam die kontrollierte Fortsetzung nach einem einzelnen verspäteten Block hinzu. Der gezielte Engine-Test prüft sowohl die Fortsetzung nach Freigabe als auch den Stopp bei einem weiter belegten Worker. [Erster AUTO-Lauf](../out/qa/dsp-d/electric-auto/metrics.json) · [Regression](../out/qa/dsp-d/tests-final.xml) · [Threading](Multicore-DSP-Threading.md#phase-d--poolwechsel-und-fehlerzustände)

Der erste AUTO-Export von QA project A benötigte mit 14 Workern 46,0 s. Die Offline-AUTO-Wahl wurde daraufhin für interne Instrumente begrenzt. Die isolierte Offline-Nachmessung mit vier Workern benötigte 41,9 s. Ihr WAV ist bytegleich mit der direkt aus dem gespeicherten Zustand gerenderten seriellen Phase-C-Referenz. Die drei Exporte der ersten Phase-D-Messreihe verwendeten den beim Exportstart vom aktiven Host erfassten Zustand und sind untereinander bytegleich. QA project B nutzte bei der erneuten AUTO-Messung live vier und beim Export 14 Worker. [Erste Neon-Messung](../out/qa/dsp-d/neon-auto/metrics.json) · [Neon-Nachmessung](../out/qa/dsp-d/neon-auto-tuned-offline/metrics.json) · [Electric AUTO](../out/qa/dsp-d/electric-auto-final/metrics.json)

Die vollständigen Neon-Exporte enthalten jeweils 8.640.000 Stereoframes bei 48 kHz. Die vollständigen Electric-Exporte enthalten 11.170.909 Stereoframes bei 48 kHz und null NaN/Inf. Die RMS-Differenz im PCM-Vergleich von QA project B beträgt 0,01389 zwischen SERIAL und MANUAL sowie 0,02020 zwischen SERIAL und dem finalen AUTO-Export. Phase C hat bereits schwankende Plugin-Ausgaben in seriellen Wiederholungen dokumentiert. Kontakt meldete erneut Warnungen beim State-Restore. Massive meldete State-Lock- und State-Capture-Ereignisse. [PCM-Vergleich](../out/qa/dsp-d/reference-pcm.json) · [Electric Plugin-Protokoll](../out/qa/dsp-d/electric-auto-final/probe.log)

QA project A hat 15 Spuren und vier native Plugin-Slots. QA project B hat 20 Spuren und 14 native Plugin-Slots. QA project A hatte bereits seriell keine Gerätebudgetüberschreitungen. Die P99-Verbesserung bleibt dort im Zehntelmillisekundenbereich. QA project B profitiert auf dem Testgerät deutlich stärker. [Neon SERIAL](../out/qa/dsp-d/neon-serial/probe.log) · [Electric AUTO](../out/qa/dsp-d/electric-auto-final/metrics.json)

### Live-Wechsel auf Windows QA

QA project A lief über 3.001 Gerätecallbacks durch die Folge MANUAL (2), SERIAL, AUTO (4) und MANUAL (4). Das Geräte-Diagnoseprotokoll bestätigt jede Übernahme im laufenden Transport. Das Messfenster endete nach rund 30 s bei Tick 61.460,48. [Wechsel und Diagnosedaten](../out/qa/dsp-d/neon-live-switch/switches.json) · [Messfenster](../out/qa/dsp-d/neon-live-switch/metrics.json)

### Wiederholungen und manuelle Worker-Zahl

Die Tabelle vergleicht jeweils die ersten 25 Sekunden ab Songstart. Die Spalte für den vollständigen Lauf verwendet denselben Ausschnitt. Alle 14 unabhängigen Kurzläufe bestanden die Lastprüfung vor dem Start und enthielten je 2.500 ausgewertete Geräteblöcke. Der Worker-Pool meldete in diesen Fenstern keine Fristverletzung. [Messwerte und Systemlast](../out/qa/dsp-d/results.json)

| Projekt | Einstellung | Live-Worker | P99 Voll-Lauf, erste 25 s (ms) | P99 Kurzlauf 1 (ms) | P99 Kurzlauf 2 (ms) |
| --- | --- | ---: | ---: | ---: | ---: |
| QA project A | SERIAL | 0 | [3,051](../out/qa/dsp-d/neon-serial/metrics.json) | [3,229](../out/qa/dsp-d/neon-final-short1-serial0/metrics.json) | – |
| QA project A | AUTO | 4 | [2,999](../out/qa/dsp-d/neon-auto/metrics.json) | [3,230](../out/qa/dsp-d/neon-final-short1-auto0/metrics.json) | – |
| QA project A | MANUAL | 2 | – | [3,311](../out/qa/dsp-d/neon-final-short1-manual2/metrics.json) | [3,303](../out/qa/dsp-d/neon-final-short2-manual2/metrics.json) |
| QA project A | MANUAL | 4 | [3,064](../out/qa/dsp-d/neon-manual/metrics.json) | [3,441](../out/qa/dsp-d/neon-final-short1-manual4/metrics.json) | – |
| QA project A | MANUAL | 8 | – | [3,381](../out/qa/dsp-d/neon-final-short1-manual8/metrics.json) | [3,229](../out/qa/dsp-d/neon-final-short2-manual8/metrics.json) |
| QA project B | SERIAL | 0 | [8,703](../out/qa/dsp-d/electric-serial/metrics.json) | [8,786](../out/qa/dsp-d/electric-final-short1-serial0/metrics.json) | – |
| QA project B | AUTO | 4 | [4,803](../out/qa/dsp-d/electric-auto-final/metrics.json) | [4,556](../out/qa/dsp-d/electric-final-short1-auto0/metrics.json) | – |
| QA project B | MANUAL | 2 | – | [5,621](../out/qa/dsp-d/electric-final-short1-manual2/metrics.json) | [5,480](../out/qa/dsp-d/electric-final-short2-manual2/metrics.json) |
| QA project B | MANUAL | 4 | [4,432](../out/qa/dsp-d/electric-manual/metrics.json) | [4,655](../out/qa/dsp-d/electric-final-short1-manual4/metrics.json) | – |
| QA project B | MANUAL | 8 | – | [4,451](../out/qa/dsp-d/electric-final-short1-manual8/metrics.json) | [4,539](../out/qa/dsp-d/electric-final-short2-manual8/metrics.json) |

In QA project A lagen die Kurzläufe mit zwei oder acht Workern nahe am seriellen Messfenster. In QA project B lag P99 mit zwei Workern zweimal über 5,4 ms. Mit acht Workern lag sie zwischen 4,451 und 4,539 ms. Beide Läufe mit acht Workern enthielten je einen Geräteblock über 10 ms. AUTO verwendete vier Worker. Das AUTO-Kurzfenster lag bei 4,556 ms ohne Überschreitung. [Messwerte](../out/qa/dsp-d/results.json)


## C0 – QA project B vor der Worker-Aktivierung

Alle vier neuen Echtzeitläufe spielten die identische Phase-06-Projektkopie über Windows Audio mit 48 kHz und 480 Frames ab. Sie erreichten jeweils nach 23.273 Gerätecallbacks den OUT-Marker bei Tick 491.520. Die CPU-Anteile beziehen sich auf alle 22 logischen Prozessoren. Die übrige Last ist die Systemlast abzüglich des Messprozesses. [C0-Auswertung](../out/qa/dsp-c/c0-summary.json)

| Seriellauf | P50 | P95 | P99 | Max. | Über 10 ms | System-CPU | Übrige CPU-Last |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Phase A, Wiederholung | 7,934 ms | 10,081 ms | 11,141 ms | 18,026 ms | 1.265 | 13,87 % | 9,28 % |
| Phase B, Lauf 1 | 7,639 ms | 9,755 ms | 10,761 ms | 18,251 ms | 801 | 12,23 % | 7,67 % |
| Phase B, Lauf 2 | 7,941 ms | 10,122 ms | 11,182 ms | 19,470 ms | 1.399 | 14,25 % | 9,59 % |
| Phase B, Lauf 3 | 7,681 ms | 9,841 ms | 10,868 ms | 19,323 ms | 922 | 12,22 % | 7,67 % |

Die Wiederholungen liegen nahe der historischen Phase-A-Referenz von P99 10,902 ms. Der frühere B-Ausreißer von 24,056 ms fiel mit 50,79 % Systemlast und einem aktiven Hintergrundprozess zusammen. Die neue Messserie reproduziert ihn bei 12–14 % Last nicht. Das 10-ms-Budget wird in QA project B weiterhin überschritten. Der Trace zählt den markierten Messbereich. Der direkt ausgelesene Callback-Zähler liegt bei den Wiederholungen jeweils um einen Callback darunter.

Windows meldete in allen vier Wiederholungen CPU-Klassen mit 1.000, 1.800 und 2.300 MHz. Der PDH-Totalzähler meldete bei B2 und B3 im Mittel 2.000 MHz sowie 173,46 % und 173,71 % `Processor Performance` gegenüber dem OS-Referenztakt. Die Prozentmessung setzt erst während der Messserie ein. Der ausgewiesene MHz-Wert ist der gemeldete OS-Wert und bildet einzelne Turbo-Spitzen nur begrenzt ab. [PDH-Rohdaten](../out/qa/dsp-c/cpu-pdh.ndjson)

Die vier Float32-WAVs enthalten je Kanal 11.170.909 Frames. Der ursprüngliche Vergleich A/B hatte eine RMS-Differenz von 0,01880 und eine Korrelation von 0,98894. Beim Vergleich zweier Exporte desselben Builds beträgt die RMS-Differenz bei A 0,01911 und bei B 0,02070. Das zeigt, dass die Electric-Projektmischung schon im jeweiligen seriellen Build zwischen Exporten variiert. Der wechselnde PCM-Anteil kann anhand der Summendateien keinem bestimmten Plugin zugeordnet werden. Die Kontakt-State-Warnungen treten in beiden Builds auf. Der bisherige Massive-Zähler konnte Host-State-Sperre, Sample-Rate-Prüfung und JUCE-Prozesssperre zusammenfassen. Die erweiterte Sonde liest getrennte Zähler und erfasst bei MIDI auch ausgegebene sowie nicht zugeordnete Controller-Ereignisse. [PCM-Vergleiche](../out/qa/dsp-c/c0-summary.json) · [Host-Zähler](../src/plugins/Vst3Host.cpp)

In einer 30-Sekunden-Detailmessung vor dem Worker-Test meldete der Host bei Massive 64 einen State-Lock-Konflikt und bei Massive 65 insgesamt 32 Konflikte während der State-Erfassung. Die Sample-Rate- und JUCE-Lock-Zähler blieben für beide auf null. Die jeweils 128 zusätzlichen MIDI-Einträge fielen in die Kategorie der nicht zugeordneten Controller. Damit sind die in dieser Detailmessung beobachteten Verarbeitungsausfälle der State-Sperre zugeordnet. Die Warnungen des Kontakt-Presets und die Exportvarianz bleiben getrennte Befunde. Die Sonde zählte 5.757 gespeicherte MIDI-Noten. [Serielle Detailmessung](../out/qa/dsp-c/c0-electric-reasons/probe.log)

## C7 – Messung am Audiogerät

Die Testsonde benutzte Windows Audio und den Realtek-Ausgang bei 48 kHz und 480 Frames. Bei QA project A bearbeiteten die Worker SoundFont-Instrumente. In QA project B bearbeiteten sie die zulässigen VST3-Instrumente. Die Tabellenzeilen beziehen sich auf die im jeweiligen Messordner gespeicherten Gerätecallbacks. [Messsonde](../out/qa/dsp-c/PhaseAProbe.h) · [Provenienz der vollständigen Live-Läufe](../out/qa/dsp-c/initial-live-provenance.json)

| Projekt und Modus | P50 | P95 | P99 | Max. | Über 10 ms | Worker-Deadlines | System-CPU | OUT |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| QA project A, SERIAL | 1,912 ms | 2,769 ms | 3,257 ms | 9,438 ms | 0 | – | 5,01 % | Tick 368.640 |
| QA project A, 4 Worker | 2,020 ms | 2,643 ms | 3,161 ms | 8,041 ms | 0 | 0 | 7,83 % | Tick 368.640 |
| QA project B, SERIAL | 7,404 ms | 9,401 ms | 10,379 ms | 14,555 ms | 424 | – | 8,90 % | Tick 491.520 |
| QA project B, 4 Worker | 2,978 ms | 4,085 ms | 4,932 ms | 10,393 ms | 1 | 0 | 10,29 % | Tick 491.520 |

QA project A stoppte in beiden Modi nach 180 Sekunden. Der Worker-Pool verarbeitete 146.644 Quanten mit bis zu vier zeitlich überlappenden Tasks. Der serielle Export über die normale Projektzustandserfassung hat dieselbe SHA-256 wie in Phase A und B. Gegenüber diesem Export beträgt die RMS-Abweichung der ersten direkten Testdatei etwa 0,00000608 und die größte Delta-Amplitude 0,000481. Beim gepaarten Test sind der direkte serielle und parallele Export bytegleich. Beide verwenden denselben gespeicherten Projektzustand, enthalten 8.640.000 Frames und haben SHA-256 `b3573ffc26b2f4af64449a4f3961a637c886fa900c769a62474c55372d85a5a8`. Der abweichende Hash zur Exportreferenz der Projektzustandserfassung tritt damit bereits im direkten seriellen Export auf. [SERIAL am Gerät](../out/qa/dsp-c/neon-serial/metrics.json) · [Vier Worker am Gerät](../out/qa/dsp-c/neon-soundfont-w4/metrics.json) · [Direkt SERIAL](../out/qa/dsp-c/neon-dsp0-offline/metrics.json) · [Direkt parallel](../out/qa/dsp-c/neon-soundfont-w4-offline/metrics.json)

QA project B bestätigte in beiden Läufen 5.757 gespeicherte MIDI-Noten. Die übrige Systemlast lag jeweils bei rund 4,4 %. Vier Worker verarbeiteten 189.410 Quanten vollständig. Der Prozess verbrauchte im Mittel 129,6 % einer logischen CPU gegenüber 98,7 % bei SERIAL. Die Geräteaufzeichnung enthält einen Block über Budget. Der Worker-Pool meldete null verfehlte Deadlines, null verworfene Quellframes und null wegen ausstehender Worker stummgeschaltete Frames. [SERIAL](../out/qa/dsp-c/electric-serial/metrics.json) · [Vier Worker](../out/qa/dsp-c/electric-vst3-w4/metrics.json)

Der erste parallele Electric-Export brach an der Offline-Testdeadline ab. Die WAV-Datei wurde verworfen. Mit getrenntem Offline-Wartepfad wurden alle 11.170.909 Frames geschrieben. Der serielle Export über den Standardpfad dauerte 201,38 s. Der direkte Testexport mit vier Workern dauerte 106,74 s. Die Phase-C-Electric-WAVs haben RMS-Differenz 0,01609, Spitzen-Delta 0,19184 und Korrelation 0,99188. Bei QA project A dauerten die zwei direkten Exporte mit gleichem Projektzustand jeweils rund 41,3 s. [Electric-Wiederholung](../out/qa/dsp-c/electric-vst3-w4-offline/metrics.json) · [PCM-Auswertung](../out/qa/dsp-c/reference-pcm.json) · [Finale Build-Provenienz](../out/qa/dsp-c/provenance.json)

## C6 – Worker-Anzahl und synthetische Last

Die synthetische Matrix enthält 84 Läufe mit je 160 Renderaufrufen zu 480 Frames bei 48 kHz. Die fünf Graphen haben 8, 16, 32, 64 oder 128 Audioquellen und zwei verschachtelte Busse. Für jede Kombination wurden drei Läufe mit rotierender Konfigurationsreihenfolge ausgeführt. Die Renderaufrufe laufen auf dem getrennten Offline-Consumer. Das 10-ms-Budget dient hier dem Vergleich mit der Geräteblockdauer. [Einzelläufe](../out/qa/dsp-c/synthetic-matrix.json) · [Aggregierte Daten](../out/qa/dsp-c/synthetic-summary.json)

| Audioquellen | SERIAL P99 | 1 Worker | 2 Worker | 4 Worker | 8 Worker | 16 Worker |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 8 | 0,504 ms | 0,575 ms | 0,788 ms | 0,753 ms | 0,618 ms | – |
| 16 | 0,893 ms | 1,124 ms | 0,741 ms | 0,740 ms | 0,775 ms | – |
| 32 | 1,587 ms | 1,463 ms | 1,599 ms | 1,245 ms | 1,211 ms | 1,500 ms |
| 64 | 2,175 ms | 2,732 ms | 2,076 ms | 2,122 ms | 2,373 ms | 2,460 ms |
| 128 | 3,881 ms | 4,876 ms | 4,476 ms | 3,567 ms | 3,692 ms | 3,989 ms |

Die Tabelle verwendet den Median der drei P99-Werte. Alle 13.440 Blöcke lagen unter 10 ms. Keine Pool-Deadline wurde verfehlt und der PCM-Prüfwert entsprach in jeder Wiederholung dem seriellen Wert. Bei 128 Quellen wurden bis zu 15 überlappende Aufträge beobachtet. Die vollständige Tabelle enthält P50, P95 und Maximalwerte sowie Offline-Faktoren. Die Rohdaten enthalten System-CPU, Arbeitsmenge und Wartezeit pro Worker, Zeit für Übergabe und Synchronisation sowie den maximalen Working Set. Für die kurzen, residenten Audiotasks senken mehrere Worker in einzelnen Laststufen P99. Die Offline-Durchsatzmediane liegen bei diesen Graphen mit SERIAL höher. [Vollständige Tabelle](../out/qa/dsp-c/synthetic-table.md)

Zusätzliche 20-Sekunden-Geräteläufe auf der Neon-Kopie ergänzen die vollständigen 0-/4-Worker-Läufe. Der Stopp bei rund 20 s ist das Ende des Messfensters. Die volle OUT-Prüfung steht im Abschnitt C7.

| Worker | P50 | P95 | P99 | Max. | Budgetüberschreitungen | Max. überlappende Tasks |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 1,999 ms | 2,957 ms | 3,406 ms | 4,081 ms | 0 | 1 |
| 2 | 1,910 ms | 2,699 ms | 3,169 ms | 7,576 ms | 0 | 2 |
| 8 | 1,903 ms | 2,743 ms | 3,223 ms | 4,502 ms | 0 | 8 |

[Ein Worker](../out/qa/dsp-c/neon-short-w1/metrics.json) · [Zwei Worker](../out/qa/dsp-c/neon-short-w2/metrics.json) · [Acht Worker](../out/qa/dsp-c/neon-short-w8/metrics.json)

Die Geräteaufzeichnung erfasst Budgetüberschreitungen, Callback-Abstände und Blöcke ohne Ausgangspegel. Das sind Indikatoren für Aussetzer. Die Worker-Zähler erfassen separat verworfene Quellframes und Stummschaltungen wegen ausstehender Leases. Der nicht deterministische PCM-Vergleich verwendet identische Samplezahl und Abtastrate, prüft endliche Werte und vergleicht RMS, Spitzenwert, Korrelation und Zeitfenster. Vergleiche innerhalb desselben Builds geben den Referenzbereich für Differenzen zwischen Builds vor.

## Phase B – Serielle Wiederholungsmessung auf Windows QA am 18.12.2026

Windows x64 Debug, OpenDAW 1.0.1. Der Anwendungsbuild hat SHA-256 `486e05b875e1d00f08ed47a977a755fe9c49996c0d32b19f935c95ac75623bf1`. Die private Mess-EXE wurde wie in Phase A aus dem tatsächlichen Linkplan mit unverändertem Sondenquelltext gelinkt. Sie verwendet die neuen Engine-Objekte und wird mit den dazugehörigen Debug-Hilfsprogrammen gestartet. Die Projektkopien sind inhaltlich unverändert. Gerät, Samplerate, gemeldete Blockgröße, Messfenster, Speicher- und CPU-Verfahren entsprechen Phase A. Der Plan wird erstellt und publiziert, während DSP weiterhin seriell arbeitet. [Build-Provenienz](../out/qa/dsp-b/provenance.json) · [Debug-Build](../out/qa/dsp-b/debug-build.log) · [Quellhashes](../out/qa/dsp-b/source-sha256.txt) · [Messsonde](../out/qa/dsp-b/PhaseAProbe.h)

### Geräte- und Offline-Messung

| Messung bei 48 kHz / 480 Frames | Neon A | Neon B | Electric A | Electric B, erster Lauf | Electric B, Wiederholung |
| --- | ---: | ---: | ---: | ---: | ---: |
| Gerätecallbacks | 18.000 | 18.000 | 23.273 | 21.721 | 23.273 |
| Callback-Zeit Ø | 2,065 ms | 2,078 ms | 7,816 ms | 12,020 ms | 7,607 ms |
| Callback-Zeit P95 | 2,818 ms | 2,684 ms | 9,925 ms | 20,775 ms | 9,729 ms |
| Callback-Zeit P99 | 3,297 ms | 3,167 ms | 10,902 ms | 24,056 ms | 10,738 ms |
| Callback-Zeit max. | 7,425 ms | 5,614 ms | 16,372 ms | 38,227 ms | 14,630 ms |
| Budgetüberschreitungen im Rohtrace | 0 | 0 | 1.038 | 11.062 | 767 |
| Callback-Abstände über 15 ms | 0 | 0 | 4 | 6.941 | 0 |
| System-CPU im Live-Fenster | 6,29 % | 5,23 % | 11,32 % | 50,79 % | 11,20 % |
| CPU des Hauptprozesses in logischen Kernen | 0,245 | 0,242 | 0,974 | 1,251 | 1,000 |
| Max. gemessenes Working Set live | 305,3 MiB | 303,7 MiB | 1.807,2 MiB | 1.804,1 MiB | 1.810,5 MiB |
| Max. gemessene Private Bytes live | 259,5 MiB | 257,8 MiB | 1.695,0 MiB | 1.693,0 MiB | 1.698,9 MiB |
| OUT-Tick | 368.640 | 368.640 | 491.520 | Zeitlimit bei 458.726,4 | 491.520 |

- **QA project A.** 180,000 s Songzeit, regulärer OUT-Stopp, keine aktiven Stimmen und Nullpegel im Nachfenster. Null Streaming-Unterläufe, keine stummen Blocks im Live-Fenster. Der neue Stereo-WAV hat 8.640.000 Frames. SHA-256 `ba0535a17ae1bc95c75d10bc8b65d4681a4f7a4a18316cec6d9b17bf22938dfe`. Der PCM-Abgleich mit Phase A fand null Abweichungen in 17.280.000 Kanal-Samples, und die Datei ist bytegleich. [Messwerte](../out/qa/dsp-b/neon/metrics.json) · [Lauflog](../out/qa/dsp-b/neon/probe.log) · [WAV](../out/qa/dsp-b/neon/reference.wav) · [PCM-Abgleich](../out/qa/dsp-b/neon/phase-a-pcm-compare.json)
- **QA project B, erster Lauf.** Nach 285 s Wandzeit fehlte der automatische Stopp, und die Sonde stoppte kontrolliert bei Tick 458.726,4. Der gesamte Rohtrace meldete 11.062 Überschreitungen. Die systemweite CPU lag im untersuchten Fenster bei 50,79 % gegenüber 11,32 % in Phase A. Eine parallele Hintergrundsuche war aktiv. Die Beobachtung ordnet einzelnen Überschreitungen keine Ursache zu. Der Export anschließend war vollständig. [Lauflog](../out/qa/dsp-b/electric/probe.log) · [Messwerte](../out/qa/dsp-b/electric/metrics.json) · [Hostlast-Stichprobe](../out/qa/dsp-b/electric/host-load-observation.json)
- **QA project B, Wiederholung.** Gleiche Projektkopie mit 5.757 MIDI-Noten, gleicher Geräte- und Buildstand, Live-Messung mit 450-s-QA-Zeitlimit und ohne erneuten Offline-Job. Die neue Messung startete nach drei Stichproben unter 9 % systemweiter CPU. Der gesamte Live-Lauf lag bei 11,20 % System-CPU. Er stoppte automatisch nach 232,727 s Songzeit bei Tick 491.520, mit null aktiven Stimmen und Masterpegel 0 im Nachfenster. Es blieben 767 beobachtete Überschreitungen gegenüber 1.038 in Phase A. Ein Massive-Slot meldete 32 übersprungene Verarbeitungen während des Laufs. [Lastfenster vor Start](../out/qa/dsp-b-recheck/system-load-gate.json) · [Wiederholungslog](../out/qa/dsp-b-recheck/electric/probe.log) · [Wiederholungsmesswerte](../out/qa/dsp-b-recheck/electric/metrics.json)
- **QA project B, Offline.** 11.170.909 Float32-Stereoframes bei 48 kHz, null NaN/Inf, Peak 0,831654 FS und RMS 0,126458 FS. Die Ausgabe weicht numerisch vom Phase-A-WAV ab. Maximaler Sampleunterschied 0,198216 FS, RMS-Differenz 0,018798 FS. Für diesen VST3-Graphen ist keine Ursache oder Toleranz aus mehreren wiederholten seriellen Referenzexporten abgeleitet. Kontakt meldete erneut Warnungen beim State-Restore und Abbau. [WAV](../out/qa/dsp-b/electric/reference.wav) · [PCM-Differenz](../out/qa/dsp-b/electric/phase-a-pcm-compare.json) · [Exportprotokoll](../out/qa/dsp-b/electric/probe.log)

Die Tabelle verwendet Callback-Beginn und -Dauer aus dem Geräte-Trace. Die separaten Engine-Deltas für die beiden Electric-Läufe betragen 11.061 bzw. 766. Beim Trace und beim Engine-Zähler werden die Fensterränder zu verschiedenen Zeitpunkten beobachtet. Hörbare Aussetzer am physischen Ausgang wurden nicht gezählt. Einzelmessungen des seriellen Pfads liefern keinen Multicore-Geschwindigkeitsgewinn.

## Phase A – Referenzmessungen

## Referenzstand und Messaufbau

| Feld | Wert |
| --- | --- |
| Rechner | Windows QA, Intel Core Ultra 9 185H, 16 physische Kerne, 22 logische Prozessoren, Windows 11 Pro x64, Build 26300. |
| Quellstand | Arbeitskopie `OpenDAW-1.0.1-Quellcode-512f25c` ohne Git-Metadaten. Zugehöriger Git-Checkout auf `D:`, `release/1.0.1`, `512f25cb7aee5e6776b9f847a136a215113764eb`, mit lokaler Änderung an `src/plugins/ScannerMain.cpp`. Der frühere Dateivergleich weist zusätzliche Unterschiede in der C:-Arbeitskopie aus. [Quellstand](OpenDAW-1.0.1-Aktueller-Entwicklungsstand.md#1-quellcode-git-und-builds) |
| App-Referenz | Windows x64 Debug, 12.12.2026, 20:22:44 Uhr, Programmversion 1.0.1. SHA-256 `cdb3554832347e1a151386532adc8cdaa7c36f95d2d01d7f5269f9d3c575de2a`. Ninja/MSVC mit vorhandenen Debug-DSP-Optimierungen. [Originaler Build-Log](../out/qa/out-stop-20261212/build-final.log) |
| Messprogramm | Private `OpenDAW-PhaseA.exe` aus dem vorhandenen Debug-Linkplan. 166 Link-Objekte, die Engine-/Instrumentenbibliotheken und die anwendungsseitigen DSP-Objekte wurden wiederverwendet. Der ersetzte Test-Übersetzungsschritt stellt den Aufruf der Messsonde bereit. Keine DSP-Quelländerung. Die Sonde verwendet den vorhandenen QA-Trace nach der zeitlich abgegrenzten `renderOutputs`-Messung, zusätzlich den normalen WAV-Export. [Provenienz und Hashes](../out/qa/dsp-a-20261218/provenance.json) · [Sondenquelltext](../out/qa/dsp-a-20261218/PhaseAProbe.h) · [Build-/Run-Skript](../out/qa/dsp-a-20261218/benchmark.py) · [Build-Log](../out/qa/dsp-a-20261218/build.log) |
| Audiogerät | Windows Audio/WASAPI, Lautsprecher Realtek(R) Audio, 48.000 Hz, tatsächlich 480 Frames, Stereo. Blockbudget 10,000 ms. Der Treiber meldete 480 Samples Ausgabelatenz. Hardware-Roundtrip und analoger Pegel wurden nicht gemessen. |
| Ausgabe und Isolation | Eigene Profile und QA-Ordner pro Lauf, unveränderte Projektkopien, Live- und Offline-Messung nacheinander. Referenz-WAV als Float32-Stereo mit 48 kHz. Die Referenzsonde läuft ohne den regulären sichtbaren Mixer. UI-, MCP- und Lebenszyklusregressionen werden getrennt mit den vorhandenen Debug-Testprogrammen ausgeführt. |

### Projektwahl

- **QA project A.** 128 BPM, 96 Takte, 15 Spuren inklusive Submix, 238 MIDI-Clips und 4.495 Noten. Vier VST3-Inserts und neun SoundFont-Banken. Die gespeicherte Region hat kein explizites OUT. Der Sollstopp ist Takt 97 bei Tick 368.640 bzw. 180,000 s. Original/Kopie SHA-256 `f89a9e2607ee339f8d758804d24e64f4649bb00eeee36526651054286a4a7d73`. [Kopier- und Exit-Nachweis](../out/qa/dsp-a-20261218/neon/run.json)
- **QA project B.** Die Datei `QA project B/QA project B.opendaw` hat 20 Spuren und 14 Plugin-Slots, und keine MIDI-Noten. Zwei weitere gleichnamige Produktionsordner enthalten Setup-Sicherungen ohne Spuren. Als musikalische Referenz gewählt wurde der vorhandene `Phase 06 – Melodies – Zwischenstand Piano BLOCKED` mit 5.757 Noten, 20 Spuren, 132 BPM und 14 Instrument-Slots. OUT liegt bei Tick 491.520, entsprechend 232,727… s bei konstantem Tempo. Es handelt sich um den benannten Zwischenstand mit bekannter Piano-Baustelle. Original/Kopie SHA-256 `aa0a11da1ea6abdac371d9542843c0eaeb04c4cd74d4e12fff2a3560bc48e332`. [Projektbericht](../../../OpenDAW-Projekte/Electric%20Skyline/Electric%20Skyline%20-%20Phase%2006%20-%20Melodies.md) · [Kopier- und Exit-Nachweis](../out/qa/dsp-a-20261218/electric/run.json)

### Auswertung

Die Live-Zeitstatistik verwendet jeden Gerätecallback zwischen den Play-/Stop-Markierungen. P95 und P99 sind beobachtete Werte nach Nearest Rank. Deadline-Miss bedeutet Renderzeit oberhalb des gerätebezogenen Blockbudgets. Callback-Abstände über 15 ms sind bei 480 Frames ein Diagnoseindikator für verspätete Lieferung. Stille Ausgaben können projektbedingt entstehen. Physische Dropouts am Ausgang und hörbare Knackser erfordern eine eigene Wiedergabeaufnahme bzw. Hörabnahme. Streaming-Unterläufe, fehlende MIDI-Events im Host und fehlende Plugin-Ready-Slots werden separat gezählt.

Prozess-CPU und Speicher wurden alle 0,5 s über Windows-Prozess- und Systemschnittstellen erfasst. CPU-Prozent des Messprozesses sind auf einen logischen Prozessor bezogen. System-CPU enthält alle Prozesse. Die Live-CPU verwendet die erste und letzte tatsächlich innerhalb des Callback-Fensters erfasste Prozessstichprobe. Working Set residenter Speicherseiten und Private Bytes sind unterschiedliche Maße. Native Effekte und Instrumente im Messprozess sind enthalten. Eigenständige Helper und Herstellerdienste sind außerhalb dieser Prozesswerte. [Auswertungsskript](../out/qa/dsp-a-20261218/summarize.py)

## Live-Ergebnisse

| Messgröße bei 48 kHz / 480 Frames | QA project A | QA project B, Phase 06 |
| --- | ---: | ---: |
| Erfasste Callbacks | 18.000 | 23.273 |
| Callback-Zeit Ø | 2,065 ms | 7,816 ms |
| Callback-Zeit P95 / P99 | 2,818 / 3,297 ms | 9,925 / 10,902 ms |
| Callback-Zeit Maximum | 7,425 ms | 16,372 ms |
| Callback-Zeit Ø / P99 in % des 10-ms-Budgets | 20,65 / 32,97 % | 78,16 / 109,02 % |
| Deadline-Verletzungen im Trace | 0 | 1.038 (4,46 %) |
| Callback-Abstände über 15 ms / Maximum | 0 / 14,328 ms | 4 / 16,451 ms |
| Stumme Callback-Blöcke / Streaming-Unterläufe | 0 / 0 | 0 / 0 |
| CPU des Messprozesses, auf einen logischen Prozessor normiert | 24,48 % | 97,44 % |
| CPU des Messprozesses, auf 22 logische Prozessoren normiert | 1,11 % | 4,43 % |
| Systemweite CPU | 6,29 % | 11,32 % |
| Maximales Working Set / Private Bytes im Live-Fenster | 305,3 / 259,5 MiB | 1.807,2 / 1.695,0 MiB |
| Live-Stop und Ende | **PASS**, Tick 368.640, OUT, keine aktiven Stimmen und Nullpegel im Nachfenster | **PASS** für OUT, Tick 491.520, keine aktiven Stimmen und Nullpegel im Nachfenster |
| Echtzeitbudget dieser Stichprobe | **PASS** | **FAIL**, P99 über Budget, 67 `skipped` im Massive-Slot 65 |

QA project B beendete die Wiedergabe am erwarteten Marker trotz der gemessenen Verspätungen. Der kumulative Engine-Zähler stieg um 1.037. Die Tabelle verwendet 1.038 einzelne Trace-Datensätze mit Budgetüberschreitung. Die Messfenster nutzen verschiedene Aufnahmezeitpunkte. Der Trace verwendet den Callback-Beginn und der Engine-Zähler wird nach dem Rendern aktualisiert. Der genaue Grenzfall ist nicht zugeordnet. Die vier langen Callback-Abstände sind objektive Warnsignale. Physisch hörbare Aussetzer wurden im Phase-A-Lauf nicht separat gezählt. Beide Trace-Ringe meldeten null verlorene Einträge. [Neon-Metriken](../out/qa/dsp-a-20261218/neon/metrics.json) · [Electric-Metriken](../out/qa/dsp-a-20261218/electric/metrics.json) · [Neon-Rohtrace](../out/qa/dsp-a-20261218/neon/callback.csv) · [Electric-Rohtrace](../out/qa/dsp-a-20261218/electric/callback.csv)

Alle 14 Electric-Slots wurden als geladen gemeldet. Kontakt meldete beim Wiederherstellen des Inhalts einen fehlenden Preset-Slot und zwei nicht gefundene LFO-Objekte im Sub-Bass-Skript. Das bedeutet, dass der gebaute Graph Audio liefern konnte, obwohl der Plugin-Inhalt Warnungen meldete. Die vorliegende Master-Messung liefert keinen Einzelnachweis für das Piano. [Electric-Plugin-Protokoll](../out/qa/dsp-a-20261218/electric/probe.log)

## Offline-Referenz und Umfang

| Messung | QA project A | QA project B, Phase 06 |
| --- | --- | --- |
| Ergebnis | **PASS**, Float32 WAV, Stereo | **PASS**, Float32 WAV, Stereo |
| Frames / Dauer | 8.640.000 / 180,000 s | 11.170.909 / 232,727 s |
| Peak / RMS | 0,839637 / 0,121962 FS | 0,819110 / 0,126322 FS |
| Nicht endliche Samples | 0 | 0 |
| Exportzeit im privaten Lauf | 43,991 s | 252,514 s |
| Dateien und Prüfsummen | [Referenz-WAV](../out/qa/dsp-a-20261218/neon/reference.wav) · [SHA-256 und PCM](../out/qa/dsp-a-20261218/neon/metrics.json) | [Referenz-WAV](../out/qa/dsp-a-20261218/electric/reference.wav) · [SHA-256 und PCM](../out/qa/dsp-a-20261218/electric/metrics.json) |

Die neue Neon-WAV ist bytegleich mit der vorhandenen WAV der früheren optimierten seriellen Messung. Der direkte PCM-Abgleich über 17.280.000 Kanal-Samples findet null Abweichungen. Das Ergebnis gilt für diese Projektkopie und diese verwendeten Instrument- und Effektzustände. [PCM-Vergleich](../out/qa/dsp-a-20261218/neon/historical-pcm-compare.json)

QA project B beendete den Export und den QA-Prozess mit Exit 0. Beim Modulabbau meldete Kontakt mehrfach `VirtualUnlock`-Fehler. Zusammen mit den Preset- und Skriptwarnungen bleibt das ein Lifecycle-Befund für die Plugin-Abnahme. Die maximalen Working Sets über die gesamten Läufe einschließlich Export waren 384,1 MiB für QA project A und 2.994,2 MiB für QA project B. Private Bytes erreichten 341,8 bzw. 3.035,1 MiB. Eine Speicherleckbewertung erfordert mehrere Lade-, Export- und Abbauzyklen. [Electric-Exportprotokoll](../out/qa/dsp-a-20261218/electric/probe.log)

Der Hashindex der gelesenen lokalen Quellen umfasst 820 Dateien in `src/`, `cmake/` und `tests/` sowie die beiden CMake-Dateien im Projektstamm. SHA-256 des Index `01baaab4988fd7a30fff51cc50576ef382e72d863eb13852b103a2c5601e79b8`. [Quellenindex](../out/qa/dsp-a-20261218/source-sha256.txt)

## Matrix für die spätere Implementierungsabnahme

| Achse | Prüfwerte und Verfahren |
| --- | --- |
| Spuranzahl / Material | 8, 16, 32, 64, 128 Instrumentenspuren. SoundFont-only, Sampler-only samt Streaming, VSTi-only, gemischt, Audio-Spuren, verschachtelte Submix-Busse, mehrere Insert-Ketten, Automation. Sends/Returns und Sidechain nur nach belegter Unterstützung. |
| Gerätekonfiguration | 44,1, 48 und 96 kHz. 64, 128, 256, 480, 512 und 1.024 Frames soweit vom Treiber tatsächlich ausgehandelt. Angeforderte und gemeldete Werte protokollieren. Windows- und Linux-Zellen getrennt ausweisen. |
| Verarbeitungsmodi | 0 lokale Worker als SERIAL. Nach Freigabe MANUAL mit 1, 2, 4, 8 und sinnvoller weiterer Obergrenze, AUTO gegen denselben fixierten Graphen. Effektive Zahl und Graphparallelbreite erfassen. |
| Messwerte | P95/P99/max, Callback- und Gerätemiss, Streaming-Unterläufe, Pool-Deadline, Knoten/Überlappung, CPU je Prozess und Worker, Working Set/Private Bytes, PCM und Ereignisse. Kalte Instanziierung, Wiedergabe, Warmbetrieb, Export und Abbau in separaten Fenstern. |
| Aussagegrenze | Ein maximal stabiler Spurwert folgt erst aus der vollständigen Lastreihe. Ein Geschwindigkeitsgewinn folgt erst aus dem Vergleich mit implementiertem Scheduler und identischer Workload. Die zwei Phase-A-Referenzen messen den seriellen Ausgangspunkt. |

Bei deterministischen QS-Fixtures wird ein direkter PCM- und Ereignisvergleich mit den Referenzdaten angestrebt. Bei inkonsistent reproduzierenden Drittanbieter-Plugins zuerst die Streuung mehrerer serieller Runs messen. Der Parallelvergleich muss identische Eingaben, Trackreihenfolge, Plugin-State, Treiber und Buffer verwenden.
