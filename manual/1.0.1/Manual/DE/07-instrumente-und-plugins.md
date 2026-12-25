# 07 Instrumente und Plugins

[Zurück](06-midi-und-pianoroll.md) · [Inhaltsverzeichnis](README.md) · [Weiter](08-mixer-und-automation.md) · [English](../EN/07-instruments-and-plugins.md)

## SoundFonts, interne Klänge und Presets

![SoundFont-Editor mit Presets](../assets/soundfont.png)

1. Öffne **Plugins → Instrumente / SoundFonts**. Wähle die Zielspur unter **MIDI-Spur / Group-Sound**.
2. Wähle **SF2/SF3 laden...** und öffne deine Datei. Wähle Bibliothek und Preset. **Instrument zuweisen** übernimmt Bank und Program für die Spur. **Sinus-Fallback** wählt den internen Sinus.
3. Verwende **Datei austauschen...** zum Neuverknüpfen einer fehlenden oder verschobenen Bank. Prüfe danach Bank, Program und Klang. Die Standard-SoundFont-Option kann MIDI-Spuren automatisch versorgen. Große Banken brauchen genügend Datei-, Sample- und RAM-Budget. Entlade unbenutzte Banken, bevor du ein Budget verkleinerst.
4. Über **OpenDAW Sampler...** bearbeitest du eigene Sample-Zonen. Im [SoundFont-Editor](#soundfont-editor) lassen sich eigene SoundFont-Projekte getrennt von der Originalbank bearbeiten. Presets beschreiben wiederverwendbare Instrumenteneinstellungen. Halte die referenzierten Medien für eine spätere Wiederherstellung verfügbar.

**Optionale Praxisbeispiele:** A002 ConcertPiano für die lokale Piano-Spur und B102 FS Strings für eine Streicher-Spur auf dem Linux-Worker. Beide sind eigene Roland-Fantom-X-SoundFonts. Sie gehören nicht zum Lieferumfang. Wähle die Bibliothek und das in deiner Datei angezeigte Preset. Der QA-Aufbau verwendete in beiden geprüften Einzeldateien Bank 0, Program 0. Für andere Dateien gilt die jeweilige Presetliste.

## SoundFont-Editor

1. Öffne **Werkzeuge → SoundFont-Editor**. **SF2 inspizieren…** öffnet eine SF2- oder SF3-Bank zur Ansicht. Verwende **Als Bearbeitungskopie übernehmen**, wenn die Bank eine Konvertierung zulässt.
2. Importiere unter **Instrumente und Zonen** eigene Samples und stelle Noten- und Velocity-Bereich, Grundton und Loop ein. Ordne im Reiter **Presets** Instrumente einer Bank und Programmnummer zu.
3. Klicke **Vorschau vorbereiten** und spiele das Preset auf der Vorschauklaviatur. Speichere das bearbeitbare Projekt als `.odsfproj`. Erzeuge mit **SF2 exportieren…** bei Bedarf eine Bank für den Instrumentenbrowser.

## VST3 scannen und verwenden

![VST3-Browser aus dem QA-Test](../assets/vst3-browser.png)

1. Installiere das native x64-Plugin auf dem Zielhost. Öffne **Plugins → VST3-Browser / scannen / Instrumente** und wähle den Scan oder einen zusätzlichen Pfad. Warte auf den Status des Plugins. Nutze Suche, Hersteller, Typ und Kategorie zum Filtern.
2. Für einen Klanggenerator wähle ein als Instrument gekennzeichnetes Plugin mit Status **OK**, eine MIDI-Zielspur und **Als Instrument**. Lade es und starte einen kurzen MIDI-Clip.
3. Für einen Insert öffne den Effektbereich des Kanals oder **Plugins → Master-Insert-Effekte bearbeiten**. Füge einen Effekt hinzu oder ersetze gezielt einen Slot. Die Reihenfolge der Slots beeinflusst das Signal. Bypass und Entfernen haben unterschiedliche Auswirkungen auf die Kette.
4. Wähle den geladenen Slot und öffne sein Pluginfenster. Falls kein Editor zur Verfügung steht, nutze die angebotenen Parameter im Browser. Parameterautomation ist dort möglich, wo das Plugin einen geeigneten Parameter meldet.

![VST3-Integrationstest unter Windows](../assets/vst3-instrument.png)

Bei Timeout, Fehler oder Absturz prüfe den Scanner- und Slotstatus. Scanne das betroffene Plugin erneut und prüfe **Hilfe → Systemdiagnose**. Stelle bei Projekten aus einem anderen Betriebssystem sicher, dass dieselbe Plugin-Klasse nativ vorhanden ist. Die Bibliothek eines Workers und dessen Scanstatus prüfst du auf dem Zielhost oder im zugehörigen Host-Katalog.

## VST3-Programme und Presets über MCP

Wähle die vorhandene MIDI-Spur mit `list_tracks` und ein Instrument aus dem Scanner-Katalog. OpenDAW kann benannte Programme ansprechen, die der VST3-Host für die aktive Instanz anzeigt. Kompatible `.vstpreset`-Dateien kannst du in einem freigegebenen Ordner suchen. Bei Dateipresets prüft OpenDAW die vollständige VST3-Komponenten-ID und erfasst nach dem Laden den nativen Zustand.

Die Programmauswahl kann je nach Plugin und Version fehlen. Kontakt 8 verwendet für seine Libraries den eigenen Adapter. Interne Browser wie in FM8 und Battery 4 bleiben im Pluginfenster zugänglich. Speichere das Projekt wie gewohnt, damit OpenDAW den erfassten Zustand beim Öffnen wiederherstellen kann. [Arbeitsschritte und Ladeprüfung](12-mcp-und-opencode.md#6-vst3-instrumente-und-presets-per-mcp)

## Pluginfenster per MCP bedienen

Wähle die vorhandene Spur und den geladenen VST3-Slot auf dem richtigen Host. Auf dem lokalen Host funktioniert die grafische Steuerung ohne Cluster. Ein Cluster-Worker muss gekoppelt und erreichbar sein. Gib das konkrete Pluginfenster auf dem Zielhost frei. Der Client kann den Bildausschnitt dieses Editors abrufen und innerhalb seiner logischen Abmessungen klicken, scrollen und tippen. Unter Windows können gezielte Mausereignisse auch dann ankommen, wenn der MCP-Client oder der Remote-Viewer im Vordergrund steht. Tastatureingaben benötigen den Fokus im freigegebenen Editor. Blockierende Dialoge werden auf dem Zielhost bedient. Ob ein Plugin eine Eingabe unterstützt, hängt vom nativen Editor ab.

Speichere einen grafisch gewählten Klang nach der Bestätigung im Editor mit `plugin_capture_state` im Projekt. Für eine Wiederverwendung erstelle ein benanntes OpenDAW-Zustandspreset. Der Katalog liegt auf dem jeweiligen Zielhost. OpenDAW prüft bei der Wiederherstellung den Plugin-Schlüssel, die VST3-Klassen-ID und die Prüfsumme. [FM8 und Kontakt 8 bedienen](12-mcp-und-opencode.md#7-vst3-pluginfenster-per-mcp-bedienen)

[Zurück](06-midi-und-pianoroll.md) · [Inhaltsverzeichnis](README.md) · [Weiter](08-mixer-und-automation.md) · [English](../EN/07-instruments-and-plugins.md)

## Sampler und Sample-Bibliotheken

Öffne **Werkzeuge → Sample Browser**, füge eine vorhandene Sample-Bibliothek hinzu und warte auf den Scan. Filtere die Liste und höre bei Bedarf eine Vorschau ab. Weise eine passende Datei dem Sampler einer MIDI-Spur zu. Im Sampler legst du Zonen, Grundton, Noten- und Velocity-Bereiche, Start, Loop und Abspielmodus fest. Ein Sampler-Preset verweist auf seine Samples. Halte die Dateien verfügbar und verknüpfe fehlende Dateien mit ihren Ersatzpfaden. Das RAM-Budget und Streaming betreffen Speicherbelegung und Vorladen.

## Native und isolierte VST3-Verarbeitung

Beim nativen Betrieb verarbeitet der Host das Plugin im OpenDAW-Prozess. Die isolierte Verarbeitung nutzt den mitgelieferten VST3-Scanner im Worker-Modus. Für einen isolierten Probelauf in einem getrennten Profil kann eine Moduldatei in `out/user-settings/plugin-timeouts.xml` eingetragen werden. Die XML-Wurzel heißt `OPENDAW_PLUGIN_TIMEOUTS`, ein Eintrag lautet `<ISOLATED module="Name.vst3"/>`. Verwende den exakten Moduldateinamen und starte OpenDAW neu. Sichere eine vorhandene Einstellungsdatei vor einer Änderung.

Teste Scan, Wiedergabe, Automation und Zustandswiederherstellung mit dem konkreten Plugin. Isolierung kann Blocklatenz hinzufügen. Bestimmte grafische Fernbedienfunktionen sind im lokalen isolierten Prozess nicht verfügbar. Beim Projekttransfer müssen Class-ID, Version, Zustand und eine auf dem Zielhost verfügbare kompatible Moduldatei zusammenpassen. Fehlende Klassen bleiben als Platzhalter nachvollziehbar.
