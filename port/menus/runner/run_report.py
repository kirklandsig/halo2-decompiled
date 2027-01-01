"""What a run's report says of the script: the runtime's steps, its levels, and how the run stopped.
Also what the program's log says: a request for the dashboard, and why no films were shown (said_in_run)."""
import json
import os
import re

from films import NO_FILMS
from runner.gamepads import PADS

# The runtime uses these phrases when a falling tick count marks another level or a return to the state the game
# saves at the level's start, as after an opening scene. A return to a later checkpoint has its own message.
RUNTIME_LEVEL_COUNT = "the last level's end not seen"
RUNTIME_LEVEL_RESTORED = "a state saved at the level's start restored"
# How the runtime counted a level, for the report's line on the level mark.
LEVEL_COUNTED = {"tick back": "by its tick count gone back, the last level's end not seen",
                 "restored": "by its tick count gone back to the state saved at its start",
                 "seen": "when it saw the time globals set up"}
RUNTIME_LEVEL_RE = re.compile(r"^(?P<own>[\d.]+) s: level (?P<level>\d+) began \((?P<how>.*)\) "
                              r"\(at (?P<run>[\d.]+) s of the run\)$")
PAD_PREFIX_RE = re.compile(r"^pad (?P<n>[1-4]): (?P<what>.*)$")     # a step of another gamepad in the runtime's log


def runtime_levels(report):
    """Return [run second, level number, how] for each level start with a run time in the report.
    HOW is 'tick back' when the runtime missed the previous level's end, 'restored' when the level began again from the
    state saved at its start, 'seen' otherwise."""
    out = []
    for p in report.get("summary", {}).get("gamepad", []):
        m = RUNTIME_LEVEL_RE.match(p.get("what", "")) if "line" not in p else None
        if m:
            out.append([float(m.group("run")), int(m.group("level")),
                        "tick back" if RUNTIME_LEVEL_COUNT in m.group("how") else
                        "restored" if RUNTIME_LEVEL_RESTORED in m.group("how") else "seen"])
    return out


def mark_made(report):
    """The first mark with a run time in port/play's report, as {line, run second, level, tick}, or None."""
    for p in report.get("summary", {}).get("gamepad", []):
        if "line" in p and report_pad(p)[1] == "mark" and p.get("run second") is not None:
            return {"line": p["line"], "run second": p["run second"], "level": p.get("level"),
                    "tick": p.get("tick")}
    return None


def level_mark_words(runtime, mark, after):
    """Describe when the runtime made the level mark and how it counted that level.
    AFTER counts the script's presses and taps after the mark."""
    if not mark:
        return "on the runtime's own level mark, which was not made (%d steps after it; the runtime's level " \
               "starts: %s)" % (after, ", ".join("%.1f s: level %d" % (at, n) for at, n, _ in runtime) or "none")
    text = "on the runtime's own level mark (line %d), made at %.1f s of the run" % (mark["line"], mark["run second"])
    if mark.get("level") is not None:
        text += " at level %d's tick %s" % (mark["level"], mark.get("tick"))
        how = next((h for at, n, h in runtime if n == mark["level"]), None)
        if how:
            text += " (the runtime counted that level %s)" % LEVEL_COUNTED[how]
    return text


def reads_of_presses(pad, reads):
    """Match each press in PAD to its first unclaimed read on the same gamepad and button, or None.
    The clocks can disagree. Start each press's window up to half a second early, capped at a quarter
    of the gap since the previous press of that button. End it where the next such window starts."""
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
DOWN_WHAT_RE = re.compile(r"\S+ down(?: \d+\.\d+)?")


def split_pad(what):
    """Return (gamepad index, text without the prefix). 'pad 2: a-button down' gives (1, 'a-button down').
    A step without a prefix belongs to gamepad index 0."""
    m = PAD_PREFIX_RE.match(what or "")
    if m:
        return int(m.group("n")) - 1, m.group("what")
    return 0, what or ""


def report_pad(p):
    """Return (gamepad index, step text) for either report format.
    The pad number (1 to 4) can appear in a 'pad N: ' prefix or a separate 'pad' field.
    Strip the prefix and use indices 0 to 3 to match the game's button reads."""
    pad, bare = split_pad(p.get("what", ""))
    n = p.get("pad")
    if not pad and isinstance(n, int) and not isinstance(n, bool) and 1 <= n <= PADS:
        pad = n - 1
    return pad, bare


def press_button(p):
    """Return the button name from the 'button' field or the first word after the pad prefix."""
    if p.get("button"):
        return p["button"]
    return (report_pad(p)[1].split() or [""])[0]


def normalized_line_map(line_map):
    """Return script line mappings with integer keys. JSON turns the live map's keys into strings."""
    return {int(line): original for line, original in (line_map or {}).items()}


def pad_presses(report, line_map=None):
    """Return button downs and taps with their script line, gamepad index (0 to 3) and button name.
    LINE_MAP maps lines in the followed copy to original script lines, or None for the runner's own moves.
    Keep the pad prefix in the displayed step for pads 2 to 4."""
    line_map = normalized_line_map(line_map)
    out = []
    for p in report.get("summary", {}).get("gamepad", []):
        if "line" not in p:
            continue
        pad, bare = report_pad(p)
        prefix = "pad %d: " % (pad + 1) if pad else ""
        m = TAP_WHAT_RE.match(bare)
        if m:
            p = dict(p, what="%s%s tap" % (prefix, m.group(1)))
        elif not DOWN_WHAT_RE.fullmatch(bare):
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
    """Group tap release times in run seconds by (script line, button).
    The runtime releases a tap once the game reads it. Its release confirms a tap
    even when the entire press falls between two polls."""
    line_map = normalized_line_map(line_map)
    out = {}
    for p in report.get("summary", {}).get("gamepad", []):
        m = TAP_UP_RE.match(report_pad(p)[1])
        if m and "line" in p and p.get("run second") is not None:
            out.setdefault((line_map.get(p["line"], p["line"]), m.group(1)), []).append(p["run second"])
    return out


# How the report describes an interrupt or a time limit, even if the script had steps left.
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
# the program ends with status 0)
DASHBOARD_RE = re.compile(r"port runtime: the game asked for the dashboard \(reason (?P<reason>\d+)[^)]*\): "
                          r"its (?P<page>[^;]+?) page")
NO_FILMS_RE = re.compile(re.escape(NO_FILMS) + r"(?P<why>.+)")


def said_in_run(run_dir, line, since=None):
    """Return the first match of the pattern LINE in the selected log, or None.
    Read link.py's run.log, which port/play copies beside its report, or else port/winplay's stderr.txt.
    run.log includes the end of both standard output and standard error, up to 20,000 bytes each.
    A log that was not written since SINCE does not count."""
    path = next((p for p in (os.path.join(run_dir, n) for n in ("run.log", "stderr.txt")) if written_since(p, since)),
                None)
    if path is None:
        return None
    with open(path, encoding="latin-1") as f:
        return line.search(f.read())


def dashboard_ask(run_dir, since=None):
    """The dashboard the game asked for in the run ({reason, page}), or None."""
    m = said_in_run(run_dir, DASHBOARD_RE, since)
    return {"reason": int(m.group("reason")), "page": m.group("page")} if m else None


def why_no_films(run_dir, since=None):
    """Why the program showed none of the game's films, in its own words, or None where it said nothing of the kind."""
    m = said_in_run(run_dir, NO_FILMS_RE, since)
    return m.group("why").strip() if m else None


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
