"""Grounds and materials shared by the town buildings."""
import numpy as np
from kit.materials import *
from kit.parts import *

CONCRETE_GROUND = paving((112, 113, 112), 4.0, 0.05, 0.035)
PAVE = paving((134, 128, 118), 2.0, 0.1, 0.09)
PATH = paving((142, 136, 124), 1.6, 0.12, 0.1)
BRICK_RED = brick((160, 80, 60))
BRICK_STRUCT = brick((158, 82, 64), ramp=STRUCT)
BRICK_BROWN = brick((150, 100, 66))
SLATE = tiles((84, 86, 94), 1.3, 1.5)
RED_TILES = tiles((132, 58, 48), 1.3, 1.5)
BROWN_TILES = tiles((136, 88, 48), 1.3, 1.5)

def regions(base, *areas):
    """A ground material: base, overridden by (rect (x0, x1, y0, y1), material) areas."""
    def f(P, u):
        a = base(P, u)
        a = a[0] if isinstance(a, tuple) else a.copy()
        for (x0, x1, y0, y1), mat in areas:
            m = (P[:, 0] >= x0) & (P[:, 0] <= x1) & (P[:, 1] >= y0) & (P[:, 1] <= y1) & (P[:, 2] > -0.1)
            if m.any():
                r = mat(P[m], u[m]); a[m] = r[0] if isinstance(r, tuple) else r
        return a
    return f

def concrete_ground(sc):
    with sc.ground(): sc.slab(CONCRETE_GROUND)

def paved(sc, mat=PAVE):
    with sc.ground(): sc.slab(mat)

def garden(sc, paths=(), dirt=False, built=(), n=260, seed=3, base=None, extra=()):
    """A lawn (or bare soil during construction) with paths."""
    with sc.ground():
        mat = base or (soil() if dirt else lawn())
        sc.slab(regions(mat, *[(r, PATH) for r in paths], *extra))
        if not dirt: tufts(sc, n, seed, list(paths) + list(built))
