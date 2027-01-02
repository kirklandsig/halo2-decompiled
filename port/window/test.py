#!/usr/bin/env python3
"""port/window/test.py: builds the port's window (port/window/*.c) as port/link.py does, builds its test program
(window_test.cpp) as a game object, links the two with the runtime's host code and runs each mode of the test in a
process of its own. From the top of the tree, with Python 3 and clang:

    python3 port/window/test.py                      # the default Linux runs
    python3 port/window/test.py --wine               # the Windows program under Wine too (wine_test.py)
    python3 port/window/test.py --only keys,screen   # these runs or parts alone, with what they need
    python3 port/window/test.py --frame-file FILE    # also show a frame file of the graphics device

README.md ("Tests") has a table of the modes. No window ever reaches a display. The Linux program has a fresh runtime
folder and no display named in its environment. It opens windows on the off-screen or dummy driver. Wine has no display
driver. Without the 32-bit window library the modes that need it are reported as skipped and the rest must pass.
Output: build/port/window/ (the objects, the programs, each mode's output, summary.txt).

Start at main for the build and the order of the tests. linux_runs lists the Linux modes.
run_mode starts one process and reads its checks. made_up_runs builds and runs separate
programs that simulate the window library, the window system or the game."""

import argparse
import concurrent.futures
import fnmatch
import importlib.util
import os
import re
import signal
import subprocess
import sys
import threading

sys.dont_write_bytecode = True              # (no compiled copies left in port/window)
from demo_test import demo_checks  # noqa: E402
from test_tools import (ABSENT_LIBRARY, asked_for, CHANGES, MENU_CHANGES, changes_check, driver_settings, environment, EVENTS_RE,
    frame_lines, FRAME_RE, frame_summary, key_states_differ, KEYS_ALONE, KEYS_REFUSED, keys_scripts, KEYS_TWINS, literal,
    ONLY, ONLY_USED, OUT, PARTS, RATE_RE, REFRESH_HANDOVER, ROOM_CASES, ROOT, run, SAFE_DRIVERS, SCRIPT_FOUR_PADS,
    SCRIPT_LINES, state_said, STATE_SETTING, symbols, TEST_MAP, TEST_ROOM, walk_value, WINDOW, WINDOW_ON,
    windows_cc)  # noqa: E402
from wine_test import wine_checks  # noqa: E402

sys.path += [str(ROOT / "port"), str(ROOT / "tools")]
import source_tree  # noqa: E402  (tools/source_tree.py)
import test_settings  # noqa: E402  (port/test_settings.py)

# the window's host code: the host's own 32-bit ABI, the stack realigned on
# entry (the game's code keeps it 4-byte aligned, as Microsoft's ABI does),
# floating point in the SSE registers as in the default Linux build
# of the window (not the x87 stack, clang's default for this target).
# A literal list: the port's link reads it (port/linker/commands.py, folder_c_command)
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-g", "-mstackrealign", "-msse2",
              "-mfpmath=sse", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Iport/platform"]
LINK = ["clang", "--target=i686-linux-gnu", "-no-pie"]
GAME_STD = "gnu++11"
LIBRARY = "libSDL2-2.0.so.0"
# the library's names, none of which an object may import: window_library_calls.c
# loads the library where it is there
LOADED_NAME_RE = re.compile(r"^(?:__imp_)?_?(SDL_\w+)(?:@\d+)?$")
# the system's calls that window_system_calls.c looks up by name while it runs: four
# that are newer than the oldest Windows the program starts on, and wine_get_version,
# which only Wine has. The other system calls are imported.
LOOKED_UP = {"SetProcessDpiAwarenessContext", "GetDpiForWindow", "GetDpiForSystem", "AdjustWindowRectExForDpi",
             "wine_get_version"}
# the ways to hear keys that are another program's, which no file may name
OTHERS_KEYS_RE = re.compile(r"GetAsyncKeyState|SetWindowsHook|RegisterHotKey|GetKeyboardState")
# the Linux test program counts clock reads and mutex locks on the calling
# thread (window_test_calls.c). The linker wraps two clock names and one lock name.
TEST_CALLS = "window_test_calls.c"
TEST_WRAPPED = ("clock_gettime", "__clock_gettime64", "pthread_mutex_lock")
# the game's side of the aim mode: made-up records under mouse_look.cpp, and
# the one function of the game's own that it calls there (its file has others,
# which the linker leaves out)
TEST_AIM = ("port/window/window_test_aim.cpp", source_tree.path_of("player_control_view.cpp"))
# the window library with a renderer that
# can fail for a while (window_test_lost.c), on Linux
TEST_LOST = "window_test_lost.c"
# two 32-bit Linux programs with stand-ins so a call can fail when a
# check needs it (made_up_runs): the library backend and the common part, on
# a made-up window library and clock; the Windows backend's files, on a
# made-up window system.
TEST_LIBRARY = "window_test_library.c"
TEST_SYSTEM = "window_test_system.c"
# long random walks of a made-up player over each backend, always from the
# same seeds: the window system's with each way of taking its messages, the
# library's with a renderer and on the window's own surface
TEST_WALK = "window_test_walk.c"
TEST_LIBRARY_WALK = "window_test_library_walk.c"
WALK_STEPS = 1500
WALK_SEEDS = {"walk": (1, 2, 3, 4, 5, 6), "library_walk": (1, 2, 3)}
TEST_LIBRARY_WRAPPED = ("clock_gettime", "dlopen", "dlsym", "dlclose", "dlerror", "stat")
# the map lines of the map mode: a gamepad's line (left alone), a first
# keyboard line, then the one that rules, with three parts that bind
# nothing (guide:h, space, y:nosuchkey), and a line for Windows alone
MAP_LINES = "\n".join([
    "03000000de2800000112000001000000,Some pad,a:b0,b:b1,platform:Linux,",
    "keyboard,first,a:space,",
    "keyboard,test map,a:k,start:enter,+leftx:right,b:key6,righttrigger:mouse5,righty:mousey~,guide:h,"
    "space,y:nosuchkey,platform:Linux,",
    "keyboard,for Windows,a:w,platform:Windows,"])
# the walk mode's maps: another walk key (caps lock, position 57) with the
# mouse's motion on the element too, which binds nothing; and no walk key
WALK_MAP = "keyboard,walk test,-lefty:w,+lefty:s,-leftx:a,+leftx:d,walk:capslock,walk:mousex,-righty:i,+rightx:l," \
           "a:space,dpup:up,righttrigger:mouseleft,"
WALK_MAP_NONE = "keyboard,no walk,-lefty:w,+lefty:s,-leftx:a,+leftx:d,-righty:i,+rightx:l,a:space,dpup:up," \
                "righttrigger:mouseleft,"
WALK_REFUSED = ("2", "0", "half", "-0.5", "0.5x")
MAP_FILE_LINES = "# a keyboard map: the last keyboard line rules\nkeyboard,early,x:e,\nkeyboard,file map,x:a,\n"


def key_state_checks():
    """Check how key_states_differ compares two made-up runs.
    The read counts, buttons and stick positions set by keys must match.
    Below full stick travel, a mouse movement may be one read early or late."""
    rest, right, up = ((("0000", "0" * 16, 0, 0) + axes) for axes in ((0, 0), (20883, 0), (0, 14941)))
    key, end = ("0000", "ff" + "0" * 14, 0, 0, 0, 0), ("0000", "0" * 16, 0, 0, 32767, 0)
    ours = [rest] * 3 + [key] * 2 + [rest] * 3 + [end] * 2 + [rest] * 3 + [right] * 5 + [rest] * 3 + [up] * 5 + [rest] * 2
    speed, turn = ours.index(right), ours.index(up)

    def changed(reads):
        """Copy our run and replace the states at the given read numbers."""
        made = list(ours)
        for number, state in reads.items():
            made[number] = state
        return made

    cases = [("the same reads", ours, True),
             ("a speed that begins one read late", changed({speed: rest}), True),
             ("one that ends one read late", changed({speed + 5: right}), True),
             ("both speeds one read early", changed({speed - 1: right, speed + 4: rest,
                                                     turn - 1: up, turn + 4: rest}), True),
             ("a speed two reads late", changed({speed: rest, speed + 1: rest}), False),
             ("another speed", changed({speed + 2: ("0000", "0" * 16, 0, 0, 20000, 0)}), False),
             ("a gap in a speed", changed({speed + 2: rest}), False),
             ("a key one read late", changed({3: rest}), False),
             ("a stick's end from a key one read late", changed({8: rest}), False),
             ("one read fewer", ours[:-1], False)]
    wrong = [what for what, theirs, passes in cases if (key_states_differ(ours, theirs) is None) != passes]
    return [("PASS" if not wrong else "FAIL", "keys", "the comparison of two runs' reads lets a mouse's speed begin or end "
             "one read early or late and nothing else (%d made-up pairs; wrong: %s)" % (
                 len(cases), ", ".join(wrong) or "none"))]


class Checks(list):
    """Collects checks for the runs the user selects.
    For each run outside made_up_runs, run_mode sets dropping on all Checks
    lists. If it skips the run, append and += ignore the checks that follow
    until the flag is cleared. take clears it before adding checks."""
    dropping = False

    def append(self, check):
        if not Checks.dropping:
            list.append(self, check)

    def __iadd__(self, checks):
        if not Checks.dropping:
            list.extend(self, checks)
        return self

    def take(self, checks):
        """Resumes collecting checks and adds results the caller has already filtered."""
        Checks.dropping = False
        list.extend(self, checks)


def load_probe():
    spec = importlib.util.spec_from_file_location("port_probe", ROOT / "port" / "probe.py")
    probe = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(probe)
    return probe


def game_cxx(probe):
    """Returns the compiler's command for a game object: that of port/probe.py with -O1 in place of
    -fsyntax-only. The source at its end is left out, so the caller adds the source and the output."""
    settings = argparse.Namespace(compiler="clang", cc="fastcall", std=GAME_STD, target="msvc-elf",
                                  compat="port/compat", platform="port/platform", host_dirs=[], game_build=True)
    cmd = probe.command(settings, "-", OUT)
    return [c for c in cmd[:-1] if c != "-fsyntax-only"] + ["-O1"]


def window_sources():
    return sorted(p for p in WINDOW.glob("*.c") if "_test" not in p.name)


def window_files(*without):
    """Lists the window's C source files for the compiler, leaving out the tests and any files
    whose names match the given names or patterns."""
    return ["port/window/" + p.name for p in window_sources()
            if not any(fnmatch.fnmatch(p.name, pattern) for pattern in without)]


def build(log):
    """Build the Linux test program from the runtime, window and test objects.
    Skip linking if any compilation fails. Return the program path, the window
    object paths, the list of problems and the probe module."""
    probe = load_probe()
    problems = []
    objs = []
    (OUT / "obj").mkdir(parents=True, exist_ok=True)
    runtime_cc = literal(ROOT / "port" / "runtime" / "test.py", "RUNTIME_CC")
    for src in sorted((ROOT / "port" / "runtime").glob("*.c")):
        if "_test" in src.name:
            continue
        obj = OUT / "obj" / ("runtime_" + src.stem + ".o")
        p = run(runtime_cc + ["-c", src.relative_to(ROOT).as_posix(), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("the runtime's %s did not compile" % src.name)
        objs.append(str(obj))
    compat = ROOT / "port" / "compat" / "msvc_runtime.c"
    if compat.exists():
        obj = OUT / "obj" / "compat_msvc_runtime.o"
        p = run(["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-c", str(compat), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("the compiler layer's msvc_runtime.c did not compile")
        objs.append(str(obj))
    window_objs = []
    for src in window_sources():
        obj = OUT / "obj" / ("window_" + src.stem + ".o")
        p = run(RUNTIME_CC + ["-Werror", "-c", src.relative_to(ROOT).as_posix(), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("%s did not compile for Linux: %s" % (src.name, p.stderr.strip()[-600:]))
        window_objs.append(str(obj))
    # the test's counts of the host's clock reads and lock
    # takings on the calling thread (window_test_calls.c), through the
    # linker's wrapping of the three names (TEST_WRAPPED)
    calls_obj = OUT / "obj" / "window_test_calls.o"
    p = run(RUNTIME_CC + ["-Werror", "-c", "port/window/" + TEST_CALLS, "-o", str(calls_obj)], log)
    if p.returncode != 0:
        problems.append("%s did not compile: %s" % (TEST_CALLS, p.stderr.strip()[-600:]))
    test_obj = OUT / "obj" / "window_test.o"
    p = run(game_cxx(probe) + ["-Iport/runtime", "-c", "port/window/window_test.cpp", "-o", str(test_obj)], log)
    if p.returncode != 0:
        problems.append("window_test.cpp did not compile: %s" % p.stderr.strip()[-1500:])
    aim_objs = []
    for src in TEST_AIM:
        aim_objs.append(str(OUT / "obj" / (os.path.basename(src) + ".o")))
        p = run(game_cxx(probe) + ["-ffunction-sections", "-c", src, "-o", aim_objs[-1]], log)
        if p.returncode != 0:
            problems.append("%s did not compile: %s" % (src, p.stderr.strip()[-1500:]))
    exe = OUT / "window_test"
    if not problems:
        wrap = ["-Wl,--wrap=" + name for name in TEST_WRAPPED]
        p = run(LINK + wrap + ["-Wl,--gc-sections", str(test_obj), str(calls_obj)] + aim_objs + window_objs + objs +
                ["-lm", "-lpthread", "-ldl", "-o", str(exe)], log)
        if p.returncode != 0:
            problems.append("the test did not link: %s" % p.stderr.strip()[-1500:])
    return exe, window_objs, problems, probe


def windows_build(probe, log):
    """the window's C files compiled for Windows: (objects, problems)"""
    objs, problems = [], []
    (OUT / "windows").mkdir(parents=True, exist_ok=True)
    for src in window_sources():
        obj = OUT / "windows" / (src.stem + ".obj")
        p = run(windows_cc(probe) + ["-c", src.relative_to(ROOT).as_posix(), "-o", str(obj)], log)
        if p.returncode != 0:
            problems.append("%s did not compile for Windows: %s" % (src.name, p.stderr.strip()[-600:]))
        objs.append(str(obj))
    return objs, problems


def names_check():
    """Checks that the player's texts name the buttons and keys that window_map.c knows. Returns one check.
    The action, button and key tables of docs/controls.md must have every name and no other. The player's page
    (port/link/player_page.py) may leave names out but must have no other. Single letters, digits and
    numbered keys are not compared, as the texts give them as ranges."""
    code = (WINDOW / "window_map.c").read_text()
    known = {name for pair in re.findall(r'\{"([^"]+)", "([^"]+)"\}', code) for name in pair} | \
        set(re.findall(r'\{"(\w+)", PORT_WINDOW_\w+, \w+\}', code)) | set(re.findall(r'\(key\.at, key\.length, "(\w+)"\)', code))
    numbered = re.compile(r"[a-z0-9]|f\d+|kp\d|key(N|\d+)")      # (told as "a to z" and the like)
    guide = (WINDOW / "docs" / "controls.md").read_text()
    guide = guide[guide.index("| Name | What the key does |"):guide.index("The key for the full screen can be no button's")]
    told = {name.rstrip("~") for name in re.findall(r"`([^` :]+)`", guide) if not name.startswith("HALO2_")}      # (back:none is a pair)
    told |= {name.replace("leftstick", "rightstick") for name in told if name.startswith("leftstick")}      # ("the same with rightstick")
    page = (ROOT / "port" / "link" / "player_page.py").read_text()
    page = page[page.index("    The buttons    a, b,"):page.index("When a key does not do what you wrote")]
    page = {word for word in re.findall(r"\w+", re.sub(r"\([^)]*\)|The (buttons|keys)|the same", "", page)) if word not in ("to", "and", "with")}
    wrong = sorted({name for name in known ^ told if not numbered.fullmatch(name)} | {name for name in page - known if not numbered.fullmatch(name)})
    return ("PASS" if known and page and not wrong else "FAIL", "screen", "the names of the buttons and keys are the same in window_map.c, "
            "in the guide and on the player's page (%d; others: %s)" % (len(known), ", ".join(wrong) or "none"))


def default_signals():
    """Give each test program the default actions for interrupt and termination.
    Call this once before starting the first test program. A new program loses
    an installed signal handler but keeps ignoring a signal that was ignored.
    A shell script that starts test.py in the background can leave it ignoring
    interrupts. The modes that send an interrupt would then test the shell's
    choice instead of the window's behavior."""
    signal.signal(signal.SIGINT, signal.default_int_handler)
    signal.signal(signal.SIGTERM, signal.SIG_DFL)


def label_checks(checks, part, label):
    """Prefix only the checks for this part with the run's label."""
    return [(state, group, "%s: %s" % (label, what) if group == part else what) for state, group, what in checks]


def title_runs(exe, driver_settings, log):
    """the title mode's five runs (docs/picture.md, "The frame rate in the
    title"): HALO2_PORT_WINDOW_TITLE_RATE=1 on the dummy and the off-screen
    drivers, unset, 0, and a word that is neither, with the window's lines
    of each: (checks, notes). driver_settings(name) gives a run's environment for a
    driver"""
    checks, notes = Checks(), []
    for label, name, value in (("title-dummy", "dummy", "1"), ("title-offscreen", "offscreen", "1"),
                               ("title-off", "dummy", None), ("title-0", "dummy", "0"), ("title-word", "dummy", "yes")):
        extra = dict(driver_settings(name))
        if value is not None:
            extra["HALO2_PORT_WINDOW_TITLE_RATE"] = value
        c, out, err = run_mode(exe, label, ["title"], extra, log)
        checks += label_checks(c, "title", label)
        notes += ["%s: %s" % (label, line[len("NOTE title: "):]) for line in out.splitlines()
                  if line.startswith("NOTE title: ") and " titles with a rate" in line]
        lines = window_lines(err)
        said = [line for line in lines if "HALO2_PORT_WINDOW_TITLE_RATE is not" in line]
        checks.append(("PASS" if len(said) == (1 if value == "yes" else 0) else "FAIL", "title",
                       "%s: %s" % (label, "one line says the word is not 0 or 1 (and the title shows no rate)"
                                   if value == "yes" else "no line of the setting's")))
        lacking = [line for line in lines if "call to set the window's title" in line]
        checks.append(("PASS" if not lacking else "FAIL", "title",
                       "%s: no line says the library lacks the call that sets the title" % label))
        opening = [line for line in lines if "keyboard and mouse map" in line]
        named = len(opening) == 1 and ", the game's frame rate in its title; keyboard and mouse map" in opening[0]
        checks.append(("PASS" if len(opening) == 1 and named == (value == "1") else "FAIL", "title",
                       "%s: the opening line %s" % (label, "names the frame rate in the title" if value == "1" else
                                                    "names no frame rate in the title")))
    return checks, notes


def vsync_runs(exe, driver_settings, offscreen_auto, accelerates, on_3, log):
    """the vsync mode's six runs and the checks of their lines: (checks,
    notes). driver_settings(name) gives a run's environment for a driver. ON_3: SDL 2
    is a layer over SDL 3, whose clock has a rate of its own where the
    display's is not known, as with the off-screen driver"""
    checks, notes = Checks(), []
    # the wait for the display's refresh (docs/picture.md, "Waiting for
    # the display's refresh"): the library's software renderer
    # waits by its own clock. The test checks that it waits long
    # enough for the refresh rate except with the offscreen driver
    # and SDL 2 over SDL 3 together. The off-screen driver's
    # accelerated renderer, if available, takes the wait. Its
    # handover is timed without a refresh-rate check. The surface
    # has no wait (one line). Off and an unknown word wait for
    # nothing. The opening line names the wait and the rate the
    # window told, and the counts line gives the hand-over time for
    # renderers that accept the wait. The field appears only when
    # the player asks for the wait.
    for label, name, setting, value, expect, refresh, timed, said in (
            ("vsync-software-dummy", "dummy", "software", "1", "software", "waits", "1", None),
            ("vsync-software-offscreen", "offscreen", "software", "1", "software", "waits", "0" if on_3 else "1", None),
            ("vsync-accelerated", "offscreen", None, "1", offscreen_auto,
             "waits" if accelerates else "none", "0",
             None if accelerates else "the window's surface cannot wait for the display's refresh"),
            ("vsync-surface", "dummy", "surface", "1", "none", "none", "0",
             "the window's surface cannot wait for the display's refresh"),
            ("vsync-off", "dummy", "software", "0", "software", "none", "0", None),
            ("vsync-unknown", "dummy", "software", "yes", "software", "none", "0",
             "HALO2_PORT_WINDOW_VSYNC is not 0 or 1; no wait for the display's refresh")):
        extra = dict(driver_settings(name), HALO2_PORT_WINDOW_SCALE="2", HALO2_PORT_WINDOW_RENDERER=setting,
                     HALO2_PORT_WINDOW_VSYNC=value, HALO2_PORT_WINDOW_COUNTS="10", WINDOW_TEST_RENDERER=expect,
                     WINDOW_TEST_REFRESH=refresh, WINDOW_TEST_REFRESH_TIMED=timed)
        c, out, err = run_mode(exe, label, ["vsync"], extra, log)
        checks += label_checks(c, "vsync", label)
        notes += ["%s: %s" % (label, line[12:]) for line in out.splitlines() if line.startswith("NOTE vsync: ")]
        lines = window_lines(err)
        opening = [line for line in lines if "keyboard and mouse map" in line]
        rate = re.search(r"waits (\d) at (\d+) Hz", out)
        hertz = int(rate.group(2)) if rate else -1
        words = ", waiting for the display's refresh%s;" % (" (%d Hz)" % hertz if hertz > 0 else "")
        checks.append(("PASS" if len(opening) == 1 and rate and (words in opening[0]) == (refresh == "waits") and
                       ("refresh" in opening[0]) == (refresh == "waits") else "FAIL", "vsync",
                       "%s: the opening line %s" % (label, "names the wait and the rate the window told (%s)" % (
                           "%d Hz" % hertz if hertz > 0 else "none") if refresh == "waits" else
                           "says nothing of a wait")))
        # the wait's own lines: the opening and the counts apart
        own = [line for line in lines if ("refresh" in line or "VSYNC" in line) and line not in opening and
               " frames shown (" not in line]
        checks.append(("PASS" if (len(own) == 1 and said in own[0] if said else not own) else "FAIL", "vsync",
                       "%s: %s" % (label, "one line says so (%s)" % said if said else "no line of the wait's")))
        counts = [line for line in lines if " frames shown (" in line]
        waiting = [re.search(r"showing ([\d.]+) ms a frame[ ,].*" + re.escape(REFRESH_HANDOVER) +
                             r"([\d.]+) ms a frame$", line) for line in counts]
        waiting = [(float(m.group(1)), float(m.group(2))) for m in waiting if m]
        checks.append(("PASS" if len(counts) == 3 and len(waiting) == (3 if value == "1" else 0) and
                       all(wait <= show for show, wait in waiting) else "FAIL",
                       "vsync", "%s: the counts lines (3) %s" % (
                           label, "give the hand-over time with the refresh wait accepted, within the "
                                  "showing's (%s)" % ", ".join("%.3f of %.3f ms" % (wait, show)
                                                                for show, wait in waiting)
                           if value == "1" else "say nothing of a wait")))
    return checks, notes


def run_mode(exe, label, args, extra, log, expect_signal=None):
    """Run one test mode and return its checks, standard output and standard error.
    Require a check even when a signal is expected. Otherwise also require status zero and a final done 0.
    For a mode the user skips or an unavailable library (exe is None), return an empty list and two empty strings.
    Checks then ignores results until collection resumes.
    made_up_runs selects its own modes before running them in parallel, so those
    runs leave the shared Checks flag alone."""
    if not label.startswith("made-up-"):
        Checks.dropping = not asked_for(label) or exe is None
        if Checks.dropping:
            return [], "", ""
    env = environment(label, extra)
    try:
        p = subprocess.run([str(exe)] + args, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace",
                           timeout=300)
        out, err, status = p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired as e:
        out = e.stdout.decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        err = e.stderr.decode(errors="replace") if isinstance(e.stderr, bytes) else (e.stderr or "")
        status = "timeout"
    (OUT / (label + ".out")).write_text(out)
    (OUT / (label + ".err")).write_text(err)
    log.append("$ %s %s (%s)\n%s%s" % (exe.name, " ".join(args), label, out, err))
    checks = []
    lines = out.splitlines()
    for line in lines:
        m = re.match(r"^(PASS|FAIL) (\S+) (.*)$", line)
        if m:
            checks.append((m.group(1), m.group(2), m.group(3)))
    if not checks:
        checks.append(("FAIL", "run", "%s: no checks reported" % label))
    elif expect_signal is None:
        checks.append(("PASS" if status == 0 and lines[-1] == "done 0" else "FAIL", "run",
                       "%s: the program ends by itself, every check passed (status %s)" % (label, status)))
    else:
        checks.append(("PASS" if status == -expect_signal else "FAIL", "close",
                       "%s: the program ends by the interrupt signal, as at Ctrl+C (status %s)" % (label, status)))
    return checks, out, err


def window_lines(err):
    return [line for line in err.splitlines() if line.startswith("port window: ")]


def state_file(label):
    """Remove the mode's previous state file if it exists and return its path."""
    path = OUT / (label + ".state")
    if path.exists():
        path.unlink()
    return path


# Read the window's line "unanswered", which follows the line of the events
# by part (EVENTS_RE in test_tools.py). A taking is one turn in which the
# window calls the backend's pump. The groups: the longest stretch between
# two takings since the last line and in the run, the stretches of half a
# second or more since the last line and in the run, and the answers within
# frames so far with the seconds in them
UNANSWERED_RE = re.compile(r"^port window: unanswered: the longest stretch between two takings of the events ([\d.]+) s "
                           r"since the last line \(([\d.]+) s in the run\); stretches of half a second or more (\d+) "
                           r"since the last line \((\d+) in the run\); (\d+) answers within frames so far "
                           r"\(([\d.]+) s in them\)$")
# the identical mode: (driver, scale, HALO2_PORT_WINDOW_RENDERER;
# None the default, which takes the off-screen driver's accelerated
# renderer where the host has one)
IDENTICAL_RUNS = (("dummy", "1", "surface"), ("dummy", "2", "surface"), ("dummy", "3", "surface"),
                  ("dummy", "4", "surface"),
                  ("offscreen", "1", "surface"), ("offscreen", "2", "surface"),
                  ("offscreen", "1", None), ("offscreen", "2", None), ("offscreen", "3", None),
                  ("dummy", "1", "software"), ("dummy", "2", "software"))
RATE_NOTE_RE = re.compile(r"^NOTE rate: frames (\d+) to (\d+) took (\d+) us by the test's clock \(a pause of (\d+) us")
RATE_SLACK = 0.006  # two printed decimals and a microsecond of rounding
SUMMARY_NOTE_RE = re.compile(r"^NOTE summary: frame (\d+) rule (\d+) size (\d+) x (\d+) pause (\d+) us")
SUMMARY_RULES = {
    # each rule's blue, green and red at a pixel (window_test_counts.h, summary_frame)
    0: lambda x, y: (0, 0, 0),
    1: lambda x, y: (1 if (x, y) == (5, 7) else 0, 0, 0),
    2: lambda x, y: ((x * 3 + y) & 255, (x ^ y) & 255, (x * y) & 255),
    3: lambda x, y: (1 if (x, y) == (5, 7) else 0, 2 if (x, y) == (6, 7) else 0, 128 if (x, y) == (7, 7) else 0),
}


def summary_checks(out, err):
    """the summary mode: six frames made by rules with a line of counts
    at each. The window's line for each frame is held against this
    script's own numbers for the rule; the same picture with other fourth
    bytes, other room after its rows and the other format must give the
    same pixel counts and checksum. Each timestamp must be less than 5 ms
    from its expected time on the test clock, starting at zero."""
    said = frame_lines(window_lines(err))
    made = [(int(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5)) * 1e-6)
            for m in map(SUMMARY_NOTE_RE.match, out.splitlines()) if m]
    checks = [("PASS" if len(made) == 6 and [line[0] for line in said] == [frame for frame, _, _, _, _ in made] and
               [line[2:4] + line[5:6] for line in said] == [(w, h, w * h) for _, _, w, h, _ in made] else "FAIL",
               "summary", "HALO2_PORT_WINDOW_COUNTS=1 gives a line for each frame with its number, its size and its "
               "pixels (%d lines for %d frames)" % (len(said), len(made)))]
    if len(said) != len(made) or len(made) != 6:
        return checks
    mine = [frame_summary(w, h, SUMMARY_RULES[rule]) for _, rule, w, h, _ in made]
    checks.append(("PASS" if [line[4] for line in said] == [lit for lit, _ in mine] and
                   [lit for lit, _ in mine][:2] == [0, 1] and mine[-1][0] == 3 else "FAIL", "summary",
                   "each line's pixels not black are the frame's: none of a black frame, one of a frame with one "
                   "color byte at 1, three of a frame with three pixels lit in one color byte each (the blue, "
                   "the green, the red), and this script's own count of a pattern's (%s against %s)" % (
                       ", ".join(str(line[4]) for line in said), ", ".join(str(lit) for lit, _ in mine))))
    checks.append(("PASS" if [line[6] for line in said] == [total for _, total in mine] else "FAIL", "summary",
                   "each line's checksum is this script's own for the frame's colors (%s against %s)" % (
                       ", ".join("%08x" % line[6] for line in said), ", ".join("%08x" % total for _, total in mine))))
    same = [i for i, (_, rule, w, h, _) in enumerate(made) if (rule, w, h) == (2, 64, 48)]
    kinds = set((rule, w, h) for _, rule, w, h, _ in made)
    checks.append(("PASS" if len(same) == 2 and said[same[0]][2:] == said[same[1]][2:] and
                   len(set(line[6] for line in said)) == len(kinds) else "FAIL", "summary",
                   "the fourth byte of a pixel, the room after a row and the frame's format do not count (the same "
                   "picture twice: the same line), and each other picture has a checksum of its own (%d pictures, %d "
                   "checksums)" % (len(kinds), len(set(line[6] for line in said)))))
    seconds = [line[1] for line in said]
    pause = made[0][4]
    checks.append(("PASS" if all(abs(t - i * pause) < 0.005 for i, t in enumerate(seconds)) else "FAIL", "summary",
                   "the first frame at zero and the others %.2f s apart on the test clock (%s)" % (
                       pause, ", ".join("%.2f" % t for t in seconds))))
    return checks


def rate_checks(out, err):
    """the rate mode: frames presented a known pause apart with a line of
    counts every 30. Each line's frames a second is held against the
    test's own clock. The first interval begins at the first frame,
    so it includes one fewer pause than the others."""
    said = [(int(m.group(1)), float(m.group(2)), int(m.group(3)))
            for m in map(RATE_RE.match, window_lines(err)) if m]
    took = [(int(m.group(1)), int(m.group(2)), int(m.group(3)) * 1e-6, int(m.group(4)) * 1e-6)
            for m in map(RATE_NOTE_RE.match, out.splitlines()) if m]
    checks = [("PASS" if [(total, last) for total, _, last in said] == [(30, 30), (60, 30), (90, 30)] and
               [(first, to) for first, to, _, _ in took] == [(1, 30), (31, 60), (61, 90)] else "FAIL", "rate",
               "HALO2_PORT_WINDOW_COUNTS=30 gives a line every 30 frames with the frames a second over those 30 "
               "(%d lines for 90 frames)" % len(said))]
    if checks[0][0] != "PASS":
        # other lines than the three expected: nothing to hold the rates against
        return checks
    most = [last / ((last - (1 if i == 0 else 0)) * pause) for i, ((_, _, last), (_, _, _, pause))
            in enumerate(zip(said, took))]
    own = [last / seconds if seconds > 0 else 0.0 for (_, _, last), (_, _, seconds, _) in zip(said, took)]
    checks.append(("PASS" if all(0 < rate <= limit * 1.0001 for (_, rate, _), limit in zip(said, most)) else "FAIL",
                   "rate", "no line gives more frames a second than the pause between the frames allows (%s a "
                   "second, against at most %s)" % (", ".join("%.2f" % rate for _, rate, _ in said),
                                                    ", ".join("%.2f" % limit for limit in most))))
    checks.append(("PASS" if all(abs(rate - mine) <= RATE_SLACK for (_, rate, _), mine in zip(said, own))
                   else "FAIL", "rate",
                   "each line's frames a second agrees with the test's own clock for the same frames (%s against "
                   "%s, within %.3f)" % (", ".join("%.2f" % rate for _, rate, _ in said),
                                          ", ".join("%.2f" % mine for mine in own), RATE_SLACK)))
    return checks


def lost_run(exe, driver_settings, log):
    """Checks when the window keeps the renderer after it loses its device and when the surface
    takes over. window_test_lost.c simulates the loss for mode_lost in window_test_picture.h."""
    if not asked_for("lost") or exe is None:
        return []
    stand_in = OUT / "libwindow_test_lost.so"
    p = run(["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
             "port/window/" + TEST_LOST, "-o", str(stand_in), "-Wl,--no-as-needed", "-l:" + LIBRARY, "-ldl"], log)
    if p.returncode != 0:
        return [("FAIL", "lost", "%s did not build: %s" % (TEST_LOST, p.stderr.strip()[-600:]))]
    c, out, err = run_mode(exe, "lost", ["lost"], dict(driver_settings("offscreen"),
        HALO2_PORT_WINDOW_LIBRARY=str(stand_in), HALO2_PORT_WINDOW_SCALE="2", HALO2_PORT_WINDOW_RENDERER="software"), log)
    said = [line for line in window_lines(err) if "the window's surface draws the frames from now on" in line]
    return c + [("PASS" if len(said) == 1 else "FAIL", "lost",
                 "one line says the renderer was given up, and none the frames it left out before (%d)" % len(said))]


def made_up_runs(window_objs, log):
    """Build and run the selected tests with a simulated library, window system
    or game. Return the checks and notes. The tests cover the key map, room
    in the program's address space, both ways of handling window messages
    and random walks through both backends.
    Run the thread tests for both backends on the host under the compiler's
    race detector. Report a missing detector separately from build errors."""
    # the calls renamed by the compiler for the detector: the linker would
    # hand over the detector's own calls too
    detector = ["clang", "-std=gnu99", "-O1", "-g", "-w", "-fsanitize=thread", "-Iport/platform"]
    builds = {
        "library": RUNTIME_CC + ["-Werror", "-no-pie", "port/window/" + TEST_LIBRARY] + window_objs +
        ["-Wl,--wrap=" + name for name in TEST_LIBRARY_WRAPPED],
        "system": RUNTIME_CC + ["-Werror", "-no-pie", "port/window/" + TEST_SYSTEM],
        "map": RUNTIME_CC + ["-Werror", "-no-pie", "port/window/" + TEST_MAP, "port/window/window_map.c"],
        "room": RUNTIME_CC + ["-Werror", "-no-pie", "port/window/" + TEST_ROOM, "port/window/window_room.c"],
        "walk": RUNTIME_CC + ["-std=gnu99", "-Werror", "-Wno-unused-function", "-no-pie", "port/window/" + TEST_WALK] +
        window_files("window.c", "window_library*"),
        "library_walk": RUNTIME_CC + ["-Werror", "-Wno-unused-function", "-no-pie", "port/window/" + TEST_LIBRARY_WALK] +
        window_objs + ["-Wl,--wrap=" + name for name in TEST_LIBRARY_WRAPPED],
        "library_threads": detector + ["port/window/" + TEST_LIBRARY] + window_files() +
        ["-D%s=__wrap_%s" % (name, name) for name in TEST_LIBRARY_WRAPPED],
        "system_threads": detector + ["port/window/" + TEST_SYSTEM]}
    runs = [("made-up-library", "library", []), ("made-up-map", "map", [str(OUT / "map.txt")])]
    for thread in ("1", "0"):
        runs += [("made-up-system-%s-thread-%s" % (mode, thread), "system", [mode, thread])
                 for mode in ("all", "no-placement", "refused", "wine")]
        runs += [("made-up-keys-%s-thread-%s" % (mode, thread), "walk", ["keys", mode, thread])
                 for mode in ("shifts", "printscreen", "fullscreen", "look")]
    runs += [("made-up-threads", "library_threads", ["threads"]),
             ("made-up-system-threads", "system_threads", ["busy", "1"])]
    runs += [("made-up-room-" + case, "room", [case, setting]) for case, setting in ROOM_CASES]
    runs += [("made-up-walk-%d-thread-%s" % (seed, thread), "walk", [str(seed), str(WALK_STEPS), thread])
             for seed in WALK_SEEDS["walk"] for thread in ("0", "1")]
    runs += [("made-up-walk-wine-%d-thread-%s" % (seed, thread), "walk", [str(seed), str(WALK_STEPS), thread, "wine"])
             for seed in WALK_SEEDS["walk"] for thread in ("0", "1")]
    runs += [("made-up-library-walk-%d-%s" % (seed, way), "library_walk", [str(seed), str(WALK_STEPS), way])
             for seed in WALK_SEEDS["library_walk"] for way in ("surface", "renderer")]
    runs = [r for r in runs if asked_for(r[0])]
    builds = {name: command for name, command in builds.items() if any(r[1] == name for r in runs)}
    checks, notes = [], []

    def build(name):
        exe, said = OUT / ("made_up_" + name), []
        exe.unlink(missing_ok=True)
        return name, exe, run(builds[name] + ["-lpthread", "-ldl", "-o", str(exe)], said), said

    def one(label, name, args):
        said, extra = [], {}
        if name == "room":
            extra = dict({"HALO2_PORT_WINDOW_CLOSE": "now"} if args[0] == "close-now" else {},
                         **({"HALO2_PORT_WINDOW_ROOM": args[1]} if args[1] else {}))
            args = args[:1]
        if name == "walk":
            args, extra = args[:2] + args[3:], {"HALO2_PORT_WINDOW_THREAD": args[2]}
        c, out, err = run_mode(exes[name], label, args, extra, said)
        if name in WALK_SEEDS and args[0] != "keys":
            seed = args[0] + (", " + args[2] if name == "library_walk" else "")
            expected = "seed %s: %d steps, no rule broken" % (seed, WALK_STEPS)
            if ("PASS", "walk", expected) not in c:
                c.append(("FAIL", "walk", "expected " + expected))
        c = [(state, part, "%s: %s" % (label, what)) if part != "run" else (state, part, what)
             for state, part, what in c]
        if name.endswith("_threads"):
            races = err.count("WARNING: ThreadSanitizer: data race")
            c.append(("PASS" if not races else "FAIL", "threads", "%s: the race detector finds no two threads "
                      "at one place of the window's memory (%d)" % (label, races)))
        return c, said

    exes = {}
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for name, exe, p, said in pool.map(build, builds):
            log += said
            if p.returncode == 0:
                exes[name] = exe
            elif name.endswith("_threads") and re.search(
                    r"(?:cannot find|cannot open|no such file or directory:).*libclang_rt\.tsan", p.stderr, re.I):
                notes.append("made-up %s: not run (the compiler has no race detector on this host)" %
                             name.replace("_", ", "))
            else:
                checks.append(("FAIL", "made-up", "the made-up %s did not build: %s" % (name, p.stderr.strip()[-600:])))
        for c, said in pool.map(lambda r: one(*r), [r for r in runs if r[1] in exes]):
            checks += c
            log += said
    return checks, notes


def host_library_link():
    """a link to the host's 32-bit window library (as the system's library
    list gives it) in a folder whose path is long, or None.
    Replaces any file at the link's place."""
    try:
        listing = subprocess.run(["ldconfig", "-p"], capture_output=True, text=True).stdout
    except OSError:
        return None
    path = next((line.split("=>")[-1].strip() for line in listing.splitlines()
                 if line.strip().startswith(LIBRARY + " (") and "64" not in line.split("=>")[0]), None)
    if not path or not os.path.isfile(path):
        return None
    folder = OUT / ("a-folder-whose-name-is-long-enough-to-push-the-rest-of-the-line-out-" * 2)
    folder.mkdir(parents=True, exist_ok=True)
    link = folder / LIBRARY
    if link.is_symlink() or link.exists():
        link.unlink()
    link.symlink_to(path)
    return link


def screen_checks(window_objs, win_objs, checks, probe):
    """what the sources and the objects show with nothing run: nothing of the library imported, no
    system call looked up by name but those of LOOKED_UP, the window's prefixes on strong C names"""
    imported = sorted({s for obj in window_objs + win_objs if os.path.exists(obj) for s in symbols(obj, True)
                       if LOADED_NAME_RE.match(s)})
    checks.append(("PASS" if not imported else "FAIL", "screen",
                   "no object imports a window library's call (%s)" % (", ".join(imported) or "none")))
    texts = {src.name: src.read_text() for src in window_sources()}
    # Expand the optional call list to check the names actually passed to dlsym.
    expand = windows_cc(probe) + ["-E", "-P", "port/window/window_system_calls.c"]
    expanded = subprocess.run(expand, cwd=ROOT, text=True, capture_output=True)
    sources = "".join(texts.values()) + expanded.stdout
    looked_up = set(re.findall(r'dlsym\((?:port_system_(?:user|ntdll)|dlopen\([^()]*\)), "(\w+)"\)', sources))
    checks.append(("PASS" if expanded.returncode == 0 and looked_up == LOOKED_UP else "FAIL", "screen",
                   "the system's calls looked up by name are the four "
                   "of a newer Windows and Wine's own (others: %s)" % (", ".join(sorted(looked_up ^ LOOKED_UP)) or "none")))
    heard = sorted({"%s in %s" % (m, name) for name, text in texts.items() for m in OTHERS_KEYS_RE.findall(text)})
    checks.append(("PASS" if not heard else "FAIL", "screen",
                   "no file asks the system for keys outside the window (%s)" % (", ".join(heard) or "none")))
    checks.append(names_check())
    # The Mac's loader has the window's C files alone. A name that only a .cpp file here defines stays open there,
    # unless it is a name of the game's ("?...") with a weak stand-in, which port/macos/pass/host_bias.cpp leads to the game.
    defined = {s for obj in window_objs if os.path.exists(obj) for s in symbols(obj, False)}
    lacking = sorted({s for obj in window_objs if os.path.exists(obj) for s in symbols(obj, True)
                      if s.startswith("port_window_")} - defined)
    checks.append(("PASS" if not lacking else "FAIL", "screen", "the window's C files call no window function that only the "
                   "game's side defines, which the Mac's loader lacks (%s)" % (", ".join(lacking) or "none")))
    foreign = sorted({s for obj in window_objs if os.path.exists(obj) for s in symbols(obj, False, weak=False)
                      if not re.match(r"port_(window_|library(_|$))", s.lstrip("_"))})
    checks.append(("PASS" if not foreign else "FAIL", "screen", "every name the window defines begins with port_window_ or "
                   "port_library (others: %s)" % (", ".join(foreign) or "none")))
    # (a sign in a name is the compiler's: its texts, its numbers, its weak names)
    foreign = sorted({s.lstrip("_") for obj in win_objs if os.path.exists(obj) for s in symbols(obj, False, weak=False)
                      if not re.match(r"port_(window_|system(_|$))|.*[^\w]", s.lstrip("_"))})
    checks.append(("PASS" if not foreign else "FAIL", "screen", "and in the Windows program with that or with port_system "
                   "(others: %s)" % (", ".join(foreign) or "none")))


def fallback_runs(exe, log, checks):
    """Runs the modes that need no window library, and adds the results to checks: no window asked for, no
    library to open one, and then a state file that cannot be written."""
    state = state_file("off")
    c, out, err = run_mode(exe, "off", ["off"], {STATE_SETTING: str(state)}, log)
    checks += c
    checks.append(("PASS" if not window_lines(err) and not state.exists() else "FAIL", "fallback",
                   "off: the window says nothing when it is not asked for, and writes no state file"))
    state = state_file("no-library")
    c, out, err = run_mode(exe, "no-library", ["no-library"], dict(WINDOW_ON, HALO2_PORT_WINDOW_LIBRARY=ABSENT_LIBRARY,
                                                                   **{STATE_SETTING: str(state)}), log)
    checks += c
    lines = window_lines(err)
    checks.append(("PASS" if len(lines) == 1 and "is not there" in lines[0] else "FAIL", "fallback",
                   "no-library: one line on the standard error says so (%d)" % len(lines)))
    ok, text = state_said(state, lines, "none")
    checks.append(("PASS" if ok else "FAIL", "state", "no-library: the state file (%s) holds one line, \"none: \" "
                   "and the window's own words for why (%s)" % (STATE_SETTING, text.strip())))
    # a state file that cannot be written: one line more, the run goes on
    c, out, err = run_mode(exe, "no-library-unwritable", ["no-library"], dict(
        WINDOW_ON, HALO2_PORT_WINDOW_LIBRARY=ABSENT_LIBRARY, **{STATE_SETTING: str(OUT / "no-such-folder" / "x.state")}),
        log)
    checks += c
    lines = window_lines(err)
    checks.append(("PASS" if len(lines) == 2 and "is not there" in lines[0] and
                   "could not be written" in lines[1] and not (OUT / "no-such-folder").exists() else "FAIL",
                   "state", "a state file that cannot be written: one line more says so, and the run goes on "
                   "(%d lines)" % len(lines)))


def shown_runs(exe, log, checks):
    """Runs no-display, then frames (every pixel) and input on both drivers that show nothing, then
    late-input. Adds the results to checks."""
    state = state_file("no-display")
    c, out, err = run_mode(exe, "no-display", ["no-display"], dict(driver_settings("x11"), **{STATE_SETTING: str(state)}),
                           log)
    checks += c
    lines = window_lines(err)
    checks.append(("PASS" if len(lines) == 1 and "no display" in lines[0] else "FAIL", "fallback",
                   "no-display: one line on the standard error says so (%d)" % len(lines)))
    ok, text = state_said(state, lines, "none")
    checks.append(("PASS" if ok and "no display" in text else "FAIL", "state",
                   "no-display: the state file holds \"none: \" and the window's words (%s)" % text.strip()))
    for name in SAFE_DRIVERS:
        state = state_file("frames-" + name)
        c, out, err = run_mode(exe, "frames-" + name, ["frames"], dict(driver_settings(name), HALO2_PORT_WINDOW_SCALE="2",
                                                                       **{STATE_SETTING: str(state)}), log)
        checks += c
        lines = window_lines(err)
        checks.append(("PASS" if any(("video driver " + name) in line and "as a gamepad in port 1" in line
                                     for line in lines) else "FAIL", "port_window_present",
                       "frames-%s: the opening line names the driver, the map and the port" % name))
        ok, text = state_said(state, lines, "open")
        checks.append(("PASS" if ok else "FAIL", "state",
                       "frames-%s: after the mode's frames the state file holds one line, \"open: \" and the "
                       "opening line's words (%s)" % (name, text.strip()[:90])))
        c, out, err = run_mode(exe, "input-" + name, ["input"], driver_settings(name), log)
        checks += c
    c, out, err = run_mode(exe, "late-input", ["late-input"], driver_settings("offscreen"), log)
    checks += c


def script_runs(exe, log, checks, notes):
    """a scripted gamepad, and the scripted keyboard and mouse, beside the window"""
    # a gamepad script beside the window: the script keeps the first
    # port (docs/scripts_and_counts.md, "A gamepad script beside the window")
    script = OUT / "gamepad-script.txt"
    script.write_text(SCRIPT_LINES)
    for label in ("script", "script-first"):
        c, out, err = run_mode(exe, label, [label], dict(driver_settings("offscreen"),
                                                         HALO2_PORT_GAMEPAD_SCRIPT=str(script)), log)
        checks += c
        lines = window_lines(err)
        checks.append(("PASS" if any("as a gamepad in port 2 (port 1 left to the gamepad script)" in line
                                     for line in lines) else "FAIL", "script",
                       "%s: the opening line says the window's port and the one left to the script" % label))
        checks.append(("PASS" if "port runtime: gamepad script: " in err and "a gamepad in the first port" in err
                       else "FAIL", "script", "%s: the runtime's script ran in the first port" % label))
    # a script with four gamepads leaves the window no port, and its lines say so
    script = OUT / "four-gamepads-script.txt"
    script.write_text(SCRIPT_FOUR_PADS)
    for label, more, wanted in (("ports-taken", {"HALO2_PORT_GAMEPAD_SCRIPT": str(script)}, "no gamepad port to read"),
                                ("ports-free", {}, r"\d+ reads of port 1")):
        c, out, err = run_mode(exe, label, ["summary"],
                               dict(driver_settings("dummy"), HALO2_PORT_WINDOW_COUNTS="1", **more), log)
        checks += c
        lines = window_lines(err)
        said = [line for line in lines if RATE_RE.match(line)]
        checks.append(("PASS" if len(said) == 6 and all(re.search(r", %s; the window's own" % wanted, line) for line in said)
                       else "FAIL", "script", "%s: each of the %d lines of counts names the port that the keyboard and "
                       "mouse have, or that they have none" % (label, len(said))))
        checks.append(("PASS" if any("unplugged: the four gamepad ports are taken" in line for line in lines) == bool(more)
                       else "FAIL", "script", "%s: so does the opening line" % label))
    # Compare the keyboard and mouse with the gamepad at every read of the
    # steps they share. Then test the remaining keyboard and mouse steps
    # alone (docs/scripts_and_counts.md, "A scripted keyboard and mouse").
    pad_text, key_text = keys_scripts()
    pad_script = OUT / "keys-gamepad-script.txt"
    pad_script.write_text(pad_text)
    key_script = OUT / "keys-key-script.txt"
    key_script.write_text(key_text)
    # A press logs both edges, sometimes with other steps in between.
    steps = len(KEYS_TWINS) + len(KEYS_ALONE)
    numbered = [(i, line.split()) for i, line in enumerate(key_text.splitlines(), 1)
                if line.strip() and not line.startswith("#")]
    refused = [i for i, _ in numbered[steps:]]
    expected = {i: [words[2] + " down", words[2] + " up"] if words[1] == "press" else None
                for i, words in numbered[:steps]}
    for name in ("dummy", "offscreen"):
        label = "keys-%s" % name
        c, out, err = run_mode(exe, label, ["keys", str(len(KEYS_TWINS))],
                               dict(driver_settings(name), HALO2_PORT_GAMEPAD_SCRIPT=str(pad_script),
                                    HALO2_PORT_WINDOW_KEY_SCRIPT=str(key_script)), log)
        checks += c
        notes += ["%s: %s" % (label, line[11:]) for line in out.splitlines()
                  if line.startswith("NOTE keys: ") and " run " not in line]
        lines = window_lines(err)
        omitted = [int(m[1]) for line in lines if (m := re.match(r"^port window: key script: line (\d+) left out: .+", line))]
        checks.append(("PASS" if "port window: key script: %d steps read, %d lines left out" % (
            steps, len(KEYS_REFUSED)) in lines and omitted == refused else "FAIL", "keys",
                       "%s: the window's line gives the script's %d steps, and one line for each of the %d "
                       "lines left out says why" % (label, steps, len(KEYS_REFUSED))))
        made = {}
        for line in lines:
            m = re.match(r"^port window: key script: [\d.]+ s \(line (\d+), read \d+\): (.+)$", line)
            if m:
                made.setdefault(int(m[1]), []).append(m[2])
        complete = made.keys() == expected.keys() and all(
            made[i] == edges if edges else len(made[i]) == 1 for i, edges in expected.items())
        checks.append(("PASS" if complete and
                       any("the last step is made (%d steps)" % steps in line for line in lines) else "FAIL",
                       "keys", "%s: a line for each step as it is made and for each press's release (%d of "
                       "%d), and one when the last step is made" % (
                           label, sum(map(len, made.values())), steps + sum(map(bool, expected.values())))))
    c, out, err = run_mode(exe, "keys-missing", ["script-missing"],
                           dict(driver_settings("dummy"), HALO2_PORT_WINDOW_KEY_SCRIPT=str(OUT / "no-such-keys.txt")),
                           log)
    checks += c
    checks.append(("PASS" if sum("key script: the file" in line and "cannot be read; no key is scripted" in line
                                 for line in window_lines(err)) == 1 else "FAIL", "keys",
                   "keys-missing: a key script that cannot be read is said once, and the window opens as "
                   "without one"))


def walk_runs(exe, log, checks):
    """Runs the walk mode, which holds the walk key, and adds the results to checks: the default on both
    drivers, values of HALO2_PORT_WINDOW_WALK, values it refuses, and two maps of a player's."""
    # the walk key (docs/controls.md "Your own keys"): the default map's
    # left shift (position 225) at the default half on both drivers,
    # the setting's values, the values it refuses, and two maps
    said = "HALO2_PORT_WINDOW_WALK is not a number above 0 and up to 1"
    walks = [("walk-" + name, driver_settings(name), 0.5, "225") for name in SAFE_DRIVERS] + \
        [("walk-at-" + text, dict(driver_settings("dummy"), HALO2_PORT_WINDOW_WALK=text), float(text), "225")
         for text in ("0.25", "0.1", "0.999", "1")] + \
        [("walk-refused-%d" % number, dict(driver_settings("dummy"), HALO2_PORT_WINDOW_WALK=text), 0.5, "225")
         for number, text in enumerate(WALK_REFUSED, 1)] + \
        [("walk-map", dict(driver_settings("dummy"), HALO2_PORT_WINDOW_MAP=WALK_MAP), 0.5, "57"),
         ("walk-map-none", dict(driver_settings("dummy"), HALO2_PORT_WINDOW_MAP=WALK_MAP_NONE), 1.0, "225")]
    for label, extra, part, key in walks:
        c, out, err = run_mode(exe, label, ["walk", str(walk_value(part)), key], extra, log)
        checks += label_checks(c, "walk", "%s (a held key gives %d)" % (label, walk_value(part)))
        lines = window_lines(err)
        refused = sum(said in line for line in lines)
        if label.startswith("walk-refused"):
            checks.append(("PASS" if refused == 1 else "FAIL", "walk",
                           "%s: HALO2_PORT_WINDOW_WALK=%s is refused with one line, and the walk key pushes "
                           "the stick half way" % (label, extra["HALO2_PORT_WINDOW_WALK"])))
        else:
            checks.append(("PASS" if refused == 0 else "FAIL", "walk",
                           "%s: no line about the setting" % label))
        if label == "walk-map":
            checks.append(("PASS" if sum('map: "walk:mousex" is left out: ' in line
                                         for line in lines) == 1 and
                           any('map "walk test" (10 bindings)' in line for line in lines) else "FAIL", "walk",
                           "walk-map: the mouse's motion on the walk element is left out with one line, and "
                           "the opening line names the map's ten bindings"))


def map_runs(exe, log, checks):
    """a script that is not there, and a player's own keys, as a line and as a file"""
    c, out, err = run_mode(exe, "script-missing", ["script-missing"],
                           dict(driver_settings("offscreen"), HALO2_PORT_GAMEPAD_SCRIPT=str(OUT / "no-such-script.txt")),
                           log)
    checks += c
    lines = window_lines(err)
    checks.append(("PASS" if any(line.endswith("as a gamepad in port 1") for line in lines) and
                   "cannot be read" in err else "FAIL", "script",
                   "script-missing: the script cannot be read, and the window's line names port 1 and no "
                   "script"))
    c, out, err = run_mode(exe, "changes", ["changes"], dict(driver_settings("offscreen"),
                                                            HALO2_PORT_WINDOW_MAP=CHANGES,
                                                            HALO2_PORT_WINDOW_MENU_MAP=MENU_CHANGES), log)
    checks += c
    checks.append(changes_check(err.splitlines(), "map"))
    c, out, err = run_mode(exe, "map", ["map"], dict(driver_settings("offscreen"), HALO2_PORT_WINDOW_MAP=MAP_LINES), log)
    checks += c
    lines = window_lines(err)
    checks.append(("PASS" if [line.split('"')[1] for line in lines if " is left out: " in line] ==
                   ["guide:h", "space", "y:nosuchkey"] else "FAIL", "map",
                   "map: each part of the line that binds nothing is told once (a button the console's pad has not, a "
                   "word with no colon, a key not known)"))
    checks.append(("PASS" if any('map "test map" (6 bindings)' in line for line in lines) else "FAIL", "map",
                   "map: the opening line names the map that rules and its six bindings"))
    map_file = OUT / "keyboard-map.txt"
    map_file.write_text(MAP_FILE_LINES)
    # the library named by a long path (a link to the host's own
    # 32-bit library in a long-named folder): the opening line names the
    # file alone, with its version and driver still on the line
    linked = host_library_link() if exe is not None else None
    extra = dict(driver_settings("offscreen"), HALO2_PORT_WINDOW_MAP_FILE=str(map_file))
    if linked:
        extra["HALO2_PORT_WINDOW_LIBRARY"] = str(linked)
    c, out, err = run_mode(exe, "map-file", ["map-file"], extra, log)
    checks += c
    if linked:
        lines = window_lines(err)
        checks.append(("PASS" if any(("window library %s " % LIBRARY) in line and
                                     "video driver offscreen; " in line and str(linked.parent) not in line
                                     for line in lines) else "FAIL", "fallback",
                       "map-file, the library by a path of %d characters: the opening line names its file "
                       "alone, with its version and video driver" % len(str(linked))))
    elif exe is not None:
        print("map-file: the host's 32-bit window library's path not found (ldconfig): the long path's "
              "check skipped")


def aim_runs(exe, log, checks):
    """the mouse that aims by itself, and a gamepad beside the keyboard"""
    # aiming with the mouse itself: asked for, by the player's own
    # measure and map, not asked for, and a word that is neither
    aims = dict(driver_settings("offscreen"), HALO2_PORT_WINDOW_MOUSE_AIM="1")
    for label, words, extra in (("aim", ["aim", "1"], aims),
                                ("aim-map", ["aim-map"], dict(aims, HALO2_PORT_WINDOW_MOUSE="2.5",
                                                              HALO2_PORT_WINDOW_MAP="righty:mousey~,"
                                                              "leftweapon:mouseright,zoom:mouseright,grenade:g")),
                                ("aim-off", ["aim", "0"], driver_settings("offscreen")),
                                ("aim-unknown", ["aim", "0"], dict(aims, HALO2_PORT_WINDOW_MOUSE_AIM="yes"))):
        c, out, err = run_mode(exe, label, words, extra, log)
        checks += [(state, part, "%s: %s" % (label, what)) for state, part, what in c]
        said = sum("HALO2_PORT_WINDOW_MOUSE_AIM is not 0 or 1" in line for line in window_lines(err))
        checks.append(("PASS" if said == (label == "aim-unknown") else "FAIL", "aim",
                       "%s: only a word that is neither 0 nor 1 gets a line (%d)" % (label, said)))
    # Give the expected factor in tenths, independently of the setting the window reads.
    for mode, direct in (("stick", "0"), ("direct", "1")):
        for value, tenths in ((None, 10), ("1", 10), ("0.1", 1), ("0.5", 5), ("2", 20), ("10", 100),
                              ("0.09", 10), ("11", 10)):
            label = "aim-zoom-%s-%s" % (mode, value or "unset")
            extra = dict(aims, HALO2_PORT_WINDOW_MOUSE_AIM=direct, HALO2_PORT_WINDOW_MOUSE="1.5",
                         HALO2_PORT_WINDOW_MOUSE_ZOOM=value)
            c, out, err = run_mode(exe, label, ["aim-zoom", direct, str(tenths)], extra, log)
            checks += [(state, part, "%s: %s" % (label, what)) for state, part, what in c]
            said = sum("HALO2_PORT_WINDOW_MOUSE_ZOOM" in line for line in window_lines(err))
            checks.append(("PASS" if said == (value in ("0.09", "11")) else "FAIL", "aim",
                           "%s: only an out-of-range factor gets a warning" % label))
    extra = driver_settings("offscreen")
    extra["HALO2_PORT_GAMEPADS"] = None  # the event-device backend on (an empty folder to search)
    c, out, err = run_mode(exe, "beside", ["beside"], extra, log)
    checks += c
    c, out, err = run_mode(exe, "beside-first", ["beside-first"], dict(extra, HALO2_PORT_WINDOW_PLAYER="first"), log)
    checks += c
    c, out, err = run_mode(exe, "beside-four", ["beside-four"], extra, log)
    said = [line for line in window_lines(err) if "the last one and the keyboard are one player's" in line]
    checks += c + [("PASS" if len(said) == 1 else "FAIL", "beside-four", "one line says whose the keyboard is (%d)" % len(said))]


def count_intervals(counts, every):
    """Both reports must cover the requested number of frames, in order."""
    return len(counts) == 2 and all(
        match and int(match[1]) == i * every and int(match[3]) == every
        for i, match in enumerate(map(RATE_RE.match, counts), 1))


def cost_runs(exe, log, checks, notes):
    """the window's own time and where the events' time goes"""
    for name, scale, how in (("dummy", "1", "surface"), ("dummy", "2", "surface"),
                             ("offscreen", "2", "surface"), ("offscreen", "2", None)):
        label = "cost-%s-%s%s" % (name, scale, "" if how else "-auto")
        c, out, err = run_mode(exe, label, ["cost"],
                               dict(driver_settings(name), HALO2_PORT_WINDOW_SCALE=scale, HALO2_PORT_WINDOW_COUNTS="120",
                                    HALO2_PORT_WINDOW_RENDERER=how), log)
        checks += c
        notes += [line[5:] for line in out.splitlines() if line.startswith("NOTE cost: ")]
        counts = [line for line in window_lines(err) if "the window's own time" in line]
        checks.append(("PASS" if count_intervals(counts, 120) else "FAIL", "cost",
                       "%s: HALO2_PORT_WINDOW_COUNTS=120 prints the window's own time every 120 "
                       "frames (%d lines for 241 frames)" % (label, len(counts))))
    # where the events' time goes, on each driver (the
    # events by part, the takings, the messages by kind; the line of
    # the events by part beside each line of counts)
    for name in ("dummy", "offscreen"):
        label = "events-%s" % name
        c, out, err = run_mode(exe, label, ["events"],
                               dict(driver_settings(name), HALO2_PORT_WINDOW_COUNTS="40",
                                    HALO2_PORT_WINDOW_TITLE_RATE="1"), log)
        checks += c
        notes += ["%s: %s" % (label, line[13:]) for line in out.splitlines() if line.startswith("NOTE events: ")]
        lines = window_lines(err)
        counts = [line for line in lines if "the window's own time" in line]
        parts = [m for m in map(EVENTS_RE.match, lines) if m]
        waits = [m for m in map(UNANSWERED_RE.match, lines) if m]
        order = [kind for line in lines for kind, pattern in
                 (("counts", RATE_RE), ("events", EVENTS_RE), ("waits", UNANSWERED_RE)) if pattern.match(line)]
        paired = count_intervals(counts, 40) and order == ["counts", "events", "waits"] * 2
        checks.append(("PASS" if paired and
                       all(float(m.group(1)) <= float(m.group(2)) and int(m.group(3)) <= int(m.group(4))
                           for m in waits) else "FAIL",
                       "events", "%s: a line of the unanswered stretches follows each line of counts: the "
                       "longest since the last line no longer than the run's, the stretches of half a second "
                       "or more, and the answers within frames (%s)" % (
                           label, "; ".join("%s s of %s s, %s of %s, %s answers" % m.group(1, 2, 3, 4, 5)
                                            for m in waits) or "no line")))
        checks.append(("PASS" if paired and
                       [(int(m.group(1)), int(m.group(2))) for m in parts] == [(40, 0), (40, 0)] else "FAIL",
                       "events", "%s: with HALO2_PORT_WINDOW_COUNTS=40 a line of the events by part follows each "
                       "line of counts, each counting 40 takings at the frames and none left to the next read "
                       "(the library's own pump is always made) (%s)" % (
                           label, ", ".join("%s and %s" % m.group(1, 2) for m in parts) or "no line")))


def picture_runs(exe, log, checks, notes):
    """every pixel's colors, surface opacity, and what the lines of counts say of the frames"""
    # allow near ties after resizing a renderer. Surface scales
    # 1 to 4 on the dummy driver and 1 to 2 off-screen, the default
    # drawing at 1 to 3 off-screen and the software renderer at
    # 1 and 2 on the dummy driver (its clear left out under a
    # covered picture)
    for name, scale, how in IDENTICAL_RUNS:
        label = "identical-%s-%s-%s" % (name, scale, how or "auto")
        c, out, err = run_mode(exe, label, ["identical"],
                               dict(driver_settings(name), HALO2_PORT_WINDOW_SCALE=scale, HALO2_PORT_WINDOW_RENDERER=how),
                               log)
        checks += c
        sums = [line for line in out.splitlines() if line.startswith("NOTE identical: ") and " checksum " in line]
        notes += ["%s: %s" % (label, line[16:]) for line in sums]
        checks.append(("PASS" if len(sums) == 7 else "FAIL", "identical",
                       "%s: a checksum of each of the 7 pictures as drawn (%d)" % (label, len(sums))))
    c, out, err = run_mode(exe, "rate", ["rate"], dict(driver_settings("dummy"), HALO2_PORT_WINDOW_COUNTS="30"), log)
    checks += c + rate_checks(out, err)
    notes += [line[5:] for line in out.splitlines() if line.startswith("NOTE rate: ")]
    notes += [line for line in window_lines(err) if RATE_RE.match(line)]
    c, out, err = run_mode(exe, "summary", ["summary"], dict(driver_settings("dummy"), HALO2_PORT_WINDOW_COUNTS="1"), log)
    checks += c + summary_checks(out, err)
    notes += [line for line in window_lines(err) if FRAME_RE.match(line)]


def size_runs(exe, log, checks):
    """Runs the resize mode and the three full-screen modes, and adds the results to checks."""
    scaled = {"HALO2_PORT_WINDOW_SCALE": "2"}
    for label, name, extra in (("resize-dummy", "dummy", {}), ("resize-offscreen", "offscreen", {}),
                               ("resize-whole", "dummy", {"HALO2_PORT_WINDOW_FIT": "whole"}),
                               ("resize-wide", "dummy", {"HALO2_PORT_WIDESCREEN": "1"}),
                               ("resize-stretch", "dummy", {"HALO2_PORT_WINDOW_FIT": "stretch"}),
                               ("resize-stretch-offscreen", "offscreen", {"HALO2_PORT_WINDOW_FIT": "stretch"})):
        c, out, err = run_mode(exe, label, ["resize"], dict(driver_settings(name), **scaled, **extra), log)
        checks += label_checks(c, "resize", label)
    for label, name, mode, extra in (
            ("fullscreen-dummy", "dummy", "fullscreen", {}),
            ("fullscreen-offscreen", "offscreen", "fullscreen", {}),
            ("fullscreen-start", "dummy", "fullscreen-start",
             {"HALO2_PORT_WINDOW_FULLSCREEN": "1", "HALO2_PORT_WINDOW_COUNTS": "1"}),
            ("fullscreen-key-f10", "dummy", "fullscreen-key", {"HALO2_PORT_WINDOW_FULLSCREEN_KEY": "f10"}),
            ("fullscreen-key-none", "dummy", "fullscreen-key", {"HALO2_PORT_WINDOW_FULLSCREEN_KEY": "none"})):
        c, out, err = run_mode(exe, label, [mode], dict(driver_settings(name), **scaled, **extra), log)
        checks += label_checks(c, "fullscreen", label)
        if label == "fullscreen-start":
            lines = window_lines(err)
            checks.append(("PASS" if any("full screen next" in line for line in lines) else "FAIL",
                           "fullscreen", "fullscreen-start: the opening line says the window goes full screen"))
            pictures = [line for line in lines if line.startswith("port window: the picture ")]
            checks.append(("PASS" if len(pictures) == 2 and "(full screen); full-screen switches 1," in pictures[0]
                           and pictures[1].startswith("port window: the picture 640 x 400 at 0, 0 in the "
                                                      "window's 640 x 400; full-screen switches 2,")
                           and all(line.endswith(", frames not drawn 0") for line in pictures)
                           else "FAIL", "fullscreen",
                           "fullscreen-start: with HALO2_PORT_WINDOW_COUNTS=1 the counts give the picture's "
                           "place, full screen, the switches and the frames not drawn (none) after each frame "
                           "(%d lines)" % len(pictures)))


def accelerates_here(exe, log, notes):
    """whether the off-screen driver makes an accelerated renderer on this host (a graphics library through it),
    asked apart from the window's code; the dummy driver makes none"""
    p = run([str(exe), "accelerates"], log, env=environment("accelerates", driver_settings("offscreen")))
    if p.returncode or p.stdout.strip() not in ("ACCELERATES yes", "ACCELERATES no"):
        return None
    accelerates = p.stdout.strip() == "ACCELERATES yes"
    print("the window library's off-screen driver %s an accelerated renderer on this host" % (
        "makes" if accelerates else "does not make"))
    notes.append("renderer: the off-screen driver %s an accelerated renderer on this host" % (
        "makes" if accelerates else "does not make"))
    return accelerates


def renderer_runs(exe, log, checks, notes, offscreen_auto, on_3):
    """Checks which renderer each combination of driver and setting selects and what the window logs.
    See docs/picture.md for the two ways to draw. offscreen_auto is the expected result when the
    off-screen driver chooses for itself. In the table, expect names the renderer or "none" for
    the window's surface. If said is None, the renderer should have no log line of its own.
    on_3 says that SDL 2 is a layer over SDL 3, whose software renderer gives way at the first
    change of size."""
    missed = "the window library's renderer missed that the window has another size" if on_3 else None
    for label, name, setting, expect, said in (
            ("renderer-auto-offscreen", "offscreen", None, offscreen_auto, None),
            ("renderer-accelerated-offscreen", "offscreen", "accelerated", offscreen_auto,
             None if offscreen_auto != "none" else "the window library made no accelerated renderer"),
            ("renderer-auto-dummy", "dummy", None, "none", None),
            ("renderer-named-auto", "dummy", "auto", "none", None),
            ("renderer-accelerated-dummy", "dummy", "accelerated", "none",
             "the window library made no accelerated renderer"),
            ("renderer-software-dummy", "dummy", "software", "software", missed),
            ("renderer-software-offscreen", "offscreen", "software", "software", missed),
            ("renderer-surface-offscreen", "offscreen", "surface", "none", None),
            ("renderer-unknown", "dummy", "fastest", "none",
             "HALO2_PORT_WINDOW_RENDERER is not auto, accelerated, software or surface; auto")):
        extra = dict(driver_settings(name), HALO2_PORT_WINDOW_SCALE="4", HALO2_PORT_WINDOW_RENDERER=setting,
                     WINDOW_TEST_RENDERER=expect)
        c, out, err = run_mode(exe, label, ["renderer"], extra, log)
        checks += label_checks(c, "renderer", label)
        notes += ["%s: %s" % (label, line[14:]) for line in out.splitlines()
                  if line.startswith("NOTE renderer: ") and ("; the window: " in line or "came from the other side" in line)]
        own = [line for line in window_lines(err) if "keyboard and mouse map" not in line]
        if said:
            checks.append(("PASS" if len([line for line in own if said in line]) == 1 else "FAIL", "renderer",
                           "%s: one line says so (%s)" % (label, said)))
        else:
            checks.append(("PASS" if not [line for line in own if "render" in line] else "FAIL", "renderer",
                           "%s: no line of the renderer's" % label))
    checks.take(lost_run(exe, driver_settings, log))


def filter_runs(exe, log, checks, notes, offscreen_auto):
    """the picture's filter (docs/picture.md): linear and sharp on the surface, software renderer and
    default off-screen path, sharp with another shape, nearest with the default drawing method,
    an unknown word. The opening line names the filter (none for nearest), and the unknown
    word gets one warning"""
    for label, name, setting, word, expect, extra in (
            ("filter-sharp-surface-dummy", "dummy", "surface", "sharp", "none", {}),
            ("filter-linear-surface-offscreen", "offscreen", "surface", "linear", "none", {}),
            ("filter-sharp-accelerated", "offscreen", None, "sharp", offscreen_auto, {}),
            ("filter-linear-accelerated", "offscreen", None, "linear", offscreen_auto, {}),
            ("filter-sharp-software", "dummy", "software", "sharp", "software", {}),
            ("filter-linear-software", "offscreen", "software", "linear", "software", {}),
            ("filter-sharp-wide-surface", "dummy", "surface", "sharp", "none",
             {"HALO2_PORT_WIDESCREEN": "1"}),
            ("filter-sharp-wide-accelerated", "offscreen", None, "sharp", offscreen_auto,
             {"HALO2_PORT_WIDESCREEN": "1"}),
            ("filter-nearest-accelerated", "offscreen", None, "nearest", offscreen_auto, {}),
            ("filter-unknown", "dummy", "surface", "smooth", "none", {})):
        extra = dict(driver_settings(name), HALO2_PORT_WINDOW_SCALE="4", HALO2_PORT_WINDOW_RENDERER=setting,
                     HALO2_PORT_WINDOW_FILTER=word, WINDOW_TEST_RENDERER=expect, **extra)
        c, out, err = run_mode(exe, label, ["filter"], extra, log)
        checks += label_checks(c, "filter", label)
        notes += ["%s: %s" % (label, line[12:]) for line in out.splitlines()
                  if line.startswith("NOTE filter: the largest difference")]
        lines = window_lines(err)
        opening = [line for line in lines if "keyboard and mouse map" in line]
        named = word in ("linear", "sharp")
        checks.append(("PASS" if len(opening) == 1 and (", filter %s;" % word in opening[0]) == named and
                       (", filter " in opening[0]) == named else "FAIL", "filter",
                       "%s: the opening line names the filter %s" % (
                           label, "(%s)" % word if named else "only when it is not nearest (none here)")))
        said = [line for line in lines if "HALO2_PORT_WINDOW_FILTER is not" in line]
        checks.append(("PASS" if len(said) == (1 if word == "smooth" else 0) else "FAIL", "filter",
                       "%s: %s" % (label, "one line says the word is not a filter's, and the nearest pixel "
                                   "draws" if word == "smooth" else "no line of the filter's")))


def scale_runs(exe, log, checks, notes):
    """the scale the window chooses for the display's room"""
    for label, name, size in (("scale-auto-tiny", "dummy", ["160", "120"]),
                              ("scale-auto-small", "dummy", ["320", "240"]),
                              ("scale-auto-game", "offscreen", ["640", "480"])):
        c, out, err = run_mode(exe, label, ["scale-auto"] + size,
                               dict(driver_settings(name), HALO2_PORT_WINDOW_SCALE="auto"), log)
        checks += label_checks(c, "scale", label)
        notes += [line[5:] for line in out.splitlines() if line.startswith("NOTE scale auto: ")]
        room = re.search(r"the display's free room (\d+ x \d+)", out)
        checks.append(("PASS" if room and any("the largest that fits the display's free %s)" % room.group(1)
                                              in line for line in window_lines(err)) else "FAIL", "scale",
                       "%s: the opening line says the scale is the largest that fits the display's free room, "
                       "the room the test works out (%s)" % (label, room.group(1) if room else "none")))


def close_runs(exe, log, checks, notes):
    """the player's close, the interrupt and termination signals, and the window answered within a long frame"""
    for label in ("close", "quit"):
        c, out, err = run_mode(exe, label, [label], driver_settings("offscreen"), log, expect_signal=signal.SIGINT)
        checks += c
        checks.append(("PASS" if sum("the window was closed" in line for line in window_lines(err)) == 1 else "FAIL",
                       "close", "%s: one line says the window was closed" % label))
    # the close in a program with its own interrupt handler: the
    # program ends itself after its checks; one line of the window's
    # and one of the runtime's
    for label, name in (("close-handler", "offscreen"), ("close-handler-dummy", "dummy"),
                        ("quit-handler", "offscreen")):
        c, out, err = run_mode(exe, label, [label.replace("-dummy", "")], driver_settings(name), log)
        checks += label_checks(c, "close", label)
        said = sum("the window was closed" in line for line in window_lines(err))
        interrupts = sum(line.startswith("port runtime: an interrupt from the program") for line in err.splitlines())
        checks.append(("PASS" if said == 1 and interrupts == 1 else "FAIL", "close",
                       "%s: one line says the window was closed, and one the runtime's interrupt (%d, %d)"
                       % (label, said, interrupts)))
    # the window answered within a long frame (port_window_answer)
    for label, name in (("answer", "offscreen"), ("answer-dummy", "dummy")):
        c, out, err = run_mode(exe, label, ["answer"], dict(driver_settings(name), HALO2_PORT_WINDOW_TITLE_RATE="1"), log)
        checks += label_checks(c, "answer", label)
        notes += ["%s: %s" % (label, line[12:]) for line in out.splitlines() if line.startswith("NOTE answer: ")]
    for label, number in (("interrupt", signal.SIGINT), ("terminate", signal.SIGTERM)):
        c, out, err = run_mode(exe, label, [label], driver_settings("offscreen"), log, expect_signal=number)
        checks += [(state, "signals" if part == "close" else part, what.replace(
            "the interrupt signal, as at Ctrl+C", "its signal's default action, as before the window"))
            for state, part, what in c]


def linux_runs(exe, log, checks, notes, args):
    """Run the Linux test modes in order and add their results to checks and notes.
    Return a list of reasons for skipping tests, empty if the library is available."""
    if asked_for("keys-compare"):
        checks.take(key_state_checks())
    p = run([str(exe), "library"], log, env=environment("library", {}))
    if p.returncode or p.stdout.strip() not in ("LIBRARY no", "LIBRARY yes", "LIBRARY yes, made on version 3"):
        checks.take([("FAIL", "run", "window library probe failed (status %s, %r)" % (p.returncode, p.stdout))])
        fallback_runs(exe, log, checks)
        return ["window library probe failed: every mode that opens a window"]
    has_library, on_3 = "LIBRARY yes" in p.stdout, "made on version 3" in p.stdout
    print("window library %s: %s" % (LIBRARY, "not on this host" if not has_library else
                                     "found, a layer over SDL 3" if on_3 else "found"))
    fallback_runs(exe, log, checks)
    skipped = [] if has_library else ["no window library on this host: every mode that opens a window"]
    if not has_library:
        if not ONLY:
            return skipped
        # Visit the same mode names for --only without running the programs or keeping results.
        exe, checks, notes = None, Checks(), []
    shown_runs(exe, log, checks)
    script_runs(exe, log, checks, notes)
    walk_runs(exe, log, checks)
    map_runs(exe, log, checks)
    aim_runs(exe, log, checks)
    cost_runs(exe, log, checks, notes)
    picture_runs(exe, log, checks, notes)
    size_runs(exe, log, checks)
    accelerates = accelerates_here(exe, log, notes) if has_library else False
    if accelerates is None:
        checks.take([("FAIL", "run", "off-screen acceleration probe failed or gave no valid answer")])
    offscreen_auto = "accelerated" if accelerates else "none"
    renderer_runs(exe, log, checks, notes, offscreen_auto, on_3)
    filter_runs(exe, log, checks, notes, offscreen_auto)
    for c, n in (vsync_runs(exe, driver_settings, offscreen_auto, accelerates, on_3, log),
                 title_runs(exe, driver_settings, log)):
        checks.take(c)
        notes += n
    scale_runs(exe, log, checks, notes)
    close_runs(exe, log, checks, notes)
    if args.frame_file:
        c, out, err = run_mode(exe, "frame-file", ["frame-file", os.path.abspath(args.frame_file)],
                               dict(driver_settings("offscreen"), HALO2_PORT_WINDOW_SCALE=str(args.scale)), log)
        checks += c
        for line in out.splitlines():
            if line.startswith("NOTE frame file"):
                print(line[5:])
    return skipped


def report(checks, notes, skipped):
    """Print the failures and the summary. Save the summary beside the logs.
    Return 1 if any check fails and 0 otherwise."""
    parts = {}
    for state, part, what in checks:
        parts.setdefault(part, [0, 0])[0 if state == "PASS" else 1] += 1
        if state == "FAIL":
            print("FAIL %s %s" % (part, what))
    lines = ["%-24s %3d passing, %d failing" % (part, n[0], n[1]) for part, n in parts.items()]
    passing = sum(n[0] for n in parts.values())
    failing = sum(n[1] for n in parts.values())
    lines.append("%s: %d checks passing, %d failing%s" % (
        "only " + ", ".join(ONLY) if ONLY else "all", passing, failing,
        ("; skipped: " + ", ".join(skipped)) if skipped else ""))
    lines += notes
    (OUT / "summary.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    return 1 if failing else 0


def options():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--frame-file", metavar="FILE", help="a frame file of the graphics device to show and read back")
    ap.add_argument("--scale", type=int, default=1, help="the window's scale for --frame-file (default 1)")
    ap.add_argument("--wine", action="store_true", help="also run the Windows backend (the system's own window "
                                                        "calls) under Wine, on a desktop with no display driver")
    ap.add_argument("--only", metavar="NAME", action="append", default=[], help="run only the runs of this name and "
                    "those whose names go on after it with - or + (keys: keys-dummy, keys-offscreen and, with --wine, "
                    "keys and keys+own), or one of the parts %s; more than once for more" % ", ".join(PARTS))
    return ap.parse_args()


def main():
    args = options()
    ONLY.extend(name for given in args.only for name in given.split(",") if name)
    test_settings.own(OUT / "root" / "own")
    default_signals()
    OUT.mkdir(parents=True, exist_ok=True)
    log, notes, checks = [], [], Checks()
    exe, window_objs, problems, probe = build(log)
    win_objs, win_problems = windows_build(probe, log)
    for problem in problems + win_problems:
        checks.append(("FAIL", "build", problem))
    if not win_problems:
        checks.append(("PASS", "build", "the window's C files compile for Windows (%d objects)" % len(win_objs)))
    if not ONLY or asked_for("screen"):
        screen_checks(window_objs, win_objs, checks, probe)
    if asked_for("demo"):
        checks.take(demo_checks(log))
    # the modes under Wine run beside the Linux ones (which share neither their folder nor their display), still one
    # after another except that fullscreen-display runs display on a second desktop during its hold
    linux_done, wine, wine_log, skipped = threading.Event(), None, [], []
    if args.wine and not win_problems:
        wine = concurrent.futures.ThreadPoolExecutor(1).submit(wine_checks, probe, win_objs, wine_log, linux_done)
    if not problems:
        c, n = made_up_runs(window_objs, log)
        checks.take(c)
        notes += n
        skipped += linux_runs(exe, log, checks, notes, args)
    linux_done.set()
    if wine:
        c, wine_notes, why_not = wine.result()
        log += wine_log
        checks.take(c)
        notes += wine_notes
        if why_not:
            skipped.append("the Windows backend under Wine (%s)" % why_not)
    Checks.dropping = False
    for only in ONLY:
        if only not in ONLY_USED:
            checks.append(("FAIL", "only", "no run or part has the name %s%s" % (
                only, "" if args.wine else " (the Windows ones need --wine)")))
    (OUT / "build.log").write_text("\n".join(log))
    sys.exit(report(checks, notes, skipped))


if __name__ == "__main__":
    main()
