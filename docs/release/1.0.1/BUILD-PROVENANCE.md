# OpenDAW 1.0.1 ? Build-Provenienz / Build provenance

Der ?ffentliche Release-Zweig setzt unmittelbar auf dem ?ffentlichen OpenDAW-1.0.0-Zweig auf. Die urspr?ngliche lokale Abnahme ist durch den Referenzcommit 0d866987e57ea9d71d7630059fb0dde38109c9fb und das urspr?ngliche annotierte Tag-Objekt 161b6a7dd5fd2436338e78c19b6854312dec871c nachvollziehbar. Diese lokale Abnahme umfasste sechs Build-Konfigurationen und die pers?nliche Cluster-Abnahme von 20/20. Die Release-Bin?rdateien aus der bereinigten Build-Umgebung erhalten eine eigene technische Abnahme.

Each package carries BUILD_INFO.json and SOURCE_MANIFEST.json. The build metadata identifies the public source commit and supplies the SHA-256 digests of the packaged binaries. The release tag identifies the sanitized source revision. The original source identity above is a historical reference. Windows and Ubuntu builds run in independent QA directories. Both target product version 1.0.1 and project format 35.

Die JUCE-Quellen liegen unter out/vendor/juce, die LAME-Encoderquellen unter third_party/lame. Optionale Beispiel- und Testmedien von JUCE und LAME wurden aus dem Release-Quellbaum ausgelassen. Die zugeh?rigen Quellprogramme, Hinweise und Lizenztexte bleiben enthalten.
