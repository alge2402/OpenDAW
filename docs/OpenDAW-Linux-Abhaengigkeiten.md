# OpenDAW 1.0.1 – Linux-Abhängigkeiten

Phase I nutzt Systemlaufzeitbibliotheken und vorhandene Entwicklungswerkzeuge. Fehlende Entwicklungsdateien stammen aus einem privaten Sysroot. Die QA-Skripte benötigen weder `sudo` noch eine Änderung der Paketdatenbank.

| Bedarf | Bereitstellung im QA-Build |
| --- | --- |
| C und C++20 | `/usr/bin/gcc-13`, `/usr/bin/g++-13`, `/usr/bin/clang-17`, `/usr/bin/clang++-17`. Clang verwendet die vorhandene libstdc++ 13. |
| CMake, CTest, Ninja | Native Programme im vorhandenen privaten Verzeichnis `opendaw-1.0.1-build.4cebpD/tools`. Auf dem ursprünglichen System-`PATH` fehlten CMake und Ninja. |
| JUCE | 8.0.16, Commit `a74b024c188339fdfe07b73088e6f6961ff66709`. Archiv-SHA-256 `83892c34d2e487d3826d06f151c67ad4f7950308d168f27dc9bca1fd1101e244`. OpenDAW-CMake patcht eine private Kopie. |
| ALSA | `libasound2t64` 1.2.11-1ubuntu0.6 im System. `libasound2-dev` derselben Version im privaten Sysroot. |
| X11, Xext, Freetype, Fontconfig | System-Entwicklungspakete. |
| Xrandr, Xinerama, Xcursor, Xcomposite | `libxrandr-dev` 2:1.5.2-2build1, `libxinerama-dev` 2:1.1.4-3build1, `libxcursor-dev` 1:1.2.1-1build1 und `libxcomposite-dev` 1:0.4.5-1build3 aus dem privaten Sysroot. |
| OpenGL/EGL und GLVND | `libgl-dev`, `libegl-dev`, `libglx-dev`, `libopengl-dev` und `libglvnd-dev` 1.7.0-1build1 aus dem privaten Sysroot. |
| libcurl, WebKitGTK, GTK | Fehlende Entwicklungsmetadaten wurden bei der JUCE-Konfiguration gemeldet. Die vorhandenen Zieldefinitionen verwenden `JUCE_USE_CURL=0` und `JUCE_WEB_BROWSER=0`. |
| JACK, PipeWire, PulseAudio | JACK-Entwicklungspaket fehlt im Prüfbestand und der Build hat `JUCE_JACK=0`. Für PipeWire und PulseAudio gibt es in diesem Build keinen eigenen OpenDAW-Backendtyp. |
| FFmpeg, OpenSSL, Python | Systemprogramme für unabhängige Medienprüfung, temporäre TLS-Zertifikate und Testtreiber. |
| Python Mutagen 1.46.0 | Für vier unabhängige Export-Metadatenprüfungen. Das Ubuntu-Paket wurde privat nach `inputs/python-tools` extrahiert. `run/profile.sh` setzt den Python-Suchpfad. |
| Xvfb, Xfwm, xdotool, ALSA-CLI | Vorhandenes privat extrahiertes Xvfb und vorhandenes Xfwm4 für die isolierte GUI-Sitzung. Für Phase I zusätzlich `xdotool`, `libxdo3` und `alsa-utils` per Paket-Download privat extrahiert. |

Der vorhandene Sysroot liegt unter `/home/qa/opendaw-1.0.1-build.4cebpD/sysroot`. Die Konfiguration verwendet dessen `usr/include`, `usr/lib/x86_64-linux-gnu` und `pkgconfig`-Unterverzeichnis zusätzlich zu den herkömmlichen Systempfaden. Das Paket `alsa-utils` dient der Inventur und ist keine Buildvoraussetzung. Die Paket- und Archivprüfsummen stehen in `logs/stage-deps.log`, `logs/stage-ui-tools.log`, `logs/stage-alsa-tools.log` und `logs/stage-python-tools.log` auf dem Testrechner.

Der Windows-Testdatensatz `LEISERIE.MID` ist in CMake als optionale schreibgeschützte Referenz definiert. Er wird von OpenDAW nicht mitgeliefert. Die unabhängig davon vorhandenen MIDI-Regressionen bleiben registriert. Die Nutzung der optionalen Songreferenz hängt von einer bestehenden lokalen Kopie auf dem Linux-Rechner ab.
