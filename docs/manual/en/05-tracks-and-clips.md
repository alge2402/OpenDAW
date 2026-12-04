# 05 Tracks and clips

[Previous](04-projects.md) · [Contents](README.md) · [Next](06-midi-and-piano-roll.md) · [Deutsch](../de/05-spuren-und-clips.md)

## Track types

| Track | Purpose |
| --- | --- |
| MIDI | Holds clips with notes and MIDI events. Its internal sound source, SoundFont, sampler, or VST3 instrument generates audio. |
| Audio | Holds imported or recorded audio clips. Each clip references a range in an audio file. |
| Submix | Combines assigned tracks and routes them through a group channel to the master. Use **Tracks → Create submix group** and the assignment in the track header. |
| Cluster | Represents a worker return on the master or acts as a linked bus. Choosing the host and linking the bus are separate actions. [Cluster](11-cluster.md) |

The master output is a separate mixer channel for processing the summed signal.

## Editing clips

1. Double-click an empty MIDI lane to create a one-bar clip at the clicked grid position. **Clips → Create MIDI Clip** places a clip at the start of the visible timeline.
2. For audio, select a suitable audio track and use the import command in **Audio**, or drop a supported file on a suitable track. The file import covers WAV, RF64, FLAC, OGG/Vorbis, MP3, and the AIFF family. Use [Audio recording](09-audio-recording.md) for your own takes.
3. Drag the clip body to move it. Vertical moves require compatible tracks. Hold **Alt** while dragging to bypass snapping. Drag an edge to shorten or extend the visible range. Left trimming changes the starting offset into the source.
4. **Ctrl-click** adds or removes an item from the selection. **Shift-click** selects a range. Use **Ctrl+C** then **Ctrl+V** to paste at the playhead, **Ctrl+D** to duplicate, and **Delete** to remove the selection. The context menu helps select overlapping clips.
5. Use the linking command in **Clips** for pattern instances that share a source. **Make Independent** gives you a separately editable instance.

## Transport, tempo, and repeat playback

Place the playhead in the ruler. Use **IN = position** and **OUT = position** to set the boundaries, and **Loop** to turn repeat playback on. **Selection = Region** uses a suitable clip selection. The start must precede the end. Bar:Beat:Tick uses 960 PPQ. Base tempo accepts 20 to 400 BPM. When a tempo map is active, the transport displays the tempo at the playhead and locks base tempo entry.

[Previous](04-projects.md) · [Contents](README.md) · [Next](06-midi-and-piano-roll.md) · [Deutsch](../de/05-spuren-und-clips.md)
