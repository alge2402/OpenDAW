# 17 Keyboard Performance und Keyboard Arranger

[Zurück](16-mcp-server.md) · [Inhaltsverzeichnis](README.md) · [Weiter](18-dj.md) · [English](../en/17-keyboard.md)

**Keyboard Performance** verteilt dein Spiel auf Instrumentzonen. **Keyboard Arranger** ergänzt eine automatische Begleitung, die den erkannten Akkorden folgt. Beide Betriebsarten findest du unter **Modus**.

## Ein Instrument live spielen

1. Öffne **Modus → Keyboard Performance** und wähle den MIDI-Eingang deines Keyboards. Bei Controllern mit mehreren Anschlüssen wähle den Port, über den die Tasten Noten senden. Mit der Bildschirmtastatur kannst du auch ohne Hardware spielen.
2. Klicke **+ Zone**. Jede Zone steuert eine eigene MIDI-Spur. Du kannst bis zu vier Zonen einrichten.
3. Wähle die Zone und lade über **SoundFont / Presets**, **Sampler** oder **VST3** ein Instrument. Prüfe, ob das Instrument spielbereit ist, und spiele eine Note.
4. Stelle für die Zone Lautstärke und Panorama ein. Notenbereich, Oktave, Halbtontransposition, Anschlagdynamik und MIDI-Kanäle lassen sich pro Zone einstellen.

## Split und Layer

| Ziel | Einstellung |
| --- | --- |
| Links Bass, rechts Piano | Lege zwei Zonen an. Wähle **Split lernen** und spiele die erste Taste der oberen Zone. |
| Piano und Streicher auf denselben Tasten | Weise beiden Zonen überlappende Notenbereiche zu. Eine Taste im gemeinsamen Bereich löst beide Instrumente aus. |
| Einsatz erst bei kräftigem Anschlag | Setze die untere Velocity-Grenze der betreffenden Zone höher. Mit der Velocity-Kurve passt du danach ihr Ansprechverhalten an. |

Die Bereichsgrenzen zählen mit. OpenDAW prüft den Eingangsbereich vor der Transposition. **Panic** beendet hängende Live-Noten und löst Sustain.

## Performance speichern oder aufnehmen

Mit **Speichern** im Performance-Bereich legst du ein Performance-Preset an. Es speichert die Zonen und ihre Instrumentkonfiguration. Externe SoundFonts und Samples werden referenziert. Für eine Aufnahme auf einer Instrumentspur wähle die Zone und klicke **Zone aufnehmen**. Starte anschließend die MIDI-Aufnahme über den Transport. [MIDI und Piano Roll](06-midi-und-pianoroll.md)

## Mit automatischer Begleitung spielen

1. Wähle **Modus → Keyboard Arranger** und lade einen Style. Prüfe die Instrumente und Pegel der Begleitspuren.
2. Stelle den Akkordbereich für die linke Hand ein. Spiele dort etwa einen C-Dur-Dreiklang und prüfe den erkannten Akkord. Die rechte Hand spielt über die Performance-Zonen.
3. Starte die Begleitung direkt oder schalte **Sync Start** scharf. Bei **Sync Start** beginnt die Begleitung mit einem neuen gültigen Akkord.
4. Wähle **Main A–D**, **Intro**, **Fill**, **Break** oder **Ending**. Abschnittswechsel setzen an musikalischen Grenzen ein. Die Begleitung arbeitet im 4/4-Takt und folgt dem Songtempo.

## Begleitung als MIDI-Clips übernehmen

Schalte den Songloop aus. Klicke **Performance aufnehmen**, spiele deinen Take und wähle **Aufnahme stoppen**. Mit **In MIDI-Clips übernehmen** schreibst du die Aufnahme auf die zugehörigen DAW-Spuren. Wechsle zu **DAW**, um die MIDI-Clips weiterzubearbeiten. Falls du die Aufnahme wiederholen möchtest, wähle vor der Übernahme **Take verwerfen**.

[Zurück](16-mcp-server.md) · [Inhaltsverzeichnis](README.md) · [Weiter](18-dj.md) · [English](../en/17-keyboard.md)
