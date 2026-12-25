# 10 Audio export

[Previous](09-audio-recording.md) · [Contents](README.md) · [Next](11-cluster.md) · [Deutsch](../DE/10-audioexport.md)

## Exporting a master mix or stems

![OpenDAW 1.0.1 audio export dialog](../assets/audio-export-en.png)

1. End active takes and open **File → Export Audio**.
2. Choose **Entire Song** or **Between IN and OUT**. Check the transport boundaries before exporting a range. The **Loop** control governs playback. The range in the export dialog governs the file.
3. Choose **Master Mix** for one summed file or **Separate Tracks (Stems)**. For stems, select the tracks and the processing option. Check mute, solo, and grouped tracks before starting.
4. Choose the format, rate, channel count, and PCM bit depth or MP3 quality. Set the **Additional Effect Tail** from 0 to 60 seconds. It adds time after the selected range for effects such as reverb to decay.
5. For VST3 plugins that need more processing time, enable **Render Near Real Time (Plugin Compatibility)**. It slows down the offline processing. Click **Export Audio...**. Select a filename for the master mix or a new destination folder for stems. Wait for completion and open the resulting file or stems.

| Format | Rate | Encoding |
| --- | --- | --- |
| WAV | 44.1 / 48 / 96 kHz | 16- or 24-bit PCM with TPDF dither, or 32-bit float |
| FLAC | 44.1 / 48 / 96 kHz | 16- or 24-bit PCM with TPDF dither. Compression is adjustable in the dialog. |
| MP3, when the LAME encoder is available | 44.1 / 48 kHz | CBR 128/192/256/320 kbit/s or VBR Q0–Q9. Stereo only. |

WAV and FLAC can be exported in mono or stereo. Stem processing can use dry tracks, track processing, or track and master processing per stem. Master processing per stem can produce different results when you sum the stems later if effects are nonlinear. WAV supports song information in the RIFF INFO block. FLAC and MP3 support song information and cover art. Choose an unused destination filename or folder to start the export.

## Cluster and offline export

**Live** returns PCM from the worker for playback. For cluster export, set the relevant cluster track to **Render**, click **Render** there, and wait for an up-to-date render. Later edits can invalidate it. Render again if needed. Then select master mix or stem export on the master. The rendered worker bus is an input to the final audio export. See the [cluster workflow](11-cluster.md).

[Previous](09-audio-recording.md) · [Contents](README.md) · [Next](11-cluster.md) · [Deutsch](../DE/10-audioexport.md)
