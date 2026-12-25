# OpenDAW 1.0.1 – Transport-Synchronisierung

Der Master führt die musikalische Zeitbasis. Das Frame-Raster für Audio-Rückgaben und die separat geschätzte Uhrabweichung beim Transport lassen sich in den Diagnosen verfolgen. Die Traces führen unter anderem Transport-Epoche, Verbindungskennung, Frame, Tick, MIDI-Stufe, Worker-Block und Master-Ausgabe.

| Vorgang | Physische Cluster-Richtung B |
|---|---|
| Play, Stop, Seek | In den Live- und Lastläufen wurden Wiedergabe und Seek über den Master ausgelöst. Die Master- und Worker-Checkpoints und PCM-Blöcke belegen den angewandten Stand. |
| 132 BPM, 4/4, IN, OUT | Originales EDM/Trance-QA-Projekt in F#-Moll mit 64 Takten, IN bei Tick 0 und OUT bei Tick 245.760 (Takt 65). |
| Automatischer OUT-Stopp | **PASS.** Die vollständige Wiedergabe lief ohne manuelles Stop-Kommando bis Tick 245.760. Der Master-Checkpoint danach meldete gestoppt und einen Ausgabe-Peak von 0. |
| Loop-Rücksprung | Der Langzeitlauf verwendet einen Acht-Takt-Loop. Auswertung siehe [Langzeittests](OpenDAW-Cluster-Langzeittests.md). |
| Taktart, Tempo und Marker-Sprung über MCP | **PASS.** Im gesonderten LAN-Projekt wurden 7/8 und 128 BPM lokal bestätigt und auf der Worker-Seite beobachtet. Ein Sprung zum benannten Marker landete bei Tick 3.360. Während das Projekt mit PCM-Rückgabe spielte, wurde das Tempo auf 136 BPM geändert. Der Windows-Worker meldete den neuen Wert bei laufendem Transport. Play, Seek und Stop waren für die freigegebene MCP-Sitzung wirksam. |
| Gehaltene Noten | Der Test-Worker und der Master spielten lang gehaltene SoundFont-Ereignisse. Beim zentralen Stop ging der Ausgabepegel auf 0. Die dezidierten nativen und isolierten VST3-Stop-Fälle stehen in der CTest-Bilanz. |
| Sample-Offsets, VST3-Transport, Note Off, All Notes Off und All Sound Off | Trace- und Regressionsergebnisse sind getrennt zu bewerten. Der gemessene Endpegel belegt Stille nach Stop für die abgespielte Anordnung. Eine vollständige native LAN-Ereignisabnahme aller Instrumente wird damit nicht belegt. |

Beim Windows-Master-Folgelauf blieb die OUT-Grenze ebenfalls bei Tick 245.760. Windows und Linux meldeten nach dem vollständigen Stück denselben Tick, gestoppten Transport und einen Ausgabe-Peak von 0. Die Wiedergabe lief über den Realtek-Hardwareausgang. Zwischen dem ersten und letzten Sekunden-Sample mit laufendem Transport kamen 10.756 weitere Cluster-Blöcke an. Der höchste gemessene Eingangs-Peak dieser zurückgegebenen PCM-Blöcke betrug 0,024238. Die Live-Stichproben und die Checkpoints des Stopps liegen beim Versuch `c3-10-k-a-retry`.

Beim erneuten Öffnen der gespeicherten Windows-Master-Fassung bestätigten beide Rechner dieselbe neu installierte Projektgeneration, Tick 0 und synchronisierte Kanäle. Der anschließende Play/Stop im Render-Modus wurde über den Windows-Master ausgelöst. Die Projektdaten und Render-Referenzen waren danach weiterhin vorhanden.
