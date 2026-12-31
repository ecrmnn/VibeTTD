"""Decode the sprites of GRF files with container version 2."""
import re, struct
from pathlib import Path
from PIL import Image
REPO = str(Path(__file__).resolve().parents[2])
_t = open(REPO + '/src/table/palettes.h').read()
PAL = [(0, 0, 0)] + [tuple(map(int, m)) for m in re.findall(r'\bM\(\s*(\d+),\s*(\d+),\s*(\d+)\)', _t)][:255]

def source(folder, name):
    """The GRF with a name: the one with the sprites that VibeTTD adds is in the repository, the others are in folder."""
    return Path(REPO) / 'media/baseset/vibettd.grf' if name == 'vibettd' else Path(folder) / f'{name}.grf'

class Grf:
    def __init__(self, path):
        self.d = d = open(path, 'rb').read()
        assert d[2:10] == b'GRF\x82\r\n\x1a\n'
        off = 14 + struct.unpack_from('<I', d, 10)[0]
        self.section = off                     # position of the sprite section
        self.raw = {}                          # id -> all its entries as stored in the file
        self.sprites = {}                      # id -> [(type, zoom, h, w, xo, yo, datapos, len)]
        while True:
            sid, = struct.unpack_from('<I', d, off)
            if sid == 0: break
            num, typ = struct.unpack_from('<IB', d, off + 4)
            if typ != 0xFF:
                z, h, w, xo, yo = struct.unpack_from('<BHHhh', d, off + 9)
                self.sprites.setdefault(sid, []).append((typ, z, h, w, xo, yo, off + 18, num - 10))
            self.raw[sid] = self.raw.get(sid, b'') + d[off:off + 8 + num]
            off += 8 + num
        self.index = []                        # sprite number -> id in the sprite section (or None)
        p = 15
        while True:
            num, = struct.unpack_from('<I', d, p)
            if num == 0: break
            t = d[p + 4]
            self.index.append(struct.unpack_from('<I', d, p + 5)[0] if t == 0xFD else None)
            p += 5 + num

    def indices(self, sid):
        """Palette indices of the 1x sprite, as a mode L image, and its offsets."""
        e = next(e for e in self.sprites[sid] if e[0] & 7 == 4 and e[1] == 0)
        saved = PAL[:]
        PAL[:] = [(i, i, i) for i in range(256)]
        try: im, xo, yo = self.decode(e)
        finally: PAL[:] = saved
        return im.getchannel('R'), xo, yo

    def decode(self, e):
        typ, z, h, w, xo, yo, pos, ln = e
        d = self.d
        bpp = (3 if typ & 1 else 0) + (1 if typ & 2 else 0) + (1 if typ & 4 else 0)
        if typ & 8:
            size, = struct.unpack_from('<I', d, pos); pos += 4
        else: size = w * h * bpp
        o = bytearray()
        while len(o) < size:
            c = d[pos]; pos += 1
            if c < 128:
                n = c or 128; o += d[pos:pos + n]; pos += n
            else:
                c -= 256; back = ((c & 7) << 8) | d[pos]; pos += 1
                for _ in range(-(c >> 3)): o.append(o[-back])
        im = Image.new('RGBA', (w, h)); px = im.load()
        def put(x, y, q):
            r = g = b = 0; a = 255
            if typ & 1: r, g, b = o[q:q + 3]; q += 3
            if typ & 2: a = o[q]; q += 1
            if typ & 4:
                m = o[q]
                if not typ & 1: r, g, b = PAL[m]; a = a if m else 0
            px[x, y] = (r, g, b, a)
        if typ & 8:
            for y in range(h):
                q = struct.unpack_from('<I' if size > 65535 else '<H', o, y * (4 if size > 65535 else 2))[0]
                last = False
                while not last:
                    if w > 256:
                        a, s = struct.unpack_from('<HH', o, q); q += 4; last = a & 0x8000; n = a & 0x7FFF
                    else: a, s = o[q], o[q + 1]; q += 2; last = a & 0x80; n = a & 0x7F
                    for x in range(n): put(s + x, y, q); q += bpp
        else:
            for i in range(w * h): put(i % w, i // w, i * bpp)
        return im, xo, yo
