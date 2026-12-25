# DSP-Graph und Abhängigkeiten · OpenDAW 1.0.1 · K.3.2

Im Rendergraph führt eine Buskante vom Spurausgang zum Bus-Eingang. Innerhalb einer Insertkette erhält jeder Effekt genau den Ausgang seines Vorgängers. Der Builder erfasst gemeinsam verwendete Prozessorinstanzen über zusätzliche Abhängigkeiten. Diese Kanten übertragen kein Audiosignal und verhindern, dass derselbe Prozessor gleichzeitig von mehreren Aufgaben benutzt wird.

```mermaid
flowchart LR
    A[Clipspur A] --> C[Bus 1 summieren]
    B[Clipspur B] --> C
    D[Clipspur C] --> E[Bus 2 summieren]
    C --> F[Bus 1 Inserts in Reihenfolge]
    E --> G[Bus 2 Inserts in Reihenfolge]
    F --> H[Koordinator summiert Ausgänge]
    G --> H
    H --> I[Master-Inserts in Reihenfolge]
    I --> J[Audioausgabe]
```

Der Graphbauer prüft die Eignung lokaler Busketten mit exklusiven VST3-Instanzen. Jede direkt angeschlossene Spur muss einen einzelnen residenten Clip besitzen. Für die Vorberechnung der Spurausgänge müssen ihre Mixerfader statisch sein und ihre Latenzkompensation darf keinen zustandsbehafteten Delay enthalten. Die Buskette erhält denselben positions- und latenzkorrigierten Plug-in-Kontext wie im seriellen Mixer. Ein nachgelagerter verschachtelter Bus kann die vorab berechnete Ausgabe seines Kindes über den normalen Mixer erhalten. Sein eigener Fan-in bleibt beim Koordinator.

Die Eingänge jedes Busses werden in der ursprünglichen Mixerreihenfolge summiert. Der Koordinator behält Transport, MIDI-Ereignisse, Fader, Bus- und Master-Gain, Meter und die abschließende Summe. Das reguläre DSP-Quantum umfasst 64 Frames. Ab 1.024 Callback-Frames dürfen mindestens zwei geeignete Busse bis zu 256 Frames je Auftrag verarbeiten. Beide Quantengrößen enden vor Loop, OUT und Ereignisgrenzen. Aktive Mixer-Gesten, Solo-Preview, Offline-Kanalüberschreibungen, Eingangsmonitoring und Graphübergänge führen für den betroffenen Pfad zur seriellen Verarbeitung.

Gruppen im diagnostischen Graphen beschreiben statische Abhängigkeiten. Die tatsächlich aktiven Worker ergeben sich zusätzlich aus Blockgröße, DSP-Modus, Echtzeitbudget und Laufzeitbedingungen. Der Scheduler gibt längere, unabhängige Busketten zuerst frei. Die Insertanzahl dient dabei als Näherung für die Kosten. Bei einer Deadline-Überschreitung wird eine bereits begonnene zustandsbehaftete Kette über den bestehenden Abbruch- und Quarantänepfad behandelt. Ihr verspätetes Ergebnis wird verworfen.
