# Cluster-Regression

Die LAN-Regression setzt die erfolgreiche lokale Echtzeitabnahme voraus. Sie umfasst Windows QA als Master mit Ubuntu worker als Worker und die Gegenrichtung. Die Ubuntu-VM dient als zusätzlicher Worker. Vorgesehen sind native und gerenderte Spuren, State und Automation, Wiederverbindung nach Worker-Ausfall und lokaler Multicore-DSP auf allen beteiligten Systemen.

Die Codeprüfung zeigt, dass der native Cluster-Live-Worker und die gerenderte Cluster-Spur dieselbe Offline-VST3-Factory wie der Hostexport anfordern. Das Buildziel für den Cluster-DSP-Worker gehört zur Buildprüfung. Ein erfolgreicher Build belegt keine LAN-Wiedergabe.

<!-- k2-result:start -->
**BLOCKED.** Das Techno-Referenzprojekt hat die lokale Kurzzeitabnahme bei echten 480-Frame-Callbacks auf Windows QA verfehlt. Keine LAN-Abnahme in Phase K.2.
<!-- k2-result:end -->
