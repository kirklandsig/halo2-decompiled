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
from collections import namedtuple

from linker import commands, progress, windows_objects, windows_samples
from runner.memory import read_block, read_word, signed
from runner.presses import READ_LOOKBACK_SECONDS, press_read_times
from runner.screens import SCREEN_ID

# the graphics device's count of the frames presented, as port/link.py names it
FRAMES_COUNT_NAME = "frames presented"
# The window manager's channels: each holds the screen in use (+8), the one that takes its place at the next update
# (+0xc) and the one that goes (its c_channel_window::previous); screens.WINDOWS gives the first's place. PREVIOUS is
# the distance from the screen in use to the one that goes.
PREVIOUS = 0x28
# the menus' clock in the manager, in milliseconds (src/menus_and_screens/window_manager.cpp)
CLOCK = 0x20
# a screen's id, and the record of the animation it plays (s_ui_transition_state at
# c_ui_widget::animation): its kind and its length in milliseconds
ANIMATION, ANIMATION_LENGTH = 0x34, 0x34 + 0x20
SCREEN_BYTES = SCREEN_ID + 4
# the kinds: a screen opens (0 a new one, 1 one gone back to), goes (2 back, 3 for a new one), or plays its idle animation (4)
OPENS, GOES = (0, 1), (2, 3)
# s_async_globals::tasks_added counts the tasks pending at the last count plus new jobs since then.
# A finished job stays in the count until a recount after the worker unlinks it.
JOBS = 0x259c
# how often the program is read, in seconds. At 60 Hz a frame normally takes about 17 ms.
SAMPLE_EVERY = 0.004
# A sample's fields: the run second, the frames presented, the menus' clock in ms, the processor seconds of all threads
# (cpu), the game thread's processor seconds (run) and its seconds waiting for a processor (queue), the bytes read so
# far, the count of jobs (JOBS), the topmost screen's id, 1 while a screen moves, and the lengths in ms of the longest
# opening and the longest going animation.
COLUMNS = ("second", "frame", "clock", "cpu", "run", "queue", "read", "jobs", "top", "moving", "opens", "goes")
FrameSample = namedtuple("FrameSample", COLUMNS)


def frame_counter(fields):
    """Return the address and struct format of the first frame counter, or None if the program has none."""
    return next(((at, kind) for name, at, kind in fields if name == FRAMES_COUNT_NAME), None)


def linux_counter(image, folder):
    """(address, struct format) of the frames' count in the Linux IMAGE, or None; FOLDER takes link.py's small program
    that prints the offsets."""
    fields = progress.progress_fields(image, pathlib.Path(folder))[0]
    return frame_counter(fields)


def windows_counter(map_file, folder):
    """The same for the Windows program with the map MAP_FILE: the address its link gave it."""
    rows = windows_objects.windows_map(pathlib.Path(map_file))[0]
    fields = windows_samples.windows_progress_fields(commands.load_probe(), pathlib.Path(folder), rows)[0]
    return frame_counter(fields)


# Linux reserves the low bits of a PID clock ID for the clock type and the per-thread flag.
CLOCK_TYPE_BITS = 3
PROCESS_CPU_CLOCK = 2  # scheduled CPU time across all threads


def process_clock(pid):
    """The kernel's clock of the processor time of all of PID's threads (clock_getcpuclockid's own number for it)."""
    return (~pid << CLOCK_TYPE_BITS) | PROCESS_CPU_CLOCK


def sample_key(sample):
    """Return the fields whose changes warrant a new sample, even within one frame."""
    return sample.frame, sample.jobs, sample.top, sample.moving, sample.opens, sample.goes


class FrameWatcher(threading.Thread):
    """FIND() gives the addresses {"manager", "frames" (address, struct format), "jobs"} on this thread.
    With the first two addresses and access to /proc, sample PID until stop() or the process disappears.
    WINDOWS are the channels, the topmost first. T0 is the run's start, from which seconds count."""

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
                    continue        # no screen there, or one the runner could not read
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
        """One sample (COLUMNS), or None if the manager or frame count cannot be read or the count changes
        during the screen reads. The screens could then belong to another frame or be half changed."""
        address, kind = self.addresses["frames"]
        size = struct.calcsize(kind)
        count, screens = read_block(mem, address, size), self.screens(mem)
        if count is None or screens is None or read_block(mem, address, size) != count:
            return None
        frame, jobs = struct.unpack(kind, count)[0], signed(read_word(mem, self.addresses.get("jobs"))) or 0
        ran, queued = os.pread(thread.fileno(), 80, 0).split()[:2]
        read = re.search(rb"rchar: (\d+)", os.pread(files.fileno(), 200, 0))
        clock, top, moving, opens, goes = screens
        return FrameSample(round(time.time() - self.t0, 4), frame, clock,
                           round(time.clock_gettime(process_clock(self.pid)), 6), int(ran) / 1e9, int(queued) / 1e9,
                           int(read.group(1)) if read else 0, jobs, top, int(moving), opens, goes)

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
                    elif not self.samples or sample_key(got) != sample_key(self.samples[-1]):
                        self.samples.append(got)
        except OSError:
            pass


def write_samples(path, samples):
    with open(path, "w") as f:
        f.write("\t".join(COLUMNS) + "\n")
        for s in samples:
            f.write("\t".join("" if x is None else str(x) for x in s) + "\n")


def parse_sample(row):
    """Read a row in file order, retaining the available fields even if the last line was cut short."""
    values = [None if x == "" else float(x) if "." in x else int(x) for x in row]
    if len(values) == len(COLUMNS):
        return FrameSample(*values)
    # A different row length must not discard the other samples or shift the columns we know.
    fields = COLUMNS[:len(values)] + tuple("extra%d" % i for i in range(len(COLUMNS), len(values)))
    return namedtuple("FrameSample", fields)(*values)


def read_samples(path):
    """Return the samples saved by write_samples in file order.
    Keep the available fields of a short row. Name each extra field "extra" followed by
    its column number, counting from zero across the whole row.
    Return an empty list if the file cannot be read or any number cannot be parsed."""
    try:
        with open(path) as f:
            rows = [line.rstrip("\n").split("\t") for line in f][1:]
        return [parse_sample(row) for row in rows]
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
# The frame duration and the game thread's CPU time overlap the parts. The other columns count events.
NON_PART_COLUMNS = ("us", "cpu", "waits", "draws", "triangles", "passes", "switches", "barriers", "copies")


def frame_rows(samples, first, last, parts):
    """Summarize the samples from index FIRST through LAST in rows of one or more frames.
    Each interval ends at the next change in the frame counter or at LAST, whichever comes first.
    Count at least one frame even if the counter stays the same. A jump can put several frames in one row.
    Each row gives elapsed and CPU time, the game thread's run and queue times, bytes read,
    screen movement and graphics timings."""
    got = []
    i = first
    while i < last:
        j = i + 1
        while j < last and samples[j].frame == samples[i].frame:
            j += 1
        a, b = samples[i], samples[j]
        frames = max(1, b.frame - a.frame)
        row = {"frame": a.frame + 1, "frames": frames, "seconds": b.second - a.second, "cpu": b.cpu - a.cpu,
               "run": b.run - a.run, "queue": b.queue - a.queue, "read": b.read - a.read,
               "moves": any(s.moving for s in samples[i:j])}
        totals = sum_timings(parts.get(n) or {} for n in range(a.frame + 1, a.frame + frames + 1))
        row["parts"] = {name: total for name, total in totals.items() if name not in NON_PART_COLUMNS}
        got.append(row)
        i = j
    return got


def sum_timings(timings):
    """Add up dictionaries of numbers by name, such as the seconds of each part of several frames."""
    totals = {}
    for parts in timings:
        for name, seconds in parts.items():
            totals[name] = totals.get(name, 0.0) + seconds
    return totals


def press_frames(samples, parts, press, read, turn, target, until):
    """Return frame counts and timings from a press to its finished screen, or None if samples are missing.
    PRESS, READ and TURN are run seconds for the press, the observed read or release and the change seen.
    TARGET must be on top with no screen moving before UNTIL. Count through the next observed frame increase."""
    seconds = [s.second for s in samples]
    first = bisect.bisect_right(seconds, press) - 1
    begun = bisect.bisect_right(seconds, read) - 1
    if first < 0 or begun < first:
        return None

    # Look for motion or a new top screen from the sample at or just before READ.
    # If missing or too late, use the sample at or just before TURN, no earlier than the first one searched.
    change = next((i for i in range(begun, len(samples)) if samples[i].second < until and
                   (samples[i].moving or samples[i].top != samples[begun].top)), None)
    late = bisect.bisect_right(seconds, turn) - 1
    if change is None or change > late + 1:
        change = max(begun, late)
    rest = next((i for i in range(change, len(samples)) if samples[i].second < until and not samples[i].moving and
                 samples[i].top == target), None)
    if rest is None:
        return None
    shown = next((i for i in range(rest, len(samples)) if samples[i].frame > samples[rest].frame), None)
    if shown is None:
        return None
    frames = frame_rows(samples, first, shown, parts)
    whole = samples[shown]
    moving = [s for s in samples[change:rest + 1] if s.moving]
    total = sum_timings(f["parts"] for f in frames)

    elapsed = whole.second - press
    drawing = dict((n, round(x, 4)) for n, x in total.items() if n not in (GAME, PACE))
    return {"seconds": round(elapsed, 3), "frames": whole.frame - samples[first].frame,
            "to read": samples[begun].frame - samples[first].frame,
            "moves": sum(f["frames"] for f in frames if f["moves"]),
            "opens": max((s.opens for s in moving), default=0), "goes": max((s.goes for s in moving), default=0),
            "clock": samples[rest].clock - samples[change].clock, "bytes": whole.read - samples[first].read,
            "cpu": round(sum(f["cpu"] for f in frames), 4), "run": round(sum(f["run"] for f in frames), 4),
            "queue": round(sum(f["queue"] for f in frames), 4),
            "game": round(total.get(GAME, 0.0), 4), "pace": round(total.get(PACE, 0.0), 4), "drawing": drawing,
            # (frames between two looks count with their mean: each one's own time was not seen)
            "slowest": round(max(f["seconds"] / f["frames"] for f in frames), 3)}


def timed_presses(rows, turns, samples, parts):
    """Adds timings through the finished screen to each press's row. TURNS gives the run second of each change
    the runner sees. Look for a change before the next press with a recorded read. Use that press's read time
    if its press time is missing or zero. Leave the timings empty if there is no change in that interval."""
    reads = press_read_times(rows)
    for i, r in enumerate(rows):
        r["frames"] = None
        if reads[i] is None or r.get("run second") is None:
            continue
        after = next((k for k in range(i + 1, len(rows)) if reads[k] is not None), None)
        if after is None:
            until = float("inf")
            target = r.get("top after")
        else:
            until = rows[after].get("run second") or reads[after]
            target = rows[after]["read"].get("on")
        since = r["read"].get("before", reads[i] - READ_LOOKBACK_SECONDS)
        turn = next((t for t in turns if since < t < until), None)
        if turn is not None:
            r["frames"] = press_frames(samples, parts, r["run second"], reads[i], turn, target, until)


def upper_median_or_zero(values):
    values = sorted(values)
    return values[len(values) // 2] if values else 0.0


def share(part, whole):
    return "%.0f%%" % (100.0 * part / whole if whole else 0.0)


def frame_lines(rows, most=10):
    """Summarize all timed presses, then list up to MOST in descending order of elapsed time."""
    timed = sorted((r for r in rows if r.get("frames")), key=lambda r: -r["frames"]["seconds"])
    if not timed:
        return []
    got = [r["frames"] for r in timed]
    moved = [g for g in got if g["moves"]]
    drawing = sum_timings(g["drawing"] for g in got)
    whole = sum(drawing.values()) + sum(g["game"] + g["pace"] for g in got)
    out = ["press to finished screen: %d presses, median %d frames and %.2f s, most %d frames and %.2f s; %d of them "
           "changed the screen, with a median of %d frames in which one moves" % (
               len(got), upper_median_or_zero(g["frames"] for g in got),
               upper_median_or_zero(g["seconds"] for g in got), max(g["frames"] for g in got), got[0]["seconds"],
               len(moved), upper_median_or_zero(g["moves"] for g in moved)),
           "  a frame: %.0f ms of the program's processor time at the median, %.0f ms of it on the game's thread" % (
               1000 * upper_median_or_zero(g["cpu"] / max(1, g["frames"]) for g in got),
               1000 * upper_median_or_zero(g["run"] / max(1, g["frames"]) for g in got)),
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
