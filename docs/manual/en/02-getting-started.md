# 02 Getting started

[Previous](01-installation.md) · [Contents](README.md) · [Next](03-user-interface.md) · [Deutsch](../de/02-erste-schritte.md)

## Make a melody and export a WAV

This example makes a MIDI clip containing a drawn C-major phrase. The built-in sine instrument is enough for the first check.

1. Open OpenDAW using your [package launcher](01-installation.md). Choose **File → New Song**, then **Single-Host**. If prompted about unsaved changes, decide whether to save them first.
2. Open **Options → Audio Devices**. Choose a backend, an output device, and a stereo pair. Select an available sample rate and buffer size. Choose **Apply**. If the engine is closed, choose **Start Engine**.
3. Choose **Tracks → Create MIDI Track** and select the new track header.
4. Open **Plugins → Instruments / SoundFonts**. Select the new MIDI track as the target and use **Sinus-Fallback** (sine fallback). You can also load your own SF2/SF3, select a preset, and use **Instrument zuweisen** (assign instrument). Close the window.
5. Double-click in the empty MIDI lane at the start of bar 1. This creates a one-bar clip. Double-click the clip to open the **Piano Roll**.
6. Choose a suitable grid. In bar 1, click at the four beats to enter MIDI notes **60, 64, 67, 72** in order. With the default labels these are C4, E4, G4, and C5. Drag the right edge of a note to change its duration. **Velocity** controls how strongly a note is played.
7. Click the start of bar 1 in the time ruler. Click **Play** on the transport bar. Watch the meter in the mixer. Click **Stop** when the phrase has played.
8. Choose **File → Save** or **Ctrl+S**. Save `First-Melody.opendaw` in a writable working folder.
9. Choose **File → Export Audio**. Select **Entire Song**, **Master Mix**, **WAV**, **48,000 Hz**, **Stereo**, and **24-Bit PCM / TPDF**. Set the tail to 0 seconds.
10. Click **Export Audio...**, choose `First-Melody.wav` in the working folder, and wait for completion. Open the WAV in a player and listen for the phrase.

The `.opendaw` remains editable. The WAV contains the rendered audio. If you hear silence, check the [signal path](14-troubleshooting.md).

[Previous](01-installation.md) · [Contents](README.md) · [Next](03-user-interface.md) · [Deutsch](../de/02-erste-schritte.md)
