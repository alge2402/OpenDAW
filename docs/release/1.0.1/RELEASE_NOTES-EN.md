# OpenDAW 1.0.1 Final

OpenDAW is a digital audio workstation for Windows 11 x64 and Ubuntu 24.04 LTS x86_64. Version 1.0.1 expands local DSP, VST3 hosting, the transport, sampling and MCP.

- Persistent local DSP workers, dependency-based scheduling, and independent playback and export settings. SERIAL, AUTO and MANUAL are available in the settings dialogue or through MCP.
- Automatic OUT stop and centralized cleanup of held MIDI notes. Improved VST3 scanner timeout handling, lifecycle, state and path resolution. Eligible local slots support isolated processing.
- A sample index and browser, additional sampler and SoundFont commands, project format 35, and expanded project management.
- 461 registered MCP tools, including 13 DSP tools. OpenCode CLI tested on Windows and Ubuntu.
- German and English manuals, quickstarts and MCP references in HTML, Markdown and PDF.

## Installation and updates

Windows offers NSIS setup, NSIS update and a portable ZIP. Ubuntu offers full and update DEBs with identical contents (1.0.1-1) and a portable TAR.GZ. Updates were tested from 1.0.0, an older 1.0.1 build and 1.0.1 RC1. The existing Windows installers and Ubuntu DEBs are unsigned. Verify the SHA-256 digest and back up your projects, media and profile before updating.

## Validation and limits

Six successful build configurations. Confirmed regressions: Windows Release 1,831/1,839, Windows Debug 1,833/1,839 and Ubuntu GCC Release 1,690/1,696. Physical Windows/Ubuntu cluster acceptance: 20/20 PASS. Bidirectional VM acceptance is blocked. Full desktop MCP and physical Linux audio acceptance on the QA VM remain open, as does broad coverage across VST3 plugins, DPI settings and drivers. Large native submix and insert configurations can miss deadlines. Render cluster tracks and confirm the current renders on the master before WAV export.

[Project website](https://alge2402.github.io/OpenDAW/) · [OpenDAW 1.0.0](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.0)
