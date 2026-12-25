# OpenDAW 1.0.0 auf 1.0.1 aktualisieren

Prüfe den Hash des heruntergeladenen Pakets anhand der veröffentlichten `SHA256SUMS.txt`. Speichere offene Songs und SoundFont-Bearbeitungsprojekte und lass laufende Aufnahmen und Renderaufträge fertig werden.

Der Installer zeigt laufende Prozesse aus dem erkannten Installationspfad an und fragt einmal vor der Abschaltung. Er wartet auf die Hauptanwendung und aktive Berechnungen. Die neue Anwendung gibt den Installationspfad erst frei, wenn offene Änderungen gespeichert und laufende Arbeiten abgeschlossen sind. Bei der älteren 1.0.0-Anwendung öffnet die Schließanforderung gegebenenfalls deren gewohnten Dialog.

Zum Paket gehören `OpenDAW`, `OpenDAW-MCP-Server`, `OpenDAWPluginScanner`, `OpenDAW-Cluster-Worker` und `OpenDAW-Cluster-Compute`. Scan und Plugin-Preflight verwenden denselben Scanner. Cluster-Host, integrierter Worker und lokale Audioanalyse laufen in der Hauptanwendung. Der Updater sperrt neue Starts aus dem konkreten Installationsordner bis zum Abschluss. Externe MCP-Clients und andere Installationsordner bleiben verfügbar.

## Windows x64

Starte `OpenDAW-1.0.0-to-1.0.1-Windows-x64-Update.exe` im Benutzerkonto der bestehenden Installation. Das unsignierte Update verwendet den Installationspfad des per NSIS registrierten Pakets, überprüft die Version und aktualisiert geprüfte Programmdateien. Nach Abschluss kannst du OpenDAW direkt starten. Das Protokoll liegt unter `%LOCALAPPDATA%\OpenDAW\Updates`.

Hotfix 2 verarbeitet auch temporäre NSIS-Pfade mit Windows-8.3-Namen. Für eine separate 1.0.0-Kopie kann der NSIS-Parameter `/D=` als letztes Argument einen absoluten Zielordner angeben. Der Updater prüft Version, Dateien und Prüfsummen dieser Kopie. Nur ein Update des registrierten Pfades aktualisiert dessen Registry-Eintrag.

Die Vollinstallation nutzt beim Aktualisieren oder erneuten Installieren im registrierten Installationsordner dieselbe Abschaltung. Ein ausdrücklich autorisierter unbeaufsichtigter Aufruf verwendet `/S /CLOSEOPENDAW`. Ein älterer eigenständiger Windows-Cluster-Worker ohne erreichbare Schließschnittstelle kann den Installer anhalten. Der Fehler nennt die PID, damit ein noch laufender Worker über seine Konsole oder Dienststeuerung geordnet beendet werden kann.

Bei Fehlern stellt das Skript bereits ersetzte Dateien aus der transaktionsbezogenen Sicherung wieder her. Ein Folgeaufruf erkennt eine unterbrochene Transaktion und versucht zuerst deren Wiederherstellung. Die Sicherung eines erfolgreichen Updates liegt im übergeordneten Installationsordner als `.OpenDAW.update.backup.*`.

## Ubuntu 24.04 x86_64

Entpacke `OpenDAW-1.0.0-to-1.0.1-Linux-x86_64-Update.tar.gz`. Halte die originale 1.0.0-Installationsdatei für die Wiederherstellung bereit. Übergib ihren absoluten Pfad an das Update-Skript.

```sh
sudo ./install-update.sh /absoluter/pfad/OpenDAW-1.0.0-Linux-x64.deb
```

Das Skript prüft den Paketinhalt und die installierte Version über dpkg. Die Bestätigung erfolgt am Terminal. In einer bewusst unbeaufsichtigten Sitzung kannst du `sudo env OPENDAW_STOP_PROCESSES=1 ./install-update.sh …` verwenden. Mit `--start` startet OpenDAW anschließend im Benutzerkonto der aufrufenden Desktop-Sitzung, sofern diese erreichbar ist. Dieselbe Abschaltung läuft bei einer Installation oder Reparatur mit dem Vollpaket. Ein älteres GUI-Programm erhält eine reguläre X11-Schließanforderung, sofern auf seinem Desktop ein zugehöriges Fenster erreichbar ist. Der Updater stoppt einen Systemdienst erst nach dessen identifiziertem Hauptprozess und ohne weitere Prozesse in seiner Kontrollgruppe.

Bei Fehler oder einem behandelten Signal versucht das separate Update, 1.0.0 aus dem angegebenen Paket wiederherzustellen. Die Ausgaben stehen in `/var/log/opendaw-update.*`. Nach einem Rechnerausfall kann das originale Paket über denselben dpkg-Mechanismus erneut installiert werden.

Die Updater arbeiten im Installationsordner. Die App lädt Projekte, Sample- und SoundFont-Verweise, Benutzerkonfiguration und Cluster-Daten weiterhin aus den bestehenden Benutzerpfaden.

Die Produktversion bleibt 1.0.1. In `BUILD_INFO.json` dokumentieren `buildRevision` und `sourceCommit` den Quellstand dieses Release-Kandidaten.
