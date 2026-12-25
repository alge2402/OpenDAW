# OpenDAW 1.0.1 – GUI-Blockade beim MCP Access Ping

Untersuchung vom 11. Dezember 2026 mit Windows x64 Debug im Quellcodeordner `OpenDAW-1.0.1-Quellcode-512f25c`.

## Befund

`mcp.permissions_gui` reproduzierte ein sichtbares KI/MCP-Fenster mit `Responding=False` und lief nach 90,06 Sekunden in den CTest-Timeout. Im Dump arbeitete der JUCE-Message-Thread in der Textformatierung des Einstellungsfensters. `AiSettings::timerCallback()` hängte bei jeder Statusänderung den vollständigen MCP-Toolkatalog an den Text des Statusfelds. JUCE baute dabei die Absätze des gesamten Texts neu auf. Das erklärt den hohen CPU-Verbrauch bei einer scheinbar blockierten Oberfläche. [CTest vor der Korrektur](out/qa/mcp-access-ping-20261211/ctest-baseline.log), [Threadstacks](out/qa/mcp-access-ping-20261211/baseline-7312-stacks.txt)

Der Katalog lässt sich nun über **Verfügbare Tools** im selben Dialog öffnen und scrollen. Eine JUCE-`ListBox` zeichnet die sichtbaren Katalogzeilen. Der Live-Status bleibt als lesbares und kopierbares Textfeld verfügbar. Die Korrektur liegt in `AiSettings`. Die Tests prüfen zusätzlich das Öffnen und Scrollen des Katalogs sowie das Ablehnen einer konkreten Schreibanfrage. VST3-Host, produktive Installation, QA project B und Berechtigungsprüfungen blieben unverändert. [AiSettings.cpp](src/ui/AiSettings.cpp#L205), [AiSettings.h](src/ui/include/opendaw/ui/AiSettings.h#L54), [GUI-Tests](tests/Hotfix1UITests.cpp)

## Prozessbelege

- **Ursprünglicher Prozess 2320.** Die PID existierte bei der ersten Abfrage nicht mehr. Der vorliegende Watchdog-Bericht enthält einen beim Eintritt in `JuceAudioService::process` erfassten Stack. Die Symbolzuordnung anhand der mit dem Baseline-Build übereinstimmenden JUCE-Frame-Adressen ist plausibel. Für die spätere MCP-Situation dieses Prozesses liegt kein Live-Stack oder Dump vor. [Originalbericht](out/profile-manual-debug-20261211/out/diagnostics/reports/2320-2222761-83.json), [Symbolzuordnung](out/qa/mcp-access-ping-20261211/original-2320-entry-stacks.txt)
- **Reproduktion im ursprünglichen Debug-Build, PID 7312.** Der gesicherte Minidump enthält Threadkontexte und Informationen über entladene Module. Die passende EXE und PDB liegen unter `out/qa/mcp-access-ping-20261211/baseline-symbols/`. Der GUI-Thread 11452 hatte bei der Aufnahme 33,22 Sekunden User-CPU verbraucht. Sein Stack führte über `AiSettings::timerCallback → juce::TextEditor::setText → checkLayout → getTextStorageHeight → getShapedText` bis zur Textaufbereitung. Die Named-Pipe-Threads warteten auf I/O. Der Managed-MCP-Worker wartete auf Arbeit. Der erfasste GUI-Stack zeigt laufende Layoutarbeit und keinen Mutex-Wartezyklus. [Fensterstatus](out/qa/mcp-access-ping-20261211/baseline-7312-window.txt), [Dump](out/qa/mcp-access-ping-20261211/baseline-7312.dmp), [Threadstacks](out/qa/mcp-access-ping-20261211/baseline-7312-stacks.txt)

SHA-256 des Dumps

```text
0EABE601DAAFFF301363BB9D40B6964143E298C29641CEE14A22B6604146EA23
```

## Ablauf, Synchronisation und Berechtigungen

| Prüfpunkt | Ergebnis |
|---|---|
| Access Ping bei deaktivierter Bridge | Der STDIO-Server versucht zuerst die reguläre lokale Pipe. Bei `daw_unavailable` verwendet er die Access-Pipe. Deren Handler setzt ein atomares Signal und antwortet mit `dialog_requested=true` und `session_registered=false`. Der Dialog wird durch den nächsten geeigneten GUI-Timer geöffnet. Der Ping wartet nur auf die Pipe-Antwort. |
| JUCE-Dialog und `callAsync` | `MainComponent::timerCallback()` ruft nach `Bridge::pump()` die Dialoganzeige auf dem Message-Thread auf. Das Fenster wird über `setVisible(true)` und `toFront(true)` angezeigt und bleibt nichtmodal. In dieser Kette gibt es weder `MessageManagerLock` noch `callAsync`. Der `callAsync`-Aufruf in `McpServerSettings.cpp` gehört zur asynchronen Dateiauswahl. Der verschachtelte Dispatch-Loop im GUI-Test dient zum Zustellen der Testinteraktionen. |
| Named Pipes und Mutex-Reihenfolge | Beide Windows-Pipes verwenden Overlapped-I/O, Zugriff für die SID des aktuellen Benutzers und `PIPE_REJECT_REMOTE_CLIENTS`. Die Bridge legt reguläre Anfragen unter `queueMutex_` ab. Beim Entnehmen gibt `pump()` den Mutex vor dem Dispatch frei. `Pending::wait()` wartet auf dem Pipe-Worker, und `setPolicy()` beendet wartende Anfragen vor einem Pipe-Stopp mit Thread-Join. Die Access-Pipe bearbeitet Ping und Idle-Policy unabhängig von der GUI. |
| AI Bridge und Sitzungsregistrierung | Der GUI-Schalter startet die reguläre Pipe im Richtlinienpfad. Danach registriert der nächste Ping eine Sitzung über Peer-PID und Sitzungstoken. Auf dem GUI-Thread wird die Sitzungs-ID für die Auswahl im Dialog hinterlegt. Dialoganforderungen werden mit einem 5-Sekunden-Intervall zusammengefasst. Ein Ping vergibt keine Schreibgruppen. Die Schreibfreigabe bleibt eine eigene Benutzerentscheidung. |
| Verwalteter MCP-Server | `MainMcpServer.cpp` und `McpServerSettings.cpp` steuern den separaten verwalteten Server. `ManagedMcp` übergibt Aufgaben und veröffentlicht Status unter einem Mutex. Der Worker bearbeitet Prozess-I/O und die vorgesehene Wartezeit beim Kindprozess-Stopp außerhalb dieses Locks. Der Dump zeigt den Managed-MCP-Worker im Condition-Variable-Wait auf Aufgaben. |
| STDIO-Ende und DAW-Shutdown | Bei EOF verarbeitet der Server die verbleibende Queue, beendet den Worker und übermittelt bei benutzter Bridge eine lokale Abmeldung. `Bridge::pump()` verarbeitet diese Abmeldung für die passende Sitzung. Der nachfolgende DAW-Shutdown stoppt die Listener und beantwortet ausstehende Requests. Beide Prozesse beendeten sich in der Desktopprüfung mit Exitcode 0. |

[Bridge.cpp](src/bridge/Bridge.cpp), [LocalIpc.cpp](src/bridge/LocalIpc.cpp), [McpServer.cpp](src/bridge/McpServer.cpp), [MainComponent.cpp](src/ui/MainComponent.cpp#L168), [MainMenus.cpp](src/ui/MainMenus.cpp#L145), [PluginUtilityWindow.h](src/ui/include/opendaw/ui/PluginUtilityWindow.h), [MainMcpServer.cpp](src/ui/MainMcpServer.cpp), [McpServerSettings.cpp](src/ui/McpServerSettings.cpp), [ManagedMcp.cpp](src/ui/ManagedMcp.cpp)

## Audiogeräteinitialisierung und Heartbeat

Der ursprüngliche Bericht `2320-2222761-83.json` entstand um 10:57:30.960 Uhr in `AUDIO_DEVICE_REQUEST`. Diese Operation endete um 10:57:32.661 Uhr nach 3.198 ms. Der Watchdog schrieb um 10:57:32.685 Uhr `GUI_RECOVERED`. Spätere Einträge dokumentieren weiter messbare Heartbeat-Alter. Fortlaufende Diagnoseeinträge können von anderen Threads stammen. Kurze Heartbeat-Alter zwischen einzelnen langen GUI-Callbacks schließen Eingabeverzögerungen ebenfalls nicht aus. [Originaldiagnose](out/profile-manual-debug-20261211/out/diagnostics/diagnostics.jsonl)

Auch die korrigierte Desktopinstanz meldete beim Kaltstart eine 3.541 ms lange `AUDIO_DEVICE_REQUEST`-Phase und danach `GUI_RECOVERED`. Die JUCE-Audiogeräteverwaltung verwendet den Message-Thread und der Initialisierungspfad enthält synchrone Geräteoperationen. Die kurze Startblockade blieb reproduzierbar. Die anschließende MCP-Prüfung mit demselben Prozess lief einschließlich Dialog und Shutdown erfolgreich. [Audiogerätecode](src/devices/JuceAudioService.cpp), [Korrigierter Desktoplauf](out/qa/mcp-access-ping-20261211/desktop-95f498f6/out/diagnostics/diagnostics.jsonl)

## Abnahme

Die Desktopprüfung startete eine normale lokale OpenDAW-Instanz mit leerem Profil und eigenem Pipe-Suffix. Ein separater `OpenDAW-MCP-Server.exe` erhielt echte JSON-RPC-Anfragen über STDIO. Für die Fensterprüfung wurden native `WM_NULL`-Antworten, die echte UI-Automation des Bridge-Schalters und `WM_CLOSE` verwendet. [Desktopprotokoll](out/qa/mcp-access-ping-20261211/access-ping-e2e.log), [Prüfskript](out/qa/mcp-access-ping-20261211/access-ping-e2e.py)

| Kriterium | Verifikation |
|---|---|
| Access Ping öffnet den Dialog | Bestätigt bei ausgeschalteter Bridge. Der Ping dauerte 76,2 ms und meldete eine Dialoganforderung ohne Sitzung. |
| OpenDAW bleibt während des MCP-Ablaufs bedienbar | Hauptfenster und Dialog reagierten während der Ping-Folge innerhalb des 1.000-ms-Prüflimits. Die sechs Wiederholungen lagen bei höchstens 1,8 ms am Hauptfenster und 84,2 ms am Dialog. Der Audiogerätestart ist separat dokumentiert. |
| Benutzer kann bestätigen und ablehnen | Schließen des ersten Dialogs ließ die Bridge deaktiviert. Die GUI-Regression deckt eine konkrete Schreibfreigabe, deren Ablehnung und den Widerruf von Sitzungsrechten ab. |
| AI Bridge lässt sich aktivieren | Der native Dialogschalter wechselte über UI Automation auf `On`. |
| MCP registriert die Sitzung | Der nächste Ping meldete `session_registered=true`. Sechs Wiederholungen behielten dieselbe Sitzungs-ID. Ein neuer Client erhielt eine neue ID. |
| `get_project_info` funktioniert nach Freigabe | Vor Aktivierung kam `daw_unavailable`. Nach Aktivierung war der Aufruf für beide registrierten Verbindungen erfolgreich. |
| Wiederholte Verbindungsversuche und Trennung | Zwei getrennte STDIO-Prozesse registrierten sich und beendeten sich kontrolliert per EOF mit Exitcode 0. |
| OpenDAW lässt sich regulär schließen | Das Hauptfenster verarbeitete `WM_CLOSE` bei geöffnetem KI/MCP-Dialog. Die DAW beendete sich mit Exitcode 0 und protokollierte `SHUTDOWN_COMPLETED`. |
| `mcp.permissions_gui` besteht | In der abschließenden Testserie dreimal bestanden (10,62–11,33 s). `hotfix1.gui` bestand mit dem zusätzlichen Ablehnungstest ebenfalls dreimal (9,56–9,66 s). |

Der Windows-x64-Debug-Build sowie 14 benachbarte Tests zu MCP, Managed MCP, Hotfix-GUI und Audiogeräten liefen erfolgreich. Die Prüfung deckt den lokalen Windows-Pfad mit einem frischen Profil ab. [Build](out/qa/mcp-access-ping-20261211/build-final.log), [Abschließende Wiederholungsserie](out/qa/mcp-access-ping-20261211/ctest-final.log), [Benachbarte Tests](out/qa/mcp-access-ping-20261211/ctest-neighbors.log)

## Reproduktion

Aus dem Quellcodeordner mit dem Visual-Studio-x64-Entwicklungsprofil ausführen.

```powershell
cmake --build --preset x64-debug --target OpenDAW OpenDAWMCPServer --parallel 4
ctest --test-dir out/build/x64-debug --output-on-failure --repeat until-fail:3 -R '^(mcp\.permissions_gui|hotfix1\.gui)$'
python out/qa/mcp-access-ping-20261211/access-ping-e2e.py
```
