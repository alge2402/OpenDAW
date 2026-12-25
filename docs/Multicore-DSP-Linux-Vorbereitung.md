# OpenDAW 1.0.1 · Linux-Vorbereitung für Phase H

Auf `Ubuntu worker` wurden zehn Übersetzungseinheiten im isolierten Verzeichnis `/tmp/opendaw-dsp-h.LG8KS5` jeweils mit GCC 13.3 und Clang 17.0.6 kompiliert. Der Host meldet Ubuntu 24.04.5 LTS, x86-64 und Kernel 6.8.0-151-generic. Die 20 Compilerläufe waren erfolgreich. Die Prüfung deckt Übersetzung und Header-Kompatibilität ab. Linken, Gerätebetrieb, GUI und Linux-Plugin-Host bleiben der späteren Linux-Abnahme vorbehalten. [Kompilierprotokoll](../out/qa/dsp-h/linux-compile.txt) · [Hostinventar](../out/qa/dsp-h/linux-deps.txt)

| Bereich | Geprüfte Übersetzungseinheiten |
|---|---|
| Engine und Graph | `AudioEngine.cpp`, `DspConfiguration.cpp`, `DspScheduler.cpp`, `DspWorkerPool.cpp`, `PluginGraph.cpp`, `MixerRuntime.cpp` |
| Host und Gerät | `Vst3Host.cpp`, `JuceAudioService.cpp` |
| Kontrolle und MCP | `DspTelemetry.cpp`, `DspTools.cpp` |

## Quellen und Abhängigkeiten

- Das Dateimanifest des Windows- und Linux-Quellstands enthält `CMakeLists.txt`, `CMakePresets.json`, `cmake/`, `src/`, `tests/`, `assets/` und `third_party/`. Seine SHA-256 lautet `e9256e96d86ec0750be123c88c99d00f08520c5f082c8f74d220ff2a440bd809`. Die Kennung `512f25c` stammt aus dem Namen des Quellcodeexports. [Quellenmanifest](../out/qa/dsp-h/source-manifest.json)
- Enthaltene Drittquellen sind `dr_libs`, LAME, Mbed TLS, Signalsmith Linear, Signalsmith Stretch, stb, TinySoundFont und das VST3 SDK. JUCE ist auf `a74b024c188339fdfe07b73088e6f6961ff66709` gepinnt. Das ZIP hat SHA-256 `83892c34d2e487d3826d06f151c67ad4f7950308d168f27dc9bca1fd1101e244`. OpenDAW erzeugt einen projektlokalen JUCE-Baum mit den CMake-Patches. [CMake-Einstieg](../CMakeLists.txt) · [JUCE-Integration](../cmake/Juce.cmake)
- Für den Desktop-Build werden C++20, CMake ab 3.24, Ninja, Python ab 3.11 und pkg-config benötigt. Die dokumentierte Ubuntu-Paketliste umfasst `build-essential cmake ninja-build pkg-config python3-venv dpkg-dev libasound2-dev libx11-dev libxcomposite-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libxrender-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev libsqlite3-dev`. Für den dokumentierten Hilfe-Export kommt `scripts/requirements-rc6-help.txt` hinzu. [Build-Anleitung](../README.md) · [Hilfe-Abhängigkeiten](../scripts/requirements-rc6-help.txt)
- Auf dem geprüften Host fand pkg-config FreeType, fontconfig, X11 und Xext. ALSA, Xinerama, Xrandr, Xcursor und GL waren in dieser Umgebung nicht auflösbar. `cmake` war in der Prüfshell nicht im PATH. Für die spätere Abnahme gehören das Linux-Buildprofil samt Entwicklungsbibliotheken, eine nutzbare Audioschnittstelle, eine Desktop-Sitzung, die VST3-Bundles und ihre Preset- beziehungsweise Sample-Ressourcen in dieselbe isolierte Prüfumgebung. [Hostinventar](../out/qa/dsp-h/linux-deps.txt)

## Eigene VST3-Sammlungen

Die Windows-Bundles der zehn VSTi-Synths und 18 VSTi-FX waren Bestandteil des Phase-H-Katalogs. In den geprüften Linux-Pfaden war keine der beiden Sammlungen installiert. `~/.vst3` enthielt CHOW Tape Model und Dexed. `/usr/lib/vst3` und `/usr/local/lib/vst3` fehlten. Für Phase I sind die Linux-x86-64-Bundles samt Klassen-IDs und den in den Windows-Fällen verwendeten Ressourcen bereitzustellen. [Phase-H-Plugin-Katalog](../out/qa/dsp-h/projects/catalogue.json) · [Linux-Inventar](../out/qa/dsp-h/linux-deps.txt)

Die kompilierten Objekte und die transferierte Quellenkopie lagen im QA-Verzeichnis. Die produktive Linux-Installation und ihre Pakete wurden weder neu gebaut noch installiert. Die Bearbeitung endet an der Grenze zu Phase I.

Beim installierten Paket `opendaw` 1.0.1 ergab `dpkg -V opendaw` bei beiden Abfragen keine Abweichung. Zwischen dem nach der isolierten Übersetzungsprobe aufgenommenen SHA-256-Snapshot und der Gegenprüfung stimmten alle 212 erfassten Paketpfade überein. Für reguläre Dateien wurden die SHA-256-Werte verglichen, für Symlinks ihre Ziele. [Linux-Paketvergleich](../out/qa/dsp-h/linux-package-integrity.json)
