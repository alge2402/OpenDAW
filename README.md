# OpenDAW 1.0.0

[English](#english) · [Deutsch](#deutsch)

## English

OpenDAW is a desktop digital audio workstation for Windows and Ubuntu. It supports audio and MIDI editing, VST3 hosting, audio export, and local or remote MCP connections.

- [Installers and release notes](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.0)
- [English manual](docs/manual/en/README.md)
- [German manual](docs/manual/de/README.md)

### License

The OpenDAW source code is licensed under [GNU AGPL-3.0-only](LICENSE). The bundled JUCE modules are distributed under AGPLv3. The individual license files and [third-party notices](docs/THIRD_PARTY.md) apply to their respective components.

### Build

Use the `v1.0.0` tag. The source archive includes the application, the MCP server, the VST3 scanner, Cluster Compute, Cluster Worker, the LAME encoder, the pinned JUCE source, and the other bundled dependencies. Run the following commands from the project root. A fresh copy of the source is sufficient for the build.

#### Windows x64

You need Visual Studio Build Tools with the C++ desktop workload and Windows SDK, CMake 3.24 or newer, Ninja, and Python 3.11 or newer. Building the installer also requires NSIS 3.12. Run these commands in an x64 Developer PowerShell.

```powershell
cmake --preset x64-release -DBUILD_TESTING=OFF "-DOPENDAW_JUCE_SOURCE_DIR=$PWD/out/vendor/juce"
cmake --build --preset x64-release --parallel --target OpenDAW OpenDAWClusterWorker
python -m pip install -r scripts/requirements-rc6-help.txt
python scripts/render-rc6-help.py out/manual-html
```

Replace the example paths in the two variables with the local NSIS path and the x64 `Microsoft.VC*.CRT` directory from Visual Studio Build Tools.

```powershell
$makensis = 'C:/Program Files (x86)/NSIS/makensis.exe'
$vcRedist = 'C:/path/to/x64/Microsoft.VC145.CRT'
python scripts/package-final.py --source . --app out/build/x64-release/src/app/OpenDAW_artefacts/Release --bridge out/build/x64-release/src/bridge --manual out/manual-html --notes RELEASE_NOTES.md --manifest SOURCE_MANIFEST-public.json --makensis $makensis --vc-redist $vcRedist --output out/dist
```

The script creates `out/dist/OpenDAW-1.0.0-Windows-x64-Setup.exe`. The NSIS source is in [scripts/OpenDAW.nsi](scripts/OpenDAW.nsi).

#### Ubuntu 24.04 x64

You need GCC with C++20 support, CMake 3.24 or newer, Ninja, Python 3.11 or newer, `dpkg-deb`, and the native development libraries.

```sh
sudo apt install build-essential cmake ninja-build pkg-config python3-venv dpkg-dev   libasound2-dev libx11-dev libxcomposite-dev libxext-dev libxrandr-dev   libxinerama-dev libxcursor-dev libxrender-dev libfreetype-dev   libfontconfig1-dev libgl1-mesa-dev
cmake --preset linux-x64-release -DBUILD_TESTING=OFF "-DOPENDAW_JUCE_SOURCE_DIR=$PWD/out/vendor/juce"
cmake --build --preset linux-x64-release --parallel --target OpenDAW OpenDAWClusterWorker
python3 -m venv .venv
.venv/bin/python -m pip install -r scripts/requirements-rc6-help.txt
.venv/bin/python scripts/render-rc6-help.py out/manual-html
.venv/bin/python scripts/package-final.py --source . --app out/build/linux-x64-release/src/app/OpenDAW_artefacts/Release --bridge out/build/linux-x64-release/src/bridge --manual out/manual-html --notes RELEASE_NOTES.md --manifest SOURCE_MANIFEST-public.json --output out/dist
```

The script creates `out/dist/OpenDAW-1.0.0-Linux-x64.deb` with a desktop entry, launcher, and package metadata. Install it with `sudo apt install ./out/dist/OpenDAW-1.0.0-Linux-x64.deb`.

#### Source and published installers

Both published installers contain a copy of [SOURCE_MANIFEST-final.json](SOURCE_MANIFEST-final.json). Its SHA-256 digest is `726378d21a61ed69eab5985ddc87a9b77a7b82b4dd93339cf37a37cee4fdb45e`. The tag identifies the application source, build inputs, and installer recipes used for the release. The public source archive adapts machine-specific examples in test code and documentation. [SOURCE_MANIFEST-public.json](SOURCE_MANIFEST-public.json) records the files at tag `v1.0.0`, excluding the manifest itself.

The published installers are the original release files. The packaging scripts accept local toolchain and system library paths. Toolchain and runtime versions, as well as packaging metadata, can affect the SHA-256 digests of packages built locally.

## Deutsch

OpenDAW ist eine Desktop-DAW für Windows und Ubuntu mit Audio- und MIDI-Bearbeitung, VST3-Hosting, Audioexport und einer lokalen oder entfernten MCP-Schnittstelle.

- [Installer und Release Notes](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.0)
- [Deutsches Handbuch](docs/manual/de/README.md)
- [English manual](docs/manual/en/README.md)

### Lizenz

Der eigene OpenDAW-Quellcode steht unter [GNU AGPL-3.0-only](LICENSE). Für die eingebundenen JUCE-Module gilt AGPLv3. Die [Drittanbieterhinweise](docs/THIRD_PARTY.md) und die Lizenzdateien der einzelnen Komponenten gelten für die jeweiligen Drittanbieterdateien.

### Build

Verwende den Tag `v1.0.0`. Das Archiv enthält die Anwendung, den MCP-Server, den VST3-Scanner, Cluster Compute und Cluster Worker, den LAME-Encoder, die gepinnte JUCE-Quelle und weitere mitgelieferte Abhängigkeiten. Die folgenden Befehle führst du im Projektstamm aus. Für den eigentlichen Build sind weder Benutzerprofile noch ein früheres OpenDAW-Paket erforderlich.

#### Windows x64

Benötigt werden Visual Studio Build Tools mit der C++-Desktop-Workload und Windows SDK, CMake ab 3.24, Ninja, Python ab 3.11 und für das Setup NSIS 3.12. Öffne eine x64 Developer PowerShell und führe aus:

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

#### Ubuntu 24.04 x64

Benötigt werden GCC mit C++20, CMake ab 3.24, Ninja, Python ab 3.11, `dpkg-deb` und die nativen Entwicklungsbibliotheken.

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

#### Zuordnung zu den veröffentlichten Installern

Beide freigegebenen Installer enthalten eine Kopie von [SOURCE_MANIFEST-final.json](SOURCE_MANIFEST-final.json). SHA-256 dieses Manifests ist `726378d21a61ed69eab5985ddc87a9b77a7b82b4dd93339cf37a37cee4fdb45e`. Der Tag enthält die zugehörigen Produktionsquellen, Build-Eingaben und Installer-Rezepte. Für die Veröffentlichung wurden interne QA-Berichte und Automatisierungen weggelassen und maschinenspezifische Beispiele in Testquellcode und Dokumentation angepasst. Die ursprünglichen Installer wurden unverändert übernommen. [SOURCE_MANIFEST-public.json](SOURCE_MANIFEST-public.json) erfasst die Dateien des Tags `v1.0.0` ohne das Manifest selbst.

Die Installer-Buildskripte sind für lokale Toolchains und Systembibliotheken parametrisiert. Toolchain- und Laufzeitversionen sowie Verpackungsmetadaten können die Prüfsummen selbst gebauter Pakete beeinflussen.
