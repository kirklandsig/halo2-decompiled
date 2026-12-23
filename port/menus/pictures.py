#!/usr/bin/env python3
"""port/menus/pictures.py: compare the pictures two runs kept of each screen.

run.py and set.py keep one picture of each screen a path's presses found, in
the folder --pictures names, as PATH-LINE-SCREEN.bmp. The same path played on
the Linux and on the Windows program gives pictures of the same names, taken
at the same step with the same row in the focus, so text, list rows and button
lines have to be in the same places:

    python3 port/menus/pictures.py LINUX WINDOWS              # a table, one line a screen
    python3 port/menus/pictures.py LINUX WINDOWS --sheets DIR # and the pairs side by side, to look at

The backdrop behind the menus moves, so two pictures are never the same. What
is compared is the writing: the pixels that stand out as brighter than what
is some pixels to either side of them, in strokes three rows high at least.
'missing' is the part of the first
picture's writing with nothing within REACH pixels of it in the second,
'extra' the other way round, each in the line of the picture where it is
worst (a band of BAND rows with LEAST pixels of writing at least). A line of
text or a list row that is not drawn, is cut off or has moved shows as a high
number; a low one still wants a look (--sheets). What is really missing is
missing in every pair of a screen; a line that blinks, a picture the game
turns, or a new player's name, which the game draws by lot, differs in some.
Pictures show the player's own game: they are for build/ alone and are
deleted once they have been looked at. Python 3, standard library only.
"""

import argparse
import multiprocessing
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
NAME_RE = re.compile(r"^(?P<path>.+)-(?P<line>\d+)-(?P<screen>0x[0-9a-f]+)\.bmp$")
# a pixel is writing when it is this much brighter than the pixels SIDE to its
# left and right, and this bright at least
SIDE, STEP, BRIGHT = 5, 40, 90
REACH = 2
BAND, LEAST = 12, 30
PAIRS_A_SCREEN = 3


def read_grey(path):
    """A 32-bit BMP's width, height and rows of brightness, top first."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:2] != b"BM" or struct.unpack_from("<H", data, 28)[0] != 32:
        raise ValueError("%s is no 32-bit picture" % path)
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    rows = []
    for y in range(abs(height)):
        row = data[offset + y * width * 4:offset + (y + 1) * width * 4]
        rows.append([max(p) for p in zip(row[0::4], row[1::4], row[2::4])])
    if height > 0:
        rows.reverse()
    return width, abs(height), rows


def writing(rows):
    """The places of the pixels that are writing, as one whole number a row
    (bit X set for the pixel X)."""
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
    """MARKS without what is less than three rows high: letters have strokes
    that go up, the thin rows of dashes that run across the backdrop do not."""
    wide = [0, 0] + [bits | bits << 1 | bits >> 1 for bits in marks] + [0, 0]
    return [bits & (wide[y] & wide[y + 1] | wide[y + 1] & wide[y + 3] | wide[y + 3] & wide[y + 4])
            for y, bits in enumerate(marks)]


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
    """The largest part of a line's writing (MARKS) that is in GONE."""
    worst = 0.0
    for y in range(0, len(marks), BAND // 2):
        there = ones(marks[y:y + BAND])
        if there >= LEAST:
            worst = max(worst, ones(gone[y:y + BAND]) / float(there))
    return worst


def compare(pair):
    """(the first picture's writing, the second's, the part of a line of the
    first's missing in the second, of the second's not in the first)."""
    marks = [writing(read_grey(path)[2]) for path in pair]
    wide = [spread(m) for m in marks]
    count = [ones(m) for m in marks]
    missing, extra = (worst_band(m, [a & ~b for a, b in zip(m, w)]) for m, w in ((marks[0], wide[1]),
                                                                                   (marks[1], wide[0])))
    return count[0], count[1], missing, extra


def names_in(folder):
    """{(path, line, screen): file} of a folder's pictures."""
    out = {}
    for name in sorted(os.listdir(folder)):
        m = NAME_RE.match(name)
        if m:
            out[(m.group("path"), int(m.group("line")), int(m.group("screen"), 16))] = os.path.join(folder, name)
    return out


def pairs_by_screen(first, second, most=PAIRS_A_SCREEN):
    """{screen: [(name, first's file, second's file)]}, at most MOST a
    screen, from as many paths as there are; and the screens only one of
    the two has."""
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
    alone = [sorted(set(k[2] for k in x) - set(k[2] for k in y)) for x, y in ((a, b), (b, a))]
    return chosen, alone


def read_rows(path):
    """The picture's rows of red, green and blue bytes at half its size."""
    with open(path, "rb") as f:
        data = f.read()
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    rows = []
    for y in range(0, abs(height), 2):
        at = offset + (abs(height) - 1 - y if height > 0 else y) * width * 4
        row = data[at:at + width * 4]
        out = bytearray(width // 2 * 3)
        out[0::3], out[1::3], out[2::3] = row[2::8], row[1::8], row[0::8]
        rows.append(bytes(out))
    return rows


def write_png(path, rows):
    raw = b"".join(b"\0" + r for r in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]) // 3, len(rows), 8, 2, 0, 0,
                                                                0)) + chunk(b"IDAT", zlib.compress(raw, 6)) +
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
    ap.add_argument("--apart", type=float, default=0.5, help="the part of a line missing or extra from which a "
                    "screen is called different (0.5)")
    ap.add_argument("--sheets", metavar="FOLDER", help="write the pairs side by side, four a sheet, as PNG")
    ap.add_argument("--jobs", type=int, default=4)
    args = ap.parse_args(argv)
    chosen, alone = pairs_by_screen(args.first, args.second, args.most)
    flat = [(screen, pair) for screen in sorted(chosen) for pair in chosen[screen]]
    found = {}
    with multiprocessing.Pool(args.jobs) as pool:
        got = pool.map(compare, [pair[1:] for _, pair in flat])
        print("screen  writing (first, second)  missing  extra  taken at")
        for (screen, (name, _, _)), (a, b, missing, extra) in zip(flat, got):
            apart = max(missing, extra) >= args.apart
            found.setdefault(screen, []).append(apart)
            print("0x%-4x  %8d %8d        %5.2f  %5.2f  %s%s" % (screen, a, b, missing, extra, name,
                                                              "  DIFFERENT" if apart else ""))
        for which, screens in zip(("first", "second"), alone):
            if screens:
                print("only the %s run has a picture of: %s" % (which, ", ".join("0x%x" % s for s in screens)))
        different = sum(sum(v) for v in found.values())
        print("%d screens compared, %d pairs of pictures, %d of them different" % (len(chosen), len(flat), different))
        for words, some in (("different in every pair", [s for s in sorted(found) if all(found[s])]),
                            ("in some", [s for s in sorted(found) if any(found[s]) and not all(found[s])])):
            if some:
                print("%s: %s" % (words, ", ".join("0x%x (%d of %d)" % (s, sum(found[s]), len(found[s])) for s in some)))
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
