# 14 Fehlerbehebung

[Zurück](13-einstellungen.md) · [Inhaltsverzeichnis](README.md) · [Weiter](15-referenz.md) · [English](../en/14-troubleshooting.md)

## Probleme mit Audio, MIDI und Projekten

| Symptom | Schritte zur Diagnose |
| --- | --- |
| Kein Ton | Prüfe **Optionen → Audiogeräte...**, laufende Engine, Backend, Ausgabekanäle und Aktionsstatus. Spiele den Clip ab und folge den Pegelanzeigen von der Spur über Submix bis zur Summe. Kontrolliere Mute und Solo. |
| Instrument reagiert nicht | Prüfe Zuweisung und MIDI-Kanal, MIDI-Zielspur, Diagnosemodus und die Eingangsaktivität. Bei VST3 prüfe den Scan und die Verfügbarkeit auf dem Host, der das Instrument ausführt. |
| Andere Oktavnummer im Plugin | Vergleiche die MIDI-Notennummer. Prüfe für klingende Abweichungen die Transposition an Spur und Instrument. Bei Keyswitches kontrolliere Kanal, Timing und Instrument-Mapping. |
| Aufnahme bleibt leer | Prüfe Arm, Eingangsquelle, Kanal, Pegel und Transport. **Stop** schreibt den Take fertig. Bei Audioaufnahme prüfe freien Speicher und den Medienpfad. |
| Knackser oder stockender Ton | Prüfe Sample-Rate, Puffer, Gerätewechsel und Aussetzer in **Systemdiagnose...**. Teste eine größere Puffergröße. Bei Bluetooth kann das Freisprechprofil Gerät und Qualität ändern. |
| Projekt oder Plugin klingt anders nach dem Öffnen | Prüfe Dateiverweise, verfügbare VST3-Version und SoundFont-Bank/Programm. Öffne eine Kopie in OpenDAW 1.0.0. Frühere Builds können neue Projektformate ablehnen. |
| Export unvollständig oder stumm | Prüfe IN/OUT gegen **Gesamter Song**, Nachlauf, Kanalzahl, Mute/Solo, ausgewählte Stems, Exportziel und freien Speicher. Bei Cluster-Spuren prüfe einen aktuellen Render. Bei fehlendem MP3-Encoder verwende WAV oder FLAC. |

[Audioaufnahme](09-audioaufnahme.md) · [MIDI und Piano Roll](06-midi-und-pianoroll.md) · [Instrumente und Plugins](07-instrumente-und-plugins.md) · [Audioexport](10-audioexport.md)

## Cluster und MCP

| Symptom | Schritte zur Diagnose |
| --- | --- |
| Host offline oder TLS-Verbindung fehlgeschlagen | Prüfe an beiden Enden physische LAN-Schnittstelle, Route, Port, Allowlist und eng begrenzte Betriebssystem-Regeln. Vergleiche den Fingerabdruck unabhängig. |
| Host verbunden, aber Worker liefert keinen Ton | Prüfe Kopplung, Synchronisierung, Worker-Bus, Instrument und **Live** auf dem Master. Warte nach **Wiederverbinden** auf einen vollständigen Zustand. |
| OpenCode ist verbunden, aber die DAW antwortet nicht | Prüfe aktive Bridge, denselben Benutzer, das IPC-Suffix und unter Linux `XDG_RUNTIME_DIR`. Bei HTTPS zuerst die Gateway-Verbindung testen, danach Cluster und Zielhost getrennt prüfen. |
| HTTPS fehlgeschlagen | Bei **401** vergleiche die Token-Bereitstellung für die Prozesse. Bei **403** prüfe Host-Header und Origin. Bei Zertifikatsfehlern prüfe Kette und SAN. Gib weder Token noch Schlüssel in Diagnoseausgaben aus. |
| Änderungsauftrag verweigert | Prüfe die richtige Sitzung, den Transportmodus, die DAW-Berechtigungsgruppe, Zielhost und die angezeigte Einzelgenehmigung. Bei veralteten Revisionen zuerst den aktuellen Zustand lesen. |

[Cluster](11-cluster.md) · [MCP und OpenCode](12-mcp-und-opencode.md)

## Angaben für eine reproduzierbare Fehlermeldung

Öffne **Hilfe → Über OpenDAW** für die genaue Version und **Hilfe → Systemdiagnose...** für Audiogeräte und Engine-Status. Halte Betriebssystem, Paketformat, Backend, Sample-Rate, Puffer und kurze Reproduktionsschritte fest. Bei Clusterfehlern ergänze die Rollen, ob TLS und Kopplung erfolgreich sind, und den betroffenen Jobstatus. Teile für die Reproduktion nur ein bereinigtes Projekt, bereinigte Protokolle oder Bilder. Prüfe darin persönliche Pfade, geheime Daten und private Schlüssel.

[Zurück](13-einstellungen.md) · [Inhaltsverzeichnis](README.md) · [Weiter](15-referenz.md) · [English](../en/14-troubleshooting.md)
