"""The frames a run draws: how many and how fast, and what of each picture is lit."""
import os
import re
import struct
import zlib

# --draw-frames: port/graphics' setting for which frames are drawn (port/graphics/README.md, "One frame in N drawn"),
# and the longest time between two drawn frames the runner takes
DRAW_FRAMES, DRAW_FRAMES_MOST = "HALO2_PORT_DRAW_FRAMES", 5.0
# Every frame (--every-frame): the graphics device writes each presented frame to the frame file on the presenting
# thread (port/graphics' graphics_frame_file.c: HALO2_PORT_FRAME_FILE_THREAD=0 and HALO2_PORT_FRAME_FILE_SECONDS=0), and the
# runner reads each new one while the run goes, keeping its number, second, pixels not black and a checksum only (no
# picture). The picture is renamed into place before its note, so a picture not newer than the note that names it is
# that frame's. A menu frame with the 3D backdrop has more than BACKDROP_LIT of its 640 x 480 pixels lit, from
# BACKDROP_FROM seconds of the run on.
EVERY_FRAME_ENV = ("HALO2_PORT_FRAME_FILE_THREAD=0", "HALO2_PORT_FRAME_FILE_SECONDS=0")
BACKDROP_LIT = 290000
NEAR_BLACK_LIT = 1000
BACKDROP_FROM = 12.0


def frame_counts(data):
    """A frame file's counts (a 32-bit BMP, as port/graphics writes it): {pixels, lit (pixels not black), crc (of the
    pixel bytes)}; None when DATA is not such a picture."""
    if len(data) < 54 or data[:2] != b"BM":
        return None
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bits = struct.unpack_from("<H", data, 28)[0]
    n = width * abs(height)
    if bits != 32 or n <= 0 or len(data) < offset + 4 * n:
        return None
    px = data[offset:offset + 4 * n]
    # a pixel is black when its blue, green and red bytes are all 0: OR the three byte planes as numbers and count the
    # zero bytes left
    lit = int.from_bytes(px[0::4], "little") | int.from_bytes(px[1::4], "little") | \
        int.from_bytes(px[2::4], "little")
    return {"pixels": n, "lit": n - lit.to_bytes(n, "little").count(0),
            "crc": "%08x" % (zlib.crc32(px) & 0xffffffff)}


def note_frame(path):
    """The frame number in the frame file's note (a 'frame' line), or None."""
    try:
        with open(path) as f:
            for line in f:
                key, _, value = line.rstrip("\n").partition("\t")
                if key == "frame":
                    return int(value)
    except (OSError, ValueError):
        return None
    return None


class FrameReader:
    """Reads each new frame of a run's frame file (--every-frame) while the run goes: [second, number, lit, pixels, crc]
    per frame, the picture itself never kept. A frame is taken when its note names a new number and the picture read is
    not newer than that note (port/graphics renames the picture into place before it writes the note)."""

    def __init__(self, frame_file, since):
        self.frame_file = frame_file
        self.note = frame_file + ".txt"
        self.since = since
        self.last_mtime = None
        self.last_number = None
        self.frames = []

    def poll(self, second):
        try:
            note_mtime = os.stat(self.note).st_mtime_ns
        except OSError:
            return
        if note_mtime == self.last_mtime or note_mtime < self.since * 1e9:
            return
        number = note_frame(self.note)
        if number is None or number == self.last_number:
            self.last_mtime = note_mtime
            return
        try:
            with open(self.frame_file, "rb") as f:
                picture_mtime = os.fstat(f.fileno()).st_mtime_ns
                data = f.read()
            again = os.stat(self.note).st_mtime_ns
        except OSError:
            return
        if again != note_mtime or picture_mtime > note_mtime:
            return  # a newer frame came meanwhile: the next poll takes it
        counts = frame_counts(data)
        self.last_mtime = note_mtime
        self.last_number = number
        if counts is not None:
            self.frames.append([second, number, counts["lit"], counts["pixels"], counts["crc"]])


def every_frame_summary(frames, after=BACKDROP_FROM):
    """What the frames read with --every-frame show: frames read, the numbers missed between the first and the last, and
    from AFTER seconds on the frames with and without the 3D backdrop by the number's parity, the near-black ones, and
    each frame without the backdrop."""
    if not frames:
        return None
    numbers = sorted(set(f[1] for f in frames))
    missed = numbers[-1] - numbers[0] + 1 - len(numbers)
    late = [f for f in frames if f[0] >= after]
    parity = {"even": [0, 0, 0], "odd": [0, 0, 0]}
    without = []
    for f in late:
        kind = 0 if f[2] > BACKDROP_LIT else (2 if f[2] < NEAR_BLACK_LIT else 1)
        parity["odd" if f[1] % 2 else "even"][kind] += 1
        if kind:
            without.append(f)
    return {"read": len(frames), "first": numbers[0], "last": numbers[-1], "missed": missed,
            "from": after, "parity": parity, "without": without}


def frames_presented(path):
    """port/play's progress.tsv (link.py reads it every 0.1 s): [(second, frames presented)]."""
    rows = []
    if not path or not os.path.exists(path):
        return rows
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    for line in lines[1:]:
        parts = line.split("\t")
        try:
            rows.append((float(parts[0]), int(parts[1])))
        except (ValueError, IndexError):
            continue
    return rows


def frame_at(rows, second):
    """The frames presented by SECOND (None before the first row)."""
    found = None
    for s, n in rows:
        if s <= second:
            found = n
        else:
            break
    return found


def frame_intervals(rows, after=0.0):
    """The seconds between frames presented, from AFTER on (a frame counts from the 0.1 s row it first shows in)."""
    times, prev = [], None
    for s, n in rows:
        if prev is not None and n > prev and s >= after:
            times += [s] * (n - prev)
        prev = n
    return [b - a for a, b in zip(times, times[1:]) if b > a]


def every_frame_lines(every, most=60):
    """The table's lines for the frames read with --every-frame (none without them)."""
    if not every:
        return []
    p = every["parity"]
    lines = ["every frame (the frame file written on the presenting thread for each frame): %d frames read, "
             "numbers %d to %d, %d numbers between them not read" % (every["read"], every["first"], every["last"],
                                                                    every["missed"]),
             "  from %g s on, with the 3D backdrop (over %d pixels lit) / without / near black (under %d): even "
             "%d / %d / %d, odd %d / %d / %d" % (every["from"], BACKDROP_LIT, NEAR_BLACK_LIT,
                                                 *(p["even"] + p["odd"]))]
    if every["without"]:
        shown = every["without"][:most]
        lines.append("  frames without the backdrop (number at second: pixels lit): %s%s" % (
            ", ".join("%d at %.1f s: %d" % (f[1], f[0], f[2]) for f in shown),
            "" if len(shown) == len(every["without"]) else ", and %d more" % (len(every["without"]) - len(shown))))
    return lines


# a picture with less than one pixel in BLACK_PART lit is a black one: every menu screen draws over the 3D backdrop or a
# full picture of its own
BLACK_PART = 300


def draw_frames_env(what):
    """--draw-frames' setting for the run: WHAT is a whole number N (one frame in N is drawn) or a number with an s
    after it (one every so many seconds), as port/graphics reads it; None for anything else. More than DRAW_FRAMES_MOST
    seconds between two drawn frames would leave a press with no picture of its own screen."""
    m = re.match(r"^(\d+)$|^(\d+(?:\.\d+)?)s$", what or "")
    if not m or (m.group(1) and not 1 <= int(m.group(1)) <= 1000) or \
            (m.group(2) and not 0 < float(m.group(2)) <= DRAW_FRAMES_MOST):
        return None
    return "%s=%s" % (DRAW_FRAMES, what)
