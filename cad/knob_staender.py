# Tischstaender (schraeges Pult) fuer das Elecrow CrowPanel 2.1" (rundes
# ESP32-S3-Display mit Drehring, Firmware arduino/KlipperKnob).
#
# Aufbau:
#   - Halter: Kreuz, das mit 3x M3x12 an die Gewindebolzen auf der Rueckseite des
#     Displays geschraubt wird. Die Arme liegen 4 mm hinter den Bolzen, damit der
#     eingesteckte USB-Stecker und seine Draehte darunter Platz haben. Das Lochbild ist alle 90 Grad gleich, das Display
#     laesst sich also passend gedreht einbauen.
#   - Front: Platte mit runder Oeffnung und vier Domen (M3-Gewindeeinsaetze) fuer
#     den Halter (4x M3x8). Der Drehring verdeckt Oeffnung und Schrauben und laeuft
#     mit Abstand davor.
#   - Pult: Schale mit geschlossener Rueckwand. Die Front hakt oben ein und wird
#     von unten durch den Boden verschraubt (2x M3x8 Senkkopf in Gewindeeinsaetze).
#     Vier Mulden fuer Gummifuesse 10 mm. Auf dem Boden ist Platz fuer Gewichte.
#   - USB-Halter: kleiner Block fuer eine Micro-USB-Platine (5 Loetpunkte VBUS, D-,
#     D+, ID, GND), mit 2x M3x8 Senkkopf von hinten durch die Rueckwand verschraubt.
#     Passt die Platine nicht, wird nur dieser Block neu gedruckt.
#
# USB_* sind aus einem Foto mit angelegtem Lineal gemessen (Laengsmasse etwa
# +-0,3 mm, darum Langloecher fuer die Schrauben). Die Dicke 1,6 mm ist angenommen.
#
# Drucken: Front mit der Sichtseite aufs Bett, Pult auf der Rueckwand, Halter und
# USB-Halter flach. Alles ohne Stuetzen.
#
# USB-Kabel: Stecker "USB-5V-IN" am Display -> Micro-USB-Platine:
#   GND -> GND, D+ -> D+, D- -> D-, VCC -> VBUS; der fuenfte Loetpunkt (ID,
#   Aufdruck "IO") bleibt frei. Reihenfolge laut Aufdruck auf der Displayplatine V1.0.
#   ACHTUNG, nicht nach Farben gehen: Beim Zubehoerkabel mit 4 Einzelbuchsen liegen
#   Schwarz, Rot, Weiss, Gelb nebeneinander. Hier ist damit Rot = D+ und Gelb = 5 V.
#   Vor dem Einstecken mit dem Multimeter pruefen.
#
# Die Displaymasse stammen aus dem 3D-Modell von Elecrow (00-irad-21.stp), das
# hier nicht beiliegt. Die Lage der Stecker weicht dort ab und ist aus einem Foto
# der Platine V1.0 gemessen (etwa +-0,5 mm); make_dummy() bildet es vereinfacht nach.
#
# Ausfuehren:
#   /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd cad/knob_staender.py
#
# Koordinaten (mm): Das Display steht im Anzeigesystem (u nach rechts, v auf der
# Schraege nach oben, w nach vorn; w = 0 wie im Herstellermodell). Der Staender
# steht im Tischsystem (x nach rechts, y nach hinten, z nach oben).

import math
import os

import FreeCAD as App
import Part
from FreeCAD import Vector as V

# ------------------------------------------------------------------ Display
RING_R = 39.5                          # Drehring
RING_BACK, RING_FRONT = -1.6, 12.4
SLEEVE_R, SLEEVE_BACK = 11.8, -11.1    # Huelse, dreht mit
PCB_R, PCB_BACK, PCB_FRONT = 24.0, -14.5, -13.5
BOLT_R, BOLT_END = 5.95, -19.5         # drei Gewindebolzen M3, Ende
BOLT_ANGLES = (90, 210, 330)
BOLT_DEPTH = 6.0
PLUGS = [(-9.7, 0.9, 14.3, 19.8), (1.3, 11.5, 14.3, 19.0), (12.6, 17.6, -0.9, 9.3)]  # u0 u1 v0 v1: I2C, UART, USB
PLUG_BACK = -21.1
KEYS = [(-18.3, -13.7, -7.8, -2.2), (-18.3, -13.7, 2.2, 7.8)]                       # BOOT, RESET
KEY_BACK = -19.5
DISPLAY_G = 80.0

# ------------------------------------------------------------------ Staender
TILT = 60.0                            # Neigung der Front zur Tischflaeche
GAP = 2.0                              # Drehring bis Front (der Ring gibt beim Druecken nach)
FACE_T = 4.0
BODY_R = 44.0
V_BOTTOM = -50.0                       # Unterkante der Front auf der Schraege
CORNER_R = 7.0
WALL = 3.0
DEPTH = 95.0                           # Standtiefe
BACK_T = 3.0
OPEN_R = 26.0
DOME_R = 33.0                          # Lochkreis der vier Dome
DOME_D = 8.5
INSERT_D, INSERT_DEPTH = 4.0, 6.5
SCREW_D, SCREW_HEAD, SCREW_SINK = 3.4, 6.9, 0.2
HOLDER_T = 4.0
HUB_LIFT = 4.0                         # Arme so weit hinter den Bolzen
HUB_R = 9.2
ARM_W = 7.0
LUG_U, LUG_Y, LUG_W, LUG_H = 27.0, 15.5, 11.0, 9.5
FIT = 0.3
TAB_W, TAB_L, TAB_T, NUB = 22.0, 9.0, 2.2, 1.1
FOOT_D, FOOT_T = 10.6, 1.0
FEET = [(-31, 14), (31, 14), (-31, 84), (31, 84)]
VENTS = 5

# ------------------------------------------------------------------ USB-Platine
USB_W, USB_L, USB_T = 13.2, 15.2, 1.6  # Breite, Laenge, Dicke
USB_HOLE_X, USB_HOLE_Y = 4.25, 9.6     # Loecher: Abstand von der Mitte, von der Vorderkante
USB_HOLE_CORE = 2.6                    # Kernloch, M3 schneidet sich ins Plastik
USB_HOLE_SLOT = 0.4                    # Langloch, so weit nach vorn und hinten
USB_SHELL = (7.6, 2.7, 6.0)            # Buchse: Breite, Hoehe, Laenge
USB_OUT = 0.6                          # Buchse steht ueber die Platine
USB_PLUG = (12.6, 9.6)                 # Oeffnung fuer den umspritzten Stecker
USB_Z = 12.0                           # Oberseite der Auflage
USB_SHELF = 12.6                       # Auflage; dahinter bleiben die Loetpunkte frei
USB_BLOCK_X, USB_SCREW_X, USB_SCREW_Z = 17.0, 12.7, 9.5
USB_SIDE = 0.5                         # Spiel neben der Platine

FACE_W = RING_BACK - GAP               # Vorderseite der Front
SIN, COS = math.sin(math.radians(TILT)), math.cos(math.radians(TILT))
EXPORT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "knob_staender") if "__file__" in globals() else None


def world(shape):
    """Anzeigesystem -> Tischsystem (vordere Unterkante der Front bei y = z = 0)"""
    s = shape.copy()
    m = App.Placement(V(0, 0, 0), App.Rotation(V(1, 0, 0), TILT))
    p = m.multVec(V(0, V_BOTTOM, FACE_W))
    s.Placement = App.Placement(V(0, -p.y, -p.z), m.Rotation).multiply(s.Placement)
    return s


def point(u, v, w):
    return V(u, (v - V_BOTTOM) * COS - (w - FACE_W) * SIN, (v - V_BOTTOM) * SIN + (w - FACE_W) * COS)


def cyl_w(r, u, v, w0, w1):
    return Part.makeCylinder(r, w1 - w0, V(u, v, w0))


def box_uvw(u0, u1, v0, v1, w0, w1):
    return Part.makeBox(u1 - u0, v1 - v0, w1 - w0, V(u0, v0, w0))


def d_face(inset=0.0):
    """Umriss der Front in der Ebene w = FACE_W: Bogen oben, gerade unten"""
    r = BODY_R - inset
    vb = V_BOTTOM + inset / SIN         # der Boden wird senkrecht gemessen
    c = max(CORNER_R - inset, 1.0)
    k = math.sqrt(0.5) * c
    w = FACE_W
    e = [Part.Arc(V(r, 0, w), V(0, r, w), V(-r, 0, w)).toShape(),
         Part.makeLine(V(-r, 0, w), V(-r, vb + c, w)),
         Part.Arc(V(-r, vb + c, w), V(-r + c - k, vb + c - k, w), V(-r + c, vb, w)).toShape(),
         Part.makeLine(V(-r + c, vb, w), V(r - c, vb, w)),
         Part.Arc(V(r - c, vb, w), V(r - c + k, vb + c - k, w), V(r, vb + c, w)).toShape(),
         Part.makeLine(V(r, vb + c, w), V(r, 0, w))]
    return Part.Face(Part.Wire(e))


def prism(inset=0.0, length=170.0):
    """Umriss waagerecht nach hinten gezogen, im Tischsystem"""
    return world(d_face(inset)).extrude(V(0, length, 0))


def slab(w0, w1):
    """Schicht parallel zur Front, im Tischsystem"""
    return world(box_uvw(-90, 90, -150, 220, w0, w1))


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def domes():
    return [(DOME_R * math.cos(math.radians(a)), DOME_R * math.sin(math.radians(a))) for a in (45, 135, 225, 315)]


def bolts():
    return [(BOLT_R * math.cos(math.radians(a)), BOLT_R * math.sin(math.radians(a))) for a in BOLT_ANGLES]


def make_holder():
    """Kreuz am Display, im Anzeigesystem"""
    w1 = BOLT_END - HUB_LIFT
    w0 = w1 - HOLDER_T
    s = cyl_w(HUB_R, 0, 0, w0, BOLT_END)
    for u, v in domes():
        arm = box_uvw(0, DOME_R, -ARM_W / 2, ARM_W / 2, w0, w1)
        arm.rotate(V(0, 0, 0), V(0, 0, 1), math.degrees(math.atan2(v, u)))
        s = s.fuse(arm).fuse(cyl_w(DOME_D / 2 + 0.5, u, v, w0, w1))
    for u, v in domes() + bolts():
        s = s.cut(cyl_w(SCREW_D / 2, u, v, w0 - 1, BOLT_END + 1))
    return s.removeSplitter()


def make_front():
    """Frontplatte mit Domen, Laschen und Haken, im Tischsystem"""
    plate = prism().common(slab(FACE_W - FACE_T, FACE_W + 1))
    try:
        outline = [e for f in plate.Faces if f.normalAt(0, 0).dot(V(0, -SIN, COS)) > 0.999 for e in f.OuterWire.Edges]
        plate = plate.makeChamfer(1.2, outline)
    except Exception as ex:
        print("Fase der Front nicht moeglich:", ex)
    s = plate
    for u, v in domes():
        s = s.fuse(world(cyl_w(DOME_D / 2, u, v, BOLT_END - HUB_LIFT, FACE_W - 1)))
    behind = slab(FACE_W - 60, FACE_W - 1)
    # Laschen unten: liegen mit Spiel auf dem Boden, werden von unten verschraubt
    for sx in (-1, 1):
        lug = box(sx * LUG_U - LUG_W / 2, sx * LUG_U + LUG_W / 2, 0, LUG_Y + 6.5, WALL + FIT, WALL + FIT + LUG_H)
        s = s.fuse(lug.common(behind))
    # Haken oben: Zunge unter dem Bogen, Nase greift in eine Tasche im Pult
    top_y = point(0, BODY_R, FACE_W - FACE_T).y
    strip = box(-TAB_W / 2, TAB_W / 2, 20, top_y + TAB_L, 50, 100)
    tab = prism(WALL + FIT).cut(prism(WALL + FIT + TAB_T)).common(strip).common(behind)
    nub = prism(WALL + FIT - NUB).cut(prism(WALL + FIT + 0.5)).common(
        box(-TAB_W / 2, TAB_W / 2, top_y + TAB_L - 3.0, top_y + TAB_L, 50, 100))
    s = s.fuse(tab).fuse(nub)
    s = s.cut(world(cyl_w(OPEN_R, 0, 0, FACE_W - FACE_T - 0.01, FACE_W + 2)))
    for u, v in domes():
        s = s.cut(world(cyl_w(INSERT_D / 2, u, v, BOLT_END - HUB_LIFT - 1, BOLT_END - HUB_LIFT + INSERT_DEPTH)))
    for sx in (-1, 1):
        s = s.cut(Part.makeCylinder(INSERT_D / 2, INSERT_DEPTH + 1, V(sx * LUG_U, LUG_Y, WALL + FIT - 1)))
    return s.removeSplitter()


def make_body():
    """Pult, im Tischsystem"""
    keep = box(-90, 90, -50, DEPTH, -10, 200).cut(slab(FACE_W - FACE_T, FACE_W + 200))
    outer = prism().common(keep)
    try:
        rear = [e for f in outer.Faces if f.normalAt(0, 0).y > 0.999 for e in f.OuterWire.Edges]
        outer = outer.makeChamfer(1.5, rear)
    except Exception as ex:
        print("Fase am Pult nicht moeglich:", ex)
    s = outer.cut(prism(WALL).common(box(-90, 90, -50, DEPTH - BACK_T, -10, 200)))
    # Tasche fuer die Haken
    top_y = point(0, BODY_R, FACE_W - FACE_T).y
    s = s.cut(prism(WALL + FIT - NUB - 0.4).cut(prism(WALL + 0.5)).common(
        box(-TAB_W / 2 - 0.5, TAB_W / 2 + 0.5, top_y + TAB_L - 3.4, top_y + TAB_L + 0.6, 50, 100)))
    for sx in (-1, 1):
        x = sx * LUG_U
        s = s.cut(Part.makeCylinder(SCREW_D / 2, WALL + 2, V(x, LUG_Y, -1)))
        r = SCREW_HEAD / 2
        s = s.cut(Part.makeCylinder(r, SCREW_SINK + 1, V(x, LUG_Y, -1)))
        s = s.cut(Part.makeCone(r, SCREW_D / 2, r - SCREW_D / 2, V(x, LUG_Y, SCREW_SINK)))
    for x, y in FEET:
        s = s.cut(Part.makeCylinder(FOOT_D / 2, FOOT_T + 1, V(x, y, -1)))
    for i in range(VENTS):
        x = (i - (VENTS - 1) / 2) * 8
        s = s.cut(box(x - 1.5, x + 1.5, DEPTH - BACK_T - 1, DEPTH + 1, 46, 64))
    b, h = USB_PLUG
    cz = USB_Z + USB_T + USB_SHELL[1] / 2
    s = s.cut(box(-b / 2, b / 2, DEPTH - BACK_T - 1, DEPTH + 1, cz - h / 2, cz + h / 2))
    for sx in (-1, 1):
        r = SCREW_HEAD / 2
        for tool in (Part.makeCylinder(SCREW_D / 2, BACK_T + 2, V(0, -1, 0), V(0, 1, 0)),
                     Part.makeCone(SCREW_D / 2, r, r - SCREW_D / 2, V(0, BACK_T - SCREW_SINK - r + SCREW_D / 2, 0), V(0, 1, 0)),
                     Part.makeCylinder(r, SCREW_SINK + 1, V(0, BACK_T - SCREW_SINK, 0), V(0, 1, 0))):
            tool.translate(V(sx * USB_SCREW_X, DEPTH - BACK_T, USB_SCREW_Z))
            s = s.cut(tool)
    return s.removeSplitter()


def make_usb():
    """Block fuer die USB-Platine, steht auf dem Boden an der Rueckwand, im Tischsystem"""
    y1 = DEPTH - BACK_T
    y0 = y1 - USB_SHELF
    side = USB_W / 2 + USB_SIDE
    s = box(-USB_BLOCK_X, USB_BLOCK_X, y0, y1, WALL + 0.2, USB_Z + USB_T + 1.0)
    s = s.cut(box(-side, side, y0 - 1, y1 + 1, USB_Z, 40))
    for sx in (-1, 1):
        s = s.cut(Part.makeCylinder(INSERT_D / 2, INSERT_DEPTH, V(sx * USB_SCREW_X, y1, USB_SCREW_Z), V(0, -1, 0)))
        x, y, q, k = sx * USB_HOLE_X, y1 - USB_HOLE_Y, USB_HOLE_CORE / 2, USB_HOLE_SLOT
        s = s.cut(box(x - q, x + q, y - k, y + k, USB_Z - 7.5, USB_Z + 1))
        for e in (-k, k):
            s = s.cut(Part.makeCylinder(q, 8.5, V(x, y + e, USB_Z - 7.5)))
    return s.removeSplitter()


def make_usb_dummy():
    """USB-Platine mit Buchse, Schraubenkoepfen und eingestecktem Kabel"""
    y1 = DEPTH - BACK_T
    s = box(-USB_W / 2, USB_W / 2, y1 - USB_L, y1, USB_Z, USB_Z + USB_T)
    b, h, l = USB_SHELL
    s = s.fuse(box(-b / 2, b / 2, y1 + USB_OUT - l, y1 + USB_OUT, USB_Z + USB_T, USB_Z + USB_T + h))
    for sx in (-1, 1):
        s = s.fuse(Part.makeCylinder(2.75, 2.0, V(sx * USB_HOLE_X, y1 - USB_HOLE_Y, USB_Z + USB_T)))
    cz = USB_Z + USB_T + h / 2
    return s.fuse(box(-5.3, 5.3, y1 + USB_OUT, y1 + 20, cz - 4.25, cz + 4.25))


def make_dummy():
    """Display vereinfacht: Drehring, Huelse, Platine, Bolzen, Stecker, im Anzeigesystem"""
    s = cyl_w(RING_R, 0, 0, RING_BACK, RING_FRONT).fuse(cyl_w(SLEEVE_R, 0, 0, SLEEVE_BACK, 0))
    s = s.fuse(cyl_w(8.4, 0, 0, PCB_FRONT, 0)).fuse(cyl_w(PCB_R, 0, 0, PCB_BACK, PCB_FRONT))
    for u, v in bolts():
        s = s.fuse(cyl_w(2.7, u, v, BOLT_END, PCB_BACK).cut(cyl_w(1.3, u, v, BOLT_END, BOLT_END + BOLT_DEPTH)))
    for u0, u1, v0, v1 in PLUGS:
        s = s.fuse(box_uvw(u0, u1, v0, v1, PLUG_BACK, PCB_BACK))
    for u0, u1, v0, v1 in KEYS:
        s = s.fuse(box_uvw(u0, u1, v0, v1, KEY_BACK, PCB_BACK))
    return s


def printable(name, s):
    """Drucklage: Front Sichtseite unten, Pult auf der Rueckwand, Halter flach"""
    s = s.copy()
    if name == "front":
        s.rotate(V(0, 0, 0), V(1, 0, 0), -TILT + 180)
    elif name == "pult":
        s.rotate(V(0, 0, 0), V(1, 0, 0), -90)
    pts = s.tessellate(0.02)[0]          # BoundBox ist bei schraegen Flaechen zu gross
    s.translate(V(-(min(q.x for q in pts) + max(q.x for q in pts)) / 2,
                  -(min(q.y for q in pts) + max(q.y for q in pts)) / 2, -min(q.z for q in pts)))
    return s


def build(export=True):
    holder, front, body, usb = make_holder(), make_front(), make_body(), make_usb()
    dummy = world(make_dummy())
    parts = {"halter": holder, "front": front, "pult": body, "usb_halter": usb}
    placed = {"halter": world(holder), "front": front, "pult": body, "usb_halter": usb, "display": dummy, "usb_platine": make_usb_dummy()}
    doc = App.newDocument("knob_staender")
    for n, s in placed.items():
        doc.addObject("Part::Feature", n).Shape = s
    doc.recompute()
    printed = {n: printable(n, s) for n, s in parts.items()}
    if export and EXPORT_DIR:
        import MeshPart
        os.makedirs(EXPORT_DIR, exist_ok=True)
        doc.saveAs(os.path.join(EXPORT_DIR, "knob_staender.FCStd"))
        for n, s in printed.items():
            s.exportStep(os.path.join(EXPORT_DIR, n + ".step"))
            MeshPart.meshFromShape(Shape=s, LinearDeflection=0.02, AngularDeflection=0.1,
                                   Relative=False).write(os.path.join(EXPORT_DIR, n + ".stl"))
    return doc, placed, printed


def checks(placed, printed, density=1.24, infill=0.55):
    """Kollisionen, Einsetzen der Front, Ueberhaenge, Standfestigkeit"""
    out = {}
    names = list(placed)
    for i, a in enumerate(names):
        for b in names[i + 1:]:
            v = placed[a].common(placed[b]).Volume
            if v > 0.01:
                out["KOLLISION %s/%s" % (a, b)] = round(v, 2)
    out["abstand_halter"] = {n: round(placed["halter"].distToShape(placed[n])[0], 2) for n in ("pult", "usb_halter", "usb_platine")}
    plugs = [world(box_uvw(a, b, c, d, PLUG_BACK, PCB_BACK)) for a, b, c, d in PLUGS]
    out["abstand_halter"]["stecker"] = round(min(placed["halter"].distToShape(q)[0] for q in plugs), 2)
    # Front einsetzen: um den Haken schwenken, dabei etwas senken und vorziehen
    top = point(0, BODY_R - WALL, FACE_W - FACE_T)
    swing = []
    for deg, dy, dz in ((0, 0, 0), (1, -0.4, 0), (2, -0.4, -0.3), (4, -0.4, -0.3), (6, -0.8, -0.9), (8, -0.8, -0.9), (12, -1.2, -1.2)):
        f = placed["front"].copy()
        f.rotate(V(0, top.y + TAB_L, top.z), V(1, 0, 0), -deg)
        f.translate(V(0, dy, dz))
        swing.append((deg, round(f.common(placed["pult"]).Volume, 1)))
    out["einschwenken_grad_mm3"] = swing
    for n, s in printed.items():
        pts, tris = s.tessellate(0.05)
        bad = bed = 0.0
        for t in tris:
            a, b, c = (pts[i] for i in t)
            k = (b - a).cross(c - a)
            if max(a.z, b.z, c.z) < 0.02:
                bed += k.Length / 2
            elif k.Length > 1e-9 and k.z / k.Length < -0.72:
                bad += k.Length / 2
        size = tuple(round(max(q[i] for q in pts) - min(q[i] for q in pts), 1) for i in range(3))
        out[n] = {"gueltig": s.isValid(), "koerper": len(s.Solids), "masse_mm": size, "auf_bett_mm2": round(bed),
                  "gramm": round(s.Volume / 1000 * density * infill), "ueberhang_mm2": round(bad)}
    # Kippen und Rutschen, wenn jemand mit force N mitten auf das Display drueckt
    mass = [(DISPLAY_G, point(0, 0, 0))]
    mass += [(placed[n].Volume / 1000 * density * infill, sum((x.CenterOfMass * x.Volume for x in placed[n].Solids), V()) * (1 / placed[n].Volume))
             for n in ("halter", "front", "pult", "usb_halter")]
    m = sum(a for a, _ in mass)
    cy = sum(a * c.y for a, c in mass) / m
    c = point(0, 0, RING_FRONT)
    rear = max(y for _, y in FEET)
    for extra in (0, 150):
        w = (m + extra) * 0.00981
        arm = (m * (rear - cy) + extra * (rear - 60)) / (m + extra)
        tip = w * arm / (SIN * c.z - COS * (rear - c.y)) if SIN * c.z > COS * (rear - c.y) else float("inf")
        mu = 0.8
        slide = mu * w / (SIN - mu * COS) if SIN > mu * COS else float("inf")
        out["druck_bis_N_mit_%dg_gewicht" % extra] = {"kippt_ab": round(tip, 1), "rutscht_ab_mu0.8": round(slide, 1), "masse_g": round(m + extra)}
    return out


if __name__ in ("__main__", "builtins", "knob_staender") or not App.GuiUp:
    _doc, _placed, _printed = build(export=True)
    for _k, _v in checks(_placed, _printed).items():
        print("%s: %s" % (_k, _v))
