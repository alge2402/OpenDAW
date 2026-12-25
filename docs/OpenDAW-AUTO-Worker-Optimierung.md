# AUTO-Worker-Optimierung

AUTO begrenzt die Worker-Zahl anhand der für den Prozess verfügbaren CPUs, der erkannten physischen Kerne und der gleichzeitig renderbaren Quellen oder Insert-Ketten. Echtzeit reserviert zwei CPUs, Offline einen. Kleine oder leichte Echtzeitgraphen können bewusst seriell bleiben. Bei kleinen Puffern beansprucht die Signalübergabe einen größeren Teil des Zeitbudgets. Die Abnahme richtet sich nach den gemessenen Laufzeiten.

K.3 liefert für VST3-Effekte die Anzahl unabhängig ausführbarer residenter Insert-Ketten. Eine serielle Effektfolge zählt als ein Parallelauftrag. Die einzelnen Effekte behalten ihre Knoten-, State- und Laufzeitidentität. Aussagekräftig sind der gemessene Zeitgewinn gegenüber SERIAL und die Anzahl der überschrittenen Fristen bei mehreren Werkereinstellungen.

## Gemessene Empfehlungen

| System | Empfohlene Konfiguration im geprüften Bereich | Offline Basic |
| --- | --- | --- |
| Windows QA | 48 kHz, 480 Frames, AUTO. Basic nativ und Techno isoliert bestanden je 65 Sekunden mit vier wirksamen Workern. | Nativ MANUAL 4 mit 4,289 s gegenüber SERIAL mit 4,429 s. Isoliert lagen SERIAL und MANUAL 4 bei 3,272 s bzw. 3,239 s. |
| Ubuntu worker | 48 kHz, 480 Frames, AUTO nativ für Basic. Dieses Messfenster war frei von Fristverletzungen und Backend-Dropouts. Für Techno besteht keine 480-Frame-Freigabe. | Nativ war SERIAL mit 3,224 s am schnellsten, isoliert AUTO mit 1,924 s gegenüber SERIAL mit 1,952 s. |
| Hyper-V-Gast | MANUAL 4 mit 1.024 Frames für den getakteten isolierten Techno-Graphen. Er lief 65 Sekunden mit maximal 17,601 ms bei einem Budget von 21,333 ms. Mit 16 nativen Instanzen bestand MANUAL 4 auch bei 480 Frames. | Nativ MANUAL 4 mit 2,619 s gegenüber SERIAL mit 2,738 s. Isoliert war SERIAL mit 1,251 s am schnellsten. |

Für die AUTO-Auswahl blieb die numerische Worker-Heuristik erhalten. Die gemessenen Abstände im Basic-Export sind klein und hängen vom Projekt und von der Ausführungsart ab. Die Stufen mit wesentlich mehr Workern lieferten in diesem Projekt keinen durchgängigen Vorteil. Die isolierte Techno-Gerätemessung nutzte auf beiden physischen Systemen vier wirksame Worker. Im VM-Graphen wählte AUTO in den gemessenen 480-Frame-Techno-Fällen zwei.
