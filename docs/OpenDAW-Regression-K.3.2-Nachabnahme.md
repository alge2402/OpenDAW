# Regression-Nachabnahme – OpenDAW 1.0.1 K.3.2

## Windows Release

Die vollständige Release-Suite mit 1.839 CTest-Fällen lief mit höchstens 900 Sekunden pro Fall. Der erste Lauf wurde durch fehlenden `ffmpeg` im geerbten `PATH` und ein fehlendes Mutagen-Modul beeinträchtigt. Die MP3- und Ogg-Fixture-Zweige wurden danach mit dem vorhandenen FFmpeg seriell wiederholt und bestanden einschließlich ihrer abhängigen Tests. Die vier unabhängigen Metadatenprüfungen bestanden im abschließenden Lauf mit gleichzeitig gesetzten lokalen FFmpeg- und Mutagen-Pfaden.

Nach den gezielten Wiederholungen blieben acht fehlgeschlagene Fälle:

| Fall | Erste Klassifikation |
| --- | --- |
| `cluster_c2.audio_memory_minimum` | Ressourcen-/Umgebungsproblem oder Produktfehler; Auftrag scheitert in `preparing`, weitere Ursache offen |
| `cluster_c3_4_c.content_audio_reconnect` | Reproduzierbarer Cluster-Transferfehler; reale Teilübertragung nicht beobachtet |
| `cluster_c3_4_c.content_audio_persist` | Reproduzierbarer Cluster-Transferfehler vor atomarer Clip-Veröffentlichung |
| `cluster_c3_4_c.content_audio_split` | Reproduzierbarer Cluster-Transferfehler vor atomarer Clip-Veröffentlichung |
| `cluster_c3_4_c.content_audio_relink` | Reproduzierbarer Cluster-Transferfehler vor atomarer Clip-Veröffentlichung |
| `cluster_c3_4_a.gui_mixer` | GUI-Test kann Submix-Mixer/Automationsaktion nicht bestätigen |
| `cluster_c3_4_d.performance_live_reconnect` | Erwartung alter Pakete nach Wiederverbindung nicht erfüllt |
| `track_fx_native.mcp_directories` | Produktions-GUI listet nicht alle erwarteten freigegebenen Verzeichnisse |

Der K.3.2-Einzelabgleich weist alle acht verbliebenen Windows-Release-Fälle bereits vor K.3 als `Altfehler` aus. Die aktuelle Wiederholung reproduzierte sie erneut. Für mehrere stehen frühere kontrollierte PASS-Läufe neben den historischen FAIL-Läufen; die Befunde sind intermittierend, aber nicht neu in K.3.2 eingeführt. Bei den vier Audio-Transferfällen meldet die aktuelle Diagnose `assetUnavailable`, während der Worker-Kanal synchronisiert und kein Transferangebot aktiv ist. Das ist ein belastbarer technischer Befund für die offene Cluster-Fehlerkette, aber kein Beleg dafür, ob Produkttransport oder Testtopologie verantwortlich ist. Die vollständige aktuelle Zuordnung und Vorhistorie steht in `../out/qa/dsp-k32-nachabnahme-20261223/Regression-Offene-Releasefaelle.csv`.

Der Ubuntu Release-Stand aus K.3.2 hatte 1.672 von 1.680 Fällen bestanden. Der Linux-Katalog aus K.3.2 hatte acht offene Release-Fälle; er wurde in dieser Sitzung nicht erneut ausgeführt und bleibt historische Klassifikation: vier frühere Altfehler und vier GUI-Fälle, die eine direkt erreichbare Adresse im Netz `LAN-ADDRESS/24` benötigen. Die Ubuntu-VM befand sich laut K.3.2-Inventar im Hyper-V-Netz `LAN-ADDRESS/20`; diese vier Fälle waren dort Umgebungsfälle.

Nach den Environment-Wiederholungen bestanden 1.831 von 1.839 Release-Fällen; acht vor K.3 bekannte, teilweise intermittierende Altfehler blieben offen: `cluster_c2.audio_memory_minimum`, die vier genannten C3.4-C-Transferfälle, `cluster_c3_4_a.gui_mixer`, `cluster_c3_4_d.performance_live_reconnect` und `track_fx_native.mcp_directories`. Ein anschließender nativer 15-s-Audioreplay des 64er-Submixes bestand ebenfalls nicht: 1 Worker-Fristverletzung und 256 Stummframes. Der erste Release-Lauf hatte 77 Nicht-Pässe, darunter 66 wegen nicht erzeugter Medien-Fixtures übersprungene Folgefälle.

## Windows Debug

Der Debug-Build bestand nach Setzen der lokalen MSVC-x64-Umgebung. Die Debug-Suite wurde bei 476 von 1.839 Fällen beendet, da mehrere GUI-Tests die Eingabe mit „not foreground“ bzw. „pointer is occluded“ ablehnten. Zusätzlich war `sampler_presets.windows_seed` wegen fehlendem Vordergrund fehlgeschlagen. Der Lauf ist `INCOMPLETE`; er ist keine vollständige Debug-Abnahme. Die DSP-Worker- und Schedulerfälle innerhalb des Laufs bestanden.

## Linux-Konfigurationen

| Build | Ergebnis |
| --- | --- |
| GCC Debug | `BLOCKED` – Ubuntu-VM/Ubuntu worker in dieser Sitzung nicht erreichbar |
| GCC Release | `BLOCKED` – Ubuntu-VM/Ubuntu worker in dieser Sitzung nicht erreichbar |
| Clang Debug | `BLOCKED` – keine erreichbare Ubuntu-Umgebung |
| Clang Release | `BLOCKED` – keine erreichbare Ubuntu-Umgebung |

## Build- und Regressionstreue

Release und Debug verwenden vorhandene, getrennte Buildverzeichnisse. Die Fehler wurden nicht aus CTest herausgefiltert. Audio-/Belastungsprüfungen erhielten eine maximale Einzelfallgrenze von 900 Sekunden. Windows-Release-Langzeitnachweise und frühere Ubuntu-Ergebnisse sind historisch, keine neuen Läufe.
