# Gehaeuse fuer die BLE-USB-Bruecke: ESP32-S3-DevKitC-1 (Nachbau, z. B. ARCELI
# N16R8) mit einer USB-A-Einbaubuchse (Schnapp-Befestigung, 4 Draehte) fuer den
# Arduino. Strom kommt direkt vom 5-V-Netzteil des Druckers.
#
# Verdrahtung (siehe firmware/ble-usb-bridge/README.md):
#   Netzteil +5V -> Stift "5Vin" (obere Reihe, 2. von links) und rotes Kabel der Buchse
#   Netzteil GND -> Stift "GND" (obere Reihe, 1. von links) und schwarzes Kabel
#   Buchse D-    -> GPIO19, Buchse D+ -> GPIO20 (untere Reihe, 3. und 4. von links)
#   Die Buchse bekommt ihre 5 V direkt vom Netzteil, nicht ueber das Board: Die
#   Loetbruecke IN-OUT bleibt offen, die OTG-USB-C-Buchse bleibt frei.
#
# Aufbau:
#   - Das Board liegt auf zwei Rippen (Platz fuer nach unten angeloetete
#     Stiftleisten), die USB-C-Buchsen stossen an die Stirnwand, dort ist eine
#     Oeffnung fuer ein USB-C-Kabel (Flashen ueber die UART-Buchse). Pfosten an
#     der Antennenseite halten es in Laengsrichtung, der Deckel drueckt es mit
#     zwei Stempeln (Modul, USB-C-Buchsen) auf die Rippen.
#   - Die USB-A-Buchse schnappt in eine eigene Buchsenplatte, die von oben in einen
#     Schlitz der Stirnwand geschoben wird. Passt die Buchse nicht, wird nur die
#     Platte neu gedruckt (BUCHSE_* unten anpassen, buchsenplatte_probe.stl testet
#     drei Groessen).
#   - Netzteilkabel seitlich durch ein Loch, innen mit Kabelbinder an einer Bruecke
#     im Boden gesichert.
#   - Deckel mit 4x M3x8 Senkkopf (ISO 10642/DIN 7991) in Gewindeeinsaetze (Loch
#     4,0 mm) in den Ecken, Koepfe buendig versenkt; Loecher fuer
#     die RGB-LED und fuer BOOT (Kopplungsfenster) und RST, mit einer Bueroklammer
#     zu druecken.
#   - Zwei Laschen mit 5,5-mm-Loch (M5 in Hammermutter am Profil 2020/3030 oder
#     Holzschraube mit Scheibe auf einer Platte). Die Antenne nicht direkt ueber
#     Metall (Profil, Netzteil) legen: Die Antennenseite zeigt am besten ins Freie.
#   - Versatzschiene 3030 (eigener Export): Das Gehaeuse liegt laengs auf dem
#     Profil, eine Laengsseite buendig mit der Profilkante, der Rest steht zur
#     anderen Seite ueber. Die Schiene sitzt mit einer Feder in der Nut und kommt
#     mit 2x M5x12-Linsenkopf (ISO 7380, versenkt) in Hammermuttern ans Profil,
#     das Gehaeuse mit 2x M5x10 durch die Laschen in gedruckte M5-Gewinde der
#     Schiene. Um 180 Grad gedreht liegt die andere Laengsseite buendig.
#
# MESSEN, sobald die Teile da sind: die Buchse (BUCHSE_*). Die Board-Masse
# stammen aus der Zeichnung des Haendlers; LED, BUTTONS, ABOVE und HEADERS_DOWN
# sind mit Fotos des Boards abgeglichen, die USB-C-Buchsen schliessen laut
# Nutzer buendig mit der Platine ab (USBC_OUT = 0).
#
# Ausfuehren in FreeCAD (Python-Konsole):
#   p = "/pfad/zu/cad/ble_bruecke_gehaeuse.py"; exec(open(p).read(), {"__file__": p, "__name__": "__main__"})
# oder ohne Oberflaeche:
#   /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd cad/ble_bruecke_gehaeuse.py
#
# Koordinaten (mm): x entlang des Boards (0 = Kante an den USB-C-Buchsen),
# y quer (0 = Kante mit GPIO19/20, die Buchse liegt bei y < 0), z nach oben
# (0 = Oberseite des Bodens innen).

import math
import os

import FreeCAD as App
import Part
from FreeCAD import Vector as V

# ------------------------------------------------------------------ Board (MESSEN)
BOARD_L, BOARD_W, BOARD_T = 57.15, 27.94, 1.6
PITCH = 2.54
ROW_Y = (1.27, BOARD_W - 1.27)         # untere Reihe (GND GND 19 20 ...), obere (GND 5Vin ...)
ANT_OVER = 6.24                        # Modul (Antenne) ragt ueber die Kante
MODULE_L, MODULE_W, MODULE_H = 25.5, 18.0, 3.2
USBC_Y = (8.64, 19.44)                 # Mitte der beiden USB-C-Buchsen
USBC_W, USBC_H, USBC_OUT, USBC_L = 8.94, 3.26, 0.0, 7.3   # Breite, Hoehe, Ueberstand (buendig), Laenge
BUTTONS = {"BOOT": (28.2, 8.94), "RST": (33.4, 8.94)}
BUTTON_W, BUTTON_H = 3.6, 2.0
LED = (18.0, 18.6)                     # RGB-LED (5050), aus Foto des ARCELI-Boards
ABOVE = 4.0                            # hoechstes Bauteil ueber der Platine (USB-C 3,3)
HEADERS_DOWN = True                    # Stiftleisten nach unten angeloetet
PIN_DOWN = 8.5                         # Stiftleiste unter der Platine (Kunststoff 2,5 + Stift)
PIN_UP = 3.0                           # Stiftenden ueber der Platine

# ------------------------------------------------------------------ Buchse (MESSEN)
BUCHSE_FLANSCH = (23.0, 14.5, 2.0)     # Breite, Hoehe, Dicke des Rahmens vorn
BUCHSE_KOERPER = (20.0, 10.5, 18.5)    # Breite, Hoehe, Laenge hinter dem Rahmen
BUCHSE_AUSSCHNITT = (20.0, 10.5)       # Ausschnitt in der Buchsenplatte
PROBE_STUFEN = (-0.4, 0.0, 0.4)        # Probe: Ausschnitt so viel kleiner/groesser
PLUG_A = (16.0, 8.0, 35.0)             # USB-A-Stecker (Umspritzung)
PLUG_C = (12.0, 6.5, 25.0)             # USB-C-Stecker (Umspritzung)

# ------------------------------------------------------------------ Gehaeuse
WALL = 2.4
FLOOR = 2.0
LID = 3.0                              # traegt die Senkkoepfe
UNDER = 11.0 if HEADERS_DOWN else 3.0  # Platz unter der Platine
TOP_GAP = 0.9                          # ueber dem hoechsten Bauteil
END_OUT, SLOT, END_IN = 2.2, 2.2, 1.0  # Stirnwand: Aussenhaut, Schlitz, Innenhaut
PLATE_T = 2.0                          # Buchsenplatte
PLATE_FIT = 0.15                       # Spiel der Platte im Schlitz, je Seite
GAP_USB = 0.2                          # USB-C-Buchse bis Innenhaut
GAP_ANT = 3.0                          # Antenne bis Wand
GAP_SIDE = 0.5                         # Platine bis Seitenwand
RAIL_Y = (7.0, 21.0)
RAIL_W = 3.0
RAIL_X = (9.0, 50.0)
POST = 2.0
PRESS_GAP = 0.2                        # Stempel bis Modul/USB-C (Board klappert nicht nennenswert)
BOSS_R = 4.25
INSERT_D, INSERT_DEPTH = 4.0, 6.0      # M3-Gewindeeinsatz
SCREW_D = 3.4
SCREW_HEAD = 6.9                       # Senkung 90 Grad, Kopf M3 ISO 10642: 6,72 max
SCREW_SINK = 0.2                       # Kopf so weit unter der Oberflaeche
CABLE_D = 5.5                          # Loch fuer das Netzteilkabel (MESSEN)
CABLE_X, CABLE_Z = 32.0, 6.0
TIE = (10.0, 4.0, 1.6, 1.9)            # Kabelbinder-Bruecke: Laenge, Breite, Tunnelhoehe, Deck
EAR_L, EAR_W, EAR_T, EAR_HOLE = 13.0, 16.0, 4.0, 5.5

# ------------------------------------------------------------------ Versatzschiene 3030
P3030 = dict(size=30.0, open=8.2, lip=2.2, inner=16.5, depth=9.0)   # wie lcd_gehaeuse.py
RAIL_T = 7.0                           # Dicke: Gewinde fuer M5x10 (Lasche 4 + 6 im Gewinde)
RAIL_CORNER = 2.0
RAIL_BOLT_DX = 25.0                    # M5 zum Profil: +-25 mm um die Mitte, unter dem Gehaeuse
RAIL_BOLT_HOLE = 5.5
RAIL_HEAD_D, RAIL_HEAD_SINK = 10.2, 3.0   # Senkbohrung fuer Linsenkopf ISO 7380 (9,5 x 2,75)
RAIL_BOLT_L = 12.0                     # M5 Schiene -> Hammermutter
EAR_BOLT_L = 10.0                      # M5 Lasche -> Schiene
KEY_W, KEY_H, KEY_L = 7.8, 1.5, 24.0   # Feder in der Nutoeffnung (8,2), je Schraube ein Stueck
RAIL_THREAD = True                     # gedrucktes M5-Gewinde; False: Kernloch RAIL_CORE
RAIL_CORE = 4.2                        # Kernloch M5 zum Selbstschneiden
THREAD_P = 0.8                         # M5 Regelgewinde
THREAD_CLEAR = 0.15                    # radiales Spiel des gedruckten Gewindes
THREAD_R_IN = 4.134 / 2 + THREAD_CLEAR    # Kerndurchmesser Mutter D1 = 4,134
THREAD_R_OUT = 5.0 / 2 + THREAD_CLEAR     # Nenndurchmesser
HOLE_LED, HOLE_BUTTON = 3.0, 3.2
FONT = "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
ENGRAVE = 0.6

EXPORT_DIR = (os.path.join(os.path.dirname(os.path.abspath(__file__)), "ble_bruecke")
              if "__file__" in globals() else None)

# ------------------------------------------------------------------ abgeleitet
ZB = UNDER                              # Unterseite Platine
ZT = UNDER + BOARD_T                    # Oberseite Platine
X_IN0 = -USBC_OUT - GAP_USB             # Innenhaut der Stirnwand (USB-Seite)
X_SLOT1 = X_IN0 - END_IN
X_SLOT0 = X_SLOT1 - SLOT
X_OUT0 = X_SLOT0 - END_OUT
X_IN1 = BOARD_L + ANT_OVER + GAP_ANT
X_OUT1 = X_IN1 + WALL
Y_IN1 = BOARD_W + GAP_SIDE
Y_OUT1 = Y_IN1 + WALL
USBC_ZC = ZT + USBC_H / 2
USBC_OPEN_Y = (USBC_Y[0] - PLUG_C[0] / 2 - 0.5, USBC_Y[1] + PLUG_C[0] / 2 + 0.5)
USBC_OPEN_Z = (USBC_ZC - PLUG_C[1] / 2 - 0.75, USBC_ZC + PLUG_C[1] / 2 + 0.75)
FL_W, FL_H, FL_T = BUCHSE_FLANSCH
BD_W, BD_H, BD_L = BUCHSE_KOERPER
WIN_W, WIN_H = FL_W + 1.0, FL_H + 1.0   # Fenster in der Aussenhaut fuer den Rahmen
SLOT_HALF = WIN_W / 2 + 2.0
YS = USBC_OPEN_Y[0] - 1.5 - SLOT_HALF  # Mitte der Buchse
Y_IN0 = YS - SLOT_HALF
Y_OUT0 = Y_IN0 - WALL
ZS = WIN_H / 2 + 0.5                    # Mitte der Buchse ueber dem Boden
TOP = max(ZT + ABOVE + TOP_GAP,          # Oberkante der Waende: Bauteile,
          ZS + WIN_H / 2 + 2.0,            # USB-A-Buchse,
          USBC_OPEN_Z[1] + 1.0)            # Oeffnung fuer den USB-C-Stecker
Y_MID = (Y_IN0 + Y_IN1) / 2
CORNERS = [(X_OUT0, Y_OUT0), (X_OUT0, Y_OUT1), (X_OUT1, Y_OUT0), (X_OUT1, Y_OUT1)]
assert USBC_OPEN_Z[1] < TOP - 0.8, "USB-C-Oeffnung zu hoch"
assert ZS + WIN_H / 2 < TOP - 1.5, "Buchse zu hoch fuer das Gehaeuse"


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def cyl(r, p, d, h):
    return Part.makeCylinder(r, h, p, d)


def fuse(shapes):
    result = shapes[0]
    for s in shapes[1:]:
        result = result.fuse(s)
    return result.removeSplitter()


def text(s, size, cx, cy, z, depth):
    """Schrift in der xy-Ebene, mittig um (cx, cy), von z nach unten ``depth`` tief."""
    try:
        chars = Part.makeWireString(s, FONT, size, 0)
        faces = [Part.Face(wires, "Part::FaceMakerBullseye") for wires in chars if wires]
        shape = fuse([f.extrude(V(0, 0, depth)) for f in faces])
    except Exception as exc:  # noqa: BLE001 - Schrift ist Zierde
        print("Gravur %r ausgelassen: %s" % (s, exc))
        return None
    bb = shape.BoundBox
    shape.translate(V(cx - (bb.XMin + bb.XMax) / 2, cy - (bb.YMin + bb.YMax) / 2, z - depth))
    return shape


# ------------------------------------------------------------------ Unterteil

def make_case():
    outer = fuse([box(X_OUT0, X_OUT1, Y_OUT0, Y_OUT1, -FLOOR, TOP)]
                 + [cyl(BOSS_R, V(x, y, -FLOOR), V(0, 0, 1), TOP + FLOOR) for x, y in CORNERS]
                 + ears())
    case = outer.cut(box(X_IN0, X_IN1, Y_IN0, Y_IN1, 0, TOP + 1))
    # Stirnwand: Oeffnung fuer USB-C, Fenster und Schlitz fuer die Buchsenplatte
    case = case.cut(box(X_OUT0 - 1, X_IN0 + 1, USBC_OPEN_Y[0], USBC_OPEN_Y[1], *USBC_OPEN_Z))
    case = case.cut(box(X_OUT0 - 1, X_SLOT0 + 0.01, YS - WIN_W / 2, YS + WIN_W / 2,
                        ZS - WIN_H / 2, ZS + WIN_H / 2))
    case = case.cut(box(X_SLOT0, X_SLOT1, YS - SLOT_HALF, YS + SLOT_HALF, 0, TOP + 1))
    case = case.cut(box(X_SLOT1 - 0.01, X_IN0 + 1, YS - BD_W / 2 - 1.0, YS + BD_W / 2 + 1.0,
                        ZS - BD_H / 2 - 1.0, ZS + BD_H / 2 + 1.0))
    # Netzteilkabel
    case = case.cut(cyl(CABLE_D / 2, V(CABLE_X, Y_OUT0 - 1, CABLE_Z), V(0, 1, 0), WALL + 2))
    # Gewindeeinsaetze und Laschen
    for x, y in CORNERS:
        case = case.cut(cyl(INSERT_D / 2, V(x, y, TOP - INSERT_DEPTH), V(0, 0, 1), INSERT_DEPTH + 1))
    for x in ear_holes():
        case = case.cut(cyl(EAR_HOLE / 2, V(x, Y_MID, -FLOOR - 1), V(0, 0, 1), EAR_T + 2))
    return fuse([case] + inner_parts())


def ears():
    z0, z1 = -FLOOR, -FLOOR + EAR_T
    return [box(X_OUT0 - EAR_L, X_OUT0 + 1, Y_MID - EAR_W / 2, Y_MID + EAR_W / 2, z0, z1),
            box(X_OUT1 - 1, X_OUT1 + EAR_L, Y_MID - EAR_W / 2, Y_MID + EAR_W / 2, z0, z1),
            cyl(EAR_W / 2, V(X_OUT0 - EAR_L, Y_MID, z0), V(0, 0, 1), EAR_T),
            cyl(EAR_W / 2, V(X_OUT1 + EAR_L, Y_MID, z0), V(0, 0, 1), EAR_T)]


def ear_holes():
    return (X_OUT0 - EAR_L, X_OUT1 + EAR_L)


def inner_parts():
    parts = [box(RAIL_X[0], RAIL_X[1], y - RAIL_W / 2, y + RAIL_W / 2, 0, ZB) for y in RAIL_Y]
    xe = BOARD_L + 0.2
    zp = ZT + 1.0
    # Antennenseite: Anschlag in x, Fuehrung an der Kante y = 0; die Gegenseite fuehrt die Wand
    parts.append(box(xe, xe + POST, -2.2, 3.0, 0, zp))
    parts.append(box(BOARD_L - 9.0, xe + POST, -2.2, -0.2, 0, zp))
    parts.append(box(xe, xe + POST, BOARD_W - 3.0, Y_IN1, 0, zp))
    # Kabelbinder-Bruecke vor dem Kabelloch
    tl, tw, th, td = TIE
    y0 = Y_IN0 + 4.0
    parts.append(box(CABLE_X - tl / 2, CABLE_X + tl / 2, y0, y0 + tw, th, th + td))
    for x in (CABLE_X - tl / 2, CABLE_X + tl / 2 - 2.0):
        parts.append(box(x, x + 2.0, y0, y0 + tw, 0, th))
    return parts


# ------------------------------------------------------------------ Versatzschiene 3030
# Gehaeusekoordinaten: Die Schiene liegt unter dem Boden (z < -FLOOR), das Profil
# laeuft in x. Die Dome der Deckelschrauben sitzen auf den Aussenecken und stehen
# BOSS_R ueber die Wand: Die Profilkante liegt buendig mit ihrer Aussenkante
# (Y_FLUSH), die Wand selbst BOSS_R dahinter. So passt die Schiene zu schon
# gedruckten Gehaeusen; nichts steht ueber das Profil.
Y_FLUSH = Y_OUT0 - BOSS_R

def rail_geometry():
    """(x0, x1, y0, y1, z0, z1) der Schiene, y der Nutmitte, x der Profilschrauben."""
    h0, h1 = ear_holes()
    z1 = -FLOOR
    slot_y = Y_FLUSH + P3030["size"] / 2
    mid = (h0 + h1) / 2
    return ((h0 - EAR_W / 2, h1 + EAR_W / 2, Y_FLUSH, Y_MID + EAR_W / 2, z1 - RAIL_T, z1),
            slot_y, (mid - RAIL_BOLT_DX, mid + RAIL_BOLT_DX))


def thread_groove(x, y, z0, z1):
    """Gewindegang eines M5-Innengewindes (ISO, 60 Grad) als Koerper zum Abziehen."""
    helix = Part.makeHelix(THREAD_P, z1 - z0, THREAD_R_IN)
    helix.translate(V(x, y, z0))
    ri = THREAD_R_IN - 0.1
    wi = 0.75 * THREAD_P / 2 + 0.1 * math.tan(math.radians(30))
    wo = THREAD_P / 16
    pts = [V(x + THREAD_R_OUT, y, z0 - wo), V(x + THREAD_R_OUT, y, z0 + wo),
           V(x + ri, y, z0 + wi), V(x + ri, y, z0 - wi)]
    return Part.Wire(helix).makePipeShell([Part.makePolygon(pts + [pts[0]])], True, True)


def make_rail():
    (x0, x1, y0, y1, z0, z1), slot_y, bolts_x = rail_geometry()
    r = box(x0, x1, y0, y1, z0, z1)
    r = r.makeFillet(RAIL_CORNER, [e for e in r.Edges
                                   if abs(e.Vertexes[0].Point.z - e.Vertexes[1].Point.z) > 1])
    keys = [box(x - KEY_L / 2, x + KEY_L / 2, slot_y - KEY_W / 2, slot_y + KEY_W / 2, z0 - KEY_H, z0)
            for x in bolts_x]
    r = fuse([r] + keys)
    for x in bolts_x:
        r = r.cut(cyl(RAIL_BOLT_HOLE / 2, V(x, slot_y, z0 - KEY_H - 1), V(0, 0, 1), RAIL_T + KEY_H + 2))
        r = r.cut(cyl(RAIL_HEAD_D / 2, V(x, slot_y, z1 - RAIL_HEAD_SINK), V(0, 0, 1), RAIL_HEAD_SINK + 1))
    r = r.removeSplitter()
    holes = ear_holes()
    if not RAIL_THREAD:
        for x in holes:
            r = r.cut(cyl(RAIL_CORE / 2, V(x, Y_MID, z0 - 1), V(0, 0, 1), RAIL_T + 2))
        return r.removeSplitter()
    # Gewinde zuletzt und ohne removeSplitter; Kernloch, Gang und Fase erst
    # vereinigen, dann abziehen (wie in usb_hub_halter.py)
    c = THREAD_R_OUT + 0.3 - THREAD_R_IN          # Fase am Eingang (Laschenseite)
    for x in holes:
        tool = cyl(THREAD_R_IN, V(x, Y_MID, z0 - 1), V(0, 0, 1), RAIL_T + 2)
        tool = tool.fuse(thread_groove(x, Y_MID, z0 - 1.0, z1 + 1.0))
        tool = tool.fuse(Part.makeCone(THREAD_R_IN, THREAD_R_OUT + 0.3, c, V(x, Y_MID, z1 - c), V(0, 0, 1)))
        r = r.cut(tool)
    return r


def thread_probe(rail):
    """Punkte auf dem Gewindezahn einer M5-Schraube (r 2,3 und 2,45): in Phase
    muessen alle frei sein, um eine halbe Steigung versetzt alle im Material."""
    (x0, x1, y0, y1, z0, z1), _slot_y, _bx = rail_geometry()
    x = ear_holes()[0]
    out = []
    for dz in (0.0, THREAD_P / 2):
        hits = n = 0
        for k in range(int(RAIL_T / THREAD_P * 24)):
            a, z = math.radians(k * 15), z0 - 1.0 + THREAD_P * k / 24 + dz
            if z < z0 + 0.6 or z > z1 - 1.2:
                continue
            for rr in (2.3, 2.45):
                n += 1
                hits += rail.isInside(V(x + rr * math.cos(a), Y_MID + rr * math.sin(a), z), 1e-6, False)
        out.append("%d/%d" % (hits, n))
    return tuple(out)


def rail_dummies():
    """3030-Profil (Platzhalter) und die M5-Schrauben."""
    (x0, x1, y0, y1, z0, z1), slot_y, bolts_x = rail_geometry()
    size, half = P3030["size"], P3030["size"] / 2
    prof = box(x0 - 40, x1 + 40, slot_y - half, slot_y + half, z0 - size, z0)
    for hw, d0, d1 in ((P3030["open"] / 2, -0.01, P3030["lip"] + 0.01),
                       (P3030["inner"] / 2, P3030["lip"], P3030["depth"])):
        prof = prof.cut(box(x0 - 50, x1 + 50, slot_y - hw, slot_y + hw, z0 - d1, z0 - d0))
    bolts = []
    for x in bolts_x:
        top = z1 - RAIL_HEAD_SINK
        bolts.append(cyl(9.5 / 2, V(x, slot_y, top), V(0, 0, 1), 2.75))
        bolts.append(cyl(2.4, V(x, slot_y, top - RAIL_BOLT_L), V(0, 0, 1), RAIL_BOLT_L))
    for x in ear_holes():
        top = -FLOOR + EAR_T
        bolts.append(cyl(9.5 / 2, V(x, Y_MID, top), V(0, 0, 1), 2.75))
        bolts.append(cyl(2.0, V(x, Y_MID, top - EAR_BOLT_L), V(0, 0, 1), EAR_BOLT_L))
    return {"Profil_3030": prof, "Schrauben_M5": fuse(bolts)}


# ------------------------------------------------------------------ Deckel

def make_lid():
    lid = fuse([box(X_OUT0, X_OUT1, Y_OUT0, Y_OUT1, TOP, TOP + LID)]
               + [cyl(BOSS_R, V(x, y, TOP), V(0, 0, 1), LID) for x, y in CORNERS])
    # Stempel auf Modul und USB-C-Buchsen
    mx0 = BOARD_L + ANT_OVER - MODULE_L
    my0 = (BOARD_W - MODULE_W) / 2
    lid = lid.fuse(box(BOARD_L - 9.0, BOARD_L - 1.0, my0 + 5.0, my0 + MODULE_W - 5.0,
                       ZT + MODULE_H + PRESS_GAP, TOP + 0.01))
    lid = lid.fuse(box(0.5, 4.5, USBC_Y[0] - 3.5, USBC_Y[1] + 3.5,
                       ZT + USBC_H + PRESS_GAP, TOP + 0.01))
    assert mx0 < BOARD_L - 9.0
    for x, y in CORNERS:
        lid = lid.cut(cyl(SCREW_D / 2, V(x, y, TOP - 1), V(0, 0, 1), LID + 2))
        cone_h = (SCREW_HEAD - SCREW_D) / 2
        z_head = TOP + LID - SCREW_SINK
        lid = lid.cut(Part.makeCone(SCREW_D / 2, SCREW_HEAD / 2, cone_h,
                                    V(x, y, z_head - cone_h), V(0, 0, 1)))
        lid = lid.cut(cyl(SCREW_HEAD / 2, V(x, y, z_head), V(0, 0, 1), SCREW_SINK + 1))
    lid = lid.cut(cyl(HOLE_LED / 2, V(LED[0], LED[1], TOP - 1), V(0, 0, 1), LID + 2))
    for name, (x, y) in BUTTONS.items():
        lid = lid.cut(cyl(HOLE_BUTTON / 2, V(x, y, TOP - 1), V(0, 0, 1), LID + 2))
    labels = [("B", BUTTONS["BOOT"][0], BUTTONS["BOOT"][1] - 4.0, 3.0),
              ("R", BUTTONS["RST"][0], BUTTONS["RST"][1] - 4.0, 3.0),
              ("LED", LED[0], LED[1] - 3.6, 2.6),
              ("BLE-USB", 44.0, 24.0, 4.0)]
    for s, x, y, size in labels:
        t = text(s, size, x, y, TOP + LID, ENGRAVE)
        if t is not None:
            lid = lid.cut(t)
    return lid.removeSplitter()


# ------------------------------------------------------------------ Buchsenplatte

def plate_size():
    return 2 * SLOT_HALF - 2 * PLATE_FIT, TOP - 0.2


def make_plate(cut=BUCHSE_AUSSCHNITT):
    """Buchsenplatte in Einbaulage."""
    w, h = plate_size()
    x0 = X_SLOT0 + (SLOT - PLATE_T) / 2
    plate = box(x0, x0 + PLATE_T, YS - w / 2, YS + w / 2, 0, h)
    plate = plate.cut(box(x0 - 1, x0 + PLATE_T + 1, YS - cut[0] / 2, YS + cut[0] / 2,
                          ZS - cut[1] / 2, ZS + cut[1] / 2))
    # Griffloch oben: mit einem Haken wieder herausziehen
    plate = plate.cut(cyl(2.0, V(x0 - 1, YS, h - 3.0), V(1, 0, 0), PLATE_T + 2))
    return plate.removeSplitter()


def make_probe():
    """Streifen mit drei Ausschnitten (PROBE_STUFEN) zum Testen der Buchse, liegend."""
    cw, ch = BUCHSE_AUSSCHNITT
    step = cw + max(PROBE_STUFEN) + 6.0
    w = 3 * step + 4.0
    h = ch + max(PROBE_STUFEN) + 10.0
    probe = box(0, w, 0, h, 0, PLATE_T)
    for i, d in enumerate(PROBE_STUFEN):
        cx = 2.0 + step * (i + 0.5)
        probe = probe.cut(box(cx - (cw + d) / 2, cx + (cw + d) / 2, h / 2 - (ch + d) / 2 + 1.5,
                              h / 2 + (ch + d) / 2 + 1.5, -1, PLATE_T + 1))
        t = text("%+.1f" % d, 2.5, cx, 2.3, PLATE_T, 0.5)
        if t is not None:
            probe = probe.cut(t)
    return probe


# ------------------------------------------------------------------ Bauteile (Kontrolle)

def dummies():
    d = {}
    d["Platine"] = box(0, BOARD_L, 0, BOARD_W, ZB, ZT)
    mx0 = BOARD_L + ANT_OVER - MODULE_L
    d["Modul"] = box(mx0, BOARD_L + ANT_OVER, (BOARD_W - MODULE_W) / 2, (BOARD_W + MODULE_W) / 2,
                     ZT, ZT + MODULE_H)
    d["USB_C"] = fuse([box(-USBC_OUT, USBC_L - USBC_OUT, y - USBC_W / 2, y + USBC_W / 2, ZT, ZT + USBC_H)
                       for y in USBC_Y])
    rows = []
    for y in ROW_Y:
        if HEADERS_DOWN:
            rows.append(box(PITCH / 4, BOARD_L - PITCH / 4, y - PITCH / 2, y + PITCH / 2, ZB - 2.5, ZB))
            rows.append(box(1.6, BOARD_L - 1.6, y - 0.32, y + 0.32, ZB - PIN_DOWN, ZB - 2.5))
        rows.append(box(1.6, BOARD_L - 1.6, y - 0.32, y + 0.32, ZT, ZT + PIN_UP))
    d["Stiftleisten"] = fuse(rows)
    d["Taster"] = fuse([box(x - BUTTON_W / 2, x + BUTTON_W / 2, y - BUTTON_W / 2, y + BUTTON_W / 2,
                            ZT, ZT + BUTTON_H) for x, y in BUTTONS.values()])
    xf = X_SLOT0 + (SLOT - PLATE_T) / 2        # Aussenseite der Platte
    d["Buchse"] = fuse([box(xf - FL_T, xf, YS - FL_W / 2, YS + FL_W / 2, ZS - FL_H / 2, ZS + FL_H / 2),
                        box(xf, xf + BD_L, YS - BD_W / 2, YS + BD_W / 2, ZS - BD_H / 2, ZS + BD_H / 2)])
    pw, pt, pl = PLUG_A
    d["Stecker_A"] = box(xf - FL_T - pl, xf - FL_T, YS - pw / 2, YS + pw / 2, ZS - pt / 2, ZS + pt / 2)
    cw, ct, cl = PLUG_C
    d["Stecker_C"] = box(-USBC_OUT - cl, -USBC_OUT, USBC_Y[0] - cw / 2, USBC_Y[0] + cw / 2,
                         USBC_ZC - ct / 2, USBC_ZC + ct / 2)
    d["Kabel"] = cyl(CABLE_D / 2 - 0.4, V(CABLE_X, Y_OUT0 - 20, CABLE_Z), V(0, 1, 0), 20 + WALL + 6)
    return d


COLORS = {"Gehaeuse": (0.20, 0.45, 0.80), "Deckel": (0.30, 0.55, 0.90), "Buchsenplatte": (0.85, 0.45, 0.10),
          "Platine": (0.10, 0.10, 0.12), "Modul": (0.75, 0.75, 0.78), "USB_C": (0.80, 0.80, 0.82),
          "Buchse": (0.10, 0.10, 0.10), "Stecker_A": (0.25, 0.25, 0.25), "Stecker_C": (0.25, 0.25, 0.25),
          "Kabel": (0.70, 0.10, 0.10), "Versatzschiene_3030": (0.85, 0.45, 0.10),
          "Profil_3030": (0.75, 0.75, 0.78), "Schrauben_M5": (0.30, 0.30, 0.32)}
#: Teile, die sich absichtlich durchdringen
SKIP = [{"Buchse", "Buchsenplatte"}, {"Stecker_A", "Buchse"}]


def collisions(items):
    found = []
    items = list(items.items())
    for i, (na, a) in enumerate(items):
        for nb, b in items[i + 1:]:
            if {na, nb} in SKIP or not a.BoundBox.intersect(b.BoundBox):
                continue
            v = a.common(b).Volume
            if v > 0.05:
                found.append((na, nb, round(v, 2)))
    return found


def overhangs(shape, limit=0.72, min_area=1.0):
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


def on_bed(shape, flip=False, upright=False):
    s = shape.copy()
    if flip:
        s.rotate(V(0, 0, 0), V(1, 0, 0), 180)
    if upright:
        s.rotate(V(0, 0, 0), V(0, 1, 0), 90)      # Platte flach aufs Druckbett
    bb = s.BoundBox
    s.translate(V(-bb.XMin, -bb.YMin, -bb.ZMin))
    return s


def lid_lift(case, lid, steps=20, step=0.5):
    """Deckel nach oben abnehmen: groesste Ueberschneidung mit dem Unterteil."""
    worst = 0.0
    for i in range(steps + 1):
        m = lid.copy()
        m.translate(V(0, 0, i * step))
        worst = max(worst, m.common(case).Volume)
    return round(worst, 2)


def plate_slide(case, plate, steps=25, step=1.0):
    """Buchsenplatte von oben einschieben."""
    worst = 0.0
    for i in range(steps + 1):
        m = plate.copy()
        m.translate(V(0, 0, i * step))
        worst = max(worst, m.common(case).Volume)
    return round(worst, 2)


def build(export=True):
    name = "ble_bruecke_gehaeuse"
    if name in App.listDocuments():
        App.closeDocument(name)
    doc = App.newDocument(name)
    case, lid, plate, rail = make_case(), make_lid(), make_plate(), make_rail()
    parts = {"Gehaeuse": case, "Deckel": lid, "Buchsenplatte": plate}
    dm = dummies()
    rd = rail_dummies()
    objs = {}
    for n, s in list(parts.items()) + list(dm.items()) + [("Versatzschiene_3030", rail)] + list(rd.items()):
        o = doc.addObject("Part::Feature", n)
        o.Shape = s
        if App.GuiUp:
            o.ViewObject.ShapeColor = COLORS.get(n, (0.40, 0.40, 0.40))
            if n == "Deckel":
                o.ViewObject.Transparency = 60
        objs[n] = o
    doc.recompute()
    printed = {"gehaeuse": on_bed(case), "deckel": on_bed(lid, flip=True),
               "buchsenplatte": on_bed(plate, upright=True), "buchsenplatte_probe": make_probe(),
               "versatzschiene_3030": on_bed(rail, flip=True)}
    allb = dict(parts)
    allb.update(dm)
    allb["Versatzschiene_3030"] = rail
    allb["Profil_3030"] = rd["Profil_3030"]
    (rx0, rx1, ry0, ry1, rz0, rz1), slot_y, _bx = rail_geometry()
    bb = case.BoundBox
    report = {
        "kollisionen": collisions(allb),
        "deckel_abnehmen": lid_lift(case, lid),
        "platte_einschieben": plate_slide(case, plate),
        "aussen_ohne_laschen": (round(X_OUT1 - X_OUT0, 1), round(Y_OUT1 - Y_OUT0, 1), round(TOP + FLOOR + LID, 1)),
        "mit_laschen": (round(bb.XLength, 1), round(bb.YLength, 1)),
        "laschen_abstand": round(ear_holes()[1] - ear_holes()[0], 1),
        "platine_z": (round(ZB, 2), round(ZT, 2)),
        "innen_hoehe": round(TOP, 2),
        "unter_senkung": round(LID - SCREW_SINK - (SCREW_HEAD - SCREW_D) / 2, 2),
        "m3x8_im_einsatz": round(8.0 - (LID - SCREW_SINK), 2),
        "buchse_y_z": (round(YS, 2), round(ZS, 2)),
        "buchsenplatte": tuple(round(v, 2) for v in plate_size()),
        "ueberhaenge_gehaeuse": overhangs(printed["gehaeuse"])[:6],
        "ueberhaenge_deckel": overhangs(printed["deckel"])[:6],
        "solid_ok": {n: (len(s.Solids), s.isValid()) for n, s in list(parts.items()) + [("Schiene", rail)]},
        "volumen_cm3": {n: round(s.Volume / 1000, 1) for n, s in list(parts.items()) + [("Schiene", rail)]},
        "schiene": (round(rx1 - rx0, 1), round(ry1 - ry0, 1), RAIL_T),
        "schiene_buendig": (round(Y_FLUSH - (slot_y - P3030["size"] / 2), 2), round(ry0 - Y_FLUSH, 2)),
        "ueberstand_ueber_profil": (round((slot_y - P3030["size"] / 2) - case.BoundBox.YMin, 2),
                                    round((slot_y - P3030["size"] / 2) - lid.BoundBox.YMin, 2)),
        "gedreht_ueberstand": round(case.BoundBox.YMax - (2 * Y_MID - slot_y + P3030["size"] / 2), 2),
        "nut_zu_laschen": round(Y_MID - slot_y, 2),
        "gewinde_probe": thread_probe(rail) if RAIL_THREAD else None,
        "m5_lasche_unter_schiene": round((-FLOOR + EAR_T - EAR_BOLT_L) - rz0, 2),
        "m5_profil_in_nut": round(RAIL_BOLT_L - (RAIL_T - RAIL_HEAD_SINK), 2),
        "ueberhaenge_schiene": overhangs(printed["versatzschiene_3030"])[:4],
    }
    if export and EXPORT_DIR:
        import Import
        import MeshPart
        os.makedirs(EXPORT_DIR, exist_ok=True)
        doc.saveAs(os.path.join(EXPORT_DIR, "ble_bruecke_gehaeuse.FCStd"))
        Import.export([objs[n] for n in objs], os.path.join(EXPORT_DIR, "ble_bruecke_montage.step"))
        for n, s in printed.items():
            s.exportStep(os.path.join(EXPORT_DIR, n + ".step"))
            MeshPart.meshFromShape(Shape=s, LinearDeflection=0.02, AngularDeflection=0.1,
                                   Relative=False).write(os.path.join(EXPORT_DIR, n + ".stl"))
    return doc, report


if __name__ in ("__main__", "builtins") or not App.GuiUp:
    _doc, _report = build(export=True)
    for _k, _v in _report.items():
        print("%s: %s" % (_k, _v))
