# Gehaeuse (Entwurf) fuer ein Klipper-Tablet mit Elecrow CrowPanel 7.0" Basic
# (DIS08070H V3.0, 800x480) und LiPo-Akku 656090 (90 x 60 x 6,5 mm).
#
# Aufbau:
#   - Front: Rahmen vor dem Glas. Die Platine wird mit 4x M3x6 von hinten auf
#     Dome geschraubt (Gewindeeinsaetze M3).
#   - Rueckwand: flache Schale, 4x M3x12 Senkkopf in Gewindeeinsaetze der Front.
#   - Ruecken: Akkufach, 4x M3x6 Senkkopf von innen durch die Rueckwand. Die
#     Rueckwand trennt den Akku von der Elektronik.
#   - Buegel: klappt als Tischstaender aus, 2x M3x16 seitlich in den Ruecken,
#     Anschlag bei OPEN Grad, eingeklappt halten ihn Magnete 6x2.
#   - Licht: je Seite 2x 4 LEDs vom WS2812B-Streifen (12 mm breit, 144 LEDs/m)
#     hinter durchscheinenden Segmenten, die um die Kante greifen.
#
# Die Masse des Displays stammen aus dem 3D-Modell, der Platinendatei (V3.0) und
# der Masszeichnung von Elecrow. Am Geraet nachmessen: Abstand Glas bis Platine,
# die Unterlagen nennen dafuer 5,3 bis 5,7 mm (hier 5,5).
#
# Drucken: alle Teile mit der Aussenseite aufs Bett, bis zu vier Farben
# (Grund, Licht = durchscheinend, Platten, Akzent). Alles ohne Stuetzen.
#
# Ausfuehren:
#   /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd klipper_tablet/gehaeuse.py
#
# Koordinaten (mm): Blick von vorn, Mitte der Platine; u nach rechts, v nach oben,
# w nach vorn, w = 0 auf dem Glas.

import math
import os

import FreeCAD as App
import Part
from FreeCAD import Vector as V

# ------------------------------------------------------------------ Display
PCB = (181.0, 104.0)
PCB_FRONT, PCB_BACK = -5.5, -7.1
PARTS_BACK = -12.7                     # hoechstes Bauteil (Stecker am Rand)
GLASS = (165.3, 100.4)
ACTIVE = (-78.4, 75.4, -40.5, 45.1)    # sichtbares Bild: u0 u1 v0 v1
HOLES = (87.0, 48.5)
USB_V, USB_W = -0.7, -8.7
KEYS = [(-85.0, 32.8), (-85.0, 18.4)]  # BOOT, RESET, werden von hinten gedrueckt
KEYS_W = PCB_BACK - 2.0
BAT_V, TF_U, SPK_U = -29.0, -58.4, 45.1
HEADERS = [(46.0, 58.0), (14.0, 26.0), (-18.0, -6.0), (-66.3, -45.3)]   # J6, J7, J10, J4: u von, bis
HEADERS_V, HEADERS_H = 41.0, 6.0       # untere Kante (die flachen Loetbeine reichen 1,5 mm weiter), Hoehe ueber der Platine (gemessen 5 bis 6)
TAPE, RIBBON = (-49.0, -22.0, 1.1), (-17.0, 15.0, 0.6)   # Klebeband (gemessen) und Flachkabel (Foto) stehen unten ueber die Platine: u0 u1 Ueberstand

# ------------------------------------------------------------------ Akku
BATTERY = (90.0, 60.0, 6.5)
BATTERY_AIR = (2.5, 2.5, 1.0)          # der Akku darf etwas dicker werden

# ------------------------------------------------------------------ Gehaeuse
WALL = 2.4
MARGIN_U, MARGIN_V = 13.0, 1.0         # seitlich Platz fuer LED-Streifen, Akkustecker, Antenne
IU, IV = PCB[0] / 2 + MARGIN_U, PCB[1] / 2 + MARGIN_V
OU, OV = IU + WALL, IV + WALL
CORNER = 10.0
FACE_IN, FACE = 0.3, 2.1
EDGE, EDGE_BACK = 3.0, 1.5
SPLIT = PCB_BACK
RIM, RIM_T, PLAY = 1.5, 1.1, 0.2       # Falz zwischen Front und Rueckwand
BACK_IN, BACK = -13.4, -15.6
TAPE_AIR = (-53.0, 19.0, 0.8)           # Aussparung dafuer innen in der Front: u0 u1 Tiefe
VIEW = 1.5                             # Rand um das sichtbare Bild
INSERT3 = 4.0
CASE_SCREWS = [(su * 98.4, sv * 47.2) for su in (-1, 1) for sv in (-1, 1)]
SINK = 1.5
USB_HOLE, USB_WALL = (13.6, 8.0), 1.6  # Tunnel fuer den ganzen Stecker
SLIT = PCB[0] / 2 + 0.7
CABLE = (-57.0, 16.0, 10.0, 8.0)       # Durchgang fuer den Akkustecker, None = geschlossen, dann auch ohne Zugentlastung

# ------------------------------------------------------------------ Licht
LED_V = (17.5, 34.2)                   # Mitte der Leuchtsegmente, oben und unten
LED_STEP, LED_N = 1000 / 144, 4        # LED-Abstand, LEDs je Streifenstueck (zwei je Segment)
STRIP = (91.1, 103.1)                  # Streifen quer: von, bis
STRIP_W = -5.3                         # Vorderseite des Streifens
SEAT = (91.4, 102.9, 13.4, 38.3)       # Auflage in der Rueckwand: quer von, bis, laengs von, bis; die Enden mit den Loetstellen bleiben frei
CHAIN = [(1, 1, 1), (-1, 1, -1), (-1, -1, -1), (1, -1, 1)]   # Reihenfolge der Streifen: Seite u, Seite v, Datenrichtung
CLIP = (5.0, 1.4, 8.0, 1.7, 0.4, 0.3)  # Kabelhalter: Breite innen (drei Litzen nebeneinander), Wand, Laenge, Hoehe bis zur Nase, Lippe, Fase
CLIP_OPEN = 1.3                        # Oeffnung oben: eine Litze geht gerade so durch
LANE_TOP, LANE_BOTTOM, LANE_LEFT, LANE_RIGHT, LANE_POWER = 38.0, -36.0, -79.0, 82.0, 13.0   # Kabelwege
CLIPS = ([(u, LANE_TOP, 0) for u in (-72, -27, 0, 36, 72)] + [(u, LANE_BOTTOM, 0) for u in (-72, -42, -14, 14, 42, 72)]
         + [(LANE_LEFT, 0, 1), (LANE_RIGHT, 24, 1)])   # u, v, laengs v
RELIEF = (-72.5, 8.0, 6.0, 2.0)        # Zugentlastung fuer 5 V und Masse: Sattel, u Mitte, Laenge, Breite, Hoehe
TIE = (3.4, 1.6, 0.6)                  # Tunnel darunter fuer einen Kabelbinder 2,5 mm: breit, hoch, in den Boden versenkt
VENT = (-32.0, -23.0)                  # Luftschlitze unten, darunter liegt der Kabelweg
GLOW_U, GLOW_W = 93.5, -3.5            # Segmente: ab u bis um die Kante, Tiefe
INLAY = 0.6                            # Tiefe der Farbeinlagen

# ------------------------------------------------------------------ Ruecken
PACK_T = 2.2
PACK = BACK - BATTERY[2] - BATTERY_AIR[2] - PACK_T
BAT_MID = 16.0
CAV_U, CAV_V = 63.0, (BATTERY[1] + BATTERY_AIR[1]) / 2
POSTS = [(-51.0, 42.5), (51.0, 42.5), (-57.5, -10.5), (57.5, -10.5)]
FEET_D, FEET_T = 10.4, 1.0
HALF = [(0, 50), (62, 50), (67, 45), (67, -14), (61, -20), (0, -20)]

# ------------------------------------------------------------------ Buegel
OPEN = 62.0                            # Anschlag beim Ausklappen
PIVOT_V, PIVOT_W = 40.0, BACK - 5.0
STAND_TOP = BACK - 0.4
STAND = [(67.6, 46), (75, 46), (79, 42), (79, -14), (88, -30), (88, -44), (80, -52), (0, -52)]
STAND_IN = [(0, -39), (64, -39), (72, -31), (67.6, -22)]
MAGNET = (6.2, 2.1)
MAGNETS = [(-30.0, -45.5), (30.0, -45.5)]
STAND_FEET = [(-70.0, -45.0), (70.0, -45.0)]
FEET = [(-52.0, 40.0), (52.0, 40.0)]

FONT = "/System/Library/Fonts/Supplemental/DIN Condensed Bold.ttf"

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "gehaeuse")


def box(u0, u1, v0, v1, w0, w1):
    return Part.makeBox(u1 - u0, v1 - v0, w1 - w0, V(u0, v0, w0))


def cyl(d, u, v, w0, w1):
    return Part.makeCylinder(d / 2, w1 - w0, V(u, v, w0))


def cone(d0, d1, u, v, w0, w1):
    return Part.makeCone(d0 / 2, d1 / 2, w1 - w0, V(u, v, w0))


def wire(pts, w):
    p = [V(u, v, w) for u, v in pts]
    return Part.makePolygon(p + [p[0]])


def octagon(d):
    """Umriss des Gehaeuses, um d nach innen versetzt"""
    a, b, c = OU - d, OV - d, CORNER - d * 0.586
    return [(a, b - c), (a - c, b), (c - a, b), (-a, b - c), (-a, c - b), (c - a, -b), (a - c, -b), (a, c - b)]


def slab(d, w0, w1):
    return Part.Face(wire(octagon(d), w0)).extrude(V(0, 0, w1 - w0))


def loft(p0, w0, p1, w1):
    return Part.makeLoft([wire(p0, w0), wire(p1, w1)], True, True)


def rect(u0, u1, v0, v1):
    return [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]


def fuse(first, *more):
    return first.fuse(list(more)).removeSplitter()


def prism(pts, w0, w1):
    return Part.Face(wire(pts, w0)).extrude(V(0, 0, w1 - w0))


def mirror(half):
    """Halben Umriss (u >= 0) an der Mitte spiegeln"""
    return half + [(-u, v) for u, v in reversed(half) if u]


def flip(pts, su, sv):
    return [(su * u, sv * v) for u, v in pts]


def text(t, height, w0, w1):
    solids = []
    tall = max(x.BoundBox.YMax for g in Part.makeWireString(t, FONT, 10) for x in g)
    for glyph in Part.makeWireString(t, FONT, 10 * height / tall, 0.5):
        if glyph:
            solids += Part.makeFace(glyph, "Part::FaceMakerBullseye").extrude(V(0, 0, w1 - w0)).Solids
    c = Part.makeCompound(solids)
    b = c.BoundBox
    c.translate(V(-(b.XMin + b.XMax) / 2, -(b.YMin + b.YMax) / 2, w0))
    return c


def clip(u, v, along):
    """Kabelhalter: zwei Waende mit Nasen unter 45 Grad, die Litzen werden von oben eingedrueckt"""
    gap, wall, length, h, lip, bevel = CLIP
    a, b, z = gap / 2, CLIP_OPEN / 2, BACK_IN - 0.1
    tip = BACK_IN + h + a - b
    half = [(a + wall, z), (a + wall, tip + lip + bevel), (b + bevel, tip + lip + bevel), (b, tip + lip), (b, tip), (a, BACK_IN + h), (a, z)]
    out = []
    for m in (-1, 1):
        s = Part.Face(Part.makePolygon([V(-length / 2, m * p, w) for p, w in half + half[:1]])).extrude(V(length, 0, 0))
        if along:
            s.rotate(V(0, 0, 0), V(0, 0, 1), 90)
        s.translate(V(u, v, 0))
        out.append(s)
    return out


def seats():
    """Auflagen fuer die LED-Streifen, dazu Nummer, Pfeil der Datenrichtung und Kerbe fuer die Mitte als Vertiefung"""
    add, cut = [], []
    u0, u1, v0, v1 = SEAT
    top, mid, c = STRIP_W - 0.6, sum(LED_V) / 2, (u0 + u1) / 2
    for i, (su, sv, d) in enumerate(CHAIN):
        add += [prism(flip(rect(u0, u1, v0, v1), su, sv), BACK_IN - 0.1, top), prism(flip(rect(u1 - 0.1, IU + 0.1, v0, v1), su, sv), BACK_IN - 0.1, SPLIT - RIM - PLAY)]
        number = text(str(i + 1), 7.0, top - 0.4, top + 1)
        number.translate(V(su * c, sv * mid - d * 6, 0))
        cut += number.Solids
        cut.append(prism([(su * c + x, sv * mid + d * y) for x, y in ((-1, -1), (1, -1), (1, 5), (3.5, 5), (0, 9.5), (-3.5, 5), (-1, 5))], top - 0.4, top + 1))
        cut.append(prism(flip([(u0 - 0.1, mid - 0.8), (u0 + 1.2, mid), (u0 - 0.1, mid + 0.8)], su, sv), top - 1.2, top + 1))
    return add, cut


def relief():
    """Zugentlastung: Sattel, darunter ein Tunnel fuer den Kabelbinder mit Auslauf auf beiden Seiten"""
    u, length, width, h = RELIEF
    a, t, deep = TIE
    v, y, z = LANE_POWER, width / 2, BACK_IN - deep
    add = [box(u - length / 2, u + length / 2, v - y, v + y, BACK_IN - 0.1, BACK_IN + h)]
    ramp = [(-y - 5, BACK_IN + 0.01), (-y - 2, z), (y + 2, z), (y + 5, BACK_IN + 0.01), (y + 5, BACK_IN + t - deep), (-y - 5, BACK_IN + t - deep)]
    cut = Part.Face(Part.makePolygon([V(u - a / 2, v + p, w) for p, w in ramp + ramp[:1]])).extrude(V(a, 0, 0))
    return add, [cut]


def make_tie():
    """Platzhalter: Kabelbinder um Sattel und Litzen, der Kopf sitzt daneben"""
    u, length, width, h = RELIEF
    v, y, top = LANE_POWER, width / 2, BACK_IN + h + 1.4
    return Part.makeCompound([box(u - 1.25, u + 1.25, v - y - 1.2, v + y + 1.2, top, top + 1.2), box(u - 2.4, u + 2.4, v - y - 5.2, v - y - 0.2, BACK_IN + 0.05, BACK_IN + 4.6)])


def make_led_wires():
    """Platzhalter: je drei Litzen in den Kabelwegen, in Klammern die Streifen, die sie verbinden"""
    z0, z1, e = BACK_IN + 0.05, BACK_IN + 1.5, LED_V[0] - 7.5
    end = sum(LED_V) / 2 + LED_N * LED_STEP / 2 + 0.3
    lane = lambda u0, u1, v0, v1: box(min(u0, u1), max(u0, u1), min(v0, v1), max(v0, v1), z0, z1)  # noqa: E731
    k = 2.0
    out = [lane(-93.5, 93.5, LANE_TOP - k, LANE_TOP + k).cut(Part.makeCompound([lane(su * 91, su * 95, 0, 60) for su in (-1, 1)])),      # 1 - 2
           lane(LANE_LEFT - k, LANE_LEFT + k, -e - 2.4, e + 2.4), lane(LANE_LEFT, -90, e, e + 2.4), lane(LANE_LEFT, -90, -e - 2.4, -e),   # 2 - 3
           lane(-88, 88, LANE_BOTTOM - 0.9, LANE_BOTTOM + 2.4),                                                                          # 3 - 4
           lane(LANE_RIGHT - 1, LANE_RIGHT + 1, e, LANE_TOP), lane(LANE_RIGHT, 90, e, e + 1.5)]                                          # J7 - 1
    if CABLE:                          # 5 V und Masse durch die Oeffnung an 2, sonst von der Platine (Diode D3) an 3
        out += [lane(-60, RELIEF[0] + RELIEF[1] / 2 + 0.1, LANE_POWER - 1.4, LANE_POWER + 1.4), lane(RELIEF[0] - RELIEF[1] / 2 - 0.1, -90, LANE_POWER - 1.4, LANE_POWER + 1.4),
                box(RELIEF[0] - RELIEF[1] / 2, RELIEF[0] + RELIEF[1] / 2, LANE_POWER - 1.4, LANE_POWER + 1.4, BACK_IN + RELIEF[3] + 0.02, BACK_IN + RELIEF[3] + 1.4)] + make_tie().Solids
    else:
        out.append(lane(-72.8, LANE_LEFT + k, -20, -17.2))
        out.append(lane(LANE_LEFT - 0.8, LANE_LEFT + k, -20, -e - 2.4))
    out += [box(min(su * 92, su * 102), max(su * 92, su * 102), min(sv * end, sv * (end + 1.6)), max(sv * end, sv * (end + 1.6)), z0, STRIP_W) for su in (-1, 1) for sv in (-1, 1)]
    return Part.makeCompound(out)


def ports():
    """Koerper der Tunnel links und ihre Oeffnungen"""
    y, z = USB_HOLE[0] / 2, USB_HOLE[1] / 2
    body = [box(-IU - 0.1, -SLIT, USB_V - y - USB_WALL, USB_V + y + USB_WALL, BACK_IN, FACE_IN)]
    hole = [box(-OU - 1, -SLIT + 1, USB_V - y, USB_V + y, USB_W - z, USB_W + z)]
    hole.append(box(TF_U - 9, TF_U + 9, -OV - 1, -IV + 1, -12.2, SPLIT))
    return body, hole


def glow():
    """Prismen der Leuchtsegmente"""
    out = []
    for su in (-1, 1):
        for sv in (-1, 1):
            for v in LED_V:
                pts = [(GLOW_U, v - 4.2), (GLOW_U, v + 7.2), (OU + 1, v + 4.2), (OU + 1, v - 7.2)]
                out.append(prism(flip(pts, su, sv), GLOW_W, FACE + 1))
    return out


def frame(d):
    """Platte um das Bild, um d groesser. Aussen bleiben 2 mm schwarzer Rand plan auf dem Bett."""
    e = 0.41 * d
    half = [(0, 50.0 + d), (84 + e, 50.0 + d), (89 + d, 45 + e), (89 + d, 13.5 - e), (86 + d, 10.5 - e),
            (86 + d, e - 10.5), (89 + d, e - 13.5), (89 + d, -43.4 - e), (82 + e, -50.4 - d),
            (47.4 - e, -50.4 - d), (44 - e, -47 - d), (0, -47 - d)]
    return mirror(half)


def make_front():
    s = fuse(slab(0, SPLIT, FACE - EDGE), loft(octagon(0), FACE - EDGE, octagon(EDGE), FACE))
    hull = s
    s = s.cut(slab(WALL, SPLIT - 1, FACE_IN))
    s = fuse(s, slab(0, SPLIT - RIM, SPLIT).cut(slab(RIM_T, SPLIT - RIM - 1, SPLIT + 1)))
    a = ACTIVE
    r0 = rect(a[0] - VIEW, a[1] + VIEW, a[2] - VIEW, a[3] + VIEW)
    k = FACE - FACE_IN - 0.6
    r1 = rect(a[0] - VIEW - k, a[1] + VIEW + k, a[2] - VIEW - k, a[3] + VIEW + k)
    window = [box(r0[0][0], r0[2][0], r0[0][1], r0[2][1], FACE_IN - 1, FACE + 1), loft(r0, FACE - k, r1, FACE)]
    s = s.cut(window + [box(TAPE_AIR[0], TAPE_AIR[1], -IV - TAPE_AIR[2], -IV + 1, SPLIT - 1, FACE_IN)])
    body, hole = ports()
    add = [body[0].common(slab(WALL / 2, SPLIT, FACE))]
    add += [cyl(7.6, su * HOLES[0], sv * HOLES[1], PCB_FRONT, FACE_IN + 0.1) for su in (-1, 1) for sv in (-1, 1)]
    add += [cyl(7.2, u, v, SPLIT, FACE_IN + 0.1).common(hull) for u, v in CASE_SCREWS]
    mid = sum(LED_V) / 2
    for su in (-1, 1):                 # Kammern: jedes LED-Paar leuchtet nur in sein Segment
        for sv in (-1, 1):
            for v in (LED_V[0] - 7.9, mid, LED_V[1] + 7.9):
                add.append(prism(flip(rect(91.0, IU + 0.1, v - 0.5, v + 0.5), su, sv), STRIP_W, FACE_IN + 0.1))
            add.append(prism(flip(rect(91.0, 91.9, LED_V[0] - 8.4, LED_V[1] + 8.4), su, sv), STRIP_W, FACE_IN + 0.1))
    s = fuse(s, *add)
    s = s.cut([cyl(INSERT3, su * HOLES[0], sv * HOLES[1], PCB_FRONT - 1, PCB_FRONT + 5.5) for su in (-1, 1) for sv in (-1, 1)]
              + [cyl(INSERT3, u, v, SPLIT - 1, SPLIT + 6.5) for u, v in CASE_SCREWS] + hole)
    ribs = Part.makeCompound(add)
    light = Part.makeCompound([s.common(g).cut(ribs).removeSplitter() for g in glow()])
    plate = prism(frame(0), FACE - INLAY, FACE).cut(window).removeSplitter()
    accent = [text("KLIPPER", 3.2, FACE - INLAY, FACE)]
    accent[0].translate(V(0, -49.6, 0))
    for su in (-1, 1):
        for i in range(3):             # Pfeile neben den Leuchtsegmenten, Balken neben der Schrift
            u = 90.6 + i * 3.2
            accent.append(prism(flip([(u, 4), (u + 1.4, 4), (u + 3.4, 0), (u + 1.4, -4), (u, -4), (u + 2, 0)], su, 1), FACE - INLAY, FACE))
            u = 14 + i * 4.5
            accent.append(prism(flip([(u, -50.8), (u + 2.6, -50.8), (u + 4.6, -48.4), (u + 2, -48.4)], su, 1), FACE - INLAY, FACE))
    accent = Part.makeCompound([x for c in accent for x in c.Solids])
    s = s.cut([light, plate, accent]).removeSplitter()
    return {"front": s, "front_licht": light, "front_platten": plate, "front_akzent": accent}


def make_back():
    s = fuse(slab(0, BACK + EDGE_BACK, SPLIT), loft(octagon(EDGE_BACK), BACK, octagon(0), BACK + EDGE_BACK))
    s = s.cut(slab(WALL, BACK_IN, SPLIT + 1))
    s = s.cut(slab(-1, SPLIT - RIM - PLAY, SPLIT + 1).cut(slab(RIM_T + PLAY, SPLIT - RIM - 1, SPLIT + 2)))
    body, hole = ports()
    inside = slab(RIM_T + PLAY, BACK, SPLIT)
    add = [b.common(inside) for b in body] + [cyl(5.6, u, v, BACK_IN - 0.1, KEYS_W - 0.8) for u, v in KEYS] + [cyl(7.2, u, v, BACK_IN - 0.1, SPLIT).common(inside) for u, v in CASE_SCREWS]
    seat, marks = seats()
    saddle, tunnel = relief() if CABLE else ([], [])
    add += seat + saddle + [x for c in CLIPS for x in clip(*c)]
    add += [cyl(MAGNET[0] + 2.8, u, v, BACK_IN - 0.1, BACK + 0.8 + MAGNET[1]) for u, v in MAGNETS]
    s = fuse(s, *add)
    cut = list(hole) + marks + tunnel + [cyl(2.4, u, v, BACK - 1, 0) for u, v in KEYS]
    cut += [cone(4.0, 2.4, u, v, BACK - 0.01, BACK + 0.8) for u, v in KEYS]
    for u, v in CASE_SCREWS:
        cut += [cyl(3.4, u, v, BACK - 1, 0), cyl(6.4, u, v, BACK - 1, BACK + SINK), cone(6.4, 3.4, u, v, BACK + SINK, BACK + SINK + 1.6)]
    for u, v in POSTS:
        cut += [cyl(3.4, u, v, BACK - 1, BACK_IN + 1), cone(3.4, 6.4, u, v, BACK_IN - 1.7, BACK_IN + 0.01)]
    cut += [cyl(MAGNET[0], u, v, BACK + 0.8, BACK + 1.8 + MAGNET[1]) for u, v in MAGNETS]
    if CABLE:
        u, v, a, b = CABLE
        cut.append(box(u - a / 2, u + a / 2, v - b / 2, v + b / 2, BACK - 1, BACK_IN + 1))
        a, b = a / 2, b / 2                # Innenkante gebrochen, damit sie nicht in die Litzen schneidet
        cut.append(loft(rect(u - a, u + a, v - b, v + b), BACK_IN - 1.0, rect(u - a - 1, u + a + 1, v - b - 1, v + b + 1), BACK_IN + 0.01))
    for i in range(-7, 8):             # Luft: unten im Ruecken, oben in der Wand
        u = i * 7.0
        cut.append(prism([(u - 2.8, VENT[0]), (u - 0.2, VENT[0]), (u + 2.8, VENT[1]), (u + 0.2, VENT[1])], BACK - 1, BACK_IN + 1))
        cut.append(box(u - 1.2, u + 1.2, IV - 1, OV + 1, BACK_IN + 1.4, SPLIT - RIM - 0.9))
    for su in (-1, 1):                 # Griffrillen
        for i in range(-5, 6):
            v = i * 6.0
            cut.append(prism(flip([(89, v - 2), (89, v), (99.5, v + 5), (99.5, v + 3)], su, 1), BACK - 1, BACK + 0.7))
    return s.cut(cut).removeSplitter()


def make_pack():
    s = prism(mirror(HALF), PACK, BACK)
    s = s.makeChamfer(2.0, [e for e in s.Edges if all(abs(q.Point.z - PACK) < 1e-6 for q in e.Vertexes)])
    s = s.cut(box(-CAV_U, CAV_U, BAT_MID - CAV_V, BAT_MID + CAV_V, PACK + PACK_T, BACK + 1))
    add = [cyl(8.0, u, v, PACK + 1, BACK) for u, v in POSTS]
    e = (BATTERY[0] + BATTERY_AIR[0]) / 2
    for su in (-1, 1):                 # Anschlaege, dazwischen Weg fuer die Kabel; Lager des Buegels
        for v in (BAT_MID - 16, BAT_MID + 12):
            add.append(box(min(su * e, su * (e + 1.6)), max(su * e, su * (e + 1.6)), v - 5, v + 5, PACK + 1, BACK - 1.5))
        add.append(prism(flip(rect(55.5, 66.5, PIVOT_V - 5.5, PIVOT_V + 5), su, 1), PACK + 2.1, BACK))
    s = fuse(s, *add)
    s = s.cut([cyl(INSERT3, u, v, BACK - 6.0, BACK + 1) for u, v in POSTS]
              + [cyl(FEET_D, u, v, PACK - 1, PACK + FEET_T) for u, v in FEET]
              + [Part.makeCylinder(INSERT3 / 2, 10, V(su * 68, PIVOT_V, PIVOT_W), V(-su, 0, 0)) for su in (-1, 1)])
    plates, accent = [], []
    for i in range(-7, 8):             # Waben, nach unten links auslaufend
        for j in range(-4, 5):
            u, v = i * 7.8, 15 + j * 9.0 + (4.5 if i % 2 else 0)
            r = 4.6 * min(1.0, (u + 0.9 * v + 62) / 88)
            if r < 1.2 or abs(u) > 58 or not -13 < v < 43 or any((u - a) ** 2 + (v - b) ** 2 < 130 for a, b in FEET):
                continue
            hexa = [(u + r * math.cos(math.radians(60 * k)), v + r * math.sin(math.radians(60 * k))) for k in range(6)]
            (accent if (i, j) in ((3, 0), (4, -1), (2, -2)) else plates).append(prism(hexa, PACK, PACK + INLAY))
    plates, accent = Part.makeCompound(plates), Part.makeCompound(accent)
    return {"ruecken": s.cut([plates, accent]).removeSplitter(), "ruecken_platten": plates, "ruecken_akzent": accent}


def turn(s, angle):
    """Buegel um das Lager drehen, 0 = eingeklappt"""
    s = s.copy()
    s.rotate(V(0, PIVOT_V, PIVOT_W), V(1, 0, 0), angle)
    return s


def table():
    """Tischplatte bei ausgeklapptem Buegel: Punkt an der Gehaeusekante, Neigung"""
    v0, w0 = -OV, BACK + EDGE_BACK
    b, n = math.radians(OPEN), PIVOT_V + 51
    v1, w1 = PIVOT_V - n * math.cos(b), PIVOT_W - n * math.sin(b)
    return v0, w0, math.degrees(math.atan2(v1 - v0, w0 - w1))


def make_stand():
    s = prism(mirror(STAND), PACK, STAND_TOP).cut(
        prism([(-u, v) for u, v in STAND_IN] + [(-67.6, 60), (67.6, 60)] + STAND_IN[:0:-1], PACK - 1, STAND_TOP + 1))
    s = s.makeChamfer(1.6, [e for e in s.Edges if all(abs(q.Point.z - PACK) < 1e-6 for q in e.Vertexes)])
    for t in range(0, int(OPEN) + 1, 2):   # Anschlag: nichts darf in die Rueckwand drehen
        s = s.cut(turn(box(-120, 120, -80, 80, BACK - 0.05, BACK + 60), -t))
    v0, w0, tilt = table()
    desk = box(-150, 150, v0 - 60, v0, w0 - 200, w0 + 60)
    desk.rotate(V(0, v0, w0), V(1, 0, 0), -tilt)
    s = s.cut(turn(desk, -OPEN))
    cut = [cyl(FEET_D, u, v, PACK - 1, PACK + FEET_T) for u, v in STAND_FEET]
    cut += [cyl(MAGNET[0], u, v, STAND_TOP - MAGNET[1], STAND_TOP + 1) for u, v in MAGNETS]
    for su in (-1, 1):
        cut.append(Part.makeCylinder(1.7, 30, V(su * 60, PIVOT_V, PIVOT_W), V(su, 0, 0)))
        cut.append(Part.makeCylinder(3.3, 30, V(su * 75.5, PIVOT_V, PIVOT_W), V(su, 0, 0)))
    s = s.cut(cut).removeSplitter()
    accent = [prism(flip([(82.0, -30), (84.0, -30), (84.0, -42.5), (78.5, -48), (76.5, -47), (82.0, -41.5)], su, 1), PACK, PACK + INLAY) for su in (-1, 1)]
    accent = Part.makeCompound(accent)
    return {"buegel": s.cut(accent).removeSplitter(), "buegel_akzent": accent}


def make_display():
    a = ACTIVE
    glass = box(-GLASS[0] / 2, GLASS[0] / 2, -GLASS[1] / 2, GLASS[1] / 2, PCB_FRONT, -0.05)
    image = box(a[0], a[1], a[2], a[3], -0.05, 0)
    pcb = box(-PCB[0] / 2, PCB[0] / 2, -PCB[1] / 2, PCB[1] / 2, PCB_BACK, PCB_FRONT)
    pcb = pcb.makeFillet(3.0, [e for e in pcb.Edges if abs(e.tangentAt(e.FirstParameter).z) > 0.9])
    pcb = pcb.cut([cyl(3.2, su * HOLES[0], sv * HOLES[1], -9, 0) for su in (-1, 1) for sv in (-1, 1)])
    x, y = PCB[0] / 2, PCB[1] / 2
    parts = [box(-x, -x + 7.3, USB_V - 4.5, USB_V + 4.5, USB_W - 1.7, PCB_BACK),
             box(-x, -x + 7.6, BAT_V - 4, BAT_V + 4, PARTS_BACK, PCB_BACK),
             box(-67.4, -50.8, -y, -y + 15.4, PCB_BACK - 1.8, PCB_BACK),
             box(-63.7, -52.5, -y - 2.4, -y, PCB_BACK - 2.2, PCB_BACK - 0.7),
             box(SPK_U - 4, SPK_U + 4, -y, -y + 7.6, PARTS_BACK, PCB_BACK),
             box(x - 25.5, x, -9, 9, PCB_BACK - 3.2, PCB_BACK),
             box(-40, 45, -30, 25, PCB_BACK - 4.5, PCB_BACK)]
    parts += [box(u0, u1, HEADERS_V, y, PCB_BACK - HEADERS_H, PCB_BACK) for u0, u1 in HEADERS]
    parts += [box(u0, u1, HEADERS_V - 1.5, HEADERS_V, PCB_BACK - 2.5, PCB_BACK) for u0, u1 in HEADERS]
    parts += [box(u0, u1, -y - d, -y, PCB_FRONT, -0.5) for u0, u1, d in (TAPE, RIBBON)]
    for su in (-1, 1):                 # LED-Streifen
        for sv in (-1, 1):
            mid, u = sum(LED_V) / 2, sum(STRIP) / 2
            parts.append(prism(flip(rect(STRIP[0], STRIP[1], mid - LED_N * LED_STEP / 2, mid + LED_N * LED_STEP / 2), su, sv), STRIP_W - 0.4, STRIP_W - 0.02))
            parts += [prism(flip(rect(u - 2.5, u + 2.5, v - 2.5, v + 2.5), su, sv), STRIP_W, STRIP_W + 1.6)
                      for v in [mid + (i - (LED_N - 1) / 2) * LED_STEP for i in range(LED_N)]]
    parts += [box(u - 1.5, u + 1.5, v - 2.6, v + 2.6, KEYS_W, PCB_BACK) for u, v in KEYS]
    return {"glas": glass, "bild": image, "platine": pcb, "bauteile": Part.makeCompound(parts)}


def make_battery():
    b = BATTERY
    return box(-b[0] / 2, b[0] / 2, BAT_MID - b[1] / 2, BAT_MID + b[1] / 2, PACK + PACK_T + 0.1, PACK + PACK_T + 0.1 + b[2])


def printable(name, s):
    s = s.copy()
    if name.startswith("front"):
        s.rotate(V(0, 0, 0), V(1, 0, 0), 180)
        s.translate(V(0, 0, FACE))
    else:
        s.translate(V(0, 0, -(BACK if name == "rueckwand" else PACK)))
    return s


def steep(s):
    """Flaeche (mm2) steiler Ueberhaenge je Hoehe, ohne Auflage"""
    pts, tris = s.tessellate(0.05)
    bad = {}
    for t in tris:
        a, b, c = (pts[i] for i in t)
        k = (b - a).cross(c - a)
        if max(a.z, b.z, c.z) > 0.02 and k.Length > 1e-9 and k.z / k.Length < -0.72:
            z = round((a.z + b.z + c.z) / 3, 1)
            bad[z] = bad.get(z, 0) + k.Length / 2
    return {z: round(a, 1) for z, a in sorted(bad.items()) if a > 3}


def checks(p):
    hard = dict(make_display(), akku=make_battery(), litzen=make_led_wires())
    case = ("front", "front_licht", "rueckwand", "ruecken", "buegel")
    print("Aussenmass %.1f x %.1f, Dicke %.1f, am Ruecken %.1f mm" % (2 * OU, 2 * OV, FACE - BACK, FACE - PACK))
    for n in case:
        for m, s in hard.items():
            v = p[n].common(s).Volume
            if v > 0.01:
                print("  KOLLISION %s / %s: %.1f mm3" % (n, m, v))
    for a, b in (("front", "rueckwand"), ("rueckwand", "ruecken"), ("rueckwand", "buegel"), ("ruecken", "buegel"), ("front", "front_licht"),
                 ("front", "front_platten"), ("front", "front_akzent"), ("front_platten", "front_akzent"), ("front_licht", "front_platten"), ("front_licht", "rueckwand")):
        print("  Ueberschneidung %s / %s: %.2f mm3" % (a, b, p[a].common(p[b]).Volume))
    for a, m in (("front", "glas"), ("front", "platine"), ("front", "bauteile"), ("rueckwand", "platine"), ("rueckwand", "bauteile"), ("ruecken", "akku"), ("rueckwand", "akku")):
        print("  Abstand %s / %s: %.2f mm" % (a, m, p[a].distToShape(hard[m])[0]))
    for t in range(0, int(OPEN) + 1, 10):
        q = turn(p["buegel"], min(t, OPEN))
        v = sum(q.common(p[n]).Volume for n in ("front", "rueckwand", "ruecken"))
        if v > 0.01:
            print("  Buegel stoesst bei %d Grad an: %.2f mm3" % (t, v))
    print("  Buegel %.0f Grad offen: Abstand zum Gehaeuse %.2f mm, weiter offen (+3) Ueberschneidung %.1f mm3, Tablet %.0f Grad nach hinten geneigt"
          % (OPEN, turn(p["buegel"], OPEN).distToShape(p["rueckwand"])[0], turn(p["buegel"], OPEN + 3).common(p["rueckwand"]).Volume, table()[2]))
    for n, s in p.items():
        q = printable(n, s)
        b = q.BoundBox
        print("%s: gueltig %s, Koerper %d, %.1f x %.1f x %.1f mm, z ab %.2f, %.1f cm3, Ueberhang %s"
              % (n, s.isValid(), len(s.Solids), b.XLength, b.YLength, b.ZLength, b.ZMin, s.Volume / 1000, steep(q)))


def export_stl(s, path):
    import MeshPart
    MeshPart.meshFromShape(Shape=s, LinearDeflection=0.03, AngularDeflection=0.3).write(path)


def build():
    p = dict(make_front(), rueckwand=make_back(), **make_pack(), **make_stand())
    os.makedirs(OUT, exist_ok=True)
    for n, s in p.items():
        q = printable(n, s)
        export_stl(q, os.path.join(OUT, n + ".stl"))
        q.exportStep(os.path.join(OUT, n + ".step"))
    preview = os.environ.get("TABLET_VORSCHAU")   # Ordner fuer die Teile in Einbaulage (Bilder)
    if preview:
        for n, s in dict(p, akku=make_battery(), litzen=make_led_wires(), **make_display()).items():
            export_stl(s, os.path.join(preview, n + ".stl"))
    checks(p)


if os.environ.get("TABLET_VARIANTE") is None:   # gehaeuse_powerbank.py nutzt nur die Bausteine
    build()
