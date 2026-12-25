# Prüfprotokoll und Regressionsvergleich

**OpenDAW 1.0.1 · Phase G · Windows QA · Windows x64 Debug**

Im ersten CTest-Lauf bestanden 193 von 222 Fällen. Nach den Nachläufen mit der unveränderten Test-EXE sind 217 von 222 Fällen bestanden. Alle 81 von 81 Fällen aus Phase F sind darunter. [CTest-Konsole](../out/qa/dsp-g/regression-console.log) · [JUnit](../out/qa/dsp-g/regression.xml)

Der gezielte Nachlauf bestätigt die vier zuvor fehlgeschlagenen Phase-F-GUI-Fälle sowie vier weitere Tests. `plugins.load_release` meldete im Nachlauf erneut eine JUCE-Assertionsmeldung beim Abbau. Die vier Sampler-Stacküberläufe bestanden separat mit größerer Stackreserve in der kopierten Test-EXE. [Gezielter Nachlauf](../out/qa/dsp-g/regression-recheck.xml) · [Geprüfte Stackreserve](../out/qa/dsp-g/sampler-stack-check/headers.log)

Sampler-GUI-Fälle verwenden echte Vordergrundinteraktion. Die Phase-G-Nachläufe mit derselben Test-EXE zeigen, welche Fälle mit gezielter Aktivierung bestanden. [Sampler-Blöcke](../out/qa/dsp-g/sampler-window-batch.xml) · [Gezielte Fensteraktivierung](../out/qa/dsp-g/sampler-window-input.xml) · [Einzeltest des Fensterlebenszyklus](../out/qa/dsp-g/sampler-window-lifetime.xml)

**Abweichungen im CTest-Lauf**

| CTest-Fall | Erstlauf | Nachlauf mit Original-EXE | Bestand Phase F |
| --- | --- | --- | --- |
| sampler.windows.open | Failed | PASS | nein |
| sampler.windows.file_cancel | Failed | PASS | nein |
| sampler.windows.file_load | Failed | PASS | nein |
| sampler.windows.lifetime | Failed | PASS | nein |
| sampler.windows.switches | Failed | PASS | nein |
| sampler.windows.close_loading | Failed | PASS | nein |
| sampler.windows.dialog_close | Failed | PASS | nein |
| sampler.windows.stale_dialog | Failed | PASS | nein |
| sampler.windows.multisample | Failed | PASS | nein |
| sampler.windows.multi_cancel | Failed | PASS | nein |
| sampler.windows.multi_load | Failed | PASS | nein |
| sampler.realtime | Failed | PASS | nein |
| plugins.load_release | Failed | FAIL | nein |
| plugins.load_gain | Failed | PASS | nein |
| plugins.load_sine | Failed | PASS | nein |
| plugins.parameters_large | Failed | PASS | nein |
| sampler_c.device | SEGFAULT | FAIL | nein |
| sampler_c.midi_recording | SEGFAULT | FAIL | nein |
| sampler_c.preset_stream | SEGFAULT | FAIL | nein |
| sampler_c.audio_clip_sharing | SEGFAULT | FAIL | nein |
| sampler_c.windows_wav | Failed | PASS | nein |
| sampler_c.windows_aiff | Failed | PASS | nein |
| sampler_c.windows_flac | Failed | PASS | nein |
| sampler_c.windows_underflow | Failed | PASS | nein |
| sampler_c.windows_close | Failed | PASS | nein |
| loop_follow_gui.arranger | Failed | PASS | ja |
| loop_follow_gui.piano | Failed | PASS | ja |
| loop_follow_gui.export | Failed | PASS | ja |
| mcp.permissions_gui | Failed | PASS | ja |

Der private Katalog enthält 461 eindeutige Werkzeuge einschließlich der 13 DSP-Werkzeuge. Der DSP-Regressionstest prüfte diese Schnittstellen einschließlich der vorgesehenen Freigaben. Das EDM-Projekt entstand über MCP. Für den Master-Limiter wurde bei der dokumentierten MCP-Grenze der lokale CommandService im QA-Prozess verwendet. Für 6 Class-IDs ließen sich VST3-Presetdateien im lokalen Dokumentordner anhand ihres Headers zuordnen. [Katalog](../out/qa/dsp-g/mcp-catalog.json)

Die Referenzläufe verwenden bytegleiche Arbeitskopien. Phase F nutzte für seinen MCP-Lastvergleich kürzere Audiofenster, Phase G misst AUTO bis zum realen OUT der Kopie. Die P99-Werte sind deshalb als Stichproben aus unterschiedlichen Messfenstern zu lesen.

| Referenz | Stoppgrund | Tick | Phase G P99 µs | Phase F P99 µs | Offline |
| --- | --- | --- | --- | --- | --- |
| QA project A | out_marker | 368640.0 | 4009,000 | 3230,000 | completed |
| QA project B Phase 06 | out_marker | 491520.0 | 7327,000 | 4924,000 | completed |

Die ersten 900.000 Neon-Frames sind samplegenau gleich. Bei QA project B beträgt die maximale Sampledifferenz im gemeinsamen 872.727-Frame-Ausschnitt rund 3 × 10⁻⁸. Der Phase-G-Gerätelauf meldete bei QA project B sieben Callback-Budgetüberschreitungen und drei Worker-Fristverletzungen. [PCM-Vergleich mit den Phase-F-Exportausschnitten](../out/qa/dsp-g/pcm-comparisons.json) · [MCP-Speichern, neues Projekt und Wiederöffnen](../out/qa/dsp-g/edm-buses/project-cycle.json)

Der abschließende Abgleich erfasste 2382 unveränderte Dateien, 0 Abweichungen und 0 Lesefehler. [Schutzabgleich](../out/qa/dsp-g/integrity.json)
