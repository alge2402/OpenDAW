# OpenDAW 1.0.1 – Multicore-DSP-MCP-Testbericht

**Phase F · Windows QA · Windows x64 Debug · 18. Dezember 2026**

| Prüffeld | Ergebnis |
| --- | --- |
| Regression | **Alle 78 Bestandsfälle und drei zusätzliche Prüfgruppen bestanden.** Der vollständige Lauf bestand 80 Fälle. Der HTTPS-Fall bestand separat nach Korrektur des Freigabekommandos im Test. [Gesamtlauf](../out/qa/dsp-f/tests-verification.xml) · [HTTPS-Nachlauf](../out/qa/dsp-f/tests-https.xml) |
| Werkzeugkatalog | **461 eindeutige Werkzeuge**, einschließlich der 13 DSP-Werkzeuge. Die paginierten Katalogtests prüfen die vorhandenen Definitionen und die neuen Ein- und Ausgabeschemas. [Katalog](../out/qa/dsp-f/catalog.json) |
| Lokaler STDIO-Client | Die Tests rufen sämtliche DSP-Werkzeuge auf. Sie prüfen Schemafehler, Ressourcenlimits, Einzelbestätigung trotz Musikprofil, Read-only, Request-ID-Wiederholung, konkurrierende Einstellungsrevision, atomare Konfiguration und GUI-Synchronisierung. [DSP-MCP-Test](../tests/DspMcpTests.py) |
| Lokales HTTP-MCP | Read-only im Regressionstest. Bestätigte Schreibaufrufe, Monitor und reale Gerätewiedergabe in den privaten Referenzläufen. [Benchmarks](Multicore-DSP-Benchmarks.md#phase-f--mcp-abfragen-am-laufenden-dsp) |
| Autorisierter HTTPS-Testzugriff | Der vorhandene TLS-Test prüft die DSP-Abfrage und einen bestätigten globalen Reset zusätzlich zu Autorisierung und Read-only. Er verwendet ein privates Zertifikats- und Projektfixture. [HTTPS-Test](../tests/McpHttpsTests.py) |
| OpenCode | Der private OpenCode-2.4.5-Prozess meldete beide Verbindungen im Serverprotokoll mit jeweils 461 geladenen Werkzeugen. Die separate CLI-Statusanzeige meldete keine konfigurierten Einträge. [OpenCode-Verbindungsprotokoll](../out/qa/dsp-f/opencode-check/discovery.log) |
| Vorhandene externe Verbindung | Der vorhandene OpenDAW-Toolanschluss antwortete mit `daw_unavailable`. Der Phase-F-End-to-End-Nachweis bezieht sich auf die privaten Testlistener. |
| ChatGPT Desktop | Eine laufende Desktop-Installation war vorhanden. Der vorhandene Host verwendet seine bereits eingerichtete MCP-Konfiguration. Der Testbuild wurde separat abgelegt. Eine neue Desktop-Konfiguration und ein Neustart des gemeinsamen Hosts gehörten nicht zum Prüflauf. [Offizielle OpenAI-Dokumentation](https://learn.chatgpt.com/docs/extend/mcp#connect-an-existing-mcp-server) |
| Linux | Elf betroffene Übersetzungseinheiten im isolierten Verzeichnis auf Ubuntu worker jeweils mit GCC 13.3 und Clang 17 übersetzt. Die vollständige Linux-Audio- und MCP-Abnahme folgt nach Phase H. [Kompilierprotokoll](../out/qa/dsp-f/linux-validation.txt) |
| Originalschutz | SHA-256-Abgleich von drei Originalprojekten und sechs produktiven Windows-Binärdateien. Referenzdaten und Plugin-Ausgaben lagen in den jeweiligen Prüfverzeichnissen. [Prüfsummen](../out/qa/dsp-f/protection.json) |

Fünf GUI-Fälle mit früheren JUCE-Assertions wurden mit den bestehenden Assertion-Kriterien separat wiederholt. Alle fünf bestanden. Der neue DSP-MCP-Fall prüft auch den kontrollierten Abbau von Gerät, Bridge und Prozess. Im Bestandslauf wurden die Fälle für verspätete Phase-D-Worker erneut ausgeführt. [Separater JUCE-Nachlauf](../out/qa/dsp-f/tests-assertion-recheck.xml)

Der Windows QA-WASAPI-Ausgabepfad meldet keinen Treiber-XRun-Zähler. Die gemessenen Callback- und Pool-Fristen sind im Leistungsbericht getrennt ausgewiesen. Massive-State-Lock-Konflikte und Kontakt-State-Warnungen bleiben im Plugin-Kompatibilitätsbericht dokumentiert. [Plugin-Kompatibilität](Multicore-DSP-Kompatibilitaet.md)

Der Debug-Build steht in einem separaten Projekt-Unterverzeichnis, weil der bestehende MCP-Client die bisherige Debug-Hilfsdatei geöffnet hielt. Die Prüfkonfiguration legt Anwendung, MCP-Server und Scanner gemeinsam im Lieferverzeichnis ab. [Build](../out/qa/dsp-f/delivery/OpenDAW.exe) · [Build-Protokoll](../out/qa/dsp-f/build.log)
