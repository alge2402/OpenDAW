# DSP-Kurzzeitbenchmarks – K.3.2-Nachabnahme

Jeder neue Audiolauf dieser Nachabnahme ist auf hoechstens 15 Minuten begrenzt. Bereits bestandene mehrstuendige K.3.2-Laeufe sind historische Nachweise; sie wurden nicht wiederholt. Ein einzelner nativer 15-s-Replay des bekannten 64er-Submixfalls wurde ausgefuehrt; kein Lauf ueberschritt 15 Minuten.

## Historische physische Kurzläufe

| Projekt/Variante | Betrieb | Rate / Frames | Modus | Dauer | Callbacks | Worker-Fristen | Stummframes | Ergebnis |
| --- | --- | ---: | --- | ---: | ---: | ---: | ---: | --- |
| 64er-Submix | nativ, historisch | 48 kHz / 2.048 | MANUAL 4 | 15,0108 s | 352 | 2 | 128 | `FAIL` |
| 64er-Submix | nativ, Replay 23.12.2026 | 48 kHz / 2.048 | MANUAL 4 | 15,0099 s | 352 | 1 | 256 | `FAIL` |
| 64er-Submix | nativ | 48 kHz / 2.048 | AUTO | 15,0068 s | 352 | 3 | 320 | `FAIL` |
| 64er-Submix | nativ, anderer Kurzlauf | 48 kHz / 2.048 | MANUAL 4 | 15,0068 s | 352 | 0 | 0 | historisch `PASS` |
| 64er-Submix | isoliert | 48 kHz / 2.048 | MANUAL 4 | 600 s | 14.063 | 0 | 0 | historisch `PASS` |
| 32 unabhängige Effekte | nativ | 48 kHz / 480 | MANUAL 4 | 600 s | 60.001 | 0 | 0 | historisch `PASS` |
| EDM | nativ | 48 kHz / 1.024 | AUTO | 1.800 s | 84.376 | 0 | 0 | historisch `PASS` |
| Gemischtes Routing | nativ | 48 kHz / 2.048 | MANUAL 4 | 14.400 s | 337.501 | 0 | 0 | historisch `PASS` |

Die 600-, 1.800- und 14.400-Sekundenwerte sind ausdrücklich keine neuen Abnahmen und wurden nicht neu ausgeführt. Die letzten drei Einträge stammen aus früheren Langzeitnachweisen.

## Matrix und Umfang

Die K.3.2-Matrix enthielt 252 darstellbare Kombinationen; 219 Kurzlaufergebnisse waren `PASS` und 33 `FAIL`. 18 weitere Kapazitätsvarianten waren `UNSUPPORTED_CAPACITY`. Diese vollständige Matrix wird als historische Basis im QA-Verzeichnis referenziert. Die neue Zusatzmatrix hält die nachträgliche Fehlerklassifikation getrennt fest.

## DSP-Regressionsprüfungen

Die Windows-Release-Ctest-Fälle `dsp_worker.*` und `dsp_scheduler.*` bestanden 26/26 in 9,02 Sekunden. Diese Tests bestätigen Graph-, Routing-, Worker- und Deadline-Schutzverhalten; sie stellen keine physische Audiogeräteabnahme dar.

## CSV-Artefakt

Die ergänzende Matrix liegt unter `../out/qa/dsp-k32-nachabnahme-20261223/Benchmarkmatrix-Nachabnahme.csv`. Sie führt historische Audioergebnisse, Windows-Regressionen und Plattformblockaden mit ihren getrennten Prüfrollen auf. Die ursprüngliche vollständige Matrix ist unverändert als `../out/qa/dsp-k32-nachabnahme-20261223/Benchmarkmatrix-K32-historisch.csv` kopiert.
