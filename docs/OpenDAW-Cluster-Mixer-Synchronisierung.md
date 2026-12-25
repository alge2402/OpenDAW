# OpenDAW 1.0.1 – Cluster-Mixer und Projektbearbeitung

## Gekoppelter Signalweg

In Richtung B bildet die Linux-Cluster-Spur den Windows-Worker-Submix ab. Lautstärke und Panorama wurden auf beiden Seiten nacheinander geändert und am jeweiligen Besitzer kontrolliert. Der Master-Fader von 0,62 erschien beim Worker mit 0,62. Der Worker-Fader von 0,81 erschien beim Master mit 0,81. Dasselbe galt für die Panorama-Werte −0,30 und +0,25. Die Haupt-Master-Fader beider Projekte blieben bei 1,0. Mute wurde am Master gesetzt, am gekoppelten Windows-Kanal beobachtet und erfolgreich zurückgenommen. Die Werte blieben nach Abgleich stabil. Der gerenderte Referenzpfad bei Einheitspegel ist zwischen Worker-Datei und Master-Stem bitgleich. Die synchrone Live-Stereoaufnahme ergab nach der Einblendzeit bei Einheitspegel den Faktor 1,000000 und bei gekoppeltem Fader 0,5 den Faktor 0,500009 für das Worker-Signal. Damit ist eine doppelte Absenkung für diese Anordnung ausgeschlossen. [Messdetails und Referenzdaten](OpenDAW-Cluster-Audio-Latenz.md)

| Punkt | Befund |
|---|---|
| Zuordnung, fünf Submix-Busse, Pegelanzeigen | **PASS.** Die Busse und Spurzuordnungen sind in den Projekt-Checkpoints enthalten. Worker- und Master-Pegel werden separat in der Audiodiagnose ausgewiesen. |
| Fader, Panorama und Mute | **PASS** in beiden Richtungen. Fader und Panorama wurden auf dem jeweiligen Master und Worker nacheinander geändert. Mute wurde jeweils vom Master gesetzt und zurückgenommen. |
| Solo auf der Cluster-Hostspur | **FAIL gegenüber der Anforderung.** Der direkte Reglerbefehl wird auf der Cluster-Hostspur beider Rollenverteilungen als ungültiger Mixerparameter abgewiesen. Das bestehende GUI blendet die Bedienbarkeit des Solo-Knopfs für die Proxy-Spur aus und die bisherige Regression erwartet genau diese Sperre. Das ist eine Lücke gegenüber Handbuch und Phase-K-Anforderung. Solo auf internen Spuren und die daraus folgende Stummschaltung von Rückgaben sind eigene Pfade. |
| Automation | **PASS** für den beobachteten Abgleich der Cluster-Lautstärkekurve. Über regulär genehmigte MCP-Schreibvorgänge kamen vom Linux-Master die Punkte 0,82 bei Tick 0 und 0,53 bei Tick 3.360 sowie vom Windows-Worker 0,64 bei Tick 1.920. Beide Projektstände zeigten dieselben drei Werte an denselben Ticks. Lokale Objektkennungen blieben je Eigentümer erhalten. Zusätzlich wurden Master-Lautstärke- und Panorama-Automationspunkte über die Besitzerbearbeitung in beiden Richtungen geprüft. |

## Bearbeitung und Berechtigungen

Die initiale entfernte Schreibanfrage wurde in der Nur-Lese-Konfiguration als `worker_permission_denied` abgewiesen. Über die vorhandenen Besitzer-Dialoge wurden für die konkrete Gegenstelle im privaten Wegwerfprofil befristete GUI-Rechte und für den Snapshot-Bearbeitungspfad die exakten benötigten Peer-Aktionsgruppen eingerichtet. Eine Besitzerbestätigung mit Revision belegt drei zusätzliche Noten im Kick-Clip und einen Abgleich von 256 auf 259 Noten. In beiden Richtungen wurden anschließend eine MIDI-Spur mit Clip und Note und eine Audio-Spur mit 4.800 Frames mit den beabsichtigten Namen im Besitzerprojekt nachgewiesen. Die Testspuren wurden nach dem Speichern der QA-Bearbeitungskopie über die jeweiligen lokalen Besitzeroperationen wieder entfernt. Bestehende Undo-/Redo- und Konfliktfälle stehen in der zugehörigen vollständigen CTest-Bilanz. Die vollständige Matrix aus jeder Clip-Änderungsart, gleichzeitiger Bearbeitung und Undo/Redo über das physische LAN ist offen.

Die private Peer-Gruppenfreigabe wurde anschließend widerrufen. Zum Schluss lief die MCP-Verbindung wieder im Lesemodus.

## Gegenprobe mit Windows-Master

Lautstärke 0,62 vom Windows-Master und 0,81 vom Linux-Worker sowie Panorama −0,30 vom Windows-Master und +0,25 vom Linux-Worker konvergierten jeweils auf beiden Hosts. Windows-Mute wurde auf beiden Hosts sichtbar und anschließend zurückgenommen. Die Fader und das Panorama wurden auf die Ausgangswerte zurückgesetzt. Die Einzeloperationen und die Zustände danach stehen in `c3-10-k-a-retry/windows/mixer-recovery-evidence.json`.
