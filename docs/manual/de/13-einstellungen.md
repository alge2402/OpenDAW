# 13 Einstellungen

[Zurück](12-mcp-und-opencode.md) · [Inhaltsverzeichnis](README.md) · [Weiter](14-fehlerbehebung.md) · [English](../en/13-settings.md)

## Einstellungen im Programm

| Ort | Einstellung und Auswirkung |
| --- | --- |
| **Optionen → Audiogeräte...** | Wähle Backend, Ein- und Ausgabe, Kanäle, Abtastrate und Puffer. **Automatisch** überlässt die Auswahl für Rate oder Puffer dem Gerät. Bestätige mit **Anwenden**. Wenn Audio stockt, erhöhe den Puffer schrittweise. Ein größerer Puffer erhöht die Latenz. |
| **Optionen → MIDI...** | Wähle Eingabegeräte, Quelle, Zielspur und Transposition. Die Anzeigeoption **MIDI 60 = C4** oder **MIDI 60 = C3** betrifft nur die Beschriftung. Die Transposition verschiebt die klingende Tonhöhe. **Panic** beendet aktive Live-Noten. |
| **Optionen → Sprache** | Wähle den Katalog oder öffne **Alle Sprachen durchsuchen…**. OpenDAW bringt 40 Sprachkataloge mit. Wähle die Sprache des Handbuchs im [Handbuchindex](../README.md). |
| **Optionen → Cluster...** | Wähle Rolle, LAN-Schnittstelle, Port und Peer-Allowlist. Prüfe Pairing, Worker-Zustand und Jobmeldungen. [Cluster](11-cluster.md) |
| **Optionen → KI / MCP und Cluster-Vorbereitung...** | Aktiviere die lokale Bridge, sieh Sitzungen ein und gewähre oder widerrufe Rechte. [MCP und OpenCode](12-mcp-und-opencode.md) |
| **Hilfe → Systemdiagnose...** | Prüfe Geräte, Status der Engine, Signalzustand und lokale Diagnosedaten. Für ein Supportprotokoll zunächst persönliche Daten prüfen. |

Für Audioaufnahmen wähle genau die Eingänge, die verwendet werden sollen. Das Ausgabeformat eines Exports stellst du unabhängig vom aktuellen Audiogerät im Exportdialog ein. [Audioaufnahme](09-audioaufnahme.md) · [Audioexport](10-audioexport.md)

## Profile und Wiederherstellung

| Plattform | Standardpfad für das OpenDAW-Profil |
| --- | --- |
| Windows | `%APPDATA%\OpenDAW` |
| Linux | `$XDG_CONFIG_HOME/OpenDAW`, standardmäßig `~/.config/OpenDAW` |

Das Profil kann Geräteeinstellungen, lokale Instrumentendaten, Berechtigungen und private Cluster-Identitäten enthalten. Schließe OpenDAW vor einer Sicherung des Profils. Bewahre Projekte und deren Medien zusätzlich am eigenen Speicherort auf. Verteile kein Profilarchiv an andere Cluster-Hosts und kopiere keinen privaten Hostschlüssel auf einen anderen Rechner.

Wenn OpenDAW in einem neuen Profil startet, richte Geräte und Instrumentenquellen dort ein. Prüfe Cluster-Vertrauen und MCP-Freigaben bewusst neu. Für regelmäßige Projektarbeit verwende den Launcher aus dem OpenDAW-Paket. [Installation](01-installation.md)

[Zurück](12-mcp-und-opencode.md) · [Inhaltsverzeichnis](README.md) · [Weiter](14-fehlerbehebung.md) · [English](../en/13-settings.md)
