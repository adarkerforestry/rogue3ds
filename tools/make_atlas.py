"""Turns the bitmap fonts into one GPU texture, as C source.

python tools/make_atlas.py OUT.c [--png FILE]
Texture: 1024x512, A8 (one byte of coverage a pixel), in the GPU's 8x8 tile order, top row first.
The places are those of engine/view/dc_atlas.h. --png also writes the picture as a grayscale PNG.
"""
import argparse
import math
import pathlib
import struct
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
sys.dont_write_bytecode = True
import pack_pc_font  # noqa: E402  (its CP437 table and its reader for the font files)

WIDTH, HEIGHT = 1024, 512
FIRST, LAST, COLUMNS = 32, 126, 16
# Font file, size of a letter, times, place in the texture. The large letters are the Atari ST's own with every
# pixel doubled: the camera draws them between one and two times their size, and only the edges get smoothed.
ST = ROOT / "vendor" / "atarist" / "atarist-normal.bdf"
SPLEEN = ROOT / "vendor" / "spleen"         # what the ST's font lacks: boxes and the DOS character set
FONTS = [
    (ST, 8, 16, 2, 0, 0),
    (ST, 8, 16, 1, 256, 0),
]
# Letters of 3x5 for the map on the bottom screen, from ! to ~, drawn for this. A digit is a row: 4 left, 2 middle, 1 right.
TINY_LEFT, TINY_STEP = 384, 8
TINY = """
22202 55000 57575 36236 51245 25253 22000 12221 42224 05250 02720 00024 00700 00020 11244
75557 26227 71747 71717 55711 74717 74757 71111 75757 75717
02020 02024 12421 07070 42124 61202 25743
25755 65656 34443 65556 74647 74644 34553 55755 72227 11152 55655 44447 57755
65555 25552 65644 25563 65655 34216 72222 55557 55522 55775 55255 55222 71247
64446 44211 31113 25000 00007 42000
03553 44656 03443 11353 02563 12722 03536 44655 20222 10116 45665 62227 05775
06555 02552 06564 03531 03444 03636 27221 05553 05552 05577 05225 05536 07367
32623 22222 62326 03600
""".split()
WHITE = (504, 240, 8, 16)       # a solid block, for lines and boxes

# Halos. Blurring every letter and wall piece here, once, costs the console only one more rectangle each.
# The sizes match engine/view/dc_atlas.h. A halo is light, and light adds up: the blurred pieces of a wall, laid
# side by side and added, give exactly the blur of the whole wall, with no seams.
GLOW_TOP, WALL_GLOW_TOP, BOX_GLOW_TOP = 256, 448, 480
TILE_GLOW_LEFT, TILE_GLOW_TOP = 384, 448
CELL_W, CELL_H = 24, 32
PIXEL = 0.75 / 8                        # of a map square, for one pixel of a halo (GLOW_PIXEL)
WALL_HALF, SQUARE_H = 0.1, 1.25         # a wall's half width, and the height of a map square
GLOW = [(1.0, 0.45), (3.0, 1.7)]        # blur in pixels, strength: a tight edge and a wide haze

# The soft line: one profile along x, the same on every row.
LINE = (384, 256, 32, 16)
LINE_SIGMA = 5.0

# The DOS character set: codes 0 to 31 and 127 to 255, large letters in 32 columns, halos in 21.
DOS_LEFT, DOS_COLUMNS = 512, 32
DOS_GLOW_LEFT, DOS_GLOW_TOP, DOS_GLOW_COLUMNS = 512, 256, 21
DOS_CODES = list(range(0, 32)) + list(range(127, 256))


def read_bdf(path, width, height):
    glyphs, code, rows = {}, None, None
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("ENCODING"):
            code = int(line.split()[1])
        elif line == "BITMAP":
            rows = []
        elif line == "ENDCHAR":
            glyphs[code] = rows
            rows = None
        elif rows is not None:
            bits = int(line, 16) >> (len(line) * 4 - width)
            rows.append([(bits >> (width - 1 - x)) & 1 for x in range(width)])
    for code in range(FIRST, LAST + 1):
        if len(glyphs[code]) != height:
            raise SystemExit("%s: letter %d has %d rows" % (path.name, code, len(glyphs[code])))
    return glyphs


def blur(cell, sigma):
    """A Gaussian blur. Rows and columns with no light stay out of the sums (they would add nothing)."""
    reach = 8
    weights = [math.exp(-i * i / (2 * sigma * sigma)) for i in range(-reach, reach + 1)]
    weights = [w / sum(weights) for w in weights]

    def along(rows):
        done = []
        for row in rows:
            lit = [x for x, value in enumerate(row) if value]
            result = [0.0] * len(row)
            if lit:
                for x in range(max(0, lit[0] - reach), min(len(row), lit[-1] + reach + 1)):
                    result[x] = sum(w * row[x + i - reach] for i, w in enumerate(weights)
                                    if 0 <= x + i - reach < len(row))
            done.append(result)
        return done
    turned = along([list(column) for column in zip(*along(cell))])
    return [list(row) for row in zip(*turned)]


def halo(cell):
    layers = [(blur(cell, sigma), strength) for sigma, strength in GLOW]
    return [[min(255, round(255 * sum(layer[y][x] * strength for layer, strength in layers)))
             for x in range(len(cell[0]))] for y in range(len(cell))]


def wall_piece(joins):
    """The part of a wall inside its own square. joins: 1 up, 2 down, 4 left, 8 right."""
    fine = 8
    cell = [[0.0] * CELL_W for _ in range(CELL_H)]
    xs = [((x + 0.5) / fine - CELL_W / 2) * PIXEL for x in range(CELL_W * fine)]
    ys = [((y + 0.5) / fine - CELL_H / 2) * PIXEL for y in range(CELL_H * fine)]
    left, right = -(0.5 if joins & 4 else WALL_HALF), (0.5 if joins & 8 else WALL_HALF)
    top, bottom = -(SQUARE_H / 2 if joins & 1 else WALL_HALF), (SQUARE_H / 2 if joins & 2 else WALL_HALF)
    across = [left <= px <= right for px in xs]
    narrow = [abs(px) <= WALL_HALF for px in xs]
    for y, py in enumerate(ys):
        flat, tall = abs(py) <= WALL_HALF, top <= py <= bottom
        if not (flat or tall):
            continue
        for x in range(len(xs)):
            if (flat and across[x]) or (narrow[x] and tall):
                cell[y // fine][x // fine] += 1 / (fine * fine)
    return cell


# The dungeon in box symbols, drawn here at a square's own shape so that they meet on all sides. The order
# is that of TILE_ in dc_atlas.h: level, upright, four corners, crossing (a door), shade (a passage).
TILE_W, TILE_H, TILE_TOP, TILE_STEP = 16, 20, 196, 20
TILES = [(0, 0, 1, 1), (1, 1, 0, 0), (0, 1, 0, 1), (0, 1, 1, 0), (1, 0, 0, 1), (1, 0, 1, 0), (1, 1, 1, 1), None]


def tile_piece(arms):
    """Two lines 2 wide with 2 between them. Where an arm leaves, the lines open for it."""
    if arms is None:
        return [[255 * ((x // 2 + y // 2) % 2) for x in range(TILE_W)] for y in range(TILE_H)]
    up, down, left, right = arms
    wide, high = range(5, 11), range(7, 13)         # the double line, with its gap
    cell = [[0] * TILE_W for _ in range(TILE_H)]
    for y in range(TILE_H):
        for x in range(TILE_W):
            on = ((x in wide or (left and x < 5) or (right and x > 10)) and y in high and (left or right)
                  or (y in high or (up and y < 7) or (down and y > 12)) and x in wide and (up or down))
            gap = ((x in (7, 8) and (y in (9, 10) or (up and y < 9) or (down and y > 10)))
                   or (y in (9, 10) and ((left and x < 7) or (right and x > 8))))
            cell[y][x] = 255 if on and not gap else 0
    return cell


def make_granite():
    """TILE_GRANITE (#): solid beveled stone block with subtle mortar seam."""
    cell = [[0] * TILE_W for _ in range(TILE_H)]
    for y in range(TILE_H):
        for x in range(TILE_W):
            border = (x == 0 or x == TILE_W - 1 or y == 0 or y == TILE_H - 1)
            corner = (x in (0, TILE_W - 1) and y in (0, TILE_H - 1))
            inner_seam = (x in (1, TILE_W - 2) or y in (1, TILE_H - 2))
            if corner:
                cell[y][x] = 0
            elif border:
                cell[y][x] = 110
            elif inner_seam:
                cell[y][x] = 220 if (x == 1 or y == 1) else 190
            else:
                cell[y][x] = 255
    return cell


def make_vein():
    """TILE_VEIN (%): dense shaded magma/quartz mineral vein block (CP437 0xB2 feel)."""
    cell = [[0] * TILE_W for _ in range(TILE_H)]
    for y in range(TILE_H):
        for x in range(TILE_W):
            border = (x == 0 or x == TILE_W - 1 or y == 0 or y == TILE_H - 1)
            # Dense 75% pattern with diagonal bright crystalline streaks
            dense = ((x + y) % 2 == 0) or (x % 2 == 0 and y % 4 != 3) or ((x * 3 + y * 5) % 7 == 0)
            if border:
                cell[y][x] = 150 if (x + y) % 2 == 0 else 60
            elif dense:
                cell[y][x] = 255 if ((x + y * 2) % 6 == 0) else 225
            else:
                cell[y][x] = 40
    return cell


def make_rubble():
    """TILE_RUBBLE (:): medium stippled rubble chunks (CP437 0xB1 feel)."""
    cell = [[0] * TILE_W for _ in range(TILE_H)]
    # 2x2 irregular rock clusters scattered across the square
    for y in range(1, TILE_H - 1):
        for x in range(1, TILE_W - 1):
            bx, by = x // 2, y // 2
            chk = (bx + by) % 2 == 0
            chip = ((bx * 5 + by * 3) % 4 == 1) and ((x + y) % 2 == 0)
            if chk and not (x in (1, TILE_W - 2) and y in (1, TILE_H - 2)):
                cell[y][x] = 235 if (x % 2 == 0 and y % 2 == 0) else 195
            elif chip:
                cell[y][x] = 175
    return cell


def make_door_closed():
    """TILE_DOOR_CLOSED (+): cross/double-framed closed door with latch."""
    cell = [[0] * TILE_W for _ in range(TILE_H)]
    for y in range(TILE_H):
        for x in range(TILE_W):
            outer = (1 <= x <= TILE_W - 2 and 1 <= y <= TILE_H - 2)
            frame = outer and (x in (1, 2, TILE_W - 3, TILE_W - 2) or y in (1, 2, TILE_H - 3, TILE_H - 2))
            cross_v = (x in (7, 8) and 2 <= y <= TILE_H - 3)
            cross_h = (y in (9, 10) and 2 <= x <= TILE_W - 3)
            panel = (4 <= x <= 5 or 10 <= x <= 11) and (4 <= y <= 7 or 12 <= y <= 15)
            latch = (x in (6, 7, 8, 9) and y in (8, 9, 10, 11))
            if frame or cross_v or cross_h:
                cell[y][x] = 255
            elif latch:
                cell[y][x] = 240
            elif panel:
                cell[y][x] = 100
    return cell


def make_shop():
    """TILE_SHOP (1-6): framed solid doorway with hollow archway interior for shop digit."""
    cell = [[0] * TILE_W for _ in range(TILE_H)]
    for y in range(TILE_H):
        for x in range(TILE_W):
            # Rounded top corners for iconic storefront arch
            if (x in (0, TILE_W - 1) and y in (0, 1)) or (x in (1, TILE_W - 2) and y == 0):
                continue
            lintel = (0 <= y <= 3)
            pillar = (0 <= x <= 2 or TILE_W - 3 <= x <= TILE_W - 1)
            sill = (TILE_H - 2 <= y <= TILE_H - 1)
            inner_arch = (x in (3, TILE_W - 4) and y == 4)
            if lintel or pillar or sill or inner_arch:
                # Subtle awning stripes on lintel
                if lintel and y == 1 and (x % 4 < 2):
                    cell[y][x] = 180
                else:
                    cell[y][x] = 255
            elif (y == 4 and 4 <= x <= TILE_W - 5) or (x in (3, TILE_W - 4) and 5 <= y <= TILE_H - 3):
                cell[y][x] = 90
    return cell


# The solid blocks of the DOS map, after the eight above, with the strength of their halos.
DOS_TILES = [
    (make_granite(), 0.24),
    (make_vein(), 0.28),
    (make_rubble(), 0.36),
    (make_door_closed(), 0.38),
    (make_shop(), 0.42),
]


def tile_halo_piece(tile, strength):
    """Map a 16x20 tile (1.0 x 1.25 map square) into the 24x32 halo cell using exact GLOW_PIXEL scale."""
    cell = [[0.0] * CELL_W for _ in range(CELL_H)]
    half_w, half_h = 0.5, SQUARE_H * 0.5
    fine = 4
    for y in range(CELL_H * fine):
        py = ((y + 0.5) / fine - CELL_H * 0.5) * PIXEL
        if abs(py) > half_h:
            continue
        ty = int((py + half_h) / SQUARE_H * TILE_H)
        ty = max(0, min(TILE_H - 1, ty))
        for x in range(CELL_W * fine):
            px = ((x + 0.5) / fine - CELL_W * 0.5) * PIXEL
            if abs(px) > half_w:
                continue
            tx = int((px + half_w) / 1.0 * TILE_W)
            tx = max(0, min(TILE_W - 1, tx))
            cell[y // fine][x // fine] += (tile[ty][tx] / 255.0) * strength / (fine * fine)
    return cell


def letter_piece(glyph):
    cell = [[0.0] * CELL_W for _ in range(CELL_H)]
    for y in range(16):
        for x in range(8):
            cell[8 + y][8 + x] = float(glyph[y][x])
    return cell


# Boxes and bars, after the letters of the 8x16 font: the order of the BOX_ names in dc_atlas.h.
BOXES = [0x2554, 0x2550, 0x2557, 0x2551, 0x255A, 0x255D, 0x2561, 0x255E,
         0x2588, 0x258C, 0x2591, 0x25B2, 0x25BC, 0x2592, 0x256C]
BOX_FIRST = 128
LEVEL_LINES = {0x2554, 0x2550, 0x2557, 0x255A, 0x255D, 0x2561, 0x255E, 0x256C}


def box_glyph(glyphs, code):
    """Spleen's level lines are half as thick as its uprights. Here they are the same, like the walls above."""
    rows = list(glyphs[code])
    if code in LEVEL_LINES:
        rows[5], rows[9] = rows[6], rows[8]
    return rows


def box_strength(glyph):
    """A halo's pixel is a screen pixel here. Light adds up over a solid block until its color is gone, so
    the fuller the letter, the less it gets."""
    ink = sum(map(sum, glyph))
    return 0.22 if ink > 60 else 0.4 if ink == 32 and glyph[0] != glyph[1] else min(0.8, 28 / ink)


def box_piece(glyph, strength=None):
    strength = box_strength(glyph) if strength is None else strength
    cell = [[0.0] * CELL_W for _ in range(CELL_H)]
    for y in range(16):
        for x in range(8):
            cell[8 + y][8 + x] = strength * glyph[y][x]
    return cell


def dos_strength(glyph):
    """Letter-like pictures glow as a letter does; the fuller the picture, the less, down to a box's 0.22."""
    ink = sum(map(sum, glyph))
    return 1.0 if ink <= 36 else max(0.22, 36 / ink)


def dos_glyphs():
    """The 8x16 pictures of codes 0 to 31 and 127 to 255 as rows of bits, in DOS_CODES order."""
    source = pack_pc_font.read_glyphs(SPLEEN / "spleen-8x16.bdf")
    # Spleen lacks three symbols of the control range: hand drawn, as in pack_pc_font.py.
    right = [0, 0, 0, 0x40, 0x60, 0x70, 0x78, 0x7C, 0x7C, 0x78, 0x70, 0x60, 0x40, 0, 0, 0]
    source.setdefault(0x25BA, right)
    source.setdefault(0x25C4, [int("{:08b}".format(value)[::-1], 2) for value in right])
    source.setdefault(0x221F, [0, 0, 0, *([0x20] * 8), 0x3E, 0, 0, 0, 0])
    unicode = [*pack_pc_font.CONTROLS, *(ord(c) for c in bytes(range(32, 256)).decode("cp437"))]
    unicode[127] = 0x2302
    result = []
    for code in DOS_CODES:
        if unicode[code] not in source:
            raise SystemExit("no picture for CP437 code %d (U+%04X)" % (code, unicode[code]))
        rows = source[unicode[code]]
        result.append([[(row >> (7 - x)) & 1 for x in range(8)] for row in rows])
    return result


def line_piece():
    """Bright down the middle, dark at both long sides: a Gaussian, lowered so the outer columns are exactly 0."""
    width, height = LINE[2], LINE[3]
    middle = (width - 1) / 2
    gauss = [math.exp(-(x - middle) ** 2 / (2 * LINE_SIGMA ** 2)) for x in range(width)]
    low, high = gauss[0], max(gauss)
    row = [max(0, min(255, round(255 * (g - low) / (high - low)))) for g in gauss]
    return [list(row) for _ in range(height)]


def tile_index(x, y):
    """Where a pixel sits in the GPU's order: 8x8 tiles, and inside a tile the bits of x and y interleaved."""
    inside = sum(((x >> b & 1) << (2 * b)) | ((y >> b & 1) << (2 * b + 1)) for b in range(3))
    return ((y // 8) * (WIDTH // 8) + x // 8) * 64 + inside


def place(image, cell, left, top):
    for y, row in enumerate(cell):
        image[top + y][left:left + len(row)] = bytes(row)


def make_image():
    """The picture, row by row, top row first."""
    image = [bytearray(WIDTH) for _ in range(HEIGHT)]
    for path, width, height, times, left, top in FONTS:
        glyphs = read_bdf(path, width, height)
        w, h = width * times, height * times
        for code in range(FIRST, LAST + 1):
            ox = left + (code - FIRST) % COLUMNS * w
            oy = top + (code - FIRST) // COLUMNS * h
            for y in range(h):
                for x in range(w):
                    if glyphs[code][y // times][x // times]:
                        image[oy + y][ox + x] = 255
            if times == 2:
                place(image, halo(letter_piece(glyphs[code])), (code - FIRST) % COLUMNS * CELL_W,
                      GLOW_TOP + (code - FIRST) // COLUMNS * CELL_H)
    for i, rows in enumerate(TINY, 1):
        place(image, [[255 * (int(row) >> bit & 1) for bit in (2, 1, 0)] for row in rows],
              TINY_LEFT + i % COLUMNS * TINY_STEP, i // COLUMNS * TINY_STEP)
    for joins in range(16):
        place(image, halo(wall_piece(joins)), joins * CELL_W, WALL_GLOW_TOP)
    glyphs = read_bdf(SPLEEN / "spleen-8x16.bdf", 8, 16)
    for i, code in enumerate(BOXES):
        at = BOX_FIRST - FIRST + i
        glyph = box_glyph(glyphs, code)
        place(image, [[255 * bit for bit in row] for row in glyph], 256 + at % COLUMNS * 8, at // COLUMNS * 16)
        place(image, halo(box_piece(glyph)), i * CELL_W, BOX_GLOW_TOP)
    for i, arms in enumerate(TILES):
        place(image, tile_piece(arms), i * TILE_STEP, TILE_TOP)
    for i, (tile, strength) in enumerate(DOS_TILES):
        place(image, tile, (len(TILES) + i) * TILE_STEP, TILE_TOP)
        place(image, halo(tile_halo_piece(tile, strength)), TILE_GLOW_LEFT + i * CELL_W, TILE_GLOW_TOP)
    for y in range(WHITE[3]):
        for x in range(WHITE[2]):
            image[WHITE[1] + y][WHITE[0] + x] = 255
    place(image, line_piece(), LINE[0], LINE[1])
    for i, glyph in enumerate(dos_glyphs()):
        ox, oy = DOS_LEFT + i % DOS_COLUMNS * 16, i // DOS_COLUMNS * 32
        place(image, [[255 * bit for bit in row for _ in range(2)] for row in glyph for _ in range(2)], ox, oy)
        if any(map(any, glyph)):
            place(image, halo(box_piece(glyph, dos_strength(glyph))),
                  DOS_GLOW_LEFT + i % DOS_GLOW_COLUMNS * CELL_W, DOS_GLOW_TOP + i // DOS_GLOW_COLUMNS * CELL_H)
    return image


def write_png(path, image):
    """A grayscale PNG, 8 bits a pixel."""
    rows = b"".join(b"\0" + bytes(row) for row in image)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    signature = bytes([137, 80, 78, 71, 13, 10, 26, 10])
    path.write_bytes(signature + chunk(b"IHDR", struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 0, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", type=pathlib.Path, help="the C file")
    parser.add_argument("--png", type=pathlib.Path, help="also write the texture as a grayscale PNG")
    args = parser.parse_args()
    image = make_image()
    tiled = bytearray(WIDTH * HEIGHT)
    for y in range(HEIGHT):
        for x in range(WIDTH):
            tiled[tile_index(x, y)] = image[y][x]
    words = [int.from_bytes(tiled[i:i + 4], "little") for i in range(0, len(tiled), 4)]
    out = ["/* Made by tools/make_atlas.py from vendor/atarist and vendor/spleen. */", "#include \"dc_atlas.h\"", "",
           "const uint32_t atlas_pixels[%d] = {" % len(words)]
    out += ["    " + " ".join("0x%08x," % word for word in words[i:i + 12]) for i in range(0, len(words), 12)]
    out += ["};", ""]
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text("\n".join(out), encoding="ascii", newline="\n")
    if args.png:
        write_png(args.png, image)


if __name__ == "__main__":
    main()
