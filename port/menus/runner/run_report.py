"""What a run's report says of the script: the runtime's steps, its levels, and how the run stopped."""
import json
import os
import re

from runner.gamepads import PADS

# The runtime counts the levels itself, also one whose end and next start both fall between two of its looks, as at
# every game's start from a lobby (it goes by the tick count gone back, and says so in these words)
RUNTIME_LEVEL_COUNT = "the last level's end not seen"
RUNTIME_LEVEL_RE = re.compile(r"^(?P<own>[\d.]+) s: level (?P<level>\d+) began \((?P<how>.*)\) "
                              r"\(at (?P<run>[\d.]+) s of the run\)$")
PAD_PREFIX_RE = re.compile(r"^pad (?P<n>[1-4]): (?P<what>.*)$")     # a step of another gamepad in the runtime's log


def runtime_levels(report):
    """The runtime's own level starts in port/play's report: [[run second, level, how]], HOW "seen" when the runtime saw
    the time globals set up after none ran, "tick back" when it counted the level by the tick count gone back (the last
    level's end not seen)."""
    out = []
    for p in report.get("summary", {}).get("gamepad", []):
        m = RUNTIME_LEVEL_RE.match(p.get("what", "")) if "line" not in p else None
        if m:
            out.append([float(m.group("run")), int(m.group("level")),
                        "tick back" if RUNTIME_LEVEL_COUNT in m.group("how") else "seen"])
    return out


def mark_made(report):
    """The runtime's making of the script's 'level mark' in port/play's report: {line, run second, level, tick}, or None
    when it was not made."""
    for p in report.get("summary", {}).get("gamepad", []):
        if "line" in p and report_pad(p)[1] == "mark" and p.get("run second") is not None:
            return {"line": p["line"], "run second": p["run second"], "level": p.get("level"),
                    "tick": p.get("tick")}
    return None


def level_mark_words(runtime, mark, after):
    """The table's line on a game-start script's steps in the game: when the runtime made the level mark and how it
    counted that level. AFTER is the count of steps after the mark."""
    if not mark:
        return "on the runtime's own level mark, which was not made (%d steps after it; the runtime's level " \
               "starts: %s)" % (after, ", ".join("%.1f s: level %d" % (at, n) for at, n, _ in runtime) or "none")
    text = "on the runtime's own level mark (line %d), made at %.1f s of the run" % (mark["line"], mark["run second"])
    if mark.get("level") is not None:
        text += " at level %d's tick %s" % (mark["level"], mark.get("tick"))
        how = next((h for at, n, h in runtime if n == mark["level"]), None)
        if how:
            text += " (the runtime counted that level %s)" % (
                "by its tick count gone back, the last level's end not seen" if how == "tick back"
                else "when it saw the time globals set up")
    return text


def reads_of_presses(pad, reads):
    """Each press's read: the first read of its button on its gamepad the game made at or after the press came and
    before the next press of the same button there. The two clocks are not quite one, so a read may seem to come a while
    before its press: half a second, but no more than a quarter of the time between two presses of the button (0.7 s at
    a short pace, where half a second would take one press's read for the next one's)."""
    claimed, out, starts, last = set(), [], [], {}
    for p in pad:
        at, key = p.get("run second"), (press_button(p), p.get("pad", 0))
        if at is None:
            starts.append(None)
            continue
        starts.append(at - min(0.5, max(0.0, at - last.get(key, -1e9)) / 4))
        last[key] = at
    for i, p in enumerate(pad):
        button, gamepad = press_button(p), p.get("pad", 0)
        at = p.get("run second")
        nxt = next((start for q, start in zip(pad[i + 1:], starts[i + 1:]) if press_button(q) == button
                    and q.get("pad", 0) == gamepad and start is not None), None)
        found = None
        if at is not None:
            for j, r in enumerate(reads):
                if (j in claimed or r["button"] != button or r.get("gamepad", 0) != gamepad
                        or r["second"] < starts[i]):
                    continue
                if nxt is not None and r["second"] >= nxt:
                    break
                found = j
                break
        if found is not None:
            claimed.add(found)
        out.append(reads[found] if found is not None else None)
    return out


TAP_WHAT_RE = re.compile(r"^(\S+) tap\b")


def split_pad(what):
    """A runtime step's text without its pad prefix ('pad 2: a-button down'), and the gamepad's index (0 to 3, as the
    game's input states count them): the first's when there is no prefix."""
    m = PAD_PREFIX_RE.match(what or "")
    if m:
        return int(m.group("n")) - 1, m.group("what")
    return 0, what or ""


def report_pad(p):
    """A run report's gamepad step: its gamepad's index (0 to 3) and its text without the pad. The runtime's 'pad N: '
    prefix stays in the text of a line the runner appended; a port/play reader that knows the pad word gives the step a
    'pad' of its own (1 to 4) and takes the prefix off. A step taken for the first pad's would claim the first pad's
    reads."""
    pad, bare = split_pad(p.get("what", ""))
    n = p.get("pad")
    if not pad and isinstance(n, int) and not isinstance(n, bool) and 1 <= n <= PADS:
        pad = n - 1
    return pad, bare


def press_button(p):
    """A press's button (its step's text without the pad prefix)."""
    if p.get("button"):
        return p["button"]
    return (report_pad(p)[1].split() or [""])[0]


def pad_presses(report, line_map=None):
    """The run report's gamepad steps that put a button down (a press's
    down, a tap), each with its script line, its gamepad (0 to 3) and its
    button: an appended line's number in the followed copy is LINE_MAP's
    ({copy line: script line}, or None for a move of the runner's own); a
    tap's step reads 'BUTTON tap', a step of
    another pad 'pad N: BUTTON ...' (or its own 'pad', report_pad), which
    the table's step names either way."""
    line_map = dict((int(k), v) for k, v in (line_map or {}).items())
    out = []
    for p in report.get("summary", {}).get("gamepad", []):
        if "line" not in p:
            continue
        pad, bare = report_pad(p)
        prefix = "pad %d: " % (pad + 1) if pad else ""
        m = TAP_WHAT_RE.match(bare)
        if m:
            p = dict(p, what="%s%s tap" % (prefix, m.group(1)))
        elif not bare.endswith(" down"):
            continue
        else:
            p = dict(p, what=prefix + bare)
        p = dict(p, pad=pad, button=(bare.split() or [""])[0])
        if p["line"] in line_map:
            p = dict(p, line=line_map[p["line"]])
        out.append(p)
    return out


TAP_UP_RE = re.compile(r"^(\S+) up \(read by the game\)$")


def tap_releases(report, line_map=None):
    """{(script line, button): [run seconds]} of the runtime's releases of taps ('BUTTON up (read by the game)', 'pad N:
    ...' for another pad; made once the game's read has seen the tap down): the evidence that the game read a tap the
    runner's poll did not see counted (a count of 1 lasts one frame; two reads under 10 ms apart end it before the next
    poll)."""
    line_map = dict((int(k), v) for k, v in (line_map or {}).items())
    out = {}
    for p in report.get("summary", {}).get("gamepad", []):
        m = TAP_UP_RE.match(report_pad(p)[1])
        if m and "line" in p and p.get("run second") is not None:
            out.setdefault((line_map.get(p["line"], p["line"]), m.group(1)), []).append(p["run second"])
    return out


# how a run that played its script to the end stops
STILL_GOING = "still going at the time limit"
STILL_ENDED = "still going when the runner ended it"


def stop_words(report):
    s = report.get("summary", {}).get("stop", {})
    if (s.get("ended") or {}).get("kind") == "interrupt":
        return STILL_ENDED
    if s.get("time limit"):
        return STILL_GOING + " (main thread: %s)" % s.get("main thread", "?")
    if "signal" in s:
        chain = " <- ".join(p.get("text", "") for p in s.get("chain", [])[:6])
        return "signal %s at %s: %s%s" % (s["signal"], s.get("at", {}).get("text", "?"), s.get("what", ""),
                                          (" (chain: %s)" % chain) if chain else "")
    if "missing" in s:
        return "a missing function, %s (%s), called from %s" % (s["missing"], s.get("group", ""),
                                                                s.get("called from", {}).get("text", "?"))
    return s.get("text", "no stop recorded")


def written_since(path, since):
    return os.path.exists(path) and (since is None or os.path.getmtime(path) >= since)


# the runtime's line when the game asks for the dashboard (port/runtime's port_XLaunchNewImage: the port has none, so
# the program ends with status 0), in the run's standard error (link.py's run.log, which port/play copies beside its
# report)
DASHBOARD_RE = re.compile(r"port runtime: the game asked for the dashboard \(reason (?P<reason>\d+)[^)]*\): "
                          r"its (?P<page>[^;]+?) page")


def dashboard_ask(run_dir, since=None):
    """The dashboard the game asked for in the run ({reason, page}), or None (no such line, or no run log written since
    SINCE). A Windows run's standard error is port/winplay's stderr.txt."""
    path = next((p for p in (os.path.join(run_dir, n) for n in ("run.log", "stderr.txt")) if written_since(p, since)),
                None)
    if path is None:
        return None
    with open(path, encoding="latin-1") as f:
        m = DASHBOARD_RE.search(f.read())
    return {"reason": int(m.group("reason")), "page": m.group("page")} if m else None


# port/play's own words for what it did, in its report's settings
PLAY_PREFERENCES = "cache_preferences"


def play_preferences(run_dir, since=None):
    """port/play's own words for what it did with the kept preferences file, from the run's report (None without a fresh
    one)."""
    path = os.path.join(run_dir, "report.json")
    if not written_since(path, since):
        return None
    try:
        with open(path) as f:
            return (json.load(f).get("settings") or {}).get(PLAY_PREFERENCES)
    except (OSError, ValueError):
        return None
