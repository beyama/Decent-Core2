# Iterationen am Decent Core2

Arbeite im Projektstamm auf `main`. Der lokale Branch `prototype` bewahrt den Ausgangsstand mit Mac-Prototyp und Verbindungstest. Das Projekt ist eigenständig. `probe/` ist der frühere Verbindungstest und für die UI-Entwicklung entbehrlich.

## Schneller Ablauf

1. Starte `./dev demo` im Vordergrund mit kurzer Wartezeit im Tool. Das Skript baut inkrementell, führt die Tests aus und lässt das SDL-Fenster zum Ausprobieren offen. Die Demo funktioniert ohne Tablet und USB. Esc schließt das Fenster. Nach Änderungen neu starten. Ein laufendes Fenster zeigt weiterhin den alten Build.
2. Bearbeite die gemeinsame Oberfläche in `src/ui/ui.cpp`, `live.inc` und `modes.inc`. Beide Plattformen nutzen 320 × 240, dieselben LVGL-Objekte, Ereignisse und Trefferflächen. Den neuen Ablauf über `ui::startLive()` testen. `./dev offline` zeigt die älteren Varianten zum Vergleich.
3. Ergänze passende Interaktionstests in `sim/main.cpp`. `./dev test` baut und prüft ohne offenes Fenster. `./dev check` prüft zusätzlich den Mac-Client gegen einen lokalen Testserver, baut die Firmware und testet das Core2-Protokoll. Die Testbilder liegen unter `.pio/kitchen-mac/fixture-*.bmp`.
4. Für den Gerätetest spielt `./dev flash` die Firmware über USB auf. Bei mehreren Geräten den Core2-Port explizit angeben. `./dev status` prüft die serielle Antwort und die Touch-Erkennung. USB kann einen Neustart auslösen. Farben, Schrift, Bedienbarkeit und Berührungen am echten Display prüfen.
5. Für einen ausdrücklich gewünschten Live-Test öffnet `./dev live` das Mac-Fenster zur echten Maschine. Die Adresse kommt aus dem Argument, dann DECAID_HOST oder lokal aus `.pio/tablet`. Ein Tipp sendet direkt Befehle. Automatisierte Tests bleiben auf Loopback. Den Espresso startet und stoppt der Benutzer an der Maschine.

## Grenzen zwischen den Plattformen

- `src/ui/decaid.h` definiert die Daten und Befehle. `src/demo.cpp` simuliert sie auf beiden Plattformen. `sim/decaid.mm` spricht auf dem Mac mit Decaid. Auf dem Core2 verwaltet `src/network.cpp` WLAN und Betriebsart, `src/ui/setup.cpp` die Einrichtung und `src/decaid.cpp` die Decaid-Verbindung. Die Demo läuft ohne Netzwerk.
- `src/ui/weighing.h` enthält die Gewichtserkennung. Bei Änderungen den Test in `sim/weighing_test.cpp` mitpflegen. Beim Abheben kann der Benutzer kurz auf die Waage drücken.
- `sim/main.cpp` übersetzt Maus und Tastatur, `src/main.cpp` Touch und die drei Sensorflächen. Belegung siehe README.
- `include/lv_conf.h` konfiguriert LVGL. Der Mac nutzt 32 Bit. Der Core2 nutzt RGB565, einen LVGL-Pool im PSRAM und einen internen Transferpuffer. Bei Übergabe als uint16_t an M5GFX ist setSwapBytes(true) erforderlich. Keine zweite Bytevertauschung im Flush einbauen.
- `./dev help` listet alle Befehle. Build-Dateien, lokale Adressen und Zugangsdaten aus Git heraushalten.
