# Decent Core2

Touch-Oberfläche für den M5Stack Core2 v1.3 und macOS mit LVGL 9.3.0. Core2 und Mac verwenden dieselben Ansichten. Beide können die Maschine über Decaid bedienen oder die Abläufe ohne Maschine simulieren.

## Schnellstart auf dem Mac

Die Demo läuft ohne Tablet, Espressomaschine oder USB-Verbindung. Nach der Installation der Xcode Command Line Tools und von Homebrew genügen im Projektverzeichnis diese Befehle.

```sh
brew install cmake sdl2
./dev demo
```

Der erste Start lädt LVGL und baut den Simulator. Jeder Start führt die Tests aus. Mit Esc schließt du das Fenster. Nach Codeänderungen die Demo neu starten.

- [Bedienung der Demo](#demo-ausprobieren)
- [Firmware installieren](#auf-den-core2-spielen)
- [Entwicklungsablauf](AGENTS.md)

## WLAN und Decaid am Core2

Beim ersten Start sucht der Core2 nach WLANs. Die Pfeile blättern durch die Liste. Oben in der Mitte steht die Tablet-Adresse. Antippen, um eine private IPv4-Adresse einzugeben. Port 8080 ist fest eingestellt. Beim Build dient die IP aus der lokalen Datei `.pio/tablet` als Vorgabe, sofern vorhanden.

Das gewünschte 2,4-GHz-Netz antippen. Das Passwort auf dem Display eingeben und **OK** antippen. **ABC** wechselt die Großschreibung, **123** öffnet Zahlen und Sonderzeichen, **#+=** zeigt weitere Zeichen. Unterstützt werden 8 bis 63 druckbare ASCII-Zeichen sowie offene Netze. Das letzte Zeichen bleibt eine Sekunde sichtbar. Ein Tipp auf das Passwortfeld oder das Auge zeigt die Eingabe im Klartext. Ein weiterer Tipp oder 15 Sekunden ohne Eingabe blenden sie wieder aus. Lange Eingaben lassen sich horizontal verschieben. Erst nach erfolgreicher Anmeldung ersetzt der Core2 die gespeicherte Verbindung und startet neu. Netzwerkname, Passwort und geänderte Tablet-IP liegen im lokalen NVS des ESP32 ohne zusätzliche Verschlüsselung. Die Verbindung zu Decaid verwendet HTTP und WebSocket im lokalen Netz.

Bei Verbindungsverlust versucht der Core2 es automatisch erneut. **Die mittlere Sensorfläche unter dem Display für 1,2 Sekunden halten**, um zur Einrichtung zurückzukehren. Dort lassen sich Netz und Tablet-IP ändern. **Live starten** verwendet das gespeicherte WLAN. **Demo** startet die Simulation bis zum nächsten Neustart. Der Wechsel zwischen den Betriebsarten startet nur den Core2 neu.

**Live-Bedienaktionen werden direkt gesendet.** Aufwecken, Schlafmodus, Tara, Profil, Dosis, Stoppgewicht sowie Wasser-, Dampf- und Spülvorgaben laufen über Decaid. Bezug, Heißwasser, Spülen und Dampf an der Maschine starten und stoppen. Die Sensorflächen simulieren nur im Demo-Modus einen Bezug. Die Profilauswahl hält nur Kennungen und Anzeigetexte im Arbeitsspeicher. Ein gewähltes Profil wird für den Workflow einzeln abgerufen und danach verworfen.

Ohne lokale Auswahl übernimmt die Profilseite automatisch die ersten drei Streamline-Favoriten und zeigt die Originalnamen an. Änderungen am Tablet erscheinen nach der nächsten Abfrage (etwa alle 15 Sekunden). Bei fehlenden Favoriten folgt die Liste der Reihenfolge von Decaid.

Wenn der Workflow länger als sechs Sekunden ausbleibt, zeigt die Übersicht das zuletzt bestätigte Rezept mit dem Hinweis **Letzte Werte / aktualisiere ...**. Die Bearbeitung ist dann bis zur nächsten gültigen Antwort gesperrt.

## Demo ausprobieren

Auf **Aufwecken** tippen. Während der drei Sekunden Aufheizzeit lassen sich Profil, Bohnen und Stoppziel bearbeiten. Ein einfacher Tipp auf **Bohnen** öffnet nach einer kurzen Wartezeit die Waage mit manueller Eingabe. Zwei schnelle Tipps werden direkt auf der Bohnenkarte erkannt. Ein Doppeltipp auf **Bohnen** oder auf die Gewichtsanzeige der offenen Waage startet das automatische Wiegen mit Tara. Der zweite Kontakt muss auf dem Core2 und in der Mac-Demo binnen 450 ms nach dem ersten Loslassen beginnen. Nach Tara wartet die Automatik auf den Nullpunkt. Vor der ersten stabilen Dosis setzen Messpausen die Stabilitätsprüfung zurück. Das Gesamtzeitlimit beträgt 90 Sekunden. Die Demo simuliert 16 g Bohnen und nach fünf Sekunden das Abheben. Um es selbst zu testen, auf den Nullpunkt warten, **B** für 18 g drücken und bei „Stabil“ mit **C** den Becher abheben. Erst dann wird die Dosis übernommen.

| Mac | Core2 unter dem Display | Auf der Übersicht nach dem Aufheizen | In der Waage |
| --- | --- | --- | --- |
| A | links | Heißwasser | 16 g |
| B | Mitte | Espresso mit Kurve | 18 g |
| C | rechts | Dampf | Behälter abheben |

In der Wasser-, Spül- oder Dampfansicht startet jede der drei Tasten die gewählte Funktion. Während des Betriebs beendet jede Taste die Simulation.

### Bedienung auf dem Core2 und in der Mac-Demo

Auf der Übersicht oder bei schlafender Maschine ganz oben an der Statusleiste nach unten ziehen. Die Maschine bleibt dabei im Schlafmodus. Der Punkt neben **Waage** ist grün bei aktuellen Messdaten, gelb bei verbundener Waage ohne frisches Gewicht und rot ohne bestätigte Verbindung. Bei ausbleibenden Messwerten prüft der Core2 zusätzlich `GET /api/v1/scale/info` und erneuert bei Bedarf den Waagenstream. Diese Statusprüfung löst kein Tara aus. Über die halbe Höhe gezogen öffnet sich das **Kontrollzentrum** beim Loslassen. Nach oben schieben oder den Pfeil antippen, um es zu schließen. Die Kachel **Helligkeit** zeigt den aktuellen Wert und öffnet eine eigene Seite. Mit den Pfeilen lässt sich die Helligkeit zwischen 10 und 100 % in Zehnerschritten einstellen. Der Core2 startet beim ersten Mal mit 60 %. Er speichert Helligkeit, Zeiten und lokale Profilfavoriten in NVS. Demo und Live haben getrennte Favoritenlisten.

- **Wasser** bleibt auf der Übersicht. Bei aktiver Maschine stehen **Dampf** und **Spuelen** im Kontrollzentrum. Die Spüldauer lässt sich in Sekundenschritten von 1 bis 60 Sekunden einstellen. Änderungen werden nach 250 ms Ruhe an Decaid gesendet. Die App ändert nur [`rinseData.duration`](https://github.com/decentespresso/decaid/blob/main/lib/src/models/data/workflow.dart). Die Einstellung startet keine Spülung. Fehlt der Wert in Decaid, bleibt die Eingabe gesperrt.
- **Kontrollzentrum → Erweitert → Energie** legt die Zeiten seit der letzten Bedienung fest. Die Vorgaben sind 30 Sekunden bis zum Dimmen, 2 Minuten bis zum schwarzen Display und 45 Minuten bis zum Abschalten des M5. Die Pfeile halten diese Reihenfolge ein. Die Uhr läuft auf der inaktiven Übersicht, nach dem Bezug und bei schlafender Maschine. Bei schwarzem Display weckt der erste Tipp nur das Display. Schläft die Maschine, öffnet ein Wisch vom oberen Rand in einem Zug das Kontrollzentrum. Der Core2 schaltet bei USB-Versorgung nur die Hintergrundbeleuchtung aus. Im Akkubetrieb schaltet er sich nach Ablauf der dritten Frist komplett ab. Die seitliche Taste startet ihn wieder. In der Mac-Demo simuliert **P** diese Taste. Das Fenster bleibt offen und zeigt den Zustand im Titel. Die Simulation behält den Sitzungszustand und sendet keine Maschinenbefehle.
- **Stopp** zeigt die Ratio mittig und das Zielgewicht klein darunter. Bei festem Grammziel wird die Ratio aus Ziel und Dosis berechnet und auf eine Nachkommastelle gerundet. Die Mac-Demo speichert Helligkeit und Zeiten in `.pio/kitchen-mac/demo-settings.txt`.
- **Profilfavoriten** öffnet die verfügbaren Profile, in der Demo sechs Beispiele. Mit den Pfeilen blättern und Profile durch Antippen markieren. Die Profilauswahl zeigt dann zuerst nur die markierten Einträge in der Reihenfolge der Auswahl. Oben auf **Favoriten** oder **Alle** tippen, um zu wechseln. Ohne Markierung erscheinen alle Profile. Auf dem Mac liegen die IDs in `.pio/kitchen-mac/demo-favorites.txt`.
- **Bohnen → Manuell** bietet 8, 16, 18 und 24 g. Ein Tipp auf ± ändert die Dosis um 0,1 g, Halten wiederholt Schritte von 0,5 g. Die Zahl öffnet den Ziffernblock.
- **Stopp** öffnet immer zuerst die Ratio-Auswahl. Über **Gramm** lässt sich weiterhin ein festes Ziel einstellen. Die Ratio-Auswahl bietet die Faktoren 1,5 / 2 / 2,5 / 3 / 8 / 14. Bei 16 g ergeben sich 24 / 32 / 40 / 48 / 128 / 224 g. ± bleibt zur Feinjustierung verfügbar. Erst die untere Taste bestätigt das Ziel.
- Nach dem ersten Espresso auf **Zur Auswahl** tippen. Vom kleinen Griff unten in der Mitte nach oben wischen, um die letzte Kurve der Sitzung wieder zu öffnen.

[Entwurf für Speicherung und Akkubetrieb](sim/konzept.md)

## Auf den Core2 spielen

PlatformIO Core installieren. Das CLI bevorzugt `~/.platformio/penv/bin/pio` und akzeptiert einen eigenen Pfad über `PIO`. Für `./dev status` wird pyserial in der Python-Umgebung von PlatformIO benötigt.

- `./dev build` baut die Firmware.
- `./dev flash` ersetzt das Programm auf dem angeschlossenen Core2. Bei mehreren USB-Geräten den Port angeben, etwa `./dev flash /dev/cu.usbserial-XYZ`.
- `./dev status` fragt Betriebsart und Touch-Status über USB ab. Die Zeile `SCALE` unterscheidet den Verbindungsstatus und die Aktualität der Messwerte. Die Zeile `LINK` nennt das Alter der letzten Maschinendaten in ms, erfolgreiche und fehlgeschlagene Ersatzabfragen seit dem Start, WLAN-Signalstärke und Spüldauer. Bei fehlendem Maschinenstream prüft der Core2 den Status getrennt von Workflow und Bezugsprotokoll. Die erste Verbindung erhält bis zu zwölf Sekunden Zeit. Im laufenden Betrieb gilt weiter die Fünf-Sekunden-Grenze für die Anzeige und eine Drei-Sekunden-Grenze für Befehle.
- `./dev fast` installiert optional esptool in einer lokalen Python-Umgebung. Nach einem vollständigen Upload kann `./dev flash` geänderte Blöcke übertragen. Nach einem Gerätewechsel am selben Port `./dev flash --full` verwenden.

## Weitere Modi

Mit `./dev offline` frühere Entwürfe vergleichen. Mit `./dev live TABLET_IP` die echte Maschine vom Mac bedienen. **Bedienaktionen werden sofort gesendet.** Die Adresse kann auch in `.pio/tablet` oder DECAID_HOST stehen.

[Mac-Bedienung und Decaid](sim/README.md) · [Entwicklungsablauf](AGENTS.md) · `./dev help`

## Lizenz

Der Projektcode steht unter der [MIT-Lizenz](LICENSE). Für die eingebundenen Bibliotheken gelten deren jeweilige Lizenzen.
