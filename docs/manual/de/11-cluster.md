# 11 Windows-Linux-Cluster

[Zurück](10-audioexport.md) · [Inhaltsverzeichnis](README.md) · [Weiter](12-mcp-und-opencode.md) · [English](../en/11-cluster.md)

## 1. Zwei Hosts vorbereiten

Dieses Beispiel verwendet einen Windows-Master namens **windows-master** und einen Linux-Worker namens **linux-worker**. Die Adressen und der Port in der Tabelle sind **ausschließlich Beispiele**. Trage die tatsächlichen Adressen deiner beiden Rechner ein.

| Einstellung | windows-master | linux-worker |
| --- | --- | --- |
| Rolle | Windows x64, Master-Host | Linux x64, Worker-Host |
| Lokale IPv4 | `192.0.2.20` | `192.0.2.21` |
| Erlaubte Peer-IP (Beispiel mit /32) | `192.0.2.21/32` | `192.0.2.20/32` |
| TCP-Port | `48264` | `48264` |

1. Starte dieselbe OpenDAW-Version auf beiden Rechnern. Verbinde die Rechner über ein privates LAN mit direkt erreichbaren physischen IPv4-Schnittstellen. Verwende pro Worker einen Master. Worker verbinden sich direkt mit ihrem Master.
2. Öffne auf beiden Rechnern **Optionen → Cluster...**. Wähle **Master-Host** beziehungsweise **Worker-Host** und betätige **Rolle / Limits bestätigen**. Wähle die jeweilige LAN-Schnittstelle mit ihrer aktuellen Adresse sowie denselben TCP-Port auf beiden Rechnern. Der Standardport ist `47500`.
3. Aktiviere **Cluster aktivieren**, prüfe die Schnittstelle, direkte Route und lokale Firewall und bestätige das entsprechende Kontrollkästchen. Trage möglichst nur die tatsächliche IP des Gegenübers als `/32` ein. Klicke **Einstellungen anwenden**. Starte auf dem Worker **Worker starten**, wenn der Dienst noch nicht läuft.

> **Warnung:** Lass die Firewalls eingeschaltet. Wenn eine Regel erforderlich ist, beschränke sie auf das zuständige Programm, den gewählten TCP-Port, das private Netzprofil und die genaue Partner-IP. Eine Freigabe in der OpenDAW-Allowlist ändert die Betriebssystem-Firewall nicht.

## 2. Gegenseitig authentifizieren und verbinden


1. Öffne auf beiden Seiten **Pairing**. Speichere unter **Eigener Host** mit **Pairing-Datei speichern …** jeweils die öffentliche JSON-Karte. Verwende **SHA-256 kopieren**, um den Fingerabdruck des eigenen Zertifikats über einen unabhängigen vertrauenswürdigen Weg an die Gegenseite zu geben. Lies ihn zum Beispiel direkt am anderen Rechner ab. Die Karte enthält das öffentliche Zertifikat.
2. Öffne auf jedem Host mit **Pairing-Datei öffnen …** die Karte des jeweils anderen Rechners. Prüfe seine tatsächliche Host-LAN-IP und trage den unabhängig erhaltenen SHA-256-Wert ein. Klicke **Zertifikat prüfen**, bestätige den unabhängigen Vergleich und dann **Host vertrauen …** im lokalen Dialog. Wiederhole die Bestätigung auf dem anderen Rechner. Private Schlüssel bleiben auf dem jeweiligen Host.
3. Wechsle zu **Hosts und Jobs**. Wähle den Partner. Wenn seine IP noch blockiert ist, bestätige **Ausgewählte IP zur Allowlist hinzufügen …** bei der richtigen IP. Aktiviere die Verbindung mit **Verbinden**. Warte auf den authentifizierten Verbindungsstatus. Beide Seiten prüfen die Zertifikatsidentität des Gegenübers per gegenseitigem TLS.

## 3. Cluster-Spur und Worker-Masterspur koppeln

![Cluster-Hostspur mit Host-Zuordnung und Live-/Render-Bedienung](../assets/cluster-track.png)

1. Öffne auf dem Master ein Projekt und lege über **Spuren** eine **Cluster-Hostspur** an. Weise im Spurkopf oder Kontextmenü den authentifizierten Worker zu.
2. Wähle im Kontextmenü **Host-Masterspur zur Kopplung anbieten**. Öffne auf dem Worker **Optionen → Cluster... → Hosts und Jobs** und bestätige **Angebotene Host-Masterspur koppeln…**. Wähle die passende vorhandene Spur oder **Neue Worker-Masterspur erstellen**. Kontrolliere auf beiden Seiten, ob die Bindung und Synchronisierung gemeldet werden. Eine TLS-Verbindung allein erstellt diese Zuordnung nicht.
3. Wenn du vom Master aus im Worker arbeiten willst, wähle den Worker im Cluster-Arbeitsbereich. Die Freigabe für Ansicht, Bearbeitung, Projektdateien und kritische Aktionen erfolgt getrennt auf dem Zielhost unter **Remote-Steuerung**. Du kannst die folgenden Arbeitsschritte alternativ direkt am Worker ausführen.

## 4. MIDI abspielen, Remote-Instrument zuweisen und PCM hören

1. Lege unter der gekoppelten Masterspur auf dem Worker eine MIDI-Spur mit einem Clip an. Wenn du die Remote-Ansicht mit Bearbeitungsfreigabe nutzt, überprüfe vor jedem Eingriff den Zielhost. Die Clip-Noten werden auf dem Worker verarbeitet und sein Instrument dort ausgeführt.
2. Scanne oder importiere das Instrument auf dem Worker. Wähle es in dessen Instrumentenfenster und weise es der MIDI-Spur zu. Beim Browsen vom Master aus wähle den Worker in **Instrumente von:** und aktualisiere seinen Katalog. In der QA lagen optional **B102 FS Strings** auf dem Linux-Worker und **A002 ConcertPiano** auf einer lokalen MIDI-Spur auf Windows. Verwende sie nur bei vorhandenen eigenen SoundFonts. [Instrumente und Plugins](07-instrumente-und-plugins.md)
3. Wähle auf der Cluster-Hostspur **Live** und starte den Transport auf dem Master. Prüfe zuerst den Pegel am Worker-Bus, dann den Pegel der Cluster-Spur im Master-Mixer. Dort regelst du den empfangenen PCM-Rückkanal mit Fader, Panorama, Mute und Solo. Der Worker regelt seine internen Spuren und seinen Bus. [Mixer und Automation](08-mixer-und-automation.md)

### Remote-Pluginfenster freigeben

Öffne den VST3-Editor im Remote-Viewer oder über MCP. Der Dialog **Remote-Pluginfenster freigeben** erscheint auf dem Host, auf dem das Plugin läuft. Er zeigt Hostname, verifizierte Host-ID, Plugin, Slot und die angeforderten Rechte zum Ansehen des Pluginbilds und zum Senden von Maus- und Tastatureingaben. Unter **Details** kannst du die vollständige Host-ID und den SHA-256-Fingerabdruck des TLS-Zertifikats prüfen und kopieren.

| Auswahl | Gültigkeit |
| --- | --- |
| **Einmal zulassen** | Für die aktuelle Fensteroperation. Beim nächsten Öffnen ist eine neue Freigabe erforderlich. |
| **Für diese Sitzung zulassen** | Für diese Host-/Plugin-Kombination in der aktuellen authentifizierten Verbindung. |
| **Host + Plugin dauerhaft zulassen** | Für die verifizierte Kombination aus Host-ID, Zertifikat und Plugin-ID, auch nach erneutem Verbindungsaufbau oder Neustart. Bestätige die Auswahl in einem zweiten Schritt. Die Schaltfläche ist verfügbar, wenn die lokale Richtlinie gespeicherte Freigaben erlaubt. |
| **Ablehnen** | Die Fensteroperation endet ohne Freigabe. |

Der Dialog startet mit Fokus auf **Ablehnen**. Wechsle mit Tab oder Umschalt+Tab zwischen den Elementen und betätige die gewählte Schaltfläche mit der Leertaste. Escape lehnt ab. Enter erteilt keine Freigabe.

Der Fenstertitel am Worker und der Remote-Viewer zeigen den aktiven Freigabeumfang. Unter **Optionen → Cluster… → Remote-Plugins** siehst du am ausführenden Host aktive Fensterfreigaben mit Host, Plugin und Slot. Dort kannst du gespeicherte Regeln auswählen und widerrufen. Der Widerruf beendet aktive Freigaben und löscht die Sitzungsfreigaben. Das Schließen des Editors beendet die laufende Fensteroperation. Nach einem Verbindungs- oder Pluginwechsel öffnest du eine neue Operation. Eine neue Zertifikatsidentität benötigt eine neue Freigabe.

Bei einem Windows-Worker können Mausereignisse ein gültiges Pluginfenster im Hintergrund erreichen. Für Tastatureingaben muss der Fokus im freigegebenen Editor liegen. Separate blockierende Dialoge bedienst du am Worker. [Grafische VST3-Steuerung und Fehlerbehebung](16-mcp-server.md#grafische-vst3-steuerung-und-fehlerbehebung)

### Live-Audiostart und Sinus-Instrument

Nach TLS-Authentifizierung und Spurkopplung bereitet der Master sein Audio-Backend und seinen Rendergraphen vor. Der Worker lädt das zugewiesene Instrument, stellt seinen Zustand wieder her und baut einen privaten Rendergraphen für den PCM-Rückkanal. Der Master fordert PCM-Blöcke bereits vor der Wiedergabe an. Sobald die Live-Rückkanäle der aktuellen Verbindung vorgepuffert sind, plant der Master den gemeinsamen Transportstart.

Die erste Frist beträgt acht Sekunden. Wenn für alle noch wartenden Spuren ein aktueller Graphaufbau oder ein bereits bereiter Worker-Graph bestätigt ist, kann dieselbe Anforderung bis zu insgesamt 16 Sekunden ausstehend bleiben. **Stopp**, ein Wechsel der Spurbindung oder ein Verbindungsabbruch kann die wartende Anforderung beenden. Ist sie abgelaufen, kann der PCM-Kanal im Hintergrund wieder bereit werden. Starte die Wiedergabe dann erneut selbst.

Der Master benötigt ein laufendes Ausgabegerät für die hörbare Wiedergabe und seine Audio-Callbacks. Der Worker rendert den Live-Rückkanal mit der vom Master angeforderten Abtastrate in einem separaten Software-Rendergraphen. Für diesen Rückkanal ist kein lokales Windows-Wiedergabegerät erforderlich. Die optionale lokale Worker-Ausgabe hat ihre eigenen Geräteeinstellungen.

Eine Spur mit absichtlich gewähltem **Sinus** spielt einen Sinuston. Prüfe bei einem unerwarteten Sinus die Instrumentenzuweisung und den VST3-Slot auf dem Worker. Kann der Worker einen benötigten Plugin- oder Medienzustand nicht laden, meldet der Live-Pfad den Graphfehler. Während PCM fehlt, bleibt der Rückkanal stumm.

## 5. Speichern, Exportieren und Wiederverbinden

1. Speichere ein verbundenes Projekt auf dem Master mit **Datei → Speichern**. Wähle im zentralen Speicherdialog das Ziel. Warte, bis die beteiligten Hosts den Abschluss melden. Beim erneuten Öffnen warte auf einen gültigen, synchronisierten Worker-Zustand. Sichere die Medien und Instrumente auf den Hosts, auf denen sie verwendet werden.
2. Schalte die Cluster-Spur auf **Rendern**, starte **Rendern** und warte auf den aktuellen Worker-Render. Wiederhole ihn nach Änderungen an den Worker-Daten. Exportiere auf dem Master **Mastermix** in Stereo oder **Einzelspuren (Stems)**. Ein Stem der Cluster-Spur enthält den zugeordneten Worker-Bus, für separat benötigte Worker-Spuren exportiere diese am Worker. [Audioexport](10-audioexport.md)
3. Bei einer Unterbrechung wähle in **Hosts und Jobs** den Worker und **Wiederverbinden**. Falls nötig starte den Worker dort lokal mit **Worker neu starten** neu. Warte auf TLS-Verbindung, Bindung und Synchronisierung. Prüfe den Pegel und setze die Arbeit anschließend fort.

| Meldung oder Beobachtung | Prüfen |
| --- | --- |
| IP blockiert oder keine direkte Route | Ausgewählte physische Schnittstelle, tatsächliche private Peer-IP, Host-Allowlist und TCP-Regeln auf beiden Seiten. |
| Zertifikat oder Fingerabdruck stimmt nicht | Unterbrich das Pairing. Vergleiche den aktuellen SHA-256-Wert unabhängig. Vertraue einer nachweislich erneuerten Identität erst nach erneuter lokaler Bestätigung. |
| Verbunden, aber nicht gekoppelt oder synchronisiert | Rolle, angenommene Spurkopplung, Projektsynchronisierung und Status unter **Hosts und Jobs**. |
| Live-Audiostart läuft oder die Diagnose meldet **clusterAudioStartTimeout** | Prüfe Master-Ausgabegerät, Worker-Verbindung und Bereitschaft der zugehörigen Live-Spur. Im Diagnoseprotokoll der Kategorie **cluster_transport** zeigt **LIVE_AUDIO_START** die Operation, Spur, den Zielhost, die letzte Phase, Startdauer und Frist. Die Kategorie **cluster_dsp** protokolliert den Worker-Graphaufbau und Ressourcenfehler. |
| Keine PCM-Rückgabe | **Live**, laufender Worker, korrekte Instrumentenzuweisung, Worker-Bus und Master-Mix prüfen. |
| Render veraltet oder Job fehlgeschlagen | Worker- und Verbindungsstatus reparieren und neu rendern. Prüfe danach erneut den Exportbereich. |

Der Dialog **Hosts und Jobs** zeigt Verbindungs- und Jobstatus. Unter **Hilfe → Systemdiagnose...** kannst du lokale Gerätedaten und den OpenDAW-Status nachsehen. [Fehlerbehebung](14-fehlerbehebung.md)

[Zurück](10-audioexport.md) · [Inhaltsverzeichnis](README.md) · [Weiter](12-mcp-und-opencode.md) · [English](../en/11-cluster.md)

## Abgenommener WAV-Arbeitsablauf

1. Stelle die Verbindung und die Spurkopplung wieder her. Öffne den gespeicherten Verbund und prüfe Instrumente, Busse und Clips auf den beteiligten Hosts.
2. Schalte jede benötigte Cluster-Spur auf **Rendern**, starte den Auftrag und warte auf einen erfolgreichen Abschluss. Prüfe den Render nach Änderungen an Clips, Routing, Instrumenten oder Automation auf Aktualität.
3. Exportiere am Master den **Mastermix** als **WAV** und prüfe die Datei. Der persönliche Abnahmelauf verwendete genau diese Reihenfolge. Live-PCM dient der Wiedergabe und ersetzt diesen Vorbereitungsschritt nicht.

Beim Neustart darf ein bereits zugelassener Host über die gespeicherte Identität und Verbindung wieder erreichbar werden. Die vollständige Wiederherstellung setzt dieselben freigegebenen Partner und zugängliche Projektmedien voraus. Prüfe nach dem Öffnen den Status der Verbindung sowie Spuren, Instrumente, Clips und MIDI-Noten. Wenn nötig, verwende **Wiederverbinden** und warte auf die Synchronisierung.
