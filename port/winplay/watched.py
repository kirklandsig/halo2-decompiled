"""port/winplay/watched.py: what the watched values (--watch) did in a run: their table, their summary and the report's lines.

Three floats are taken for a point, whose path and jumps are told, or for a direction, whose angles are. For a second script
the summary also says what each point and direction did in the span of each step, so that a step can be seen to have worked.
"""

import json
import re

from winplay.geometry import angles, distance, is_direction, turn
from winplay.report_words import shown

WATCH_MOVED = 0.05              # a point that went this far or more in a span moved in it
WATCH_TURNED = 2.0              # a direction that turned this many degrees or more in a span turned in it
WATCH_JUMP = 10.0               # a point that went this far between two reads jumped: a cut, a new view
# the render camera holds these between two views: such a read is idle, counted apart and left out of the movement
WATCH_IDLE = ([0.0, 0.0, 0.0], [1.0, 0.0, 0.0])
THEN_HEAD_RE = re.compile(r"^# the second script(?:, round (\d+))?, from script second ")


# ---- the table

def watch_cell(value):
    if value is None:
        return "-"
    if isinstance(value, list):
        return ",".join("%.4f" % v for v in value)
    return "%.6g" % value if isinstance(value, float) else "%d" % value


def write_watch_table(path, specs, samples):
    """Each read's run second and its values. The second is kept to the millisecond: a read just after a step must stay in
    that step's span when --report-only sums the table up again."""
    with open(path, "w") as f:
        f.write("seconds\t" + "\t".join(s[0] for s in specs) + "\n")
        for second, values in samples:
            f.write("%.3f\t%s\n" % (second, "\t".join(watch_cell(v) for v in values)))


def read_watch_table(path):
    """A finished run's table: ([spec], [(second, [value or None])])."""
    def value(cell):
        if cell == "-":
            return None
        if "," in cell:
            return [float(x) for x in cell.split(",")]
        return float(cell) if any(c in cell for c in ".en") else int(cell)
    try:
        with open(path) as f:
            lines = [line.split("\t") for line in f.read().splitlines()]
    except OSError:
        lines = []
    return lines[0][1:] if lines else [], [(float(cells[0]), [value(c) for c in cells[1:]]) for cells in lines[1:]]


# ---- the gamepad's steps as spans of the run

def pad_spans(pad, copy=None):
    """The gamepad's steps as spans: [(run second from, until the next step or None, the script copy's line, what it did, the
    step of the second script or None)]. COPY: the script copy the run read."""
    steps = [(p["run second"], p["line"], p["what"]) for p in pad if "line" in p and "run second" in p]
    own, ends = then_steps(copy) if copy else {}, [s[0] for s in steps[1:]] + [None]
    return [(second, end, line, what, own.get(line)) for (second, line, what), end in zip(steps, ends)]


def then_steps(copy):
    """The second script's steps in a script copy, by its round headings: {line: (round, step, the step without its time)},
    numbered from 1 in each round."""
    got, rnd, step = {}, None, 0
    try:
        with open(copy) as f:
            for n, raw in enumerate(f, 1):
                head = THEN_HEAD_RE.match(raw)
                if head:
                    rnd, step = int(head.group(1) or 1), 0
                    continue
                text, mark, note = raw.rstrip("\n").partition("#")
                if rnd is not None and text.split():
                    step += 1
                    got[n] = (rnd, step, " ".join(text.split()[1:]) + (" #" + note if mark else ""))
    except OSError:
        pass
    return got


# ---- the summary

def watch_summary(specs, samples, spans, unread=0, where=None):
    """What a run's watched values did: a row for each spec, and one for each step of the second script."""
    def three(v):
        return isinstance(v, list)
    idle = [any(map(three, vals)) and all(v in WATCH_IDLE for v in vals if three(v)) for _, vals in samples]
    samples = [(s, [None if off and three(v) else v for v in vals]) for (s, vals), off in zip(samples, idle)]
    rows = [spec_row(spec, [(s, v[i]) for s, v in samples if v[i] is not None], len(samples))
            for i, spec in enumerate(specs)]
    if any(idle):
        for row in rows:
            row["idle"] = sum(idle)
    return {"specs": rows, "where": where or {}, "reads": len(samples), "reads before the process was found": unread,
            "second script steps": step_rows(rows, samples, spans)}


def spec_row(spec, values, reads):
    """What the VALUES [(second, value)] of one spec did."""
    row = {"spec": spec, "read": len(values), "unread": reads - len(values)}
    if not values:
        return row
    changes = [s for (s, v), (_, before) in zip(values[1:], values) if v != before]
    row.update({"first": {"second": values[0][0], "value": values[0][1]},
                "last": {"second": values[-1][0], "value": values[-1][1]}, "changes": len(changes),
                "first change": changes[0] if changes else None, "distinct": len(set(json.dumps(v) for _, v in values))})
    points = [v for _, v in values]
    if not all(isinstance(v, list) and len(v) == 3 for v in points):
        return row
    if is_direction(points):
        ups = [angles(v)[0] for v in points]
        row.update({"kind": "direction", "up-down angle range": [min(ups), max(ups)]})
    else:
        steps = [distance(v, before) for v, before in zip(points[1:], points)]
        row.update({"kind": "point", "path": sum(d for d in steps if d < WATCH_JUMP),
                    "jumps": sum(1 for d in steps if d >= WATCH_JUMP),
                    "moving reads": sum(1 for d in steps if WATCH_MOVED <= d < WATCH_JUMP),
                    "farthest from the first": max(distance(v, points[0]) for v in points)})
    return row


def step_rows(rows, samples, spans):
    """For each step of the second script what each point and direction did in its spans: a point's path inside one, jumps
    left out, and a direction's change from the first read to the last."""
    got = {}
    for start, end, _, what, own in spans:
        if own is None or end is None or end - start < 1.0:
            continue
        entry = got.setdefault(own[1], {"step": own[1], "line": own[2], "what": what, "spans": 0, "per spec": {}})
        entry["spans"] += 1
        for i, row in enumerate(rows):
            values = [v[i] for s, v in samples if start <= s <= end and v[i] is not None]
            if row.get("kind") is None or len(values) < 2:
                continue
            cell = entry["per spec"].setdefault(row["spec"], {"spans read": 0, "values": [], "jumps": 0})
            cell["spans read"] += 1
            if row["kind"] == "point":
                steps = [distance(a, b) for a, b in zip(values, values[1:])]
                cell["jumps"] += sum(1 for d in steps if d >= WATCH_JUMP)
                cell["values"].append(round(sum(d for d in steps if d < WATCH_JUMP), 4))
            else:
                cell["values"].append([round(x, 2) for x in turn(values[0], values[-1])])
    kinds = dict((row["spec"], row.get("kind")) for row in rows)
    for entry in got.values():
        for spec, cell in entry["per spec"].items():
            cell.update(point_cell(cell["values"]) if kinds[spec] == "point" else direction_cell(cell["values"]))
    return [got[k] for k in sorted(got)]


def middle(values):
    return sorted(values)[len(values) // 2]


def point_cell(paths):
    return {"moved": sum(1 for v in paths if v >= WATCH_MOVED), "median": middle(paths), "most": max(paths)}


def direction_cell(changes):
    ups, turns = zip(*changes)
    return {"up-down change, median": middle(ups), "turn change, median": middle(turns),
            "turned": sum(1 for u, t in changes if max(abs(u), abs(t)) >= WATCH_TURNED),
            "up": sum(1 for u in ups if u >= WATCH_TURNED), "down": sum(1 for u in ups if u <= -WATCH_TURNED)}


# ---- the report's lines

def watch_text(w):
    base = w["where"].get("image base")
    lines = ["", "Watched values (%d reads; %s):" % (
        w["reads"], shown(base, "the image's process found at base %s", "the image's process not found"))]
    if w.get("problem"):
        lines.append("- %s" % w["problem"])
    if w.get("missing"):
        lines.append("- not in the image's map: %s" % ", ".join(w["missing"]))
    lines += [spec_line(row) for row in w["specs"]]
    steps, seen = w["second script steps"], [r for r in w["specs"] if r.get("kind")]
    if steps:
        lines += ["", "The second script's steps (each span from the step to the next; a point's path inside it, a direction's "
                  "change in degrees from its first read to its last):", "",
                  "| Step | Its line | Spans | %s |" % " | ".join("%s (%s)" % (r["spec"], r["kind"]) for r in seen),
                  "| --- | --- | --- | %s |" % " | ".join("---" for _ in seen)]
        lines += ["| %d | `%s` | %d | %s |" % (entry["step"], entry["line"].replace("|", "/"), entry["spans"], " | ".join(
            step_words(r["kind"], entry["per spec"].get(r["spec"])) for r in seen)) for entry in steps]
    return lines


def spec_line(row):
    """What one watched value did."""
    text = "- %s: %d read, %d unread%s" % (row["spec"], row["read"], row["unread"], " (%d of them idle: a point of zeros or the "
                                           "first axis, held between two views)" % row["idle"] if row.get("idle") else "")
    if row["read"]:
        text += ", %d distinct values, %d changes%s" % (
            row["distinct"], row["changes"], shown(row["first change"], " (the first at %.0f s)", ""))
    if row.get("kind") == "point":
        text += "; a point: %.2f along its path (%d reads moving), %d jumps of %g or more, at most %.2f from its first value" % (
            row["path"], row["moving reads"], row["jumps"], WATCH_JUMP, row["farthest from the first"])
    elif row.get("kind") == "direction":
        text += "; a direction: up-down angle from %.1f to %.1f degrees" % tuple(row["up-down angle range"])
    return text


def step_words(kind, c):
    """What one watched value did in the spans of one step."""
    if not c:
        return "not read"
    if kind == "point":
        return "moved in %d of %d, median %.2f, most %.2f%s" % (
            c["moved"], c["spans read"], c["median"], c["most"], ", %d jumps left out" % c["jumps"] if c["jumps"] else "")
    return "turned in %d of %d (up %d, down %d), median up-down %+.1f, turn %+.1f" % (
        c["turned"], c["spans read"], c["up"], c["down"], c["up-down change, median"], c["turn change, median"])
