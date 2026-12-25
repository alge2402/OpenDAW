# Praktische Drumkit-Prüfung auf Windows QA

Baue unter Windows im Release-Preset das Ziel `OpenDAWBridgeTests` und den `OpenDAWPluginScanner`. Starte `OpenDAWBridgeTests.exe atomman_native <privater Ordner>` und `OpenDAWBridgeTests.exe local_qa_soundfont <zweiter privater Ordner>`. Beide Ordner müssen bereits angelegt sein. Setze für jeden Lauf ein eigenes `OPENDAW_AI_PIPE_SUFFIX` und `OPENDAW_PROFILE_DIRECTORY` auf den jeweiligen Ordner.

Lege in beiden Ordnern eine `plan.json` ab. Verwende absolute lokale Pfade und ersetze die Beispielpfade durch die vorhandenen Dateien.

```json
{
  "sample_root": "C:/Samples/Battery/Drums",
  "samples": [
    "C:/Samples/Battery/Drums/Kick/Kick 606 1.wav",
    "C:/Samples/Battery/Drums/Clap/Clap 707.wav",
    "C:/Samples/Battery/Drums/Snare/Brush Steppa.wav",
    "C:/Samples/Battery/Drums/HiHat/ClosedHH 606 1.wav",
    "C:/Samples/Battery/Drums/HiHat/OpenHH 606.wav",
    "C:/Samples/Battery/Drums/Wooden/Clave 7T8.wav"
  ],
  "scanner": "D:/Build/OpenDAWPluginScanner.exe",
  "effects": [
    "C:/Program Files/Common Files/VST3/VSTi-FX/VSTi-FX Equalizer.vst3",
    "C:/Program Files/Common Files/VST3/VSTi-FX/VSTi-FX Compressor.vst3",
    "C:/Program Files/Common Files/VST3/VSTi-FX/VSTi-FX Transient.vst3",
    "C:/Program Files/Common Files/VST3/VSTi-FX/VSTi-FX Reverb.vst3",
    "C:/Program Files/Common Files/VST3/VSTi-FX/VSTi-FX Limiter.vst3"
  ]
}
```

Der Test verwendet die produktiven MCP-Dispatcher mit einer lokalen Testfreigabe. Er legt pro Modus ein 16-Takt-Projekt und eine gerenderte WAV-Datei an. Der SoundFont-Modus legt zusätzlich ein Editorprojekt und eine SF2-Datei an. Verwende für Wiederholungen neue leere Ausgabeordner. Die Ausgaben mit kommerziellen Samples bleiben privat. Die Software-Audiomessung umfasst Peak, RMS, OUT-Stopp und Loop-Rücksprung.
