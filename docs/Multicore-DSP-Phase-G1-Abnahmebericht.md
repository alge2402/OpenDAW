# OpenDAW 1.0.1 · Phase G.1

**Teilabnahme auf Windows QA, Windows x64 Debug.** Die Korrekturen betreffen den Zeitbezug verzögerter VST3-Signalwege, den Sampler-Teststack und die Erkennung von Windows-VST3-Bundles. Die vollständige Windows-Skalierung und die endgültige Klärung der früheren JUCE-Lebensdauerassertion bleiben offen. [Windows-Testbuild](../out/qa/dsp-g1/delivery-final/OpenDAW.exe)

## Korrigierte Befunde

- **Native und isolierte Audiowege.** Die frühere RMS-Abweichung von +9,69 % ließ sich auf den tempoabhängigen Ducking-Insert im Bass-Bus eingrenzen. Der Insert erhält jetzt die zum verzögerten Signal gehörende Transportposition. Mit ausschließlich isoliertem Sub Bass und mit OpenDAW QA Sine sind die Stereo-Ausgaben im Diagnosefenster samplegenau gleich. [Audiovergleich](Multicore-DSP-Native-Isoliert-Audiovergleich.md)
- **Sampler.** Das MSVC-Debug-Stackframe des gemeinsamen Testaufrufers sank von 732.264 auf 181.720 Bytes. Alle vier zuvor betroffenen Fälle bestanden auf der regulären Sampler-EXE mit 1 MiB Stackreserve. [Stackanalyse](Multicore-DSP-Sampler-Stackanalyse.md)
- **VSTi-Synth Drums.** Bei Drums fehlt die optionale `Contents/Resources/moduleinfo.json`. Der Scanhelfer liefert für die valide Klasse `EB7E5BDCEED14D2E92C6A9421D43356F` den inneren Modulpfad des Bundles. Die anderen neun Bundles besitzen die Datei und werden im Katalog mit dem Bundle-Pfad gemeldet. OpenDAW erkennt den vorgesehenen inneren Architekturpfad, lehnt Reparse Points für diesen Sonderfall ab und speichert den äußeren Bundle-Pfad. Klassenprüfung, Nonce, Hashprüfung und erfolgreicher Helper-Exit bleiben Teil der Validierung. Die zehn Bundles bestanden den regulären Scannerlauf. [Bundle-Struktur](../out/qa/dsp-g1/bundle-layout.json) · [Finale Scannerläufe](../out/qa/dsp-g1/bundle-validation-final.log)
- **Frühere JUCE-Assertion.** `plugins.load_release` wies das absichtlich hängende `releaseResources` zurück und lud dieselbe Konfiguration im gesunden Wiederholungsversuch. Die frühere JUCE-Assertion ließ sich im Ausgangs-Gegenlauf und in sechs Wiederholungen mit der finalen EXE nicht erneut auslösen. Der Befund bleibt als früherer sporadischer Fehler ohne bestätigte Objektklasse und Ursachenbehebung dokumentiert. Die Assertion-Prüfungen waren aktiv. [Ausgangsreproduktion](../out/qa/dsp-g1/release-before.console.log) · [Wiederholungen](../out/qa/dsp-g1/release-final.log)

## Factory-Presets und Editoren

990 von 990 einzelnen Herstellerpresets und Kits lieferten mit passender MIDI-Sequenz endliche Audioausgabe. Jede bestätigte Preset-ID blieb beim Wiederladen erhalten. Der gespeicherte State und der Audiovergleich stimmten in jedem Fall überein. Alle Stopps wurden verarbeitet. Zwei SuperSaw-Gate-Presets benötigten die zum Preset passende gehaltene Akkordsequenz. [990 Einzelmessungen](Multicore-DSP-VSTi-Synth-Presetabnahme.csv)

Alle zehn Editoren öffneten bei gemessenen 96 DPI. Die separate VST3-Inhaltsvergrößerung wurde mit den Faktoren 1,00, 1,25, 1,50 und 2,00 bei konstanten 96 DPI ausgeführt und jeweils zurückgesetzt. Die Windows-Stufen 125 %, 150 % und 200 % sowie Trefferflächen per Mausklick bleiben offen. [DPI-Bericht](Multicore-DSP-Plugin-DPI-Testbericht.md) · [Kompatibilitätsmatrix](Multicore-DSP-Plugin-Kompatibilitaetsmatrix.md)

## Native Instruments

Die sechs Instrumente wurden nacheinander initialisiert, geöffnet, gerendert und freigegeben. Bei allen sechs Default-Zuständen waren die PCM-Samples endlich und ohne messbares Audio. Der geladene, bereits vorhandene Battery-State lieferte hörbare Percussion. Die übrigen fünf Instrumente benötigen für eine positive Audioabnahme die Auswahl und Bestätigung eines konkreten spielbaren Inhalts.

| Instrument | Initialisierung und Editor | MIDI-Ausgabe in der Probe | Audio | State |
| --- | --- | --- | --- | --- |
| Battery 4 | Bestätigt | 0 Ereignisse | Default stumm. Bestehendes EDM-Kit RMS 0,08087286 und gleicher PCM-Verlauf nach Restore | Kit klanggleich wiederhergestellt, serialisierter State weicht ab |
| Kontakt 8 | Bestätigt | 0 Ereignisse | Default stumm | State speicherbar und ladbar. Rohbytes unterscheiden sich im direkten Roundtrip |
| Massive X | Bestätigt | 0 Ereignisse | Default stumm | Rohbytes im direkten Roundtrip gleich |
| Massive XL | Bestätigt | 0 Ereignisse | Default stumm | Rohbytes im direkten Roundtrip gleich |
| Komplete Kontrol | Bestätigt | 0 Ereignisse | Default stumm | Rohbytes im direkten Roundtrip gleich |
| Maschine 3 | Bestätigt | 0 Ereignisse | Default stumm | State speicherbar und ladbar. Rohbytes unterscheiden sich im direkten Roundtrip |

Die regulären Lifecycle-Fälle speicherten State und öffneten eine frische Instanz. Im Lauf zeigten alle sechs Instrumente Initialisierungs- oder Editor-Pausen zwischen 3,68 und 11,03 Sekunden. Die Pause wird getrennt von den tatsächlichen Geräte- und Worker-Deadlines erfasst. [Reguläre Lifecycle-Läufe](../out/qa/dsp-g1/lifecycle) · [MIDI-, PCM- und State-Protokolle](../out/qa/dsp-g1/ni-editor-midi)

## Erweiterte Windows-Regression

Auf dem finalen regulären Debug-Build liefen alle 222 ausgewählten CTest-Fälle. 207 bestanden im ersten Durchlauf. Zwei weitere Fälle bestanden im gezielten Wiederholungslauf mit identischen Binärdateien, darunter der Sampler-Echtzeittest. Damit sind **209 von 222** Fällen bestanden. Alle 13 verbliebenen Fehler betreffen GUI-Eingaben an Sampler-Fenster. Die Fenster-Tests meldeten fehlende Vordergrundaktivierung, Treffer außerhalb des erwarteten Fensters oder abgelaufene Wartezeiten. Die Zähler umfassen ausschließlich Fälle aus der vereinbarten 222er-Suite. [Erstlauf](../out/qa/dsp-g1/regression-final.xml) · [Wiederholung](../out/qa/dsp-g1/regression-final-recheck.xml) · [Build-Prüfsummen](../out/qa/dsp-g1/regression-final-build.json)

Alle vier Stackfälle, die nativen und isolierten VST3-Transportstopps sowie der MCP-Test mit geöffnetem Leistungsmonitor bestanden. Der Windows-HTTPS/MCP-Fall bestand mit einem kurzen privaten Temporärpfad. `plugins.load_release` bestand im Gesamtlauf und in sechs zusätzlichen Durchläufen. [CTest-Protokoll](../out/qa/dsp-g1/regression-final.ctest.log)

## EDM- und Neon-Referenzläufe

Alle sechs 64-Takt-EDM-Läufe stoppten bei Tick 245.760 am OUT von Takt 65. Die Masterexporte umfassen jeweils 5.585.455 Stereo-Frames bei 48 kHz, entsprechend 116,363646 Sekunden. Die fünf nativen Exporte besitzen denselben SHA-256-Wert. Jeder der 14 normgerecht endlichen, messbar klingenden Stems stimmt paarweise zwischen nativem SERIAL und isoliertem AUTO überein. Nach OUT meldeten alle Läufe null aktive Noten und 0 FS am Ausgang. [Messwerte und Prozessabschlüsse](../out/qa/dsp-g1/phase-g1-measurements.json)

| EDM-Modus | Aktive Worker | Callback-P99 | Gerätefristverletzungen | Worker-Fristverletzungen |
| --- | ---: | ---: | ---: | ---: |
| Nativ SERIAL | 0 | 5,952 ms | 0 | 0 |
| Nativ AUTO | 4 | 3,764 ms | 0 | 0 |
| Nativ MANUAL 2 | 2 | 4,498 ms | 0 | 0 |
| Nativ MANUAL 4 | 4 | 3,790 ms | 0 | 0 |
| Nativ MANUAL 8 | 8 | 3,486 ms | 1 | 0 |
| Isoliert AUTO | 4 | 3,699 ms | 0 | 0 |

QA project A spielte vollständig bis OUT bei Takt 97. Der Stereoexport umfasst 8.640.000 Frames und 180 Sekunden ohne ungültige Samples. Das Gerät verzeichnete bei einem Callback-Budget von 10 ms keine Geräte- oder Worker-Fristverletzung. [Messprotokoll](../out/qa/dsp-g1/reference-neon-final/metrics.json) · [Prozessende](../out/qa/dsp-g1/reference-neon-final/shutdown.json)

## QA project B, Phase 06

Die Modusläufe verwenden dieselbe Projektkopie je Lauf, Windows Audio bei 48 kHz und 480 Frames je Callback. Das Gerätebudget beträgt 10 ms. Der separate AUTO-Offline-Export wurde über das vollständige Projekt abgeschlossen. Er enthält 11.170.909 Stereo-Frames, dauert 232,727271 Sekunden und enthält ausschließlich endliche PCM-Samples. [Phase-G-Baseline](../out/qa/dsp-g/reference-electric/metrics.json) · [Phase-G.1-Export](../out/qa/dsp-g1/reference-electric-auto/metrics.json)

| Lauf | Ende | Callback-P99 | Gerätefristverletzungen | Worker-Fristverletzungen | Dispatch pro Quantum |
| --- | --- | ---: | ---: | ---: | ---: |
| Phase G AUTO, vier Worker | OUT Takt 129 | 7,327 ms | 7 | 3 | offen |
| G.1 AUTO mit parallelem Diagnosebuild | Enginefehler Takt 49 | 5,856 ms | 2 | 1 | offen |
| G.1 AUTO ohne parallelen Build, vier Worker | OUT Takt 129 | 5,010 ms | 1 | 0 | 334,96 µs |
| G.1 MANUAL 2 | OUT Takt 129 | 6,381 ms | 3 | 3 | 502,15 µs |
| G.1 MANUAL 4 | OUT Takt 129 | 5,066 ms | 1 | 0 | 337,07 µs |
| G.1 MANUAL 8 | OUT Takt 129 | 5,033 ms | 2 | 0 | 298,05 µs |
| G.1 MANUAL 4, nur Massive-Slots 64 und 65 seriell | OUT Takt 129 | 5,377 ms | 1 | 0 | 325,83 µs |

Der erste AUTO-Lauf stoppte nach 87,49 Songsekunden. Sein längster Callback dauerte 17,781 ms. Der Abbruch fiel zeitlich mit dem Linken eines separaten Diagnosebuilds zusammen. Die System-CPU-Auslastung lag in diesem Lauf bei 20,34 %, in der Wiederholung bei 13,20 % und bei den drei regulären MANUAL-Läufen bei 13,06 %, 13,51 % und 14,59 %. Die AUTO-Wiederholung erreichte OUT mit einem maximalen Callback von 10,402 ms und null aktiven Noten nach dem Stopp. Höchste beobachtete Worker-Task-Dauern betrugen bei MANUAL 2, 4 und 8 jeweils 5,151, 4,536 und 5,814 ms. Der Dispatch-Zähler misst die Dispatch-Phase einschließlich der Wartezeit auf die reservierten Worker-Aufgaben. [Erster AUTO-Lauf](../out/qa/dsp-g1/reference-electric-auto/final-diagnostics.json) · [AUTO-Wiederholung](../out/qa/dsp-g1/reference-electric-auto-repeat/metrics.json) · [Messdaten aller Modi](../out/qa/dsp-g1/phase-g1-measurements.json)

Die State-Lock-Zähler der Massive-Slots 64 und 65 waren im ersten AUTO-Lauf beim Start bereits bei je 96 und stiegen während des Abspielens nicht. Die regulären MANUAL-Läufe zeigten ebenfalls keinen Zuwachs in den beobachteten Massive- und Kontakt-Slots. Kontakt meldete beim Laden einen fehlenden Preset-Slot und fehlende Modulationsobjekte `LFO_CUTOFF1` und `LFO_CUTOFF2`. Die Meldungen treten vor dem Playback und erneut bei der separaten Offline-Initialisierung auf. [Kontakt-Protokoll](../out/qa/dsp-g1/reference-electric-auto/probe.log) · [Instanzzähler](../out/qa/dsp-g1/reference-electric-manual4/plugin-counters-after.json)

Der private Vergleichsbuild verarbeitete ausschließlich die beiden Massive-Instanzen in den Spuren Mid Bass und Synth Bass auf dem Koordinator. Die übrigen Worker-Aufgaben blieben eingeplant. Geräte- und Worker-Fristverletzungen waren im Vergleich zu regulärem MANUAL 4 gleich. Der Callback-P99 stieg um 0,311 ms. Das rechtfertigt anhand dieses Vergleichs keine dauerhafte Sonderbehandlung für diese Instanzen im regulären Build. [Regulärer Graph](../out/qa/dsp-g1/reference-electric-manual4/dsp-graph.json) · [Vergleichsgraph](../out/qa/dsp-g1/reference-electric-manual4-massive-serial/dsp-graph.json)

## Linux

Die betroffenen Engine- und Plugin-Übersetzungseinheiten sowie der Sampler-Test kompilierten auf Ubuntu worker in isolierten Arbeitsverzeichnissen mit GCC 13.3 und Clang 17.0.6. Die vollständige Linux-Audioabnahme ist weiterhin der gesonderten Freigabe nach Phase H vorbehalten. [Engine und Scanner](../out/qa/dsp-g1/linux-validation.txt) · [Sampler-Test](../out/qa/dsp-g1/linux-validation-sampler.txt)

## Integrität und Prozessende

Der SHA-256-Vergleich für 2.382 erfasste Dateien aus Originalprojekten, Plugin- und Produktivinstallationen sowie referenzierten Ressourcen ergab null Abweichungen und null Lesefehler. Die Wiedergabe- und Exportläufe verwendeten private Arbeitskopien. Die QA-Sitzungen protokollierten das Prozessende je Lauf. [Integritätsprotokoll](../out/qa/dsp-g1/integrity.json) · [Messdaten und Prozessabschlüsse](../out/qa/dsp-g1/phase-g1-measurements.json)
