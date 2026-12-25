"""A path's table, as a file for programs (.json), one for a spreadsheet (.tsv) and one to read (.txt), and the summary
of them all."""
import json
import os
import shutil
import threading

from measures.probe import probe_name
from runner.commands import FRAMES_KEPT, PARTS_KEPT
from runner.gamepads import DPAD
from runner.path_faults import path_faults
from runner.pictures_drawn import every_frame_summary, frame_intervals, frames_presented
from runner.press_times import read_parts, read_samples, timed_presses, write_samples
from runner.presses import answers, own_times, press_rows
from runner.run_report import STILL_ENDED, dashboard_ask, mark_made, runtime_levels, stop_words, written_since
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


# a screen's picture (--pictures): the newest kept one before a press that found the screen on top, taken at least this
# many seconds after the step before the press was read, so that the screen is up and still
PICTURE_AFTER = 1.0


def keep_pictures(data, run_dir, folder):
    """Copies, for each press of a path's table that found its screen on top, the newest frame kept before the game read
    it, to FOLDER as PATH-LINE-SCREEN.bmp: the picture that press's own screen was drawn as, with the row the press was
    for in the focus. The same path played on two programs gives pictures of the same names. Returns how many it
    kept."""
    try:
        with open(os.path.join(run_dir, "report.json")) as f:
            frames = sorted((x["second"], x["number"]) for x in json.load(f).get("frames") or [])
    except (OSError, ValueError, KeyError):
        return 0
    os.makedirs(folder, exist_ok=True)
    kept, last = 0, 0.0
    for r in data["presses"]:
        read = r.get("read") or {}
        at = read.get("second")
        if at is None or read.get("on") is None:
            continue
        fit = [n for second, n in frames if last + PICTURE_AFTER <= second < at]
        last = at
        if fit:
            shutil.copyfile(os.path.join(run_dir, "frames", "frame-%06d.bmp" % fit[-1]), os.path.join(
                folder, "%s-%03d-0x%x.bmp" % (data["name"], r["line"], read["on"])))
            kept += 1
    return kept


def summary_text(results):
    lines = ["port/menus: every path", ""]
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
        every = d.get("every frame")
        if every:
            p = every["parity"]
            lines.append("    every frame: %d read (%d to %d, %d not read); from %g s on without the backdrop: "
                         "%d of %d even, %d of %d odd" % (every["read"], every["first"], every["last"],
                                                          every["missed"], every["from"], p["even"][1] + p["even"][2],
                                                          sum(p["even"]), p["odd"][1] + p["odd"][2], sum(p["odd"])))
        lines += ["    WRONG: " + words for words in path_faults(d)]
    good = sum(1 for d in results if not path_faults(d))
    lines.append("%d of %d paths went as their scripts are written" % (good, len(results)))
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
READINGS = ("guard", "reads", "reads known", "saves", "sessions", "slots", "frames", "taps", "dashboard",
            "runtime levels", "mark", "focus", "facts", "builtins", "ended", "ready")


def kept_readings(table):
    """The runner's own readings kept in a path's TABLE (kept_table), as the
    watch gives them, so --table-only can write the table again without the run's files."""
    watched = dict((key, table[key]) for key in READINGS if table.get(key) is not None)
    watched["seen"] = [(second, dict(screens), dict(dialogs)) for second, screens, dialogs in table.get("seen") or []]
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


def frame_time(progress):
    """The time between two frames of the menus from 100 s of the run on, past the title and the profile screens; None
    with too few of them."""
    gaps = sorted(frame_intervals(progress, 100.0))
    return None if len(gaps) < 10 else {
        "frames": len(gaps) + 1, "median": gaps[len(gaps) // 2], "p90": gaps[int(len(gaps) * 0.9)], "slowest": gaps[-1]}


def timed_rows(rows, name, out_dir, settings, watched):
    """Adds to the presses how long each took to its picture and, with --times, to its finished screen."""
    changes = sorted([row[0] for row in watched.get("focus") or ()] + [row[0] for row in watched.get("seen") or ()])
    if watched.get("pictures") and not settings.get("draw frames"):
        answers(rows, watched.get("focus") or (), watched.get("seen") or (), watched["pictures"])
    kept = os.path.join(out_dir, name + FRAMES_KEPT)
    if watched.get("samples"):
        write_samples(kept, watched["samples"])
    if settings.get("times") and os.path.exists(kept):
        timed_presses(rows, changes, read_samples(kept), read_parts(os.path.join(out_dir, name + PARTS_KEPT)))


def table_data(name, run_dir, out_dir, steps, settings, names, since, watched):
    """What a path's table holds, by the names in its .json."""
    guard, seen = watched.get("guard"), [tuple(row) for row in watched.get("seen") or []]
    reads = list(watched.get("reads") or [])
    # (a stopped run leaves no report of its own: any in the folder is older)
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
            "frame time": frame_time(progress), "frames": watched.get("frames"),
            "every frame": every_frame_summary(watched.get("frames") or []),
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
    """Writes the path's table from the harness's files in RUN_DIR, when written after SINCE, and from the runner's own
    readings, WATCHED (Watch.readings); from the readings alone where the guard stopped the run. Returns (its data, its
    text)."""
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
                ("colours", frame.get("colours", "")), ("checksum", frame.get("crc", "")),
                ("read second", number(read.get("second"), "%.1f")), ("read frame", number(read.get("frame"))),
                ("read on", number(read.get("on"), "0x%x")), ("frames down", read.get("most", "")),
                ("moves", read.get("moves", "")), ("saves after", number(row.get("saves after"))),
                ("row", number(focus[0])), ("rows", number(focus[1])),
                ("row as expected", row.get("row as expected", "-")), ("note", row["note"]))
    blank = {"line": "", "run second": None, "step": "", "expected": None, "top before": None, "as expected": "",
             "top after": None, "frame": None, "note": ""}
    lines = [[name for name, _ in cells(blank)]] + [[str(value) for _, value in cells(row)] for row in rows]
    return "".join("\t".join(line) + "\n" for line in lines)
