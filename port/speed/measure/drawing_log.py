"""Read and tabulate the software renderer's checks, queue statistics and drawing costs by shape."""
import os
import re

from measure.folders import write
from measure.run_files import LOG, log_lines
from measure.text_table import share, table

# ---- the checks (settings whose value starts with "check")

# a check's name, then what it counted so far or, where something differs, what
CHECK_LINE = re.compile(r"(?:graphics: )?((?:raster|pixel|triangle|hidden)\b[a-z ]*check): (?:at the end, )?(.*)")


def read_checks(folder):
    """The checks in a run's log: {check: [its last counts, how many differences it described, the first]}."""
    checks = {}
    for line in log_lines(os.path.join(folder, LOG)):
        found = CHECK_LINE.search(line)
        if not found:
            continue
        name, said = found.groups()
        check = checks.setdefault(name, ["none yet", 0, ""])
        if said[:1].isdigit():
            check[0] = said
        else:
            check[1] += 1
            check[2] = check[2] or said
    return checks


def check_lines(checks):
    if not checks:
        return []
    return ["## The drawing's checks", "", "What each check counted last. Nothing may differ.", ""] + table(
        ["Check", "Its last counts", "Differences described"],
        [(name, counts, "%d, the first: %s" % (told, first) if told else "0")
         for name, (counts, told, first) in sorted(checks.items())]) + [""]


# ---- the queue's notes (HALO2_PORT_RASTER_QUEUE=notes or check)

# One line per subject, with each count following its name.
NOTE_LINE = re.compile(r"raster notes, ([^:]+): (.*)")
NOTE_COUNT = re.compile(r"([^,]+?) (\d+)(?:, |$)")
# The queue's elapsed time is one of the counters under WAITS.
WAITS, CLOCK = "waits of the device's thread", "ms since the queue began"
WAITED = "ms waited for "


def read_notes(folder):
    """Return queue snapshots in log order, each mapping subjects to their counters.
    A repeated subject starts a new snapshot."""
    snapshots = []
    for line in log_lines(os.path.join(folder, LOG)):
        found = NOTE_LINE.search(line)
        if found:
            subject, counts = found.groups()
            if not snapshots or subject in snapshots[-1]:
                snapshots.append({})
            snapshots[-1][subject] = {name: int(number) for name, number in NOTE_COUNT.findall(counts)}
    return snapshots


def note_shares(notes):
    """What the notes' times say in shares: how long the device's thread and the drawing threads had to wait."""
    waits, threads, lines = notes.get(WAITS, {}), notes.get("threads", {}), []
    if waits.get(CLOCK):
        lines.append("The device's thread waited, drawing meanwhile, for %s." % ", for ".join(
            "%s %.1f%% of the time" % (name[len(WAITED):], 100.0 * ms / waits[CLOCK])
            for name, ms in waits.items() if name.startswith(WAITED)))
    if threads.get("ms awake"):
        lines.append("The drawing threads had no processor %.1f%% of the time they were awake." % (
            100.0 * threads["ms awake without a processor"] / threads["ms awake"]))
    return lines


def note_lines(snapshots, span=None):
    """Format the last snapshot's counters. With SPAN, subtract the first snapshot in the interval
    from the last and return no lines if fewer than two qualify. Times are seconds since the queue began."""
    if not snapshots:
        return []
    said, notes = "at the run's last notes", snapshots[-1]
    if span:
        def second(snapshot):
            return snapshot.get(WAITS, {}).get(CLOCK, -1) / 1000.0
        inside = [snapshot for snapshot in snapshots if span[0] <= second(snapshot) <= span[1]]
        if len(inside) < 2:
            return []
        first, last = inside[0], inside[-1]
        notes = {subject: {name: number - first.get(subject, {}).get(name, 0) for name, number in counts.items()}
                 for subject, counts in last.items()}
        said = "added between %.1f and %.1f s after the queue began" % (second(first), second(last))
    return ["## The queue's notes", ""] + table(
        ["Subject", "Count", "The number " + said],
        [(subject, name, "%d" % number) for subject, counts in notes.items() for name, number in counts.items()]) + \
        [""] + note_shares(notes) + [""]


def keep_lines(source, folder):
    """Copy only drawing checks and queue notes into the run's log.
    Other lines can contain memory contents from the player's executable after a crash."""
    write(os.path.join(folder, LOG), "".join(
        line for line in log_lines(source) if CHECK_LINE.search(line) or NOTE_LINE.search(line)))


# ---- the census (HALO2_PORT_RASTER_CENSUS; graphics_census.c)

CENSUS_FILE = "census.tsv"
CENSUS_FIELDS = (("processor ms", float), ("share", lambda text: float(text.rstrip("%"))),
                 ("draws", int), ("triangles", int), ("rectangle", int), ("shaded", int), ("written", int),
                 ("depth out", int), ("stencil out", int), ("alpha out", int), ("through 1/w", int),
                 ("level of detail a pixel", int), ("ns a shaded pixel", float), ("shape", str))
CENSUS_SHAPES = 12              # the shapes in the table, the costliest first


def read_census(folder):
    """Read one dictionary per draw shape in the file's order, highest CPU time first.
    Skip rows with the wrong number of fields or invalid numbers. Return None if the file is absent."""
    path = os.path.join(folder, CENSUS_FILE)
    if not os.path.exists(path):
        return None
    rows = []
    with open(path, errors="replace") as f:
        for line in f:
            words = line.rstrip("\n").split("\t")
            if line.startswith("#") or len(words) != len(CENSUS_FIELDS):
                continue
            try:
                rows.append({name: read(word) for (name, read), word in zip(CENSUS_FIELDS, words)})
            except ValueError:
                continue
    return rows


def census_groups(rows):
    """Group shapes by the number of stages in the pixel program and the use of perspective correction.
    A shape goes in the "through 1/w" group if any of its triangles use the reciprocal of w
    to correct for perspective. Return each group key with its summed counters, highest CPU time first."""
    groups = {}
    for r in rows:
        stages = re.search(r"\bstages (\d+)", r["shape"])
        key = "%s stages" % stages.group(1) if stages else "no pixel program", "through 1/w" if r["through 1/w"] else "flat"
        sums = groups.setdefault(key, {"processor ms": 0.0, "draws": 0, "triangles": 0, "shaded": 0})
        for name in sums:
            sums[name] += r[name]
    return sorted(groups.items(), key=lambda item: -item[1]["processor ms"])


def nanoseconds_per_pixel(ms, pixels):
    return "%.0f" % (ms * 1e6 / pixels if pixels else 0.0)


def census_lines(rows):
    if not rows:
        return []
    ms, shaded = sum(r["processor ms"] for r in rows), sum(r["shaded"] for r in rows)
    lines = ["## Draws by shape (--census)", "",
             "Every draw that went through the queue, counted under its shape (the target, the write mask, the "
             "pixel program's stages, each texture stage's mode, texel kind, filters and layout, the blend, the "
             "tests); processor time of all its drawing threads: %d shapes, %.1f processor-seconds, %d draws, "
             "%d pixels shaded (%s ns a shaded pixel)." % (
                 len(rows), ms / 1000.0, sum(r["draws"] for r in rows), shaded, nanoseconds_per_pixel(ms, shaded)), ""]
    lines += table(["Processor-seconds", "Share", "Draws", "Triangles", "Pixels shaded", "Written",
                    "Kept out by depth, stencil, alpha", "ns a shaded pixel", "Shape"],
                   [("%.2f" % (r["processor ms"] / 1000.0), share(r["processor ms"], ms), "%d" % r["draws"],
                     "%d" % r["triangles"], "%d" % r["shaded"], "%d" % r["written"],
                     "%d, %d, %d" % (r["depth out"], r["stencil out"], r["alpha out"]), "%.0f" % r["ns a shaded pixel"],
                     r["shape"]) for r in rows[:CENSUS_SHAPES]])
    lines += ["", "By the pixel program's combiner stages, and whether the triangles were weighed through 1/w:", ""]
    lines += table(["Stages", "Weighed", "Processor-seconds", "Share", "Draws", "Triangles", "Pixels shaded",
                    "ns a shaded pixel"],
                   [(stages, weighed, "%.2f" % (sums["processor ms"] / 1000.0), share(sums["processor ms"], ms),
                     "%d" % sums["draws"], "%d" % sums["triangles"], "%d" % sums["shaded"],
                     nanoseconds_per_pixel(sums["processor ms"], sums["shaded"]))
                    for (stages, weighed), sums in census_groups(rows)])
    return lines + [""]
