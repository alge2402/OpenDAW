# DSP-Skalierungsgrenzen

Die 1.024-Slot-Verwaltung und die Echtzeitgrenze werden getrennt geprüft. `dsp_worker.slot_capacity` validiert Projektmodell, Speichern und Laden sowie die Adressierbarkeit aller erzeugten Knoten. Ein solcher Strukturtest setzt keine Echtzeitfreigabe für dieselbe Instanzzahl voraus.

Die musikalische Lastreihe baut native VSTi-FX-Ketten aus derselben Techno-Kopie. Nach dem zuerst fehlgeschlagenen Echtzeitlauf bleibt die nächste und jede weitere Laststufe für den betreffenden Rechner blockiert. Ein Lauf kann nach einem ausdrücklichen Abnahmekriterium vor 65 Sekunden scheitern. Ein PASS braucht die vollen 65 Sekunden.

## Native Belastungsstufen bei MANUAL 4

| System | 16 Instanzen · Dauer · p95 · Maximum | 32 Instanzen · Dauer · erstes Fehlkriterium |
| --- | --- | --- |
| Windows QA | PASS · 65 s · 3,169 ms · 5,760 ms | FAIL nach 22,70 s, ein Callback bei 11,722 ms |
| Ubuntu worker | PASS · 65 s · 6,546 ms · 9,372 ms | FAIL, ein Callback bei 10,540 ms |
| Hyper-V-Gast | PASS · 65 s · 4,038 ms · 8,376 ms | FAIL nach 0,11 s, ein Callback bei 10,321 ms |

K3-03 bis K3-08 (64, 128, 256, 384, 512 und 1.024) bleiben für diese Echtzeit-Lastreihe blockiert. Die bestandene Modell- und Graphprüfung für 1.024 Instanzen ist davon unabhängig. Die drei 65‑Sekunden‑Läufe mit 16 Instanzen ermittelten die CPU-Zeit des OpenDAW-Hostprozesses mit 36,6 %, 82,7 % und 49,1 % eines Kerns. Die K.2-Referenz über 25 Sekunden meldete in derselben Reihenfolge 51,4 %, 87,3 % und 64,4 %. Die in K.3 geänderte Jobgranularität verringert die Auftragssumme und erlaubt keinen direkten Vergleich von Auftragszahlen als Plugin-Aufrufzahl.

[CPU-Auslastungsdiagramm](../out/qa/dsp-k3/charts/CPU-Auslastung.png) · [Worker-Auslastung](../out/qa/dsp-k3/Worker-Auslastung.csv)
