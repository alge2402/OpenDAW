# 09 Audioaufnahme

[Zurück](08-mixer-und-automation.md) · [Inhaltsverzeichnis](README.md) · [Weiter](10-audioexport.md) · [English](../en/09-audio-recording.md)

## Eine Audiospur aufnehmen

1. Öffne **Optionen → Audiogeräte**. Wähle das gewünschte Backend, Ein- und Ausgabegerät und die zu öffnenden Eingänge. Wähle **Anwenden**. Starte die Engine, falls sie geschlossen ist. Manche Backends verlangen Ein- und Ausgang am selben Interface.
2. Erzeuge unter **Spuren** eine **Audio-Spur** und markiere ihren Spurkopf. Wähle im Eingabefeld oberhalb der Spuren einen aktiven Mono-Kanal oder ein Stereopaar.
3. Schalte die ausgewählte Spur mit der Arm-Schaltfläche aufnahmebereit. Warte auf **Aufnahme bereit**. Das Feld **Monitoring** schaltet das Eingangssignal zur Kontrolle auf die Ausgabe.
4. Setze den Playhead, klicke **Record**, und beobachte den Pegel. Beende den Take mit **Stop**. Warte, bis die Audiodatei fertig geschrieben ist und der Clip auf der Spur erscheint.
5. Höre den Take ab und speichere das Projekt. Bewahre die referenzierte Audiodatei beim Verschieben oder Sichern des Projekts auf.

> **Warnung:** Software-Monitoring ist anfangs ausgeschaltet. Verwende bei einem Mikrofon Kopfhörer, wenn du Monitoring einschaltest. Pegelmessung und Aufnahme funktionieren auch ohne Monitoring.

## Speicherort und Probleme

Bei einem gespeicherten Projekt schreibt OpenDAW neue Aufnahmen nach `<Projektname> Media/Recordings` neben der Projektdatei. Ohne Projektpfad verwendet es `out/recordings` im aktiven Profil. Die Audiodatei ist eine WAV. Die Arranger-Loop-Wiedergabe wird während der Aufnahme ausgesetzt. Die Oberfläche unterstützt eine aktive Aufnahmespur, Mono oder Stereo. Der Menüeintrag **Audio aufnehmen (geplant)** ist deaktiviert. Verwende die Arm-Schaltfläche und den gemeinsamen Transport.

Fehlt **Aufnahme bereit**, prüfe aktive Eingänge, ausgewählten Kanal, Zielspur und laufende Engine. Bei Geräteverlust oder einem Schreibfehler prüfe den Status und ob der Take vollständig abgelegt wurde, bevor du weiterarbeitest. Speicherort und Diagnose findest du unter [Einstellungen](13-einstellungen.md) und [Fehlerbehebung](14-fehlerbehebung.md).

[Zurück](08-mixer-und-automation.md) · [Inhaltsverzeichnis](README.md) · [Weiter](10-audioexport.md) · [English](../en/09-audio-recording.md)
