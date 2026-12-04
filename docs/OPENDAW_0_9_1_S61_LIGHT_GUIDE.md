# OpenDAW 0.9.1 – S61 MK2 Light Guide (Windows x64, Phase 2B)

> **Archivierte Untersuchung – Funktion eingestellt.** Der native S61-MK2-Light-Guide wurde aus dem aktuellen OpenDAW-0.9.1-Stand vollständig entfernt. Die nachstehenden Angaben beschreiben ausschließlich frühere Stände. Aktueller Umfang und Nachweise: [Light-Guide-Rückbau](OPENDAW_0_9_1_LIGHT_GUIDE_REMOVAL.md).

Aktuelle Untersuchung des nicht funktionierenden Geräts, neue Diagnosefunktion,
bytegenauer Python-Vergleich und tatsächliche Hardwareergebnisse:
[S61-HID-Korrektur und Hardwareprüfung](OPENDAW_0_9_1_S61_HID_FIX.md).
Der frühere Null-Geräte-Befund am Ende dieser Datei ist historisch; bei der
Nachprüfung wurde Interface 2 mit 204 Output-Bytes gefunden. Ein laufender
Python-Live-Listener führte beim nativen Öffnen zu Windows-Fehler 32.

Der Light Guide ist ein optionaler nativer C++-Dienst. Einschalten unter
**Modus → Keyboard → S61 MK2 → Light Guide**. Ohne ausdrückliche lokale
Aktivierung wird kein schreibender HID-Handle geöffnet. Die bisherige
Keyboard-MIDI-Eingabe bleibt der einzige musikalische Eingang.

## Implementierung und Protokoll

`S61HidTransport` verwendet Windows SetupDi/HID zur Erkennung und Win32
Overlapped-I/O zum Schreiben. Er akzeptiert ausschließlich VID `0x17cc`,
PID `0x1620`, Interface `mi_02` und eine HID-Output-Reportlänge von 204 Bytes.
Die Aufzählung öffnet lediglich Metadatenzugriff mit Zugriffsmaske 0 und
geteiltem Lese-/Schreibzugriff. Der aktivierte Dienst öffnet anschließend
einen schreibenden Handle mit `FILE_SHARE_READ`, sodass andere schreibende
Besitzer nicht verdrängt werden.

Protokollgrundlage ist der bereits lokal praktisch geprüfte
`S61-LightKontrol-Live.py` und der zugehörige LED-Bericht. Die neue native
Implementierung muss zusätzlich an echter Hardware abgenommen werden.

| Bericht | Bytes |
| --- | --- |
| Initialisierung | `A0 00 00`, bis 204 Bytes mit Nullen aufgefüllt |
| LED-Zustand | `81`, 61 Farbbytes, 142 Nullbytes |
| Tastenindex | MIDI 36 bis 96 einschließlich → Index 0 bis 60 |
| Reset | LED-Zustand mit 61 Nullbytes |

Die USB-Kommunikation läuft ausschließlich im eigenen Worker. Änderungen werden
zu einem vollständigen letzten Zustand zusammengeführt, höchstens etwa 30
LED-Zustände pro Sekunde (34-ms-Zyklus); unveränderte Frames werden nicht erneut
geschickt. Initialisierung und abschließendes Zurücksetzen sind zusätzliche
Lebenszyklusberichte. Enumerierung/Öffnen wird im Fehlerfall auf zwei Sekunden
begrenzt. Schreiboperationen werden nach 200 ms abgebrochen; die Windows-I/O-
Stornierung wird vor Freigabe des Puffers abgeschlossen. Ein fehlerhafter Treiber
kann diese Stornierungsbestätigung verzögern; der Audiothread ist nicht beteiligt.

`LightGuideService::observe` verwendet feste atomare Tasten-/Pedalzustände,
keine Dateizugriffe, HID-Aufrufe, Speicherallokationen oder Mutex-Sperren.
Der bestehende MIDI-Router ruft diese Beobachtung nach akzeptierter Eingabe auf.
Es gibt keinen zweiten MIDI-Manager und keine Rückkopplung ins Instrumentenrouting.

## Farben und Zonen

**Alle Tasten grün testen** im Light-Guide-Dialog ist ein einmaliger lokaler
Hardwaretest, auch ohne dauerhafte Aktivierung oder Keyboard-Modus. Das
Testergebnis und die HID-Diagnose bleiben im Dialog lesbar. Erfolgreiche
Schreibaufrufe ersetzen nicht die Bestätigung der sichtbaren Beleuchtung.
Bei eingeschalteter Live-Steuerung erscheinen nach drei Sekunden wieder die
aktuellen Zonenfarben. Vor dem Test konkurrierende Python-LED-Listener selbst
schließen; es werden keine fremden Prozesse beendet.

Palette: 0 aus; Grundfarben in Vierergruppen, die unteren zwei Bits geben die
Helligkeitsstufe an. Die GUI bietet alle Codes 0 bis 63, mit benannten Grundfarben
0, 4, 8, 16, 24, 28, 36, 44, 48, 52, 60 und Helligkeitsstufen;
die geprüften Prototypwerte sind insbesondere Grün `0x18`, hell `0x1b`.
Blau für die Akkordzone ist standardmäßig `0x2c`, hell `0x2f`.
Die übrigen Farbnamen/Monitorfarben sind Näherungen, keine farbmetrische Zusage.
MCP und validierte Einstellungen akzeptieren ausschließlich Codes 0 bis 63.

Die tatsächliche inklusive Akkordzone hat Vorrang, danach die erste aktive
Keyboard-Layerzone, dann die Hintergrundfarbe. Bis zu vier bestehende Layer
werden dargestellt. Kanalfilter gelten für Noten-Highlights; die statische
Zonenfarbe zeigt den konfigurierten Bereich. Überlappende Layer erhalten eine
deterministische erste Farbe, keine unbestimmte Mischung.

Note-On mit Velocity 0 gilt als Note-Off. Wahlweise bleibt das Highlight bis
Sustain-Off bestehen. Mehrere Quellen/Kanäle werden getrennt verfolgt.
Panic, Eingangsverlust und Projektwechsel geben gehaltene Highlights frei.
Split-/Preset-/Modusänderungen aktualisieren den Szenenzustand unabhängig davon,
ob der Style-Editor geöffnet ist. „LEDs zurücksetzen“ sendet einen schwarzen
Frame; die weiterhin aktive Zonenkonfiguration erscheint im nächsten Zyklus.
Zum dauerhaften Ausschalten den Light Guide deaktivieren.

Die Software-Vorschau aktualisiert Zonen und Highlights auch bei deaktiviertem,
fehlendem oder belegtem HID-Gerät. Dafür werden keine HID-Berichte gesendet.
Ein Note-Off ohne vorausgehendes Note-On erzeugt auch mit Sustain kein Highlight.

## Koexistenz

Komplete Kontrol/Maschine als aktive Controller-Plugins in OpenDAW pausieren
den HID-Dienst. Beim Öffnen und regelmäßig während der Verbindung werden
entsprechende eigenständige Windows-Anwendungen geprüft. Beginnt eine solche
Anwendung während der Verbindung, schließt OpenDAW den eigenen Handle ohne
schwarzen Abschlussbericht. Nach Ende des Konflikts ist ein erneuter Versuch
möglich. Belegte oder nicht schreibbare Interfaces erscheinen als Status,
MIDI und Audiowiedergabe bleiben verwendbar.

NIHardwareService, NIHostIntegrationAgent und NIHardwareAccessibilityHelper
werden weder beendet noch verändert. Ihre bloße Anwesenheit beweist keine
Belegung. Beliebige andere Besitzer werden über den fehlgeschlagenen
schreibenden Open-Versuch respektiert. Es erfolgt kein gewaltsames Übernehmen,
keine Treiberinstallation und keine Änderung installierter NI-Produkte.

Die lokale Einstellung liegt im Laufzeitverzeichnis als `s61-light-guide.txt`.
Nur eine vorher lokal gesetzte Aktivierung kann später per MCP ein-/ausgeschaltet
werden. Ein Remote-Aufruf kann die anfängliche Hardwarefreigabe nicht erteilen.

## Lizenzlage und Quellen

Eigene Win32-Implementierung, keine zusätzliche verteilte HID-Bibliothek und
kein übernommener Python-Quelltext. Beim untersuchten
[LightKontrol-Repository](https://github.com/madebycm/LightKontrol) wurde keine
Lizenzdatei gefunden; deshalb wird dessen Quelltext nicht übernommen oder
mitverteilt. Protokollfakten werden unabhängig implementiert.
[SynthesiaKontrol](https://github.com/ojacques/SynthesiaKontrol/blob/master/SynthesiaKontrol.py)
enthält einen MIT-Lizenzkopf und bestätigt wesentliche Protokollparameter.
[hidapi](https://github.com/libusb/hidapi/blob/master/LICENSE.txt) wäre eine
spätere portable Alternative mit eigener Lizenzwahl; es wird hier nicht gelinkt.
Windows-API-Grundlagen: [HID-DDI](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/_hid/)
und [Datei-/Gerätehandles](https://learn.microsoft.com/en-us/windows/desktop/FileIO/creating-and-opening-files).
Das verwendete LED-Protokoll ist kein zugesicherter offizieller NI-API-Vertrag.

## Nachweise und offene praktische Abnahme

Zwischenstand: die erste Worker-/Protokoll-/RT-Serie bestand 20/20 Gruppen.
Später ergänzt: strikte VID/PID/Interface-/Längenprüfung und das Freigeben bei
nachträglich startendem externem NI-Besitzer. Endgültige Gesamtergebnisse stehen
im gemeinsamen Validierungsbericht `OPENDAW_0_9_1_PHASE2BC_VALIDATION.md`.
Vorherige VSTi-Korrektur und der historische Stand ohne sauberen Gesamtlauf
bleiben im [VSTi-Bericht](OPENDAW_0_9_1_ARRANGER_VSTI_FIX.md) dokumentiert.

Die native read-only Inventur auf windows-master fand zum ersten Prüfzeitpunkt **0
passende HID-Interfaces**. Der früher bestätigte Python-Hör-/Sichttest ist keine
Abnahme dieser nativen Implementierung. Native LED-Zonen, Splitwechsel,
gleichzeitige Tasten, Sustain und sichtbares Wiederherstellen der Grundfarbe
bleiben bis zur echten Geräteprüfung ausdrücklich **OFFEN**.

Prüffolge: vorhandenen Python-LED-Prototyp selbst schließen, S61 anschließen,
Gerät aktualisieren, lokal aktivieren, links Blau/rechts Grün wählen, Split
ändern, einzelne/mehrere Tasten drücken und loslassen, Sustain testen, danach
deaktivieren. Kein fremder Prozess wird dafür automatisch beendet.
