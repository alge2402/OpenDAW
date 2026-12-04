# 02 Erste Schritte

[Zurück](01-installation.md) · [Inhaltsverzeichnis](README.md) · [Weiter](03-benutzeroberflaeche.md) · [English](../en/02-getting-started.md)

## Eine Melodie erstellen und als WAV ausgeben

Das Beispiel erzeugt einen MIDI-Clip mit einer gezeichneten C-Dur-Figur. Der interne Sinus reicht für den ersten Test.

1. Starte OpenDAW über den [Starter deines Pakets](01-installation.md). Wähle **Datei → Neuer Song** und im Dialog **Single-Host**. Entscheide bei ungespeicherten Änderungen zuerst, ob du speichern willst.
2. Öffne **Optionen → Audiogeräte**. Wähle Backend, Ausgabegerät und ein Stereopaar. Verwende eine angebotene Rate und Puffergröße. Wähle **Anwenden**. Wenn die Anzeige eine geschlossene Engine meldet, wähle **Engine starten**.
3. Wähle **Spuren → MIDI-Spur erstellen** und klicke auf den neuen Spurkopf.
4. Öffne **Plugins → Instrumente / SoundFonts**. Wähle die neue MIDI-Spur im Zielfeld und klicke **Sinus-Fallback**. Alternativ lade eine eigene SF2/SF3, wähle ein Preset und klicke **Instrument zuweisen**. Schließe das Fenster.
5. Doppelklicke in der leeren MIDI-Spur am Anfang von Takt 1. Das erzeugt einen Clip von einem Takt. Doppelklicke den Clip, um die **Piano Roll** zu öffnen.
6. Stelle ein passendes Raster ein. Klicke im ersten Takt nacheinander bei den vier Beats auf MIDI-Noten **60, 64, 67, 72**. In der Standardanzeige sind das C4, E4, G4 und C5. Ziehe am rechten Notenrand für die Dauer. **Velocity** bestimmt die Anschlagstärke.
7. Klicke im Taktlineal auf den Anfang von Takt 1. Drücke **Play** in der Transportleiste. Beobachte den Ausschlag im Mixer. Drücke **Stop**, sobald die Figur abgespielt ist.
8. Wähle **Datei → Speichern** oder **Strg+S**. Lege `Erste-Melodie.opendaw` in einem beschreibbaren Arbeitsordner ab.
9. Wähle **Datei → Audio exportieren**. Wähle **Gesamter Song**, **Mastermix**, **WAV**, **48.000 Hz**, **Stereo** und **24-Bit PCM / TPDF**. Stelle den Nachlauf auf 0 Sekunden.
10. Klicke **Audio exportieren...**, wähle `Erste-Melodie.wav` im Arbeitsordner und warte auf den Abschluss. Öffne die WAV in einem Player und prüfe, ob die Figur hörbar ist.

Die `.opendaw` bleibt bearbeitbar. Die WAV enthält das gerenderte Audio. Bei Stille prüfe die [Signalkette](14-fehlerbehebung.md).

[Zurück](01-installation.md) · [Inhaltsverzeichnis](README.md) · [Weiter](03-benutzeroberflaeche.md) · [English](../en/02-getting-started.md)
