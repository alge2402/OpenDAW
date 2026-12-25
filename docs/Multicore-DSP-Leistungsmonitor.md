# OpenDAW 1.0.1 – DSP-Leistungsmonitor

Öffne **Ansicht → DSP-Leistungsmonitor** oder klicke die DSP-Anzeige in der Statusleiste an. Das Monitorfenster ist nichtmodal und lässt sich in der Größe ändern. Die Statusleiste nennt aktiven Modus, Worker-Zahl, Callback-Auslastung und Betriebszustand als Text mit farblicher Kennzeichnung.

## Messwerte

| Anzeige | Bedeutung |
| --- | --- |
| Callback-Auslastung | Summe der Callback-Dauern geteilt durch die Summe der zugehörigen Zeitbudgets im letzten Messsekundenfenster. |
| Durchschnitt, P95, P99, Maximum | Dauer der erfassten Audio-Callbacks der letzten Sekunde. P95 und P99 verwenden den nächsthöheren Stichprobenrang. Das Zeitbudget folgt der tatsächlich verarbeiteten Framezahl und Samplerate. |
| Callback-Überschreitungen | Anzahl der Audio-Callbacks über ihrem Geräte-Zeitbudget. |
| Worker-Fristverletzungen, verspätete Knoten | Gezählt durch den DSP-Koordinator. Der Worker-Zähler zeigt eindeutig zugeordnete überfällige Aufträge je Worker. |
| Verworfene bzw. stumme Frames | Summen aus dem aktiven Pool für DSP-Knotenausgabe und blockweise Stummschaltung. |
| Treiber-Dropouts | Vom aktiven Audiotreiber gemeldete XRuns. Bei einem fehlenden Treiberzähler zeigt das Fenster „nicht gemeldet“ an. |
| DSP-Aufgaben, parallele Starts, Spitze | Erledigte Worker-Aufgaben, Starts bei gleichzeitig aktivem Auftrag und maximale Zahl gleichzeitig rechnender Worker. |
| Verlorene Messwerte | Nicht in den vollen Diagnosering übernommene Callback-Stichproben. |

Die Worker-Tabelle zeigt ID, Aktivitätszustand, Balken und Prozentwert für die seit der letzten Anzeige gemessene Rechenzeit, erledigte Aufgaben, mittlere und maximale Dauer sowie überfällige Aufträge. Die ID gehört zum aktuellen lokalen Pool. Eine andere Pool-Generation beginnt mit neuen Worker-Zählern. Die Auslastung bezieht sich auf den jeweiligen Worker. Das Betriebssystem plant seine Threads.

Der Verlauf bietet **10, 30 oder 60 Sekunden**. Er zeigt Callback-Auslastung und -Dauer, mittlere Worker-Aktivität und die seit dem letzten Anzeigepunkt hinzugekommenen Callback- und Worker-Fristverletzungen. Die gestrichelte Referenzlinie in der Dauerkurve markiert das Callback-Zeitbudget. Die Messdaten entstehen als numerische Atomics und fester Ring im Gerätedienst beziehungsweise in der Engine. Die GUI liest den Monitor mit 10 Hz und die Statusleiste mit 5 Hz. Das Sortieren für P95 und P99 läuft im Monitorfenster. Der Callback-Ring hält 4.096 Einträge und der GUI-Verlauf 600 Punkte. Beim Schließen meldet das Fenster seine Aufzeichnung ab. Aktive MCP-Statusabfragen können die gemeinsame Erfassung weiter nutzen.

[Windows-Prüfung](Multicore-DSP-GUI-Testbericht.md) · [Leistungsvergleich](Multicore-DSP-Benchmarks.md#phase-e--monitor-geschlossen-und-geöffnet)
