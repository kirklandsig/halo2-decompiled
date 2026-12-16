#!/usr/bin/env python3
"""port/window/demo.py: one command that builds the whole game with the
port's link (port/link.py) and runs it in the port's window: the window at
the largest whole scale that fits the display, the keyboard and mouse
plugged in as a gamepad with the default map, the sound off unless --sound
asks for it. For a person at a real display. Run from the
worktree root, with Python 3 and clang, and your own copy of the game's
data files:

    python3 port/window/demo.py --data /path/to/copy

--data names the folder that holds the game's own `maps` folder (the run's
d: drive, HALO2_PORT_DRIVE_D; the variable itself works too). Closing the
window, or Ctrl+C in the terminal, ends the run. The window can be resized
by its edges and switched to full screen with F11 or Alt+Enter
(--fullscreen starts it so); the picture keeps its shape with black bars.
The first start compiles the game (some minutes); later starts reuse the
objects.

The ways out. The link runs in a session of its own, so the terminal's
Ctrl+C reaches this script alone, which hands it on the way the link
takes it: port/link.py since lane 7's round 322 starts the game with the
interrupt ignored and ends the run itself at one, as at its time limit,
so the interrupt goes to the link (a second one ends the run at once);
with an older link it goes to the running game (which ends as it does
when the window is closed). Either way the link then writes its report
and deletes the run's fresh folder as after any run. While the game is
still being built, or at a further Ctrl+C, the link itself is stopped.
A hang-up or termination signal is treated the same. (demo.py reads which
way from the game's ignored signals.)

What it sets for the run, and nothing else of the port's switches:

    HALO2_PORT_WINDOW=1, HALO2_PORT_WINDOW_SCALE=auto (the largest whole
        scale whose window fits the display's free room; --scale N for
        another),
        HALO2_PORT_WINDOW_FULLSCREEN=1 with --fullscreen
    HALO2_PORT_WINDOW_COUNTS=100 (a line of counts every 100 frames, kept
        in the run's log: the frames a second since the line before and
        the window's own time a frame; the menus present two to three
        frames a second, so a short run still gets a line)
    HALO2_PORT_GRAPHICS=vulkan (--graphics software for the software path)
    HALO2_PORT_DRIVE_D (--data)
    with --sound: HALO2_PORT_SOUND_OUTPUT (auto: the sound server, then the
        kernel's sound library, on Windows the system's wave output; or one
        of them by name) and HALO2_PORT_SOUND_QUEUE_MS (--sound-queue; by
        default the largest queue the tree's sound takes, at most 2000 ms:
        the game hands its sound over in bursts while its frames are slow,
        and a smaller queue loses most of it; port/sound/README.md, "Host
        outputs: timing"); its wave file switch taken out (the file would
        take the sound's place)
    without --sound: the sound's switches taken out, so the sound stays off
    HALO2_PORT_XBE with --xbe (below; else the environment's passes through)
    a scripted gamepad and the frame file taken out of the environment:
        nothing presses buttons

and to the link, --stand-in g_484b38 (below; --no-stand-ins leaves it out).

A keyboard and mouse map of your own (HALO2_PORT_WINDOW_MAP or
HALO2_PORT_WINDOW_MAP_FILE, --map-file), the mouse's sensitivity
(HALO2_PORT_WINDOW_MOUSE, --mouse) and the picture's settings
(HALO2_PORT_WINDOW_FIT, HALO2_PORT_WINDOW_ASPECT,
HALO2_PORT_WINDOW_FULLSCREEN_KEY) pass through; without a map the default
one applies, which --controls prints. So do the sound's choice of library
and device (HALO2_PORT_SOUND_PULSE_LIBRARY, HALO2_PORT_SOUND_ALSA_LIBRARY,
HALO2_PORT_SOUND_ALSA_DEVICE, HALO2_PORT_SOUND_WINDOWS_LIBRARY), which
only count with --sound.

Never run it where the window must not appear: it opens a real window on
the display it finds. --driver dummy (or offscreen) is for a check with no
display: the window library then shows nothing anywhere, and the display's
variables are taken out of the run's environment.

The first campaign level needs two things the game source does not give
yet (port/link/README.md, "Where the run stops"): stop 8, the physics
solver's scratch block, which nothing in the source sets, is passed with
the link's stand-in for it (--stand-in g_484b38, added while the tree's
port/link/stand_ins.cpp offers it; --no-stand-ins leaves it out); and
stop 9, the physics library's start-up values, which port/library's
loader reads from your own copy of the game's executable: --xbe FILE
names it (HALO2_PORT_XBE), or the loader finds it as default.xbe at the
root of the data folder. Without them the menus play and the first
level's load ends at its first physics step: the window shows the load's
screen to its end, a fade to black, and goes away with the game.

After a run demo.py prints the window's own lines of the run's log, a
table of the frames its lines of counts tell (each line's frame: the
seconds since the window opened, the frames a second since the line
before, the pixels that are not black and a checksum of the colours, so
the load's screen, a black frame, a still picture and a moving one can be
told apart, and two runs compared, without a picture kept), the
first level's (the stand-in, the loader's word), the sound's with --sound,
and last how the run ended: the link's own note of it (port/link.py's
run.txt: a fault and where, a signal, the time limit, Ctrl+C, an exit
status) and what the run's log adds to it (stop 9 and --xbe after a memory
fault with no start-up values; the window's close; the time limit).

The graphics device hands each presented frame to the window itself
(port/graphics/graphics_target.c). In a tree whose device does not (no
call of port_window_present in port/graphics), there is nothing to show:
demo.py then refuses to run, and its dry run says so.
"""

import argparse
import os
import pathlib
import re
import signal
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "port" / "window"
TAG = "window-demo"

# the default map (window.c, port_window_default_map) for a person: what to
# press, the map's own pairs, and the gamepad's element they drive.
# test.py checks that these pairs are the default map's, all of them
CONTROLS = [
    ("W, A, S, D", ["-lefty:w", "-leftx:a", "+lefty:s", "+leftx:d"], "left stick (move)"),
    ("mouse", ["rightx:mousex", "righty:mousey"], "right stick (look)"),
    ("I, J, K, L", ["-righty:i", "-rightx:j", "+righty:k", "+rightx:l"], "right stick, by keys"),
    ("left mouse button", ["righttrigger:mouseleft"], "right trigger"),
    ("right mouse button", ["lefttrigger:mouseright"], "left trigger"),
    ("space, enter", ["a:space", "a:enter"], "A"),
    ("Q, backspace", ["b:q", "b:backspace"], "B"),
    ("E, R", ["x:e", "x:r"], "X"),
    ("1, mouse wheel", ["y:1", "y:wheelup", "y:wheeldown"], "Y"),
    ("G", ["rightshoulder:g"], "black"),
    ("F", ["leftshoulder:f"], "white"),
    ("left control, C", ["leftstick:lctrl", "leftstick:c"], "left stick pressed"),
    ("middle mouse button, Z", ["rightstick:mousemiddle", "rightstick:z"], "right stick pressed"),
    ("arrow keys", ["dpup:up", "dpdown:down", "dpleft:left", "dpright:right"], "the pad's four directions"),
    ("escape", ["start:escape"], "start"),
    ("tab", ["back:tab"], "back"),
]

# taken out of the run's environment: the sound's switches (the sound
# stays off unless --sound sets them again; its wave file always, since it
# would take the host output's place), a scripted gamepad (nothing else
# presses buttons), the frame file, and the window's own switches this
# script sets itself
REMOVED = ("HALO2_PORT_SOUND_WAV", "HALO2_PORT_SOUND_OUTPUT", "HALO2_PORT_SOUND_QUEUE_MS", "HALO2_PORT_GAMEPAD_SCRIPT",
           "HALO2_PORT_LINK_PAD", "HALO2_PORT_FRAME_FILE", "HALO2_PORT_FRAME_NUMBER", "HALO2_PORT_WINDOW",
           "HALO2_PORT_WINDOW_SCALE", "HALO2_PORT_WINDOW_DRIVER")
# the sound's host outputs (port/sound/output.c's table, and auto: the
# first of them that opens); pulse and alsa on Linux, windows in the
# Windows image
SOUND_OUTPUTS = ("auto", "pulse", "alsa", "windows")
# the sound's queue in milliseconds when the tree's own limits cannot be
# read (port/sound/host_output.c), and the most demo.py asks for by default
QUEUE_LIMITS = (10, 2000)
QUEUE_DEFAULT_MOST = 2000
# the window library's video drivers that show nothing anywhere
SILENT_DRIVERS = ("dummy", "offscreen")
DISPLAY_NAMES = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET")
# the window's own keys, after the gamepad's (they never reach the game)
WINDOW_KEYS = [
    ("F11, Alt+Enter", "full screen on and off (the window's own; drag the window's edges to resize it)"),
]

# the link's stand-ins for the game source's open questions on the way into
# the first campaign level (port/link/stand_ins.cpp, one block a name),
# passed with --stand-in while the tree's file offers them: the name and
# what it stands in for
STAND_INS = [("g_484b38", "stop 8, the physics solver's scratch block")]
STAND_INS_FILE = "port/link/stand_ins.cpp"
STAND_IN_RE = re.compile(r"^\s*#\s*if(?:def\s+|\s+defined\s*\(?\s*)PORT_LINK_STAND_IN_(\w+)", re.M)
# the physics library's start-up values: the loader in port/library reads
# them from the player's executable, named by HALO2_PORT_XBE or found at
# the root of the data folder under this name
XBE_NAME = "default.xbe"
XBE_SETTING = "HALO2_PORT_XBE"
# how a run ended, in the link's own words: the first line of its run.txt
# holds the run's notes with "; " between them, and one of them says it
# (port/link.py: a fault or a missing function, a signal, the time limit,
# Ctrl+C, an exit status)
RUN_END_RE = re.compile(r"^the run (?:stopped|ended|was interrupted|was still going)\b")
# a time limit's or an interrupt's note goes on with where the game was at
# that moment ("...: at the time limit it was in ...") or with "(stopped;
# run.log)": the words before that are kept
RUN_STILL_RE = re.compile(r"^the run was (?:still going|interrupted \(Ctrl\+C\)) after [\d.]+ s")
RUN_FAULT_RE = re.compile(r"^the run stopped at signal %d\b" % signal.SIGSEGV)
# the lines of a run's log that go with its end: the loader's when it did
# not find the start-up values (port/library), the window's when it was
# closed (window.c)
VALUES_NOT_FOUND = "start-up values were not found"
WINDOW_CLOSED = "port window: the window was closed"
# the window's lines of counts (window.c, port_window_counts): the totals
# with the frames a second since the line before, and the frame's own line
COUNTS_RE = re.compile(r"^port window: (\d+) frames shown \(([\d.]+) a second over the last (\d+)\)")
FRAME_RE = re.compile(r"^port window: frame (\d+), ([\d.]+) s after the window opened: (\d+) x (\d+), "
                      r"(\d+) of (\d+) pixels not black, checksum ([0-9a-f]{8})$")
# the most rows of the frames' table: the first and the last of a longer run
FRAME_ROWS_FIRST, FRAME_ROWS_LAST = 20, 40


def queue_limits(root):
    """the least and the most milliseconds the tree's sound takes for its
    queue (HALO2_PORT_SOUND_QUEUE_MS; port/sound/host_output.c clamps
    other values to them), or QUEUE_LIMITS when the file cannot be read"""
    try:
        text = (root / "port" / "sound" / "host_output.c").read_text(errors="replace")
    except OSError:
        return QUEUE_LIMITS
    least = re.search(r"\bleast_queue_ms\s*=\s*(\d+)", text)
    most = re.search(r"\bmost_queue_ms\s*=\s*(\d+)", text)
    if not least or not most or int(least.group(1)) > int(most.group(1)):
        return QUEUE_LIMITS
    return int(least.group(1)), int(most.group(1))


def sound_settings(output, queue, environment, limits):
    """the sound's settings for the run, or an error's text: off (output
    None) sets nothing; else the output named and the queue (--sound-queue,
    else the environment's HALO2_PORT_SOUND_QUEUE_MS, else the most the
    tree takes up to QUEUE_DEFAULT_MOST)"""
    if output is None:
        return {}
    if queue is None:
        queue = environment.get("HALO2_PORT_SOUND_QUEUE_MS") or str(min(limits[1], QUEUE_DEFAULT_MOST))
    if not queue.isdigit() or not limits[0] <= int(queue) <= limits[1]:
        return "the sound's queue (--sound-queue, or HALO2_PORT_SOUND_QUEUE_MS) is a whole number of milliseconds " \
               "from %d to %d (this tree's sound, port/sound/host_output.c), not %s" % (limits[0], limits[1], queue)
    return {"HALO2_PORT_SOUND_OUTPUT": output, "HALO2_PORT_SOUND_QUEUE_MS": str(int(queue))}


def run_lines(text):
    """the window's lines and the sound's in a run's log: the window's
    first four and last four (the frames' own lines apart: frame_rows
    takes those), and every line of the sound's"""
    lines = text.splitlines()
    window = [line for line in lines if line.startswith("port window: ") and not FRAME_RE.match(line)]
    sound = [line for line in lines if line.startswith("sound: ")]
    return window[:4] + (["..."] if len(window) > 8 else []) + window[4:][-4:], sound


def frame_rows(text):
    """the frames the window's lines of counts tell, in a run's log:
    [(frame, seconds since the window opened, frames a second since the
    line before or None, width, height, pixels not black, checksum)]; the
    rate comes from the counts line of the same frame"""
    rates, rows = {}, []
    for line in text.splitlines():
        counts = COUNTS_RE.match(line)
        if counts:
            rates[int(counts.group(1))] = float(counts.group(2))
            continue
        frame = FRAME_RE.match(line)
        if frame:
            number = int(frame.group(1))
            rows.append((number, float(frame.group(2)), rates.get(number), int(frame.group(3)), int(frame.group(4)),
                         int(frame.group(5)), frame.group(7)))
    return rows


def frame_table(rows):
    """the frames' table for a person: a heading and a row a frame, the
    first FRAME_ROWS_FIRST and the last FRAME_ROWS_LAST of a longer run.
    A row says when the frame is black, and when it is the same picture
    as the row before (the same checksum: nothing moved, or the game
    stood still)"""
    if not rows:
        return []
    lines = ["%7s  %9s  %9s  %-17s  %s" % ("frame", "seconds", "a second", "not black", "checksum")]
    before = None
    made = []
    for number, seconds, rate, width, height, lit, checksum in rows:
        note = "  black" if lit == 0 else "  the same picture as the row before" if checksum == before else ""
        made.append("%7d  %9.2f  %9s  %-17s  %s%s" % (
            number, seconds, "%.2f" % rate if rate is not None else "-", "%d of %d" % (lit, width * height),
            checksum, note))
        before = checksum
    if len(made) > FRAME_ROWS_FIRST + FRAME_ROWS_LAST:
        made = made[:FRAME_ROWS_FIRST] + ["  ... (%d rows left out)" % (len(made) - FRAME_ROWS_FIRST - FRAME_ROWS_LAST)] + \
            made[-FRAME_ROWS_LAST:]
    return lines + made


def level_lines(text):
    """the first level's lines in a run's log: each stand-in the link gave
    (port/link/stand_ins.cpp's "port link: stand-in: " lines) and the
    loader's word on the physics library's start-up values (it says when
    they were not found)"""
    return [line for line in text.splitlines()
            if line.startswith("port link: stand-in: ") or "start-up values" in line.lower()]


def run_logs(out, began):
    """the logs of this run in the link's output folder: the run's own
    (run.log) and, with the link's --windows, the Windows program's
    (windows/run.log); a log older than the run's start is an earlier
    run's and left out"""
    logs = [out / "run.log", out / "windows" / "run.log"]
    return [log for log in logs if log.is_file() and log.stat().st_mtime >= began]


def run_reports(out, began):
    """the link's reports of this run in its output folder: the run's own
    (run.txt) and, with the link's --windows, the Windows program's
    (windows/run.txt), each only when written since the run began"""
    reports = [out / "run.txt", out / "windows" / "run.txt"]
    return [report for report in reports if report.is_file() and report.stat().st_mtime >= began]


def run_end(text):
    """how the run ended, from the link's run.txt: the note of its first
    line that says it (a time limit's or an interrupt's cut before where
    the game was at that moment); from the Windows program's run.txt, its
    status row. None when the file does not say"""
    lines = text.splitlines()
    for note in (lines[0].split("; ") if lines else []):
        if RUN_END_RE.match(note):
            still = RUN_STILL_RE.match(note)
            return still.group(0) if still else note
    for line in lines:
        fields = line.split("\t")
        if fields[0] == "status" and len(fields) >= 3 and fields[1]:
            return "the Windows program ended with status %s: %s" % (fields[1], fields[2])
    return None


def run_end_lines(end, log):
    """what demo.py says of a run's end: the link's note (run_end), and
    what the run's log adds to it. A memory fault after the loader's word
    that the physics library's start-up values were not found: the first
    level's first physics step ends a run so (stop 9), and --xbe answers
    it (said as a condition: the fault's place is the link's to name).
    The interrupt signal after the window's word that it was closed: that
    is the close's own end. The time limit: --seconds sets it"""
    if not end:
        return []
    lines = [end]
    if RUN_FAULT_RE.match(end) and VALUES_NOT_FOUND in log.lower():
        lines.append("the physics library's start-up values were not found in this run. If the stop came as the "
                     "first level began (a read through a null pointer in the physics solver), it is the level's "
                     "first physics step, which needs them (stop 9): --xbe FILE names your copy of the game's "
                     "executable, from which the port reads them")
    elif end.startswith("the run ended by signal %d " % signal.SIGINT) and WINDOW_CLOSED in log:
        lines.append("the window was closed: the close ends the game by the interrupt signal")
    elif end.startswith("the run was still going"):
        lines.append("the run's time limit (--seconds) ended it")
    return lines


def controls_table():
    rows = [(keys, element) for keys, _, element in CONTROLS] + WINDOW_KEYS
    width = max(len(keys) for keys, _ in rows)
    return ["%-*s  %s" % (width, keys, element) for keys, element in rows]


def device_hands_frames(root):
    """whether the graphics device in this tree calls the window itself"""
    return any("port_window_present" in p.read_text(errors="replace")
               for p in sorted((root / "port" / "graphics").glob("*.c")))


def stand_ins(root):
    """the stand-ins of STAND_INS that the tree's port/link/stand_ins.cpp
    offers, [(name, what it stands in for)]; none when the file is not
    there (the link would refuse a name it does not offer)"""
    try:
        offered = STAND_IN_RE.findall((root / STAND_INS_FILE).read_text(errors="replace"))
    except OSError:
        return []
    return [(name, why) for name, why in STAND_INS if name in offered]


def loader_in_tree(root):
    """whether the tree's port/library has the loader of the physics
    library's start-up values (it reads XBE_SETTING)"""
    return any(XBE_SETTING in p.read_text(errors="replace") for p in sorted((root / "port" / "library").glob("*.c")))


def start_up_values(xbe, environment, data, loader):
    """where the physics library's start-up values come from: (settings,
    the dry run's words), or an error's text. xbe: --xbe's file; else the
    environment's XBE_SETTING passes through; else the loader's own look
    at the data folder's root. loader: whether the tree has the loader."""
    if xbe and not os.path.isfile(xbe):
        return "--xbe must name your copy of the game's executable (a file), not %s" % xbe
    if not loader:
        return {}, "this tree has no loader for them (port/library): the first level stops at its first physics " \
                   "step (stop 9)"
    if xbe:
        return {XBE_SETTING: os.path.abspath(xbe)}, "from the executable --xbe names"
    if environment.get(XBE_SETTING):
        return {}, "from the executable %s names (from the environment)" % XBE_SETTING
    if os.path.isfile(os.path.join(data, XBE_NAME)):
        return {}, "from %s at the root of the data folder (the loader finds it there)" % XBE_NAME
    return {}, "none found: the first level stops at its first physics step (stop 9); --xbe FILE names your " \
               "copy of the game's executable (or put it at the root of the data folder as %s)" % XBE_NAME


def running_game(link_pid, out):
    """the game the link has started, among the link's descendants: the
    process whose program lies in the link's output folder (its process
    id), or None while the build still goes"""
    todo, seen = [link_pid], set()
    while todo:
        pid = todo.pop()
        if pid in seen:
            continue
        seen.add(pid)
        try:
            program = os.readlink("/proc/%d/exe" % pid)
        except OSError:
            program = ""
        if pid != link_pid and program.startswith(str(out) + os.sep):
            return pid
        try:
            for task in os.listdir("/proc/%d/task" % pid):
                with open("/proc/%d/task/%s/children" % (pid, task)) as f:
                    todo += [int(word) for word in f.read().split()]
        except (OSError, ValueError):
            pass
    return None


def ignores_interrupt(pid):
    """whether the process ignores the interrupt signal (the ignored
    signals' mask in /proc/PID/status): port/link.py since lane 7's round
    322 starts the game so and ends the run itself at an interrupt"""
    try:
        with open("/proc/%d/status" % pid) as f:
            for line in f:
                if line.startswith("SigIgn:"):
                    return bool(int(line.split()[1], 16) & (1 << (signal.SIGINT - 1)))
    except (OSError, ValueError, IndexError):
        pass
    return False


def run_link(command, tree, env, out):
    """runs the link in a session of its own and waits for it. An
    interrupt, hang-up or termination signal to this script ends the
    running game the way the link takes it: where the game ignores the
    interrupt (the link's own way since lane 7's round 322), it goes to
    the link, which ends the run as at its time limit, and at a second
    signal ends it at once (the report is written either way); where the
    game does not, it goes to the game as an interrupt (the end the
    window's close gives; the link then ends its run as usual). With no
    game yet, or at a later signal, it goes to the link's whole session.
    Returns the link's exit status."""
    asked = []
    names = [signal.SIGINT, signal.SIGTERM] + ([signal.SIGHUP] if hasattr(signal, "SIGHUP") else [])
    before = dict((number, signal.signal(number, lambda number, frame: asked.append(number))) for number in names)
    link = subprocess.Popen(command, cwd=tree, env=env, start_new_session=True)
    handled = 0
    to_link = False             # the link ends the run itself at an interrupt
    try:
        while True:
            try:
                return link.wait(timeout=0.2)
            except subprocess.TimeoutExpired:
                pass
            if len(asked) == handled:
                continue
            handled = len(asked)
            game = running_game(link.pid, out) if handled == 1 else None
            if game and ignores_interrupt(game):
                to_link = True
            try:
                if to_link and handled <= 2:
                    print("demo.py: ending the run (the interrupt goes to the link, which ends the run as at its time "
                          "limit and writes its report)" if handled == 1 else
                          "demo.py: ending the run at once (a second interrupt to the link; it still writes its report)")
                    sys.stdout.flush()
                    os.kill(link.pid, signal.SIGINT)
                elif game:
                    print("demo.py: ending the run (the interrupt goes to the game; the link then writes its report)")
                    sys.stdout.flush()
                    os.kill(game, signal.SIGINT)
                else:
                    print("demo.py: stopping the link" + (" (no game is running yet)" if handled == 1 else ""))
                    sys.stdout.flush()
                    os.killpg(link.pid, signal.SIGINT if handled == 1 else signal.SIGTERM)
            except OSError:
                pass
    finally:
        for number, handler in before.items():
            signal.signal(number, handler)


def main():
    ap = argparse.ArgumentParser(description="builds the whole game with the port's link and runs it in the port's "
                                             "window (the largest scale that fits the display, sound off, "
                                             "keyboard and mouse as a gamepad)")
    ap.add_argument("--data", metavar="DIR", help="the folder that holds the game's own maps folder (your copy of the "
                                                  "game's files); default: HALO2_PORT_DRIVE_D")
    ap.add_argument("--scale", default="auto", metavar="N",
                    help="the window is the frame's size times N, a whole number from 1 to 16 (default auto: the "
                         "largest that fits the display's free room)")
    ap.add_argument("--seconds", type=float, default=3600.0, help="the run is stopped after this long (default 3600)")
    ap.add_argument("--graphics", choices=("vulkan", "software"), default="vulkan",
                    help="the graphics device's drawing path (default vulkan, the faster one)")
    ap.add_argument("--mouse", type=float, default=None, metavar="S", help="the mouse's sensitivity (default 1)")
    ap.add_argument("--fullscreen", action="store_true", help="start in full screen (F11 or Alt+Enter switches)")
    ap.add_argument("--sound", nargs="?", const="auto", choices=SOUND_OUTPUTS, metavar="OUTPUT",
                    help="the game's sound through the host (default: off); OUTPUT is auto (the default: the sound "
                         "server, then the kernel's sound library; the system's wave output in the Windows image), "
                         "pulse, alsa or windows")
    ap.add_argument("--sound-queue", metavar="MS", help="with --sound, the sound's queue in milliseconds (default: "
                                                        "the largest the tree's sound takes, at most %d)" %
                                                        QUEUE_DEFAULT_MOST)
    ap.add_argument("--xbe", metavar="FILE", help="your copy of the game's executable, from which the port reads the "
                                                  "physics library's start-up values, which the first level needs "
                                                  "(default: HALO2_PORT_XBE, else %s at the root of the data folder)"
                                                  % XBE_NAME)
    ap.add_argument("--no-stand-ins", action="store_true", help="leave out the link's stand-in for stop 8 (the "
                                                                "physics solver's scratch block), which the first "
                                                                "level needs while the game source does not set it")
    ap.add_argument("--map-file", metavar="FILE", help="a keyboard and mouse map file (README.md, \"The map\")")
    ap.add_argument("--driver", metavar="NAME", help="the window library's video driver; dummy and offscreen show "
                                                     "nothing anywhere (a check with no display)")
    ap.add_argument("--root", metavar="DIR", help="the folder for the console's writable drives, kept after the run "
                                                  "(default: a fresh one that is deleted after the run)")
    ap.add_argument("--tag", default=TAG, help="the link's output folder under build/port (default %s)" % TAG)
    ap.add_argument("--controls", action="store_true", help="print the default controls and stop")
    ap.add_argument("--dry-run", action="store_true", help="print what would run, and its settings, and stop")
    ap.add_argument("link", nargs="*", metavar="LINK-OPTION", help="after --: more options for port/link.py")
    args = ap.parse_args()

    if args.controls:
        print("\n".join(controls_table()))
        return 0
    data = args.data or os.environ.get("HALO2_PORT_DRIVE_D")
    if not data or not os.path.isdir(os.path.join(data, "maps")):
        print("demo.py: --data (or HALO2_PORT_DRIVE_D) must name the folder that holds the game's maps folder",
              file=sys.stderr)
        return 2
    if args.scale != "auto" and not (args.scale.isdigit() and 1 <= int(args.scale) <= 16):
        print("demo.py: --scale is auto or a whole number from 1 to 16", file=sys.stderr)
        return 2
    if args.sound_queue is not None and args.sound is None:
        print("demo.py: --sound-queue goes with --sound (the sound is off without it)", file=sys.stderr)
        return 2
    in_tree = device_hands_frames(ROOT)
    if not in_tree and not args.dry_run:
        print("demo.py: the graphics device in this tree does not hand its frames to the window (no call of "
              "port_window_present in port/graphics), so there would be nothing to show; run it in a tree whose "
              "device does (main since the port's window call landed)", file=sys.stderr)
        return 2
    sound = sound_settings(args.sound, args.sound_queue, os.environ, queue_limits(ROOT))
    if isinstance(sound, str):
        print("demo.py: " + sound, file=sys.stderr)
        return 2
    values = start_up_values(args.xbe, os.environ, data, loader_in_tree(ROOT))
    if isinstance(values, str):
        print("demo.py: " + values, file=sys.stderr)
        return 2
    values, values_said = values
    given = [word.split("=", 1)[1] if word.startswith("--stand-in=") else args.link[i + 1]
             for i, word in enumerate(args.link)
             if word.startswith("--stand-in=") or (word == "--stand-in" and i + 1 < len(args.link))]
    standing = [] if args.no_stand_ins else [(name, why) for name, why in stand_ins(ROOT) if name not in given]

    env = dict(os.environ)
    for name in REMOVED:
        env.pop(name, None)
    settings = {"HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_SCALE": args.scale,
                "HALO2_PORT_DRIVE_D": os.path.abspath(data)}
    settings.setdefault("HALO2_PORT_WINDOW_COUNTS", env.get("HALO2_PORT_WINDOW_COUNTS", "100"))
    if args.graphics == "vulkan":
        settings["HALO2_PORT_GRAPHICS"] = "vulkan"
    else:
        env.pop("HALO2_PORT_GRAPHICS", None)
    if args.mouse is not None:
        settings["HALO2_PORT_WINDOW_MOUSE"] = "%g" % args.mouse
    if args.fullscreen:
        settings["HALO2_PORT_WINDOW_FULLSCREEN"] = "1"
    if args.map_file:
        settings["HALO2_PORT_WINDOW_MAP_FILE"] = os.path.abspath(args.map_file)
    settings.update(sound)
    settings.update(values)
    removed = [name for name in REMOVED if name in os.environ and name not in settings]
    if args.driver:
        settings["HALO2_PORT_WINDOW_DRIVER"] = args.driver
        if args.driver in SILENT_DRIVERS:
            # a check with no display: the library's own variable names the
            # same driver and no display can be reached
            settings["SDL_VIDEODRIVER"] = args.driver
            for name in DISPLAY_NAMES:
                if env.pop(name, None) is not None:
                    removed.append(name)
    elif not any(env.get(name) for name in DISPLAY_NAMES):
        print("demo.py: no display in this environment (DISPLAY, WAYLAND_DISPLAY): the window could not open. Run it "
              "in a desktop session's terminal (or, for a check that shows nothing, with --driver dummy)",
              file=sys.stderr)
        return 2
    env.update(settings)

    command = [sys.executable, "port/link.py", "--compiler", "clang", "--tag", args.tag, "--reuse", "--port-opt", "3"]
    if args.root:
        command += ["--port-root", os.path.abspath(args.root), "--keep-run-files"]
    for name, _ in standing:
        command += ["--stand-in", name]
    command += ["--run", "%g" % args.seconds] + args.link

    print("port window demo: the whole game in a window, %s" % (
        "built in this tree" if in_tree else
        "not runnable in this tree: its graphics device does not hand its frames to the window (no call of "
        "port_window_present in port/graphics)"))
    for name in sorted(settings):
        print("  %s=%s" % (name, settings[name]))
    if removed:
        print("  taken out of the run's environment: " + ", ".join(sorted(removed)))
    print("  the sound: " + ("off (--sound turns it on)" if not sound else
                             "on, through the host's %s output, with a queue of %s ms" % (
                                 sound["HALO2_PORT_SOUND_OUTPUT"], sound["HALO2_PORT_SOUND_QUEUE_MS"])))
    print("  the first level: " + ("; ".join("the link's stand-in for %s (%s)" % (why, name) for name, why in standing)
                                   or "no stand-in of demo.py's (%s)" % (
                                       "--no-stand-ins" if args.no_stand_ins else
                                       "given after --" if given else "the tree's link offers none it adds")))
    print("  the physics library's start-up values: " + values_said)
    print("  command: " + " ".join(command))
    print("the controls (the default map; closing the window or Ctrl+C here ends the run):")
    print("\n".join("  " + line for line in controls_table()))
    if args.dry_run:
        return 0

    sys.stdout.flush()
    began = time.time()
    status = run_link(command, ROOT, env, ROOT / "build" / "port" / args.tag)
    if status < 0:
        status = 128 - status       # the link ended by a signal: the shell's number for it
    for log in run_logs(ROOT / "build" / "port" / args.tag, began):
        window, said = run_lines(log.read_text(errors="replace"))
        print("the window's own lines in the run's log (%s):" % log)
        print("\n".join("  " + line for line in window) or "  none: the window did not open")
        table = frame_table(frame_rows(log.read_text(errors="replace")))
        if table:
            # what the window showed over the run, by its lines of counts
            print("the frames the window's lines of counts tell (seconds since the window opened; frames a second "
                  "since the line before):")
            print("\n".join("  " + line for line in table))
        level = level_lines(log.read_text(errors="replace"))
        if level:
            # the stand-in's line, and the loader's when the start-up values
            # were not found (the first level then stops at stop 9)
            print("the first level's lines in the run's log:")
            print("\n".join("  " + line for line in level))
        if sound:
            # the output's choice or its failure, and its losses at the end
            # (a run stopped at its time limit prints no end-of-run line)
            print("the sound's lines in the run's log:")
            print("\n".join("  " + line for line in said) or "  none (the sound device was not made, or a host "
                                                              "output named on its own opened without a word)")
    for report in run_reports(ROOT / "build" / "port" / args.tag, began):
        # the last thing said: why the window went away (the link's own
        # note of the run's end, and what the run's log adds to it)
        log = report.with_name("run.log")
        ended = run_end_lines(run_end(report.read_text(errors="replace")),
                              log.read_text(errors="replace") if log.is_file() else "")
        if ended:
            print("how the run ended (the link's report, %s):" % report)
            print("\n".join("  " + line for line in ended))
    return status


if __name__ == "__main__":
    sys.exit(main())
