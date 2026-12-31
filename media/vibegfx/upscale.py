"""The "upscaled" layer of VibeGFX: every sprite of OpenGFX at 4x, faithful to the original.

Usage, from the repository root, with a Python that has Pillow, numpy and scipy:
  python media/vibegfx/upscale.py                    regenerate media/vibegfx/art/upscaled
  python media/vibegfx/upscale.py GRF:ID [...]       only these sprites, for example ogfx1_base:3981
  python media/vibegfx/upscale.py verify             check the result against the originals

The input is build/vibegfx/opengfx/*.grf, the output is what pack.py reads. Each sprite gets one of these methods:
  tile   ground and slopes: outline from the geometry of the tile, texture continued across the edges
  paint  everything else in the world: a small network (upscale_net.npz) draws straight edges, then the
         dithering of the original is put back as soft grain
  smooth like paint without the grain, for faces, large vehicles and pictures
  pixel  icons, cursors, signals, road and rail vehicles and other small sprites: Scale2x twice, only original colours

Pieces which lie on part of a tile (river banks, canal dikes, shores, lengths of track) and aqueducts are also
extended to the geometry of the tile's edge. Smoothing alone stops short of it, which shows as a thin line.

Where the game recolours or animates a sprite, <id>.mask.png holds the palette index of those pixels, and the
brightness of the pixel is stored as max(r, g, b), with 128 for the unchanged palette colour.
"""
import os
os.environ['VECLIB_MAXIMUM_THREADS'] = os.environ['OPENBLAS_NUM_THREADS'] = os.environ['OMP_NUM_THREADS'] = '1'

import collections, json, re, struct, sys, time
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.ndimage import binary_dilation, binary_erosion, distance_transform_edt, gaussian_filter, maximum_filter, minimum_filter, uniform_filter, zoom

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
from grf import Grf, PAL, source

SOURCE = ROOT / 'build/vibegfx/opengfx'
OUTPUT = ROOT / 'media/vibegfx/art/upscaled'
GRFS = ['ogfx1_base', 'ogfxc_arctic', 'ogfxh_tropical', 'ogfxt_toyland', 'ogfxi_logos', 'ogfxe_extra', 'vibettd']
PROCESSES = 5
SMALL = 24          # sprites smaller than this in both directions are treated as pixel art

LUMA = np.array([0.299, 0.587, 0.114], np.float32)

COMPANY = set(range(0xC6, 0xCE))
ANIMATED = set(range(0xE3, 0xFF))
STRUCTURE = set(range(0x46, 0x50))                                        # PALETTE_TO_STRUCT_*
CHURCH = {0x69, 0x6A, 0x6D, 0x6E, 0x72, 0x74, 0x76, 0x77, 0x78, 0x7B}     # PALETTE_CHURCH_*
BARE_LAND = {0x1C, 0x1D, 0x1E, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x5A, 0x5D, 0x5E}  # PALETTE_TO_BARE_LAND
EVERYTHING = set(range(1, 256))                                           # PALETTE_SEL_TILE_*

# Action 5 types in the extra set with foundations, canals, shores, aqueducts, rocks and bridge decks.
TERRAIN = {0x06, 0x08, 0x0D, 0x12, 0x1A, 0x1B}

# SpriteIDs in the base set, see src/table/sprites.h.
FONTS = range(2, 674)
MAPGEN = range(4845, 4883)
SELECTION = range(752, 771)
GUI = [range(674, 752), range(774, 775), range(1251, 1275), range(1291, 1301), range(1309, 1313), range(2429, 2437),
       range(2593, 2601), range(4077, 4090)]
NEWSPAPER = range(4793, 4845)
FACES = range(805, 990)
RAIL_AND_ROAD = [range(1005, 1063), range(1087, 1145), range(1169, 1227), range(1313, 1406)]
VEHICLES = range(2905, 3906)

# Representative colours of the animated palette entries, see _extra_palette_values in src/table/palettes.h.
def animated_palette(toyland):
    water = [(28, 108, 124), (32, 112, 128), (36, 116, 132), (40, 120, 136), (44, 124, 140)] if toyland else \
            [(32, 68, 112), (36, 72, 116), (40, 76, 120), (44, 80, 124), (48, 84, 128)]
    glitter = [(92, 164, 184) if toyland else (72, 100, 144)] * 5
    fizzy = [(76, 24, 8), (108, 44, 24), (144, 72, 52), (176, 108, 84), (212, 148, 128)]
    fire = [(252, 60, 0), (252, 84, 0), (252, 108, 0), (252, 124, 0), (252, 148, 0), (252, 172, 0), (252, 196, 0)]
    lights = [(255, 0, 0), (128, 0, 0), (240, 208, 0), (24, 24, 24), (24, 24, 24), (24, 24, 24)]
    return fizzy + fire + lights + water + glitter

def palette(toyland):
    p = np.array(PAL, np.float32)
    p[0xE3:0xFF] = animated_palette(toyland)
    return p

# ---------------------------------------------------------------------------------------------------------------
# What each sprite is.

def real_sprite_uses(g, name):
    """For each id in the sprite section: the places of the GRF that use it, as (action, type or SpriteID, index)."""
    d = g.d; p = 15; n = 0; uses = collections.defaultdict(list); queue = collections.deque()
    landscape = []; block = []
    if name[:5] in ('ogfxc', 'ogfxh', 'ogfxt'):
        src = (ROOT / 'src/table/landscape_sprite.h').read_text()
        key = {'ogfxc': 'arctic', 'ogfxh': 'tropic', 'ogfxt': 'toyland'}[name[:5]]
        body = src.split(f'_landscape_spriteindexes_{key}[] = {{')[1].split('};')[0]
        for a, b in re.findall(r'\{\s*(0x[0-9A-Fa-f]+),\s*(0x[0-9A-Fa-f]+)\s*\}', body):
            landscape += range(int(a, 16), int(b, 16) + 1)
    while True:
        num, = struct.unpack_from('<I', d, p)
        if num == 0: break
        t = d[p + 4]; b = d[p + 5:p + 5 + num]
        ref = struct.unpack_from('<I', d, p + 5)[0] if t == 0xFD else None
        if name == 'ogfx1_base': uses[ref].append(('base', n, n))
        elif name == 'ogfxi_logos': uses[ref].append(('base', 4793 + n, n))
        elif landscape:
            if n < len(landscape): uses[ref].append(('base', landscape[n], n))
        elif queue:
            use = queue.popleft()
            if ref is not None:
                uses[ref].append(use)
                if use[0] == 'a1': block.append(ref)
        elif t == 0xFF and b:
            q = 1
            def extended():
                nonlocal q
                v = b[q]; q += 1
                if v == 0xFF: v, = struct.unpack_from('<H', b, q); q += 2
                return v
            if b[0] == 0x05:
                typ = b[q]; q += 1
                count = extended()
                offset = extended() if typ & 0x80 else 0
                queue.extend(('a5', typ & 0x7F, offset + i) for i in range(count))
            elif b[0] == 0x0A:
                sets = b[q]; q += 1
                for _ in range(sets):
                    count = b[q]; first, = struct.unpack_from('<H', b, q + 1); q += 3
                    queue.extend(('base', first + i, i) for i in range(count))
            elif b[0] == 0x01:
                feature = b[1]; sets = b[2]; q = 3
                block = []
                if sets == 0 and len(b) > 4: # Extended form: the first set, then the number of sets.
                    extended(); sets = extended()
                count = sets * extended()
                queue.extend(('a1', feature, i) for i in range(count))
            elif b[0] == 0x03 and b[1] == 5:
                # Which kind of water graphics the sprites of the preceding action 1 are.
                for sid in block: uses[sid].append(('canal', b[3], 0))
            elif b[0] == 0x12:
                for i in range(b[1]):
                    count = b[3 + i * 4]
                    queue.extend(('font', b[2 + i * 4], j) for j in range(count))
        n += 1; p += 5 + num
    return uses

def table_recolours():
    """SpriteIDs which the tables in src/table draw with a structure or church palette."""
    header = (ROOT / 'src/table/sprites.h').read_text()
    exprs = dict(re.findall(r'\b(SPR_\w+|\w+_SPRITE_COUNT)\s*=\s*([^;]+);', header))
    exprs.update(re.findall(r'^#define\s+(SPR_\w+)\s+(\w+)\s*$', header, re.M))

    @lru_cache(None)
    def value(e, depth=0):
        total = 0
        for term in e.split('+'):
            term = term.strip().split('|')[0].strip()
            if re.fullmatch(r'0x[0-9A-Fa-f]+|\d+', term): total += int(term, 0)
            elif term in exprs and depth < 40:
                v = value(exprs[term], depth + 1)
                if v is None: return None
                total += v
            else: return None
        return total

    found = {'structure': set(), 'church': set()}
    pattern = re.compile(r'(\bSPR_\w+(?:\s*\+\s*\d+)?|\b0x[0-9A-Fa-f]+|\b\d+)(?:\s*\|\s*\(\s*1U?\s*<<\s*\w+\s*\))?\s*,\s*PALETTE_(TO_STRUCT|CHURCH)_\w+')
    for f in sorted((ROOT / 'src/table').glob('*_land.h')):
        for sprite, kind in pattern.findall(f.read_text()):
            v = value(sprite)
            if v is not None: found['church' if kind == 'CHURCH' else 'structure'].add(v)
    return found

def catalogue():
    """One record for every sprite: what to do with it and why."""
    recolour = table_recolours(); jobs = []
    for name in GRFS:
        g = Grf(str(source(SOURCE, name))); uses = real_sprite_uses(g, name)
        for sid, es in g.sprites.items():
            u = uses.get(sid, [])
            e = next((e for e in es if e[1] == 0), None)
            job = {'grf': name, 'sid': sid, 'skip': None, 'style': None, 'mask': set()}
            jobs.append(job)
            if e is None: job['skip'] = 'no 1x version'; continue
            h, w, xo, yo = e[2:6]
            job.update(w=w, h=h, xo=xo, yo=yo)
            base = {x for a, x, _ in u if a == 'base'}
            a5 = {(x, i) for a, x, i in u if a == 'a5'}
            types = {x for x, _ in a5}
            def within(*ranges): return any(i in r for i in base for r in ranges)
            if any(x[1] != 0 for x in es): job['skip'] = 'has a 2x version'
            elif any(a == 'font' for a, _, _ in u) or within(FONTS): job['skip'] = 'font glyph'
            elif within(MAPGEN): job['skip'] = 'map generator'
            elif name == 'vibettd' and sid > 10: job['skip'] = 'font glyph'
            if job['skip']: continue
            mask = COMPANY | ANIMATED
            if base & recolour['structure'] or 0x1B in types: mask |= STRUCTURE
            if base & recolour['church']: mask |= CHURCH
            if within(*RAIL_AND_ROAD) or types & {0x0B, 0x0F, 0x19}: mask |= BARE_LAND
            if within(SELECTION) or 0x13 in types or any(t == 0x15 and i < 12 for t, i in a5): mask |= EVERYTHING
            job['mask'] = mask
            if within(*GUI) or within(NEWSPAPER) or 0x15 in types: style = 'pixel'
            elif within(SELECTION): style = 'pixel'
            elif types & TERRAIN or any(a == 'a1' and x == 5 for a, x, _ in u): style = 'paint'    # pieces of terrain
            elif max(w, h) < SMALL: style = 'pixel'
            elif within(VEHICLES) or any(a == 'a1' and x < 4 for a, x, _ in u): style = 'pixel' if max(w, h) < 40 else 'smooth'
            elif within(FACES) or 0x16 in types: style = 'smooth'
            else: style = 'paint'
            if name == 'vibettd' and sid > 8: style = 'pixel'      # the button and the cursor
            job['style'] = style
            # Pieces that lie on the ground of a tile, and so have to join up with its edges.
            job['deck'] = 0x12 in types # Aqueducts
            # Canal dikes (kind 2 and the last of the action 5 ones) and river banks (kind 6) lie on the ground too.
            job['ground'] = (0x0D in types or any(t == 0x08 and 52 <= i < 64 for t, i in a5) or within(*RAIL_AND_ROAD)
                             or any(a == 'canal' and x in (2, 6) for a, x, _ in u))
    return jobs

# ---------------------------------------------------------------------------------------------------------------
# Geometry of the ground tiles.

HEIGHTS = [(n, e, s, w) for n in range(3) for e in range(3) for s in range(3) for w in range(3)
           if min(n, e, s, w) == 0 and max(abs(n - e), abs(e - s), abs(s - w), abs(w - n)) <= 1]

@lru_cache(None)
def outline(heights):
    """The 4x outline of a flat or sloped tile. Row 0 of the result is 66 pixels above the north corner."""
    n, e, s, w = heights
    pts = [(128, -2 - 32 * n), (256, 62 - 32 * e), (128, 126 - 32 * s), (0, 62 - 32 * w)]
    yy, xx = np.mgrid[-68:196, 0:256] + 0.5
    yy = yy - 0.5
    inside = np.zeros(yy.shape, bool)
    for (x0, y0), (x1, y1) in zip(pts, pts[1:] + pts[:1]):
        if y0 == y1: continue
        cross = (y0 <= yy + 0.5) != (y1 <= yy + 0.5)
        inside ^= cross & (xx < x0 + (yy + 0.5 - y0) * (x1 - x0) / (y1 - y0))
    return inside

def placed(mask, w, h, xo, yo):
    """Cut the part out of an outline that a sprite with the given 1x size and offsets covers."""
    out = np.zeros((h * 4, w * 4), bool)
    top, left = 4 * yo + 68, 4 * (xo + 31)
    y0, y1 = max(0, -top), min(h * 4, mask.shape[0] - top)
    x0, x1 = max(0, -left), min(w * 4, mask.shape[1] - left)
    if y1 > y0 and x1 > x0: out[y0:y1, x0:x1] = mask[y0 + top:y1 + top, x0 + left:x1 + left]
    return out

def find_tile(alpha, xo, yo):
    """Whether the sprite is, or stands on, a tile. Returns (exact, outline at 4x) or None."""
    h, w = alpha.shape
    if w != 64 or xo != -31 or h < 15: return None
    best = None
    for hs in HEIGHTS:
        big = placed(outline(hs), w, h, xo, yo)
        small = big.reshape(h, 4, w, 4).mean((1, 3)) > 0.5
        area = outline(hs).sum() / 16
        if small.sum() < 0.94 * area: continue
        iou = (small & alpha).sum() / max((small | alpha).sum(), 1)
        inside = (small & alpha).sum() / max(small.sum(), 1)
        exact = iou > 0.955
        if exact or inside > 0.985:
            score = (exact, iou if exact else inside + small.sum() * 1e-6)
            if best is None or score > best[0]: best = (score, exact, hs)
    if best is None: return None
    return best[1], best[2]

def widen(mask):
    """Let neighbouring tiles overlap by two screen pixels, so no gaps remain between them."""
    out = mask.copy()
    for d in (1, 2, 3, 4):
        out[:, d:] |= mask[:, :-d]; out[:, :-d] |= mask[:, d:]
    return out

@lru_cache(None)
def outline_rim(heights):
    """The band just inside the edge of a widened tile, on the grid of outline()."""
    wide = widen(outline(heights))
    return wide & ~binary_erosion(wide, iterations=10)

def piece_tile(op, xo, yo):
    """
    Which tile a piece lies on: (heights, 1x tile, 1x pixels on its edge), the last two padded by 3 pixels, or None
    when the sprite does not lie along the edge of any tile.
    """
    if not op.any(): return None
    h, w = op.shape; p = 3
    padded = np.pad(op, p)
    best = None
    # Several shapes of tile can share the edge a piece lies on, so only try the others when neither a flat nor an
    # inclined tile fits: rivers only run over those, and the ends of a bank meet the other edges.
    for common in (True, False):
        for hs in HEIGHTS:
            if (max(hs) == 0 or (max(hs) == 1 and sum(hs) == 2 and hs[0] != hs[2])) != common: continue
            tile = placed(outline(hs), w + 2 * p, h + 2 * p, xo - p, yo - p)
            tile = tile.reshape(h + 2 * p, 4, w + 2 * p, 4).mean((1, 3)) > 0.5
            inside = (padded & binary_dilation(tile)).sum() / op.sum()
            if inside < 0.97: continue
            edge = padded & binary_dilation(~tile, np.ones((3, 3)))
            score = (int(inside * 100), edge.sum())
            if edge.any() and (best is None or score > best[0]): best = (score, hs, tile, edge)
        if best is not None: break
    return None if best is None else best[1:]

def edge_reach(op, xo, yo):
    """
    For a piece lying on part of a tile, such as a river bank, a dike or a length of track: the pixels at 4x it has to
    cover to reach the edge of the tile. Smoothing the staircase of the original alone stops short of the edge, which
    shows the water or ground below as a thin line. Returns None when the sprite does not lie along a tile's edge.
    """
    found = piece_tile(op, xo, yo)
    if found is None: return None
    hs, tile, edge = found
    h, w = op.shape; p = 3
    padded = np.pad(op, p)
    # Continue the piece past the edge, so the smoothing happens outside of the tile.
    beyond = padded | (~tile & binary_dilation(edge, np.ones((3, 3)), iterations=2))
    return silhouette(beyond)[4 * p:-4 * p, 4 * p:-4 * p] & placed(outline_rim(hs), w, h, xo, yo)

def deck_reach(idx, xo, yo):
    """
    Like edge_reach, for an aqueduct: a tile of water and walls at some height, which has to join the next one or the
    water shows the ground below through a thin line. The height follows from where the water and the walls are.
    """
    op = idx != 0; water = (idx >= 0xF5) & (idx <= 0xF9)
    if not water.any(): return None
    h, w = op.shape; p = 3; flat = (0, 0, 0, 0)
    padded = np.pad(op, p)
    wet = np.pad(water, p)
    best = None
    for shift in range(-40, 41):
        tile = placed(outline(flat), w + 2 * p, h + 2 * p, xo - p, yo + shift - p)
        tile = tile.reshape(h + 2 * p, 4, w + 2 * p, 4).mean((1, 3)) > 0.5
        score = min((tile & padded).sum() / 992, (tile & wet).sum() / wet.sum()) # 992 pixels in a whole tile.
        if best is None or score > best[0]: best = (score, shift, tile)
    score, shift, tile = best
    if score < 0.9: return None
    edge = padded & binary_dilation(~tile, np.ones((3, 3)))
    beyond = padded | (~tile & binary_dilation(edge, np.ones((3, 3)), iterations=2))
    return silhouette(beyond)[4 * p:-4 * p, 4 * p:-4 * p] & placed(outline_rim(flat), w, h, xo, yo + shift)

def continue_texture(idx, pal):
    """Fill the pixels around a tile with what a neighbouring tile of the same kind would show there."""
    h, w = idx.shape
    near = distance_transform_edt(idx == 0, return_distances=False, return_indices=True)
    own = idx[near[0], near[1]]
    out = np.where(idx == 0, 0, idx)
    for dx, dy in ((32, 16), (-32, 16), (32, -16), (-32, -16), (0, 32), (0, -32), (64, 0), (-64, 0)):
        if abs(dx) >= w or abs(dy) >= h: continue
        src = np.zeros_like(out)
        sy, sx = slice(max(0, dy), min(h, h + dy)), slice(max(0, dx), min(w, w + dx))
        ty, tx = slice(max(0, -dy), min(h, h - dy)), slice(max(0, -dx), min(w, w - dx))
        src[ty, tx] = idx[sy, sx]
        # Only where that continues what is there: the far side of a shore is not water and grass at once.
        fits = np.abs(pal[src] - pal[own]).sum(-1) < 90
        out = np.where((out == 0) & (src != 0) & fits, src, out)
    return np.where(out == 0, own, out)

# ---------------------------------------------------------------------------------------------------------------
# Upscaling.

def scale2x(a):
    p = np.pad(a, 1)
    b, d, f, h = p[:-2, 1:-1], p[1:-1, :-2], p[1:-1, 2:], p[2:, 1:-1]
    out = np.empty((a.shape[0] * 2, a.shape[1] * 2), a.dtype)
    out[0::2, 0::2] = np.where((d == b) & (b != f) & (d != h), d, a)
    out[0::2, 1::2] = np.where((b == f) & (b != d) & (f != h), f, a)
    out[1::2, 0::2] = np.where((d == h) & (d != b) & (h != f), d, a)
    out[1::2, 1::2] = np.where((h == f) & (d != h) & (b != f), f, a)
    return out

def scale4x(a):
    return scale2x(scale2x(a))

def dithering(alpha):
    """Pixels which are part of a checkerboard of opaque and transparent, used for shadows, smoke and glass."""
    a = np.pad(alpha, 1)
    c = a[1:-1, 1:-1]
    cross = [a[:-2, 1:-1], a[2:, 1:-1], a[1:-1, :-2], a[1:-1, 2:]]
    diag = [a[:-2, :-2], a[:-2, 2:], a[2:, :-2], a[2:, 2:]]
    alternate = sum((q != c).astype(int) for q in cross) >= 4
    alike = sum((q == c).astype(int) for q in diag) >= 3
    core = alternate & alike
    return uniform_filter(core.astype(float), 3, mode='constant') > 0.3

_net = None

def net():
    global _net
    if _net is None:
        z = np.load(HERE / 'upscale_net.npz')
        p = [z[k].astype(np.float32) for k in z.files]
        _net = p[:len(p) // 2], p[len(p) // 2:]
    return _net

TENT = np.array([.125, .375, .625, .875, .875, .625, .375, .125], np.float32)

def network(img):
    """Run the network over an HxWx4 premultiplied image in 0..1, returning it 4x as large."""
    W, b = net(); h, w = img.shape[:2]
    pad = np.pad(img, ((4, 4), (4, 4), (0, 0)))
    view = np.lib.stride_tricks.sliding_window_view(pad, (9, 9), (0, 1))
    used = np.flatnonzero(maximum_filter(img[..., 3], 3, mode='constant') > 0)
    out = np.zeros((h * w, 256), np.float32)
    for s in range(0, len(used), 4096):
        k = used[s:s + 4096]
        v = view[k // w, k % w].transpose(0, 2, 3, 1).reshape(len(k), 324)
        c = v[:, 160:164].copy(); q = v - np.tile(c, (1, 81)); q[:, 160:164] = c - .5; q *= 2.5
        for i in range(4):
            q = q @ W[i] + b[i]
            if i < 3: q = np.where(q > 0, q, .1 * q)
        out[k] = q * .4 + np.tile(c, (1, 64))
    # Each output patch overlaps its neighbours by two pixels on every side: blend them with a tent window.
    weight = np.outer(TENT, TENT)[:, :, None]
    o = out.reshape(h, w, 8, 8, 4) * weight
    acc = np.zeros((h * 4 + 4, w * 4 + 4, 4), np.float32); total = np.zeros((h * 4 + 4, w * 4 + 4, 1), np.float32)
    for i in range(2):
        for j in range(2):
            part = o[i::2, j::2]; a, c = part.shape[:2]
            if a == 0 or c == 0: continue
            acc[i * 4:i * 4 + a * 8, j * 4:j * 4 + c * 8] += part.transpose(0, 2, 1, 3, 4).reshape(a * 8, c * 8, 4)
            total[i * 4:i * 4 + a * 8, j * 4:j * 4 + c * 8] += np.tile(weight, (a, c, 1))
    return (acc / np.maximum(total, 1e-6))[2:-2, 2:-2]

def symmetric(img):
    return np.clip((network(img) + network(img[:, ::-1])[:, ::-1]) / 2, 0, 1)

def paint(rgb, known, grain):
    """4x the colours of an image of which every pixel has a colour. rgb is HxWx3 in 0..1."""
    h, w = known.shape
    ext = np.dstack([rgb, np.ones((h, w), np.float32)]).astype(np.float32)
    pad = np.pad(ext, ((4, 4), (4, 4), (0, 0)), mode='edge')
    big = symmetric(pad)[16:-16, 16:-16, :3]
    low = big.reshape(h, 4, w, 4, 3).mean((1, 3))
    res = rgb - low
    if not grain:
        # Keep the colour of each original pixel, so that small details do not wash out.
        out = big + 0.3 * zoom(np.clip(res, -.15, .15), (4, 4, 1), order=1, mode='nearest', grid_mode=True)
        blur = gaussian_filter(out, (.8, .8, 0))
        return np.clip(out + .5 * np.clip(out - blur, -.09, .09), 0, 1)
    # What the reconstruction left out (dithering, brick and tile speckle) goes back as softened grain.
    lum = res @ LUMA; mag = np.abs(res).max(-1, keepdims=True); k = np.clip((mag - .10) / .15, 0, 1)
    r = (lum[..., None] * .65 + res * .35) * (1 - k) + res * k; r = np.clip(r, -.3, .3)
    # Next to reconstructed edges the residual is only the old staircase, so it is dropped there.
    edge = (maximum_filter(big, (9, 9, 1)) - minimum_filter(big, (9, 9, 1))).max(-1)
    tex = gaussian_filter(np.exp(-(edge / .26) ** 2), 1.)
    g = zoom(r, (4, 4, 1), order=3, mode='nearest', grid_mode=True)
    rng = np.random.default_rng(7); fine = gaussian_filter(rng.normal(0, 1, (h * 4, w * 4)), .7); fine /= fine.std()
    amp = gaussian_filter(zoom(np.abs(lum), 4, order=1, mode='nearest', grid_mode=True), 3)
    out = big + (.62 * g + (fine * amp * .32)[..., None]) * tex[..., None]
    blur = gaussian_filter(out, (.8, .8, 0))
    return np.clip(out + .9 * np.clip(out - blur, -.09, .09), 0, 1)

def silhouette(op):
    """Smooth 4x outline of a 1x alpha channel, keeping thin parts and holes."""
    h, w = op.shape
    img = np.zeros((h, w, 4), np.float32); img[op] = (.5, .5, .5, 1)
    al = symmetric(np.pad(img, ((4, 4), (4, 4), (0, 0))))[16:-16, 16:-16, 3]
    blocky = scale4x(op.astype(np.uint8)).astype(bool)
    cover = al.reshape(h, 4, w, 4).mean((1, 3))
    lost = np.kron(op & (cover < .4), np.ones((4, 4), bool)) > 0
    filled = np.kron(~op & (cover > .5), np.ones((4, 4), bool)) > 0
    out = al > .47
    out = np.where(lost, blocky, out)
    return np.where(filled, blocky, out)

def nearest_colour(idx, big, pal):
    """For each 4x pixel, the index of the original pixel nearby whose colour it got."""
    h, w = idx.shape
    pad = np.pad(idx, 1)
    best = np.full((h * 4, w * 4), np.inf, np.float32); out = np.zeros((h * 4, w * 4), np.uint8)
    for dy in (0, -1, 1):
        for dx in (0, -1, 1):
            q = np.repeat(np.repeat(pad[1 + dy:1 + dy + h, 1 + dx:1 + dx + w], 4, 0), 4, 1)
            ox = (np.arange(w * 4) % 4 + .5) / 4 - .5 - dx
            oy = (np.arange(h * 4) % 4 + .5) / 4 - .5 - dy
            cost = ((big - pal[q] / 255) ** 2).sum(-1) + .012 * (ox[None, :] ** 2 + oy[:, None] ** 2)
            better = (q != 0) & (cost < best)
            best = np.where(better, cost, best); out = np.where(better, q, out)
    return out

def upscale(idx, job):
    """Returns the RGBA image at 4x and the mask, or None when no pixel needs one."""
    pal = palette(job['grf'] == 'ogfxt_toyland')
    h, w = idx.shape
    op = idx != 0
    idx4 = scale4x(idx)
    semi = None
    tile = find_tile(op, job['xo'], job['yo']) if job['style'] != 'pixel' else None
    reach = edge_reach(op, job['xo'], job['yo']) if job['ground'] and tile is None else None
    if job['deck']: reach = deck_reach(idx, job['xo'], job['yo'])
    if reach is not None: reach &= binary_dilation(np.kron(op, np.ones((4, 4), bool)) > 0, iterations=12) # Nothing detached.

    if job['style'] == 'pixel':
        alpha = idx4 != 0
        source = idx4
        if reach is not None:
            near = distance_transform_edt(~op, return_distances=False, return_indices=True)
            source = np.where(reach & ~alpha, scale4x(idx[near[0], near[1]]), source)
            alpha |= reach
        colour = pal[source] / 255
    else:
        work = idx
        checker = dithering(op)
        if tile is None and checker.sum() >= 6:
            # Make dithered transparency a real translucency: fill the holes and halve the alpha.
            near = distance_transform_edt(~op, return_distances=False, return_indices=True)
            fill = checker & ~op
            work = np.where(fill, idx[near[0], near[1]], idx)
            op = work != 0
            semi = checker
        if tile is not None: work = continue_texture(idx, pal)
        near = distance_transform_edt(work == 0, return_distances=False, return_indices=True)
        filled = work[near[0], near[1]]
        colour = paint((pal[filled] / 255).astype(np.float32), work != 0, job['style'] == 'paint')
        if tile is None:
            alpha = silhouette(op)
            if reach is not None: alpha |= reach
        else:
            exact, hs = tile
            ground = widen(placed(outline(hs), w, h, job['xo'], job['yo']))
            if exact:
                alpha = ground
            else:
                # Ground with things that stick out of it: those keep their own smooth outline.
                over = op & ~(ground.reshape(h, 4, w, 4).any((1, 3)))
                near_over = binary_dilation(np.kron(over, np.ones((4, 4), bool)) > 0, iterations=3)
                alpha = ground | (silhouette(op) & near_over)
        source = nearest_colour(filled, colour, pal)
        # Animated pixels follow the shape of the original, not its colours in one frame of the animation.
        moving = (scale4x(filled) >= 0xE3) & (scale4x(filled) <= 0xFE)
        source = np.where(moving, scale4x(filled), np.where((source >= 0xE3) & (source <= 0xFE), filled.repeat(4, 0).repeat(4, 1), source))

    al = alpha.astype(np.float32)
    if semi is not None:
        soft = gaussian_filter(np.kron(semi, np.ones((4, 4))), 3)
        al *= 1 - .5 * np.clip(soft * 1.3, 0, 1)

    wanted = np.zeros(256, bool); wanted[list(job['mask'])] = True; wanted[0] = False
    mask = np.where(wanted[source] & alpha, source, 0).astype(np.uint8)
    colour = np.array(colour, np.float32)
    if mask.any():
        lum_c = colour @ LUMA; lum_p = (pal[mask] @ LUMA) / 255
        bright = np.clip(128 * lum_c / np.maximum(lum_p, .03), 64, 200)
        bright = np.where((mask >= 0xE3) & (mask <= 0xFE), 128, bright)
        if job['style'] == 'pixel': bright = np.full(mask.shape, 128.0)
        top = colour.max(-1)
        hue = np.where((top > .02)[..., None], colour / np.maximum(top, .02)[..., None], 1.0)
        colour = np.where((mask > 0)[..., None], hue * (bright / 255)[..., None], colour)

    rgba = np.dstack([colour * 255, al * 255])
    rgba = np.clip(rgba + .5, 0, 255).astype(np.uint8)
    rgba[rgba[..., 3] == 0] = 0
    return rgba, (mask if mask.any() else None)

_grfs = {}

def indices(job):
    name = job['grf']
    if name not in _grfs: _grfs[name] = Grf(str(source(SOURCE, name)))
    return np.asarray(_grfs[name].indices(job['sid'])[0], np.uint8)

def work(job):
    out = OUTPUT / job['grf'] / f"{job['sid']}.png"
    idx = indices(job)
    if not idx.any(): return job['grf'], job['sid'], 'completely transparent', None
    rgba, mask = upscale(idx, job)
    Image.fromarray(rgba, 'RGBA').save(out)
    mp = out.with_suffix('.mask.png')
    if mask is not None: Image.fromarray(mask, 'L').save(mp)
    elif mp.exists(): mp.unlink()
    tile = find_tile(idx != 0, job['xo'], job['yo']) if job['style'] != 'pixel' else None
    return job['grf'], job['sid'], None, 'tile' if tile and tile[0] else job['style']

def main(args):
    jobs = catalogue()
    only = {(a.split(':')[0], int(a.split(':')[1])) for a in args}
    for name in GRFS: (OUTPUT / name).mkdir(parents=True, exist_ok=True)
    todo = [j for j in jobs if not j['skip'] and (not only or (j['grf'], j['sid']) in only)]
    todo.sort(key=lambda j: -j['w'] * j['h'])
    start = time.time(); results = []
    with ProcessPoolExecutor(PROCESSES) as pool:
        for i, r in enumerate(pool.map(work, todo, chunksize=4)):
            results.append(r)
            if i % 1000 == 999: print(f'{i + 1} of {len(todo)} after {time.time() - start:.0f} s', flush=True)
    if only: return
    skipped = {(j['grf'], j['sid']): j['skip'] for j in jobs if j['skip']}
    skipped.update({(g, s): why for g, s, why, _ in results if why})
    done = {(g, s): how for g, s, why, how in results if not why}
    for name in GRFS:                               # remove what an earlier run left behind
        for f in (OUTPUT / name).glob('*.png'):
            if (name, int(f.name.split('.')[0])) not in done: f.unlink()
    report = {'done': {f'{g}:{s}': how for (g, s), how in done.items()},
              'skipped': {f'{g}:{s}': why for (g, s), why in skipped.items()}}
    (OUTPUT / 'report.json').write_text(json.dumps(report))
    for name in GRFS:
        print(name, dict(collections.Counter(how for (g, _), how in done.items() if g == name)),
              'skipped', dict(collections.Counter(why for (g, _), why in skipped.items() if g == name)))
    print(f'{len(done)} done, {len(skipped)} skipped, {time.time() - start:.0f} s')

# ---------------------------------------------------------------------------------------------------------------
# Verification.

def check(job):
    out = OUTPUT / job['grf'] / f"{job['sid']}.png"
    idx = indices(job); h, w = idx.shape
    im = np.asarray(Image.open(out).convert('RGBA'), np.float32)
    mp = out.with_suffix('.mask.png')
    problems = []
    if im.shape[:2] != (h * 4, w * 4): return (job['grf'], job['sid'], ['size'], 0, 0, job['style'])
    pal = palette(job['grf'] == 'ogfxt_toyland')
    op = idx != 0
    cover = (im[..., 3] / 255).reshape(h, 4, w, 4).mean((1, 3))
    # Share of the pixels whose coverage differs, counting dithering as the average over its neighbourhood.
    a, b = cover, op.astype(float)
    if dithering(op).any(): a, b = uniform_filter(a, 3), uniform_filter(b, 3)
    alpha_error = float(np.abs(a - b).sum() / max(b.sum(), 1))
    colour = im[..., :3].copy()
    if mp.exists():
        mask = np.asarray(Image.open(mp))
        if mask.shape != im.shape[:2]: problems.append('mask size')
        elif set(np.unique(mask)) - job['mask'] - {0}: problems.append('mask index')
        else: colour = np.where((mask > 0)[..., None], pal[mask] * colour.max(-1, keepdims=True) / 128, colour)
    elif set(np.unique(idx)) & job['mask'] & (COMPANY | ANIMATED): problems.append('mask missing')
    weight = im[..., 3:4]
    mean = (colour * weight).sum((0, 1)) / max(weight.sum(), 1)
    colour_error = float(np.abs(mean - pal[idx[op]].mean(0)).max())
    return job['grf'], job['sid'], problems, alpha_error, colour_error, job['style']

def verify():
    jobs = catalogue()
    report = json.loads((OUTPUT / 'report.json').read_text())
    keys = {f"{j['grf']}:{j['sid']}" for j in jobs}
    missing = keys - set(report['done']) - set(report['skipped'])
    todo = [j for j in jobs if f"{j['grf']}:{j['sid']}" in report['done']]
    with ProcessPoolExecutor(PROCESSES) as pool: results = list(pool.map(check, todo, chunksize=32))
    print(f"{len(keys)} sprites: {len(report['done'])} done, {len(report['skipped'])} skipped, {len(missing)} unaccounted for")
    print('skipped:', dict(collections.Counter(report['skipped'].values())))
    print('methods:', dict(collections.Counter(report['done'].values())))
    print('problems:', [(g, s, p) for g, s, p, *_ in results if p][:20])
    for label, k in (('alpha coverage error (share of opaque area)', 3), ('mean colour error (0-255)', 4)):
        v = np.array([r[k] for r in results])
        worst = sorted(results, key=lambda r: -r[k])[:12]
        print(f'{label}: median {np.median(v):.3f}, 99% {np.percentile(v, 99):.3f}, max {v.max():.3f}')
        print('  worst:', ', '.join(f'{r[0]}:{r[1]}({r[k]:.2f})' for r in worst))

if __name__ == '__main__':
    if sys.argv[1:] == ['verify']: verify()
    else: main(sys.argv[1:])
