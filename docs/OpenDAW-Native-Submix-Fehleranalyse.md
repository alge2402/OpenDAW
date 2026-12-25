# Fehleranalyse: native Submix-Verarbeitung

**Status: reproduzierbar, Ursache eingegrenzt, Korrektur offen.**

## Beobachteter Fehler

Der vorhandene Windows QA/WASAPI-Nachweis bei 48 kHz, 2.048 Frames und MANUAL 4 meldet nach 15,0108 Sekunden 352 Callbacks, null Gerätefristverletzungen, zwei Worker-Fristverletzungen, 128 stummgeschaltete Frames, null verbleibende aktive Worker und Schutzstopp-Grund 4. Ein weiterer nativer AUTO-Lauf im selben K.3.2-Ausgabestand meldet drei Worker-Fristverletzungen und 320 Stummframes. Ein separat gespeicherter kurzer Lauf derselben Topologie bestand. Der bestehende Bericht nennt zusätzlich den nativen Dauerlauf mit 256 Stummframes; das sind unterschiedliche Läufe und Zählerstände.

## Direkte Messdaten

Zwei gespeicherte Worker-Ereignisse zeigen Worker 3 auf demselben Pool. Beim ersten wurde eine Insert-Fortsetzung 19 µs vor der Deadline begonnen und 214 µs nach dem Start beendet. Beim zweiten waren 117 µs Restzeit vorhanden; die Aufgabe endete 241 µs nach ihrem Start. In beiden Fällen startete die Aufgabe ohne zusätzliche Aufweckverzögerung. Die Frist war während der bereits laufenden nativen Verarbeitung nicht mehr einzuhalten.

Der Pool verwendet den gemeinsamen Callback-DSP-Endpunkt bei 90 % des Callback-Budgets. Für 2.048 Frames bei 48 kHz entspricht das 38,4 ms ab Callbackbeginn. Der Worker-Deadline-Pfad beendet die Einreichung am Ende dieses Fensters und markiert verspätete Verarbeitung. Die Telemetrie protokolliert die echten Fristverletzungen; die Audio-Engine stoppt den Worker-Pool und verwirft den betroffenen Quantenausgang kontrolliert.

Die SHA-256-Werte der acht im K.3.2-Quellcodeabgleich genannten Engine- und Testdateien stimmen in dieser Arbeitskopie weiterhin mit den K.3.2-Werten überein. Es wurde somit kein neuer Engine-Code als vermeintliche Korrektur eingeschleust.

## Einordnung

**Belegt:** Ein nativer Effektauftrag wurde spät in die Restlaufzeit eingereiht und konnte seine nicht unterbrechbare Plugin-Verarbeitung nicht innerhalb der verbleibenden Frist abschließen. Der Pool hatte zu Testbeginn vier Worker. Die isolierte Variante der Projektdatei bestand historisch zehn Minuten. Die K.3.2-Worker- und Scheduler-Unit-Tests bestehen unter Windows Release 26/26.

**Noch nicht belegt:** Ob die späte Fortsetzung hauptsächlich aus seriellen Abhängigkeiten innerhalb einer Buskette, asymmetrischer Plugin-Laufzeit, vorheriger Arbeit im ersten DSP-Batch oder Betriebssystem-Scheduling entsteht. Die vorhandenen Einzelereignisse belegen keine dieser Ursachen allein.

## Bewertung der untersuchten Bereiche

| Bereich | Befund |
| --- | --- |
| Deadline-Behandlung | Funktioniert sichtbar: späte Jobs, Schutzstopp und stille Frames werden gezählt. |
| Worker-Aufwecken | Die zwei protokollierten Jobs starteten zum Einreichungszeitpunkt. Ein Wakeup-Delay ist für diese beiden Events nicht belegt. |
| Abhängigkeiten | Jede Insert-Fortsetzung hängt seriell von ihrem Vorgänger ab. Eine Aufteilung dieser Kette ist ohne DSP-Graph- und PCM-Nachweis nicht freigegeben. |
| Plugin-Sperren und Instanzbesitz | Unit-Tests für verspätete Aufgaben und Instanzwiederherstellung bestehen; die kurze Geräteprotokollprobe enthält keinen Sperrtrace. |
| Puffer und Summierung | Offline-Breitblockvergleiche aus K.3.2 blieben bitgleich; sie bilden den fehlerhaften physischen Lauf nicht vollständig ab. |
| Master-Kette | Im überlieferten Ereignisprotokoll kein Master-Insert als verspäteter Knoten ausgewiesen. |
| Betriebssystem | Ein Einfluss bleibt möglich, ist mit den zwei sofort gestarteten Worker-Aufträgen nicht nachgewiesen. |

## Warum keine Quellkorrektur enthalten ist

Eine pauschale Deadline-Erhöhung, das Ignorieren verspäteter Arbeit oder das Unterdrücken stiller Frames wären keine Korrekturen und wurden nicht vorgenommen. Ein Worker-Abbruch vor dem nächsten Insert würde denselben Block weiterhin fehlschlagen lassen. Der erneute physische Fehlerlauf bestätigt die Reproduktion, enthält aber keinen vollständigen Task-Profiltrace. Ein vergleichbarer Nachherlauf fehlt, da keine Quellkorrektur vorgenommen wurde. Der reproduzierbare Lauf ist dokumentiert unter `../out/qa/dsp-k32-nachabnahme-20261223/physical-reprobe/device/K3.1-08-submix-native-2048-4-exclusive/`.

**Abnahme bleibt `FAIL`.** Diese Analyse markiert keine einzelne Hypothese als behobene Ursache.
