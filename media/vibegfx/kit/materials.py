"""Procedural materials. A material is f(P, u) -> linear albedo (N, 3), or (albedo, palette mask).

P are world positions, u is the horizontal coordinate along the face. Colours are given in sRGB.
A material made with ramp=<palette index> marks its pixels for recolouring or palette animation.
"""
import numpy as np
from .rt import lin, ZS

STRUCT = 0x4A            # brick walls and roofs that follow PALETTE_TO_STRUCT_*
CHURCH = 0x72            # walls that follow PALETTE_CHURCH_*
COMPANY = 0xC8           # parts that follow PALETTE_TO_RED, _BLUE, ...
WATER = (0xF5, 0xF6, 0xF7, 0xF8, 0xF9)      # animated: dark water
LIGHTS = (0xF1, 0xF2, 0xF3, 0xF4)           # animated: marquee bulbs

def hsh(*k):
    h = np.full(np.shape(k[0]), 1469598103934665603, np.uint64)
    for a in k:
        h = (h ^ (np.asarray(a).astype(np.int64).astype(np.uint64))) * np.uint64(1099511628211)
        h ^= h >> np.uint64(29)
    return (h % np.uint64(100003)).astype(float) / 100003

def vnoise(P, scale, seed=0):
    """Value noise which repeats every 16 units in x and y, so that ground tiles join up."""
    q = P * np.array([1, 1, ZS]) / scale; i = np.floor(q).astype(np.int64); f = q - i; f = f * f * (3 - 2 * f)
    per = max(int(round(16 / scale)), 1); out = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
                out = out + w * hsh((i[:, 0] + dx) % per, (i[:, 1] + dy) % per, i[:, 2] + dz, np.full(len(P), seed))
    return out

def _out(a, ramp, keep=None):
    if ramp is None: return a
    m = np.full(len(a), ramp, np.uint8)
    if keep is not None: m[keep] = 0
    return a, m

def flat(c, var=0.0, scale=1.0, ramp=None):
    c = lin(c)
    def f(P, u): return _out(c * (1 + var * 2 * (vnoise(P, scale, 3) - 0.5))[:, None], ramp)
    return f

def brick(c, mortar=(188, 172, 150), bh=1.45, bl=2.3, var=0.13, ramp=None):
    c = lin(c); mo = lin(mortar)
    def f(P, u):
        row = np.floor(P[:, 2] / bh); uu = u / bl + 0.5 * (row % 2); col = np.floor(uu)
        t = hsh(row, col, np.full(len(u), 11))
        a = c * (1 + var * 2 * (t - 0.5))[:, None] * (0.94 + 0.12 * vnoise(P, 2.0, 6))[:, None]
        mm = ((P[:, 2] / bh - row) < 0.16) | ((uu - col) < 0.07)
        a = np.where(mm[:, None], a * 0.65 + mo * 0.2, a)
        return _out(a, ramp)
    return f

def ashlar(c, bh=2.4, bl=3.2, var=0.06, ramp=None):
    c = lin(c)
    def f(P, u):
        row = np.floor(P[:, 2] / bh); uu = u / bl + 0.5 * (row % 2); col = np.floor(uu)
        t = hsh(row, col, np.full(len(u), 21))
        a = c * (1 + var * 2 * (t - 0.5))[:, None] * (0.95 + 0.1 * vnoise(P, 1.0, 7))[:, None]
        mm = ((P[:, 2] / bh - row) < 0.1) | ((uu - col) < 0.05)
        return _out(np.where(mm[:, None], a * 0.78, a), ramp)
    return f

def tiles(c, rh=1.4, tw=1.6, var=0.12, ramp=None):
    """Roof tiles or slates laid in rows of constant height."""
    c = lin(c)
    def f(P, u):
        row = np.floor(P[:, 2] / rh); fz = P[:, 2] / rh - row; uu = u / tw + 0.5 * (row % 2); col = np.floor(uu)
        t = hsh(row, col, np.full(len(u), 31))
        a = c * (1 + var * 2 * (t - 0.5))[:, None] * (0.72 + 0.4 * (1 - fz) ** 0.6)[:, None]
        a = np.where(((uu - col) < 0.1)[:, None], a * 0.82, a)
        return _out(a, ramp)
    return f

def speckle(c, var=0.12, scale=0.5, big=0.08, ramp=None):
    c = lin(c)
    def f(P, u):
        return _out(c * (1 + var * 2 * (vnoise(P, scale, 41) - 0.5) + big * 2 * (vnoise(P, 4.0, 42) - 0.5))[:, None], ramp)
    return f

def paving(c, s=2.0, var=0.07, gap=0.08):
    """Slabs of s units; repeats every tile as long as s divides 16."""
    c = lin(c)
    def f(P, u):
        i = np.floor(P[:, 0] / s); j = np.floor(P[:, 1] / s); n = int(round(16 / s))
        t = hsh(i % n, j % n, np.full(len(u), 51))
        a = c * (1 + var * 2 * (t - 0.5))[:, None] * (0.93 + 0.14 * vnoise(P, 0.5, 52))[:, None]
        mm = ((P[:, 0] / s - i) < gap) | ((P[:, 1] / s - j) < gap)
        return np.where(mm[:, None], a * 0.72, a)
    return f

def lawn(base=(70, 108, 38), light=(104, 132, 48), dark=(44, 76, 28)):
    b, l, d = lin(base), lin(light), lin(dark)
    def f(P, u):
        n = vnoise(P, 4.0, 61); m = vnoise(P, 0.5, 62); k = vnoise(P, 1.0, 63)
        a = b * np.ones((len(u), 1))
        w = np.clip((n - 0.45) * 2.5, 0, 1)[:, None]; a = a * (1 - w) + l * w
        w = np.clip((0.5 - k) * 2.0, 0, 1)[:, None]; a = a * (1 - w) + d * w
        return a * (0.78 + 0.44 * m)[:, None]
    return f

def soil(c=(96, 66, 40)): return speckle(c, 0.3, 0.5, 0.18)

def stripes(c1, c2, width=2.0, axis=0):
    """Mown pitch stripes."""
    a, b = lin(c1), lin(c2)
    def f(P, u):
        k = np.floor(P[:, axis] / width) % 2
        return np.where((k == 0)[:, None], a, b) * (0.9 + 0.2 * vnoise(P, 0.5, 66))[:, None]
    return f

def crowd(seed=5):
    """A stand full of spectators: coloured dots."""
    cols = lin(np.array([(150, 70, 62), (68, 86, 140), (176, 168, 156), (176, 146, 76), (76, 112, 82), (62, 62, 70), (90, 84, 80)]))
    def f(P, u):
        k = (hsh(np.floor(u / 1.0), np.floor(P[:, 2] / 1.2), np.floor(P[:, 0] + P[:, 1]), np.full(len(u), seed)) * len(cols)).astype(int)
        return cols[np.minimum(k, len(cols) - 1)]
    return f

def animated(c, ramps, cell=0.9):
    """Palette-animated pixels, e.g. WATER or LIGHTS; neighbouring cells start at different frames."""
    c = lin(c); r = np.array(ramps, np.uint8)
    def f(P, u):
        k = (np.floor((P[:, 0] + P[:, 1] * 0.5) / cell) + np.floor((P[:, 2] + P[:, 1]) / cell)).astype(int) % len(r)
        return np.broadcast_to(c, (len(u), 3)), r[k]
    f.emit = True
    return f

class Glass:
    """Window glass with a sky reflection."""
    glass = True
    def __init__(self, c=(48, 66, 100), sky=(150, 180, 214), refl=0.85):
        self.c = lin(c); self.sky = lin(sky); self.refl = refl

    def __call__(self, P, u):
        d = u * 0.9 + P[:, 2] * 0.42
        band = np.clip(np.sin(d * 0.5) * 1.6 - 0.6, 0, 1) * 0.5 + np.clip(np.sin(d * 1.21 + 2) - 0.8, 0, 1)
        g = np.clip(vnoise(P, 4.0, 71) * 1.5 - 0.3, 0, 1)
        a = self.c * (0.8 + 0.4 * g)[:, None]
        k = np.clip((band + 0.2 * g) * self.refl, 0, 0.8)[:, None]
        return a * (1 - k) + self.sky * k
