# BLE-USB-Brücke (ESP32-S3)

Ein ESP32-S3 ersetzt das USB-Kabel zwischen Raspberry Pi und Arduino: Der Dienst
am Pi (`moonraker-lcd`, `blv-neopixel`) spricht per Bluetooth Low Energy mit dem
S3, der S3 reicht die Bytes über seinen USB-Host an den Arduino weiter. Am Pi
hängt damit kein Kabel mehr zum Arduino, und ein gezogener Stecker oder ein
zickender CH340 betrifft nur noch den S3.

```
Pi ── BLE ──> ESP32-S3 ── USB (OTG) ──> Nano mit CH340
                       └─ Hub ─ Port 1 ─> Nano    (optional, zwei Arduinos an einem S3)
                              └ Port 2 ─> Nano
```

## Hardware

- **Board:** ESP32-S3-DevKitC-1 oder Nachbau mit zwei USB-C-Buchsen:
  - **„USB“/„USB&OTG“** – der USB-Host, hier kommt der Arduino dran (oder der Hub);
  - **„UART“/„USB To Serial“** (CH343) – zum Flashen und Mitlesen.
- **5 V für den Arduino:** Der S3 muss an der OTG-Buchse 5 V ausgeben. Beim
  DevKitC-1 dazu die Lötbrücke **IN-OUT** neben der RGB-LED schließen und das
  Board über **5V/GND** an der Stiftleiste versorgen (Drucker-Netzteil über
  einen 5-V-Wandler), nicht über die UART-Buchse.
- **Alternativ über die Stiftleiste:** D− = **GPIO19**, D+ = **GPIO20**, dazu 5V
  und GND – etwa ein aufgetrenntes USB-Kabel (weiß D−, grün D+, verdrillt
  lassen). OTG-Buchse und GPIO19/20 sind dieselben Leitungen, nur eines nutzen.
- **Hub (optional):** Arduinos an **Port 1** und **Port 2**. Welchen Port der
  S3 erkennt, steht beim Anstecken im Log (`neues Geraet 1a86:7523, ... Hub-Port 2`).
  Die Hub-Unterstützung von ESP-IDF ist noch experimentell; läuft es nicht
  stabil, bekommt jeder Arduino seinen eigenen S3 – gleiche Firmware.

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

Nach dem Start meldet die Brücke ihre Adressen:

```
I (512) ble: Slot 1: Adresse C3:5A:12:34:56:79
I (512) ble: Slot 1: Name BLE-Bruecke-5678-1
I (515) ble: Slot 2: Adresse C3:5A:12:34:56:7A
```

Pro Slot (Arduino) gibt es eine eigene, feste Adresse. Diese Adresse trägt man am
Pi ein.

## Bedienung

**Status-LED:**

| Farbe | Bedeutung |
|---|---|
| rot | kein Arduino am USB |
| gelb | Arduino da, aber kein Pi verbunden |
| grün | jeder angeschlossene Arduino hat seinen Pi |
| blau blinkend | Kopplungsfenster offen |
| 3× weiß | alle Kopplungen gelöscht |

**BOOT-Taste:** kurz drücken öffnet das Kopplungsfenster für 2 Minuten (noch
einmal drücken schließt es), 5 s halten löscht alle Kopplungen.

**Kopplung:** Daten fließen nur über eine verschlüsselte, gekoppelte Verbindung.
Solange noch kein Gerät gekoppelt ist, darf sich jedes koppeln; danach nur im
Kopplungsfenster. So kann niemand in Funkreichweite das LCD-Menü bedienen. Am
Pi einmalig:

```bash
bluetoothctl
```

```
scan on
pair C3:5A:12:34:56:79
trust C3:5A:12:34:56:79
quit
```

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

**2. Koppeln** – siehe oben unter „Kopplung“, für jeden Slot einzeln. Die
Adressen zeigt auch:

```bash
cd ~/moonraker-lcd-status && ~/moonraker-lcd-env/bin/python -m moonraker_lcd ble-scan
```

**3. Eintragen** – statt des seriellen Ports die Adresse des Slots:

```ini
[serial]
port = ble://C3:5A:12:34:56:79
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
