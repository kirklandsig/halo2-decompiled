#!/usr/bin/env python3
"""port/menus/pictures.py: compare the pictures two runs kept of each screen.

With --ready and --pictures, run.py checks for a picture before a press
and saves the newest one afterward if available. Each file is named
PATH-LINE-SCREEN.bmp. Matching names in the Linux and Windows runs
identify the same script step and screen. The same row should have the
focus, and the text, list rows and buttons should line up.

    python3 port/menus/pictures.py LINUX WINDOWS              # one line per compared pair
    python3 port/menus/pictures.py LINUX WINDOWS --sheets DIR # and the pairs side by side, to look at

Start at main. pairs_by_screen picks up to three matching pairs per screen
by default. It takes one from each script path before taking a second
from any path. The table skips pairs with no top screen.

compare scores the writing alone because the backdrop moves. It looks for
bright strokes at least three rows high against darker pixels on either side.

'missing' is the fraction of writing pixels in the first picture with no
writing within REACH pixels in the second. 'extra' measures the reverse.
Each score is the worst fraction in bands of up to BAND rows with at least
LEAST writing pixels, starting every half band.

High scores suggest missing, clipped or displaced text. Check the sheets
even for low scores. A missing line should stand out in every pair for that
screen. Blinking text, rotating pictures and randomly chosen player names
can differ in just some pairs.

Screen 0x0 means the runner finds no top screen. This usually happens in a
level with no menu open, where everything moves. Such a pair appears only
on the sheets and is not compared.

The pictures show the player's own game. Keep them under build/ and delete
them after inspection. Python 3, standard library only.
"""

import argparse
import multiprocessing
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
from runner.pictures_drawn import NO_SCREEN  # noqa: E402

NAME_RE = re.compile(r"^(?P<path>.+)-(?P<line>\d+)-(?P<screen>0x[0-9a-f]+)\.bmp$")
# A candidate pixel has brightness at least BRIGHT and exceeds both pixels
# SIDE places to its left and right by at least STEP.
SIDE, STEP, BRIGHT = 5, 40, 90
REACH = 2
BAND, LEAST = 12, 30
PAIRS_A_SCREEN = 3


def bitmap_rows(data):
    """Return the width, height and four-byte pixel rows of a BMP, top first."""
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    stride = width * 4
    pixels = memoryview(data)
    rows = [pixels[offset + y * stride:offset + (y + 1) * stride] for y in range(abs(height))]
    if height > 0:
        rows.reverse()
    return width, abs(height), rows


def read_gray(path):
    """A 32-bit BMP's width, height and rows of brightness, top first."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:2] != b"BM" or struct.unpack_from("<H", data, 28)[0] != 32:
        raise ValueError("%s is no 32-bit picture" % path)
    width, height, rows = bitmap_rows(data)
    gray = [[max(p) for p in zip(row[0::4], row[1::4], row[2::4])] for row in rows]
    return width, height, gray


def writing(rows):
    """Finds the pixels that look like writing in the picture.
    Returns one bit mask per row, with bit x set for column x."""
    out = []
    for row in rows:
        bits = 0
        if max(row) >= BRIGHT:
            for x in range(SIDE, len(row) - SIDE):
                v = row[x]
                if v >= BRIGHT and v - row[x - SIDE] >= STEP and v - row[x + SIDE] >= STEP:
                    bits |= 1 << x
        out.append(bits)
    return tall(out)


def tall(marks):
    """Keep strokes that span three consecutive rows, allowing a pixel of
    sideways movement. This filters out the backdrop's thin horizontal dashes."""
    wide = [0, 0] + [bits | bits << 1 | bits >> 1 for bits in marks] + [0, 0]
    out = []
    for y, bits in enumerate(marks):
        two_above, above, _, below, two_below = wide[y:y + 5]
        out.append(bits & ((two_above & above) | (above & below) | (below & two_below)))
    return out


def spread(marks):
    """MARKS with every place grown by REACH pixels each way."""
    wide = []
    for bits in marks:
        for i in range(1, REACH + 1):
            bits |= bits << 1 | bits >> 1
        wide.append(bits)
    out = []
    for y in range(len(wide)):
        bits = 0
        for i in range(max(0, y - REACH), min(len(wide), y + REACH + 1)):
            bits |= wide[i]
        out.append(bits)
    return out


def ones(marks):
    return sum(bin(bits).count("1") for bits in marks)


def worst_band(marks, gone):
    """The largest fraction of a sampled band's writing (MARKS) that is in GONE."""
    worst = 0.0
    for y in range(0, len(marks), BAND // 2):
        there = ones(marks[y:y + BAND])
        if there >= LEAST:
            worst = max(worst, ones(gone[y:y + BAND]) / float(there))
    return worst


def missing_fraction(marks, other_spread):
    """Measure the worst band of writing with no nearby match in the other picture."""
    gone = [row & ~other for row, other in zip(marks, other_spread)]
    return worst_band(marks, gone)


def compare(pair):
    """Compares the writing in two BMP files.
    Returns their writing pixel counts, followed by the worst fractions
    of missing and extra writing in any sampled band."""
    first, second = (writing(read_gray(path)[2]) for path in pair)
    missing = missing_fraction(first, spread(second))
    extra = missing_fraction(second, spread(first))
    return ones(first), ones(second), missing, extra


def names_in(folder):
    """{(path, line, screen): file} of a folder's pictures."""
    out = {}
    for name in sorted(os.listdir(folder)):
        m = NAME_RE.match(name)
        if m:
            out[(m.group("path"), int(m.group("line")), int(m.group("screen"), 16))] = os.path.join(folder, name)
    return out


def pairs_by_screen(first, second, most=PAIRS_A_SCREEN):
    """Return pairs by screen and two lists of screens unique to either run.
    Each pair is (label, first file, second file). Pick up to MOST per screen,
    taking one from each path before taking a second from any path."""
    a, b = names_in(first), names_in(second)
    out = {}
    for key in sorted(set(a) & set(b)):
        out.setdefault(key[2], []).append(key)
    chosen = {}
    for screen, keys in out.items():
        paths, picked = set(), []
        for again in (False, True):
            for key in keys:
                if len(picked) < most and key not in picked and (again or key[0] not in paths):
                    paths.add(key[0])
                    picked.append(key)
        chosen[screen] = [("%s line %d" % key[:2], a[key], b[key]) for key in sorted(picked)]
    first_screens = {screen for _, _, screen in a}
    second_screens = {screen for _, _, screen in b}
    alone = [sorted(first_screens - second_screens), sorted(second_screens - first_screens)]
    return chosen, alone


def read_rows(path):
    """The picture's rows of red, green and blue bytes at half its size."""
    with open(path, "rb") as f:
        width, _, pixels = bitmap_rows(f.read())
    rows = []
    for row in pixels[::2]:
        out = bytearray(width // 2 * 3)
        out[0::3], out[1::3], out[2::3] = row[2::8], row[1::8], row[0::8]
        rows.append(bytes(out))
    return rows


def write_png(path, rows):
    """Write rows of RGB bytes as a non-interlaced PNG."""
    bit_depth, rgb_color_type = 8, 2
    deflate_compression, standard_filters, no_interlace = 0, 0, 0
    raw = b"".join(b"\0" + r for r in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" +
                chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]) // 3, len(rows), bit_depth, rgb_color_type,
                                          deflate_compression, standard_filters, no_interlace)) +
                chunk(b"IDAT", zlib.compress(raw, 6)) +
                chunk(b"IEND", b""))


def sheet(job):
    """One sheet: each pair in a line, the first run's picture on the left."""
    path, pairs = job
    rows = []
    for _, a, b in pairs:
        for x, y in zip(read_rows(a), read_rows(b)):
            rows.append(x + b"\xff\xff\xff" * 4 + y)
        rows += [b"\xff" * len(rows[-1])] * 4
    write_png(path, rows)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("first", help="the folder of the first run's pictures (Linux)")
    ap.add_argument("second", help="the other run's (Windows)")
    ap.add_argument("--most", type=int, default=PAIRS_A_SCREEN, help="pairs compared for each screen (%d)" %
                    PAIRS_A_SCREEN)
    ap.add_argument("--apart", type=float, default=0.5, help="mark a pair different if the fraction of missing or "
                    "extra writing in the worst sampled band reaches this value (0.5)")
    ap.add_argument("--sheets", metavar="FOLDER", help="write the pairs side by side, four a sheet, as PNG")
    ap.add_argument("--jobs", type=int, default=4)
    args = ap.parse_args(argv)
    chosen, alone = pairs_by_screen(args.first, args.second, args.most)
    flat = [(screen, pair) for screen in sorted(chosen) for pair in chosen[screen]]
    judged, found = [(screen, pair) for screen, pair in flat if screen != NO_SCREEN], {}
    with multiprocessing.Pool(args.jobs) as pool:
        got = pool.map(compare, [pair[1:] for _, pair in judged])
        print("screen  writing (first, second)  missing  extra  taken at")
        for (screen, (name, _, _)), (a, b, missing, extra) in zip(judged, got):
            apart = max(missing, extra) >= args.apart
            found.setdefault(screen, []).append(apart)
            print("0x%-4x  %8d %8d        %5.2f  %5.2f  %s%s" % (screen, a, b, missing, extra, name,
                                                              "  DIFFERENT" if apart else ""))
        for which, screens in zip(("first", "second"), alone):
            if screens:
                print("only the %s run has a picture of: %s" % (which, ", ".join("0x%x" % s for s in screens)))
        different = sum(sum(v) for v in found.values())
        print("%d screens compared, %d pairs of pictures, %d of them different" % (len(found), len(judged), different))
        if len(flat) > len(judged):
            print("not compared: %d pairs of a level with no menu open (0x0)" % (len(flat) - len(judged)))
        for words, some in (("different in every pair", [s for s in sorted(found) if all(found[s])]),
                            ("in some", [s for s in sorted(found) if any(found[s]) and not all(found[s])])):
            if some:
                print("%s: %s" %
                      (words, ", ".join("0x%x (%d of %d)" % (s, sum(found[s]), len(found[s])) for s in some)))
        if args.sheets and flat:
            os.makedirs(args.sheets, exist_ok=True)
            jobs = []
            for i in range(0, len(flat), 4):
                path = os.path.join(args.sheets, "sheet-%03d.png" % (i // 4 + 1))
                jobs.append((path, [pair for _, pair in flat[i:i + 4]]))
                print("%s: %s" % (os.path.basename(path), "; ".join("0x%x %s" % (s, p[0]) for s, p in flat[i:i + 4])))
            pool.map(sheet, jobs)
    return 1 if different else 0


if __name__ == "__main__":
    sys.exit(main())
