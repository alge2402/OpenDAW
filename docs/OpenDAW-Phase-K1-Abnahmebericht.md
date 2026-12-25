# OpenDAW 1.0.1 – Phase-K.1-Abnahmebericht

**Stand 20. Dezember 2026 · Teilabnahme.** Windows Release hat alle 230 bisherigen Regressionstests bestanden. Im privaten LAN wurde mit Linux als Master und Windows als Worker Live-Audio ausgegeben und in beiden Bearbeitungsrichtungen gearbeitet. Der Ubuntu worker wurde während der Prüfungen ausgeschaltet. Damit fehlen die abschließenden bidirektionalen LAN- und Langzeitergebnisse sowie die vollständigen Linux-Regressionsnachweise.

## PCM, Zeitbasis und Mixer

- Die Analyse ordnet alle 192 PCM-Fehlblöcke aus Phase K einem leeren Eingangsring am Master zu. Der Worker hatte alle zugehörigen Blöcke berechnet und der Sendequeue übergeben. 56 Rückgaben wurden nach Beginn ihres Wiedergabeblocks angenommen. Für 136 Rückgaben enthält der alte Trace keinen passenden Annahme-Eintrag. Der genaue Anteil von Transport, Scheduling und Queue-Wartezeit lässt sich aus dieser Aufzeichnung nur eingrenzen.
- Phase K.1 entscheidet am ersten Sample jedes PCM-Blocks, ob die Rückgabe für den gesamten Block vorliegt. Spätere Pakete bleiben aus dem laufenden Wiedergabeblock ausgeschlossen. Dazu kommen getrennte Zeitmarken für Anfragequeue, Worker-Eingang und abgewiesene Rückgaben. Der Ring hält weiterhin 64 Blöcke je Rückgabe. Die konfigurierte Playout-Verzögerung bleibt bei 9.728 Frames beziehungsweise 202,667 ms bei 48 kHz.
- Beim Linux-Master mit direktem ALSA-Ausgang lag die in Phase K gemessene Callback-Kadenz rund 13,61 ppm unter 48 kHz. Beim Windows-Master mit Realtek-Ausgang lag sie im beobachteten zehnminütigen Fenster rund 0,13 ppm darüber. Die Master-Timeline bestimmt die PCM-Anfragen und die zugehörigen Samples. Der gemessene Verlauf belegt kein fortschreitendes Leerlaufen durch den Taktunterschied. Die vorhandene Sample-Zeitbasis bleibt erhalten.
- Der Master-Solo-Schalter für die Cluster-Spur schaltet die gemeinsame Worker-Rückgabe in der Master-Summe frei. Der Worker wendet seine eigenen Solo- und Submix-Regeln an. Im physischen B-Test waren Master-Cluster-Solo, die Kombination mit lokaler Solo-Auswahl und der Vorrang von Mute messbar. Der Windows-Release-Test zur Live-Zeitbasis bestand. Die separate Phase-K-Referenz ergab nach der Einblendung 0 Samples relativen Live-Versatz. Der bekannte Dexed-Versatz von ±32 Samples bleibt als separater Plugin-Befund dokumentiert.

[PCM-Diagnose](OpenDAW-Cluster-PCM-Unterlaeufe.md) · [Clock-Drift](OpenDAW-Cluster-Clock-Drift.md) · [Latenzkompensation](OpenDAW-Cluster-Latenzkompensation.md) · [Solo-Abnahme](OpenDAW-Cluster-Solo-Abnahme.md)

## Betrieb auf Windows QA und Ubuntu worker

| Prüfung | Ergebnis |
|---|---|
| A · Windows-Master / Linux-Worker | Der erste Verbindungsversuch blieb auf TCP 48761 bei SYN-SENT. Danach war am aktuellen Windows-QA-Build eine eingehende Freigabe im privaten Profil sichtbar. Der geplante Gegenversuch konnte mit ausgeschaltetem Ubuntu worker nicht beginnen. |
| B · Linux-Master / Windows-Worker | TLS-Paarung, physische Linux-Ausgabe und Live-PCM bestätigt. Beide DSP-Pools arbeiteten mit MANUAL 4. In einem 115,827-s-Funktionsfenster mit Mixereingriffen übergab der Windows-Worker 10.858 PCM-Blöcke an die Sendequeue und meldete keine lokale DSP-Worker-Fristverletzung. |
| B · Worker-Render und Export | Worker-Render übertragen und QA-Projekt gespeichert. Die gemeinsame WAV-Ausgabe enthält 5.585.477 Samples je Kanal bei 48 kHz. Der Render- und WAV-Nachweis liegt auf dem Ubuntu worker. Die WAV-Datei `Phase K.1 - Linux-Master 48k.wav` im Verzeichnis `phase-k1/c3-10-k-b-smoke/linux/` trägt SHA-256 `bfd449fd73d477d2069acc387b78a1b8275e2323eee649e97b766f706c648beb`. |
| B · Besitzerbearbeitung | 50 erfolgreiche Matrixeinträge für Master → Worker und Worker → Master. Belegt sind unter anderem Spur- und Clipoperationen, Piano Roll, Audio-Clips, Undo/Redo, Mixer-Einstellungen und Submixes. Gleichzeitige Bearbeitung und gezielte Änderung und Löschung von Automationspunkten über LAN bleiben offen. |
| B · Wiederverbindung und Projektöffnung | Die QA-Widerrufsschaltfläche hatte vor diesem Versuch auch die Bindungsfreigabe im isolierten Profil gelöscht. Der Worker meldete `bindingPermissionRevoked`. TLS verband sich erneut. Die Bindungs- und Transport-Synchronisierung blieb aus. Das gespeicherte Projekt wurde in diesem Versuch nicht aktiviert. Der Versuch mit fortbestehender Bindungsfreigabe bleibt offen. |
| Beide Rollen · vollständige Abnahme | Prozessneustarts, physische Fehler- und Transportsequenzen sowie die Ausgabe nach erneuter Projektöffnung erfordern weitere LAN-Läufe. Alle zehn angeforderten Langzeitmessfenster blieben ungestartet. |

[LAN-Editiermatrix](OpenDAW-Cluster-LAN-Editiermatrix.csv) · [Langzeitabnahme](OpenDAW-Cluster-Langzeitabnahme.md) · [Benchmarkmatrix](OpenDAW-Cluster-Benchmarks.csv) · [Worker-Messfenster](../out/qa/dsp-k1/b-smoke-worker-live-window.json) · [Wiederverbindungsprotokoll](../out/qa/dsp-k1/b-smoke-recovery-observations.json)

## Regressionen und Builds

| Konfiguration | Stand |
|---|---|
| Windows MSVC Release | Vollständiger Lauf mit **230/230** bisherigen Tests und **717/724** in der Gesamtauswahl mit Cluster-Zusatzfällen. Alle 17 zuletzt fehlgeschlagenen Fälle bestanden, ebenso der native Cluster-Editor. |
| Windows MSVC Debug | Vollständiger Lauf mit **226/230** bisherigen Tests und **714/724** in der Gesamtauswahl mit Cluster-Zusatzfällen. |
| Ubuntu 24.04 GCC Release | Vollbuild mit Exitcode 0. Gezielte Prüfung 8/8 einschließlich PCM- und Sampler-Regression. Die vollständige CTest-Suite startete. Ihr Abschlussstand ist seit dem Ausschalten nicht abrufbar. |
| Ubuntu 24.04 Clang Release | Anwendungsbuild mit Exitcode 0. Ein vollständiger Build- und CTest-Abschluss war vor dem Ausschalten noch nicht bestätigt. |
| Ubuntu 24.04 GCC Debug | Konfiguration abgeschlossen, Vollbuild im letzten abrufbaren Stand in Arbeit. Vollständiges CTest-Ergebnis und gezielte Sampler-Abnahme offen. |
| Ubuntu 24.04 Clang Debug | Paralleler Vollbuild mit Exitcode 0. Vollständiges CTest-Ergebnis und gezielte Sampler-Abnahme offen. |

Vier Release-Cachefälle und der Offline-Audioauftrag mit 64 MiB bestanden im gezielten Nachlauf mit kurzem Arbeitsverzeichnis und denselben Testdateien. In Debug bestanden drei Cache-Nachläufe mit kurzen Pfaden. Die gezielte Windows-Debug-Prüfung bestand 12/12, darunter vier Sampler-Fälle sowie PCM-Routing, Jitter, Epochenwechsel und Loop-Kontinuität. Die zusammenhängenden CTest-Ergebnisse bleiben separat erhalten. Zwei weitere Cluster-Tests prüfen noch frühere Annahmen zum abgeschalteten Master-Cluster-Solo und zur Zählung alter PCM-Pakete. Die aktualisierten Testassertionen waren vorbereitet und wurden für diesen Bericht nicht gebaut.

Bei 63 von 73 Vordergrundstichproben im Release-Lauf stand ein Fenster der isolierten OpenDAW-Tests im Vordergrund. Der vorherige Fehler beim Zugriff auf das Vordergrundfenster trat in den 17 Fällen nicht erneut auf. Als Nachweis sind JUnit-Daten, Testliste, Vordergrundkategorie und Cursorstichproben vorhanden.

In Windows Debug scheiterten `sampler.windows.open`, `sampler_c.windows_underflow` und `sampler_c.windows_close` am Vordergrundzugriff. In allen drei Fällen meldete der Testtreiber 0 zugestellte rohe Klicks und brach den betroffenen Schritt nach seiner 20-Sekunden-Grenze ab. Der Debug-Fall `plugins.scanner_multicore_1` meldete einen stockenden GUI-Heartbeat während des Scannerlaufs. Die vier Fälle bestanden in Windows Release. Beim Scannerlauf bleibt die Ursache des stockenden Heartbeats offen. Im Debug-Zusatzfall des nativen Cluster-Editors meldete der Testtreiber `foreground_owned=0`. Drei Eingaben wurden protokolliert, der erwartete Gain-Wert blieb bei 0,5. Der native Editor bestand im Release-Lauf.

[Release-JUnit](../out/qa/dsp-k1/windows-release-current-regression/ctest.xml) · [Release-Fallliste und GUI-Diagnose](../out/qa/dsp-k1/windows-release-phase-k1-diagnostic.json) · [Release-Nachläufe](../out/qa/dsp-k1/windows-release-current-shortpaths/results.json) · [Debug-JUnit](../out/qa/dsp-k1/windows-debug-current-regression/ctest.xml) · [Debug-Fallliste](../out/qa/dsp-k1/windows-debug-phase-k1-diagnostic.json) · [Debug-Nachläufe](../out/qa/dsp-k1/windows-debug-current-shortpaths/results.json)

## MCP

Die sechs geprüften MCP-Builds lieferten denselben Katalog mit 461 eindeutigen Werkzeugen und 13 lokalen DSP-Werkzeugen. Der normalisierte Katalog trägt SHA-256 `8f4afa00d93551813bb8be5afa52d64330b92b34f983f0678243f3f43355a357`. Windows Release bestand die DSP-Werkzeug-, Berechtigungs-, HTTP- und autorisierten HTTPS-Prüfungen. STDIO wurde bei der Werkzeugabfrage und bei Funktionsprüfungen verwendet. OpenCode 1.18.34 zeigte den isolierten Testserver als verbunden. Die tatsächliche ChatGPT-Desktop-Sitzung wurde nicht geprüft. Die Computer-Use-Skill-Anleitung schließt die Automatisierung der ChatGPT-Desktop-Oberfläche aus.

[Windows-Katalognachweis](../out/qa/dsp-k1/catalogues/summary.json) · [Windows-Release-JUnit](../out/qa/dsp-k1/windows-release-current-regression/ctest.xml)

## Artefakte und Integrität

Die Windows-Testbuilds und der Linux-Quellbaum basieren auf dem beidseitig abgeglichenen Manifest mit 3.556 Dateien. Der SHA-256 des Quellmanifests lautet `78cdb706dc773cda822fa3b998667a755a9a5d7b2e0aab32077bfa3895f06903`. Die Prüfsummenlisten der beiden lieferbaren Windows-Testverzeichnisse umfassen jeweils 55 Laufzeitdateien. Die Linux-Builds, Logs und zusätzlichen QA-Dateien liegen unter `/home/qa/OpenDAW-1.0.1-Multicore-QA/phase-k1/`. Dort liegen unter `results/gcc-release-targeted.xml` die acht gezielten GCC-Release-Ergebnisse und unter `results/current-gcc-release-ctest/` die Protokolle des gestarteten Volltests. Die OpenCode-Instanz ist unter `results/opencode-session` protokolliert. Ein endgültiges Linux-Archiv mit Prüfung aller Dateihashes war mit ausgeschaltetem Ubuntu worker nicht möglich.

- [Windows-Debug-Testbuild](../out/qa/dsp-k1/delivery-debug/OpenDAW.exe) und [SHA-256](../out/qa/dsp-k1/windows-debug-r1.sha256)
- [Windows-Release-Testbuild](../out/qa/dsp-k1/delivery-release/OpenDAW.exe) und [SHA-256](../out/qa/dsp-k1/windows-release-r1.sha256)
- [Quellmanifest](../out/qa/dsp-k1/source-manifest.json), [Windows-Originalprüfung](../out/qa/dsp-k1/windows-original-integrity.json) und [Prüfsummen der QA-Nachweise](../out/qa/dsp-k1/phase-k1-windows-qa.sha256)
- [Windows-QA-Screenshot](../out/qa/dsp-k1/c3-10-k-b-smoke/windows/gui-12.png) und [48-kHz-Impulsreferenz](../out/qa/dsp-k1/c3-10-k-b-smoke/windows/phase-k-qa-impulse.wav)

Die Windows-Integritätskontrolle verglich 2.382 externe Dateien und 23 Originalprojekte mit den früheren SHA-256-Werten. Alle stimmten überein. Für Linux steht die abschließende Integritätskontrolle aus. Phase K.1 blieb bei Version 1.0.1 und verwendete Entwicklungsverzeichnisse sowie private QA-Profile. Für Phase K.1 wurde von der QA keine dauerhafte Firewall-Freigabe angelegt. Eine Windows-Freigabe für die Testanwendung wurde später im privaten Profil beobachtet. Native Linux-Versionen von VSTi-Synth und VSTi-FX fehlen weiterhin. DPI- und NI-Hörprüfungen bleiben offen. Phase L wurde nicht begonnen. Produktive Installationspakete wurden nicht erstellt.

Beim ersten Windows-K.1-Build hatte eine Pfadangabe vier Nebenprotokolle aus Phase K überschrieben. Die K.1-Dateien wurden in das K.1-Nachweisverzeichnis verschoben. Die älteren Vollsuiteberichte, Archive und Testbuilds lagen separat. Beim Windows-Release-Link blockierte eine laufende B-QA-Instanz zeitweise eine Testdatei. Nach dem regulären Beenden der QA-Instanzen wurde der Build erfolgreich wiederholt. Beide Windows-LAN-Testprozesse meldeten Exitcode 0. Der Windows-Testtreiber und seine Beobachtungshilfe wurden nach den vollständigen Läufen beendet. Bei der abschließenden Prozessprüfung waren keine Windows-QA-Prozesse dieser Phase mehr aktiv. Der Aufweckversuch nach dem Ausfall beschränkte sich auf ein Wake-on-LAN-Paket an den Ubuntu worker.
