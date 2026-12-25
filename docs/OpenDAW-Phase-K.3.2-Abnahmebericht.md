# OpenDAW 1.0.1 · Abnahme Phase K.3.2

K.3.2 verteilt geeignete, unabhängige Submix-Insertketten auf DSP-Worker. Der Koordinator behält Transport, Mixer, Meter, Summenreihenfolge und die serielle Masterkette. Der geänderte Pfad nutzt dieselben exklusiven Prozessor-Leases und die bestehende Deadline- und Stoppbehandlung.

Der native 64er-Submix bei 48 kHz und 2.048 Frames verbesserte sich in der kurzen physischen Vergleichsmessung von 273 verfehlten Gerätefristen in 279 Callbacks auf 0 in 352. Das 65-Sekunden-Tor mit AUTO und vier effektiven Workern bestand ebenfalls. Im nativen Dauerlauf trat eine interne Worker-Fristverletzung mit 256 stummen Frames auf. Die native Dauerabnahme für dieses Projekt ist `FAIL`. Isoliert bestand dieselbe Datei zehn Minuten bei 2.048 Frames mit MANUAL 4 und 14.063 fehlerfreien Callbacks. [Leistungsvergleich](OpenDAW-Leistungsvergleich-K.3.2.md)

| System | Prüfrolle |
| --- | --- |
| Windows QA | Physisches Windows-Ausgabegerät mit WASAPI bei 48 kHz |
| Ubuntu Hyper-V-VM | Linux-Build, Graph- und Offline-Prüfungen |
| Ubuntu worker | Physische Linux-Audioabnahme `BLOCKED`, Gerät offline |

## Physische Dauerabnahme auf Windows QA

| Prüfung | Konfiguration bei 48 kHz | Dauer | Ergebnis |
| --- | --- | ---: | --- |
| 64 Submix-Inserts | 2.048 Frames, MANUAL 4, isoliert | 10 min | `PASS`, 14.063 Callbacks |
| 32 unabhängige Effekte | 480 Frames, MANUAL 4, nativ | 10 min | `PASS`, 60.001 Callbacks |
| EDM | 1.024 Frames, AUTO, nativ | 30 min | `PASS`, 84.376 Callbacks |
| Gemischtes Routing | 2.048 Frames, MANUAL 4, nativ | 30 min | `PASS`, 42.188 Callbacks |
| Automation und Loop | 2.048 Frames, MANUAL 4, nativ | 60 min | `PASS`, 84.376 Callbacks |
| Multicore-DSP | 2.048 Frames, MANUAL 4, nativ | 120 min | `PASS`, 168.751 Callbacks |
| Release-Konfiguration | 2.048 Frames, MANUAL 4, nativ | 240 min | `PASS`, 337.501 Callbacks |

Gemischtes Routing, Automation und Loop sowie die Worker liefen durchgehend in einem vierstündigen Test mit der Release-Engine im QA-Host. In den bestandenen Konfigurationen gab es keine Geräte- oder Worker-Fristverletzungen, Stummframes, Schutzstopps oder Worker-Ausfälle. [Dauerprotokoll](../out/qa/dsp-k32/Langzeit-Abnahme.jsonl) · [Rohdatenabgleich](../out/qa/dsp-k32/Langzeit-Rohdatenabgleich.csv)

## Regression und Artefakte

Format 35, die automatische VST3-Plattformzuordnung, die Projektkapazität von 1.024 Effektinstanzen und der MCP-Katalog mit 461 Werkzeugen einschließlich 13 DSP-Werkzeugen wurden überprüft. Die Windows-Release-Suite bestand 1.831 von 1.839 Fällen. Die Ubuntu-Release-Suite bestand 1.672 von 1.680 Fällen. Alle 706 historischen Zustandsdatenpaare wurden bytegenau bestätigt. Alle 450 auf Windows und Ubuntu wiederholten Exporte lieferten dieselben Zustandsbytes. [Regression](OpenDAW-Regression-K.3.2.md) · [706 Zustandsvergleiche](../out/qa/dsp-k32/Plugin-State-706-Nachpruefung.csv)

Die regulären Offline-Exporte lieferten 42 bitgleiche Vergleiche. Vier zusätzliche kontrollierte Vergleiche bei 2.048 Frames lieferten jeweils 143.360 bitgleiche Stereo-Frames. Reversibles Einfrieren ist als Architekturkonzept für explizite Offline-Renderaufträge ausgearbeitet. [Referenz-WAVs der K.3.1-Baseline](../out/qa/dsp-k32/windows-k31-archived-scanner/wave-pairs) · [K.3.2-Vergleichs-WAVs](../out/qa/dsp-k32/windows-after/wave-pairs) · [Breitblock-PCM](../out/qa/dsp-k32/Offline-Breitblock-PCM.csv) · [Freeze-Konzept](OpenDAW-Track-Freeze-Konzept.md)

Die getaktete Benchmarkmatrix enthält alle 252 darstellbaren Kombinationen mit 219 bestandenen und 33 fehlgeschlagenen Kurzläufen. Weitere 18 Kombinationen sind aufgrund der bestehenden Grenze von 32 Inserts je Masterkette als `UNSUPPORTED_CAPACITY` ausgewiesen. [Vollständigkeit der Matrix](../out/qa/dsp-k32/Benchmarkmatrix-Vollstaendigkeit.json)

[Graph-Abhängigkeiten](OpenDAW-DSP-Graph-Abhaengigkeiten.md) · [Submix-Verarbeitung](OpenDAW-Submix-DSP-Optimierung.md) · [Masterketten](OpenDAW-Master-Effektketten.md) · [Benchmarkmatrix](../out/qa/dsp-k32/Benchmarkmatrix.csv) · [Diagnoseprotokolle](../out/qa/dsp-k32/logs)

| Archiv | Plattform oder Inhalt |
| --- | --- |
| [Windows Release](../out/qa/dsp-k32/OpenDAW-1.0.1-K32-Windows-Release.zip) | OpenDAW 1.0.1, MSVC |
| [Windows Debug](../out/qa/dsp-k32/OpenDAW-1.0.1-K32-Windows-Debug.zip) | OpenDAW 1.0.1, MSVC |
| [Linux Release](../out/qa/dsp-k32/OpenDAW-1.0.1-K32-Linux-gcc-Release.tar.gz) | OpenDAW 1.0.1, GCC |
| [QA-Projekte und Medien](../out/qa/dsp-k32/OpenDAW-K32-QA-Projekte.zip) | Reproduzierbare Graph- und Musikprojekte |
| [SHA-256-Prüfsummen](../out/qa/dsp-k32/SHA256SUMS) | Archive, Einzelartefakte und Berichte |
