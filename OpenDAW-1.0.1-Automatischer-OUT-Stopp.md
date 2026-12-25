# OpenDAW 1.0.1 – Automatischer OUT-Stopp

## Ursache und Korrektur

QA project A speichert `SONG_REGION 0 0 0`. Der Transport zeigt in diesem Fall das Inhaltsende bei Takt 97 als OUT an. Der Rendergraph übernahm diese Position. Seine Freigabe für den Auto-Stopp richtete sich allein nach der explizit gespeicherten Region. Der Debug-Build vom 12.12.2026 um 19:44:21 lief dadurch über OUT hinaus. Der neue Regressionstest schlug mit dieser ursprünglichen Prüfung fehl.

Der Rendergraph prüft jetzt die wirksame IN/OUT-Region. Beim Erreichen von OUT setzt der vorhandene zentrale Transportstopp den Positionszeiger auf den Marker, beendet aktive MIDI-Noten und stoppt die Audioausgabe. Bei aktivem Loop springt der Transport weiterhin zu IN zurück. Die MCP-Toolbeschreibung erklärt jetzt auch den OUT-Punkt am Inhaltsende.

## Abnahme

| Prüfung | Ergebnis |
| --- | --- |
| QA project A ab Takt 1 über die GUI | 128 BPM, 96 Takte, Loop aus und Auto-Stopp an. Automatischer Stopp nach genau 180,000 s Songzeit bei `97:1:0` (Tick 368640). |
| Transport und Audio am OUT-Punkt | Der Zeiger blieb bei `97:1:0`. MCP meldete `out_marker`, ausgeführten Stopp, 0 aktive Noten und Master-Peak 0. |
| OUT innerhalb eines laufenden MIDI-Clips | Der Test prüft Note-off und Ende der Audioquelle am selben Sample. Über MCP ausgelöstes Play erreicht den gesetzten OUT-Tick, räumt die gehaltene Note ab und liefert auf beiden PCM-Kanälen Stille. |
| Loop und Auto-Stopp-Einstellung | Loop-Wiederholung, Wiedergabe über OUT bei Auto-Stopp aus und ein leerer Song sind abgedeckt. Beide Schalterwerte wurden über die GUI gespeichert und nach jeweils einem Prozessneustart korrekt wiederhergestellt. |
| Zentraler Transportstopp und MCP | Vier PCM-Prüfungen mit nativem und isoliertem VST3-Host, jeweils mit und ohne Arpeggiator. Der letzte von null verschiedene Samplewert lag bei 5 ms. Die MCP-Anzeige war grün und der HTTP-Ping vor und nach der Wiedergabe erfolgreich. |

Die Wiedergabe lief am Windows-Audiogerät mit 48 kHz und 480 Frames pro Callback. Der finale Lauf meldete keine Audio-Callback-Überschreitung. Das isolierte Testprofil meldete eine fehlende Standard-SoundFont. Alle neun im Song referenzierten SoundFont-Dateien waren vorhanden, und während der Wiedergabe wurde ein Masterpegel gemessen. Die Abnahme erfolgte mit einer Projektkopie. Der SHA-256-Wert des Originals stimmte vor und nach dem Test überein.

## Build und Nachweise

- [OpenDAW.exe](out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe), Windows x64 Debug, Produkt- und Dateiversion 1.0.1, erstellt am 12.12.2026 um 20:22:44 Uhr
- SHA-256 der EXE `CDB3554832347E1A151386532ADC8CDAA7C36F95D2D01D7F5269F9D3C575DE2A`
- [Build-Protokoll](out/qa/out-stop-20261212/build-final.log) · [41 von 41 Regressionstests bestanden](out/qa/out-stop-20261212/final-tests.log) · [Reproduktion vor dem Fix](out/qa/out-stop-20261212/baseline-test.log)
- [QA project A-Ergebnis](out/qa/out-stop-20261212/live/result.json) · [MCP-Transportverlauf](out/qa/out-stop-20261212/live/transport.ndjson)
