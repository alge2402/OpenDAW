# OpenDAW 1.0.1 – Linux-MCP-Abnahme · Phase J

Die vier Linux- und die zwei Windows-Testbuilds lieferten dieselben 461 eindeutigen Werkzeugdefinitionen. Der sortierte vollständige JSON-Katalog hat SHA-256 `2499e7a71847948c6c0ca2cdf7df31924a1c2dbbd3b0e15e9b41926c98f91aaa`. Alle 13 Multicore-DSP-Werkzeuge sind enthalten. Geprüft wurden STDIO in beiden Protokollformen, verwaltetes lokales HTTP, autorisiertes HTTPS auf Loopback und das private OpenCode-Profil.

HTTP und HTTPS wurden nur an den isolierten Testlistenern betrieben. HTTPS wies einen falschen Token mit HTTP 401 ab. Nach Löschung der Testsitzung wurde die alte Sitzungskennung mit HTTP 404 abgewiesen. Die DSP-Regressionsprüfung deckt lokale Einzelbestätigung, Ablehnung, Revisionen, Moduswechsel und die beobachtbare Worker-Telemetrie ab.

In einem realen Wiedergabelauf beantwortete der Owner drei gleichzeitige lokale HTTP- und danach drei gleichzeitige HTTPS-Sitzungen. Die 294 protokollierten Vorgänge umfassen 288 erfolgreiche Lesevorgänge und sechs erwartete Ablehnungen eines globalen DSP-Schreibzugriffs. Die DSP-Revision blieb dabei gleich.

Beim kombinierten Test liefen Loop-Wiedergabe, ein VST3-Editor, der DSP-Leistungsmonitor und ein 768.000-Frame-Export gleichzeitig. Alle 288 erfolgreichen Lesevorgänge fielen in diesen Exportzeitraum. Der Owner wechselte anschließend kontrolliert zu AUTO. Die Callback-Zähler meldeten 1.782 Aufrufe und null Deadline-Überschreitungen. Die GUI-Maximallücke betrug 93,01 ms.

**Erster Lastlauf.** 288 erfolgreiche Lesevorgänge, 288 in SERIAL und 0 in AUTO. 288 fielen in die Überlappung von Wiedergabe, Export und Editor. 6 globale Schreibversuche wurden wie erwartet abgelehnt. Der Owner meldete 1.782 Callbacks und 0 Budgetüberschreitungen. Die Zuordnung nutzt monotone Zeitstempel und Zustandsproben alle 500 ms.

| Protokoll | Lesevorgänge | P50 ms | P95 ms | Max. ms |
| --- | --- | --- | --- | --- |
| local-http | 144 | 12,795 | 15,328 | 19,118 |
| authorized-https | 144 | 13,138 | 56,454 | 64,931 |

**Lastlauf beim Wechsel auf AUTO.** 288 erfolgreiche Lesevorgänge, 78 in SERIAL und 210 in AUTO. 288 fielen in die Überlappung von Wiedergabe, Export und Editor. 6 globale Schreibversuche wurden wie erwartet abgelehnt. Der Owner meldete 1.781 Callbacks und 0 Budgetüberschreitungen. Die Zuordnung nutzt monotone Zeitstempel und Zustandsproben alle 500 ms.

| Protokoll | Lesevorgänge | P50 ms | P95 ms | Max. ms |
| --- | --- | --- | --- | --- |
| local-http | 144 | 12,619 | 16,359 | 19,745 |
| authorized-https | 144 | 25,056 | 67,188 | 69,463 |

[Werkzeugkatalog](../out/qa/dsp-j/evidence/results/gcc-release-mcp-catalog.json) · [HTTPS-Prüfprotokoll](../out/qa/dsp-j/evidence/results/gcc-release-mcp-https.json) · [OpenCode-Verbindung](../out/qa/dsp-j/evidence/logs/opencode.log) · [MCP-Aufrufe beim Wechsel](../out/qa/dsp-j/evidence/results/mcp-live-mcp-mode-window/requests.json) · [Korrelierte Zustandsdaten](../out/qa/dsp-j/evidence/results/cases/mcp-mode-window/experiment.jsonl) · [Detailwerte aller Messungen](../out/qa/dsp-j/evidence/results/report-data.json)
