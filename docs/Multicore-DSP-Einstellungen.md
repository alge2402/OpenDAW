# OpenDAW 1.0.1 – Multicore-DSP-Einstellungen

Öffne **Optionen → Audio → Multicore-DSP**. Im Abschnitt **System und Audiogerät** stehen das CPU-Modell, physische Kerne, logische Prozessoren, Prozessorgruppen und die dem Prozess verfügbaren Ressourcen. Bei laufendem Audio zeigt OpenDAW Samplerate, Puffergröße in Frames und Callback-Zeitbudget an. Bei 48 kHz und 480 Frames stehen pro Callback 10 ms zur Verfügung.

## Echtzeit und Offline-Export

| Modus | Ausführung |
| --- | --- |
| SERIAL | Die Verarbeitung läuft seriell mit null lokalen DSP-Workern. |
| AUTO | Die Engine wählt die Anzahl der Worker anhand verfügbarer Prozessorressourcen und parallelisierbarer Knoten. |
| MANUAL | Die Worker-Auswahl verwendet das Limit der Engine für den jeweiligen Einsatz. Die effektiv verwendete Anzahl steht unter der Auswahl. |

Echtzeit-Wiedergabe und Offline-Export haben eigene Modi und Worker-Zahlen. Für Echtzeit zeigt der Dialog die gespeicherte Anforderung, den aktiven Modus und die aktiven Worker. Für Offline zeigt er die Engine-Schätzung für den aktuellen Projektgraphen bei der im Dialog genannten Standard-Export-Samplerate. Sobald ein Export angelaufen ist, erscheint zusätzlich die effektive Worker-Zahl des zuletzt gestarteten Exports. Dessen tatsächliche Samplerate und Graph bestimmen die reale Auswahl.

Unter **DSP-Kategorien** lassen sich Audio-Spuren, native Sampler, SoundFonts, VSTi-Instrumente und VST-FX-Effekte einzeln für die Parallelverarbeitung freigeben. Deaktivierte Kategorien laufen seriell. Bei VST3 bleiben die Einschränkungen der Engine für Threading, Plugin-Blockaden und Zustandszugriff wirksam. [Kompatibilität](Multicore-DSP-Kompatibilitaet.md)

## Übernehmen und Moduswechsel

**Übernehmen** validiert und speichert beide Modi, Worker-Zahlen sowie Kategorien in der bestehenden `dsp.json` im OpenDAW-Profil. Der Start lädt und validiert diese Datei. Ohne gespeicherte Konfiguration startet OpenDAW im Modus SERIAL. **Abbrechen** verwirft den Entwurf und lädt die zuletzt gespeicherten Werte. **Standard wiederherstellen** lädt die Standardwerte als Entwurf. Mit **Übernehmen** werden sie für den nächsten Start gespeichert.

Bei laufendem Transport wird ein Echtzeitwechsel standardmäßig bis zum Stopp zurückgestellt. Mit der Option für Live-Wechsel kann OpenDAW die Änderung während der Wiedergabe anfordern. Die Engine wartet auf die sichere Freigabe am Blockübergang. Falls ein Worker noch in einem verspäteten Plugin-Aufruf steht, zeigt der Dialog den ausstehenden Wechsel und den Grund. Die bisher aktive Konfiguration bleibt sichtbar, bis die Engine den Wechsel bestätigt. Fehler bei der Erzeugung des Pools oder beim Speichern werden als Text angezeigt. [Regeln für den Gerätepipeline-Wechsel](Multicore-DSP-Verarbeitungsmodi.md)
