"""Measure where the time goes between a button press and its finished screen (run.py --times).
Start with FrameWatcher to see how the runner collects samples. See press_frames for how it
uses them to time one press."""
import bisect
import os
import pathlib
import re
import struct
import threading
import time

from linker import commands, progress, windows_objects, windows_samples
from runner.memory import read_block, read_word, signed
from runner.screens import SCREEN_ID

# the graphics device's count of the frames presented, as port/link.py names it
FRAMES_COUNT_NAME = "frames presented"
# The window manager's channels: each holds the screen in use (+8), the one that takes its place at the next update
# (+0xc) and the one that goes (its c_window_channel::previous); screens.WINDOWS gives the first's place. PREVIOUS is
# the distance from the screen in use to the one that goes.
PREVIOUS = 0x28
# the menus' clock in the manager, in milliseconds (src/window_manager.cpp)
CLOCK = 0x20
# a screen's id, and the record of the animation it plays (s_ui_transition_state at
# c_widget::animation): its kind and its length in milliseconds
ANIMATION, ANIMATION_LENGTH = 0x34, 0x34 + 0x20
SCREEN_BYTES = SCREEN_ID + 4
# the kinds: a screen opens (0 a new one, 1 one gone back to), goes (2 back, 3 for a new one), or plays its idle animation (4)
OPENS, GOES = (0, 1), (2, 3)
# s_async_globals::tasks_added counts new jobs from the last count of pending tasks. Finished jobs stay in it
# until the next count.
JOBS = 0x259c
# how often the program is read, in seconds: a frame of the menus takes 17 ms at the least
SAMPLE_EVERY = 0.004
COLUMNS = ("second", "frame", "clock", "cpu", "run", "queue", "read", "jobs", "top", "moving", "opens", "goes")


def linux_counter(image, folder):
    """(address, struct format) of the frames' count in the Linux IMAGE, or None; FOLDER takes link.py's small program
    that prints the offsets."""
    fields = progress.progress_fields(image, pathlib.Path(folder))[0]
    return next(((at, kind) for name, at, kind in fields if name == FRAMES_COUNT_NAME), None)


def windows_counter(map_file, folder):
    """The same for the Windows program with the map MAP_FILE: the address its link gave it."""
    rows = windows_objects.windows_map(pathlib.Path(map_file))[0]
    fields = windows_samples.windows_progress_fields(commands.load_probe(), pathlib.Path(folder), rows)[0]
    return next(((at, kind) for name, at, kind in fields if name == FRAMES_COUNT_NAME), None)


def process_clock(pid):
    """The kernel's clock of the processor time of all of PID's threads (clock_getcpuclockid's own number for it)."""
    return (~pid << 3) | 2


class FrameWatcher(threading.Thread):
    """Reads the running program PID until stop(). FIND() gives the addresses {"manager", "frames" (address, struct
    format), "jobs"}, asked on this thread because it takes a second; WINDOWS are the channels, the topmost first; T0 is
    the run's start, from which seconds count."""

    def __init__(self, pid, find, windows, t0, every=SAMPLE_EVERY):
        threading.Thread.__init__(self, daemon=True)
        self.pid, self.find, self.windows, self.t0, self.every = pid, find, windows, t0, every
        self.addresses = None
        self.bytes = max(off for _, off in windows) + PREVIOUS + 4      # of the manager, up to its last channel
        self.samples, self.done = [], threading.Event()

    def stop(self):
        self.done.set()
        if self.is_alive():
            self.join(5)

    def screens(self, mem):
        """(the clock, the topmost screen's id, whether any screen moves, the length of the longest opening one, of the
        longest going one), or None."""
        block = read_block(mem, self.addresses["manager"], self.bytes)
        if block is None:
            return None
        top, moving, longest = None, False, {OPENS: 0, GOES: 0}
        for window, off in self.windows:
            for place in (off, off + PREVIOUS):
                screen = read_block(mem, struct.unpack_from("<I", block, place)[0], SCREEN_BYTES)
                if screen is None:
                    continue        # no screen there, or one that went in this moment
                kind, = struct.unpack_from("<i", screen, ANIMATION)
                if place == off and top is None:
                    top = struct.unpack_from("<i", screen, SCREEN_ID)[0]
                if place != off and kind not in GOES:
                    continue
                for kinds in (OPENS, GOES):
                    if kind in kinds:
                        moving = True
                        longest[kinds] = max(longest[kinds], struct.unpack_from("<i", screen, ANIMATION_LENGTH)[0])
        return struct.unpack_from("<I", block, CLOCK)[0], top, moving, longest[OPENS], longest[GOES]

    def look(self, mem, thread, files):
        """One sample (COLUMNS), or None while the program cannot be read."""
        address, kind = self.addresses["frames"]
        count, screens = read_block(mem, address, struct.calcsize(kind)), self.screens(mem)
        if count is None or screens is None:
            return None
        frame, jobs = struct.unpack(kind, count)[0], signed(read_word(mem, self.addresses.get("jobs"))) or 0
        ran, queued = os.pread(thread.fileno(), 80, 0).split()[:2]
        read = re.search(rb"rchar: (\d+)", os.pread(files.fileno(), 200, 0))
        return (round(time.time() - self.t0, 4), frame, screens[0],
                round(time.clock_gettime(process_clock(self.pid)), 6), int(ran) / 1e9, int(queued) / 1e9,
                int(read.group(1)) if read else 0, jobs, screens[1]) + tuple(int(x) for x in screens[2:])

    def run(self):
        self.addresses = self.find()
        if not self.addresses or not self.addresses.get("frames") or not self.addresses.get("manager"):
            return
        folder = "/proc/%d/" % self.pid
        try:
            with open(folder + "mem", "rb", buffering=0) as mem, open(folder + "schedstat", "rb") as thread, \
                    open(folder + "io", "rb") as files:
                while not self.done.wait(self.every):
                    try:
                        got = self.look(mem, thread, files)
                    except (OSError, ValueError):
                        got = None
                    if got is None:
                        if not os.path.exists(folder):
                            break
                    # Keep the first sample of each frame and any change in file jobs or screen state within it.
                    elif not self.samples or got[1] != self.samples[-1][1] or got[7:] != self.samples[-1][7:]:
                        self.samples.append(got)
        except OSError:
            pass


def write_samples(path, samples):
    with open(path, "w") as f:
        f.write("\t".join(COLUMNS) + "\n")
        for s in samples:
            f.write("\t".join("" if x is None else str(x) for x in s) + "\n")


def read_samples(path):
    """The samples write_samples kept, or none."""
    try:
        with open(path) as f:
            rows = [line.rstrip("\n").split("\t") for line in f][1:]
        return [tuple(None if x == "" else float(x) if "." in x else int(x) for x in r) for r in rows]
    except (OSError, ValueError):
        return []


def read_parts(path):
    """Reads the graphics device's timings and counts for each frame from the file at PATH.
    Divides each timing and count by a million to convert timings to seconds. frame_rows skips the scaled counts."""
    got = {}
    try:
        with open(path) as f:
            names = f.readline().split()
            for line in f:
                row = line.split()
                if len(row) == len(names):
                    got[int(row[0])] = dict((n, int(x) / 1e6) for n, x in zip(names[1:], row[1:]))
    except (OSError, ValueError):
        pass
    return got


# the device's parts that are not its own work: the time in the game's code (its waits for a file too), and the wait for
# the console's next picture
GAME, PACE = "game", "pace"
# Exclude the whole frame's duration (us) and the event counts when summing individual parts.
NON_PART_COLUMNS = ("us", "waits", "draws", "triangles", "passes", "switches", "barriers", "copies")


def frame_rows(samples, first, last, parts):
    """Summarise intervals between frame counter changes from sample index FIRST to LAST.
    A row covers several frames if the counter jumps. It gives elapsed and CPU time,
    the game thread's run and queue times, bytes read, screen movement and graphics timings."""
    got = []
    i = first
    while i < last:
        j = i + 1
        while j < last and samples[j][1] == samples[i][1]:
            j += 1
        a, b = samples[i], samples[j]
        frames = max(1, b[1] - a[1])
        row = {"frame": a[1] + 1, "frames": frames, "seconds": b[0] - a[0], "cpu": b[3] - a[3], "run": b[4] - a[4],
               "queue": b[5] - a[5], "read": b[6] - a[6], "moves": any(s[9] for s in samples[i:j]), "parts": {}}
        for n in range(a[1] + 1, a[1] + frames + 1):
            for name, x in (parts.get(n) or {}).items():
                if name not in NON_PART_COLUMNS:
                    row["parts"][name] = row["parts"].get(name, 0.0) + x
        got.append(row)
        i = j
    return got


def press_frames(samples, parts, press, read, turn, target, until):
    """Return frame counts and timings from a press to its finished screen, or None if samples are missing.
    PRESS, READ and TURN are run seconds when the button goes down, the game reads it and the watch sees a change.
    TARGET must be on top with no screen moving before UNTIL. Count through the next frame presentation."""
    seconds = [s[0] for s in samples]
    first = bisect.bisect_right(seconds, press) - 1
    begun = bisect.bisect_right(seconds, read) - 1
    if first < 0 or begun < first:
        return None

    # The frame watcher samples more often. Look for motion or a new top screen near the watch's first change.
    # Fall back to TURN if the frame samples miss it, as when only the focus moves.
    change = next((i for i in range(begun, len(samples)) if samples[i][0] < until and
                   (samples[i][9] or samples[i][8] != samples[begun][8])), None)
    late = bisect.bisect_right(seconds, turn) - 1
    if change is None or change > late + 1:
        change = max(begun, late)
    rest = next((i for i in range(change, len(samples)) if samples[i][0] < until and not samples[i][9] and
                 samples[i][8] == target), None)
    if rest is None:
        return None
    shown = next((i for i in range(rest, len(samples)) if samples[i][1] > samples[rest][1]), None)
    if shown is None:
        return None
    frames = frame_rows(samples, first, shown, parts)
    whole = samples[shown]
    lengths = [s for s in samples[change:rest + 1] if s[9]]
    total = {}
    for f in frames:
        for name, x in f["parts"].items():
            total[name] = total.get(name, 0.0) + x

    elapsed = whole[0] - press
    drawing = dict((n, round(x, 4)) for n, x in total.items() if n not in (GAME, PACE))
    return {"seconds": round(elapsed, 3), "frames": whole[1] - samples[first][1],
            "to read": samples[begun][1] - samples[first][1],
            "moves": sum(f["frames"] for f in frames if f["moves"]),
            "opens": max([s[10] for s in lengths] or [0]), "goes": max([s[11] for s in lengths] or [0]),
            "clock": samples[rest][2] - samples[change][2], "bytes": whole[6] - samples[first][6],
            "cpu": round(sum(f["cpu"] for f in frames), 4), "run": round(sum(f["run"] for f in frames), 4),
            "queue": round(sum(f["queue"] for f in frames), 4),
            "game": round(total.get(GAME, 0.0), 4), "pace": round(total.get(PACE, 0.0), 4), "drawing": drawing,
            # (frames between two looks count with their mean: each one's own time was not seen)
            "slowest": round(max(f["seconds"] / f["frames"] for f in frames), 3)}


def timed_presses(rows, turns, samples, parts):
    """Adds timings through the finished screen to each press's row. TURNS gives the run second of each change
    the runner sees. Look for a change before the next press with a recorded read. Use that press's read time
    if its press time is missing. Leave the timings empty if there is no change in that interval."""
    reads = [r["read"]["second"] if r.get("read") else None for r in rows]
    for i, r in enumerate(rows):
        r["frames"] = None
        if reads[i] is None or r.get("run second") is None:
            continue
        after = next((k for k in range(i + 1, len(rows)) if reads[k] is not None), None)
        until = rows[after].get("run second") or reads[after] if after is not None else float("inf")
        target = rows[after]["read"].get("on") if after is not None else r.get("top after")
        since = r["read"].get("before", reads[i] - 0.015)
        turn = next((t for t in turns if since < t < until), None)
        if turn is not None:
            r["frames"] = press_frames(samples, parts, r["run second"], reads[i], turn, target, until)


def median(values):
    values = sorted(values)
    return values[len(values) // 2] if values else 0.0


def share(part, whole):
    return "%.0f%%" % (100.0 * part / whole if whole else 0.0)


def frame_lines(rows, most=10):
    """Summarise all timed presses, then list up to MOST in descending order of elapsed time."""
    timed = sorted((r for r in rows if r.get("frames")), key=lambda r: -r["frames"]["seconds"])
    if not timed:
        return []
    got = [r["frames"] for r in timed]
    moved = [g for g in got if g["moves"]]
    drawing = {}
    for g in got:
        for name, x in g["drawing"].items():
            drawing[name] = drawing.get(name, 0.0) + x
    whole = sum(drawing.values()) + sum(g["game"] + g["pace"] for g in got)
    out = ["press to finished screen: %d presses, median %d frames and %.2f s, most %d frames and %.2f s; %d of them "
           "changed the screen, with a median of %d frames in which one moves" % (
               len(got), median([g["frames"] for g in got]), median([g["seconds"] for g in got]),
               max(g["frames"] for g in got), got[0]["seconds"], len(moved), median([g["moves"] for g in moved])),
           "  a frame: %.0f ms of the program's processor time at the median, %.0f ms of it on the game's thread" % (
               1000 * median([g["cpu"] / max(1, g["frames"]) for g in got]),
               1000 * median([g["run"] / max(1, g["frames"]) for g in got])),
           "  the frames' time: %s in the game's code (its waits for files too), %s waiting for the next picture, "
           "the drawing's parts: %s" % (
               share(sum(g["game"] for g in got), whole), share(sum(g["pace"] for g in got), whole),
               ", ".join("%s %s" % (n, share(x, whole)) for n, x in sorted(drawing.items(), key=lambda x: -x[1])[:5]))]
    for r in timed[:most]:
        g = r["frames"]
        parts = sorted(g["drawing"].items(), key=lambda x: -x[1])[:2]
        out.append("  %.2f s, %d frames: %d to the game's read, %d with a screen that moves (%d ms going, %d ms "
                   "opening), %d others; %.2f s in the game's code, %s; the game's thread waited %.2f s for a "
                   "processor; slowest frame %.2f s; line %s, %s" % (
                       g["seconds"], g["frames"], g["to read"], g["moves"], g["goes"], g["opens"],
                       g["frames"] - g["to read"] - g["moves"], g["game"],
                       ", ".join("%.2f s in the drawing's part '%s'" % (x, n) for n, x in parts), g["queue"],
                       g["slowest"], r["line"], r["note"]))
    return out
