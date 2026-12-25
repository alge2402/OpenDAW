# Audioprofile bei 48 kHz · Phase K.3.1

Ein Profil gilt für das konkrete Projekt, Betriebssystem, Backend und die geprüfte Puffergröße. Die Abnahme erfordert ein vollständiges Messfenster mit null Fristverletzungen, stummgeschalteten Frames, nichtendlichen PCM-Werten und beobachteten Plugin-Drops. Ein passender Gerätetest ergänzt die getaktete Graphmessung.

| Einsatz | Testziel bei 48 kHz | Einordnung |
| --- | --- | --- |
| MIDI-Einspielen | 64–256 Frames, 1,33–5,33 ms je Callback | DirectSound lehnte auf Windows QA die getesteten 64 und 128 Frames bei 48 kHz ab. Exklusives WASAPI hielt im Synth-QA alle Callback-Fristen ein. VSTi-Synth Analog meldete in allen drei Prüfungen dieselben 49 Controllerereignisse ohne Plugin-Zuordnung (256 Frames mit SERIAL und MANUAL 2, 512 Frames mit AUTO). Die Zähler für volle Warteschlangen und Event-Listen blieben bei null. |
| Musikproduktion | 256–512 Frames, 5,33–10,67 ms | Basic nativ bestand bei 256 und 512 Frames im exklusiven WASAPI-Modus mit AUTO jeweils acht Sekunden. Windows QA bestand mit 480 Frames und MANUAL 4 jeweils 65 Sekunden mit 16 gleichmäßig verteilten und 32 unabhängigen nativen Effekten. |
| Umfangreiche EDM-Projekte | 480–1.024 Frames, 10–21,33 ms | Die 64 unabhängigen nativen Inserts bestanden auf Windows QA bei 1.024 Frames mit Windows Audio Exclusive und MANUAL 4 über 65 Sekunden. Das vollständige native EDM-Projekt bestand die ruhige 30-Minuten-Wiederholung bei **2.048 Frames**, Windows Audio Exclusive und AUTO mit vier Workern. Die vorherige 1.024-Frame-Wiederholung meldete 18 Callback-Überschreitungen. |
| Mixing | 1.024–2.048 Frames, 21,33–42,67 ms | Die 64er-Submix-Variante verfehlte im getakteten Lauf 1.024 Frames. Am echten Gerät überschritt sie bei 2.048 Frames in acht Sekunden 143 von 149 Callback-Fristen. Für diese Kombination fehlt eine Freigabe. |
| Mastering | 1.024–2.048 Frames, 21,33–42,67 ms | 32 serielle Master-Inserts bestanden bei 1.024 Frames im exklusiven WASAPI-Modus über acht Sekunden. Das Maximum lag bei 15,918 ms. |
| Offline-Export | Eigener Block und eigener Worker-Modus | Durchsatz und PCM-Gleichheit werden separat gemessen. Der Audiogerätepuffer ist hierfür kein Freigabekriterium. |

Die Geräteabnahmen stehen mit ausgehandeltem Format und tatsächlicher Laufzeit in der Benchmarkmatrix. Die Kurzläufe von drei oder acht Sekunden dienen der Eingrenzung und der Auswahl der Konfigurationen für weitere Abnahmestufen. [Benchmarkmatrix](../out/qa/dsp-k31/Benchmarkmatrix.csv) · [Geräte-Kurzprüfungen](../out/qa/dsp-k31/windows-k31/audio-profiles/)

Die drei MIDI-Gerätetests wurden wegen der fehlenden Controller-Zuordnungen als FAIL eingestuft. Der Befund blieb über beide Puffergrößen und alle drei DSP-Modi gleich. [MIDI-Zähler nach Kategorie](../out/qa/dsp-k31/windows-midi/device/)
