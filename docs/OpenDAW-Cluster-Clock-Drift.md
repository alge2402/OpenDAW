# OpenDAW 1.0.1 – Zeitbasis und Clock-Drift im Cluster

Der Master erzeugt die Zeitbasis für die PCM-Rückgabe. Zu jeder Anfrage gehören Epoche, absoluter Master-Frame, Tick, Samplerate und gegebenenfalls der Loop-Rücksprung. Der Worker rendert den angeforderten Framebereich in 512-Frame-Blöcken. Seine physische Audiotaktung bestimmt die Abfolge zurückgegebener Samples in dieser Betriebsart nicht.

Die Gerätekadenz wurde aus den Framegrößen und monotonen Zeitstempeln derselben Callback-Quelle berechnet. Die Messung bezieht sich auf die Rate der bereitgestellten Geräte-Callbacks gegenüber der jeweiligen Host-Uhr. Beim PulseAudio-Endpunkt erfasst sie die Kadenz der virtuellen Schnittstelle. Der Takt eines in derselben Sitzung nicht verwendeten Worker-Geräts lässt sich daraus nicht ableiten.

| Phase-K-Ausgang | Fenster | Beobachtete Framekadenz | Abweichung gegenüber 48.000 Hz | Median der Rückgabepuffer-Füllung je Drittel |
|---|---|---:|---:|---|
| Windows Realtek | 10 min Loop | 48.000,0064 Hz | +0,13 ppm | 9.216 / 9.216 / 9.216 |
| Linux ALSA, ALC1220 | 4 h Loop | 47.999,3468 Hz | −13,61 ppm | 8.704 / 8.192 / 8.192 |
| Linux ALSA, PulseAudio | 30 min linear | 47.995,1643 Hz | −100,74 ppm | 8.704 / 8.704 / 8.704 |
| Linux ALSA, PulseAudio | 1 h linear | 47.995,1138 Hz | −101,80 ppm | 8.704 / 8.704 / 8.192 |
| Linux ALSA, PulseAudio | 2 h linear | 47.995,0409 Hz | −103,31 ppm | 8.192 / 8.192 / 8.192 |

Die Timeline bleibt im Master-Raster. Die kurzfristig leeren Puffer im Vierstundenlauf lagen im ersten Messdrittel. Die folgenden beiden Drittel hatten keine leere Stichprobe. Ein fortlaufendes Leerlaufen durch die Differenz unabhängiger Audiogerätetakte wurde für diesen Aufbau nicht beobachtet. Deshalb erhält der Audiopfad keine Driftkorrektur durch Sample-Auslassung oder durch spontane Veränderung der Playout-Verzögerung. Die angezeigte Abweichung der Transportuhren bleibt eine eigenständige Messgröße.

[Messwerte und Gerätebudgets](../out/qa/dsp-k1/phase-k-device-clock-and-buffer.json) · [PCM-Korrelation](OpenDAW-Cluster-PCM-Unterlaeufe.md)
