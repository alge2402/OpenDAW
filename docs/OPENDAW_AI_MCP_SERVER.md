# OpenDAW 0.8.3 – AI Bridge und lokaler MCP-Server

Stand: 8. November 2026. Phase 1 implementiert Windows x64. Der Command-Kern,
die JSON-Nachrichten und das Cluster-Datenmodell sind plattformneutral; der
vorliegende lokale IPC-Backend ist ausdrücklich Windows-Named-Pipes. Linux und
macOS werden in diesem Auftrag nicht gebaut oder veröffentlicht.

## Architektur und vorhandene DAW-Funktionen

```text
MCP-Client (OpenCode, Claude Desktop, eigener Agent)
  stdin/stdout JSON-RPC / UTF-8
OpenDAW-MCP-Server.exe                         separater Prozess
  begrenzte lokale IPC-Frames / Benutzer-ACL
OpenDAW Bridge::post -> Queue -> Bridge::pump  JUCE Message-Thread
  bestehende typisierte control::Command-Variant / CommandService
Projektmodell / UndoHistory -> vorhandener Graph-Worker -> AudioEngine
```

Die Bridge entwickelt keine zweite Engine. Die Bestandsaufnahme ergab:

| Bereich | Wiederverwendete Schnittstellen |
|---|---|
| Projekt/Persistenz | `snapshot`, `prepareProjectSave`, `finishProjectSave`, `installLoadedProject`, bestehender begrenzter ProjectFile-Parser |
| Transport/Zeit | `Play`, `Stop`, `Seek`, `SetTempo`, gemappte musikalische Position, Tempo/Meter und Timecode |
| Arranger/MIDI | `AddTrack`, `RenameTrack`, `AddMidiClip`, `CreateNotes`, `UpdateNotes`, `DeleteNotes`, vollständiger SMF-Import |
| Audio | begrenzte Audioclip-Metadaten; vorhandene Recorder-/Streaming-Engine bleibt zuständig |
| Mixer/Automation | bestehende Track-Mixer-Kommandos; Automation wird nicht durch eine zweite Steuerungslogik ersetzt |
| SoundFonts | vorhandene asynchrone Standardbank, geteilte Samples, vorbereitete Kataloge, konkrete Projektverweise |
| Sampler | bestehende Sampler-Zuweisung wird als Instrumentart gemeldet; neue externe Preset-Lade-/Edittools sind in Phase 1 nicht exponiert |
| VST3 | bestehende Slot-/Laufzeitstatus-Abfragen; kein Tool zum Laden beliebiger Plugin-Binärdateien oder zum Scannen/Installieren von Plugins |
| Marker/History | `AddMarker`, `UpdateMarker`, `DeleteMarker`, `Seek`, `Undo`, `Redo` |

Die zwei zusätzlichen internen Kommandos `ImportPreparedMidi` und
`AssignDefaultSoundFont` schließen kleine vorhandene Lücken: Ein Worker darf das
SMF parsen, während dieselbe Importtransaktion auf dem Owner-Thread übernommen
wird; eine bereits vorbereitete Standardbank lässt sich ohne Dateidekodierung
auf dem Message-Thread atomar als konkreter Projektverweis zuweisen.

## Start und Freigaben

1. Die reguläre `OpenDAW.exe` starten.
2. **Optionen → KI / MCP und Cluster-Vorbereitung** öffnen.
3. Der Benutzer aktiviert die Bridge für lokales Lesen. Bearbeitung,
   destruktive Aktionen und externe Dateizugriffe haben getrennte Freigaben.
4. Für Projekt-/MIDI-Dateikommandos einen lokalen Ordner ausdrücklich auswählen.
5. Der KI-Client startet `OpenDAW-MCP-Server.exe` ohne Argumente als stdio-Prozess.

Nach jedem App-Neustart ist die Bridge deaktiviert. Die Freigaben gelten für
die laufende DAW-Sitzung. Änderungen der Freigaben, Widerruf des Controllers
und Deaktivieren erzeugen eine neue Bridge-Epoche und entwerten alte
Bearbeitungsabsichten. Eine externe KI kann keine Freigabe setzen. Es gibt
kein Tool für `approve`, Richtlinienänderung, Dateifreigabe oder Shell-Ausführung.
Zusätzliche Argumente wie `approved: true` werden abgewiesen.

| Klasse | Bedeutung / Durchsetzung |
|---|---|
| Read | begrenzte Abfragen; keine Projektänderung; Bridge muss aktiviert sein |
| Edit | explizite Bearbeitungsfreigabe; Request-ID, Epoche und erwartete Revision erforderlich |
| Destructive | zusätzliche Freigabe für Noten-/Markerlöschung und Projektverwerfen; bestehende Dateiziele ebenfalls geschützt |
| External | zusätzliche Dateifreigabe und ausgewählter lokaler Ziel-/Quellordner |

`new_project` ist als destruktive Projektgrenze klassifiziert. `open_project`
verlangt bei ungespeicherten Änderungen zusätzlich die Verwerfungsfreigabe.
Speichern auf ein vorhandenes Ziel erfordert die Überschreibfreigabe. Der Worker
schreibt erst eine eigene Staging-Datei; deren Übernahme ohne diese Freigabe
verwendet einen atomaren **No-replace**-Move. Ein zwischenzeitlich neu angelegtes
Ziel wird somit ebenfalls nicht überschrieben. Pfade außerhalb des kanonisch
freigegebenen Ordners, UNC-Pfade und Windows-Alternate-Data-Streams werden
abgewiesen. Die Prüfung betrifft die angeforderten Projekt-/MIDI-Dateien.

Ein geöffnetes Projekt kann seine darin gespeicherten Audio-, SoundFont- und
Plugin-Ressourcen über die bestehende DAW-Engine laden. Die externe Freigabe
für Projektöffnung umfasst diese bestehende Projektladefunktion. Sie ist keine
Sandbox für böswillige Programme desselben Windows-Benutzers. Ein solcher
Prozess hat bereits dessen Dateirechte; Richtlinien und Ordnergrenzen sind die
Schutzgrenze für externe Command-Requests, kein Ersatz für eine OS-Sandbox.

Die KI-/MCP-Ansicht zeigt den tatsächlichen Pipe-Listener, Toolklassen, begrenzte
letzte Kommandos/Fehler sowie zuletzt aktive Controller-IDs mit Alter. Sie
behauptet keine permanente Live-Verbindung zu einem bereits beendeten
MCP-Prozess. Der Client startet und beendet diesen Prozess selbst.

## Command API 1

Interne Request-Hülle:

```json
{
  "apiVersion": 1,
  "clientId": "server-generated-controller-uuid",
  "requestId": "unique-edit-uuid",
  "command": "create_midi_track",
  "arguments": {
    "name": "Piano",
    "request_id": "unique-edit-uuid",
    "expected_revision": "0",
    "bridge_epoch": "value-from-get_application_info"
  }
}
```

Die MCP-Komponente erzeugt ihre Controller-ID intern; ein Toolargument darf
diese Identität nicht überschreiben. IDs, Revisionen und Bytezähler sind
kanonische dezimale Strings für den ganzen unsigned-64-Bit-Bereich. Timeline-
Ticks sind in Phase 1 begrenzte Ganzzahlen bis 3.840.000.000, intern 960 PPQ.
Musikalische Positionen verwenden Takt und Beat ab 1, Tick innerhalb des Beats
ab 0. Tracklautstärke ist linear 0–2, Pan −1 bis +1, MIDI-Programme sind 0–127.

Ergebnisse enthalten `ok`, bei Fehlern `code` und `message`, außerdem
`api_version`, `request_id`, `revision` und `bridge_epoch`. Erfolgsdaten stehen
in `data`. Fehler der bestehenden CommandService enthalten zusätzlich ihren
numerischen `control_code`; Dateisystem-/Plugin-Diagnosepfade werden nicht
ungefiltert ausgegeben. Wichtige Bridge-Codes sind `permission_denied`,
`stale_revision`, `stale_epoch`, `writer_conflict`, `request_id_conflict`,
`request_expired`, `queue_full`, `path_denied`, `overwrite_denied`, `busy`,
`cancelled`, `not_found`, `bridge_disabled`, `daw_unavailable` und
`outcome_unknown`.

### Funktionierende Tools

| Gruppe | Tools |
|---|---|
| Projekt | `get_application_info`, `get_project_info`, `get_project_modified_state`, `new_project`, `open_project`, `save_project`, `save_project_as` |
| Transport/Zeit | `get_transport`, `play`, `stop`, `set_song_position`, `set_tempo`, `get_tempo_map`, `get_time_signature_map` |
| Tracks/Mixer | `list_tracks`, `get_track`, `create_midi_track`, `create_audio_track`, `rename_track`, `set_track_mute`, `set_track_solo`, `set_track_volume`, `set_track_pan` |
| MIDI/Clips | `import_midi_song`, `list_midi_clips`, `list_audio_clips`, `get_midi_clip_notes`, `create_midi_clip`, `add_midi_note`, `remove_midi_note`, `set_midi_note_velocity` |
| Instrumente | `get_default_soundfont_status`, `list_soundfont_presets`, `assign_soundfont_instrument`, `get_track_instrument` |
| Marker | `list_markers`, `add_marker`, `rename_marker`, `move_marker`, `delete_marker`, `jump_to_marker` |
| History/Jobs | `undo`, `redo`, `get_operation`, `cancel_operation` |

`tools/list` liefert die maßgeblichen JSON-Schemas mit Pflichtfeldern,
Wertebereichen und `additionalProperties: false`. Für paginierte Abfragen gelten
`offset`, `limit` von 1–64 und optional `revision`. Track-/Clip-/Noten-/Marker-
Abfragen geben nur eine begrenzte Seite zurück. Projektübersichten liefern
Zähler und Zusammenfassungen, keine unbegrenzte Kopie aller Noten oder Blobs.
Private Quelldateipfade, Pluginzustandsblobs und rohe Diagnoseberichte sind
nicht Teil dieser Zustandsantworten.

SoundFont-ID `"0"` bezeichnet bei Presetabfrage und Zuweisung die vorbereitete
Benutzer-Standardbank. Andere IDs müssen vorbereitete Projektbanken bezeichnen.
Es wird keine beliebige externe SoundFont-Datei synchron geladen. Eine vorhandene
Plugin-Instrumentzuweisung verlangt für ihren Ersatz die destruktive Freigabe.

## Transaktionen, Konflikte und Idempotenz

Ein existierendes CommandService-Kommando bleibt ein atomarer Undo-Schritt.
Der volle MIDI-Import einschließlich GM-Zuweisung und die explizite
Standardbank-Zuweisung sind jeweils eine Transaktion. Es gibt keine neue
allgemeine Batch-API, die teilweise angewandte Kommandos als atomar ausgibt.
Projektgrenzen und Dateischreibvorgänge sind keine rückgängig machbaren Edits;
die bestehende History gilt jeweils innerhalb des aktuellen Projekts.

Pro Epoche erhält der erste freigegebene schreibende Controller die Schreib-Lease.
Andere Controller dürfen lesen und erhalten bei Änderungen `writer_conflict`.
Jede Änderung verlangt die erwartete Projekt-Revision. Eine zwischenzeitliche
GUI- oder Clientänderung führt zu `stale_revision` und überschreibt keinen
neueren Zustand. Lesende Seiten können ebenfalls eine Revision festhalten.

Die letzten 128 ausgeführten Schreibantworten werden mit Request-Fingerprint
aufbewahrt. Dieselbe Request-ID mit identischem Inhalt gibt das Ergebnis erneut
zurück; ein anderer Inhalt erzeugt einen Konflikt. Bis zu 1.024 verbrauchte IDs
bleiben als Tombstones erhalten, auch nach Entfernung der Antwort. Es gibt
keine stillschweigende erneute Ausführung nach Cache-Eviction. Ist die Tabelle
voll, wird eine neue Benutzerfreigabe/Epoche benötigt. Alte Epochen werden
vor einem Replay verworfen. Rechteabhängige Zurückweisungen dürfen nach einer
neuen Freigabe nur mit einer frisch gelesenen Epoche erneut angefragt werden.

## Jobs, Threads und Shutdown

Dateikommandos geben sofort `operation_id` mit `status: pending` zurück.
`get_operation` liefert `running` oder `completed` mit dem tatsächlichen Ergebnis.
Ein Dateijob läuft zur selben Zeit; die begrenzte Tabelle hält bis zu 64 Jobs.
Fertige Ergebnisse können danach verfallen. Ein anderer Controller darf einen
fremden Job weder abfragen noch abbrechen.

SMF-/Projektparser und Dateischreiben laufen auf einem Worker mit eigener
Lebensdauer und unveränderlichen Snapshots. Die Übernahme erfolgt frühestens
im nächsten Message-Thread-Pump. Wartende Abbrüche werden vor der Übernahme
berücksichtigt; ein vorbereiteter Load darf keine zwischenzeitlichen Edits
verwerfen. Bereits begonnene Dateischreiboperationen lassen sich nicht
zuverlässig zurückrollen und melden auf Abbruch `not_cancellable`. Nach
Rechtewiderruf/Shutdown werden keine vorbereiteten Loads übernommen; eine
bereits autorisierte Dateischreiboperation kann noch ihren Snapshot fertigstellen.

Die Control-Queue hat 64 Plätze; der Message-Thread verarbeitet höchstens vier
Requests pro Timer-Pump, mit einer zusätzlichen absoluten Obergrenze von acht.
Die Dispatch-Frist beträgt höchstens drei Sekunden. IPC-Worker warten begrenzt
auf Ergebnisse. Ein Timeout vor Dispatch verhindert die Änderung; nach bereits
erfolgtem Dispatch wird bei unklarem Ausgang `outcome_unknown` gemeldet.
Der MCP-Server wiederholt schreibende Aufrufe nicht automatisch.

Der Audio-Callback enthält keinen Bridge-Aufruf, kein JSON, keine Netzwerk-/
Dateioperation und keinen Bridge-Mutex. Die bestehende Rendergraphvorbereitung
bleibt auf ihren Workern. GUI-Aktualisierungen und CommandService-Zugriffe
erfolgen ausschließlich auf dem Message-Thread. Beim Shutdown werden neue
Requests gesperrt, wartende Tickets abgeschlossen und die IPC-Worker beendet,
bevor die CommandService zerstört wird. Ein Absturz des MCP-Prozesses beendet
die DAW nicht.

## MCP-Protokoll und Ressourcen

Der selbst enthaltene C++-Adapter verwendet ausschließlich die bereits vorhandene
JUCE-JSON-/Core-Abhängigkeit. Kein neues MCP-SDK und keine zusätzliche
Produkt-Runtime müssen installiert werden. Python 3 und seine Standardbibliothek
werden nur für die Protokolltests benötigt. Bestehende JUCE-Lizenzbedingungen
gelten auch für das zusätzliche Programm; die Lizenzdateien werden mitgeliefert.

Geprüfte Primärquellen:

- [MCP 2026-07-28: Basisprotokoll](https://modelcontextprotocol.io/specification/2026-07-28/basic/index)
- [Versionsmodell](https://github.com/modelcontextprotocol/modelcontextprotocol/blob/main/docs/specification/2026-07-28/basic/versioning.mdx)
- [Discovery](https://modelcontextprotocol.io/specification/2026-07-28/server/discover)
- [Tools](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)
- [Cancellation](https://modelcontextprotocol.io/specification/2026-07-28/basic/patterns/cancellation)
- [Legacy-Lifecycle 2025-11-25](https://modelcontextprotocol.io/specification/2025-11-25/basic/lifecycle)

2026-07-28 verwendet per Request `_meta` für Protokollversion, Clientinfo und
Clientfähigkeiten, **keinen Initialize-Handshake**. Der Server unterstützt
`server/discover`, moderne Complete-Ergebnisse, die erforderlichen Cachefelder
bei Listen/Ressourcen und `-32022` bei nicht unterstützten Versionen. Ältere
Clients verwenden `initialize` und `notifications/initialized` mit
2025-11-25, 2025-06-18 oder 2024-11-05. Versionen werden nicht nur blind gespiegelt.
Unbekannte Methoden/ungültige Parameter erzeugen JSON-RPC-Fehler. Die Bridge
benötigt keine MCP-Elicitation als vermeintlichen Freigabekanal; Rechte kommen
ausschließlich aus der DAW-Oberfläche.

Stdio besteht aus einer UTF-8-JSON-Nachricht je Zeile. Nachrichten sind auf
65.536 Bytes und 32 Verschachtelungsebenen beschränkt; die stdio-Queue hat
32 Plätze. Logs gehören ausschließlich nach stderr. EOF beendet den Server.
Cancellation kann wartende Requests verwerfen; bereits dispatchte atomare
Edits werden nicht rückwirkend abgebrochen. Dateijobs besitzen zusätzlich ihre
explizite Job-Abbruchfunktion. Es werden keine Streaming-HTTP-, MCP-Tasks-,
Sampling-, Prompts- oder Benachrichtigungs-Abonnements beworben. Ein späterer
HTTP-Adapter benötigt eigene Authentifizierung und Autorisierung und kann den
Command-Katalog/Dispatcher wiederverwenden. In Phase 1 lauscht kein TCP-Port.

Lesende Ressourcen: `opendaw://project`, `opendaw://tracks`, `opendaw://markers`,
`opendaw://tempo`, `opendaw://soundfont`, `opendaw://api`. Listen sind auf die
erste begrenzte Seite beschränkt; weitere Seiten werden über die Tools gelesen.

## IPC-Sicherheit und Wiederverbindung

Pipe: `\\.\pipe\OpenDAW.AI.v1.<aktueller Benutzer-SID>`. Die geschützte DACL
enthält genau eine Allow-ACE für diesen SID. `PIPE_REJECT_REMOTE_CLIENTS` weist
Remote-Pipe-Zugriffe zurück. Vier begrenzte Worker bedienen lokale Verbindungen.
`FILE_FLAG_FIRST_PIPE_INSTANCE` verhindert, dass eine zweite DAW unbemerkt
denselben Endpoint übernimmt. Eine zweite Instanz meldet den nicht verfügbaren
Listener, statt Befehle an die falsche Engine umzuleiten.

Jeder Frame enthält eine Little-endian-32-Bit-Länge und höchstens 65.536 Bytes
JSON. Eine begrenzte Empfangsbestätigung verhindert Datenverlust durch vorzeitiges
`DisconnectNamedPipe`, ohne einen unbegrenzt blockierenden Flush einzuführen.
Connect/Read/Write haben Zeitlimits und werden bei Shutdown abgebrochen. Der
MCP-Prozess verbindet sich bei jedem Aufruf neu; nach erneutem DAW-Start muss er
eine neue Epoche/Revision lesen. Ein Verbindungsfehler löst keinen Schreib-Retry aus.

## OpenCode und weitere Clients

Die [aktuelle OpenCode-Dokumentation](https://opencode.ai/docs/mcp-servers/)
verwendet `mcp.servers`, `type: local`, eine `command`-Liste und optional
`codemode: false`; `disabled` ist das aktuelle Abschaltfeld. Das mitgelieferte
`examples/mcp/opencode.json` folgt diesem Format. OpenCode 1.19.5 auf windows-master
akzeptiert es und normalisiert es in seiner aufgelösten Konfiguration zum
Legacy-Layout. `opencode-v1.json` zeigt dieses native ältere Layout mit
`mcp.<Name>` und `enabled: true`. Es werden keine Benutzerkonfigurationen
außerhalb des Projekts automatisch geändert.

Für windows-master ist der ausführbare Pfad in den Beispielen der tatsächliche reguläre
Release-Pfad. Auf anderen Rechnern muss nur dieser Pfad angepasst werden.
Eine Projektkonfiguration kann auf die ausgewählte Beispieldatei verweisen;
zum Prüfen dienen `opencode mcp list` und `opencode debug config`. Ein
produktiver KI-Provider bleibt eine Einstellung des Clients, nicht der DAW.

Reproduzierbare Benutzeranfrage:

> Erstelle in OpenDAW drei MIDI-Spuren mit den Namen Piano, Bass und Drums.
> Setze das Tempo auf 120 BPM und füge bei Takt 17 einen Marker namens Refrain ein.

Der Agent liest zuerst `get_application_info` und `get_project_info`, verwendet
für jeden Edit eine neue Request-ID, die gelesene Epoche und die jeweils aktuelle
Revision, ruft dreimal `create_midi_track`, einmal `set_tempo` und einmal
`add_marker` mit `bar: 17` auf und liest danach Tracks/Marker erneut. Takt 17
liegt bei unverändertem 4/4-Takt auf Tick 61.440. Undo/Redo arbeitet auf den
tatsächlich ausgeführten DAW-Edits. Speichern und Öffnen erfolgen asynchron über
Job-Handles und dürfen erst nach erfolgreichem Job-Ergebnis als erledigt gelten.

Claude Desktop verwendet gemäß
[offizieller Verbindungsanleitung](https://modelcontextprotocol.io/docs/develop/connect-local-servers)
`mcpServers`, einen absoluten `command`-Pfad und `args`; ein Beispiel liegt in
`examples/mcp/claude-desktop.json`. Dieses Format ist dokumentiert, ein tatsächlicher
Claude-Desktop-Test wird nicht ohne Nachweis behauptet. Andere Desktop-Clients
oder eigene Agenten starten denselben stdio-Prozess und verwenden denselben
Katalog, unabhängig von einem bestimmten Modellanbieter. Ein Protokoll-Testclient
liegt unter `tests/McpProtocolTests.py`; seine Fixture-Ergebnisse werden vom
echten OpenCode-Praxistest getrennt ausgewiesen.

## Validierung und Veröffentlichung

Abschließender vollständiger Lauf: `full2`, Windows x64, nach der zusätzlichen
Prüfung der Verwerfungsfreigabe unmittelbar vor einem asynchronen Projektwechsel.
Debug und Release wurden nacheinander vollständig gebaut und seriell geprüft.

| Profil | Ergebnis | Bisherige Gruppen | Neue Gruppen | CTest-Laufzeit |
|---|---:|---:|---:|---:|
| Windows x64 Debug | **513/513 bestanden** | 490 | 23 | 769.89 s |
| Windows x64 Release | **513/513 bestanden** | 490 | 23 | 645.03 s |

Alle 490 ursprünglichen Testnamen sind erhalten. Keine Tests ausgelassen oder
deaktiviert, keine Fehler-, JUCE-Assertion- oder Leak-Meldungen in den geprüften
Ergebnissen. Assertions und bestehende Zeit-/Echtzeitbudgets wurden nicht abgeschwächt.
Nachweise: `full2-state.json`, `full2-*-tests.log`, `full2-*-junit.xml` und
`verified-full-suites.json` unter `out/qa/ai-mcp-083`.

### Aufnahmebeginn während eines vorbereiteten Projektwechsels

Im ersten vollständigen Vorlauf wurden 255 Gruppen erfolgreich ausgeführt, bevor
der Lauf für eine zusätzlich erkannte Berechtigungs-Race gezielt beendet wurde.
Ein Aufnahmebeginn macht das Projekt dirty, ohne seine Revision sofort zu ändern.
Die bisherige Revisionsprüfung allein reichte deshalb bei einer bereits vorbereiteten
Projektöffnung nicht aus. Die Erweiterung von `bridge.files` reproduzierte vor der
Korrektur, dass die Aufnahme bei der Übernahme beendet wurde, obwohl Destructive aus war.
Die Bridge prüft den aktuellen Änderungsstatus und die Verwerfungsfreigabe jetzt
nochmals direkt vor dem Commit; die laufende Aufnahme bleibt bei Ablehnung aktiv.
Die ursprünglichen Assertions bleiben erhalten, der neue Fall ist eine zusätzliche
Assertion innerhalb derselben Gruppe. Der Gruppenbestand bleibt 513.
Vorher-Fehlerlog, korrigierte gezielte Debug-/Release-Läufe und `full1-interruption.json`
bleiben als Nachweis erhalten. Der vollständige Lauf `full2` prüft die korrigierte Fassung.

Die 23 neuen Gruppen prüfen außerdem Schemas/JSON/UTF-8, stabile 64-Bit-IDs, Tracks,
MIDI-Noten, Marker, Transport, SoundFont-Zuweisung, Undo/Redo, Datei-/SMF-Jobs,
zwei Controller und Schreib-Lease, Revisionen, Epochen, Replay/Tombstones,
Berechtigungsverweigerung, Queue-Überlauf, Cancel/Timeout, IPC-ACL, Reconnect,
Shutdown und die Cluster-Daten. Die sechs stdio-Protokollgruppen verwenden
einen separaten Testclient und sind vom tatsächlichen OpenCode-Test getrennt.

| Bridge unter Last, 256 Frames / 48 kHz | Größter Callback | Unveränderte Frist |
|---|---:|---:|
| Debug | 0.330400 ms | 5.333333 ms |
| Release | 0.243800 ms | 5.333333 ms |

Die Callback-Prüfung meldet keine RT-Allokationen/-Freigaben und keine
Diagnose-/I/O-Verletzung. Auch die bestehenden VST3-/FM8-, FluidR3-/GM-,
Sampler-, Aufnahme-, Marker-/Tempo- und GUI-Heartbeat-Gruppen sind im vollständigen
Bestand enthalten. Dies ersetzt keine neue Hardware-Treiberqualifikation.

### Tatsächlicher OpenCode-Client und sichtbare GUI

OpenCode 1.19.5 wurde mit isolierten Konfigurations-/Daten-/Cacheverzeichnissen
innerhalb des Projekts und ohne externe Plugins gestartet. Seine Konfiguration
wurde vom tatsächlichen Client geprüft; `opencode mcp list` meldete den separaten
MCP-Prozess als verbunden. Ein erster tatsächlicher Toolaufruf lieferte bei
deaktivierter DAW-Bridge korrekt `daw_unavailable`.

Nach tatsächlicher Benutzerinteraktion wurden Read/Edit/External und exakt der
QA-Ordner `out/qa/ai-mcp-083/acceptance-projects` beobachtet. Destructive blieb aus.
Der echte OpenCode-Prozess führte über seinen MCP-Client und den separaten
Release-Server **22 erfolgreiche Toolaufrufe** in der laufenden OpenDAW-GUI aus.
Ein lokales deterministisches Modell-Fixture gab ausschließlich die Aufrufreihenfolge
vor. MCP-Transport, Autorisierung, CommandService, Projektänderungen und GUI waren
tatsächlich beteiligt; ein echtes LLM-Verständnis der Anfrage wurde damit nicht getestet.

- Drei MIDI-Spuren Piano/Bass/Drums mit stabilen IDs 1/2/3 und 120 BPM.
- Marker Refrain mit ID 4 bei Tick 61.440, `17:1:0` und `00:00:32:00`.
- Markeranzahl vor Undo / nach Undo / nach Redo / nach erneutem Laden: **1 / 0 / 1 / 1**.
- Save As auf eine neue Datei und Open jeweils als tatsächlich erfolgreich abgeschlossene Jobs.
- Track-/Marker-IDs und Namen nach Roundtrip erhalten; geladenes Projekt unmodifiziert.
- Arranger, Mixer und Markerliste visuell geprüft; reguläres Schließen mit Exitcode 0.

Die interaktive Positivabnahme erfolgte vor der anschließend ergänzten, ausschließlich
serverseitigen Late-dirty-Abfrage. Diese verändert weder die sichtbare UI noch das
MCP-Serverprogramm und greift im geprüften sauberen Positivablauf nicht ein.
Die korrigierte Fassung besteht den erweiterten Dateitest, alle vollständigen
Regressionen und einen zusätzlichen GUI-Smoke-Test. Die jeweiligen Binärhashes
werden getrennt in den QA-Dateien dokumentiert; Bytegleichheit der beiden
App-Fassungen wird nicht behauptet.

Der getrennte Versuch mit dem gelisteten kostenlosen Modell
`opencode/deepseek-v4.1-flash-free` wurde vom Provider mit ausgeschöpftem
kostenlosen Nutzungslimit abgewiesen. Es wurden keine Abos abgeschlossen,
keine Anmeldungen automatisiert und keine vorhandenen Benutzerzugänge geändert.
Das optionale Modell-Fixture lauscht nur während des QA-Laufs auf Loopback,
beendet danach seinen Listener und gehört nicht zur DAW-Netzwerksteuerung.

Nachweise: `scenario1-stdout.jsonl`, `scenario1-model-requests.json`,
`verified-opencode-scenario.json`, `user-grant-observed.json`,
`gui-grants-observed.jpg`, `gui-opencode-three-tracks.jpg`,
`gui-opencode-marker-after-reload.jpg`, `gui-session-exit.json`,
`post-guard-smoke.json` und die Paketprüfungen im QA-Verzeichnis.

### Regulärer Windows-Release

Die Veröffentlichung erfolgt nach den vollständigen Regressionen und der
Paketprüfung unter `out/releases/OpenDAW-0.8.3-win-x64`.
Das Paket enthält App, VST3-Scanner, separaten MCP-Server, app-lokale VC++-Runtime,
Lizenzen, beide neuen Dokumentationen und vier Dateien unter `examples/mcp`.
Die 66 bisherigen Laufzeit-/Benutzerdateien werden bytegleich übernommen.
Die Standard-SoundFont-Einstellung bleibt erhalten; Bridge-Rechte aus der
QA-Sitzung werden nicht in das Release übernommen. Normaler App-Start bleibt
standardmäßig ohne aktive Bridge/Netzwerksteuerung.

Der vorherige reguläre 112-Dateien-Stand ist vollständig gesichert unter
`OpenDAW-0.8.3-win-x64-before-ai-mcp`; beim Austausch bleibt zusätzlich der
vorherige Ordner als `OpenDAW-0.8.3-win-x64-before-ai-mcp-swap` erhalten.
Paket-/Quellmanifeste, Binärversionen, ein eigenständiger MCP-stdio-Start und
GUI-Paketstart werden geprüft. `publication.json`, `verified-release.json` und
`completion.json` dokumentieren die tatsächliche Veröffentlichung und ihre Hashes.
Die Integritätsprüfung umfasst 8.859 geschützte Dateien: JUCE-Originale, vier
Originalbanken und fünf Linux-/macOS-NAS-Dateien, dazu die MIDI-Referenz und
die vollständige Sicherung des vorigen Windows-Releases.

## Grenzen von Phase 1

- Nur Windows-Named-Pipes ist als lokaler IPC-Backend gebaut und geprüft.
- Freigaben gelten für die aktuelle DAW-Sitzung; es gibt einen schreibenden Controller.
- Keine allgemeine externe Batch-Transaktion, kein Audioimport-/Exporttool,
  kein Sampler-Preset-Edittool und kein VST3-Ladetool. Diese Bestandsfunktionen
  bleiben über ihre bisherigen DAW-Oberflächen verfügbar.
- Ein laufender Dateischreibvorgang ist nicht rückrollbar; Status/Request-ID
  müssen bei einem Verbindungsabbruch erhalten bleiben.
- Kein Netzwerk-HTTP, keine Remote-Ausführung und kein verteiltes Echtzeit-Audio.
- Die API ersetzt weder eine OS-Sandbox noch die Sicherheitsprüfung des
  verwendeten KI-Clients; dessen übrige Werkzeuge unterliegen eigenen Rechten.


## Ergänzung: Songbereich und Audioexport

Die API bietet jetzt zusätzlich `get_loop_region`, `set_loop_region`,
`set_loop_enabled`, `export_audio`, `get_export_status` und `cancel_export`.
Damit sind 51 Werkzeuge registriert. Export benötigt Edit + External und einen
Zielpfad im explizit freigegebenen Ordner. Auch mit Destructive wird kein
vorhandenes WAV-Ziel ersetzt. IDs sind uint64-Strings; der Exportstatus ist auf
Client/Epoch begrenzt. Freigabeänderungen brechen den laufenden Bridge-Export ab.
Die Projektinformation meldet maximal Format 17, kompatible Formate 1–17.
Die früheren Validierungsnachweise oben beschreiben den damaligen 513er-Stand.
Aktuelle Tests, Grenzen und Bedienung: `OPENDAW_0_8_3_LOOP_AND_AUDIO_EXPORT.md`.


## Ergänzung 0.8.3: Exportformate, Metadaten und Stems

Aktueller Katalog: 56 Tools (bisherige51 plus get_song_metadata,
set_song_metadata, get_export_formats, list_exportable_tracks, export_stems).
Projektleser1–18, bedingtes Format18 für redaktionelle Songinformationen/Cover.
Metadata-Patch: Edit, Revision/Epoche/request_id und ein Undo-Schritt. Standard-
leseantwort auf1024Zeichen je Feld begrenzt, truncated_fields ausdrücklich;
field/offset/limit erlaubt vollständiges Lesen langer Felder. Cover nur lokal
im GUI auswählen; MCP kann den vorhandenen Coverstatus lesen oder clear_cover
undo-fähig ausführen.
export_audio/ export_stems: WAV/FLAC/MP3, echte Workerjobs, Edit+External,
freigegebener Zielordner, keine Überschreibung. Stems: alle oder track_ids,
processing=dry/track/master (Standardtrack), respect_mute_solo=true. Neue,
atomar veröffentlichte Zielverzeichnisse; gemeinsame Framelängen. Status und
Abbruch nur für den erzeugenden Client; Dateibasisnamen ohne private Zielpfade.
Formatverfügbarkeit wird tatsächlich geprüft, einschließlich ersetzbarer LAME-DLL.
Details, vollständige Optionen und Validierung:
[OPENDAW_0_8_3_EXPORT_METADATA_STEMS.md](OPENDAW_0_8_3_EXPORT_METADATA_STEMS.md).
Die alten Prüfzahlen oben sind historische Ergebnisse, keine neue Abnahme.


## Keyboard-Arranger in 0.9.1 Phase 2

Die 68 Phase-1-Werkzeuge sind weiterhin vorhanden. 21 Ergänzungen ergeben 89 Werkzeuge insgesamt: Status/Akkord/Stylekatalog, Style laden, Modus/Akkordbereich/Variation/Part-Lautstärke/Gesamtlautstärke/Part-Instrument, Start/Stop/Sync, Intro/Fill/Break/Ending, Aufnahme starten/stoppen/verwerfen und MIDI-Commit. Die konkrete Liste, Parameterkonventionen und Aufnahmegrenzen stehen in [OPENDAW_0_9_1_KEYBOARD_ARRANGER.md](OPENDAW_0_9_1_KEYBOARD_ARRANGER.md).

Die neuen Schreibwerkzeuge verwenden dieselben DAW-Freigaben, Revisionen, Epochen und Request-IDs. Style-IDs kommen aus dem lokalen Katalog; keine beliebigen Dateipfade. Instrumentzuweisung delegiert an die vorhandene SoundFont-Zuweisung einschließlich Prüfung vorbereiteter Presets und zusätzlicher Freigabe bei vorhandenen Plugin-Instrumenten. Speichern, Presetdateien und Export verwenden weiterhin die bisherigen Dateifreigaben. API-Version bleibt 1; Projektformat ist maximal 20.


## Audio & MIDI Analyzer in 0.9.1

13 additive, projektseitig nur lesende Analysewerkzeuge erweitern den Katalog
auf 144 Namen. Alle 131 bisherigen Eingabeschemata bleiben unveraendert.
Jobhandles sind an Client und Bridge-Epoche gebunden, Berichte nennen die
Quellrevision und kennzeichnen Veraltung. Externe Audiodateien erfordern die
lokale External-Freigabe und den freigegebenen Ordner. Die KI erhaelt kompakte
Messungen und paginierte Hinweise, keine Rohsamplemengen. Analyse und spaetere
autorisierte Bearbeitung bleiben getrennt.
[Verfahren, Optionen, Grenzen und Validierung](OPENDAW_0_9_1_AUDIO_MIDI_ANALYZER.md).
