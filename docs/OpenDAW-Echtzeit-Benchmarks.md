# Echtzeit-Benchmarks

## Geräte und Referenzen

| System | Umgebung | CPU und RAM | Audiogeräte |
| --- | --- | --- | --- |
| Windows QA | Windows 11 Pro, Build 26300, physisch | Core Ultra 9 185H, 16 Kerne und 22 logische Prozessoren, 95,5 GiB RAM | Realtek(R) Audio und HDMI-Audio am LC34G55T |
| Ubuntu worker | Ubuntu 24.04.5 LTS, physisch | Threadripper 2950X, 16 Kerne und 32 Threads, 125 GiB RAM | HDA analog, HDA HDMI, Logitech G935 |
| OpenDAW-Linux-QA | Ubuntu 24.04.5 LTS, Hyper-V | 8 virtuelle Prozessoren, 15 GiB RAM | Keine ALSA-Karte im Gast |

Messergebnisse aus dem getakteten Rendergraph sind von per JUCE ausgelösten Gerätecallbacks getrennt. Das Betriebssystem liefert die tatsächliche Geräteblockgröße. Ein Backend, das die gewünschte Größe nicht liefert, erhält für diese Konfiguration einen eigenen Status. Eine VM-Messung dient als virtuelle Vergleichsgröße.

| Frames bei 48 kHz | Budget |
| ---: | ---: |
| 64 | 1,333 ms |
| 128 | 2,667 ms |
| 256 | 5,333 ms |
| 480 | 10,000 ms |
| 512 | 10,667 ms |
| 1.024 | 21,333 ms |
| 2.048 | 42,667 ms |

Die Matrix umfasst SERIAL, AUTO und verfügbare manuelle Worker-Zahlen 2, 4, 6, 8, 12 und 16. CPU und RSS in den getakteten Rohdaten beziehen sich auf den Hostprozess. Bei isolierter Ausführung läuft ein Teil der CPU-Arbeit in separaten Plugin-Prozessen. Die getakteten Hauptläufe verwenden 65 Sekunden je 480-Frame-Fall und bis zu 15 Sekunden je übriger Blockgröße. Getaktete Tests dokumentieren auch Startverzögerungen, ungültige Samples, Worker-Pool, stumme Frames und Schutzstopps. Durchläufe mit prozessinterner und isolierter VST3-Ausführung haben separate Zeilen. Phase F.1 bleibt eine historische Referenz mit anderen Softwareständen. Bezugsgröße für einen Leistungsgewinn ist SERIAL im gleichen Projekt und auf demselben Rechner.

<!-- k2-result:start -->
### Windows QA · Realtek · 65 Sekunden je Lauf

| Projekt | DSP-Modus | Callbacks | Über 10 ms | Worker-Fristen | Stumme Frames | Max. Zeit | Ergebnis |
| --- | --- | ---: | ---: | ---: | ---: | ---: | --- |
| Basic | SERIAL | 6.501 | 0 | 0 | 0 | 5,093 ms | PASS |
| Basic | AUTO | 6.501 | 0 | 0 | 0 | 5,423 ms | PASS |
| Basic | MANUAL 4 | 6.501 | 0 | 0 | 0 | 5,215 ms | PASS |
| Techno | SERIAL | 5.679 | 4.170 | 0 | 0 | 21,452 ms | FAIL |
| Techno | AUTO | 6.146 | 2.381 | 2 | 1.216 | 23,276 ms | FAIL |
| Techno | MANUAL 4 | 6.389 | 932 | 0 | 0 | 19,561 ms | FAIL |

AUTO hatte bei Techno vier Worker zu Beginn und meldete im Verlauf `awaiting_worker`, danach `pool_suspended`. MANUAL 4 hielt alle vier Worker aktiv und überschritt trotzdem die Gerätefrist. Dadurch sind reine Callback-Überlast und der zusätzliche Schutzpfad bei Worker-Fristverletzung getrennt belegt. Basic bestand zusätzlich in isolierter Ausführung mit MANUAL 4. In 6.500 Callbacks betrug das Maximum 1,788 ms. Techno bestand in isolierter Ausführung mit MANUAL 4 auf demselben Gerät ebenfalls. Alle 6.501 Callbacks hielten die Frist ein, das Maximum betrug 6,651 ms und alle vier Worker blieben aktiv. Die zusätzliche 65‑Sekunden‑Gegenprobe mit dem finalen Release-Build bestand ebenfalls mit 6.501 fristgerechten Callbacks, maximal 6,804 ms und vier aktiven Workern. Die Geräte-API lieferte in diesen Läufen keinen eigenen Dropout-Zähler.

### Ubuntu worker · G935 über ALSA/PulseAudio · 65 Sekunden je Lauf

| Projekt | DSP-Modus | Callbacks | Über 10 ms | Worker-Fristen | Stumme Frames | Max. Zeit | Ergebnis |
| --- | --- | ---: | ---: | ---: | ---: | ---: | --- |
| Basic | SERIAL | 6.500 | 2 | 0 | 0 | 11,131 ms | FAIL |
| Basic | AUTO | 6.500 | 0 | 0 | 0 | 8,867 ms | PASS |
| Basic | MANUAL 4 | 6.500 | 0 | 0 | 0 | 8,924 ms | PASS |
| Techno | SERIAL | 4.475 | 4.475 | 0 | 0 | 20,562 ms | FAIL |
| Techno | AUTO | 5.476 | 4.941 | 3 | 160 | 16,437 ms | FAIL |
| Techno | MANUAL 4 | 5.599 | 3.952 | 2 | 128 | 15,426 ms | FAIL |

Die PulseAudio-Sitzung ordnete den laufenden QA-Prozess dem physischen Logitech-G935-Ausgang zu. AUTO und MANUAL 4 hielten bei Techno vier effektive Worker und beendeten den Transport während des Messfensters nicht.

### Tatsächliche Geräteblockgrößen · Basic · AUTO

Der Windows-Realtek-Ausgang im geprüften Backend lieferte für sämtliche Anforderungen von 64, 128, 256, 512, 1.024 und 2.048 Frames tatsächlich 480 Frames. Diese sechs Fälle sind für die angeforderte Größe als `BLOCKED_REQUESTED_FORMAT` erfasst.

Der Ubuntu worker lieferte am G935 alle sieben angeforderten Größen. Bei 64 Frames traten 1.389 Callback-Überschreitungen, eine Worker-Fristverletzung und 192 stummgeschaltete Frames auf. Bei 128 Frames traten fünf Callback-Überschreitungen auf. Die AUTO-Läufe bei 256, 480, 512, 1.024 und 2.048 Frames bestanden im jeweiligen Messfenster. Der isolierte Basic-Lauf bei 480 Frames mit MANUAL 4 bestand ebenfalls (6.499 Callbacks, maximal 4,884 ms). Mit Techno und derselben Konfiguration überschritten 1.916 von 6.500 Callbacks das Budget. Eine Worker-Fristverletzung verursachte 96 stumme Frames. Das Maximum betrug 11,804 ms. Vier Worker blieben aktiv, und der Transport lief weiter.

### Getakteter Rendergraph · Basic · MANUAL 4 · 480 Frames

| System | Callback p95 | Maximum | Überschreitungen | Worker-Fristen | Ergebnis |
| --- | ---: | ---: | ---: | ---: | --- |
| Windows QA | 3,061 ms | 7,109 ms | 0 | 0 | PASS |
| Ubuntu worker | 6,564 ms | 9,684 ms | 0 | 0 | PASS |
| Hyper-V-Gast | 4,939 ms | 13,272 ms | 3 | 0 | FAIL |

Alle drei Läufe verwendeten dieselbe Projektkopie und auf beiden Linux-Systemen bytegleiche VSTi-FX-Bundles. Der Hyper-V-Gast und Windows QA nutzen denselben physischen Host. Die Ausreißer des Gasts belegen keine alleinige Hyper-V-Ursache. Der isolierte 480-Frame-Lauf im Gast brach nach 5,2 Sekunden ab und verzeichnete 1.120 stummgeschaltete Frames. Der Gast hatte kein Audiogerät für einen Treibervergleich.

### Getakteter Rendergraph · vollständige Techno-Matrix

| System | PASS nativ | PASS isoliert | FAIL | Worker-Zahl nicht verfügbar | Gesamt |
| --- | ---: | ---: | ---: | ---: | ---: |
| Windows QA | 0 | 41 | 71 | 0 | 112 |
| Ubuntu worker | 0 | 0 | 112 | 0 | 112 |
| Hyper-V-Gast | 0 | 3 | 67 | 42 | 112 |

Die drei VM-PASS-Fälle liefen isoliert bei 256 und 1.024 Frames in SERIAL sowie bei 2.048 Frames mit MANUAL 4. Auf Windows QA bestanden bei 480 Frames isoliert SERIAL, AUTO sowie MANUAL 4, 6, 8, 12 und 16. MANUAL 2 verfehlte in diesem Messfenster einmal die Callback-Frist. Die Einzelwerte stehen in der [Benchmarkmatrix](../out/qa/dsp-k2/Benchmarkmatrix.csv). Früh beendete Läufe weisen das erfasste Messfenster und den jeweiligen Abbruchgrund aus.

### Weitere Referenzprojekte · nativ · MANUAL 4 · 480 Frames

| Projektkopie | Windows QA | Ubuntu worker | Hyper-V-Gast |
| --- | --- | --- | --- |
| QA project A | PASS, maximal 7,259 ms | BLOCKED, SoundFonts und NI-Effekte fehlen | BLOCKED, dieselben Abhängigkeiten fehlen |
| QA project B | PASS, maximal 7,045 ms, 14 VST3-Instanzen geladen | BLOCKED, NI-Instrumente fehlen | BLOCKED, dieselben Instrumente fehlen |
| VSTi-Synth QA | PASS, maximal 8,235 ms, alle 10 Instrumentklassen geladen | BLOCKED, VSTi-Synth-Module und `qa.sf2` fehlen | BLOCKED, dieselben Abhängigkeiten fehlen |
| EDM | FAIL, 13 Callback-Überschreitungen | FAIL, 2 Callback-Überschreitungen | FAIL, 120 Callback-Überschreitungen |
| Trance | FAIL, 1.184 Callback-Überschreitungen | FAIL, 21 Callback-Überschreitungen, Schutzstopp | FAIL, 138 Callback-Überschreitungen, Schutzstopp |
| Stress | FAIL, 841 Callback-Überschreitungen, Schutzstopp | FAIL, 20 Callback-Überschreitungen, Schutzstopp | FAIL, 720 Callback-Überschreitungen, Schutzstopp |

Die geplante Dauer dieser getakteten Referenzläufe betrug 25 Sekunden. Laufzeiten mit Schutzstopp waren entsprechend kürzer. Trance und Stress verwenden die nach Prüfung ausgetauschten Phase-F-Kopien `Trance-QA` und `Stress-QA`. Der QA-Runner prüfte die Graph-Abhängigkeiten vor dem Messstart. Die zugehörigen `graph-readiness.csv`-Dateien nennen die fehlenden Ressourcen je Slot.

### Offline-Referenz und Beschleunigung

Je System und Projekt waren die PCM-Daten über alle verfügbaren Modi bytegleich. Das waren acht Modi auf beiden physischen Rechnern und fünf in der VM, jeweils für Basic und Techno. Die Zeiten umfassen den gesamten Export einschließlich Plugin-Vorbereitung.

| System und Projekt | SERIAL | AUTO | Schnellster gemessener Modus | Faktor gegenüber SERIAL |
| --- | ---: | ---: | --- | ---: |
| Windows QA · Basic | 4,616 s | 4,644 s | MANUAL 4 · 4,552 s | 1,014× |
| Windows QA · Techno | 9,079 s | 7,903 s | MANUAL 6 · 7,705 s | 1,178× |
| Ubuntu worker · Basic | 3,345 s | 3,618 s | SERIAL · 3,345 s | 1,000× |
| Ubuntu worker · Techno | 9,890 s | 8,956 s | MANUAL 8 · 8,924 s | 1,108× |
| Hyper-V-Gast · Basic | 3,940 s | 3,474 s | MANUAL 2 · 2,802 s | 1,406× |
| Hyper-V-Gast · Techno | 10,879 s | 9,382 s | MANUAL 6 · 7,518 s | 1,447× |

Die verwendeten Medien stimmen per SHA-256 auf allen drei Rechnern überein. Das sind Momentaufnahmen aus je einem Export pro Modus.
<!-- k2-result:end -->
