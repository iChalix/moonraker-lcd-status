# Moonraker LCD Status

Statusanzeige für Klipper-Drucker auf einem Text-LCD: Ein Dienst liest den Drucker
über **Moonraker**, ein **Arduino Uno/Nano** zeigt ihn auf einem **20×4**- oder
**16×2-LCD** an. Mit einem **Drehgeber** lässt sich durch Seiten blättern und ein
Menü bedienen.

```
+--------------------+   +--------------------+
|Benchy_0.2mm_PLA_BLV|   |drucker       bereit|
|██████▏░░░░░░░░  42%|   |Hotend         24.1°|
|T235/235°    B60/60°|   |Bett           22.4°|
|S 84/200  Ende 14:41|   |Di 24.11.      14:00|
+--------------------+   +--------------------+
```

- Funktioniert mit jedem Klipper-Drucker: Extruder, Bett, Kammer und Sensoren
  werden ermittelt, nichts ist auf ein Modell festgelegt.
- Alles Sichtbare entsteht im Dienst. Für neue Seiten, Texte oder Menüpunkte muss
  der Arduino nicht neu geflasht werden.
- Keine Arduino-Zusatzbibliotheken für die Text-LCDs.

## Übersicht

| Gerät | Dienst auf dem Pi | Firmware | Gehäuse | Anleitung |
|---|---|---|---|---|
| Text-LCD am USB (Arduino Uno/Nano) | ja | [`arduino/MoonrakerLcdStatus`](arduino/MoonrakerLcdStatus) | [Nutprofil oder Tisch](#gehäuse), [i3 Mega](#gehäuse-für-den-anycubic-i3-mega) | [Hardware](#hardware), [Sketch](#sketch-aufspielen), [Installation](#installation-auf-dem-pi) |
| Text-LCD über WLAN (ESP8266) | ja | [`arduino/MoonrakerLcdWifi`](arduino/MoonrakerLcdWifi) | [Nutprofil oder Tisch, Deckel für den D1](#mit-wemos-d1-mini-pro-statt-nano) | [Netzwerk-Display](#netzwerk-display-esp8266) |
| BLE-USB-Brücke für den Nano (ESP32-S3) | ja | [`firmware/ble-usb-bridge`](firmware/ble-usb-bridge) | [`cad/ble_bruecke`](cad/ble_bruecke) | [eigene README](firmware/ble-usb-bridge/README.md) |
| KlipperKnob, rundes Farbdisplay mit Drehknopf | nein | [`arduino/KlipperKnob`](arduino/KlipperKnob) | [`cad/knob_reaktor`](cad/knob_reaktor) | [eigene README](arduino/KlipperKnob/README.md) |
| Klipper-Tablet, 7 Zoll (Entwurf) | nein | [`arduino/KlipperTablet`](arduino/KlipperTablet) | [`klipper_tablet`](klipper_tablet) | [eigene README](klipper_tablet/README.md) |

Der Dienst liegt in [`moonraker_lcd/`](moonraker_lcd), seine Beispielkonfiguration
in [`config/`](config), die Beschreibung des Protokolls in [`docs/`](docs).
Änderungen stehen im [Changelog](CHANGELOG.md).

## Hardware

| Teil | Anschluss | Uno/Nano |
|---|---|---|
| LCD (HD44780 mit I2C-Adapter PCF8574) | GND / VCC | GND / 5V |
| | SDA / SCL | A4 / A5 |
| Drehgeber (z. B. KY-040, HW-040), optional | GND / + | GND / 5V |
| | CLK / DT | D2 / D3 |
| | SW | D4 |

Das LCD nicht direkt an die GPIO-Pins des Raspberry Pi hängen: Der Adapter zieht
SDA/SCL auf 5 V, die Pins vertragen 3,3 V. Den Kontrast stellt das Poti auf dem
Adapter ein – bleibt das Display leer oder zeigt nur Kästchen, zuerst dort drehen.

### Gehäuse

In [`cad/`](cad) liegt ein Gehäuse zum Drucken für ein 20×4-LCD mit I2C-Adapter,
einen Drehgeber HW-040/KY-040 und einen Arduino Nano. Es wird mit einem Halter an
ein **3030- oder 2020-Nutprofil** geschraubt, das Display ist 20° nach oben
geneigt. Außenmaß etwa 161 × 69 × 37 mm.

| Datei | Anzahl | Hinweis |
|---|---|---|
| [`gehaeuse.stl`](cad/gehaeuse.stl) | 1 | Front liegt auf dem Druckbett |
| [`deckel.stl`](cad/deckel.stl) | 1 | mit Halter für den Nano |
| [`klemmbuegel.stl`](cad/klemmbuegel.stl) | 1 | hält den Drehgeber |
| [`nano_klemme.stl`](cad/nano_klemme.stl) | 1 | hält den Nano |
| [`halter_3030.stl`](cad/halter_3030.stl) oder [`halter_2020.stl`](cad/halter_2020.stl) | 1 | passend zum Profil |
| [`nutenstein_3030.stl`](cad/nutenstein_3030.stl) oder [`nutenstein_2020.stl`](cad/nutenstein_2020.stl) | 2 | Dreh-Nutenstein statt Hammermutter |

Die STLs sind schon fürs Druckbett ausgerichtet und brauchen keine Stützen. PLA
reicht, solange der Drucker offen ist; in einem warmen Bauraum besser PETG.
Nutensteine mit 100 % Infill, den Halter mit 4 Wänden drucken. Der Halter für 2020
ragt hinten 10 mm unter das Profil, damit er genauso stabil ist wie der für 3030.

Material: 8 M3-Gewindeeinsätze (Loch 4,0 mm), 4× M3×6 (Display), 4× M3×8
(Klemmbügel, Halter), 4× M3×8 seitlich in den Deckel, 1× M3×30 (Nano-Klemme). Für das Profil 2× M5×12
(3030) bzw. 2× M4×10 (2020) in die gedruckten Nutensteine; statt der Nutensteine
gehen auch passende Hammermuttern, bei 2020 mit M5×10. Die Löcher im Halter sind bei
beiden Profilen für M5 (5,5 mm), M4 passt also ebenso. Für den Führungshals der Hammermuttern hat der Halter an beiden
Schrauben eine Aussparung im Führungssteg (14 mm lang bei 2020, 16 mm bei 3030; für
längere Muttern `HNUT_LEN` im Skript erhöhen).

Zusammenbau:

1. Gewindeeinsätze in die 4 Display-Dome, die 2 Dome neben dem Drehgeber und die 2
   Löcher im Halter einschmelzen.
2. Halter mit den Nutensteinen an das Profil schrauben. Die Seite der Nutensteine
   mit der Rille zeigt zum Schraubenkopf; beim Festziehen drehen sie sich quer.
3. 2× M3×8 mit Zylinder- oder Linsenkopf (Kopf höchstens 6 mm) in den Halter
   drehen, aber nicht ganz: Unter dem Kopf bleiben etwa 2,6 mm Luft, gerade so
   viel, dass der Deckel stramm darunter rutscht.
4. Den Nano von vorne in die Halter des Deckels schieben, USB-Buchse unten, bis er
   am Deckel anliegt; rechts führt eine Leiste die USB-Buchse. Die Nano-Klemme von
   vorne an die Unterkante der Platine legen und mit M3×30 von außen durch den
   Deckel anziehen, bis der Nano fest sitzt.
5. Display auf die Dome schrauben, Drehgeber in den Rahmen an der Front setzen und
   mit dem Klemmbügel halten. Verkabeln.
6. Gehäuse über den Deckel stecken und seitlich verschrauben.
7. Das fertige Gehäuse mit den Schlüssellöchern im Deckel über die beiden
   Schraubenköpfe setzen und 7,5 mm nach unten schieben, bis es hängt. USB-Kabel
   von unten einstecken. Zum Abnehmen wieder nach oben schieben.

Die Teile entstehen aus dem Skript [`cad/lcd_gehaeuse.py`](cad/lcd_gehaeuse.py).
Alle Maße stehen oben im Skript; für andere Bauteile die Werte anpassen und neu
erzeugen, ohne Oberfläche mit

```
freecadcmd cad/lcd_gehaeuse.py
```

(macOS: `/Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd`) oder in der
Python-Konsole von FreeCAD mit

```
p = "/pfad/zu/cad/lcd_gehaeuse.py"
exec(open(p).read(), {"__file__": p, "__name__": "__main__"})
```

Dabei werden STL, STEP und die FreeCAD-Datei im Ordner `cad/` neu geschrieben.
`lcd_gehaeuse_mit_bauteilen.step` zeigt den Zusammenbau am 3030-Profil samt
Nutensteinen und Platzhaltern für Display, Drehgeber und Nano. Die FreeCAD-Datei
enthält zusätzlich die 2020-Variante (Halter, Nutensteine, Profil) als
ausgeblendete Gruppe `Variante_2020`.

#### Andere Optik: Modern, Sci-Fi und Konsole

Dasselbe Gehäuse gibt es in drei weiteren Formen. Innen ist alles gleich (Bauteile,
Halter, Material, Zusammenbau wie oben), nur die Außenseite unterscheidet sich.
Jeder Ordner enthält alle Teile zum Drucken.

| Variante | Ordner | Skript | Aussehen |
|---|---|---|---|
| Modern | [`cad/modern/`](cad/modern) | [`lcd_gehaeuse_modern.py`](cad/lcd_gehaeuse_modern.py) | große Eckradien, rund auslaufende Front- und Deckelkante, Fenster mit runden Ecken, Zierring um den Drehgeber |
| Sci-Fi | [`cad/scifi/`](cad/scifi) | [`lcd_gehaeuse_scifi.py`](cad/lcd_gehaeuse_scifi.py) | kantig mit großen 45°-Schrägen oben rechts und unten links, Fasen, achteckiges Fenster, Zierrillen, dazu ein Sechskant-Knopf ([`knopf.stl`](cad/scifi/knopf.stl)) |
| Konsole | [`cad/konsole/`](cad/konsole) | [`lcd_gehaeuse_konsole.py`](cad/lcd_gehaeuse_konsole.py) | angelehnt an die Bedienfelder aus Star Trek (LCARS): Balken mit großen Bögen oben und unten links, Tasten-Felder, Ring um den Drehgeber, dazu ein runder Knopf ([`knopf.stl`](cad/konsole/knopf.stl)) |

Alle Rundungen, Schrägen und Rillen laufen zum Druckbett hin unter 45° aus, die
Front druckt also weiterhin ohne Stützen. Bei der Sci-Fi-Variante sitzen die
seitlichen Deckelschrauben links auf 22 und 49 mm, rechts auf 15 und 40 mm Höhe,
bei der Konsole links auf 18 und 49 mm. Die Felder der Konsole sind als Rillen
umrissen; wer die typischen Farben möchte, malt sie nach dem Druck aus.

Beide Knöpfe passen auf eine 6-mm-D-Achse, wie sie der HW-040 hat: 16 mm ab
Drehgebergehäuse, davon 7 mm Gewinde und 9 mm Achse, deren obere 6 mm abgeflacht
sind. Für andere Drehgeber die Werte (`SHAFT_LEN`, `D_LEN`) und den Sitz
(`KNOB_FIT`) oben im Skript anpassen. Den Knopf mit der
Oberseite auf das Bett legen. Eine Mutter auf dem Gewinde des Drehgebers ist nicht
nötig und hätte unter dem Knopf auch keinen Platz.

#### Mit Wemos D1 Mini Pro statt Nano

Für das [Netzwerk-Display](#netzwerk-display-esp8266) gibt es in jedem der vier
Ordner einen eigenen Deckel. Gehäuse, Halter und Klemmbügel bleiben gleich; statt
`deckel.stl` und `nano_klemme.stl` druckt man:

| Datei | Anzahl | Hinweis |
|---|---|---|
| `deckel_d1.stl` | 1 | Deckel mit Haltern für den D1 Mini Pro und den Pegelwandler |
| `d1_rahmen.stl` | 1 | hält den D1 von vorne, mit der Vorderseite auf das Bett |
| `pegelwandler_klemme.stl` | 1 | Klemmsteg für den Pegelwandler, mit der Vorderseite auf das Bett |

Der D1 liegt im rechten Fach flach am Deckel: Bauteilseite zum Deckel, USB unten,
die Stiftleisten zeigen nach vorne. Er wird zwischen zwei Pfosten auf schmale
Auflagen an den Längskanten gelegt. Dann den Rahmen mit seinen zwei Zungen rechts
in die Taschen des Pfostens schieben und links mit 2× M3×8 festschrauben. Der
Rahmen fasst die Platine nur oben und unten außerhalb der Stiftleisten. Die
Dupont-Stecker gehen also frei auf die Stifte, und beim Einstecken des USB-Kabels
drückt die Platine gegen den oberen Anschlag.

Der Pegelwandler (15 × 13 mm, BSS138 mit 4 Kanälen) sitzt links neben dem Display,
nah am I2C-Stecker des LCD. Seine Ecken kommen in die Taschen zweier Pfosten am
Deckel. Die Bauteilseite zeigt zum Deckel, die Stiftleisten LV und HV liegen
waagerecht und zeigen nach vorne. Ein Klemmsteg zwischen den beiden Leisten hält
ihn: links mit der Zunge in den Pfosten schieben, rechts mit 1× M3×8 festschrauben.
Hinter dem Display ist Platz für die Kabelabzweiger.

Alle drei Schrauben gehen in M3-Gewindeeinsätze (Loch 4,0 mm) in den Pfosten des
Deckels. Die Einsätze vor dem Einbau von vorne einschmelzen.

Das Bodenloch für den USB-Stecker ist seit dieser Version nach links verbreitert,
weil die Buchse beim D1 fast mittig sitzt. Nano und D1 passen beide. Bei einem
älteren gedruckten Gehäuse genügt es, das Loch etwa 7 mm nach links aufzufeilen.

Maße laut Fotos: Platine 34,2 × 25,6 × 1,2 mm, USB-Mitte 13,1 mm von der Kante mit
RST…3V3. Weicht der eigene D1 ab, die mit `MESSEN` markierten Werte `D1_…` oben im
Skript anpassen. Die Keramikantenne sitzt oben im Gehäuse hinter dem Kunststoffdeckel;
dahinter verläuft allerdings das Aluprofil. Ist der Empfang schwach, eine externe
Antenne am U.FL-Anschluss nutzen (beim Pro muss dafür die Antennenbrücke
umgelötet werden).

#### Tischhalter

Wer das Display nicht am Drucker, sondern auf dem Tisch haben will (etwa das
Netzwerk-Display), druckt [`tischhalter.stl`](cad/tischhalter.stl). Er passt zu allen
vier Gehäuseformen, mit Nano- und mit D1-Deckel. Das Gehäuse hängt daran wie am
Profilhalter: zwei M3-Gewindeeinsätze in die Anlageplatte einschmelzen und 2× M3×8
(Kopf höchstens 6 mm) so weit eindrehen, dass unter dem Kopf etwa 2,6 mm Luft
bleiben. Dann das Gehäuse mit den Schlüssellöchern einhängen.

Das Display steht 20° nach hinten geneigt. Die Unterkante sitzt 40 mm über dem Tisch,
damit der USB-Stecker unten Platz hat. Der Halter ist 60 × 64 × 101 mm groß und wird
so gedruckt, wie er steht, ohne Stützen. Neigung und Höhe lassen sich im Skript
ändern (`TABLE_TILT`, `TABLE_CLEAR`). Kleine Gummifüße unter der Fußplatte
verhindern das Rutschen beim Drehen.

### Gehäuse für den Anycubic i3 Mega

Für einen auf Klipper umgebauten **Anycubic i3 Mega** liegt in
[`cad/i3mega/`](cad/i3mega) ein Gehäuse, das statt des Werksdisplays auf die
schräge Front des Druckers kommt. Darin sitzen LCD 2004 mit I2C-Adapter,
Drehgeber HW-040, Arduino Nano **und der Raspberry Pi 3B+**. Die Rückwand hält
mit 11 Neodym-Magneten (12 × 4 mm) am Stahlblech.

Das Gehäuse ist ein Keil: Die Rückwand liegt auf der um 33° geneigten
Druckerfront, die Front ist nur 20° geneigt und die Oberseite waagerecht, damit
das Druckbett darüber fahren kann. Außenmaß 252 × 65 mm, unten steht es 31 mm
vor. Ethernet und zwei USB-Buchsen des Pi liegen in der linken Wand, das Kabel
des Netzteils geht oben links hinaus.

| Datei | Anzahl | Hinweis |
|---|---|---|
| [`gehaeuse.stl`](cad/i3mega/gehaeuse.stl) | 1 | Front liegt auf dem Druckbett |
| [`rueckwand.stl`](cad/i3mega/rueckwand.stl) | 1 | Blechseite liegt auf dem Druckbett |
| [`klemmbuegel.stl`](cad/i3mega/klemmbuegel.stl) | 1 | hält den Drehgeber |
| [`nano_klemme.stl`](cad/i3mega/nano_klemme.stl) | 1 | hält den Nano |

Gehäuse und Rückwand sind je 252 mm breit; sie brauchen ein Druckbett von
mindestens 255 mm Kantenlänge und passen damit nicht auf das 210-mm-Bett des
i3 Mega selbst. Stützen sind nicht nötig.

Material: 10 M3-Gewindeeinsätze (Loch 4,0 mm), 4× M3×6 (Display), 2× M3×8
(Klemmbügel), 4× M3×6 (Pi), 2× M3×6 seitlich rechts, 2× M3×8 Senkkopf von oben,
1× M3×25 Senkkopf (Nano-Klemme), 11 Magnete 12 × 4 mm. Ein kurzes USB-Kabel mit
Mini-USB-Winkelstecker (Nano an Pi) und ein USB-Netzteil mit
Micro-USB-Winkelstecker.

Zusammenbau:

1. Die Löcher im Pi auf 3,2 mm aufbohren. Gewindeeinsätze in die 4 Display-Dome
   und die 2 Dome neben dem Drehgeber im Gehäuse sowie in die 4 Pi-Dome der
   Rückwand einschmelzen.
2. Magnete in die Taschen der Rückwand drücken, bei Bedarf mit einem Tropfen
   Sekundenkleber.
3. Pi auf die Rückwand schrauben, die Buchsen zeigen nach links. Den Nano von
   vorne in seinen Halter schieben und mit der Nano-Klemme und M3×25 von der
   Blechseite festziehen. Den Winkelstecker von unten aufstecken, das Kabel zum
   Pi legen.
4. Display auf die Dome schrauben, Drehgeber in den Rahmen setzen und mit dem
   Klemmbügel halten. Verkabeln.
5. Die Rückwand waagerecht von hinten in das Gehäuse schieben; die Zungen der
   Rückwand füllen die Schlitze hinter den Buchsen. Rechts 2× M3×6 seitlich, oben
   2× M3×8 Senkkopf eindrehen.
6. Das Gehäuse an die Druckerfront setzen. Danach das Bett vorsichtig ganz nach
   vorne fahren und prüfen, dass es frei läuft: Laut Modell bleiben etwa 3 mm.

Vor dem Druck nachmessen und oben im Skript anpassen: die Druckerfront
(`SLOPE_LEN`, `SLOPE_RUN`, `BED_GAP`, `BED_OVER`) und die Winkelstecker
(`NANO_PLUG`, `PWR_PLUG`). Erzeugt wird alles mit
[`cad/i3mega_gehaeuse.py`](cad/i3mega_gehaeuse.py), genauso wie oben
beschrieben; die Dateien landen in `cad/i3mega/`.

### Halter für den USB-Hub Acer ODK350

Anstelle eines einfachen Hubs (siehe
[unten](#nicht-an-denselben-einfachen-hub-wie-eine-klipper-mcu)) kann der Acer
ODK350 dienen (4 × USB-A, Genesys Logic). Für ihn gibt es in
[`cad/usb_hub/`](cad/usb_hub) einen Halter. Er lässt sich auf eine Platte
schrauben, etwa die Holz-Rückwand des BLV-Cube, oder an ein 2020- bzw.
3030-Profil, senkrecht oder waagerecht.

| Datei | Teil |
|---|---|
| `usb_hub_halter.stl` | Halter, mit der Wandseite nach unten drucken, ohne Stützen |
| `usb_hub_halter_mit_hub.step` | Halter mit Hub, Steckern und Kabel zur Kontrolle |
| `usb_hub_versatz_3030.stl` | Versatzschiene für 3030, siehe unten (nur bei Bedarf) |

Der Hub liegt flach auf, das Kabel zeigt nach unten und der Stromanschluss nach
oben. Die Buchsen zeigen wahlweise nach links (Logo vorn) oder nach rechts (Hub
umgedreht, Logo zur Wand). Der Halter ist dafür symmetrisch, die Schienen sind
auf beiden Seiten bei den Steckern unterbrochen. So geht's:

1. Den Halter anschrauben. Alle Köpfe liegen versenkt und später unter dem Hub.
   Es werden immer nur zwei Löcher gebraucht:

   | Untergrund | Löcher | Schrauben |
   |---|---|---|
   | Platte (Holz, MDF) | die zwei kleinen, oben und unten (Senkung 90°) | Senkkopf-Holzschraube 3,5 × 10 mm, greift 5,8 mm ins Holz (mit 12 mm: 7,8 mm) |
   | Profil senkrecht | die zwei großen auf der Mittellinie, 30 mm Abstand (flache Senkbohrung) | M5-Linsenkopf (ISO 7380) mit M5-Hammermutter |
   | Profil waagerecht | die zwei großen nebeneinander in der Mitte, 18 mm Abstand | wie senkrecht |

   Die Platte ist 4,5 mm dick, damit die Linsenköpfe ganz darin verschwinden.
   M5-Länge: 6 mm bei 2020, 8 oder 10 mm bei 3030. Eine 8-mm-Schraube stößt beim
   2020 auf den Grund der Nut.
2. Das Kabel von vorn in den Schlitz im Anschlag legen. Den Hub von oben zwischen
   die Schienen schieben, bis er auf dem Anschlag steht.
3. Das Kabel darunter in den Clip drücken. Er dient als Zugentlastung.

Zum Herausnehmen den Hub einfach nach oben ziehen. Die Buchsen und der Stromanschluss
bleiben frei, die LED sieht man durch ein Fenster in der Schiene. Der Halter
misst 36 × 125 × 19 mm. Gemessen sind der Hub (106 × 31 × 10 mm), das Kabel
(4,4 mm) und die Lage der Buchsen (14,6 mm vom Stromende bis zur ersten, 22,1 mm
vom Kabelende bis zur letzten). Alles lässt sich oben in
[`cad/usb_hub_halter.py`](cad/usb_hub_halter.py) anpassen, genauso wie die
Schrauben (`WOOD_*`, `BOLT_*`).

#### Versatzschiene für 3030-Profil

Soll der Hub nicht auf dem Profil sitzen, sondern daneben, kommt zwischen Halter
und Profil die Versatzschiene (`usb_hub_versatz_3030.stl`, 118 × 36 × 7 mm, mit
der glatten Vorderseite nach unten drucken, ohne Stützen).
`usb_hub_versatz_3030_montage.step` zeigt beide Lagen. Die Schiene hat zwei
Langlöcher, so lässt sich der Abstand beim Einbau einstellen:

| Profil | Schiene | Halter an der Schiene | Abstand Halter–Profil |
|---|---|---|---|
| senkrecht | waagerecht, Halter links oder rechts (Schiene drehen) | Lochpaar nebeneinander (18 mm) | 0 bis 60 mm |
| waagerecht | senkrecht, Halter hängt unter dem Profil | Lochpaar auf der Mittellinie (30 mm) | 0 bis 21 mm |

1. Die Schiene mit 2× M5×14-Linsenkopf in Hammermuttern ans Profil schrauben, die
   beiden Schrauben sitzen in derselben Nut. Die gedruckten Dreh-Nutensteine
   (`cad/nutenstein_3030.stl`) gehen ebenso. Den Abstand einstellen, festziehen.
2. Den Halter mit 2× M5×8-Linsenkopf an die Schiene schrauben, Muttern braucht
   es nicht: Die Löcher haben ein gedrucktes M5-Gewinde (mit 0,15 mm Spiel und
   einer Fase am Eingang). Die Köpfe liegen versenkt im Halter.
3. Den Hub einschieben wie oben.

Die M5×8 greift 6,5 mm ins Gewinde und endet knapp vor der Rückseite, die M5×14
ragt 7 mm in die Profilnut (9 mm tief). Geht das Gewinde zu streng, `THREAD_CLEAR`
im Skript erhöhen. Mit `BAR_THREAD = False` bekommt die Schiene stattdessen
Kernlöcher (4,2 mm), in die die Schraube ihr Gewinde selbst schneidet, mit
`BAR_NUTS = True` Taschen für M5-Sechskantmuttern.

### Gehäuse für die BLE-USB-Brücke

Für den ESP32-S3 der [BLE-USB-Brücke](#bluetooth-über-die-ble-usb-brücke-esp32-s3)
mit einer USB-A-Einbaubuchse liegt ein Gehäuse in
[`cad/ble_bruecke/`](cad/ble_bruecke). Bau und Verdrahtung stehen in
[firmware/ble-usb-bridge/README.md](firmware/ble-usb-bridge/README.md#gehäuse).

## Sketch aufspielen

[`arduino/MoonrakerLcdStatus`](arduino/MoonrakerLcdStatus/MoonrakerLcdStatus.ino)
in der Arduino-IDE öffnen und hochladen. Für ein 16×2-Display vorher oben
`LCD_COLS 16` und `LCD_ROWS 2` setzen. Bei Nano-Nachbauten meldet die IDE beim
Hochladen oft einen Synchronisationsfehler; dann unter *Werkzeuge → Prozessor*
„ATmega328P (Old Bootloader)“ wählen.

Danach steht „Moonraker LCD“ und „waiting for host“ auf dem Display. Die
I2C-Adresse sucht der Sketch selbst.

Steckt der Nano an der BLE-USB-Brücke, lädt
`~/moonraker-lcd-env/bin/python -m moonraker_lcd flash DATEI.hex` die in der IDE
exportierte HEX-Datei über Bluetooth hoch (Dienst vorher stoppen, Details in
[firmware/ble-usb-bridge/README.md](firmware/ble-usb-bridge/README.md#sketch-über-die-brücke-hochladen)).

## Installation auf dem Pi

```bash
git clone https://github.com/iChalix/moonraker-lcd-status.git ~/moonraker-lcd-status
cd ~/moonraker-lcd-status
./install.sh
```

Dann in `~/printer_data/config/moonraker-lcd.conf` unter `[serial]` den Port
eintragen. Geraten wird er absichtlich nicht, denn an einem Drucker hängen auch
Klipper-MCUs und andere Arduinos.

```bash
cd ~/moonraker-lcd-status
~/moonraker-lcd-env/bin/python -m moonraker_lcd ports
~/moonraker-lcd-env/bin/python -m moonraker_lcd identify
sudo systemctl start moonraker-lcd
```

`identify` zeigt, ob am eingetragenen Port wirklich der Display-Arduino hängt.
Läuft der Dienst schon, belegt er den Port – vorher
`sudo systemctl stop moonraker-lcd`.

### Zwei CH340-Arduinos am selben Pi

CH340-Nachbauten haben keine Seriennummer und bekommen unter `/dev/serial/by-id/`
alle **denselben Namen**; sichtbar bleibt nur einer. Dann für **beide** Geräte den
Pfad unter `/dev/serial/by-path/` verwenden und jeden an seiner USB-Buchse lassen:

```bash
ls -l /dev/serial/by-path/
```

Den schon vorhandenen Dienst umstellen, **bevor** der zweite Arduino angesteckt
wird. Gibt es zwei Einträge für dieselbe Buchse (`usb-` und `usbv2-`), den mit
`usb-` nehmen.

Dieser Dienst schreibt nichts außer der Frage nach der Kennung, bis sich der
richtige Arduino gemeldet hat. Andere Programme prüfen das nicht.

### Nicht an denselben einfachen Hub wie eine Klipper-MCU

Einfache USB-Hubs (z. B. Terminus FE1.1s, oft als Aufsteckplatine) haben für alle
12-Mbit/s-Geräte nur **einen** gemeinsamen Übersetzer. Hängt ein CH340 dort,
stören seine USB-Fehler (`-71`, `-32` im `dmesg`) auch eine Klipper-MCU am selben
Hub - bis zu „Lost communication with MCU“ und dem Abbruch des Drucks. Klipper-MCUs
deshalb direkt an den Pi oder an einen eigenen Hub, die Display-Arduinos an den
einfachen Hub.

Antwortet der Arduino nicht mehr, versucht der Dienst es erst nach 3 s, dann nach
6, 12, 24 ... bis höchstens `[serial] reconnect_max` (60 s). Ist der Port ganz
verschwunden (abgesteckt), schaut er weiter alle 3 s nach, das kostet keinen
USB-Verkehr. Meldet sich der Arduino neu am USB an (wieder angesteckt), bricht
er die laufende Pause ab und verbindet sich sofort. Scheitert dieser erste
Versuch am frisch angesteckten Display (der CH340 meldet direkt nach dem
Anstecken oft -71), wiederholt er ihn nach 3 s, erst danach wächst die Pause.

Außerdem schont der Dienst den USB-Bus:

* Er öffnet den Port, ohne den Arduino neu zu starten: DTR bleibt beim
  Schließen stehen, so gibt es beim nächsten Öffnen keine Reset-Flanke. Nur das
  erste Öffnen nach dem Anstecken startet ihn neu, das setzt Linux selbst. Der
  Neustart löst am CH340 oft USB-Fehler aus. Wer ihn jedes Mal will:
  `[serial] avoid_reset = no`.
* Reißt die Verbindung **während eines Drucks** ab, versucht er es nicht weiter,
  bis der Druck vorbei ist oder der Arduino neu angesteckt wurde. Jeder Versuch an
  einem gestörten CH340 erzeugt neue Fehler, die eine Klipper-MCU am selben Hub
  treffen können. Das Display bleibt solange stehen, der Druck läuft weiter.

### Warnungen: USB-Störung und Unterspannung

Der Dienst fragt alle 5 s bei Klipper nach, wie viele Bytes jede MCU wiederholen
musste (`last_stats` in Moonraker). Steigt das im Mittel der letzten 5 Minuten
über `[warnings] retransmits` (50 Bytes je Minute) und hält das 2 Minuten an,
zeigt die Statusseite „USB-Störung zboard (80/min)“, die Beleuchtung bleibt an
und das Log meldet es. Das ist oft der Vorbote von „Lost communication with MCU“.

Ebenso warnt er bei **Unterspannung** des Pi („Unterspannung!“, noch 5 Minuten
nach dem letzten Mal). Die Spannung liest er aus dem Kernel
(`/sys/class/hwmon/*/in0_lcrit_alarm`, wenn Moonraker auf demselben Pi läuft) und
aus Moonraker (`machine.proc_stats`, `throttled_state`). Abschalten mit
`[warnings] undervoltage = no`, die USB-Warnung mit `retransmits = 0`.

Die Seite **Verbindungen** (`mcu` in `[display] pages`) zeigt die Werte je MCU,
dahinter die Antwortzeit; „!“ markiert eine MCU über der Grenze:

```
+--------------------+
|mcu        0/min 2ms|
|zboard     4/min 3ms|
|auxboard !80/min 4ms|
|cartographer   0/min|
+--------------------+
```

Die Systemseite zeigt rechts unten „Spannung ok“ oder „Unterspannung“.

## Netzwerk-Display (ESP8266)

Statt per USB kann das Display über WLAN laufen. Dann steuert ein ESP8266
(Wemos D1 Mini oder D1 Mini Pro) LCD und Drehgeber direkt, ein Nano ist nicht
nötig. Das Gehäuse muss nicht am Drucker hängen, und am Display lässt sich
auswählen, welcher Drucker gezeigt wird. Der ESP spricht mit dem Dienst dasselbe
Protokoll wie der Nano über USB.

```
moonraker-lcd (Pi A, listen://) ─┐
                                 ├─ WLAN ─ ESP8266 ─ LCD + Drehgeber
moonraker-lcd (Pi B, listen://) ─┘
```

**Verdrahtung** (Versorgung über den USB-Anschluss des ESP):

| Bauteil | Anschluss | D1 Mini (Pro) |
|---|---|---|
| LCD (PCF8574) | VCC / GND | 5V / G |
| | SDA | D2 (GPIO4) |
| | SCL | D1 (GPIO5) |
| Drehgeber | + / GND | **3V3** / G |
| | CLK | D5 (GPIO14) |
| | DT | D6 (GPIO12) |
| | SW | D7 (GPIO13) |
| Pegelwandler (optional) | LV | D0 (GPIO16, von der Firmware auf HIGH) |

Die I2C-Platine am LCD zieht SDA und SCL meist mit 4,7 kΩ auf 5 V, der ESP
verträgt offiziell nur 3,3 V. Sauber geht es auf eine von zwei Arten:

* **Pegelwandler** (z. B. BSS138, 2 Kanäle): LV1/LV2 an D2/D1, HV1/HV2 an
  SDA/SCL des LCD, HV an 5V, GND an G, LV an D0. D0 liefert die 3,3 V für die
  LV-Seite, so bleibt der 3V3-Pin frei für den Drehgeber.
* **Pullups umsetzen:** die beiden 4,7-kΩ-Widerstände der LCD-Platine (meist mit
  „472“ bedruckt) entfernen und je 4,7 kΩ von D2 und D1 nach 3V3 setzen.

Den Drehgeber an 3V3 anschließen, nicht an 5V: Seine Pullups hängen am Plus.
D3, D4 und D8 frei lassen, sie bestimmen beim Start den Bootmodus.

**ESP flashen:** Am einfachsten mit dem Skript; es braucht Podman oder Docker
und läuft auch auf Macs mit Apple Silicon ohne Rosetta:

```bash
scripts/esp.sh build d1_mini_pro    # bzw. d1_mini
scripts/esp.sh flash d1_mini_pro    # ESP per USB am Rechner
```

`build` übersetzt den Sketch in einem Linux-Container (beim ersten Mal werden
arduino-cli und der ESP8266-Core in das Volume `moonraker-lcd-esp` geladen),
`flash` schreibt ihn mit `esptool` auf den ESP. Findet es den USB-Port nicht
eindeutig, als dritten Wert angeben, z. B. `/dev/cu.usbserial-0001`.

Alternativ in der Arduino-IDE: ESP8266-Core über den Boardverwalter installieren
(URL `https://arduino.esp8266.com/stable/package_esp8266com_index.json`), Board
„LOLIN(WEMOS) D1 mini Pro“ bzw. „… D1 mini (clone)“ wählen und
[`arduino/MoonrakerLcdWifi`](arduino/MoonrakerLcdWifi/MoonrakerLcdWifi.ino)
hochladen. Auf Macs mit Apple Silicon braucht der Compiler dieses Cores Rosetta.
Zusatzbibliotheken sind nicht nötig. Meldungen zur Fehlersuche gibt der ESP über
USB mit 115200 Baud aus.

**WLAN einrichten:** Beim ersten Start zeigt das Display „WLAN einrichten“ und
den Namen des Einrichtungsnetzes `MoonrakerLCD-xxxxxx`. Mit dem Handy verbinden;
die Seite öffnet sich von selbst (sonst `http://192.168.4.1`). Netz wählen,
Passwort eingeben, speichern – der ESP startet neu. Später geht es über den
Eintrag „WLAN einrichten“ am Ende der Druckerauswahl wieder; ein Klick bricht ab.
Ein Klick während „WLAN verbinden“ öffnet die Einrichtung sofort, etwa nach
einem Wechsel des WLAN. Findet der ESP sein WLAN beim Start 30 s lang nicht, öffnet er das
Einrichtungsnetz ebenfalls und wechselt von selbst zurück, sobald das WLAN wieder
da ist.

**Auf den Pis:** in der Konfiguration des Dienstes

```ini
[serial]
port = listen://
```

Der Dienst wartet dann auf TCP-Port 7130 auf das Display und beantwortet
Suchanfragen auf UDP-Port 7131. Soll ein USB-Display am Drucker bleiben, das
Netzwerk-Display als zweite Instanz anlegen: `./install.sh --instance netz` und
in `moonraker-lcd-netz.conf` `port = listen://` eintragen.

**Bedienung:** Nach dem Start sucht der ESP alle paar Sekunden nach Diensten mit
`listen://` und zeigt sie mit ihrem Zustand:

```
Drucker waehlen
>Hypercube druckt 45%
 BLV-Cube      bereit
 WLAN einrichten
```

Drehen wählt, Klicken verbindet, langes Drücken sucht sofort neu. Ein Drucker
mit ausgeschaltetem Pi erscheint nicht; ist er schon mit einem anderen Display
verbunden, steht „belegt“ dahinter. Danach bedient man den Drucker wie gewohnt.
Im Hauptmenü steht zusätzlich „Drucker wechseln“; es führt zurück zur Auswahl.
Reißt die Verbindung ab (Drucker aus, WLAN weg), versucht der ESP es 15 s lang
neu und zeigt dann die Auswahl. Angezeigt wird `[display] name`, sonst der
Hostname.

Wird in der Auswahl 30 s lang nichts bedient, schaltet der ESP das Display
dunkel; die Suche läuft im Hintergrund weiter. Drehen oder Klicken macht es
wieder hell, ohne schon etwas auszuwählen, und nach weiteren 30 s ohne Bedienung
wird es wieder dunkel. Die Zeit steht im Sketch als `CHOOSER_DARK` (0 = immer
hell). Mit einem Drucker verbunden gilt das nicht, dort entscheidet der Dienst.

Die Suche ist ein UDP-Broadcast. ESP und Pis müssen deshalb im selben Netz
liegen; aus einem getrennten Gäste- oder IoT-WLAN findet der ESP die Drucker nicht.

## Rundes Display mit Drehknopf (KlipperKnob)

Für das **Elecrow CrowPanel 2.1"** (ESP32-S3, rundes 480×480-Display mit
Drehknopf) liegt in [`arduino/KlipperKnob`](arduino/KlipperKnob) eine eigene
Firmware. Anders als die Text-LCDs spricht sie **direkt mit Moonraker**: Der
Dienst aus diesem Projekt ist nicht nötig, `[serial]` und die übrige
Konfiguration gelten für sie nicht.

- **Druckerauswahl:** sucht die Drucker selbst im Netz und zeigt sie im Kreis,
  mit Zustand und Temperaturen.
- **Status:** Fortschrittsring, Datei, Restzeit, Hotend und Bett.
- **Menü:** Untermenüs wie beim Text-LCD, ebenfalls im Kreis. Es fehlen noch
  „Objekt abbrechen“, die Wahl zwischen mehreren Mesh-Profilen, das Tempo beim
  Bewegen und die Info-Seite.
- **WLAN:** wird wie beim Netzwerk-Display mit dem Handy eingerichtet.

Drehen wählt, Drücken öffnet, langes Drücken geht eine Ebene zurück und führt
von der Statusanzeige zur Druckerauswahl. Das Display muss auf Moonraker
zugreifen dürfen (`trusted_clients` oder API-Key).

Die Firmware braucht Zusatzbibliotheken und wird in der Arduino-IDE übersetzt.
Bibliotheken, Board-Einstellungen und Bedienung stehen in
[arduino/KlipperKnob/README.md](arduino/KlipperKnob/README.md).

Anzeige, Druckerauswahl und Menü sind auf dem Display erprobt, die
Druckerbefehle (Heizen, Homing, Druckstart, Not-Aus usw.) noch nicht am Drucker.

## Bluetooth über die BLE-USB-Brücke (ESP32-S3)

Statt am USB des Pi kann der Display-Nano per USB an einem ESP32-S3 stecken, der
per Bluetooth Low Energy mit dem Pi spricht. Am Pi hängt dann kein Kabel zum
Arduino, und ein zickender CH340 betrifft nur den S3. Ein S3 kann über einen Hub
auch Display- und NeoPixel-Nano zugleich bedienen; der Nano an Hub-Port 2
oder 4 ist dann Slot 2 (`port = ble://C3:5A:12:34:56:79/2`).

```ini
[serial]
port = ble://C3:5A:12:34:56:79
```

Firmware, Kopplung und Einrichtung am Pi stehen in
[firmware/ble-usb-bridge/README.md](firmware/ble-usb-bridge/README.md). Die
Adressen in Reichweite zeigt
`~/moonraker-lcd-env/bin/python -m moonraker_lcd ble-scan` im Projektordner.

## Bedienung

| Eingabe | Auf den Seiten | Im Menü |
|---|---|---|
| Drehen | nächste/vorige Seite | Auswahl bewegen, Wert ändern |
| Drücken | Menü öffnen | auswählen, Wert übernehmen |
| Lang drücken | zur ersten Seite | eine Ebene zurück, Wert verwerfen |

Im Menü stehen außerdem:

* **System ›** – ganz unten: „Klipper neu starten“ (`RESTART`, etwa nach einer
  Änderung an der `printer.cfg`), „Firmware-Neustart“, „Anzeige auffrischen“
  und mit `[menu] reboot`/`shutdown = yes` „Pi neu starten“/„Pi herunterfahren“.
  Neustarts und Herunterfahren mit Rückfrage und nie während eines Drucks.
  „Info“ zeigt die Versionen: Dienst, Sketch des Displays, Klipper, Moonraker
  und die Firmware jeder MCU (durchdrehen, Klick führt zurück). `!` vor einer
  MCU-Firmware heißt: anderer Stand als Klipper auf dem Pi, die MCU sollte neu
  geflasht werden. `*` steht für einen Stand mit lokalen Änderungen (`-dirty`).

  ```
  +--------------------+   +--------------------+
  |Dienst        1.14.0|   |Moonraker    v0.11.0|
  |Sketch         1.0.1|   |mcu     !v0.13.0-595|
  |Klipper     v0.14.0*|   |zboard       v0.14.0|
  |Moonraker    v0.11.0|   |cartographer   5.0.0|
  +--------------------+   +--------------------+
  ```
* **Not-Aus** – direkt unter „Zurück“, solange Klipper läuft, auch beim Drucken
  und Homing: nach der Rückfrage „Sicher?“ (Nein ist vorgewählt) hält Klipper
  sofort an (`M112`). Danach steht „Firmware-Neustart“ im Menü. Rückfrage
  abschaltbar mit `[menu] emergency_stop_confirm = no`, der Punkt ganz mit
  `emergency_stop = no`.
* **Objekt abbrechen ›** – während des Drucks einzelne Objekte weglassen
  (`EXCLUDE_OBJECT`), der Rest druckt weiter. Jedes Objekt steht mit seiner
  Lage auf dem Bett in der Liste, `*` markiert das, über dem die Düse gerade
  ist. „Aktuell: Teil 2“ wählt genau dieses Objekt: warten, bis der Kopf über
  dem missratenen Teil steht, dann drücken. Die Rückfrage zeigt eine kleine
  Skizze des Betts (Block = dieses Objekt, Punkt = die anderen, x = schon
  abgebrochen), „Nein“ ist vorgewählt:

  ```
  +--------------------+   +--------------------+
  | Aktuell: Teil 2    |   |Teil 1 abbrechen?   |
  |>Teil 1   hinten li |   ||  █       | >Nein  |
  | Teil 2       Mitte*|   ||     .    |  Ja    |
  | Halter    vorne re |   ||x       . |        |
  +--------------------+   +--------------------+
  ```

  Die Namen kommen aus dem Slicer, ohne Endung und Zusätze wie `_id_0_copy_1`;
  gleiche werden durchnummeriert. Erscheint nur, wenn mindestens zwei Objekte
  übrig sind. Voraussetzung: `[exclude_object]` in der `printer.cfg` und im
  Slicer „Objekte beschriften“ (PrusaSlicer/OrcaSlicer: *Label objects* auf
  *Firmware-specific*). Alternativ beschriftet Moonraker die Dateien beim
  Hochladen mit `enable_object_processing: True` unter `[file_manager]`.
  Liegt vorne am Bett das große Y, `[menu] bed_front = max`.
* **Drucken ›** – die neuesten G-Code-Dateien aus Moonraker, die neueste oben
  (höchstens `[menu] print_files`, Standard 20; Dateien in Ordnern mit
  Ordnernamen). Auswählen, Rückfrage „Druck starten?“ mit Ja bestätigen.
  Nur ohne laufenden Druck; die Liste folgt Uploads und Löschungen sofort.
* **Homing ›** – alle Achsen, X und Y zusammen, X, Y oder Z (`G28`), nur ohne Druck.
  Hat Klipper `[z_tilt]` bzw. `[quad_gantry_level]`, steht dort auch „Z-Tilt
  ausrichten“ bzw. „Gantry ausrichten“: bei Bedarf erst `G28`, dann
  `Z_TILT_ADJUST`/`QUAD_GANTRY_LEVEL` und `G28 Z`; „(ok)“ zeigt, dass schon
  ausgerichtet ist.
* **Achsen bewegen ›** – wie bei den Temperaturen: Achse auswählen, Klick,
  Zielposition drehen, Klick fährt hin und führt zurück zur Auswahl. „Schritt“
  (0,1 / 1 / 10 mm) und „Tempo X/Y/Z“ (mm/min, Standard aus `move_speed_x/_y/_z`:
  3000/3000/200) stellt man genauso ein. Nur ohne Druck und nur für Achsen nach
  dem Homing; die Grenzen kommen aus Klipper, Z nie unter 0. „Motoren aus“ sendet
  `M84`.
* **Z-Offset ›** – Babystepping, auch während des Drucks: „Z-Offset“ wählen,
  Klick, drehen, Klick verstellt um die Differenz (`SET_GCODE_OFFSET Z_ADJUST`,
  nach dem Homing mit `MOVE=1`). „Schritt“ 0,005 bis 0,1 mm, Grenze ±2 mm.
  „Zurücksetzen“ setzt den Offset auf 0. „Speichern“ (nur ohne Druck, mit
  Rückfrage) schreibt ihn mit `Z_OFFSET_APPLY_PROBE` – oder
  `Z_OFFSET_APPLY_ENDSTOP`, wenn der Z-Endstop keine Sonde ist – und
  `SAVE_CONFIG` fest; Klipper startet dabei neu.
* **Bed Mesh ›** – nur ohne Druck und nur mit `[bed_mesh]` in Klipper:
  „Kalibrieren“ (mit Rückfrage, vorher `G28`, falls nicht alle Achsen
  referenziert sind), gespeicherte Profile laden (das aktive ist mit `*`
  markiert), „Mesh löschen“ und „Speichern“ (mit Rückfrage:
  `BED_MESH_PROFILE SAVE=…` + `SAVE_CONFIG`, Klipper startet neu).
* **Lüfter ›** – Bauteillüfter und jeder `[fan_generic]` in 10-%-Schritten
  (Klick, drehen, Klick), auch während des Drucks. Automatische Lüfter (Hotend,
  Elektronik) regelt Klipper selbst, sie erscheinen nicht.
* **Filament ›** – Laden, Entladen und die Temperatur dafür (Start: erste
  Vorheiz-Vorgabe, nicht unter `min_extrude_temp`). Es wird aufgeheizt und
  gewartet; gibt es in Klipper `LOAD_FILAMENT`/`UNLOAD_FILAMENT`, laufen danach
  diese Makros mit `TEMP=<Temperatur>`, sonst ein eingebauter Ablauf für Direktantrieb: Laden 50 mm
  schnell + 30 mm langsam, Entladen 5 mm vor und 60 mm zurück. Längen und Tempo
  in `[menu] filament_*`, für Bowden die Längen entsprechend erhöhen. Nur ohne Druck.
* **Heizen ›** – Vorgaben wie „PLA 200°/60°“ und „Abkühlen“ (nur ohne Druck)
  sowie die Zieltemperatur von Hotend und Bett. Die stellt man mit dem Drehgeber
  in Schritten von 5° ein und übernimmt sie per Klick. Das geht auch während
  eines Drucks. Nach oben begrenzt `max_temp` aus der Klipper-Konfiguration.

Das Menü zeigt nur, was gerade möglich ist. Abbrechen, Neustart und Herunterfahren
fragen nach, „Nein“ ist vorausgewählt. Ohne Eingabe schließt sich das Menü. Ist die
Beleuchtung aus, weckt die erste Eingabe nur das Display.

## Konfiguration

Vollständig kommentiert in [config/moonraker-lcd.conf](config/moonraker-lcd.conf).
Eigene Vorheiz-Vorgaben ersetzen PLA, PETG und ABS:

```ini
[preheat PLA]
extruder = 210
bed = 60

[preheat TPU]
extruder = 225
bed = 50
```

Eigene Menüpunkte:

```ini
[menu_item Bett vermessen]
gcode = BED_MESH_CALIBRATE
confirm = yes

[menu_item Licht]
power_device = licht
when = always
```

| `when` | Menüpunkt erscheint |
|---|---|
| `idle` (Standard) | Klipper bereit, nichts in Arbeit |
| `printing` / `paused` / `active` | beim Druck / in der Pause / in beiden Fällen |
| `always` | immer (G-Code nur, wenn Klipper bereit ist) |

Für ein zweites Display oder einen zweiten Drucker:
`./install.sh --instance name` legt einen eigenen Dienst mit eigener
Konfiguration `moonraker-lcd-name.conf` an. Unter `managed_services` erlaubt
Moonraker nur `moonraker-lcd` – dort bleibt es dabei. Damit die Instanz nach
einem Update trotzdem neu startet, hängt `install.sh` sie per systemd an
`moonraker-lcd` an (`PartOf=moonraker-lcd.service` in
`/etc/systemd/system/moonraker-lcd-name.service.d/partof.conf`). Einmalig noch
`moonraker-lcd-name` in `~/printer_data/moonraker.asvc` eintragen.

## Updates über Moonraker

`install.sh` gibt den passenden Block für `moonraker.conf` aus. Das Update betrifft
nur die Software auf dem Pi, **nicht den Sketch im Arduino**. Passt er nicht mehr,
zeigt das Display „Sketch veraltet“.

## Ohne Drucker ausprobieren

```bash
python3 -m moonraker_lcd simulate --preview
```

Ohne `--preview` läuft der Scheindrucker auf dem echten Display, samt Drehgeber.
`pages` zeigt alle Seiten des echten Druckers einmal im Terminal. Alle Befehle im
Projektordner ausführen.

## Fehlersuche

| Beobachtung | Ursache |
|---|---|
| „waiting for host“, dann dunkel | Dienst läuft nicht oder falscher Port: `journalctl -u moonraker-lcd -n 30` |
| Beleuchtet, aber leer oder Kästchen | Kontrast-Poti; sonst SDA/SCL prüfen |
| Log: „Arduino findet kein LCD“ | Verdrahtung SDA→A4, SCL→A5, GND, 5V |
| Log: „keine Kennung“ | falscher Port oder anderer Sketch auf dem Arduino |
| Klipper verliert eine MCU, `dmesg` zeigt `-71`/`-32` am CH340 | Arduino und MCU am selben einfachen Hub, siehe [oben](#nicht-an-denselben-einfachen-hub-wie-eine-klipper-mcu) |
| „USB-Störung …“ auf der Statusseite | Klipper muss Daten an diese MCU wiederholen: Kabel, Hub, Stromversorgung prüfen, siehe [Warnungen](#warnungen-usb-störung-und-unterspannung) |
| „Unterspannung!“ | Netzteil des Pi zu schwach oder Kabel zu dünn; Abhilfe: eigenes 5-V-Netzteil |
| Display bleibt beim Drucken stehen, Log: „neuer Versuch erst nach dem Druck“ | Gewollt nach einem USB-Fehler; es kommt nach dem Druck oder nach neuem Anstecken wieder |
| Drehrichtung verkehrt | `[encoder] reverse = yes` |
| Eine Rastung springt zwei Seiten oder keine | Der Sketch erkennt 2 oder 4 Flanken pro Rastung selbst (ab Sketch 1.0.1). Sonst `ENCODER_STEPS` im Sketch fest auf 2 bzw. 4 |
| Falsche Zeichen statt ä, ö, °  | `[display] charset = a02` oder `ascii` |
| „kein Moonraker“ | `[moonraker] url`; bei anderem Rechner `trusted_clients` oder `api_key` |

## Entwicklung

```bash
python3 -m unittest discover -s tests -t .
python3 tests/integration_moonraker.py
```

Die Unit-Tests brauchen keine Fremdpakete. Mit einem C++-Compiler läuft dabei der
**echte Sketch** gegen ein Modell von LCD und Drehgeber. Der Integrationstest
braucht zusätzlich `websockets` und `pyserial`. Das Protokoll steht in
[docs/protokoll.md](docs/protokoll.md).

Release schneiden: `python3 scripts/release.py patch|minor|major`
(`--dry-run` zeigt nur an).

## Lizenz

Apache License 2.0, siehe [LICENSE](LICENSE) und [NOTICE](NOTICE). Das gilt für
den Code, den Arduino-Sketch und die Gehäusedateien in `cad/`.
