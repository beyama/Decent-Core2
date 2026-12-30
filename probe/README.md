# Core2 · Decaid-Verbindungstest

Dieses eigenständige PlatformIO-Projekt prüft Display, Touch, WLAN und den Weg vom M5Stack Core2 v1.3 über das Decaid-Tablet zur Kaffeemaschine. Das Tablet stellt die REST-API bereit. Der Core2 spricht die Maschine nicht direkt über Bluetooth an.

## Bauen und prüfen

Im Verzeichnis `apps/kitchen` mit PlatformIO und einem C++11-Compiler ausführen. Für die Python-Skripte wird pyserial benötigt, das in der Python-Umgebung von PlatformIO enthalten ist.

```sh
pio run
test/run.sh
python3 -B test/setup_test.py
```

Der erste Build installiert M5Unified und ArduinoJson. Die Tests greifen weder auf das Board noch auf die Maschine zu. Die Board-Konfiguration folgt der [M5Stack-Dokumentation](https://docs.m5stack.com/en/core/Core2_v1.3). Für den USB-Upload ist hier eine reduzierte Baudrate von 230400 eingestellt.

## Am Gerät

1. Decaid auf dem Tablet starten. Tablet und Core2 brauchen ein gemeinsames lokales Netz. Der Core2 nutzt 2,4 GHz.
2. Mit `pio device list` den USB-Port prüfen. Vor dem ersten Flashen die Werksfirmware sichern. `pio run -t upload --upload-port PORT` ersetzt das Programm auf dem Gerät.
3. Ohne laufenden seriellen Monitor `python3 setup_usb.py PORT TABLET_IP` starten. Auf dem Mac kann man `~/.platformio/penv/bin/python` verwenden. Der Port ist z. B. `/dev/cu.usbserial-...`. WLAN-Name und Passwort werden interaktiv abgefragt. Die Firmware behält sie nur im RAM. Nach einem Neustart Schritt 3 wiederholen.
4. Der erste Test läuft nach der Eingabe. Über die Taste unten auf dem Display lässt er sich wiederholen. Vor der Einrichtung zählt dieselbe Taste Berührungen.

Der Bildschirm zeigt das Ergebnis des letzten Tests, keine laufend aktualisierte Messung. Die HTTP-Anfragen laufen in einer eigenen Task. Das Gerät sendet ausschließlich zwei GET-Anfragen pro Test an Port 8080. Kein Heartbeat, keine Steuerbefehle und keine Weiterleitungen. Nur im vertrauenswürdigen Netz verwenden.

| Pfad | Auswertung |
| --- | --- |
| `/api/v1/webui/server/status` | `serving` und Antwortzeit der Weboberfläche |
| `/api/v1/machine/state` | `state.state` und `state.substate`, alternativ einfacher Zustand oder getrennte Maschine |

Bei 115200 Baud liefert `PROBE?` als eigene Zeile die Displaygröße, Touch-Verfügbarkeit, PSRAM und den erkannten Bewegungssensor. `REPORT?` ergänzt die Zahl der Touch-Tests und den letzten Verbindungsstatus. Beide Befehle lesen nur den Core2 aus.

## Nächster Schritt

Für einen UI-Prototyp zuerst festlegen, welche Zustände bei einem Blick aus der Entfernung sichtbar sein sollen. Schlafend, betriebsbereit, Tablet nicht erreichbar und Maschine getrennt sind unterschiedliche Situationen. Vor jeder künftigen Bedienfunktion die gewünschte Aktion und die Rückmeldung der Maschine getrennt testen.

## Schnelle Änderungen am selben Core2

Optional im Projektordner eine eigene Umgebung für esptool einrichten. Die PlatformIO-Installation bleibt davon unabhängig.

```sh
python3 -m venv .pio/fast
.pio/fast/bin/python -m pip install esptool==5.7.0
./upload.sh PORT
```

Der erste Aufruf installiert die gesamte Firmware über PlatformIO. Spätere Aufrufe vergleichen das Anwendungsabbild mit dem letzten erfolgreichen Upload an diesem Port. Bei gleicher Partitionstabelle und gleichem Bootloader überträgt esptool nur geänderte 4-KiB-Sektoren und überprüft das Ergebnis. Der Offset `0x10000` gehört zum hier verwendeten Layout `default_16MB.csv`. Nach einem Gerätewechsel, Änderungen am Layout oder fremder Firmware immer `./upload.sh PORT --full` verwenden. Jeder Neustart benötigt die WLAN-Eingabe erneut.

Falls mehrere PlatformIO-Versionen installiert sind, den Pfad explizit setzen, beispielsweise `PIO=~/.platformio/penv/bin/pio ./upload.sh PORT`.

## Ergebnis des ersten Hardwaretests

Getestet mit dem Core2 v1.3. Die Firmware erkannte 320 × 240 Pixel, Touch und BMI270. Der erste Abruf vom Core2 lieferte HTTP 200 für Weboberfläche und Maschine in 574 und 38 ms. Ein Fingertipp auf den Testknopf löste den zweiten Durchlauf mit 276 und 50 ms aus. Die Maschine blieb in `sleeping / idle`. Das sind Einzelmessungen.

Bei 230400 Baud brauchte der erste Upload mit vorhandenem Build rund 38 s. Der Vergleich einer Änderung der Titelschrift ergab drei geänderte 4-KiB-Sektoren. Ein erneuter Build dieser Änderung dauerte separat rund 6,6 s. Das Skript mit bereits gebauter Änderung einschließlich Prüfung und Neustart brauchte rund 6,8 s. Bei größeren Änderungen können deutlich mehr Sektoren betroffen sein.

Für eine nächste UI-Iteration bietet sich eine gemeinsame Oberfläche mit LVGL für Core2 und SDL am Mac an. Zunächst mit festen Zuständen testen, die Decaid-Antworten getrennt von der Darstellung auswerten. Der aktuelle Stand verwendet M5Unified und M5GFX ohne LVGL. Er implementiert weder Schaltfunktionen noch eine permanente WLAN-Einrichtung.
