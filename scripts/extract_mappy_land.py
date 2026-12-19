#!/usr/bin/env python3
"""Turn the Mappy-Land cartridge into the right half's stages and characters.

    scripts/extract_mappy_land.py "~/Downloads/Mappy-Land (USA).nes" [preview folder]

Writes land.h (the stages) and cast.h (the characters) to
boards/shields/mappy_view. Only needed when changing the artwork: the
generated headers are what the firmware build uses. The ROM is only read. With a preview folder, also draws every stage there (needs Pillow).

Where things are in the ROM (mapper 4; worked out by disassembling it):

Each of the 8 worlds has its own 8K bank, seen by the game at $8000:
  $8100  6 graphics banks for outdoors and the first room, 6 for the second
  $810C  outdoors: pointers to palette, tiles (128 columns) and colors
  $8112  the same three for each room (64 columns)
  $811E  per round (4 rounds, 18 bytes each): pointers to the floors, the
         trampolines and the treasures, for outdoors, room 1 and room 2
Tiles are stored in columns of 24, with runs packed as (length - 1, tile).
Floors are one byte per column: the number of a pattern in bank 12, which
packs a column of floor, ladder, post and vine tiles in half a byte each.
"""
import sys
from functools import lru_cache
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "boards/shields/mappy_view"
ROWS, TOP = 20, 3  # tile rows on screen, and the first of the game's 24 that is
FLOOR_ROWS = (4, 9, 14, 19)  # on-screen tile rows of the four floors

# (world, room, name, columns shown, where Mappy leaves: a doorway)
SCENES = [
    (0, 0, "RAILROAD", 100, 764), (0, 1, "TRAIN", 64, 494),
    (1, 0, "WESTERN", 100, 764), (1, 1, "SALOON", 64, 494),
    (2, 0, "TROPICAL", 100, 768), (2, 1, "TEMPLE", 64, 494),
    (3, 0, "JUNGLE", 100, 764), (3, 1, "CAVE", 64, 494),
    (4, 0, "PIRATE", 100, 768), (4, 1, "CARGO", 64, 494),
    (5, 0, "GRAVES", 100, 768), (5, 1, "CHURCH", 64, 494), (5, 2, "HAUNTED", 64, 496),
    (6, 0, "TOWN", 100, 764), (6, 1, "MARKET", 64, 494),
    (7, 0, "CASTLE", 88, 656), (7, 1, "PALACE", 64, 494),
]
FLOATING = {"JUNGLE", "GRAVES"}  # cheese hangs in the air, to be jumped for

# Share of black pixels, in eighths, for game colors whose brightness alone
# doesn't give a good picture.
SHADES = {
}
# Light colors get an outline where they meet, except these pairs.
NO_OUTLINE = {
}
SOLID = {554, 559, 560}  # floors and ladders: always drawn solid

NES = """666666 002a88 1412a7 3b00a4 5c007e 6e0040 6c0600 561d00 333500 0b4800 005200 004f08 00404d
000000 000000 000000 adadad 155fd9 4240ff 7527fe a01acc b71e7b b53120 994e00 6b6d00 388700 0c9300
008f32 007c8d 000000 000000 000000 fffeff 64b0ff 9290ff c676ff f36aff fe6ecc fe8170 ea9e22 bcbe00
88d800 5ce430 45e082 48cdde 4f4f4f 000000 000000 fffeff c0dfff d3d2ff e8c8ff fbc2ff fec4ea feccc5
f7d8a5 e4e594 cfef96 bdf4ab b3f3cc b5ebf2 b8b8b8 000000 000000""".split()

# name -> list of frames. A frame is rows of tiles; "m" means the row is one
# tile and its mirror image, one pixel narrower than two tiles.
SPRITES = {
    "mappy_run": [[(0, 1), (2, 3), (4, 5)], [(0, 1), (2, 3), (6, 7)]],
    "mappy_jump": [[(22, "m"), (23, "m"), (24, "m")], [(22, "m"), (25, "m"), (26, "m")]],
    "mappy_hop": [[(8, 9), (10, 3), (11, 12)]],
    "mappy_idle": [[(80, 81), (82, 83), (24, "m")]],
    "cat_run": [[(45, 46), (47, 48)], [(45, 46), (49, 50)], [(45, 46), (51, 52)]],
    "cat_jump": [[(53, "m"), (54, "m")], [(53, "m"), (55, "m")]],
    "boss_run": [[(388, 389), (390, 391), (392, 393)], [(388, 389), (390, 391), (394, 395)]],
    "boss_jump": [[(398, "m"), (399, "m"), (400, "m")]],
    "cheese": [[(118,), (119,)]],
}
# How to draw tile colors 0 to 3, per character. Enclosed 0 is part of the drawing.
WHITE, BLACK, GRAY = "white", "black", "gray"
PAINT = {
    "mappy": (BLACK, WHITE, BLACK, WHITE),
    "cat": (BLACK, WHITE, GRAY, WHITE),
    "boss": (BLACK, WHITE, BLACK, GRAY),
    "cheese": (BLACK, GRAY, BLACK, WHITE),
}
# These frames face left in the ROM; we run right.
FLIP = {"mappy_run", "mappy_hop", "cat_run", "boss_run"}

BANK = 8192
PRG = CHR = b""


def byte(bank, address):
    return PRG[bank * BANK + address % BANK]


def word(bank, address):
    return byte(bank, address) | byte(bank, address + 1) << 8


@lru_cache(None)
def tile(n):
    b = CHR[n * 16 : n * 16 + 16]
    return [[b[y] >> 7 - x & 1 | (b[y + 8] >> 7 - x & 1) << 1 for x in range(8)] for y in range(8)]


def backdrop(world, room, width):
    """Columns of 20 (tile, its four colors)."""
    if room:
        at, banks = 0x8112 + 6 * (room - 1), 0x8100 if room == 1 else 0x8106
    else:
        at, banks = 0x810C, 0x8100
    palette, data, colors = (word(world, at + i) for i in (0, 2, 4))
    out = []
    for c in range(width):
        column = []
        while len(column) < 24:
            v = byte(world, data)
            if v < 0x1F:
                column += [byte(world, data + 1)] * (v + 1)
                data += 1
            else:
                column.append(v)
            data += 1
        cells = []
        for r, t in list(enumerate(column))[TOP : TOP + ROWS]:
            y = r + 4  # the map starts below the score
            if room:  # stored as on screen, 8 blocks to a row
                i = c // 32 * 48 + (y // 4 - 1) * 8 + c % 32 // 4
            else:
                i = c // 4 * 8 + y // 4
            p = byte(world, colors + i) >> (y // 2 % 2 * 4 + c // 2 % 2 * 2) & 3
            cells.append((byte(world, banks + 2 + (t >> 6)) * 64 + (t & 63),
                          tuple(byte(world, palette + (p * 4 + k if k else 0)) & 63 for k in range(4))))
        out.append(cells)
    return out


# What half a byte in a floor pattern stands for
FLOOR, LADDER, POST, VINE = {0x2A}, {0x2F, 0x30}, {0x2B}, {0x2C, 0x2D}
BLANK = {0x20}  # with two more tiles, the broken windows of the haunted house


def floor_tiles(pattern):
    """The 20 overlay tiles on screen in one column; 0 = none."""
    nibbles = [n for i in range(12) for n in divmod(byte(12, 0x8100 + pattern * 16 + i), 16)]
    return [byte(13, 0xAEB4 + n) if n else 0 for n in nibbles][1 + TOP : 1 + TOP + ROWS]


def listing(world, address):
    """Trampolines or treasures: (kind, x, y)."""
    out = []
    while address and byte(world, address) != 0xFF and len(out) < 20:
        out.append((byte(world, address), word(world, address + 1), byte(world, address + 3)))
        address += 4
    return out


def layout(world, room, rnd, width, finish, name):
    """One round's floors, the ways through them, and the cheese."""
    at = 0x811E + 18 * rnd + 2 * room
    floors, mats, treasure = (word(world, at + i) for i in (0, 6, 12))
    if not floors:
        return None
    stored = 64 if room else 96
    patterns = [byte(world, floors + c) if c < stored else 0 for c in range(width)]
    rows = [floor_tiles(p) for p in patterns]
    walk = [[rows[c][r] in FLOOR | LADDER or c >= stored and r == 19 for c in range(width)]
            for r in FLOOR_ROWS]
    post = [[any(t in POST for t in rows[c][r - 4 : r + 1]) for c in range(width)] for r in FLOOR_ROWS]

    found = {}  # left column of a shaft -> floors with a trampoline
    for kind, x, y in listing(world, mats):
        if kind == 0x80 and y in (100, 140, 180, 220) and x < width * 8:
            found.setdefault(x // 8 - 2, set()).add((y - 100) // 40)
    leaps = {}  # gaps in the ground without one: jumped, or crossed by vine
    c = 0
    while c < finish // 8:
        if walk[3][c]:
            c += 1
            continue
        end = c
        while not walk[3][end]:
            end += 1
        if c not in found:
            vines = []
            for v in range(c, end):
                if any(t in VINE for t in rows[v]) and not (v > c and any(t in VINE for t in rows[v - 1])):
                    bottom = max(r for r, t in enumerate(rows[v]) if t in VINE) * 8 + 8
                    vines.append((v * 8 + 8, min(bottom - 4, 112)))
            leaps[c] = (end - c, vines)
        c = end
    places = sorted([*found, *leaps])
    ladder = [[f > 0 and all(rows[c][r] == 0x2F for r in range(FLOOR_ROWS[f - 1], FLOOR_ROWS[f]))
               for c in range(width)] for f in range(4)]  # from this floor to the one above

    @lru_cache(None)
    def onward(f, c):
        """Can someone on floor f in column c get to the end by running on?"""
        if c * 8 >= finish:
            return f == 3
        if c + 2 >= width or any(post[f][c : c + 2]):
            return False
        c += 1
        if walk[f][c]:
            return alive(f, c)
        if c in leaps:
            return f == 3 and alive(3, c + leaps[c][0] + 1)
        if c in found:
            mat = f
            while mat not in found[c]:
                mat += 1
                if mat > 3 or any(walk[mat][c : c + 4]):
                    return False
            while not alive(mat, c + 4):
                mat -= 1
                if mat < 0 or mat in found[c] or any(walk[mat][c : c + 4]):
                    return False
            return True
        while f < 4 and not (walk[f][c] or walk[f][c + 1]):  # off the edge: fall
            f += 1
        return f < 4 and walk[f][c] and walk[f][c + 1] and alive(f, c + 1)

    @lru_cache(None)
    def alive(f, c):
        """The same, but ladders starting here count too."""
        return walk[f][c] and not post[f][c] and (
            onward(f, c) or ladder[f][c] and onward(f - 1, c)
            or f < 3 and ladder[f + 1][c] and onward(f + 1, c))

    for c in range(width - 1, -1, -1):  # right to left keeps the recursion shallow
        for f in range(4):
            alive(f, c)
    if not alive(3, 0):
        sys.exit(f"no way through {name}, round {rnd + 1}")
    ways = [sum((walk[f][c] | onward(f, c) << 4 | alive(f, c) << 8 | ladder[f][c] << 12) << f
                for f in range(4)) for c in range(width)]
    shafts = [{"x": c * 8, "w": leaps[c][0] * 8 if c in leaps else 32,
               "mats": sum(1 << f for f in found.get(c, ())),
               "vines": leaps[c][1] if c in leaps else []} for c in places]

    def free(c, f):
        """Room for a cheese, away from edges and posts."""
        return (2 <= c < min(width - 1, finish // 8 - 2) and all(walk[f][c - 1 : c + 2])
                and not any(post[f][c - 1 : c + 2]) and rows[c][FLOOR_ROWS[f] - 1] not in LADDER)

    cheese = []  # where the game has its treasures, and a few more
    for _, x, y in listing(world, treasure):
        f = min(range(4), key=lambda f: abs(y - 72 - f * 40))
        if name not in FLOATING and free(x // 8, f):
            cheese.append((x // 8, f))
    gap = 9 if name in FLOATING else 11
    for f in (3,) if name in FLOATING else range(4):
        for c in range(7 + f * 3, width):
            clear = name not in FLOATING or c + 5 < width and all(walk[f][c - 4 : c + 5])
            if free(c, f) and clear and all(g != f or abs(c - d) >= gap for d, g in cheese):
                cheese.append((c, f))
    lift = 22 if name in FLOATING else 0
    cheese = sorted((c * 8 + 4, 32 + f * 40 - lift) for c, f in cheese)
    if len(cheese) > 64 or len(shafts) > 16:
        sys.exit(f"too much in {name}")
    return {"patterns": patterns, "ways": ways, "shafts": shafts, "cheese": cheese}


def dither(eighths, x, y, plane):
    """Gray is two pictures shown in turn, 60 times a second in all, so a pixel
    black in only one of them is 50% gray. The pattern swaps places, which hides
    the flicker, and makes either picture a fair one when the game stands still.
    """
    if eighths == 4:
        return (x + y + plane) % 2
    corner = x % 2 == plane and y % 2 == plane
    return {0: 0, 2: int(corner), 6: int(not corner), 8: 1}[eighths]


def shade_of(name, color):
    """How dark to draw a color: eighths of black."""
    chosen = SHADES.get(name, {}).get(color)
    if chosen is not None:
        return chosen
    r, g, b = (int(NES[color][i : i + 2], 16) for i in (0, 2, 4))
    light = (r * 3 + g * 6 + b) // 10
    return 0 if light > 165 else 2 if light > 130 else 4 if light > 85 else 6 if light > 25 else 8


def scene_bitmap(name, cells):
    """The two pictures of a scene, each as rows of 0/1 (1 = black)."""
    w, h = len(cells) * 8, ROWS * 8
    sky = cells[0][0][1][0]
    color = [[0] * w for _ in range(h)]
    shade = [[0] * w for _ in range(h)]
    shades = {c: shade_of(name, c) for col in cells for _, p in col for c in p}
    shades[sky] = SHADES.get(name, {}).get(sky, 0)
    for c, column in enumerate(cells):
        for r, (n, palette) in enumerate(column):
            for y, line in enumerate(tile(n)):
                for x, v in enumerate(line):
                    k = palette[v]
                    color[r * 8 + y][c * 8 + x] = k
                    shade[r * 8 + y][c * 8 + x] = 8 if n in SOLID and k != sky else shades[k]
    out = [[[0] * w for _ in range(h)] for _ in range(2)]
    for y in range(h):
        for x in range(w):
            s = shade[y][x]
            for plane in range(2):
                out[plane][y][x] = dither(s, x, y, plane)
            # Outline where two light colors meet; they would merge otherwise.
            if s <= 2:
                for i, j in ((x + 1, y), (x, y + 1)):
                    if i < w and j < h and color[j][i] != color[y][x] and shade[j][i] <= 2 and \
                            {color[y][x], color[j][i]} not in NO_OUTLINE.get(name, ()):
                        out[0][y][x] = out[1][y][x] = 1
    return out


def packed(bits, c, r):
    """One 8x8 tile in the panel's layout: a byte per column, bottom pixel first."""
    return tuple(sum(bits[r * 8 + 7 - k][c * 8 + x] << 7 - k for k in range(8)) for x in range(8))


def sprite(rows, flip, paint):
    """Rows of cells: None = see-through, or a shade.

    Two pixels larger on every side than the tiles, for a black outline and a
    white rim that keeps it clear of the scenery.
    """
    src = []
    for row in rows:
        tiles = [tile(row[0])]
        if row[-1] == "m":
            tiles.append([r[::-1][1:] for r in tiles[0]])
        elif len(row) == 2:
            tiles.append(tile(row[1]))
        src += [sum(parts, []) for parts in zip(*tiles)]
    h, w = len(src), max(map(len, src))
    src = [r + [0] * (w - len(r)) for r in src]
    if flip:
        src = [r[::-1] for r in src]
    outside, todo = set(), [(-1, -1)]
    while todo:  # enclosed black is part of the drawing, the rest is not
        x, y = todo.pop()
        if (x, y) in outside or not (-1 <= x <= w and -1 <= y <= h):
            continue
        if 0 <= x < w and 0 <= y < h and src[y][x] != 0:
            continue
        outside.add((x, y))
        todo += [(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)]
    cell = [[None] * (w + 4) for _ in range(h + 4)]
    for y in range(h):
        for x in range(w):
            if (x, y) not in outside:
                cell[y + 2][x + 2] = paint[src[y][x]]
    for value in (BLACK, WHITE):  # outline, then rim
        before = [r[:] for r in cell]
        for y in range(h + 4):
            for x in range(w + 4):
                near = [before[j][i] for i, j in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1))
                        if 0 <= i < w + 4 and 0 <= j < h + 4]
                if not before[y][x] and any(near):
                    cell[y][x] = value
    return cell


def c_bytes(data):
    return ",\n    ".join(", ".join(f"0x{b:02x}" for b in data[i : i + 16])
                          for i in range(0, len(data), 16))


def c_list(values):
    return "{" + ", ".join(map(str, values)) + "}"


MARK = "// Generated by scripts/extract_mappy_land.py. Do not edit.\n#pragma once\n\n#include <stdint.h>\n"

HEADER = MARK + """
struct spot {
    int16_t x, y;
};

// A gap in the floors, with trampolines, or one to jump across. Floors are
// numbered from the top, 0 to 3.
struct shaft {
    int16_t x, w;
    uint8_t mats;  // bit n: there is a trampoline level with floor n
    uint8_t vines; // to get across by, if there are no trampolines
    const struct spot *vine;
};

// The floors of one round
struct layout {
    // Per 8 pixel column:
    const uint8_t *patterns; // an entry of floor_patterns
    const uint16_t *ways;    // four bits each, one per floor, lowest bits first: there is
                             // a floor; running on leads to the end; so does that or a
                             // ladder here; there is a ladder here to the floor above
    uint8_t shafts, cheeses;
    const struct shaft *shaft;
    const struct spot *cheese;
};

struct scene {
    const char *name;
    uint8_t world, part;
    int16_t width, finish;
    const uint16_t *tiles; // numbers in scene_tiles, a column at a time, bottom first
    uint8_t layouts;
    const struct layout *layout;
};
"""


def emit_sprites():
    out = [MARK, '#include "draw.h"', ""]
    for name, frames in SPRITES.items():
        parts = []
        for i, rows in enumerate(frames):
            cell = sprite(rows, name in FLIP, PAINT[name.split("_")[0]])
            for kind, shades in (("ink", (BLACK, GRAY)), ("gray", (GRAY,)), ("mask", (WHITE, BLACK, GRAY))):
                words = [sum(1 << (31 - x) for x, v in enumerate(r) if v in shades) for r in cell]
                out.append(f"static const uint32_t {name}_{i}_{kind}[] = {{\n    " +
                           ",\n    ".join(", ".join(f"0x{v:08x}" for v in words[k : k + 8])
                                          for k in range(0, len(words), 8)) + "};")
            parts.append(f"    {{{len(cell[0])}, {len(cell)}, {name}_{i}_ink, {name}_{i}_gray, {name}_{i}_mask}},")
        out += [f"static const struct sprite spr_{name}[{len(frames)}] = {{", *parts, "};", ""]
    return out


def main():
    global PRG, CHR
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    rom = Path(sys.argv[1]).expanduser().read_bytes()
    if rom[:4] != b"NES\x1a" or rom[4:6] != bytes([8, 4]):
        sys.exit("expected an .nes file with 128K of program and 32K of graphics")
    PRG, CHR = rom[16 : 16 + 8 * 16384], rom[16 + 8 * 16384 :]

    out = [HEADER]
    scenes, used, pictures = [], [0], []
    numbers_of = {}  # tile -> number
    for world, room, name, width, finish in SCENES:
        layouts = [layout(world, room, r, width, finish, name) for r in range(4)]
        layouts = [l for l in layouts if l]
        cells = backdrop(world, room, width)
        bits = scene_bitmap(name, cells)
        pictures.append((name, cells, bits, layouts))
        low = name.lower()
        tiles = [numbers_of.setdefault(tuple(packed(plane, c, r) for plane in bits), len(numbers_of))
                 for c in range(width) for r in range(ROWS - 1, -1, -1)]
        out.append(f"static const uint16_t {low}_tiles[] = {{\n    " + ",\n    ".join(
            ", ".join(map(str, tiles[k : k + 20])) for k in range(0, len(tiles), 20)) + "};")
        for i, l in enumerate(layouts):
            used += [p for p in l["patterns"] if p not in used]
            numbers = [used.index(p) for p in l["patterns"]]
            out.append(f"static const uint8_t {low}_{i}_patterns[] = {{\n    {c_bytes(numbers)}}};")
            words = [", ".join(f"0x{v:04x}" for v in l["ways"][k : k + 12]) for k in range(0, width, 12)]
            out.append(f"static const uint16_t {low}_{i}_ways[] = {{\n    " + ",\n    ".join(words) + "};")
            for k, s in enumerate(l["shafts"]):
                if s["vines"]:
                    out.append(f"static const struct spot {low}_{i}_vines_{k}[] = " +
                               c_list(map(c_list, s["vines"])) + ";")
            if l["shafts"]:
                out.append(f"static const struct shaft {low}_{i}_shafts[] = {{")
                for k, s in enumerate(l["shafts"]):
                    vine = f"{low}_{i}_vines_{k}" if s["vines"] else "0"
                    out.append(f"    {{{s['x']}, {s['w']}, {s['mats']}, {len(s['vines'])}, {vine}}},")
                out.append("};")
            out.append(f"static const struct spot {low}_{i}_cheese[] = " +
                       c_list(map(c_list, l["cheese"])) + ";")
        out.append(f"static const struct layout {low}_layouts[] = {{")
        for i, l in enumerate(layouts):
            out.append(f"    {{{low}_{i}_patterns, {low}_{i}_ways, {len(l['shafts'])}, {len(l['cheese'])}, "
                       f"{f'{low}_{i}_shafts' if l['shafts'] else 0}, {low}_{i}_cheese}},")
        out.append("};")
        scenes.append(f"    {{\"{name}\", {world + 1}, {room + 1}, {width * 8}, {finish}, "
                      f"{low}_tiles, {len(layouts)}, {low}_layouts}},")
    out += ["", "static const struct scene scenes[] = {", *scenes, "};", ""]

    out += ["// Two pictures of each, shown in turn for gray; 8 columns, bottom pixel first",
            "static const uint8_t scene_tiles[][2][8] = {",
            *(f"    {c_list(c_list(p) for p in t)}," for t in numbers_of), "};", ""]

    # Floor, ladder, post, vine and window tiles
    kinds = [0]
    table = []
    for p in used:
        tiles = floor_tiles(p)
        kinds += [t for t in dict.fromkeys(tiles) if t not in kinds]
        table.append([kinds.index(t) for t in tiles])
    art = []
    for t in kinds:
        bank = byte(5, 0x8102 + (t >> 6))
        px = tile(bank * 64 + (t & 63)) if t not in BLANK | {0} else [[0] * 8] * 8
        art.append([sum(128 >> y for y in range(8) if px[7 - y][x]) for x in range(8)])
    out += ["// Drawn over the scene: 8 columns per tile, bottom pixel first. Number 0 is empty.",
            "static const uint8_t floor_tiles[][8] = {",
            *(f"    {c_list(f'0x{v:02x}' for v in a)}," for a in art), "};",
            "// A column of them, bottom one first",
            "static const uint8_t floor_patterns[][20] = {",
            *(f"    {c_list(reversed(t))}," for t in table), "};", ""]
    (OUT / "land.h").write_text("\n".join(out))
    (OUT / "cast.h").write_text("\n".join(emit_sprites()))
    print(f"Wrote land.h ({len(numbers_of)} tiles) and cast.h to {OUT}")
    if len(sys.argv) == 3:
        preview(Path(sys.argv[2]), pictures)


def preview(folder, pictures):
    from PIL import Image
    folder.mkdir(exist_ok=True)
    for name, cells, bits, layouts in pictures:
        w = len(cells) * 8
        sheet = Image.new("RGB", (w, 166 * (2 + len(layouts))), (110, 110, 110))
        for c, column in enumerate(cells):
            for r, (n, palette) in enumerate(column):
                for y, line in enumerate(tile(n)):
                    for x, v in enumerate(line):
                        sheet.putpixel((c * 8 + x, r * 8 + y), tuple(bytes.fromhex(NES[palette[v]])))
        for i in range(1 + len(layouts)):
            for y in range(ROWS * 8):
                for x in range(w):
                    v = 255 - (bits[0][y][x] + bits[1][y][x]) * 255 // 2
                    sheet.putpixel((x, 166 * (i + 1) + y), (v, v, v))
        for i, l in enumerate(layouts):
            for c, p in enumerate(l["patterns"]):
                for r, t in enumerate(floor_tiles(p)):
                    if t:
                        px = tile(byte(5, 0x8102 + (t >> 6)) * 64 + (t & 63))
                        for y in range(8):
                            for x in range(8):
                                v = px[y][x]
                                on = t not in BLANK and v
                                sheet.putpixel((c * 8 + x, 166 * (i + 2) + r * 8 + y),
                                               (0, 0, 0) if on else (255, 255, 255))
        sheet.save(folder / f"{name.lower()}.png")


if __name__ == "__main__":
    main()
