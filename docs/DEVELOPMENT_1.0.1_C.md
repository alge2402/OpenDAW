# OpenDAW 1.0.1 · Phase C · Sample-Library

Ein SQLite-Index erfasst Audiodateien in freigegebenen lokalen Ordnern. Dateisystem-Scan und Dekodierung laufen im Hintergrund. Änderungszeit und Größe bestimmen, ob eine vorherige Analyse weiterverwendet werden kann. Die Analyse einer Datei ergänzt Format, Dauer, Samplerate, Kanalzahl, Peak und RMS. Suche und Metadatenabfrage prüfen die aktuelle Freigabe. Unter Linux wird der Decoder an das geprüfte Dateihandle gebunden.

Der Sample-Browser bietet paginierte Suche und Drag-and-drop auf vorhandene Sample-Ziele. Er verwendet die bestehenden Ordnerfreigaben. Eigene Bibliotheksrechte, Favoriten, Audio-Vorschau, Wellenform und automatische Tonart- oder Tempo-Erkennung sind offen.

| Prüfung | Status |
|---|---|
| Index, MCP-Suche, Dateianalyse, Ablehnung außerhalb der Freigabe und Import ins Instrument im automatisierten Workflow | PASS unter Windows |
| Interaktive Audio-Vorschau und praktische Battery-4-Abnahme | NOT TESTED |
