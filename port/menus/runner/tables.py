"""A path's table, as a file for programs (.json), one for a spreadsheet (.tsv) and one to read (.txt), and the summary
of them all."""
import json
import os
import threading

from measures.probe import probe_name
from runner.commands import FRAMES_KEPT, PARTS_KEPT
from runner.gamepads import DPAD
from runner.path_faults import path_faults
from runner.pictures_drawn import FRAME_RATE_START, frame_rate, frames_presented
from runner.press_times import read_parts, read_samples, timed_presses, write_samples
from runner.presses import answers, own_times, press_rows
from runner.run_report import (
    STILL_ENDED, dashboard_ask, mark_made, runtime_levels, stop_words, why_no_films, written_since)
from runner.screens import screens_in_order
from runner.session import guard_words
from runner.table_text import table_text
from runner.windows_program import read_winplay_report


def write_whole(path, text):
    """Writes TEXT to PATH so that a reader, or a runner stopped half way, never meets half a file: beside it first,
    then renamed into place."""
    part = "%s.part-%d-%d" % (path, os.getpid(), threading.get_ident())
    with open(part, "w") as f:
        f.write(text)
    os.replace(part, path)


def summary_text(results):
    """List each path's results and faults, then count the paths that passed every check."""
    lines = ["port/menus: every path", ""]
    good_paths = 0
    for d in results:
        rows = d["presses"]
        good = sum(1 for r in rows if r["as expected"] == "yes")
        named = sum(1 for r in rows if r["as expected"] != "-") + len(d.get("not made") or [])
        tops = []
        for o in d["screens"]:
            if o["top"] is not None and (not tops or tops[-1] != o["top"]):
                tops.append(o["top"])
        reached = d.get("reached", {})
        held = [r for r in rows if r.get("expected row")]
        lines.append("%s: %d of %d presses on the screen named%s; tops in order: %s; frames %s, the last at "
                     "%.1f s; %s" % (d["name"], good, named, "" if not held else ", %d of %d on the row named" % (
                                         sum(1 for r in held if r["row as expected"] == "yes"), len(held)),
                                     " > ".join("0x%x" % t for t in tops) or "none",
                                     reached.get("frames", "?"), reached.get("frames_last_changed") or 0,
                                     d["stop"]))
        dpad = [r for r in rows if r["step"].split()[0] in DPAD]
        if dpad and d.get("reads"):
            moves = [(r.get("read") or {}).get("moves", 0) for r in dpad]
            lines.append("    d-pad presses: %d moved once, %d not read, %d moved more than once" % (
                moves.count(1), moves.count(0), sum(1 for m in moves if m > 1)))
        if d.get("saves"):
            lines.append("    save folders over the run: %s" % " > ".join(str(n) for _, n in d["saves"]))
        faults = path_faults(d)
        lines += ["    WRONG: " + words for words in faults]
        if not faults:
            good_paths += 1
    lines.append("%d of %d paths went as their scripts are written" % (good_paths, len(results)))
    return "\n".join(lines) + "\n"


def kept_table(path):
    """A path's last table (its .json), or {} when it has none that reads."""
    try:
        with open(path) as f:
            d = json.load(f)
    except (OSError, ValueError):
        return {}
    return d if isinstance(d, dict) else {}


# the runner's own readings in a table, which --table-only writes again
READINGS = ("guard", "reads", "reads known", "saves", "sessions", "slots", "taps", "dashboard",
            "runtime levels", "mark", "focus", "facts", "builtins", "fonts", "ended", "ready", "pictures")


def kept_readings(table):
    """Recover the readings listed in READINGS and the screen history from a saved TABLE.
    This lets --table-only rebuild a table even when the run's files are gone.
    The run's settings and the probe results have separate keys in the saved table."""
    watched = dict((key, table[key]) for key in READINGS if table.get(key) is not None)
    watched["seen"] = [(second, dict(screens), dict(dialogs)) for second, screens, dialogs in table.get("seen") or []]
    if "settings in the level" in table:
        watched["settings"] = table["settings in the level"]
    return watched


def run_report(run_dir, settings, since):
    """The harness's report of the run, written after SINCE, or an empty one."""
    path = os.path.join(run_dir, "report.json")
    if not written_since(path, since):
        return {}
    if settings.get("windows"):
        return read_winplay_report(run_dir)
    with open(path) as f:
        return json.load(f)


def timed_rows(rows, name, out_dir, settings, watched):
    """Adds available timings for each press's picture and, with --times, its finished screen.
    Picture timings require recorded pictures and no --draw-frames option."""
    changes = sorted([row[0] for row in watched.get("focus") or ()] + [row[0] for row in watched.get("seen") or ()])
    if watched.get("pictures") and not settings.get("draw frames"):
        answers(rows, changes, watched["pictures"])
    kept = os.path.join(out_dir, name + FRAMES_KEPT)
    if watched.get("samples"):
        write_samples(kept, watched["samples"])
    if settings.get("times") and os.path.exists(kept):
        timed_presses(rows, changes, read_samples(kept), read_parts(os.path.join(out_dir, name + PARTS_KEPT)))


def table_data(name, run_dir, out_dir, steps, settings, names, since, watched):
    """What a path's table holds, by the names in its .json."""
    guard, seen = watched.get("guard"), [tuple(row) for row in watched.get("seen") or []]
    reads = list(watched.get("reads") or [])
    # Use the guard's own reason for a stop. A report in the folder may belong to an earlier run.
    report = {} if guard else run_report(run_dir, settings, since)
    no_report = not guard and not report
    if guard:
        report = {"summary": {"stop": {"text": "the guard stopped the run at %.1f s of the game: %s" % (
            guard["second"], guard_words(guard))}}}
    progress = os.path.join(run_dir, "progress.tsv")
    progress = frames_presented(progress) if written_since(progress, since) else []
    ready, taps, known = watched.get("ready") or {}, watched.get("taps") or {}, watched.get("reads known")
    made = dict(step[:2] for step in ready.get("made", ()))

    def rows_now():
        return press_rows(report, seen, names, steps, reads, progress,
                          [tuple(row) for row in watched.get("saves") or []], taps.get("lines"), known,
                          watched.get("focus") or (), made, ready.get("moves"))
    rows = rows_now()
    if own_times(report, rows, made):       # (the report's presses have the runner's own seconds now)
        rows = rows_now()
    timed_rows(rows, name, out_dir, settings, watched)
    came, dashboard = set(row["line"] for row in rows), None if guard else dashboard_ask(run_dir, since)
    if dashboard is None and since is None:
        dashboard = watched.get("dashboard")
    data = {"name": name, "settings": settings, "presses": rows, "screens": screens_in_order(seen, names),
            "reached": report.get("summary", {}).get("reached", {}), "stop": stop_words(report), "dashboard": dashboard,
            "not made": [{"line": s["line"], "note": s["note"]} for s in steps
                         if s["action"] in ("press", "tap") and s["line"] not in came],
            "reads known": bool(reads) if known is None else known, "no report": no_report, "guard": guard,
            "seen": seen, "reads": reads, "taps": taps or None, "ready": watched.get("ready"),
            "ended": watched.get("ended"), "saves": watched.get("saves") or [],
            "sessions": watched.get("sessions") or [], "slots": watched.get("slots") or [],
            "focus": watched.get("focus"), "facts": watched.get("facts"), "builtins": watched.get("builtins"),
            "fonts": watched.get("fonts"),
            "frame rate": frame_rate(progress, FRAME_RATE_START),
            "no films": None if guard else why_no_films(run_dir, since),
            # Omit picture timings with --draw-frames, since the device can skip pictures.
            "pictures": None if settings.get("draw frames") else watched.get("pictures"),
            "runtime levels": runtime_levels(report) or watched.get("runtime levels") or None,
            "mark": script_mark(report, taps) or watched.get("mark"), "settings in the level": watched.get("settings"),
            "measurements": [s["note"] for s in steps if probe_name(s["note"])]}
    if dashboard:
        data["stop"] += ("; the game asked for the dashboard's %s page (reason %d), which the port does not have, so "
                         "the program ended with status 0" % (dashboard["page"], dashboard["reason"]))
    if data["ended"] and data["stop"].startswith(STILL_ENDED):
        data["stop"] += " at %.1f s: %s" % (data["ended"]["second"], data["ended"]["why"])
    data["wrong"] = path_faults(data)
    return data


def script_mark(report, taps):
    """The runtime's making of the level mark, at the script's own line, or None."""
    mark, lines = mark_made(report), taps.get("lines") or {}
    if mark:
        mark["line"] = lines.get(str(mark["line"]), lines.get(mark["line"], mark["line"]))
    return mark


def write_table(name, run_dir, out_dir, steps, settings, names, since=None, watched=None):
    """Writes the path's three table files and returns (the table's data, its text).
    It takes the harness's files in RUN_DIR that were written after SINCE, and the runner's own readings, WATCHED
    (Watch.readings). SINCE is None for --table-only: then the files count however old they are. Where the guard
    stopped the run, the table does without the harness's report."""
    os.makedirs(out_dir, exist_ok=True)
    data = table_data(name, run_dir, out_dir, steps, settings, names, since, watched or {})
    mark = next((s["line"] for s in steps if s["action"] == "mark"), None)
    after_mark = sum(mark is not None and s["line"] > mark and s["action"] in ("press", "tap") for s in steps)
    text = table_text(data, names, after_mark)
    for end, whole in ((".json", json.dumps(data, indent=1, sort_keys=True)), (".tsv", table_tsv(data["presses"])),
                       (".txt", text)):
        write_whole(os.path.join(out_dir, name + end), whole)
    return data, text


def table_tsv(rows):
    """The presses, a line each, for a spreadsheet."""
    def number(value, form="%s"):
        return "" if value is None else form % value

    def cells(row):
        frame, read, focus = row["frame"] or {}, row.get("read") or {}, row.get("row") or (None, None)
        expected = row["expected"]
        return (("line", row["line"]), ("run second", number(row["run second"], "%.1f")), ("step", row["step"]),
                ("expected", expected if expected == "any" else number(expected, "0x%x")),
                ("top before", number(row["top before"], "0x%x")), ("as expected", row["as expected"]),
                ("top after", number(row["top after"], "0x%x")), ("frame", frame.get("number", "")),
                ("frame second", number(frame.get("second"), "%.1f")), ("lit", frame.get("lit", "")),
                ("colors", frame.get("colors", "")), ("checksum", frame.get("crc", "")),
                ("read second", number(read.get("second"), "%.1f")), ("read frame", number(read.get("frame"))),
                ("read on", number(read.get("on"), "0x%x")), ("frames down", read.get("most", "")),
                ("moves", read.get("moves", "")), ("saves after", number(row.get("saves after"))),
                ("row", number(focus[0])), ("rows", number(focus[1])),
                ("row as expected", row.get("row as expected", "-")), ("note", row["note"]))
    blank = {"line": "", "run second": None, "step": "", "expected": None, "top before": None, "as expected": "",
             "top after": None, "frame": None, "note": ""}
    lines = [[name for name, _ in cells(blank)]] + [[str(value) for _, value in cells(row)] for row in rows]
    return "".join("\t".join(line) + "\n" for line in lines)
