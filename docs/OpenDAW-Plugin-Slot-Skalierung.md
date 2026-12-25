# Plugin-Slot-Skalierung

Die ursprüngliche Grenze von 64 bezog sich auf `ProjectState::plugins`. Modellvalidierung, Projektdatei, Plugin-Kommandos und Arranger-Kopien setzten sie projektweit durch. Phase F.1 reproduzierte den Fehler beim Hinzufügen der 65. Instanz auch auf einer Spur mit freien Insert-Plätzen. Die getrennte Grenze für Metadaten-Insert-Plätze pro Bus oder Spur beträgt weiterhin 32. Die maximale Anzahl gleichzeitig bearbeitbarer Spuren bleibt 256.

K.2 erhöht das projektweite Slot-Limit auf 1.024. Graphknoten, Plugin-Instanzen, Abhängigkeiten und DSP-Puffer werden passend zum Projekt auf der Vorbereitungsseite angelegt. Eine betriebsinterne Abfrage umfasst alle Slots. Die Seitengröße des explizit paginierten MCP-Zugriffs bleibt begrenzt. Der Plugin-Host speichert die Metadaten bis zur nächsten Modellrevision und prüft die Mitgliedschaft der Instanzen anhand ihrer Slot-ID. Dadurch berücksichtigt seine Aufräumlogik auch Instanzen ab Slot 129. Die bestehenden Grenzen für State-Daten und Parameter bleiben in Kraft. Ältere OpenDAW-Builds mit der bisherigen Modellgrenze weisen Projekte mit mehr als 64 Slots beim Lesen zurück.

`dsp_worker.slot_capacity` baut die Stufen 64, 128, 256, 384, 512 und 1.024 mit eindeutigen Instanzen auf. Der Test speichert und liest jede Projektdatei mit Klassen-ID und Versionsangabe, zählt sämtliche vorbereiteten Insert-Knoten und probiert danach die projektweite Grenzüberschreitung. Der Test verwendet kontrollierte Ersatzprozessoren. Ein Anlagenvergleich mit realen VSTi-FX-Instanzen wird separat ausgewiesen. Beim Arbeitslastprofil für AUTO zählt weiterhin die größte ausführbare Gruppe, nicht die Gesamtzahl verketteter Effekte.

Die oberen Stufen sind Belastungsziele. Eine Modell- und Graphfreigabe bedeutet keine Echtzeitfreigabe derselben Instanzzahl. Im nativen Belastungsprojekt verteilen sich die ersten 64 Inserts auf acht Spuren. Ab der nächsten Stufe liegen bis zu 16 Inserts in einer Kette. Die Messwerte gelten für diese Verteilung und die verwendeten Effekt-States.

## Ubuntu worker · Native Instanzen · 480 Frames · MANUAL 4

| Instanzen | Projekt gespeichert und geladen | Max. gemessener Callback | RSS am Laufende | Echtzeit |
| ---: | --- | ---: | ---: | --- |
| 64 | Ja | 17,365 ms | 227 MiB | FAIL |
| 128 | Ja | 26,331 ms | 343 MiB | FAIL |
| 256 | Ja | 59,720 ms | 597 MiB | FAIL |
| 384 | Ja | 96,963 ms | 864 MiB | FAIL |
| 512 | Ja | 133,419 ms | 1.136 MiB | FAIL |
| 1.024 | Ja | 297,665 ms | 2.234 MiB | FAIL |

Das sind getaktete Rendergraph-Läufe mit echten VSTi-FX-Instanzen. Mit 16 Instanzen bestand das zusätzliche 25-Sekunden-Messfenster bei maximal 7,857 ms. Die zusätzlichen Stufen 32 und 48 scheiterten bei maximal 10,251 bzw. 15,829 ms. Der Lauf mit 1.024 Instanzen verzeichnete 2.880 stummgeschaltete Frames und stoppte den Transport. Die Instanzen ließen sich also vorbereiten und adressieren. Für diese Ketten und Blockgröße wurde bei den sechs vorgegebenen Stufen keine stabile Instanzzahl nachgewiesen.

## Windows QA und Hyper-V-Gast · Native Instanzen · 480 Frames · MANUAL 4

| Instanzen | Windows QA maximal | Hyper-V-Gast maximal | Ergebnis auf beiden |
| ---: | ---: | ---: | --- |
| 16 | 5,588 ms | 7,983 ms | PASS, 25 Sekunden |
| 32 | 13,614 ms | 12,577 ms | FAIL |
| 48 | 12,818 ms | 12,090 ms | FAIL |
| 64 | 15,443 ms | 12,066 ms | FAIL |
| 128 | 35,742 ms | 34,695 ms | FAIL |
| 256 | 87,753 ms | 69,663 ms | FAIL |
| 384 | 129,547 ms | 87,312 ms | FAIL |
| 512 | 199,678 ms | 229,588 ms | FAIL |
| 1.024 | 435,568 ms | 542,454 ms | FAIL |

Die Graphen meldeten auf allen drei Systemen alle 1.024 VSTi-FX-Instanzen als geladen. Windows QA und der Hyper-V-Gast zählten bei dieser Stufe jeweils 960 stummgeschaltete Frames und einen Schutzstopp. Der Prozess belegte dabei auf Windows QA rund 2.263 MiB RSS, im Gast rund 2.233 MiB und auf dem Ubuntu worker rund 2.234 MiB. Die Messfenster waren bei Schutzstopp kürzer. 16 Instanzen sind die höchste in dieser Testreihe stabil gemessene Stufe. Die Grenze zwischen 16 und 32 wurde in dieser Reihe nicht weiter eingegrenzt.
