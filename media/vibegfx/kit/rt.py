"""Small orthographic ray tracer for the game's dimetric view.

World units: x and y run from 0 to 16 over one tile, z is in 1x screen pixels. At 4x:
screen_x = (y - x) * 8 and screen_y = (x + y) * 4 - z * 4, relative to the north corner of the tile.
"""
import numpy as np
from scipy.spatial import ConvexHull

ZS = 0.408                       # physical length of one z unit, in x units
def norm(v): v = np.asarray(v, float); return v / np.linalg.norm(v)
def to_world(d): return np.array([d[0], d[1], d[2] / ZS])
SUN = norm((0.22, 0.78, 0.72))   # towards the sun, physical coordinates: lit from the lower right and above
SUN_JITTER = [(0, 0, 0), (0.045, 0, 0.02), (-0.045, 0, -0.02), (0, 0.04, 0.045), (0, -0.04, -0.045)]
NAOS = 24

def lin(c):
    c = np.asarray(c, float) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)

def srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)

class Solid:
    """A convex polyhedron given by its corners."""
    def __init__(self, verts, mat, layer, shadow=True):
        self.V = np.asarray(verts, float); self.mat = mat; self.layer = layer; self.shadow = shadow
        eq = ConvexHull(self.V).equations
        _, idx = np.unique(np.round(eq, 6), axis=0, return_index=True)
        eq = eq[np.sort(idx)]; self.N = eq[:, :3]; self.D = -eq[:, 3]

    def hit(self, o, d):
        den = self.N @ d; num = self.D[None] - o @ self.N.T
        with np.errstate(divide='ignore', invalid='ignore'): t = num / den[None]
        ent = np.where(den[None] < -1e-9, t, -np.inf); ex = np.where(den[None] > 1e-9, t, np.inf)
        miss = ((num < 0) & (np.abs(den) <= 1e-9)[None]).any(1)
        tn = ent.max(1); tf = ex.min(1)
        return (tn < tf) & ~miss, tn, tf, ent.argmax(1)

    def normals(self, P, face): return self.N[face]
    def bounds(self): return self.V.min(0), self.V.max(0)

class Ball:
    """An ellipsoid."""
    def __init__(self, c, r, mat, layer, shadow=True):
        self.c = np.asarray(c, float); self.r = np.asarray(r, float); self.mat = mat
        self.layer = layer; self.shadow = shadow
        lo, hi = self.c - self.r, self.c + self.r
        self.V = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])

    def hit(self, o, d):
        oo = (o - self.c) / self.r; dd = d / self.r
        a = dd @ dd; b = oo @ dd; c = (oo * oo).sum(1) - 1; disc = b * b - a * c
        sq = np.sqrt(np.maximum(disc, 0))
        return disc > 0, (-b - sq) / a, (-b + sq) / a, np.zeros(len(o), int)

    def normals(self, P, face):
        n = (P - self.c) / self.r ** 2
        return n / np.linalg.norm(n, axis=1, keepdims=True)

    def bounds(self): return self.c - self.r, self.c + self.r

def occlusion(prims, pts, d, tmax):
    """True where a ray from a point towards d is blocked within tmax."""
    e1 = norm(np.cross(d, (0.3, 0.5, 0.81))); e2 = norm(np.cross(d, e1)); E = np.stack([e1, e2], 1)
    q = pts @ E; order = np.argsort(q[:, 0]); qs = q[order, 0]
    blocked = np.zeros(len(pts), bool)
    for p in prims:
        if not p.shadow: continue
        v = p.V @ E; lo = v.min(0); hi = v.max(0)
        i0, i1 = np.searchsorted(qs, [lo[0], hi[0]])
        idx = order[i0:i1]
        if not len(idx): continue
        idx = idx[(q[idx, 1] >= lo[1]) & (q[idx, 1] <= hi[1]) & ~blocked[idx]]
        if tmax < 1e5 and len(idx):
            blo, bhi = p.bounds(); reach = np.abs(d) * tmax
            idx = idx[((pts[idx] >= blo - reach) & (pts[idx] <= bhi + reach)).all(1)]
        if not len(idx): continue
        ok, tn, tf, _ = p.hit(pts[idx], d)
        blocked[idx[ok & (tf > 1e-3) & (tn < tmax)]] = True
    return blocked

def trace(prims, occluders, left, top, w, h, ss=3):
    """Render prims as seen through the window [left, left+w) x [top, top+h) of 4x screen pixels.

    Returns (colour, alpha, mask): sRGB floats (h, w, 3), coverage (h, w) and palette indices (h, w).
    """
    W, H = w * ss, h * ss
    sx = left + (np.arange(W) + 0.5) / ss; sy = top + (np.arange(H) + 0.5) / ss
    a = sx / 8                                   # y - x
    d = -np.array([1., 1., 2.])
    Z0 = 200.
    tbuf = np.full((H, W), np.inf); obj = np.full((H, W), -1); face = np.zeros((H, W), int)
    for k, p in enumerate(prims):
        V = p.V
        px = (V[:, 1] - V[:, 0]) * 8 - left; py = (V[:, 0] + V[:, 1]) * 4 - V[:, 2] * 4 - top
        i0 = max(int(px.min() * ss) - 1, 0); i1 = min(int(px.max() * ss) + 2, W)
        j0 = max(int(py.min() * ss) - 1, 0); j1 = min(int(py.max() * ss) + 2, H)
        if i1 <= i0 or j1 <= j0: continue
        A, B = np.meshgrid(a[i0:i1], sy[j0:j1] / 4 + Z0)     # B = x + y on the plane z = Z0
        o = np.stack([(B - A) / 2, (B + A) / 2, np.full(A.shape, Z0)], -1).reshape(-1, 3)
        ok, tn, tf, fc = p.hit(o, d)
        ok = ok.reshape(A.shape); tn = tn.reshape(A.shape); fc = fc.reshape(A.shape)
        sub = (slice(j0, j1), slice(i0, i1))
        m = ok & (tn < tbuf[sub])
        tbuf[sub][m] = tn[m]; obj[sub][m] = k; face[sub][m] = fc[m]
    jj, ii = np.nonzero(obj >= 0)
    col = np.zeros((H, W, 3)); msk = np.zeros((H, W), np.uint8); cov = np.zeros((H, W))
    if len(jj):
        B = sy[jj] / 4 + Z0; A = a[ii]
        P = np.stack([(B - A) / 2, (B + A) / 2, np.full(len(A), Z0)], -1) + tbuf[jj, ii][:, None] * d
        O = obj[jj, ii]; F = face[jj, ii]
        N = np.zeros_like(P); alb = np.zeros_like(P); M = np.zeros(len(P), np.uint8)
        glass = np.zeros(len(P), bool); emit = np.zeros(len(P), bool)
        opacity = np.ones(len(P))
        order = np.argsort(O, kind='stable'); cuts = np.flatnonzero(np.diff(O[order])) + 1
        for idx in np.split(order, cuts):
            p = prims[O[idx[0]]]
            n = p.normals(P[idx], F[idx]); N[idx] = n
            np_ = n * np.array([1, 1, 1 / ZS]); np_ /= np.linalg.norm(np_, axis=1, keepdims=True)
            t = np.stack([-np_[:, 1], np_[:, 0]], 1); L = np.linalg.norm(t, axis=1)
            u = np.where(L > 0.05, (P[idx, :2] * t).sum(1) / np.maximum(L, 1e-6), P[idx, 0])
            r = p.mat(P[idx], u)
            if isinstance(r, tuple): alb[idx], M[idx] = r
            else: alb[idx] = r
            glass[idx] = getattr(p.mat, 'glass', False); emit[idx] = getattr(p.mat, 'emit', False)
            opacity[idx] = getattr(p.mat, 'opacity', 1.0)          # below 1 for a see-through material
        Np = N * np.array([1, 1, 1 / ZS]); Np /= np.linalg.norm(Np, axis=1, keepdims=True)
        start = P + N / np.linalg.norm(N, axis=1, keepdims=True) * 0.03
        ndl = np.clip(Np @ SUN, 0, 1)
        vis = np.zeros(len(P)); litp = np.flatnonzero(ndl > 0)
        for j in SUN_JITTER:
            vis[litp] += ~occlusion(occluders, start[litp], to_world(norm(SUN + j)), 1e6)
        vis /= len(SUN_JITTER)
        # ambient occlusion: one sample per 4x pixel, object and face
        key = ((jj // ss) * w + (ii // ss)).astype(np.int64) * 1000000 + O * 64 + F % 64
        _, rep, inv = np.unique(key, return_index=True, return_inverse=True)
        acc = np.zeros(len(rep)); tot = np.zeros(len(rep))
        g = np.pi * (3 - 5 ** 0.5)
        for i in range(NAOS):
            z = 1 - 2 * (i + 0.5) / NAOS; r = (1 - z * z) ** 0.5
            dp = np.array([r * np.cos(g * i), r * np.sin(g * i), z])
            wgt = np.clip(Np[rep] @ dp, 0, None)
            sel = np.flatnonzero(wgt > 0.05)
            blk = occlusion(occluders, start[rep[sel]], to_world(dp), 5.0)
            if dp[2] < 0: blk = blk | (start[rep[sel], 2] < 0.3)       # the earth itself
            acc[sel] += wgt[sel] * blk; tot[sel] += wgt[sel]
        ao = (1 - 0.85 * acc / np.maximum(tot, 1e-6))[inv]
        sky = lin((170, 196, 235)); warm = lin((255, 238, 212))
        amb = (0.30 + 0.24 * np.clip(Np[:, 2], 0, 1))[:, None] * (sky * 0.6 + 0.45)
        bounce = (0.10 * np.clip(1 - Np[:, 2], 0, 1))[:, None] * lin((200, 170, 130))
        light = (amb + bounce) * ao[:, None] ** 1.3 + (1.22 * ndl * vis)[:, None] * warm * (0.75 + 0.25 * ao[:, None])
        c = alb * light
        c = np.where(glass[:, None], alb * (0.55 + 0.35 * ao + 0.35 * vis * ndl)[:, None], c)
        c = np.where(emit[:, None], alb, c)
        col[jj, ii] = srgb(c * 1.04); msk[jj, ii] = M; cov[jj, ii] = opacity
    def blocks(z): return z.reshape((h, ss, w, ss) + z.shape[2:]).swapaxes(1, 2).reshape((h, w, ss * ss) + z.shape[2:])
    c = blocks(col); v = blocks(cov); m = blocks(msk)
    n = v.sum(2); alpha = n / (ss * ss)
    masked = ((m > 0).sum(2) * 2 > n) & (n > 0)
    use = np.where(masked[..., None], m > 0, v > 0)
    colour = (c * use[..., None]).sum(2) / np.maximum(use.sum(2), 1)[..., None]
    best = np.take_along_axis(m, (m > 0).argmax(2)[..., None], 2)[..., 0]
    return colour, alpha, np.where(masked, best, 0).astype(np.uint8)
