# OpenDAW 1.0.0

OpenDAW 1.0.0 basiert auf C3.12 und erscheint als Installer für Windows x64 und Ubuntu Linux x64.

- **Temporäre MCP-Sitzungen.** Für HTTP(S) und lokale Clients ohne verifiziertes Freigabeprofil lässt sich das Inaktivitätslimit auf 1 bis 60 Minuten einstellen. Der Standardwert beträgt 5 Minuten. OpenDAW speichert die Einstellung und wendet sie auch im HTTP(S)-Worker an.
- **MCP-Zugriffsping.** `mcp_access_ping` öffnet den Freigabedialog. Bei aktiver AI Bridge wählt OpenDAW die anfragende Sitzung aus. Die Rechte erteilt der Nutzer im Dialog. Ein lokaler STDIO-Client kann den Dialog auch bei ausgeschalteter AI Bridge öffnen.
- **VST3-Projektzustand und Audioexport.** Die Grenzen betragen 16 MiB je Plugin, 32 MiB Plugin-Zustand je Projekt und 80 MiB für die Projektdatei. Der Exportdialog zeigt Startfehler dauerhaft an und nennt bei Größenüberschreitungen die Spur, das Plugin, die erfasste Größe und das Limit.
- **MP3-Metadaten.** Der Export schreibt ID3v2.3 mit UTF-16-Textfeldern und einem eingebetteten JPEG-Frontcover mit 600 × 600 Pixeln. Das Originalcover bleibt im Projekt gespeichert.

## Installation

- **Windows x64.** Das Windows-Setup ist unsigniert. Windows kann beim Start eine Sicherheitswarnung anzeigen.
- **Ubuntu Linux x64.** Installiere das Paket mit `sudo apt install ./OpenDAW-1.0.0-Linux-x64.deb`.

## Quellcode

Der zugeh?rige Quellcode f?r beide Installer ist unter GNU AGPL-3.0-only verf?gbar. Das Archiv enth?lt die Build- und Installationsskripte f?r Windows und Ubuntu.

[Quellcode v1.0.0 (ZIP)](https://github.com/alge2402/OpenDAW/archive/refs/tags/v1.0.0.zip) ? [Build-Anleitung](https://github.com/alge2402/OpenDAW/blob/v1.0.0/README.md#build)
