"""The frames of a run by the device's own times (HALO2_PORT_GRAPHICS_TIMES), or counted in its program's memory: how
many came a second, how many late, and what they waited for. small_pc.py's tables."""
import os

from measure.scenes import Window, in_scene
from measure.text_table import table

LATE_MS = 41.7                  # half way between two blanks (33.3 ms) and three (50 ms)
WAITS = ("pace",)               # the times' parts that are a wait for the blank and no work
PARTS_SHOWN, PART_LEAST = 4, 0.05       # the parts of a frame in the table, and the milliseconds a part needs to be there
TIMES, LOOKS, SETTINGS = "times.tsv", "looks.tsv", "settings.txt"


# ---- the run's files

def read_times(path):
    """(the parts' names, the frames as {"ms", each part, "draws"}) of a times file; a last line cut short is left out."""
    with open(path) as f:
        head, *lines = f.read().split("\n")
    names = head.split("\t")
    parts = names[2:names.index("waits")]
    rows = []
    for line in lines[:-1]:
        words = line.split("\t")
        if len(words) == len(names):
            numbers = dict(zip(names, words))
            row = {name: int(numbers[name]) / 1000.0 for name in parts + ["cpu"] if name in numbers}
            rows.append(dict(row, ms=int(numbers["us"]) / 1000.0, draws=int(numbers["draws"])))
    return parts, rows


def read_looks(path):
    """The looks at the run, one a second: [{column: number}]."""
    if not os.path.exists(path):
        return []
    with open(path) as f:
        names, *lines = [line.rstrip("\n").split("\t") for line in f]
    return [dict(zip(names, (float(x) for x in words))) for words in lines if len(words) == len(names)]


def set_times(rows, looks):
    """Gives every frame its second of the run ("at", its end). The frames follow each other without a gap, so one look
    at how many there were at a known second sets them all; the look that sets them earliest is the one the file's
    writing held up least."""
    total, ends = 0.0, []
    for r in rows:
        total += r["ms"] / 1000.0
        ends.append(total)
    start = min([look["seconds"] - ends[int(look["frames"]) - 1] for look in looks if 1 <= look["frames"] <= len(rows)] or
                [0.0])
    for r, end in zip(rows, ends):
        r["at"] = start + end


# ---- some of the frames

def of_window(rows, window):
    if window.draws is not None:
        return [r for r in rows if in_scene(r["draws"], window.draws)]
    return [r for r in rows if window.start <= r["at"] < window.end]


def every_seconds(first, last, seconds):
    """A window for every so many SECONDS from FIRST to LAST."""
    out, a = [], seconds * int(first / seconds)
    while a < last:
        out.append(Window("%.0f s" % a, a, a + seconds, None))
        a += seconds
    return out


def quiet_frames(rows, looks, most):
    """The frames that ended between two looks in which other programs had at most MOST of the run's processors: those
    tell what a PC of its own does."""
    out, i = [], 0
    for a, b in zip(looks, looks[1:]):
        seconds = b["seconds"] - a["seconds"]
        quiet = seconds > 0 and (b["busy"] - a["busy"] - (b["ran"] - a["ran"])) / seconds <= most
        while i < len(rows) and rows[i]["at"] < b["seconds"]:
            if quiet and rows[i]["at"] >= a["seconds"]:
                out.append(rows[i])
            i += 1
    return out


# ---- what they come to

def processors_in(looks, a, b):
    """What the run got between two of its seconds: the processors, those that other programs had of the same ones, the
    milliseconds of all threads and of the main one a frame, the frames a second, the load. None with fewer than two
    looks there."""
    inside = [look for look in looks if a <= look["seconds"] <= b]
    if len(inside) < 2:
        return None
    first, last = inside[0], inside[-1]
    seconds, frames = last["seconds"] - first["seconds"], last["frames"] - first["frames"]
    ran = last["ran"] - first["ran"]
    return {"from": first["seconds"], "to": last["seconds"], "ours": ran / seconds,
            "others": max(0.0, (last["busy"] - first["busy"] - ran) / seconds), "ms": 1000 * ran / max(1.0, frames),
            "main ms": 1000 * (last["main"] - first["main"]) / max(1.0, frames), "fps": frames / seconds,
            "load": sum(look["load"] for look in inside) / len(inside)}


def below(values, part):
    """The value that PART of the values (0 to 1) lie below."""
    return sorted(values)[min(len(values) - 1, int(part * len(values)))]


def summary(name, parts, rows, looks):
    """What some of the run's frames come to; None without a frame."""
    if not rows:
        return None
    count = float(len(rows))
    work = [r["ms"] - sum(r.get(part, 0.0) for part in WAITS) for r in rows]
    means = sorted(((sum(r[part] for r in rows) / count, part) for part in parts if part not in WAITS), reverse=True)
    return {"name": name, "frames": len(rows), "fps": 1000.0 * count / sum(r["ms"] for r in rows),
            "late": sum(1 for r in rows if r["ms"] > LATE_MS) / count, "work": sum(work) / count,
            "work95": below(work, 0.95), "work99": below(work, 0.99), "parts": means,
            "draws": sum(r["draws"] for r in rows) / count, "from": rows[0]["at"], "to": rows[-1]["at"],
            "got": processors_in(looks, rows[0]["at"], rows[-1]["at"])}


# ---- the tables

def times_table(summaries):
    rows = []
    for r in summaries:
        got = r["got"]
        rows.append((r["name"], "%.0f to %.0f" % (r["from"], r["to"]), "%d" % r["frames"], "%.0f" % r["draws"],
                     "%.1f" % r["fps"], "%.1f%%" % (100 * r["late"]), "%.1f ms" % r["work"], "%.1f" % r["work95"],
                     "%.1f" % r["work99"],
                     ", ".join("%s %.1f" % (part, ms) for ms, part in r["parts"][:PARTS_SHOWN] if ms >= PART_LEAST),
                     "%.1f, %.1f" % (got["ours"], got["others"]) if got else "?", "%.1f ms" % got["ms"] if got else "?"))
    return table(["Part of the run", "Seconds", "Frames", "Draws", "Frames a second", "Late frames",
                  "The frame's work, mean", "95 of 100 are under", "99 of 100", "Its longest parts",
                  "Processors: ours, others'", "All threads' work a frame"], rows)


def plain_table(looks, windows, by):
    """The table of a run that wrote no times: from its looks alone."""
    windows = windows + (every_seconds(looks[0]["seconds"], looks[-1]["seconds"], by) if by else [])
    rows = []
    for w in windows or [Window("all", looks[0]["seconds"], looks[-1]["seconds"], None)]:
        if w.draws is not None:
            raise SystemExit("speed: a run without times has no draws to tell a scene by; give the window's seconds")
        got = processors_in(looks, w.start, w.end)
        if got:
            rows.append((w.name, "%.0f to %.0f" % (got["from"], got["to"]), "%.1f" % got["fps"], "%.1f ms" % got["main ms"],
                         "%.1f ms" % got["ms"], "%.1f, %.1f" % (got["ours"], got["others"]), "%.0f" % got["load"]))
    return table(["Part of the run", "Seconds", "Frames a second", "The main thread's processor time a frame",
                  "All threads'", "Processors: ours, others'", "Load"], rows) + [
        "", "The main thread's time has the game's wait for the blank in it, which does not sleep: where "
        "the frames come at the game's own pace it is no measure of the work."]


def settings_line(folder, looks):
    """What the run was held to, as its folder says."""
    path = os.path.join(folder, SETTINGS)
    if not os.path.exists(path):
        return []
    with open(path) as f:
        said = dict(line.rstrip("\n").split("\t", 1) for line in f if "\t" in line)
    loads = [look["load"] for look in looks] or [0]
    return ["%s program, %s, %d processors (%s) of %s; load %.0f to %.0f. A frame is late past %g ms." % (
        said.get("program"), said.get("graphics"), len(said.get("processors", "").split(",")), said.get("processors"),
        said.get("of"), min(loads), max(loads), LATE_MS), ""]


def frame_table(folder, windows=(), by=None, most=None):
    """The table of a run in FOLDER: a line for each of WINDOWS (scenes.Window) and for every BY seconds, or one for the
    whole run. MOST: only the frames of the seconds in which others had at most so many of its processors."""
    looks, windows = read_looks(os.path.join(folder, LOOKS)), list(windows)
    if not os.path.exists(os.path.join(folder, TIMES)):
        if looks and looks[-1]["frames"] > 0:
            return "\n".join(plain_table(looks, windows, by)) + "\n"
        return "The run wrote no frame times (HALO2_PORT_GRAPHICS_TIMES), so there is no table; looks.tsv has its seconds.\n"
    parts, rows = read_times(os.path.join(folder, TIMES))
    set_times(rows, looks)
    lines = []
    if most is not None:
        whole, rows = len(rows), quiet_frames(rows, looks, most)
        lines = ["Only the %d of %d frames in whose second other programs had at most %g of these processors." % (
            len(rows), whole, most), ""]
    cuts = every_seconds(rows[0]["at"], rows[-1]["at"], by) if by and rows else []
    found = [summary(w.name, parts, of_window(rows, w), looks) for w in cuts + windows] or [summary("all", parts, rows, looks)]
    return "\n".join(lines + settings_line(folder, looks) + times_table([r for r in found if r])) + "\n"
