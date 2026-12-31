"""The scene: geometric primitives, each in the 'ground' or the 'building' layer."""
from contextlib import contextmanager
import numpy as np
from .rt import Solid, Ball

class Scene:
    def __init__(self):
        self.prims = []
        self.layer = 'building'

    @contextmanager
    def ground(self):
        """Everything added inside goes into the ground sprite."""
        old, self.layer = self.layer, 'ground'
        try: yield self
        finally: self.layer = old

    def hull(self, verts, mat, shadow=True):
        p = Solid(verts, mat, self.layer, shadow); self.prims.append(p); return p

    def box(self, x0, x1, y0, y1, z0, z1, mat, shadow=True):
        if x1 - x0 < 1e-3 or y1 - y0 < 1e-3 or z1 - z0 < 1e-3: return None
        return self.hull([[x, y, z] for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)], mat, shadow)

    def frustum(self, a, z0, b, z1, mat, shadow=True):
        """a and b are rectangles (x0, x1, y0, y1) at heights z0 and z1."""
        v = [[x, y, z0] for x in a[:2] for y in a[2:]] + [[x, y, z1] for x in b[:2] for y in b[2:]]
        return self.hull(v, mat, shadow)

    def cyl(self, cx, cy, r0, z0, z1, mat, r1=None, n=12, shadow=True):
        """A prism, cylinder (n large) or cone (r1 near 0) standing upright."""
        r1 = r0 if r1 is None else r1; v = []
        for i in range(n):
            a = np.pi / n + 2 * np.pi * i / n
            v.append([cx + r0 * np.cos(a), cy + r0 * np.sin(a), z0])
            v.append([cx + r1 * np.cos(a), cy + r1 * np.sin(a), z1])
        return self.hull(v, mat, shadow)

    def ball(self, c, r, mat, shadow=True):
        p = Ball(c, r, mat, self.layer, shadow); self.prims.append(p); return p

    def slab(self, mat):
        """The surface of a whole tile; clipped to the game's tile shape when rendered."""
        p = self.box(-0.6, 16.6, -0.6, 16.6, -1.5, 0, mat); p.tile = True; return p
