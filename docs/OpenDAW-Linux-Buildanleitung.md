# OpenDAW 1.0.1 – Linux-Testbuilds

Die Phase-I-Builds liegen auf `Ubuntu worker` unter `/home/qa/OpenDAW-1.0.1-Multicore-QA`. Das vollständige Übertragene Archiv enthält 3.562 Dateien des Quell-Exports und die getrennten QA-Eingaben. Auf beiden Systemen wurden zusätzlich alle 3.388 Einträge des H.1-Manifests geprüft.

| Build | Build-Verzeichnis | Hauptprogramm relativ dazu |
| --- | --- | --- |
| GCC Debug | `build/gcc-debug` | `src/app/OpenDAW_artefacts/Debug/OpenDAW` |
| GCC Release | `build/gcc-release` | `src/app/OpenDAW_artefacts/Release/OpenDAW` |
| Clang Debug | `build/clang-debug` | `src/app/OpenDAW_artefacts/Debug/OpenDAW` |
| Clang Release | `build/clang-release` | `src/app/OpenDAW_artefacts/Release/OpenDAW` |

```bash
cd /home/qa/OpenDAW-1.0.1-Multicore-QA
./run/build.sh gcc Debug
./run/build.sh gcc Release
./run/build.sh clang Debug
./run/build.sh clang Release
```

Der Treiber setzt `OPENDAW_BUILD_APP=ON`, `BUILD_TESTING=ON`, `OPENDAW_ENABLE_GUI_SMOKE_TEST=ON` und `CMAKE_EXPORT_COMPILE_COMMANDS=ON`. Ninja baut den Standardtarget der vollständigen Konfiguration. CMake-Cache, Kompilierbefehle und ausführliches Build-Protokoll bleiben pro Konfiguration erhalten. Debug verwendet die Debug-Einstellungen von CMake und JUCE. Release verwendet die regulären Release-Einstellungen. Die in CTest registrierten Fälle werden mit ihrem regulären Prüfverhalten gestartet. Die 1.705 Testeinträge pro Konfiguration besitzen kein gesetztes `DISABLED`-Attribut.

Der Scanner und der MCP-Server stehen für den App-Betrieb neben `OpenDAW`. Die Linux-VST3-Isolation nutzt den Scanner-Helper mit `--isolated-host`. Die ursprünglichen Cluster-Targets `OpenDAW-Cluster-Worker` und `OpenDAW-Cluster-Compute` liegen im Teilbaum `src/bridge`. Auslieferungsnachweise für Übertragene Quellen und lokale ELF-/Bibliotheksdateien stehen unter `results`.

```bash
./run/launch.sh gcc-release
OPENDAW_QA_XVFB=1 ./run/launch.sh gcc-debug
OPENDAW_QA_TEST_RUN=clang-release-neulauf ./run/test.sh clang-release
```

`run/launch.sh` legt für jeden Aufruf ein eigenes Anwendungsprofil und ein kurzes, privates Verzeichnis für Linux-IPC an. Für GUI- und MCP-Kombinationstests werden Anwendung und Client mit denselben Profilvariablen gestartet. `run/test.sh` startet CTest auf einem eigenen Xvfb-Display. Die QA-Werkzeuge bleiben im isolierten Entwicklungsverzeichnis. Ein neuer Lauf erhält über `OPENDAW_QA_TEST_RUN` einen eigenen Ergebnisordner. Bereits vorhandene JUnit-Dateien zum gewählten Namen werden standardmäßig wiederverwendet.

Die erste Clang-Kompilierung des bytegleichen H.1-Quellstands scheiterte in `C39Tools.cpp`. Phase I initialisiert den vorhandenen Editorvorgang jetzt direkt. Der neue Vorgang erhält weiterhin dieselbe Session und dieselbe ausgewählte Ansicht. Die Quelländerung ist im Delta zum H.1-Manifest dokumentiert. [Portabilitätsstelle](../src/bridge/C39Tools.cpp)

Die Linux-Portierung umfasst außerdem den Lebenszyklus lokaler VST3-Worker und den Zeitstempelvergleich der DSP-Einstellungsdatei. Der bisherige Start-Thread konnte auf Linux den Worker unbeabsichtigt mit beenden. Der Worker wird jetzt von demselben Thread gestartet, der ihn bis zur Freigabe überwacht. Der Nachweis erfasst absichtlichen Startup-Timeout, Bereinigung, erneuten Start, PCM und State-Capture. [Linux-man-pages zu PR_SET_PDEATHSIG](https://man7.org/linux/man-pages/man2/PR_SET_PDEATHSIG.2const.html)

Für die DSP-Voreinstellungen verwendet der Dienst die Dateisystem-Zeitauflösung. Der Test ersetzt die Datei gezielt zweimal innerhalb derselben Sekunde. Die Verarbeitung bleibt auf dem Control-Thread. Die UTF-8-Korrekturen und der Wiederherstellungsschritt für die originalgetreue Rechtschreib-Fixture sind im Quell-Delta erfasst. MSVC-Syntaxprüfungen deckten die gemeinsam geänderten Produkt-Übersetzungseinheiten ab. [Gerätedienst](../src/devices/JuceAudioService.cpp) · [VST3-Worker-Lebenszyklus](../src/plugins/LocalVst3Processor.h)

Die Build-Protokolle, Prüfsummen für 1.076 ELF-Dateien oder statische Bibliotheken und Startskripte sind auch in der Nachweissammlung verfügbar. `Ubuntu worker` hält die vier vollständigen Build-Verzeichnisse. [GCC Debug](../out/qa/dsp-i/evidence/logs/gcc-debug-build.log) · [GCC Release](../out/qa/dsp-i/evidence/logs/gcc-release-build.log) · [Clang Debug](../out/qa/dsp-i/evidence/logs/clang-debug-build.log) · [Clang Release](../out/qa/dsp-i/evidence/logs/clang-release-build.log) · [QA-Startskript](../out/qa/dsp-i/evidence/run/launch.sh) · [Binärprüfsummen](../out/qa/dsp-i/evidence/results/testbuild-binaries.sha256)
