# Abnahmebericht für Phase G

**OpenDAW 1.0.1 · Phase G · Windows QA · Windows x64 Debug**

**Gesamtstatus PARTIAL. Die vollständige Phase-G-Abnahme bleibt offen.** Windows-Bestand mit 85 VST3-Modulen erfasst. 5 von fünf vollständigen nativen DSP-Geräteläufen erreichten OUT. Alle 14 gemessenen EDM-Einzelspurdateien lieferten ein Signal.

| Liefergegenstand | Beleg |
| --- | --- |
| Windows x64 Debug 1.0.1 | [Start im eigenen QA-Profil](../out/qa/dsp-g/Start-Phase-G-QA.cmd) · [Testbuild](../out/qa/dsp-g/delivery/OpenDAW.exe) · SHA-256 `bc3410bcd4ce794a40dbb9298eba60ebb96a16e9af35e0cfa03c9ce8bed475b2` |
| Windows-Matrix | [Markdown](Multicore-DSP-Plugin-Kompatibilitaetsmatrix.md) · [CSV](Multicore-DSP-Plugin-Kompatibilitaetsmatrix.csv) |
| EDM-Projekt, Referenz-WAVs und DSP-Leistungsdaten | [EDM-Prüfbericht](Multicore-DSP-EDM-Testprojekt.md) |
| Diagnosen und Regressionen | [Plugin-Testbericht](Multicore-DSP-Plugin-Testbericht.md) |
| Editoren und Presets | [VSTi-Synth](Multicore-DSP-VSTi-Synth.md) · [VSTi-FX](Multicore-DSP-VSTi-FX.md) |
| Native Instrumente und Sampler | [Native Instruments](Multicore-DSP-Native-Instruments.md) · [Sampler und SoundFont](Multicore-DSP-Sampler-SoundFont.md) |
| Linux-Vorbereitung | [15 Einheiten je GCC und Clang](../out/qa/dsp-g/linux-validation.txt) |

Im ersten CTest-Lauf bestanden 193 von 222 Fällen. Nach den Nachläufen mit der unveränderten Test-EXE sind 217 von 222 Fällen bestanden. Alle 81 von 81 Fällen aus Phase F sind darunter. Der abschließende Abgleich erfasste 2382 unveränderte Dateien, 0 Abweichungen und 0 Lesefehler.

Offene Hauptbefunde sind die Katalogaufnahme des Drums-Bundles, die systematische Prüfung aller Factory-Zustände, die vollständige Editor-DPI-Matrix und die vollständige Einzelprüfung der isolierten Echtzeit. Die Pegeldifferenz zwischen isoliertem und nativem EDM-Render ist reproduzierbar. Mehrere NI-Instrumente blieben in den geprüften Zuständen stumm. Externe Sidechain und eine per Instanz konfigurierbare serielle Verarbeitung bleiben offen.

Die Tests nutzten private QA-Profile. Der Windows-Testbuild trägt die Version 1.0.1. Die vollständige Linux-Audioabnahme gehört in den freigegebenen Arbeitsabschnitt nach Phase H.
