# OpenDAW 1.0.0

[English](#english) · [Deutsch](#deutsch)

## English

OpenDAW 1.0.0 is based on C3.12 and is available as an installer for Windows x64 and a package for Ubuntu Linux x64.

- **Temporary MCP sessions.** Set an inactivity timeout of 1 to 60 minutes for HTTP(S) sessions and local clients without a verified permission profile. The default is 5 minutes. OpenDAW saves the setting and applies it in the HTTP(S) worker as well.
- **MCP access ping.** `mcp_access_ping` opens the permissions dialog. When AI Bridge is enabled, OpenDAW selects the requesting session. The user grants permissions in the dialog. A local STDIO client can open the dialog while AI Bridge is disabled.
- **VST3 project state and audio export.** The limits are 16 MiB per plugin, 32 MiB of plugin state per project, and 80 MiB for the project file. The export dialog keeps startup errors visible and identifies the track, plugin, measured size, and applicable limit when a state exceeds the limit.
- **MP3 metadata.** MP3 export writes ID3v2.3 tags with UTF-16 text fields and embeds a 600 × 600 pixel JPEG front cover. The project keeps the original cover.

### Installation

- **Windows x64.** The Windows installer is unsigned. Windows may show a security warning when you launch it.
- **Ubuntu Linux x64.** Install the package with `sudo apt install ./OpenDAW-1.0.0-Linux-x64.deb`.

### Source code

The corresponding source for both installers is available under GNU AGPL-3.0-only. The archive includes the build and packaging scripts for Windows and Ubuntu.

[v1.0.0 source code (ZIP)](https://github.com/alge2402/OpenDAW/archive/refs/tags/v1.0.0.zip) · [Build instructions](https://github.com/alge2402/OpenDAW/blob/main/README.md#build)

## Deutsch

OpenDAW 1.0.0 basiert auf C3.12 und erscheint als Installer für Windows x64 und Ubuntu Linux x64.

- **Temporäre MCP-Sitzungen.** Für HTTP(S) und lokale Clients ohne verifiziertes Freigabeprofil lässt sich das Inaktivitätslimit auf 1 bis 60 Minuten einstellen. Der Standardwert beträgt 5 Minuten. OpenDAW speichert die Einstellung und wendet sie auch im HTTP(S)-Worker an.
- **MCP-Zugriffsping.** `mcp_access_ping` öffnet den Freigabedialog. Bei aktiver AI Bridge wählt OpenDAW die anfragende Sitzung aus. Die Rechte erteilt der Nutzer im Dialog. Ein lokaler STDIO-Client kann den Dialog auch bei ausgeschalteter AI Bridge öffnen.
- **VST3-Projektzustand und Audioexport.** Die Grenzen betragen 16 MiB je Plugin, 32 MiB Plugin-Zustand je Projekt und 80 MiB für die Projektdatei. Der Exportdialog zeigt Startfehler dauerhaft an und nennt bei Größenüberschreitungen die Spur, das Plugin, die erfasste Größe und das Limit.
- **MP3-Metadaten.** Der Export schreibt ID3v2.3 mit UTF-16-Textfeldern und einem eingebetteten JPEG-Frontcover mit 600 × 600 Pixeln. Das Originalcover bleibt im Projekt gespeichert.

### Installation

- **Windows x64.** Das Windows-Setup ist unsigniert. Windows kann beim Start eine Sicherheitswarnung anzeigen.
- **Ubuntu Linux x64.** Installiere das Paket mit `sudo apt install ./OpenDAW-1.0.0-Linux-x64.deb`.

### Quellcode

Der zugehörige Quellcode für beide Installer ist unter GNU AGPL-3.0-only verfügbar. Das Archiv enthält die Build- und Installationsskripte für Windows und Ubuntu.

[Quellcode v1.0.0 (ZIP)](https://github.com/alge2402/OpenDAW/archive/refs/tags/v1.0.0.zip) · [Build-Anleitung](https://github.com/alge2402/OpenDAW/blob/main/README.md#build)
