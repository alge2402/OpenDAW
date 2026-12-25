# OpenDAW 1.0.1 – Cluster-Solo

## Bedienregeln

Der Solo-Schalter der Cluster-Spur am Master wählt die gesamte Worker-Rückgabe in der Master-Summe aus. Lokale Solo-Spuren am Master können gleichzeitig ausgewählt werden. Im Live-Modus wird die bereits verarbeitete Worker-Rückgabe an dieser Stelle nur durch den Solo-Gate geführt. Volume, Pan und Mute bleiben gekoppelt und werden für den Live-Rückweg im bestehenden Worker-Mix angewendet.

Der Worker-Masterkanal und seine Submixes wählen die Worker-eigenen Signalwege aus. Eine entfernte Einzelspur wird in der autorisierten Ansicht des Besitzers solo geschaltet. Die auf dem Master projizierte Kopie stellt diese Schaltung nicht bereit. Ältere Projekte mit einem gespeicherten Solo-Bit an einer projizierten Kopie werden weiterhin eingelesen. Das Kopie-Bit wird im Master-Audiographen und beim Export nicht als Auswahl gewertet.

Mehrere Solo-Schalter auf demselben Host wirken als Vereinigung. Ein gemuteter Kanal bleibt auch bei aktivem Solo stumm. Persistente lokale Solo-Einstellungen kommen aus dem geladenen Projekt. Ein erneuter Verbindungsaufbau synchronisiert die gebundenen Fader und das Routing, ohne einen Solo-Schalter des anderen Hosts zu übernehmen.

## Prüfnachweis

Die Fallgruppe `cluster_c3_4_a.pan_mute` prüft den Master-Hostschalter, den Worker-Bus, Mute bei gleichzeitigem Solo und die Erhaltung beider Schalter bei erneuter Verbindung. Die physische LAN-Verifikation wird im Abnahmebericht mit den einzeln beobachteten Fällen ausgewiesen.
