# OpenDAW 1.0.1 – Systeminventar Linux

Bestandsaufnahme auf `Ubuntu worker` am 19. Dezember 2026 vor Anlage des QA-Verzeichnisses. Die Builds und Testdaten liegen unter `/home/qa/OpenDAW-1.0.1-Multicore-QA`.

| Merkmal | Befund |
| --- | --- |
| Distribution | Ubuntu 24.04.5 LTS, x86-64 |
| Kernel | Linux 6.8.0-151-generic |
| CPU | AMD Ryzen Threadripper 2950X, 16 physische Kerne, 32 logische Prozessoren |
| Verfügbare CPU-Menge beim Start | Linux-Affinität 0–31 |
| RAM und Speicherplatz beim Start | Rund 125 GiB RAM, davon rund 91 GiB verfügbar. Rund 1,4 TiB frei auf dem Dateisystem des Home-Verzeichnisses. |
| Compiler | GCC/G++ 13.3.0 und Clang/Clang++ 17.0.6 |
| Build-Werkzeuge | CMake/CTest 3.28.4, Ninja 1.11.1 aus vorhandenem privatem Tool-Verzeichnis. System-`pkg-config` 1.8.1. |
| Desktop | Xorg auf `:0`, physischer Bildschirm 3440 × 1440. Xvfb für unabhängige QA-Sitzungen. |
| Audio | ALSA-Hardware für ALC1220, HDMI und USB-Headset Logitech G935. PulseAudio 16.1 mit G935 als Standard-Sink und -Quelle. JACK- und PipeWire-Laufzeitbibliotheken vorhanden. |
| Scheduling | Effektive Linux-Capabilities 0. `RLIMIT_RTPRIO` 0. Kernel-Clocksource `tsc`. |
| VST3 | Zwei native x86-64-Bundles im aktiven Benutzerpfad. Separate Alt- und QA-Bundles liegen außerhalb der produktiven Suchpfade. |
| SoundFonts | Unter anderem `/home/qa/SF2/FluidR3_GM2-2/FluidR3_GM2-2.SF2` und `/home/qa/DSoundFontV4.sf2`. |
| Produktiver Bestand | OpenDAW, Scanner, MP3-Encoder, MCP-Server und Cluster-Binärdateien unter `/opt/opendaw`. Das Benutzerprofil liegt unter `/home/qa/.config/OpenDAW`. |
| MCP-Clients | OpenCode 1.18.34 unter `/usr/local/bin/opencode`, vorhandene Konfiguration unter `/home/qa/.config/opencode`. Das QA-Profil verwendet eigene XDG-Verzeichnisse. |

Die Befunde zu Backends und Geräten stehen im [Audio-Bericht](OpenDAW-Linux-Audio-Backends.md). Suchpfade, Klassen und Modulversionen stehen im [VST3-Bericht](OpenDAW-Linux-VST3-Kompatibilitaet.md). Die Rohinventare liegen auf dem Testrechner unter `logs/system-inventory.txt`, `logs/audio-vst-inventory.txt` und `logs/alsa-inventory.txt`.
