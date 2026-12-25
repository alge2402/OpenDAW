# OpenDAW 1.0.1 Schnellstart

[Handbuch](README.md) · [English](../en/quickstart.md)

## 1. Installieren und starten

Starte unter Windows den NSIS-Vollinstaller und wähle das Installationsverzeichnis. Unter Ubuntu installierst du das lokale DEB mit `sudo apt install ./OpenDAW-1.0.1-Linux-x86_64.deb`. Entpacke eine Portable-Ausgabe vollständig und verwende den mitgelieferten Starter. In OpenDAW öffnet **Hilfe → Benutzerhandbuch** die lokale HTML-Ausgabe.

## 2. Audio und Projekt vorbereiten

1. Wähle unter **Optionen → Audiogeräte** Backend, Ausgang, verfügbare Abtastrate und Puffer. Prüfe den Pegel am Gerät und im Mixer. Unter Ubuntu setzt hörbare Wiedergabe ein tatsächlich verfügbares Ausgabegerät voraus.
2. Lege über **Datei → Neuer Song** ein getrenntes Testprojekt an oder öffne eine Kopie eines vorhandenen Projekts. Für vorhandene Audiodateien lege eine Audiospur an und importiere die Datei. Für MIDI füge einen Clip hinzu und öffne seine Piano Roll.
3. Wähle auf der MIDI-Spur ein vorhandenes Instrument. SoundFonts werden mit Bank und Programm zugewiesen. Externe VST3-Plugins werden auf dem ausführenden Rechner installiert und gescannt.
4. Starte die Wiedergabe, halte an und speichere das Projekt. Teste ausgehend von IN den automatischen Stopp an OUT. Ist Loop aktiv, prüfe zuerst die gewünschte Loop- und Marker-Einstellung.

![Arranger mit MIDI-Clips](../assets/arranger.png)

## 3. Exportieren und verbinden

Wähle für den Stereoexport das gewünschte WAV-Format und den Bereich. Bei Cluster-Projekten rendere zuvor die benötigten Cluster-Spuren und warte auf einen aktuellen vollständigen Render. [Audioexport](10-audioexport.md) · [Windows-Linux-Cluster](11-cluster.md)

Für OpenCode aktiviere die lokale KI-/MCP-Bridge und verwende den mitgelieferten STDIO-Server. Lade die lokale OpenCode-Konfiguration neu und prüfe **/mcps** beziehungsweise `opencode mcp list`. Beginne mit `get_application_info`. Schreibzugriffe erfordern eine lokale Freigabe. [MCP und OpenCode](12-mcp-und-opencode.md) · [Multicore-DSP](19-dsp.md)
