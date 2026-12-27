# Gehaeuse (Entwurf) fuer ein Klipper-Tablet mit Elecrow CrowPanel 7.0" Basic
# (DIS08070H V3.0, 800x480) und LiPo-Akku 656090 (90 x 60 x 6,5 mm).
#
# Aufbau:
#   - Front: Rahmen vor dem Glas. Die Platine wird mit 4x M2,5x6 von hinten auf
#     Dome geschraubt (Gewindeeinsaetze M2,5).
#   - Rueckwand: flache Schale, 4x M3x12 Senkkopf in Gewindeeinsaetze der Front.
#   - Ruecken: Akkufach mit zwei Beinen, 6x M3x6 Senkkopf von innen durch die
#     Rueckwand. Die Rueckwand trennt den Akku von der Elektronik.
#
# Die Masse des Displays stammen aus der Zeichnung im Elecrow-Datenblatt
# "ESP32-7.0-Specification" (abgelesen, etwa +-0,5 mm) und sind NICHT am Geraet
# nachgemessen. Vor dem Druck alle Werte im Block "Display" pruefen.
#
# Drucken: Front mit der Sichtseite aufs Bett (Linien als zweite Farbe),
# Rueckwand und Ruecken auf der Aussenseite. Alles ohne Stuetzen.
#
# Ausfuehren:
#   /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd klipper_tablet/gehaeuse.py
#
# Koordinaten (mm): Blick von vorn, Mitte der Platine; u nach rechts, v nach oben,
# w nach vorn, w = 0 auf dem Glas.

import os

import FreeCAD as App
import Part
from FreeCAD import Vector as V

# ------------------------------------------------------------------ Display
PCB = (181.0, 104.0)
PCB_FRONT, PCB_BACK = -5.3, -6.9
PARTS_BACK = -12.6                     # hoechstes Bauteil (Stecker am Rand)
GLASS = (165.3, 100.4)
ACTIVE = (-78.4, 75.4, -40.5, 45.1)    # sichtbares Bild: u0 u1 v0 v1
HOLES = (87.0, 48.5)
USB_V, USB_W = -0.5, -8.7
KEYS_V, KEYS_W = (32.6, 18.4), -8.2    # BOOT, RESET
BAT_V, TF_U, SPK_U = -29.0, -58.4, 45.1
HEADERS_U = (52.3, 20.0, -11.7, -55.7)

# ------------------------------------------------------------------ Akku
BATTERY = (90.0, 60.0, 6.5)
BATTERY_AIR = (2.5, 2.5, 1.0)          # der Akku darf etwas dicker werden

# ------------------------------------------------------------------ Gehaeuse
WALL = 2.4
MARGIN_U, MARGIN_V = 7.6, 1.0          # seitlich Platz fuer Akkustecker und Antenne
IU, IV = PCB[0] / 2 + MARGIN_U, PCB[1] / 2 + MARGIN_V
OU, OV = IU + WALL, IV + WALL
CORNER = 8.0
FACE_IN, FACE = 0.3, 2.1
EDGE = 1.5
SPLIT = PCB_BACK
RIM, RIM_T, PLAY = 1.5, 1.1, 0.2       # Falz zwischen Front und Rueckwand
BACK_IN, BACK = -13.4, -15.6
VIEW = 1.5                             # Rand um das sichtbare Bild
INSERT3, INSERT25 = 4.0, 3.5
CASE_SCREWS = [(su * (IU - 3.5), sv * 46.0) for su in (-1, 1) for sv in (-1, 1)]
SINK = 1.5
USB_HOLE, USB_WALL = (13.0, 8.0), 1.6  # Tunnel fuer den ganzen Stecker
SLIT = PCB[0] / 2 + 0.7
CABLE = (-57.0, 16.0, 10.0, 8.0)       # Durchgang fuer den Akkustecker

# ------------------------------------------------------------------ Ruecken
PACK_T = 2.2
PACK = BACK - BATTERY[2] - BATTERY_AIR[2] - PACK_T
BAT_MID = 16.0
CAV_U, CAV_V = 63.0, (BATTERY[1] + BATTERY_AIR[1]) / 2
POSTS = [(su * 57.5, BAT_MID + sv * 26.5) for su in (-1, 1) for sv in (-1, 1)]
LEGS = [(-79.0, -43.0), (79.0, -43.0)]
FEET = LEGS + [(-57.5, 42.5), (57.5, 42.5)]
FEET_D, FEET_T = 10.4, 1.0
HALF = [(0, 52), (62, 52), (67, 47), (67, -11), (87, -36), (87, -46), (82, -51), (72, -51), (47, -20), (0, -20)]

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


def ports():
    """Koerper der Tunnel links und ihre Oeffnungen"""
    y, z = USB_HOLE[0] / 2, USB_HOLE[1] / 2
    body = [box(-IU - 0.1, -SLIT, USB_V - y - USB_WALL, USB_V + y + USB_WALL, BACK_IN, FACE_IN)]
    hole = [box(-OU - 1, -SLIT + 1, USB_V - y, USB_V + y, USB_W - z, USB_W + z)]
    for v in KEYS_V:
        body.append(box(-IU - 0.1, -SLIT, v - 3, v + 3, BACK_IN, FACE_IN))
        hole.append(Part.makeCylinder(1.2, OU - SLIT + 3, V(-OU - 1, v, KEYS_W), V(1, 0, 0)))
    hole.append(box(TF_U - 9, TF_U + 9, -OV - 1, -IV + 1, -12.2, SPLIT))
    return body, hole


def make_front():
    s = fuse(slab(0, SPLIT, FACE - EDGE), loft(octagon(0), FACE - EDGE, octagon(EDGE), FACE), slab(0, SPLIT - RIM, SPLIT))
    s = s.cut(slab(WALL, SPLIT - RIM - 1, FACE_IN)).cut(slab(RIM_T, SPLIT - RIM - 1, SPLIT))
    a = ACTIVE
    r0 = rect(a[0] - VIEW, a[1] + VIEW, a[2] - VIEW, a[3] + VIEW)
    k = FACE - FACE_IN - 0.6
    r1 = rect(a[0] - VIEW - k, a[1] + VIEW + k, a[2] - VIEW - k, a[3] + VIEW + k)
    s = s.cut([box(r0[0][0], r0[2][0], r0[0][1], r0[2][1], FACE_IN - 1, FACE + 1), loft(r0, FACE - k, r1, FACE)])
    body, hole = ports()
    add = [b.common(slab(WALL / 2, SPLIT, FACE)) for b in body]
    add += [cyl(7.0, su * HOLES[0], sv * HOLES[1], PCB_FRONT, FACE_IN + 0.1) for su in (-1, 1) for sv in (-1, 1)]
    add += [cyl(7.2, u, v, SPLIT, FACE_IN + 0.1).common(slab(0.5, SPLIT, FACE)) for u, v in CASE_SCREWS]
    s = fuse(s, *add)
    s = s.cut([cyl(INSERT25, su * HOLES[0], sv * HOLES[1], PCB_FRONT - 1, PCB_FRONT + 5.5) for su in (-1, 1) for sv in (-1, 1)]
              + [cyl(INSERT3, u, v, SPLIT - 1, SPLIT + 6.5) for u, v in CASE_SCREWS] + hole)
    ring = slab(3.4, FACE - 0.6, FACE).cut(slab(4.7, FACE - 1, FACE + 1))
    ring = ring.cut([box(-62, 62, -OV, OV, 0, 9), box(-OU, OU, -22, 22, 0, 9)])
    marks = [box(-OU + 9, -OU + 10.3, -9 + i * 6, -5 + i * 6, FACE - 0.6, FACE) for i in range(3)]
    light = Part.makeCompound(ring.Solids + marks)
    return s.cut(light).removeSplitter(), light


def make_back():
    s = fuse(slab(0, BACK + EDGE, SPLIT), loft(octagon(EDGE), BACK, octagon(0), BACK + EDGE))
    s = s.cut(slab(WALL, BACK_IN, SPLIT + 1))
    s = s.cut(slab(-1, SPLIT - RIM - PLAY, SPLIT + 1).cut(slab(RIM_T + PLAY, SPLIT - RIM - 1, SPLIT + 2)))
    body, hole = ports()
    inside = slab(RIM_T + PLAY, BACK, SPLIT)
    s = fuse(s, *([b.common(inside) for b in body] + [cyl(7.2, u, v, BACK_IN - 0.1, SPLIT).common(inside) for u, v in CASE_SCREWS]))
    cut = list(hole)
    for u, v in CASE_SCREWS:
        cut += [cyl(3.4, u, v, BACK - 1, 0), cyl(6.4, u, v, BACK - 1, BACK + SINK), cone(6.4, 3.4, u, v, BACK + SINK, BACK + SINK + 1.6)]
    for u, v in POSTS + LEGS:
        cut += [cyl(3.4, u, v, BACK - 1, BACK_IN + 1), cone(3.4, 6.4, u, v, BACK_IN - 1.7, BACK_IN + 0.01)]
    u, v, a, b = CABLE
    cut.append(box(u - a / 2, u + a / 2, v - b / 2, v + b / 2, BACK - 1, BACK_IN + 1))
    for i in range(-6, 7):             # Luft: unten im Ruecken, oben in der Wand
        u = i * 7.0
        cut.append(Part.Face(wire([(u - 5, -44), (u - 2.6, -44), (u + 5, -27), (u + 2.6, -27)], BACK - 1)).extrude(V(0, 0, 5)))
        cut.append(box(u - 1.2, u + 1.2, IV - 1, OV + 1, BACK_IN + 1.4, SPLIT - RIM - 0.9))
    return s.cut(cut).removeSplitter()


def make_pack():
    pts = HALF + [(-u, v) for u, v in reversed(HALF) if u]
    s = Part.Face(wire(pts, PACK)).extrude(V(0, 0, BACK - PACK))
    s = s.makeChamfer(2.0, [e for e in s.Edges if all(abs(q.Point.z - PACK) < 1e-6 for q in e.Vertexes)])
    s = s.cut(box(-CAV_U, CAV_U, BAT_MID - CAV_V, BAT_MID + CAV_V, PACK + PACK_T, BACK + 1))
    add = [cyl(8.0, u, v, PACK + 1, BACK) for u, v in POSTS]
    e = (BATTERY[0] + BATTERY_AIR[0]) / 2
    for su in (-1, 1):                 # Anschlaege, dazwischen Weg fuer die Kabel
        for v in (BAT_MID - 16, BAT_MID + 16):
            add.append(box(min(su * e, su * (e + 1.6)), max(su * e, su * (e + 1.6)), v - 5, v + 5, PACK + 1, BACK - 1.5))
    s = fuse(s, *add)
    return s.cut([cyl(INSERT3, u, v, BACK - 6.0, BACK + 1) for u, v in POSTS + LEGS]
                 + [cyl(FEET_D, u, v, PACK - 1, PACK + FEET_T) for u, v in FEET]).removeSplitter()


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
             box(TF_U - 7, TF_U + 7, -y, -y + 15, PCB_BACK - 2, PCB_BACK),
             box(SPK_U - 4, SPK_U + 4, -y, -y + 7.6, PARTS_BACK, PCB_BACK),
             box(x - 25.5, x, -9, 9, PCB_BACK - 3.2, PCB_BACK),
             box(-40, 45, -30, 25, PCB_BACK - 4.5, PCB_BACK)]
    parts += [box(u - 6, u + 6, y - 8, y, PARTS_BACK, PCB_BACK) for u in HEADERS_U]
    parts += [box(-x, -x + 3, v - 2, v + 2, KEYS_W - 1, PCB_BACK) for v in KEYS_V]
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
    hard = dict(make_display(), akku=make_battery())
    case = ("front", "rueckwand", "ruecken")
    print("Aussenmass %.1f x %.1f, Dicke %.1f, am Ruecken %.1f mm" % (2 * OU, 2 * OV, FACE - BACK, FACE - PACK))
    for n in case:
        for m, s in hard.items():
            v = p[n].common(s).Volume
            if v > 0.01:
                print("  KOLLISION %s / %s: %.1f mm3" % (n, m, v))
    for a, b in (("front", "rueckwand"), ("rueckwand", "ruecken"), ("front", "front_linien")):
        print("  Ueberschneidung %s / %s: %.2f mm3" % (a, b, p[a].common(p[b]).Volume))
    for a, m in (("front", "glas"), ("front", "platine"), ("rueckwand", "platine"), ("rueckwand", "bauteile"), ("ruecken", "akku"), ("rueckwand", "akku")):
        print("  Abstand %s / %s: %.2f mm" % (a, m, p[a].distToShape(hard[m])[0]))
    for n, s in p.items():
        q = printable(n, s)
        b = q.BoundBox
        print("%s: gueltig %s, Koerper %d, %.1f x %.1f x %.1f mm, z ab %.2f, %.1f cm3, Ueberhang %s"
              % (n, s.isValid(), len(s.Solids), b.XLength, b.YLength, b.ZLength, b.ZMin, s.Volume / 1000, steep(q)))


def build():
    front, light = make_front()
    p = {"front": front, "front_linien": light, "rueckwand": make_back(), "ruecken": make_pack()}
    os.makedirs(OUT, exist_ok=True)
    for n, s in p.items():
        q = printable(n, s)
        q.exportStl(os.path.join(OUT, n + ".stl"))
        q.exportStep(os.path.join(OUT, n + ".step"))
    preview = os.environ.get("TABLET_VORSCHAU")   # Ordner fuer die Teile in Einbaulage (Bilder)
    if preview:
        for n, s in dict(p, akku=make_battery(), **make_display()).items():
            s.exportStl(os.path.join(preview, n + ".stl"))
    checks(p)


build()
