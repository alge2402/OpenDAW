# OpenDAW 1.0.1 · Phase D · Nativer Sampler

MCP kann einen nativen Sampler auf einer MIDI-Spur zuweisen und Audiodateien einzeln oder gebündelt importieren. Ein Batch wird als gemeinsame Bearbeitung übernommen. MIDI-Mapping, Velocity, Gain, Panorama, Stimmung, Loop-Frames, One-Shot, Voice-Limit, Round Robin und Choke-Gruppen sind über die vorhandene Sampler-Engine zugänglich.

Eine gespeicherte Choke-Gruppe verwendet Songformat 34 beziehungsweise Presetformat 3. Ältere Daten laden mit Choke-Gruppe 0. Die MCP-Preset-Werkzeuge unterstützen die Liste, Aktualisierung und Speicherung. Preset-Laden, Umbenennen und Löschen über MCP sowie die geforderten ADSR- und Filterparameter sind offen.

| Prüfung | Status |
|---|---|
| Import, hörbarer Signalpfad als automatisierte Messung, Choke und Projekt-Roundtrip | PASS unter Windows |
| Privates Battery-4-Drumkit, fünf VSTi-FX-Inserts und Messung des Offline-WAV auf Windows QA | PASS |
| Physischer Audioausgang und Hörabnahme auf Windows QA | NOT TESTED |
