# OpenDAW 1.0.1 · Phase K.3

Der Quellstand vor der ersten Änderung stimmte in allen 3.556 Dateien mit dem K.2-Manifest und dessen Änderungsnachweis überein. Alle 8.828 K.2-Prüfsummen wurden erneut kontrolliert. Projektkopien und Messläufe liegen unter `out/qa/dsp-k3`.

**Kurzzeitbefund.** Die native 480-Frame-Techno-Referenz scheitert auf beiden physischen Geräten. Windows QA besteht mit derselben Projektkopie isoliert. Beim Ubuntu worker zeigte der Wechsel auf paketgesteuertes Aufwecken der isolierten Prozesse einen deutlichen Rückgang der Callback-Überschreitungen. Die vorgegebene 480-Frame-Frist wird dort auch am direkten ALSA-Gerät weiterhin überschritten. Der VM-Gast hat kein Audiogerät.

Alle drei Systeme bestanden den 65-Sekunden-Rendergraphtest mit 16 nativen Effektinstanzen. Die 32er-Stufe scheiterte auf allen drei Systemen. Die höheren Echtzeit- und Langzeitstufen bleiben damit blockiert. Der eigenständige Strukturtest für 1.024 Effektinstanzen bestand.

Für Windows QA ist 48 kHz mit 480 Frames und AUTO für Basic nativ und Techno isoliert gemessen. Auf dem Ubuntu worker gilt diese Empfehlung für Basic nativ. Die VM ist für Offline-Exporte und getaktete Rendergraphprüfungen geeignet. [DSP-Empfehlungen und Offline-Werte](OpenDAW-AUTO-Worker-Optimierung.md)

## Techno-Vergleichsmatrix bei 48 kHz

| System | Ausgeführt | PASS | FAIL | Unverfügbar |
| --- | ---: | ---: | ---: | ---: |
| Windows QA | 112 | 41 | 71 | 0 |
| Ubuntu worker | 112 | 0 | 112 | 0 |
| Hyper-V-Gast | 70 | 3 | 67 | 42 |

Die Matrix enthält 294 Messungen über alle angeforderten Puffergrößen sowie die nativen und isolierten Modi. PASS setzt ein vollständiges 65-Sekunden-Messfenster voraus. Die 42 unverfügbaren Kombinationen überschreiten die Worker-Grenze der VM. Die physische Geräteprüfung bei 480 Frames ist im Leistungsvergleich ausgewiesen. [Benchmarkmatrix](../out/qa/dsp-k3/Benchmarkmatrix.csv)

**Abnahmeentscheidung.** K.3 ist geprüft und teilweise abgenommen. Die prozessübergreifende Eingabesignalisierung unter Linux verbessert die isolierte Referenzmessung. Das verbleibende 480-Frame-Problem und die 32er-Grenze blockieren die Release-Langzeitabnahme. Die sechs Produkttestkataloge, die gerichteten Wiederholungen und die K.2-Kontrollen sind ausgewertet. Das Testprogramm für Windows-Debug-Clusterläufe erhielt eine eigene Stackreserve. Die erneute Prüfung hat die Stacküberläufe aufgelöst. [Regression und Kontrollläufe](OpenDAW-Regression-K.3.md)


Die DSP-Engine übergibt geeignete residente Audioclips und ihre exklusiven Insert-Ketten jetzt gemeinsam an einen Worker. Die Master-, Submix- und Cluster-Abhängigkeiten verbleiben im vorhandenen Graphen. Der Projektparser und die Schutzlogik der Gerätecallbacks behalten ihre Grenzwerte.

- [DSP-Scheduler](OpenDAW-DSP-Scheduler-Optimierung.md)
- [Thread-Prioritäten](OpenDAW-Thread-Prioritaeten.md)
- [Windows-Linux-Leistungsvergleich](OpenDAW-Windows-Linux-Leistungsvergleich.md)
- [AUTO-Worker](OpenDAW-AUTO-Worker-Optimierung.md)
- [DSP-Skalierung](OpenDAW-DSP-Skalierungsgrenzen.md)
- [Native und isolierte VST3-Verarbeitung](OpenDAW-VST3-Nativ-Isoliert.md)
- [Projektformat 35](OpenDAW-Projektformat-35.md)
- [Langzeitabnahme](OpenDAW-Langzeitabnahme-K.3.md)
- [Regression](OpenDAW-Regression-K.3.md)

## Prüfnachweise

- [Benchmarkmatrix](../out/qa/dsp-k3/Benchmarkmatrix.csv) und [Callback-Zeitmessungen](../out/qa/dsp-k3/Callback-Zeitmessungen.csv)
- [CPU-Diagramm](../out/qa/dsp-k3/charts/CPU-Auslastung.png), [Worker-Diagramm](../out/qa/dsp-k3/charts/Worker-Auslastung.png) und [IPC-Scheduler-Diagramm](../out/qa/dsp-k3/charts/Isolierte-Prozesse-Scheduler.png)
- [Referenz-WAVs](../out/qa/dsp-k3/Referenz-WAVs.csv), [PCM-Vergleich](../out/qa/dsp-k3/Offline-Plattformvergleich.csv) und [State-Vergleich](../out/qa/dsp-k3/Plugin-State-Vergleich.csv)
- [QA-Projekte](../out/qa/dsp-k3/projects/), [Rohprotokolle](../out/qa/dsp-k3/results/) und [Quellcodeabgleich](../out/qa/dsp-k3/Quellcodeabgleich.json)

Die WAV-Prüfung umfasst 50 Referenzdateien ohne nichtendliche PCM-Werte. Alle 706 geprüften Plugin-State-Paare blieben bytegleich. Die Kontrolle der 12 erfassten Originalprojekt- und Kopiepaare meldete null Abweichungen.

## Testbuilds und Eingaben

- [Windows Release](../out/qa/dsp-k3/OpenDAW-1.0.1-K3-Windows-Release.zip) und [Windows Debug](../out/qa/dsp-k3/OpenDAW-1.0.1-K3-Windows-Debug.zip)
- [Ubuntu Ubuntu worker · GCC und Clang · Debug und Release](../out/qa/dsp-k3/ai-compiler-builds/k3-ai-compiler-builds.tar.gz)
- [Hyper-V · GCC Release](../out/qa/dsp-k3/vm-build-gcc-release/k3-vm-gcc-release-build.tar.gz) und [Hyper-V · Clang Release](../out/qa/dsp-k3/vm-clang-release-build/k3-vm-clang-release-build.tar.gz)
- [K.3-Quellarchiv](../out/qa/dsp-k3/opendaw-k3-source.tar.gz), [Audio- und SF2-Eingaben aus K.2](../out/qa/dsp-k2/media/) und [Abgleich der Originalprojekte](../out/qa/dsp-k3/Originalprojekt-Verifikation.json)

- [SHA-256-Prüfsummen für Berichte, Messdaten und Builds](../out/qa/dsp-k3/SHA256SUMS)
