# OpenDAW 1.0.1 · Phase G · Build und Paketierung

Die Produktversion 1.0.1 wird zentral in `cmake/OpenDAWVersion.cmake` gesetzt. Die Windows-Versionsressourcen, der MCP-Server und die Paketierung leiten ihre Produktversion daraus ab. Song- und Clusterprotokollversionen werden getrennt geführt.

Die Windows-Paketierung erzeugt NSIS-Vollinstallation, NSIS-Update und portables ZIP. Die Ubuntu-Paketierung erzeugt ein amd64-DEB, ein portables Archiv und ein separates Updatearchiv mit geprüftem DEB und nativer Versionsprüfung. Der GitHub-Actions-Workflow baut und testet beide Plattformen und legt die Pakete als Workflow-Artefakte ab. Die Prüfung dieses lokalen Entwicklungsstands ist im [Testbericht](../TEST_REPORT_1.0.1.md) beschrieben.
