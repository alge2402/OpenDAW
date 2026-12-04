# 13 Settings

[Previous](12-mcp-and-opencode.md) · [Contents](README.md) · [Next](14-troubleshooting.md) · [Deutsch](../de/13-einstellungen.md)

## Application settings

| Location | Setting and effect |
| --- | --- |
| **Options → Audio Devices…** | Choose the backend, input and output devices, channels, sample rate, and buffer. **Automatic** delegates rate or buffer selection to the device. Confirm with **Apply**. If audio breaks up, increase the buffer gradually. A larger buffer increases latency. |
| **Options → MIDI…** | Choose input devices, source, target track, and transposition. **MIDI 60 = C4** or **MIDI 60 = C3** changes the display label. Transposition changes the sounding pitch. **Panic** stops active live notes. |
| **Options → Language** | Choose a catalogue or open **Search all languages…**. OpenDAW ships 40 language catalogues. Choose the manual language in the [manual index](../README.md). |
| **Options → Cluster...** | Choose the role, LAN interface, port, and peer allowlist. Inspect pairing, worker state, and job status. [Cluster](11-cluster.md) |
| **Options → AI / MCP and Cluster Preparation…** | Enable the local bridge, inspect sessions, and grant or revoke permissions. [MCP and OpenCode](12-mcp-and-opencode.md) |
| **Help → System Diagnostics…** | Review devices, engine status, signal status, and local diagnostics. Check for personal data before sharing a support report. |

For audio recording, select the inputs you intend to use. The export dialog controls the file format independently of the current audio device. [Audio recording](09-audio-recording.md) · [Audio export](10-audio-export.md)

## Profiles and recovery

| Platform | Default location of the OpenDAW profile |
| --- | --- |
| Windows | `%APPDATA%\OpenDAW` |
| Linux | `$XDG_CONFIG_HOME/OpenDAW`, defaulting to `~/.config/OpenDAW` |

The profile can contain device preferences, local instrument data, permissions, and private cluster identities. Close OpenDAW before backing it up. Back up projects and their media from their own locations as well. Keep profile archives local to the host and keep its private key on that host.

When OpenDAW starts in a new profile, set up its audio devices and instrument sources. Verify cluster trust and configure MCP permissions again. Use the launcher supplied with the OpenDAW package for regular work. [Installation](01-installation.md)

[Previous](12-mcp-and-opencode.md) · [Contents](README.md) · [Next](14-troubleshooting.md) · [Deutsch](../de/13-einstellungen.md)
