"""Building parts: faces with windows, walls with openings, roofs, shopfronts, plants and street furniture.

Only the faces at maximum x (towards the lower left) and maximum y (towards the lower right) are visible.
"""
import numpy as np
from .rt import ZS
from .materials import *

TRIM = flat((222, 212, 190), 0.03)
WHITE = flat((228, 226, 218), 0.03)
FRAME = flat((226, 222, 210), 0.02)
DARK = flat((60, 62, 68), 0.05)
STONE = ashlar((182, 172, 154), 1.6, 2.4)
CONCRETE = ashlar((168, 168, 164), 4.0, 4.0, 0.04)
METAL = flat((170, 176, 180), 0.04, 0.5)
ROOFING = speckle((82, 82, 86), 0.12, 0.5)
WOOD = flat((130, 92, 56), 0.15, 0.5)
STEEL = flat((124, 128, 134), 0.1, 0.5)
GLASS = Glass()
SHOPGLASS = Glass((58, 68, 80), (178, 196, 204), 0.7)

class Face:
    """A visible wall plane: axis 'x' is the plane x = c, axis 'y' is y = c. u runs along the wall."""
    def __init__(self, sc, axis, c): self.sc, self.axis, self.c = sc, axis, c

    def pt(self, u, out, z): return [self.c + out, u, z] if self.axis == 'x' else [u, self.c + out, z]

    def slab(self, u0, u1, z0, z1, depth, mat, back=0.3):
        if self.axis == 'x': return self.sc.box(self.c - back, self.c + depth, u0, u1, z0, z1, mat)
        return self.sc.box(u0, u1, self.c - back, self.c + depth, z0, z1, mat)

    def shape(self, pts, depth, mat, back=0.2):
        """Extrude a convex outline [(u, z), ...]."""
        return self.sc.hull([self.pt(u, o, z) for o in (-back, depth) for u, z in pts], mat)

    def window(self, u, z, w, h, frame=FRAME, glass=GLASS, sill=None, lintel=None, mullion=True, transom=False, fw=0.22):
        u0, u1 = u - w / 2, u + w / 2
        self.slab(u0, u1, z, z + h, 0.05, glass)
        self.slab(u0 - fw, u0, z, z + h, 0.16, frame); self.slab(u1, u1 + fw, z, z + h, 0.16, frame)
        self.slab(u0 - fw, u1 + fw, z + h, z + h + fw * 2, 0.16, frame)
        self.slab(u0 - fw, u1 + fw, z - fw * 1.6, z, 0.16, frame)
        if mullion and w > 1.0: self.slab(u - 0.08, u + 0.08, z, z + h, 0.1, frame)
        if transom: self.slab(u0, u1, z + h * 0.62, z + h * 0.62 + 0.28, 0.1, frame)
        if sill is not None: self.slab(u0 - fw * 1.8, u1 + fw * 1.8, z - fw * 3.4, z - fw * 1.4, 0.4, sill)
        if lintel is not None: self.slab(u0 - fw * 1.6, u1 + fw * 1.6, z + h + fw * 1.6, z + h + fw * 4.2, 0.28, lintel)

    def door(self, u, w=1.5, h=5.6, mat=flat((60, 84, 92), 0.06), frame=FRAME, canopy=None, z=0):
        self.slab(u - w / 2 - 0.25, u + w / 2 + 0.25, z, z + h + 0.6, 0.14, frame)
        self.slab(u - w / 2, u + w / 2, z, z + h, 0.22, mat)
        self.slab(u - w / 2 + 0.2, u + w / 2 - 0.2, z + h * 0.55, z + h - 0.5, 0.26, GLASS)
        if canopy is not None:
            self.shape([(u - w, z + h + 0.8), (u + w, z + h + 0.8), (u + w, z + h + 1.5), (u - w, z + h + 1.5)], 1.1, canopy)

    def arch_window(self, u, z, w, h, frame=TRIM, glass=Glass((34, 48, 104), (130, 166, 224)), lead=DARK):
        """A pointed church window."""
        for grow, depth, mat in ((0.25, 0.14, frame), (0.0, 0.2, glass)):
            ww = w + grow * 2
            self.slab(u - ww / 2, u + ww / 2, z, z + h, depth, mat)
            self.shape([(u - ww / 2, z + h), (u + ww / 2, z + h), (u, z + h + ww * 1.5),
                        (u - ww * 0.33, z + h + ww), (u + ww * 0.33, z + h + ww)], depth, mat)
        self.slab(u - 0.08, u + 0.08, z, z + h + w, 0.25, lead)
        self.slab(u - w / 2 - 0.4, u + w / 2 + 0.4, z - 0.8, z, 0.4, frame)

def wall_with_openings(face, u0, u1, z0, z1, openings, mat, thick=0.5):
    """A real wall with holes, for construction stages. openings: [(ua, ub, za, zb)].

    The wall lies just behind the face plane, so it can be used for back walls too.
    """
    zs = sorted({z0, z1, *[min(max(z, z0), z1) for o in openings for z in o[2:]]})
    for a, b in zip(zs, zs[1:]):
        cuts = sorted((o[0], o[1]) for o in openings if o[2] < b - 1e-6 and o[3] > a + 1e-6)
        u = u0
        for ua, ub in cuts + [(u1, u1)]:
            if ua > u: face.slab(u, min(ua, u1), a, b, 0.0, mat, back=thick)
            u = max(u, ub)

# ---------------- roofs ----------------
def gable_roof(sc, x0, x1, y0, y1, z0, z1, axis, roof, wall, over=0.45, th=0.9, barge=None, ridge=None):
    """Pitched roof with its ridge along `axis`. barge colours the boards on the visible gable end."""
    if axis == 'y':
        m = (x0 + x1) / 2
        sc.hull([[x, y, z] for y in (y0, y1) for x, z in ((x0, z0), (x1, z0), (m, z1))], wall)
        sl = (z1 - z0) / (m - x0)
        for ex, sg in ((x0, -1), (x1, 1)):
            e = ex + sg * over; ez = z0 - over * sl
            sc.hull([[x, y, z] for y in (y0 - over, y1 + over) for x, z in ((e, ez), (e, ez + th), (m, z1), (m, z1 + th))], roof)
            if barge is not None:
                sc.hull([[x, y, z] for y in (y1 + over - 0.05, y1 + over + 0.2)
                         for x, z in ((e, ez - 0.3), (e, ez + th + 0.1), (m, z1 - 0.3), (m, z1 + th + 0.1))], barge)
        if ridge is not None: sc.box(m - 0.22, m + 0.22, y0 - over, y1 + over, z1 + th - 0.4, z1 + th + 0.4, ridge)
    else:
        m = (y0 + y1) / 2
        sc.hull([[x, y, z] for x in (x0, x1) for y, z in ((y0, z0), (y1, z0), (m, z1))], wall)
        sl = (z1 - z0) / (m - y0)
        for ey, sg in ((y0, -1), (y1, 1)):
            e = ey + sg * over; ez = z0 - over * sl
            sc.hull([[x, y, z] for x in (x0 - over, x1 + over) for y, z in ((e, ez), (e, ez + th), (m, z1), (m, z1 + th))], roof)
            if barge is not None:
                sc.hull([[x, y, z] for x in (x1 + over - 0.05, x1 + over + 0.2)
                         for y, z in ((e, ez - 0.3), (e, ez + th + 0.1), (m, z1 - 0.3), (m, z1 + th + 0.1))], barge)
        if ridge is not None: sc.box(x0 - over, x1 + over, m - 0.22, m + 0.22, z1 + th - 0.4, z1 + th + 0.4, ridge)

def hip_roof(sc, x0, x1, y0, y1, z0, z1, roof, over=0.4):
    a = (x0 - over, x1 + over, y0 - over, y1 + over)
    lx, ly = a[1] - a[0], a[3] - a[2]
    if lx >= ly: b = (a[0] + ly / 2, a[1] - ly / 2 + 0.01, (a[2] + a[3]) / 2 - 0.05, (a[2] + a[3]) / 2 + 0.05)
    else: b = ((a[0] + a[1]) / 2 - 0.05, (a[0] + a[1]) / 2 + 0.05, a[2] + lx / 2, a[3] - lx / 2 + 0.01)
    sc.frustum(a, z0, b, z1, roof)

def flat_roof(sc, x0, x1, y0, y1, z, wall=CONCRETE, cap=TRIM, roof=ROOFING, parapet=1.2, pw=0.5):
    sc.box(x0, x1, y0, y1, z, z + 0.25, roof)
    if parapet <= 0: return
    for r in ((x0, x1, y0, y0 + pw), (x0, x0 + pw, y0, y1), (x1 - pw, x1, y0, y1), (x0, x1, y1 - pw, y1)):
        sc.box(*r, z, z + parapet, wall)
        sc.box(r[0] - 0.08, r[1] + 0.08, r[2] - 0.08, r[3] + 0.08, z + parapet, z + parapet + 0.55, cap)

def mansard_roof(sc, x0, x1, y0, y1, z0, z1, roof, inset=1.2, cap=TRIM, top=ROOFING):
    b = (x0 + inset, x1 - inset, y0 + inset, y1 - inset)
    sc.frustum((x0, x1, y0, y1), z0, b, z1, roof)
    sc.box(b[0] - 0.25, b[1] + 0.25, b[2] - 0.25, b[3] + 0.25, z1 - 0.2, z1 + 0.5, cap)
    sc.box(b[0] + 0.2, b[1] - 0.2, b[2] + 0.2, b[3] - 0.2, z1 + 0.5, z1 + 0.65, top)

def dormer(sc, axis, u, c, z, w=1.7, h=3.0, wall=TRIM, roof=DARK):
    """A dormer window on a roof; c is the plane of its front."""
    if axis == 'y':
        sc.box(u - w / 2, u + w / 2, c - 1.8, c, z, z + h, wall)
        gable_roof(sc, u - w / 2, u + w / 2, c - 2.0, c, z + h, z + h + 1.4, 'y', roof, wall, over=0.2, th=0.5)
    else:
        sc.box(c - 1.8, c, u - w / 2, u + w / 2, z, z + h, wall)
        gable_roof(sc, c - 2.0, c, u - w / 2, u + w / 2, z + h, z + h + 1.4, 'x', roof, wall, over=0.2, th=0.5)
    Face(sc, axis, c).window(u, z + 0.5, w - 0.8, h - 1.0, fw=0.15)

def chimney(sc, x, y, z0, z1, mat, w=1.2, pots=2):
    sc.box(x - w / 2, x + w / 2, y - w / 2, y + w / 2, z0, z1, mat)
    sc.box(x - w / 2 - 0.15, x + w / 2 + 0.15, y - w / 2 - 0.15, y + w / 2 + 0.15, z1, z1 + 0.6, STONE)
    for k in range(pots):
        sc.cyl(x, y + (k - (pots - 1) / 2) * 0.55, 0.24, z1 + 0.6, z1 + 1.6, flat((160, 90, 60), 0.05), n=8)

# ---------------- rooftop equipment ----------------
def ac_unit(sc, x, y, z, w=1.8, d=2.0, h=2.0):
    sc.box(x, x + w, y, y + d, z, z + h, METAL)
    sc.cyl(x + w / 2, y + d / 2, min(w, d) * 0.34, z + h, z + h + 0.25, DARK)

def skylight(sc, x0, x1, y0, y1, z, h=1.2):
    sc.frustum((x0, x1, y0, y1), z, (x0 + 0.4, x1 - 0.4, y0 + 0.4, y1 - 0.4), z + h, Glass((82, 112, 134)))

def lift_house(sc, x0, x1, y0, y1, z, h=4.5, wall=CONCRETE):
    sc.box(x0, x1, y0, y1, z, z + h, wall)
    sc.box(x0 - 0.2, x1 + 0.2, y0 - 0.2, y1 + 0.2, z + h, z + h + 0.6, TRIM)
    sc.box(x0 + 0.4, x1 - 0.4, y0 + 0.4, y1 - 0.4, z + h + 0.6, z + h + 0.7, ROOFING)

# ---------------- shopfronts ----------------
def shopfront(face, u0, u1, sign, awning=None, z=0.0, h=8.5):
    """Shop window with a sign band and an optional striped awning."""
    face.slab(u0, u1, z + 0.3, z + h - 1.7, 0.3, DARK)
    face.slab(u0 + 0.25, u1 - 0.25, z + 1.4, z + h - 2.2, 0.34, SHOPGLASS)
    for u in np.linspace(u0 + 0.25, u1 - 0.25, max(int((u1 - u0) / 2) + 1, 2))[1:-1]:
        face.slab(u - 0.09, u + 0.09, z + 1.4, z + h - 2.2, 0.42, DARK)
    face.slab(u0, u1, z + h - 1.7, z + h, 0.45, flat(sign, 0.03))
    u = u0 + 0.6; k = 0
    while u < u1 - 1.0:
        ww = 0.3 + 0.25 * ((k * 7) % 3) / 2
        face.slab(u, u + ww, z + h - 1.2, z + h - 0.5, 0.52, flat((232, 220, 180))); u += ww + 0.25; k += 1
    if awning:
        n = max(int((u1 - u0) / 0.9), 2); w = (u1 - u0) / n
        for i in range(n):
            a, b = u0 + i * w, u0 + (i + 1) * w; m = flat(awning if i % 2 == 0 else (226, 218, 200), 0.03)
            face.shape([(a, z + h - 2.0), (b, z + h - 2.0), (b, z + h - 1.6), (a, z + h - 1.6)], 0.25, m)
            face.sc.hull([face.pt(u, o, zz) for u in (a, b) for o, zz in ((0.2, z + h - 1.9), (0.2, z + h - 1.5), (1.4, z + h - 3.3), (1.4, z + h - 3.0))], m)

# ---------------- plants and street furniture ----------------
def foliage(sc, x, y, z, r, col=(58, 100, 38), n=10, seed=1, rz=None):
    """A leafy crown or bush made of a few balls; z is its centre."""
    rs = np.random.RandomState(seed); zr = 1 / ZS if rz is None else rz
    mats = [speckle(tuple(int(v * f) for v in col), 0.3, 0.5, 0.05) for f in (0.85, 1.0, 1.15)]
    sc.ball((x, y, z), (r * 0.75, r * 0.75, r * 0.75 * zr), mats[0])
    for _ in range(n):
        v = rs.randn(3); v /= np.linalg.norm(v); rr = r * rs.uniform(0.36, 0.55)
        sc.ball((x + v[0] * r * 0.6, y + v[1] * r * 0.6, z + v[2] * r * 0.55 * zr), (rr, rr, rr * zr), mats[rs.randint(3)])

def bush(sc, x, y, r=0.7, col=(56, 96, 36), seed=1): foliage(sc, x, y, r * 1.6, r, col, 7, seed)

def broadleaf(sc, x, y, h=16, r=2.6, col=(64, 110, 36), seed=2):
    sc.cyl(x, y, 0.35, 0, h - r, flat((88, 64, 44), 0.1), n=7)
    foliage(sc, x, y, h - r * 1.6, r, col, 18, seed)

def conifer(sc, x, y, h=24, r=2.4, col=(36, 74, 36)):
    sc.cyl(x, y, 0.35, 0, 3, flat((80, 58, 40), 0.1), n=7)
    for i in range(5):
        z = 2.5 + i * (h - 5) / 5; rr = r * (1 - i * 0.16)
        sc.cyl(x, y, rr, z, z + (h - 2.5) / 3.2, speckle(tuple(int(v * (0.9 + i * 0.05)) for v in col), 0.25, 0.5), r1=0.05, n=11)

def flowers(sc, x0, x1, y0, y1, n, seed=1):
    rs = np.random.RandomState(seed)
    cols = [(214, 66, 56), (232, 190, 56), (226, 222, 214), (136, 108, 200), (220, 120, 156)]
    for _ in range(n):
        x = rs.uniform(x0, x1); y = rs.uniform(y0, y1)
        sc.ball((x, y, 0.5), (0.26, 0.26, 0.6), flat(cols[rs.randint(len(cols))]), shadow=False)

def tufts(sc, n, seed, avoid=()):
    """Blades of grass over the whole tile except in the rectangles of `avoid`."""
    rs = np.random.RandomState(seed)
    mats = [flat((86, 122, 44), 0.2, 0.5), flat((62, 98, 34), 0.2, 0.5), flat((108, 134, 52), 0.2, 0.5)]
    i = tries = 0
    while i < n and tries < n * 6:
        tries += 1
        x, y = rs.uniform(0.3, 15.7, 2)
        if any(a <= x <= b and c <= y <= d for a, b, c, d in avoid): continue
        i += 1; h = rs.uniform(0.35, 0.8)
        sc.hull([[x - .18, y, 0], [x + .18, y, 0], [x, y - .18, 0], [x, y + .18, 0], [x, y, h]], mats[rs.randint(3)], shadow=False)

def fence(sc, axis, c, a, b, style='picket', col=None, h=None):
    """A fence on the line axis = c, from a to b. Styles: picket, wood, wall, hedge, iron."""
    def bx(u0, u1, w, z0, z1, m):
        if axis == 'x': sc.box(c - w, c + w, u0, u1, z0, z1, m)
        else: sc.box(u0, u1, c - w, c + w, z0, z1, m)
    if style == 'hedge':
        h = h or 2.4; m = speckle(col or (52, 94, 34), 0.35, 0.5, 0.1)
        bx(a, b, 0.45, 0, h, m); return
    if style == 'wall':
        h = h or 2.2; m = brick(col or (150, 80, 60), bh=0.9, bl=1.6)
        bx(a, b, 0.25, 0, h, m); bx(a, b, 0.32, h, h + 0.45, STONE); return
    m = flat(col or {'picket': (214, 208, 194), 'wood': (132, 88, 48), 'iron': (56, 50, 46)}[style], 0.08, 0.5)
    h = h or 2.8; step = 0.95 if style != 'wood' else 1.3
    n = max(int(round((b - a) / step)), 1)
    for u in np.linspace(a + 0.15, b - 0.15, n + 1): bx(u - 0.17, u + 0.17, 0.17, 0, h, m)
    bx(a, b, 0.1, h * 0.62, h * 0.62 + 0.45, m)
    if style == 'wood': bx(a, b, 0.1, h * 0.25, h * 0.25 + 0.45, m)

def scaffold(face, u0, u1, z1, step=3.6, out=0.75):
    """Poles and planks along one face of a building under construction."""
    n = max(int((u1 - u0) / 3.6), 1)
    for u in np.linspace(u0, u1, n + 1):
        face.slab(u - 0.11, u + 0.11, 0, z1 + 1.2, out + 0.1, STEEL, back=-out + 0.1)
    z = step
    while z < z1:
        face.slab(u0, u1, z, z + 0.35, out + 0.1, WOOD, back=-0.15)
        z += step * 2
