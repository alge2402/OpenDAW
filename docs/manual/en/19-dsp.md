# 19 Multicore DSP and the performance monitor

[Contents](README.md) · [Deutsch](../de/19-dsp.md)

Open **View → DSP Performance Monitor** or click the DSP indicator in the main window. Compare the requested and applied mode with the effective worker count. Realtime playback and the independent offline renderer can use different settings.

| Mode | Behaviour |
| --- | --- |
| `SERIAL` | Processes the graph without parallel DSP workers. Use it as a troubleshooting baseline. |
| `AUTO` | OpenDAW selects a worker count from the process-visible CPU topology and graph. |
| `MANUAL` | The requested worker count is checked against the current limits. Serial inserts on one bus retain their signal order. |

1. Open DSP settings from the monitor. Select realtime or offline processing and check the worker limit. Stop transport before applying a change if activation has been deferred during playback.
2. On a project copy, watch deadline misses, device callback time, protection state, and dropped frames. Increase the device buffer gradually when audio cannot meet its deadline. Protection can reduce the effective worker count.
3. Compare `SERIAL`, another buffer size, or a controlled isolated plugin configuration. Offline export can succeed when realtime playback misses deadlines. A long individual insert chain gains little from extra workers because each insert depends on the one before it.

The Ubuntu QA VM exposed eight logical CPUs and reported a limit of six realtime and seven offline workers. On Windows QA, the native test with 64 submix inserts at 48 kHz, 2,048 frames, and MANUAL 4 dropped 1,024 frames and missed two worker deadlines. This workload has no realtime approval. The corresponding 65-second isolated run recorded no missed deadlines. [Validation and limitations](20-validation.md)

The [13 DSP tools](../reference/mcp-dsp.md) provide topology, settings, transitions, worker status, performance, and diagnostics. Changing settings requires local approval and the current DSP settings revision.
