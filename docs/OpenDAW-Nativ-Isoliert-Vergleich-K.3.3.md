# Nativ-/Isoliert-Vergleich – K.3.3

Beide Läufe verwenden dieselbe QA-Projektkopie und denselben gespeicherten Plugin-Zustand, 48 kHz, 2.048 Frames, MANUAL 4 und dasselbe physische Windows-Exclusive-Gerät. Je Ausführung wurden ein unprofilierter und ein profilierter 30-Sekunden-Lauf ausgeführt; der native profilierte Lauf wurde zusätzlich bis 65 Sekunden fortgesetzt, um den Fehler zu erfassen. Isolierte VST3-Adapter haben andere IPC- und Latenzeigenschaften, daher ist dies ein Vergleich der identischen Projekt-/Hostkonfiguration und kein Gleichsetzen der internen Adapterpfade.

| Messgröße | Nativ, profiliert | Isoliert, profiliert |
| --- | ---: | ---: |
| Profiler-Callbacks / Worker-Aufzeichnungen | 768 / 22.496 (30 s) | 778 / 22.496 (30 s) |
| Callback-Zeit Median / p95 / max | 28,607 / 31,548 / 35,751 ms | 5,598 / 6,445 / 8,629 ms |
| Worker-Queue Median / p95 / max | 11,2 / 36,9 / 713,7 µs | 12,3 / 21,5 / 299,7 µs |
| Worker-Auftragszeit Median / p95 / max | 0,867 / 4,223 / 10,045 ms | 0,339 / 0,678 / 2,989 ms |
| Engine-Dispatch Median / p95 / max | 27,26 / 30,27 / 34,48 ms | 3,60 / 4,16 / 6,16 ms |
| beobachtete Plugin-State-Lock-Skips | 0 | 0 |
| IPC-Push/Pop | nicht im nativen Adapter | 179.968 / 179.968; kumuliert 3,051 s / 153 ms |
| 30-s Worker-Fristfehler / Stummframes | 0 / 0 | 0 / 0 |
| separater 65-s Lauf | 1 / 256, FAIL | nicht erforderlich für Reproduktion |

Die isolierte Ausführung ist in diesem Aufbau deutlich kürzer und bestand die 30-Sekunden-Prüfung. Das grenzt die Instabilität auf den nativen Ausführungspfad unter dieser Last ein, beweist aber keine einzelne Ursache im VST3-Plugin. Im nativen Ereignis lag die Startverzögerung bei rund 45 µs; das Profil meldete keine Lock-Skips. Der gesamte serielle Bus-Auftrag und seine Laufzeitschwankung sind der belegte Engpass.

Unprofilierte Maxima waren nativ 34,194 ms und isoliert 7,346 ms. Profilierte Maxima waren 35,751 bzw. 8,629 ms. Die Differenzen +1,557 und +1,283 ms stammen jeweils aus nur einem Laufpaar.
