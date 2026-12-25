# 06 MIDI and piano roll

[Previous](05-tracks-and-clips.md) · [Contents](README.md) · [Next](07-instruments-and-plugins.md) · [Deutsch](../DE/06-midi-und-pianoroll.md)

## Notes and events

![Piano roll from OpenDAW 1.0.1 QA project](../assets/piano-roll.png)

Select a MIDI clip and open the piano roll. Click the empty grid to create a note of the grid length at the current velocity. Drag the body to move a note and its right edge to change the length. Shift-drag in an empty area to draw a selection box. **Velocity** ranges from 1 to 127 and applies to selected or newly created notes. Drag values in the lower velocity lane. Each note has a MIDI channel. Use **Q** to quantize the selection and listen to transitions in a loop. The controller view edits supported MIDI events.

## MIDI input and recording

1. Open **Options → MIDI**. Choose the hardware MIDI input or the virtual keyboard as the recording source. Select a MIDI track in the target control.
2. Load an audible instrument. If you use the MIDI monitor, make sure **Nur Diagnose: kein Instrument / keine Aufnahme** (diagnostics only) is off when you want to play an instrument or record.
3. Select and arm the target track in the Arranger. Place the playhead and click **Record**.
4. Play the notes and end the take with **Stop**. The take appears as a MIDI clip. Open it in the piano roll to check it. Changing devices can be locked during a take.
5. If notes stick, use **Panic** in the MIDI window. It stops active live notes. Check the input and recording state before starting another take.

OpenDAW routes MIDI to internal instruments, plugins, and the cluster path, and exports SMF. The MIDI dialog has no per-track external hardware MIDI output assignment.

## Octave labels, transposition, and keyswitches

**MIDI note 60** is the reliable reference. OpenDAW can display it as **C4** (default) or **C3**. The preference preserves note numbers, saved notes, MIDI files, and sounding pitch. A plugin may label the same note differently. Compare the MIDI number. Track and plugin transposition change sounding pitch, and their offsets can add together.

A keyswitch is a note that a particular instrument interprets as an articulation change on its MIDI channel. Draw the number specified by the instrument shortly before the musical note and check the result in playback. OpenDAW uses its standard MIDI note path for this. Its interface has no generic articulation mapping for arbitrary plugins.

## MIDI files

Import with **File → Import MIDI File**. MIDI Song Information helps you check tracks, channels, tempo changes, and time signature changes. A MIDI file contains no recorded audio. Assign sounds after import when required. **Export SMF Type 0** writes one combined MIDI track. **Export SMF Type 1** writes multiple tracks to the file.

[Previous](05-tracks-and-clips.md) · [Contents](README.md) · [Next](07-instruments-and-plugins.md) · [Deutsch](../DE/06-midi-und-pianoroll.md)
