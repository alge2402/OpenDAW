# OpenDAW 1.0.1 · Entwicklungsstand

Windows-Hotfix 2 behebt den Updateabbruch bei `BUILD_INFO.json`, wenn NSIS den temporären Paketordner als 8.3-Kurzpfad übergibt. Die Windows-Pakete führen eine neue Build-Revision. Die Produktversion bleibt 1.0.1.

Der Arranger stoppt die lineare Wiedergabe am gesetzten OUT-Marker. OpenCode kann einen unveränderten lokalen Song wechseln, Samples aus freigegebenen Ordnern suchen, native Sampler-Zonen konfigurieren und die SoundFont-Vorschau mit MIDI ansteuern.

Das Update und die Paket-Reparatur erkennen zugehörige OpenDAW-Prozesse am ausführbaren Pfad. Nach Bestätigung schließen sie diese kontrolliert und sperren weitere Starts für die Dauer des Updates. Die Paketmetadaten führen die eindeutige Git-Build-Revision zusätzlich zur Produktversion 1.0.1. [Update-Anleitung](UPDATE.md)

Der [Changelog](CHANGELOG.md) beschreibt den Funktionsumfang und die neuen Speicherformatversionen. Der [Testbericht](TEST_REPORT_1.0.1.md) nennt die durchgeführten und verbleibenden Abnahmen.
