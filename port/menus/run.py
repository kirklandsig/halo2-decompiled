#!/usr/bin/env python3
"""port/menus/run.py: play every menu path of the native port and table it.

Runs each gamepad script of port/menus/scripts through lane 3's harness,
port/play/run.py (called, never copied), on the user's own copy of the
game's data, with link.py's sampler reading the window manager's screens
while the run goes. For each script it writes a table under build/menus/:
each press with the run second it reached the game, the screen on top
before and after it (by the screen id and class name the game source
gives), whether that is the screen the script line names, and the newest
frame kept before the next press as a checksum and counts only; then the
screens reached in order, the furthest frame and second, and where the run
stopped.

    python3 port/menus/run.py                      # every script, one after another
    python3 port/menus/run.py settings online      # some of them
    python3 port/menus/run.py settings --look      # keep PNG copies to look at
    python3 port/menus/run.py --dry-run            # the commands only
    python3 port/menus/run.py --table-only settings  # the table again from the last run
    python3 port/menus/run.py --clean              # delete frames and scratch roots

A script may carry its own run settings on a comment line that starts
with '# menus:' (port/play/run.py options: --seconds, --tag, --env,
--link-arg, --graphics, --port-opt, --sample, --every). Frames are kept
only as numbers: once a table is written the run's frame folder is deleted
unless --look asks to keep it (delete it with --clean). Python 3, standard
library only; paths are taken from this file's place.
"""

import argparse
import glob
import importlib.util
import json
import os
import re
import shlex
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SCRIPTS = os.path.join(HERE, "scripts")
PLAY_RUN = os.path.join(ROOT, "port", "play", "run.py")
PLAY_OUT = os.path.join(ROOT, "build", "play")
MENUS_OUT = os.path.join(ROOT, "build", "menus")
SRC = os.path.join(ROOT, "src")

# The window manager (g_54d598, include/unknown_234c64.h; its size and two
# field offsets are checked there): the 'current' screen pointer of each
# window, by channel and index as function_148262 maps them, and the
# screen's id (c_class_1473c9::screen_id, +0x70). Channels from the top
# down, as c_widget::function_22ef1b lists the windows over a screen.
WINDOWS = [("0", 0x40c), ("1.4", 0x3d4), ("1.0", 0x2f4), ("2", 0x618), ("3.4", 0x2bc), ("3.0", 0x1dc),
           ("4", 0x450), ("5.4", 0x19c), ("5.0", 0x9c), ("other", 0x34)]
SCREEN_ID = 0x70
# a dialog's id (c_dialog_screen::dialog_id, +0x610, checked in
# src/window_manager_events.cpp); dialogs open in channels 1 and 3
DIALOG_ID = 0x610
DIALOG_WINDOWS = [("1.4", 0x3d4), ("3.4", 0x2bc)]
DIALOG_SCREENS = (7, 8, 0xf0)
MANAGER = "g_54d598"

# the run settings a script's '# menus:' line may give
SCRIPT_OPTIONS = {"--seconds": 1, "--tag": 1, "--env": 1, "--link-arg": 1, "--graphics": 1,
                  "--port-opt": 1, "--sample": 1, "--every": 1}
DEFAULTS = {"seconds": 300.0, "tag": "menus", "sample": 2.0, "every": 3.0}

NOTE_RE = re.compile(r"\[(?P<id>0x[0-9a-fA-F]+|\d+|any)\]")

# The campaign's screens (lane 3's path): the guard stops a run as soon as
# one of them opens, so a d-pad move that lands on the main menu's campaign
# entry can never go on to the level select. Ids as the game source gives
# them (main_menu_list_choose_campaign loads function_230616's screen, 0xda).
GUARD_SCREENS = {0xda: "campaign options", 0xd1: "campaign options", 0xb: "level select", 0xc: "difficulty"}


def load_play_run(path=PLAY_RUN):
    """Lane 3's run.py as a module (its script reader and frame counts)."""
    spec = importlib.util.spec_from_file_location("port_play_run", path)
    module = importlib.util.module_from_spec(spec)
    sys.dont_write_bytecode = True
    spec.loader.exec_module(module)
    return module


# ---------------------------------------------------------------- scripts

def script_settings(path):
    """A script's own run settings: (dict of option -> list of values,
    problems). The line is '# menus: OPTION VALUE ...'."""
    found, problems = {}, []
    with open(path) as f:
        for number, raw in enumerate(f, 1):
            text = raw.strip()
            if not text.startswith("# menus:"):
                continue
            try:
                words = shlex.split(text[len("# menus:"):])
            except ValueError as e:
                problems.append((number, "the settings line does not read: %s" % e))
                continue
            i = 0
            while i < len(words):
                word = words[i]
                name, eq, value = word.partition("=")
                if name not in SCRIPT_OPTIONS:
                    problems.append((number, "a setting this runner does not pass on: %s" % name))
                    i += 1
                    if not eq and i < len(words) and not words[i].startswith("--"):
                        i += 1  # its value
                    continue
                if not eq:
                    if i + 1 >= len(words):
                        problems.append((number, "%s needs a value" % name))
                        break
                    value = words[i + 1]
                    i += 1
                found.setdefault(name, []).append(value)
                i += 1
    return found, problems


def expected_screen(note):
    """The screen id a step's comment names in brackets: a number, 'any',
    or None when the comment names none."""
    m = NOTE_RE.search(note or "")
    if not m:
        return None
    if m.group("id") == "any":
        return "any"
    return int(m.group("id"), 0)


def check_script(play, path):
    """Everything wrong with a script: the runtime's format (lane 3's
    reader), a first comment line, a comment with a screen id on every
    step, time order, and the settings line."""
    steps, problems = play.read_script(path)
    problems = list(problems)
    with open(path) as f:
        first = f.readline()
    if not first.startswith("#"):
        problems.append((1, "the first line is not a comment saying what the script is for"))
    last = -1.0
    for s in steps:
        if not s["note"]:
            problems.append((s["line"], "a step with no comment naming its screen"))
        elif expected_screen(s["note"]) is None:
            problems.append((s["line"], "a step whose comment gives no screen id in brackets"))
        if s["time"] < last:
            problems.append((s["line"], "a step before the step above it"))
        last = s["time"]
    presses = [s for s in steps if s["action"] == "press"]
    if not presses or presses[0]["words"][0] != "start-button":
        problems.append((0, "the first press is not start (lane 3's presses to the main menu)"))
    _, sp = script_settings(path)
    problems += sp
    return steps, problems


DPAD_PRESS_RE = re.compile(r"^(\s*\S+\s+press\s+dpad-\w+\s+)([0-9.]+)")


def dpad_hold_copy(path, hold, out_dir):
    """A copy of the script in OUT_DIR, line for line, with each d-pad
    press's hold set to HOLD (the right hold depends on the machine's menu
    speed: a press must be read on one or two frames, README)."""
    os.makedirs(out_dir, exist_ok=True)
    copy = os.path.join(out_dir, os.path.basename(path))
    with open(path) as f:
        lines = f.readlines()
    with open(copy, "w") as f:
        for line in lines:
            f.write(DPAD_PRESS_RE.sub(lambda m: m.group(1) + ("%g" % hold).ljust(len(m.group(2))), line))
    return os.path.abspath(copy)


def script_paths(names):
    if not names:
        return sorted(glob.glob(os.path.join(SCRIPTS, "*.txt")))
    out = []
    for n in names:
        for cand in (n, os.path.join(SCRIPTS, n), os.path.join(SCRIPTS, n + ".txt")):
            if os.path.isfile(cand):
                out.append(os.path.abspath(cand))
                break
        else:
            raise SystemExit("menus/run.py: no script %r in port/menus/scripts" % n)
    return out


# ---------------------------------------------------------------- screens

SCREEN_RE = re.compile(r"(\w+)::\1\s*\([^)]*\)\s*:\s*(?:c_class_1473c9|c_screen_with_menu|c_dialog_screen)\s*\(\s*"
                       r"(0x[0-9a-fA-F]+|\d+)\s*,", re.S)
SCREEN_NEW_RE = re.compile(r"new\s+(\w+)\s*\(\s*parameters->a\s*,\s*parameters->b\s*,\s*parameters->user_flags\s*,"
                           r"\s*(0x[0-9a-fA-F]+|\d+)\s*[,)]")


def screen_names(src=SRC):
    """Screen id -> the game source's class names for it: each screen's
    constructor passes its id to the screen base, or its load procedure
    passes the id to the constructor."""
    names = {}
    for path in sorted(glob.glob(os.path.join(src, "*.cpp"))):
        with open(path, errors="replace") as f:
            text = f.read()
        for rx in (SCREEN_RE, SCREEN_NEW_RE):
            for m in rx.finditer(text):
                names.setdefault(int(m.group(2), 0), set()).add(m.group(1))
    return dict((k, "/".join(sorted(v))) for k, v in names.items())


def watch_specs():
    """link.py --watch specs: each window's screen id, then the two dialog
    windows' dialog id."""
    specs = ["%s+0x%x->0x%x" % (MANAGER, off, SCREEN_ID) for _, off in WINDOWS]
    specs += ["%s+0x%x->0x%x" % (MANAGER, off, DIALOG_ID) for _, off in DIALOG_WINDOWS]
    return specs


def read_watch(path):
    """watch.tsv: [(seconds, {window: screen id}, {window: dialog id})]."""
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    if not lines:
        return rows
    head = lines[0].split("\t")
    specs = watch_specs()
    col = dict((spec, head.index(spec)) for spec in specs if spec in head)
    for line in lines[1:]:
        parts = line.split("\t")
        try:
            seconds = float(parts[0])
        except (ValueError, IndexError):
            continue

        def value(spec):
            i = col.get(spec)
            if i is None or i >= len(parts) or not parts[i]:
                return None
            return int(parts[i], 16)
        screens = {}
        for (window, off) in WINDOWS:
            v = value("%s+0x%x->0x%x" % (MANAGER, off, SCREEN_ID))
            if v is not None:
                screens[window] = v
        dialogs = {}
        for (window, off) in DIALOG_WINDOWS:
            v = value("%s+0x%x->0x%x" % (MANAGER, off, DIALOG_ID))
            if v is not None and screens.get(window) in DIALOG_SCREENS:
                dialogs[window] = v
        rows.append((seconds, screens, dialogs))
    return rows


def describe(screens, dialogs, names):
    """A watch row in words: each window's screen from the top down."""
    parts = []
    for window, _ in WINDOWS:
        if window in screens:
            sid = screens[window]
            text = "%s %s (0x%x)" % (window, names.get(sid, "screen"), sid)
            if window in dialogs:
                text += " dialog 0x%x" % dialogs[window]
            parts.append(text)
    return "; ".join(parts) or "no screen"


def top_screen(screens):
    for window, _ in WINDOWS:
        if window in screens:
            return screens[window]
    return None


def state_at(watch, second):
    """The newest watch row at or before SECOND (None before the first)."""
    found = None
    for row in watch:
        if row[0] <= second:
            found = row
        else:
            break
    return found


# ---------------------------------------------------------------- tables

def press_rows(report, watch, names, steps):
    """One row per press: what was on top when it came and before the next
    press, whether that is the screen the script names, and the newest kept
    frame before the next press (numbers only)."""
    notes = dict((s["line"], s["note"]) for s in steps)
    pad = [p for p in report.get("summary", {}).get("gamepad", [])
           if "line" in p and p.get("what", "").endswith(" down")]
    if not pad and not report.get("frames"):
        # no run report (the guard stopped the run): the script's own times,
        # which count from the game's input start-up, a second or two after
        # the guard's clock starts
        last = watch[-1][0] if watch else 0.0
        pad = [{"line": s["line"], "run second": s["time"], "what": "%s down (script time)" % s["words"][0],
                "note": s["note"]} for s in steps
               if s["action"] == "press" and s["words"] and s["time"] <= last]
    frames = sorted(report.get("frames", []), key=lambda f: f["second"])
    reached = report.get("summary", {}).get("reached", {})
    end = reached.get("seconds") or (watch[-1][0] if watch else 0.0)
    rows = []
    for i, p in enumerate(pad):
        at = p.get("run second")
        nxt = next((q.get("run second") for q in pad[i + 1:] if q.get("run second") is not None), None)
        until = nxt if nxt is not None else end
        before = state_at(watch, at) if at is not None else None
        after = state_at(watch, until - 0.01) if until is not None else None
        expect = expected_screen(notes.get(p["line"], p.get("note", "")))
        top = top_screen(before[1]) if before else None
        if expect is None or expect == "any":
            verdict = "-"
        elif before is None:
            verdict = "no screen read"
        else:
            verdict = "yes" if top == expect else "no"
        frame = None
        if at is not None:
            for fr in frames:
                if fr["second"] < until:
                    frame = fr
        rows.append({"line": p["line"], "script second": p.get("script second"), "run second": at,
                     "step": p["what"], "note": notes.get(p["line"], p.get("note", "")),
                     "expected": expect, "screen before": describe(before[1], before[2], names)
                     if before else "not read yet", "top before": top, "as expected": verdict,
                     "screen after": describe(after[1], after[2], names) if after else "not read yet",
                     "top after": top_screen(after[1]) if after else None,
                     "frame": None if frame is None else dict((k, frame[k]) for k in (
                         "number", "second", "lit", "pixels", "colours", "crc") if k in frame)})
    return rows


def screens_in_order(watch, names):
    """The run's screens in the order they came: each change of the
    windows' screens, with its second."""
    out, prev = [], None
    for seconds, screens, dialogs in watch:
        text = describe(screens, dialogs, names)
        if text != prev:
            out.append({"second": seconds, "screens": text, "top": top_screen(screens)})
            prev = text
    return out


def stop_words(report):
    s = report.get("summary", {}).get("stop", {})
    if s.get("time limit"):
        return "still going at the time limit (main thread: %s)" % s.get("main thread", "?")
    if "signal" in s:
        chain = " <- ".join(p.get("text", "") for p in s.get("chain", [])[:6])
        return "signal %s at %s: %s%s" % (s["signal"], s.get("at", {}).get("text", "?"), s.get("what", ""),
                                          (" (chain: %s)" % chain) if chain else "")
    if "missing" in s:
        return "a missing function, %s (%s), called from %s" % (s["missing"], s.get("group", ""),
                                                                s.get("called from", {}).get("text", "?"))
    return s.get("text", "no stop recorded")


def table_text(name, settings, rows, order, report):
    reached = report.get("summary", {}).get("reached", {})
    lines = ["port/menus path: %s" % name, ""]
    lines.append("settings: %s" % settings)
    lines.append("reached: %s frames presented (the last at %.1f s of the run), run read until %.1f s" % (
        reached.get("frames", "?"), reached.get("frames_last_changed") or 0, reached.get("seconds") or 0))
    lines.append("stopped: %s" % stop_words(report))
    lines.append("")
    lines.append("presses (line, run second, step, expected screen, on top then, as expected; "
                 "on top before the next press; the newest kept frame then: number, second, pixels not "
                 "black, colours, checksum):")
    for r in rows:
        exp = r["expected"]
        exp = exp if exp in (None, "any") else "0x%x" % exp
        fr = r["frame"]
        lines.append("  line %-3s %7s  %-24s expected %-5s %-3s | before: %s" % (
            r["line"], "%.1f s" % r["run second"] if r["run second"] is not None else "?", r["step"], exp,
            r["as expected"], r["screen before"]))
        lines.append("  %-47s after: %s" % ("", r["screen after"]))
        if fr:
            lines.append("  %-47s frame %d at %.1f s, %d of %d lit, %d colours, %s" % (
                "", fr["number"], fr["second"], fr["lit"], fr["pixels"], fr["colours"], fr["crc"]))
        lines.append("  %-47s (%s)" % ("", r["note"]))
    lines.append("")
    lines.append("screens in order (second: windows from the top down):")
    for o in order:
        lines.append("  %7.1f s  %s" % (o["second"], o["screens"]))
    return "\n".join(lines) + "\n"


def fresh(path, since):
    return os.path.exists(path) and (since is None or os.path.getmtime(path) >= since)


def write_table(name, run_dir, out_dir, steps, settings, names, since=None, guard=None, seen=()):
    """The path's table from port/play's run (its report and link.py's
    watch table, when written since SINCE), or, when the guard stopped the
    run, from the screens the guard read."""
    report = {}
    # a stopped run leaves no report of its own: any in the folder is older
    if not guard and fresh(os.path.join(run_dir, "report.json"), since):
        with open(os.path.join(run_dir, "report.json")) as f:
            report = json.load(f)
    watch = read_watch(os.path.join(run_dir, "watch.tsv")) \
        if not guard and fresh(os.path.join(run_dir, "watch.tsv"), since) else []
    if not watch and seen:
        watch = [(s, screens, {}) for s, screens in seen]
    if guard:
        report.setdefault("summary", {})["stop"] = {"text": "the guard stopped the run at %.1f s of the game: "
                                                    "%s (0x%x) opened" % (guard["second"], guard["what"],
                                                                         guard["screen"])}
    rows = press_rows(report, watch, names, steps)
    order = screens_in_order(watch, names)
    os.makedirs(out_dir, exist_ok=True)
    data = {"name": name, "settings": settings, "presses": rows, "screens": order,
            "reached": report.get("summary", {}).get("reached", {}), "stop": stop_words(report),
            "guard": guard, "seen": [[s, screens] for s, screens in seen] if guard else []}
    with open(os.path.join(out_dir, name + ".json"), "w") as f:
        json.dump(data, f, indent=1, sort_keys=True)
    with open(os.path.join(out_dir, name + ".tsv"), "w") as f:
        f.write("line\trun second\tstep\texpected\ttop before\tas expected\ttop after\tframe\tframe second\t"
                "lit\tcolours\tchecksum\tnote\n")
        for r in rows:
            fr = r["frame"] or {}
            f.write("\t".join(str(x) for x in (
                r["line"], "" if r["run second"] is None else "%.1f" % r["run second"], r["step"],
                "" if r["expected"] is None else (r["expected"] if r["expected"] == "any" else
                                                  "0x%x" % r["expected"]),
                "" if r["top before"] is None else "0x%x" % r["top before"], r["as expected"],
                "" if r["top after"] is None else "0x%x" % r["top after"], fr.get("number", ""),
                "" if "second" not in fr else "%.1f" % fr["second"], fr.get("lit", ""),
                fr.get("colours", ""), fr.get("crc", ""), r["note"])) + "\n")
    text = table_text(name, settings, rows, order, report)
    with open(os.path.join(out_dir, name + ".txt"), "w") as f:
        f.write(text)
    return data, text


def summary_text(results):
    lines = ["port/menus: every path", ""]
    for d in results:
        rows = d["presses"]
        good = sum(1 for r in rows if r["as expected"] == "yes")
        bad = [r for r in rows if r["as expected"] in ("no", "no screen read")]
        tops = []
        for o in d["screens"]:
            if o["top"] is not None and (not tops or tops[-1] != o["top"]):
                tops.append(o["top"])
        reached = d.get("reached", {})
        lines.append("%s: %d of %d presses on the screen named; tops in order: %s; frames %s, the last at "
                     "%.1f s; %s" % (d["name"], good, sum(1 for r in rows if r["as expected"] != "-"),
                                     " > ".join("0x%x" % t for t in tops) or "none",
                                     reached.get("frames", "?"), reached.get("frames_last_changed") or 0,
                                     d["stop"]))
        if d.get("guard"):
            lines.append("    the guard stopped it: %s (0x%x) opened at %.1f s" % (
                d["guard"]["what"], d["guard"]["screen"], d["guard"]["second"]))
        if bad:
            r = bad[0]
            lines.append("    first press off its screen: line %s (%s), on top %s" % (
                r["line"], r["note"], r["screen before"]))
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------- the guard

def symbol_address(image, name=MANAGER):
    """A global's address in the run image (nm; link.py writes a Microsoft
    name's '@' as '~~'), or None."""
    try:
        out = subprocess.run(["nm", image], capture_output=True, text=True, errors="replace").stdout
    except OSError:
        return None
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] in "BbDd" and re.match(r"^\??%s(?:$|[^\w])" % re.escape(name), parts[2]):
            return int(parts[0], 16)
    return None


def descendants(pid):
    """Every process below PID (from /proc's parent links)."""
    children = {}
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/stat" % entry) as f:
                stat = f.read()
            ppid = int(stat[stat.rindex(")") + 2:].split()[1])
        except (OSError, ValueError, IndexError):
            continue
        children.setdefault(ppid, []).append(int(entry))
    out, todo = [], [pid]
    while todo:
        for c in children.get(todo.pop(), []):
            out.append(c)
            todo.append(c)
    return out


def find_game(pid, image):
    real = os.path.realpath(image)
    for p in descendants(pid):
        try:
            if os.path.realpath("/proc/%d/exe" % p) == real:
                return p
        except OSError:
            continue
    return None


def read_screens(game, base):
    """Each window's screen id, read from the running game's memory, or
    None when the memory cannot be read."""
    try:
        mem = open("/proc/%d/mem" % game, "rb")
    except OSError:
        return None
    screens = {}
    try:
        for window, off in WINDOWS:
            mem.seek(base + off)
            raw = mem.read(4)
            ptr = int.from_bytes(raw, "little") if len(raw) == 4 else 0
            if ptr:
                mem.seek(ptr + SCREEN_ID)
                raw = mem.read(4)
                if len(raw) == 4:
                    screens[window] = int.from_bytes(raw, "little")
    except (OSError, ValueError, OverflowError):
        return None
    finally:
        mem.close()
    return screens


def guard_from_table(path):
    """The guard's stop and readings kept in a path's last table (None and
    no readings when the guard did not stop that run), so --table-only can
    write a stopped run's table again."""
    try:
        with open(path) as f:
            d = json.load(f)
    except (OSError, ValueError):
        return None, []
    guard = d.get("guard")
    if not guard:
        return None, []
    seen = [(s, dict(screens)) for s, screens in d.get("seen", [])]
    if not seen:
        # a table from before the readings were kept: back from its words
        for o in d.get("screens", []):
            seen.append((o["second"], dict((w, int(i, 16)) for w, i in
                                           re.findall(r"(\S+) \w+ \((0x[0-9a-f]+)\)", o["screens"]))))
    return guard, seen


def run_guarded(cmd, image, every=0.5):
    """Runs port/play/run.py and, while the game runs, reads its windows'
    screens every EVERY seconds; stops the run (port/play/run.py's own
    SIGTERM path, which stops link.py and the game and deletes the scratch
    root) when a campaign screen opens. Returns (status, the guard's stop
    or None, the screens it read when they changed: [(second, {window:
    screen id})])."""
    proc = subprocess.Popen(cmd, cwd=ROOT, stdout=subprocess.DEVNULL)
    game = base = started = None
    seen, stop = [], None
    try:
        while proc.poll() is None:
            time.sleep(every)
            if game is None or not os.path.exists("/proc/%d" % game):
                game = find_game(proc.pid, image)
                if game is None:
                    continue
                base = symbol_address(image)
                started = time.time()
            if base is None:
                continue
            screens = read_screens(game, base)
            if screens is None:
                continue
            if not seen or seen[-1][1] != screens:
                seen.append((round(time.time() - started, 1), screens))
            hit = sorted(s for s in screens.values() if s in GUARD_SCREENS)
            if hit:
                stop = {"second": round(time.time() - started, 1), "screen": hit[0],
                        "what": GUARD_SCREENS[hit[0]]}
                proc.send_signal(signal.SIGTERM)
                try:
                    proc.wait(120)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                break
    except KeyboardInterrupt:
        proc.send_signal(signal.SIGTERM)
        proc.wait()
        raise
    return proc.returncode, stop, seen


# ---------------------------------------------------------------- the runs

def play_command(args, path, name, own):
    seconds = float(own.get("--seconds", [args.seconds or DEFAULTS["seconds"]])[-1])
    tag = own.get("--tag", [args.tag or DEFAULTS["tag"]])[-1]
    sample = own.get("--sample", [args.sample or DEFAULTS["sample"]])[-1]
    every = own.get("--every", [args.every or DEFAULTS["every"]])[-1]
    cmd = [sys.executable, args.play, "--script", path, "--name", "menus-" + name, "--tag", tag,
           "--seconds", "%g" % seconds, "--no-trace", "--sample", str(sample), "--every", str(every)]
    for spec in watch_specs():
        cmd += ["--watch", spec]
    if args.look:
        cmd.append("--png")
    for opt in ("--graphics", "--port-opt"):
        if opt in own:
            cmd += [opt, own[opt][-1]]
    for opt in ("--env", "--link-arg"):
        for v in own.get(opt, []):
            cmd.append("%s=%s" % (opt, v))
    if args.data:
        cmd += ["--data", args.data]
    for v in args.play_arg:
        cmd.append(v)
    if args.out:
        cmd += ["--out", args.out]
    return cmd, {"seconds": seconds, "tag": tag, "sample": sample, "every": every,
                 "own": dict((k, v) for k, v in own.items())}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("scripts", nargs="*", help="script names in port/menus/scripts (default: every one)")
    ap.add_argument("--seconds", type=float, help="each run's time limit when its script gives none (300)")
    ap.add_argument("--tag", help="link.py's tag when the script gives none (menus)")
    ap.add_argument("--sample", type=float, help="link.py's sample interval in seconds (2)")
    ap.add_argument("--every", type=float, help="keep the newest frame every SECONDS (3)")
    ap.add_argument("--data", help="the data folder (default: port/play/run.py's, $HALO2_PORT_DRIVE_D)")
    ap.add_argument("--look", action="store_true", help="keep each run's frames with PNG copies to look at")
    ap.add_argument("--play-arg", action="append", default=[], help="any other port/play/run.py option")
    ap.add_argument("--no-guard", action="store_true", help="no live read of the screens (the guard stops a run "
                                                            "when a campaign screen opens)")
    ap.add_argument("--dpad-hold", type=float, help="play a copy of each script (under build/menus/scripts/) with "
                    "every d-pad press held SECONDS: about one to two of the machine's menu frames (README)")
    ap.add_argument("--check", action="store_true", help="check the scripts' format only")
    ap.add_argument("--dry-run", action="store_true", help="print each run's command; no run")
    ap.add_argument("--table-only", action="store_true", help="write the tables again from the last runs")
    ap.add_argument("--clean", action="store_true", help="delete the menu runs' frames and scratch roots")
    ap.add_argument("--play", default=PLAY_RUN, help=argparse.SUPPRESS)
    ap.add_argument("--out", default=None, help=argparse.SUPPRESS)
    ap.add_argument("--menus-out", default=MENUS_OUT, help=argparse.SUPPRESS)
    ap.add_argument("--port-out", default=os.path.join(ROOT, "build", "port"), help=argparse.SUPPRESS)
    ap.add_argument("--src", default=SRC, help=argparse.SUPPRESS)
    args = ap.parse_args(argv)

    play = load_play_run(args.play if os.path.basename(args.play) == "run.py" else PLAY_RUN)
    play_out = args.out or PLAY_OUT
    if args.clean:
        cmd = [sys.executable, args.play, "--clean"] + (["--out", args.out] if args.out else [])
        return subprocess.call(cmd, cwd=ROOT)
    paths = script_paths(args.scripts)
    bad = 0
    checked = []
    for path in paths:
        steps, problems = check_script(play, path)
        for line, why in problems:
            print("menus/run.py: %s: line %d: %s" % (os.path.relpath(path, ROOT), line, why))
        bad += len(problems)
        checked.append((path, steps))
    if bad:
        return 1
    if args.dpad_hold is not None:
        if not 0 < args.dpad_hold <= 6:
            print("menus/run.py: --dpad-hold takes 0 to 6 seconds (the scripts' d-pad presses come 12 s apart)")
            return 1
        held = []
        for path, _ in checked:
            copy = dpad_hold_copy(path, args.dpad_hold, os.path.join(args.menus_out, "scripts"))
            held.append((copy, check_script(play, copy)[0]))
        checked = held
    if args.check:
        print("menus/run.py: %d scripts read with no problem" % len(paths))
        return 0
    names = screen_names(args.src)
    results = []
    for path, steps in checked:
        name = os.path.splitext(os.path.basename(path))[0]
        own, _ = script_settings(path)
        cmd, settings = play_command(args, path, name, own)
        if args.dry_run:
            print(" ".join(shlex.quote(c) for c in cmd))
            continue
        run_dir = os.path.join(play_out, "menus-" + name)
        since, guard, seen = None, None, []
        if args.table_only:
            guard, seen = guard_from_table(os.path.join(args.menus_out, name + ".json"))
        else:
            print("menus/run.py: %s: %s" % (name, " ".join(shlex.quote(c) for c in cmd)), flush=True)
            since = time.time()
            image = os.path.join(args.port_out, settings["tag"], "image-run.elf")
            if args.no_guard:
                status = subprocess.call(cmd, cwd=ROOT, stdout=subprocess.DEVNULL)
            else:
                status, guard, seen = run_guarded(cmd, image)
            if guard:
                print("menus/run.py: %s: the guard stopped the run at %.1f s: %s (0x%x) opened" % (
                    name, guard["second"], guard["what"], guard["screen"]))
            elif status:
                print("menus/run.py: %s: port/play/run.py ended with status %d" % (name, status))
        if not fresh(os.path.join(run_dir, "report.json"), since) and not guard:
            print("menus/run.py: %s: no run report" % name)
            continue
        data, text = write_table(name, run_dir, args.menus_out, steps, settings, names, since, guard, seen)
        results.append(data)
        print(text, end="", flush=True)
        if not args.look and os.path.isdir(os.path.join(run_dir, "frames")):
            shutil.rmtree(os.path.join(run_dir, "frames"))
    if results and not args.dry_run:
        everything = {}
        sp = os.path.join(args.menus_out, "summary.json")
        if os.path.exists(sp):
            with open(sp) as f:
                everything = dict((d["name"], d) for d in json.load(f))
        for d in results:
            everything[d["name"]] = d
        ordered = [everything[k] for k in sorted(everything)]
        with open(sp, "w") as f:
            json.dump(ordered, f, indent=1, sort_keys=True)
        text = summary_text(ordered)
        with open(os.path.join(args.menus_out, "summary.txt"), "w") as f:
            f.write(text)
        print(text, end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
