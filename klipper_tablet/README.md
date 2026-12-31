# Klipper-Tablet (Entwurf)

Tabletähnliches Bediengerät für Klipper-Drucker mit Akku. Hier liegt das Gehäuse, die
Firmware liegt in [`arduino/KlipperTablet`](../arduino/KlipperTablet). Der
Bildschirminhalt auf den Bildern ist ein Beispiel.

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
Am gelieferten Gerät (V3.0) nachgemessen: Von der Glasoberfläche bis zur Vorderseite der
Platine sind es 5,5 mm (`PCB_FRONT` im Skript). Unten steht ein schwarzes Klebeband 1,1 mm
über die Platine, dafür hat die Front innen eine flache Aussparung (`TAPE_AIR`).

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
| M3×6 mit flachem Kopf (höchstens 6 mm Durchmesser) + Gewindeeinsatz M3 | 4 | Platine an Front |
| M3×12 Senkkopf + Gewindeeinsatz M3 | 4 | Rückwand an Front |
| M3×6 Senkkopf + Gewindeeinsatz M3 | 4 | Akkufach an Rückwand, von innen |
| M3×16 Linsenkopf + Gewindeeinsatz M3 + Unterlegscheibe | 2 | Lager des Bügels, Scheibe zwischen Bügel und Akkufach |

Dazu ein Kabelbinder 2,5 mm (nur mit LiPo-Akku), vier Gummifüße mit 10 mm Durchmesser, vier Magnete 6 × 2 mm (halten den Bügel
eingeklappt, Polung vor dem Einkleben prüfen) und ein Streifen Gummi für die
Standkante des Bügels.

**Licht:** Datenleitung an `GPIO38` (J7 Pin 1, Aufdruck `IO38`). J7 öffnet zum oberen
Rand der Platine, dort ist nur 1 mm Platz: Ein Stecker passt im Gehäuse nicht hinein.
Deshalb die Litze hinten an das Lötbein `IO38` von J7 löten, mit 220 bis 470 Ω in der
Leitung. An den Steckern gibt es nur 3,3 V, deshalb die LEDs aus der
Akkuleitung oder bei der Powerbank mit den 5 V vom USB-Anschluss versorgen.
Kabel nicht an der Antenne vorbeiführen (von vorn gesehen rechts, mittlere Höhe).

![Rückwand von innen mit den Kabelwegen](bilder/led_kabel.png)

Einbau in die Rückwand (Blick von innen, wie von vorn gesehen):

1. Die vier Stücke mit Litzen verlöten, höchstens 1,3 mm dick, und vor dem Einkleben
   testen. Je drei Litzen (5 V, Daten, Masse) von 1 nach 2, von 2 nach 3 und von 3 nach 4.
2. Jedes Stück auf seine Auflage kleben. Nummer und Pfeil darin geben Reihenfolge und
   Datenrichtung an, die Kerbe an der Innenkante gehört zur Schnittmarke zwischen der
   zweiten und dritten LED. Die Enden mit den Lötstellen stehen 1,5 mm über, dort gehen die
   Litzen nach unten zum Boden.
3. Litzen einzeln in die Kabelhalter drücken. Die Öffnung ist 1,3 mm breit (`CLIP_OPEN` im
   Skript), damit nichts herausrutscht. Von J7 läuft die Datenleitung oben nach rechts
   und innen am Stück 1 vorbei nach unten zu dessen Anfang.
4. 5 V und Masse anschließen, sie versorgen über die Kette alle Stücke:
   - **Mit LiPo-Akku:** aus der Akkuleitung durch die Öffnung in der Rückwand an das untere
     Ende von Stück 2. Neben der Öffnung liegen beide Litzen auf einem Sattel: Kabelbinder
     (2,5 mm breit) durch den Tunnel darunter fädeln, über den Litzen festziehen, den Kopf
     seitlich neben den Sattel legen. Er fängt den Zug ab.
   - **Mit Powerbank:** direkt von der Platine an das obere Ende von Stück 3, siehe
     [Variante mit Powerbank](#variante-mit-powerbank).

**Statusanzeige ([Firmware](../arduino/KlipperTablet)):** 16 LEDs hinter 8 Segmenten, je zwei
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
Schacht, direkt an einem Stahlring außen auf der Rückwand. Sie lässt sich ohne
Werkzeug wechseln. Dicke am Schacht 36 mm, Neigung 29°.

- Der Schacht passt für eine Powerbank mit 104 × 68,1 × 18 mm (gemessen, 0,5 mm Spiel
  je Seite), Ringmitte 30 mm vom Ende ohne Anschlüsse. Die Lage der Buchsen
  passt nach einem Probedruck (`PORT_A` und `PORT_C` in `gehaeuse_powerbank.py`).
  Das Gehäuse des USB-A-Steckers darf bis 20 mm breit sein.
- Versorgung: selbst gelötetes Kabel aus einem alten USB-A-Kabel (Stecker ragt
  höchstens 25 mm heraus) und einem USB-C-Lötstecker mit zwei Litzen (Gehäuse
  10,3 × 12 mm), dazwischen 12 bis 15 cm. Rot (5 V) an Rot, Schwarz (Masse) an
  Schwarz, Datenleitungen und Schirm isolieren. Vor dem Anstecken Polung und
  Kurzschluss messen. Das Kabel läuft hinter dem Bügel entlang.
- Der Einschaltknopf der Powerbank liegt in der oberen Griffmulde (Lage: `BUTTON` im Skript).
- Laden über USB-C der Powerbank bei ausgeklapptem Bügel, oder Powerbank abnehmen.
- In die Buchse `BAT` kommt nichts. **Niemals die 5 V der Powerbank an `BAT` legen.**
- Die LEDs bekommen 5 V von der Rückseite der Platine: 5 V an der Diode `D3` (Seite ohne
  Strich), Masse am Minus-Bein von `BAT`. Vorher bei angestecktem USB nachmessen, dann
  stromlos löten. Nicht mit `D5` verwechseln, und das Plus-Bein von `BAT` nicht berühren.
  Die Rückwand hat hier deshalb keine Kabelöffnung.

  ![5 V und Masse auf der Platine](bilder/led_5v.jpg)

- BOOT und RESET sind bei ausgeklapptem Bügel erreichbar.

Front wie oben (`gehaeuse/front*`). Rückwand, Schacht und Bügel liegen in `powerbank/`:
Rückwand und Bügel mit der Außenseite aufs Bett, der Schacht mit der Seite zur
Rückwand. Ohne Stützen. Für Drucker mit nur einer Farbe gibt es den Bügel ohne Akzent
als `buegel_einfarbig`, die Pause für den Magneten bleibt gleich.

Schrauben wie oben, die 4× M3×6 halten hier den Schacht. Statt des LiPo-Akkus
kommt ein selbstklebender Stahlring für MagSafe dazu (außen 55 mm, innen 45 mm,
0,5 mm dick). Den Bügel halten hier zwei Neodym-Magnete 12 × 4 mm statt der vier
kleinen: einer im Zapfen am Bügel, einer innen in der Rückwand. Beide werden
eingedruckt: Rückwand nach 5,0 mm und Bügel nach 17,4 mm anhalten, Magnet einlegen
(im Bügel mit einem Tropfen Kleber), er darf nicht überstehen, dann weiterdrucken.
Polung: Die zwei Seiten, die sich anziehen, müssen beim Bügel nach oben und bei der
Rückwand nach unten zeigen.

Der Stahlring wird von außen in die 0,4 mm tiefe Mulde der Rückwand geklebt (`RING_DEEP`
im Skript), die blanke Seite zeigt zur Powerbank. Er steht etwa 0,1 mm vor, damit er
sicher anliegt: Im Versuch hielt er noch durch zwei Blatt Papier (etwa 0,2 mm), durch
drei nicht mehr. Eine Wand dazwischen ist deshalb nicht möglich.

![Rückwand und Schacht von hinten mit Stahlring, ohne Powerbank](bilder/powerbank_ring.png)

```bash
/Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd klipper_tablet/gehaeuse_powerbank.py
```

## Erster Entwurf

Der erste, schlichtere Entwurf liegt in [entwurf_1](entwurf_1/).
