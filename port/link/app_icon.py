#!/usr/bin/env python3
"""port/link/app_icon.py: draws the port's icon, a ring under construction above a planet, and a cog in its place for the
settings window.

The icon exists only as the shapes below. These are made from them:

- the images inside halo2-port.exe and halo2-settings.exe, which their builds get from start_words()
  (port/runtime/windows/start_image.h says where they go);
- the Android app's drawables, written into its source with --write.

    python3 port/link/app_icon.py --write            # after a change of the shapes
    python3 port/link/app_icon.py --check            # whether the app's files are up to date
    python3 port/link/app_icon.py --sheet icon.png   # all sizes side by side, to look at, the cog's below

The shapes lie in a square of 512 units with y going down. A polygon is a color and its corners.
The icon is the project's own drawing. It takes nothing from the game's logo, lettering or artwork.
"""
import argparse
import math
from pathlib import Path
import struct
import sys
import zlib

SIDE = 512
SKY_TOP, SKY_BOTTOM = (0x0A, 0x16, 0x22), (0x14, 0x2F, 0x40)
AIR, PLANET = (0x24, 0x58, 0x6B), (0x1B, 0x46, 0x57)
RING_INSIDE, RING_OUTSIDE = (0x4F, 0xB3, 0xA4), (0x7D, 0xE0, 0xCE)
AMBER, WHITE = (0xFF, 0xCD, 0x7A), (0xE9, 0xF3, 0xF2)
CORNER = 112                                    # radius of the Windows icon's rounded corners
STARS = ((400, 92, 6), (330, 66, 4), (122, 88, 5), (448, 176, 4), (420, 420, 5), (70, 180, 4))
PLANETS = ((AIR, 96, 452, 196), (PLANET, 84, 470, 176))
STARS_FROM = 32                                 # smaller images leave out the stars

# ---- the shapes ----


def circle(x, y, radius, corners=96):
    return [(x + radius * math.cos(2 * math.pi * k / corners), y + radius * math.sin(2 * math.pi * k / corners))
            for k in range(corners)]


def ring_corner(degrees, edge):
    """A point of the ring. edge is -1 on its upper edge and 1 on its lower one."""
    radius, height, tilt, turn = 178, 30.6, 0.42, math.radians(-22)
    x, y = radius * math.cos(math.radians(degrees)), radius * math.sin(math.radians(degrees)) * tilt + edge * height
    return (SIDE / 2 + x * math.cos(turn) - y * math.sin(turn), SIDE / 2 + x * math.sin(turn) + y * math.cos(turn))


def ring_part(first, last):
    """The piece of the ring from one angle to another, in degrees. 0 to 180 is the side in front."""
    steps = max(1, round((last - first) / 6))
    angles = [first + (last - first) * k / steps for k in range(steps + 1)]
    return [ring_corner(a, -1) for a in angles] + [ring_corner(a, 1) for a in reversed(angles)]


def ring():
    """The ring's polygons from back to front: the finished part and the blocks of the open side."""
    def blocks(first, last):
        # Every other block is white.
        return [(WHITE if a % 24 == 0 else AMBER, ring_part(a + 0.5, a + 9.6)) for a in range(first, last, 12)]
    return ([(RING_INSIDE, ring_part(180, 288))] + blocks(288, 360) + blocks(0, 72) + [(RING_OUTSIDE, ring_part(72, 180))])


def cog():
    """The settings window's cog, with its hole: the outline goes on into the hole's, and back over the same line."""
    teeth, outside, body, hole = 8, 190, 142, 62
    outline = []
    for tooth in range(teeth):
        # A tooth is narrower at its end.
        for degrees, radius in ((-14, body), (-9.5, outside), (9.5, outside), (14, body), (22.5, body)):
            angle = math.radians(360 * tooth / teeth + degrees)
            outline.append((SIDE / 2 + radius * math.cos(angle), SIDE / 2 + radius * math.sin(angle)))
    inside = circle(SIDE / 2, SIDE / 2, hole)
    return [(WHITE, outline + outline[:1] + inside + inside[:1])]


def tile():
    """The rounded square of the Windows icon."""
    corners = []
    for x, y, first in ((SIDE - CORNER, SIDE - CORNER, 0), (CORNER, SIDE - CORNER, 90), (CORNER, CORNER, 180),
                        (SIDE - CORNER, CORNER, 270)):
        corners += [(x + CORNER * math.cos(math.radians(first + a)), y + CORNER * math.sin(math.radians(first + a)))
                    for a in range(0, 91, 6)]
    return corners


# ---- the Windows icon ----

SIZES = (16, 24, 32, 48, 64, 256)
SUBROWS = 8                                     # rows looked at within one row of the image
COLOR_PLANES = 1
BITS_PER_PIXEL = 32


def coverage(corners, size):
    """How much of each pixel a polygon covers: {row: [share, ...]} for the rows it reaches."""
    scale = size / SIDE
    points = [(x * scale, y * scale) for x, y in corners]
    edges = [(a, b) if a[1] < b[1] else (b, a) for a, b in zip(points, points[1:] + points[:1]) if a[1] != b[1]]
    rows = {}
    for row in range(max(0, int(min(y for _, y in points))), min(size, int(max(y for _, y in points)) + 1)):
        shares = [0.0] * size
        for k in range(SUBROWS):
            y = row + (k + 0.5) / SUBROWS
            crossings = sorted(a[0] + (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) for a, b in edges if a[1] <= y < b[1])
            for left, right in zip(crossings[::2], crossings[1::2]):
                left, right = max(left, 0.0), min(right, float(size))
                for column in range(int(left), min(size, math.ceil(right))):
                    shares[column] += max(0.0, min(right, column + 1) - max(left, column)) / SUBROWS
        rows[row] = shares
    return rows


def image(size, front=ring):
    """The icon, with the shapes of front before the planet, as rows of (red, green, blue, opacity), each from 0 to 255."""
    pixels = []
    for row in range(size):
        down = (row + 0.5) / size
        pixels.append([[a + (b - a) * down for a, b in zip(SKY_TOP, SKY_BOTTOM)] for _ in range(size)])
    shapes = [(WHITE, circle(*star)) for star in STARS] if size >= STARS_FROM else []
    shapes += [(color, circle(x, y, radius)) for color, x, y, radius in PLANETS] + front()
    for color, corners in shapes:
        for row, shares in coverage(corners, size).items():
            for column, share in enumerate(shares):
                if share:
                    pixels[row][column] = [a + (b - a) * share for a, b in zip(pixels[row][column], color)]
    opacity = coverage(tile(), size)
    return [[tuple(round(c) for c in pixel) + (min(255, round(255 * opacity[row][column])),)
             for column, pixel in enumerate(line)] for row, line in enumerate(pixels)]


def png(rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    channel_bits, color_type_rgba = 8, 6
    compression_deflate, filter_method, interlace_none = 0, 0, 0
    header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), channel_bits, color_type_rgba,
                         compression_deflate, filter_method, interlace_none)
    data = b"".join(b"\0" + bytes(c for pixel in line for c in pixel) for line in rows)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(data, 9)) + chunk(b"IEND", b""))


def bitmap(rows):
    """Encode rows as a 32-bit BGRA Windows icon bitmap.

    The 40-byte header counts both the bottom-up pixel rows and the rows of
    the zeroed mask that hides nothing, so its height is twice the icon size.
    """
    size = len(rows)
    pixels = b"".join(bytes((b, g, r, a)) for line in reversed(rows) for r, g, b, a in line)
    # The mask uses one bit per pixel. Round each row up to a whole number of four-byte words.
    mask_alignment_bytes = 4
    bits_per_word = 8 * mask_alignment_bytes
    words_per_row = (size + bits_per_word - 1) // bits_per_word
    mask = bytes(words_per_row * mask_alignment_bytes * size)

    header_bytes, combined_height, uncompressed = 40, 2 * size, 0
    x_pixels_per_meter, y_pixels_per_meter = 0, 0
    palette_colors, important_colors = 0, 0
    header = struct.pack("<IiiHHIIiiII", header_bytes, size, combined_height, COLOR_PLANES, BITS_PER_PIXEL,
                         uncompressed, len(pixels) + len(mask), x_pixels_per_meter, y_pixels_per_meter,
                         palette_colors, important_colors)
    return header + pixels + mask


def windows_icon(front=ring):
    """The images for the program's resources and the list that names them: (list, [image, ...]).
    Image number 1 is the first. In the list a size of 256 is written as 0."""
    images = [bitmap(image(size, front)) if size < 256 else png(image(size, front)) for size in SIZES]
    reserved, icon_type, palette_colors = 0, 1, 0
    header = struct.pack("<HHH", reserved, icon_type, len(images))
    listed = b"".join(struct.pack("<BBBBHHIH", size % 256, size % 256, palette_colors, reserved,
                                  COLOR_PLANES, BITS_PER_PIXEL, len(data), number)
                      for number, (size, data) in enumerate(zip(SIZES, images), 1))
    return header + listed, images


def start_words(folder, front=ring):
    """Write the icon's images and their list into a folder, and name them to a program's start-up (start_image.h)."""
    listed, images = windows_icon(front)
    files = {"list": listed, **{str(number): data for number, data in enumerate(images, 1)}}
    for name, data in files.items():
        (folder / ("icon-" + name)).write_bytes(data)
    numbers = ", ".join(str(number) for number in range(1, len(images) + 1))
    return ['-DPORT_ICON_FILES="%s"' % (folder / "icon-").as_posix(), '-DPORT_ICON_NUMBERS="%s"' % numbers,
            '-DPORT_ICON_COUNT="%d"' % len(images)]


# ---- the Android app's icon ----

DRAWABLES = Path(__file__).resolve().parents[1] / "android" / "app" / "res" / "drawable"
MADE_BY = "<!-- Made by port/link/app_icon.py. Change the shapes there. -->"
CANVAS, SEEN = 108, 72                          # Android's icon canvas, and the middle part that launchers show


def android_path(corners):
    def place(value):
        return "%.4g" % ((CANVAS - SEEN) / 2 + value * SEEN / SIDE)
    return "M" + " ".join("%s,%s" % (place(x), place(y)) for x, y in corners) + "Z"


def vector(paths):
    lines = [MADE_BY,
             '<vector xmlns:android="http://schemas.android.com/apk/res/android"',
             '    android:width="72dp" android:height="72dp" android:viewportWidth="%d" android:viewportHeight="%d">' % (CANVAS, CANVAS)]
    lines += ['    <path android:fillColor="#%02X%02X%02X" android:pathData="%s" />' % (*color, path) for color, path in paths]
    return "\n".join(lines + ["</vector>", ""])


def android_files():
    """{file name: its text}. A launcher cuts the canvas to its own form, so the sky and the planet fill it."""
    sky = tuple((a + b) // 2 for a, b in zip(SKY_TOP, SKY_BOTTOM))
    behind = [(sky, "M0,0H%dV%dH0Z" % (CANVAS, CANVAS))]
    behind += [(WHITE, android_path(circle(*star, corners=12))) for star in STARS]
    behind += [(color, android_path(circle(x, y, radius, corners=48))) for color, x, y, radius in PLANETS]
    layers = "\n".join('    <%s android:drawable="@drawable/%s" />' % layer for layer in (
        ("background", "icon_sky"), ("foreground", "icon_ring"), ("monochrome", "icon_ring")))
    return {
        "icon.xml": '%s\n<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n%s\n</adaptive-icon>\n' % (
            MADE_BY, layers),
        "icon_sky.xml": vector(behind),
        "icon_ring.xml": vector([(color, android_path(corners)) for color, corners in ring()]),
    }


def stale():
    """The app's files that differ from what the shapes give."""
    return [name for name, text in android_files().items()
            if not (DRAWABLES / name).is_file() or (DRAWABLES / name).read_text(encoding="utf-8") != text]


def sheet():
    """All sizes in a row for each icon, on white, so that the corners show."""
    rows = []
    for front in (ring, cog):
        pictures = [image(size, front) for size in SIZES]
        for y in range(max(SIZES) + 8):
            line = []
            for size, picture in zip(SIZES, pictures):
                for x in range(size + 8):
                    r, g, b, a = picture[y][x] if y < size and x < size else (0, 0, 0, 0)
                    line.append(tuple(round(255 + (c - 255) * a / 255) for c in (r, g, b)) + (255,))
            rows.append(line)
    return png(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    what = parser.add_mutually_exclusive_group(required=True)
    what.add_argument("--write", action="store_true", help="write the Android app's drawables")
    what.add_argument("--check", action="store_true", help="say which of them are out of date")
    what.add_argument("--sheet", metavar="FILE", help="write all sizes of the Windows icons into one PNG file")
    args = parser.parse_args()
    if args.sheet:
        Path(args.sheet).write_bytes(sheet())
        return 0
    if args.write:
        for name, text in android_files().items():
            (DRAWABLES / name).write_text(text, encoding="utf-8")
        return 0
    old = stale()
    print("up to date" if not old else "run app_icon.py --write: " + ", ".join(old))
    return int(bool(old))


if __name__ == "__main__":
    sys.exit(main())
