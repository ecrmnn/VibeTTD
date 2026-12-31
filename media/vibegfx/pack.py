"""Build the VibeGFX graphics set: OpenGFX plus 32bpp sprites at 4x and every smaller zoom level.

Art is read from ART/<layer>/<grf name>/<id>.png, where later layers win over earlier ones and id is the
number in the sprite section of the GRF. The PNG is RGBA at 4x. Optional files next to it:
  <id>.mask.png  mode L, same size: palette index for pixels that must be recoloured or animated, else 0
  <id>.json      {"x_offs": .., "y_offs": ..} at 4x; the default is 4 times the offsets of the original
Usage: pack.py OPENGFX_DIR ART_DIR OUT_DIR [layer ...]
"""
import ctypes, hashlib, json, struct, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image
sys.path.insert(0, str(Path(__file__).resolve().parent))
from grf import Grf, source
from upscale import palette

HERE = Path(__file__).resolve().parent
ZOOM = [1, 2, 0, 3, 4, 5]           # GRF zoom numbers for 4x, 2x, 1x, 1/2, 1/4, 1/8
GRFS = ['ogfx1_base', 'ogfxc_arctic', 'ogfxh_tropical', 'ogfxt_toyland', 'ogfxi_logos', 'ogfxe_extra']
PALETTE = palette(False)
_lib = None

def lib():
    global _lib
    if _lib is None:
        _lib = ctypes.CDLL(str(HERE.parents[1] / 'build/vibegfx/codec.dylib'))
        for f in (_lib.Chunk, _lib.Compress): f.restype = ctypes.c_size_t
        _lib.Compress.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p]
        _lib.Chunk.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.c_int, ctypes.c_char_p, ctypes.c_int]
    return _lib

def entry(sid, zoom, px, xo, yo):
    h, w = px.shape[:2]
    out = ctypes.create_string_buffer(h * 12 + w * h * 9 + 16)
    raw = px.tobytes()
    wide = 0
    n = lib().Chunk(raw, w, h, out, 0)
    if n > 65535: wide = 1; n = lib().Chunk(raw, w, h, out, 1)
    comp = ctypes.create_string_buffer(n + n // 64 + 64)
    c = lib().Compress(out.raw[:n], n, comp)
    body = struct.pack('<BBHHhhI', 0x0F, zoom, h, w, xo, yo, n) + comp.raw[:c]
    return struct.pack('<II', sid, len(body)) + body

def shrink(px, xo, yo, f):
    """Area average with premultiplied alpha, aligned to the grid of the smaller zoom level."""
    x0, y0 = xo // f, yo // f
    h, w = px.shape[:2]
    pl, pt = xo - x0 * f, yo - y0 * f
    W, H = -(-(w + pl) // f), -(-(h + pt) // f)
    big = np.zeros((H * f, W * f, 5), np.uint8); big[pt:pt + h, pl:pl + w] = px
    b = big.reshape(H, f, W, f, 5).transpose(0, 2, 1, 3, 4).reshape(H, W, f * f, 5)
    a = b[..., 3:4].astype(float); s = a.sum(2)
    m = b[..., 4]; mw = (m > 0) * a[..., 0]
    # A masked pixel shows palette[mask], and its RGB only says how bright: average what is shown.
    top = b[..., :3].max(-1).astype(float)
    top = np.where(top == 0, 128, top)
    shown = np.where(m[..., None] > 0, np.minimum(PALETTE[m] * top[..., None] / 128, 255), b[..., :3])
    rgb = (shown * a).sum(2) / np.maximum(s, 1)
    al = s / (f * f)
    masked = mw.sum(2) * 2 > s[..., 0]
    idx = np.where(masked, np.take_along_axis(m, (m > 0).argmax(2)[..., None], 2)[..., 0], 0)
    bright = (top * mw).sum(2) / np.maximum(mw.sum(2), 1)
    hue = rgb / np.maximum(rgb.max(-1, keepdims=True), 1)
    rgb = np.where(masked[..., None], hue * bright[..., None], rgb)
    out = np.concatenate([rgb, al, idx[..., None]], -1)
    out[al[..., 0] < 1] = 0
    return np.clip(out + 0.5, 0, 255).astype(np.uint8), x0, y0

def build(job):
    sid, path, xo, yo = job
    p = Path(path); im = np.asarray(Image.open(p).convert('RGBA'))
    side = p.with_suffix('.json')
    if side.exists(): o = json.loads(side.read_text()); xo, yo = o['x_offs'], o['y_offs']
    mp = p.with_suffix('.mask.png')
    m = np.asarray(Image.open(mp).convert('L')) if mp.exists() else np.zeros(im.shape[:2], np.uint8)
    if m.shape != im.shape[:2]: raise ValueError(f'{mp}: size differs from the sprite')
    px = np.dstack([im, m]).copy(); px[px[..., 3] == 0] = 0
    out = [entry(sid, 1, px, xo, yo)]
    h, w = px.shape[:2]
    for k, z in enumerate(ZOOM[1:], 1):
        f = 2 ** k
        # The game makes a sprite as large as its largest zoom level, so a smaller one must not be rounded outwards:
        # menus would get bigger buttons. Levels left out here are made by the game. 2x and 1x are exact for all
        # sprites with the size of the original, and off by less than one pixel of 1x for the others.
        if f > 4 and (xo % f or yo % f or w % f or h % f): continue
        out.append(entry(sid, z, *shrink(px, xo, yo, f)))
    return sid, b''.join(out)

def main():
    src, art, dst = map(Path, sys.argv[1:4]); layers = sys.argv[4:] or ['upscaled', 'touchup']
    so = HERE.parents[1] / 'build/vibegfx/codec.dylib'
    if not so.exists() or so.stat().st_mtime < (HERE / 'codec.c').stat().st_mtime:
        subprocess.run(['cc', '-O2', '-shared', '-o', so, HERE / 'codec.c'], check=True)
    dst.mkdir(parents=True, exist_ok=True); md5 = {}
    with ProcessPoolExecutor(8) as ex:
        # vibettd.grf is not one of the files of a set, but the game takes it from the folder of the set when it is there
        for name in GRFS + ['vibettd']:
            g = Grf(str(source(src, name))); jobs = []
            for sid, es in g.sprites.items():
                ps = [q for l in layers if (q := art / l / name / f'{sid}.png').exists()]
                e = next((e for e in es if e[1] == 0), None)
                if ps and e: jobs.append((sid, str(ps[-1]), e[4] * 4, e[5] * 4))
            new = dict(ex.map(build, jobs, chunksize=16))
            data = g.d[:g.section] + b''.join(r + new.get(s, b'') for s, r in g.raw.items()) + b'\0\0\0\0'
            f = dst / f'{name.replace("ogfx", "vibegfx")}.grf'; f.write_bytes(data)
            if name != 'vibettd': md5[name] = (f.name, hashlib.md5(data[:g.section]).hexdigest())  # the game only checks the data section
            print(f'{f.name}: {len(new)} of {len(g.sprites)} sprites at 4x, {len(data) / 1e6:.1f} MB', flush=True)
    keys = dict(zip(['base', 'arctic', 'tropical', 'toyland', 'logos', 'extra'], GRFS))
    (dst / 'vibegfx.obg').write_text('[metadata]\nname        = VibeGFX-upscaled\nshortname   = VGFU\nversion     = 1\npalette     = DOS\nblitter     = 32bpp\n'
        'description = OpenGFX 8.0 at 4x resolution, partly redrawn. GNU General Public License version 2.\n\n[files]\n'
        + ''.join(f'{k} = {md5[n][0]}\n' for k, n in keys.items()) + '\n[md5s]\n' + ''.join(f'{f} = {h}\n' for f, h in md5.values())
        + '\n[origin]\ndefault = Build it with media/vibegfx/pack.py.\n')

if __name__ == '__main__': main()
