# OpenDAW 1.0.1 – Windows/Linux-Abnahme im privaten LAN

| Rechner | Betriebssystem und getestete Rollen | Adresse und Netzadapter |
|---|---|---|
| Windows QA | Windows x64, Master in A und Worker in B | `LAN-ADDRESS`, Ethernet, 1 Gbit/s |
| Ubuntu worker | Ubuntu 24.04 x86_64, Worker in A und Master in B | `LAN-ADDRESS`, `enp4s0`, 1 Gbit/s |

| Richtung und Ports | Befund |
|---|---|
| A, Windows QA Master → Ubuntu worker Worker, TCP 48761 | Im ersten Versuch blieb der Linux-Worker in `SYN-SENT`. Die Firewall zeigte eine Blockregel für den früheren QA-Build. Beim aktuellen Release-QA-Pfad war später eine eingehende private Programmfreigabe aktiv. Der Folgeversuch belegte die TCP-Verbindung, TLS-Pairing, bestätigte Verknüpfung und nichtstummes Linux-PCM am Windows-Master. |
| B, Ubuntu worker Master ← Windows QA Worker, TCP 48762 | Privater LAN-Vorversuch mit Phase-J-Builds. Pairing, Synchronisierung und zurückgegebenes PCM belegt. |
| B, TCP 48763–48767, 48769, 48771 und 48773 | Private Phase-K-Instanzen für Instrumentprobe, Loop, lineare Langzeitreihe, Musikprojekt und Lastmatrix. Windows initiierte die Verbindung zur geprüften Linux-Gegenstelle. |

Die Adressen beziehen sich auf das private Testnetz. Auf beiden lokalen Verbindungen betrug die ausgehandelte Linkgeschwindigkeit 1 Gbit/s. ICMP-Ping lieferte in beiden Richtungen 36 von 36 Antworten. Linux → Windows ergab 0,383 / 14,226 / 162,658 ms (Minimum/Mittel/Maximum) und 33,779 ms Streuung. Windows → Linux meldete 0 / 3 / 97 ms (Minimum/Mittel/Maximum). Die Ping-Läufe fielen in ein paralleles Build- und Testfenster. Cluster-Roundtrip und PCM-Ankunftsjitter werden separat erfasst.

Für ein Windows-only-Instrument wurde **VSTi-Synth SuperSaw** in der privaten Windows-Worker-Instanz geladen und ausschließlich dessen Spur zur Audio-Rückgabe freigeschaltet. Der Linux-Master empfing und mischte nichtstummes PCM, ohne den Windows-VST3-Build zu laden. Der Worker-Checkpoint enthält den positiven PCM-Peak und den tatsächlich verwendeten DSP-Pool. Windows-native Plugins bleiben an die Windows-Laufzeit gebunden.

In der B-Langzeitreihe belegen die Master-Gerätewerte 48 kHz und 1.024 Frames. Das ALC1220-Hardwaregerät und der separate ALSA/PulseAudio-Ausgang wurden für Loop bzw. lineare Wiedergabe verwendet. Musik- und Lastläufe mit Software-Callback sind im Benchmark ausdrücklich als solche ausgewiesen.

## Native Module und Belastung

Auf Windows QA wurden alle zehn gefundenen VSTi-Synth-Klassen und 18 VSTi-FX-Klassen gescannt. In der zusätzlichen 128-Spur-Anordnung nahm das Windows-Projekt je einen Slot für alle 28 Klassen auf. Hinzu kamen Absynth 6, FM8, Kontakt 8 und Raum. Die gemeinsame dichte Anordnung erreichte den Schutzpfad `dspDeadline`. Der Worker-Checkpoint meldete eine Fristverletzung und 128 stummgeschaltete Frames. Nach dem Wechsel in ein frisches SoundFont-Projekt erhöhte sich der Rückgabezähler in 6,6 Sekunden um 757 Blöcke bei unveränderten Fehlerzählern.

Absynth 6, FM8 und der Track mit Raum lieferten im zusätzlichen lokalen Windows-SERIAL-Lauf gemessenen Pegel. Kontakt 8 erhielt einen Plugin-Slot und blieb mit dem verwendeten Ausgangszustand stumm. Die vorbestehende NI-Hörabnahme und die DPI-Gegenprobe sind damit weiter offen. In dem lokalen Windows-NI-Lauf mit MANUAL wurde zuvor eine DSP-Fristverletzung mit 512 stummgeschalteten Frames und gestopptem Transport aufgezeichnet.

Auf Linux wurden Dexed und CHOWTapeModel im GCC-Release-Musikprojekt nativ geladen. Die vorhandenen SoundFonts und der interne Sampler vervollständigen die Projektbesetzung. In einem getrennten lokalen Offline-Nachlauf mit Dexed wurde der ±32-Sample-Befund erneut beobachtet. Die fehlenden 28 nativen Linux-Module bleiben **BLOCKED**.

## TCP- und PCM-Messung

Bei der Aufnahme bestehender QA-TCP-Sockets gegen 13:09 verwendete der Loop-Master Port 48764 mit TCP-RTT 3,088 ms. Die lineare Reihe verwendete Port 48765 mit 2,149 ms. Bis zu dieser Stichprobe erfasste der Linux-Sender 634 bzw. 715 Neuübertragungen. Diese Socket-Zähler bleiben getrennt von den PCM-Unterläufen und den auf Anwendungsebene gemessenen Request/Rückgabe-Zeiten. Das Testprogramm protokolliert diese Anwendungswerte pro Host, und der Server sammelte weitere reine TCP-Statusstichproben zu den beiden Testverbindungen.

## Instrumentierung des gespeicherten Musikprojekts

| Besitzer | Signalwege der gespeicherten Endfassung |
|---|---|
| Windows QA | Kick, Drums, Sub Bass, Analog, SuperSaw auf zwei Spuren, Wavetable, FM und Riser. Ducking im Bass Bus, Delay im Synth Bus und Reverb im Atmosphere Bus. |
| Ubuntu worker | SoundFont-Spuren im Drum-, Bass- und Synth-Bus, Dexed auf Dexed Lead und CHOWTapeModel im Bass Bus. Der interne Sampler spielt das gemeinsame QA-WAV auf Texture und Effects Return. Die erste Spur mit dem Namen „Native Sampler“ enthält im aufgezeichneten Projektstand den QA-SoundFont. |

Die Zuordnungen folgen den aktiven VST3-Klassen und Instrumenttypen im gespeicherten Modell. Spurnamen allein bilden keinen Nachweis eines aktiven Instruments.

## Windows-Geräteausgabe außerhalb der Cluster-Verbindung

Windows QA spielte im isolierten Windows-Build bei 48 kHz über „Lautsprecher (Realtek(R) Audio)“ mit Windows Audio und 480-Frame-Blöcken. Über 23,8 s wurden 2.336 zusätzliche Geräte-Callbacks mit einem maximalen Peak von 0,018446 und ohne Callback-Fristdelta aufgenommen. Dieser Befund betrifft die lokale Windows-Ausgabe ohne Worker-Rückgabe.

## Windows-Master-Folgelauf

Der Windows-Master nutzte Windows Audio mit Realtek-Ausgang bei 48 kHz und 480 Geräteframes. Der Linux-Worker renderte seinen Rückgabekanal bei 48 kHz in 512-Frame-Blöcken. Zum ersten und letzten Sekunden-Sample mit laufender Wiedergabe kamen 10.756 PCM-Blöcke bei gleichem Stand der Late-, Missing- und Underrun-Zähler hinzu. Die vor dem Messfenster aufgezeichneten 61 verspäteten oder doppelten und 84 fehlenden bzw. noch gepufferten Blöcke stehen im vollständigen Ablaufprotokoll. Die im Windows-Master empfangene Stichprobe erreichte einen PCM-Eingangspeak von 0,024238. Die Linux-Worker-Statistik am OUT-Punkt weist 12.514 gesendete Blöcke, 622.748 DSP-Tasks, einen kumulierten Pegel von 0,027238 und keine Worker-Fristverletzung aus.

Die sieben DSP-Moduspaare lieferten jeweils ansteigende PCM-Zähler. In den ausgewerteten stabilen Intervallen gab es keine neue DSP- oder Callback-Fristverletzung und keinen neuen Rückgabefehler. SERIAL meldete keine parallelen Tasks. AUTO wählte jeweils vier lokale Worker. MANUAL 8 erreichte auf dem jeweiligen Rechner bis zu sechs parallele Tasks bei dieser Anordnung. Konfigurationen, Rückgabeblöcke und Rohstichproben stehen in `out/qa/dsp-k/dsp-mode-matrix-a.jsonl`.

Nach der Live-Wiedergabe übertrug der Linux-Worker die Renderdatei von 44.683.698 Bytes. SHA-256 und Dateigröße stimmten an Quelle und Ziel überein. Das bestätigte Projekt wurde am Windows-Master mit dem vorgesehenen Titel als separates QA-Projekt gespeichert. Die Checkpoints belegen weiter 5.248 MIDI-Noten und eine aktuelle Renderdatei an der Cluster-Spur.
