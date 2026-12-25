# Testbericht OpenDAW 1.0.1

| Prüfung | Status | Nachweis |
|---|---|---|
| Windows x64 Release, 80 ausgewählte Regressionstests | PASS | Projektwechsel, Berechtigungen, Transport, Sample-Index, Sampler, SoundFont, Offline-Export, Lokalisierung, Echtzeit-Callback und MCP-Schemas. |
| Sampler und SoundFont-Audio | PASS | Automatisierte Messung des Audiosignals beider Instrumente, SF2-Export und erneutes Einlesen mit erzeugten Mono- und Stereo-Dateien. |
| Windows x64, linearer OUT-Stopp und bestehende Loop-/Exporttests | PASS | Samplegenaue Position und gleichzeitiger Audio-/MIDI-Stopp bei wechselnden Blockgrößen, Tempo und Taktart. |
| Linux x86_64, Phase B | PASS | Ubuntu 24.04 Release kompiliert. 35 von 35 ausgewählten Bridge- und Engine-Tests bestanden. |
| Linux x86_64 Release, 80 ausgewählte Regressionstests | PASS | 79 Tests der Release-Auswahl und ein zusätzlicher Echtzeit-Test auf Ubuntu 24.04. |
| Messung des Bridge-Audio-Callbacks | PASS | Je 128 Blöcke mit 256 Frames bei 48 kHz unter Bridge-Anfragen. Maximale gemessene Callback-Zeit 0,075 ms unter Windows und 0,074 ms unter Ubuntu. |
| Windows und Ubuntu, Cluster-Regressionen | PASS | Je 84 Tests zu lokal simulierten Cluster-Rollen, Projektwechsel, Live-/Render-Pfaden, Ressourcen und Transport. Die Ubuntu-Transportrollen wurden nach dem Build ihres dedizierten Testprogramms separat nachgeholt. |
| Frische Erkennung von VSTi-FX unter Windows | PASS | 18 von 18 Bundles. Modulfeld und Scannerausgabe jeweils 0.1.0. |
| Tatsächliches externes Sidechain-Signal | NOT TESTED | Compressor und Ducking können einen Aux-Eingang anbieten. Die externe Signalführung im OpenDAW-Mixer ist offen. |
| Windows QA Drumkit A · nativer Sampler | PASS | Sechs lokale Battery-WAVs, 16 Takte, Hi-Hat-Choke und fünf tatsächlich geladene VSTi-FX-Instanzen. Der 48-kHz-WAV-Export enthielt 1.465.500 Frames mit 0,344877 Peak und 0,0392921 RMS. |
| Windows QA Drumkit B · SoundFont | PASS | Sechs lokale Battery-WAVs mit SF2-Exclusive-Class, vorbereiteter Vorschau, gespeichertem Editorprojekt, SF2-Export, Inspektion und MCP-Zuweisung. Der 48-kHz-WAV-Export mit fünf VSTi-FX-Instanzen enthielt 1.465.500 Frames mit 0,237713 Peak und 0,0166008 RMS. Gemessener Vorschau-Peak 0,27317. |
| Windows QA OUT und Loop | PASS | Beide 16-Takt-Projekte stoppen exakt auf Tick 61.440 und springen im Loop nach IN auf Tick 960 zurück. |
| Physischer Audioausgang und Hörabnahme auf Windows QA | NOT TESTED | Das Audiosignal wurde mit einem Software-Callback und aus den dekodierten Exportdateien gemessen. |
| Plattformübergreifende Live- und Render-Clusterabnahme | NOT TESTED | Windows-/Linux-Worker, Asset-Transfer und synchroner OUT-Stopp mit echter Audioausgabe sind offen. |
| Linux ARM64 | NOT TESTED | Keine nativen ARM64-Builds oder Laufzeittests durchgeführt. |
| Windows-Paketinhalt und Updater-Transaktion | PASS | Native Dateiversionen, Payload-Prüfsummen und MCP-Schemas geprüft. Die Updater-Logik aktualisierte eine Kopie der lokalen Installation mit separatem Test-Registryschlüssel und erhielt eine zusätzliche Benutzerdatei. Falsche Ausgangsversion, manipulierte Payload, aktiver Helper und wiederholtes Update wurden abgewiesen. |
| Windows, portable GUI | PASS | Die entpackte Release-Anwendung startete den GUI-Smoke-Test im privaten Profil und beendete ihn mit Exitcode 0. |
| Ubuntu-Paketinhalt und Update-Sperren | PASS | Vollpaket, Update-DEB und portables Archiv entpackt. Payload-Prüfsummen, MCP-Schemas und Ablehnung von Neuinstallation, falscher Ausgangsversion und fehlenden dpkg-Rechten geprüft. |
| Ubuntu, native dpkg-Transaktion im isolierten Paketstamm | PASS | Vollinstallation, Update der originalen 1.0.0-DEB-Payload, Erhalt einer Zusatzdatei und Downgrade auf 1.0.0. Verwendet wurden ein separater Paketstamm und eine separate Paketdatenbank. Die Produktivinstallation blieb auf 1.0.0. |
| Originale Installer auf frischem Windows-/Ubuntu-System | NOT TESTED | Desktop-Installation durch das NSIS-Programm auf einem frischen Windows sowie der privilegierte Ubuntu-Update-Wrapper auf einem frischen System stehen aus. |
| End-to-End-Produktion QA project B | NOT TESTED | Projekt, Mixing und Audioabnahme sind offen. |

Equalizer, Compressor, Transient, Reverb und Limiter wurden in beiden Projekten über MCP in den realen VST3-Graph eingefügt. Alle sechs Originaldateien hatten vor und nach den Tests dieselben SHA-256-Werte. Die erzeugten Privatprojekte und Sample-Ableitungen befinden sich ausschließlich im lokalen QA-Ordner.

## Prozessbeendigung beim Update

| Prüfung | Status | Nachweis |
|---|---|---|
| Windows x64, Update mit zwei OpenDAW-MCP-Servern aus 1.0.0 | PASS | Zwei echte stdio-Verbindungen im isolierten Installationsordner. Der unbestätigte Versuch ließ beide Verbindungen bestehen. Der bestätigte Versuch trennte beide und blockierte Startversuche während des Updates. |
| Ubuntu 24.04 x86_64, natives Paketupdate von 1.0.0 | PASS | Zwei echte stdio-Verbindungen und ein blockierter VST3-Scanner, Abbruch ohne Autorisierung, Ausführungssperre während der dpkg-Transaktion und erfolgreiches Update in einem separaten Paketstamm. |
| Andere Installation und Wiederanlauf | PASS | Ein identisch benannter MCP-Server aus einem zweiten Installationspfad beantwortete weiterhin Anfragen. Der MCP-Server der Zielinstallation ließ sich nach dem Update erneut verbinden. |
| Offene Hauptanwendung auf beiden Plattformen | PASS | Die echte Anwendung schloss mit gespeichertem Projekt. Mit einem geänderten Song oder SoundFont-Bearbeitungsprojekt blieb sie bis zum Speichern geöffnet. Ubuntu lief auf einem privaten Xvfb-Display. |
| Reparatur einer vorhandenen 1.0.1-Installation | PASS | Windows-Updatekern und Ubuntu-Vollpaket verwendeten dieselbe Prozessbeendigung. Die aktuellen MCP-Server beendeten ihre stdio-Sitzungen regulär. Die Windows-Prüfung verwendete einen separaten Test-Registryschlüssel. |
| Windows-Rollback nach fehlgeschlagenem Dateiersatz | PASS | Eine gesperrte Paketdatei verhinderte den Ersatz. Der Updater stellte 1.0.0 wieder her und entfernte die Ausführungssperre. |
| Ubuntu-Rückkehr zum ursprünglichen Paket | PASS | 1.0.0 wurde über den isolierten dpkg-Paketstamm wieder installiert. Eine zusätzliche Benutzerdatei blieb erhalten und eine absichtlich hinterlassene Sperre wurde entfernt. |
| Regressionen im Korrekturbuild | PASS | 92 ausgewählte Tests unter Windows x64 und 94 unter Ubuntu 24.04 x86_64. |
| Live-OpenCode-Sitzung, eigenständiger Cluster-Worker mit aktivem Renderauftrag, systemd und verweigerte Prozessrechte | NOT TESTED | MCP-Protokolltests verwendeten echte Server mit kontrollierten stdio-Clients. Eine direkte OpenCode-Sitzung und diese Betriebsfälle stehen aus. |

Die Produktionsinstallationen waren von den Teststämmen, Test-Registryschlüsseln und Profilen getrennt.

## Windows-Updater Hotfix 2

Auf Windows QA wurde der Abbruch mit der ursprünglichen Pfadprüfung und einer echten 8.3-Basis reproduziert. `GetFullPath` erweiterte `BUILD_INFO.json` unter dem Kurzpfad zu einem Langpfad. Der alte Präfixvergleich verwendete weiterhin die kurze Schreibweise der Basis. Die Regressionstests decken beide Schreibweisen, Groß- und Kleinschreibung, abschließende Trennzeichen, eine verschachtelte Unicode-Datei und noch nicht angelegte Staging-Unterordner ab.

Verworfene Eingaben umfassen Traversal, absolute Manifestpfade, Gerätenamen, 8.3-Aliase als Manifesteinträge, doppelte Einträge, ungültige Prüfsummen und Junctions am Ziel, an der Basis und in deren Vorfahren.

| Prüfung | Status | Nachweis |
|---|---|---|
| Erzeugte NSIS-Update-EXE | PASS | Die EXE entpackte das Paket unter einem echten 8.3-Temp-Pfad auf Windows QA und aktualisierte eine über /D ausgewählte 1.0.0-Kopie. Die Updateprüfung verglich alle paketverwalteten Dateien und das SHA-256-Manifest mit dem 1.0.1-Paket. |
| Bestätigung und Hilfsprozesse | PASS | Die EXE brach den Lauf ohne Zustimmung ab. Nach Zustimmung beendete sie zwei laufende 1.0.0-MCP-Server, blockierte deren Neustart während des Updates und ließ den Server einer separaten Kopie weiterlaufen. Die Tests erzeugen auch einen Prozess, dessen Pfad und Dateiname im 8.3-Format gestartet werden. |
| Gesperrte Paketdatei | PASS | Der Updater stellte 1.0.0 nach einem absichtlich verhinderten Dateiersatz wieder her und entfernte die Neustartsperre. |
| Native symbolische Links | BLOCKED | Das Windows-Benutzerkonto meldete Fehler 1314 beim Anlegen eines Test-Symlinks. Der gemeinsame Reparse-Point-Schutz wurde mit realen Junctions geprüft. |

Die produktive Windows-Installation war nicht das Updateziel. Der Test verglich ihren registrierten Installationspfad, die Versionsangabe und den Hash von OpenDAW.exe vor und nach den Läufen. Linux-Pakete und Ubuntu worker waren nicht Gegenstand dieses Hotfix-Builds.
