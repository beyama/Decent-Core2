# Favoriten und Akkubetrieb

Die Mac-Demo speichert Profil-IDs lokal. Der Core2 speichert seine eigene Auswahl in NVS. Die Store-Synchronisierung und die folgenden Stromsparversuche bleiben Vorschläge. Der aktuelle Stand schaltet im Leerlauf die Hintergrundbeleuchtung ab und im Akkubetrieb nach dem letzten Zeitlimit den Core2 aus.

## Gemeinsame Einstellungen

[Decaids Key-Value Store](https://github.com/decentespresso/decaid/blob/main/doc/Api.md#key-value-store) liegt beim Decaid-Dienst auf dem Tablet. Ein eigener Namensraum wie `decent-core2` hält die Auswahl unabhängig von `streamline-app/favorite-profiles`. Den bisherigen Streamline-Eintrag weiterhin nur lesen. Die installierte Decaid-Version vor dem ersten Schreiben prüfen.

| Route unter `/api/v1/store/decent-core2` | Verwendung |
| --- | --- |
| GET | Schlüssel auflisten |
| GET mit `?full=1` | Alle Werte lesen, bei Folgeabfragen mit ETag und If-None-Match unveränderte Daten erkennen |
| GET /profile-ids | Geordnete Liste stabiler Profilkennungen laden |
| POST /profile-ids | Auswahl nach ausdrücklicher Änderung speichern |
| DELETE /profile-ids | Eigene Auswahl zurücksetzen |

Weitere mögliche Schlüssel sind `ratios-tenths` mit [15, 20, 25, 30, 80, 140] und `doses-tenths-g` mit [80, 160, 180, 240]. Ein Schlüssel pro Einstellung verhindert, dass eine Änderung der Dosisliste zugleich die Profilwahl eines zweiten Clients überschreibt. Keine Zugangsdaten ablegen. Bei unklarem Schreibergebnis erst nachlesen. Ein Verbindungsfehler darf keine leere Liste hochladen.

Optional die Tablet-Auswahl synchronisieren, zuletzt bestätigte Werte lokal behalten und unbekannte IDs überspringen. Ohne gültige Favoriten alle Profile anbieten. Helligkeit und Zeitlimits bleiben gerätespezifisch.

## 30 bis 45 Minuten zwischen den Bezügen

Der [Core2 v1.3](https://docs.m5stack.com/en/core/Core2_v1.3) hat nominell 500 mAh. Die Firmware setzt die Helligkeit auf 140, liest Touch alle 8 ms und wartet in der Hauptschleife 4 ms. Der Workflow wird ungefähr alle zwei Sekunden abgefragt. Für den ersten Versuch im Akkubetrieb schlage ich folgende Zeiten vor.

| Pause | Verhalten |
| --- | --- |
| 30 Sekunden | Hintergrundbeleuchtung dimmen, bei Berührung wieder aufhellen |
| 2 Minuten | Display schlafen legen, WLAN und Maschinenstream verbunden halten. Bei Berührung oder Maschinenaktivität aufhellen und die erste Berührung verbrauchen |
| 45 Minuten oder Maschine schläft seit 2 Minuten | Bei freigegebenem Tiefschlaf Netzwerk geordnet beenden und Core2 in Deep Sleep schicken. Nur bei Inaktivität und ohne offene Änderungen |

Während Wiegen, Bezug, Dampf, Wasser, Spülen, Einrichtung oder laufender Übertragung wach bleiben. Eingehende Routinepakete zählen nicht als Bedienung. Am USB-Anschluss den automatischen Tiefschlaf zunächst deaktivieren. Die Power-Taste der Übersicht steuert weiterhin die Espressomaschine.

Für die verbundene Pause WLAN-Modem-Sleep prüfen, dann automatischen Light Sleep bei passender Build-Konfiguration testen. Den Leerlauf der Hauptschleife verlängern und unnötige Neuzeichnungen vermeiden. Das Abfrageintervall des Workflows muss zur Sperre nach sechs Sekunden passen. Im [Deep Sleep](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/sleep_modes.html) entfällt die Verbindung. Wer einen an der Maschine gestarteten Bezug immer automatisch sehen will, sollte den Tiefschlaf erst bei schlafender Maschine aktivieren.

### Aufwecken und Messung

M5Unified 0.3.2 ordnet dem Core2 GPIO 39 zu, den Interrupt des FT6336U. In der lokal eingebundenen Datei `src/utility/Power_Class.inl` setzt `deepSleep` den Weckpegel auf Low. Erst nach Loslassen und inaktiver Interruptleitung schlafen. Für die ersten Versuche `M5.Power.deepSleep(60ULL * 1000000, true)` mit Timer als Rückfall verwenden. Nach erfolgreicher Prüfung reicht `M5.Power.deepSleep()`. Null als Zeitargument verhindert in dieser Version den Schlaf. Nach dem Aufwachen WLAN und Decaid neu verbinden, den Wecktipp abfangen und das Rezept frisch laden. Keine Befehle wiederholen.

1. Strom am Akku für hell, gedimmt, Display aus mit WLAN und Tiefschlaf getrennt messen. USB-Ladestrom verfälscht das Ergebnis. Pro Zustand auch Funkspitzen über mehrere Minuten integrieren.
2. Je zehnmal per Touch und Timer wecken. Weckursache, Zeit bis zur aktuellen Übersicht, Fehlweckungen und unbeabsichtigte Bedienaktionen protokollieren.
3. Eine 45-Minuten-Sitzung mit drei Bezügen wiederholen. Prüfen, ob die Kurve aus dem verbundenen Ruhezustand sofort erscheint. Verbrauch in mAh aus mittlerem Strom mal Stunden je Zustand summieren.
4. Als Rechenbeispiel spart jede Reduktion um 50 mA während 40 Minuten Pause rund 33 mAh. Die reale Laufzeit hängt von nutzbarer Akkukapazität und gemessenem Gesamtstrom der Platine ab.

### Reicht der Akku für eine Woche?

Beispiel für **eine 45-minütige Sitzung pro Tag** mit insgesamt fünf Minuten aktivem Display bei angenommenen 150 mA und 40 Minuten mit verbundenem WLAN bei angenommenen 40 mA. Zusammen sind das 39,2 mAh pro Tag. Die übrigen 23 Stunden und 15 Minuten bestimmen, ob eine Woche erreichbar ist. Bei 500 mAh Nennkapazität darf der Ruhestrom höchstens 1,39 mA betragen. Mit 20 % Reserve bleiben 400 mAh und höchstens 0,77 mA.

Ein Anwender berichtet für einen älteren Core2 von [2,6 mA mit Touch und Timer im Deep Sleep](https://forum.m5stack.com/topic/2505/light-deep-sleep-example/17) und [0,263 mA bei abgeschaltetem System mit AXP und RTC](https://forum.m5stack.com/topic/2505/light-deep-sleep-example/3). Das sind Vergleichswerte für die Rechnung. Am Core2 v1.3 mit der aktuellen Firmware stehen die Messungen noch aus.

| Zustand nach der Sitzung | Ruheverbrauch pro Tag | Tage mit 400 mAh | Tage mit 500 mAh |
| --- | ---: | ---: | ---: |
| Deep Sleep mit Touch und Timer bei 2,6 mA | 60,5 mAh | 4,0 | 5,0 |
| Abschalten mit RTC bei 0,263 mA | 6,1 mAh | 8,8 | 11,0 |

Für das Wochenziel die Verbindung während der Sitzung halten und beim Einschlafen der Maschine den Core2 abschalten. Zum nächsten Start die seitliche Power-Taste oder einen RTC-Wecker vorsehen. Wer per Touch starten will, kann eine kurze Tiefschlafphase vor dem Abschalten testen. Für die Messung die gesamte Zeit bis zum Abschalten erfassen. Ein nach jedem Bezug neu gestarteter 45-Minuten-Timer verlängert die verbundene Zeit über das Rechenbeispiel hinaus.
