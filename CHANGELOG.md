# Changelog

Das Format folgt [Keep a Changelog](https://keepachangelog.com/de/1.1.0/), die
Versionen [Semantic Versioning](https://semver.org/lang/de/):

* **Major** - inkompatible Änderung der Konfiguration, oder der Sketch muss neu
  geflasht werden
* **Minor** - neue Funktion, rückwärtskompatibel
* **Patch** - Fehlerbehebung oder reine Doku-Änderung

Neue Einträge kommen unter `[Unreleased]`. `scripts/release.py` macht daraus beim
Release einen datierten Abschnitt.

## [Unreleased]

### Neu

* **KlipperKnob:** eigene Firmware für das Elecrow CrowPanel 2.1" (ESP32-S3,
  rundes 480×480-Display mit Drehknopf), in `arduino/KlipperKnob`. Sie spricht
  direkt mit Moonraker, der Dienst auf dem Pi ist dafür nicht nötig.
  Druckerauswahl und Menü sind im Kreis angeordnet und lassen sich drehen oder antippen, die Untermenüs folgen dem
  Text-LCD. Temperaturen und Werkzeuge kann man auch direkt in der Statusanzeige antippen. Beim Druck zeigt sie
  Fortschritt, Schicht, Laufzeit, Restzeit und Druckende, ohne Druck Uhr, Datum und Temperaturbögen, Thema
  (Standard, Tron, Matrix, Blade Runner, Cyberpunk, Nostromo, LCARS, Synthwave,
  JARVIS, Dune) und Hintergrund sind für jeden Drucker
  und die Druckerauswahl wählbar. Das Bed Mesh lässt sich
  als Farbkarte anzeigen. Hat der Drucker mehrere Werkzeuge, zeigt sie diese an
  und kann sie wechseln und parken. Das Bild einer in Moonraker eingetragenen
  Webcam zeigt sie ebenfalls. Ein WS2812B-Streifen im Gehäuse kann in der Farbe
  des Themas leuchten, Anzahl und Helligkeit der LEDs stellt man im Menü ein. Sitzt das Display
  verdreht im Gehäuse, lässt sich das Bild in 1°-Schritten drehen. Temperatur und
  Auslastung des Raspberry Pi stehen immer oben, Speicher und Spannung unter System. Drucker findet sie
  selbst im Netz, das WLAN richtet man im Browser ein. „Objekt abbrechen“, die Wahl zwischen mehreren Mesh-Profilen, das Tempo
  beim Bewegen und die Info-Seite fehlen noch. Die Druckerbefehle (Heizen,
  Homing, Druckstart usw.) sind noch nicht am Drucker getestet.
* **Gehäuse „Reaktor“ für KlipperKnob:** Tischständer mit Lamellen und
  Leuchtfenstern für zweifarbigen Druck, in `cad/knob_reaktor`. Der Halter hat einen Anschlag, damit das Display
  nur in einer Lage passt.

### Behoben

* In der ersten Schicht stand „Schicht 0“, weil der Slicer die Schicht erst ab der
  zweiten meldet. Jetzt beginnt die Zählung bei 1.

## [1.19.0] - 2026-12-11

### Neu

* **Sketch über die BLE-USB-Brücke hochladen:** `moonraker_lcd flash DATEI.hex`
  spricht den Bootloader des Nanos (Optiboot oder alter Bootloader, STK500)
  über Bluetooth an, schreibt und prüft den Sketch – kein Abstecken, kein
  avrdude. `flash --read DATEI.hex` sichert vorher den alten Sketch.
* `ble://`: Jeder Slot der Brücke hat eine Sperrdatei; ein zweites Programm
  auf demselben Slot (etwa `flash` bei laufendem Dienst) bricht mit einer
  klaren Meldung ab, statt die Daten des anderen zu zerstören.

## [1.18.0] - 2026-12-11

### Geändert

* **BLE-USB-Brücke: eine Verbindung für beide Slots.** Bluetooth LE erlaubt
  zwischen Pi und Brücke nur eine Verbindung - die bisherige zweite Adresse für
  Slot 2 war vom selben Pi aus nicht erreichbar (und brachte die Firmware zum
  Absturz). Die Brücke hat jetzt eine Adresse (die bisherige von Slot 1) und
  pro Slot eigene Merkmale. Slot 2 trägt man als `port = ble://ADRESSE/2` ein.
  LCD- und NeoPixel-Dienst teilen sich die Verbindung: Beim Schließen gibt ein
  Dienst nur seine Merkmale frei, statt die Verbindung zu trennen. Nach dem
  Firmware-Update den GATT-Cache von BlueZ löschen (siehe
  `firmware/ble-usb-bridge/README.md`); die Kopplung bleibt.
* `ble-scan` zeigt pro Brücke die Einträge für beide Slots.

### Behoben

* BLE-USB-Brücke mit Hub: Die Nanos am Hub wurden nicht erkannt
  (`CHECK_SHORT_DEV_DESC FAILED`, Port danach aus), weil ESP-IDF ihnen nach dem
  Einschalten und dem Port-Reset zu wenig Zeit ließ - jetzt 500 und 100 ms.
  Ein zweiter Nano scheiterte außerdem an den 8 USB-Host-Kanälen des S3; der
  ungenutzte Interrupt-Endpunkt des CH340 wird deshalb ausgeblendet. Damit
  laufen zwei Nanos an einem Hub.

### Geändert

* BLE-USB-Brücke: Alle Hub-Ports werden genutzt, ungerade (1, 3) für Slot 1,
  gerade (2, 4) für Slot 2. Bisher nur Port 1 und 2.

## [1.17.0] - 2026-12-11

### Neu

* Gehäuse für die BLE-USB-Brücke (`cad/ble_bruecke/`, Skript
  `cad/ble_bruecke_gehaeuse.py`): ESP32-S3-DevKitC-1 mit einer USB-A-Einbaubuchse
  in einer austauschbaren Buchsenplatte, Strom direkt vom 5-V-Netzteil, Laschen
  für Profil oder Platte. Bau und Verdrahtung in
  [firmware/ble-usb-bridge/README.md](firmware/ble-usb-bridge/README.md#gehäuse).

### Behoben

* BLE-USB-Brücke: Auf Nachbau-Boards mit dem XMC-Flash `20 70 18` (z. B.
  ARCELI N16R8) startete die Firmware nicht, der Bootloader brach mit „XMC flash
  startup fail“ ab und startete endlos neu. `scripts/bridge.sh build` trägt den
  Chip jetzt vor dem Bau im ESP-IDF-Container als gültig ein.
* `port = ble://...`: Unter BlueZ meldete bleak die MTU nicht, die Daten gingen
  deshalb in 20-Byte-Stücken hinaus und jede Verbindung schrieb eine Warnung ins
  Log. Jetzt wird die MTU abgefragt (bis 244 Byte pro Paket).
* Kopplungsanleitung der BLE-USB-Brücke: `pairable on` und der Agent
  `NoInputNoOutput` fehlten. Ohne sie lehnt der Pi die Kopplung ab oder
  speichert sie nicht.

## [1.16.0] - 2026-12-09

### Neu

* Firmware für eine BLE-USB-Brücke auf einem ESP32-S3
  ([firmware/ble-usb-bridge](firmware/ble-usb-bridge/README.md)): Der Arduino
  hängt per USB am S3 statt am Pi, der S3 spricht mit dem Pi per Bluetooth Low
  Energy. Bis zu zwei Arduinos an einem S3 über einen Hub, Kopplung nur über die
  BOOT-Taste. Bauen und flashen mit `scripts/bridge.sh`.
* `port = ble://AA:BB:CC:DD:EE:FF`: Das Display hängt an der BLE-USB-Brücke.
  Der Dienst setzt die Baudrate an der Brücke, erkennt einen dort abgezogenen
  Arduino und verbindet neu, sobald er wieder steckt. Nach einem Fehler wartet
  er nicht bis zum Druckende, denn ein BLE-Versuch berührt den USB des Pi
  nicht. Braucht das Python-Paket `bleak` (installiert `install.sh` mit, nicht
  aber das Update über Moonraker).
* `moonraker_lcd ble-scan` listet die Brücken in Reichweite mit ihrer Adresse.

## [1.15.4] - 2026-12-08

### Behoben

* Wurde das USB-Display genau während des Verbindens abgezogen, wartete der
  Dienst die volle Pause ab (bis 60 s), ohne auf das Wiederanstecken zu achten.
  Jetzt beendet Neuanstecken die Pause auch in diesem Fall.

## [1.15.3] - 2026-12-08

### Behoben

* Scheiterte das Öffnen am frisch angesteckten USB-Display (`[Errno 71]
  Protocol error`), wartete der Dienst die volle, bis dahin gewachsene Pause ab
  (z. B. 24 s). Der erste Fehlschlag an einem neu angesteckten Display wird jetzt
  nach 3 s wiederholt.

## [1.15.2] - 2026-12-08

### Behoben

* Wurde das USB-Display mehrmals kurz hintereinander ab- und wieder angesteckt,
  wuchs die Pause bis zum nächsten Verbindungsversuch (3, 6, 12, 24 s ...), obwohl
  der Arduino längst wieder da war. Der Dienst bricht die Pause jetzt ab, sobald
  sich der Arduino neu am USB anmeldet.

## [1.15.1] - 2026-12-08

### Behoben

* Kam nach dem Anstecken des Displays keine Kennung (etwa weil der CH340 beim
  Öffnen mit -71 gestört war), blieb das Display bis zu `wrong_device_delay`
  (60 s) dunkel. Der Dienst versucht es jetzt nach 3 s noch einmal und bricht
  die lange Pause ab, sobald sich der Arduino neu am USB anmeldet.

## [1.15.0] - 2026-12-05

### Neu

* ESP-Firmware esp-1.1.0: Ist kein Drucker verbunden, wird das Display nach
  30 s ohne Bedienung dunkel. Drehen oder Klicken macht es wieder hell, ohne
  etwas auszuwählen. Die ESP-Firmware muss dafür neu geflasht werden.

## [1.14.0] - 2026-12-05

### Neu

* Menü System › Info: Versionen von Dienst, Sketch des Displays, Klipper,
  Moonraker und der Firmware jeder Klipper-MCU. Eine MCU-Firmware mit anderem
  Stand als Klipper ist mit `!` markiert (neu flashen); eigene Firmware wie die
  des Cartographer wird nicht verglichen.

## [1.13.2] - 2026-12-05

### Behoben

* Weitere Instanzen (`install.sh --instance`): Der empfohlene Eintrag
  `managed_services: moonraker-lcd moonraker-lcd-name` ist in Moonraker
  ungültig und erzeugte eine Warnung. Jetzt bleibt dort nur `moonraker-lcd`, und
  `install.sh` hängt die Instanz per systemd an (`PartOf=moonraker-lcd.service`),
  sodass sie nach einem Update mit neu startet.

## [1.13.1] - 2026-12-05

### Behoben

* USB-Display: Das Öffnen ohne Arduino-Neustart (`avoid_reset`, seit 1.12.0)
  startete den Arduino trotzdem meist neu, weil Linux DTR beim Öffnen selbst
  setzt. Der Dienst fragte dann schon im Bootloader nach der Kennung und bekam
  manchmal keine („keine Kennung vom Display-Arduino“). Jetzt bleibt DTR beim
  Schließen stehen (HUPCL aus): Nur das erste Öffnen nach dem Anstecken startet
  den Arduino neu, und diesen Neustart wartet der Dienst ab, ohne den
  Bootloader zu stören.

## [1.13.0] - 2026-12-05

### Neu

* Menü „Objekt abbrechen“: während des Drucks einzelne Objekte weglassen
  (`EXCLUDE_OBJECT`). Die Liste zeigt jedes Objekt mit seiner Lage auf dem Bett
  und markiert das gerade gedruckte; „Aktuell“ wählt das Objekt unter der Düse.
  Die Rückfrage zeigt eine Skizze des Betts. Braucht `[exclude_object]` in
  Klipper und beschriftete Objekte im G-Code. Abschaltbar mit
  `[menu] exclude_object = no`, `[menu] bed_front = max` für Drucker, bei denen
  vorne das große Y liegt.
* Der Simulator druckt vier Objekte, die man abbrechen kann.

## [1.12.0] - 2026-12-05

### Neu

* Gehäuse für das Netzwerk-Display: In allen vier Formen ein eigener Deckel
  (`deckel_d1.stl`) mit Halter für den Wemos D1 Mini Pro und den Pegelwandler,
  dazu ein Rahmen (`d1_rahmen.stl`), der den D1 hält, und ein Klemmsteg
  (`pegelwandler_klemme.stl`) für den Pegelwandler. Beide werden in
  Gewindeeinsätze im Deckel geschraubt.
* Tischhalter (`cad/tischhalter.stl`) für alle Gehäuseformen: Das Gehäuse hängt
  mit den Schlüssellöchern daran und steht 20° geneigt auf dem Tisch.
* Halter für den USB-Hub Acer ODK350 (`cad/usb_hub/`), auf eine Platte (z. B.
  MDF-Rückwand des BLV-Cube) oder an ein 2020-/3030-Profil geschraubt, senkrecht
  oder waagerecht. Der Hub wird von oben eingeschoben, die Buchsen zeigen nach
  links oder rechts, das Kabel hält ein Clip.
* Versatzschiene für den ODK350-Halter (`cad/usb_hub/usb_hub_versatz_3030.stl`):
  Der Halter sitzt neben einem 3030-Profil statt darauf, bei senkrechtem Profil
  links oder rechts, bei waagerechtem darunter. Der Abstand ist über Langlöcher
  einstellbar.
* Warnung bei USB-Störungen: Muss Klipper an eine MCU im Mittel der letzten
  5 Minuten mehr als `[warnings] retransmits` (50) Bytes je Minute wiederholen,
  zeigt die Statusseite „USB-Störung <MCU> (n/min)“ und die Beleuchtung bleibt an.
* Warnung bei Unterspannung des Pi („Unterspannung!“), aus dem Kernel (hwmon)
  und aus Moonraker (`machine.proc_stats`). Abschaltbar mit
  `[warnings] undervoltage = no`. Die Systemseite zeigt den Spannungszustand.
* Neue Seite „Verbindungen“ (`mcu` in `[display] pages`): wiederholte Bytes je
  Minute und Antwortzeit jeder Klipper-MCU.

### Geändert

* Der serielle Port wird geöffnet, ohne den Arduino neu zu starten (DTR aus,
  `[serial] avoid_reset`, Standard `yes`). Der Neustart beim Öffnen erzeugte am
  CH340 oft USB-Fehler (`-71`).
* Reißt die USB-Verbindung zum Display während eines Drucks ab, versucht es der
  Dienst erst nach dem Druck oder nach neuem Anstecken wieder. Jeder Versuch an
  einem gestörten CH340 konnte eine Klipper-MCU am selben Hub stören.

* Das USB-Loch im Gehäuseboden ist nach links verbreitert, damit auch der
  USB-Stecker des D1 durchpasst. Für den Nano ändert sich nichts.

### Behoben

* Systemseite: Statt „Last“ stand „Laden“ da (doppelter Textschlüssel).

## [1.11.0] - 2026-12-04

### Neu

* Netzwerk-Display: Ein ESP8266 (Wemos D1 Mini / Mini Pro) steuert LCD und
  Drehgeber direkt und verbindet sie per WLAN mit dem Dienst
  (`arduino/MoonrakerLcdWifi`), ohne Nano. Er sucht die Drucker im Netz
  (UDP-Broadcast) und zeigt eine Auswahl mit ihrem Zustand. Beim ersten Start
  öffnet er ein eigenes WLAN zum Einrichten. Die USB-Variante mit dem Nano
  bleibt unverändert.
* `[serial] port = listen://[Adresse][:Port]`: Der Dienst wartet auf ein
  Netzwerk-Display (TCP 7130) und beantwortet die Suche (UDP 7131). USB-Ports
  funktionieren wie bisher.
* Menüpunkt „Drucker wechseln“ (nur bei Netzwerk-Displays): zurück zur
  Druckerauswahl des ESP.
* `scripts/esp.sh build|flash`: ESP-Firmware im Container (Podman/Docker)
  übersetzen und mit esptool flashen – auch auf Apple Silicon ohne Rosetta.

## [1.10.0] - 2026-12-03

### Neu

* Das Profil-Gehäuse gibt es zusätzlich in den Formen „Modern“ (`cad/modern/`,
  große Radien) und „Sci-Fi“ (`cad/scifi/`, kantig mit Schrägen und Zierrillen,
  mit Sechskant-Knopf für den Drehgeber). Innen gleich wie das bisherige Gehäuse.
* Dritte Form „Konsole“ (`cad/konsole/`), angelehnt an die Star-Trek-Bedienfelder
  (LCARS), mit rundem Knopf.

### Geändert

* Halter der Profil-Gehäuse: Der Führungssteg ist an beiden Schrauben
  ausgespart, damit Hammermuttern mit Führungshals passen (14 mm bei 2020,
  16 mm bei 3030, `HNUT_LEN`). Gedruckte Dreh-Nutensteine passen weiterhin.
* Halter für 2020: Löcher für M5 (5,5 mm) statt M4, passend zu M5-Hammermuttern.
  M4-Schrauben in die gedruckten Nutensteine gehen weiterhin.

### Behoben

* Hängt der Display-Arduino (USB-Fehler `-71`/`-32`), versucht der Dienst nicht
  mehr alle 3 s neu zu verbinden, sondern verdoppelt die Pause bis
  `[serial] reconnect_max` (60 s). Die Dauerversuche hatten an einem einfachen
  USB-Hub (FE1.1s) eine Klipper-MCU am selben Hub gestört und einen Druck
  abgebrochen („Lost communication with MCU“). Ein abgesteckter Port wird
  weiter alle 3 s geprüft. README: Hinweis zu einfachen Hubs.

## [1.9.0] - 2026-11-30

### Neu

* Menüpunkt „Not-Aus“ (`printer.emergency_stop`, wie `M112`) direkt unter
  „Zurück“, mit Rückfrage. `[menu] emergency_stop` / `emergency_stop_confirm`.
* Untermenü „System ›“ mit „Klipper neu starten“ (`printer.restart`, mit
  Rückfrage, nie während eines Drucks; `[menu] klipper_restart`) und
  „Firmware-Neustart“.

### Geändert

* „Anzeige auffrischen“, „Pi neu starten“ und „Pi herunterfahren“ stehen jetzt
  im Untermenü „System ›“ statt im Hauptmenü.

## [1.8.0] - 2026-11-30

### Geändert

* Lizenz von MIT auf Apache License 2.0 umgestellt (`LICENSE`, `NOTICE`).

### Neu

* Menü „Drucken ›“: Druck über die Auswahl einer G-Code-Datei starten, mit
  Rückfrage. Die neuesten Dateien stehen oben, Anzahl über
  `[menu] print_files` (Standard 20), abschaltbar mit `print = no`.
* Druckbares Gehäuse in `cad/` für 20×4-LCD, Drehgeber HW-040 und Arduino Nano,
  mit Halter und Dreh-Nutenstein für 3030- und 2020-Profil (FreeCAD-Skript,
  STEP, STL). Das fertige Gehäuse wird mit Schlüssellöchern im Deckel am
  festgeschraubten Halter eingehängt.
* Keilgehäuse für die schräge Front des Anycubic i3 Mega in `cad/i3mega/`:
  LCD, Drehgeber, Nano und Raspberry Pi 3B+ in einem Gehäuse, Rückwand mit
  Neodym-Magneten, bleibt unter dem Druckbett.

### Behoben

* Filament laden/entladen per Makro: `LOAD_FILAMENT`/`UNLOAD_FILAMENT` bekommen
  die im Menü gewählte Temperatur als `TEMP=`. Bisher heizte ein Makro danach auf
  seinen eigenen Standardwert um.

## [1.7.0] - 2026-11-27

### Neu

* Homing-Menü: „Z-Tilt ausrichten“ bzw. „Gantry ausrichten“, wenn Klipper
  `[z_tilt]` bzw. `[quad_gantry_level]` hat – bei Bedarf erst `G28`, danach
  `G28 Z`; „(ok)“ zeigt, dass schon ausgerichtet ist.

## [1.6.0] - 2026-11-27

### Neu

* Untermenü **Bed Mesh**: Kalibrieren (mit Rückfrage, bei Bedarf vorher `G28`),
  gespeicherte Profile laden, Mesh löschen und Speichern mit Rückfrage
  (`BED_MESH_PROFILE SAVE` + `SAVE_CONFIG`). Nur ohne Druck und nur mit
  `[bed_mesh]`; abschalten mit `[menu] bed_mesh = no`.

## [1.5.0] - 2026-11-27

### Neu

* Untermenü **Z-Offset**: Babystepping auch während des Drucks (Schritt 0,005
  bis 0,1 mm), Zurücksetzen und Speichern mit Rückfrage
  (`Z_OFFSET_APPLY_PROBE` bzw. `_ENDSTOP` + `SAVE_CONFIG`, nur ohne Druck).
  Abschalten mit `[menu] z_offset = no`.

## [1.4.0] - 2026-11-27

### Neu

* Untermenü **Lüfter**: Bauteillüfter (`M106`/`M107`) und jeder `[fan_generic]`
  (`SET_FAN_SPEED`) in 10-%-Schritten, auch während des Drucks. Abschalten mit
  `[menu] fans = no`; Namen über `[names]`.

## [1.3.0] - 2026-11-27

### Neu

* Untermenü **Filament**: Laden und Entladen mit im Menü wählbarer Temperatur.
  Nutzt `LOAD_FILAMENT`/`UNLOAD_FILAMENT`, wenn es die Makros gibt, sonst einen
  eingebauten Ablauf (Direktantrieb: 50 + 30 mm laden, 60 mm entladen; in
  `[menu] filament_*` einstellbar). Lange Fahrten werden in Stücke bis
  `max_extrude_only_distance` geteilt.

## [1.2.0] - 2026-11-27

### Neu

* Untermenü **Achsen bewegen**: Achse wählen, Zielposition drehen, Klick fährt
  hin; Schrittweite 0,1/1/10 mm und Tempo je Achse als eigene Menüpunkte, Grenzen
  aus Klipper, Z nie unter 0, nur nach dem Homing und ohne Druck. Dazu „Motoren
  aus“ (`M84`). Abschalten mit `[menu] move = no`, Starttempo `move_speed_x`,
  `move_speed_y`, `move_speed_z` in mm/min (3000/3000/200).

## [1.1.0] - 2026-11-27

### Neu

* Untermenü **Homing**: alle Achsen, X und Y zusammen, X, Y oder Z (nur ohne Druck).
* Untermenü **Heizen**: Vorgaben (Standard PLA, PETG, ABS; eigene per
  `[preheat NAME]`), Abkühlen und die Zieltemperatur von Hotend und Bett per
  Drehgeber – auch während des Drucks, begrenzt durch `max_temp` aus Klipper.
  Abschalten mit `[menu] homing = no` bzw. `heating = no`, Schrittweite
  `temperature_step`.
* Langes Drücken geht im Menü eine Ebene zurück.
* Die Simulation steht zwei Minuten still, bevor sie „druckt“, und heizt auf
  Menübefehle hin.

## [1.0.1] - 2026-11-27

### Behoben

* Drehgeber mit 2 Flanken pro Rastung (z. B. manche HW-040) brauchten zwei
  Rastungen pro Schritt. Der Sketch (1.0.1) erkennt jetzt selbst, ob der
  Drehgeber 2 oder 4 Flanken pro Rastung hat. Dafür den Sketch neu flashen.

## [1.0.0] - 2026-11-24

Erste Version.

### Hinzugefügt
- Dienst, der Klipper-Drucker über Moonraker liest und auf einem Text-LCD
  (20×4 oder 16×2, HD44780 mit PCF8574) an einem Arduino Uno/Nano anzeigt.
- Seiten: Status, Temperaturen, Druckdetails, System; deutsch und englisch.
- Heizer, Extruder und Sensoren werden aus dem Drucker ermittelt.
- Drehgeber mit Menü: Pause, Fortsetzen, Abbrechen, Firmware-Neustart, eigene
  G-Code- und Power-Einträge; Neustart und Herunterfahren des Rechners
  (standardmäßig aus).
- Arduino-Sketch ohne Zusatzbibliotheken: Kennung, Prüfsummen, Quittungen,
  automatische I2C-Suche, dunkles Display ohne Dienst, Wiederherstellung nach
  Störungen.
- Kommandos `run`, `config`, `ports`, `identify`, `pages`, `simulate`.
- `install.sh` (auch mehrere Instanzen), systemd-Dienst, Block für den
  Moonraker-Update-Manager.
- Tests: Unit-Tests, der echte Sketch gegen ein LCD-Modell, Ende-zu-Ende-Test.

