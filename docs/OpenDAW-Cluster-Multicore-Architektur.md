# OpenDAW 1.0.1 – Cluster und lokale Multicore-DSP

## Verarbeitung und Zeitbasis

OpenDAW verwendet weiterhin den vorhandenen Master, die zugeordneten Worker, die Cluster-Spuren und den bestehenden LAN-Transport. Ein Worker verbindet sich mit dem konfigurierten Master. Jeder Endpunkt prüft im privaten Netz die lokal bestätigte Gegenstelle anhand der Pairing-Karte. Wire 1.0 verwendet TCP mit TLS und schickt darüber Steuerdaten und die gerenderten PCM-Blöcke. Der Test hat keine Änderung an Pairing, Protokollversion, Rollen oder Freigabedialogen eingeführt.

Eine Cluster-Spur steht für einen zugeordneten Worker-Masterkanal. Der Master betreibt seine eigene Geräte-Engine, führt den Transport und fordert PCM-Blöcke auf seiner Frame-Zeitbasis an. Der Worker baut aus seinem autorisierten Projektstand eine getrennte Audio-Engine für die Rückgabe. Diese Engine rendert Instrumente und Effekte, die der Besitzer des Projekts auf diesem Rechner geladen hat. Der Master bestätigt, puffert und summiert die zurückgegebenen PCM-Blöcke. Ein gespeicherter Worker-Render wird über den vorhandenen Medienkanal übertragen und als gerenderte Fassung der Cluster-Spur geladen.

## Änderung in Phase K

Die getrennte Rückgabe-Engine hatte bislang keinen Anschluss an die lokale DSP-Konfiguration des Workers. Phase K reicht dessen Echtzeit-DSP-Modus, Worker-Limit und DSP-Kategorien aus dem vorhandenen Command Service an die Rückgabe-Engine weiter. Beim Erzeugen des Graphen oder an einer Stop-Grenze übernimmt die Engine die Auswahl. Eine Modusänderung bei laufendem Transport wird entsprechend zurückgestellt. SERIAL, AUTO und MANUAL gehören zum lokalen Rechner. Eine MANUAL-Zahl auf dem Master ändert die Auswahl auf dem Worker nicht. Windows QA meldet einen Intel Core Ultra 9 185H mit 16 physischen Kernen und 22 logischen Prozessoren. Ubuntu worker meldet einen AMD Ryzen Threadripper 2950X mit 16 physischen Kernen und 32 logischen Prozessoren. Die in Phase K gemessene DSP-Parallelität stammt aus den laufenden Engines.

Die Rückgabe-Engine verwendet den vorhandenen DSP-Scheduler und Pool. Der Linux-Master taktet in der B-Langzeitreihe bei 48 kHz mit 1.024 Geräteframes. Der Windows-Master nutzt im A-Lauf 48 kHz mit 480 Geräteframes. Der separate Netzwerkpfad rendert 512 Frames pro Block. Für den Worker gelten die vorhandenen Echtzeit-Schutzmechanismen mit einem DSP-Wartebudget von 90 Prozent der Blockdauer. Der Export benutzt weiterhin seine eigenen Offline-Optionen samt Offline-Wartebudget. Ergebnisse einer alten Transport-Epoche werden vor der Rückgabe verworfen.

Der Cluster-Status meldet unter `processing` je Rückgabesitzung den gewünschten und angewandten Modus, aktive Worker, Pool-Kennung, Taskzahl, maximale Parallelität, gleichzeitig gestartete Tasks, Fristverletzungen, verworfene und stummgeschaltete Frames. Der Geräte-Callback am Master, der tatsächliche Rückgabe-Block am Worker und der 256-Frame-Software-Callback des QA-Treibers werden in den Traces getrennt erfasst. Bei mehreren Rückgabesitzungen gelten die Pool-Zähler je Sitzung. Die LAN-Abnahme hat jeweils eine Rückgabesitzung pro Paar untersucht.

## Nachvollziehbarkeit

- `src/engine/AudioEngine.cpp` und `src/engine/include/opendaw/engine/AudioEngine.h` führen die gemeinsame Konfiguration für getrennte Echtzeit- und Offline-Engines.
- `src/bridge/ClusterMasterSync.cpp` und `src/bridge/ClusterProcessing.{h,cpp}` übergeben die lokale Auswahl und melden die jeweilige Rückgabe-Engine.
- `tests/ClusterWorkerDspTests.cpp` prüft PCM-Rückgabe mit belegten parallelen Tasks, das Aufschieben einer Modusänderung während Play und PCM nach dem gestoppten Wechsel auf SERIAL.
- `tests/ClusterC38Lan.cpp` und `tests/ClusterPhaseK.h` erweitern den vorhandenen LAN-QA-Treiber für die ausdrücklich benannten Wegwerfprofile.
- Der MCP-Katalog bleibt auf dem bekannten Stand mit 461 Werkzeugen. Die bestehenden Statusfunktionen liefern die zusätzlichen Sitzungszähler im vorhandenen Diagnosedatensatz.
