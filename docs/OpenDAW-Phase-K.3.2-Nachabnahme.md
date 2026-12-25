# OpenDAW 1.0.1 – Nachabnahme Phase K.3.2

**Stand: 23. Dezember 2026. Abnahme nicht erteilt.** Die native Submix-Fristverletzung wurde mit einem weiteren 15-s-Lauf reproduziert und bleibt offen. Phase K.4 wurde nicht begonnen.

## Quell- und QA-Stand

Das angegebene Quellverzeichnis enthält keinen `.git`-Arbeitsbaum. Der vorhandene K.3.2-Quellcodeabgleich nennt acht Engine- und Testdateien mit Änderungen gegenüber K.3.1. Die Nachabnahme verwendet ein neues Verzeichnis unter `out/qa/dsp-k32-nachabnahme-20261223`; frühere QA-Ausgaben wurden nicht überschrieben.

## Ergebnisse

| Bereich | Ergebnis | Nachweis |
| --- | --- | --- |
| Native Submix-Inserts, 2.048 Frames | `FAIL` im neuen 15-s-Replay reproduziert: 1 Worker-Fristverletzung, 256 Stummframes | `../out/qa/dsp-k32-nachabnahme-20261223/historischer-native-submix-15s.csv` |
| Isolierte Submix-Inserts, 2.048 Frames | Historischer 10-Minuten-Nachweis `PASS`, 14.063 Callbacks; nicht wiederholt | K.3.2-Abnahmebericht und Originalprotokolle |
| DSP-Worker- und Scheduler-Regressionen, Windows Release | `PASS`, 26/26 | `../out/qa/dsp-k32-nachabnahme-20261223/logs/dsp-unit-regression.xml` |
| Windows Release, vollständige CTest-Suite | Nach gezielten Wiederholungen 1.831/1.839 bestanden, 8 fehlgeschlagen | `../out/qa/dsp-k32-nachabnahme-20261223/logs/windows-release-ctest.log` und `release-environment-recheck.xml` |
| Windows Debug Build | `PASS` nach Initialisierung der vorhandenen MSVC-x64-Umgebung | `../out/qa/dsp-k32-nachabnahme-20261223/logs/windows-debug-build-vsenv.log` |
| Windows Debug, vollständige CTest-Suite | `INCOMPLETE`, bei 476/1.839 gestoppt, nachdem GUI-Eingaben wiederholt wegen Vordergrund/Überdeckung abgewiesen wurden | `../out/qa/dsp-k32-nachabnahme-20261223/logs/windows-debug-ctest.log` |
| Ubuntu-VM und Ubuntu worker | Aktuelle Wiederholung `BLOCKED`; historischer Ubuntu Release: 1.672/1.680 bestanden, acht offen | Historische K.3.2-Zahlen sind erhalten; aktuelle Abweichungen stehen im Regression-Nachabnahmebericht |

Die acht verbleibenden Windows-Release-Fälle sind laut dem vorhandenen K.3.2-78-Fallabgleich vor K.3 bekannte `Altfehler`; einige frühere kontrollierte Wiederholungen bestanden. Sie blieben in der gezielten Nachabnahme offen und sind nicht als neue Regression der DSP-Engine klassifiziert. Einzelfallhistorie und aktuelle Diagnose: `../out/qa/dsp-k32-nachabnahme-20261223/Regression-Offene-Releasefaelle.csv`.

Die historische K.3.2-Abnahme bleibt unverändert: 32 unabhängige native Effekte bei 480 Frames und 64 isolierte Submix-Inserts bei 2.048 Frames bestanden je zehn Minuten. Die früheren EDM-, Mischrouting- und anderen Langzeitergebnisse gelten ausschließlich als historische Nachweise. Es wurden keine neuen Läufe über 15 Minuten gestartet.

## Kompatibilität und Schutzregeln

Die historischen K.3.2-Kompatibilitätsnachweise für 706 Plugin-State-Paare und 450 Audioexporte sind unverändert erhalten; es wurden keine Quelländerungen in OpenDAW, VSTi-FX oder VSTi-Synth vorgenommen. Version 1.0.1, Format 35, die dokumentierte 461-Werkzeuge-/13-DSP-Werkzeuge-Oberfläche, VST3-Zuordnung und 1.024-Instanzen-Grenze wurden nicht geändert. Die bestehende Multiplattform-Zuordnung und Plugin-State-Nachweise sind aus K.3.2 übernommen.

## Abnahmeentscheidung

`FAIL / offen`: Der native Test verletzt die Worker-Frist und löst den vorgesehenen Schutzstopp aus. Worker-Fristverletzungen oder Stummframes wurden nicht versteckt; Schutzmechanismen und Zeitbudgets wurden nicht gelockert. Die Diagnose belegt späte Worker-Fortsetzungen, isoliert aber noch keine sichere und ausreichend getestete Quellkorrektur. Eine Empfehlung, den nativen 64er-Fall freizugeben, ist daher nicht gerechtfertigt.
