#!/usr/bin/env python3
"""port/winplay/run.py: play the whole game's Windows image under Wine.

Builds the Windows image with port/link.py --windows (lane 7's link; an
image already built with the same settings is used again), and runs it
under Wine with the settings port/play/run.py gives the Linux build: the
user's own copy of the game's data on d:, only read; a fresh scratch folder
for the writable drives; one of port/play's gamepad scripts, by path; the
frames asked for kept while the run goes; and a time limit. It writes a
short run report under build/winplay/NAME/: the frames and seconds reached,
the gamepad's steps, the files the game opened and where the run stopped.
With --watch it also reads globals of the game from the run's Wine process
while it goes (the render camera: where the view is and which way it
points), from outside, through /proc, and says what they did in each step
of a second script. With --pad follow the runtime's script reader follows
the run's script copy, and the harness adds the second script a round at
a time, or the level's look tests' answers (--answer-view), as the run
goes.

A script's presses come at fixed seconds, and a busy machine shows the
title screen late. The harness times each run's title screen by its frame
notes, keeps the times in build/winplay/title-times.tsv, and by default
(--script-delay auto) runs a copy of the script with every step late
enough for the latest of them; a run whose first press the title screen
cannot have taken is started again.

    python3 port/winplay/run.py --script campaign --seconds 420 --every 10 --name first
    python3 port/winplay/run.py --library both --script campaign --seconds 420 --every 10
    python3 port/winplay/run.py --no-data --seconds 20        # start-up and the frame loop only
    python3 port/winplay/run.py --script campaign --dry-run   # the commands and settings, no run
    python3 port/winplay/run.py --compare first other         # two runs' kept frames side by side
    python3 port/winplay/run.py --script campaign --then walk --then-repeat --watch camera --seconds 1200
    python3 port/winplay/run.py --script campaign --pad follow --answer-view --seconds 1500
    python3 port/winplay/run.py --clean                       # delete every kept frame and scratch root
    python3 port/winplay/run.py --delete-prefix               # delete the harness's Wine prefix

Wine runs in a prefix of the harness's own (never the user's default one)
and without a display: DISPLAY and WAYLAND_DISPLAY are taken out of every
Wine command's environment, so no window can open. The prefix is outside
the checkout, in the user's cache folder: a prefix links a drive to the
whole disk, and a file search of the checkout would follow it. The harness
marks the prefix it makes and uses no folder without its mark;
--delete-prefix deletes it again. The program ends itself at the time
limit (the Windows start-up's own clock); the harness stops only the
processes it started, by their process group, and only when the program is
still there long after its limit. Sound stays silent: no sound setting
reaches the run unless --env names one.

Everything else it writes goes under build/ (git ignores it). The report never
names a map file: each is map A, map B and so on, with port/play's letters
(the key stays under build/). It reads port/play/run.py's script reader,
frame keeper and map letters, and port/link.py only through its command
line. Python 3, standard library only, run from anywhere.
"""

import argparse
import bisect
import importlib.util
import json
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
BUILD = os.path.join(ROOT, "build")
OUT = os.path.join(BUILD, "winplay")
PORT_OUT = os.path.join(BUILD, "port")
LINK = os.path.join(ROOT, "port", "link.py")
PLAY_RUN = os.path.join(ROOT, "port", "play", "run.py")
PLAY_LETTERS = os.path.join(BUILD, "play", "map-letters.tsv")
SCRIPTS = os.path.join(HERE, "scripts")     # the harness's own gamepad scripts (--then)

# the C library DLLs lane 7's link makes an image for (port/link/README.md,
# "The Windows image"): the older system library first
LIBRARIES = ("msvcrt", "ucrtbase")
DEFAULT_TAG = "winplay"
DEFAULT_GRAPHICS = "vulkan"
DEFAULT_PORT_OPT = "3"

# What the port's Windows start-up says and how it ends a run
# (port/runtime/windows/start.c): the line before the game's main, the
# crash report and its status, the time limit's line and its status.
STARTED_TEXT = "port windows: start-up done; calling main"
TIME_STATUS = 5
CRASH_STATUS = 3
IMAGE_BASE = 0x400000   # where the linker puts a 32-bit program (the map's addresses)
TIME_RE = re.compile(r"port windows: still running after (\d+) s")
CRASH_RE = re.compile(r"port windows: crash: exception 0x([0-9a-f]+) at 0x([0-9a-f]+) \(image base "
                      r"0x([0-9a-f]+)\)(?:; (reading|writing) 0x([0-9a-f]+))?(?:; stack: ([0-9a-fx ]+))?")
# a stand-in of the link's own Windows run (an image built with stand-ins)
MISSING_RE = re.compile(r"port link: missing ([\w-]+): (.*) \[(.*)\]\nport link: called from "
                        r"0x([0-9a-f]{8}) \(image base 0x([0-9a-f]{8})\)")
# the runtime's scripted gamepad (port/runtime/gamepad_script.c), a step
PAD_LINE = "port runtime: gamepad script: "
PAD_STEP_RE = re.compile(r"^port runtime: gamepad script: ([\d.]+) s \(line (\d+)(?:, read \d+)?\): (.*)$")
# lines of the run's own that the report repeats (the port's layers name
# themselves at the start of a line)
SAID_RE = re.compile(r"^(port [a-z]+|graphics|sound|online|window): ")
# what port/library's loader of the physics library's start-up values says
# when it found none (it reads them from the player's own executable,
# named by HALO2_PORT_XBE; it says nothing when it has them)
LOADER_SETTING = "HALO2_PORT_XBE"
LOADER_MISSING_TEXT = "Physics library start-up values were not found"
EXCEPTIONS = {"c0000005": "an access violation", "c000001d": "an illegal instruction",
              "c0000094": "an integer division by zero", "c00000fd": "a stack overflow",
              "c0000096": "a privileged instruction", "80000003": "a breakpoint",
              "c000008e": "a floating-point division by zero", "c0000090": "a floating-point fault",
              "c000013a": "the console's interrupt"}

# The file trace: Wine's own "file" debug channel, which writes a line for
# each file a program asks the system to open (the name, the access and
# how to create it) and one for the answer. Nothing a file holds is in it.
FILE_CHANNEL = "+file"
WINE_LINE_RE = re.compile(r"^[0-9a-f]{4}:(?:trace|warn|fixme|err):")
# (the channel names the system's open call at the start of each line; the
# reader takes whatever name is there, and pairs an answer with its open
# by the thread and that name)
OPEN_RE = re.compile(r'^([0-9a-f]{4}):trace:file:(\w+) L"((?:[^"\\]|\\.)*)" (.*?) ?creation (\d+) attributes')
OPEN_FAILED_RE = re.compile(r"^([0-9a-f]{4}):warn:file:(\w+) Unable to create file .* \(status ([0-9a-f]+)\)")
OPEN_RESULT_RE = re.compile(r"^([0-9a-f]{4}):trace:file:(\w+) returning ([0-9A-Fa-f]+)")
OPEN_EXISTING = 3       # the "creation" of an open that makes nothing
OPEN_FAILURES = {"c0000034": "no such file", "c000003a": "no such folder", "c0000022": "access denied",
                 "c0000043": "in use by another open", "c0000035": "there already", "c00000ba": "a folder",
                 "c0000033": "a name the system refuses"}

ADDR_NO_RANDOMIZE = 0x0040000

# The title screen's time, and presses the game cannot have taken. A
# script's presses come at fixed seconds and are held a fixed time. The
# game reads the gamepad once for each frame it draws and takes a press
# as it goes down: at the first frame drawn while the button is down, by
# the screen that is up then. So a press is lost when no frame is drawn
# while it is down, and the first press is lost when it goes down before
# the title screen is ready, however long it is held (round 329: 16 of
# 16 runs fit this, press by press). A run's frame notes show both. The
# start's frames come many a second, then a few slowly, then the menus'
# map loads (a pause of seconds with hardly a new frame), and the first
# frame after the pause is the title screen's first; a press whose first
# frame is the one before the pause, or a later one, is the title
# screen's (seen once; taken to be the turn that ends with the title's
# first frame reading the gamepad as it starts). The harness
# notes each run's title time in a table under build/ and, with
# --script-delay auto (the default), moves the script so that its first
# press begins TITLE_MARGIN seconds after the latest title time among the
# newest TITLE_SAMPLE measured on this machine; and it counts, for each
# press, the frames drawn while it was down.
TITLE_TIMES_NAME = "title-times.tsv"
TITLE_TIMES_HEAD = ("when (UTC)", "run", "library", "graphics", "file trace", "title second", "frame",
                    "first press began (run second)", "script delay", "load (1 min)")
TITLE_PAUSE = 2.5           # the pause before the title's first frame is this long or longer (in 35 runs on
                            # a busy machine it took 3.6 to 6.6 s, and the slow frames before it came 1.0 to
                            # 2.0 s apart)
PRESS_SLACK = 0.25          # a frame noted this long after a button went up was drawn while it was down
PRESS_DEFAULT_HOLD = 0.5    # a press with no hold time of its own (port/runtime/gamepad_script.c)
THEN_GAP = 10.0             # seconds between the first script's last step and a second script's start
THEN_ROUNDS = 2000          # the most rounds of a repeated second script
TITLE_PAUSE_FRAMES = 3      # and at most this many frames are drawn across it
TITLE_AFTER_FRAME = 20      # it is looked for after the start's first frames
TITLE_MARGIN = 5.0          # the first press begins this long after the latest title time measured
TITLE_SAMPLE = 12           # the newest measurements that count
TITLE_FALLBACK = 21.4       # with none measured: the latest title time of rounds 328 and 329 (a busy machine)
TITLE_RESTARTS = 2          # a run whose first press the title screen cannot have taken is started again, this often


def load_play(path=PLAY_RUN):
    """port/play/run.py as a module (lane 3's harness): its script reader,
    frame keeper, frame counts and map letters are used as they are."""
    if not os.path.isfile(path):
        raise SystemExit("run.py: port/play/run.py is not there; port/winplay reads its scripts and frames with it")
    before = sys.dont_write_bytecode
    sys.dont_write_bytecode = True      # no __pycache__ left in port/play
    try:
        spec = importlib.util.spec_from_file_location("port_play_run", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
    finally:
        sys.dont_write_bytecode = before
    return module


HIDDEN = []     # paths a report never shows: the player's executable, as the host and as Wine spell it


def tidy(text):
    """A line of the run's own with this checkout's folder taken out of its
    paths (as Linux and as Wine's Z: drive spell it), and the player's
    executable never named."""
    for path in HIDDEN:
        text = text.replace(path, "(the player's executable)")
    for lead in ("Z:" + ROOT + "/", "Z:" + ROOT, "z:" + ROOT + "/", ROOT + "/", ROOT):
        text = text.replace(lead, "")
    return text


def wine_path(path):
    """A host path as the Windows program sees it: Wine's Z: drive is the
    host's root folder."""
    return "Z:" + os.path.abspath(path)


# ---------------------------------------------------------------- the image

# A port file that does not compile for Windows: lane 7's link leaves it
# out of the image and, from its round 323 on, links no Windows image at all
# unless it is given LEFT_OUT_FLAG (then exiting with LEFT_OUT_STATUS). An
# image without such a file is for a scratch run only: the loader's file
# left out, for one, is stop 9.
LEFT_OUT_FLAG = "--allow-left-out"
LEFT_OUT_STATUS = 3
PORT_FILES_NAME = "port-files.tsv"      # the link's list of port files and their Windows build


def link_knows(link, flag):
    """Whether the link's own text names an option (an older link.py does
    not know --allow-left-out and leaves such files out by itself)."""
    try:
        with open(link, errors="replace") as f:
            return flag in f.read()
    except OSError:
        return False


def build_settings(args):
    """What decides the image's bytes: an image built with these is used
    again, any other is built anew."""
    got = {"port_opt": args.port_opt, "stand_ins": sorted(args.stand_in), "defines": sorted(args.define),
           "link_args": list(args.link_arg)}
    if getattr(args, "allow_left_out", False):
        got["allow_left_out"] = True
    return got


def link_command(args, tag):
    """lane 7's link for the Windows image: both C library DLLs' images
    come out of one build."""
    cmd = [sys.executable, args.link, "--compiler", "clang", "--tag", tag, "--jobs", str(args.jobs),
           "--reuse", "--port-opt", args.port_opt, "--windows"]
    for s in args.stand_in:
        cmd += ["--stand-in", s]
    for d in args.define:
        cmd += ["--define", d]
    if getattr(args, "allow_left_out", False) and link_knows(args.link, LEFT_OUT_FLAG):
        cmd.append(LEFT_OUT_FLAG)
    cmd += args.link_arg
    return cmd


SCRATCH_SOURCE_TEXT = "in its place (--windows-source)"


def image_left_out(image):
    """What makes an image a scratch one, from the link's list of port
    files beside it (nothing when there is no list): [(file, why)] for
    each port file left out because it does not compile for Windows (not
    the files left out by rule, such as a Linux-only backend), and for
    each built from a scratch form in its place (--windows-source)."""
    got = []
    try:
        with open(os.path.join(os.path.dirname(image), PORT_FILES_NAME), errors="replace") as f:
            for line in f.read().splitlines()[1:]:
                cells = [c.strip() for c in line.split("\t")] + ["", ""]
                if cells[1] == "none" and (cells[2].startswith("does not compile") or cells[2].startswith("needs <")):
                    got.append((cells[0], "left out: " + cells[2]))
                elif SCRATCH_SOURCE_TEXT in cells[2]:
                    got.append((cells[0], "built from a scratch form: " + cells[2].split(";")[0]))
    except OSError:
        pass
    return got


def link_refusal(log_path):
    """The link's own line when it linked no Windows image for a port file
    that does not compile, or None."""
    try:
        with open(log_path, errors="replace") as f:
            for line in f:
                if line.startswith("windows link: failed, not linked"):
                    return line.strip()
    except OSError:
        pass
    return None


def image_files(port_out, tag, library):
    win = os.path.join(port_out, tag, "windows")
    return os.path.join(win, "image-%s.exe" % library), os.path.join(win, "image-%s.map" % library), \
        os.path.join(win, "winplay-build.json")


def image_ready(args, tag, library):
    """(True, why) when the tag's image for this C library was built with
    the settings asked for, else (False, why not). link.py empties the
    tag's windows folder before each build, so the note beside the image
    is always the image's own."""
    image, _, note = image_files(args.port_out, tag, library)
    if not os.path.isfile(image):
        return False, "no image yet"
    try:
        with open(note) as f:
            built = json.load(f)
    except (OSError, ValueError):
        return False, "an image with no note of its settings"
    if built != build_settings(args):
        return False, "an image built with other settings"
    return True, "built before with these settings"


def no_display(env):
    """Wine without a display: no window can open on the user's screen."""
    for name in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(name, None)
    return env


def build_image(args, tag, log_path):
    """Run lane 7's link; returns its exit status. No Wine runs here."""
    env = no_display(dict(os.environ))
    env["PYTHONDONTWRITEBYTECODE"] = "1"    # the link leaves no __pycache__ in another lane's folder
    for name in list(env):
        if name.startswith("HALO2_PORT_"):
            del env[name]
    with open(log_path, "w") as log:
        proc = subprocess.Popen(link_command(args, tag), cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, start_new_session=True)
        try:
            status = proc.wait()
        except (KeyboardInterrupt, Stopped):
            stop_group(proc)
            raise
    win = os.path.join(args.port_out, tag, "windows")
    if status == 0 and os.path.isdir(win):
        with open(os.path.join(win, "winplay-build.json"), "w") as f:
            json.dump(build_settings(args), f, indent=1, sort_keys=True)
    return status


def link_summary(log_path, library):
    """The link's own line for one C library's image (names missing, names
    defined twice), from its output."""
    try:
        with open(log_path, errors="replace") as f:
            for line in f:
                if line.strip().startswith("%s.dll:" % library):
                    return line.strip()
    except OSError:
        pass
    return ""


# ---------------------------------------------------------------- Wine

PREFIX_SETTING = "HALO2_PORT_WINPLAY_PREFIX"
PREFIX_MARK = "winplay-prefix.txt"      # the file that says the harness made a prefix
PREFIX_SETTLE = 60                      # seconds a new prefix's registry files may take to appear


def default_prefix():
    """Where the harness keeps its Wine prefix: the folder the setting
    names, or one of its own in the user's cache folder. Never in the
    checkout: a prefix links a drive to the whole disk, and a file search
    of the checkout would follow the link."""
    named = os.environ.get(PREFIX_SETTING)
    if named:
        return os.path.abspath(named)
    cache = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    return os.path.join(cache, "halo2-port-winplay", "prefix")


def checkout_folders(root=ROOT):
    """This checkout's folder and, when it is a linked work tree, the
    main checkout's folder as well (read from the work tree's .git file)."""
    folders = [os.path.realpath(root)]
    try:
        with open(os.path.join(root, ".git")) as f:
            line = f.readline().strip()
    except OSError:
        return folders
    if line.startswith("gitdir:"):
        git_dir = os.path.realpath(os.path.join(root, line[len("gitdir:"):].strip()))
        cut = git_dir.find(os.sep + ".git" + os.sep)
        if cut > 0 and git_dir[:cut] not in folders:
            folders.append(git_dir[:cut])
    return folders


def prefix_problem(prefix, root=ROOT):
    """Why a folder may not be the harness's Wine prefix, or None. It has
    to be outside the checkout, and it has to be the harness's own: a
    folder that is not there yet, an empty one, or one that holds the
    harness's mark. So the user's own prefixes are never touched."""
    real = os.path.realpath(prefix)
    for folder in checkout_folders(root):
        if (real + os.sep).startswith(folder + os.sep):
            return ("the Wine prefix has to be outside the checkout (it links a drive to the whole disk); "
                    "the default is a folder in the user's cache folder, and %s names another" % PREFIX_SETTING)
    if real in (os.path.realpath(os.path.expanduser("~")), os.sep):
        return "the Wine prefix has to be a folder of its own"
    if real == os.path.realpath(os.path.join(os.path.expanduser("~"), ".wine")):
        return "the Wine prefix may not be Wine's default one, which is the user's"
    if os.path.lexists(real) and not os.path.isdir(real):
        return "the Wine prefix has to be a folder"
    if os.path.isdir(real) and os.listdir(real) and not os.path.isfile(os.path.join(real, PREFIX_MARK)):
        return ("the folder named as the Wine prefix was not made by this harness (it holds no %s): the user's "
                "own prefixes are never used" % PREFIX_MARK)
    return None


def mark_prefix(prefix):
    """Make the prefix's folder and put the harness's mark in it."""
    os.makedirs(prefix, exist_ok=True)
    mark = os.path.join(prefix, PREFIX_MARK)
    if not os.path.isfile(mark):
        with open(mark, "w") as f:
            f.write("A Wine prefix made by port/winplay/run.py for its own runs of the game's Windows image.\n"
                    "run.py --delete-prefix deletes it; the next run makes it again.\n")


def server_folder(prefix):
    """The folder in which Wine's server for a prefix keeps its socket
    while it runs: named by the prefix folder's device and file numbers."""
    try:
        st = os.stat(prefix)
    except OSError:
        return None
    return os.path.join("/tmp", ".wine-%d" % os.getuid(), "server-%x-%x" % (st.st_dev, st.st_ino))


def server_running(prefix):
    folder = server_folder(prefix)
    return bool(folder) and os.path.exists(os.path.join(folder, "socket"))


def delete_prefix(prefix, wait=60):
    """Delete the harness's own prefix: only a folder with its mark, and
    only when no Wine server runs in it (the server ends by itself a few
    seconds after its last program; the harness waits for that and never
    stops one). Returns (True, megabytes) or (False, why not)."""
    real = os.path.realpath(prefix)
    if not os.path.isdir(real):
        return True, 0.0
    problem = prefix_problem(real)
    if problem:
        return False, problem
    if not os.path.isfile(os.path.join(real, PREFIX_MARK)):
        if os.listdir(real):
            return False, "the folder holds no %s" % PREFIX_MARK
        os.rmdir(real)
        return True, 0.0
    until = time.time() + wait
    while server_running(real):
        if time.time() >= until:
            return False, "a Wine server is still running in the prefix (a run is going, or has just ended)"
        time.sleep(1)
    size = 0
    for base, dirs, names in os.walk(real):
        for name in names:
            try:
                size += os.lstat(os.path.join(base, name)).st_size
            except OSError:
                pass
    folder = server_folder(real)
    shutil.rmtree(real)
    if folder and os.path.isdir(folder):
        shutil.rmtree(folder, ignore_errors=True)
    return True, size / 1e6


def wine_environment(prefix, debug="-all"):
    """The environment of every Wine command: the harness's prefix, no
    display, no debug channel unless asked, Wine's first-run downloads and
    menu entries off."""
    env = no_display(dict(os.environ))
    for name in list(env):
        if name.startswith("HALO2_PORT_"):
            del env[name]
    env.update({"WINEPREFIX": os.path.abspath(prefix), "WINEDEBUG": debug, "LC_ALL": "C",
                "WINEDLLOVERRIDES": "mscoree,mshtml=;winemenubuilder.exe=d"})
    return env


def prefix_made(prefix):
    return os.path.isdir(os.path.join(prefix, "drive_c")) and os.path.exists(os.path.join(prefix, "system.reg"))


def ensure_prefix(wine, prefix, log_path, limit=900):
    """Make the harness's prefix when it is not there: Wine sets a new
    prefix up by itself the first time a program runs in it (the harness
    starts a command that does nothing). Returns None, or why it failed."""
    if prefix_made(prefix):
        return None
    mark_prefix(prefix)
    with open(log_path, "w") as log:
        proc = subprocess.Popen([wine, "cmd", "/c", "exit"], cwd=prefix, env=wine_environment(prefix),
                                stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                                start_new_session=True)
        try:
            proc.wait(limit)
        except subprocess.TimeoutExpired:
            stop_group(proc)
            return "Wine did not finish setting the prefix up in %d s" % limit
        except (KeyboardInterrupt, Stopped):
            stop_group(proc)
            raise
    # Wine's server writes the prefix's registry files as it ends, a few
    # seconds after the command: wait for them before judging
    until = time.time() + PREFIX_SETTLE
    while not prefix_made(prefix) and time.time() < until:
        time.sleep(0.5)
    return None if prefix_made(prefix) else "Wine made no prefix (see %s)" % os.path.relpath(log_path, ROOT)


def wine_version(wine):
    try:
        return subprocess.run([wine, "--version"], capture_output=True, text=True, timeout=60,
                              env=no_display(dict(os.environ))).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return "?"


def no_randomisation():
    """In the run's process, before Wine starts: the host's address
    randomisation off, as the probe's and the link's Wine runs have it, so
    two runs have their memory at the same addresses."""
    try:
        import ctypes
        libc = ctypes.CDLL(None, use_errno=True)
        persona = libc.personality(0xffffffff)
        if persona != -1:
            libc.personality(persona | ADDR_NO_RANDOMIZE)
    except (OSError, AttributeError):
        pass


def run_environment(args, prefix, root, script, frame_file, side=None):
    """The Windows program's environment: Wine's, and the port's settings
    with every host path spelled for Wine's Z: drive. With a side folder
    (--xbe-beside) that folder is the run's d:, and the loader's setting
    is left out: the loader has to find the executable beside the data."""
    env = wine_environment(prefix, wine_channels(args))
    env["HALO2_PORT_ROOT"] = wine_path(root)
    env["HALO2_PORT_WINDOWS_SECONDS"] = "%d" % max(1, int(round(args.seconds)))
    if args.data:
        env["HALO2_PORT_DRIVE_D"] = wine_path(side or args.data)
    if args.xbe and not side:
        env[LOADER_SETTING] = wine_path(args.xbe)
    if args.graphics == "vulkan":
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
    if script:
        env["HALO2_PORT_GAMEPAD_SCRIPT"] = wine_path(script)
    if frame_file:
        env["HALO2_PORT_FRAME_FILE"] = wine_path(frame_file)
        if args.exact_frame:
            env["HALO2_PORT_FRAME_NUMBER"] = str(args.frames[0])
    for e in args.env:
        name, _, value = e.partition("=")
        env[name] = value
    return env


def wine_channels(args):
    """WINEDEBUG for the run: the channels asked for, and the file channel
    for the file trace."""
    if args.trace and FILE_CHANNEL not in args.wine_debug.split(","):
        return args.wine_debug + "," + FILE_CHANNEL
    return args.wine_debug


def find_then(name):
    """A second script by its name in port/winplay/scripts (with or
    without .txt), or a path."""
    for cand in (name, os.path.join(SCRIPTS, name), os.path.join(SCRIPTS, name + ".txt")):
        if os.path.isfile(cand):
            return os.path.abspath(cand)
    raise SystemExit("run.py: no second script %r (port/winplay/scripts has: %s)" % (
        name, ", ".join(sorted(os.path.splitext(n)[0] for n in os.listdir(SCRIPTS))
                        if os.path.isdir(SCRIPTS) else "nothing")))


def script_end(steps, hold=0.0):
    """The script second at which a script's last step is over (a press:
    when it comes up again); 0 for no steps."""
    end = 0.0
    for s in steps:
        held = 0.0
        if s["action"] == "press":
            held = max(float(s["words"][1]) if len(s["words"]) > 1 else PRESS_DEFAULT_HOLD, hold)
        end = max(end, s["time"] + held)
    return end


def then_lines(then, delay):
    """The lines a second script adds to a run's script copy: THEN is
    {"path", "at", "length", "rounds"}. Every time counted from the second
    script's start moves to AT (and DELAY later, as the first script's
    steps are); a round after the first begins LENGTH seconds after the
    one before. A +SECONDS time stays. Comment lines are kept in the first
    round only."""
    with open(then["path"]) as f:
        raws = [raw.rstrip("\n") for raw in f]
    lines = []
    then["later_line"] = None   # the copy's line at which the second round begins
    for k in range(then["rounds"]):
        shift = then["at"] + delay + k * then["length"]
        if k == 1:
            then["later_line"] = then.get("first_line", 1) + len(lines)
        lines.append("# the second script%s, from script second %g" % (
            ", round %d" % (k + 1) if then["rounds"] > 1 else "", shift))
        for raw in raws:
            text, mark, note = raw.partition("#")
            words = text.split()
            if not words:
                if k == 0:
                    lines.append(raw)
                continue
            if not words[0].startswith("+"):
                try:
                    words[0] = "%g" % (float(words[0]) + shift)
                except ValueError:
                    pass
            lines.append(" ".join(words) + (" " if mark else "") + mark + note)
    return lines


def delayed_script(script, delay, out, hold=0.0, then=None):
    """A copy of a gamepad script with every step DELAY seconds later (the
    times counted from the script's start move; a +SECONDS time, counted
    from the step before, stays) and, with HOLD, every press held HOLD
    seconds or longer. Each line keeps its number and its comment, so the
    report's notes still fit. On a busy machine the game's first screens
    come later than a script expects, and a press that comes before its
    screen is lost; and the menus draw a frame every few seconds, so a
    short press can fall between two reads of the gamepad. With THEN, a
    second script's steps follow the first's (then_lines)."""
    lines = []
    with open(script or os.devnull) as f:
        for raw in f:
            text, mark, note = raw.rstrip("\n").partition("#")
            words = text.split()
            changed = False
            if words and not words[0].startswith("+") and delay:
                try:
                    words[0] = "%g" % (float(words[0]) + delay)
                    changed = True
                except ValueError:
                    pass
            if hold and len(words) >= 3 and words[1] == "press":
                try:
                    if len(words) == 3:
                        words.append("%g" % max(hold, PRESS_DEFAULT_HOLD))
                        changed = True
                    elif float(words[3]) < hold:
                        words[3] = "%g" % hold
                        changed = True
                except ValueError:
                    pass
            if changed:
                text = " ".join(words) + (" " if mark else "")
            lines.append(text + mark + note)
    if then:
        then["first_line"] = len(lines) + 1
        lines += then_lines(then, delay)
    with open(out, "w") as f:
        f.write("\n".join(lines) + "\n")
    return out


def title_frame(progress, before=None):
    """The title screen's first frame in a run's frame notes, [(run
    second, frame number)] in order: the first note that comes after a
    pause (TITLE_PAUSE seconds or more with at most TITLE_PAUSE_FRAMES
    frames drawn), once the start's first frames are through. Returns
    (second, frame number, the second of the note before the pause), or
    None when the notes show no such pause (a run without data has
    none). With BEFORE (the run second the script's second press went
    down), only a pause that began before it counts: the menus took that
    press, so a later pause is not the title screen's (round 333: with
    the port pull request's images the start's pause lasted 2.5 to 5.0 s
    where it was seen, and in three runs none was seen; the first pause
    then came in the level's load, 200 s on)."""
    for (a, na), (b, nb) in zip(progress, progress[1:]):
        if before is not None and a >= before:
            return None
        if na >= TITLE_AFTER_FRAME and nb - na <= TITLE_PAUSE_FRAMES and b - a >= TITLE_PAUSE:
            return b, nb, a
    return None


def second_down(pressed):
    """The run second the second press went down (PRESSED: presses()
    rows), or None."""
    return pressed[1][0] if len(pressed) > 1 else None


def first_press(steps):
    """The script second at which a script's first button goes down (the
    title screen's press), or None for a script with no button step."""
    times = [s["time"] for s in steps if s["action"] in ("press", "down")]
    return min(times) if times else None


def read_title_times(path, graphics, trace):
    """The title times measured by this machine's earlier runs with the
    same graphics backend and the same file trace setting: the newest
    TITLE_SAMPLE of the table's rows, in seconds."""
    got = []
    try:
        with open(path) as f:
            for line in f:
                cells = line.rstrip("\n").split("\t")
                if len(cells) < 6 or cells[3] != graphics or cells[4] != ("on" if trace else "off"):
                    continue
                try:
                    got.append(float(cells[5]))
                except ValueError:
                    pass
    except OSError:
        pass
    return got[-TITLE_SAMPLE:]


def note_title_time(path, name, library, graphics, trace, title, began, delay):
    """Add one run's measured title time to the table (one short line,
    written whole, so runs side by side do not mix theirs)."""
    try:
        load = "%.1f" % os.getloadavg()[0]
    except OSError:
        load = "?"
    row = (time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), name, library, graphics, "on" if trace else "off",
           "%.1f" % title[0], "%d" % title[1], "%.1f" % began if began is not None else "-", "%g" % delay, load)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    head = "" if os.path.exists(path) else "\t".join(TITLE_TIMES_HEAD) + "\n"
    fd = os.open(path, os.O_WRONLY | os.O_APPEND | os.O_CREAT, 0o644)
    try:
        os.write(fd, (head + "\t".join(row) + "\n").encode())
    finally:
        os.close(fd)


def auto_delay(first, measured, margin=TITLE_MARGIN):
    """--script-delay auto: (seconds, why). Every step of the script goes
    later by whole seconds, so that its first press (script second FIRST)
    begins MARGIN seconds after the latest of the title times measured,
    or after TITLE_FALLBACK when none was. Never earlier than the
    script's own times."""
    if first is None:
        return 0.0, "auto: the script has no button step"
    latest = max(measured) if measured else TITLE_FALLBACK
    delay = float(max(0, -int(-(latest + margin - first) // 1)))
    if measured:
        why = "auto: the title's first frame came at %.1f to %.1f s in the %d runs measured last here" % (
            min(measured), latest, len(measured))
    else:
        why = "auto: no title time measured here yet, so %.1f s is taken" % latest
    return delay, why + "; the first press, at script second %g, begins %g s after that" % (first, margin)


def first_down(lines, origin):
    """The run second at which the scripted gamepad's first button went
    down, from the run's lines so far [(time, text)], or None."""
    for when, text in lines:
        m = PAD_STEP_RE.match(text)
        if m and re.search(r" down( |$)", m.group(3)):
            return when - origin
    return None


def presses(lines, origin):
    """The scripted gamepad's presses so far, from the run's lines: [(run
    second down, run second up or None, script line)], a button's down
    step with the next up step of the same button."""
    got, held = [], {}
    for when, text in lines:
        m = PAD_STEP_RE.match(text)
        if not m:
            continue
        words = m.group(3).split()
        if len(words) >= 2 and words[1] == "down":
            held[words[0]] = len(got)
            got.append([when - origin, None, int(m.group(2))])
        elif len(words) >= 2 and words[1] == "up" and words[0] in held:
            got[held.pop(words[0])][1] = when - origin
    return [tuple(g) for g in got]


def frames_while_down(progress, down, up, not_before=None):
    """How many of a run's frame notes [(run second, frame number)] came
    while a button was down (from DOWN to PRESS_SLACK after UP), at or
    after NOT_BEFORE when that is given: each is a frame the game drew,
    and read the gamepad for, with the button down."""
    return sum(1 for second, _ in progress if down < second <= up + PRESS_SLACK and
               (not_before is None or second >= not_before))


def first_press_lost(progress, down, up, title):
    """Why the title screen cannot have taken a run's first press, down
    from DOWN to UP, or None when it can have. The game takes a press as
    it goes down, at the first frame drawn while the button is down; the
    title screen is ready from the frame before its pause (TITLE, what
    title_frame() gives)."""
    seen = [second for second, _ in progress if down < second <= up + PRESS_SLACK]
    if not seen:
        return "no frame was drawn while it was down"
    if seen[0] < title[2]:
        return "it went down before the title screen was ready, and the game takes a press as it goes down"
    return None


def note_presses(summary, progress, pressed, title):
    """Put into a run's summary what its frame notes say of the title
    screen and of each press: PROGRESS the notes [(run second, frame
    number)], PRESSED the presses [(down, up or None, script line)],
    TITLE what title_frame() gave (None for a run without data). For each
    press, the frames drawn while it was down (the first press: from the
    frame before the title's pause on, and why the title screen cannot
    have taken it, if it cannot)."""
    for key in ("title", "presses", "menu frame seconds"):
        summary.pop(key, None)
    began = pressed[0][0] if pressed else None
    if title:
        summary["title"] = {"second": title[0], "frame": title[1], "ready": title[2], "first press began": began,
                            "after the title": began - title[0] if began is not None else None}
    if not progress:
        return
    counted = []
    for i, (down, up, line) in enumerate(pressed):
        if up is None:
            continue
        first = bool(title and i == 0)
        n = frames_while_down(progress, down, up, title[2] if first else None)
        counted.append({"line": line, "down": down, "up": up, "frames while down": n})
        if first:
            counted[-1]["lost"] = summary["title"]["lost"] = first_press_lost(progress, down, up, title)
        for p in summary.get("gamepad") or []:
            if p.get("line") == line and abs(p.get("run second", -1) - down) < 1e-6:
                p["frames while down"] = n
                if first:
                    p["lost"] = counted[-1]["lost"]
    summary["presses"] = counted
    # the longest wait for a frame from the first press to the last
    if counted:
        span = [s for s, _ in progress if counted[0]["down"] - 10 <= s <= counted[-1]["up"] + 10]
        gaps = [b - a for a, b in zip(span, span[1:])]
        summary["menu frame seconds"] = max(gaps) if gaps else None


def presses_of_steps(steps):
    """A finished run's presses from its summary's gamepad steps: [(run
    second down, run second up or None, script line)]."""
    got, held = [], {}
    for p in steps:
        words = p.get("what", "").split() if "line" in p else []
        if len(words) >= 2 and words[1] == "down":
            held[words[0]] = len(got)
            got.append([p["run second"], None, p["line"]])
        elif len(words) >= 2 and words[1] == "up" and words[0] in held:
            got[held.pop(words[0])][1] = p["run second"]
    return [tuple(g) for g in got]


def read_progress(run_dir):
    """A finished run's frame notes from its folder: [(run second, frame
    number)]."""
    got = []
    try:
        with open(os.path.join(run_dir, "progress.tsv")) as f:
            for line in f.read().splitlines()[1:]:
                cells = line.split("\t")
                try:
                    got.append((float(cells[0]), int(cells[1])))
                except (ValueError, IndexError):
                    pass
    except OSError:
        pass
    return got


# ---------------------------------------------------------------- watched values
#
# --watch reads the game's own globals while the run goes, from outside: the
# Wine process that holds the image is one of the run's own processes, so
# the harness reads its memory the way port/link.py's --watch reads a Linux
# run's (/proc/<pid>/mem), at the addresses the image's map gives. Nothing
# is written and nothing is stopped. A spec is NAME, then steps (+OFFSET adds
# to the address, ->OFFSET reads the pointer there and adds OFFSET to it),
# then :KIND (WATCH_KINDS; default u32). NAME is the global's name in the
# game's source.

WATCH_SPEC_RE = re.compile(r"^(\w+)((?:(?:->|\+)(?:0x[0-9a-fA-F]+|\d+))*)(?::(\w+))?$")
WATCH_STEP_RE = re.compile(r"(->|\+)(0x[0-9a-fA-F]+|\d+)")
WATCH_KINDS = {"u8": ("<B", 1), "u16": ("<H", 2), "u32": ("<I", 4), "i32": ("<i", 4), "u64": ("<Q", 8),
               "f32": ("<f", 4), "f32x3": ("<3f", 12)}
# names for groups of specs: the render camera (include/camera_storage.h, at
# the start of g_render_view_storage): its point (field_0) and its first
# vector (field_c), three floats each
WATCH_ALIASES = {"camera": ("g_render_view_storage:f32x3", "g_render_view_storage+0xc:f32x3")}
WATCH_EVERY = 1.0           # seconds between two reads (--watch-every)
WATCH_MOVED = 0.05          # a point that went this far or more in a span moved in it
WATCH_TURNED = 2.0          # a direction that turned this many degrees or more in a span turned in it
WATCH_JUMP = 10.0           # a point that went this far between two reads jumped (a cut, a new view)
WATCH_UNIT = (0.9, 1.1)     # three floats whose length is always in here are a direction
# three floats read as one of these are idle: the render camera holds them
# between two views (the game sets them back before a view of its own, such
# as a menu's), so they are counted apart and left out of the movement
WATCH_IDLE = ([0.0, 0.0, 0.0], [1.0, 0.0, 0.0])


def watch_specs(specs):
    """--watch's specs, aliases expanded: [(spec, name, [(through, offset)],
    kind)], and the specs not understood."""
    got, bad = [], []
    for raw in specs:
        for spec in WATCH_ALIASES.get(raw.strip(), (raw.strip(),)):
            m = WATCH_SPEC_RE.match(spec)
            if not m or (m.group(3) or "u32") not in WATCH_KINDS:
                bad.append(raw)
                continue
            steps = [(k == "->", int(v, 0)) for k, v in WATCH_STEP_RE.findall(m.group(2) or "")]
            got.append((spec, m.group(1), steps, m.group(3) or "u32"))
    return got, bad


def symbol_address(rows, name):
    """A global's address in a Windows image's map rows [(address,
    decorated name)]: a C++ global is '?NAME@@...', a C one '_NAME'."""
    for address, decorated in rows:
        if decorated.startswith("?%s@@" % name) or decorated in ("_" + name, name):
            return address
    return None


def image_header(image):
    """The bytes a mapped image's PE header starts with: the signature,
    the file header and the start of the optional header (60 bytes at the
    offset the DOS header names), with that offset; (None, None) when the
    file is not a PE image."""
    try:
        with open(image, "rb") as f:
            head = f.read(4096)
    except OSError:
        return None, None
    if len(head) < 0x40 or head[:2] != b"MZ":
        return None, None
    at = struct.unpack_from("<I", head, 0x3c)[0]
    if at + 60 > len(head) or head[at:at + 4] != b"PE\0\0":
        return None, None
    return at, head[at:at + 60]


def session_processes(session):
    """The pids whose session is SESSION (the run's: it was started in a
    session of its own), the session's leader first."""
    got = []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/stat" % entry) as f:
                stat = f.read()
            fields = stat[stat.rindex(")") + 2:].split()
            if int(fields[3]) == session:
                got.append(int(entry))
        except (OSError, ValueError, IndexError):
            continue
    return sorted(got, key=lambda p: (p != session, p))


def mapped_bases(pid, image):
    """Where /proc/PID/maps has the image file's first page mapped, if it
    does (Wine may copy an image into memory instead of mapping it)."""
    real = os.path.realpath(image)
    bases = []
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                parts = line.split(None, 5)
                if len(parts) == 6 and parts[5].strip() == real and int(parts[2], 16) == 0:
                    bases.append(int(parts[0].split("-")[0], 16))
    except (OSError, ValueError):
        pass
    return bases


class Watcher:
    """Reads --watch's values from the run's Wine process: finds the
    process that holds the image (its PE header at the image's base) among
    the run's session, then reads each spec every EVERY seconds."""

    def __init__(self, image, map_file, specs, every=WATCH_EVERY):
        self.image, self.every = image, every
        self.specs, self.bad = watch_specs(specs)
        rows = read_map(map_file)[0]
        self.addresses = dict((name, symbol_address(rows, name)) for _, name, _, _ in self.specs)
        self.header_at, self.header = image_header(image)
        self.pid, self.base, self.mem, self.last = None, None, None, None
        self.samples = []       # (run second, [value or None])
        self.unread = 0         # reads before the image's process was found
        self.problem = None

    def missing(self):
        return sorted(set(name for name, a in self.addresses.items() if a is None))

    def _find(self, session):
        if self.header is None:
            self.problem = "the image has no PE header to find its process by"
            return False
        for pid in session_processes(session):
            for base in mapped_bases(pid, self.image) + [IMAGE_BASE]:
                try:
                    mem = open("/proc/%d/mem" % pid, "rb", buffering=0)
                except OSError as e:
                    self.problem = "/proc/%d/mem cannot be opened (%s)" % (pid, e.strerror)
                    break
                got = self._read(mem, base + self.header_at, len(self.header))
                if got == self.header:
                    self.pid, self.base, self.mem, self.problem = pid, base, mem, None
                    return True
                mem.close()
        return False

    @staticmethod
    def _read(mem, address, size):
        try:
            mem.seek(address)
            got = mem.read(size)
            return got if len(got) == size else None
        except (OSError, ValueError, OverflowError):
            return None

    def value(self, spec):
        _, name, steps, kind = spec
        address = self.addresses.get(name)
        if address is None:
            return None
        address += self.base - IMAGE_BASE
        for through, offset in steps:
            if through:
                raw = self._read(self.mem, address, 4)
                address = struct.unpack("<I", raw)[0] if raw else 0
                if not address:
                    return None
            address += offset
        form, size = WATCH_KINDS[kind]
        raw = self._read(self.mem, address, size)
        if raw is None:
            return None
        got = struct.unpack(form, raw)
        return got[0] if len(got) == 1 else list(got)

    def find(self, session):
        """Find the image's process with nothing to read yet (the live pad's
        search needs it)."""
        if self.mem is None:
            self._find(session)
        return self.pid

    def poll(self, second, session):
        """Read every spec if EVERY seconds have gone since the last read."""
        if not self.specs or (self.last is not None and second - self.last < self.every):
            return
        self.last = second
        if self.mem is None and not self._find(session):
            self.unread += 1
            return
        # the second as watch.tsv keeps it, so --report-only sums the same
        # reads up into the same spans
        self.samples.append((round(second, 3), [self.value(s) for s in self.specs]))

    def close(self):
        if self.mem is not None:
            self.mem.close()
            self.mem = None

    def where(self):
        return {"pid found": self.pid is not None, "image base": "0x%x" % self.base if self.base is not None
                else None, "addresses": dict((n, "0x%x" % a if a is not None else None)
                                             for n, a in self.addresses.items())}


def watch_cell(value):
    if value is None:
        return "-"
    if isinstance(value, list):
        return ",".join("%.4f" % v for v in value)
    if isinstance(value, float):
        return "%.6g" % value
    return "%d" % value


def write_watch_table(path, specs, samples):
    """watch.tsv: each read's run second to the millisecond, as the
    watcher kept it (--report-only sums the table up again, and a read
    taken just after a step must stay in that step's span), then its
    values."""
    with open(path, "w") as f:
        f.write("seconds\t" + "\t".join(s[0] for s in specs) + "\n")
        for second, values in samples:
            f.write("%.3f\t%s\n" % (second, "\t".join(watch_cell(v) for v in values)))


def read_watch_table(path):
    """A finished run's watch.tsv: ([spec], [(second, [value or None])])."""
    specs, samples = [], []
    try:
        with open(path) as f:
            lines = f.read().splitlines()
    except OSError:
        return specs, samples
    if lines:
        specs = lines[0].split("\t")[1:]
    for line in lines[1:]:
        cells = line.split("\t")
        vals = []
        for c in cells[1:]:
            if c == "-":
                vals.append(None)
            elif "," in c:
                vals.append([float(x) for x in c.split(",")])
            else:
                vals.append(float(c) if any(ch in c for ch in ".en") else int(c))
        samples.append((float(cells[0]), vals))
    return specs, samples


def distance(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5


def is_direction(values):
    vs = [v for v in values if isinstance(v, list) and len(v) == 3]
    return bool(vs) and all(WATCH_UNIT[0] <= distance(v, (0, 0, 0)) <= WATCH_UNIT[1] for v in vs)


def angles(v):
    """A direction's (up-down angle, turn angle) in degrees: the third
    float is up, as the game's world has it."""
    import math
    n = distance(v, (0, 0, 0)) or 1.0
    return math.degrees(math.asin(max(-1.0, min(1.0, v[2] / n)))), math.degrees(math.atan2(v[1], v[0]))


def turn(a, b):
    """The angles from direction A to direction B: (up-down change, turn
    change), each in degrees, the turn taken the short way round."""
    pa, ya = angles(a)
    pb, yb = angles(b)
    dy = (yb - ya + 180.0) % 360.0 - 180.0
    return pb - pa, dy


def pad_spans(pad, copy=None):
    """The scripted gamepad's steps (a summary's "gamepad" rows) as spans
    of the run: [(run second from, run second to or None, the copy's line,
    what it did, (round, step, the step's line) of the second script or
    None)]. A step's span lasts until the next step (steps at the same
    second: only the last has a span). COPY is the script copy the run
    read (then_steps())."""
    steps = [(p["run second"], p["line"], p["what"]) for p in pad if "line" in p and "run second" in p]
    own = then_steps(copy) if copy else {}
    spans = []
    for i, (second, line, what) in enumerate(steps):
        nxt = steps[i + 1][0] if i + 1 < len(steps) else None
        spans.append((second, nxt, line, what, own.get(line)))
    return spans


THEN_HEAD_RE = re.compile(r"^# the second script(?:, round (\d+))?, from script second ")


def then_steps(copy):
    """{a script copy's line: (round, step, the step's line without its
    time)} for the second script's steps, from the copy's own round
    headings (then_lines()): the second script's steps are numbered from 1
    in each round."""
    got, rnd, step = {}, None, 0
    try:
        with open(copy) as f:
            for n, raw in enumerate(f, 1):
                m = THEN_HEAD_RE.match(raw)
                if m:
                    rnd, step = int(m.group(1) or 1), 0
                    continue
                if rnd is None or not raw.partition("#")[0].split():
                    continue
                step += 1
                text, mark, note = raw.rstrip("\n").partition("#")
                got[n] = (rnd, step, " ".join(text.split()[1:]) + (" #" + note if mark else ""))
    except OSError:
        pass
    return got


def inside(samples, start, end, index):
    """The first and the last read of watch INDEX inside a span (from
    START to END), each (second, value), or None when fewer than two reads
    fall in it: a read before the span's step would count what the step
    before it did."""
    got = [(s, vals[index]) for s, vals in samples if start <= s <= end and vals[index] is not None]
    return (got[0], got[-1]) if len(got) >= 2 else None


def watch_summary(specs, samples, spans, unread=0, where=None):
    """What a run's watched values did: for each spec its reads, distinct
    values and changes; three floats as a point (how far it went, its
    jumps) or as a direction (its angles); and for the second script's
    lines, what each point and direction did in that line's spans."""
    out = {"specs": [], "where": where or {}, "reads": len(samples), "reads before the process was found": unread}
    # a read where every three floats are idle (WATCH_IDLE) is no view's
    idle = [all(v in WATCH_IDLE for v in vals if isinstance(v, list)) and any(isinstance(v, list) for v in vals)
            for _, vals in samples]
    samples = [(s, [None if isinstance(v, list) and off else v for v in vals])
               for (s, vals), off in zip(samples, idle)]
    for i, spec in enumerate(specs):
        vals = [(s, v[i]) for s, v in samples if v[i] is not None]
        row = {"spec": spec, "read": len(vals), "unread": len(samples) - len(vals)}
        if any(idle):
            row["idle"] = sum(1 for (_, v), off in zip(samples, idle) if off)
        if vals:
            row["first"] = {"second": vals[0][0], "value": vals[0][1]}
            row["last"] = {"second": vals[-1][0], "value": vals[-1][1]}
            changes = [s for (s, v), (_, w) in zip(vals[1:], vals) if v != w]
            row["changes"] = len(changes)
            row["first change"] = changes[0] if changes else None
            row["distinct"] = len(set(json.dumps(v) for _, v in vals))
            if all(isinstance(v, list) and len(v) == 3 for _, v in vals):
                if is_direction([v for _, v in vals]):
                    row["kind"] = "direction"
                    ups = [angles(v)[0] for _, v in vals]
                    row["up-down angle range"] = [min(ups), max(ups)]
                else:
                    row["kind"] = "point"
                    steps = [distance(v, w) for (_, v), (_, w) in zip(vals[1:], vals)]
                    row["path"] = sum(d for d in steps if d < WATCH_JUMP)
                    row["jumps"] = sum(1 for d in steps if d >= WATCH_JUMP)
                    row["moving reads"] = sum(1 for d in steps if WATCH_MOVED <= d < WATCH_JUMP)
                    row["farthest from the first"] = max(distance(v, vals[0][1]) for _, v in vals)
        out["specs"].append(row)
    # the second script's steps: in each span (from a step to the next),
    # a point's path from the span's first read to its last (jumps left
    # out) and a direction's change from its first read to its last
    by_line = {}
    for start, end, line, what, own in spans:
        if own is None or end is None or end - start < 1.0:
            continue
        key = own[1]
        entry = by_line.setdefault(key, {"step": key, "line": own[2], "what": what, "spans": 0, "per spec": {}})
        entry["spans"] += 1
        for i, row in enumerate(out["specs"]):
            kind = row.get("kind")
            if kind not in ("point", "direction"):
                continue
            got = [v[i] for s, v in samples if start <= s <= end and v[i] is not None]
            if len(got) < 2:
                continue
            cell = entry["per spec"].setdefault(row["spec"], {"spans read": 0, "values": [], "jumps": 0})
            cell["spans read"] += 1
            if kind == "point":
                steps = [distance(a, b) for a, b in zip(got, got[1:])]
                cell["jumps"] += sum(1 for d in steps if d >= WATCH_JUMP)
                cell["values"].append(round(sum(d for d in steps if d < WATCH_JUMP), 4))
            else:
                cell["values"].append([round(x, 2) for x in turn(got[0], got[-1])])
    for entry in by_line.values():
        for spec, cell in entry["per spec"].items():
            vals = cell["values"]
            if vals and isinstance(vals[0], list):
                ups = sorted(v[0] for v in vals)
                turns = sorted(v[1] for v in vals)
                cell["up-down change, median"] = ups[len(ups) // 2]
                cell["turn change, median"] = turns[len(turns) // 2]
                cell["turned"] = sum(1 for u, t in vals if abs(u) >= WATCH_TURNED or abs(t) >= WATCH_TURNED)
                cell["up"] = sum(1 for u, _ in vals if u >= WATCH_TURNED)
                cell["down"] = sum(1 for u, _ in vals if u <= -WATCH_TURNED)
            else:
                ds = sorted(vals)
                cell["moved"] = sum(1 for v in ds if v >= WATCH_MOVED)
                cell["median"] = ds[len(ds) // 2] if ds else None
                cell["most"] = ds[-1] if ds else None
    out["second script steps"] = [by_line[k] for k in sorted(by_line)]
    return out


def watch_text(w):
    """The report's lines on the watched values."""
    lines = ["", "Watched values (%d reads; %s):" % (
        w.get("reads", 0), "the image's process found at base %s" % w["where"]["image base"]
        if w.get("where", {}).get("image base") else "the image's process not found")]
    if w.get("problem"):
        lines.append("- %s" % w["problem"])
    if w.get("missing"):
        lines.append("- not in the image's map: %s" % ", ".join(w["missing"]))
    for row in w.get("specs", []):
        text = "- %s: %d read, %d unread%s" % (row["spec"], row["read"], row["unread"],
                                              " (%d of them idle: a point of zeros or the first axis, held between "
                                              "two views)" % row["idle"] if row.get("idle") else "")
        if row.get("read"):
            text += ", %d distinct values, %d changes%s" % (
                row["distinct"], row["changes"], " (the first at %.0f s)" % row["first change"]
                if row.get("first change") is not None else "")
        if row.get("kind") == "point":
            text += "; a point: %.2f along its path (%d reads moving), %d jumps of %g or more, at most %.2f " \
                    "from its first value" % (row["path"], row["moving reads"], row["jumps"], WATCH_JUMP,
                                              row["farthest from the first"])
        elif row.get("kind") == "direction":
            text += "; a direction: up-down angle from %.1f to %.1f degrees" % tuple(row["up-down angle range"])
        lines.append(text)
    if w.get("second script steps"):
        lines += ["", "The second script's steps (each span from the step to the next; a point's path inside it, "
                      "a direction's change in degrees from its first read to its last):", "",
                  "| Step | Its line | Spans | %s |" % " | ".join(
                      "%s (%s)" % (r["spec"], r.get("kind")) for r in w["specs"]
                      if r.get("kind") in ("point", "direction")),
                  "| --- | --- | --- | %s |" % " | ".join(
                      "---" for r in w["specs"] if r.get("kind") in ("point", "direction"))]
        for entry in w["second script steps"]:
            cells = []
            for r in w["specs"]:
                if r.get("kind") not in ("point", "direction"):
                    continue
                c = entry["per spec"].get(r["spec"])
                if not c:
                    cells.append("not read")
                elif r["kind"] == "point":
                    cells.append("moved in %d of %d, median %s, most %s%s" % (
                        c["moved"], c["spans read"], "%.2f" % c["median"] if c["median"] is not None else "-",
                        "%.2f" % c["most"] if c["most"] is not None else "-",
                        ", %d jumps left out" % c["jumps"] if c["jumps"] else ""))
                else:
                    cells.append("turned in %d of %d (up %d, down %d), median up-down %+.1f, turn %+.1f" % (
                        c["turned"], c["spans read"], c["up"], c["down"], c["up-down change, median"],
                        c["turn change, median"]))
            lines.append("| %d | `%s` | %d | %s |" % (entry["step"], entry["line"].replace("|", "/"), entry["spans"],
                                                     " | ".join(cells)))
    return lines


# ---------------------------------------------------------------- the live pad

# --pad live: the harness plays the gamepad itself. The Windows gamepad
# backend (port/runtime/gamepad_windows.c) loads the library that
# HALO2_PORT_GAMEPAD_LIBRARY names in place of the system's, and
# port/runtime's own test has a stand-in for that library
# (gamepad_windows_test.cpp built with its library define): its four
# gamepads are records in its own memory, set by nobody but the test. The
# harness builds that stand-in the way port/runtime/test.py does (the file,
# the define and the export list are read from test.py's table), the run
# loads it, and the harness writes the first gamepad's record from outside,
# through /proc, as the steps come due: the same steps the runtime's script
# reader makes of the run's script copy, and with --answer-view presses
# chosen from what the camera shows. The record's layout and the button
# bits are read from the stand-in's source; nothing here names a library
# call.

PAD_SOURCE = os.path.join(ROOT, "port", "runtime", "gamepad_windows_test.cpp")
RUNTIME_TEST = os.path.join(ROOT, "port", "runtime", "test.py")
PAD_TABLE = "WINDOWS_TEST_LIBRARIES"    # runtime test.py's table: (library, define, {export: symbol})
PAD_RECORDS = "port_fake_gamepads"      # the stand-in's four gamepad records, as it exports them
PAD_STRUCT = "fake_gamepad"
PAD_TYPES = {"long": ("i", 4), "unsigned long": ("I", 4), "short": ("h", 2), "unsigned short": ("H", 2),
             "char": ("b", 1), "unsigned char": ("B", 1)}
PAD_FIELDS = ("plugged_in", "buttons", "left_trigger", "right_trigger", "left_x", "left_y", "right_x", "right_y")
# the game's button names (port/play's scripts) and the stand-in's bit names
# (its FAKE_ enum); the bumpers are the white and the black button, as
# gamepad_windows.c maps them; the triggers are bytes of their own
PAD_BUTTONS = {"a-button": "A", "b-button": "B", "x-button": "X", "y-button": "Y",
               "black-button": "RIGHT_BUMPER", "white-button": "LEFT_BUMPER", "dpad-up": "UP",
               "dpad-down": "DOWN", "dpad-left": "LEFT", "dpad-right": "RIGHT", "start-button": "START",
               "back-button": "BACK", "left-thumb": "LEFT_THUMB", "right-thumb": "RIGHT_THUMB"}
PAD_TRIGGERS = {"left-trigger": "left_trigger", "right-trigger": "right_trigger"}
PAD_ANALOG = ("a-button", "b-button", "x-button", "y-button", "black-button", "white-button", "left-trigger",
              "right-trigger")      # the game's analog buttons (gamepad_script.c's table)
PAD_TARGET = "i686-pc-windows-msvc"
PAD_FOLDER = "pad-library"          # build/winplay/pad-library: the stand-in, built once and kept
PAD_FIND_EVERY = 0.5                # seconds between two searches of the process for the stand-in


def pad_library_table(path=RUNTIME_TEST, test=os.path.basename(PAD_SOURCE)):
    """port/runtime/test.py's entry for the stand-in library: (library
    file name, define, {export name: symbol}), read from its table without
    running the file; None when it has none."""
    import ast
    try:
        with open(path) as f:
            tree = ast.parse(f.read())
    except (OSError, SyntaxError):
        return None
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(getattr(t, "id", None) == PAD_TABLE for t in node.targets):
            try:
                table = ast.literal_eval(node.value)
            except ValueError:
                return None
            entry = table.get(test)
            if isinstance(entry, tuple) and len(entry) == 3 and isinstance(entry[2], dict):
                return entry
    return None


def pad_layout(text):
    """The stand-in's gamepad record from its source text: {"fields":
    {name: (offset, struct form)}, "size": the record's size, "bits":
    {FAKE_ name without the prefix: bit}}. Raises ValueError when a field
    the harness writes or a button bit is missing."""
    m = re.search(r"struct\s+%s\s*\{(.*?)\};" % PAD_STRUCT, text, re.S)
    if not m:
        raise ValueError("no struct %s" % PAD_STRUCT)
    fields, at, widest = {}, 0, 1
    for raw in m.group(1).splitlines():
        line = raw.split("//")[0].strip()
        f = re.match(r"^(?:volatile\s+)?((?:unsigned\s+)?(?:long|short|char))\s+(\w+)\s*;", line)
        if not f:
            continue
        form, size = PAD_TYPES[" ".join(f.group(1).split())]
        at = (at + size - 1) // size * size
        fields[f.group(2)] = (at, "<" + form)
        at += size
        widest = max(widest, size)
    missing = [n for n in PAD_FIELDS if n not in fields]
    if missing:
        raise ValueError("struct %s has no %s" % (PAD_STRUCT, ", ".join(missing)))
    bits = dict((n, int(v, 16)) for n, v in re.findall(r"\bFAKE_(\w+)\s*=\s*0x([0-9A-Fa-f]+)", text))
    missing = sorted(set(PAD_BUTTONS.values()) - set(bits))
    if missing:
        raise ValueError("no button bit for %s" % ", ".join(missing))
    return {"fields": fields, "size": (at + widest - 1) // widest * widest, "bits": bits}


def find_tool(*names):
    for n in names:
        if shutil.which(n):
            return shutil.which(n)
    return None


def pad_library_commands(out_dir, entry, clang, lld):
    """The stand-in's compile and link, as port/runtime/test.py makes them
    for its test: the source with the define, for the 32-bit Windows target,
    then a DLL with no entry point and no C library, its calls exported
    under the names the table gives."""
    library, define, exports = entry
    obj = os.path.join(out_dir, os.path.splitext(library)[0] + ".obj")
    dll = os.path.join(out_dir, library)
    compile_cmd = [clang, "--target=" + PAD_TARGET, "-O1", "-x", "c++", define, "-c", PAD_SOURCE, "-o", obj]
    link_cmd = [lld, "/NOLOGO", "/MACHINE:X86", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/SAFESEH:NO",
                "/OUT:" + dll] + ["/EXPORT:%s=%s" % (n, s) for n, s in sorted(exports.items())] + [obj]
    return compile_cmd, link_cmd, dll


def pad_library(args, dry=False):
    """The stand-in library's file for a live-pad run: --pad-library, or
    built from port/runtime's source (again only when the source or the
    table changed). Returns (path, note); raises SystemExit when it cannot
    be had."""
    if args.pad_library:
        path = os.path.abspath(args.pad_library)
        if not dry and not os.path.isfile(path):
            raise SystemExit("run.py: --pad-library names no file")
        return path, "the file named"
    entry = pad_library_table()
    if not entry:
        raise SystemExit("run.py: --pad live: port/runtime/test.py has no %s entry for %s" % (
            PAD_TABLE, os.path.basename(PAD_SOURCE)))
    if PAD_RECORDS not in entry[2]:
        raise SystemExit("run.py: --pad live: the stand-in library exports no %s" % PAD_RECORDS)
    out_dir = os.path.join(args.out, PAD_FOLDER)
    clang, lld = find_tool("clang", "clang-18"), find_tool("lld-link", "lld-link-18")
    compile_cmd, link_cmd, dll = pad_library_commands(out_dir, entry, clang or "clang", lld or "lld-link")
    note_path = dll + ".built.json"
    note = {"compile": compile_cmd, "link": link_cmd, "source mtime": os.path.getmtime(PAD_SOURCE)
            if os.path.isfile(PAD_SOURCE) else None}
    try:
        with open(note_path) as f:
            same = json.load(f) == note and os.path.isfile(dll)
    except (OSError, ValueError):
        same = False
    if dry:
        return dll, "kept" if same else "to build: %s; %s" % (" ".join(tidy(c) for c in compile_cmd),
                                                              " ".join(tidy(c) for c in link_cmd))
    if same:
        return dll, "built before"
    if not clang or not lld:
        raise SystemExit("run.py: --pad live needs clang and lld-link to build the stand-in gamepad library "
                         "(or --pad-library FILE)")
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "build.log"), "w") as log:
        for cmd in (compile_cmd, link_cmd):
            log.write(" ".join(cmd) + "\n")
            log.flush()
            p = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT)
            if p.returncode != 0:
                raise SystemExit("run.py: the stand-in gamepad library does not build (%s)" %
                                 os.path.relpath(os.path.join(out_dir, "build.log"), ROOT))
    with open(note_path, "w") as f:
        json.dump(note, f)
    return dll, "built for this run"


def pe_exports(read, base):
    """{export name: address} of the PE image mapped at BASE, read through
    READ(address, size) (bytes or None); {} when BASE holds no image."""
    head = read(base, 0x40)
    if not head or head[:2] != b"MZ":
        return {}
    at = struct.unpack_from("<I", head, 0x3c)[0]
    if not 0x40 <= at < 0x1000:
        return {}
    pe = read(base + at, 24 + 0x68)
    if not pe or pe[:4] != b"PE\0\0" or struct.unpack_from("<H", pe, 24)[0] != 0x10b:
        return {}
    rva, size = struct.unpack_from("<II", pe, 24 + 0x60)
    if not rva or not 40 <= size < 0x100000:
        return {}
    d = read(base + rva, 40)
    if not d:
        return {}
    functions, names = struct.unpack_from("<II", d, 20)
    at_functions, at_names, at_ordinals = struct.unpack_from("<III", d, 28)
    if functions > 4096 or names > 4096:
        return {}
    table = read(base + at_functions, 4 * functions) if functions else b""
    name_rvas = read(base + at_names, 4 * names) if names else b""
    ordinals = read(base + at_ordinals, 2 * names) if names else b""
    if table is None or name_rvas is None or ordinals is None:
        return {}
    got = {}
    for i in range(names):
        raw = read(base + struct.unpack_from("<I", name_rvas, 4 * i)[0], 64) or b""
        name = raw.split(b"\0")[0].decode("ascii", "replace")
        k = struct.unpack_from("<H", ordinals, 2 * i)[0]
        if k < functions:
            got[name] = base + struct.unpack_from("<I", table, 4 * k)[0]
    return got


def process_regions(pid):
    """(start, end) of each readable mapping of the process."""
    got = []
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                parts = line.split(None, 5)
                if len(parts) >= 2 and parts[1][:1] == "r":
                    a, b = parts[0].split("-")
                    got.append((int(a, 16), int(b, 16)))
    except (OSError, ValueError):
        pass
    return got


def pad_events(steps, first_line=1):
    """The runtime's steps of a script (port/play's read_script rows) in the
    order it makes them: [(script second, order, line, action, words)], a
    press as a down and an up of its own."""
    got = []
    for s in steps:
        if s["action"] == "press":
            hold = float(s["words"][1]) if len(s["words"]) > 1 else PRESS_DEFAULT_HOLD
            got.append((s["time"], len(got), s["line"], "down", s["words"][:1]))
            got.append((s["time"] + hold, len(got), s["line"], "up", s["words"][:1]))
        else:
            got.append((s["time"], len(got), s["line"], s["action"], list(s["words"])))
    return sorted(got, key=lambda e: (e[0], e[1]))


class LivePad:
    """Plays the first gamepad of the stand-in library from outside: finds
    the library in the run's process, then writes its record as steps come
    due. Every step is noted in the run's lines as the runtime's script
    reader notes it, so the report reads them the same way."""

    def __init__(self, layout, events, lines):
        self.layout, self.events, self.lines = layout, list(events), lines
        self.i = 0
        self.t0 = None              # time.time() of the pad's start: the library found
        self.address = None
        self.mem = None
        self.pid = None
        self.looked = set()         # regions searched that hold no stand-in
        self.next_look = 0.0
        self.buttons, self.triggers, self.sticks, self.plugged = 0, [0, 0], [0, 0, 0, 0], True
        self.writes = 0
        self.failed = 0
        self.problem = None
        self.found_at = None        # run second

    def second(self, now=None):
        return (now if now is not None else time.time()) - self.t0 if self.t0 is not None else None

    def _read(self, address, size):
        return Watcher._read(self.mem, address, size)

    @property
    def ready(self):
        return self.address is not None

    def attach(self, pid, now, run_second):
        """Search the process for the stand-in (at most every
        PAD_FIND_EVERY seconds); True once it is found."""
        if self.address is not None:
            return True
        if pid is None or now < self.next_look:
            return False
        self.next_look = now + PAD_FIND_EVERY
        if self.mem is None or self.pid != pid:
            try:
                self.mem = open("/proc/%d/mem" % pid, "r+b", buffering=0)
                self.pid = pid
            except OSError as e:
                self.problem = "/proc/%d/mem cannot be opened for writing (%s)" % (pid, e.strerror)
                return False
        for region in process_regions(pid):
            if region in self.looked:
                continue
            exports = pe_exports(self._read, region[0])
            if PAD_RECORDS in exports:
                self.address, self.t0, self.found_at, self.problem = exports[PAD_RECORDS], now, run_second, None
                self._write_plugged(1)
                self._write()
                return True
            self.looked.add(region)
        return False

    def _gone(self):
        """The process has ended (a write that fails then is not counted)."""
        try:
            with open("/proc/%d/stat" % self.pid) as f:
                stat = f.read()
            return stat[stat.rindex(")") + 2:][:1] in "ZX"
        except (OSError, ValueError):
            return True

    def _write_at(self, offset, data):
        try:
            self.mem.seek(self.address + offset)
            self.mem.write(data)
            self.writes += 1
        except (OSError, ValueError, OverflowError):
            if not self._gone():
                self.failed += 1

    def _write_plugged(self, value):
        at, form = self.layout["fields"]["plugged_in"]
        self._write_at(at, struct.pack(form, value))

    def _write(self):
        """The buttons, triggers and sticks in one write (they are next to
        each other in the record)."""
        f = self.layout["fields"]
        values = {"buttons": self.buttons, "left_trigger": self.triggers[0], "right_trigger": self.triggers[1],
                  "left_x": self.sticks[0], "left_y": self.sticks[1], "right_x": self.sticks[2],
                  "right_y": self.sticks[3]}
        low = min(f[n][0] for n in values)
        high = max(f[n][0] + struct.calcsize(f[n][1]) for n in values)
        block = bytearray(high - low)
        for n, v in values.items():
            struct.pack_into(f[n][1], block, f[n][0] - low, v)
        self._write_at(low, bytes(block))

    @staticmethod
    def axis(value):
        scaled = float(value) * 32767.0
        return int(scaled - 0.5) if scaled < 0 else int(scaled + 0.5)

    def apply(self, action, words):
        """One step on the state, as gamepad_script.c applies it; returns
        its note, as the runtime writes it."""
        bits = self.layout["bits"]
        if action in ("down", "up"):
            name = words[0]
            amount = float(words[1]) if action == "down" and len(words) > 1 else (1.0 if action == "down" else 0.0)
            if name in PAD_TRIGGERS:
                self.triggers[0 if name == "left-trigger" else 1] = int(amount * 255.0 + 0.5)
            elif amount > 0:
                self.buttons |= bits[PAD_BUTTONS[name]]
            else:
                self.buttons &= ~bits[PAD_BUTTONS[name]] & 0xffff
            if action == "down" and name in PAD_ANALOG and amount < 1:
                return "%s down %.2f" % (name, amount)
            return "%s %s" % (name, action)
        if action == "stick":
            k = 0 if words[0] == "left" else 2
            self.sticks[k], self.sticks[k + 1] = self.axis(words[1]), self.axis(words[2])
            return "%s stick %.2f %.2f" % (words[0], float(words[1]), float(words[2]))
        if action == "release":
            self.buttons, self.triggers, self.sticks = 0, [0, 0], [0, 0, 0, 0]
            return "release"
        if action in ("unplug", "plug"):
            self.plugged = action == "plug"
            self._write_plugged(1 if self.plugged else 0)
            return action
        return action

    def play(self, now, steps):
        """Steps chosen now (the view answer's): [(line, action, words,
        note)], made at once, as one state; returns their lines."""
        for line, action, words, _ in steps:
            what = self.apply(action, words)
            self.lines.append((now, "%s%.2f s (line %d): %s" % (PAD_LINE, self.second(now), line, what)))
        if steps and self.plugged:
            self._write()
        return [step[0] for step in steps]

    def poll(self, now):
        """The script's steps that are due, each time's steps as one state."""
        if self.address is None:
            return
        s = self.second(now)
        while self.i < len(self.events) and self.events[self.i][0] <= s:
            at = self.events[self.i][0]
            while self.i < len(self.events) and self.events[self.i][0] == at:
                _, _, line, action, words = self.events[self.i]
                what = self.apply(action, words)
                self.lines.append((now, "%s%.2f s (line %d): %s" % (PAD_LINE, s, line, what)))
                self.i += 1
            if self.plugged:
                self._write()

    def close(self):
        if self.mem is not None:
            self.mem.close()
            self.mem = None

    def where(self):
        return {"found at run second": self.found_at, "record address": "0x%x" % self.address
                if self.address is not None else None, "writes": self.writes, "failed writes": self.failed,
                "steps made": self.i, "steps in the script": len(self.events), "problem": self.problem}


# ---------------------------------------------------------------- the followed script

# --pad follow: port/runtime's script reader plays the gamepad, and the
# harness adds lines to the script as the run goes. With
# HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1 (lane 12's round 280) the reader reads
# its file again every 50 ms from the end of its last whole line; each line
# added becomes a step, and a +TIME on it counts from the moment it was read
# (the first of the lines read together; the others from the line before).
# The run reads a copy of the first script with that setting; the harness
# adds the second script (--then) a round at a time, each once the round
# before has been made, and the view answer's steps (--answer-view) as it
# chooses them. The runtime makes and notes every step itself, on the
# game's own gamepad path, so this works for any image whose runtime
# follows its file, with no stand-in library and nothing written into the
# run's process.
FOLLOW_SETTING = "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW"
SCRIPT_SOURCE = os.path.join(ROOT, "port", "runtime", "gamepad_script.c")
PAD_HEAD_RE = re.compile(r"^port runtime: gamepad script: (.*): (\d+) lines?, (\d+) steps?; a gamepad in the "
                         r"first port(.*)$")
FOLLOWED_TEXT = "; the file is followed"


def follow_known(path=SCRIPT_SOURCE):
    """Whether port/runtime's script reader can follow its file: the
    setting's name is in its source."""
    try:
        with open(path) as f:
            return FOLLOW_SETTING in f.read()
    except OSError:
        return False


def follow_round(raws, shift, number, rounds):
    """The lines one round of a second script adds to a followed file:
    its heading (then_steps() numbers the round's steps by it) and its
    lines with every time counted from the script's start moved SHIFT
    seconds later, as then_lines() moves a round in a copy written whole
    (a +TIME, counted from the step before, stays). The times are on the
    runtime's own clock: a round is added before its first step is due,
    and a step whose time has passed is made at once, so the rounds keep
    their length and do not drift. RAWS are the second script's lines; a
    comment or blank line is kept in the first round only."""
    lines = ["# the second script%s, from script second %g" % (
        ", round %d" % number if rounds > 1 else "", shift)]
    for raw in raws:
        text, mark, note = raw.partition("#")
        words = text.split()
        if not words:
            if number == 1:
                lines.append(raw)
            continue
        if not words[0].startswith("+"):
            try:
                words[0] = "%g" % (float(words[0]) + shift)
            except ValueError:
                pass
        lines.append(" ".join(words) + (" " if mark else "") + mark + note)
    return lines


class FollowPad:
    """Adds lines to the run's followed script copy: the second script's
    rounds (THEN, as one_run() makes it) and the view answer's steps. Its
    clock is the script's: it starts when the runtime says it reads the
    file. Waits on the runtime's own notes of the steps it made (LINES, the
    run's lines as they come)."""

    def __init__(self, path, lines, first_events, then=None, then_raws=(), limit=None):
        self.path, self.lines, self.then, self.then_raws = path, lines, then, list(then_raws)
        with open(path) as f:
            self.count = sum(1 for _ in f)  # the copy's lines so far
        self.seen = 0               # the run's lines looked at
        self.t0 = None              # time.time() when the runtime said it reads the copy
        self.found_at = None        # run second
        self.followed = None        # the runtime said it follows the file
        self.added = 0              # lines added
        self.steps_added = 0
        self.rounds = 0             # rounds of the second script added
        self.later_line = None      # the copy's line at which the second round begins
        self.limit = limit          # no round is added past this script second
        self.problem = None
        self.made = 0               # steps the runtime noted
        # the step whose note lets the next round go: the first script's
        # last (its press's up), or the round's before
        last = first_events[-1] if first_events else None
        self.wait = (last[2], last[3] == "up") if last else None
        self.first_end = last[0] if last else 0.0
        self.shift = None           # the newest round's start, a script second

    @property
    def ready(self):
        return self.t0 is not None

    def second(self, now=None):
        return (now if now is not None else time.time()) - self.t0 if self.t0 is not None else None

    def attach(self, pid, now, run_second):
        """Ready once the runtime has said it reads the copy (it says
        whether it follows it too)."""
        if self.t0 is not None:
            return True
        for when, text in self.lines[self.seen:]:
            m = PAD_HEAD_RE.match(text)
            if m:
                self.t0, self.found_at = when, run_second - (now - when)
                self.followed = FOLLOWED_TEXT in m.group(4)
                if not self.followed:
                    self.problem = "the runtime reads the copy but does not say it follows it: no line added " \
                                   "is read"
                return True
        return False

    def _append(self, lines):
        """LINES added to the copy at the end, in one write; returns the
        first one's line number."""
        first = self.count + 1
        with open(self.path, "a") as f:
            f.write("".join(line + "\n" for line in lines))
            f.flush()
        self.count += len(lines)
        self.added += len(lines)
        return first

    def play(self, now, steps):
        """Steps chosen now (the view answer's): [(line, action, words,
        note)], added as lines made at once (+0); returns the copy's line
        number of each."""
        got = []
        for _, action, words, note in steps:
            got.append("+0 %s%s%s" % (action, "".join(" " + w for w in words), "  # " + note if note else ""))
        if not got:
            return []
        first = self._append(got)
        self.steps_added += len(got)
        return list(range(first, first + len(got)))

    def _add_round(self, shift):
        then = self.then
        number = self.rounds + 1
        lines = follow_round(self.then_raws, shift, number, then["rounds"])
        self.shift = shift
        first = self._append(lines)
        if number == 2:
            self.later_line = first
        self.rounds = number
        # the round's last step (a press: its up), by its line in the copy
        events, n = [], first
        for text in lines:
            words = text.partition("#")[0].split()
            if words and not text.startswith("#"):
                events.append((n, len(words) > 1 and words[1] == "press"))
            n += 1
        self.steps_added += len(events)
        last_line, last_up = events[-1] if events else (first, False)
        self.wait = (last_line, last_up)

    def poll(self, now):
        """The runtime's new notes: once the step waited for is made, the
        next round of the second script is added."""
        if self.t0 is None:
            return
        new = self.lines[self.seen:]
        self.seen = len(self.lines)
        done = None                 # the script second the step waited for was made at
        for when, text in new:
            m = PAD_STEP_RE.match(text)
            if not m:
                continue
            self.made += 1
            if self.wait and int(m.group(2)) == self.wait[0] and \
                    (not self.wait[1] or re.search(r" up( |$)", m.group(3))):
                done = float(m.group(1))
        if not self.then or self.rounds >= self.then["rounds"]:
            return
        if self.limit is not None and (self.second(now) or 0.0) > self.limit:
            return
        at = self.then["at"] + self.then.get("delay", 0.0)
        if self.rounds == 0:
            if self.wait is None:
                self._add_round(at)
            elif done is not None:
                # the second script's start: as far after the first
                # script's last step as --then-at (or THEN_GAP) puts it,
                # from the second the runtime made that step at
                self._add_round(done + max(0.0, at - self.first_end))
        elif done is not None:
            # the next round begins as the round before ends (the second
            # script's length after its start)
            self._add_round(self.shift + self.then["length"])

    def close(self):
        pass

    def where(self):
        return {"found at run second": self.found_at, "followed": self.followed, "lines added": self.added,
                "steps added": self.steps_added, "rounds added": self.rounds, "steps made": self.made,
                "problem": self.problem}


# --answer-view: once the first script is over, the harness answers the
# level's look tests from the camera and then walks. The second campaign
# level opens with three look tests (port/play's README, round 393: the view
# down, then up, then down again; a push of the look stick held 2 s passes
# each), and the game takes the view going the wrong way while a test waits
# as a wish for the other way round: in round 331's runs the view turned
# from normal to inverted and back in the middle of a push, and a script of
# fixed seconds met the tests at a bad moment again and again. The view is
# held still between the tests and moves only while one waits, so the
# answer pushes for one view direction at a time, short, and goes on to the
# next only once the view has gone that way and got there (a test still
# waiting when the next push comes the other way takes it as that wish:
# round 332's first runs): each answer as soon as its test waits. The stick's way for a view direction follows the inversion
# the last answer showed. Then it tries the move stick, and walks once the
# camera's point moves: a square spiral of walks, as port/play's tutorial
# script (the next test wants the player at a place near the start).
LOOK_ORDER = (-1, 1, -1)        # the look tests' view directions: down, up, down
LOOK_PUSH = 2.0                 # seconds a look push is held
LOOK_GAP = 4.0                  # seconds between the end of a push's judging and the next push
LOOK_SETTLE = 1.5               # a push is judged this long after it ends
LOOK_ANSWER = 30.0              # degrees of up-down change that are the view's answer (a 2 s push moved it
                                # 70 to 171 in round 332's runs; a scene's camera tilted 6 to 22 in a push)
LOOK_REACH = 20.0               # and the view ends this far up or down, the way asked: there; short of it, the
                                # same push again (the game draws few frames, and a test waits until it is met:
                                # one waited on at -15 degrees, one was met at +21, in round 332's runs)
LOOK_FRAMES = (2.5, 2.0, 2.0)   # a push lasts this many frame times at least, its judging waits this many after
                                # it, and the camera is still this many before it (under a frame a second in a
                                # busy level, the game reads the stick and moves the camera late)
LOOK_STILL = 0.6                # the camera's point moves less than this in a push: the player's own view
                                # (the eyes move up to 0.25 as the view tilts; a scene's camera flies)
LOOK_TURN = 5.0                 # nor does the view turn more than this (a vertical push does not turn it)
LOOK_QUIET = 3.0                # the camera held still this long before a push (a scene's camera moves)
LOOK_HELD = 1.0                 # and is still again (under this many degrees) between its last two reads
LOOK_THERE = 60.0               # a view already this far up or down is there: the test it waits for is met
LOOK_THERE_PUSHES = 2           # after this many pushes that did not move it; and a view as far the other way,
                                # with no push yet that showed the stick's way, has the other way tried; both
                                # only once a push has tilted the view (a menu's camera held steep and still in
                                # round 332's runs, and 6 of 8 runs took it as the first test met)
WALK_TRY = 4.0                  # seconds the move stick is pushed to see whether the player walks
WALKED = 0.5                    # the camera's point moved this far in a try: the player walks
WALK_LEGS = (4, 4, 8, 8, 12, 12, 16, 16, 20, 20, 24, 24)   # the spiral's walks (port/play's tutorial script)
WALK_TURN = 0.5                 # seconds of a full turn right after each walk
ANSWER_LINE = 100000            # the answer's steps are noted from this line on (after any script's)
ANSWER_WATCH_EVERY = 0.5        # the camera read this often for the answer (unless --watch-every says)
ANSWER_FRAME_EVERY = 60.0       # a frame kept this often when none is asked for (its notes give the game's pace)


class ViewAnswer:
    """The look tests answered from the camera, then the walks. Polled with
    the run's camera reads; plays its steps on the pad (the live pad, or
    lines added to the followed script)."""

    def __init__(self, start, pace=1.0, camera=(0, 1)):
        self.start = start          # the pad's second at which it begins
        self.pace = pace            # every time below times this (a test's runs are short)
        self.camera = camera        # where the camera's point and direction are in a watch read
        self.frame_time = 0.0       # the newest time between two frames (set by the run's loop)
        self.phase = "waiting"      # waiting, look, try, walk
        self.answers = 0            # look tests answered
        self.target = LOOK_ORDER[0]
        self.inverted = False       # the stick's way against the view's, as the last answer showed
        self.evidence = False       # a push has shown the stick's way
        self.view_seen = False      # a push has tilted the view, its point still: the player's view
        self.push = None            # [kind, stick value, run second begun, run second it ends, released]
        self.next_at = 0.0
        self.unmoved = 0            # pushes for this target in a row that did not move the view
        self.extra = 0              # look pushes between two walk tries
        self.rows = []
        self.line = ANSWER_LINE
        self.leg = 0
        self.walked_at = None
        self.notes = {}             # the noted line: what its step was for

    def _step(self, pad, now, steps, note):
        got = []
        for action, words in steps:
            self.line += 1
            got.append((self.line, action, words, note))
        for line in pad.play(now, got):
            self.notes[line] = note

    def window(self, samples, a, b):
        """The camera's reads from run second A to B that are not idle:
        [(second, point, direction)]."""
        p, d = self.camera
        return [(s, v[p], v[d]) for s, v in samples if a <= s <= b and v[p] is not None and v[d] is not None
                and [v[p], v[d]] != list(WATCH_IDLE)]

    def times(self):
        """(push, settle, quiet): the seconds of a look push, of its judging
        after it and of the stillness before it, longer when frames come
        slowly."""
        f = self.frame_time
        return (max(LOOK_PUSH * self.pace, LOOK_FRAMES[0] * f), max(LOOK_SETTLE * self.pace, LOOK_FRAMES[1] * f),
                max(LOOK_QUIET * self.pace, LOOK_FRAMES[2] * f))

    def judge(self, samples, began, ends):
        """What the camera did in a push: {swing: the widest up-down change
        from the read before the push, moved: the point's farthest from it,
        turned: the widest turn, quiet: the camera was still before the
        push, held: still again at the end, pitch: the up-down angle at the
        end}; None with too few reads."""
        _, settle, quiet = self.times()
        before = self.window(samples, began - quiet, began)
        during = self.window(samples, began, ends + settle)
        if not before or not during:
            return None
        first = before[-1]
        p0 = angles(first[2])[0]
        swing = max((angles(d)[0] - p0 for _, _, d in during), key=abs)
        moved = max(distance(first[1], p) for _, p, _ in during)
        turned = max(abs(turn(first[2], d)[1]) for _, _, d in during)
        quiet = all(distance(before[0][1], p) < 0.05 and abs(angles(d)[0] - angles(before[0][2])[0]) < LOOK_HELD
                    and abs(turn(before[0][2], d)[1]) < LOOK_HELD for _, p, d in before)
        held = len(during) < 2 or abs(angles(during[-1][2])[0] - angles(during[-2][2])[0]) < LOOK_HELD
        return {"swing": swing, "moved": moved, "turned": turned, "quiet": quiet,
                "held": held, "pitch": angles(during[-1][2])[0]}

    def _begin(self, pad, now, second):
        if self.phase == "look":
            stick = -self.target if self.inverted else self.target
            self._step(pad, now, [("stick", ["right", "0", "%d" % stick])], "look test %d: the view %s" % (
                min(self.answers + 1, len(LOOK_ORDER)), "down" if self.target < 0 else "up"))
            self.push = ["look", stick, second, second + self.times()[0], False, self.times()[1]]
        elif self.phase == "try":
            self._step(pad, now, [("stick", ["left", "0", "1"])], "a walk tried")
            self.push = ["try", 1, second, second + max(WALK_TRY * self.pace, self.times()[0]), False,
                         self.times()[1]]
        else:
            legs = WALK_LEGS[self.leg % len(WALK_LEGS)]
            self._step(pad, now, [("stick", ["left", "0", "1"])], "walk %d of the spiral" % (self.leg + 1))
            self.push = ["walk", 1, second, second + legs * self.pace, False, 0.0]

    def poll(self, pad, now, second, samples):
        if not pad.ready:
            return
        if self.phase == "waiting":
            if pad.second(now) < self.start:
                return
            self.phase, self.next_at = "look", second
        if self.push is None:
            if second >= self.next_at:
                self._begin(pad, now, second)
            return
        kind, stick, began, ends, released, settle = self.push
        if second < ends:
            return
        if kind == "turn":
            self._step(pad, now, [("stick", ["right", "0", "0"])], "the turn's end")
            self.push, self.next_at = None, second
            return
        if kind == "walk":
            self._step(pad, now, [("stick", ["left", "0", "0"]), ("stick", ["right", "1", "0"])],
                       "a turn right after walk %d" % (self.leg + 1))
            got = self.window(samples, began, second)
            self.rows.append({"run second": round(began, 1), "phase": "walk", "what": "walk %d, %g s" % (
                self.leg + 1, ends - began), "answered": None, "up-down change": None,
                "moved": round(max(distance(got[0][1], p) for _, p, _ in got), 2) if got else None})
            self.leg += 1
            self.push = ["turn", 0, second, second + max(WALK_TURN * self.pace, self.frame_time), False, 0.0]
            return
        if not released:
            self._step(pad, now, [("stick", ["right" if kind == "look" else "left", "0", "0"])], "the push's end")
            self.push[4] = True
        if second < ends + settle:
            return
        j = self.judge(samples, began, ends)
        row = {"run second": round(began, 1), "phase": kind, "stick": stick,
               "up-down change": round(j["swing"], 1) if j else None, "moved": round(j["moved"], 2) if j else None,
               "turned": round(j["turned"], 1) if j else None, "quiet before": j["quiet"] if j else None}
        if kind == "look":
            moved = bool(j) and abs(j["swing"]) >= LOOK_ANSWER and j["moved"] < LOOK_STILL and \
                j["turned"] < LOOK_TURN and j["quiet"] and j["held"]
            row["what"] = "the view %s" % ("down" if self.target < 0 else "up")
            row["way"] = None
            answered = False
            got = self.window(samples, began, ends + settle)
            if len(got) >= 2 and max(distance(got[0][1], p) for _, p, _ in got) < LOOK_STILL:
                pitches = [angles(d)[0] for _, _, d in got]
                if max(pitches) - min(pitches) >= LOOK_ANSWER:
                    self.view_seen = True       # even in a push that came too early to judge
            if moved:
                self.unmoved = 0
                self.inverted, self.evidence = (j["swing"] > 0) != (stick > 0), True
                row["way"] = "inverted" if self.inverted else "normal"
                answered = (j["swing"] > 0) == (self.target > 0) and j["pitch"] * self.target >= LOOK_REACH
                if not answered and (j["swing"] > 0) == (self.target > 0):
                    row["way"] += ", short of %g degrees: the same push again" % LOOK_REACH
            else:
                self.unmoved += 1
                if j and self.view_seen and self.unmoved >= LOOK_THERE_PUSHES and j["quiet"] and \
                        j["pitch"] * self.target >= LOOK_THERE:
                    answered, row["way"] = True, "already there"
                elif j and self.view_seen and self.unmoved >= LOOK_THERE_PUSHES and j["quiet"] and \
                        not self.evidence and j["pitch"] * self.target <= -LOOK_THERE:
                    self.inverted, self.unmoved, row["way"] = not self.inverted, 0, "held the other way: the " \
                                                                                    "stick's other way next"
            row["answered"] = answered
            if answered:
                self.unmoved = 0
                self.answers += 1
                self.target = -self.target
                if self.answers >= len(LOOK_ORDER):
                    if self.phase == "look" and (self.answers == len(LOOK_ORDER) or self.extra):
                        self.phase, self.extra = "try", 0
            elif self.answers >= len(LOOK_ORDER):
                # past the three: one push between two walk tries, the view's
                # way taken in turn
                self.target = -self.target
                self.phase = "try"
        else:
            walked = bool(j) and j["moved"] >= WALKED
            row.update({"what": "a walk tried", "answered": walked})
            if walked:
                self.phase, self.walked_at = "walk", round(began, 1)
            else:
                # not yet: the walk test may not wait yet, or a look test
                # still does: one look push, then a try again
                self.phase, self.extra = "look", 1
        self.rows.append(row)
        self.push, self.next_at = None, ends + settle + LOOK_GAP * self.pace

    def summary(self):
        looks = [r for r in self.rows if r["phase"] == "look"]
        return {"phase at the end": self.phase, "look answers": self.answers, "look pushes": len(looks),
                "walk tries": sum(1 for r in self.rows if r["phase"] == "try"),
                "walks from run second": self.walked_at,
                "spiral walks": sum(1 for r in self.rows if r["phase"] == "walk"),
                "inverted at the end": self.inverted, "rows": self.rows}


def answer_text(a):
    lines = ["", "The view answer (--answer-view): %d look pushes, %d answered; %d walk tries; %s" % (
        a["look pushes"], a["look answers"], a["walk tries"],
        "walking from run second %.0f, %d walks of the spiral" % (a["walks from run second"], a["spiral walks"])
        if a.get("walks from run second") is not None else "no walk (the phase at the end: %s)" %
        a["phase at the end"]), ""]
    if a["rows"]:
        lines += ["| Run second | Phase | What | Stick | Answered | Up-down change | Point moved |",
                  "| --- | --- | --- | --- | --- | --- | --- |"]
        for r in a["rows"][:80]:
            lines.append("| %.0f | %s | %s | %s | %s | %s | %s |" % (
                r["run second"], r["phase"], r["what"], "-" if r.get("stick") is None else "%+d" % r["stick"],
                "-" if r.get("answered") is None else
                ("yes (%s)" % r["way"] if r.get("way") else "yes") if r["answered"] else "no",
                "-" if r.get("up-down change") is None else "%+.1f" % r["up-down change"],
                "-" if r.get("moved") is None else "%.2f" % r["moved"]))
        if len(a["rows"]) > 80:
            lines.append("| ... | %d more rows in answer.tsv | | | | | |" % (len(a["rows"]) - 80))
    return lines


class Stopped(Exception):
    """The harness was asked to stop (SIGTERM)."""


def stop_signal(signum, frame):
    raise Stopped()


def stop_group(proc, wait=20):
    """Stop a command the harness started and everything it started (its
    own process group, by its id): a terminate, then a kill for whatever
    is left. Nothing else on the host is touched."""
    try:
        os.killpg(proc.pid, signal.SIGTERM)
    except (ProcessLookupError, PermissionError):
        pass
    try:
        proc.wait(wait)
    except subprocess.TimeoutExpired:
        pass
    try:
        os.killpg(proc.pid, signal.SIGKILL)
    except (ProcessLookupError, PermissionError):
        pass
    proc.wait()


class ErrorReader:
    """Reads the run's standard error file as it grows: when the start-up
    said it called main, and each line with the second it came."""

    def __init__(self, path):
        self.path = path
        self.position = 0
        self.partial = b""
        self.started = None     # time.time() when the start-up's line came
        self.lines = []         # (time.time(), text)

    def poll(self):
        try:
            with open(self.path, "rb") as f:
                f.seek(self.position)
                data = f.read()
        except OSError:
            return
        if not data:
            return
        self.position += len(data)
        now = time.time()
        parts = (self.partial + data).split(b"\n")
        self.partial = parts.pop()
        for raw in parts:
            text = raw.decode("utf-8", "replace").rstrip("\r")
            if self.started is None and STARTED_TEXT in text:
                self.started = now
            self.lines.append((now, text))


def data_state(folder):
    """A data folder's file count, bytes and newest change time: the same
    before and after a run that only read it. Nothing a file holds is
    read."""
    count, size, newest = 0, 0, 0
    for base, _, names in os.walk(folder):
        for name in names:
            try:
                st = os.stat(os.path.join(base, name))
            except OSError:
                continue
            count += 1
            size += st.st_size
            newest = max(newest, st.st_mtime_ns)
    return count, size, newest


def file_state(path):
    """One file's size and change time (the player's executable: the same
    before and after a run that only read it). Nothing it holds is read."""
    try:
        st = os.stat(path)
    except OSError:
        return None
    return st.st_size, st.st_mtime_ns


def drive_counts(root):
    """What the run left on its writable drives: for each drive folder the
    files and their bytes (the game's cache partitions, saved-game buffers
    and profile; made by the run, deleted after it)."""
    rows = []
    if os.path.isdir(root):
        for letter in sorted(os.listdir(root)):
            folder = os.path.join(root, letter)
            if not os.path.isdir(folder):
                continue
            files, size = 0, 0
            for base, _, names in os.walk(folder):
                for name in names:
                    files += 1
                    try:
                        size += os.path.getsize(os.path.join(base, name))
                    except OSError:
                        pass
            rows.append({"drive": letter, "files": files, "bytes": size})
    return rows


# ---------------------------------------------------------------- the stop

def read_map(map_file):
    """lld-link's map of an image: [(address, name)] sorted by address, and
    {name: the object that defines it}."""
    rows, owner = [], {}
    try:
        with open(map_file, errors="replace") as f:
            for line in f:
                parts = line.split()
                if len(parts) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", parts[0]) and \
                        re.match(r"^[0-9a-f]{8,16}$", parts[2]):
                    rows.append((int(parts[2], 16), parts[1]))
                    owner.setdefault(parts[1], parts[-1])
    except OSError:
        pass
    rows.sort()
    return rows, owner


def plain_names(names, tool="llvm-undname"):
    """{decorated name: readable name} for the C++ names among them, by
    the compiler tools' own reader when it is there; a C name loses the
    underscore a Windows object puts in front of it."""
    got = {}
    cxx = [n for n in names if n.startswith("?")]
    for n in names:
        if n.startswith("_") and not n.startswith("__"):
            got[n] = n[1:].split("@")[0]
    exe = shutil.which(tool) or next((shutil.which("%s-%d" % (tool, v)) for v in range(22, 13, -1)
                                      if shutil.which("%s-%d" % (tool, v))), None)
    if cxx and exe:
        try:
            out = subprocess.run([exe] + cxx, capture_output=True, text=True, timeout=120).stdout
        except (OSError, subprocess.SubprocessError):
            out = ""
        # the tool prints each name, then its reading on the next line
        lines = [l for l in out.splitlines() if l.strip()]
        for i, line in enumerate(lines[:-1]):
            if line.strip() in cxx and not lines[i + 1].startswith("error"):
                got[line.strip()] = re.sub(r"\b(public|private|protected): |\b__(cdecl|fastcall|stdcall|thiscall) "
                                           r"|\bvirtual |\bstatic ", "", lines[i + 1].strip())
    return got


def source_of(owner):
    """The source file an object of the map belongs to, as far as its name
    says: a game file's object is named for it."""
    base = os.path.basename(owner.replace("\\", "/")).split(":")[-1]
    stem = re.sub(r"\.(obj|o)$", "", base)
    for folder, ext in (("src", ".cpp"), ("src", ".c")):
        if os.path.isfile(os.path.join(ROOT, folder, stem + ext)):
            return "%s/%s%s" % (folder, stem, ext)
    return base


class Places:
    """Addresses of a run's image named by the map: function+offset and
    the object or source file."""

    def __init__(self, map_file):
        self.rows, self.owner = read_map(map_file)
        self.keys = [a for a, _ in self.rows]
        self.plain = {}

    def raw(self, address):
        i = bisect.bisect_right(self.keys, address) - 1
        if i < 0 or address - self.rows[i][0] >= 0x100000:
            return None
        return self.rows[i][1], address - self.rows[i][0]

    def learn(self, addresses):
        names = sorted(set(r[0] for r in (self.raw(a) for a in addresses) if r))
        self.plain.update(plain_names([n for n in names if n not in self.plain]))

    def where(self, address):
        r = self.raw(address)
        if not r:
            return {"text": "0x%08x (outside the image's names)" % address}
        name, offset = r
        source = source_of(self.owner.get(name, ""))
        shown = self.plain.get(name, name)
        return {"text": "%s+0x%x (%s)" % (shown, offset, source), "function": shown, "offset": "0x%x" % offset,
                "source": source}


class ImageCode:
    """The image file's own bytes by address (its section table), to tell
    a return address among the words on a stack: it is in a section of
    code, and the bytes before it are a call instruction."""

    def __init__(self, image):
        self.sections, self.data, self.base = [], b"", IMAGE_BASE
        try:
            with open(image, "rb") as f:
                data = f.read()
            pe, = struct.unpack_from("<I", data, 0x3c)
            if data[pe:pe + 4] != b"PE\0\0":
                return
            count, = struct.unpack_from("<H", data, pe + 6)
            optional, = struct.unpack_from("<H", data, pe + 20)
            self.base, = struct.unpack_from("<I", data, pe + 24 + 28)
            for i in range(count):
                at = pe + 24 + optional + 40 * i
                size, address, raw_size, raw_at = struct.unpack_from("<IIII", data, at + 8)
                flags, = struct.unpack_from("<I", data, at + 36)
                # (start, bytes kept in the file, their place, bytes in memory, code or not)
                self.sections.append((address, min(size or raw_size, raw_size), raw_at, max(size, raw_size),
                                      bool(flags & 0x20000020)))
            self.data = data
        except (OSError, struct.error):
            self.sections = []

    def before(self, address, count=7):
        at = address - self.base
        for start, size, raw_at, _, code in self.sections:
            if code and start + count <= at <= start + size:
                offset = raw_at + at - start
                return self.data[offset - count:offset]
        return b""

    def after_call(self, address):
        """True when the address is in the image's code and the bytes
        before it are a call (a direct one, or one of the lengths of an
        indirect one), False when they are not or the address is in the
        image's data, None when the image's bytes cannot say."""
        at = address - self.base
        if any(start <= at < start + memory and not code for start, _, _, memory, code in self.sections):
            return False
        b = self.before(address)
        if len(b) < 7:
            return None
        if b[-5] == 0xe8:
            return True
        return any(b[-back] == 0xff and (b[-back + 1] >> 3) & 7 == 2 for back in (2, 3, 4, 6, 7))


def find_stop(status, outs, errs, places, seconds, harness_stop=None, code=None):
    """Where a run stopped, from its exit status and what the start-up
    wrote: a crash report (the faulting place and the callers on its
    stack, by the image's map: of the stack's words that point into the
    image, those that follow a call instruction), a missing function, the
    time limit, or the exit status."""
    both = outs + "\n" + errs
    started = STARTED_TEXT in both
    stop = {"status": status, "started": started}
    c = CRASH_RE.search(both)
    m = MISSING_RE.search(both)
    if c:
        base = int(c.group(3), 16)
        at = int(c.group(2), 16)
        words = [int(w, 16) for w in (c.group(6) or "").split()]
        inside = [w - base + IMAGE_BASE for w in words if 0 <= w - base < 0x4000000]
        callers = [a for a in inside if code is None or code.after_call(a) is not False]
        at_image = at - base + IMAGE_BASE if 0 <= at - base < 0x4000000 else None
        places.learn(([at_image] if at_image is not None else []) + [a - 1 for a in callers])
        stop.update({"kind": "crash", "exception": "0x" + c.group(1),
                     "what": EXCEPTIONS.get(c.group(1), "exception 0x" + c.group(1)),
                     "at": places.where(at_image) if at_image is not None else
                     {"text": "0x%s, outside the image (a system library's code)" % c.group(2)},
                     "access": "%s 0x%s" % (c.group(4), c.group(5)) if c.group(4) else "",
                     "stack": [places.where(a - 1) for a in callers],
                     "stack words": len(inside), "not after a call": len(inside) - len(callers)})
    elif m:
        caller = int(m.group(4), 16) - int(m.group(5), 16) + IMAGE_BASE
        places.learn([caller - 1])
        stop.update({"kind": "missing", "missing": m.group(2), "group": m.group(1),
                     "called from": places.where(caller - 1)})
    elif harness_stop:
        stop.update({"kind": "stopped by the harness", "why": harness_stop})
    elif status == TIME_STATUS or TIME_RE.search(both):
        stop.update({"kind": "time limit", "seconds": seconds})
    else:
        stop.update({"kind": "exit"})
    return stop


# ---------------------------------------------------------------- the files

def host_path(name, prefix):
    """A file name of Wine's file channel (a Windows path, each backslash
    written twice) as the host's path: drive Z: is the host's root folder,
    any other drive the folder the prefix links it to. None for a name
    that is no drive path (a device, a pipe)."""
    name = name.replace("\\\\", "\\")
    if name.startswith("\\??\\"):
        name = name[4:]
    if name.lower().startswith("unix\\"):
        return "/" + name[5:].replace("\\", "/").lstrip("/")
    if len(name) < 2 or name[1] != ":" or not name[0].isalpha():
        return None
    rest = name[2:].replace("\\", "/")
    if name[0].lower() == "z":
        return os.path.normpath("/" + rest.lstrip("/"))
    link = os.path.join(prefix, "dosdevices", name[0].lower() + ":")
    return os.path.normpath(os.path.realpath(link).rstrip("/") + "/" + rest.lstrip("/"))


def any_case(folder, rel):
    """The host's path of a drive path, whatever case its letters are in
    (Windows names are found in any case; the host's are not). None when
    no such file or folder is there."""
    here = folder
    for part in [p for p in rel.replace("\\", "/").split("/") if p and p != "."]:
        if not os.path.lexists(os.path.join(here, part)):
            try:
                same = [n for n in sorted(os.listdir(here)) if n.lower() == part.lower()]
            except OSError:
                same = []
            if not same:
                return None
            part = same[0]
        here = os.path.join(here, part)
    return here if os.path.lexists(here) else None


def traced_files(lines, drives, prefix):
    """The files a traced run opened in a console drive's folder, in the
    order it first opened each, from the lines of Wine's file channel:
    drive, path in the drive's folder, opens, failed opens, opens for
    writing, the first failure, and whether it is a file or a folder now.
    drives: {letter: host folder}. Returns the rows and how many opens
    were of other paths (the system's own files). A thread's open and its
    answer are two lines; another thread's lines may come between."""
    folders = sorted(((d, os.path.realpath(f)) for d, f in drives.items()), key=lambda kv: -len(kv[1]))
    rows, order, other = {}, [], 0
    pending = {}
    for line in lines:
        m = OPEN_RE.match(line)
        if m:
            pending[m.group(1)] = [m.group(3), m.group(4), int(m.group(5)), "", m.group(2)]
            continue
        m = OPEN_FAILED_RE.match(line)
        if m and m.group(1) in pending and pending[m.group(1)][4] == m.group(2):
            pending[m.group(1)][3] = m.group(3)
            continue
        m = OPEN_RESULT_RE.match(line)
        if not m or m.group(1) not in pending or pending[m.group(1)][4] != m.group(2):
            continue
        name, access, creation, status, _ = pending.pop(m.group(1))
        failed = set(m.group(3).lower()) == {"f"}
        full = host_path(name, prefix)
        drive = next((d for d, f in folders if full and (full.lower() == f.lower() or
                                                         full.lower().startswith(f.lower() + os.sep))), None)
        if drive is None:
            other += 1
            continue
        rel = full[len(dict(folders)[drive]) + 1:] or "."
        key = (drive, rel.lower())
        if key not in rows:
            rows[key] = {"drive": drive, "path": rel, "opens": 0, "failed": 0, "writes": 0, "first failure": ""}
            order.append(key)
        row = rows[key]
        row["opens"] += 1
        if failed:
            row["failed"] += 1
            row["first failure"] = row["first failure"] or OPEN_FAILURES.get(status, "status 0x" + status
                                                                               if status else "?")
        if "GENERIC_WRITE" in access or creation != OPEN_EXISTING:
            row["writes"] += 1
    got = []
    for key in order:
        row = rows[key]
        host = any_case(dict(folders)[key[0]], row["path"])
        row["kind"] = "missing" if host is None else "folder" if os.path.isdir(host) else "file"
        got.append(row)
    return got, other


# ---------------------------------------------------------------- the report

def summarise(run_dir, settings, places, letters, script_steps, status, harness_stop, reader_lines, started,
              launched, progress, code=None):
    """What a finished run reached and where it stopped, from its files in
    its folder."""
    def text_of(name):
        try:
            with open(os.path.join(run_dir, name), errors="replace") as f:
                return f.read().replace("\r", "")
        except OSError:
            return ""
    outs, errs = text_of("stdout.txt"), text_of("stderr.txt")
    out = {"stop": find_stop(status, outs, errs, places, settings["seconds"], harness_stop, code)}
    origin = started or launched
    reached = {"frames": progress[-1][1] if progress else 0,
               "frames_last_changed": progress[-1][0] if progress else None,
               "seconds": (reader_lines[-1][0] - origin) if reader_lines else 0.0,
               "start-up seconds": (started - launched) if started else None}
    out["reached"] = reached
    notes = dict((s["line"], s["note"]) for s in script_steps)
    pad, said = [], []
    for when, line in reader_lines:
        m = PAD_STEP_RE.match(line)
        if m:
            pad.append({"script second": float(m.group(1)), "line": int(m.group(2)), "what": m.group(3),
                        "run second": when - origin, "note": notes.get(int(m.group(2)), "")})
        elif line.startswith(PAD_LINE):
            pad.append({"what": letters.text(tidy(line[len(PAD_LINE):]))})
        elif SAID_RE.match(line) and not line.startswith("port windows: crash:"):
            said.append({"run second": when - origin, "text": letters.text(tidy(line))[:300]})
    for line in outs.splitlines():
        if SAID_RE.match(line):
            said.append({"run second": None, "text": letters.text(tidy(line))[:300]})
    out["gamepad"] = pad
    out["said"] = said[:60]
    # the physics library's start-up values (port/library's loader, when
    # the image has it): it speaks only when it found none
    out["start-up values"] = "not found" if LOADER_MISSING_TEXT in errs + outs else \
        "asked for" if settings.get("xbe") else "not asked for"
    out["output"] = {"standard output lines": len(outs.splitlines()), "standard error lines": len(errs.splitlines())}
    return out


def stop_text(stop):
    lines = []
    lead = "" if stop.get("started") else "the start-up did not reach the game's main; "
    kind = stop.get("kind")
    if kind == "crash":
        lines.append("stopped: %s%s (%s) at %s%s; exit status %s" % (
            lead, stop["what"], stop["exception"], stop["at"]["text"],
            ", " + stop["access"] if stop.get("access") else "", stop.get("status")))
        if stop.get("stack"):
            lines.append("  callers on the faulting thread's stack (newest first; the %d of its first words that point "
                         "into the image's code after a call instruction, %d others left out; one may be stale):"
                         % (len(stop["stack"]), stop.get("not after a call", 0)))
            for p in stop["stack"]:
                lines.append("    %s" % p["text"])
    elif kind == "missing":
        lines.append("stopped: %sa missing function, %s (%s), called from %s" % (
            lead, stop["missing"], stop["group"], stop["called from"]["text"]))
    elif kind == "time limit":
        lines.append("stopped: %sstill going at the time limit of %g s (the program ended itself, exit status %s)"
                     % (lead, stop.get("seconds", 0), stop.get("status")))
    elif kind == "stopped by the harness":
        lines.append("stopped: %sby the harness (%s)" % (lead, stop.get("why", "")))
    else:
        lines.append("stopped: %sthe program ended with exit status %s" % (lead, stop.get("status")))
    return lines


def title_text(settings, summary):
    """The report's lines on the title screen's time and the first press:
    the runs started again, then what the last run measured."""
    lines = []
    for r in settings.get("restarts") or []:
        lines.append("started again: the title screen's first frame (frame %d) came at %.1f s of the run, the "
                     "first press began at %.1f s (%.1f s %s it; every step %g s later then), and %s: the game "
                     "cannot have taken it"
                     % (r["frame"], r["title second"], r["first press began"],
                        abs(r["title second"] - r["first press began"]),
                        "before" if r["first press began"] < r["title second"] else "after", r["script delay"],
                        r.get("why") or "no frame of that screen's was drawn while it was down"))
    title = summary.get("title")
    if title:
        after = title.get("after the title")
        lines.append("the title screen: its first frame, frame %d, came at %.1f s of the run (the first frame after "
                     "the pause in which the menus' map loads%s); %s%s" % (
                         title["frame"], title["second"],
                         "; the frame before the pause came at %.1f s" % title["ready"] if "ready" in title else "",
                         "no button step came" if after is None else
                         "the first press began %.1f s after it" % after if after >= 0 else
                         "the first press began %.1f s BEFORE it" % -after,
                         "" if after is None or "lost" not in title else
                         ": NOT taken (%s)" % title["lost"] if title["lost"] else
                         ", and the title screen can have taken it (its first frame while down came when the "
                         "screen was ready)"))
    elif settings.get("script") and settings.get("data"):
        lines.append("the title screen: not timed (%s)" % (
            "the frame notes show no pause before it" if settings.get("frames") or settings.get("every") or
            settings.get("at") else "the run asked for no frame, and the frame notes time it"))
    return lines


def then_text(then, delay):
    """The settings line's words for a second script."""
    if not then:
        return ""
    if then.get("followed"):
        return "; then %s (%d steps), added to the followed copy %g s after the first script's last step%s" % (
            then["path"], then["steps"], max(0.0, then["at"] + delay - then.get("first_end", then["at"] + delay))
            if "first_end" in then else then["at"] + delay,
            ", a round at a time, each once the one before was made (every %g s; %s rounds added)" % (
                then["length"], then.get("rounds added", "?")) if then["rounds"] > 1 else "")
    return "; then %s (%d steps) from script second %g%s" % (
        then["path"], then["steps"], then["at"] + delay,
        ", repeated every %g s, %d rounds" % (then["length"], then["rounds"]) if then["rounds"] > 1 else "")


def report_text(settings, summary, frames, files, play):
    lines = ["port/winplay run: %s" % settings["name"], ""]
    lines.append("settings: the %s image (%s bytes; %s); Wine %s; script %s%s; time limit %g s; graphics %s; "
                 "port C files -O%s; data on d: %s; stand-ins %s; defines %s; file trace %s; Wine channels %s" % (
                     settings["library"], settings.get("image_bytes", "?"), settings.get("image_note", ""),
                     settings.get("wine", "?"), settings["script"] or "none",
                     (", every step %g s later" % settings["script_delay"] if settings.get("script_delay") else "")
                     + (" (%s)" % settings["script_delay_why"] if settings.get("script_delay_why") else "")
                     + (", every press held %g s or longer" % settings["script_hold"]
                        if settings.get("script_hold") else "")
                     + then_text(settings.get("then"), settings.get("script_delay") or 0),
                     settings["seconds"],
                     settings["graphics"], settings["port_opt"],
                     ("yes" if settings["data"] else "no") + (
                         "; the player's executable beside it (d: is a folder of two links, the data's maps folder "
                         "and the executable), not named to the run: the loader's own search"
                         if settings.get("xbe_beside") else
                         "; the player's executable named for the physics library's start-up values"
                         if settings.get("xbe") else ""),
                     ", ".join(settings["stand_ins"]) or "none", ", ".join(settings["defines"]) or "none",
                     "on" if settings["trace"] else "off", settings["wine_debug"]))
    if settings.get("left_out"):
        lines.append("a scratch image: port files left out of it or built from a scratch form: %s" % "; ".join(
            "%s (%s)" % (r["file"], r["why"]) if r["why"] else r["file"] for r in settings["left_out"]))
    if settings.get("link_line"):
        lines.append("the link: %s" % settings["link_line"])
    if settings.get("pad") == "live":
        lp = summary.get("live pad") or {}
        lines.append("gamepad: played by the harness through port/runtime's stand-in library (%s): %s" % (
            settings.get("pad_library"), "found in the run's process at run second %.1f; %d of %d script steps "
            "made, %d writes%s" % (lp["found at run second"], lp["steps made"], lp["steps in the script"],
                                   lp["writes"], ", %d failed" % lp["failed writes"] if lp.get("failed writes")
                                   else "") if lp.get("found at run second") is not None else
            "never found in the run's process%s" % (" (%s)" % lp["problem"] if lp.get("problem") else "")))
    if settings.get("pad") == "follow":
        fp = summary.get("followed script") or {}
        lines.append("gamepad: port/runtime's script reader on the run's copy, which it follows (%s=1): %s" % (
            FOLLOW_SETTING, ("it read the copy from run second %.1f%s; the harness added %d lines (%d steps%s), "
                             "and the reader noted %d steps made" % (
                                 fp["found at run second"], ", and said it follows it" if fp.get("followed") else
                                 ", but did NOT say it follows it: the lines added were never read",
                                 fp["lines added"], fp["steps added"],
                                 "; %d rounds of the second script" % fp["rounds added"] if fp.get("rounds added")
                                 else "", fp["steps made"]))
            if fp.get("found at run second") is not None else "the runtime never said it reads the copy"))
    lines.append("")
    r = summary.get("reached", {})
    counted = bool(settings.get("frames") or settings.get("every") or settings.get("at"))
    lines.append("reached: %s; the run's last line came at %.1f s; Wine and the start-up took %s before the game's "
                 "main"
                 % ("frame %s (the newest the device wrote, at %s of the run; it writes one a second at most)" % (
                        r.get("frames", "?"),
                        "%.1f s" % r["frames_last_changed"] if r.get("frames_last_changed") is not None
                        else "no time") if counted else
                    "frames not counted (the device's frame file gives the number, and the run asked for no "
                    "frame: --every, --at or --frames)",
                    r.get("seconds") or 0,
                    "%.1f s" % r["start-up seconds"] if r.get("start-up seconds") is not None else "?"))
    lines += title_text(settings, summary)
    if summary.get("start-up values") == "not found":
        lines.append("the physics library's start-up values: NOT loaded (the port's loader said it found none%s)" % (
            "; the player's executable was beside the data, not named" if settings.get("xbe_beside") else
            "; the player's executable was named" if settings.get("xbe") else
            "; name the player's executable with --xbe"))
    elif summary.get("start-up values") == "asked for":
        lines.append("the physics library's start-up values: the player's executable was %s and the port's "
                     "loader did not say it found none (it says nothing when it has them, and nothing when the "
                     "image has no loader)" % ("beside the data, not named," if settings.get("xbe_beside")
                                               else "named"))
    lines.append("")
    lines += stop_text(summary.get("stop", {}))
    if summary.get("gamepad"):
        lines.append("")
        lines.append("gamepad (script second, line, step, run second, the line's note; for a press, the frames drawn "
                     "while it was down; the first press: from when the title screen was ready):")
        # a repeated second script: its first round's steps are listed,
        # the later rounds' counted
        later = (settings.get("then") or {}).get("later_line")
        more = []
        for p in summary["gamepad"]:
            if "line" in p:
                if later and p["line"] >= later:
                    more.append(p)
                    continue
                lines.append("  %7.2f  line %-3d %-28s %7.1f s  %s%s" % (
                    p["script second"], p["line"], p["what"], p["run second"], p["note"],
                    "  [%d%s]" % (p["frames while down"], ", not taken" if p.get("lost") else "")
                    if "frames while down" in p else ""))
            else:
                lines.append("  %s" % p["what"])
        if more:
            lines.append("  and %d steps of the second script's later rounds, the last at %.1f s of the run (script "
                         "second %.2f)" % (len(more), more[-1]["run second"], more[-1]["script second"]))
        done = summary.get("presses") or []
        lost = [p for p in done if not p["frames while down"] or p.get("lost")]
        if done:
            lines.append("  presses the game cannot have taken (it reads the gamepad once a frame and takes a press as "
                         "it goes down; no frame was drawn while these were down, or the first went down before "
                         "the title screen was ready): %d of %d%s" % (
                             len(lost), len(done),
                             " (script lines %s)" % ", ".join(str(p["line"]) for p in lost) if lost else ""))
            if summary.get("menu frame seconds"):
                lines.append("  the longest time between two frames while the script's presses came: %.1f s%s" % (
                    summary["menu frame seconds"],
                    "; --script-hold %d would hold each press across it" % (int(summary["menu frame seconds"]) + 2)
                    if [p for p in lost if not p.get("lost")] else ""))
    if summary.get("said"):
        lines.append("")
        lines.append("what the port's layers said (run second, line):")
        for s in summary["said"]:
            lines.append("  %s  %s" % ("%7.1f s" % s["run second"] if s["run second"] is not None else "   output",
                                       s["text"]))
    if frames:
        lines.append("")
        lines.append("frames kept (number, run second, size, pixels not black, colours, checksum, pixels that "
                     "differ from the kept frame before, colour values (three a pixel) far apart from it, why):")
        for f in frames:
            lines.append("  %6d  %7.1f s  %s  %d of %d  %d  %s  %s  %s  %s" % (
                f["number"], f["second"], f["size"], f["lit"], f["pixels"], f["colours"], f["crc"],
                "%7d" % f["changed"] if f.get("changed") is not None else "      -",
                "%7d" % f["far"] if f.get("far") is not None else "      -", f["why"]))
    if files is not None:
        lines.append("")
        lines.append("files the game opened (game path: result):")
        for f in files:
            lines.append("  %s: %s" % (play.game_path(f), play.file_result(f)))
        if not files:
            lines.append("  none in a console drive's folder")
    if summary.get("drives") is not None:
        lines.append("")
        lines.append("the writable drives after the run (deleted then): %s" % (", ".join(
            "%s: %d files, %d bytes" % (d["drive"], d["files"], d["bytes"]) for d in summary["drives"]) or "empty"))
    if summary.get("data") is not None:
        d = summary["data"]
        lines.append("the data folder: %d files, %s by the run" % (
            d["files"], "not changed" if d["unchanged"] else "CHANGED (count, bytes or a change time differs)"))
    if summary.get("executable") is not None:
        lines.append("the player's executable: %s by the run" % (
            "not changed" if summary["executable"]["unchanged"] else "CHANGED (its size or change time differs)"))
    if summary.get("answer"):
        lines += answer_text(summary["answer"])
    if summary.get("watch"):
        lines += watch_text(summary["watch"])
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------- comparing runs

def load_report(name, out_root):
    """A run's report.json: a run name under build/winplay, or a path (a
    port/play run's report.json has the same frame rows)."""
    for cand in (name, os.path.join(out_root, name, "report.json"), os.path.join(name, "report.json")):
        if os.path.isfile(cand):
            with open(cand) as f:
                return json.load(f)
    raise SystemExit("run.py: no report for %r (a run's name under build/winplay, or a report.json)" % name)


def reached_line(report):
    """One line for what either harness's report says its run reached."""
    s = report.get("summary", {})
    r, stop = s.get("reached", {}), s.get("stop", {})
    if "kind" in stop:
        where = stop_text(stop)[0]
    elif stop.get("time limit"):
        where = "stopped: still going at the time limit"
    elif "signal" in stop:
        where = "stopped: signal %s at %s" % (stop["signal"], stop.get("at", {}).get("text", "?"))
    elif "missing" in stop:
        where = "stopped: a missing function, %s" % stop["missing"]
    else:
        where = "stopped: %s" % stop.get("text", "?")
    return "frame %s (last change at %s s); %s" % (
        r.get("frames", "?"), "%.1f" % r["frames_last_changed"] if r.get("frames_last_changed") is not None else "?",
        where)


def compare_text(a, b, name_a, name_b):
    """Two runs' kept frames side by side: the frames both kept under one
    number (same picture or not, by checksum), the pictures both saw under
    any number, and each run's frames in order with their counts. Counts
    and checksums only: no picture is read here."""
    fa = dict((f["number"], f) for f in a.get("frames", []))
    fb = dict((f["number"], f) for f in b.get("frames", []))
    lines = ["port/winplay: %s against %s" % (name_a, name_b), "",
             "%s: %s" % (name_a, reached_line(a)), "%s: %s" % (name_b, reached_line(b)), ""]
    both = sorted(set(fa) & set(fb))
    same = [n for n in both if fa[n]["crc"] == fb[n]["crc"] and fa[n]["size"] == fb[n]["size"]]
    lines.append("frames kept: %d and %d; kept under the same number in both: %d, of them the same picture "
                 "(size and checksum): %d" % (len(fa), len(fb), len(both), len(same)))
    for n in both:
        lines.append("  frame %6d: %s  (pixels not black %d and %d, colours %d and %d, checksums %s and %s)" % (
            n, "the same picture" if n in same else "differs", fa[n]["lit"], fb[n]["lit"], fa[n]["colours"],
            fb[n]["colours"], fa[n]["crc"], fb[n]["crc"]))
    seen_b = {}
    for n in sorted(fb):
        seen_b.setdefault((fb[n]["size"], fb[n]["crc"]), n)
    shared = [(n, seen_b[(fa[n]["size"], fa[n]["crc"])]) for n in sorted(fa) if (fa[n]["size"], fa[n]["crc"]) in seen_b]
    lines.append("pictures both runs kept, under any number: %d%s" % (len(shared), "".join(
        "\n  frame %d of %s is frame %d of %s" % (x, name_a, y, name_b) for x, y in shared[:40])))
    # the same screen in two runs, whatever its frame number: a screen's
    # panels light the same pixels each time it is drawn, so frames are
    # put together by their count of pixels not black
    by_a, by_b = {}, {}
    for by, frames in ((by_a, fa), (by_b, fb)):
        for n in sorted(frames):
            if frames[n]["lit"]:
                by.setdefault((frames[n]["size"], frames[n]["lit"]), []).append(frames[n])
    common = sorted(set(by_a) & set(by_b), key=lambda k: by_a[k][0]["number"])
    equal = [k for k in common if set(f["crc"] for f in by_a[k]) & set(f["crc"] for f in by_b[k])]
    lines.append("screens by their count of pixels not black: %d counts in %s, %d in %s, %d in both; of those, "
                 "%d with a picture of the same checksum in both" % (len(by_a), name_a, len(by_b), name_b,
                                                                     len(common), len(equal)))
    for k in common:
        lines.append("  %7d pixels: frames %s | %s: %s (colours %s | %s)" % (
            k[1], ",".join(str(f["number"]) for f in by_a[k][:6]), ",".join(str(f["number"]) for f in by_b[k][:6]),
            "the same picture" if k in equal else "no two alike",
            ",".join(str(f["colours"]) for f in by_a[k][:6]), ",".join(str(f["colours"]) for f in by_b[k][:6])))
    lines.append("")
    lines.append("each run's kept frames in order (number, run second, pixels not black, colours, checksum):")
    for name, frames in ((name_a, fa), (name_b, fb)):
        lines.append("  %s:" % name)
        for n in sorted(frames):
            f = frames[n]
            lines.append("    %6d  %7.1f s  %7d  %6d  %s" % (n, f.get("second", 0), f["lit"], f["colours"], f["crc"]))
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------- one run

def pixels_changed(rows, other):
    """How many pixels differ between two pictures of one size (rows of
    four bytes a pixel, as port/play's frame reader gives them; the fourth
    byte is not colour and does not count), or None for two sizes. A still
    screen gives 0, a view that turns or moves most of the picture."""
    if len(rows) != len(other) or any(len(a) != len(b) for a, b in zip(rows, other)):
        return None
    changed = 0
    for a, b in zip(rows, other):
        if a == b:
            continue
        mixed = (int.from_bytes(a, "little") ^ int.from_bytes(b, "little")).to_bytes(len(a), "little")
        for i in range(0, len(mixed), 4):
            if mixed[i:i + 3] != b"\0\0\0":
                changed += 1
    return changed


FAR_STEP = 16       # two colour values this far apart or more always count as far apart
_FAR_TABLES = (bytes(v // FAR_STEP for v in range(256)),
               bytes((v + FAR_STEP // 2) // FAR_STEP for v in range(256)))
_NOT_ZERO = bytes(255 if v else 0 for v in range(256))


def values_far(rows, other):
    """How many colour values (three a pixel) are far apart between two
    pictures of one size, or None for two sizes: a value counts when two
    coarse scales of FAR_STEP levels, one half a step off the other, both
    tell the two apart, so a difference of FAR_STEP or more always counts
    and one of half a step or less never does. pixels_changed counts a
    pixel that differs by one level like one that differs by a hundred: a
    dark picture with a little noise in it changes everywhere from frame
    to frame, and this count tells that from a view that turns."""
    if len(rows) != len(other) or any(len(a) != len(b) for a, b in zip(rows, other)):
        return None
    far = 0
    for a, b in zip(rows, other):
        if a == b:
            continue
        both = int.from_bytes(b"\xff\xff\xff\0" * (len(a) // 4), "little")
        for table in _FAR_TABLES:
            apart = int.from_bytes(a.translate(table), "little") ^ int.from_bytes(b.translate(table), "little")
            both &= int.from_bytes(apart.to_bytes(len(a), "little").translate(_NOT_ZERO), "little")
        mixed = both.to_bytes(len(a), "little")
        far += len(mixed) - mixed.count(0)
    return far


def make_side(side, data, xbe):
    """The d: folder of a run with --xbe-beside: two links and nothing
    else, the data's maps folder and the player's executable under its own
    name, so that the executable is beside the data without a byte of
    either being copied or the data's folder being written to."""
    drop_side(side)
    os.makedirs(side)
    os.symlink(os.path.join(data, "maps"), os.path.join(side, "maps"))
    os.symlink(xbe, os.path.join(side, os.path.basename(xbe)))


def drop_side(side):
    """Take a side folder away again: its links are unlinked one by one
    (what they point at is never touched) and the empty folder removed."""
    if os.path.islink(side) or not os.path.isdir(side):
        return False
    for name in os.listdir(side):
        if os.path.islink(os.path.join(side, name)):
            os.unlink(os.path.join(side, name))
    try:
        os.rmdir(side)
    except OSError:
        return False
    return True


def clean(out_root=OUT):
    """Delete every kept frame (and its PNG copy), every scratch root and
    live frame file of the runs under build/winplay; keep reports, traces
    and logs, and the Wine prefix."""
    gone = 0
    if not os.path.isdir(out_root):
        return 0
    for name in sorted(os.listdir(out_root)):
        d = os.path.join(out_root, name)
        if not os.path.isdir(d) or name == "prefix":
            continue
        for sub in ("frames", "root", "live", "work"):
            p = os.path.join(d, sub)
            if os.path.isdir(p):
                shutil.rmtree(p)
                gone += 1
        if drop_side(os.path.join(d, "side")):
            gone += 1
    return gone


def one_run(args, play, library, name, tag, script, steps):
    """Build or find the image for one C library and run it; returns the
    report (settings, summary, frames, files)."""
    run_dir = os.path.join(args.out, name)
    root = os.path.join(run_dir, "root")
    live = os.path.join(run_dir, "live")
    work = os.path.join(run_dir, "work")
    side = os.path.join(run_dir, "side") if args.xbe_beside else None
    use_frames = bool(args.frames or args.every or args.at)
    frame_file = os.path.join(live, "frame.bmp") if use_frames else None
    image, map_file, _ = image_files(args.port_out, tag, library) if not args.image else \
        (args.image, os.path.splitext(args.image)[0] + ".map", None)
    ready, why = (True, "the image named") if args.image else image_ready(args, tag, library)
    if args.rebuild and not args.image:
        ready, why = False, "a new build asked for"
    # the script the run reads: lane 3's own file, or a copy of it in the
    # run's folder with every step later (--script-delay: a number of
    # seconds, or auto, from the title times measured on this machine)
    titles = os.path.join(args.out, TITLE_TIMES_NAME)
    auto = args.script_delay == "auto"
    delay, delay_why = (args.script_delay, "") if not auto else (0.0, "auto: no script") if not script else \
        (0.0, "auto: no data, so no title screen to wait for") if not args.data else \
        auto_delay(first_press(steps), read_title_times(titles, args.graphics, args.trace),
                   args.title_margin)
    # a second script (--then) follows the first in the run's copy: from
    # --then-at, or THEN_GAP seconds after the first script's last step,
    # and with --then-repeat again and again to the time limit
    then = None
    if args.then:
        length = script_end(args.then_steps)
        at = args.then_at if args.then_at is not None else \
            (script_end(steps, args.script_hold) + THEN_GAP if steps else 0.0)
        rounds = 1
        if args.then_repeat and length >= 1:
            rounds = max(1, min(THEN_ROUNDS, int(max(0.0, args.seconds - at - delay) // length) + 1))
        first_line = 1
        if script:
            with open(script) as f:
                first_line = sum(1 for _ in f) + 1
        then = {"path": args.then, "at": at, "length": length, "rounds": rounds, "first_line": first_line}
        if args.pad == "follow":
            # added a round at a time as the run goes (FollowPad)
            then.update({"delay": delay, "followed": True,
                         "first_end": script_end(steps, args.script_hold) + delay if steps else 0.0})
    live_pad = args.pad == "live"
    follow = args.pad == "follow"
    # a followed script is always a copy: the harness adds lines to it
    run_script = os.path.join(run_dir, "gamepad-script.txt") if then or follow or (script and (
        delay or args.script_hold or live_pad)) else script
    pad_dll, pad_note, layout = None, None, None
    if live_pad:
        # the harness plays the pad: the run gets the stand-in library and
        # no script (the backend would take a script in its place)
        try:
            with open(PAD_SOURCE) as f:
                layout = pad_layout(f.read())
        except (OSError, ValueError) as e:
            raise SystemExit("run.py: --pad live: the stand-in's record cannot be read from %s (%s)" % (
                os.path.relpath(PAD_SOURCE, ROOT), getattr(e, "strerror", None) or e))
        pad_dll, pad_note = pad_library(args, dry=args.dry_run)
    env = run_environment(args, args.prefix, root, None if live_pad else run_script, frame_file, side)
    if live_pad:
        env["HALO2_PORT_GAMEPAD_LIBRARY"] = wine_path(pad_dll)
    if follow:
        env[FOLLOW_SETTING] = "1"
    cmd = [args.wine or "wine", image]
    settings = {"name": name, "tag": tag, "library": library, "script": os.path.relpath(script, ROOT) if script
                else None, "seconds": args.seconds, "graphics": args.graphics, "port_opt": args.port_opt,
                "data": bool(args.data), "xbe": bool(args.xbe), "xbe_beside": bool(side), "stand_ins": args.stand_in,
                "defines": args.define,
                "trace": args.trace,
                "frames": args.frames, "every": args.every, "at": args.at, "steps": len(steps),
                "then": dict(then, path=os.path.relpath(then["path"], ROOT), steps=len(args.then_steps)) if then
                else None,
                "script_delay": delay, "script_delay_why": delay_why, "script_hold": args.script_hold,
                "restarts": [], "watch": list(args.watch), "watch_every": args.watch_every if args.watch else None,
                "wine_debug": wine_channels(args), "image_note": why,
                "pad": args.pad, "pad_library": pad_note, "answer_view": bool(args.answer_view)}
    if args.dry_run:
        if not ready:
            print("build (%s): %s" % (why, " ".join(link_command(args, tag))))
        else:
            print("build: none (%s)" % why)
        print("run: %s" % " ".join(tidy(c) for c in cmd))
        print("run environment: %s" % ", ".join(
            "%s=%s" % (k, ("(a folder of two links: the data's maps folder and the player's executable)" if side
                           else "(the data folder)") if k == "HALO2_PORT_DRIVE_D" else "(the player's executable)"
                       if k == LOADER_SETTING else tidy(env[k])) for k in sorted(env)
            if k.startswith("HALO2_PORT_") or k in ("WINEPREFIX", "WINEDEBUG", "WINEDLLOVERRIDES")))
        print("no display: %s" % ("yes" if "DISPLAY" not in env and "WAYLAND_DISPLAY" not in env else "NO"))
        print("script delay: %g s%s" % (delay, " (%s)" % delay_why if delay_why else ""))
        print("script hold: %s" % ("every press %g s or longer" % args.script_hold if args.script_hold
                                   else "the script's own"))
        if then:
            print("second script: %s" % then_text(settings["then"], delay)[len("; then "):])
        if live_pad:
            print("gamepad: the harness plays it through port/runtime's stand-in library (%s), from %s" % (
                pad_note, "the script copy" if script else "no script") +
                  ("; then the view answer from the camera" if args.answer_view else ""))
        if follow:
            print("gamepad: port/runtime's script reader follows the run's copy (%s=1); the harness adds %s to it "
                  "as the run goes" % (FOLLOW_SETTING, "the view answer's steps" if args.answer_view else
                                       "the second script a round at a time" if then else "nothing"))
        print("settings: %s" % json.dumps(settings, sort_keys=True))
        return None

    if os.path.isdir(run_dir):
        for sub in ("frames", "root", "live", "work"):
            if os.path.isdir(os.path.join(run_dir, sub)):
                shutil.rmtree(os.path.join(run_dir, sub))
    for d in (root, live, work):
        os.makedirs(d)
    if side:
        make_side(side, args.data, args.xbe)
        link = os.path.join(side, os.path.basename(args.xbe))
        HIDDEN.extend([wine_path(link), wine_path(link).replace("/", "\\"), link])
    for old in ("stdout.txt", "stderr.txt", "files.tsv", "progress.tsv", "link.out", "gamepad-script.txt",
                "watch.tsv", "answer.tsv"):
        if os.path.exists(os.path.join(run_dir, old)):
            os.unlink(os.path.join(run_dir, old))
    if run_script != script:
        delayed_script(script, delay, run_script, args.script_hold, None if follow else then)
        if then and not follow:
            settings["then"]["later_line"] = then["later_line"]
    # 1. the image
    if not ready:
        status = build_image(args, tag, os.path.join(run_dir, "link.out"))
        if status != 0 or not os.path.isfile(image):
            refusal = link_refusal(os.path.join(run_dir, "link.out"))
            raise SystemExit("run.py: the link made no %s image (exit %s; %s)%s" % (
                library, status, os.path.relpath(os.path.join(run_dir, "link.out"), ROOT),
                ": %s; with %s the harness has it link the image without them, for a scratch run only" % (
                    refusal, LEFT_OUT_FLAG) if refusal and not args.allow_left_out else ""))
        settings["image_note"] = "built for this run"
        settings["link_line"] = link_summary(os.path.join(run_dir, "link.out"), library)
    settings["image_bytes"] = os.path.getsize(image)
    settings["left_out"] = [{"file": f, "why": w} for f, w in image_left_out(image)]
    # 2. Wine and its prefix
    wine = args.wine or shutil.which("wine")
    if not wine:
        raise SystemExit("run.py: no wine on PATH (the image is built: %s)" % os.path.relpath(image, ROOT))
    cmd = [wine, image]
    problem = ensure_prefix(wine, args.prefix, os.path.join(args.out, "prefix-make.log"))
    if problem:
        raise SystemExit("run.py: %s" % problem)
    settings["wine"] = wine_version(wine)
    with open(os.path.join(run_dir, "settings.json"), "w") as f:
        json.dump(settings, f, indent=1, sort_keys=True)
    # 3. the run; with --script-delay auto, a run whose first press the
    # title screen cannot have taken (no frame was drawn while it was
    # down, or it went down before that screen was ready) is stopped there
    # and started again with the delay its own title time gives
    letters = play.MapLetters(args.letters)
    before = data_state(args.data) if args.data else None
    xbe_before = file_state(args.xbe) if args.xbe else None
    while True:
        keeper = play.FrameKeeper(frame_file or os.path.join(live, "frame.bmp"), os.path.join(run_dir, "frames"),
                                  args.frames, args.every, args.at, args.png)
        watcher = Watcher(image, map_file, args.watch, args.watch_every) if args.watch or live_pad else None
        reader = ErrorReader(os.path.join(run_dir, "stderr.txt"))
        pad, answer = None, None
        if live_pad or follow:
            copy_steps = play.read_script(run_script)[0] if run_script else []
        if live_pad:
            pad = LivePad(layout, pad_events(copy_steps), reader.lines)
        elif follow:
            then_raws = []
            if then:
                with open(then["path"]) as f:
                    then_raws = [raw.rstrip("\n") for raw in f]
            pad = FollowPad(run_script, reader.lines, pad_events(copy_steps), then, then_raws,
                            limit=args.seconds)
        if pad:
            if args.answer_view:
                names = [sp[0] for sp in watcher.specs]
                answer = ViewAnswer((script_end(copy_steps) + THEN_GAP * args.answer_pace) if copy_steps else 0.0,
                                    args.answer_pace, tuple(names.index(n) for n in WATCH_ALIASES["camera"]))
        progress, last_number, harness_stop, title, early, unread, lost_why = [], None, None, None, None, None, None
        launched = time.time()
        with open(os.path.join(run_dir, "stdout.txt"), "wb") as fo, \
                open(os.path.join(run_dir, "stderr.txt"), "wb") as fe:
            proc = subprocess.Popen(cmd, cwd=work, env=env, stdin=subprocess.DEVNULL, stdout=fo, stderr=fe,
                                    start_new_session=True, preexec_fn=no_randomisation)
            previous = signal.signal(signal.SIGTERM, stop_signal)
            try:
                while proc.poll() is None:
                    time.sleep(0.25 if not pad else min(0.25, args.watch_every / 2))
                    reader.poll()
                    now = time.time()
                    second = now - (reader.started or launched)
                    if watcher:
                        watcher.poll(second, proc.pid)
                    if pad:
                        if watcher and watcher.mem is None:
                            watcher.find(proc.pid)
                        if pad.attach(watcher.pid if watcher else None, now, second):
                            pad.poll(now)
                            if answer:
                                if len(progress) >= 2:
                                    # the newest time between two frames, over the last few
                                    k = max(0, len(progress) - 4)
                                    answer.frame_time = (progress[-1][0] - progress[k][0]) / max(
                                        1, progress[-1][1] - progress[k][1])
                                answer.poll(pad, now, second, watcher.samples)
                    if frame_file:
                        number = play.frame_note_number(frame_file + ".txt")
                        if number is not None and number != last_number:
                            progress.append((second, number))
                            last_number = number
                            if title is None and args.data:
                                title = title_frame(progress, second_down(
                                    presses(reader.lines, reader.started or launched)[:2]))
                        if keeper.wanted():
                            keeper.poll(second)
                        # the first press is over and its screen known: can
                        # the title screen have taken it?
                        if auto and unread is None and title and len(settings["restarts"]) < TITLE_RESTARTS:
                            first = presses(reader.lines, reader.started or launched)[:1]
                            if first and first[0][1] is not None and second > first[0][1] + 2 * PRESS_SLACK:
                                lost_why = first_press_lost(progress, first[0][0], first[0][1], title)
                                unread = lost_why is not None
                                if unread:
                                    early = first[0][0]
                                    stop_group(proc)
                                    break
                    # the program ends itself at its limit; the harness steps
                    # in only when it is still there long after
                    if now > (reader.started or launched) + args.seconds + args.grace:
                        harness_stop = "still there %g s after its time limit of %g s" % (args.grace, args.seconds)
                        stop_group(proc)
                        break
            except (KeyboardInterrupt, Stopped):
                # stopped from outside: the run goes, and the drive folders it
                # made (the game's cache copies of the user's maps among them)
                stop_group(proc)
                for d in (root, live, work):
                    if os.path.isdir(d):
                        shutil.rmtree(d)
                if side:
                    drop_side(side)
                raise
            finally:
                signal.signal(signal.SIGTERM, previous)
                if watcher:
                    watcher.close()
                if pad:
                    pad.close()
        if early is None:
            break
        # started again: this run's own title time joins the table, the
        # script moves by what the table now gives, and the run's folders
        # are made anew
        note_title_time(titles, name, library, args.graphics, args.trace, title, early, delay)
        settings["restarts"].append({"title second": title[0], "frame": title[1], "first press began": early,
                                     "script delay": delay, "why": lost_why})
        delay, delay_why = auto_delay(first_press(steps), read_title_times(titles, args.graphics, args.trace),
                                      args.title_margin)
        settings["script_delay"], settings["script_delay_why"] = delay, delay_why
        run_script = os.path.join(run_dir, "gamepad-script.txt")
        delayed_script(script, delay, run_script, args.script_hold, None if follow else then)
        env = run_environment(args, args.prefix, root, None if live_pad else run_script, frame_file, side)
        if live_pad:
            env["HALO2_PORT_GAMEPAD_LIBRARY"] = wine_path(pad_dll)
        if follow:
            env[FOLLOW_SETTING] = "1"
        for d in (root, live, work, os.path.join(run_dir, "frames")):
            if os.path.isdir(d):
                shutil.rmtree(d)
        for d in (root, live, work):
            os.makedirs(d)
        with open(os.path.join(run_dir, "settings.json"), "w") as f:
            json.dump(settings, f, indent=1, sort_keys=True)
    status = proc.returncode
    reader.poll()
    reader.lines.sort(key=lambda x: x[0])
    if frame_file:
        number = play.frame_note_number(frame_file + ".txt")
        if number is not None and number != last_number:
            progress.append((time.time() - (reader.started or launched), number))
    with open(os.path.join(run_dir, "progress.tsv"), "w") as f:
        f.write("seconds\tframe (the newest the device wrote)\n")
        for second, number in progress:
            f.write("%.1f\t%d\n" % (second, number))
    title = (title or title_frame(progress, second_down(
        [p for p in presses(reader.lines, reader.started or launched)
         if not then or p[2] < then["first_line"]][:2]))) if args.data else None
    began = first_down(reader.lines, reader.started or launched)
    if title:
        note_title_time(titles, name, library, args.graphics, args.trace, title, began, delay)
    # 4. what it reached
    places = Places(map_file)
    # the notes beside the steps are the lines' comments in the script the
    # run read; the title screen and the menus are the first script's
    # presses' business, so a second script's presses are not counted there
    summary = summarise(run_dir, settings, places, letters,
                        play.read_script(run_script)[0] if run_script != script else steps, status, harness_stop,
                        reader.lines, reader.started, launched, progress, ImageCode(image))
    note_presses(summary, progress if frame_file else [],
                 [p for p in presses(reader.lines, reader.started or launched)
                  if not then or p[2] < then["first_line"]], title)
    summary["drives"] = drive_counts(root)
    if pad:
        summary["followed script" if follow else "live pad"] = pad.where()
        if then and follow:
            settings["then"]["later_line"] = pad.later_line
            settings["then"]["rounds added"] = pad.rounds
    if answer:
        summary["answer"] = answer.summary()
        for p in summary.get("gamepad") or []:
            if p.get("line") in answer.notes:
                p["note"] = answer.notes[p["line"]]
        with open(os.path.join(run_dir, "answer.tsv"), "w") as f:
            keys = ("run second", "phase", "what", "stick", "answered", "way", "up-down change", "moved", "turned",
                    "quiet before")
            f.write("\t".join(keys) + "\n")
            for r in answer.rows:
                f.write("\t".join("" if r.get(k) is None else str(r[k]) for k in keys) + "\n")
    if watcher and args.watch:
        write_watch_table(os.path.join(run_dir, "watch.tsv"), watcher.specs, watcher.samples)
        summary["watch"] = watch_summary([sp[0] for sp in watcher.specs], watcher.samples,
                                         pad_spans(summary.get("gamepad") or [], run_script if then else None),
                                         watcher.unread,
                                         watcher.where())
        summary["watch"]["missing"] = watcher.missing()
        summary["watch"]["problem"] = watcher.problem
    if before is not None:
        after = data_state(args.data)
        summary["data"] = {"files": before[0], "unchanged": before == after}
    if xbe_before is not None:
        summary["executable"] = {"unchanged": xbe_before == file_state(args.xbe)}
    files = None
    if args.trace:
        drives = dict((chr(ord("a") + i), os.path.join(root, chr(ord("a") + i))) for i in range(26))
        if args.data:
            drives["d"] = side or args.data
        rows, other = traced_files([line for _, line in reader.lines], drives, args.prefix)
        if side:
            # the executable is in the d: folder here: it is counted, not named
            for r in rows:
                if r["drive"] == "d" and r["path"].replace("\\", "/").strip("/").lower() == \
                        os.path.basename(args.xbe).lower():
                    r["path"] = "(the player's executable)"
        files = [{"drive": r["drive"], "path": letters.path_of(r["path"], r["drive"]), "opens": str(r["opens"]),
                  "failed": str(r["failed"]), "writes": str(r["writes"]), "first failure": r["first failure"],
                  "kind": r["kind"]} for r in rows]
        summary["other paths opened"] = other
        with open(os.path.join(run_dir, "files.tsv"), "w") as f:
            f.write("drive\tpath in the drive's folder\topens\tfailed opens\topens for writing\tfirst failure\tkind\n")
            for r in files:
                f.write("\t".join([r["drive"], r["path"], r["opens"], r["failed"], r["writes"], r["first failure"],
                                   r["kind"]]) + "\n")
        if FILE_CHANNEL not in args.wine_debug.split(","):
            # the channel's lines name the user's files: the table is
            # kept, and the run's own lines, without them
            kept = [line for _, line in reader.lines if not WINE_LINE_RE.match(line)]
            summary["output"]["Wine channel lines left out of stderr.txt"] = len(reader.lines) - len(kept)
            with open(os.path.join(run_dir, "stderr.txt"), "w") as f:
                f.write("\n".join(kept) + ("\n" if kept else ""))
    # 5. the scratch folders go: the game's cache copies of the user's maps
    # and its saved games are in them
    for d in (root, live, work):
        if os.path.isdir(d):
            shutil.rmtree(d)
    if side:
        drop_side(side)
    frames, rows_before = [], None
    for number, second, path, why_kept in keeper.kept:
        try:
            counts = play.frame_numbers(path)
            rows = play.bmp_pixels(path)[2]
        except (OSError, ValueError):
            continue
        counts.update({"number": number, "second": second, "file": os.path.relpath(path, ROOT), "why": why_kept,
                       "changed": pixels_changed(rows, rows_before) if rows_before is not None else None,
                       "far": values_far(rows, rows_before) if rows_before is not None else None})
        rows_before = rows
        frames.append(counts)
    report = {"settings": settings, "summary": summary, "frames": frames, "files": files}
    write_report(run_dir, report, play)
    return report


def write_report(run_dir, report, play):
    with open(os.path.join(run_dir, "report.json"), "w") as f:
        json.dump(report, f, indent=1, sort_keys=True)
    text = report_text(report["settings"], report["summary"], report["frames"], report["files"], play)
    with open(os.path.join(run_dir, "report.txt"), "w") as f:
        f.write(text)
    print(text, end="")
    print("run.py: report in %s" % os.path.relpath(os.path.join(run_dir, "report.txt"), ROOT))


def report_again(args, play, library, name, tag):
    """--report-only: a finished run's report written again from the files
    in its folder (the stop read again from its output and the image's
    map, the title screen and the presses from the frame notes; the
    frames, steps and files as they were noted)."""
    run_dir = os.path.join(args.out, name)
    try:
        with open(os.path.join(run_dir, "report.json")) as f:
            report = json.load(f)
        with open(os.path.join(run_dir, "stderr.txt"), errors="replace") as f:
            errs = f.read().replace("\r", "")
        with open(os.path.join(run_dir, "stdout.txt"), errors="replace") as f:
            outs = f.read().replace("\r", "")
    except (OSError, ValueError):
        raise SystemExit("run.py: no finished run in %s" % os.path.relpath(run_dir, ROOT))
    library = report["settings"].get("library", library)
    image, map_file, _ = image_files(args.port_out, report["settings"].get("tag", tag), library) if not args.image \
        else (args.image, os.path.splitext(args.image)[0] + ".map", None)
    old = report["summary"].get("stop", {})
    report["summary"]["stop"] = find_stop(old.get("status"), outs, errs, Places(map_file),
                                          report["settings"]["seconds"], old.get("why"), ImageCode(image))
    # the title screen and the presses, read again from the frame notes
    progress = read_progress(run_dir)
    if progress:
        first_line = (report["settings"].get("then") or {}).get("first_line")
        pressed = [p for p in presses_of_steps(report["summary"].get("gamepad") or [])
                   if not first_line or p[2] < first_line]
        note_presses(report["summary"], progress, pressed,
                     title_frame(progress, second_down(pressed)) if report["settings"].get("data") else None)
    # the watched values, summed up again from watch.tsv
    specs, samples = read_watch_table(os.path.join(run_dir, "watch.tsv"))
    if specs:
        old_watch = report["summary"].get("watch") or {}
        copy = os.path.join(run_dir, "gamepad-script.txt")
        report["summary"]["watch"] = watch_summary(specs, samples, pad_spans(report["summary"].get("gamepad") or [],
                                                                             copy if report["settings"].get("then")
                                                                             else None),
                                                   old_watch.get("reads before the process was found", 0),
                                                   old_watch.get("where"))
        for key in ("missing", "problem"):
            report["summary"]["watch"][key] = old_watch.get(key)
    write_report(run_dir, report, play)
    return report


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--name", default="play", help="the run's folder, build/winplay/NAME (default: play)")
    ap.add_argument("--tag", default=DEFAULT_TAG, help="link.py's tag, build/port/TAG (default: %s); its Windows "
                                                       "image is used again when its settings are the same"
                                                       % DEFAULT_TAG)
    ap.add_argument("--library", choices=LIBRARIES + ("both",), default=LIBRARIES[0],
                    help="the C library DLL whose image runs (default %s); both: one run each, then their "
                         "frames compared" % LIBRARIES[0])
    ap.add_argument("--image", help="run this image (its map beside it) and build nothing")
    ap.add_argument("--rebuild", action="store_true", help="build the image anew even when one is there")
    ap.add_argument("--script", help="a gamepad script of port/play/scripts (its name) or a path")
    ap.add_argument("--script-delay", default="auto", metavar="SECONDS|auto",
                    help="run a copy of the script with every step SECONDS later (a busy machine shows the "
                         "game's first screens late, and a press before its screen is lost); auto (the "
                         "default): by the title screen's times measured in this machine's earlier runs, "
                         "and a run whose first press the title screen cannot have taken is started again; "
                         "0: the script as it is")
    ap.add_argument("--script-hold", type=float, default=0.0, metavar="SECONDS",
                    help="run a copy of the script with every press held SECONDS or longer (a busy machine "
                         "draws a menu frame every few seconds, the game reads the gamepad once a frame, and a "
                         "short press falls between two reads; default 0: the script's own holds). It does not "
                         "save a first press that goes down before the title screen is ready")
    ap.add_argument("--then", metavar="SCRIPT",
                    help="a second gamepad script that follows the first in the run's copy (a name in "
                         "port/winplay/scripts, or a path): what the pad does once the menus are through, such as "
                         "'walk', which moves the player. Its times count from its own start")
    ap.add_argument("--then-at", type=float, metavar="SECONDS",
                    help="the script second at which the second script starts (default: %g s after the first "
                         "script's last step; the script delay is added as it is to the first script's steps)"
                         % THEN_GAP)
    ap.add_argument("--then-repeat", action="store_true",
                    help="run the second script again and again to the time limit, each round beginning as the one "
                         "before ends (its last step's second): a level comes up at no fixed second, and a "
                         "repeated script is at work whenever it does")
    ap.add_argument("--pad", choices=("script", "follow", "live"), default="script",
                    help="who plays the gamepad: script (the default), the runtime's script reader on the run's "
                         "script; follow, the same reader on a copy it follows (%s=1, port/runtime's), to which the "
                         "harness adds the second script a round at a time and the view answer's steps as the run "
                         "goes; live, the harness itself, through port/runtime's stand-in gamepad library (built "
                         "from its test's source as its test builds it, and loaded by the Windows gamepad backend), "
                         "whose record the harness writes from outside as the steps come due" % FOLLOW_SETTING)
    ap.add_argument("--pad-library", metavar="FILE", help="with --pad live: this stand-in library file, not one "
                                                          "built from port/runtime's source")
    ap.add_argument("--answer-view", action="store_true",
                    help="with --pad follow or live: once the first script is over, answer the level's look tests from the "
                         "camera (the view down, up, down, each push once the view has answered the one before), "
                         "then walk when the player can (a square spiral); the camera is watched")
    ap.add_argument("--answer-pace", type=float, default=1.0, help=argparse.SUPPRESS)
    ap.add_argument("--script-source", default=SCRIPT_SOURCE, help=argparse.SUPPRESS)
    ap.add_argument("--title-margin", type=float, default=TITLE_MARGIN, metavar="SECONDS",
                    help="with --script-delay auto: the first press begins this long after the latest title "
                         "time measured (default %g)" % TITLE_MARGIN)
    ap.add_argument("--seconds", type=float, default=120, help="the run's time limit (default 120)")
    ap.add_argument("--grace", type=float, default=180, help="seconds after the limit before the harness stops a "
                                                             "program that has not ended itself (default 180)")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"),
                    help="the folder that holds the user's maps folder, the run's d: (default: "
                         "$HALO2_PORT_DRIVE_D); only read")
    ap.add_argument("--no-data", action="store_true", help="run without the game's data")
    ap.add_argument("--xbe", default=os.environ.get(LOADER_SETTING), metavar="FILE",
                    help="the player's own executable, from which the port's loader takes the physics library's "
                         "start-up values (default: $%s); only read, and never named or quoted in a report"
                         % LOADER_SETTING)
    ap.add_argument("--xbe-beside", action="store_true",
                    help="with --xbe and the data: do not name the executable to the run; make the run's d: a "
                         "folder of two links, the data's maps folder and the executable under its own name, so "
                         "the loader has to find the executable beside the data by itself")
    ap.add_argument("--graphics", choices=("vulkan", "software"), default=DEFAULT_GRAPHICS)
    ap.add_argument("--port-opt", default=DEFAULT_PORT_OPT, help="link.py's --port-opt (default 3)")
    ap.add_argument("--stand-in", action="append", default=[], help="link.py's --stand-in (repeatable)")
    ap.add_argument("--define", action="append", default=[], help="link.py's --define (repeatable)")
    ap.add_argument("--link-arg", action="append", default=[], help="any other link.py option (repeatable)")
    ap.add_argument("--allow-left-out", action="store_true",
                    help="have the link make the image even when a port file does not compile for Windows "
                         "(link.py's %s, passed on when the link knows it; an older link leaves such a file out "
                         "by itself): an image for a scratch run only, and the report lists what it lacks" %
                         LEFT_OUT_FLAG)
    ap.add_argument("--frames", default="", help="frame numbers to keep, a comma list (each: the first frame "
                                                "file written at or after it)")
    ap.add_argument("--exact-frame", action="store_true", help="with one frame in --frames: have the device "
                                                               "write that frame alone")
    ap.add_argument("--every", type=float, help="keep the newest frame every SECONDS of the run")
    ap.add_argument("--at", default="", help="run seconds at which to keep the newest frame, a comma list")
    ap.add_argument("--png", action="store_true", help="a PNG copy beside each kept frame, to look at")
    ap.add_argument("--trace-files", dest="trace", action="store_true",
                    help="list every file the game opened in a drive's folder, by Wine's file channel "
                         "(slower)")
    ap.add_argument("--watch", action="append", default=[], metavar="NAME[+OFFSET|->OFFSET...][:KIND]|camera",
                    help="read a game global from the run's Wine process every --watch-every seconds (KIND: %s; "
                         "default u32); 'camera' is the render camera's point and first vector; watch.tsv, and the "
                         "report says what each did in the second script's lines (repeatable)" %
                         ", ".join(sorted(WATCH_KINDS)))
    ap.add_argument("--watch-every", type=float, default=WATCH_EVERY, metavar="SECONDS",
                    help="seconds between two reads of the watched values (default %g)" % WATCH_EVERY)
    ap.add_argument("--wine-debug", default="-all", help="Wine's debug channels (WINEDEBUG; default -all)")
    ap.add_argument("--env", action="append", default=[], help="NAME=VALUE for the run (repeatable)")
    ap.add_argument("--prefix", default=default_prefix(),
                    help="the harness's Wine prefix: a folder outside the checkout that the harness made or will "
                         "make (default: $%s, or halo2-port-winplay/prefix in the user's cache folder)"
                         % PREFIX_SETTING)
    ap.add_argument("--delete-prefix", action="store_true",
                    help="delete the harness's Wine prefix (only one it made, and only when no Wine server runs "
                         "in it), then stop")
    ap.add_argument("--wine", help="the wine command (default: the one on PATH)")
    ap.add_argument("--jobs", type=int, default=12)
    ap.add_argument("--link", default=LINK, help=argparse.SUPPRESS)
    ap.add_argument("--out", default=OUT, help=argparse.SUPPRESS)
    ap.add_argument("--port-out", default=PORT_OUT, help=argparse.SUPPRESS)
    ap.add_argument("--letters", default=PLAY_LETTERS, help=argparse.SUPPRESS)
    ap.add_argument("--play", default=PLAY_RUN, help=argparse.SUPPRESS)
    ap.add_argument("--dry-run", action="store_true", help="print the commands and settings; no build, no run")
    ap.add_argument("--report-only", action="store_true", help="write a finished run's report again from its "
                                                               "folder")
    ap.add_argument("--compare", nargs=2, metavar=("RUN", "OTHER"),
                    help="compare two runs' kept frames (names under build/winplay, or report.json paths: a "
                         "port/play run's too), then stop")
    ap.add_argument("--clean", action="store_true", help="delete every kept frame and scratch root, then stop")
    args = ap.parse_args(argv)

    if args.clean:
        print("run.py: %d frame folders and scratch folders deleted" % clean(args.out))
        return 0
    if args.delete_prefix:
        done, what = delete_prefix(args.prefix)
        if not done:
            raise SystemExit("run.py: the prefix is kept: %s" % what)
        print("run.py: the Wine prefix is deleted (%.0f MB)" % what if what else
              "run.py: no Wine prefix to delete")
        return 0
    if args.compare:
        a, b = (load_report(n, args.out) for n in args.compare)
        names = [os.path.basename(os.path.dirname(os.path.abspath(n))) if os.path.isfile(n) else n
                 for n in args.compare]
        if names[0] == names[1]:
            names = ["%s (first)" % names[0], "%s (second)" % names[1]]
        print(compare_text(a, b, names[0], names[1]), end="")
        return 0
    problem = prefix_problem(args.prefix)
    if problem:
        raise SystemExit("run.py: %s" % problem)
    if args.no_data:
        args.data = None
    if args.data:
        args.data = os.path.abspath(args.data)
        if not os.path.isdir(os.path.join(args.data, "maps")):
            raise SystemExit("run.py: %s has no maps folder" % args.data)
    if args.xbe:
        args.xbe = os.path.abspath(args.xbe)
        if not args.dry_run and not os.path.isfile(args.xbe):
            raise SystemExit("run.py: --xbe names no file")
        HIDDEN[:] = [wine_path(args.xbe), wine_path(args.xbe).replace("/", "\\"), args.xbe]
    if args.xbe_beside and not (args.xbe and args.data):
        raise SystemExit("run.py: --xbe-beside needs the data and --xbe (the file to put beside it)")
    try:
        args.frames = [int(x) for x in args.frames.split(",") if x.strip()]
        args.at = [float(x) for x in args.at.split(",") if x.strip()]
    except ValueError:
        raise SystemExit("run.py: --frames and --at take comma lists of numbers")
    if args.exact_frame and len(args.frames) != 1:
        raise SystemExit("run.py: --exact-frame takes one frame number")
    if args.script_delay != "auto":
        try:
            args.script_delay = float(args.script_delay)
        except ValueError:
            args.script_delay = -1.0
        if not 0 <= args.script_delay < 1e6:
            raise SystemExit("run.py: --script-delay is auto, or 0 or more seconds")
    if not 0 <= args.script_hold < 1e6:
        raise SystemExit("run.py: --script-hold is 0 or more seconds")
    if args.seconds < 1:
        raise SystemExit("run.py: the time limit is a second or more (the program ends itself at it)")
    if not re.match(r"^[\w.-]+$", args.name) or not re.match(r"^[\w.-]+$", args.tag):
        raise SystemExit("run.py: a run's name and a tag are letters, digits, '.', '_' and '-'")
    if args.image:
        args.image = os.path.abspath(args.image)
        if not args.dry_run and not os.path.isfile(args.image):
            raise SystemExit("run.py: no image at %s" % args.image)
    play = load_play(args.play)
    script = play.find_script(args.script)
    steps, problems = play.read_script(script) if script else ([], [])
    if problems:
        raise SystemExit("run.py: %s: %s" % (os.path.relpath(script, ROOT), "; ".join(
            "line %d: %s" % p for p in problems)))
    args.then_steps = []
    if args.then:
        args.then = find_then(args.then)
        args.then_steps, problems = play.read_script(args.then)
        if problems or not args.then_steps:
            raise SystemExit("run.py: %s: %s" % (os.path.relpath(args.then, ROOT), "; ".join(
                "line %d: %s" % p for p in problems) or "no steps"))
        if args.then_at is not None and not 0 <= args.then_at < 1e6:
            raise SystemExit("run.py: --then-at is 0 or more seconds")
    elif args.then_at is not None or args.then_repeat:
        raise SystemExit("run.py: --then-at and --then-repeat need --then")
    if args.pad == "follow" and not follow_known(args.script_source):
        raise SystemExit("run.py: --pad follow: port/runtime's script reader does not follow its file (%s is not in "
                         "%s); --pad live plays the pad through the stand-in library instead" % (
                             FOLLOW_SETTING, os.path.relpath(args.script_source, ROOT)))
    if args.answer_view:
        if args.pad not in ("follow", "live"):
            raise SystemExit("run.py: --answer-view needs --pad follow or --pad live (the harness chooses the presses "
                             "as the run goes)")
        if args.then:
            raise SystemExit("run.py: --answer-view takes the second script's place: no --then with it")
        if "camera" not in args.watch:
            args.watch = list(args.watch) + ["camera"]
        if args.watch_every == WATCH_EVERY:
            args.watch_every = ANSWER_WATCH_EVERY
        if not (args.frames or args.every or args.at):
            # the frame notes give the answer the game's pace
            args.every = ANSWER_FRAME_EVERY
    if args.pad_library and args.pad != "live":
        raise SystemExit("run.py: --pad-library needs --pad live")
    if args.watch:
        _, bad = watch_specs(args.watch)
        if bad:
            raise SystemExit("run.py: --watch %s: a spec is NAME[+OFFSET|->OFFSET...][:KIND] (KIND: %s) or one of: %s"
                             % (", ".join(bad), ", ".join(sorted(WATCH_KINDS)), ", ".join(sorted(WATCH_ALIASES))))
        if not 0.1 <= args.watch_every < 1e6:
            raise SystemExit("run.py: --watch-every is 0.1 seconds or more")
    libraries =LIBRARIES if args.library == "both" else (args.library,)
    reports = []
    for library in libraries:
        name = "%s-%s" % (args.name, library) if len(libraries) > 1 else args.name
        if args.report_only:
            reports.append((name, report_again(args, play, library, name, args.tag)))
        else:
            reports.append((name, one_run(args, play, library, name, args.tag, script, steps)))
    if len(reports) == 2 and all(r for _, r in reports):
        text = compare_text(reports[0][1], reports[1][1], reports[0][0], reports[1][0])
        path = os.path.join(args.out, reports[0][0], "compare.txt")
        with open(path, "w") as f:
            f.write(text)
        print(text, end="")
        print("run.py: comparison in %s" % os.path.relpath(path, ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
