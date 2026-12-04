# 05 Spuren und Clips

[Zurück](04-projekte.md) · [Inhaltsverzeichnis](README.md) · [Weiter](06-midi-und-pianoroll.md) · [English](../en/05-tracks-and-clips.md)

## Spurtypen

| Spur | Aufgabe |
| --- | --- |
| MIDI | Enthält MIDI-Clips mit Noten und Ereignissen. Die zugewiesene interne Klangquelle, der SoundFont, Sampler oder das VST3-Instrument erzeugt Audio. |
| Audio | Enthält importierte oder aufgenommene Audio-Clips. Die Clips referenzieren einen Bereich einer Audiodatei. |
| Submix | Sammelt zugewiesene Spuren und leitet das gemeinsame Signal über den Gruppenkanal zum Master. Nutze **Spuren → Submix-Gruppe erstellen** und die Zuordnung im Spurkopf. |
| Cluster | Repräsentiert auf dem Master einen Worker-Rückkanal oder dient als gekoppelter Bus. Host und Kopplung werden getrennt gewählt. [Cluster](11-cluster.md) |

Der Masterausgang ist ein eigener Mixerkanal für die Summenbearbeitung.

## Clips bearbeiten

1. In einer leeren MIDI-Spur erzeugt ein Doppelklick einen MIDI-Clip von einem Takt an der angeklickten Rasterposition. **Clips → MIDI-Clip erstellen** setzt den Clip am sichtbaren Zeitachsenanfang.
2. Für Audio wähle eine passende Audiospur und den Importbefehl im Menü **Audio** oder ziehe eine unterstützte Datei in eine passende Spur. WAV, RF64, FLAC, OGG/Vorbis, MP3 und AIFF-Familie sind im Dateiimport vorgesehen. Verwende [Audioaufnahme](09-audioaufnahme.md) für eigene Takes.
3. Ziehe am Clipkörper, um ihn zu verschieben. Verschiebe senkrecht nur auf kompatible Zielspuren. Beim Ziehen löst **Alt** die Rasterbindung. Ziehe an den Rändern, um den sichtbaren Ausschnitt zu kürzen oder zu erweitern. Ein linker Trim ändert den Startoffset im Quellmaterial.
4. Verwende **Strg-Klick** für Mehrfachauswahl und **Umschalt-Klick** für einen Bereich. **Strg+C** mit **Strg+V** fügt am Playhead ein. **Strg+D** dupliziert, **Entf** löscht die Auswahl. Das Kontextmenü hilft bei überlappenden Clips.
5. Für gemeinsam genutzte Pattern-Instanzen nutze die Verknüpfung im Menü **Clips**. Mit **Unabhängig machen** erhältst du eine separat bearbeitbare Instanz.

## Transport, Tempo und Wiederholung

Setze den Playhead im Lineal. Mit **IN = Position** und **OUT = Position** definierst du die Grenzen, mit **Loop** schaltest du die Wiederholung ein. **Auswahl = Bereich** übernimmt eine geeignete Clipauswahl. Der Start liegt vor dem Ende. Takt:Beat:Tick verwendet 960 PPQ. Das Basistempo ist von 20 bis 400 BPM einstellbar. Bei einer aktiven Tempo-Map zeigt der Transport das Tempo am Playhead und sperrt die Basistempo-Eingabe.

[Zurück](04-projekte.md) · [Inhaltsverzeichnis](README.md) · [Weiter](06-midi-und-pianoroll.md) · [English](../en/05-tracks-and-clips.md)
