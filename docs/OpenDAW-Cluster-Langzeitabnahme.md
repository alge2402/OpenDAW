# OpenDAW 1.0.1 – Cluster-Langzeitabnahme K.1

**Stand 20. Dezember 2026 · ausstehend.** Der Ubuntu worker wurde ausgeschaltet, bevor ein kontrollierter Langzeitlauf begann. Damit lässt sich das Abnahmeziel für Unterläufe, Überläufe, Fristverletzungen, Audiounterbrechungen und Verbindungsabbrüche in keiner der beiden Richtungen bewerten.

| Physische Betriebsrichtung | 10 min linear | 30 min linear | 1 h linear | 2 h linear | 4 h Loop |
|---|---|---|---|---|---|
| Windows-Master / Linux-Worker | Ungestartet | Ungestartet | Ungestartet | Ungestartet | Ungestartet |
| Linux-Master / Windows-Worker | Ungestartet | Ungestartet | Ungestartet | Ungestartet | Ungestartet |

Die vorbereiteten Tests sehen 48 kHz, acht synthetische Signalspuren je Host und MANUAL 4/4 vor. Die physische Geräteausgabe und der 512-Frame-Rückgabepfad werden separat überwacht. Kontrollierte Zeitfenster beginnen nach einer Warmphase mit physischer Master-Ausgabe und fortschreitendem PCM-Rückgabezähler. Die Pufferkapazität und Playout-Verzögerung wurden für K.1 beibehalten.

Der B-Funktionslauf weist 115,827 Sekunden fortschreitender Windows-Worker-Rückgabe mit 10.858 bestätigten Sendequeue-Übergaben und null Worker-DSP-Fristverletzungen in diesem Ausschnitt nach. Während des Funktionslaufs gab es gezielte Mixer-Eingriffe. Die zehn Langzeitfenster haben getrennte Einträge in der Benchmarkmatrix.

[Abnahmebericht](OpenDAW-Phase-K1-Abnahmebericht.md) · [Benchmarkmatrix](OpenDAW-Cluster-Benchmarks.csv) · [B-Funktionsdaten](../out/qa/dsp-k1/b-smoke-worker-live-window.json) · [Historische Phase-K-Langzeitdaten](OpenDAW-Cluster-Langzeittests.md)
