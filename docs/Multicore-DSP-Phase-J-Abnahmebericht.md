# OpenDAW 1.0.1 – Phase J · Linux-Abnahme

**Gesamtstatus PARTIAL.** Windows Debug und Release bestanden jeweils 230 von 230 Fällen, davon 222 H.1-Fälle und acht zusätzliche Prüfungen. Die vollständigen Linux-Erstläufe ergaben GCC Debug 1.701/1.705, GCC Release 1.705/1.705, Clang Debug 1.701/1.705, Clang Release 1.704/1.705. Im vollständigen Clang-Release-Nachlauf bestanden alle 1.705 Fälle. 6 von 6 planmäßigen Audio-Langzeitläufen erfüllten die Stabilitätskriterien.

## Builds und gemeinsamer Quellstand

Ubuntu 24.04.5 x86-64 auf `Ubuntu worker` verwendet GCC 13.3.0 und Clang 17.0.6, jeweils Debug und Release. Die vier vollständigen Testbuilds liegen unter `/home/qa/OpenDAW-1.0.1-Multicore-QA/build/`. Die beiden MSVC-19.52.37035.0-x64-Gegenprüfungsbuilds liegen auf Windows QA unter `out/qa/dsp-j/delivery-debug` und `out/qa/dsp-j/delivery-release`.

Das gemeinsame Quellmanifest umfasst 3.563 Dateien. Der SHA-256-Wert des kanonisch sortierten Manifests lautet `28b282931928d10b32669c6e4b45bf143aea132f806a6c78f7d005912f5bd070`. Die fünf Änderungen gegenüber Phase I betreffen vier Test-Fixtures und einen CTest-Watchdog. Such-, Transport- und Plugin-State-Verhalten des gemeinsamen Produktcodes wurden anhand der vier Phase-I-Befunde analysiert. Die Teständerungen sichern den bestehenden OUT-, Stop- und Wiederanlaufvertrag mit präziseren Assertions. [Regressionen](OpenDAW-Plattformuebergreifende-Regressionen.md)

## Audio, DSP und Projekte

Die Gerätematrix erfasste 56 Wiederholungen in 28 Kombinationen. 52 erfüllten die Stabilitätskriterien. Im Echtzeit-Sweep erreichte MANUAL 4 mit 2.012 µs den niedrigsten P99-Höchstwert über zwei Wiederholungen. Im GCC-Release-Sweep war AUTO mit 1,411 s Median am schnellsten für die 16-Sekunden-Audio-Fixture. Die Werte hängen vom Graphen und dem Profil ab. Die Plattformgrenze bei 480 Frames liegt im gemessenen reinen Audioprofil bei 128 stabilen Spuren auf Ubuntu worker und bei 256 auf Windows QA. Beide Zahlen beziehen sich auf die höchste jeweils stabile getestete Stufe.

[Messreihen und Rohdaten](../out/qa/dsp-j/evidence/results/OpenDAW-Linux-Multicore-Benchmarks.csv)

Die Linux-Referenzmessungen verwenden GCC Release. Clang Release dient als unabhängige Gegenprobe, Debug-Builds zeigen Assert- und Grenzwertbefunde. Die Laufzeitwerkzeuge verwenden private Profile und Testsitzungen. G935 wird über ein ALSA-PulseAudio-PCM angesprochen, ALC1220 im Linearlauf über ein direktes ALSA-PCM. Die Routing- und Benchmarkdaten unterscheiden die im Treiber ermittelten Werte von den angeforderten Konfigurationen. [Audioabnahme](OpenDAW-Linux-Audioabnahme.md) · [Benchmark-CSV](OpenDAW-Linux-Multicore-Benchmarks.csv)

Die sieben Windows-Referenzen und sechs Linux-Pfadkopien wurden erneut mit dem gemeinsamen Projektparser geprüft. Die originalen Plugin-Klassen bleiben erhalten. A-256 lieferte auf Linux bei 48 kHz, 1.024 Frames und vier Workern Audio. Im 14-Sekunden-Lauf gab es zwei Callback-Budgetüberschreitungen. Die sechs weiteren Referenzen bleiben für vollständige native Wiedergabe wegen fehlender Klassen blockiert. Linux-native Projekte decken Audio, Multisample-Sampler, SoundFonts, VST3, gemischte Instrumente, Effektketten, Submix-Automation und gemischt native und isolierte VST3-Instanzen ab. Der größte stabile getestete Umfang wird je Profil in der Messmatrix ausgewiesen.

## GUI, MCP und Plugins

Der MCP-Katalog blieb in allen sechs Builds bytegleich. Das private virtuelle Desktop-Setup deckte native X11-Interaktion und beide Skalierungsstufen ab. Die beiden vorhandenen nativen VST3-Module wurden im Release-Betrieb samt State, Automation und Editoren geprüft. [GUI](OpenDAW-Linux-GUI-Abnahme.md) · [MCP](OpenDAW-Linux-MCP-Abnahme.md) · [Plugin-Kompatibilität](OpenDAW-Linux-Plugin-Kompatibilitaet.csv)

**functional** PASS. Der Wechsel zu einem leeren Projekt gab die vier aktiven Instanzen frei. Die mit Speichern unter angelegte Kopie öffnete anschließend mit vier Plugin-States. Die Wiederholung lief am privaten virtuellen Audioausgang und wartete auf die Übernahme des neuen Graphen. [functional](../out/qa/dsp-j/evidence/results/project-switch-retest-functional/functional.log)

**isolated** PASS. Der Wechsel zu einem leeren Projekt gab die vier aktiven Instanzen frei. Die mit Speichern unter angelegte Kopie öffnete anschließend mit vier Plugin-States. Die Wiederholung lief am privaten virtuellen Audioausgang und wartete auf die Übernahme des neuen Graphen. [isolated](../out/qa/dsp-j/evidence/results/project-switch-retest-isolated/functional.log)

## Langzeit und offene Grenzen

Die Laufbilanz enthält beide realen Vier-Stunden-Tests. Der lineare Test verwendete einen fortlaufenden Audiostream und native SoundFonts. Der Loop-Test erfasste die tatsächlichen Rücksprünge. 30 Minuten lief Clang Release am direkten ALSA-Pfad. Die Ein- und Zwei-Stunden-Läufe fanden am separat dokumentierten virtuellen Wiedergabepfad statt.

**Dexed-Stem-Gleichheit PARTIAL.** Die vier Stem-Paare hatten in beiden Ausführungsarten dieselbe Länge. Die isolierte Ausgabe lag je nach Spur um −32 oder +32 Frames zur nativen Ausgabe versetzt. Das entspricht 0,667 ms Betrag bei 48 kHz. Die verschobene Zeitlage war über alle 2-Sekunden-Fenster stabil. Der RMS-Differenzwert nach Ausrichtung lag bei 0,0000000–0,0002370. Die Wiederholungen im jeweils selben Modus zeigten nur Differenzen in der Rundungsgröße. Mit dem deterministischen OpenDAW-QA-Sine-Kontrollinstrument waren 4 von 4 Paaren bytegleich. Der Dexed-Befund bleibt für die native und isolierte Wiedergabe bestehen. [Stem-Ausrichtung und Wiederholbarkeit](../out/qa/dsp-j/evidence/results/stem-timing-analysis.json)

- Die sechs Windows-Kompositionen mit fehlenden Klassen und die 28 eigenen Linux-Plugin-Module sind BLOCKED. Damit steht die Linux-Abnahme der 990 VSTi-Synth-Presets und Kits aus.
- CHOWTapeModel schlägt im Debug-Scanner fehl. Die Release-Scans und Funktionsläufe sind dokumentiert. Die Lastprüfung mit drei CHOW-Inserts je Spur löste bei 16 Spuren Schutzstopps aus.
- Die Linux-Debug-Budgets und der Clang-Release-Ogg-Erstlauf bleiben in der Erstlaufbilanz sichtbar.
- Light Mode ist NOT SUPPORTED. Der physische Desktop und die subjektive Hörprüfung sind NOT TESTED.

Der Windows-H.1-Befund zu F-32 mit drei Worker-Fristverletzungen und 274 stummgeschalteten Frames, die MANUAL-2-Schutzstopps von QA project B und die damalige GUI-Pause von 942 ms bleiben als Referenzbefunde erhalten. Die neuen Linux-Läufe verwenden andere native Projektprofile. Kontakt- und Massive-State, die NI-Hörabnahme und der ChatGPT-Desktop-End-to-End-Fall behalten ihre dokumentierte Einstufung. [Langzeittests](OpenDAW-Linux-Langzeittests.md)

Der abschließende Abgleich bestätigte die 216 inventarisierten Linux-Originale und externen Dateien. Auf Windows blieben 2.382 Plugin-Dateien und 23 Originalprojektdateien bytegleich. Die QA-Builds, Profile und Sicherungen liegen außerhalb der produktiven Installationspfade. Die langen Audioläufe liefen neben den bestehenden KI-Diensten.

Das vollständige Linux-Archiv enthält CTest-JUnit und Konsolenprotokolle, QA-Projekte, die Messprogramme und Skripte, Screenshots sowie Referenz-WAVs. Das 2,77-GB-Streaming-Asset und die 554-MiB-SoundFont bleiben auf Ubuntu worker. Das Archiv enthält die Prüfsummen und den Generator für das Streaming-Asset. Die Build-Pfade und ihre Prüfsummen sind separat enthalten. [Linux-Evidenzarchiv](../out/qa/dsp-j/phase-j-evidence.tar.gz) · [SHA-256 des Archivs](../out/qa/dsp-j/phase-j-evidence.tar.gz.sha256) · [Windows-Build-Prüfsummen](../out/qa/dsp-j/windows-testbuilds.sha256) · [Linux-Build-Prüfsummen](../out/qa/dsp-j/evidence/results/linux-testbuilds.sha256) · [Linux-Build-Pfade](../out/qa/dsp-j/evidence/results/linux-build-locations.json) · [Windows-Integrität](../out/qa/dsp-j/windows-integrity-final.json) · [Linux-Integrität](../out/qa/dsp-j/evidence/logs/linux-integrity-after.log) · [Quellmanifest](../out/qa/dsp-j/source-manifest.json)

Ein isolierter Wiederholungslauf auf Ubuntu worker lässt sich aus dem QA-Hauptverzeichnis ausführen. Die Skripte verwenden die geprüften Builds, eigene Profile und einen frischen Ergebnisnamen.

```bash
cd /home/qa/OpenDAW-1.0.1-Multicore-QA
phase-j/run/case.sh gcc-release phase-j-rerun-$(date +%s) buses 16 48000 1024 2 4 20 loop
```

Phase K wartet auf gesonderte Freigabe.
