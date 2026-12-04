# 14 Troubleshooting

[Previous](13-settings.md) · [Contents](README.md) · [Next](15-reference.md) · [Deutsch](../de/14-fehlerbehebung.md)

## Audio, MIDI, and project problems

| Symptom | Diagnostic steps |
| --- | --- |
| No sound | Check **Options → Audio Devices…**, the running engine, backend, output channels, and operation status. Play the clip and follow the meters from track through submix to master. Check mute and solo. |
| Instrument does not respond | Check the assignment, MIDI channel, target track, diagnostics mode, and input activity. For VST3, check the scan and availability on the host that runs the plugin. |
| Different octave number in the plugin | Compare the MIDI note number. For sounding differences, check track and instrument transposition. For keyswitches, check channel, timing, and the instrument mapping. |
| Empty recording | Check arm, input source, channel, meter, and transport. **Stop** finalizes the take. For audio, check free disk space and the media path. |
| Clicks or interrupted audio | Check sample rate, buffer, device changes, and dropouts in **System Diagnostics…**. Try a larger buffer. A Bluetooth hands-free profile can change the active device and sound quality. |
| Project or plugin sounds different after reopening | Check file references, the available VST3 version, and SoundFont bank/program. Open a copy in OpenDAW 1.0.0. Earlier builds may reject newer project formats. |
| Export incomplete or silent | Check IN/OUT versus **Entire song**, tail, channels, mute/solo, selected stems, destination, and free space. For cluster tracks, check for a current render. If MP3 encoding is unavailable, choose WAV or FLAC. |

[Audio recording](09-audio-recording.md) · [MIDI and piano roll](06-midi-and-piano-roll.md) · [Instruments and plugins](07-instruments-and-plugins.md) · [Audio export](10-audio-export.md)

## Cluster and MCP

| Symptom | Diagnostic steps |
| --- | --- |
| Host offline or TLS connection failed | At both ends, check the physical LAN interface, route, port, allowlist, and narrowly scoped operating system rules. Verify the fingerprint independently. |
| Host connected but worker audio is missing | Check track linking, synchronization, the worker bus, the instrument, and **Live** on the master. After reconnecting, wait for the full state to return. |
| OpenCode is connected but the DAW is unavailable | Check that the bridge is active and both run as the same user. Check the IPC suffix and on Linux `XDG_RUNTIME_DIR`. With HTTPS, test the gateway connection first, then inspect the cluster and target host separately. |
| HTTPS failed | For **401**, verify how each process gets the token. For **403**, check the Host header and Origin. For TLS errors, check the certificate chain and SAN. Keep tokens and private keys out of diagnostics. |
| Mutation denied | Check the intended session, transport mode, DAW permission group, target host, and pending individual approval. If revision information is stale, read the current state first. |

[Cluster](11-cluster.md) · [MCP and OpenCode](12-mcp-and-opencode.md)

## What to include in a reproducible report

Open **Help → About OpenDAW** for the exact build and **Help → System Diagnostics…** for device and engine state. Record the operating system, package format, backend, sample rate, buffer, and short reproduction steps. For cluster problems, include roles, TLS and linking status, and the relevant job state. Share only a sanitized sample project, logs, or images. Check them for personal paths, credentials, and private keys.

[Previous](13-settings.md) · [Contents](README.md) · [Next](15-reference.md) · [Deutsch](../de/14-fehlerbehebung.md)
