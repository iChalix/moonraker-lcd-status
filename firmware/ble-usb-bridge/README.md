# BLE-USB-Brücke (ESP32-S3)

Ein ESP32-S3 ersetzt das USB-Kabel zwischen Raspberry Pi und Arduino: Der Dienst
am Pi (`moonraker-lcd`, `blv-neopixel`) spricht per Bluetooth Low Energy mit dem
S3, der S3 reicht die Bytes über seinen USB-Host an den Arduino weiter. Am Pi
hängt damit kein Kabel mehr zum Arduino, und ein gezogener Stecker oder ein
zickender CH340 betrifft nur noch den S3.

```
Pi ── BLE ──> ESP32-S3 ── USB (OTG) ──> Nano mit CH340
                       └─ Hub ─ Port 1/3 ─> Nano  (optional, zwei Arduinos an einem S3)
                              └ Port 2/4 ─> Nano
```

## Hardware

- **Board:** ESP32-S3-DevKitC-1 oder Nachbau mit zwei USB-C-Buchsen:
  - **„USB“/„USB&OTG“** – der USB-Host, hier kommt der Arduino dran (oder der Hub);
  - **„UART“/„USB To Serial“** (CH343) – zum Flashen und Mitlesen.
  - Beim ARCELI-Nachbau steht das nur auf der Rückseite: **„USB“** ist die Buchse
    auf der Seite von 5Vin/GND und der Lötbrücke IN-OUT, **„COM“** (UART) die
    auf der Seite von GPIO19/20.
- **5 V für den Arduino:** Der S3 muss an der OTG-Buchse 5 V ausgeben. Beim
  DevKitC-1 dazu die Lötbrücke **IN-OUT** neben der RGB-LED schließen und das
  Board über **5V/GND** an der Stiftleiste versorgen (Drucker-Netzteil über
  einen 5-V-Wandler), nicht über die UART-Buchse.
- **Alternativ über die Stiftleiste:** D− = **GPIO19**, D+ = **GPIO20**, dazu 5V
  und GND – etwa ein aufgetrenntes USB-Kabel (weiß D−, grün D+, verdrillt
  lassen). OTG-Buchse und GPIO19/20 sind dieselben Leitungen, nur eines nutzen.
  Das Gehäuse unten nutzt diesen Weg mit einer USB-A-Einbaubuchse.
- **Hub (optional):** höchstens **zwei** Arduinos, einer an einem ungeraden
  Port (1 oder 3, Slot 1) und einer an einem geraden (2 oder 4, Slot 2). Welchen
  Port der S3 erkennt, steht beim Anstecken im Log
  (`neues Geraet 1a86:7523, ... Hub-Port 4`); die Nummer muss nicht zur
  Beschriftung am Hub passen. Mehr als zwei gehen nicht: Der S3 hat nur 8
  USB-Host-Kanäle, der Hub braucht 2, jeder Nano 3 (der Interrupt-Endpunkt des
  CH340 wird dafür ausgeblendet).
  Die Hub-Unterstützung von ESP-IDF ist noch experimentell; läuft es nicht
  stabil, bekommt jeder Arduino seinen eigenen S3 – gleiche Firmware.

## Gehäuse

In [`cad/ble_bruecke/`](../../cad/ble_bruecke) liegt ein Gehäuse für einen S3 mit
**einer** USB-A-Einbaubuchse (Schnapp-Befestigung, 4 Drähte) für den Arduino.
Strom kommt direkt vom 5-V-Netzteil des Druckers. Außenmaß 74 × 61 × 24 mm, mit
den Laschen 116 mm lang.

| Datei | Anzahl | Hinweis |
|---|---|---|
| `buchsenplatte_probe.stl` | 1 | **zuerst** drucken: drei Ausschnitte (−0,4 / ±0 / +0,4 mm) für die Buchse |
| `gehaeuse.stl` | 1 | Boden aufs Druckbett, ohne Stützen |
| `deckel.stl` | 1 | Oberseite aufs Druckbett, ohne Stützen |
| `buchsenplatte.stl` | 1 | flach drucken; hält die Buchse, steckt von oben in der Stirnwand |
| `versatzschiene_3030.stl` | 1 | nur für die bündige Montage am 3030-Profil (siehe unten); Oberseite aufs Druckbett, ohne Stützen |
| `ble_bruecke_montage.step` | – | alles zusammen mit Board, Buchse und Steckern zur Kontrolle |

Material: 4 M3-Gewindeeinsätze (Loch 4,0 mm), 4× M3×8 Senkkopf (ISO 10642 / DIN 7991) für den Deckel, die Köpfe liegen versenkt, ein
Kabelbinder (bis 3,6 mm breit). Befestigt wird über die zwei Laschen (Lochabstand
100 mm): am Profil mit M5 in Hammermuttern oder den gedruckten Nutensteinen aus
`cad/` (M5×8 bei 2020, M5×10 bei 3030), auf einer Platte mit Holzschraube und
Scheibe.

**Bündig am 3030-Profil:** Mit den Laschen direkt in der Nut steht das Gehäuse
zu beiden Seiten 15 mm über. Soll eine Längsseite bündig mit der Profilkante
abschließen, kommt die Versatzschiene (116 × 43 × 7 mm) dazwischen: Sie sitzt mit
zwei Federn in der Nut und versetzt die Laschen um 19,6 mm zur Seite. Bündig mit
der Profilkante liegen dann die Dome der Deckelschrauben, die an den Ecken über
die Wand ragen; die Wand selbst steht 4,25 mm zurück. Erst die
Schiene mit 2× M5×12 Linsenkopf (ISO 7380, Köpfe versenkt) in Hammermuttern ans
Profil, dann das Gehäuse mit 2× M5×10 Linsenkopf durch die Laschen in die
gedruckten Gewinde der Schiene – nicht länger, sonst schaut die Schraube unten
aus der Schiene. Um 180° gedreht liegt die andere Längsseite bündig.

**Antenne:** Die Seite gegenüber den USB-Anschlüssen ist die Antenne. Sie sollte
nicht direkt auf Metall (Profil, Netzteil) liegen und am besten ins Freie zeigen.

**Verdrahtung** (alle Stifte am USB-Ende des Boards):

| von | nach |
|---|---|
| Netzteil +5 V | Stift **5Vin** (Reihe mit 3V3, 2. von der USB-Seite) **und** rotes Kabel der Buchse |
| Netzteil GND | Stift **GND** daneben (1. von der USB-Seite) **und** schwarzes Kabel der Buchse |
| Buchse D− (weiß) | **GPIO19** (Reihe mit TX/RX, 3. von der USB-Seite) |
| Buchse D+ (blau, sonst grün) | **GPIO20** (4. von der USB-Seite) |

Die Buchse bekommt ihre 5 V direkt vom Netzteil, nicht über das Board. Die
Lötbrücke IN-OUT bleibt deshalb **offen**, und an die OTG-USB-C-Buchse kommt nichts:
Sie hängt an denselben Leitungen wie GPIO19/20. Die Farben der Buchsenkabel vorher
mit dem Durchgangsprüfer bestätigen. Sind D+ und D− vertauscht, erkennt der S3 den
Arduino nur nicht, kaputt geht nichts.

**Zusammenbau:**

1. Die Probe drucken und die Buchse einschnappen lassen. Den Ausschnitt, der
   stramm sitzt, oben im Skript unter `BUCHSE_AUSSCHNITT` eintragen und neu
   erzeugen, falls es nicht der mittlere (±0) ist.
2. Gewindeeinsätze in die vier Ecken setzen.
3. Die Buchse in die Buchsenplatte schnappen und die Platte von oben in den
   Schlitz der Stirnwand schieben.
4. Das Netzteilkabel durch das Seitenloch führen und mit dem Kabelbinder an der
   Brücke im Boden sichern. Die Drähte wie oben anlöten.
5. Das Board mit den USB-C-Buchsen voran auf die Rippen legen. Die USB-C-Buchse für
   die UART ist danach von außen erreichbar (Flashen ohne Öffnen).
6. Den Deckel aufschrauben. Er drückt das Board auf die Rippen. Durch die Löcher
   sieht man die RGB-LED, „B“ (BOOT, Kopplungsfenster) und „R“ (RST) drückt man
   mit einer Büroklammer.

Die Maße des Boards stammen aus der Händlerzeichnung, die der Buchse aus der
Produktbeschreibung. Alles Unsichere steht oben in
[`cad/ble_bruecke_gehaeuse.py`](../../cad/ble_bruecke_gehaeuse.py) mit „MESSEN“
markiert. Sind die Stiftleisten nach oben oder gar nicht angelötet,
`HEADERS_DOWN = False` setzen: Die Rippen werden niedriger, das Gehäuse wegen der
Buchse aber kaum flacher.

## Bauen und flashen

```bash
scripts/bridge.sh build
```

```bash
scripts/bridge.sh flash
```

```bash
scripts/bridge.sh monitor
```

`build` läuft im Container `espressif/idf:v5.5` (Podman oder Docker, beim ersten
Mal mehrere GB Download). `flash` und `monitor` brauchen den S3 an der
**UART-Buchse** und nutzen esptool aus `.esp-venv`. Andere RGB-LED-Pins
(DevKitC-1 v1.1: GPIO38) oder eine andere Start-Baudrate stellt
`scripts/bridge.sh menuconfig` unter „BLE-USB-Bruecke“ ein.

Nachbau-Boards wie das ARCELI N16R8 haben teils einen XMC-Flash mit der ID
`20 70 18`, den der Bootloader von ESP-IDF 5.5 nicht kennt (Endlos-Neustart mit
„XMC flash startup fail“). `build` trägt ihn deshalb vor dem Bau im Container
nach. Ein Bootloader, der vor diesem Patch gebaut wurde, muss neu gebaut und
geflasht werden.

Nach dem Start meldet die Brücke ihre Adresse:

```
I (512) ble: Adresse C3:5A:12:34:56:79
I (512) ble: Name BLE-Bruecke-5678
```

Die Adresse ist pro Board fest. Bluetooth LE erlaubt zwischen Pi und Brücke nur
**eine** Verbindung; darin hat jeder Slot (Arduino) eigene Merkmale. Am Pi
trägt man die Adresse ein, für Slot 2 mit `/2` dahinter (siehe unten). Nutzen
LCD- und NeoPixel-Dienst je einen Slot, teilen sie sich die Verbindung: Ein
Neustart des einen stört den anderen nicht.

**Update von einer Firmware mit zwei Adressen (vor 1.18.0):** Die Merkmale
haben sich geändert, BlueZ hat aber die alten im Cache. Die Kopplung bleibt
gültig, nur den Cache am Pi löschen – nicht während eines Drucks:

```bash
sudo systemctl stop moonraker-lcd blv-neopixel bluetooth
```

```bash
sudo rm /var/lib/bluetooth/*/cache/C3:5A:12:34:56:79
```

```bash
sudo systemctl start bluetooth moonraker-lcd blv-neopixel
```

Die frühere zweite Adresse (Slot 2) mit `bluetoothctl remove …` entfernen.

## Bedienung

**Status-LED:**

| Farbe | Bedeutung |
|---|---|
| rot | kein Arduino am USB |
| gelb | Arduino da, aber kein Dienst am Pi liest ihn |
| grün | jeder angeschlossene Arduino hat seinen Dienst am Pi |
| blau blinkend | Kopplungsfenster offen |
| 3× weiß | alle Kopplungen gelöscht |

**BOOT-Taste:** kurz drücken öffnet das Kopplungsfenster für 2 Minuten (noch
einmal drücken schließt es), 5 s halten löscht alle Kopplungen.

**Kopplung:** Daten fließen nur über eine verschlüsselte, gekoppelte Verbindung.
Solange noch kein Gerät gekoppelt ist, darf sich jedes koppeln; danach nur im
Kopplungsfenster. So kann niemand in Funkreichweite das LCD-Menü bedienen. Am
Pi einmalig, in der interaktiven Sitzung von `bluetoothctl`:

```bash
bluetoothctl
```

```
pairable on
agent NoInputNoOutput
default-agent
scan on
scan off
pair C3:5A:12:34:56:79
trust C3:5A:12:34:56:79
pairable off
quit
```

`scan on` laufen lassen, bis `BLE-Bruecke-…` mit der Adresse auftaucht, dann
`scan off`. Erfolgreich war es, wenn `Bonded: yes` und `Pairing successful`
kommen; `bluetoothctl info C3:5A:12:34:56:79` zeigt danach `Paired`, `Bonded`
und `Trusted` mit `yes`.

- Ohne `pairable on` fragt der Pi ohne Bonding an: Die Kopplung klappt, wird
  aber nicht gespeichert.
- Ohne den Agenten `NoInputNoOutput` lehnt der Pi die Kopplung selbst ab
  (`AuthenticationFailed`, im `btmon` „Numeric comparison failed“), denn die
  Brücke hat weder Anzeige noch Tastatur. Deshalb auch nicht `bluetoothctl pair`
  als Einzelbefehl aufrufen.

## Am Raspberry Pi

**1. Bluetooth einschalten.** Ist es abgeschaltet (Zeile `dtoverlay=disable-bt`
in `/boot/firmware/config.txt`), die Zeile löschen und danach – **nicht
während eines Drucks** –:

```bash
sudo systemctl enable hciuart bluetooth
```

```bash
sudo reboot
```

Der Pi 3B+ teilt sich den Funkchip zwischen WLAN und Bluetooth. Im 5-GHz-WLAN
stört BLE kaum, im 2,4-GHz-WLAN kann es den Durchsatz etwas drücken.

**2. Koppeln** – siehe oben unter „Kopplung“, einmal pro Brücke (gilt für
beide Slots). Die Adresse zeigt auch:

```bash
cd ~/moonraker-lcd-status && ~/moonraker-lcd-env/bin/python -m moonraker_lcd ble-scan
```

**3. Eintragen** – statt des seriellen Ports die Adresse der Brücke, für den
Arduino an Hub-Port 2 oder 4 (Slot 2) mit `/2`:

```ini
[serial]
port = ble://C3:5A:12:34:56:79
baudrate = 57600
```

```ini
[serial]
port = ble://C3:5A:12:34:56:79/2
baudrate = 57600
```

Das gilt für `moonraker-lcd` und `blv-neopixel` gleich (dort zeigt
`~/blv-neopixel-env/bin/python -m blv_neopixel ble-scan` im Projektordner die
Adressen). Der Installer beider Dienste
installiert dafür das Python-Paket `bleak` (`requirements-ble.txt`) und nimmt
den Benutzer in die Gruppe `bluetooth` auf.

**Verhalten:**

- Der Dienst setzt beim Verbinden die Baudrate an der Brücke; der Arduino
  startet dabei nicht neu, `avoid_reset` und `reset_delay` spielen keine Rolle.
- Wird der Arduino an der Brücke abgezogen, trennt der Dienst und verbindet
  neu, sobald er wieder steckt (die Brücke wartet 10 s je Versuch auf ihn).
- Ist die Brücke nicht erreichbar, versucht `blv-neopixel` es nach 5, 10, 20,
  40, dann alle 60 s erneut, `moonraker-lcd` nach 3, 6, 12 … bis
  `reconnect_max`. Anders als beim USB-Anschluss wartet das Display nach einem
  Fehler **nicht** bis zum Druckende – ein BLE-Versuch berührt den USB des Pi
  nicht.

### Sketch über die Brücke hochladen

Der Arduino muss zum Flashen nicht abgesteckt werden: Der Befehl `flash`
spricht den Bootloader des Nanos über die Brücke an (STK500, wie avrdude).
Zuerst probiert er Optiboot (115200 Baud), dann den alten Bootloader (57600
Baud, in der IDE „ATmega328P (Old Bootloader)“). Nach dem Schreiben liest er
alles zurück und vergleicht. Ein Sketch von 18 KB braucht etwa 35 s.

1. In der Arduino-IDE *Sketch → Kompilierte Binärdatei exportieren*. Die Datei
   **ohne** `with_bootloader` im Namen auf den Pi kopieren.
2. **Nicht während eines Drucks:** den Dienst des Slots stoppen. Der andere
   Slot der Brücke läuft weiter.
3. Optional erst sichern (`--read`), dann flashen, dann den Dienst wieder
   starten.

```bash
sudo systemctl stop blv-neopixel
```

```bash
cd ~/blv-neopixel-moonraker && ~/blv-neopixel-env/bin/python -m blv_neopixel flash --read ~/neopixel-alt.hex
```

```bash
cd ~/blv-neopixel-moonraker && ~/blv-neopixel-env/bin/python -m blv_neopixel flash ~/Sketch.ino.hex
```

```bash
sudo systemctl start blv-neopixel
```

Für das Display genauso mit `moonraker_lcd` in `~/moonraker-lcd-status`.
`sudo systemctl stop moonraker-lcd` stoppt auch eine zweite Instanz
`moonraker-lcd-netz`; danach beide wieder starten. Läuft der Dienst noch,
bricht `flash` mit „wird schon benutzt“ ab: Jeder Slot hat eine Sperrdatei
(`/tmp/ble-bruecke-ADRESSE-SLOT.lock`), die der Dienst hält.

Bricht das Flashen ab, läuft der Nano im Bootloader bzw. mit halbem Sketch.
`flash` einfach noch einmal aufrufen – der Bootloader selbst wird nie
überschrieben.

## Protokoll

Der Dienst folgt dem Nordic UART Service, damit sich die Brücke auch mit
Handy-Apps (nRF Connect, „Serial Bluetooth Terminal“) prüfen lässt:

| UUID | Name | Richtung | Eigenschaften |
|---|---|---|---|
| `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` | Dienst | | |
| `6E400002-…` | RX | Pi → Arduino | write, write without response (verschlüsselt) |
| `6E400003-…` | TX | Arduino → Pi | notify |
| `6E400010-…` | CTRL | beide | read, write, notify (verschlüsselt, Text) |

**CTRL lesen / Benachrichtigung** (bei jedem Anstecken und Abziehen des Arduino):

```
usb=1 baud=57600 vid=1a86 pid=7523 port=2
usb=0 baud=57600
```

**CTRL schreiben:**

| Befehl | Wirkung |
|---|---|
| `BAUD 57600` | Baudrate zum Arduino (bleibt bis zum Neustart des S3) |
| `DTR 0` / `DTR 1` | DTR setzen; aktives DTR setzt einen Nano zurück |
| `RTS 0` / `RTS 1` | RTS setzen |
| `RESET` | Nano zurücksetzen (DTR 100 ms aktiv) |

Beim Öffnen des Arduino lässt die Brücke DTR und RTS inaktiv – der Nano startet
also **nicht** neu, wenn der Pi sich verbindet (wie `avoid_reset = true`).
Daten, die ankommen, während kein Pi verbunden ist, werden verworfen – wie bei
einem seriellen Port, den niemand liest.
