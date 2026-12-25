# Worker-Deadline-Ursachenanalyse – K.3.3

## Befund

Der gemessene Ablauf ist kein belegter Completion-Race und keine belegte State-Lock-Blockade. Im nativen Profil-Lauf startete die letzte Fortsetzung des betroffenen Worker-Auftrags bei 55.961.739.322 µs, endete bei 55.961.739.710 µs und hatte die Deadline 55.961.739.688 µs. Die Arbeit endete somit tatsächlich 22 µs nach der Frist. Die Fortsetzung begann 366 µs davor und dauerte 388 µs. Für diesen Lauf ist ein zu spät beobachtetes, aber rechtzeitig abgeschlossenes Task-Signal ausgeschlossen.

Der Auftrag umfasste den seriellen Signalweg von Node 70 bis Node 83 auf Track 11, im vierten Submix-Bus. Er begann bei Callback +32,143 ms und endete bei etwa +38,423 ms; die Gesamtdauer betrug rund 6,279 ms. `submitted_ns` bis `started_ns` waren rund 45 µs. Damit erklärt Scheduler-Wartezeit den Fristfehler nicht. `plugin-runtime.csv` weist in diesem Lauf keine State-Lock-Skips aus; es erfasst keine akkumulierte Lock-Wartezeit. Das Profil enthält keine getrennten Wartezeiten innerhalb jedes einzelnen Plugin-Aufrufs; mögliche Betriebssystemunterbrechungen innerhalb der 6,279 ms lassen sich daher nicht weiter aufteilen.

## Deadline-Rechnung

Bei 2.048 Frames und 48.000 Hz beträgt die Gerätefrist `2048 / 48000 = 42,6667 ms`. `AudioEngine.cpp` setzt die DSP-Frist einmal pro Gerätecallback auf `steady_clock::now() + samples * 900000 / rate_`, also auf ungefähr 38,400 ms nach Callbackbeginn. Dieselbe absolute Frist wird an die Segment- und Quantum-Verarbeitung weitergereicht. Es gibt keine pro Quantum neu gestartete relative Frist. Die Umrechnung erfolgt in Mikrosekunden; ein Rundungsfehler von mehreren hundert Mikrosekunden liegt nicht vor. `DspWorkerPool` nutzt ebenfalls `steady_clock` und vergleicht Worker-Ende und Waiter-Frist in derselben monotonen Uhrdomäne.

Die 10 % (4,267 ms) sind ein bewusst reservierter Anteil für das verbleibende Audio-Thread-Mischen einschließlich Masterpfad. Die Messung zeigt, dass dieser konkrete Callback insgesamt bei 38,427 ms endete. Sie zeigt **nicht**, dass ein kleinerer globaler Reserveanteil bei Graphen mit anderer Master- oder Instrumentenlast sicher wäre.

## Schlussfolgerung

Die direkte Auslösebedingung ist, dass ein real abgeschlossener Auftrag die interne, frühere DSP-Frist überschritt. Der Callback konnte trotzdem rechtzeitig enden, weil die interne DSP-Frist 4,267 ms vor der Gerätefrist liegt. Die Aufzeichnung enthält keinen separaten Zeitstempel für das Publizieren/Beobachten des Completion-Zählers; deshalb lässt sich die Signal-Latenz nicht separat beziffern. Für diesen Fehler ist das nicht ursächlich, da `finished_ns` bereits 22 µs nach der Frist liegt. Der Schluss, den Reserveanteil global zu verkleinern, wäre aus diesem Einzelereignis nicht abgesichert. Siehe [`Callback-Timeline.md`](../out/qa/dsp-k33-deadline-20261223/reports/Callback-Timeline.md) und die Rohdateien `physical-dsp-events.csv`, `dsp-tasks.csv`, `physical-callbacks.csv` im K.3.3-QA-Verzeichnis.
