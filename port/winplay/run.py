#!/usr/bin/env python3
"""port/winplay/run.py: play the whole game's Windows image under Wine.

Builds the Windows image with port/link.py --windows (port/link.py's link; an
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
a time, or the level's look tests' answers (--answer-view: by default
short taps of the look stick, each judged by the level's own counts of
the answers, globals 17 and 18), as the run
goes; with --answer-device it then walks the player to the tutorial's
control, turns the view onto it and presses the action button until the
control's device group reads 1.0; then, with --answer-follow, after the
level's guide, or with --answer-volume, back along the player's own path
into one of the level's trigger volumes once the level's next wait begins.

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
    python3 port/winplay/run.py --script campaign --pad follow --answer-view --answer-device --seconds 1500
    python3 port/winplay/run.py --script campaign --pad follow --answer-view --answer-device --answer-volume \
        --seconds 3000
    python3 port/winplay/run.py --script campaign --pad follow --answer-view --answer-device --answer-volume \
        --volume-next --scripts --script-bodies --seconds 2400   # and the level's script threads read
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
frame keeper and map letters, and port/link.py through its command line
and, for --scripts, its reader of a Windows run's script threads (loaded
as a module, used as it is). Python 3, standard library only, run from
anywhere.
"""

import argparse
import bisect
import importlib.util
import json
import math
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import threading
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
RESUME_SCRIPT = os.path.join(HERE, "starts", "resume.txt")     # the menus to a kept save (--saves-from)

# the C library DLLs port/link.py's link makes an image for (port/link/README.md,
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
# the runtime's scripted gamepad (port/runtime/gamepad_script.c), a step;
# the parenthesis after the line may say more ("read N", or the level's
# tick in the forms port/runtime adds for steps timed in ticks)
PAD_LINE = "port runtime: gamepad script: "
PAD_STEP_RE = re.compile(r"^port runtime: gamepad script: ([\d.]+) s \(line (\d+)(?:, [^)]*)?\): (.*)$")
# lines of the run's own that the report repeats (the port's layers name
# themselves at the start of a line)
SAID_RE = re.compile(r"^(port [a-z]+|graphics|sound|online|window): ")
# with NEW_THREADS_SETTING=1 (--new-threads) the
# Windows start-up writes a line for each thread of the program as it
# begins (its id and its stack's range, the main thread marked; the threads
# that began before the start-up read the setting come when it reads it)
# and one as it ends. Only the program's threads have lines, so a host's
# record of a fault (its stack pointer) tells them from a host library's
# threads; every game or port thread has an 8 MB stack (the link's /STACK),
# so the size alone does not. The report keeps them apart from the 60
# lines of what the layers said.
NEW_THREADS_SETTING = "HALO2_PORT_WINDOWS_NEW_THREADS"
THREAD_LINE_RE = re.compile(r"^port windows: (new|ended) thread 0x([0-9a-f]{8})( \(the main thread\))?"
                            r"(?:; stack 0x([0-9a-f]{8}) to 0x([0-9a-f]{8}))?\s*$")
THREAD_ROWS_KEPT = 80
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
# the title screen is ready, however long it is held (16 of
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
TITLE_FALLBACK = 21.4       # with none measured: the latest title time measured on a busy machine
TITLE_RESTARTS = 2          # a run whose first press the title screen cannot have taken is started again, this often


def load_play(path=PLAY_RUN):
    """port/play/run.py as a module (port/play's harness): its script reader,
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

# A port file that does not compile for Windows: port/link.py's link leaves it
# out of the image and links no Windows image at all
# unless it is given LEFT_OUT_FLAG (then exiting with LEFT_OUT_STATUS). An
# image without such a file is for a scratch run only: the loader's file
# left out, for one, is stop 9.
LEFT_OUT_FLAG = "--allow-left-out"
LEFT_OUT_STATUS = 3
PORT_FILES_NAME = "port-files.tsv"      # the link's list of port files and their Windows build
NAMES_MISSING_NAME = "undefined.tsv"    # and its list of the names no object of the link defines
NAMES_MISSING_SHOWN = 12                # the names of that list a report names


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
    if getattr(args, "allow_missing", False):
        got["allow_missing"] = True
    return got


def link_command(args, tag):
    """port/link.py's link for the Windows image: both C library DLLs' images
    come out of one build."""
    cmd = [sys.executable, args.link, "--compiler", "clang", "--tag", tag, "--jobs", str(args.jobs),
           "--reuse", "--port-opt", args.port_opt, "--windows"]
    for s in args.stand_in:
        cmd += ["--stand-in", s]
    for d in args.define:
        cmd += ["--define", d]
    if getattr(args, "allow_left_out", False) and link_knows(args.link, LEFT_OUT_FLAG):
        cmd.append(LEFT_OUT_FLAG)
    if getattr(args, "allow_missing", False) and link_knows(args.link, MISSING_FLAG):
        cmd.append(MISSING_FLAG)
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


def image_names_missing(image, library):
    """The names the link left with no definition in an image, from the
    link's list beside it (nothing when there is no list): a dict for each
    row missing with this C library, its name and the files that refer to
    it.  The link still makes the image, with every reference to such a
    name left as address 0, so the code that reads through one, or calls
    it, faults there: the first run that reaches it stops with an access
    violation in a file of the row (two names of the thread's
    own variables, which the Windows start-up did not define, and a fault
    at the first function that read such a variable)."""
    got = []
    try:
        with open(os.path.join(os.path.dirname(image), NAMES_MISSING_NAME), errors="replace") as f:
            rows = [line.split("\t") for line in f.read().splitlines()]
    except OSError:
        return got
    if not rows:
        return got
    head = [c.strip() for c in rows[0]]
    for cells in rows[1:]:
        row = dict(zip(head, [c.strip() for c in cells]))
        name = row.get("symbol") or ""
        having = [w.strip() for w in (row.get("missing with") or library).split(",")]
        if name and library in having:
            got.append({"name": name, "by": [w.strip() for w in (row.get("referenced by") or "").split(",")
                                              if w.strip()]})
    return got


def file_key(name):
    """A source or object file's name as one word, to tell that a place of
    the map and a file of the link's lists are the same file."""
    stem = re.sub(r"\.(obj|o|cpp|c)$", "", name.replace("\\", "/").strip())
    return stem.replace("/", "__")


def names_missing_text(stop, missing):
    """The report's lines that tie a fault to the names the link left with
    no definition: the faulting place, or a caller on its stack, lies in a
    file that refers to one."""
    if not missing or stop.get("kind") != "crash":
        return []
    by = {}
    for row in missing:
        for name in row["by"]:
            by.setdefault(file_key(name), []).append(row["name"])
    places = [("the faulting place", stop.get("at") or {})] + [
        ("caller %d on the stack" % (i + 1), p) for i, p in enumerate(stop.get("stack") or [])]
    for what, place in places:
        key = file_key(place.get("source") or "")
        hit = by.get(key) or [n for k, names in sorted(by.items()) if key and key.endswith("__" + k) for n in names]
        if hit:
            return ["  a likely cause: %s is in %s, which refers to %d of the %d names the link left with no "
                    "definition in this image (%s): a reference to such a name is address 0 in the image" % (
                        what, place.get("source"), len(hit), len(missing), ", ".join(sorted(hit)))]
    return []


# the link's summary line when its Windows step failed: a port file that
# does not compile ("windows link: failed, not linked ...", LEFT_OUT_FLAG
# lets it go on) or, names an image lacks
# ("windows link: failed, names missing: N names ...", MISSING_FLAG lets it
# go on; each name has a line "missing from image-LIB.exe: NAME (GROUP),
# referred to by ..." under its image's DLL line)
LINK_FAILED = "windows link: failed"
LINK_NOT_LINKED = "windows link: failed, not linked"
LINK_NAMES_MISSING = "windows link: failed, names missing"
MISSING_FLAG = "--allow-missing"
MISSING_LINE_RE = re.compile(r"^\s*missing from (image-\w+\.exe): (\S+) \(([^)]*)\)")


def link_refusal(log_path):
    """The link's own line when its Windows step failed (either kind,
    LINK_FAILED), or None."""
    try:
        with open(log_path, errors="replace") as f:
            for line in f:
                if line.startswith(LINK_FAILED):
                    return line.strip()
    except OSError:
        pass
    return None


def refusal_flag(refusal):
    """The link's option that lets a failed Windows step go on, for its
    summary line (link_refusal)."""
    return MISSING_FLAG if refusal and refusal.startswith(LINK_NAMES_MISSING) else LEFT_OUT_FLAG


def link_missing_lines(log_path):
    """The names the link says an image lacks (the link's lines):
    [(image, name, group)] in the log's order."""
    got = []
    try:
        with open(log_path, errors="replace") as f:
            for line in f:
                m = MISSING_LINE_RE.match(line)
                if m:
                    got.append(m.groups())
    except OSError:
        pass
    return got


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
    """Run port/link.py's link; returns its exit status. No Wine runs here."""
    env = no_display(dict(os.environ))
    env["PYTHONDONTWRITEBYTECODE"] = "1"    # the link leaves no __pycache__ in another part's folder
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


def server_folders(prefix):
    """The folders in which Wine's server for a prefix may keep its socket
    while it runs, named by the prefix folder's device and file numbers.
    Wine as its makers ship it uses /tmp/.wine-USER; some systems' own Wine
    uses the user's run folder."""
    try:
        st = os.stat(prefix)
    except OSError:
        return []
    user = os.getuid()
    places = [os.path.join("/tmp", ".wine-%d" % user), os.path.join("/run/user", "%d" % user, "wine")]
    named = os.environ.get("XDG_RUNTIME_DIR")
    if named and os.path.join(named, "wine") not in places:
        places.append(os.path.join(named, "wine"))
    return [os.path.join(place, "server-%x-%x" % (st.st_dev, st.st_ino)) for place in places]


def server_running(prefix):
    return any(os.path.exists(os.path.join(folder, "socket")) for folder in server_folders(prefix))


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
    folders = server_folders(real)
    shutil.rmtree(real)
    for folder in folders:
        if os.path.isdir(folder):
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


# The game's network ports. port/online adds a base to each (its README, "Settings").
PORT_BASE_SETTING = "PORT_ONLINE_PORT_BASE"
PORT_NUMBERS = range(1000, 1007)
PORT_BASE_FIRST, PORT_BASE_STEP, PORT_BASES = 21000, 10, 900        # (below the ports a Linux host gives out by itself)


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
    if getattr(args, "new_threads", False):
        env[NEW_THREADS_SETTING] = "1"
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
    if not env.get(PORT_BASE_SETTING):
        env[PORT_BASE_SETTING] = str(port_base())
    return env


def port_base():
    """A base for the game's network ports that no other program on this computer has at the moment. Every copy of the
    port opens the same few ports, and a second copy with the same base gets none and can neither host nor see a game.
    Where the search begins goes by the process, since two runs started together find the same ports free."""
    import socket
    for k in range(PORT_BASES):
        base = PORT_BASE_FIRST + PORT_BASE_STEP * ((os.getpid() + k) % PORT_BASES)
        held = []
        try:
            for port in PORT_NUMBERS:
                held.append(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
                held[-1].bind(("", base + port))
            return base
        except OSError:
            continue
        finally:
            for sock in held:
                sock.close()
    return PORT_BASE_FIRST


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


def step_in_ticks(step):
    """STEP (action, words[, time]) with each hold or time in reads given
    as STEP_READ_TICKS of the game's ticks a read."""
    def ticks(word):
        return re.sub(r"^(\+?)(\d+)r$", lambda m: "%s%dt" % (m.group(1), int(m.group(2)) * STEP_READ_TICKS), word)
    return (step[0], [ticks(w) for w in step[1]]) + tuple(ticks(w) for w in step[2:])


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


# --difficulty: the campaign's difficulty screen has four
# entries and opens on the second (port/play's frames; it
# chose by taps of the direction pad before the screen's press,
# and its five runs on the first entry all came through the next level's
# low room into trigger volume 0, where every run on the second had died).
# The script's line that chooses there names the screen in its comment
# (DIFFICULTY_LINE); the taps go DIFFICULTY_LEAD seconds before that
# press, one a second, up for the first entry, down for the third and
# fourth. They are added after the script's own lines, at their own times
# (the runtime makes the steps in the order of their times), so each of
# the script's lines keeps its number for the report's notes.
DIFFICULTIES = ("easy", "normal", "heroic", "legendary")
DIFFICULTY_LINE = "choose difficulty"
DIFFICULTY_LEAD = 8.0


def difficulty_lines(lines, name):
    """The lines that choose difficulty NAME on its screen, for a script
    copy whose lines are LINES (times already moved): [] for normal (the
    entry the screen opens on). ValueError for no such difficulty or no
    line naming the screen (DIFFICULTY_LINE in its comment, a time in
    seconds)."""
    if name not in DIFFICULTIES:
        raise ValueError("a difficulty is one of: %s" % ", ".join(DIFFICULTIES))
    moves = DIFFICULTIES.index(name) - 1
    if not moves:
        return []
    for line in lines:
        text, _, note = line.partition("#")
        words = text.split()
        if DIFFICULTY_LINE in note and words and re.match(r"^\d+(\.\d+)?$", words[0]):
            at = float(words[0]) - DIFFICULTY_LEAD
            way = "dpad-up" if moves < 0 else "dpad-down"
            return ["%g tap %s  # --difficulty %s: the difficulty screen's entry %d of %d" % (
                at + k, way, name, DIFFICULTIES.index(name) + 1, len(DIFFICULTIES)) for k in range(abs(moves))]
    raise ValueError("no line of the script names the difficulty screen (%r in its comment, a time in seconds)"
                     % DIFFICULTY_LINE)


def timed_script(play, script):
    """SCRIPT, or the timed one beside it (NAME-timed.txt) when its lines wait for the game's screens: the harness
    moves and holds a script's presses by their seconds, and puts other steps after them, so it needs seconds."""
    if not script or not any(s.get("wait") for s in play.read_script(script)[0]):
        return script
    timed = re.sub(r"\.txt$", "", script) + "-timed.txt"
    if not os.path.isfile(timed):
        raise SystemExit("run.py: %s waits for the game's screens and has no seconds, which this harness goes by "
                         "(and there is no %s)" % (os.path.basename(script), os.path.basename(timed)))
    return timed


def delayed_script(script, delay, out, hold=0.0, then=None, difficulty=None):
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
    if difficulty:
        lines += difficulty_lines(lines, difficulty)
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
    press, so a later pause is not the title screen's (with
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


PAD_CLOCK_SPAN = 300.0      # seconds to each side of a step whose notes tell where the runtime's clock began


def pad_seconds(lines):
    """When each step of the scripted gamepad was made, on the harness's
    clock: {the index of its note among LINES [(time, text)]: time} (
    as port/online measured it). The harness reads a note some time after the
    step it tells of (0.07 s in the middle of a run of two hours, 4.0 s at
    most); the runtime writes the step's own second in it. The note read
    soonest, of those within PAD_CLOCK_SPAN of the step, tells where the
    runtime's clock began, and the step's second is counted from there. Not
    one start for a whole run: the two clocks went 0.085 s apart in that one."""
    steps = [(k, when, float(m.group(1))) for k, when, m in (
        (k, when, PAD_STEP_RE.match(text)) for k, (when, text) in enumerate(lines)) if m]
    got, soonest, upto = {}, [], 0          # (soonest: the window's candidates, their starts rising)
    for k, _, own in steps:
        while upto < len(steps) and steps[upto][2] <= own + PAD_CLOCK_SPAN:
            start = steps[upto][1] - steps[upto][2]
            while soonest and soonest[-1][1] >= start:
                soonest.pop()
            soonest.append((steps[upto][2], start))
            upto += 1
        while soonest[0][0] < own - PAD_CLOCK_SPAN:
            soonest.pop(0)
        got[k] = soonest[0][1] + own
    return got


def first_down(lines, origin):
    """The run second at which the scripted gamepad's first button went
    down, from the run's lines so far [(time, text)], or None."""
    made = pad_seconds(lines)
    for k, (_, text) in enumerate(lines):
        m = PAD_STEP_RE.match(text)
        if m and re.search(r" down( |$)", m.group(3)):
            return made[k] - origin
    return None


def presses(lines, origin):
    """The scripted gamepad's presses so far, from the run's lines: [(run
    second down, run second up or None, script line)], a button's down
    step with the next up step of the same button."""
    got, held = [], {}
    made = pad_seconds(lines)
    for k, (_, text) in enumerate(lines):
        m = PAD_STEP_RE.match(text)
        if not m:
            continue
        words = m.group(3).split()
        if len(words) >= 2 and words[1] == "down":
            held[words[0]] = len(got)
            got.append([made[k] - origin, None, int(m.group(2))])
        elif len(words) >= 2 and words[1] == "up" and words[0] in held:
            got[held.pop(words[0])][1] = made[k] - origin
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
# to the address, ->OFFSET reads the pointer there and adds OFFSET to it,
# and the record steps below), then :KIND (WATCH_KINDS; default u32). NAME
# is the global's name in the game's source.
#
# A record step reads the 32-bit value at the address as a record's handle
# or index (its low 16 bits the record; -1 none, and the watch reads
# nothing) and goes to that record, then adds OFFSET (a device's
# fields through the object-name table):
#   @OFFSET  an object: its data (the object headers, g_object_headers's data: 12
#            bytes an object, the object's address at +8);
#   #OFFSET  an object's header itself (its flags at +2, its type at +3;
#            include/object_dispatch.h's s_object_header_datum);
#   %OFFSET  a device group (g_device_groups's data, 12 bytes a group: flags at +2,
#            the value at +4, the desired value at +8; src/devices.cpp);
#   !OFFSET  a tag's data, from a tag index such as an object's definition
#            at its +0 (g_tag_instances: 16 bytes a tag, the data's address at +8;
#            include/globals.h).
# So g_object_indices_by_name->0x74c@0x140:f32 is object name 467's object's float at
# +0x140, and g_object_indices_by_name->0x74c@0x13c%4:f32 the value of the device group
# whose index that object holds at +0x13c.

WATCH_SPEC_RE = re.compile(r"^(\w+)((?:(?:->|[+@#%!])(?:0x[0-9a-fA-F]+|\d+))*)(?::(\w+))?$")
WATCH_STEP_RE = re.compile(r"(->|[+@#%!])(0x[0-9a-fA-F]+|\d+)")
# the record steps: (the pool's global, read through a pointer to a pool
# whose data is at +0x44, or the global's own value as the table's address;
# the record's size; where in the record the address the step goes to is
# held, or None for the record itself)
WATCH_RECORDS = {"@": ("g_object_headers", True, 12, 8), "#": ("g_object_headers", True, 12, None),
                 "%": ("g_device_groups", True, 12, None), "!": ("g_tag_instances", False, 16, 8)}
WATCH_KINDS = {"u8": ("<B", 1), "u16": ("<H", 2), "u32": ("<I", 4), "i32": ("<i", 4), "u64": ("<Q", 8),
               "i16": ("<h", 2), "f32": ("<f", 4), "f32x2": ("<2f", 8), "f32x3": ("<3f", 12), "unit": ("<i", 4)}
# the kind "unit": the value at the address is an object's handle (its low
# 16 bits the object's index; -1 none), and the watch reads that object's
# centre (+0x30 of the object, three floats) through the object headers
# (g_object_headers's data: 12 bytes an object, the object's address at +8), as
# src/trigger_volumes.cpp's trigger_volume_contains_object tests a unit against a trigger
# volume. With it "player" (below) follows the first player's unit, which
# is another object in each level (object 166 in the second
# campaign level, not the next)
UNIT_HEADERS = "g_object_headers"
UNIT_HEADER_SIZE, UNIT_HEADER_OBJECT, UNIT_CENTRE = 12, 8, 0x30
# An object's vitality and team, as src/damage.cpp's view of an
# object reads them: the maximum body and shield vitality at +0xe4 and
# +0xe8, the body and shield vitality at +0xec and +0xf0 (four floats from
# +0xe4), and a unit's team (a short) at +0x138; the object headers' type
# byte is 0 for a biped and 1 for a vehicle (src/unit_object_type.cpp's
# biped test, src/actor_behavior_vehicle_board.cpp's vehicle test)
OBJECT_VITALITY, OBJECT_TEAM = 0xe4, 0x138
OBJECT_UNIT_TYPES = (0, 1)
OBJECT_MOST = 4096
# names for groups of specs: the render camera (include/camera_storage.h, at
# the start of g_render_view_storage): its point (position) and its first
# vector (forward), three floats each; and the count of the game's sound work calls
# that port/link.py's Windows images keep (a counting
# entry in front of the game's sound update, port_link_work_calls in the
# map; an image without it reads the name as missing)
WATCH_ALIASES = {"camera": ("g_render_view_storage:f32x3", "g_render_view_storage+0xc:f32x3"),
                 # the first player's unit's centre: the players (g_player_records's
                 # data, include/player_queries.h: the unit's handle at +0x2c)
                 "player": ("g_player_records->0x44->0x2c:unit",),
                 "sound-work": ("port_link_work_calls:u32",)}
WATCH_EVERY = 1.0           # seconds between two reads (--watch-every)
WATCH_MOVED = 0.05          # a point that went this far or more in a span moved in it
WATCH_TURNED = 2.0          # a direction that turned this many degrees or more in a span turned in it
WATCH_JUMP = 10.0           # a point that went this far between two reads jumped (a cut, a new view)
WATCH_UNIT = (0.9, 1.1)     # three floats whose length is always in here are a direction
# three floats read as one of these are idle: the render camera holds them
# between two views (the game sets them back before a view of its own, such
# as a menu's), so they are counted apart and left out of the movement
WATCH_IDLE = ([0.0, 0.0, 0.0], [1.0, 0.0, 0.0])


def told_fault(e):
    """A caught fault of an answer's own in words, with the line it came
    from."""
    at = e.__traceback__
    while at is not None and at.tb_next is not None:
        at = at.tb_next
    return "%s: %s%s" % (type(e).__name__, e, "" if at is None else " (%s, line %d)" % (
        at.tb_frame.f_code.co_name, at.tb_lineno))


def watch_specs(specs):
    """--watch's specs, aliases expanded: [(spec, name, [(step, offset)],
    kind)], each step '->', '+' or a record step (WATCH_RECORDS), and the
    specs not understood."""
    got, bad = [], []
    for raw in specs:
        for spec in WATCH_ALIASES.get(raw.strip(), (raw.strip(),)):
            m = WATCH_SPEC_RE.match(spec)
            if not m or (m.group(3) or "u32") not in WATCH_KINDS:
                bad.append(raw)
                continue
            steps = [(k, int(v, 0)) for k, v in WATCH_STEP_RE.findall(m.group(2) or "")]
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
        if any(kind == "unit" for _, _, _, kind in self.specs):
            self.addresses[UNIT_HEADERS] = symbol_address(rows, UNIT_HEADERS)
        for step in sorted(set(k for _, _, steps, _ in self.specs for k, _ in steps if k in WATCH_RECORDS)):
            pool = WATCH_RECORDS[step][0]
            self.addresses[pool] = symbol_address(rows, pool)
        # The record steps' tables too when no watch asks for one
        # (the doors are read through them); one the map lacks is no fault
        for pool in sorted(set(w[0] for w in WATCH_RECORDS.values())):
            if pool not in self.addresses and symbol_address(rows, pool) is not None:
                self.addresses[pool] = symbol_address(rows, pool)
        # And the look stick's settings (LookRule), which no watch asks for
        for name in LOOK_NAMES + CARRIER_NAMES + (NAMED_OBJECTS,):
            if name not in self.addresses and symbol_address(rows, name) is not None:
                self.addresses[name] = symbol_address(rows, name)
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
        for step, offset in steps:
            if step == "->":
                raw = self._read(self.mem, address, 4)
                address = struct.unpack("<I", raw)[0] if raw else 0
                if not address:
                    return None
            elif step in WATCH_RECORDS:
                raw = self._read(self.mem, address, 4)
                address = self.record(step, struct.unpack("<i", raw)[0]) if raw else None
                if not address:
                    return None
            address += offset
        form, size = WATCH_KINDS[kind]
        raw = self._read(self.mem, address, size)
        if raw is None:
            return None
        got = struct.unpack(form, raw)
        if kind == "unit":
            return self.unit_centre(got[0])
        return got[0] if len(got) == 1 else list(got)

    def record(self, step, handle):
        """Where a record step goes (WATCH_RECORDS) from the handle or index
        HANDLE (its low 16 bits): the record, or the address it holds;
        None for -1 or what cannot be read."""
        pool, through, size, held = WATCH_RECORDS[step]
        address = self.addresses.get(pool)
        if address is None or handle == -1:
            return None
        address += self.base - IMAGE_BASE
        raw = self._read(self.mem, address, 4)
        address = struct.unpack("<I", raw)[0] if raw else 0
        if address and through:
            raw = self._read(self.mem, address + 0x44, 4)
            address = struct.unpack("<I", raw)[0] if raw else 0
        if not address:
            return None
        address += size * (handle & 0xffff)
        if held is not None:
            raw = self._read(self.mem, address + held, 4)
            address = struct.unpack("<I", raw)[0] if raw else 0
        return address or None

    def unit_centre(self, handle):
        """The centre of the object whose handle this is, through the
        object headers; None for no object or what cannot be read."""
        headers = self.addresses.get(UNIT_HEADERS)
        if headers is None or handle == -1:
            return None
        address = headers + self.base - IMAGE_BASE
        for offset in (0x44, UNIT_HEADER_SIZE * (handle & 0xffff) + UNIT_HEADER_OBJECT, UNIT_CENTRE):
            raw = self._read(self.mem, address, 4)
            address = struct.unpack("<I", raw)[0] if raw else 0
            if not address:
                return None
            address += offset
        raw = self._read(self.mem, address, 12)
        return list(struct.unpack("<3f", raw)) if raw else None

    def object_address(self, handle):
        """The address of the object whose handle this is (its low 16 bits
        the object's index), through the object headers; None for -1 or
        what cannot be read."""
        headers = self.addresses.get(UNIT_HEADERS)
        if headers is None or handle is None or handle == -1 or self.mem is None:
            return None
        address = headers + self.base - IMAGE_BASE
        for offset in (0x44, UNIT_HEADER_SIZE * (handle & 0xffff) + UNIT_HEADER_OBJECT):
            raw = self._read(self.mem, address, 4)
            address = struct.unpack("<I", raw)[0] if raw else 0
            if not address:
                return None
            address += offset
        raw = self._read(self.mem, address, 4)
        return struct.unpack("<I", raw)[0] or None if raw else None

    def named_object(self, name):
        """The address of the object that is number NAME among those the level's scripts name, or None."""
        table = self.addresses.get(NAMED_OBJECTS)
        if table is None or self.mem is None or not 0 <= name < NAMED_MOST:
            return None
        raw = self._read(self.mem, table + self.base - IMAGE_BASE, 4)
        raw = self._read(self.mem, struct.unpack("<I", raw)[0] + 4 * name, 4) if raw and any(raw) else None
        return self.object_address(struct.unpack("<i", raw)[0]) if raw else None

    def object_type(self, handle):
        """The type byte of the object whose handle this is (objects below),
        or None."""
        headers = self.addresses.get(UNIT_HEADERS)
        if headers is None or handle is None or handle == -1 or self.mem is None:
            return None
        address = headers + self.base - IMAGE_BASE
        for offset in (0x44, UNIT_HEADER_SIZE * (handle & 0xffff) + 3):
            raw = self._read(self.mem, address, 4)
            address = struct.unpack("<I", raw)[0] if raw else 0
            if not address:
                return None
            address += offset
        raw = self._read(self.mem, address, 1)
        return raw[0] if raw else None

    def read_at(self, address, size):
        """SIZE bytes of the run's process at ADDRESS, or None."""
        if self.mem is None or not address:
            return None
        return self._read(self.mem, address, size)

    def objects(self, types=OBJECT_UNIT_TYPES, most=OBJECT_MOST):
        """The objects of the given types (the header's type byte: 0 a
        biped, 1 a vehicle) the object headers hold now: [(index, type,
        object address)]. The headers are a data array (include/
        data_array.h: its count at +0x20, the highest index used at +0x38,
        its elements at +0x44; include/object_dispatch.h: 12 bytes an
        element, its identifier at +0, its type at +3, the object's address
        at +8); an element with identifier 0 or no address holds none."""
        headers = self.addresses.get(UNIT_HEADERS)
        if headers is None or self.mem is None:
            return []
        raw = self._read(self.mem, headers + self.base - IMAGE_BASE, 4)
        pool = struct.unpack("<I", raw)[0] if raw else 0
        head = self._read(self.mem, pool, 0x48) if pool else None
        if head is None:
            return []
        count, high = struct.unpack_from("<i", head, 0x20)[0], struct.unpack_from("<i", head, 0x38)[0]
        data = struct.unpack_from("<I", head, 0x44)[0]
        n = max(0, min(count, high, most))
        rows = self._read(self.mem, data, UNIT_HEADER_SIZE * n) if n and data else None
        if rows is None:
            return []
        got = []
        for i in range(n):
            ident, flags, kind = struct.unpack_from("<hBB", rows, UNIT_HEADER_SIZE * i)
            obj = struct.unpack_from("<I", rows, UNIT_HEADER_SIZE * i + UNIT_HEADER_OBJECT)[0]
            if ident and obj and kind in types:
                got.append((i, kind, obj))
        return got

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


def load_link(path=LINK):
    """port/link.py as a module (port/link.py's link): its reader of the game's
    script threads and bodies from a Windows run's Wine process
    (WindowsSampler, ScriptBodies, write_samples) is used as it is. None
    when the file is not there or lacks that reader."""
    if not os.path.isfile(path):
        return None
    before = sys.dont_write_bytecode
    sys.dont_write_bytecode = True      # no __pycache__ left in port/
    try:
        spec = importlib.util.spec_from_file_location("port_link", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
    except Exception:
        return None
    finally:
        sys.dont_write_bytecode = before
    for name in ("WindowsSampler", "ScriptBodies", "write_samples", "sleep_words"):
        if not hasattr(module, name):
            return None
    return module


SCRIPTS_EVERY = 2.0         # --scripts' default: seconds between two reads of the script threads
SCRIPTS_TIME_BACK = 50          # ticks: a read this far below the one before is the game time set again
SCRIPTS_TIME_BACK_KEPT = 40     # such steps the report keeps
SCRIPT_FAULTS_MOST = 20     # the reader stops after this many faults of its own (the run goes on)
PLACES_REQUEST = "places-request"   # --script-places: the request file, in the run folder


def script_expression(code, t):
    """An expression of link.py's reader (('call', index, evaluator,
    [arguments]), ('script', index, [arguments]), ('global', index),
    ('value', type, value) or ('...',)) in one line: a call by its
    evaluator's name in the image's map (code: link.py's WindowsCode) and
    the function's index, its arguments in brackets."""
    if t[0] == "call":
        fn = code.function(t[2]) if t[2] else None
        head = "%s (function %d)" % (fn[1].split("(")[0].split()[-1] if fn else "?", t[1])
    elif t[0] == "script":
        head = "script %d" % t[1]
    elif t[0] == "global":
        return "global %d" % t[1]
    elif t[0] == "value":
        return "0x%x" % t[2]
    else:
        return "..."
    return head + "[" + ", ".join(script_expression(code, a) for a in t[-1]) + "]" if t[-1] else head


class ScriptReader:
    """--scripts: the game's script threads (with --script-bodies every
    script's body too) read from the run's Wine process every EVERY
    seconds by port/link.py's own reader (WindowsSampler: the game time,
    each thread's script, its sleep, what each frame evaluates and the
    innermost frame's expression: what a waiting thread tests each tick),
    through the memory the watcher has open; the process is never stopped.
    The rows go to the run folder as link.py writes them (scripts.tsv,
    samples.tsv, script-bodies.txt), and the report says which scripts ran
    when and what each thread did at the last read. A fault of the
    reader's own ends the reading, not the run."""

    def __init__(self, link, map_file, every=SCRIPTS_EVERY, bodies=False, live=None, places=None):
        from pathlib import Path
        self.link, self.every, self.live = link, every, live
        # --script-places: each read also asks the
        # Windows start-up for every thread's place, through a request file
        # in the run folder (link.py's WindowsPlaceRequests; the run's
        # environment names it, places_setting), so a read's rows give
        # each thread where it was; the answer is taken by poll() between
        # reads, so no read waits for it
        self.requests, self.places_setting = None, None
        if places and hasattr(link, "WindowsPlaceRequests") and hasattr(link, "WINDOWS_PLACES_FILE_SETTING"):
            self.requests = link.WindowsPlaceRequests(places, os.path.join(os.path.dirname(places), "stderr.txt"))
            self.places_setting = link.WINDOWS_PLACES_FILE_SETTING
        more = {"requests": self.requests} if self.requests is not None else {}
        self.sampler = link.WindowsSampler(Path(map_file), every, None, (),
                                           link.ScriptBodies(None) if bodies else None, **more)
        self.moved, self.faults, self.fault, self.shown = False, 0, None, {}
        if live and os.path.exists(live):
            os.unlink(live)         # a run started again begins its rows anew
        self.problem = None if self.sampler.script_addrs else \
            "the image's map lacks the script runtime's globals (%s)" % ", ".join(link.SCRIPT_GLOBALS)

    def environment(self, env):
        """The run's setting that names the request file (--script-places),
        as the Windows program sees the path; nothing without requests."""
        if self.requests is not None:
            if os.path.exists(str(self.requests.file)):
                os.unlink(str(self.requests.file))      # a request left by a run before
            env[self.places_setting] = wine_path(str(self.requests.file))
        return env

    def finish(self, pid):
        """After the program's end: the request still out is answered or
        dropped (link.py's poll with last), and its file goes."""
        if self.requests is None:
            return
        try:
            self.sampler.poll(pid, last=True)
        except Exception as e:      # the reader's own fault
            self.faults += 1
            self.fault = "%s: %s" % (type(e).__name__, e)
        if os.path.exists(str(self.requests.file)):
            os.unlink(str(self.requests.file))

    def poll(self, watcher, now, second):
        s = self.sampler
        if not s.script_addrs or watcher is None or watcher.mem is None or self.faults >= SCRIPT_FAULTS_MOST:
            return
        if not self.moved:
            s.at(watcher.base)
            self.moved = True
        if self.requests is not None:
            # the answer to the request that is out, before a new read
            try:
                s.poll(watcher.pid)
            except Exception as e:
                self.faults += 1
                self.fault = "%s: %s" % (type(e).__name__, e)
        if not s.due(time.monotonic()):       # the sampler's own clock (port/link.py)
            return
        mem = watcher.mem
        try:
            s.take(lambda address, size: Watcher._read(mem, address, size), round(second, 3))
            if self.live:
                self.note_live(s.samples[-1])
        except Exception as e:      # the reader's own fault: no more reads, the run goes on
            self.faults += 1
            self.fault = "%s: %s" % (type(e).__name__, e)
            s.last = time.monotonic()

    def note_live(self, sample):
        """scripts-live.tsv while the run goes: a row when a thread first
        shows, changes what it evaluates or how it sleeps, or goes (a sleep
        until another tick is no change), so a running run's scripts can be
        read before its end."""
        now = dict((t[0], t) for t in self.threads(sample))
        rows = []
        for idx, t in now.items():
            key = (t[1], t[2], t[4], t[5], "until a tick" if t[3].startswith("until tick") else t[3])
            if self.shown.get(idx) != key:
                self.shown[idx] = key
                rows.append(("%.1f" % sample[0], sample[2][0] if sample[2] else "") + t)
        for idx in [i for i in self.shown if i not in now]:
            del self.shown[idx]
            rows.append(("%.1f" % sample[0], sample[2][0] if sample[2] else "", idx, "", "", "gone", "", ""))
        if rows:
            fresh = not os.path.exists(self.live)
            with open(self.live, "a") as f:
                if fresh:
                    f.write("seconds\tgame time\tthread\tkind\tscript\tsleep\tevaluating (innermost first)\t"
                            "the innermost frame's expression\n")
                for r in rows:
                    f.write("\t".join("" if x is None else str(x) for x in r) + "\n")

    def threads(self, sample):
        """One sample's threads in words: [(thread, kind, script, sleep,
        frames, expression)]."""
        code, link = self.sampler.code, self.link
        _, _, scripts, _ = sample
        if not scripts:
            return []
        gt, threads = scripts
        got = []
        for idx, kind, script, sleep, flags, frames in threads:
            fr = []
            for x in frames:
                if x[0] == "function":
                    fn = code.function(x[2]) if x[2] else None
                    fr.append("%s (function %d)" % (fn[1].split("(")[0].split()[-1] if fn else "?", x[1]))
                elif x[0] == "script":
                    fr.append("script %d" % x[1])
                else:
                    fr.append("a value")
            expr = script_expression(code, frames[0][3]) if frames and len(frames[0]) > 3 else ""
            kinds = link.HS_THREAD_KINDS
            got.append(("0x%08x" % idx, kinds[kind] if kind < len(kinds) else str(kind), script,
                        link.sleep_words(sleep, gt), " <- ".join(fr), expr))
        return got

    def newest(self):
        """The newest read's threads: ([(thread, script, the innermost
        function's index or None, the innermost frame's expression (the
        reader's form) or None, sleep, each frame's function index or None,
        innermost first)], its run second); ([], None) before any read."""
        for sample in reversed(self.sampler.samples):
            if sample[2]:
                got = []
                for idx, kind, script, sleep, flags, frames in sample[2][1]:
                    f0 = frames[0] if frames else None
                    got.append((idx, script, f0[1] if f0 and f0[0] == "function" else None,
                                f0[3] if f0 and len(f0) > 3 else None, sleep,
                                [x[1] if x[0] == "function" else None for x in frames]))
                return got, sample[0]
        return [], None

    def game_time(self):
        """The newest read's game time (ticks), or None before any read."""
        for sample in reversed(self.sampler.samples):
            if sample[2]:
                return sample[2][0]
        return None

    def spans(self):
        """Each script thread's span: [(script, kind, first second, last
        second, reads)] by first second (a thread is a script's while its
        index and script stay the same)."""
        seen = {}
        for sample in self.sampler.samples:
            for idx, kind, script, sleep, frames, expr in self.threads(sample):
                key = (idx, script)
                if key not in seen:
                    seen[key] = [script, kind, sample[0], sample[0], 0]
                seen[key][3] = sample[0]
                seen[key][4] += 1
        return sorted((tuple(v) for v in seen.values()), key=lambda v: (v[2], v[0]))

    def write(self, run_dir):
        """The rows written as link.py writes them; the report's part."""
        from pathlib import Path
        got = {"every": self.every, "reads": len(self.sampler.samples), "problem": self.problem,
               "faults": self.faults, "fault": self.fault, "bodies": self.sampler.bodies is not None}
        if self.requests is not None:
            got["places"] = self.requests.words()
            got["reads with threads"] = sum(1 for x in self.sampler.samples if x[1])
        if self.sampler.samples:
            try:
                got["note"] = self.link.write_samples(Path(run_dir), self.sampler, lambda a: "0x%x" % a,
                                                      lambda fn: False)[0]
            except Exception as e:
                got["note"] = "link.py's writer failed (%s: %s)" % (type(e).__name__, e)
            last = next((s for s in reversed(self.sampler.samples) if s[2]), None)
            got["last second"] = last[0] if last else None
            got["last game time"] = last[2][0] if last else None
            got["last"] = [list(t) for t in self.threads(last)] if last else []
            got["spans"] = [list(s) for s in self.spans()]
            times = [(s[0], s[2][0]) for s in self.sampler.samples if s[2] and s[2][0] is not None]
            got["game time"] = [times[0], times[-1]] if times else None
            # each read whose game time is well below the read before's: a
            # level's start, the end of a scene that sets the time again, or
            # a revert to a checkpoint (the player's death)
            got["game time back"] = [[b[0], a[1], b[1]] for a, b in zip(times, times[1:])
                                     if b[1] < a[1] - SCRIPTS_TIME_BACK][:SCRIPTS_TIME_BACK_KEPT]
        return got


def scripts_text(sc):
    """The report's lines for --scripts."""
    lines = ["", "the script threads (--scripts, every %g s, port/link.py's reader%s): %d reads%s%s" % (
        sc["every"], " with every script's body" if sc.get("bodies") else "", sc["reads"],
        "; %s" % sc["problem"] if sc.get("problem") else "",
        "; the reader's own faults: %d, the last %s" % (sc["faults"], sc["fault"]) if sc.get("faults") else "")]
    if sc.get("note"):
        lines.append("  %s" % sc["note"])
    if sc.get("places"):
        lines.append("  the threads' places asked of the start-up at each read (--script-places): %s; %d reads "
                     "have a row a thread" % (sc["places"], sc.get("reads with threads", 0)))
    if sc.get("game time"):
        (s0, g0), (s1, g1) = sc["game time"]
        lines.append("  the game time: tick %d at %.1f s to tick %d at %.1f s" % (g0, s0, g1, s1))
    if sc.get("game time back"):
        lines.append("  the game time went back (a level's start, a scene's end or a revert): %s" % "; ".join(
            "at %.1f s, tick %d to %d" % tuple(t) for t in sc["game time back"]))
    if sc.get("spans"):
        lines.append("  each script thread (script, kind: from, to, reads):")
        for script, kind, a, b, n in sc["spans"]:
            lines.append("    script %s, %s: %.1f to %.1f s, %d reads" % (script, kind, a, b, n))
    if sc.get("last") is not None and sc.get("last second") is not None:
        lines.append("  at the last read (%.1f s, game time %s), each thread (thread, kind, script, sleep, what "
                     "it evaluates, innermost first; the innermost frame's expression):" % (
                         sc["last second"], sc.get("last game time")))
        for idx, kind, script, sleep, frames, expr in sc["last"]:
            lines.append("    %s %s, script %s, %s: %s%s" % (idx, kind, script, sleep, frames or "nothing",
                                                         "; %s" % expr if expr else ""))
    return lines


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
        for step in steps:
            line, action, words = step[:3]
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
# HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1 the reader reads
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

    drops = True                    # a "drop" line among the steps added is known to the reader

    def __init__(self, path, lines, first_events, then=None, then_raws=(), limit=None):
        self.path, self.lines, self.then, self.then_raws = path, lines, then, list(then_raws)
        with open(path) as f:
            self.count = sum(1 for _ in f)  # the copy's lines so far
        self.seen = 0               # the run's lines looked at
        self.t0 = None              # time.time() when the runtime said it reads the copy
        self.found_at = None        # run second
        self.followed = None        # the runtime said it follows the file
        self.added = 0              # lines added
        self.length = os.path.getsize(path) if os.path.exists(path) else None      # the copy's bytes after the last write
        self.by_others = 0          # lines somebody else added
        self.steps_added = 0
        self.rounds = 0             # rounds of the second script added
        self.later_line = None      # the copy's line at which the second round begins
        self.limit = limit          # no round is added past this script second
        self.problem = None
        self.made = 0               # steps the runtime noted
        self.made_lines = {}        # the copy's line: (time.time() its newest note was seen, notes seen: a
                                    # press has two, its down and its up)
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
        first one's line number. Lines that somebody else added meanwhile (a push made by hand) are counted too: a push is
        judged by its own line's note, and with the count off a push was taken for made before its end, and the move stick
        stayed over."""
        with open(self.path, "rb+") as f:
            if self.length is not None and f.seek(0, os.SEEK_END) != self.length:
                f.seek(self.length)
                more = f.read()
                self.count += more.count(b"\n")
                self.by_others += more.count(b"\n")
                if more and not more.endswith(b"\n"):
                    self.count, self.by_others = self.count + 1, self.by_others + 1
                    f.write(b"\n")
            first = self.count + 1
            f.seek(0, os.SEEK_END)
            f.write("".join(line + "\n" for line in lines).encode())
            f.flush()
            self.length = f.tell()
        self.count += len(lines)
        self.added += len(lines)
        return first

    def play(self, now, steps):
        """Steps chosen now (the view answer's): [(line, action, words,
        note[, time])], added as lines made at once (+0) or at the time
        given (such as "+3r": three of the game's reads after the line
        before); returns the copy's line number of each."""
        got = []
        for step in steps:
            _, action, words, note = step[:4]
            when = step[4] if len(step) > 4 and step[4] else "+0"
            got.append("%s %s%s%s" % (when, action, "".join(" " + w for w in words), "  # " + note if note else ""))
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
            line = int(m.group(2))
            self.made_lines[line] = (when, self.made_lines.get(line, (0, 0))[1] + 1)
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
# level opens with three look tests (port/play's README: the view
# down, then up, then down again; a push of the look stick held 2 s passes
# each), and the game takes the view going the wrong way while a test waits
# as a wish for the other way round: in earlier runs the view turned
# from normal to inverted and back in the middle of a push, and a script of
# fixed seconds met the tests at a bad moment again and again. The view is
# held still between the tests and moves only while one waits, so the
# answer pushes for one view direction at a time, short, and goes on to the
# next only once the view has gone that way and got there (a test still
# waiting when the next push comes the other way takes it as that wish:
# earlier runs): each answer as soon as its test waits. The stick's way for a view direction follows the inversion
# the last answer showed. Then it tries the move stick, and walks once the
# camera's point moves: a square spiral of walks, as port/play's tutorial
# script (the next test wants the player at a place near the start).
LOOK_ORDER = (-1, 1, -1)        # the look tests' view directions: down, up, down
LOOK_PUSH = 2.0                 # seconds a look push is held
LOOK_GAP = 4.0                  # seconds between the end of a push's judging and the next push
LOOK_SETTLE = 1.5               # a push is judged this long after it ends
LOOK_ANSWER = 30.0              # degrees of up-down change that are the view's answer (a 2 s push moved it
                                # 70 to 171 in earlier runs; a scene's camera tilted 6 to 22 in a push)
LOOK_REACH = 20.0               # and the view ends this far up or down, the way asked: there; short of it, the
                                # same push again (the game draws few frames, and a test waits until it is met:
                                # one waited on at -15 degrees, one was met at +21, in earlier runs)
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
                                # earlier runs, and 6 of 8 runs took it as the first test met)
WALK_TRY = 4.0                  # seconds the move stick is pushed to see whether the player walks
WALKED = 0.5                    # the camera's point moved this far in a try: the player walks
WALK_LEGS = (4, 4, 8, 8, 12, 12, 16, 16, 20, 20, 24, 24)   # the spiral's walks (port/play's tutorial script)
WALK_TURN = 0.5                 # seconds of a full turn right after each walk
ANSWER_LINE = 100000            # the answer's steps are noted from this line on (after any script's)
ANSWER_WATCH_EVERY = 0.5        # the camera read this often for the answer (unless --watch-every says)
ANSWER_FRAME_EVERY = 60.0       # a frame kept this often when none is asked for (its notes give the game's pace)

# The look tests judged from the game's own counts (--look-by
# counts, the default with --pad follow). The tests are four (port/play's
# reading of the level's script: up, down, up, down), each
# passing on the unit's pitch at or past the threshold g_player_look_test_pitch (15
# degrees since main's start-up values; hs_player_is_looking_up and
# hs_player_is_looking_down, src/hs_game_evaluators.cpp); the level's global 17 counts
# the answers that fit the normal look and global 18 the inverted ones
# (one set back to 0 as the other counts), and after the fourth, global 17
# at 2 or more is the normal path. A push still held as its test passes
# runs into the next test, and one against the waiting test, and both
# count as inverted (earlier runs on another branch). So the answer taps the look stick for a few of the
# game's reads at a time ("+Nr"), short enough never to carry the view
# past the threshold by more than a read, reads the counts after each tap,
# and holds still once the view is well past the threshold the asked way
# (the test passes as it begins). The camera gives only the stick's way
# and the pace of a tap.
LOOK_COUNTS = ("g_hs_global_values->0x44->0x2174:i32", "g_hs_global_values->0x44->0x217c:i32")
                                # globals 17 and 18: the script globals' pool, global N in slot 0x41d + N, eight
                                # bytes a slot, the value (a short: its low 16 bits) at +4 (port/play's README)
LOOK_ORDER_COUNTED = (1, -1, 1, -1)     # the four tests' view directions: up, down, up, down
LOOK_NORMAL_AT = 2              # global 17 at this or more after the four: the normal path (18 so: inverted)
LOOK_DEFLECT = 0.75             # the look stick's deflection for a tap
LOOK_RATE = 10.0                # degrees a read, first guess (high, so the first taps are short), then learnt
LOOK_APPROACH = 8.0             # taps of more than one read only while the view is short of this the asked way
LOOK_TAP_MOST = 3               # reads at most in a tap
LOOK_HOLD = 30.0                # the view this far the asked way: no tap, the count is waited for
LOOK_TAP_GAP = 0.5              # seconds between a tap's judging and the next
LOOK_TAP_MOVED = 1.0            # degrees a tap must change the pitch to count as moving the view
LOOK_WAY_MOVED = 3.0            # and to show the stick's way: this many, the view not turned (under LOOK_HELD) and
LOOK_WAY_TAPS = 2               # the camera still before it (LOOK_TAP_QUIET), in this many taps in a row (earlier runs'
                                # first batch: a scene's camera, tilting 1 degree with its point still in a tap,
                                # turned the stick's way in the first level's opening); never once a test has
                                # passed the normal way (the counts say the way is right)
LOOK_TAP_QUIET = 1.0            # seconds (or two frame times) the camera held still before a tap, two reads at least
WALK_TRY_READS = 12             # reads of the move stick forward in a walk try (counted mode)
WALKED_LITTLE = 0.15            # a try that moved the point less than this was blocked: a turn before the next
WALK_TRY_TURN = 90.0            # degrees turned between two tries that did not walk
SKIP_EVERY = 5.0                # --skip-scenes: seconds between two A presses (a read each) while no tap has yet
                                # moved the view cleanly and no test has passed (at a load of 150 the
                                # first level's opening took about 1,500 s; port/play saw one A press
                                # end it at its game tick 532)
VIEW_FAR = 10.0                 # a camera point this far from the last kept one is another view (the
                                # render view holds a second view about 57 away on many reads from the second
                                # level's controls on)
VIEW_CONFIRM = 4                # unless this many far reads in a row agree on one place (a cut): kept from then
VIEW_AGREE = 1.0                # (within this of each other)


# --answer-revert: the level's look tests begin again after a
# revert. A player's death in the second level sets the level back to its
# start (the game time from tick 1,092 to 7, then the look tests
# again), and the answers, which had gone on to the device test, waited
# there to the limit. With --answer-revert the view answer reads the game
# time (s_game_time_globals' game_time, include/globals.h) and the level's
# trigger volume count: once a look test has passed in a level, a read of
# the game time this many ticks below the highest since, with the same
# volume count, is a revert in that level; the sticks are let go, the look
# tests are answered again from the first, and the device, follow and
# volume answers begin again (their rows kept). A step back before any test
# passed (a level's start, a scene's end), with another count (another
# level), or once the volume answer has seen another level is not one.
REVERT_SPECS = ("g_game_time_globals->0x8:i32", "g_scenario->0x108:i32")    # the game time, the level's volume count
REVERT_BACK = 50                # ticks below the highest read since the tests began: the level set back
REVERT_MOST = 8                 # reverts answered at most in a run (then the answers stand)


def short16(value):
    """A script global's value as the watch reads it (32 bits): its low 16
    bits, signed; None for no read."""
    if value is None:
        return None
    v = int(value) & 0xffff
    return v - 0x10000 if v >= 0x8000 else v


class ViewKeeper:
    """Which camera reads are the player's view. The render view holds a
    second view far from the player on many reads; a read whose
    point is VIEW_FAR or more from the last kept read is dropped, unless
    VIEW_CONFIRM such reads in a row agree on one place (a cut to a new
    view), which is kept from then on."""

    def __init__(self, camera=(0, 1)):
        self.camera = camera
        self.kept = []          # per sample: True (kept), False (dropped) or None (no camera read, or idle)
        self.last = None        # the newest kept point
        self.pending = []       # the far reads in a row, by sample index
        self.dropped = 0

    def update(self, samples):
        p_col, d_col = self.camera
        while len(self.kept) < len(samples):
            i = len(self.kept)
            v = samples[i][1]
            p, d = v[p_col], v[d_col]
            if p is None or d is None or [p, d] == list(WATCH_IDLE):
                self.kept.append(None)
                continue
            if self.last is None or distance(p, self.last) < VIEW_FAR:
                self.kept.append(True)
                self.last, self.pending = p, []
                continue
            if self.pending and distance(p, samples[self.pending[-1]][1][p_col]) >= VIEW_AGREE:
                self.pending = []
            self.pending.append(i)
            self.kept.append(False)
            self.dropped += 1
            if len(self.pending) >= VIEW_CONFIRM:
                for j in self.pending:
                    self.kept[j] = True
                self.dropped -= len(self.pending)
                self.last, self.pending = p, []

    def ok(self, index):
        return index < len(self.kept) and self.kept[index] is True


class ViewAnswer:
    """The look tests answered from the camera, then the walks. Polled with
    the run's camera reads; plays its steps on the pad (the live pad, or
    lines added to the followed script)."""

    def __init__(self, start, pace=1.0, camera=(0, 1), device=None, counts=None):
        self.start = start          # the pad's second at which it begins
        self.device = device        # a DeviceAnswer (--answer-device): takes over from the spiral near the flag
        self.follow = None          # a FollowAnswer (--answer-follow): takes over once the device answer is done
        self.volume = None          # or a VolumeAnswer (--answer-volume)
        self.level = None           # a LevelAnswer (--answer-level): takes over once the volume answer has seen
                                    # another level
        self.pace = pace            # every time below times this (a test's runs are short)
        self.camera = camera        # where the camera's point and direction are in a watch read
        self.counts = counts        # where globals 17 and 18 are in a watch read (--look-by counts), or None
        self.keeper = ViewKeeper(camera)
        if device is not None:
            device.keeper = self.keeper
        self.seen_counts = None     # globals 17 and 18 as last read
        self.passes = []            # the look tests passed, by the counts: [{run second, way, 17, 18}]
        self.branch = None          # after the four: "normal", "inverted" or "other" (script 67)
        self.tap = None             # a tap or walk try in reads (counted mode): {kind, line, began, ...}
        self.look_rate = LOOK_RATE
        self.turn_rate = 8.0        # degrees a read of a turn at LOOK_DEFLECT (learnt)
        self.turn_sign = 1.0
        self.tries_in_place = 0     # walk tries since the last that moved the point at all
        self.skip = False           # --skip-scenes: the A button for a read every SKIP_EVERY until the view answers
        self.skip_next, self.skips, self.control_seen = 0.0, 0, False
        self.frame_time = 0.0       # the newest time between two frames (set by the run's loop)
        self.phase = "waiting"      # waiting, look, try, walk, device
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
        self.revert_cols = None     # --answer-revert: where the game time and the volume count are in a read
        self.reverts = []           # [{run second, game time from, to, volume count, phase, ...}] answered
        self.time_high = None       # the highest game time read since the tests began (or the last revert)
        self.level_count = None     # the volume count when a look test first passed: the tests' level
        self.revert_off = None      # why reverts are no longer looked for (another level), or None
        self.revert_pending = None  # [run second, game time before, lowest since] of a step back not yet judged
        self.resume = None          # --saves-from: the trigger volume count of the level the save is of; the level
                                    # answer begins there, or in another once it has been there
                                    # RESUME_OTHER seconds after the menus' script
        self.menu_count = None      # the first volume count read: the menus' own
        self.resume_other = None    # [count, run second first read] of another level there

    def _resumed(self, pad, now, second, samples):
        """A run from a kept save: nothing until the first script is over
        and the level is there, then the level answer alone."""
        level = self.level
        if self.phase == "waiting":
            count = level.watch_value(VOLUME_COUNT_SPEC)
            if self.menu_count is None:
                self.menu_count = count
            if pad.second(now) < self.start:
                return
            if count != self.resume:
                if not count or count == self.menu_count:
                    self.resume_other = None
                    return
                if self.resume_other is None or self.resume_other[0] != count:
                    self.resume_other = [count, second]
                if second - self.resume_other[1] < RESUME_OTHER:
                    return
                level.ways_here(count)
            self.phase, level.keeper = "level", self.keeper
            level.begin_resumed(second)
        if level.problem is not None:
            return
        try:
            level.poll(self, pad, now, second, samples)
        except Exception as e:
            level.problem = "the level answer stopped at run second %.0f: %s" % (second, told_fault(e))

    def _step(self, pad, now, steps, note):
        """STEPS [(action, words[, time])] played now (a time such as
        "+3r" with a followed script); returns their lines."""
        got = []
        if 0.0 < self.frame_time < STEP_READ_TICKS / 30.0:
            steps = [step_in_ticks(step) for step in steps]
        for step in steps:
            self.line += 1
            got.append((self.line, step[0], step[1], note) + tuple(step[2:3]))
        lines = pad.play(now, got)
        for line in lines:
            self.notes[line] = note
        return lines

    def window(self, samples, a, b):
        """The camera's reads from run second A to B that are not idle:
        [(second, point, direction)]."""
        p, d = self.camera
        self.keeper.update(samples)
        return [(s, v[p], v[d]) for i, (s, v) in enumerate(samples) if a <= s <= b and self.keeper.ok(i)]

    def newest(self, samples, after=None):
        """The newest kept camera read (at or after AFTER): (second, point,
        direction) or None."""
        p, d = self.camera
        self.keeper.update(samples)
        for i in range(len(samples) - 1, -1, -1):
            s, v = samples[i]
            if after is not None and s < after:
                return None
            if self.keeper.ok(i):
                return s, v[p], v[d]
        return None

    def read_counts(self, samples):
        """Globals 17 and 18 as newest read: (second, 17, 18) or None."""
        a, b = self.counts
        for s, v in reversed(samples):
            if v[a] is not None and v[b] is not None:
                return s, short16(v[a]), short16(v[b])
        return None

    def note_counts(self, samples):
        """Takes the counts' changes since the last read as tests passed."""
        got = self.read_counts(samples)
        if got is None:
            return
        s, g17, g18 = got
        if self.seen_counts is None:
            self.seen_counts = (g17, g18)
            return
        o17, o18 = self.seen_counts
        if (g17, g18) == (o17, o18):
            return
        def rose(new, old):
            # a count that went up, or was set back and counted again
            return new - old if new >= old else max(new, 0)

        normal, inverted = rose(g17, o17), rose(g18, o18)
        self.seen_counts = (g17, g18)
        for way, n in (("normal", normal), ("inverted", inverted)):
            for _ in range(n):
                self.passes.append({"run second": round(s, 1), "way": way, "17": g17, "18": g18,
                                    "asked": "up" if self._asked() > 0 else "down"})
                self.answers += 1
        if not normal and not inverted:
            self.passes.append({"run second": round(s, 1), "way": "set back", "17": g17, "18": g18, "asked": None})

    def _asked(self):
        return LOOK_ORDER_COUNTED[min(self.answers, len(LOOK_ORDER_COUNTED) - 1)]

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

    def note_revert(self, pad, now, second, samples):
        """--answer-revert: whether the newest read shows a revert in the
        level of the look tests (REVERT_SPECS); if so the answers begin
        again from the first look test, and True."""
        if self.revert_cols is None or self.revert_off or not samples:
            return False
        if self.volume is not None and self.volume.state == "another level":
            self.revert_off = "the volume answer saw another level at run second %.0f" % second
            return False
        tc, cc = self.revert_cols
        s, v = samples[-1]
        t, count = v[tc], v[cc]
        if t is None:
            return False
        if self.answers > 0 and self.level_count is None and count is not None:
            self.level_count = count
        pending = self.revert_pending
        if pending is None:
            if self.time_high is None or t >= self.time_high:
                self.time_high = t
            elif t <= self.time_high - REVERT_BACK:
                if self.answers == 0 or self.level_count is None:
                    # before any test passed here: a level's start or a
                    # scene's end
                    self.time_high = t
                else:
                    self.revert_pending = [s, self.time_high, t]
            return False
        # judged once the game time runs on from its low (a level's load
        # holds it), by the volume count then
        if t < pending[2]:
            pending[2] = t
            return False
        if t == pending[2] or count is None:
            return False
        self.revert_pending = None
        if t >= pending[1]:
            self.time_high = t
            return False            # a read out of turn: no step back after all
        s, high, low = pending
        self.time_high = t
        if count != self.level_count:
            self.revert_off = "the game time went back at run second %.0f with %d trigger volumes (the tests' " \
                              "level has %d): another level" % (s, count, self.level_count)
            return False
        if len(self.reverts) >= REVERT_MOST:
            self.revert_off = "%d reverts answered" % REVERT_MOST
            return False
        entry = {"run second": round(s, 1), "game time from": high, "game time to": low, "judged at": round(second, 1),
                 "volume count": count, "phase": self.phase, "look answers": self.answers,
                 "device": self.device.state if self.device else None,
                 "volume": self.volume.state if self.volume else None}
        self.reverts.append(entry)
        self._step(pad, now, [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])],
                   "a revert: the sticks let go, the look tests again")
        self.rows.append({"run second": round(s, 1), "phase": "revert", "answered": None,
                          "what": "the game time went back from tick %d to %d in the tests' level (%d trigger "
                                  "volumes), in the %s phase: a revert; the look tests again" % (
                                      high, low, count, self.phase)})
        # the level's state at its start: the answers' own state too (the
        # game's look and turn rates, learnt, are kept)
        self.seen_counts, self.answers, self.target, self.branch = None, 0, LOOK_ORDER[0], None
        self.tap, self.push, self.unmoved, self.extra, self.leg = None, None, 0, 0, 0
        self.tries_in_place, self.walked_at, self.inverted, self.evidence, self.view_seen = 0, None, False, False, \
            False
        for name in ("need_turn", "holding", "unmoved_taps", "against", "way_known"):
            setattr(self, name, getattr(ViewAnswer, name))
        self.skip_next, self.control_seen = second, False
        self.phase, self.next_at, self.time_high, self.level_count = "look", second, t, None
        for after in (self.device, self.follow, self.volume):
            if after is not None:
                after.restart(second)
        return True

    def poll(self, pad, now, second, samples):
        if not pad.ready:
            return
        if self.resume is not None:
            self._resumed(pad, now, second, samples)
            return
        if self.note_revert(pad, now, second, samples):
            return
        if self.device and self.phase == "walk" and self.device.near(samples, second):
            # near the flag: the spiral stops, and the device answer goes
            # to the control
            self._step(pad, now, [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])],
                       "the spiral stops near flag %d: the device answer" % DEVICE_FLAG)
            self.push, self.phase = None, "device"
            self.device.enter(second)
        if self.phase == "device":
            self.device.poll(self, pad, now, second, samples)
            if self.device.state in ("gave up", "not a control"):
                self.phase, self.next_at = "walk", second
                if self.device.state == "gave up":
                    self.device.state = "waiting"
            elif self.device.state == "done":
                # the device test answered: after the guide, or into a
                # trigger volume
                after = self.follow or self.volume
                if after is not None and after.problem is None:
                    after.keeper = self.keeper
                    try:
                        after.poll(self, pad, now, second, samples)
                    except Exception as e:
                        # a fault of the answer's own ends it, not the
                        # run; the report gives it
                        after.problem = "the %s answer stopped at run second %.0f: %s" % (
                            "volume" if after is self.volume else "follow", second, told_fault(e))
                level = self.level
                if after is self.volume and level is not None and level.problem is None and \
                        after.state == "another level":
                    level.keeper = self.keeper
                    try:
                        level.poll(self, pad, now, second, samples)
                    except Exception as e:
                        level.problem = "the level answer stopped at run second %.0f: %s" % (
                            second, told_fault(e))
            return
        if self.counts is not None:
            self.note_counts(samples)
        if self.phase == "waiting":
            if pad.second(now) < self.start:
                return
            self.phase, self.next_at = "look", second
        if self.counts is not None and self.phase in ("look", "try"):
            self._counted(pad, now, second, samples)
            return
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

    # --look-by counts: the four tests by the game's counts, then walk tries
    # in reads with a turn between two that did not walk

    def _counted(self, pad, now, second, samples):
        if self.skip and self.phase == "look" and not self.control_seen and not self.passes and \
                second >= self.skip_next:
            # a scene the game lets the player skip ends at an A press: one
            # a read long every SKIP_EVERY, until a tap has moved the
            # player's own view (A then jumps)
            self._step(pad, now, [("press", ["a-button", "1r"])], "a scene's skip: the A button for a read")
            self.skips += 1
            self.skip_next = second + SKIP_EVERY * self.pace
        if self.tap is not None:
            t = self.tap
            seen = getattr(pad, "made_lines", {}).get(t["line"])
            if t["ended"] is None:
                if seen and seen[1] >= 1:
                    t["ended"] = second - max(0.0, now - seen[0])
                elif second - t["began"] > DEVICE_LOST:
                    t["ended"] = second
                else:
                    return
            settle = max(DEVICE_SETTLE, 2.0 * self.frame_time)
            if second < t["ended"] + settle:
                return
            after = self.newest(samples, t["ended"] + settle)
            if after is None and second < t["ended"] + settle + DEVICE_LOST:
                return
            self.tap = None
            self._judge_tap(t, after, second)
            return
        if second < self.next_at:
            return
        if self.phase == "look":
            if self.answers < len(LOOK_ORDER_COUNTED):
                self._tap_look(pad, now, second, samples)
                return
            g17, g18 = self.seen_counts
            self.branch = "normal" if g17 >= LOOK_NORMAL_AT else "inverted" if g18 >= LOOK_NORMAL_AT else "other"
            if self.branch != "other":
                # the level sets the player's look normal or inverted (the
                # stick's way from then on)
                self.inverted = self.branch == "inverted"
            self.rows.append({"run second": round(second, 1), "phase": "look", "answered": self.branch != "other",
                              "what": "the four look tests passed (globals 17 and 18 at %d and %d): %s" % (
                                  g17, g18, {"normal": "the normal path",
                                             "inverted": "the look set inverted",
                                             "other": "neither at %d: the other branch (script 67)" %
                                                      LOOK_NORMAL_AT}[self.branch])})
            self.phase = "try"
        r = self.newest(samples)
        if r is None:
            return
        if self.tries_in_place and self.need_turn:
            reads = max(1, min(12, int(round(WALK_TRY_TURN / max(self.turn_rate, 0.5)))))
            x = self.turn_sign * LOOK_DEFLECT       # the stick right turns the view right
            lines = self._step(pad, now, [("stick", ["right", "%.2f" % x, "0"]),
                                          ("stick", ["right", "0", "0"], "+%dr" % reads)],
                               "a turn right of %d reads between two walk tries" % reads)
            self.need_turn = False
            self.tap = {"kind": "turn", "line": lines[-1] if lines else None, "began": second, "ended": None,
                        "reads": reads, "before": r, "stick": x}
            return
        lines = self._step(pad, now, [("stick", ["left", "0", "1"]),
                                      ("stick", ["left", "0", "0"], "+%dr" % WALK_TRY_READS)],
                           "a walk tried (%d reads)" % WALK_TRY_READS)
        self.tap = {"kind": "try", "line": lines[-1] if lines else None, "began": second, "ended": None,
                    "reads": WALK_TRY_READS, "before": r, "stick": 1}

    need_turn = False
    holding = None
    unmoved_taps = 0
    against = 0         # clean taps in a row that moved the view against the stick's way taken
    way_known = False   # a test passed the normal way: the stick's way is not turned over again

    def _tap_look(self, pad, now, second, samples):
        r = self.newest(samples)
        if r is None:
            return
        want = self._asked()
        there = angles(r[2])[0] * want
        if there >= LOOK_HOLD:
            # well past the threshold the asked way: the test passes as it
            # begins, with no stick held
            if self.holding is None:
                self.holding = second
                self.rows.append({"run second": round(second, 1), "phase": "look", "answered": None,
                                  "what": "look test %d: the view %.0f degrees %s, held for the count" % (
                                      self.answers + 1, abs(there), "up" if want > 0 else "down")})
            self.next_at = second + LOOK_TAP_GAP * self.pace
            return
        self.holding = None
        if there >= LOOK_APPROACH or self.unmoved_taps:
            reads = 1
        else:
            reads = max(1, min(LOOK_TAP_MOST, int((LOOK_APPROACH - there) / max(self.look_rate, 0.5))))
        y = want * (-1 if self.inverted else 1) * LOOK_DEFLECT
        lines = self._step(pad, now, [("stick", ["right", "0", "%.2f" % y]),
                                      ("stick", ["right", "0", "0"], "+%dr" % reads)],
                           "look test %d: the view %s, a tap of %d reads" % (
                               self.answers + 1, "up" if want > 0 else "down", reads))
        self.tap = {"kind": "look", "line": lines[-1] if lines else None, "began": second, "ended": None,
                    "reads": reads, "before": r, "want": want, "stick": y, "answers": self.answers,
                    "quiet": self._quiet(samples, second)}

    def _quiet(self, samples, second):
        """Whether the camera held still (its point, up-down and turn) for
        LOOK_TAP_QUIET before SECOND, with two reads at least (taps come
        a second or two apart: the window is the time since the last)."""
        got = self.window(samples, second - max(LOOK_TAP_QUIET * self.pace, 2.0 * self.frame_time), second)
        if len(got) < 2:
            return False
        p0, d0 = got[0][1], got[0][2]
        return all(distance(p0, p) < 0.05 and abs(turn(d0, d)[0]) < LOOK_HELD and abs(turn(d0, d)[1]) < LOOK_HELD
                   for _, p, d in got)

    def _judge_tap(self, t, after, second):
        before, kind = t["before"], t["kind"]
        row = {"run second": round(t["began"], 1), "phase": kind, "stick": 1 if t["stick"] > 0 else -1,
               "answered": None}
        gap = LOOK_TAP_GAP
        if kind == "look":
            row["what"] = "look test %d: the view %s, %d reads" % (t["answers"] + 1, "up" if t["want"] > 0 else
                                                                   "down", t["reads"])
            row["answered"] = self.answers > t["answers"]
            if row["answered"]:
                row["way"] = ", ".join(p["way"] for p in self.passes[-(self.answers - t["answers"]):])
            if after is not None:
                change = angles(after[2])[0] - angles(before[2])[0]
                moved = distance(before[1], after[1])
                row.update({"up-down change": round(change, 1), "moved": round(moved, 2)})
                turned = abs(turn(before[2], after[2])[1])
                row["turned"] = round(turned, 1)
                if moved < LOOK_STILL and abs(change) >= LOOK_TAP_MOVED:
                    self.view_seen, self.unmoved_taps = True, 0
                    way = (change > 0) != (t["stick"] > 0)
                    clean = abs(change) >= LOOK_WAY_MOVED and turned < LOOK_HELD and t.get("quiet")
                    if clean and way != self.inverted and not self.way_known:
                        self.against += 1
                        if self.against >= LOOK_WAY_TAPS:
                            self.inverted, self.against = way, 0
                            row["way"] = ((row.get("way") or "") + "; " if row.get("way") else "") + \
                                "the stick's way %s" % ("inverted" if way else "normal")
                    elif clean:
                        self.against = 0
                    if clean and way == self.inverted:
                        self.evidence = self.control_seen = True
                        if abs(angles(after[2])[0]) < 80.0:
                            self.look_rate = max(1.0, min(40.0, 0.5 * self.look_rate +
                                                          0.5 * abs(change) / t["reads"]))
                else:
                    self.unmoved_taps += 1
            if row["answered"] and "normal" in (row.get("way") or ""):
                self.way_known = True
            else:
                self.unmoved_taps += 1
            if self.unmoved_taps:
                gap = 2.0 * LOOK_TAP_GAP + self.frame_time
        elif kind == "turn":
            row["what"] = "a turn right of %d reads between two walk tries" % t["reads"]
            if after is not None:
                got = turn(before[2], after[2])[1]
                row["turned"] = round(got, 1)
                if abs(got) >= 0.5:
                    if got > 0:
                        self.turn_sign = -self.turn_sign
                    self.turn_rate = max(1.0, min(60.0, 0.5 * self.turn_rate + 0.5 * abs(got) / t["reads"]))
        else:
            moved = distance(before[1], after[1]) if after is not None else 0.0
            walked = moved >= WALKED
            row.update({"what": "a walk tried (%d reads)" % t["reads"], "answered": walked, "moved": round(moved, 2)})
            if walked:
                self.phase, self.walked_at, self.tries_in_place = "walk", round(t["began"], 1), 0
                self.push, gap = None, 0.0
            else:
                self.tries_in_place += 1
                self.need_turn = True
        self.rows.append(row)
        self.next_at = second + gap * self.pace

    def summary(self):
        looks = [r for r in self.rows if r["phase"] == "look" and r.get("stick") is not None]
        return {"phase at the end": self.phase, "look answers": self.answers, "look pushes": len(looks),
                "look by": "counts" if self.counts is not None else "camera", "passes": self.passes,
                "branch": self.branch, "second-view reads dropped": self.keeper.dropped,
                "skip presses": self.skips if self.skip else None,
                "walk tries": sum(1 for r in self.rows if r["phase"] == "try"),
                "walks from run second": self.walked_at,
                "spiral walks": sum(1 for r in self.rows if r["phase"] == "walk"),
                "inverted at the end": self.inverted, "rows": self.rows,
                "reverts": self.reverts if self.revert_cols is not None else None,
                "reverts off": self.revert_off,
                "device": dict(self.device.summary(), rows=self.device.rows) if self.device else None,
                "follow": dict(self.follow.summary(), rows=self.follow.rows) if self.follow else None,
                "volume": dict(self.volume.summary(), rows=self.volume.rows) if self.volume else None,
                "level": dict(self.level.summary(), rows=self.level.rows) if self.level else None}


# --answer-device: the tutorial's device test, answered from the run's
# reads. Once the place test is met (the player within 2.5 of the level's
# cutscene flag 1), the second level's tutorial waits for a device group's
# value to read 1.0 (port/play's README: group 6, set by the
# level's only control, object 79, an object header of type 8; flag 1 is
# 0.49 from it, in front of it). The game takes a control as the action
# button's target (player_interaction_consider_control, src/player_interaction.cpp) when a segment
# one unit long from the player's eyes along its aim meets the control's
# bounding sphere (segment_intersects_sphere: its centre at +0x30 of the object, its
# radius at +0x3c), from the control's front (control_is_usable_from_direction,
# src/devices.cpp). So the harness stops the spiral once the camera is near
# flag 1, walks to a point in front of the control (along its forward
# vector, +0x70 of the object, laid flat), turns the view onto the
# control's centre, and presses the action button, until the group reads
# 1.0. The control can be used only while its position group reads 1.0
# (device_can_be_operated): until then the player waits in front of it, facing
# it. Each push is timed
# in the game's reads ("+3r": three reads after the line before, port/
# runtime's gamepad_script.c), so it lasts the same number of frames at any
# pace, and is judged from the camera once the runtime has noted its end;
# how far a read of the turn and walk sticks goes is learnt as it goes.
DEVICE_OBJECT = 79              # the control's object index (port/play's README)
DEVICE_GROUP = 6                # the device group it sets, which the tutorial waits for
DEVICE_FLAG = 1                 # the cutscene flag the place test measures from
DEVICE_TYPE = 8                 # an object header's type for a control (object_try_get's mask 0x100)
DEVICE_NEAR = 6.0               # the spiral stops once the camera is this near the flag (flat; the test: 2.5).
                                # The flag is about 5.4 from the player's start, so the device answer takes over
                                # as the walk begins: 5 runs of 5 set the group (with 2.0 the
                                # spiral took 1 to 54 walks, and once never came near)
DEVICE_STAND = (0.75, 0.6, 0.45)    # stand points' flat distance from the control's centre, toward the flag
DEVICE_SIDES = (0.0, 25.0, -25.0, 90.0, -90.0, 180.0)   # and their turn about the centre (degrees), once each
                                    # distance has failed (earlier runs: from the flag's side, within
                                    # 0.22 to 0.85 of the centre, 88 and 113 presses set nothing)
DEVICE_FORWARD_FLAT = 0.3       # the control's forward vector laid flat is this long or longer: the stand points
                                # are along it (its front; the level's control: 0.71, tilted 45 degrees down)
DEVICE_AT = 0.2                 # within this of the stand point: there
DEVICE_SIDE_THERE = 45.0        # blocked near the control counts as there only this near the stand point's side
                                # (degrees about the control's centre)
DEVICE_CLEAR = 0.6              # a way to the stand point that passes this near the control's centre goes round
DEVICE_ROUND = 1.0              # it, at this far from the centre,
DEVICE_ROUND_STEP = 60.0        # this many degrees at a time
DEVICE_REACH = 1.1              # blocked this near the control's centre: there too
DEVICE_AIM = 15.0               # degrees: a walk only once the view points this near the stand point
DEVICE_FACE = 6.0               # degrees of turn from the control's centre for a use
DEVICE_PITCH = 8.0              # degrees up or down from it
DEVICE_TURN_READS = 6           # the most reads of a turn push, of an up-down push
DEVICE_WALK_READS = 8           # of a walk push
# The answers count their pushes and presses in the game's reads of
# the gamepad, one a frame. With every frame drawn a frame is 2 of the game's
# ticks or more; with few of them drawn (HALO2_PORT_DRAW_FRAMES) it is about
# one, and the action button held for 4 reads at the second level's control
# was too short for the game: two such runs pressed it 69 and 33 times and
# never set the device. So while frames come faster than
# STEP_READ_TICKS ticks each, a step's reads are given as that many ticks.
STEP_READ_TICKS = 2
DEVICE_DEAD = 0.275             # where the stick's dead zone ends
DEVICE_DEFLECT = 0.75           # the turn and up-down pushes' stick deflection to begin with (a quarter turns
                                # nothing, half 9.5 degrees a second, full 58 in 0.55 s: port/play)
DEVICE_STUCK = 0.03             # a walk push that moved the point less than this was blocked
DEVICE_USES = 3                 # action presses at one stand point before the next
DEVICE_PRESS_READS = 4          # reads the action button is held
DEVICE_SETTLE = 0.6             # seconds after a push's end before it is judged (and 2 frame times)
DEVICE_LOST = 20.0              # a push whose end the runtime has not noted after this long is judged anyway
DEVICE_WAIT_STEP = 60.0         # seconds waited at one stand point for the control to be switched on before the
                                # next, nearer one (earlier runs: three runs waited 720 to 800 s 0.82
                                # to 0.93 from the centre, on its front, and it never came on; every switch-on
                                # came within 0.72)
DEVICE_GIVE_UP = 90.0           # seconds without coming 0.2 nearer the stand point: back to the spiral
DEVICE_AGAIN = 60.0             # and the spiral goes on this long at least before the next try
DEVICE_SET = 0.99               # the group's value read as set
DEVICE_ROW_KEYS = ("run second", "what", "answered", "turned", "up-down change", "moved", "to the stand point",
                   "to the control", "to the flag", "view on forward", "group", "position")


def device_specs(obj=DEVICE_OBJECT, group=DEVICE_GROUP, flag=DEVICE_FLAG):
    """The watches the device answer reads, by role: the flag's place (the
    scenario's cutscene flags at +0x1e4 of g_scenario, 0x38 bytes each, the
    place at +0x24), the control's header type and its object's bounding
    centre, radius, place and forward vector, its flags, its two group
    handles (+0x130 and +0x13c, src/devices.cpp's s_device; a handle's low
    16 bits are the group's index) and its control flags (+0x1cc, src/
    devices.cpp's s_control), and the group's flags and value (12-byte
    records, the flags at +2 and the value at +4, src/devices.cpp's
    s_device_group); the object headers are 12 bytes, the type at +3 and
    the object at +8 (include/object_dispatch.h)."""
    header = 12 * obj
    thing = "g_object_headers->0x44->0x%x" % (header + 8)
    return {"flag": "g_scenario->0x1e4->0x%x:f32x3" % (0x24 + 0x38 * flag),
            "type": "g_object_headers->0x44->0x%x:u8" % (header + 3),
            "centre": thing + "->0x30:f32x3", "radius": thing + "->0x3c:f32", "place": thing + "->0x64:f32x3",
            "forward": thing + "->0x70:f32x3", "device flags": thing + "->0x12c:u32",
            "position group": thing + "->0x130:i32", "power group": thing + "->0x13c:i32",
            "control flags": thing + "->0x1cc:u32",
            "group flags": "g_device_groups->0x44->0x%x:u16" % (2 + 12 * group),
            "group": "g_device_groups->0x44->0x%x:f32" % (4 + 12 * group)}


def group_spec(handle, field=4, kind="f32"):
    """A device group's field by its handle (the record's index in its low
    16 bits): the value (+4) or the flags (+2, u16); None for no group."""
    if handle is None or handle == -1 or handle == 0xffffffff:
        return None
    return "g_device_groups->0x44->0x%x:%s" % (field + 12 * (int(handle) & 0xffff), kind)


def flat(a, b):
    return ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** 0.5


def passes_near(a, b, c, clear):
    """Whether the flat segment from A to B passes within CLEAR of C."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = dx * dx + dy * dy
    t = 0.0 if n == 0 else max(0.0, min(1.0, ((c[0] - a[0]) * dx + (c[1] - a[1]) * dy) / n))
    return flat([a[0] + t * dx, a[1] + t * dy], c) < clear


def bearing(a, b):
    """The turn angle (degrees, as angles() gives it) from point A toward B."""
    import math
    return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))


def off(a, b):
    """B - A in degrees, the short way round."""
    return (b - a + 180.0) % 360.0 - 180.0


def stand_point(centre, flag, reach, side=0.0):
    """The point REACH (flat) from the control's centre toward the flag,
    turned SIDE degrees about the centre, at the centre's height."""
    import math
    a = math.radians(bearing(centre, flag) + side)
    return [centre[0] + reach * math.cos(a), centre[1] + reach * math.sin(a), centre[2]]


class DeviceAnswer:
    """The device test answered from the reads (--answer-device): driven by
    ViewAnswer once the spiral brings the camera near the flag. COLS are
    the watch columns by role (device_specs()'s, and the camera's 'point'
    and 'direction')."""

    def __init__(self, cols, obj=DEVICE_OBJECT, group=DEVICE_GROUP, near_flag=DEVICE_NEAR):
        self.init_args = (cols, obj, group, near_flag)     # restart() makes the answer anew from these
        self.cols, self.obj, self.group = cols, obj, group
        self.near_flag = near_flag  # the spiral hands over this near the flag (--device-near)
        self.state = "waiting"      # waiting, go, face, use, done, gave up, not a control
        self.push = None
        self.turn_rate, self.turn_sign, self.turn_deflect = 8.0, 1.0, DEVICE_DEFLECT
        self.pitch_rate, self.pitch_sign, self.pitch_deflect = 6.0, 1.0, DEVICE_DEFLECT
        self.walk_rate = 0.1
        self.blocked, self.sidesteps = 0, 0
        self.stand, self.uses, self.presses = 0, 0, 0
        self.best, self.best_at = None, None
        self.entered, self.entries, self.left_at = None, 0, None
        self.set_at, self.first_group, self.highest = None, None, None
        self.indices = None         # the control's position and power group indices as first read
        self.problem = None
        self.rows = []
        self.watcher = None         # the run's Watcher: the position group's value is read through it by the
                                    # handle the control holds (device_can_be_operated: the control can be used only
                                    # while that value is 1.0)
        self.position_specs = None
        self.position = None        # the position group's value and flags, newest
        self.position_changes = []  # [(run second, value)] as it changed
        self.usable_at = None       # run second the control was first usable (device_can_be_operated's tests)
        self.waiting, self.waited = None, 0.0   # waiting in front of it until it is usable: since, and in all
        self.last_second = 0.0

    def read(self, samples, after=None):
        """The newest read with the camera (not idle) and the control's
        centre and the flag, at or after AFTER: {role: value, 'second'}."""
        c = self.cols
        keeper = getattr(self, "keeper", None)
        if keeper is not None:
            keeper.update(samples)
        for k in range(len(samples) - 1, -1, -1):
            s, v = samples[k]
            if after is not None and s < after:
                return None
            r = dict((role, v[i]) for role, i in c.items())
            if r["point"] is None or r["direction"] is None or [r["point"], r["direction"]] == list(WATCH_IDLE):
                continue
            if keeper is not None and not keeper.ok(k):
                continue        # the render view's second view, far from the player
            if r.get("centre") is None or r.get("flag") is None:
                continue
            r["second"] = s
            return r
        return None

    def restart(self, second):
        """--answer-revert: the answer begins again as it was made (the
        level was set back), its rows, its run's watcher and view keeper
        kept, with a row that says so."""
        kept = dict((k, getattr(self, k)) for k in ("rows", "watcher", "keeper") if hasattr(self, k))
        restarts = getattr(self, "restarts", 0) + 1
        state = self.state
        type(self).__init__(self, *self.init_args)
        for k, v in kept.items():
            setattr(self, k, v)
        self.restarts = restarts
        self.rows.append({"run second": round(second, 1), "what": "a revert (the answer was %s): begun again" % state})

    def near(self, samples, second):
        """Whether the spiral should stop: the newest read has the camera
        near the flag, the group not yet set, and the spiral has gone on
        long enough since the last try."""
        if self.state in ("done", "not a control"):
            return False
        if self.left_at is not None and second - self.left_at < DEVICE_AGAIN:
            return False
        r = self.read(samples)
        return bool(r) and flat(r["point"], r["flag"]) <= self.near_flag

    def usable(self, r):
        """control_is_usable_from_direction's and device_can_be_operated's tests that the reads
        give: the position group's value 1.0, the power group not both
        flags 1 and 2, the device not flag 2."""
        if not self.position or self.position[0] is None:
            return None
        flags = r.get("group flags")
        dev = r.get("device flags")
        return self.position[0] == 1.0 and not (flags is not None and flags & 3 == 3) and \
            not (dev is not None and dev & 2)

    def enter(self, second):
        self.state, self.entered, self.entries = "go", second, self.entries + 1
        self.best, self.best_at, self.blocked, self.push = None, second, 0, None

    def _row(self, second, what, r, **extra):
        row = {"run second": round(second, 1), "phase": "device", "what": what, "answered": None}
        if r:
            s = self.target(r)
            row.update({"to the stand point": round(flat(r["point"], s), 2),
                        "to the control": round(flat(r["point"], r["centre"]), 2),
                        "to the flag": round(flat(r["point"], r["flag"]), 2),
                        "group": None if r.get("group") is None else round(r["group"], 3),
                        "position": None if not self.position or self.position[0] is None
                        else round(self.position[0], 3)})
            if r.get("forward") and r.get("direction"):
                # the view against the control's forward vector: the game
                # takes a control only when its marker's forward and the
                # view point apart (control_is_usable_from_direction)
                row["view on forward"] = round(sum(a * b for a, b in zip(r["forward"], r["direction"])), 2)
        row.update(extra)
        self.rows.append(row)
        return row

    def target(self, r):
        """The stand point: in front of the control, along its forward
        vector laid flat (the presses that set the group came
        from within 17 degrees of it; the flag's side, 128 degrees from
        it, set nothing), or toward the flag when the forward is not read
        or points nearly straight up or down."""
        side = DEVICE_SIDES[(self.stand // len(DEVICE_STAND)) % len(DEVICE_SIDES)]
        toward = r["flag"]
        f = r.get("forward")
        if f and (f[0] ** 2 + f[1] ** 2) ** 0.5 >= DEVICE_FORWARD_FLAT:
            toward = [r["centre"][0] + f[0], r["centre"][1] + f[1], r["centre"][2]]
        return stand_point(r["centre"], toward, DEVICE_STAND[self.stand % len(DEVICE_STAND)], side)

    def _push(self, view, pad, now, second, r, kind, steps, note, notes=1, **extra):
        lines = view._step(pad, now, steps, note)
        self.push = {"kind": kind, "line": lines[-1] if lines else None, "notes": notes, "began": second,
                     "ended": None, "before": r, "note": note}
        self.push.update(extra)

    def poll(self, view, pad, now, second, samples):
        self.last_second = second
        newest = self.read(samples)
        if newest and newest.get("group") is not None:
            g = newest["group"]
            if self.first_group is None:
                self.first_group = g
            self.highest = g if self.highest is None else max(self.highest, g)
            if self.indices is None and newest.get("position group") is not None:
                self.indices = tuple(None if h is None or h == -1 else int(h) & 0xffff
                                     for h in (newest["position group"], newest.get("power group")))
                value_spec = group_spec(newest["position group"])
                flags_spec = group_spec(newest["position group"], 2, "u16")
                if value_spec:
                    got, _ = watch_specs([value_spec, flags_spec])
                    self.position_specs = got
        if newest and self.position_specs and self.watcher is not None and self.watcher.mem is not None:
            value, flags = [self.watcher.value(spec) for spec in self.position_specs]
            if value is not None:
                # a read that fails (the run's end: the process is gone)
                # keeps the last value, so it is never taken for usable
                self.position = (value, flags)
            if value is not None and (not self.position_changes or self.position_changes[-1][1] != value) and \
                    len(self.position_changes) < 50:
                self.position_changes.append((round(newest["second"], 1), value))
            if self.usable_at is None and self.usable(newest):
                self.usable_at = round(newest["second"], 1)
            if g >= DEVICE_SET and self.set_at is None:
                self.set_at = round(newest["second"], 1)
        if self.state in ("done", "gave up", "not a control"):
            return
        if self.set_at is not None:
            self.state = "done"
            self._row(second, "group %d reads %.2f: the device test's value" % (self.group, newest["group"]),
                      newest, answered=True)
            view._step(pad, now, [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])],
                       "the device answered: the sticks centred")
            return
        if self.push:
            p = self.push
            seen = getattr(pad, "made_lines", {}).get(p["line"])
            if p["ended"] is None:
                if seen and seen[1] >= p["notes"]:
                    p["ended"] = second - max(0.0, now - seen[0])
                elif second - p["began"] > DEVICE_LOST:
                    p["ended"] = second
                else:
                    return
            settle = max(DEVICE_SETTLE, 2.0 * view.frame_time)
            if second < p["ended"] + settle:
                return
            r = self.read(samples, p["ended"] + settle)
            if r is None:
                if second < p["ended"] + settle + DEVICE_LOST:
                    return
                r = newest
            self.push = None
            self.judge(view, p, r, second)
            if self.state != "go" and self.state != "face":
                return
        r = newest
        if r is None:
            return
        if r.get("type") is not None and int(r["type"]) != DEVICE_TYPE:
            self.state = "not a control"
            self.problem = "object %d's header is of type %d, not a control's %d" % (self.obj, r["type"], DEVICE_TYPE)
            self._row(second, self.problem, r)
            return
        self.act(view, pad, now, second, r)

    def act(self, view, pad, now, second, r):
        p, d = r["point"], r["direction"]
        pitch, yaw = angles(d)
        s = self.target(r)
        to_stand, to_centre = flat(p, s), flat(p, r["centre"])
        if self.best is None or to_stand < self.best - 0.2:
            self.best, self.best_at = to_stand, second
        if self.state == "go" and second - self.best_at > DEVICE_GIVE_UP:
            self.state, self.left_at = "gave up", second
            self._row(second, "no nearer the stand point in %g s: back to the spiral" % DEVICE_GIVE_UP, r)
            return
        # the player's side of the control against the stand point's
        side_off = off(bearing(r["centre"], p), bearing(r["centre"], s))
        if self.state == "go":
            if to_stand <= DEVICE_AT or (self.blocked >= 2 and to_centre <= DEVICE_REACH and
                                         abs(side_off) <= DEVICE_SIDE_THERE):
                self.state = "face"
            elif self.blocked >= 2:
                side = 1 if self.sidesteps % 2 == 0 else -1
                reads = 4 + 2 * (self.sidesteps // 2 % 3)
                self.sidesteps += 1
                self.blocked = 0
                self._push(view, pad, now, second, r, "sidestep",
                           [("stick", ["left", "%d" % side, "0"]), ("stick", ["left", "0", "0"], "+%dr" % reads)],
                           "the device: a step %s (%d reads), blocked" % ("right" if side > 0 else "left", reads))
                return
            else:
                goal, why, left = s, "the stand point", to_stand
                if abs(side_off) > DEVICE_SIDE_THERE and passes_near(p, s, r["centre"], DEVICE_CLEAR):
                    # the way there passes the control: round it, a step
                    # of at most DEVICE_ROUND_STEP degrees at a time
                    import math
                    a = math.radians(bearing(r["centre"], p) + max(-DEVICE_ROUND_STEP,
                                                                   min(DEVICE_ROUND_STEP, side_off)))
                    goal = [r["centre"][0] + DEVICE_ROUND * math.cos(a), r["centre"][1] + DEVICE_ROUND * math.sin(a),
                            r["centre"][2]]
                    why, left = "round the control", flat(p, goal)
                want = off(yaw, bearing(p, goal))
                if abs(want) > DEVICE_AIM:
                    self._turn(view, pad, now, second, r, want, "toward " + why)
                else:
                    reads = max(1, min(DEVICE_WALK_READS, int(round(left / max(self.walk_rate, 0.01)))))
                    self._push(view, pad, now, second, r, "walk",
                               [("stick", ["left", "0", "1"]), ("stick", ["left", "0", "0"], "+%dr" % reads)],
                               "the device: forward %d reads, %.2f to %s" % (reads, left, why), reads=reads)
                return
        # face the control's centre: the turn, then up or down, then the
        # action button
        want = off(yaw, bearing(p, r["centre"]))
        if abs(want) > DEVICE_FACE:
            self._turn(view, pad, now, second, r, want, "onto the control")
            return
        import math
        aim = math.degrees(math.atan2(r["centre"][2] - p[2], max(to_centre, 0.01)))
        tilt = aim - pitch
        if abs(tilt) > DEVICE_PITCH:
            reads = max(1, min(DEVICE_TURN_READS, int(round(abs(tilt) / max(self.pitch_rate, 0.5)))))
            y = (1 if tilt > 0 else -1) * (-1 if view.inverted else 1) * self.pitch_sign * self.pitch_deflect
            self._push(view, pad, now, second, r, "tilt",
                       [("stick", ["right", "0", "%.2f" % y]), ("stick", ["right", "0", "0"], "+%dr" % reads)],
                       "the device: the view %s %d reads (%.0f degrees)" % ("up" if tilt > 0 else "down", reads,
                                                                          tilt), reads=reads, want=tilt)
            return
        if self.usable(r) is False:
            # the control cannot be used yet (its position group is not
            # 1.0): the player waits in front of it, facing it, with no
            # press; after DEVICE_WAIT_STEP the next stand point, nearer
            # (the game switched it on only within 0.72 of the centre)
            if self.waiting is None:
                self.waiting = second
                self._row(second, "waiting: the control's position group reads %s, not 1.0" % (
                    "-" if not self.position or self.position[0] is None else "%g" % self.position[0]), r)
            elif second - self.waiting >= DEVICE_WAIT_STEP:
                self._row(second, "not usable after %.0f s here: the next stand point" % (second - self.waiting), r)
                self.waited += second - self.waiting
                self.waiting = None
                self.stand += 1
                self.state, self.blocked, self.best, self.best_at = "go", 0, None, second
            return
        if self.waiting is not None:
            self._row(second, "the control usable after %.0f s of waiting" % (second - self.waiting), r)
            self.waited += second - self.waiting
            self.waiting = None
        self.presses += 1
        self._push(view, pad, now, second, r, "use",
                   [("press", ["x-button", "%dr" % DEVICE_PRESS_READS])],
                   "the device: the action button (%.2f from the control's centre)" % to_centre, notes=2)

    def _turn(self, view, pad, now, second, r, want, why):
        reads = max(1, min(DEVICE_TURN_READS, int(round(abs(want) / max(self.turn_rate, 0.5)))))
        # the stick right turns the view right, which lowers the turn angle
        x = (-1 if want > 0 else 1) * self.turn_sign * self.turn_deflect
        self._push(view, pad, now, second, r, "turn",
                   [("stick", ["right", "%.2f" % x, "0"]), ("stick", ["right", "0", "0"], "+%dr" % reads)],
                   "the device: a turn %s %d reads (%.0f degrees %s)" % ("left" if want > 0 else "right", reads,
                                                                        abs(want), why), reads=reads, want=want)

    def judge(self, view, p, r, second):
        before = p["before"]
        kind = p["kind"]
        row = self._row(p["began"], re.sub(r"^the (device|follow|volume|level): ", "", p["note"]), before)
        if kind == "turn":
            got = turn(before["direction"], r["direction"])[1]
            row["turned"] = round(got, 1)
            if p.get("fast"):
                # (the stick right over has a rate of its own: LevelAnswer's fight)
                if abs(got) >= 5.0:
                    rate = self.turn_fast or LEVEL_TURN_GAIN * max(self.turn_rate, 0.5)
                    went = fast_turned(got, p["want"], p["reads"], rate) / fast_weight(p["reads"])
                    self.turn_fast = 0.5 * (self.turn_fast or went) + 0.5 * went
            elif abs(got) >= 0.5:
                if (got > 0) != (p["want"] > 0):
                    self.turn_sign = -self.turn_sign
                self.turn_rate = 0.5 * self.turn_rate + 0.5 * abs(got) / p["reads"]
            else:
                self.turn_deflect = min(1.0, self.turn_deflect + 0.1)
        elif kind == "tilt":
            got = angles(r["direction"])[0] - angles(before["direction"])[0]
            row["up-down change"] = round(got, 1)
            if p.get("fired"):
                pass        # (a weapon that fires moves the view too: LevelAnswer's fight)
            elif abs(got) >= 0.5:
                if (got > 0) != (p["want"] > 0):
                    self.pitch_sign = -self.pitch_sign
                self.pitch_rate = 0.5 * self.pitch_rate + 0.5 * abs(got) / p["reads"]
            else:
                self.pitch_deflect = min(1.0, self.pitch_deflect + 0.1)
        elif kind == "walk":
            moved = flat(before["point"], r["point"])
            row["moved"] = round(moved, 2)
            if moved < DEVICE_STUCK:
                self.blocked += 1
            else:
                self.blocked = 0
                self.walk_rate = 0.5 * self.walk_rate + 0.5 * moved / p["reads"]
        elif kind == "sidestep":
            row["moved"] = round(flat(before["point"], r["point"]), 2)
        elif kind == "use":
            g = r.get("group")
            row["answered"] = g is not None and g >= DEVICE_SET
            row["group"] = None if g is None else round(g, 3)
            if not row["answered"]:
                self.uses += 1
                if self.uses % DEVICE_USES == 0:
                    # the next stand point: nearer, then turned about the
                    # control's centre
                    self.stand += 1
                    self.state, self.blocked, self.best, self.best_at = "go", 0, None, second

    def summary(self):
        return {"state at the end": self.state, "tries": self.entries, "presses": self.presses,
                "group": self.group, "object": self.obj, "group first read": self.first_group,
                "group highest": self.highest, "group set at run second": self.set_at,
                "group indices": self.indices,
                "position group value": None if not self.position else self.position[0],
                "position group flags": None if not self.position else self.position[1],
                "position group changes": self.position_changes, "usable from run second": self.usable_at,
                "seconds waited": round(self.waited + (0.0 if self.waiting is None else
                                                      max(0.0, self.last_second - self.waiting)), 1),
                "turn reads": round(self.turn_rate, 2),
                "walk per read": round(self.walk_rate, 3), "problem": self.problem,
                "pushes": sum(1 for r in self.rows)}


# --answer-follow: after the device test, the player follows the guide.
# The level switches two machines on as group 6 is set,
# and then, with the player standing still, does nothing more; port/play's reading of the level's scripts sends the
# guide (an AI, object 168: its header at +0x7e8 of the object headers)
# to one of the level's trigger volumes once the device test is passed.
# So once group 6 is set the harness walks the player after the guide
# whenever it is farther than FOLLOW_NEAR (flat), and turns the view onto
# it when near, with the device answer's pushes in reads (turns and walks,
# their sizes learnt the same way, a step aside after two blocked walks).
FOLLOW_OBJECT = 168             # the guide's object index (port/play's)
FOLLOW_NEAR = 1.5               # near enough: the player stops and faces the guide
FOLLOW_FAR = 2.0                # once near, the player walks again only when the guide is this far
FOLLOW_AIM = 20.0               # degrees: a walk only once the view points this near the guide
FOLLOW_FACE = 15.0              # degrees of turn, when near, before the view is turned onto it
FOLLOW_PITCH = 20.0             # degrees up or down from the guide's place, when near
FOLLOW_UNDER = 0.3              # nearer than this (flat) the object's bearing means nothing: no turn or tilt onto
                                # it (the two machines lie under the control's front, where the player
                                # stands, and the turns onto one swung back and forth 582 times)
FOLLOW_WALK_READS = 8           # the most reads of a walk push
FOLLOW_GONE = 0.05              # the guide read at the world's origin (0, 0, 0 within this) is not read
FOLLOW_SWEEP = (1, 1, 1, -1, -1, -1, -1, -1, -1, 1, 1, 1, 1, 1, 1, 1, 1, 1)
                                # the sides of the steps aside after two blocked walks, one step at a time (1:
                                # right): farther each way in turn, from the start again once a walk moves
FOLLOW_STEP_READS = 6           # the reads of a step aside
FOLLOW_PRESS_EVERY = 10.0       # --follow-press: seconds between two presses while near and facing it
FOLLOW_BUTTONS = ("a-button", "b-button", "x-button", "y-button", "black-button", "white-button", "left-trigger",
                  "right-trigger", "dpad-up", "dpad-down", "dpad-left", "dpad-right", "left-thumb", "right-thumb")
                                # --follow-buttons may name these (port/runtime's script names, the game's own;
                                # the start and back buttons open menus, so they are left out)
FOLLOW_ROW_KEYS = ("run second", "what", "turned", "up-down change", "moved", "to the guide", "guide moved",
                   "guide")


def follow_specs(obj=FOLLOW_OBJECT):
    """The watches the follow answer reads, by role: the followed object's
    place (+0x64 of its object, as the player's) and its header's type."""
    header = 12 * obj
    return {"guide": "g_object_headers->0x44->0x%x->0x64:f32x3" % (header + 8),
            "guide type": "g_object_headers->0x44->0x%x:u8" % (header + 3)}


class FollowAnswer(DeviceAnswer):
    """The player follows the guide once the device test is answered
    (--answer-follow): driven by ViewAnswer after its DeviceAnswer is done.
    COLS are the watch columns by role (follow_specs()'s, and the camera's
    'point' and 'direction'). The pushes, their judging and the learnt
    turn and walk sizes are the device answer's."""

    def __init__(self, cols, obj=FOLLOW_OBJECT, near=FOLLOW_NEAR, press=False, buttons=("x-button",),
                 every=FOLLOW_PRESS_EVERY):
        DeviceAnswer.__init__(self, cols)
        self.init_args = (cols, obj, near, press, buttons, every)
        self.obj, self.near_at = obj, near
        self.press, self.pressed_at = press, None  # --follow-press: a button while near and facing it,
        self.buttons, self.every = tuple(buttons), every    # the buttons of --follow-buttons in turn, every EVERY s
        self.pressed = []           # [(run second, button)] (the first 400)
        self.state = "waiting"      # waiting, follow, near
        self.began = None           # run second the follow began (the device test answered)
        self.walks, self.turns, self.steps_aside = 0, 0, 0
        self.guide_first, self.guide_last, self.guide_path = None, None, 0.0
        self.guide_moves = []       # [(run second, place)] each time the guide had moved 0.5 or more
        self.nearest, self.farthest = None, None
        self.near_since, self.near_seconds, self.times_near = None, 0.0, 0
        self.player_first, self.player_path = None, 0.0
        self.player_last = None
        self.sweep = 0              # steps aside since the last walk that moved

    def read(self, samples, after=None):
        """The newest read with the camera (not idle) and the guide's place
        (not the origin), at or after AFTER: {role: value, 'second'}."""
        c = self.cols
        keeper = getattr(self, "keeper", None)
        if keeper is not None:
            keeper.update(samples)
        for k in range(len(samples) - 1, -1, -1):
            s, v = samples[k]
            if after is not None and s < after:
                return None
            r = dict((role, v[i]) for role, i in c.items())
            if r["point"] is None or r["direction"] is None or [r["point"], r["direction"]] == list(WATCH_IDLE):
                continue
            if keeper is not None and not keeper.ok(k):
                continue
            g = r.get("guide")
            if not g or distance(g, (0.0, 0.0, 0.0)) < FOLLOW_GONE:
                continue
            r["second"] = s
            return r
        return None

    def _row(self, second, what, r, **extra):
        row = {"run second": round(second, 1), "phase": "follow", "what": what}
        if r:
            row["to the guide"] = round(flat(r["point"], r["guide"]), 2)
            row["guide"] = "%.2f %.2f %.2f" % tuple(r["guide"])
        row.update(extra)
        self.rows.append(row)
        return row

    def track(self, r, second):
        g, p = r["guide"], r["point"]
        if self.guide_first is None:
            self.guide_first = list(g)
            self.guide_moves.append((round(second, 1), list(g)))
        if self.guide_last is not None:
            self.guide_path += distance(self.guide_last, g)
        if distance(self.guide_moves[-1][1], g) >= 0.5 and len(self.guide_moves) < 200:
            self.guide_moves.append((round(second, 1), list(g)))
        self.guide_last = list(g)
        if self.player_first is None:
            self.player_first = list(p)
        if self.player_last is not None:
            self.player_path += flat(self.player_last, p)
        self.player_last = list(p)
        d = flat(p, g)
        self.nearest = d if self.nearest is None else min(self.nearest, d)
        self.farthest = d if self.farthest is None else max(self.farthest, d)

    def poll(self, view, pad, now, second, samples):
        self.last_second = second
        if self.began is None:
            self.began, self.state = second, "follow"
        newest = self.read(samples)
        if newest and newest["second"] != getattr(self, "_tracked", None):
            self._tracked = newest["second"]
            self.track(newest, second)
        if self.push:
            p = self.push
            seen = getattr(pad, "made_lines", {}).get(p["line"])
            if p["ended"] is None:
                if seen and seen[1] >= p["notes"]:
                    p["ended"] = second - max(0.0, now - seen[0])
                elif second - p["began"] > DEVICE_LOST:
                    p["ended"] = second
                else:
                    return
            settle = max(DEVICE_SETTLE, 2.0 * view.frame_time)
            if second < p["ended"] + settle:
                return
            r = self.read(samples, p["ended"] + settle)
            if r is None:
                if second < p["ended"] + settle + DEVICE_LOST:
                    return
                r = newest
            self.push = None
            if r is not None:
                self.judge(view, p, r, second)
                if p["kind"] == "walk" and self.rows:
                    self.rows[-1]["guide moved"] = round(distance(p["before"]["guide"], r["guide"]), 2)
        if newest is None:
            return
        self.act(view, pad, now, second, newest)

    def act(self, view, pad, now, second, r):
        p, d, g = r["point"], r["direction"], r["guide"]
        pitch, yaw = angles(d)
        to_guide = flat(p, g)
        want = off(yaw, bearing(p, g))
        if to_guide <= self.near_at + (FOLLOW_FAR - FOLLOW_NEAR if self.state == "near" else 0.0):
            if self.state != "near":
                self.state, self.near_since, self.times_near, self.blocked = "near", second, self.times_near + 1, 0
                self._row(second, "near the guide", r)
            if abs(want) > FOLLOW_FACE and to_guide >= FOLLOW_UNDER:
                self._turn(view, pad, now, second, r, want, "onto the guide")
                self.turns += 1
                return
            import math
            aim = math.degrees(math.atan2(g[2] - p[2], max(to_guide, 0.01)))
            tilt = aim - pitch
            if abs(tilt) > FOLLOW_PITCH and to_guide >= FOLLOW_UNDER:
                reads = max(1, min(DEVICE_TURN_READS, int(round(abs(tilt) / max(self.pitch_rate, 0.5)))))
                y = (1 if tilt > 0 else -1) * (-1 if view.inverted else 1) * self.pitch_sign * self.pitch_deflect
                self._push(view, pad, now, second, r, "tilt",
                           [("stick", ["right", "0", "%.2f" % y]), ("stick", ["right", "0", "0"], "+%dr" % reads)],
                           "the follow: the view %s %d reads (%.0f degrees)" % ("up" if tilt > 0 else "down",
                                                                              reads, tilt), reads=reads, want=tilt)
                return
            if self.press and (self.pressed_at is None or second - self.pressed_at >= self.every):
                button = self.buttons[self.presses % len(self.buttons)]
                self.pressed_at = second
                self.presses += 1
                if len(self.pressed) < 400:
                    self.pressed.append((round(second, 1), button))
                self._push(view, pad, now, second, r, "press", [("press", [button, "%dr" % DEVICE_PRESS_READS])],
                           "the follow: %s (%.2f from it)" % ("the action button" if button == "x-button" else
                                                              "the " + button, to_guide), notes=2)
            return
        if self.state == "near":
            self.near_seconds += second - self.near_since
            self.near_since = None
            self._row(second, "the guide %.2f away: after it" % to_guide, r)
        self.state = "follow"
        if self.blocked >= 2:
            side, reads = FOLLOW_SWEEP[self.sweep % len(FOLLOW_SWEEP)], FOLLOW_STEP_READS
            self.sweep += 1
            self.steps_aside += 1
            self.blocked = 0
            self._push(view, pad, now, second, r, "sidestep",
                       [("stick", ["left", "%d" % side, "0"]), ("stick", ["left", "0", "0"], "+%dr" % reads)],
                       "the follow: a step %s (%d reads), blocked" % ("right" if side > 0 else "left", reads))
            return
        if abs(want) > FOLLOW_AIM:
            self._turn(view, pad, now, second, r, want, "toward the guide")
            self.turns += 1
            return
        reads = max(1, min(FOLLOW_WALK_READS, int(round((to_guide - 0.8 * self.near_at) /
                                                         max(self.walk_rate, 0.01)))))
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "0", "1"]), ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the follow: forward %d reads, %.2f to the guide" % (reads, to_guide), reads=reads)

    def judge(self, view, p, r, second):
        DeviceAnswer.judge(self, view, p, r, second)
        if p["kind"] == "walk" and self.blocked == 0:
            self.sweep = 0

    def _turn(self, view, pad, now, second, r, want, why):
        reads = max(1, min(DEVICE_TURN_READS, int(round(abs(want) / max(self.turn_rate, 0.5)))))
        x = (-1 if want > 0 else 1) * self.turn_sign * self.turn_deflect
        self._push(view, pad, now, second, r, "turn",
                   [("stick", ["right", "%.2f" % x, "0"]), ("stick", ["right", "0", "0"], "+%dr" % reads)],
                   "the follow: a turn %s %d reads (%.0f degrees %s)" % ("left" if want > 0 else "right", reads,
                                                                        abs(want), why), reads=reads, want=want)

    def summary(self):
        near = self.near_seconds + (0.0 if self.near_since is None else max(0.0, self.last_second - self.near_since))
        return {"object": self.obj, "state at the end": self.state,
                "began at run second": None if self.began is None else round(self.began, 1),
                "walks": self.walks, "turns": self.turns, "steps aside": self.steps_aside,
                "presses": self.presses if self.press else None,
                "buttons": list(self.buttons) if self.press else None, "pressed": self.pressed[:400],
                "pushes": len(self.rows), "times near": self.times_near, "seconds near": round(near, 1),
                "nearest": None if self.nearest is None else round(self.nearest, 2),
                "farthest": None if self.farthest is None else round(self.farthest, 2),
                "guide read": self.guide_first is not None,
                "guide path": round(self.guide_path, 2), "guide moves": self.guide_moves[:60],
                "guide from start": None if self.guide_first is None else
                round(distance(self.guide_first, self.guide_last), 2),
                "player path": round(self.player_path, 2),
                "player from start": None if self.player_first is None else
                round(flat(self.player_first, self.player_last), 2),
                "turn reads": round(self.turn_rate, 2), "walk per read": round(self.walk_rate, 3),
                "problem": self.problem}


# --answer-volume: after the device test, the player walks into one of the
# level's trigger volumes. port/play's reading of the second
# level's scripts: once the device test is passed, a script sends the
# second character into trigger volume 0 and waits for it to be wholly
# inside, then waits for the players in volume 0, with a reminder script
# (runs saw that wait's hint countdown, script global 43, begin 160 to
# 405 s after group 6, and its count, global 27, grow to the limit). A
# trigger volume (src/trigger_volumes.cpp's s_trigger_volume: 0x44 bytes
# each, at +0x10c of the scenario, their count at +0x108) is a box from its
# position along its forward, left (up x forward, matrix4x3_from_position_and_axes) and up
# vectors to its three extents. A point is inside when each of its three
# coordinates in the box's frame is above 0 and below the extent
# (trigger_volume_contains_point); the game tests the unit's centre (+0x30 of the object,
# trigger_volume_contains_object). A box placed on an object's node (its object name not
# NONE) moves with the object and is not answered. The harness waits until
# the hint countdown begins (the global changes from its value when the
# device test was answered; at most VOLUME_WAIT_MOST), then walks the player
# back along its own path (the camera's reads since the walk test, a point
# every VOLUME_SPACING), which it has walked once, to the place on it nearest
# the box's centre, then to the centre, and stands still once inside.
VOLUME_INDEX = 0                # the trigger volume (port/play's)
VOLUME_PLAYER = 166             # the player's unit's object index (port/play's)
VOLUME_GLOBAL = 43              # the script global whose change begins the walk; -1: at once
VOLUME_WAIT_MOST = 600.0        # seconds after the device test at most before the walk begins all the same
VOLUME_SPACING = 0.5            # the way's points: the player's own path, a point every this far (flat)
VOLUME_JUMP = 1.5               # two reads this far apart are no walk: the path begins again after them
VOLUME_AT = 0.3                 # within this of a way point (flat): on to the next
VOLUME_CROSS = 0.4              # a later way point this near the player: the way's loop between is left out
VOLUME_AIM = 15.0               # degrees: a walk only once the view points this near the way point
VOLUME_WALK_READS = 8           # the most reads of a walk push
VOLUME_STALL = 60.0             # seconds without coming 0.1 nearer the way point: on to the next
VOLUME_NONE = 0xffff            # the volume's object name as the watch reads NONE: placed in the world
VOLUME_LIFT_STILL = 10.0        # carried up out of the box's top: the height still this long is the lift's end
VOLUME_SETTLED = 5.0            # out of the box this long after the last push ended: the level carried the player
VOLUME_MOST = 16                # --volume-next: the volumes watched (the second level has 7)
VOLUME_FLOOR = 1.0              # --volume-next: a box the unit's centre is no more than this below or above
VOLUME_ROW_KEYS = ("run second", "what", "turned", "moved", "to the way point", "to the centre", "way point",
                   "inside")


def volume_specs(index=VOLUME_INDEX, player=VOLUME_PLAYER, global_index=VOLUME_GLOBAL):
    """The watches the volume answer reads, by role: the scenario's trigger
    volume count and the volume's object name, forward, up, position and
    extents (s_trigger_volume), the player's unit's centre, and the script
    global that begins the walk (its record at 0x20ec + 8 N of the script
    globals' data, as the look counts')."""
    v = "g_scenario->0x10c->0x%x"
    at = 0x44 * index
    specs = {"volume count": "g_scenario->0x108:i32", "volume object": v % (at + 4) + ":u16",
             "volume forward": v % (at + 0xc) + ":f32x3", "volume up": v % (at + 0x18) + ":f32x3",
             "volume position": v % (at + 0x24) + ":f32x3", "volume extents": v % (at + 0x30) + ":f32x3",
             "unit centre": "g_object_headers->0x44->0x%x->0x30:f32x3" % (12 * player + 8)}
    if global_index >= 0:
        specs["hint global"] = "g_hs_global_values->0x44->0x%x:i32" % (0x20ec + 8 * global_index)
    return specs


def volume_specs_all(most=VOLUME_MOST):
    """--volume-next's watches: each of the first MOST volumes' object
    name, forward, up, position and extents, by index and role."""
    got = {}
    for k in range(most):
        one = volume_specs(k, VOLUME_PLAYER, -1)
        got[k] = dict((role, one[role]) for role in ("volume object", "volume forward", "volume up",
                                                     "volume position", "volume extents"))
    return got


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def volume_local(point, position, forward, up):
    """A point in a trigger volume's frame (trigger_volume_contains_point): its distance
    from the volume's position along forward, left and up."""
    d = [point[i] - position[i] for i in range(3)]
    return [sum(a * b for a, b in zip(d, axis)) for axis in (forward, cross(up, forward), up)]


def volume_inside(point, position, forward, up, extents):
    """Whether the point is inside the volume, as trigger_volume_contains_point tests it,
    and its place in the volume's frame."""
    local = volume_local(point, position, forward, up)
    return all(0.0 < l < e for l, e in zip(local, extents)), local


def volume_centre(position, forward, up, extents):
    """The middle of a volume's box (trigger_volume_list_objects's centre)."""
    left = cross(up, forward)
    return [position[i] + 0.5 * (extents[0] * forward[i] + extents[1] * left[i] + extents[2] * up[i])
            for i in range(3)]


# A box placed on an object (trigger_volume_get_matrix): the object by its
# name's index (object_from_scenario_name), the node by its name among those of the
# object's model (function_16da90: its count at +0x78, its table at +0x7c, 0x5c
# bytes an entry), the node's matrix at the offset the object keeps at +0x116
# (0x34 bytes each: the scale, forward, left, up, the position). The box's own
# place, forward and up are in that node's frame.
CARRIER_NAMES = ("g_object_indices_by_name", "g_tag_instances")
CARRIER_MOST, CARRIER_MODEL, CARRIER_MATRICES = 0x280, 0x38, 0x116
CARRIER_COUNT, CARRIER_NODES, CARRIER_NODE, CARRIER_MATRIX = 0x78, 0x7c, 0x5c, 0x34
CARRIED_STILL, CARRIED_FOR = 1.0, 2.0   # its middle moved less than this in this many seconds: it stands (it sways)
CARRIED_OFF = 2.5               # gone for, and its middle this far from where the walk began: it moved off


def carried_box(watcher, index, box):
    """BOX (a volume's fields by role) with the place, forward and up it has
    in the world now and "carried by" (the object's index), for a volume
    placed on an object; None when the object is not in the level now or
    something cannot be read."""
    addresses = getattr(watcher, "addresses", None) or {}
    name = box.get("volume object")
    if name is None or name >= CARRIER_MOST or any(addresses.get(n) is None for n in CARRIER_NAMES + ("g_scenario",)):
        return None

    def read(address, form):
        raw = watcher.read_at(address, struct.calcsize(form)) if address else None
        return struct.unpack(form, raw) if raw else None

    def pointer(address):
        got = read(address, "<I")
        return got[0] if got and got[0] else None

    base = (watcher.base or 0) - IMAGE_BASE
    names, tags, scenario = [pointer(addresses[n] + base) for n in CARRIER_NAMES + ("g_scenario",)]
    volumes = pointer(scenario + 0x10c) if scenario else None
    handle = read(names + 4 * name, "<i") if names else None
    if not tags or not volumes or handle is None or handle[0] == -1:
        return None
    obj, node = watcher.object_address(handle[0]), read(volumes + 0x44 * index + 8, "<i")
    definition, offset = read(obj, "<I"), read(obj + CARRIER_MATRICES, "<h") if obj else None
    data = pointer(tags + 16 * (definition[0] & 0xffff) + 8) if definition else None
    model = read(data + CARRIER_MODEL, "<i") if data else None
    if node is None or offset is None or model is None or model[0] == -1:
        return None
    data = pointer(tags + 16 * (model[0] & 0xffff) + 8)
    count, entries = read(data + CARRIER_COUNT, "<i") if data else None, pointer(data + CARRIER_NODES) if data else None
    if count is None or not entries:
        return None
    for k in range(min(max(count[0], 0), 256)):
        if read(entries + CARRIER_NODE * k, "<i") == node:
            break
    else:
        return None
    m = read(obj + offset[0] + CARRIER_MATRIX * k, "<13f")
    if m is None or any(box.get(r) is None for r in ("volume position", "volume forward", "volume up")):
        return None

    def turned(v):
        return [m[1 + i] * v[0] + m[4 + i] * v[1] + m[7 + i] * v[2] for i in range(3)]

    return dict(box, **{"volume position": [m[10 + i] + m[0] * c for i, c in enumerate(turned(box["volume position"]))],
                        "volume forward": turned(box["volume forward"]), "volume up": turned(box["volume up"]),
                        "carried by": handle[0] & 0xffff, "carrier": {"object": obj, "definitions": tags, "matrix": m}})


def from_node(matrix, place):
    """A place of the frame of a node with this MATRIX (13 numbers, above)
    as a point of the world."""
    return [matrix[10 + i] + matrix[0] * (matrix[1 + i] * place[0] + matrix[4 + i] * place[1] + matrix[7 + i] * place[2])
            for i in range(3)]


def to_node(matrix, point):
    """A point of the world as a place of that node's frame."""
    d = [point[i] - matrix[10 + i] for i in range(3)]
    return [sum(matrix[k + i] * d[i] for i in range(3)) / matrix[0] for k in (1, 4, 7)]


class VolumeAnswer(DeviceAnswer):
    """The player walks into a trigger volume once the device test is
    answered (--answer-volume): driven by ViewAnswer after its DeviceAnswer
    is done. COLS are the watch columns by role (volume_specs()'s, and the
    camera's 'point' and 'direction'). The pushes, their judging and the
    learnt turn and walk sizes are the device answer's; two blocked walks
    make a step aside, as the follow answer's."""

    name = "volume"

    def __init__(self, cols, index=VOLUME_INDEX, global_index=VOLUME_GLOBAL, wait_most=VOLUME_WAIT_MOST,
                 others=None):
        DeviceAnswer.__init__(self, cols)
        self.init_args = (cols, index, global_index, wait_most, others)
        self.index, self.global_index, self.wait_most = index, global_index, wait_most
        self.others = others        # --volume-next: {volume index: {role: column}} of every watched volume
        self.sight, self.sight_ask, self.sights = {}, None, [0, 0, 0]   # which enemies can be seen
        self.live_to = None         # each row's reader while the run goes (level-live.tsv)
        self.state = "waiting"      # waiting, walk, inside, lifted, carried, on an object, no such volume,
                                    # another level
        self.lifted_at, self.lift_height, self.lift_still, self.lift_top = None, None, None, None
        self.visited = [index]      # the volumes walked into, in turn
        self.hops = []              # --volume-next: [{index, distance, began, inside at}]
        self.done_at = None         # run second the device test was answered (the volume answer first polled)
        self.base = None            # the global's value then
        self.began, self.began_why = None, None     # run second the walk began, and why
        self.way, self.at = [], 0   # the way points (flat, with the camera's height) and the one walked to
        self.path_points, self.path_from = 0, None  # the player's path as read: its points, from run second
        self.cut = 0                # loops of the way left out
        self.centre, self.extents, self.facts = None, None, {}
        self.inside_at, self.inside_seconds, self.inside_since, self.times_inside = None, 0.0, None, 0
        self.last_local = None      # the unit's centre in the volume's frame, newest
        self.walks, self.turns, self.steps_aside, self.stalls = 0, 0, 0, 0
        self.sweep = 0
        self.goal_best, self.goal_best_at = None, None
        self.global_changes = []    # [(run second, value)] as the global changed (the first 60)
        self.count_first = None     # the level's volume count as first read: another count is another level
        self.level_changed_at = None
        self.last_push_end = None   # run second the newest judged push ended
        self.carried_at, self.carry_most = None, None   # out of the box with no push of ours: when, how far

    def read(self, samples, after=None):
        """The newest read with the camera (not idle), the unit's centre and
        the volume's fields, at or after AFTER: {role: value, 'second'}."""
        c = self.cols
        keeper = getattr(self, "keeper", None)
        if keeper is not None:
            keeper.update(samples)
        for k in range(len(samples) - 1, -1, -1):
            s, v = samples[k]
            if after is not None and s < after:
                return None
            r = dict((role, v[i]) for role, i in c.items())
            if r["point"] is None or r["direction"] is None or [r["point"], r["direction"]] == list(WATCH_IDLE):
                continue
            if keeper is not None and not keeper.ok(k):
                continue
            if any(r.get(k2) is None for k2 in ("volume forward", "volume up", "volume position",
                                                 "volume extents", "unit centre")):
                continue
            r["second"], r["values"] = s, v
            return r
        return None

    def _row(self, second, what, r, **extra):
        row = {"run second": round(second, 1), "phase": self.name, "what": what}
        if r and self.centre is not None:
            row["to the centre"] = round(flat(r["point"], self.centre), 2)
            if self.way and self.at < len(self.way):
                row["to the way point"] = round(flat(r["point"], self.way[self.at]), 2)
                row["way point"] = "%d of %d" % (self.at + 1, len(self.way))
            if self.last_local is not None:
                row["inside"] = "yes" if self.state == "inside" else "no"
        row.update(extra)
        self.rows.append(row)
        if self.live_to is not None:
            self.live_to(row)
        return row

    def path(self, view, samples):
        """The player's own path: the camera's kept reads from the walk
        test's beginning, a point every VOLUME_SPACING, begun again after a
        jump."""
        keeper = getattr(self, "keeper", None)
        if keeper is not None:
            keeper.update(samples)
        since = getattr(view, "walked_at", None)
        p_col = self.cols["point"]
        d_col = self.cols["direction"]
        points, last = [], None
        for k, (s, v) in enumerate(samples):
            if since is not None and s < since:
                continue
            p, d = v[p_col], v[d_col]
            if p is None or d is None or [p, d] == list(WATCH_IDLE):
                continue
            if keeper is not None and not keeper.ok(k):
                continue
            if last is not None and flat(last, p) >= VOLUME_JUMP:
                points = []
            last = p
            if not points or flat(points[-1], p) >= VOLUME_SPACING:
                points.append(list(p))
                if self.path_from is None or not points[1:]:
                    self.path_from = s
        return points

    def begin(self, view, second, samples, r, why):
        """The way: the player's path back to its point nearest the box's
        centre, then the centre."""
        points = self.path(view, samples)
        self.path_points = len(points)
        way = []
        if points:
            j = min(range(len(points)), key=lambda i: (flat(points[i], self.centre), -i))
            way = [list(q) for q in reversed(points[j:])]
        if not way or flat(way[-1], self.centre) > 0.05:
            way.append([self.centre[0], self.centre[1], r["point"][2]])
        self.way, self.at = way, 0
        self.began, self.began_why, self.state = round(second, 1), why, "walk"
        self.goal_best, self.goal_best_at = None, second
        self._row(second, "the walk begins (%s): %d way points, %.2f along them" % (
            why, len(way), sum(flat(a, b) for a, b in zip([r["point"]] + way, way))), r)

    def poll(self, view, pad, now, second, samples):
        self.last_second = second
        if self.done_at is None:
            self.done_at = second
        newest = self.read(samples)
        if newest is None:
            return
        g = newest.get("hint global")
        if g is not None:
            g = short16(g)
            if self.base is None:
                self.base = g
            if (not self.global_changes or self.global_changes[-1][1] != g) and len(self.global_changes) < 60:
                self.global_changes.append((round(newest["second"], 1), g))
        if self.state in ("on an object", "no such volume", "another level"):
            return
        if newest.get("volume count") is not None:
            if self.count_first is None:
                self.count_first = newest["volume count"]
            elif newest["volume count"] != self.count_first:
                # another scenario (the second level's volume 3
                # loads the next level, 52 volumes): the answer's volumes
                # are gone, so it stops
                self.state, self.level_changed_at = "another level", round(newest["second"], 1)
                self._row(second, "the level's volume count went from %d to %d: another level, the answer stops" % (
                    self.count_first, newest["volume count"]), None)
                return
        if self.centre is None:
            count, obj = newest.get("volume count"), newest.get("volume object")
            if count is not None and not 0 <= self.index < count:
                self.state = "no such volume"
                self.problem = "trigger volume %d is not one of the level's %d" % (self.index, count)
                self._row(second, self.problem, None)
                return
            if obj is not None and obj != VOLUME_NONE:
                self.state = "on an object"
                self.problem = "trigger volume %d is placed on an object (its object name %d), not answered" % (
                    self.index, obj)
                self._row(second, self.problem, None)
                return
            self.centre = volume_centre(newest["volume position"], newest["volume forward"], newest["volume up"],
                                        newest["volume extents"])
            self.extents = list(newest["volume extents"])
            self.facts = {"count": count, "extents": [round(e, 2) for e in self.extents],
                          "centre to the player": round(flat(newest["point"], self.centre), 2)}
            if newest.get("flag") is not None:
                self.facts["centre to the flag"] = round(flat(newest["flag"], self.centre), 2)
        inside, local = volume_inside(newest["unit centre"], newest["volume position"], newest["volume forward"],
                                      newest["volume up"], newest["volume extents"])
        self.last_local = local
        if inside and self.state != "inside":
            self.times_inside += 1
            self.inside_since = newest["second"]
            if self.inside_at is None:
                self.inside_at = round(newest["second"], 1)
            if self.hops and self.hops[-1]["inside at"] is None and self.hops[-1]["index"] == self.index:
                self.hops[-1]["inside at"] = round(newest["second"], 1)
            was = self.state
            self.state = "inside"
            self._row(second, "inside volume %d (the unit's centre at %s of %s in its frame)%s" % (
                self.index, " ".join("%.2f" % x for x in local), " ".join("%.2f" % e for e in self.extents),
                " before the walk" if was == "waiting" else ""), newest)
            if was == "waiting" and self.began is None:
                self.began, self.began_why = round(second, 1), "inside already"
        elif not inside and self.state == "inside":
            self.inside_seconds += newest["second"] - self.inside_since
            self.inside_since = None
            if 0.0 < local[0] < self.extents[0] and 0.0 < local[1] < self.extents[1] and local[2] >= self.extents[2]:
                # carried up out of the box's top, its footprint under the
                # player (the second level lifts the player once
                # it stands in volume 0): the level's doing, so it stands
                self.state, self.lifted_at = "lifted", round(newest["second"], 1)
                self.lift_height, self.lift_still, self.lift_top = local[2], newest["second"], local[2]
                self._row(second, "carried up out of volume %d (%.2f above its floor): standing" % (
                    self.index, local[2]), newest)
            elif self.began is not None and self.began_why != "inside already" and self.push is None and (
                    self.last_push_end is None or newest["second"] - self.last_push_end >= VOLUME_SETTLED):
                # walked in, then out of the box with no push of ours under
                # way or just ended (the second level's volume 3
                # begins a ride that carries the player 43 away, along the
                # box, before the next level loads): the level's doing, so
                # it stands
                self.state, self.carried_at = "carried", round(newest["second"], 1)
                self.carry_most = flat(newest["unit centre"], self.centre)
                self._row(second, "carried out of volume %d (the unit's centre at %s in its frame), %s: standing" % (
                    self.index, " ".join("%.2f" % x for x in local),
                    "no push of ours" if self.last_push_end is None else "%.0f s after our last push ended" % (
                        newest["second"] - self.last_push_end)), newest)
            else:
                self.state = "walk" if self.began is not None and self.began_why != "inside already" else "waiting"
                self._row(second, "out of volume %d again" % self.index, newest)
                if self.state == "walk" and self.at >= len(self.way):
                    self.at = max(0, len(self.way) - 1)
        if self.state == "carried":
            self.carry_most = max(self.carry_most, flat(newest["unit centre"], self.centre))
        if self.state == "lifted":
            if abs(local[2] - self.lift_height) >= 0.05:
                self.lift_height, self.lift_still = local[2], newest["second"]
                self.lift_top = max(self.lift_top, local[2])
        if self.push:
            p = self.push
            seen = getattr(pad, "made_lines", {}).get(p["line"])
            if p["ended"] is None:
                if seen and seen[1] >= p["notes"]:
                    p["ended"] = second - max(0.0, now - seen[0])
                elif second - p["began"] > DEVICE_LOST:
                    p["ended"] = second
                else:
                    return
            settle = max(DEVICE_SETTLE, 2.0 * view.frame_time)
            if second < p["ended"] + settle:
                return
            r = self.read(samples, p["ended"] + settle)
            if r is None:
                if second < p["ended"] + settle + DEVICE_LOST:
                    return
                r = newest
            self.push = None
            self.judge(view, p, r, second)
            return
        if self.state in ("inside", "carried"):
            return
        if self.state == "lifted":
            if self.others is None or newest["second"] - self.lift_still < VOLUME_LIFT_STILL:
                return
            if not self.next_volume(second, newest):
                return
        if self.state == "waiting":
            why = None
            if self.global_index < 0:
                why = "at once"
            elif g is not None and self.base is not None and g != self.base:
                why = "global %d changed from %d to %d" % (self.global_index, self.base, g)
            elif second - self.done_at >= self.wait_most:
                why = "%.0f s after the device test, global %d unchanged" % (second - self.done_at,
                                                                           self.global_index)
            if why is None:
                return
            self.begin(view, second, samples, newest, why)
        self.act(view, pad, now, second, newest)

    def next_volume(self, second, r):
        """--volume-next, once the lift has stopped: the nearest volume not
        yet walked into whose box spans the unit's height (within
        VOLUME_FLOOR), placed in the world, flat distance from the unit's
        centre to its footprint; the walk goes straight to its middle.
        False when there is none (the player stands)."""
        import math
        v, unit, count = r["values"], r["unit centre"], r.get("volume count")
        best = None
        for k, cols in sorted(self.others.items()):
            if k in self.visited or (count is not None and k >= count):
                continue
            f = dict((role, v[c]) for role, c in cols.items())
            if any(f.get(role) is None for role in ("volume forward", "volume up", "volume position",
                                                     "volume extents")):
                continue
            if f.get("volume object") is not None and f["volume object"] != VOLUME_NONE:
                continue
            e = f["volume extents"]
            loc = volume_local(unit, f["volume position"], f["volume forward"], f["volume up"])
            if not -VOLUME_FLOOR <= loc[2] <= e[2] + VOLUME_FLOOR:
                continue
            dd = math.hypot(max(0.0, -loc[0], loc[0] - e[0]), max(0.0, -loc[1], loc[1] - e[1]))
            if best is None or dd < best[0]:
                best = (dd, k, f)
        if best is None:
            self.others = None
            self._row(second, "the lift stopped %.2f above volume %d's floor; no other volume on this floor" % (
                self.lift_height, self.index), r)
            return False
        dd, k, f = best
        self._row(second, "the lift stopped %.2f above volume %d's floor: on to volume %d, %.2f away" % (
            self.lift_height, self.index, k, dd), r)
        self.index = k
        self.visited.append(k)
        self.cols.update(self.others[k])
        self.centre = volume_centre(f["volume position"], f["volume forward"], f["volume up"], f["volume extents"])
        self.extents = list(f["volume extents"])
        self.way, self.at = [[self.centre[0], self.centre[1], r["point"][2]]], 0
        self.goal_best, self.goal_best_at, self.blocked = None, second, 0
        self.state = "walk"
        self.hops.append({"index": k, "distance": round(dd, 2), "began": round(second, 1), "inside at": None,
                          "extents": [round(x, 2) for x in self.extents]})
        return True

    def act(self, view, pad, now, second, r):
        p, d = r["point"], r["direction"]
        yaw = angles(d)[1]
        # a later way point this near: the loop of the way between is left
        # out; the way point reached: on to the next
        for k in range(len(self.way) - 1, self.at, -1):
            if flat(p, self.way[k]) <= VOLUME_CROSS:
                if k > self.at + 1:
                    self.cut += 1
                self.at, self.goal_best, self.goal_best_at = k, None, second
                break
        while self.at < len(self.way) - 1 and flat(p, self.way[self.at]) <= VOLUME_AT:
            self.at, self.goal_best, self.goal_best_at = self.at + 1, None, second
        goal = self.way[self.at] if self.way else self.centre
        left = flat(p, goal)
        if self.goal_best is None or left < self.goal_best - 0.1:
            self.goal_best, self.goal_best_at = left, second
        elif second - self.goal_best_at > VOLUME_STALL:
            self.stalls += 1
            self._row(second, "no nearer way point %d in %g s: on to the next" % (self.at + 1, VOLUME_STALL), r)
            if self.at < len(self.way) - 1:
                self.at += 1
            self.goal_best, self.goal_best_at, self.blocked = None, second, 0
            return
        if self.blocked >= 2:
            side, reads = FOLLOW_SWEEP[self.sweep % len(FOLLOW_SWEEP)], FOLLOW_STEP_READS
            self.sweep += 1
            self.steps_aside += 1
            self.blocked = 0
            self._push(view, pad, now, second, r, "sidestep",
                       [("stick", ["left", "%d" % side, "0"]), ("stick", ["left", "0", "0"], "+%dr" % reads)],
                       "the %s: a step %s (%d reads), blocked" % (self.name, "right" if side > 0 else "left", reads))
            return
        want = off(yaw, bearing(p, goal))
        if abs(want) > VOLUME_AIM and left >= FOLLOW_UNDER:
            reads = max(1, min(DEVICE_TURN_READS, int(round(abs(want) / max(self.turn_rate, 0.5)))))
            x = (-1 if want > 0 else 1) * self.turn_sign * self.turn_deflect
            self.turns += 1
            self._push(view, pad, now, second, r, "turn",
                       [("stick", ["right", "%.2f" % x, "0"]), ("stick", ["right", "0", "0"], "+%dr" % reads)],
                       "the %s: a turn %s %d reads (%.0f degrees toward way point %d)" % (self.name,
                           "left" if want > 0 else "right", reads, abs(want), self.at + 1), reads=reads, want=want)
            return
        reads = max(1, min(VOLUME_WALK_READS, int(round(left / max(self.walk_rate, 0.01)))))
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "0", "1"]), ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the %s: forward %d reads, %.2f to way point %d of %d" % (self.name, reads, left, self.at + 1,
                                                                                len(self.way)), reads=reads)

    def judge(self, view, p, r, second):
        DeviceAnswer.judge(self, view, p, r, second)
        self.last_push_end = p["ended"]
        if p["kind"] == "walk" and self.blocked == 0:
            self.sweep = 0

    def summary(self):
        inside = self.inside_seconds + (0.0 if self.inside_since is None else
                                        max(0.0, self.last_second - self.inside_since))
        return {"index": self.index, "state at the end": self.state, "global": self.global_index,
                "global first": self.base, "global changes": self.global_changes[:60],
                "device answered at run second": None if self.done_at is None else round(self.done_at, 1),
                "began at run second": self.began, "began why": self.began_why,
                "way points": len(self.way), "path points": self.path_points, "loops cut": self.cut,
                "walks": self.walks, "turns": self.turns, "steps aside": self.steps_aside, "stalls": self.stalls,
                "pushes": len(self.rows), "inside at run second": self.inside_at, "times inside": self.times_inside,
                "seconds inside": round(inside, 1), "volume": self.facts,
                "lifted at run second": self.lifted_at, "another level at run second": self.level_changed_at,
                "lift top": None if self.lift_top is None else round(self.lift_top, 2),
                "carried at run second": self.carried_at,
                "carried most": None if self.carry_most is None else round(self.carry_most, 2),
                "next": bool(self.others is not None or self.hops), "hops": self.hops,
                "turn reads": round(self.turn_rate, 2), "walk per read": round(self.walk_rate, 3),
                "problem": self.problem}


# --answer-level: the next level's own waits, read from its
# script threads (--scripts) once the volume answer has seen the level
# change. A wait is a thread whose innermost frame's expression holds a
# call of one of LEVEL_VOLUME_TESTS (--level-tests) with a constant first
# argument, under a sleep until (LEVEL_SLEEP_UNTIL): a test of objects (the
# players) in that trigger volume, as the
# second level's waits are (port/play: its script function 34
# on the player list: hs_volume_has_all). The answer waits
# for the player's own view (the camera within LEVEL_VIEW_NEAR, flat, of
# the first player's unit; an opening scene's camera is elsewhere), takes
# the waited volume whose box's middle is nearest the unit, reads its box
# once (a box placed in the world does not move), walks straight to its
# middle (a walk that gains nothing begins the search for a way round,
# Below; a scene on the way stops
# the pushes until it ends), and stands inside until no thread tests that
# volume for LEVEL_WAIT_GONE reads in a row: the wait passed.
# Then the next such wait. Every wait read is listed in the report, the
# ones it does not answer too.
# the script functions that test objects in a trigger volume, each with the
# volume as its first argument (src/hs_game_evaluators.cpp): 32 one object, 33
# any object of a list, 34 every object of a list (trigger_volume_has_listed_objects)
LEVEL_VOLUME_TESTS = (32, 33, 34)
# a thread waits on a condition while one of its frames is the script's
# sleep until (function 21, src/hs_script_execution.cpp's hs_evaluate_wait_for_condition: it
# evaluates its condition in a frame of its own above it, then sleeps);
# the innermost frame's expression is then the condition or a part of it.
# A thread in a plain sleep stops in its block (function 0), whose
# expression holds every statement of the block, the later tests too
LEVEL_SLEEP_UNTIL = 21
LEVEL_BLOCK, LEVEL_ALL = 0, 5   # the script functions that run their arguments in turn (the last one's value is theirs)
                                # and that give true when all of them do
LEVEL_BOOLEAN = 5               # the script type of a boolean constant (include/hs.h)
LEVEL_VIEW_NEAR = 1.0           # the camera this near the player's unit (flat): the player's own view
LEVEL_WAIT_GONE = 3             # reads of the threads in a row without the volume's test: the wait passed
LEVEL_WAITS_KEPT = 60           # the waits the report keeps
# Once a wait passes, the player stands while the same script
# goes on with anything but a wait on a volume, and that script's next
# volume wait comes before any other script's. The next level's script
# 337, past volume 28, calls script 334, which makes a machine far off and
# waits for its position (+0x140) to come down to 0.1; the game updates a
# machine only while its cluster is among the active ones (the clusters the
# players see: game_loop.cpp's game_clusters_update, src/object_lifecycle.cpp's
# object_is_in_clusters), and in earlier runs the machine stopped
# within a second of the answer's first walk toward another script's
# volume (4 runs of 4), its position at 0.82 to 0.95 to the limit
LEVEL_STAND_MOST = 600.0        # seconds stood for one script at most; then the other scripts' waits
LEVEL_STAND_LONGEST = 1800.0    # and this long in all when the script goes on step by step
# and for a script that waits for nothing but a script global, in a level
# without a way file (the fifth level's script 415, past volume 9,
# stood for 320 s by one run while script 410 waited for volume 11)
LEVEL_STAND_GLOBAL = 45.0
LEVEL_ROW_AFTER = 30.0          # seconds after a passed wait before a structure row with no stand for it is gone for
LEVEL_SLEEP_FINISHED = -1       # a script thread's sleep once it has run to its end
# In 1 run of 6 the machine's wait did not pass in a 600 s stand
# at the usual place (the clusters the game keeps active are the ones the
# players see). So after LEVEL_STAND_LOOK seconds of a stand the view is
# turned LEVEL_STAND_TURN degrees to the right every LEVEL_STAND_LOOK_EVERY
# seconds (a look round, a full circle in 3 minutes), the player still
# standing where the wait passed
LEVEL_EQUAL = 13            # the script function that compares two values for being the same
LEVEL_GO_ON = (510,)        # script functions no stand changes: 510 gives the index of the level's current structure
                            # (src/hs_game_evaluators.cpp, hs_evaluate_current_bsp), which changes where the player goes
LEVEL_BACK_SETTLE = 30.0    # so long after a set back a unit found out of the box was moved by it, not carried
LEVEL_RATE_WALKS = 5        # walks before a walk's size is checked against the largest so far
LEVEL_RATE_KEPT = 12        # the walks its size is taken from
LEVEL_RATE_JUMP = 2.0       # a walk that moved the unit this many times the largest walk's size is no walk
LEVEL_STAND_LOOK = 75.0
LEVEL_STAND_LOOK_EVERY = 20.0
LEVEL_STAND_TURN = 40.0
LEVEL_STAND_TURN_READS = 12     # the most reads of one such turn


# A wider search for a way round. The straight walk to the next
# level's volume 12 stopped at a wall 10.2 from the box's middle in 5 runs
# of 5, and the steps aside did not get round it. So once the
# straight walk gains nothing (LEVEL_SEARCH_AFTER walks in a row that
# brought the unit less than 0.1 nearer the middle, or two blocked ones),
# the level answer searches: a flat grid of cells LEVEL_CELL wide (--level-cell)
# laid from where the unit stands, every cell taken as open until a step
# into it fails; the shortest way over the cells not yet found shut, to
# the nearest cell of the box's footprint, planned again after every step;
# each step one push of the move stick toward the next cell's middle,
# whichever way the view points (no turn: the stick's direction is the
# cell's bearing from the view's). A step that brings the unit less than
# LEVEL_SEARCH_GAIN of what a free walk would (and under 0.1 always) failed,
# as did one that slid into a third cell (under LEVEL_SEARCH_SLID of a free
# walk's gain) and one not there after LEVEL_SEARCH_TRIES pushes:
# that step is shut both ways, and a cell not got into from
# LEVEL_SEARCH_SIDES sides is taken as solid. With no way left, what was
# found shut is forgotten LEVEL_SEARCH_FORGIVE times (something that moved
# may have stood there), then the wait is left alone; so it is after
# LEVEL_SEARCH_MOST seconds of search.
# The box may be on another floor (earlier runs: the next level's
# volume 7 is 1.63 above the unit's centre where the flat search ended
# under it, 6 runs of 6). So a place is a cell on a floor LEVEL_FLOOR high,
# counted from the unit's height where the search began; the places to get
# to are the footprint's cells on the floors whose heights meet the box's;
# a step into a cell the unit has not stood in may lead a floor up or
# down, at LEVEL_SEARCH_CLIMB more; and what a step that worked led to is
# kept. So with the box above, the cells not yet stood in that are nearest
# it by steps and floors together are tried first, those next to the
# highest places found before the others.
LEVEL_CELL = 1.0                # the search's cells are this wide (flat); 0: no search (--level-cell)
LEVEL_SEARCH_AFTER = 3          # walks in a row that gained under 0.1 on the box's middle: the search begins
LEVEL_SEARCH_REACH = 48         # the grid reaches this many cells each way from the search's first
LEVEL_SEARCH_READS = 12         # the most reads of a step's push
LEVEL_SEARCH_GAIN = 0.3         # a step that gained less than this share of a free walk's distance failed
LEVEL_SEARCH_SLID = 0.75        # so did one that ended in a third cell with less than this share of it (a slide)
LEVEL_SEARCH_TRIES = 4          # and one whose cell the unit is not in after this many pushes
LEVEL_SEARCH_DOUBT = 2.0        # a cell costs this much more to plan through for each step into it that failed
LEVEL_SEARCH_SIDES = 3          # a cell no step got into from this many cells is taken as solid
LEVEL_SEARCH_MARGIN = 0.5       # the cells to get to: their middles this far inside the box's footprint (or a
                                # quarter of the box's extent, if that is less)
LEVEL_FLOOR = 1.0               # the search's floors are this high: a place is a cell on a floor
LEVEL_SEARCH_FLOORS = 12        # floors above and below the search's first that a box can be on
LEVEL_SEARCH_CLIMB = 1.0        # a step into a cell not yet stood in costs this much more when planned to lead a
                                # floor up or down (stairs not yet found)
LEVEL_SEARCH_FORGIVE = 2        # with no way left, the failed steps are forgotten this often
LEVEL_SEARCH_MOST = 1500.0      # seconds a search goes on at most; then that wait is left alone
# A finer search near a box on another floor. Without it
# searches for the next level's volume 7 (2.0 above the lowest room's floor)
# walked that whole room and came up the stair beside the box in 1 run of
# 18. The records of one batch (the unit's centre in the box's own frame)
# show why: the stair is two flights about 1.0 wide, the lower one rising
# away from the box to a landing 1.0 up, the upper one coming back beside
# it; a step of a grid 1.0 to 2.0 wide lands on a flight only where a
# cell's middle happens to lie on it, and a floor 1.0 high does not tell
# the landing from a platform 0.5 high in the same room, so nothing made
# the search try the cells beside the landing first. So once a search
# whose box is on another floor has brought the unit within
# LEVEL_FINE_BEGIN of the box's footprint (flat), a second grid is laid
# there: cells LEVEL_FINE_CELL wide (a passage 1.0 wide always holds a
# cell's middle a quarter of a cell or more from its sides), floors
# LEVEL_FINE_FLOOR high, only the cells whose middles are within
# LEVEL_FINE_REACH of the footprint, and a step into a cell not yet
# stood in LEVEL_FINE_CLIMB dearer when planned to lead a floor up or
# down, so the cells beside the highest places stood in are tried before
# those beside lower ones. Its steps are judged as the wide grid's are;
# while the unit is outside its cells the wide grid's steps bring it back.
# With no way left in it after its forgettings, or after LEVEL_FINE_MOST
# seconds, the wide search goes on alone.
LEVEL_FINE_CELL = 0.5           # the finer grid's cells; 0: no finer search (--level-fine)
LEVEL_FINE_FLOOR = 0.5          # and its floors
LEVEL_FINE_BEGIN = 2.5          # it begins once the unit is this near the box's footprint (flat)
LEVEL_FINE_REACH = 4.5          # its cells: their middles within this of the footprint (flat)
LEVEL_FINE_CLIMB = 3.0          # a step into a cell not yet stood in, planned to lead a floor up or down
LEVEL_FINE_MOST = 1200.0        # seconds of it at most
# In the finer grid a cell is given up as solid only once a step into it
# has failed from every cell beside it that the unit has stood in: a
# stair's first cell is entered from one side only, and three steps across
# its corners and its side walls had it written off (the stand-in level of
# the tests, as earlier runs). And a failed step makes only the steps
# across a corner into that cell dearer (LEVEL_SEARCH_DOUBT, once): a
# straight step from a side not yet tried costs what any step does, so the
# try from the next side comes before the far cells.
# A step that raised the unit LEVEL_CLIMB_RISE or more toward a box above
# is followed by a step the same way before anything is planned (in either
# grid): a flight of stairs touched once is climbed to its top.
LEVEL_CLIMB_RISE = 0.1
LEVEL_FINE_SETTLE = 0.5         # what a straight step into a cell with a failed step is cheaper by, in the finer grid
# A finer search that gave up can go on, this often, from a part
# of its grid the unit never stood in or beside (the wide search came round
# to another side of the box). Measured on the tests' rebuilt stand-in
# (strip_level: the stair's foot reached only from the room beyond a wall)
# with 3: it went on twice in each of three runs, once in the wrong corner
# of the near room and once in the far room, and still did not come to the
# strip in 3,000 s (it tries the wall between the rooms cell by cell); so
# it is off (0), and the kept way (--level-way) is what climbs that stair
LEVEL_FINE_AGAIN = 0
# Where the level changes its structure. Script 337's last wait
# (and script 387's from the level's start) is for the index of the level's
# current structure (g_scenario_loaded_structure, read by script function 510) at 2 or more.
# The game changes the structure by itself: the scenario holds a table of
# structure changes (their count at +0x130, the rows at +0x134, 14 bytes a
# row: a trigger volume's index at +0, the structure the row is for at +2,
# the structure it changes to at +4), and the players' update
# (src/player_lifecycle.cpp) tests each player's unit against the volume of
# every row whose structure is the current one (trigger_volume_contains_object) and asks
# for the row's other structure (main_ask_to_change_bsp). So for a wait on the
# structure index the level answer reads that table, takes the rows of the
# current structure (those that lead toward the index the wait compares
# with first), and walks to a row's volume as to a waited one; the change
# is done when the current structure's index reads another. A row whose
# volume the unit has stood in STRUCTURE_INSIDE seconds with no change is
# left alone.
STRUCTURE_NOW = "g_scenario_loaded_structure:u16"                  # the index of the level's current structure (0xffff: none)
STRUCTURE_COUNT = "g_scenario->0x130:i32"         # the scenario's structure changes: how many
STRUCTURE_ROWS = "g_scenario->0x134->0x%x:u16"    # a field of a row
STRUCTURE_ROW = 14                              # bytes a row
STRUCTURE_FIELDS = (("volume", 0), ("from", 2), ("to", 4))
STRUCTURE_MOST = 64                             # rows read at most
STRUCTURE_INSIDE = 30.0
# A way kept from earlier runs (--level-way FILE). The search
# finds the next level's volumes 12 and 13 in every run and the stair to
# volume 7 in 2 runs of 30: the flight is entered from
# one end of a strip of floor under the box. A way that a run has walked
# is the same in every run (a level's places do not move), so it is kept
# as places and walked again: a text file of lines
#   level N                 the level it is for, by its count of trigger volumes
#   start X Y Z DEGREES     the player's start there: the unit's centre in the
#                           world and the way the view points (flat), as measured
#   way V  X Y Z  X Y Z ..  places to walk through, in turn, to trigger volume V
#   hold V  global G is N | global G not N ..  [most SECONDS]
#                           the walk to V is not begun until the level's script
#                           globals read so (the player stands where it is,
#                           and no other script's wait is gone for)
#   after V  global G is N | global G not N ..  [most SECONDS]
#                           the wait for V is not gone for until the globals
#                           read so; every other wait is, meanwhile
#   onward V W  [SECONDS]   once V's wait has passed and its script has gone on
#                           for SECONDS (WAY_ONWARD) with no wait of its own on
#                           a volume, the way to W is walked during the stand;
#                           with 0 seconds it is begun in V's box, as soon as
#                           the unit is inside. A W with a "fly" line is flown
#                           to, though no script asks for it yet
#   once V V ..             a goal that is gone for once, whichever script asks
#                           for it again
#   over V  global G is/not N ..   the goal V is past once these script globals
#                           read so, though a script asks for it: a run from a
#                           save has not seen it pass
#   edges V V ..            on the way to V, and in a stand after it, there is
#                           nothing beside the floor: the unit backs away or
#                           steps aside only to where it, or the way, has been
#   stand V  X Y Z          once V's wait has passed and its script goes on,
#                           the player stands at this place (a few pushes to it)
#   avoid V  X Y R          for V's search, the cells within R of (X, Y) are shut
#   hole X Y Z R            a hole in a floor of height Z, within R of (X, Y): a
#                           push of any kind that would lead over it is turned
#                           to pass it by, and no way is planned through it
#   dash V                  the way to volume V is run with the stick kept over
#                           from push to push (DASH_READS)
#   rest V X Y Z            on the run way to volume V the unit stands at this
#                           place of it until its shield is whole
#   run V                   the way to V is run (WAY_RUN_READS below)
#   cover V X0 X1 Y0 Y1 [Z0 Z1]  X Y Z  X Y Z ..
#                           from inside that box a retreat goes by these places
#                           to the last (LEVEL_COVER_CLOSE below)
#   jump V  X Y Z           the leg to this place of the way to V is a jump
#                           from the place before it, crouched in the air
#                           (a landing 1.0 up, from which a stair
#                           goes on; port/play came up so, where a
#                           plain jump reaches 1.08 and a crouched one 1.3)
#   leap V  X Y Z  [RUN]    the leg to this place of the way to V is a run from
#                           the place before it, with a plain jump after RUN of
#                           it (WAY_LEAP_RUN): over a gap
#   or V N  X Y Z  X Y Z .. the Nth other way to V (from 1): taken in turn when
#                           a door on the way before it stays shut
#   press V  X Y Z          a switch beside the way to V, or beside one that
#                           leads into it: used from the way's place nearest
#                           to it until something near it moves, then on
#   board V  X Y Z  X Y Z ..  where the vehicles stand that the way to V is
#                           flown in, the better one first
#   fly V  X Y Z  X Y Z ..  the flight's places; at the last one out of the seat
# with every place in the player's start frame, the one port/play's notes
# use: X forward along the start's facing, Y to its left, Z up, from the
# unit's centre at the start. Without a start line the frame is the first
# settled read of the player's own view in the level. A way is joined at
# its place nearest the unit (within WAY_REACH flat and WAY_HIGH in height;
# otherwise the wait is answered as without a way), with the file's ways
# that lead to its first place before it (WAY_LINK); each place is a push
# of the move stick straight at it, as the search's steps are, and is
# reached within WAY_AT (flat) and WAY_HIGH (height); WAY_FAILS pushes in a
# row that gain nothing go back one place, and after WAY_BACKS such
# returns the way is left and the straight walk and the search go on from
# where the unit stands. Past the last place the walk goes for the box's
# middle as before.
WAY_AT = 0.35
WAY_HIGH = 0.6
HOLE_HIGH = 1.2                 # a hole counts for a unit within this of its floor's height
HOLE_COAST = 0.5                # how much further than its push a unit may slide
# The unit up to this much over a place stands on a thing that lies there and
# is at the place (two runs stood 0.88 over a place on the way
# to volume 21, 0.03 to 0.14 from it, gave the way up and were killed as they
# searched for another).
WAY_OVER = 1.0
WAY_JOIN = 4.0
WAY_FLUNG = 8.0                 # a unit this far from the way's next place and the one before is off it
# a wait gone for joins its way from this far when no place of it
# is nearer: two walks of one batch found it 4.04 and 4.29 away, and their
# searches went on from there to the runs' ends
WAY_REACH = 6.0
WAY_LINK = 2.0                  # a way whose last place is this near another's first leads on into it
EDGE_STAND_FAR, EDGE_STAND_READS = 9.0, 8       # a stand place with edges beside it: from how far off the unit goes back, the longest push
WAY_STAND_PUSHES = 6            # pushes at the most toward a stand place
WAY_FAILS = 3
WAY_TRIES = 8                   # pushes at one place, failed or not, that count as WAY_FAILS failed in a row
WAY_BACKS = 3
WAY_HOLD_MOST = 900.0           # seconds a hold lasts at most when its line gives no "most"
WAY_SETTLED = 0.5               # degrees and distance within which two reads in a row are a settled start
WAY_FRAME_WAIT = 10.0           # seconds the level answer waits for that settled read before its first push
LEVEL_WAY_FILE = "ways/level-way.txt"        # beside this file: the kept way of the level after the second
# What kills the player's unit. Units died in the third level's
# room beyond volume 13's door in 17 of 26 entries and near trigger volume
# 0 in 6 runs of 6, and nothing told by what. So the level answer reads,
# every LEVEL_VITALS_EVERY seconds, the player's unit's body and shield
# vitality (OBJECT_VITALITY) and every other unit the object headers hold
# (Watcher.objects: a biped or a vehicle with a body above 0): how many
# stand within 5, 10 and 20 of it (flat), on its team and on another, and
# the nearest LEVEL_NEAR_KEPT of another team within LEVEL_NEAR_UNITS
# (distance, height, place in the player's start frame, body and shield).
# A read whose shield fell LEVEL_HIT_DROP or more, or whose body fell, is
# a hit; a set back of the level after its reads is a death, kept with the
# last reads before it. Counts, distances and places only: no name.
PLAYER_UNIT_HANDLE = "g_player_records->0x44->0x2c:i32"
# The doors near the unit. Two places past the third level's volume
# 17, where some units went through at once and others stood to their death,
# looked like doors; these reads showed that one is none and
# the other opens by a script alone. How the game's machines open
# (src/machine_object_type.cpp, the machine's update): a machine of type door opens by itself while a living biped or vehicle is
# within its activation radius, looked at every fourth tick, unless its
# flag DOOR_NOT_ITSELF is set; and while it is shut, one with DOOR_ONE_SIDE
# opens for nobody who stands on its front side, one with
# DOOR_ONE_SIDE_PLAYER for no unit a player holds. So every DOOR_EVERY
# seconds the level answer reads the doors within DOOR_NEAR of the unit:
# how far open each is, its flags, on which side the unit stands and how
# many other units are within its radius; a row is kept when a door begins
# to open, is open, begins to shut or is shut.
OBJECT_MACHINE = 7              # the object headers' type byte of a machine
# What stands on a leg of a way whose pushes gain nothing. The
# loose containers before the fourth level's volume 50 are no part of the
# level's mesh: each place that held the unit cost the planner a little, and
# it took six ways and 150 s to come round one. The objects read there (a
# vehicle, scenery, a control, a crate) go to the planner as places to keep
# clear of, THING_ROUND more than each one's own radius about.
OBJECT_THINGS = (1, 6, 8, 11)
# a unit this near the walk to a place, flat, stands in its way (
# only named, in the row of the pushes that gained nothing)
STANDS_NEAR, STANDS_HIGH, STANDS_ACROSS = 1.8, 1.6, 0.8
THING_LEAST, THING_MOST, THING_ROUND, THINGS_KEPT = 0.2, 4.0, 0.2, 24
# A file's way that is held, or that the unit was pushed off, is
# come back to: a way is planned round what holds it to one of its next places,
# the first that lies DETOUR_ON along it or more and DETOUR_CLEAR from
# everything known to stand there, then one further on, and the file's own places
# go on from it. Before, the way planned led to the volume itself and the file's
# was never taken up again: earlier runs left it so at (9.9 532) and lost four
# lives at the next loose things, which the file's way goes round. DETOURS of
# them for one volume; after that, or where none is found, the way to the volume
# as before.
DETOUR_ON, DETOUR_CLEAR, DETOUR_TRIES, DETOURS = (3.0, 8.0, 16.0, 30.0), 0.6, 4, 8
MACHINE_SIZE = 0x1d4            # the bytes of a machine read
MACHINE_AT = {"definition": 0x0, "centre": 0x30, "radius": 0x3c, "forward": 0x70, "group": 0x13c, "open": 0x140,
              "moving": 0x144, "flags": 0x1cc}
MACHINE_DEFINITION = {"radius": 0x118, "type": 0x11c, "seconds": 0x120}    # in its definition
MACHINE_DOOR = 0                # the definition's type of a door
DOOR_NOT_ITSELF, DOOR_STAYS, DOOR_ONE_SIDE, DOOR_ONE_SIDE_PLAYER = 1, 2, 4, 8
DOOR_EVERY = 0.5
DOOR_NEAR = 6.0
DOOR_ROWS = 60                  # rows kept a door
STAY_MOST = 300.0               # seconds a "stay" line keeps the unit back from a shut door
DOOR_NOTES = 200                # doors kept (every door the level holds; rows only while near)
# A way walked at a shut door stands beside it, DOOR_BESIDE from
# its middle or nearer, and may fight there: a door opens for a unit within
# its radius up to 4 ticks after it came and takes about a second to open
# (one run's reads), where three pushes at it that gained nothing took the
# unit a place back, out of its reach
DOOR_WAIT, DOOR_BESIDE, DOOR_ACROSS, DOOR_HIGH = 25.0, 0.9, 0.8, 1.0
LEVEL_WAY_FIRST = True          # a wait the way file has a way for (near the unit) goes before any other
LEVEL_VITALS_EVERY = 1.0
LEVEL_NEAR_UNITS = 25.0
LEVEL_NEAR_KEPT = 6
LEVEL_HIT_DROP = 0.1
LEVEL_VITAL_ROWS = 800          # reads kept for the report (each one that changed)
LEVEL_HITS_KEPT = 400
LEVEL_RECENT = 6                # reads kept for a death's record
# Who struck the unit. The game keeps the last four that hurt a unit
# in the unit (0x2f0: the game time, how much in all, the object, the player:
# src/unit_object_type.cpp, unit_remember_attacker). Read once more after the player has no
# unit any longer, for STRIKE_AFTER seconds, by the handle it had: some lives ended
# from a whole body between two reads, and no read said what by.
UNIT_STRIKES, UNIT_STRIKE_SIZE, STRIKE_AFTER = 0x2f0, 16, 6.0
# The retreat (as port/play's driver does it):
# with its shield under LEVEL_SHIELD_LOW the unit goes back along its own
# track (its places LEVEL_TRACK_STEP apart) to the latest place it stood
# at with a full shield LEVEL_RETREAT_MIN or more back along the track,
# stands there until its shield is LEVEL_SHIELD_FULL again or
# LEVEL_RETREAT_MOST seconds have gone, and then walks on (a kept way
# joined again at its nearest place); a place of the track not reached in
# LEVEL_RETREAT_PUSHES pushes is passed over; a body that falls
# LEVEL_RETREAT_BODY more while it stands sends it further back. No
# retreat within LEVEL_RETREAT_NEAR of the box's middle (the unit goes in).
LEVEL_RETREAT = True
LEVEL_SHIELD_LOW = 0.45
LEVEL_SHIELD_FULL = 0.95
LEVEL_TRACK_STEP = 0.5
LEVEL_TRACK_KEPT = 240
LEVEL_TRACK_LOOP = 0.7          # two places of the track this near are one: a retreat leaves out what lies between
# (after two retreats and walks on again the track led back, on and
# back once more, and the third retreat walked its unit at the enemies)
LEVEL_RETREAT_MIN = 4.0
LEVEL_RETREAT_WAY = 8.0         # with a track shorter than that, so far back by the way's own places
LEVEL_RETREAT_MOST = 40.0
LEVEL_RETREAT_PUSHES = 2
LEVEL_RETREAT_BODY = 0.2
# A shield that has not risen for this long is in somebody's fire
# where the unit stands: further back, or on. Of 16 stands to a full shield 15
# took 6.3 s or less (5.1 in the middle); two of 24 and 27 s with the shield never
# up were the unit's end.
LEVEL_RETREAT_FILL = 9.0
LEVEL_RETREAT_NEAR = 2.5
# A fight that ends for the retreat's turn where no retreat can begin (after a leap there is no track behind the
# unit; at the middle of a volume it has stood in there is none either) began and ended each second, and the unit
# stood 17 s with 15 rounds until it was dead. For this long after such a turn the fight goes on.
LEVEL_RETREAT_NONE = 10.0
LEVEL_RETREATS_KEPT = 80
# A wait that asks the player to be OUT of a volume. After the
# level's structure change script 341 waits until neither the player nor a
# group is in volume 45 (each volume test under a "not", script function
# LEVEL_NOT, with an "and" over them): the box lies behind a door that
# opens only while a unit stands beside it, and the script's groups come
# out of it through that door. So for a wait whose tests of a volume are
# all under an odd number of nots the answer walks the way file's way,
# which ends outside the box, to its end (also once the wait has passed),
# and stands there; without a way it goes no nearer the box than
# LEVEL_OUT_NEAR, and a unit found in the box walks out of it. The wait is
# left alone after LEVEL_OUT_MOST seconds.
LEVEL_NOT = 25                  # the script function whose one argument it turns over
LEVEL_OUT_NEAR = 2.0
LEVEL_OUT_MOST = 900.0
# A set back makes the unit stand until its shield is full, and
# LEVEL_BACK_REST seconds for each set back in a row to the same game time
# (within LEVEL_BACK_SAME ticks), at most LEVEL_BACK_REST_MOST (a
# unit that walked on at once was killed again soon after). A
# hit ends it: before the third level's volume 31 the checkpoint
# is in the enemies' fire, the shield never filled, and seven lives (five of
# earlier runs) ended there 1,012 to 1,023 ticks
# after the checkpoint without a step
LEVEL_BACK_REST = 6.0
LEVEL_BACK_REST_MOST = 45.0
LEVEL_BACK_SAME = 200
# A fall off a way's heights (a push off a ramp's side) joins the
# way again at its nearest place whose height fits, this often a way
WAY_FALLS = 4
# A floor that moves with the unit on it (the arm of the big gun
# before the lift goes 2.7 to 4.7 down and up again in 22 to 37 s). It is
# taken for one when two reads in a row, WAY_RIDE_READS seconds apart at the
# most, each carry the unit WAY_RIDE_UP or more the same way up or down and
# twice as far as they move it flat; for WAY_RIDE_FOR seconds then, within
# WAY_RIDE_NEAR of that place, a place of the way is reached by its flat
# distance alone.
WAY_RIDE_UP, WAY_RIDE_READS, WAY_RIDE_FOR, WAY_RIDE_NEAR = 0.2, 4.0, 45.0, 8.0
# A place ahead further away than this is gone on from after a
# fall only if none behind is nearer (one run fell off the second ramp's side
# and took a place 4.0 away on the floor beyond the wall for the next one:
# 12 pushes at the wall, then the way left)
WAY_AHEAD = 2.0
# A wait left alone after its way and the search failed is gone
# for again, at most WAY_AGAIN times, once no other wait is left within
# WAY_ELSE of the unit (a run knocked off the way to volume 0 took
# the table's next row, a volume 69 away, and walked against a wall for it)
WAY_AGAIN, WAY_ELSE = 3, 20.0
# Once WAY_STUCK pushes in a row at a place more than WAY_FAR
# away moved the unit less than WAY_STILL, or less than WAY_STILL_PART of
# the free walk's length (a push from the place before the sill
# crept 0.13 to its foot and lost 2.4), every other push jumps (the jump
# button held WAY_JUMP reads with the stick): a low sill at the upper
# floor's edge stopped 5 walks of 5 in one batch of runs. (A jump after
# every push that gained nothing, one batch, overshot the places a unit was
# already near and swung round them: 41 to 60 pushes for 15 places.)
WAY_JUMP = 2
BLIND_JUMP_UP = 0.15        # beside an edge a held push jumps only at a place this much higher than the unit
WAY_LEAP_RUN = 1.2          # a leap's run before its jump: from standing a crouched jump carried 0.9 flat
WAY_LEAP_OVER = 0.6         # nearer the landing than this part of its leg, at its height and not falling: the leap is over
WAY_LEAP_FALL, WAY_LEAP_WAIT, WAY_LEAP_WAITS = 0.15, 0.4, 5     # falling: this much in so many seconds; looked at so often
WAY_HOPS = ("crouched", "leap")         # the legs that are a jump from the place before them, tried from there again
WAY_CROUCH, WAY_CROUCH_REACH = 8, 8     # the crouch button's hold in a crouched jump, the push's least reads
# The place a jumped leg starts from is its run-up, and a tenth
# decides it (port/play: before volume 39 the two of ten tries
# from 1.39 and 1.45 before the landing were up, the eight from 1.55 to 2.3
# came down under it; two of one run's from 0.41 and 0.70, at its foot, gained
# nothing). So that place counts as come to once the unit is as far from
# the landing as it is, WAY_RUN_UP less or WAY_RUN_UP_OVER more, and within
# WAY_ON of it, by pushes cut down to the distance, WAY_AIMS at most; a jump
# that was not up goes back to it at once, WAY_LEAPS times, not from where
# the unit fell
WAY_RUN_UP, WAY_RUN_UP_OVER, WAY_AIMS, WAY_AIM_PUSH, WAY_LEAPS = 0.15, 0.1, 8, 0.4, 8
WAY_STUCK, WAY_STILL, WAY_STILL_PART, WAY_FAR = 2, 0.12, 0.15, 0.5
WAY_ON = 0.45                   # how near a leg (flat) the unit counts as past its first place
LEVEL_TRACK_DROP = 0.6          # a fall this high between two places of the track: nothing before it can be walked back to
# Nor over a gap this wide: a vehicle pushed one run's unit 23 along
# the ground within 5 s in the fourth level's open ground, went back over that
# stretch, and then on again to where it had been left, twice
LEVEL_TRACK_GAP = 6.0
# The fight. By walking alone the third level cannot be passed: on the default
# difficulty the room beyond volume 13's door ended every try, and after
# the structure change script 341 waits for its squads' counts to fall. So
# (as port/play's driver does) the answer turns the view at
# the nearest enemy and holds the trigger: an enemy is a biped with a body
# whose team is not at peace with the unit's by the game's own table
# (TEAMS_AT_PEACE: 16 bits a team, src/game_allegiances.cpp's game_is_team_hostile; by it
# the allied squads are none).
# It begins with an enemy within LEVEL_FIGHT_NEAR, or within
# LEVEL_FIGHT_RANGE when the unit was hit in the last LEVEL_FIGHT_HIT
# seconds; each push is a turn, an up or down, or a burst once the view is
# within LEVEL_FIGHT_AIM degrees of the enemy (more for a near one: the
# angle LEVEL_FIGHT_WIDE makes at its distance) with no unit at peace
# nearer in that line (LEVEL_FIGHT_ALLY seconds before that enemy is tried
# again). An enemy whose vitality LEVEL_FIGHT_DRY bursts in a row left as
# it was (a wall between) is let be for LEVEL_FIGHT_LET seconds. A fight
# ends with no enemy left to fight, with none within LEVEL_FIGHT_NEAR and no
# hit for LEVEL_FIGHT_HIT seconds, or after LEVEL_FIGHT_MOST seconds; then
# the walk has LEVEL_FIGHT_REST seconds (LEVEL_FIGHT_LET after a fight that
# told on nobody), cut short by a hit with an enemy within
# LEVEL_FIGHT_NEAR. A retreat does not begin with an enemy within
# LEVEL_FIGHT_CLOSE (they follow it), and a unit that moves back
# does not fight until it stands.
LEVEL_FIGHT = True
TEAMS_AT_PEACE = "g_game_allegiance_globals->0x%x:u16"
TEAMS_AT_PEACE_AT, TEAMS = 0xc4, 16
LEVEL_FIGHT_NEAR = 4.0
LEVEL_FIGHT_RANGE = 6.5         # (at 9.0 two runs took 59 rounds for 1.0 of an enemy's
#                                 vitality from 6 to 9 away and 38 from nearer)
LEVEL_FIGHT_CLOSE = 3.0
LEVEL_FIGHT_HIGH = 1.6          # an enemy this much higher or lower (another floor) is not fought
# (unless the planner says the unit can see it, in the open or on a
# stair; then up to this much higher or lower, and this many times its distance)
LEVEL_FIGHT_SEEN, LEVEL_FIGHT_STEEP = 5.0, 1.5
# (no further than LEVEL_FIGHT_RANGE even while the unit is hit from there: 12.0
# was tried with a weapon fired pull by pull at enemies the planner saw, and
# 39 bursts in its 10 fights from over 6.5 only took 0.67 in all and none down)
LEVEL_FIGHT_HIT = 8.0
LEVEL_FIGHT_TOLD = 3.0          # a fight goes on with an enemy further off while its vitality has fallen this lately (let go with its
                                # shield down, it had a whole one again at the next meeting)
LEVEL_FIGHT_VITALS = 0.4        # seconds between two reads of the units while a fight is on
LEVEL_FIGHT_AIM = 6.0
LEVEL_FIGHT_PITCH = 8.0
LEVEL_FIGHT_WIDE = 0.3
# (up and down, and to the side for one never seen with a shield,
# less: one run fired 50 rounds at a small enemy 0.7 away with the view 13 to
# 22 degrees over its middle and took nothing)
LEVEL_FIGHT_THIN, LEVEL_FIGHT_LOW = 0.2, 0.12
LEVEL_FIGHT_NUDGE = 3           # the most reads the view is brought nearer for while the trigger is held
LEVEL_FIGHT_LINE = 8.0          # degrees either side of the line of fire a unit at peace is kept out of
LEVEL_FIGHT_DRY = 4
LEVEL_FIGHT_LET = 25.0
LEVEL_FIGHT_ALLY = 8.0
LEVEL_FIGHT_TURN = 14           # the most reads of a turn at an enemy (the walk's turns: DEVICE_TURN_READS)
LEVEL_FIGHT_MOST = 60.0
LEVEL_FIGHT_REST = 8.0
LEVEL_FIGHTS_KEPT = 200
# A stand on a count of the living. After the structure change
# script 341 waits until none of a squad is left (script function 326,
# hs_evaluate_ai_population in src/hs_game_evaluators.cpp): in 3 runs of
# one batch of runs the allied squads saw to it within 20 seconds, in one
# they did not and the answer stood for the rest of the run. So from
# LEVEL_HUNT_AFTER seconds of such a stand on the unit walks to the nearest
# enemy within LEVEL_HUNT_FAR, on its floor, no further than
# LEVEL_HUNT_LEASH from where the stand began, until the fight's range; a
# push that moved it less than LEVEL_HUNT_MOVED is followed by one with a
# jump, then by one to the side, and after LEVEL_HUNT_BLOCKED such pushes in
# a row that enemy is let be for LEVEL_HUNT_LET seconds. (A
# group's vitality, function 328, hs_evaluate_ai_vitality there, is such a wait too:
# script 373 waits past volume 29 until a group is down to 0.35 of it, and
# one run stood there.)
LEVEL_LIVING = (326, 328)
LEVEL_HUNT_AFTER = 20.0
LEVEL_HUNT_FAR = 15.0
LEVEL_HUNT_LEASH = 9.0
LEVEL_HUNT_MOVED = 0.15
LEVEL_HUNT_BLOCKED = 6
LEVEL_HUNT_LET = 40.0
# Such an enemy is also let be once LEVEL_HUNT_STALE pushes in a
# row brought the unit no LEVEL_HUNT_NEARER nearer to it than it had been,
# whatever they moved it (earlier runs: 182 pushes in 602 s at an
# enemy 7.5 away behind a wall, each step to the side taken for a gain),
# and each time for twice as long as the time before, at most eight times
LEVEL_HUNT_NEARER = 0.3
LEVEL_HUNT_STALE = 8
# A door does not shut while a living unit is in its reach, and a script may wait for the shut door behind the player: with
# the unit in a waited volume's box for DOOR_HUNT_AFTER seconds and a door near it held open by somebody, the enemies are
# gone for as in a stand on a count of the living, DOOR_HUNT_MOST seconds at the most, then the unit is back in the box.
# The game counts every unit whose own sphere meets the door's and that is not marked dead: a body that lies there with
# nothing left of it can be one that only seems dead, and is struck until it is.
# The player's own unit holds it as well: a walk ends as soon as the unit is in the box, which can be within the door's reach.
# So after DOOR_LEAVE_AFTER seconds there the unit goes on to a place of the box that is out of it, DOOR_LEAVES pushes at most.
DOOR_LEAVE_AFTER, DOOR_LEAVES = 4.0, 16
DOOR_HUNT_AFTER = 20.0
UNIT_DEAD, UNIT_DEAD_BIT = 0x10a, 2             # the word of a unit's flags that says it is dead
DOOR_HUNT_MOST = 90.0
DOOR_HUNT_STILL = 6.0           # seconds with nobody to walk to after which such a hunt ends
# The weapons the unit holds. Without them bursts told less and
# less as a run went on (72 of them on nobody in the last 800 s, an
# enemy in plain view 3 away): the weapon was empty. So with the unit's
# vitality the answer reads its weapon slot in hand, its four weapons
# (include/unit_weapon_views.h) and each one's rounds, loaded and not
# (src/weapons.cpp's first magazine). A weapon that has had rounds and has
# none is empty; one that never had any (it needs none) is taken for empty
# once LEVEL_ARMS_DRY bursts of it in a row told on nobody. With an empty
# weapon in hand and another that is not, the fight changes weapons; an
# enemy within LEVEL_MELEE is struck, not shot, which needs no rounds; with
# every weapon empty the fight walks up to an enemy within LEVEL_CHARGE and
# strikes it, and between fights the unit goes to a weapon with rounds that
# lies within LEVEL_ARMS_FAR on its floor and takes it (the action button
# held LEVEL_ARMS_HOLD reads over it).
UNIT_WEAPON_SLOT, UNIT_WEAPONS = 0x212, 0x218
WEAPON_ROUNDS = 0x22a           # two shorts: the rounds not loaded, the rounds loaded
# A weapon with a charge has no rounds: what is used of its charge is
# a part of 1 in the weapon (at 1 nothing is left), and its definition has no
# magazine. It counts as WEAPON_CHARGE_ROUNDS rounds when whole, so it is taken
# up like any other: a unit walked through half of the fifth level with nothing
# to fire while such weapons lay all about.
# Of a kind the unit holds the game gives none beside it (src/unit_object_type.cpp,
# unit_get_weapon_pickup_options): the one that lies is changed for the held one of its kind,
# only with that one in hand, and only when more of the held one's charge is used. A
# definition can name another at WEAPON_DEFINITION_LIKE that counts as its kind.
# One whose definition has WEAPON_BARRED among its flags is never a player's
# (unit_can_ready_weapon there), however many rounds it has.
WEAPON_USED = 0x184
WEAPON_DEFINITION_MAGAZINES = 0x2c0
WEAPON_DEFINITION_LIKE = 0x304
WEAPON_DEFINITION_FLAGS, WEAPON_BARRED = 0x12c, 1 << 29
WEAPON_CHARGE_ROUNDS = 80
# How a weapon fires is in its definition too: the triggers (count, address), and in the first of them what
# it does while it is held (src/weapons.cpp, the switch on it). TRIGGER_HELD fires on for as long; with every other
# one a pull is a shot or a few, and one of them loads up a big slow shot while it is held. That one held on fired
# once in 6 s, and an enemy's shield was back before the next.
WEAPON_DEFINITION_TRIGGERS, TRIGGER_BEHAVIOR, TRIGGER_HELD = 0x2c8, 6, 0
TRIGGER_QUICK = (1, 2)          # a shot a pull, and a shot a pull that loads up while it is held
OBJECT_PARENT = 0x14            # the handle of the object that holds this one (-1: none, it lies free)
OBJECT_WEAPON_TYPES = (2,)
# An item in a unit's keeping that is not in its hand has no such
# object either: it is kept hidden, its place the unit's own. The game marks it by the
# first of its item flags (set as it is taken, src/items.cpp; the pick-up leaves
# such an item out, src/player_interaction.cpp). Till then the answer took each second
# weapon of another unit for one that lies free, went after it and pressed over it for nothing.
ITEM_FLAGS, ITEM_KEPT = 0x12c, 1
# A weapon with a charge heats as it fires. At its definition's most the
# game shuts it until it has cooled (src/weapons.cpp: the heat, the state's bit and
# the most): held on, it gave 12 rounds in a second and then none for 3 to 8, while the
# enemy whose shield those had taken stepped back. So the trigger is let go at
# HEAT_STOP of the most and held again at HEAT_GO.
WEAPON_HEAT, WEAPON_STATE, WEAPON_SHUT, DEFINITION_HEAT = 0x180, 0x16c, 2, 0x154
HEAT_STOP, HEAT_GO = 0.6, 0.25
ITEM_HOLDERS = (7, 11)          # a machine and a crate (player_touch_item, src/player_interaction.cpp)
LEVEL_ARMS_DRY = 10
LEVEL_ARMS_FEW = 40             # this many rounds in all or fewer: the unit looks for a weapon (with 8 a unit went
#                                 from fight to fight with one magazine)
LEVEL_ARMS_LEAST = 10           # or this many or fewer in one of them, whatever the other holds (one run
#                                 fought the level's last fight with one weapon at nothing and 99 in the other)
LEVEL_ARMS_MORE = 8             # with this many more in it than in the one it gives up, the held one with least
LEVEL_ARMS_FAR = 6.0
LEVEL_ARMS_AT = 0.4
USE_NEAR, USE_RISE = 1.6, 1.0   # a switch of a way file's "use" line is used from no further, flat and in height;
USE_AT, USE_PITCH = 0.7, 12.0   # stepped up to until this near (the game switched one on within 0.72 only: DEVICE_STAND),
USE_HOLD, USE_WAIT = 10, 5.0    # the button held for so many reads and what comes of it waited for so long;
USE_TRIES, USE_REST = 4, 60.0   # so many presses for each switch in reach, then the wait's other steps for so long
# A "press" line's switch is used in the middle of a way. What it sets going tells that it was used: any of the level's
# switches and machines within PRESS_ROUND of it (no door, which opens for whoever comes near) that has moved by more than
# PRESS_MOVED of its whole way since the unit came to it. After PRESS_MOST presses without that the way goes on all the same.
OBJECT_SWITCH = 8
PRESS_ROUND, PRESS_MOVED, PRESS_MOST, PRESS_BACK = 14.0, 0.01, 6, 1.0
OTHER_WAYS = 12                 # so many times in a life the way to a volume is changed for its "or" lines' at a shut door
# Flying ("fly" lines). A vehicle that nobody drives, upright, no wreck, not closed to the player and standing still, within
# FLY_FROM of a place of the "board" line is walked to; its seat is taken from FLY_REACH behind the seat's marker (FLY_MARK
# ahead of the vehicle's middle), from FLY_SIDES in turn (degrees round from its front), the action button held FLY_HOLD
# reads. In the air the unit is at a place of the way within FLY_NEAR of it (FLY_LAST of the last two); it is let fly straight
# only while the view is within FLY_TURN degrees of the next place; one that has not moved for FLY_STILL seconds goes back
# for FLY_BACK. It leaves the vehicle FLY_OUT from the way's end.
FLY_FROM, FLY_REACH, FLY_MARK, FLY_SIDES, FLY_HOLD = 9.0, 0.9, -0.34, (180.0, 140.0, -140.0, 110.0, -110.0), 12
FLY_NEAR, FLY_LAST, FLY_TURN, FLY_STILL, FLY_BACK, FLY_OUT = 6.0, 4.0, 70.0, 2.0, 1.5, 2.0
FLY_ASK = 6.0                   # seconds in a seat with nothing asked for until a flight of the way file's is begun
# What a level hangs up and wants struck down (a way file's lines "cut V [global G is N] A/B ..." and "blade V X Y Z ...").
# At the top of the seventh level's tower the story waits until three things that hold it are gone, and only a blade
# takes anything from them. A is the object the scripts ask the health of and B the one that marks where it is struck,
# both by their number among the names the level's scripts use; a "blade" line says where the level keeps blades. The
# unit takes one of those, holds it in hand, goes to each by a planned way and strikes at it until its health is nothing.
NAMED_OBJECTS, NAMED_MOST = "g_object_indices_by_name", 0x280   # a handle for each name (src/object_lifecycle.cpp)
CUT_FAR, CUT_HIGH = 30.0, 9.0       # one further away than this, flat or in height, is not gone for yet
CUT_AT, CUT_SHORT = 1.0, 3.5        # struck from this near, flat; a planned way may end this far from the place
CUT_LYING = 1.0                     # and this far from a blade, which lies on the floor
CUT_BLADE = 1.5                     # a weapon this near a "blade" line's place is of the blades' kind
CUT_LEAST = 5                       # the charge (as rounds) under which another blade is taken
CUT_EVERY = 0.9                     # seconds between two strokes
CUT_STROKES = 12                    # strokes that took nothing: another place beside it is tried
CUT_PLANS, CUT_PUSHES = 4, 14       # ways asked for, and straight pushes, to one place
CUT_REST = 20.0                     # seconds until it is gone for again after that
CARRIERS_NEAR = 40.0                # an object that carries a volume's box counts for a planned way from this near, flat
FLY_TRIES, FLY_AWAY = 10, 20.0  # so many presses at one vehicle; on foot the way file's way is walked within FLY_AWAY of the end
UNIT_SEAT, VEHICLE_FACING, VEHICLE_UP, VEHICLE_SPEED = 0x1fc, 0x70, 0x7c, 0x88
VEHICLE_WRECK, VEHICLE_CLOSED = (0x10a, 4), (0x135, 0x10)
LEVEL_ARMS_HOLD = 10
LEVEL_ARMS_VAIN = 4             # so many pushes at one that came no nearer to it
LEVEL_ARMS_PUSHES = 8           # pushes toward one weapon at most, and LEVEL_ARMS_TRIES tries to take it
LEVEL_ARMS_TRIES = 2
LEVEL_ARMS_SWAP = 4.0           # seconds between two changes of the weapon in hand
# A weapon further off is fetched by a planned way (--plan-ways) while
# the unit still has rounds: with FETCH_UNDER in all or fewer, one that has
# FETCH_MORE more than the held one with least, within FETCH_FAR, flat, on a way
# no longer than FETCH_LONG (from a way that is run: LEVEL_ARMS_FAR and FETCH_RUN),
# with no enemy within FETCH_CALM; each once in a life. One of a kind the unit
# carries gives its rounds as the unit walks over it. A held one that never read
# with rounds (an empty one, or one with a charge) counts as none here.
# Each of a run's 12 lives in the third level's last fight began with 144
# rounds and an empty second weapon, and weapons with 180 to 240 lie in that
# room and before the way to it (port/play found them). What lies
# where is read from the running game.
EDGE_READS = 6                  # the longest push on a planned way by edges
FOOTING, FOOTING_BACK = 0.7, 1.0    # floor is known so near the unit's track or the way; so far back it is looked for
MUTE_AFTER, MUTE_READS = 4.0, 20    # so long, and so many reads of the trigger held, with the charge the same: it fires nothing
BRIM_NEAR = 10                  # a kind held with no more than so many rounds under its most needs none of its kind
FETCH_UNDER, FETCH_MORE, FETCH_FAR, FETCH_LONG, FETCH_CALM, FETCH_HIGH = 150, 60, 14.0, 22.0, 9.0, 3.0
FETCH_RUN, FETCH_MOST = 9.0, 90.0
FETCH_ROUND, FETCH_ROUND_LEAST = 3.0, 4.0   # a way so many times longer than the weapon is away, and no shorter than
#                                 this, leads round an edge to another floor: one 1.4 away had a way of 7.5 along the
#                                 brink of a beam, and the unit fell from it
# One within FETCH_BY is fetched by a unit whose shield is not full too:
# a run went by a rifle with 60 rounds, 43 of its own left, with
# its shield at 0.52, and met the next enemies with those. And the next run, with
# 26 and 18, by the same one; and four went on board of the fifth level's object with 18 and
# 48, by two rifles with 36 each that lie beside each other (whoever takes the one
# has the other's rounds too): FETCH_BY_MORE more than the least are enough for one so near.
FETCH_BY, FETCH_BY_MORE = 4.0, 16
# one that the way itself passes within FETCH_PASSED in its next FETCH_AHEAD places is gone for from there: one run left the
# gallery 3.4 from those rifles, by a way that cut the corner before the ledge, and fell; the way led by them 0.3 off
FETCH_AHEAD, FETCH_PASSED = 8, 1.0
LEVEL_MELEE = 1.1
LEVEL_MELEE_HOLD = 2            # reads the melee button is held
LEVEL_CHARGE = 5.0
# A push of the level answer is judged LEVEL_SETTLE seconds
# after its end (two frame times at least), not DEVICE_SETTLE: a way's push
# of 2 reads took 1.6 s in earlier runs, 1.3 of them waiting. And a
# turn or an up or down of LEVEL_FIGHT_SNAP degrees or less at an enemy
# fires its burst in the same push, once the stick is let go; a burst fired
# so that told on nobody is not counted against the enemy or the weapon
# (the view was not read before it).
LEVEL_SETTLE = 0.3
LEVEL_FIGHT_SNAP = 30.0
# A unit with less of its body than this left is not fought: in
# volume 43's room script 346 marks its squads (script function 293) until
# the doors past volume 42 have opened, and their bodies stay just above 0
# whatever hits them (16 of a run's 76 bursts and blows went there).
LEVEL_FIGHT_LEAST = 0.005
# 11 of the 36 deaths of earlier runs and of the next
# batch came from a full body and shield with no hit in the 25 s before; in 8
# of them the last read has an enemy within 1.1, most with a full shield: such
# a unit can kill with one stroke, on the easiest difficulty too. An enemy
# with LEVEL_FIGHT_SHIELD of its shield begins a fight from LEVEL_FIGHT_FAR
# away, and nearer than LEVEL_FIGHT_KEEP the unit walks away from it as it
# turns and fires; it is struck only once the weapon is empty. One that
# LEVEL_FIGHT_DRY bursts left as it was (a wall between) begins no more fights
# from that far.
LEVEL_FIGHT_SHIELD = 0.3
LEVEL_FIGHT_FAR = 7.0
LEVEL_FIGHT_KEEP = 3.5
# A grenade (the left trigger), as port/play's fights throw them
# (no set back up to volume 2 on easy): at an enemy the view is
# on, LEVEL_THROW_NEAR to LEVEL_THROW_FAR away, that has LEVEL_FIGHT_SHIELD of
# its shield or another within LEVEL_THROW_CROWD of it, with no unit at peace
# within LEVEL_THROW_ALLY of it; LEVEL_THROWS in a fight, LEVEL_THROW_EVERY
# seconds apart. With the aim by the look rule only by a unit with
# nothing to fire: of 37 thrown otherwise no round left the
# weapon for 2.2 s after each, on average, and the enemy it was thrown at had
# lost something by the next reads in six.
LEVEL_THROWS = 3
LEVEL_THROW_NEAR = 2.8
LEVEL_THROW_FAR = 7.5
LEVEL_THROW_CROWD = 2.0
LEVEL_THROW_ALLY = 3.0
LEVEL_THROW_EVERY = 5.0
UNIT_GRENADES = 0x23e           # two chars: the grenades of each kind the unit holds (src/unit_object_type.cpp)
# What earlier runs in the level's last fight lacked. A
# burst of 0.9 s came every 2 to 5 s, the trigger up while the view turned
# and while each push was judged: 84 bursts in 900 s took 5 of the 16 the
# group has, and shields came back between. Now the trigger is held from one
# push to the next while the view is within LEVEL_FIGHT_TRACK degrees of the
# enemy, the view corrected meanwhile, and a push of the fight is judged
# LEVEL_FIGHT_SETTLE seconds after its end (a frame at the least). A
# weapon that fires a shot or a few a pull (TRIGGER_HELD; where that is not read, one
# whose magazine holds LEVEL_PULL_ROUNDS or fewer) is no use held: for it the trigger is pulled for LEVEL_PULL_TICKS of the game's ticks
# every LEVEL_PULL_EVERY. What the fire does is judged once a second of it
# (LEVEL_FIGHT_JUDGED) and kept for each weapon and distance.
LEVEL_FIGHT_TRACK = 15.0
LEVEL_FIGHT_SETTLE = 0.1
LEVEL_FIGHT_JUDGED = 1.0
LEVEL_FIGHT_HOLD = 5            # ticks a push that only holds the trigger lasts
LEVEL_PULL_ROUNDS, LEVEL_PULL_TICKS, LEVEL_PULL_EVERY = 40, 4, 13
LEVEL_PULL_QUICK = 8            # ... every so many for one that fires at each pull, as quick as the pulls come (TRIGGER_QUICK)
LEVEL_FIGHT_FINE = 1.0          # degrees off the enemy the view is corrected from while it fires (a unit is some
#                                 3 wide at 5 away; 3.0 at first: one run's 63 rounds at one 5.6 away took 0.57)
# A weapon whose trigger is held lifts the view, by 4 to 6 degrees
# from one push to the next at the median of 292 bursts and by up to 27: the
# view stood above the enemy's head, was brought down 6 reads at the most
# with the trigger still held, and learnt from such pushes that the stick
# does little, or turns it the other way. One run (msvcrt) died in the room of
# 29 so, 20 bursts at one enemy 3.7 away for 1.2 of its strength. So no rate is
# learnt from a push that fires, the view is brought down by as many reads
# as it needs (LEVEL_FIGHT_TILT at most) with the trigger up when it is more
# than LEVEL_CLIMB_TRACK, and the aim is lower by half of what the bursts
# before lifted it (LEVEL_CLIMB_MOST at most, kept for each weapon).
LEVEL_FIGHT_TILT, LEVEL_CLIMB_TRACK, LEVEL_CLIMB_MOST = 14, 0.0, 16.0
# a turn of the fight of LEVEL_TURN_FAST degrees or more has the look stick
# right over: the turn grows with the square of its way, so that is some
# LEVEL_TURN_GAIN times the usual push's rate (learnt from the first such
# turn on). At the usual one a unit turned four times 14 reads after an enemy
# that walked round it, 5.6 s, and fired nothing
LEVEL_TURN_FAST, LEVEL_TURN_GAIN = 40.0, 2.0
# Such a turn grows faster than its length: over the turns of three
# runs its first five reads made some 10 degrees each and the later ones 21, so
# 14 reads turned 240. The part past 180 was read as a turn the other way
# round, the rate learnt from it was half the real one, and the next turn went
# as far past the enemy again: one run's unit turned 11 times in 14 s at one that
# stood 1.4 away, fired nothing and was dead. Now the reads after the first
# LEVEL_FAST_FIRST count LEVEL_FAST_LATE times, and a turn whose end lies the
# other way round is taken for the long way
LEVEL_FAST_FIRST, LEVEL_FAST_LATE = 5, 2.1
# The fight's aim by the game's own rule for the look stick
# (LookRule), as port/play found it and aims. In earlier
# last fight the unit made a turn, a tilt and then a burst, each a push of its
# own, 0.5 to 1.3 s long: 2 or 3 bursts in the 5 to 7 s its shield lasted, and
# 82 rounds for each whole body or shield of an enemy 4 to 6 away (17 at
# arm's length). Now both axes turn at once, the push is made again at each
# read of the view (what waited of the one before is dropped) for where the
# enemy will be as it ends, less what the one before still turns, and the
# trigger goes on meanwhile: held, or pulled every LEVEL_PULL_EVERY ticks. By
# LEVEL_LOOK_RULE at False, or where a setting is not read, the fight is as
# before.
LEVEL_LOOK_RULE = True
LOOK_RULE_KEPT = 20.0           # seconds the settings read stand for
LOOK_LEAST = 0.1                # seconds: no push of the aim is shorter
LOOK_LAG = 0.12                 # from a push's lines to the runtime's making of them, until it is learnt
LOOK_CONE = 8.0                 # degrees round the enemy in which the game's aim help slows the view
LOOK_WIDE, LOOK_HIGH, LOOK_OVER = 0.25, 0.3, 1.5    # on the enemy: so far beside or above its middle, and degrees more
LOOK_SOON = 0.3                 # a push that ends within this many seconds has the trigger held from its end on
LOOK_VITALS = 0.1               # seconds between two reads of the units while the aim follows one
LOOK_TOLD = 1.0                 # seconds between two rows of the report about it
LOOK_LET_GO = 1.5               # a held trigger is let go for one read after so long (a weapon that charges fires then)
LEVEL_PULL_SNAP = 10.0          # and a weapon fired pull by pull fires after no turn longer than this
# An enemy whose shield is down (LEVEL_FINISH_SHIELD) within LEVEL_FINISH_NEAR
# is finished before the step back, for LEVEL_FINISH_MOST seconds while the
# unit's body is over LEVEL_FINISH_BODY: in a retreat's 40 s its shield is
# whole again.
LEVEL_FINISH_NEAR, LEVEL_FINISH_SHIELD, LEVEL_FINISH_BODY, LEVEL_FINISH_MOST = 6.0, 0.05, 0.6, 6.0
# The weapons loaded between fights, as a player does: one with less than
# LEVEL_LOAD_PART of the most rounds it was read with loaded and rounds to
# spare is taken in hand and the action button tapped, LEVEL_LOAD_TICKS
# ticks for each try, LEVEL_LOADS tries, then left for LEVEL_LOAD_AGAIN
# seconds; not with an enemy within LEVEL_FIGHT_NEAR or a hit in the last
# LEVEL_LOAD_QUIET seconds. (The first slot's weapon held 0 rounds loaded and
# 108 to spare in earlier runs in the last fight, never in hand.)
LEVEL_LOAD_PART, LEVEL_LOAD_TICKS, LEVEL_LOADS, LEVEL_LOAD_AGAIN, LEVEL_LOAD_QUIET = 0.5, 45, 3, 60.0, 2.0
# A way file's "cover V X0 X1 Y0 Y1 [Z0 Z1]  X Y Z ..." line: from inside that
# box (in the start's frame) a retreat goes by these places to the last of
# them, which the enemies of V's wait do not see, not back along the track;
# also with an enemy as near as LEVEL_COVER_CLOSE. After it, in a stand, the
# unit goes out again by the same places. port/play found them.
COVER_HIGH = 1.5                # a box with no heights: this far from its first place's
LEVEL_COVER_CLOSE = 2.0
LEVEL_COVER_AT = 0.8
# A way file's "onward V W" line: a stand for V's script that has
# lasted WAY_ONWARD seconds walks the way to W. After volume 15 script 341
# waits for a squad's count, 8 to 31 s in 12 stands and for the
# stand's whole 602 s in 2 more: its enemies are behind the door on the way to
# volume 45, which opens for a unit beside it.
# A way the unit runs (a way file's line "run V"). 14 of
# 31 set backs came on the way to volume 16 and 9 on the way out of
# volume 2, most while the unit stood: it fought with an empty weapon or
# waited for its shield in the open, while on the easiest difficulty a hit
# takes 0.01 to 0.05 of the body. On a run way the unit does not stop: each
# push goes on over the next places at about the same height (at most
# WAY_RUN_READS reads in all; a push that failed is followed by a plain
# one), nothing but an enemy in its way (within LEVEL_RUN_NEAR while the
# walk is stuck) begins a fight, and there is no retreat. It begins with a
# full shield: until then the unit stands at its first place, at most
# WAY_RUN_REST seconds, unless an enemy is within LEVEL_FIGHT_RANGE.
WAY_ONWARD = 40.0
WAY_HURRY = 20.0            # seconds no fight is begun after a box whose way on is walked at once
WAY_NOTHING = 6.0           # seconds with nothing to go for, on a level with goals, until such a way on is joined where it is near
WAY_RUN_READS = 20
WAY_RUN_LEVEL = 0.35
WAY_RUN_REST = 30.0
# Struck while it stands so, it goes on once its shield has fallen by
# this much: one run's stood 20 s at the open ground's second rest with somebody
# shooting at it, from 0.90 down to 0.57, and was lost at the way's end
WAY_REST_FALL = 0.05
LEVEL_RUN_NEAR = 2.0
LEVEL_RUN_STUCK = 2             # pushes in a row that failed there (the second is with a jump,
#                                 over the small enemies that crowd round the unit past 40)
# A way the unit dashes over (a way file's line "dash V"). A run
# way's pushes end with the stick let go, and 0.6 to 0.8 s went by until the
# next: in the fourth level's open ground a unit came 1.0 a second where a
# player runs 2.2, under the fire of a group and of vehicles all the while. On
# a dash way the move stick stays over from one push to the next (DASH_HOLD
# seconds at the most, should no next push come), each push is DASH_READS
# reads long at the most and judged LEVEL_FIGHT_SETTLE after its end; all else
# is as on a way that is run.
DASH_READS, DASH_HOLD = 14, 1.0
# Vehicles. 173 of the 214 hits earlier runs took on the way
# to volume 53 came with a vehicle of another team within 16 of the unit, and
# five lives ended there from a whole body between two reads. The units' reads
# (LEVEL_VITALS_EVERY) have the vehicles in them: each one's way and speed
# come from its last two places, and while one within MOVER_FAR moves they are
# read every MOVER_EVERY seconds. One faster than MOVER_FAST that will pass
# within MOVER_WIDE of the unit in MOVER_SOON seconds or less is stepped aside
# from: a push of the move stick across its way, to the side the unit is on
# already (or, with the unit right before it, to the side its own way goes
# on), DODGE_STEP far or as much as it is short of MOVER_WIDE.
MOVER_EVERY, MOVER_FAR, MOVER_FAST, MOVER_HIGH = 0.25, 30.0, 3.0, 2.0
MOVER_WIDE, MOVER_SOON, MOVER_OLD = 1.8, 2.0, 1.0
# On a way it dashes over the unit is itself on the move, and the
# steps aside cost it more than the vehicles did: on the last road of the fourth
# level one run stepped aside every second or two from vehicles that followed it,
# got 20 along the road in 25 s and was shot down there. So on a dash way the
# unit's own speed counts too (its last places read), a vehicle is stepped
# aside from only if it will pass within DASH_WIDE in DASH_SOON seconds, and the
# step goes on along the way, half to the side.
DASH_WIDE, DASH_SOON, DASH_AGAINST = 1.1, 1.3, 150.0
DODGE_STEP, DODGE_READS, DODGES_KEPT = 1.2, 10, 60
# with a fast one within MOVER_WARY a run way is dashed over too, by pushes of
# WARY_READS: a step aside comes only between two pushes, and one run's unit was
# run down in the middle of one of 2 s
MOVER_WARY, WARY_READS = 16.0, 8
# a rider (a biped whose object another one holds) further away than this is
# let be: what is fired at it goes into the vehicle
LEVEL_RIDER_NEAR = 5.0
# A place of a run way where the unit stands until its shield is
# whole again (a way file's line "rest V X Y Z", as at the run's begin:
# WAY_RUN_REST seconds at the most, no longer than nobody of another team is
# within LEVEL_FIGHT_RANGE), and loads its weapons; the way's place within
# WAY_REST_NEAR of the line's is meant
WAY_REST_NEAR = 1.0
# Planned ways (--plan-ways). Without a kept way near the unit, or
# once one has failed, the answer walked straight at the box and then searched
# a grid of cells by trying them; it never found the stairs of the level after
# the second. port/online's Mesh and Ways classes (its menu_fight.py) read a
# loaded level's collision mesh from a process and plan over it, and plan.py
# asks them in a process of its own: a way to the box of the wait answered now
# is asked for first, walked as a kept way is, and asked for again, with the
# places the unit was held at, when it fails (PLAN_TRIES in all; the straight
# walk and the search come after). A stand for a squad's end walks a planned
# way to an enemy the straight pushes do not reach (PLAN_HUNTS ways to each),
# on any floor, PLAN_HUNT_FAR away at most. A door or a machine is no part of
# the mesh.
# Which enemies the unit can see. One run fired some 80 bursts at five
# enemies 3.9 to 5.8 away past volume 16's wait and took nothing: they stood
# in the room before, a wall between. With --plan-ways plan.py is asked, every
# LEVEL_SIGHT_EVERY seconds, which of the enemies within LEVEL_SIGHT_FAR the
# line from the view's point reaches without a surface of the level's mesh
# (their middle, or LEVEL_SIGHT_HEAD over it). One that is hidden is not
# fought and holds no retreat up, and in a stand for a squad's end it is
# walked to by a planned way at once. One within LEVEL_SIGHT_NEAR and no more
# than LEVEL_SIGHT_LEVEL higher or lower (one run's unit fired 50 rounds from the
# landing before 39 at one 1.0 under it, the floor between), one seen in
# the last LEVEL_SIGHT_KEPT seconds and one not asked about yet count as seen.
LEVEL_SIGHT_EVERY = 0.4
LEVEL_SIGHT_FAR = 12.0
LEVEL_SIGHT_MOST = 8            # enemies asked about at once, the nearest
LEVEL_SIGHT_HEAD = 0.25
LEVEL_SIGHT_NEAR = 1.5
LEVEL_SIGHT_LEVEL = 0.6
LEVEL_SIGHT_KEPT = 1.0
LEVEL_SIGHT_OLD = 5.0           # an answer older than this says nothing
PLAN_SOURCE = os.path.join(ROOT, "port", "online", "menu_fight.py")
PLAN_SYMBOLS = ("g_loaded_level_section", "g_structure_collision_bsp")     # the loaded structure and its collision mesh (include/globals.h)
PLAN_LEFT, PLAN_STALES = 1.0, 3     # an answer is no use to a unit so far from where it asked; so often in a row at most
PLAN_WAIT = 90.0                # seconds an answer is waited for (the first reads the mesh)
PLAN_TRIES = 4
SEARCH_TO_WAY, SEARCH_JOINS, SEARCH_JOIN_AFTER = 1.5, 2, 8.0    # the search ended for the way file's own way
PLAN_GAINS = 2.0                # a way that ends short is walked when its end is this much nearer
PLAN_HUNTS = 2
PLAN_HUNT_SHORT = 4.5           # a way to an enemy may end this far from it, in the fight's reach
PLAN_HUNT_AGAIN = 60.0          # seconds after which one that two such ways did not come to is gone for again
PLAN_HUNT_FAR = 45.0
PLAN_HUNT_LONG = 70.0           # and no way to an enemy longer than this
# Such a way is not walked up to an enemy behind something: six
# lives ended from full health in one stroke, by an enemy at 0.4 to 0.9;
# one run lost one so in the third level's last fight, at the end of a way that led
# it beside one it could not see. With one on the unit's floor (AMBUSH_HIGH) out of
# sight within AMBUSH_NEAR the way is stopped, the view turned to it and kept there
# AMBUSH_FOR seconds: it comes, or the way ends there. AMBUSH_TIMES for each enemy;
# one that stands where it is is walked to after that, as before.
AMBUSH_NEAR, AMBUSH_HIGH, AMBUSH_FOR, AMBUSH_TIMES = 4.5, 1.5, 6.0, 2
PLAN_NOTES = 60
# A run from a kept save. A run from start-up needs 4,000 to 5,000
# seconds to volume 2's door on a busy machine. The game's own saved game does
# away with that (port/play's): the pause screen's last entry of
# five saves and quits (its dialog opens on cancel, so a press up comes before
# the A), the game writes its newest checkpoint to the player's profile and
# goes to the main menu, and with one there the campaign screen's first entry
# goes on from it. --save-at V makes the level answer do so before it goes for
# volume V's wait (or when a file named SAVE_ASK is put in the run's folder)
# and walk on from the save; --keep-saves NAME copies the profile's drives to
# build/winplay/saves/NAME-V meanwhile, and --saves-from NAME-V begins a run
# from such a copy, its level answer at work as soon as the level is there.
SAVES_DRIVES = ("u", "t")       # the drives a player's profile and its saved games are on
SAVES_FOLDER = "saves"
PLAN_ASK, PLAN_TOLD = "plan-now", "plan-now.txt"        # in the run's folder: ways asked for, and the answers
PLAN_ASKS = 40          # the lines taken of one such file
# The level's own checkpoint gone back to when the unit is stuck. Two
# of eight crossings of the gun's arm before volume 26 of the third level ended
# on the hall's floor, 9.7 below, where no way leads up, and the unit stood
# there to the run's end. The game's save-and-quit goes back to its newest
# checkpoint: so it is used once the unit has dropped STUCK_DROP or more off a
# way and none was planned up again in STUCK_DROPPED seconds, or has not got on
# (LevelAnswer.note_gain) for STUCK_AFTER seconds; STUCK_BACKS times in a row
# from one checkpoint at most.
LEVEL_STUCK = True
STUCK_DROP = 2.0
STUCK_UNDER = 3                 # pushes' reads in a row found so far under the way: it ends
STUCK_DROPPED = 12.0
STUCK_AFTER = 240.0
STUCK_BACKS = 3
STUCK_STEP = 1.5
STUCK_PLACES = 60               # (a way's own places count beside them, each once: the fourth level has one of 246 with no wait on it)
# A stand for a script that waits for a count of the living, with
# nobody to go for (earlier runs stood 230 s in the third level's last
# fight and had to be sent back by hand). Nobody fought, hit by, walked to or
# seen for STAND_FAR seconds, ways are asked for to enemies three times as far
# off; for STAND_NOBODY seconds, the level's own checkpoint is gone back to, as
# for a unit that is stuck. Such a wait cannot pass by itself, a story's pause
# is no such wait. And the clock of STUCK_AFTER stands still at a shut door on
# the way while units are at it or a script waits for a squad's end, for
# DOOR_KEPT_MOST seconds: one run was sent back from the door before volume 21 with
# half of the group that kept it shut beaten.
STAND_FAR, STAND_NOBODY, STAND_FARTHER = 60.0, 150.0, 3.0
DOOR_KEPT, DOOR_KEPT_MOST = 45.0, 900.0
VEHICLE_NEAR, VEHICLES_KEPT = 40.0, 200
# A fight on board of an object (a way file's "deck" lines). The
# fifth level ends on one: its last volume is a box on the lower floor of a
# great object that has come to stand under a ledge. Seven units
# that came on board without these rules went straight down into that box, among six or seven of
# its crew, and none lived there for more than 40 s: their rounds went into the
# object's own walls (no sight line knew them), and the fight was ended for "the
# retreat's turn", with nowhere to go. The deck lines are places of the frame of
# the node that carries the volume, so they hold wherever the object stands: the
# box that counts as on board, a post to fight from and the way there, the slope
# down into the volume, the place at its head from which those below are called
# up, and the roof a hurt unit goes to. The post, the call and the roof are lane
# 3's (port/play and 412), whose best try beat five of the six from
# there. On board: no retreat along the track, no dodge, no step away from an
# enemy (three units went off an edge so), no grenade nearer than DECK_THROW, no
# weapon that bursts in hand while the other has rounds (DECK_BURSTS loaded at
# the most; its owner's own shots killed it three times between the walls), and
# only enemies a sight line reaches, the object's surfaces among those asked.
DECK_LINES = ("post", "down", "call", "roof", "off", "hide", "face", "foot")
DECK_EVERY = 0.2                # seconds between two reads of where the object is
DECK_NEAR = 24.0                # and its surfaces are asked about while it is this near
DECK_STILL = 0.08               # on board once the unit's height there changes by no more than this over DECK_SETTLED
DECK_SETTLED = 0.3
DECK_STALE = 4.0                # seconds after a set back in which no place read is taken to be on board
DECK_OFF = 1.5                  # seconds out of the box until it is off board again
DECK_AT, DECK_HIGH = 0.45, 0.9  # a place of the lines is come to: this near, flat and in height
DECK_RATE = 0.22                # the least a read of a push there is taken to move the unit: no push runs past its place
DECK_HELD, DECK_LEFT = 3, 7     # pushes that gained nothing: a jump goes with the next ones; the place is passed over
# a line is joined at the place nearest to the unit that is no more than DECK_CLIMB over it, and at the one after that only
# from beside the leg between them, within DECK_BESIDE (one run, hurt under the roof, joined its line at the last place, 1.3
# over it, and jumped there for 7 s in the sight of three)
DECK_CLIMB, DECK_BESIDE = 0.75, 0.6
DECK_DOWN = 6                   # reads at least of a push to a place further under the unit than DECK_HIGH: over the edge,
#                                 no jump (one run stood at the roof's front lip 40 s, 0.3 from such a place: pushes of
#                                 1 and 2 reads, and jumps that came down where they began)
DECK_BACK = 1.1                 # further from the post than this the unit goes back to it
DECK_LOW = 3.0                  # lower than this in the object's frame is under the post's floor
DECK_QUIET = 9.0                # seconds with no fight at the post before those below are called up, or gone down to
DECK_CALLS = 3                  # calls that brought nobody
DECK_THROWS, DECK_THROW_EVERY = 2, 3.0
DECK_AIM = 5.0
DECK_THROW = 4.5
DECK_BURSTS = 8
DECK_LOADED = 0.7               # between two fights on board a weapon with less than this part of its most loaded is loaded
DECK_BELOW = 20.0               # seconds at the slope's foot with nothing to do before the way back up to the post
DECK_UP = 8.0                   # and at most on the way up from there with a low shield
DECK_ROOF_AGAIN, DECK_ROOF_REST = 20.0, 5.0
# the roof is not gone to past one of the crew within DECK_PAST of the way to it by a unit within DECK_HIDE of the hide
# line's last place (one run, body whole and shield 0.44, went up between the last two, 0.9 and 1.2 from it, and was gone
# at once); lower than DECK_HEAD in the object's frame one is far enough under that way
DECK_PAST, DECK_HIDE, DECK_HEAD = 2.5, 2.2, 2.2
DECK_OVER = 40.0                # seconds quiet with nobody left on board and no wait there: the walk's turn again
DECK_NOTES = 40
SAVE_LOADED = 0.95              # a weapon with less than this part of its most loaded is loaded before the game is saved
# The game's save keeps its newest checkpoint and not the moment of the pause. So a save of --save-at waits, over the goals
# that come after its own, until that checkpoint is at most SAVE_AGE of the game's ticks old: made at once, one save took a
# run back over a won room. Where the checkpoint's tick is not read the save is made as before.
SAVE_CHECKPOINT = "g_allocator_storage+0x2518:u32"      # the game time of the newest checkpoint
SAVE_AGE = 900
SAVE_ASK = "save-now"
SAVE_QUIT = (("+1", "start-button"), ("+4", "dpad-down"), ("+2", "dpad-down"), ("+2", "dpad-down"),
             ("+2", "dpad-down"), ("+3", "a-button"), ("+5", "dpad-up"), ("+3", "a-button"))
SAVE_AGAIN = (("+40", "a-button"), ("+25", "a-button"))     # the main menu's first entry, then the saved game
SAVE_BACK = (("+0", "b-button"), ("+2", "b-button"), ("+2", "b-button"))    # out of a pause that did not quit
SAVE_LEAVE = 120.0              # seconds the quit may take (a scene opens no pause)
SAVE_TRIES = 2                  # quits tried for one save
LEVEL_PLAY_FROM = 150           # a new level's clock back to this or less with no wait passed: its opening scene is over
RESUME_OTHER = 5.0              # seconds a level that is not the way file's must be there before a run from a save of it begins
SAVE_COPY = 12.0                # seconds after the level is left until the profile's drives are copied
SAVE_LOAD = 240.0               # seconds the menus' presses may take before they are made again (SAVE_LOADS times)
SAVE_LOADS = 3
SAVE_SETTLE = 3.0               # seconds the loaded save's game time runs before the answer goes on
VOLUME_COUNT_SPEC = "g_scenario->0x108:i32"
SCRIPT_GLOBAL = "g_hs_global_values->0x44->0x%x:i32"      # a script global's value: its record at 0x20ec + 8 N (volume_specs)


class WayPlanner:
    """plan.py's process: started at the first question, once the run's
    process is known; its answers read by a thread."""

    def __init__(self, source, map_file, watcher):
        self.source, self.map_file, self.watcher = source, map_file, watcher
        self.proc, self.answers, self.asked, self.problem = None, [], 0, None

    def start(self):
        w = self.watcher
        if self.problem is not None or w is None or w.mem is None or w.pid is None:
            return False
        rows = read_map(self.map_file)[0]
        symbols = dict((n, symbol_address(rows, n)) for n in PLAN_SYMBOLS)
        if None in symbols.values():
            self.problem = "the image's map lacks %s" % ", ".join(n for n, a in sorted(symbols.items()) if a is None)
            return False
        # the memory opened here, as the host lets the run's parent do, for reading, and handed down
        try:
            memory = os.open("/proc/%d/mem" % w.pid, os.O_RDONLY)
        except OSError as e:
            self.problem = "the run's memory cannot be opened (%s)" % e.strerror
            return False
        try:
            self.proc = subprocess.Popen([sys.executable, os.path.join(HERE, "plan.py"), self.source],
                                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                         pass_fds=(memory,))
        finally:
            os.close(memory)
        threading.Thread(target=self._read, args=(self.proc,), daemon=True).start()
        self._write({"file": memory, "moved": w.base - IMAGE_BASE, "symbols": symbols})
        return self.problem is None

    def _read(self, proc):
        for line in proc.stdout:
            try:
                self.answers.append(json.loads(line))
            except ValueError:
                pass

    def _write(self, what):
        try:
            self.proc.stdin.write((json.dumps(what) + "\n").encode())
            self.proc.stdin.flush()
        except (OSError, ValueError) as e:
            self.problem = "the planner's process is gone (%s)" % type(e).__name__

    def ask(self, request):
        """The question's number, or None when none can be asked."""
        if self.proc is None and not self.start():
            return None
        self.asked += 1
        self._write(dict(request, id=self.asked))
        return self.asked if self.problem is None else None

    def answer(self, number):
        for a in self.answers:
            if a.get("id") == number:
                return a
        return None

    sights = True       # it answers which places can be seen, too

    def take(self, number):
        """The answer to question NUMBER, kept no longer; or None."""
        got = self.answer(number)
        if got is not None:
            self.answers.remove(got)
        return got

    def close(self):
        if self.proc is not None and self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(20)
            except subprocess.TimeoutExpired:
                self.proc.kill()


def blade_kinds(lying, places):
    """The kinds of the weapons LYING [(kind, index, place)] that lie at two of a "blade" line's PLACES at least (at the one
    the line names, if it is one): what an enemy dropped beside a place is of another kind, and lies at one."""
    at = {}
    for kind, _, q in lying:
        at.setdefault(kind, set()).update(n for n, p in enumerate(places) if math.dist(q, p) <= CUT_BLADE)
    return {kind for kind, got in at.items() if got and len(got) >= min(2, len(places))}


def way_name(volume):
    """What a way leads to, for a row or a note: a planned way to an enemy
    has no volume."""
    return "an enemy" if volume is None else "volume %d" % volume


def saves_folder(out, name):
    """The kept saves NAME's folder."""
    return os.path.join(out, SAVES_FOLDER, name)


def copy_saves(source, target):
    """Copies the profile's drives found under SOURCE to TARGET, in place of
    any there; returns how many files."""
    files = 0
    for letter in SAVES_DRIVES:
        a, b = os.path.join(source, letter), os.path.join(target, letter)
        if not os.path.isdir(a):
            continue
        if os.path.isdir(b):
            shutil.rmtree(b)
        shutil.copytree(a, b)
        files += sum(len(names) for _, _, names in os.walk(b))
    return files


def script_global_spec(index):
    return SCRIPT_GLOBAL % (0x20ec + 8 * index)


def read_ways(path):
    """A way file (above) as {"level", "start", "ways": {volume: [[x, y,
    z], ...]}, "holds": {volume: {"tests": [(global, "is" or "not",
    value)], "most": seconds}}, "afters": as holds, "avoid": {volume: [(x,
    y, r)]}, "stands": {volume: [x, y, z]}, "runs": {volume}, "dashes":
    {volume} (each of them among the runs too), "file"}.
    "onwards": {volume: (volume, seconds)} too, "covers": [{"volume",
    "box", "places"}], "goals": [[volume, ...], ...], "stays" and
    "looks": {volume: [x, y, z]}, "decks": {volume: {"box", and
    of DECK_LINES what its lines give, each a list of places}}, "presses" as
    "uses", "ors": {volume: [another way's places, ...]}, "flies" and
    "boards" and "blades": {volume: [place, ...]}, "cuts": {volume: {"tests" (as holds), "things": [(object, the one
    that marks its place), ...]}}. ValueError with the line's number for a line that is
    none of these."""
    got = {"level": None, "start": None, "ways": {}, "holds": {}, "afters": {}, "overs": {}, "avoid": {}, "stands": {},
           "onwards": {}, "runs": set(), "dashes": set(), "jumps": {}, "leaps": {}, "covers": [], "goals": [], "stays": {}, "looks": {}, "uses": {},
           "presses": {}, "ors": {}, "flies": {}, "boards": {}, "once": set(), "edges": set(), "cuts": {}, "blades": {},
           "rests": {}, "decks": {}, "holes": [],
           "file": os.path.basename(path),
           "path": os.path.abspath(path),
           "changed": os.stat(path).st_mtime_ns}
    with open(path, encoding="utf-8") as f:
        for number, line in enumerate(f, 1):
            words = line.split("#", 1)[0].replace(",", " ").replace(";", " ").split()
            if not words:
                continue
            try:
                key = words[0]
                if key == "level" and len(words) == 2:
                    got["level"] = int(words[1])
                elif key == "start" and len(words) == 5:
                    got["start"] = tuple(float(w) for w in words[1:])
                elif key == "way" and len(words) >= 5 and (len(words) - 2) % 3 == 0:
                    v = int(words[1].rstrip(":"))
                    nums = [float(w) for w in words[2:]]
                    got["ways"].setdefault(v, []).extend(nums[k:k + 3] for k in range(0, len(nums), 3))
                elif key == "cover" and len(words) >= 9 and (len(words) - 2) % 3 != 2:
                    nums = [float(w) for w in words[2:]]
                    n = 4 if len(nums) % 3 == 1 else 6
                    if len(nums) < n + 3:
                        raise ValueError
                    got["covers"].append({"volume": int(words[1].rstrip(":")), "box": nums[:n],
                                          "places": [nums[k:k + 3] for k in range(n, len(nums), 3)]})
                elif key == "goals" and len(words) >= 2:
                    # (a volume, any of several, "sN": the level's structure N come to, or "sN/V": come to in volume V)
                    got["goals"].extend(["s" + "/".join(str(int(v)) for v in w[1:].split("/", 1))] if w[0] == "s" else
                                        [int(v) for v in w.split("/")] for w in words[1:])
                elif key in ("once", "edges") and len(words) >= 2:
                    got[key].update(int(w.rstrip(":")) for w in words[1:])
                elif key in ("run", "dash") and len(words) == 2:
                    got["runs"].add(int(words[1].rstrip(":")))
                    if key == "dash":
                        got["dashes"].add(int(words[1].rstrip(":")))
                elif key == "jump" and len(words) == 5:
                    got["jumps"].setdefault(int(words[1].rstrip(":")), []).append([float(w) for w in words[2:]])
                elif key == "leap" and len(words) in (5, 6):
                    got["leaps"].setdefault(int(words[1].rstrip(":")), []).append(
                        ([float(w) for w in words[2:5]], float(words[5]) if len(words) > 5 else WAY_LEAP_RUN))
                elif key == "onward" and len(words) in (3, 4):
                    got["onwards"][int(words[1])] = (int(words[2].rstrip(":")),
                                                     float(words[3]) if len(words) > 3 else WAY_ONWARD)
                elif key in ("stay", "look") and len(words) == 5:
                    got[key + "s"][int(words[1].rstrip(":"))] = [float(w) for w in words[2:]]
                elif key == "rest" and len(words) == 5:
                    got["rests"].setdefault(int(words[1].rstrip(":")), []).append([float(w) for w in words[2:]])
                elif key == "deck" and len(words) >= 5:
                    deck = got["decks"].setdefault(int(words[1].rstrip(":")), {})
                    if words[2] in DECK_LINES and (len(words) - 3) % 3 == 0:
                        nums = [float(w) for w in words[3:]]
                        deck.setdefault(words[2], []).extend(nums[k:k + 3] for k in range(0, len(nums), 3))
                    elif len(words) == 8:
                        deck["box"] = [float(w) for w in words[2:]]
                    else:
                        raise ValueError
                elif key == "use" and len(words) == 5:
                    got["uses"].setdefault(int(words[1].rstrip(":")), []).append([float(w) for w in words[2:]])
                elif key == "press" and len(words) == 5:
                    got["presses"].setdefault(int(words[1].rstrip(":")), []).append([float(w) for w in words[2:]])
                elif key == "cut" and len(words) >= 3:
                    v, rest = int(words[1].rstrip(":")), words[2:]
                    cut = got["cuts"].setdefault(v, {"tests": [], "things": []})
                    while rest and rest[0] == "global":
                        cut["tests"].append((int(rest[1]), rest[2], int(rest[3])))
                        rest = rest[4:]
                    cut["things"].extend((int(a), int(b)) for a, b in (w.split("/") for w in rest))
                    if not cut["things"] or any(q[1] not in ("is", "not") for q in cut["tests"]):
                        raise ValueError
                elif key in ("fly", "board", "blade") and len(words) >= 5 and (len(words) - 2) % 3 == 0:
                    nums = [float(w) for w in words[2:]]
                    got[{"fly": "flies", "board": "boards", "blade": "blades"}[key]].setdefault(int(words[1].rstrip(":")), []).extend(
                        nums[k:k + 3] for k in range(0, len(nums), 3))
                elif key == "or" and len(words) >= 6 and (len(words) - 3) % 3 == 0:
                    # (the volume, which of its other ways, from 1, and that way's places)
                    ways, n, nums = got["ors"].setdefault(int(words[1]), []), int(words[2].rstrip(":")), [float(w) for w in words[3:]]
                    if not 1 <= n <= len(ways) + 1:
                        raise ValueError
                    if n > len(ways):
                        ways.append([])
                    ways[n - 1].extend(nums[k:k + 3] for k in range(0, len(nums), 3))
                elif key == "stand" and len(words) == 5:
                    got["stands"][int(words[1].rstrip(":"))] = [float(w) for w in words[2:]]
                elif key == "hole" and len(words) == 5:
                    got["holes"].append(tuple(float(w) for w in words[1:]))
                elif key == "avoid" and len(words) == 5:
                    got["avoid"].setdefault(int(words[1].rstrip(":")), []).append(
                        tuple(float(w) for w in words[2:]))
                elif key in ("hold", "after", "over") and len(words) >= 6:
                    v, rest = int(words[1].rstrip(":")), words[2:]
                    hold = got[key + "s"].setdefault(v, {"tests": [], "most": WAY_HOLD_MOST})
                    while rest:
                        if rest[0] == "most" and len(rest) >= 2:
                            hold["most"], rest = float(rest[1]), rest[2:]
                        elif rest[0] == "global" and len(rest) >= 4 and rest[2] in ("is", "not"):
                            hold["tests"].append((int(rest[1]), rest[2], int(rest[3])))
                            rest = rest[4:]
                        else:
                            raise ValueError
                    if not hold["tests"]:
                        raise ValueError
                else:
                    raise ValueError
            except (ValueError, IndexError):
                raise ValueError("line %d of %s is no line of a way file: %s" % (
                    number, os.path.basename(path), line.strip()[:80]))
    if any(vol not in got["blades"] for vol in got["cuts"]):
        raise ValueError("%s: a volume's cut line without a blade line" % os.path.basename(path))
    if any(vol not in got["boards"] for vol in got["flies"]) or any(vol not in got["ways"] for vol in got["ors"]):
        raise ValueError("%s: a volume's fly line without a board line, or its or line without a way" % os.path.basename(path))
    for vol, deck in got["decks"].items():
        if any(k not in deck for k in ("box", "post", "down")):
            raise ValueError("%s: volume %d's deck lines lack its box, its post or its way down" % (os.path.basename(path), vol))
    return got


def across(point, a, b):
    """How far POINT is from the straight leg from A to B, flat."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = dx * dx + dy * dy
    s = 0.0 if n < 1e-9 else max(0.0, min(1.0, ((point[0] - a[0]) * dx + (point[1] - a[1]) * dy) / n))
    return flat(point, [a[0] + s * dx, a[1] + s * dy])


def fast_weight(reads):
    """What READS reads of a turn with the stick right over count for, in
    reads at its first pace (LEVEL_FAST_FIRST)."""
    return min(reads, LEVEL_FAST_FIRST) + LEVEL_FAST_LATE * max(0, reads - LEVEL_FAST_FIRST)


def fast_reads(want, rate):
    """The reads of a turn of WANT degrees with the stick right over, RATE
    degrees a read at first."""
    n = abs(want) / rate
    return n if n <= LEVEL_FAST_FIRST else LEVEL_FAST_FIRST + (n - LEVEL_FAST_FIRST) / LEVEL_FAST_LATE


def fast_turned(got, want, reads, rate):
    """How far a turn of the stick right over went, by the angle GOT between
    the views before and after it: the long way round when it ends on the
    side WANT is not and that is no more than twice what RATE says."""
    if (got > 0) == (want > 0) or 360.0 - abs(got) > 2.0 * rate * fast_weight(reads):
        return abs(got)
    return 360.0 - abs(got)


def frame_to_world(frame, place):
    """A place of the player's start frame (x forward, y left, z up from
    the start's centre) as a point of the world. FRAME: (the start's
    centre, its facing in radians)."""
    import math
    c, yaw = frame
    return [c[0] + place[0] * math.cos(yaw) - place[1] * math.sin(yaw),
            c[1] + place[0] * math.sin(yaw) + place[1] * math.cos(yaw),
            c[2] + (place[2] if len(place) > 2 else 0.0)]


def world_to_frame(frame, point):
    """A point of the world as a place of the player's start frame."""
    import math
    c, yaw = frame
    dx, dy = point[0] - c[0], point[1] - c[1]
    return [dx * math.cos(yaw) + dy * math.sin(yaw), -dx * math.sin(yaw) + dy * math.cos(yaw),
            (point[2] - c[2]) if len(point) > 2 else 0.0]


# how the game turns the view (port/play, from src/
# input_gamepads.cpp, input_gamepad_mapping.cpp and player_control_read_gamepad): each axis of the
# look stick loses a dead zone; the two together are stretched from the
# stick's round to a square; what is left goes through a curve (the settings'
# values at +0x78, as many as +0x74 says, evenly spaced) to a share of the
# player's look speed (degrees a second, to the side and up); an axis held past
# the threshold at +0x48 speeds up over the time at +0x4c (+0x54 for up and
# down) to the number after it. How long each has been held is in the player's
# control record. All are read from the running game.
LOOK_NAMES = ("g_globals_tag", "g_input_gamepad_globals", "g_player_control_globals")
LOOK_SETTINGS = "g_globals_tag->0xf4->"
LOOK_COUNT, LOOK_SIDE, LOOK_UP = LOOK_SETTINGS + "0x74:i16", LOOK_SETTINGS + "0x48:f32x3", LOOK_SETTINGS + "0x54:f32x2"
LOOK_POINT = LOOK_SETTINGS + "0x78->0x%x:f32"
LOOK_HELP, LOOK_SPEED, LOOK_AT_NOW = LOOK_SETTINGS + "0x0:f32x2", "g_input_gamepad_globals:f32x2", "g_player_control_globals->0x8c:f32x2"
# where the player looks (the turn angle and the up-down angle, in radians), of
# the first player's control record (src/player_control_view.cpp's facing): the
# stick moves it at each of the game's steps, the camera's direction (above)
# only follows with a frame that is drawn, and a run may draw one in several; it
# also looks 5.0 degrees higher than this (earlier runs)
LOOK_FACING = "g_player_control_globals->0x24:f32x2"
# The walk by the same record. A push on a way was judged, and the
# next one chosen, only once two more pictures had been drawn (one in 11 in
# these runs): of 13 runs' 7,866 pushes the unit walked in 23 to 27% of the
# time, 1.2 to 1.5 s from one push to the next for 0.3 s of walking. The
# unit's place is read from its own record and the look from the control's,
# and both move with every game step: a push is judged LOOK_WALK_SETTLE
# seconds after its end. The camera is then behind by as far as the unit went
# since the last picture: it is still the player's own when it is within
# LOOK_VIEW_NEAR of a place the unit had in the last LOOK_VIEW_BACK seconds.
LEVEL_LOOK_WALK = True
LOOK_WALK_SETTLE = 0.12
LOOK_VIEW_BACK = 3.0
CALM_FAR, CALM_OLD, CALM_WHOLE = 14.0, 3.0, 1.0
LOOK_VIEW_NEAR = 0.6
LOOK_POINTS = 32
LOOK_DEAD = 9000.0 / 32767.0    # the dead zone (src/input_gamepads.cpp)


def weapon_charge(watcher, obj):
    """The charge left in the weapon at OBJ, counted as rounds
    (WEAPON_CHARGE_ROUNDS when whole), or None: not read, or a weapon with a
    magazine."""
    if not hasattr(watcher, "record"):
        return None
    raw, handle = watcher.read_at(obj + WEAPON_USED, 4), watcher.read_at(obj, 4)
    if raw is None or handle is None:
        return None
    definition = watcher.record("!", struct.unpack("<i", handle)[0])
    count = watcher.read_at(definition + WEAPON_DEFINITION_MAGAZINES, 4) if definition else None
    if count is None or struct.unpack("<i", count)[0] != 0:
        return None
    used = struct.unpack("<f", raw)[0]
    return int(round(WEAPON_CHARGE_ROUNDS * (1.0 - used))) if 0.0 <= used <= 1.0 else None


def weapon_kind(watcher, obj):
    """The definition of the weapon at OBJ (its handle), or None."""
    raw = watcher.read_at(obj, 4) if hasattr(watcher, "record") else None
    return None if raw is None else struct.unpack("<i", raw)[0]


def weapon_kinds(watcher, obj):
    """The definitions the game counts as the kind of the weapon at OBJ: its
    own, and the one that names (WEAPON_DEFINITION_LIKE)."""
    kind = weapon_kind(watcher, obj)
    definition = watcher.record("!", kind) if kind is not None else None
    like = watcher.read_at(definition + WEAPON_DEFINITION_LIKE, 4) if definition else None
    return [k for k in (kind, None if like is None else struct.unpack("<i", like)[0]) if k not in (None, -1)]


def weapon_trigger(watcher, obj):
    """How the first trigger of the weapon at OBJ fires (WEAPON_DEFINITION_TRIGGERS), or None: not read, or it has none."""
    kind = weapon_kind(watcher, obj)
    definition = watcher.record("!", kind) if kind is not None else None
    raw = watcher.read_at(definition + WEAPON_DEFINITION_TRIGGERS, 8) if definition else None
    count, first = struct.unpack("<iI", raw) if raw is not None and len(raw) == 8 else (0, 0)
    raw = watcher.read_at(first + TRIGGER_BEHAVIOR, 2) if count > 0 and first else None
    return None if raw is None else struct.unpack("<h", raw)[0]


def weapon_barred(watcher, obj):
    """Whether the weapon at OBJ is one no player may take
    (WEAPON_BARRED)."""
    kind = weapon_kind(watcher, obj)
    definition = watcher.record("!", kind) if kind is not None else None
    flags = watcher.read_at(definition + WEAPON_DEFINITION_FLAGS, 4) if definition else None
    return flags is not None and bool(struct.unpack("<I", flags)[0] & WEAPON_BARRED)


def off_line(q, places):
    """How near, flat, the line over PLACES passes the place Q."""
    best = min(flat(q, p) for p in places)
    for a, b in zip(places, places[1:]):
        dx, dy = b[0] - a[0], b[1] - a[1]
        t = ((q[0] - a[0]) * dx + (q[1] - a[1]) * dy) / max(1e-9, dx * dx + dy * dy)
        if 0.0 < t < 1.0:
            best = min(best, flat(q, [a[0] + t * dx, a[1] + t * dy]))
    return best


def lies_free(watcher, obj):
    """Whether the item at OBJ lies about: held by no object, or by one of
    the two types the game lets it be taken from (ITEM_HOLDERS), and in no
    unit's keeping (ITEM_KEPT)."""
    parent, flags = watcher.read_at(obj + OBJECT_PARENT, 4), watcher.read_at(obj + ITEM_FLAGS, 4)
    if parent is None or flags is None or struct.unpack("<I", flags)[0] & ITEM_KEPT:
        return False
    parent = struct.unpack("<i", parent)[0]
    return parent == -1 or watcher.object_type(parent) in ITEM_HOLDERS


def turned_to(direction, yaw):
    """A direction with its height kept and its way round the YAW given
    (degrees)."""
    import math
    wide = math.hypot(direction[0], direction[1])
    return [wide * math.cos(math.radians(yaw)), wide * math.sin(math.radians(yaw)), direction[2]]


class LookRule:
    """The game's own rule for the look stick, from its settings (above).
    An axis is 0 to the side and 1 up; a deflection is the part past the
    dead zone, 0 to 1."""

    def __init__(self, curve, threshold, ramps, speed, near=1.0):
        self.curve, self.threshold, self.ramps, self.speed, self.near = curve, threshold, ramps, speed, near

    @classmethod
    def read(cls, value):
        """By VALUE, which gives a watch's spec its value; None where one of
        the settings is not read or is none a player could have."""
        def good(got, n):
            return isinstance(got, (list, tuple)) and len(got) == n and all(x == x and abs(x) < 1e6 for x in got)
        n, side, up, speed, aid = (value(q) for q in (LOOK_COUNT, LOOK_SIDE, LOOK_UP, LOOK_SPEED, LOOK_HELP))
        if not isinstance(n, int) or not 2 <= n <= LOOK_POINTS or not (good(side, 3) and good(up, 2) and good(speed, 2)):
            return None
        curve = [value(LOOK_POINT % (4 * k)) for k in range(n)]
        if not good(curve, n) or min(speed) <= 0.0 or max(speed) > 1000.0 or curve[-1] <= 0.0 or \
                min(side[1], up[0]) < 0.0:
            return None
        return cls(curve, side[0], (tuple(side[1:]), tuple(up)), tuple(speed),
                   1.0 - min(0.9, max(0.0, aid[0])) if good(aid, 2) else 1.0)

    def turn(self, axis, v, seconds, held=0.0):
        """The degrees AXIS turns with the deflection V for SECONDS, held
        past the threshold for HELD before."""
        long, most = self.ramps[axis]
        at = min(1.0, max(0.0, v)) * (len(self.curve) - 1)
        i = min(int(at), len(self.curve) - 2)
        share, more = self.curve[i] + (self.curve[i + 1] - self.curve[i]) * (at - i), 0.0
        if v >= self.threshold:
            def area(t):
                return t if long <= 0.0 else t * t / (2.0 * long) if t < long else t - long / 2.0
            more = (most - 1.0) * (area(held + seconds) - area(held))
        return share * self.speed[axis] * (seconds + more)

    def seconds(self, axis, degrees, held=0.0, most=3.0):
        """The time AXIS takes for DEGREES at full deflection."""
        low, high = 0.0, most
        for _ in range(20):
            mid = (low + high) / 2.0
            low, high = (mid, high) if self.turn(axis, 1.0, mid, held) < degrees else (low, mid)
        return high

    def deflection(self, axis, degrees, seconds, held=0.0):
        """The deflection that turns AXIS by DEGREES in SECONDS."""
        low, high = 0.0, 1.0
        for _ in range(16):
            mid = (low + high) / 2.0
            low, high = (mid, high) if self.turn(axis, mid, seconds, held) < degrees else (low, mid)
        return high

    def push(self, side, up, least, held=(0.0, 0.0)):
        """The push that turns the view by SIDE and UP degrees at once: (the
        two deflections with their signs, its seconds, LEAST or more)."""
        want = (side, up)
        long = max([least] + [self.seconds(k, abs(e), held[k]) for k, e in enumerate(want) if abs(e) > 0.05])
        return tuple(0.0 if abs(e) <= 0.05 else (1.0 if e > 0.0 else -1.0) * self.deflection(k, abs(e), long, held[k])
                     for k, e in enumerate(want)), long

    @staticmethod
    def stick(x, y):
        """Where the stick goes for two deflections (signs kept): a push on
        both axes is stretched twice on the way in, by input_apply_layouts and,
        over a tenth on each, by player_control_read_gamepad."""
        big, small = max(abs(x), abs(y)), min(abs(x), abs(y))
        if big <= 0.0:
            return 0.0, 0.0
        once = (1.0 + (small / big) ** 2) ** 0.5
        by = once * once if small > 0.1 * once else once
        return tuple(0.0 if v == 0.0 else (1.0 if v > 0.0 else -1.0) * (
            LOOK_DEAD + (1.0 - LOOK_DEAD) * min(1.0, abs(v) / by)) for v in (x, y))


class WaySearch:
    """The level answer's search for a way to a trigger volume's box:
    a flat grid of cells CELL wide whose cell (0, 0) has its
    middle at ORIGIN, REACH cells each way, in floors FLOOR high counted
    from ORIGIN's height (floor 0). A place is (i, j, floor). visited: the
    places the unit has stood in; shut: the steps (from place, to cell)
    that failed; known: where a step that worked led (a place); fails:
    for each place never stood in, the places a step into it failed from.
    A step into a cell the unit has stood in on the same floor or the
    next one leads there; a step into any other cell may lead to that
    cell on the same floor or (LEVEL_SEARCH_CLIMB dearer) the floor above
    or below: stairs not yet found. plan() gives the cheapest way from a
    place to the nearest place inside the box (a cell whose middle is in
    the box's footprint, on a floor whose heights meet the box's), over
    the steps not shut (straight 1, diagonal 1.41, and LEVEL_SEARCH_DOUBT
    more into a place for each failed step into it), or None."""

    STEPS = ((1, 0), (0, 1), (-1, 0), (0, -1), (1, 1), (-1, 1), (-1, -1), (1, -1))

    def __init__(self, origin, position, forward, up, extents, cell=LEVEL_CELL, reach=LEVEL_SEARCH_REACH,
                 floor=LEVEL_FLOOR, near=None, climb=LEVEL_SEARCH_CLIMB, every_side=False, avoid=()):
        import math
        self.origin, self.cell, self.reach = (origin[0], origin[1]), float(cell), int(reach)
        # AVOID (a way file's avoid lines): [(x, y, r)] in the
        # world; a cell whose middle is within r of (x, y) is none of the
        # search's
        self.avoid = [tuple(c) for c in avoid]
        self.height, self.floor = (origin[2] if len(origin) > 2 else 0.0), float(floor)
        self.box = (list(position), list(forward), list(up), list(extents))
        self.middle = volume_centre(position, forward, up, extents)
        # NEAR (the finer search): only the cells whose middles
        # are within NEAR of the box's footprint, taken as a circle round
        # the box's middle; CLIMB: what a step planned to lead a floor up
        # or down costs more
        self.near, self.climb = near, float(climb)
        # EVERY_SIDE (the finer search): solid only once every cell beside
        # it that was stood in has failed, and one failure's doubt at most
        self.every_side = bool(every_side)
        self.round = None if near is None else near + 0.5 * math.hypot(extents[0], extents[1])
        self.visited, self.shut, self.known, self.fails = set(), set(), {}, {}
        self.cols = {}              # cell -> the floors the unit has stood on in it
        self.not_goal, self.tries = set(), {}
        self.forgiven, self.plans, self.failed, self.steps = 0, 0, 0, 0
        self.low = self.high = 0.0  # the unit's height below and above the search's first, at the most
        self.goals = self._goals()
        self.floors = self._floors()
        self.span = (min([0] + self.floors) - 1, max([0] + self.floors) + 1)

    def cell_of(self, point):
        import math
        return (int(math.floor((point[0] - self.origin[0]) / self.cell + 0.5)),
                int(math.floor((point[1] - self.origin[1]) / self.cell + 0.5)))

    def place_of(self, point):
        import math
        z = (point[2] - self.height) if len(point) > 2 else 0.0
        return self.cell_of(point) + (int(math.floor(z / self.floor + 0.5)),)

    def middle_of(self, cell):
        return [self.origin[0] + cell[0] * self.cell, self.origin[1] + cell[1] * self.cell]

    def within(self, cell):
        """Whether CELL is one of the search's: within reach of its first
        cell and, for the finer search, near the box."""
        if abs(cell[0]) > self.reach or abs(cell[1]) > self.reach:
            return False
        if self.avoid:
            m = self.middle_of(cell)
            if any(flat(m, c) <= c[2] for c in self.avoid):
                return False
        return self.round is None or flat(self.middle_of(cell), self.middle) <= self.round

    def stand(self, point):
        """The unit stands at POINT: its place, now visited."""
        place = self.place_of(point)
        self.visited.add(place)
        self.cols.setdefault(place[:2], set()).add(place[2])
        if len(point) > 2:
            self.low, self.high = min(self.low, point[2] - self.height), max(self.high, point[2] - self.height)
        return place

    def _goals(self):
        """The cells within reach whose middles are inside the box's
        footprint by the margin (at the box's middle height); the cell of
        the box's middle when the box is smaller than that."""
        position, forward, up, extents = self.box
        left = cross(up, forward)
        xs, ys = [], []
        for a in (0.0, 1.0):
            for b in (0.0, 1.0):
                xs.append(position[0] + a * extents[0] * forward[0] + b * extents[1] * left[0])
                ys.append(position[1] + a * extents[0] * forward[1] + b * extents[1] * left[1])
        lo, hi = self.cell_of([min(xs), min(ys)]), self.cell_of([max(xs), max(ys)])
        margin = [min(LEVEL_SEARCH_MARGIN, extents[k] / 4.0) for k in (0, 1)]
        got = set()
        for i in range(max(lo[0], -self.reach), min(hi[0], self.reach) + 1):
            for j in range(max(lo[1], -self.reach), min(hi[1], self.reach) + 1):
                x, y = self.middle_of((i, j))
                local = volume_local([x, y, self.middle[2]], position, forward, up)
                if all(margin[k] < local[k] < extents[k] - margin[k] for k in (0, 1)):
                    got.add((i, j))
        if not got:
            c = self.cell_of(self.middle)
            if self.within(c):
                got.add(c)
        return got

    def _floors(self):
        """The floors whose heights meet the box's (the unit's centre
        between the box's floor and top, 0.1 in from each): floor 0 when
        the box spans the search's first height, and every floor for a box
        that does not stand upright."""
        position, forward, up, extents = self.box
        if abs(up[2]) < 0.5:
            return [0]
        at = volume_local([self.middle[0], self.middle[1], self.height], position, forward, up)[2]
        lo, hi = 0.1, max(0.1, extents[2] - 0.1)
        got = []
        for k in range(-LEVEL_SEARCH_FLOORS, LEVEL_SEARCH_FLOORS + 1):
            a, b = sorted((at + (k - 0.5) * self.floor * up[2], at + (k + 0.5) * self.floor * up[2]))
            if a < hi and b > lo:
                got.append(k)
        return got

    def is_goal(self, place):
        return place[:2] in self.goals and place[2] in self.floors and place not in self.not_goal

    def solid(self, place):
        fails = self.fails.get(place, ())
        if place in self.visited:
            return False
        if not self.every_side:
            return len(fails) >= LEVEL_SEARCH_SIDES
        if not fails:
            return False
        tried = set(a[:2] for a in fails)
        for dx, dy in self.STEPS:
            c = (place[0] + dx, place[1] + dy)
            if c not in tried and any(abs(k - place[2]) <= 1 for k in self.cols.get(c, ())):
                return False        # a cell beside it, stood in, from which no step into it has failed yet
        return True

    def doubt(self, place, straight=False):
        """What a place costs more to plan through for the steps into it
        that failed. In the finer search a straight step costs no more
        (its try from that side tells a wall from a way in), a step
        across a corner LEVEL_SEARCH_DOUBT once."""
        n = len(self.fails.get(place, ()))
        if self.every_side:
            if not n:
                return 0.0
            # a straight step from a side not yet tried: a little cheaper
            # than a step into a fresh cell as near, so a cell is settled
            # (a wall, or a way in from this side) while the unit is by it
            return -LEVEL_FINE_SETTLE if straight else LEVEL_SEARCH_DOUBT
        return LEVEL_SEARCH_DOUBT * n

    def fail(self, a, cell):
        """A step from place A toward CELL failed."""
        self.failed += 1
        self.shut.add((a, cell))
        self.shut.add(((cell[0], cell[1], a[2]), a[:2]))
        if not any(abs(k - a[2]) <= 1 for k in self.cols.get(cell, ())):
            self.fails.setdefault((cell[0], cell[1], a[2]), set()).add(a)

    def led(self, a, place):
        """A step from place A led to PLACE (in the cell it was for)."""
        self.known[(a, place[:2])] = place
        self.tries.pop((a, place[:2]), None)

    def forgive(self):
        self.forgiven += 1
        self.shut, self.fails, self.tries = set(), {}, {}

    def steps_from(self, n):
        """The steps planned from place N: [(place, cost)]."""
        got = []
        for dx, dy in self.STEPS:
            c = (n[0] + dx, n[1] + dy)
            if not self.within(c) or (n, c) in self.shut:
                continue
            base = 1.4142 if dx and dy else 1.0
            if dx and dy and self.solid((n[0] + dx, n[1], n[2])) and self.solid((n[0], n[1] + dy, n[2])):
                continue            # no way between two solid cells' corners
            if (n, c) in self.known:
                ends = [(self.known[(n, c)], 0.0)]
            else:
                near = [k for k in self.cols.get(c, ()) if abs(k - n[2]) <= 1]
                if near:
                    ends = [((c[0], c[1], min(near, key=lambda k: abs(k - n[2]))), 0.0)]
                else:
                    ends = [((c[0], c[1], n[2] + dk), self.climb if dk else 0.0) for dk in (0, 1, -1)
                            if self.span[0] <= n[2] + dk <= self.span[1]]
            for place, more in ends:
                if not self.solid(place):
                    got.append((place, base + more + self.doubt(place, not (dx and dy))))
        return got

    def plan(self, start):
        """The way from the place START: [START, the next place, ...] to
        the nearest place inside the box, [START] when START is one, None
        when there is no way within reach."""
        import heapq
        import math
        self.plans += 1
        if len(start) == 2:
            start = (start[0], start[1], 0)
        if not self.goals or not self.floors or not any(
                (c[0], c[1], k) not in self.not_goal for c in self.goals for k in self.floors):
            return None
        if self.is_goal(start):
            return [start]
        half = 0.5 * math.hypot(self.box[3][0], self.box[3][1])
        lo, hi = min(self.floors), max(self.floors)

        def ahead(n):
            x, y = self.middle_of(n)
            flat_ = max(0.0, math.hypot(x - self.middle[0], y - self.middle[1]) - half) / self.cell
            return max(flat_, lo - n[2], n[2] - hi)
        best, came, done = {start: 0.0}, {}, set()
        heap = [(ahead(start), 0.0, start)]
        while heap:
            _, g, n = heapq.heappop(heap)
            if n in done:
                continue
            done.add(n)
            if self.is_goal(n):
                way = [n]
                while n in came:
                    n = came[n]
                    way.append(n)
                return way[::-1]
            for place, cost in self.steps_from(n):
                if place in done:
                    continue
                g2 = g + cost
                if g2 < best.get(place, 1e18):
                    best[place], came[place] = g2, n
                    heapq.heappush(heap, (g2 + ahead(place), g2, place))
        return None

    def summary(self):
        return {"cell": self.cell, "floor": self.floor, "near": self.near,
                "steps": self.steps, "failed": self.failed, "cells": len(self.visited),
                "shut": len(self.shut) // 2, "solid": sum(1 for c in self.fails if self.solid(c)),
                "forgiven": self.forgiven, "plans": self.plans, "floors": list(self.floors),
                "avoided": len(self.avoid),
                "floors stood on": sorted(set(n[2] for n in self.visited)),
                "height": [round(self.low, 2), round(self.high, 2)]}

def expr_calls(expr):
    """The script functions an expression of a thread's calls."""
    got = set()
    if isinstance(expr, (tuple, list)) and expr and expr[0] == "call":
        got.add(expr[1])
        for a in expr[3] or []:
            got |= expr_calls(a)
    return got


def structure_wanted(expr):
    """The index a wait compares the level's structure index with: the
    constant beside a call of a LEVEL_GO_ON function among a call's
    arguments (function 13 [function 510, 2]: 2), or None."""
    if not (isinstance(expr, (tuple, list)) and expr and expr[0] == "call"):
        return None
    args = expr[3] or []
    if any(isinstance(a, (tuple, list)) and a and a[0] == "call" and a[1] in LEVEL_GO_ON for a in args):
        for a in args:
            if isinstance(a, (tuple, list)) and a and a[0] == "value" and isinstance(a[2], int):
                return a[2] & 0xffff
    for a in args:
        got = structure_wanted(a)
        if got is not None:
            return got
    return None


def structure_goal(group):
    """What a goal of a way file's "goals" line asks of the level's structure: (structure, the volume that is to bring it
    or None) for "sN" and "sN/V", (None, None) for a goal of volumes."""
    if not isinstance(group[0], str):
        return None, None
    to, _, by = group[0][1:].partition("/")
    return int(to), int(by) if by else None


def structure_specs():
    """The watches the level answer adds for the level's structure
    changes: the current structure's index and the table's count (the
    rows are read through the watcher as they are needed), and
     the teams at peace with team 1, whose table the fight reads."""
    return [STRUCTURE_NOW, STRUCTURE_COUNT, TEAMS_AT_PEACE % (TEAMS_AT_PEACE_AT + 2)]


def volume_tests(expr, tests=LEVEL_VOLUME_TESTS):
    """The trigger volumes an expression (port/link.py's reader's form:
    ('call', function index, evaluator, [arguments]), ('script', index,
    [arguments]), ('global', index), ('value', type, value), ('...',))
    tests objects in: each call of a function in TESTS whose first
    argument is a constant, that constant's low 16 bits, in the order
    met, each once."""
    got = []

    def walk(t):
        if not t or t[0] not in ("call", "script"):
            return
        args = t[-1]
        if t[0] == "call" and t[1] in tests and args and args[0][0] == "value":
            v = args[0][2] & 0xffff
            if v not in got:
                got.append(v)
        for a in args:
            walk(a)
    walk(expr)
    return got


def always_false(t):
    """Whether an expression can only give false: that constant; a block
    (LEVEL_BLOCK) by its last value; "all of" (LEVEL_ALL) with one such
    among its arguments."""
    if not isinstance(t, (tuple, list)) or not t:
        return False
    if t[0] == "value":
        return t[1] == LEVEL_BOOLEAN and isinstance(t[2], int) and not t[2] & 0xff
    if t[0] != "call" or not t[-1]:
        return False
    return always_false(t[-1][-1]) if t[1] == LEVEL_BLOCK else t[1] == LEVEL_ALL and any(always_false(a) for a in t[-1])


def never_ends(expr):
    """Whether a wait (a call of LEVEL_SLEEP_UNTIL) can never pass:
     what it waits for is always false. Script 198 of the fifth level
    looks after something in volume 100 so, for ever: the unit went into the
    box, which passes nothing, and stood there to the end of the run."""
    return isinstance(expr, (tuple, list)) and bool(expr) and expr[0] == "call" and expr[1] == LEVEL_SLEEP_UNTIL and \
        bool(expr[-1]) and always_false(expr[-1][0])


def volumes_out(expr, tests=LEVEL_VOLUME_TESTS):
    """The trigger volumes of an expression (volume_tests()) whose every
    test stands under an odd number of nots (LEVEL_NOT): a wait on them
    asks the player to be out of the box."""
    ways = {}

    def walk(t, out):
        if not t or t[0] not in ("call", "script"):
            return
        args = t[-1]
        if t[0] == "call" and t[1] in tests and args and args[0][0] == "value":
            ways.setdefault(args[0][2] & 0xffff, set()).add(out)
        if t[0] == "call" and t[1] == LEVEL_NOT:
            out = not out
        for a in args:
            walk(a, out)
    walk(expr, False)
    return sorted(v for v, got in ways.items() if got == {True})


class LevelAnswer(VolumeAnswer):
    """The next level's waits on a trigger volume, answered from the
    level's own script threads (--answer-level): driven by ViewAnswer once
    the volume answer has seen another level. COLS: the camera's 'point'
    and 'direction' and the first player's unit's centre ('unit centre',
    the watch 'player'); SCRIPTS: the run's ScriptReader (or anything with
    its newest()); the volume's box is read through the run's Watcher
    (watcher.value). The pushes and their judging are the volume
    answer's; CELL is the search's cell (WaySearch, --level-cell)."""

    name = "level"

    def __init__(self, cols, scripts, watcher=None, tests=LEVEL_VOLUME_TESTS, cell=LEVEL_CELL,
                 fine=LEVEL_FINE_CELL, ways=None):
        import math
        VolumeAnswer.__init__(self, cols, -1, -1, 0.0, None)
        self.init_args = (cols, scripts, watcher, tests, cell, fine, ways)
        self.scripts, self.watcher, self.tests = scripts, watcher, tuple(tests)
        # A way file's lines (read_ways; --level-way), the
        # player's start frame its places are in ((centre, facing in
        # radians); the file's start line, or the run's first settled
        # read), and the way walked now
        # (a list of them, one for each level; the first is the one
        # used until the level's count of trigger volumes names another)
        self.ways_all = list(ways) if isinstance(ways, (list, tuple)) else [ways] if ways else []
        ways = self.ways = self.ways_all[0] if self.ways_all else None
        self.goals_told = False     # whether the places of its goals were told
        self.plan_ask, self.plan_asked = None, []       # the file that asks for ways (PLAN_ASK); those asked
        self.ways_off = None        # why the way file is not used in this level (another level's)
        self.frame, self.frame_from = None, None
        if ways and ways.get("start"):
            st = ways["start"]
            self.frame, self.frame_from = (list(st[:3]), math.radians(st[3])), "the way file's start line"
        self.frame_read, self.frame_last = None, None   # the run's own read of the start: (centre, degrees)
        self.frame_first, self.frame_over = None, False
        self.kept = None            # {"volume", "places" (world), "at", "fails", "backs", "note"}
        self.kept_notes = []        # each way walked, for the report
        self.hold, self.holds, self.held_done = None, [], set()
        self.chained = None         # the volume a chain of ways on ended at, no wait gone for since
        self.nothing = None         # the second since which there has been nothing to go for
        self.on_again = set()       # the volumes a way on was joined to with nothing to go for, since the last set back
        self.ride, self.rode = None, []     # a moving floor seen (second, place); the last reads
        self.living_first = False   # stood for a squad's end before a far wait, since the last set back
        self.shut_out = {}          # volume: the shut door (object index) the way to it was left at
        self.cut, self.cuts, self.cut_kinds, self.cut_rests = None, [], set(), {}   # the thing struck at now; each one's note; the blades' kinds
        self.pressed, self.presses = set(), []      # the "press" lines' switches used since the last set back; the notes
        self.other_ways = {}        # volume: how often its way was changed for another of the file's, since the last set back
        self.flight, self.flown, self.flights, self.boarding = None, set(), [], None    # in a vehicle; the volumes flown to
        self.seated = None          # since when the unit has sat in a vehicle with nothing asked for
        self.door_states = {}       # every door's newest state, by its object's index
        self.plan_stale, self.stales = {}, 0    # questions whose answer came too late for where the unit was; how many in all
        self.door_held = {}         # whether it opens for nobody that comes near, by the same
        self.door_places = {}       # and its middle
        self.turned = set()         # (wait dropped, wait gone for instead), each once between set backs
        self.early, self.earlies = {}, []       # the way file's "after" lines: the waits not gone for yet; the notes
        self.rereads = []           # [run second, the volumes whose ways changed]: the way file read again
        self.stand_place, self.stood_notes = None, []       # a way file's stand place walked to now; each one's note
        self.cell = cell            # the search's cell (--level-cell); 0: no search
        self.fine_cell = fine       # the finer search's cell (--level-fine); 0: none
        self.search = None          # the WaySearch of the wait answered now, once the straight walk gains nothing
        self.fine = None            # the finer WaySearch near a box on another floor
        self.trail, self.fed = [], 0.0  # the unit's centre at each read since the search began; the newest read's second
        self.onward = None          # (grid, (dx, dy)): the step judged last raised the unit: the same way again
        self.fine_note = None       # its record in the search's note
        self.fine_over = False      # the finer search of this wait has ended
        self.fine_rest = None       # the finer grid kept when its search ended with no way: it goes on
                                    # once the unit stands in a part of it never stood in (LEVEL_FINE_AGAIN)
        self.fine_from = None       # run second the finer search began or went on from
        self.change = None          # the structure change answered now: {"row", "volume", "from", "to"}
        self.changes = []           # each structure change gone for, for the report
        self.tables = []            # the level's table of structure changes as read: [{run second, now, rows}]
        self.go_on = set()          # the scripts a stand ended for because they wait on the structure index
        # The structures the answer's own changes left (cleared
        # at a set back); a row back to one is not gone for
        # (with the game time of each change; a set back forgets
        # those made after the time it goes back to)
        self.structures_left, self.backs_noted = {}, set()
        self.again = {}             # (script, volume): how often a wait left alone was gone for again
        self.outs = set()           # (script, volume): waits that ask the player to be out of the volume
        self.volume_scripts = {}    # script: the game time it was first seen at a volume's wait
        self.volume_seen = {}       # the same, the time it was last seen at one
        self.waiting_now = {}       # script: what its newest read thread waits on: "structure", "finished", "other"
        self.endless = {}           # script: the volumes of a wait of its own that never ends
        self.out_since = None       # run second the unit first stood where a wait asks it to be out
        self.stand_doing = None     # what the script stood for did at the newest read
        self.searches = []          # each search's summary, for the report
        self.no_gain = 0            # straight walks in a row that brought the unit no nearer the box's middle
        self.time_high = None       # the highest game time the script reads gave (ticks)
        self.looked_at = 0.0        # run second of a stand's newest look round
        self.backs = []             # each time the level was set back: [{run second, game time, passed, ...}]
        self.level_count = None     # the trigger volumes of the level the reads are of
        self.count_new = None       # another count, as the newest script read had it
        self.levels = []            # each change to another level: [{run second, game time, volumes, passed}]
        self.turn_fast = None       # degrees a read with the look stick right over
        self.rule, self.rule_at = None, None    # the game's look rule and when it was read
        self.tracked = False        # whether lines of the aim by it may still wait in the script
        self.look_lag = LOOK_LAG    # seconds from the aim's lines to their making (learnt)
        self.tracks = [0, 0, 0, 0.0]    # the aim's samples, those with the view on the enemy, those that fired, seconds
        self.climbs = {}            # how far a held trigger lifts the view from push to push, by weapon
        self.rate_best = 0.0        # the most a walk has moved the unit in a read: a free walk's size
        self.rate_known = 0.0       # and that before the last set back or save
        self.rates = []             # the last walks' own
        self.rate_walks = 0         # the walks it was learnt from
        self.back_at = None         # when the level was last set back
        self.state = "reading"      # reading (no volume's wait), scene (the player's view not yet given),
                                    # walk, inside, carried
        self.waits, self.wait_keys = [], set()     # each distinct wait as first read
        self.target = None          # (script, volume index) answered now
        self.passed, self.left = [], set()          # (script, volume) passed; left alone
        self.gone, self.last_read = 0, None
        self.hop = None
        self.taken = False          # the volume answer's learnt turn and walk taken over
        self.distances = {}         # (script, volume): the box's middle from the unit (flat) when first read
        self.resumed, self.unit_at = False, None    # a run from a kept save; the unit's centre as last read
        self.stand_for = None       # [script, run second] whose wait passed last: stand while it goes on
        self.stands = []            # [{script, from, to, why, waits}] each stand, for the report
        self.way_first, self.way_firsts = LEVEL_WAY_FIRST, set()    # a wait with a way near first
        # The player's unit's vitality and the units near it
        # (read_vitals), each hit and each death, and the retreat
        self.vital, self.vital_at, self.vital_rows = None, None, []
        self.vital_recent = []      # the last few reads, for a death's record
        self.fresh_before, self.fresh_at = None, None
        self.hits, self.deaths = [], []
        self.unit_was, self.strike = None, None     # the unit's handle and when it was read; who struck it last
        self.track = []             # the unit's places LEVEL_TRACK_STEP apart: {"at", "full", "second"}
        self.retreat, self.retreats = None, []
        self.retreat_on = LEVEL_RETREAT
        self.no_back = None         # when a retreat last found no place to go back to
        self.retreat_quiet = None   # no new retreat before this run second (after one that stood its most)
        # The fight, and the stand after a set back
        self.fight_on = LEVEL_FIGHT
        self.fight, self.fights, self.fight_rest = None, [], None
        self.others = []            # the units near at the newest read (read_vitals), with their teams
        self.movers = {}            # the vehicles read: by index their newest place, way and speed
        self.dodges, self.dodged = [], 0        # each step aside from one
        self.dash_at = None         # the run second a dash's newest push ended
        self.let_be = {}            # a unit's index: the run second until which it is not fought
        self.strikers = set()       # the units seen with a shield: kept away from (LEVEL_FIGHT_SHIELD)
        self.vain = set()           # the units bursts left as they were: no fight from LEVEL_FIGHT_FAR with those
        self.hit_at = None          # run second the unit's shield or body last fell
        self.bursts, self.looks = 0, 0
        self.leaves = {}            # {(script, volume): the way on into its box, out of an open door's reach}
        self.hunt, self.hunts, self.hunt_left = None, [], {}    # the walk to an enemy a stand waits for
        self.hunt_times = {}        # an enemy's index: how often it was let be
        # The weapons held (read_arms), and what is made of them
        self.arms, self.arms_rows = None, []
        self.triggers = {}          # a kind of weapon: what its trigger does while held (weapon_trigger)
        self.with_rounds, self.dry_by = set(), {}       # weapons ever read with rounds; bursts in a row for nothing
        self.weapon_at, self.heat_most, self.cools = {}, {}, set()  # by index: its address, its most heat; those that cool
        self.swapped_at, self.swaps, self.blows = None, 0, 0
        self.threw_at = None        # the run second of the newest grenade
        # The trigger and the move stick a fight's push left on; the most rounds a weapon was read
        # loaded with; the tries to load each; what a second of fire took, by weapon and distance; the grenades
        # held; the way out from a place out of sight
        self.trigger_on, self.left_on = False, False
        self.most_loaded, self.loads, self.loaded, self.told = {}, {}, 0, {}
        self.grenades, self.sally, self.finishes = None, None, 0
        self.arm, self.arms_left, self.takes = None, {}, []     # the weapon walked to; those let be; each one's note
        self.arms_pushed = {}                           # the pushes at each weapon that lies near
        self.search_joins = {}                          # how often a wait's search ended on the file's way
        self.back_rest, self.back_rests = None, []      # {"until", "from", "of"}; each one's note
        self.back_times = []        # the game times of the set backs in a row to the same save
        # Planned ways: what plans them (a WayPlanner), the question not answered yet, how often a
        # wait's way or an enemy's was asked for, the places that held the unit, each plan's note
        self.planner, self.planned, self.plan_tries, self.plan_held, self.plans = None, None, {}, [], []
        self.things = {}            # what stood on a leg that held the unit: (x, y, radius) by object
        self.fetch, self.fetched, self.fetches = None, set(), []    # a weapon gone for by a planned way
        self.mute, self.tried = set(), None     # the kinds that fire nothing; the one in hand whose charge is watched
        self.brim = {}                      # the rounds a held kind had when one of its kind gave it none: that is its most
        self.carried = {}           # boxes carried by an object: where each was read, and whether it stands
        self.arms_barred = {}       # a weapon no player may take: the rounds it was first read with
        self.detour, self.detours = None, []    # a held way's places to come back to, and what came of each
        self.went = {}              # the volumes passed in this level, each with the game's tick then
        self.plan_hunted = {}       # when a way to each enemy was last asked for
        self.ambush, self.ambushed = None, {}   # the hidden enemy that is let come, how often each was
        # The doors near the unit (read_doors): the newest read's, each one's definition, the report's notes
        self.doors_at, self.doors_near, self.door_kinds, self.doors = None, {}, {}, {}
        self.plan_via = []          # the places of the file's way sent with the question asked last
        # The game's own save (SAVE_QUIT): the volumes it is made before, what copies the profile
        # (called with the volume or None; returns the copy's name and its files), the file that asks for one
        self.save_at, self.keep_saves, self.save_ask = set(), None, None
        self.save_dues = []         # the volumes of save_at whose save still waits for a fresh checkpoint
        self.saving, self.saves = None, []
        # When the unit last got on, how, what was read then and the places it stood in since; the fall off
        # a way; the times in a row the level's checkpoint was gone back to, and where that was
        self.stuck_on = LEVEL_STUCK
        self.gain_at, self.gain_why, self.gain_mark, self.gain_places = None, None, None, []
        self.gain_along = {}            # the fewest places left on each way since the last wait passed, by its volume
        self.dropped, self.stuck_tries, self.stuck_to = None, 0, None
        # When somebody was last fought or gone for in a stand for the living, and that stand's script; the shut
        # door on the way: when it was first and last ahead, and whether units were at it
        self.nobody_from, self.nobody_for, self.door_kept = None, None, None
        self.vehicles = {}          # each vehicle that was near the unit, as first read there
        # The object of a deck line as it stands now; the unit on board of it, and each time's note
        self.carrier, self.carrier_at, self.deck, self.decks, self.deck_height = None, None, None, [], None

    def read(self, samples, after=None):
        """The newest read with the camera (not idle) and the unit's centre,
        at or after AFTER, with the volume's box once read. The way the
        player faces is the look's own record's where it is read:
         the camera's is as old as the last picture."""
        r = self.read_camera(samples, after)
        look = self.look_now() if r is not None and self.look_walk else None
        r_ = r if look is None else dict(r, camera=r["direction"], direction=turned_to(r["direction"], look[1]))
        self.by_look = look is not None
        return r_

    look_walk = True                # the walk steered by the look's record (LEVEL_LOOK_WALK)
    by_look = False                 # whether the newest read was

    def view_given(self, samples, r):
        """Whether the view is the player's own: the camera at the unit
        (LEVEL_VIEW_NEAR), or where the unit was when the last picture was
        drawn (a push judged before the next one is drawn finds
        the camera behind)."""
        if flat(r["point"], r["unit centre"]) <= LEVEL_VIEW_NEAR:
            return True
        if not self.by_look:
            return False
        c = self.cols["unit centre"]
        for k in range(len(samples) - 1, -1, -1):
            s, v = samples[k]
            if s < r["second"] - LOOK_VIEW_BACK:
                return False
            if v[c] is not None and flat(r["point"], v[c]) <= LOOK_VIEW_NEAR:
                return True
        return False

    def read_camera(self, samples, after=None):
        """The newest read with the camera (not idle) and the unit's centre,
        at or after AFTER, with the volume's box once read."""
        c = self.cols
        keeper = getattr(self, "keeper", None)
        if keeper is not None:
            keeper.update(samples)
        for k in range(len(samples) - 1, -1, -1):
            s, v = samples[k]
            if after is not None and s < after:
                return None
            r = {"point": v[c["point"]], "direction": v[c["direction"]], "unit centre": v[c["unit centre"]]}
            if r["point"] is None or r["direction"] is None or [r["point"], r["direction"]] == list(WATCH_IDLE):
                continue
            if keeper is not None and not keeper.ok(k):
                continue
            if r["unit centre"] is None:
                continue
            if self.box:
                r.update(self.box)
            r["second"], r["values"] = s, v
            return r
        return None

    box = None

    def read_box(self, index):
        """The volume's fields through the watcher: {role: value}."""
        got = {}
        specs = volume_specs(index, VOLUME_PLAYER, -1)
        for role in ("volume count", "volume object", "volume forward", "volume up", "volume position",
                     "volume extents"):
            parsed = watch_specs([specs[role]])[0]
            got[role] = self.watcher.value(parsed[0]) if parsed and self.watcher is not None and \
                getattr(self.watcher, "mem", None) is not None else None
        if got["volume object"] not in (None, VOLUME_NONE):
            got = carried_box(self.watcher, index, got) or got
        return got

    def standing_boxes(self, tests, second, r):
        """TESTS, the waits (script, volume), without those whose box is
        carried by an object that moves now; the box of the wait
        gone for is brought up to date, and one that moved off is left until
        it stands. A box whose place cannot be worked out stays in, and is
        left alone as before."""
        got = []
        for script, vol in tests:
            box = self.read_box(vol)
            by = box.get("carried by")
            if by is None:
                got.append((script, vol))
                continue
            middle = volume_centre(box["volume position"], box["volume forward"], box["volume up"],
                                   box["volume extents"])
            note = self.carried.setdefault(vol, {"object": by, "seen": [], "stands": None, "rows": 0})
            seen = note["seen"]
            if not seen or second - seen[-1][0] >= 0.2:
                seen.append((second, middle))
            while len(seen) > 2 and second - seen[1][0] >= CARRIED_FOR:
                seen.pop(0)
            stands = second - seen[0][0] >= CARRIED_FOR and all(math.dist(middle, at) < CARRIED_STILL for _, at in seen)
            if stands != note["stands"] and note["rows"] < 40:
                note["rows"] += 1
                self._row(second, "volume %d's box (%s) is carried by object %d, its middle at %.1f %.1f %.1f%s: %s" % (
                    vol, " by ".join("%.1f" % e for e in box["volume extents"]), by, middle[0], middle[1], middle[2],
                    "" if r is None or r.get("unit centre") is None else ", %.1f away and %+.1f in height" % (
                        flat(r["unit centre"], middle), middle[2] - r["unit centre"][2]),
                    "it stands" if stands else "it moves, and is not gone for while it does"), None)
            note["stands"] = stands
            if self.target is not None and self.index == vol:
                if note.get("gone for") is None:
                    note["gone for"] = middle
                if math.dist(note["gone for"], middle) < CARRIED_OFF:
                    self.box, self.centre = box, middle
                    got.append((script, vol))
                    continue
                self._row(second, "volume %d's box moved off with object %d: the walk to it ends" % (vol, by), None)
                self.end_way("its box moved off", second, r)
                self.end_search("its box moved off", second)
                self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0
            note["gone for"] = None
            if stands:
                got.append((script, vol))
        return got

    def note_waits(self, threads, second):
        """The volumes the newest read's waiting threads test (a thread with
        a sleep until among its frames, LEVEL_SLEEP_UNTIL), [(script,
        volume)] in thread order; each distinct wait kept for the report (by
        script, the innermost function and the expression's text)."""
        got = []
        self.waiting_now = {}
        for idx, script, fi, expr, sleep, chain in threads:
            self.waiting_now[script] = "structure" if LEVEL_SLEEP_UNTIL in chain and expr and \
                expr_calls(expr) & set(LEVEL_GO_ON) else "finished" if sleep == LEVEL_SLEEP_FINISHED else "other"
            if LEVEL_SLEEP_UNTIL not in chain:
                continue
            vols = volume_tests(expr, self.tests) if expr else []
            if vols and never_ends(expr):
                # (no wait to go for)
                self.endless.setdefault(script, vols)
                continue
            if script in self.endless and self.endless[script] == vols:
                continue            # (the same one, read inside what it waits for)
            out = set(volumes_out(expr, self.tests)) if vols else ()
            for v in vols:
                if (script, v) not in got:
                    got.append((script, v))
                (self.outs.add if v in out else self.outs.discard)((script, v))
                self.volume_seen[script] = (self.scripts.game_time() if hasattr(
                    self.scripts, "game_time") else None) or 0
                self.volume_scripts.setdefault(script, self.volume_seen[script])
            if fi is None or sleep == -1:
                continue
            text = script_expression(self.scripts.sampler.code, expr) if expr is not None and \
                hasattr(self.scripts, "sampler") else repr(expr)
            key = (script, fi, text)
            if key not in self.wait_keys and len(self.waits) < LEVEL_WAITS_KEPT:
                self.wait_keys.add(key)
                self.waits.append({"run second": round(second, 1), "script": script, "function": fi,
                                   "volumes": vols, "expression": text[:600]})
        return got

    def squad_first(self, threads, order, second, newest):
        """Whether a script's wait for a squad's end goes before the waits
        of ORDER: none of them has a way near or is within WAY_ELSE. Once
        until the next set back, and the stand ends when a wait with a way
        near shows. One run was set back in the level's last
        fight; the only wait left for a volume was one of a room far
        behind, 64 away through the walls, and the unit pushed at a wall
        while the group the level's end waits for stood 11 from it."""
        if self.living_first or not order or any(o[0] == 0 or o[7] is not None or o[2] or o[3] <= WAY_ELSE
                                                 for o in order):
            return False
        self.stand_for_living(threads, second, newest)
        self.living_first = self.stand_for is not None
        return self.living_first

    def stand_by(self, threads, tests, second, newest):
        """While the script whose wait passed last goes on: None (stand),
        or the waits to choose from: that script's own volume waits, or
        every script's once it ends or has been stood for LEVEL_STAND_MOST
        seconds."""
        script, since = self.stand_for
        mine = [t for t in threads if t[1] == script]
        # The stand's clock starts again at each step of the
        # script (its waves after the structure change take longer than a
        # stand's most), for LEVEL_STAND_LONGEST in all
        now_doing = [(t[2], repr(t[3])) for t in mine]
        if now_doing != self.stand_doing:
            begun = self.stands[-1]["from"] if self.stands and self.stands[-1]["to"] is None else second
            if self.stand_doing is not None and second - begun < LEVEL_STAND_LONGEST:
                since = self.stand_for[1] = second
            self.stand_doing = now_doing
        own = [(sc, v) for sc, v in tests or [] if sc == script and (sc, v) not in self.passed and
               (sc, v) not in self.left]
        stand = self.stands[-1] if self.stands and self.stands[-1]["to"] is None and \
            self.stands[-1]["script"] == script else None
        why = None
        if own:
            why = "script %d waits for volume %s" % (script, ", ".join(str(v) for _, v in own))
        elif not mine:
            why = "script %d's thread ended" % script
        elif all(sleep == LEVEL_SLEEP_FINISHED for _, _, _, _, sleep, _ in mine):
            # A thread that has run to its end stays in the
            # list, its sleep -1 (script 337 finished as the
            # structure changed and the answer stood 602 s beside volume 0
            # while other scripts waited for volumes 15 and 16)
            why = "script %d's thread has finished" % script
        elif any(LEVEL_SLEEP_UNTIL in chain and expr_calls(expr) & set(LEVEL_GO_ON) for _, _, _, expr, _, chain
                 in mine):
            # a wait on which of the level's structures is the current one
            # (script 337's last wait): standing cannot pass it
            why = "script %d waits on the level's structure index: the player has to go on" % script
            self.go_on.add(script)
        elif second - since >= LEVEL_STAND_MOST:
            why = "stood %.0f s" % (second - since)
        elif second - since >= LEVEL_STAND_GLOBAL and (not self.ways or self.ways_off) and all(
                fi == LEVEL_SLEEP_UNTIL and not expr_calls(expr) - {LEVEL_SLEEP_UNTIL} for _, _, fi, expr, _, _ in mine) and any(
                    w[0] != script and w not in self.passed and w not in self.left for w in tests or []):
            # (nothing but another script answers that, and that one may wait for the player elsewhere)
            why = "script %d waits for a script global only, and another script for a volume" % script
        elif (self.chained is not None or self.living_first) and self.kept is None:
            on = self.waits_by_way(tests, second, newest)
            if on:
                why = "%sscript %d waits for volume %d, whose way is near" % (
                    ("" if self.chained is None else "the way on led past that wait to volume %d, and " % self.chained,)
                    + on[0])
        elif self.shut_out and self.kept is None:
            wait = self.door_opened(tests, second, newest)
            if wait is not None:
                why = "script %d waits for volume %d, and its door is open" % wait
        if why is None and self.goals() and self.passed:
            # The next goal is asked for: on to it (the fights on
            # the way are the fight's business)
            at = self.goals_stood_in(self.goal_rank(self.passed[-1][1]), tests, newest)
            on = [w for w in self.goal_waits(tests) if w not in self.passed and w not in self.left and
                  self.goal_rank(w[1]) == at + 1]
            change = self.goal_change(threads)
            afters = self.ways.get("afters") or {}
            kept = [w for w in self.goal_waits(tests) if w[1] in afters and w not in self.passed and w not in self.left
                    and self.goal_rank(w[1]) > at]
            if on:
                why = "script %d waits for volume %d, the next of the way file's goals" % on[0]
            elif kept and self.too_early(kept[0][0], kept[0][1], second):
                # (what that line waits for is done by fights: the enemies near are gone for)
                why = "script %d waits for volume %d, a goal the way file says is too early yet" % kept[0]
            elif change is not None and change[0] == at + 1:
                why = "the way file's next goal is the structure %d" % change[3]["wanted"]
        if why is None and self.goals() and not self.passed and self.kept is None:
            # (after a set back, or from a save, no wait passed is known; one run stood so for a squad beside the
            # way to a goal whose box was seen to stand 2 s after that stand began, and went for an enemy)
            on = self.waits_by_way(tests, second, newest)
            if on:
                why = "script %d waits for volume %d, a goal whose way is near" % on[0]
        if why is None:
            # what the thread does now: the innermost function of a wait,
            # or a sleep or a run of its statements
            doing = []
            for idx, sc, fi, expr, sleep, chain in mine:
                doing.append("waits on function %s" % fi if LEVEL_SLEEP_UNTIL in chain and fi is not None
                             else "sleeps or runs")
            if stand is None:
                stand = {"script": script, "from": round(second, 1), "to": None, "why": None, "doing": []}
                self.stands.append(stand)
                self._row(second, "script %d goes on (%s): standing where its wait passed" % (
                    script, "; ".join(doing)), newest)
            for d in doing:
                if d not in stand["doing"] and len(stand["doing"]) < 8:
                    stand["doing"].append(d)
            living = any(LEVEL_SLEEP_UNTIL in chain and expr_calls(expr) & set(LEVEL_LIVING)
                         for _, _, _, expr, _, chain in mine)
            if not living:
                self.end_hunt("the script waits for no count of the living", second)
            elif self.hunt is None and newest is not None and newest.get("unit centre") is not None:
                self.hunt = {"since": second, "at": list(newest["unit centre"]), "index": None, "blocked": 0,
                             "was": None, "note": None}
            return None
        self.end_hunt("the stand ended", second)
        self.stand_for = None
        if stand is not None:
            stand["to"], stand["why"] = round(second, 1), why
            self._row(second, "the stand ends: %s" % why, newest)
        elif why.endswith("has finished"):
            self._row(second, "no stand: %s" % why, newest)
        return own or tests or []

    def waits_by_way(self, tests, second, r):
        """The waits TESTS lists that are still to be gone for and that the
        way file has a way to, one of its own places near the unit,
         as (script, volume)."""
        u = r.get("unit centre") if r else None
        return [(script, vol) for script, vol in self.goal_waits(tests) if u is not None and
                (script, vol) not in self.passed and (script, vol) not in self.left and
                self.way_near(vol, self.read_box(vol).get("volume count"), u) is not None and
                not self.too_early(script, vol, second)]

    def door_opened(self, tests, second, r):
        """The wait (script, volume) of TESTS whose way was left at a shut
        door that is open now, or None; it is one to go for again.
         One run fought at the door before volume 21, had given up the
        way through it, and stood on for the script that opened it."""
        for vol, idx in list(self.shut_out.items()):
            if self.door_states.get(idx) not in ("open", "opening"):
                continue
            del self.shut_out[vol]
            on = [w for w in tests or [] if w[1] == vol and w not in self.passed]
            if on:
                self.left.discard(on[0])
                self._row(second, "the door (object %d) the way to volume %d was left at is %s: gone for again" % (
                    idx, vol, self.door_states[idx]), r)
                return on[0]
        return None

    def turn_to_way(self, tests, second, r):
        """A wait with no way near was gone for, and now one shows that has
        a way beside the unit: the first is dropped. One run of
        that round came back from a save in volume 32: at the first read
        the script that asks for volume 34 slept for 33 ticks more, and an
        old wait for volume 24, 20 behind the unit, was the only one there
        was. True when the wait gone for is dropped; once for each pair."""
        if self.target is None or not self.hop or not self.hop.get("no way near") or not self.way_first or \
                self.state not in ("scene", "walk") or self.retreat is not None or \
                (self.kept is not None and "through" in self.kept) or \
                (self.hold is not None and self.hold["to"] is None):
            return False
        on = [w for w in self.waits_by_way(tests, second, r)
              if w != self.target and (self.target, w) not in self.turned]
        if not on:
            return False
        self.turned.add((self.target, on[0]))
        self.hop["dropped"] = round(second, 1)
        self._row(second, "script %d's wait for volume %d is dropped: script %d waits for volume %d, whose way is "
                          "near the unit" % (self.target + on[0]), r)
        self.end_way("another wait's way is near", second, r)
        self.end_search("another wait's way is near", second)
        self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0
        self.change = None
        return True

    def stand_for_living(self, threads, second, newest):
        """No wait to go for: a stand for a script that waits
        for a count of the living, so that its squad is hunted. Two scripts
        waited for volume 16; the answer went for the one's wait and stood
        for that one alone, which then asked for the structure left behind,
        while the other waited for a squad's end: the unit stood with no
        look round and no hunt for more than 11 minutes. A script seen at a
        volume the answer has passed comes first."""
        went = [v for _, v in self.passed]
        found = []
        for _, script, _, expr, _, chain in threads:
            if LEVEL_SLEEP_UNTIL in chain and expr and expr_calls(expr) & set(LEVEL_LIVING):
                seen = [v for w in self.waits if w["script"] == script for v in w["volumes"] if v in went]
                found.append((0 if seen else 1, script, seen[-1] if seen else None))
        if not found:
            return
        _, script, vol = min(found, key=lambda f: f[:2])
        if vol is not None and (script, vol) not in self.passed:
            self.passed.append((script, vol))
        self.stand_for, self.stand_doing = [script, second], None
        self._row(second, "no wait near to go for, and script %d%s waits for a squad's end: standing for it" % (
            script, "" if vol is None else ", at volume %d's wait before," % vol), newest)

    def count_saved(self, threads, tests, second, newest):
        """A wait the game's save has passed already: after a
        set back, or in a run begun from a save, the waits passed are not
        known, and an "onward" line begins only once its volume's wait was
        seen to pass. one run, begun past volume 15's wait, stood
        so for 471 s for a squad behind a door 40 s of its own way would
        have opened. So with no wait passed and a script that waits for a
        count of the living, the volume of an "onward" line whose box holds
        the unit and that no script waits for is counted as passed by that
        script, and the stand for it begins. True when one is."""
        rules = (self.ways.get("onwards") or {}) if self.ways and not self.ways_off else {}
        u = newest.get("unit centre") if newest else None
        if self.passed or not rules or u is None or not threads:
            return False
        living = [script for _, script, _, expr, _, chain in threads
                  if LEVEL_SLEEP_UNTIL in chain and expr and expr_calls(expr) & set(LEVEL_LIVING)]
        if not living:
            return False
        for vol in sorted(rules):
            box = self.read_box(vol)
            where = [box.get("volume " + k) for k in ("position", "forward", "up", "extents")]
            if vol in [v for _, v in tests or []] or None in where or not volume_inside(u, *where)[0]:
                continue
            self.passed.append((living[0], vol))
            self.stand_for, self.stand_doing = [living[0], second], None
            self._row(second, "in volume %d's box with no script waiting for it: the save had passed that wait; "
                              "standing for script %d, which waits for a squad's end" % (vol, living[0]), newest)
            return True
        return False

    def end_hunt(self, why, second):
        """No enemy to walk to any more: the hunt's note ended."""
        h, self.hunt = self.hunt, None
        if h is not None and h["note"] is not None:
            h["note"]["to"], h["note"]["ended"] = round(second, 1), why

    def flight_waited(self):
        """Whether a wait that is still too early leads to a flight: the unit stays by the vehicles meanwhile. (One went
        after a far enemy instead, and had a shut door between itself and them when the time came.)"""
        flies = (self.ways.get("flies") or {}) if self.ways and not self.ways_off else {}
        return any(n["to"] is None and vol in flies and vol not in self.flown for (_, vol), n in self.early.items()) or \
            self.flight_next(flies)

    def flight_next(self, flies):
        """Whether the goal after the last one passed is a flight that the way file calls too early yet, though no script
        asks for it: the level's own story goes on meanwhile. After a set back, or from a save, with no wait seen to pass,
        the last goal is the one in whose box the unit stands."""
        if not flies or not self.goals() or self.unit_at is None:
            return False

        def holds(v):
            box = [self.read_box(v).get("volume " + k) for k in ("position", "forward", "up", "extents")]
            return None not in box and volume_inside(self.unit_at, *box)[0]
        goals, afters = self.goals(), self.ways.get("afters") or {}
        for rank, group in enumerate(goals[1:]):
            for vol in group:
                rule = afters.get(vol) if vol in flies and vol not in self.flown else None
                if rule is None or all(self.global_is(*q) for q in rule["tests"]):
                    continue
                before = [v for v in goals[rank] if not isinstance(v, str)]
                if self.passed[-1][1] in before if self.passed else any(holds(v) for v in before):
                    return True
        return False

    def hunt_step(self, view, pad, now, second, r):
        """One push toward the enemy a stand's script waits for (
        above): True while it walks, False when the stand stands."""
        import math
        h, v = self.hunt, self.vital
        if self.flight_waited():
            return False
        if h is None or not self.fight_on or v is None or r.get("unit centre") is None or \
                second - h["since"] < LEVEL_HUNT_AFTER:
            return False
        u = r["unit centre"]
        foes = [o for o in self.enemies() if (LEVEL_FIGHT_CLOSE < o["distance"] or not self.in_sight(o)) and
                o["distance"] <= LEVEL_HUNT_FAR and
                not self.hunt_left.get(o["index"], 0.0) > second]
        if any(o["distance"] <= LEVEL_FIGHT_CLOSE and self.in_sight(o) for o in self.enemies()):
            return False
        if self.planned is not None or not foes:
            return self.plan_hunt(second, r)
        if not any(self.in_sight(o) for o in foes) and self.plan_hunt(second, r):
            return True             # walls between: by a planned way, not straight at them
        kept = [o for o in foes if o["index"] == h["index"]]
        o = kept[0] if kept else foes[0]
        if o["index"] != h["index"]:
            h["index"], h["blocked"], h["was"], h["best"], h["stale"] = o["index"], 0, None, o["distance"], 0
        elif o["distance"] <= h["best"] - LEVEL_HUNT_NEARER:
            h["best"], h["stale"] = o["distance"], 0
        else:
            h["stale"] += 1
        note = h["note"]
        if note is None:
            note = h["note"] = {"run second": round(second, 1), "place": self.frame_place(u), "pushes": 0, "blocked": 0,
                                "let be": 0, "to": None, "ended": None}
            self.hunts.append(note)
            self._row(second, "the script waits for a squad's end: to the nearest enemy, %.2f away" % o["distance"], r)
        if h["was"] is not None:
            h["blocked"] = h["blocked"] + 1 if flat(h["was"], u) < LEVEL_HUNT_MOVED else 0
            note["blocked"] += 1 if h["blocked"] else 0
        # the leash: a place further from the stand than the unit's own is not walked to
        ahead = [u[0] + (o["at"][0] - u[0]) / o["distance"], u[1] + (o["at"][1] - u[1]) / o["distance"]]
        if h["blocked"] >= LEVEL_HUNT_BLOCKED or h["stale"] >= LEVEL_HUNT_STALE or (
                flat(ahead, h["at"]) > LEVEL_HUNT_LEASH and flat(ahead, h["at"]) > flat(u, h["at"])):
            times = self.hunt_times[o["index"]] = self.hunt_times.get(o["index"], 0) + 1
            self.hunt_left[o["index"]] = second + LEVEL_HUNT_LET * 2 ** min(times - 1, 3)
            note["let be"] += 1
            h["index"], h["blocked"], h["was"] = None, 0, None
            return False
        rate = max(self.rate_best, self.walk_rate, 0.01)
        left = o["distance"] - LEVEL_FIGHT_CLOSE + 0.3
        reads = max(3, min(LEVEL_SEARCH_READS, int(round(left / rate))))
        want = off(angles(r["direction"])[1], bearing(u, o["at"]))
        side = h["blocked"] >= 2 and h["blocked"] % 2 == 0
        if side:
            want += 80.0 if h["blocked"] % 4 == 0 else -80.0
        jump = h["blocked"] % 2 == 1 and self.blind_jump(u, o["at"])
        want = math.radians(want)
        h["was"] = list(u)
        note["pushes"] += 1
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)])] + (
                       [("press", ["a-button", "%dr" % WAY_JUMP], "+1r")] if jump else []) +
                   [("stick", ["left", "0", "0"], "+%dr" % (reads - 1 if jump else reads))],
                   "the level: to an enemy the script waits for (%d reads%s, %.2f away)" % (
                       reads, ", to the side" if side else ", with a jump" if jump else "", o["distance"]), reads=reads)
        return True

    def frame_place(self, point):
        """A world point in the player's start frame, rounded (or the
        world point when there is no frame)."""
        if point is None:
            return None
        return [round(x, 2) for x in (world_to_frame(self.frame, point) if self.frame is not None else point)]

    def read_vitals(self, second):
        """The player's unit's vitality and the units near it, read every
        LEVEL_VITALS_EVERY seconds (above); a hit kept when the shield or
        the body fell. Returns the newest read or None."""
        w = self.watcher
        if w is None or getattr(w, "mem", None) is None or not hasattr(w, "objects"):
            return self.vital
        every = LEVEL_VITALS_EVERY if self.fight is None else LOOK_VITALS if self.tracked else LEVEL_FIGHT_VITALS
        if any(m["speed"] >= MOVER_FAST and m["away"] <= MOVER_FAR for m in self.movers.values()):
            every = MOVER_EVERY
        if self.vital_at is not None and second - self.vital_at < every:
            return self.vital
        self.vital_at = second
        handle = self.watch_value(PLAYER_UNIT_HANDLE)
        me = w.object_address(handle) if handle not in (None, -1) else None
        if not me:
            if self.unit_was is not None and second - self.unit_was[1] <= STRIKE_AFTER:
                self.read_strikes(w, w.object_address(self.unit_was[0]), second, True)
            return self.vital
        raw, at, tm = w.read_at(me + OBJECT_VITALITY, 16), w.read_at(me + UNIT_CENTRE, 12), \
            w.read_at(me + OBJECT_TEAM, 2)
        if raw is None or at is None:
            return self.vital
        mb, ms, body, shield = struct.unpack("<4f", raw)
        centre = list(struct.unpack("<3f", at))
        team = struct.unpack("<h", tm)[0] if tm else None
        # The teams at peace with the unit's, a bit a team
        # (none read: a unit of another team is taken for an enemy)
        peace = self.watch_value(TEAMS_AT_PEACE % (TEAMS_AT_PEACE_AT + 2 * team)) if team is not None and \
            0 <= team < TEAMS else None
        self.read_arms(me, second)
        others, mine = [], (handle & 0xffff)
        for idx, kind, obj in w.objects():
            if idx == mine:
                continue
            oc, ov = w.read_at(obj + UNIT_CENTRE, 12), w.read_at(obj + OBJECT_VITALITY, 16)
            if oc is None or ov is None:
                continue
            ovs = struct.unpack("<4f", ov)
            if not ovs[2] > 0.0 and idx not in self.finish:
                continue            # no body left (dead), or none to begin with
            ot = w.read_at(obj + OBJECT_TEAM, 2)
            oc = list(struct.unpack("<3f", oc))
            ot = struct.unpack("<h", ot)[0] if ot else None
            same = ot is not None and ot == team
            held = w.read_at(obj + OBJECT_PARENT, 4) if kind == 0 else None
            others.append({"distance": flat(centre, oc), "kind": kind, "same team": same, "index": idx, "team": ot,
                           "rides": held is not None and struct.unpack("<i", held)[0] != -1,
                           "peace": same or ot is None or ot < 0 or (peace is not None and ot < TEAMS and
                                                                     bool(peace >> ot & 1)),
                           "height": oc[2] - centre[2], "at": oc, "body": ovs[2], "shield": ovs[3]})
        others.sort(key=lambda o: o["distance"])
        self.others = others
        self.note_movers(second)
        self.note_vehicles(w, second)
        self.unit_was = (handle, second)
        self.read_strikes(w, me, second, False)
        foes = [o for o in others if not o["peace"]]
        v = {"second": round(second, 1), "game time": self.scripts.game_time() if hasattr(self.scripts, "game_time")
             else None, "body": round(body, 3), "shield": round(shield, 3), "max body": round(mb, 2),
             "max shield": round(ms, 2), "team": team, "place": self.frame_place(centre), "centre": centre,
             "others within": [sum(1 for o in foes if o["distance"] <= d) for d in (5.0, 10.0, 20.0)],
             "team within": [sum(1 for o in others if o["peace"] and o["distance"] <= d) for d in (5.0, 10.0, 20.0)],
             "units": len(others) + 1,
             "nearest": [[round(o["distance"], 2), o["kind"], round(o["height"], 2), self.frame_place(o["at"]),
                          round(o["body"], 2), round(o["shield"], 2)]
                         for o in foes if o["distance"] <= LEVEL_NEAR_UNITS][:LEVEL_NEAR_KEPT]}
        before, self.vital = self.vital, v
        self.vital_recent = (self.vital_recent + [v])[-LEVEL_RECENT:]
        if before is None or abs(before["body"] - v["body"]) >= 0.01 or abs(before["shield"] - v["shield"]) >= 0.05 \
                or before["others within"] != v["others within"]:
            if len(self.vital_rows) < LEVEL_VITAL_ROWS:
                self.vital_rows.append([v["second"], v["game time"], v["body"], v["shield"], v["place"],
                                        v["others within"], v["nearest"][0][0] if v["nearest"] else None])
        if before is not None and (before["shield"] - v["shield"] >= LEVEL_HIT_DROP or
                                   before["body"] - v["body"] >= 0.01):
            hit = {"run second": v["second"], "game time": v["game time"], "body": v["body"], "shield": v["shield"],
                   "fell": [round(before["body"] - v["body"], 3), round(before["shield"] - v["shield"], 3)],
                   "place": v["place"], "others within": v["others within"], "nearest": v["nearest"],
                   "answering": None if self.target is None else list(self.target), "state": self.state,
                   "way place": None if self.kept is None else [self.kept["volume"], self.kept["at"] + 1]}
            if len(self.hits) < LEVEL_HITS_KEPT:
                self.hits.append(hit)
        if before is not None and (before["shield"] - v["shield"] >= 0.02 or before["body"] - v["body"] >= 0.01):
            self.hit_at = second
        # the track for the retreat (nothing before a drop can
        # be walked back to)
        if self.track and (centre[2] < self.track[-1]["at"][2] - LEVEL_TRACK_DROP or
                           flat(self.track[-1]["at"], centre) > LEVEL_TRACK_GAP):
            self.track = []
        if not self.track or flat(self.track[-1]["at"], centre) >= LEVEL_TRACK_STEP:
            self.track = (self.track + [{"at": centre, "full": shield >= LEVEL_SHIELD_FULL or ms <= 0.0,
                                         "second": v["second"]}])[-LEVEL_TRACK_KEPT:]
        elif shield >= LEVEL_SHIELD_FULL:
            self.track[-1]["full"] = True
        return v

    def note_vehicles(self, w, second):
        """Each vehicle within VEHICLE_NEAR of the unit, once:
        where it stood when it was first read there, whether the game lets
        anybody in (a wreck, one closed to the player: port/play)
        and whether one sat in it. For the report: which part of a level has
        a vehicle that could be driven."""
        for o in self.others:
            if o["kind"] != 1 or o["distance"] > VEHICLE_NEAR or o["index"] in self.vehicles or \
                    len(self.vehicles) >= VEHICLES_KEPT:
                continue
            obj = next((a for i, _, a in w.objects((1,)) if i == o["index"]), None)
            raw = w.read_at(obj, 0x138) if obj else None
            if raw is None or len(raw) != 0x138:
                continue
            child, parent = (h & 0xffff for h in struct.unpack_from("<II", raw, 0x10))
            sits, n = 0, 0
            while child != 0xffff and n < 16:
                inner = w.object_address(child)
                link = w.read_at(inner + 0xc, 4) if inner else None
                if link is None:
                    break
                sits += any(i == child for i, _, _ in w.objects((0,)))
                child, n = struct.unpack("<I", link)[0] & 0xffff, n + 1
            m = self.movers.get(o["index"]) or {}
            self.vehicles[o["index"]] = {
                "run second": round(second, 1), "place": self.frame_place(o["at"]), "away": round(o["distance"], 1),
                "height": round(o["height"], 1), "kind": struct.unpack_from("<I", raw)[0] & 0xffff, "sit in it": sits,
                "carried": parent != 0xffff, "wreck": bool(raw[0x10a] & 4), "closed": bool(raw[0x135] & 0x10),
                "upright": round(struct.unpack_from("<f", raw, 0x84)[0], 2), "peace": o["peace"],
                "speed": round(m.get("speed", 0.0), 1), "after": self.passed[-1][1] if self.passed else None}

    def read_strikes(self, w, me, second, after):
        """The last that hurt the unit at ME, by the game's own record
        (above); AFTER: the player has no unit any more."""
        raw, vit = (w.read_at(me + UNIT_STRIKES, 4 * UNIT_STRIKE_SIZE), w.read_at(me + OBJECT_VITALITY, 16)) if me else (None, None)
        if raw is None or vit is None:
            return
        got = [struct.unpack_from("<ifii", raw, UNIT_STRIKE_SIZE * k) for k in range(4)]
        got = sorted((q for q in got if q[0] > 0 and q[1] == q[1] and 0.0 < q[1] < 1e6), reverse=True)
        kinds = dict((o["index"], o) for o in self.others)
        by = []
        for time, amount, handle, player in got:
            o, index = kinds.get(handle & 0xffff), None if handle == -1 else handle & 0xffff
            tag = None if index is None else w.read_at(w.object_address(handle) or 0, 4)
            by.append({"ago": got[0][0] - time, "amount": round(amount, 2), "index": index,
                       "itself": self.unit_was is not None and handle == self.unit_was[0],
                       "definition": None if tag is None else struct.unpack("<I", tag)[0] & 0xffff,
                       "kind": o and o["kind"], "away": o and round(o["distance"], 2), "peace": o and o["peace"]})
        if by or after:
            body, shield = struct.unpack("<4f", vit)[2:]
            self.strike = {"second": round(second, 1), "body": round(body, 3), "shield": round(shield, 3), "after": after, "by": by}

    def note_movers(self, second):
        """The way and the speed of each vehicle read, from its
        last two places; whoever is in it: an ally's runs a unit over too."""
        got = {}
        for o in self.others:
            if o["kind"] != 1:
                continue
            m = self.movers.get(o["index"])
            if m is not None and second - m["second"] < 0.5 * MOVER_EVERY:
                got[o["index"]] = m
                continue
            v = [0.0, 0.0]
            if m is not None and second - m["second"] <= MOVER_OLD + LEVEL_VITALS_EVERY and \
                    flat(o["at"], m["at"]) <= MOVER_FAR:
                v = [(o["at"][k] - m["at"][k]) / (second - m["second"]) for k in (0, 1)]
            got[o["index"]] = {"second": second, "at": o["at"], "v": v, "speed": (v[0] ** 2 + v[1] ** 2) ** 0.5,
                               "away": o["distance"], "peace": o["peace"]}
        self.movers = got

    def wary(self, second):
        """Whether a fast vehicle is within MOVER_WARY of the unit."""
        return any(m["speed"] >= MOVER_FAST and m["away"] <= MOVER_WARY and second - m["second"] <= MOVER_OLD
                   for m in self.movers.values())

    def own_speed(self):
        """The unit's own way a second, from its last places read:
         (0, 0) when they are too near or too far apart in time."""
        got = [q for q in self.vital_recent if q.get("centre") is not None]
        for q in reversed(got[:-1]):
            t = got[-1]["second"] - q["second"]
            if t >= 0.4:
                return [(got[-1]["centre"][k] - q["centre"][k]) / t for k in (0, 1)] if t <= 1.5 else [0.0, 0.0]
        return [0.0, 0.0]

    def coming(self, u, second, wide=MOVER_WIDE, soon=MOVER_SOON, own=(0.0, 0.0)):
        """The vehicle that will pass within WIDE of the unit at U, which
        goes OWN a second itself, in SOON seconds or less, the first:
        (seconds until then, how far the unit is from its line, to its left
        if above 0, the vehicle); None when there is none."""
        first = None
        for m in self.movers.values():
            if m["speed"] < MOVER_FAST or second - m["second"] > MOVER_OLD or abs(m["at"][2] - u[2]) > MOVER_HIGH:
                continue
            late = second - m["second"]
            dx, dy = (u[k] - m["at"][k] - m["v"][k] * late for k in (0, 1))
            vx, vy = (m["v"][k] - own[k] for k in (0, 1))
            fast = max(1e-3, math.hypot(vx, vy))
            when = (dx * vx + dy * vy) / fast ** 2
            aside = (vx * dy - vy * dx) / fast
            if 0.0 < when <= soon and abs(aside) < wide and (first is None or when < first[0]):
                first = (when, aside, m)
        return first

    def by_edges(self):
        """The volumes of the way file's "edges" lines while the unit is on the way to one of them or stands after it."""
        edges = (self.ways.get("edges") or ()) if self.ways and not self.ways_off else ()
        now_for = self.target[1] if self.target is not None else self.passed[-1][1] if self.passed else None
        return edges if now_for in edges or self.kept is not None and self.kept["volume"] in edges else ()

    def blind_jump(self, u, goal):
        """Whether a push at GOAL that gained nothing may be made again with a jump: not on a stretch of an "edges" line, unless
        GOAL is higher than the unit at U. (Beside an open window such a jump set the unit on the sill, and the next push took
        it out: five lives of one run.) The jumps that the way file asks for are none of these."""
        return not self.by_edges() or goal[2] - u[2] > BLIND_JUMP_UP

    def footing(self, u, degrees, far):
        """Whether FAR from U toward DEGREES there is floor as far as the unit knows: within FOOTING of its own track or of the
        way file's legs. Always so but on the stretches of an "edges" line. (Two units backed away from an enemy, or stepped
        aside from a vehicle, over an edge they do not see.)"""
        edges = self.by_edges()
        if not edges or self.frame is None:
            return True
        p = [u[0] + far * math.cos(math.radians(degrees)), u[1] + far * math.sin(math.radians(degrees)), u[2]]
        lines = [[q["at"] for q in self.track]] + [
            [frame_to_world(self.frame, q) for q in self.ways["ways"].get(v) or ()] for v in edges]
        return any(abs(u[2] - a[2]) <= WAY_HIGH and across(p, a, b) <= FOOTING for line in lines for a, b in zip(line, line[1:]))

    def dodge_step(self, view, pad, now, second, r):
        """One push out of a coming vehicle's way (above): True
        when it is made."""
        import math
        u, v = r.get("unit centre"), self.vital
        if u is None or v is None or not self.movers or self.riding(u, second):
            return False
        k = self.kept
        dash = k is not None and k["at"] < len(k["places"]) and k["runs"][k["at"]] == "dash" and self.running()
        wide, own = (DASH_WIDE, self.own_speed()) if dash else (MOVER_WIDE, (0.0, 0.0))
        got = self.coming(u, second, wide, DASH_SOON, own) if dash else self.coming(u, second)
        if got is None:
            return False
        when, aside, m = got
        line = math.degrees(math.atan2(m["v"][1] - own[1], m["v"][0] - own[0]))
        left = aside > 0.0
        if abs(aside) < 0.3 and k is not None and k["at"] < len(k["places"]):
            # (right before it: to the side the way goes on)
            goal = k["places"][k["at"]]
            left = m["v"][0] * (goal[1] - u[1]) - m["v"][1] * (goal[0] - u[0]) > 0.0
        side = line + (90.0 if left else -90.0)
        if dash:
            # (on along the way, half to the side; straight to the side only when the way goes against it)
            on = bearing(u, k["places"][k["at"]])
            turned = off(on, side)
            side = side if abs(turned) > DASH_AGAINST else on + 0.5 * turned
        if not self.footing(u, side, DODGE_STEP):
            side += 180.0
            if not self.footing(u, side, DODGE_STEP):
                return False
        want = math.radians(off(angles(r["direction"])[1], side))
        rate = max(self.rate_best, self.walk_rate, 0.01)
        far = max(DODGE_STEP, wide + 0.2 - (abs(aside) if left == (aside > 0.0) else -abs(aside)))
        reads = max(3, min(DODGE_READS, int(round(far / rate))))
        note = {"run second": round(second, 1), "place": v["place"], "speed": round(m["speed"], 1),
                "away": round(flat(u, m["at"]), 1), "seconds": round(when, 1), "aside": round(aside, 2),
                "peace": m["peace"], "after": None}
        self.dodged += 1
        if len(self.dodges) < DODGES_KEPT:
            self.dodges.append(note)
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                    ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: aside, %d reads, from a vehicle %.1f away that comes at %.1f a second (%.1f s, %.1f to the "
                   "side)" % (reads, note["away"], m["speed"], when, abs(aside)), reads=reads, retreat=note, quick=True,
                   dodge=note)
        return True

    def read_doors(self, second):
        """The level's doors, read every DOOR_EVERY seconds (
        above): the newest reads of those within DOOR_NEAR (flat) of the
        player's unit, by the objects' indices; each door's place and flags
        kept once, and a row when one that is near changed its state."""
        w, u = self.watcher, None if self.vital is None else self.vital.get("centre")
        if w is None or getattr(w, "mem", None) is None or not hasattr(w, "objects") or u is None or (
                self.doors_at is not None and second - self.doors_at < DOOR_EVERY):
            return self.doors_near
        self.doors_at, self.doors_near = second, {}
        at = MACHINE_AT
        for idx, _, obj in w.objects((OBJECT_MACHINE,)):
            raw = w.read_at(obj, MACHINE_SIZE)
            if raw is None:
                continue
            centre = list(struct.unpack_from("<3f", raw, at["centre"]))
            away = flat(u, centre)
            near = away <= DOOR_NEAR and abs(u[2] - centre[2]) <= DOOR_NEAR
            kind = self.door_kinds.get(idx)
            handle, = struct.unpack_from("<i", raw, at["definition"])
            if kind is None or kind[0] != handle:
                d = w.record("!", handle) if hasattr(w, "record") else None
                got = [w.read_at(d + MACHINE_DEFINITION[k], n) if d else None
                       for k, n in (("type", 2), ("radius", 4), ("seconds", 4))]
                if None in got:
                    continue
                kind = self.door_kinds[idx] = (handle, struct.unpack("<h", got[0])[0], struct.unpack("<f", got[1])[0],
                                               struct.unpack("<f", got[2])[0])
            if kind[1] != MACHINE_DOOR:
                continue
            own, = struct.unpack_from("<f", raw, at["radius"])
            radius = kind[2] if kind[2] >= 0.0001 else own
            forward = struct.unpack_from("<3f", raw, at["forward"])
            open_, moving = struct.unpack_from("<2f", raw, at["open"])
            flags, = struct.unpack_from("<I", raw, at["flags"])
            side = sum((u[k] - centre[k]) * forward[k] for k in range(3))
            by = sum(1 for o in self.others if o["body"] > 0.0 and math.dist(o["at"], centre) <= radius)
            state = "shut" if open_ <= 0.0 and moving == 0.0 else "open" if open_ >= 1.0 and moving == 0.0 else \
                "shutting" if moving < 0.0 else "opening" if moving > 0.0 else "part open"
            door = {"index": idx, "second": second, "centre": centre, "away": away, "radius": radius, "open": open_,
                    "state": state, "flags": flags, "front": side > 0.0, "others": by}
            self.door_states[idx], self.door_places[idx] = state, centre
            self.door_held[idx] = bool(flags & DOOR_NOT_ITSELF)
            if near:
                self.doors_near[idx] = door
            note = self.doors.get((idx, handle))
            if note is None:
                if len(self.doors) >= DOOR_NOTES:
                    continue
                note = self.doors[(idx, handle)] = {
                    "object": idx, "place": self.frame_place(centre), "radius": round(radius, 2), "flags": flags,
                    "faces": self.frame_turn(forward), "seconds open": round(kind[3], 1), "rows": []}
            rows = note["rows"]
            if near and (not rows or rows[-1][1] != state):
                if len(rows) < DOOR_ROWS:
                    rows.append([round(second, 1), state, round(open_, 2), round(away, 2),
                                 "front" if side > 0.0 else "back", by, self.frame_place(u)])
        return self.doors_near

    def things_on(self, u, goal):
        """The objects that stand on the leg from the unit at U to GOAL and
        may hold it (above): [(type, index, centre, radius)],
        the nearest to the unit first."""
        w, got = self.watcher, []
        if w is None or getattr(w, "mem", None) is None or not hasattr(w, "objects"):
            return got
        for idx, kind, obj in w.objects(OBJECT_THINGS):
            raw = w.read_at(obj, 0x40)
            if raw is None:
                continue
            centre = list(struct.unpack_from("<3f", raw, MACHINE_AT["centre"]))
            radius, = struct.unpack_from("<f", raw, MACHINE_AT["radius"])
            if THING_LEAST <= radius <= THING_MOST and abs(centre[2] - u[2]) <= radius + 0.5 and \
                    across(centre, u, goal) <= radius + THING_ROUND and flat(centre, u) > 0.05:
                got.append((kind, idx, centre, radius))
        return sorted(got, key=lambda x: flat(x[2], u) - x[3])

    def stands_there(self, u, goal):
        """What stands between the unit at U and GOAL when a push gained
        nothing, in words: the units first, then the things."""
        got = ["%s %.2f away, %+.2f high, body %.2f, shield %.2f" % (
            ("a vehicle" if o["kind"] == 1 else "one of its own" if o["peace"] else "an enemy") +
            (" that rides" if o.get("rides") else ""), o["distance"], o["height"], o["body"], o["shield"])
            for o in self.others if o["distance"] <= STANDS_NEAR and abs(o["height"]) <= STANDS_HIGH and
            across(o["at"], u, goal) <= STANDS_ACROSS]
        return "; ".join(got[:3] + ["object %d of type %d" % (idx, kind) for kind, idx, _, _ in self.things_on(u, goal)[:3]])

    def door_ahead(self, u, goal):
        """The shut door across the straight walk from U to GOAL:
         the nearest one read whose middle lies within DOOR_ACROSS of
        it and ahead of the unit, or None."""
        dx, dy = goal[0] - u[0], goal[1] - u[1]
        n, got = math.hypot(dx, dy), []
        for d in self.doors_near.values():
            if n < 0.01 or d["state"] not in ("shut", "shutting") or abs(d["centre"][2] - u[2]) > DOOR_HIGH:
                continue
            t = ((d["centre"][0] - u[0]) * dx + (d["centre"][1] - u[1]) * dy) / n
            if 0.0 < t <= n + DOOR_ACROSS and flat(d["centre"], [
                    u[j] + min(t, n) / n * (goal[j] - u[j]) for j in range(2)]) <= DOOR_ACROSS:
                got.append((t, d["index"]))
        return self.doors_near[min(got)[1]] if got else None

    def stay_step(self, view, pad, now, second, r):
        """Whether the unit stays back on its way: the way
        file's "stay" line names a place of the way to a volume, and a door
        across one of its legs from there on is shut. The unit goes no
        further than that place, STAY_MOST seconds at most, and from there
        fights what comes (from the whole range, as in a stand, but it goes
        after none: past the place lay a lift that took a unit off
        its way in the middle of a fight). The door before
        volume 21 opens for a group of six that comes out of it, and shuts
        again; units that stood at it, and pushed at it, had them within
        1.3 at once (10 of 12 lives in that room were lost so)."""
        k = self.kept
        rule = (self.ways.get("stays") or {}).get(k["volume"]) if self.ways and not self.ways_off else None
        if rule is None or k.get("planned") or k.get("stayed"):
            return False
        places, u = k["places"], r["unit centre"]
        if k.get("stay at") is None:
            place = frame_to_world(self.frame, rule)
            # (a way that goes past it twice, to a switch and back: the last time)
            k["stay at"] = min(range(len(places)), key=lambda j: (round(math.dist(places[j], place), 1), -j))
        at = k["stay at"]
        shut = [idx for idx, c in self.door_places.items() if self.door_states.get(idx) in ("shut", "shutting") and any(
            abs(c[2] - q[2]) <= DOOR_HIGH and across(c, p, q) <= DOOR_ACROSS
            for p, q in zip(places[at:], places[at + 1:]))]
        if k["at"] <= at:
            return False
        if not shut or (k.get("staying") is not None and second - k["staying"] > STAY_MOST):
            if k.get("staying") is not None:
                k["note"]["stayed"][-1][1] = round(second, 1)
                self._row(second, "on from place %d of the way: %s" % (
                    at + 1, "no shut door lies across it" if not shut else "stood %g s" % STAY_MOST), r)
                self.end_hunt("the way goes on", second)
                k["stayed"] = bool(shut)
                k["staying"], k["at"], k["fails"], k["stuck"] = None, at + 1, 0, 0
            return False
        if k.get("staying") is None:
            k["staying"] = second
            k["note"].setdefault("stayed", []).append([round(second, 1), None])
            self._row(second, "a shut door (object %d) lies across the way: the unit stays at place %d of it" % (
                shut[0], at + 1), r)
        k["fails"] = k["stuck"] = 0
        if self.hunt is None:
            self.hunt = {"since": second, "at": list(places[at]), "index": None, "blocked": 0, "was": None, "note": None}
        if flat(u, places[at]) > 2.0 * WAY_AT:
            k["at"] = at
            return False
        # the view kept on the door
        self.turn_view(view, pad, now, second, r, self.door_places[shut[0]], "staying back", "the shut door")
        return True

    def door_wait(self, u, goal, second, r):
        """Whether the unit is to stand on its way: beside a
        shut door across it, DOOR_WAIT seconds at most for each door.
        The pushes that failed at one do not count against the way."""
        k, d = self.kept, self.door_ahead(u, goal)
        k.pop("door wait", None)
        if d is None:
            return False
        waits = k.setdefault("doors", {})
        w = waits.get(d["index"])
        if w is None:
            w = waits[d["index"]] = {"from": second, "stood": None}
            self._row(second, "a shut door (object %d) %.2f ahead on the way, the unit at its %s, %d others in its "
                              "radius of %.2f" % (d["index"], d["away"], "front" if d["front"] else "back",
                                                  d["others"], d["radius"]), r)
            k["note"].setdefault("doors", []).append([d["index"], round(second, 1), None])
        if second - w["from"] > DOOR_WAIT:
            return False
        k["fails"] = k["stuck"] = 0
        k["note"]["doors"][-1][2] = round(second - w["from"], 1)
        at = self.door_kept
        self.door_kept = {"index": d["index"], "from": at["from"] if at is not None and at["index"] == d["index"] and
                          second - at["last"] <= DOOR_KEPT_MOST else second, "last": second, "others": d["others"]}
        if d["away"] > min(DOOR_BESIDE, 0.7 * max(d["radius"], 0.5)):
            return False
        k["door wait"] = True
        return True

    def frame_turn(self, vector):
        """The way VECTOR points, in degrees to the left of the start
        frame's forward (of the world's, with no frame)."""
        turned = math.degrees(math.atan2(vector[1], vector[0]))
        return round(turned if self.frame is None else off(math.degrees(self.frame[1]), turned), 0)

    def read_arms(self, me, second):
        """The weapons the unit at ME holds (above): {"slot":
        the slot in hand, "held": [{"slot", "index", "loaded", "spare"}]};
        None when they cannot be read. A row for the report each time the
        rounds in all have gone up or fallen to none, or a weapon has
        changed."""
        w = self.watcher
        raw, handles = w.read_at(me + UNIT_WEAPON_SLOT, 2), w.read_at(me + UNIT_WEAPONS, 16)
        before, self.arms = self.arms, None
        if raw is None or handles is None:
            return
        held = []
        for k, h in enumerate(struct.unpack("<4i", handles)):
            obj = w.object_address(h) if h != -1 else None
            rounds = w.read_at(obj + WEAPON_ROUNDS, 4) if obj else None
            if rounds is None:
                continue
            self.weapon_at[h & 0xffff] = obj
            spare, loaded = struct.unpack("<2h", rounds)
            if spare + loaded == 0:
                loaded = 0 if weapon_kind(w, obj) in self.mute else weapon_charge(w, obj) or 0
                if loaded and k == struct.unpack("<2b", raw)[0] and self.fires_not(h & 0xffff, loaded, second):
                    self.mute.add(weapon_kind(w, obj))
                    self._row(second, "the weapon in hand has fired nothing in %g s of the trigger: a blade or the like, no "
                                      "weapon to this player" % MUTE_AFTER, None)
                    loaded = 0
            if spare + loaded > 0:
                self.with_rounds.add(h & 0xffff)
            self.most_loaded[h & 0xffff] = max(self.most_loaded.get(h & 0xffff, 0), loaded)
            held.append({"slot": k, "index": h & 0xffff, "loaded": loaded, "spare": spare, "kind": weapon_kind(w, obj)})
            kind = held[-1]["kind"]
            if kind is not None and self.triggers.get(kind) is None:
                self.triggers[kind] = weapon_trigger(w, obj)
        self.arms = {"slot": struct.unpack("<2b", raw)[0], "held": held}
        counts = w.read_at(me + UNIT_GRENADES, 2)
        self.grenades = None if counts is None else sum(max(0, n) for n in struct.unpack("<2b", counts))
        total = lambda a: sum(x["loaded"] + x["spare"] for x in a["held"])
        if before is None or total(self.arms) > total(before) or (total(self.arms) == 0) != (total(before) == 0) or \
                [x["index"] for x in before["held"]] != [x["index"] for x in held] or \
                before["slot"] != self.arms["slot"]:
            if len(self.arms_rows) < 200:
                self.arms_rows.append([round(second, 1), self.arms["slot"],
                                       [[x["index"], x["loaded"], x["spare"]] for x in held]])

    def fires_not(self, index, charge, second):
        """Whether the weapon INDEX in hand, one with a charge, has had the trigger held for MUTE_AFTER seconds of reads with
        its CHARGE the same. (One such was a blade, which strikes from near and fires nothing: a unit held its trigger at
        enemies 4 away, twice until it was dead, with a whole rifle on its back.)"""
        t, f = self.tried, self.fight
        reads = f["note"].get("aim", [0, 0, 0])[2] if f is not None and not self.hot() else None
        if t is None or t["index"] != index or t["charge"] != charge or reads is None or t["fight"] is not f:
            self.tried = {"index": index, "charge": charge, "from": second, "fight": f, "reads": reads or 0}
            return False
        return second - t["from"] >= MUTE_AFTER and reads - t["reads"] >= MUTE_READS

    def empty(self, weapon):
        """Whether a held weapon (read_arms) has nothing left to fire."""
        if weapon["index"] in self.with_rounds:
            return weapon["loaded"] + weapon["spare"] <= 0
        return self.dry_by.get(weapon["index"], 0) >= LEVEL_ARMS_DRY

    def hot(self):
        """Whether the weapon in hand has to cool before the trigger is held
        again (HEAT_STOP): its heat, as it is now, against its most."""
        hand, w = self.in_hand(), self.watcher
        obj = self.weapon_at.get(hand["index"]) if hand is not None else None
        if obj is None:
            return False
        idx = hand["index"]
        if idx not in self.heat_most:
            definition = w.record("!", hand["kind"]) if hasattr(w, "record") and hand.get("kind") is not None else None
            most = w.read_at(definition + DEFINITION_HEAT, 4) if definition else None
            self.heat_most[idx] = struct.unpack("<f", most)[0] if most else 0.0
        heat, state = w.read_at(obj + WEAPON_HEAT, 4), w.read_at(obj + WEAPON_STATE, 2)
        if not self.heat_most[idx] > 0.0 or heat is None or state is None:
            return False
        part = struct.unpack("<f", heat)[0] / self.heat_most[idx]
        if part >= HEAT_STOP or struct.unpack("<H", state)[0] & WEAPON_SHUT:
            self.cools.add(idx)
        elif part <= HEAT_GO:
            self.cools.discard(idx)
        return idx in self.cools

    def in_hand(self):
        """The held weapon in the unit's hand, or None."""
        return next((x for x in (self.arms or {"held": ()})["held"] if x["slot"] == self.arms["slot"]), None)

    def live_row(self, path):
        """The reader of each row for a file at PATH that can be read while
        the run goes: the run second, the unit's body and
        shield, each weapon's rounds loaded and to spare, the one in hand
        starred, and the row's words."""
        def write(row):
            v, a = self.vital or {}, self.arms or {"held": (), "slot": None}
            with open(path, "a") as f:
                f.write("%.1f\t%s\t%s\t%s\n" % (row["run second"], "-" if v.get("body") is None else "%.2f/%.2f" % (
                    v["body"], v["shield"]), " ".join("%s%d+%d" % ("*" if x["slot"] == a["slot"] else "", x["loaded"],
                                                                  x["spare"]) for x in a["held"]) or "-", row["what"]))
        return write

    def unarmed(self):
        """Whether the weapons were read and every one of them is empty."""
        return self.arms is not None and all(self.empty(x) for x in self.arms["held"])

    def pulls(self, weapon):
        """Whether a held weapon is fired pull by pull: by its trigger's kind (TRIGGER_HELD), or, where that is not read,
        by its magazine (LEVEL_PULL_ROUNDS)."""
        behavior = self.triggers.get(weapon.get("kind")) if weapon is not None else None
        if behavior is not None:
            return behavior != TRIGGER_HELD
        return weapon is not None and weapon["index"] in self.with_rounds and \
            0 < self.most_loaded.get(weapon["index"], 0) <= LEVEL_PULL_ROUNDS

    def _push(self, view, pad, now, second, r, kind, steps, note, notes=1, hold=False, go=False, **extra):
        """A push (DeviceAnswer._push); HOLD: the trigger is held through it
        and on until the next push says otherwise, GO: so is the move
        stick, as its steps left it. Any other push lets both go first."""
        steps, note = self.past_holes(r, steps, note, extra.get("reads"))
        first = self.untrack()
        if hold != self.trigger_on:
            first.append(("down", ["right-trigger", "1"]) if hold else ("up", ["right-trigger"]))
        if self.left_on and not (steps and steps[0][0] == "stick" and steps[0][1][0] == "left"):
            first.append(("stick", ["left", "0", "0"]))
        self.trigger_on, self.left_on = hold, go
        VolumeAnswer._push(self, view, pad, now, second, r, kind, first + list(steps), note, notes=notes, **extra)

    def past_holes(self, r, steps, note, reads):
        """STEPS and their NOTE, the move stick turned when its push would lead the unit into one of the way file's holes: by
        the hole's rim, on the side the push is nearer to. The pushes of a fight, a retreat or a fetch go straight, and
        nothing else tells them of a hole."""
        import math
        holes = (self.ways.get("holes") or ()) if self.ways and not self.ways_off and self.frame is not None else ()
        u = r.get("unit centre") if r and holes else None
        if u is None or not steps or steps[0][0] != "stick" or len(steps[0]) > 2 or steps[0][1][0] != "left":
            return steps, note
        x, y = float(steps[0][1][1]), float(steps[0][1][2])
        push = math.hypot(x, y)
        if push < 0.1:
            return steps, note
        yaw = angles(r["direction"])[1]
        go = was = yaw + math.degrees(math.atan2(-x, y))
        far = max(self.rate_best, self.walk_rate, 0.01) * (reads or LEVEL_SEARCH_READS) + HOLE_COAST
        for hole in holes:
            h, rim = frame_to_world(self.frame, hole[:3]), hole[3]
            away = flat(u, h)
            if abs(u[2] - h[2]) > HOLE_HIGH or away - rim > far:
                continue
            at = bearing(u, h)
            side, need = off(go, at), 90.0 if away <= rim else math.degrees(math.asin(rim / away))
            if abs(side) < need:
                go = at - math.copysign(need, side)
        if go == was:
            return steps, note
        want = math.radians(off(yaw, go))
        self.holes_passed += 1
        return [("stick", ["left", "%.2f" % (-math.sin(want) * push), "%.2f" % (math.cos(want) * push)])] + list(steps[1:]), \
            "%s, turned %.0f degrees past a hole" % (note, abs(off(was, go)))

    def untrack(self):
        """The steps that end the aim by the look rule: its waiting lines
        dropped, the trigger up and the look stick let go."""
        if not self.tracked:
            return []
        self.tracked, self.trigger_on = False, False
        return [("drop", []), ("up", ["right-trigger"]), ("stick", ["right", "0", "0"])]

    def look_rule(self, second, pad):
        """The game's look rule by its settings as read now; None where they
        are not read, or the pad cannot drop a waiting step."""
        if not LEVEL_LOOK_RULE or not getattr(pad, "drops", False):
            return None
        if self.rule_at is None or second - self.rule_at >= LOOK_RULE_KEPT:
            self.rule_at, self.rule = second, LookRule.read(self.watch_value)
        return self.rule

    def may_throw(self, o, foes, note, second, aimed):
        """Whether a grenade may go at the enemy O of the enemies FOES;
         not while the fire by the look rule does more (AIMED)."""
        return not aimed and (LEVEL_THROW_NEAR if self.deck is None else DECK_THROW) <= o["distance"] <= LEVEL_THROW_FAR and note.get("throws", 0) < LEVEL_THROWS and \
            self.grenades != 0 and (self.threw_at is None or second - self.threw_at >= LEVEL_THROW_EVERY) and (
                o["shield"] >= LEVEL_FIGHT_SHIELD or any(b is not o and distance(b["at"], o["at"]) <= LEVEL_THROW_CROWD
                                                         for b in foes)) and \
            not any(b["peace"] and distance(b["at"], o["at"]) <= LEVEL_THROW_ALLY for b in self.others)

    def look_now(self):
        """Where the player looks now, as angles() gives a direction, from the
        control record; None when it is not read or is no such thing."""
        import math
        v = self.watch_value(LOOK_FACING)
        if not isinstance(v, (list, tuple)) or len(v) != 2 or not (abs(v[0]) < 10.0 and abs(v[1]) < 1.6):
            return None
        return math.degrees(v[1]), off(0.0, math.degrees(v[0]))

    def track_step(self, view, pad, now, second, r, o, pulls, armed, fire, leave):
        """One read's aim at the enemy O by the look rule: the
        push made again on both axes, the trigger's next steps (ARMED: there
        is something to fire and no blow to give), and the move stick by
        LEAVE (degrees left of the view) from one to keep away from."""
        import math
        f, rule = self.fight, self.rule
        made = getattr(pad, "made_lines", {})
        p, (pitch, yaw), seen = r["point"], angles(r["direction"]), now - max(0.0, second - r["second"])
        own = self.look_now()
        if own is not None:
            # (the camera's direction can be as old as the last frame drawn: with it a big turn swings past for good)
            (pitch, yaw), seen = own, now
        frame = min(0.4, max(view.frame_time, 1.0 / 30.0))
        t = f.get("aim")
        if t is not None and (now - t["at"] > 3.0 or not self.tracked):
            t = None
        # the enemy's own speed, from its last places
        last, speed, at = f.get("seen at"), f.get("speed", (0.0, 0.0, 0.0)), self.vital_at
        if last is None or last[0] != o["index"]:
            speed, f["seen at"] = (0.0, 0.0, 0.0), (o["index"], at, o["at"])
        elif at > last[1]:
            step = [(a - b) / (at - last[1]) for a, b in zip(o["at"], last[2])]
            if at - last[1] <= 1.0 and max(abs(x) for x in step) < 8.0:
                speed = tuple(0.5 * a + 0.5 * b for a, b in zip(speed, step))
            f["seen at"] = (o["index"], at, o["at"])
        f["speed"] = speed

        def off_by(q):
            away = max(flat(p, q), 0.3)
            return off(yaw, bearing(p, q)), math.degrees(math.atan2(q[2] - p[2], away)) - pitch
        side, up = off_by(o["at"])
        held = self.watch_value(LOOK_AT_NOW)
        held = [min(5.0, max(0.0, h)) if h == h else 0.0 for h in held] if held else [0.0, 0.0]
        slow, more = list(f.get("slow") or (rule.near, rule.near)), [0.0, 0.0]
        lag = self.look_lag
        if t is not None:
            begun, ended = (made.get(n) for n in t["lines"])
            if begun is not None and not t.get("told"):
                t["told"] = True
                lag = self.look_lag = 0.9 * lag + 0.1 * min(0.5, max(0.0, begun[0] - t["at"]))
            begins = (begun[0] if begun is not None else t["at"] + lag) + frame
            ends = ended[0] + frame if ended is not None else begins + t["long"]
            left, ran = min(ends, now + lag + frame) - max(begins, seen), min(seen, ends) - begins
            for k, went in enumerate((off(t["view"][0], yaw), pitch - t["view"][1])):
                v = t["v"][k]
                if not v:
                    continue
                way = 1.0 if v > 0.0 else -1.0
                if ran > 0.0 and t["near"]:
                    # (how much the aim help slows the view near an enemy, from what the pushes there did)
                    due = rule.turn(k, abs(v), ran, t["held"][k])
                    if due >= 1.5:
                        slow[k] = min(1.1, max(0.3, 0.85 * slow[k] + 0.15 * way * (went - t["more"][k]) / due))
                if left > 0.0:
                    more[k] = way * rule.turn(k, abs(v), left, held[k]) * (slow[k] if t["near"] else 1.0)
        f["slow"], long = slow, LOOK_LEAST
        away = max(flat(p, o["at"]), 0.2)
        for _ in range(2):
            # (where it will be as the push ends; nearer than 1.5 a step of it is a sixth of a turn)
            ahead = min(0.5, lag + frame + long) * min(1.0, away / 1.5)
            x, y = off_by([a + ahead * v for a, v in zip(o["at"], speed)])
            x, y = off(0.0, x - more[0]), y - more[1]
            near = max(abs(x), abs(y)) <= LOOK_CONE
            v, long = rule.push(*([(1.0 if e > 0.0 else -1.0) * (max(0.0, abs(e) - LOOK_CONE) + min(abs(e), LOOK_CONE) / slow[k])
                                   for k, e in enumerate((x, y))] + [LOOK_LEAST, held]))
        on = abs(side) <= math.degrees(math.atan2(LOOK_WIDE, away)) + LOOK_OVER and \
            abs(up) <= math.degrees(math.atan2(LOOK_HIGH, away)) + LOOK_OVER
        begin = 0.0 if on else long if long <= LOOK_SOON else None
        firing = armed and begin is not None and not self.hot()
        if firing and f["fired"] is None:
            fire(0.0, sure=on)              # (judged a second later: one burst of the counts)
        # the lines: each with its seconds from now
        a, b = rule.stick(v[0], v[1])
        a, b = -a * self.turn_sign, b * (-1 if view.inverted else 1) * self.pitch_sign
        lines = [(0.0, 2, "stick", ["right", "%.3f" % a, "%.3f" % b]), (long, 3, "stick", ["right", "0", "0"])]
        if leave is not None:
            c = math.radians(leave + 180.0)
            lines.append((0.0, 1, "stick", ["left", "%.2f" % -math.sin(c), "%.2f" % math.cos(c)]))
            self.left_on = True
        elif self.left_on:
            lines.append((0.0, 1, "stick", ["left", "0", "0"]))
            self.left_on = False
        down, high = ("down", ["right-trigger", "1"]), ("up", ["right-trigger"])
        if not firing:
            f.pop("tap", None)
            f.pop("held from", None)
            lines.append((0.0, 0) + high)
        elif pulls:
            # (a pull goes on over the drop: the next one's time is kept)
            every, on_for = (LEVEL_PULL_QUICK if f.get("quick") else LEVEL_PULL_EVERY) / 30.0, LEVEL_PULL_TICKS / 30.0
            tap = f.get("tap")
            if tap is None or not -3.0 * every <= tap - now <= every:
                tap = now + begin
            while tap + every <= now:
                tap += every
            f["tap"] = tap
            for k in range(3):
                at = tap + k * every - now
                if at + on_for > 0.0:
                    lines += [(max(0.0, at), 0) + down, (at + on_for, 0) + high]
            if not any(q[0] <= 0.0 and q[2] == "down" for q in lines):
                lines.append((0.0, -1) + high)
        elif begin == 0.0 and f.get("held from") is not None and now - f["held from"] >= LOOK_LET_GO:
            f.pop("held from")
            lines.append((0.0, 0) + high)
        else:
            f.setdefault("held from", now + begin)
            lines.append((begin, 0) + down)
        lines.sort(key=lambda q: (q[0], q[1]))
        steps, at = [("drop", [])], 0.0
        for when, _, action, words in lines:
            steps.append((action, words) if when <= at else (action, words, "+%.3f" % (when - at)))
            at = max(at, when)
        got = view._step(pad, now, steps, "the level: the fight, the view on an enemy")
        looks = [n for n, q in zip(got, steps) if q[0] == "stick" and q[1][0] == "right"]
        self.tracked = self.trigger_on = True
        f["aim"] = {"at": now, "v": v, "long": long, "view": (yaw, pitch), "more": more, "held": held, "near": near,
                    "lines": tuple(looks)}
        note = f["note"]
        n = note.setdefault("aim", [0, 0, 0])
        for k, one in enumerate((1, 1 if on else 0, 1 if firing else 0)):
            n[k] += one
            self.tracks[k] += one
        if t is not None:
            self.tracks[3] += min(1.0, now - t["at"])
        if second - f.get("aim told", -1e9) >= LOOK_TOLD:
            f["aim told"] = second
            self._row(second, "the fight, the view kept on an enemy %.2f away (body %.2f, shield %.2f; %.1f and %.1f degrees "
                              "off; on it at %d of %d reads)%s" % (o["distance"], o["body"], o["shield"], side, up, n[1], n[0],
                                                                 ", backing away" if leave is not None else ""), r)
        return True

    def let_go(self, view, pad, now, why):
        """The trigger and the move stick a fight's last push left on."""
        steps = self.untrack() + ([("up", ["right-trigger"])] if self.trigger_on else []) + (
            [("stick", ["left", "0", "0"])] if self.left_on else [])
        self.trigger_on, self.left_on = False, False
        if steps:
            view._step(pad, now, steps, "the level: %s, the trigger and the stick let go" % why)

    def load_step(self, view, pad, now, second, r, part=LEVEL_LOAD_PART):
        """One push that loads a weapon the unit holds, or takes it in hand
        for that (above): True while it does so. PART: one with
        less than this part of its most loaded is."""
        a, v = self.arms, self.vital
        # (on a way that is run too when neither weapon has a round loaded)
        if not self.fight_on or a is None or v is None or not a["held"] or self.fight is not None or \
                (self.running() and not (self.kept or {}).get("resting") and any(x["loaded"] > 0 for x in a["held"])) or \
                not (self.hops or self.resumed or self.passed or self.stand_for is not None) or \
                (self.retreat is not None and self.retreat["stand"] is None) or \
                (self.hit_at is not None and second - self.hit_at < LEVEL_LOAD_QUIET) or \
                any(o["distance"] <= LEVEL_FIGHT_NEAR and self.in_sight(o) for o in self.enemies()):
            return False
        short = []
        for x in a["held"]:
            n = self.loads.get(x["index"])
            if n is not None and (x["loaded"] > n["loaded"] or second >= n["until"] > 0.0):
                self.loaded += 1 if x["loaded"] > n["loaded"] else 0
                n = self.loads.pop(x["index"], None) and None
            if x["spare"] > 0 and x["loaded"] < max(1, part * self.most_loaded.get(x["index"], 1)) and \
                    not (n is not None and n["until"] > 0.0):
                short.append(x)
        if not short:
            return False
        hand = self.in_hand()
        x = hand if hand in short else short[0]
        if x is not hand:
            if self.swapped_at is not None and second - self.swapped_at < LEVEL_ARMS_SWAP:
                return False
            self.swapped_at = second
            self.swaps += 1
            self._push(view, pad, now, second, r, "swap", [("press", ["y-button", "4t"]),
                                                           ("stick", ["right", "0", "0"], "+20t")],
                       "the level: the other weapon in hand, to load it (%d rounds loaded, %d to spare)" % (
                           x["loaded"], x["spare"]))
            return True
        n = self.loads.setdefault(x["index"], {"tries": 0, "loaded": x["loaded"], "until": 0.0})
        n["tries"] += 1
        if n["tries"] > LEVEL_LOADS:
            n["until"] = second + LEVEL_LOAD_AGAIN
            return False
        self._push(view, pad, now, second, r, "load", [("press", ["x-button", "3t"]),
                                                       ("stick", ["right", "0", "0"], "+%dt" % LEVEL_LOAD_TICKS)],
                   "the level: the weapon in hand loaded (%d rounds in it, %d to spare)" % (x["loaded"], x["spare"]))
        return True

    def cover_near(self, u):
        """The way file's cover line whose box holds the unit at U, or None."""
        if not self.ways or self.ways_off or self.frame is None:
            return None
        q = world_to_frame(self.frame, u)
        for c in self.ways.get("covers") or ():
            b, z = c["box"], c["places"][0][2]
            low, high = b[4:6] if len(b) > 4 else (z - COVER_HIGH, z + COVER_HIGH)
            if b[0] <= q[0] <= b[1] and b[2] <= q[1] <= b[3] and low <= q[2] <= high:
                return c
        return None

    def pushes_most(self, walk, left):
        """The pushes at the place WALK (a retreat, or the way out after
        it) goes to now before it is passed over: LEVEL_RETREAT_PUSHES
        more than its distance LEFT at the first of them takes (
        the places out of sight lie up to 2.5 apart, the track's 0.5)."""
        if walk["tries"] == 0:
            walk["most"] = LEVEL_RETREAT_PUSHES + int(left / (LEVEL_SEARCH_READS * max(
                self.rate_best, self.walk_rate, 0.01)))
            walk["held"], walk["left"] = 0, left
        elif walk["tries"] != walk.get("told"):
            # (a push that brought it no nearer: two of them, and the place is left)
            walk["held"], walk["left"] = walk["held"] + 1 if left > walk["left"] - LEVEL_HUNT_MOVED else 0, left
        walk["told"] = walk["tries"]
        return walk["tries"] if walk["held"] >= LEVEL_RETREAT_PUSHES else walk["most"]

    def sally_step(self, view, pad, now, second, r):
        """One push of the way out from a place out of sight, after a
        retreat to it in a stand: True while it walks."""
        import math
        s, u = self.sally, r.get("unit centre")
        if s is None or u is None:
            return False
        while s["at"] < len(s["places"]) and (
                s["tries"] >= self.pushes_most(s, flat(u, s["places"][s["at"]])) or
                flat(u, s["places"][s["at"]]) <= WAY_AT + 0.15):
            s["at"], s["tries"] = s["at"] + 1, 0
        if s["at"] >= len(s["places"]):
            self.sally = None
            if self.hunt is not None:
                self.hunt["since"] = min(self.hunt["since"], second - LEVEL_HUNT_AFTER)
            return False
        goal = s["places"][s["at"]]
        left = flat(u, goal)
        reads = max(2, min(LEVEL_SEARCH_READS, int(round(left / max(self.rate_best, self.walk_rate, 0.01)))))
        want = math.radians(off(angles(r["direction"])[1], bearing(u, goal)))
        s["tries"] += 1
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                    ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: out from the place out of sight, place %d of %d (%d reads, %.2f to it)" % (
                       s["at"] + 1, len(s["places"]), reads, left), reads=reads, retreat=s)
        return True

    def running(self):
        """Whether the unit is on a way it runs (a way file's run line);
        not while it is off it for its shield (one run's unit stood
        in the place out of sight and fired at nobody until it was dead)."""
        k = self.kept
        return k is not None and self.retreat is None and k["at"] < len(k["runs"]) and \
            bool(k["runs"][k["at"]] or self.hasty())

    def hasty(self):
        """Whether the unit on its way to a volume has no round left: it goes
        on past the enemies then (one run's gave 20 blows for one
        enemy down with its shield gone, and was lost there)."""
        k = self.kept
        return k is not None and k["volume"] is not None and self.unarmed()

    def dashing(self, second):
        """Whether the move stick is held over between two pushes of a dash."""
        return self.left_on and self.dash_at is not None and second - self.dash_at <= DASH_HOLD and self.running()

    def arm_step(self, view, pad, now, second, r):
        """One push toward a weapon with rounds that lies near, or the
        action button held over it (above), once the unit has
        next to none: True while it does so."""
        import math
        w, v, u = self.watcher, self.vital, r.get("unit centre")
        a, mine = self.arm, [x["index"] for x in self.arms["held"]] if self.arms is not None else []
        if a is not None and a["index"] in mine:
            a["note"]["taken"] = round(second, 1)
            self._row(second, "the weapon is taken: %s rounds" % next(
                x["loaded"] + x["spare"] for x in self.arms["held"] if x["index"] == a["index"]), r)
            a = self.arm = None
        if not self.fight_on or self.arms is None or not self.arms["held"] or u is None or v is None or \
                not (self.hops or self.resumed or self.passed) or \
                self.retreat is not None or self.going_back(second) or (
                    # (a planned way to one weapon is walked to its end. A push at another one that lay near
                    # came between every two of its pushes, and the unit stood between the two)
                    self.fetch is not None and self.fetch.get("walk")) or (
                    # (on a way that is run only with nobody near)
                    self.running() and self.kept["runs"][self.kept["at"]] and any(
                        o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o) for o in self.enemies())) or \
                any(x["index"] not in self.with_rounds and not self.empty(x) for x in self.arms["held"]) or (
                    sum(x["loaded"] + x["spare"] for x in self.arms["held"]) > LEVEL_ARMS_FEW and
                    min(x["loaded"] + x["spare"] for x in self.arms["held"]) > LEVEL_ARMS_LEAST):
            self.arm = None
            return False
        lying, least = [], min(self.arms["held"], key=lambda x: x["loaded"] + x["spare"])
        for idx, kind, obj in w.objects(OBJECT_WEAPON_TYPES):
            raw, at = w.read_at(obj + WEAPON_ROUNDS, 4), w.read_at(obj + UNIT_CENTRE, 12)
            if raw is None or at is None or not lies_free(w, obj) or idx in mine or \
                    self.arms_left.get(idx, 0.0) > second:
                continue
            at, rounds = struct.unpack("<3f", at), sum(struct.unpack("<2h", raw))
            if rounds == 0:
                rounds = self.charge_of(obj) or 0
            if rounds > least["loaded"] + least["spare"] + LEVEL_ARMS_MORE and flat(u, at) <= LEVEL_ARMS_FAR and \
                    abs(at[2] - u[2]) <= WAY_HIGH and not self.barred(idx, obj, rounds):
                lying.append((flat(u, at), idx, at, rounds))
        if not lying:
            self.arm = None
            return False
        kept = [x for x in lying if a is not None and x[1] == a["index"]]
        away, idx, at, rounds = kept[0] if kept else min(lying)
        if a is None or a["index"] != idx:
            # (its pushes go on from the last time it was gone for)
            note = {"run second": round(second, 1), "away": round(away, 2), "rounds": rounds,
                    "pushes": self.arms_pushed.get(idx, 0), "holds": 0, "taken": None}
            if len(self.takes) < 60:
                self.takes.append(note)
            a = self.arm = {"index": idx, "note": note}
            self._row(second, "%d rounds left: to a weapon with %d that lies %.2f away" % (
                sum(x["loaded"] + x["spare"] for x in self.arms["held"]), rounds, away), r)
        note = a["note"]
        # (a wall stands before one that no push brings nearer)
        if a.get("best") is None or away < a["best"] - 0.1:
            a["best"], a["vain"] = away, 0
        if note["pushes"] >= LEVEL_ARMS_PUSHES or note["holds"] >= LEVEL_ARMS_TRIES or a["vain"] >= LEVEL_ARMS_VAIN:
            self.arms_left[idx] = second + 300.0
            self.arms_pushed.pop(idx, None)
            self.arm = None
            return False
        if away <= LEVEL_ARMS_AT:
            hand = self.in_hand()
            if hand is not None and hand is not least and (
                    self.swapped_at is None or second - self.swapped_at >= LEVEL_ARMS_SWAP):
                # (the weapon in hand is the one given up: the one with least first)
                self.swapped_at = second
                self.swaps += 1
                self._push(view, pad, now, second, r, "swap", [("press", ["y-button", "4t"]),
                                                               ("stick", ["right", "0", "0"], "+20t")],
                           "the level: the other weapon in hand, to give it up (%d rounds)" % (
                               least["loaded"] + least["spare"]))
                return True
            note["holds"] += 1
            self._push(view, pad, now, second, r, "take", [("press", ["x-button", "%dr" % LEVEL_ARMS_HOLD])],
                       "the level: the weapon taken up (the action button, %d reads)" % LEVEL_ARMS_HOLD, notes=2)
            return True
        rate = max(self.rate_best, self.walk_rate, 0.01)
        reads = max(1, min(LEVEL_SEARCH_READS, int(round(away / rate))))
        want = math.radians(off(angles(r["direction"])[1], bearing(u, at)))
        note["pushes"] += 1
        a["vain"] += 1
        self.arms_pushed[idx] = note["pushes"]
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                    ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: to a weapon that lies %.2f away (%d reads)" % (away, reads), reads=reads, retreat=a)
        return True

    def barred(self, idx, obj, rounds):
        """Whether the weapon that lies free is no player's (weapon_barred):
        counted for the report, with the rounds it was first read with."""
        if weapon_kind(self.watcher, obj) in self.mute:
            return True
        if not weapon_barred(self.watcher, obj):
            return False
        self.arms_barred.setdefault(idx, rounds)
        return True

    def charge_of(self, obj):
        """The charge of a weapon that lies free, as rounds (weapon_charge);
        None too for one of a kind the unit has beside the weapon it would
        give up (WEAPON_DEFINITION_LIKE, above): the game changes it for that
        one alone, and a charge is not passed on as rounds are."""
        left = weapon_charge(self.watcher, obj)
        held = (self.arms or {"held": ()})["held"]
        if not left or len(held) < 2:
            return left
        least, kinds = min(held, key=lambda x: x["loaded"] + x["spare"]), weapon_kinds(self.watcher, obj)
        return None if any(x is not least and x.get("kind") in kinds for x in held) else left

    def lying_arms(self, u, mine):
        """The weapons that lie about with rounds, none of the unit's own:
        [(distance, index, place, rounds)], the nearest first."""
        got, w = [], self.watcher
        for idx, kind, obj in w.objects(OBJECT_WEAPON_TYPES):
            raw, at = w.read_at(obj + WEAPON_ROUNDS, 4), w.read_at(obj + UNIT_CENTRE, 12)
            if raw is None or at is None or not lies_free(w, obj) or idx in mine:
                continue
            at, rounds = struct.unpack("<3f", at), sum(struct.unpack("<2h", raw))
            if rounds == 0:
                rounds = self.charge_of(obj) or 0
            if rounds > 0 and not self.barred(idx, obj, rounds):
                got.append((flat(u, at), idx, at, rounds))
        return sorted(got)

    def brimful(self, idx, held):
        """Whether the weapon IDX that lies about is of a kind held that has as many rounds as that kind can: it gives
        none then, and the game takes it for no other one either."""
        full = [x["kind"] for x in held if x.get("kind") is not None and
                x["loaded"] + x["spare"] >= self.brim.get(x["kind"], 1e9) - BRIM_NEAR]
        obj = next((o for i, _, o in self.watcher.objects(OBJECT_WEAPON_TYPES) if i == idx), None) if full else None
        return obj is not None and any(k in full for k in weapon_kinds(self.watcher, obj))

    def fetch_end(self, second, r, why):
        """The fetch is over: the way it broke off is taken up again, back
        by the places it was left by."""
        f, self.fetch = self.fetch, None
        f["note"]["ended"] = why
        self._row(second, "the fetch of a weapon ends: %s" % why, r)
        old = f.get("old")
        if old is None or old["volume"] is not None and (self.target is None or self.target[1] != old["volume"]):
            return                          # (none, or its wait has passed meanwhile)
        way = [[f["from"][0], f["from"][1], f["from"][2], "walk"]] + f["way"]
        done = min(len(way) - 1, f.get("came", 0))
        back = [list(q) for q in reversed(way[:done + 1])]
        at, n = old["at"], len(back)
        hows = old.get("hows") or ["walk"] * len(old["places"])
        file_from = old.get("file from", len(old["places"]) if old.get("planned") else 0)
        kept = dict(old, places=[q[:3] for q in back] + old["places"][at:], hows=[q[3] for q in back] + hows[at:],
                    runs=[False] * n + old["runs"][at:], at=0, fails=0, backs=0, planned=True)
        kept["file from"] = n + max(0, file_from - at)
        if old.get("rests"):
            kept["rests"] = set(j - at + n for j in old["rests"] if j >= at)
        for key in ("chain", "leapt", "tried at", "tries", "stuck", "aims", "leaps", "through"):
            kept.pop(key, None)
        self.kept = kept

    def fetch_step(self, view, pad, now, second, r):
        """A weapon with many more rounds fetched by a planned way (
        above): True while this has the unit."""
        import math
        u, f = r.get("unit centre"), self.fetch
        held = self.arms["held"] if self.arms is not None else []
        busy = self.retreat is not None or self.going_back(second)
        near = min([o["distance"] for o in self.enemies()] or [1e9])
        if f is not None and f.get("walk"):
            if any(x["index"] == f["index"] for x in held):
                f["note"]["taken"] = round(second, 1)
                self.kept = None
                self.fetch_end(second, r, "the weapon is taken")
                return False
            if busy:
                return False
            if self.kept is not None and self.kept is not f["walk"]:
                self.fetch = None           # (another way was begun meanwhile)
                return False
            if second - f["asked"] > FETCH_MOST:
                self.kept = None
                self.fetch_end(second, r, "the weapon was not come to in %g s" % FETCH_MOST)
                return False
            if self.kept is f["walk"]:
                f["came"] = max(f.get("came", 0), self.kept["at"])
                if self.follow_way(view, pad, now, second, r):
                    return True
                f["came"] = max(f["came"], min(f["walk"]["at"], len(f["way"])))
            total, away = sum(x["loaded"] + x["spare"] for x in held), flat(u, f["place"])
            if total >= f["note"]["had"] + 20:
                f["note"]["taken"] = round(second, 1)
                self.fetch_end(second, r, "its rounds are taken (%d now)" % total)
                return False
            if away > LEVEL_ARMS_AT and away <= WAY_JOIN and f.setdefault("pushes", 0) < LEVEL_ARMS_PUSHES:
                # the last steps straight at it
                f["pushes"] += 1
                reads = max(1, min(LEVEL_SEARCH_READS, int(round(away / max(self.rate_best, self.walk_rate, 0.01)))))
                want = math.radians(off(angles(r["direction"])[1], bearing(u, f["place"])))
                self.walks += 1
                self._push(view, pad, now, second, r, "walk",
                           [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                            ("stick", ["left", "0", "0"], "+%dr" % reads)],
                           "the level: the last steps to the weapon, %.2f away (%d reads)" % (away, reads), reads=reads)
                return True
            if f.setdefault("there", second) >= self.vital["second"] - 0.2 and second - f["there"] < 3.0:
                return True                 # (what the unit holds is read once more: its rounds may be taken already)
            lies = [x for x in self.lying_arms(u, ()) if x[1] == f["index"]]
            if away > 2.0 * LEVEL_ARMS_AT or f["tries"] >= LEVEL_ARMS_TRIES or not lies:
                if f["tries"] and lies:
                    # (one of a kind held that has all the rounds it can: none of that kind is worth a walk now)
                    self.brim.update((x["kind"], x["loaded"] + x["spare"]) for x in held if x.get("kind") in f.get("kinds", ()))
                self.fetch_end(second, r, "the weapon was %s" % (
                    "not taken" if f["tries"] else "gone" if not lies else "not come to (%.2f from it)" % away))
                return False
            # over it: the one with least in hand, then the action button
            least = min(held, key=lambda x: x["loaded"] + x["spare"]) if held else None
            hand = self.in_hand()
            if len(held) > 1 and hand is not None and hand is not least and not f.get("swapped"):
                f["swapped"] = True
                self.swapped_at = second
                self.swaps += 1
                self._push(view, pad, now, second, r, "swap", [("press", ["y-button", "4t"]),
                                                               ("stick", ["right", "0", "0"], "+20t")],
                           "the level: the other weapon in hand, to give it up (%d rounds)" % (
                               least["loaded"] + least["spare"]))
                return True
            f["tries"] += 1
            # (where the unit stood, and whether it has one of the kind, for a press that takes nothing)
            obj = next((o for i, _, o in self.watcher.objects(OBJECT_WEAPON_TYPES) if i == f["index"]), None)
            kinds, at = weapon_kinds(self.watcher, obj) if obj else [], lies[0][2]
            same, f["kinds"] = [x["slot"] for x in held if x.get("kind") in kinds], kinds
            f["note"].setdefault("presses", []).append({"run second": round(second, 1), "away": round(flat(u, at), 2),
                                                        "height": round(at[2] - u[2], 2), "slots of its kind": same})
            self._push(view, pad, now, second, r, "take", [("press", ["x-button", "%dr" % LEVEL_ARMS_HOLD])],
                       "the level: the weapon fetched is taken up (the action button, %d reads, %.2f from it and %.2f in "
                       "height%s)" % (LEVEL_ARMS_HOLD, flat(u, at), at[2] - u[2], ", of a kind held" if same else ""), notes=2)
            return True
        k = self.kept
        if self.planner is None or not self.fight_on or u is None or self.vital is None or not held or busy or \
                not (self.hops or self.resumed or self.passed) or self.search is not None or self.arm is not None or \
                sum(x["loaded"] + x["spare"] for x in held) > FETCH_UNDER or \
                (k is not None and ("through" in k or (k.get("hows") or ["walk"] * len(k["places"]))[
                    min(k["at"], len(k["places"]) - 1)] in WAY_HOPS)):
            self.fetch = None
            return False
        if f is None:
            least = min(x["loaded"] + x["spare"] for x in held)
            hurt = self.vital["max shield"] > 0.0 and self.vital["shield"] < LEVEL_SHIELD_FULL
            if near <= FETCH_CALM:
                # (enemies near that the fight, whose turn comes first, has none to begin with keep a unit with
                # a whole shield from the far ones only: units have stood with 18 and 48 rounds 0.4 from two rifles with
                # 36 each, the object's crew 8 to 11 away below)
                if hurt:
                    self.fetch = None
                    return False
                hurt = True
            ahead = [] if k is None else k["places"][k["at"]:k["at"] + FETCH_AHEAD]
            lying = [x for x in self.lying_arms(u, [x["index"] for x in held]) if
                     not any(flat(q, x[2]) < min(FETCH_PASSED, x[0] - 0.3) for q in ahead) and
                     x[0] <= (FETCH_BY if hurt else LEVEL_ARMS_FAR if self.running() else FETCH_FAR) and
                     abs(x[2][2] - u[2]) <= FETCH_HIGH and x[1] not in self.fetched and not self.brimful(x[1], held) and
                     x[3] >= least + (FETCH_BY_MORE if x[0] <= FETCH_BY else FETCH_MORE)]
            if not lying:
                return False
            away, idx, at, rounds = lying[0]
            self.fetched.add(idx)
            number = self.planner.ask(dict(self.carriers_asked(u), **{
                "from": list(u), "to": list(at), "blocked": self.plan_held[-40:],
                "avoid": self.edge_holes() + [list(t) for t in self.things.values()]}))
            if number is None:
                return False
            note = {"run second": round(second, 1), "away": round(away, 2), "rounds": rounds, "had": sum(
                x["loaded"] + x["spare"] for x in held), "length": None, "taken": None, "ended": None}
            self.fetch = {"id": number, "asked": second, "index": idx, "place": list(at), "note": note, "tries": 0,
                          "from": list(u)}
            return True
        a = self.planner.answer(f["id"])
        if a is None:
            if second - f["asked"] < PLAN_WAIT and self.planner.problem is None:
                return True
            a = {}
        way = a.get("way")
        if way and self.stale(("weapon", f["index"]), f.get("from"), r):
            self.fetch = None
            self.fetched.discard(f["index"])
            return False
        if not way or not a.get("whole") or (a.get("length") or 0.0) > min(
                FETCH_RUN if self.running() else FETCH_LONG, max(FETCH_ROUND_LEAST, FETCH_ROUND * f["note"]["away"])):
            self.fetch = None               # (no way to it, or a long one: let be for this life)
            return False
        note = f["note"]
        note["length"] = a["length"]
        if len(self.fetches) < 60:
            self.fetches.append(note)
        walked = {"volume": None, "run second": round(second, 1), "places": len(way), "joined": 1, "reached": 0, "pushes": 0,
                  "failed": 0, "backs": 0, "ended": None, "to": None, "planned": True, "weapon": True}
        if len(self.kept_notes) < 60:
            self.kept_notes.append(walked)
        self.kept = {"volume": None, "places": [list(q[:3]) for q in way], "hows": [q[3] for q in way],
                     "runs": [False] * len(way), "at": 0, "fails": 0, "backs": 0, "note": walked, "planned": True}
        f.update(walk=self.kept, way=[list(q[:4]) for q in way], old=k, **{"from": list(u)})
        self._row(second, "%d rounds left: a planned way to a weapon with %d, %.2f away: %d places, %.1f long" % (
            note["had"], note["rounds"], note["away"], len(way), a["length"]), r)
        return True

    def note_death(self, second, gt):
        """The level was set back after the unit's reads: a death (or a
        revert), kept with the last reads before it."""
        # only reads made by the last script read that still showed the old
        # game time: a read after the level reloaded is of the checkpoint,
        # and carries the old game time until the next script read (
        # deaths "with full body and shield" at one place, the same
        # units at the same distances each time, were such reads)
        cut = self.fresh_before
        before = [r for r in self.vital_recent if cut is None or r["second"] <= cut + 0.05]
        if not before:
            self.vital_recent = []
            return
        # the newest read of the lowest body: the one nearest the death
        lowest = min(r["body"] for r in before)
        last = [r for r in before if r["body"] <= lowest + 0.01][-1]
        hits = [h for h in self.hits if h["run second"] >= second - 30.0]
        self.deaths.append({"run second": round(second, 1), "game time": [self.time_high, gt],
                            "last read": {k: last[k] for k in ("second", "body", "shield", "place", "others within",
                                                               "team within", "nearest")},
                            "lowest body read": round(lowest, 3), "hits in the last 30 s": len(hits),
                            "answering": None if self.target is None else list(self.target), "state": self.state,
                            "way place": None if self.kept is None else [self.kept["volume"], self.kept["at"] + 1],
                            "retreating": self.retreat is not None,
                            "struck": self.strike if self.strike is not None and second - self.strike["second"] <= 15.0 else None})
        words = strike_words(self.deaths[-1]["struck"])
        if words:
            self._row(second, "the unit was lost" + words, None)
        self.vital_recent, self.strike, self.unit_was = [], None, None

    def enemies(self):
        """The units the fight may take on: bipeds with a body
        whose team is not at peace with the unit's, on the unit's floor
        (LEVEL_FIGHT_HIGH) or seen from it (LEVEL_FIGHT_SEEN), none that
        is let be and none held just above no body at all
        (LEVEL_FIGHT_LEAST); the nearest first."""
        return [o for o in self.others if self.enemy(o) and (
            abs(o["height"]) <= LEVEL_FIGHT_HIGH or self.seen_off_floor(o))]

    def enemy(self, o):
        """Whether the fight may take on the unit O by all but its height."""
        return o["kind"] == 0 and not o["peace"] and (o["body"] >= LEVEL_FIGHT_LEAST or o["index"] in self.finish) and \
            not (o.get("rides") and o["distance"] > LEVEL_RIDER_NEAR) and \
            not self.let_be.get(o["index"], 0.0) > self.last_second

    def plain(self, o):
        """Whether the planner said within LEVEL_SIGHT_KEPT that the unit can
        see O (with no planner nothing is)."""
        got = self.sight.get(o["index"])
        return got is not None and self.last_second - got["seen"] <= LEVEL_SIGHT_KEPT

    def seen_off_floor(self, o):
        """Whether O, higher or lower than the unit's own floor, is seen, and
        not so steeply that the view could not be brought to it."""
        return self.plain(o) and abs(o["height"]) <= min(LEVEL_FIGHT_SEEN, LEVEL_FIGHT_STEEP * o["distance"])

    def in_sight(self, o):
        """Whether the enemy O counts as seen (LEVEL_SIGHT_EVERY above)."""
        got = self.sight.get(o["index"])
        near = o["distance"] <= LEVEL_SIGHT_NEAR and abs(o["height"]) <= LEVEL_SIGHT_LEVEL
        if self.deck is not None and self.planner is not None and self.planner.problem is None:
            # (on board only what a line reaches: walls and floors all round, a unit under one's feet)
            return near or self.plain(o)
        return near or \
            got is None or got["sees"] or \
            self.last_second - got["at"] > LEVEL_SIGHT_OLD or self.last_second - got["seen"] <= LEVEL_SIGHT_KEPT

    def read_sight(self, second, r):
        """Asks the planner which of the enemies near can be seen, and
        takes its last answer."""
        p = self.planner
        if p is None or not getattr(p, "sights", False) or not self.fight_on or r.get("point") is None:
            return
        ask = self.sight_ask
        if ask is not None:
            got = p.take(ask["number"])
            if got is None:
                if second - ask["at"] > PLAN_WAIT:
                    self.sight_ask = None
                return
            self.sight_ask = None
            sees = got.get("sees")
            if sees and len(sees) == 2 * len(ask["who"]):
                for k, index in enumerate(ask["who"]):
                    seen, before = sees[2 * k] or sees[2 * k + 1], self.sight.get(index, {})
                    self.sight[index] = {"sees": seen, "at": ask["at"],
                                         "seen": ask["at"] if seen else before.get("seen", -1e9)}
                    self.sights[1 if seen else 2] += 1
        if self.sights[0] and second - self.sight_at < LEVEL_SIGHT_EVERY:
            return
        near = [o for o in self.others if self.enemy(o) and abs(o["height"]) <= LEVEL_FIGHT_SEEN and
                o["distance"] <= LEVEL_SIGHT_FAR][:LEVEL_SIGHT_MOST]
        if near:
            at = [q for o in near for q in (list(o["at"]), o["at"][:2] + [o["at"][2] + LEVEL_SIGHT_HEAD])]
            number = p.ask(dict({"eye": list(r["point"]), "at": at}, **self.carrier_asked(r)))
            if number is not None:
                self.sight_ask = {"number": number, "who": [o["index"] for o in near], "at": second}
                self.sights[0] += 1
                self.sight_at = second

    def ally_between(self, p, o):
        """Whether a unit at peace stands nearer than the enemy O in the
        line of fire from the view's point P (LEVEL_FIGHT_LINE)."""
        import math
        away, line = max(flat(p, o["at"]), 0.2), bearing(p, o["at"])
        for a in self.others:
            d = max(flat(p, a["at"]), 0.2)
            if a["peace"] and d < away and abs(off(line, bearing(p, a["at"]))) <= max(
                    LEVEL_FIGHT_LINE, math.degrees(math.atan2(LEVEL_FIGHT_WIDE, d))):
                return True
        return False

    def end_fight(self, why, second, r):
        """The fight is over: its record kept, the walk's turn."""
        f, self.fight = self.fight, None
        if f is None:
            return
        f["note"]["to"], f["note"]["ended"] = round(second, 1), why
        v = self.vital or {}
        f["note"]["after"] = [v.get("body"), v.get("shield")]
        # (one that told on nobody gives the walk longer)
        self.fight_rest = {"from": second, "until": second + (
            LEVEL_FIGHT_REST if f["note"]["gone"] or f["note"]["taken"] else LEVEL_FIGHT_LET)}
        self.goal_best, self.goal_best_at = None, second
        self._row(second, "the fight ends: %s (%d bursts, %d blows, %d look pushes, %d enemies gone, %.2f taken)" % (
            why, f["note"]["bursts"], f["note"]["blows"], f["note"]["looks"], f["note"]["gone"], f["note"]["taken"]), r)

    def fight_step(self, view, pad, now, second, r):
        """The fight (above): True while it turns the view or
        fires (the walk waits), False otherwise."""
        import math
        v, f = self.vital, self.fight
        if not self.fight_on or r.get("unit centre") is None or v is None or not (
                self.hops or self.resumed or self.passed or self.stand_for is not None):
            # (no wait gone for yet: the level's opening scene, whose units
            # stand at touching distance with their teams not yet set; a
            # run from a save has none, and earlier runs, which had no
            # wait to go for, never fired)
            return False
        if second - v["second"] > 3.0 * LEVEL_VITALS_EVERY or (
                self.retreat is not None and self.retreat["stand"] is None):
            if f is not None:
                self.end_fight("the units are not read" if self.retreat is None else "the retreat", second, r)
            return False
        foes = [o for o in self.enemies() if o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o)]
        # (once seen with a shield it stays one to keep away from, its shield gone or not)
        self.strikers.update(o["index"] for o in foes if o["shield"] >= LEVEL_FIGHT_SHIELD)

        def close_by():
            # (in a stand for a squad's end from the whole range: one run's unit stood 4.1 from the
            # last of volume 16's squad for minutes and fired nothing, and one run's broke off at 4.2 from one
            # whose shield was down)
            return any(o["distance"] <= (LEVEL_FIGHT_FAR if o["index"] in self.strikers - self.vain or self.deck is not None or (
                self.hunt is not None and o["index"] not in self.vain) else LEVEL_FIGHT_NEAR) for o in foes)
        if self.hurrying(second) and not (foes and foes[0]["distance"] <= LEVEL_RUN_NEAR):
            if f is not None:
                self.end_fight("the way on is gone for", second, r)
            return False
        if self.running() and not self.kept.get("door wait") and not (
                # (at a rest beside the object those on it that are seen are fought from there)
                self.kept.get("resting") is not None and self.carrier_asked(r)) and (
                self.kept.get("stuck", 0) < LEVEL_RUN_STUCK or not foes or foes[0]["distance"] > LEVEL_RUN_NEAR):
            # A way that is run is not stopped on for a fight
            if f is not None:
                self.end_fight("the way is run", second, r)
            return False
        unarmed = self.unarmed()
        if unarmed:
            foes = [o for o in foes if o["distance"] <= LEVEL_CHARGE]
        if f is None:
            near = close_by()
            hit = self.hit_at is not None and second - self.hit_at <= LEVEL_FIGHT_HIT
            if not near and not (hit and foes):
                return False
            rest = self.fight_rest
            if rest is not None and second < rest["until"] and self.deck is None and not (
                    near and self.hit_at is not None and self.hit_at > rest["from"]):
                return False
            note = {"run second": round(second, 1), "place": v["place"], "before": [v["body"], v["shield"]],
                    "enemies": len(foes), "nearest": round(foes[0]["distance"], 2), "bursts": 0, "looks": 0,
                    "blows": 0, "swaps": 0, "charges": 0, "rounds": None if self.arms is None else sum(
                        x["loaded"] + x["spare"] for x in self.arms["held"]),
                    "gone": 0, "taken": 0.0, "let be": 0, "ended": None, "to": None, "after": None,
                    "answering": None if self.target is None else list(self.target)}
            if len(self.fights) < LEVEL_FIGHTS_KEPT:
                self.fights.append(note)
            f = self.fight = {"from": second, "target": None, "dry": 0, "fired": None, "tilts": 0, "charges": 0,
                              "note": note}
            self._row(second, "a fight begins: %d enem%s within %g, the nearest %.2f away%s" % (
                len(foes), "y" if len(foes) == 1 else "ies", LEVEL_FIGHT_RANGE, foes[0]["distance"],
                "; the unit was hit %.0f s ago" % (second - self.hit_at) if hit else ""), r)
        note = f["note"]
        # what the burst before did to its target
        if f["fired"] is not None and (v["second"] >= round(f["fired"]["second"], 1) or (
                v["second"] > f["fired"].get("from", v["second"]) and
                not any(o["index"] == f["fired"]["index"] for o in self.others))):
            fired, f["fired"] = f["fired"], None
            now_ = [o for o in self.others if o["index"] == fired["index"]]
            fell = fired["total"] - (now_[0]["body"] + now_[0]["shield"] if now_ else 0.0)
            if fired.get("rounds") is not None:
                # (what a second of fire took: by weapon and distance)
                left = next((x["loaded"] + x["spare"] for x in (self.arms or {"held": ()})["held"]
                             if x["index"] == fired["weapon"]), fired["rounds"])
                row = self.told.setdefault((fired["weapon"], fired["near"]), [0, 0, 0.0])
                row[0], row[1], row[2] = row[0] + 1, row[1] + max(0, fired["rounds"] - left), row[2] + max(0.0, fell)
            if not now_:
                note["gone"] += 1
                note["taken"] = round(note["taken"] + max(0.0, fell), 2)
                f["dry"], f["target"], f["told at"] = 0, None, second
                self.dry_by[fired["weapon"]] = 0
            else:
                if fell >= 0.02:
                    note["taken"] = round(note["taken"] + fell, 2)
                    f["dry"], f["told at"] = 0, second
                    self.dry_by[fired["weapon"]] = 0
                elif fired.get("sure", True):
                    f["dry"] += 1
                    self.dry_by[fired["weapon"]] = self.dry_by.get(fired["weapon"], 0) + 1
                    if f["dry"] >= LEVEL_FIGHT_DRY:
                        self.let_be[fired["index"]] = second + LEVEL_FIGHT_LET
                        self.vain.add(fired["index"])
                        note["let be"] += 1
                        f["dry"], f["target"] = 0, None
                        foes = [o for o in foes if o["index"] != fired["index"]]
        # an enemy with a unit at peace nearer in the line of fire is let be
        # a little, before any turn at it (the game breaks an alliance after
        # a few such hits)
        for o in list(foes):
            if self.ally_between(r["point"], o):
                self.let_be[o["index"]] = second + LEVEL_FIGHT_ALLY
                note["ally in the line"] = note.get("ally in the line", 0) + 1
                foes.remove(o)
        hit = self.hit_at is not None and second - self.hit_at <= LEVEL_FIGHT_HIT
        why = None
        if not foes:
            why = "no enemy left to fight within %g" % LEVEL_FIGHT_RANGE
        elif not close_by() and not hit and second - f.get("told at", -1e9) > LEVEL_FIGHT_TOLD:
            why = "no enemy within %g and no hit for %g s" % (LEVEL_FIGHT_NEAR, LEVEL_FIGHT_HIT)
        elif second - f["from"] >= LEVEL_FIGHT_MOST and (
                self.target is not None or second - f.get("told at", f["from"]) >= LEVEL_FIGHT_MOST / 2.0):
            # (in a stand one that tells goes on; the walk waits for nothing then)
            why = "its %g s" % LEVEL_FIGHT_MOST
        elif self.retreat_on and self.deck is None and v["shield"] < LEVEL_SHIELD_LOW and v["max shield"] > 0.0 and \
                foes[0]["distance"] > self.close_most(r["unit centre"]) and not self.finishing(foes, second) and (
                    self.stand_for is not None or self.nothing is not None if self.target is None else
                    self.state == "walk") and \
                not (self.retreat_quiet is not None and second < self.retreat_quiet) and self.retreat is None and \
                not (self.no_back is not None and second - self.no_back < LEVEL_RETREAT_NONE) and self.back_path(
                    r["unit centre"], len(self.track) - 1, self.cover_near(r["unit centre"])) is not None:
            # (only with somewhere to go back to: a unit whose track was short walked on into the enemies instead)
            why = "the shield is %.2f and no enemy within %g: the retreat's turn" % (v["shield"], LEVEL_FIGHT_CLOSE)
        if why is not None:
            self.end_fight(why, second, r)
            return False
        # the target kept, unless it is gone or another is much nearer; an
        # enemy whose shield is down goes first
        kept = [o for o in foes if o["index"] == f["target"]]
        o = kept[0] if kept and kept[0]["distance"] <= max(1.5 * foes[0]["distance"], 1.5) else foes[0]
        down = self.shield_down(foes)
        if down and o not in down and foes[0]["distance"] > LEVEL_MELEE:
            o = down[0]
        if o["index"] != f["target"]:
            f["target"], f["dry"], f["tilts"], f["charges"] = o["index"], 0, 0, 0
        # An empty weapon in hand and another that is not
        hand = self.in_hand()
        if hand is not None and not unarmed and (self.empty(hand) or (
                hand["loaded"] <= 0 < hand["spare"] and any(
                    x["loaded"] > 0 and not (self.deck is not None and self.bursting(x)) for x in self.arms["held"]))) and (
                self.swapped_at is None or second - self.swapped_at >= LEVEL_ARMS_SWAP):
            self.swapped_at = second
            self.swaps += 1
            note["swaps"] += 1
            self._push(view, pad, now, second, r, "swap", [("press", ["y-button", "3r"])],
                       "the level: the fight, the other weapon (the one in hand is empty)", notes=2, quick=True)
            return True
        p, (pitch, yaw) = r["point"], angles(r["direction"])
        away = max(flat(p, o["at"]), 0.2)
        want = off(yaw, bearing(p, o["at"]))
        level = tilt = math.degrees(math.atan2(o["at"][2] - p[2], away)) - pitch
        # A weapon whose trigger is held lifts the view: the aim
        # is half as much too low as the bursts before lifted it
        low, held_by = f.pop("low", None), None if hand is None else hand["index"]
        if not self.pulls(hand):
            climb = self.climbs.get(held_by, 0.0)
            if low is not None and low[0] == held_by:
                climb = self.climbs[held_by] = climb + 0.5 * (
                    max(0.0, min(LEVEL_CLIMB_MOST, low[1] - level)) - climb)
            tilt -= climb / 2.0
        aim = max(LEVEL_FIGHT_AIM, math.degrees(math.atan2(
            LEVEL_FIGHT_WIDE if o["index"] in self.strikers else LEVEL_FIGHT_THIN, away)))
        high = max(LEVEL_FIGHT_PITCH, math.degrees(math.atan2(LEVEL_FIGHT_LOW, away)))
        loaded = hand is None or not self.empty(hand)
        pulls = self.pulls(hand)
        f["quick"] = pulls and self.triggers.get(hand.get("kind")) in TRIGGER_QUICK
        keep = o["index"] in self.strikers and o["distance"] <= LEVEL_FIGHT_KEEP and not unarmed and loaded and self.deck is None and \
            self.footing(r["unit centre"], bearing(o["at"], r["unit centre"]), FOOTING_BACK)
        # A blow that lands kills most, but a small enemy under the
        # view is missed again and again: one run gave 14 in two swarms, each a
        # second and more, and the burst after it fired once. So after one
        # that took nothing the rest of the fight fires, while there are rounds
        last = f.pop("struck", None)
        if last is not None and any(b["index"] == last[0] and b["body"] + b["shield"] >= last[1] - 0.05 for b in foes):
            f["missed"] = True
        reach = o["distance"] <= LEVEL_MELEE and not keep and (unarmed or not loaded or not f.get("missed"))
        note["backed"] = note.get("backed", 0) + (1 if keep else 0)
        backing = ", backing away" if keep else ""

        def leave(degrees):
            """The move stick away from an enemy DEGREES left of the view."""
            a = math.radians(degrees + 180.0)
            return ("stick", ["left", "%.2f" % -math.sin(a), "%.2f" % math.cos(a)])

        def fire(angle, sure=False):
            """Whether the trigger is held (or pulled) in a push that turns
            the view by ANGLE; what it does is judged a second later."""
            if unarmed or not loaded or reach or \
                    abs(angle) > (LEVEL_PULL_SNAP if pulls and away > 2.0 else LEVEL_FIGHT_SNAP):
                return False
            note["bursts"] += 1
            self.bursts += 1
            if f["fired"] is None:
                f["fired"] = {"index": o["index"], "total": o["body"] + o["shield"], "sure": sure,
                              "from": second, "second": second + LEVEL_FIGHT_JUDGED,
                              "weapon": None if hand is None else hand["index"],
                              "rounds": None if hand is None else hand["loaded"] + hand["spare"],
                              "near": "under 2" if away < 2.0 else "2 to 4" if away < 4.0 else "4 to 6" if away < 6.0
                              else "over 6"}
            return True

        def pull(time=None):
            return ("press", ["right-trigger", "%dt" % LEVEL_PULL_TICKS]) + (() if time is None else (time,))

        def look(axis, angle, reads, deflect):
            """A look push of READS reads and what goes with it: (steps,
            whether the trigger is held on, the note's words). The unit
            walks away meanwhile from an enemy to keep away from, the move
            stick turned as the view does."""
            stick = ["right", "%.2f" % deflect, "0"] if axis == "x" else ["right", "0", "%.2f" % deflect]
            firing = fire(180.0 if axis == "x" and abs(tilt) > high else angle)
            # (no trigger held while the view is brought down: what lifts it is the fire)
            through = firing and abs(angle) <= (LEVEL_CLIMB_TRACK if axis == "y" and angle < 0.0 else LEVEL_FIGHT_TRACK)
            steps, half = [("stick", stick)], reads // 2 if keep and axis == "x" else 0
            if half:
                steps += [leave(want / 2.0) + ("+%dr" % half,)]
            steps += [("stick", ["right", "0", "0"], "+%dr" % (reads - half))]
            if keep:
                steps = [leave(want)] + steps + ([leave(0.0)] if axis == "x" else [])
            if firing and pulls:
                steps.append(pull())
            elif firing and not through:
                steps.append(("down", ["right-trigger", "1"]))
            if firing and not pulls and not through and self.trigger_on:
                steps = [("up", ["right-trigger"])] + steps
            return steps, firing and not pulls, " and a burst" if firing else ""

        def push(kind, steps, held, words, notes=1, **extra):
            """The push itself; a trigger that goes down only at its end is
            in its own steps, not in _push's."""
            if held:
                # where the view is after this push, if the fire does not lift it
                part = 0.0 if kind != "tilt" and kind != "fire" else min(abs(tilt), max(self.pitch_rate, 0.5) * (
                    extra.get("reads") or LEVEL_FIGHT_NUDGE))
                f["low"] = (held_by, level - (part if tilt > 0.0 else -part))
            if held or self.trigger_on or any(st[1][:1] == ["right-trigger"] for st in steps):
                extra["fired"] = True
            if held and any(st[0] == "down" for st in steps):
                self.trigger_on = True
            self._push(view, pad, now, second, r, kind, steps, "the level: the fight, " + words, notes=notes,
                       hold=held, go=keep, quick=True, **extra)
            return True
        throws = self.may_throw(o, foes, note, second, self.look_rule(second, pad) is not None and loaded and not unarmed)
        if self.look_rule(second, pad) is not None and self.vital_at is not None and not (
                abs(want) <= aim and (reach or unarmed or (throws and abs(tilt) <= high))):
            return self.track_step(view, pad, now, second, r, o, pulls, not (unarmed or reach) and loaded, fire,
                                   want if keep else None)
        if abs(want) > aim:
            rate = max(self.turn_rate, 0.5)
            fast = abs(want) >= LEVEL_TURN_FAST
            if fast:
                rate = max(self.turn_fast or LEVEL_TURN_GAIN * rate, 0.5)
            reads = max(1, min(LEVEL_FIGHT_TURN, int(round(fast_reads(want, rate) if fast else abs(want) / rate))))
            x = (-1 if want > 0 else 1) * self.turn_sign * (1.0 if fast else self.turn_deflect)
            note["looks"] += 1
            self.turns += 1
            steps, held, words = look("x", want, reads, x)
            return push("turn", steps, held, "a turn %s %d reads (%.0f degrees to an enemy %.2f away)%s%s" % (
                "left" if want > 0 else "right", reads, abs(want), o["distance"], words, backing), reads=reads, want=want,
                fast=fast)
        if reach:
            f["fired"] = {"index": o["index"], "total": o["body"] + o["shield"], "second": second + 0.5, "weapon": None}
            f["struck"] = (o["index"], o["body"] + o["shield"])
            note["blows"] += 1
            self.blows += 1
            # with rounds in the weapon a burst after it in the same push: in
            # earlier runs 12 blows at one enemy in a gap told 4 times
            steps = [("press", ["b-button", "%dr" % LEVEL_MELEE_HOLD])]
            if hand is not None and loaded:
                steps.append(("press", ["right-trigger", "%dt" % (LEVEL_PULL_TICKS if pulls else 15)],
                              "+%dr" % (LEVEL_MELEE_HOLD + 1)))
            return push("fire", steps, False, "a blow%s at an enemy %.2f away (body %.2f, shield %.2f)" % (
                " and a burst" if len(steps) > 1 else "", o["distance"], o["body"], o["shield"]), notes=2)
        if unarmed:
            f["charges"] += 1
            if f["charges"] > LEVEL_ARMS_PUSHES:
                self.let_be[o["index"]] = second + LEVEL_FIGHT_LET
                note["let be"] += 1
                f["target"] = None
                return False
            note["charges"] += 1
            line = math.radians(off(yaw, bearing(r["unit centre"], o["at"])))
            reads = max(1, min(LEVEL_SEARCH_READS, int(round((o["distance"] - 0.6) / max(
                self.rate_best, self.walk_rate, 0.01)))))
            self.walks += 1
            self._push(view, pad, now, second, r, "walk",
                       [("stick", ["left", "%.2f" % -math.sin(line), "%.2f" % math.cos(line)]),
                        ("stick", ["left", "0", "0"], "+%dr" % reads)],
                       "the level: the fight, no rounds: up to an enemy %.2f away (%d reads)" % (o["distance"], reads),
                       reads=reads, retreat=f)
            return True
        if abs(tilt) > high and f["tilts"] < 6:
            reads = max(1, min(LEVEL_FIGHT_TILT, int(round(abs(tilt) / max(self.pitch_rate, 0.5)))))
            y = (1 if tilt > 0 else -1) * (-1 if view.inverted else 1) * self.pitch_sign * self.pitch_deflect
            note["looks"] += 1
            f["tilts"] += 1
            steps, held, words = look("y", tilt, reads, y)
            return push("tilt", steps, held, "the view %s %d reads (%.0f degrees to an enemy %.2f away)%s%s" % (
                "up" if tilt > 0 else "down", reads, abs(level), o["distance"], words, backing), reads=reads, want=tilt)
        f["tilts"] = 0
        if throws:
            self.threw_at, note["throws"] = second, note.get("throws", 0) + 1
            f["fired"] = {"index": o["index"], "total": o["body"] + o["shield"], "second": second + 2.0, "sure": False,
                          "weapon": None}
            return push("fire", ([leave(want)] if keep else []) + [("press", ["left-trigger", "4t"])], False,
                        "a grenade at an enemy %.2f away (body %.2f, shield %.2f)%s" % (
                            o["distance"], o["body"], o["shield"], backing), notes=2)
        # the view is on it: the trigger held on (or pulled), the view
        # brought the last degrees meanwhile, the stick over by as much less
        # as they are less than a read's turn
        fire(0.0, sure=True)
        steps = [leave(want)] if keep else []

        def part(angle, rate, deflect):
            """The look stick's part for a read that turns by ANGLE. The
            turn grows with the square of the stick's way past the dead
            zone (with the plain part of it 1 to 2 degrees off
            stayed so, 3 to 5 were taken away)."""
            if abs(angle) <= LEVEL_FIGHT_FINE:
                return 0.0
            return DEVICE_DEAD + max(0.0, abs(deflect) - DEVICE_DEAD) * math.sqrt(
                min(1.0, abs(angle) / max(rate, 0.5)))
        n = max(1, min(LEVEL_FIGHT_NUDGE, int(math.ceil(max(abs(want) / max(self.turn_rate, 0.5),
                                                            abs(tilt) / max(self.pitch_rate, 0.5))))))
        x = part(want / n, self.turn_rate, self.turn_deflect) * (-1 if want > 0 else 1) * self.turn_sign
        y = part(tilt / n, self.pitch_rate, self.pitch_deflect) * (1 if tilt > 0 else -1) * (
            -1 if view.inverted else 1) * self.pitch_sign
        if x or y:
            steps += [("stick", ["right", "%.2f" % x, "%.2f" % y]), ("stick", ["right", "0", "0"], "+%dr" % n)]
        if pulls:
            # (a push and its judging take longer than a pull: two in a push)
            steps += [pull(), pull("+%dt" % LEVEL_PULL_EVERY)]
        steps += [("stick", ["right", "0", "0"], "+%dt" % (LEVEL_PULL_EVERY if pulls else LEVEL_FIGHT_HOLD))]
        return push("fire", steps, not pulls, "a burst%s at an enemy %.2f away (body %.2f, shield %.2f; %.1f and %.1f "
                    "degrees off)%s" % (" (a pull)" if pulls else "", o["distance"], o["body"], o["shield"], want, level,
                                        backing))

    def shield_down(self, foes):
        """The enemies of FOES within LEVEL_FINISH_NEAR whose shield is
        down, the one with the least body first; of those
        seen with a shield: one that never had any is as any other."""
        return sorted((o for o in foes if o["distance"] <= LEVEL_FINISH_NEAR and o["index"] in self.strikers and
                       o["shield"] <= LEVEL_FINISH_SHIELD), key=lambda o: (o["body"], o["distance"]))

    def finishing(self, foes, second):
        """Whether an enemy whose shield is down is finished before the
        step back: LEVEL_FINISH_MOST seconds a fight, while the
        unit's body holds."""
        f, v = self.fight, self.vital
        if f is None or v is None or v["body"] < LEVEL_FINISH_BODY or not self.shield_down(foes):
            return False
        if f.get("finish") is None:
            f["finish"] = second
            self.finishes += 1
            f["note"]["finishes"] = f["note"].get("finishes", 0) + 1
        return second - f["finish"] <= LEVEL_FINISH_MOST

    def going_back(self, second):
        """Whether the unit's shield is so low that the next step is the
        retreat's, with rounds left to fight with after it (a
        fight ended for the retreat's turn, but a weapon lay 2.9 away,
        and the unit stood over that until it was dead)."""
        v = self.vital
        return self.retreat_on and v is not None and v["max shield"] > 0.0 and v["shield"] < LEVEL_SHIELD_LOW and not (
            self.retreat_quiet is not None and second < self.retreat_quiet) and any(
                x["loaded"] + x["spare"] > 0 for x in (self.arms or {"held": ()})["held"])

    def close_most(self, u):
        """How near an enemy holds the unit in a fight with its shield low:
        nearer where the way file has a place out of sight."""
        return LEVEL_FIGHT_CLOSE if self.cover_near(u) is None else LEVEL_COVER_CLOSE

    def read_carrier(self, second):
        """The object of the way file's deck lines as it stands now (
        above): its address, its definitions' and the matrix of the node
        its volume is carried by; None while there is none in the level."""
        decks = (self.ways.get("decks") or {}) if self.ways and not self.ways_off else {}
        if not decks or (self.carrier_at is not None and second - self.carrier_at < DECK_EVERY):
            return
        self.carrier_at, was, self.carrier = second, self.carrier, None
        for vol in sorted(decks):
            box = self.read_box(vol)
            if self.ways.get("level") in (None, box.get("volume count")) and box.get("carrier") is not None:
                self.carrier = dict(box["carrier"], volume=vol, by=box["carried by"], lines=decks[vol], box=box)
                break
        if self.carrier is None and was is not None and self.deck is not None:
            self.carrier = was          # (one read that failed)

    def carrier_asked(self, r):
        """What a question to the planner says of that object: it counts
        while it is near the unit."""
        c, u = self.carrier, r.get("unit centre")
        if c is None or u is None or math.dist(u, c["matrix"][10:13]) > DECK_NEAR:
            return {}
        return {"on": [c["object"], c["definitions"]]}

    def carriers_asked(self, u):
        """What a question to the planner says of the objects near the unit at U that carry a volume's box: the floor there may
        be theirs, and none of the level's (the top of the seventh level's core, which the level's scripts move)."""
        got = []
        for vol in sorted(self.carried):
            c = self.read_box(vol).get("carrier")
            if c is not None and flat(u, c["matrix"][10:13]) <= CARRIERS_NEAR and [c["object"], c["definitions"]] not in got:
                got.append([c["object"], c["definitions"]])
        return {"on": got} if got else {}

    def bursting(self, weapon):
        """Whether a held weapon is taken for one whose shots burst: few
        rounds loaded at the most, and no charge."""
        return weapon["index"] in self.with_rounds and 0 < self.most_loaded.get(weapon["index"], 0) <= DECK_BURSTS

    def end_deck(self, why, second):
        """No longer on board."""
        d, self.deck, self.deck_height = self.deck, None, None
        if d is not None:
            d["note"]["to"], d["note"]["ended"] = round(second, 1), why

    def crew(self):
        """The enemies on board: [(place in the object's frame, unit)]."""
        c, got = self.carrier, []
        low, high = c["lines"]["box"][:3], c["lines"]["box"][3:]
        for o in self.others:
            if o["kind"] == 0 and not o["peace"] and o["body"] >= LEVEL_FIGHT_LEAST:
                at = to_node(c["matrix"], o["at"])
                if all(low[k] - 0.4 <= at[k] <= high[k] + 0.4 for k in range(3)):
                    got.append((at, o))
        return got

    def deck_step(self, view, pad, now, second, r, tests):
        """On board of the object of a deck line (above): True
        while this has the unit."""
        u, d, c, v = r.get("unit centre"), self.deck, self.carrier, self.vital
        at = to_node(c["matrix"], u) if c is not None and u is not None else None
        inside = at is not None and v is not None and all(
            c["lines"]["box"][k] <= at[k] <= c["lines"]["box"][k + 3] for k in range(3))
        if d is None:
            if not inside or (self.back_at is not None and second - self.back_at < DECK_STALE):
                # (the first read after a set back can be one of before it: units lost on board were taken to be there
                # still, and a push to the post took them off the gallery's edge by the checkpoint)
                self.deck_height = None
                return False
            seen = self.deck_height
            if seen is None or abs(seen[1] - at[2]) > DECK_STILL:
                self.deck_height = (second, at[2])      # (in the air over it: no push until it stands)
                return True
            if second - seen[0] < DECK_SETTLED:
                return True
            note = {"run second": round(second, 1), "place": [round(x, 2) for x in at], "crew": len(self.crew()),
                    "posts": 0, "calls": 0, "throws": 0, "downs": 0, "ups": 0, "roofs": 0, "hides": 0, "passed over": 0, "to": None, "ended": None}
            if len(self.decks) < DECK_NOTES:
                self.decks.append(note)
            d = self.deck = {"since": second, "on at": second, "phase": "post", "note": note, "walk": None, "calls": 0,
                             "post at": None, "fought": None, "called": None, "released": False, "waits": True}
            if self.kept is not None:
                self.end_way("on board", second, r)
            self.end_search("on board", second)
            self.planned, self.retreat, self.sally, self.fetch, self.arm = None, None, None, None, None
            self._row(second, "on board of object %d, at %.2f %.2f %.2f of its frame, %d of its crew there" % (
                (c["by"],) + tuple(at) + (note["crew"],)), r)
        if not inside:
            if second - d["on at"] < DECK_OFF:
                return not d["released"]
            self._row(second, "off board again%s" % (
                "" if at is None else ", at %.2f %.2f %.2f of its frame" % tuple(at)), r)
            self.end_deck("off it", second)
            return False
        d["on at"] = second
        self.gained(second, "on board")
        if tests is not None:
            d["waits"] = any(vol == c["volume"] for _, vol in tests)
        if d["released"]:
            return False
        lines, crew = c["lines"], self.crew()
        # a weapon that bursts, while the other has rounds
        hand = self.in_hand()
        if hand is not None and self.bursting(hand) and any(
                x is not hand and not self.bursting(x) and not self.empty(x) for x in self.arms["held"]) and (
                    self.swapped_at is None or second - self.swapped_at >= LEVEL_ARMS_SWAP):
            self.swapped_at = second
            self.swaps += 1
            self._push(view, pad, now, second, r, "swap", [("press", ["y-button", "3r"])],
                       "the level: on board, the other weapon (the one in hand bursts)", notes=2, quick=True)
            return True
        hit = self.hit_at if self.hit_at is not None else -1e9
        # hurt on the slope or under it: up again, with no fight on the way (nobody below sees the upper floor)
        if d.get("up") is None and at[2] < DECK_LOW and v["max shield"] > 0.0 and v["shield"] < LEVEL_SHIELD_LOW and \
                second - hit <= 2.0:
            if self.fight is not None:
                self.end_fight("up the slope again", second, r)
            self._row(second, "on board: the shield is %.2f below: up the slope again" % v["shield"], r)
            d["note"]["ups"] += 1
            d.update(up=second, phase="post", walk=None, **{"foot at": None})
        if d.get("up") is not None:
            if second - d["up"] < DECK_UP and self.deck_walk(view, pad, now, second, r, "post", at):
                return True
            d.update(up=None, phase="watch", **{"post at": second})
        # the roof: with the shield low and just hit, from the upper floor
        if d["phase"] not in ("roof", "hide", "on the roof") and lines.get("roof") and v["max shield"] > 0.0 and \
                v["shield"] < LEVEL_SHIELD_LOW and second - hit <= 2.0 and at[2] >= DECK_LOW and \
                second - d.get("roofed", -1e9) >= DECK_ROOF_AGAIN:
            near = [q for q, _ in crew if q[2] >= DECK_LOW - 0.3 and abs(q[1]) >= 0.8]
            left = sum(1 for q in near if q[1] > 0.0)
            d.update(phase="roof", walk=None, side=1 if 2 * left < len(near) or (2 * left == len(near) and at[1] >= 0.0) else -1)
            hide = lines.get("hide") and flat(at, self.deck_places("hide", at)[-1]) <= DECK_HIDE and any(
                q[2] >= DECK_HEAD and off_line(q, [at] + self.deck_places("roof", at)) <= DECK_PAST for q, _ in crew)
            if hide:
                d["phase"] = "hide"
            if self.fight is not None:
                self.end_fight("out of sight" if hide else "to the roof", second, r)
            d["note"]["hides" if hide else "roofs"] += 1
            self._row(second, "on board: the shield is %.2f, %s" % (v["shield"], "the way to the roof leads past one of the crew: "
                                                                    "behind the wall" if hide else "up to the roof"), r)
        if d["phase"] in ("roof", "hide"):
            if self.deck_walk(view, pad, now, second, r, d["phase"], at):
                return True
            d.update(phase="on the roof", roofed=second)
        if self.fight_step(view, pad, now, second, r):
            d["fought"] = second
            if d["walk"] is not None:
                d["walk"]["held"], d["walk"]["best"] = 0, None
            return True
        if self.trigger_on or self.left_on:
            self.let_go(view, pad, now, "the fight on board is over")
        fought = d["fought"] if d["fought"] is not None else -1e9
        if d["called"] is not None and fought > d["called"]:
            d["calls"], d["called"] = 0, None           # (that call brought somebody)
        quiet = second - max(d["since"], d["post at"] or -1e9, fought, hit)
        if self.load_step(view, pad, now, second, r, DECK_LOADED):
            return True
        if d["phase"] == "on the roof":
            if (v["shield"] >= LEVEL_SHIELD_FULL or v["max shield"] <= 0.0) and second - max(hit, d["roofed"]) >= DECK_ROOF_REST:
                d.update(phase="post", walk=None, roofed=second)
            else:
                self.deck_face(view, pad, now, second, r, "face")
                return True
        if d["phase"] in ("post", "watch") and self.arm is not None and second - max(fought, hit) >= 1.5 and \
                self.arm_step(view, pad, now, second, r):
            # (one that lies there is gone for until it is taken or let be: a unit went to and fro between one 4.0 away and
            # the post, a push each)
            d.update(phase="post", walk=None)
            return True
        if d["phase"] == "post":
            if self.deck_walk(view, pad, now, second, r, "post", at):
                return True
            d.update(phase="watch", **{"post at": second})
            d["note"]["posts"] += 1
            quiet = 0.0
        if d["phase"] == "call":
            if d.get("throws") is None:
                if self.deck_walk(view, pad, now, second, r, "call", at):
                    return True
                d["throws"], d["threw"] = 0, -1e9
            most = 1 if not self.grenades or d["calls"] else DECK_THROWS
            if d["throws"] < most:
                if second - d["threw"] < DECK_THROW_EVERY or self.deck_aim(view, pad, now, second, r, "foot"):
                    return True
                d["throws"], d["threw"] = d["throws"] + 1, second
                d["note"]["throws"] += 1
                self._push(view, pad, now, second, r, "call", [("press", [
                    "left-trigger" if self.grenades else "right-trigger", "4t"])], "the level: on board, %s down the slope" % (
                        "a grenade" if self.grenades else "a shot"), notes=2, quick=True)
                return True
            if second - d["threw"] < 1.0:
                return True
            d.update(phase="post", walk=None, called=second, calls=d["calls"] + 1)
            d["note"]["calls"] += 1
            return True
        if d["phase"] == "down":
            if self.kept is not None and self.follow_way(view, pad, now, second, r):
                return True
            if d.get("foot at") is None:
                b = c["box"]
                if not (d["waits"] and volume_inside(u, *[b[k] for k in (
                        "volume position", "volume forward", "volume up", "volume extents")])[0]) and \
                        self.deck_walk(view, pad, now, second, r, "down", at):
                    return True         # (no further than into the volume: it begins on the slope, between its walls)
                d["walk"], d["for wait"] = None, d["waits"]
                d["foot at"] = second
                d["note"]["downs"] += 1
            if d["waits"] and second - d["foot at"] < DECK_BELOW:
                self.deck_face(view, pad, now, second, r, "foot")
                return True
            if crew and not d.get("for wait") and second - d["foot at"] < 3.0 * DECK_BELOW and self.plan_hunt(second, r):
                return True             # (a way over the object's own floors to one of them)
            if self.kept is not None:
                return True
            d.update(phase="post", walk=None, calls=0, called=None, **{"foot at": None, "for wait": None})
            return True
        # at the post, or pushed off it
        if flat(at, lines["post"][-1]) > DECK_BACK or abs(at[2] - lines["post"][-1][2]) > DECK_HIGH:
            d.update(phase="post", walk=None)
            return True
        if quiet >= 1.5 and self.arm_step(view, pad, now, second, r):
            d["post at"] = second               # (rounds are short and a weapon lies near: those who came up leave theirs)
            return True
        if quiet >= DECK_QUIET:
            below = [q for q, _ in crew if q[2] < DECK_LOW]
            if below and d["calls"] < DECK_CALLS and lines.get("call") and lines.get("foot"):
                self._row(second, "on board: quiet for %.0f s, %d of its crew below: the call down the slope (%d before)" % (
                    quiet, len(below), d["calls"]), r)
                d.update(phase="call", walk=None, throws=None)
                return True
            if d["waits"] or crew:
                self._row(second, "on board: quiet for %.0f s, %d of its crew left: down to volume %d" % (
                    quiet, len(crew), c["volume"]), r)
                d.update(phase="down", walk=None, **{"foot at": None})
                return True
            if quiet >= DECK_OVER:
                d["released"] = True
                self._row(second, "on board: nobody is left there and no script waits for volume %d: the walk's turn" % (
                    c["volume"]), r)
                return False
        self.deck_face(view, pad, now, second, r, "face")
        return True

    def deck_places(self, name, at):
        """The places of the deck line NAME from where the unit is, AT."""
        lines, d = self.carrier["lines"], self.deck
        down = [list(q) for q in lines["down"]]
        if name in ("roof", "hide"):
            return [[q[0], q[1] * d.get("side", 1), q[2]] for q in lines[name]]
        if name != "post":
            return [list(q) for q in lines[name]]
        end, side = list(lines["post"][-1]), 1.0 if at[1] * lines["post"][0][1] >= 0.0 else -1.0
        if lines.get("off") and at[2] >= lines["off"][0][2] - 0.3:
            return [list(q) for q in lines["off"]] + [end]          # (off the roof's front)
        if at[0] < down[1][0] and abs(at[1]) <= 0.7 or at[2] < DECK_LOW - 0.1:
            return down[::-1] + [end]                               # (up the slope again)
        return [[q[0], q[1] * side, q[2]] for q in lines["post"][:-1]] + [end]

    def deck_walk(self, view, pad, now, second, r, name, at):
        """One push along the deck line NAME: True while it goes, False at
        its end."""
        d, c, u = self.deck, self.carrier, r["unit centre"]
        w = d["walk"]
        if w is None or w["name"] != name:
            places = self.deck_places(name, at)
            low = [j for j in range(len(places)) if places[j][2] - at[2] <= DECK_CLIMB] or range(len(places))
            k = min(low, key=lambda j: flat(at, places[j]) + 2.0 * abs(at[2] - places[j][2]))
            if k + 1 in low and flat(at, places[k + 1]) < flat(places[k], places[k + 1]) and \
                    off_line(at, places[k:k + 2]) <= DECK_BESIDE:
                k += 1
            w = d["walk"] = {"name": name, "places": places, "at": k, "held": 0, "best": None}
        places = w["places"]
        while w["at"] < len(places) and flat(at, places[w["at"]]) <= DECK_AT and abs(at[2] - places[w["at"]][2]) <= DECK_HIGH:
            w["at"], w["held"], w["best"] = w["at"] + 1, 0, None
        if w["at"] < len(places):
            left = flat(at, places[w["at"]])
            if w["best"] is None or left < w["best"] - 0.1:
                w["best"], w["held"] = left, 0
            else:
                w["held"] += 1
            if w["held"] >= DECK_LEFT:
                self._row(second, "on board: place %d of the way to the %s not come to, %.2f from it: on past it" % (
                    w["at"] + 1, name, left), r)
                d["note"]["passed over"] += 1
                w["at"], w["held"], w["best"] = w["at"] + 1, 0, None
        if w["at"] >= len(places):
            d["walk"] = None
            return False
        goal = from_node(c["matrix"], places[w["at"]])
        left = flat(u, goal)
        reads = max(1, min(LEVEL_SEARCH_READS, int(round(left / max(self.rate_best, self.walk_rate, DECK_RATE)))))
        want, jump = math.radians(off(angles(r["direction"])[1], bearing(u, goal))), w["held"] >= DECK_HELD
        if at[2] - places[w["at"]][2] > DECK_HIGH:
            reads, jump = max(reads, DECK_DOWN), False
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)])] + (
                       [("press", ["a-button", "%dr" % WAY_JUMP])] if jump else []) +
                   [("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: on board, to the %s, place %d of %d (%d reads%s, %.2f to it)" % (
                       name, w["at"] + 1, len(places), reads, " with a jump" if jump else "", left), reads=reads, retreat=w)
        return True

    def deck_face(self, view, pad, now, second, r, name):
        """The view turned to the deck line NAME's place, and kept there."""
        place = (self.carrier["lines"].get(name) or self.carrier["lines"]["down"][-1:])[0]
        if not self.deck_aim(view, pad, now, second, r, name, 2.0 * DECK_AIM, place):
            return False
        return True

    def deck_aim(self, view, pad, now, second, r, name, most=DECK_AIM, place=None):
        """One push of the look stick, on both axes, toward the deck line
        NAME's place when the view is more than MOST degrees off it: True
        while it turns."""
        point = from_node(self.carrier["matrix"], place or self.carrier["lines"][name][0])
        rule, own = self.look_rule(second, pad), self.look_now()
        if rule is None or own is None:
            before = self.push
            self.turn_view(view, pad, now, second, r, point, "on board", "the %s" % name)
            return self.push is not before
        p, (pitch, yaw) = r["point"], own
        side = off(yaw, bearing(p, point))
        up = math.degrees(math.atan2(point[2] - p[2], max(flat(p, point), 0.3))) - pitch
        if max(abs(side), abs(up)) <= most:
            return False
        v, long = rule.push(side, up, LOOK_LEAST)
        a, b = rule.stick(*v)
        self.turns += 1
        self._push(view, pad, now, second, r, "aim", [
            ("stick", ["right", "%.3f" % (-a * self.turn_sign), "%.3f" % (
                b * (-1 if view.inverted else 1) * self.pitch_sign)]), ("stick", ["right", "0", "0"], "+%.3f" % long)],
            "the level: on board, the view to the %s (%.0f and %.0f degrees)" % (name, side, up), quick=True)
        return True

    def retreat_step(self, view, pad, now, second, r):
        """The retreat (above): True while it moves or stands the unit (the
        walk waits), False otherwise."""
        import math
        if not self.retreat_on:
            return False
        v, u = self.vital, r.get("unit centre")
        if u is None:
            return False
        if self.retreat is None:
            if self.running() and self.cover_near(u) is None and not self.kept.get("gives way"):
                return False            # (from a place with one out of sight near, on a run way too)
            if v is None or v["max shield"] <= 0.0 or v["shield"] >= LEVEL_SHIELD_LOW or \
                    second - v["second"] > 2.5 * LEVEL_VITALS_EVERY:
                return False
            if self.centre is not None and flat(u, self.centre) <= LEVEL_RETREAT_NEAR:
                if self.target is None:
                    self.no_back = second
                return False
            if self.retreat_quiet is not None and second < self.retreat_quiet:
                return False
            if self.fight_on and any(o["distance"] <= self.close_most(u) and self.in_sight(o) for o in self.enemies()):
                return False            # it follows a unit that walks away; the fight goes on
            if not self.begin_retreat(second, r, len(self.track) - 1):
                self.no_back = second
                return False
        rt = self.retreat
        if rt["stand"] is not None:
            why = None
            if v is not None and v["shield"] > rt.get("shown", 9.0) + 0.005:
                rt["rose"] = second
            rt["shown"] = v["shield"] if v is not None else rt.get("shown", 9.0)
            if v is not None and v["shield"] >= LEVEL_SHIELD_FULL:
                why = "the shield is full again (%.2f)" % v["shield"]
            elif second - rt["stand"] >= LEVEL_RETREAT_MOST:
                why = "stood %.0f s (the shield %s)" % (second - rt["stand"], "-" if v is None else
                                                       "%.2f" % v["shield"])
            elif v is not None and v["body"] <= rt["body"] - LEVEL_RETREAT_BODY and rt["from"] > 0:
                self._row(second, "the body fell to %.2f while standing: further back" % v["body"], r)
                rt["note"]["further"] = rt["note"].get("further", 0) + 1
                if self.begin_retreat(second, r, rt["from"] - 1, rt["note"]):
                    return True
                why = "no place further back"
            elif v is not None and second - max(rt["stand"], rt.get("rose", rt["stand"])) >= LEVEL_RETREAT_FILL:
                self._row(second, "the shield has not risen for %.0f s while standing (%.2f): further back" % (
                    LEVEL_RETREAT_FILL, v["shield"]), r)
                rt["note"]["further"] = rt["note"].get("further", 0) + 1
                if self.begin_retreat(second, r, rt["from"] - 1 if rt["cover"] is None else len(self.track) - 1,
                                      rt["note"]):
                    return True
                why = "no place further back"
            if why is None:
                return True
            self.end_retreat(why, second, r)
            return False
        if v is not None and v["shield"] >= LEVEL_SHIELD_FULL and rt["note"]["pushes"] and \
                second - v["second"] <= 2.5 * LEVEL_VITALS_EVERY and \
                not any(o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o) for o in self.enemies()):
            # (one run's unit walked back for 60 s with its shield whole again and nobody near)
            self.end_retreat("the shield is full again (%.2f), on the way back" % v["shield"], second, r)
            return False
        places = rt["places"]
        while rt["at"] < len(places) and flat(u, places[rt["at"]]) <= WAY_AT + 0.15:
            rt["walked"].append(places[rt["at"]])
            rt["at"], rt["tries"] = rt["at"] + 1, 0
        if rt["at"] < len(places) and rt["tries"] >= self.pushes_most(rt, flat(u, places[rt["at"]])):
            rt["at"], rt["tries"] = rt["at"] + 1, 0
            rt["note"]["passed over"] += 1
        if rt["at"] >= len(places):
            rt["stand"] = second
            rt["note"]["stood at"] = self.frame_place(u)
            self._row(second, "the retreat: back %.1f along the track; standing until the shield is full" %
                      rt["note"]["back"], r)
            return True
        goal = places[rt["at"]]
        left = flat(u, goal)
        rate = max(self.rate_best, self.walk_rate, 0.01)
        reads = max(2, min(LEVEL_SEARCH_READS, int(round(left / rate))))
        want = math.radians(off(angles(r["direction"])[1], bearing(u, goal)))
        rt["tries"] += 1
        rt["note"]["pushes"] += 1
        self.walks += 1
        # (the view stays on the enemies, so one it is on is fired at meanwhile)
        hand, yaw = self.in_hand(), angles(r["direction"])[1]
        hold = self.fight_on and hand is not None and hand["loaded"] > 0 and not self.pulls(hand) and any(
            o["distance"] <= LEVEL_THROW_FAR and abs(off(yaw, bearing(r["point"], o["at"]))) <= LEVEL_FIGHT_AIM and
            not self.ally_between(r["point"], o) for o in self.enemies())
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                    ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: the retreat, place %d of %d back along the track (%d reads, %.2f to it)" % (
                       rt["at"] + 1, len(places), reads, left), reads=reads, retreat=rt, hold=hold)
        return True

    def track_back(self, last):
        """The track's places from number LAST back, without its loops: from
        each on to the one before the first time the unit was there
        (LEVEL_TRACK_LOOP)."""
        k = last
        while k >= 0:
            p = self.track[k]["at"]
            k = next((j for j in range(k) if flat(self.track[j]["at"], p) <= LEVEL_TRACK_LOOP and
                      abs(self.track[j]["at"][2] - p[2]) <= LEVEL_TRACK_LOOP), k)
            yield k
            k -= 1

    def way_back(self, u):
        """The kept way's places behind the unit, from the one nearest it back, for LEVEL_RETREAT_WAY: (places, length)."""
        path, length, prev, k = [], 0.0, u, self.kept
        been = k["places"][:k["at"]] if k is not None else []
        near = min(range(len(been)), key=lambda j: math.dist(been[j], u)) if been else -1
        for q in reversed(been[:near + 1]):
            if length >= LEVEL_RETREAT_WAY:
                break
            length, prev = length + flat(prev, q), q
            path.append(q)
        return path, length

    def back_path(self, u, last, cover):
        """Where a retreat from the track's place LAST would lead: (places, length, the track's place it ends at), or None
        with nothing LEVEL_RETREAT_MIN or more back. COVER: the way file's places to one out of sight, or None."""
        path, length, prev, choice = [], 0.0, u, None
        if cover is not None:
            # By the way file's places to the one out of sight
            path, choice = [frame_to_world(self.frame, q) for q in cover["places"]], 0
            if flat(u, path[-1]) <= LEVEL_COVER_AT:
                path = path[-1:]
            length = sum(flat(p, q) for p, q in zip([u] + path, path))
        for k in self.track_back(min(last, len(self.track) - 1)) if cover is None else ():
            p = self.track[k]["at"]
            length += flat(prev, p)
            prev = p
            path.append(p)
            if length >= LEVEL_RETREAT_MIN and self.track[k]["full"]:
                choice = k
                break
        if choice is None:
            if not path or length < LEVEL_RETREAT_MIN:
                # a short track (it begins anew at a jump or a fall): by the way the unit came
                path, length = self.way_back(u)
                if not path or length < LEVEL_RETREAT_MIN:
                    return None
            choice = 0
        return path, length, choice

    def begin_retreat(self, second, r, last, note=None):
        """A retreat along the track from its place LAST back: True when
        there is a place LEVEL_RETREAT_MIN or more back."""
        u = r["unit centre"]
        cover = self.cover_near(u) if note is None else None
        got = self.back_path(u, last, cover)
        if got is None:
            return False
        path, length, choice = got
        v = self.vital or {}
        if note is None:
            note = {"run second": round(second, 1), "shield": v.get("shield"), "body": v.get("body"),
                    "place": self.frame_place(u), "others within": v.get("others within"),
                    "nearest": (v.get("nearest") or [None])[0], "back": 0.0, "places": 0, "pushes": 0,
                    "passed over": 0, "stood at": None, "ended": None, "to": None,
                    "answering": None if self.target is None else list(self.target)}
            if len(self.retreats) < LEVEL_RETREATS_KEPT:
                self.retreats.append(note)
        note["back"] = round(note["back"] + length, 1)
        note["places"] += len(path)
        if cover is not None:
            note["cover"] = cover["volume"]
        walked = self.retreat["walked"] if self.retreat is not None else []
        self.retreat = {"places": path, "at": 0, "tries": 0, "stand": None, "from": choice,
                        "body": v.get("body", 1.0), "note": note, "walked": walked,
                        "cover": None if cover is None else cover["volume"]}
        self.sally = None
        self._row(second, "the shield is %.2f (body %.2f): the retreat goes back %.1f %s (%d places)%s" % (
            v.get("shield") or 0.0, v.get("body") or 0.0, length, "along the track" if cover is None else
            "to the place out of sight", len(path),
            "" if not v.get("nearest") else "; the nearest unit of another team %.1f away" % v["nearest"][0][0]), r)
        return True

    def end_retreat(self, why, second, r):
        """The retreat is over: the walk goes on (a kept way joined again
        at its place nearest the unit)."""
        rt, self.retreat = self.retreat, None
        if rt is None:
            return
        rt["note"]["ended"], rt["note"]["to"] = why, round(second, 1)
        self._row(second, "the retreat ends: %s; the walk goes on" % why, r)
        # a retreat that did not bring the shield back: none again for a while (the walk goes on as it is)
        self.retreat_quiet = None if why.startswith("the shield is full") else second + LEVEL_RETREAT_MOST
        self.blocked, self.no_gain = 0, 0
        self.goal_best, self.goal_best_at = None, second
        k = self.kept
        if k is None and rt.get("cover") is not None and self.target is None and len(rt["places"]) > 1:
            self.sally = {"places": [list(q) for q in reversed(rt["places"][:-1])], "at": 0, "tries": 0}
        if k is not None and len(rt["walked"]) > 1 and (k["at"] >= len(k["places"]) or flat(
                rt["walked"][0], k["places"][k["at"]]) <= LEVEL_TRACK_GAP):
            # Forward again along the places it went back by
            # (the way's nearest place may lie behind a wall from here,
            # and a walk pushed at a place 11.6 away)
            forward = [list(q) for q in reversed(rt["walked"][:-1])]
            k["places"] = k["places"][:k["at"]] + forward + k["places"][k["at"]:]
            k["runs"] = k["runs"][:k["at"]] + [False] * len(forward) + k["runs"][k["at"]:]
            if k.get("hows"):
                k["hows"] = k["hows"][:k["at"]] + ["walk"] * len(forward) + k["hows"][k["at"]:]
            k["fails"], k["backs"] = 0, 0
            k["note"]["places"] = len(k["places"])
            k["note"]["again after a retreat"] = k["note"].get("again after a retreat", 0) + len(forward)
        elif k is not None and r is not None and r.get("unit centre") is not None:
            u = r["unit centre"]
            near = [(flat(u, q), j) for j, q in enumerate(k["places"]) if abs(u[2] - q[2]) <= WAY_HIGH]
            if near:
                d, j = min(near)
                if d <= WAY_JOIN:
                    k["at"], k["fails"], k["backs"] = j, 0, 0
                    k["note"]["rejoined"] = k["note"].get("rejoined", 0) + 1

    def watch_value(self, spec):
        """One value through the run's watcher by a watch's spec; None
        when there is no watcher or the value cannot be read."""
        if self.watcher is None or getattr(self.watcher, "mem", None) is None:
            return None
        parsed = watch_specs([spec])[0]
        return self.watcher.value(parsed[0]) if parsed else None

    def structure_now(self):
        """The index of the level's current structure; None when it is
        not read or there is none."""
        v = self.watch_value(STRUCTURE_NOW)
        return None if v is None or v == VOLUME_NONE else v

    def structure_rows(self):
        """The level's table of structure changes: [{row, volume, from,
        to}], the rows that can be read."""
        count = self.watch_value(STRUCTURE_COUNT)
        if count is None or not 0 < count <= 0x1000:
            return []
        rows = []
        for k in range(min(count, STRUCTURE_MOST)):
            row = {"row": k}
            for name, at in STRUCTURE_FIELDS:
                row[name] = self.watch_value(STRUCTURE_ROWS % (STRUCTURE_ROW * k + at))
            if all(row[name] is not None for name, _ in STRUCTURE_FIELDS):
                rows.append(row)
        return rows

    def structure_waits(self, threads, second):
        """The structure changes to go for while a thread waits on the
        level's structure index (a sleep until whose condition calls a
        LEVEL_GO_ON function): [(script, volume, row, first)] for the
        table's rows of the current structure, those that lead toward the
        index the wait compares with before the others; FIRST: the script
        is one a stand ended for (its changes come before the other
        scripts' volume waits). [] when no thread waits so, or the index
        or the table is not read."""
        waiting = []
        for idx, script, fi, expr, sleep, chain in threads:
            if LEVEL_SLEEP_UNTIL in chain and expr_calls(expr) & set(LEVEL_GO_ON):
                waiting.append((script not in self.go_on, script, structure_wanted(expr)))
        if not waiting:
            return []
        now_at = self.structure_now()
        if now_at is None:
            return []
        table = self.structure_rows()
        if not self.tables or self.tables[-1]["now"] != now_at or self.tables[-1]["rows"] != len(table):
            if len(self.tables) < 40:
                self.tables.append({"run second": round(second, 1), "now": now_at, "rows": len(table),
                                    "table": [[r["volume"], r["from"], r["to"]] for r in table],
                                    "waiting": sorted(set(w[1] for w in waiting))})
            self._row(second, "the level's structure index is %d; its table of structure changes has %d rows "
                              "(volume, from, to): %s" % (now_at, len(table), ", ".join(
                                  "%d %d %d" % (r["volume"], r["from"], r["to"]) for r in table[:24]) or "-"), None)
        # Not for a wait the index answers already (a slow run's
        # threads, read just before the change, had script 341 ask for the 0
        # that was there, and the answer went for the row on to 3)
        waiting = sorted(w for w in waiting if w[1:] not in [
            (t[1], now_at) for t in threads if t[3] and LEVEL_EQUAL in expr_calls(t[3])])
        if not waiting:
            return []
        late, script, wanted = waiting[0]
        rows = [r for r in table if r["from"] == now_at and r["to"] not in (now_at, VOLUME_NONE) and
                r["volume"] != VOLUME_NONE]
        # Not back to a structure the answer's own change left
        # (after volume 0 changed it from 0 to 2, a script that
        # waits on the index in a loop asked for 0 again, and the answer
        # went for the row back by volume 2, 25.5 away, before the new
        # scripts' waits for volumes 15 and 16)
        # But the way back is the level's own next step once every
        # script seen at a volume's wait since that change has come to its
        # end or waits on the index itself (port/play: script
        # 344 does so once its waves are over and the door to volume 2 is
        # let open)
        # A run from a kept save has seen no change of its own;
        # there every row counts as one back, unless the unit is by the own
        # places of the file's way to its volume already (a run from a save
        # before volume 45 went for volume 2 from 16's box, at a shut door,
        # while script 344 waited for a squad)
        back = [r for r in rows if (r["to"] in self.structures_left or (
            self.resumed and self.unit_at is not None and self.ways and not self.ways_off and
            r["volume"] in self.ways["ways"] and
            self.way_near(r["volume"], None, self.unit_at) is None)) and not self.back_open(r["to"])]
        for r in back:
            if (script, r["row"]) not in self.backs_noted:
                self.backs_noted.add((script, r["row"]))
                self._row(second, "script %d waits for the structure index %s: row %d (volume %d, %d to %d) leads "
                                  "back to a structure the %s left, and is not gone for" % (
                                      script, "?" if wanted is None else wanted, r["row"], r["volume"],
                                      r["from"], r["to"], "answer's own change" if r["to"] in self.structures_left
                                      else "run before the save"), None)
        rows = [r for r in rows if r not in back]

        def away(r):
            return 0 if wanted is None or abs(r["to"] - wanted) < abs(now_at - wanted) else 1
        rows.sort(key=lambda r: (away(r), r["row"]))
        return [(script, r["volume"], dict(r, wanted=wanted, away=away(r)), not late) for r in rows]

    def back_open(self, to):
        """Whether the structure TO, which a change of the answer's own
        left, may be gone back to: at least one script was
        first seen at a volume's wait since that change, and none seen at
        one since it still runs or waits for anything but the structure
        index. (Scripts last seen at one before the change do not count:
        in one batch of runs one of the level before, read as that level ended, kept
        the row back shut for good.)"""
        since = self.structures_left.get(to, -1)
        if not any(at > since for at in self.volume_scripts.values()):
            return False
        return all(self.waiting_now.get(s, "finished") in ("structure", "finished")
                   for s, at in self.volume_seen.items() if at > since)

    def forget_volumes(self, gt):
        """The scripts first seen at a volume's wait after the game time
        GT, forgotten: the game went back to GT (a set back, or the next
        level's own clock)."""
        self.volume_scripts = dict((k, at) for k, at in self.volume_scripts.items() if at <= gt)
        self.volume_seen = dict((k, min(at, gt)) for k, at in self.volume_seen.items() if k in self.volume_scripts)

    def note_frame(self, second, r):
        """The run's own read of the player's start, for a way file's
        places: the first two reads in a row of the player's own view
        with the unit's centre within WAY_SETTLED and the view's turn
        within WAY_SETTLED degrees of each other (the first read of a
        level's play can still have the view its default way). It is the frame when the file gives no start line;
        with one it is only compared, in the report. True once read."""
        if self.frame_read is not None:
            return True
        now_ = (list(r["unit centre"]), angles(r["direction"])[1], r["second"])
        last, self.frame_last = self.frame_last, now_
        if last is None or now_[2] <= last[2] or flat(last[0], now_[0]) > WAY_SETTLED or \
                abs(off(last[1], now_[1])) > WAY_SETTLED:
            return False
        import math
        self.frame_read = (now_[0], now_[1])
        if self.frame is None:
            self.frame, self.frame_from = (now_[0], math.radians(now_[1])), "the run's first settled read"
            self._row(second, "the player's start frame, for the way file's places: the unit's centre and a view "
                              "turned %.1f degrees, as first read settled" % now_[1], None)
        else:
            there = world_to_frame(self.frame, now_[0])
            self._row(second, "the player's start frame is the way file's; the run's first settled read of the "
                              "player is at %.2f %.2f %.2f in it, its view %.1f degrees from the frame's" % (
                                  there[0], there[1], there[2], off(math.degrees(self.frame[1]), now_[1])), None)
        return True

    def ways_here(self, count):
        """The way file's lines when they are for this level (its count
        of trigger volumes COUNT is the file's, or the file names none),
        else None, with a row the first time."""
        if not self.ways or self.ways_off:
            return None
        level = self.ways.get("level")
        if level is not None and count is not None and count != level:
            if self.turn_ways(count):
                return self.ways
            self.ways_off = "the way file is for a level of %d trigger volumes, this one has %d" % (level, count)
            self._row(self.last_second, "%s: its ways are not used" % self.ways_off, None)
            return None
        return self.ways

    def goals(self):
        """The way file's "goals" lines for the level the unit is in:
         the volumes its story leads through, in order, each a list of
        those any one of which will do; [] when it has none. The fourth
        level's scripts ask for some 20 volumes at a time, most of them
        never on the way (a box a unit can only be thrown into was the
        nearest, and earlier runs pushed at the wall under it to their
        end): with goals only their waits are gone for, by their order and
        not by the distance."""
        return self.ways.get("goals") or [] if self.ways and not self.ways_off else []

    def plan_place(self, text):
        """What one end of a line of PLAN_ASK names: a trigger volume's
        number, or X,Y,Z in the way file's frame."""
        nums = [float(x) for x in text.split(",")]
        if len(nums) == 3:
            return {"to": frame_to_world(self.frame, nums)}
        if len(nums) != 1:
            raise ValueError(text)
        b = self.read_box(int(nums[0]))
        box = dict((k, b.get("volume " + k)) for k in ("position", "forward", "up", "extents"))
        if None in box.values():
            raise ValueError("volume %s cannot be read" % text)
        return {"box": box}

    def answer_plans(self, second):
        """Ways asked for from outside: a file PLAN_ASK in the
        run's folder, a line for each, "FROM TO" (a volume's number or
        X,Y,Z in the way file's frame; FROM may be "here"). What the planner
        answers is a line each of PLAN_TOLD, in the frame, ready for a way
        file: a level is planned so before a unit has walked it."""
        if self.plan_ask is None or self.planner is None or self.frame is None or self.unit_at is None:
            return
        told = []
        if os.path.exists(self.plan_ask):
            with open(self.plan_ask) as f:
                lines = [line.split() for line in f if line.strip()]
            os.unlink(self.plan_ask)
            for words in lines[:PLAN_ASKS]:
                try:
                    start, goal = words
                    at = {"to": list(self.unit_at)} if start == "here" else self.plan_place(start)
                    if "box" in at:
                        b = at["box"]
                        at = {"to": volume_centre(b["position"], b["forward"], b["up"], b["extents"])}
                        at["to"][2] = b["position"][2] + 0.6 if len(b["position"]) > 2 else at["to"][2]
                    number = self.planner.ask(dict(self.plan_place(goal), **{"from": at["to"]}))
                    if number is None:
                        raise ValueError(self.planner.problem)
                    self.plan_asked.append((number, " ".join(words)))
                except (ValueError, TypeError) as e:
                    told.append("%s: not asked (%s)" % (" ".join(words), e))
        for number, words in list(self.plan_asked):
            a = self.planner.take(number)
            if a is None:
                continue
            self.plan_asked.remove((number, words))
            told.append("%s: %s; %s long, %s s: %s" % (
                words, "whole" if a.get("whole") else "%s, %s short of it" % (a.get("why"), a.get("left")),
                a.get("length"), a.get("seconds"), "  ".join(
                    "%.2f %.2f %.2f%s" % (tuple(self.frame_place(q[:3])) + ("" if q[3] == "walk" else " (%s)" % q[3],))
                    for q in a.get("way") or [])))
        if told:
            with open(os.path.join(os.path.dirname(self.plan_ask), PLAN_TOLD), "a") as f:
                f.write("".join(line + "\n" for line in told))

    def tell_goals(self, second):
        """Where the goals' boxes and those that change the structure are, in
        the way file's frame: a row for each, once a level."""
        if self.goals_told or self.frame is None or not self.goals():
            return
        self.goals_told = True
        rows = [("volume %d changes the structure from %d to %d" % (r["volume"], r["from"], r["to"]), r["volume"])
                for r in self.structure_rows()]
        for name, vol in rows + [("goal %d, volume %d" % (k + 1, v), v) for k, g in enumerate(self.goals()) for v in g if
                          not isinstance(v, str)]:
            b = self.read_box(vol)
            at = [b.get("volume " + k) for k in ("position", "forward", "up", "extents")]
            if None in at:
                continue
            c = self.frame_place(volume_centre(*at))
            self._row(second, "%s: its middle at %.1f %.1f %.1f, %s" % (
                name, c[0], c[1], c[2], " by ".join("%.1f" % e for e in at[3])), None)

    def goal_rank(self, vol):
        """Which of the goals volume VOL is of, from 0; None for none."""
        for k, group in enumerate(self.goals()):
            to, by = structure_goal(group)
            if vol in group or (to is not None and by in (None, vol) and any(
                    r["volume"] == vol and r["to"] == to for r in self.structure_rows())):
                return k
        return None

    def goals_stood_in(self, at, tests, r):
        """The rank of the last goal done, AT (None: none) or later: a goal
        whose box holds the unit, that no script asks for while one asks for
        a later goal, is done too (one run came into 89 after an
        enemy before the scripts asked for it, that wait passed between two
        reads, and the unit stood there with 85 asked for)."""
        at, goals = -1 if at is None else at, self.goals()
        asked = set(w[1] for w in self.goal_waits(tests) if w not in self.passed and w not in self.left)
        u = r.get("unit centre") if r else None
        while u is not None and at + 1 < len(goals) and any((self.goal_rank(v) or 0) > at + 1 for v in asked) and \
                not any(v in asked for v in goals[at + 1]):
            for v in goals[at + 1]:
                b = self.read_box(v) if isinstance(v, int) else {}
                parts = [b.get("volume " + k) for k in ("position", "forward", "up", "extents")]
                if all(x is not None for x in parts) and volume_inside(u, *parts)[0]:
                    break
            else:
                break
            at += 1
            self._row(r["second"], "the unit stands in volume %d, and no script asks for it any more while one asks for a "
                                   "later goal: that goal is done" % v, r)
        return at

    def goal_waits(self, waits):
        """Those of WAITS [(script, volume)] that are for a goal; all of
        them in a level without goals. A goal of a "once" line is over with its own pass or with that of a later one:
        a run from a save made after it has not seen it pass, and walked back to it."""
        goals, once = self.goals(), (self.ways.get("once") or ()) if self.ways else ()
        far = max([k for k, g in enumerate(goals) if any(v in g for _, v in self.passed)] or [-1])
        went = [v for k, g in enumerate(goals[:far + 1]) for v in g if v in once and (k < far or any(q == v for _, q in self.passed))]
        went += [v for v in (self.ways.get("overs") or {}) if v in [w[1] for w in waits or []] and self.is_over(v)] if goals else []
        return [w for w in waits or [] if w[1] not in went and any(w[1] in g for g in goals)] if goals else list(waits or [])

    def is_over(self, vol):
        """A way file's "over" line on volume VOL: whether the level's script globals tell that its story is past it (a script
        may ask for it still, and a run from a save has not seen it pass)."""
        rule = self.ways["overs"][vol]
        values = [self.watch_value(script_global_spec(g)) for g, _, _ in rule["tests"]]
        return all(v is not None and ((v & 0xff) == n) == (how == "is") for v, (_, how, n) in zip(values, rule["tests"]))

    def goal_change(self, threads):
        """The way file's next structure among the goals ("sN"), as a wait
        for the row of the level's table that leads there from the current
        one: (rank, script, volume, row), or None when the level is there
        or past it. The script is one that reads the index now. A level that
        goes back to a structure it has left names the volume ("sN/V"): that
        change is gone for in its turn, straight after the goal before it, or
        with the unit by the file's way to V, and not once a later goal is done."""
        now_at = self.structure_now()
        if now_at is None:
            return None
        goals = self.goals()
        done = max([k for k, g in enumerate(goals) if any(v in g for _, v in self.passed)] or [-1])
        for k, group in enumerate(goals):
            to, by = structure_goal(group)
            if to is None or (to <= now_at if by is None else to == now_at or k < done or (
                    k != done + 1 and (self.unit_at is None or by not in self.ways["ways"] or
                                       self.way_near(by, None, self.unit_at) is None))):
                continue
            for r in self.structure_rows():
                if r["from"] == now_at and (now_at < r["to"] <= to if by is None else (r["to"], r["volume"]) == (to, by)):
                    asks = [t[1] for t in threads or [] if t[3] and expr_calls(t[3]) & set(LEVEL_GO_ON)]
                    return (k, asks[0] if asks else -1, r["volume"], dict(r, wanted=to, away=0))
            if by is None:
                return None
        return None

    def turn_ways(self, count):
        """The way file for a level of COUNT trigger volumes taken up, when
        one of those given is, and its start line's frame with
        it, or the run's own read of the start when it has none. True when
        there is one."""
        import math
        for w in self.ways_all:
            if w.get("level") == count and w is not self.ways:
                self.ways, self.ways_off, self.goals_told = w, None, False
                st = w.get("start")
                self.frame, self.frame_from = ((list(st[:3]), math.radians(st[3])), "the way file's start line") \
                    if st else (None, None)
                self.frame_read, self.frame_last, self.frame_first = None, None, None
                self.frame_over = self.resumed
                self._row(self.last_second, "a level of %d trigger volumes: the way file %s is used from here on" % (
                    count, w.get("file")), None)
                return True
        return False

    def held(self, script, vol, count, second):
        """A way file's hold on the walk to volume VOL: True while its
        tests of the level's script globals (each one's low byte: the
        level's flags are one byte) do not all read as asked and the hold
        has lasted less than its most. The player stands meanwhile."""
        ways = self.ways_here(count)
        hold = ways["holds"].get(vol) if ways else None
        if hold is None or (script, vol) in self.held_done:
            return False
        h = self.hold
        if h is None or (h["script"], h["volume"]) != (script, vol) or h["to"] is not None:
            h = self.hold = {"script": script, "volume": vol, "from": round(second, 1), "to": None, "why": None,
                             "most": hold["most"], "tests": ["global %d %s %d" % t for t in hold["tests"]],
                             "read": None}
            if len(self.holds) < 40:
                self.holds.append(h)
            self._row(second, "script %d waits for volume %d: the way file holds the walk until %s (%.0f s at "
                              "most); standing" % (script, vol, " and ".join(h["tests"]), hold["most"]), None)
        values, ok = [], True
        for g, how, n in hold["tests"]:
            v = self.watch_value(script_global_spec(g))
            v = None if v is None else v & 0xff
            values.append(v)
            ok = ok and v is not None and ((v == n) if how == "is" else (v != n))
        if values != h["read"]:
            h["read"] = values
        why = None
        if ok:
            why = "its globals read as asked (%s)" % ", ".join("-" if v is None else str(v) for v in values)
        elif second - h["from"] >= hold["most"]:
            why = "held %.0f s (its globals read %s)" % (second - h["from"], ", ".join(
                "-" if v is None else str(v) for v in values))
        if why is None:
            return True
        h["to"], h["why"] = round(second, 1), why
        self.held_done.add((script, vol))
        self._row(second, "the hold on volume %d ends: %s" % (vol, why), None)
        return False

    def reread_ways(self, second):
        """The way file read again when it has changed since it was read:
        a way learnt from one run can be given to another that
        is still on its way there. Read between two waits, and while a search
        goes on; a volume gone for that is none of the goals any
        more is given up. A file that cannot be read, or is no way file,
        leaves the ways as they are."""
        path = self.ways.get("path") if self.ways else None
        if path is None:
            return
        try:
            changed = os.stat(path).st_mtime_ns
            if changed == self.ways["changed"]:
                return
            self.ways["changed"] = changed
            new = read_ways(path)
        except (OSError, ValueError) as e:
            self._row(second, "the way file changed and is not used (%s): the ways as read before" % e, None)
            return
        told = sorted(v for v in set(new["ways"]) | set(self.ways["ways"])
                      if new["ways"].get(v) != self.ways["ways"].get(v))
        self.ways_all = [new if w is self.ways else w for w in self.ways_all]
        self.ways = new
        self.rereads.append([round(second, 1), told])
        self._row(second, "the way file changed and is read again: ways to volume%s %s new or changed" % (
            "" if len(told) == 1 else "s", ", ".join(str(v) for v in told) or "-"), None)
        if self.target is not None and self.index in told:
            # (the wait gone for now: its planned ways are asked for anew, round what the file says to avoid, and the
            # file's own way is joined where the search brings the unit to it)
            self.plan_tries.pop(self.target, None)
            self.search_joins.pop(self.target, None)
        if self.target is not None and self.kept is None and self.goals() and self.goal_rank(self.index) is None:
            # (one run went for one of two goals and searched under its box, in the air, for 140 s; the other
            # was named in the file meanwhile and never read)
            self._row(second, "volume %d is no goal of the way file any more: another wait is gone for" % self.index, None)
            self.end_search("the volume is no goal any more", second)
            self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0

    def too_early(self, script, vol, second):
        """A way file's "after" line on volume VOL: True while
        its tests of the level's script globals do not all read as asked,
        for its most seconds from the first such read on. That wait is then
        not gone for, whatever others are. A volume the answer has passed
        is early for no script (one run's ucrtbase image stood 6
        minutes, past volume 46, for a second script that asked for volume
        16 later, the global reset by then), nor once a set back to a
        later tick has made its wait forgotten (one run stood so
        for the same one)."""
        rule = (self.ways.get("afters") or {}).get(vol) if self.ways and not self.ways_off else None
        if rule is None or vol in self.went or vol in [v for _, v in self.passed] or self.past_by_way(vol):
            return False
        values = [self.watch_value(script_global_spec(g)) for g, _, _ in rule["tests"]]
        values = [None if v is None else v & 0xff for v in values]
        ok = all(v is not None and ((v == n) if how == "is" else (v != n))
                 for v, (_, how, n) in zip(values, rule["tests"]))
        note = self.early.get((script, vol))
        if note is None:
            if ok:
                return False
            note = self.early[(script, vol)] = {
                "script": script, "volume": vol, "from": round(second, 1), "to": None, "why": None,
                "tests": ["global %d %s %d" % t for t in rule["tests"]], "most": rule["most"]}
            if len(self.earlies) < 40:
                self.earlies.append(note)
            self._row(second, "script %d waits for volume %d: too early by the way file until %s (%.0f s at most); "
                              "the other waits first" % (script, vol, " and ".join(note["tests"]), rule["most"]), None)
        if note["to"] is None and (ok or second - note["from"] >= rule["most"]):
            note["to"], note["why"] = round(second, 1), "its globals read as asked" if ok else "waited %.0f s" % (
                second - note["from"])
            self._row(second, "the wait for volume %d may be gone for: %s" % (vol, note["why"]), None)
        return note["to"] is None

    def past_by_way(self, vol):
        """Whether a run from a kept save that has passed no wait yet stands
        past volume VOL: nearer to the own places of a way that
        leads on from VOL's (within WAY_JOIN) than to any of VOL's own."""
        u, ways = self.unit_at, self.ways
        if not self.resumed or self.passed or not ways or self.ways_off or self.frame is None or u is None:
            return False

        def near(v):
            got = [flat(u, w) for w in (frame_to_world(self.frame, q) for q in ways["ways"].get(v) or ())
                   if abs(u[2] - w[2]) <= WAY_HIGH]
            return min(got) if got else 1e9
        on = [near(v) for v in ways["ways"] if v != vol and vol in self.linked_way(v, ways)[1]]
        return bool(on) and min(on) <= WAY_JOIN and min(on) < near(vol)

    def walk_onward(self, second, r):
        """A way file's "onward" line: the way to another volume
        begun during the stand for the script whose wait passed last, once
        for each stand."""
        stand = self.stands[-1] if self.stands and self.stands[-1]["to"] is None else None
        rules = (self.ways.get("onwards") or {}) if self.ways and not self.ways_off else {}
        if stand is None or not rules or not self.passed or self.kept is not None or stand.get("onward") or \
                self.passed[-1][0] != stand["script"] or self.chained is not None:
            return                  # (a way on begun in the box is not walked a second time)
        vol, seconds = rules.get(self.passed[-1][1], (None, 0.0))
        if vol is None or second - stand["from"] < seconds:
            return
        stand["onward"] = vol
        self.end_hunt("the way on is walked", second)
        self._row(second, "the stand after volume %d has lasted %.0f s: the way file's way to volume %d is walked "
                          "meanwhile" % (self.passed[-1][1], second - stand["from"], vol), r)
        self.begin_way(vol, self.read_box(vol).get("volume count"), second, r, on=True)

    def hurrying(self, second):
        """Whether the unit is in, or just past, the box of a volume whose way
        on is walked at once, the next way not begun: no fight is
        begun there with an enemy further than LEVEL_RUN_NEAR, for
        WAY_HURRY seconds at most."""
        rules = (self.ways.get("onwards") or {}) if self.ways and not self.ways_off else {}
        if not rules or self.hop is None or self.kept is not None:
            return False
        if self.target is not None and self.change is None:
            since = self.hop.get("through at")
        elif self.target is not None:
            # a structure change by such a volume: from the end of the way
            # to it on (a fight of 20 to 60 s in volume 2's box kept the
            # change, made at once, from being noticed, and cost the shield)
            way = self.kept_notes[-1] if self.kept_notes else None
            since = self.hop.get("inside at")
            if since is None and way is not None and way["volume"] == self.index:
                since = way["to"]
            if rules.get(self.index, (None, 1.0))[1] > 0.0:
                since = None
        else:
            since = self.hop.get("passed at") if self.passed and rules.get(self.passed[-1][1], (None, 1.0))[1] <= 0.0 \
                else None
        return since is not None and second - since < WAY_HURRY

    def walk_through(self, second, r):
        """The unit has come into the box of the wait gone for, and the way
        file's "onward" line for it gives 0 seconds: the way on
        is begun at once, once for each wait gone for, not when the wait is
        seen gone some seconds later (four of the units that came to the
        end of the way to volume 17 were killed in those seconds). True
        when it is."""
        rules = (self.ways.get("onwards") or {}) if self.ways and not self.ways_off else {}
        vol, seconds = rules.get(self.index, (None, 0.0))
        if vol is None or seconds > 0.0 or self.change is not None or self.target in self.outs or \
                self.hop.get("through") is not None:
            return False
        self.hop["through"], self.hop["through at"] = vol, round(second, 1)
        self._row(second, "in volume %d's box: the way file's way on to volume %d is walked at once" % (
            self.index, vol), r)
        self.begin_way(vol, (self.box or {}).get("volume count"), second, r, on=True)
        if self.kept is None:
            return False
        self.kept["through"] = self.index
        return True

    def way_on_again(self, tests, second, r):
        """Nothing to go for on a level with goals, for WAY_NOTHING seconds:
        the save a set back or a run went back to may lie past the wait of a
        volume whose way on is walked at once, or that way on was broken off,
        and the next wait may come only further along it. So the way on
        with a place nearest the unit is joined, each once for a set back,
        and none to a goal behind the last one passed. True when one is."""
        rules = (self.ways.get("onwards") or {}) if self.ways and not self.ways_off else {}
        self.nothing = second if self.nothing is None else self.nothing     # (fights in between count too)
        if not rules or not self.goals() or self.kept is not None or self.retreat is not None or \
                second - self.nothing < WAY_NOTHING:
            return False
        near, done = [], max([self.goal_rank(v) or 0 for _, v in self.passed] or [-1])
        for vol, (to, seconds) in rules.items():
            rank = self.goal_rank(to)
            if rank is not None and rank <= done:
                continue            # (a goal that is done, or lies before one that is: that way leads back)
            if seconds <= 0.0 and to not in self.on_again and vol not in [v for _, v in tests or []]:
                count = self.read_box(to).get("volume count")
                far = self.way_near(to, count, r.get("unit centre"))
                if far is None:         # (still on the last places of the way before it)
                    far = self.way_near(vol, count, r.get("unit centre"))
                if far is not None:
                    near.append((far, to, vol, count))
        if not near:
            return False
        far, to, vol, count = min(near)
        self.on_again.add(to)
        self._row(second, "nothing to go for, and the way on from volume %d to volume %d is %.2f away: walked" % (
            vol, to, far), r)
        self.begin_way(to, count, second, r, on=True)
        if self.kept is None:
            return False
        self.kept["through"] = vol
        return True

    def follow_through(self, view, pad, now, second, r):
        """One push along a way on that was begun in a box; at its end on by
        the next one, when the volume it leads to has a line of 0 seconds
        too (a unit came by 42's box to the end of the way to 17
        with 42's wait still the one gone for, and stood there). False
        once the last has ended."""
        k = self.kept
        if self.retreat_step(view, pad, now, second, r) or self.follow_way(view, pad, now, second, r):
            return True
        rules = (self.ways.get("onwards") or {}) if self.ways and not self.ways_off else {}
        vol, seconds = rules.get(k["volume"], (None, 0.0))
        self.chained = k["volume"]
        if vol is None or seconds > 0.0 or k["at"] < len(k["places"]):
            return False
        self._row(second, "at the end of the way to volume %d: on to volume %d at once" % (k["volume"], vol), r)
        self.begin_way(vol, None, second, r, on=True)
        if self.kept is None:
            return False
        self.kept["through"] = k["through"]
        if self.hop is not None:
            self.hop["through at"] = round(second, 1)
        return True

    def begin_stand_place(self, vol, count, second):
        """The way file's stand place for the wait of volume VOL, which
        has just passed: where the player is to stand while the script
        goes on (the level's device wait passes at some
        places of the box and not at others 0.3 away)."""
        self.stand_place = None
        ways = self.ways_here(count)
        place = (ways.get("stands") or {}).get(vol) if ways else None
        if place is None or self.frame is None:
            return
        note = {"volume": vol, "run second": round(second, 1), "from": None, "pushes": 0, "ended": None,
                "left": None}
        if len(self.stood_notes) < 40:
            self.stood_notes.append(note)
        self.stand_place = {"volume": vol, "place": frame_to_world(self.frame, place), "note": note}

    def end_stand_place(self, why, second, r):
        """The walk to a stand place is over (there, given up, or the
        stand ended)."""
        s = self.stand_place
        if s is None:
            return
        note, self.stand_place = s["note"], None
        note["ended"] = why
        if r is not None and r.get("unit centre") is not None:
            note["left"] = round(flat(r["unit centre"], s["place"]), 2)
        self._row(second, "the way file's stand place after volume %d: %s%s" % (
            s["volume"], why, "" if note["left"] is None else " (%.2f from it)" % note["left"]), r)

    def stand_walk(self, view, pad, now, second, r):
        """One push toward the way file's stand place while the unit is
        more than WAY_AT from it; False when none was made (the unit is
        there, the place is out of reach, or WAY_STAND_PUSHES were)."""
        import math
        s = self.stand_place
        if s is None or r.get("unit centre") is None:
            return False
        u, goal, note = r["unit centre"], s["place"], s["note"]
        left = flat(u, goal)
        if note["from"] is None:
            note["from"] = round(left, 2)
        why = None
        if left <= WAY_AT:
            why = "the unit stands there" if note["pushes"] else "the unit stands there already"
        elif abs(u[2] - goal[2]) > WAY_HIGH or left > WAY_JOIN:
            why = "out of reach (%.2f away, %.2f in height): the unit stands where it is" % (left, u[2] - goal[2])
        elif note["pushes"] >= WAY_STAND_PUSHES:
            why = "not there in %d pushes: the unit stands where it is" % note["pushes"]
        if why is not None:
            self.end_stand_place(why, second, r)
            return False
        rate = max(self.rate_best, self.walk_rate, 0.01)
        reads = max(1, min(LEVEL_SEARCH_READS, int(round(left / rate))))
        want = math.radians(off(angles(r["direction"])[1], bearing(u, goal)))
        note["pushes"] += 1
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                    ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: to the way file's stand place after volume %d (%d reads, %.2f to it)" % (
                       s["volume"], reads, left), reads=reads)
        return True

    door_hunted = None
    finish = frozenset()            # units with nothing left of their body that are to be struck all the same

    def door_holders(self, door):
        """The units that keep DOOR (of doors_near) open by the game's own count, but for the player's: [{index, kind, body,
        peace, from door}], the nearest to it first."""
        w, got = self.watcher, []
        mine = self.watch_value(PLAYER_UNIT_HANDLE)
        for idx, kind, obj in w.objects():
            raw = w.read_at(obj, UNIT_DEAD + 2)
            if raw is None or mine is not None and idx == mine & 0xffff:
                continue
            centre, radius = struct.unpack_from("<3f", raw, UNIT_CENTRE), struct.unpack_from("<f", raw, UNIT_CENTRE + 12)[0]
            away = math.dist(centre, door["centre"])
            if away > door["radius"] + max(0.0, radius) or struct.unpack_from("<H", raw, UNIT_DEAD)[0] >> UNIT_DEAD_BIT & 1:
                continue
            body, team = struct.unpack_from("<f", raw, OBJECT_VITALITY + 8)[0] if OBJECT_VITALITY + 12 <= len(raw) else 0.0, \
                w.read_at(obj + OBJECT_TEAM, 2)
            team, own = struct.unpack("<h", team)[0] if team else -1, (self.vital or {}).get("team")
            peace = self.watch_value(TEAMS_AT_PEACE % (TEAMS_AT_PEACE_AT + 2 * own)) if own is not None and \
                0 <= own < TEAMS else None
            got.append({"index": idx, "kind": kind, "body": body, "from door": away,
                        "peace": team == own or team < 0 or bool(peace is not None and team < TEAMS and peace >> team & 1)})
        return sorted(got, key=lambda o: o["from door"])
    holes_passed = 0

    def leave_door(self, view, pad, now, second, r):
        """In a volume's box whose wait goes on, with the unit itself in the reach of an open door: True while it goes on into
        the box, by the last places of the way file's way from the nearest on, to the first that is out of reach, else to the
        box's middle. A place that two pushes bring it no nearer to is passed over (something can stand in the middle)."""
        u, went = r["unit centre"], self.leaves.setdefault(self.target, {"pushes": 0, "by": None, "at": 0, "last": None})
        count = went["pushes"]
        if self.inside_since is None or r["second"] - self.inside_since < DOOR_LEAVE_AFTER or count >= DOOR_LEAVES:
            return False
        open_ = [x for x in self.doors_near.values() if x["open"] > 0.0]
        me = self.watcher.object_address(self.watch_value(PLAYER_UNIT_HANDLE) or 0) if open_ else None
        raw = self.watcher.read_at(me + UNIT_CENTRE + 12, 4) if me else None
        if raw is None:
            return False
        own = struct.unpack("<f", raw)[0]

        def held(p):
            return any(math.dist(p, x["centre"]) <= x["radius"] + own for x in open_)
        if not held(u):
            return False
        if went["by"] is None:
            box = [self.box["volume " + k] for k in ("position", "forward", "up", "extents")]
            places = [[q[0], q[1], u[2]] for q in (frame_to_world(self.frame, p) for p in self.ways["ways"].get(
                self.index, ()))] if self.ways and not self.ways_off and self.frame is not None else []
            if places:
                places = places[min(range(len(places)), key=lambda k: flat(u, places[k])):]
            places.append([self.centre[0], self.centre[1], u[2]])
            ends = [k for k, p in enumerate(places) if volume_inside(p, *box)[0] and not held(p)]
            went["by"] = places[:ends[0] + 1] if ends else []
        while went["at"] < len(went["by"]) and flat(u, went["by"][went["at"]]) <= WAY_AT:
            went["at"], went["last"] = went["at"] + 1, None
        if went["at"] >= len(went["by"]):
            return False
        goal = went["by"][went["at"]]
        left = flat(u, goal)
        if went["last"] is not None and left > went["last"][0] - 0.1:
            went["last"] = (left, went["last"][1] + 1)
            if went["last"][1] >= 2:
                went["at"], went["last"] = went["at"] + 1, None
                return True
        else:
            went["last"] = (left, 0)
        reads = max(2, min(LEVEL_SEARCH_READS, int(round(left / max(self.rate_best, self.walk_rate, 0.01)))))
        want = math.radians(off(angles(r["direction"])[1], bearing(u, goal)))
        went["pushes"] = count + 1
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                    ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: on into volume %d, %.2f, out of the reach of the open door the unit holds (%d reads)" % (
                       self.index, left, reads), reads=reads)
        return True

    def door_hunt(self, view, pad, now, second, r):
        """In a volume's box whose wait goes on: whether the unit is after an enemy that holds a door near it open (see
        DOOR_HUNT_AFTER). The box may be left for it, and is gone back to when the hunt is over."""
        d = self.door_hunted
        if d is not None and d["target"] != self.target:
            d = self.door_hunted = None
            self.finish = set()
        if d is None:
            if not self.fight_on or self.inside_since is None or r["second"] - self.inside_since < DOOR_HUNT_AFTER:
                return False
            held = [(x, self.door_holders(x)) for x in self.doors_near.values() if x["open"] > 0.0]
            held = [(x, who) for x, who in held if who]
            if not held:
                return False
            x, who = held[0]
            d = self.door_hunted = {"target": self.target, "from": second, "moved": second}
            foes = [o for o in who if not o["peace"] and o["kind"] == 0]
            self.finish = set(o["index"] for o in foes if o["body"] < LEVEL_FIGHT_LEAST)
            self.hunt = {"since": second - LEVEL_HUNT_AFTER, "at": list(r["unit centre"]), "index": None, "blocked": 0,
                         "was": None, "note": None}
            self._row(second, "%.0f s in volume %d's box and the wait goes on, a door (object %d) %.2f away held open by %s%s" % (
                r["second"] - self.inside_since, self.index, x["index"], x["away"], ", ".join(
                    "object %d (kind %d, %s, %.2f of its body left, %.2f from the door)" % (
                        o["index"], o["kind"], "a friend" if o["peace"] else "an enemy", o["body"], o["from door"])
                    for o in who[:4]), ": gone for" if foes else ""), r)
        if self.retreat_step(view, pad, now, second, r) or (
                self.kept is not None and "through" not in self.kept and self.follow_way(view, pad, now, second, r)) or \
                self.sally_step(view, pad, now, second, r) or (
                    second - d["from"] < DOOR_HUNT_MOST and self.hunt is not None and
                    self.hunt_step(view, pad, now, second, r)):
            d["moved"] = second
            return True
        if second - d["moved"] < DOOR_HUNT_STILL and second - d["from"] < DOOR_HUNT_MOST:
            return True
        self.end_hunt("nobody left by the door", second)
        self.finish = set()
        self.door_hunted, self.inside_since = None, r["second"]     # (the next one only after as long a stand)
        self._row(second, "the hunt by the open door ends after %.0f s" % (second - d["from"]), r)
        return False

    def edge_stand(self, view, pad, now, second, r):
        """While nothing is asked for, or only waits that are too early: whether the unit stays at the way file's stand place of
        the wait that passed last, since the file says that there are edges beside it (its "edges" line); a push back to it
        when it is off it. Its height does not count on a floor that moves, nor in that wait's box, which may be a whole
        shaft: a lift's plate goes down with the unit, and fights on it carry the unit to its rim."""
        if not self.ways or self.ways_off or self.frame is None:
            return False
        u = r["unit centre"]

        def stands_in(v):
            box = [self.read_box(v).get("volume " + k) for k in ("position", "forward", "up", "extents")]
            return None not in box and volume_inside(u, *box)[0]
        rules = [v for v in self.ways.get("stands") or () if v in (self.ways.get("edges") or ())]
        # (a run from a save made there has seen no wait pass: the one in whose box the unit stands)
        vol = self.passed[-1][1] if self.passed else next((v for v in rules if stands_in(v)), None)
        if vol not in rules or vol in (self.ways.get("onwards") or {}):
            return False
        goal = frame_to_world(self.frame, self.ways["stands"][vol])
        left = flat(u, goal)
        if left > EDGE_STAND_FAR or (abs(u[2] - goal[2]) > WAY_HIGH and not self.riding(u, second) and not stands_in(vol)):
            return False
        if left <= WAY_AT:
            if not self.look_there(view, pad, now, second, r, [vol]):
                self.look_round(view, pad, now, second, r, self.hunt["since"] if self.hunt is not None else second)
            return True
        reads = max(1, min(EDGE_STAND_READS, int(round(left / max(self.rate_best, self.walk_rate, 0.01)))))
        want = math.radians(off(angles(r["direction"])[1], bearing(u, goal)))
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                    ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: back to the stand place after volume %d, %.2f away (%d reads)" % (vol, left, reads), reads=reads)
        return True

    @staticmethod
    def linked_way(vol, ways):
        """The way file's places to volume VOL with the file's ways that
        lead to its first place before it (each one's last place within
        WAY_LINK of the next one's first): a unit set back to an earlier
        place of the level joins there and walks the whole way, where this
        way's own nearest place may lie behind a wall (earlier runs
        A: 9 joins of 9 after a set back were at a place of the stair from
        the floor above it, and every push failed). Returns (places in the
        start frame, [VOL, then each way linked before it])."""
        places, linked = list(ways["ways"][vol]), [vol]
        while True:
            for v, q in sorted(ways["ways"].items()):
                if v not in linked and q and flat(q[-1], places[0]) <= WAY_LINK and \
                        abs(q[-1][2] - places[0][2]) <= WAY_HIGH:
                    places, linked = list(q) + places, linked + [v]
                    break
            else:
                break
        return places, linked

    def way_near(self, vol, count, u):
        """How far the unit at U is (flat) from the nearest place of the
        way file's own way to volume VOL whose height fits, when that is
        within WAY_JOIN; else None (no way, another level's file, no
        frame, or no place near). Only the way's own places: the ways
        linked before it reach back to the level's first rooms (
        with them, the structure row for volume 0 went
        first as soon as volume 27's wait passed, by a place of the
        upper floor 7.7 away behind a wall, in 3 runs of 6)."""
        ways = self.ways_here(count)
        if not ways or not ways["ways"].get(vol) or self.frame is None or u is None:
            return None
        near = [flat(u, w) for w in (frame_to_world(self.frame, q) for q in ways["ways"][vol])
                if abs(u[2] - w[2]) <= WAY_HIGH]
        return min(near) if near and min(near) <= WAY_JOIN else None

    def way_through(self, vol, through, u):
        """Whether the way file's way to volume VOL, from its place nearest
        the unit at U on, still leads by the way to volume THROUGH."""
        if not self.ways or self.ways_off or self.frame is None or vol not in self.ways["ways"]:
            return False
        places, linked = self.linked_way(vol, self.ways)
        if through not in linked[1:]:
            return False
        end = sum(len(self.ways["ways"][v]) for v in linked[linked.index(through):])
        near = [(flat(u, w), k) for k, w in enumerate(frame_to_world(self.frame, q) for q in places)
                if abs(u[2] - w[2]) <= WAY_HIGH]
        return bool(near) and min(near)[1] < end

    def note_ride(self, u, second):
        """The unit's place U at SECOND for riding(): two reads in a row
        that carry it up or down more than it moves are a moving floor's."""
        if self.rode and second - self.rode[-1][0] < 0.5:
            return
        self.rode = [q for q in self.rode if second - q[0] <= 2.0 * WAY_RIDE_READS][-2:] + [(second, list(u))]
        if len(self.rode) < 3:
            return
        a, b, c = self.rode
        ups = [q[1][2] - p[1][2] for p, q in ((a, b), (b, c))]
        flats = [flat(p[1], q[1]) for p, q in ((a, b), (b, c))]
        if ups[0] * ups[1] > 0.0 and all(abs(up) >= max(WAY_RIDE_UP, 2.0 * f) for up, f in zip(ups, flats)) and \
                max(b[0] - a[0], c[0] - b[0]) <= WAY_RIDE_READS:
            if self.ride is None:
                self._row(second, "the floor under the unit moves (%.2f in %.1f s): the heights of the way's places are "
                                  "left out of account here" % (sum(ups), c[0] - a[0]), None)
            self.ride = (second, list(u))

    def riding(self, u, second):
        """Whether the unit at U is on, or just off, a floor that moves."""
        if self.ride is not None and (second - self.ride[0] > WAY_RIDE_FOR or flat(u, self.ride[1]) > WAY_RIDE_NEAR):
            self.ride = None
        return self.ride is not None

    def begin_way(self, vol, count, second, r, on=False):
        """The way file's way to volume VOL, joined at its place nearest
        the unit; None (the wait is answered as without a way) when there
        is none, the frame is not read or no place of it is near. ON: a
        way on from the box the unit stands in; with no place at the unit's
        height it is joined by the flat distance to its own places and to
        those of the way before it (one run's unit was 2.7 down on
        the gun's arm as volume 31 passed, had no way to the lift, and stood
        on the arm for three minutes until it was dead)."""
        self.kept = None
        ways = self.ways_here(count)
        if not ways or not ways["ways"].get(vol) or self.frame is None:
            return
        self.open_way(vol, second, r)
        places, linked = self.linked_way(vol, ways)
        world = [frame_to_world(self.frame, q) for q in places]
        u = r["unit centre"]
        near = [(flat(u, q), k) for k, q in enumerate(world) if abs(u[2] - q[2]) <= WAY_HIGH]
        if on and (not near or min(near)[0] > WAY_REACH):
            since = len(world) - sum(len(ways["ways"][v]) for v in linked[:2])
            near = [(flat(u, q), k) for k, q in enumerate(world) if k >= since and flat(u, q) <= WAY_JOIN]
            if near:
                self.ride = (second, list(u))
                self._row(second, "no place of the way to volume %d at the unit's height: a floor that moves, joined by "
                                  "its flat distance" % vol, r)
        note = {"volume": vol, "run second": round(second, 1), "places": len(world), "joined": None,
                "reached": 0, "pushes": 0, "failed": 0, "backs": 0, "ended": None, "to": None}
        if len(linked) > 1:
            note["with the ways to"] = linked[:0:-1]
        if len(self.kept_notes) < 60:
            self.kept_notes.append(note)
        if not near or min(near)[0] > WAY_REACH:
            note["ended"] = "no place of it within %g of the unit (the nearest %s)" % (
                WAY_REACH, "%.2f away" % min(near)[0] if near else "on another height")
            self._row(second, "the way file's way to volume %d (%d places): %s; answered as without a way" % (
                vol, len(world), note["ended"]), r)
            return
        d, k = min(near)
        # the unit is on its way already when the place after the nearest
        # is nearer the unit than that place is to it
        if k + 1 < len(world) and flat(u, world[k + 1]) < flat(world[k], world[k + 1]) and \
                abs(u[2] - world[k + 1][2]) <= WAY_HIGH:
            k += 1
        note["joined"] = k + 1
        runs = ["dash" if v in (ways.get("dashes") or ()) else v in (ways.get("runs") or ())
                for v in reversed(linked) for _ in ways["ways"][v]]
        jumps, leaps = ways.get("jumps") or {}, ways.get("leaps") or {}
        hows = ["crouched" if q in jumps.get(v, ()) else "leap" if q in [p for p, _ in leaps.get(v, ())] else "walk"
                for v in reversed(linked) for q in ways["ways"][v]]
        self.kept = {"volume": vol, "places": world, "runs": runs, "at": k, "fails": 0, "backs": 0, "note": note}
        if set(hows) & set(WAY_HOPS):
            self.kept["hows"] = hows
            self.kept["leap run"] = dict((j, run) for j, q in enumerate(
                q for v in reversed(linked) for q in ways["ways"][v]) for v in linked for p, run in leaps.get(v, ())
                if p == q)
        rests = set()
        for v in linked:
            for q in (ways.get("rests") or {}).get(v, ()):
                q = frame_to_world(self.frame, q)
                j = min(range(len(world)), key=lambda j: math.dist(world[j], q))
                if j >= k and runs[j] and math.dist(world[j], q) <= WAY_REST_NEAR:
                    rests.add(j)
        if rests:
            self.kept["rests"] = rests
        presses = {}
        for v in linked:
            for q in (ways.get("presses") or {}).get(v, ()):
                q = tuple(frame_to_world(self.frame, q))
                j = min(range(len(world)), key=lambda j: math.dist(world[j], q))
                if q not in self.pressed and (v == vol or j >= k):      # (one of a way before it only where the unit still passes it)
                    presses[j] = q
        if presses:
            self.kept["presses"] = presses
        self._row(second, "the way file's way to volume %d%s: %d places, joined at place %d, %.2f away" % (
            vol, "" if len(linked) == 1 else " (after its ways to volume%s %s)" % (
                "s" if len(linked) > 2 else "", ", ".join("%d" % v for v in linked[:0:-1])),
            len(world), k + 1, flat(u, world[k])), r)

    def end_way(self, why, second, r=None):
        """The kept way ends (walked to its end, or left): the straight
        walk at the box's middle and the search go on from here."""
        if self.kept is None:
            return
        note = self.kept["note"]
        k, u = self.kept, (r or {}).get("unit centre")
        if u and k["at"] < len(k["places"]) and k["volume"] is not None:
            # (under the leg it was on, by more than a step or a slope is)
            low = min(k["places"][max(0, k["at"] - 1)][2], k["places"][k["at"]][2])
            self.dropped = {"second": second, "height": low, "volume": k["volume"], "passed": len(self.passed)} \
                if u[2] < low - STUCK_DROP else None
        note["ended"], note["to"] = why, round(second, 1)
        self._row(second, "the way to %s ends at place %d of %d: %s%s" % (
            way_name(self.kept["volume"]), min(self.kept["at"] + 1, len(self.kept["places"])), len(self.kept["places"]), why,
            "; the unit at %.1f %.1f %.1f" % tuple(self.frame_place(u)) if u and self.frame is not None else ""), r)
        self.kept = None
        self.goal_best, self.goal_best_at, self.blocked, self.no_gain = None, second, 0, 0

    def keep_rest(self, k):
        """Keeps the places of the file's own way that are left in the way K
        for a detour back to them."""
        start = max(k["at"], k.get("file from", 0 if not k.get("planned") else len(k["places"])))
        if self.planner is None or start >= len(k["places"]) or k["volume"] is None or \
                sum(1 for d in self.detours if d["volume"] == k["volume"] and not d.get("over")) >= DETOURS:
            self.detour = None
            return
        hows = k.get("hows") or ["walk"] * len(k["places"])
        self.detour = {"volume": k["volume"], "places": k["places"][start:], "hows": hows[start:], "runs": k["runs"][start:],
                       "rests": set(j - start for j in k.get("rests") or () if j >= start), "tries": 0}

    def detour_place(self, d):
        """The place of the rest D to plan to at its next try: DETOUR_ON
        along it or more and clear of the things known; None when none is
        left."""
        while d["tries"] < DETOUR_TRIES:
            along, want = 0.0, DETOUR_ON[d["tries"]]
            d["tries"] += 1
            for j in range(1, len(d["places"])):
                q = d["places"][j]
                along += flat(d["places"][j - 1], q)
                if along >= want and j > d.get("to", 0) and d["hows"][j] not in WAY_HOPS and all(
                        flat(q, (x, y)) > size + DETOUR_CLEAR for x, y, size in self.things.values()):
                    d["to"] = j
                    return q
        return None

    def detour_step(self, second, r):
        """A held way of the file come back to: True while its
        detour is asked for or waited for, and once it is the way walked."""
        d = self.detour
        if d is None or self.target is None or d["volume"] != self.target[1]:
            self.detour = None
            return False
        asked = d.get("asked")
        if asked is not None:
            a = self.planner.answer(asked["id"])
            if a is None:
                if second - asked["at"] < PLAN_WAIT and self.planner.problem is None:
                    return True
                a = {"why": self.planner.problem or "no answer in %g s" % PLAN_WAIT}
            d["asked"] = None
            way = a.get("way")
            if way and self.stale("detour", asked.get("from"), r):
                d["tries"] = max(0, d["tries"] - 1)
            elif way and a.get("whole"):
                rest = d["places"][d["to"] + 1:]
                run_it = d["runs"][d["to"]]           # (a dash way's detour is dashed over too)
                note = {"volume": d["volume"], "run second": round(second, 1), "places": len(way) + len(rest), "joined": 1,
                        "reached": 0, "pushes": 0, "failed": 0, "backs": 0, "ended": None, "to": None, "planned": True,
                        "back on the file's way after": len(way)}
                if len(self.kept_notes) < 60:
                    self.kept_notes.append(note)
                shift = len(way) - d["to"] - 1
                self.kept = {"volume": d["volume"], "places": [list(q[:3]) for q in way] + rest,
                             "hows": [q[3] for q in way] + d["hows"][d["to"] + 1:],
                             "runs": [run_it] * len(way) + d["runs"][d["to"] + 1:],
                             "at": 0, "fails": 0, "backs": 0, "note": note, "planned": True, "file from": len(way)}
                rests = set(j + shift for j in d["rests"] if j > d["to"])
                if rests:
                    self.kept["rests"] = rests
                self.detours.append({"volume": d["volume"], "run second": round(second, 1), "places": len(way),
                                     "length": a.get("length"), "try": d["tries"],
                                     "back at": self.frame_place(d["places"][d["to"]]) if self.frame else None})
                self._row(second, "a detour of %d places, %.1f long, back to the file's way to %s: %d of its places left" % (
                    len(way), a.get("length") or 0.0, way_name(d["volume"]), len(rest)), r)
                self.detour = None
                return True
        q = self.detour_place(d)
        if q is None:
            self._row(second, "no detour back to the file's way to %s (%d places tried)" % (
                way_name(d["volume"]), d["tries"]), r)
            self.detour = None
            return False
        number = self.planner.ask({"from": list(r["unit centre"]), "to": list(q), "blocked": self.plan_held[-40:],
                                   "avoid": self.avoided() + [list(t) for t in self.things.values()]})
        if number is None:
            self.detour = None
            return False
        d["asked"] = {"id": number, "at": second, "from": list(r["unit centre"])}
        return True

    @staticmethod
    def way_on(u, a, b):
        """Whether the unit at U is on the leg from place A to place B
        and past A: within WAY_ON of the segment (flat; WAY_AT * 2
        had a unit beside a ramp's foot taken for one on
        it), its height within WAY_HIGH of the leg's heights."""
        dx, dy = b[0] - a[0], b[1] - a[1]
        n = dx * dx + dy * dy
        if n <= 0.0:
            return False
        t = ((u[0] - a[0]) * dx + (u[1] - a[1]) * dy) / n
        if not 0.15 < t <= 1.0:
            return False
        if flat(u, [a[0] + t * dx, a[1] + t * dy]) > WAY_ON:
            return False
        return min(a[2], b[2]) - WAY_HIGH <= u[2] <= max(a[2], b[2]) + WAY_HIGH

    def calm(self, second):
        """Whether nobody of another team is near (CALM_FAR, by a read of the
        units no older than CALM_OLD): several places of any way go into one
        push then, as on one that is run. Only with the look's own
        record: each leg's direction is off by as much as the view's is."""
        v = self.vital
        return self.by_look and v is not None and second - v["second"] <= CALM_OLD and \
            v["shield"] + v["body"] >= CALM_WHOLE and not any(o["distance"] <= CALM_FAR for o in self.enemies())

    def follow_way(self, view, pad, now, second, r):
        """One push along the kept way; False once the way has ended."""
        import math
        if self.ambush_step(view, pad, now, second, r):
            return True
        if self.press_step(view, pad, now, second, r):
            return True
        k, u = self.kept, r["unit centre"]
        places, note = k["places"], k["note"]

        hows = k.get("hows") or ["walk"] * len(places)
        self.note_ride(u, second)
        ride = self.riding(u, second)
        if k["at"] and k["at"] < len(places) and hows[k["at"]] == "leap":
            goal, frm = places[k["at"]], places[k["at"] - 1]
            near = flat(u, goal) < WAY_LEAP_OVER * flat(frm, goal) and abs(u[2] - goal[2]) <= WAY_OVER
            if not near:
                k.pop("lit", None)
            elif WAY_LEAP_WAIT:
                # (run S5's unit was at the landing's height 2.10 short of it, in the air beside the roof)
                since, height, times = k.setdefault("lit", (second, u[2], 0))
                if second - since < WAY_LEAP_WAIT:
                    return True
                if abs(u[2] - height) >= WAY_LEAP_FALL and times < WAY_LEAP_WAITS:
                    k["lit"] = (second, u[2], times + 1)
                    return True
            if near:
                # (it is over: one run's unit went on leaping at a place an enemy stood on, and was then led back
                # to the place it had leapt from, off the deck)
                hows = k["hows"] = hows[:k["at"]] + ["walk"] + hows[k["at"] + 1:]
                k["landed"] = k["at"]
                k.pop("leapt", None)
                note["leaps landed"] = note.get("leaps landed", 0) + 1
                self._row(second, "the leap is over, %.2f from place %d and %.2f above it: the rest is walked" % (
                    flat(u, goal), k["at"] + 1, u[2] - goal[2]), r)

        def run_up(j):
            return j + 1 < len(places) and hows[j + 1] in WAY_HOPS and k.get("aims", 0) < WAY_AIMS

        def reached(j):
            if run_up(j):
                over = flat(u, places[j + 1]) - flat(places[j], places[j + 1])
                return -WAY_RUN_UP <= over <= WAY_RUN_UP_OVER and flat(u, places[j]) <= WAY_ON and \
                    abs(u[2] - places[j][2]) <= WAY_HIGH
            return flat(u, places[j]) <= WAY_AT and (ride or -WAY_HIGH <= u[2] - places[j][2] <= WAY_OVER) or (
                j + 1 < len(places) and hows[j + 1] not in WAY_HOPS and self.way_on(u, places[j], places[j + 1]))
        moved_on = False
        if k.pop("leapt", None) == k["at"] and k["at"] and not reached(k["at"]) and u[2] < places[k["at"]][2] - WAY_AT:
            if k.setdefault("leaps", {}).get(k["at"], 0) < WAY_LEAPS:
                k["leaps"][k["at"]] = k["leaps"].get(k["at"], 0) + 1
                note["leaps again"] = note.get("leaps again", 0) + 1
                self._row(second, "the jump to place %d of the way was not up (%.2f under it): again from place %d" % (
                    k["at"] + 1, places[k["at"]][2] - u[2], k["at"]), r)
                k["at"], k["aims"], k["fails"], k["stuck"], moved_on = k["at"] - 1, 0, 0, 0, True
        chain = k.pop("chain", None)
        if chain is not None:
            # A push over several places: on from the furthest of
            # them the unit has come to, else at the one nearest to it
            first, last = chain
            came = [j + 1 for j in range(first, last + 1) if reached(j)]
            near = [(flat(u, places[j]), j) for j in range(first, last + 1) if abs(u[2] - places[j][2]) <= WAY_HIGH]
            on = max(came) if came else min(near)[1] if near else first
            if on > k["at"]:
                note["reached"] += on - k["at"]
                k["at"], k["fails"], moved_on = on, 0, True
        while k["at"] < len(places) and reached(k["at"]):
            k["at"] += 1
            k["fails"], k["aims"], moved_on = 0, 0, True
            note["reached"] += 1
        if k["at"] >= len(places):
            self.end_way("walked to its end", second, r)
            return False
        goal = places[k["at"]]
        if self.planner is not None and k["at"] and flat(u, goal) > WAY_FLUNG and \
                flat(places[k["at"] - 1], goal) <= LEVEL_TRACK_GAP and flat(u, places[k["at"] - 1]) > WAY_FLUNG and \
                self.retreat is None:
            # Pushed off it (one run's unit pushed straight at a place 24 away, a wall between, and back at the
            # one before it, over and over): joined where it is near, else a way is planned from here
            near = [(flat(u, q), j) for j, q in enumerate(places) if abs(u[2] - q[2]) <= WAY_HIGH and
                    flat(u, q) <= WAY_JOIN]
            if not near:
                self.keep_rest(k)
                self.end_way("pushed off it, %.1f from place %d" % (flat(u, goal), k["at"] + 1), second, r)
                return False
            k["at"], k["fails"], k["backs"] = min(near)[1], 0, 0
            note["rejoined"] = note.get("rejoined", 0) + 1
            goal = places[k["at"]]
        # pushes at this place, failed or not (a unit that swings to and
        # fro past a place it cannot stand on fails every other push only)
        if k.get("tried at") != k["at"]:
            k["tried at"], k["tries"] = k["at"], 0
        if k["tries"] >= WAY_TRIES:
            k["fails"] = max(k["fails"], WAY_FAILS)
        # The unit off the heights of the leg it walks (earlier runs
        # B: the way's leg off a balcony is a drop, the place on it was
        # read in mid fall by the run that walked it, and a unit that
        # stood under that place could never reach it): on at the nearest
        # place ahead whose height fits, when there is one.
        before = places[k["at"] - 1] if k["at"] else goal
        if not ride and not min(before[2], goal[2]) - WAY_HIGH <= u[2] <= max(before[2], goal[2]) + WAY_OVER or (
                not ride and not -WAY_HIGH <= u[2] - goal[2] <= WAY_OVER and (flat(u, goal) <= WAY_AT or
                                                    (not moved_on and k["fails"] >= WAY_FAILS))):
            ahead = [(flat(u, q), j) for j, q in enumerate(places) if j > k["at"] and
                     abs(u[2] - q[2]) <= WAY_HIGH and flat(u, q) <= WAY_JOIN]
            back = [flat(u, q) for j, q in enumerate(places) if j < k["at"] and
                    abs(u[2] - q[2]) <= WAY_HIGH and flat(u, q) <= WAY_JOIN]
            if ahead and back and min(ahead)[0] > max(WAY_AHEAD, min(back)) and k.get("falls", 0) < WAY_FALLS and \
                    not min(before[2], goal[2]) - WAY_HIGH <= u[2] <= max(before[2], goal[2]) + WAY_OVER:
                # Off a ramp's side beside a wall; the far place
                # at this height was beyond the wall, one behind was near
                ahead = []
            if ahead:
                d, j = min(ahead)
                self._row(second, "the unit is %.2f off the height of place %d of the way: on at place %d, %.2f "
                                  "away" % (u[2] - goal[2], k["at"] + 1, j + 1, d), r)
                note["rejoined"] = note.get("rejoined", 0) + 1
                k["at"], k["fails"] = j, 0
                goal = places[j]
            elif not min(before[2], goal[2]) - WAY_HIGH <= u[2] <= max(before[2], goal[2]) + WAY_OVER and \
                    k.get("falls", 0) < WAY_FALLS:
                # Off the way's side and nothing ahead at this
                # height: the way again from its nearest place behind
                # (a place at the unit's own height before one part way up)
                behind = [(flat(u, q) + 2.0 * abs(u[2] - q[2]), -j) for j, q in enumerate(places) if j < k["at"] and
                          abs(u[2] - q[2]) <= WAY_HIGH and flat(u, q) <= WAY_JOIN]
                if behind:
                    d, j = min(behind)
                    k["falls"] = k.get("falls", 0) + 1
                    note["falls"] = note.get("falls", 0) + 1
                    self._row(second, "the unit is %.2f off the height of place %d of the way: again from place %d, "
                                      "%.2f away" % (u[2] - goal[2], k["at"] + 1, -j + 1, flat(u, places[-j])), r)
                    k["at"], k["fails"] = -j, 0
                    goal = places[-j]
        low = min(places[max(0, k["at"] - 1)][2], goal[2])
        if ride or u[2] >= low - STUCK_DROP or any(abs(u[2] - q[2]) <= WAY_HIGH and flat(u, q) <= WAY_REACH for q in places):
            k["under"] = 0
        elif self.stuck_on:
            # (off its side onto a floor it has no place on: no more pushes under it)
            k["under"] = k.get("under", 0) + 1
            if k["under"] >= STUCK_UNDER:
                self.keep_rest(k)
                self.end_way("the unit dropped off it, %.1f under place %d" % (low - u[2], k["at"] + 1), second, r)
                return False
        if not moved_on and k["fails"] >= WAY_FAILS:
            k["fails"] = 0
            if (flat(u, goal) <= 2.0 * WAY_AT and -WAY_HIGH <= u[2] - goal[2] <= WAY_OVER or
                    k.get("landed") == k["at"]) and k["at"] + 1 < len(places):
                # as near as the unit comes to it: on to the next place
                k["at"] += 1
                note["reached"] += 1
                goal = places[k["at"]]
            else:
                k["backs"] += 1
                note["backs"] += 1
                if k["backs"] > (0 if k.get("planned") and k["at"] < k.get("file from", len(places)) else WAY_BACKS) or \
                        k["at"] == 0 or k.get("landed") == k["at"]:
                    left = max(flat(u, goal), 0.01)
                    shut = self.door_ahead(u, goal)
                    if shut is not None:
                        self.shut_out[k["volume"]] = shut["index"]
                        if self.other_way(k["volume"], shut, second, r):
                            return True
                    held_by = self.things_on(u, goal)
                    if held_by:
                        note["held by"] = [[kind, idx, self.frame_place(c), round(size, 2)]
                                           for kind, idx, c, size in held_by[:4]]
                        self._row(second, "on that leg stand%s %s" % ("s" if len(held_by) == 1 else "", "; ".join(
                            "object %d of type %d, %.2f about, at %.1f %.1f %.1f" % ((idx, kind, size) + tuple(
                                self.frame_place(c) if self.frame is not None else c))
                            for kind, idx, c, size in held_by[:4])), r)
                        for _, idx, c, size in held_by[:4]:
                            self.things[idx] = (c[0], c[1], size + THING_ROUND)
                        while len(self.things) > THINGS_KEPT:
                            self.things.pop(next(iter(self.things)))
                    self.keep_rest(k)
                    self.plan_held += [[round(x, 2) for x in q] for q in (
                        [u[j] + min(1.0, 0.4 / left) * (goal[j] - u[j]) for j in range(3)], goal)]
                    self.end_way("%d pushes in a row gained nothing on place %d (%.2f away, %.2f in height)%s" % (
                        WAY_FAILS, k["at"] + 1, flat(u, goal), u[2] - goal[2],
                        "" if k["at"] == 0 else ", after %d steps back" % (k["backs"] - 1)), second, r)
                    return False
                k["at"] -= 1
                goal = places[k["at"]]
                there = self.stands_there(u, places[k["at"] + 1])
                if there:
                    note.setdefault("stood there", []).append([k["at"] + 2, there])
                self._row(second, "no nearer place %d of the way in %d pushes%s: back to place %d" % (
                    k["at"] + 2, WAY_FAILS, " (%s there)" % there if there else "", k["at"] + 1), r)
        v = self.vital
        behind = [j for j in k.get("rests") or () if j < k["at"]]
        if behind and self.running():
            # (a place to rest at is reached: the run begins anew there)
            k["rests"] = k["rests"] - set(behind)
            if k["at"] - max(behind) == 1:
                k["run begun"], k["resting"] = False, max(behind) + 1
                k.pop("run rest", None)
                self._row(second, "a rest at place %d of the way: standing until the shield is full (now %s)" % (
                    max(behind) + 1, "-" if v is None else "%.2f" % v["shield"]), r)
                return True             # (load_step has the next word)
        if self.running() and not k.get("run begun"):
            # a run begins with a full shield. One found low where it is to begin goes back for it first, once (
            # a fight had just ended for the retreat's turn when the wait passed and the way on began in the same moment;
            # of nine such runs to volume 0 of the fifth level the five begun with a shield under 0.3 lost four units, the
            # other four one); not from a place to rest at, which the file has chosen
            if v is not None and v["max shield"] > 0.0 and v["shield"] < LEVEL_SHIELD_LOW and "gives way" not in k and \
                    "resting" not in k:
                k["gives way"] = True
                back = self.retreat_step(view, pad, now, second, r)
                k["gives way"] = False
                if back:
                    note["gave way"] = [round(second, 1), round(v["shield"], 2)]
                    return True
            since = k.setdefault("run rest", second)
            best = k["rest best"] = max(k.get("rest best", 0.0), v["shield"] + v["body"]) if v is not None else 0.0
            struck = v is not None and v["shield"] + v["body"] < best - WAY_REST_FALL
            if v is not None and v["max shield"] > 0.0 and v["shield"] < LEVEL_SHIELD_FULL and not struck and \
                    second - since < WAY_RUN_REST and \
                    not any(o["distance"] <= LEVEL_FIGHT_RANGE for o in self.enemies()):
                return True
            k["run begun"] = True
            k.pop("rest best", None)
            if struck:
                note["struck at rest"] = note.get("struck at rest", 0) + 1
            if k.pop("resting", None) is not None:
                note.setdefault("rested", []).append([round(since, 1), round(second, 1), k["at"]])
            note.setdefault("run from", [round(second, 1), k["at"] + 1])
            self._row(second, "the way is run from place %d (the shield %s%s)" % (
                k["at"] + 1, "-" if v is None else "%.2f" % v["shield"], ", struck where it stood" if struck else ""), r)
        if self.stay_step(view, pad, now, second, r):
            return True
        goal = places[k["at"]]
        shut = self.door_ahead(u, goal)
        if shut is not None and self.door_held.get(shut["index"]) and not k.get("planned") and self.open_way(k["volume"], second, r):
            self.end_way("the door before it does not open by itself", second, r)
            self.begin_way(k["volume"], (self.box or {}).get("volume count"), second, r)
            return self.kept is not None
        if self.door_wait(u, goal, second, r):
            return True
        left = flat(u, goal)
        rate = max(self.rate_best, self.walk_rate, 0.01)
        reads = max(2, min(LEVEL_SEARCH_READS, int(round(left / rate))))
        if k.get("planned") and self.by_edges():
            # (such a way goes by edges as near as the unit is wide: by short pushes, each aimed anew)
            reads = min(reads, EDGE_READS)
        yaw = angles(r["direction"])[1]
        want = math.radians(off(yaw, bearing(u, goal)))
        note["pushes"] += 1
        self.walks += 1
        if k.get("tried at") != k["at"]:
            k["tried at"], k["tries"] = k["at"], 0
        k["tries"] += 1
        stuck = k.get("stuck", 0)
        how, push = hows[k["at"]], 1.0
        crouched, leap = how == "crouched", 0
        if how in WAY_HOPS:
            k["leapt"] = k["at"]
        elif run_up(k["at"]) and left <= WAY_FAR:
            # the last steps to a jump's run-up
            k["aims"] = k.get("aims", 0) + 1
            push = max(WAY_AIM_PUSH, min(1.0, left / (reads * rate)))
        jump = crouched or WAY_JUMP and left > WAY_FAR and (
            stuck >= WAY_STUCK and (stuck - WAY_STUCK) % 2 == 0 and self.blind_jump(u, goal) or (
                how == "jump" and k["tries"] % 2 == 1))
        if jump:
            note["jumps"] = note.get("jumps", 0) + 1
            reads = max(reads, WAY_CROUCH_REACH if crouched else 2 * WAY_JUMP + 1)
        if how == "leap" and left > WAY_FAR:
            # (the stick held over from the run to the landing)
            leap = max(1, int(round(k.get("leap run", {}).get(k["at"], WAY_LEAP_RUN) / rate)))
            reads = max(leap + 2 * WAY_JUMP + 1, int(round(left / rate)))
            note["jumps"], jump = note.get("jumps", 0) + (0 if jump else 1), True
        legs, last = [], k["at"]
        wary = self.wary(second) and bool(k["runs"][k["at"]])
        dashed, most = wary or k["runs"][k["at"]] == "dash", WARY_READS if wary else DASH_READS
        if wary and not jump:
            reads = min(reads, most)
        # (no longer push over a leg a shut door lies across: held
        # at the door, its later turns swing the unit away and the door shuts
        # again; one run was 99 s at the two doors past volume 39's stair)
        # (nor several places of a planned way: how far a read takes the unit changes with the machine's load, a push over
        # three places went 1.0 too far, and the unit fell down a shaft beside the way)
        calm = self.calm(second) and (not k.get("planned") or k["at"] >= k.get("file from", len(places)))
        if (self.running() or calm) and not jump and not stuck and not k["fails"] and \
                self.rate_walks >= LEVEL_RATE_WALKS and self.door_ahead(u, goal) is None:
            total, dash = reads, dashed
            while last + 1 < len(places) and last not in (k.get("rests") or ()) and (
                    k["runs"][last + 1] or self.hasty() or calm) and \
                    hows[last + 1] not in WAY_HOPS and \
                    self.door_ahead(places[last], places[last + 1]) is None and \
                    abs(places[last + 1][2] - places[last][2]) <= WAY_RUN_LEVEL:
                n = max(1, int(round(flat(places[last], places[last + 1]) / rate)))
                if dash and total < most - 2:
                    n = min(n, most - total)            # (a part of the leg: the next push goes on from there)
                if total + n > (most if dash else WAY_RUN_READS):
                    break
                legs.append((math.radians(off(yaw, bearing(places[last], places[last + 1]))), n))
                total, last = total + n, last + 1
        dash = dashed and not jump and not stuck and not k["fails"] and \
            self.rate_walks >= LEVEL_RATE_WALKS and self.door_ahead(u, goal) is None and last + 1 < len(places) and \
            last not in (k.get("rests") or ()) and self.running()
        if legs or dash:
            steps, before = [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)])], reads
            for turned, n in legs:
                steps.append(("stick", ["left", "%.2f" % -math.sin(turned), "%.2f" % math.cos(turned)],
                              "+%dr" % before))
                before = n
            # (a dash keeps the stick over: the step that ends its push lets
            # go only the look stick, which nothing holds)
            steps.append(("stick", ["right" if dash else "left", "0", "0"], "+%dr" % before))
            total = reads + sum(n for _, n in legs)
            k["chain"] = (k["at"], last)
            note["chained"] = note.get("chained", 0) + len(legs)
            if dash:
                note["dashed"] = note.get("dashed", 0) + 1
            self._push(view, pad, now, second, r, "walk", steps,
                       "the level: the way to %s, places %d to %d of %d in one push (%d reads, %.2f to the "
                       "last)" % (
                           way_name(k["volume"]), k["at"] + 1, last + 1, len(places), total, flat(u, places[last])),
                       reads=total, kept=(k, last), go=dash, quick=dash, dash=dash)
            return True
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % (-push * math.sin(want)), "%.2f" % (push * math.cos(want))])] + (
                       [("press", ["a-button", "%dr" % WAY_JUMP], "+%dr" % (leap or 1))] if jump else []) + (
                       [("press", ["left-thumb", "%dr" % WAY_CROUCH], "+%dr" % WAY_JUMP)] if crouched else []) +
                   [("stick", ["left", "0", "0"], "+%dr" % (reads - (leap or 1) - (WAY_JUMP if crouched else 0)
                                                            if jump else reads))],
                   "the level: the way to %s, place %d of %d (%d reads%s, %.2f to it)" % (
                       way_name(k["volume"]), k["at"] + 1, len(places), reads, ", with a crouched jump" if crouched else
                       ", a run of %d and a jump" % leap if leap else ", with a jump" if jump else "", left),
                   reads=reads, kept=(k, k["at"]))
        return True

    def turn_view(self, view, pad, now, second, r, point, doing, words):
        """One turn of a standing unit's view toward POINT, flat, when it is
        more than LEVEL_FIGHT_AIM off."""
        want = off(angles(r["direction"])[1], bearing(r["unit centre"], point))
        if abs(want) <= LEVEL_FIGHT_AIM:
            return
        reads = max(1, min(LEVEL_STAND_TURN_READS, int(round(abs(want) / max(self.turn_rate, 0.5)))))
        self.turns += 1
        self._push(view, pad, now, second, r, "turn", [
            ("stick", ["right", "%.2f" % ((-1 if want > 0 else 1) * self.turn_sign * self.turn_deflect), "0"]),
            ("stick", ["right", "0", "0"], "+%dr" % reads)],
            "the level: %s, a turn %s %d reads (%.0f degrees to %s)" % (
                doing, "left" if want > 0 else "right", reads, abs(want), words), reads=reads, want=want)

    def look_there(self, view, pad, now, second, r, vols):
        """While the waits for VOLS are too early: the view
        turned to the place a "look" line names for one of them, and kept
        there. The fourth level's gate opens only for a player who has it
        within 30 degrees of the view. False with no such line."""
        rules = (self.ways.get("looks") or {}) if self.ways and not self.ways_off else {}
        for vol in vols:
            if vol in rules:
                self.turn_view(view, pad, now, second, r, frame_to_world(self.frame, rules[vol]), "standing",
                               "the place to look at")
                return True
        return False

    def use_step(self, view, pad, now, second, r):
        """The way file's "use" lines: a switch that sets going
        what carries the unit on. The sixth level's second wait is for a
        shaft under a lift, whose platform the first unit stood on for
        150 s, the game's own line on the screen telling it which button to
        hold. With the way to the volume at its end and such a switch in
        reach the unit steps up to it, turns to it, holds the action button
        and stands for what comes. False when there is nothing to do."""
        rules = (self.ways.get("uses") or {}) if self.ways and not self.ways_off else {}
        u = r["unit centre"]
        near = [q for q in (frame_to_world(self.frame, p) for p in rules.get(self.index, ()))
                if flat(u, q) <= USE_NEAR and abs(u[2] - q[2]) <= USE_RISE]
        if not near:
            return False
        return self.work_switch(view, pad, now, second, r, near, self.hop.setdefault(
            "uses", {"presses": 0, "nearer": 0, "last": None}))

    def work_switch(self, view, pad, now, second, r, near, note):
        """One step at the switches NEAR (their places), counted in NOTE: up to one, turned to it, the action button
        held, and a stand for what comes. False once each has had its presses, for USE_REST seconds."""
        u = r["unit centre"]
        if note["last"] is not None and second - note["last"] < USE_WAIT:
            return True
        if note["presses"] >= USE_TRIES * len(near):
            if second - note["last"] < USE_REST:
                return False
            note["presses"] = note["nearer"] = 0
        at = near[note["presses"] // USE_TRIES]
        away, turned = flat(u, at), self.turns
        self.turn_view(view, pad, now, second, r, at, "at a switch", "the switch")
        if self.turns != turned:
            return True
        tilt = math.degrees(math.atan2(at[2] - r["point"][2], max(away, 0.3))) - angles(r["direction"])[0]
        if abs(tilt) > USE_PITCH:
            reads = max(1, min(DEVICE_TURN_READS, int(round(abs(tilt) / max(self.pitch_rate, 0.5)))))
            y = (1 if tilt > 0 else -1) * (-1 if view.inverted else 1) * self.pitch_sign * self.pitch_deflect
            self._push(view, pad, now, second, r, "tilt",
                       [("stick", ["right", "0", "%.2f" % y]), ("stick", ["right", "0", "0"], "+%dr" % reads)],
                       "the level: at a switch, the view %s %d reads (%.0f degrees)" % (
                           "up" if tilt > 0 else "down", reads, abs(tilt)), reads=reads, want=tilt)
            return True
        if away > USE_AT and note["nearer"] < USE_TRIES:
            note["nearer"] += 1
            reads = max(1, min(LEVEL_SEARCH_READS, int(round((away - USE_AT + 0.1) / max(self.walk_rate, 0.01)))))
            self._push(view, pad, now, second, r, "walk",
                       [("stick", ["left", "0", "1"]), ("stick", ["left", "0", "0"], "+%dr" % reads)],
                       "the level: up to a switch %.2f away (%d reads)" % (away, reads), reads=reads)
            return True
        note["presses"] += 1
        note["last"] = round(second, 1)
        self._push(view, pad, now, second, r, "switch", [("press", ["x-button", "%dr" % USE_HOLD])],
                   "the level: the switch used, %.2f away (the action button, %d reads)" % (away, USE_HOLD), notes=2)
        return True

    def moved_by(self, at):
        """What stands of the level's machines (no doors) and switches within PRESS_ROUND of the place AT: {object index:
        how far it is on its way, 0 to 1}."""
        w, got = self.watcher, {}
        if w is None or getattr(w, "mem", None) is None or not hasattr(w, "objects"):
            return got
        for idx, kind, obj in w.objects((OBJECT_MACHINE, OBJECT_SWITCH)):
            raw = w.read_at(obj, MACHINE_AT["open"] + 4)
            if raw is None or idx in self.door_places and kind == OBJECT_MACHINE:
                continue
            centre, (on,) = struct.unpack_from("<3f", raw, MACHINE_AT["centre"]), struct.unpack_from("<f", raw, MACHINE_AT["open"])
            if math.dist(centre, at) <= PRESS_ROUND and on == on and abs(on) < 1e3:
                got[idx] = on
        return got

    def press_step(self, view, pad, now, second, r):
        """The way file's "press" lines: a switch beside the way that has to be used before the way leads on. The unit
        comes to the way's place nearest to it, uses it until something near it moves, and goes on. False when there is
        nothing to do at one."""
        k = self.kept
        for j, at in sorted((k.get("presses") or {}).items()):
            if tuple(at) in self.pressed or j >= k["at"]:
                continue
            u = r["unit centre"]
            if flat(u, at) > USE_NEAR or abs(u[2] - at[2]) > USE_RISE:
                # (a fight or a weapon took the unit from it, or the way was joined past it)
                if j != k.get("press back"):
                    k["press back"], k["at"], k["fails"] = j, j, 0
                    self._row(second, "back to place %d of the way, for the switch beside it" % (j + 1), r)
                    return False
                if flat(u, k["places"][j]) > PRESS_BACK:
                    k["at"] = min(k["at"], j)
                    return False
            note = k.get("press note")
            now_at = self.moved_by(at)
            if note is None or note["at"] != tuple(at):
                note = k["press note"] = {"at": tuple(at), "presses": 0, "nearer": 0, "last": None, "from": round(second, 1),
                                          "was": now_at, "moved": None}
                self.presses.append({"volume": k["volume"], "place": self.frame_place(at), "run second": note["from"],
                                     "note": note})
            moved = [i for i, on in now_at.items() if i in note["was"] and abs(on - note["was"][i]) > PRESS_MOVED]
            if (note["presses"] and moved) or note["presses"] >= PRESS_MOST:
                note["moved"] = moved[:4]
                self.pressed.add(tuple(at))
                k["fails"] = k["stuck"] = k["tries"] = 0
                self._row(second, "the switch beside the way was used %d time%s: %s" % (
                    note["presses"], "" if note["presses"] == 1 else "s", "; ".join("object %d went from %.2f to %.2f" % (
                        i, note["was"][i], now_at[i]) for i in moved[:4]) or "nothing near it has moved, the way goes on"), r)
                continue
            if self.work_switch(view, pad, now, second, r, [at], note):
                return True
            note["presses"] = PRESS_MOST
        return False

    def held_doors(self, places, u):
        """The shut doors that open for nobody who comes near, across what the unit at U has before it of the way by PLACES
        (the file's, in its frame): from its place nearest the unit on. (Such a way may begin at the other way's end.)"""
        world = [frame_to_world(self.frame, q) for q in places] if self.frame is not None else [list(q) for q in places]
        level = [k for k, q in enumerate(world) if abs(u[2] - q[2]) <= WAY_HIGH]
        world = world[min(level, key=lambda k: flat(u, world[k])) if level else 0:]
        return [idx for idx, c in self.door_places.items() if self.door_held.get(idx) and
                self.door_states.get(idx) in ("shut", "shutting") and any(
                    abs(c[2] - q[2]) <= DOOR_HIGH and across(c, p, q) <= DOOR_ACROSS for p, q in zip(world, world[1:]))]

    def open_way(self, vol, second, r):
        """With "or" ways to volume VOL, the first of them without a door that opens for nobody put before the others:
        True when the way was changed. (The level lets one of two doors open by itself, by chance. A unit stood at the
        other, and pushed at it, in the fire of a whole gallery until it was dead.)"""
        others = (self.ways.get("ors") or {}).get(vol) if self.ways and not self.ways_off else None
        u = r["unit centre"]
        held = self.held_doors(self.ways["ways"][vol], u) if others and self.ways["ways"].get(vol) else None
        free = [k for k, way in enumerate(others) if not self.held_doors(way, u)] if held else None
        if not free:
            return False
        way = others.pop(free[0])
        others.append(self.ways["ways"][vol])
        self.ways["ways"][vol] = way
        self._row(second, "a door on the way to volume %d (object %d) does not open by itself: another of the file's ways, "
                          "with none like it" % (vol, held[0]), r)
        return True

    def other_way(self, vol, shut, second, r):
        """At the door SHUT, which stays so, the way to VOL changed for the next of the file's "or" ways (one of the
        sixth level's doors opens and the other does not, by chance): True when that one is begun."""
        others = (self.ways.get("ors") or {}).get(vol) if self.ways and not self.ways_off else None
        if not others or self.other_ways.get(vol, 0) >= OTHER_WAYS:
            return False
        self.other_ways[vol] = self.other_ways.get(vol, 0) + 1
        self.shut_out.pop(vol, None)
        self.end_way("a door on it (object %d) stays shut, and the file has another way" % shut["index"], second, r)
        others.append(self.ways["ways"][vol])
        self.ways["ways"][vol] = others.pop(0)
        self.begin_way(vol, (self.box or {}).get("volume count"), second, r)
        return self.kept is not None

    # ---- a vehicle that flies

    def fly_way(self, vol):
        """The "fly" line's places to volume VOL in the world, or None."""
        way = (self.ways.get("flies") or {}).get(vol) if self.ways and not self.ways_off and self.frame is not None else None
        return [frame_to_world(self.frame, q) for q in way] if way else None

    def seat_now(self):
        """What the player's unit sits in: {"index", "address", "seat"}, or None on foot."""
        w = self.watcher
        if w is None or getattr(w, "mem", None) is None or not hasattr(w, "objects"):
            return None
        me = w.object_address(self.watch_value(PLAYER_UNIT_HANDLE))
        raw = w.read_at(me + OBJECT_PARENT, 4) if me else None
        parent = struct.unpack("<i", raw)[0] if raw else -1
        if parent == -1 or w.object_type(parent) != 1:
            return None
        seat, obj = w.read_at(me + UNIT_SEAT, 2), w.object_address(parent)
        return {"index": parent & 0xffff, "address": obj, "seat": struct.unpack("<h", seat)[0]} if seat and obj else None

    def free_vehicles(self, near):
        """The vehicles within FLY_FROM of one of the places NEAR that a player could take: [{"index", "at", "facing",
        "place" (which of NEAR)}], those of the first place first."""
        w, got = self.watcher, []
        for idx, _, obj in w.objects((1,)):
            raw = w.read_at(obj, 0x138)
            if raw is None or len(raw) != 0x138:
                continue
            at, facing, up, speed = (struct.unpack_from("<3f", raw, o) for o in (UNIT_CENTRE, VEHICLE_FACING, VEHICLE_UP, VEHICLE_SPEED))
            child, parent = struct.unpack_from("<2i", raw, 0x10)
            if parent != -1 or up[2] <= 0.5 or math.hypot(*speed) >= 0.05 or \
                    any(raw[o] & bit for o, bit in (VEHICLE_WRECK, VEHICLE_CLOSED)) or any(x != x for x in at + facing):
                continue
            driven, n = False, 0
            while child != -1 and n < 16:
                inner = w.object_address(child)
                link, seat = (w.read_at(inner + 0xc, 4), w.read_at(inner + UNIT_SEAT, 2)) if inner else (None, None)
                if link is None:
                    break
                driven |= w.object_type(child) == 0 and seat is not None and struct.unpack("<h", seat)[0] == 0
                child, n = struct.unpack("<i", link)[0], n + 1
            far = min((flat(at, q), k) for k, q in enumerate(near))
            if not driven and far[0] <= FLY_FROM:
                got.append({"index": idx, "at": list(at), "facing": math.degrees(math.atan2(facing[1], facing[0])),
                            "place": min(range(len(near)), key=lambda k: flat(at, near[k])), "off": far[0]})
        return sorted(got, key=lambda v: (v["place"], v["off"]))

    def air_asked(self, u=None):
        """The volume of a flight that an "onward" line leads to and that is not flown yet, or None. The scripts may wait
        for such a volume only once the player sits in a vehicle, so nothing asks for it before. U, the unit on foot: only
        once the volume before it has passed, and beside the way to the vehicle."""
        rules = (self.ways.get("onwards") or {}) if self.ways and not self.ways_off else {}
        for vol, (to, _) in rules.items():
            if to in (self.ways.get("flies") or {}) and to not in self.flown and (u is None or (
                    vol in [v for _, v in self.passed] or to in self.on_again) and
                    self.way_near(to, self.read_box(to).get("volume count"), u) is not None):
                return to
        return None

    def air_step(self, view, pad, now, second, r):
        """No wait gone for and no way walked: into the vehicle for a flight that no script asks for yet."""
        to = self.air_asked(r["unit centre"]) if self.kept is None and self.ways and self.ways.get("flies") else None
        return to is not None and self.fight is None and (
            self.retreat_step(view, pad, now, second, r) or self.board_step(view, pad, now, second, r, to))

    def board_step(self, view, pad, now, second, r, vol=None):
        """On foot, with a "fly" line for the volume waited for (or for VOL): to the vehicle of its "board" line and into
        its seat. False when there is no such line, the unit has flown there already, or it is near the flight's end."""
        vol = self.index if vol is None else vol
        way, u = self.fly_way(vol), r["unit centre"]
        if not way or vol in self.flown or flat(u, way[-1]) <= FLY_AWAY and flat(way[0], way[-1]) > FLY_AWAY:
            return False
        near = [frame_to_world(self.frame, q) for q in self.ways["boards"][vol]]
        b = self.boarding
        if b is None or b["volume"] != vol:
            b = self.boarding = {"volume": vol, "from": second, "tries": {}, "last": None, "walks": 0, "told": None}
        if b["last"] is not None and second - b["last"] < USE_WAIT / 2.0:
            return True
        free = [v for v in self.free_vehicles(near) if b["tries"].get(v["index"], 0) < FLY_TRIES]
        if [v["index"] for v in free] != b["told"]:
            b["told"] = [v["index"] for v in free]
            self._row(second, "vehicles that nobody drives by the flight's start: %s" % ("; ".join(
                "object %d at %s" % (v["index"], " ".join("%.1f" % x for x in self.frame_place(v["at"]))) for v in free) or "none"), r)
        if not free:
            return False
        v = free[0]
        head, tries = math.radians(v["facing"]), b["tries"].get(v["index"], 0)
        mark = [v["at"][0] + FLY_MARK * math.cos(head), v["at"][1] + FLY_MARK * math.sin(head), v["at"][2]]
        side = head + math.radians(FLY_SIDES[tries % len(FLY_SIDES)])
        spot = [mark[0] + FLY_REACH * math.cos(side), mark[1] + FLY_REACH * math.sin(side), u[2]]
        away = flat(u, spot)
        # round the vehicle, not through it: by a place beside it on the unit's own side
        if across(v["at"], u, spot) < 1.0 and away > 1.6:
            turn = math.atan2(u[1] - v["at"][1], u[0] - v["at"][0])
            turn += math.copysign(math.radians(50.0), off(math.degrees(turn), math.degrees(side)))
            spot = [v["at"][0] + 2.2 * math.cos(turn), v["at"][1] + 2.2 * math.sin(turn), u[2]]
            away = flat(u, spot)
        if away > 0.3 and b["walks"] < 40:
            b["walks"] += 1
            reads = max(1, min(LEVEL_SEARCH_READS, int(round(away / max(self.rate_best, self.walk_rate, 0.01)))))
            want = math.radians(off(angles(r["direction"])[1], bearing(u, spot)))
            self._push(view, pad, now, second, r, "walk", [
                ("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]), ("stick", ["left", "0", "0"], "+%dr" % reads)],
                "the level: to a vehicle's seat, %.2f to it (%d reads)" % (away, reads), reads=reads)
            return True
        turned = self.turns
        self.turn_view(view, pad, now, second, r, mark, "at a vehicle", "its seat")
        if self.turns != turned:
            return True
        b["tries"][v["index"]], b["last"], b["walks"] = tries + 1, second, 0
        self._push(view, pad, now, second, r, "switch", [("press", ["x-button", "%dr" % FLY_HOLD])],
                   "the level: into a vehicle's seat, %.2f from its marker (the action button, %d reads, try %d)" % (
                       flat(u, mark), FLY_HOLD, tries + 1), notes=2)
        return True

    def end_flight(self, why, second):
        """The unit is out of its vehicle, or its life is over."""
        if self.flight is not None:
            self.flight["note"].update({"to": round(second, 1), "ended": why})
        self.flight, self.boarding = None, None

    def fly_step(self, view, pad, now, second, r):
        """In a vehicle's first seat with a "fly" line for the volume waited for: along its places with the move stick
        ahead and the view on the next one, the way such a vehicle flies, and out of it over the last. True while the
        unit sits in one."""
        if not self.ways or self.ways_off or not self.ways.get("flies"):
            return False
        seat = self.seat_now()
        if seat is None:
            self.seated = None
            if self.flight is not None:
                f = self.flight
                there = flat(r["unit centre"], f["way"][-1]) <= FLY_AWAY and f["at"] >= len(f["way"]) - 1
                if there:
                    self.flown.add(f["volume"])
                view._step(pad, now, [("drop", []), ("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])],
                           "the level: out of the vehicle")
                self._row(second, "out of the vehicle, %.1f from the flight's end" % flat(r["unit centre"], f["way"][-1]), r)
                self.end_flight("over its end" if there else "before its end", second)
                self.track = []         # (no way back on foot over what was flown)
                self.end_search("the unit has flown", second)
                self.blocked = self.no_gain = 0
                if self.state == "walk":
                    self.state = "scene"
            return False
        raw, look = self.watcher.read_at(seat["address"] + UNIT_CENTRE, 12), self.look_now()
        f, rule = self.flight, self.look_rule(second, pad)
        if raw is None or look is None:
            return True
        at = list(struct.unpack("<3f", raw))
        if f is None:
            vol = self.target[1] if self.target is not None else None
            if self.fly_way(vol) is None:
                # a flight nobody asks for yet: the one the seat was taken for, or, after a set back into a seat with
                # nothing asked for, the one an "onward" line leads to
                vol = self.boarding["volume"] if self.boarding is not None else vol
                if vol is None:
                    self.seated = second if self.seated is None else self.seated
                    if second - self.seated < FLY_ASK:
                        return False
                    vol = self.air_asked()
            way = self.fly_way(vol)
            note = {"volume": vol, "from": round(second, 1), "to": None, "ended": None, "seat": seat["seat"]}
            if len(self.flights) < 40:
                self.flights.append(note)
            if way:
                near = min(range(len(way)), key=lambda j: math.dist(at, way[j])) if flat(way[0], way[-1]) > FLY_AWAY else 0
            if self.retreat is not None:
                self.end_retreat("in a vehicle", second, r)
            if self.fight is not None:
                self.end_fight("in a vehicle", second, r)
            if self.kept is not None:
                self.end_way("in a vehicle", second, r)
            self.push = None
            f = self.flight = {"volume": vol, "way": way or [at], "at": near if way else 0, "note": note, "sent": -1e9, "till": -1e9,
                               "still": second, "was": at, "back": -1e9, "out": -1e9, "told": -1e9, "whole": bool(way)}
            self._row(second, "in a vehicle's seat %d: %s" % (seat["seat"], "a flight of %d places, from place %d" % (
                len(way), f["at"] + 1) if way else "no flight is asked for, out of it"), None)
        self.gained(second, "in the air")
        way, last = f["way"], len(f["way"]) - 1
        if math.dist(at, f["was"]) >= 0.5:
            f["was"], f["still"] = at, second
        while f["at"] < last and math.dist(at, way[f["at"]]) < (FLY_NEAR if f["at"] < last - 1 else FLY_LAST):
            f["at"] += 1
        to = way[f["at"]]
        far = math.dist(at, to)
        if not f["whole"] or seat["seat"] != 0 or rule is None or f["at"] == last and (
                far < FLY_OUT or flat(at, to) < 1.5 * FLY_OUT and at[2] < to[2] + 1.1):
            if second - f["out"] >= USE_WAIT / 2.0:
                f["out"] = second
                self._row(second, "out of the vehicle, %.1f from the flight's end (the action button)" % math.dist(at, way[-1]), None)
                view._step(pad, now, [("drop", []), ("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"]),
                                      ("press", ["x-button", "%dr" % FLY_HOLD])], "the level: out of the vehicle")
            return True
        if second - f["still"] >= FLY_STILL and second >= f["back"] + FLY_STILL:
            f["back"], f["still"] = second + FLY_BACK, second + FLY_BACK
            self._row(second, "the vehicle stands: back for %.1f s" % FLY_BACK, None)
        if now < f["till"]:
            return True
        pitch, yaw = look
        side, up = off(yaw, bearing(at, to)), math.degrees(math.atan2(to[2] - at[2], max(flat(at, to), 0.5))) - pitch
        ahead = -1.0 if f["back"] > second else 0.0 if abs(side) > FLY_TURN else 1.0 if far > 20.0 or f["at"] < last - 1 else \
            0.6 if far > 8.0 else 0.35
        held = self.watch_value(LOOK_AT_NOW)
        held = [min(5.0, max(0.0, h)) if h == h else 0.0 for h in held] if held else [0.0, 0.0]
        side, up = (max(-60.0, min(60.0, e)) for e in (side if abs(side) >= 1.0 else 0.0, up if abs(up) >= 2.0 else 0.0))
        v, long = rule.push(side, up, LOOK_LEAST, held)
        a, b = rule.stick(v[0], v[1])
        a, b = -a * self.turn_sign, b * (-1 if view.inverted else 1) * self.pitch_sign
        steps = [("drop", []), ("stick", ["left", "0", "%.2f" % ahead])]
        if a or b:
            steps += [("stick", ["right", "%.3f" % a, "%.3f" % b]), ("stick", ["right", "0", "0"], "+%.3f" % long)]
        else:
            long = 0.0
            steps.append(("stick", ["right", "0", "0"]))
        steps.append(("stick", ["left", "0", "0"], "+2"))       # (should the harness be held up)
        view._step(pad, now, steps, "the level: in the air")
        f["till"] = now + long + self.look_lag + max(view.frame_time if view.frame_time < 0.2 else 0.05, 1.0 / 30.0)
        if second - f["told"] >= 2.0:
            f["told"] = second
            self._row(second, "in the air at %s: %.1f to place %d of %d, %+.0f and %+.0f degrees off" % (
                " ".join("%.1f" % x for x in self.frame_place(at)), far, f["at"] + 1, len(way), side, up), None)
        return True

    # ---- what hangs there and is struck down with a blade

    def cuts_left(self, u):
        """The things of the "cut" lines still to be struck down that the unit at U is near to: [{"volume", "object",
        "place" (in the world), "health", "away"}], the nearest first."""
        rules, w = (self.ways.get("cuts") or {}) if self.ways and not self.ways_off else {}, self.watcher
        if not rules or not hasattr(w, "named_object"):
            return []
        passed, got = [v for _, v in self.passed], []
        for vol, rule in rules.items():
            if vol in passed or not all(self.global_is(*q) for q in rule["tests"]):
                continue
            for thing, mark in rule["things"]:
                whole, at = w.named_object(thing), w.named_object(mark)
                raw, place = w.read_at(whole + OBJECT_VITALITY, 16) if whole else None, w.read_at(at + UNIT_CENTRE, 12) if at else None
                if raw is None or place is None:
                    continue
                health, place = struct.unpack("<4f", raw)[2], list(struct.unpack("<3f", place))
                if health > 0.0 and flat(u, place) <= CUT_FAR and abs(place[2] - u[2]) <= CUT_HIGH:
                    got.append({"volume": vol, "object": thing, "place": place, "health": health, "away": flat(u, place)})
        return sorted(got, key=lambda c: c["away"])

    def global_is(self, number, how, value):
        """Whether the script global NUMBER reads (its low byte; HOW "is") or does not read ("not") VALUE; False when it is not read."""
        now = self.watch_value(script_global_spec(number))
        return isinstance(now, int) and ((now & 0xff) == value) == (how == "is")

    def cut_step(self, view, pad, now, second, r):
        """One step at what a "cut" line names: a blade taken up, held in hand, and the nearest of those things struck
        until it is gone. False when there is nothing to strike down here."""
        u = r["unit centre"]
        if self.arms is None or self.seat_now() is not None or self.riding(u, second):
            return False
        left, c = self.cuts_left(u), self.cut
        if c is not None and c["note"]["gone"] is None and not any(q["object"] == c["object"] for q in left):
            whole = self.watcher.named_object(c["object"])
            raw = self.watcher.read_at(whole + OBJECT_VITALITY, 16) if whole else None
            if raw is not None and struct.unpack("<4f", raw)[2] > 0.0:
                # (the unit fell, or the level was set back)
                self._row(second, "object %d is out of reach, and whole (health %.2f)" % (
                    c["object"], struct.unpack("<4f", raw)[2]), r)
            else:
                c["note"]["gone"] = round(second, 1)
                self._row(second, "object %d is struck down, with %d strokes" % (c["object"], c["note"]["strokes"]), r)
            if self.kept is not None and self.kept is c.get("walk"):
                self.kept = None
            c = self.cut = None
        left = [q for q in left if q["object"] not in self.cut_rests or self.cut_rests[q["object"]] <= second]
        if not left:
            return False
        if self.retreat_step(view, pad, now, second, r):
            return True
        at = next((q for q in left if c is not None and q["object"] == c["object"]), left[0])
        if c is None or c["object"] != at["object"]:
            note = {"volume": at["volume"], "object": at["object"], "run second": round(second, 1), "strokes": 0,
                    "blades": 0, "health": round(at["health"], 3), "gone": None}
            self.cuts.append(note)
            c = self.cut = {"object": at["object"], "note": note, "health": at["health"], "vain": 0, "last": None, "goes": {}}
            self.end_hunt("something is to be struck down", second)
            self._row(second, "object %d is to be struck down, %.1f away at %s (health %.2f)" % (
                at["object"], at["away"], " ".join("%.1f" % x for x in self.frame_place(at["place"])), at["health"]), r)
        # the blades' kinds, by those that lie where the file says
        w, lying, seen = self.watcher, [], []
        places = [frame_to_world(self.frame, q) for q in self.ways["blades"][at["volume"]]] if self.frame is not None else []
        for idx, _, obj in w.objects(OBJECT_WEAPON_TYPES):
            raw = w.read_at(obj + UNIT_CENTRE, 12)
            if raw is None or not lies_free(w, obj):
                continue
            seen.append((weapon_kind(w, obj), idx, list(struct.unpack("<3f", raw))))
        self.cut_kinds |= blade_kinds(seen, places)
        lying = [(flat(u, q), idx, q) for kind, idx, q in seen if kind in self.cut_kinds and abs(q[2] - u[2]) <= CUT_HIGH]
        held = self.arms["held"]
        mine = [x for x in held if x.get("kind") in self.cut_kinds and x["loaded"] + x["spare"] >= CUT_LEAST]
        if not mine:
            lying = [q for q in sorted(lying) if c["goes"].get(q[1], {}).get("pushes", 0) < CUT_PUSHES]
            if not lying:
                self.cut_rests[at["object"]] = second + CUT_REST
                self._row(second, "no blade lies near: object %d is let be for %g s" % (at["object"], CUT_REST), r)
                return False
            _, idx, place = lying[0]
            if self.cut_walk(view, pad, now, second, r, c, idx, place, LEVEL_ARMS_AT, "a blade"):
                return True
            hand, least = self.in_hand(), min(held, key=lambda x: x["loaded"] + x["spare"]) if held else None
            if len(held) > 1 and hand is not None and hand is not least and self.swap_over(
                    view, pad, now, second, r, "to give it up for a blade"):
                return True
            c["goes"].setdefault(idx, {"plans": 0, "pushes": 0})["pushes"] += 3
            c["note"]["blades"] += 1
            self._push(view, pad, now, second, r, "take", [("press", ["x-button", "%dr" % LEVEL_ARMS_HOLD])],
                       "the level: a blade taken up (the action button, %d reads)" % LEVEL_ARMS_HOLD, notes=2)
            return True
        hand = self.in_hand()
        if hand not in mine and self.swap_over(view, pad, now, second, r, "a blade"):
            return True
        if c["health"] > at["health"] + 1e-4:
            c["health"], c["vain"] = at["health"], 0
        reach = CUT_AT if c["vain"] < CUT_STROKES else 0.4
        if self.cut_walk(view, pad, now, second, r, c, "thing", at["place"], reach, "object %d" % at["object"]):
            return True
        if c["last"] is not None and second - c["last"] < CUT_EVERY:
            return True
        turned = self.turns
        self.turn_view(view, pad, now, second, r, at["place"], "before what is struck down", "it")
        if self.turns != turned:
            return True
        tilt = math.degrees(math.atan2(at["place"][2] - r["point"][2], max(flat(u, at["place"]), 0.3))) - angles(r["direction"])[0]
        if abs(tilt) > USE_PITCH and c.get("tilts", 0) < 6:
            c["tilts"] = c.get("tilts", 0) + 1
            reads = max(1, min(DEVICE_TURN_READS, int(round(abs(tilt) / max(self.pitch_rate, 0.5)))))
            y = (1 if tilt > 0 else -1) * (-1 if view.inverted else 1) * self.pitch_sign * self.pitch_deflect
            self._push(view, pad, now, second, r, "tilt",
                       [("stick", ["right", "0", "%.2f" % y]), ("stick", ["right", "0", "0"], "+%dr" % reads)],
                       "the level: before what is struck down, the view %s %d reads (%.0f degrees)" % (
                           "up" if tilt > 0 else "down", reads, abs(tilt)), reads=reads, want=tilt)
            return True
        c["last"], c["tilts"] = second, 0
        c["vain"] += 1
        c["note"]["strokes"] += 1
        self.gained(second, "a stroke at object %d" % at["object"])
        if c["vain"] >= 3 * CUT_STROKES:
            c["vain"] = 0
            self.cut_rests[at["object"]] = second + CUT_REST
            self._row(second, "%d strokes took nothing from object %d: let be for %g s" % (3 * CUT_STROKES, at["object"], CUT_REST), r)
            return False
        self._push(view, pad, now, second, r, "fire", [("press", ["right-trigger", "3t"])],
                   "the level: a stroke at object %d, %.2f away (health %.2f)" % (at["object"], at["away"], at["health"]))
        return True

    def swap_over(self, view, pad, now, second, r, why):
        """The other weapon in hand, no sooner than LEVEL_ARMS_SWAP after the last change: False when it is too soon."""
        if self.swapped_at is not None and second - self.swapped_at < LEVEL_ARMS_SWAP:
            return False
        self.swapped_at = second
        self.swaps += 1
        self._push(view, pad, now, second, r, "swap", [("press", ["y-button", "4t"]), ("stick", ["right", "0", "0"], "+20t")],
                   "the level: the other weapon in hand, %s" % why)
        return True

    def cut_walk(self, view, pad, now, second, r, c, key, place, near, words):
        """A step toward PLACE for the thing C is about, by a planned way and its last steps straight. False once the unit
        is within NEAR of it, flat, or nothing brings it nearer."""
        u, go = r["unit centre"], c["goes"].setdefault(key, {"plans": 0, "pushes": 0})
        away, walk = flat(u, place), c.get("walk")
        # (a thing may hang over a gap; a blade lies on the floor, and a straight push at one 2.1 away led over a gap)
        short = CUT_SHORT if key == "thing" else CUT_LYING
        mine = walk is not None and self.kept is walk
        if away <= near and abs(u[2] - place[2]) <= CUT_HIGH:
            if mine:
                self.kept = None
            c["walk"] = None
            return False
        if mine:
            if math.dist(c["to"], place) <= CUT_BLADE and self.follow_way(view, pad, now, second, r):
                return True
            self.kept = c["walk"] = None
        if c.get("asked") is not None:
            a = self.planner.answer(c["asked"]) if self.planner is not None else {}
            if a is None and second - c["asked at"] < PLAN_WAIT and self.planner.problem is None:
                return True
            c["asked"], way = None, (a or {}).get("way")
            if way and (a.get("whole") or (a.get("left") or 0.0) <= short):
                note = {"volume": None, "run second": round(second, 1), "places": len(way), "joined": 1, "reached": 0, "pushes": 0,
                        "failed": 0, "backs": 0, "ended": None, "to": None, "planned": True}
                if len(self.kept_notes) < 60:
                    self.kept_notes.append(note)
                self.kept = c["walk"] = {"volume": None, "places": [list(q[:3]) for q in way], "hows": [q[3] for q in way],
                                         "runs": [False] * len(way), "at": 0, "fails": 0, "backs": 0, "note": note, "planned": True}
                c["to"] = list(place)
                self._row(second, "a planned way to %s: %d places, %.1f long" % (words, len(way), a.get("length") or 0.0), r)
                return self.follow_way(view, pad, now, second, r)
        if away > short and go["plans"] < CUT_PLANS and self.planner is not None:
            go["plans"] += 1
            self.kept = None
            c["asked"] = self.planner.ask(dict(self.carriers_asked(u), **{
                "from": list(u), "to": list(place), "near": short, "blocked": self.plan_held[-40:],
                "avoid": self.edge_holes() + [list(t) for t in self.things.values()]}))
            c["asked at"] = second
            return c["asked"] is not None
        if go["pushes"] >= CUT_PUSHES:
            return False
        go["pushes"] += 1
        reads = max(1, min(LEVEL_SEARCH_READS, int(round((away - near + 0.1) / max(self.rate_best, self.walk_rate, 0.01)))))
        want = math.radians(off(angles(r["direction"])[1], bearing(u, place)))
        self.walks += 1
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                    ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: straight to %s, %.2f away (%d reads)" % (words, away, reads), reads=reads)
        return True

    def look_round(self, view, pad, now, second, r, since=None):
        """A long stand's look round: a turn of the view to the right every
        LEVEL_STAND_LOOK_EVERY seconds once the stand has lasted
        LEVEL_STAND_LOOK, counted in the stand's record. SINCE: when a
        stand of no script's began (a wait that asks the player out)."""
        since = self.stand_for[1] if since is None else since
        if second - since < LEVEL_STAND_LOOK or second - max(since, self.looked_at) < LEVEL_STAND_LOOK_EVERY:
            return
        self.looked_at = second
        reads = max(1, min(LEVEL_STAND_TURN_READS, int(round(LEVEL_STAND_TURN / max(self.turn_rate, 0.5)))))
        x = self.turn_sign * self.turn_deflect
        if self.stands and self.stands[-1]["to"] is None:
            self.stands[-1]["looks"] = self.stands[-1].get("looks", 0) + 1
        self.turns += 1
        self._push(view, pad, now, second, r, "turn",
                   [("stick", ["right", "%.2f" % x, "0"]), ("stick", ["right", "0", "0"], "+%dr" % reads)],
                   "the level: standing, a look round (a turn right %d reads)" % reads, reads=reads,
                   want=-LEVEL_STAND_TURN)

    def poll(self, view, pad, now, second, samples):
        self.last_second = second
        if self.done_at is None:
            self.done_at = second
        if (self.trigger_on or self.left_on) and self.push is None and self.fight is None and not self.dashing(second):
            self.let_go(view, pad, now, "the fight is over")
        if self.save_step(view, pad, now, second):
            return
        if not self.taken and getattr(view, "volume", None) is not None:
            v = view.volume
            self.turn_rate, self.turn_sign, self.turn_deflect = v.turn_rate, v.turn_sign, v.turn_deflect
            self.walk_rate, self.taken = v.walk_rate, True
        threads, at = self.scripts.newest()
        tests = self.note_waits(threads, second) if at is not None else None
        fresh = at is not None and at != self.last_read
        self.last_read = at
        if fresh:
            # the run seconds of the last two fresh script reads: a set back
            # is seen at the second, so the reload came after the first
            self.fresh_before, self.fresh_at = self.fresh_at, second
        if fresh and hasattr(self.scripts, "game_time"):
            gt = self.scripts.game_time()
            if gt is not None:
                count, other = self.volume_total(), False
                if self.level_count is None:
                    self.level_count = count
                elif count is not None and count != self.level_count:
                    # with the time's fall, or at the second read in a row
                    # (the count and the time are not read at one instant)
                    other = self.count_new == count or (
                        self.time_high is not None and gt < self.time_high - REVERT_BACK)
                    self.count_new = count
                else:
                    self.count_new = None
                if other:
                    was, self.level_count, self.count_new = self.level_count, count, None
                    self.set_back(view, pad, now, second, gt, "another level began (%d trigger volumes, %d before)" % (
                        count, was))
                    self.new_level(second, gt, was)
                    self.time_high = gt
                    return
                if self.levels and "play began" not in self.levels[-1] and self.time_high is not None and \
                        gt < self.time_high - REVERT_BACK and gt <= LEVEL_PLAY_FROM and not self.passed:
                    # a level's clock starts once more as its opening scene
                    # ends (2,225 ticks to 48 and 2,195 to 22 in the level
                    # after the third): no death
                    self.set_back(view, pad, now, second, gt, "the level's play begins, its opening scene over")
                    self.levels[-1]["play began"] = [round(second, 1), self.time_high, gt]
                    self.time_high = gt
                    return
                if self.time_high is not None and gt < self.time_high - REVERT_BACK and (
                        self.passed or self.left or self.target is not None or self.stand_for is not None or
                        self.kept is not None or self.cut is not None or self.track):
                    # (with no wait known too, where the unit has walked: an old way gone on with from the checkpoint led
                    # over the gaps of a floor)
                    self.set_back(view, pad, now, second, gt)
                    self.time_high = gt
                    return
                if self.time_high is not None and gt < self.time_high - REVERT_BACK:
                    self.forget_volumes(gt)
                if self.time_high is None or gt > self.time_high or gt < self.time_high - REVERT_BACK:
                    self.time_high = gt
                if self.change is not None and self.structure_now() == self.change["from"]:
                    # (the index read after the scripts were: whatever they
                    # waited for then, the change had not been made)
                    self.change["not yet at"] = gt
        if fresh and self.target is not None and self.change is None and tests is not None:
            # Counted under a push too (43's wait was seen gone
            # 62 s after its box: a fight of 51 s lay between)
            self.gone = 0 if self.target in tests else self.gone + 1
        self.read_vitals(second)
        self.read_doors(second)
        self.answer_plans(second)
        newest = self.read(samples)
        if newest is None:
            return
        self.unit_at = newest.get("unit centre") or self.unit_at
        self.read_carrier(second)
        if self.fly_step(view, pad, now, second, newest):
            return
        self.read_sight(second, newest)
        if self.push:
            p = self.push
            seen = getattr(pad, "made_lines", {}).get(p["line"])
            if p["ended"] is None:
                if seen and seen[1] >= p["notes"]:
                    p["ended"] = second - max(0.0, now - seen[0])
                elif second - p["began"] > DEVICE_LOST:
                    p["ended"] = second
                else:
                    return
            settle = max(LEVEL_FIGHT_SETTLE, view.frame_time) if p.get("quick") else max(
                LEVEL_SETTLE, 2.0 * view.frame_time)
            if self.look_walk and self.by_look and p["kind"] in ("walk", "turn"):
                # Neither the unit's place nor its look waits for a picture
                settle = min(settle, LOOK_WALK_SETTLE)
            if second < p["ended"] + settle:
                return
            r = self.read(samples, p["ended"] + settle)
            if r is None:
                if second < p["ended"] + settle + DEVICE_LOST:
                    return
                r = newest
            self.push = None
            self.judge(view, p, r, second)
            self.dash_at = second if p.get("dash") else None
            if self.dash_at is None:
                return
            newest = r                  # (a dash's next push at once)
        if tests:
            tests = self.standing_boxes(tests, second, newest)
        # the wait answered now: passed once no thread tests its volume for
        # a few reads in a row
        if self.target is not None and self.change is not None:
            # a structure change: done once the current structure's index
            # reads another than the row's
            now_at = self.structure_now() if fresh else self.change["from"]
            if now_at is not None and now_at != self.change["from"]:
                self.passed.append(self.target)
                self.went[self.target[1]] = self.time_high or 0
                self.stand_for, self.stand_doing = [self.target[0], second], None
                if self.kept is not None:
                    self.kept["note"]["ended"], self.kept["note"]["to"] = "the structure changed", round(second, 1)
                    self.kept = None
                self.hop["passed at"] = self.change["done at"] = round(second, 1)
                self.change["became"] = now_at
                self.structures_left[self.change["from"]] = self.change.pop("not yet at", 0)
                self._row(second, "the level's structure index went from %d to %d: the change is done" % (
                    self.change["from"], now_at), newest)
                self.end_search("the structure changed", second)
                self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0
                self.change = None
                return
            if self.state == "inside" and self.inside_since is not None and \
                    newest["second"] - self.inside_since >= STRUCTURE_INSIDE:
                self.left.add(self.target)
                self.change["left"] = round(second, 1)
                self._row(second, "inside volume %d for %.0f s and the structure index still %d: this row is left "
                                  "alone" % (self.index, newest["second"] - self.inside_since, self.change["from"]),
                          newest)
                self.end_search("the structure did not change", second)
                self.inside_seconds += newest["second"] - self.inside_since
                self.inside_since = None
                self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0
                self.change = None
                return
        elif self.target is not None and self.gone >= LEVEL_WAIT_GONE:
            self.passed.append(self.target)
            self.went[self.target[1]] = self.time_high or 0
            self.stand_for, self.stand_doing = [self.target[0], second], None
            if self.kept is not None and self.target not in self.outs and "through" not in self.kept:
                self.kept["note"]["ended"], self.kept["note"]["to"] = "the wait passed", round(second, 1)
                self.kept = None
            self.begin_stand_place(self.target[1], (self.box or {}).get("volume count"), second)
            self.hop["passed at"] = round(second, 1)
            self._row(second, "script %d no longer tests volume %d: the wait passed" % self.target, newest)
            self.end_search("the wait passed")
            vol, seconds = ((self.ways.get("onwards") or {}) if self.ways and not self.ways_off else {}).get(
                self.target[1], (None, 0.0))
            late = vol is not None and seconds <= 0.0 and self.kept is None and self.hop.get("through") is None and \
                self.change is None and self.target not in self.outs
            passed, count = self.target[1], (self.box or {}).get("volume count")
            self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0
            if late:
                # The wait passed before a read showed the unit in its box, and its script had ended, so neither
                # walk_through nor a stand's walk_onward began the way on (one run stood beside volume 104's road)
                self._row(second, "volume %d's wait passed before the unit was seen in its box: the way file's way on to "
                                  "volume %d is walked at once" % (passed, vol), newest)
                self.begin_way(vol, count, second, newest, on=True)
                if self.kept is not None:
                    self.kept["through"] = passed
                    self.hop["through"], self.hop["through at"] = vol, round(second, 1)
            return
        view_given = self.view_given(samples, newest)
        # On board of an object nothing else has the unit
        if view_given and self.deck_step(view, pad, now, second, newest, tests):
            return
        # The fight before anything else, then the stand after a
        # set back
        if view_given and (self.hops or self.resumed or self.passed or self.stand_for is not None) and \
                self.dodge_step(view, pad, now, second, newest):
            return
        if view_given and self.fight_step(view, pad, now, second, newest):
            return
        if view_given and self.load_step(view, pad, now, second, newest):
            return
        if view_given:
            self.turn_to_way(tests, second, newest)
        if view_given and self.shut_out and self.stand_for is None and self.kept is None:
            wait = self.door_opened(tests, second, newest)
            if wait is not None and wait == self.target and self.state == "walk":
                self.end_search("the door on the way is open", second)
                self.begin_way(self.index, (self.box or {}).get("volume count"), second, newest)
        if view_given and self.save_wanted(None):
            self.begin_save(view, pad, now, second, None, newest)
            return
        if view_given:
            self.note_gain(newest, second, threads)
            self.note_nobody(second, threads)
            why = self.stuck(newest, second)
            if why is not None:
                self.begin_save(view, pad, now, second, None, newest, back=why)
                return
        if self.back_rest is not None:
            b, v = self.back_rest, self.vital
            full = v is None or v["max shield"] <= 0.0 or (v["second"] >= b["from"] and
                                                           v["shield"] >= LEVEL_SHIELD_FULL)
            # (hit while it stands there, the checkpoint is in somebody's fire: on at once)
            if (self.hit_at is None or self.hit_at <= b["from"]) and (
                    second < b["until"] or (not full and second < b["until"] + LEVEL_RETREAT_MOST)):
                return
            self.back_rests.append([round(b["from"], 1), round(second, 1), b["of"]])
            self.back_rest = None
        if self.target is not None and self.search is not None and self.kept is None:
            self.reread_ways(second)            # (a search can last minutes)
        if view_given and self.ways and self.ways.get("cuts") and self.cut_step(view, pad, now, second, newest):
            return
        if view_given and self.state != "inside" and (self.arm_step(view, pad, now, second, newest) or
                                                      self.fetch_step(view, pad, now, second, newest)):
            return
        if self.target is None:
            if not view_given:
                return
            if self.ways and self.frame_read is None and not self.frame_over:
                # the run's own settled read of the player's start, before
                # the first push in the level: WAY_FRAME_WAIT seconds for it
                if self.frame_first is None:
                    self.frame_first = second
                if not self.note_frame(second, newest):
                    if second - self.frame_first < WAY_FRAME_WAIT:
                        return
                    self.frame_over = True
                    self._row(second, "the player's start was not read settled in %g s: %s" % (
                        WAY_FRAME_WAIT, "the way file's start line alone gives the frame" if self.frame is not None
                        else "no frame for the way file's places, its ways are not used"), None)
            if self.air_step(view, pad, now, second, newest):
                return
            own = None
            if self.stand_for is not None and at is not None:
                if self.kept is None:
                    # (one run stood 170 s for a squad while the goal that had to come first was in the file)
                    self.reread_ways(second)
                own = self.stand_by(threads, tests, second, newest)
                if own is None:
                    self.walk_onward(second, newest)
                    if self.kept is not None:
                        # The way of a wait that asked the player
                        # to be out of its box, walked on to its end
                        if "through" in self.kept:
                            if self.follow_through(view, pad, now, second, newest):
                                return
                        elif self.retreat_step(view, pad, now, second, newest) or \
                                self.follow_way(view, pad, now, second, newest):
                            return
                    elif self.retreat_step(view, pad, now, second, newest):
                        # From a stand too. One run stood for a
                        # squad at the shut door before volume 21, 3.5 to
                        # 5.5 from four enemies, its shield at nothing for
                        # 36 s, until it was dead
                        return
                    if self.sally_step(view, pad, now, second, newest):
                        return
                    if not self.stand_walk(view, pad, now, second, newest) and \
                            not self.hunt_step(view, pad, now, second, newest):
                        self.look_round(view, pad, now, second, newest)
                    return
                self.end_stand_place("the stand ended", second, newest)
                if self.kept is not None and "through" not in self.kept:
                    self.end_way("the stand ended", second, newest)
            # the waits' volumes by the flat distance from the player's unit
            # to each box's middle, the nearest first (the level's first waits
            # are often several, one a way on); the script that passed last
            # first
            order = []
            self.reread_ways(second)
            self.ways_here(self.volume_total())     # (the level's own file, before its goals are asked)
            # a way file's hold under way: its wait alone, whatever other
            # wait is nearer (earlier runs: the first poll of a hold
            # stood, the next took another script's nearer wait and the
            # held walk was never made, 5 runs of 5)
            # A wait the file holds is held from the read that first shows
            # it, before any other wait is gone for.
            key = None
            if self.hold is not None and self.hold["to"] is None:
                if tests is None:
                    return
                key = (self.hold["script"], self.hold["volume"])
                if key not in tests:
                    self.hold["to"] = round(second, 1)
                    self.hold["why"] = "script %d no longer waits for volume %d" % key
                    self._row(second, "the hold on volume %d ends: %s" % (key[1], self.hold["why"]), None)
                    self.hold, key = None, None
            if key is None and self.ways and not self.ways_off:
                for script, vol in own or tests or []:
                    if vol in self.ways["holds"] and (script, vol) not in self.held_done and \
                            (script, vol) not in self.passed and (script, vol) not in self.left and \
                            self.ways_here(self.read_box(vol).get("volume count")):
                        key = (script, vol)
                        break
            holding = key is not None
            if holding:
                own = [key]
            # The rows of the level's table of structure changes
            # while a thread waits on the structure index: before the
            # volume waits when a stand ended for that script (it has to go
            # on), after them otherwise (rank 0 and 2; a volume wait 1)
            wanted = [(1, script, vol, None) for script, vol in own or tests or []]
            goals = self.goals()
            self.tell_goals(second)
            if goals and not holding:
                wanted = [(1 + self.goal_rank(vol), script, vol, None) for script, vol in self.goal_waits(tests)]
                change = self.goal_change(threads)
                if change is not None:
                    wanted.append((1 + change[0],) + change[1:])
            elif at is not None and not holding:
                for script, vol, row, first in self.structure_waits(threads, second):
                    # (a row that leads away from the index waited for after the others)
                    wanted.append(((0 if first else 2) + 0.5 * row["away"], script, vol, row))
            # Nor a row that comes after them just after a wait
            # has passed: the scripts' next waits take some seconds to come
            # (a slow run went for volume 4 before 43 was asked for)
            if not goals and self.hop is not None and self.hop.get("passed at") is not None and \
                    second - self.hop["passed at"] < LEVEL_ROW_AFTER:
                wanted = [w for w in wanted if w[3] is None or w[0] < 2]
            # A wait the way file says is too early yet. Script 344
            # waits for volume 16 from the structure change on; the wall on the
            # way there goes as script 341 ends, with a blast at it. After a
            # set back the answer went for 344's wait at once: 5 walks stood at
            # the wall, and 3 set backs came beside it, by the blast.
            late = [w for w in wanted if w[3] is None and self.too_early(w[1], w[2], second)]
            wanted = [w for w in wanted if not (w[3] is None and w in late)]
            if late and goals:
                # Nor a later goal before one that is too early (volume
                # 41 is asked for from the level's start, 16's gate still shut)
                wanted = [w for w in wanted if w[0] < min(v[0] for v in late)]
            elif late:
                # Nor is a structure row that comes after the
                # volume waits gone for when its way leads on through the
                # box of one that is only too early (a run from a save
                # before volume 45 went for the row back by volume 2 at
                # once, past 45 and 16's wall)
                wanted = [w for w in wanted if w[3] is None or w[0] < 2 or not any(
                    self.way_through(w[2], v[2], newest["unit centre"]) for v in late)]
            # A wait the way file has a way for (one of its
            # places within WAY_JOIN of the unit) before any other, however
            # near (earlier runs: after a set back near volume 0
            # script 338 waited for volume 8 or volume 9; the answer took
            # volume 9, nearer, with no way kept, behind a wall, and searched
            # for it to the run's end in 4 runs of 4, while the way to
            # volume 8 began beside the unit)
            for rank, script, vol, row in wanted:
                if (script, vol) in self.passed or (script, vol) in self.left:
                    continue
                box = self.read_box(vol)
                far = None
                if all(box.get(k) is not None for k in ("volume forward", "volume up", "volume position",
                                                        "volume extents")):
                    far = flat(newest["unit centre"], volume_centre(box["volume position"], box["volume forward"],
                                                                    box["volume up"], box["volume extents"]))
                    if row is None:
                        self.distances.setdefault((script, vol), round(far, 2))
                no_way = 0 if self.way_first and self.way_near(vol, box.get("volume count"),
                                                               newest["unit centre"]) is not None else 1
                if goals:
                    no_way = 0
                order.append((no_way, rank, far is None, far or 0.0, script, vol, box, row))
            if not [o for o in order if o[0] == 0 or (not o[2] and o[3] <= WAY_ELSE)]:
                for rank, script, vol, row in wanted:
                    key = (script, vol)
                    if key not in self.left or key in self.passed or self.again.get(key, 0) >= WAY_AGAIN or \
                            not self.ways or self.ways_off or vol not in self.ways["ways"]:
                        continue
                    box = self.read_box(vol)
                    if not self.ways_here(box.get("volume count")) or box.get("volume position") is None:
                        continue
                    self.again[key] = self.again.get(key, 0) + 1
                    self.left.discard(key)
                    self._row(second, "script %d's volume %d gone for again (%d of %d times): the way file has a way to "
                                      "it, and no other wait is within %g" % (
                                          script, vol, self.again[key], WAY_AGAIN, WAY_ELSE), None)
                    order = [(0, rank, False, flat(newest["unit centre"], volume_centre(
                        box["volume position"], box["volume forward"], box["volume up"], box["volume extents"])),
                        script, vol, box, row)]
                    break
            if not holding and own is None and self.squad_first(threads, order, second, newest):
                return
            # A wait whose way leads to another one's goes before it
            # (volume 42's landing before 17, above it and nearer)
            near = [o[5] for o in order if o[0] == 0]
            order.sort(key=lambda o: (o[0], sum(v in self.linked_way(o[5], self.ways)[1][1:] for v in near)
                                      if o[0] == 0 and not goals else 0) + o[1:4])
            if order and order[0][0] == 0 and [o for o in order[1:] if o[0] == 1 and (o[1], o[2], o[3]) < (
                    order[0][1], order[0][2], order[0][3])]:
                key = (order[0][4], order[0][5])
                if key not in self.way_firsts:
                    self.way_firsts.add(key)
                    self._row(second, "script %d's wait for volume %d goes first: the way file has a way to it near "
                                      "the unit, and none to the nearer wait%s" % (
                                          key[0], key[1], "s" if len(order) > 2 else ""), None)
            for no_way, rank, _, _, script, vol, box, row in order:
                count, obj = box.get("volume count"), box.get("volume object")
                if any(box.get(k) is None for k in ("volume forward", "volume up", "volume position",
                                                    "volume extents")) or (count is not None and
                                                                           not 0 <= vol < count):
                    self.left.add((script, vol))
                    self._row(second, "script %d tests volume %d, which cannot be read (of %s volumes): left alone" % (
                        script, vol, count), None)
                    continue
                if obj is not None and obj != VOLUME_NONE and box.get("carried by") is None:
                    self.left.add((script, vol))
                    self._row(second, "script %d tests volume %d, placed on an object (its object name %d): left "
                                      "alone" % (script, vol, obj), None)
                    continue
                if self.held(script, vol, count, second):
                    return          # a way file's hold: the player stands
                if row is None and self.save_wanted(vol):
                    if view_given and self.load_step(view, pad, now, second, newest, SAVE_LOADED):
                        return
                    self.begin_save(view, pad, now, second, vol, newest)
                    return
                self.end_hunt("a wait is gone for", second)
                self.target, self.index, self.box, self.gone = (script, vol), vol, box, 0
                self.search, self.no_gain = None, 0
                self.fine, self.fine_note, self.fine_over = None, None, False
                self.fine_rest, self.fine_from = None, None
                self.change, self.onward = None, None
                self.kept = None
                self.out_since, self.out_there = None, False
                self.centre = volume_centre(box["volume position"], box["volume forward"], box["volume up"],
                                            box["volume extents"])
                self.extents = list(box["volume extents"])
                self.facts = {"count": count, "extents": [round(e, 2) for e in self.extents],
                              "centre to the player": round(flat(newest["point"], self.centre), 2)}
                self.hop = {"script": script, "index": vol, "read at": round(second, 1), "view at": None,
                            "began": None, "inside at": None, "passed at": None, "nearest": None,
                            "distance": round(flat(newest["unit centre"], self.centre), 2),
                            "extents": [round(e, 2) for e in self.extents]}
                self.hops.append(self.hop)
                self.state, self.chained, self.nothing = "scene", None, None
                if no_way and rank >= 1:
                    self.hop["no way near"] = True
                if row is not None:
                    self.change = {"script": script, "row": row["row"], "volume": vol, "from": row["from"],
                                   "to": row["to"], "wanted": row.get("wanted"), "run second": round(second, 1),
                                   "done at": None, "became": None, "left": None}
                    self.hop["structure"] = [row["row"], row["from"], row["to"]]
                    if len(self.changes) < 40:
                        self.changes.append(self.change)
                    self._row(second, "script %d waits on the level's structure index (now %d%s): row %d of the "
                                      "level's table changes it to %d in volume %d (its box %s, %.2f away, flat)" % (
                                          script, row["from"],
                                          "" if row.get("wanted") is None else ", compared with %d" % row["wanted"],
                                          row["row"], row["to"], vol, " by ".join("%.2f" % e for e in self.extents),
                                          self.hop["distance"]), None)
                else:
                    self._row(second, "script %d waits for volume %d (its box %s, %.2f away, flat)%s" % (
                        script, vol, " by ".join("%.2f" % e for e in self.extents), self.hop["distance"],
                        ": the player is to be out of it" if (script, vol) in self.outs else ""), None)
                    if (script, vol) in self.outs:
                        self.hop["out"] = True
                newest = self.read(samples)
                break
            if self.target is None:
                if not order and self.kept is not None and "through" in self.kept and \
                        self.follow_through(view, pad, now, second, newest):
                    # The way on, though the script whose wait
                    # passed has come to its end and no wait is left
                    return
                if late and not order:
                    # nothing but waits it is too early for: as a stand for a
                    # squad's end, the enemies in reach walked to
                    if self.count_saved(threads, tests, second, newest):
                        return
                    if self.hunt is None:
                        self.hunt = {"since": second, "at": list(newest["unit centre"]), "index": None, "blocked": 0,
                                     "was": None, "note": None}
                    if self.edge_stand(view, pad, now, second, newest):
                        return
                    # With the stand's own steps: a planned way to an
                    # enemy walked to its end, back with the shield low
                    if self.retreat_step(view, pad, now, second, newest) or (
                            self.kept is not None and "through" not in self.kept and
                            self.follow_way(view, pad, now, second, newest)) or \
                            self.sally_step(view, pad, now, second, newest):
                        return
                    if not self.hunt_step(view, pad, now, second, newest) and not self.look_there(
                            view, pad, now, second, newest, [w[2] for w in late]):
                        self.look_round(view, pad, now, second, newest, self.hunt["since"])
                elif not order and self.passed and self.edge_stand(view, pad, now, second, newest):
                    # (the place to stand after the last wait holds with nothing asked for as well: a ledge under fire is
                    # left for the cover behind its door till the level goes on)
                    return
                elif not order and self.retreat_step(view, pad, now, second, newest):
                    # (with nothing to go for too, a unit whose shield is down goes back from who shoots at it)
                    return
                elif not order and at is not None and not self.count_saved(threads, tests, second, newest) and \
                        not self.way_on_again(tests, second, newest):
                    self.stand_for_living(threads, second, newest)
                return
        if self.state == "walk" and not view_given:
            # a scene in the middle of the walk: no push until it ends
            self.state = "scene"
            self._row(second, "the camera %.2f from the unit (flat): a scene, the walk waits" % flat(
                newest["point"], newest["unit centre"]), newest)
            return
        if self.kept is not None and "through" in self.kept:
            # On the way on already, the wait not yet seen gone
            if not view_given:
                return
            if self.follow_through(view, pad, now, second, newest):
                return
            if self.inside_since is not None:
                self.inside_seconds += newest["second"] - self.inside_since
                self.inside_since = None
            self.state = "scene"
        if self.hop.get("through") is not None and self.state == "scene" and (
                tests is None or self.target not in tests):
            # at that way's end, the wait gone from the threads but not yet
            # for LEVEL_WAIT_GONE reads; one still tested is gone for again
            return
        if self.state == "scene":
            if not view_given:
                return
            self.state = "walk"
            if self.hop["view at"] is None:
                self.hop["view at"] = self.hop["began"] = round(second, 1)
            if self.began is None:
                self.began, self.began_why = round(second, 1), "the player's own view"
            self.way, self.at = [[self.centre[0], self.centre[1], newest["point"][2]]], 0
            self.goal_best, self.goal_best_at, self.blocked = None, second, 0
            self._row(second, "the player's own view (the camera %.2f from the unit, flat): the walk to volume %d "
                              "begins, %.2f away" % (flat(newest["point"], newest["unit centre"]), self.index,
                                                     flat(newest["point"], self.centre)), newest)
            if self.search is None:
                self.begin_way(self.index, (self.box or {}).get("volume count"), second, newest)
        if self.state == "inside" and self.change is None and self.target not in self.outs and \
                (self.leave_door(view, pad, now, second, newest) or self.door_hunt(view, pad, now, second, newest)):
            return
        inside, local = volume_inside(newest["unit centre"], newest["volume position"], newest["volume forward"],
                                      newest["volume up"], newest["volume extents"])
        self.last_local = local
        # the nearest the unit came to the box's middle (flat): how far a
        # blocked walk got
        near = round(flat(newest["unit centre"], self.centre), 2)
        if self.hop.get("nearest") is None or near < self.hop["nearest"]:
            self.hop["nearest"] = near
        if inside and self.state != "inside":
            self.times_inside += 1
            self.inside_since = newest["second"]
            if self.inside_at is None:
                self.inside_at = round(newest["second"], 1)
            if self.hop["inside at"] is None:
                self.hop["inside at"] = round(newest["second"], 1)
            if self.search is not None and self.search_note.get("inside at") is None:
                self.search_note["inside at"] = round(newest["second"], 1)
            self.state = "inside"
            self._row(second, "inside volume %d (the unit's centre at %s of %s in its frame)" % (
                self.index, " ".join("%.2f" % x for x in local), " ".join("%.2f" % e for e in self.extents)),
                newest)
            if self.walk_through(second, newest):
                return
        elif not inside and self.state == "inside":
            self.inside_seconds += newest["second"] - self.inside_since
            self.inside_since = None
            if self.back_at is not None and second - self.back_at < LEVEL_BACK_SETTLE:
                # the read that had the unit inside was older than the set
                # back (the unit is not read while the level loads): the
                # unit is at the checkpoint's place, and nothing carries it
                self.state, self.at = "walk", 0
                self.way = [[self.centre[0], self.centre[1], newest["point"][2]]]
                self.goal_best, self.goal_best_at, self.blocked = None, second, 0
                self.hop["inside at"] = None
                self._row(second, "out of volume %d: the set back moved the unit, the walk begins again" % self.index,
                          newest)
                if self.search is None:
                    self.begin_way(self.index, (self.box or {}).get("volume count"), second, newest)
            elif self.last_push_end is None or newest["second"] - self.last_push_end >= VOLUME_SETTLED:
                self.state, self.carried_at = "carried", round(newest["second"], 1)
                self.carry_most = flat(newest["unit centre"], self.centre)
                self._row(second, "carried out of volume %d with no push of ours: standing" % self.index, newest)
            else:
                self.state = "walk"
                self.at = 0
                self._row(second, "out of volume %d again" % self.index, newest)
        if self.state == "carried":
            self.carry_most = max(self.carry_most, flat(newest["unit centre"], self.centre))
        if self.change is None and self.target in self.outs:
            self.feed(samples)
            self.act_out(view, pad, now, second, newest, inside, local)
            return
        if self.state != "walk":
            return
        self.feed(samples)
        self.act(view, pad, now, second, newest)

    out_there = False

    def act_out(self, view, pad, now, second, r, inside, local):
        """A wait that asks the player to be out of the volume:
         the way file's way to its end, then a stand there; a unit
        inside the box walks out of it by the shorter side; with no way,
        no nearer the box than LEVEL_OUT_NEAR."""
        import math
        if self.retreat_step(view, pad, now, second, r):
            return
        if self.kept is not None:
            note = self.kept["note"]
            if self.follow_way(view, pad, now, second, r):
                return
            self.out_there = note.get("ended") == "walked to its end"
        u, ext = r["unit centre"], self.extents
        if inside:
            # the nearest of the box's four sides, a step past it
            dx, dy = (-local[0] if local[0] < ext[0] - local[0] else ext[0] - local[0],
                      -local[1] if local[1] < ext[1] - local[1] else ext[1] - local[1])
            dx, dy = (dx + math.copysign(0.6, dx), 0.0) if abs(dx) < abs(dy) else (0.0, dy + math.copysign(0.6, dy))
            fw = self.box["volume forward"]
            n = math.hypot(fw[0], fw[1]) or 1.0
            goal = [u[0] + (dx * fw[0] - dy * fw[1]) / n, u[1] + (dx * fw[1] + dy * fw[0]) / n]
            left = flat(u, goal)
            rate = max(self.rate_best, self.walk_rate, 0.01)
            reads = max(2, min(LEVEL_SEARCH_READS, int(round(left / rate))))
            want = math.radians(off(angles(r["direction"])[1], bearing(u, goal)))
            self.walks += 1
            self._push(view, pad, now, second, r, "walk",
                       [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                        ("stick", ["left", "0", "0"], "+%dr" % reads)],
                       "the level: out of volume %d (%d reads, %.2f to its side)" % (self.index, reads, left),
                       reads=reads)
            return
        away = math.hypot(max(0.0, -local[0], local[0] - ext[0]), max(0.0, -local[1], local[1] - ext[1]))
        if not self.out_there and away > LEVEL_OUT_NEAR:
            if self.state != "walk":
                self.state = "walk"
            self.act(view, pad, now, second, r)
            return
        if self.out_since is None:
            self.out_since = second
            self.end_search("near enough to a box the player is to be out of", second)
            self._row(second, "standing out of volume %d, %.2f from its side, until the wait passes" % (
                self.index, away), r)
        elif second - self.out_since >= LEVEL_OUT_MOST:
            self.left.add(self.target)
            self._row(second, "stood %.0f s out of volume %d and the wait goes on: left alone" % (
                second - self.out_since, self.index), r)
            self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0
            return
        self.look_round(view, pad, now, second, r, self.out_since)

    def feed(self, samples):
        """Every read of the unit's centre since the search began is a
        place stood in, for both grids: a push passes through
        cells between the reads that judge it."""
        if self.search is None:
            return
        col, newest = self.cols["unit centre"], self.fed
        for k in range(len(samples) - 1, -1, -1):
            second, v = samples[k]
            if second <= self.fed:
                break
            newest = max(newest, second)
            point = v[col]
            if point is None or (self.back_at is not None and second < self.back_at):
                continue
            if len(self.trail) < 20000:
                self.trail.append(list(point))
            self.search.stand(point)
            if self.fine is not None:
                self.fine.stand(point)
        self.fed = newest

    def volume_total(self):
        """The level's count of trigger volumes as the watcher reads it
        now, or None."""
        count = self.read_box(0).get("volume count") if self.watcher is not None else None
        return count if isinstance(count, int) and count > 0 else None

    def new_level(self, second, gt, was):
        """What the answer kept of the level before, forgotten (
        the first run past the third campaign level's end counted its two
        changes of level as two deaths, and left the next level's first
        change of structure alone as one "back", by the rule for a run
        from a save made part way through a level)."""
        self.levels.append({"run second": round(second, 1), "game time": [self.time_high, gt],
                            "volumes": [was, self.level_count]})
        self.resumed, self.structures_left, self.backs_noted, self.went = False, {}, set(), {}
        self.endless, self.stuck_tries, self.stuck_to = {}, 0, None
        self.volume_scripts, self.volume_seen, self.vital_recent = {}, {}, []
        self.ways_off, self.back_times, self.back_rest = None, [], None
        self.ways_here(self.level_count)

    def set_back(self, view, pad, now, second, gt, saved=None):
        """The game time fell REVERT_BACK ticks or more below the highest
        read: the level was set back (a revert to a checkpoint
        after the player's death, or the level's start again). Its scripts
        wait again for what they waited for then, so the waits passed and
        left alone are forgotten and read anew; the sticks are let go, the
        search and the stand end. SAVED: the answer's own save was gone on
        from: no death, and no stand after it."""
        if saved is None:
            self.note_death(second, gt)
        if self.retreat is not None:
            self.retreat["note"]["ended"], self.retreat["note"]["to"] = "the level was set back", round(second, 1)
            self.retreat = None
        self.track, self.sally, self.loads = [], None, {}
        self.let_go(view, pad, now, "set back")
        (self.backs if saved is None else []).append({
                           "run second": round(second, 1), "game time": [self.time_high, gt],
                           "passed": len(self.passed), "left alone": len(self.left),
                           "answering": None if self.target is None else list(self.target),
                           "state": self.state})
        self._row(second, "the game time went from %s back to %d: %s; the %d waits passed and "
                          "%d left alone are forgotten and read again" % (
                              self.time_high, gt, saved or "the level was set back", len(self.passed),
                              len(self.left)), None)
        if self.push is not None or self.state == "walk":
            view._step(pad, now, [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])],
                       "the level: set back, the sticks let go")
        self.push = None
        self.end_search("the level was set back", second)
        if self.kept is not None:
            self.kept["note"]["ended"], self.kept["note"]["to"] = "the level was set back", round(second, 1)
            self.kept = None
        if self.hold is not None and self.hold["to"] is None:
            self.hold["to"], self.hold["why"] = round(second, 1), "the level was set back"
        self.hold, self.held_done = None, set()
        for note in self.early.values():
            if note["to"] is None:
                note["to"], note["why"] = round(second, 1), "the level was set back"
        self.early = {}
        self.end_stand_place("the level was set back", second, None)
        if self.stands and self.stands[-1]["to"] is None:
            self.stands[-1]["to"], self.stands[-1]["why"] = round(second, 1), "the level was set back"
        self.passed, self.left, self.stand_for = [], set(), None
        self.went = dict((v, at) for v, at in self.went.items() if at <= gt)
        self.chained, self.turned, self.shut_out, self.living_first = None, set(), {}, False
        self.nothing, self.on_again = None, set()
        self.pressed, self.other_ways, self.flown, self.cut, self.cut_rests = set(), {}, set(), None, {}
        self.end_flight("the level was set back", second)
        self.ride, self.rode = None, []
        self.planned, self.plan_tries, self.plan_hunted, self.things, self.detour = None, {}, {}, {}, None
        self.ambush, self.ambushed = None, {}
        self.dropped, self.gain_at = None, None
        self.end_deck("the level was set back", second)
        self.nobody_from, self.nobody_for, self.door_kept = None, None, None
        self.fetch, self.fetched = None, set()
        self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0
        self.blocked, self.no_gain = 0, 0
        self.change, self.go_on = None, set()
        # (a set back to a save made after a change keeps it)
        self.structures_left = dict((k, at) for k, at in self.structures_left.items() if at <= gt)
        self.forget_volumes(gt)
        self.outs, self.waiting_now, self.stand_doing = set(), {}, None
        self.end_hunt("the level was set back", second)
        self.hunt_left = {}
        if self.fight is not None:
            self.end_fight("the level was set back", second, None)
        self.fight_rest, self.let_be, self.hit_at, self.strikers, self.vain = None, {}, None, set(), set()
        self.arm, self.arms_left, self.dry_by, self.swapped_at, self.arms_pushed = None, {}, {}, None, {}
        self.search_joins = {}
        self.hunt_times = {}
        if saved is not None:
            self.rate_best, self.rate_walks, self.rates = 0.0, 0, []
            return
        self.back_times = self.back_times + [gt] if self.back_times and \
            abs(gt - self.back_times[-1]) <= LEVEL_BACK_SAME else [gt]
        self.back_rest = {"from": second, "of": len(self.back_times), "until": second + min(
            LEVEL_BACK_REST_MOST, LEVEL_BACK_REST * len(self.back_times))}
        # the walk across the set back moved the unit to the checkpoint's
        # place: the free walk's size is learnt again
        self.rate_best, self.rate_walks, self.rates = 0.0, 0, []
        self.back_at = second

    def stale(self, key, place, r):
        """Whether the unit has left the PLACE its question KEY was asked from (PLAN_LEFT, flat), so that the answer is not to
        be walked: the unit would cut across to its first place. (One pushed on, or in a fight, while the plan was made
        did so, and fell down a shaft.) PLAN_STALES times in a row at most; never on board of an object, which moves."""
        u, n = r.get("unit centre"), self.plan_stale.get(key, 0)
        if u is None or place is None or self.deck is not None or n >= PLAN_STALES or \
                flat(u, place) <= (PLAN_LEFT / 2.0 if self.by_edges() else PLAN_LEFT):
            self.plan_stale.pop(key, None)
            return False
        self.plan_stale[key] = n + 1
        self.stales += 1
        return True

    def ask_plan(self, key, request, second, r):
        """A way asked of the planner for KEY (a wait, or an enemy's
        index); False when none can be."""
        self.plan_tries[key] = self.plan_tries.get(key, 0) + 1
        number = self.planner.ask(dict(request, **{"from": list(r["unit centre"]), "blocked": self.plan_held[-40:]},
                                       **(self.carrier_asked(r) if self.deck is not None else {})))
        if number is None:
            return False
        note = {"volume": None if isinstance(key, int) else key[1], "enemy": key if isinstance(key, int) else None,
                "run second": round(second, 1), "try": self.plan_tries[key], "answered": None, "whole": None,
                "places": None, "length": None, "left": None, "seconds": None, "why": None}
        if len(self.plans) < PLAN_NOTES:
            self.plans.append(note)
        self.planned = {"id": number, "key": key, "asked": second, "note": note, "to": request.get("to"),
                        "from": list(r["unit centre"])}
        return True

    def take_plan(self, second, r):
        """The planner's answer to the question asked last: the way as a
        kept one is made of it (True), or none (False); None while it is
        waited for."""
        q, u = self.planned, r["unit centre"]
        a, note = self.planner.answer(q["id"]), q["note"]
        if a is None:
            if second - q["asked"] < PLAN_WAIT and self.planner.problem is None:
                return None
            a = {"why": self.planner.problem or "no answer in %g s" % PLAN_WAIT}
        self.planned = None
        way = a.get("way")
        if way and self.stale(q["key"], q.get("from"), r):
            note["why"] = "the unit had left the place it was asked from"
            self.plan_tries[q["key"]] = max(0, self.plan_tries.get(q["key"], 1) - 1)
            return None
        note.update({"answered": round(second, 1), "whole": bool(a.get("whole")), "places": len(way or []),
                     "length": a.get("length"), "left": a.get("left"), "seconds": a.get("seconds"), "why": a.get("why"),
                     "way": [self.frame_place(q[:3]) + [q[3]] for q in way or []] if self.frame else None})
        volume = note["volume"]
        if way and not a.get("whole") and a["left"] > (
                PLAN_HUNT_SHORT if volume is None else flat(u, self.centre) - PLAN_GAINS):
            way = None
        if way and volume is None and a["length"] > PLAN_HUNT_LONG * (
                STAND_FARTHER if self.nobody(second) >= STAND_FAR else 1.0):
            way, note["why"] = None, "%.0f long" % a["length"]
        if not way:
            self.plan_tries[q["key"]] = max(PLAN_TRIES, PLAN_HUNTS)
            place = self.frame_place(q["to"]) if q["to"] is not None and self.frame is not None else None
            self._row(second, "no planned way to %s%s: %s" % (
                way_name(volume), "" if place is None else " at %.1f %.1f %.1f" % tuple(place),
                note["why"] or "there already"), r)
            return False
        kept = {"volume": volume, "run second": round(second, 1), "places": len(way), "joined": 1, "reached": 0,
                "pushes": 0, "failed": 0, "backs": 0, "ended": None, "to": None, "planned": True}
        if len(self.kept_notes) < 60:
            self.kept_notes.append(kept)
        run_it = volume is not None and self.ways and volume in (self.ways.get("runs") or ())
        onto = a.get("via")
        if onto is not None and volume is not None and onto < len(self.plan_via):
            # to a place of the file's way, and on by the file's way
            note["onto the file's way at"], begins = onto + 1, len(way)
            way = way + [list(q) + ["walk"] for q in self.plan_via[onto + 1:]]
            kept["places"] = len(way)
        self.kept = {"volume": volume, "places": [q[:3] for q in way], "hows": [q[3] for q in way],
                     "runs": [bool(run_it)] * len(way), "at": 0, "fails": 0, "backs": 0, "note": kept, "planned": True}
        if note.get("onto the file's way at"):
            self.kept["file from"] = begins
        self._row(second, "a planned way to %s: %d places, %.1f long%s (%.1f s to plan)" % (
            way_name(volume), len(way), a["length"], ", to place %d of the file's way and on by it" % (onto + 1)
            if note.get("onto the file's way at") else "" if a.get("whole") else
            ", ending %.1f short of it" % a["left"], a.get("seconds") or 0.0), r)
        return True

    def plan_step(self, second, r):
        """For the wait answered now, with no way walked: True while a
        planned way is asked for or waited for."""
        if self.planner is None or self.kept is not None or self.search is not None or not self.box:
            return False
        if self.detour is not None and self.detour_step(second, r):
            return True
        if self.planned is not None and self.planned["key"] != self.target:
            self.planned = None
        if self.planned is None:
            if self.plan_tries.get(self.target, 0) >= PLAN_TRIES:
                return False
            b = self.box
            ways = self.ways_here(b.get("volume count"))
            # (the file's way there, begun too far off to join: where no way is found all the way to the box, one to
            # the furthest of its places that can be come to, and on by it)
            self.plan_via = [frame_to_world(self.frame, q) for q in ways["ways"].get(self.target[1]) or ()] \
                if ways and self.frame is not None else []
            return self.ask_plan(self.target, {"box": {
                "position": b["volume position"], "forward": b["volume forward"], "up": b["volume up"],
                "extents": b["volume extents"]}, "avoid": self.avoided() + list(self.things.values()),
                "via": self.plan_via}, second, r)
        return self.take_plan(second, r) is None

    def ambush_step(self, view, pad, now, second, r):
        """On a way to an enemy, with one close by that cannot be seen
        (above): True while the unit stands and lets it come."""
        k, u, v = self.kept, r.get("unit centre"), self.vital
        if k is None or k["volume"] is not None or u is None or v is None or not self.fight_on or self.unarmed() or \
                self.retreat is not None or self.fight is not None:
            self.ambush = None
            return False
        near = [o for o in self.enemies() if o["distance"] <= AMBUSH_NEAR and abs(o["height"]) <= AMBUSH_HIGH]
        if any(self.in_sight(o) for o in near):
            self.ambush = None      # (the fight's turn)
            return False
        a = self.ambush
        if a is None:
            near = [o for o in near if self.ambushed.get(o["index"], 0) < AMBUSH_TIMES]
            if not near:
                return False
            o = near[0]
            self.ambushed[o["index"]] = self.ambushed.get(o["index"], 0) + 1
            a = self.ambush = {"index": o["index"], "until": second + AMBUSH_FOR}
            self._row(second, "an enemy %.2f away behind something: the way to it waits, for it to come" % o["distance"], r)
        o = next((o for o in near if o["index"] == a["index"]), None)
        if o is None or second > a["until"]:
            self.ambush = None
            if o is not None:
                self.end_way("the enemy %.2f away did not come out in %g s" % (o["distance"], AMBUSH_FOR), second, r)
            return o is not None
        self.turn_view(view, pad, now, second, r, o["at"], "standing", "the enemy behind something")
        return True

    def plan_hunt(self, second, r):
        """In a stand for a squad's end, with no enemy the straight pushes
        can go for: a planned way to the nearest that is left, on any
        floor. True while one is asked for or waited for. One that
        PLAN_HUNTS ways did not come to is asked for again each
        PLAN_HUNT_AGAIN seconds: it, or the unit, stands elsewhere by then
        (one run stood 340 s for one enemy of a squad)."""
        if self.planner is None or self.kept is not None:
            return False
        if self.planned is not None and isinstance(self.planned["key"], int):
            return self.take_plan(second, r) is None
        far = PLAN_HUNT_FAR * (STAND_FARTHER if self.nobody(second) >= STAND_FAR else 1.0)
        for o in self.others:
            if o["kind"] == 0 and not o["peace"] and o["body"] >= LEVEL_FIGHT_LEAST and \
                    (LEVEL_FIGHT_CLOSE < o["distance"] or not self.in_sight(o)) and \
                    o["distance"] <= far and \
                    (self.plan_tries.get(o["index"], 0) < PLAN_HUNTS or
                     second - self.plan_hunted.get(o["index"], second) >= PLAN_HUNT_AGAIN):
                self.plan_hunted[o["index"]] = second
                return self.ask_plan(o["index"], {"to": list(o["at"]), "near": True,
                                                  "avoid": self.edge_holes() + list(self.things.values())}, second, r)
        return False

    def begin_resumed(self, second):
        """A run from a kept save (--saves-from): the level is there, and
        the player's start was never seen, so the way file's start line
        alone gives the frame of its places."""
        self.frame_over = self.resumed = True
        self.ways_off = None        # (the menus' own level had been read, and the only way file was off for good)
        self._row(second, "a run from a kept save: the level answer begins, the player's start frame the way "
                          "file's", None)

    def save_wanted(self, vol):
        """Whether the game's own save is to be made now: before the wait
        of volume VOL is gone for (--save-at), once each; or asked for by
        a file (VOL None)."""
        if vol is not None:
            if vol in self.save_at and vol not in self.save_dues and not [s for s in self.saves if s["volume"] == vol]:
                self.save_dues.append(vol)
            if not self.save_dues:
                return False
            old, now_at = self.watch_value(SAVE_CHECKPOINT), self.scripts.game_time() if hasattr(
                self.scripts, "game_time") else None
            if isinstance(old, int) and isinstance(now_at, int) and now_at - old > SAVE_AGE:
                if self.save_dues[-1] == vol:
                    self._row(self.last_second, "the save before volume %d waits: the game's newest checkpoint is %d s old" % (
                        vol, (now_at - old) // 30), None)
                return False
            self.save_dues = []
            return True
        if self.save_ask is None or not os.path.exists(self.save_ask):
            return False
        os.unlink(self.save_ask)
        return True

    def gained(self, second, why):
        """The unit got on: WHY, for the report of the next
        time it does not."""
        self.gain_at, self.gain_why = second, why

    def note_gain(self, r, second, threads):
        """What counts as getting on, looked at with each read:
        a place STUCK_STEP or more from every place it stood in since the
        last of the kinds below, at most STUCK_PLACES of them; a place of the
        way it walks further on than any before; a wait passed;
        a fight, a hidden enemy waited for or a weapon fetched; a script that
        does another thing than before; the way file's own hold, its waits
        that are too early, or a scene; and the search, which has limits of
        its own, where nothing plans ways."""
        u = r.get("unit centre")
        script = self.stand_for[0] if self.stand_for is not None else self.target[0] if self.target is not None else None
        doing = repr(sorted((t[2], repr(t[3])) for t in threads or [] if t[1] == script))
        mark = (len(self.passed), len(self.went), len(self.levels), len(self.backs), doing)
        if self.gain_at is None or mark != self.gain_mark:
            self.gain_mark, self.gain_places, self.gain_along = mark, [list(u)] if u else [], {}
            self.gained(second, "a wait passed or a script went on")
            return
        if self.fight is not None or self.fetch is not None or self.ambush is not None or self.back_rest is not None \
                or self.retreat is not None or (self.hold is not None and self.hold["to"] is None) or \
                (self.search is not None and self.planner is None) or \
                any(n["to"] is None for n in self.early.values()):
            self.gained(second, "busy")
            return
        door = self.door_kept
        if door is not None and second - door["last"] <= DOOR_KEPT and second - door["from"] <= DOOR_KEPT_MOST and (
                door["others"] or self.for_the_living(threads)):
            self.gained(second, "a door that is kept shut")
            return
        left = len(self.kept["places"]) - self.kept["at"] if self.kept is not None else None
        if left is not None and left < self.gain_along.get(self.kept["volume"], left + 1):
            # (by the places left: a way round one of them begins a list of its own)
            self.gain_along[self.kept["volume"]] = left
            self.gained(second, "further along the way")
            return
        if u and len(self.gain_places) < STUCK_PLACES and all(
                flat(u, q) >= STUCK_STEP or abs(u[2] - q[2]) >= STUCK_STEP for q in self.gain_places):
            self.gain_places.append(list(u))
            self.gained(second, "a new place")

    @staticmethod
    def for_the_living(threads, script=None):
        """Whether a script (the one numbered SCRIPT, or any) waits for a
        count of the living."""
        return any(LEVEL_SLEEP_UNTIL in t[5] and t[3] and bool(expr_calls(t[3]) & set(LEVEL_LIVING))
                   for t in threads or [] if script is None or t[1] == script)

    def note_nobody(self, second, threads):
        """How long a stand for the living has found nobody (above)."""
        script = self.stand_for[0] if self.stand_for is not None else None
        if script is None or self.target is not None or not self.for_the_living(threads, script) or self.flight_waited():
            self.nobody_from, self.nobody_for = None, None
            return
        busy = self.fight is not None or self.ambush is not None or self.retreat is not None or \
            self.back_rest is not None or self.fetch is not None or (self.kept is not None and self.kept["volume"] is None) or \
            (self.hit_at is not None and self.nobody_from is not None and self.hit_at > self.nobody_from) or \
            any(self.enemy(o) and o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o) for o in self.others)
        if self.nobody_from is None or self.nobody_for != script or busy:
            self.nobody_from, self.nobody_for = second, script

    def nobody(self, second):
        """The seconds such a stand has found nobody; 0 in none."""
        return 0.0 if self.nobody_from is None else second - self.nobody_from

    def stuck(self, r, second):
        """Why the level's own checkpoint is to be gone back to,
         or None: the unit fell off a way and no way leads up again, or
        it did not get on for STUCK_AFTER seconds. STUCK_BACKS times in a row
        from one checkpoint at most: then it is let be, as before."""
        if not self.stuck_on or self.saving is not None or self.gain_at is None or (
                self.hop is None and self.stand_for is None):
            # (a fall in a stand counts too: one run fell off the way on from volume 31, whose wait had passed, and stood
            # under it; the clock does not, a story's own time to wait may be longer)
            return None
        if self.stuck_tries >= STUCK_BACKS:
            return None
        if self.dropped is not None and len(self.passed) != self.dropped["passed"]:
            # (a wait has passed since: the drop led on. The third level's own way ends in one, from volume 22 to the
            # floor of its last fight, and a run went back 100 s for it)
            self.dropped = None
        if self.dropped is not None and self.kept is None and self.planned is None and \
                second - self.dropped["second"] >= STUCK_DROPPED:
            u, d = r["unit centre"], self.dropped
            if u[2] < d["height"] - STUCK_DROP:
                return "it dropped %.1f off the way to %s and no way leads up again" % (
                    d["height"] - u[2], way_name(d["volume"]))
            self.dropped = None
        if self.nobody(second) >= STAND_NOBODY:
            return "nobody was found for %.0f s, and script %d waits for a squad's end" % (self.nobody(second), self.nobody_for)
        if self.hop is not None and second - self.gain_at >= STUCK_AFTER and (
                self.target is not None or self.stand_for is not None):
            return "it did not get on for %.0f s" % (second - self.gain_at)
        return None

    def begin_save(self, view, pad, now, second, vol, r, back=None):
        """The sticks let go and the presses that save and quit
        (SAVE_QUIT); save_step sees the rest through. BACK: why the level's
        own checkpoint is gone back to; no copy is kept then."""
        note = {"volume": vol, "run second": round(second, 1), "game time": self.time_high, "left at": None,
                "kept as": None, "files": None, "level at": None, "to": None, "went on at": None, "why": None}
        if back is not None:
            note["back"] = back
            self.stuck_tries += 1
        if len(self.saves) < 40:
            self.saves.append(note)
        self.end_hunt("the game is saved", second)
        self.let_go(view, pad, now, "the game is saved")
        self.saving = {"phase": "quit", "at": second, "out": 0, "tries": 1, "note": note, "last": None,
                       "count": self.watch_value(VOLUME_COUNT_SPEC)}
        self._row(second, "back to the level's checkpoint: %s" % back if back is not None else
                  "the game saved and quit%s" % (
                      " (asked for)" if vol is None else " before volume %d's wait is gone for" % vol), r)
        self.save_presses(view, pad, now, SAVE_QUIT, "the game saved and quit", True)

    def save_presses(self, view, pad, now, taps, note, still=False):
        steps = [("stick", ["left", "0", "0"]), ("stick", ["right", "0", "0"])] if still else []
        view._step(pad, now, steps + [("tap", [button], when) for when, button in taps], "the level: " + note)

    def save_step(self, view, pad, now, second):
        """The save's next step: the quit, the profile's copy, the menus
        back to the save, its load. True while the level answer waits."""
        s = self.saving
        if s is None:
            return False
        note, count = s["note"], self.watch_value(VOLUME_COUNT_SPEC)
        here = count is not None and count == s["count"]
        if s["phase"] == "quit":
            s["out"] = 0 if here else s["out"] + 1
            if s["out"] >= 3:
                s.update(phase="menu", at=second, tries=1)
                note["left at"] = round(second, 1)
                self._row(second, "the level is left: the menus back to its save", None)
                self.save_presses(view, pad, now, SAVE_AGAIN, "back to the saved game")
            elif second - s["at"] > SAVE_LEAVE:
                self.save_presses(view, pad, now, SAVE_BACK, "the pause closed")
                if s["tries"] < SAVE_TRIES:
                    s.update(at=second, tries=s["tries"] + 1)
                    self.save_presses(view, pad, now, SAVE_QUIT, "the game saved and quit, again")
                    return True
                note["why"], self.saving = "the level was not left in %g s, %d times" % (SAVE_LEAVE, s["tries"]), None
                self._row(second, "no save: %s; the answer goes on" % note["why"], None)
                return False
            return True
        if note["kept as"] is None and self.keep_saves is not None and "back" not in note and \
                (here or second - (note["left at"] or second) >= SAVE_COPY):
            note["kept as"], note["files"] = self.keep_saves(note["volume"])
        gt = self.scripts.game_time() if hasattr(self.scripts, "game_time") else None
        if s["phase"] == "menu":
            if here:
                s.update(phase="load", last=gt)
                note["level at"] = round(second, 1)
            elif second - s["at"] > SAVE_LOAD and s["tries"] < SAVE_LOADS:
                s.update(at=second, tries=s["tries"] + 1)
                self.save_presses(view, pad, now, [("+0", "a-button"), SAVE_AGAIN[1]], "back to the saved game, again")
            return True
        # the level is there: on once its game time runs
        if gt is None or s["last"] is None or gt <= s["last"]:
            s["last"] = s["last"] if gt is None else gt
            return True
        # (and has for SAVE_SETTLE seconds: one run's first read of the unit was one of before the load,
        # 12 from where it stood, and the way begun from there was the wrong one)
        if second - s.setdefault("runs", second) < SAVE_SETTLE:
            return True
        note["to"], note["went on at"] = gt, round(second, 1)
        self.saving = None
        # (another checkpoint than the last time: the count of tries in a row begins anew)
        if self.stuck_to is not None and abs(gt - self.stuck_to) > LEVEL_BACK_SAME:
            self.stuck_tries = min(self.stuck_tries, 1)
        self.stuck_to = gt
        self.set_back(view, pad, now, second, gt, "saved and gone on from the save")
        self.time_high = gt
        return True

    def end_search(self, why, second=None):
        """The search of the wait answered now ends: its counts kept for
        the report."""
        if self.search is None:
            return
        self.end_fine(why, second)
        self.search_note["ended"] = why
        if second is not None:
            self.search_note["to"] = round(second, 1)
        self.search_note.update(self.search.summary())
        self.search = None

    def search_to_way(self, second, r):
        """The search ended for the way file's own way to its volume,
         once it has brought the unit within SEARCH_TO_WAY of a place
        of that way it had stood too far from to join: True when it is joined.
        SEARCH_JOINS times for one wait at most, SEARCH_JOIN_AFTER seconds
        after the search began at the soonest: a way that has just ended at
        that place is not begun there again at once. A way left at a shut
        door is walked again when the door opens, and not before."""
        count, u = (self.box or {}).get("volume count"), r.get("unit centre")
        ways = self.ways_here(count)
        if u is None or not ways or not ways["ways"].get(self.index) or self.frame is None or \
                self.index in self.shut_out or self.search_joins.get(self.target, 0) >= SEARCH_JOINS or \
                second - self.search_note["from"] < SEARCH_JOIN_AFTER:
            return False
        if not any(flat(u, q) <= SEARCH_TO_WAY and abs(u[2] - q[2]) <= WAY_HIGH for q in (
                frame_to_world(self.frame, q) for q in ways["ways"][self.index][:-1])):
            return False
        self.search_joins[self.target] = self.search_joins.get(self.target, 0) + 1
        self.end_search("the way file's way was come to", second)
        self.blocked = self.no_gain = 0
        self.begin_way(self.index, count, second, r)
        return self.kept is not None

    def end_fine(self, why, second=None, rest=False):
        """The finer search near the box ends; the wide one goes on alone."""
        if self.fine is None:
            self.fine_rest = self.fine_rest if rest else None
            return
        self.fine_note.update(self.fine.summary())
        self.fine_note["ended"] = why
        if second is not None:
            self.fine_note["to"] = round(second, 1)
        # the grid is kept when the search itself gave up (no way left, or
        # its time): the wide search may bring the unit into the box's
        # neighbourhood from another side
        self.fine_rest = self.fine if rest and self.search is not None and \
            self.fine_note.get("again", 0) < LEVEL_FINE_AGAIN else None
        self.fine, self.fine_over = None, True

    def fine_again(self, second, r):
        """The kept finer grid goes on when the unit stands
        in one of its cells that neither it nor any cell beside it was
        stood in before the finer search gave up: the wide search has
        brought the unit into the box's neighbourhood from another side
        (the next level's volume 7: the stair's foot is reached only from
        the room beyond a wall, and four finer searches all
        ended on the near side). Its failed steps are forgotten, its time
        begins again. True when it went on."""
        f = self.fine_rest
        if f is None or self.fine is not None:
            return False
        here = f.place_of(r["unit centre"])
        if not f.within(here[:2]):
            return False
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                if any(abs(k - here[2]) <= 1 for k in f.cols.get((here[0] + dx, here[1] + dy), ())):
                    return False
        self.fine, self.fine_rest = f, None
        f.forgive()
        f.forgiven = 0
        f.not_goal = set()
        self.fine_from = second
        self.fine_note["again"] = self.fine_note.get("again", 0) + 1
        self.fine_note.setdefault("again at", []).append(round(second, 1))
        self.fine_note["ended"], self.fine_note["to"] = None, None
        self._row(second, "the unit stands in a part of the box's neighbourhood the finer search never stood in or "
                          "beside (%.2f from the box's middle): the finer search goes on from here (%d of %d "
                          "times)" % (flat(r["unit centre"], self.centre), self.fine_note["again"],
                                      LEVEL_FINE_AGAIN), r)
        return True

    def begin_fine(self, second, r):
        """The finer search begins where the unit stands."""
        import math
        box = self.box
        ext = box["volume extents"]
        reach = int(math.ceil((2.0 * LEVEL_FINE_REACH + math.hypot(ext[0], ext[1])) / self.fine_cell)) + 2
        # its floors count from the height the wide search began at (the
        # floor the box is above), wherever the unit stands now
        u = r["unit centre"]
        self.fine = WaySearch([u[0], u[1], self.search.height], box["volume position"], box["volume forward"],
                              box["volume up"], ext, self.fine_cell, reach, LEVEL_FINE_FLOOR, LEVEL_FINE_REACH,
                              LEVEL_FINE_CLIMB, True, avoid=self.avoided())
        # every place the unit was read at since the search began is one
        # it has stood in
        for point in self.trail:
            self.fine.stand(point)
        self.fine_from = second
        self.fine_note = {"from": round(second, 1), "to": None, "ended": None,
                          "away": round(flat(r["unit centre"], self.centre), 2)}
        self.search_note["fine"] = self.fine_note
        self._row(second, "the box is on another floor and the unit %.2f from its middle: a finer search begins "
                          "(cells %g wide, floors %g high, within %g of the box; the box on floor%s %s of it)" % (
                              self.fine_note["away"], self.fine_cell, LEVEL_FINE_FLOOR, LEVEL_FINE_REACH,
                              "" if len(self.fine.floors) == 1 else "s",
                              ", ".join("%+d" % k for k in self.fine.floors) or "-"), r)

    def avoided(self):
        """The way file's avoided places for the volume answered now, in
        the world: [(x, y, r)]."""
        ways = self.ways_here((self.box or {}).get("volume count"))
        if not ways or self.frame is None:
            return []
        return [tuple(frame_to_world(self.frame, [x, y, 0.0])[:2]) + (rr,) for x, y, rr in
                ways["avoid"].get(self.index, [])]

    def edge_holes(self):
        """The avoided places of every volume of the "edges" lines, by edges: a plan to an enemy or a weapon, which is for no
        volume, keeps out of them too."""
        ways, edges = self.ways, self.by_edges()
        if self.frame is None or not ways:
            return []
        own = [(x, y, rr) for x, y, _, rr in ways.get("holes") or ()] if not self.ways_off else []
        return [tuple(frame_to_world(self.frame, [x, y, 0.0])[:2]) + (rr,) for x, y, rr in own + [
            q for v in sorted(edges or ()) for q in ways["avoid"].get(v, [])]]

    def act(self, view, pad, now, second, r):
        if self.retreat_step(view, pad, now, second, r):
            return
        if self.kept is not None and self.search is None:
            if self.follow_way(view, pad, now, second, r):
                return
        if self.kept is None and (self.use_step(view, pad, now, second, r) or self.board_step(view, pad, now, second, r)):
            return
        had = self.kept
        if self.plan_step(second, r):
            return
        if self.kept is not None and self.kept is not had:
            # (a planned way that has just come is walked at once. Until then one straight push at the box's
            # middle came first, and where the pushes before it had gained nothing the search began in the same moment,
            # which holds the wait until it gives up: 240 to 1,500 s beside a whole way that was never walked)
            self.blocked = self.no_gain = 0
            if self.follow_way(view, pad, now, second, r):
                return
        if self.search is None and self.kept is None and self.cell > 0 and self.box and (
                self.blocked >= 2 or self.no_gain >= LEVEL_SEARCH_AFTER):
            box = self.box
            self.search = WaySearch(r["unit centre"], box["volume position"], box["volume forward"],
                                    box["volume up"], box["volume extents"], self.cell, avoid=self.avoided())
            self.search_note = {"script": self.target[0], "index": self.index, "from": round(second, 1), "to": None,
                                "ended": None, "away": round(flat(r["unit centre"], self.centre), 2)}
            self.searches.append(self.search_note)
            self.hop["search"] = self.search_note
            self.blocked = 0
            self.trail, self.fed = [], r["second"]
            self._row(second, "the straight walk gains nothing %.2f from volume %d's middle: a search for a way "
                              "round begins (cells %g wide, %d of them in the box, on floor%s %s)" % (
                                  self.search_note["away"], self.index, self.cell, len(self.search.goals),
                                  "" if len(self.search.floors) == 1 else "s",
                                  ", ".join("%+d" % k for k in self.search.floors) or "-"), r)
        if self.search is None:
            VolumeAnswer.act(self, view, pad, now, second, r)
            return
        if self.search_to_way(second, r) and self.follow_way(view, pad, now, second, r):
            return
        import math
        s, u = self.search, r["unit centre"]
        here = s.stand(u)
        why = None
        if second - self.search_note["from"] >= LEVEL_SEARCH_MOST:
            why = "no way found in %.0f s" % (second - self.search_note["from"])
        # A box on another floor, the unit near it: the finer
        # search's steps while the unit is in its cells
        if why is None and self.fine is None and not self.fine_over and self.fine_cell > 0 and s.floors and \
                0 not in s.floors and flat(u, self.centre) <= LEVEL_FINE_BEGIN + 0.5 * math.hypot(
                    self.extents[0], self.extents[1]):
            self.begin_fine(second, r)
        use, way = s, None
        if why is None and self.fine is None and self.fine_rest is not None:
            self.fine_again(second, r)
        if why is None and self.fine is not None:
            f = self.fine
            fhere = f.stand(u)
            if second - self.fine_from >= LEVEL_FINE_MOST:
                self._row(second, "the finer search ends: no way found in %.0f s; the wide search goes on" % (
                    second - self.fine_from), r)
                self.end_fine("no way found in %.0f s" % (second - self.fine_from), second, rest=True)
            elif f.within(fhere[:2]):
                way = f.plan(fhere)
                while way is None and f.forgiven < LEVEL_SEARCH_FORGIVE:
                    f.forgive()
                    self._row(second, "the finer search has no way left: its %d failed steps forgotten (%d of %d "
                                      "times)" % (f.failed, f.forgiven, LEVEL_SEARCH_FORGIVE), r)
                    way = f.plan(fhere)
                if way is None:
                    self._row(second, "the finer search ends: no way left near the box; the wide search goes on", r)
                    self.end_fine("no way left within %g of the box" % LEVEL_FINE_REACH, second, rest=True)
                else:
                    use, here = f, fhere
        if use is s:
            way = None if why else s.plan(here)
            while way is None and why is None:
                if s.forgiven >= LEVEL_SEARCH_FORGIVE:
                    why = "no way left within %d cells" % s.reach
                    break
                s.forgive()
                self._row(second, "the search has no way left: its %d failed steps forgotten (%d of %d times)" % (
                    s.failed, s.forgiven, LEVEL_SEARCH_FORGIVE), r)
                way = s.plan(here)
        if why is not None:
            # this wait is left alone; the other scripts' waits next
            self.left.add(self.target)
            self._row(second, "the search for a way to volume %d ends: %s; the wait is left alone" % (
                self.index, why), r)
            self.end_search(why, second)
            self.target, self.box, self.centre, self.state, self.gone = None, None, None, "reading", 0
            self.change = None
            return
        if len(way) == 1:
            # in a cell of the footprint, yet not inside by the game's test
            # (the box is above or below): not a cell to get to
            use.not_goal.add(here)
            self.onward = None
            self._row(second, "in the box's footprint but not inside it (the unit's centre at %s in its frame): "
                              "another place of it" % " ".join("%.2f" % x for x in self.last_local), r)
            return
        on_up, self.onward = self.onward, None
        if on_up is not None and on_up[0] is use and use.floors and min(use.floors) > here[2]:
            # the step before raised the unit and the box is still above:
            # the same way again (a flight of stairs), unless that step is
            # known shut
            c = (here[0] + on_up[1][0], here[1] + on_up[1][1])
            if use.within(c) and (here, c) not in use.shut and not use.solid((c[0], c[1], here[2])):
                way = [here, (c[0], c[1], here[2] + 1)] + [way[-1]] * max(0, len(way) - 2)
        nxt = way[1]
        goal = use.middle_of(nxt)
        floors = way[-1][2] - here[2]
        left = flat(u, goal)
        rate = max(self.rate_best, self.walk_rate, 0.01)
        reads = max(2, min(LEVEL_SEARCH_READS, int(round(left / rate))))
        want = math.radians(off(angles(r["direction"])[1], bearing(u, goal)))
        use.steps += 1
        self.walks += 1
        # the move stick's own direction: forward is the view's way, and a
        # cell WANT degrees to the view's left is the stick that far left
        self._push(view, pad, now, second, r, "walk",
                   [("stick", ["left", "%.2f" % -math.sin(want), "%.2f" % math.cos(want)]),
                    ("stick", ["left", "0", "0"], "+%dr" % reads)],
                   "the level: a %sstep to cell %d,%d (%d reads, %.2f to its middle, %d cells to go%s)" % (
                       "fine " if use is not s else "", nxt[0], nxt[1], reads, left, len(way) - 1,
                       "" if not floors else ", %d floor%s %s" % (abs(floors), "" if abs(floors) == 1 else "s",
                                                                  "up" if floors > 0 else "down")),
                   reads=reads, step=(here, nxt[:2]), grid=use)

    def learn_rate(self, moved, reads):
        """A walk of READS reads moved the unit MOVED: the most a read has
        moved it in two of the last walks is a free walk's size. A walk that moved the unit more
        than twice what any walk has (after the first five) is no walk: the
        level was set back or the unit carried, and a rate learnt from it
        made every later step too short to move at all (24
        steps of 24 failed after each set back). The size known before a set
        back or a save checks the first five after it (the jump
        back to a save's place was the first walk after it, and every push
        of the next 100 s was a fifth of what its place needed)."""
        rate = moved / max(1, reads)
        known = max(self.rate_best, self.walk_rate) if self.rate_walks >= LEVEL_RATE_WALKS else self.rate_known
        if known > 0.0 and rate > LEVEL_RATE_JUMP * known:
            return False
        self.rate_walks += 1
        # (the second largest of the last LEVEL_RATE_KEPT: one walk helped on by a blast, 0.45 a read where 0.15
        # is a run, had every later push too short, and a read takes more ticks where frames are slow)
        self.rates = (self.rates + [min(0.5, rate)])[-LEVEL_RATE_KEPT:]
        self.rate_best = sorted(self.rates)[-2 if len(self.rates) > 2 else -1]
        if self.rate_walks >= LEVEL_RATE_WALKS:
            self.rate_known = self.rate_best
        return True

    def judge(self, view, p, r, second):
        pace = self.walk_rate
        if self.by_look and p["kind"] == "walk" and p["before"].get("unit centre") and r.get("unit centre"):
            # (what the unit walked, by its own place: the camera's is a picture old)
            VolumeAnswer.judge(self, view, dict(p, before=dict(p["before"], point=p["before"]["unit centre"])),
                               dict(r, point=r["unit centre"]), second)
        else:
            VolumeAnswer.judge(self, view, p, r, second)
        if p["kind"] != "walk":
            return
        before = p["before"]
        if before.get("unit centre") is None or r.get("unit centre") is None:
            return
        moved = flat(before["unit centre"], r["unit centre"])
        # (a dash's push goes on while it is judged: no size of a walk is learnt from it)
        if p.get("dash") or not self.learn_rate(moved, p["reads"]):
            self.walk_rate = pace
        if p.get("dodge") is not None and self.vital is not None:
            p["dodge"]["after"] = [self.vital["body"], self.vital["shield"]]
        if p.get("retreat") is not None:
            self.blocked = 0
            return
        if p.get("kept") is not None:
            k, at = p["kept"]
            if k is self.kept and at < len(k["places"]):
                goal = k["places"][at]
                gain = flat(before["unit centre"], goal) - flat(r["unit centre"], goal)
                free = min(flat(before["unit centre"], goal), p["reads"] * max(self.rate_best, 0.01))
                self.blocked = 0
                # (STUCK: the pushes in a row that did not move the unit,
                # over a step back too)
                if free > WAY_STILL:
                    k["stuck"] = k.get("stuck", 0) + 1 if flat(before["unit centre"], r["unit centre"]) < max(
                        WAY_STILL, WAY_STILL_PART * free) else 0
                if gain < max(0.1, LEVEL_SEARCH_GAIN * free):
                    k["fails"] += 1
                    k["note"]["failed"] += 1
                    if self.rows:
                        self.rows[-1]["what"] += ": failed (%.2f nearer of %.2f)" % (gain, free)
                else:
                    k["fails"] = 0
            return
        step, s = p.get("step"), p.get("grid") or self.search
        if step is None:
            if self.centre is not None:
                gain = flat(before["unit centre"], self.centre) - flat(r["unit centre"], self.centre)
                self.no_gain = 0 if gain >= 0.1 else self.no_gain + 1
            return
        if s is None or (s is not self.search and s is not self.fine):
            return                  # the search this step was planned on has ended
        self.blocked = 0
        for other in (self.search, self.fine):
            if other is not None and other is not s:
                other.stand(r["unit centre"])
        a, b = step
        goal = s.middle_of(b)
        gain = flat(before["unit centre"], goal) - flat(r["unit centre"], goal)
        free = min(flat(before["unit centre"], goal), p["reads"] * max(self.rate_best, 0.01))
        there = s.stand(r["unit centre"])
        if len(r["unit centre"]) > 2 and len(before["unit centre"]) > 2 and moved >= 0.1 and \
                r["unit centre"][2] - before["unit centre"][2] >= LEVEL_CLIMB_RISE:
            self.onward = (s, (b[0] - a[0], b[1] - a[1]))
        if there[:2] == b:
            s.led(a, there)
            return
        s.tries[(a, b)] = s.tries.get((a, b), 0) + 1
        why = None
        if gain < max(0.1, LEVEL_SEARCH_GAIN * free):
            why = "%.2f nearer of %.2f" % (gain, free)
        elif there[:2] != a[:2] and gain < LEVEL_SEARCH_SLID * free:
            # into a third cell with less than a free walk's gain: a slide
            # along what stands between the two cells
            why = "a slide into cell %d,%d, %.2f nearer of %.2f" % (there[0], there[1], gain, free)
        elif s.tries[(a, b)] >= LEVEL_SEARCH_TRIES:
            why = "not there in %d pushes" % s.tries[(a, b)]
        if why is not None:
            s.fail(a, b)
            if self.rows:
                self.rows[-1]["what"] += ": failed (%s)" % why

    def summary(self):
        inside = self.inside_seconds + (0.0 if self.inside_since is None else
                                        max(0.0, self.last_second - self.inside_since))
        if self.search is not None:
            self.search_note.update(self.search.summary())
        if self.fine is not None:
            self.fine_note.update(self.fine.summary())
        return {"state at the end": self.state, "tests": list(self.tests), "cell": self.cell,
                "fine cell": self.fine_cell, "structure tables": self.tables,
                "way file": None if not self.ways else {
                    "file": self.ways.get("file"), "level": self.ways.get("level"), "not used": self.ways_off,
                    "frame from": self.frame_from,
                    "ways": dict((str(v), len(q)) for v, q in sorted(self.ways["ways"].items())),
                    "holds": sorted(self.ways["holds"]), "avoid": sorted(self.ways["avoid"]),
                    "holes": len(self.ways.get("holes") or ()), "pushes past holes": self.holes_passed,
                    "afters": sorted(self.ways.get("afters") or {}), "too early": [dict(n) for n in self.earlies],
                    "read again": [list(q) for q in self.rereads],
                    "onwards": dict((str(v), list(q)) for v, q in sorted((self.ways.get("onwards") or {}).items())),
                    "stands": sorted(self.ways.get("stands") or {}), "runs": sorted(self.ways.get("runs") or ()),
                    "dashes": sorted(self.ways.get("dashes") or ()), "rests": sorted(self.ways.get("rests") or {}),
                    "stood": [dict(n) for n in self.stood_notes],
                    "first read": None if self.frame_read is None or self.frame is None else
                    [round(x, 2) for x in world_to_frame(self.frame, self.frame_read[0])] + [
                        round(off(__import__("math").degrees(self.frame[1]), self.frame_read[1]), 1)],
                    "walked": [dict(n) for n in self.kept_notes], "held": [dict(h) for h in self.holds],
                    "detours": [dict(d) for d in self.detours]},
                "structure changes": [dict(c) for c in self.changes],
                "endless": dict((str(k), list(q)) for k, q in self.endless.items()), "stuck": self.stuck_on,
                "walk by the look": self.look_walk,
                "searches": self.searches, "set back": self.backs, "levels": self.levels, "saves": self.saves, "plans": self.plans,
                "sights": list(self.sights),
                "planner": None if self.planner is None else self.planner.problem or "at work",
                "began at run second": None if self.done_at is None else round(self.done_at, 1),
                "waits": self.waits, "hops": self.hops, "passed": [list(t) for t in self.passed],
                "left alone": sorted(list(t) for t in self.left),
                "distances": [[k[0], k[1], d] for k, d in sorted(self.distances.items())],
                "walks": self.walks, "turns": self.turns,
                "steps aside": self.steps_aside, "stalls": self.stalls, "seconds inside": round(inside, 1),
                "pushes": len(self.rows), "problem": self.problem, "stands": self.stands,
                "struck down": list(self.cuts),
                "switches": [dict(volume=n["volume"], place=[round(x, 2) for x in n["place"]], presses=n["note"]["presses"],
                                  moved=n["note"]["moved"], **{"run second": n["run second"]}) for n in self.presses],
                "other ways": dict((str(k), n) for k, n in sorted(self.other_ways.items())),
                "flights": [dict(n) for n in self.flights],
                "way first": sorted(list(k) for k in self.way_firsts), "on board": [dict(d) for d in self.decks],
                "vehicles": [dict(v, index=k) for k, v in sorted(self.vehicles.items(), key=lambda q: q[1]["run second"])],
                "doors": [dict(d) for _, d in sorted(self.doors.items())],
                "vitality": {"reads kept": self.vital_rows, "last": None if self.vital is None else {
                    k: self.vital[k] for k in ("second", "body", "shield", "max body", "max shield", "place",
                                               "others within", "team within", "units", "nearest")},
                    "hits": self.hits, "deaths": self.deaths, "retreats": self.retreats,
                    "retreat": self.retreat_on, "fight": self.fight_on, "fights": self.fights, "hunts": self.hunts,
                    "arms": {"reads": self.arms_rows, "last": self.arms, "swaps": self.swaps, "blows": self.blows,
                             "weapons gone to": self.takes, "weapons fetched": self.fetches,
                             "weapons no player may take": sorted(self.arms_barred.values(), reverse=True),
                             "loaded": self.loaded, "grenades": self.grenades,
                             "aim by the look rule": self.tracks[:3] + [round(self.tracks[3], 1)],
                             "told": [[k[0], k[1], n, rounds, round(took, 2)]
                                      for k, (n, rounds, took) in sorted(self.told.items(), key=str)]},
                    "dodges": self.dodges, "dodged": self.dodged,
                    "stands after a set back": self.back_rests}}


def strike_words(strike):
    """Who hurt a unit last (LevelAnswer.read_strikes), in words."""
    if not strike or not strike["by"]:
        return ""
    return "; hurt last by " + ", ".join("%s%s%s %.2f in all%s" % (
        "itself or its fall" if q["itself"] else "nobody known" if q["index"] is None else
        "%s %d (definition %s)" % ("a vehicle" if q["kind"] == 1 else "a biped" if q["kind"] == 0 else "object", q["index"],
                                   "-" if q["definition"] is None else "0x%x" % q["definition"]),
        "" if q["away"] is None else " %.1f away" % q["away"], " of its own side" if q["peace"] else "", q["amount"],
        "" if not q["ago"] else " %.1f s before" % (q["ago"] / 30.0)) for q in strike["by"][:4]) + (
            " (body %.2f, shield %.2f then)" % (strike["body"], strike["shield"]))


def vitality_text(vt):
    """The report's lines for the player's unit's vitality, hits, deaths
    and retreats."""
    lines = []
    if not vt or not (vt.get("reads kept") or vt.get("last")):
        return lines
    rows, hits, deaths, rts = vt.get("reads kept") or [], vt.get("hits") or [], vt.get("deaths") or [], \
        vt.get("retreats") or []
    last = vt.get("last") or {}
    # (an older report counted every unit of another team, the
    # allied ones too)
    foe = "enemies" if "fight" in vt else "units of another team"
    lines.append("  the player's unit (every %g s: body and shield vitality, and the %s within 5, 10 and 20, flat): "
                 "%d reads kept, %d hits, %d deaths (set backs after its reads), %d retreats%s" % (
                     LEVEL_VITALS_EVERY, foe, len(rows), len(hits), len(deaths), len(rts),
                     "" if vt.get("retreat", True) else " (the retreat off)"))
    if last:
        lines.append("    the last read at %.1f s: body %.2f of %.2f, shield %.2f of %.2f at %s in the start frame; "
                     "%s within 5, 10, 20: %s; %s: %s; units in all %s" % (
                         last["second"], last["body"], last["max body"], last["shield"], last["max shield"],
                         " ".join("%.2f" % x for x in last["place"] or []), foe, ", ".join(str(n) for n in
                                                                                     last["others within"]),
                         "units at peace with it" if "fight" in vt else "of its own",
                         ", ".join(str(n) for n in last["team within"]), last.get("units")))

    def nearest_words(near):
        return "; ".join("%.1f away (%s, %+.1f high, at %s, body %.2f)" % (
            n[0], "a biped" if n[1] == 0 else "a vehicle", n[2], " ".join("%.1f" % x for x in n[3][:2]), n[4])
            for n in near[:3]) or "none within %g" % LEVEL_NEAR_UNITS
    for d in deaths[:12]:
        lr = d["last read"]
        lines.append("    death at %.1f s (game time %s to %s, %s%s): the last read at %.1f s, body %.2f, shield %.2f "
                     "at %s; %d hits in the 30 s before; %s within 5, 10, 20: %s; nearest: %s%s" % (
                         d["run second"], d["game time"][0], d["game time"][1],
                         "answering volume %d" % d["answering"][1] if d.get("answering") else "no wait answered",
                         "" if not d.get("way place") else ", way %s place %d" % (
                             "to an enemy" if d["way place"][0] is None else d["way place"][0], d["way place"][1]),
                         lr["second"], lr["body"], lr["shield"], " ".join("%.2f" % x for x in lr["place"] or []),
                         d["hits in the last 30 s"], foe, ", ".join(str(n) for n in lr["others within"]),
                         nearest_words(lr["nearest"]), strike_words(d.get("struck"))))
    if hits:
        lines.append("    the first hits (run second, body, shield, the fall, place, the nearest %s):" % foe)
        for h in hits[:8]:
            lines.append("      %.1f s  body %.2f  shield %.2f  -%.2f/-%.2f  at %s  %s" % (
                h["run second"], h["body"], h["shield"], h["fell"][0], h["fell"][1],
                " ".join("%.2f" % x for x in h["place"] or []), nearest_words(h["nearest"])))
    fights = vt.get("fights") or []
    if "fight" in vt:
        lines.append("    the fight%s: %d fights, %d bursts, %d look pushes, %d enemies gone, %.2f of their vitality "
                     "taken, %d let be (no burst told); %d stands after a set back" % (
                         "" if vt["fight"] else " (off)", len(fights), sum(f["bursts"] for f in fights),
                         sum(f["looks"] for f in fights), sum(f["gone"] for f in fights),
                         sum(f["taken"] for f in fights), sum(f["let be"] for f in fights),
                         len(vt.get("stands after a set back") or [])))
    if vt.get("dodged"):
        lines.append("    stepped aside from a vehicle that came: %d times (run second, how far away, its speed, the "
                     "seconds left, how far to its side; body and shield before and after are in the hits): %s" % (
                         vt["dodged"], "; ".join("%.0f s, %.1f, %.1f, %.1f, %.1f" % (
                             d["run second"], d["away"], d["speed"], d["seconds"], abs(d["aside"]))
                             for d in (vt.get("dodges") or [])[:16])))
    arms = vt.get("arms") or {}
    if arms.get("reads"):
        lines.append("    the weapons held (a row as one changed, or the rounds went up or fell to none; loaded and "
                     "not, "
                     "the one in hand marked): %s; %d changes of the weapon in hand, %d blows" % ("; ".join(
                         "%.0f s %s" % (row[0], ", ".join("%s%d+%d" % ("*" if k == row[1] else "", x[1], x[2])
                                                         for k, x in enumerate(row[2])) or "none")
                         for row in arms["reads"][:24]), arms["swaps"], arms["blows"]))
    if arms.get("loaded"):
        lines.append("    loaded between fights: %d times" % arms["loaded"])
    aim = arms.get("aim by the look rule") or (0,)
    if aim[0]:
        lines.append("    the view kept on enemies by the game's look rule: %d reads in %.1f s, on the enemy at %d, firing at "
                     "%d" % (aim[0], aim[3], aim[1], aim[2]))
    if arms.get("told"):
        lines.append("    a second of fire (weapon, the enemy's distance: times, rounds used, vitality taken): %s" %
                     "; ".join("%s, %s: %d, %d, %.2f" % tuple(row) for row in arms["told"][:16]))
    if arms.get("weapons no player may take"):
        lines.append("    weapons with rounds that no player may take, left: %d (rounds: %s)" % (
            len(arms["weapons no player may take"]), " ".join("%d" % n for n in arms["weapons no player may take"][:20])))
    for h in (arms.get("weapons gone to") or [])[:12]:
        lines.append("    a weapon gone to at %.1f s, %.2f away with %d rounds: %d pushes, %d holds; %s" % (
            h["run second"], h["away"], h["rounds"], h["pushes"], h["holds"],
            "not taken" if h["taken"] is None else "taken at %.1f s" % h["taken"]))
    for h in (arms.get("weapons fetched") or [])[:20]:
        lines.append("    a weapon with %d rounds, %.2f away, fetched from %.1f s with %d left (a way of %.1f): %s%s" % (
            h["rounds"], h["away"], h["run second"], h["had"], h["length"] or 0.0, h["ended"] or "still gone for",
            ("" if h["taken"] is None else ", at %.1f s" % h["taken"]) + "".join(
                "; the button held %.2f from it%s" % (q["away"], ", of a kind held" if q["slots of its kind"] else "")
                for q in h.get("presses") or [])))
    for h in (vt.get("hunts") or [])[:20]:
        lines.append("    a walk to the enemies a script waits for (a squad's end) from %.1f s at %s: %d pushes, %d "
                     "that moved the unit little, %d enemies let be; %s at %s" % (
                         h["run second"], " ".join("%.2f" % x for x in h["place"] or []), h["pushes"], h["blocked"],
                         h["let be"], h["ended"] or "still going", "-" if h["to"] is None else "%.1f s" % h["to"]))
    for f in fights[:30]:
        lines.append("    fight at %.1f s at %s (%d enemies, the nearest %.2f; body and shield %s): %d bursts, %d look "
                     "pushes, %d gone, %.2f taken, %d let be%s%s; %s at %s, body and shield %s" % (
                         f["run second"], " ".join("%.2f" % x for x in f["place"] or []), f["enemies"], f["nearest"],
                         " ".join("-" if x is None else "%.2f" % x for x in f["before"]), f["bursts"], f["looks"],
                         f["gone"], f["taken"], f["let be"],
                         ", %d held for an ally" % f["ally in the line"] if f.get("ally in the line") else "",
                         "".join(", %d %s" % (f[k], k) for k in ("blows", "swaps", "charges", "throws") if f.get(k)),
                         f["ended"] or "still going", "-" if f["to"] is None else "%.1f s" % f["to"],
                         " ".join("-" if x is None else "%.2f" % x for x in f["after"] or [None])))
    for rt in rts[:10]:
        lines.append("    retreat at %.1f s (shield %.2f, body %.2f, at %s): back %.1f%s, %d pushes, %d places passed "
                     "over; %s at %s" % (
                         rt["run second"], rt["shield"] or 0.0, rt["body"] or 0.0,
                         " ".join("%.2f" % x for x in rt["place"] or []), rt["back"],
                         "" if rt.get("cover") is None else " to a place out of sight", rt["pushes"],
                         rt["passed over"], rt["ended"] or "still going",
                         "-" if rt["to"] is None else "%.1f s" % rt["to"]))
    return lines


def doors_text(doors):
    """The report's lines for the doors that came near the player's unit:
    each one's flags as the game's machine update uses them,
    and each change of its state."""
    lines, doors = [], doors or []
    if doors:
        sided = [d for d in doors if d["flags"] & (DOOR_ONE_SIDE | DOOR_ONE_SIDE_PLAYER) and
                 not d["flags"] & DOOR_NOT_ITSELF]
        lines.append("The level's doors read: %d; %d do not open by themselves, %d stay shut to a player's unit on their "
                     "front side%s; %d came near the unit." % (
                         len(doors), sum(1 for d in doors if d["flags"] & DOOR_NOT_ITSELF), len(sided),
                         "" if not sided else " (%s)" % "; ".join("%s facing %.0f" % (
                             " ".join("%.1f" % x for x in d["place"] or []), d["faces"]) for d in sided[:12]),
                         sum(1 for d in doors if d["rows"])))
    for d in doors:
        if not d["rows"]:
            continue
        how = [w for bit, w in ((DOOR_NOT_ITSELF, "does not open by itself"), (DOOR_STAYS, "stays open"),
                                (DOOR_ONE_SIDE, "shut to units on its front side"),
                                (DOOR_ONE_SIDE_PLAYER, "shut to a player's unit on its front side"))
               if d["flags"] & bit]
        lines.append("A door (object %d) at %s, facing %.0f degrees, its radius %.2f (%s; flags 0x%x): %s." % (
            d["object"], " ".join("%.2f" % x for x in d["place"] or []), d["faces"], d["radius"],
            ", ".join(how) or "opens by itself to any unit", d["flags"], "; ".join(
                "%.1f s %s, the unit %.2f away at its %s, %d other%s in its radius" % (
                    r[0], r[1], r[3], r[4], r[5], "" if r[5] == 1 else "s") for r in d["rows"][:24])))
    return lines


def level_text(v):
    """The report's lines for the level answer's summary V."""
    lines = ["", "The level answer (--answer-level, volume tests by script function%s %s): from run second %s; "
                 "the state at the end: %s; %d walks, %d turns, %d steps aside, %d stalls." % (
                     "" if len(v["tests"]) == 1 else "s", ", ".join(str(t) for t in v["tests"]),
                     "-" if v.get("began at run second") is None else "%.0f" % v["began at run second"],
                     v["state at the end"], v["walks"], v["turns"], v["steps aside"], v["stalls"])]
    lines += vitality_text(v.get("vitality"))
    for d in v.get("on board") or []:
        lines.append("  On board of an object at run second %.0f, at %s of its frame, %d of its crew there: %d times at the "
                     "post, %d calls down the slope (%d grenades or shots), %d times down, %d up again hurt, %d to the roof, %d behind the wall, "
                     "%d places passed over; %s." % (d["run second"], " ".join("%.2f" % x for x in d["place"]), d["crew"],
                                    d["posts"], d["calls"], d["throws"], d["downs"], d["ups"], d["roofs"], d.get("hides", 0), d["passed over"],
                                    "still there at the end" if d["to"] is None else "it ended at %.0f: %s" % (
                                        d["to"], d["ended"])))
    if v.get("vehicles"):
        free = [q for q in v["vehicles"] if not (q["sit in it"] or q["wreck"] or q["closed"] or q["carried"])]
        lines.append("  Vehicles within %g of the unit: %d, of them %d that nobody sat in and the game lets the player into; "
                     "each as first read:" % (VEHICLE_NEAR, len(v["vehicles"]), len(free)))
        for q in v["vehicles"][:60]:
            lines.append("    at %.0f s, %s volume %s: kind %d at %s, %.1f away and %+.1f in height, %s%s%s%s, up %.2f, speed %.1f" % (
                q["run second"], "before any" if q["after"] is None else "after", "" if q["after"] is None else q["after"],
                q["kind"], " ".join("%.1f" % c for c in q["place"]), q["away"], q["height"],
                "%d in it" % q["sit in it"] if q["sit in it"] else "empty", ", a wreck" if q["wreck"] else "",
                ", closed to the player" if q["closed"] else "", ", on something" if q["carried"] else "", q["upright"], q["speed"]))
    for n in v.get("struck down") or []:
        lines.append("  Object %d, struck at with a blade from %.0f s for volume %d: %d strokes, %s." % (
            n["object"], n["run second"], n["volume"], n["strokes"], "not down" if n["gone"] is None else "down at %.0f s" % n["gone"]))
    for n in v.get("switches") or []:
        lines.append("  The switch beside the way to volume %d, at %s, from %.0f s: used %d time%s, %s." % (
            n["volume"], " ".join("%.1f" % x for x in n["place"]), n["run second"], n["presses"], "" if n["presses"] == 1 else "s",
            "not done" if n["moved"] is None else "nothing near it moved" if not n["moved"] else "it moved object%s %s" % (
                "" if len(n["moved"]) == 1 else "s", ", ".join(str(i) for i in n["moved"]))))
    for vol, n in sorted((v.get("other ways") or {}).items(), key=lambda q: int(q[0])):
        lines.append("  The way to volume %s was changed for another of the file's at a shut door, %d time%s since the last "
                     "set back." % (vol, n, "" if n == 1 else "s"))
    for n in v.get("flights") or []:
        lines.append("  In a vehicle's seat %d from %.0f s, for volume %s: %s." % (
            n["seat"], n["run second"] if "run second" in n else n["from"], "-" if n["volume"] is None else n["volume"],
            "still there at the end" if n["to"] is None else "out at %.0f s, %s" % (n["to"], n["ended"])))
    for script, vol in v.get("way first") or []:
        lines.append("  script %d's wait for volume %d went first: the way file has a way to it near the unit, and "
                     "none to a nearer wait" % (script, vol))
    wf = v.get("way file")
    if wf:
        lines.append("The way file %s (for a level of %s trigger volumes): ways to volume%s %s; holds on %s; stand "
                     "places after %s; avoided places for %s; run to %s%s; its places' frame from %s%s%s." % (
                         wf["file"], "-" if wf.get("level") is None else wf["level"],
                         "" if len(wf["ways"]) == 1 else "s",
                         ", ".join("%s (%d places)" % kv for kv in sorted(wf["ways"].items(), key=lambda kv: int(kv[0])))
                         or "-", ", ".join(str(x) for x in wf["holds"]) or "-",
                         ", ".join(str(x) for x in wf.get("stands") or []) or "-",
                         ", ".join(str(x) for x in wf["avoid"]) or "-",
                         ", ".join(str(x) for x in wf.get("runs") or []) or "-",
                         ("" if not wf.get("dashes") else ", dash to " + ", ".join(str(x) for x in wf["dashes"])) +
                         ("" if not wf.get("rests") else ", rests on the way to " + ", ".join(str(x) for x in wf["rests"])),
                         wf.get("frame from") or "no read yet",
                         "" if not wf.get("first read") else "; the run's first settled read of the player at %.2f "
                         "%.2f %.2f in it, its view %.1f degrees from the frame's" % tuple(wf["first read"]),
                         "" if not wf.get("not used") else "; NOT USED: %s" % wf["not used"]))
        for at, told in wf.get("read again") or []:
            lines.append("The way file had changed and was read again at %.0f s (ways new or changed: %s)." % (
                at, ", ".join(str(x) for x in told) or "-"))
        for h in wf.get("too early") or []:
            lines.append("Script %d's wait for volume %d too early (%s; %.0f s at most) from %.0f s: %s." % (
                h["script"], h["volume"], " and ".join(h["tests"]), h["most"], h["from"],
                "to the run's end" if h.get("to") is None else "to %.0f s, %s" % (h["to"], h["why"])))
        for h in wf.get("held") or []:
            lines.append("A hold on script %d's volume %d (%s; %.0f s at most) from %.0f s: %s." % (
                h["script"], h["volume"], " and ".join(h["tests"]), h["most"], h["from"],
                "to the run's end" if h.get("to") is None else "to %.0f s, %s" % (h["to"], h["why"])))
        for n in wf.get("stood") or []:
            lines.append("The stand place after volume %d's wait, from %.0f s: %s away, %d push%s; %s%s." % (
                n["volume"], n["run second"], "-" if n.get("from") is None else "%.2f" % n["from"], n["pushes"],
                "" if n["pushes"] == 1 else "es", n.get("ended") or "still walked to at the run's end",
                "" if n.get("left") is None else " (%.2f from it)" % n["left"]))
        for d in wf.get("detours") or []:
            lines.append("A detour from %.0f s, %d places, %s long, back to the file's way to %s%s (try %d)." % (
                d["run second"], d["places"], "-" if d.get("length") is None else "%.1f" % d["length"], way_name(d["volume"]),
                "" if d.get("back at") is None else " at %.1f %.1f %.1f" % tuple(d["back at"]), d["try"]))
        for n in wf.get("walked") or []:
            lines.append("The %sway to %s%s from %.0f s: %s; %d places reached of %d, %d pushes (%d failed), %d "
                         "steps back; %s." % (
                             "planned " if n.get("planned") else "", way_name(n["volume"]), "" if not n.get("with the ways to") else " (after the file's way%s to %s)" % (
                                 "s" if len(n["with the ways to"]) > 1 else "",
                                 ", ".join("%d" % v for v in n["with the ways to"])), n["run second"],
                             "not joined" if n.get("joined") is None else "joined at place %d" % n["joined"],
                             n["reached"], n["places"], n["pushes"], n["failed"], n["backs"],
                             "still walked at the run's end" if n.get("ended") is None else
                             "ended%s: %s" % ("" if n.get("to") is None else " at %.0f s" % n["to"], n["ended"])) + (
                             "" if not n.get("rejoined") else " It went on %d time%s at a place ahead whose height "
                             "fitted the unit's." % (n["rejoined"], "" if n["rejoined"] == 1 else "s")))
    for t in v.get("structure tables") or []:
        lines.append("The level's structure index read %d at %.0f s (waited on by script%s %s); its table of structure "
                     "changes: %d rows (volume, from, to): %s." % (
                         t["now"], t["run second"], "" if len(t["waiting"]) == 1 else "s",
                         ", ".join(str(x) for x in t["waiting"]), t["rows"],
                         "; ".join("%d, %d, %d" % tuple(r) for r in t["table"][:24]) or "-"))
    for c in v.get("structure changes") or []:
        lines.append("A structure change gone for from %.0f s (script %d's wait on the structure index%s): row %d, "
                     "from %d to %d in volume %d; %s." % (
                         c["run second"], c["script"],
                         "" if c.get("wanted") is None else ", compared with %d" % c["wanted"], c["row"], c["from"],
                         c["to"], c["volume"],
                         "done at %.0f s, the index then %d" % (c["done at"], c["became"])
                         if c.get("done at") is not None else
                         "left alone at %.0f s (inside the volume, no change)" % c["left"]
                         if c.get("left") is not None else "not done"))
    for h in v.get("hops") or []:
        lines.append("Script %d's %s volume %d (its box %s, %.2f from the unit, flat): read at %.0f s; %s; %s; "
                     "%s." % (h["script"], "structure change in" if h.get("structure") else "wait for", h["index"],
                              " by ".join("%.2f" % x for x in h["extents"]), h["distance"],
                              h["read at"], "the player's own view at %.0f s" % h["view at"]
                              if h.get("view at") is not None else "the player's view never given",
                              "inside at %.0f s" % h["inside at"] if h.get("inside at") is not None
                              else "never inside (%s)" % ("the unit's centre %.2f from its middle at the nearest" %
                                                          h["nearest"] if h.get("nearest") is not None
                                                          else "the walk never read"),
                              "passed at %.0f s" % h["passed at"] if h.get("passed at") is not None
                              else "not passed"))
    if v.get("distances"):
        lines.append("The waited volumes' middles from the player's unit (flat) when first read: %s." % ", ".join(
            "script %d's volume %d %.2f" % tuple(t) for t in v["distances"]))
    if v.get("left alone"):
        lines.append("Left alone: %s." % ", ".join("script %d's volume %d" % tuple(t) for t in v["left alone"]))
    for q in v.get("searches") or []:
        lines.append("A search for a way round to volume %d (script %d's wait) from %.0f s, %.2f from its middle "
                     "(cells %g wide; the box on floor%s %s of the search's first): %d steps, %d of them failed; "
                     "%d places stood in (floor%s %s, the unit %.2f below to %.2f above where it began), %d steps "
                     "found shut, %d places taken as solid; forgotten %d time%s; %s." % (
                         q["index"], q["script"], q["from"], q["away"], q.get("cell") or 0,
                         "" if len(q.get("floors") or []) == 1 else "s",
                         ", ".join("%+d" % k for k in q.get("floors") or []) or "-", q.get("steps") or 0,
                         q.get("failed") or 0, q.get("cells") or 0,
                         "" if len(q.get("floors stood on") or []) == 1 else "s",
                         ", ".join("%+d" % k for k in q.get("floors stood on") or []) or "-",
                         -(q.get("height") or [0, 0])[0], (q.get("height") or [0, 0])[1],
                         q.get("shut") or 0, q.get("solid") or 0,
                         q.get("forgiven") or 0, "" if q.get("forgiven") == 1 else "s",
                         ("inside the box at %.0f s; " % q["inside at"] if q.get("inside at") is not None
                          else "") + ("still going at the end" if not q.get("ended") else "it ended%s: %s" % (
                              "" if q.get("to") is None else " at %.0f s" % q["to"], q["ended"]))))
        f = q.get("fine")
        if f:
            lines.append("  Its finer search near the box from %.0f s, %.2f from the middle (cells %g wide, floors %g "
                         "high, within %g of the box; the box on floor%s %s of it): %d steps, %d of them failed; %d "
                         "places stood in (floor%s %s, the unit %.2f below to %.2f above where it began), %d steps "
                         "found shut, %d places taken as solid; forgotten %d time%s; %s." % (
                             f["from"], f["away"], f.get("cell") or 0, f.get("floor") or 0, f.get("near") or 0,
                             "" if len(f.get("floors") or []) == 1 else "s",
                             ", ".join("%+d" % k for k in f.get("floors") or []) or "-", f.get("steps") or 0,
                             f.get("failed") or 0, f.get("cells") or 0,
                             "" if len(f.get("floors stood on") or []) == 1 else "s",
                             ", ".join("%+d" % k for k in f.get("floors stood on") or []) or "-",
                             -(f.get("height") or [0, 0])[0], (f.get("height") or [0, 0])[1],
                             f.get("shut") or 0, f.get("solid") or 0, f.get("forgiven") or 0,
                             "" if f.get("forgiven") == 1 else "s",
                             "still going at the end" if not f.get("ended") else "it ended%s: %s" % (
                                 "" if f.get("to") is None else " at %.0f s" % f["to"], f["ended"])))
    if (v.get("sights") or [0])[0]:
        lines.append("  which enemies the unit can see, asked %d times: %d reads of one in sight, %d of one behind a wall" % (
            tuple(v["sights"])))
    for n in v.get("plans") or []:
        lines.append("A planned way to %s asked for at %.0f s (try %d): %s." % (
            way_name(n["volume"]), n["run second"], n["try"],
            "no answer by the run's end" if n["answered"] is None else "none, %s" % n["why"] if not n["places"] else
            "%d places, %.1f long, %.1f s to plan%s" % (n["places"], n["length"], n["seconds"], "" if n["whole"] else
                                                       "; it ends %.1f short (%s)" % (n["left"], n["why"]))))
    lines += doors_text(v.get("doors"))
    backs = [n for n in v.get("saves") or [] if n.get("back")]
    if backs:
        lines.append("    back to the level's own checkpoint, stuck: %d time%s: %s" % (
            len(backs), "" if len(backs) == 1 else "s", "; ".join("%.0f s, %s, on again %s" % (
                n["run second"], n["back"], "never" if n["went on at"] is None else "at %.0f s" % n["went on at"])
                for n in backs)))
    for v_, vols in sorted((v.get("endless") or {}).items()):
        lines.append("    script %s's wait on volume%s %s never passes (what it waits for is always false): not gone for" % (
            v_, "" if len(vols) == 1 else "s", ", ".join(str(x) for x in vols)))
    for n in v.get("saves") or []:
        lines.append("The game was saved and quit at %.0f s%s: %s%s." % (
            n["run second"], ", asked for" if n["volume"] is None else ", before volume %d's wait" % n["volume"],
            n["why"] if n.get("why") else "not gone on from by the run's end" if n.get("went on at") is None else
            "gone on from at %.0f s, the game time from %s back to %s" % (n["went on at"], n["game time"], n["to"]),
            "" if not n.get("kept as") else "; its profile kept as %s (%d files)" % (n["kept as"], n["files"])))
    for b in v.get("levels") or []:
        lines.append("Another level began at %.0f s: %d trigger volumes, %d before (the game time from %s to %d); what "
                     "was kept of the level before was forgotten.%s" % (
                         b["run second"], b["volumes"][1], b["volumes"][0], b["game time"][0], b["game time"][1],
                         "" if "play began" not in b else " Its play began at %.0f s, its opening scene over (the game "
                         "time from %s to %d)." % tuple(b["play began"])))
    for b in v.get("set back") or []:
        lines.append("The level was set back at %.0f s (the game time from %d to %d; %d waits passed and %d left "
                     "alone until then%s): its waits read again." % (
                         b["run second"], b["game time"][0], b["game time"][1], b["passed"], b["left alone"],
                         "" if not b.get("answering") else "; script %d's volume %d was being answered" % tuple(
                             b["answering"])))
    for st in v.get("stands") or []:
        lines.append("Stood for script %d from %.0f s (it %s): %s%s." % (
            st["script"], st["from"], ", then ".join(st["doing"]) or "went on",
            "to %.0f s, %s" % (st["to"], st["why"]) if st.get("to") is not None else "to the end",
            "; %d turns of the view in a look round" % st["looks"] if st.get("looks") else ""))
    if v.get("problem"):
        lines.append(v["problem"] + ".")
    if v.get("waits"):
        lines.append("")
        lines.append("Each wait read (run second, script, the innermost function; the innermost frame's expression):")
        for w in v["waits"]:
            lines.append("  %7.0f s  script %d, function %d%s: %s" % (
                w["run second"], w["script"], w["function"],
                " (volume%s %s)" % ("" if len(w["volumes"]) == 1 else "s", ", ".join(str(x) for x in w["volumes"]))
                if w["volumes"] else "", w["expression"]))
    if v.get("rows"):
        lines += ["", "| Run second | What | Turned | Moved | To the way point | To the centre | Way point | Inside |",
                  "| --- | --- | --- | --- | --- | --- | --- | --- |"]
        for r in v["rows"][:120]:
            lines.append("| %.0f | %s | %s |" % (r["run second"], r["what"], " | ".join(
                "-" if r.get(k) is None else str(r[k]) for k in VOLUME_ROW_KEYS[2:])))
        if len(v["rows"]) > 120:
            lines.append("| ... | %d more rows in level.tsv | | | | | | |" % (len(v["rows"]) - 120))
    return lines


def volume_text(v):
    """The report's lines for the volume answer's summary V."""
    lines = ["", "The volume answer (--answer-volume %d): %s; %s" % (
        v["index"], "the walk began at run second %.0f (%s)" % (v["began at run second"], v["began why"])
        if v.get("began at run second") is not None else "no walk (the state at the end: %s)" % v["state at the end"],
        "inside at run second %.0f, %s, %.0f s in all" % (
            v["inside at run second"], "once" if v["times inside"] == 1 else "%d times" % v["times inside"],
            v["seconds inside"])
        if v.get("inside at run second") is not None else "never inside")]
    facts = v.get("volume") or {}
    if facts:
        lines.append("The volume: %s of the level's %s; its box %s; its centre %.2f from the player when first read%s."
                     % (v["index"], "-" if facts.get("count") is None else facts["count"],
                        " by ".join("%.2f" % e for e in facts["extents"]), facts["centre to the player"],
                        ", %.2f from the flag" % facts["centre to the flag"] if facts.get("centre to the flag")
                        is not None else ""))
    if v.get("began at run second") is not None:
        lines.append("The way: %d way points from %d points of the player's path, %d loop(s) left out; %d walks, %d "
                     "turns, %d steps aside, %d stalls." % (v["way points"], v["path points"], v["loops cut"],
                                                            v["walks"], v["turns"], v["steps aside"], v["stalls"]))
    if v.get("lifted at run second") is not None:
        lines.append("Carried up out of the box's top at run second %.0f, to %.2f above its floor; the player stood "
                     "still." % (v["lifted at run second"], v["lift top"]))
    if v.get("carried at run second") is not None:
        lines.append("Carried out of the box with no push of ours at run second %.0f, at most %.2f from its centre "
                     "(flat); the player stood still." % (v["carried at run second"], v["carried most"]))
    if v.get("another level at run second") is not None:
        lines.append("Another level from run second %.0f (the level's volume count changed): the answer stopped." %
                     v["another level at run second"])
    for h in v.get("hops") or []:
        lines.append("--volume-next: volume %d (its box %s), %.2f away (flat) when the walk to it began at run second "
                     "%.0f; %s." % (h["index"], " by ".join("%.2f" % x for x in h["extents"]), h["distance"],
                                    h["began"], "inside at run second %.0f" % h["inside at"]
                                    if h.get("inside at") is not None else "never inside"))
    if v.get("global") is not None and v["global"] >= 0:
        changes = ["%d from %.0f s" % (val, t) for t, val in v.get("global changes") or []]
        if len(changes) > 10:
            changes = changes[:6] + ["...", changes[-2], changes[-1] + " (the first %d changes kept)" % len(changes)]
        lines.append("Global %d: %s at the device test's answer; as it changed: %s." % (
            v["global"], "-" if v.get("global first") is None else v["global first"], ", ".join(changes) or "-"))
    if v.get("problem"):
        lines.append(v["problem"] + ".")
    lines.append("")
    if v.get("rows"):
        lines += ["| Run second | What | Turned | Moved | To the way point | To the centre | Way point | Inside |",
                  "| --- | --- | --- | --- | --- | --- | --- | --- |"]
        for r in v["rows"][:120]:
            lines.append("| %.0f | %s | %s |" % (r["run second"], r["what"], " | ".join(
                "-" if r.get(k) is None else str(r[k]) for k in VOLUME_ROW_KEYS[2:])))
        if len(v["rows"]) > 120:
            lines.append("| ... | %d more rows in volume.tsv | | | | | | |" % (len(v["rows"]) - 120))
    return lines


def answer_text(a):
    lines = ["", "The view answer (--answer-view): %d look pushes, %d answered; %d walk tries; %s" % (
        a["look pushes"], a["look answers"], a["walk tries"],
        "walking from run second %.0f, %d walks of the spiral" % (a["walks from run second"], a["spiral walks"])
        if a.get("walks from run second") is not None else "no walk (the phase at the end: %s)" %
        a["phase at the end"]), ""]
    if a.get("look by") == "counts":
        passes = a.get("passes") or []
        lines[-1:-1] = ["The look tests by the level's counts (globals 17 and 18): %d passes%s; %s." % (
            sum(1 for p in passes if p["way"] != "set back"),
            " (%s)" % ", ".join("%s at %.0f s, asked %s" % (p["way"], p["run second"], p["asked"]) if p["asked"]
                                else "%s at %.0f s" % (p["way"], p["run second"]) for p in passes[:12])
            if passes else "",
            {"normal": "the normal path", "inverted": "the look set inverted",
             "other": "the other branch (neither count at %d)" % LOOK_NORMAL_AT}.get(a.get("branch"),
                                                                             "the four not passed"))]
    if a.get("reverts") is not None:
        lines[-1:-1] = ["--answer-revert: %s%s." % (
            "; ".join("a revert at %.0f s (the game time from tick %d to %d, %d trigger volumes; the answers were at "
                      "%s: %d look answers, the device answer %s, the volume answer %s): the look tests again" % (
                          r["run second"], r["game time from"], r["game time to"], r["volume count"], r["phase"],
                          r["look answers"], r["device"] or "-", r["volume"] or "-") for r in a["reverts"])
            or "no revert in the tests' level", "; no more looked for: %s" % a["reverts off"]
            if a.get("reverts off") else "")]
    if a.get("skip presses") is not None:
        lines[-1:-1] = ["--skip-scenes: %d presses of the A button (a read each) before the player's view answered "
                        "a tap." % a["skip presses"]]
    if a.get("second-view reads dropped"):
        lines[-1:-1] = ["Camera reads of the render view's second view, dropped: %d." % a["second-view reads dropped"]]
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
    d = a.get("device")
    if d:
        lines += ["", "The device answer (--answer-device, object %d, group %d): %s; %d tries from near the flag, "
                  "%d presses of the action button, %d pushes; the group read %s first and %s at the highest%s%s" % (
                      d["object"], d["group"], "the group set at run second %.0f" % d["group set at run second"]
                      if d.get("group set at run second") is not None else "the group not set (the state at the "
                      "end: %s)" % d["state at the end"], d["tries"], d["presses"], d["pushes"],
                      "-" if d.get("group first read") is None else "%.2f" % d["group first read"],
                      "-" if d.get("group highest") is None else "%.2f" % d["group highest"],
                      "; the control's position and power groups %s and %s" % tuple(d["group indices"])
                      if d.get("group indices") else "", "; " + d["problem"] if d.get("problem") else "")]
        if d.get("group indices"):
            lines += ["", "The control's position group (device_can_be_operated lets the control be used only while its "
                      "value is 1.0): value %s, flags %s at the end; its values as they changed: %s; %s" % (
                          d.get("position group value"), d.get("position group flags"),
                          ", ".join("%g from %.0f s" % (v, t) for t, v in d.get("position group changes") or [])
                          or "-", "usable from run second %.0f" % d["usable from run second"]
                          if d.get("usable from run second") is not None else "never usable by the reads")]
        lines.append("")
        if d["rows"]:
            lines += ["| Run second | What | Answered | Turned | Up-down | Moved | To the stand point | To the "
                      "control | To the flag | View on forward | Group | Position group |",
                      "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
            for r in d["rows"][:120]:
                lines.append("| %.0f | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % tuple(
                    [r["run second"], r["what"], "-" if r.get("answered") is None else
                     ("yes" if r["answered"] else "no")] +
                    ["-" if r.get(k) is None else str(r[k]) for k in DEVICE_ROW_KEYS[3:]]))
            if len(d["rows"]) > 120:
                lines.append("| ... | %d more rows in device.tsv | | | | | | | | | | |" % (len(d["rows"]) - 120))
    f = a.get("follow")
    if f:
        lines += ["", "The follow answer (--answer-follow, object %d): %s; %d walks, %d turns, %d steps aside%s; near "
                  "the guide %d times, %.0f s in all; the guide %.2f to %.2f away (flat); the guide's path %.2f, %s "
                  "from where it was first read; the player's path %.2f, %s from where the follow began" % (
                      f["object"], "began at run second %.0f" % f["began at run second"]
                      if f.get("began at run second") is not None else "never began (the device test not answered)",
                      f["walks"], f["turns"], f["steps aside"], ", %d presses of %s" % (
                          f["presses"], "the action button" if f.get("buttons") in (None, ["x-button"]) else
                          "the buttons %s in turn" % " ".join(f["buttons"]))
                      if f.get("presses") is not None else "", f["times near"], f["seconds near"],
                      f["nearest"] or 0.0, f["farthest"] or 0.0, f["guide path"],
                      "-" if f.get("guide from start") is None else "%.2f" % f["guide from start"], f["player path"],
                      "-" if f.get("player from start") is None else "%.2f" % f["player from start"])]
        if f.get("began at run second") is not None and not f.get("guide read"):
            lines.append("The guide's place was never read (its header empty, or at the origin).")
        if f.get("problem"):
            lines.append(f["problem"] + ".")
        if f.get("guide moves"):
            lines.append("The guide's moves of 0.5 or more (run seconds): %s." % ", ".join(
                "%.0f" % t for t, _ in f["guide moves"][:60]))
        lines.append("")
        if f["rows"]:
            lines += ["| Run second | What | Turned | Up-down | Moved | To the guide | Guide moved |",
                      "| --- | --- | --- | --- | --- | --- | --- |"]
            for r in f["rows"][:120]:
                lines.append("| %.0f | %s | %s | %s | %s | %s | %s |" % tuple(
                    [r["run second"], r["what"]] +
                    ["-" if r.get(k) is None else str(r[k]) for k in FOLLOW_ROW_KEYS[2:7]]))
            if len(f["rows"]) > 120:
                lines.append("| ... | %d more rows in follow.tsv | | | | | |" % (len(f["rows"]) - 120))
    if a.get("volume"):
        lines += volume_text(a["volume"])
    if a.get("level"):
        lines += level_text(a["level"])
    return lines


class Stopped(BaseException):
    """The harness was asked to stop (SIGTERM). Not an Exception:
     the guard round an answer's own faults took one stop of four for
    a fault of the answer, and that run went on."""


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


def find_stop(status, outs, errs, places, seconds, harness_stop=None, code=None, record=None):
    """Where a run stopped, from its exit status and what the start-up
    wrote: a crash report (the faulting place and the callers on its
    stack, by the image's map: of the stack's words that point into the
    image, those that follow a call instruction), a missing function, the
    time limit, or the exit status (a signal's, with the host's record of
    the fault when --fault-record kept one)."""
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
        if isinstance(status, int) and status < 0:
            # ended by a signal of the host's with no crash line: a fault
            # the program's own handler was never told of
            stop["by signal"] = -status
    if record:
        stop["host record"] = record
    return stop


# ---------------------------------------------------------------- the host's record of a fault

FAULT_PATTERN = "/proc/sys/kernel/core_pattern"
FAULT_SIGNALS = {4: "an instruction that is none", 6: "the process's own abort", 7: "a bus fault",
                 8: "an arithmetic fault", 9: "a kill from outside", 11: "a bad memory access",
                 15: "an end asked for from outside"}
NOTE_STATUS, NOTE_TABLE, NOTE_SIGNAL, NOTE_FILES = 1, 6, 0x53494749, 0x46494c45
FAULT_HOST_PAGES = 0x10000  # the host's own pages lie at its call page's address and at most this far under it
FAULT_OLD_PAGE = 0xffffffffff600000     # and, in a 64-bit process, its one old call page at the top of memory
# Each thread's registers as the record's status notes hold them
# (the host's own order), and which of them the report words
FAULT_REGS_32 = ("ebx", "ecx", "edx", "esi", "edi", "ebp", "eax", "ds", "es", "fs", "gs", "orig_eax", "eip", "cs",
                 "eflags", "esp", "ss")
FAULT_REGS_64 = ("r15", "r14", "r13", "r12", "rbp", "rbx", "r11", "r10", "r9", "r8", "rax", "rcx", "rdx", "rsi",
                 "rdi", "orig_rax", "rip", "cs", "eflags", "rsp", "ss", "fs_base", "gs_base", "ds", "es", "fs", "gs")
FAULT_SEGMENTS = ("cs", "ss", "ds", "es", "fs", "gs")
FAULT_GENERAL = ("eax", "ebx", "ecx", "edx", "esi", "edi", "ebp",
                 "rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15")
FAULT_SMALL = 0x10000           # a register under this is worded as a number; one that points nowhere is not kept


def read_fault_file(path):
    """The host's record of a fault (its core file) as a dict: the signal,
    its code and the address at fault, each thread's instruction and stack
    pointers (the faulting thread first, as the host writes them), every
    mapped range (start, end, flags) and the mapped files (start, end,
    offset, name), and how many bytes of memory the file holds: the host's
    own pages (it always keeps the page its calls go through and the few
    under it; its start-up table in the record says where that is) and the
    process's own, which the harness's setting leaves none of. None when
    the file is no such record."""
    try:
        with open(path, "rb") as f:
            head = f.read(64)
            if len(head) < 52 or head[:4] != b"\x7fELF" or head[5] != 1:
                return None
            wide = head[4] == 2
            kind, machine = struct.unpack_from("<HH", head, 16)
            if kind != 4:
                return None
            if wide:
                at, sections = struct.unpack_from("<QQ", head, 32)
                size, count = struct.unpack_from("<HH", head, 54)
            else:
                at, sections = struct.unpack_from("<II", head, 28)
                size, count = struct.unpack_from("<HH", head, 42)
            if count == 0xffff and sections:
                # more ranges than the header's count holds: the first
                # section header has the true count
                f.seek(sections)
                first = f.read(64)
                count = struct.unpack_from("<I", first, 44 if wide else 28)[0]
            f.seek(at)
            table = f.read(size * count)
            ranges, notes, kept = [], [], []
            for i in range(count):
                if wide:
                    what, flags, offset, start, _, filed, mem, _ = struct.unpack_from("<IIQQQQQQ", table, i * size)
                else:
                    what, offset, start, _, filed, mem, flags, _ = struct.unpack_from("<IIIIIIII", table, i * size)
                if what == 1:
                    ranges.append((start, start + mem, flags))
                    if filed:
                        kept.append((start, filed))
                elif what == 4:
                    notes.append((offset, filed))
            got = {"wide": wide, "machine": machine, "threads": [], "ranges": sorted(ranges), "files": [],
                   "host pages kept": 0, "memory kept": sum(n for _, n in kept), "signal": None, "code": None,
                   "address": None}
            word, step = ("<Q", 8) if wide else ("<I", 4)
            for offset, filed in notes:
                f.seek(offset)
                raw = f.read(min(filed, 64 << 20))
                p = 0
                while p + 12 <= len(raw):
                    name_size, desc_size, what = struct.unpack_from("<III", raw, p)
                    p += 12
                    name = raw[p:p + name_size].rstrip(b"\0")
                    p += (name_size + 3) & ~3
                    desc = raw[p:p + desc_size]
                    p += (desc_size + 3) & ~3
                    if name != b"CORE":
                        continue
                    if what == NOTE_STATUS:
                        # (the thread's own id is the status note's fourth
                        # word after its signal words)
                        if machine == 62 and len(desc) >= 112 + 27 * 8:
                            regs = struct.unpack_from("<27Q", desc, 112)
                            got["threads"].append({"ip": regs[16], "sp": regs[19],
                                                   "id": struct.unpack_from("<i", desc, 32)[0],
                                                   "regs": dict(zip(FAULT_REGS_64, regs))})
                        elif machine == 3 and len(desc) >= 72 + 17 * 4:
                            regs = struct.unpack_from("<17I", desc, 72)
                            got["threads"].append({"ip": regs[12], "sp": regs[15],
                                                   "id": struct.unpack_from("<i", desc, 24)[0],
                                                   "regs": dict(zip(FAULT_REGS_32, regs))})
                    elif what == NOTE_SIGNAL and len(desc) >= 24:
                        got["signal"], _, got["code"] = struct.unpack_from("<iii", desc, 0)
                        got["address"] = struct.unpack_from("<Q", desc, 16)[0] if wide else \
                            struct.unpack_from("<I", desc, 12)[0]
                    elif what == NOTE_TABLE:
                        for k in range(0, len(desc) - 2 * step + 1, 2 * step):
                            key, value = (struct.unpack_from(word, desc, k + j * step)[0] for j in range(2))
                            if key == 0:
                                break
                            if key == 33:       # where the host's call page is
                                got["host pages kept"] = sum(
                                    n for start, n in kept if value - FAULT_HOST_PAGES <= start <= value or
                                    (wide and start == FAULT_OLD_PAGE))
                    elif what == NOTE_FILES:
                        if len(desc) < 2 * step:
                            continue
                        n = struct.unpack_from(word, desc, 0)[0]
                        page = struct.unpack_from(word, desc, step)[0]
                        names = desc[(2 + 3 * n) * step:].split(b"\0")
                        for k in range(n):
                            if (2 + 3 * k + 3) * step > len(desc) or k >= len(names):
                                break
                            start, end, pages = (struct.unpack_from(word, desc, (2 + 3 * k + j) * step)[0]
                                                 for j in range(3))
                            got["files"].append((start, end, pages * page, names[k].decode("utf-8", "replace")))
            got["memory kept"] -= got["host pages kept"]
            return got
    except (OSError, struct.error):
        return None


def image_extent(image):
    """How many bytes of memory the image takes once loaded (its PE
    header's own count), or None."""
    at, header = image_header(image)
    if header is None:
        return None
    try:
        with open(image, "rb") as f:
            f.seek(at + 24 + 56)
            return struct.unpack("<I", f.read(4))[0]
    except (OSError, struct.error):
        return None


class HostNames:
    """The names a host library's own tables give its functions:
     for a place in a mapped file of the host's (a shared library),
    the function it lies in, by the file's table of names (its full table
    when it has one, else the names it gives other files) and its list of
    loaded parts. Nothing of the process is read: only the library's file
    on the host."""

    MOST = 400000                   # names read from one file at most

    def __init__(self):
        self.tables = {}

    def table(self, path):
        """(the file's loaded parts [(file offset, address, bytes)], its
        functions [(address, bytes, name)] by address, which table), or
        None for a file that is no such library or cannot be read."""
        if path in self.tables:
            return self.tables[path]
        got = None
        try:
            with open(path, "rb") as f:
                head = f.read(64)
                if len(head) >= 52 and head[:4] == b"\x7fELF" and head[5] == 1:
                    wide = head[4] == 2
                    if wide:
                        parts_at, sections_at = struct.unpack_from("<QQ", head, 32)
                        part_size, part_count, section_size, section_count = struct.unpack_from("<HHHH", head, 54)
                    else:
                        parts_at, sections_at = struct.unpack_from("<II", head, 28)
                        part_size, part_count, section_size, section_count = struct.unpack_from("<HHHH", head, 42)
                    loads = []
                    f.seek(parts_at)
                    raw = f.read(part_size * part_count)
                    for i in range(part_count):
                        if wide:
                            kind, _, offset, address, _, filed = struct.unpack_from("<IIQQQQ", raw, i * part_size)
                        else:
                            kind, offset, address, _, filed = struct.unpack_from("<IIIII", raw, i * part_size)
                        if kind == 1:
                            loads.append((offset, address, filed))
                    f.seek(sections_at)
                    raw = f.read(section_size * section_count)
                    sections = []
                    for i in range(section_count):
                        if wide:
                            _, kind, _, _, offset, size, link, _, _, each = struct.unpack_from(
                                "<IIQQQQIIQQ", raw, i * section_size)
                        else:
                            _, kind, _, _, offset, size, link, _, _, each = struct.unpack_from(
                                "<10I", raw, i * section_size)
                        sections.append((kind, offset, size, link, each))
                    # the full table of names (kind 2) before the one for other files (kind 11)
                    names, which = [], None
                    for want, word in ((2, "its full table of names"), (11, "the names it gives other files")):
                        for kind, offset, size, link, each in sections:
                            if kind != want or not each or link >= len(sections):
                                continue
                            f.seek(sections[link][1])
                            text = f.read(min(sections[link][2], 64 << 20))
                            f.seek(offset)
                            table = f.read(min(size, self.MOST * each))
                            for k in range(0, len(table) - each + 1, each):
                                if wide:
                                    name, info, _, where, value, length = struct.unpack_from("<IBBHQQ", table, k)
                                else:
                                    name, value, length, info, _, where = struct.unpack_from("<IIIBBH", table, k)
                                if info & 0xf not in (2, 10) or not where or not value:
                                    continue        # a function defined in this file
                                end = text.find(b"\0", name)
                                word_ = text[name:end if end >= 0 else None].decode("ascii", "replace")
                                if word_:
                                    names.append((value, length, word_))
                        if names:
                            which = word
                            break
                    if loads and names:
                        got = (loads, sorted(set(names)), which)
        except (OSError, struct.error):
            got = None
        self.tables[path] = got
        return got

    def name(self, path, offset):
        """Words for the place OFFSET bytes into the file PATH: the
        function it is in and how far, or None."""
        table = self.table(path)
        if table is None:
            return None
        loads, names, which = table
        address = None
        for at, base, filed in loads:
            if at <= offset < at + filed:
                address = base + offset - at
                break
        if address is None:
            return None
        i = bisect.bisect_right(names, (address, 1 << 62, "")) - 1
        if i < 0:
            return None
        value, length, word = names[i]
        if length and address - value >= length:
            return "0x%x past the end of %s, the nearest function under it by %s" % (
                address - value - length, word, which)
        return "%s+0x%x by %s" % (word, address - value, which)


class FaultPlaces:
    """Words for an address of a fault record: a place of the image (by
    its map), a mapped file by its own name and the offset into it (and,
    for a host library, the function there by the library's own table of
    names), or the
    range of memory no file backs. A file under one of the HIDE folders (the
    user's data, the run's own folders) is not named."""

    def __init__(self, record, image, places, base=None, hide=()):
        self.record, self.places = record, places
        self.host = HostNames()
        self.hide = [os.path.realpath(h) for h in hide if h]
        real = os.path.realpath(image) if image else None
        firsts = [s for s, _, offset, name in record["files"] if name == real and offset == 0]
        self.base = min(firsts) if firsts else base if base is not None else IMAGE_BASE
        self.extent = (image_extent(image) if image else None) or 0
        self.starts = [r[0] for r in record["ranges"]]

    def hidden(self, path):
        real = os.path.realpath(path) if path.startswith("/") else path
        return any(real == h or real.startswith(h + os.sep) for h in self.hide)

    def name(self, path):
        if self.hidden(path):
            return "a file of the run's own folders or the user's data (not named)"
        return "the file %s" % os.path.basename(path)

    def function(self, address):
        """For an address in a mapped file of the host's that is not
        hidden: the function there by the file's own table, or None."""
        for start, end, offset, name in self.record["files"]:
            if start <= address < end:
                if self.hidden(name) or not name.startswith("/"):
                    return None
                return self.host.name(name, address - start + offset)
        return None

    def range_of(self, address):
        i = bisect.bisect_right(self.starts, address) - 1
        if i >= 0 and address < self.record["ranges"][i][1]:
            return self.record["ranges"][i]
        return None

    def kind(self, address):
        """image, file, memory or none, with the file's name for a file."""
        if 0 <= address - self.base < self.extent:
            return "image", None
        for start, end, _, name in self.record["files"]:
            if start <= address < end:
                return "file", name
        return ("memory", None) if self.range_of(address) else ("none", None)

    def where(self, address):
        kind, name = self.kind(address)
        if kind == "image":
            at = address - self.base + IMAGE_BASE
            self.places.learn([at])
            return "in the image, %s" % self.places.where(at)["text"]
        if kind == "file":
            first = min(s for s, _, _, n in self.record["files"] if n == name)
            function = self.function(address)
            return "in %s, 0x%x above where its first mapped range begins%s" % (
                self.name(name), address - first, "" if function is None else ": %s" % function)
        r = self.range_of(address)
        if r:
            flags = "".join(c if r[2] & bit else "-" for c, bit in (("r", 4), ("w", 2), ("x", 1)))
            return "in memory no file backs (a range of 0x%x bytes, %s, 0x%x into it)" % (
                r[1] - r[0], flags, address - r[0])
        i = bisect.bisect_right(self.starts, address)
        above = self.record["ranges"][i][0] - address if i < len(self.starts) else None
        below = address - self.record["ranges"][i - 1][1] if i > 0 else None
        near = []
        if below is not None:
            near.append("0x%x above the end of the range under it" % below)
        if above is not None:
            near.append("0x%x under the start of the range above it" % above)
        return "in no mapped range" + (" (%s)" % ", ".join(near) if near else "")


FAULT_WINE_SIGNAL = 10          # the signal Wine stops its own threads with: every thread Wine made leaves it open
FAULT_NAMES_EVERY = 10.0        # seconds between two reads of the threads' names while the process runs
FAULT_NAMES_MOST = 4096


def fault_words(record, image, places, base=None, hide=(), names=None):
    """A fault record as the report's dict: its numbers and the lines that
    say where the faulting thread was. NAMES: {host thread id: (the
    host's name of the thread, the mask of the signals it blocks)}, read
    while the process ran."""
    at = FaultPlaces(record, image, places, base, hide)
    threads = record["threads"]
    out = {"signal": record["signal"], "code": record["code"], "threads": len(threads),
           "ranges": len(record["ranges"]), "files": len(set(n for _, _, _, n in record["files"])),
           "memory kept": record["memory kept"], "host pages kept": record["host pages kept"],
           "image base": "0x%x" % at.base, "lines": []}
    lines = out["lines"]
    lines.append("the host's record of the fault (%d threads, %d mapped ranges, %d mapped files; none of the "
                 "process's memory in it, %d bytes of the host's own pages): signal %s%s, code %s" % (
                     len(threads), len(record["ranges"]), out["files"], record["host pages kept"], record["signal"],
                     " (%s)" % FAULT_SIGNALS[record["signal"]] if record["signal"] in FAULT_SIGNALS else "",
                     record["code"]))
    if record["address"] is not None and record["signal"] in (4, 7, 8, 11) and (record["code"] or 0) > 0:
        out["address"] = "0x%x" % record["address"]
        lines.append("the address at fault 0x%x: %s" % (record["address"], at.where(record["address"])))
    elif record["signal"] is not None and (record["code"] or 0) <= 0:
        lines.append("the signal was sent by a process, not raised by a fault of the thread's own")
    if threads:
        out["instruction"], out["stack pointer"] = "0x%x" % threads[0]["ip"], "0x%x" % threads[0]["sp"]
        lines.append("the faulting thread's instruction 0x%x: %s" % (threads[0]["ip"], at.where(threads[0]["ip"])))
        lines.append("its stack pointer 0x%x: %s" % (threads[0]["sp"], at.where(threads[0]["sp"])))
        # The faulting thread among the process's threads, its
        # segment registers beside the other threads', and where each of
        # its other registers points (a register that is no address of the
        # process and no small number is not kept: it may be data)
        regs = threads[0].get("regs")
        ids = sorted(t["id"] for t in threads if t.get("id"))
        if threads[0].get("id") in ids and len(ids) == len(threads):
            out["thread"] = [ids.index(threads[0]["id"]) + 1, len(ids)]
            lines.append("the faulting thread is number %d of the process's %d threads by the host's thread ids (the "
                         "lowest is the first made)" % (out["thread"][0], len(ids)))
        # Whose thread it is. A thread Wine made leaves Wine's
        # own signals open; a thread a host library made for itself (the
        # software graphics driver's workers) blocks them, and Wine's
        # handler cannot take a fault there: it loads the segment
        # registers from a thread block such a thread does not have and
        # faults again at its first read through them (shown by a fault
        # signal sent to such a thread of a scratch run: the record of
        # the ends seen, to the instruction).
        bit = 1 << (FAULT_WINE_SIGNAL - 1)
        mine = (names or {}).get(threads[0].get("id"))
        host_made = None
        if mine is not None:
            host_made = mine[1] is not None and bool(mine[1] & bit)
            such = sum(1 for t in threads if ((names.get(t.get("id")) or (None, None))[1] or 0) & bit)
            out["thread name"], out["thread host-made"] = mine[0], host_made
            lines.append("the host's name of that thread: %s; %s" % (mine[0], (
                "it blocks the signal Wine stops its own threads with: a thread a host library made for itself, "
                "as %d of the %d threads are" % (such, len(threads))) if host_made else
                "it leaves Wine's own signals open, as a thread Wine made does"))
        if regs:
            out["segments"] = dict((n, "0x%x" % regs[n]) for n in FAULT_SEGMENTS if n in regs)
            lines.append("its segment registers: %s" % ", ".join("%s 0x%x" % (n, regs[n]) for n in FAULT_SEGMENTS
                                                                  if n in regs))
            odd = []
            for n in ("fs", "gs"):
                others = {}
                for t in threads[1:]:
                    v = (t.get("regs") or {}).get(n)
                    if v is not None:
                        others[v] = others.get(v, 0) + 1
                if not others:
                    continue
                top = sorted(others.items(), key=lambda kv: (-kv[1], kv[0]))
                lines.append("the other %d threads' %s: %s%s" % (
                    sum(others.values()), n, ", ".join("0x%x in %d" % kv for kv in top[:4]),
                    "" if len(top) <= 4 else " and %d more values" % (len(top) - 4)))
                if regs.get(n) not in others and len(top) == 1:
                    odd.append("%s is 0x%x where every other thread's is 0x%x%s" % (
                        n, regs[n], top[0][0], " (no selector at all: any read through it is a protection fault)"
                        if regs[n] == 0 else ""))
            if odd:
                out["odd segments"] = odd
                lines.append("the faulting thread's %s" % "; its ".join(odd))
                if host_made and record["signal"] == 11:
                    out["second fault"] = True
                    lines.append("so this is the record of a second fault: a first fault came on a thread Wine did "
                                 "not make, Wine's handler took it there, loaded the segment registers from a thread "
                                 "block that thread does not have, and faulted at its first read through them; the "
                                 "first fault's own place (the host library's code on this thread, or what it read) "
                                 "is not in the record")
            words = []
            for n in FAULT_GENERAL:
                if n not in regs:
                    continue
                v = regs[n]
                if v < FAULT_SMALL:
                    words.append("%s 0x%x" % (n, v))
                elif at.kind(v)[0] in ("image", "file", "memory"):
                    words.append("%s 0x%x (%s)" % (n, v, at.where(v)))
                else:
                    words.append("%s no address of the process (not kept)" % n)
            if words:
                lines.append("its general registers, by where each points: %s" % "; ".join(words))
        tally = {}
        for t in threads[1:]:
            kind, name = at.kind(t["ip"])
            key = "the image" if kind == "image" else at.name(name) if kind == "file" else \
                "memory no file backs" if kind == "memory" else "no mapped range"
            tally[key] = tally.get(key, 0) + 1
        if tally:
            lines.append("the other %d threads' instructions: %s" % (len(threads) - 1, ", ".join(
                "%d in %s" % (n, key) for key, n in sorted(tally.items(), key=lambda kv: (-kv[1], kv[0])))))
    return out


# A 32-bit program has 4 GB of addresses, and two of port/play's long
# runs ended with none left in one piece for what was asked. So a run notes
# every ROOM_EVERY seconds what its process holds and its largest free piece,
# counted as port/longrun counts them, in room.tsv; the report has the lowest.
ROOM_EVERY, ROOM_TOP = 60.0, 1 << 32


def read_room(pid):
    """(the MB of addresses process PID holds below 4 GB, the MB of the
    largest piece free there), or None when it cannot be read."""
    end = hole = taken = 0
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                start, stop = (int(x, 16) for x in line.split(None, 1)[0].split("-"))
                if start >= ROOM_TOP:
                    break
                hole, end, taken = max(hole, start - end), max(end, stop), taken + stop - start
    except (OSError, ValueError):
        return None
    return (taken >> 20, max(hole, ROOM_TOP - end) >> 20) if end else None


class RoomLog:
    """The run's process's addresses, read every ROOM_EVERY seconds into the
    file at PATH."""

    def __init__(self, path, read=read_room):
        self.path, self.read, self.at, self.rows = path, read, None, []

    def poll(self, pid, second):
        if pid is None or (self.at is not None and second - self.at < ROOM_EVERY):
            return
        self.at, got = second, self.read(pid)
        if got is None:
            return
        self.rows.append([round(second, 1)] + list(got))
        with open(self.path, "a") as f:
            if len(self.rows) == 1:
                f.write("second\taddresses MB\tlargest free piece MB\n")
            f.write("%.1f\t%d\t%d\n" % tuple(self.rows[-1]))

    def summary(self):
        if not self.rows:
            return None
        low = min(self.rows, key=lambda q: q[2])
        return {"reads": len(self.rows), "lowest": low, "last": self.rows[-1]}


class FaultRecord:
    """--fault-record: lets the host write its own record of a fault that
    ends the image's process by a signal, the kind of end no crash line of
    the start-up comes for. The record is the host's core file with none of
    the process's memory in it: the harness first tells the host to leave
    every kind of memory out (the process's filter set to 0 and read back),
    and only then lets it write the file, and only while the process's own
    folder is inside the run's folder. So the file holds each thread's
    registers, the mapped ranges and the mapped files' names, and nothing
    the program read. It is read after the run, then deleted."""

    def __init__(self, run_dir):
        self.inside = os.path.realpath(run_dir)
        self.pid, self.folder, self.problem, self.began = None, None, None, time.time()
        self.checked = None
        self.names, self.named = {}, None       # each thread's host name and blocked signals; when read last
        try:
            with open(FAULT_PATTERN) as f:
                pattern = f.read().strip()
        except OSError:
            pattern = ""
        if not pattern or pattern.startswith("|") or "/" in pattern:
            self.problem = "the host does not write its fault records into the process's own folder"

    def _folder(self, pid):
        """The process's own folder if it is inside the run's, None if it
        is outside, False if the process is no longer there to ask."""
        try:
            folder = os.path.realpath(os.readlink("/proc/%d/cwd" % pid))
        except OSError:
            return False
        return folder if folder == self.inside or folder.startswith(self.inside + os.sep) else None

    def _limit(self, pid, on):
        import resource
        soft, hard = resource.prlimit(pid, resource.RLIMIT_CORE)
        if on and hard == 0:
            return False
        resource.prlimit(pid, resource.RLIMIT_CORE, (hard if on else 0, hard))
        return True

    def poll(self, pid, now):
        """PID is the image's process, once found. The record is let on
        once, and taken off again if the process's folder leaves the
        run's."""
        if self.problem or pid is None:
            return
        if self.pid is None:
            try:
                with open("/proc/%d/coredump_filter" % pid, "w") as f:
                    f.write("0")
                with open("/proc/%d/coredump_filter" % pid) as f:
                    left = int(f.read().strip(), 16)
            except (OSError, ValueError):
                self.problem = "the host's filter of the process's memory could not be set"
                return
            if left != 0:
                self.problem = "the host's filter of the process's memory did not stay at 0"
                return
            folder = self._folder(pid)
            if not folder:
                if folder is None:
                    self.problem = "the process's own folder is outside the run's folder"
                return
            try:
                if not self._limit(pid, True):
                    self.problem = "the host allows the process no fault record"
                    return
            except (OSError, ValueError, ImportError, AttributeError):
                self.problem = "the process's limit on a fault record could not be raised"
                return
            self.pid, self.folder, self.checked = pid, folder, now
        elif now - self.checked >= 1.0:
            self.checked = now
            folder = self._folder(pid)
            if folder is None:
                try:
                    self._limit(pid, False)
                except (OSError, ValueError):
                    pass
                self.problem = "the process's own folder left the run's folder: the record was taken off again"
                self.folder = None
            elif folder:
                self.folder = folder
        if self.pid is not None and (self.named is None or now - self.named >= FAULT_NAMES_EVERY):
            self.named = now
            self._names(pid)

    def _names(self, pid):
        """Each thread's host name and the mask of the signals it blocks,
        kept by the host's thread id (a thread that has ended keeps its
        entry): which thread a record's faulting thread was."""
        try:
            tids = os.listdir("/proc/%d/task" % pid)
        except OSError:
            return
        for tid in tids:
            try:
                with open("/proc/%d/task/%s/comm" % (pid, tid)) as f:
                    name = f.read().strip()[:32]
                blocked = None
                with open("/proc/%d/task/%s/status" % (pid, tid)) as f:
                    for line in f:
                        if line.startswith("SigBlk:"):
                            blocked = int(line.split(":", 1)[1], 16)
                            break
                if len(self.names) < FAULT_NAMES_MOST or int(tid) in self.names:
                    self.names[int(tid)] = (name, blocked)
            except (OSError, ValueError):
                continue

    def read(self, image, places, base=None, hide=()):
        """After the run: the record in the process's folder, if the host
        wrote one, as the report's dict; the file is deleted."""
        if not self.folder or not os.path.isdir(self.folder):
            return None
        found = None
        for name in sorted(os.listdir(self.folder)):
            path = os.path.join(self.folder, name)
            if not name.startswith("core") or not os.path.isfile(path) or os.path.getmtime(path) < self.began - 1:
                continue
            record = read_fault_file(path)
            if record is None:
                continue
            size = os.path.getsize(path)
            os.remove(path)
            if record["memory kept"]:
                self.problem = "the host's record held %d bytes of the process's memory: deleted unread" % \
                    record["memory kept"]
                continue
            found = fault_words(record, image, places, base, hide, self.names)
            found["file bytes"] = size
        return found

    def where(self):
        return {"on": self.pid is not None and self.folder is not None, "problem": self.problem}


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
              launched, progress, code=None, record=None):
    """What a finished run reached and where it stopped, from its files in
    its folder."""
    def text_of(name):
        try:
            with open(os.path.join(run_dir, name), errors="replace") as f:
                return f.read().replace("\r", "")
        except OSError:
            return ""
    outs, errs = text_of("stdout.txt"), text_of("stderr.txt")
    out = {"stop": find_stop(status, outs, errs, places, settings["seconds"], harness_stop, code, record)}
    origin = started or launched
    reached = {"frames": progress[-1][1] if progress else 0,
               "frames_last_changed": progress[-1][0] if progress else None,
               "seconds": (reader_lines[-1][0] - origin) if reader_lines else 0.0,
               "start-up seconds": (started - launched) if started else None}
    out["reached"] = reached
    notes = dict((s["line"], s["note"]) for s in script_steps)
    pad, said = [], []
    threads = thread_lines([(when - origin, line) for when, line in reader_lines])
    if threads["rows"]:
        out["threads"] = threads
    made = pad_seconds(reader_lines)
    for k, (when, line) in enumerate(reader_lines):
        m = PAD_STEP_RE.match(line)
        if THREAD_LINE_RE.match(line):
            continue
        if m:
            pad.append({"script second": float(m.group(1)), "line": int(m.group(2)), "what": m.group(3),
                        "run second": made[k] - origin, "read second": when - origin,
                        "note": notes.get(int(m.group(2)), "")})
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


def thread_lines(lines):
    """The start-up's lines of the program's threads (--new-threads,
    THREAD_LINE_RE) among LINES [(run second, line)]: {"rows": [[second,
    "new" or "ended", id, main, stack low, stack top]] (the first
    THREAD_ROWS_KEPT), "new", "ended", "most at once", "main", "running"
    (the ids begun and not ended), "stacks": {size in KB: count}}."""
    got = {"rows": [], "new": 0, "ended": 0, "most at once": 0, "main": None, "running": [], "stacks": {}}
    live = []
    for second, line in lines:
        m = THREAD_LINE_RE.match(line.strip())
        if not m:
            continue
        kind, tid = m.group(1), "0x" + m.group(2)
        low = "0x" + m.group(4) if m.group(4) else None
        top = "0x" + m.group(5) if m.group(5) else None
        if len(got["rows"]) < THREAD_ROWS_KEPT:
            got["rows"].append([None if second is None else round(second, 1), kind, tid, bool(m.group(3)), low, top])
        if kind == "new":
            got["new"] += 1
            if m.group(3):
                got["main"] = tid
            if tid not in live:
                live.append(tid)
            if low and top:
                size = "%d" % ((int(top, 16) - int(low, 16)) // 1024)
                got["stacks"][size] = got["stacks"].get(size, 0) + 1
        else:
            got["ended"] += 1
            if tid in live:
                live.remove(tid)
        got["most at once"] = max(got["most at once"], len(live))
    got["running"] = live
    return got


def threads_text(t):
    """The report's lines for the program's threads (--new-threads)."""
    lines = ["", "the program's threads (the start-up's lines, --new-threads): %d began, %d ended, at most %d at "
                 "once, %d still running at the end; the main thread %s; stack sizes %s" % (
                     t["new"], t["ended"], t["most at once"], len(t["running"]), t["main"] or "not marked",
                     ", ".join("%s KB: %d" % (k, v) for k, v in sorted(t["stacks"].items(), key=lambda kv: int(kv[0])))
                     or "none given")]
    for second, kind, tid, main, low, top in t["rows"][:24]:
        lines.append("  %s  %-5s %s%s%s" % ("%7.1f s" % second if second is not None else "      -", kind, tid,
                                           " (the main thread)" if main else "",
                                           "; stack %s to %s" % (low, top) if low else ""))
    if len(t["rows"]) > 24:
        lines.append("  ... %d more lines in the run's report.json" % (len(t["rows"]) - 24))
    return lines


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
        status = stop.get("status")
        # a negative status is a signal's: the runtime's lines at its limit
        # came, then something else ended the process (a kill,
        # once in 13 runs, after the same lines as the others')
        lines.append("stopped: %sstill going at the time limit of %g s (%s)" % (
            lead, stop.get("seconds", 0), "the program ended itself, exit status %s" % status
            if not isinstance(status, int) or status >= 0 else
            "the runtime said so, then the process was ended by signal %d, not by its own exit" % -status))
    elif kind == "stopped by the harness":
        lines.append("stopped: %sby the harness (%s)" % (lead, stop.get("why", "")))
    elif stop.get("by signal"):
        n = stop["by signal"]
        lines.append("stopped: %sthe host ended the program by signal %d%s, exit status %s; no crash line came from "
                     "the start-up" % (lead, n, " (%s)" % FAULT_SIGNALS[n] if n in FAULT_SIGNALS else "",
                                       stop.get("status")))
    else:
        lines.append("stopped: %sthe program ended with exit status %s" % (lead, stop.get("status")))
    for line in (stop.get("host record") or {}).get("lines", []):
        lines.append("  " + line)
    if stop.get("by signal") and not stop.get("host record"):
        state = stop.get("fault record")
        lines.append("  no record of the fault from the host: %s" % (
            "--fault-record was not given" if state is None else state.get("problem") or
            "the host wrote none into the process's folder"))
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
    if settings.get("names_missing"):
        rows = settings["names_missing"]
        lines.append("the link left %d name%s with no definition in this image (a reference to one is address 0: "
                     "code that reads through it, or calls it, faults): %s" % (
                         len(rows), "" if len(rows) == 1 else "s", "; ".join(
                             "%s (referred to by %s)" % (r["name"], ", ".join(r["by"])) if r["by"] else r["name"]
                             for r in rows[:NAMES_MISSING_SHOWN]) + (
                                 "; and %d more" % (len(rows) - NAMES_MISSING_SHOWN)
                                 if len(rows) > NAMES_MISSING_SHOWN else "")))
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
    if summary.get("room"):
        q = summary["room"]
        lines.append("addresses (below 4 GB, read %d times, %g s apart): the largest free piece was %d MB at its lowest, at "
                     "run second %.0f with %d MB held; %d MB at the last read, at %.0f" % (
                         q["reads"], ROOM_EVERY, q["lowest"][2], q["lowest"][0], q["lowest"][1], q["last"][2], q["last"][0]))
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
    lines += names_missing_text(summary.get("stop", {}), settings.get("names_missing"))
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
        late = sorted(p["read second"] - p["run second"] for p in summary["gamepad"] if "read second" in p)
        if late:
            lines.append("  (each run second is the step's own, by the runtime's clock; the harness read these notes "
                         "%.2f s after their steps in the middle, %.2f s at most)" % (late[len(late) // 2], late[-1]))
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
    if summary.get("threads"):
        lines += threads_text(summary["threads"])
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
    if summary.get("scripts"):
        lines += scripts_text(summary["scripts"])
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
    and logs, and the Wine prefix. The kept saves go too."""
    gone = 0
    if not os.path.isdir(out_root):
        return 0
    if os.path.isdir(os.path.join(out_root, SAVES_FOLDER)):
        shutil.rmtree(os.path.join(out_root, SAVES_FOLDER))
        gone += 1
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
    # the script the run reads: port/play's own file, or a copy of it in the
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
        delay or args.script_hold or live_pad or getattr(args, "difficulty", None))) else script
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
                "fault_record": bool(getattr(args, "fault_record", False)),
                "new_threads": bool(getattr(args, "new_threads", False)),
                "difficulty": getattr(args, "difficulty", None) or "normal",
                "retreat": not getattr(args, "no_retreat", False),
                "fight": not getattr(args, "no_fight", False),
                "pad": args.pad, "pad_library": pad_note, "answer_view": bool(args.answer_view),
                "look_by": getattr(args, "look_by", None) if args.answer_view else None,
                "skip_scenes": bool(getattr(args, "skip_scenes", False)),
                "answer_device": {"object": args.device_object, "group": args.device_group,
                                  "flag": args.device_flag, "near": args.device_near} if args.answer_device else None,
                "answer_follow": {"object": args.follow_object, "near": args.follow_near,
                                  "press": bool(args.follow_press), "buttons": args.follow_buttons,
                                  "every": args.follow_press_every}
                if getattr(args, "answer_follow", False) else None,
                "answer_volume": {"index": args.answer_volume, "player": args.volume_player,
                                  "global": args.volume_global, "wait": args.volume_wait,
                                  "next": bool(args.volume_next)}
                if getattr(args, "answer_volume", None) is not None else None,
                "scripts": {"every": args.scripts, "bodies": bool(args.script_bodies)}
                if getattr(args, "scripts", 0) else None,
                "answer_level": {"tests": list(args.level_tests), "cell": args.level_cell,
                                 "fine": getattr(args, "level_fine", LEVEL_FINE_CELL),
                                 "way": ", ".join(os.path.basename(w) for w in args.level_way)
                                 if getattr(args, "level_way", None) else None}
                if getattr(args, "answer_level", False) else None,
                "saves_from": getattr(args, "saves_from", None), "keep_saves": getattr(args, "keep_saves", None),
                "save_at": list(getattr(args, "save_at", None) or ()),
                "plan_ways": bool(getattr(args, "plan_ways", None)),
                "answer_revert": {"back": REVERT_BACK, "most": REVERT_MOST} if getattr(args, "answer_revert", False)
                else None}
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
        if args.scripts:
            print("script threads: read every %g s with port/link.py's reader%s" % (
                args.scripts, ", with every script's body" if args.script_bodies else ""))
        if then:
            print("second script: %s" % then_text(settings["then"], delay)[len("; then "):])
        if live_pad:
            print("gamepad: the harness plays it through port/runtime's stand-in library (%s), from %s" % (
                pad_note, "the script copy" if script else "no script") +
                  ("; then the view answer from the camera" if args.answer_view else ""))
        if follow:
            print("gamepad: port/runtime's script reader follows the run's copy (%s=1); the harness adds %s to it "
                  "as the run goes" % (FOLLOW_SETTING, ("the view answer's steps" + (
                      " (the look tests by %s)" % ("the level's counts" if getattr(args, "look_by", None) == "counts"
                                                   else "the camera")) + (
                      " and the device answer's (object %d, group %d, flag %d)" % (
                          args.device_object, args.device_group, args.device_flag) if args.answer_device else "") + (
                      ", then the follow answer's (object %d, near %g%s)" % (
                          args.follow_object, args.follow_near, (", the action button" if args.follow_buttons ==
                                                                 ["x-button"] else ", the buttons %s in turn" %
                                                                 " ".join(args.follow_buttons))
                          if args.follow_press else "")
                      if getattr(args, "answer_follow", False) else "") + (
                      ", then the volume answer's (trigger volume %d, %s)" % (
                          args.answer_volume, "at once" if args.volume_global < 0 else
                          "once global %d changes, %g s at most" % (args.volume_global, args.volume_wait)) + (
                          "; after a lift, the nearest volume on the new floor" if args.volume_next else "") + (
                          "; then, in another level, the level answer's (its waits on a trigger volume, read "
                          "from its script threads%s)" % (
                              ("; the ways, holds, stand places and avoided places of the way file %s first" %
                               ", ".join(os.path.basename(w) for w in args.level_way)
                               if getattr(args, "level_way", None) else "") + (
                              "; a search for a way round over cells %g wide%s; a wait on the level's structure "
                              "index answered from its table of structure changes" % (
                                  args.level_cell, ", a finer one (%g) near a box on another floor" %
                                  args.level_fine if getattr(args, "level_fine", 0) else "")
                              if args.level_cell else "; no search for a way round"))
                          if getattr(args, "answer_level", False) else "")
                      if getattr(args, "answer_volume", None) is not None else "") + (
                      "; after a revert in the tests' level, the look tests again" if
                      getattr(args, "answer_revert", False) else ""))
                                       if args.answer_view else
                                       "the second script a round at a time" if then else "nothing"))
        if settings["fault_record"]:
            print("fault record: on (the host's record of an end by a signal, with none of the process's memory "
                  "in it, read into the report and deleted)")
        print("settings: %s" % json.dumps(settings, sort_keys=True))
        return None

    if os.path.isdir(run_dir):
        for sub in ("frames", "root", "live", "work"):
            if os.path.isdir(os.path.join(run_dir, sub)):
                shutil.rmtree(os.path.join(run_dir, sub))
    for d in (root, live, work):
        os.makedirs(d)
    for ask in (SAVE_ASK, PLAN_ASK):
        if os.path.exists(os.path.join(run_dir, ask)):
            os.unlink(os.path.join(run_dir, ask))
    if getattr(args, "saves_from", None):
        settings["saves_files"] = copy_saves(saves_folder(args.out, args.saves_from), root)
    if side:
        make_side(side, args.data, args.xbe)
        link = os.path.join(side, os.path.basename(args.xbe))
        HIDDEN.extend([wine_path(link), wine_path(link).replace("/", "\\"), link])
    for old in ("stdout.txt", "stderr.txt", "files.tsv", "progress.tsv", "link.out", "gamepad-script.txt",
                "watch.tsv", "answer.tsv", "device.tsv", "follow.tsv", "volume.tsv", "scripts.tsv", "samples.tsv",
                "script-bodies.txt", "scripts-live.tsv", "level.tsv", "level-live.tsv", "room.tsv"):
        if os.path.exists(os.path.join(run_dir, old)):
            os.unlink(os.path.join(run_dir, old))
    if run_script != script:
        delayed_script(script, delay, run_script, args.script_hold, None if follow else then,
                       getattr(args, "difficulty", None))
        if then and not follow:
            settings["then"]["later_line"] = then["later_line"]
    # 1. the image
    if not ready:
        status = build_image(args, tag, os.path.join(run_dir, "link.out"))
        if status != 0 or not os.path.isfile(image):
            refusal = link_refusal(os.path.join(run_dir, "link.out"))
            flag = refusal_flag(refusal)
            allowed = args.allow_missing if flag == MISSING_FLAG else args.allow_left_out
            missing = [m for m in link_missing_lines(os.path.join(run_dir, "link.out"))
                       if m[0] == "image-%s.exe" % library]
            raise SystemExit("run.py: the link made no %s image (exit %s; %s)%s%s" % (
                library, status, os.path.relpath(os.path.join(run_dir, "link.out"), ROOT),
                ": %s; with %s the harness has it link the image without them, for a scratch run only" % (
                    refusal, flag) if refusal and not allowed else "",
                "; this image lacks %d name%s: %s" % (len(missing), "" if len(missing) == 1 else "s",
                                                     ", ".join("%s (%s)" % (n, g) for _, n, g in missing[:12]))
                if missing else ""))
        settings["image_note"] = "built for this run"
        settings["link_line"] = link_summary(os.path.join(run_dir, "link.out"), library)
    settings["image_bytes"] = os.path.getsize(image)
    settings["left_out"] = [{"file": f, "why": w} for f, w in image_left_out(image)]
    settings["names_missing"] = image_names_missing(image, library)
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
    link_module = None
    if args.scripts:
        link_module = load_link(args.link)
        if link_module is None:
            raise SystemExit("run.py: --scripts reads the script threads with port/link.py's own reader "
                             "(WindowsSampler), and %s has none" % os.path.relpath(args.link, ROOT))
    before = data_state(args.data) if args.data else None
    xbe_before = file_state(args.xbe) if args.xbe else None
    # the title screen and the menus are the first script's presses'
    # business: a second script's, and the presses the harness adds to the
    # pad as it goes (the answers' lines, after the first script's), are
    # not counted there
    first_lines = None

    def menu_press(p):
        return (not then or p[2] < then["first_line"]) and (first_lines is None or p[2] <= first_lines)

    while True:
        keeper = play.FrameKeeper(frame_file or os.path.join(live, "frame.bmp"), os.path.join(run_dir, "frames"),
                                  args.frames, args.every, args.at, args.png)
        watcher = Watcher(image, map_file, args.watch, args.watch_every) \
            if args.watch or live_pad or args.scripts else None
        scripts = ScriptReader(link_module, map_file, args.scripts, args.script_bodies,
                               os.path.join(run_dir, "scripts-live.tsv"),
                               os.path.join(run_dir, PLACES_REQUEST) if getattr(args, "script_places", False)
                               else None) if args.scripts else None
        if scripts is not None:
            scripts.environment(env)
        reader = ErrorReader(os.path.join(run_dir, "stderr.txt"))
        fault = FaultRecord(run_dir) if args.fault_record else None
        room = RoomLog(os.path.join(run_dir, "room.tsv"))
        pad, answer = None, None
        if live_pad or follow:
            copy_steps = play.read_script(run_script)[0] if run_script else []
        if live_pad:
            pad = LivePad(layout, pad_events(copy_steps), reader.lines)
            first_lines = ANSWER_LINE
        elif follow:
            then_raws = []
            if then:
                with open(then["path"]) as f:
                    then_raws = [raw.rstrip("\n") for raw in f]
            pad = FollowPad(run_script, reader.lines, pad_events(copy_steps), then, then_raws,
                            limit=args.seconds)
            first_lines = pad.count
        if pad:
            if args.answer_view:
                names = [sp[0] for sp in watcher.specs]
                camera = tuple(names.index(n) for n in WATCH_ALIASES["camera"])
                device = None
                if args.answer_device:
                    cols = dict((role, names.index(spec)) for role, spec in device_specs(
                        args.device_object, args.device_group, args.device_flag).items())
                    cols["point"], cols["direction"] = camera
                    device = DeviceAnswer(cols, args.device_object, args.device_group, args.device_near)
                    device.watcher = watcher
                follower = None
                if args.answer_follow:
                    cols = dict((role, names.index(spec)) for role, spec in follow_specs(args.follow_object).items())
                    cols["point"], cols["direction"] = camera
                    follower = FollowAnswer(cols, args.follow_object, args.follow_near, args.follow_press,
                                            args.follow_buttons, args.follow_press_every)
                walker = None
                if args.answer_volume is not None:
                    cols = dict((role, names.index(spec)) for role, spec in volume_specs(
                        args.answer_volume, args.volume_player, args.volume_global).items())
                    cols["point"], cols["direction"] = camera
                    flag = device_specs(args.device_object, args.device_group, args.device_flag)["flag"]
                    if flag in names:
                        cols["flag"] = names.index(flag)
                    others = dict((k, dict((role, names.index(spec)) for role, spec in specs.items()))
                                  for k, specs in volume_specs_all().items()) if args.volume_next else None
                    walker = VolumeAnswer(cols, args.answer_volume, args.volume_global, args.volume_wait, others)
                leveller = None
                if args.answer_level:
                    cols = {"point": camera[0], "direction": camera[1],
                            "unit centre": names.index(WATCH_ALIASES["player"][0])}
                    leveller = LevelAnswer(cols, scripts, watcher, args.level_tests, args.level_cell,
                                           args.level_fine, getattr(args, "ways", None))
                    leveller.retreat_on = not getattr(args, "no_retreat", False)
                    leveller.fight_on = not getattr(args, "no_fight", False)
                    leveller.look_walk = LEVEL_LOOK_WALK and not getattr(args, "camera_walk", False)
                    leveller.stuck_on = LEVEL_STUCK and not getattr(args, "no_go_back", False)
                    if getattr(args, "plan_ways", None):
                        leveller.planner = WayPlanner(args.plan_ways, map_file, watcher)
                    leveller.save_at = set(getattr(args, "save_at", None) or ())
                    leveller.save_ask = os.path.join(run_dir, SAVE_ASK)
                    leveller.plan_ask = os.path.join(run_dir, PLAN_ASK)
                    leveller.live_to = leveller.live_row(os.path.join(run_dir, "level-live.tsv"))
                    if getattr(args, "keep_saves", None):
                        def keep(vol):
                            kept = "%s-%s" % (args.keep_saves, "asked" if vol is None else vol)
                            return kept, copy_saves(root, saves_folder(args.out, kept))
                        leveller.keep_saves = keep
                # the counts by their watches; the camera alone when the
                # image's map has no such global (a stand-in's)
                counts = tuple(names.index(n) for n in LOOK_COUNTS) if args.look_by == "counts" and not \
                    set(sp[1] for sp in watch_specs(LOOK_COUNTS)[0]) & set(watcher.missing()) else None
                answer = ViewAnswer((script_end(copy_steps) + THEN_GAP * args.answer_pace) if copy_steps else 0.0,
                                    args.answer_pace, camera, device, counts)
                answer.skip = bool(args.skip_scenes) and counts is not None
                if args.answer_revert:
                    answer.revert_cols = tuple(names.index(n) for n in REVERT_SPECS)
                answer.follow = follower
                answer.volume = walker
                answer.level = leveller
                if getattr(args, "saves_from", None):
                    answer.resume = args.ways[0]["level"]
        progress, last_number, harness_stop, title, early, unread, lost_why = [], None, None, None, None, None, None
        title_over = False                  # no title screen can be found any more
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
                    if scripts:
                        if watcher.mem is None:
                            watcher.find(proc.pid)
                        scripts.poll(watcher, now, second)
                    if fault:
                        # the image's process, as the watcher finds it; with
                        # nothing watched, the run's own process once the
                        # start-up has spoken
                        if watcher and watcher.mem is None:
                            watcher.find(proc.pid)
                        fault.poll(watcher.pid if watcher else proc.pid if reader.started else None, now)
                    if watcher:
                        room.poll(watcher.pid, second)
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
                            if title is None and args.data and not title_over:
                                down = second_down(presses(reader.lines, reader.started or launched)[:2])
                                title = title_frame(progress, down)
                                # (with a frame drawn after the second press no later one can be the title's: a run from
                                # a kept save shows no pause there, and went over all its lines with every frame)
                                title_over = down is not None and second > down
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
                if scripts is not None:
                    scripts.finish(watcher.pid if watcher else None)
                if answer and answer.level and answer.level.planner:
                    answer.level.planner.close()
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
        delayed_script(script, delay, run_script, args.script_hold, None if follow else then,
                       getattr(args, "difficulty", None))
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
        if getattr(args, "saves_from", None):
            copy_saves(saves_folder(args.out, args.saves_from), root)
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
         if menu_press(p)][:2]))) if args.data else None
    began = first_down(reader.lines, reader.started or launched)
    # a run whose own script presses nothing (a driver outside adds the steps to
    # the followed copy) stays out of the table: the pause found may be any
    # map's, and one late time moves every later run's first press
    if title and steps and first_press(steps) is not None:
        note_title_time(titles, name, library, args.graphics, args.trace, title, began, delay)
    # 4. what it reached
    places = Places(map_file)
    record = fault.read(image, places, watcher.base if watcher else None,
                        (args.data, run_dir, os.path.dirname(os.path.abspath(args.xbe)) if args.xbe else None)) \
        if fault else None
    # the notes beside the steps are the lines' comments in the script the
    # run read; the title screen and the menus are the first script's
    # presses' business, so a second script's presses are not counted there
    summary = summarise(run_dir, settings, places, letters,
                        play.read_script(run_script)[0] if run_script != script else steps, status, harness_stop,
                        reader.lines, reader.started, launched, progress, ImageCode(image), record)
    if fault:
        summary["stop"]["fault record"] = fault.where()
    summary["room"] = room.summary()
    note_presses(summary, progress if frame_file else [],
                 [p for p in presses(reader.lines, reader.started or launched) if menu_press(p)], title)
    settings["script_lines"] = first_lines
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
        if answer.device:
            with open(os.path.join(run_dir, "device.tsv"), "w") as f:
                keys = DEVICE_ROW_KEYS
                f.write("\t".join(keys) + "\n")
                for r in answer.device.rows:
                    f.write("\t".join("" if r.get(k) is None else str(r[k]) for k in keys) + "\n")
        if answer.follow:
            with open(os.path.join(run_dir, "follow.tsv"), "w") as f:
                keys = FOLLOW_ROW_KEYS
                f.write("\t".join(keys) + "\n")
                for r in answer.follow.rows:
                    f.write("\t".join("" if r.get(k) is None else str(r[k]) for k in keys) + "\n")
        if answer.volume:
            with open(os.path.join(run_dir, "volume.tsv"), "w") as f:
                keys = VOLUME_ROW_KEYS
                f.write("\t".join(keys) + "\n")
                for r in answer.volume.rows:
                    f.write("\t".join("" if r.get(k) is None else str(r[k]) for k in keys) + "\n")
        if answer.level:
            with open(os.path.join(run_dir, "level.tsv"), "w") as f:
                keys = VOLUME_ROW_KEYS
                f.write("\t".join(keys) + "\n")
                for r in answer.level.rows:
                    f.write("\t".join("" if r.get(k) is None else str(r[k]) for k in keys) + "\n")
    if watcher and args.watch:
        write_watch_table(os.path.join(run_dir, "watch.tsv"), watcher.specs, watcher.samples)
        summary["watch"] = watch_summary([sp[0] for sp in watcher.specs], watcher.samples,
                                         pad_spans(summary.get("gamepad") or [], run_script if then else None),
                                         watcher.unread,
                                         watcher.where())
        summary["watch"]["missing"] = watcher.missing()
        summary["watch"]["problem"] = watcher.problem
    if scripts:
        summary["scripts"] = scripts.write(run_dir)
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
                                          report["settings"]["seconds"], old.get("why"), ImageCode(image),
                                          old.get("host record"))
    if "fault record" in old:
        report["summary"]["stop"]["fault record"] = old["fault record"]
    # the title screen and the presses, read again from the frame notes
    progress = read_progress(run_dir)
    if progress:
        first_line = (report["settings"].get("then") or {}).get("first_line")
        lines = report["settings"].get("script_lines")
        pressed = [p for p in presses_of_steps(report["summary"].get("gamepad") or [])
                   if (not first_line or p[2] < first_line) and (not lines or p[2] <= lines)]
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
    ap.add_argument("--answer-device", action="store_true",
                    help="with --answer-view and --pad follow: once the walk brings the camera within %g of the "
                         "level's cutscene flag (--device-near), walk to the front of the tutorial's control (the "
                         "place test passes on the way), turn the view onto it and press the action button until "
                         "its device group reads 1.0; the flag, the control and the group are watched" % DEVICE_NEAR)
    ap.add_argument("--device-object", type=int, default=DEVICE_OBJECT, metavar="INDEX",
                    help="with --answer-device: the control's object index (default %d, port/play's reading of the "
                         "second campaign level)" % DEVICE_OBJECT)
    ap.add_argument("--device-group", type=int, default=DEVICE_GROUP, metavar="INDEX",
                    help="with --answer-device: the device group the test waits for (default %d)" % DEVICE_GROUP)
    ap.add_argument("--device-flag", type=int, default=DEVICE_FLAG, metavar="INDEX",
                    help="with --answer-device: the cutscene flag of the place test (default %d)" % DEVICE_FLAG)
    ap.add_argument("--answer-pace", type=float, default=1.0, help=argparse.SUPPRESS)
    ap.add_argument("--device-near", type=float, default=DEVICE_NEAR, metavar="DISTANCE",
                    help="with --answer-device: the spiral hands over to the device answer once the camera is this "
                         "near the flag, flat (default %g: the flag is about 5.4 from the player's start, so the "
                         "device answer takes over as the walk begins; 2 leaves the spiral to come near first)"
                         % DEVICE_NEAR)
    ap.add_argument("--answer-follow", action="store_true",
                    help="with --answer-device: once the device group is set, walk the player after the level's "
                         "guide whenever it is farther than %g (flat), and turn the view onto it when near; the "
                         "guide's place is watched" % FOLLOW_NEAR)
    ap.add_argument("--follow-object", type=int, default=FOLLOW_OBJECT, metavar="INDEX",
                    help="with --answer-follow: the guide's object index (default %d, port/play's reading of the "
                         "second campaign level)" % FOLLOW_OBJECT)
    ap.add_argument("--follow-near", type=float, default=FOLLOW_NEAR, metavar="DISTANCE",
                    help="with --answer-follow: near enough to the guide (flat; default %g); the player walks "
                         "again once it is %g farther" % (FOLLOW_NEAR, FOLLOW_FAR - FOLLOW_NEAR))
    ap.add_argument("--follow-press", action="store_true",
                    help="with --answer-follow: press the action button (or the buttons of --follow-buttons, in "
                         "turn) every %g s while near the followed object and facing it" % FOLLOW_PRESS_EVERY)
    ap.add_argument("--follow-buttons", default="x-button", metavar="NAMES",
                    help="with --follow-press: the buttons pressed in turn, a comma list of port/runtime's script "
                         "names (default x-button, the action button; any of %s)" % ", ".join(FOLLOW_BUTTONS))
    ap.add_argument("--follow-press-every", type=float, default=FOLLOW_PRESS_EVERY, metavar="SECONDS",
                    help="with --follow-press: seconds between two presses (default %g)" % FOLLOW_PRESS_EVERY)
    ap.add_argument("--answer-volume", type=int, nargs="?", const=VOLUME_INDEX, default=None, metavar="INDEX",
                    help="with --answer-device: once the device group is set and the level's next wait begins "
                         "(--volume-global), walk the player back along its own path into trigger volume INDEX "
                         "(default %d, port/play's reading of the second campaign level) and stand there; the "
                         "volume's box and the player's unit are watched" % VOLUME_INDEX)
    ap.add_argument("--volume-player", type=int, default=VOLUME_PLAYER, metavar="INDEX",
                    help="with --answer-volume: the player's unit's object index (default %d), whose centre the "
                         "game tests against the volume" % VOLUME_PLAYER)
    ap.add_argument("--volume-global", type=int, default=VOLUME_GLOBAL, metavar="INDEX",
                    help="with --answer-volume: the script global whose change after the device test begins the "
                         "walk (default %d, the hint countdown that begins as the level's next wait "
                         "began); -1 begins it at once" % VOLUME_GLOBAL)
    ap.add_argument("--volume-wait", type=float, default=VOLUME_WAIT_MOST, metavar="SECONDS",
                    help="with --answer-volume: the walk begins this long after the device test at most, the "
                         "global changed or not (default %g)" % VOLUME_WAIT_MOST)
    ap.add_argument("--volume-next", action="store_true",
                    help="with --answer-volume: once the level has carried the player up out of the volume's box "
                         "and the lift has stopped, walk into the nearest other volume whose box spans the player's "
                         "height (the first %d volumes are watched)" % VOLUME_MOST)
    ap.add_argument("--answer-level", action="store_true",
                    help="with --answer-volume and --scripts: once the volume answer has seen another level, answer "
                         "that level's waits on a trigger volume, read from its script threads (a thread whose "
                         "innermost expression calls a volume test, --level-tests, on a constant volume): once the "
                         "player's own view is given, walk straight into the volume and stand there until no "
                         "thread tests it; then the next such wait. Every wait read is listed in the report; the "
                         "first player's unit is watched")
    ap.add_argument("--level-tests", default=",".join(str(t) for t in LEVEL_VOLUME_TESTS), metavar="INDEXES",
                    help="with --answer-level: the script functions (a comma list of indexes) that test objects in "
                         "a trigger volume, the volume their first argument (default %s: one object, any of a list, "
                         "every one of a list)" %
                         ",".join(str(t) for t in LEVEL_VOLUME_TESTS))
    ap.add_argument("--level-cell", type=float, default=LEVEL_CELL, metavar="SIZE",
                    help="with --answer-level: once the straight walk to a waited volume gains nothing, a search "
                         "for a way round over a flat grid of cells this wide, each step a push of the move stick "
                         "toward the next cell (default %g; 0: no search, the steps aside only)" % LEVEL_CELL)
    ap.add_argument("--level-fine", type=float, default=LEVEL_FINE_CELL, metavar="SIZE",
                    help="with --answer-level: for a waited volume whose box is on another floor, once the search "
                         "has brought the player near it, a finer search over cells this wide and floors %g high "
                         "within %g of the box, the cells beside the highest places tried first (default %g; 0: "
                         "none)" % (LEVEL_FINE_FLOOR, LEVEL_FINE_REACH, LEVEL_FINE_CELL))
    ap.add_argument("--level-way", metavar="FILE", action="append", default=[],
                    help="with --answer-level: a way kept from earlier runs, as places in the player's start frame "
                         "(x forward, y left, z up from the start's centre): lines 'level N', 'start X Y Z DEGREES', "
                         "'way V X Y Z ...', 'hold V global G is|not N ... [most SECONDS]', 'avoid V X Y R'; a "
                         "wait on volume V is walked along its way (joined at the place nearest the player), held "
                         "until its globals read so, and searched round its avoided places; where a way fails the "
                         "straight walk and the search go on (%s is the one for the level after the second); "
                         "given more than once, a file for each level. The README's table has every kind of line" % LEVEL_WAY_FILE)
    ap.add_argument("--plan-ways", nargs="?", const=PLAN_SOURCE, metavar="FILE",
                    help="with --answer-level: where the way file has no way near, or its way failed, a way planned "
                         "over the level's collision mesh (plan.py, with the Mesh and Ways classes of "
                         "port/online/menu_fight.py, or of FILE); in a stand for a squad's end, to its units too")
    ap.add_argument("--save-at", default="", metavar="VOLUMES",
                    help="with --answer-level: the game's own save (the pause screen's save and quit, then the menus "
                         "back to it) before the wait of each of these trigger volumes is gone for, a comma list; a "
                         "file named %s in the run's folder asks for one at once" % SAVE_ASK)
    ap.add_argument("--keep-saves", metavar="NAME",
                    help="a copy of the player's profile at each such save, build/winplay/saves/NAME-VOLUME "
                         "(NAME-asked for one asked for); --clean deletes them")
    ap.add_argument("--saves-from", metavar="NAME-VOLUME",
                    help="begin from a copy of these kept saves: the script defaults to "
                         "port/winplay/starts/resume.txt, and the level answer begins as soon as the level of "
                         "--level-way is there")
    ap.add_argument("--answer-revert", action="store_true",
                    help="with --answer-view and --look-by counts: after a revert in the level of the look tests "
                         "(the game time back %d ticks or more, the level's trigger volume count the same, once a "
                         "look test has passed there), let the sticks go and answer the look tests again from the "
                         "first, the device, follow and volume answers begun again; the game time and the volume "
                         "count are watched" % REVERT_BACK)
    ap.add_argument("--skip-scenes", action="store_true",
                    help="with --answer-view and --look-by counts: press the A button for one of the game's reads "
                         "every %g s until a look tap has moved the player's own view or a test has passed (a "
                         "scene the game lets the player skip ends at it)" % SKIP_EVERY)
    ap.add_argument("--look-by", choices=("counts", "camera"), default=None,
                    help="with --answer-view: judge the look tests by the level's own counts (globals 17 and 18, "
                         "watched; four tests, up, down, up, down, each answered by taps of a few of the game's "
                         "reads; the default with --pad follow) or by the camera alone (an older form; the "
                         "default with --pad live)")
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
    ap.add_argument("--allow-missing", action="store_true",
                    help="have the link make the image even when it lacks names (link.py's %s, passed on when the "
                         "link knows it): an image for a scratch run only, which faults where "
                         "it reads such a name" % MISSING_FLAG)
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
    ap.add_argument("--scripts", type=float, nargs="?", const=SCRIPTS_EVERY, default=0.0, metavar="SECONDS",
                    help="read the game's script threads from the run's Wine process every SECONDS (default %g) "
                         "with port/link.py's own reader: each thread's script, its sleep and what its innermost "
                         "frame evaluates (what a waiting script tests each tick); scripts.tsv and samples.tsv as "
                         "link.py writes them, and the report says which scripts ran when and what each thread "
                         "did at the last read. The process is never stopped" % SCRIPTS_EVERY)
    ap.add_argument("--script-bodies", action="store_true",
                    help="with --scripts: read every script's body too, once a level (script-bodies.txt, as "
                         "link.py's --script-body writes it: calls by their evaluators and indexes, globals by "
                         "index, constants by type and value)")
    ap.add_argument("--wine-debug", default="-all", help="Wine's debug channels (WINEDEBUG; default -all)")
    ap.add_argument("--fault-record", action="store_true",
                    help="let the host write its own record of a fault that ends the image's process by a signal "
                         "(no crash line of the start-up comes for such an end): the record holds each thread's "
                         "registers and the mapped ranges and files and none of the process's memory (the host is "
                         "told to leave all of it out first), it is written only while the process's folder is "
                         "inside the run's, and it is read into the report and deleted after the run")
    ap.add_argument("--no-retreat", action="store_true",
                    help="with --answer-level: no retreat when the player's shield runs low (the unit's vitality "
                         "and the units near it are read all the same)")
    ap.add_argument("--camera-walk", action="store_true",
                    help="with --answer-level: the walk steered by the camera's direction, each push judged two pictures "
                         "after its end, and not by the look's own record")
    ap.add_argument("--no-go-back", action="store_true",
                    help="with --answer-level: a unit that is stuck, or dropped where no way leads, is left there (the "
                         "level's own checkpoint is gone back to otherwise)")
    ap.add_argument("--no-fight", action="store_true",
                    help="with --answer-level: no fight (the view turned at the nearest enemy near the player and "
                         "the trigger held); without it the answer only walks and retreats")
    ap.add_argument("--difficulty", choices=DIFFICULTIES,
                    help="the campaign's difficulty: taps of the direction pad before the script's press on the "
                         "difficulty screen (the line whose comment names it), added to the run's script copy; "
                         "normal adds nothing")
    ap.add_argument("--script-places", action="store_true",
                    help="with --scripts: each read of the script threads also asks the Windows start-up for every "
                         "thread's place (link.py's WindowsPlaceRequests through a request file "
                         "in the run folder), so samples.tsv has a row a thread")
    ap.add_argument("--new-threads", action="store_true",
                    help="have the Windows start-up write a line for each thread of the program as it begins and "
                         "ends (%s=1, its id and stack range): the report counts them apart "
                         "from the layers' other lines" % NEW_THREADS_SETTING)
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
    for kept in (args.keep_saves, args.saves_from):
        if kept is not None and not re.match(r"^[\w.-]+$", kept):
            raise SystemExit("run.py: --keep-saves and --saves-from take a name of letters, digits, '.', '_' and '-'")
    if args.saves_from:
        if not args.level_way:
            raise SystemExit("run.py: --saves-from needs --answer-level with --level-way (the way file's level and "
                             "start line tell the level answer where it is)")
        if not args.dry_run and not args.report_only and not any(
                os.path.isdir(os.path.join(saves_folder(args.out, args.saves_from), d)) for d in SAVES_DRIVES):
            raise SystemExit("run.py: --saves-from %s: no such kept saves (--keep-saves makes them)" % args.saves_from)
        if not args.script:
            args.script = RESUME_SCRIPT
    script = timed_script(play, play.find_script(args.script))
    steps, problems = play.read_script(script) if script else ([], [])
    if problems:
        raise SystemExit("run.py: %s: %s" % (os.path.relpath(script, ROOT), "; ".join(
            "line %d: %s" % p for p in problems)))
    if getattr(args, "difficulty", None):
        if not script:
            raise SystemExit("run.py: --difficulty needs a --script (its press on the difficulty screen)")
        with open(script) as f:
            try:
                difficulty_lines(f.read().split("\n"), args.difficulty)
            except ValueError as e:
                raise SystemExit("run.py: --difficulty: %s" % e)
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
    if args.answer_device and not args.answer_view:
        raise SystemExit("run.py: --answer-device needs --answer-view (the device test comes after the look tests "
                         "and the walk)")
    if args.skip_scenes and not args.answer_view:
        raise SystemExit("run.py: --skip-scenes needs --answer-view (its presses stop once a look tap moves the view)")
    if args.follow_press and not args.answer_follow:
        raise SystemExit("run.py: --follow-press needs --answer-follow")
    args.follow_buttons = [b.strip() for b in args.follow_buttons.split(",") if b.strip()]
    bad = [b for b in args.follow_buttons if b not in FOLLOW_BUTTONS]
    if bad or not args.follow_buttons:
        raise SystemExit("run.py: --follow-buttons names buttons of: %s (not %s)" % (", ".join(FOLLOW_BUTTONS),
                                                                                   ", ".join(bad) or "none"))
    if not 2.0 <= args.follow_press_every <= 600.0:
        raise SystemExit("run.py: --follow-press-every is 2 to 600 seconds")
    if args.answer_follow and not args.answer_device:
        raise SystemExit("run.py: --answer-follow needs --answer-device (the follow begins once the device test is "
                         "answered)")
    if args.answer_volume is not None:
        if not args.answer_device:
            raise SystemExit("run.py: --answer-volume needs --answer-device (the walk begins once the device test is "
                             "answered)")
        if args.answer_follow:
            raise SystemExit("run.py: --answer-volume and --answer-follow both take over after the device test: "
                             "name one")
        if not 0 <= args.answer_volume < 0x10000 or not 0 <= args.volume_player < 0x10000:
            raise SystemExit("run.py: --answer-volume and --volume-player are indices from 0")
        if not -1 <= args.volume_global < 0x1000:
            raise SystemExit("run.py: --volume-global is a script global's index from 0, or -1")
        if not 0.0 <= args.volume_wait <= 7200.0:
            raise SystemExit("run.py: --volume-wait is 0 to 7200 seconds")
    elif args.volume_next:
        raise SystemExit("run.py: --volume-next needs --answer-volume")
    if args.answer_view:
        if args.pad not in ("follow", "live"):
            raise SystemExit("run.py: --answer-view needs --pad follow or --pad live (the harness chooses the presses "
                             "as the run goes)")
        if args.then:
            raise SystemExit("run.py: --answer-view takes the second script's place: no --then with it")
        if "camera" not in args.watch:
            args.watch = list(args.watch) + ["camera"]
        if args.look_by is None:
            args.look_by = "counts" if args.pad == "follow" else "camera"
        if args.look_by == "counts":
            if args.pad != "follow":
                raise SystemExit("run.py: --look-by counts needs --pad follow (its taps are timed in the game's "
                                 "reads); --look-by camera with --pad live")
            for spec in LOOK_COUNTS:
                if spec not in args.watch:
                    args.watch = list(args.watch) + [spec]
        elif args.skip_scenes:
            raise SystemExit("run.py: --skip-scenes needs --look-by counts (its presses stop once a tap moves the "
                             "view)")
        if args.answer_device:
            if args.pad != "follow":
                raise SystemExit("run.py: --answer-device needs --pad follow (its pushes are timed in the game's "
                                 "reads, which the runtime's script reader counts)")
            if not (0 <= args.device_object < 0x10000 and 0 <= args.device_group < 0x10000 and
                    0 <= args.device_flag < 0x10000):
                raise SystemExit("run.py: --device-object, --device-group and --device-flag are indices from 0")
            if not 0.5 <= args.device_near <= 50.0:
                raise SystemExit("run.py: --device-near is a distance from 0.5 to 50")
            for spec in device_specs(args.device_object, args.device_group, args.device_flag).values():
                if spec not in args.watch:
                    args.watch = list(args.watch) + [spec]
        if args.answer_follow:
            if not 0 <= args.follow_object < 0x10000:
                raise SystemExit("run.py: --follow-object is an index from 0")
            if not 0.5 <= args.follow_near <= 20.0:
                raise SystemExit("run.py: --follow-near is a distance from 0.5 to 20")
            for spec in follow_specs(args.follow_object).values():
                if spec not in args.watch:
                    args.watch = list(args.watch) + [spec]
        if args.answer_volume is not None:
            more = [spec for specs in volume_specs_all().values() for spec in specs.values()] \
                if args.volume_next else []
            for spec in list(volume_specs(args.answer_volume, args.volume_player, args.volume_global).values()) + more:
                if spec not in args.watch:
                    args.watch = list(args.watch) + [spec]
        if args.answer_revert:
            if args.look_by != "counts":
                raise SystemExit("run.py: --answer-revert needs --look-by counts (the look tests are known passed by "
                                 "the level's counts)")
            for spec in REVERT_SPECS:
                if spec not in args.watch:
                    args.watch = list(args.watch) + [spec]
        if args.answer_level:
            if args.answer_volume is None or not args.scripts:
                raise SystemExit("run.py: --answer-level needs --answer-volume (it takes over once that answer has "
                                 "seen another level) and --scripts (it reads the level's waits from the script "
                                 "threads)")
            for spec in list(WATCH_ALIASES["player"]) + structure_specs():
                if spec not in args.watch:
                    args.watch = list(args.watch) + [spec]
        if args.watch_every == WATCH_EVERY:
            args.watch_every = ANSWER_WATCH_EVERY
        if not (args.frames or args.every or args.at):
            # the frame notes give the answer the game's pace
            args.every = ANSWER_FRAME_EVERY
    try:
        args.level_tests = tuple(int(t, 0) for t in args.level_tests.split(",") if t.strip())
        if not args.level_tests or not all(0 <= t < 0x1000 for t in args.level_tests):
            raise ValueError
    except ValueError:
        raise SystemExit("run.py: --level-tests is a comma list of script function indexes (0 to 4095)")
    if args.answer_level and not args.answer_view:
        raise SystemExit("run.py: --answer-level needs --answer-view, --answer-device and --answer-volume")
    if args.level_cell != 0 and not 0.25 <= args.level_cell <= 8:
        raise SystemExit("run.py: --level-cell is 0 (no search) or a cell's width from 0.25 to 8")
    if args.level_fine != 0 and not 0.2 <= args.level_fine <= 2:
        raise SystemExit("run.py: --level-fine is 0 (no finer search) or a cell's width from 0.2 to 2")
    args.ways = None
    if args.level_way:
        if not args.answer_level:
            raise SystemExit("run.py: --level-way needs --answer-level")
        try:
            args.ways = [read_ways(w) for w in args.level_way]
        except OSError as e:
            raise SystemExit("run.py: --level-way: the way file cannot be read (%s)" % e.strerror)
        except ValueError as e:
            raise SystemExit("run.py: --level-way: %s" % e)
        levels = [w["level"] for w in args.ways]
        if len(levels) > 1 and (None in levels or len(set(levels)) < len(levels)):
            raise SystemExit("run.py: --level-way: of more than one way file each needs a level line, no two the same")
        if args.saves_from and (args.ways[0]["level"] is None or args.ways[0]["start"] is None):
            raise SystemExit("run.py: --saves-from: the way file has no level or no start line")
    if args.plan_ways:
        if not args.answer_level:
            raise SystemExit("run.py: --plan-ways needs --answer-level")
        args.plan_ways = os.path.abspath(args.plan_ways)
        if not os.path.isfile(args.plan_ways):
            raise SystemExit("run.py: --plan-ways: no file %s (it holds the Mesh and Ways classes)" %
                             os.path.relpath(args.plan_ways, ROOT))
    try:
        args.save_at = [int(v) for v in args.save_at.split(",") if v.strip()]
    except ValueError:
        raise SystemExit("run.py: --save-at is a comma list of trigger volumes")
    if (args.save_at or args.keep_saves) and not args.answer_level:
        raise SystemExit("run.py: --save-at and --keep-saves need --answer-level")
    if args.answer_revert and not args.answer_view:
        raise SystemExit("run.py: --answer-revert needs --answer-view (it begins the view answer's look tests again)")
    if args.script_bodies and not args.scripts:
        raise SystemExit("run.py: --script-bodies needs --scripts")
    if args.scripts and not 0.2 <= args.scripts < 1e6:
        raise SystemExit("run.py: --scripts is 0.2 seconds or more")
    if args.pad_library and args.pad != "live":
        raise SystemExit("run.py: --pad-library needs --pad live")
    if args.watch:
        _, bad = watch_specs(args.watch)
        if bad:
            raise SystemExit("run.py: --watch %s: a spec is NAME[+OFFSET|->OFFSET|@OFFSET|#OFFSET|%%OFFSET|!OFFSET...]"
                             "[:KIND] (KIND: %s) or one of: %s"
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
