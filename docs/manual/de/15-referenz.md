# 15 Referenz

[Zurück](14-fehlerbehebung.md) · [Inhaltsverzeichnis](README.md) · [Weiter](16-mcp-server.md) · [English](../en/15-reference.md)

## Dateiformate und Programme

| Format oder Datei | Verwendung |
| --- | --- |
| `.opendaw` | Songprojekt. OpenDAW schreibt bis zu Format 33. [Projekte](04-projekte.md) |
| `.mid`, `.midi` | Standard-MIDI-Datei für Noten, Controller und Timing. Import sowie Export Typ 0 und 1. [MIDI](06-midi-und-pianoroll.md) |
| `.sf2`, `.sf3` | SoundFont-Instrumente und Bänke. [Instrumente](07-instrumente-und-plugins.md) |
| `.vst3` | Installiertes VST3-Bundle des passenden Hosts und der passenden Architektur. [Plugins](07-instrumente-und-plugins.md) |
| `.wav`, `.flac`, `.mp3` | Exportformate mit den jeweiligen Kanal-, Raten- und Bittiefenoptionen. [Audioexport](10-audioexport.md) |
| `.json` | Öffentliche Cluster-Pairing-Karte, wenn sie im Pairing-Dialog erzeugt wurde. Auch Dateiformat der OpenCode-Konfiguration. [Cluster](11-cluster.md) · [MCP](12-mcp-und-opencode.md) |
| `OpenDAW-MCP-Server` bzw. `OpenDAW-MCP-Server.exe` | Separater Prozess für stdio oder TLS-Gateway. [MCP](12-mcp-und-opencode.md) |

## Begriffe

| Begriff | Bedeutung |
| --- | --- |
| Arranger, Playhead | Zeitliche Anordnung von Spuren und Clips, mit Markierung der aktuellen Wiedergabeposition. |
| PCM | Digitale Audio-Abtastwerte. Der Cluster sendet im Live-Modus PCM vom Worker zum Master. |
| PPQ | Ticks pro Viertelnote. Ein Tick beschreibt eine Position im musikalischen Raster. |
| Velocity, Keyswitch | Anschlagstärke einer MIDI-Note. Ein Keyswitch ist eine Note, die ein bestimmtes Instrument als Artikulationswechsel auswertet. |
| SMF | Standard MIDI File. Typ 0 verwendet einen MIDI-Track, Typ 1 mehrere MIDI-Tracks innerhalb derselben Datei. |
| SoundFont, Bank, Programm | Instrumentendaten mit Samples und Presets. Bank und Programm identifizieren ein Preset. |
| Submix, Stem | Ein Submix mischt mehrere Spuren in einen Bus. Ein Stem ist eine separat ausgegebene Audiodatei. |
| VST3 | Schnittstelle für Instrumente und Effekte. OpenDAW lädt einen für die Plattform gebauten Plugin-Typ. |
| Master, Worker, Peer | Der Master koordiniert das Projekt. Der Worker verarbeitet seinen Teil. Der verbundene Gegenhost heißt Peer. |
| TLS, SHA-256, CIDR | TLS schützt die Verbindung. SHA-256 liefert den Zertifikatsfingerabdruck. CIDR `/32` bezeichnet genau eine IPv4-Adresse. |
| MCP, stdio, IPC | Model Context Protocol, lokale Ein-/Ausgabeströme des Serverprozesses und lokale Kommunikation zwischen Server und DAW. |
| Bridge-Epoch, Revision | Werte zur Zuordnung eines Aufrufs zur laufenden Instanz und zum gelesenen Projektstand. Verwende die aktuellen Daten des Zielhosts. |

## Weiterführende Referenzen

- [Alle 419 MCP-Werkzeuge mit Eingabeschemas](../reference/README.md)
- [OpenCode-Konfigurationsbeispiele](12-mcp-und-opencode.md)
- [Tastaturbefehle und GUI-Bereiche](03-benutzeroberflaeche.md)
- [Abbildungen mit Herkunft](../assets/README.md)

[Zurück](14-fehlerbehebung.md) · [Inhaltsverzeichnis](README.md) · [Weiter](16-mcp-server.md) · [English](../en/15-reference.md)
