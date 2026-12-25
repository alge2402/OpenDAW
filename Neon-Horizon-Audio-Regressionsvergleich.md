# QA project A – Audio-Regressionsvergleich

## Referenzprojekt

Das Original liegt unter `C:/QA/User\Documents\OpenDAW-Projekte\QA project A.opendaw`. Die Tests verwendeten eine byteidentische Kopie im Entwicklungsordner. Der SHA-256-Wert des Originals und der Ausgangskopie lautet `f89a9e2607ee339f8d758804d24e64f4649bb00eeee36526651054286a4a7d73`. Der WAV-Export am Originalpfad hat SHA-256 `39c9940963aac40561137df64f48b638389cd3756622d5b06d65714c67f6f017`.

Die Datei enthält 14 MIDI-Spuren und einen Submix namens `MUSIC - Neon Pump Bus`. Sie enthält 238 MIDI-Clips und 4.495 Noten, 128 BPM, 4/4 und die acht Abschnittsmarker aus den Song-Informationen. Der Projektinhalt endet bei Tick 368.640 beziehungsweise Takt 97 bei 960 PPQ. Damit umfasst er 96 Takte und 180 Sekunden. Titel und Genre stimmen mit der Song-Metadatenangabe überein. A-Moll und Am–F–C–G stehen im Kommentar. Die Schlagzeugspuren verwenden das in der Datei referenzierte Roland-SoundFont-Kit 909/808. Die Originaldatei hat neun SoundFont-Banken, vier VST3-Inserts und keine Master-Inserts. Auf der Busspur und dem Master liegt Automation. Die vier aktiven VST3-Inserts des Originalprojekts sind Driver, Choral, Raum und Replika. Die separat benannte VSTi-FX-Abnahmedatei hat einen eigenen Hash und wurde nicht als Original verwendet.

## Tatsächliche Echtzeitwiedergabe

48 kHz, Windows Audio/WASAPI, 480 Frames, Stereo. In den definierten Abschnitten des vollständigen korrigierten Laufs wurden keine 10-ms-Deadlines überschritten. Der Vergleichsbuild ohne DSP-Optimierungen erreichte Drop II im 180 Sekunden langen Echtzeitfenster nicht.

| Abschnitt | Takte | Ausgang P99 ms / Deadlineüberschreitungen | Korrigiert Mittel / P95 / P99 / Maximum ms | Korrigiert Deadlineüberschreitungen |
| --- | --- | --- | --- | ---: |
| Main Theme | 9–24 | 19,987 / 3.000 | 2,216 / 2,911 / 3,550 / 4,864 | 0 |
| Drop I | 33–48 | 21,955 / 3.000 | 2,280 / 2,886 / 3,514 / 5,595 | 0 |
| Breakdown | 49–56 | 21,775 / 1.500 | 2,160 / 2,685 / 3,262 / 4,663 | 0 |
| Drop II | 65–80 | nicht erreicht | 2,680 / 3,962 / 4,985 / 5,843 | 0 |
| Ganzer Song | 1–96 | rund 111 s Projektzeit in 180 s Wandzeit | 2,362 / 3,294 / 4,247 / 7,032 | 0 |

Die 18.000 korrigierten Wiedergabeblöcke hatten keinen stillen Block am Gerät. Ihre Dauer und der gemessene Endtick bestätigen, dass der gesamte Song abgespielt wurde. Die Tabelle verwendet am Ausgang des Gerätecallbacks gemessene Block-Peaks. Sie enthält daher keine vollständigen PCM-Messwerte für jeden live gespielten Abschnitt. [Korrigierter Callback-Trace](out/mcp-audio-qa/dsp-final/callback.csv) · [Berechnung und Vergleich](out/mcp-audio-qa/live-results.json)

Der reguläre Debug-Build mit demselben DSP-Pfad lief mit sichtbarem Mixer und Pegelanzeigen nochmals bis hinter Takt 96. Er enthielt weiterhin null registrierte Deadlineüberschreitungen. Die höchste bei diesem Durchlauf beobachtete Geräte-Callback-Zeit betrug 8,080 ms. [Telemetrie des regulären Builds am Songende](out/mcp-audio-qa/managed-48160/final-song-end.ndjson)

## Offline-PCM

Der Ausgangsgraph und der korrigierte Graph exportierten jeweils 8.640.000 Stereoframes bei 48 kHz. Der ältere WAV-Vergleich endete am selben Frame. Der maximale Sample-Unterschied zwischen Ausgangs- und korrigiertem Offline-Export betrug 0,00019943, der RMS-Unterschied 0,00000250. Eine geringe Abweichung tritt auch zwischen dem historischen WAV und dem frischen Ausgangs-Render auf. Deshalb wird keine Bitidentität der VST3-Ausgaben vorausgesetzt. [Historischer PCM-Vergleich](out/mcp-audio-qa/pcm-historical-diff.json) · [Vergleich zum korrigierten Render](out/mcp-audio-qa/pcm-fixed-diff.json)

| Abschnitt | Sample Peak | True Peak, 4-fach geschätzt | RMS | Nicht-null-Samples beider Kanäle | Nullblöcke à 480 Frames | Max. Differenz benachbarter Samples |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Main Theme | 0,570154 | 0,571457 | 0,124321 | 2.880.000 | 0 | 0,269584 |
| Drop I | 0,783110 | 0,783609 | 0,147671 | 2.880.000 | 0 | 0,302622 |
| Breakdown | 0,357672 | 0,362155 | 0,064504 | 1.440.000 | 0 | 0,138385 |
| Drop II | 0,839637 | 0,840171 | 0,153656 | 2.880.000 | 0 | 0,306223 |
| Ganzer Song | 0,839637 | 0,840171 | 0,121962 | 17.279.870 | 0 | 0,306223 |

Peak und RMS sind lineare Amplituden. Die True-Peak-Schätzung verwendet vierfaches bandbegrenztes Oversampling. Benachbarte Samples können sich bei Transienten erheblich unterscheiden. Der Vergleich mit Ausgangs- und historischem PCM wurde mit erfasst. [PCM-Auswertung](out/mcp-audio-qa/pcm-fixed.json) · [Korrigierter 180-s-Export](out/mcp-audio-qa/dsp-final/offline.wav)

## Hörprüfung und offene Vergleiche

Ein 12 Sekunden langer WASAPI-Loopback-Mitschnitt ist als Hörprobe verfügbar. Eine subjektive Abnahme über menschliches Hören liegt nicht vor. Für die komplette Wiedergabe stammen die technischen Zeitmessungen aus dem Gerätetest, die exakten PCM-Metriken aus dem separaten Offline-Render. [WASAPI-Hörprobe](out/mcp-audio-qa/wasapi-loopback.wav)

Die frühere EXE vor dem Transport-Stopp-Fix reproduzierte 1.782 Deadlineüberschreitungen bei 1.782 Callbacks im erfassten Spielabschnitt. Die 96-Takt-Gerätezeitmessung stammt aus dem korrigierten Messbuild. Eine serielle gegen eine parallele lokale Ausführung lässt sich mit der vorhandenen Engine nicht messen. Alle 18 separat installierten VSTi-FX-Plugins bestanden zusätzlich einen Einzeltest mit Testsignal. Die Projektmessung verwendete die vier in QA project A gespeicherten Referenz-Inserts. [Früherer regulärer Debug-Build](out/mcp-audio-qa/prior-real/realtime.ndjson) · [Einzeltest der 18 VSTi-FX-Plugins](out/mcp-audio-qa/fx-smoke/effects.json)

[Audio- und Multicore-Analyse](Audio-Engine-Multicore-und-Wiedergabeanalyse.md) · [MCP-Abnahme](MCP-Server-Konfiguration-und-Startfehler.md) · [Windows-x64-Debug-Build](out/build/x64-debug/src/app/OpenDAW_artefacts/Debug/OpenDAW.exe)
