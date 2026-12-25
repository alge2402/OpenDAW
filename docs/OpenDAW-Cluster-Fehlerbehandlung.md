# OpenDAW 1.0.1 – Cluster-Fehlerbehandlung

| Fall | Praktische Beobachtung |
|---|---|
| Worker nicht erreichbar | A blieb am eingehenden TCP-Zugriff zum Windows-Listener hängen. In B wurde der eigene Windows-Worker per vorhandener QA-Netzsteuerung getrennt. Der Linux-Master blieb bedienbar und erzeugte im unterbrochenen Abschnitt keinen Rückgabepegel. Ein GUI-Screenshot direkt im Offline-Abschnitt ist Teil der Evidenz. |
| Windows-Worker stoppt den Transport | Der Worker löste den regulären Stop aus. Der Master wechselte von laufendem, nichtstummem Audio zu gestopptem Transport und Peak 0. |
| Wiederverbindung und erneutes Play | Nach kontrollierter Freigabe und Reconnect wechselte die Gegenstelle auf verbunden. Der Master spielte nach zentralem Stop und Seek wieder mit nichtstummem Rückgabe-PCM. |
| Kontrollierter Windows-Worker-Neustart | Beim Herunterfahren wurde der private Projekt-Checkpoint geschrieben. Der nächste Start nutzte die gespeicherte Rolle und Verbindungskonfiguration. Die Besitzerprojekte vor und nach Wiederherstellung hatten je 15 Spuren, 2.688 Noten und denselben Modell-Digest. Der Master bestätigte danach eine neue Verbindungsnummer. |
| Projektwechsel und Wiederöffnung | Der neu gestartete Linux-Koordinator öffnete die ausdrücklich gewählte QA-Datei mit den gespeicherten Windows-Instrumenten. Der Projektwechsel wurde als lokaler Besitzer bestätigt. Beide Projekte meldeten anschließend Active. Windows stellte 12 Plugin-Slots und 2.688 Noten wieder her. |
| Unvollständiger Export | Während das Render-Medium noch übertragen wurde, wies der Master den Exportversuch zurück. Ein separater, laufender Stem-Export wurde ausdrücklich abgebrochen, meldete `cancelled=true` und lieferte keinen fertigen Stem-Ordner. Der erneute Export wurde abgeschlossen. |
| Verspätete oder fehlende PCM-Blöcke | Zähler der physischen Langzeitreihen getrennt von Geräte-XRuns und lokalen DSP-Fristverletzungen. Automatische Tests prüfen zusätzlich Epochensperren, Reihenfolge, Wiederanlauf und die Callback-Grenzen. |
| Unterschiedliche Protokollversion, kontrollierte Überlast und Konflikt | Abdeckung in der automatischen Bilanz. Die beiden physischen Rechner führten Wire 1.0 aus. Eine physische LAN-Gegenprobe mit einer älteren Programmversion steht aus. |
| 128 Signalspuren bei 50/50 | Beim Aufbau im wiederverwendeten Windows-Worker schlug ein Command-Service-Schritt zweimal mit einem internen Fehler fehl. Der zweite Versuch kam bis 42 eingerichteten Worker-Signalspuren und einem Worker-Bus. Im Diagnoselog steht `COMMAND_EXCEPTION`. Der vollständige Zustand wurde in diesen Versuchen nicht erreicht. Die Wiederholung mit frischen Profilen lieferte 128 Signalspuren und vier parallele DSP-Tasks pro Rechner. Die Einrichtungsfehler der wiederverwendeten Instanz bleiben reproduzierbar. |

## Überlast und Wiederanlauf

Für die Belastungsprobe wurden im vollständigen 128-Spur-Projekt 32 native Windows-Plugin-Slots belegt. Der Windows-Worker meldete drei Verarbeitungsfehler, eine DSP-Fristverletzung und 128 stummgeschaltete Frames. Der Linux-Master blieb auf Stop bedienbar. Nach regulärem Projektwechsel und Wiederaufbau eines leichten Graphen stieg der PCM-Empfang im beobachteten Wiederanlauf von 32.915 auf 33.672 Blöcke. Die Late- und Underrun-Zähler blieben in diesem Fenster unverändert.

Im B-Fehlertest wurde lediglich die Netzfunktion der eigenen QA-Instanz betätigt. Betriebssystem, Firewallregeln und übrige Netzwerkdienste waren für die kontrollierte Trennung nicht Teil der Änderung.

## Abschluss der Testprozesse

Der Linux-Startwrapper wurde beim Ergänzen weiterer isolierter Prüffälle aktualisiert, während er für die Langzeitinstanzen geöffnet war. Beim Beenden beider Langzeitinstanzen meldeten die Wrapper einen Shell-Lesefehler. Die unabhängigen Laufzeitmessungen, die gespeicherten Anwendungs-Endstände und `C38_QA_ENDPOINT_PASS` belegen die abgeschlossenen Durchläufe. Der beobachtete Wrapper-Exitcode 2 wurde in beiden QA-Statusdateien nachgetragen, damit die lesenden Hilfsprozesse regulär schließen konnten. Bei zwei weiteren bereits regulär gestoppten Kurzzeitprojekten war der Wrapper-Exitcode nicht abrufbar. Die Auditdateien kennzeichnen ihn dort als unbekannt.

Nach der GCC-Debug-Suite wurde außerdem der zu diesem Prüflauf gehörende Xvfb-Prozess beendet. Der Test-Launcher hatte bei der eigenen Bereinigung einen Fehler gemeldet. Die Prozesskennung und der ausschließliche Bezug zum privaten Debug-Profil sind protokolliert.

## Kontrollierte Trennung mit Windows-Master

Der Linux-Worker schaltete nur seinen privaten QA-Netzendpunkt ab. Der Windows-Master meldete die Gegenstelle offline, spielte die lokalen Spuren weiter und verarbeitete den nächsten Diagnoseauftrag. Der Rückgabezähler hielt während der Trennung bei 44.068. Nach dem Wiederverbinden stieg er auf 44.707 und der Linux-Transport war wieder aktiv. Der folgende Stop setzte Gerätepegel und Transport auf 0 bzw. gestoppt. Seek und erneutes Play lieferten wieder PCM. Die Zwischenstände sind in `c3-10-k-a-retry/windows/mixer-recovery-evidence.json` enthalten.

Die gespeicherte Windows-Master-Fassung wurde auf normalem Weg wieder geöffnet. Am Bestätigungsdialog wurden die seit der Speicherung entstandenen Änderungen der isolierten Testkopie für den Projektwechsel verworfen. Beide Teilnehmer installierten dieselbe neue Projektgeneration. Die drei Windows- und zwei Linux-Plugin-Slots behielten ihre gespeicherten Zustände. Die gespeicherte Renderdatei blieb aktuell. Beim anschließenden Play im Render-Modus erreichte der Windows-Ausgang einen Peak von 0,020625, der Live-PCM-Zähler blieb zwischen den Messpunkten bei 105.188 und am Worker war kein Rückgabeprozess aktiv. Die Endpunkte von Richtung A wurden anschließend mit regulärem Abschlussbefehl beendet. Beide meldeten Exitcode 0. Die Prozessprüfungen meldeten keine verbliebenen Cluster-QA-Anwendungen.
