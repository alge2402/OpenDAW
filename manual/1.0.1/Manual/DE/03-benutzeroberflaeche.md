# 03 Benutzeroberfläche

[Zurück](02-erste-schritte.md) · [Inhaltsverzeichnis](README.md) · [Weiter](04-projekte.md) · [English](../EN/03-user-interface.md)

## Orientierung im Hauptfenster

![Arranger mit Spurköpfen und Clips](../assets/arranger.png)

| Bereich | Aufgabe und Bedienelemente |
| --- | --- |
| Arranger | Spurköpfe links, Taktlineal und Marker oben, Clips im Zeitraster. Die Abspiellinie zeigt die Wiedergabeposition. Im klassischen Arbeitsbereich bearbeitest du Songclips direkt. |
| Navigation | **Cluster** führt zur Hostauswahl, **Home** zurück zum lokalen Kontext. **Instrumente / SoundFonts** und **VST3** öffnen die Browser. Der Kontext zeigt, auf welchem Host du gerade arbeitest. |
| Transport | **Play**, **Stop** und **Record**. Tempo und Taktart stehen neben Loop, IN/OUT und Zeitanzeige. **Follow an**, **Follow aus** und **Follow fortsetzen** steuern beim Abspielen die automatische Ansicht. |
| Mixer | **Ansicht → Mixer** oder **Ansicht → Arranger + Mixer**. Kanäle besitzen Fader, Panorama, Mute/Solo und Pegelanzeigen. Kompakte und erweiterte Darstellung sind verfügbar. |
| Piano Roll | MIDI-Clip doppelklicken oder **MIDI → Piano Roll öffnen**. Raster, Kanal und Velocity stehen neben dem Notengitter. |
| Automation | Kanal markieren und **Ansicht → Spurautomation bearbeiten** wählen. Die Masterautomation hat einen eigenen Eintrag im Ansichtsmenü. |
| Optionen | **Audiogeräte**, **MIDI**, **Sprache**, **KI / MCP und Cluster-Vorbereitung** und **Cluster**. |
| Werkzeuge und Hilfe | Werkzeuge für Signaldiagnose, Audio-/MIDI-Analyse und SoundFont-Editor. **Hilfe** enthält Systemdiagnose und Versionsdialog. |

Im Menü **Ansicht → Arbeitsbereich** findest du den klassischen Arbeitsbereich, Pattern, Gruppen und Session. Pattern-Instanzen können ihre Quelle teilen. Session-Clips lassen sich unabhängig vom Arranger starten. Mit **Arranger-Wiedergabe aktivieren** wechselst du zurück. Unter **Modus** stehen DAW, [Keyboard Performance und Keyboard Arranger](17-keyboard.md) sowie [DJ](18-dj.md) zur Auswahl. Die folgenden Editierabläufe beziehen sich auf den DAW-Modus.

## Tastatur

| Kürzel | Kontext |
| --- | --- |
| Strg+N / O / S | Neuer Song, Öffnen, Speichern im lokalen DAW-Kontext |
| Strg+Z / Strg+Y / Strg+Umschalt+Z | Rückgängig oder Wiederholen |
| Strg+X / C / V / D | Clip ausschneiden, kopieren, am Playhead einfügen oder duplizieren, wenn der Arranger den Fokus hat |
| Entf oder Rücktaste | Ausgewählte Clips, Noten oder Automationspunkte im aktiven Bereich löschen |
| Strg+A / Q | In der Piano Roll alle Noten wählen oder die Auswahl quantisieren |
| Pfeile / Umschalt+↑ oder ↓ | Piano Roll. Links/rechts verschiebt um einen Rasterschritt, hoch/runter transponiert um einen Halbton oder mit Umschalt um eine Oktave. |

Kürzel sind kontextabhängig. Verwende bei fokussierten Textfeldern, Dialogen oder in der Remote-Ansicht die sichtbaren Bedienelemente.

[Zurück](02-erste-schritte.md) · [Inhaltsverzeichnis](README.md) · [Weiter](04-projekte.md) · [English](../EN/03-user-interface.md)

## Automatischer OUT-Stopp

Aktiviere unter **Optionen** den automatischen Stopp am OUT-Marker. Setze IN und OUT im Arranger und starte vor OUT. Die Wiedergabe endet am Marker. Prüfe Loop und den gewählten Transportbereich, wenn der Transport vorher zurückspringt. Der OUT-Stopp arbeitet unabhängig von der Bereichsauswahl im WAV-Export.
