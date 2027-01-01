"""Read the files that link.py and the driver leave after a run.
Start with summarize for the run's progress, stop and gamepad steps. held_frames estimates how many frames
each matched press lasts. The log readers at the end check for port failures and report the driver's progress."""
import os
import re

from harness import ROOT
from harness.script_copy import DIFFICULTIES

MAX_MAIN_STACK_FRAMES = 16
PACE_WINDOW = 20.0          # seconds before and after a press
PLACE_RE = re.compile(r"^(?P<function>.+?)\+0x(?P<offset>[0-9a-f]+)(?: \((?P<source>[^()]*)\))?$")
# The runtime logs the script time and line, sometimes the read number or the tick and level.
# Pads other than the first carry a number. link.py adds the run time when it has one.
PAD_RE = re.compile(r"^(?P<script_time>[\d.]+) s \(line (?P<line>\d+)"
                    r"(?:, read (?P<read>\d+)(?:, [^)]*)?|, tick (?P<tick>-?\d+) of level (?P<level>\d+)"
                    r"|, level (?P<level_at>\d+), its tick (?P<tick_at>-?\d+))?\): "
                    r"(?:pad (?P<pad>[1-4]): )?(?P<what>.*?)"
                    r"(?: \(at (?P<run_time>[\d.]+) s of the run\))?$")
STICK_RE = re.compile(r"^(?P<stick>left|right) stick (?P<x>-?[\d.]+) (?P<y>-?[\d.]+)$")
SAMPLER_RE = re.compile(r"(\d+) samples every ([\d.]+) s \([^)]*\), the run stopped (\d+) times to read them"
                        r"(?: \(([\d.]+) s in all, half of the stops under (\d+) ms, the longest (\d+) ms\))?")
# port/online's line on the run's standard error when the game's port cannot be bound. The harness marks the run
# as failed even if the port later becomes available. link.py keeps that output's last part in run.log, and all of a
# longer one in run-stderr.txt
BIND_FAILURE = "port online: ERROR: cannot bind the game's port"
# the driver's log's milestones
MILESTONES = ("the second level (", "the held lines", "inside volume 5", "the play begins", ": goal ", "set back",
              "saving and quitting", "the save goes on", "no way to volume", "standing on the ramp", "to the door from",
              "did not load", "failed at")


# ---- link.py's files


def read_lines(path):
    """Read a run file, replacing invalid characters. Return no lines for a missing file."""
    if not os.path.exists(path):
        return []
    with open(path, errors="replace") as f:
        return f.read().splitlines()


def read_tsv(path):
    """A table's rows, each a dict by the first line's names; [] where there is no such file."""
    lines = read_lines(path)
    names = lines[0].split("\t") if lines else []
    return [dict(zip(names, line.split("\t"))) for line in lines[1:] if line]


def read_run_txt(path):
    """run.txt as (its summary line, its rows: a kind, then fields)."""
    lines = read_lines(path)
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


def summarize(tag_dir, letters, script_steps=()):
    """What a run reached and where it stopped, from link.py's files in the supplied folder."""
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
    """The last progress row's seconds and available counts, and when the final frame count first appeared."""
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
    """Return the stop recorded in run.txt. At the time limit add main thread details if available.
    Fall back to the ended row or the summary line if there is no detailed stop.
    A "frame" row with a number is a caller on the stack. The one without a number tells of the kept picture."""
    stop, chain, threads, ended = {}, [], [], None
    for kind, *r in rows:
        if kind == "ended" and r:
            ended = {"kind": r[0], "words": r[1] if len(r) > 1 else ""}
        elif kind == "signal" and len(r) >= 3:
            signal, at, what, *_ = r
            stop = {"signal": int(signal) if signal.isdigit() else signal, "at": place(at), "what": what}
        elif kind == "missing" and len(r) >= 4:
            group, name, _, caller, *_ = r
            stop = {"missing": name, "group": group, "called from": place(caller)}
        elif kind == "frame" and len(r) >= 2:
            number, at, *_ = r
            if number.isdigit():
                chain.append(place(at))
        elif kind == "thread" and len(r) >= 2:
            thread, doing, stack, *_ = (*r, "")
            threads.append({"thread": thread, "doing": doing, "stack": stack})
    if stop.get("what") == "the time limit":
        stop["time limit"] = True
        main = next((t for t in threads if "(main)" in t["thread"]), None)
        if main:
            stop["main thread"] = main["doing"]
            stop["main stack"] = [place(x) for x in main["stack"].split(" <- ") if x][:MAX_MAIN_STACK_FRAMES]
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
    """Return the gamepad messages logged by the runtime, including waits. Add the script comment for each
    recognized line number when supplied. Keep unrecognized entries as text."""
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
    """Return the file trace by drive, including failed opens. Replace map names on d: with letters."""
    names = {"opens": "opens", "failed": "failed opens", "writes": "opens for writing",
             "first failure": "first failure", "kind": "kind"}
    return [dict({k: r.get(column, "") for k, column in names.items()}, drive=r.get("drive", ""),
                 path=letters.path_of(r.get("path in the drive's folder", ""), r.get("drive", "")))
            for r in read_tsv(os.path.join(tag_dir, "files.tsv"))]


# ---- the pace


def frame_instants(progress):
    """Use the first count as a baseline. For each later frame, use the time in seconds of the first
    progress row whose count reaches it. Ignore decreases."""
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
    """Read the sampler's stops from the summary line. Durations are in seconds. The share is a percentage
    of the supplied seconds, or None if missing or zero. Return None if the line gives no stop durations."""
    m = SAMPLER_RE.search(note)
    if not m or m.group(4) is None:
        return None
    total = float(m.group(4))
    return {"samples": int(m.group(1)), "stops": int(m.group(3)), "seconds": total, "middle": int(m.group(5)) / 1000.0,
            "longest": int(m.group(6)) / 1000.0, "share": round(100.0 * total / seconds, 1) if seconds else None}


def stick_at_center(match):
    """Return True when both coordinates of a logged stick position are zero."""
    return float(match.group("x")) == 0 and float(match.group("y")) == 0


def pressed(what):
    """Return (press name, function that recognizes its release), or None.
    A button comes up on its own up step. A stick returns to center when both coordinates are zero."""
    if what.endswith(" down"):
        button = what[:-len(" down")]
        return button, lambda later: later == button + " up"
    m = STICK_RE.match(what)
    if not m or stick_at_center(m):
        return None

    def centered(later):
        n = STICK_RE.match(later)
        return bool(n) and n.group("stick") == m.group("stick") and stick_at_center(n)
    return m.group(0), centered


def held_frames(pad, progress, around=PACE_WINDOW):
    """Count frames from each timed press to the next matching release on any pad.
    This estimates how many reads saw the press.
    Include around seconds on either side when measuring the upper median and longest gaps between frames
    and the shortest sum of two consecutive gaps."""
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
                    "frames": sum(1 for t in instants if since < t <= until),
                    "median gap": sorted(gaps)[len(gaps) // 2] if gaps else None,
                    "longest gap": max(gaps, default=None),
                    "shortest two": min((a + b for a, b in zip(gaps, gaps[1:])), default=None),
                    "note": p.get("note", "")})
        # Keep the usual report.json rows unchanged. Only a different window needs recording.
        if around != PACE_WINDOW:
            out[-1]["around"] = around
    return out


# ---- the logs: port/online's bind failure, and what the driver wrote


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
    """Read the driver log, returning no lines on any I/O error.
    Decoding errors propagate here. read_lines replaces invalid characters in the run files."""
    try:
        with open(path) as f:
            return f.read().splitlines()
    except OSError:
        return []


def driver_lines(path):
    """The driver's log's milestones, for the report."""
    return [line.replace("drive: ", "", 1) for line in log_lines(path) if any(words in line for words in MILESTONES)]


def played_difficulty(path):
    """Last difficulty read before the final "the second level (" or "the play begins" marker. A menu reading
    can count. Return None for a missing marker or a missing or out-of-range reading."""
    now = played = None
    for line in log_lines(path):
        m = re.search(r"the game's difficulty reads (\d+)", line)
        if m:
            now = int(m.group(1))
        elif ("the second level (" in line or "the play begins" in line) and now is not None:
            played = now
    return played if played is not None and played < len(DIFFICULTIES) else None
