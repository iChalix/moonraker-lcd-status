# Klipper-Tablet (Entwurf)

Tabletähnliches Bediengerät für Klipper-Drucker mit Akku. Bisher gibt es nur den
Gehäuseentwurf, noch keine Firmware. Der Bildschirminhalt auf den Bildern ist ein
Beispiel.

| Teil | Daten |
|---|---|
| Display | Elecrow CrowPanel 7.0" Basic, `DIS08070H` V3.0, 800 × 480, Touch |
| Modul | ESP32-S3-WROOM-1-N4R8 (4 MB Flash, 8 MB PSRAM) |
| Akku | LiPo 656090, 3,7 V, 5000 mAh, 90 × 60 × 6,5 mm, Schutzschaltung, JST PH 2.0 |
| Licht | WS2812B-Streifen, 12 mm breit, 144 LEDs/m: 4 Stücke mit je 4 LEDs |

## Gehäuse

![Vorderseite](bilder/vorn.png)
![Bügel ausgeklappt](bilder/hinten.png)
![Bügel eingeklappt](bilder/eingeklappt.png)
![Aufbau](bilder/explosion.png)

Außenmaß 212 × 111 mm, 18 mm dick, am Akkufach 27 mm. Mit ausgeklapptem Bügel
steht das Tablet um 31° nach hinten geneigt.

Die Displaymaße stammen aus dem 3D-Modell, der Platinendatei (V3.0) und der
Maßzeichnung im [Projekt von Elecrow](https://github.com/Elecrow-RD/CrowPanel-7.0-HMI-ESP32-Display-800x480/tree/master).
**Vor dem Druck am Gerät messen:** Abstand von der Glasoberfläche bis zur
Vorderseite der Platine. Die Unterlagen nennen dafür 5,3 bis 5,7 mm, das Gehäuse
rechnet mit 5,5 mm (`PCB_FRONT` im Skript).

BOOT (oben) und RESET (darunter) werden mit einem Stift durch die zwei kleinen
Löcher in der Rückwand gedrückt.

Alle Teile mit der Außenseite aufs Bett, ohne Stützen. Das Bett muss 212 × 111 mm
fassen. Die Dateien eines Teils gehören zusammen:

| Teil | Grundfarbe | Weitere Farben |
|---|---|---|
| Front | `front` | `front_licht` (durchscheinend), `front_platten`, `front_akzent` |
| Rückwand | `rueckwand` | |
| Akkufach | `ruecken` | `ruecken_platten`, `ruecken_akzent` |
| Bügel | `buegel` (Farbe der Platten) | `buegel_akzent` |

| Schrauben | Anzahl | Wofür |
|---|---|---|
| M2,5×6 + Gewindeeinsatz M2,5 | 4 | Platine an Front |
| M3×12 Senkkopf + Gewindeeinsatz M3 | 4 | Rückwand an Front |
| M3×6 Senkkopf + Gewindeeinsatz M3 | 4 | Akkufach an Rückwand, von innen |
| M3×16 Linsenkopf + Gewindeeinsatz M3 + Unterlegscheibe | 2 | Lager des Bügels, Scheibe zwischen Bügel und Akkufach |

Dazu vier Gummifüße mit 10 mm Durchmesser, vier Magnete 6 × 2 mm (halten den Bügel
eingeklappt, Polung vor dem Einkleben prüfen) und ein Streifen Gummi für die
Standkante des Bügels.

**Licht:** Datenleitung an `GPIO38` (Stecker J7 Pin 1 oder J4 Pin 4). An den
Steckern gibt es nur 3,3 V, deshalb die LEDs aus der Akkuleitung versorgen. Kabel
nicht an der Antenne vorbeiführen (von vorn gesehen rechts, mittlere Höhe).

**Statusanzeige (geplant, noch keine Firmware):** 16 LEDs hinter 8 Segmenten, je zwei
LEDs pro Segment. Reihenfolge der Kette, von vorn gesehen: rechts oben, links oben,
links unten, rechts unten. So läuft kein Kabel an der Antenne vorbei.

| Zustand | Licht |
|---|---|
| Bereit | ruhig in der Farbe des Themes |
| Heizt auf | Orange, langsam pulsierend |
| Druckt | Segmente füllen sich mit dem Fortschritt, je 12,5 % |
| Pause oder Filament fehlt | Gelb blinkend |
| Fertig | Grün |
| Fehler oder Not-Aus | Rot |

Helligkeit einstellbar (Vorgabe etwa 20 %) und abschaltbar. Ist das Display zum
Stromsparen dunkel, zeigen die LEDs den Zustand weiter an.

**Akku:** Vor dem ersten Anstecken die Polung messen. Laut Platinendatei V3.0 ist
am Anschluss `BAT` der untere Kontakt (zur Speicherkarte hin) Plus, der obere Minus.
Geladen wird über USB-C mit etwa 0,5 A. Den Akkustand kann das Display nicht messen,
und einen Ausschalter für den Akkubetrieb hat es nicht. Schrauben am Akkufach nicht
länger als angegeben wählen.

Neu erzeugen (Maße stehen oben im Skript, die Schrift kommt von macOS):

```bash
/Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd klipper_tablet/gehaeuse.py
```

## Variante mit Powerbank

![Powerbank im Schacht](bilder/powerbank_eingeklappt.png)
![Bügel ausgeklappt](bilder/powerbank_hinten.png)
![Aufbau](bilder/powerbank_explosion.png)

Statt des LiPo-Akkus haftet eine magnetische Powerbank (MagSafe-Ring) hinten im
Schacht, durch die Wand hindurch an einem Stahlring im Gehäuse. Sie lässt sich ohne
Werkzeug wechseln. Dicke am Schacht 36 mm, Neigung 29°.

- Der Schacht passt für eine Powerbank mit 104 × 68,1 × 18 mm (gemessen, 0,5 mm Spiel
  je Seite), Ringmitte 30 mm vom Ende ohne Anschlüsse. Die Lage der Buchsen ist aus
  Fotos geschätzt (`PORT_A` und `PORT_C` in `gehaeuse_powerbank.py`).
- Versorgung: selbst gelötetes Kabel aus einem alten USB-A-Kabel (Stecker ragt
  höchstens 25 mm heraus) und einem USB-C-Lötstecker mit zwei Litzen (Gehäuse
  10,3 × 12 mm), dazwischen 12 bis 15 cm. Rot (5 V) an Rot, Schwarz (Masse) an
  Schwarz, Datenleitungen und Schirm isolieren. Vor dem Anstecken Polung und
  Kurzschluss messen. Das Kabel läuft hinter dem Bügel entlang.
- Laden über USB-C der Powerbank bei ausgeklapptem Bügel, oder Powerbank abnehmen.
- Der Anschluss `BAT` bleibt frei. **Niemals die 5 V der Powerbank an `BAT` legen.**
- Die LEDs hängen an derselben Lötstelle neben der Powerbank, die Öffnung dort führt
  ins Gehäuse.
- BOOT und RESET sind bei ausgeklapptem Bügel erreichbar.

Front wie oben (`gehaeuse/front*`). Rückwand, Schacht und Bügel liegen in `powerbank/`:
Rückwand und Bügel mit der Außenseite aufs Bett, der Schacht mit der Seite zur
Rückwand. Ohne Stützen.

Schrauben wie oben, die 4× M3×6 halten hier den Schacht. Statt des LiPo-Akkus
kommt ein selbstklebender Stahlring für MagSafe dazu (außen 55 mm, innen 45 mm,
0,5 mm dick). Den Bügel halten hier zwei Neodym-Magnete 12 × 4 mm statt der vier
kleinen: einer im Zapfen am Bügel, einer innen in der Rückwand. Beide werden
eingedruckt: Rückwand nach 5,0 mm und Bügel nach 17,4 mm anhalten, Magnet einlegen
(im Bügel mit einem Tropfen Kleber), er darf nicht überstehen, dann weiterdrucken.
Polung: Die zwei Seiten, die sich anziehen, müssen beim Bügel nach oben und bei der
Rückwand nach unten zeigen. Der Stahlring wird von innen in die Mulde der Rückwand geklebt, dazwischen
bleiben 0,6 mm Wand (`SKIN` im Skript).

![Rückwand von innen mit Stahlring](bilder/powerbank_ring.png)

```bash
/Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd klipper_tablet/gehaeuse_powerbank.py
```

## Erster Entwurf

Der erste, schlichtere Entwurf liegt in [entwurf_1](entwurf_1/).
