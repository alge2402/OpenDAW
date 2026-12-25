# VST3-Kompatibilität der Multicore-DSP-Engine

**OpenDAW 1.0.1 · Phase G · Windows QA · Windows x64 Debug**

Der Bestand umfasst **85 Windows-x64-Module**. Der Scanner-Helper protokolliert 87 verarbeitbare Klassen. Die Matrix enthält separate Zeilen für jede Installation und die vier genannten Reaktor-Ensembles. [Suchwurzeln und vollständige SHA-256-Baseline](../out/qa/dsp-g/sha256-before.json)

Die inventarisierten Wurzeln waren die System-VST3-Installation, die Benutzer-VST3-Installation, deren Mixcraft-Testordner und das Native-Instruments-Installationsverzeichnis. Aus dem produktiven Registry-XML ergaben sich keine weiteren gespeicherten Wurzeln. Der QA-Katalog wurde unter eigenen Profilverzeichnissen aus den bestätigten Helper-Ergebnissen erzeugt. Die Audio-Busbelegung und die MIDI-Ein-/Ausgangsmerkmale stammen aus einer separat gelinkten Bus-Sonde am tatsächlich initialisierten Modul. [Runtime-Busbelegung aller Module](../out/qa/dsp-g/plugin-buses)

**7 doppelte Class-IDs** betreffen die beiden installierten VSTi-FX-Sammlungen. Die Module melden für diese Paare dieselbe Versionsnummer. Die Windows-Matrix enthält beide Pfade und Prüfsummen. Der EDM- und FX-Testkatalog referenziert die Systemkopien. [Doppelte Class-IDs und ursprüngliche Pfade](../out/qa/dsp-g/duplicate-class-ids.json)

**Drums-Katalogfehler.** Der direkte Helper meldet die richtige Klasse mit dem Pfad zur Datei unter `Contents/x86_64-win`. Der reguläre Host-Scanner weist die Antwort beim Scan des äußeren Bundles wegen des Pfadvergleichs ab. Der Einzeltest wurde über dieselbe gehashte Binärdatei durchgeführt. Das EDM-Projekt verweist ebenfalls auf diesen Binärpfad. [Abgewiesener Katalogeintrag](../out/qa/dsp-g/lifecycle/078-VSTi-Synth%20Drums/scan/registry.xml) · [Vom Prozess geladenes Modul](../out/qa/dsp-g/lifecycle/078-VSTi-Synth%20Drums-binary/modules.json)

Der Scheduler kennt koordinatoreigene Knoten und exklusive Ressourcenleases. Ein lokaler VST3-Processor wird für Instrumente und Inserts aktuell zur Worker-Ausführung zugelassen, sobald seine Runtime vorhanden ist. Eine konfigurierbare Ausnahme für eine einzelne lokale Plugin-Instanz ist offen. Die vorhandene Modulisolierung erfolgt über die Moduldateinamen im privaten Profil. Das Echtzeitprofil kann Kategorien deaktivieren.

Externe VST3-Sidechain-Routen bleiben **OPEN**. Die heutige Host-Aushandlung prüft den Hauptbus. Der Ducking-Einzeltest belegt die Insert-Verarbeitung mit dem vorhandenen Eingangsbus.

GCC 13.3 und Clang 17 übersetzten auf Ubuntu worker jeweils 15 Engine-, Plugin-Host-, Geräte-, UI- und MCP-Übersetzungseinheiten im privaten Arbeitsverzeichnis. Native Linux-Builds von VSTi-Synth und VSTi-FX standen in diesem Testbestand nicht zur Verfügung. [Kompilierprotokoll](../out/qa/dsp-g/linux-validation.txt)

[Windows-Kompatibilitätsmatrix](Multicore-DSP-Plugin-Kompatibilitaetsmatrix.md) · [CSV](Multicore-DSP-Plugin-Kompatibilitaetsmatrix.csv)
