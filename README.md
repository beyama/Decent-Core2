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

**Live-Bedienaktionen werden direkt gesendet.** Aufwecken, Schlafmodus, Tara, Profil, Dosis, Stoppgewicht sowie Wasser- und Dampfwerte laufen über Decaid. Bezug, Heißwasser und Dampf an der Maschine starten und stoppen. Die Sensorflächen simulieren nur im Demo-Modus einen Bezug. Die Profilauswahl hält nur Kennungen und Anzeigetexte im Arbeitsspeicher. Ein gewähltes Profil wird für den Workflow einzeln abgerufen und danach verworfen.

Die Profilseite übernimmt automatisch die ersten drei Streamline-Favoriten und zeigt die Originalnamen an. Änderungen am Tablet erscheinen nach der nächsten Abfrage (etwa alle 15 Sekunden). Bei fehlenden Favoriten folgt die Liste der Reihenfolge von Decaid.

Wenn der Workflow länger als sechs Sekunden ausbleibt, zeigt die Übersicht das zuletzt bestätigte Rezept mit dem Hinweis **Letzte Werte / aktualisiere ...**. Die Bearbeitung ist dann bis zur nächsten gültigen Antwort gesperrt.

## Demo ausprobieren

Auf **Aufwecken** tippen. Während der drei Sekunden Aufheizzeit lassen sich Profil, Bohnen und Stoppziel bearbeiten. Ein Doppeltipp auf **Bohnen** simuliert Tara, 16 g Bohnen und nach fünf Sekunden das Abheben. Ein einfacher Tipp öffnet die Waage mit manueller Eingabe.

| Mac | Core2 unter dem Display | Auf der Übersicht nach dem Aufheizen | In der Waage |
| --- | --- | --- | --- |
| A | links | Heißwasser | 16 g |
| B | Mitte | Espresso mit Kurve | 18 g |
| C | rechts | Dampf | Behälter abheben |

In der Wasser- oder Dampfansicht startet jede der drei Tasten die gewählte Funktion. Während des Betriebs beendet jede Taste die Simulation.

## Auf den Core2 spielen

PlatformIO Core installieren. Das CLI bevorzugt `~/.platformio/penv/bin/pio` und akzeptiert einen eigenen Pfad über `PIO`. Für `./dev status` wird pyserial in der Python-Umgebung von PlatformIO benötigt.

- `./dev build` baut die Firmware.
- `./dev flash` ersetzt das Programm auf dem angeschlossenen Core2. Bei mehreren USB-Geräten den Port angeben, etwa `./dev flash /dev/cu.usbserial-XYZ`.
- `./dev status` fragt Betriebsart und Touch-Status über USB ab.
- `./dev fast` installiert optional esptool in einer lokalen Python-Umgebung. Nach einem vollständigen Upload kann `./dev flash` geänderte Blöcke übertragen. Nach einem Gerätewechsel am selben Port `./dev flash --full` verwenden.

## Weitere Modi

Mit `./dev offline` frühere Entwürfe vergleichen. Mit `./dev live TABLET_IP` die echte Maschine vom Mac bedienen. **Bedienaktionen werden sofort gesendet.** Die Adresse kann auch in `.pio/tablet` oder DECAID_HOST stehen.

[Mac-Bedienung und Decaid](sim/README.md) · [Entwicklungsablauf](AGENTS.md) · `./dev help`

## Lizenz

Der Projektcode steht unter der [MIT-Lizenz](LICENSE). Für die eingebundenen Bibliotheken gelten deren jeweilige Lizenzen.
