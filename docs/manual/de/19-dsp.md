# 19 Multicore-DSP und Leistungsmonitor

[Inhaltsverzeichnis](README.md) · [English](../en/19-dsp.md)

Öffne **Ansicht → DSP-Leistungsmonitor** oder klick auf die DSP-Anzeige im Hauptfenster. Vergleiche den gewünschten Modus mit dem angewendeten Modus und der effektiven Worker-Zahl. Das Echtzeitgerät und der unabhängige Offline-Export können verschiedene Einstellungen verwenden.

| Modus | Wirkung |
| --- | --- |
| `SERIAL` | Verarbeitet den Rendergraphen ohne parallele DSP-Worker. Geeignet als Diagnosevergleich. |
| `AUTO` | OpenDAW bestimmt die Worker-Zahl aus der Prozesssicht auf CPU und Graph. |
| `MANUAL` | Die Worker-Zahl wird vorgegeben und an den jeweils verfügbaren Grenzen geprüft. Serielle Inserts desselben Busses behalten die Signalreihenfolge. |

1. Öffne die DSP-Einstellungen über den Monitor. Wähle Echtzeit oder Offline und prüfe die angebotene Worker-Grenze. Wende die Auswahl im Stillstand an, wenn ein Wechsel während der Wiedergabe zurückgestellt wird.
2. Beobachte bei einer Projektkopie die Fristverletzungen, die Gerätecallback-Zeit, den Schutzstatus und verworfene Frames. Erhöhe den Audiopuffer bei Zeitproblemen schrittweise und prüfe erneut. Die angezeigte Worker-Zahl kann nach einer Schutzreaktion sinken.
3. Vergleiche mit `SERIAL`, einem anderen Puffer oder einer kontrollierten isolierten Plugin-Konfiguration. Der Offline-Export kann trotz Echtzeitproblemen erfolgreich sein. Eine längere Einzelkette gewinnt durch mehr Worker wenig, weil die Inserts aufeinander aufbauen.

In der Ubuntu-QA-VM mit acht sichtbaren logischen CPUs meldete die Anwendung maximal sechs Echtzeit- und sieben Offline-Worker. Das ist eine Messung dieser VM. Auf Windows QA verwarf die native Testkonfiguration mit 64 Submix-Inserts bei 48 kHz, 2.048 Frames und MANUAL 4 insgesamt 1.024 Frames und meldete zwei Worker-Fristverletzungen. Diese Last ist ungeeignet für eine verlässliche Echtzeitfreigabe. Der isolierte 65-Sekunden-Vergleich meldete keine Fristverletzungen. [Abnahme und Einschränkungen](20-validation.md)

Die [13 DSP-Werkzeuge](../reference/mcp-dsp.md) liefern Topologie, Einstellungen, Moduswechsel, Worker-Zustand, Leistung und Diagnose. Änderungen benötigen lokale Freigabe und die aktuelle DSP-Einstellungsrevision.
