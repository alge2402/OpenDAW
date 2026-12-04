# OpenDAW 0.8.3: Standard-SoundFont, GM-Import und große Bibliotheken

Arbeitsstand vom 8. November 2026, Windows x64 auf windows-master. Diese Erweiterung
ändert keine Linux-/macOS-Pakete, JUCE-Originalquellen oder installierten Plugins.
Windows x64 Debug und Release sind vollständig gebaut und validiert: jeweils
490 von 490 Regressionstestgruppen, einschließlich aller bisherigen 477 Gruppen.

## Bedienung und Start

Im Instrumentbrowser stehen die Auswahl/Neuzuordnung der MIDI-Standard-SoundFont,
„Keine Standard-SoundFont“, die automatische GM-Zuweisung sowie drei Budgets.
Die Einstellung liegt benutzerbezogen neben der Workspace-Einstellung unter
`out/user-settings/<Benutzerhash>.soundfont` im portablen Datenverzeichnis.
Sie gehört nicht zum Song. Beim ersten regulären Windows-Start wird
`Downloads/FluidR3_GM2-2.SF2` unterhalb des Benutzerverzeichnisses vorgeschlagen.
Linux/macOS erhalten diese Windows-Voreinstellung nicht.

Die Vorbereitung läuft auf einem eigenen Worker. Angezeigt werden die Phasen
Datei öffnen, Struktur/Budget prüfen und Samples dekodieren, anschließend bereit
oder eine konkrete Fehlermeldung mit Hinweis zur Neuzuordnung. Das sind
Phasenangaben, keine geschätzte Prozentanzeige. Arranger und Transport bleiben
bedienbar. Ein MIDI-Import wartet bei laufender Standard-Vorbereitung; intervenierende
Songänderungen verhindern die spätere Übernahme einer veralteten Importanforderung.
Ohne verfügbare Standardbank bleibt OpenDAW benutzbar. Der Importbericht nennt
eine unterbliebene automatische Zuweisung und fehlende Presets ausdrücklich.

## MIDI und Projekte

Nur die durch den vollständigen MIDI-Import neu erzeugten Spuren bekommen die
Standardbank. Vorhandene Spuren, Namen und Plugin-Slots werden nicht ersetzt.
Das Startpreset stammt aus CC0/CC32 und Program Change vor der ersten Note;
Programmwerte sind 0–127, die sichtbaren Kanäle 1–16. Ohne Programmereignis gilt
der GM-Startzustand Program 0. Kanal 10 mit Bank 0/0 verwendet die GM-Drumbank 128.
Spätere Programmwechsel und Bank-Select-Ereignisse bleiben im MIDI-Strom und
wirken beim Spielen. Velocity, Sustain, CC1, Pitch Bend, Tempo- und Taktart-Maps
bleiben erhalten. Nicht verfügbare Bank/Programm-Kombinationen erhalten keine
erfundene GM-Zuordnung; die vorhandene Engine meldet ihren Sinus-Fallback.

Import und Instrumentzuweisung bilden einen Undo-Schritt. Redo stellt dieselben
Projektverweise wieder her. Der Song speichert absolute konkrete Bankreferenzen
und Bank/Programm pro Instrument mit dem bestehenden Projektformat; eine spätere
Änderung der globalen Standardbank ändert gespeicherte Songs nicht. Fehlende
Projektbanken lassen sich über die vorhandene Neuzuordnung reparieren. Formate
1–16 bleiben lesbar, MIDI-Importherkunft nutzt weiterhin Format 16.
Die bestehende Grenze von 16 gleichzeitigen SoundFont-Instrumentenspuren bleibt
erhalten. Ein automatischer Import darüber wird vollständig und verständlich
abgewiesen; die Automatik kann für den Import deaktiviert werden.

## Ursache der bisherigen Größenbegrenzung

Vorher gab es ein explizites Dateilimit von 1 GiB, ein Einzelbank-/Graphlimit
von 2 GiB sowie einen vollständigen temporären Dateipuffer. TinySoundFont las
zusätzlich rohe Sampledaten und dekodierte sie vollständig zu Float32. Ein
anschließendes Realloc für zwei Guard-Samples kopierte die komplette PCM-Bank
nochmals. Zwischenzeitliche Kopien und alte, noch verwendete Rendergraphen
wurden durch eine reine Graphsumme nicht vollständig erfasst.

Nun wird die Eingabe privat per Copy-on-write gemappt. Windows öffnet die Quelle
mit `GENERIC_READ`, `PAGE_WRITECOPY` und `FILE_MAP_COPY`. Ausschließlich legale
RIFF-Padding-Header werden gegebenenfalls im privaten Mapping normalisiert;
Originale bleiben unverändert. Nach der Vorbereitung wird das Mapping geschlossen.
Plain-SF2 wird in einem einzigen Float32-Puffer rückwärts konvertiert, ohne
separaten Rohsamplepuffer und ohne inkrementelle Realloc-Kopien. Der Allocator
reserviert zwei Guard-Samples direkt. SF3 bleibt vollständige Vorbis-Dekodierung;
deren temporäre Allokationen werden ebenfalls begrenzt.

## Vier getrennte Grenzen

| Größe | Grenze / Bedeutung |
|---|---|
| Einzeldatei, RIFF-Format | 32-Bit-Chunklängen; rechnerisch höchstens `UINT32_MAX + 8` Bytes für einen äußeren RIFF-Chunk, zusätzlich Format-/Paddingbedingungen |
| Einzeldatei, aktueller TSF-Reader | **2.147.483.647 Bytes**, weil `tsf_load_memory` eine vorzeichenbehaftete `int`-Länge verwendet |
| Dekodierte Samples einer Bank | höchstens `(2^30 − 1.048.576) × 4` Bytes; geprüfter Abstand zu internen Samplezählern und Vorbis-Wachstum |
| Alle gleichzeitig gehaltenen Quelldateien | konfigurierbar 1/2/4/8/16/32 GiB, maximal **32 GiB** |
| Alle verwalteten dekodierten Samples | separat konfigurierbar bis **32 GiB**, gemeinsam genutzte PCM nur einmal gezählt |
| RAM des TSF-/Vorbis-Allocators | separat konfigurierbar bis **32 GiB**, Standard **2 GiB**; einschließlich temporärer Puffer, Header, Guards, Synth-Kopien und noch lebender alter Graphen |

Die Datei- und Samplebudgets sind Vorgaben für gleichzeitig gehaltene Ressourcen,
keine Zusage, dass ein Rechner 32 GiB physisch bereitstellen kann. Der Allocator
prüft jede Reservierung vor der Allokation und behandelt Betriebssystemfehler.
64-Bit-Additionen werden durch Subtraktionsvergleiche auf Überlauf geprüft.
Budgetsenkungen unter aktive Belegungen werden abgewiesen. Die UI zeigt Dateien,
dekodierte Samples, TSF-RAM und Anzahl gemeinsamer Banken. OS-Seitencache,
Copy-on-write-Mapping-Commit, C++-Verwaltungsobjekte und sonstiger App-RAM sind
nicht Teil dieses TSF-RAM-Zählers; ein entsprechend konservatives RAM-Budget
und OS-Speicherreserve bleiben nötig.

Die RIFF-/Samplefelder folgen der
[SoundFont-Spezifikation 2.04](https://www.synthfont.com/sfspec24.pdf).
SF3 komprimiert einzelne Samples, beseitigt die RIFF-Containergrenze jedoch nicht;
siehe die [FluidSynth-SF3-Dokumentation](https://www.fluidsynth.org/wiki/SoundFont3Format/).
Eine einzelne angeblich standardkonforme 32-GiB-SF2/SF3-Datei wird nicht unterstützt.
Für größere Bestände eignen sich mehrere spezifikationskonforme Bankdateien
unter einer Projekt-/Bibliotheksliste. Ein anderer 64-Bit-Container oder eine neue
Spezifikation würde einen eigenen Parser und explizite Formatkennzeichnung benötigen.

## Gemeinsame Ressourcen und Echtzeit

Ein normalisierter Dateiverweis mit Größe und Änderungszeit dient als schwacher
Cache-Schlüssel. Konkurrierende Cache-Misses werden auf dem Loader serialisiert.
Standardvorbereitung, Graphen und Synthesizer halten gemeinsame Eigentümer.
Jede Spur bekommt über `tsf_copy` eigene vorbereitete Stimmen und 16 Controller-
und Programmzustände; Presets und PCM bleiben geteilt. Der nichtatomare interne
TSF-Referenzzähler wird beim Kopieren/Schließen durch einen Bank-Mutex geschützt,
ausschließlich außerhalb des Audiocallbacks. Die letzte Referenz gibt die Samples
frei; Standardwechsel und Graphretirement erledigen große Freigaben auf Workern.

Der Audiocallback liest nur vorbereitete PCM-Daten, führt keine Dateioperationen
aus und benötigt weder Loader-/Budget-/Owner-Locks noch neue Stimmenallokationen.
Die bestehende Audio-Streamingarchitektur wurde geprüft: Ihr frameorientierter
Cache ist nicht direkt mit TSFs zufälligem Samplezugriff, Schleifen und
Interpolations-Guards kompatibel. **SoundFonts streamen in dieser Version nicht.**
Ein sicherer On-Demand-Pfad benötigt vorgepufferte Sample-Seiten mit Loop-/Guard-
Abdeckung und einer definierten Unterlaufstrategie. Für diese Version werden nur
vollständig vorbereitbare Banken zugelassen; keine unkontrollierte Dekodierung
und kein Dateizugriff als Fallback im Audiocallback.

## Validierung und Veröffentlichung

Im vollständigen Release-Vorlauf wurde außerdem eine bestehende Scanner-Race
sichtbar: Ein abgeschlossener Fehlerstatus enthielt bereits einen Berichtslink,
während der asynchrone Diagnoseschreiber die Datei noch nicht veröffentlicht
hatte (`progress.scan_failure`). `ScanFailureReport::finish` wartet nun begrenzt
auf die vorhandene Writer-Barriere, ausschließlich auf Scanner-/Preflight-Workern.
Die bestehende Regression wurde unverändert zwanzigmal hintereinander bestanden;
danach wurden beide vollständigen Suites erneut erfolgreich ausgeführt. Assertions,
Callback-Budgets und Testzeitlimits wurden nicht geändert.

Ein weiterer Vorlauf deckte einen Fehler im simulierten Gerätetreiber von
`devices.shutdown` auf: Zwei getrennte Hold-Abfragen konnten in die Warteschleife
führen, ohne deren „holding“-Bestätigung zu setzen. Der Testtreiber bestätigt den
Zustand nun innerhalb derselben Verzweigung. Die Abschalt-Assertions, die
Zwei-Sekunden-Grenze und die Freigabeverzögerung bleiben unverändert; produktive
Audiogeräte und Windows-Treiber wurden dafür nicht geändert. Der korrigierte
Test wurde vor den vollständigen Suites jeweils zwanzigmal in Debug und Release
erfolgreich ausgeführt.

Nachweise liegen unter `out/qa/default-font-083`. Der vorherige reguläre Release
liegt vollständig mit SHA-256-Nachweis unter
`out/releases/OpenDAW-0.8.3-win-x64-before-default-soundfont` (110 Dateien).
Die vier Referenzbanken und LEISERIE.MID werden ausschließlich lesend verwendet.
Synthetische und Sparse-Grenztests erzeugen nur kontrollierte QA-Dateien.

### Vollständige Windows-Regressionen

Abschließender Durchlauf: `full5`, nach den letzten beiden Korrekturen der
Lade-/Bereit-Anzeige und des veralteten Hinweises im MIDI-Informationsfenster.
Debug und Release wurden nacheinander gebaut; CTest lief jeweils seriell.

| Profil | Ergebnis | Bisherige Gruppen | Neue Gruppen | Laufzeit |
|---|---:|---:|---:|---:|
| Windows x64 Debug | 490/490 bestanden | 477 | 13 | 764.74 s |
| Windows x64 Release | 490/490 bestanden | 477 | 13 | 629.56 s |

Keine ausgelassenen oder deaktivierten Tests, keine fehlenden bisherigen
Testnamen, keine Fehler-/Assertion-/Leak-Meldungen in den geprüften JUnit-Ergebnissen.
Nachweise: `full5-state.json`, `full5-*-tests.log`, `full5-*-junit.xml` und
`verified-suites.json` im QA-Verzeichnis. Die neuen Gruppen sind:

`app.default_soundfont`, `default_font.banks`, `default_font.boundaries`, `default_font.budgets`, `default_font.controllers`, `default_font.drums`, `default_font.import`, `default_font.library`, `default_font.missing`, `default_font.queued`, `default_font.reference`, `default_font.settings`, `default_font.sharing`.

Geprüft wurden unter anderem persistente Einstellungen/Keine/fehlende Datei,
asynchrone Vorbereitung, verzögerter Import, CC0/32 mit Reihenfolge am selben Tick,
Programmwechsel während Play, GM-Drums auf Kanal 10, Sustain/CC1/Pitch Bend,
unabhängige Controller-/Stimmenzustände, paralleles Kopieren/Schließen,
Undo/Redo, Projekt-Roundtrip und unveränderte bestehende Plugin-Zuweisungen.
Die Echtzeitprüfungen melden keine RT-Allokation/-Freigabe oder Diagnoseverletzung.

Frühe QA-Läufe und ihre Fehlerlogs bleiben erhalten. Neben den oben beschriebenen
Scanner-/Testtreiber-Races wurden ausschließlich neue Testfixtures berichtigt
(NoteData-Feldreihenfolge, eindeutige Eventreihenfolge, isoliertes Zurücksetzen
der QA-Einstellung, einmalige TSF-Referenzzähler-Initialisierung vor der
Steady-State-Messung). Ein kompletter Vorlauf `full4` war bereits in beiden
Profilen grün; `full5` validiert zusätzlich die letzten sichtbaren Textkorrekturen.

### LEISERIE.MID: echte, getrennte Audiorenderings

Die unveränderte Referenzdatei wurde mit sieben Kanalspuren, 83 BPM am Anfang
und fünf Tempoereignissen importiert. Jede Spur wurde separat zwei Sekunden
mit 48 kHz, Stereo, Float32 gerendert und unabhängig auf endliche Samplewerte,
Peak/RMS und ausbleibenden Sinus-Fallback geprüft. Debug und Release liefern
für diese Renderings identische WAV-SHA-256-Werte.

| Kanal | Programmindex | GM-Instrument | Peak | RMS | Fallbacks |
|---:|---:|---|---:|---:|---:|
| 2 | 49 | String Ensemble 2 | 0.1416540 | 0.0243478 | 0 |
| 3 | 49 | String Ensemble 2 | 0.1090161 | 0.0165114 | 0 |
| 4 | 46 | Orchestral Harp | 0.2864904 | 0.0514675 | 0 |
| 5 | 75 | Pan Flute | 0.0543679 | 0.0269269 | 0 |
| 6 | 9 | Glockenspiel | 0.0112373 | 0.0019141 | 0 |
| 7 | 52 | Choir Aahs | 0.0557540 | 0.0125751 | 0 |
| 8 | 80 | Lead 1 (square) | 0.0461581 | 0.0103075 | 0 |

Alle sieben Spuren teilen **296.312.816 Byte** dekodierte FluidR3-Samples;
der PCM-Bestand wird einmal gehalten. Die sieben privaten Synthesizer behalten
ihre eigenen Programme, Stimmen und Controller. Der zusätzliche echte FluidR3-
Drumtest auf Kanal 10 mit Bank 128 erzeugt ebenfalls Audio ohne Fallback.
Nachweise: `audio-evidence.json`, die CSV-/Rohdaten unter
`out/build/x64-{debug,release}/tests/default-font-reference` und die 14 WAV-Dateien
unter `out/qa/default-font-083/audio/x64-{debug,release}/channel-{2..8}.wav`.

### Vier Originalbanken, Budgets und große Container

| Bank | Quelldatei, Byte | Dekodierte Samples, Byte | Presets | Laden Debug / Release, ms |
|---|---:|---:|---:|---:|
| GeneralUser GS | 32,319,396 | 64,187,324 | 287 | 118.50 / 126.21 |
| FluidR3 GM2 | 148,345,256 | 296,312,816 | 189 | 491.29 / 492.48 |
| Yamaha Tyros 4 | 526,011,878 | 1,051,502,356 | 142 | 1810.60 / 1811.87 |
| DSoundFont V4 | 580,195,370 | 1,159,814,304 | 241 | 2231.84 / 2273.40 |

Alle vier Banken wurden gleichzeitig gehalten, mehrfach angefordert, mit
Presetwechseln und Audio geprüft und nach Ende aller Referenzen freigegeben.
Für diesen Test wurde das RAM-Budget kontrolliert auf 4 GiB gesetzt und
anschließend auf 2 GiB zurückgestellt. Der erfasste TSF-/Vorbis-RAM-Verbrauch
mit den vier Bank-/Synth-Ressourcen beträgt 2.579.449.064 Byte; nach der
Freigabe sind Datei-, Sample-, RAM- und Bankzähler wieder null.
Zu niedrige Budgets, Senkung unter aktive Belegung, kontrollierte Allokationsfehler
und 64-Bit-Überläufe werden vor einer unkontrollierten Reservierung abgewiesen.

Ein gültiger selbst erzeugter SF2-Container mit 1,153,449,876 Byte
logischer Länge und nur 131,072 Byte belegtem Datenträgerplatz
(großer zulässiger Sparse-JUNK-Chunk, kleine eigene Samples) wurde tatsächlich
geladen: 130 Presets, Browserauswahl, Presetwechsel und Audio bestanden,
Prozessende 0. Der GUI-Heartbeat lag bei 7,9328 ms. Damit ist die alte starre
1-GiB-Dateigrenze auch mit einem gültigen Container praktisch widerlegt.
Die 4/8/16/32-GiB-Grenztests verwenden Sparse-/Metadatenressourcen und prüfen
Grenzen und Ablehnung, ohne diese Größen in den RAM zu dekodieren. Das ist
keine Behauptung, eine 32-GiB-Einzeldatei oder 32 GiB physische Samples erfolgreich
geladen zu haben. Nachweise: `sparse-valid-bank.json`, `sparse-valid-load.json`,
`sparse-valid-load/`, `default_font.boundaries`, `default_font.budgets`.

### GUI-Abnahme am entsperrten Windows-Desktop

Die Release-App wurde in einer isolierten portablen QA-Kopie visuell bedient:

- Regulärer Start mit asynchroner FluidR3-Vorbereitung und Bereit-/Verbrauchsanzeige.
- GM-Automatik aus/ein, Keine mit vollständiger Freigabe, native Dateiauswahl und erneutes Laden.
- LEISERIE-Import: sieben SoundFont-Slots im Mixer, 83 BPM und konkrete Zuordnungen im Songbericht.
- Ein Undo entfernt den ganzen Import; Redo stellt alle Spuren und Zuordnungen wieder her.
- Song im Format 16 gespeichert und nach App-Neustart geladen.
- Absichtlich fehlender Standardpfad: bedienbarer Arranger, Fehlerhinweis und native Neuzuordnung.
- Standardwechsel zu GeneralUser bei gespeichertem FluidR3-Projekt: Projektklang und Presetwerte bleiben bestehen; zwei gemeinsame Banken sichtbar.
- Rückwechsel zu FluidR3 verwendet die bereits geladene Projektbank; eine gemeinsame Bank sichtbar.
- Beide GUI-Sitzungen regulär beendet, jeweils Prozessende 0.

Die letzten beiden Anzeigekorrekturen ersetzen einen stehen gebliebenen Ladehinweis
durch Bereit/Keine und entfernen den überholten pauschalen Hinweis, SoundFonts
würden nie automatisch zugewiesen. Die visuell geprüfte finale EXE stimmt mit
der veröffentlichten Release-EXE überein (SHA-256-Nachweis).

| Asynchrone Standardvorbereitung | Größte GUI-Heartbeat-Lücke | Unveränderte Grenze |
|---|---:|---:|
| Debug | 8.7739 ms | 250 ms |
| Release | 9.8158 ms | 250 ms |

Screenshots und Einzelbeobachtungen: `gui-observations.json`, `gui-startup-ready.png`,
`gui-seven-mixer.png`, `gui-missing-startup.png`, `gui-footer-ready-fixed.png`,
`gui-project-preserved-after-default-change.png`, `gui-final-shared-fluid.png`.
Die Audiokorrektheit ist durch die Offline-Renderings belegt; eine neue
Qualifikation von Hardware-Audiotreibern wurde damit nicht durchgeführt.

### Windows-Release und Integrität

Der reguläre Release ist `out/releases/OpenDAW-0.8.3-win-x64/OpenDAW.exe`.
Die neue Ausgabe wurde zunächst als getrenntes Candidate-Paket vorbereitet,
einschließlich VST3-Scanner, App-local VC++-Runtime, Lizenzen und dieser Dokumentation.
Vor dem Austausch wurden Smoke-Test, Version 0.8.3, Projektkompatibilität 1–16,
beide Binärhashes, alle Paketdateien und sämtliche Quellhashes geprüft.
Die 65 bisherigen Laufzeit-/Benutzerdateien wurden bytegleich übernommen.
Die neue benutzerbezogene Standard-Einstellung verweist auf die vorhandene
Original-FluidR3-Datei, aktiviert GM und setzt Datei-/Samplebudget auf 32 GiB
sowie TSF-RAM auf 2 GiB. SoundFonts und die private Referenz-MIDI werden nicht gebündelt.

Zusätzlich zur vollständigen 110-Dateien-Sicherung bleibt der bisherige reguläre
Ordner beim Austausch unter `OpenDAW-0.8.3-win-x64-before-default-soundfont-swap`
erhalten. `SHA256SUMS.txt` und `SOURCE_SHA256SUMS.txt` dokumentieren das neue Paket.
`verified-candidate.json`, `verified-release.json`, `completion.json` und
`source-changes.json` im QA-Verzeichnis enthalten die abschließenden Nachweise.

Die Integritätsprüfung umfasst 8.859 geschützte Dateien (8.850 JUCE-Originale,
vier Originalbanken und fünf Linux-/macOS-NAS-Dateien), die unveränderte MIDI-
Referenz, 210 Dateien des bisherigen Windows-0.8.2-Releases samt Sicherung
und die 110-Dateien-Sicherung des bisherigen 0.8.3-Releases. Es werden weder
Linux/macOS neu gebaut noch installierte NI-Plugins geändert.

Verbleibende Grenzen: 2.147.483.647 Byte je eingelesener Datei, geprüfte interne
Sample-/Tabellenzähler, maximal 16 gleichzeitige SoundFont-Instrumentenspuren,
vollständige Samplevorbereitung statt Streaming. Die 32-GiB-Gesamtbudgets sind
konfigurierbare Schutzgrenzen und keine Zusage über vorhandenen physischen RAM.
