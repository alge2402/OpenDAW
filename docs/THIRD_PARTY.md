# Drittanbieter und Sample-Herkunft — OpenDAW 0.7.0

## OpenDAW 1.0.0

F?r den eigenen OpenDAW-Quellcode gilt AGPL-3.0-only. F?r die in OpenDAW 1.0.0 verwendeten JUCE-Module gilt AGPLv3. Die Lizenztexte und Hinweise der eingebundenen Komponenten gelten weiterhin. Die OpenDAW-Lizenz steht in [LICENSE](../LICENSE). Die mit JUCE gelieferten ASIO- und AAX-SDK-Quellen werden, soweit sie in diesem Quellarchiv enthalten sind, unter den jeweiligen GPLv3-Alternativen weitergegeben.

## Eingebundene Quellen

AI Bridge / MCP (0.8.3): Der stdio-Adapter ist eigener C++-Code auf Basis des
bereits eingebundenen JUCE-Core-/JSON-Moduls. Auch `OpenDAW-MCP-Server.exe`
unterliegt den bestehenden JUCE-Lizenzbedingungen; dessen Lizenz wird im Paket
mitgegeben. Kein zusätzliches MCP-SDK oder Modell-Runtime ist eingebettet.
Die Protokolltests verwenden ausschließlich die Python-3-Standardbibliothek.
OpenCode ist ein separat vorhandener Testclient und wird nicht mit OpenDAW
gebündelt. Die Implementierung orientiert sich an der offiziellen MCP-
Spezifikation; Quellen und unterstützte Profile stehen in `OPENDAW_AI_MCP_SERVER.md`.

| Komponente | Quelle / festgelegter Stand | Lizenz und lokale Datei |
|---|---|---|
| Mbed TLS (Cluster C1) | [Offizieller Release 3.6.7](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-3.6.7); SHA-256 `a7e8bcbec0e6f761b4af24f25677626b35f762f68eef79c08677a363212d11f6` | Apache-2.0-Alternative gewählt; unverändertes Releasearchiv unter `third_party/mbedtls`; vollständiger Upstream-Lizenztext unter `mbedtls-3.6.7/LICENSE`; statischer TLS-/X.509-/Kryptographieanteil, kein Laufzeitdownload |
| Signalsmith Stretch | [Upstream](https://github.com/Signalsmith-Audio/signalsmith-stretch), 1.3.2, Commit `88061fd4eda56a2353c5d65c74aa3f4ccf76f9da` | MIT, `third_party/signalsmith-stretch/LICENSE.txt`; unveränderte Header und Pin-/Hashmanifest `UPSTREAM.json` |
| Signalsmith Linear | [Upstream](https://github.com/Signalsmith-Audio/linear), 0.6.6, Commit `7bb1c8f36794d6980080ce817c91f8da8fe56a66` | MIT, `third_party/signalsmith-linear/LICENSE.txt`; portable FFT, keine optionalen externen FFT-Backends aktiviert |
| TinySoundFont | [Upstream](https://github.com/schellingb/TinySoundFont), Commit `853a0a171759f1ddba0de1442133a75912bbeffa` | MIT, `third_party/TinySoundFont/LICENSE`, `tsf.h` |
| stb_vorbis | [Upstream](https://github.com/nothings/stb), Commit `d14d46f6b44456eb88beac58cba833a4135d4c89` | MIT-Alternative gewählt, `third_party/stb/LICENSE`, `stb_vorbis.c` |
| dr_mp3 | [Upstream](https://github.com/mackron/dr_libs), 0.7.4, Commit `aec2dd20667f54acfdb66031217df6d240f56c52` | MIT-0 gewählt; eingebettetes minimp3 CC0. `third_party/dr_libs/LICENSE`, `NOTICE.txt`; unveränderter Header, SHA-256 im dortigen README. |
| JUCE | unverändert 8.0.16-security, Commit `a74b024c188339fdfe07b73088e6f6961ff66709` | JUCE-Upstream-Lizenzbedingungen; Quelle über `cmake/Juce.cmake` |

Die MIT-Copyright-/Permission-Texte sind erhalten und bei Weitergabe der
betreffenden Software mitzugeben. Daraus folgt keine Neulizenzierung des gesamten
Projekts. Für Distribution gelten weiterhin die bestehenden JUCE-Bedingungen;
diese Änderung bestimmt keine JUCE-Produktlizenz.
[JUCE-Lizenz](https://github.com/juce-framework/JUCE/blob/master/LICENSE.md).

SHA-256 der unveränderten bezogenen Dateien:

```text
tsf.h upstream: 70D55963C98F60EBB81518EAA1F25D46888D5180EB5F5289FD6B74FFC177D197
stb_vorbis.c:    4C7CB2FF1F7011E9D67950446B7EB9CA044F2E464D76BFBB0B84DD2E23E65636
```

Lokale Änderungen in `tsf.h`: Der finale SF3-EOS-Sampleheader wird nicht als
weiteres PCM-Sample kopiert. `tsf_load_presets` prüft vorzeichenbehaftete effektive
Sample-Offsets vor der Konvertierung, verwendet exklusive Sample-Enden und
veröffentlicht nur tatsächlich initialisierte Regionen nach globalen Zonenfiltern.
`tsf_decode_ogg` setzt bei fehlgeschlagenem Realloc den bereits freigegebenen
Ausgabepointer zurück, damit der Aufrufer ihn nicht erneut freigibt.
Die CC1-Reparatur ergänzt den linearen SF2-Standardmodulator CC1 → Vibrato-LFO-
Pitchtiefe, seine globalen/lokalen Instrument- und Preset-Überschreibungen sowie
kanalabhängige Laufzeitwerte. LFO-Frequenz und -Verzögerung bleiben Presetdaten;
die übrige Modulatormatrix wird dadurch nicht vollständig implementiert.
Hash des eingebundenen gepatchten Headers:

```text
374C3A35358556B1AC47770207CBA05FFBD6D9E0D202C9CBE53493048C96D19E
```

`SoundFont.cpp` setzt zusätzlich begrenzte Allokatoren, NO_STDIO, vorbereitetes
Voice-Limit und externe RIFF-/Regionvalidierung ein. Das sind Wrapper-Einstellungen,
keine weiteren Änderungen an Upstream-Dateien. Es wird keine Bibliothek zur
Laufzeit heruntergeladen.

## Geprüfte, nicht eingebundene Alternativen

FluidSynth: LGPL-2.1, plattformübergreifend, SF2/SF3. Es wurde nicht verlinkt;
Entscheidung und Echtzeitgrenze stehen in [SOUNDFONTS.md](SOUNDFONTS.md).
[FluidSynth-Lizenz](https://github.com/FluidSynth/fluidsynth/blob/master/LICENSE).

GeneralUser GS 2.0.3: Die [Autorenlizenz](https://raw.githubusercontent.com/mrbumpy409/GeneralUser-GS/main/documentation/LICENSE.txt)
wurde geprüft. Wegen der dort beschriebenen Unsicherheit über einzelne Sample-
Ursprünge wird keine Bank heruntergeladen oder gebündelt. Unterstützt wird eine
vom Benutzer gewählte SF2/SF3-Datei mit Sinus-Fallback. OpenDAW verteilt keine
GeneralUser-/FluidR3-/Archiv-Samples.

## Ogg-Vorbis-Audiodateien ab 0.8.2

Der Dateidecoder verwendet die bereits im gepinnten JUCE eingebetteten
libogg-/libvorbis-/libvorbisfile-Quellen (libvorbis 1.3.7), unverändert und
statisch eingebunden. Keine zweite Kopie und keine zusätzliche Laufzeit-DLL.
Die Xiph-Bibliotheken verwenden die beiliegende BSD-Lizenz mit drei Bedingungen.
Die tatsächlichen Hinweise aus `oggvorbis/Ogg Vorbis Licence.txt` und
`oggvorbis/libvorbis-1.3.7/COPYING` werden im Windows-Paket mitgegeben.
JUCEs bestehende AGPLv3-/kommerzielle Lizenzbasis bleibt unverändert.
[Architektur, Upstream-Quellen und Grenzen](OGG_VORBIS_SUPPORT.md).

## Eigene Testdaten

Die projektlokale TinySoundFont-Anpassung für vorvalidiertes Plain-SF2 dekodiert
direkt in einen Float32-Puffer statt einen zusätzlichen Rohsamplepuffer anzulegen.
Sie ist über `OPENDAW_SF2_PCM` gekapselt; ursprüngliche MIT-Hinweise bleiben erhalten.
Der Wrapper ergänzt private Eingabemappings, globale Budgets und synchronisierte
Owner-Zähler außerhalb des Rendercallbacks. Details:
[Standard-SoundFont und große Banken](DEFAULT_SOUNDFONT_GM_AND_LARGE_BANKS_0_8_3.md).

`tests/SoundFontFixtures.h` erzeugt SF2/SF3-Container unabhängig aus eigenen Tönen.
`tests/fixtures/tone0.ogg` und `tone1.ogg` enthalten ausschließlich synthetische
QA-Töne und sind gemäß `tests/fixtures/README.md` freigegeben. Eine lokal vorhandene
ffmpeg/libvorbis-Installation wurde nur einmal zur Erstellung dieser Ogg-Fixtures
benutzt; sie ist weder Build- noch Laufzeitabhängigkeit. Die 128 Testprogramme
sind Nummerierungs-/Routingtests und keine 128 unterschiedlichen Instrumente.


## VST3-Hosting ab 0.8.0

Das in der fest gepinnten JUCE-Version enthaltene VST3-SDK trägt die MIT-Lizenz
von Steinberg Media Technologies GmbH (2025). Eine unveränderte Kopie liegt in
`third_party/vst3-sdk/LICENSE.txt`. Die Nutzung von JUCE selbst bleibt unter
dessen bisherigen AGPLv3-/kommerziellen Bedingungen. Zwei projektlokale
CMake-Anpassungen für Try-Locks und begrenzte MIDI-Ereignislisten sind in
[VST3.md](VST3.md) dokumentiert. Externe JUCE-Checkouts werden nicht verändert.

Die Testplugins unter `tests/plugins` enthalten eigene, synthetische DSP- und
Testquellen ohne fremde Klangdaten. Die Fixtures werden nicht in Systemordner
installiert und ersetzen keine kommerziellen Plugins. Die JUCE-Lizenzpflichten
gelten auch für die damit gebauten QA-Binaries. Es werden keine Native-
Instruments-Plugins, deren Inhalte oder Aktivierungskomponenten mitgeliefert.


## Audioexport 0.8.3: LAME und FLAC

Der MP3-Export lädt LAME 4.0 als separate austauschbare Encoder-DLL. Bibliothek:
LGPL-2.0-or-later; keine statische Einbindung in OpenDAW. GPL-mpglib-Decoder,
Frontend, ACM und Blade werden nicht gebaut. Unveränderte Quelle, Pinning und
Buildadapter: `third_party/lame`. Das Windows-Paket enthält COPYING,
Austausch-/Rebuild-Anleitung und die vollständige entsprechende Quellarchivdatei
`encoder-source/LAME-4.0-OpenDAW-source.zip`. Keine Beschränkung des Austauschs
oder Debuggens dieser Bibliothek. Der bestehende dr_mp3-Decoder bleibt separat.
FLAC verwendet den vorhandenen libFLAC-1.4.3-Encoder im gepinnten JUCE-Modul;
dessen BSD-Lizenzhinweise bleiben im Paket. JUCE-Originalquellen bleiben unverändert.
Details: [OPENDAW_0_8_3_EXPORT_METADATA_STEMS.md](OPENDAW_0_8_3_EXPORT_METADATA_STEMS.md).
Mutagen 1.47.0 (GPL-2.0-or-later), Pillow 12.0.0 (HPND) und ein lokal vorhandenes
FFmpeg dienen ausschließlich unabhängiger QA; sie werden weder verlinkt noch
im OpenDAW-Release mitgeliefert. Eigene PNG/JPEG-Testbilder unter tests/fixtures
enthalten keine fremden Bildmotive.


Historisch, inzwischen eingestellt und entfernt: Phase 2B S61 MK2 verwendete einen eigenen Win32-HID-Transport. Aktueller Rückbau: [OPENDAW_0_9_1_LIGHT_GUIDE_REMOVAL.md](OPENDAW_0_9_1_LIGHT_GUIDE_REMOVAL.md). Keine verlinkte HID-
Bibliothek und kein uebernommener LightKontrol-Python-Quelltext. Das untersuchte
LightKontrol-Repository weist keine Lizenzdatei aus; keine Weiterverteilung
dieses Codes. Protokollquellen und Lizenzpruefung siehe
[OPENDAW_0_9_1_S61_LIGHT_GUIDE.md](OPENDAW_0_9_1_S61_LIGHT_GUIDE.md).
