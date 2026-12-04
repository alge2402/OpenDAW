# 10 Audioexport

[Zurück](09-audioaufnahme.md) · [Inhaltsverzeichnis](README.md) · [Weiter](11-cluster.md) · [English](../en/10-audio-export.md)

## Mastermix oder Stems exportieren

![RC6-Dialog für den Audioexport](../assets/audio-export-de.png)

1. Beende Aufnahmen und öffne **Datei → Audio exportieren**.
2. Wähle **Gesamter Song** oder **Zwischen IN und OUT**. Prüfe für einen Bereich vorher die Transportgrenzen. Die **Loop**-Schaltfläche steuert die Wiedergabe. Die Bereichsauswahl im Exportdialog steuert die Datei.
3. Wähle **Mastermix** für eine Summendatei oder **Einzelspuren (Stems)**. Bei Stems kannst du die Spuren auswählen und die Bearbeitung einstellen. Prüfe Mute/Solo und gruppierte Spuren vor dem Start.
4. Wähle Format, Rate, Kanalzahl und PCM-Bittiefe beziehungsweise MP3-Qualität. Setze den **zusätzlichen Effekt-Nachlauf** zwischen 0 und 60 s. Er verlängert das ausgegebene Audio nach dem gewählten Bereich, damit beispielsweise ein Hall ausklingen kann.
5. Wenn ein VST3-Plugin mehr Verarbeitungszeit braucht, aktiviere **Echtzeitnah rendern (Plugin-Kompatibilität)**. Die Option bremst die Offline-Berechnung. Klicke **Audio exportieren...**. Wähle für den Mastermix einen Dateinamen und für Stems einen neuen Zielordner. Warte auf den Abschluss und öffne die erzeugte Datei oder die einzelnen Stems.

| Format | Rate | Kodierung |
| --- | --- | --- |
| WAV | 44,1 / 48 / 96 kHz | 16- oder 24-Bit PCM mit TPDF-Dither oder 32-Bit Float |
| FLAC | 44,1 / 48 / 96 kHz | 16- oder 24-Bit PCM mit TPDF-Dither. Kompression im Dialog einstellbar. |
| MP3, wenn der LAME-Encoder verfügbar ist | 44,1 / 48 kHz | CBR 128/192/256/320 kbit/s oder VBR Q0–Q9. Nur Stereo. |

WAV und FLAC lassen sich in Mono oder Stereo exportieren. Bei Stems stehen je nach Auswahl unbearbeitete Spuren, Spurbearbeitung oder Spur- und Masterbearbeitung pro Stem zur Verfügung. Masterbearbeitung pro Stem kann bei nichtlinearen Effekten abweichen, wenn du Stems später wieder summierst. WAV unterstützt Song-Informationen im RIFF-INFO-Block. FLAC und MP3 unterstützen Song-Informationen und ein Cover. Wähle einen freien Zielnamen oder Ordner, um den Export zu starten.

## Cluster und Offline-Export

**Live** liefert PCM vom Worker für die Wiedergabe. Für den Cluster-Export stelle die betreffende Cluster-Spur auf **Rendern**, starte dort **Rendern** und warte auf einen aktuellen Render. Neuere Änderungen können den Render veralten lassen. Rendere ihn dann erneut. Wähle danach die Summen- oder Stem-Ausgabe auf dem Master. Ein Render des Worker-Busses ist der Eingang für den abschließenden Audioexport. Siehe [Cluster-Workflow](11-cluster.md).

[Zurück](09-audioaufnahme.md) · [Inhaltsverzeichnis](README.md) · [Weiter](11-cluster.md) · [English](../en/10-audio-export.md)
