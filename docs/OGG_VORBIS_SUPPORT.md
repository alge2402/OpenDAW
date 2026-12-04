# Ogg Vorbis in Arranger und Sampler – OpenDAW 0.8.2

Stand: 6. November 2026. Ogg-Vorbis-Dateien werden direkt als externe Audioclips
und als Samplerquellen verwendet. Die vorhandene Audio-Engine, der Phase-C-Cache,
Mixer und MIDI-Signalweg bleiben gemeinsam für WAV/RF64, AIFF, FLAC, MP3 und Vorbis.
Originale werden ausschließlich gelesen; keine automatische WAV-Konvertierung.

## Bedienung

- **Arranger:** `.ogg` oder `.oga` aus dem Explorer auf eine Audiospur ziehen oder
  **Audio / Audiodatei importieren…** bzw. das Spur-Kontextmenü verwenden. Der
  asynchrone Dateidialog unterstützt Mehrfachauswahl. Der Drop verwendet die
  Songposition unter dem Mauszeiger mit dem bestehenden Beat-Raster.
- Audioclips zeigen die vorbereitete Wellenform. Play/Stop/Seek, Verschieben,
  Strg-Ziehen/Kopieren, beide Trimkanten, Gain, Mute, Undo/Redo, Mixer,
  Masterautomation und VST3-Inserts verwenden die bestehenden Funktionen.
- Bei Clipauswahl zeigt die Statuszeile **OGG Vorbis**, Samplerate, Kanalzahl,
  zugeschnittene Dauer und RAM-/Streamingmodus. Importfehler bleiben sichtbar.
- **Sampler:** Über den bestehenden Dateidialog oder Drop laden; Mehrfachauswahl
  bzw. weitere Drops erzeugen zusätzliche Zonen. Single-Sample, Key-/Velocity-
  Zonen, Round Robin, Drumkits, Root Key, Transposition, Gate, One Shot,
  Vorwärtsloops, Presets sowie MIDI-Aufnahme/-Wiedergabe bleiben verfügbar.
  Das bestehende Info-/Streamingfeld zeigt Format, Dauer, Speicher und Fehlerzähler.
- **Fehlende Quellen:** Im Clip-Kontextmenü **Audiodatei neu zuordnen…** verwenden;
  im Sampler die Quelle der betroffenen Zone erneut wählen. Die Clip-Zuordnung
  erhält Position und Trims und verlangt passende Quellmetadaten.

Vorbis-Dateien werden in der dekodierten PCM-Zeitbasis positioniert. Clips
starten synchron zum bestehenden Songtransport; ihr physisches Abspieltempo
ändert sich nicht mit dem Songtempo. Es gibt kein neues Time-Stretching.
Sampler-Tonhöhenänderungen verwenden den vorhandenen Resampler.

## Unterstützte Container und Codecs

| Eigenschaft | Unterstützung |
| --- | --- |
| Container | Ogg, Version 0, eine vollständige logische Vorbis-Spur |
| Codec | Vorbis Version 0; Mono und Stereo |
| Samplerate | 8000–192000 Hz; 8000/16000/22050/32000/44100/48000/96000/192000 |
| Bitrate | Vorbis-VBR, einschließlich unterschiedlicher Qualitätsstufen |
| Metadaten | Vorbis-Kommentare werden akzeptiert; keine Änderung der Audiozeitbasis |
| Dauer | 64-Bit-Endgranule, abgeglichen mit `ov_pcm_total` |
| Seek | PCM-Position mit `ov_pcm_seek`, anschließend Prüfung von `ov_pcm_tell` |
| Andere Ogg-Codecs | Opus, Ogg-FLAC, Theora/Mischstreams ausdrücklich nicht freigeschaltet |
| Mehrere Streams | Verkettete und multiplexierte Ogg-Streams werden abgewiesen |

Die Dateiendung wählt keinen anderen Codec aus. Der Adapter prüft die
Vorbis-Identifikationssignatur im ersten Ogg-Paket. Eine `.ogg` mit Opus-Inhalt
liefert **unsupported** mit ausdrücklichem Hinweis auf Opus/andere Ogg-Codecs.
Mehrkanal-Vorbis wird entsprechend der bestehenden Mono-/Stereo-Engine abgewiesen.
Vorbis-Kommentare werden weder als Dateipfade noch als Wiedergabeanweisungen genutzt.
ReplayGain oder eine automatische Lautheitsnormalisierung werden nicht angewendet.

## Architektur und Decoderentscheidung

JUCE enthält bereits libogg, libvorbis und libvorbisfile, einschließlich
**libvorbis 1.3.7**. OpenDAW verwendet diese vorhandenen Symbole aus
`juce::OggVorbisNamespace`; es wird kein weiterer Codec heruntergeladen oder
eine zweite Bibliothekskopie kompiliert. Der gepinnte JUCE-Stand bleibt
`a74b024c188339fdfe07b73088e6f6961ff66709`. JUCE-Quellen und Assertions
werden für diese Erweiterung nicht verändert.

Der private `OggVorbisDecoder` in `src/engine/OggVorbisDecoder.h` implementiert
das bestehende `AudioFileDecoder`-Interface. Er wird von
`src/engine/AudioFileDecoder.cpp` geöffnet. Ein direkter Adapter zu libvorbisfile
ermöglicht strikte Fehlerweitergabe: Der vorhandene allgemeine JUCE-Ogg-Reader
behandelt bei seinem Reservoirlesen kurze/fehlerhafte Decoderausgaben als mit
Nullen zu füllende Bereiche. OpenDAW benötigt hier ausdrücklich fehlgeschlagene
Reads, damit kaputte Daten keine erfolgreich vorbereiteten Cache-Seiten ergeben.

Alle libvorbisfile-Callbacks laufen über das vorhandene `DiskFile`: lokale
reguläre Dateien, Unicodepfade, Abbruchtoken und dieselbe begrenzte Windows-I/O.
`ov_open_callbacks` vermeidet einen separaten stdio-/CRT-Dateipfad. Import- und
Graphworker öffnen/validieren die Quelle. Der Cacheworker dekodiert später
8192-Frame-Seiten; kleine Quellen werden über denselben Adapter in RAM gelesen.
`AssetCache` teilt vorbereitete Ressourcen zwischen Clips und Samplerzonen.

### Validierung und Seeking

Vor dem Bibliotheksaufruf prüft ein linearer Worker-Vorlauf alle Ogg-Seiten:
Capture-Pattern, Container-Version, CRC, vollständige Lacing-/Nutzdaten,
Stream-Serialnummer, fortlaufende Sequenz, Paketfortsetzungen, BOS/EOS,
monotone bekannte Granules sowie die drei Vorbis-Header in korrekter Reihenfolge.
Er verwendet einen festen Puffer von 65.307 Bytes und hält nicht die gesamte
komprimierte Datei im RAM. CRC-/Seitenfehler werden nicht durch automatisches
Resynchronisieren als Erfolg verdeckt. Ein vollständiger kryptographischer
Integritätsnachweis oder die Erkennung aller semantischen Payloadfehler wird
dadurch nicht behauptet.

Die letzte EOS-Granule legt die logische PCM-Länge fest; `ov_pcm_total` muss
dieselbe Länge liefern. Vorbis besitzt eine eigene Overlap-/Granule-Zeitbasis;
MP3-spezifisches LAME-Delay/Padding wird hier nicht angewendet.
Alle erlaubten Reads verlangen ihre vollständige Framezahl. Negative
Decoderresultate, `OV_HOLE`, vorzeitiges EOF oder eine andere logische Streamnummer
schlagen fehl. Endliche Floatwerte werden wie bei den bisherigen Formaten auf
−1..+1 begrenzt; Metadaten erzeugen keine zusätzliche Pegelanhebung.

Bei fortlaufenden Reads bleibt der Decodercursor erhalten. Sprünge verwenden
`ov_pcm_seek`, also PCM-genaues Seeking mit der vorhandenen Bibliotheks-Bisektion
und Vorlaufdekodierung. Es gibt keinen separaten OpenDAW-Ogg-Indexcache.
Für Quellen mit höchstens 8192 Frames wird bei einem Sprung ab Frame 0 dekodiert
und der begrenzte Vorlauf verworfen. Das vermeidet eine EOS-Seek-Randbedingung
von libvorbisfile bei extrem kurzen, nur eine Audioseite umfassenden Quellen.
Die QA vergleicht zufällige Vorwärts-/Rückwärtspositionen einschließlich letzter
Frames mit linearer Dekodierung, Toleranz **0,00001 je Float-Sample**.
Ein langer Seek nach drei Minuten wird zusätzlich mit FFmpeg-PCM verglichen.

## Echtzeit und Ressourcen

Der Audio-Callback greift ausschließlich auf vorbereitete RAM-Samples oder
gepinnten Cache-Seiten zu. Er öffnet keinen Vorbisdecoder, dekodiert nicht,
führt keine Datei-I/O aus und allokiert nicht. Der Codec fügt keine blockierende
Sperre im Echtzeitpfad hinzu. Die vorhandene I/O-Worker-Sperre serialisiert
den Zugriff auf gemeinsam verwendete Decoder außerhalb des Audio-Callbacks.

Die bestehenden Budgets bleiben erhalten: standardmäßig 8 MiB RAM-Schwelle
je Quelle, 256 MiB PCM je Graph und 32 MiB gemeinsamer Cache, konfigurierbar
auf 8–128 MiB. In der Ogg-Streaming-QA beträgt der Cache 8 MiB. Lange Quellen
werden nicht vollständig als PCM im Arbeitsspeicher gehalten.

| Zusätzliche Vorbis-Grenze | Wert |
| --- | ---: |
| Komprimierte Datei | 1 GiB |
| Logische PCM-Länge | mindestens 2 Frames, maximal 24 Stunden |
| Kanäle | 1 oder 2 |
| Vorbis-Blockexponenten | 6–13, geordnet (64–8192 Frames) |
| Kommentarpaket | 256 KiB |
| Setup-Paket | 128 KiB |
| Identifikation/Audiopaket | maximal 64 KiB; Identifikation exakt 30 Bytes |
| Vollständige Vorbereitung | 30 Sekunden kooperatives Workerbudget |
| Read/Seek | 2 Sekunden kooperatives Workerbudget |
| Bibliotheks-Bytecallback | maximal 256 KiB je Anforderung |

Die Zeitgrenzen werden zwischen Datei-/Decoderoperationen geprüft und sind
keine harten Echtzeit-Deadlines gegen Betriebssystem-Preemption. Eine einzelne
Windows-Dateioperation hat zusätzlich das vorhandene 500-ms-I/O-Limit.
Interne Vorbis-Codebooks und DSP-Puffer werden von der vorhandenen Bibliothek
auf Workern verwaltet; die Grenzen für komprimierte Header sind keine separate
harte Heap-Obergrenze für libvorbis. Die gemessenen Prozessspeicherwerte und
der Cacheverbrauch stehen unten. Der Adapter erzeugt keinen zusätzlichen Worker.

Cache-Misses erzeugen zeitlich weiterlaufende Stille nur für die betroffene
Region/Stimme. Die bestehenden Atomics zählen Unterläufe und Decoderfehler.
Der vorhandene Cacheworker protokolliert Änderungen als `STREAMING_UNDERRUN`
und `STREAMING_DECODE_FAILED`, höchstens alle 200 ms plus Abschlussmeldung.
Vorbereitungsfehler verwenden `VORBIS_PREPARE_FAILED`, Abbruch
`VORBIS_PREPARE_CANCELLED`, andere Ogg-Codecs `OGG_CODEC_UNSUPPORTED` und
fehlende Medien `AUDIO_SOURCE_UNAVAILABLE`. Dateiangaben in diesen Meldungen
beschränken sich auf den Basisnamen. Auf dem Audio-Callback wird nicht geloggt.
Ein Kalt-Seek kann bis zur Cachevorbereitung kurz stumm bleiben.

## Projekt- und Presetkompatibilität

Keine neue Formatversion. Projektleser **1–14** und Presetleser **Schema 1–2**
bleiben erhalten. Ogg-Samplerreferenzen verwenden wie MP3/FLAC das vorhandene
Projektformat 13 und Presetschema 2; bearbeitete Audioclips verwenden Format 14.
Alle Quellen bleiben extern referenziert. Clipposition, Quelloffset, Länge,
Zonen und Zuordnung werden über die vorhandenen Datenfelder wiederhergestellt.
Die bisherigen WAV/RF64-, AIFF-, FLAC- und MP3-Testgruppen bleiben Teil der Abnahme.

## Lizenz und Laufzeitpaket

Die tatsächlich eingebetteten Xiph-Bibliotheken verwenden die mitgelieferte
BSD-Lizenz mit drei Bedingungen. Maßgeblich sind die Hinweise in den verwendeten
Quellen, keine pauschale Web-Beispiellizenz. Das Windows-Paket enthält:

- `licenses/JUCE-dependencies/modules/juce_audio_formats/codecs/oggvorbis/Ogg Vorbis Licence.txt`
- `licenses/JUCE-dependencies/modules/juce_audio_formats/codecs/oggvorbis/libvorbis-1.3.7/COPYING`
- die bisherige JUCE-Lizenz und `licenses/THIRD_PARTY.md`.

JUCEs bisherige AGPLv3-/kommerzielle Lizenzbasis bleibt unverändert. Es gibt keine
zusätzliche Vorbis-DLL. Die vorhandenen vier app-lokalen Visual-C++-CRT-DLLs und
`OpenDAWPluginScanner.exe` bleiben im Paket. FFmpeg/libvorbis/libopus wird nur
als lokales QA-Werkzeug verwendet und wird nicht mitgeliefert; OpenDAW benötigt
FFmpeg nicht zum Import oder zur Wiedergabe.

Primärquellen zur verwendeten API:
[Callbacks/Workerinitialisierung](https://xiph.org/vorbis/doc/vorbisfile/ov_open_callbacks.html),
[PCM-Seeking](https://xiph.org/vorbis/doc/vorbisfile/ov_pcm_seek.html),
[Float-Decoding und Fehler](https://xiph.org/vorbis/doc/vorbisfile/ov_read_float.html).

## QA-Signale und Validierung

`scripts/generate-ogg-qa.py` erzeugt unter `out/qa/ogg-fixtures/` ausschließlich
eigene mathematische Signale: amplitudenmodulierte 220-/330-Hz-Töne und Chirp.
35 Vorbis-/PCM-Paare decken acht Raten, Mono/Stereo, Qualitätsstufen 0/3/4/5/10,
Unicode-Kommentare, 17/137/257-Frame-Samples, ein Drei-Sekunden-Gestensignal und
eine fünfminütige VBR-Quelle ab. Ein Sechskanal-Vorbis dient als Negativfall;
zusätzlich werden Opus, Ogg-FLAC und verkettete Streams erzeugt.
Das Manifest dokumentiert Encoder, Rate, Kanäle, Quellframes und
SHA-256 der Ogg-Dateien. FFmpeg dekodiert PCM-Referenzen unabhängig vom
OpenDAW-Adapter. Für extrem kurze Quellen kann FFmpeg eine andere Tail-Länge
ausgeben; die logische Länge wird gegen die Originalquelle und die gemeinsame
PCM-Ausgabe mit RMS-Toleranz 0,00015 geprüft.

Neue Gruppen prüfen Formate, PCM-Qualität, Kommentare, winzige Dateien,
Seeks/Ränder, Defekte/Codecs/Abbruch, Streaming, Renderbudget, Arrangerbearbeitung,
Projekte/Relink/Mixer, Sampler, Zonen/Drumkits/Velocity/Round Robin, Loops,
Presets, MIDI-Aufnahme und Gerätesamplerate. Vier Arranger-GUI-Gruppen und zwei
native Samplertests prüfen Drop, Gesten, Heartbeat, Dialog/Fokus und Lebensdauer.
Eine Gruppe verwendet einen echten QA-VST3-Gain-Insert mit Trim und Seek.
Die native Samplerprüfung lädt die lange Quelle und löst sie über MIDI aus.

Windows x64 Debug und Release wurden erfolgreich gebaut. Beide vollständigen
CTest-Läufe enthalten alle bisherigen **356** Gruppen und **33 neue Ogg-Gruppen**.
Alle **389 Gruppen je Konfiguration** bestanden in der abschließenden Abnahme,
einschließlich eines isolierten Debug-Wiederholungslaufs wie unten beschrieben;
keine Gruppe wurde ausgelassen. Der
vorhandene lokale FM8-Opt-in blieb aktiviert. Zeitkritische Budgetgruppen laufen
mit der bestehenden `RUN_SERIAL`-Trennung; während der Abnahme lief kein Compiler.
Bestehende Assertions und Renderbudgets wurden nicht abgeschwächt.

| Messung | Debug | Release |
| --- | ---: | ---: |
| Ausgeführte und bestandene Gruppen | 389/389 (einschließlich 1 Wiederholung) | 389/389 |
| CTest-Wandzeit (`-j 2`) | 540.81 s | 439.74 s |
| Vorbis-Render p99 | 0.9790 ms | 1.0006 ms |
| Vorbis-Render Maximum | 1.1911 ms | 1.0994 ms |
| RT-Allokationen / Freigaben | 0 / 0 | 0 / 0 |
| Instrumentierte RT-Dateizugriffe | 0 | 0 |
| Unterläufe beim normalen getakteten Streaming | 0 | 0 |
| Prozess-Working-Set im Vorbis-Test | 24.09 MiB | 22.61 MiB |
| Cachebudget / residente Seiten | 8 / 1.000 MiB | 8 / 1.000 MiB |
| Maximale Heartbeat-Lücke der vier Ogg-Arranger-Gruppen | 30.845 ms | 15.985 ms |
| Maximale Heartbeat-Lücke der zwei nativen Ogg-Samplertests | 316.460 ms | 240.356 ms |

Nach den vollständigen Läufen wurde ausschließlich der Sampler-Hilfetext zur
Formatliste gekürzt, damit die Ogg-Ergänzung vollständig in zwei Zeilen passt.
Danach wurden Debug und Release erneut gebaut und je **sieben Ogg-UI-Gruppen**
(vier Arranger, zwei native Sampler, Fixture-Setup) erfolgreich wiederholt.
Die GUI-Messwerte oben stammen aus diesen letzten Läufen. Decoder und Engine
blieben dabei unverändert. Belege: `out/tmp/ogg-ui-final-*.log` und `*-detail.log`.

Renderzeiten: `AudioEngine::render` einschließlich Mixer, 400 Blöcke à 256 Frames
bei 48 kHz, Quelle `long-vbr.ogg` mit 14.400.137 Frames (300,002854 Sekunden).
Der logische Float-PCM-Inhalt umfasst rund 110 MiB. Zwischen den mit 5,333 ms
getakteten Blöcken kann der vorhandene Worker vorladen. Ein gesonderter Kalt-Seek
erzwingt und prüft einen gezählten Cache-Miss bei weiterlaufendem Transport.
Die nativen Samplermessungen schließen Dialog-/Fenster- und Testeingabephasen
ein und sind deshalb von der Arranger-Heartbeat-Messung getrennt ausgewiesen.

Der vollständige Debug-Lauf bestand zunächst **388/389**. Die bestehende
WAV-Prüfung `sampler_c.sharing` mit 64 Stimmen überschritt während paralleler
Testausführung ihr unverändertes 5,333-ms-Budget (p99 8,0648 ms, Maximum
10,404 ms; Unterläufe, RT-Allokationen/-Freigaben und RT-I/O jeweils 0).
Diese ebenfalls zeitkritische Gruppe wurde anschließend in die vorhandene
CTest-`RUN_SERIAL`-Trennung aufgenommen und isoliert erfolgreich wiederholt.
Dabei lagen p99 bei 3,9068 ms, Maximum bei 4,5843 ms und Budgetüberschreitungen
bei 0; RT-Allokationen, RT-I/O und Unterläufe blieben ebenfalls 0.
Es gab dabei keine Änderung der Engine, Assertions oder Budgetgrenzen.
Das komplette Ausgangsprotokoll bleibt erhalten; Wiederholungsbeleg:
`out/tmp/ogg-debug-sharing-retry.log` und `*-detail.log`.
Alle 33 Ogg-Gruppen bestanden bereits im vollständigen Debug-Lauf.

**Keine Hardware-XRuns, ASIO-/WASAPI-Treiberlatenzen oder Langzeitmessungen mit
echter Audiohardware gemessen.** Die Werte stammen aus instrumentierter
Host-/Softwarewiedergabe. Die fünfminütige Quelle wird vollständig importiert;
die getaktete Renderprüfung ist keine fünfminütige Dauermessung.

Reproduktion aus dem OpenDAW-Verzeichnis:

```powershell
./scripts/build-windows.ps1 -Preset x64-debug -SkipTests
./scripts/build-windows.ps1 -Preset x64-release -SkipTests
ctest --preset x64-debug --output-on-failure -j 2
ctest --preset x64-release --output-on-failure -j 2
```

Für nur Ogg: `ctest --preset x64-release -R '^ogg\.' --output-on-failure`.
Der Fixture-Setup erzeugt den Korpus mit dem lokalen FFmpeg. Beide Konfigurationen
nacheinander testen, damit sich Desktoptests nicht gegenseitig beeinflussen.
Protokolle: `out/tmp/ogg-regression-*.log` und `*-detail.log`; strukturierter
Bericht: `out/tmp/ogg-validation.json`. GUI-/Fokusbelege liegen unter
`out/build/<preset>/tests/ogg-*`. Der erste Suchlauf dokumentiert die anschließend
behobene Ultra-Kurzsample-Seek-Randbedingung in `out/tmp/ogg-first-debug.log`.

SHA-256 des geprüften Release-Executables:

```text
4d838a4fe6830d65753f58535e4598a2da53a8ae7d532f16b772d7f0e1400e85
```

### Prüfung und Aktualisierung des regulären Release-Pakets

Der reguläre Windows-x64-Release unter `out/releases/OpenDAW-0.8.2-win-x64/`
ist aktualisiert. Die Distribution vor dieser Paketaktualisierung ist unter
`out/releases/OpenDAW-0.8.2-win-x64-before-ogg-20261106-162533/` gesichert.
Die MP3-fähige Distribution vor der Ogg-Erweiterung bleibt unter
`out/releases/OpenDAW-0.8.2-win-x64-before-ogg-20261106-162241/` erhalten.
Alle **37 vorhandenen portablen Laufzeitdateien**
unter dem Release-Unterordner `out/` blieben bei der Aktualisierung hashidentisch.

Die reguläre Release-Binärdatei importierte `long-vbr.ogg` über den Arranger-Drop-
Pfad: **300,002854 Sekunden**, 48000 Hz, Stereo, VBR, **1,308,108 Bytes**.
Wellenform, vollständige Quelldauer und **OGG Vorbis / Streaming** waren sichtbar.
Der Prüfmodus bestätigte laufenden Transport, fortschreitende Songposition und
nicht stumme Audioausgabe. Größte GUI-Heartbeat-Lücke: **15.5171 ms**.
Anschließend wurde dieselbe lange Datei über den nativen Sampler-Dateidialog des
regulären Pakets geladen und erfolgreich per MIDI ausgelöst; Fokus, Abbruch und
Streaminganzeige wurden ebenfalls geprüft. Paket-Smoke-Test bestanden.
Alle drei Prozesse endeten mit Exitcode 0.

Die Tests verwenden den regulären Import-/UI-/Enginepfad, rendern aber auf einem
kontrollierten QA-Thread ohne Audiohardware. Sie importieren die ganze Quelle
und spielen Ausschnitte; keine fünfminütige Hardware-Dauermessung.
Die Originaldatei blieb vor/nach den Tests hashidentisch:

```text
eebd0e511977b0d1826e199132d38baf1d174bf5fea0cd6e38a2fad3a5b32f53
```

Belege: `out/tmp/ogg-packaged-validation.json`,
`out/tmp/ogg-packaged-long.stdout.log`, `out/tmp/ogg-packaged-sampler.stdout.log`,
`out/qa/ogg-packaged-long/arranger.png` und
`out/qa/ogg-packaged-sampler/streaming-editor.png`.
Das Release enthält Anwendung, Scanner, die vier benötigten CRT-DLLs,
Vorbis-/JUCE-Lizenzhinweise sowie Quell- und Paketprüfsummen.
Keine separate Vorbis-DLL und kein FFmpeg werden benötigt oder mitgeliefert.

## Einschränkungen

- Lokale reguläre Dateien; keine UNC-/Netzwerk-/Live-Ogg-Streams.
- Vorbis Mono/Stereo, ein Stream; Opus, Ogg-FLAC, Video, Multiplexing und Chaining
  benötigen eine gesonderte Erweiterung und werden hier abgewiesen.
- Header-/Paket-/Größen-/Zeitgrenzen können ungewöhnliche sonst gültige Dateien
  ausschließen. Fehlende EOS-Seiten und angehängte Fremddaten werden abgewiesen.
- Keine Garantie zur Erkennung jeder Beschädigung bei gültiger CRC. Interne
  Decoderfehler werden beim Lesen als Fehler und nicht als erfolgreiches PCM gemeldet.
- Vorbis ist verlustbehaftet. PCM-genaue Positionierung verspricht keine
  Bitidentität zur ursprünglichen WAV und keinen nahtlosen Loop für jedes Signal.
- Wellenformen langer Quellen verwenden die bestehende begrenzte Stichprobenvorschau.
- Software-Renderzeiten/Unterläufe sind keine Messung echter Hardware-XRuns.
