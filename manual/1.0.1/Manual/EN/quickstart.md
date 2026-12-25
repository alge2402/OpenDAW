# OpenDAW 1.0.1 Quickstart

[Manual](README.md) · [Deutsch](../DE/quickstart.md)

## 1. Install and start

Run the Windows NSIS setup and choose an installation directory. On Ubuntu, install the local DEB with `sudo apt install ./OpenDAW-1.0.1-Linux-x86_64.deb`. Extract a portable edition completely and run the included launcher. **Help → User Manual** opens the local HTML manual.

## 2. Prepare audio and a project

1. Under **Options → Audio Devices**, select the backend, output, a supported sample rate, and the buffer. Check the device and mixer meters. Audible playback on Ubuntu requires an available output device.
2. Create a test project through **File → New Song**, or open a copy of an existing project. To use an existing audio file, add an audio track and import it. For MIDI, add a clip and open its Piano Roll.
3. Choose an available instrument for the MIDI track. Select the bank and program for a SoundFont. Install and scan external VST3 plugins on the host that runs them.
4. Start and stop transport, then save the project. Test automatic stop at the OUT marker from IN. If Loop is enabled, first check the selected loop and marker settings.

![Arranger with MIDI clips](../assets/arranger.png)

## 3. Export and connect

Select your WAV format and export range for a stereo mix. In a cluster project, render the cluster tracks first and check that their renders are current and complete. [Audio export](10-audio-export.md) · [Windows-Linux cluster](11-cluster.md)

To connect OpenCode, enable the local AI/MCP bridge and use the bundled STDIO server. Reload the local OpenCode configuration and check **/mcps** or `opencode mcp list`. Start with `get_application_info`. Write requests require local authorization. [MCP and OpenCode](12-mcp-and-opencode.md) · [Multicore DSP](19-dsp.md)
