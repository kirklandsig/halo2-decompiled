"""Build frame rate tables from the graphics device's timings or the frame counter in memory.
With timings, also show late frames and where each frame spends its time."""
import math
import os

from measure.scenes import Window, in_scene
from measure.text_table import table

LATE_MS = 41.7                  # half way between two blanks (33.3 ms) and three (50 ms)
WAITS = ("pace",)               # Exclude the presentation interval wait and the game's own wait for a blank.
PARTS_SHOWN, PART_LEAST = 4, 0.05       # Maximum parts to show and minimum mean time in ms.
PROCESSOR_USAGE = "got"         # The key of a summary's processor use (processors_in). The speed checks print it.
TIMES, LOOKS, SETTINGS = "times.tsv", "looks.tsv", "settings.txt"


# ---- the run's files

def read_times(path):
    """Read the graphics device's timing file and return the part names and a row per frame.
    The file's columns are "frame", "us" (the frame's time), a time for each part, then "waits", "draws" and other
    counts. Times are in microseconds.
    Each row gives total and part times in ms, draws and, if present, CPU ms. Skip an unfinished last line."""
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
    """Read the run's measurements, about one per second, as a list of dictionaries keyed by column name.
    Each reading gives elapsed seconds, the frame count and the host load. The processor times
    are cumulative seconds. "busy" covers all programs on the selected processors, "ran" covers
    the game and "main" covers its main thread. Return an empty list if the file is absent."""
    if not os.path.exists(path):
        return []
    with open(path) as f:
        names, *lines = [line.rstrip("\n").split("\t") for line in f]
    return [dict(zip(names, (float(x) for x in words))) for words in lines if len(words) == len(names)]


def set_times(rows, looks):
    """Set each row's "at" to the frame's end in seconds from the start of the run.
    Each frame count gives an estimate of when the first frame began. Use the earliest estimate
    to minimize the delay from writing the timings. Without a usable count, start at zero."""
    total, ends = 0.0, []
    for r in rows:
        total += r["ms"] / 1000.0
        ends.append(total)

    starts = (look["seconds"] - ends[int(look["frames"]) - 1] for look in looks if 1 <= look["frames"] <= len(rows))
    start = min(starts, default=0.0)
    for r, end in zip(rows, ends):
        r["at"] = start + end


# ---- some of the frames

def of_window(rows, window):
    if window.draws is not None:
        return [r for r in rows if in_scene(r["draws"], window.draws)]
    return [r for r in rows if window.start <= r["at"] < window.end]


def every_seconds(first, last, seconds):
    """Return full windows of SECONDS seconds, starting at the multiple that contains FIRST in its window."""
    out, a = [], seconds * math.floor(first / seconds)
    while a <= last:
        out.append(Window("%.0f s" % a, a, a + seconds, None))
        a += seconds
    return out


def other_processors(first, last, seconds):
    """Return the average number of processors used by other programs between two readings."""
    busy = last["busy"] - first["busy"]
    ran = last["ran"] - first["ran"]
    return (busy - ran) / seconds


def quiet_frames(rows, looks, most):
    """Keep frames ending in intervals where other programs use at most MOST processors on average.
    Each pair of consecutive readings defines one interval."""
    out, i = [], 0
    for a, b in zip(looks, looks[1:]):
        seconds = b["seconds"] - a["seconds"]
        quiet = seconds > 0 and other_processors(a, b, seconds) <= most
        while i < len(rows) and rows[i]["at"] < b["seconds"]:
            if quiet and rows[i]["at"] >= a["seconds"]:
                out.append(rows[i])
            i += 1
    return out


# ---- what they come to

def processors_in(looks, a, b):
    """Use the first and last readings in [a, b] seconds to calculate processor use, CPU ms per frame and frame rate.
    Average the load over all readings in the interval. Return None for fewer than two readings."""
    inside = [look for look in looks if a <= look["seconds"] <= b]
    if len(inside) < 2:
        return None
    first, last = inside[0], inside[-1]
    seconds, frames = last["seconds"] - first["seconds"], last["frames"] - first["frames"]
    ran = last["ran"] - first["ran"]
    return {"from": first["seconds"], "to": last["seconds"], "ours": ran / seconds,
            "others": max(0.0, other_processors(first, last, seconds)), "ms": 1000 * ran / max(1.0, frames),
            "main ms": 1000 * (last["main"] - first["main"]) / max(1.0, frames), "fps": frames / seconds,
            "load": sum(look["load"] for look in inside) / len(inside)}


def quantile(values, part):
    """The value at fraction PART (0 to 1) of the sorted list."""
    return sorted(values)[min(len(values) - 1, int(part * len(values)))]


def summary(name, parts, rows, looks):
    """Summarize the selected frames, or return None if there are none.
    Frame work excludes the wait for the next presentation and the game's own wait for a blank.
    For processor use, take the first and last readings between the end of the first selected frame
    and the end of the last. This includes time between separate groups of selected frames.
    Processor use is None if fewer than two readings fall in that interval."""
    if not rows:
        return None
    count = float(len(rows))
    work = [r["ms"] - sum(r.get(part, 0.0) for part in WAITS) for r in rows]
    means = sorted(((sum(r[part] for r in rows) / count, part) for part in parts if part not in WAITS), reverse=True)
    return {"name": name, "frames": len(rows), "fps": 1000.0 * count / sum(r["ms"] for r in rows),
            "late": sum(1 for r in rows if r["ms"] > LATE_MS) / count, "work": sum(work) / count,
            "work95": quantile(work, 0.95), "work99": quantile(work, 0.99), "parts": means,
            "draws": sum(r["draws"] for r in rows) / count, "from": rows[0]["at"], "to": rows[-1]["at"],
            PROCESSOR_USAGE: processors_in(looks, rows[0]["at"], rows[-1]["at"])}


# ---- the tables

def times_table(summaries):
    rows = []
    for r in summaries:
        usage = r[PROCESSOR_USAGE]
        rows.append((r["name"], "%.0f to %.0f" % (r["from"], r["to"]), "%d" % r["frames"], "%.0f" % r["draws"],
                     "%.1f" % r["fps"], "%.1f%%" % (100 * r["late"]), "%.1f ms" % r["work"], "%.1f" % r["work95"],
                     "%.1f" % r["work99"],
                     ", ".join("%s %.1f" % (part, ms) for ms, part in r["parts"][:PARTS_SHOWN] if ms >= PART_LEAST),
                     "%.1f, %.1f" % (usage["ours"], usage["others"]) if usage else "?",
                     "%.1f ms" % usage["ms"] if usage else "?"))
    return table(["Part of the run", "Seconds", "Frames", "Draws", "Frames a second", "Late frames",
                  "The frame's work, mean", "95 of 100 are under", "99 of 100", "Its longest parts",
                  "Processors: ours, others'", "All threads' work a frame"], rows)


def plain_table(looks, windows, by):
    """Build the table for a run without individual frame timings.
    Use changes in the frame counter and processor times between readings.
    Select windows by time because the readings give no draw counts."""
    windows = windows + (every_seconds(looks[0]["seconds"], looks[-1]["seconds"], by) if by else [])
    rows = []
    for w in windows or [Window("all", looks[0]["seconds"], looks[-1]["seconds"], None)]:
        if w.draws is not None:
            raise SystemExit("speed: a run without times has no draws to tell a scene by; give the window's seconds")
        usage = processors_in(looks, w.start, w.end)
        if usage:
            rows.append((w.name, "%.0f to %.0f" % (usage["from"], usage["to"]), "%.1f" % usage["fps"],
                         "%.1f ms" % usage["main ms"], "%.1f ms" % usage["ms"],
                         "%.1f, %.1f" % (usage["ours"], usage["others"]), "%.0f" % usage["load"]))
    return table(["Part of the run", "Seconds", "Frames a second", "The main thread's processor time a frame",
                  "All threads'", "Processors: ours, others'", "Load"], rows) + [
        "", "The main thread's time has the game's wait for the blank in it, which does not sleep: where "
        "the frames come at the game's own pace it is no measure of the work."]


def settings_line(folder, looks):
    """Return the line above a table: the run's program, drawing path, processors, host load and what counts as late.
    A blank line follows it. Return an empty list if the folder has no settings.txt."""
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
    """Return a table for the named windows and each BY-second interval, or for the whole run if neither is given.
    With frame timings, MOST limits other programs' processor use. Without timings, only time windows apply.
    Without timings or a positive final frame count, return a message instead of a table."""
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
    found = [summary(w.name, parts, of_window(rows, w), looks)
             for w in cuts + windows] or [summary("all", parts, rows, looks)]
    return "\n".join(lines + settings_line(folder, looks) + times_table([r for r in found if r])) + "\n"
