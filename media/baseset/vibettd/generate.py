#!/usr/bin/env python3

# This file is part of OpenTTD.
# OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
# OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
# See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.

"""
Draws the sprites that VibeTTD adds, and writes them to vibettd.grf.

Usage: python3 media/baseset/vibettd/generate.py

The order of the sprites must match SPR_VIBETTD_BASE and the constants after it in src/table/sprites.h.

The subway entrance is a small 3D model of coloured points. Its coordinates are those of a tile: X and Y from 0 to 16,
and Z in the same unit. The model has its front at the south-west, and is turned for the other directions.
"""

import math
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
STEP = 0.12  # Distance between the points of a surface, small enough to leave no gaps.

COMPANY = 1000  # Colours from here on are shades of the company colour.


def load_palette():
    text = (ROOT / "src/table/palettes.h").read_text()
    colours = [tuple(map(int, m)) for m in re.findall(r"M\(\s*(\d+),\s*(\d+),\s*(\d+)\)", text)]
    return colours[:256]


PALETTE = load_palette()

# The company colours, the second company colour, and everything that is animated or not a real colour cannot be used as normal colours.
USABLE = [i for i in range(1, 215) if not 198 <= i <= 205 and not 80 <= i <= 87]


def nearest(rgb, cache={}):
    """Get the colour of the palette that is closest to a RGB colour."""
    rgb = tuple(max(0, min(255, int(v))) for v in rgb)
    if rgb not in cache:
        cache[rgb] = min(USABLE, key=lambda i: 2 * (PALETTE[i][0] - rgb[0]) ** 2 + 3 * (PALETTE[i][1] - rgb[1]) ** 2 + (PALETTE[i][2] - rgb[2]) ** 2)
    return cache[rgb]


def grey(value):
    return (value, value, value)


def steps(start, end, step=STEP):
    count = max(1, round((end - start) / step))
    return [start + (end - start) * (k + 0.5) / count for k in range(count)]


class Canvas:
    """The points of a model that are visible, as pixels."""

    WIDTH, HEIGHT = 72, 80
    X, Y = 36, 44  # Pixel of the northern corner of the tile.

    def __init__(self, turns):
        self.turns = turns  # Number of times to turn the model, anticlockwise on the screen.
        self.pixels = [0] * (self.WIDTH * self.HEIGHT)
        self.depth = [-math.inf] * (self.WIDTH * self.HEIGHT)

    def turn(self, x, y, centre=8):
        for _ in range(self.turns):
            x, y = 2 * centre - y, x
        return x, y

    def set(self, sx, sy, depth, colour):
        if not (0 <= sx < self.WIDTH and 0 <= sy < self.HEIGHT):
            return
        i = sy * self.WIDTH + sx
        if depth > self.depth[i]:
            self.depth[i] = depth
            self.pixels[i] = colour

    def screen(self, x, y, z):
        return math.floor((y - x) * 2 + self.X), math.floor(x + y - z + self.Y), x + y + 2 * z

    def point(self, x, y, z, colour, normal=(0, 0, 1), light=True, hole=None):
        """
        Draw a point of a surface.
        colour: RGB colour, or COMPANY plus a shade from 0 to 7.
        normal: The direction the surface faces. Points of surfaces that face away from the player are not drawn.
        light: Whether to make the surface darker when it faces away from the light.
        hole: Area of the hole in the ground through which a point below the ground has to be seen.
        """
        nx, ny = self.turn(normal[0], normal[1], 0)
        if normal[2] == 0 and nx <= 0 and ny <= 0:
            return
        shade = 1.0 if normal[2] != 0 or nx > 0 else 0.66

        if hole is not None and z < 0:
            corners = [self.turn(hole[0], hole[2]), self.turn(hole[1], hole[3])]
            tx, ty = self.turn(x, y)
            if tx - z / 2 > max(c[0] for c in corners) or ty - z / 2 > max(c[1] for c in corners):
                return

        x, y = self.turn(x, y)
        if isinstance(colour, int):
            index = 198 + colour - COMPANY - (1 if shade < 1 and light else 0)
        else:
            index = nearest([v * (shade if light else 1) for v in colour])
        self.set(*self.screen(x, y, z), index)

    def box(self, x0, x1, y0, y1, z0, z1, side, top=None):
        """Draw a box. The colours are RGB colours, or functions that get the position along the side and the height, or X and Y."""
        def get(colour, *args):
            return colour(*args) if callable(colour) else colour

        top = side if top is None else top
        for x in steps(x0, x1):
            for y in steps(y0, y1):
                self.point(x, y, z1, get(top, x, y))
        for z in steps(z0, z1):
            for y in steps(y0, y1):
                self.point(x1, y, z, get(side, y, z), (1, 0, 0))
                self.point(x0, y, z, get(side, y, z), (-1, 0, 0))
            for x in steps(x0, x1):
                self.point(x, y1, z, get(side, x, z), (0, 1, 0))
                self.point(x, y0, z, get(side, x, z), (0, -1, 0))

    def stamp(self, x, y, z, rows, colours, nearer=6):
        """Draw a small picture that always faces the player, with its middle at a position. It can be seen through things that are only a bit nearer."""
        sx, sy, depth = self.screen(*self.turn(x, y), z)
        for r, row in enumerate(rows):
            for c, value in enumerate(row):
                if value != ".":
                    self.set(sx + c - len(row) // 2, sy + r - len(rows) // 2, depth + nearer, nearest(colours[value]))

    def sprite(self):
        return crop(self.WIDTH, self.HEIGHT, -self.X + 1, -self.Y, self.pixels)


def crop(width, height, x_offs, y_offs, pixels):
    """Remove the empty border of a sprite."""
    rows = [r for r in range(height) if any(pixels[r * width:(r + 1) * width])]
    cols = [c for c in range(width) if any(pixels[c::width])]
    top, left = rows[0], cols[0]
    w, h = cols[-1] - left + 1, rows[-1] - top + 1
    data = [pixels[(top + r) * width + left + c] for r in range(h) for c in range(w)]
    return w, h, x_offs + left, y_offs + top, bytes(data)


# The hole with the escalators, and the station house above its lower half.
HOLE_X0, HOLE_X1, HOLE_Y0, HOLE_Y1, DEPTH = 1.5, 14.0, 2.5, 13.5, 7.5
HOLE = (HOLE_X0, HOLE_X1, HOLE_Y0, HOLE_Y1)
HOUSE_X0, HOUSE_X1, HOUSE_Y0, HOUSE_Y1, WALL = 0.5, 8.0, 1.5, 14.5, 10.5
MIDDLE = 8.0
GABLE = 5.4
ARCH = 4.1

BRICK, BRICK_DARK, MORTAR = (176, 84, 60), (156, 68, 48), (196, 120, 92)
STONE = grey(222)
GLASS = (176, 208, 226)


def subway_entrance_ground(turns):
    """The pavement, with the escalators in a hole."""
    canvas = Canvas(turns)

    for x in steps(0, 16):
        for y in steps(0, 16):
            if HOLE_X0 < x < HOLE_X1 and HOLE_Y0 < y < HOLE_Y1:
                continue
            edge = HOLE_X0 - 0.6 < x < HOLE_X1 + 0.6 and HOLE_Y0 - 0.6 < y < HOLE_Y1 + 0.6
            joint = int(x * 2) % 8 == 0 or int(y * 2) % 8 == 0
            canvas.point(x, y, 0, grey(196 if edge else 128 if joint else 150))

    for x in steps(HOLE_X0, HOLE_X1):
        z = -DEPTH * (HOLE_X1 - x) / (HOLE_X1 - HOLE_X0)
        light = 1 + 0.5 * z / DEPTH
        for y in steps(HOLE_Y0, HOLE_Y1):
            if min(abs(y - HOLE_Y0), abs(y - HOLE_Y1), abs(y - MIDDLE)) < 0.45:
                canvas.point(x, y, z + 1, grey(52), hole=HOLE)  # Handrail.
                canvas.point(x, y, z, grey(52), hole=HOLE)
            else:
                canvas.point(x, y, z, grey((232 if int(HOLE_X1 - x) % 2 else 92) * light), hole=HOLE)
        for wall in steps(z, 0):
            colour = [v * (1 + 0.6 * wall / DEPTH) for v in (222, 214, 190)]
            canvas.point(x, HOLE_Y0, wall, colour, (0, 1, 0), light=False, hole=HOLE)
            canvas.point(x, HOLE_Y1, wall, colour, (0, -1, 0), light=False, hole=HOLE)
    for y in steps(HOLE_Y0, HOLE_Y1):
        for wall in steps(-DEPTH, 0):
            colour = [v * (1 + 0.75 * wall / DEPTH) for v in (190, 184, 165)]
            canvas.point(HOLE_X0, y, wall, colour if wall > -3.2 else grey(18), (1, 0, 0), light=False, hole=HOLE)

    # The sprite must have exactly the shape of a tile.
    pavement = nearest(grey(150))
    pixels = [0] * (64 * 31)
    for r in range(31):
        width = 4 * (min(r, 30 - r) + 1)
        for c in range(32 - width // 2, 32 + width // 2):
            pixels[r * 64 + c] = canvas.pixels[(r + canvas.Y) * canvas.WIDTH + c + canvas.X - 32] or pavement
    return 64, 31, -31, 0, bytes(pixels)


def subway_entrance_building(turns):
    """The station house and everything else that is above the ground."""
    canvas = Canvas(turns)

    def bricks(u, z):
        if z < 1.2:
            return STONE
        if int(z) % 3 == 0:
            return MORTAR
        return BRICK if (int(u * 2) + int(z) // 3) % 3 else BRICK_DARK

    def bricks_with_windows(u, z):
        window = (u - HOUSE_X0 + 0.1) % 3.3
        if 3.4 < z < 7.8 and 1.0 < window < 2.4:
            return GLASS
        if 2.8 < z < 8.4 and 0.5 < window < 2.9:
            return STONE
        return bricks(u, z)

    def gable(y):
        return GABLE * (1 - abs(y - MIDDLE) / ((HOUSE_Y1 - HOUSE_Y0) / 2))

    # Low walls beside the escalators, with a post at the end.
    for y in (HOLE_Y0 - 0.8, HOLE_Y1 + 0.1):
        canvas.box(HOUSE_X1, HOLE_X1 + 0.4, y, y + 0.7, 0, 3.4, STONE)
        canvas.box(HOLE_X1 - 0.2, HOLE_X1 + 0.7, y - 0.1, y + 0.8, 0, 5, STONE)

    # The front with an arch, and the back.
    for y in steps(HOUSE_Y0, HOUSE_Y1):
        off = abs(y - MIDDLE)
        arch = 5 + 0.75 * math.sqrt(ARCH ** 2 - off ** 2) if off < ARCH else -1
        for z in steps(0, WALL + gable(y)):
            edge = z > WALL + gable(y) - 0.9
            if z >= arch:
                around = z < arch + 1.1 if arch > 0 else off < ARCH + 0.55 and z < 5.2
                canvas.point(HOUSE_X1, y, z, STONE if edge or around else bricks(y, z), (1, 0, 0))
            window = math.hypot(y - MIDDLE, z - 8.6)
            canvas.point(HOUSE_X0, y, z, GLASS if window < 1.7 else STONE if edge or window < 2.4 else bricks(y, z), (-1, 0, 0))

    # The sides.
    for x in steps(HOUSE_X0, HOUSE_X1):
        for z in steps(0, WALL):
            canvas.point(x, HOUSE_Y0, z, bricks_with_windows(x, z), (0, -1, 0))
            canvas.point(x, HOUSE_Y1, z, bricks_with_windows(x, z), (0, 1, 0))

    # The dark inside, which can be seen through the arch.
    for z in steps(0, WALL):
        for y in steps(HOLE_Y0, HOLE_Y1):
            canvas.point(HOLE_X0, y, z, grey(26), (1, 0, 0), light=False)
        for x in steps(HOLE_X0, HOUSE_X1 - 0.2):
            canvas.point(x, HOLE_Y0, z, (70, 58, 46), (0, 1, 0), light=False)
            canvas.point(x, HOLE_Y1, z, (70, 58, 46), (0, -1, 0), light=False)

    # The slate roof. The half that faces the light is brighter.
    slope_light = {}
    for direction in (-1, 1):
        nx, ny = canvas.turn(0, direction, 0)
        slope_light[direction] = 104 if nx > 0 else 84 if ny > 0 else 118 if ny < 0 else 112
    for x in steps(HOUSE_X0 - 0.4, HOUSE_X1 + 0.5):
        for y in steps(HOUSE_Y0 - 0.7, HOUSE_Y1 + 0.7):
            value = slope_light[-1 if y < MIDDLE else 1]
            value -= (14 if int(abs(y - MIDDLE) * 1.6) % 2 else 0) + (8 if int(x * 2) % 3 == 0 else 0)
            if abs(y - MIDDLE) < 0.3:
                value = 150
            for k in range(2):
                canvas.point(x, y, WALL + 0.2 + gable(y) - k * 0.4, (value, value + 4, value + 12))

    if canvas.turns in (0, 1):  # Only at the front.
        clock = [".ooo.", "owwbo", "owbwo", "owwwo", ".ooo."]
        canvas.stamp(HOUSE_X1, MIDDLE, WALL + 1.7, clock, {"o": grey(60), "w": (255, 255, 240), "b": grey(20)}, nearer=12)

    # A sign on one post and a lamp on the other one, such that the sign does not hide the escalators.
    posts = [HOLE_Y0 - 0.4, HOLE_Y1 + 0.5]
    if canvas.turns == 1:
        posts.reverse()

    lamp = [".aa.", "abba", "abba", ".cc."]
    canvas.stamp(HOLE_X1 + 0.3, posts[1], 6.8, lamp, {"a": (236, 232, 206), "b": (255, 255, 240), "c": (176, 168, 140)})

    x, y, z, width, height = HOLE_X1 + 0.2, posts[0], 12, 1.75, 6
    canvas.box(x - 0.2, x + 0.3, y - 0.25, y + 0.25, 5, z, grey(90))
    for u in steps(y - width, y + width):
        for v in steps(z, z + height):
            canvas.point(x - 0.5, u, v, COMPANY + 2, (-1, 0, 0))
            canvas.point(x + 0.5, u, v, COMPANY + 2, (1, 0, 0))
        for px in steps(x - 0.5, x + 0.5):
            canvas.point(px, u, z + height, COMPANY + 5)
    for px in steps(x - 0.5, x + 0.5):
        for v in steps(z, z + height):
            canvas.point(px, y - width, v, COMPANY + 2, (0, -1, 0))
            canvas.point(px, y + width, v, COMPANY + 2, (0, 1, 0))

    # The letter follows the slant of the sign, each column of pixels as a whole.
    for px, direction in ((x - 0.5, -1), (x + 0.5, 1)):
        if max(canvas.turn(direction, 0, 0)) <= 0:
            continue
        for column in range(5):
            sx, sy, depth = canvas.screen(*canvas.turn(px, y - width + (column + 1.5) / 2), z + height)
            for row, line in enumerate(["#...#", "##.##", "#.#.#", "#.#.#"]):
                if line[column] == "#":
                    canvas.set(sx, sy + row + 1, depth + 6, nearest(grey(255)))

    return canvas.sprite()


def picture(rows, colours):
    """Make a sprite of rows of characters."""
    width = max(len(row) for row in rows)
    data = bytes(colours.get(c, 0) for row in rows for c in row.ljust(width, "."))
    return width, len(rows), 0, 0, data


# Symbols for text. 1 gets the colour of the text, 2 is its shadow.
SYMBOL_NORMAL = [
    ".111111111..",
    "11111111111.",
    "11.11111.112",
    "11..111..112",
    "11.1.1.1.112",
    "11.11.11.112",
    "11.11111.112",
    "111111111112",
    ".1111111112.",
    "..22222222..",
]
SYMBOL_SMALL = [
    "1111111",
    "1.111.1",
    "1..1..1",
    "1.1.1.1",
    "1.111.1",
    "1111111",
]

# The sign, for the button to build an entrance.
BUTTON_SIGN = [
    "oooooooooooo",
    "obbbbbbbbbbo",
    "obwbbbbbbwbo",
    "obwwbbbbwwbo",
    "obwbwbbwbwbo",
    "obwbbwwbbwbo",
    "obwbbbbbbwbo",
    "obwbbbbbbwbo",
    "obbbbbbbbbbo",
    "oooooooooooo",
]

# The pointer of the mouse.
POINTER = [
    "k",
    "kk",
    "kck",
    "kcak",
    "kcaak",
    "kcaaak",
    "kcaaaak",
    "kcaaaaak",
    "kcaaaaaak",
    "kcaaaaaaak",
    "kcaaaakkkkk",
    "kcaakaak",
    "kckkkaak",
    "kk..kaaak",
    "k....kaak",
    ".....kkk",
]


def button():
    """Draw escalators going down, with the sign above them."""
    colours = {"o": nearest(grey(32)), "b": 200, "w": nearest(grey(255))}
    pixels = [0] * (20 * 20)
    for step in range(6):
        left, top = 1 + step * 3, 8 + step * 2
        for x in range(left, left + 3):
            for y in range(top, 20):
                value = 236 if y == top else 70 if x == left and y < top + 2 else 128 if y < top + 4 else 92
                pixels[y * 20 + x] = nearest(grey(value))
    for r, row in enumerate(BUTTON_SIGN):
        for c, value in enumerate(row):
            pixels[r * 20 + c + 8] = colours[value]
    return 20, 20, 0, 0, bytes(pixels)


def cursor():
    """Draw the pointer with the button below it, like the other tools have."""
    colours = {"k": nearest(grey(16)), "a": nearest((236, 148, 32)), "c": nearest((252, 224, 168))}
    width, height = 29, 31
    pixels = [0] * (width * height)
    for i, value in enumerate(button()[4]):
        pixels[(i // 20 + 11) * width + i % 20 + 9] = value
    for r, row in enumerate(POINTER):
        for c, value in enumerate(row):
            if value != ".":
                pixels[r * width + c] = colours[value]
    return width, height, 0, 0, bytes(pixels)


def symbols():
    text = {"1": 1, "2": 2}
    return [button(), cursor(), picture(SYMBOL_NORMAL, text), picture(SYMBOL_SMALL, text)]


def sprites():
    """All sprites, in the order of src/table/sprites.h."""
    # Number of turns of the model for the directions NE, SE, SW and NW.
    directions = [2, 1, 0, 3]
    return [subway_entrance_ground(d) for d in directions] + [subway_entrance_building(d) for d in directions] + symbols()


def compress(data):
    """Compress the data of a sprite, see the function DecodeSingleSprite in src/spriteloader/grf.cpp."""
    out, literal, pos = bytearray(), bytearray(), 0

    def flush():
        while literal:
            part = literal[:127]
            out.append(len(part))
            out.extend(part)
            del literal[:127]

    while pos < len(data):
        best, offset = 0, 0
        for start in range(max(0, pos - 2047), pos):
            length = 0
            while length < 16 and pos + length < len(data) and data[start + length] == data[pos + length] and start + length < pos:
                length += 1
            if length > best:
                best, offset = length, pos - start
        if best >= 3:
            flush()
            out.extend((((-best * 8) & 0xF8) | (offset >> 8), offset & 0xFF))
            pos += best
        else:
            literal.append(data[pos])
            pos += 1
    flush()
    return bytes(out)


def write_grf(path, all_sprites):
    """Write a GRF file with container version 2, and 8bpp sprites for the normal zoom level."""
    data, section = bytearray(b"\0"), bytearray()  # The data starts with the compression type.
    for number, (width, height, x_offs, y_offs, pixels) in enumerate(all_sprites, 1):
        assert len(pixels) == width * height
        data += struct.pack("<IBI", 4, 0xFD, number)
        # 4: the sprite only has colours of the palette.
        content = struct.pack("<BBHHhh", 4, 0, height, width, x_offs, y_offs) + compress(pixels)
        section += struct.pack("<II", number, len(content)) + content
    data += struct.pack("<I", 0)
    section += struct.pack("<I", 0)
    path.write_bytes(b"\0\0GRF\x82\r\n\x1a\n" + struct.pack("<I", len(data)) + data + section)


if __name__ == "__main__":
    write_grf(ROOT / "media/baseset/vibettd.grf", sprites())
