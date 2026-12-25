# OpenDAW · Changelog

## 1.0.1 Final · Veröffentlichung ausstehend / Publication pending

### Deutsch

- **Neu:** lokale Multicore-DSP-Modi, Worker-Pool, DSP-Dialog und Monitor, automatische OUT-Stoppfunktion, Sampleindex und -browser, optionale isolierte VST3-Verarbeitung.
- **Erweitert:** getrennte DSP-Einstellungen für Wiedergabe und Export, 461 MCP-Werkzeuge, Sampler- und SoundFont-Steuerung, Projektverwaltung sowie Master-/Worker-Wiederverbindung.
- **Korrigiert:** zentraler MIDI-Stopp, Loop- und Positionsgrenzen, Scanner-Timeouts, kontrollierte Prozessbereinigung, VST3-Zustand und Pfadauflösung beim Offline-Export.
- **Kompatibilität:** Projektformat 35 liest Formate 1–35. Updates aus 1.0.0, älteren 1.0.1-Builds und RC1 geprüft. Windows mit NSIS, Ubuntu 24.04 LTS mit DEB 1.0.1-1. Je eine Portable-Version.
- **Bekannte Einschränkungen:** native DSP-Lastgrenzen, offene Regressionen, Drittanbieter-Plugins und Treiber abhängig vom Host, vollständige Desktop-MCP-Abnahme und bidirektionaler VM-Clusterlauf ausstehend. Cluster-Spuren vor dem WAV-Export rendern. Installationspakete unsigniert.

### English

- **New:** local multicore DSP, worker pool, DSP settings and monitor, automatic OUT stop, sample index and browser, and optional isolated VST3 processing.
- **Expanded:** independent playback and export DSP settings, 461 MCP tools, sampler and SoundFont control, project operations and master/worker reconnection.
- **Fixed:** centralized MIDI stop, loop and position boundaries, scanner timeouts, process cleanup, VST3 state and offline export path resolution.
- **Compatibility:** project format 35 reads formats 1–35. Updates verified from 1.0.0, older 1.0.1 builds and RC1. Windows uses NSIS and Ubuntu 24.04 LTS uses DEB 1.0.1-1. Portable builds for both platforms.
- **Known issues:** native DSP load limits, remaining regressions and host-dependent plugin/driver coverage. Desktop MCP and bidirectional VM cluster acceptance remain pending. Render cluster tracks before WAV export. Installers are unsigned.

## 1.0.0 Final · 2026-12-04 UTC

C3.12-Basis für Windows und Ubuntu. Die Version veröffentlichte zeitbegrenzte MCP-Sitzungen, Zugriffsping, VST3-Status-/Exportgrenzen und MP3-Metadaten. C3.12 baseline for Windows and Ubuntu. The release covered temporary MCP sessions, access ping, VST3 state/export limits and MP3 metadata.

[Originalrelease / Original release](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.0)
