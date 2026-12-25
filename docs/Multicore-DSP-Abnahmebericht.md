# OpenDAW 1.0.1 – Multicore-DSP-Abnahmebericht

**Phase F · OpenDAW 1.0.1 · Windows x64 Debug**

## Phase F – MCP-Erweiterung für Multicore-DSP

Acht lesende und fünf schreibende DSP-Werkzeuge ergänzen den bestehenden MCP-Katalog. Globale Änderungen verwenden die Einzelbestätigung der DAW und dieselbe Profilkonfiguration wie der Audio-Dialog. Moduswechsel melden den tatsächlichen Aktivierungsstatus. Der Monitor und die Bridge teilen die begrenzte Callback-Telemetrie. [MCP-API](Multicore-DSP-MCP-API.md) · [Berechtigungen](Multicore-DSP-MCP-Berechtigungen.md)

| Prüffeld | Nachweis |
| --- | --- |
| Windows x64 Debug | [OpenDAW 1.0.1](../out/qa/dsp-f/delivery/OpenDAW.exe) · [Build-Protokoll](../out/qa/dsp-f/build.log) |
| Regression und MCP-Verbindungswege | 78 Bestandsfälle und drei zusätzliche Prüfgruppen bestanden, einschließlich des separaten HTTPS-Nachlaufs. [MCP-Testbericht](Multicore-DSP-MCP-Testbericht.md) · [Gesamtlauf](../out/qa/dsp-f/tests-verification.xml) · [HTTPS-Nachlauf](../out/qa/dsp-f/tests-https.xml) |
| Geräte- und Offline-Messung | [Benchmarkvergleich mit Phase E](Multicore-DSP-Benchmarks.md#phase-f--mcp-abfragen-am-laufenden-dsp) |
| Linux-Isolation und Originalschutz | [GCC und Clang](../out/qa/dsp-f/linux-validation.txt) · [Prüfsummen](../out/qa/dsp-f/protection.json) |

Die Freigabe für Phase G steht aus.

**Phase E · OpenDAW 1.0.1 · Windows x64 Debug**

## Phase E – Einstellungen und Leistungsmonitor

Die Multicore-DSP-Einstellungen verwenden die bestehende `dsp.json` und die Worker-Grenzen der Engine. Die Oberfläche zeigt getrennt, welchen Modus das Profil anfordert und welche Runtime gerade aktiv ist. Der nichtmodale Monitor mit Worker-Tabelle und Verlauf ist über das Ansichtsmenü und die Statusleiste erreichbar. Das Lesen der Diagnosewerte erfolgt mit 5 Hz in der Statusleiste und 10 Hz im Monitorfenster. [Einstellungen](Multicore-DSP-Einstellungen.md) · [Monitor](Multicore-DSP-Leistungsmonitor.md)

| Prüffeld | Nachweis |
| --- | --- |
| Windows x64 Debug | [OpenDAW 1.0.1](../out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe) · [Build-Protokoll](../out/qa/dsp-e/build-delivery.log) |
| Einstellungen, Regression und native DPI | 78/78 CTest-Fälle bestanden in 194,69 s. Native Windows-Tests bei 100, 125, 150 und 200 % bestanden mit JUCE-Zoom 1,0. [GUI-Testbericht](Multicore-DSP-GUI-Testbericht.md) · [JUnit](../out/qa/dsp-e/tests-all.xml) |
| Gerätetest und Leistungsdaten | [Referenzprojekte mit geöffnetem und geschlossenem Monitor](Multicore-DSP-Benchmarks.md#phase-e--monitor-geschlossen-und-geöffnet) |
| Linux | Kompilierung im isolierten Prüfverzeichnis mit GCC und Clang. Die vollständige GUI- und Audioabnahme folgt nach Phase H. [Protokoll](../out/qa/dsp-e/linux-validation.txt) |
| Originalschutz | SHA-256-Abgleich für die Originalprojekte und produktive Windows-Binärdateien. [Nachweis](../out/qa/dsp-e/protection.json) |

Die Freigabe für Phase F steht aus.

**Phase D · OpenDAW 1.0.1 · Windows x64 Debug**

## Phase D – Verarbeitungsmodi

Die regulären Geräte- und Offline-Pfade verwenden die zentrale DSP-Konfiguration. Der gewünschte Modus ist dauerhaft im Profil gespeichert. AUTO berücksichtigt die CPU-Topologie und die tatsächlich parallelisierbaren Knoten. MANUAL begrenzt die angeforderte Worker-Zahl gegen die Prozessressourcen. Der Koordinator behält Transport, MIDI und die feste Bus-Summierung. [Konfiguration](Multicore-DSP-Verarbeitungsmodi.md) · [Architektur](Multicore-DSP-Architektur.md#phase-d--gerätecallback-und-offline-export)

| Prüffeld | Ergebnis |
| --- | --- |
| Windows x64 Debug | Produkt- und Dateiversion 1.0.1. [Testbuild](../out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe) · [Build-Protokoll](../out/qa/dsp-d/build-delivery.log) |
| Gerätelebenszyklus und Profil | Die Tests öffnen den regulären Gerätedienst mit drei persistierten Modi. Sie wechseln auf einen zweiten Testendpunkt, auf 44,1 kHz und auf 128 Frames, schließen und starten erneut. Der Neustart übernimmt Realtime-, Offline- und Kategorie-Einstellungen. Das Test-Backend läuft auf einem getrennten Callback-Thread. [JUnit](../out/qa/dsp-d/tests-delivery.xml) |
| Moduswechsel und Quieszenz | Der Engine-Test prüft die sechs Moduswechsel, eine Änderung der manuellen Worker-Zahl, Projektwechsel und Transportstopp. Ein simulierter verspäteter Plugin-Aufruf hält den Wechsel und eine Gerätevorbereitung zurück. Die Tests bestätigen außerdem die Blockfortsetzung nach rechtzeitiger Freigabe, den Stopp bei einem gehaltenen Aufruf und die Wiederverwendung derselben vier Plugin-Instanzen über Live-Wechsel. [JUnit](../out/qa/dsp-d/tests-delivery.xml) |
| Offline und Kategorien | Die Testfixture bestätigt samplegleiche Ausgaben, Aufrufzahlen für gemischte Kategorien und bytegleiche Float32-Exporte in allen Modi. Ein Abbruch im regulären Export veröffentlicht keine Teildatei. [JUnit](../out/qa/dsp-d/tests-delivery.xml) |
| Bestandsregression | 67 frühere Fälle und 9 ergänzende Fälle bestanden im Lieferbuild in 169,48 s. Der zuerst fehlgeschlagene MCP-Transporttest bestand nach Neubau seines Testhosts. [Erster Lauf](../out/qa/dsp-d/tests-all.xml) · [Finaler JUnit-Bericht](../out/qa/dsp-d/tests-delivery.xml) |
| Projektschutz und Installation | Die SHA-256-Werte der beiden Originalprojekte, des Electric-Setup-Projekts und der sechs installierten Programmdateien entsprechen den Phase-C-Referenzen. [Hashprüfung](../out/qa/dsp-d/protection.json) |
| GCC und Clang | GCC 13.3 und Clang 17.0.6 kompilierten neun Engine-Dateien und den Gerätedienst in einem temporären Verzeichnis auf Ubuntu worker. Beide Pool-Smoke-Tests bestätigten 1.024 exklusive Claims, zwei parallele Worker sowie AUTO und einen vor dem Dispatch abgebrochenen Auftrag. Die betroffenen Dateien wurden nach Einführung der Blockfortsetzung nochmals isoliert kompiliert. [Linux-Protokoll](../out/qa/dsp-d/linux-validation.txt) |

### Referenzprojekte auf Windows QA

Windows QA meldet 16 physische Kerne, 22 verfügbare logische CPUs und eine Prozessorgruppe. Der Lieferbuild enthält gegenüber dem letzten Messbuild zwei korrigierte deutschsprachige Export-Fehlermeldungen. Die Bestandsregression und die ergänzenden Tests wurden auf diesem Lieferbuild wiederholt. [Topologietest](../out/qa/dsp-d/tests-delivery.xml) · [Messbuild](../out/qa/dsp-d/provenance.json) · [Lieferbuild-Hash](../out/qa/dsp-d/protection.json)

- **QA project A** erreichte OUT in allen drei Modi. Die Geräte-P99 lag zwischen 3,163 und 3,260 ms ohne Budgetüberschreitungen. Die drei Exporte aus der regulären Messreihe waren bytegleich. Der AUTO-Wiederholungsexport mit vier Offlinethreads war bytegleich mit der direkt seriell gerenderten Phase-C-Referenz. [Messwerte](Multicore-DSP-Benchmarks.md#phase-d--regulärer-gerätestart-und-export) · [PCM-Vergleich](../out/qa/dsp-d/reference-pcm.json)
- **QA project B, Phase 06** erreichte OUT in SERIAL, MANUAL und im finalen AUTO-Lauf. Die Geräte-P99 betrug 10,295 ms seriell, 5,091 ms mit vier manuellen Workern und 5,165 ms mit AUTO. Alle vollständigen 48-kHz-Exporte lieferten 11.170.909 Stereoframes. Die erste AUTO-Wiedergabe stoppte nach einer Worker-Fristverletzung. Die Korrektur behandelt einzelne verspätete Echtzeitblöcke und prüft beim nächsten Callback erneut die Worker-Freigabe. [Reguläre Messläufe](Multicore-DSP-Benchmarks.md#vollständige-läufe)
- **Kontrollierter Live-Wechsel** auf realer Hardware bestätigte MANUAL (2), SERIAL, AUTO (4) und MANUAL (4) innerhalb derselben laufenden Neon-Wiedergabe. Die 14 separaten 25-Sekunden-Vergleiche mit zusätzlichen manuellen Worker-Zahlen sind vollständig protokolliert. [Live-Wechsel](../out/qa/dsp-d/neon-live-switch/switches.json) · [Kurzfenster](Multicore-DSP-Benchmarks.md#wiederholungen-und-manuelle-worker-zahl)


Die C0-Befunde zu Massive-State-Lock, Kontakt-State und schwankender Plugin-Ausgabe bleiben Gegenstand der Plugin-Abnahme. Native In-Process-Plugins können ihre Leases auch nach dem Callback- oder Export-Wartebudget halten. Der sichere Abbau wartet auf die Rückkehr des Plugins. Die vollständige Linux-Audioabnahme ist nach Abschluss der Phasen A bis H vorgesehen. [C0-Befunde](Multicore-DSP-Benchmarks.md#c0--QA project B-vor-der-worker-aktivierung) · [Threading](Multicore-DSP-Threading.md#phase-d--poolwechsel-und-fehlerzustände)

## Phase C – Worker-Implementierung und Qualifizierung

Der lokale Testmodus startet persistente DSP-Worker, erteilt exklusive Leases aus dem vorbereiteten Ausführungsplan und veröffentlicht Ergebnisse nach erfolgreichem Abschluss der Auftragsgruppe. Gerätecallback und Standardexport verwenden SERIAL. Die Testpfade übernehmen Audioquellen, ausgewählte Instrumente und geeignete Insert-Ketten. MIDI, Transport, vorhandene Routingregeln und Mischreihenfolge bleiben auf dem Koordinator. [Architektur](Multicore-DSP-Architektur.md#phase-c--lokaler-dsp-worker-pool) · [Threading](Multicore-DSP-Threading.md#phase-c--veröffentlichung-und-deadline)

| Prüfbereich | Ergebnis |
| --- | --- |
| Windows x64 Debug | Anwendungs- und Dateiversion 1.0.1. Windows QA meldet 16 physische Kerne, 22 verfügbare logische CPUs, eine Prozessorgruppe, SMT und unterschiedliche Effizienzklassen. [Anwendung](../out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe) · [Build und Hashes](../out/qa/dsp-c/provenance.json) |
| C0 – QA project B | Vier vollständige serielle Wiederholungen mit OUT bei Tick 491.520. P99 zwischen 10,761 und 11,182 ms. Vergleichbare PCM-Streuung innerhalb und zwischen A und B. Die Detailsonde ordnet die beobachteten Massive-Aussetzer dem Host-State-Lock zu. [Messwerte](Multicore-DSP-Benchmarks.md#c0--QA project B-vor-der-worker-aktivierung) |
| Scheduler und Lebensdauer | Zehn gezielte Engine-Tests prüfen Topologie, DAG-Summen, gemeinsam benutzte Instanzen, Überlast, Rückgabe von Leases, Stummschaltung, Graph-/Projektwechsel und Shutdown. Das Heap-Audit beobachtet C++-Allokationen und Freigaben während der Test-Callbacks und Worker-Aufgaben. [CTest](../out/qa/dsp-c/tests-core.xml) |
| Audio, Sampler und SoundFont | Der Audio- und die internen Instrumententests stimmen samplegenau mit SERIAL überein. Das gespeicherte und wieder geöffnete Audioprojekt erreicht den OUT-Marker. Sein Float32-Testexport ist bytegleich. Die Loop-Prüfung umfasst den seriellen Fallback im konfigurierten Testpool. [CTest](../out/qa/dsp-c/tests-core.xml) |
| Eigene native VST3-Module | OpenDAW QA Sine und OpenDAW QA Gain liefern mit zwei Workern dieselben PCM-Samples wie SERIAL. Bei beiden Tests werden die zwei Instanzen geladen, verarbeitet und entfernt. [CTest](../out/qa/dsp-c/tests-native.xml) |
| Isoliertes VST3 | Der QA-Synth läuft im vorhandenen Helper mit zwei getrennten Instanzen. Im Test waren Energie und PCM in beiden Modi gleich. Die Metrik erlaubt für unterschiedliche Helper-Taktung eine Energieabweichung bis 10 %. [CTest](../out/qa/dsp-c/tests-isolated.xml) |
| QA project A | 180 s bis OUT bei Tick 368.640 in beiden Modi. P99 3,257 ms seriell und 3,161 ms mit vier Workern. Keine Budgetüberschreitung. Bytegleiche Exporte für die A/B/C-Serienreferenz und für das gepaarte C-Experiment mit identischem gespeichertem Zustand. [Messwerte](Multicore-DSP-Benchmarks.md#c7--messung-am-audiogerät) |
| QA project B, Phase 06 | 5.757 MIDI-Noten und OUT bei Tick 491.520 in beiden Modi. P99 10,379 ms und 424 Trace-Budgetüberschreitungen seriell, 4,932 ms und eine Überschreitung mit vier Workern. Die parallele Offline-Wiederholung nach der Korrektur umfasste alle 11.170.909 Frames. [Messwerte](Multicore-DSP-Benchmarks.md#c7--messung-am-audiogerät) |
| Worker-Matrix | 84 synthetische Läufe mit 8 bis 128 Audioquellen und 0, 1, 2, 4, 8 sowie bei den größeren Graphen 16 Workern. Alle 13.440 Blöcke lagen unter 10 ms mit übereinstimmenden PCM-Prüfwerten. Drei zusätzliche Geräteläufe erfassten den Aufwand mit 1, 2 und 8 Workern. [Messwerte](Multicore-DSP-Benchmarks.md#c6--worker-anzahl-und-synthetische-last) |
| Isolierter Linux-Test | GCC 13.3 und Clang 17.0.6 kompilierten acht betroffene Engine-Übersetzungseinheiten in einer privaten Kopie. Beide Pool-Smoke-Tests führten 1.024 Claims aus und beobachteten zwei überlappende Worker. Die Realtime-Priorität fiel mangels Berechtigung auf den OS-Standard zurück. [Linux-Protokoll](../out/qa/dsp-c/linux-offline-validation.txt) · [Affinitätstest](../out/qa/dsp-c/linux-validation.txt) |
| Regression | 54/54 bisherige Tests in 139,29 s und 13/13 neue Tests auf dem finalen Windows-Build. Darin enthalten sind bestehende Transportstopps, GUI-Follow, Projektwiederherstellung, Offline-Export, Sampler, MCP und die Cluster-Regressionen. [54 bisherige Fälle](../out/qa/dsp-c/tests-regression.xml) · [10 Engine-Fälle](../out/qa/dsp-c/tests-core.xml) · [2 native VST3-Fälle](../out/qa/dsp-c/tests-native.xml) · [1 isolierter VST3-Fall](../out/qa/dsp-c/tests-isolated.xml) |
| Originale und Installationen | Die Hashes beider Projektoriginale und des Electric-Setup-Projekts entsprechen der Referenz. Alle sechs Programmdateien der installierten Windows QA-Version entsprechen ihrem Manifest für Build `42fab4007a90`. [Hashprüfung](../out/qa/dsp-c/protection.json) |

Der erste Testlauf identifizierte einen ungültig vorbereiteten Sampler-Testdatensatz und weitere Aufrufe innerhalb eines bereits verspäteten DSP-Tasks. Der wiederholte Testlauf prüfte den korrigierten Datensatz und den Abbruch zwischen nativen Aufrufen. Ein bereits laufender nativer Aufruf bleibt bis zur Rückkehr im Besitz seines Workers. [Erster Testlauf](../out/qa/dsp-c/tests-core-initial.xml) · [Wiederholung](../out/qa/dsp-c/tests-core.xml)

Die Freigabe für Phase C betrifft den lokalen Testmodus. Natives VST3 kann die sichere Instanzfreigabe bis zur Rückkehr seines DSP-Aufrufs verzögern. In QA project B traten Kontakt-State-Warnungen und State-Lock-Konflikte bei Massive weiter auf. Die PCM-RMS-Differenz von 0,01609 zwischen den C-Exporten liegt in der bei seriellen Wiederholungen bereits beobachteten Größenordnung. Die vollständige Linux-Abnahme sowie Phase D warten auf ihre vorgesehenen Freigaben. [PCM-Auswertung](../out/qa/dsp-c/reference-pcm.json) · [Native Grenzen](Multicore-DSP-Threading.md#phase-c--veröffentlichung-und-deadline)

## Phase B – Stand der Freigabe

Phase B liefert einen unveränderlichen DSP-Ausführungsplan mit topologischen Gruppen, geordnetem Audio-Fan-in, vorbereiteten Puffern und exklusiven Task-Leases. Das bestehende serielle Rendering bleibt die produktive Ausführung. Aufnahme, MIDI-Zeitbasis, Transport, Offline-Export und Cluster-Synchronisierung nutzen ihre bisherigen Einstiegspunkte. Neue DSP-Worker, GUI- oder MCP-Bedienpfade gehören zur nachfolgenden Freigabe. [Implementierung](Multicore-DSP-Architektur.md#phase-b--implementierter-ausführungsplan) · [Threading und Grenzen](Multicore-DSP-Threading.md#phase-b--exklusiver-task-abbruch-und-freigabe)

| Prüffeld | Ergebnis |
| --- | --- |
| Windows x64 Debug | Testbuild vom 18.12.2026, 08:20:01 Ortszeit, Produkt-/Dateiversion 1.0.1. SHA-256 `486e05b875e1d00f08ed47a977a755fe9c49996c0d32b19f935c95ac75623bf1`. [OpenDAW.exe](../out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe) · [Provenienz](../out/qa/dsp-b/provenance.json) |
| Knoten, Routing und Instanzbesitz | **PASS.** Vier gezielte Fälle prüfen unabhängige Gruppen, Effektketten, verschachtelte Busse, getrennte Puffer, feste Summationsreihenfolge, gemeinsam verwendete Synth-/Effektzustände und Routing-Zyklen. |
| Projektwechsel und verspäteter DSP-Aufruf | **PASS.** Im simulierten verspäteten Aufruf bleibt die einzige Lease beim ursprünglichen Ausführer. Die Ausgabe des Callbacks bleibt stumm, der alte Build aktiv und die Instanz in Benutzung. Nach Rückkehr werden der nächste Graph und der herkömmliche 960-Frame-Übergang abgearbeitet, anschließend wird die alte Instanz freigegeben. [Scheduler-JUnit](../out/qa/dsp-b/scheduler-first.xml) |
| QA project A | **PASS.** P99 3,167 ms gegenüber 3,297 ms in Phase A, 0/18.000 Budgetüberschreitungen, OUT-Stopp nach 180,000 s bei Tick 368.640. Identisches Float32-WAV. [Messwerte](../out/qa/dsp-b/neon/metrics.json) · [PCM-Vergleich](../out/qa/dsp-b/neon/phase-a-pcm-compare.json) |
| QA project B, Phase 06 | **PASS** für OUT in der Wiederholung und für vollständigen Float32-Export. **FAIL** für das Echtzeitbudget beider Live-Läufe. Der erste Lauf verfehlte den Marker im QA-Zeitfenster. Die Wiederholung stoppte bei Tick 491.520, P99 10,738 ms und 767/23.273 Budgetüberschreitungen. Der Phase-A-Referenzlauf hatte P99 10,902 ms und 1.038 Überschreitungen. [Erster Lauf](../out/qa/dsp-b/electric/probe.log) · [Wiederholung](../out/qa/dsp-b-recheck/electric/probe.log) |
| Regression | **PASS**, 54/54 in 142,35 s. JUnit enthält exakt alle 50 zuvor in Phase A ausgeführten Tests sowie die vier neuen Scheduler-Fälle. OUT, native und isolierte Transportstopps, GUI-Follow, Restore, Offline-Export, Sampler, MCP und Cluster-Metronom bestanden. [JUnit](../out/qa/dsp-b/regression.xml) · [CTest-Log](../out/qa/dsp-b/regression.log) |
| Originalschutz | SHA-256 der Originale und jeweiligen Projektkopien stimmt in allen drei Phase-B-Läufen überein. [Neon](../out/qa/dsp-b/neon/run.json) · [Electric](../out/qa/dsp-b/electric/run.json) · [Wiederholung](../out/qa/dsp-b-recheck/electric/run.json) |

Die Wiederholung von QA project B wurde bei näher an Phase A liegender Systemlast mit dem identischen Debug-Engine-Build durchgeführt. Der deutlich langsamere erste Lauf bleibt separat dokumentiert. Die beiden Electric-Offline-Dateien haben die gleiche Samplezahl und endliches PCM. Ein numerischer Unterschied bleibt sichtbar. Eine Aussage zur musikalischen Gleichheit oder zur Ursache der Differenz folgt daraus nicht. [Vollständiger Benchmarkvergleich](Multicore-DSP-Benchmarks.md#geräte--und-offline-messung)

### Verbleibende Risiken

- Das gemessene Ergebnis bezieht sich auf den SERIAL-Pfad und die vorbereitete Planverwaltung. Parallele Audioqualität, Worker-Auslastung und Beschleunigung werden erst mit einem aktiven Pool messbar.
- Der unbegrenzt blockierende native In-Process-Aufruf kann vom Host nicht abgebrochen werden. Ein solcher Aufruf hält seine Runtime und den betroffenen Puffer belegt. Bei separater Prozessisolierung ist ein kontrollierter Abbruch technisch möglich. Für Phase C müssen Umschaltung und Geräte-Rekonfiguration vor einer Freigabe für native Plugins an bestätigte Quieszenz gekoppelt werden.
- Allgemeine Aux-Sends, dedizierte lokale Returns und externe VST3-Sidechain-Routen bleiben offen. Bestehende Submix- und Cluster-Routen haben ihre bekannten Zuständigkeiten.
- Ein Windows-Gerätelauf validiert keine Linux-Geräte oder realen Treiber-Dropouts. Die vollständige Plattform- und Lastmatrix und die musikalische Prüfung einzelner VST3-Instrumente stehen weiterhin aus.

**Phase B endet mit diesem Testbuild. Phase C wartet auf eine neue Freigabe.**

## Phase A – Historischer Referenzstand

## Ergebnis der Phase A

Die Analyse des seriellen Audiopfads und seiner gemeinsam genutzten Zustände ist abgeschlossen. Es liegen ein abhängigkeitsbasierter Architekturvorschlag, Regeln für Threading und Worker-Ausfall, ein MCP-Schnittstellenentwurf sowie serielle Referenzbelege für die ausgewählten Projektkopien vor. Die OpenDAW-Produktversion bleibt 1.0.1. Die ausführbare Anwendung, Plugin-Dateien und Originalprojekte waren keine Änderungsziele. Für die Messsonde wurde eine separate Test-EXE in `out/qa/` gelinkt.

| Prüffeld | Ergebnis |
| --- | --- |
| Quell- und Buildzuordnung | Verifiziert: C:-Arbeitskopie und separater Git-Checkout auf `D:`, Debug-EXE/Helper über Hashes, Sonden-Build über Linkplan und Provenienz. [Build und Methode](Multicore-DSP-Benchmarks.md) |
| Signalgraph und Ressourcenbesitz | Verifiziert durch Quellprüfung: ein lokaler Render-Consumer, getrennte Graphaufbereitung, getrennte Helper und Cluster-Worker. [Architektur](Multicore-DSP-Architektur.md) · [Threading](Multicore-DSP-Threading.md) |
| Bereits dokumentierte und neue Plugin-Grenzen | Quellen je Plugin und tatsächlicher Referenzlauf dokumentiert. [Kompatibilität](Multicore-DSP-Kompatibilitaet.md) |
| Multicore-MCP und Einstellungen | Schnittstellenentwurf liegt vor. Scheduler-, Persistenz- und Bedienungsänderungen sind nachgelagerte Phasen. [MCP-API](Multicore-DSP-MCP-API.md) |

| Live und Offline, QA project A | **PASS.** 180,000 s bis OUT, 18.000 Callbacks, null Deadline-Verletzungen und stummer Master nach Stopp. Der Float32-Export hat 8.640.000 Stereoframes und ist bytegleich mit dem früheren seriellen Referenzexport. [Messwerte](../out/qa/dsp-a-20261218/neon/metrics.json) · [Laufprotokoll](../out/qa/dsp-a-20261218/neon/probe.log) |
| Live und Offline, QA project B Phase 06 | **PASS** für OUT, WAV-Export und Prozessende. **FAIL** für das Echtzeitbudget dieser Stichprobe. 1.038 von 23.273 Callbacks lagen im Rohtrace über 10 ms, P99 10,902 ms. Der erfolgreiche Offline-Export enthält 11.170.909 Stereoframes ohne NaN/Inf. Ein Puffer- oder Zustandsproblem darf bei der späteren Abnahme nicht allein aus dieser Gesamtmessung einem konkreten Plugin zugeordnet werden. [Messwerte](../out/qa/dsp-a-20261218/electric/metrics.json) · [Laufprotokoll](../out/qa/dsp-a-20261218/electric/probe.log) |
| Phase-A-Regression | **PASS**, 50/50 ausgewählte CTest-Fälle, 172,48 s bei serieller Ausführung. Bridge/MCP einschließlich `mcp.permissions_gui` und verwaltetem Transport, Restore, VST3-Scanner-Timeout, VST3-Integration, native und isolierte Stop-/Arpeggiatorfälle, Loop-/OUT-/Exportpfade, Sampler-Echtzeit und Cluster-Metronom. Die früher dokumentierte Leak-Assertion trat in diesem Berechtigungsdialog-Lauf nicht auf. [CTest-Log](../out/qa/dsp-a-20261218/regression.log) · [JUnit](../out/qa/dsp-a-20261218/regression.xml) |
| Originalschutz | **PASS.** Die Hashes vor und nach den beiden QA-Läufen stimmen jeweils mit denen der bytegleichen Arbeitskopien überein. [Neon-Kopiernachweis](../out/qa/dsp-a-20261218/neon/run.json) · [Electric-Kopiernachweis](../out/qa/dsp-a-20261218/electric/run.json) |

Die Regression ist eine Auswahl des Windows-Bestands. Sie ersetzt keine vollständige Plattform- oder End-to-End-Abnahme. Die Serienprüfung der Hardwareausgabe, weiterer Puffer und Treiber, physischer Mausklicks/Leertaste, Linux sowie musikalischer Einzelstimmen ist Teil der späteren Abnahme. Für das Parallelziel fehlen aktuelle Messungen, weil Phase A vor der Implementierung endet.

## Risiken für die Implementierungsentscheidung

1. **MIDI, Automation und Stop sind samplegenau gekoppelt.** Der heutige Ablauf ändert gemeinsamen Zustand zwischen Samples. Vor parallelem Rendern braucht es eine geordnete Ereignisübergabe und nachgewiesene Gleichheit des Stop-/Loop-/Seek-Verhaltens. Die vorhandene SERIAL-Referenz und die 180-Sekunden-Grenze von QA project A sind Abnahmepunkte.
2. **Geteilter mutable DSP-Zustand bleibt ein Exklusivrecht.** Runtimes überleben Graphwechsel, und VST3-Module können intern Zustand zwischen mehreren Instanzen teilen. Worker-Timeout führt zu begrenzter, als Fehler gezählter Ausgabe und einer kontrollierten Quieszenz, niemals zur erneuten Bearbeitung derselben laufenden Instanz.
3. **Blockierung durch Fremdcode bleibt im Prozess grundsätzlich möglich.** Native VST3-Threading-Regeln, UI-/State- und Modul-Lifecycle müssen bestehen bleiben. Ein kontrollierter Abbruch eines hängenden Plugin-Aufrufs benötigt eine Prozessgrenze. Cluster-Worker bleiben unabhängig vom lokalen Pool.
4. **Spurparallelität kostet Speicher und Synchronisation.** Ein gemeinsamer Mixpuffer, zusätzliche Threadmigrationen und mehr Worker als wirksame unabhängige Knoten können P99 verschlechtern. Vorab reservierte Ausgabe- und Statistikpuffer, stabile Summenreihenfolge und eine messwertbasierte AUTO-Wahl sind daher Bestandteil des Vorschlags.
5. **Der Umfang der Routing-Erweiterung ist offen.** Lokaler Submix/PDC ist vorhanden. Allgemeine Sends, Return-Kanäle und externer VST3-Sidechain-Pfad benötigen eigene Modell-/Routingarbeit. Die erste Scheduler-Stufe kann mit vorhandenen Kanten geprüft werden.
6. **Windows-Gerätedaten ersetzen keine Linux-Abnahme.** Windows und Linux sollen dieselbe DSP-Implementierung verwenden. Auf Linux müssen Scheduling-Rechte, Gerätetreiber/Puffer, Plugin-Builds und die gesamte Regressionsmatrix separat belegt werden. Eine produktive Installation ist dafür nicht nötig.

## Zur Freigabe

Vorgeschlagener nächster Schritt ist Phase B mit einem unveränderten SERIAL-Referenzpfad, topologischer Planvalidierung und deterministischer Ausführung auf der vorhandenen Routingstruktur. Nach diesem ersten Nachweis kann Phase C getrennte Spuraufgaben in einen persistenten lokalen Pool überführen. Native und isolierte VST3-Kategorien, GUI, MCP und die vollständige Windows-/Linux-Lastmatrix werden anschließend anhand der dokumentierten Kriterien schrittweise abgenommen.

**Phase A endet an dieser Stelle. Die Implementierung wartet auf Freigabe.**
