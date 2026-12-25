# Regressionen – Phase K.3.3

## Windows DSP-Worker- und Scheduler-Tests

Die 26 registrierten Fälle aus `dsp_worker.*` und `dsp_scheduler.*` wurden in beiden vorhandenen Konfigurationen ausgeführt:

- Windows Debug: 26/26 bestanden, 18,65 s Gesamtzeit.
- Windows Release: 26/26 bestanden, 8,34 s Gesamtzeit nach erfolgreichem MSVC-Testbuild.

Enthalten waren u. a. Worker-Topologie und Publication, Audio und Submix-Inserts, Loop/MIDI, verspätete Worker, Live-Recovery, Konfiguration, isolierte VST3-Ausführung und Slot-Kapazität. Die vorhandenen `live_recovery`- und Worker-Ownership-Fälle decken sichere verspätete Task-Behandlung ab. Sie enthalten jedoch keinen gezielten 2.048/256-Frame-Repro mit genau diesem nativen 64er-Submix; neue Regressionen konnten ohne Korrektur nicht sinnvoll als Korrekturtest implementiert werden.

## Nicht ausgeführte Regressionen

Die vollständige Produktmatrix und MCP/OpenCode-Systemtests wurden nicht als K.3.3-Korrekturabnahme ausgeführt, weil keine Quellkorrektur vorliegt. Die 8 bekannten Windows-Release-Altfehler, 8 Ubuntu-Release-Altfehler sowie Windows-Debug-GUI-Vordergrund-/Occlusion-Probleme wurden daher weder neu bewertet noch als gelöst markiert. Linux-Builds und physische Linux-Audioabnahme sind mangels Berechtigung auf die Hyper-V-VM und fehlendem autorisiertem `Ubuntu worker`-Endpunkt BLOCKED.

Es gab keinen Lauf mit fehlerhaften PCM-Werten im K.3.3-Hostprotokoll; die relevante native Messung scheiterte dennoch an einem Worker-Fristfehler und 256 verworfenen Frames. Ein reguläres Prozessende wurde nicht als PASS gewertet.
