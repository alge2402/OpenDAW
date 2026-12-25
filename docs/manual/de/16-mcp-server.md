# 16 MCP-Server – Einrichtung und Verwaltung

[Zurück](15-referenz.md) · [Inhaltsverzeichnis](README.md) · [Weiter](17-keyboard.md) · [English](../en/16-mcp-server.md)

## Server starten und stoppen

Der MCP-Server verbindet OpenCode und andere Clients mit dem laufenden OpenDAW. **Optionen → MCP-Server** verwaltet den mitgelieferten Worker für **Streamable HTTP**. Den vorhandenen lokalen **stdio**-Worker startet weiterhin der jeweilige Client. Die lokale KI-/MCP-Bridge verbindet beide Transportarten mit der DAW. Die vorhandenen DAW- und Cluster-Freigaben gelten weiter. [MCP und OpenCode](12-mcp-und-opencode.md)

![Aktiver Loopback-Server mit zugelassenen Schreibanfragen im Testprofil](../assets/managed-mcp-settings.png)

1. Öffne **Optionen → MCP-Server** und wähle Betriebsart, Protokoll und Port. Für den ersten Start ist **Lokal** ausgewählt. Der Server bleibt deaktiviert, bis du ihn startest.
2. Generiere ein Token, wenn du Token-Authentifizierung verwendest. Wähle bei HTTPS Zertifikat und Schlüssel. **Zertifikat prüfen** testet diese Dateien bei gestopptem Server und zeigt das Ablaufdatum.
3. Klicke **MCP-Server starten**. **Aktiv** erscheint nach der Prüfung des Listeners und der lokalen Bridge. Kopiere dann die Verbindungsdaten.
4. **Anwenden** speichert die Einstellungen. Bei aktivem Server startet es den verwalteten Worker mit den geänderten Einstellungen neu. Aktualisiere betroffene Clients nach einem Port-, Protokoll- oder Tokenwechsel.
5. **MCP-Server stoppen** schließt den verwalteten Listener und beendet seine Sitzungen. Unabhängig gestartete Worker und die lokale Bridge bleiben verfügbar. **Beim Programmstart starten** wird wirksam, wenn du den Server mit aktivierter Option laufen lässt und OpenDAW beendest. Ein manuell gestoppter Listener bleibt beim nächsten Programmstart aus.

## Betriebsarten und Einstellungen

| Einstellung | Verhalten |
| --- | --- |
| **Lokal** | Bindet an `127.0.0.1`. **Automatisch** wählt HTTP. Jeder lokale Prozess, der den tokenfreien Endpunkt erreicht, kann lesen. Schreiben erfordert eine Freigabe je Operation. |
| **LAN** | Bindet an eine explizit eingetragene private IPv4-Adresse. **Automatisch** wählt HTTPS. HTTP ist ausdrücklich wählbar und erfordert ein Token. HTTP überträgt Token und Daten im Klartext. |
| **Remote** | Bindet an eine explizite private IPv4-Adresse, etwa im VPN. Verlangt HTTPS und ein Token. OpenDAW richtet keine öffentliche Adresse, Routerweiterleitung oder Firewallregel ein. |
| **TCP-Port** | Standard `48160`. Werte von 1 bis 65535 sind möglich. Der Endpunkt lautet immer `/qa/streamable-mcp`. |
| **Client-Hostname** | Optionaler DNS-Name, den der Client benutzt. Ohne Eingabe wird die Bind-Adresse verwendet. Host-Header und Zertifikatsname müssen zum Client-Endpunkt passen. |
| **PEM-Zertifikat / privater PEM-Schlüssel** | Gib dein Zertifikat mit erforderlichen Zwischenzertifikaten und die passende Schlüsseldatei an. Vorhandene Gateway-Dateien kannst du wiederverwenden, wenn sie zum Client-Endpunkt passen. OpenDAW prüft Format, Schlüsselpaar, Name und Gültigkeit. Vertraue der ausstellenden CA im Client und schütze die Schlüsseldatei vor Zugriff durch andere Benutzer. Cluster-Pairing und Gateway-TLS sind getrennte Konfigurationen. |
| **Schreibanfragen zulassen** | Verfügbar für lokales HTTP sowie für HTTPS mit Token. Ohne die Option gilt Lesemodus. Schreibanfragen benötigen zusätzlich eine Freigabe in **Optionen → KI / MCP und Cluster-Vorbereitung**. |

Für einen lokalen Test ohne Zertifikat verwende `http://127.0.0.1:48160/qa/streamable-mcp`. Deaktiviere das Token nur bewusst. Für LAN-HTTP wähle **LAN**, **HTTP**, eine eigene private Adresse und ein Token. Ersetze die Adresse aus `http://LAN-ADDRESS:48160/qa/streamable-mcp` durch die Adresse deines OpenDAW-Rechners. Für LAN-HTTPS oder Remote wähle **Automatisch** oder **HTTPS + Zertifikat**. Das Zertifikat muss die im Client verwendete IP oder den DNS-Namen abdecken.

## Token und OpenCode

**Token generieren** verwendet 32 zufällige Bytes als 64 kleingeschriebene Hexzeichen. Das Eingabefeld ist maskiert. **Anzeigen**, **Verbergen** und **Token kopieren** arbeiten auf ausdrücklichen Klick. Das Token wird nach **Anwenden** oder **MCP-Server starten** durch das neue ersetzt. Laufende Clients müssen ihr Token aktualisieren. Windows schützt den gespeicherten Wert mit DPAPI. Linux verwendet einen benutzereigenen Profilordner mit Modus 0700 und eine Tokendatei mit Modus 0600. Die Einstellungen speichern eine Referenz. Behandle auch Profil-Backups und die Zwischenablage vertraulich.

**Verbindungsdaten kopieren** erstellt die Konfiguration für den aktiven HTTP(S)-Listener. Wähle **OpenCode 2.x** oder **OpenCode 1.x** passend zum installierten Client und verwende die Ausgabe als `opencode.json` im Arbeitsordner. Setze bei Tokenbetrieb `OPENDAW_MCP_HTTP_TOKEN` für den OpenCode-Prozess auf dem Client. Die kopierten Verbindungsdaten enthalten nur den Verweis auf die Variable. Im tokenfreien lokalen Modus entfällt der `headers`-Block. Prüfe den Verbindungsstatus mit **/mcps** in OpenCode 2.x oder mit `opencode mcp list` in 1.x.

Dieses Beispiel für tokenfreies Loopback-HTTP verwendet das Format für 2.x. In 1.x steht der Server direkt unter `mcp`, und das Feld `codemode` entfällt. [OpenCode-Migration von 1.x zu 2.x](https://opencode.ai/docs/migrate-v1/)

```json
{
  "mcp": {
    "servers": {
      "opendaw-local": {
        "type": "remote",
        "url": "http://127.0.0.1:48160/qa/streamable-mcp",
        "oauth": false,
        "codemode": false
      }
    }
  }
}
```

Für HTTP oder HTTPS mit Token ergänze `"headers": {"Authorization": "Bearer {env:OPENDAW_MCP_HTTP_TOKEN}"}`. Für HTTPS ändert sich `url` auf den HTTPS-Endpunkt, etwa `https://daw.example.test:48160/qa/streamable-mcp`. Der Name muss im Zertifikat stehen und am Client auflösbar sein.

**OpenCode-stdio kopieren** verwendet den aktuellen Pfad des mitgelieferten Workers und das IPC-Suffix. Unter Windows endet der Befehl auf `.exe`. Unter Linux kann das Paket zusätzlich seine Bibliothekssuche mitgeben. Verwende auf beiden Systemen dieselbe Benutzersitzung wie OpenDAW und aktiviere die lokale KI-/MCP-Bridge, wenn sie noch aus ist. [Windows-stdio-Beispiel](../reference/opencode-stdio-windows.json) · [Linux-stdio-Beispiel](../reference/opencode-stdio-linux.json) · [HTTPS-Beispiel](../reference/opencode-https-windows.json)

## Lokal über HTTP schreiben

1. Wähle **Optionen → MCP-Server → Lokal** und **HTTP** oder **Automatisch**. Der Standardendpunkt ist `http://127.0.0.1:48160/qa/streamable-mcp`. Aktiviere **Schreibanfragen zulassen** und starte den Server oder klicke **Anwenden**. Lokales HTTP benötigt kein Zertifikat.
2. Öffne **Optionen → KI / MCP und Cluster-Vorbereitung** und wähle **Schreibaktionen einzeln bestätigen**. Ohne Token muss jede Schreibaktion auch im Gruppenmodus separat bestätigt werden. Mit Token kannst du **Aktionsgruppen je Client-Sitzung freigeben** wählen, die Sitzung und zum Beispiel **Spuren / Transport** sowie **MIDI / Clips** markieren und **Für Sitzung freigeben** klicken.
3. Verbinde OpenCode und rufe `get_application_info` auf. Der Dialog zeigt den gemeldeten Clientnamen, die Sitzungskennung für die Auswahl in der DAW, Transport, Authentifizierungsstatus, aktive Gruppen und die Zeit bis zum Ablauf bei Inaktivität. Ein Anzeigename allein belegt keine Programmidentität.
4. Bitte OpenCode, eine MIDI-Spur namens **MCP-Test** zu erstellen. Bei `approval_required` wähle den Eintrag für `create_midi_track` und prüfe Client, Sitzungskennung und Parameter in den Details. Klicke **Ausgewählte Aktion einmal erlauben (60 Sekunden)** oder **Ausgewählte Aktion ablehnen**. Wiederhole eine genehmigte Anfrage innerhalb der Frist in derselben Sitzung mit identischen Parametern, derselben `request_id`, Revision und Bridge-Epoche. Die Spur erscheint im Arranger. Einen MIDI-Clip und Noten kannst du einzeln bestätigen oder über die passende Gruppenfreigabe zulassen.
5. Mit **Nur diese Sitzung widerrufen** entfernst du ihre Gruppen und ausstehenden Einzelentscheidungen. Die nächste Anfrage kann erneut eine Bestätigung benötigen. Beim Trennen, nach Inaktivität und beim Neustart endet die temporäre HTTP-Freigabe. Unter den folgenden Voraussetzungen kann OpenDAW die Gruppen der geprüften Clientidentität bei einer neuen Sitzung automatisch wiederherstellen.

Tokenfreies HTTP ist auf Loopback beschränkt. Halte die zufällige HTTP-Sitzungskennung geheim. Die DAW zeigt eine getrennte Kennung für die Auswahl. Im Tokenbetrieb verlangt der Listener den Bearer-Header bei jeder Anfrage. Datei- und destruktive Operationen unterliegen weiterhin den Ordner-, Zusatzrechte- und Bestätigungsregeln. LAN-HTTP bleibt mit Token lesend.

## Dauerhafte Schreibfreigabe für lokales HTTP

### OpenDAW vorbereiten

Wähle unter **Optionen → MCP-Server** die Betriebsart **Lokal**, das Protokoll **HTTP** und den Port `48160`. Die Adresse ist `127.0.0.1`. Aktiviere **Token-Authentifizierung** und **Schreibanfragen zulassen**. Falls noch kein Token eingerichtet ist, klicke **Token generieren**. Klicke **MCP-Server starten** oder bei laufendem Server **Anwenden**. Warte auf **Aktiv**. Mit **Beim Programmstart starten** kann der Listener beim nächsten Start von OpenDAW wieder verfügbar sein.

Aktiviere unter **Optionen → KI / MCP und Cluster-Vorbereitung** die lokale Bridge und **Schreibfreigaben nach Aktionsgruppen erlauben**. Verwende pro Client einen eigenen Schlüssel und schließe die erste Freigabe innerhalb von 15 Minuten nach der Ausstellung ab.

**Erfasse zuerst den Client-Schlüssel und danach den Bearer-Token.** Die OpenDAW-Schaltflächen ersetzen den Inhalt der Zwischenablage. **HTTP-Client-Schlüssel erstellen** kopiert den geheimen Schlüssel genau einmal. Speichere ihn unmittelbar nach der Übernahme in die Shell im Passwortmanager, bevor du den Token kopierst. **OpenCode mit Client-Schlüssel kopieren** kopiert eine JSON-Konfigurationsvorlage mit Variablenverweisen. Verwende diese Schaltfläche für die optionale Vorlage erst, wenn du beide Zugangsdaten erfasst hast.

### Windows – Schlüssel und Token in PowerShell übernehmen

1. Gib die folgende Zeile ein, **ohne Enter zu drücken**.

   ```powershell
   $env:OPENDAW_MCP_CLIENT_KEY = (Get-Clipboard).Trim()
   ```

   Klicke in OpenDAW unter **Optionen → KI / MCP und Cluster-Vorbereitung** auf **HTTP-Client-Schlüssel erstellen**. Wechsle zurück zu PowerShell, drücke Enter und prüfe das Format.

   ```powershell
   $env:OPENDAW_MCP_CLIENT_KEY -cmatch '^[0-9a-f]{64}$'
   ```

2. Gib in derselben PowerShell diese Zeile ein, wieder **ohne Enter zu drücken**.

   ```powershell
   $env:OPENDAW_MCP_HTTP_TOKEN = (Get-Clipboard).Trim()
   ```

   Klicke in OpenDAW unter **Optionen → MCP-Server** auf **Token kopieren**. Drücke in PowerShell Enter und prüfe das Format.

   ```powershell
   $env:OPENDAW_MCP_HTTP_TOKEN -cmatch '^[0-9a-f]{64}$'
   ```

Beide Prüfungen sollen `True` ergeben. Das bestätigt jeweils das Format. Prüfe die Anmeldung anschließend in OpenCode.

### Linux – Schlüssel und Token in Bash übernehmen

Führe Bash in derselben grafischen Sitzung wie OpenDAW aus. Die Beispiele verwenden `wl-paste` unter Wayland. Verwende unter X11 in beiden Zeilen `xclip -selection clipboard -o` anstelle von `wl-paste --no-newline`. Wenn kein passendes Zwischenablagewerkzeug verfügbar ist, nutze die verdeckte Eingabe unter **Zugangsdaten beim Neustart bereitstellen**.

1. Gib die erste Zeile ein, **ohne Enter zu drücken**. Klicke unter **Optionen → KI / MCP und Cluster-Vorbereitung** auf **HTTP-Client-Schlüssel erstellen**. Drücke in Bash Enter und prüfe das Format mit der zweiten Zeile.

   ```bash
   export OPENDAW_MCP_CLIENT_KEY="$(wl-paste --no-newline)"
   [[ $OPENDAW_MCP_CLIENT_KEY =~ ^[0-9a-f]{64}$ ]] && printf 'OK\n' || printf 'Ungültig\n'
   ```

2. Gib die nächste Zuweisung ein, wieder **ohne Enter zu drücken**. Klicke unter **Optionen → MCP-Server** auf **Token kopieren**. Drücke in Bash Enter und prüfe das Format.

   ```bash
   export OPENDAW_MCP_HTTP_TOKEN="$(wl-paste --no-newline)"
   [[ $OPENDAW_MCP_HTTP_TOKEN =~ ^[0-9a-f]{64}$ ]] && printf 'OK\n' || printf 'Ungültig\n'
   ```

`OK` bestätigt jeweils das Format. Prüfe die Anmeldung anschließend in OpenCode.

### OpenCode 2.4.3 konfigurieren und verbinden

Ergänze in `opencode.json` oder `opencode.jsonc` im OpenCode-Arbeitsordner den Eintrag `opendaw-local` unter `mcp.servers`. Wenn `mcp` oder `servers` schon vorhanden ist, verwende den vorhandenen Abschnitt und erhalte die übrigen OpenCode-Einträge. Der Eintrag braucht beide Header mit den gezeigten Variablenverweisen.

```json
{
  "mcp": {
    "servers": {
      "opendaw-local": {
        "type": "remote",
        "url": "http://127.0.0.1:48160/qa/streamable-mcp",
        "oauth": false,
        "headers": {
          "Authorization": "Bearer {env:OPENDAW_MCP_HTTP_TOKEN}",
          "X-OpenDAW-Client-Key": "{env:OPENDAW_MCP_CLIENT_KEY}"
        }
      }
    }
  }
}
```

Der Bearer-Token authentifiziert den Zugriff auf den Listener. Der Client-Schlüssel weist OpenDAW die Identität für die Dauerfreigabe nach. [OpenCode-Dokumentation zu MCP-Servern](https://opencode.ai/docs/mcp-servers/)

Führe im OpenCode-Arbeitsordner in derselben PowerShell- oder Bash-Sitzung, in der beide Variablen gesetzt wurden, diese Befehle aus. So kann der neu gestartete OpenCode-Dienst die Variablen aus der Shell übernehmen.

```
opencode service stop
opencode
```

Öffne in OpenCode `/mcps`. Der erwartete Status lautet **`opendaw-local Connected`**. Die Anzeige bestätigt die MCP-Verbindung. Für dauerhaften Schreibzugriff erteile und teste jetzt die Freigabe.

### Client dauerhaft zum Schreiben freigeben

1. Rufe in OpenCode `get_application_info` auf.
2. Öffne in OpenDAW **Optionen → KI / MCP und Cluster-Vorbereitung** und wähle unter **Aktuelle MCP-Client-Sitzung auswählen** die verbundene **HTTP Loopback**-Sitzung. Prüfe Transport, Authentifizierung und öffentliche Clientkennung.
3. Aktiviere die gewünschten Aktionsgruppen, etwa **Spuren / Transport** sowie **MIDI / Clips** für einen MIDI-Test. Setze weitere Gruppen oder Zusatzrechte einzeln.
4. Klicke **Dauerhaft für diesen Client freigeben**. Prüfe Clientkennung, Gruppen, Zusatzrechte und Ordner im Dialog und bestätige ausdrücklich.
5. Rufe `get_application_info` erneut auf. Bitte OpenCode anschließend in einem Testprojekt, eine MIDI-Spur namens **MCP-Test** zu erstellen. Prüfe, ob sie im Arranger erscheint.

Unter **Gespeicherten STDIO- oder HTTP-Client auswählen** kannst du bestehende Freigaben auch ohne aktive Sitzung mit **Dauerhafte Freigabe bearbeiten** oder **Dauerhafte HTTP-Freigabe widerrufen** verwalten. Änderungen gelten für bestehende und neue Sitzungen. Nach Widerruf braucht der Client einen neu ausgestellten Schlüssel und eine neue Freigabe.

### Zugangsdaten beim Neustart bereitstellen

Bewahre beide Werte in getrennten Einträgen eines Passwortmanagers auf. Halte die Werte aus Handbuch, Testprotokollen, JSON-Konfigurationen, Shell-Profilen und dem Befehlsverlauf fern. Leere nach der Übernahme die Zwischenablage und entferne die Einträge aus einem eventuell aktivierten Zwischenablageverlauf.

Mit demselben Client-Schlüssel und unverändertem Server-Token kann OpenDAW die gespeicherten Gruppen für eine neue Sitzung wieder anwenden. Verwende dazu dasselbe OpenDAW-Benutzerprofil. Nach einer Tokenrotation benötigst du das neue Token, einen neuen Schlüssel je Client und eine erneute Freigabe.

**Windows.** Wenn du eine neue PowerShell öffnest, füge die gespeicherten Werte nacheinander an den verdeckten Eingabeaufforderungen ein. Die Befehle setzen die Variablen für diese PowerShell und ihre Kindprozesse.

```powershell
$env:OPENDAW_MCP_CLIENT_KEY = ([System.Net.NetworkCredential]::new('', (Read-Host 'OpenDAW-Client-Schlüssel' -AsSecureString))).Password.Trim()
$env:OPENDAW_MCP_HTTP_TOKEN = ([System.Net.NetworkCredential]::new('', (Read-Host 'OpenDAW-Bearer-Token' -AsSecureString))).Password.Trim()
```

**Linux.** Wenn du eine neue Bash öffnest, füge die gespeicherten Werte nacheinander an den verdeckten Eingabeaufforderungen ein. `export` übergibt die Variablen an Kindprozesse dieser Bash. Du kannst dieselben Befehle bei der Ersteinrichtung verwenden, indem du den Client-Schlüssel vor dem Kopieren des Tokens einfügst.

```bash
IFS= read -rs -p 'OpenDAW-Client-Schlüssel: ' OPENDAW_MCP_CLIENT_KEY
printf '\n'
IFS= read -rs -p 'OpenDAW-Bearer-Token: ' OPENDAW_MCP_HTTP_TOKEN
printf '\n'
export OPENDAW_MCP_CLIENT_KEY OPENDAW_MCP_HTTP_TOKEN
```

Prüfe die Formate wie oben. Führe für den Neustart `opencode service stop` und dann `opencode` aus derselben Shell aus. Prüfe die Verbindung unter `/mcps`.

Zur dauerhaften Freigabe gehören die gewählten Aktionsgruppen und Zusatzfunktionen. Externe Dateizugriffe und destruktive Operationen haben eigene Schalter. Dateiaktionen bleiben auf erlaubte Verzeichnisse begrenzt und benötigen die passenden Rechte für Speichern, Export, Erstellen oder Überschreiben. Zum Überschreiben brauchst du zusätzlich zum Recht für vorhandene Projektdateien die destruktive Freigabe. Kritische Einzelaktionen benötigen weiterhin die Freigabe der konkreten Anfrage. Tokenfreies HTTP unterstützt Einzelbestätigungen. Die neue Dauerfreigabe gilt ausschließlich für lokales HTTP mit Token und Schreiboption. Für HTTPS, LAN und stdio gelten die jeweiligen Transportfreigaben.

## KI-/MCP-Freigaben speichern und prüfen

Öffne **Optionen → KI / MCP und Cluster-Vorbereitung**. In **Allgemeine Einstellungen** legst du fest, ob die lokale Bridge läuft, welcher Schreibmodus zur Verfügung steht und welche Ordner und Dateioperationen der Bridge grundsätzlich zur Verfügung stehen. **Schreibfreigaben nach Aktionsgruppen erlauben** wählt den Gruppenmodus. Der Schalter allein erteilt keiner Sitzung und keinem Host eine Freigabe. **Einstellungen und Freigabe speichern** speichert die allgemeinen Einstellungen im lokalen OpenDAW-Profil. Sie gelten beim nächsten Öffnen des Fensters und nach dem Neustart.

**Gekoppelten Cluster beim Start verbinden** startet beim nächsten Öffnen von OpenDAW die bereits aktivierte Cluster-Konfiguration. Der Cluster verwendet seine vorhandene Kopplung und TLS-Authentifizierung. **Clusterprojekt beim Start wiederherstellen** steuert die Wiederherstellung des letzten gespeicherten Clusterzustands auf dem Master. Den Start des HTTP(S)-Listeners steuerst du separat unter **Optionen → MCP-Server**. Bei stdio startet der Client den Worker.

1. Stelle eine Verbindung her und rufe beispielsweise `get_application_info` auf, damit die Sitzung in OpenDAW erscheint. Wähle die aktuelle Client-Sitzung oder einen gekoppelten Host aus. Die Auswahl lädt die Rechte des jeweiligen Ziels. Die Statuszeile zeigt, welche Schreibfreigabe aktuell wirksam ist. Die Auswahl beginnt beim nächsten Öffnen des Dialogs leer.
2. Wähle für eine Client-Sitzung **Nur Lesen**, **Musikbearbeitung**, **Produktion**, **Benutzerdefiniert** oder **Aktionsgruppen mit Einzelbestätigung**. Die Gruppen umfassen Spuren und Transport, MIDI und Clips, Mixer und Automation, Instrumente und Plugins, Cluster, Projekte und Dateien sowie die Bearbeitung von Instrumenten und SoundFonts. Im benutzerdefinierten Profil kannst du zusätzlich Effekte, Audioexport, Projekt speichern, neue Dateien und das Überschreiben erlaubter Projektdateien einzeln wählen. Produktion enthält Effekte, Export und Speichern, und die beiden Dateirechte bleiben gesonderte Optionen. Bei Dateivorgängen gelten weiterhin der Ordnerumfang und die Prüfungen für kritische Aktionen.
3. Verwende **Für Sitzung freigeben** für eine temporäre Freigabe. Sie gilt für die ausgewählte Sitzung. Für eine dauerhafte Clientfreigabe wähle **Einstellungen und Freigabe speichern** bei verifizierter lokaler Programmidentität. Die Freigabe wird einer passenden Sitzung beim nächsten Zugriff wieder zugeordnet. Ein aktualisiertes Client- oder Worker-Programm kann eine neue Freigabe benötigen. Hostfreigaben speichern die Aktionsgruppen für die beim Speichern authentifizierte TLS-Identität. Ein erreichbarer Host mit geändertem Fingerabdruck braucht eine neu überprüfte Freigabe.
4. Prüfe die Rückmeldung unter **Dauerhaft gespeicherte Freigaben**. Ohne Auswahl meldet OpenDAW, welche allgemeinen Einstellungen gespeichert wurden und welche Identität für eine dauerhafte Freigabe erforderlich ist. Für lokales HTTP mit Token stehen die separaten Bedienelemente für gespeicherte HTTP-Clients zur Verfügung.
5. Mit **Nur diese Sitzung widerrufen** entfernst du ihre aktuelle Freigabe. Eine vorhandene dauerhafte Freigabe kann bei einer neuen Sitzung erneut greifen. **Ausgewählten Client widerrufen** entfernt auch die dauerhafte Freigabe der identifizierten Anwendung. **Hostfreigabe widerrufen** entfernt die ausgewählte gespeicherte MCP-Hostfreigabe. **Gespeicherte und aktuelle Freigaben widerrufen** entfernt alle MCP-Freigaben, trennt die Cluster-Steuerverbindungen und setzt Schreibmodus, Dateioptionen und Cluster-Startoptionen zurück.

### Temporäre Sitzung und Zugriffsping

Unter **Optionen → KI / MCP und Cluster-Vorbereitung** stellst du **MCP-Sitzung bei Inaktivität beenden (Min.)** auf **1 bis 60 Minuten**. Der Standard für neue und ältere Einstellungen ist **5 Minuten**. Die Auswahl wirkt sofort. **Einstellungen und Freigabe speichern** speichert sie für den nächsten Start.

Die Frist gilt für HTTP(S) und lokale Clients ohne verifiziertes Freigabeprofil. MCP-Werkzeugaufrufe der Sitzung setzen den Countdown zurück. Nach Ablauf verfallen die temporären Rechte und zugehörigen Einzelentscheidungen. Eine bestätigte einzelne Schreibaktion ist weiterhin 60 Sekunden gültig. Ein aktiver lokaler Client mit verifizierter Identität und zugeordnetem Freigabeprofil ist vom Inaktivitätslimit ausgenommen.

Bitte die KI ausdrücklich um einen Zugriffsping. Das MCP-Werkzeug `mcp_access_ping` nimmt leere Argumente `{}` entgegen und öffnet **KI / MCP und Cluster-Vorbereitung**. Bei aktiver AI Bridge wird die anfragende Sitzung ausgewählt. Die Rechte erteilst du selbst im Dialog. Läuft OpenDAW mit deaktivierter AI Bridge, kann der lokale STDIO-Worker des gleichen Betriebssystembenutzers den Dialog trotzdem öffnen. Aktiviere die Bridge und wiederhole den Aufruf, damit die Sitzung erscheint. HTTP(S) benötigt die aktive Bridge und die normalen Zugangsbedingungen. Der JSON-RPC-Ping bleibt ein Verbindungstest. Verwende den Zugriffsping gezielt für die Freigabe.

### Dauerhafte Freigabe über STDIO

Eine STDIO-Sitzung gehört zum laufenden Worker. Beim Neustart ändern sich PID und Sitzungskennung. OpenDAW erkennt den freigegebenen Client anhand eines separat ausgestellten STDIO-Schlüssels wieder. Der angezeigte MCP-Clientname dient der Orientierung. Der Schlüssel beweist Besitz. Jeder Prozess mit dem Schlüssel und Zugang zur lokalen Bridge kann die Freigabe nutzen. Verwende einen eigenen Schlüssel je Client.

1. Aktiviere unter **Optionen → KI / MCP und Cluster-Vorbereitung** die lokale Bridge und **Schreibfreigaben nach Aktionsgruppen erlauben**.
2. Klicke **STDIO-Client-Schlüssel erstellen**. Sichere den einmalig kopierten Wert im Passwortmanager und übergib ihn vor dem Worker-Start als `OPENDAW_MCP_STDIO_CLIENT_KEY` an dessen Prozessumgebung. HTTP- und STDIO-Schlüssel werden separat ausgestellt.
3. Starte den mitgelieferten Worker über deinen Client. Verwende unter Windows `OpenDAW-MCP-Server.exe` und unter Linux `OpenDAW-MCP-Server`. Behalte ein gegebenenfalls eingerichtetes IPC-Suffix bei. Rufe `get_application_info` auf.
4. Wähle die verbundene **STDIO**-Sitzung. Der Dialog zeigt Clientname, Transport, PID, Sitzung, Verifizierungsstatus, öffentliche Clientkennung, aktuelle und gespeicherte Gruppen sowie die letzte erfolgreiche Schlüsselauthentifizierung.
5. Wähle die gewünschten Gruppen. Klicke **Dauerhaft für diesen Client freigeben** und bestätige den Umfang ausdrücklich. Schließe die erste Freigabe binnen 15 Minuten nach der Ausstellung ab. Teste in einem Testprojekt einen Leseaufruf und eine freigegebene Änderung, etwa `create_midi_track` mit **Spuren / Transport**.
6. Starte den Worker mit demselben Schlüssel neu. `get_application_info` sollte dieselbe `stdio_client_id` bei einer neuen `session_id` zeigen. Wiederhole die freigegebene Schreibaktion.

**Windows.** Verwende eine verdeckte Eingabe, wenn der vertrauenswürdige Starter die Umgebung dieser PowerShell erbt.

```powershell
$env:OPENDAW_MCP_STDIO_CLIENT_KEY = ([System.Net.NetworkCredential]::new('', (Read-Host 'OpenDAW-STDIO-Client-Schlüssel' -AsSecureString))).Password.Trim()
```

**Linux.** Übergib den Schlüssel aus der Bash desselben Benutzers an den vertrauenswürdigen Starter.

```bash
IFS= read -rs -p 'OpenDAW-STDIO-Client-Schlüssel: ' OPENDAW_MCP_STDIO_CLIENT_KEY
printf '\n'
export OPENDAW_MCP_STDIO_CLIENT_KEY
```

Halte den Wert aus Konfigurationen, Skripten, Befehlsargumenten, Chatverläufen und Logs fern. Leere danach die Zwischenablage und bei Bedarf deren Verlauf. OpenDAW speichert den Verifikator und die Gruppen im lokalen Profil. Windows schützt den Speicher mit DPAPI. Unter Linux haben der Profilordner Modus `0700` und der Speicher Modus `0600`.

**ChatGPT Desktop.** Öffne **Settings → MCP servers** in der lokalen Desktop-Umgebung. Bearbeite den bestehenden Eintrag `opendaw` oder füge einen STDIO-Server dieses Namens hinzu. Verwende den Worker aus demselben Paket wie die gestartete OpenDAW-Anwendung. Passe bei einer neuen Installation den Befehl und ein eingetragenes Arbeitsverzeichnis gemeinsam an. Der gemeinsame lokale `config.toml`-Eintrag kann eine Umgebungsvariable für die bestehende Dauerfreigabe weitergeben.

```toml
[mcp_servers.opendaw]
command = 'X:/OpenDAW-QA\OpenDAW-MCP-Server.exe'
env_vars = ["OPENDAW_MCP_STDIO_CLIENT_KEY"]
```

Passe den Pfad an und starte den lokalen Codex-Host mit dem Schlüssel in seiner Umgebung. Die vorhandene STDIO-Konfiguration funktioniert weiterhin ohne Schlüssel. Falls dein Startweg keinen Schlüssel sicher übergeben kann, verwende eine temporäre Freigabe oder das oben geprüfte HTTP-Verfahren mit OpenCode. [Offizielle Dokumentation für lokale MCP-Server](https://learn.chatgpt.com/docs/extend/mcp?surface=cli)

Öffne nach einer Änderung eine neue lokale Chat-Sitzung, damit der Client den Worker neu startet und dessen Tools lädt. Im vollständigen OpenDAW-Katalog stehen 461 Werkzeuge bereit. Direkte MCP-Clients folgen in `tools/list` jedem `nextCursor`. Auf die Kontakt- und VST3-Einträge folgen die [Multicore-DSP-Werkzeuge](../reference/mcp-dsp.md). `get_application_info` meldet die Werkzeugzahl der laufenden DAW. Prüfe die tatsächlich registrierte Funktion im Chat zusätzlich mit `kontakt8_search_instruments`. Falls du im Client eine explizite Werkzeugauswahl eingerichtet hast, prüfe, ob sie den Aufruf enthält. Der Kontakt-Ladeauftrag benötigt beide Instrumentgruppen und den freigegebenen Library-Ordner. Ein abgelaufener STDIO-Schlüssel verhindert Schreibaufrufe. Entferne ihn für eine temporäre Sitzungsfreigabe oder erneuere die Dauerfreigabe mit einem neu ausgestellten Schlüssel. [Kontakt-8-Ablauf mit Lua-Bedienschritt](12-mcp-und-opencode.md#5-kontakt-8-mit-mcp-vorbereiten-und-laden) · [OpenAI-Dokumentation zur Werkzeugauswahl](https://learn.chatgpt.com/docs/extend/mcp)

**Dot über Desktop Commander.** Der getestete Terminal-Zugriff kann den lokalen Worker starten und MCP-Aufrufe ausführen. Die Terminal-Schnittstelle übergibt keine überprüfbare Dot- oder Unterhaltungskennung. Beim gemeinsamen Dienst verwendest du **Für Sitzung freigeben** oder eine Einzelbestätigung. Eine dauerhafte Zuordnung zu Dot über diesen Zugriff ist offen. Sie setzt einen vertrauenswürdigen Starter voraus, der einen getrennten Schlüssel ausschließlich an den Worker des berechtigten Aufrufers weitergibt. [Desktop Commander – Terminalfunktionen](https://desktopcommander.app/help/getting-started/what-is-desktop-commander#what-it-can-do)

**Bearbeiten und widerrufen.** Wähle unter **Gespeicherten STDIO- oder HTTP-Client auswählen** die öffentliche Kennung. Mit **Dauerhafte Freigabe bearbeiten** und ausdrücklicher Bestätigung änderst du Gruppen und Zusatzrechte. **Dauerhafte Freigabe widerrufen** wirkt auf laufende und neue Sitzungen. Nach Widerruf braucht der Client einen neu ausgestellten Schlüssel. Bei `stdio_credential_state` mit `unknown`, `revoked` oder `expired` prüfe die Schlüsselübergabe und stelle bei Bedarf einen neuen Schlüssel aus. `transport_read_only: true` weist auf einen lesenden Worker hin, etwa mit `OPENDAW_MCP_READ_ONLY=1`.

Externe Dateien müssen sowohl in einem allgemein freigegebenen Ordner als auch im bestätigten Ordnerumfang des Clients liegen. Erstellen, Speichern, Export und Überschreiben erfordern die jeweiligen Zusatzrechte. Kritische Datei- und destruktive Operationen brauchen zusätzlich eine Einzelbestätigung.

## Statussymbol und Fehlersuche

![Grünes MCP-Statussymbol bei aktivem Listener](../assets/managed-mcp-indicator.png)

Das Symbol unten rechts ist grau, wenn der Server aus ist. Gelb/Orange steht für Start oder Stopp, Grün für den aktiven Listener und Rot für einen Fehler. Ein Klick zeigt den Status und bietet Start/Stopp, Einstellungen, Verbindungsdaten, Details und Fehlerdiagnose an.

| Meldung oder Beobachtung | Prüfen |
| --- | --- |
| **Failed to get tools** | Prüfe Endpunkt, **Aktiv**, den Verbindungsstatus im Client und bei OpenCode 2.x über HTTP(S) `protocol: "legacy"`. |
| **401 Unauthorized** | Prüfe Bearer-Token und Client-Schlüssel im OpenCode-Prozess sowie die Zuordnung zu `Authorization` und `X-OpenDAW-Client-Key`. Nach einer Tokenrotation müssen die Zugangsdaten aktualisiert und OpenCode neu gestartet werden. Ein ungültiger Client-Schlüssel kann sich auch erst bei der Schreibfreigabe zeigen. |
| **HTTP 400 bei einfacher GET-Anfrage** | Eine Einzelanfrage kann als unvollständige MCP-Anfrage abgewiesen werden. Prüfe die initialisierte Verbindung unter `/mcps`. |
| **`No MCP servers configured`** | Prüfe Arbeitsordner, Konfigurationsdatei und `mcp.servers.opendaw-local`. Setze beide Variablen und starte den Dienst über `opencode service stop` und `opencode` aus derselben Shell neu. |
| **Client-Schlüssel ergibt `False` oder `Ungültig`** | Die Zwischenablage enthält möglicherweise die JSON-Vorlage oder den Bearer-Token. Lade den gespeicherten Schlüssel oder erstelle bei Verlust einen neuen über **HTTP-Client-Schlüssel erstellen**. |
| **`ECONNREFUSED`** | Prüfe, ob der Listener unter **Optionen → MCP-Server** als **Aktiv** angezeigt wird und ob Adresse und Port mit der URL in OpenCode übereinstimmen. |
| **Dauerhafte Freigabe nicht verfügbar** | Rufe `get_application_info` auf und prüfe, ob die aktuelle verbundene HTTP-Sitzung ausgewählt ist. Prüfe außerdem Gruppenmodus, Token-Authentifizierung, Schreiboption und Zuordnung zum ausgestellten Client-Schlüssel. |
| **TLS-Zertifikatfehler** | Prüfe Ablaufdatum, Hostname/IP, PEM-Kette und CA-Vertrauen auf dem Client. |
| **Port bereits belegt** | Wähle einen freien Port und kopiere die Konfiguration neu. Ein anderer Listener läuft unabhängig weiter. |
| **Worker startet nicht** | Prüfe **Fehlerdiagnose anzeigen**, den mitgelieferten Worker neben der Anwendung und die Meldung zur lokalen IPC. |
| **MCP-Verbindung wird getrennt** | Prüfe Status, Netzwerk und einen möglichen Neustart des Workers. Erstelle alte Sitzungen nach einem Neustart neu. |
| **Token ungültig** | 64 kleingeschriebene Hexzeichen ohne Leerzeichen eingeben oder generieren. |
| **Server erreichbar, aber `tools/list` schlägt fehl** | Prüfe `initialize`, `notifications/initialized`, die aktuelle Sitzungs-ID und beim Client den Protokollmodus. Für Werkzeugaufrufe prüfe zusätzlich KI-/MCP-Bridge und DAW-Freigaben. |
| **Ein neues Werkzeug ist im Desktop-Chat keine Funktion** | Prüfe den Pfad des im Client konfigurierten Workers, die vollständige paginierte Liste und eine gegebenenfalls eingerichtete Werkzeugauswahl. Verwende eine neue lokale Chat-Sitzung nach dem Pfadwechsel. |
| **Freigabe fehlt nach dem Öffnen oder Neustart** | Prüfe die Rückmeldung nach dem Speichern und wähle den verbundenen Client oder den Host erneut. Eine neue Sitzung erhält nur eine zur geprüften Identität passende Dauerfreigabe. Prüfe bei einem Speicherfehler den angezeigten Grund und ob das lokale Profil beschreibbar ist. |
| **HTTP-Client unbekannt, abgelaufen oder nach Tokenwechsel ungültig** | Prüfe `X-OpenDAW-Client-Key`, die Clientkennung und das laufende OpenCode-Profil. Bei abgelaufenem oder widerrufenem Schlüssel und nach einer Tokenrotation erstelle einen neuen Schlüssel und bestätige die Gruppen erneut. |
| **`transport_read_only: true`** | Prüfe **Schreibanfragen zulassen** und verbinde die HTTP-Sitzung nach einer Änderung neu. LAN-HTTP bietet nur Lesezugriff. |
| **`write_authorized: false`** | Bei tokenfreiem HTTP ist das der normale Zustand. Genehmige bei `approval_required` die konkrete Aktion. Bei HTTP mit Token prüfe im Gruppenmodus die Freigabe der aktuellen Sitzung und ihrer Aktionsgruppe. |

## VST3-Presetfreigaben und Sitzungswechsel

Die Katalog- und Zustandsabfragen sind lesend. Bei Presetdateien muss der Ordner unter **KI / MCP** für Dateizugriff freigegeben sein. Der Ordnerumfang eines Clients mit dauerhafter Schlüsselfreigabe muss die Quelle einschließen. Die Suche läuft im Hintergrund. Ein Dateitoken gilt bis zu 90 Sekunden und bezeichnet die geprüften Bytes. Beim Laden wird die aktuelle Ordnerfreigabe erneut geprüft.

Die Zuordnung braucht **Instrumente / Plugins**. Programm- und Dateipresetwechsel brauchen zusätzlich **Instrumente und SoundFonts bearbeiten**, bei Dateien auch **Projekte und Dateien**. Je nach Freigabemodus muss der Datei-Ladeaufruf einzeln bestätigt werden. Jede Schreiboperation prüft gültige Projektrevision, Bridge-Epoche und Auftragskennung. Temporäre Aufträge bleiben an ihre Sitzung gebunden. Ein vorbereiteter Kontakt-8-Auftrag kann innerhalb von fünf Minuten von derselben dauerhaft geprüften Clientidentität fortgesetzt werden. Spur, Plugin-Instanz, Projektrevision, Bridge-Epoche und Freigaben müssen noch gültig sein. Bei `kontakt_operation_unavailable` prüfe diese Voraussetzungen und bereite den Auftrag bei Bedarf neu vor.

[Programme und Presetdateien laden](12-mcp-und-opencode.md#6-vst3-instrumente-und-presets-per-mcp)

## Grafische VST3-Steuerung und Fehlerbehebung

Für das Öffnen und Bedienen sind eine schreibberechtigte MCP-Sitzung, die Gruppe **Instrumente / Plugins** und bei aktiven Profilen die Freigabe für **Effekte und Pluginparameter** erforderlich. Im Einzelbestätigungsmodus gelten die lokalen Bestätigungen für die jeweiligen Schreibaufrufe. Das separate Editorfenster wird auf dem Zielhost freigegeben. Die Fensteroperation gehört zur ursprünglichen MCP-Sitzung und Projektsitzung. Bei einem Cluster-Aufruf gelten außerdem die Worker-Freigaben und die authentifizierte TLS-Verbindung. Nach Widerruf, Verbindungsabbruch, Zielwechsel oder Schließen des Editors ist eine neue Fensterfreigabe erforderlich.

`plugin_remote_window_get_frame` liefert einen MCP-Bildblock vom Typ `image` mit `mimeType: image/jpeg`. Ein JPEG ist auf 64 KiB und 1200 × 900 Bildpixel begrenzt. `width` und `height` sind die logischen Editorabmessungen. Rechne eine Bildposition mit `x = Bild-X × width / image_width` und analog für `y` um. `frame_id` und Eingabesequenzen sind Dezimalstrings. Mit `after_frame_id` fragst du neuere Frames ab. Bei `frame_unchanged` lässt sich dieselbe Abfrage später wiederholen.

`plugin_remote_window_input` unterstützt `move`, `down`, `up`, `wheel`, `key_down`, `key_up` und `release`. Gib bei Zeigeraktionen `x` und `y`, beim Klick zusätzlich die Taste (links 1, rechts 2, Mitte 3) an. Verwende bei Tastaturaktionen den expliziten Tastencode zwischen 1 und 255. `queued` bestätigt die Annahme. Gleiche die zurückgegebene Sequenz mit `delivered_input_sequence` bei `input_status: delivered` ab. Ein Frame mit passender `input_sequence` wurde nach der Zustellung aufgenommen. Die Wirkung prüfst du im Plugin. Bei `input_pending` warte auf den Status. Bei `input_unconfirmed` öffne das Fenster neu und prüfe dessen Zustand vor einem weiteren Versuch.

Unter Windows adressieren Mausereignisse das freigegebene Fenster oder seine sichtbaren, aktiven Unterfenster im selben Prozess. Der Client oder der Cluster-Viewer darf im Vordergrund bleiben. Einzelne Plugins können nach einem Klick selbst den Fokus anfordern. Tastatureingaben brauchen den Fokus im freigegebenen Editor auf dem Zielhost. Windows Graphics Capture liefert die Bilder. Editoren, die die globale Cursorposition für das Mausrad verwenden, können gezieltes Scrollen ablehnen. Linux unterstützt X11 oder XWayland mit XComposite. Dort gelten weiterhin die Fokusanforderungen des nativen Backends.

Bei `window_input_rejected` enthält `reason` die konkrete Ursache. Nach der asynchronen Übergabe an einen Worker zeigt `plugin_remote_window_frame_info` eine Ablehnung als `input_status: rejected` mit `input_reason`. `delivered_input_sequence` bezeichnet weiterhin die zuletzt zugestellte Eingabe.

| Meldung | Prüfung |
| --- | --- |
| `target_window_not_focused` | Aktiviere den freigegebenen Editor für Tastaturaktionen auf dem Zielhost. |
| `modal_dialog_blocking` | Beende den blockierenden Dialog, das Menü oder einen laufenden lokalen Fensterzugriff am Zielhost. |
| `window_handle_invalid`, `window_closed`, `window_not_authorized` | Prüfe Instanz und Freigabe am Zielhost. Öffne eine neue Fensteroperation, falls Fenster oder Berechtigung gewechselt haben. |
| `host_session_mismatch` | Prüfe die authentifizierte Verbindung und Host-Auswahl. Öffne die Fensteroperation erneut auf dem richtigen Host. |
| `stale_frame`, `frame_unavailable` | Hole ein aktuelles Bild und prüfe die Koordinaten erneut. |
| `input_queue_full`, `input_pending` | Prüfe zuerst die Eingabesequenz und den aktuellen Frame. Entscheide danach, ob die Eingabe weiterhin nötig ist. |
| `native_input_rejected` | Prüfe die Unterstützung der Eingabeart im Plugin. Bei Problemen mit dem Mausrad oder globalen Tastenkombinationen nutze die Parametersteuerung oder die lokale Bedienung. |

Kann ein Client den MCP-Bildblock nicht auswerten, nutze einen Client, der `ImageContent` dekodiert, oder den eingebauten Remote-Editor. Mit `plugin_remote_window_frame_info` lassen sich Abmessungen und Sequenzen prüfen. Diese Metadaten belegen keinen visuellen Ende-zu-Ende-Erfolg in ChatGPT Desktop.

[Zurück](15-referenz.md) · [Inhaltsverzeichnis](README.md) · [Weiter](17-keyboard.md) · [English](../en/16-mcp-server.md)
