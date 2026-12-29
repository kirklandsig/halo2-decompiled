"""port/window/wine_test.py builds and runs the Windows window tests under Wine without a display.

Start at wine_checks, which test.py calls with --wine. WineModes runs the requested modes.
WINE_READS lists the extra checks each mode makes on the program's output.

The build links the window's Windows objects and window_test_windows.c with the runtime's host layer
and the port's Windows startup code. It makes import libraries from the exports of Wine's own DLLs.
A Wine desktop with no display driver lets the test open a window, draw in it and read its pixels back.
The program ends itself. A watchdog ends it if necessary. The test never stops Wine.

The caller's Wine prefix must need no update. port/test_wine_folder.py makes a private prefix from it
so programs outside the test cannot change the display readings."""

import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time

from test_tools import (asked_for, CHANGES, MENU_CHANGES, changes_check, CLEARED, EVENTS_RE, frame_lines, frame_summary,
    key_states, key_states_differ, KEYS_ALONE, KEYS_REFUSED, keys_scripts, KEYS_TWINS, literal, OUT, RATE_RE,
    REFRESH_HANDOVER, ROOM_CASES, ROOT, run, SCRIPT_LINES, state_said, STATE_SETTING, symbols, TEST_MAP, TEST_ROOM, walk_value,
    windows_cc)

sys.path.append(str(ROOT / "port"))
import test_wine_folder  # noqa: E402  (port/test_wine_folder.py)

# --wine: the Windows test program and the C library DLL it links against.
# Below them stand the system DLLs its objects import from, and its modes
WINDOWS_TEST = "window_test_windows.c"
WINE_C_LIBRARY = "msvcrt"
# Limit the total runs of a mode when a check fails and the program logs
# a display problem. MOMENT_RE matches the lines that qualify a run for
# another try. WineModes.every explains when the program writes them.
WINE_TRIES = 3
MOMENT_RE = re.compile(r"^MOMENT display ", re.M)
WINE_SYSTEM_LIBRARIES = ("kernel32", "ntdll", "winmm", "user32", "gdi32", "imm32")
WINE_MODES = ("no-display", "frames", "input", "resize", "wide", "stretch", "scale-auto", "fullscreen-display", "display-fail",
              "display-none", "cut", "script", "filter-linear", "filter-sharp", "vsync", "title", "close", "answer",
              "events", "keys", "changes", "walk", "walk-quarter", "pc", "pc-old", "pc-refused",
              "session-end", "text-window-front", "text-window-owner", "text-window-key", "text-window-late")
# Run each mode above twice, except for no-display and answer.
# A mode posts a message and checks the response at the next frame or read.
# First the presenting thread handles events (HALO2_PORT_WINDOW_THREAD=0).
# In the second run, marked OWN, the test waits for the window's own thread
# (PORT_WINDOW_TEST_SETTLE in window_test_windows.c).
# The held modes let that thread run without waiting for it. Their -old
# variants run without it. Only held-old must show the stall.
# See docs/desktops.md, "Held by its title bar".
OWN = "+own"
WINE_MODES += tuple(mode + OWN for mode in WINE_MODES if mode not in ("no-display", "answer"))
# each held mode and its HALO2_PORT_WINDOW_THREAD (None: not set, so the window has a thread of its own).
# "yes" is no valid value: wine_held checks that the log says so
HELD_MODES = {"held": None, "held-old": "0", "held-pc": "yes", "close-held": None, "close-held-old": "0", "close-stuck": None}
WINE_MODES += tuple(HELD_MODES)
COMMON_HOLDS = 4  # title bar, menu, loading and a display scale change
PICTURE_RESIZE_HOLD = 1  # held_new_size needs the window's own thread
# the line of the window's own thread and the system's loops, under each
# line of counts once the window has its own thread or a loop has begun
THREAD_RE = re.compile(r"^port window: (the window's own thread|no thread of the window's own): (\d+) messages since the "
                       r"last line, ([\d.]+) ms in them; held by its title bar, a border or its menu (\d+) times so far, "
                       r"([\d.]+) s, (\d+) frames shown meanwhile( \(held now\))?$")
# the pc modes: a map whose bindings show
# the keys two of which share a code, one only European keyboards have,
# the walk key and the wheel
PC_MAP = ("keyboard,pc,a:pause,b:numlock,x:lctrl,y:wheelup,start:key100,dpup:up,"
          "dpdown:key135,dpleft:key104,dpright:key137,back:key115,-lefty:w,+lefty:s,walk:lshift,"
          "rightx:mousex,righty:mousey,lefttrigger:mouseright,righttrigger:mouseleft,platform:Windows,")
MIN_KEY_READS = 150
NO_DIGITAL_BUTTONS = "0000"
NO_ANALOG_BUTTONS = "0000000000000000"
B_ALONE = "00ff000000000000"
# the status of a program the system's Ctrl+C ended (the window's close gives the same)
WINDOWS_CLOSE_STATUS = 0xC000013A
# seconds after which a mode is held to stand still: its own watchdog ends it before (window_test_windows.c)
STANDS_STILL = 700
# Allow time for the command file to finish writing the status after the file appears.
STATUS_SETTLE_SECONDS = 0.2
# Start the second desktop during the six-second hold (TEST_HOLD_MS in window_test_windows_size.h).
SECOND_DESKTOP_DELAY_SECONDS = 1.5


def coff_exports(tools, dll):
    p = subprocess.run([tools["readobj"], "--coff-exports", dll], capture_output=True, text=True)
    return re.findall(r"^\s*Name: (\S+)$", p.stdout, re.M)


def wine_objects(probe, win_objs, out, log):
    """Compiles the Windows test and returns (own, shared, error).
    own contains the window and test objects. shared contains the runtime's host layer and the port's
    startup objects for all the programs here. error is None on success or a description of the failure."""
    host_cc, host_layer = (literal(ROOT / "port" / "runtime" / "test.py", name) for name in ("WINDOWS_CC", "WINDOWS_HOST_LAYER"))
    own, shared = list(win_objs), []
    jobs = [(own, windows_cc(probe), "port/window/" + WINDOWS_TEST),
            *((shared, host_cc, "port/runtime/" + name) for name in host_layer),
            (shared, probe.WINDOWS_START_CC, probe.WINDOWS_START),
            (shared, probe.WINDOWS_START_CC, probe.WINDOWS_START_LIBRARY[WINE_C_LIBRARY])]
    for objects, cc, src in jobs:
        obj = out / (pathlib.Path(src).stem + ".obj")
        p = run(cc + ["-c", src, "-o", str(obj)], log)
        if p.returncode != 0:
            return own, shared, "%s did not compile for Windows: %s" % (src, p.stderr.strip()[-800:])
        objects.append(str(obj))
    return own, shared, None


def wine_libraries(tools, dll_dir, objects, out, log):
    """Builds import libraries from the exports of Wine's DLLs.
    When an object calls _Name@N, the library keeps the suffix @N.
    N is the number of bytes in the arguments.
    Returns (library paths, None) on success or (None, error message) on failure."""
    defined = {s for obj in objects for s in symbols(obj, False)}
    wanted = {s for obj in objects for s in symbols(obj, True)} - defined
    libraries = []
    for name in (WINE_C_LIBRARY,) + WINE_SYSTEM_LIBRARIES:
        exports = coff_exports(tools, os.path.join(dll_dir, name + ".dll"))
        sized = {}
        for s in wanted:
            m = re.match(r"^(?:__imp_)?_(\w+)@(\d+)$", s)
            if m and m.group(1) in exports:
                sized[m.group(1)] = m.group(2)
        definition = out / (name + ".def")
        definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (
            name, "\n".join("%s@%s" % (e, sized[e]) if e in sized else e for e in exports)))
        library = out / (name + ".lib")
        p = run([tools["dlltool"], "-m", "i386", "-k", "-d", str(definition), "-l", str(library), "-D", name + ".dll"],
                log)
        if p.returncode != 0:
            return None, "no import library for %s.dll" % name
        libraries.append(str(library))
    return libraries, None


def windows_path(path):
    """a path as a program under Wine writes it"""
    return "Z:" + str(path).replace("/", "\\")


def wine_link(tools, probe, exe, objects, libraries, log, wraps=()):
    """Links one Windows program and returns the linker result.
    wraps supplies linker options that redirect calls to the program's own wrappers."""
    return run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/ENTRY:" + probe.WINDOWS_ENTRY,
                "/NODEFAULTLIB", "/SAFESEH:NO", "/LARGEADDRESSAWARE", "/OUT:" + str(exe)] + list(wraps) + objects + libraries,
               log)


def wine_environment():
    """the settings programs under Wine start with: no display, and by default a window of twice the frame's size"""
    env = {name: value for name, value in os.environ.items() if name not in CLEARED and not name.startswith("HALO2_PORT_WINDOW")}
    env.update(WINEDEBUG="-all", LC_ALL="C", HALO2_PORT_WINDOW="1", HALO2_PORT_WINDOW_SCALE="2",
               HALO2_PORT_GAMEPADS="0")
    assert "DISPLAY" not in env and "WAYLAND_DISPLAY" not in env
    return env


def verdict(passed, what):
    """Return one Windows check in the form test.py reports."""
    return ("PASS" if passed else "FAIL", "windows", what)


def standalone_results(text, test, label):
    """Keep the map or room checks in order and report whether the program finished successfully."""
    results = re.findall(r"^(PASS|FAIL) %s (.*?)\r?$" % test, text, re.M)
    checks = [(state, "windows", "%s: %s" % (label, what)) for state, what in results]
    done = re.search(r"^done 0\r?$", text, re.M)
    checks.append(verdict(done, "%s: the program ends by itself, every check passed" % label))
    return checks


def wine_alone(probe, tools, own, shared, libraries, wine, out, env, log):
    """Builds two tests that need no window and runs the ones requested.
    One checks the program's available address space using Windows calls.
    The other checks the key map. Returns the build and test checks.
    own and shared are the object lists from wine_objects."""
    checks, alone = [], {}
    for test, tested in ((TEST_ROOM, "window_room"), (TEST_MAP, "window_map")):
        obj = out / (pathlib.Path(test).stem + ".obj")
        alone[test] = obj.with_suffix(".exe")
        p = run(windows_cc(probe) + ["-c", "port/window/" + test, "-o", str(obj)], log)
        if p.returncode == 0:
            p = wine_link(tools, probe, alone[test], [str(obj)] + [o for o in own if pathlib.Path(o).stem == tested] + shared,
                          libraries, log)
        if p.returncode != 0 or not alone[test].exists():
            checks.append(("FAIL", "windows", "%s did not build for Windows: %s" % (test, (p.stdout + p.stderr).strip()[-800:])))
    if alone[TEST_ROOM].exists() and asked_for("windows-room"):
        checks += wine_room(wine, alone[TEST_ROOM], out, env, log)
    if alone[TEST_MAP].exists() and asked_for("windows-map"):
        p = run([wine, windows_path(alone[TEST_MAP]), windows_path(out / "map.txt")], log, env=env)
        checks += standalone_results(p.stdout, "map", "map")
    return checks


def wine_room(wine, room_exe, out, env, log):
    """every case of the watch on the program's addresses, each a program, started by one command file"""
    checks = []
    batch = out / "room.bat"
    batch.write_text("@echo off\r\n" + "".join(
        'set "HALO2_PORT_WINDOW_ROOM=%s"\r\nset "HALO2_PORT_WINDOW_CLOSE=%s"\r\n"%s" %s > "%s" 2> "%s"\r\n' % (
            setting, "now" if case == "close-now" else "", windows_path(room_exe), case, windows_path(out / ("room-%s.out" % case)),
            windows_path(out / ("room-%s.err" % case))) for case, setting in ROOM_CASES))
    run([wine, "cmd", "/c", windows_path(batch)], log, env=env)
    for case, _ in ROOM_CASES:
        said = out / ("room-%s.out" % case)
        text = said.read_text(errors="replace") if said.exists() else ""
        log.append("windows room %s:\n%s" % (case, text))
        checks += standalone_results(text, "room", "room " + case)
    return checks


# ---- a mode of the Windows test: what is read out of its run ----

class WineResult:
    """a mode's run: the lines of the test's own results (text), what the window said on the standard error (said, lines),
    the program's status (none: it gave none), and where its files lie"""

    def __init__(self, mode, text, said, status, out, notes, linux_done):
        self.mode, self.text, self.said, self.status, self.out = mode, text, said, status, out
        self.lines, self.notes, self.linux_done = said.splitlines(), notes, linux_done
        self.window_lines = [line for line in self.lines if line.startswith("port window: ")]

    def status_text(self):
        """Show a Windows exit code in hex, or 'none' if the command file gave no status."""
        return "0x%X" % self.status if self.status is not None else "none"


def wine_session_end(r):
    """the program's own end, as at the close; its exit-time check
    must be there"""
    text, status = r.text, r.status
    ended = status == WINDOWS_CLOSE_STATUS and "the program ended before the answer" not in text and \
        "PASS session at the end of the session" in text
    return [verdict(ended,
                    "session-end: the program ends within the message, its exit-time functions run, with the "
                    "close's status (status %s)" % r.status_text())]


def wine_close(r):
    """the close's status and its line, and the test's checks made at the exit"""
    checks = []
    mode, text, status = r.mode, r.text, r.status
    closed = status == WINDOWS_CLOSE_STATUS and "the program ended at the close" not in text
    checks.append(verdict(closed,
                          "%s: the program ends with the status the system's Ctrl+C gives, 0x%X (status %s)"
                          % (mode, WINDOWS_CLOSE_STATUS, r.status_text())))
    said = sum("the window was closed" in line for line in r.lines)
    checks.append(verdict(said == 1, "%s: one line says the window was closed" % mode))
    # the test's exit-time checks (the window hidden, the mouse let
    # go, nothing held; with a thread that stands still the time alone): made
    # at the exit the close started, so they must all be there
    wanted = 1 if mode == "close-stuck" else 3
    at_exit = sum(bool(re.match(r"^(PASS|FAIL) close at the exit after the close: ", line))
                  for line in text.splitlines())
    checks.append(verdict(at_exit == wanted,
                          "%s: the test's checks at the exit the close started were made (%d)" % (mode, at_exit)))
    return checks


def wine_own_end(r):
    """the modes that go on to their last check"""
    mode, text, status = r.mode, r.text, r.status
    ended = status == 0 and "\ndone 0" in "\n" + text
    return [verdict(ended, "%s: the program ends by itself, every check passed (status %s)" % (mode, status))]


def wine_frames(r):
    """the lines of counts: the frame rate, and each line's frame"""
    checks = []
    rates = [(int(m.group(1)), float(m.group(2)), int(m.group(3)))
             for m in map(RATE_RE.match, r.lines) if m]
    rates_ok = ([(total, last) for total, _, last in rates] == [(50, 50), (100, 50)] and
                all(0 < rate < 1e5 for _, rate, _ in rates))
    checks.append(verdict(rates_ok,
                          "frames: with HALO2_PORT_WINDOW_COUNTS=50 the lines of counts give the frames a second "
                          "over each 50 frames by the Windows clock (%s)" % (
                              ", ".join("%.2f" % rate for _, rate, _ in rates) or "no line")))
    # frames 50 and 100 are the test's 160 x 120 frame of seed 31
    # (window_test_windows_picture.h, make_frame): its numbers worked out here
    lit, total = frame_summary(160, 120, lambda x, y: ((x + 31) & 255, (y * 3 + 31) & 255, (x * 5 + y * 7) & 255))
    frames = frame_lines(r.lines)
    frames_ok = ([line[0] for line in frames] == [50, 100] and
                 all(line[2:] == (160, 120, lit, 160 * 120, total) for line in frames) and
                 0 <= frames[0][1] <= frames[1][1])
    checks.append(verdict(frames_ok,
                          "frames: each line of counts tells its frame: the number, the seconds since the window "
                          "opened, 160 x 120, and this script's own count of pixels not black and checksum for "
                          "the test's frame (%s)" % (", ".join(
                              "frame %d at %.2f s: %d not black, %08x" % (line[0], line[1], line[4], line[6])
                              for line in frames) or "no line")))
    return checks


def wine_held(r):
    """Checks which thread handles messages and how often Windows holds it in a message loop.
    Checks that only held-pc reports the invalid thread setting "yes"."""
    checks = []
    mode = r.mode
    told = [m for m in map(THREAD_RE.match, r.lines) if m]
    counts = sum(" frames shown (" in line for line in r.lines)
    who = "no thread of the window's own" if mode == "held-old" else "the window's own thread"
    loops = COMMON_HOLDS if mode == "held-old" else COMMON_HOLDS + PICTURE_RESIZE_HOLD
    # Counts appear every 50 frames. The last line can precede the final
    # drag if the test ends before the next group of 50 is complete.
    thread_ok = (told and (mode == "held-old" or len(told) == counts) and
                 all(m.group(1) == who for m in told) and
                 int(told[-1].group(4)) in (loops - 1, loops) and
                 (sum(int(m.group(2)) for m in told) > 0) == (mode != "held-old"))
    checks.append(verdict(thread_ok,
                          "%s: with HALO2_PORT_WINDOW_COUNTS=50 a line under the counts names %s, its messages and the "
                          "times the window was held (%d lines; the last: %s)" % (
                              mode, who, len(told), told[-1].group(0)[len("port window: "):] if told else "none")))
    said = sum("HALO2_PORT_WINDOW_THREAD is not 0 or 1; the window has a thread of its own" in line
               for line in r.lines)
    checks.append(verdict(said == (mode == "held-pc"),
                          "%s: %s" % (mode, "HALO2_PORT_WINDOW_THREAD=yes is told in one line" if mode == "held-pc"
                                      else "no line about HALO2_PORT_WINDOW_THREAD")))
    return checks


def wine_no_display(r):
    """one line says that there is no window"""
    lines = r.window_lines
    return [verdict(len(lines) == 1 and "no display" in lines[0],
                    "no-display: one line on the standard error says so (%d)" % len(lines))]


def wine_state_file(r):
    """the file that tells a script whether there is a window"""
    mode = r.mode
    lines = r.window_lines
    ok, said = state_said(r.out / (mode + ".state"), lines, "open" if mode == "frames" else "none")
    return [verdict(ok,
                    "%s: the state file (%s, by its Windows path) holds one line, %s (%s)" % (
                        mode, STATE_SETTING, "\"open: \" and the opening line's words" if mode == "frames" else
                        "\"none: \" and the window's own words for why", said.strip()[:90]))]


def wine_display_none(r):
    """Checks that the window reports unknown free space at opening and logs one refusal of full screen."""
    said = sum("full screen cannot be had here" in line for line in r.lines)
    reported = said == 1 and "as the display's free room is not known" in r.said
    return [verdict(reported,
                    "display-none: the opening line says the free room is not known, and one "
                    "line says full screen cannot be had (%d)" % said)]


def wine_cut(r):
    """a size that the system cut is asked for again, and that is said once"""
    said = sum("the system cut the window's size while the display read no size" in line
               for line in r.lines)
    return [verdict(said == 1,
                    "cut: one line on the standard error says the window asked for its size again (%d)" % said)]


def wine_filter(r):
    """the opening line names the picture's filter"""
    mode = r.mode
    word = mode[len("filter-"):]
    named_once = sum(("system's own window calls, filter %s;" % word) in line for line in r.lines) == 1
    return [verdict(named_once, "%s: the opening line names the filter" % mode)]


def wine_vsync(r):
    """the system's calls add no wait: one line says so, the opening
    line names none, and the counts give no waiting time"""
    lines = r.window_lines
    said = [line for line in lines if "the system's own window calls add no wait for the display's refresh"
            in line]
    opening = [line for line in lines if "keyboard and mouse map" in line]
    counts = [line for line in lines if " frames shown (" in line]
    no_wait = (len(said) == 1 and len(opening) == 1 and "refresh" not in opening[0] and
               len(counts) == 2 and all(line.endswith(REFRESH_HANDOVER + "0.000 ms a frame") for line in counts))
    return [verdict(no_wait,
                    "vsync: with HALO2_PORT_WINDOW_VSYNC=1 one line says the system's own calls add no wait "
                    "for the display's refresh, the opening line names none, and the two lines of counts "
                    "give zero for hand-overs with the refresh wait accepted (%d, %d)" % (len(said), len(counts)))]


def wine_title(r):
    """the opening line names the rate in the title, and no line says
    the system lacks the call that sets it"""
    lines = r.window_lines
    opening = [line for line in lines if "keyboard and mouse map" in line]
    shows_rate = (len(opening) == 1 and
                  "the system's own window calls, the game's frame rate in its title; keyboard and mouse "
                  "map" in opening[0] and not any("call to set the window's title" in line for line in lines))
    return [verdict(shows_rate,
                    "title: the opening line names the frame rate in the title, and "
                    "no line says the system lacks the call that sets it")]


def wine_events(r):
    """Checks that each frame count has an event report covering all 40 frames.
    Each frame handles events or leaves them for the next read. The first report must show some left."""
    counts = [line for line in r.lines if " frames shown (" in line]
    parts = [m for m in map(EVENTS_RE.match, r.lines) if m]
    complete = (len(counts) >= 2 and len(parts) == len(counts) and
                all(int(m.group(1)) + int(m.group(2)) == 40 for m in parts) and
                int(parts[0].group(2)) > 0)
    return [verdict(complete,
                    "events: with HALO2_PORT_WINDOW_COUNTS=40 a line of the events by part follows each line "
                    "of counts, each counting the 40 frames' takings and those left to the next read, and the "
                    "first, in the game's rhythm, has frames left to the read (%d lines; the first %s)" % (
                        len(parts), "%s and %s" % parts[0].group(1, 2) if parts else "none"))]


def wine_keys(r):
    """Checks the Windows key script and compares its reads with the Linux run when available.
    For steps that also have a gamepad script, mode_keys in window_test_input.h checks the Linux
    reads against the runtime's scripted gamepad one read at a time."""
    checks = []
    mode, text = r.mode, r.text
    steps = len(KEYS_TWINS) + len(KEYS_ALONE)
    lines = [line for line in r.lines if line.startswith("port window: key script: ")]
    summary = "port window: key script: %d steps read, %d lines left out" % (steps, len(KEYS_REFUSED))
    reported = summary in lines and any("the last step is made (%d steps)" % steps in line for line in lines)
    checks.append(verdict(reported,
                          "%s: the window's lines give the script's %d steps, the %d lines left out "
                          "and the last step made" % (mode, steps, len(KEYS_REFUSED))))
    theirs, after = key_states(text)
    r.linux_done.wait()  # that run is made beside these
    native = OUT / "keys-dummy.out"
    ours = key_states(native.read_text(errors="replace"))[0] if native.exists() else []
    if not ours:
        r.notes.append("windows under Wine, %s: no Linux run of the keys mode to compare with (no window "
                     "library on this host); the Windows program's %d reads not compared" % (mode, len(theirs)))
    else:
        differ = key_states_differ(ours, theirs)
        checks.append(verdict(differ is None and len(theirs) >= MIN_KEY_READS,
                              "%s: the Windows program's reads of the key script, through the system's own calls, "
                              "give the states the Linux program's reads give, read for read, up to the last step "
                              "timed on the reads (%d reads; %s)" % (
                                  mode, len(theirs), differ or "none differs")))
    held = [state for state in after if state[1] != NO_ANALOG_BUTTONS or state[0] != NO_DIGITAL_BUTTONS]
    only_b = held and all(state[1] == B_ALONE and state[0] == NO_DIGITAL_BUTTONS for state in held)
    checks.append(verdict(only_b,
                          "%s: the press timed and held in seconds after them: B, for some reads (%d)" % (
                              mode, len(held))))
    return checks


def wine_changes(r):
    """a player's line of changes to the map, with a slip"""
    return [changes_check(r.lines, "windows")]


def wine_script(r):
    """a gamepad script keeps its port"""
    port_two = "as a gamepad in port 2 (port 1 left to the gamepad script)" in r.said
    return [verdict(port_two, "script: the opening line says the window's port and the one left to the script")]


# what is read out of the modes beside their results and their status, by the mode's name
WINE_READS = {"frames": (wine_frames, wine_state_file), "no-display": (wine_no_display, wine_state_file),
              "display-none": (wine_display_none,), "cut": (wine_cut,), "filter-linear": (wine_filter,),
              "filter-sharp": (wine_filter,), "vsync": (wine_vsync,), "title": (wine_title,), "events": (wine_events,),
              "keys": (wine_keys,), "changes": (wine_changes,), "script": (wine_script,), "held": (wine_held,),
              "held-old": (wine_held,), "held-pc": (wine_held,)}
WINE_CLOSES = ("close", "close-held", "close-held-old", "close-stuck")


def wait_until(ready, step):
    """Poll every step seconds until ready or STANDS_STILL seconds of sleep have elapsed."""
    waited = 0.0
    while waited < STANDS_STILL and not ready():
        time.sleep(step)
        waited += step


class WineModes:
    """the modes of the Windows test under Wine, one after another: each a program on a desktop of Wine's own"""

    def __init__(self, wine, exe, out, env, log, linux_done):
        self.wine, self.exe, self.out, self.env, self.log, self.linux_done = wine, exe, out, env, log, linux_done
        self.checks, self.notes, self.desktop = [], [], "port-window-test-%d" % os.getpid()

    @staticmethod
    def words(mode):
        """the test program's own word for a mode, and what comes after its results' file"""
        if mode.startswith("walk"):
            # the walk key at the default half, and at a quarter
            # by the setting; the value a held key must then give
            return "walk", " %d" % walk_value(0.25 if mode == "walk-quarter" else 0.5)
        if mode.startswith("text-window-"):
            # how the text window comes in front
            return "text-window", " " + mode[len("text-window-"):]
        if mode in HELD_MODES and mode != "close-stuck":
            return ("close", " held") if mode.startswith("close") else ("held", " pc" if mode == "held-pc" else "")
        # filter-linear and filter-sharp use the program's filter mode.
        # The setting supplies the filter name. vsync uses its frames mode with the wait asked for.
        return "filter" if mode.startswith("filter-") else "frames" if mode == "vsync" else mode, ""

    def file_path(self, mode, suffix):
        """Return a mode's output path, keeping any +own suffix in its name."""
        return self.out / (mode + suffix)

    def settings(self, mode, own):
        """the settings a mode is started with; own: with the window's own thread"""
        def script(name, text):
            (self.out / name).write_text(text)
            return windows_path(self.out / name)
        more = {}
        if mode.startswith("filter-"):
            more = {"HALO2_PORT_WINDOW_FILTER": mode[len("filter-"):]}
        elif mode == "wide":
            more = {"HALO2_PORT_WIDESCREEN": "1", "HALO2_PORT_WINDOW_SCALE": "3"}
        elif mode == "stretch":
            more = {"HALO2_PORT_WINDOW_FIT": "stretch", "HALO2_PORT_WINDOW_SCALE": "3"}
        elif mode in ("scale-auto", "display-fail", "display-none"):
            more = {"HALO2_PORT_WINDOW_SCALE": "auto"}
        elif mode in ("title", "answer"):
            more = {"HALO2_PORT_WINDOW_TITLE_RATE": "1"}
        elif mode == "events":
            # the title's rate on, a line of counts every 40 frames
            more = {"HALO2_PORT_WINDOW_TITLE_RATE": "1", "HALO2_PORT_WINDOW_COUNTS": "40"}
        elif mode == "frames" or mode in HELD_MODES:
            # (frames: 103 of them, with a line of counts every 50, the frame rate
            # by the Windows clock)
            more = {"HALO2_PORT_WINDOW_COUNTS": "50"}
        elif mode == "vsync":
            more = {"HALO2_PORT_WINDOW_COUNTS": "50", "HALO2_PORT_WINDOW_VSYNC": "1"}
        elif mode == "script":
            more = {"HALO2_PORT_GAMEPAD_SCRIPT": script("gamepad-script.txt", SCRIPT_LINES)}
        elif mode in ("pc", "pc-old", "pc-refused"):
            more = {"HALO2_PORT_WINDOW_MAP": PC_MAP, "HALO2_PORT_WINDOW_MENU_MAP": "a:w"}
        elif mode == "changes":
            more = {"HALO2_PORT_WINDOW_MAP": CHANGES, "HALO2_PORT_WINDOW_MENU_MAP": MENU_CHANGES}
        elif mode == "walk-quarter":
            more = {"HALO2_PORT_WINDOW_WALK": "0.25"}
        elif mode == "keys":
            # the key script the Linux test runs, by its Windows path
            more = {"HALO2_PORT_WINDOW_KEY_SCRIPT": script("keys-key-script.txt", keys_scripts()[1])}
        if mode in ("frames", "no-display"):
            # the window's state at the first frame, in a file
            # named by its Windows path
            state = self.file_path(mode, ".state")
            state.unlink(missing_ok=True)
            more[STATE_SETTING] = windows_path(state)
        if own:
            more["PORT_WINDOW_TEST_SETTLE"] = "1"
        thread = HELD_MODES.get(mode, None if own else "0")
        if thread:
            more["HALO2_PORT_WINDOW_THREAD"] = thread
        return dict(self.env, **more)

    def start(self, given, where):
        """Starts one mode of the Windows test under Wine and returns without waiting.
        given is the mode's name. OWN at its end requests the window's own thread and waits for it.
        Some held modes use that thread without OWN.
        where holds the words of Wine's command that put the program on a desktop, or none.
        Returns (given, the mode without OWN, the command, the process) for finish.
        The program ends itself (its watchdog at the latest), and finish waits for it"""
        own = given.endswith(OWN)
        mode = given[:-len(OWN)] if own else given
        batch = self.file_path(given, ".bat")
        output = self.file_path(given, ".out")
        errors = self.file_path(given, ".err")
        status = self.file_path(given, ".status")
        word, more = self.words(mode)
        batch.write_text('@echo off\r\n"%s" %s "%s"%s 2> "%s"\r\necho status %%errorlevel%% > "%s"\r\n' % (
            windows_path(self.exe), word, windows_path(output), more, windows_path(errors), windows_path(status)))
        for path in (output, errors, status):
            path.unlink(missing_ok=True)
        cmd = [self.wine] + where + ["cmd", "/c", windows_path(batch)]
        with self.file_path(given, ".wine.out").open("wb") as o, self.file_path(given, ".wine.err").open("wb") as e:
            process = subprocess.Popen(cmd, cwd=ROOT, env=self.settings(mode, own), stdin=subprocess.DEVNULL, stdout=o, stderr=e)
        return given, mode, cmd, process

    def finish(self, started):
        """Waits for one mode and returns the test program's result text.
        Saves the checks and notes under the name used to start the mode."""
        given, mode, cmd, process = started

        def read(suffix):
            path = self.file_path(given, suffix)
            return path.read_text(errors="replace").replace("\r", "") if path.exists() else ""

        status_file = self.file_path(given, ".status")
        wait_until(status_file.exists, 0.5)
        time.sleep(STATUS_SETTLE_SECONDS)
        try:
            process.wait(timeout=60)
        except subprocess.TimeoutExpired:
            self.notes.append("windows under Wine, %s: Wine's command had not returned 60 s after the program's status "
                              "(left running)" % given)
        m = re.search(r"status (-?\d+)", read(".status"))
        r = WineResult(mode, read(".out"), read(".err"), int(m.group(1)) & 0xffffffff if m else None, self.out, [],
                       self.linux_done)
        self.log.append("$ %s\n%s%s(status %s)" % (" ".join(cmd), r.text, r.said, r.status))
        checks = self.results(r)
        checks += wine_session_end(r) if mode == "session-end" else wine_close(r) if mode in WINE_CLOSES else wine_own_end(r)
        for reads in WINE_READS.get(mode, ()):
            checks += reads(r)
        self.checks += [(state, part, what.replace(mode + ": ", given + ": ", 1)) for state, part, what in checks]
        self.notes += [what.replace(", %s: " % mode, ", %s: " % given, 1) for what in r.notes]
        return r.text

    @staticmethod
    def results(r):
        """the test program's own checks and notes"""
        checks = []
        # Skip the failure message that the program can reach only if it
        # continues past the expected exit. wine_close and wine_session_end
        # check that the message is absent along with the exit status.
        never = "the program ended at the close" if r.mode in WINE_CLOSES else \
            "the program ended before the answer" if r.mode == "session-end" else None
        for state, part, what in re.findall(r"^(PASS|FAIL|NOTE) (\S+) (.*)$", r.text, re.M):
            if state == "NOTE":
                r.notes.append("windows under Wine, %s: %s" % (r.mode, what))
            elif not never or never not in "%s %s" % (part, what):
                checks.append((state, "windows", "%s: %s" % (r.mode, what)))
        return checks

    def once(self, mode):
        """one run of a mode"""
        # the modes with a window: a desktop of Wine's own with no display
        # driver; no-display: Wine's ordinary desktop, which has no display here
        where = [] if mode == "no-display" else ["explorer", "/desktop=%s,800x600,null" % self.desktop]
        started = self.start(mode, where)
        return self.beside_another(mode, started) if mode.startswith("fullscreen-display") else self.finish(started)

    def beside_another(self, mode, started):
        """Starts a second Wine program while the first holds its window full screen.
        The second desktop has a different size. When a program starts in the same
        Wine prefix, the first program can briefly read the other desktop's size.
        Collects checks from both runs and returns the first program's result text.
        See docs/desktops.md, "Full screen and the display's size"."""
        result, status_file = self.file_path(mode, ".out"), self.file_path(mode, ".status")
        holds = lambda: result.exists() and "hold begins" in result.read_text(errors="replace")
        wait_until(lambda: status_file.exists() or holds(), 0.2)
        other = None
        if holds():
            time.sleep(SECOND_DESKTOP_DELAY_SECONDS)
            other = self.start("display", ["explorer", "/desktop=%s-other,1600x900,null" % self.desktop])
        text = self.finish(started)
        if other:
            self.finish(other)
        else:
            self.checks.append(("FAIL", "windows", "fullscreen-display: the hold began, so the second program could "
                                                   "start during it"))
        return text

    def every(self):
        """Runs each requested Wine mode and retries failed checks only if the main program logs a MOMENT.
        For fullscreen-display, a check in either program can fail, but only the first program's MOMENT lines count.
        While another program in the same Wine prefix starts, the shared display can report no size for
        30 to 150 ms. Wine can shrink a window it places then to nothing (docs/desktops.md, "Full screen
        and the display's size"). The test program logs a MOMENT when it starts without a size
        or loses a size. If it starts without one, it also logs the first size it gets.
        The display polling thread writes at most 50 such lines.
        The close test can also log a MOMENT if the pointer's clipping rectangle is empty at exit.

        Each retry notes the first failed check. WINE_TRIES limits the total runs per mode. The folder is the
        test's own (wine_checks), so only its own programs make such moments."""
        checks, notes = self.checks, self.notes
        for mode in filter(asked_for, WINE_MODES):
            for tried in range(1, WINE_TRIES + 1):
                checks_before, notes_before = len(checks), len(notes)
                moments = len(MOMENT_RE.findall(self.once(mode)))
                failed = [what for state, _, what in checks[checks_before:] if state != "PASS"]
                if not failed or not moments or tried == WINE_TRIES:
                    break
                del checks[checks_before:], notes[notes_before:]
                notes.append("windows under Wine, %s: run again (run %d of at most %d): %d checks failed in a run in which "
                             "the display Wine's programs share read no size %d time%s; the first: %s" % (
                                 mode, tried + 1, WINE_TRIES, len(failed), moments, "" if moments == 1 else "s", failed[0]))


def wine_checks(probe, win_objs, log, linux_done):
    """Builds the Windows test and runs its modes under Wine with no display (--wine).
    Returns (checks, notes, why skipped or None).
    probe is the module port/probe.py. win_objs lists the window's objects compiled for Windows.
    log takes each command and its output. linux_done is an event, set once the Linux runs are over."""
    wine, why_not = probe.wine_ready()
    tools = probe.windows_tools()
    dll_dir = probe.windows_dll_dir(argparse.Namespace(windows_dlls=None))
    if not wine:
        return [], [], why_not
    if not tools or not dll_dir:
        return [], [], "needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and Wine's folder of 32-bit DLLs"
    out = OUT / "wine"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    own, shared, wrong = wine_objects(probe, win_objs, out, log)
    libraries, wrong = (None, wrong) if wrong else wine_libraries(tools, dll_dir, own + shared, out, log)
    if not libraries:
        return [("FAIL", "windows", wrong)], [], None
    exe = out / "window_test_windows.exe"
    p = wine_link(tools, probe, exe, own + shared, libraries, log, ["/WRAP:port_host_clock_gettime"])
    if p.returncode != 0 or not exe.exists():
        return [("FAIL", "windows", "the Windows test did not link: %s" % (p.stdout + p.stderr).strip()[-1500:])], [], None
    env = dict(wine_environment(), WINEPREFIX=str(test_wine_folder.own_prefix(test_wine_folder.callers_prefix(), out / "prefix")))
    modes = WineModes(wine, exe, out, env, log, linux_done)
    modes.checks.append(("PASS", "windows", "the Windows test links with the window's objects, the runtime's host layer and "
                         "the port's Windows start-up (%s)" % WINE_C_LIBRARY))
    with test_wine_folder.kept_up(wine, env):
        modes.checks += wine_alone(probe, tools, own, shared, libraries, wine, out, env, log)
        modes.every()
    return modes.checks, modes.notes, None
