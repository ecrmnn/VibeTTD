"""Entry point: render the registered scenes to media/vibegfx/art/touchup/.

    cd media/vibegfx
    ../../build/vibegfx/venv/bin/python -m kit.render [name or 0xSPRITE ...]    (no arguments: everything)

Scene definitions live in the modules of media/vibegfx/town/ and
register themselves with @scene.
"""
import importlib, json, os, pkgutil, sys, time
from multiprocessing import Pool
from pathlib import Path
import numpy as np
from PIL import Image
from scipy import ndimage
from . import rt
from .originals import ROOT, PALARR, original, as_drawn, resolve, label
from .scene import Scene

OUT = ROOT / 'media/vibegfx/art/touchup'
# every folder of scene definitions next to the kit
PACKAGES = sorted(p.parent.name for p in (ROOT / 'media/vibegfx').glob('*/__init__.py') if p.parent.name != 'kit')
SCENES = {}
LUMA = np.array([0.299, 0.587, 0.114])

class Def:
    def __init__(self, name, fn, sprites, dx, dy, box, expose, original_frame):
        self.original_frame = original_frame
        self.name, self.fn, self.sprites, self.dx, self.dy, self.box, self.expose = name, fn, sprites, dx, dy, box, expose

def scene(name, sprites, dx=0, dy=0, box=(16, 16, 64), expose=1.0, original_frame=()):
    """Register a scene function fn(sc, stage, **options).

    sprites maps a SpriteID to (layer, stage[, options]) where layer is 'building' or 'ground'.
    dx, dy are the offsets of the building sprite in src/table/town_land.h and box its extents there.
    expose scales the brightness target (1.0 = as bright as the original sprite).
    An 'expose' option of a single sprite overrides it.
    A 'gain' option multiplies the render by a fixed factor instead, for the tiles of a large building, which
    would otherwise be exposed one by one and show seams.
    Sprites in original_frame keep the exact size and offsets of the original, which the game needs when it
    places another sprite relative to them (child sprites such as lifts).
    """
    def add(fn):
        SCENES[name] = Def(name, fn, sprites, dx, dy, box, expose, original_frame)
        return fn
    return add

def load():
    sys.path.insert(0, str(ROOT / 'media/vibegfx'))
    for pkg in PACKAGES:
        p = importlib.import_module(pkg)
        for m in pkgutil.iter_modules(p.__path__): importlib.import_module(f'{pkg}.{m.name}')

def diamond(left, top, w, h):
    """Pixels of a flat tile inside the window; the game's tile shape, which joins up without gaps."""
    yy, xx = np.mgrid[top:top + h, left:left + w]
    half = 2 * (np.minimum(yy, 126 - yy) + 1)
    return (yy >= 0) & (yy <= 126) & (np.abs(xx + 0.5) < half)

def window(prims, tile):
    V = np.concatenate([p.V for p in prims])
    px = (V[:, 1] - V[:, 0]) * 8; py = (V[:, 0] + V[:, 1]) * 4 - V[:, 2] * 4
    if tile: px = np.r_[px[V[:, 2] > 0.01], -128, 128]; py = np.r_[py[V[:, 2] > 0.01], 0, 127]
    l, t = int(np.floor(px.min())) - 1, int(np.floor(py.min())) - 1
    return l, t, int(np.ceil(px.max())) + 1 - l, int(np.ceil(py.max())) + 1 - t

def render_layer(sc, layer):
    """(colour 0..255, alpha 0..1, mask, left, top) of one layer, in screen pixels relative to the tile."""
    prims = [p for p in sc.prims if p.layer == layer]
    if not prims: return None
    tile = [p for p in prims if getattr(p, 'tile', False)]
    left, top, w, h = window(prims, bool(tile))
    col, a, m = rt.trace(prims, sc.prims, left, top, w, h)
    if tile:
        D = diamond(left, top, w, h)
        rest = [p for p in prims if not getattr(p, 'tile', False)]
        oa = rt.trace(rest, [], left, top, w, h)[1] if rest else np.zeros_like(a)
        has = a > 0.3
        near = ndimage.distance_transform_edt(~has, return_distances=False, return_indices=True)
        col = np.where(has[..., None], col, col[near[0], near[1]])
        m = np.where(has, m, m[near[0], near[1]])
        a = np.where(D, 1.0, np.where(oa > 0, np.minimum(a, oa), 0.0))
    return col * 255, a, m.astype(np.uint8), left, top

def target_luma(sprite):
    o = original(sprite)
    if o is None: return None
    im = o[0]; l = im[..., :3] @ LUMA
    sel = (im[..., 3] > 0) & (l > 22)            # ignore the drawn black holes and shadows
    return float(l[sel].mean()) if sel.any() else None

def lit_in_original(sprite, left, top, shape):
    """Which pixels of a ground render show lit ground in the original, not a drawn shadow or black hole."""
    o = original(sprite)
    out = np.zeros(shape, bool)
    if o is None: return out
    im, xo, yo = o
    lit = np.repeat(np.repeat((im[..., 3] > 0) & (im[..., :3] @ LUMA > 22), 4, 0), 4, 1)
    x, y = xo * 4 - 4 - left, yo * 4 - top
    h, w = lit.shape
    x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + w, shape[1]), min(y + h, shape[0])
    if x1 > x0 and y1 > y0: out[y0:y1, x0:x1] = lit[y0 - y:y1 - y, x0 - x:x1 - x]
    return out

def expose(col, a, m, target, only=None):
    """Scale the brightness so the sprite averages the target, keeping most of the contrast."""
    sel = a > 0.5
    if only is not None and (sel & only).sum() > 100: sel &= only
    if target is None or not sel.any(): return col
    for _ in range(3):
        cur = (as_drawn(col, m)[sel] @ LUMA).mean()
        g = float(np.clip(target / max(cur, 1), 0.6, 1.5))
        mean = col[sel].mean(0)
        col = np.clip(mean * g + (col - mean) * g ** 0.7, 0, 255)
    return col

def stored(col, m):
    """RGB to store: for masked pixels max(r, g, b) is the brightness applied to the palette colour."""
    out = col.copy(); sel = m > 0
    if sel.any():
        idx = m[sel]; c = out[sel]; mx = np.maximum(c.max(1), 1)
        v = np.where(idx >= 0xE3, 128, np.clip(128 * mx / np.maximum(PALARR[idx].max(1), 1), 0, 255))
        out[sel] = c * (v / mx)[:, None]
    return out

def check_box(d, sc, sprite):
    V = np.concatenate([p.V for p in sc.prims if p.layer == 'building'])
    over = max(d.dx - V[:, 0].min(), d.dy - V[:, 1].min(), V[:, 0].max() - d.dx - d.box[0], V[:, 1].max() - d.dy - d.box[1])
    tile = max(-V[:, 0].min(), -V[:, 1].min(), V[:, 0].max() - 16, V[:, 1].max() - 16)
    msg = []
    if tile > 1.2: msg.append(f'{tile:.1f} outside the tile')
    o = original(sprite)
    if o is not None:
        high = (V[:, 2] * 4 - (V[:, 0] + V[:, 1]) * 4).max()                 # how far up the screen it reaches
        was = -(o[2] + d.dx + d.dy) * 4
        if high > was + 40: msg.append(f'reaches {(high - was) / 4:.0f} px higher than the original')
    if msg: print(f'  note {d.name} {label(sprite)}: {", ".join(msg)} (footprint excess over box {over:.1f})', flush=True)

def render_sprite(job):
    name, sprite = job
    d = SCENES[name]; spec = d.sprites[sprite]
    layer, stage = spec[0], spec[1]; opts = spec[2] if len(spec) > 2 else {}
    opts = dict(opts); bright = opts.pop('expose', d.expose); gain = opts.pop('gain', None)
    sc = Scene()
    d.fn(sc, stage, **opts)
    res = render_layer(sc, layer)
    if res is None: print(f'{name} {label(sprite)}: nothing in layer {layer}'); return
    col, a, m, left, top = res
    t = target_luma(sprite)
    only = lit_in_original(sprite, left, top, a.shape) if layer == 'ground' else None
    col = expose(col, a, m, None if t is None else t * bright, only) if gain is None else np.clip(col * gain, 0, 255)
    if layer == 'building': check_box(d, sc, sprite)
    rgba = np.dstack([stored(col, m), a * 255])
    rgba = np.clip(rgba + 0.5, 0, 255).astype(np.uint8); rgba[rgba[..., 3] == 0] = 0
    m = np.where(rgba[..., 3] > 0, m, 0)
    ys, xs = np.nonzero(rgba[..., 3]); y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    rgba = rgba[y0:y1, x0:x1]; m = m[y0:y1, x0:x1]
    # the game's tile sprites sit one 1x pixel to the right of the true projection, so everything does
    dx, dy = (d.dx, d.dy) if layer == 'building' else (0, 0)
    offs = {'x_offs': int(left + x0 + 4 - (dy - dx) * 8), 'y_offs': int(top + y0 - (dx + dy) * 4)}
    if sprite in d.original_frame:
        o, xo, yo = original(sprite)
        canvas = Image.new('RGBA', (o.shape[1] * 4, o.shape[0] * 4)); mc = Image.new('L', canvas.size)
        at = (offs['x_offs'] - xo * 4, offs['y_offs'] - yo * 4)
        canvas.paste(Image.fromarray(rgba, 'RGBA'), at); mc.paste(Image.fromarray(m.astype(np.uint8), 'L'), at)
        rgba = np.array(canvas); m = np.array(mc); offs = {'x_offs': xo * 4, 'y_offs': yo * 4}
    grfname, sid = resolve(sprite)
    stem = OUT / grfname / str(sid)
    stem.parent.mkdir(parents=True, exist_ok=True)
    def save(array, mode, path):         # atomically, as others may be packing at the same time
        Image.fromarray(array, mode).save(f'{path}.tmp', 'PNG'); os.replace(f'{path}.tmp', path)
    mp = Path(f'{stem}.mask.png')
    if m.any(): save(m.astype(np.uint8), 'L', mp)
    else: mp.unlink(missing_ok=True)
    Path(f'{stem}.json').write_text(json.dumps(offs) + '\n')
    save(rgba, 'RGBA', f'{stem}.png')

def main(args):
    load()
    jobs = []
    for name, d in SCENES.items():
        for s in d.sprites:
            if not args or name in args or label(s) in args or name.split('_')[0] in args: jobs.append((name, s))
    t = time.time()
    with Pool(int(os.environ.get('VGFX_PROCS', 2)), initializer=load) as p: p.map(render_sprite, jobs, chunksize=1)
    print(f'{len(jobs)} sprites in {time.time() - t:.0f} s')

if __name__ == '__main__':
    from kit import render
    render.main(sys.argv[1:])
