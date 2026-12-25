# Analyse der 256 verworfenen Frames – K.3.3

## Signal- und Schutzpfad

Der physische Gerätecallback erhielt 2.048 Frames. Bei mindestens zwei geeigneten residenten Submix-Bussen wählt `AudioEngine` vier 64-Frame-Quanten zusammen: je 256 Frames. Für jeden Quantum werden vier Bus-Aufträge parallel freigegeben. Innerhalb eines Bus-Auftrags bleiben Summierung und 16 Inserts in Signalreihenfolge seriell. Acht aufeinanderfolgende 256-Frame-Abschnitte decken den Gerätecallback ab.

Im letzten Abschnitt (Frames 1.792 bis 2.047) lief die Worker-Kette des vierten Busses über die interne DSP-Frist. `DspWorkerPool::run()` meldete die Batch-Fristverletzung. Der Graph-Plan wurde abgebrochen, der DSP-Pfad deaktiviert/quarantänisiert und nicht fertiggestellte Blockdaten wurden nicht als gültige Ausgabe übernommen. Weil der Fehler beim Start der letzten 256-Frame-Quantum-Verarbeitung auftrat, addierte die Schutzbehandlung `samples - sample = 256` zu `blockedFrames`. Bei stateful DSP wird weder partielles Ergebnis ausgegeben noch dasselbe Plugin-Quantum wiederholt. Das Gerät konnte den äußeren Callback dennoch bis 38,427 ms ausführen.

Die Stummschaltung ist damit eine bewusste Folge der Integritätssicherung gegen unvollständige oder verspätete Daten. Sie nicht zu entfernen war richtig. Die interne Fristverletzung bleibt ein Audiofehler, auch wenn der äußere Callback nicht verspätet war.

## Messbeleg

Die Ereigniszeile nennt Pool 1, Worker 1, Node 83, Track 11, Slot 72, Insert 12. Das korrespondierende Callback-Profil nennt 2.048 Frames und 38,427 ms. Der Task-Trace zeigt `last_node=83`, `last_insert=12`, Batch 3 und etwa 6,279 ms Gesamtdauer. Die restliche Callback-Zeit war innerhalb des Gerätebudgets.

Rohdaten: `native-profiled-65s/device/K3.1-08-submix-native-2048-4-exclusive/physical-dsp-events.csv`, `physical-callbacks.csv`, `engine-callback-phases.csv`, `dsp-tasks.csv`.
