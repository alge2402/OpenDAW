# Native Instruments unter OpenDAW

**OpenDAW 1.0.1 · Phase G · Windows QA · Windows x64 Debug**

Die Einzelinstanzen wurden nacheinander geladen und erst nach bestätigtem Abschluss des jeweiligen Testprozesses weitergeschaltet. Der Preflight war bei den sechs historisch problematischen VST3-Klassen erfolgreich. Bei Kontakt 8 und mehreren weiteren Editoren traten dennoch mehrsekündige Lücken in der GUI-Verarbeitung auf.

| Instrument | Editor | Peak | Peak nach Reload | State-Bytes | GUI-Lücke ms | Exit | Beleg |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Absynth 6 | ja | 0,056491 | 0,061483 | 43456 | 3473 | 0 | [Messung](../out/qa/dsp-g/lifecycle/002-Absynth%206/result.json) |
| Battery 4 | ja | 0,000000 | 0,000000 | 69434 | 5732 | 0 | [Messung](../out/qa/dsp-g/lifecycle/003-Battery%204/result.json) |
| Battery 4 mit lokalem EDM-Kit | ja | 1,111292 | 1,111292 | 77141 | 5735 | 0 | [Messung](../out/qa/dsp-g/lifecycle/003-Battery%204-factory-ui/result.json) |
| FM8 | ja | 0,064710 | 0,064710 | 2572 | 411 | 0 | [Messung](../out/qa/dsp-g/lifecycle/016-FM8/result.json) |
| Komplete Kontrol | ja | 0,000000 | 0,000000 | 1180 | 9120 | 0 | [Messung](../out/qa/dsp-g/lifecycle/026-Komplete%20Kontrol/result.json) |
| Kontakt 8 | ja | 0,000000 | 0,000000 | 5994 | 20110 | 0 | [Messung](../out/qa/dsp-g/lifecycle/027-Kontakt%208/result.json) |
| Maschine 3 | ja | 0,000000 | 0,000000 | 101962 | 9485 | 0 | [Messung](../out/qa/dsp-g/lifecycle/028-Maschine%203/result.json) |
| Massive X | ja | 0,000000 | 0,000000 | 34002 | 5694 | 0 | [Messung](../out/qa/dsp-g/lifecycle/029-Massive%20X/result.json) |
| Massive XL | ja | 0,000000 | 0,000000 | 34083 | 3237 | 0 | [Messung](../out/qa/dsp-g/lifecycle/030-Massive%20XL/result.json) |
| Massive | ja | 0,474257 | 0,454536 | 3786 | 2951 | 0 | [Messung](../out/qa/dsp-g/lifecycle/031-Massive/result.json) |
| Reaktor 6 | ja | 0,000000 | 0,000000 | 163 | 2552 | 0 | [Messung](../out/qa/dsp-g/lifecycle/037-Reaktor%206/result.json) |
| Super 8 | ja | 0,742441 | 0,738772 | 66493 | 6267 | 0 | [Messung](../out/qa/dsp-g/lifecycle/044-Super%208/result.json) |

Battery 4 war mit leerem Rack stumm. Nach dem Öffnen des vorhandenen `EDM Universal Drumkit 01.nbkt` spielte die Host-MIDI-Stichprobe. Der Peak im ungepegelten Einzeltest lag bei 1,111. Nach dem State-Roundtrip wurde derselbe Peak erreicht. [Geladenes Battery-Kit mit MIDI-Mapping](../out/qa/dsp-g/lifecycle/003-Battery%204-factory-ui/edm-universal-drumkit-01.jpeg)

Beim jeweils geprüften Standardzustand blieben Kontakt 8, Komplete Kontrol, Maschine 3, Massive X und Massive XL stumm. Die State-Aufnahme dieses Zustands und der Prozess-Exit waren möglich. Damit bleiben klingende Factory-Konfigurationen, frühere Kontakt-State-Warnungen unter Last und der sequenzielle Abbau nach längerem Transport- und Projektwechsel für die betroffenen Plugins offen.

Bei Maschine 3 prüfte die Einzelprobe Noten aus OpenDAW. Der interne Maschine-Sequencer wurde dabei nicht gestartet. Für Monark, Razor, Prism und TRK-01 enthält die Matrix Reaktor-Einträge ohne eigene VST3-Class-ID. Die verfügbaren Ensembles und ihre Klangzustände innerhalb des Reaktor-Hosts sind gesondert zu prüfen.

Monark und TRK-01 sind als `.ens` vorhanden. Razor und Prism liegen als `.rkplr` vor. Die Massive-X- und Massive-XL-Nachläufe verwendeten getrennte Kopien der Factory-Komponentenzustände. OpenDAW meldete nativen Zustand ohne bestätigten Preset-Namen. Auch nach Projektneustart blieben die Testsequenzen praktisch stumm. [Massive X](../out/qa/dsp-g/ni-preset-massive-x/result.json) · [Massive XL](../out/qa/dsp-g/ni-preset-massive-xl/result.json)
