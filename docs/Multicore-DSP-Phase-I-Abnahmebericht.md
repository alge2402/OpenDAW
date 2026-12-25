# OpenDAW 1.0.1 – Phase I · Linux-Entwicklung und Abnahme

**Teilabnahme auf `Ubuntu worker` mit Ubuntu 24.04 x86-64.** Vier vollständige Linux-Testbuilds und der native Funktionslauf liegen vor. Offene Regressionsbefunde, fehlende Linux-Plugins und die ausstehende Hör-, Last- und Langzeitabnahme begrenzen die Freigabe. Der Programmstand bleibt 1.0.1. Phase J wartet auf Freigabe.

Pro Konfiguration wurden 1.705 Testfälle ausgeführt. Die belegte Bilanz beträgt 1.698 PASS unter GCC Debug, 1.701 unter GCC Release, 1.700 unter Clang Debug und 1.701 unter Clang Release einschließlich des dokumentierten Export-Nachtests. Vier fehlgeschlagene Fälle ließen sich bereits mit den Windows-H.1-Binärdateien reproduzieren. In beiden Debug-Builds bleibt der Timeout der Sprachsuche. Unter GCC Debug kamen zwei Überschreitungen des Sampler-Zeitbudgets hinzu.

## Quellstand und Builds

Der vollständige H.1-Export wurde in `/home/qa/OpenDAW-1.0.1-Multicore-QA/source` übertragen. Alle 3.562 Dateien des Transfers und die 3.388 Einträge des ursprünglichen H.1-Manifests wurden auf beiden Rechnern geprüft. Die 3.563 Dateien des finalen gemeinsamen Quellstands enthalten 18 dokumentierte Abweichungen zu H.1. Der kanonische Manifest-Hash ist `e49b1748f7ef3c2bec1c41d9232aa80c265191cc07be4f2d82131cf35749cfaa`. Die sieben Windows-Projektkopien und Windows-JUnit-Dateien dienen als QA-Eingaben. Die Windows-Builds wurden auf Windows QA belassen.

GCC 13.3 und Clang 17 bauten Hauptprogramm, Audio-Engine, DSP-Scheduler und -Worker-Pool, Plugin-Scanner, isolierten VST3-Worker, MCP, Cluster, Diagnose- und Testprogramme. Die getrennten Build-Verzeichnisse sind `build/gcc-debug`, `build/gcc-release`, `build/clang-debug` und `build/clang-release`. Die Debug-Prüfungen blieben aktiv. Die Linux-Kataloge bestehen aus je 1.705 registrierten Tests. Der Regressionsbericht gibt Exitstatus, PASS, FAIL und BLOCKED je Konfiguration an. [Buildanleitung](OpenDAW-Linux-Buildanleitung.md) · [Regressionstests](OpenDAW-Linux-Regressionstests.md)

Die Portierung korrigiert Clangs Initialisierung des C39-Editorvorgangs, die Zeitauflösung beim Lesen der DSP-Einstellungen und den Lebenszyklus des isolierten lokalen VST3-Helpers. Der beabsichtigt blockierte Helper wurde bereinigt, die Wiedergabe danach lieferte PCM und der neue Helper gab seinen Plugin-State zurück. Die UTF-8-Korrekturen und die wiederhergestellte Rechtschreib-Fixture beheben die von der UTF-8- und Rechtschreibprüfung gemeldeten Fehler. Die Katalog-, Größen- und Telemetrieprüfungen in den Test-Fixtures folgen den aktuellen Produktverträgen. Die Windows-Seite enthält dieselben Änderungen. Dort wurden gemeinsame Produkt-Übersetzungseinheiten mit MSVC für Debug und Release syntaktisch geprüft.

## Audio und Multicore-DSP

Das native ALSA-Backend wurde mit dem PulseAudio-PCM der bestehenden G935-Route bei 44.100 Hz, 512 Samples und zwei Ausgängen geprüft. Der Gerätewechsel aktivierte zusätzlich einen Eingang. Der reguläre Geräteprüflauf der App erfasste Start, Pufferwechsel, ungültigen Backend-Namen, Wiederanlauf und Schließen. Separate direkte ALSA-Ein- und Ausgabetests am ALC1220 endeten bei 48 kHz mit Status 0. Die Tests messen Gerätezugriff und PCM-Signal. Die Bewertung am realen Ausgang durch eine Person steht aus. JACK und PipeWire haben in dieser Konfiguration keinen aktiven nativen App-Backendpfad. [Audio-Backends](OpenDAW-Linux-Audio-Backends.md)

| Prüfung | Beobachtung |
| --- | --- |
| CPU-Topologie und Threads | AMD Threadripper 2950X, 16 physische Kerne, 32 logische Prozessoren, eine erkannte Prozessorgruppe. Erlaubte CPUs 0–31. Gemessene Audio- und Worker-Threads nutzten `SCHED_OTHER`, Echtzeitpriorität 0. `SCHED_FIFO` wurde bei `RLIMIT_RTPRIO=0` mit `EPERM` abgewiesen. Nominale monotone Timerauflösung 1 ns. |
| Engine und Schutzpfade | 21 gezielte CTest-Fälle bestanden. Darunter persistenter Worker-Pool, Abhängigkeiten, exklusive Leases, Fristerkennung, Schutzstopp, aufgeschobene Ressourcenfreigabe, feste Bus-Summationsreihenfolge und Audio- und MIDI-Loops. |
| Betriebsarten | SERIAL mit 0, AUTO mit 2 und MANUAL mit 4 Workern. Play, Stop, Loop und automatischer OUT-Stopp bei Tick 960 in allen drei Modi. |
| Callback | Der erneute native Kurzlauf auf dem finalen GCC-Release-Stand lieferte 129/129/128 Callbacks je 1,5-s-Fenster. Das kumulative Maximum betrug 8.287 µs bei einem Budget von 11.610 µs. Der Wiederholungslauf mit isolierten VST3-Workern lag bei 1.197 µs. Beide Läufe meldeten null Callback-Fristverletzungen und null Render-Faults. |
| QA-Projekt und Export | Acht Spuren, sieben Clips, neun MIDI-Noten, nativer Sampler und SoundFont, Dexed und CHOWTapeModel. Projekt gespeichert, per Engine erneut gelesen und im regulären Hauptprogramm geöffnet. Der Export mit vier Offline-Workern ergab 768.000 Stereo-Frames bei 48 kHz, PCM S16_LE. |

Das native QA-Projekt wurde eigens für Phase I mit lokalen Linux-Ressourcen erstellt. Die Messanwendung verwendet dieselben Projekt-, Geräte-, Engine- und Plugin-Host-Komponenten aus GCC Release wie der Testbuild. Ein zweiter Lauf startete beide Plugins in separaten Helper-Prozessen. [Nativer Funktionslauf](../out/qa/dsp-i/evidence/results/native-functional-final/functional.log) · [Isolierter Funktionslauf](../out/qa/dsp-i/evidence/results/native-isolated-final/functional.log) · [WAV-Analyse](../out/qa/dsp-i/evidence/results/native-functional-final/ffprobe.json)

## Oberfläche

Die App wurde in einer isolierten Xvfb-Sitzung mit Xfwm bei 96 und 144 DPI geprüft. Für die Vollansicht wurden 1.200 × 800 und 1.500 × 980 angefordert. Die Anforderung 920 × 660 wurde auf die gemessene Mindestgröße 990 × 766 begrenzt. Alle vier Hauptprogramme wurden regulär gestartet und per X11-Fensternachricht mit Status 0 beendet.

| Bereich | Ergebnis |
| --- | --- |
| Hauptfenster, Arranger, Mixer und Statusleiste | PASS, mit geöffnetem Linux-QA-Projekt |
| Piano Roll, nativer Sampler, SoundFont-Editor | PASS, Öffnen und Anzeige von QA-Inhalten |
| Plugin-Editoren | PASS in GCC Release, Dexed und CHOWTapeModel. Der separate CHOWTapeModel-Debug-Scan bleibt FAIL. |
| Audio-Einstellungen, DSP-Einstellungen und Leistungsmonitor | PASS, geöffnet und mit aktuellem Gerätezustand bzw. Engine-Status erfasst |
| MCP-Berechtigungsdialog | PASS, ausgelöst per `mcp_access_ping` an den regulären OpenDAW-Owner |
| Dark Mode, Fenstergrößen und DPI-Sitzungen | PASS im bereitstehenden dunklen Theme |
| Light Mode | BLOCKED. Der Linux-Testbuild bietet im vorhandenen gemeinsamen Theme keine entsprechende Umschaltung. |

Im Screenshot des geöffneten Inserts-Fensters liegt ein Teil der Unterkante außerhalb des Xvfb-Desktops. Die GUI-Nachweise stammen aus den privaten Xvfb-Sitzungen. [Arranger und Mixer](../out/qa/dsp-i/evidence/results/desktop-project/linux-native-project.png) · [Piano Roll](../out/qa/dsp-i/evidence/results/desktop-project/piano-roll.png) · [DSP-Monitor](../out/qa/dsp-i/evidence/results/desktop-96/dsp-monitor.png) · [144-DPI-Fenster](../out/qa/dsp-i/evidence/results/desktop-144/main-1500x980.png)

## MCP, Plugins und Projekte

Der MCP-Werkzeugkatalog umfasst in allen vier Linux-Builds und in beiden Windows-H.1-Konfigurationen dieselben 461 eindeutigen Werkzeuge. STDIO, lokales HTTP sowie separat eingerichtetes HTTPS wurden geprüft. Die private OpenCode-Konfiguration stellte die Verbindung her. Der Funktionsnachweis erfasst Sitzungen, Berechtigungsdialog, Projekt und Transport, Sampler, SoundFont sowie die 13 DSP-Werkzeuge einschließlich aktueller Worker-Telemetrie. [MCP-Konfiguration](OpenDAW-Linux-MCP-Konfiguration.md) · [Regressionstests](OpenDAW-Linux-Regressionstests.md)

In den aktiven Suchpfaden sind Dexed 1.0.1 und CHOWTapeModel 2.11.4 als native ELF-x86-64-Module vorhanden. In GCC Release bestanden Scan, Wiedergabe, Editor und State-Prüfung. Bei CHOWTapeModel bricht der Debug-Scanner in einer JUCE-Thread-Assertion ab. Alle 18 eigenen VSTi-FX- und alle 10 VSTi-Synth-Linux-Builds fehlen. Für beide Sammlungen liegt ein eigener Build-Auftrag vor. [VST3-Kompatibilität](OpenDAW-Linux-VST3-Kompatibilitaet.md) · [VSTi-FX-Auftrag](../out/qa/dsp-i/VSTi-FX-Linux-Buildauftrag.md) · [VSTi-Synth-Auftrag](../out/qa/dsp-i/VSTi-Synth-Linux-Buildauftrag.md)

QA project A, QA project B Phase 06, das 64-Takt-EDM-QA-Projekt, F-16, F-32, F-64 und A-256 sind als bytegleiche Referenzkopien vorhanden. Alle sieben Kopien und sechs zusätzliche Linux-Pfadkopien bestanden den Projekt-Parser-Rundlauf. Die Zuordnungen verwenden anhand Windows-Pfad und SHA-256 verifizierte Ressourcen. Sechs Projekte bleiben wegen fehlender nativer Plugin-Klassen für vollständige Wiedergabe BLOCKED. A-256 hat keine VST3-Abhängigkeit, seine Medien sind verifiziert und seine Lastmessung ist Phase J zugeordnet. Preset- und NI-Zustandszuordnungen sind inventarisiert. [Projektvergleich](OpenDAW-Linux-VST3-Kompatibilitaet.md)

## Offene Befunde aus Phase H.1

Die H.1-Referenzmessungen bleiben die Grundlage für die folgenden Befunde. [H.1-Abnahmebericht](Multicore-DSP-Phase-H1-Abnahmebericht.md)

| Befund | Status nach Linux Phase I |
| --- | --- |
| F-32 über vier Stunden unter Windows | Drei Worker-Fristverletzungen und 274 stummgeschaltete Frames bleiben offen. Die fehlenden nativen Klassen verhindern die gleiche Referenzwiedergabe. Der kurze native Funktionslauf verwendet ein anderes Projekt. |
| QA project B mit MANUAL 2 | Schutzstopps aus H.1 bleiben offen. Die vollständige Linux-Wiedergabe ist wegen fehlender nativer Modulklassen BLOCKED. |
| GUI-Pause von 942 ms | Bleibt als H.1-Befund offen. Phase I prüfte Fensterfunktionen im isolierten Desktop. |
| Kontakt- und Massive-State und NI-Hörabnahme | Vorausgesetzte native NI-Module fehlen. Der Parser-Rundlauf und die Inventur bestätigen die erhaltenen Projekt- und State-Referenzen. Ein nativer Recall und die Hörabnahme sind BLOCKED. |
| ChatGPT Desktop Ende-zu-Ende | Offen. Phase I prüfte OpenCode sowie die lokalen MCP-Transporte und Dialoge der regulären App. |

## Nachweise und Ablage

Systeminventar und Abhängigkeiten sind separat dokumentiert. Die Startprofile, Rohprotokolle, CTest-JUnit-Dateien, Kompatibilitäts- und Quellmanifeste sowie ELF- und Bibliotheksprüfsummen liegen im QA-Verzeichnis auf `Ubuntu worker`. Eine kopierte Nachweissammlung liegt auf Windows QA. [Systeminventar](OpenDAW-Linux-Systeminventar.md) · [Abhängigkeiten](OpenDAW-Linux-Abhaengigkeiten.md) · [Nachweisarchiv](../out/qa/dsp-i/phase-i-evidence.tar.gz) · [Archiv-Prüfsumme](../out/qa/dsp-i/phase-i-evidence.tar.gz.sha256)

Der abschließende Vergleich prüfte 216 Linux-Bestandsdateien, darunter die Dateien der produktiven Installation, native Plugin-Dateien sowie ausgewählte SoundFonts und Konfigurationen. Auf Windows QA stimmten 2.382 externe Plugin-Dateien, 23 Originalprojekte und der externe SoundFont mit der Inventur überein. Das QA-Verzeichnis enthält eigene Profile und lokale Build-Werkzeuge. Systemweite Pakete und produktive Installationspakete wurden im Rahmen dieser Phase nicht installiert oder erstellt. [Linux-Integritätsprotokoll](../out/qa/dsp-i/evidence/logs/external-integrity-final.log) · [Windows-Integritätsvergleich](../out/qa/dsp-i/windows-integrity.json) · [Quellmanifest](../out/qa/dsp-i/evidence/results/phase-i-source-manifest.json) · [Binärprüfsummen](../out/qa/dsp-i/evidence/results/testbuild-binaries.sha256) · [QA-Skriptprüfsummen](../out/qa/dsp-i/evidence/results/qa-scripts.sha256)
