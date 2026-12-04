# VST3-Hosting in OpenDAW 0.8.0

Aktueller Reparatur- und Teststand: [Scanner und Plugin-Lebenszyklus](VST3_LIFECYCLE_FIX.md).
Neue Instanzen durchlaufen eine begrenzte Vorbereitung im Hilfsprozess. FM8/FM8 FX
sind in der untersuchten Installation weiterhin nicht als ladbar validiert.

Die Untersuchung und Korrektur der `NormalisableRange`-Assertion ist in
[NORMALISABLE_RANGE_FIX.md](NORMALISABLE_RANGE_FIX.md) dokumentiert.

OpenDAW lädt echte 64-Bit-VST3-Instrumente und Audioeffekte über den vorhandenen
JUCE-Adapter. Die eigenen QA-Plugins verarbeiten echte Audiosamples. Es werden
keine kommerziellen Plugins oder SoundFonts mitgeliefert oder heruntergeladen.
Beim Start wird die Registry im Hintergrund geladen und ein inkrementeller Scan
gestartet. Unveränderte Module werden aus derselben Registry übernommen, neue oder
geänderte Module isoliert validiert. Zusätzlich stehen manuelle inkrementelle und
vollständige Scans bereit. Details: [INCREMENTAL_VST3_SCAN.md](INCREMENTAL_VST3_SCAN.md).

Stabilitätskorrektur vom 03.11.2026: Der Scanner liest und speichert seine Registry
auf einem eigenen Worker und veröffentlicht unveränderliche Status-Snapshots.
Start, Abbruch und Freigabe führen keinen GUI-seitigen `join` oder Registry-I/O
aus. Der separate Hilfsprozess besitzt eine laufende JUCE-Nachrichtenschleife;
Windows verwendet Unicode-Argumente und ein Kill-on-close-Job-Objekt, das auch
Plugin-Kindprozesse einschließt. Timeout-Überwachung führt keine Dateizugriffe aus.
Die Registry wird über eine temporäre Datei atomar ersetzt. Fehlgeschlagene und
unterbrochene Kandidaten werden bei unveränderter Dateisignatur übersprungen;
Dateiänderungen oder ein expliziter Rescan lösen einen neuen Versuch aus.
Benutzerabbruch beschädigt keine früheren Ergebnisse.
Praxistests und Grenzen stehen in [STABILITY_FIXES.md](STABILITY_FIXES.md).

## Bedienung

1. `Plugins → VST3-Browser / scannen / Instrumente…` öffnen. Standardordner
   scannen oder über `Ordner…` einen eigenen Ordner hinzufügen. Ein einzelner
   `.vst3`-Pfad kann ebenfalls geprüft werden. Der Zustand jedes Eintrags bleibt
   sichtbar. Fehlerhafte Einträge werden beim normalen Scan übersprungen;
   `Eintrag neu prüfen` startet einen gezielten neuen Versuch.
2. Über Suche, Hersteller, Typ, Kategorie und Favoriten filtern. Den Zielkanal
   auswählen. Eine Instrumentenklasse wird einer MIDI-Spur zugewiesen; eine
   Effektklasse wird als Insert geladen. Die Auswahl von SoundFont oder Sinus
   im bisherigen Instrumentenbrowser entfernt die VST3-Instrumentenzuordnung,
   ohne Noten oder Clips zu ändern.
3. Im Mixer öffnet `FX` die Insert-Liste. Hier bleiben Reihenfolge, Name,
   Bypass und Löschen verfügbar. `VST3 laden / Parameter` öffnet den Browser für
   den ausgewählten Slot. `Editor` öffnet den Plugin-Editor. Plugins ohne eigenen
   Editor erhalten einen generischen Parametereditor.
4. Im Browser unten den gespeicherten Plugin-Slot und einen Parameter wählen.
   Der Wert ist normalisiert auf 0…1; Darstellung in Hersteller-Einheiten ist
   eine spätere Erweiterung. Angezeigte Werte folgen dem Renderzustand, ohne
   dafür Song-Befehle oder Undo-Schritte zu erzeugen.
5. Den bisherigen Arranger-Automationsbereich öffnen und `Pluginautomation`
   aktivieren. Slot und automatisierbaren Parameter wählen. Doppelklick erzeugt
   einen Punkt, Ziehen verändert Zeit/Wert, Entf oder Rechtsklick löscht einen
   Punkt. Das Raster beträgt eine Viertelnote; die gespeicherten Ticks bleiben
   exakt. Die gemeinsame API erlaubt auch Punkte zwischen Rasterlinien.
6. Der Automationsmodus gehört weiterhin zum Kanal: Off verwendet Grundwerte,
   Read liest Kurven, Write liest Kurven und zeichnet bewusste Reglergesten auf.
   Write gilt bei laufendem Transport. Ein Drag am Browser-Regler ist ein Take
   mit genau einem Undo-Schritt; unterstützte Editor-Gesten werden ebenfalls
   übernommen. Normale Grundwertänderungen bleiben reguläre Song-Befehle.
7. Speichern erfasst die Zustände geladener Instanzen. Fehlende Instanzen
   behalten ihren letzten gespeicherten Zustand. Zur Neuzuordnung den fehlenden
   Slot wählen, die identische Plugin-Klasse am neuen Ort scannen und zuordnen.
   Beim Wechsel auf eine andere Plugin-Klasse wird ein neuer Zustand verwendet.

Ein Instrumentenwechsel löscht keine MIDI-Daten. Entfernen eines Instruments
aktiviert die gespeicherte native Instrumentenauswahl (SoundFont oder Sinus).
Fehlt ein Instrument beim Laden, bleibt diese Auswahl als Fallback verfügbar.
Fehlende Effekte reichen das trockene Signal durch. Bestehende Slots aus alten
Projekten sind weiter Metadaten, bis ausdrücklich ein VST3 zugewiesen wird.

## Module und Datenfluss

```text
GUI / später MCP
       │  CommandService / PluginTransaction / revisionsgeprüfte Abfragen
       ▼
JUCE-freies ProjectState (Format 9, Undo/Redo)
       │  unveränderlicher Snapshot
       ▼
Graph-Worker ── PluginFactory ──► JUCE-/Message-Thread: erzeugen, State, Prepare
       │  vorbereiteter Graph
       ▼
Audio-Callback: bestehender Tick-/Event-Scheduler (960 PPQ)
       │
       ├─ MIDI → VST3-Instrument ────────────┐
       ├─ SoundFont / Sinus ────────────────┤
       └─ vorab decodierte WAV ─────────────┘
                     │
          Track-Inserts in Slot-Reihenfolge
                     │
          begrenzter Spur-Latenzausgleich
                     │
          Kanal-Gain/Pan/Mute/Solo und Meter
                     │ Summe
                 Master-Inserts
                     │
          Master-Gain/Pan und reales Master-Meter
                     │ Ausgangsbegrenzung
                  Stereo-Gerät
```

`src/model/Plugins.cpp` und `PluginCommands/PluginService` benötigen kein JUCE.
`engine/PluginProcessor.h` ist die Abstraktion für Prozessor und Factory.
`engine/PluginGraph.cpp` erstellt die unveränderlichen Parameterpläne und
Delay-Speicher. `src/plugins` enthält JUCE, Registry, Scanner-Prozesssteuerung,
Instanzen, Status, Zustandszugriff und Editorfenster. Die Audio-Engine besitzt
keine Abhängigkeit auf VST3-SDK-Typen oder GUI-Komponenten.

Der Worker wartet bei einer Plugin-Erzeugung auf einen Auftrag an den
Message-Thread. Diese Wartezeit liegt außerhalb des Audiothreads. Vorbereitete
Instanzen können über Graphwechsel hinweg weiterverwendet werden. MIDI-
Fingerprints verhindern dabei neue Note-Ons für unveränderte gehaltene Noten.
Delay-Speicher gleicher Größe wird beim Wechsel ohne Allokation durch
Besitztausch übernommen. Ersetzte Instrumente erhalten Note-Off und eine kurze
Übergangsphase. Ausgemusterte Graphen gehen an den Worker, Plugin-Freigaben an
eine auf dem Message-Thread abgearbeitete Entsorgungsliste. Editorfenster halten
ihre Instanz bis nach der Editor-Freigabe am Leben. Beim Shutdown werden zuerst
Editoren und Geräte geschlossen, dann Worker und Graphen entleert.

## Timing, MIDI und Automation

In 0.8 arbeitet jedes Plugin mit **Ein-Sample-Teilblöcken**, vorbereitet mit einer
maximalen Blockgröße von 32. Die Geräteblockgröße bleibt frei wählbar. Es gibt
keinen zweiten MIDI-Scheduler und keinen zusätzlichen festen Blockpuffer.
Note-On/Off und Controller erreichen den zum Tick gehörigen Sampleaufruf.
Tempo, PPQ, Songzeit, Taktart und Play/Stop werden über den JUCE-PlayHead
bereitgestellt. Die Songzeit reagiert auf Seek; der getrennte Geräteframezähler
liefert die Write-Timestamps.

Kurven werden an jedem Sample linear ausgewertet und vor `processBlock`
übergeben. Die tatsächliche Reaktion kann das Plugin intern glätten,
quantisieren oder ablehnen. OpenDAW beansprucht keine höhere Auflösung als
diesen Ein-Sample-Hostpfad und garantiert keine bestimmte interne
Parameterverarbeitung fremder Plugins. Parameter werden durch die stabile
`HostedAudioProcessorParameter`-Kennung adressiert, nicht durch einen
gespeicherten Listenindex.

Controller, Pitch Bend und Druckdaten werden nach dem VST3-Vertrag des Plugins
übermittelt. Für klassische Controller braucht ein Plugin entsprechende
`IMidiMapping`-Zuordnungen. Fehlende Zuordnungen werden gezählt. Program Change
wird nur bei einer vorhandenen Programmliste weitergegeben und benötigt eine
passende VST3-Zuordnung. Es gibt keine künstliche GM-Umsetzung für VST3. F0-SysEx
wird als VST3-Datenereignis weitergegeben; F7-Escape-/Fortsetzungsfragmente sind
weiter im Song und im SMF-Export erhalten, werden aber nicht als vollständige
SysEx-Nachrichten an VST3 ausgeführt. Vom Plugin erzeugte MIDI-Ausgaben werden
gezählt und nicht weiter geroutet. Reine MIDI-Effektplugins ohne Audioausgang
werden mit einem strukturierten Busfehler abgewiesen. Track-Inserts erhalten
Audio und Parameterautomation; MIDI wird an das Instrument geschickt.

Write-Vorschauen laufen über eine feste SPSC-Queue. Der Audiothread versieht
Beginn, Wertänderungen, 20-ms-Zwischenpunkte und Ende mit Songticks. Erst die
Kontrollseite baut daraus eine Kurve und einen atomaren Song-Befehl. Alte
Punkte außerhalb des Bereichs bleiben erhalten; ein Wiederherstellungspunkt
stellt die vorherige Kurve danach wieder her. Seek, fremde Revision oder
Überlauf verwerfen den Take. Automatische Plugin-/Host-Parameterbewegungen aus
dem Renderpfad werden nicht als Benutzeränderungen zurückgeschrieben.

## Grenzen, Latenz und Echtzeit

| Ressource | Grenze |
|---|---|
| Plugin-Zuordnungen pro Song | 64 |
| Inserts pro Kanal | bisherige 32 |
| Native Parameter einer Instanz | eigenes 64-MiB-Parameterbudget; keine pauschale 4096-Zulassungsgrenze |
| Gespeicherte Parameter einer Instanz | 256 |
| Punkte pro Parameterkurve | 1024; zusammen mit Kanalpunkten 16384 pro Song |
| Plugin-State | 2 MiB pro Instanz; 8 MiB pro Song |
| Zustandsabfrage | höchstens 4096 Bytes pro Seite |
| Metadatenabfragen | höchstens 128 Einträge pro Seite |
| Plugin-Transaktion | höchstens 64 Operationen, atomarer Commit |
| MIDI pro Plugin/Sampleaufruf | 2048 Ereignisse, 256 KiB; einzelner Payload 64 KiB |
| Latenz pro Plugin | 0…65536 Samples |
| Spur-Delay-Speicher zusammen | höchstens 128 MiB |
| Write-Queues / Aufzeichnung | 128 Gesten / 1024 Render-Records pro Instanz |

Instrument- und Insert-Latenzen werden pro Spur summiert. Alle Spuren werden
auf die längste parallele Strecke ausgerichtet. Die Master-Kette ergänzt die
gemeinsame Ausgangslatenz. Auch der trockene Bypass-Pfad erhält die passende
Verzögerung. Bypass/Enable werden über etwa 5 ms überblendet. Dynamisch gemeldete
Latenzen lösen eine Zustandsaufnahme und einen vorbereiteten Graphneuaufbau aus;
bis dahin kann kurz die alte Kompensation gelten. Dies ist eine PDC-Grundlage
für Hauptbusse, kein vollständiger Sidechain-/Mehrbus-/Feedback-Ausgleich.
Die Transportanzeige wird nicht um Geräte- und Plugin-Latenzen zurückversetzt.

Mono und Stereo werden ausdrücklich ausgehandelt. Ein Mono-Insert bekommt den
Mittelwert von L/R, ein Mono-Ausgang wird auf L/R dupliziert. Hilfsbusse sind
deaktiviert. Surround, Sidechains und mehrere unabhängige Ausgangsbusse sind in
0.8 nicht verfügbar. Normales Stop sendet Sustain-Up/All-Notes-Off; Plugins und
Inserts werden mit leeren Eingängen weiter verarbeitet, damit Release und Tails
ausklingen können. Ein ausdrücklich geschlossenes Gerät beendet die Ausgabe.
Entfernte Insert-Ketten behalten ihre alten Effekttails nicht unbegrenzt.

Der Host erzeugt, zerstört, lädt und speichert keine Instanzen im Callback.
MIDI-, Parameter- und Delay-Speicher wird vorher angelegt. Der Callback wartet
nicht auf den Zustandszugriff: ein fehlgeschlagener Try-Lock liefert Dry/Silence
und erhöht den Skip-Zähler. Eine Zustandssicherung während der Wiedergabe kann
dadurch einen kurzen Aussetzer verursachen; für ungestörte Takes vorher stoppen.
Die eigens instrumentierten Core-Renderpfade prüfen Heap-Allokationen und
Freigaben einschließlich Graphwechseln. Das ist kein Nachweis für beliebigen
fremden Plugin-Code.

Die Verarbeitung im fremden DLL-/Bundle-Code kann abstürzen, blockieren,
Speicher anfordern oder eigene Dateien/Caches verändern. Das betrifft auch
mitgebrachte Frameworkteile eines Plugins. OpenDAW besitzt **keine Laufzeit-
Sandbox** und behauptet keine Absturz- oder Echtzeitgarantie für solche Plugins.
Plugin-Initialisierung und State-Aufnahme müssen bei manchen Herstellern auf
dem Message-Thread stattfinden und können dort dauern. Ein-Sample-Aufrufe
erhöhen die CPU-Kosten deutlich; große kommerzielle Instrumente und hohe
Instanzzahlen sind nicht als produktionsreif zertifiziert.

## Scanner und Verzeichnisse

Ein Kandidat wird in `OpenDAWPluginScanner` geladen und initialisiert, um auch
die tatsächlichen Hauptbus-Zahlen zu ermitteln. Ergebnisse sind durch Nonce,
Prozessende, Größen- und Modellprüfung abgesichert. Jeder Kandidat erhält einen
neuen Prozess. Die Standardfrist beträgt 60 s; Scan, Vorabprüfung und Host-Laden
sind getrennt konfigurierbar (gezielte Tests verwenden kürzere Budgets). Ein Abbruch beendet
den laufenden Hilfsprozess. Eine Datei muss nach einem Absturz nicht gelöscht
werden; der Registry-Eintrag enthält den Fehler und kann erneut geprüft werden.

Pro Scan höchstens 16 Wurzeln, Tiefe 3, 2048 Verzeichnisse, 32768
Verzeichniseinträge, 1024 Kandidaten und 32 Klassen pro Kandidat. VST3-Bundles
sind Endpunkte der Suche; symbolischen Verknüpfungen wird nicht gefolgt. Die
Registry enthält höchstens 4096 Klassen. Cache, eigene Ordner, Favoriten und
temporäre Scanner-Antworten liegen unter `OpenDAW/out/plugin-data`. Die DAW
verändert keine Plugin-Installationsdateien.

| System | VST3-Wurzeln |
|---|---|
| Windows x64 | `%LOCALAPPDATA%/Programs/Common/VST3`, `%ProgramFiles%/Common Files/VST3`, `VST3` neben der Anwendung |
| Linux | `~/.vst3`, `/usr/lib64/vst3`, `/usr/lib/vst3`, `/usr/local/lib64/vst3`, `/usr/local/lib/vst3`, `vst3` neben der Anwendung |
| macOS | `~/Library/Audio/Plug-Ins/VST3`, `/Library/Audio/Plug-Ins/VST3`, `Contents/VST3` im App-Bundle |

`/Network/Library/Audio/Plug-ins/VST3` ist ein weiterer macOS-Standardort und kann
ausdrücklich als eigener Ordner gewählt werden. Er wird nicht automatisch als
Netzwerksuche gestartet. Die Orte folgen der
[Steinberg-Dokumentation](https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical%2BDocumentation/Locations%2BFormat/Plugin%2BLocations.html).
32-Bit-Plugins werden nicht gebridged.

## Abhängigkeiten und Herstellerkompatibilität

JUCE bleibt auf `a74b024c188339fdfe07b73088e6f6961ff66709`
(8.0.16-security) mit Archiv-SHA256 gepinnt. Das enthaltene VST3-SDK trägt die
MIT-Lizenz von Steinberg; Originalhinweise bleiben in der Abhängigkeit erhalten.
JUCE selbst bleibt AGPLv3 beziehungsweise kommerziell lizenziert. Es wurde kein
neues Audioframework ergänzt. Die QA-Pluginquellen stammen aus diesem Projekt
und enthalten keine fremden Presets oder Samples.

`cmake/PatchJuceVst3.cmake` ersetzt vier wartende Render-Spinlocks durch
Try-Locks. `PatchJuceMidi.cmake` reserviert/begrenzt die VST3-Ereignislisten,
entfernt dort die unnötige interne Sperre unter dem Ein-Consumer-Vertrag,
vermeidet eine temporäre Heap-Kopie langer F0-SysEx und zählt nicht geroutete
MIDI-Ausgaben sowie fehlende Controller-Zuordnungen. Beide Anpassungen werden
reproduzierbar nur im projektlokalen Abhängigkeitsbaum angewendet. Ein externes
`OPENDAW_JUCE_SOURCE_DIR` wird dafür zuerst nach `out/vendor/juce` kopiert.

Native Instruments dokumentiert VST3-Unterstützung für Komplete Kontrol und
Kontakt in seiner [Kompatibilitätsübersicht](https://support.native-instruments.com/support/solutions/articles/69000879785-native-instruments-vst3-compatibility-of-native-instruments-plug-ins).
OpenDAW stellt die normalen Hauptbusse, MIDI-/Parameterübertragung, PlayHead,
State und Editoranbindung bereit. Installierte Inhalte, Aktivierung und Native
Access bleiben Aufgabe des Benutzers. Es gibt keine undokumentierte NI-API,
keinen automatischen Download und keine S61-MK2-Hardwareanbindung. Kontakt und
Komplete Kontrol wurden in dieser Sitzung nicht tatsächlich geladen; eine
Kompatibilitätsfreigabe für bestimmte NI-Versionen wäre daher unbelegt.

## Build, Tests und nächste Schritte

Siehe [BUILD.md](BUILD.md) und den aktuellen [Validierungsbericht](VALIDATION.md).
Die eigenen Fixtures `OpenDAW QA Gain` und `OpenDAW QA Sine` werden bei
`BUILD_TESTING=ON` als echte VST3-Bundles unter dem Build-Verzeichnis erzeugt und
nicht in Systemordner installiert. Crash/Hang sind absichtlich fehlerhafte
Lademodule für den Scanner, keine nutzbaren Effekte. Integrationstests benötigen
eine Desktop-Sitzung beziehungsweise Xvfb, aber kein physisches Audiogerät.

Für 0.8.1 haben größere zusammenhängende Teilblöcke, weitergehende
Plugin-Performance-/Allocation-Messungen, reale Hersteller-Kompatibilitätstests,
Sidechains/Mehrbusse, ausgebaute PDC, MIDI-Ausgangsrouting und eine optionale
Laufzeit-Sandbox Priorität.


Aktuelle Parameterpagination, DSP-Blockbildung, Zeitbudget-Konfiguration und offene Fremdplugin-Befunde: [VST3_COMPATIBILITY.md](VST3_COMPATIBILITY.md). Geprüfte Metadaten und erfolgreiches Helfer-Prozessende sind getrennte Registry-Merkmale; später Prozessfehler wird nicht als erfolgreicher Scan zugelassen.
