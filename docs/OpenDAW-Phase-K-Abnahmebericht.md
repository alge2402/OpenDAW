# OpenDAW 1.0.1 – Phase-K-Abnahmebericht

**Gesamtstatus PARTIAL.** Beide Cluster-Richtungen liefen im privaten LAN mit einer physischen Master-Ausgabe und paralleler DSP auf beiden Rechnern. Die anfängliche eingehende Firewall-Sperre am Windows-Vorversuch machte es erforderlich, Linux als Master zuerst abzunehmen. Der spätere Windows-Master-Lauf wurde nach Nachweis der privaten Freigabe am aktuellen QA-Build durchgeführt. PCM-Unterläufe, einzelne Callback-Fristverletzungen, offene Debug- und GUI-Regressionen sowie die nicht verfügbare Solo-Schaltung begrenzen die Abnahme.

## Ergebnisse

| Bereich | Ergebnis |
|---|---|
| Bestehende Cluster-Architektur | Phase K ergänzt die lokale DSP-Konfiguration in der getrennten Rückgabe-Engine über den vorhandenen DSP-Scheduler und das vorhandene Cluster-Protokoll. In beiden Richtungen wurden gleichzeitig bis zu vier parallele DSP-Tasks pro Rechner im MANUAL-4/4-Lauf gemessen. |
| Netzwerk und Rollen | Beide Rollenverteilungen mit TLS-Pairing, bestätigten Verknüpfungen und nichtstummer Rückgabe. A über TCP 48761 und B über die in der Netzwerkabnahme dokumentierten QA-Ports. Die beiden Rechner sind mit 1 Gbit/s am privaten Ethernet angeschlossen. |
| Master, Worker und DSP-Modi | Sieben Kombinationen pro Cluster-Richtung. In A und B waren alle erwarteten Betriebsmodi und Worker-Limits bei laufendem PCM aktiv. Unter AUTO wurden in A je vier lokale Worker aktiv. MANUAL 8 erreichte in A eine gemessene Spitze von sechs Tasks parallel. |
| Projekt und Transport | Originales EDM/Trance-Projekt in F#-Moll mit 132 BPM, 4/4, 64 Takten, IN bei Takt 1 und OUT bei Takt 65. Automatischer OUT-Stopp in A und B, zentraler Stop vom Worker in B. |
| Native Instrumente und Effekte | Windows-only SuperSaw liefert dem Linux-Master PCM. Im nativen Musikprojekt arbeiten Windows-Instrumente und drei Windows-Effekte zusammen mit Linux-SoundFonts, Samplern, Dexed und CHOWTapeModel. Vollständiger Scan der 10 Windows-Instrumente und 18 Windows-Effekte liegt vor. Die 28 fehlenden nativen Linux-Module bleiben **BLOCKED**. |
| Live-Audio und Pegel | Relative Ausrichtung des Live-Impulses nach dem Anlauf 0 Samples. Empirische 5-ms-Einblendung der Rückgabe. Der gekoppelte Fader bei 0,5 liefert den Pegelfaktor 0,500009 im Referenzpfad. Die akustische Einweglatenz am physischen Ausgang ist offen. |
| Mixer und Bearbeitung | Lautstärke, Panorama und Mute gekoppelt. MIDI, Audio und Automationsänderungen am bestätigten Besitzer in beiden Richtungen nachgewiesen. Die Cluster-Hostspur weist Solo ab. Die vollständige LAN-Matrix aus Clip-Änderungen, Konfliktfällen und Undo/Redo bleibt teilweise offen. |
| Offline-Render und Export | Worker-Rückgabe und vollständiger gemeinsamer WAV-Mix in beiden Richtungen. A exportierte 15 Stems, B 13 im dokumentierten Referenzlauf. Der Cluster-Stem ist in beiden Richtungen auf jeweils 5.585.455 Frames bitgleich mit der Worker-Quelle und enthält am Ende 22 zusätzliche Nullframes. Abbruch und Wiederholung wurden in B getestet. |
| Projektwiederherstellung und Fehler | Windows-Worker-Neustart mit identischem Modell-Digest. Master-Wiederöffnung einer gespeicherten nativen QA-Fassung mit 12 wiederhergestellten Windows-Plugin-Slots. Privat ausgelöste Trennung und Wiederanlauf in A und B nachgewiesen. Die gespeicherte A-Fassung ließ sich gemeinsam wieder öffnen und aus dem erhaltenen Rendering abspielen. |
| Spurlast | Cluster- und lokale Benchmarks für 16, 32, 64 und 128 Signalspuren. 50/50 bei 128 endete in der wiederverwendeten Instanz zweimal mit einem Einrichtungsfehler. Mit frischen Profilen waren alle 128 Signalspuren, Rückgabe und beide DSP-Pools aktiv. 256 gleichzeitige Signalspuren plus Cluster-Hostspur würden das Modelllimit von 256 Spuren überschreiten. |
| Langzeit | 10 min und 2 h linear **PASS**. 30 min linear mit 112 PCM-Unterläufen, 1 h linear mit fünf Callback-Fristverletzungen und 4 h im Acht-Takt-Loop mit 80 PCM-Unterläufen und fünf Callback-Fristverletzungen jeweils **PARTIAL**. Im Vierstundenloop lief die Audioverbindung durch und meldete keine Gerät-XRuns. Der ergänzende Acht-Takt-Loop mit Windows-Master über 600,012 s bestand ohne neue PCM- oder Callback-Fehler. Einzelwerte und Messgrenzen stehen im Langzeitbericht. |
| MCP | 461 eindeutige Werkzeuge und 13 lokale DSP-Werkzeuge. Lesen während physischer Wiedergabe belegt. Private Rechtevergabe, Ablehnung und Widerruf nachvollziehbar. ChatGPT Desktop bleibt in der End-to-End-Abnahme offen. |

## Build und Testbilanz

Die Phase-K-Änderungen wurden für das Windows-Entwicklungsverzeichnis und für den isolierten Linux-Quellbaum aus derselben Dateiauswahl erzeugt. Die beiden dazu aufgezeichneten Manifeste umfassen 3.565 Dateien und tragen denselben SHA-256 `5e72d93a11dba2ea842e99ed1260e69e3de85da4ea3e01b081bece4c9b4e5fea`. Die Versionsressource des Windows-Release-Testbuilds und die getesteten MCP-Builds melden 1.0.1.

| Plattform | Testbuild | Teststand |
|---|---|---|
| Windows | MSVC Release | 229/230 bisherige Fälle im ersten Phase-K-Lauf, 213/230 im zweiten Lauf. Über die Läufe hinweg liegen Einzel-PASS für alle 230 vor. Der zweite Gesamtlauf mit Cluster-Zusatzfällen erreichte 700/724. Nach den gezielten Nachläufen bleiben 17 GUI-Fälle ohne reproduzierbaren Pass in dieser Konfiguration. |
| Windows | MSVC Debug | 229/230 bisherige Fälle im Vollversuch, 6/6 im gezielten Nachlauf. Alle 230 sind durch Einzelergebnisse belegt. Mit Cluster-Zusatzfällen 719/724 im ersten Gesamtlauf und 724/724 nach kontrollierter Wiederholung der betroffenen Fälle. |
| Ubuntu 24.04 | GCC Release | **PASS**, 1.706/1.706 CTest-Fälle aus dem vollständigen Lauf. |
| Ubuntu 24.04 | Clang Release | 1.703/1.706 im ersten Vollversuch, **PASS 1.706/1.706** im vollständigen Nachlauf mit kurzem temporärem Verzeichnis. Die drei MCP-Fälle bestanden auch im gezielten Nachlauf. |
| Ubuntu 24.04 | GCC Debug | 1.698/1.706 im Vollversuch, 5/8 im gezielten Nachlauf. Offen sind `sampler_c.sharing`, `sampler_c.mapping` und `sampler_c.realtime`. |
| Ubuntu 24.04 | Clang Debug | 1.702/1.706 im Vollversuch, 1/4 im gezielten Nachlauf. Offen sind `sampler.realtime`, `sampler_c.sharing` und `sampler_c.mapping`. |

Der erste Windows-Release-Vollbuild traf mit dem Linker auf das parallel benutzte QA-Programmverzeichnis. Der vollständige Build gelang anschließend mit einem separaten Ausgabeort für die Regressionen. Die ursprüngliche Windows-LAN-Testdatei blieb dort erhalten, wo die Test-Instanzen gestartet wurden. Einige Cluster-Fälle scheiterten im langen Build-Verzeichnispfad und liefen mit unverändertem Testprogramm und kurzem QA-Ausgabepfad erfolgreich. Die Erstläufe und Nachläufe sind einzeln gespeichert. Vier GCC-Debug-Automix-Fälle überschritten im Erstlauf das festgelegte Blockbudget und bestanden im unveränderten Einzeltest. Linux-Debug-Sampler-Überschreitungen bleiben in beiden Compiler-Konfigurationen offen. Die fehlenden Release-GUI-Pass-Ergebnisse betreffen Sampler-Dialoge und den nativen Cluster-Editor. Im geprüften Windows-Desktop war der Task-Manager das Vordergrundfenster, und die GUI-Treiber meldeten fehlenden Vordergrundzugriff. Die Aufrufe, Fokusdiagnosen und jeweils verwendeten ausführbaren Dateien sind in den Nachweisen enthalten.

## Berichte und Nachweise

- [Cluster- und Multicore-Architektur](OpenDAW-Cluster-Multicore-Architektur.md)
- [Windows/Linux und privates LAN](OpenDAW-Cluster-Windows-Linux-Abnahme.md)
- [Transport](OpenDAW-Cluster-Transport-Synchronisierung.md)
- [PCM und Audiolatenz](OpenDAW-Cluster-Audio-Latenz.md)
- [Mixer und Bearbeitung](OpenDAW-Cluster-Mixer-Synchronisierung.md)
- [Benchmark-CSV](OpenDAW-Cluster-Benchmarks.csv)
- [Langzeitreihen](OpenDAW-Cluster-Langzeittests.md)
- [MCP-Katalog und Berechtigungen](OpenDAW-Cluster-MCP-Abnahme.md)
- [Fehlerbehandlung](OpenDAW-Cluster-Fehlerbehandlung.md)

## Integrität

Die Nachprüfung ergab auf Windows 2.382 unveränderte externe Dateien und 23 unveränderte Originalprojekte. Auf Linux stimmten alle 216 erfassten externen Dateien mit dem vorherigen Hash-Stand überein. Alle Builds und Prüfungen nutzten die Entwicklungsverzeichnisse bzw. private QA-Profile. Der Produktstand bleibt bei 1.0.1. Phase L erfordert die separate Freigabe.


## Ablage

| Inhalt | Speicherort |
|---|---|
| Windows-Release-Testbuild aus den LAN-Läufen | `out/qa/dsp-k/delivery-release` |
| Windows-Debug-Testbuild | `out/qa/dsp-k/delivery-debug` |
| Separater Windows-Release-Regressionstestbuild | `out/qa/dsp-k/regression-release-bin` |
| Linux GCC Release | `/home/qa/OpenDAW-1.0.1-Multicore-QA/phase-k/build/gcc-release/src/app/OpenDAW_artefacts/Release` |
| Linux GCC Debug | `/home/qa/OpenDAW-1.0.1-Multicore-QA/phase-k/build/gcc-debug/src/app/OpenDAW_artefacts/Debug` |
| Linux Clang Release | `/home/qa/OpenDAW-1.0.1-Multicore-QA/phase-k/build/clang-release/src/app/OpenDAW_artefacts/Release` |
| Linux Clang Debug | `/home/qa/OpenDAW-1.0.1-Multicore-QA/phase-k/build/clang-debug/src/app/OpenDAW_artefacts/Debug` |
| Windows-Screenshot des Musikprojekts | `out/qa/dsp-k/c3-10-k-b-matrix/windows/gui-46.png` |
| Linux-Screenshot des Musikprojekts | `c3-10-k-b-matrix/linux/gui-19.png` im Linux-Rohdatenarchiv |
| Windows-Master-Projekt, gemeinsamer Mix und 15 Stems | `out/qa/dsp-k/c3-10-k-a-retry/windows` |
| Windows-Master-Screenshots | `out/qa/dsp-k/c3-10-k-a-retry/windows/gui-21.png` und `gui-91.png` |
| Linux-Worker-Screenshot, Worker-WAV und Rohdaten der Windows-Master-Probe | `OpenDAW-Phase-K-Windows-Master-Nachlauf.tar.gz` |
| Projektdateien, Mitschnitte und Referenzen | `OpenDAW-Phase-K-Projekte-und-Audio.tar.gz` |
| Linux-CTest-JUnit, Laufzeitprotokolle, zusätzliche QA-Projekte | `OpenDAW-Phase-K-Linux-Rohdaten.tar.gz` |
| Vollständige Testbilanz als JSON | `out/qa/dsp-k/Phase-K-Testbilanz.json` |
| SHA-256 für Windows-Testbuilds und A-Artefakte | `Windows-Testbuilds-SHA256SUMS.txt` und `Windows-Master-Nachlauf-SHA256SUMS.txt` |
| SHA-256 für alle Linux-Testbuilds | `Linux-Testbuilds-SHA256SUMS.txt` im Linux-Rohdatenarchiv |

Die Anwendung, der MCP-Server, der VST3-Scanner, der Cluster-Compute-Prozess und die Audioexport-Komponenten liegen je Testbuild zusammen. Zu den Builds und Archiven gehören SHA-256-Listen. Das koordinierte QA-Projekt verwendet die Ressourcen des jeweiligen Besitzers. Die Aufnahme- und Renderdateien liegen als eigenständige WAVs in den Audioartefakten. Bei der abschließenden Build-Integritätskontrolle stimmten 165 Windows- und 220 Linux-Dateien mit ihren SHA-256-Listen überein. Alle drei übertragenen Archive wurden anhand ihrer Gesamthashes und ihrer Eintragslisten geprüft. Die gespeicherten Testidentitäten und privaten Profildateien gehören ausschließlich zu den jeweiligen QA-Instanzen.
