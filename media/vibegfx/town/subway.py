"""The subway entrance, after the model of media/baseset/vibettd/generate.py: escalators in a hole in the pavement and
a brick house with an arch above their lower half. The model has its front at the south-west (+x) and is turned for the
other directions."""
import numpy as np
from kit.render import scene
from kit.materials import *
from kit.parts import STONE, DARK, GLASS

HX0, HX1, HY0, HY1, DEPTH = 1.5, 14.0, 2.5, 13.5, 7.5      # the hole with the escalators
X0, X1, Y0, Y1, WALL = 0.5, 8.0, 1.5, 14.5, 10.5           # the house
MID, GABLE, ARCH = 8.0, 5.4, 4.1

def deep(mat):
    """A material that gets darker the further below the ground it is."""
    def f(P, u): return mat(P, u) * np.clip(1 + .85 * P[:, 2] / DEPTH, .12, 1)[:, None]
    return f

PAVING = paving((152, 152, 152), 4.0, 0.05, 0.03)
KERB = flat((194, 192, 188), 0.05, 0.5)
BRICKS = brick((178, 86, 62), mortar=(216, 188, 170), bh=1.15, bl=2.1, var=0.2)
EARTH = deep(ashlar((222, 214, 190), 1.5, 2.0, 0.04))
TREAD = deep(flat((208, 210, 212), 0.05, 0.3))
NOSE = deep(flat((226, 188, 52), 0.05, 0.3))
GROOVE = deep(flat((76, 78, 82), 0.05, 0.3))
RUBBER = flat((44, 44, 48), 0.04)
STEEL = flat((150, 156, 162), 0.05, 0.5)
SLATE = tiles((112, 118, 132), rh=0.75, tw=1.1, var=0.14)
RIDGE = flat((160, 162, 166), 0.05)
INSIDE = flat((34, 34, 38), 0.05)
LINING = flat((94, 78, 62), 0.08, 1.0)
WHITE = flat((250, 250, 244), 0.01)
# The sign gets the colour of the company that owns the station.
SIGN = flat((40, 68, 130), 0.02, ramp=COMPANY)

class Model:
    """Adds primitives in the coordinates of the model, turned a number of quarters."""
    def __init__(self, sc, turns): self.sc, self.turns = sc, turns

    def point(self, x, y, z):
        for _ in range(self.turns): x, y = 16 - y, x
        return [x, y, z]

    def hull(self, verts, mat, shadow=True):
        p = self.sc.hull([self.point(*v) for v in verts], mat, shadow)
        if self.sc.layer == 'ground': p.tile = True      # nothing of the ground may show outside the tile
        return p

    def box(self, x0, x1, y0, y1, z0, z1, mat, shadow=True):
        return self.hull([[x, y, z] for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)], mat, shadow)

    def along_x(self, x0, x1, outline, mat):
        """Extrude a convex outline [(y, z), ...] from x0 to x1."""
        return self.hull([[x, y, z] for x in (x0, x1) for y, z in outline], mat)

    def disc(self, x0, x1, y, z, r, mat):
        return self.along_x(x0, x1, [(y + r * np.cos(a), z + r * np.sin(a)) for a in np.linspace(0, 2 * np.pi, 24, endpoint=False)], mat)

def floor(x): return -DEPTH * (HX1 - x) / (HX1 - HX0)

def ground(m):
    low = -DEPTH - 2
    # the pavement, as blocks of earth around the hole, so that they also are the walls of the hole
    for x0, x1, y0, y1 in ((-.6, HX0, -.6, 16.6), (HX1, 16.6, -.6, 16.6), (HX0, HX1, -.6, HY0), (HX0, HX1, HY1, 16.6)):
        m.box(x0, x1, y0, y1, -0.3, 0, PAVING)
        m.box(x0, x1, y0, y1, low, -0.3, EARTH)
    for x0, x1, y0, y1 in ((HX0 - .7, HX0, HY0 - .7, HY1 + .7), (HX0, HX1, HY0 - .7, HY0), (HX0, HX1, HY1, HY1 + .7)):
        m.box(x0, x1, y0, y1, -0.1, 0.15, KERB)
    m.box(HX1, HX1 + .6, HY0, HY1, -0.1, 0.06, STEEL)                   # the plate at the top of the escalators
    m.box(HX0, HX0 + .1, HY0, HY1, -DEPTH, -3.2, INSIDE)                # the passage at the bottom
    m.box(HX0, HX1, HY0, HY1, low, -DEPTH, GROOVE)
    # the steps of the two escalators
    count = 16; run = (HX1 - HX0) / count
    for i in range(count):
        a = HX0 + i * run; z = floor(a + run)
        for y0, y1 in ((HY0, MID), (MID, HY1)):
            m.box(a, a + .28, y0, y1, -DEPTH, z, GROOVE)
            m.box(a + .28, a + run - .14, y0, y1, -DEPTH, z, TREAD)
            m.box(a + run - .14, a + run, y0, y1, -DEPTH, z, NOSE)
    # balustrades with a black handrail
    for y in (HY0 + .25, MID, HY1 - .25):
        for z0, z1, w, mat in ((-.2, 1.0, .16, STEEL), (1.0, 1.4, .25, RUBBER)):
            m.hull([[x, y + s * w, floor(x) + z] for x in (HX0, HX1) for s in (-1, 1) for z in (z0, z1)], mat)
        m.along_x(HX1 - .1, HX1 + .35, [(y - .25, 0), (y + .25, 0), (y + .25, 1.2), (y, 1.45), (y - .25, 1.2)], RUBBER)

def gable(y): return GABLE * (1 - abs(y - MID) / ((Y1 - Y0) / 2))

def arch(y):
    off = abs(y - MID)
    return 5 + 0.75 * np.sqrt(ARCH ** 2 - off ** 2) if off < ARCH else 0.0

def front_wall(m):
    """The wall with the arch, its stone surround and the stone edge of the gable."""
    t = np.linspace(0, np.pi, 25)
    edges = sorted({Y0, Y1, MID, *(np.round(MID - ARCH * np.cos(t), 4))})
    for a, b in zip(edges, edges[1:]):
        inside = abs((a + b) / 2 - MID) < ARCH
        za, zb = (arch(np.clip(a, MID - ARCH + 1e-4, MID + ARCH - 1e-4)), arch(np.clip(b, MID - ARCH + 1e-4, MID + ARCH - 1e-4))) if inside else (0, 0)
        ta, tb = WALL + gable(a) - .7, WALL + gable(b) - .7
        m.along_x(X1 - .6, X1, [(a, za), (b, zb), (b, tb), (a, ta)], BRICKS)
        m.along_x(X1 - .6, X1 + .2, [(a, ta), (b, tb), (b, tb + .8), (a, ta + .8)], STONE)
        if inside: m.along_x(X1 - .6, X1 + .2, [(a, za), (b, zb), (b, zb + 1.0), (a, za + 1.0)], STONE)
    for y in (MID - ARCH - .35, MID + ARCH + .35):
        m.box(X1 - .5, X1 + .28, y - .4, y + .4, 0, 5.0, STONE)
        m.box(X1 - .5, X1 + .4, y - .5, y + .5, 5.0, 5.6, KERB)
    m.box(X1 - .5, X1 + .35, MID - .45, MID + .45, arch(MID), arch(MID) + 1.3, KERB)     # the keystone

def back_wall(m):
    for a, b in ((Y0, MID), (MID, Y1)):
        ta, tb = WALL + gable(a) - .7, WALL + gable(b) - .7
        m.along_x(X0, X0 + .6, [(a, 0), (b, 0), (b, tb), (a, ta)], BRICKS)
        m.along_x(X0 - .2, X0 + .6, [(a, ta), (b, tb), (b, tb + .8), (a, ta + .8)], STONE)
    m.box(X0 - .2, X0, Y0, Y1, 0, 1.2, STONE)
    m.disc(X0 - .18, X0, MID, 8.6, 2.35, STONE)
    m.disc(X0 - .26, X0, MID, 8.6, 1.7, GLASS)
    m.box(X0 - .34, X0, MID - .1, MID + .1, 6.9, 10.3, STONE)
    m.box(X0 - .34, X0, MID - 1.7, MID + 1.7, 8.45, 8.75, STONE)

def side_wall(m, y, out):
    """One of the two long walls, at y, facing the direction of out (-1 or 1)."""
    def slab(x0, x1, z0, z1, depth, mat, back=.6):
        m.box(x0, x1, *sorted((y - out * back, y + out * depth)), z0, z1, mat)
    slab(X0, X1, 0, WALL, 0, BRICKS)
    slab(X0, X1, 0, 1.2, .18, STONE, back=0)
    slab(X0, X1, WALL - .5, WALL, .2, STONE, back=0)
    for x in (2.6, 5.7):
        slab(x - 1.15, x + 1.15, 2.8, 8.4, .12, STONE, back=0)
        slab(x - 1.35, x + 1.35, 2.4, 2.95, .35, KERB, back=0)
        slab(x - .7, x + .7, 3.4, 7.8, .18, GLASS, back=0)
        slab(x - .08, x + .08, 3.4, 7.8, .24, STONE, back=0)
        slab(x - .7, x + .7, 6.1, 6.35, .24, STONE, back=0)

def roof(m):
    for y0, y1 in ((Y0 - .7, MID), (MID, Y1 + .7)):
        m.along_x(X0 - .4, X1 + .5, [(y0, WALL + .1 + gable(y0)), (y1, WALL + .1 + gable(y1)),
                                     (y1, WALL + .65 + gable(y1)), (y0, WALL + .65 + gable(y0))], SLATE)
    m.along_x(X0 - .5, X1 + .6, [(MID - .4, WALL + GABLE + .3), (MID + .4, WALL + GABLE + .3),
                                 (MID + .25, WALL + GABLE + .95), (MID - .25, WALL + GABLE + .95)], RIDGE)

def inside(m):
    """What is seen through the arch."""
    m.box(HX0 - .4, HX0, HY0, HY1, 0, WALL, INSIDE)
    m.box(X0 + .6, X1 - .7, HY0, HY0 + .15, 0, WALL, LINING)
    m.box(X0 + .6, X1 - .7, HY1 - .15, HY1, 0, WALL, LINING)

def clock(m):
    z = WALL + 1.7
    m.disc(X1, X1 + .34, MID, z, 1.25, DARK)
    m.disc(X1, X1 + .4, MID, z, 1.0, WHITE)
    m.box(X1, X1 + .46, MID - .09, MID + .09, z - .1, z + .75, DARK)
    m.box(X1, X1 + .46, MID - .09, MID + .55, z - .09, z + .09, DARK)

def street(m, turns):
    """Low walls beside the escalators, and the sign and the lamp on their posts."""
    for y in (HY0 - .8, HY1 + .1):
        m.box(X1, HX1 + .4, y, y + .7, 0, 2.9, STONE)
        m.box(X1, HX1 + .4, y - .15, y + .85, 2.9, 3.4, KERB)
        m.box(HX1 - .2, HX1 + .7, y - .1, y + .8, 0, 4.6, STONE)
        m.box(HX1 - .35, HX1 + .85, y - .25, y + .95, 4.6, 5.0, KERB)
    # the sign does not hide the escalators
    sign, lamp = HY0 - .4, HY1 + .5
    if turns == 1: sign, lamp = lamp, sign
    m.box(HX1 + .1, HX1 + .45, lamp - .18, lamp + .18, 5.0, 6.6, RUBBER)
    m.sc.ball(m.point(HX1 + .28, lamp, 7.4), (.75, .75, 1.0), flat((255, 250, 222), 0.02))
    m.box(HX1 - .15, HX1 + .7, lamp - .45, lamp + .45, 8.3, 8.65, RUBBER)
    x, z, w, h = HX1 + .2, 11.4, 1.95, 6.4
    m.box(x - .22, x + .22, sign - .22, sign + .22, 5.0, z, STEEL)
    m.box(x - .45, x + .45, sign - w, sign + w, z, z + h, SIGN)
    # the letter M on both sides
    for x0, x1 in ((x - .56, x - .45), (x + .45, x + .56)):
        for side in (-1, 1):
            m.box(x0, x1, sign + side * 1.45 - .28, sign + side * 1.45 + .28, z + 1.0, z + h - 1.0, WHITE)
            m.along_x(x0, x1, [(sign + side * 1.7, z + h - 1.0), (sign + side * 1.05, z + h - 1.0),
                               (sign - side * .05, z + 2.2), (sign + side * .4, z + 2.2 + .9)], WHITE)

def entrance(sc, stage, turns=0):
    m = Model(sc, turns)
    with sc.ground(): ground(m)
    back_wall(m); inside(m); front_wall(m)
    side_wall(m, Y0, -1); side_wall(m, Y1, 1)
    roof(m); street(m, turns)
    if turns in (0, 1): clock(m)          # only at the front

# NE, SE, SW and NW; the gain is the same for all of them, so that they look alike.
for number, turns in enumerate((2, 1, 0, 3)):
    scene(f'subway_{number}', {('vibettd', 1 + number): ('ground', 0, {'turns': turns, 'gain': 1.0}),
                               ('vibettd', 5 + number): ('building', 0, {'turns': turns, 'gain': 1.0})},
          box=(16, 16, 18))(entrance)
