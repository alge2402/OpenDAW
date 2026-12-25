# OpenDAW 1.0.1 – Linux-MCP im QA-Profil

Der MCP-Server heißt `OpenDAW-MCP-Server`. Die vollständigen Builds erzeugen ihn unter dem jeweiligen `build/<konfiguration>/src/bridge/OpenDAWMCPServer_artefacts/<Debug|Release>`. Neben der jeweiligen App liegt eine zweite Kopie für die verwaltete Oberfläche. STDIO benutzt den Linux-IPC-Endpunkt des laufenden OpenDAW-Owners. App und Client erhalten dieselben Werte für `OPENDAW_AI_PIPE_SUFFIX` und `XDG_RUNTIME_DIR`. Der Server kann von einem beliebigen lokalen Arbeitsverzeichnis aus gestartet werden. Das Beispiel verwendet einen privaten Projektordner.

```bash
cd /home/qa/OpenDAW-1.0.1-Multicore-QA
qa=$(pwd)
source run/profile.sh "$qa" mcp-manual
cd "$OPENDAW_PROFILE_DIRECTORY"
"$qa/build/gcc-release/src/app/OpenDAW_artefacts/Release/OpenDAW" &
server="$qa/build/gcc-release/src/bridge/OpenDAWMCPServer_artefacts/Release/OpenDAW-MCP-Server"
"$server" --version
```

Der Owner schaltet die Bridge und beabsichtigte Zugriffe über die lokalen Einstellungen frei. Die Starthelfer erstellen das Profil mit Benutzerzugriff und verwenden kurze private Runtime-Pfade für die Unix-Sockets. Ein OpenCode-Profil für den gleichen Owner startet die Linux-Binärdatei als lokalen STDIO-Server mit derselben IPC-Umgebung. Der Verbindungsnachweis unter OpenCode 1.18.34 verwendete einen eigenen Konfigurationsordner und zeigte genau einen verbundenen QA-Server. Er umfasst den Verbindungsaufbau und keine Modellabfrage.

| Prüfung | Beobachtung |
| --- | --- |
| STDIO | 461 eindeutige Werkzeuge in GCC/Clang, Debug/Release. Klassische und moderne Protokolltestfälle bestanden. |
| Kataloggleichheit | Die vier Linux-Kataloge und beide Windows-H.1-Kataloge sind nach Sortierung bytegleich. SHA-256 `2499e7a71847948c6c0ca2cdf7df31924a1c2dbbd3b0e15e9b41926c98f91aaa`. Alle 13 Multicore-DSP-Werkzeuge sind enthalten. |
| HTTPS über Loopback | GCC Debug und Release lieferten je 461 Werkzeuge. Temporäres lokales Zertifikat mit IP-SAN 127.0.0.1, vertrauensgeprüfter Client, abgelehnter falscher Token (401) und gelöschte Sitzung, die anschließend mit 404 abgewiesen wurde. |
| Produktionsprofil | Die QA benutzt eigene Socketnamen, lokale Listener und eigene Profile. Produktive Freigaben, Portkonfigurationen und OpenCode-Konfiguration bleiben außerhalb der QA. |

Für die lokale HTTP- und HTTPS-Prüfung werden freie Testports auf `127.0.0.1` verwendet. Bei manuellem HTTPS-Betrieb erwartet der Worker `--https --port 0 --path /qa/streamable-mcp --cert <PEM> --key <PEM>` und einen Token aus `OPENDAW_MCP_HTTP_TOKEN`. Das QA-Skript generiert diesen pro Lauf. Zugangsdaten bleiben im privaten Testprofil. MCP- und JUnit-Rohdaten liegen in den katalog- und transportspezifischen Dateien unter `results` und `logs` auf dem Testrechner.

## Nachweise mit laufendem OpenDAW-Owner

Die regulären OpenDAW-Fenster im GCC-Release- und Clang-Debug-Build waren über eine private Bridge erreichbar. Der separate verwaltete HTTP-Worker band seine Testsitzung auf Loopback. Sein Katalog enthielt 461 eindeutige Werkzeuge. Die verglichene Bridge-Epoch stimmte mit STDIO überein. `mcp_access_ping` öffnete den tatsächlichen Berechtigungsdialog der App.

Im zusätzlichen GCC-Debug-Lauf bestanden alle 21 ausgewählten Linux-IPC- und MCP-Fälle einschließlich verwaltetem HTTP, HTTPS, persistenter STDIO- und HTTP-Autorisierung und Plugin-Editor-Anfrage. Die vollständige Funktions- und Regressionsmatrix führt die jeweils geprüften DSP-, Projekt-, Sampler-, SoundFont- und Transportfälle je Build auf. [Regressionstests](OpenDAW-Linux-Regressionstests.md)

Rohbelege liegen in `results/desktop-96/mcp.json`, `results/desktop-144/mcp.json`, `results/*-mcp-catalog.json`, `results/*-mcp-https.json`, `results/mcp-ipc-early/ctest.xml` und `logs/opencode-phase-i.log` auf dem Testrechner.
