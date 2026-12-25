# OpenDAW 1.0.1 – Multicore-DSP-Verarbeitungsmodi

**Phase D**

SERIAL ist die Voreinstellung für bestehende und neue Profile, jeweils für das Audiogerät und den Offline-Export. AUTO wählt die Poolgröße anhand von CPU-Topologie und Graph. MANUAL richtet den Pool mit der angeforderten und gegen die Prozessressourcen begrenzten Worker-Zahl ein.

## Einstellung im Testbuild

Im aktiven OpenDAW-Profil die Datei `out/user-settings/dsp.json` anlegen oder ersetzen. Ein Entwicklerbuild verwendet standardmäßig seinen Projektstamm. Ein explizites `OPENDAW_PROFILE_DIRECTORY` muss auf einen bestehenden lokalen Ordner zeigen. Die Anwendung liest die Datei beim Start und prüft während der Laufzeit in Sekundenintervallen auf Änderungen. Ein ungültiger Eintrag wird im Diagnoseprotokoll gemeldet. Die zuletzt gültige Einstellung gilt weiter. Wird die Datei entfernt, gelten wieder die Standardwerte.

```json
{
  "version": 1,
  "realtime_mode": "AUTO",
  "realtime_workers": 4,
  "offline_mode": "MANUAL",
  "offline_workers": 8,
  "audio_tracks": true,
  "sampler": true,
  "soundfont": true,
  "vsti": true,
  "vst_fx": true,
  "allow_live_change": false
}
```

`realtime_workers` und `offline_workers` gelten im jeweiligen MANUAL-Modus. Die Standardanforderung beträgt vier Worker. Die Kategorien gelten für beide Betriebsarten und sind standardmäßig aktiviert. Deaktivierte Kategorien verwenden die vorhandene serielle Verarbeitung. Das Diagnoseprotokoll meldet `DSP_APPLIED` mit Modus und wirksamer Poolgröße. `DSP_OFFLINE_APPLIED` meldet die Poolgröße beim Exportstart. [Einstellungen](../src/devices/JuceAudioService.cpp) · [Export](../src/engine/AudioExport.cpp)

## AUTO und Ressourcen

Der Worker-Pool ist auf 32 Threads beschränkt. Das Worker-Budget lässt live zwei verfügbare logische CPUs für den Koordinator und andere Arbeit übrig, offline eine. Für AUTO zählt die gemeinsame Topologie zusätzlich die verfügbaren physischen Kerne. Auf Mehrgruppensystemen kalkuliert sie mit einer konservativen Kapazität pro Gruppe. Die Plattform priorisiert Echtzeit-Worker beim Start. Die Anwendung setzt keine feste CPU-Bindung.

AUTO vergleicht die Breite unabhängiger Quellen und die Breite geeigneter Insert-Gruppen. Günstige Audioknoten erhalten Gewicht 1, interne Instrumente Gewicht 4 und VST3-Kandidaten Gewicht 8. Live bleiben Graphen unter 12 Knoten, unter Gewicht 16, unter zwei unabhängigen Kandidaten oder unter 1 ms nominellem Callback-Budget seriell. Live sind es gewöhnlich bis zu zwei Worker und bei Gewicht ab 32 und mindestens 4 ms Budget bis zu vier. Offline liegen die Schwellen bei sechs Knoten und Gewicht 8. Offline lässt AUTO rein residente Audioquellen seriell und begrenzt interne Instrumente ohne breite native Auftragsgruppe auf vier Worker. Mehrere unabhängige native Knoten rechtfertigen größere Pools. Deren nutzbare Breite bleibt durch die CPU-Ressourcen begrenzt. [Auswahl](../src/engine/DspConfiguration.cpp) · [Benchmarks](Multicore-DSP-Benchmarks.md)

AUTO passt die Poolgröße für den aktiven Graphen und die tatsächliche Gerätekonfiguration nur im Stopp an. Entschieden wird auf der Kontrollseite. Der Echtzeitpfad verwendet den errechneten Pool, bis ein vorbereiteter Wechsel an einer sicheren Grenze übernommen wurde.

## Moduswechsel und Rendergrenzen

Moduswahl und neue manuelle Worker-Zahl werden im Stopp an der nächsten sicheren Callback-Grenze aktiv. Mit `allow_live_change: true` darf eine bewusst geänderte Einstellung auch während der Wiedergabe übernommen werden. Graphwechsel und AUTO-Neuberechnungen verwenden die normale Stoppgrenze. Ein laufender Worker-Aufruf hält den Wechsel zurück. Bei einer einzelnen Fristverletzung kann die Wiedergabe ab dem nächsten Block weiterlaufen, wenn der Worker seinen Auftrag inzwischen vollständig abgegeben hat. Die verspätete Ausgabe des alten Blocks wird verworfen. Ein weiterhin belegter Worker oder eine schnell folgende zweite Fristverletzung fordert den zentralen Stopp an. Ein blockierter nativer Aufruf kann nicht abgebrochen werden. [Threading und Diagnosezustände](Multicore-DSP-Threading.md#phase-d--poolwechsel-und-fehlerzustände)

Worker verarbeiten geeignete Aufgaben mit bis zu 64 Frames. MIDI-, Release- und OUT-Ereignisse begrenzen die Quantengröße. Loop, Session, Arranger und ein Graph mit mehreren Temposegmenten können beim bisherigen Renderpfad bleiben. Streaming sowie Master-, Submix- und nicht unabhängig ausführbare Plugins laufen seriell. Spur- und Bus-Summierung verwenden weiterhin die feste Mixerreihenfolge. [Architektur](Multicore-DSP-Architektur.md#phase-d--gerätecallback-und-offline-export)

Der Export liest zum Start eine Kopie der Offline-Einstellungen. Quelle, Plugin-State, Latenzkompensation, Samplerate, Mischung, Kodierung und atomare Zielpublikation folgen dem regulären Export. Es gibt eine begrenzte Wartephase je Renderblock und Abbruchprüfungen vor der Dateipublikation. Bei einer DSP-Fristverletzung wird der Export als fehlgeschlagen gemeldet. Die Kopien der Plugin-Instanzen werden erst nach Rückgabe ihrer Leases freigegeben. [Exportimplementierung](../src/engine/AudioExport.cpp)
