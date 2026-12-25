# 20 Abnahme und Einschränkungen in 1.0.1

[Inhaltsverzeichnis](README.md) · [English](../EN/20-validation.md)

- **Persönliche Anwenderabnahme.** Windows arbeitete als Master und physisches Ubuntu als Worker. Der Anwender bestätigte alle 20 Prüfpunkte, darunter Live-Audio, automatischen OUT-Stopp, Rendern, WAV-Export nach dem Rendern und Wiederherstellung nach dem Neustart.
- **Technische Cluster-Abnahme.** Der direkte bidirektionale VM-Lauf blieb durch die private LAN-Topologie blockiert. Die persönliche Abnahme belegt ihren konkreten Workflow. Sie liefert keine Echtzeit- oder Lastgarantie.
- **Audio und Drittanbieter.** Physische Linux-Audioabnahme ist offen. Der native 64-Insert-Lastfall zeigte Schutzreaktionen und verworfene Frames. Die Verfügbarkeit von Treibern und einer kompatiblen VST3-Klasse richtet sich nach dem Host. Nicht alle Drittanbieter-Plugins und Windows-DPI-Kombinationen sind geprüft. [Multicore-DSP](19-dsp.md)
- **MCP-Clients.** Die OpenCode-CLI-Verbindung wurde auf Windows und Ubuntu geprüft. Für OpenCode Desktop und ChatGPT Desktop ist ein separater End-to-End-Nachweis offen. Lokale Sitzungs- und Schreibfreigaben gelten für alle unterstützten Clients.
- **Regression.** Offene Fälle betreffen unter anderem Cluster-Mixer, Live-Wiederverbindung und die zeitabhängigen Linux-Debug-Sampler-Szenarien. Der Release-Regressionsbericht nennt die jeweilige Konfiguration und den Nachweisstand.

Für den akzeptierten Cluster-WAV-Workflow zuerst alle verwendeten Cluster-Spuren frisch rendern und erst nach vollständiger Rückgabe ihren Mix exportieren. [Cluster-Workflow](11-cluster.md) · [Audioexport](10-audioexport.md)
