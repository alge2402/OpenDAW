# 03 User interface

[Previous](02-getting-started.md) · [Contents](README.md) · [Next](04-projects.md) · [Deutsch](../de/03-benutzeroberflaeche.md)

## Finding your way around the main window

![Arranger with track headers and clips](../assets/arranger.png)

| Area | Purpose and controls |
| --- | --- |
| Arranger | Track headers on the left, the time ruler and markers at the top, and clips on the time grid. The playhead shows the playback position. Edit song clips directly in the classic workspace. |
| Navigation | **Cluster** opens host selection, and **Home** returns to the local context. **Instruments / SoundFonts** and **VST3** open their browsers. The context display identifies the host you are working on. |
| Transport | **Play**, **Stop**, and **Record**. Tempo and meter sit beside loop, IN/OUT, and the time display. **Follow on**, **Follow off**, and **Resume follow** control how the view moves during playback. |
| Mixer | Choose **View → Mixer** or **View → Arranger + Mixer**. Channels have faders, pan, mute/solo, and meters. Compact and expanded layouts are available. |
| Piano Roll | Double-click a MIDI clip or choose **MIDI → Open Piano Roll**. Grid, channel, and velocity controls sit beside the note grid. |
| Automation | Select a channel and choose **View → Edit Track Automation**. Master automation has its own View menu entry. |
| Options | **Audio Devices**, **MIDI**, **Language**, **AI / MCP and Cluster Preparation**, and **Cluster**. |
| Tools and Help | Tools include signal diagnostics, audio/MIDI analysis, and the SoundFont editor. **Help** includes system diagnostics and build information. |

**View → Workspace** offers Classic, Pattern, Groups, and Session. Pattern instances can share their source. Session clips can launch independently of the Arranger. Choose **Activate Arranger Playback** to return. **Mode** offers DAW, [Keyboard Performance and Keyboard Arranger](17-keyboard.md), and [DJ](18-dj.md). The editing workflows below use DAW mode.

## Keyboard shortcuts

| Shortcut | Context |
| --- | --- |
| Ctrl+N / O / S | New Song, Open, and Save in the local DAW context |
| Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z | Undo or redo |
| Ctrl+X / C / V / D | Cut, copy, paste clips at the playhead, or duplicate when the Arranger has focus |
| Delete or Backspace | Delete selected clips, notes, or automation points in the active area |
| Ctrl+A / Q | In the piano roll, select all notes or quantize the selection |
| Arrow keys / Shift+↑ or ↓ | Piano roll. Left/right moves by a grid step. Up/down transposes by a semitone, or by an octave with Shift. |

Shortcuts depend on focus. Use the visible controls when working in text fields, dialogs, or the remote view.

[Previous](02-getting-started.md) · [Contents](README.md) · [Next](04-projects.md) · [Deutsch](../de/03-benutzeroberflaeche.md)

## Automatic OUT stop

Enable automatic stop at the OUT marker in **Options**. Place IN and OUT in the Arranger and start before OUT. Transport stops at the marker. Check Loop and the active transport range if the playhead wraps earlier. The OUT-stop preference is independent of the WAV export range.
