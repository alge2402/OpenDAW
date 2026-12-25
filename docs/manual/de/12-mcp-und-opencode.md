# 12 MCP und OpenCode

[Zurück](11-cluster.md) · [Inhaltsverzeichnis](README.md) · [Weiter](13-einstellungen.md) · [English](../en/12-mcp-and-opencode.md)

## 1. Verbindung wählen und OpenDAW vorbereiten

MCP gibt einem Client Zugriff auf die laufende DAW. **stdio** startet den mitgelieferten MCP-Server lokal unter demselben Benutzer wie OpenDAW. **HTTPS** verbindet OpenCode mit einem separat gestarteten TLS-Gateway, zum Beispiel auf dem Windows-Master. Das Gateway benutzt die lokale Verbindung zur DAW. Weiterleitung zum Linux-Worker setzt zusätzlich eine authentifizierte Cluster-Verbindung und Freigaben auf dem Zielhost voraus.

Die grafische Verwaltung des HTTP(S)-Listeners ist in [MCP-Server – Einrichtung und Verwaltung](16-mcp-server.md) beschrieben.

![MCP-Server-Einstellungen in einem isolierten Windows-Profil](../assets/mcp-settings.png)

1. Starte OpenDAW. Öffne **Optionen → KI / MCP und Cluster-Vorbereitung...** und setze **AI Bridge aktiv (lokales Lesen)**.
2. Beginne mit **Nur Lesen**. Der Status im Dialog zeigt unter Windows die lokale Named Pipe und unter Linux den Unix-Socket.
3. Verwende für OpenCode **2.4.3** eines der unten verlinkten Beispiele als `opencode.json` in deinem OpenCode-Projektordner. Verwende zunächst nur eine Verbindung. Wenn du das Paket an einem anderen Ort entpackt oder installiert hast, ändere die Pfade. Starte OpenCode im Ordner der Konfiguration und öffne eine Sitzung. Zeige den Verbindungsstatus mit `/mcps` an. Bei laufendem OpenCode-Dienst kannst du in diesem Ordner auch `opencode mcp list` aufrufen.

## 2. Lokales stdio

- [OpenCode-Beispiel für Windows](../reference/opencode-stdio-windows.json). Ersetze den Beispielpfad `X:/OpenDAW-QA/OpenDAW-MCP-Server.exe` durch den absoluten Pfad der Serverdatei. Beim Setup liegt sie standardmäßig unter `%LOCALAPPDATA%\Programs\OpenDAW`.
- [OpenCode-Beispiel für Linux](../reference/opencode-stdio-linux.json). Der Pfad gilt für das DEB-Paket. Starte den Client in derselben Benutzersitzung wie OpenDAW, damit er das korrekte `XDG_RUNTIME_DIR` verwendet.

Wenn du OpenDAW mit einem eigenen IPC-Suffix testest, setze `OPENDAW_AI_PIPE_SUFFIX` im Client auf denselben Wert. Das Beispiel lässt den Transport mit `OPENDAW_MCP_READ_ONLY=1` lesend starten.

## 3. Authentifiziertes HTTPS am Windows-Gateway

1. Stelle für den gewählten Hostnamen oder die IP ein vertrauenswürdiges TLS-Zertifikat mit passendem Subject Alternative Name (SAN) und den zugehörigen Schlüssel bereit. Das folgende Beispiel bindet nur an Loopback. Beide Programme laufen dafür auf dem Windows-Master und das Zertifikat enthält `127.0.0.1` als IP-SAN.
2. Stelle aus deinem Geheimnisspeicher die Prozessvariable `OPENDAW_MCP_HTTP_TOKEN` für Gateway und OpenCode bereit. Das Gateway erwartet 32 zufällige Bytes als **64 kleingeschriebene Hexzeichen**. Halte den Schlüssel und das Token aus Konfigurationsdateien, Bedienprotokollen und Projekten heraus.
3. Starte das Gateway aus dem Windows-Installationsordner. Ersetze die Zertifikatspfade durch deine eigenen:

```powershell
.\OpenDAW-MCP-Server.exe --https --bind 127.0.0.1 --port 8443 --path /mcp --cert 'C:\certs\gateway.pem' --key 'C:\certs\gateway-key.pem'
```

4. Verwende die [OpenCode-Konfiguration für HTTPS](../reference/opencode-https-windows.json). Sie sendet den Bearer-Header über TLS und verwendet `protocol: "legacy"` für den HTTP-Transport. Stelle im OpenCode-Prozess die vertrauenswürdige ausstellende CA bereit, etwa über `SSL_CERT_FILE` und `NODE_EXTRA_CA_CERTS`, sofern dein Client sie dort benötigt. Behalte die Zertifikatsprüfung bei.
5. Für einen Client auf einem anderen LAN-Rechner wähle am Gateway eine tatsächliche private Schnittstellenadresse statt `127.0.0.1`. Aktualisiere URL, Zertifikats-SAN und bei einem DNS-Namen das Gateway-Argument `--host`. Eingehenden TCP-Verkehr auf den gewünschten Client und den gewählten Port beschränken. OpenCode sendet das Token an das Windows-Gateway. Die TLS-Authentifizierung zwischen den OpenDAW-Hosts wird separat eingerichtet. [Cluster-Pairing](11-cluster.md)

## 4. Zielhost und Berechtigungen

| Aufgabe | Vorgehen |
| --- | --- |
| Version und Projekt lesen | Beginne am Gateway mit `get_application_info` und `get_project_info`. Kontrolliere im Dialog den Namen und Status der Sitzung. |
| Worker als Ziel festlegen | Lies `cluster_list_hosts`. Verwende für einen Remote-Aufruf den exakten `host_id` und den passenden Wrapper wie `host_gateway_read` oder `host_gateway_call`. Übernimm die vom Schema geforderten Revisions-, Epoch- und Projektwerte vom richtigen Host. Prüfe bei Remote-Arbeit auch dessen Freigaben. |
| Schreibvorgang genehmigen | Für stdio die schreibgeschützte Transportvariable aus dem Beispiel entfernen, für HTTPS das Gateway ausdrücklich mit `--allow-writes` starten. Danach die DAW-Berechtigung erteilen. **Schreibaktionen einzeln bestätigen** zeigt eine konkrete Aktion an. Prüfe die Daten, klicke **Ausgewählte Aktion einmal erlauben (60 Sekunden)** und wiederhole denselben Auftrag mit derselben `request_id`. |
| Sitzungsgruppen freigeben | Wähle **Aktionsgruppen je Client-Sitzung freigeben**, den richtigen Client und nur die benötigten Gruppen. Vorhanden sind **Spuren / Transport**, **MIDI / Clips**, **Mixer / Automation**, **Instrumente / Plugins**, **Cluster**, **Projekte / Dateien** und **Instrumente und SoundFonts bearbeiten**. Die Auswahl der Gruppe ersetzt keine zusätzlichen Freigaben. |
| Projektdateien und Ordner freigeben | Füge den vorgesehenen Ordner in der DAW hinzu, erlaube bei Bedarf Dateizugriffe in freigegebenen Ordnern und bestätige den einzelnen Dateivorgang. Lösch-, Verwerf- und Überschreibaktionen erfordern zusätzlich **Löschen / Verwerfen / Überschreiben erlauben**. Die Regeln gelten auf dem Host, auf dessen Dateisystem zugegriffen wird. |
| Berechtigungen widerrufen | Widerrufe den betroffenen Client oder Peer und entferne bei Bedarf die freigegebenen Ordner. **Gespeicherte und aktuelle Berechtigungen widerrufen** verwirft gespeicherte und laufende Genehmigungen. Bei einem bekannt gewordenen Gateway-Token stoppe den Listener und wechsle das Token. |

Bei **401** prüfe die Prozessvariable und die Bearer-Übertragung. Prüfe bei **403** Host- und Origin-Anforderungen des Gateways, bei einem TLS-Fehler Hostname, SAN und CA. Bei `approval_required` oder verweigerter Schreibaktion prüfe Transportmodus, Zielhost, Revision und die lokale DAW-Freigabe. Prüfe zuerst Pipe/Suffix oder Socket, wenn der MCP-Server antwortet, aber keine laufende DAW erreicht.

Die [Werkzeugreferenz](../reference/README.md) verlinkt alle 461 Definitionen einschließlich Schemas und Status der vier aus Kompatibilitätsgründen gelisteten, nicht unterstützten Befehle. [OpenCode-Dokumentation](https://opencode.ai/docs/mcp-servers/) · [MCP-Transportspezifikation](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports)

## 5. Kontakt 8 mit MCP vorbereiten und laden

Unter Windows x64 verwendet der Ablauf den lokalen Kontakt-8-VST3-Editor. Die KI wählt die Spur und die Dateien aus und bereitet den konkreten Ladevorgang vor. Du führst den von OpenDAW erzeugten Auftrag in Kontakt aus. OpenDAW prüft danach die Rückmeldung von Kontakt und sichert den Zustand im Projekt.

Wenn die KI Zugriff anfragen soll, lass sie `mcp_access_ping` ausführen. OpenDAW öffnet den Freigabedialog. [Zugriffsping und Sitzungsdauer](16-mcp-server.md#temporäre-sitzung-und-zugriffsping)

Verwende in ChatGPT Desktop den lokalen STDIO-Server `opendaw` mit dem Worker neben der gestarteten OpenDAW-Anwendung. Öffne nach einer Pfadänderung eine neue lokale Sitzung und prüfe mit einem echten Aufruf von `kontakt8_search_instruments`, ob die Werkzeuge geladen wurden. OpenDAW liefert alle 461 Werkzeuge über mehrere Seiten. [ChatGPT Desktop und Werkzeugsuche](16-mcp-server.md#dauerhafte-freigabe-über-stdio)

1. Liste vorhandene Spuren mit `list_tracks` auf und verwende die eindeutige ID einer MIDI-Spur. Bei gleichem Namen bestätige die gewünschte ID. `kontakt8_find_plugin` sucht nach der durch den VST3-Scanner validierten Kontakt-8-Klasse. `kontakt8_attach` lädt sie auf eine freie MIDI-Spur oder verwendet die vorhandene Kontakt-8-Instanz. `kontakt8_get_status` zeigt die tatsächliche Instanziierung an. Ein bereits zugeordnetes anderes Instrument bleibt erhalten.
2. Gib unter **Optionen → KI / MCP und Cluster-Vorbereitung** den Library-Ordner für Dateizugriffe frei. `kontakt8_search_instruments` durchsucht ihn lesend nach vorhandenen `.nki`-Dateien. Rufe das Werkzeug nach `scanning` erneut auf. Filtere nach Name, Library oder Kategorie. Die Kategorie ergibt sich aus dem Library- oder Pfadnamen. Bei einem gekürzten Katalog verwende einen engeren Library-Ordner. `kontakt8_list_snapshots` zeigt `.nksn`-Dateien in passend benannten Snapshot-Unterordnern an.
3. Stoppe die Wiedergabe. `kontakt8_prepare_load` akzeptiert die Spur-ID, Instrument-ID und optional eine zugehörige Snapshot-ID. Öffne gegebenenfalls in Kontakt **Options → Developer** und aktiviere die Entwickleroptionen. Führe innerhalb von fünf Minuten im geöffneten Editor dieser Spur die von OpenDAW angegebene Datei über **Run Lua script…** (`F11`) aus. Das Skript lädt ein neues Instrument ausschließlich in ein leeres Rack. Für einen späteren Snapshotwechsel am selben bestätigten Instrument verwende `snapshot_only: true`.
4. Rufe `kontakt8_finish_load` mit der Spur- und Vorgangs-ID auf. Der Vorgang meldet erst dann `instrument_confirmed`, wenn Kontakt einen Instrumentennamen meldet, sich der Zustand der ausgewählten Instanz geändert hat und OpenDAW diesen Zustand erfasst hat. `kontakt8_get_status` zeigt die letzte Bestätigung in der laufenden Projektsitzung. Speichere das Projekt bei Bedarf wie gewohnt und prüfe den Klang mit MIDI-Noten.

Die Zuordnung erfordert **Instrumente / Plugins**. Für Vorbereitung und Zustandserfassung wird zusätzlich **Instrumente und SoundFonts bearbeiten** benötigt. Bei einem dauerhaften Schlüssel-Client muss auch der freigegebene Ordnerumfang den Inhalt enthalten. Temporäre oder dauerhafte MCP-Freigaben werden weiter im OpenDAW-Dialog verwaltet.

Beispielprompt: „Verwende die vorhandene MIDI-Spur Piano und zeige ihre ID. Suche The Grandeur in meinem freigegebenen Library-Ordner. Bereite das Laden mit Concert Hall vor und warte, bis ich die erzeugte Datei in Kontakt ausgeführt habe.“

| Meldung | Prüfen |
| --- | --- |
| `kontakt_not_in_catalog` | Prüfe Installation, x64-Architektur und VST3-Scan. |
| `kontakt8_search_instruments is not a function` oder `Unknown tool` | Prüfe den Startpfad des STDIO-Workers im Client. Ein alter Worker kann mit der aktuellen DAW verbunden sein und trotzdem nur 401 Werkzeuge anbieten. Verwende den mitgelieferten Worker und öffne eine neue Sitzung. |
| `permission_denied` oder `stdio_client_credential_invalid` | Prüfe die beiden Instrumentgruppen und den STDIO-Schlüssel der aktuellen Sitzung. Für eine temporäre Freigabe starte eine neue Sitzung ohne abgelaufenen Schlüssel. |
| `path_denied` oder `instrument_unavailable` | Prüfe die Ordnerfreigabe und suche erneut, wenn eine Datei verschoben wurde. |
| `kontakt_not_ready` | Warte auf die Instanziierung und prüfe die Hostmeldung unter `kontakt8_get_status`. |
| `kontakt_waiting_for_user` oder `kontakt_receipt_incomplete` | Prüfe Entwickleroptionen, das richtige Editorfenster und einen eventuell offenen Kontakt-Dialog zu fehlenden Samples oder Lizenzen. |
| `kontakt_target_unconfirmed` | Prüfe die Spur und das Editorfenster, in dem das Skript gelaufen ist. |

Der Katalog beschreibt zugängliche Dateien. `.nicnt` registriert eine Library und ergibt keinen ladbaren Instrumenteneintrag. Browser-Inhalte ohne zugängliche `.nki`-Datei wählst du im Kontakt-Browser. Ein Snapshot ist eine Einstellung eines Instruments. Der in OpenDAW gespeicherte VST3-Gesamtzustand kann das gesamte Rack enthalten. Die Lua-API meldet den ausgeführten Snapshot-Aufruf, der Snapshotname lässt sich zusätzlich im Rack kontrollieren. Für Linux ist der dateibasierte Katalog verfügbar. Der native Kontakt-8-Ladeweg erfordert Windows x64. Kontakt Library Browser](https://support.native-instruments.com/support/solutions/articles/69000879713-kontakt-how-to-load-kontakt-libraries) · [Kontakt Lua API · [Kontakt-Systemanforderungen](https://www.native-instruments.com/products/kontakt)

## 6. VST3-Instrumente und Presets per MCP

1. Verwende `list_tracks` und wähle die eindeutige ID einer vorhandenen MIDI-Spur. `list_vst3_instruments` filtert den Scanner-Katalog nach Name, Hersteller, Klasse, Kategorie, Typ und Verfügbarkeit. `attach_vst3_instrument` verwendet `plugin_key`, `class_id` und `version` des gewählten Eintrags. Es übernimmt einen passenden vorhandenen Slot oder belegt einen freien Instrumentenslot der Spur.
2. Rufe `get_vst3_capabilities` mit `track_id` und `slot_id` auf. Bei `vst3_not_ready` warte auf den nativen Host. Für Schreibaufrufe brauchst du zusätzlich die aktuelle `instance_id`. `list_vst3_programs` liefert die Namen und nullbasierten Indizes der vom Host angebotenen Programme.
3. Für eine Datei rufe `search_vst3_presets` mit freigegebenem `root` und `class_id` auf. Wiederhole die Abfrage ohne `refresh`, bis `ready` erscheint. `query` durchsucht Namen, vorhandene Beschreibungen und den angegebenen Klangcharakter. `category` filtert die musikalische Kategorie aus den Dateimetadaten. Bei fehlenden Metadaten helfen Namenssuche und Hörvergleich. `get_vst3_preset_info` prüft die gewählte `preset_id` im Hintergrund. Nach `ready` liefert es ein kurzlebiges `preset_token` für die geprüfte Dateikopie.
4. Stoppe die Wiedergabe. Verwende `load_vst3_program` mit `program_index` oder `load_vst3_preset` mit `preset_token`. Beide Aufrufe brauchen die Schreibfreigabe, die aktuelle Projektrevision, die Bridge-Epoche und eine eindeutige Auftragskennung. Die Änderung ist im Projekt rückgängig zu machen.
5. Prüfe mit `get_vst3_current_preset` den vom Plugin gemeldeten Programmnamen und `state_matches_project`. Bei Dateipresets unterscheidet der Ladebericht zwischen geändertem und identischem nativen Zustand. Der Name der aktiven Presetdatei ist über diese Schnittstelle nicht abfragbar. Speichere das Projekt und prüfe bei Bedarf den Klang.

Für The Grandeur und andere Kontakt-Libraries befolge den Kontakt-Ablauf in Abschnitt 5. `instrument_browser` meldet den verfügbaren Adapter oder weist bei bekannten internen Browsern auf fehlende Integration hin. Für allgemeine VST3-Programme zeigt OpenDAW die von JUCE bereitgestellte Programmauswahl. Ein Plugin kann weitere Listen für andere interne Einheiten verwalten.

| Meldung | Prüfung |
| --- | --- |
| `track_instrument_occupied` | Prüfe die vorhandene Zuordnung. Einen beabsichtigten Instrumentenwechsel kannst du im Plugin-Browser vornehmen. |
| `preset_token_unavailable` oder `plugin_identity_mismatch` | Frage die aktive Instanz und die geprüfte Datei erneut ab. Prüfe die Komponenten-ID. |
| `program_unavailable` oder `preset_unconfirmed` | Prüfe die angebotene Programmliste. Bei fehlender Bestätigung lässt sich der Klang im Editor prüfen. |
| `path_denied` oder `permission_denied` | Prüfe die Ordnerfreigabe und die Aktionsgruppen. |
| `outcome_unknown` | Behalte die Auftragskennung und prüfe den aktuellen Zustand, bevor du einen weiteren Wechsel auslöst. |

[Freigaben und Sitzungswechsel](16-mcp-server.md#vst3-presetfreigaben-und-sitzungswechsel)

## 7. VST3-Pluginfenster per MCP bedienen

1. Ermittle mit `plugin_list_hosts` die exakte Host-ID. Für einen lokalen Editor verwende `local_node`. Wähle für den Cluster den gekoppelten Worker. Wenn ein anderer Worker ausgewählt ist, wechsle zuerst zum gewünschten Host. Hole mit `cluster_list_tracks` Revision, Projektgeneration und Song-ID. Auf einem Worker stoße die Katalogaktualisierung mit `refresh: true` an und frage anschließend ohne Aktualisierung ab.
2. Ermittle den geladenen Slot über `plugin_get_state`. `id` ist die Slot-ID und `channel` die zugehörige Spur-ID. Rufe `plugin_request_remote_window` mit Host, Slot, Spur und den aktuellen Projekt- und Schreibschutzfeldern auf. Frage `plugin_get_remote_window_status` ab. Bei `approval_required` gibt die Person am Zielhost das konkrete Fenster frei.
3. Rufe `plugin_remote_window_get_frame` mit der `operation_id` auf. Prüfe, dass der Client den JPEG-Bildblock tatsächlich anzeigen oder auswerten kann. Sende einzelne Eingaben mit aktueller `frame_id` und logischen Editor-Koordinaten. Warte über `plugin_remote_window_frame_info` auf die Zustellbestätigung der betreffenden Eingabe. Hole einen neuen Frame und prüfe darin die Reaktion des Plugins.
4. Erfasse den bestätigten Effekt mit `plugin_capture_state` und frage `cluster_get_operation` bis zum Abschluss ab. Wähle für einen wiederverwendbaren Zustand einen Namen in `plugin_save_preset`. `plugin_list_presets` liefert die `preset_id` für `plugin_set_preset`. Prüfe den abgeschlossenen Aufruf und anschließend den Editor oder den Pluginzustand. Verwende aktuelle Revisionen für jeden Schreibaufruf.
5. Beende die Fensterfreigabe mit `plugin_close_remote_window`. Die Plugin-Instanz bleibt auf der Spur geladen.

### Beispiel FM8 und FM Rhodes

Öffne den FM8-Editor einer Testspur. Suche im internen Browser nach **FM Rhodes**. Die Filter **FM7 Legacy**, **Piano/Keys** und **Electric Piano** können die Liste eingrenzen. Beginne mit einem Klick auf ein sichtbares Bedienelement und prüfe die passende Zustellsequenz. Lade dann den Eintrag mit der von FM8 erwarteten Mausaktion. Wenn der Editor einen Doppelklick erwartet, sende zwei vollständige Klicks an dieselbe Stelle innerhalb des Windows-Doppelklickintervalls. Prüfe in einem neuen Bild den aktiven Klangnamen oben im Plugin. Erfasse den Zustand erst nach Bestätigung von **FM Rhodes**. Optional kannst du den Zustand unter **FM8 - FM Rhodes** im OpenDAW-Presetkatalog ablegen. Ein markierter Treffer oder eine geänderte CRC identifiziert den geladenen Klang nicht.

### Beispiel Kontakt 8 und The Grandeur

Öffne die Kontakt-8-Instanz auf der Testspur. Suche **The Grandeur** und lade das Instrument. Wähle **Concert Hall**, wenn die installierte Library und Kontakt-Version diesen Snapshot anbieten. Prüfe den geladenen Instrument- und Snapshotnamen in der Oberfläche und erfasse anschließend den Zustand. Die [Kontakt-Lua-Schritte](#5-kontakt-8-mit-mcp-vorbereiten-und-laden) stehen weiterhin zur Verfügung. Bediene separate Dateidialoge am Zielhost.

[Freigaben, Bildformat und Fehlerbehebung](16-mcp-server.md#grafische-vst3-steuerung-und-fehlerbehebung)

[Zurück](11-cluster.md) · [Inhaltsverzeichnis](README.md) · [Weiter](13-einstellungen.md) · [English](../en/12-mcp-and-opencode.md)

## OpenCode CLI und Desktop

Für die CLI wurde unter Windows und Ubuntu die Verbindung mit dem lokalen Worker in einem getrennten Arbeitsverzeichnis geprüft. Verwende den von **Optionen → MCP-Server** für deine Version erzeugten Konfigurationsausschnitt. OpenCode 1.x und 2.x erwarten unterschiedliche JSON-Strukturen. Prüfe in der CLI den Server unter **/mcps** beziehungsweise mit `opencode mcp list`. `OPENDAW_MCP_READ_ONLY=1` beschränkt den Transport auf Lesen. Der Wert `0` ermöglicht die Entscheidung über lokale Gruppen oder Einzelaktionen in OpenDAW.

Öffne bei OpenCode Desktop denselben Arbeitsordner, verwende dieselbe gültige Serverkonfiguration und prüfe die MCP-Verbindung des tatsächlich gestarteten Clients. Achte beim Start über die Desktop-Oberfläche darauf, dass gegebenenfalls benötigte Umgebungsvariablen an diesen Prozess gelangen. Die separate OpenCode-Desktop-End-to-End-Prüfung ist offen. Der CLI-Nachweis und die persönliche Cluster-Anwenderabnahme sind im Releasebericht erfasst.

![MCP-Server-Einstellungen auf der Ubuntu-QA-VM](../assets/ubuntu-mcp.png)
