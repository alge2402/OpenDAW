# Regression · Phase K.3.1

Die Fallliste klassifiziert jedes der 78 offenen Build-Test-Paare. 30 Paare sind Altfehler mit einer dokumentierten Reproduktion in K.2 oder früher. 48 Paare betreffen die alte Format-34-Erwartung im DJ-GUI-Test, acht pro K.3-Build. K.3.1 korrigiert diese Erwartung auf Format 35 für gespeicherte optionale VST3-Versionsidentitäten. Die alte und neue Formatgrenze wurden bereits in K.3 gegen eine Referenzdatei geprüft. Die anderen Erwartungen und die produktive Formatprüfung bleiben wie in K.3. [78 Einzelklassifikationen](../out/qa/dsp-k31/Regression-78-Faelle.csv) · [K.3-Formatvergleich](../out/qa/dsp-k3/regression/windows-format-control/project-formats.csv)

Die 706 historischen Plugin-State-Paare wurden erneut aus den tatsächlichen Vorher- und Nachher-Projekten gelesen. Alle stimmen in Byteanzahl, gespeichertem CRC und SHA-256 sowohl untereinander als auch mit dem historischen Nachweis überein. Neue Exportpaare werden gesondert verglichen. [Historische State-Nachprüfung](../out/qa/dsp-k31/Plugin-State-K3-Nachpruefung.csv) · [K.3.1-State-Vergleich](../out/qa/dsp-k31/Plugin-State-K31.csv)

Die Produktversion 1.0.1, Format 35 und das VSTi-FX-Testmaterial 0.3.0 stammen aus dem K.3-Stand. Die DSP- und Analyzertests prüfen den MCP-Katalog und die DSP-Werkzeuge über die vorhandenen Schnittstellen. Der Test der VST3-Zuordnung lädt eine Kopie mit Pfaden der jeweils anderen Plattform. Die zusätzliche Versionsprüfung deckt installierte und absichtlich nicht verfügbare Versionsangaben nativ und isoliert ab.

| Windows-Build | Gerichtete Tests | PASS | Bekannte Fehler |
| --- | ---: | ---: | ---: |
| MSVC Release | 57 | 49 | 8 |
| MSVC Debug | 55 | 49 | 6 |
| Linux GCC Release im Hyper-V-Gast | 63 | 62 | 1 |
| Linux Clang Release im Hyper-V-Gast | 63 | 62 | 1 |

Die nachgeprüften Windows-Fehler stimmen mit dem bisherigen Cluster- und MCP-Ordnerbestand überein. Alle 16 korrigierten Windows-DJ-GUI-Build-Test-Paare bestanden. Die DSP-Tests, der 461-Werkzeuge-Katalog, die 13 DSP-Werkzeuge und der Cross-Platform-Projekttest bestanden in beiden Builds. [Windows Release](../out/qa/dsp-k31/regression/windows-release/ctest.xml) · [Windows Debug](../out/qa/dsp-k31/regression/windows-debug/ctest.xml)

GCC und Clang bestanden im Gast die DSP-, Engine-, Format-, MCP-Schema- und Cross-Platform-Prüfungen. Der GUI-Test für den DSP-Monitor reproduzierte in beiden Builds den bekannten Linux-Befund. Die Linux-Debug-Konfigurationen der K.3-Maschine Ubuntu worker konnten auf dieser Maschine nicht nachgeprüft werden. [Linux GCC Release](../out/qa/dsp-k31/regression/gcc-release/) · [Linux Clang Release](../out/qa/dsp-k31/regression/clang-release/)

Die Linux-Projektkopie ließ sich unter Windows nativ und bei der gerichteten Wiederholung auch isoliert zuordnen und exportieren. Der erste isolierte Export war während paralleler QA-Arbeit beim Laden von VSTi-FX Chorus gescheitert. Isolierte Vorläufe mit Basic und dem 16er-Graphen scheiterten unter paralleler Build-Last auch mit dem unveränderten K.3-Harness. Nach Ende der Windows-Builds bestanden Basic und der gleichmäßige 8er-Graph die isolierten Kurzläufe. Die Windows-Projektkopie ließ sich im Linux-Gast mit GCC nativ und isoliert sowie mit Clang nativ zuordnen und exportieren. Die Versionsprüfungen deckten die installierte und die absichtlich fehlende Version jeweils nativ und isoliert ab. [Windows-VST3-Zuordnung](../out/qa/dsp-k31/windows-k31/compat/) · [Isolierte Windows-Wiederholung](../out/qa/dsp-k31/windows-retest/compat/) · [Linux-GCC-Zuordnung](../out/qa/dsp-k31/vm-gcc-release/compat/) · [Linux-Clang-Zuordnung](../out/qa/dsp-k31/vm-clang-release/compat/)

Fünf vergleichbare Windows-Referenzexporte sind PCM-bytegleich mit dem neu erzeugten K.3-Vergleich. Die K.3.1-WAVs für QA project B und Mixed QA sind markierte Ausschnitte. Sie ergänzen die fünf vollständigen Exporte. Alle sieben Windows-Dateien wurden auf nichtendliche PCM-Werte geprüft. [WAV-Abgleich](../out/qa/dsp-k31/Offline-PCM-Vorher-Nachher.csv) · [WAV-Dateiliste](../out/qa/dsp-k31/Referenz-WAVs.csv)

Basic und EDM wurden auch mit GCC im Linux-Gast exportiert. Bei gleicher Rate und Framezahl betrug die maximale PCM-Abweichung zu Windows rund 1,49 × 10⁻⁸ für Basic und 1,23 × 10⁻⁵ für EDM. [Plattformübergreifender PCM-Abgleich](../out/qa/dsp-k31/Offline-Plattformvergleich.csv)

Der QA project B-Export meldete fünf abweichende Zustandsdaten zwischen den beiden Speichervorgängen. Betroffen sind Battery 4 (Slot 24), Absynth 6 (46 und 49) sowie Kontakt 8 (47 und 56). Dieselben fünf Slots änderten sich auch bei zwei Speichervorgängen ohne Export, sowohl mit K.3 als auch mit K.3.1. Die Abweichungen sind damit als vorbestehendes Serialisierungsverhalten dieser Projektkopie belegt. Die 706 historischen Zustandsvergleiche waren sämtlich bytegleich. [State-Einzelvergleich](../out/qa/dsp-k31/Plugin-State-K31.csv)
