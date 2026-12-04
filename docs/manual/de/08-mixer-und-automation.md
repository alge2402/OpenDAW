# 08 Mixer und Automation

[Zurück](07-instrumente-und-plugins.md) · [Inhaltsverzeichnis](README.md) · [Weiter](09-audioaufnahme.md) · [English](../en/08-mixer-and-automation.md)

## Mischen und routen

![Mixer mit Submix und Master](../assets/mixer.png)

| Regler | Wirkung |
| --- | --- |
| Lautstärke | Ändert den Kanalpegel. Ein Doppelklick auf den Mixer-Fader setzt ihn auf 0 dB. Den Zahlenwert kannst du im Mixer eingeben. |
| Panorama | Links bis rechts, Mittelstellung 0. Ein Doppelklick zentriert den Regler. |
| Mute und Solo | **M** schaltet den Kanal stumm. **S** hebt ihn für die Solo-Wiedergabe hervor. Achte beim Abhören und Export auf aktive Solo- und Mute-Zustände. |
| Submix | Zugewiesene Kanäle summieren sich im Gruppenkanal. Dessen Fader und Inserts wirken auf die Gruppe. Der Master verarbeitet die Summe. |
| Pegel | Peak zeigt Spitzen, RMS beschreibt einen mittleren Pegel. Die Anzeige im Mixer liegt hinter dem Fader. |

## Automation zeichnen und schreiben

1. Wähle einen Kanal und **Ansicht → Spurautomation bearbeiten**. Wähle **Volume**, Panorama, **Mute** oder eine angebotene Plugin-Automationsspur.
2. Doppelklicke in die gewünschte Spur, um einen Punkt anzulegen. Ziehe ihn auf Zeit und Wert. Wähle ein Segment für die angebotene Kurvenform. Mute ist ein diskreter Schaltwert.
3. Aktiviere die Kurve und setze den Kanal auf **Read**. Die Kurve steuert den Parameter beim Abspielen. **Off** verwendet die Basiswerte. Sichtbarkeit und Kurvenaktivierung sind getrennte Einstellungen.
4. Wähle **Write** und starte den Transport. Bewege einen unterstützten Regler bewusst. Beende die Bewegung und kontrolliere die geschriebenen Punkte. Schalte auf **Read**, wenn du die Kurve abspielen willst. Solo ist kein schreibbarer Automationsparameter.

![Automationskurve aus dem RC6-Test](../assets/automation.png)

## Cluster-Fader

Auf dem Master bearbeitet der Fader der Cluster-Spur den Signalweg des gekoppelten Rückkanals. Der Worker mischt seine eigenen Spuren in den zugeordneten Bus. Die Regler der einzelnen Worker-Spuren erreichst du im autorisierten Host-Kontext. Prüfe vor dem Editieren, ob du den Master-Rückkanal oder den Worker-Mixer siehst. Der [Cluster-Ablauf](11-cluster.md) erklärt Live- und Render-Betrieb.

[Zurück](07-instrumente-und-plugins.md) · [Inhaltsverzeichnis](README.md) · [Weiter](09-audioaufnahme.md) · [English](../en/08-mixer-and-automation.md)
