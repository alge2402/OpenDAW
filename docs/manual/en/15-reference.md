# 15 Reference

[Previous](14-troubleshooting.md) · [Contents](README.md) · [Next](16-mcp-server.md) · [Deutsch](../de/15-referenz.md)

## File formats and executables

| Format or file | Use |
| --- | --- |
| `.opendaw` | Song project. OpenDAW writes up to format 33. [Projects](04-projects.md) |
| `.mid`, `.midi` | Standard MIDI file for notes, controllers, and timing. Import and export of types 0 and 1. [MIDI](06-midi-and-piano-roll.md) |
| `.sf2`, `.sf3` | SoundFont instruments and banks. [Instruments](07-instruments-and-plugins.md) |
| `.vst3` | Installed VST3 bundle for the host's operating system and architecture. [Plugins](07-instruments-and-plugins.md) |
| `.wav`, `.flac`, `.mp3` | Export formats with their respective channel, rate, and bit depth choices. [Audio export](10-audio-export.md) |
| `.json` | Public cluster pairing card when exported from the pairing dialog. Also the OpenCode configuration format. [Cluster](11-cluster.md) · [MCP](12-mcp-and-opencode.md) |
| `OpenDAW-MCP-Server` or `OpenDAW-MCP-Server.exe` | Separate process for stdio or the TLS gateway. [MCP](12-mcp-and-opencode.md) |

## Terms

| Term | Meaning |
| --- | --- |
| Arranger, playhead | The sequence of tracks and clips over time, with a marker at the current playback position. |
| PCM | Digital audio sample values. In Live mode the cluster sends PCM from worker to master. |
| PPQ | Ticks per quarter note. Each tick describes a position on the musical grid. |
| Velocity, keyswitch | How hard a MIDI note is played. A keyswitch is a note that a particular instrument treats as a change of articulation. |
| SMF | Standard MIDI File. Type 0 uses one MIDI track and type 1 uses multiple tracks in the file. |
| SoundFont, bank, program | Instrument data with samples and presets. Bank and program identify a preset. |
| Submix, stem | A submix combines multiple tracks in a bus. A stem is a separately exported audio file. |
| VST3 | Interface for instruments and effects. OpenDAW loads a plugin built for its platform. |
| Master, worker, peer | The master coordinates the project. The worker processes its part. A connected counterpart is a peer. |
| TLS, SHA-256, CIDR | TLS secures the connection. SHA-256 supplies the certificate fingerprint. A CIDR of `/32` identifies one IPv4 address. |
| MCP, stdio, IPC | Model Context Protocol, local input/output streams of the server process, and local inter-process communication between the server and DAW. |
| Bridge epoch, revision | Values that tie a request to the running instance and the project state it has read. Use current values from the target host. |

## Further references

- [All 419 MCP tools and input schemas](../reference/README.md)
- [OpenCode configuration examples](12-mcp-and-opencode.md)
- [Keyboard shortcuts and interface areas](03-user-interface.md)
- [Screenshots and their sources](../assets/README.md)

[Previous](14-troubleshooting.md) · [Contents](README.md) · [Next](16-mcp-server.md) · [Deutsch](../de/15-referenz.md)
