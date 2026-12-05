# 17 Keyboard Performance and Keyboard Arranger

[Previous](16-mcp-server.md) · [Contents](README.md) · [Next](18-dj.md) · [Deutsch](../de/17-keyboard.md)

**Keyboard Performance** routes what you play to instrument zones. **Keyboard Arranger** adds automatic accompaniment that follows the chords it detects. Both are available from the **Mode** menu.

## Play an instrument live

1. Open **Mode → Keyboard Performance** and select your keyboard’s MIDI input. If your controller offers several ports, choose the one that sends notes from the keys. Use the on-screen keyboard to play without hardware.
2. Click **+ Zone**. Each zone controls its own MIDI track. You can set up to four zones.
3. Select the zone and load an instrument through **SoundFont / Presets**, **Sampler**, or **VST3**. Check that the instrument is ready and play a note.
4. Set the zone’s volume and pan. Each zone also has settings for note range, octave, semitone transposition, velocity response, and MIDI channels.

## Splits and layers

| Goal | Setting |
| --- | --- |
| Bass on the left and piano on the right | Add two zones. Select **Learn Split** and play the first note of the upper zone. |
| Piano and strings on the same keys | Give the zones overlapping note ranges. A key in the shared range triggers both instruments. |
| Trigger a zone with a harder strike | Raise the zone’s minimum velocity. Use the velocity curve to adjust its response. |

The ranges include both endpoints. OpenDAW checks the input range before applying transposition. **Panic** releases stuck live notes and sustain.

## Save or record a performance

Use **Save** in the performance panel to create a performance preset. It stores the zones and their instrument configuration. The preset references external SoundFonts and samples. To record onto an instrument track, select its zone and click **Arm Zone**. Then start MIDI recording from the transport. [MIDI and piano roll](06-midi-and-piano-roll.md)

## Play with automatic accompaniment

1. Select **Mode → Keyboard Arranger** and load a style. Check the accompaniment instruments and track levels.
2. Set the left-hand chord range. Play a C major triad in that range and check the detected chord. The right hand plays through the performance zones.
3. Start the accompaniment directly or arm **Sync Start**. With **Sync Start**, the accompaniment begins when you play a new valid chord.
4. Select **Main A–D**, **Intro**, **Fill**, **Break**, or **Ending**. Section changes take effect at musical boundaries. Accompaniment runs in 4/4 and follows the song tempo.

## Commit accompaniment to MIDI clips

Turn off the song loop. Click **Record Performance**, play your take, and select **Stop Recording**. Click **Commit to MIDI Clips** to write the take onto the corresponding DAW tracks. Switch to **DAW** to continue editing the clips. To record again, select **Discard Take** before committing.

[Previous](16-mcp-server.md) · [Contents](README.md) · [Next](18-dj.md) · [Deutsch](../de/17-keyboard.md)
