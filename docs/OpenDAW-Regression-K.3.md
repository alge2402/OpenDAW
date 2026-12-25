# Regression K.3

Die 21 DSP-Fälle umfassen Topologie, Ringpuffer und Graph, kontrollierte Fristverletzung, Sampler, SoundFont, VST3-Instrumente und -Effekte, Loop, Offline-Modi, Wiederanlauf und Slot-Kapazität. Die zusätzlichen Produkttests verwenden getrennte Testprofile. Der Vergleich bekannter Fehler beruht auf den Testnamen in den K.1- und K.2-Nachweisen und weist fehlende Vergleichsdaten ausdrücklich aus.

## Windows Release

Der erste volle Lauf meldete 1.804 PASS, 33 FAIL und einmal nicht ausgeführt bei insgesamt 1.838 registrierten Tests. In kontrollierten Wiederholungen bestanden 18 ursprünglich auffällige Fälle. Dazu gehören Managed und Durable MCP Transport, VST3-Relink, Analyzer, Clip-Edit und die Metadatenprüfungen. Für die Wiederholung wurden der vorhandene GM-SoundFont, die vorhandene Prüfbibliothek Mutagen und ein eigenes Testprofil verwendet.

Die sieben Cluster-Fehler waren bereits in K.1 protokolliert. Die Prüfung zur Liste freigegebener Plugin-Ordner scheiterte mit derselben Meldung auch mit dem unveränderten K.2-Programm. Acht DJ-GUI-Fälle testen gegen die alte Obergrenze 34. Der K.2-Kontrolllauf reproduzierte dieselbe Meldung. Die gültige Projektformatgrenze für K.3 bleibt 35.

Der alte VST3-Relink-Test hatte zwei gültige Bundle-Kopien registriert und danach eine automatische Wahl erwartet. Die K.3-Prüfung deckt mehrdeutige Pfade als erwarteten Fehler ab, hält den gespeicherten State fest und prüft das Laden nach Wiederherstellung des exakten lokalen Pfads. Der Produktionscode der Zuordnung behält die Regel aus K.2. [K.2-Kontrollläufe](../out/qa/dsp-k3/regression/windows-k2-control/control.csv) · [Fallvergleich](../out/qa/dsp-k3/Regression-Fallvergleich.csv)

Windows Release bestand die 461-Werkzeuge-Schemaprüfung `analyzer.schemas` sowie `dsp.mcp_tools` und `dsp.mcp_monitor`. Die 13 DSP-Werkzeuge wurden über den tatsächlichen MCP-Kanal geprüft. [Vollständiges CTest-Protokoll](../out/qa/dsp-k3/regression/windows-release/ctest.log)

## Ubuntu GCC und Clang Release

Beide vollständigen Release-Läufe meldeten je 1.667 PASS und dieselben zwölf FAIL bei je 1.679 registrierten Tests. Acht Fehler stammen aus der alten Format-34-Erwartung im DJ-GUI-Test. Die übrigen vier Fehler wurden mit unverändertem K.2 reproduziert. Das betrifft die beiden MCP-GUI-Tests, den Cluster-Mixer und den Cluster-Wiederanlauf. Die Wiederanlaufprüfung lief mit einem frisch aus dem verifizierten K.2-Quellarchiv gebauten GCC-Release-Testprogramm. [K.2-Kontrollläufe](../out/qa/dsp-k3/regression/gcc-release-k2-control/control.csv) · [GCC-Release-CTest](../out/qa/dsp-k3/regression/gcc-release/ctest.log)

## Vollständig ausgewertete Testkataloge

| Umgebung und Build | Registriert | PASS im Erstlauf | FAIL im Erstlauf | Durch Testumgebung blockiert |
| --- | ---: | ---: | ---: | ---: |
| Windows MSVC Release | 1.838 | 1.804 | 33 | 1 |
| Windows MSVC Debug | 1.838 | 1.798 | 40 | 0 |
| Ubuntu GCC Release | 1.679 | 1.667 | 12 | 0 |
| Ubuntu GCC Debug | 1.679 | 1.666 | 12 | 1 |
| Ubuntu Clang Release | 1.679 | 1.667 | 12 | 0 |
| Ubuntu Clang Debug | 1.679 | 1.663 | 12 | 4 |

Alle vier Linux-Suiten weisen nach den kontrollierten Wiederholungen dieselben zwölf bekannten Fehler auf. Beim Erstlauf ersetzte ein paralleler Build zeitweise die ausführbare Datei der jeweiligen Debug-Konfiguration. Der eine betroffene GCC-Fall und alle vier Clang-Fälle bestanden nach Fertigstellung der Builds. [GCC-Debug-Wiederholung](../out/qa/dsp-k3/logs/gcc-debug-controlled-retest.xml) · [Clang-Debug-Wiederholung](../out/qa/dsp-k3/logs/clang-debug-controlled-retest.xml)

Die fokussierte DSP-Suite bestand mit 21 von 21 Fällen in Windows Debug und Release, den vier Linux-Konfigurationen auf dem Ubuntu worker und den beiden Release-Builds in der Hyper-V-VM. Der Katalog mit 461 Werkzeugen und die 13 DSP-Werkzeuge wurden zusätzlich durch Produkt- und MCP-Tests geprüft. [Vollständige Regressionsartefakte](../out/qa/dsp-k3/regression/)

Insgesamt wurden 10.392 registrierte Fälle über die sechs Konfigurationen ausgewertet. 10.314 Build-Test-Paare bestanden im Erstlauf oder bei einer gerichteten Wiederholung. Die verbleibenden 78 Fälle sind durch bekannte K.2-Befunde, frühere Protokolle oder die Format-34-Erwartung im DJ-GUI-Test eingeordnet.

## Stacküberlauf im Windows-Debug-Testprogramm

Das Windows-Anwendungsprotokoll meldete für 26 Cluster-Performance-Fälle den Stacküberlaufcode `0xc00000fd`. Der Programmoffset liegt laut Symbolen in `_alloca_probe`. Die Unwind-Daten weisen für `main` 640.168 Byte und für den verschachtelten Aufruf `performanceCase` 297.544 Byte aus. Die ursprüngliche Testdatei reservierte 1.048.576 Byte. Die CMake-Einstellung erhöht die Stackreserve ausschließlich beim MSVC-Debug-Testprogramm `OpenDAWClusterMasterSyncTests`. Die Audio- und Worker-Fristen entsprechen dem bisherigen Test. [Ereignisprotokoll](../out/qa/dsp-k3/logs/windows-debug-cluster-crashes.csv) · [Stackdaten](../out/qa/dsp-k3/logs/windows-debug-cluster-stack.csv)

Die Wiederholung nach dem erneuten Linken führte alle 28 ausgewählten Fälle aus. 27 bestanden. Die Stacküberläufe traten in keinem Fall erneut auf. Der verbleibende Cluster-Wiederanlauffehler lieferte dieselbe Meldung wie die K.2-Gegenprobe. Der im Erstlauf auffällige Test mit drei Teilnehmern bestand bei der Wiederholung. [Windows-Debug-Wiederholung](../out/qa/dsp-k3/logs/windows-debug-controlled-retest.xml)

Von den übrigen Windows-Debug-Fehlern sind die Cluster- und Ordnerbefunde als bereits bekannt belegt. Acht DJ-GUI-Fälle enthalten die alte Format-34-Erwartung. Die Falltabelle hält Erstläufe und kontrollierte Nachprüfungen fest. [Fallvergleich](../out/qa/dsp-k3/Regression-Fallvergleich.csv)
