# Decent auf dem Mac

Im Verzeichnis `apps/kitchen` mit `./sim/run.sh` starten. Benötigt CMake ab 3.24, SDL2 und einen C++17-Compiler (auf dem Mac z. B. Xcode Command Line Tools und `brew install cmake sdl2`). Beim ersten Build lädt CMake LVGL 9.3.0 von GitHub und prüft die SHA-256-Summe. Alle Build-Dateien liegen unter `.pio/kitchen-mac`.

## Freie Auswahl (Standard)

Nach dem Aufwecken ist die Übersicht schon während des Aufheizens bedienbar. Mit **U** springst du direkt zur betriebsbereiten Übersicht. Beim ersten Start sind Classic, 16 g und 1 zu 2 vorbelegt. Nach jedem beendeten Bezug speichert der Simulator Profil, Dosis und Verhältnis oder festes Ziel in `.pio/kitchen-mac/last-recipe.txt`. Bei einem vorzeitigen Stopp zählt das eingestellte Ziel. Änderungen ohne Bezug überschreiben die gespeicherten Werte nicht.

- **Dosis** oben links antippen. Die Beschriftung zeigt die Herkunft der Menge. Die Waage öffnet sich immer zuerst. Mit Tara auf null setzen und im Simulator 16 g auflegen oder per Pfeiltaste eine Messung einspielen. ± ändert die Messung um 0,1 g. Erst **Gewicht nutzen** übernimmt den Wert.
- **Manuell** wählen, wenn die Bohnen bereits gewogen sind. Die Schnellwerte sind 14, 16, 18 und 20 g. Mit ± feinjustieren oder auf die Zahl mit Stift tippen und über den Ziffernblock 0,1 bis 99,9 g eingeben. **OK** kehrt zur manuellen Ansicht zurück. **Gewicht nutzen** bestätigt. Der Pfeil oben links verwirft Änderungen.
- **Profil** und **Stopp** lassen sich direkt ändern. Das Verhältnis berechnet die Ausgabe bei neuer Dosis automatisch neu. Ein festes Grammziel bleibt unverändert.
- **Leertaste** simuliert die Taste an der Maschine. **Neuer Bezug** übernimmt die letzten Einstellungen. Über das Power-Symbol geht es zurück in den Ruhezustand.

## Live mit Decaid

Für den Offlinebetrieb wie bisher `./sim/run.sh` verwenden. Für die echte Maschine auf dem Mac `./sim/run.sh --live TABLET_IP` starten. Ein abweichender Port kann als `TABLET_IP:PORT` angegeben werden. Der Mac benötigt Zugriff auf das lokale Netzwerk. Der Simulator verwendet die lokale HTTP-API ohne Anmeldung oder Verschlüsselung, daher nur im vertrauten Netz verwenden.

Das Fenster **Decent | Echte Maschine** liest den aktuellen Workflow direkt vom Tablet. Die lokale Beispieldatei bleibt unberührt. Beim Öffnen wird nur gelesen. Es gibt kein automatisches Tarieren und keinen Heartbeat. Die Simulationstasten sind gesperrt. Esc beendet das Fenster, 0 stellt die Originalgröße her.

1. Im Live-Modus werden Befehle mit einem Tipp ohne Rückfrage gesendet. Bei schlafender Maschine zeigt der Bildschirm nur **Aufwecken**. Die Vorbereitung erscheint, sobald Decaid einen aktiven Zustand meldet. Ohne Maschinendaten erscheint nach fünf Sekunden eine Fehlermeldung. Die Verbindung wird automatisch erneut versucht. Der Status stammt aus Decaid. `idle` ist der gemeldete Maschinenzustand, keine eigene Temperaturfreigabe.
2. Ein einfacher Tipp auf **Bohnen** öffnet die Live-Waage mit Tara und manueller Alternative. Messungen älter als zwei Sekunden gelten als fehlend. **Tara** tariert die verbundene Waage bei aktuellen Messdaten direkt. Negative Werte können angezeigt und nur positive Werte bis 99,9 g als Dosis verwendet werden.
3. Der Profilname öffnet die beim Start geladene Decaid-Liste. Mit den Pfeilen seitenweise blättern. **Stopp** öffnet den Editor für Verhältnis oder Gramm. Decaid erhält das berechnete Gewicht. Aus einem geladenen Zielgewicht lässt sich der ursprüngliche Eingabemodus nicht ablesen. Es wird deshalb als festes Ziel dargestellt.
4. Die Profilwahl, **Gewicht nutzen** und die Bestätigung des Stoppgewichts übertragen die Änderung direkt an Decaid. Das gilt im Leerlauf und während des Aufheizens. In anderen Zuständen sind die Rezeptfelder gesperrt. Bei einem Verhältnis sendet die Dosisänderung auch das berechnete Ziel. Ein festes Ziel bleibt unverändert. Zwischenwerte beim Einstellen und der Zurück-Pfeil senden nichts. Der Simulator überträgt schnelle Änderungen der Reihe nach. Bei Konflikten oder Fehlern die Werte vom Tablet neu laden. Bei unklarer Rückmeldung den aktuellen Workflow auf dem Tablet kontrollieren. Die Anzeige allein garantiert keinen automatischen Stopp, insbesondere bei fehlender Waage.
5. Bezug an der Maschine starten und bei Bedarf dort stoppen. Der Simulator sendet weder Start noch Stopp. Bei `espresso` öffnet sich die Kurve. Grün zeigt Druck, Blau Maschinenfluss, Gelb Waagengewicht und Rot Gruppentemperatur. Die Skalen reichen von null bis 12 bar, 12 ml/s, mindestens 40 g bzw. 110 % des Ziels und 110 °C. Die Zeit läuft ab Erkennung auf dem Mac. Die Darstellung nimmt etwa fünf Stichproben je Sekunde und zeigt zuletzt bis zu 301 Punkte. Beim Verlassen von `espresso` bleibt die Kurve bis **Zur Auswahl** sichtbar.
6. Ein Tipp auf das Power-Symbol im Leerlauf versetzt die Maschine direkt in den Ruhezustand. Beim Beenden des Fensters wird kein Befehl gesendet.

### Wasser, Dampf und Spülen

Die Tasten **Wasser** und **Dampf** öffnen Einstellungen. Die Ausgabe startet und stoppt an der Maschine. Bei `hotWater`, `steam`, `flush` und `steamRinse` wechselt das Display auch ohne vorherige Auswahl automatisch zur passenden Ansicht. Die Zeit läuft ab Erkennung auf dem Mac und umfasst Pausen. Nach dem Vorgang erscheint wieder die Übersicht.

- **Wasser** stellt die Zieltemperatur (50–95 °C) und die Menge (1–250 ml) ein. Im Bezug sind die aktuelle Waagenmessung in Gramm, sofern verfügbar, und der zu Beginn gelesene Volumenwert getrennt sichtbar. Die Temperatur ist ein Sollwert. Die DE1 meldet keine verlässliche Auslauftemperatur. Decaids [Heißwassersteuerung](https://github.com/decentespresso/decaid/blob/main/lib/src/controllers/hot_water_sequencer.dart) übernimmt beim Aktivieren des Waagenstopps das damalige Ziel. Für einen geänderten Mengenstopp den nächsten Bezug zugrunde legen.
- **Dampf** stellt Durchfluss (0,4–2,5 ml/s) und Zeitlimit (1–255 s) ein. Bei laufendem Dampf wird die gemeldete Dampftemperatur angezeigt. Das Zeitlimit ist eine Vorgabe, die Uhr zeigt die verstrichene Zeit.
- **Spülen** zeigt die verstrichene Zeit und den aktuellen Maschinenfluss. Eine Dampfspülung wird gesondert bezeichnet.

Schnelle Änderungen am selben Wert werden für 250 ms gesammelt. Gelbe Zahlen sind noch ausstehend. Die Anwendung schreibt ausschließlich geänderte Felder über den Workflow und prüft sie durch erneutes Lesen. Die Bestätigung gilt für den Tablet-Workflow. Sie belegt keine sofortige Wirkung an der Maschine im laufenden Bezug. Die Anzeige selbst sendet keine Start- oder Stoppbefehle für diese Vorgänge.

### Automatisch wiegen

Ein grüner Punkt neben **Waage** zeigt aktuelle Messwerte an. Ohne frische Messwerte wird der Punkt grau. WLAN und Akku gehören im Simulator zum Mac. Das WLAN-Symbol ist bei erkanntem Funknetz weiß und sonst grau. Der Akkustand erscheint nur im Batteriebetrieb. Für den Core2 sind später WLAN-Verbindungsstatus, `M5.Power.getBatteryLevel()` und die VBUS-Messung am Gerät zu prüfen.

1. Leeren Bohnenbecher auf die verbundene Waage stellen. Zweimal innerhalb von 350 ms auf **Bohnen** tippen. Das löst Tara aus. Auf den gemessenen Nullpunkt warten.
2. Bohnen einfüllen. Die Anzeige meldet ein stabiles Gewicht ab 1 g nach mindestens 700 ms mit maximal 0,2 g Schwankung. Wenn man nachfüllt, muss sich der Wert erneut stabilisieren.
3. Bei **Stabil** den Becher abheben. Der letzte stabile Wert bleibt beim Greifen für 650 ms erhalten, auch wenn der Druck kurz ansteigt. Der erste entlastete Messwert muss in diesem Fenster eintreffen. Die anschließende Nullpunktprüfung darf darüber hinaus dauern. Sobald die Waage für mindestens 300 ms und drei Messungen auf den Nullpunkt (bis +0,3 g) oder darunter zurückkehrt, wird die letzte stabile Dosis übernommen. Auch ein kurzer negativer Ausschlag mit anschließender Rückkehr auf null zählt. Die Anzeige hält währenddessen die Dosis fest. Bei einer Ratio wird das neue Zielgewicht mitgesendet.
4. Abbrechen beendet die Messung. Ein fehlender Nullpunkt, längere Datenlücken, ein Zustandswechsel zum Bezug oder fehlende Stabilität beim Abheben verhindern die Übernahme. Die Automatik endet nach spätestens 90 Sekunden. Die Grenzwerte sind Versuchsparameter.

### Profil und Rückmeldung

Die erste Profilseite priorisiert TurboTurbo, Gentle and sweet (Mild und süßlich) und Adaptive v2. Bei gleichem Namen steht die individuelle Variante vor dem Standard. Das angezeigte Profilgewicht dient zur Unterscheidung. Es ist keine Zusage über das aktive Ziel. Für den Gewichtsstopp gilt das im Workflow gelesene `context.targetYield`. Die Pumpe kann in einzelnen Schritten druck- oder flussgesteuert arbeiten.

Nach einer Änderung liest der Simulator den Workflow erneut per GET. Erst nach Abgleich der Profilkennung, Dosis und Zielmenge erscheint **Vom Tablet gelesen**. Diese Meldung bestätigt Decaids Workflow, keine physische Rückmeldung der Maschine. Bei einem Konflikt das Tablet prüfen und neu laden.

Beim erkannten Bezug vergleicht der Simulator den aktiven Workflow mit dem anschließend neu erschienenen Eintrag von `GET /api/v1/shots?limit=1&order=desc`. **Protokoll stimmt** bedeutet, dass Profilkennung, Dosis und Ziel übereinstimmen. Der Stoppgrund wird separat angezeigt, sofern vorhanden. Die Kennung kann sich auch bei geänderten Profilparametern unterscheiden. Ein fehlender Eintrag oder eine fehlende Kennung erlaubt keinen Vergleich. Der Vergleich prüft weder die tatsächliche Ausgabemenge noch selbstständig die Maschinenfirmware.

### Prüfung

Nach dem Build startet `python3 sim/live_test.py .pio/kitchen-mac/kitchen` in `apps/kitchen` einen lokalen Testserver mit künstlichen Messwerten. Alle PUT-Tests sind auf Loopback beschränkt. Der Test schreibt mehrere `fixture-*.bmp` in das aktuelle Verzeichnis. `kitchen --probe TABLET_IP` liest sechs Sekunden ohne Bedienung und speichert `live.bmp` im aktuellen Verzeichnis. Beide Varianten am besten aus einem temporären Verzeichnis mit absoluten Pfaden aufrufen.

## Morgenablauf zum Vergleich

**Aufwecken** führt nach 1,2 Sekunden zum Wiegen. Die Heizung läuft sechs Sekunden im Hintergrund. Mit **F** startest du direkt beim Wiegen mit kalter Maschine. Die Vergleichstasten F und U setzen die Vorbereitung zurück.

1. Oben links lässt sich das Profil beim Wiegen, bei der Ausgabemenge und in der Zusammenfassung wechseln. Die Auswahl bringt dich zur gleichen Seite zurück und erhält deine Eingaben. Das erste Beispielprofil ist Classic.
2. **Tara** setzt die simulierte Waage auf null. **16 g** legt eine Beispieldosis auf, ± verändert sie um 0,1 g. Die Pfeiltasten am Mac simulieren externe Messwerte. **Weiter** übernimmt ein positives Gewicht.
3. Wähle eine Ratio oder tippe auf das Feld mit dem Wechselzeichen, um ein festes Grammziel einzustellen. **Ausgabemenge festlegen** übernimmt das Ziel. Der Pfeil oben rechts führt zurück.
4. Über die Karten in der Zusammenfassung lassen sich Dosis und Ausgabe ändern. Erst wenn die Heizung bereit ist, simuliert die Leertaste den Start an der Maschine. Während des Bezugs bleibt das Profil gesperrt.
5. Über **Neuer Bezug** oder nach dem Ruhezustand bleiben Profil und Zielmodus während der Sitzung erhalten. Die Dosis wird erneut gewogen.

## Assistent zum Vergleich

**G** startet die leere Vorbereitung. Wiegen und Profilwahl sind in beliebiger Reihenfolge möglich. Nach der ersten Auswahl öffnet sich die nächste fehlende Eingabe automatisch. Bei einer geänderten Dosis muss ein Verhältnis erneut bestätigt werden. Ein weiteres G startet wieder die freie Auswahl.

| Taste | Simulation |
| --- | --- |
| 1 / 2 / 3 | Zurücksetzen auf Ruhezustand, Aufheizen oder Vorbereitung |
| 4 / 5 | Tablet unerreichbar oder Maschine getrennt. Erneut testen führt in den Ruhezustand |
| F / U | Morgenablauf mit Aufheizen oder freie Auswahl starten |
| G | Assistent öffnen oder zwischen den bisherigen Varianten wechseln |
| Pfeil hoch / runter | 18 g oder 16 g auf die Waage legen |
| Leertaste | Maschinentaste für Start und vorzeitigen Stopp |
| 0 / Esc | Fenster auf 320 × 240 setzen oder beenden |

## API

Die [Decaid-API](https://github.com/decentespresso/decaid/blob/main/doc/Api.md) dokumentiert die Profilliste unter `GET /api/v1/profiles` und das Zielgewicht unter `context.targetYield` im Workflow (`/api/v1/workflow`). Die Streams `/ws/v1/scale/snapshot` und `/ws/v1/machine/snapshot` liefern Live-Daten. Die Herkunft der drei Schnellzugriffe und die Version auf dem Tablet bleiben zu prüfen.

## Grenzen und Tests

Die Offline-Simulation läuft vollständig lokal. Sie kennt weder WLAN-Daten noch eine Tablet-Adresse. Die Firmware bleibt separat. Nur der Ruhezustand wurde bereits als `sleeping / idle` am Gerät beobachtet. Zeiten, Fortschritt, Temperaturbereitschaft und Erfolg der Befehle sind Annahmen für den Bedienversuch. Für den Livebetrieb müssen die tatsächlichen Rückmeldungen von Decaid die Zustandswechsel auslösen. Ein Zeitablauf allein darf keine Bereitschaft melden.

`ui.cpp` enthält die LVGL-Ansichten und den simulierten Ablauf. `main.cpp` stellt SDL-Fenster, Zeittakt, Maus und Szenarien bereit. Der Start führt zuerst einen Test mit simulierten Zeigerereignissen durch. Separat nach dem Build aus `apps/kitchen` ausführen mit `.pio/kitchen-mac/kitchen --test`. Mit `--capture` werden zusätzlich BMP-Dateien im aktuellen Verzeichnis geschrieben.
