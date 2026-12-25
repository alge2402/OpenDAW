# OpenDAW 1.0.1 – Cluster-Audio und Latenz

## Messstrecken

Der Master misst Request und PCM-Rückgabe mit derselben monotonen Uhr. Darin liegen Netzwerk, Worker-Bearbeitung und Rücktransport. Der Ankunftsjitter und die aktuelle Pufferbelegung kommen aus der separaten Stream-Statistik. Die Transportdiagnose misst dazu Clock-Offset, Drift und Unsicherheit mittels des Zeitaustauschs. Windows und Linux verfügen über unabhängige Systemuhren. Die PCM-Rückgabe arbeitet im vom Master angeforderten Frame-Raster.

Im B-Smoke-Test lief die Linux-Ausgabe auf dem ALC1220 mit 48.000 Hz und 1.024 Frames (21,333 ms Geräteblock; gemeldete Gerätelatenz 3.072 Frames bzw. 64,000 ms). Der Windows-Worker lieferte Blöcke mit 512 Frames (10,667 ms). Die nominale Stereo-Float32-Nutzlast bei 48 kHz beträgt 384.000 Byte/s bzw. 3,072 Mbit/s. Messwerte und beobachtete Nutzdatenraten stehen in der Benchmark-CSV. Die Rohsicht umfasst `request`, `received`, `playout`, `worker_block`, `worker_send` und `device`. Aus Betriebssystem-Ping, Rückgabezeit und Audiopuffer lässt sich keine physisch gemessene Einweglatenz ableiten.

## Gerenderte 64 Takte bei 48 kHz

| Signal | Frames | Dauer | Peak (linear) | RMS (linear) | True Peak |
|---|---:|---:|---:|---:|---:|
| Windows-Worker, LAN-Render | 5.585.455 | 116,363646 s | 0,039847 | 0,008349 | −28,0 dBTP |
| Gemeinsamer Master | 5.585.477 | 116,364104 s | 0,058765 | 0,011707 | −24,6 dBTP |

Die unabhängige FFmpeg-Auswertung ergab endliche Samples für beide Dateien. Der Worker-Render und der zugehörige exportierte Master-Stem haben über alle 5.585.455 Worker-Frames exakt dieselben Float32-Samples. Beide beginnen bei Frame 1 (Schwellwert `1e-8`). Der ermittelte Offset beträgt **0 Samples bzw. 0 ms**. Der Master-Stem endet mit 22 zusätzlichen Nullframes (0,458333 ms). Dieser Wert betrifft die Dateilänge. Die Auswertung weist weder einen Zeitversatz im Worker-Stem noch eine Pegelabweichung in diesem Pfad aus.

Die Referenzsammlung enthält das originale QA-Impuls-WAV, den lokalen QA-SoundFont, die gerenderte Rückgabe, den Mix und die erzeugten Stems.

## Live-Impuls mit synchroner Stereoaufnahme

Für die kontrollierte Messung spielten beide Besitzer dieselbe QA-Impulsdatei ab. Ein privates PulseAudio-Monitorgerät nahm beide Seiten gleichzeitig bei 48 kHz auf. In einem Durchlauf lag das lokale Signal links, im zweiten rechts. Der ab Sample 512 verglichene Signalabschnitt hat in beiden Aufnahmen **0 Samples bzw. 0 ms Versatz**. Bei Einheitspegel stimmen die beiden quantisierten Signalverläufe nach dem Anlauf samplegenau überein.

Die ersten 240 Samples der Worker-Rückgabe zeigen die vorhandene 5-ms-Einblendung aus `ClusterStream.cpp`. Der anfängliche Impuls misst lokal 0,041992 und im Rückkanal 0,000183. Das aus der Einblendung berechnete anfängliche Sample beträgt 0,000175. Über den gesamten Rampenabschnitt liegt die Modellabweichung unter einer Quantisierungsstufe des 16-Bit-Monitorgeräts. Die Position des betragsgrößten Peaks verschiebt sich dadurch um 422 Samples. Der phasenbezogene Vergleich im stationären Signal zeigt weiterhin 0 Samples. Die Stereoaufnahme prüft die relative Ausrichtung am gemeinsamen virtuellen Ausgang. Sie liefert keine akustische Einweglatenz vom physischen Anschluss.

Im separaten Phase-K-Nachlauf mit dem aktuellen GCC-Release-Build ergab der Vergleich der Dexed-Stems nativ gegenüber isoliert erneut Medianwerte von +32 bzw. −32 Samples (±0,667 ms bei 48 kHz). Die beiden Ausführungsvarianten waren im PCM nicht bitgleich. Dieser Nachlauf verwendet einen lokalen Offline-Pfad ohne Netzwerk und dokumentiert den Dexed-Befund unabhängig von der Cluster-Ausrichtung.

## Neuberechnung mit nativen Plugins

| Signal | Frames | Peak | RMS | True Peak |
|---|---:|---:|---:|---:|
| Windows-Worker, native Musikfassung | 5.585.455 | 0,047426 | 0,013027 | −26,5 dBTP |
| Gemeinsamer Master, native Musikfassung | 5.585.477 | 0,063588 | 0,015675 | −23,9 dBTP |

Die unabhängige PCM-Prüfung bestätigte in beiden Dateien endliche Samples. Der 64-Takt-Mix misst 116,364104 s. Die vorstehende Samplegleichheit und der genau bestimmte Offset beziehen sich auf die separat dokumentierte SoundFont/Sampler-Referenz und den zugehörigen Worker-Stem.

## Gerenderter Rückgabepfad mit Windows-Master

Der Windows-Master exportierte den gemeinsamen Mix mit 5.585.477 Stereo-Frames bei 48 kHz, entsprechend 116,364104 s. Der Mix hat einen Sample-Peak von 0,049312, RMS 0,010581 und −26,1 dBTP. Alle PCM-Samples sind endlich. Der Linux-Worker-Render hat 5.585.455 Frames, Sample-Peak 0,027180, RMS 0,005710 und −31,3 dBTP. Sein PCM stimmt mit dem Anfang des Windows-Cluster-Stems bitgleich überein. Der Master-Stem endet mit 22 zusätzlichen Nullframes (0,458 ms). Die 15 fertig geschriebenen Stems wurden einzeln auf Format, vollständige Dauer, endliche Samples und SHA-256 geprüft. Der Befund misst den Dateipfad. Die akustische Einweglatenz des Realtek-Ausgangs wurde nicht gemessen.

Über die 114,735 s zwischen den ersten und letzten aktiven Windows-Stichproben lag die gemessene Anforderungs- und Rückgabezeit bei 6,353 ms im Median und 9,764 ms im 95. Perzentil. Für den Ankunftsjitter lagen diese Werte bei 2,529 bzw. 3,040 ms. Die geschätzte anstehende Pufferdauer betrug 202,667 ms. Die zurückgegebene Stereo-PCM-Nutzlast lag bei rund 3,072 Mbit/s. Diese Anwendungswerte enthalten Netzwerk und Worker-Verarbeitung auf derselben Master-Uhr. Die vollständigen Stichproben und die Werte vor Messbeginn sind im A-Folgelauf erhalten.
