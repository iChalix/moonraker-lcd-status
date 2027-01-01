# KlipperKnob

Drehknopf-Bedienung für 3D-Drucker mit Klipper und Moonraker, auf dem Elecrow CrowPanel 2.1" ESP32-S3 Rotary Display (480×480).

## Was es kann

**Statusanzeige**
- Beim Druck: Fortschrittsring am Displayrand, Vorschaubild des Modells, Prozent, Dateiname, Schicht, gedruckte Höhe, Laufzeit, Restzeit, Uhrzeit und Datum des Druckendes
- Oben neben dem WLAN-Symbol: Temperatur und Auslastung des Raspberry Pi, ab 70 °C
  gelb, ab 80 °C rot (dann drosselt er sich)
- Ohne Druck: Name des Druckers, Uhrzeit und Datum, referenzierte Achsen und
  aktives Mesh (oder eine Meldung per `M117`). Am Rand zeigen zwei Bögen die
  Temperaturen von Hotend (links) und Bett (rechts), voll = `max_temp`
- Hotend- und Bett-Temperatur (Ist / Ziel)
- Bei mehr als einem Werkzeug eine Reihe T0, T1, …: grün ist das Werkzeug am
  Kopf, orange das gerade angeforderte
- Zustand von WLAN, Moonraker und Klipper

**Menü** (Aufbau wie im LCD-Projekt, zeigt nur, was gerade möglich ist)

Die Einträge stehen als Kreise am Rand, mit Symbol oder Kürzel, der erste
oben. In der Mitte stehen Name und Wert des gewählten Eintrags, z. B.
„Hotend“ / „200 C“; sie zoomen bei jeder neuen Auswahl aus dessen Kreis
heraus. Das Drehen läuft endlos im Kreis, hinter dem letzten Eintrag kommt
wieder der erste (auch in der Druckerauswahl). Drehen wählt, Klick öffnet, langes Drücken geht eine
Ebene zurück (Untermenü → Hauptmenü → Statusanzeige).

| Eintrag | Inhalt | wann |
|---|---|---|
| Zurück | | immer |
| Not-Aus | mit Rückfrage „Sicher?“, Nein vorgewählt | Klipper bereit |
| Pause / Fortsetzen / Abbrechen | Abbrechen mit Rückfrage | beim Druck |
| Firmware-Neustart | | Klipper gestoppt |
| Kamera › | Bild der Webcam | wenn Moonraker eine kennt, auch beim Druck |
| Drucken › | neueste G-Code-Dateien mit vollständigem Namen und Vorschaubild, Start mit Rückfrage | ohne Druck |
| Homing › | Alle Achsen, X und Y, X, Y, Z; Z-Tilt bzw. Gantry ausrichten, falls vorhanden („(ok)“ = schon ausgerichtet) | ohne Druck |
| Achsen bewegen › | X, Y, Z live bewegen (nach dem Homing), Schritt 0,1/1/10 mm, Motoren aus | ohne Druck |
| Heizen › | PLA/PETG (ohne Druck), Hotend und Bett einstellen (bis `max_temp`), Abkühlen | Klipper bereit |
| Z-Offset › | Babystepping live, Schritt 0,005–0,1 mm, Zurücksetzen, Speichern (`Z_OFFSET_APPLY_PROBE`/`_ENDSTOP` + `SAVE_CONFIG`, mit Rückfrage, ohne Druck) | Klipper bereit |
| Bed Mesh › | Anzeigen als Farbkarte (wenn ein Mesh aktiv ist), Kalibrieren, Profil „default“ laden, Mesh löschen, Speichern | ohne Druck, mit `[bed_mesh]` |
| Lüfter › | Bauteillüfter und jeder `[fan_generic]` in 10-%-Schritten | Klipper bereit |
| Tempo, Flussrate | M220 / M221 | beim Druck |
| Werkzeuge › | T0, T1, … holen und Parken (Makro `PARK_TOOL`), beides mit Rückfrage | ohne Druck, ab zwei Werkzeugen |
| Filament › | Laden, Entladen, Temperatur (ab `min_extrude_temp`). Heizt auf und wartet, dann `LOAD_FILAMENT`/`UNLOAD_FILAMENT TEMP=…`, sonst eingebauter Ablauf (50 + 30 mm laden, 5 vor und 60 mm zurück) | ohne Druck |
| System › | Raspberry Pi (Temperatur, Auslastung, Speicher, Spannung), Klipper neu starten, Firmware-Neustart, Drucker neu starten, Drucker herunterfahren (Pi, alle mit Rückfrage, nie beim Druck), Helligkeit › (Display, LEDs), LED-Anzahl, Thema, Hintergrund, Bild drehen, Update (neue Firmware über WLAN) | immer |

**Vorschaubild:** Während des Drucks und danach steht links neben der Prozentzahl
das Bild, das der Slicer in die G-Code-Datei eingebettet hat. Fehlt es, steht die Zahl
wie sonst in der Mitte. In der Dateiauswahl erscheint das Bild der gewählten Datei,
sobald die Auswahl kurz stehen bleibt. Nötig ist im Slicer ein Vorschaubild als PNG mit mindestens
64 und höchstens 640 Pixeln Kantenlänge (PrusaSlicer: *Druckereinstellungen → G-Code-Vorschaubilder*,
z. B. `220x124/PNG`). Es ist ein Standbild des fertigen Modells, keine mitlaufende Schichtansicht.

**Werkzeuge:** Das Display erkennt Werkzeugwechsler an den Makros `T0`, `T1`, …
und mehrere Extruder an `[extruder1]` usw., höchstens acht. Welches Werkzeug am
Kopf ist, liest es aus der Variable `active` dieser Makros, sonst aus dem aktiven
Extruder. Gewechselt wird mit `T0`, `T1`, … oder `ACTIVATE_EXTRUDER`. Bis der
Drucker den Wechsel meldet, sperrt das Display Homing, Bewegen, Heizen des
Hotends, Filament und Druckstart; nach drei Minuten ohne Meldung warnt es. Ist der
Kopf leer, heizt es das Hotend nicht und lädt kein Filament. Beim Laden und
Entladen über eigene Makros schickt es `TOOL=` mit.

**Kamera:** Zeigt Einzelbilder der ersten in Moonraker eingetragenen Webcam (in
Mainsail oder Fluidd unter den Kamera-Einstellungen). Drehen zoomt zwischen ganzem
Bild, bildfüllend, 1,5x, 2x und 3x, Klick oder langes Drücken führt zurück. Beim
Druck steht unten der Fortschritt. Drehung und Spiegelung aus Moonraker gelten
auch hier. Geladen wird nur, solange die Ansicht offen ist, nach 5 Minuten ohne
Eingabe schließt sie sich (`CAMERA_TIMEOUT_MS`).
- Nötig ist eine Adresse für Einzelbilder (`snapshot_url`) per `http`, die ein
  JPEG bis 1280×960 und 512 KB liefert. Reines H.264, WebRTC oder RTSP geht nicht.
- Empfohlen sind 640×480 mit MJPEG: Mehr zeigt das Display nicht, und der Pi hat
  weniger zu tun.

**Thema:** Standard, Tron, Matrix, Blade Runner, Cyberpunk, Nostromo, LCARS,
Synthwave, JARVIS oder Dune. Ein Thema bestimmt Farben, Formen der Kreise und Ringe und bringt einen eigenen Hintergrund mit. Beim Drehen
erscheint die Vorschau, Drücken speichert. Gespeichert wird es wie der Hintergrund
für jeden Drucker und für die Druckerauswahl. Not-Aus und Fehler sind in jedem
Thema rot. Vorgabe ist `DEFAULT_THEME` aus `config.h`, eigene Themen lassen sich
in `Themes.h` ergänzen.

**Hintergrund:** Schwarz, Verlauf, Waben, Höhenlinien, Lichtraster, Code-Regen,
Neonstadt, Störung, Röhre, Blöcke, Abendsonne, Technikringe oder Wüste, frei mit
jedem Thema kombinierbar. Beim Drehen erscheint die Vorschau, Drücken speichert, langes Drücken verwirft. Das Display merkt sich
die Wahl für jeden Drucker einzeln (nach IP-Adresse) und für die Druckerauswahl
(dort unter **System**), und zwar je Thema. Ohne eigene Wahl gilt der Hintergrund
des Themas, bei Standard `DEFAULT_BACKGROUND` aus `config.h`. Die WLAN-Einrichtung bleibt
schwarz. Das Display berechnet die Bilder selbst (je 1 bis 3 s) und hält höchstens
sechs bereit, damit der Kamera genug Speicher bleibt. Bei schnellem Drehen kommt
der Hintergrund darum manchmal etwas später.

**Bild drehen:** Sitzt das Display verdreht im Gehäuse, lässt sich das Bild unter
**System → Bild drehen** ausgleichen. Zuerst in 90°-Schritten drehen, nach dem ersten
Druck in 1°-Schritten fein ausrichten, der zweite Druck speichert. Langes Drücken
verwirft. Die Einstellung gilt für das ganze Display. Bei 0, 90, 180 und 270° bleibt das Bild pixelgenau, bei
allen anderen Winkeln werden Pixel gemischt. Am Display ist dabei kein Unterschied zu
sehen, auch das Tempo passt. Auch die Berührungen rechnet das Display mit der Drehung um.

**Bed Mesh anzeigen:** Die Karte zeigt die Messwerte von oben, vorne ist unten.
Blau ist tief, Rot ist hoch, die beiden Ringe markieren den tiefsten und den
höchsten Punkt. Darunter stehen beide Werte und die Spanne in mm. Liegt alles
innerhalb von 0,1 mm, bleiben die Farben blass um Grün herum. Klick oder langes
Drücken führt zurück ins Menü.

Was der Drucker kann (Z-Tilt, Mesh, Lüfter, Makros, Sonde, Temperaturgrenzen),
liest das Display beim Verbinden aus Klipper. Noch nicht übernommen aus dem
LCD-Projekt: „Objekt abbrechen“, mehrere Mesh-Profile, Tempo beim Bewegen und
die Info-Seite mit den Versionen.

**Druckerauswahl** (wie beim WLAN-Display des LCD-Projekts)
Nach dem Start zeigt das Display alle Drucker im Netz, im Kreis um den Rand
angeordnet. Jeder Kreis trägt ein Kürzel des Namens (z. B. „BC“ für
„blv-cube“) und ist nach Zustand gefärbt: grün bereit, blau druckt (mit
Fortschrittsring) oder arbeitet, orange heizt auf oder pausiert, rot Fehler, grau Klipper aus oder
gesperrt. Der letzte Kreis mit Zahnrad ist **System**: Helligkeit (Display und LEDs),
LED-Anzahl, Thema und Hintergrund der Druckerauswahl, **Bild drehen**, **Update** und **WLAN einrichten** (mit Rückfrage). In der
Mitte stehen Name, Zustand, Temperaturen und Adresse des gewählten Druckers.

| Eingabe | Wirkung |
|---|---|
| Drehen | nächster Drucker im Kreis |
| Klick oder Kreis antippen | verbinden, beim Zahnrad das Systemmenü öffnen |
| Lang drücken | Netz sofort neu durchsuchen |

- Gesucht wird, solange die Auswahl offen ist: Den Zustand aller Drucker fragt
  das Display alle 2,5 s ab, per mDNS fragt es alle 30 s, das Netz durchsucht
  es (Port 7125, etwa 10–20 s) beim Start und bei langem Drücken, danach alle
  2 Minuten im Hintergrund und jedes Mal, wenn man das dunkle Display aufweckt.
  Ein später eingeschalteter Drucker taucht so von selbst auf.
  Ein Drucker, der 15 s nicht antwortet, verschwindet aus dem Kreis.
- Gefundene Drucker merkt sich das Display (bis zu 8), auch wenn sie gerade aus
  sind; beim nächsten Start sind sie sofort da. Der zuletzt gewählte ist vorausgewählt.
- **Langes Drücken auf der Statusanzeige** führt zurück zur Auswahl, auch
  während eines Drucks. Der Drucker druckt dabei einfach weiter.
- Antwortet der gewählte Drucker 15 s lang nicht (Pi aus, WLAN weg), geht
  das Display zurück zur Auswahl.
- Wird die Auswahl 30 s nicht bedient, schaltet das Display dunkel. Die
  erste Eingabe macht es nur wieder hell, ohne etwas auszuwählen.
- Den Namen liefert Moonraker. Läuft Klipper nicht („Klipper aus“), fragt
  das Display den Router per Rückwärts-DNS, z. B. 192.168.1.50 → „drucker2“.
  Kennt der Router den Namen auch nicht, steht die IP da.
- „gesperrt“: Moonraker lässt das Display nicht zu, dann fehlt es bei
  `trusted_clients`.

**WLAN-Einrichtung**
Ohne gespeichertes WLAN öffnet das Display ein eigenes, offenes WLAN
`KlipperKnob-XXXX`. Verbinde dich mit dem Handy, dann öffnet sich die
Einrichtungsseite von selbst, sonst `192.168.4.1` im Browser aufrufen. Dort
wählst du dein Netz, gibst das Passwort ein und speicherst. Das Display
startet neu und verbindet sich.
- Über **System → WLAN einrichten** in der Druckerauswahl (langes Drücken auf
  der Statusanzeige) lässt sich das jederzeit wiederholen.
  Langes Drücken bricht ab, dann verbindet sich das Display wieder mit dem
  gespeicherten Netz.
- Ist das gespeicherte WLAN eine Minute lang nicht erreichbar, öffnet sich die
  Einrichtung von selbst. Nutzt sie niemand, startet das Display nach drei
  Minuten neu und versucht es wieder, z. B. wenn der Router nur kurz aus war.

Abbrechen, Not-Aus, Firmware-Neustart und Druckstart fragen nach, mit „Nein“
als Vorauswahl. Fehlermeldungen von Klipper (z. B. „Must home axis first“)
erscheinen als rote Einblendung.

## Bedienung

| Aktion | Wirkung |
|---|---|
| Drehen | Auswahl oder Wert ändern |
| Drücken | Öffnen / Bestätigen |
| Tippen auf einen Kreis, auf „Ja“ oder „Nein“ | wählt direkt, ohne vorher zu drehen; daneben passiert nichts |
| Tippen auf Hotend- oder Bett-Temperatur (Statusanzeige) | öffnet die Zieltemperatur, auch beim Drucken. Übernommen wird mit dem Knopf oder, nach dem Drehen, durch Tippen |
| Tippen auf das Vorschaubild (Statusanzeige) | zoomt es groß heraus; Tippen, Drücken oder Drehen führt zurück |
| Tippen auf T0, T1, … (Statusanzeige) | Werkzeugwechsel mit Rückfrage, beim Drucken gesperrt |
| Tippen in die Mitte oder auf andere Ansichten | wie Drücken |
| Lang drücken (0,7 s) | Zurück / Abbrechen; auf der Statusanzeige: Drucker wechseln |
| 30 s nichts tun | Zurück zur Statusanzeige |

## 1. Arduino IDE einrichten

1. **Arduino IDE 2** installieren.
2. Unter *Boardverwalter* **esp32 von Espressif** in Version **3.x** installieren
   (Elecrows Beispiele nutzen die 3er-API).
3. Bibliotheken aus Elecrows Repo übernehmen: den Inhalt von
   [`example/Arduino/libraries`](https://github.com/Elecrow-RD/CrowPanel-2.1inch-HMI-ESP32-Rotary-Display-480-480-IPS-Round-Touch-Knob-Screen/tree/master/example/Arduino/libraries)
   nach `~/Documents/Arduino/libraries` kopieren. Das sind LVGL 9.1.0 mit passender
   `lv_conf.h`, GFX Library for Arduino 1.6.7, Adafruit CST8XX, Adafruit BusIO und PCF8574.
   Die `lv_conf.h` muss direkt im Ordner `libraries` liegen, neben dem Ordner `lvgl`.
4. Über die Bibliotheksverwaltung **ArduinoJson** Version 7 installieren.

Andere LVGL-Versionen als 9.1 können Kompilierfehler auslösen.

**Optional, empfohlen:** In `libraries/lv_conf.h` die Zeile
`#define LV_USE_QRCODE 0` auf `1` ändern. Dann zeigt der Einrichtungsbildschirm
einen QR-Code, und die Handykamera verbindet sich direkt mit dem
Einrichtungs-WLAN.

## 2. Board-Einstellungen

| Einstellung | Wert |
|---|---|
| Board | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| PSRAM | OPI PSRAM |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| USB CDC On Boot | Enabled |
| Upload Speed | 921600 |

## 3. config.h (optional)

Nichts ist Pflicht, WLAN und Drucker richtest du am Display ein. Wer möchte,
kann WLAN und Drucker-IP trotzdem fest eintragen. Was im Display gespeichert
ist, hat Vorrang. Temperaturen und Schrittweiten lassen sich dort ebenfalls
ändern, ebenso die Zeitzone der Uhr (`TIMEZONE`, Vorgabe Deutschland).
Zeigt der Knopf in die falsche Richtung, setze `ENCODER_REVERSE` auf `1`.

## 4. Klipper/Moonraker prüfen

- **Zugriff:** Das Display muss Moonraker ansprechen dürfen. Entweder in
  `moonraker.conf` unter `[authorization]` das Heimnetz bei `trusted_clients`
  eintragen (z. B. `192.168.1.0/24`) oder den API-Key in `config.h` eintragen.
  Fehlt beides, zeigt das Display „keine Berechtigung“.
- **Pause/Fortsetzen/Abbrechen** brauchen `[pause_resume]` und die Makros
  `PAUSE`, `RESUME` und `CANCEL_PRINT`. Wer Mainsail oder Fluidd nutzt, hat sie
  meist schon über `mainsail.cfg` oder `fluidd.cfg`.
- Den **Lüfter** liest das Display aus der Sektion `[fan]`.
- **Schnellere Druckersuche:** Mit `[zeroconf]` in `moonraker.conf` meldet
  sich Moonraker per mDNS und wird sofort gefunden. Ohne diese Sektion findet
  ihn der Netzscan trotzdem, nur langsamer.
- Ein Drucker mit „gesperrt“ wurde gefunden, lässt das Display aber nicht
  zu. Dann fehlt der Eintrag bei `trusted_clients`.

## Erster Start

1. Das Display zeigt „WLAN einrichten“. Mit dem Handy das WLAN
   `KlipperKnob-XXXX` wählen bzw. den QR-Code scannen, Heimnetz und Passwort
   eintragen.
2. Nach dem Neustart erscheint die Druckerauswahl, die Drucker tauchen nach
   und nach im Kreis auf.
3. Zum Drucker drehen und klicken, fertig.

## 5. Hochladen

Display per USB-C anschließen, Port wählen, Hochladen. Klappt das nicht:
BOOT gedrückt halten, kurz RESET drücken, BOOT loslassen, erneut hochladen.

## 6. Update über WLAN

Lief bisher eine Firmware ohne den Menüpunkt „Update“, muss die neue noch einmal per USB
aufs Display, mit dem Partition Scheme aus Schritt 2. Danach geht es ohne Kabel:

1. Firmware bauen: in der Arduino IDE *Sketch → Kompilierte Binärdatei exportieren*.
   Gebraucht wird `KlipperKnob.ino.bin` aus dem Ordner `build`, nicht die Dateien mit
   `bootloader`, `partitions` oder `merged` im Namen.
2. Am Display **System → Update** öffnen. Es zeigt eine Adresse und einen Code.
3. Adresse im Browser öffnen, Code eingeben, Datei wählen, aufspielen. Oder im Terminal:
   `curl -H "X-Code: 123456" --data-binary @KlipperKnob.ino.bin http://192.168.1.60/update`

- Die Übertragung läuft unverschlüsselt im eigenen Netz. Angenommen wird nur etwas, solange die
  Ansicht offen ist, und nur mit dem Code, der jedes Mal neu ist. Nach fünf falschen Codes ist Schluss.
  Ohne Übertragung schließt sich die Ansicht nach zehn Minuten (`UPDATE_TIMEOUT_MS`).
- Erst kommt die ganze Datei in den Arbeitsspeicher, dann wird sie gespeichert. Dabei ist das Bild
  einige Sekunden dunkel, sonst würde es flackern.
- Die neue Firmware landet neben der laufenden. Bricht die Übertragung ab, ist die Datei
  beschädigt oder für ein anderes Gerät, bleibt die alte.
- Startet die neue Firmware nicht richtig, kehrt das Display beim nächsten Neustart zur alten
  zurück. Als gut gilt sie, sobald sie 15 Sekunden läuft und das WLAN steht. Das Display darum
  nach einem Update nicht sofort ausschalten.

## Gehäuselicht (optional)

Ein WS2812B-Streifen im Gehäuse leuchtet in der Farbe des Themas, auch schon in
der Vorschau. Unter **System → Helligkeit → LEDs** lässt er sich in 10er-Schritten
dimmen oder ausschalten; wird die Druckerauswahl dunkel, geht er mit aus.

| Stecker „UART“ | Streifen |
|---|---|
| GND | GND |
| 5V | 5V |
| RX | DIN, dazu 1 kΩ zwischen DIN und 5V |
| TX | bleibt frei |

- Unter **System → LED-Anzahl** die Zahl der LEDs einstellen (bis 60, Vorgabe 21).
  Dabei leuchtet die letzte LED weiß: Ist es die am Ende des Streifens, stimmt die
  Zahl. „keine“ schaltet das Gehäuselicht ab, der Punkt „LEDs“ unter Helligkeit verschwindet dann.
- Der Strom des ganzen Streifens bleibt rechnerisch unter `LED_MAX_MA`
  (200 mA), weil er aus derselben USB-Buchse kommt wie der des Displays.
- Auf der Platine sitzt ein Pegelwandler auf 5 V, laut Elecrows Schaltplan aber
  nur mit 10 kΩ nach 5 V. Der zusätzliche Widerstand macht die Flanken steiler.

## Gehäuse „Reaktor“ (optional)

In [`cad/knob_reaktor/`](../../cad/knob_reaktor) liegt ein Tischständer mit 60°
Neigung: eine runde Kapsel mit Lamellen und Leuchtfenstern, etwa 88 mm breit und
gut 100 mm hoch und tief. Gedruckt und
zusammengebaut, der Drehring läuft frei.

| Teil | Farbe | Dateien |
|---|---|---|
| Kapsel | dunkel und klar oder weiß | `kapsel.step` oder `kapsel_dunkel.stl` + `kapsel_licht.stl` als ein Objekt mit zwei Teilen |
| Deckel | dunkel | `deckel.stl` |
| Fuß | beliebig | `fuss.stl` |
| Halter (innen) | beliebig | `halter.stl` |

- Die Teile sind für den Druck ohne Stützen ausgelegt. Beide Farben der Kapsel aus demselben Material drucken.
- Schrauben: 3× M3x10 (Halter am Display), 4× M3x8 (Halter an der Kapsel),
  1× M3x30 oben im Deckel, 2× M3x35 durch Fuß und Deckel, 2 kurze M3 für die
  USB-Platine; dazu 7 Gewindeeinsätze M3 (4 in der Kapsel, 3 im Halter).
- Der Halter hat innen zwei Stege und einen Stift. Er liegt nur an, wenn das Display
  richtig herum sitzt: Der Pfeil zeigt nach oben, dorthin gehören auch die Stecker I2C
  und UART. **Diese drei Teile kamen nach dem ersten Druck dazu und sind nur am Rechner geprüft.**
- In dieser Lage steht das Bild quer: unter **System → Bild drehen** 90 Grad einstellen.
  Ohne die Stege haben die Schrauben etwas Spiel, dann können es ein paar Grad mehr oder weniger sein.
- Zusammenbau: Display von vorn einstecken, Halter von hinten anschrauben, Kabel
  stecken, Deckel aufsetzen, Fuß von unten anschieben und verschrauben.
- Im Deckel ist Platz für einen LED-Streifen bis 12 mm Breite und etwa 16 cm Länge
  (siehe Gehäuselicht) und für eine Micro-USB-Platine (13,2 × 15,2 mm).
- USB-Platine am Stecker „USB-5V-IN“: GND an GND, D+ an D+, D- an D-, VCC an VBUS,
  ID bleibt frei. **Nicht nach Kabelfarben gehen:** Bei einem Kabel mit der Reihenfolge
  Schwarz, Rot, Weiß, Gelb liegen die 5 V hier auf Gelb und D+ auf Rot. Vor dem
  Einschalten mit dem Multimeter prüfen.

Die Maße stehen in [`cad/knob_reaktor.py`](../../cad/knob_reaktor.py), das Skript
schreibt alle Dateien neu.

## Hinweise

- **Drehgeber:** Der Knopf des 2,1"-Boards rastet nach 2 Signalwechseln ein,
  nicht nach 4 wie in Elecrows Beispiel, und dreht dort andersherum. Beides ist
  gemessen und eingestellt (`ENCODER_FLANKS 2`). Ein Schritt zählt erst in einer
  Raststellung, Wackeln ergibt keinen Schritt. Springt der Knopf bei einem
  anderen Board zwei Einträge oder keinen, `ENCODER_FLANKS` auf 4 setzen; mit
  `ENCODER_DEBUG 1` gibt das Display die Signale über USB aus.
- Menü und Druckerauswahl laufen endlos im Kreis; nur die Dateiliste bleibt am Anfang und Ende stehen.
- Die Standardschrift kennt keine Umlaute und kein Gradzeichen. Deshalb steht
  auf dem Display „Luefter“ und „C“.
- Die Uhrzeit kommt von Moonraker, also vom Pi. Das Display braucht dafür
  keinen Internetzugang.
- Die Werte des Raspberry Pi kommen alle 5 Sekunden von Moonraker. Was Moonraker nicht
  liefert, bleibt weg, zum Beispiel die Spannung, wenn es `vcgencmd` nicht nutzen kann.
- Beim Druck steht die aktuelle Schicht in der Statusanzeige. Sie kommt von Klipper
  (`SET_PRINT_STATS_INFO` im Startcode des Slicers). Fehlt das, berechnet das Display
  sie aus den Dateidaten und der Höhe; ist beides unbekannt, fehlt die Schicht.
- Daneben steht die gedruckte Höhe und die Gesamthöhe des Modells in mm, nach dem Druck nur
  die Gesamthöhe. Sie folgt der Düse mit etwa zwei Sekunden Verzögerung, damit kurzes
  Anheben (Z-Hop) nicht mitzählt. In der Pause bleibt sie stehen.
- Restzeit und Druckende sind geschätzt: am Anfang vor allem nach der Druckzeit des
  Slicers, zum Ende hin nach dem tatsächlichen Tempo. In der Pause steht kein Druckende da.
  Die Laufzeit zählt ab dem Start, mit Aufheizen und Pausen.
  Viele Werkzeugwechsel dauern oft länger als vom Slicer geschätzt, dann rückt das Ende nach hinten.
- Das Display ist ein Bediengerät, keine Sicherheitseinrichtung. Der echte
  Notaus bleibt der Netzschalter.
- Das Einrichtungs-WLAN ist offen (ohne Passwort), damit die Einrichtung
  einfach bleibt. Es ist nur offen, solange die Einrichtung läuft.
- Der Netzscan durchsucht nur das eigene /24-Netz, also die letzten drei
  Ziffern der IP-Adresse. Das passt für fast alle Heimnetze.
- **Farben:** Rot und Blau sind in `Board21.h` gegenüber Elecrows Beispiel
  getauscht, sonst erscheint Rot als Blau und Blau als Orange.
- Getestet auf dem Display: Start, WLAN-Einrichtung, Druckerauswahl mit zwei
  Druckern, Menü, Mesh-Karte, Farben und Drehgeber (ESP32-Kern 3.3.13, mit QR-Code).
  Kompiliert auch ohne QR-Code. Am Drucker geprüft: Werkzeugwechsel. Die
  Kamera ist bisher nur mit einer nachgestellten Webcam geprüft. Noch nicht
  am Drucker geprüft sind die übrigen Befehle (Heizen, Homing, Bewegen, Druckstart, Not-Aus usw.).

## Dateien

| Datei | Inhalt |
|---|---|
| `KlipperKnob.ino` | Start, Drehgeber, Knopf, Touch |
| `config.h` | Deine Einstellungen |
| `Board21.h` | Display-Hardware (Pins und Timing aus Elecrows Beispiel, Rot/Blau getauscht) |
| `Rotate.h` | Bild um beliebige Winkel drehen |
| `Moonraker.cpp/.h` | WLAN, Moonraker-API und Druckersuche in eigenem Task |
| `WifiSetup.cpp/.h` | Einrichtungs-WLAN mit Webseite |
| `WifiUpdate.cpp/.h` | Firmware-Update über WLAN mit Webseite |
| `UpdateMark.h` | Kennung, an der das Display seine eigene Firmware erkennt |
| `Ui.cpp/.h` | Bildschirme und Menülogik (LVGL 9) |
| `Tools.h` | Werkzeuge erkennen und wechseln |
| `Camera.cpp/.h` | Webcam-Bilder laden und entpacken, in eigenem Task |
| `CameraView.h` | Kamerabild zuschneiden, zoomen und drehen |
| `HttpDate.h` | Uhrzeit aus Moonrakers Antwort lesen |
| `Themes.h` | Themen: Farben, Formen, Hintergrund |
| `Background.h` | Hintergrundbilder berechnen |
| `Leds.h` | Gehäuselicht: Farbe, Strombegrenzung, Übergänge |
| `Layers.h` | Aktuelle Schicht bestimmen |
| `PiStats.h` | Temperatur, Auslastung, Speicher und Spannung des Raspberry Pi |
| `BedMesh.h` | Bed Mesh lesen und als Farbkarte zeichnen |
| `Icons.h` | Sonne, Ventilator und Thermometer als Grafik (die Schrift hat diese Symbole nicht) |
