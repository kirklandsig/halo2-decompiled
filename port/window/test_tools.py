"""port/window/test_tools.py supplies build paths, run settings, input scripts and output checks
for the Linux and Windows window tests.
Start with asked_for to see which runs the user selects, environment to see how a Linux run
is set up and run to see how a command is logged. keys_scripts makes the two input scripts.
key_states_differ compares the gamepad readings from two runs."""

import ast
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
WINDOW = ROOT / "port" / "window"
OUT = ROOT / "build" / "port" / "window"
# the library's video drivers that put nothing on a display
SAFE_DRIVERS = ("offscreen", "dummy")
# what the physics library's loader writes when it has no start-up values (port/library/startup.c), as demo.py's tests put it
# into their made-up logs
LOADER_LINE = "Physics library start-up values were not found. Set HALO2_PORT_XBE."
# a library file that is not there
ABSENT_LIBRARY = "libport-window-absent.so.0"
# what the runtime's gamepad backend reads its maps and pads from, and the
# window's own settings: out of every run's environment
CLEARED = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER",
           "SDL_GAMECONTROLLERCONFIG", "SDL_GAMECONTROLLERCONFIG_FILE", "SDL_GAMECONTROLLER_IGNORE_DEVICES",
           "SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "HALO2_PORT_GAMEPAD_MAP", "HALO2_PORT_GAMEPAD_MAP_FILE",
           "HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_GAMEPAD_SWAP_XY", "HALO2_PORT_GAMEPADS",
           "SDL_VIDEO_ALLOW_SCREENSAVER", "SDL_RENDER_VSYNC")
# the watch on the program's addresses (window_room.c)
# with a made-up game: a program a case, each with its setting
TEST_ROOM = "window_test_room.c"
ROOM_CASES = (("off", "0"), ("bad", "x"), ("missing-fits", ",48"), ("missing-held", "48,"),
              ("campaign", ""), ("stuck", ""), ("shared", ""), ("shared-end", ""),
              ("menu", ""), ("refused", ""), ("driver", ""), ("driver-room", ""), ("driver-gone", ""), ("sleep", ""),
              # the player's close: in a solo campaign level it normally waits for the save
              ("close", ""), ("close-again", ""), ("close-menu", ""), ("close-stuck", ""), ("close-now", ""),
              ("close-off", "0"), ("close-hung", ""), ("close-hung-long", ""), ("close-disk", ""),
              # and with other machines in the session while the game tries to tell them
              ("close-others", ""), ("close-lobby", ""), ("close-alone", ""), ("close-deaf", ""), ("others-room", ""),
              # the same when the system ends the program
              ("system-ends", ""), ("system-ends-alone", ""),
              # and the level's time, which taps wait for
              ("ticks", ""))
# the map of keys alone (window_map.c), on both systems
TEST_MAP = "window_test_map.c"
# the changes mode: a line as a player writes it, with one slip
CHANGES = "lefttrigger:f, White : V, rightstick:mouseright, blak:b"
MENU_CHANGES = "a:f, x:shfit"


def changes_check(lines, where):
    """Checks the log for the changes mode and returns (PASS or FAIL, where, message).
    Require exactly two rejections, in order. blak:b needs the button list and
    x:shfit needs both Shift names. The opening line must count 33 play bindings."""
    slips = [line for line in lines if ' is left out: ' in line]
    ok = (len(slips) == 2 and slips[0].startswith('port window: map: "blak:b" is left out: ')
          and "a, b, x, y, black" in slips[0] and slips[1].startswith('port window: map: "x:shfit" is left out: ')
          and "lshift, rshift" in slips[1] and any('map "default, changed" (33 bindings)' in line for line in lines))
    return ("PASS" if ok else "FAIL", where, "changes: the log explains both the bad play button and the bad menu key "
            "and counts the play bindings")


# the script modes' gamepad script: start held for 60 of the game's reads, after
# the first 30 (by reads and not by the clock, so a busy PC changes nothing)
SCRIPT_LINES = "# the window test's gamepad script\n30r   press start-button 60r\n"
# one that takes all four ports, so that none is left for the keyboard and mouse
SCRIPT_FOUR_PADS = "".join("30r   %spress start-button 60r\n" % pad for pad in ("", "pad 2 ", "pad 3 ", "pad 4 "))


# the walk key (docs/controls.md "Your own keys"): what a held key of the
# left stick gives with the walk key down, for a part of the stick's travel
# as the game sees it: past the game's dead zone (9000 of 32767 on each
# axis, input_gamepads.cpp), cut to a whole number as window_player.c cuts it; at
# 1 the end, as without the key
def walk_value(part):
    return 32767 if part >= 1 else int(9000 + part * (32767 - 9000))


# the default half as the gamepad script's stick number (-1 to 1 of 32767,
# which that script rounds to the nearest whole number)
WALK_STICK = "%.6f" % (walk_value(0.5) / 32767.0)
# the keys mode (docs/scripts_and_counts.md "A scripted keyboard and mouse"): the
# same steps for the runtime's scripted gamepad and the window's scripted
# keyboard and mouse, timed on the game's reads. Linux uses ports 0 and 1
# respectively. Windows runs the key script alone on port 0.
# (time, the gamepad script's action, the key script's). The key script's
# words are the default map's keys for the gamepad's: every button, both
# ends of every stick axis (each move one key down or up), two at once.
KEYS_TWINS = (
    ("4r", "press start-button 3r", "press escape 3r"),
    ("+5r", "press a-button 4r", "press space 4r"),
    ("+6r", "tap dpad-down", "tap down"),
    ("+2r", "tap dpad-down", "tap down"),
    ("+3r", "tap dpad-up", "tap up"),
    ("+3r", "tap dpad-left", "tap left"),
    ("+3r", "tap dpad-right", "tap right"),
    ("+3r", "press b-button 2r", "press q 2r"),
    ("+4r", "press x-button 2r", "press e 2r"),
    ("+4r", "press y-button 2r", "press 1 2r"),
    ("+4r", "press black-button 2r", "press g 2r"),
    ("+4r", "press white-button 2r", "press f 2r"),
    ("+4r", "press left-trigger 2r", "press mouseright 2r"),
    ("+4r", "press right-trigger 2r", "press mouseleft 2r"),
    ("+4r", "press back-button 2r", "press tab 2r"),
    ("+4r", "press left-thumb 2r", "press lctrl 2r"),
    ("+4r", "press right-thumb 2r", "press mousemiddle 2r"),
    ("+4r", "stick left 0 1", "down w"),
    ("+2r", "stick left -1 1", "down a"),
    ("+2r", "stick left -1 0", "up w"),
    ("+2r", "stick left -1 -1", "down s"),
    ("+2r", "stick left 0 -1", "up a"),
    ("+2r", "stick left 1 -1", "down d"),
    ("+2r", "stick left 1 0", "up s"),
    ("+2r", "stick left 0 0", "up d"),
    ("+2r", "stick right 0 1", "down i"),
    ("+2r", "stick right 1 1", "down l"),
    ("+2r", "stick right 1 0", "up i"),
    ("+2r", "stick right 1 -1", "down k"),
    ("+2r", "stick right 0 -1", "up l"),
    ("+2r", "stick right -1 -1", "down j"),
    ("+2r", "stick right -1 0", "up k"),
    ("+2r", "stick right 0 0", "up j"),
    ("+2r", "down right-trigger", "down mouseleft"),
    ("+1r", "down left-trigger", "down mouseright"),
    ("+2r", "up right-trigger", "up mouseleft"),
    ("+1r", "up left-trigger", "up mouseright"),
    ("+2r", "press a-button 3r", "press space 3r"),
    ("+1r", "stick left 0 1", "down w"),
    ("+3r", "stick left 0 0", "up w"),
) + tuple((t, pad.replace("H", WALK_STICK), keys) for t, pad, keys in (
    # the walk key (docs/controls.md "Your own keys"; left shift in the
    # default map): while it is down the left stick's keys push it half the
    # travel the game sees, which the gamepad script gives as the stick's
    # own number H (WALK_STICK); the key alone moves nothing, and let go
    # with D down the stick is at its end again
    ("+2r", "stick left 0 0", "down lshift"),
    ("+1r", "stick left 0 H", "down w"),
    ("+2r", "stick left -H H", "down a"),
    ("+2r", "stick left -H 0", "up w"),
    ("+2r", "stick left -H -H", "down s"),
    ("+2r", "stick left 0 -H", "up a"),
    ("+2r", "stick left H -H", "down d"),
    ("+2r", "stick left H 0", "up s"),
    ("+2r", "stick left 1 0", "up lshift"),
    ("+2r", "stick left H 0", "down lshift"),
    ("+2r", "stick left 0 0", "up d"),
    ("+1r", "stick left 0 0", "up lshift"),
)) + (
    ("+2r", "down x-button", "down e"),
    ("+2r", "release", "release"),
)
# the key script's steps with no twin: the mouse's motion (x and y in pixels a
# second, y down: here to the right and then up), the wheel, the map's second
# keys, a press in seconds
KEYS_ALONE = (
    "+6r mouse 500 0", "+10r mouse 0 0", "+4r mouse 0 -250", "+10r mouse 0 0", "+4r wheel up", "+6r wheel down",
    "+6r press enter 2r", "+4r press backspace 2r", "+4r press r 2r", "+4r press c 2r", "+4r press z 2r   # a comment",
    "+0.3 press q 0.2   # " + "a comment longer than the script's reader has room for at once, " * 12,
)
# and the lines it cannot read, each left out with a line that says why
KEYS_REFUSED = ("12 jump space", "soon press space", "5 press nokey", "5 mouse 3", "5 mouse nan 0", "5 press space 0",
                "2.5r tap up", "5 wheel sideways", "7")


def keys_scripts():
    """the keys mode's two scripts: (the gamepad script's text, the key
    script's)"""
    return ("# the keys mode's gamepad script (port 0)\n" + "".join("%s %s\n" % (t, pad) for t, pad, _ in KEYS_TWINS),
            "# the keys mode's key script (the window's port)\n\n" +
            "".join("%s %s\n" % (t, keys) for t, _, keys in KEYS_TWINS) +
            "".join(line + "\n" for line in KEYS_ALONE + KEYS_REFUSED))


# a read's state as the keys mode writes it (both test programs): its
# number, the digital buttons, the eight analog buttons, the four stick axes
# (left x, left y, right x, right y). key_states leaves the number out
STATE_RE = re.compile(r"^STATE (\d+) ([0-9a-f]{4}) ([0-9a-f]{16}) (-?\d+) (-?\d+) (-?\d+) (-?\d+)$", re.M)
STATE_BUTTONS = slice(0, 2)
STATE_LEFT_STICK = slice(2, 4)
STATE_RIGHT_STICK = slice(4, None)
STATE_STICKS = slice(2, None)


def key_states(text):
    """the reads' states of a keys run, in order, up to the last read with
    the right stick pressed (bit 0x80: the last step timed on the game's
    reads; the press after it is timed in seconds), and those after it"""
    states = [(m.group(2), m.group(3)) + tuple(int(m.group(i)) for i in (4, 5, 6, 7)) for m in STATE_RE.finditer(text)]
    last = max([i for i, state in enumerate(states) if int(state[0], 16) & 0x80], default=-1)
    return states[:last + 1], states[last + 1:]


def key_states_differ(ours, theirs):
    """Compares two runs of the same key script and reports unequal read counts, the first difference or None.
    Buttons and stick keys must match at each read. Mouse speed may be a read early or late because
    the time between mouse samples can differ between runs."""
    if len(ours) != len(theirs):
        return "%d reads against %d" % (len(ours), len(theirs))
    for number, (a, b) in enumerate(zip(ours, theirs), 1):
        if a[STATE_BUTTONS] != b[STATE_BUTTONS]:
            return "read %d: buttons %s %s against %s %s" % (number, a[0], a[1], b[0], b[1])
        # A key pushes the right stick to its limit and must match on this read.
        allow_shift = max(map(abs, a[STATE_RIGHT_STICK] + b[STATE_RIGHT_STICK])) < 32767
        near = ours[max(number - 2, 0):number + 1] if allow_shift else [a]
        if (a[STATE_LEFT_STICK] != b[STATE_LEFT_STICK] or
                b[STATE_RIGHT_STICK] not in [state[STATE_RIGHT_STICK] for state in near]):
            return "read %d: sticks %s against %s" % (number, a[STATE_STICKS], b[STATE_STICKS])
    return None


# --only NAME: the runs asked for alone. A name takes the run of that name
# and those whose names go on after it with "-" or "+" (keys: keys-dummy,
# keys-offscreen, keys, keys+own); the parts with no run of a name of their
# own go by the names below
ONLY = []
ONLY_USED = set()
PARTS = ("demo", "made-up", "windows-room", "windows-map", "screen")
# a run another run is held against
ONLY_NEEDS = {"keys+own": "keys-dummy"}


def asked_for(name, whole=False):
    """Return True if the user selects this run or another selected run needs it.
    With no selection, every run qualifies. With whole=True, a part also
    qualifies when the user names one of its runs.
    Record matching selections in ONLY_USED so test.py can report unknown names."""
    if not ONLY:
        return True
    used = [only for only in ONLY if name == only or name.startswith((only + "-", only + "+")) or
            whole and only.startswith(name + "-")]
    ONLY_USED.update(used)
    return bool(used) or any(need == name for only, need in ONLY_NEEDS.items() if only in ONLY)


def run(cmd, log, cwd=ROOT, **kw):
    """Run a command in the folder CWD and return the finished process. LOG gets the command, its folder where that is not
    this tree's, and all it printed. The rest goes to subprocess.run."""
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, errors="replace", **kw)
    log.append("$ " + ("" if cwd == ROOT else "(in %s) " % cwd) + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
    return p


def demo_check(what, good):
    """One of demo.py's checks as demo_test.py's lists have them: (PASS or FAIL, "demo", what was checked)."""
    return "PASS" if good else "FAIL", "demo", what


def new_files_alone(find, name):
    """Whether FIND(folder, began) gives just those files NAME of a run that were written since BEGAN. The run has one for
    the Linux program and one for the Windows one, in windows/. Tried with both new, with the first an old one, and with
    the second gone too."""
    out = OUT / "demo-new-files"
    shutil.rmtree(out, ignore_errors=True)
    (out / "windows").mkdir(parents=True)
    own, windows = out / name, out / "windows" / name
    began = time.time()
    for file in (own, windows):
        file.write_text("port window: opened\n")
        os.utime(file, (began + 1, began + 1))
    both = find(out, began)
    os.utime(own, (began - 100, began - 100))
    windows_only = find(out, began)
    windows.unlink()
    neither = find(out, began)
    shutil.rmtree(out)
    return both == [own, windows] and windows_only == [windows] and neither == []


def literal(path, name):
    """a literal list assigned at a Python file's top level (read, not run)"""
    tree = ast.parse(path.read_text())
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == name for t in node.targets):
            return ast.literal_eval(node.value)
    return None


def nm_tool():
    for tool in ("llvm-nm", "llvm-nm-18", "nm"):
        if shutil.which(tool):
            return tool
    sys.exit("test.py: no nm tool found")


def symbols(obj, undefined, weak=True):
    """the names an object needs, or those it defines; weak=False leaves out
    the ones it defines only for a program that has none (window_room.c)"""
    p = subprocess.run([nm_tool(), "-u" if undefined else "--defined-only", "-g", obj], capture_output=True, text=True)
    lines = [line.split() for line in p.stdout.splitlines() if line.strip()]
    return [words[-1] for words in lines if weak or words[-2] not in ("W", "V")]


def windows_cc(probe):
    """port/probe.py's Windows command for the port's C files, with the host headers and warnings as errors"""
    return [c for c in probe.WINDOWS_PORT_CC if c != "-w"] + ["-I" + probe.WINDOWS_HOST_HEADERS, "-Wall", "-Wextra",
                                                              "-Wno-unused-parameter", "-Werror"]


def copy_demo(tree):
    """the demo modules in a made-up tree, leaving out the tests, and the tool that knows a disc image"""
    folder = tree / "port" / "window"
    folder.mkdir(parents=True, exist_ok=True)
    for file in WINDOW.glob("demo*.py"):
        if "_test" not in file.name:
            shutil.copy(file, folder / file.name)
    (tree / "tools").mkdir(exist_ok=True)
    shutil.copy(ROOT / "tools" / "xiso_extract.py", tree / "tools")


def environment(mode, extra):
    """Returns the environment of one run: the caller's without CLEARED and the window's settings, with a
    root folder of the run's own, and with extra put over that. A value of None in extra takes the
    setting out. Deletes and recreates the root folder. An assert stops the test if the run asks for a
    window on a driver that could reach a display."""
    root = OUT / "root" / mode
    if root.exists():
        shutil.rmtree(root)
    (root / "input").mkdir(parents=True)
    (root / "runtime").mkdir(mode=0o700)
    env = dict(os.environ)
    for name in list(env):
        if name in CLEARED or name.startswith("HALO2_PORT_WINDOW"):
            env.pop(name)
    env.update(HALO2_PORT_ROOT=str(root), HALO2_PORT_INPUT_DIR=str(root / "input"), XDG_RUNTIME_DIR=str(root / "runtime"),
               HALO2_PORT_GAMEPADS="0", LC_ALL="C")
    env.update(extra)
    driver = env.get("HALO2_PORT_WINDOW_DRIVER")
    if env.get("HALO2_PORT_WINDOW") == "1" and env.get("HALO2_PORT_WINDOW_LIBRARY") != ABSENT_LIBRARY:
        # the guard of this test: a window only on a driver that shows
        # nothing, or the X11 driver with no display to reach
        assert driver in SAFE_DRIVERS or (driver == "x11" and "DISPLAY" not in env), driver
        assert env.get("SDL_VIDEODRIVER") == driver
    for name in [n for n, v in env.items() if v is None]:
        env.pop(name)
    return env


# the window's state at the first frame, in the file
# HALO2_PORT_WINDOW_STATE_FILE names (window.c, port_window_state_write;
# demo_run.py reads it while the run goes)
STATE_SETTING = "HALO2_PORT_WINDOW_STATE_FILE"
NO_WINDOW_RE = re.compile(r"^port window: no window \((.*)\)$")


def state_said(path, lines, kind):
    """whether the state file holds exactly the state the window's own
    lines give (kind "none": "none: " and the words of the no-window line;
    "open": "open: " and the opening line's words), one line and nothing
    else: (ok, the file's text or "no file")"""
    if not path.exists():
        return False, "no file"
    text = path.read_text(errors="replace").replace("\r", "")
    if kind == "none":
        said = [m.group(1) for m in map(NO_WINDOW_RE.match, lines) if m]
        return len(said) == 1 and text == "none: %s\n" % said[0], text
    opening = [line for line in lines if "keyboard and mouse map" in line]
    return len(opening) == 1 and text == "open: %s\n" % opening[0][len("port window: "):], text


# the line of the events by part that follows each line of
# counts: the takings at the frames and the frames left to the next read,
# then the parts there and at the reads
EVENTS_RE = re.compile(r"^port window: the events by part since the last line: at the frames \((\d+) takings, (\d+) left to "
                       r"the next read\) the queue "
                       r"asked [\d.]+, found empty [\d.]+, messages handled [\d.]+, the window kept [\d.]+, the "
                       r"gamepad state [\d.]+, the title [\d.]+ ms a frame \(messages \d+ input, \d+ window, \d+ "
                       r"other\); at the reads \((\d+) takings\) ")
REFRESH_HANDOVER = "; of the showing, hand-over while the renderer accepts the refresh wait "
# Read the window's frame rate from "N frames shown (R a second over
# the last K)". RATE_NOTE_RE in test.py reads the test program's timing
# for the same frames (window_test_counts.h, mode_rate).
RATE_RE = re.compile(r"^port window: (\d+) frames shown \(([\d.]+) a second over the last (\d+)\)")
# Read the window's line for one frame ("frame N, T s after the window
# opened: W x H, L of P pixels not black, checksum C"). SUMMARY_NOTE_RE
# in test.py reads the test program's description of each frame
# (window_test_counts.h, mode_summary).
FRAME_RE = re.compile(r"^port window: frame (\d+), ([\d.]+) s after the window opened: (\d+) x (\d+), "
                      r"(\d+) of (\d+) pixels not black, checksum ([0-9a-f]{8})$")


def frame_summary(width, height, colors):
    """a frame's summary as the window's line gives it, worked out here:
    the pixels whose three color bytes are not all zero, and the 32-bit
    FNV-1a sum of every pixel's blue, green and red in the order of the
    rows (it starts at 2166136261; each byte is xor-ed in and the sum then
    multiplied by 16777619). colors(x, y) gives a pixel's three bytes"""
    lit, total = 0, 2166136261
    for y in range(height):
        for x in range(width):
            pixel = colors(x, y)
            lit += 1 if any(pixel) else 0
            for byte in pixel:
                total = ((total ^ byte) * 16777619) & 0xffffffff
    return lit, total


def frame_lines(lines):
    """the frame's lines among a run's: [(frame, seconds, width, height,
    pixels not black, pixels, checksum)]"""
    return [(int(m.group(1)), float(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5)), int(m.group(6)),
             int(m.group(7), 16)) for m in map(FRAME_RE.match, lines) if m]


# a window asked for
WINDOW_ON = {"HALO2_PORT_WINDOW": "1"}


def driver_settings(name):
    """the settings of a run that shows nothing, by the library's driver of this name. Draw on the window's
    surface unless the run asks for another way"""
    return dict(WINDOW_ON, HALO2_PORT_WINDOW_DRIVER=name, SDL_VIDEODRIVER=name, HALO2_PORT_WINDOW_RENDERER="surface")
