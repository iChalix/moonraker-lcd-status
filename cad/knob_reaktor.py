# KlipperKnob "Reaktor" - Tischstaender mit Lamellen und Leuchtfenstern
#
# Fuer das Elecrow CrowPanel 2.1" (rundes Display mit Drehring). Vier Druckteile:
#   - kapsel: Front, Lamellen (dunkel) und Leuchtfenster (klar oder weiss) in EINEM
#     Druck. Zwei Koerper: kapsel_dunkel + kapsel_licht. Fenster und Lamellen liegen
#     in getrennten Schichten, nur die Front hat beide Farben in einer Schicht.
#   - halter: Kreuz, mit 3x M3x10 an den Gewindebolzen des Displays und mit 4x M3x8
#     an den Domen der Kapsel (4 Gewindeeinsaetze M3). Pfeil nach oben, Stege und Stift
#     lassen das Display nur in einer Lage zu; im Display dann "Bild drehen" auf 90 Grad.
#   - deckel: Rueckwand mit Auflage fuer die Micro-USB-Platine und Ring fuer einen
#     WS2812B-Streifen (bis 12 mm breit, etwa 165 mm lang, LEDs nach aussen).
#   - fuss: Wiege mit Kufen, unten eine Tasche fuer Klebegewichte.
#   Deckel und Fuss halten gemeinsam: 2x M3x35 unten durch Fuss und Deckel, 1x M3x30
#   oben im Deckel, alle in Gewindeeinsaetze im Halter (3 Stueck M3).
#
# USB-Kabel: Stecker "USB-5V-IN" am Display -> Micro-USB-Platine:
#   GND -> GND, D+ -> D+, D- -> D-, VCC -> VBUS; der fuenfte Loetpunkt (ID,
#   Aufdruck "IO") bleibt frei. Reihenfolge laut Aufdruck auf der Displayplatine V1.0.
#   ACHTUNG, nicht nach Farben gehen: Beim Zubehoerkabel mit 4 Einzelbuchsen liegen
#   Schwarz, Rot, Weiss, Gelb nebeneinander. Hier ist damit Rot = D+ und Gelb = 5 V.
#   Vor dem Einstecken mit dem Multimeter pruefen.
#
# LED-Streifen: Stecker "UART" am Display, GND -> GND, 5V -> 5V, RX -> DIN.
#   RX ist GPIO44 (TX/GPIO43 gibt beim Einschalten Meldungen aus, die LEDs wuerden
#   flackern). Laut Elecrows Schaltplan sitzt ein Pegelwandler auf 5 V dazwischen, der
#   nur 10 kOhm nach 5 V hat; fuer saubere Flanken 1 kOhm zwischen DIN und 5V loeten.
#
# Displaymasse aus dem 3D-Modell von Elecrow (liegt nicht bei), Lage der Stecker aus
# einem Foto der Platine V1.0 (etwa +-0,5 mm), USB-Platine aus einem Foto mit Lineal.
#
# Ausfuehren:
#   /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd cad/knob_reaktor.py
#
# Koordinaten (mm): u nach rechts, v auf der Schraege nach oben, w nach vorn (w = 0
# wie im Herstellermodell). Tisch: x nach rechts, y nach hinten, z nach oben.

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

# ------------------------------------------------------------------ Kapsel
TILT = 60.0                            # Neigung zur Tischflaeche
H = 60.0                               # Hoehe des Nullpunkts ueber dem Tisch
FACE_W = -3.6                          # Vorderseite, 2 mm hinter dem Drehring
FACE_T = 3.6
FINS = 7
WINDOW, CONE, RIM = 2.2, 3.0, 1.0      # je Lamelle: Fenster, 45-Grad-Kegel, Rand
R_FRONT, R_REAR = 44.0, 37.6
SHELL = 1.6
OPEN_R = 25.0
HALO = (39.3, 41.2)                    # Leuchtring in der Front, rund um den Drehring
DOME_R, DOME_D = 29.2, 7.5
INSERT_D, INSERT_DEPTH = 4.0, 6.5
SCREW_D, SCREW_HEAD = 3.4, 6.9

# ------------------------------------------------------------------ Halter
HOLDER_T, HUB_LIFT, HUB_R, ARM_W = 4.0, 4.0, 9.2, 7.0
ARM_END = 3.2
BOLT_SINK = 3.0                        # Schraubenkoepfe versenkt, Abstand zur USB-Platine
PAD_R, PAD_D, PAD_FRONT = 21.0, 9.5, -20.5
PAD_ANGLES = (145, 235, 305)           # neben den Domen, weg von den Steckern
# Anschlag: zwei Stege links und rechts neben den Steckern I2C und UART richten das Display
# gerade aus. Die drei Bolzen passen auch um 120 Grad verdreht; dann sitzt bei beiden
# falschen Lagen ein Stecker auf dem Stift, und der Halter liegt nicht an.
STOP_PLAY, STOP_W, STOP_V, STOP_FRONT = 0.4, 3.0, (14.5, 18.5), -17.5
PIN_R, PIN_ANGLE, PIN_D = 16.5, 240, 4.0
ARROW = (5.0, 8.4, 13.4)               # Pfeil nach oben: halbe Breite, Fuss und Spitze (v)

# ------------------------------------------------------------------ Deckel
COVER_T = 3.6
POST_D = 10.0
LED_R, LED_WALL = 26.6, 1.2
LED_FRONT = -33.4
LED_GAP = 12.0                         # Luecke oben fuer die Kabel
USB_W, USB_L, USB_T = 13.2, 15.2, 1.6
USB_HOLE_X, USB_HOLE_Y = 4.25, 9.6
USB_HOLE_CORE, USB_HOLE_SLOT = 2.6, 0.4
USB_SHELL, USB_OUT = (7.6, 2.7, 6.0), 0.6
USB_PLUG = (12.6, 9.6)
USB_SHELF = 12.6
USB_TOP = -USB_SHELL[1] / 2            # Oberseite der Platine, Buchse mittig

# ------------------------------------------------------------------ Fuss
FOOT_X0, FOOT_X1 = 26.0, 32.0          # Kufen
FOOT_Y0, FOOT_Y1 = -30.0, 76.0         # vorn schraeg abgeschnitten, parallel zur Front
BASE_T = 6.0
PLATE_T, PLATE_TOP = 4.0, -8.0         # Platte hinter dem Deckel, endet unter der USB-Oeffnung
PLAY = 0.35
FEET = [(-26.2, -13.5), (26.2, -13.5), (-26.2, 69.5), (26.2, 69.5)]
FEET_D, FEET_T = 10.4, 1.0
POCKET = (-16.0, 13.0)                 # Tasche fuer Klebegewichte (y)
POCKET_X, POCKET_T = 20.0, 4.6
WINDOW_Y = (47.0, 69.0)                # Oeffnung hinten: Weg fuer Schrauben und Kabel
TOOTH = 1.5                            # so tief greift der Fuss in die Lamellen

PITCH = WINDOW + CONE + RIM
BACK_W = FACE_W - FACE_T - FINS * PITCH  # hintere Kante der Kapsel
COVER_W = BACK_W - COVER_T
SIN, COS = math.sin(math.radians(TILT)), math.cos(math.radians(TILT))
M = App.Placement(V(0, 0, H), App.Rotation(V(1, 0, 0), TILT))
EXPORT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "knob_reaktor") if "__file__" in globals() else None


def world(shape):
    s = shape.copy()
    s.Placement = M.multiply(s.Placement)
    return s


def local(shape):
    s = shape.copy()
    s.Placement = M.inverse().multiply(s.Placement)
    return s


def point(u, v, w):
    return M.multVec(V(u, v, w))


def cyl(r, u, v, w0, w1):
    return Part.makeCylinder(r, w1 - w0, V(u, v, w0))


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def rev(pts):
    p = [V(r, 0, w) for r, w in pts]
    return Part.Face(Part.makePolygon(p + [p[0]])).revolve(V(0, 0, 0), V(0, 0, 1), 360)


def polar(r, *angles):
    return [(r * math.cos(math.radians(a)), r * math.sin(math.radians(a))) for a in angles]


def domes():
    return polar(DOME_R, 45, 135, 225, 315)


def bolts():
    return polar(BOLT_R, *BOLT_ANGLES)


def pads():
    return polar(PAD_R, *PAD_ANGLES)


def fin_r(i):
    """Aussenradius der Lamelle i (0 = Front)"""
    return R_FRONT - (R_FRONT - R_REAR) * (i / FINS) ** 1.8


def core_r(i):
    return fin_r(i) - CONE


def make_capsule():
    """(dunkel, licht) im Anzeigesystem"""
    w = FACE_W - FACE_T
    c = 1.0
    dark = rev([(OPEN_R, FACE_W), (R_FRONT - c, FACE_W), (R_FRONT, FACE_W - c), (R_FRONT, w), (OPEN_R, w)])
    light = rev([(HALO[0], FACE_W), (HALO[1], FACE_W), (HALO[1], w + 1.2), (HALO[1] + 1.4, w + 1.2), (HALO[1] + 1.4, w),
                 (HALO[0] - 3.0, w), (HALO[0] - 3.0, w + 1.2), (HALO[0], w + 1.2)])
    dark = dark.cut(light)
    for u, v in domes():
        dark = dark.fuse(cyl(DOME_D / 2, u, v, BOLT_END - HUB_LIFT, w + 1))
    for i in range(1, FINS + 1):
        r, q = core_r(i), fin_r(i)
        inner = r - SHELL
        following = core_r(min(i + 1, FINS)) - SHELL
        light = light.fuse(rev([(inner, w), (r, w), (r, w - WINDOW), (inner, w - WINDOW)]))
        k = w - WINDOW
        dark = dark.fuse(rev([(inner, k), (r, k), (q, k - CONE), (q, k - CONE - RIM), (following, k - CONE - RIM)]))
        w -= PITCH
    for u, v in domes():
        dark = dark.cut(cyl(INSERT_D / 2, u, v, BOLT_END - HUB_LIFT - 1, BOLT_END - HUB_LIFT + INSERT_DEPTH))
    return dark.removeSplitter(), light.removeSplitter()


def make_holder():
    w1 = BOLT_END - HUB_LIFT
    w0 = w1 - HOLDER_T
    s = cyl(HUB_R, 0, 0, w0, BOLT_END)
    for u, v in domes():
        arm = box(0, DOME_R, -ARM_W / 2, ARM_W / 2, w0, w1)
        arm.rotate(V(0, 0, 0), V(0, 0, 1), math.degrees(math.atan2(v, u)))
        s = s.fuse(arm).fuse(cyl(ARM_W / 2, u, v, w0, w1))
    s = s.common(cyl(DOME_R + ARM_END, 0, 0, w0, 0))
    for u, v in pads():
        s = s.fuse(cyl(PAD_D / 2, u, v, w0, PAD_FRONT))
    left, right = PLUGS[0][0] - STOP_PLAY, PLUGS[1][1] + STOP_PLAY
    for u in (left - STOP_W, right):
        s = s.fuse(box(u, u + STOP_W, STOP_V[0], STOP_V[1], w0, STOP_FRONT))
    s = s.fuse(cyl(PIN_D / 2, *polar(PIN_R, PIN_ANGLE)[0], w0, STOP_FRONT))
    a, v0, v1 = ARROW
    arrow = Part.Face(Part.makePolygon([V(-a, v0, w0), V(a, v0, w0), V(0, v1, w0), V(-a, v0, w0)]))
    s = s.fuse(arrow.extrude(V(0, 0, HOLDER_T)))
    for u, v in domes() + bolts() + pads():
        s = s.cut(cyl(SCREW_D / 2, u, v, w0 - 1, BOLT_END + 1))
    for u, v in bolts():
        s = s.cut(cyl(3.1, u, v, w0 - 1, w0 + BOLT_SINK))
    for u, v in pads():                # Einsatz von vorn, die Schraube zieht ihn gegen den Boden
        s = s.cut(cyl(INSERT_D / 2, u, v, w0 + 1.0, PAD_FRONT + 1))
    return s.removeSplitter()


def make_cover():
    c = 1.4
    s = rev([(0, BACK_W), (R_REAR, BACK_W), (R_REAR, COVER_W + c), (R_REAR - c, COVER_W), (0, COVER_W)])
    lip = core_r(FINS) - SHELL - 0.3
    s = s.fuse(rev([(lip - 1.6, BACK_W - 1), (lip, BACK_W - 1), (lip, BACK_W + 2.4), (lip - 0.6, BACK_W + 3), (lip - 1.6, BACK_W + 3)]))
    ring = rev([(LED_R - LED_WALL, BACK_W - 1), (LED_R, BACK_W - 1), (LED_R, LED_FRONT), (LED_R - LED_WALL, LED_FRONT)])
    s = s.fuse(ring.cut(box(-LED_GAP / 2, LED_GAP / 2, 10, 40, BACK_W, 0)))
    rear = BOLT_END - HUB_LIFT - HOLDER_T
    for u, v in pads():
        s = s.fuse(cyl(POST_D / 2, u, v, BACK_W - 1, rear - 0.3))
    # Auflage der USB-Platine, steht senkrecht auf dem Deckel
    side = USB_W / 2 + 0.5
    bottom = USB_TOP - USB_T
    shelf = box(-side - 2.4, side + 2.4, bottom - 8.0, bottom + USB_T + 0.8, BACK_W - 1, BACK_W + USB_SHELF)
    s = s.fuse(shelf.cut(box(-side, side, bottom, 20, BACK_W, 0)))
    for u, v in pads():
        s = s.cut(cyl(SCREW_D / 2, u, v, COVER_W - 1, 0))
        if v > 0:                      # oben M3x30, Kopf tief im Pfosten
            s = s.cut(cyl(SCREW_HEAD / 2, u, v, COVER_W - 1, COVER_W + 3.5))
    for sx in (-1, 1):
        q = USB_HOLE_CORE / 2
        w = BACK_W + USB_HOLE_Y
        s = s.cut(box(sx * USB_HOLE_X - q, sx * USB_HOLE_X + q, bottom - 7.0, bottom + 1, w - USB_HOLE_SLOT, w + USB_HOLE_SLOT))
        for e in (-USB_HOLE_SLOT, USB_HOLE_SLOT):
            s = s.cut(Part.makeCylinder(q, 8.0, V(sx * USB_HOLE_X, bottom - 7.0, w + e), V(0, 1, 0)))
    b, h = USB_PLUG
    s = s.cut(box(-b / 2, b / 2, -h / 2, h / 2, COVER_W - 1, BACK_W))
    for u in (-7.5, -2.5, 2.5, 7.5):
        s = s.cut(box(u - 1.1, u + 1.1, 10, 22, COVER_W - 1, BACK_W + 0.01))
    return s.removeSplitter()


def envelope(play):
    """Aussenform von Kapsel und Deckel mit Spiel, im Anzeigesystem"""
    p = play
    s = cyl(R_FRONT + p, 0, 0, FACE_W - FACE_T - p, FACE_W)
    w = FACE_W - FACE_T
    for i in range(1, FINS + 1):
        r, q = core_r(i) + p, fin_r(i) + p
        s = s.fuse(rev([(0, w + p), (r, w + p), (r, w - WINDOW + p), (q, w - WINDOW - CONE + p),
                        (q, w - PITCH - p), (0, w - PITCH - p)]))
        w -= PITCH
    return s.fuse(cyl(R_REAR + p, 0, 0, COVER_W, BACK_W))


def make_foot():
    """Fuss im Tischsystem"""
    y0, y1 = FOOT_Y0, FOOT_Y1
    e = [Part.makePolygon([V(0, 44.5, 27), V(0, 40, 30), V(0, -4, 40), V(0, y0, 40), V(0, y0, 0), V(0, y1, 0), V(0, y1, BASE_T)]),
         Part.Arc(V(0, y1, BASE_T), V(0, 55, 12.5), V(0, 44.5, 27)).toShape()]
    blade = Part.Face(Part.Wire([k for q in e for k in q.Edges]))
    s = box(-FOOT_X1, FOOT_X1, y0, y1, 0, BASE_T)
    for x in (FOOT_X0, -FOOT_X1):
        b = blade.copy()
        b.translate(V(x, 0, 0))
        s = s.fuse(b.extrude(V(FOOT_X1 - FOOT_X0, 0, 0)))
    s = s.fuse(world(box(-FOOT_X0 - 1, FOOT_X0 + 1, -75, PLATE_TOP, COVER_W - PLATE_T, COVER_W)).common(box(-50, 50, -50, 100, 0, 60)))
    s = s.cut(world(envelope(PLAY)))
    s = s.cut(world(box(-90, 90, -150, 90, FACE_W - FACE_T - 0.6, 90)))   # Platz fuer die Finger am Drehring
    w = FACE_W - FACE_T
    for i in range(1, FINS + 1):       # Zaehne stumpf, greifen nur TOOTH tief
        s = s.cut(world(cyl(fin_r(i) - TOOTH, 0, 0, w - PITCH - 0.01, w + (2 if i == 1 else 0))))
        w -= PITCH
    for u, v in pads():
        if v < 0:
            s = s.cut(world(cyl(SCREW_D / 2, u, v, COVER_W - 20, COVER_W + 1)))
            s = s.cut(world(cyl(SCREW_HEAD / 2, u, v, COVER_W - 40, COVER_W - 2)))
    s = s.cut(box(-POCKET_X, POCKET_X, POCKET[0], POCKET[1], -1, POCKET_T))
    hole = box(-19, 19, WINDOW_Y[0], WINDOW_Y[1], -1, BASE_T + 1)
    s = s.cut(hole.makeFillet(5, [k for k in hole.Edges if abs(k.Vertexes[0].Z - k.Vertexes[1].Z) > 1]))
    for x, y in FEET:
        s = s.cut(Part.makeCylinder(FEET_D / 2, FEET_T + 1, V(x, y, -1)))
    return s.removeSplitter()


# ------------------------------------------------------------------ Attrappen
def make_display():
    s = cyl(RING_R, 0, 0, RING_BACK, RING_FRONT).fuse(cyl(SLEEVE_R, 0, 0, SLEEVE_BACK, 0))
    s = s.fuse(cyl(8.4, 0, 0, PCB_FRONT, 0)).fuse(cyl(PCB_R, 0, 0, PCB_BACK, PCB_FRONT))
    for u, v in bolts():
        s = s.fuse(cyl(2.7, u, v, BOLT_END, PCB_BACK).cut(cyl(1.3, u, v, BOLT_END, BOLT_END + BOLT_DEPTH)))
    for u0, u1, v0, v1 in PLUGS:
        s = s.fuse(box(u0, u1, v0, v1, PLUG_BACK, PCB_BACK))
    for u0, u1, v0, v1 in KEYS:
        s = s.fuse(box(u0, u1, v0, v1, KEY_BACK, PCB_BACK))
    return s


def make_usb():
    b, h, l = USB_SHELL
    s = box(-USB_W / 2, USB_W / 2, USB_TOP - USB_T, USB_TOP, BACK_W, BACK_W + USB_L)
    s = s.fuse(box(-b / 2, b / 2, USB_TOP, USB_TOP + h, BACK_W - USB_OUT, BACK_W - USB_OUT + l))
    for sx in (-1, 1):
        s = s.fuse(Part.makeCylinder(2.75, 2.0, V(sx * USB_HOLE_X, USB_TOP, BACK_W + USB_HOLE_Y), V(0, 1, 0)))
    s = s.fuse(box(-USB_W / 2, USB_W / 2, USB_TOP, USB_TOP + 17, BACK_W + USB_L - 2.6, BACK_W + USB_L))  # Stiftleiste mit Einzelbuchsen
    return s.fuse(box(-5.3, 5.3, -4.25, 4.25, BACK_W - USB_OUT - 25, BACK_W - USB_OUT))


def make_leds():
    s = rev([(LED_R + 0.1, BACK_W + 3.2), (LED_R + 2.6, BACK_W + 3.2), (LED_R + 2.6, LED_FRONT), (LED_R + 0.1, LED_FRONT)])
    return s.cut(box(-LED_GAP / 2, LED_GAP / 2, 10, 40, BACK_W, 0))


def screws():
    """(Name, Ort, Auflage des Kopfes, Laenge, Anfang und Ende des Gewindes)"""
    rear = BOLT_END - HUB_LIFT - HOLDER_T
    dome = BOLT_END - HUB_LIFT
    sets = [("display", p, rear + BOLT_SINK, 10, BOLT_END, BOLT_END + BOLT_DEPTH) for p in bolts()]
    sets += [("kapsel", p, rear, 8, dome, dome + INSERT_DEPTH) for p in domes()]
    for p in pads():
        top = p[1] > 0
        sets.append(("deckel_oben" if top else "fuss", p, COVER_W + 3.5 if top else COVER_W - 2, 30 if top else 35, rear + 1.0, PAD_FRONT))
    return sets


def make_screws():
    """Schrauben mit Kopf: 3x M3x10, 4x M3x8, 1x M3x30, 2x M3x35"""
    return Part.makeCompound([cyl(1.25, u, v, w, w + l).fuse(cyl(2.75, u, v, w - 3, w)) for _, (u, v), w, l, _, _ in screws()])


def thread_grip():
    """Je Schraube: so viele mm greifen im Gewinde, und so viel Platz bleibt davor (negativ = zu lang)"""
    return {n: {"greift": round(min(w + l, g1) - g0, 1), "luft": round(g1 - w - l, 1)} for n, _, w, l, g0, g1 in screws()}


def printable(name, s):
    s = s.copy()
    if name.startswith("kapsel"):
        s.rotate(V(0, 0, 0), V(1, 0, 0), 180)
        s.translate(V(0, 0, FACE_W))
    elif name == "halter":
        s.translate(V(0, 0, -(BOLT_END - HUB_LIFT - HOLDER_T)))
    elif name == "deckel":
        s.translate(V(0, 0, -COVER_W))
    return s


def build(export=True):
    dark, light = make_capsule()
    parts = {"kapsel_dunkel": dark, "kapsel_licht": light, "halter": make_holder(), "deckel": make_cover(), "fuss": make_foot()}
    placed = {n: (s if n == "fuss" else world(s)) for n, s in parts.items()}
    for n, s in (("display", make_display()), ("usb_platine", make_usb()), ("leds", make_leds()), ("schrauben", make_screws())):
        placed[n] = world(s)
    doc = App.newDocument("knob_reaktor")
    for n, s in placed.items():
        doc.addObject("Part::Feature", n).Shape = s
    doc.recompute()
    printed = {n: printable(n, s) for n, s in parts.items()}
    if export and EXPORT_DIR:
        import MeshPart
        os.makedirs(EXPORT_DIR, exist_ok=True)
        doc.saveAs(os.path.join(EXPORT_DIR, "knob_reaktor.FCStd"))
        for n, s in printed.items():
            MeshPart.meshFromShape(Shape=s, LinearDeflection=0.02, AngularDeflection=0.1,
                                   Relative=False).write(os.path.join(EXPORT_DIR, n + ".stl"))
            if not n.startswith("kapsel"):
                s.exportStep(os.path.join(EXPORT_DIR, n + ".step"))
        Part.makeCompound([printed["kapsel_dunkel"], printed["kapsel_licht"]]).exportStep(os.path.join(EXPORT_DIR, "kapsel.step"))
    return doc, placed, printed


def checks(placed, printed, density=1.24, infill=0.6):
    out = {}
    names = list(placed)
    for i, a in enumerate(names):
        for b in names[i + 1:]:
            v = placed[a].common(placed[b]).Volume
            if v > 0.01:
                out["KOLLISION %s/%s" % (a, b)] = round(v, 2)
    near = lambda a, b: round(placed[a].distToShape(placed[b])[0], 2)
    out["gewinde_mm"] = thread_grip()
    pcb = lambda s: round(local(s).distToShape(cyl(PCB_R, 0, 0, PCB_BACK, PCB_FRONT))[0], 2)
    out["abstand"] = {"halter-platine": pcb(placed["halter"]), "halter-usb": near("halter", "usb_platine"), "schrauben-usb": near("schrauben", "usb_platine"),
                      "leds-licht": near("leds", "kapsel_licht"), "fuss-display": near("fuss", "display"),
                      "stecker": round(min(placed["halter"].distToShape(world(box(a, b, c, d, PLUG_BACK, PCB_BACK)))[0] for a, b, c, d in PLUGS), 2)}
    # Verdreht eingebaut muss das Display deutlich anstossen, in der richtigen Lage gar nicht
    out["display_verdreht_mm3"] = {}
    for turn in (-5, -2, -1, 0, 1, 2, 5, 120, 240):
        d = make_display()
        d.rotate(V(0, 0, 0), V(0, 0, 1), turn)
        hit = d.common(make_holder())
        out["display_verdreht_mm3"][turn] = (round(hit.Volume, 1), round(hit.BoundBox.ZLength, 1) if hit.Volume > 0.01 else 0)
    back, up = point(0, 0, -1) - point(0, 0, 0), point(0, 1, 0) - point(0, 0, 0)
    shell = [placed["kapsel_dunkel"], placed["kapsel_licht"]]

    def path(moving, fixed, d, steps):
        r = []
        for t in steps:
            s = placed[moving].copy()
            s.translate(d * t)
            r.append(round(sum(s.common(f).Volume for f in fixed), 2))
        return max(r)
    out["montage_mm3"] = {
        "halter_von_hinten": path("halter", shell, back, (0, 2, 5, 10, 15, 20, 26)),
        "display_nach_vorn": path("display", shell, back * -1, (0, 2, 5, 10, 15, 20)),
        "deckel_von_hinten": path("deckel", shell + [placed["halter"]], back, (0, 1, 3, 6, 12)),
        "fuss_von_unten": path("fuss", shell + [placed["deckel"], placed["display"]], up * -1, (0, 0.5, 1, 2, 4, 8, 15))}
    # Ueberhang der Kapsel zaehlt nur fuer beide Farben zusammen
    whole = dict(printed, kapsel=printed["kapsel_dunkel"].fuse(printed["kapsel_licht"]).removeSplitter())
    for n, s in whole.items():
        pts, tris = s.tessellate(0.05)
        bed = 0.0
        bad = {}
        for t in tris:
            a, b, c = (pts[i] for i in t)
            k = (b - a).cross(c - a)
            if max(a.z, b.z, c.z) < 0.02:
                bed += k.Length / 2
            elif k.Length > 1e-9 and k.z / k.Length < -0.72:
                z = round((a.z + b.z + c.z) / 3, 1)
                bad[z] = bad.get(z, 0) + k.Length / 2
        size = tuple(round(max(q[i] for q in pts) - min(q[i] for q in pts), 1) for i in range(3))
        out[n] = {"gueltig": s.isValid(), "koerper": len(s.Solids), "masse_mm": size, "auf_bett_mm2": round(bed), "cm3": round(s.Volume / 1000, 1),
                  "ueberhang_mm2_je_hoehe": {z: round(a) for z, a in sorted(bad.items()) if a > 3}}
    own = ("kapsel_dunkel", "kapsel_licht", "halter", "deckel", "fuss")
    mass = [(DISPLAY_G, point(0, 0, 0))]
    mass += [(placed[n].Volume / 1000 * density * infill, sum((x.CenterOfMass * x.Volume for x in placed[n].Solids), V()) * (1 / placed[n].Volume)) for n in own]
    m = sum(a for a, _ in mass)
    cy = sum(a * c.y for a, c in mass) / m
    c = point(0, 0, RING_FRONT)
    rear = max(y for _, y in FEET)
    for extra in (0, 40):
        w = (m + extra) * 0.00981
        arm = (m * (rear - cy) + extra * rear) / (m + extra)
        lever = SIN * c.z - COS * (rear - c.y)
        out["druck_bis_N_mit_%dg_gewicht" % extra] = {"kippt_ab": round(w * arm / lever, 1) if lever > 0 else None,
                                                       "rutscht_ab_mu0.8": round(0.8 * w / (SIN - 0.8 * COS), 1), "masse_g": round(m + extra)}
    return out


if __name__ in ("__main__", "builtins", "knob_reaktor") or not App.GuiUp:
    _doc, _placed, _printed = build(export=True)
    for _k, _v in checks(_placed, _printed).items():
        print("%s: %s" % (_k, _v))
