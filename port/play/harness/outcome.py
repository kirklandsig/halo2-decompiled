"""What a finished run reached and where it stopped, from the files that link.py and the driver leave."""
import os
import re

from harness import ROOT
from harness.script_copy import DIFFICULTIES

PLACE_RE = re.compile(r"^(?P<function>.+?)\+0x(?P<offset>[0-9a-f]+)(?: \((?P<source>[^()]*)\))?$")
# a gamepad's step as the runtime logs it: a step timed in the game's reads gives the read that first sees it, one timed
# on its ticks or levels its tick and level, and one of another pad than the first names it
PAD_RE = re.compile(r"^(?P<script_time>[\d.]+) s \(line (?P<line>\d+)"
                    r"(?:, read (?P<read>\d+)(?:, [^)]*)?|, tick (?P<tick>-?\d+) of level (?P<level>\d+)"
                    r"|, level (?P<level_at>\d+), its tick (?P<tick_at>-?\d+))?\): "
                    r"(?:pad (?P<pad>[1-4]): )?(?P<what>.*?)"
                    r"(?: \(at (?P<run_time>[\d.]+) s of the run\))?$")
STICK_RE = re.compile(r"^(?P<stick>left|right) stick (?P<x>-?[\d.]+) (?P<y>-?[\d.]+)$")
SAMPLER_RE = re.compile(r"(\d+) samples every ([\d.]+) s \([^)]*\), the run stopped (\d+) times to read them"
                        r"(?: \(([\d.]+) s in all, half of the stops under (\d+) ms, the longest (\d+) ms\))?")
# port/online's line on the run's standard error when the game's port cannot be bound: such a run has failed,
# for its copies cannot find each other. link.py keeps that output's last part in run.log, and all of a
# longer one in run-stderr.txt
BIND_FAILURE = "port online: ERROR: cannot bind the game's port"
# the driver's log's milestones
MILESTONES = ("the second level (", "the held lines", "inside volume 5", "the play begins", ": goal ", "set back",
              "saving and quitting", "the save goes on", "no way to volume", "standing on the ramp", "to the door from",
              "did not load", "failed at")


# ---- link.py's files


def read_tsv(path):
    """A table's rows, each a dict by the first line's names; [] where there is no such file."""
    if not os.path.exists(path):
        return []
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    names = lines[0].split("\t") if lines else []
    return [dict(zip(names, line.split("\t"))) for line in lines[1:] if line]


def read_run_txt(path):
    """run.txt as (its summary line, its rows: a kind, then fields)."""
    if not os.path.exists(path):
        return "", []
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    return (lines[0] if lines else ""), [line.split("\t") for line in lines[1:]]


def place(text):
    """A place as link.py names it, function+0x37 (src/file.cpp), in its parts, as far as the text gives them."""
    m = PLACE_RE.match(text.strip())
    if not m:
        return {"text": text.strip()}
    return {"text": text.strip(), "function": m.group("function"), "offset": "0x" + m.group("offset"),
            "source": m.group("source") or ""}


def frames_column(progress):
    """The name of progress.tsv's column of frames presented, or None."""
    return next((k for k in (progress[0] if progress else {}) if k.startswith("frames")), None)


def summarise(tag_dir, letters, script_steps=()):
    """What a run reached and where it stopped, from its files in link.py's folder."""
    note, rows = read_run_txt(os.path.join(tag_dir, "run.txt"))
    progress = read_tsv(os.path.join(tag_dir, "progress.tsv"))
    pad = gamepad_steps(rows, script_steps)
    out = {"note": letters.text(note), "stop": stop_of(note, rows), "gamepad": pad,
           "files": files_opened(tag_dir, letters)}
    if progress:
        out["reached"] = reached(progress)
    held = held_frames(pad, progress)
    if held:
        out["held"] = held
    stops = sampler_stops(note, out.get("reached", {}).get("seconds"))
    if stops:
        out["sampler"] = stops
    return out


def reached(progress):
    """The seconds, the frames and the draw calls of progress.tsv's last row, and when the frames last changed."""
    last, column = progress[-1], frames_column(progress)
    out = {"seconds": float(last.get("seconds", 0) or 0)}
    if column:
        frames = int(last[column] or 0)
        out.update({"frames": frames, "frames_last_changed": next((float(r["seconds"]) for r in progress
                                                                   if int(r[column] or 0) == frames), None)})
    draws = next((k for k in last if k.startswith("draw")), None)
    if draws:
        out["draw calls"] = int(last[draws] or 0)
    return out


def stop_of(note, rows):
    """Where and how the run ended: a signal, a missing function, the time limit with what the main thread did then, or
    the words there are for it."""
    stop, chain, threads, ended = {}, [], [], None
    for kind, *r in rows:
        if kind == "ended" and r:
            ended = {"kind": r[0], "words": r[1] if len(r) > 1 else ""}
        elif kind == "signal" and len(r) >= 3:
            stop = {"signal": int(r[0]) if r[0].isdigit() else r[0], "at": place(r[1]), "what": r[2]}
        elif kind == "missing" and len(r) >= 4:
            stop = {"missing": r[1], "group": r[0], "called from": place(r[3])}
        elif kind == "frame" and len(r) >= 2 and r[0].isdigit():
            chain.append(place(r[1]))
        elif kind == "thread" and len(r) >= 2:
            threads.append({"thread": r[0], "doing": r[1], "stack": r[2] if len(r) > 2 else ""})
    if stop.get("what") == "the time limit":
        stop["time limit"] = True
        main = next((t for t in threads if "(main)" in t["thread"]), None)
        if main:
            stop["main thread"], stop["main stack"] = main["doing"], \
                    [place(x) for x in main["stack"].split(" <- ") if x][:16]
    if chain:
        stop["chain"] = chain
    if not stop and ended:
        stop = {"text": ended["words"] or ended["kind"]}
    if not stop:
        m = re.search(r"the run (ended[^;]*|was still going[^;]*)", note)
        stop = {"text": m.group(0) if m else "no stop recorded (run.txt)"}
    if ended:
        stop["ended"] = ended
    return stop


def gamepad_steps(rows, script_steps):
    """The gamepad's steps that the runtime made, each with the comment of its script line."""
    notes, pad = {s["line"]: s["note"] for s in script_steps}, []
    for r in rows:
        if r[0] != "pad" or len(r) < 3:
            continue
        m = PAD_RE.match(r[2])
        if not m:
            pad.append({"what": r[2].replace(ROOT + os.sep, "")})
            continue
        step = {"script second": float(m.group("script_time")), "line": int(m.group("line")), "what": m.group("what"),
                "run second": float(m.group("run_time")) if m.group("run_time") else None,
                "note": notes.get(int(m.group("line")), "")}
        for name, value in (("read", m.group("read")), ("tick", m.group("tick") or m.group("tick_at")),
                            ("level", m.group("level") or m.group("level_at")), ("pad", m.group("pad"))):
            if value:
                step[name] = int(value)
        pad.append(step)
    return pad


def files_opened(tag_dir, letters):
    """The files the game opened, by drive, map files by letter."""
    names = {"opens": "opens", "failed": "failed opens", "writes": "opens for writing",
             "first failure": "first failure", "kind": "kind"}
    return [dict({k: r.get(column, "") for k, column in names.items()}, drive=r.get("drive", ""),
                 path=letters.path_of(r.get("path in the drive's folder", ""), r.get("drive", "")))
            for r in read_tsv(os.path.join(tag_dir, "files.tsv"))]


# ---- the pace


def frame_instants(progress):
    """The run seconds at which the frames presented went up, one entry a frame; several between two of the table's rows
    come at the later one's second."""
    column, out, last = frames_column(progress), [], None
    for r in progress if column else ():
        try:
            n, t = int(r[column] or 0), float(r["seconds"])
        except (TypeError, ValueError):
            continue
        if last is not None and n > last:
            out += [t] * (n - last)
        last = n if last is None else max(n, last)
    return out


def sampler_stops(note, seconds):
    """What link.py's sampler cost the run, from run.txt's summary line: how often it held the game still, for how long
    in all, the middle one and the longest, and their share of the run. None for a run that was never stopped."""
    m = SAMPLER_RE.search(note)
    if not m or m.group(4) is None:
        return None
    total = float(m.group(4))
    return {"samples": int(m.group(1)), "stops": int(m.group(3)), "seconds": total, "middle": int(m.group(5)) / 1000.0,
            "longest": int(m.group(6)) / 1000.0, "share": round(100.0 * total / seconds, 1) if seconds else None}


def pressed(what):
    """What a step of the gamepad holds from its time on, as (its name, whether another step's
    words let it go), or None."""
    if what.endswith(" down"):
        return what[:-5], lambda later: later == what[:-5] + " up"
    m = STICK_RE.match(what)
    if not m or not float(m.group("x")) and not float(m.group("y")):
        return None

    def centred(later):
        n = STICK_RE.match(later)
        return bool(n) and n.group("stick") == m.group("stick") and not float(n.group("x")) and not float(n.group("y"))
    return "%s stick %s %s" % (m.group("stick"), m.group("x"), m.group("y")), centred


def held_frames(pad, progress, around=20.0):
    """For each press of the gamepad's steps: the frames presented while it was held, about as many as the game's reads
    that saw it; and the pace so many seconds round it: the middle and the longest time between two frames, and the
    shortest of two frames in a row. A direction pad's press moves a menu's focus once when one or two reads see it, and
    again on each read from the third."""
    instants, out = frame_instants(progress), []
    for i, p in enumerate(pad):
        press = pressed(p["what"]) if p.get("run second") is not None and "line" in p else None
        until = press and next((q["run second"] for q in pad[i + 1:] if q.get("run second") is not None and
                                press[1](q["what"])), None)
        if until is None:
            continue
        since = p["run second"]
        near = [t for t in instants if since - around <= t <= until + around]
        gaps = [b - a for a, b in zip(near, near[1:])]
        out.append({"line": p["line"], "press": press[0], "from": since, "to": until,
                    "frames": sum(1 for t in instants if since < t <= until), "median gap": sorted(gaps)[len(gaps) // 2]
                    if gaps else None, "longest gap": max(gaps, default=None),
                    "shortest two": min((a + b for a, b in zip(gaps, gaps[1:])), default=None),
                    "note": p.get("note", "")})
    return out


# ---- the others' words


def bind_failure(folders, since=0.0):
    """The first line that says the game's port could not be bound, in these folders' logs no older than since; or
    None."""
    for folder in folders:
        for name in ("run-stderr.txt", "run.log"):
            path = os.path.join(folder, name)
            if os.path.exists(path) and os.path.getmtime(path) >= since:
                with open(path, encoding="latin-1") as f:
                    line = next((l.strip() for l in f if BIND_FAILURE in l), None)
                if line:
                    return line
    return None


def log_lines(path):
    """A log's lines; none where there is no such file."""
    try:
        with open(path) as f:
            return f.read().splitlines()
    except OSError:
        return []


def driver_lines(path):
    """The driver's log's milestones, for the report."""
    return [line.replace("drive: ", "", 1) for line in log_lines(path) if any(words in line for words in MILESTONES)]


def played_difficulty(path):
    """The game's own difficulty, 0 easy to 3 legendary, as the driver's log read it last before a level's play began,
    or None: the menus read normal before one is chosen."""
    now = played = None
    for line in log_lines(path):
        m = re.search(r"the game's difficulty reads (\d+)", line)
        if m:
            now = int(m.group(1))
        elif ("the second level (" in line or "the play begins" in line) and now is not None:
            played = now
    return played if played is not None and played < len(DIFFICULTIES) else None
