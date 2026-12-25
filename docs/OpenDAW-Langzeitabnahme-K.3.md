# Langzeitabnahme K.3

Die 65-Sekunden-Kurzprüfung verlangt fristgerechte Gerätecallbacks, fristgerechte Worker-Aufträge, keine unerwarteten Stummschaltungen, keinen Schutzstopp und keine fehlerhaften PCM-Werte. Die Messdaten erfassen auch die effektive Worker-Zahl. Transport, OUT und Loop werden parallel durch Funktionstests überprüft.

| Dauer | Prüfziel | Status |
| ---: | --- | --- |
| 65 Sekunden | Vergleichsmatrix | siehe Messmatrix |
| 10 Minuten | Grundstabilität | BLOCKED |
| 30 Minuten | EDM-Produktion | BLOCKED |
| 60 Minuten | Automation und Editoren | BLOCKED |
| 120 Minuten | Multicore-DSP mit Loop | BLOCKED |
| 240 Minuten | Release-Konfiguration | BLOCKED |

**BLOCKED.** Das native Techno-Referenzprojekt verfehlte auf beiden physischen Geräten die Kurzzeitprüfung bei 480 Frames. Auf dem Ubuntu worker verfehlte auch die isolierte Variante nach dem paketgesteuerten Wecken die Frist. Die 10-, 30-, 60-, 120- und 240-Minuten-Stufen waren deshalb nicht freigegeben.
