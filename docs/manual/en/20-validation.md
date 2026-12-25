# 20 Validation and limitations in 1.0.1

[Contents](README.md) · [Deutsch](../de/20-validation.md)

- **Personal acceptance.** The user confirmed 20 of 20 checks with a Windows master and a physical Ubuntu worker. These included live audio, automatic OUT stop, rendering, WAV export after rendering, and full project recovery after restarting.
- **Technical cluster testing.** The lab topology prevented the direct bidirectional VM test. Personal acceptance covers the tested workflow. It does not provide realtime or load guarantees.
- **Audio and third-party products.** Physical Linux audio is untested. The native 64-insert load triggered protection and dropped frames. Available drivers and compatible VST3 classes depend on the host. Third-party plugins and Windows DPI combinations have partial coverage. [Multicore DSP](19-dsp.md)
- **MCP clients.** OpenCode CLI connectivity was verified on Windows and Ubuntu. Independent end-to-end coverage remains open for OpenCode Desktop and ChatGPT Desktop. Local session and write authorization applies to supported clients.
- **Regression.** Open findings include the cluster mixer, live reconnection, and time-dependent Linux Debug sampler checks. The release regression report records the affected configurations and evidence.

For the accepted cluster WAV workflow, refresh the render of every cluster track in the mix before exporting. [Cluster workflow](11-cluster.md) · [Audio export](10-audio-export.md)
