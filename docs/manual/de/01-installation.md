# 01 Installation

[Zurück](README.md) · [Inhaltsverzeichnis](README.md) · [Weiter](02-erste-schritte.md) · [English](../en/01-installation.md)

## Pakete und Voraussetzungen

| Plattform | Nachgewiesene Umgebung und Startdatei |
| --- | --- |
| Windows x64 | Nativer x64-Build mit Microsoft Visual C++ und beigelegten Laufzeit-DLLs. Windows-Audio wurde mit WASAPI geprüft. `Start-OpenDAW.cmd` oder die Startmenü-Verknüpfung startet die Anwendung. |
| Linux x64 | Nativer Build auf Ubuntu 24.04 mit GCC 13 und glibc 2.39. Das DEB deklariert unter anderem ALSA-, X11-, OpenGL-, FreeType- und Fontconfig-Abhängigkeiten. Starte OpenDAW mit `opendaw` oder über das Anwendungsmenü. |

Für die Bedienoberfläche brauchst du eine grafische Sitzung. Wähle ein vom Betriebssystem bereitgestelltes Audiogerät. Eigene VST3-Plugins müssen zum Betriebssystem und zur x64-Architektur passen. **OFFEN:** Ältere Windows-Versionen und Linux-Distributionen außerhalb der bestätigten Umgebung wurden für diese Pakete nicht systematisch abgenommen.

## Windows mit Setup.exe

1. Prüfe die SHA-256-Prüfsumme gegen die zum Download gehörende Liste. Setup.exe ist unsigniert.
2. Schließe OpenDAW und starte `OpenDAW-1.0.1-Windows-x64-Setup.exe`. Der Installer arbeitet im Benutzerkontext. Standardziel ist `%LOCALAPPDATA%\Programs\OpenDAW`.
3. Starte **OpenDAW** über das Startmenü. Die Handbücher liegen unter `docs\manual\de\README.html` und `docs\manual\en\README.html` im Installationsordner.
4. Zum Aktualisieren sichere Projekte, Medien und Profil und installiere das Setup bei geschlossenem Programm in dasselbe OpenDAW-Verzeichnis. Für den Umstieg von einem älteren Kandidaten öffne zuerst eine Projektkopie.
5. Zur Deinstallation verwende **Installierte Apps** oder `Uninstall.exe`. Die Deinstallation entfernt Paketdateien und ihre Verknüpfungen. Persönliche Projekte und das Benutzerprofil verwaltest du getrennt.

```powershell
Get-FileHash -Algorithm SHA256 .\OpenDAW-1.0.1-Windows-x64-Setup.exe
```

## Linux als DEB

Öffne ein Terminal im Download-Verzeichnis. APT installiert die deklarierten Abhängigkeiten und fordert bei Bedarf Administratorrechte an.

```sh
sha256sum OpenDAW-1.0.1-Linux-x86_64.deb
sudo apt install ./OpenDAW-1.0.1-Linux-x86_64.deb
opendaw
```

Anwendung und Handbücher liegen unter `/opt/opendaw` beziehungsweise `/opt/opendaw/docs/manual`. Der Starter ist auch über das Anwendungsmenü verfügbar. Verwende bei gleicher Paketversion `sudo apt install --reinstall ./OpenDAW-1.0.1-Linux-x86_64.deb`, um die neue Ausgabe zu installieren. Das Release-DEB hat die Paketversion 1.0.1-1. Installations- und Update-Datei sind bytegleich.

```sh
sudo apt remove opendaw
```

## Profil und Versionsprüfung

Die Starter speichern das Profil unter Windows standardmäßig in `%APPDATA%\OpenDAW` und unter Ubuntu in `$XDG_CONFIG_HOME/OpenDAW` beziehungsweise `~/.config/OpenDAW`. Prüfe in **Hilfe → Über OpenDAW** die Produktversion.

[Zurück](README.md) · [Inhaltsverzeichnis](README.md) · [Weiter](02-erste-schritte.md) · [English](../en/01-installation.md)

[Windows-Update und Rollback](https://alge2402.github.io/OpenDAW/guides/de-update.html)
