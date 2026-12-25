# MCP-Server-Konfiguration und Startfehler

## Ausgangsstand und Reproduktion

OpenDAW 1.0.1, Windows x64 Debug vom 12.12.2026 um 18:04:12 Uhr. Die geprüfte `OpenDAW.exe` hatte SHA-256 `1ad9923fb72d0f612d5212a418b421ec0ea19f748ef51a4d2dd60accfbd1fc0b`. [Quellstand vor Änderungen](out/mcp-audio-baseline-20261212-185630/source.tar) · [Prüfsummen der Anwendungsdateien](out/mcp-audio-baseline-20261212-185630/app-sha256.csv)

Der bisherige Sammelfehler `SAVE` trat vor dem Start des MCP-Workers auf. Die Meldung deckte Zugriffsprobleme im Profilordner, das atomare Ersetzen von `settings.json` und DPAPI-Fehler ab. Der vorhandene Debug-Profilordner `out/profile-manual-debug-20261211/out/user-settings/mcp-server` verweigerte dem aktuellen Windows-Konto das Öffnen, Auflisten und Lesen der ACL. Der Elternordner war zugänglich. Damit ist der verweigerte Ordnerzugriff belegt. Der Eigentümer und die Entstehung der ACL waren unter diesem Konto nicht feststellbar. Das Profil wurde bei dieser Untersuchung lesend behandelt. Der Erstcheck zeigte keinen TCP-Listener auf 48160. Zwei produktiv installierte MCP-Prozesse blieben unangetastet.

Ein zweiter Fehler war im Ausgangscode reproduzierbar. Nach „Token erzeugen“ und dem Abwählen der Authentifizierung übergab das Dialogfeld weiterhin den Entwurf. Der Worker konnte ihn mit DPAPI speichern. Beim nächsten Laden versuchte er jede gespeicherte Tokenreferenz zu entschlüsseln, auch bei deaktivierter Authentifizierung. Der alte GUI-Test erwartete sogar das Speichern dieses Entwurfs bei tokenfreiem HTTP. Ein ungültiges oder fehlendes altes Token konnte so den Autostart verhindern.

Im längeren GUI-Gegencheck verlor der Worker nach dem Ende des Songs zusätzlich die Bridge-Erreichbarkeit. Die Fehlerdiagnose meldete `IPC`, obwohl die Messreihe bis hinter das musikalische Ende null Audio-Deadlineüberschreitungen enthielt. Der Worker nutzte als periodische Bereitschaftsprobe eine vollständige `get_application_info`-Abfrage. Diese Anfrage muss über die Nachrichtenwarteschlange des GUI-Threads laufen. Drei nicht rechtzeitig beantwortete Proben beenden den Listener.

## Korrekturen

- Tokenfreie Einstellungen ignorieren Entwürfe. Der Start sowie der Autostart laden kein geschütztes Token. Eine gültige gespeicherte Referenz bleibt für die erneute Aktivierung der Authentifizierung erhalten. Ein defektes Token kann dabei durch einen neuen Wert ersetzt werden. Die zugehörigen Felder liegen in [ManagedMcp.cpp](src/ui/ManagedMcp.cpp) und [MainMcpServer.cpp](src/ui/MainMcpServer.cpp).
- Die Oberfläche meldet Profilzugriff, Konfigurationsspeicherung, Konfigurationslesen und Tokenfehler getrennt. Das Speichern nutzt den bestehenden exklusiven temporären Nachbarn und den atomaren Dateiaustausch. Für Windows-Tokens gilt weiterhin DPAPI unter dem Benutzerkonto. Der Workflow übernimmt oder verändert keine fremden ACLs. [McpServerSettings.cpp](src/ui/McpServerSettings.cpp) · [ClusterSecurity.cpp](src/bridge/ClusterSecurity.cpp)
- Tokenfreies HTTP bleibt auf die lokale Loopback-Betriebsart beschränkt. HTTP-Schreibfreigabe bleibt zusätzlich von der Berechtigungspolitik der Bridge abhängig. Der verwaltete Worker wird neben der laufenden `OpenDAW.exe` geladen. Zertifikatsprüfung, HTTPS- und STDIO-Protokolle verwenden ihre bestehenden Pfade. [ManagedMcpSettings.h](src/bridge/include/opendaw/bridge/ManagedMcpSettings.h) · [McpHttpServer.cpp](src/bridge/McpHttpServer.cpp) · [ManagedMcpProcess.h](src/ui/ManagedMcpProcess.h)
- Der laufende Worker liest für seine periodische Kontrolle nur noch das atomare Annahmeflag der Bridge über den bestehenden lokalen Zugriffskanal. Diese Probe benötigt weder den GUI-Thread noch die Projektdiagnose. Die Epoch-Prüfung beim Start und die Berechtigungen jeder MCP-Anfrage bleiben wirksam. Die bisherigen Zeitgrenzen sind unverändert. [Bridge.cpp](src/bridge/Bridge.cpp) · [McpHttpServer.cpp](src/bridge/McpHttpServer.cpp)

## Abnahme

| Prüfung | Beobachtung |
| --- | --- |
| Lokaler Start, wiederholtes Stoppen und Starten, Portkonflikt | GUI-Test mit realem Worker und privaten Ports bestanden |
| Altes defektes Token bei tokenfreiem Autostart | GUI-Test mit beschädigtem Token-Blob im privaten Profil bestanden |
| Periodische Bereitschaftsprobe | Der Test des abschließenden Builds hat die GUI neun Sekunden gezielt angehalten. Der verwaltete Listener nahm danach weiterhin HTTP-Verbindungen an und die Audioverarbeitung lief währenddessen weiter. |
| Authentifizierung, Rotation und Wiederöffnen | GUI-Test prüfte 401 ohne gültiges Token, 200 mit gültigem Token, Ablehnung des alten Tokens und Persistenz |
| Manuelles HTTP, HTTPS und STDIO, Schreibfreigabe und Ablehnung | Bestehende `mcp.managed_transport`, `mcp.https`, `mcp.legacy` und `mcp.modern` bestanden |
| Regulärer Debug-Build mit Port 48160 | Loopback-HTTP- und STDIO-Ping, Projektabfrage und Ablehnung eines Schreibaufrufs im privaten Profil bestanden. Nach kontrollierter App-Beendigung lief der Listener beim nächsten Programmstart wieder. |
| OpenCode 2.4.5 | Beide exportierten Konfigurationen meldeten in einem eigenen OpenCode-Service `connected`. |
| Kataloge und Fehlertexte | Alle 40 Kataloge bestanden die Strukturprüfung |
| Berechtigungsdialog | Testablauf meldet PASS. CTest wertet eine JUCE-Leak-Assertion beim Prozessende als Fehler. Dasselbe Verhalten wurde mit der gesicherten EXE von 18:04:12 im privaten Testprofil reproduziert. |

[Erster Testlauf](out/mcp-audio-qa/first-regressions.log) · [Berechtigungsdialog im Ausgangsbuild](out/mcp-audio-qa/baseline-permissions/stderr.log) · [GUI-Regression](tests/ManagedMcpGuiTests.h)

[Protokolltest des abschließenden Builds an Port 48160](out/mcp-audio-qa/managed-48160/protocol.json) · [Protokolltest nach dem Neustart](out/mcp-audio-qa/managed-48160/restart.json) · [Verbindungen mit OpenCode 2.4.5](out/mcp-audio-qa/managed-48160/opencode-final-list.txt) · [Regressionen nach der Korrektur der Bereitschaftsprobe](out/mcp-audio-qa/final-targeted.log)

Der erste Wiederholungslauf meldete beim verwalteten Transporttest einen Fehler in der Testfreigabe nach Widerruf einer Sitzung. Nach Neubau der Test-EXE mit dem aktuellen Bridge-Code bestand derselbe Test. Der separat erneut ausgeführte Berechtigungsdialog-Test reproduzierte die JUCE-Leak-Assertion. [Verwalteter Transport und Stopp im abschließenden Build](out/mcp-audio-qa/final-mcp-stop.xml) · [Berechtigungsdialog im abschließenden Build](out/mcp-audio-qa/permissions-final.xml)

Der reguläre Debug-Build spielte die Projektkopie mit offenem Mixer und Pegelanzeigen. Während der Wiedergabe blieben HTTP-Ping, serielle STDIO-Statusabfragen und die Abfrage der Driver-Parameter möglich. `mcp_access_ping` öffnete sichtbar den Berechtigungsdialog. Im anschließenden Auswertungsfenster kamen 1.683 Gerätecallbacks hinzu, der Deadline-Zähler blieb unverändert bei null. Alle 17 Parameterabfragen lieferten eine positive Antwort. Es wurde dabei keine zusätzliche Freigabe erteilt. [Statusabfragen beim Abspielen](out/mcp-audio-qa/managed-48160/realtime.ndjson) · [Berechtigungsdialog und Parameterabfragen](out/mcp-audio-qa/managed-48160/permissions-playback.ndjson)

Die Konfiguration für OpenCode 2.x nutzt `mcp.servers`, `type: "remote"` mit URL und `protocol: "legacy"` für den verwalteten HTTP-Server sowie `type: "local"` mit `command` und `environment` für STDIO. Tokenwerte werden weder in die Konfiguration exportiert noch in diesen Bericht übernommen. [OpenCode-Dokumentation](https://opencode.ai/docs/mcp-servers/) · [Erzeugtes HTTP-Beispiel](out/build/x64-debug/tests/mcp-managed-gui/opencode-http-v2.json) · [Erzeugtes STDIO-Beispiel](out/build/x64-debug/tests/mcp-managed-gui/opencode-stdio-v2.json)

`mcp list --standalone` meldete im kurzlebigen CLI-Prozess zunächst leere Einträge, obwohl `debug config` die Konfiguration eingelesen hatte. Derselbe Test im eigens gestarteten OpenCode-Service zeigte beide Verbindungen nach dem Hochfahren. [Dokumentierter OpenCode-Fehler beim Kaltstart](https://github.com/anomalyco/opencode/issues/63053)

Der betroffene Altprofilordner bleibt für das aktuelle Konto unzugänglich. Der neue Build und das [geprüfte private Profil](out/mcp-audio-qa/managed-48160/profile/) sind getrennt davon nutzbar. Der abschließende Debug-Build vom 12.12.2026 um 19:44:21 Uhr liegt unter [OpenDAW.exe](out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe). [Prüfsummen des Builds](out/mcp-audio-qa/delivery-sha256.csv) · [Audioanalyse und Grenzen der Messung](Audio-Engine-Multicore-und-Wiedergabeanalyse.md)

Der folgende Start aus dem Quellcodeordner verwendet das bereits geprüfte private Profil.

```powershell
$env:OPENDAW_PROFILE_DIRECTORY = (Resolve-Path 'out/mcp-audio-qa/managed-48160/profile').Path
$env:OPENDAW_AI_PIPE_SUFFIX = 'mcp-48160-final'
& './out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe'
```
