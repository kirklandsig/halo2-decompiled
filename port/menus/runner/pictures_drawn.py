"""The frames a run draws: how many and how fast, and what of each picture is lit."""
import os
import re
import struct

from runner.screens import state_at

# --draw-frames: port/graphics' setting for which frames are drawn (port/graphics/docs/measuring.md),
# and the longest time between two drawn frames the runner takes
DRAW_FRAMES, DRAW_FRAMES_MOST = "HALO2_PORT_DRAW_FRAMES", 5.0
# the screen's number in the name of a kept picture that shows the level itself, with no menu open
NO_SCREEN = 0
# Measure the frame rate from this many seconds into the run. Include the sample at this second.
FRAME_RATE_START = 100.0


def frame_counts(data):
    """[the pixels that are not black, all of them] of a frame file (a 32-bit BMP, as port/graphics writes it), or None
    when DATA is not such a picture."""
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
    return [n - lit.to_bytes(n, "little").count(0), n]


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
    """Reads the newest picture it finds in a run's frame file while the run goes: [second, number, lit, pixels] per
    frame, and the newest picture itself. A frame is taken when its note names a new number and the picture read is not
    newer than that note (port/graphics renames the picture into place before it writes the note)."""

    def __init__(self, frame_file, since):
        self.frame_file = frame_file
        self.note = frame_file + ".txt"
        self.since = since
        self.last_mtime = None
        self.last_number = None
        self.frames, self.newest = [], None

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
            return  # a newer frame came meanwhile: try again at the next poll
        counts = frame_counts(data)
        self.last_mtime = note_mtime
        self.last_number = number
        if counts is not None:
            self.frames.append([second, number] + counts)
            self.newest = data


def frames_presented(path):
    """Reads a run's progress.tsv at PATH: [(second, frames presented)] in the file's order, or [] without a file.
    It is port/play's (link.py reads the counters every 0.1 s) or, for a Windows run, port/winplay's.
    Leaves out a row whose first two fields are not numbers."""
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
    row = state_at(rows, second)
    return row[1] if row is not None else None


def frame_rate(rows, after=0.0):
    """Return the frame count, elapsed seconds and longest gap between observed increases from AFTER onward.
    Include the first and last observations as gap boundaries even if the count never increases.
    Return None for less than ten seconds of observations. Linux checks counters about ten times a second
    and records changes. Windows records new frame numbers from the frame file, which the device updates
    at one-second intervals by default. These samples cannot give the time between individual frames."""
    rows = [row for row in rows if row[0] >= after]
    if not rows or rows[-1][0] - rows[0][0] < 10:
        return None
    news = [rows[0][0]] + [b[0] for a, b in zip(rows, rows[1:]) if b[1] > a[1]] + [rows[-1][0]]
    return {"frames": sum(max(b[1] - a[1], 0) for a, b in zip(rows, rows[1:])), "seconds": round(rows[-1][0] - rows[0][0], 2),
            "longest": round(max(b - a for a, b in zip(news, news[1:])), 2)}


# a picture with less than one pixel in BLACK_PART lit is a black one: every menu screen draws over the 3D backdrop or a
# full picture of its own
BLACK_PART = 300


def draw_frames_env(what):
    """Return the environment assignment for --draw-frames, or None if WHAT is invalid.
    A whole number N from 1 to 1000 requests one frame in N. The graphics code rounds even N up.
    A positive number followed by s requests one frame at that interval in seconds. The limit is
    DRAW_FRAMES_MOST seconds because a longer interval can leave a press without a picture of its screen.
    The assignment keeps WHAT as written."""
    m = re.match(r"^(\d+)$|^(\d+(?:\.\d+)?)s$", what or "")
    if not m or (m.group(1) and not 1 <= int(m.group(1)) <= 1000) or \
            (m.group(2) and not 0 < float(m.group(2)) <= DRAW_FRAMES_MOST):
        return None
    return "%s=%s" % (DRAW_FRAMES, what)
