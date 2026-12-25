# OpenDAW 1.0.1 – Linux-Audio-Backends

| System | Installation und Zustand auf Ubuntu worker | Nutzung in OpenDAW |
| --- | --- | --- |
| ALSA | ALC1220 Analog und Digital, AMD HDMI und USB-Gerät Logitech G935. Eingang am ALC1220 und G935. | Native JUCE-Geräteklasse. Die App listet die über ALSA erkannten PCM-Endpunkte. |
| PulseAudio | Aktiver Benutzer-Dienst 16.1. Standard-Sink G935 Stereo, Standardquelle G935 Mono. Analoge und HDMI-Sinks zusätzlich sichtbar. | PulseAudio über ein vorhandenes ALSA-PCM ist eine mögliche Route des ALSA-Backends. Ein eigener PulseAudio-Typ ist im Build nicht vorhanden. |
| JACK | Laufzeitbibliothek `libjack.so.0`. Kein aktiver JACK-Daemon in der Inventur. | In den vier QA-Konfigurationen ist `JUCE_JACK=0`. Daher kein JACK-Funktionsnachweis. |
| PipeWire | Laufzeitbibliothek `libpipewire-0.3.so.0`. Kein aktiver PipeWire-Audio-Socket im Benutzer-Runtime-Verzeichnis. | Kein eigener PipeWire-Typ und kein PipeWire-Funktionsnachweis. |

Für den physischen ALC1220-Analogpfad öffneten `aplay` und `arecord` das ALSA-Gerät direkt bei 48 kHz, zwei Kanälen und S16_LE. Angefordert wurden 256 Frames pro Periode und ein Treiberpuffer von 1.024 Frames. Der Ausgabetest schrieb eine Sekunde Nullen. Die Eingabedaten gingen direkt an `/dev/null`. Beide Prozesse endeten mit Status 0. Das ist der Nachweis des OS-Gerätezugriffs. Die anschließende OpenDAW-Messung mit Audio-Callback wird getrennt ausgewiesen.

## Threading und Timer

Die Sitzung hatte Zugriff auf alle 32 logischen CPUs und keine effektiven Linux-Capabilities. `RLIMIT_RTPRIO` war 0. Der Aufruf von `sched_setscheduler` mit `SCHED_FIFO` und Priorität 1 wurde für den isolierten Testprozess mit `EPERM` abgewiesen. `clock_getres` meldete für `CLOCK_REALTIME`, `CLOCK_MONOTONIC` und `CLOCK_MONOTONIC_RAW` jeweils nominal 1 ns. Die Auflösung beschreibt den Zeitgeber. Callback- und Worker-Fristen werden separat anhand von Aufrufen und Laufzeiten beurteilt.

Die Rohbefunde liegen unter `logs/alsa-inventory.txt`, `logs/audio-vst-inventory.txt` und `logs/alsa-physical-and-scheduling.log` auf dem Testrechner. Der tatsächliche OpenDAW-Audiopfad und etwaige separate virtuelle Routen werden bei der Messung mit Gerätebezeichnung gekennzeichnet.

## OpenDAW-Callback und Gerätewechsel

GCC Release wählte das ALSA-PCM „Playback/recording through the PulseAudio sound server“. Die App meldete 44.100 Hz, 512 Samples pro Callback, zwei aktive Ausgangskanäle und zunächst keinen Eingang. Gleichzeitig war der physische G935-USB-Ausgang unter `/proc/asound/card2/pcm0p/sub0/hw_params` aktiv. Nach Stop und Neukonfiguration waren zwei Ausgänge und ein Eingang aktiv. Der Gerätezugriff ist technisch gemessen. Eine Hörbeurteilung steht aus.

| Modus | Aktive Worker | Callback-Anzahl im 1,5-s-Fenster | Audio- und Transportergebnis |
| --- | ---: | ---: | --- |
| SERIAL | 0 | 129 | Signal und Loop, automatischer OUT-Stopp bei Tick 960 |
| AUTO | 2 | 128 | Signal und Loop, automatischer OUT-Stopp bei Tick 960 |
| MANUAL 4 | 4 | 129 | Signal und Loop, automatischer OUT-Stopp bei Tick 960 |

Der native Kurzlauf meldete ein Callback-Budget von 11.610 µs, ein beobachtetes Maximum von 3.395 µs und null Callback-Fristverletzungen. Diese Werte betreffen den kurzen Funktionslauf mit dem separaten Linux-QA-Projekt. Die in diesem Prozess abgefragten Audio- und Worker-Threads liefen mit `SCHED_OTHER`, Echtzeitpriorität 0 und erlaubten CPUs 0–31. Der WAV-Export verwendete vier Offline-Worker und ergab 768.000 Stereo-Frames bei 48 kHz.

Die mitgelieferte `--audio-device-probe`-Prüfung des Hauptprogramms startete dasselbe ALSA-PCM, änderte den Puffer, behandelte einen absichtlich ungültigen Backend-Namen, öffnete das Gerät erneut und schloss es regulär. Die im letzten Testschritt gemeldete Puffergröße von 16 Samples gilt für diesen kurzen Geräteprüflauf. Das native QA-Projekt lief mit 512 Samples.

Belege auf dem Testrechner stehen in `results/native-functional-retry/functional.log`, `results/native-functional-isolated/functional.log`, `results/application-device-probe/report.txt` und `results/desktop-96/audio-settings.png`.

Auf dem finalen GCC-Release-Build wurden die nativen und isolierten VST3-Kurzläufe wiederholt. Bei 11.610 µs Callback-Budget lag das beobachtete Maximum im nativen Kurzlauf bei 8.287 µs und im Isolationslauf bei 1.197 µs. Beide Wiederholungen hatten null Callback-Fristverletzungen. [Nativer Wiederholungslauf](../out/qa/dsp-i/evidence/results/native-functional-final/functional.log) · [Isolierter Wiederholungslauf](../out/qa/dsp-i/evidence/results/native-isolated-final/functional.log)
