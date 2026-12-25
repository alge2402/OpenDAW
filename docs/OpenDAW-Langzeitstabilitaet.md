# Langzeitstabilität

Die Freigabe hängt von einer erfolgreichen lokalen Kurzzeitprüfung ab. Sie verlangt fristgerechte Gerätecallbacks, keine Worker-Fristverletzung, keine ungewollt stummgeschalteten Frames, keinen unerwarteten Schutzstopp und den vorgesehenen Worker-Pool. OUT und zentraler Stop müssen zuverlässig funktionieren. Die Diagnose berücksichtigt außerdem endliche PCM-Samples, RAM-Verlauf und den Vergleich der Offline-Ergebnisse.

| Dauer | Vorgesehene Abnahme |
| ---: | --- |
| 10 Minuten | Grundstabilität |
| 30 Minuten | EDM-Projekt |
| 60 Minuten | Automation und Editoren |
| 120 Minuten | Multicore-DSP und Loop |
| 240 Minuten | Release-Konfiguration |

<!-- k2-result:start -->
**BLOCKED.** Das Techno-Referenzprojekt überschritt bei echten 480-Frame-Callbacks auf Windows QA die Gerätefrist in SERIAL, AUTO und MANUAL 4. AUTO meldete außerdem zwei Worker-Fristverletzungen, 1.216 stummgeschaltete Frames und einen Schutzstopp. Auf dem Ubuntu worker verfehlte Techno die Vorgaben sowohl nativ als auch isoliert. Die auf Windows QA bei isolierter Ausführung bestandene Kurzprüfung betrifft eine einzelne Konfiguration. Die fünf Langzeitstufen blieben blockiert.
<!-- k2-result:end -->
