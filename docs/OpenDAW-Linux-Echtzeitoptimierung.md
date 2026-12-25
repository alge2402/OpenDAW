# Linux-Echtzeitmessung · Phase K.3.1

## Referenz Ubuntu worker

Auf dem Threadripper 2950X lief in K.3 PulseAudio 16.1 am Logitech G935. Die isolierte Techno-Referenz bei 48 kHz, 480 Frames und MANUAL 4 sank mit paketgesteuertem Wecken von 2.015 auf 945 Callback-Überschreitungen. Das entspricht 31,0 % von 6.500 bzw. 14,5 % von 6.501 Callbacks. Die 945 Überschreitungen kamen mit einer Worker-Fristverletzung und 32 stummen Frames. Direktes ALSA meldete im K.3-Gegenlauf 1.267 Callback-Überschreitungen und keine Worker-Fristverletzung. Nativ über PulseAudio waren es 5.178 von 5.528 Callbacks. [K.3-Gerätereferenz](OpenDAW-Windows-Linux-Leistungsvergleich.md)

Die K.3-Inventur erfasste `schedutil` und den Frequenzbereich 2,2–3,5 GHz. Die Prozessstichproben zeigten bei den überwachten Threads `SCHED_OTHER`. Der Nutzer hatte keine Echtzeitpriorität. Kernel-Stichproben über `perf` waren mit `perf_event_paranoid=4` gesperrt. Die Befunde reichen für Aussagen über die Ausfallquote und die Übertragungsform. Eine thermische Ursache wurde nicht nachgewiesen. [K.3-Thread-Prioritäten](OpenDAW-Thread-Prioritaeten.md)

Der Ubuntu worker war während der K.3.1-Messung über seinen Namen, seine LAN-Adresse und den verbundenen Gerätezugang unerreichbar. Die Referenzwerte stammen deshalb aus K.3. Ein neuer physischer A/B-Lauf, aktuelle CPU-Frequenzen unter Last, Temperaturdaten und aktuelle Messwerte zu Kernel-Unterbrechungen bleiben für diesen Rechner offen.

## Hyper-V-Gast

Im Ubuntu-Gast stehen acht vCPUs zur Verfügung. ALSA meldet keine Audiokarte. PipeWire und WirePlumber laufen mit normaler Scheduling-Klasse. Die Echtzeitprioritätsgrenze des Testnutzers beträgt 0. Das Kernel-Profiling ist mit demselben Paranoid-Wert eingeschränkt. Der Gast legt keine CPU-Frequenz- oder Temperaturdateien für die vCPUs offen. Die Tests im Gast prüfen die Engine mit getakteten Aufrufen und Exporten. Ein physisches Geräteprofil setzt einen Rechner mit Audiogerät voraus. [VM-Inventur](../out/qa/dsp-k31/logs/vm-inventory.log)

Der getaktete GCC-Release-Kontrolllauf mit den ursprünglichen K.3-Projekten bestand bei 16 und 32 nativen Effekten jeweils 65 Sekunden mit 48 kHz, 480 Frames und MANUAL 4. Die Spitzen lagen bei 6,995 bzw. 9,201 ms. Die beiden Kontrollläufe meldeten null Callback- und Worker-Fristverletzungen. [Linux-Kontrollläufe](../out/qa/dsp-k31/vm-gcc-release/control/)

Beim gleichmäßig verteilten 32er-Graphen lagen die Callback-p95-Werte im instrumentierten GCC-Kurzlauf bei 6,001 ms nativ und 2,768 ms isoliert. Die mittlere hostseitige Zeit der isolierten Ringoperationen lag im aufgezeichneten Fenster bei rund 17 µs für Senden und 0,7 µs für Lesen. Das Wecksignal lag bei rund 22 µs. Die isolierte Verarbeitung verschiebt Plugin-DSP in den Helferprozess. Im 64er-Graphen mit 1.024 Frames bestand der isolierte Kurzlauf. Im nativen Kurzlauf trat eine Worker-Fristverletzung auf. [Instrumentierte VM-Läufe](../out/qa/dsp-k31/vm-gcc-release/profile/)

Die Stichproben der Linux-Worker zeigen beim isolierten 32er-Graphen je Worker 10–11 beobachtete Wechsel des zuletzt verwendeten CPU-Index. Die aufgelaufene Runnable-Wartezeit lag bei etwa 0,17–0,21 s pro Worker im Stichprobenfenster. Die Abtastung alle rund 200–250 ms liefert Untergrenzen für die Zahl der Kernwechsel. [Worker-Scheduling](../out/qa/dsp-k31/Linux-Worker-Scheduling.csv)
