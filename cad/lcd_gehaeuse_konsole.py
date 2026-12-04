# Gehaeuse fuer das Moonraker-LCD-Statusdisplay - Variante "Konsole"
#   Optik angelehnt an die Bedienfelder aus Star Trek (LCARS): Rahmen aus Balken mit
#   grossen Boegen ("Ellenbogen") oben und unten links, abgerundete Tasten-Felder,
#   runde Ecken. Keine Logos oder Schriftzuege.
#   Innen gleich wie cad/lcd_gehaeuse.py (gleiche Bauteile, gleicher Halter), aussen:
#   - Ecken links 13 mm, rechts 6 mm gerundet, Front- und Deckelkante gerundet mit
#     45-Grad-Auslauf zum Druckbett
#   - Displayfenster mit runden Ecken, Ring um den Drehgeber, runder Knopf
#   - Die Felder sind als V-Rillen umrissen (45 Grad, druckt ohne Stuetzen). Wer mag,
#     malt die Felder in Orange/Violett/Blau aus.
#   - LCD 2004 mit I2C-Adapter (PCF8574), Drehgeber HW-040 / KY-040, Arduino Nano
#   - Halter fuer 3030- oder 2020-Nutprofil, Display nach oben geneigt
#
# Ausfuehren in FreeCAD (Python-Konsole):
#   p = "/pfad/zu/cad/lcd_gehaeuse_konsole.py"; exec(open(p).read(), {"__file__": p, "__name__": "__main__"})
# oder ohne Oberflaeche:
#   /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd cad/lcd_gehaeuse_konsole.py
# Die Dateien landen in cad/konsole/.
#
# Koordinaten des Gehaeuses: x nach rechts, y nach hinten, z nach oben.
# y = 0 ist die Innenseite der Front, x = 0 / z = 0 die Innenseiten links / unten.
# Alle Masse in mm. Die mit "MESSEN" markierten Werte am eigenen Teil pruefen.

import math
import os

import FreeCAD as App
import Part
from FreeCAD import Placement, Rotation
from FreeCAD import Vector as V

# ------------------------------------------------------------------ Parameter
WALL = 2.4            # Seitenwaende
FRONT = 2.4           # Frontplatte
LID = 2.4             # Deckelplatte
LIP = 7.0             # Steg des Deckels, der ins Gehaeuse greift
FIT = 0.2             # Spiel zwischen Deckelsteg und Gehaeuse
CORNERS = (13.0, 6.0, 6.0, 13.0)       # Radien der Aussenecken: unten links, unten rechts,
                                       # oben rechts, oben links (oben links sitzen innen die
                                       # I2C-Stecker, mehr als 13 mm geht dort nicht)
FRONT_ROUND = 3.0     # Rundung der Frontkante ringsum
LID_ROUND = 1.5       # Rundung der Deckelkante ringsum
GROOVE = (1.6, 0.8)   # Rillen: Breite, Tiefe (V-Form, 45 Grad)

# LCD 2004
PCB_W, PCB_H, PCB_T = 98.0, 60.0, 1.6
HOLE_DX, HOLE_DZ = 93.0, 55.0          # Lochabstand der Befestigungsloecher
BEZEL_W, BEZEL_H = 97.0, 40.0
BEZEL_T = 10.0        # Hoehe des schwarzen Rahmens ueber der Platine (gemessen) = Hoehe der Dome
DOME_D = 7.5          # Dome fuer die Displayplatine
INSERT_D = 4.0        # Loch fuer Gewindeeinsatz M3 (z.B. M3 x 5,7, Aussen-D 4,6)
INSERT_DEPTH = 6.5    # Lochtiefe (Einsatzlaenge + 0,8)
VA_W, VA_H = 76.0, 25.2                # sichtbare Flaeche
WIN_MARGIN = 0.8      # Fenster etwas groesser als die sichtbare Flaeche
WIN_CHAMFER = 1.8     # Fase aussen am Fenster
WIN_RADIUS = 3.0      # Eckradius des Fensters (innen)
BACKPACK = (41.5, 19.0, 12.0)          # I2C-Adapter inkl. Poti (B x H x Tiefe)
I2C_SPACE = 20.0      # Platz links fuer die Stifte des I2C-Adapters mit Dupont-Steckern

# Innenraum
GAP = 2.0             # Abstand Displayplatine - rechtes Fach
RIGHT_W = 36.0        # rechtes Fach (Drehgeber, Nano)
IN_H = 64.0
IN_D = 32.0

# Drehgeber HW-040 / KY-040
ENC_Z = 42.0          # Hoehe der Achse ueber dem Innenboden
ENC_HOLE = 7.4        # Hals 7 mm (gemessen) + Spiel
ENC_SINK = 1.0        # 45-Grad-Senkung um das Loch
ENC_RING = 10.5       # Ring-Rille um den Knopf (Radius)
# Achse HW-040 (gemessen): 16 mm ab Drehgebergehaeuse, davon 7 mm Hals (Gewinde) und
# 9 mm 6-mm-Achse, deren obere 6 mm abgeflacht sind (D-Achse)
SHAFT_D, SHAFT_LEN = 6.0, 9.0
NECK_D, NECK_LEN = 7.0, 7.0
D_FLAT = 4.5          # Mass ueber Flaeche und Rundung
D_LEN = 6.0
D_TOL = 0.5           # D-Loch faengt so viel spaeter an als die Abflachung
# Knopf (rund, mit Griffrillen)
KNOB_R = 8.5          # Radius
KNOB_GAP = 1.0        # Luft zur Front (Druckschalter des Drehgebers braucht Weg)
KNOB_TOP = 1.5        # Material ueber dem Achsende
KNOB_FIT = 0.075      # Spiel je Seite im D-Loch (Presssitz; bei Bedarf anpassen)
KNOB_CHAMFER = 1.5
KNOB_GRIP = 16        # Anzahl Griffrillen
ENC_BOARD = (19.0, 26.0)               # Platine B x H (gemessen), Stifte (gewinkelt) unten
ENC_TOP = 10.0        # Achse bis Oberkante der Platine
ENC_BODY = (12.0, 6.5)                 # Drehgebergehaeuse Kante, Hoehe ueber der Platine (gemessen)
ENC_FIT = 0.2         # Spiel zwischen Drehgebergehaeuse und Rahmen
ENC_COLLAR = (1.5, 2.0)                # Rahmen um das Gehaeuse (Breite, Hoehe) = Verdrehschutz,
                                       # unten offen fuer den Dupont-Stecker
PLUG = (13.0, 6.5, 21.0)               # Dupont-Stecker auf der Vorderseite der Platine (B, Hoehe, Laenge ab Platinenende+5)
PLUG_RELIEF = 0.5     # Freiraum in der Front unter dem Stecker
CLAMP_DX = 14.0       # Dome fuer den Klemmbuegel links/rechts der Achse
CLAMP_GAP = 0.5       # Dome etwas kuerzer, damit der Buegel sicher auf die Platine drueckt
CLAMP_T = 4.0         # Dicke des Buegels
CLAMP_H = 22.0        # Hoehe des Buegels
CLAMP_POCKET = (15.0, 17.0, 2.0)       # Freiraum fuer die Loetstellen des Drehgebers

# Arduino Nano (steht hochkant, Bauteilseite nach rechts, USB unten)
NANO_L, NANO_W = 43.2, 18.6
NANO_Z0 = 2.0         # Unterkante der Platine ueber dem Innenboden
NANO_CLEAR = 10.0     # Platz auf der Bauteilseite (ICSP-Stifte)
USB_HOLE = (14.0, 12.0)                # Durchbruch im Boden fuer den Mini-USB-Stecker
# laut Foto: USB-Buchse buendig mit der Platinenkante, ca. 4,5 mm hoch;
# Stiftleisten (Stiftseite) beginnen fast buendig an der USB-Kante und enden 0,8 mm vor der oberen Kante
USB_H = 4.5
HEADER_GAP = (0.3, 0.8)                # freier Rand unten (USB-Ende) / oben
NANO_GRIP = (1.5, 0.5)                 # wie weit die Schienen unten / oben die Platine fassen
TOP_BLOCK = (8.0, 6.0)                 # Halter oben/unten: Breite auf der Stiftseite, Hoehe ueber der Platine (oben)
NANO_CLAMP = (7.0, 7.0)                # Klemme: Tiefe vor der Platine, Hoehe
# ICSP (2x3) auf der Stiftseite, mitten in der Breite, reicht laut Foto fast bis an die obere Kante
ICSP = (7.8, 0.2, 8.5)                 # Breite quer zur Platine, Abstand zur oberen Kante, Stiftlaenge

# Wemos D1 Mini Pro statt Nano (eigener Deckel "deckel_d1", dazu "d1_rahmen").
# Die Platine liegt flach am Deckel im rechten Fach, Bauteilseite zum Deckel, USB unten,
# Stifte nach vorne. Fotos: Stiftleisten auf der Unterseite, Keramikantenne oben.
D1_L, D1_W, D1_T = 34.2, 25.6, 1.2     # Platine Laenge (z), Breite (x), Dicke (MESSEN)
D1_RIGHT = 3.0        # Abstand der Platine zur rechten Innenwand (Platz fuer den Halter)
D1_Z0 = 2.5           # Unterkante der Platine ueber dem Innenboden
D1_BACK = 21.5        # y der Bauteilseite (USB mittig ueber dem Bodenloch)
D1_USB_OFF = 13.1     # Mitte der USB-Buchse ab der Kante mit RST..3V3 (laut Foto, MESSEN)
D1_USB = (7.8, 2.8, 1.0)               # Buchse Breite, Hoehe, Ueberstand ueber die Kante
D1_PLUG = (11.0, 7.0)                  # Umspritzung des Micro-USB-Steckers (B x D)
D1_PARTS = 2.8        # hoechstes Bauteil auf der Bauteilseite (USB-Buchse)
D1_PIN_EDGE = 1.6     # Stiftreihe ab Laengskante
D1_PIN_TOP = 8.1      # oberster Stift ab der oberen (Antennen-)Kante
D1_SPACER = 2.5       # Kunststoffleiste der Stifte
D1_DUPONT = 14.0      # Dupont-Buchse
D1_LEDGE = 0.6        # Auflage der Bauteilseite an den Laengskanten (Loetstellen ab 0,8 mm)
D1_BAR = 2.0          # Dicke des Rahmens vor der Platine
D1_POST = 8.0         # Breite des linken Pfostens (Gewindeeinsaetze, Schrauben M3x8 von vorne)
# Pegelwandler (BSS138, 4 Kanaele) links neben dem Display, nah am I2C-Stecker des LCD.
# Stiftleisten LV und HV laufen waagerecht, Stifte nach vorne, Bauteilseite zum Deckel.
LS_W, LS_H, LS_T = 15.0, 13.0, 1.6     # Platine Breite (x, Stiftreihen), Hoehe (z), Dicke (MESSEN)
LS_ROW = 5.2          # Stiftreihen ab Platinenmitte (MESSEN)
LS_POS = (12.0, 33.0)                  # Mitte (x, z), zwischen den Deckelschrauben links
LS_STANDOFF = 3.5     # Abstand Bauteilseite - Deckel (Loetstellen; Tiefe fuer den Gewindeeinsatz)
LS_BAR = (4.0, 2.0)   # Klemmsteg vor der Platine: Hoehe zwischen den Stiftleisten, Dicke

# Halter fuer Nutprofil
TILT = 20.0           # Neigung des Displays nach oben (Grad)
GAP_TOP = 10.0        # Abstand Profil - Deckel an der Oberkante des Profils
ARM_UP, ARM_DOWN = 10.0, 45.0          # Anlage am Deckel ueber / unter der Profiloberkante
BR_W = 60.0
ANCHOR_Z = 54.0       # Hoehe (Gehaeuse-z) auf Hoehe der Profiloberkante
BOLT_SPACING = 30.0   # Abstand der beiden Schrauben ins Profil
# Das fertige Gehaeuse wird am Halter eingehaengt: zwei M3-Schrauben stehen aus dem
# Halter heraus, der Deckel hat Schluesselloecher. Kopf durch das grosse Loch, dann
# rutscht das Gehaeuse nach unten und haengt an den Koepfen.
KEY_HEAD = 6.6        # grosses Loch (Kopf M3 Zylinder/Linse bis 6 mm)
KEY_TRAVEL = 7.5      # Weg vom grossen Loch bis zur Endlage
SCREW_HEAD = (5.5, 3.0)                # Kopf M3 (Durchmesser, Hoehe) fuer die Kontrolle
# Profilvarianten. Gedruckter Dreh-Nutenstein (statt Hammermutter): durch den Schlitz
# stecken, 90 Grad drehen; die Schraube schneidet ihr Gewinde selbst.
# MESSEN am eigenen Profil: SLOT_OPEN (Schlitzbreite), SLOT_LIP (Dicke der Nutstege),
# SLOT_INNER (Breite der Nut hinter den Stegen).
PROFILES = {
    "3030": dict(PROFILE=30.0, SLOT_OPEN=8.2, SLOT_LIP=2.2, SLOT_INNER=16.5, SLOT_DEPTH=9.0,
                 SLOT_KEY=7.6, KEY_H=2.0,            # Fuehrungssteg in der Nut
                 TNUT_W=7.4, TNUT_T=4.0,             # Nutenstein: schmale Seite, Dicke
                 BOLT="M5", BOLT_CLEAR=5.5, BOLT_HEAD=10.0, NUT_CORE=4.2,
                 HNUT_LEN=16.0),                     # Hammermutter: Laenge der Aussparung
    "2020": dict(PROFILE=20.0, SLOT_OPEN=6.2, SLOT_LIP=1.8, SLOT_INNER=11.0, SLOT_DEPTH=6.1,
                 SLOT_KEY=5.6, KEY_H=1.5,
                 TNUT_W=5.6, TNUT_T=3.0,             # gedruckter Nutenstein: M4 (M5 zu dick)
                 BOLT="M5", BOLT_CLEAR=5.5, BOLT_HEAD=10.0, NUT_CORE=3.3,  # Halter: M5 (Hammermutter) oder M4
                 HNUT_LEN=14.0),
}
# Hammermuttern haben oben einen Fuehrungshals, der im Nutschlitz sitzt. Dort ist im
# Fuehrungssteg des Halters eine Aussparung (HNUT_LEN lang, MESSEN: Laenge der Mutter
# + 2 mm), dazu eine flache Mulde im Halter, falls der Hals etwas aus der Nut ragt.
HNUT_PROUD = 0.6
PROFILE_TYPE = "3030"  # Profil in der Baugruppe; Halter und Nutenstein werden fuer alle exportiert


def use_profile(name):
    globals().update(PROFILES[name])


use_profile(PROFILE_TYPE)
M3_PILOT = 2.5        # Kernloch fuer M3-Schrauben (selbstschneidend in PLA/PETG)
M3_CLEAR = 3.4

EXPORT_DIR = (os.path.join(os.path.dirname(os.path.abspath(__file__)), "konsole")
              if "__file__" in globals() else None)

# ------------------------------------------------------------------ abgeleitet
IN_W = I2C_SPACE + PCB_W + GAP + RIGHT_W
PCB_X = I2C_SPACE
PCB_Z = (IN_H - PCB_H) / 2
LCD_CX = PCB_X + PCB_W / 2
LCD_CZ = PCB_Z + PCB_H / 2
ENC_X = PCB_X + PCB_W + GAP + RIGHT_W / 2
NANO_X = IN_W - NANO_CLEAR - PCB_T      # linke Seite (Stiftseite) der Nano-Platine
NANO_Y = IN_D - NANO_W                  # Nano liegt am Deckel an
NANO_YC = NANO_Y + NANO_W / 2
NANO_Z1 = NANO_Z0 + NANO_L
USB_X = NANO_X + PCB_T + 2.0
D1_X1 = IN_W - D1_RIGHT                 # rechte Kante (Reihe RST..3V3)
D1_X0 = D1_X1 - D1_W                    # linke Kante (Reihe TX..5V)
D1_Z1 = D1_Z0 + D1_L
D1_FRONT = D1_BACK - D1_T               # Stiftseite
D1_USB_X = D1_X1 - D1_USB_OFF
D1_USB_Y = D1_BACK + D1_USB[1] / 2
D1_HOLE_X0 = min(USB_X - USB_HOLE[0] / 2, D1_USB_X - D1_PLUG[0] / 2 - 0.5)
SCREW_Y = IN_D - LIP / 2
SCREW_ZL = (18.0, 49.0)                # Deckelschrauben links (Platz fuer die grosse Ecke)
SCREW_ZR = (15.0, 49.0)                # rechts
BR_X0 = LCD_CX - BR_W / 2
BR_SCREW_Z = (ANCHOR_Z, ANCHOR_Z - 35.0)


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def cyl(r, p, d, h):
    return Part.makeCylinder(r, h, p, d)


def fuse(shapes):
    result = shapes[0]
    for s in shapes[1:]:
        result = result.fuse(s)
    return result.removeSplitter()


def round_y_edges(shape, r):
    edges = []
    for e in shape.Edges:
        if len(e.Vertexes) == 2:
            d = e.Vertexes[1].Point - e.Vertexes[0].Point
            if abs(d.y) > 0.99 * d.Length:
                edges.append(e)
    return shape.makeFillet(r, edges)


def radii(r, d=0.0):
    """Eckradien als Tupel (unten links, unten rechts, oben rechts, oben links), um d kleiner."""
    if not isinstance(r, (tuple, list)):
        r = (r,) * 4
    return tuple(max(c - d, 0.2) for c in r)


def rrect_wire(x0, x1, z0, z1, r, y):
    """Rechteck mit runden Ecken in der Ebene y; r = Radius oder (ul, ur, or, ol)."""
    bl, br, tr, tl = radii(r)
    k = 1.0 - 1.0 / math.sqrt(2.0)
    segs = [Part.LineSegment(V(x0 + bl, y, z0), V(x1 - br, y, z0)),
            Part.Arc(V(x1 - br, y, z0), V(x1 - br * k, y, z0 + br * k), V(x1, y, z0 + br)),
            Part.LineSegment(V(x1, y, z0 + br), V(x1, y, z1 - tr)),
            Part.Arc(V(x1, y, z1 - tr), V(x1 - tr * k, y, z1 - tr * k), V(x1 - tr, y, z1)),
            Part.LineSegment(V(x1 - tr, y, z1), V(x0 + tl, y, z1)),
            Part.Arc(V(x0 + tl, y, z1), V(x0 + tl * k, y, z1 - tl * k), V(x0, y, z1 - tl)),
            Part.LineSegment(V(x0, y, z1 - tl), V(x0, y, z0 + bl)),
            Part.Arc(V(x0, y, z0 + bl), V(x0 + bl * k, y, z0 + bl * k), V(x0 + bl, y, z0))]
    return Part.Wire([s.toShape() for s in segs])


def rrect_wire_c(cx, y, cz, w, h, r):
    return rrect_wire(cx - w / 2, cx + w / 2, cz - h / 2, cz + h / 2, r, y)


def rounded_box(x0, x1, y0, y1, z0, z1, r):
    """Quader mit runden Kanten in Tiefenrichtung (y)."""
    return Part.Face(rrect_wire(x0, x1, z0, z1, r, y0)).extrude(V(0, y1 - y0, 0))


def face_edges(shape, y):
    return [e for e in shape.Edges if all(abs(v.Point.y - y) < 1e-6 for v in e.Vertexes)]


def soft_edge(shape, y, sign, r, outline):
    """Rundet die Kanten der Flaeche bei y (Radius r). sign zeigt von der Flaeche ins
    Material. Diese Flaeche liegt beim Druck auf dem Bett: Der untere Teil der Rundung
    waere ein flacher Ueberhang, deshalb laeuft sie unter 45 Grad aus (Tropfenform).
    outline = (x0, x1, z0, z1, eckradius) der Flaeche vor dem Runden."""
    soft = shape.makeFillet(r, face_edges(shape, y))
    x0, x1, z0, z1, rc = outline
    a = (2.0 - math.sqrt(2.0)) * r            # Einzug am Bett
    t = (1.0 - 1.0 / math.sqrt(2.0)) * r      # Hoehe und Einzug des Tangentenpunkts
    wa = rrect_wire(x0 + a, x1 - a, z0 + a, z1 - a, radii(rc, a), y)
    wb = rrect_wire(x0 + t, x1 - t, z0 + t, z1 - t, radii(rc, t), y + sign * t)
    return soft.fuse(Part.makeLoft([wa, wb], True, True)).removeSplitter()


def inner(fit=0.0, y0=-1.0, y1=None):
    """Innenraum mit runden Ecken (konzentrisch zu den Aussenecken), um fit verkleinert."""
    y1 = IN_D + 1.0 if y1 is None else y1
    return rounded_box(fit, IN_W - fit, y0, y1, fit, IN_H - fit, radii(CORNERS, WALL + fit))


def groove_path(segs):
    """V-Rille in der Frontflaeche entlang eines Pfads aus Linien ("L", a, b) und
    Boegen ("A", mitte, radius, winkel_von, winkel_bis) in Grad, gegen den Uhrzeigersinn
    von +x nach +z. An den Knicken fuellt ein Kegel die Ecke."""
    w, d = GROOVE
    hw = w / 2 + 0.01
    y0, y1 = -FRONT - 0.01, -FRONT + d
    out = []
    for sg in segs:
        if sg[0] == "L":
            (ax, az), (bx, bz) = sg[1], sg[2]
            ex, ez = bx - ax, bz - az
            ln = math.hypot(ex, ez)
            nx, nz = ez / ln * hw, -ex / ln * hw
            tri = Part.Face(Part.makePolygon([V(ax + nx, y0, az + nz), V(ax - nx, y0, az - nz),
                                              V(ax, y1, az), V(ax + nx, y0, az + nz)]))
            out.append(tri.extrude(V(ex, 0, ez)))
            start = (ax, az)
        else:
            (cx, cz), r, a0, a1 = sg[1], sg[2], sg[3], sg[4]
            lo, span = (a0, a1 - a0) if a1 > a0 else (a1, a0 - a1)
            c, sn = math.cos(math.radians(lo)), math.sin(math.radians(lo))
            tri = Part.Face(Part.makePolygon([V(cx + (r - hw) * c, y0, cz + (r - hw) * sn),
                                              V(cx + (r + hw) * c, y0, cz + (r + hw) * sn),
                                              V(cx + r * c, y1, cz + r * sn),
                                              V(cx + (r - hw) * c, y0, cz + (r - hw) * sn)]))
            out.append(tri.revolve(V(cx, 0, cz), V(0, -1, 0), span))
            start = (cx + r * math.cos(math.radians(a0)), cz + r * math.sin(math.radians(a0)))
        out.append(Part.makeCone(hw, 0, d + 0.01, V(start[0], y0, start[1]), V(0, 1, 0)))
    return fuse(out)


def pill(x0, x1, z0, z1, left=True, right=True):
    """Feld mit halbrunden (oder geraden) Enden als Rillenpfad."""
    r = (z1 - z0) / 2
    zc = (z0 + z1) / 2
    xl, xr = (x0 + r if left else x0), (x1 - r if right else x1)
    segs = [("L", (xl, z0), (xr, z0))]
    segs.append(("A", (xr, zc), r, -90, 90) if right else ("L", (xr, z0), (xr, z1)))
    segs.append(("L", (xr, z1), (xl, z1)))
    segs.append(("A", (xl, zc), r, 90, 270) if left else ("L", (xl, z1), (xl, z0)))
    return segs


def decor_paths():
    """Felder der Front: Ellenbogen oben links (Balken links und oben), Ellenbogen unten
    links (Balken links und unten), Tasten unten und oben rechts, Ring um den Drehgeber."""
    xa, xb = 4.0, 18.0                       # linker Balken
    # oben: Balken z 52..61, Ellenbogen aussen R14, innen r5, Ende rund bei x 118
    t0, t1, R, r, z_lo = 52.0, 61.0, 14.0, 5.0, 16.5
    re = (t1 - t0) / 2
    xe = 118.0 - re
    top = [("L", (xa, z_lo), (xa, t1 - R)),
           ("A", (xa + R, t1 - R), R, 180, 90),
           ("L", (xa + R, t1), (xe, t1)),
           ("A", (xe, t0 + re), re, 90, -90),
           ("L", (xe, t0), (xb + r, t0)),
           ("A", (xb + r, t0 - r), r, 90, 180),
           ("L", (xb, t0 - r), (xb, z_lo)),
           ("L", (xb, z_lo), (xa, z_lo))]
    # unten: Balken z 2..9 bis x 58, Ellenbogen aussen R10, innen r3
    b0, b1, Rb, rb, z_hi, x_end = 2.0, 9.0, 10.0, 3.0, 12.5, 58.0
    bottom = [("L", (xa, z_hi), (xa, b0 + Rb)),
              ("A", (xa + Rb, b0 + Rb), Rb, 180, 270),
              ("L", (xa + Rb, b0), (x_end, b0)),
              ("L", (x_end, b0), (x_end, b1)),
              ("L", (x_end, b1), (xb + rb, b1)),
              ("A", (xb + rb, b1 + rb), rb, 270, 180),
              ("L", (xb, b1 + rb), (xb, z_hi)),
              ("L", (xb, z_hi), (xa, z_hi))]
    keys = [pill(62.0, 100.0, b0, b1, False, False), pill(104.0, 152.0, b0, b1, False, True),
            pill(124.0, 152.0, 55.0, 61.0)]
    ring = [("A", (ENC_X, ENC_Z), ENC_RING, 0, 360)]
    return [top, bottom] + keys + [ring]


def holes():
    x0 = LCD_CX - HOLE_DX / 2
    z0 = LCD_CZ - HOLE_DZ / 2
    return [(x0, z0), (x0 + HOLE_DX, z0), (x0, z0 + HOLE_DZ), (x0 + HOLE_DX, z0 + HOLE_DZ)]


def clamp_x():
    return (ENC_X - CLAMP_DX, ENC_X + CLAMP_DX)


def enc_board_back():
    """y der Rueckseite der Drehgeberplatine (Gehaeuse liegt an der Front an)."""
    return ENC_BODY[1] + PCB_T


def plug_z():
    """z-Bereich des Dupont-Steckers: von unterhalb der Platine bis knapp unter den Rahmen."""
    bottom = ENC_Z + ENC_TOP - ENC_BOARD[1]
    top = min(bottom + 5.0, ENC_Z - ENC_BODY[0] / 2 - ENC_FIT - 0.5)
    return top - PLUG[2], top


# ------------------------------------------------------------------ Klemmbuegel
# Drueckt die Platine des Drehgebers von hinten gegen die Front,
# 2x M3x8 in Gewindeeinsaetze der Dome.
def make_clamp():
    y0 = enc_board_back()
    half = CLAMP_DX + DOME_D / 2
    bar = box(ENC_X - half, ENC_X + half, y0, y0 + CLAMP_T, ENC_Z - CLAMP_H / 2, ENC_Z + CLAMP_H / 2)
    pw, ph, pd = CLAMP_POCKET
    bar = bar.cut(box(ENC_X - pw / 2, ENC_X + pw / 2, y0 - 1, y0 + pd, ENC_Z - ph / 2, ENC_Z + ph / 2))
    for x in clamp_x():
        bar = bar.cut(cyl(M3_CLEAR / 2, V(x, y0 - 1, ENC_Z), V(0, 1, 0), CLAMP_T + 2))
    return bar.removeSplitter()


# ------------------------------------------------------------------ Gehaeuse
def outline():
    return (-WALL, IN_W + WALL, -WALL, IN_H + WALL, CORNERS)


def make_shell():
    x0, x1, z0, z1, rc = outline()
    outer = soft_edge(rounded_box(x0, x1, -FRONT, IN_D, z0, z1, rc), -FRONT, 1, FRONT_ROUND, outline())
    # Innenraum: Ecken und Frontkante konzentrisch gerundet, damit die Wand ueberall gleich dick ist
    cavity = inner(0.0, 0.0)
    cavity = cavity.makeFillet(FRONT_ROUND - FRONT, face_edges(cavity, 0.0))
    shell = outer.cut(cavity)
    # Dome fuer die Displayplatine
    domes = [cyl(DOME_D / 2, V(x, -0.5, z), V(0, 1, 0), BEZEL_T + 0.5) for x, z in holes()]
    # Dome fuer den Klemmbuegel des Drehgebers
    clamp_h = enc_board_back() - CLAMP_GAP
    domes += [cyl(DOME_D / 2, V(x, -0.5, ENC_Z), V(0, 1, 0), clamp_h + 0.5) for x in clamp_x()]
    # U-Rahmen um das Drehgebergehaeuse (oben, links, rechts)
    i = ENC_BODY[0] / 2 + ENC_FIT
    o = i + ENC_COLLAR[0]
    ch = ENC_COLLAR[1]
    domes += [box(ENC_X - o, ENC_X + o, -0.5, ch, ENC_Z + i, ENC_Z + o),
              box(ENC_X - o, ENC_X - i, -0.5, ch, ENC_Z - i, ENC_Z + o),
              box(ENC_X + i, ENC_X + o, -0.5, ch, ENC_Z - i, ENC_Z + o)]
    shell = fuse([shell] + domes)
    cuts = [cyl(INSERT_D / 2, V(x, BEZEL_T - INSERT_DEPTH, z), V(0, 1, 0), INSERT_DEPTH + 0.1)
            for x, z in holes()]
    cuts += [cyl(INSERT_D / 2, V(x, clamp_h - INSERT_DEPTH, ENC_Z), V(0, 1, 0), INSERT_DEPTH + 0.1)
             for x in clamp_x()]
    # Displayfenster mit runden Ecken und Fase
    ww, wh = VA_W + 2 * WIN_MARGIN, VA_H + 2 * WIN_MARGIN
    c = WIN_CHAMFER + 0.01
    window = Part.makeLoft([
        rrect_wire_c(LCD_CX, -FRONT - 0.01, LCD_CZ, ww + 2 * c, wh + 2 * c, WIN_RADIUS + c),
        rrect_wire_c(LCD_CX, -FRONT + WIN_CHAMFER, LCD_CZ, ww, wh, WIN_RADIUS)], True, True)
    cuts.append(window)
    cuts.append(Part.Face(rrect_wire_c(LCD_CX, -FRONT + WIN_CHAMFER - 0.01, LCD_CZ, ww, wh, WIN_RADIUS))
                .extrude(V(0, FRONT - WIN_CHAMFER + 0.51, 0)))
    # Drehgeber: Loch fuer den Hals mit Senkung, Zierrille, Freiraum fuer den Dupont-Stecker
    cuts.append(cyl(ENC_HOLE / 2, V(ENC_X, -FRONT - 1, ENC_Z), V(0, 1, 0), FRONT + 2))
    s = ENC_SINK + 0.01
    cuts.append(Part.makeCone(ENC_HOLE / 2 + s, ENC_HOLE / 2, s, V(ENC_X, -FRONT - 0.01, ENC_Z), V(0, 1, 0)))
    # Felder und Ring als Rillen
    cuts += [groove_path(pth) for pth in decor_paths()]
    z0, z1 = plug_z()
    cuts.append(box(ENC_X - PLUG[0] / 2 - 0.5, ENC_X + PLUG[0] / 2 + 0.5, -PLUG_RELIEF, 0.01, z0 - 0.5, z1 + 0.5))
    # Schrauben Deckel (seitlich)
    for z in SCREW_ZL:
        cuts.append(cyl(M3_CLEAR / 2, V(-WALL - 1, SCREW_Y, z), V(1, 0, 0), WALL + 2))
    for z in SCREW_ZR:
        cuts.append(cyl(M3_CLEAR / 2, V(IN_W - 1, SCREW_Y, z), V(1, 0, 0), WALL + 2))
    # USB-Stecker des Nano. Das Loch reicht bis in die runde Innenecke unten rechts,
    # dort so hoch ausschneiden, dass die Rundung nicht in den Stecker ragt.
    hx = USB_X + USB_HOLE[0] / 2
    ri = CORNERS[1] - WALL
    top = 0.5
    if hx > IN_W - ri:
        top = max(top, ri - math.sqrt(ri * ri - (hx - (IN_W - ri)) ** 2) + 0.3)
    cuts.append(box(D1_HOLE_X0, hx,
                    NANO_YC - USB_HOLE[1] / 2, NANO_YC + USB_HOLE[1] / 2, -WALL - 1, top))
    for c in cuts:
        shell = shell.cut(c)
    return shell.removeSplitter()


# ------------------------------------------------------------------ Deckel
def notch(x0, x1, y_front, y_back, z0, z1):
    """Aussparung in einer Nano-Schiene. Die Seite zum vorderen Schienenende ist
    um 45 Grad abgeschraegt, damit es beim Druck (Deckel liegt aussen unten) keinen
    Ueberhang gibt."""
    pts = [V(x0, y_back, z0), V(x0, y_front, z0), V(x1, y_front - (x1 - x0), z0), V(x1, y_back, z0)]
    return Part.Face(Part.makePolygon(pts + [pts[0]])).extrude(V(0, 0, z1 - z0))


def make_lid(mcu="nano"):
    x0, x1, z0, z1, rc = outline()
    plate = soft_edge(rounded_box(x0, x1, IN_D, IN_D + LID, z0, z1, rc), IN_D + LID, -1, LID_ROUND, outline())
    lip = inner(FIT, IN_D - LIP, IN_D + 0.5).cut(inner(FIT + 1.6, IN_D - LIP - 1, IN_D + 1))
    parts = []
    for z in SCREW_ZL:
        parts.append(box(FIT, 5.0, IN_D - LIP, IN_D + 0.5, z - 3.5, z + 3.5))
    for z in SCREW_ZR:
        parts.append(box(IN_W - 5.0, IN_W - FIT, IN_D - LIP, IN_D + 0.5, z - 3.5, z + 3.5))
    # Halter fuer den Nano (Platine wird von vorne eingeschoben, dann sitzt vorne die Nano-Klemme)
    # unten: Sockel unter der Platine, reicht nach vorne bis unter die Klemme. Seitlich
    # neben der Platine ist kein Platz: Die Stiftleisten reichen fast bis an die untere
    # Kante, die Loetstellen auf der Bauteilseite auch. Rechts fuehrt eine Leiste die
    # USB-Buchse (Anschlag nach rechts), darueber laeuft die Schraube der Klemme.
    cd, ch = NANO_CLAMP
    sx, sz = nano_clamp_screw()
    usb_r = NANO_X + PCB_T + USB_H
    bottom = box(NANO_X - TOP_BLOCK[0], NANO_X + PCB_T - 0.3, NANO_Y - cd, IN_D + 0.5, 0.3, NANO_Z0)
    bottom = bottom.fuse(box(NANO_X + PCB_T - 0.3, IN_W - FIT, NANO_YC + 5.5, IN_D + 0.5, 0.3, NANO_Z0))
    bottom = bottom.fuse(box(usb_r + 0.2, IN_W - FIT, NANO_Y + 0.2, IN_D + 0.5, 0.3, sz - M3_CLEAR / 2 - 0.3))
    # oben: kraeftiger Block ueber der Platinenkante bis an den rechten Deckelsteg.
    # Er fasst die Platine nur 0,5 mm, weil die Stiftleisten bis 0,8 mm an die Kante
    # reichen, und nur hinten am Deckel: Der ICSP-Stecker sitzt auf der Stiftseite
    # dicht an der Kante und wandert beim Einschieben ueber die ganze vordere Breite.
    zt = NANO_Z1 + 0.3
    zg = NANO_Z1 - NANO_GRIP[1]
    yt = NANO_Y + 1.0                     # Abstand zum Klemmbuegel des Drehgebers
    yf = NANO_YC + ICSP[0] / 2 + 0.8      # hinter dem ICSP-Stecker
    top = box(NANO_X - 0.2, IN_W - FIT, yt, IN_D + 0.5, zt, NANO_Z1 + TOP_BLOCK[1])
    top = top.fuse(box(NANO_X - TOP_BLOCK[0], NANO_X - 0.2, yf, IN_D + 0.5, zg, NANO_Z1 + TOP_BLOCK[1]))
    top = top.fuse(box(NANO_X + PCB_T + 0.2, NANO_X + PCB_T + 2.0, yf, IN_D + 0.5, zg, zt))
    parts += [bottom, top] if mcu == "nano" else d1_holder()
    # alles im Steg-Bereich folgt den runden Innenecken
    lid = fuse([plate, lip, fuse(parts).common(inner(FIT))])
    # Freiraum im Steg fuer USB-Buchse und Loetstellen des ICSP-Steckers
    if mcu == "nano":
        lid = lid.cut(box(NANO_X + PCB_T - 0.3, usb_r + 0.2, NANO_YC - 5.0, NANO_YC + 5.0, -1, NANO_Z0 + 10))
        lid = lid.cut(box(NANO_X + PCB_T + 0.2, IN_W, NANO_YC - 4.5, NANO_YC + 4.5, NANO_Z1 - 11, zt))
    else:
        lid = d1_lid_cuts(lid)
    for z in SCREW_ZL:
        lid = lid.cut(cyl(M3_PILOT / 2, V(-1, SCREW_Y, z), V(1, 0, 0), 6.0))
    for z in SCREW_ZR:
        lid = lid.cut(cyl(M3_PILOT / 2, V(IN_W + 1, SCREW_Y, z), V(-1, 0, 0), 6.0))
    # Durchgang fuer die Schraube der Nano-Klemme (von aussen)
    if mcu == "nano":
        lid = lid.cut(cyl(M3_CLEAR / 2, V(sx, IN_D - 1, sz), V(0, 1, 0), LID + 2))
    # Schluesselloecher zum Einhaengen am Halter (Endlage oben bei z, Kopf passt unten durch)
    for z in BR_SCREW_Z:
        zk = z - KEY_TRAVEL
        lid = lid.cut(cyl(M3_CLEAR / 2, V(LCD_CX, IN_D - 1, z), V(0, 1, 0), LID + 2))
        lid = lid.cut(box(LCD_CX - M3_CLEAR / 2, LCD_CX + M3_CLEAR / 2, IN_D - 1, IN_D + LID + 1, zk, z))
        lid = lid.cut(cyl(KEY_HEAD / 2, V(LCD_CX, IN_D - 1, zk), V(0, 1, 0), LID + 2))
    return lid.removeSplitter()


def nano_clamp_screw():
    """x, z der Schraube der Nano-Klemme: rechts neben der USB-Buchse, mitten in der Klemme."""
    return NANO_X + PCB_T + USB_H + 1.8, NANO_Z0 + NANO_CLAMP[1] / 2


# ------------------------------------------------------------------ Nano-Klemme
# Wird nach dem Einschieben des Nano von vorne angesetzt und liegt an der Vorderkante
# der Platine und der vorderen Stiftleiste an. Eine M3x30 von aussen durch den Deckel
# zieht die Klemme an und presst die Platine gegen den Deckel.
def make_nano_clamp():
    cd, ch = NANO_CLAMP
    y0, y1 = NANO_Y - cd, NANO_Y
    body = box(NANO_X - 2.0, IN_W - FIT - 0.3, y0, y1, NANO_Z0, NANO_Z0 + ch).common(inner(FIT + 0.3))
    sx, sz = nano_clamp_screw()
    body = body.cut(cyl(M3_PILOT / 2, V(sx, y0 - 1, sz), V(0, 1, 0), cd + 2))
    return body.removeSplitter()


def hang_screws(dz=0.0):
    """M3-Schrauben im Halter (Kopf innen am Deckel), um dz in z gegenueber der Endlage."""
    hd, hh = SCREW_HEAD
    return fuse([fuse([cyl(hd / 2, V(LCD_CX, IN_D - hh, z + dz), V(0, 1, 0), hh),
                       cyl(1.5, V(LCD_CX, IN_D, z + dz), V(0, 1, 0), LID + 5.3)])
                 for z in BR_SCREW_Z])


# ------------------------------------------------------------------ Wemos D1 Mini Pro
# Deckel "Deckel_D1": zwei Pfosten links und rechts der Platine mit schmalen Auflagen
# fuer die Bauteilseite. Davor sitzt der "D1_Rahmen" (oben und unten ein Steg ausserhalb
# der Stiftleisten, mit Anschlag an den Platinenenden). Rechts greift er mit zwei Zungen
# in den Pfosten, links halten ihn zwei M3x8 in Gewindeeinsaetzen. Der Stecker im USB drueckt die Platine
# gegen den oberen Anschlag.
def d1_frame_box():
    """y-Band und z-Bereiche des Rahmens."""
    y0, y1 = D1_FRONT - 0.1 - D1_BAR, D1_FRONT - 0.1
    return y0, y1, (D1_Z0 - 1.7, D1_Z0 + 5.0), (D1_Z1 - 5.0, D1_Z1 + 1.8)


def d1_screws():
    x = D1_X0 - 0.2 - D1_POST / 2
    _, _, bot, top = d1_frame_box()
    return [(x, sum(bot) / 2), (x, sum(top) / 2)]


def d1_tongues():
    """z-Bereiche der Zungen rechts."""
    return [(D1_Z0 + 0.5, D1_Z0 + 3.5), (D1_Z1 - 3.5, D1_Z1 - 0.5)]


def d1_holder():
    y0, y1, bot, top = d1_frame_box()
    zt = top[1]
    xl = D1_X0 - 0.2 - D1_POST
    xr = D1_X1 + 0.2
    parts = [box(xl, D1_X0 - 0.2, y1, IN_D + 0.5, 0.3, zt),                       # Pfosten links
             box(D1_X0 - 0.2, D1_X0 + D1_LEDGE, D1_BACK + 0.1, IN_D + 0.5, 0.3, zt),
             box(xr, IN_W - FIT, y0 - 3.5, IN_D + 0.5, 0.3, zt),                  # Pfosten rechts
             box(D1_X1 - D1_LEDGE, xr, D1_BACK + 0.1, IN_D + 0.5, 0.3, zt)]
    parts += ls_holder()
    return parts


# Pegelwandler: Pfosten links und rechts mit Taschen fuer die Ecken der Platine. Davor
# klemmt ein Steg zwischen den Stiftleisten: links Zunge in den Pfosten, rechts M3x8 in
# einen Gewindeeinsatz.
def ls_geom():
    cx, cz = LS_POS
    back = IN_D - LS_STANDOFF
    front = back - LS_T
    bh, bt = LS_BAR
    y1 = front - 0.1
    y0 = y1 - bt
    return cx, cz, back, front, y0, y1, (cz - bh / 2, cz + bh / 2)


def ls_holder():
    cx, cz, back, front, y0, y1, _ = ls_geom()
    x0, x1 = cx - LS_W / 2, cx + LS_W / 2
    z0, z1 = cz - LS_H / 2 - 1.5, cz + LS_H / 2 + 1.5
    parts = [box(FIT, x0 - 0.2, y0 - 3.5, IN_D + 0.5, z0, z1),              # links, mit Tasche
             box(x1 + 0.2, x1 + 8.2, y1, IN_D + 0.5, z0, z1)]               # rechts, Gewindeeinsatz
    # Auflagen an den Seitenkanten und Taschen fuer die Ecken (Anschlag oben/unten)
    for xa, xb in ((x0 - 0.2, x0 + 0.5), (x1 - 0.5, x1 + 0.2)):
        parts.append(box(xa, xb, back + 0.1, IN_D + 0.5, cz - 3.5, cz + 3.5))   # zwischen den Loetstellen
        for za, zb in ((z0, cz - LS_H / 2 - 0.2), (cz + LS_H / 2 + 0.2, z1)):
            parts.append(box(xa, xb, y1, IN_D + 0.5, za, zb))
    return parts


def ls_screw():
    cx, cz, _, _, _, _, _ = ls_geom()
    return cx + LS_W / 2 + 4.2, cz


def ls_lid_cuts(lid):
    cx, cz, back, front, y0, y1, (b0, b1) = ls_geom()
    x, z = ls_screw()
    lid = lid.cut(cyl(INSERT_D / 2, V(x, y1 - 0.1, z), V(0, 1, 0), INSERT_DEPTH + 0.1))
    # Tasche fuer die Zunge im linken Pfosten, Dach 45 Grad
    za, zb = b0 - 0.2, b1 + 0.2
    ya, yb = y0 - 0.2, y1 + 0.1
    h = (zb - za) / 2
    pts = [V(0, yb, za), V(0, ya, za), V(0, ya - h, za + h), V(0, ya, zb), V(0, yb, zb)]
    f = Part.Face(Part.makePolygon(pts + [pts[0]]))
    xe = cx - LS_W / 2 - 0.1
    f.translate(V(xe - 2.4, 0, 0))
    return lid.cut(f.extrude(V(2.5, 0, 0)))


def make_ls_clamp():
    cx, cz, back, front, y0, y1, (b0, b1) = ls_geom()
    x0, x1 = cx - LS_W / 2, cx + LS_W / 2
    x, z = ls_screw()
    bar = box(x0 - 0.2, x1 + 8.2, y0, y1, b0, b1)
    bar = bar.fuse(box(x0 - 2.2, x0 - 0.19, y0, y1 - 0.3, b0, b1))         # Zunge links
    bar = bar.fuse(box(x1 + 0.2, x1 + 8.2, y0, y1, z - 4.0, z + 4.0))      # Lasche fuer die Schraube
    bar = bar.cut(cyl(M3_CLEAR / 2, V(x, y0 - 1, z), V(0, 1, 0), LS_BAR[1] + 2))
    return bar.removeSplitter()


def d1_tunnel(z0, z1):
    """Tasche fuer eine Zunge im rechten Pfosten, Dach 45 Grad (Druck ohne Stuetzen)."""
    y0, y1, _, _ = d1_frame_box()
    z0, z1 = z0 - 0.2, z1 + 0.2
    ya, yb = y0 - 0.2, y1 + 0.1
    h = (z1 - z0) / 2
    pts = [V(0, yb, z0), V(0, ya, z0), V(0, ya - h, z0 + h), V(0, ya, z1), V(0, yb, z1)]
    f = Part.Face(Part.makePolygon(pts + [pts[0]]))
    f.translate(V(D1_X1 + 0.1, 0, 0))
    return f.extrude(V(1.9, 0, 0))


def d1_lid_cuts(lid):
    y0, y1, _, _ = d1_frame_box()
    for x, z in d1_screws():
        lid = lid.cut(cyl(INSERT_D / 2, V(x, y1 - 0.1, z), V(0, 1, 0), INSERT_DEPTH + 0.1))
    for z0, z1 in d1_tongues():
        lid = lid.cut(d1_tunnel(z0, z1))
    # Steg des Deckels unter dem USB-Stecker
    pw, pd = D1_PLUG
    lid = lid.cut(box(D1_USB_X - pw / 2 - 0.5, D1_USB_X + pw / 2 + 0.5, D1_USB_Y - pd / 2 - 0.5,
                      D1_USB_Y + pd / 2 + 0.5, -1, D1_Z0 - D1_USB[2] + 0.2))
    return ls_lid_cuts(lid)


def make_d1_frame():
    y0, y1, bot, top = d1_frame_box()
    xl = D1_X0 - 0.2 - D1_POST
    xr = D1_X1 + 0.2
    fr = fuse([box(xl, xr, y0, y1, bot[0], bot[1]),
               box(xl, xr, y0, y1, top[0], top[1]),
               box(xl, D1_X0 - 0.2, y0, y1, bot[0], top[1])])
    # Zungen rechts in die Taschen des Pfostens
    for z0, z1 in d1_tongues():
        fr = fr.fuse(box(xr - 0.01, xr + 1.6, y0, y1 - 0.3, z0, z1))
    # Anschlaege an den Platinenenden, nur so tief wie die Platine (Bauteile frei)
    pw = D1_PLUG[0]
    for xa, xb in ((D1_X0 + 0.5, D1_USB_X - pw / 2 - 0.5), (D1_USB_X + pw / 2 + 0.5, D1_X1 - 0.5)):
        fr = fr.fuse(box(xa, xb, y1 - 0.01, D1_BACK - 0.1, bot[0], D1_Z0 - 0.2))
    fr = fr.fuse(box(D1_X0 + 0.5, D1_X1 - 0.5, y1 - 0.01, D1_BACK - 0.1, D1_Z1 + 0.2, top[1]))
    for x, z in d1_screws():
        fr = fr.cut(cyl(M3_CLEAR / 2, V(x, y0 - 1, z), V(0, 1, 0), D1_BAR + 2))
    # Platz fuer den USB-Stecker unter der Buchse
    pd = D1_PLUG[1]
    fr = fr.cut(box(D1_USB_X - pw / 2 - 0.5, D1_USB_X + pw / 2 + 0.5, D1_USB_Y - pd / 2 - 0.5,
                    D1_USB_Y + pd / 2 + 0.5, bot[0] - 1, D1_Z0 - D1_USB[2] + 0.2))
    return fr.removeSplitter()


def d1_dummies():
    """D1 Mini Pro mit Stiftleisten, belegten Dupont-Buchsen, USB-Stecker, Schrauben und
    Pegelwandler (nur zur Kontrolle)."""
    d = {}
    d["D1_Platine"] = box(D1_X0, D1_X1, D1_FRONT, D1_BACK, D1_Z0, D1_Z1)
    d["D1_Bauteile"] = box(D1_X0 + D1_LEDGE + 0.1, D1_X1 - D1_LEDGE - 0.1, D1_BACK, D1_BACK + D1_PARTS,
                           D1_Z0, D1_Z1)
    uw, uh, uo = D1_USB
    d["D1_Bauteile"] = d["D1_Bauteile"].fuse(
        box(D1_USB_X - uw / 2, D1_USB_X + uw / 2, D1_BACK, D1_BACK + uh, D1_Z0 - uo, D1_Z0 + 5.5)).removeSplitter()
    pw, pd = D1_PLUG
    d["D1_USB_Stecker"] = box(D1_USB_X - pw / 2, D1_USB_X + pw / 2, D1_USB_Y - pd / 2, D1_USB_Y + pd / 2,
                              -WALL - 15.0, D1_Z0 - uo)
    ztop = D1_Z1 - D1_PIN_TOP
    zs = [ztop - 2.54 * i for i in range(8)]
    rows = ((D1_X0 + D1_PIN_EDGE, (2, 3, 6, 7)),        # TX RX D1 D2 D3 D4 G 5V: D1 D2 G 5V belegt
            (D1_X1 - D1_PIN_EDGE, (2, 3, 4, 5, 7)))     # RST A0 D0 D5 D6 D7 D8 3V3: D0 D5 D6 D7 3V3
    yf = D1_FRONT - D1_SPACER
    d["D1_Leisten"] = fuse([box(x - 1.27, x + 1.27, yf, D1_FRONT, zs[-1] - 1.27, zs[0] + 1.27) for x, _ in rows])
    d["D1_Dupont"] = fuse([box(x - 1.27, x + 1.27, yf - D1_DUPONT, yf, zs[i] - 1.27, zs[i] + 1.27)
                           for x, used in rows for i in used])
    y0, _, _, _ = d1_frame_box()
    hd, hh = SCREW_HEAD
    d["D1_Schrauben"] = fuse([fuse([cyl(hd / 2, V(x, y0 - hh, z), V(0, 1, 0), hh),
                                    cyl(M3_PILOT / 2, V(x, y0, z), V(0, 1, 0), 8.0)])
                              for x, z in d1_screws()])
    cx, cz, back, front, y0, y1, _ = ls_geom()
    d["Pegelwandler"] = box(cx - LS_W / 2, cx + LS_W / 2, front, back, cz - LS_H / 2, cz + LS_H / 2)
    xs = [cx + (i - 2.5) * 2.54 for i in range(6)]
    yf = front - D1_SPACER
    d["Pegelwandler_Leisten"] = fuse([box(xs[0] - 1.27, xs[-1] + 1.27, yf, front, zr - 1.27, zr + 1.27)
                                      for zr in (cz - LS_ROW, cz + LS_ROW)])
    d["Pegelwandler_Dupont"] = fuse([box(x - 1.27, x + 1.27, yf - D1_DUPONT, yf, zr - 1.27, zr + 1.27)
                                     for x in xs for zr in (cz - LS_ROW, cz + LS_ROW)])
    x, z = ls_screw()
    hd, hh = SCREW_HEAD
    d["Pegelwandler_Schraube"] = fuse([cyl(hd / 2, V(x, y0 - hh, z), V(0, 1, 0), hh),
                                       cyl(M3_PILOT / 2, V(x, y0, z), V(0, 1, 0), 6.0)])
    return d


# ------------------------------------------------------------------ Halter
# Welt: X wie Gehaeuse, Y zum Profil hin, Z oben. Profilflaeche bei Y = 0,
# Profil bei Y = 0..30, Z = 0..30. Das Gehaeuse liegt bei Y < 0.
def bracket_points():
    a = math.radians(TILT)
    ay, az = -5.0 - GAP_TOP, PROFILE
    dy, dz = -math.sin(a), -math.cos(a)      # am Deckel entlang nach unten
    top = (ay - ARM_UP * dy, az - ARM_UP * dz)
    bot = (ay + ARM_DOWN * dy, az + ARM_DOWN * dz)
    return (ay, az), top, bot


def case_to_world():
    (ay, az), _, _ = bracket_points()
    rot = Rotation(V(1, 0, 0), -TILT)
    p = rot.multVec(V(0, IN_D + LID, ANCHOR_Z))
    return Placement(V(0, ay - p.y, az - p.z), rot)


def make_bracket_world():
    _, top, bot = bracket_points()
    # Rueckseite mindestens 30 mm hoch, damit der Keil auch bei kleinen Profilen
    # genug Material fuer die Gewindeeinsaetze hat (ragt dann unter das Profil)
    low = min(0.0, PROFILE - 30.0)
    pts = [V(BR_X0, 0, low), V(BR_X0, 0, PROFILE), V(BR_X0, top[0], top[1]),
           V(BR_X0, bot[0], bot[1]), V(BR_X0, 0, low)]
    br = Part.Face(Part.makePolygon(pts)).extrude(V(BR_W, 0, 0))
    br = br.fuse(box(BR_X0, BR_X0 + BR_W, 0, KEY_H, PROFILE / 2 - SLOT_KEY / 2, PROFILE / 2 + SLOT_KEY / 2))
    for x in (LCD_CX - BOLT_SPACING / 2, LCD_CX + BOLT_SPACING / 2):
        # Platz fuer den Hals einer Hammermutter (bei gedruckten Nutensteinen ohne Wirkung)
        br = br.cut(box(x - HNUT_LEN / 2, x + HNUT_LEN / 2, -HNUT_PROUD, KEY_H + 1.0,
                        PROFILE / 2 - SLOT_OPEN / 2 - 0.3, PROFILE / 2 + SLOT_OPEN / 2 + 0.3))
        br = br.cut(cyl(BOLT_CLEAR / 2, V(x, 3.0, PROFILE / 2), V(0, -1, 0), 10.0))
        br = br.cut(cyl(BOLT_HEAD / 2, V(x, -5.0, PROFILE / 2), V(0, -1, 0), 60.0))   # Schraubenkopf + Inbus
    return br.removeSplitter()


def to_case(shape):
    return shape.transformGeometry(case_to_world().inverse().toMatrix())


def to_world(shape):
    return shape.transformGeometry(case_to_world().toMatrix())


def make_bracket():
    # Gewindeeinsaetze von der Anlageflaeche zum Deckel her einschmelzen
    br = to_case(make_bracket_world())
    for z in BR_SCREW_Z:
        br = br.cut(cyl(INSERT_D / 2, V(LCD_CX, IN_D + LID - 0.1, z), V(0, 1, 0), INSERT_DEPTH + 0.1))
    return br


def make_tnut():
    """Dreh-Nutenstein, flach auf dem Druckbett. Lange Seite quer zur Nut nach dem Drehen.
    Zwei diagonale Ecken sind auf den Drehkreis gerundet (drehen nur in eine Richtung),
    die beiden eckigen stossen nach 90 Grad an die Nutwand (Anschlag)."""
    r = SLOT_INNER / 2 - 0.5                 # Drehkreis, passt in die Nut
    length = 2 * math.sqrt(max((SLOT_INNER / 2 + 0.3) ** 2 - (TNUT_W / 2) ** 2, r * r))
    head = box(-length / 2, length / 2, -TNUT_W / 2, TNUT_W / 2, 0, TNUT_T)
    keep = cyl(r, V(0, 0, -1), V(0, 0, 1), TNUT_T + 2)
    # eckig: +x/+y und -x/-y. Mit der Rille zum Schraubenkopf dreht der Stein beim
    # Festziehen (rechtsrum vom Kopf aus) frei in die Querlage und schlaegt dort an.
    keep = keep.fuse(box(0, length, 0, TNUT_W, -1, TNUT_T + 1))
    keep = keep.fuse(box(-length, 0, -TNUT_W, 0, -1, TNUT_T + 1))
    nut = head.common(keep)
    nut = nut.cut(cyl(NUT_CORE / 2, V(0, 0, -1), V(0, 0, 1), TNUT_T + 2))
    # Markierung: Rille auf der Seite zum Schraubenkopf
    nut = nut.cut(box(NUT_CORE / 2 + 0.8, length / 2 - 1.2, -0.4, 0.4, TNUT_T - 0.5, TNUT_T + 1))
    return nut.removeSplitter()


def make_profile():
    """Nutprofil (Platzhalter) mit T-Nut auf allen vier Seiten."""
    p = box(-30, IN_W + 30, 0, PROFILE, 0, PROFILE)
    c, x0, x1 = PROFILE / 2, -31, IN_W + 31
    for half_w, d0, d1 in ((SLOT_OPEN / 2, -1, SLOT_LIP + 0.01), (SLOT_INNER / 2, SLOT_LIP, SLOT_DEPTH)):
        p = p.cut(box(x0, x1, d0, d1, c - half_w, c + half_w))                       # vorne
        p = p.cut(box(x0, x1, PROFILE - d1, PROFILE - d0, c - half_w, c + half_w))   # hinten
        p = p.cut(box(x0, x1, c - half_w, c + half_w, d0, d1))                       # unten
        p = p.cut(box(x0, x1, c - half_w, c + half_w, PROFILE - d1, PROFILE - d0))   # oben
    return to_case(p)


def placed_tnuts():
    """Die beiden Nutensteine quer in der Nut, Rille zum Schraubenkopf (Gehaeuse-Koordinaten)."""
    nuts = []
    for x in (LCD_CX - BOLT_SPACING / 2, LCD_CX + BOLT_SPACING / 2):
        # x -> Z (quer zur Nut), z -> -Y (Rille nach vorne), dann hinter die Nutstege
        m = App.Matrix(0, -1, 0, x,
                       0, 0, -1, SLOT_LIP + TNUT_T,
                       1, 0, 0, PROFILE / 2)
        nuts.append(to_case(make_tnut().transformGeometry(m)))
    return nuts


# ------------------------------------------------------------------ Bauteile (nur zur Kontrolle)
def shaft_dummy():
    """Achse des Drehgebers, oben D-foermig abgeflacht."""
    y0 = -NECK_LEN
    r = SHAFT_D / 2
    flat = D_FLAT - r                          # Abstand Flaeche - Mitte
    rnd = cyl(r, V(ENC_X, y0, ENC_Z), V(0, -1, 0), SHAFT_LEN - D_LEN)
    d = cyl(r, V(ENC_X, y0 - SHAFT_LEN + D_LEN, ENC_Z), V(0, -1, 0), D_LEN)
    d = d.common(box(ENC_X - r, ENC_X + r, y0 - SHAFT_LEN, y0 - SHAFT_LEN + D_LEN, ENC_Z - r, ENC_Z + flat))
    return fuse([rnd, d])


# ------------------------------------------------------------------ Knopf
# Sechskant-Knopf fuer den Drehgeber. Liegt beim Druck mit der Oberseite auf dem Bett.

def make_knob():
    y_bot = -FRONT - KNOB_GAP
    y_end = -NECK_LEN - SHAFT_LEN              # Ende der Achse
    y_top = y_end - 0.5 - KNOB_TOP
    knob = cyl(KNOB_R, V(ENC_X, y_top, ENC_Z), V(0, 1, 0), y_bot - y_top)
    knob = knob.makeChamfer(KNOB_CHAMFER, face_edges(knob, y_top))
    knob = knob.makeChamfer(0.5, face_edges(knob, y_bot))
    w, d = GROOVE
    cuts = []
    # Griffrillen ringsum (in Achsrichtung)
    hw = w / 2 + 0.01
    for i in range(KNOB_GRIP):
        a = 2 * math.pi * i / KNOB_GRIP
        c, s_ = math.cos(a), math.sin(a)
        px, pz = ENC_X + (KNOB_R + 0.01) * c, ENC_Z + (KNOB_R + 0.01) * s_
        yg = y_top + KNOB_CHAMFER + 0.5
        tri = Part.Face(Part.makePolygon([V(px - s_ * hw, yg, pz + c * hw), V(px + s_ * hw, yg, pz - c * hw),
                                          V(ENC_X + (KNOB_R - d) * c, yg, ENC_Z + (KNOB_R - d) * s_),
                                          V(px - s_ * hw, yg, pz + c * hw)]))
        cuts.append(tri.extrude(V(0, y_bot - yg + 1.0, 0)))
    # Markierung oben: von der Mitte zur Ecke bei +x
    hw = w / 2 + 0.01
    tri = Part.Face(Part.makePolygon([V(ENC_X + 2.0, y_top - 0.01, ENC_Z + hw), V(ENC_X + 2.0, y_top - 0.01, ENC_Z - hw),
                                      V(ENC_X + 2.0, y_top + d, ENC_Z), V(ENC_X + 2.0, y_top - 0.01, ENC_Z + hw)]))
    cuts.append(tri.extrude(V(KNOB_R + 2.0, 0, 0)))
    cuts.append(Part.makeCone(hw, 0, d + 0.01, V(ENC_X + 2.0, y_top - 0.01, ENC_Z), V(0, 1, 0)))
    # Freiraum fuer den Hals und D-Loch fuer die Achse
    neck_r = NECK_D / 2 + 0.7
    cuts.append(cyl(neck_r, V(ENC_X, y_bot + 0.01, ENC_Z), V(0, -1, 0), y_bot + NECK_LEN + 0.5 + 0.01))
    r = SHAFT_D / 2 + KNOB_FIT
    y_hole = y_end - 0.5
    # runder Teil der Achse frei, D-Loch nur auf den oberen D_LEN - D_TOL mm
    cuts.append(cyl(r + 0.1, V(ENC_X, y_bot + 0.01, ENC_Z), V(0, -1, 0), y_bot - (y_end + D_LEN - D_TOL)))
    hole = cyl(r, V(ENC_X, y_hole, ENC_Z), V(0, 1, 0), y_bot - y_hole + 0.01)
    flat = D_FLAT - SHAFT_D / 2 + KNOB_FIT
    hole = hole.common(box(ENC_X - r, ENC_X + r, y_hole, y_bot + 0.01, ENC_Z - r, ENC_Z + flat))
    cuts.append(hole)
    for c in cuts:
        knob = knob.cut(c)
    return knob.removeSplitter()


def make_dummies():
    d = {}
    d["LCD_Platine"] = box(PCB_X, PCB_X + PCB_W, BEZEL_T, BEZEL_T + PCB_T, PCB_Z, PCB_Z + PCB_H)
    d["LCD_Rahmen"] = box(LCD_CX - BEZEL_W / 2, LCD_CX + BEZEL_W / 2, 0, BEZEL_T, LCD_CZ - BEZEL_H / 2, LCD_CZ + BEZEL_H / 2)
    bw, bh, bt = BACKPACK
    y0 = BEZEL_T + PCB_T
    bz1 = PCB_Z + PCB_H - 1.0
    d["I2C_Adapter"] = box(PCB_X + 4, PCB_X + 4 + bw, y0, y0 + bt, bz1 - bh, bz1)
    d["I2C_Stecker"] = box(2.0, PCB_X + 4, y0 + 2, y0 + 8, bz1 - bh / 2 - 6, bz1 - bh / 2 + 6)
    ex = ENC_X
    bw, bd = ENC_BODY
    f = 0.0                              # Vorderseite des Drehgebergehaeuses
    d["Drehgeber"] = fuse([
        box(ex - bw / 2, ex + bw / 2, f, f + bd, ENC_Z - bw / 2, ENC_Z + bw / 2),
        cyl(3.5, V(ex, f, ENC_Z), V(0, -1, 0), 7.0),
        shaft_dummy()])
    w, h = ENC_BOARD
    pb = f + bd
    d["Drehgeber_Platine"] = box(ex - w / 2, ex + w / 2, pb, pb + PCB_T, ENC_Z + ENC_TOP - h, ENC_Z + ENC_TOP)
    z0, z1 = plug_z()                    # Stecker liegt auf der Vorderseite, so hoch wie das Gehaeuse
    d["Drehgeber_Stecker"] = box(ex - PLUG[0] / 2, ex + PLUG[0] / 2, pb - PLUG[1], pb, z0, z1)
    d["Halter_Schrauben"] = hang_screws()
    sx, sz = nano_clamp_screw()               # M3x30 von aussen (Kern 2,5 mm im Modell)
    d["Klemmschraube"] = fuse([cyl(SCREW_HEAD[0] / 2, V(sx, IN_D + LID, sz), V(0, 1, 0), SCREW_HEAD[1]),
                               cyl(M3_PILOT / 2, V(sx, IN_D + LID - 30.0, sz), V(0, 1, 0), 30.0)])
    d["Nano"] = box(NANO_X, NANO_X + PCB_T, NANO_Y, IN_D, NANO_Z0, NANO_Z1)
    d.update(nano_parts())
    return d


def nano_parts(dy=0.0):
    """Nano mit Buchse, ICSP, Stiftleisten und Steckern, um dy in y verschoben."""
    zh0, zh1 = NANO_Z0 + HEADER_GAP[0], NANO_Z1 - HEADER_GAP[1]
    p = {
        "Nano_USB": box(NANO_X + PCB_T, NANO_X + PCB_T + USB_H, NANO_YC - 3.9, NANO_YC + 3.9, NANO_Z0 - 0.3, NANO_Z0 + 9),
        "Nano_ICSP": box(NANO_X - ICSP[2], NANO_X, NANO_YC - ICSP[0] / 2, NANO_YC + ICSP[0] / 2,
                         NANO_Z1 - 6.0, NANO_Z1 - ICSP[1]),
        "Nano_Leisten": fuse([box(NANO_X - 2.5, NANO_X, yc - 1.27, yc + 1.27, zh0, zh1)
                              for yc in (NANO_Y + 1.4, IN_D - 1.4)]),
        "Nano_Stecker": fuse([box(NANO_X - 21.5, NANO_X - 2.5, yc - 1.27, yc + 1.27, zh0, zh1)
                              for yc in (NANO_Y + 1.4, IN_D - 1.4)]),
    }
    if dy:
        for s in p.values():
            s.translate(V(0, dy, 0))
    return p


COLORS = {
    "Gehaeuse": (0.12, 0.12, 0.14), "Deckel": (0.20, 0.20, 0.22), "Halter": (0.85, 0.45, 0.10),
    "Klemmbuegel": (0.85, 0.45, 0.10), "Nutenstein": (0.85, 0.45, 0.10), "Nano_Klemme": (0.85, 0.45, 0.10),
    "Klemmschraube": (0.70, 0.70, 0.72), "Knopf": (0.85, 0.45, 0.10),
    "Profil_3030": (0.75, 0.75, 0.78), "Profil_2020": (0.75, 0.75, 0.78), "LCD_Platine": (0.10, 0.50, 0.15), "LCD_Rahmen": (0.05, 0.05, 0.05),
    "I2C_Adapter": (0.10, 0.25, 0.70), "I2C_Stecker": (0.10, 0.10, 0.10), "Drehgeber": (0.60, 0.60, 0.62),
    "Drehgeber_Platine": (0.10, 0.25, 0.70), "Drehgeber_Stecker": (0.10, 0.10, 0.10),
    "Nano": (0.10, 0.25, 0.70), "Nano_USB": (0.80, 0.80, 0.82), "Nano_ICSP": (0.10, 0.10, 0.10),
    "Nano_Leisten": (0.10, 0.10, 0.10), "Halter_Schrauben": (0.70, 0.70, 0.72),
    "Nano_Stecker": (0.10, 0.10, 0.10),
    "Deckel_D1": (0.30, 0.32, 0.36), "D1_Rahmen": (0.85, 0.45, 0.10), "D1_Platine": (0.10, 0.25, 0.70),
    "D1_Bauteile": (0.15, 0.15, 0.18), "D1_USB_Stecker": (0.10, 0.10, 0.10),
    "D1_Leisten": (0.10, 0.10, 0.10), "D1_Dupont": (0.10, 0.10, 0.10), "D1_Schrauben": (0.70, 0.70, 0.72),
    "Pegelwandler": (0.45, 0.15, 0.60), "Pegelwandler_Klemme": (0.85, 0.45, 0.10),
    "Pegelwandler_Leisten": (0.10, 0.10, 0.10), "Pegelwandler_Dupont": (0.10, 0.10, 0.10),
    "Pegelwandler_Schraube": (0.70, 0.70, 0.72),
}


def collisions(parts, dummies):
    found = []
    items = list(parts.items()) + list(dummies.items())
    for i, (na, a) in enumerate(items):
        for nb, b in items[i + 1:]:
            if "Halter" in (na, nb) and (na + nb).count("Profil_"):
                continue
            if not a.BoundBox.intersect(b.BoundBox):
                continue
            v = a.common(b).Volume
            if v > 0.05:
                found.append((na, nb, round(v, 2)))
    return found


def print_oriented(name, shape):
    s = shape.copy()
    if name in ("Gehaeuse", "Knopf"):
        s.rotate(V(0, 0, 0), V(1, 0, 0), 90)     # Front auf das Druckbett
    elif name in ("Nano_Klemme", "D1_Rahmen", "Pegelwandler_Klemme"):
        s.rotate(V(0, 0, 0), V(1, 0, 0), 90)     # Vorderseite auf das Druckbett, Finger nach oben
    elif name in ("Deckel", "Deckel_D1", "Klemmbuegel"):
        s.rotate(V(0, 0, 0), V(1, 0, 0), -90)    # Aussenseite auf das Druckbett
    elif name == "Halter":
        s = to_world(shape)
        s.rotate(V(0, 0, 0), V(0, 1, 0), -90)    # Seitenflaeche auf das Druckbett
    bb = s.BoundBox
    s.translate(V(-bb.XMin, -bb.YMin, -bb.ZMin))
    return s


def overhangs(shape, limit=0.72, min_area=1.0):
    """Ebene Flaechen, die beim Druck steiler als etwa 45 Grad nach unten zeigen
    (ausser auf dem Bett). Gerundete Flaechen prueft curved_overhang()."""
    out = []
    for f in shape.Faces:
        if f.Surface.TypeId != "Part::GeomPlane" or f.Area < min_area:
            continue
        u0, u1, v0, v1 = f.ParameterRange
        n = f.normalAt((u0 + u1) / 2, (v0 + v1) / 2)
        if n.z < -limit and f.BoundBox.ZMin > 0.3:
            bb = f.BoundBox
            out.append((round(f.Area, 1), round(bb.XLength, 1), round(bb.YLength, 1), round(bb.ZMin, 1)))
    return sorted(out, reverse=True)


def curved_overhang(shape, limit=0.72):
    """Flaeche (mm2) gekruemmter Flaechen, die steiler als etwa 45 Grad nach unten zeigen,
    ohne Bohrungen (Zylinder quer liegen beim Druck immer ein wenig ueber)."""
    total = 0.0
    for f in shape.Faces:
        if f.Surface.TypeId in ("Part::GeomPlane", "Part::GeomCylinder"):
            continue
        pts, tris = f.tessellate(0.05)
        for a, b, c in tris:
            pa, pb, pc = pts[a], pts[b], pts[c]
            area = (pb - pa).cross(pc - pa).Length / 2
            if area < 1e-9 or min(pa.z, pb.z, pc.z) <= 0.3:
                continue
            u, v = f.Surface.parameter((pa + pb + pc) * (1.0 / 3.0))
            if f.normalAt(u, v).z < -limit:
                total += area
    return round(total, 1)


def build(export=True):
    name = "LCD_Gehaeuse_Konsole"
    if name in App.listDocuments():
        App.closeDocument(name)
    doc = App.newDocument(name)
    parts = {"Gehaeuse": make_shell(), "Deckel": make_lid(), "Halter": make_bracket(),
             "Klemmbuegel": make_clamp(), "Nano_Klemme": make_nano_clamp(), "Knopf": make_knob()}
    dummies = make_dummies()
    dummies_view = dict(dummies)
    dummies_view["Profil_" + PROFILE_TYPE] = make_profile()
    pl = case_to_world()
    nuts = {"Nutenstein_%d" % (i + 1): s for i, s in enumerate(placed_tnuts())}
    objs = {}

    def add(n, s, group=None, label=None):
        o = doc.addObject("Part::Feature", n)
        o.Shape = s
        o.Placement = pl
        if label:
            o.Label = label
        if group is not None:
            group.addObject(o)
        if App.GuiUp:
            base = n if n in COLORS else n.split("_")[0]     # Halter_2020 -> Halter
            o.ViewObject.ShapeColor = COLORS.get(base, (0.75, 0.75, 0.78))
        return o

    for n, s in list(parts.items()) + list(nuts.items()) + list(dummies_view.items()):
        objs[n] = add(n, s)
    objs["Halter"].Label = "Halter_" + PROFILE_TYPE
    # die anderen Profile als ausgeblendete Varianten (gleiches Gehaeuse, anderer Halter)
    variants = []
    try:
        for prof in PROFILES:
            if prof == PROFILE_TYPE:
                continue
            use_profile(prof)
            grp = doc.addObject("App::DocumentObjectGroup", "Variante_" + prof)
            vb = make_bracket()
            vn = placed_tnuts()
            vp = make_profile()
            variants.append((prof, vb, vn, vp))
            add("Halter_" + prof, vb, grp)
            for i, s in enumerate(vn):
                add("Nutenstein_%s_%d" % (prof, i + 1), s, grp)
            add("Profil_" + prof, vp, grp)
            if App.GuiUp:
                for o in grp.Group:
                    o.ViewObject.Visibility = False
    finally:
        use_profile(PROFILE_TYPE)
    doc.recompute()
    # Nutensteine, Halter und Profil der aktiven und der anderen Varianten
    mount = []
    profile = dummies_view["Profil_" + PROFILE_TYPE]
    for prof, br, ns, pr in [(PROFILE_TYPE, parts["Halter"], list(nuts.values()), profile)] + variants:
        for i, s in enumerate(ns):
            for other, name in ((pr, "Profil"), (br, "Halter")):
                v = s.common(other).Volume
                if v > 0.01:
                    mount.append((prof, "Nutenstein_%d" % (i + 1), name, round(v, 2)))
        for name, other in (("Gehaeuse", parts["Gehaeuse"]), ("Deckel", parts["Deckel"])):
            v = pr.common(other).Volume
            if v > 0.01:
                mount.append((prof, "Profil", name, round(v, 2)))
    report = {"aussen": (round(IN_W + 2 * WALL, 1), round(IN_D + FRONT + LID, 1), round(IN_H + 2 * WALL, 1)),
              "kollisionen": collisions(parts, dummies) + mount,
              "volumen_cm3": {n: round(s.Volume / 1000, 1) for n, s in parts.items()},
              "solid_ok": {n: (len(s.Solids), s.isValid()) for n, s in parts.items()},
              "ueberhaenge": {n: overhangs(print_oriented(n, s)) for n, s in parts.items()},
              "ueberhang_rund_mm2": {n: curved_overhang(print_oriented(n, s)) for n, s in parts.items()}}
    # Variante mit Wemos D1 Mini Pro: eigener Deckel und Rahmen, Gehaeuse gleich
    d1 = {"Deckel_D1": make_lid("d1"), "D1_Rahmen": make_d1_frame(),
          "Pegelwandler_Klemme": make_ls_clamp()}
    d1_dum = d1_dummies()
    grp = doc.addObject("App::DocumentObjectGroup", "Variante_D1")
    for n, s in list(d1.items()) + list(d1_dum.items()):
        add(n, s, grp)
    if App.GuiUp:
        for o in grp.Group:
            o.ViewObject.Visibility = False
    base_dum = {k: v for k, v in dummies.items() if not k.startswith("Nano") and k != "Klemmschraube"}
    d1_parts = {n: parts[n] for n in ("Gehaeuse", "Halter", "Klemmbuegel")}
    d1_parts.update(d1)
    report["kollisionen_d1"] = collisions(d1_parts, dict(base_dum, **d1_dum))
    report["solid_ok_d1"] = {n: (len(s.Solids), s.isValid()) for n, s in d1.items()}
    if "overhangs" in globals():
        report["ueberhaenge_d1"] = {n: overhangs(print_oriented(n, s)) for n, s in d1.items()}
    if export and EXPORT_DIR:
        import Import
        os.makedirs(EXPORT_DIR, exist_ok=True)
        import MeshPart
        doc.saveAs(os.path.join(EXPORT_DIR, "lcd_gehaeuse_konsole.FCStd"))
        Import.export([objs[n] for n in list(parts) + list(nuts)], os.path.join(EXPORT_DIR, "lcd_gehaeuse_konsole.step"))
        Import.export(list(objs.values()), os.path.join(EXPORT_DIR, "lcd_gehaeuse_konsole_mit_bauteilen.step"))
        def write(stem, shape, deflection=0.02):
            shape.exportStep(os.path.join(EXPORT_DIR, stem + ".step"))
            MeshPart.meshFromShape(Shape=shape, LinearDeflection=deflection, AngularDeflection=0.1,
                                   Relative=False).write(os.path.join(EXPORT_DIR, stem + ".stl"))

        for n, s in parts.items():
            if n != "Halter":
                write(n.lower(), print_oriented(n, s))
        for n, s in d1.items():
            write(n.lower(), print_oriented(n, s))
        # Halter und Nutenstein (2x drucken) fuer jedes Profil
        try:
            for prof in PROFILES:
                use_profile(prof)
                write("halter_" + prof, print_oriented("Halter", make_bracket()))
                nut = make_tnut()
                bb = nut.BoundBox
                nut.translate(V(-bb.XMin, -bb.YMin, -bb.ZMin))
                write("nutenstein_" + prof, nut, 0.01)
        finally:
            use_profile(PROFILE_TYPE)
    return doc, report


if __name__ in ("__main__", "builtins") or not App.GuiUp:
    _doc, _report = build(export=True)
    print(_report)
