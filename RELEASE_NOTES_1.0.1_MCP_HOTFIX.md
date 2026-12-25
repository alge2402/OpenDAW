# OpenDAW 1.0.1 – MCP- und VST3-Host-Hotfix

Die Produktversion bleibt 1.0.1. Die Build-Revision steht in `BUILD_INFO.json`. Das Windows-Update ist für eine bestehende 1.0.1-Installation vorgesehen.

- OpenDAW aktualisiert den Audioplan auch während einer VST3-Vorabprüfung. Bereits vorbereitete Plugin-Instanzen bleiben bei Noten-, Clip- und Automationsänderungen erhalten.
- Fehlgeschlagene Slots behalten ihren Zustand und ihre Zuweisung. Der MCP-Befehl `retry_plugin_slot` startet bei Bedarf einen neuen Versuch für einen ausgewählten Slot. `get_track` liefert Status, Phase und Operation-ID.
- Sampler, Sample-Browser, Audioimport und SoundFont-Editor verwenden denselben lesenden Bibliothekszugriff. Für das Speichern und Exportieren gelten die bestehenden Schreibfreigaben.
- MCP-Datei- und Sampleroperationen melden Fortschritt und einen eigenen Timeout-Status. Schreibvorgänge können bis zum Beginn der Veröffentlichung abgebrochen werden.

## English

The product version remains 1.0.1. The build revision is recorded in `BUILD_INFO.json`. The Windows updater targets an existing 1.0.1 installation.

- OpenDAW publishes audio plans while VST3 preflight is running. Existing plugin instances survive note, clip and automation changes.
- Failed slots retain their state and assignment. Use `retry_plugin_slot` for an explicit retry and `get_track` for its status, phase and operation ID.
- The sampler, sample browser, audio importer and SoundFont editor share read access to approved libraries. Existing write grants govern saves and exports.
- MCP file and sampler operations report progress and an explicit timeout outcome. Writes can be cancelled until publication begins.
