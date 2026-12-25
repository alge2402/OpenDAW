# OpenDAW 1.0.1 – Latenzkompensation im Cluster

Der Master puffert die lokale Summe und ordnet die Worker-Rückgabe demselben eigenen Frameintervall zu. Die feste Netzwerk-Playout-Verzögerung beträgt bei 48 kHz 9.728 Frames oder 202,667 ms. Geräte- und Plugin-Latenz bleiben eigenständige Größen. Der gemessene Request/Rückgabe-Roundtrip enthält die Transport- und Verarbeitungszeit bis zur Rückgabe. Die akustische Einweggerätelatenz wurde in Phase K nicht gemessen.

Die vorliegende Phase-K-Referenz hat nach der 240-Sample-Einblendung bei beiden Kanalzuordnungen 0 Samples relativen Live-Versatz. Der zugehörige Worker-Render stimmt im Master-Stem über 5.585.455 Frames bitgleich überein. 22 Nullframes verlängern den Master-Stem um 0,458 ms. Der bekannte lokale Dexed-Vergleich nativ gegen isoliert ergab im separaten Offline-Pfad ±32 Samples oder ±0,667 ms bei 48 kHz.

Phase K.1 behält die Puffertiefe bei. Der neue Randfalltest platziert ein PCM-Paket nach dem ersten Sample seines Zielblocks. Dieses Paket bleibt für das bereits begonnene Wiedergabeintervall ausgeschlossen. Das folgende pünktliche Paket startet am nächsten Blockrand.

[Phase-K-Referenzaufnahmen und Messmethode](OpenDAW-Cluster-Audio-Latenz.md) · [Phase-K.1-Blockdiagnose](OpenDAW-Cluster-PCM-Unterlaeufe.md)
