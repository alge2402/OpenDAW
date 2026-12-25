# OpenDAW 1.0.1 Final

<img src="assets/icons/OpenDAW.ico" width="56" alt="OpenDAW">

[English](#english) · [Deutsch](#deutsch) · [Official website / Offizielle Webseite](https://alge2402.github.io/OpenDAW/) · [GitHub Release](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.1)

![The OpenDAW 1.0.1 arranger with MIDI clips](docs/manual/assets/arranger.png)

## English

OpenDAW is an open-source digital audio workstation for Windows 11 x64 and Ubuntu 24.04 LTS x86_64. Arrange audio and MIDI, mix with automation, use the sampler, SoundFonts and VST3 plugins, and export audio. Local multicore DSP, cluster processing and MCP support extend the editing and rendering workflow.

- [Windows and Ubuntu downloads](https://alge2402.github.io/OpenDAW/downloads.html) · [Install and update](https://alge2402.github.io/OpenDAW/documentation.html#install) · [System requirements](https://alge2402.github.io/OpenDAW/system-requirements.html)
- [English manual](docs/manual/en/README.md) · [HTML and PDF](https://alge2402.github.io/OpenDAW/manual.html) · [MCP tool reference](docs/manual/en/mcp-reference.md) · [Cluster setup](docs/manual/en/11-cluster.md)
- [What’s new](docs/release/1.0.1/OpenDAW-1.0.0-to-1.0.1-Change-Report.md) · [Changelog](CHANGELOG.md) · [Known limitations](docs/manual/en/20-validation.md) · [Build provenance](docs/release/1.0.1/BUILD-PROVENANCE.md)

Use Windows NSIS setup for a fresh installation and the separate NSIS update for an existing installation. The two Ubuntu DEBs are byte-identical. Both platforms also have portable downloads. The original OpenDAW 1.0.0 packages remain in the [release archive](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.0).

### License

The OpenDAW source code is under [GNU AGPL-3.0-only](LICENSE). The bundled JUCE modules use AGPLv3. See the [third-party notices](THIRD_PARTY_NOTICES.md) and the license files supplied with the packages.

### Build

The source download and checkout include the JUCE snapshot. If you extract the separate JUCE archive, pass its path to `OPENDAW_JUCE_SOURCE_DIR`. The repository checkout already includes the JUCE snapshot at `out/vendor/juce`. The release also provides the corresponding LAME source.

Use this 1.0.1 checkout. The repository checkout includes the application, the MCP server, the VST3 scanner, Cluster Compute, Cluster Worker, the LAME encoder, the pinned JUCE source, and the other bundled dependencies. Run the following commands from the project root. A fresh copy of the source is sufficient for the build.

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
python scripts/release-source.py --manifest out/source-manifest.json
python scripts/package-final.py --source . --app out/build/x64-release/src/app/OpenDAW_artefacts/Release --bridge out/build/x64-release/src/bridge --manual out/manual-html --notes RELEASE_NOTES_1.0.1.md --manifest out/source-manifest.json --update-from 1.0.0 --makensis $makensis --vc-redist $vcRedist --output out/dist
```

The script creates `out/dist/OpenDAW-1.0.1-Windows-x64-Setup.exe`. The NSIS source is in [scripts/OpenDAW.nsi](scripts/OpenDAW.nsi).

#### Ubuntu 24.04 x64

You need GCC with C++20 support, CMake 3.24 or newer, Ninja, Python 3.11 or newer, `dpkg-deb`, and the native development libraries.

```sh
sudo apt install build-essential cmake ninja-build pkg-config python3-venv dpkg-dev   libasound2-dev libx11-dev libxcomposite-dev libxext-dev libxrandr-dev   libxinerama-dev libxcursor-dev libxrender-dev libfreetype-dev   libfontconfig1-dev libgl1-mesa-dev libsqlite3-dev
cmake --preset linux-x64-release -DBUILD_TESTING=OFF "-DOPENDAW_JUCE_SOURCE_DIR=$PWD/out/vendor/juce"
cmake --build --preset linux-x64-release --parallel --target OpenDAW OpenDAWClusterWorker
python3 -m venv .venv
.venv/bin/python -m pip install -r scripts/requirements-rc6-help.txt
.venv/bin/python scripts/render-rc6-help.py out/manual-html
.venv/bin/python scripts/release-source.py --manifest out/source-manifest.json
.venv/bin/python scripts/package-final.py --source . --app out/build/linux-x64-release/src/app/OpenDAW_artefacts/Release --bridge out/build/linux-x64-release/src/bridge --manual out/manual-html --notes RELEASE_NOTES_1.0.1.md --manifest out/source-manifest.json --update-from 1.0.0 --output out/dist
```

The script creates `out/dist/OpenDAW-1.0.1-Linux-x86_64.deb` with a desktop entry, launcher, and package metadata. Install it with `sudo apt install ./out/dist/OpenDAW-1.0.1-Linux-x86_64.deb`.

#### Source and packages

Pass `--archive out/dist/OpenDAW-1.0.1-Source.tar.gz` to `release-source.py` to archive the current commit. Each package includes `SOURCE_MANIFEST.json` with the checkout checksums and `BUILD_INFO.json` with the source commit and binary checksums. Toolchains and runtime libraries can affect package checksums. The packaging command also builds a portable archive and a separate updater from 1.0.0.

## Deutsch

OpenDAW ist eine quelloffene Audio-Workstation für Windows 11 x64 und Ubuntu 24.04 LTS x86_64. Audio und MIDI arrangieren, mit Automation mischen, Sampler, SoundFonts und VST3-Plug-ins einsetzen und Audio exportieren. Multicore-DSP, Cluster-Verarbeitung und MCP ergänzen Bearbeitung und Rendering.

- [Downloads für Windows und Ubuntu](https://alge2402.github.io/OpenDAW/de/downloads.html) · [Installation und Update](https://alge2402.github.io/OpenDAW/de/documentation.html#install) · [Systemvoraussetzungen](https://alge2402.github.io/OpenDAW/de/system-requirements.html)
- [Deutsches Handbuch](docs/manual/de/README.md) · [HTML und PDF](https://alge2402.github.io/OpenDAW/de/manual.html) · [MCP-Werkzeugreferenz](docs/manual/de/mcp-reference.md) · [Cluster einrichten](docs/manual/de/11-cluster.md)
- [Neu in 1.0.1](docs/release/1.0.1/OpenDAW-1.0.0-zu-1.0.1-Aenderungsbericht.md) · [Versionshistorie](CHANGELOG.md) · [Bekannte Einschränkungen](docs/manual/de/20-validation.md) · [Build-Provenienz](docs/release/1.0.1/BUILD-PROVENANCE.md)

Windows verwendet NSIS-Setup für die Erstinstallation und ein separates NSIS-Update für vorhandene Installationen. Die beiden Ubuntu-DEBs sind bytegleich. Für beide Plattformen gibt es Portable-Ausgaben. Die originalen Pakete zu 1.0.0 stehen im [Release-Archiv](https://github.com/alge2402/OpenDAW/releases/tag/v1.0.0).

### Lizenz

Der OpenDAW-Quellcode steht unter [GNU AGPL-3.0-only](LICENSE). Für die eingebundenen JUCE-Module gilt AGPLv3. Es gelten die [Drittanbieterhinweise](THIRD_PARTY_NOTICES.md) und die Lizenzdateien der einzelnen Komponenten.

### Build

Für den separaten Quellcodedownload entpacke das begleitende JUCE-Archiv und verwende seinen Pfad für `OPENDAW_JUCE_SOURCE_DIR`. Im Repository liegt die JUCE-Version unter `out/vendor/juce`. Der zugehörige LAME-Quellcode liegt ebenfalls separat beim Release.

Verwende diesen Quellstand für 1.0.1. Der Repository-Checkout enthält die Anwendung, den MCP-Server, den VST3-Scanner, Cluster Compute und Cluster Worker, den LAME-Encoder, die gepinnte JUCE-Quelle und weitere mitgelieferte Abhängigkeiten. Die folgenden Befehle führst du im Projektstamm aus. Für den eigentlichen Build sind weder Benutzerprofile noch ein früheres OpenDAW-Paket erforderlich.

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
python scripts/release-source.py --manifest out/source-manifest.json
python scripts/package-final.py --source . --app out/build/x64-release/src/app/OpenDAW_artefacts/Release --bridge out/build/x64-release/src/bridge --manual out/manual-html --notes RELEASE_NOTES_1.0.1.md --manifest out/source-manifest.json --update-from 1.0.0 --makensis $makensis --vc-redist $vcRedist --output out/dist
```

Das Skript erzeugt `out/dist/OpenDAW-1.0.1-Windows-x64-Setup.exe`. Der NSIS-Quelltext steht in [scripts/OpenDAW.nsi](scripts/OpenDAW.nsi).

#### Ubuntu 24.04 x64

Benötigt werden GCC mit C++20, CMake ab 3.24, Ninja, Python ab 3.11, `dpkg-deb` und die nativen Entwicklungsbibliotheken.

```sh
sudo apt install build-essential cmake ninja-build pkg-config python3-venv dpkg-dev   libasound2-dev libx11-dev libxcomposite-dev libxext-dev libxrandr-dev   libxinerama-dev libxcursor-dev libxrender-dev libfreetype-dev   libfontconfig1-dev libgl1-mesa-dev libsqlite3-dev
cmake --preset linux-x64-release -DBUILD_TESTING=OFF "-DOPENDAW_JUCE_SOURCE_DIR=$PWD/out/vendor/juce"
cmake --build --preset linux-x64-release --parallel --target OpenDAW OpenDAWClusterWorker
python3 -m venv .venv
.venv/bin/python -m pip install -r scripts/requirements-rc6-help.txt
.venv/bin/python scripts/render-rc6-help.py out/manual-html
.venv/bin/python scripts/release-source.py --manifest out/source-manifest.json
.venv/bin/python scripts/package-final.py --source . --app out/build/linux-x64-release/src/app/OpenDAW_artefacts/Release --bridge out/build/linux-x64-release/src/bridge --manual out/manual-html --notes RELEASE_NOTES_1.0.1.md --manifest out/source-manifest.json --update-from 1.0.0 --output out/dist
```

Das Skript erzeugt `out/dist/OpenDAW-1.0.1-Linux-x86_64.deb` mit Desktop-Eintrag, Startskript und den Paketmetadaten. Installiere es mit `sudo apt install ./out/dist/OpenDAW-1.0.1-Linux-x86_64.deb`.

#### Zuordnung zu den veröffentlichten Installern

Übergib `--archive out/dist/OpenDAW-1.0.1-Source.tar.gz` an `release-source.py`, um den aktuellen Commit zu archivieren. Jedes Paket enthält in `SOURCE_MANIFEST.json` Prüfsummen des verwendeten Checkouts und in `BUILD_INFO.json` den Quellcommit und Prüfsummen der Binärdateien. Toolchains und Laufzeitbibliotheken können die Paketpr?fsummen beeinflussen. Die Paketierung erzeugt zusätzlich ein portables Archiv und ein separates Update von 1.0.0.
