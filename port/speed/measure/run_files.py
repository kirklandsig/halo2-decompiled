"""What a kept run's folder holds: the sampler's files (host/sampler.c), the frames counted, and the log."""
import bisect
import collections
import json
import os
import struct

from measure import folders, symbols

MAGIC = 0x31505053
HEADER_WORDS = 16
HEADER = struct.Struct("<%dI" % HEADER_WORDS)
SAMPLE = struct.Struct("<4I")           # milliseconds, thread id, address, sequence (zero on disk)
SAMPLES, LOG = "samples.bin", "run.out"


# ---- the sampler's files

def read_samples(path):
    """Return the sampler header and a list of (milliseconds, thread, address) records in file order.
    The header's "taken" counts all ticks, including the "dropped" ticks that found the ring full.
    Ignore an incomplete final record and records with both thread and address zero."""
    with open(path, "rb") as f:
        head = f.read(HEADER.size)
        if len(head) < HEADER.size:
            raise ValueError("short header")
        words = HEADER.unpack(head)
        if words[0] != MAGIC:
            raise ValueError("not a sampler file")
        body = f.read()
    body = body[:len(body) - len(body) % SAMPLE.size]
    header = {"interval_us": words[1], "taken": words[2], "dropped": words[3], "ring": words[4],
              "pid": words[5], "start": words[6] + words[7] / 1000.0}
    return header, [(ms, thread, address) for ms, thread, address, _ in SAMPLE.iter_unpack(body) if thread or address]


def read_maps(path):
    """The executable lines of the run's /proc map: [(start, end, offset, path)]."""
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path, errors="replace") as f:
        for line in f:
            words = line.split(None, 5)
            if len(words) < 5 or "x" not in words[1]:
                continue
            start, end = (int(x, 16) for x in words[0].split("-"))
            rows.append((start, end, int(words[2], 16), words[5].strip() if len(words) > 5 else ""))
    return sorted(rows)


def read_threads(path):
    """Return each thread's name and rows in a dictionary keyed by thread ID.
    Each row gives milliseconds since sampling began, total processor ticks so far
    and total milliseconds spent waiting for a processor so far.
    The wait is None if the host keeps no count of it or the sampler writes none."""
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, errors="replace") as f:
        next(f, None)
        for line in f:
            words = line.rstrip("\n").split("\t")
            try:
                ms, thread, user, system = (int(x) for x in words[:4])
                name = words[4]
            except (ValueError, IndexError):
                continue
            waited = int(words[5]) if len(words) > 5 and words[5].isdigit() else None
            entry = out.setdefault(thread, {"name": name, "rows": []})
            entry["name"] = name
            entry["rows"].append((ms, user + system, waited))
    return out


# ---- the frames by time

Counts = collections.namedtuple("Counts", "seconds frames draws triangles")


def read_progress(path):
    """Read progress.tsv into Counts rows sorted by time. Find each column by how its name begins, because
    port/link.py's file has other columns than write_progress's.
    Missing counts default to zero. Skip rows without a valid time."""
    if not os.path.exists(path):
        return []
    with open(path, errors="replace") as f:
        head, *lines = f.read().splitlines() or [""]
    names = head.split("\t")
    columns = [next((i for i, name in enumerate(names) if name.startswith(begins)), None)
               for begins in ("seconds", "frames", "draw", "triangles")]
    out = []
    for line in lines:
        words = line.split("\t")
        try:
            seconds, *counts = (words[i] if i is not None and i < len(words) else "" for i in columns)
            out.append(Counts(float(seconds), *(int(x or 0) for x in counts)))
        except ValueError:
            continue
    return sorted(out)


def write_progress(path, rows):
    """progress.tsv from ROWS of (seconds, frames, draws, triangles)."""
    folders.write(path, "seconds\tframes presented\tdraw calls\ttriangles\n" +
                  "".join("%.2f\t%d\t%d\t%d\n" % row for row in rows))


def log_lines(path):
    """The lines a program printed; none without the file."""
    if os.path.exists(path):
        with open(path, errors="replace") as f:
            yield from f


def slices(end, every):
    """Return (label, start, end) windows of EVERY seconds from zero to END.
    The last window can be shorter. Return an empty list if EVERY is zero or negative."""
    out, a = [], 0.0
    while every > 0 and a < end:
        b = min(a + every, end)
        out.append(("%.0f-%.0f s" % (a, b), a, b))
        a = b
    return out


class KeptRun:
    """A run read from its folder. PROGRAM: the copy of its program beside its samples, whose names the tables give."""

    def __init__(self, folder, program=None):
        def path(ending):
            return os.path.join(folder, SAMPLES + ending)
        self.folder, self.program = folder, program
        self.name = os.path.basename(os.path.abspath(folder))
        self.header, self.samples = read_samples(path(""))
        self.maps = read_maps(path(".maps"))
        self.threads = read_threads(path(".threads"))
        self.progress = read_progress(os.path.join(folder, "progress.tsv"))
        self.main_thread = self.header["pid"]
        self.sample_ms = self.header["interval_us"] / 1000.0        # the processor time a sample stands for
        # The last progress reading can come after the frame count stops changing.
        self.last_progress_second = max([row.seconds for row in self.progress] + [0.0])
        self.by_time = sorted(self.samples)
        self.times = [sample[0] for sample in self.by_time]

    def report(self):
        """What the play harness wrote of the run: its settings, and its gamepad's presses."""
        path = os.path.join(self.folder, "report.json")
        if not os.path.exists(path):
            return {}
        with open(path) as f:
            return json.load(f)

    def counts_at(self, second):
        """The run's counts at SECOND: those of the last row at or before it."""
        i = bisect.bisect_right(self.progress, (second, float("inf"))) - 1
        return self.progress[i] if i >= 0 else Counts(0.0, 0, 0, 0)

    def added(self, a, b):
        """(frames, draws, triangles) between two seconds."""
        return tuple(y - x for x, y in zip(self.counts_at(a)[1:], self.counts_at(b)[1:]))

    def between(self, a, b):
        """Return samples in time order from A seconds up to but excluding B seconds."""
        return self.by_time[bisect.bisect_left(self.times, a * 1000):bisect.bisect_left(self.times, b * 1000)]

    def names(self, samples):
        """({address: (stage, function, file)} of SAMPLES, {function: its readable name})."""
        named = symbols.Namer(self.maps, self.program).name_all(address for _, _, address in samples)
        return named, symbols.readable(set(function for _, function, _ in named.values()))
