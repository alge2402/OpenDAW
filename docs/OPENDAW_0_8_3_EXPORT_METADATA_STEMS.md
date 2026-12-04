# OpenDAW 0.8.3 – Audioexport, Song-Metadaten und Stems

Stand: 8. November 2026. Plattform dieses Auftrags: Windows x64.
Abgeschlossen: Debug/Release, praktische GUI-Abnahme, unabhängige Dateiprüfungen und regulärer Windows-Release sind validiert.

## Architektur und Dateisicherheit

WAV, FLAC und MP3 verwenden denselben vorhandenen Offline-Renderpfad:
eine unabhängige AudioEngine, einen eigenen VST3-Host und einen unveränderlichen
Projekt-Snapshot. Tempo-Map, IN/OUT, Sampler, SoundFonts, Audiostreaming,
Automation, Vorlauf und Plugin-Latenzausgleich bleiben im bestehenden Graphen.
Es gibt keine zweite Renderengine. Encoder und Datei-I/O laufen ausschließlich
auf dem Exportworker. Der Audiocallback bekommt keine neuen Allokationen, Locks
oder Dateizugriffe. Ein Auftrag ist gleichzeitig aktiv; seine Fortschritts- und
Abbruchabfragen blockieren den Message-Thread nicht.

Einzeldateien werden exklusiv in einer benachbarten temporären Datei geschrieben,
abgeschlossen, geflusht und geschlossen. Erst danach wird unter Windows ohne
Replace-Flag auf den endgültigen Namen veröffentlicht. Ein Stem-Auftrag baut
ein neues benachbartes Staging-Verzeichnis auf und veröffentlicht es erst nach
Erfolg aller Dateien als Ganzes. Ein Abbruch oder Fehler entfernt nur eigene
temporäre Ergebnisse. Vorhandene Ziele werden auch bei aktivierter allgemeiner
Destructive-Freigabe nicht überschrieben. Ein voller Datenträger oder fehlendes
Schreibrecht ist ein fehlgeschlagener Auftrag, kein fertiges Audio.

Das Rendering bleibt blockweise und in der bestehenden Speicherbegrenzung;
vollständiges Song-PCM wird nicht gesammelt. Cover, Tags und Dateinamen sind
begrenzt. Die konservative bisherige RIFF-Framelängenbegrenzung gilt auch für
die neuen Formate; RF64-/Mehrtagsexporte werden hier nicht ergänzt.

## Formate und Encoder

| Format | Auflösung / Qualität | Sampleraten | Kanäle | Metadaten |
|---|---|---|---|---|
| WAV | PCM16 / PCM24 mit TPDF, Float32 | 44100 / 48000 / 96000 | Mono / Stereo | UTF-8 RIFF INFO |
| FLAC | PCM16 / PCM24, Kompression 0–8 | 44100 / 48000 / 96000 | Mono / Stereo | Vorbis Comments und PICTURE |
| MP3 | CBR 128 / 192 / 256 / 320 kbit/s; VBR Q0–Q9 | 44100 / 48000 | Stereo | ID3v2.4 UTF-8 und APIC |

FLAC verwendet den bereits über JUCE eingebundenen libFLAC-Encoder 1.4.3.
WAV und FLAC verwenden bei gleicher PCM-Auflösung dieselbe deterministische
TPDF-Quantisierung. FLAC verursacht gegenüber dem entsprechenden PCM-WAV keine
zusätzliche verlustbehaftete Stufe. Float32 bleibt WAV vorbehalten.

MP3 verwendet tatsächlich **LAME 4.0** als separate, austauschbare
`OpenDAWMP3Encoder.dll`. Der vorhandene dr_mp3-Decoder wird weiterhin nur zum
Lesen verwendet. LAME bekommt die vom bestehenden Graphen auf die gewählte
Samplerate gerenderten Stereo-Floatblöcke. MP3 ist verlustbehaftet; aus einem
hoch ausgesteuerten Eingang kann beim Decodieren Overshoot entstehen.
Die Spitzen-/Clippingzählung beschreibt den Eingang zum Encoder. Es gibt keine
stillschweigende Normalisierung oder Limiterstufe. WAV Float32 erhält Headroom;
PCM-Ziele quantisieren und begrenzen außerhalb ihres darstellbaren Bereichs.

Die finale Info-/Xing-/LAME-Markierung speichert Encoder-Delay und Padding.
Gapless-fähige Leser erhalten die exakte Eingangsframelänge. Andere Player können
Encoder-Vorlauf/Nachlauf zeigen; ihre angezeigte Containerdauer kann abweichen.

## LAME-Quelle, Lizenz und Weitergabe

LAME-Projekt: <https://lame.sourceforge.io/download.php>.
Lizenzhinweise: <https://lame.sourceforge.io/license.txt>.
Die Encoderbibliothek steht unter LGPL-2.0-or-later. OpenDAW lädt ihre C-API
dynamisch. GPL-mpglib-Decoder, Frontend, ACM und Blade-Wrapper werden nicht
kompiliert oder verlinkt. Die bestehende dr_mp3-Lizenz bleibt unverändert.

Verwendeter unveränderter Quellstand: Robert Kauschs Entwickler-Mirror,
Tag `RELEASE__4_0`, Commit `5a2d347159f9e6e441ee436407949e122ae802dc`:
<https://github.com/enzo1982/lame/releases/tag/RELEASE__4_0>.
Archiv-SHA-256:
`2e1b562d915b1fb36b14437cd6739837ee9df2e550920312c6da00616ad4a4b3`.
Der Build prüft sämtliche Originaldateien gegen den lokalen Quellmanifest.
Die zunächst versuchten SourceForge-Downloads lieferten HTML statt eines Tarballs;
diese Dateien wurden nicht kompiliert. Provenienz und Hashliste liegen unter
`third_party/lame`.

Das Windows-Paket liefert die vollständige entsprechende Bibliotheksquelle
einschließlich Buildadapter in `encoder-source/LAME-4.0-OpenDAW-source.zip`,
COPYING sowie Hinweise zur unabhängigen Neuerstellung und zum DLL-Austausch in
`licenses/LAME-OpenDAW.md`. Die DLL kann bei geschlossener DAW ersetzt werden;
es gibt keine Signatur- oder Hashsperre gegen eine modifizierte Ersatzbibliothek.
Die LGPL-Rechte zum Ändern, Ersetzen und Debuggen dieser Bibliothek bleiben
erhalten. JUCE- und sonstige Lizenzpflichten bleiben separat bestehen.

## Song-Informationen und Projektformat

`Datei → Song-Informationen…` öffnet einen nichtmodalen Editor. Die Felder sind
Titel, Interpret, Album, Albumkünstler, Datum/Jahr, Genre, Titelnummer,
Disc-Nummer, Komponist, Kommentar, Copyright und ISRC. Leere Felder bleiben leer.
Alle Texte sind UTF-8; ungültige Sequenzen und Steuerzeichen werden abgewiesen.
Pro Textfeld gelten 4096 Bytes, für Kommentar 16384 Bytes und insgesamt 65536
Bytes. Titel-/Disc-Nummern verwenden Ziffern und optional `/Gesamt`; ISRC wird
als zwölfstelliger Großbuchstaben-/Zifferncode validiert. Für das Datum empfiehlt
sich `YYYY` oder ein ISO-Datum `YYYY-MM-DD`.

Übernehmen ist genau ein Undo-/Redo-Schritt. Änderungen an anderen Songteilen
verhindern das Übernehmen nicht. Hat sich inzwischen derselbe Metadatensatz
geändert, verlangt der Editor ein erneutes Laden statt ihn zu überschreiben.

Cover sind optional: PNG oder JPEG, höchstens 4 MiB, höchstens 4096×4096 Pixel
und 16 Megapixel. Signaturen, Struktur, PNG-CRC und vollständige Bilddecodierung
werden geprüft. Lesen und Vorschauvorbereitung laufen im Hintergrund. Die
Originaldatei wird nie geändert. Im Projekt liegen unveränderliche Originalbytes;
die Exporte enthalten dieselben Bytes ohne Neucodierung.

Format 18 wird nur bei nichtleeren Song-Metadaten benötigt. Der neue Block nach
SONG_REGION speichert zwölf fest benannte, hex-codierte UTF-8-Werte und optional
das eingebettete Cover. Der Parser ist begrenzt und prüft das Cover erneut.
Formate 1–17 bleiben lesbar und ergeben leere Metadaten. Projekte ohne diese
neuen Daten verwenden weiterhin die kleinste bisher erforderliche Formatversion.
Importierte MIDI-Metadaten und diese redaktionellen Songinformationen sind
getrennte Datensätze; der Export erfindet keinen Interpret aus einem MIDI-Text.

## Tag-Zuordnung

| Songfeld | MP3 ID3v2.4 | FLAC Vorbis Comment | WAV RIFF INFO |
|---|---|---|---|
| Titel | TIT2 | TITLE | INAM |
| Interpret | TPE1 | ARTIST | IART |
| Album | TALB | ALBUM | IPRD |
| Albumkünstler | TPE2 | ALBUMARTIST | nicht unterstützt |
| Datum/Jahr | TDRC | DATE | ICRD |
| Genre | TCON | GENRE | IGNR |
| Titelnummer | TRCK | TRACKNUMBER | ITRK |
| Disc-Nummer | TPOS | DISCNUMBER | nicht unterstützt |
| Komponist | TCOM | COMPOSER | nicht unterstützt |
| Kommentar | COMM (eng, leerer Deskriptor) | COMMENT | ICMT |
| Copyright | TCOP | COPYRIGHT | ICOP |
| ISRC | TSRC | ISRC | nicht unterstützt |
| Cover | APIC, Frontcover Typ 3 | PICTURE, Frontcover Typ 3 | nicht unterstützt |

ID3v2.4: <https://id3.org/id3v2.4.0-frames>.
FLAC-Metadaten: <https://xiph.org/flac/format.html>.
WAV hat hier keine ID3-Erweiterung. RIFF-INFO-Unterstützung und UTF-8-Darstellung
variieren zwischen Playern. Nicht unterstützte Felder werden in der Oberfläche
und im lokalen Exporthinweis ausdrücklich genannt. MP3 und FLAC betten die
unterstützten Tags tatsächlich ein; eine Begleitdatei ersetzt sie nicht.

## Stems

Alle oder ausgewählte Audio-/MIDI-Spuren verwenden denselben globalen Start,
dasselbe Ende, dieselbe Tempo-Map, Samplerate und Framelänge. Führende Stille
bleibt erhalten. Dateinamen enthalten eine Ordnungsnummer, einen bereinigten
Unicode-Spurnamen und die stabile Spur-ID; gleiche oder für Windows ungeeignete
Spurnamen kollidieren dadurch nicht.

* **Dry:** Instrument/Audioclip mit neutralem Trackmix, ohne Track-Inserts und
  Trackautomation, ohne Masterbearbeitung.
* **Track (Standard):** Instrument/Audioclip, Track-Inserts, Trackmix und
  Trackautomation; Mastermix, Masterautomation und Master-Inserts werden umgangen.
* **Master je Stem:** Trackbearbeitung plus dieselbe Masterbearbeitung für jede
  Einzelspur. Die Summe muss insbesondere bei nichtlinearen Mastereffekten nicht
  der vollständigen Mastermischung entsprechen.

Projekt-Mute/Solo wird standardmäßig berücksichtigt und kann für Stems bewusst
deaktiviert werden. Pattern-Lanes bleiben ihrer Zielspur zugeordnet, auch wenn
eine andere Spur die Pattern-Instanz trägt. SoundFont-, Sampler- und VST3-
Instrumente werden tatsächlich geladen. Fehlende Medien/Plugins oder nicht
vorbereitbare Instrumente verhindern einen scheinbar erfolgreichen Fallback.
Externe VST3-Plugins können eigene Offline-Einschränkungen besitzen; optionales
echtzeitnahes Rendering bleibt verfügbar.

## Oberfläche und MCP

Der nichtmodale Audioexport bietet Bereich, Mastermix/Stems, Format, Rate,
Kanäle, Auflösung/Bitrate, FLAC-Kompression, Nachlauf, Metadaten, Cover,
Spurauswahl, Fortschritt und Abbruch. MP3 zeigt ausschließlich unterstützte
Stereo-/Sampleratenoptionen. Die Dateiauswahl verlangt für Stems einen neuen
Zielverzeichnisnamen.

Die bisherigen 51 MCP-Werkzeuge bleiben erhalten; fünf kommen hinzu, insgesamt
56. `get_song_metadata` liest begrenzt mit expliziter Trunkierung und Feldpaging,
`set_song_metadata` ändert angegebene Felder atomar und undo-fähig,
`get_export_formats` meldet tatsächliche Encoderverfügbarkeit und Fähigkeiten,
`list_exportable_tracks` liefert begrenzte Seiten stabiler IDs und `export_stems`
startet einen echten asynchronen Auftrag. `export_audio`, `get_export_status`
und `cancel_export` bleiben bestehen und erhalten Format-/Stem-Angaben.

Lesen erfordert die vorhandene lokale Lesefreigabe. Metadatenänderungen brauchen
Edit, Audio-/Stem-Export zusätzlich External und einen ausdrücklich freigegebenen
lokalen Zielordner. Ordnergrenzen, Revision, Bridge-Epoche, Schreib-Owner und
Client-spezifische Auftrags-Handles bleiben wirksam. Coverauswahl erfolgt lokal
im GUI; MCP liefert nur eine begrenzte Cover-Zusammenfassung und kann das Cover
undo-fähig entfernen. Status enthält Dateibasisnamen, keine privaten Zielpfade.
Ein Stem-Fortschritt verwendet normalisierte Einheiten je Datei; die finale
Framelänge bezeichnet jede einzelne Datei. Nur `completed` mit Erfolg bedeutet
veröffentlichtes Audio. Es gibt keine simulierte Zustimmung oder Überschreibung.

## Validierung

Alle bisherigen **543** Gruppen sind anhand der gesicherten JUnit-Baseline
namentlich erhalten. Es kommen **40** Gruppen hinzu: 32 native Metadaten-/Codec-/
Stem-Gruppen, vier unabhängige Leserprüfungen, drei GUI-Gruppen und eine Bridge-
Gruppe. Die bestehende VST3-Integration erhält zusätzliche tatsächliche FLAC-/
MP3-/Dry-/Track-/Master-Exports. Assertions und bisherige Zeitbudgets sind unverändert.
Die neuen Exportgruppen behandeln JUCE-Assertion-/Leak-Meldungen ebenfalls als
Fehler. Die Abschlussprüfung durchsucht darüber hinaus jede erfasste Testausgabe.

| Konfiguration | Vollständiger Lauf | CTest-Zeit |
|---|---|---|
| Windows x64 Debug | 583/583 bestanden | 917,94 s |
| Windows x64 Release | 583/583 bestanden | 753,57 s |

Debug: maximale gemessene Audiocallbackzeit bei gleichzeitigem MP3-Export
**1,3698 ms** gegen das unveränderte 256-Frame-Budget von **5,3333 ms** bei 48 kHz;
keine Callback-Allokationen/Frees oder neuen Echtzeitdiagnose-Verstöße. Die neuen
GUI-Exportprüfungen hatten maximal 22,5163 ms Heartbeat-Abstand gegen 200 ms Grenze.
Das sind Software-Messungen dieses Testlaufs, keine Zusage für beliebige externe
Plugins oder Hardware-XRuns.

Gezielte Vorprüfungen: 38/38 Core-/MCP-/unabhängige Codecgruppen und 7/7 GUI-/
VST3-/Followgruppen erfolgreich. Mutagen 1.47.0 und ein unabhängig vorhandenes
FFmpeg/ffprobe prüfen tatsächliche Dateicontainer, Tags, Original-Coverbytes,
Decoderframes, CBR/VBR und FLAC-STREAMINFO-MD5. QA-Python-Abhängigkeiten sind
isoliert unter `out/qa/export-metadata-stems-083/python-deps` installiert;
`tests/requirements-export-qa.txt` dokumentiert sie. Kein Laufzeitaufruf von
FFmpeg, Mutagen oder Pillow durch OpenDAW.

### Praktische Abnahme im Windows-Release-GUI

Das vorhandene OpenCode-Projekt besitzt Piano, Bass, Drums und den Refrainmarker,
aber keine Clips und keine Instrumentzuordnungen. Ausschließlich eine isolierte
Kopie wurde um acht Takte wirklicher FluidR3-Noten ergänzt: Bank 0 / Programm 0,
Bank 0 / Programm 32 und Schlagzeugbank 128 / Programm 0 auf Kanal 10. Der Quell-Song
bleibt unverändert (SHA256
`2f7d10e106b74b17937f29f5258987d1032451cd75f23ace82edb70ce140691c`).
Die Tempo-Map 120 → 96 BPM ergibt 18 Sekunden für den gesamten Song; IN/OUT umfasst
bewusst nur die ersten 8 Sekunden. Die GUI-Abnahme exportiert den gesamten Song.

Im echten nichtmodalen Metadateneditor eingegeben: Titel `OpenDAW QA – Grüße 夜`,
Interpret `OpenDAW QA`, Album `Export-Metadaten 0.8.3`, Jahr `2026` und das eigene
PNG-Testcover. Unbelegte Felder bleiben leer. Der direkte Unicode-SendInput-Weg
der externen Automatisierung wurde vom JUCE-Textfeld nicht übernommen; reguläres
Einfügen über das Editor-Kontextmenü funktioniert, einschließlich Unicode. Es
wurden keine JUCE-Quellen oder System-Eingabeeinstellungen dafür verändert.
Nach Übernehmen, Speichern als frisches Projekt und erneutem Laden sind Texte,
Vorschaubild und die eingebetteten 579 Originalbytes im GUI weiterhin vorhanden.

Über den echten Exportdialog erzeugt und anschließend unabhängig decodiert:

* `practical/GUI-Master.wav`: PCM24, Stereo, 48 kHz, 864000 Frames.
* `practical/GUI-Master.flac`: PCM24, Stereo, 48 kHz, 864000 Frames; PCM-Daten exakt
  identisch zum WAV, vier erwartete Vorbis-Felder und unverändertes PICTURE.
* `practical/GUI-Master.mp3`: CBR 320 kbit/s, Stereo, 48 kHz; gapless decodiert
  864000 Frames, ID3v2.4-Texte und unverändertes APIC. PCM-Korrelation zum WAV
  0,9993117731; kein Anspruch verlustfreier MP3-Codierung.
* `practical/GUI-Stems`: drei verschiedene tatsächliche Instrumentdateien,
  jeweils PCM24, Stereo, 48 kHz, 864000 Frames und 18 Sekunden. Die Summe weicht wegen
  separater Quantisierung um höchstens drei PCM24-LSB vom WAV-Master ab.

Keine Eingangsübersteuerung; Spitzenwert des Masterexports 0,158148.
MP3 anschließend in einem separaten QA-Song wieder importiert und im echten GUI
mit Wellenform, fortschreitendem Transport und aktiven Track-/Mastermetern
wiedergegeben. Regulärer Abschluss nach Speicherung beider QA-Projekte,
Prozess-Exitcode 0. Screenshots/zugängliche UI-Texte: `gui-*.png/.txt`;
unabhängiger Bericht `practical-independent.json`, GUI-Bericht
`gui-acceptance.json`, Abschluss `gui-exit.json`.

### Erhaltene Zwischenstände und diagnostizierte Fehlläufe

Der erste LAME-Linkversuch fehlte wegen der zunächst nicht aufgenommenen
SSE-Quelldatei; der Buildadapter nimmt jetzt die unveränderte Upstream-Datei
`vector/xmm_quantize_sub.c` auf. Im ersten gezielten Testlauf scheiterten sieben
Fälle an QA-Helfern: ein zu großer Decoder-Leseauftrag und eine ANSI-Umwandlung
im Dateinamen-Diagnosetext. Die Helfer lesen jetzt in vorhandenen 4096-Frame-Blöcken
und verwenden UTF-8; Decodergrenzen und Produktionsbudgets wurden nicht erhöht.
Alle 38 gezielten Gruppen bestehen anschließend.

Ein erster Gesamtversuch wurde nach 109 Sekunden mit zwei Leak-Assertions beim
Beenden bestehender Sampler-Fenstertests gesichert und unterbrochen. Die externe
UI-Automation-Verbindung war noch aktiv. Nach ihrem Beenden bestehen dieselben
zwei Gruppen ohne Binär-/Teständerung (2/2, 9,84 Sekunden); anschließend besteht
der vollständige neue Debug-Lauf ohne Assertion oder Leak-Meldung in irgendeiner
erfassten Ausgabe. Das spricht für einen Einfluss der extern gehaltenen
UI-Automation-Provider; es wurde kein Leak-Filter gelockert. `full1-*` bleibt
als unvollständiger Fehllauf erhalten, `full2-*` enthält den neuen Gesamtlauf.

Alle Rohbelege und Buildlogs liegen unter
`out/qa/export-metadata-stems-083`. Beide vollständigen Suiten sind erfolgreich. Geschützte Originale und Veröffentlichung sind ebenfalls abschließend geprüft.


Zusätzlich bestehen nach expliziter Registrierung des Assertion-/Leak-Fehlerfilters
alle 36 nativen/unabhängigen Exportgruppen erneut: Debug 36/36 (50,55 s),
Release 36/36 (41,17 s). Es wurde dabei keine Anwendungsquelle neu kompiliert;
die Release-Binärdatei ist identisch zur tatsächlichen GUI-Abnahme.
Release: 1,5594 ms maximaler gemessener Export-Parallel-Callback gegen 5,3333 ms
Grenze, höchstens 16,9947 ms Export-GUI-Heartbeat gegen 200 ms Grenze.

Die abschließende SHA-256-Prüfung bestätigt 8859 unveränderte geschützte Dateien:
8850 JUCE-Originaldateien, vier SoundFont-Originale sowie fünf NAS-Dateien der
bestehenden Linux-/macOS-Releases. NI-Installationsdateien wurden nicht bearbeitet.
Es wurden ausschließlich Windows-x64-Debug-/Release-Builds ausgeführt.
Der bisherige komplette Windows-Release mit 130 Dateien ist unter
`out/releases/OpenDAW-0.8.3-win-x64-before-export-metadata-stems` gesichert;
der vorherige Projektquellstand liegt zusätzlich als `sources-before.zip` im
QA-Verzeichnis. Veröffentlichungs- und Paketprüfergebnis stehen im folgenden Abschnitt.

Der erste Paketierungsversuch stoppte vor Erstellung des Kandidatenordners:
Die neue Encoder-DLL-Kopie war vor der Zielordnererstellung eingeordnet. Die
Reihenfolge des Paketskripts wurde korrigiert; regulärer Release und Sicherung
waren dabei unberührt. Anwendungsbinaries und Testbudgets bleiben unverändert.


## Veröffentlichung und Paketprüfung

Der reguläre Windows-x64-Release 0.8.3 wurde am 8. November 2026 nach vollständiger
Validierung aktualisiert: `out/releases/OpenDAW-0.8.3-win-x64`.
Vorheriger Stand mit sämtlichen130 Dateien zweimal unverändert erhalten:
`OpenDAW-0.8.3-win-x64-before-export-metadata-stems` und
`OpenDAW-0.8.3-win-x64-before-export-metadata-stems-swap`.
Alle 76 bisherigen Laufzeit-/Benutzerdateien wurden bytegleich übernommen.

Das aktuelle Paket enthält 58 verwaltete Dateien, den SHA-256-Manifest und
76 erhaltene Benutzerdateien, insgesamt 135 Dateien. Scanner und separater
MCP-Server sind mitgeliefert; der tatsächlich abgefragte MCP-Katalog enthält
56 Tools. Paket-Smoketest: Exitcode 0, MCP-stdio-Prüfung erfolgreich. Alle
Paket- und Quellmanifest-Einträge sowie das vollständige zugehörige LAME-
Quellarchiv wurden gegen die aktuellen Dateien geprüft. Der Quellmanifest
umfasst 792 Dateien; Python-Cachedateien sind ausgeschlossen.

OpenDAW.exe SHA-256: `d969e5df5d759d07f4ff922b59816fc3f3bb8c958ddcb3a800b813dbb8b4fa7a`.

Encoder-DLL SHA-256: `8ee829554d4e839ff2f4fe96fc7837c651700217cabbe255b9b70d23d6ebe67d`.

Vollständige LAME-Quellarchivdatei SHA-256: `4d0cbb36b4d60ed7a3c5539ed04192b551575a9e15a2f34ee5bcfbe6423532e3`.

Der Anwendungs-Hash stimmt mit der tatsächlichen GUI-Abnahme überein.
Prüfsummen aller weiteren Paketdateien: `SHA256SUMS.txt`, Quellstand:
`SOURCE_SHA256SUMS.txt`, Toolchain/Versionen: `BUILD_INFO.json`.
Paketprüfung und Sicherungsnachweis: `publication.json`,
`verified-release.json` und `verified-protected-and-changes.json` im QA-Verzeichnis.
Linux und macOS wurden nicht neu gebaut oder veröffentlicht. JUCE-Originale,
SoundFont-Originale und installierte NI-Plugins wurden nicht bearbeitet.
