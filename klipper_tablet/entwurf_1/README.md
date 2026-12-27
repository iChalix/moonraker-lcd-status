# Klipper-Tablet (Entwurf)

Tabletähnliches Bediengerät für Klipper-Drucker mit Akku. Bisher gibt es nur den
Gehäuseentwurf, noch keine Firmware.

| Teil | Daten |
|---|---|
| Display | Elecrow CrowPanel 7.0" Basic, `DIS08070H` V3.0, 800 × 480, Touch |
| Modul | ESP32-S3-WROOM-1-N4R8 (4 MB Flash, 8 MB PSRAM) |
| Akku | LiPo 656090, 3,7 V, 5000 mAh, 90 × 60 × 6,5 mm, Schutzschaltung, JST PH 2.0 |

## Gehäuse

![Vorderseite](bilder/vorn.png)
![Rückseite](bilder/hinten.png)
![Aufbau](bilder/explosion.png)

Außenmaß 201 × 111 mm, 18 mm dick, am Akkufach 27 mm.

**Nicht am Gerät nachgemessen:** Die Displaymaße sind aus der Zeichnung im
Datenblatt von Elecrow abgelesen (etwa ± 0,5 mm). Vor dem Druck prüfen: Dicke,
Lochbild, Bildausschnitt, USB-C, Taster und Speicherkarte.

| Datei | Drucklage |
|---|---|
| `front.stl` + `front_linien.stl` | Sichtseite aufs Bett, Linien als zweite Farbe |
| `rueckwand.stl` | Außenseite aufs Bett |
| `ruecken.stl` | Außenseite aufs Bett, nimmt den Akku auf |

Alles ohne Stützen. Das Bett muss 201 × 111 mm fassen.

| Schrauben | Anzahl | Wofür |
|---|---|---|
| M2,5×6 + Gewindeeinsatz M2,5 | 4 | Platine an Front |
| M3×12 Senkkopf + Gewindeeinsatz M3 | 4 | Rückwand an Front |
| M3×6 Senkkopf + Gewindeeinsatz M3 | 6 | Rücken an Rückwand, von innen |

Dazu vier Gummifüße mit 10 mm Durchmesser.

**Akku:** Vor dem ersten Anstecken die Polung am Akkustecker und am Anschluss `BAT`
messen. Schrauben am Akkufach nicht länger als angegeben wählen.

Neu erzeugen (Maße stehen oben im Skript):

```bash
/Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd klipper_tablet/gehaeuse.py
```
