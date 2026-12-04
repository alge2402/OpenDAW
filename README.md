# OpenDAW 1.0.0

OpenDAW ist eine Desktop-DAW f?r Windows und Ubuntu mit Audio- und MIDI-Bearbeitung, VST3-Hosting, Audioexport und einer lokalen oder entfernten MCP-Schnittstelle.

- [Installer und Release Notes](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.0)
- [Deutsches Handbuch](docs/manual/de/README.md)
- [English manual](docs/manual/en/README.md)

## Lizenz

Der eigene OpenDAW-Quellcode steht unter [GNU AGPL-3.0-only](LICENSE). F?r die eingebundenen JUCE-Module gilt AGPLv3. Die [Drittanbieterhinweise](docs/THIRD_PARTY.md) und die Lizenzdateien der einzelnen Komponenten gelten f?r die jeweiligen Drittanbieterdateien.

## Build

Verwende den Tag `v1.0.0`. Das Archiv enth?lt die Anwendung, den MCP-Server, den VST3-Scanner, Cluster Compute und Cluster Worker, den LAME-Encoder, die gepinnte JUCE-Quelle und weitere mitgelieferte Abh?ngigkeiten. Die folgenden Befehle f?hrst du im Projektstamm aus. F?r den eigentlichen Build sind weder Benutzerprofile noch ein fr?heres OpenDAW-Paket erforderlich.

### Windows x64

Ben?tigt werden Visual Studio Build Tools mit der C++-Desktop-Workload und Windows SDK, CMake ab 3.24, Ninja, Python ab 3.11 und f?r das Setup NSIS 3.12. ?ffne eine x64 Developer PowerShell und f?hre aus:

```powershell
cmake --preset x64-release -DBUILD_TESTING=OFF "-DOPENDAW_JUCE_SOURCE_DIR=$PWD/out/vendor/juce"
cmake --build --preset x64-release --parallel --target OpenDAW OpenDAWClusterWorker
python -m pip install -r scripts/requirements-rc6-help.txt
python scripts/render-rc6-help.py out/manual-html
```

Ersetze in den beiden Variablen die Beispielpfade durch den lokalen NSIS-Pfad und den x64-Ordner `Microsoft.VC*.CRT` aus den Visual Studio Build Tools.

```powershell
$makensis = 'C:/Program Files (x86)/NSIS/makensis.exe'
$vcRedist = 'C:/path/to/x64/Microsoft.VC145.CRT'
python scripts/package-final.py --source . --app out/build/x64-release/src/app/OpenDAW_artefacts/Release --bridge out/build/x64-release/src/bridge --manual out/manual-html --notes RELEASE_NOTES.md --manifest SOURCE_MANIFEST-public.json --makensis $makensis --vc-redist $vcRedist --output out/dist
```

Das Skript erzeugt `out/dist/OpenDAW-1.0.0-Windows-x64-Setup.exe`. Der NSIS-Quelltext steht in [scripts/OpenDAW.nsi](scripts/OpenDAW.nsi).

### Ubuntu 24.04 x64

Ben?tigt werden GCC mit C++20, CMake ab 3.24, Ninja, Python ab 3.11, `dpkg-deb` und die nativen Entwicklungsbibliotheken.

```sh
sudo apt install build-essential cmake ninja-build pkg-config python3-venv dpkg-dev   libasound2-dev libx11-dev libxcomposite-dev libxext-dev libxrandr-dev   libxinerama-dev libxcursor-dev libxrender-dev libfreetype-dev   libfontconfig1-dev libgl1-mesa-dev
cmake --preset linux-x64-release -DBUILD_TESTING=OFF "-DOPENDAW_JUCE_SOURCE_DIR=$PWD/out/vendor/juce"
cmake --build --preset linux-x64-release --parallel --target OpenDAW OpenDAWClusterWorker
python3 -m venv .venv
.venv/bin/python -m pip install -r scripts/requirements-rc6-help.txt
.venv/bin/python scripts/render-rc6-help.py out/manual-html
.venv/bin/python scripts/package-final.py --source . --app out/build/linux-x64-release/src/app/OpenDAW_artefacts/Release --bridge out/build/linux-x64-release/src/bridge --manual out/manual-html --notes RELEASE_NOTES.md --manifest SOURCE_MANIFEST-public.json --output out/dist
```

Das Skript erzeugt `out/dist/OpenDAW-1.0.0-Linux-x64.deb` mit Desktop-Eintrag, Startskript und den Paketmetadaten. Installiere es mit `sudo apt install ./out/dist/OpenDAW-1.0.0-Linux-x64.deb`.

### Zuordnung zu den ver?ffentlichten Installern

Beide freigegebenen Installer enthalten eine Kopie von [SOURCE_MANIFEST-final.json](SOURCE_MANIFEST-final.json). SHA-256 dieses Manifests ist `726378d21a61ed69eab5985ddc87a9b77a7b82b4dd93339cf37a37cee4fdb45e`. Der Tag enth?lt die zugeh?rigen Produktionsquellen, Build-Eingaben und Installer-Rezepte. F?r die Ver?ffentlichung wurden interne QA-Berichte und Automatisierungen weggelassen und maschinenspezifische Beispiele in Testquellcode und Dokumentation angepasst. Die urspr?nglichen Installer wurden unver?ndert ?bernommen. [SOURCE_MANIFEST-public.json](SOURCE_MANIFEST-public.json) erfasst die Dateien des ?ffentlichen Quellstands ohne das Manifest selbst.

Die Installer-Buildskripte sind f?r lokale Toolchains und Systembibliotheken parametrisiert. Toolchain- und Laufzeitversionen sowie Verpackungsmetadaten k?nnen die Pr?fsummen selbst gebauter Pakete beeinflussen.
