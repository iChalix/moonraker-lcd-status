# KlipperTablet

Touch-Bedienung für Klipper auf dem Elecrow CrowPanel 7.0" Basic (`DIS08070H`, Platine
V3.0, ESP32-S3, 800 × 480). Spricht über WLAN direkt mit Moonraker, auf dem Drucker
wird nichts installiert. Gehäuse: [`klipper_tablet`](../../klipper_tablet).

## Was es kann

| Seite | Inhalt |
|---|---|
| Status | Druck mit Vorschaubild, Fortschritt, Restzeit, Schicht und gedruckter Höhe; Temperaturen, Tempo, Fluss und Z-Offset zum Antippen; Pause und Abbrechen. Ohne Druck: Temperaturen, Uhr, Werkzeuge, Vorheizen, Homing |
| Achsen | Homing, Bewegen in Schritten von 0,1 bis 50 mm, Z-Tilt, Quad Gantry Level |
| Heizen | Hotend, Bett, Lüfter, Filament laden und entladen |
| Dateien | neueste Druckdateien mit Vorschaubild, Start mit Rückfrage |
| Mehr | Thema, Bild (Helligkeit, Kontrast, Farbstärke), Statuslicht, Bild aus, Schlafmodus, LED-Test, Bed Mesh, WLAN, Neustarts |

Der Druckername oben links öffnet die Druckerauswahl. Not-Aus ist auf jeder Seite
erreichbar und fragt einmal nach. Während eines Drucks sind Bewegungen, Dateien und
Neustarts gesperrt.

Nach fünf Minuten ohne Berührung geht das Bild aus (einstellbar), das Statuslicht
läuft weiter. Die erste Berührung weckt nur und löst nichts aus.

Ruht der Drucker, folgt eine Minute später der Schlafmodus: WLAN, Bildausgabe und
Statuslicht sind aus, eine Berührung startet das Tablet neu. Bei Druck, Pause, Heizen
oder Klipper-Fehler bleibt es wach. Abschaltbar unter „Mehr“. Einen Druck, der im Schlaf
am Rechner gestartet wird, bemerkt das Tablet erst nach dem Wecken. Echter Deep Sleep geht
nicht, weil der Interrupt des Touch-Chips nicht am ESP32 liegt.

Der Ausknopf oben rechts schickt das Tablet sofort in den Schlafmodus, auf Rückfrage auch
während eines Drucks. Der Druck läuft dabei weiter.

An einer Powerbank: Im Schlafmodus fließt so wenig Strom, dass viele nach etwa einer Minute
abschalten. Geweckt wird dann mit dem Knopf der Powerbank. Kurze Stromstöße von 2 s alle
10 s (beide Kerne und Funkteil) haben im Versuch nicht gereicht, um sie wach zu halten.

## Kamera

Ist in Moonraker eine Webcam eingetragen, erscheint auf der Statusseite der Knopf
„Kamera“, auch während eines Drucks. Er zeigt das ganze Bild, beim Druck mit dem
Fortschritt. Antippen schließt die Ansicht, nach einer Minute ohne Berührung schließt sie
sich selbst (`CAMERA_TIMEOUT_MS`). Geladen wird nur, solange sie offen ist. Not-Aus bleibt
erreichbar.

Es sind Einzelbilder, kein flüssiges Video: gemessen gut 3 Bilder pro Sekunde bei 640×480
und 1 Bild pro Sekunde bei 1280×720. Voraussetzungen und Grenzen sind dieselben wie
beim [KlipperKnob](../KlipperKnob/README.md): eine Adresse für Einzelbilder
(`snapshot_url`) per `http`, JPEG bis 1280×960. Bisher nur mit nachgestellter Webcam
geprüft.

## Bauen und aufspielen

Arduino IDE mit `esp32` 3.x, Bibliotheken wie beim
[KlipperKnob](../KlipperKnob/README.md#1-arduino-ide-einrichten). Board-Einstellungen:

| Einstellung | Wert |
|---|---|
| Board | ESP32S3 Dev Module |
| Flash Size | 4MB |
| PSRAM | OPI PSRAM |
| Partition Scheme | Huge APP (3MB No OTA/1MB SPIFFS) |
| USB CDC On Boot | Disabled |

Netzwerk, Druckersuche und Themen sind Verweise (Symlinks) auf die Dateien in
`../KlipperKnob`, den Ordner also nicht einzeln kopieren. Unter Windows braucht Git dafür
`core.symlinks=true`.

Beim ersten Start öffnet das Display das WLAN `KlipperTablet-XXXX` und zeigt einen
QR-Code dazu. Vorgaben stehen in [`config.h`](config.h).

## Statuslicht

16 LEDs WS2812B hinter 8 Segmenten, Daten an J7 Pin 1 (`GPIO38`) über 220 bis 470 Ω.
Bedeutung der Farben und Verkabelung stehen in der
[README des Gehäuses](../../klipper_tablet/README.md). Leuchten die Segmente nach dem
Einbau in falscher Reihenfolge, `LED_SEGMENTS` in `config.h` anpassen.

Beim Drucken steht jedes Segment für 12,5 % Fortschritt, zu Beginn leuchtet also nur das
erste, und das schwach. Ob die LEDs in Ordnung sind, zeigt „Mehr → Funktionstest LEDs“:
erst alle rot, grün, blau und weiß, dann jedes Segment einzeln. Das geht auch während eines
Drucks. Nach zwei Minuten ohne Berührung endet der Test von selbst (`LED_TEST_MS`).
