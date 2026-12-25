# OpenDAW 1.0.1 · Phase F · VST3 und Cluster

Der aktuelle OpenDAW-Scanner las 18 installierte VSTi-FX-Bundles auf Windows QA in getrennten frischen Prozessen ein. Alle melden 0.1.0. Die Modulmetadaten der installierten Bundles sowie der Bundles aus dem als 0.3.0 benannten AMD64-ZIP enthalten ebenfalls 0.1.0. Die VSTi-FX-Quellen deklarieren 0.1.0. Das Paketlabel 0.3.0 identifiziert daher eine andere Ebene der Versionierung als die vom Scanner gelesene Plugin-Metadatenversion.

Die OUT-Stopp-Erkennung der Engine wird vom Cluster-Master über den vorhandenen Transport weitergereicht. Die beiden lokalen Windows-Tests für Transportrollen und den Hotfix-7-Transport bestehen. Die externe Sidechain-Verbindung im Mixer ist offen. Die Untersuchung der veröffentlichten VSTi-FX-Eingangsbusse belegt deren Verfügbarkeit als Plugin-Metadaten. Die Signalführung in den Aux-Bus, Plugin-Laufzeit mit dieser Route und reales Worker-Audio sind noch zu prüfen.

| Prüfung | Status |
|---|---|
| Frische VSTi-FX-Erkennung und Abgleich mit den Modulmetadaten | PASS |
| Equalizer, Compressor, Transient, Reverb und Limiter in beiden Drumkit-Rendern | PASS |
| 84 lokale Cluster-Regressionen pro Plattform | PASS |
| Externe Sidechain und Windows-/Ubuntu-Worker im Produktionsworkflow | NOT TESTED |
