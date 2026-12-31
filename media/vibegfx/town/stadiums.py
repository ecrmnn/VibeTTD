"""The two 2x2 stadiums (houses 20-23 and 32-35), closed bowls modelled whole and cut into their four tiles."""
import numpy as np
from kit.render import scene
from kit.materials import *
from kit.parts import *
from .common import *

# tile offsets in x and y of the north, east, west and south tiles
OFFSETS = {'n': (0, 0), 'e': (0, 16), 'w': (16, 0), 's': (16, 16)}

class Part:
    """Draws in stadium coordinates (0..32) whatever falls on one tile."""
    def __init__(self, sc, tile): self.sc = sc; self.ox, self.oy = OFFSETS[tile]

    def box(self, x0, x1, y0, y1, z0, z1, mat):
        x0, x1 = max(x0 - self.ox, 0), min(x1 - self.ox, 16); y0, y1 = max(y0 - self.oy, 0), min(y1 - self.oy, 16)
        if x1 - x0 > .01 and y1 - y0 > .01: self.sc.box(x0, x1, y0, y1, z0, z1, mat)

def pitch(tile, rect, vertical):
    """Mown grass with the white markings, as a ground material in stadium coordinates."""
    ox, oy = OFFSETS[tile]
    grass = stripes((66, 108, 40), (86, 128, 50), 2.6, 1)
    line = flat((206, 214, 198))
    track = speckle((132, 130, 124), 0.08, 0.5)
    x0, x1, y0, y1 = rect
    def f(P, u):
        G = P + np.array([ox, oy, 0.])
        x, y = G[:, 0], G[:, 1]
        inside = (x >= x0 - 1.5) & (x <= x1 + 1.5) & (y >= y0 - 1.5) & (y <= y1 + 1.5)
        a = np.where(inside[:, None], grass(G, u), track(G, u))
        def seg(ax, bx, ay, by): return (x >= ax - .18) & (x <= bx + .18) & (y >= ay - .18) & (y <= by + .18)
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        m = seg(x0, x0, y0, y1) | seg(x1, x1, y0, y1) | seg(x0, x1, y0, y0) | seg(x0, x1, y1, y1) | seg(x0, x1, cy, cy)
        m |= np.abs(np.hypot(x - cx, y - cy) - 3.2) < .2
        for end, s in ((y0, 1), (y1, -1)):
            b = end + s * 4.2; lo, hi = sorted((end, b))
            m |= seg(cx - 4.4, cx + 4.4, b, b) | seg(cx - 4.4, cx - 4.4, lo, hi) | seg(cx + 4.4, cx + 4.4, lo, hi)
        a[m] = line(G[m], u[m])
        return a
    return f

def gridiron(tile, rect):
    """An American football field: a yard line every 2.5 units and the two end zones."""
    ox, oy = OFFSETS[tile]
    grass = stripes((66, 108, 40), (86, 128, 50), 2.5, 1); end = speckle((40, 54, 86), 0.1, 0.5)
    line = flat((206, 214, 198)); track = speckle((132, 132, 128), 0.08, 0.5)
    x0, x1, y0, y1 = rect
    def f(P, u):
        G = P + np.array([ox, oy, 0.])
        x, y = G[:, 0], G[:, 1]
        inside = (x >= x0 - 1.2) & (x <= x1 + 1.2) & (y >= y0 - 1.2) & (y <= y1 + 1.2)
        a = np.where(inside[:, None], grass(G, u), track(G, u))
        field = (x >= x0) & (x <= x1) & (y >= y0) & (y <= y1)
        zone = field & ((y < y0 + 3) | (y > y1 - 3))
        a[zone] = end(G[zone], u[zone])
        across = field & (y >= y0 + 2.8) & (y <= y1 - 2.8) & (np.abs(((y - y0 - 3 + 1.25) % 2.5) - 1.25) < .17)
        side = inside & ((np.abs(x - x0) < .2) | (np.abs(x - x1) < .2)) & (y >= y0) & (y <= y1)
        ends = field & ((np.abs(y - y0) < .2) | (np.abs(y - y1) < .2))
        m = across | side | ends
        a[m] = line(G[m], u[m])
        return a
    return f

def uprights(p, x_mid, ys):
    for y in ys:
        p.box(x_mid - .18, x_mid + .18, y - .18, y + .18, 0, 5, GOLD)
        p.box(x_mid - 2.4, x_mid + 2.4, y - .16, y + .16, 5, 5.8, GOLD)
        for x in (x_mid - 2.4, x_mid + 2.4): p.box(x - .16, x + .16, y - .16, y + .16, 5, 14, GOLD)

def goals(p, x_mid, ys):
    for y in ys:
        for x in (x_mid - 2.6, x_mid + 2.6): p.box(x - .14, x + .14, y - .14, y + .14, 0, 6, WHITE)
        p.box(x_mid - 2.6, x_mid + 2.6, y - .12, y + .12, 5.6, 6.2, WHITE)

# Both stadiums are closed bowls: rings of rounded rectangles between the outer wall and the pitch.
CORNER_STEPS, SIDE_STEPS = 6, 3      # segments of a corner, and of each half of a straight side

def ring(rect, r, corner_steps=CORNER_STEPS):
    """Points (x, y, nx, ny) around a rounded rectangle, with the outward direction at each. All rings have
    matching points, and none of the segments between them crosses the border of a tile."""
    x0, x1, y0, y1 = rect
    corners = ((x1 - r, y1 - r), (x0 + r, y1 - r), (x0 + r, y0 + r), (x1 - r, y0 + r))
    pts = []
    for k, (cx, cy) in enumerate(corners):
        for i in range(corner_steps + 1):
            a = np.radians(k * 90 + i * 90 / corner_steps)
            pts.append((cx + r * np.cos(a), cy + r * np.sin(a), np.cos(a), np.sin(a)))
        nx, ny = np.cos(np.radians(k * 90 + 90)), np.sin(np.radians(k * 90 + 90))
        ex, ey = corners[(k + 1) % 4]
        start = np.array([cx + r * nx, cy + r * ny]); end = np.array([ex + r * nx, ey + r * ny])
        middle = np.array([16., start[1]]) if abs(ny) > .5 else np.array([start[0], 16.])
        for a, b, count in ((start, middle, SIDE_STEPS), (middle, end, SIDE_STEPS - 1)):   # the next corner has the end
            for i in range(1, count + 1):
                q = a + (b - a) * i / SIDE_STEPS
                pts.append((q[0], q[1], nx, ny))
    return pts

class Bowl:
    """The footprint of one stadium, of which the part on one tile is drawn."""
    def __init__(self, sc, tile, outer, inner, far, near, corner_steps=CORNER_STEPS):
        self.sc = sc; self.ox, self.oy = OFFSETS[tile]; self.corner_steps = corner_steps
        self.outer, self.inner, self.far, self.near = outer, inner, far, near

    def ring(self, f):
        """The ring a fraction f of the way from the outer wall (0) to the pitch side (1)."""
        rect = [a + (b - a) * f for a, b in zip(self.outer[0], self.inner[0])]
        return ring(rect, self.outer[1] + (self.inner[1] - self.outer[1]) * f, self.corner_steps)

    def height(self, p):
        """Height of the wall at a point of a ring: high on the far sides, low on the near ones."""
        t = np.clip(p[2] + p[3], -1, 1)
        return (self.far + self.near) / 2 - (self.far - self.near) / 2 * t

    def spaced(self, f, count):
        """Points at equal distances along a ring, for posts."""
        pts = np.array([(q[0], q[1]) for q in self.ring(f)])
        closed = np.vstack([pts, pts[:1]])
        along = np.r_[0, np.cumsum(np.linalg.norm(np.diff(closed, axis=0), axis=1))]
        at = (np.arange(count) + .5) * along[-1] / count
        return list(zip(np.interp(at, along, closed[:, 0]), np.interp(at, along, closed[:, 1])))

    def post(self, x, y, r, z, mat):
        """A round post, on the tile it stands on."""
        if self.ox <= x < self.ox + 16 and self.oy <= y < self.oy + 16: self.sc.cyl(x - self.ox, y - self.oy, r, 0, z, mat)

    def band(self, fa, fb, z0, z1, mat, shadow=True):
        """A closed band between two rings; z0 and z1 are heights, or functions of a point of the ring."""
        a, b = self.ring(fa), self.ring(fb)
        at = lambda z, p: z(p) if callable(z) else z
        for i in range(len(a)):
            quad = (a[i], a[(i + 1) % len(a)], b[(i + 1) % len(b)], b[i])
            cx, cy = (sum(q[k] for q in quad) / 4 for k in (0, 1))
            if not (self.ox <= cx < self.ox + 16 and self.oy <= cy < self.oy + 16): continue
            self.sc.hull([[q[0] - self.ox, q[1] - self.oy, at(z, q)] for q in quad for z in (z0, z1)], mat, shadow)

    def rows(self, fa, fb, n, z_front, z_back, mat):
        """A raked terrace of n rows, from the back at ring fa down to the front at ring fb."""
        at = lambda z, p: z(p) if callable(z) else z
        for i in range(n):
            top = lambda p, k=(i + .5) / n: at(z_back, p) + (at(z_front, p) - at(z_back, p)) * k
            bottom = 0
            self.band(fa + (fb - fa) * i / n, fa + (fb - fa) * (i + 1) / n, bottom, top, mat)

def seating(tile, base, seed, grid=False):
    """Seats of one colour with a scattered crowd in everyday clothes, and stairs between the blocks."""
    ox, oy = OFFSETS[tile]
    base = lin(base)
    people = lin(np.array([(184, 176, 164), (112, 66, 60), (60, 72, 104), (66, 66, 72), (150, 132, 102), (120, 122, 124)]))
    stairs = lin((176, 174, 168))
    def f(P, u):
        x, y = P[:, 0] + ox, P[:, 1] + oy
        # seats on a grid line up along the rows, others are strewn about
        across = (np.floor(x / .8), np.floor(y / .8)) if grid else (np.floor(u / .9), np.floor((x + y) / .9))
        cell = (*across, np.floor(P[:, 2] / 1.1), np.full(len(u), seed))
        a = base * (.85 + .3 * vnoise(P, .5, 7))[:, None]
        taken = hsh(*cell) > .45
        who = np.minimum((hsh(*cell, np.full(len(u), 1)) * len(people)).astype(int), len(people) - 1)
        a[taken] = people[who[taken]]
        ends, sides = np.abs(y - 16) > np.abs(x - 16), np.abs(y - 16) <= np.abs(x - 16)
        aisle = (ends & (np.abs(np.abs(x - 16) - 5) < .4)) | (sides & (np.abs(np.abs(y - 16) - 5) < .4))
        aisle |= np.abs(np.abs(x - 16) - np.abs(y - 16)) < .45
        a[aisle] = stairs
        return a
    return f

def roofing(tile, colour):
    """A metal roof with a seam every few units."""
    ox, oy = OFFSETS[tile]
    c = lin(colour)
    def f(P, u):
        x, y = P[:, 0] + ox - 16, P[:, 1] + oy - 16
        along = np.where(np.abs(y) > np.abs(x), x, y)
        a = c * (.94 + .12 * vnoise(P, 1.0, 9))[:, None]
        return np.where(((along % 2.6) < .3)[:, None], a * .72, a)
    return f

OLD_BRICK = brick((124, 84, 68), mortar=(156, 146, 134))
OLD_CONCRETE = flat((150, 148, 140), .06, .5)
GOLD = flat((212, 176, 52), .03)
CLADDING = flat((184, 184, 180), .05, .5)
GLAZING = flat((58, 74, 94), .1, 1.0)
PLINTH = flat((104, 102, 100), .08, .5)

def old_stadium(sc, stage, tile):
    p = Part(sc, tile)
    rect = (8.0, 24.0, 6.5, 25.5)
    if stage == 'ground':
        with sc.ground():
            sc.slab(pitch(tile, rect, True)); goals(p, 16.0, (rect[2], rect[3]))
        return
    b = Bowl(sc, tile, ((0.4, 31.6, 0.4, 31.6), 9.0), ((6.6, 25.4, 5.2, 26.8), 3.0), far=13.0, near=8.0)
    wall = b.height
    b.band(0, .1, 0, wall, OLD_BRICK)
    b.band(-.02, .11, wall, lambda q: wall(q) + .7, OLD_CONCRETE)
    b.rows(.1, .93, 7, 2.2, lambda q: wall(q) - 1.0, seating(tile, (128, 126, 120), 3))
    b.band(.93, 1.0, 0, 2.2, flat((196, 192, 182), .03))
    # a roof over the back rows, on slender posts
    under, over = lambda q: wall(q) + 2.6, lambda q: wall(q) + 3.3
    b.band(-.02, .34, under, over, roofing(tile, (116, 120, 124)))
    b.band(.34, .37, lambda q: wall(q) + 2.1, over, OLD_CONCRETE)
    for q in b.ring(.3)[::5]:
        p.box(q[0] - .2, q[0] + .2, q[1] - .2, q[1] + .2, 0, under(q), STEEL)
    # gates in the near walls
    for u in (11.0, 21.0):
        p.box(31.4, 31.75, u - 1, u + 1, 0, 4.6, DARK); p.box(u - 1, u + 1, 31.4, 31.75, 0, 4.6, DARK)

def new_stadium(sc, stage, tile):
    p = Part(sc, tile)
    rect = (10.5, 21.5, 8.0, 24.0)
    if stage == 'ground':
        with sc.ground():
            sc.slab(gridiron(tile, rect)); uprights(p, 16.0, (rect[2] + .3, rect[3] - .3))
        return
    # level all the way round and the same on every side; low enough to see the field over the near side
    height = 12.0
    b = Bowl(sc, tile, ((0.4, 31.6, 0.4, 31.6), 11.0), ((8.0, 24.0, 6.0, 26.0), 4.0), far=height, near=height, corner_steps=12)
    # the outside: a concrete base, a band of glass between slim posts, and pale cladding
    b.band(0, .08, 0, 2.4, PLINTH)
    b.band(.01, .08, 2.4, 7.8, GLAZING)
    b.band(0, .08, 7.8, height, CLADDING)
    for x, y in b.spaced(.005, 32): b.post(x, y, .3, height, CLADDING)
    # two tiers of seats
    navy = seating(tile, (52, 68, 104), 9, grid=True)
    b.rows(.08, .48, 4, 6.4, height - 1.0, navy)
    b.band(.48, .53, 0, 6.8, CLADDING)
    b.rows(.53, .94, 4, 1.8, 4.6, navy)
    b.band(.94, 1.0, 0, 1.8, flat((60, 66, 80), .03))
    # a flat light roof over the upper tier
    b.band(-.01, .16, height + .4, height + 1.1, roofing(tile, (204, 206, 208)))
    b.band(.16, .19, height + .2, height + 1.1, STEEL)

# the four tiles of one stadium share fixed gains (see kit.render), so that they join without seams
for fn, grounds, stands, name, lawn_gain, gains in (
        (old_stadium, (0x5c7, 0x5c8, 0x5c9, 0x5ca), (0x5cb, 0x5cc, 0x5cd, 0x5ce), 'stadium', 0.8, (1.0,) * 4),
        (new_stadium, (0x612, 0x613, 0x614, 0x615), (0x616, 0x617, 0x618, 0x619), 'arena', 0.8, (1.0,) * 4)):
    for tile, g, s, gain in zip('news', grounds, stands, gains):
        scene(f'{name}_{tile}', {g: ('ground', 'ground', dict(tile=tile, gain=lawn_gain)),
                                 s: ('building', 'done', dict(tile=tile, gain=gain))}, box=(16, 16, 20))(fn)
