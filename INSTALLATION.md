# OpenDAW 1.0.1 installieren

Vergleiche vor der Installation den SHA-256-Hash des Pakets mit der zugehörigen `SHA256SUMS.txt`.

## Windows x64

Für eine Vollinstallation führe `OpenDAW-1.0.1-Windows-x64-Setup.exe` aus und starte OpenDAW über das Startmenü. Die Installation ist pro Benutzer. Das Paket ist unsigniert. Das portable ZIP enthält `Start-OpenDAW.cmd` für den Start aus dem entpackten Ordner.

Die Deinstallation steht unter **Installierte Apps** oder über `Uninstall.exe` im Installationsordner zur Verfügung.

## Ubuntu 24.04 x86_64

```sh
sudo apt install ./OpenDAW-1.0.1-Linux-x86_64.deb
opendaw
```

Das Archiv enthält `Start-OpenDAW.sh`. Beim Start aus dem Archiv müssen die Systembibliotheken vorhanden sein, die das Debian-Paket in `Depends` deklariert. Eine Debian-Installation lässt sich mit `sudo apt remove opendaw` entfernen.

Für eine bestehende 1.0.0-Installation steht ein [separates Update](UPDATE.md) bereit.
