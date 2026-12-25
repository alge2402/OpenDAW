# OpenDAW 1.0.1 · Phase K.2

**Abnahmestatus PARTIAL.** Der Auftrag betrifft den Quellcode-Snapshot `OpenDAW-1.0.1-Quellcode-512f25c`. Der Ordner wurde in Visual Studio Insiders geöffnet. Vor der ersten Änderung stimmten sämtliche 3.556 Dateien mit dem SHA-256-Manifest aus K.1 überein. OpenDAW behält die Produktversion 1.0.1.

## Ergebnis

<!-- k2-result:start -->
Die native Techno-Referenz verfehlte auf beiden physischen Systemen bei 480 Frames die Echtzeitkriterien. Auf Windows QA löste AUTO zwei Worker-Fristverletzungen, 1.216 stummgeschaltete Frames und den Schutzstopp aus. Techno isoliert bestand auf Windows QA mit MANUAL 4 sowohl im Hauptlauf als auch in der 65‑Sekunden‑Gegenprobe des finalen Release-Builds. Beide Läufe erfassten 6.501 fristgerechte Gerätecallbacks. Auf dem Ubuntu worker verfehlte dieselbe isolierte Konfiguration die Kriterien mit 1.916 Callback-Überschreitungen, einer Worker-Fristverletzung und 96 stummgeschalteten Frames. Basic bestand bei AUTO und MANUAL 4 auf beiden physischen Systemen. Der Hyper-V-Gast hat keine Audiokarte für die Gerätecallback-Messung.

Die getaktete Techno-Matrix umfasst 336 Fälle. Windows QA bestand 41 von 112, der Ubuntu worker keinen von 112. In der VM bestanden drei von 70 ausführbaren Fällen. 42 Konfigurationen lagen über ihrem Worker-Limit. Die Langzeitabnahme, die LAN-Cluster-Regression und die vollständige MCP-/OpenCode-Regression blieben gemäß der lokalen Abnahmeschwelle blockiert.
<!-- k2-result:end -->

## Test-Builds

| Rechner | Compiler | Debug | Release |
| --- | --- | --- | --- |
| Windows QA | MSVC | Build erfolgreich, DSP 21/21 | Build erfolgreich, DSP 21/21 |
| Ubuntu worker | GCC 13 | Build erfolgreich, DSP 21/21 | Build erfolgreich, DSP 21/21 |
| Ubuntu worker | Clang 17 | Build erfolgreich, DSP 21/21 | Build erfolgreich, DSP 21/21 |
| OpenDAW-Linux-QA | GCC 13 | Für den VM-Vergleich wurde Release verwendet | Build erfolgreich, DSP 21/21 |

Die abschließenden Build- und CTest-Läufe verwenden die endgültige Host-Korrektur. Die Hauptmatrix entstand vor der abschließenden Aufräumkorrektur für isolierte Prozesse. Diese Änderung betrifft den Startargument-Lebenszyklus und das Beenden der Factory. Die zusätzliche Geräteprobe mit isoliertem Techno und der Versions-Gegentest wurden mit dem finalen Windows-Release-Build wiederholt. Die ursprüngliche Linux-Debug-Fehlermeldung trat bei der JUCE-Objektzerstörung nach erfolgreicher Signalprüfung auf. Die isolierten Debug-Tests wurden nach der Korrektur mehrfach ausgeführt. Vorläufe mit Build-Aufruffehlern und fehlenden QA-Profilverzeichnissen sind in den Rohprotokollen enthalten. Die Windows-Testprogramme liegen in `out/qa/dsp-k2/delivery-debug` und `out/qa/dsp-k2/delivery-release`. Die Linux-Archive für [Ubuntu worker](../out/qa/dsp-k2/linux-ai-final-portable/opendaw-k2-ai-qualification.tar.gz) und [OpenDAW-Linux-QA](../out/qa/dsp-k2/linux-vm-final-portable/opendaw-k2-vm-qualification.tar.gz) enthalten die jeweiligen Programmdateien unter `build/<Konfiguration>/src/app/OpenDAW_artefacts/<Debug oder Release>`. Die Testprogramme wurden mit einem separaten Profil über `OPENDAW_PROFILE_DIRECTORY` betrieben. Das Produkt meldet weiterhin 1.0.1.

## Änderungen

- Der Audiothread verwirft den verfehlten Block und sperrt die betroffenen Ressourcen bis zur Rückkehr des Worker-Batches und aller DSP-Leases. Der danach pausierte Pool erhält einen eigenen Status. Ein neuer Play-Befehl kann denselben Pool nach dem zentralen Transport-Reset wieder aktivieren.
- Native Wiedergabe, Offline-Factory und Cluster-Worker verwenden für VST3 dieselbe Auflösung über den lokal geprüften Scanner-Katalog. Projekte mit bekannter Plugin-Version speichern diese zusätzlich zur Klassen-ID. Bei einem älteren Projekt bleibt die Klassen-ID maßgeblich.
- Der Host räumt seine isolierten VST3-Supervisoren beim Beenden vollständig auf. Der Audiopfad wartet beim Freigeben einer einzelnen Instanz weiterhin nicht auf einen separaten Prozess.
- Der Modell- und Dateigrenzwert umfasst 1.024 Plugin-Slots je Projekt. Die interne Slot-Verwaltung berücksichtigt jetzt alle Slots. Die erzeugten Graphen luden auf allen drei Systemen jeweils 1.024 echte VSTi-FX-Instanzen. Bei 480 Frames und MANUAL 4 bestand nur die zusätzliche 16‑Instanzen‑Stufe auf allen drei Systemen. Bei 32 Instanzen und darüber verfehlten die geprüften Projekte die Frist. Die maximale stabil nutzbare Instanzzahl hängt von Projekt, Signalwegen, Ausführungsmodus und Rechner ab.

## Berichte und Nachweise

- [DSP-Scheduler und Messfelder](OpenDAW-DSP-Scheduler-Analyse.md)
- [Worker-Fehlerbehandlung](OpenDAW-Worker-Fehlerbehandlung.md)
- [Plattformübergreifende VST3-Zuordnung](OpenDAW-VST3-Plattformzuordnung.md)
- [Plugin-Slot-Skalierung](OpenDAW-Plugin-Slot-Skalierung.md)
- [Echtzeit-Benchmarks](OpenDAW-Echtzeit-Benchmarks.md)
- [Langzeitstabilität](OpenDAW-Langzeitstabilitaet.md)
- [Cluster-Regression](OpenDAW-Cluster-Regression.md)
- [MCP-Regression](OpenDAW-MCP-Regression.md)

Die Tests verwenden direkte Kopien aus K.1, Phase F und Phase F.1. Die Arbeitskopien für einzelne Läufe liegen im jeweiligen Ergebnisordner. Die abschließende Prüfung bestätigte zwölf unveränderte Originale und Eingabekopien. Die auf den drei Rechnern bereitgestellten 63 Medien stimmen per SHA-256 überein.

- [Benchmarkmatrix](../out/qa/dsp-k2/Benchmarkmatrix.csv) und [Messübersicht](../out/qa/dsp-k2/Messübersicht.json)
- [Korrelierte Geräte- und Worker-Spuren](../out/qa/dsp-k2/Physische-Worker-Fristverletzungen.csv) und [Rohprotokolle](../out/qa/dsp-k2/results/)
- [QA-Projekte](../out/qa/dsp-k2/projects/) und [Originalprojektprüfung](../out/qa/dsp-k2/Originalprojekt-Verifikation.json)
- [Referenz-WAVs mit Dateipfad und PCM-Prüfsumme](../out/qa/dsp-k2/Referenz-WAVs.csv) und [plattformübergreifender PCM-Vergleich](../out/qa/dsp-k2/Offline-Plattformvergleich.csv)
- [Finaler Quellcode-Snapshot](../out/qa/dsp-k2/opendaw-k2-source-final.tar.gz), [Änderungsnachweis gegenüber K.1](../out/qa/dsp-k2/source-changes.json), [Quellcodeabgleich der Archive](../out/qa/dsp-k2/Finaler-Quellcodeabgleich.json) und [SHA-256-Verzeichnis](../out/qa/dsp-k2/SHA256SUMS)
