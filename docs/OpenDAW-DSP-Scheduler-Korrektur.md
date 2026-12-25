# DSP-Scheduler-Korrektur – K.3.3

## Status: keine Quellkorrektur freigegeben oder umgesetzt

Der reproduzierte Fehler ist belegt, die sichere Korrektur jedoch noch nicht. Die Frist von 38,4 ms stammt aus dem absichtlichen 90-%-Budget und lässt rechnerisch 4,267 ms für die anschließende Verarbeitung. Ein globales Verschieben der Deadline würde den geschützten Master-/Mixeranteil verkleinern. Die vorhandenen Messungen quantifizieren dessen Worst-Case für Graphen mit Master-Inserts oder Instrumenten nicht. Ein solcher Eingriff wäre spekulativ.

Ein Quantum-Wechsel allein ist ebenfalls nicht belegt: Die 256-Frame-Bündelung senkte gegenüber 64-Frame-Quanten die Übergabezahl und beseitigte die zuvor beobachteten Übergabeprobleme in den kurzen K.3.2-Läufen. Eine noch größere Quantum-Größe würde pro Auftrag mehr serielle Arbeit bündeln; eine kleinere Quantum-Größe fügte Barrieren hinzu. Ohne gegengeprüfte Messung ist keine davon als Korrektur festgelegt.

Die Sicherheitsbehandlung bleibt unverändert: Batch-Fristfehler erhöhen den Worker-Fehlerzähler; betroffene Task-Leases werden nicht vor ihrer sicheren Rückkehr wiederverwendet; unvollständige stateful Quantum-Ausgabe wird verworfen; verspätete native Instanzen werden quarantänisiert; der zentrale Schutzstopp bleibt aktiv. Es wurden weder Timeouts pauschal erhöht noch Schutzmechanismen deaktiviert.

Für die Fortsetzung erforderlich: Profilierung der nachgelagerten Mixer-/Masterzeit über repräsentative Graphen oder eine nachweisliche Verringerung der Worker-Arbeit, dann Regressionen unmittelbar vor/nach der Frist sowie physische 15-Minuten-Abnahmen. Keine Änderung an VSTi-FX- oder VSTi-Synth-Quellen.
