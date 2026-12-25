# MCP- und OpenCode-Nachabnahme

## Windows

Die Release-Regression hat die lokalen DSP-MCP-Werkzeug- und Monitorprüfungen bestanden. Das vorherige K.3.2-Protokoll vergleicht den vollständigen paginierten MCP-Katalog gegen K.3.1: 461 Werkzeugdefinitionen einschließlich 13 DSP-Werkzeugen waren inhaltlich identisch. Dieser historische Vergleich wurde übernommen. Die Windows-Release-Suite enthielt außerdem erfolgreiche HTTP/HTTPS-, Managed-Transport- und STDIO-nahe Integrationsfälle.

Ein aktueller MCP-Verzeichnisfall `track_fx_native.mcp_directories` scheiterte in Release und Debug mit der Erwartung „Production GUI shows every approved folder“. Der K.3.2-Abgleich klassifiziert denselben Fall als vor K.3 bekannten Altfehler und belegt bereits einen Fehler im K.2-Kontrolllauf. Schreibtests an produktiven Projekten wurden nicht ausgeführt.

## Linux und OpenCode

Der Ubuntu worker und die Ubuntu-Hyper-V-QA-VM lieferten in dieser Sitzung keine erreichbaren Laufumgebungen. Lokale WSL-Abfrage ergab keine verfügbare Distributionsausgabe. Ubuntu-GCC/Clang, HTTP/HTTPS und OpenCode unter Ubuntu sind daher `BLOCKED`, nicht `FAIL` oder `PASS`. Die bereits dokumentierten K.3.2-VM-Ergebnisse bleiben historisch.

OpenCode unter Windows wurde nicht separat gestartet. Dafür enthält der Release-Testlauf zwar MCP-Protokoll- und Transportprüfungen, aber keinen vollständigen Ende-zu-Ende-Nachweis eines OpenCode-Clients gegen jede Transportart. Ein vollständiger 461-Werkzeuge-Aufruf über Live-STDIO/HTTP fand in dieser Nachabnahme ebenfalls nicht statt.

## Berechtigungen und Wiedergabe

Die Unit- und MCP-Regressionen decken Berechtigungsregeln ab. Es gab keine Schreibtests auf Originalprojekten. Eine parallele MCP-Abfrage während physischer Audiowiedergabe wurde nicht durchgeführt; daher wird kein Echtzeit-Overhead-PASS behauptet.

## Entscheidung

Katalog- und API-Kompatibilität aus K.3.2 bleibt historisch belegt. Der aktuelle Windows-Verzeichnisfall ist offen. Linux- und OpenCode-Ende-zu-Ende-Abdeckung ist `BLOCKED` bzw. in dieser Nachabnahme nicht ausgeführt.
