"""The original sprites of ogfx1_base: pixels, offsets, palette indices and recolour tables."""
import re, struct, sys
from functools import lru_cache
from pathlib import Path
import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
from grf import Grf, PAL, source

PALARR = np.array(PAL + [(0, 0, 0)] * (256 - len(PAL)), float)
# animated entries are black in the static palette; typical values for previews and exposure
for _i, _c in zip(range(0xF5, 0xFF), [(32, 68, 112), (36, 72, 116), (40, 76, 120), (44, 80, 124), (48, 84, 128)] * 2): PALARR[_i] = _c
for _i, _c in zip(range(0xF1, 0xF5), [(252, 228, 128), (120, 96, 40), (120, 96, 40), (252, 228, 128)]): PALARR[_i] = _c
for _i, _c in zip(range(0xE8, 0xEF), [(252, 60, 0), (252, 84, 0), (252, 108, 0), (252, 124, 0), (252, 148, 0), (252, 172, 0), (252, 196, 0)]): PALARR[_i] = _c
for _i, _c in zip(range(0xE3, 0xE8), [(76, 24, 8), (108, 44, 24), (144, 72, 52), (176, 108, 84), (212, 148, 128)]): PALARR[_i] = _c
GRFNAME = 'ogfx1_base'

@lru_cache(None)
def grf(name=GRFNAME): return Grf(str(source(ROOT / 'build/vibegfx/opengfx', name)))

def resolve(sprite):
    """(grf name, id in its sprite section) of a SpriteID of ogfx1_base, or of a ('grf name', id) pair."""
    if isinstance(sprite, tuple): return sprite
    return GRFNAME, grf().index[sprite]

def label(sprite):
    return f'{sprite[0]}:{sprite[1]}' if isinstance(sprite, tuple) else f'{sprite:#x}'

@lru_cache(None)
def original(sprite):
    """(rgba, x_offs, y_offs) of a SpriteID at 1x, or None."""
    name, i = resolve(sprite); g = grf(name)
    if i is None or i not in g.sprites: return None
    es = g.sprites[i]
    e = next((e for e in es if e[1] == 0 and e[0] & 7 != 4), None) or next(e for e in es if e[1] == 0)
    im, xo, yo = g.decode(e)
    return np.array(im), xo, yo

@lru_cache(None)
def indices(sprite):
    name, i = resolve(sprite); g = grf(name)
    if not any(e[0] & 7 == 4 and e[1] == 0 for e in g.sprites[i]): return None
    return np.array(g.indices(i)[0])

@lru_cache(None)
def recolour(sprite):
    """The 256 entry table of a recolour sprite."""
    d = grf().d; p = 15; n = 0
    while True:
        num, = struct.unpack_from('<I', d, p)
        if num == 0: raise KeyError(sprite)
        if n == sprite:
            r = d[p + 5:p + 5 + num]
            return np.frombuffer(r[-256:], np.uint8)
        n += 1; p += 5 + num

@lru_cache(None)
def sprite_constants():
    out = {}
    for line in open(ROOT / 'src/table/sprites.h'):
        m = re.match(r'static const (?:SpriteID|PaletteID) (\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)\b', line)
        if m: out[m[1]] = int(m[2], 0)
    return out

@lru_cache(None)
def town_entries():
    """Every entry of the town drawing table: (ground, ground palette, building, building palette, dx, dy, sx, sy, sz)."""
    s = (ROOT / 'src/table/town_land.h').read_text()
    s = s[s.index('_town_draw_tile_data'):]; s = s[:s.index('};')]
    c = sprite_constants()
    def val(t): return 0 if t == 'PAL_NONE' else int(t, 0) if t[0].isdigit() else c[t]
    return [tuple(val(x) for x in m) for m in
            re.findall(r'M\(\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),', s)]

def as_drawn(rgb, mask, table=None):
    """What the game shows for colour + mask, optionally through a recolour table (as the 32bpp blitter does)."""
    out = np.array(rgb, float); m = mask > 0
    if m.any():
        idx = mask[m]
        if table is not None: idx = table[idx]
        out[m] = np.clip(PALARR[idx] * (np.array(rgb, float)[m].max(-1, keepdims=True) / 128), 0, 255)
    return out
