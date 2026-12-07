# Halter fuer den USB-Hub Acer ODK350 (4 x USB-A, festes Kabel). Drei Lochbilder,
# alle versenkt, damit die Koepfe unter dem Hub nicht vorstehen:
#   - Platte (z. B. MDF-Rueckwand des BLV-Cube): zwei Senkkopf-Holzschrauben
#     3,5 x 10 mm auf der Mittellinie
#   - Profil 2020 oder 3030 senkrecht: zwei M5-Linsenkopfschrauben (ISO 7380) in
#     Senkbohrungen auf der Mittellinie, 30 mm Abstand, in Hammermuttern
#   - Profil waagerecht: zwei M5-Linsenkopfschrauben nebeneinander in der Mitte
#   Laenge M5: 6 mm bei 2020 (Nut 6,1 mm tief), 8 mm bei 3030.
#   - Neben einem 3030-Profil: ueber die Versatzschiene (siehe unten, eigener Export).
#
#   - Der Hub liegt flach auf der Grundplatte, das Kabel zeigt nach unten, der
#     Stromanschluss nach oben. Die Buchsen zeigen wahlweise nach links (Logo vorn)
#     oder nach rechts (Hub umgedreht, Logo zur Wand): Der Halter ist symmetrisch.
#   - Er wird von oben zwischen die Schienen geschoben und steht unten auf einem
#     Anschlag. Die Lippen der Schienen halten ihn an der Platte. Zum Herausnehmen
#     einfach nach oben ziehen, kein Werkzeug.
#   - Die Schienen sind auf beiden Seiten dort unterbrochen, wo die Stecker sitzen;
#     ein Fenster laesst die LED sehen.
#   - Das Kabel laeuft durch einen Schlitz im Anschlag und wird darunter in einen
#     Clip gedrueckt (Zugentlastung).
#   - Alle Schrauben sitzen unter dem Hub. Erst den Halter anschrauben, dann den Hub
#     einschieben.
#
# Ausfuehren in FreeCAD (Python-Konsole):
#   p = "/pfad/zu/cad/usb_hub_halter.py"; exec(open(p).read(), {"__file__": p, "__name__": "__main__"})
# oder ohne Oberflaeche:
#   /Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd cad/usb_hub_halter.py
#
# Koordinaten (mm): x nach rechts, y von der Wand weg, z nach oben.
# y = 0 ist die Vorderseite der Grundplatte (dort liegt der Hub auf), x = 0 die
# linke Kante der Tasche, z = 0 die Unterkante des Hubs (Anschlag).
# Gedruckt wird mit der Wandseite auf dem Druckbett, ohne Stuetzen.

import math
import os

import FreeCAD as App
import Part
from FreeCAD import Vector as V

# ------------------------------------------------------------------ Hub (gemessen)
HUB_L, HUB_W, HUB_T = 106.0, 31.0, 10.0   # Laenge, Breite, Dicke
PORT_FIRST = 14.63    # Stromanschluss-Ende bis zur ersten Buchse (gemessen)
PORT_LAST = 22.09     # Kabelende bis zur letzten Buchse (gemessen)
PORT_W, PORT_H = 12.5, 5.0                # Buchsenoeffnung
PLUG_W, PLUG_T, PLUG_L = 16.0, 8.0, 35.0  # Umspritzung eines USB-A-Steckers
LED_Z = 9.8           # LED auf der Buchsenseite, ab Kabelende (gemessen)
LED_TOP = 4.0         # LED unter der Logo-Seite (gemessen); Buchsen links: Logo vorn
CABLE_D = 4.4         # USB-Kabel (gemessen)
BOOT_D, BOOT_L = 6.5, 4.0                 # Knickschutz am Hub
POWER = (11.0, 6.0, 14.0)                 # Stromstecker oben: Breite, Dicke, Laenge

# ------------------------------------------------------------------ Halter
FIT = 0.3             # Spiel seitlich und vor dem Hub
PLATE = 4.5           # Grundplatte, traegt die Linsenkoepfe (Holzschraube 10 mm -> 5,8 mm im MDF)
RAIL = 2.4            # Schienenwand
LIP = 2.5             # Lippe greift so weit ueber die Vorderseite des Hubs
LIP_T = 1.2           # Lippe, Dicke ueber der Schraege
RAIL_GAP = 1.5        # Abstand der Schienenstuecke zu den Steckern
LED_WIN = 3.0         # Fenster fuer die LED: Langloch ueber beide Lagen der LED
STOP = 3.0            # Anschlag unter dem Hub
SLOT = 7.5            # Schlitz fuer den Knickschutz im Anschlag
CLIP_Z = -14.0        # Mitte des Kabelclips
CLIP_LEN = 6.0
CLIP_WALL = 1.8
CLIP_OPEN = CABLE_D - 0.6   # Oeffnung des Clips (Kabel wird eingedrueckt)
SINK = 0.3            # Senkkoepfe so weit unter der Oberflaeche
WOOD_D = 3.5          # Holzschraube (MESSEN)
WOOD_HOLE = 4.0
WOOD_HEAD = 7.0       # Senkkopf 90 Grad
WOOD_Z = (25.0, 85.0)
BOLT_HOLE = 5.5       # M5 (wie die Halter in lcd_gehaeuse.py, Hammermutter M5)
BOLT_HEAD = 10.2      # Senkbohrung fuer Linsenkopf ISO 7380 (Kopf 9,5 mm)
BOLT_HEAD_H = 2.75    # Kopfhoehe
BOLT_V_Z = (40.0, 70.0)   # senkrechtes Profil: Mittellinie
BOLT_H_Z = 55.0           # waagerechtes Profil: zwei Loecher nebeneinander
BOLT_H_DX = 18.0
PROFILE_SLOT_DEPTH = {"2020": 6.1, "3030": 9.0}
MDF = 10.0

EXPORT_DIR = (os.path.join(os.path.dirname(os.path.abspath(__file__)), "usb_hub")
              if "__file__" in globals() else None)

# ------------------------------------------------------------------ abgeleitet
W = HUB_W + 2 * FIT                     # Tasche
CX = W / 2                              # Mitte, Kabel und Schrauben
CY = HUB_T / 2                          # Kabel mitten in der Dicke
T = HUB_T + FIT                         # Unterkante der Lippen
TOP_Y = T + LIP + LIP_T
CLIP_R = CABLE_D / 2 + 0.1
CLIP_MARGIN = 1.5     # Zunge unter dem Clip: Rand um den Ring
CORNER = 3.0          # Radius der Aussenecken (Umriss, senkrecht zur Wand)
POCKET = 2.0          # Taschen in der Vorderseite der Grundplatte (Material sparen)
POCKET_RIM = 3.0      # Rand um die Taschen; der Hub liegt auf Rand, Rippen und Augen
BOSS = 1.5            # Auge um jede Senkung
RIB = 3.0             # Rippe auf der Mittellinie und quer durch das waagerechte Lochpaar
Z_BOT = CLIP_Z - CLIP_LEN / 2 - CLIP_MARGIN
PORT_PITCH = (HUB_L - PORT_FIRST - PORT_LAST - PORT_W) / 3
_PLUG_C = [HUB_L - (PORT_FIRST + i * PORT_PITCH) - PORT_W / 2 for i in range(4)]
RAIL_LOW = min(_PLUG_C) - PLUG_W / 2 - RAIL_GAP          # Schienen unten (Kabelende), mit LED-Fenster
RAIL_TOP = HUB_L - max(_PLUG_C) - PLUG_W / 2 - RAIL_GAP  # Schienen oben (Stromende)
assert LED_Z + LED_WIN / 2 + 1.0 < RAIL_LOW


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def cyl(r, p, d, h):
    return Part.makeCylinder(r, h, p, d)


def prism(pts, z0, z1):
    """Vieleck in der xy-Ebene, von z0 bis z1."""
    f = Part.Face(Part.makePolygon([V(x, y, z0) for x, y in pts] + [V(pts[0][0], pts[0][1], z0)]))
    return f.extrude(V(0, 0, z1 - z0))


def fuse(shapes):
    result = shapes[0]
    for s in shapes[1:]:
        result = result.fuse(s)
    return result.removeSplitter()


def rail(side, z0, z1):
    """Schienenwand mit Lippe; side -1 links, +1 rechts. Unter der Lippe 45 Grad."""
    if side > 0:
        xw, xo, xi = W, W + RAIL, W - LIP
    else:
        xw, xo, xi = 0.0, -RAIL, LIP
    wall = box(min(xw, xo), max(xw, xo), 0, T, z0, z1)
    lip = prism([(xo, T), (xw, T), (xi, T + LIP), (xi, TOP_Y), (xo, TOP_Y)], z0, z1)
    return wall.fuse(lip)


def port_z(i):
    """Buchse i (0 = am Stromende): z-Bereich der Oeffnung."""
    d0 = PORT_FIRST + i * PORT_PITCH
    return HUB_L - d0 - PORT_W, HUB_L - d0


def make_holder():
    parts = [box(-RAIL, W + RAIL, -PLATE, 0, -STOP, HUB_L), clip_tongue(),
             rail(1, 0, RAIL_LOW), rail(1, HUB_L - RAIL_TOP, HUB_L),
             rail(-1, 0, RAIL_LOW), rail(-1, HUB_L - RAIL_TOP, HUB_L),
             box(-RAIL, W + RAIL, 0, T, -STOP, 0)]
    # Kabelclip: Sockel und Ring, vorne offen
    z0 = CLIP_Z - CLIP_LEN / 2
    ro = CLIP_R + CLIP_WALL
    parts.append(box(CX - ro, CX + ro, 0, CY, z0, z0 + CLIP_LEN))
    parts.append(cyl(ro, V(CX, CY, z0), V(0, 0, 1), CLIP_LEN))
    h = fuse(parts)
    h = h.cut(cyl(CLIP_R, V(CX, CY, z0 - 1), V(0, 0, 1), CLIP_LEN + 2))
    h = h.cut(box(CX - CLIP_OPEN / 2, CX + CLIP_OPEN / 2, CY, CY + ro + 1, z0 - 1, z0 + CLIP_LEN + 1))
    h = h.cut(plate_pockets())
    # LED-Fenster in beiden Schienen
    ys = sorted((HUB_T - LED_TOP, LED_TOP))
    for y in ys:
        h = h.cut(cyl(LED_WIN / 2, V(-RAIL - 1, y, LED_Z), V(1, 0, 0), W + 2 * RAIL + 2))
    h = h.cut(box(-RAIL - 1, W + RAIL + 1, ys[0], ys[1], LED_Z - LED_WIN / 2, LED_Z + LED_WIN / 2))
    # Schlitz im Anschlag, nach vorne offen (Kabel wird von vorn eingelegt)
    h = h.cut(box(CX - SLOT / 2, CX + SLOT / 2, 0, T + 1, -STOP - 1, 0.5))
    # Senkbohrungen, Kopf 0,3 mm versenkt
    for x, z, hole, head in screw_holes():
        h = h.cut(cyl(hole / 2, V(x, -PLATE - 1, z), V(0, 1, 0), PLATE + 2))
        if head == BOLT_HEAD:       # Linsenkopf: flache Senkbohrung
            d = SINK + BOLT_HEAD_H
            h = h.cut(cyl(head / 2, V(x, -d, z), V(0, 1, 0), d + 1.0))
            continue
        sink = (head - hole) / 2    # Senkkopf 90 Grad
        h = h.cut(Part.makeCone(hole / 2, head / 2, sink, V(x, -SINK - sink, z), V(0, 1, 0)))
        h = h.cut(cyl(head / 2, V(x, -SINK, z), V(0, 1, 0), 1.0))
    return h.common(outline_mask()).removeSplitter()


def plate_pockets():
    """Taschen vorne in der Grundplatte; Rand, Rippen und Augen bleiben voll stark."""
    r = POCKET_RIM
    p = box(r, W - r, -POCKET, 0.5, r, HUB_L - r)
    p = p.cut(box(CX - RIB / 2, CX + RIB / 2, -POCKET - 1, 1, 0, HUB_L))
    p = p.cut(box(0, W, -POCKET - 1, 1, BOLT_H_Z - RIB / 2, BOLT_H_Z + RIB / 2))
    for x, z, _, head in screw_holes():
        p = p.cut(cyl(head / 2 + BOSS, V(x, -POCKET - 1, z), V(0, 1, 0), POCKET + 2))
    return p


def tongue_pts():
    """Grundplatte unter dem Anschlag: schmale Zunge fuer den Clip, 45 Grad angesetzt."""
    tw = CLIP_R + CLIP_WALL + CLIP_MARGIN
    xl, xr = CX - tw, CX + tw
    zc = -STOP - (W + RAIL - xr)
    return [(xl, Z_BOT), (xr, Z_BOT), (xr, zc), (W + RAIL, -STOP), (-RAIL, -STOP), (xl, zc)]


def xz_prism(pts, y0, y1):
    f = Part.Face(Part.makePolygon([V(x, y0, z) for x, z in pts] + [V(pts[0][0], y0, pts[0][1])]))
    return f.extrude(V(0, y1 - y0, 0))


def clip_tongue():
    return xz_prism(tongue_pts(), -PLATE, 0)


def outline_mask():
    """Umriss des ganzen Halters (konvex), Ecken mit CORNER gerundet."""
    t = tongue_pts()
    pts = [t[0], t[1], t[2], (W + RAIL, -STOP), (W + RAIL, HUB_L), (-RAIL, HUB_L), (-RAIL, -STOP), t[5]]
    m = xz_prism(pts, -PLATE - 1, TOP_Y + 1)

    def at(corners):
        out = []
        for e in m.Edges:
            a, b = e.Vertexes[0].Point, e.Vertexes[1].Point
            if abs(a.y - b.y) > 1 and any(abs(a.x - x) < 1e-6 and abs(a.z - z) < 1e-6 for x, z in corners):
                out.append(e)
        return out
    # Zunge unten: kurze Kante bis zur Schraege, deshalb kleinerer Radius
    small = min(CORNER, (t[2][1] - t[1][1]) - 1.3)
    m = m.makeFillet(small, at(t[:2]))
    return m.makeFillet(CORNER, at(pts[2:]))


def screw_holes():
    """(x, z, Loch, Kopf) fuer alle Senkbohrungen."""
    out = [(CX, z, WOOD_HOLE, WOOD_HEAD) for z in WOOD_Z]
    out += [(CX, z, BOLT_HOLE, BOLT_HEAD) for z in BOLT_V_Z]
    out += [(CX + s * BOLT_H_DX / 2, BOLT_H_Z, BOLT_HOLE, BOLT_HEAD) for s in (-1, 1)]
    return out


def hole_gaps():
    """Kleinster Abstand zwischen zwei Senkungen und zum Taschenrand."""
    hs = screw_holes()
    pair = min(math.hypot(a[0] - b[0], a[1] - b[1]) - (a[3] + b[3]) / 2
               for i, a in enumerate(hs) for b in hs[i + 1:])
    edge = min(min(x - hd / 2, W - x - hd / 2) for x, _, _, hd in hs)
    return round(pair, 1), round(edge, 1)


def bolt_depth(length):
    """So tief ragt eine M5-Linsenkopfschraube hinter der Platte ins Profil."""
    return round(length - (PLATE - SINK - BOLT_HEAD_H), 1)


def dummies(side=-1):
    """Hub mit Steckern; side -1: Buchsen links, +1: rechts (gespiegelt)."""
    d = {}
    hub = box(FIT, FIT + HUB_W, 0, HUB_T, 0, HUB_L)
    for i in range(4):
        za, zb = port_z(i)
        hub = hub.cut(box(FIT - 1, FIT + 8, CY - PORT_H / 2, CY + PORT_H / 2, za, zb))
    d["Hub"] = hub
    d["Stecker"] = fuse([box(FIT - PLUG_L, FIT, CY - PLUG_T / 2, CY + PLUG_T / 2,
                             sum(port_z(i)) / 2 - PLUG_W / 2, sum(port_z(i)) / 2 + PLUG_W / 2) for i in range(4)])
    yl = HUB_T - LED_TOP if side < 0 else LED_TOP     # rechts: Hub umgedreht, Logo zur Wand
    d["LED"] = cyl(0.5, V(FIT - RAIL - 1.0, yl, LED_Z), V(1, 0, 0), RAIL + 1.0)   # Sichtlinie durch die Schiene
    d["Knickschutz"] = cyl(BOOT_D / 2, V(CX, CY, -BOOT_L), V(0, 0, 1), BOOT_L)
    d["Kabel"] = cyl(CABLE_D / 2, V(CX, CY, -45), V(0, 0, 1), 45 - BOOT_L)
    pw, pt, pl = POWER
    d["Stromstecker"] = box(CX - pw / 2, CX + pw / 2, CY - pt / 2, CY + pt / 2, HUB_L, HUB_L + pl)
    if side > 0:
        d = {n: s.mirror(V(CX, 0, 0), V(1, 0, 0)) for n, s in d.items()}
    d["Rueckwand"] = box(-30, W + 30, -PLATE - MDF, -PLATE, Z_BOT - 30, HUB_L + 30)
    return d


# ------------------------------------------------------------------ Versatzschiene 3030
# Schiene zwischen Halter und 3030-Profil: Der Halter sitzt neben dem Profil, der
# Versatz ist ueber zwei Langloecher einstellbar.
#   - Profil senkrecht: Schiene waagerecht, Halter mit dem waagerechten Lochpaar
#     (18 mm) links oder rechts neben dem Profil (Schiene um 180 Grad drehen).
#   - Profil waagerecht: Schiene senkrecht, Halter mit dem senkrechten Lochpaar
#     (30 mm) unter dem Profil.
#   - Der Halter wird mit M5x8-Linsenkopf direkt in die Schiene geschraubt: Die
#     Loecher haben ein gedrucktes M5-Gewinde (Steigung 0,8, mit Spiel). Mit
#     BAR_THREAD = False bleibt nur das Kernloch (Schraube schneidet selbst), mit
#     BAR_NUTS = True gibt es hinten Taschen fuer M5-Sechskantmuttern. Die Schiene kommt mit M5x14-Linsenkopf in Hammermuttern
#     (oder die gedruckten Dreh-Nutensteine aus lcd_gehaeuse.py) ans Profil.
#   - Erst die Schiene ans Profil, dann den Halter an die Schiene, dann den Hub einschieben.
# Schienenkoordinaten: u laengs (u = 0 ist das gemeinsame Loch beider Lochpaare),
# v quer (Mitte 0), w durch die Dicke (w = 0 Profilseite). Gedruckt mit der
# Vorderseite (Halterseite) auf dem Druckbett, ohne Stuetzen.
BAR_T = 7.0                   # Dicke: Gewinde 6,5 mm tief (bzw. Mutter 4,3 + 2,7 davor)
BAR_W = W + 2 * RAIL          # so breit wie der Halter
BAR_NUTS = False              # True: Taschen fuer Muttern statt Gewinde
BAR_THREAD = True             # gedrucktes M5-Gewinde; False: nur Kernloch BAR_CORE
BAR_CORE = 4.2                # Kernloch M5 zum Selbstschneiden (wie NUT_CORE in lcd_gehaeuse.py)
THREAD_P = 0.8                # M5 Regelgewinde
THREAD_CLEAR = 0.15           # radiales Spiel des gedruckten Gewindes
THREAD_R_IN = 4.134 / 2 + THREAD_CLEAR    # Kerndurchmesser Mutter D1 = 4,134
THREAD_R_OUT = 5.0 / 2 + THREAD_CLEAR     # Nenndurchmesser
NUT_AF, NUT_H = 8.3, 4.3      # Tasche fuer Sechskantmutter M5 (SW 8, 4 mm hoch)
BAR_PAIR_H = (0.0, BOLT_H_DX)                          # Profil senkrecht
BAR_PAIR_V = (0.0, BOLT_V_Z[1] - BOLT_V_Z[0])          # Profil waagerecht
BAR_SLOT_V = 11.0             # Langloecher bei v = +-11: beide Schrauben in derselben Profilnut
BAR_TRAVEL = 60.0             # Verstellweg der Langloecher
P3030 = dict(size=30.0, open=8.2, lip=2.2, inner=16.5, depth=9.0)   # wie lcd_gehaeuse.py
BAR_BOLT_HEAD_D = 9.5         # Linsenkopf ISO 7380 M5
BAR_BOLT_L = 14.0             # M5 Schiene -> Profil
HOLDER_BOLT_L = 8.0           # M5 Halter -> Schiene
# Halterkante bzw. -oberkante relativ zum Loch u = 0 (in u)
A_EDGE = BOLT_H_DX / 2 + CX + RAIL           # Profil senkrecht: Halterkante zum Profil hin
B_EDGE = HUB_L - BOLT_V_Z[0]                 # Profil waagerecht: Oberkante des Halters
BAR_SLOT_U0 = A_EDGE + P3030["size"] / 2     # Profil senkrecht: Halter buendig neben dem Profil
BAR_SLOT_U1 = BAR_SLOT_U0 + BAR_TRAVEL
BAR_U0 = -(CX + RAIL - BOLT_H_DX / 2)        # buendig mit der Aussenkante des Halters
BAR_U1 = BAR_SLOT_U1 + BOLT_HOLE / 2 + 4.0
assert B_EDGE + P3030["size"] / 2 < BAR_SLOT_U1


def hex_prism(af, c, z0, z1):
    r = af / math.sqrt(3)
    pts = [(c[0] + r * math.cos(math.radians(a)), c[1] + r * math.sin(math.radians(a)))
           for a in range(0, 360, 60)]
    return prism(pts, z0, z1)


def thread_groove(u, z0, z1):
    """Gewindegang eines M5-Innengewindes (ISO, 60 Grad) als Koerper zum Abziehen.
    Breite des Gangs: P/4 Flanke frei am Kern, P/8 am Nenndurchmesser."""
    helix = Part.makeHelix(THREAD_P, z1 - z0, THREAD_R_IN)
    helix.translate(V(u, 0, z0))
    ri = THREAD_R_IN - 0.1                          # etwas ins Kernloch hinein
    wi = 0.75 * THREAD_P / 2 + 0.1 * math.tan(math.radians(30))
    wo = THREAD_P / 16
    pts = [V(u + THREAD_R_OUT, 0, z0 - wo), V(u + THREAD_R_OUT, 0, z0 + wo),
           V(u + ri, 0, z0 + wi), V(u + ri, 0, z0 - wi)]
    return Part.Wire(helix).makePipeShell([Part.makePolygon(pts + [pts[0]])], True, True)


def make_offset_bar():
    """Versatzschiene in eigenen Koordinaten (u, v, w)."""
    b = box(BAR_U0, BAR_U1, -BAR_W / 2, BAR_W / 2, 0, BAR_T)
    b = b.makeFillet(CORNER, [e for e in b.Edges
                              if abs(e.Vertexes[0].Point.z - e.Vertexes[1].Point.z) > 1])
    r = BOLT_HOLE / 2
    for v in (-BAR_SLOT_V, BAR_SLOT_V):
        b = b.cut(box(BAR_SLOT_U0, BAR_SLOT_U1, v - r, v + r, -1, BAR_T + 1))
        for u in (BAR_SLOT_U0, BAR_SLOT_U1):
            b = b.cut(cyl(r, V(u, v, -1), V(0, 0, 1), BAR_T + 2))
    holes = sorted(set(BAR_PAIR_H + BAR_PAIR_V))
    if BAR_NUTS:
        for u in holes:
            b = b.cut(cyl(BOLT_HOLE / 2, V(u, 0, -1), V(0, 0, 1), BAR_T + 2))
            b = b.cut(hex_prism(NUT_AF, (u, 0), -1, NUT_H))      # Mutter von hinten
        return b.removeSplitter()
    if not BAR_THREAD:
        for u in holes:
            b = b.cut(cyl(BAR_CORE / 2, V(u, 0, -1), V(0, 0, 1), BAR_T + 2))
        return b.removeSplitter()
    # Gewinde zuletzt und ohne removeSplitter (das haengt an den Schraubenflaechen);
    # Kernloch, Gang und Fase erst vereinigen, dann abziehen (Gang allein nach dem
    # Kernloch abzuziehen schlaegt in OCC still fehl)
    b = b.removeSplitter()
    c = THREAD_R_OUT + 0.3 - THREAD_R_IN           # Fase am Eingang (Halterseite)
    for u in holes:
        tool = cyl(THREAD_R_IN, V(u, 0, -1), V(0, 0, 1), BAR_T + 2).fuse(thread_groove(u, -1.0, BAR_T + 1.0))
        tool = tool.fuse(Part.makeCone(THREAD_R_IN, THREAD_R_OUT + 0.3, c, V(u, 0, BAR_T - c), V(0, 0, 1)))
        b = b.cut(tool)
    return b



def thread_probe(bar, u=0.0):
    """Punkte auf dem Gewindezahn einer M5-Schraube (r 2,3 und 2,45): in Phase
    muessen alle frei sein, um eine halbe Steigung versetzt alle im Material."""
    out = []
    for dz in (0.0, THREAD_P / 2):
        hits = n = 0
        for k in range(int(BAR_T / THREAD_P * 24)):
            a, z = math.radians(k * 15), -1.0 + THREAD_P * k / 24 + dz
            if z < 0.6 or z > BAR_T - 1.2:          # Enden und Fase auslassen
                continue
            for r in (2.3, 2.45):
                n += 1
                hits += bar.isInside(V(u + r * math.cos(a), r * math.sin(a), z), 1e-6, False)
        out.append("%d/%d" % (hits, n))
    return tuple(out)

def bar_matrix(case):
    """Schiene -> Halterkoordinaten. 'A': Profil senkrecht, 'B': Profil waagerecht."""
    y0 = -PLATE - BAR_T
    if case == "A":     # u -> x, v -> -z, w -> y
        return App.Matrix(1, 0, 0, CX - BOLT_H_DX / 2, 0, 0, 1, y0, 0, -1, 0, BOLT_H_Z, 0, 0, 0, 1)
    return App.Matrix(0, 1, 0, CX, 0, 0, 1, y0, 1, 0, 0, BOLT_V_Z[0], 0, 0, 0, 1)  # u -> z, v -> x


def placed(shape, m):
    s = shape.copy()
    s.transformShape(m)
    return s


def profile_3030(u_p, length=260.0):
    """3030-Profil (Platzhalter) mit Nut zur Schiene, Mitte bei u_p, quer zur Schiene."""
    p, half = P3030["size"], P3030["size"] / 2
    prof = box(u_p - half, u_p + half, -length / 2, length / 2, -p, 0)
    for hw, d0, d1 in ((P3030["open"] / 2, -0.01, P3030["lip"] + 0.01),
                       (P3030["inner"] / 2, P3030["lip"], P3030["depth"])):
        prof = prof.cut(box(u_p - hw, u_p + hw, -length, length, -d1, -d0))
    return prof


def bar_bolts(u_p):
    """M5-Linsenkoepfe Schiene -> Profil, in der Nut des Profils."""
    out = []
    for v in (-BAR_SLOT_V, BAR_SLOT_V):
        out.append(cyl(BAR_BOLT_HEAD_D / 2, V(u_p, v, BAR_T), V(0, 0, 1), BOLT_HEAD_H))
        out.append(cyl(2.5, V(u_p, v, BAR_T - BAR_BOLT_L), V(0, 0, 1), BAR_BOLT_L))
    return fuse(out)


def holder_bolts(case):
    """M5x8-Linsenkoepfe Halter -> Schiene (und Muttern), in Schienenkoordinaten.
    Ohne Muttern steht der Schaft fuer den Kern des geschnittenen Gewindes."""
    bolts, nuts = [], []
    w_head = BAR_T + PLATE - SINK - BOLT_HEAD_H     # Boden der Senkbohrung im Halter
    shank = 2.5 if BAR_NUTS else min(BAR_CORE / 2, THREAD_R_IN) - 0.05   # Gewindekern
    for u in (BAR_PAIR_H if case == "A" else BAR_PAIR_V):
        bolts.append(cyl(BAR_BOLT_HEAD_D / 2, V(u, 0, w_head), V(0, 0, 1), BOLT_HEAD_H))
        bolts.append(cyl(shank, V(u, 0, w_head - HOLDER_BOLT_L), V(0, 0, 1), HOLDER_BOLT_L))
        if BAR_NUTS:
            n = hex_prism(8.0, (u, 0), 0.15, 4.15)
            nuts.append(n.cut(cyl(2.5, V(u, 0, -1), V(0, 0, 1), 7)))
    return fuse(bolts), (fuse(nuts) if nuts else None)


def offset_assembly(case, u_p, side=-1, holder=None, bar=None):
    """Halter, Hub, Schiene, Profil und Schrauben in Halterkoordinaten."""
    m = bar_matrix(case)
    bolts, nuts = holder_bolts(case)
    d = {"USB_Hub_Halter": holder or make_holder(), "Versatzschiene": placed(bar or make_offset_bar(), m),
         "Profil_3030": placed(profile_3030(u_p), m), "Profilschrauben": placed(bar_bolts(u_p), m),
         "Halterschrauben": placed(bolts, m)}
    if nuts:
        d["Muttern"] = placed(nuts, m)
    hub = dummies(side)
    hub.pop("Rueckwand")
    d.update(hub)
    return d


def offset_checks():
    """Kollisionen fuer beide Lagen, an beiden Enden der Langloecher, Buchsen links/rechts."""
    out = {}
    holder, bar = make_holder(), make_offset_bar()
    b_min = B_EDGE + P3030["size"] / 2
    for case, ups in (("A", (BAR_SLOT_U0, BAR_SLOT_U1)), ("B", (b_min, BAR_SLOT_U1))):
        for u_p in ups:
            for side in (-1, 1):
                found = collisions(offset_assembly(case, u_p, side, holder, bar))
                if found:
                    out["%s u=%.1f %s" % (case, u_p, "rechts" if side > 0 else "links")] = found
    return out


COLORS = {"USB_Hub_Halter": (0.85, 0.45, 0.10), "Hub": (0.10, 0.10, 0.10), "Stecker": (0.20, 0.20, 0.22),
          "LED": (0.20, 0.40, 0.90), "Knickschutz": (0.10, 0.10, 0.10), "Kabel": (0.10, 0.10, 0.10),
          "Stromstecker": (0.15, 0.15, 0.15), "Rueckwand": (0.75, 0.60, 0.40),
          "Versatzschiene": (0.95, 0.60, 0.15), "Profil_3030": (0.75, 0.75, 0.78),
          "Profilschrauben": (0.30, 0.30, 0.32), "Halterschrauben": (0.30, 0.30, 0.32),
          "Muttern": (0.55, 0.55, 0.58)}
SKIP = [{"Hub", "LED"}, {"Hub", "Stecker"}, {"Hub", "Knickschutz"}, {"Knickschutz", "Kabel"},
        {"Hub", "Stromstecker"}]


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


def insert_sweep(holder, hub, boot, steps=60, step=2.0):
    """Hub samt Knickschutz nach oben herausziehen: groesste Ueberschneidung."""
    worst = 0.0
    for i in range(1, steps + 1):
        for m in (hub, boot):
            mm = m.copy()
            mm.translate(V(0, 0, i * step))
            if mm.BoundBox.intersect(holder.BoundBox):
                worst = max(worst, mm.common(holder).Volume)
    return round(worst, 2)


def print_oriented(shape):
    s = shape.copy()
    s.rotate(V(0, 0, 0), V(1, 0, 0), 90)       # Wandseite auf das Druckbett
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


def build(export=True):
    name = "usb_hub_halter"
    if name in App.listDocuments():
        App.closeDocument(name)
    doc = App.newDocument(name)
    holder = make_holder()
    dm = dummies()
    objs = {}
    for n, s in [("USB_Hub_Halter", holder)] + list(dm.items()):
        o = doc.addObject("Part::Feature", n)
        o.Shape = s
        if App.GuiUp:
            o.ViewObject.ShapeColor = COLORS.get(n, (0.10, 0.10, 0.10))
            if n == "Rueckwand":
                o.ViewObject.Transparency = 70
        objs[n] = o
    doc.recompute()
    allb = {"USB_Hub_Halter": holder}
    allb.update(dm)
    p = print_oriented(holder)
    pb = p.optimalBoundingBox()
    report = {
        "kollisionen": collisions(allb),
        "kollisionen_rechts": collisions(dict({"USB_Hub_Halter": holder}, **dummies(1))),
        "schienen_unten_oben": (round(RAIL_LOW, 1), round(RAIL_TOP, 1)),
        "buchsen_abstand": round(PORT_PITCH, 2),
        "einschieben": insert_sweep(holder, dm["Hub"], dm["Knickschutz"]),
        "ueberhaenge": overhangs(p),
        "solid_ok": (len(holder.Solids), holder.isValid()),
        "volumen_cm3": round(holder.Volume / 1000, 1),
        "platte_in_taschen": round(PLATE - POCKET, 1),
        "druckmasse": (round(pb.XLength, 1), round(pb.YLength, 1), round(pb.ZLength, 1)),
        "holz_im_mdf": round(10.0 - (PLATE - SINK), 1),
        "m5_ins_profil": {"2020 M5x6": (bolt_depth(6), PROFILE_SLOT_DEPTH["2020"]),
                          "2020 M5x8": (bolt_depth(8), PROFILE_SLOT_DEPTH["2020"]),
                          "3030 M5x8": (bolt_depth(8), PROFILE_SLOT_DEPTH["3030"]),
                          "3030 M5x10": (bolt_depth(10), PROFILE_SLOT_DEPTH["3030"])},
        "unter_senkbohrung": round(PLATE - SINK - BOLT_HEAD_H, 2),
        "senkungen_abstand_rand": hole_gaps(),
    }
    if export and EXPORT_DIR:
        import Import
        import MeshPart
        os.makedirs(EXPORT_DIR, exist_ok=True)
        doc.saveAs(os.path.join(EXPORT_DIR, "usb_hub_halter.FCStd"))
        Import.export([objs[n] for n in objs if n != "Rueckwand"],
                      os.path.join(EXPORT_DIR, "usb_hub_halter_mit_hub.step"))
        p.exportStep(os.path.join(EXPORT_DIR, "usb_hub_halter.step"))
        MeshPart.meshFromShape(Shape=p, LinearDeflection=0.02, AngularDeflection=0.1,
                               Relative=False).write(os.path.join(EXPORT_DIR, "usb_hub_halter.stl"))
    return doc, report


def build_offset(export=True):
    """Versatzschiene: Druckteil und Zusammenbau beider Lagen (Profil waagerecht daneben)."""
    name = "usb_hub_versatz_3030"
    if name in App.listDocuments():
        App.closeDocument(name)
    doc = App.newDocument(name)
    bar = make_offset_bar()
    objs = []
    shift = {"A": V(0, 0, 0), "B": V(-(BAR_U1 + 60), 0, 0)}
    for case, u_p in (("A", BAR_SLOT_U0 + BAR_TRAVEL / 2), ("B", BAR_SLOT_U1)):
        for n, s in offset_assembly(case, u_p).items():
            s = s.copy()
            s.translate(shift[case])
            o = doc.addObject("Part::Feature", "%s_%s" % (n, case))
            o.Shape = s
            if App.GuiUp:
                o.ViewObject.ShapeColor = COLORS.get(n, (0.10, 0.10, 0.10))
            objs.append(o)
    doc.recompute()
    p = bar.copy()
    p.rotate(V(0, 0, 0), V(1, 0, 0), 180)          # Vorderseite auf das Druckbett
    bb = p.optimalBoundingBox()
    p.translate(V(-bb.XMin, -bb.YMin, -bb.ZMin))
    pb = p.optimalBoundingBox()
    report = {
        "kollisionen": offset_checks(),
        "solid_ok": (len(bar.Solids), bar.isValid()),
        "ueberhaenge": overhangs(p),
        "volumen_cm3": round(bar.Volume / 1000, 1),
        "druckmasse": (round(pb.XLength, 1), round(pb.YLength, 1), round(pb.ZLength, 1)),
        "versatz_senkrecht": (0.0, round(BAR_TRAVEL, 1)),
        "versatz_waagerecht": (0.0, round(BAR_SLOT_U1 - B_EDGE - P3030["size"] / 2, 1)),
        "gewinde_frei_versetzt": thread_probe(bar) if BAR_THREAD and not BAR_NUTS else None,
        "m5x8_gewinde": round(HOLDER_BOLT_L - (PLATE - SINK - BOLT_HEAD_H)
                              - ((BAR_T - NUT_H) if BAR_NUTS else 0.0), 2),
        "m5x8_spitze_vor_rueckseite": round(BAR_T - (HOLDER_BOLT_L - (PLATE - SINK - BOLT_HEAD_H)), 2),
        "m5x14_ins_profil": (round(BAR_BOLT_L - BAR_T, 1), P3030["depth"]),
    }
    if export and EXPORT_DIR:
        import Import
        import MeshPart
        os.makedirs(EXPORT_DIR, exist_ok=True)
        doc.saveAs(os.path.join(EXPORT_DIR, name + ".FCStd"))
        Import.export(objs, os.path.join(EXPORT_DIR, name + "_montage.step"))
        p.exportStep(os.path.join(EXPORT_DIR, name + ".step"))
        MeshPart.meshFromShape(Shape=p, LinearDeflection=0.02, AngularDeflection=0.1,
                               Relative=False).write(os.path.join(EXPORT_DIR, name + ".stl"))
    return doc, report


if __name__ in ("__main__", "builtins") or not App.GuiUp:
    _doc, _report = build(export=True)
    print(_report)
    _doc2, _report2 = build_offset(export=True)
    print(_report2)
