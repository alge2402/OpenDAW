# OpenDAW 1.0.1 – Cluster-PCM-Unterläufe

Die Phase-K-Traces wurden über Transportepoche, Master-Frame und Trackkennung zusammengeführt. Linux- und Windows-Zeitstempel stammen aus unterschiedlichen monotonen Uhren. Die Reihenfolge am Master und die DSP-Dauer am Worker lassen sich jeweils direkt messen. Eine zeitliche Verschiebung zwischen den Uhren wurde für kurze Abschnitte anhand benachbarter, regulär eingetroffener Blöcke geschätzt.

| Phase-K-Fenster | Bereiter Rückkanal ohne Block | Worker-Sendequeue bestätigt | Am Master nach Wiedergabebeginn angenommen | DSP-Dauer der betroffenen Blöcke |
|---|---:|---:|---:|---:|
| 30 min linear | 112 | 112 | 32 | 527–907 µs |
| 4 h Loop | 80 | 80 | 24 | 610–847 µs |

Zum Playout der 192 betroffenen Blöcke war der Eingangsring leer. In keiner der beiden Reihen lag ein betroffener Master-Quellframe innerhalb von zwei Blöcken um einen natürlichen Loop-Rücksprung. Der Worker bestätigte die Übergabe an seine Sendequeue für sämtliche 192 Blöcke. Die alte Aufzeichnung belegt dadurch weder die tatsächliche Socket-Sendezeit noch die Ankunft der Anfrage am Worker. Bei 56 angenommenen Blöcken ist der verspätete Eingang am Master direkt messbar. Die anderen fehlenden Blöcke haben keinen passenden Annahme-Eintrag.

In sieben Teilereignissen begannen die Lücken in beiden zeitweise gleichzeitig laufenden Messreihen höchstens 40 ms auseinander. Für 65 bzw. 69 betroffene Blöcke konnte der Vergleich gegen benachbarte Referenzblöcke durchgeführt werden. Bis zur Worker-Sendequeue war die Anforderung dabei im Median um rund 104 ms im Loop und 139 ms in der linearen Reihe später als im lokalen Vergleichsfenster. Das grenzt die Hauptverzögerung auf die Strecke bis zur Sendequeue ein. Phase K erfasste den Anfrageeingang noch nicht getrennt von der Worker-Warteschlange.

Die fünf Geräte-Callbacks mit Fristüberschreitung lagen im Vierstundenlauf bei 27.856–36.113 µs und im einstündigen Lauf bei 21.334–47.356 µs. Das 1.024-Frame-Gerätebudget betrug 21.333 µs. Die zehn Geräteereignisse und die protokollierten PCM-Lücken fielen in unterschiedliche Messfenster. Die Geräte-XRun-Zähler blieben in den betroffenen Phase-K-Läufen bei null.

Phase K.1 erfasst zusätzlich den Zeitpunkt der lokalen Anfrage-Warteschlange, den Pop auf der Wire-Seite, die Aufnahme in die Worker-Warteschlange und die Ursache einer abgewiesenen Rückgabe. Der Audio-Thread entscheidet je Rückgabe und Block zu Beginn des Frameintervalls, welches PCM für dieses Intervall vorliegt. Ein verspäteter Block wird abgewiesen. Die bereits vorhandene kurze Ausblendung bleibt erhalten und der Fehlblock bleibt messbar. Die 64-Block-Kapazität, die vorberechnete Verzögerung von 9.728 Frames bei 48 kHz und die bestehende Prefill-Regel bleiben beim gemessenen Aufbau gleich.

[Rohdaten und Auswertung](../out/qa/dsp-k1/phase-k-correlated-summary.json) · [Detaillierte Langzeitdaten Phase K](OpenDAW-Cluster-Langzeittests.md)
