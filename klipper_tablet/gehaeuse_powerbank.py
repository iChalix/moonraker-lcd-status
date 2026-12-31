# Variante des Klipper-Tablets mit magnetischer Powerbank (MagSafe-Ring) statt
# LiPo-Akku. Front und Rueckwand entstehen aus den Bausteinen von gehaeuse.py.
#
#   - Schacht: Rahmen hinten auf der Rueckwand. Die Powerbank liegt mit dem Ring
#     zum Tablet und haftet direkt an einem Stahlring, der aussen in eine Mulde
#     der Rueckwand geklebt ist; hinten offen, zum Wechseln in die Griffmulden oben und unten fassen.
#   - Links (von vorn) ist Platz fuer die Stecker: USB-A versorgt das Display,
#     USB-C laedt die Powerbank bei ausgeklapptem Buegel.
#   - Buegel wie bei der anderen Variante, der Anschlag sitzt am Schacht.
#
# Laenge, Breite, Dicke und Ringmitte der Powerbank sind gemessen, die Lage der
# Buchsen passt nach einem Probedruck. Die Stecker sind gemessen.
#
# Ausfuehren:
#   /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd klipper_tablet/gehaeuse_powerbank.py

import math
import os
import sys

import Part
from FreeCAD import Vector as V

HERE = os.path.dirname(os.path.abspath(__file__))
os.environ["TABLET_VARIANTE"] = "powerbank"
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import gehaeuse as g  # noqa: E402
from gehaeuse import BACK, BACK_IN, INLAY, INSERT3, OV, box, cyl, fuse, mirror, flip, prism, rect  # noqa: E402

# ------------------------------------------------------------------ Powerbank
BANK = (104.0, 68.1, 18.0)             # Laenge, Breite, Dicke
BANK_R = 8.0                           # Eckenradius
RING_END = 30.0                        # Ringmitte ab dem Ende ohne Anschluesse
RING = (55.0, 45.0, 0.5)               # Stahlring: aussen, innen, dick (0,6 mit Schutzfolie gemessen)
RING_AIR = 0.3                         # Spiel der Mulde je Seite
RING_DEEP = 0.4                        # Mulde aussen, zwei Lagen: der Ring steht 0,1 mm vor und liegt sicher an
PORT_A, PORT_C = -18.5, 17.5           # Lage der Buchsen quer zur Mitte
BUTTON = (14.0, 5.0, 9.0)              # Einschaltknopf an der langen Seite oben: ab dem Ende mit den Anschluessen, ab der Rueckseite, Laenge (vom Foto)
AIR = 0.5                              # Spiel je Seite
PLUG_A = (25.0, 20.0)                  # USB-A-Stecker: ragt heraus (gemessen), Gehaeuse hoechstens so breit
PLUG_C = (10.3, 12.0)                  # USB-C-Loetstecker: Laenge, Breite (gemessen)

# ------------------------------------------------------------------ Schacht
BANK_U1, BANK_V = 60.0, 13.4           # Ende ohne Anschluesse, Mitte
BANK_U0 = BANK_U1 - BANK[0]
DEEP = BANK[2] + 0.4
PACK = BACK - DEEP
HALF = [(0, 52.4), (72, 52.4), (77, 47.4), (77, -17.5), (71, -23.5), (0, -23.5)]
CORNER_A = [(-46, -23.5), (-49.5, -27), (-73.5, -27), (-77, -23.5)]   # Ecke unter dem USB-A-Stecker, tiefer als rechts
POSTS = [(-61.0, 45.0), (-61.0, -21.8), (69.0, 27.0), (69.0, -10.0)]
PLUGS = (-16.6, 38.4)                  # freier Bereich fuer die Stecker, v
FEET = [(-67.0, 44.4), (68.0, 44.4)]

# ------------------------------------------------------------------ Buegel
ARM = 10.0
EAR = DEEP - ARM - 1.4                 # Dicke der Anschlaege am Schacht
PIVOT_V, PIVOT_W = 44.6, PACK + ARM / 2
STAND = [(77.6, 53.6), (85, 53.6), (89, 49.6), (89, -28), (91, -33), (91, -43), (82, -52), (0, -52)]
STAND_IN = [(0, -39), (68, -39), (77.6, -29.4)]
STAND_FEET = [(-76.0, -44.7), (76.0, -44.7)]
MAGNET = (12.3, 4.2)                   # Hohlraum fuer Magnete 12 x 4 mm, ein Paar in der Mitte, 0,2 mm Luft unter dem Deckel
MAGNETS = [(0.0, -44.5)]
LID = 0.6                              # Deckel ueber den Magneten, sie werden waehrend einer Druckpause eingelegt

OUT = os.path.join(HERE, "powerbank")
g.CABLE = None                          # die LEDs bekommen 5 V von der Platine, keine Oeffnung noetig
g.PACK, g.PIVOT_V, g.PIVOT_W, g.POSTS, g.MAGNET, g.MAGNETS = PACK, PIVOT_V, PIVOT_W, POSTS, MAGNET, MAGNETS


def bank(grow=0.0, w1=BACK):
    s = box(BANK_U0 - grow, BANK_U1 + grow, BANK_V - BANK[1] / 2 - grow, BANK_V + BANK[1] / 2 + grow, w1 - BANK[2], w1)
    return s.makeFillet(BANK_R, [e for e in s.Edges if abs(e.tangentAt(e.FirstParameter).z) > 0.9])


def tube(outer, inner, w0, w1):
    u = BANK_U1 - RING_END
    return cyl(outer, u, BANK_V, w0, w1).cut(cyl(inner, u, BANK_V, w0 - 1, w1 + 1))


def make_ring():
    return tube(RING[0], RING[1], BACK + RING_DEEP - RING[2], BACK + RING_DEEP)


def make_magnets():
    u, v = MAGNETS[0]
    return Part.makeCompound([cyl(12.0, u, v, w, w + 4.0) for w in (BACK + 0.85, BACK - 0.4 - LID - MAGNET[1] + 0.05)])


def make_back():
    ring = tube(RING[0] + 2 * RING_AIR, RING[1] - 2 * RING_AIR, BACK - 1, BACK + RING_DEEP)
    # Loetstecker am Display: Aussparung nach links und hinten offen
    y = g.USB_HOLE[0] / 2
    plug = box(-g.OU - 1, -g.SLIT + 1, g.USB_V - y, g.USB_V + y, BACK - 1, g.USB_W + 1)
    s = g.make_back().cut([ring, plug]).removeSplitter()
    return fuse(s, *[cyl(MAGNET[0] + 2.8, u, v, BACK + 0.8 + MAGNET[1], BACK + 0.8 + MAGNET[1] + LID) for u, v in MAGNETS]).removeSplitter()


def make_bay():
    s = prism(HALF + CORNER_A + [(-u, v) for u, v in reversed(HALF[1:4])], PACK, BACK)
    s = s.makeChamfer(2.0, [e for e in s.Edges if all(abs(q.Point.z - PACK) < 1e-6 for q in e.Vertexes)])
    ears = [prism(flip([(76, 37), (84, 37), (89, 42), (89, 49.9), (85, 53.9), (76, 53.9)], su, 1), BACK - EAR, BACK) for su in (-1, 1)]
    hole = bank(AIR, BACK + 1).fuse(bank(AIR, PACK + BANK[2] - 1))
    s = fuse(s, *ears).cut(hole)
    v0, v1 = PLUGS
    cut = [box(-120, BANK_U0 + 10, v0, v1, PACK - 1, BACK + 1).cut(prism(flip(rect(76, 90, 36, 54), -1, 1), BACK - EAR, BACK + 1))]
    knob = BANK_U0 + BUTTON[0] - 12    # die obere Griffmulde reicht bis ueber den Knopf der Powerbank
    for v, u in ((BANK_V + BANK[1] / 2 + 2, knob), (BANK_V - BANK[1] / 2 - 2, -24)):   # Griffmulden
        cut.append(prism(rect(u, 24, v - 6, v + 6), PACK + 5, PACK + 10))
        cut.append(g.loft(rect(u - 5, 29, v - 6, v + 6), PACK - 0.01, rect(u, 24, v - 6, v + 6), PACK + 5))
    cut += [cyl(INSERT3, u, v, BACK - 6.0, BACK + 1) for u, v in POSTS]
    cut += [cyl(g.FEET_D, u, v, PACK - 1, PACK + g.FEET_T) for u, v in FEET]
    cut += [Part.makeCylinder(INSERT3 / 2, 10, V(su * 78, PIVOT_V, PIVOT_W), V(-su, 0, 0)) for su in (-1, 1)]
    s = s.cut(cut).removeSplitter()
    accent = [prism([(u, v) for u, v in ((63, y), (65, y), (69, y + 5), (65, y + 10), (63, y + 10), (67, y + 5))], PACK, PACK + INLAY)
              for y in (-3, 8, 19)]
    accent = Part.makeCompound(accent)
    return {"schacht": s.cut(accent).removeSplitter(), "schacht_akzent": accent}


def make_stand():
    s = prism(mirror(STAND), PACK, PACK + ARM).cut(
        prism([(-u, v) for u, v in STAND_IN] + [(-77.6, 60), (77.6, 60)] + STAND_IN[:0:-1], PACK - 1, PACK + ARM + 1))
    s = s.makeChamfer(1.6, [e for e in s.Edges if all(abs(q.Point.z - PACK) < 1e-6 for q in e.Vertexes)])
    s = fuse(s, *[cyl(MAGNET[0] + 2.4, u, v, PACK + ARM - 1, BACK - 0.4) for u, v in MAGNETS])
    for t in range(0, int(g.OPEN) + 1, 2):   # Anschlag an den Ohren des Schachts
        s = s.cut(g.turn(box(-120, 120, 30, 90, BACK - EAR - 0.05, BACK + 60), -t))
    v0, w0, tilt = g.table()
    desk = box(-150, 150, v0 - 60, v0, w0 - 200, w0 + 60)
    desk.rotate(V(0, v0, w0), V(1, 0, 0), -tilt)
    s = s.cut(g.turn(desk, -g.OPEN))
    cut = [cyl(g.FEET_D, u, v, PACK - 1, PACK + g.FEET_T) for u, v in STAND_FEET]
    cut += [cyl(MAGNET[0], u, v, BACK - 0.4 - LID - MAGNET[1], BACK - 0.4 - LID) for u, v in MAGNETS]
    for su in (-1, 1):
        cut.append(Part.makeCylinder(1.7, 30, V(su * 70, PIVOT_V, PIVOT_W), V(su, 0, 0)))
        cut.append(Part.makeCylinder(3.3, 30, V(su * 85.5, PIVOT_V, PIVOT_W), V(su, 0, 0)))
    s = s.cut(cut).removeSplitter()
    accent = [prism(flip([(85.4, -30), (87.4, -30), (87.4, -41.5), (84.2, -44.75), (82.3, -43.65), (85.4, -40.5)], su, 1), PACK, PACK + INLAY) for su in (-1, 1)]
    accent = Part.makeCompound(accent)
    return {"buegel": s.cut(accent).removeSplitter(), "buegel_akzent": accent}


def make_plugs():
    """Platzhalter: Stecker mit Kabelbogen an der Powerbank, Kabel, Loetstecker am Display"""
    z, y = BACK - BANK[2] + 5.0, BANK_V + PORT_A
    a = box(BANK_U0 - PLUG_A[0], BANK_U0, y - PLUG_A[1] / 2, y + PLUG_A[1] / 2, z - 4, z + 4)
    bend = box(BANK_U0 - PLUG_A[0] - 7, BANK_U0 - PLUG_A[0], y - 2.5, y + 2.5, z - 2.5, BACK - 0.4)
    wire = box(-102, BANK_U0 - PLUG_A[0] - 7, y - 2, y + 2, BACK - 4.4, BACK - 0.4)
    d = box(-g.PCB[0] / 2 + 0.2 - PLUG_C[0], -g.PCB[0] / 2 + 0.2, g.USB_V - PLUG_C[1] / 2, g.USB_V + PLUG_C[1] / 2, g.USB_W - 3.2, g.USB_W + 3.2)
    return {"stecker_a": a, "stecker_c": bend, "kabel": wire, "stecker_d": d}


def printable(name, s):
    if name.startswith(("front", "rueckwand")):
        return g.printable(name, s)
    s = s.copy()
    if name.startswith("schacht"):     # Seite zur Rueckwand aufs Bett
        s.rotate(V(0, 0, 0), V(1, 0, 0), 180)
        s.translate(V(0, 0, BACK))
    else:
        s.translate(V(0, 0, -PACK))
    return s


def checks(p):
    b, plugs = bank(), dict(make_plugs(), ring=make_ring(), magnete=make_magnets(), litzen=g.make_led_wires())
    print("Dicke am Schacht %.1f mm" % (g.FACE - PACK))
    display = g.make_display()
    names = ("front", "rueckwand", "schacht", "buegel")
    for m in ("platine", "bauteile"):
        print("  Litzen / %s: %.2f mm3, Abstand Rueckwand / %s %.2f mm" % (m, plugs["litzen"].common(display[m]).Volume, m, p["rueckwand"].distToShape(display[m])[0]))
    for n in names:
        for m, s in dict(plugs, powerbank=b, **display).items():
            v = p[n].common(s).Volume
            if v > 0.01:
                print("  KOLLISION %s / %s: %.1f mm3" % (n, m, v))
    for i, n in enumerate(names):
        for m in names[i + 1:]:
            print("  Ueberschneidung %s / %s: %.2f mm3" % (n, m, p[n].common(p[m]).Volume))
    print("  Abstand ring / powerbank %.2f mm, ring / platine und Bauteile %.2f mm" % (plugs["ring"].distToShape(b)[0], min(
        plugs["ring"].distToShape(display[m])[0] for m in ("platine", "bauteile"))))
    print("  Magnete: Abstand zueinander %.2f mm, zur Platine und Bauteilen %.2f mm, Volumen der Wand um die Tasche im Buegel %.0f mm3" % (
        make_magnets().Solids[0].distToShape(make_magnets().Solids[1])[0], min(make_magnets().distToShape(display[m])[0] for m in ("platine", "bauteile")),
        p["buegel"].common(cyl(MAGNET[0] + 2.4, *MAGNETS[0], BACK - 0.4 - LID - MAGNET[1], BACK)).Volume))
    print("  Rueckwand: Pause vor der Lage, die ueber %.1f mm beginnt, Abstand zu Platine und Bauteilen %.2f mm" % (0.8 + MAGNET[1], min(cyl(MAGNET[0] + 2.8, *MAGNETS[0], BACK, BACK + 0.8 + MAGNET[1] + LID).distToShape(display[m])[0] for m in ("platine", "bauteile"))))
    print("  Buegel: Pause vor der Lage, die ueber %.1f mm beginnt" % (BACK - 0.4 - LID - PACK))
    for n, feet in (("buegel_akzent", STAND_FEET), ("schacht_akzent", FEET)):
        print("  Abstand %s / Gummifuesse %.2f mm" % (n, min(p[n].distToShape(cyl(g.FEET_D, u, v, PACK, PACK + g.FEET_T))[0] for u, v in feet)))
    for n, feet in (("buegel", STAND_FEET), ("schacht", FEET)):     # 0,5 mm Rand muss rundum stehen
        for u, v in feet:
            rim = cyl(g.FEET_D + 1.0, u, v, PACK + 0.01, PACK + g.FEET_T).cut(cyl(g.FEET_D + 0.02, u, v, PACK - 1, PACK + 2))
            print("  Mulde %s u %.0f: Rand zu %.1f %% geschlossen" % (n, u, 100 * sum(p[k].common(rim).Volume for k in (n, n + "_akzent")) / rim.Volume))
    print("  Abstand schacht / stecker_a %.2f mm" % p["schacht"].distToShape(plugs["stecker_a"])[0])
    print("  Abstand schacht / powerbank %.2f mm" % p["schacht"].distToShape(b)[0])
    for t in (0, 10, 20, 30, 40, 50, 60, 62):
        q = g.turn(p["buegel"], t)
        v = sum(q.common(x).Volume for x in (p["front"], p["rueckwand"], p["schacht"], b))
        if v > 0.01:
            print("  Buegel stoesst bei %d Grad an: %.2f mm3" % (t, v))
    q = g.turn(p["buegel"], g.OPEN + 3)
    print("  Anschlag: Abstand %.2f mm, weiter offen (+3) Ueberschneidung %.1f mm3, Tablet %.0f Grad geneigt"
          % (g.turn(p["buegel"], g.OPEN).distToShape(p["schacht"])[0], q.common(p["schacht"]).Volume, g.table()[2]))
    for n, s in p.items():
        q = printable(n, s)
        x = q.BoundBox
        print("%s: gueltig %s, Koerper %d, %.1f x %.1f x %.1f mm, z ab %.2f, %.1f cm3, Ueberhang %s"
              % (n, s.isValid(), len(s.Solids), x.XLength, x.YLength, x.ZLength, x.ZMin, s.Volume / 1000, g.steep(q)))


def build():
    p = dict(g.make_front(), rueckwand=make_back(), **make_bay(), **make_stand())
    # Buegel ohne Akzent fuer Drucker mit nur einer Farbe, die Vertiefungen sind gefuellt
    plain = {"buegel_einfarbig": fuse(p["buegel"], *p["buegel_akzent"].Solids).removeSplitter()}
    os.makedirs(OUT, exist_ok=True)
    for n, s in dict(p, **plain).items():
        if n.startswith("front"):      # Front wie bei der Variante mit Akku
            continue
        q = printable(n, s)
        g.export_stl(q, os.path.join(OUT, n + ".stl"))
        q.exportStep(os.path.join(OUT, n + ".step"))
    preview = os.environ.get("TABLET_VORSCHAU")
    if preview:
        for n, s in dict(p, powerbank=bank(), ring=make_ring(), magnete=make_magnets(), litzen=g.make_led_wires(), **make_plugs(), **g.make_display()).items():
            g.export_stl(s, os.path.join(preview, n + ".stl"))
    checks(dict(p, **plain))


build()
