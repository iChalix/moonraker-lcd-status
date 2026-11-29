# Keilgehaeuse fuer die schraege Front des Anycubic i3 Mega (mit Klipper)
#   - LCD 2004 mit I2C-Adapter (PCF8574), Drehgeber HW-040, Arduino Nano
#   - Raspberry Pi 3B+ im Gehaeuse, USB- und Ethernet-Buchsen in der linken Wand
#   - Rueckwand liegt auf der Schraege der Druckerfront und haelt mit
#     Neodym-Magneten (12 x 4 mm) am Stahlblech
#   - Die Front ist weniger geneigt als die Druckerfront, die Oberseite waagerecht
#     und bleibt unter dem Druckbett, das ueber die Front faehrt
#
# Ausfuehren in FreeCAD (Python-Konsole):
#   p = "/pfad/zu/cad/i3mega_gehaeuse.py"; exec(open(p).read(), {"__file__": p, "__name__": "__main__"})
# oder ohne Oberflaeche:
#   /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd cad/i3mega_gehaeuse.py
#
# Drei Koordinatensysteme (alle Masse in mm, x immer nach rechts):
#   Welt:     y nach hinten (in den Drucker), z nach oben. y = z = 0 ist die
#             Unterkante der schraegen Druckerfront.
#   Gehaeuse: y senkrecht zur Front nach hinten, z entlang der Front nach oben.
#             Ursprung: Innenseite der Front auf Hoehe der Bodeninnenseite.
#   Rueckwand: y senkrecht zur Schraege, y = 0 Innenseite der Rueckwand,
#             y = LID Blech; z entlang der Schraege, z = 0 Unterkante der Druckerfront.
#
# Der Nano haengt per kurzem USB-Kabel (Mini-USB-Winkelstecker) an einer USB-Buchse
# des Pi. Das Kabel laeuft innen am Boden nach links und durch einen Schlitz in der
# linken Wand nach aussen. Die Rueckwand (mit Pi und Nano) wird waagerecht von hinten
# in das Gehaeuse geschoben. Das Netzteil steckt mit einem Micro-USB-Winkelstecker oben
# am Pi; sein Kabel geht oben links aus dem Gehaeuse.

import math
import os

import FreeCAD as App
import Part
from FreeCAD import Placement, Rotation
from FreeCAD import Vector as V

# ------------------------------------------------------------------ Drucker
SLOPE_LEN = 70.0      # Druckerfront entlang der Schraege (gemessen)
SLOPE_RUN = 38.0      # Unterkante steht so weit vor der Oberkante (gemessen)
BED_GAP = 10.0        # Bett ueber der Oberkante der Front (gemessen)
BED_OVER = 40.0       # Bett ragt so weit vor die Oberkante (gemessen)
BED_MARGIN = 3.0      # Abstand Gehaeuse - Bett
BETA = math.degrees(math.asin(SLOPE_RUN / SLOPE_LEN))   # Neigung der Druckerfront
TOP_EDGE = SLOPE_LEN * math.cos(math.radians(BETA))    # Hoehe der Oberkante

# ------------------------------------------------------------------ Gehaeuse
TILT = 20.0           # Neigung der Gehaeusefront (Display) gegen die Senkrechte
Z_BOT = 0.5           # Unterseite ueber der Unterkante der Druckerfront
Z_TOP = TOP_EDGE + BED_GAP - BED_MARGIN
DEPTH_BOT = 27.0      # Innentiefe am Boden, waagerecht gemessen
OUT_W = 252.0
WALL = 2.4
FRONT = 2.4
LID = 2.4             # Rueckwand
LIP = 4.6             # Schraubbloecke der Rueckwand ragen so weit ins Gehaeuse
FIT = 0.2
CORNER = 3.0

# LCD 2004 (wie cad/lcd_gehaeuse.py)
PCB_W, PCB_H, PCB_T = 98.0, 60.0, 1.6
HOLE_DX, HOLE_DZ = 93.0, 55.0
BEZEL_W, BEZEL_H = 97.0, 40.0
BEZEL_T = 10.0
DOME_D = 7.5
INSERT_D = 4.0        # Loch fuer Gewindeeinsatz M3
INSERT_DEPTH = 6.5
VA_W, VA_H = 76.0, 25.2
WIN_MARGIN = 0.8
WIN_CHAMFER = 1.6
BACKPACK = (41.5, 19.0, 12.0)
I2C_SPACE = 24.0      # zwischen Pi und Display: Stifte des I2C-Adapters mit Dupont-Steckern
PCB_Z = 5.5           # Unterkante der Displayplatine (Gehaeuse-z)

GAP = 2.0
RIGHT_W = 36.0        # Fach fuer Drehgeber und Nano

# Drehgeber HW-040 (wie cad/lcd_gehaeuse.py)
ENC_DZ = 10.0         # Achse ueber der Displaymitte
ENC_HOLE = 7.4
ENC_BOARD = (19.0, 26.0)
ENC_TOP = 10.0
ENC_BODY = (12.0, 6.5)
ENC_FIT = 0.2
ENC_COLLAR = (1.5, 2.0)
PLUG = (13.0, 6.5, 21.0)
PLUG_RELIEF = 0.5
CLAMP_DX = 14.0
CLAMP_GAP = 0.5
CLAMP_T = 4.0
CLAMP_H = 22.0
CLAMP_POCKET = (15.0, 17.0, 2.0)

# Arduino Nano (hochkant an der Rueckwand, Bauteilseite nach rechts, USB unten)
NANO_L, NANO_W = 43.2, 18.6
NANO_Z0 = 14.0        # Unterkante der Platine (Rueckwand-z); darunter der Winkelstecker
NANO_CLEAR = 10.0
USB_H = 4.5           # Platine + Buchse = 6,0 mm (gemessen), Modell 6,1
HEADER_GAP = (0.3, 0.8)                # freier Rand unten (USB-Ende) / oben
NANO_GRIP = (1.5, 0.5)
TOP_BLOCK = (8.0, 6.0)                 # Halter oben/unten: Breite auf der Stiftseite, Hoehe ueber der Platine (oben)
NANO_CLAMP = (5.0, 6.0)                # Klemme: Tiefe vor der Platine, Hoehe (sonst stoesst sie beim
                                       # Herausziehen der Rueckwand an den Klemmbuegel des Drehgebers)
CLAMP_SCREW = 25.0                     # M3x25 Senkkopf (DIN 7991) von der Blechseite durch Rueckwand
                                       # und USB-Leiste in die Klemme; der Kopf liegt buendig
# ICSP (2x3) auf der Stiftseite, mitten in der Breite, reicht fast bis an die obere Kante
ICSP = (7.8, 0.2, 8.5)                 # Breite quer zur Platine, Abstand zur oberen Kante, Stiftlaenge
NANO_PLUG = (7.5, 11.5, 13.0)          # Mini-USB-Winkelstecker: Dicke (x), Breite, Hoehe - MESSEN
CABLE_D = 4.0

# Raspberry Pi 3B+, parallel zur Rueckwand, Bauteile nach vorne, um 180 Grad gedreht:
# USB/Ethernet nach links, Micro-USB/HDMI oben, GPIO unten
PI_L, PI_W, PI_T = 85.0, 56.0, 1.4
PI_HOLES = ((3.5, 3.5), (61.5, 3.5), (3.5, 52.5), (61.5, 52.5))   # ab SD-Kante / HDMI-Kante
PI_STANDOFF = 5.0     # Rueckwand - Platine
PI_STANDOFF_D = 7.5
PI_INSERT_D = INSERT_D   # Gewindeeinsatz M3; die Loecher im Pi (2,75 mm) auf 3,2 mm aufbohren
PI_INSERT_DEPTH = INSERT_DEPTH
PI_ZB = 1.0           # Unterkante (GPIO-Seite) der Platine, Rueckwand-z
PI_OVERHANG = 2.0     # Buchsen stehen ueber die Platinenkante - MESSEN
PI_PORTS = (("Ethernet", 10.25, 16.0, 13.5),    # Mitte ab HDMI-Kante, Breite, Hoehe
            ("USB_1", 29.0, 14.6, 16.0),
            ("USB_2", 47.0, 14.6, 16.0))
PORT_CLEAR = 0.6
PWR_X = 10.6          # Micro-USB ab SD-Kante
PWR_PLUG = (11.0, 7.0, 8.0)            # Micro-USB-Winkelstecker: Breite, Dicke, Hoehe ueber der Buchse - MESSEN
VENT = (2.0, 5.0)                      # Lueftungsschlitze vor und ueber dem Pi: Breite, Teilung

# Magnete in der Rueckwand, von innen eingeklebt, 0,6 mm Haut zum Blech
MAG_D, MAG_T = 12.0, 4.0
MAG_FIT = 0.15
MAG_SKIN = 0.6
MAGNETS = [(x, z) for x in (10.0, 52.0, 110.0, 155.0, 198.0) for z in (12.0, 56.0)] + \
    [(222.0, 64.5)]                    # (x, Rueckwand-z), alle auf dem Blech (z 0..70)

M3_PILOT = 2.5
M3_CLEAR = 3.4
SCREW_Z = (25.0, 45.0)                 # Schrauben rechts (seitlich) in die Bloecke der Rueckwand
TOP_SCREW_X = (4.6, 120.0)             # Senkkopfschrauben M3 von oben (links sind die Buchsen im Weg)

EXPORT_DIR = (os.path.join(os.path.dirname(os.path.abspath(__file__)), "i3mega")
              if "__file__" in globals() else None)

# ------------------------------------------------------------------ abgeleitet
SB, CB, TB = (math.sin(math.radians(BETA)), math.cos(math.radians(BETA)), math.tan(math.radians(BETA)))
ST, CT, TT = (math.sin(math.radians(TILT)), math.cos(math.radians(TILT)), math.tan(math.radians(TILT)))
IN_W = OUT_W - 2 * WALL
PI_XR = PI_L                            # rechte Kante (SD-Seite) der Pi-Platine; links die Buchsen
PI_ZT = PI_ZB + PI_W                    # obere Kante (HDMI-Seite)
PCB_X = PI_XR + I2C_SPACE
LCD_CX = PCB_X + PCB_W / 2
LCD_CZ = PCB_Z + PCB_H / 2
COMP_R = PCB_X + PCB_W + GAP + RIGHT_W
ENC_X = COMP_R - RIGHT_W / 2
ENC_Z = LCD_CZ + ENC_DZ
NANO_X = COMP_R - NANO_CLEAR - PCB_T
NANO_DC = NANO_W / 2                    # Mitte des Nano, Abstand zur Rueckwand
USB_X = NANO_X + PCB_T + USB_H / 2
NANO_Z1 = NANO_Z0 + NANO_L
assert COMP_R <= IN_W


def plate_inner_y(zw):
    """Welt-y der Innenseite der Rueckwand auf Hoehe zw."""
    return -LID * CB + (zw - LID * SB) * TB


Z_FLOOR = Z_BOT + WALL
CASE_O = V(0, plate_inner_y(Z_FLOOR) - DEPTH_BOT, Z_FLOOR)
CASE_PL = Placement(CASE_O, Rotation(V(1, 0, 0), -TILT))
PLATE_PL = Placement(V(0, -LID * CB, LID * SB), Rotation(V(1, 0, 0), -BETA))


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def pbox(x0, x1, d0, d1, z0, z1):
    """Quader im Rueckwand-System, d = Abstand vor der Innenseite der Rueckwand."""
    return box(x0, x1, -d1, -d0, z0, z1)


def cyl(r, p, d, h):
    return Part.makeCylinder(r, h, p, d)


def fuse(shapes):
    result = shapes[0]
    for s in shapes[1:]:
        result = result.fuse(s)
    return result.removeSplitter()


def case_w(shape):
    return shape.transformGeometry(CASE_PL.toMatrix())


def plate_w(shape):
    return shape.transformGeometry(PLATE_PL.toMatrix())


def to_case(shape):
    return shape.transformGeometry(CASE_PL.inverse().toMatrix())


def to_plate(shape):
    return shape.transformGeometry(PLATE_PL.inverse().toMatrix())


def section(points, x0, x1):
    """Prisma aus einem Querschnitt (Welt-y, Welt-z), von x0 bis x1."""
    pts = [V(x0, y, z) for y, z in points]
    return Part.Face(Part.makePolygon(pts + [pts[0]])).extrude(V(x1 - x0, 0, 0))


def front_y(zw, off):
    """Welt-y der Front (off = Abstand hinter der Innenseite, negativ = aussen)."""
    p = CASE_O + V(0, CT, -ST) * off
    return p.y + (zw - p.z) * TT


# ------------------------------------------------------------------ Grundkoerper
def outer():
    pts = [(front_y(Z_BOT, -FRONT), Z_BOT), (Z_BOT * TB, Z_BOT),
           (Z_TOP * TB, Z_TOP), (front_y(Z_TOP, -FRONT), Z_TOP)]
    s = section(pts, -WALL, IN_W + WALL)
    edges = []
    for e in s.Edges:
        a, b = e.Vertexes[0].Point, e.Vertexes[-1].Point
        if (abs(a.z - b.z) < 1e-6 and abs(a.x - b.x) < 1e-6
                and min(abs(a.z - Z_BOT), abs(a.z - Z_TOP)) < 1e-6
                and min(abs(a.x + WALL), abs(a.x - IN_W - WALL)) < 1e-6):
            edges.append(e)
    return s.makeFillet(CORNER, edges)


def cavity(fit=0.0):
    zb, zt = Z_FLOOR + fit, Z_TOP - WALL - fit
    pts = [(front_y(zb, fit), zb), (front_y(zb, fit) + 300, zb),
           (front_y(zt, fit) + 300, zt), (front_y(zt, fit), zt)]
    return section(pts, fit, IN_W - fit)


def behind():
    pts = [(plate_inner_y(-100), -100), (500, -100), (500, 200), (plate_inner_y(200), 200)]
    return section(pts, -WALL - 5, IN_W + WALL + 5)


# ------------------------------------------------------------------ Gehaeuse-Details (Gehaeuse-System)
def rect_wire(cx, y, cz, w, h):
    pts = [V(cx - w / 2, y, cz - h / 2), V(cx + w / 2, y, cz - h / 2),
           V(cx + w / 2, y, cz + h / 2), V(cx - w / 2, y, cz + h / 2)]
    return Part.makePolygon(pts + [pts[0]])


def holes():
    x0 = LCD_CX - HOLE_DX / 2
    z0 = LCD_CZ - HOLE_DZ / 2
    return [(x0, z0), (x0 + HOLE_DX, z0), (x0, z0 + HOLE_DZ), (x0 + HOLE_DX, z0 + HOLE_DZ)]


def clamp_x():
    return (ENC_X - CLAMP_DX, ENC_X + CLAMP_DX)


def enc_board_back():
    return ENC_BODY[1] + PCB_T


def plug_z():
    bottom = ENC_Z + ENC_TOP - ENC_BOARD[1]
    top = min(bottom + 5.0, ENC_Z - ENC_BODY[0] / 2 - ENC_FIT - 0.5)
    return top - PLUG[2], top


def make_clamp():
    y0 = enc_board_back()
    half = CLAMP_DX + DOME_D / 2
    bar = box(ENC_X - half, ENC_X + half, y0, y0 + CLAMP_T, ENC_Z - CLAMP_H / 2, ENC_Z + CLAMP_H / 2)
    pw, ph, pd = CLAMP_POCKET
    bar = bar.cut(box(ENC_X - pw / 2, ENC_X + pw / 2, y0 - 1, y0 + pd, ENC_Z - ph / 2, ENC_Z + ph / 2))
    for x in clamp_x():
        bar = bar.cut(cyl(M3_CLEAR / 2, V(x, y0 - 1, ENC_Z), V(0, 1, 0), CLAMP_T + 2))
    return case_w(bar.removeSplitter())


def shell_adds():
    adds = [cyl(DOME_D / 2, V(x, -0.5, z), V(0, 1, 0), BEZEL_T + 0.5) for x, z in holes()]
    clamp_h = enc_board_back() - CLAMP_GAP
    adds += [cyl(DOME_D / 2, V(x, -0.5, ENC_Z), V(0, 1, 0), clamp_h + 0.5) for x in clamp_x()]
    i = ENC_BODY[0] / 2 + ENC_FIT
    o = i + ENC_COLLAR[0]
    ch = ENC_COLLAR[1]
    adds += [box(ENC_X - o, ENC_X + o, -0.5, ch, ENC_Z + i, ENC_Z + o),
             box(ENC_X - o, ENC_X - i, -0.5, ch, ENC_Z - i, ENC_Z + o),
             box(ENC_X + i, ENC_X + o, -0.5, ch, ENC_Z - i, ENC_Z + o)]
    return [case_w(a) for a in adds]


def shell_cuts_case():
    clamp_h = enc_board_back() - CLAMP_GAP
    cuts = [cyl(INSERT_D / 2, V(x, BEZEL_T - INSERT_DEPTH, z), V(0, 1, 0), INSERT_DEPTH + 0.1)
            for x, z in holes()]
    cuts += [cyl(INSERT_D / 2, V(x, clamp_h - INSERT_DEPTH, ENC_Z), V(0, 1, 0), INSERT_DEPTH + 0.1)
             for x in clamp_x()]
    ww, wh = VA_W + 2 * WIN_MARGIN, VA_H + 2 * WIN_MARGIN
    cuts.append(Part.makeLoft([
        rect_wire(LCD_CX, -FRONT - 0.01, LCD_CZ, ww + 2 * WIN_CHAMFER + 0.02, wh + 2 * WIN_CHAMFER + 0.02),
        rect_wire(LCD_CX, -FRONT + WIN_CHAMFER, LCD_CZ, ww, wh)], True))
    cuts.append(box(LCD_CX - ww / 2, LCD_CX + ww / 2, -FRONT + WIN_CHAMFER - 0.01, 0.5,
                    LCD_CZ - wh / 2, LCD_CZ + wh / 2))
    cuts.append(cyl(ENC_HOLE / 2, V(ENC_X, -FRONT - 1, ENC_Z), V(0, 1, 0), FRONT + 2))
    z0, z1 = plug_z()
    cuts.append(box(ENC_X - PLUG[0] / 2 - 0.5, ENC_X + PLUG[0] / 2 + 0.5, -PLUG_RELIEF, 0.01, z0 - 0.5, z1 + 0.5))
    return [case_w(c) for c in cuts]


# ------------------------------------------------------------------ Pi (Rueckwand-System)
def pi_box(px0, px1, d0, d1, pz0, pz1):
    """Quader in Pi-Koordinaten (px ab SD-Kante, pz ab HDMI-Kante, d vor der Rueckwand);
    der Pi ist um 180 Grad gedreht eingebaut."""
    return pbox(PI_XR - px1, PI_XR - px0, d0, d1, PI_ZT - pz1, PI_ZT - pz0)


def pi_pt(px, pz):
    return PI_XR - px, PI_ZT - pz


D_COMP = PI_STANDOFF + PI_T             # Bauteilseite des Pi
PWR_TOP = 1.5 + PWR_PLUG[2]             # Stecker ragt so weit ueber die Platinenkante
CABLE_N = (CABLE_D / 2 + 0.6)           # halbe Schlitzbreite


def nano_cable_path():
    """Nano-Kabel: unter dem Nano nach links, am Boden unter Display und Pi entlang."""
    d = 10.0
    zf = (Z_FLOOR - (LID + d) * SB) / CB + CABLE_D / 2 + 0.8
    return [V(USB_X - NANO_PLUG[0] / 2, -NANO_DC, NANO_Z0 - 0.5 - NANO_PLUG[2] / 2),
            V(PCB_X + PCB_W, -d, zf), V(-WALL - 6.0, -d, zf)]


def power_cable_path():
    x, z = pi_pt(PWR_X, -PWR_TOP + PWR_PLUG[2] / 2)
    d = D_COMP + 1.5
    return [V(x - PWR_PLUG[0] / 2, -d, z), V(-WALL - 6.0, -d, z)]


def hull2d(pts):
    pts = sorted(set(pts))
    if len(pts) < 3:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


# Einschubrichtung der Rueckwand: waagerecht von hinten (Rueckwand-System: y, z)
SLIDE = (CB, SB)


def swept(x0, x1, y0, y1, z0, z1, length=40.0):
    """Rechteck (y, z) entlang der Einschubrichtung nach hinten verlaengert."""
    rect = [(y0, z0), (y1, z0), (y1, z1), (y0, z1)]
    pts = rect + [(y + SLIDE[0] * length, z + SLIDE[1] * length) for y, z in rect]
    poly = [V(x0, y, z) for y, z in hull2d(pts)]
    return Part.Face(Part.makePolygon(poly + [poly[0]])).extrude(V(x1 - x0, 0, 0))


def wall_notches():
    """Aussparungen in der linken Wand, schraeg nach hinten offen, damit Buchsen und
    Kabel beim Einschieben der Rueckwand hindurchgleiten. Zungen an der Rueckwand
    fuellen den Rest der Aussparung hinter den Buchsen."""
    cuts, sweeps, keep = [], [], []
    for _, c, w, h in PI_PORTS:
        zc = PI_ZT - c
        hw = w / 2 + PORT_CLEAR
        y_front = -(D_COMP + h)
        cuts.append(swept(-WALL - 1, 1.0, y_front - PORT_CLEAR, -D_COMP + 0.3, zc - hw, zc + hw))
        sweeps.append(swept(-WALL, -FIT, y_front, -D_COMP, zc - hw + FIT, zc + hw - FIT))
        keep.append(box(-WALL - 1, 1.0, y_front - PORT_CLEAR - 1, -D_COMP + 0.3, zc - hw, zc + hw))
    for path in (nano_cable_path(), power_cable_path()):
        p = path[-1]
        cuts.append(swept(-WALL - 1, 1.0, p.y - CABLE_N, p.y + CABLE_N, p.z - CABLE_N, p.z + CABLE_N))
        keep.append(box(-WALL - 1, 1.0, p.y - CABLE_N, p.y + CABLE_N, p.z - CABLE_N, p.z + CABLE_N))
    # Zungen: was die Buchsen beim Einschieben freiraeumen, ausser Buchsen und Kabeln selbst
    tongue = fuse(sweeps).cut(fuse(keep)).common(box(-WALL - 1, 1.0, -50, 0.5, -50, 150))
    return cuts, [tongue.removeSplitter()]


# ------------------------------------------------------------------ Teile
def top_screw_y():
    """Welt-y der Schrauben von oben: knapp vor der Rueckwand."""
    return plate_inner_y(Z_TOP - WALL - FIT) - 4.0


def top_blocks():
    """Bloecke an der Rueckwand unter der Gehaeusedecke (Welt-System)."""
    zt = Z_TOP - WALL - FIT
    y = plate_inner_y(zt)
    keep = cavity(FIT).fuse(behind()).common(outer())
    return [box(x - 4.5, x + 4.5, y - 7.0, y + 20.0, zt - 9.0, zt).common(keep) for x in TOP_SCREW_X]


def make_shell():
    s = outer().cut(cavity()).cut(behind())
    s = fuse([s] + shell_adds())
    cuts = shell_cuts_case()
    for z in SCREW_Z:
        cuts.append(plate_w(cyl(M3_CLEAR / 2, V(IN_W - 1, -LIP / 2, z), V(1, 0, 0), WALL + 2)))
    for x in TOP_SCREW_X:
        y = top_screw_y()
        cuts.append(cyl(M3_CLEAR / 2, V(x, y, Z_TOP - WALL - 1), V(0, 0, 1), WALL + 2))
        cuts.append(Part.makeCone(M3_CLEAR / 2, 3.3, 1.8, V(x, y, Z_TOP - 1.8), V(0, 0, 1)))
        cuts.append(cyl(3.3, V(x, y, Z_TOP - 0.01), V(0, 0, 1), 1.0))
    notch, _ = wall_notches()
    cuts += [plate_w(n) for n in notch]
    # Lueftung: Schlitze in der Front vor dem Pi (Luft rein) und oben (Luft raus)
    x = 8.0
    while x <= PI_XR - 6.0:
        cuts.append(case_w(box(x - VENT[0] / 2, x + VENT[0] / 2, -FRONT - 1, 0.5, 8.0, 52.0)))
        y0, y1 = front_y(Z_TOP, 0) + 4.0, plate_inner_y(Z_TOP) - 4.0
        if all(abs(x - sx) > 6.0 for sx in TOP_SCREW_X):
            cuts.append(box(x - VENT[0] / 2, x + VENT[0] / 2, y0, y1, Z_TOP - WALL - 1, Z_TOP + 1))
        x += VENT[1]
    for c in cuts:
        s = s.cut(c)
    return s.removeSplitter()


def nano_clamp_screw():
    """x, z (Rueckwand-System) der Schraube der Nano-Klemme: rechts neben der USB-Buchse."""
    return NANO_X + PCB_T + USB_H + 1.8, NANO_Z0 + NANO_CLAMP[1] / 2


# ------------------------------------------------------------------ Nano-Klemme
# Liegt vorne an der Unterkante des Nano. Die M3-Senkkopfschraube geht von der Blechseite durch
# Rueckwand und USB-Leiste in die Klemme, zieht sie an und presst die Platine gegen die Rueckwand.
def make_nano_clamp():
    """Links nur eine schmale Zunge vor der Platine: davor sitzen Platine und Stecker des
    Drehgebers. Der volle Block mit der Schraube liegt rechts daneben."""
    cd, ch = NANO_CLAMP
    xl, xr, dt = NANO_X + 0.4, NANO_X + PCB_T + 2.0, 2.6
    body = pbox(xr, IN_W - FIT - 0.3, NANO_W, NANO_W + cd, NANO_Z0, NANO_Z0 + ch)
    body = body.fuse(pbox(xl, xr + 0.5, NANO_W, NANO_W + dt, NANO_Z0, NANO_Z0 + ch))
    sx, sz = nano_clamp_screw()
    body = body.cut(cyl(M3_PILOT / 2, V(sx, -NANO_W - cd - 1, sz), V(0, 1, 0), cd + 2))
    return plate_w(body.removeSplitter())


def make_back():
    plate = outer().common(behind())
    feats = []
    # Schraubbloecke links/rechts
    for z in SCREW_Z:
        feats.append(pbox(IN_W - 5.0, IN_W - FIT, -0.5, LIP, z - 3.5, z + 3.5))
    # Halter fuer den Nano (Platine wird von vorne an die Rueckwand geschoben, vorne sitzt
    # die Nano-Klemme, danach wird der Winkelstecker von unten aufgesteckt).
    # unten: Sockel unter der Platine (vorne nur bis zur Kante, davor der Drehgeber); unter der
    # Buchse frei fuer den Winkelstecker. Rechts neben der USB-Buchse eine Leiste
    # (Anschlag nach rechts), durch die die Schraube der Klemme laeuft.
    cd, ch = NANO_CLAMP
    sx, sz = nano_clamp_screw()
    yc = -NANO_DC
    usb_r = NANO_X + PCB_T + USB_H
    pt, pw, _ = NANO_PLUG
    bottom = box(NANO_X - TOP_BLOCK[0], NANO_X + PCB_T - 0.3, -(NANO_W + 0.5), 0.5, NANO_Z0 - 4.0, NANO_Z0)
    bottom = bottom.cut(box(USB_X - pt / 2 - 0.5, USB_X + pt / 2 + 0.5, yc - pw / 2 - 0.5, yc + pw / 2 + 0.5,
                            NANO_Z0 - 10, NANO_Z0 + 0.01))
    rail = box(usb_r + 0.2, IN_W - FIT, -(NANO_W - 0.2), 0.5, NANO_Z0 - 0.3, NANO_Z0 + ch)
    # oben: Block ueber der Platine; die Backen fassen die Platine nur hinten an der
    # Rueckwand, davor ist auf der Stiftseite Platz fuer den ICSP-Stecker
    zt = NANO_Z1 + 0.3
    zg = NANO_Z1 - NANO_GRIP[1]
    df = NANO_DC - ICSP[0] / 2 - 0.8       # hinter dem ICSP-Stecker
    top = box(NANO_X - 0.2, IN_W - FIT, -(NANO_W - 1.0), 0.5, zt, NANO_Z1 + TOP_BLOCK[1])
    top = top.fuse(box(NANO_X - TOP_BLOCK[0], NANO_X - 0.2, -df, 0.5, zg, NANO_Z1 + TOP_BLOCK[1]))
    top = top.fuse(box(NANO_X + PCB_T + 0.2, NANO_X + PCB_T + 2.0, -df, 0.5, zg, zt))
    feats += [bottom, rail, top]
    # Abstandshalter Pi
    for hx, hz in PI_HOLES:
        x, z = pi_pt(hx, hz)
        feats.append(cyl(PI_STANDOFF_D / 2, V(x, -PI_STANDOFF, z), V(0, 1, 0), PI_STANDOFF + 0.5))
    # Dome fuer die Magnete
    boss_y = -(MAG_T + MAG_SKIN + 0.2 - LID)
    for x, z in MAGNETS:
        feats.append(cyl(MAG_D / 2 + 2.0, V(x, boss_y, z), V(0, 1, 0), -boss_y + 0.5))
    # alles, was ins Gehaeuse ragt, auf den Innenraum begrenzen
    inner = to_plate(cavity(FIT))
    feats = [f.common(inner) for f in feats]
    _, tongues = wall_notches()
    back = fuse([to_plate(plate)] + feats + tongues + [to_plate(b) for b in top_blocks()])
    cuts = []
    for x, z in MAGNETS:
        cuts.append(cyl(MAG_D / 2 + MAG_FIT, V(x, boss_y - 0.1, z), V(0, 1, 0), MAG_T + 0.3))
    for hx, hz in PI_HOLES:
        x, z = pi_pt(hx, hz)
        cuts.append(cyl(PI_INSERT_D / 2, V(x, -PI_STANDOFF - 0.1, z), V(0, 1, 0), PI_INSERT_DEPTH + 0.1))
    # Schraube der Nano-Klemme: Senkung in der Blechseite, Durchgang durch die USB-Leiste
    sx, sz = nano_clamp_screw()
    cuts.append(cyl(M3_CLEAR / 2, V(sx, -NANO_W - 1, sz), V(0, 1, 0), NANO_W + LID + 2))
    cuts.append(Part.makeCone(M3_CLEAR / 2, 3.3, 1.8, V(sx, LID - 1.8, sz), V(0, 1, 0)))
    cuts.append(cyl(3.3, V(sx, LID - 0.01, sz), V(0, 1, 0), 1.0))
    for z in SCREW_Z:
        cuts.append(cyl(M3_PILOT / 2, V(IN_W + 1, -LIP / 2, z), V(-1, 0, 0), 6.0))
    for x in TOP_SCREW_X:
        cuts.append(to_plate(cyl(M3_PILOT / 2, V(x, top_screw_y(), Z_TOP - WALL - FIT - 7.0), V(0, 0, 1), 7.5)))
    for c in cuts:
        back = back.cut(c)
    return plate_w(back.removeSplitter())


# ------------------------------------------------------------------ Bauteile (nur zur Kontrolle)
def cable(points, d):
    segs = []
    for a, b in zip(points, points[1:]):
        v = b - a
        segs.append(cyl(d / 2, a, v, v.Length))
        segs.append(Part.makeSphere(d / 2, b))
    return fuse(segs)


def dummies_case():
    d = {}
    d["LCD_Platine"] = box(PCB_X, PCB_X + PCB_W, BEZEL_T, BEZEL_T + PCB_T, PCB_Z, PCB_Z + PCB_H)
    d["LCD_Rahmen"] = box(LCD_CX - BEZEL_W / 2, LCD_CX + BEZEL_W / 2, 0, BEZEL_T,
                          LCD_CZ - BEZEL_H / 2, LCD_CZ + BEZEL_H / 2)
    bw, bh, bt = BACKPACK
    y0 = BEZEL_T + PCB_T
    bz1 = PCB_Z + PCB_H - 1.0
    d["I2C_Adapter"] = box(PCB_X + 4, PCB_X + 4 + bw, y0, y0 + bt, bz1 - bh, bz1)
    d["I2C_Stecker"] = box(PCB_X - I2C_SPACE + 2.0, PCB_X + 4, y0 + 2, y0 + 8, bz1 - bh / 2 - 6, bz1 - bh / 2 + 6)
    ex = ENC_X
    bw, bd = ENC_BODY
    d["Drehgeber"] = fuse([
        box(ex - bw / 2, ex + bw / 2, 0, bd, ENC_Z - bw / 2, ENC_Z + bw / 2),
        cyl(3.5, V(ex, 0, ENC_Z), V(0, -1, 0), 7.0),
        cyl(3.0, V(ex, -7, ENC_Z), V(0, -1, 0), 13.0)])
    w, h = ENC_BOARD
    d["Drehgeber_Platine"] = box(ex - w / 2, ex + w / 2, bd, bd + PCB_T, ENC_Z + ENC_TOP - h, ENC_Z + ENC_TOP)
    z0, z1 = plug_z()
    d["Drehgeber_Stecker"] = box(ex - PLUG[0] / 2, ex + PLUG[0] / 2, bd - PLUG[1], bd, z0, z1)
    return {n: case_w(s) for n, s in d.items()}


def dummies_plate():
    d = {}
    zh0, zh1 = NANO_Z0 + HEADER_GAP[0], NANO_Z1 - HEADER_GAP[1]
    yc = -NANO_DC
    d["Nano"] = box(NANO_X, NANO_X + PCB_T, -NANO_W, 0, NANO_Z0, NANO_Z1)
    d["Nano_USB"] = box(NANO_X + PCB_T, NANO_X + PCB_T + USB_H, yc - 3.9, yc + 3.9, NANO_Z0 - 0.3, NANO_Z0 + 9)
    d["Nano_ICSP"] = box(NANO_X - ICSP[2], NANO_X, yc - ICSP[0] / 2, yc + ICSP[0] / 2,
                         NANO_Z1 - 6.0, NANO_Z1 - ICSP[1])
    sx, sz = nano_clamp_screw()
    d["Klemmschraube"] = fuse([Part.makeCone(1.5, 3.0, 1.7, V(sx, LID - 1.7, sz), V(0, 1, 0)),
                               cyl(M3_PILOT / 2, V(sx, LID, sz), V(0, -1, 0), CLAMP_SCREW)])
    d["Nano_Leisten"] = fuse([box(NANO_X - 2.5, NANO_X, y - 1.27, y + 1.27, zh0, zh1)
                              for y in (-NANO_W + 1.4, -1.4)])
    d["Nano_Stecker"] = fuse([box(NANO_X - 21.5, NANO_X - 2.5, y - 1.27, y + 1.27, zh0, zh1)
                              for y in (-NANO_W + 1.4, -1.4)])
    pt, pw, ph = NANO_PLUG
    d["Nano_Winkelstecker"] = box(USB_X - pt / 2, USB_X + pt / 2, yc - pw / 2, yc + pw / 2,
                                  NANO_Z0 - 0.5 - ph, NANO_Z0 - 0.5)
    d["Nano_Kabel"] = cable(nano_cable_path(), CABLE_D)
    # Pi
    d["Pi_Platine"] = pi_box(0, PI_L, PI_STANDOFF, D_COMP, 0, PI_W)
    for name, c, w, h in PI_PORTS:
        d["Pi_" + name] = pi_box(PI_L + PI_OVERHANG - 17.5, PI_L + PI_OVERHANG, D_COMP, D_COMP + h, c - w / 2, c + w / 2)
    d["Pi_MicroUSB"] = pi_box(PWR_X - 4.0, PWR_X + 4.0, D_COMP, D_COMP + 3.0, -1.5, 4.5)
    d["Pi_HDMI"] = pi_box(32 - 7.5, 32 + 7.5, D_COMP, D_COMP + 6.5, -1.0, 11.5)
    d["Pi_Audio"] = pi_box(53.5 - 3.5, 53.5 + 3.5, D_COMP, D_COMP + 6.0, -2.0, 12.5)
    d["Pi_GPIO"] = pi_box(7.1, 57.9, D_COMP, D_COMP + 8.5, 49.9, 55.0)
    d["Pi_SD"] = pi_box(-2.5, 12.0, PI_STANDOFF - 1.5, PI_STANDOFF, 22.0, 34.0)
    pw_, pd, ph = PWR_PLUG
    dc = D_COMP + 1.5
    d["Netzteilstecker"] = pi_box(PWR_X - pw_ / 2, PWR_X + pw_ / 2, dc - pd / 2, dc + pd / 2, -PWR_TOP, -1.5)
    d["Netzteilkabel"] = cable(power_cable_path(), CABLE_D)
    d["Magnete"] = fuse([cyl(MAG_D / 2, V(x, LID - MAG_SKIN - MAG_T, z), V(0, 1, 0), MAG_T)
                         for x, z in MAGNETS])
    return {n: plate_w(s) for n, s in d.items()}


def dummies_printer():
    x0, x1 = -WALL - 20, IN_W + WALL + 20
    base = section([(0, 0), (SLOPE_RUN, TOP_EDGE), (250, TOP_EDGE), (250, 0)], x0, x1)
    bed = box(x0, x1, SLOPE_RUN - BED_OVER, 250, TOP_EDGE + BED_GAP, TOP_EDGE + BED_GAP + 8)
    return {"Druckerfront": base, "Druckbett": bed}


COLORS = {
    "Gehaeuse": (0.20, 0.22, 0.25), "Rueckwand": (0.30, 0.32, 0.36), "Klemmbuegel": (0.85, 0.45, 0.10),
    "Nano_Klemme": (0.85, 0.45, 0.10), "Klemmschraube": (0.70, 0.70, 0.72), "Nano_ICSP": (0.10, 0.10, 0.10),
    "LCD_Platine": (0.10, 0.50, 0.15), "LCD_Rahmen": (0.05, 0.05, 0.05), "I2C_Adapter": (0.10, 0.25, 0.70),
    "Drehgeber": (0.60, 0.60, 0.62), "Drehgeber_Platine": (0.10, 0.25, 0.70), "Nano": (0.10, 0.25, 0.70),
    "Pi_Platine": (0.10, 0.50, 0.15), "Pi_Ethernet": (0.80, 0.80, 0.82), "Pi_USB_1": (0.80, 0.80, 0.82),
    "Pi_USB_2": (0.80, 0.80, 0.82), "Pi_MicroUSB": (0.80, 0.80, 0.82), "Pi_HDMI": (0.80, 0.80, 0.82),
    "Nano_USB": (0.80, 0.80, 0.82), "Magnete": (0.70, 0.70, 0.75),
    "Druckerfront": (0.55, 0.55, 0.58), "Druckbett": (0.75, 0.20, 0.20),
}
SKIP = [{"Magnete", "Rueckwand"}, {"Nano_Kabel", "Nano_Winkelstecker"}, {"Netzteilkabel", "Netzteilstecker"},
        {"Netzteilstecker", "Pi_MicroUSB"}]


def collisions(items):
    found = []
    items = list(items.items())
    for i, (na, a) in enumerate(items):
        for nb, b in items[i + 1:]:
            if {na, nb} in SKIP or ({na, nb} & {"Druckerfront", "Druckbett"} and {na, nb} & {"Netzteilkabel", "Nano_Kabel"}):
                continue
            if not a.BoundBox.intersect(b.BoundBox):
                continue
            v = a.common(b).Volume
            if v > 0.05:
                found.append((na, nb, round(v, 2)))
    return found


def assembly_sweep(parts, dc, dp, steps=30, step=1.0):
    """Rueckwand samt Pi und Nano waagerecht nach hinten abziehen."""
    mov = [parts["Rueckwand"], parts["Nano_Klemme"]] + [s for n, s in dp.items() if n not in ("Nano_Kabel", "Netzteilkabel", "Magnete")]
    fixed = [parts["Gehaeuse"], parts["Klemmbuegel"]] + list(dc.values())
    direction = V(0, 1, 0)
    worst = 0.0
    for i in range(1, steps + 1):
        off = direction * (i * step)
        for m in mov:
            mm = m.copy()
            mm.translate(off)
            for f in fixed:
                if mm.BoundBox.intersect(f.BoundBox):
                    worst = max(worst, mm.common(f).Volume)
    return round(worst, 2)


def print_oriented(name, shape):
    if name == "Rueckwand":
        s = to_plate(shape)
        s.rotate(V(0, 0, 0), V(1, 0, 0), -90)     # Blechseite auf das Druckbett
    elif name == "Nano_Klemme":
        s = to_plate(shape)
        s.rotate(V(0, 0, 0), V(1, 0, 0), 90)      # Vorderseite auf das Druckbett
    else:
        s = to_case(shape)
        s.rotate(V(0, 0, 0), V(1, 0, 0), 90 if name == "Gehaeuse" else -90)   # Front / Aussenseite unten
    bb = s.optimalBoundingBox()
    s.translate(V(-bb.XMin, -bb.YMin, -bb.ZMin))
    return s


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


def build(export=True, sweep=True):
    name = "i3mega_gehaeuse"
    if name in App.listDocuments():
        App.closeDocument(name)
    doc = App.newDocument(name)
    parts = {"Gehaeuse": make_shell(), "Rueckwand": make_back(), "Klemmbuegel": make_clamp(),
             "Nano_Klemme": make_nano_clamp()}
    dc, dp, dpr = dummies_case(), dummies_plate(), dummies_printer()
    objs = {}
    for n, s in list(parts.items()) + list(dc.items()) + list(dp.items()) + list(dpr.items()):
        o = doc.addObject("Part::Feature", n)
        o.Shape = s
        o.Visibility = n not in dpr
        if App.GuiUp:
            o.ViewObject.ShapeColor = COLORS.get(n, (0.10, 0.10, 0.10))
            if n in dpr:
                o.ViewObject.Transparency = 60
                o.ViewObject.Visibility = True
        objs[n] = o
    doc.recompute()
    allb = dict(parts)
    allb.update(dc)
    allb.update(dp)
    allb.update(dpr)
    sh = parts["Gehaeuse"].optimalBoundingBox()
    report = {
        "neigung_drucker": round(BETA, 1),
        "aussen_b_h": (round(OUT_W, 1), round(Z_TOP - Z_BOT, 1)),
        "vorstand_unten": round(-front_y(Z_BOT, -FRONT), 1),
        "abstand_bett": round(TOP_EDGE + BED_GAP - max(sh.ZMax, parts["Rueckwand"].optimalBoundingBox().ZMax), 2),
        "kollisionen": collisions(allb),
        "montage": assembly_sweep(parts, dc, dp) if sweep else None,
        "ueberhaenge": {n: overhangs(print_oriented(n, s)) for n, s in parts.items()},
        "volumen_cm3": {n: round(s.Volume / 1000, 1) for n, s in parts.items()},
        "solid_ok": {n: (len(s.Solids), s.isValid()) for n, s in parts.items()},
        "druckmasse": {n: tuple(round(v, 1) for v in (lambda b: (b.XLength, b.YLength, b.ZLength))(
            print_oriented(n, s).optimalBoundingBox())) for n, s in parts.items()},
    }
    if export and EXPORT_DIR:
        import Import
        import MeshPart
        os.makedirs(EXPORT_DIR, exist_ok=True)
        doc.saveAs(os.path.join(EXPORT_DIR, "i3mega_gehaeuse.FCStd"))
        Import.export([objs[n] for n in parts], os.path.join(EXPORT_DIR, "i3mega_gehaeuse.step"))
        Import.export([objs[n] for n in list(parts) + list(dc) + list(dp)],
                      os.path.join(EXPORT_DIR, "i3mega_gehaeuse_mit_bauteilen.step"))
        for n, s in parts.items():
            p = print_oriented(n, s)
            p.exportStep(os.path.join(EXPORT_DIR, n.lower() + ".step"))
            MeshPart.meshFromShape(Shape=p, LinearDeflection=0.02, AngularDeflection=0.1,
                                   Relative=False).write(os.path.join(EXPORT_DIR, n.lower() + ".stl"))
    return doc, report


if __name__ in ("__main__", "builtins") or not App.GuiUp:
    _doc, _report = build(export=True)
    print(_report)
