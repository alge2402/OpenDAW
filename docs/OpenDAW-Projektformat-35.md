# Projektformat 35

OpenDAW bleibt bei Produktversion 1.0.1. Der Parser akzeptiert Projektformate 1 bis 35. Format 35 speichert eine optionale VST3-Version neben der Modul- und Klassenidentität. Der Writer wählt weiterhin ein älteres Format, wenn die Projektdaten sämtliche dafür geltenden Voraussetzungen erfüllen. Der DSP-Plan ist eine Laufzeitstruktur und schreibt keine neuen Projektfelder.

Ein älterer OpenDAW-Build mit Formatgrenze 34 prüft zuerst die Versionsnummer. Er quittiert eine Format-35-Datei mit `unsupportedVersion` und bricht die Übernahme des Projekts ab. Projektdateien oberhalb der alten projektweiten 64-Slot-Grenze sind zusätzlich von der früheren Modellvalidierung betroffen.

Der native Direktexport mit plattformfremden Pfaden lieferte auf Windows QA, dem Ubuntu worker und der VM jeweils 192.000 Stereoframes. Die beiden Ubuntu-Dateien lieferten denselben PCM-Inhalt. Im Paarvergleich Windows–Ubuntu lagen die maximale absolute Sample-Differenz bei 1,226 × 10⁻⁵ und die quadratische mittlere Differenz bei 1,647 × 10⁻⁶. Es traten keine ungültigen Samples auf. [PCM-Vergleich](../out/qa/dsp-k3/Offline-Plattformvergleich.csv)

Die Prüfung mit dem archivierten Windows-Build aus Phase K bestätigte die alte Formatgrenze im Betrieb. Der Build verwarf die neue Format-35-QA-Kopie beim Öffnen und lud die Basic-Projektkopie im Format 22. K.3 öffnete dieselbe Format-35-Datei erfolgreich. Das Protokoll enthält die Prüfsummen der beiden Testprogramme und der Projektkopien. [Protokoll der Formatprüfung](../out/qa/dsp-k3/regression/windows-format-control/project-formats.csv)
