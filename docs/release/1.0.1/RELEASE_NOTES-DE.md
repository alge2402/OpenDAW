# OpenDAW 1.0.1 Final

OpenDAW ist eine digitale Audio-Workstation für Windows 11 x64 und Ubuntu 24.04 LTS x86_64. Version 1.0.1 erweitert die lokale DSP-Verarbeitung, den VST3-Host, die Transportsteuerung, den Sampler sowie MCP.

- Lokale DSP-Worker, abhängigkeitsbasierte Verarbeitung und getrennte DSP-Einstellungen für Wiedergabe und Export. SERIAL, AUTO und MANUAL sind über Dialog oder MCP verfügbar.
- Automatischer OUT-Stopp und zentrale Bereinigung gehaltener MIDI-Noten. Änderungen an VST3-Scanner-Timeouts, Prozesslebenszyklus, Zustand und Pfadauflösung. Geeignete lokale Slots unterstützen isolierte Verarbeitung.
- Sampleindex und Browser, zusätzliche Sampler- und SoundFont-Befehle, Projektformat 35 und erweiterte Projektverwaltung.
- 461 registrierte MCP-Werkzeuge, darunter 13 für DSP. OpenCode-CLI unter Windows und Ubuntu geprüft.
- Zweisprachige Handbücher, Schnellstarts und MCP-Referenzen als HTML, Markdown und PDF.

## Installation und Update

Wähle unter Windows zwischen NSIS-Setup, NSIS-Update und Portable-ZIP. Unter Ubuntu stehen Voll- und Update-DEB mit identischem Inhalt (1.0.1-1) und ein Portable-TAR.GZ bereit. Das Update wurde von 1.0.0, einem älteren 1.0.1-Build und RC1 getestet. Die vorliegenden Windows-Installer und Ubuntu-DEBs sind unsigniert. Prüfe den Hash des Downloads und sichere Projekte, Medien und Profil vor dem Update.

## Abnahme und Grenzen

Sechs Build-Konfigurationen erfolgreich. Regression nach Wiederholung: Windows Release 1.831/1.839, Windows Debug 1.833/1.839, Ubuntu GCC Release 1.690/1.696. Persönliche Abnahme am physischen Windows-/Ubuntu-Cluster: 20/20 PASS. Der direkt bidirektionale VM-Lauf ist blockiert. Die vollständige Desktop-MCP-Abnahme, physischer Linux-Audiotest auf der QA-VM sowie eine flächendeckende VST3-, DPI- und Treiberabnahme stehen aus. Große native Submix- und Insert-Konfigurationen können Fristen überschreiten. Vor dem Cluster-WAV-Export die Cluster-Spuren rendern und aktuelle Render im Master abwarten.

[Projektseite](https://alge2402.github.io/OpenDAW/de/) · [OpenDAW 1.0.0](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.0)
