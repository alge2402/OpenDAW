# Konzept für reversibles Spur- und Bus-Freeze · OpenDAW 1.0.1 · K.3.2

Ein expliziter Benutzerbefehl startet einen Offline-Export aus einer Projektkopie. Der Befehl erfasst Spur-ID, Revisionsnummer, Renderbereich, Samplerate, Plug-in-Identitäten und die Ausgangsroute. Er verwendet unabhängige Offline-Prozessoren und nutzt den vorhandenen Rendergraph für Tempo, Automation, Delay-Kompensation und den Ton nach dem Renderbereich. Die Anwendung wartet für den Wechsel der Signalquelle auf einen sicheren Transportzustand.

| Vorgang | Renderpunkt | Nach dem Freeze bedienbar |
| --- | --- | --- |
| Instrument als Audio | Hinter Instrument und optional hinter dessen Inserts | Spurfader, Pan, Mute, Solo und Ausgangsroute |
| Spur einfrieren | Hinter Instrument und Inserts, vor den automatisierbaren Mixerfadern | Mixerfader, Pan, Mute, Solo und Ausgangsroute |
| Submix einfrieren | Hinter der Bus-Insertkette, vor dem Busfader | Busfader, Pan, Mute, Solo und Ausgangsroute |

Die Originalspur behält ihre IDs, MIDI-Clips, MIDI-Ereignisse, Instrumente, Originalmedien, Automation, Zuordnung der Sends und die unveränderten Plug-in-Zustandsdaten. Der Freeze verwendet eine separate generierte Audiodatei. Beim Bus enthält der Renderauftrag die geordnete Eingangsmenge. Parallele Sends und Ausgänge außerhalb des eingefrorenen Signalwegs bleiben funktionsfähig. Können externe Sidechains, Live-Eingänge oder Rückleitungen offline nicht vollständig reproduziert werden, ist der betroffene Freeze-Vorgang gesperrt.

Der Offline-Job schreibt in eine temporäre Datei und prüft Vollständigkeit, Signalformat und Projektidentität. Erst nach Erfolg und sofern die erwartete Revision noch aktuell ist, veröffentlicht eine rückgängig machbare Projekttransaktion die neue Quelle. Abgebrochene Renderjobs behalten den ursprünglichen Signalweg. Die Freeze-Metadaten führen Renderbereich, Nachlauf, Kanalformat, Latenz, Quelldigest und den relevanten Teilgraphen mit. Änderungen an Tempo, Quellmedien oder vorgeschalteten Abhängigkeiten kennzeichnen die Audiodatei als veraltet.

Beim Auftauen reaktiviert derselbe Graphwechsel das gespeicherte Original mit seinen Plug-in- und MIDI-Daten. Ursprungs- und Freeze-Signal werden zu keinem Zeitpunkt gemeinsam ausgegeben. Generierte Medien bleiben für Undo und gespeicherte Projektstände erhalten. Eine spätere Implementierung braucht einen Test für atomare Publikation, ein Schema für Freeze-Metadaten und einen projektübergreifenden Test für fehlende Medien und portable Plug-in-Zuordnung.

K.3.2 liefert das Architekturkonzept für explizit angeforderte Offline-Renderjobs.
