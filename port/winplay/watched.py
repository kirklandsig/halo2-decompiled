"""port/winplay/watched.py: save --watch samples and summarize them for the run report.

Treat triples as directions if their lengths stay close to one, otherwise as points.
Report angles for directions and paths and jumps for points. With --then, also summarize movement
for steps of the second script with completed spans of at least one second across rounds.
"""

import json
import re

from winplay.geometry import angles, distance, is_direction, turn
from winplay.pad_scripts import joined, line_words
from winplay.report_words import shown

WATCH_MOVED = 0.05              # minimum non-jump step or span path (span paths are rounded to four decimals)
WATCH_TURNED = 2.0              # minimum change in either angle, in degrees rounded to two decimals
WATCH_JUMP = 10.0               # distances this large or larger between reads count as jumps and add nothing to the path
# The camera's (position, direction) while no player's view is drawn. The player's modules compare the pair
# as it stands. watch_summary calls a sample idle when each of its vectors is one of the two.
WATCH_IDLE = ([0.0, 0.0, 0.0], [1.0, 0.0, 0.0])
THEN_HEAD_RE = re.compile(r"^# the second script(?:, round (\d+))?, from script second ")


# ---- the table

# A float can contain a decimal point or an exponent. The n also catches nan and inf.
FLOAT_MARKERS = ".en"


def watch_cell(value):
    if value is None:
        return "-"
    if isinstance(value, list):
        return ",".join("%.4f" % v for v in value)
    return "%.6g" % value if isinstance(value, float) else "%d" % value


def write_watch_table(path, specs, samples):
    """Write each sample's run time and values to the table.
    specs holds the Watcher's parsed specs, each a tuple that begins with the spec's text.
    Keep millisecond precision so --report-only assigns samples to the same steps as the original report."""
    with open(path, "w") as f:
        f.write("seconds\t" + "\t".join(s[0] for s in specs) + "\n")
        for second, values in samples:
            f.write("%.3f\t%s\n" % (second, "\t".join(watch_cell(v) for v in values)))


def read_watch_table(path):
    """Return ([spec text], [(second, [value or None])]) from a finished run's table."""
    def value(cell):
        if cell == "-":
            return None
        if "," in cell:
            return [float(x) for x in cell.split(",")]
        return float(cell) if any(c in cell for c in FLOAT_MARKERS) else int(cell)
    try:
        with open(path) as f:
            lines = [line.split("\t") for line in f.read().splitlines()]
    except OSError:
        lines = []
    return lines[0][1:] if lines else [], [(float(cells[0]), [value(c) for c in cells[1:]]) for cells in lines[1:]]


# ---- the gamepad's steps as spans of the run

def pad_spans(pad, copy=None):
    """Return (start, end, line number, action, second-script step) for each timed gamepad step.
    Times are run seconds. Each span ends when the next step starts. The last has no end.
    If copy names the script file the run read, look up its second-script steps with then_steps()."""
    steps = [(p["run second"], p["line"], p["what"]) for p in pad if "line" in p and "run second" in p]
    own, ends = then_steps(copy) if copy else {}, [s[0] for s in steps[1:]] + [None]
    return [(second, end, line, what, own.get(line)) for (second, line, what), end in zip(steps, ends)]


def then_steps(copy):
    """Map each second-script step's line number in the copy to (round, step, text without the time).
    Each round heading restarts the step count at 1."""
    got, rnd, step = {}, None, 0
    try:
        with open(copy) as f:
            for n, raw in enumerate(f, 1):
                head = THEN_HEAD_RE.match(raw)
                if head:
                    rnd, step = int(head.group(1) or 1), 0
                    continue
                words, note = line_words(raw.rstrip("\n"))
                if rnd is not None and words:
                    step += 1
                    got[n] = (rnd, step, joined(words[1:], note))
    except OSError:
        pass
    return got


# ---- the summary

def watch_summary(specs, samples, spans, unread=0, where=None):
    """Summarize the samples by watch spec and by step of the second script.
    specs holds the texts of the specs. unread counts the reads made before the image's process was found,
    and where is the result of Watcher.where()."""
    def is_vector(v):
        return isinstance(v, list)

    # A sample is idle if it has at least one vector and all its vectors are camera defaults.
    # Omit those vectors from the summary but keep the scalar readings. omitted has their number for each spec.
    idle = [any(map(is_vector, vals)) and all(v in WATCH_IDLE for v in vals if is_vector(v)) for _, vals in samples]
    omitted = [sum(off and is_vector(vals[i]) for (_, vals), off in zip(samples, idle)) for i in range(len(specs))]
    samples = [(s, [None if off and is_vector(v) else v for v in vals]) for (s, vals), off in zip(samples, idle)]

    rows = [spec_row(spec, [(s, v[i]) for s, v in samples if v[i] is not None], len(samples))
            for i, spec in enumerate(specs)]
    for row, count in zip(rows, omitted):
        if count:
            row["idle"] = count
    return {"specs": rows, "where": where or {}, "reads": len(samples), "reads before the process was found": unread,
            "second script steps": step_rows(rows, samples, spans)}


def measure_movement(points):
    """Return path length, jump count and moving reads, excluding jumps from both movement measures."""
    steps = [distance(a, b) for a, b in zip(points, points[1:])]
    path = sum(d for d in steps if d < WATCH_JUMP)
    jumps = sum(1 for d in steps if d >= WATCH_JUMP)
    moving = sum(1 for d in steps if WATCH_MOVED <= d < WATCH_JUMP)
    return path, jumps, moving


def spec_row(spec, values, reads):
    """Summarize one spec's (second, value) pairs. Its unread count includes omitted idle vectors."""
    row = {"spec": spec, "read": len(values), "unread": reads - len(values)}
    if not values:
        return row
    changes = [s for (s, v), (_, before) in zip(values[1:], values) if v != before]
    row.update({"first": dict(zip(("second", "value"), values[0])), "last": dict(zip(("second", "value"), values[-1])), "changes": len(changes),
                "first change": changes[0] if changes else None,
                "distinct": len(set(json.dumps(v) for _, v in values))})

    points = [v for _, v in values]
    if not all(isinstance(v, list) and len(v) == 3 for v in points):
        return row
    if is_direction(points):
        ups = [angles(v)[0] for v in points]
        row.update({"kind": "direction", "up-down angle range": [min(ups), max(ups)]})
    else:
        path, jumps, moving = measure_movement(points)
        row.update({"kind": "point", "path": path, "jumps": jumps, "moving reads": moving,
                    "farthest from the first": max(distance(v, points[0]) for v in points)})
    return row


def step_rows(rows, samples, spans):
    """Summarizes the movement of watched points and directions for each step of the second script across rounds.
    Uses completed spans of at least one second. With at least two readings of a watched value, a span gives
    a point's path excluding jumps or a direction's change from first read to last."""
    got = {}
    for start, end, _, what, script_step in spans:
        if script_step is None or end is None or end - start < 1.0:
            continue
        _, step, line = script_step
        entry = got.setdefault(step, {"step": step, "line": line, "what": what, "spans": 0, "per spec": {}})
        entry["spans"] += 1
        for i, row in enumerate(rows):
            values = [v[i] for s, v in samples if start <= s <= end and v[i] is not None]
            if row.get("kind") is None or len(values) < 2:
                continue
            cell = entry["per spec"].setdefault(row["spec"], {"spans read": 0, "values": [], "jumps": 0})
            cell["spans read"] += 1
            if row["kind"] == "point":
                path, jumps, _ = measure_movement(values)
                cell["jumps"] += jumps
                cell["values"].append(round(path, 4))
            else:
                cell["values"].append([round(x, 2) for x in turn(values[0], values[-1])])

    # Combine each watch's measurements across the spans of the same step.
    kinds = dict((row["spec"], row.get("kind")) for row in rows)
    for entry in got.values():
        for spec, cell in entry["per spec"].items():
            cell.update(point_cell(cell["values"]) if kinds[spec] == "point" else direction_cell(cell["values"]))
    return [got[k] for k in sorted(got)]


def middle(values):
    """Return the middle value in sorted order, choosing the higher of the two for an even count."""
    return sorted(values)[len(values) // 2]


def point_cell(paths):
    return {"moved": sum(1 for v in paths if v >= WATCH_MOVED), "median": middle(paths), "most": max(paths)}


def direction_cell(changes):
    ups, turns = zip(*changes)
    return {"up-down change, median": middle(ups), "turn change, median": middle(turns),
            "turned": sum(1 for u, t in changes if max(abs(u), abs(t)) >= WATCH_TURNED),
            "up": sum(1 for u in ups if u >= WATCH_TURNED), "down": sum(1 for u in ups if u <= -WATCH_TURNED)}


# ---- the report's lines

def watch_text(summary):
    """Return the report lines for a watch summary."""
    base = summary["where"].get("image base")
    lines = ["", "Watched values (%d reads; %s):" % (
        summary["reads"], shown(base, "the image's process found at base %s", "the image's process not found"))]
    if summary.get("problem"):
        lines.append("- %s" % summary["problem"])
    if summary.get("missing"):
        lines.append("- not in the image's map: %s" % ", ".join(summary["missing"]))
    lines += [spec_line(row) for row in summary["specs"]]

    steps, seen = summary["second script steps"], [r for r in summary["specs"] if r.get("kind")]
    if steps:
        lines += ["", "The second script's steps (each span from the step to the next; a point's path inside it, "
                  "a direction's change in degrees from its first read to its last):", "",
                  "| Step | Its line | Spans | %s |" % " | ".join("%s (%s)" % (r["spec"], r["kind"]) for r in seen),
                  "| --- | --- | --- | %s |" % " | ".join("---" for _ in seen)]
        lines += ["| %d | `%s` | %d | %s |" % (
            entry["step"], entry["line"].replace("|", "/"), entry["spans"],
            " | ".join(step_words(r["kind"], entry["per spec"].get(r["spec"])) for r in seen))
            for entry in steps]
    return lines


def spec_line(row):
    """What one watched value did."""
    text = "- %s: %d read, %d unread%s" % (
        row["spec"], row["read"], row["unread"],
        " (%d of them idle: a point of zeros or the first axis, held between two views)" % row["idle"]
        if row.get("idle") else "")
    if row["read"]:
        text += ", %d distinct values, %d changes%s" % (
            row["distinct"], row["changes"], shown(row["first change"], " (the first at %.0f s)", ""))
    if row.get("kind") == "point":
        text += "; a point: %.2f along its path (%d reads moving), %d jumps of %g or more, " \
                "at most %.2f from its first value" % (
            row["path"], row["moving reads"], row["jumps"], WATCH_JUMP, row["farthest from the first"])
    elif row.get("kind") == "direction":
        text += "; a direction: up-down angle from %.1f to %.1f degrees" % tuple(row["up-down angle range"])
    return text


def step_words(kind, cell):
    """What one watched value did in the spans of one step."""
    if not cell:
        return "not read"
    if kind == "point":
        return "moved in %d of %d, median %.2f, most %.2f%s" % (
            cell["moved"], cell["spans read"], cell["median"], cell["most"],
            ", %d jumps left out" % cell["jumps"] if cell["jumps"] else "")
    return "turned in %d of %d (up %d, down %d), median up-down %+.1f, turn %+.1f" % (
        cell["turned"], cell["spans read"], cell["up"], cell["down"],
        cell["up-down change, median"], cell["turn change, median"])
