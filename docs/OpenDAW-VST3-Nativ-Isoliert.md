# Native und isolierte VST3-Verarbeitung

Die native Instanz läuft im Host- oder Worker-Thread. Die isolierte Instanz verarbeitet 512-Frame-Pakete in einem eigenen Prozess. Shared Memory enthält die SPSC-Eingangs- und Ausgangsqueues sowie die Transport-Epoche. Vier Pakete Wiedergabeverzögerung entsprechen weiterhin 2.048 Frames. Der Gerätecallback wartet in Echtzeit nicht auf die Antwort eines isolierten Prozesses. Offline darf der Host im vorgesehenen Rahmen auf ein ausstehendes Paket warten.

Vor der Änderung prüfte der isolierte Prozess eine leere Eingangsqueue erneut nach 250 µs. Bei vielen Instanzen ist das eine zusätzliche Quelle von Thread-Aufweckvorgängen. Die K.2-Gegenprobe ergibt auf dem Ubuntu worker 2.015 Callback-Überschreitungen bei fristgerechten Worker-Aufträgen. Die getrennten Laufvarianten erlauben zu prüfen, ob eine Änderung am Echtzeit-Scheduler oder am isolierten Eingangspfad zu einer Zeitänderung führt.

In der Basic-Referenz waren die PCM-Daten pro Rechner und Ausführungsart über alle verfügbaren Offline-DSP-Modi bytegleich. Das waren acht Modi auf beiden physischen Rechnern und fünf in der VM, jeweils nativ und isoliert. Die 672 bis zur primären Vergleichsserie geprüften Slot-State-Paare blieben ebenfalls bytegleich.

Die automatische lokale VST3-Zuordnung bleibt an Klassenidentität, validierten Scanner-Katalog und gegebenenfalls die gespeicherte Version gebunden. Die Offline-Prüfung verwendet künstlich plattformfremde Modulpfade in QA-Kopien.

## Linux-Gegenprobe auf dem Ubuntu worker

K.3 weckt den isolierten Audio-Thread unter Linux nach dem Publizieren eines Eingabepakets über ein prozessübergreifendes Futex-Signal. Der Helfer merkt sich die Sequenz vor dem Blick in den Ringpuffer. Ein zwischenzeitlich eingetroffenes Paket ändert den erwarteten Wert und verhindert ein verlorenes Wecksignal. Der Thread bleibt bei Shutdown weckbar. Der Windows-Pfad behält das bisherige Warteverfahren. Das interne IPC-Protokoll hat die Version 4. Host und QA-Scanner eines Testbuilds gehören zur selben Version. Audiobudget, Paketgröße, Ausgabelatenz und Watchdog bleiben gleich.

| Build · Techno isoliert · MANUAL 4 | Callbacks | Über 10 ms | Worker-Fristen | Stumme Frames | Maximum |
| --- | ---: | ---: | ---: | ---: | ---: |
| K.2-Gegenprobe | 6.500 | 2.015 | 0 | 0 | 13,683 ms |
| K.3 nur mit Kettenaufträgen | 6.500 | 2.462 | 1 | 32 | 11,873 ms |
| K.3 mit Kettenaufträgen und paketgesteuertem Wecken | 6.500 | 1.192 | 2 | 192 | 12,324 ms |

Gegenüber dem Ketten-Build sank die Anzahl der Geräteüberschreitungen in diesem A/B-Paar um rund 52 %. Das Maximum und die stummgeschalteten Frames verschlechterten sich in demselben Paar. Der neue IPC-Pfad reicht allein nicht für die 480-Frame-Echtzeitfreigabe.

In den Prozessstichproben zu K.2 und K.3 wurden jeweils 64 isolierte Hilfsprozesse mit insgesamt 320 Threads ausgewertet. Das K.2-Fenster ergab rund 230.346 eingeplante Zeitscheiben pro Sekunde, das K.3-Fenster rund 36.367. Die aufsummierte CPU-Belegung der Helfer sank von 3,931 auf 2,565 Kernäquivalente. Die aufsummierte Wartezeit runnable Threads fiel von 0,519 auf 0,064 Sekunden pro Messsekunde. Die Messung erfasst alle Threads in den Hilfsprozessen. Die Betriebssystemwerte sind Stichproben und ordnen keinem einzelnen Callback eine exklusive Ursache zu. [Rohdaten der Linux-Gegenprobe](../out/qa/dsp-k3/IPC-Scheduling.csv)

## Direkter Offline-Vergleich

Die Windows-Projektkopie wurde auf beiden Ubuntu-Systemen und die Ubuntu-Projektkopie auf Windows QA nativ und isoliert direkt exportiert. In jedem der sechs Läufe waren 48 Effektinstanzen aus allen 18 VSTi-FX-Klassen in Version 0.3.0 geladen. Je WAV entstanden 192.000 Stereoframes bei 48 kHz. Die Ubuntu-Exporte lieferten innerhalb jeder Ausführungsart identische PCM-Daten. Zwischen Windows und Ubuntu beträgt die maximale Sample-Differenz nativ 1,226 × 10⁻⁵ und isoliert 1,344 × 10⁻⁵. In beiden Richtungen wurden null nichtendliche PCM-Werte erfasst. [PCM-Vergleich](../out/qa/dsp-k3/Offline-Plattformvergleich.csv)

Auf beiden Ubuntu-Systemen konnte die strenge Referenzprüfung QA project A wegen fehlender SoundFonts und der NI-Effekte Driver, Choral, Raum und Replika nicht vollständig aufbauen. QA project B scheiterte beim Laden der NI-Instrumente. Im VSTi-Synth-QA-Projekt fehlten die lokalen VSTi-Synth-Module und `qa.sf2`. Die CSV behandelt diese Fälle als durch fehlende Abhängigkeiten blockiert. Basic, EDM, Trance und Stress liefen mit den lokalen QA-Bundles. EDM, Trance und Stress überschritten auf beiden Ubuntu-Systemen die Budgetgrenze. [Ubuntu worker](../out/qa/dsp-k3/results/k3-ai-release/reference-retry/) · [VM](../out/qa/dsp-k3/results/k3-vm-release/reference-retry/)

## VSTi-Synth auf Windows QA

Die nativen und isolierten Direktexporte von VSTi-Synth QA luden jeweils zwölf Instrumentinstanzen aus zehn VSTi-Synth-Klassen und fünf VSTi-FX-Instanzen. Beide WAVs enthalten 5.597.455 Stereoframes. Der Vergleich der beiden Ausführungsarten ergab bei 11.194.910 Samplewerten eine maximale absolute Abweichung von 4,825 × 10⁻⁴ und null nichtendliche Werte. [PCM-Vergleich VSTi-Synth](../out/qa/dsp-k3/VSTi-Synth-PCM-Vergleich.csv) Die 17 Slot-State-Paare blieben in beiden Ausführungsarten zwischen dem Speichern vor und nach dem Export bytegleich. Eine erste isolierte Vorbereitung während des parallelen Debug-Builds meldete nicht verfügbare Instanzen. Dieser Befund trat in der erneuten Prüfung nach Ende des Builds nicht auf. [Nativ](../out/qa/dsp-k3/results/k3-windows-release/reference-export/VSTi-Synth-QA-native/) · [Isoliert](../out/qa/dsp-k3/results/k3-windows-release/reference-export/VSTi-Synth-QA-isolated/)

Der native getaktete Graph bestand bei 480 Frames für QA project A und VSTi-Synth QA jeweils 65 Sekunden. QA project B erreichte die externe 10-ms-Frist in allen 1.479 erfassten Callbacks. Eine interne Worker-Fristverletzung verursachte 829 stummgeschaltete Frames und den Schutzstopp nach 14,79 Sekunden. EDM, Trance und Stress überschritten mindestens einmal das Callback-Budget. [Rohdaten der musikalischen Referenzen](../out/qa/dsp-k3/results/k3-windows-release/reference-retry/)

Die abgeleitete Mixed-QA-Kopie verbindet die VSTi-Synth-Instrumente und die Effekte der Referenz mit der Sampler- und SoundFont-Spur sowie einer zusätzlichen PCM-Audiospur. Die Kopie bestand bei MANUAL 4 und 480 Frames nativ und isoliert je 65 Sekunden. [Projektkopie](../out/qa/dsp-k3/results/k3-windows-release/reference-fixture/Mixed-QA/project.opendaw)

QA project B wurde nach der Matrix mit derselben Projektkopie erneut nativ bei 480 Frames ausgeführt. K.2 bestand 65 Sekunden mit maximal 6,619 ms. K.3 bestand die Wiederholung ebenfalls über 65 Sekunden mit maximal 6,597 ms. Der zuvor beobachtete Schutzstopp trat bei der Wiederholung nicht auf. [K.2](../out/qa/dsp-k3/results/k2-windows-reference/synthetic/QA project B-native-480-4/realtime.csv) · [K.3](../out/qa/dsp-k3/results/k3-windows-reference-control/synthetic/QA project B-native-480-4/realtime.csv)
