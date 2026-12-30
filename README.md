# Decent Core2

Touch-Oberfläche für den M5Stack Core2 v1.3 und macOS mit LVGL 9.3.0. Der Core2 und die Mac-Demo verwenden dieselbe Oberfläche und simulierte Maschinendaten. Der Mac kann zusätzlich die echte Maschine über Decaid bedienen.

## Ausprobieren

Auf dem Mac Xcode Command Line Tools und `brew install cmake sdl2` installieren. Im Projektstamm `./dev` aufrufen. Beim ersten Start lädt CMake LVGL. Jeder Start baut und testet die App.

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
- `./dev status` fragt die Demo über USB ab.
- `./dev fast` installiert optional esptool in einer lokalen Python-Umgebung. Nach einem vollständigen Upload kann `./dev flash` geänderte Blöcke übertragen. Nach einem Gerätewechsel am selben Port `./dev flash --full` verwenden.

## Weitere Modi

Mit `./dev offline` frühere Entwürfe vergleichen. Mit `./dev live TABLET_IP` die echte Maschine vom Mac bedienen. **Bedienaktionen werden sofort gesendet.** Die Adresse kann auch in `.pio/tablet` oder DECAID_HOST stehen.

[Mac-Bedienung und Decaid](sim/README.md) · [Entwicklungsablauf](AGENTS.md) · `./dev help`
