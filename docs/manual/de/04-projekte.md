# 04 Projekte

[Zurück](03-benutzeroberflaeche.md) · [Inhaltsverzeichnis](README.md) · [Weiter](05-spuren-und-clips.md) · [English](../en/04-projects.md)

## Neu, öffnen, speichern

- **Datei → Neuer Song** fragt nach **Single-Host** oder **Cluster**. Single-Host arbeitet auf dem aktuellen Rechner. Mit Cluster koordiniert der Master den Projektwechsel mit den beteiligten Workern.
- **Datei → Öffnen** liest eine `.opendaw`-Datei. Ein Cluster-Projekt öffnest du vom Master aus. Folge dem zentralen Öffnen-Dialog und prüfe den Status der beteiligten Hosts.
- **Speichern** aktualisiert das aktuelle Ziel oder fragt beim ersten Speichern nach einem Pfad. **Speichern unter** legt eine getrennte Projektdatei an. Warte bei Dateioperationen auf den Abschluss, bevor du den Rechner oder Host wechselst.
- **Datei → Song-Informationen** dient der Bearbeitung von Titel, weiteren Song-Metadaten und Cover für unterstützte Exporte.

## Medien und Projektkopien

Eine Projektdatei speichert unter anderem Spuren, Clips, Tempo, Mischpult, Instrumentenzuweisungen und Automation. Audioquellen, Samples und SoundFonts können als externe Dateien referenziert sein. VST3-Status setzt das passende installierte Plugin voraus. Sammle beim Umzug die benutzten Medien mit der Projektdatei und öffne am Ziel zuerst eine Kopie. Lade oder verknüpfe fehlende SoundFonts über den Instrumentenbrowser. Beim Cluster bleiben manche Ressourcen auf dem zuständigen Worker. Prüfe sie dort.

> **Wichtig:** OpenDAW 1.0.0 schreibt abhängig vom Projektinhalt bis zu Format 33 und liest Formate 1 bis 33. Bearbeite ältere Projekte auf einer Kopie, wenn sie noch mit älteren Builds genutzt werden sollen.

## Projekte sicher wechseln

Speichere bewusst, wenn OpenDAW vor einem Projektwechsel auf ungespeicherte Änderungen hinweist. Beim Cluster beachte Zustände wie ausstehend, Konflikt und synchronisiert. Die [Cluster-Anleitung](11-cluster.md) erklärt das gemeinsame Speichern, Öffnen und Schließen. Ein Audioexport ist eine eigene Datei. Er enthält den hörbaren Mix oder die hörbare Einzelspur.

[Zurück](03-benutzeroberflaeche.md) · [Inhaltsverzeichnis](README.md) · [Weiter](05-spuren-und-clips.md) · [English](../en/04-projects.md)
