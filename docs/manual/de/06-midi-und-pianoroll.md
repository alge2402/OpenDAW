# 06 MIDI und Piano Roll

[Zurück](05-spuren-und-clips.md) · [Inhaltsverzeichnis](README.md) · [Weiter](07-instrumente-und-plugins.md) · [English](../en/06-midi-and-piano-roll.md)

## Noten und Ereignisse

![Piano Roll aus dem RC6-Testprojekt](../assets/piano-roll.png)

Wähle einen MIDI-Clip und öffne die Piano Roll. Ein Klick ins leere Gitter erstellt eine Note mit Rasterlänge und aktueller Velocity. Ziehe den Körper zum Verschieben und den rechten Rand für die Länge. Ziehe mit Umschalt im freien Bereich ein Auswahlrechteck. **Velocity** reicht von 1 bis 127 und wirkt auf die Auswahl oder auf neue Noten. In der unteren Velocity-Spur kannst du die Werte ziehen. Der MIDI-Kanal wird pro Note geführt. Quantisiere ausgewählte Noten mit **Q** und prüfe die Übergänge im Loop. Die Controller-Ansicht dient der Bearbeitung unterstützter MIDI-Ereignisse.

## MIDI-Eingang und Aufnahme

1. Öffne **Optionen → MIDI**. Wähle den Hardware-MIDI-Eingang oder die virtuelle Tastatur als Aufnahmeeingang. Ordne im Zielmenü eine MIDI-Spur zu.
2. Lade ein hörbares Instrument. Wenn du den MIDI-Monitor nutzt, vergewissere dich für musikalisches Spiel, dass **Nur Diagnose: kein Instrument / keine Aufnahme** ausgeschaltet ist.
3. Markiere im Arranger die Zielspur und schalte sie für Aufnahme bereit. Setze den Playhead und klicke **Record**.
4. Spiele die Noten und beende den Take mit **Stop**. Der fertige Take erscheint als MIDI-Clip. Öffne ihn in der Piano Roll zur Kontrolle. Ein Gerätewechsel während der Aufnahme kann gesperrt sein.
5. Bei hängenden Noten verwende **Panic** im MIDI-Fenster. Der Befehl beendet aktive Live-Noten. Prüfe den Eingang und den Aufnahmezustand vor dem nächsten Take.

OpenDAW sendet MIDI in den internen Instrumenten-, Plugin- oder Clusterpfad und exportiert SMF. Im MIDI-Dialog gibt es keine zuweisbare externe Hardware-MIDI-Ausgabe pro Spur.

## Oktaven, Transposition und Keyswitches

**MIDI-Note 60** ist die verlässliche Referenz. In OpenDAW kannst du dafür **C4** (Standard) oder **C3** anzeigen. Die Anzeige lässt MIDI-Notennummern, gespeicherte Noten, MIDI-Dateien und erklingende Tonhöhe unverändert. Ein Plugin kann dieselbe Note anders beschriften. Vergleiche deshalb die MIDI-Nummer. Spur- und Plugin-Transposition ändern den gespielten Ton. Beide Offsets können sich addieren.

Ein Keyswitch ist eine Note, die ein bestimmtes Instrument auf seinem Kanal als Artikulationswechsel interpretiert. Zeichne die vom Instrument verlangte Nummer kurz vor der musikalischen Note und prüfe das Ergebnis beim Abspielen. OpenDAW verwendet dafür den normalen MIDI-Notenpfad. Eine allgemeine Artikulationszuordnung für beliebige Plugins ist in der Oberfläche nicht vorhanden.

## MIDI-Dateien

Importiere über **Datei → MIDI-Datei importieren**. Die MIDI-Song-Information hilft beim Prüfen von Spuren, Kanälen, Tempo- und Taktartwechseln. MIDI-Dateien enthalten keine Audioaufnahme. Ordne Klänge nach dem Import bei Bedarf zu. **SMF Typ 0 exportieren** schreibt eine gemeinsame MIDI-Spur, **SMF Typ 1 exportieren** mehrere Spuren in die Datei.

[Zurück](05-spuren-und-clips.md) · [Inhaltsverzeichnis](README.md) · [Weiter](07-instrumente-und-plugins.md) · [English](../en/06-midi-and-piano-roll.md)
