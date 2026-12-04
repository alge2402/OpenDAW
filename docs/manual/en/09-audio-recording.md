# 09 Audio recording

[Previous](08-mixer-and-automation.md) · [Contents](README.md) · [Next](10-audio-export.md) · [Deutsch](../de/09-audioaufnahme.md)

## Recording an audio track

1. Open **Options → Audio Devices**. Choose a backend, an input and output device, and the inputs to open. Choose **Apply**. Start the engine if it is closed. Some backends require input and output on the same interface.
2. Create an **Audio Track** under **Tracks** and select its header. In the input field above the tracks, choose an active mono channel or stereo pair.
3. Arm the selected track using its arm control. Wait for **Aufnahme bereit** (ready to record). **Monitoring** sends the input to your output for listening.
4. Place the playhead, click **Record**, and watch the meter. End the take with **Stop**. Wait until the audio file has finished writing and the clip appears on the track.
5. Listen to the take and save the project. Keep the referenced audio file when moving or backing up the project.

> **Warning:** Software monitoring starts off. Use headphones when enabling monitoring for a microphone. Metering and recording work with monitoring off.

## Storage and common problems

For a saved project, OpenDAW writes new recordings to `<project name> Media/Recordings` beside the project file. With no project path, it uses `out/recordings` in the active profile. It writes WAV audio. Arranger loop playback is suspended during capture. The interface supports one active recording track, in mono or stereo. The **Record Audio (planned)** menu item is disabled. Use the arm control and the shared transport.

If the track does not become ready, check active inputs, the chosen channel, the target track, and the running engine. If a device disconnects or a write fails, check the status and whether the take was saved completely before continuing. See [Settings](13-settings.md) and [Troubleshooting](14-troubleshooting.md) for storage paths and diagnostics.

[Previous](08-mixer-and-automation.md) · [Contents](README.md) · [Next](10-audio-export.md) · [Deutsch](../de/09-audioaufnahme.md)
