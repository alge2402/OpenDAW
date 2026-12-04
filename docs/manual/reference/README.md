# MCP-Werkzeugreferenz / MCP tool reference

[Deutsch](../de/12-mcp-und-opencode.md) · [English](../en/12-mcp-and-opencode.md)

Der Entwicklungsserver meldet über `tools/list` 419 Definitionen. Die JSON-Datei enthält die
vollständigen Eingabeschemas einschließlich Struktur, Pflichtfeldern, Grenzen und Annotationen.
Für vier aus Kompatibilitätsgründen gelistete Light-Guide-Werkzeuge meldet OpenDAW
`not_supported`. Die Gruppen entsprechen der Werkzeugsuche. Die Rechte für einen
Aufruf können von den Argumenten, dem Ziel und der lokalen Freigabe abhängen.

The development server returns 419 definitions through `tools/list`. The JSON file contains
the full input schemas, including structure, required fields, limits, and annotations.
OpenDAW returns `not_supported` for four light-guide tools retained for compatibility.
The categories follow tool search. Call permissions can depend on arguments,
the target, and local authorization.

[Alle Schemas / All schemas (JSON)](tools.json)

| Kategorie / Category | Werkzeuge / Tools |
| --- | ---: |
| [Spuren und Transport / Tracks and transport](mcp-tracks.md) | 135 |
| [MIDI und Clips / MIDI and clips](mcp-midi.md) | 65 |
| [Mixer und Automation / Mixer and automation](mcp-mixer.md) | 37 |
| [Instrumente und Plugins / Instruments and plugins](mcp-instruments.md) | 58 |
| [Cluster und Hosts / Cluster and hosts](mcp-cluster.md) | 22 |
| [Projekte und Dateien / Projects and files](mcp-files.md) | 102 |
| **Gesamt / Total** | **419** |

## OpenCode-Beispiele / OpenCode examples

- [stdio Windows](opencode-stdio-windows.json)
- [stdio Linux](opencode-stdio-linux.json)
- [HTTPS am Windows-Gateway / HTTPS on the Windows gateway](opencode-https-windows.json)
