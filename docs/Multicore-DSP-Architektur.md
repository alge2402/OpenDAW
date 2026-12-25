# OpenDAW 1.0.1 – Multicore-DSP-Architektur

**Phase D · OpenDAW 1.0.1 · Windows x64 Debug**

## Phase D – Gerätecallback und Offline-Export

Der normale Gerätestart übergibt die tatsächliche Samplerate und Puffergröße an die Audio-Engine. SERIAL ist die Voreinstellung. AUTO und MANUAL aktivieren denselben planbasierten Renderpfad, den auch der reguläre Export mit seiner eigenen Einstellung nutzen kann. Projekt- und Graphwechsel veröffentlichen die neue Arbeitslast für AUTO. Eine Änderung der DSP-Konfiguration allein baut weder den Signalgraphen noch Plugin-Instanzen neu auf. [Gerätedienst](../src/devices/JuceAudioService.cpp) · [Engine](../src/engine/AudioEngine.cpp) · [Export](../src/engine/AudioExport.cpp)

Unabhängige residente Audioquellen, Sampler, SoundFonts und VST3-Instrumente können gemeinsam in einem Teilquantum laufen. Geeignete Insert-Ketten folgen in topologischen Schritten. Bei deaktivierter Audio-Kategorie berechnet der Koordinator den residenten Eingang einer parallelisierten Effektkette selbst. Der Mixer verwendet die abgeschlossenen Ergebnisse an denselben Einfügepunkten wie SERIAL. Transport, MIDI-Ereignisse, Automation, PDC, Spurpegel, feste Bus-Summierung, Cluster-Rückwege und Master bleiben in der Verantwortung des Koordinators. [Planer](../src/engine/DspScheduler.cpp) · [Renderpfad](../src/engine/AudioEngine.cpp) · [Mixer](../src/engine/MixerRuntime.cpp)

Die Analyse zählt die tatsächlich geeigneten Kandidaten je Kategorie. Geteilte Instanzen, Streaming, überlappende Clipquellen, Master-/Submix-Inserts sowie spezielle Transportpfade können die Parallelisierung einschränken. Der reguläre Export wendet dieselbe Eignungsprüfung auf jeden tatsächlich gerenderten Graphen an, auch beim Stem-Export. [Einstellungen und Grenzen](Multicore-DSP-Verarbeitungsmodi.md)

## Phase C – Lokaler DSP-Worker-Pool

Der normale Gerätestart und der normale Offline-Export verwenden SERIAL. Ein lokaler Test kann vor Geräte- oder Graphinitialisierung eine feste Worker-Anzahl sowie die zu prüfenden DSP-Knoten auswählen. Der unveränderliche Plan aus Phase B enthält die Reihenfolge der Audioeingänge, Zustandsabhängigkeiten und vorbereitete Teilmengen für diese Tests. [Engine](../src/engine/AudioEngine.cpp) · [Planer](../src/engine/DspScheduler.cpp) · [Testexport](../src/engine/AudioExport.cpp)

| Bereich | Ausführung im Testmodus |
| --- | --- |
| Topologie | Windows ermittelt physische Kerne, logische CPUs, Gruppen, SMT und die Effizienzklassen aus den OS-APIs. Prozessaffinität und CPU-Sets begrenzen die verfügbaren CPUs, soweit die APIs die Auswahl eindeutig melden. Linux verwendet die Affinitätsmaske des aufrufenden Prozess-Threads und die Kerngruppen aus sysfs. Eine heterogene Klassifizierung setzt vollständige, unterschiedliche OS-Kapazitätswerte voraus. |
| Audioquellen | Pro berechtigter Spur kann ein residenter Audioclip bis zu 64 Frames vorab liefern. Die Engine übernimmt Frames und Cursorposition in der bisherigen Reihenfolge. Gestreamte oder mehrfache Clips derselben Spur nutzen die vorhandene Lese- und Mischlogik. |
| Instrumente | Unabhängige residente Sampler, SoundFonts und ausdrücklich getestete VST3-Instrumente können jeweils ein Teilquantum zwischen zwei MIDI-, OUT- oder Release-Grenzen verarbeiten. Der Koordinator stellt MIDI und Transport zu und übernimmt die Ergebnisse an den bisherigen Einfügepunkten. |
| Inserts | Auf geeigneten Audio-Spuren mit residentem Clip rechnet eine Worker-Gruppe die jeweils bereiten Inserts. Jede Stufe wartet auf den unmittelbar vorausgehenden Eingang. PDC, Spurpegel, Summierung, Cluster und Master folgen dem vorhandenen Mixer. |
| Serielle Abschnitte | Loop, Session, Arranger, mehrere Temposegmente, geteilte zustandsbehaftete Instanzen und Übergangsfades bleiben je nach Aufgabentyp beim Koordinator. Die FX-Auswahl setzt zusätzlich einen Eingang ohne laufendes MIDI, Monitor-Signal oder ausklingende Stimmen voraus. Projekt- und Routingformate gelten weiter. |

Der Koordinator erteilt genau eine Lease je Knoten. Die Worker holen freie Indizes derselben Veröffentlichung dynamisch ab. Eine Zustandskante zwischen zwei Benutzern einer Plugin- oder Instrumenteninstanz erzwingt die Reihenfolge auch dann, wenn beide Knoten eigene Audioausgänge haben. Für die ausgewählten Instrumentenknoten müssen die Instanzen zusätzlich exklusiv einer Spur gehören. Die Auswahl der Worker ändert die Track-, Bus- und Masterreihenfolge nicht. [Dispatch](../src/engine/DspDispatch.cpp) · [Worker-Pool](../src/engine/DspWorkerPool.cpp) · [Mixer](../src/engine/MixerRuntime.cpp)

## Phase B – Stand der Abnahme

## Phase B – Implementierter Ausführungsplan

Live-, Preset- und Offline-Graphen erhalten nach der Plugin-Vorbereitung einen unveränderlichen DSP-Ausführungsplan. Der Graph enthält die vorbereiteten Arbeitsdaten, und sein bestehender Publikationspfad übernimmt den Plan an der Rendersegment-Grenze. Das umfasst auch die durch geplante Transportaktionen entstandenen Teilblockgrenzen. Der bestehende serielle Mixer führt weiterhin die produktive DSP aus. In Phase B werden weder neue DSP-Threads gestartet noch Aufgaben aus der Anwendung an einen Worker übergeben. [DSP-Scheduler](../src/engine/DspScheduler.cpp) · [Graphpublikation](../src/engine/AudioEngine.cpp) · [Offline-Graph](../src/engine/OfflineSupport.cpp)

| Teil | Umsetzung |
| --- | --- |
| Signalfluss | MIDI-/Audio-Eingang, Sampler, SoundFont, VST3-Instrument, jeder Insert einzeln, vor-/nachgelagerte Spur- und Busknoten, Cluster-Rückweg und Master. Die vorhandene Cluster-Projektion bestimmt, welche Spuren nur auf dem entfernten Host rechnen. Der Cluster-Rückweg bleibt ein eigener Koordinatorpfad. |
| Abhängigkeiten | Audioeingänge und reine Ausführungsabhängigkeiten sind getrennt. Inserts hängen in ihrer gespeicherten Reihenfolge voneinander ab. Jeder Bus übernimmt die Eingangsliste in der bisherigen Mixerreihenfolge. Eltern- und Zielprüfung werden vor der Planfreigabe durchgeführt, einschließlich Zyklusprüfung. |
| Parallelgruppen | Jede Gruppe enthält Knoten derselben topologischen Stufe. Die Prüfung verwendet Audio-Abhängigkeiten und Kanten für gemeinsam verwendete Instanzobjekte. Knoten mit Koordinatorzustand sind entsprechend markiert. Die größte planbare Worker-Gruppe im Buildstatus bezeichnet mögliche Arbeit, nicht laufende Worker. |
| Instanzbesitz | Der Schlüssel einer veränderlichen Runtime ist ihre Instanzidentität im Graphen. Die erste Verwendung wird Besitzerkennung. Weitere Verwendungen mit derselben Identität werden geordnet. Unterschiedliche Instanzen eines Herstellermoduls werden erst nach ausdrücklicher Kompatibilitätsprüfung für Parallelbetrieb geeignet. |
| Puffer und Summierung | Jeder Knoten hat einen vorbereiteten Stereo-Ausgabebereich für 64 Frames mit Double-Akkumulation. Die Summe folgt der vorbereiteten Reihenfolge unabhängig von der Dispatch-Reihenfolge. Die 64 Frames begrenzen nur die neue Plan-Aufgabe. Das Gerätebuffer- und Legacy-VST3-Adapterverhalten bleiben separat. |
| Routinggrenzen | Lokales Submix-Routing sowie die bestehenden Cluster-Returns sind abgebildet. Allgemeine Aux-Sends, dedizierte lokale Returns und externe VST3-Sidechain-Routen fehlen im vorhandenen Projektmodell. Der Build ändert die Routing- und Projektformate nicht. |

Die automatisierten Plan-Tests führen die vorbereiteten Gruppen mit separaten Puffern aus und prüfen empfindliche Summen, verschachtelte Busse, Effektketten und Ressourcenkonflikte. Produktive Wiedergabe und Export verwenden dieselbe serielle Referenz wie vor der Änderung. [Scheduler-Tests](../tests/DspSchedulerTests.cpp)

## Phase A – Referenz und Entwurf

## Ausgangspunkt

Der JUCE-Gerätecallback ruft `AudioEngine::renderOutputs` auf. Innerhalb des Callbacks teilt `renderInternal` die Verarbeitung für geplante Transportereignisse. `renderSegment` aktualisiert Timeline und MIDI, führt Sample- und Instrumentenzustände fort und ruft pro Sample den Mixer auf. Der Mixer führt Spur-Instrumente und Inserts aus, summiert Kinder vor ihrem Bus und verarbeitet anschließend den Master. Der Graph-Worker bereitet Daten vor und publiziert einen neuen Graphen. Der Audiothread bleibt der einzige lokale Render-Consumer. Offline verwendet OpenDAW einen separaten Engine- und Plugin-Host mit derselben Renderimplementierung. [JuceAudioService.cpp](../src/devices/JuceAudioService.cpp#L208) · [AudioEngine.cpp](../src/engine/AudioEngine.cpp#L642) · [MixerRuntime.cpp](../src/engine/MixerRuntime.cpp#L123) · [AudioExportService.cpp](../src/control/AudioExportService.cpp)

## Vorgeschlagener Renderplan

~~~mermaid
flowchart LR
    T["Timeline, MIDI, Automation und Eingänge"] --> A["Instrument oder Audioquelle A"]
    T --> B["Instrument oder Audioquelle B"]
    T --> C["Instrument oder Audioquelle C"]
    A --> IA["Serielle Insert-Kette A"]
    B --> IB["Serielle Insert-Kette B"]
    C --> IC["Serielle Insert-Kette C"]
    IA --> S["Submix: geordnete Summe und Inserts"]
    IB --> S
    S --> L["Lokale Summe"]
    IC --> L
    L --> J["Cluster-Rückweg und Latenzausgleich"]
    J --> M["Master-Inserts, Gain und Ausgabe"]
~~~

1. **Graph vor dem Callback kompilieren.** Bestehende Spur-/Bus-IDs, Kanten aus `submixId` und die aktuellen Latenzen aus dem Rendergraphen übernehmen. Pro Knoten Eingänge, Ressourcenbesitz und begrenzte Pufferplätze festlegen. Topologische Reihenfolge und Abhängigkeitsstufen bei Graphaufbau ermitteln. `mixerOrder` liefert bereits eine gültige Reihenfolge für den aktuellen Mix. Bei einem ungültigen Graphen den letzten validierten Plan behalten und einen Diagnosegrund veröffentlichen. [RenderGraph.cpp](../src/engine/RenderGraph.cpp#L164) · [Song.cpp](../src/model/Song.cpp#L261)
2. **Ereignisse an den Audiothread binden.** Der Audiothread bleibt Eigentümer von Timeline, Transport, globalen Voice-/Note-Tabellen, MIDI-Sink, Live-Eingang, Aufnahme und Graphwechsel. Pro Teilblock absolute Geräteframes, Songposition, Tempo, Takt, Loop, Modus und geordnete Sample-Offsets publizieren. Auf Workerspuren werden die zustandsändernden MIDI-/Parameterereignisse zusammen mit Audio vom selben Besitzer ausgeführt. Spuren mit noch ungetrenntem Zustand bleiben im seriellen Ausführungspfad.
3. **Knoten je Block oder Teilblock disponieren.** Spur-Instrument, Inserts, Latenzausgleich und Fader in einem Task bündeln, soweit dadurch keine Kante verdeckt wird. Erst bei ausreichender Arbeitsmenge parallele Tasks starten. Die vorhandenen 1-/2-/32-Frame-VST3-Adapter und ihr MIDI-Zeitbezug bleiben bei der ersten Integration erhalten. Eine Änderung der internen VST3-Blockgröße braucht eine eigene Abnahme. [Vst3Host.cpp](../src/plugins/Vst3Host.cpp#L144)
4. **Jeder Task schreibt nur in seine reservierte Ausgabe.** Sobald alle jeweiligen Eingaben vollendet sind, addiert der Bus seine Eingangspuffer in der heutigen festen Reihenfolge. Master-Summe und Pegelnachweise behalten die Abtast- und Summationsreihenfolge. Der PCM-Vergleich muss auch die gegenwärtigen Übergänge von Double-Summen auf Float für Inserts und Verzögerung berücksichtigen. Der Plan behandelt Sidechain als zusätzliche Abhängigkeit von der zugehörigen Quellstufe, sobald ein solcher Signalweg im Modell existiert. Eine zukünftige Feedback-Schleife braucht eine explizit definierte Verzögerung mit Blockgrenze. Ein gerichteter Zyklus ohne definierte Grenze wird abgelehnt. [MixerRuntime.cpp](../src/engine/MixerRuntime.cpp#L123) · [PluginGraph.cpp](../src/engine/PluginGraph.cpp#L82) · [PluginPreparation.h](../src/plugins/PluginPreparation.h)
5. **Graphgeneration und Quieszenz sichern.** Publikation erst am sicheren Teilblockrand. Task, Puffer und Ressourcen gelten für eine eindeutige Plangeneration. Alte und neue Graphen können dieselbe Runtime referenzieren. Der alte Graph darf daher erst nach Bestätigung aller laufenden Tasks und nach dem benötigten Übergangsausklang freigegeben werden. Vor Post-Stop-Play oder Graph-/Moduswechsel muss die alte Generation für alle wiederverwendeten Instanzen abgearbeitet oder stillgelegt sein. [AudioEngine.cpp](../src/engine/AudioEngine.cpp#L583) · [GraphInstruments.cpp](../src/engine/GraphInstruments.cpp#L53) · [GraphSamplers.cpp](../src/engine/GraphSamplers.cpp#L70)
6. **Begrenzte Deadline-Reaktion.** Der Audiothread kann nach eigenem Claim freie Tasks übernehmen und hat eine endliche Frist zur Übernahme des Blockergebnisses. Ein bereits geclaimter, verspäteter Task bleibt einziger Aufrufer seiner Instanz. Ein unvollständiges Ergebnis bleibt unveröffentlicht. Veröffentlichung oder Rücknahme der Blockausgabe geschieht einmal über die Koordinatorgeneration. Noch beschriebene Puffer bleiben belegt, bis der ursprüngliche Worker den Ausstieg bestätigt. Die Vorabreservierung begrenzt die Zahl solcher Blockgenerationen. Für diese Generation wird die definierte sichere Audioausgabe gewählt, beispielsweise Stille mit einem begrenzten Abblendpfad. Ereignisse und Stateful-DSP werden erst nach Quieszenz oder kontrolliertem Reset wieder aufgenommen. Damit bleibt eine Deadline-Verletzung sichtbar, ohne verspätetes PCM oder doppelte MIDI-Zustellung zu erzeugen. Einen synchron blockierenden nativen Aufruf kann ein Threadpool nicht sicher abbrechen. Für diese Klasse bleiben serieller Kompatibilitätsbetrieb oder Prozessisolierung erforderlich.

## Modi, Grenzen und Reihenfolge der Implementierung

| Entscheidung | Vorschlag |
| --- | --- |
| SERIAL | Bestehende Renderreihenfolge und Callback-Funktionen beibehalten. Standard bei der ersten Integration und bei nicht geeigneten Plänen. |
| AUTO | Workerzahl aus physischer/logischer Topologie, verfügbarer Parallelbreite, Callback-Budget, gemessenen Knotenlasten und Dispatch-Kosten ableiten. Bei geringer Arbeit, fehlender stabiler Priorität oder negativen Messwerten seriell. Anpassung mit Hysterese außerhalb des Callbacks und Aktivierung an bestätigter Blockgrenze. |
| MANUAL | Konfigurierte Obergrenze für persistente lokale Worker. Effektiv nutzbare Zahl kann durch Graph, Kategorien und Betriebssystem sinken. Wechsel unterscheidet angefordert, aktiv und fehlgeschlagen. |
| Audio-Spuren und Busse | Audio-Quellen und die eindeutigen Cursors zunächst beim Audiothread halten, anschließend mit geprüfter Ownership an Spur-Tasks übergeben. Bus, Master, jeweils abhängige Inserts und Latenzausgleich bleiben intern geordnet. |
| Native und VST3-Effekte | Für lokale DAW-Effekte die vorhandene Processor-Schnittstelle mit eindeutigem Instanzbesitz nutzen. Der aktuelle Track-/Master-Graph bindet seine tatsächlichen Inserts über die Plugin-Slots. Native DJ-Effekte liegen in einem getrennten Signalpfad. Ihre spätere Nutzung als DAW-Inserts erfordert eine eigene Integration mit Zustands- und Parametertests. [PluginGraph.cpp](../src/engine/PluginGraph.cpp) · [DjNativeEffects.cpp](../src/engine/DjNativeEffects.cpp) |
| Sends/Returns und Sidechain | Der aktuelle lokale Graph besitzt Submix-Zuordnungen und Cluster-Rückwege. Allgemeine Aux-Sends, dedizierte Return-Kanäle und ein externer VST3-Sidechain-Routingpfad sind kein belegter Bestand. Das DAG-Modell sieht Kanten für spätere geprüfte Routing-Funktionen vor. Diese erst nach Freigabe als eigenständige Routing-Erweiterung einplanen. [Projektmodell](../src/model/include/opendaw/model/ProjectState.h) · [PluginPreparation.h](../src/plugins/PluginPreparation.h) |
| Cluster | Netzwerk-Rollen, Synchronisierung, PCM-Epochen und Worker-Compute-Prozesse bleiben im vorhandenen Pfad. Lokaler DSP-Plan übernimmt höchstens die freigegebenen lokalen Knoten. Live-Rückweg und Master behalten dieselbe Zeitbasis. [ClusterStream.cpp](../src/engine/ClusterStream.cpp) · [ClusterProcessing.cpp](../src/bridge/ClusterProcessing.cpp) |
| Offline | Dieselbe DAG-Beschreibung mit eigener Engine, eigenen Zuständen und Puffern. Keine Echtzeitpriorität erforderlich. Renderabbruch und gestartete native Aufrufe getrennt behandeln. Für bekannte blockierende Herstelleraufrufe ist der isolierte Prozess die Abbruchgrenze. |

Nach Freigabe zunächst eine zu SERIAL numerisch geprüfte Block-/Teilblockrepräsentation entwickeln. Danach getrennte, leicht überprüfbare Instrumenten- und Audioknoten parallelisieren. Buskanten und PDC gegen den bestehenden Graphen prüfen. Erst danach native und isolierte VST3-Kategorien freischalten, jeweils auf Basis separater Lifecycle- und PCM-Tests. GUI- und MCP-Zugänge sollen zunächst Diagnose liefern und erst bei sicherer Anwendung schreibbar werden.

## Voraussichtlich betroffene Dateien

| Arbeit | Ausgangsdateien |
| --- | --- |
| Graphkompilierung, Planwechsel und Zeitgrenzen | [RenderGraph.cpp](../src/engine/RenderGraph.cpp) · [RenderGraph.h](../src/engine/include/opendaw/engine/RenderGraph.h) · [AudioEngine.cpp](../src/engine/AudioEngine.cpp) · [AudioEngine.h](../src/engine/include/opendaw/engine/AudioEngine.h) · [GraphMidi.cpp](../src/engine/GraphMidi.cpp) |
| Spur-DSP, Zuspielung und deterministische Reduktion | [MixerRuntime.cpp](../src/engine/MixerRuntime.cpp) · [MidiPlayback.cpp](../src/engine/MidiPlayback.cpp) · [LiveMidi.cpp](../src/engine/LiveMidi.cpp) · [SessionPlayback.cpp](../src/engine/SessionPlayback.cpp) · [PluginGraph.cpp](../src/engine/PluginGraph.cpp) |
| Besitz, Plattform und Offline | [GraphInstruments.cpp](../src/engine/GraphInstruments.cpp) · [GraphSamplers.cpp](../src/engine/GraphSamplers.cpp) · [SampleStreaming.cpp](../src/engine/SampleStreaming.cpp) · [Vst3Host.cpp](../src/plugins/Vst3Host.cpp) · [LocalVst3Processor.h](../src/plugins/LocalVst3Processor.h) · [JuceAudioService.cpp](../src/devices/JuceAudioService.cpp) · [CMakeLists.txt der Engine](../src/engine/CMakeLists.txt) · [AudioExportService.cpp](../src/control/AudioExportService.cpp) |
| Anwendungseinstellungen und Diagnose | [AudioSettings.cpp](../src/ui/AudioSettings.cpp) · [MainComponent.cpp](../src/ui/MainComponent.cpp) · [CommandService.cpp](../src/control/CommandService.cpp) · [DawViewPreferences.cpp](../src/control/DawViewPreferences.cpp) · [Protocol.cpp](../src/bridge/Protocol.cpp) · [Bridge.cpp](../src/bridge/Bridge.cpp) |
| Abnahme an bestehenden Einstiegspunkten | [AudioEngineTests.cpp](../tests/AudioEngineTests.cpp) · [PluginEngineTests.cpp](../tests/PluginEngineTests.cpp) · [SamplerTests.cpp](../tests/SamplerTests.cpp) · [LoopExportTests.cpp](../tests/LoopExportTests.cpp) · [ClusterStreamStabilityTests.cpp](../tests/ClusterStreamStabilityTests.cpp) · [BridgeTests.cpp](../tests/BridgeTests.cpp) |

Die Liste zeigt Prüfpunkte und mögliche Schnittstellen. Konkrete Änderungen hängen von der freigegebenen Abgrenzung für Scheduler, Host und spätere Routing-Erweiterungen ab.
