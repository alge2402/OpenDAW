# OpenDAW 0.9.1 – nativen S61-Light-Guide eingestellt und entfernt

## Umfang

Der native S61-MK2-Light-Guide ist aus dem aktuellen Stand vollständig entfernt.
Es gibt keinen LED-Dienst, HID-Transport, Handshake, LED-Report, LED-Worker,
LED-Farbzustand, Diagnoseknopf oder Light-Guide-Dialog mehr. Der Start, der
GUI-Timer und der MIDI-/Audio-Pfad starten beziehungsweise beobachten keinen
LED-Dienst. Die bisherigen Produktionsklassen und ihre Quelldateien sind
entfernt, einschließlich der expliziten LED-Verlinkung mit `hid` und `setupapi`.
Unabhängige JUCE-/Windows-MIDI-Abhängigkeiten bleiben erhalten.

Es erfolgte **keine Rücksetzung auf einen älteren OpenDAW-Stand**. Grundlage ist
der vollständige aktuelle Style-Editor mit den letzten VSTi-Korrekturen.
Der Style-Editor-Menübefehl behält seine bisherige interne Kennung 354;
lediglich der frühere LED-Befehl 353 und das LED-Untermenü entfallen.
Drum-Steps, Bass-/Chord-/Pad-Piano-Roll, Abschnitte, Vorschau, MIDI-Import,
Speichern, Undo/Redo und Instrumentenzuordnung bleiben vorhanden.

Die musikalischen Kernquellen für MIDI, Audio, Instrumente, Plugins, Projekt-
modell und die fünf Styles werden gegen die Ausgangssicherung per SHA-256
verglichen. Das betrifft auch Keyboard-Performance, Projektpersistenz,
Arranger-Service und Style-Editor-Steuerung. Die VSTi-Fill-in-Korrektur bleibt
im unveränderten Instrumenten-/Arranger-Pfad erhalten.
Die abgeschlossene Bestandsprüfung bestätigt 122 unveränderte Kern- und
Schutzdateien einschließlich `Main.cpp`, Sampler-GUI-Tests und Plattform-
Paketierskripten. Alle 4012 geschützten bisherigen Release-Dateien sind
unverändert. Nachweis: `out/qa/lightguide-removal-current-audit.json`.

## MCP: 104 aktive Werkzeuge und vier stillgelegte Einträge

Alle 108 veröffentlichten Namen und Parameterschemata bleiben für vorhandene
Clients erhalten. **104 Werkzeuge bleiben aktiv**, einschließlich sämtlicher
15 Style-Editor-Ergänzungen und der bestehenden 89 DAW-/Performance-/Arranger-
Werkzeuge. Ausschließlich diese vier Einträge sind stillgelegt:

- `get_light_guide_status`
- `get_light_guide_colors`
- `set_light_guide_enabled`
- `set_light_guide_zone_colors`

Ihre Beschreibungen beginnen mit `NOT SUPPORTED:`. Gültige Aufrufe liefern
`ok: false`, `code: "not_supported"`, `status: "not_supported"` und
`supported: false`. Sie lesen oder schreiben keine LED-Einstellungen, öffnen
keine Geräte und erzeugen keine Hintergrundaktivität. Der eigenständige
MCP-Server antwortet damit auch ohne Verbindung zu einer DAW. Bei einer
verbundenen DAW ändern diese Aufrufe weder Revision noch Projekt und belegen
keinen Schreibzugriff. Bestehende Schema-/Nachrichtengrenzen bleiben gültig.

`get_application_info` nennt zusätzlich `active_tool_count: 104` und
`unsupported_tool_count: 4`; `tool_count` bleibt für die veröffentlichten
Kompatibilitätseinträge 108. Der neue Vergleich verwendet die vor dem Rückbau
aus dem bisherigen portablen Server erfassten **108 Parameterschemata** in
`tests/fixtures/mcp-pre-lightguide-removal-schemas.json`. Die ältere Referenz
mit 89 Schemata bleibt zusätzlich erhalten.

## Projekte, Presets und Benutzerdateien

Der Light Guide war nicht Bestandteil des Projekt- oder Performance-Preset-
Formats. Seine Aktivierung und Farben standen ausschließlich in der lokalen
Datei `s61-light-guide.txt`. Diese Datei wird nun vollständig ignoriert;
vorhandene Dateien werden weder gelöscht noch überschrieben. Es gibt keine
Formatänderung und keine Migration musikalischer Einstellungen.

Vor dem Neubau wurden mit der bisherigen Anwendung tatsächliche Projekt- und
Performance-Preset-Dateien erzeugt. Die neuen Tests lesen diese Dateien,
speichern sie erneut und vergleichen Performance-/Arranger-Zustand. Sie prüfen
außerdem die Weiterleitung von Note-On/Off, Pitch Bend, CC1 und Sustain an beide
wiederhergestellten Layer. Ein GUI-Test startet und beendet das echte
MainComponent mit einer vorhandenen, eingeschalteten alten LED-Konfiguration
und prüft deren unveränderten Inhalt sowie die erhaltenen Style-Editor-Menüs.

Beim Paketieren werden die bisherigen portablen Benutzer-/Laufzeitdateien
unverändert übernommen. Alte Projekte, Benutzerstyles und Presets werden nicht
gelöscht. Die früheren LED-Berichte bleiben als ausdrücklich eingestellte,
archivierte Untersuchungen erhalten.

## S61 als reguläres MIDI-Keyboard

Die Hardwareinventur auf windows-master findet `KOMPLETE KONTROL - 1` weiterhin als
musikalischen Eingang sowie die getrennten EXT-/DAW-Ports. Der direkte
WinMM-Test des musikalischen Eingangs ergibt für Öffnen, Starten, Stoppen,
Leeren des eigenen Eingangspuffers und Schließen jeweils Rückgabecode **0**.
Es wurde kein MIDI-Ausgang und kein HID-Handle geöffnet.

Nachweise: `out/qa/lightguide-removal-midi-inventory.log`,
`lightguide-removal-midi/windows-midi-inventory.json` und
`lightguide-removal-midi-open.json`. Physisches Tastendrücken wurde nicht
simuliert und wird nicht aus dem erfolgreichen Öffnen abgeleitet. Die
automatisierten MIDI-Router-/Aufnahme-/Performance-Tests prüfen die genannten
Nachrichten über den bestehenden musikalischen Codepfad.

Die Importtabelle der neuen Debug-Anwendung enthält keine `hid.dll`-,
`HidD_`- oder `HidP_`-Imports. Der zusätzliche Quell-/Buildgraph-Test prüft,
dass keine ehemalige LED-Implementierung mehr existiert oder kompiliert wird.
Native-Instruments-Treiber, Dienste und installierte Plugins bleiben unverändert.

## Tests und Untersuchung des GUI-Prüfumfelds

Ausgangsbasis: 766 Gruppen. 30 reine LED-Dienst-/Protokollgruppen sowie die
beiden LED-GUI-Gruppen entfallen. Die bisherige aktive LED-MCP-Gruppe wird
durch einen Test der stillgelegten Kompatibilitätseinträge ersetzt. Alle
**733 übrigen bisherigen Gruppennamen bleiben erhalten**. Vier Rückbau-
Prüfgruppen ergeben **737 verbleibende Gruppen**:

- `bridge.lightguide_retired` – inerte Antworten, keine musikalische Mutation
  und kein Erwerb des Schreibzugriffs.
- `lightguide_removed.source` – entfernte Quellen und tatsächlicher Buildgraph.
- `keyboard.legacy_led_settings` – alte Projekte/Presets und unveränderte
  MIDI-Weiterleitung bei vorhandener früherer LED-Einstellungsdatei.
- `style_gui.no_lightguide` – Start/Beenden, ignorierte alte Einstellungen,
  entfallene LED-Oberfläche und erhaltene vollständige Editorfunktionen.

Die erste gezielte Serie bestand **8/8** Gruppen. Ein zunächst gestarteter
Debug-Gesamtlauf wurde nach JUCE-Leak-Assertions in einzelnen GUI-Gruppen zur
Ursachenprüfung angehalten; er ist kein vollständiger Gesamtlauf. Die erfasste
Debugausgabe nennt UI-Automation-Provider, unter anderem
`AccessibilityNativeHandle`, `UIAValueProvider` und `UIAWindowProvider`.

Die eigene vorherige Automationssitzung wurde freigegeben. Ein versuchsweiser
zusätzlicher Windows-UIA-Abmeldeschritt wurde **nicht übernommen**: Die finale
`src/app/Main.cpp` ist bytegleich mit der Ausgangssicherung. Nach tatsächlichem
Neukompilieren bestanden sechs betroffene beziehungsweise erweiterte Gruppen
je drei unveränderte Wiederholungen in 60,33 s, einschließlich der bestehenden
Provider-Lifetime-Prüfungen. Es wurden weder Bedienhilfen deaktiviert noch
Leak-Assertions, Vordergrundprüfungen oder Zeitgrenzen abgeschwächt.

Entwicklungsnachweise liegen getrennt in
`lightguide-removal-debug-first-partial.log`,
`lightguide-removal-debug-output-before.json`,
`lightguide-removal-original-shutdown-forced-build.log` und
`lightguide-removal-original-shutdown-final-recheck.log` in `out/qa`.
Diese gezielten Wiederholungen ersetzen keinen vollständigen Gesamtlauf.

Ein zweiter Debug-Gesamtlauf wurde bei einer fehlgeschlagenen Vordergrund-
prüfung im Sampler-GUI-Test zur Untersuchung angehalten. Eine vorübergehende
Diagnose erfasste `Code - Insiders.exe` (PID 35244) als Vordergrundprozess
anstelle der QA-Anwendung. Der Nachweis steht in
`lightguide-removal-focus-diagnostic-final.log`. Die ursprünglichen Sampler-
Tests sind wiederhergestellt; weder eine versuchsweise Timer-Sperre noch
zusätzlicher Diagnosecode werden ausgeliefert. Für die vollständigen GUI-
Läufe muss der Desktop ohne fremde Eingaben beziehungsweise Automation sein.

<!-- LIGHTGUIDE_REMOVAL_FINAL_RESULTS -->
Debug- und Release-Build sind erfolgreich. Die 505 Gruppen ohne
Desktopinteraktion haben in Debug vollständig bestanden (343,14 s) und in
Release ebenfalls (170,05 s). Nachweise: `lightguide-removal-debug-headless.xml`,
`lightguide-removal-release-headless.xml` und die zugehörigen Logs in `out/qa`.
Die vollständigen Läufe mit jeweils
737 Gruppen sind bis zur Rückmeldung des Benutzers über einen freien Desktop
ausgesetzt. Damit liegt noch kein fehlerfreier vollständiger Gesamtlauf vor.
Der bisherige Standardrelease wird bis dahin nicht ersetzt.
Sechs zusätzliche Protokollprüfungen des paketierten MCP-Servers bestanden:
Legacy, Modern, Schemas einschließlich aller vier inerten LED-Aufrufe,
Errors, Limits und Lifecycle. Sie greifen nicht auf den Desktop zu.
<!-- /LIGHTGUIDE_REMOVAL_FINAL_RESULTS -->

## Sicherung und Windows-Release

Ausgangssicherung vor dem Rückbau:
`OpenDAW-0.9.1-before-lightguide-removal-20261109-071048` neben dem Projekt.
Sie enthält 548 Quell-/Test-/Dokumentdateien und die vollständige Kopie des
bisherigen portablen 0.9.1-Releases; alle kopierten Release-Dateien wurden gegen
das Original geprüft. Das zusätzliche Schutzmanifest erfasst **4012 Dateien**
aller bereits vorhandenen Windows-Releaseverzeichnisse, einschließlich 0.8.3.

Nach vollständiger erfolgreicher Validierung wird ausschließlich
`out/releases/OpenDAW-0.9.1-win-x64` aktualisiert. Der vorherige portable Stand
wird zusätzlich archiviert. Das vorab erstellte Paket bleibt bis dahin als
Kandidat gekennzeichnet; sein Prüfbericht steht in
`out/qa/lightguide-removal-candidate-verification.json`. Ein Rolloutbericht
`lightguide-removal-rollout.json` und die abschließende Paketverifikation
werden erst nach erfolgreicher Gesamtabnahme erstellt.

Vorbereiteter Kandidat:
`out/releases/OpenDAW-0.9.1-no-lightguide-candidate-20261109-082929`.
Geprüft sind 71 Paketdateien und 840 Quellmanifest-Einträge; alle vier
ausgelieferten Programm-/Encoderdateien stimmen bytegenau mit dem aktuellen
Release-Build überein. Die fünf Originalstyles sind unverändert. Sämtliche
46 zusätzlichen portablen Benutzer-/Laufzeitdateien des bisherigen
Standardreleases wurden unverändert übernommen, einschließlich ignorierter
alter LED-Einstellungen. Die Importtabelle der paketierten Anwendung enthält
keine HID-Imports. Der Kandidat ist noch kein abschließend validierter Release.

Nur die Windows-x64-Presets `x64-debug-0.9.1` und `x64-release-0.9.1` werden
gebaut. Keine Linux-/macOS-Plattformdateien oder -Pakete und keine
Native-Instruments-Treiber oder Plugin-Installationen werden verändert.
