# SoundFont-Instrumente — OpenDAW 0.7.0

Aktuelle Reparatur und reale Banktests für 0.8.2:
[SF2-/SF3-Diagnose](SOUNDFONT_SF2_SF3_DIAGNOSIS.md).
Die anschließende CC1-Reparatur und ihre getrennte Hardware-Abnahme stehen in
[Modulationsrad / SF2-Modulatoren](SOUNDFONT_CC1_MODULATION.md).

## Backend und Abhängigkeiten

Das JUCE-freie Modul `opendaw_instruments` verwendet TinySoundFont und
stb_vorbis aus festgelegten, mitgelieferten Quellständen. SF2-PCM und SF3-Vorbis
werden auf dem Graph-Worker geladen und decodiert. Es gibt keinen weiteren
MIDI-Player oder FluidSynth-Audiotreiber.

FluidSynth wurde auf Plattformunterstützung, LGPL-2.1 und Echtzeitverhalten geprüft.
Seine dokumentierte interne Ereignisauflösung von 64 Samples würde die bisherige
Samplegenauigkeit der Klangerzeugung einschränken. Deshalb wurde für diesen
Meilenstein TinySoundFont gewählt. Dessen SoundFont-Funktionsumfang ist kleiner;
es ist keine vollständige FluidSynth-/GS-Emulation.
[FluidSynth-API](https://www.fluidsynth.org/wiki/api/synthesis-params/),
[FluidSynth-Quellen und Lizenz](https://github.com/FluidSynth/fluidsynth),
[TinySoundFont](https://github.com/schellingb/TinySoundFont).

Quellstände, MIT-Lizenzen, Hashes und lokale Anpassung stehen in
[THIRD_PARTY.md](THIRD_PARTY.md). Die SoundFont-Bibliotheken benötigen kein Netz,
keine DLL-Installation und kein JUCE.

## Eigene Instrumente verwenden

Die Auswahl ist frei: OpenDAW ist an keinen Banknamen, Anbieter oder Downloadort
gebunden. Benutzer stellen SF2-/SF3-Dateien selbst bereit. Es gibt keinen
automatischen SoundFont-Download, auch nicht aus dem Internet Archive. Bis zu
16 Bibliotheken können gleichzeitig im Projekt registriert sein und von
verschiedenen MIDI-Spuren verwendet werden; Speichergrenzen gelten zusätzlich.

1. Eine MIDI-Spur oder einen Group-Sound anlegen.
2. `Plugins → Instrumente / SoundFonts...` öffnen.
3. `SF2/SF3 laden...` wählen. Nach dem asynchronen Aufbau erscheinen verfügbare
   Presets oder ein verständlicher Ladefehler.
4. Zielspur beziehungsweise Group-Sound, Bibliothek und Kategorie wählen.
5. Bank/Programm/Preset auswählen und `Instrument zuweisen` drücken.
6. Pattern oder klassischen MIDI-Clip über Play beziehungsweise Session starten.

Die Kategorien sind Pianos, Chromatic Percussion, Organs, Guitars, Bass, Strings,
Brass, Woodwinds, Synth Leads, Synth Pads, Sound Effects und Drums. Die Zuordnung
folgt GM-Programmnummern; ethnische Presets sind nächstpassenden Kategorien
zugeordnet. Angezeigt werden tatsächliche Presetnamen der Datei. Group-Sounds
sind Aliase auf MIDI-Spuren und teilen deren Instrumentzustand.

Bank und Programm verwenden rohe MIDI-Zahlen: Programm 0–127 entspricht den
üblichen GM-Instrumenten 1–128. Alle 128 Nummern werden unterstützt, wenn die
gewählte Datei diese Presets enthält. Bank 128 wird als Schlagzeugbank behandelt.
Ausdrücklich mit `Kit` benannte GS-Aliase in Bank 120 erscheinen ebenfalls in
der Drum-Kategorie; ihre tatsächliche Bank-/Programmnummer bleibt erhalten.
MIDI-Kanal 10 startet dort mit Programm 0; bei explizit gewählter Drum-Bank gilt
deren gewähltes Programm. Andere Kanäle beginnen mit dem Spur-Preset.
Die GM-Zuordnung folgt [General MIDI Level 1](https://midi.org/general-midi-level-1).

`Sinus-Fallback` weist das bisherige Testinstrument zu. `Entladen (Sinus)` entfernt
die Bibliotheksreferenz und setzt ihre Spurzuordnungen in einem Undo-Schritt zurück.
Die API schützt verwendete Fonts ohne dieses explizite Fallback-Flag vor Entladung.

`Datei austauschen...` ersetzt die Datei der ausgewählten Bibliothek. Bei einer
fehlenden oder unbrauchbaren Datei heißt die Aktion `Datei neu zuordnen...`;
der Browser markiert den Eintrag als Dateifehler. Eine beliebige eigene SF2/SF3
kann als Ersatz gewählt werden. Bibliotheks-ID, Name und alle Bank-/Programm-
Zuordnungen bleiben erhalten. Group-Sounds verwenden den gespeicherten
Instrumentzustand ihrer MIDI-Spur. Mehrere Slots auf derselben Spur teilen
diesen Zustand; unterschiedliche Instrumente benötigen eigene Spuren.

Austausch und Neuzuordnung sind ein Undo-/Redo-Schritt über
`SessionTransaction{RelinkSoundFont{id,path}}`. Derselbe Command ist für spätere
externe Adapter verfügbar. Erreichbarkeit, Größe, Pfad und decodierbarer Inhalt
werden vor Übernahme geprüft. Der Dateidialog prüft auf einem Hintergrundthread;
sein Ergebnis wird mit Lebensdauer- und Revisionsprüfung übernommen. Direkte
Command-Aufrufe validieren auf ihrem Control-Thread. Bei einem Ladefehler bleiben
Bibliotheksreferenz und bestehende Instrumentenzuordnung unverändert. Fehlt das
gespeicherte Preset in der Ersatzbank, bleibt die Zuordnung erhalten und der
Sinus-Fallback greift bis zur Wahl eines verfügbaren Presets.

Hinzufügen, Entladen und Austausch verändern Projektreferenzen. Die installierten
Dateien werden weder kopiert noch gelöscht oder überschrieben. Undo stellt
Projektpfad und Zuordnungen wieder her, nicht frühere Inhalte extern veränderter
Dateien. Der sichere Graphwechsel gilt auch beim Austausch einer verwendeten Bank.

`Neu pruefen` baut den Graphen erneut und umgeht dabei den Decode-Cache auch bei
unveränderten Dateimetadaten. Normale Graphänderungen teilen vorbereitete Banken;
geänderte Dateigröße oder Änderungszeit veranlasst dabei ebenfalls erneutes Laden.

## MIDI-Verhalten und Grenzen

| Ereignis | SoundFont-Wirkung |
|---|---|
| Note-On/-Off, Velocity | Sample-Zonen, SoundFont-Hüllkurven und eigene Note-ID-Zuordnung |
| CC0/32 | Bank MSB/LSB, wirksam für die folgende Programmwahl |
| CC1 | linearer SF2-Standardmodulator zur Vibrato-LFO-Pitchtiefe; globale/lokale Instrument- und Presetwerte einschließlich Nullüberschreibungen |
| Program Change | Presetwechsel für folgende Noten, bestehende Stimmen behalten ihr Sample |
| CC7/39, 10/42, 11/43 | 14-Bit-Lautstärke, Panorama, Expression |
| CC64 | Sustain; Pedal loslassen gibt gehaltene Noten frei |
| Pitch Bend | 14-Bit, feste Spanne ±2 Halbtöne |
| Channel / Poly Pressure | zusätzliche Lautstärkeskalierung bis insgesamt 1,5; keine freie SF2-Modulatormatrix |
| CC120 | sofortiges All Sound Off |
| CC121 | Controller-Reset mit erhaltenem Volume/Pan, gelöstem Sustain und zurückgesetztem Bend/Druck |
| CC123 | All Notes Off mit Release, Sustain wird weiter berücksichtigt |

Nicht interpretiert werden die übrige allgemeine SF2-Modulatormatrix,
Chorus/Reverb-Sends, RPN/NRPN, Hersteller-SysEx und sonstige nicht aufgeführte Controller.
Solche MIDI-Daten bleiben im Projekt und SMF erhalten und werden an die optionale
MIDI-Sink-Schnittstelle mit Sampleposition übergeben. Nicht intern ausgeführte
Ereignisse werden gezählt. Es gibt noch keinen Hardware-MIDI-Ausgang.
Enthält ein Font Modulatoren, Effekt-Sends oder `sm24`, meldet der Katalog die
bekannte Einschränkung. `sm24`-Zusatzpräzision wird nicht ausgewertet.

ROM-Samples, gemischte PCM-/Vorbis-Dateien und mehrkanalig komprimierte einzelne
SF3-Samples werden mit Fehler abgewiesen. Samplegrenzen und Tabellen werden vor
Verwendung geprüft. Komplexe reale Banken können vom Funktionsumfang des Backends
abhängen; vollständige SF2-/GS-Konformität ist nicht nachgewiesen. Die Offline-
Fixture ersetzt keinen Hörvergleich aller Instrumente einer fremden Bank.

## Echtzeit und Lebensdauer

Ein Font hat einen unveränderlichen, stimmenfreien Sample-/Preset-Quellzustand.
Pro zugewiesener MIDI-Spur wird außerhalb des Callbacks ein Runtime-Synth mit 16
vorbereiteten Kanälen und 128 Stimmen angelegt. Höchstens 16 Spuren dürfen
SoundFonts verwenden. Weitere Grenzen: 16 Bibliotheksreferenzen, 1 GiB
Quelldatei, 2048 Presets und 2 GiB angenommene decodierte Bibliotheken.
Der Loader begrenzt Quelldateipuffer und temporäre Drittanbieter-Allokationen
zusammen auf 8 GiB je Ladevorgang. Große Windows-Puffer verwenden Virtualspeicher,
damit die Debug-CRT beim Freigeben nicht den GUI-Heap blockiert. Dies ist keine
Prozess-RAM-Garantie: Runtime-Strukturen, andere Ladevorgänge und ausklingende
alte Graphen können zusätzlich existieren.
Abgewiesene Banken verbleiben nicht als decodierte Kopien im Cache.

SoundFont-Allokatoren laufen durch die im Offline-Test instrumentierten Heap-
Wrapper. Vorbis-Parsing, Dateizugriff, Voice-Pool-Erstellung, Graphbau und
Freigaben erfolgen außerhalb des Audiocallbacks. Ein schwacher Cache vermeidet
doppelte Decodierung bei der Dialogübernahme und hält keine Bank dauerhaft am
Leben. `Neu pruefen` verwirft auch gecachte Fehler und lädt bei unveränderter
Dateigröße und Zeitmarke erneut. Der Renderpfad benutzt vorbereitete Stimmen
und feste Arrays. Die stabile Wiedergabe-ID beendet genau die zugehörige Note;
gleiche Tonhöhe auf demselben Kanal darf mehrfach überlappen.

Bei voller Polyphonie werden älteste Stimmen in einen festen 128er-Tail-Pool mit
kurzem Release übernommen. Ein weiterer fester Residual-Pool glättet erneute
Verdrängung. Es gibt keine dynamische Erweiterung im Callback. SoundFont-ADSR
und Stealing-Release unterscheiden sich von der 5/20-ms-Hüllkurve des Sinus.

Unveränderte Spur-Instrumente überleben Mixer-/Graphänderungen. Der Worker liest
oder verändert ihren Renderzustand nicht. Neue Instrumente werden separat
vorbereitet; beim Graphwechsel klingen alte Instrumente etwa 20 ms aus, neue
werden eingeblendet. Der alte Graph wird bis Fade-Ende gehalten und erst auf dem
Worker freigegeben. Weitere Adoption wird nötigenfalls verschoben. Sample-Rate-
Änderungen setzen vorbereitete Synthzustände ohne neue Speicheranforderung um.

Fehlende, unlesbare oder unbrauchbare Fonts bleiben als Projektzuordnung erhalten.
Die UI meldet die Ursache, die Spur spielt Sinus. Auch ein fehlendes Preset fällt
auf Sinus zurück; ein späterer gültiger Program Change kann den Font wieder nutzen.
Die Telemetrie zählt solche Fallback-Notenstarts. Projektladen ersetzt keine Fonts.

## Standardinstrumentensatz

Ein mitgelieferter GM-Klangsatz kann später als optionale Komponente ergänzt
werden, sobald Herkunft und Weiterverbreitungsrechte geklärt sind. Freie Auswahl
eigener Bibliotheken und der integrierte Fallback bleiben davon unabhängig.

Es wird kein SoundFont automatisch heruntergeladen oder mitgeliefert. GeneralUser
GS 2.0.3 wurde anhand der Autorenlizenz geprüft; diese beschreibt Unsicherheit über
die Herkunft einzelner Samples. Deshalb wird die vom Benutzer gewählte SF2/SF3-Datei
verwendet. [Autorenlizenz GeneralUser GS](https://raw.githubusercontent.com/mrbumpy409/GeneralUser-GS/main/documentation/LICENSE.txt).

Ohne eigene Bank funktioniert die DAW mit dem Sinus-Testinstrument. Sie liefert
dann keine 128 unterschiedlichen GM-Klänge und kein echtes Drum-Kit. Die Testbank
enthält ausschließlich selbst erzeugte Töne; ihre 128 GM-Nummern teilen absichtlich
dasselbe Sample. Weitere Bank-/Drum-Presets dienen der messbaren Routingprüfung.
