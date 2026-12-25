# OpenDAW 1.0.1 – Native Linux-VST3 und Projektkompatibilität

Der OpenDAW-Scanner durchsucht unter Linux standardmäßig `~/.vst3`, `/usr/lib64/vst3`, `/usr/lib/vst3`, `/usr/local/lib64/vst3`, `/usr/local/lib/vst3` und ein app-lokales `vst3`-Verzeichnis. Die gelesenen Registry-Dateien des Standardprofils und der zwei gefundenen C3-Testprofile enthielten keine zusätzlichen `ROOT`-Einträge. Für die untersuchte Konfiguration waren nur die beiden Bundles unter `/home/qa/.vst3` aktiv. Windows-PE-Module und frühere QA-Kopien sind kein Linux-Produktivbestand.

| Klasse | Hersteller und Version | Class-ID | Modul | Scanner |
| --- | --- | --- | --- | --- |
| Dexed | Digital Suburban 1.0.1 | `ABCDEF019182FAEB4447534244657864` | `/home/qa/.vst3/Dexed.vst3/Contents/x86_64-linux/Dexed.so` | GCC Debug und Release PASS |
| CHOWTapeModel | chowdsp 2.11.4 | `ABCDEF019182FAEB43686F774A646F78` | `/home/qa/.vst3/CHOWTapeModel.vst3/Contents/x86_64-linux/CHOWTapeModel.so` | GCC Release PASS. Im GCC-Debug-Scan wurde die Klasse erkannt, der Helper beendete den Scan wegen einer JUCE-Assertion. Der Stackpunkt `VST3HostContextHeadless::restartComponent` prüft, dass der anfordernde Aufruf auf dem JUCE-Nachrichtenthread läuft. |

Beide Module sind ELF x86-64. Der Scanner-Status ist eine getrennte Aussage von Instanziierung, Editor, Signal und State-Restore im Host. Die Discovery-Datei und das Debug-Diagnoseprotokoll von CHOWTapeModel bleiben für die Analyse erhalten.

## Aufträge für die eigenen Plugin-Projekte

**VSTi-FX** – Native Linux-x86-64-Bundles fehlen im geprüften Bestand für alle 18 Effekte. Dazu gehören Chorus, Compressor, DeEsser, Delay, Ducking, Equalizer, Filter, Gate, Limiter, Meter, Multiband, Oscilloscope, Pitch, Reverb, Saturation, Spectrum, Stereo und Transient.

**VSTi-Synth** – Native Linux-x86-64-Bundles fehlen im geprüften Bestand für SuperSaw, Sub Bass, Kick, Pluck, Analog, Drums, FM, Wavetable, Atmosphere und Riser.

Je Sammlung ist ein eigener Build-Auftrag vorbereitet. Das jeweilige Plugin-Projekt soll ein Ubuntu-24.04-x86-64-VST3-Bundle pro Eintrag liefern. Für jedes Modul werden die tatsächliche Modulversion, SHA-256, Klasse, Ressourcen, Build-Protokoll und native Abhängigkeiten benötigt. Die Linux-Class-IDs werden gegen den Windows-Katalog geprüft. Ein abweichender Class-ID- oder Preset-/State-Vertrag braucht einen separat freigegebenen Migrationspfad. Die anschließende OpenDAW-Prüfung umfasst Scanner, Instanziierung, Editor, PCM, State/Recall und die im jeweiligen Plugin vorhandenen Bus-, Sidechain- und Preset-Funktionen. Die betroffenen Class-IDs und Windows-Modulversionen stehen einzeln in `results/own-plugin-build-list.csv`. Die Plugin-Quellprojekte wurden nicht bearbeitet. [VSTi-FX-Buildauftrag](../out/qa/dsp-i/VSTi-FX-Linux-Buildauftrag.md) – [VSTi-Synth-Buildauftrag](../out/qa/dsp-i/VSTi-Synth-Linux-Buildauftrag.md)

## Windows-Referenzen

| Referenz | Format | Spuren | VST3-Slots | Linux-Einordnung |
| --- | ---: | ---: | ---: | --- |
| QA project A | 33 | 15 | 4 | BLOCKED für vollständige Wiedergabe. Neun originale SoundFonts wurden per SHA-256 abgeglichen und lokal zugeordnet. Choral, Driver, Raum und Replika fehlen als native Klassen. |
| QA project B Phase 06 | 31 | 20 | 14 | BLOCKED. Absynth 6, Battery 4, FM8, Kontakt 8, Massive und Super 8 ohne passende native Klasse. |
| 64-Takt-EDM-QA | 25 | 19 | 18 | BLOCKED. Die eigenen Synth- und Effektklassen fehlen. Die drei Battery-4-Samples und der QA-SoundFont wurden bytegleich übernommen und in der Linux-Pfadkopie zugeordnet. |
| F-16 | 22 | 16 | 8 | BLOCKED. Die geprüften QA-Audio-/Sampler-/SF2-Pfade konnten neu zugeordnet werden. Die Plugin-Klassen fehlen. |
| F-32 | 22 | 32 | 16 | BLOCKED. Die geprüften QA-Audio-/Sampler-/SF2-Pfade konnten neu zugeordnet werden. Die Plugin-Klassen fehlen. |
| F-64 | 22 | 64 | 32 | BLOCKED. Die geprüften QA-Audio-/Sampler-/SF2-Pfade konnten neu zugeordnet werden. Die Plugin-Klassen fehlen. |
| A-256 | 17 | 256 | 0 | Separate Linux-Pfadkopie mit einem per SHA-256 geprüften Sample für alle Audio-Clips. |

Die sieben bytegleichen Projektkopien stehen unter `results/project-copies/windows`. Die Arbeitskopien unter `results/project-copies/linux-paths-qa` ändern ausschließlich verifizierte absolute Medienpfade. Neben `resident.wav`, `qa.sf2` und `large.sf2` wurden neun Neon-SoundFonts, drei Battery-4-Samples und der originale EDM-QA-SoundFont direkt anhand ihres Windows-Quellpfads und SHA-256 zugeordnet. Der Linux-Projektparser hat alle sieben Originalkopien und sechs Pfadkopien jeweils erfolgreich geöffnet, gespeichert und mit identischem Modellzustand erneut geöffnet. Der Abgleich erfasst relative und absolute Pfade, Groß- und Kleinschreibung, doppelte Modulreferenzen, Class-IDs und die Längen, CRC32 und SHA-256 der eingebetteten Zustände. Ein Versions- oder Dateinamen-Treffer genügt nicht zum Ersatz eines Moduls. Windows-Preset- und Library-Daten bleiben dort offen, wo das passende native Modul oder die geprüfte Ressource fehlt.

Die zehn im Windows-QA-Katalog referenzierten VSTi-Synth-Preset-Dateien und die drei externen NI-State-Dateien waren auf Windows QA vorhanden. Ihre native Einlese- bzw. Abspielprüfung bleibt von den fehlenden Linux-Modulen abhängig. [Preset- und State-Inventar](../out/qa/dsp-i/reference-preset-state-inventory.json)

Die Pfad- und Zustandsliste, vollständigen Scanner-Ausgaben und Class-IDs liegen in `results/project-compatibility.json`, `results/vst3-inventory.csv` und `results/vst3-scan*` auf dem Testrechner.

## Funktionsprüfung im Host

Dexed und CHOWTapeModel wurden im Linux-QA-Projekt mit GCC Release geladen und im regulären Browser bzw. Insert-Editor geöffnet. Im separaten Isolationslauf meldete der Host für beide Slots eigene Helper-PIDs und `local_isolated`. Loop, OUT-Stopp und WAV-Export funktionierten auch in diesem Lauf. Der gezielte Neustarttest mit dem QA-Sinus bestätigte Bereinigung nach einem beabsichtigten Timeout und anschließend PCM mit Peak 0,07874 sowie 22.606 Byte gesicherten Zustands. Rohdaten liegen in `results/native-functional-isolated/functional.log`, `results/local-vst3-lifetime-retest/app.log` und den Editor-Aufnahmen unter `results/desktop-project` auf dem Testrechner.

Die vollständigen Inventare und Projektprüfungen liegen zusätzlich auf Windows QA. [Native Plugin-Inventur](../out/qa/dsp-i/evidence/results/vst3-inventory.csv) · [28 fehlende eigene Linux-Module](../out/qa/dsp-i/evidence/results/own-plugin-build-list.csv) · [Projekt- und Ressourcenabgleich](../out/qa/dsp-i/evidence/results/project-compatibility.json)
