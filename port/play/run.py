#!/usr/bin/env python3
"""port/play/run.py: play the native port from start-up toward the first level.

Builds the port with port/link.py (with --reuse, so an object
whose command has not changed is kept), runs it on the user's own copy of
the game's data with one of port/play's gamepad scripts, keeps the frames
asked for while the run goes, and writes a short run report under
build/play/NAME/: the frames and seconds reached, the gamepad's steps, the
files the game opened (game path and result) and where the run stopped
(function, offset, call chain and source file).

    python3 port/play/run.py --script campaign --seconds 600 --every 10 --name first
    python3 port/play/run.py --script campaign --xbe FILE --name first
                          # with the player's executable: past the physics start-up (never named)
    python3 port/play/run.py --script tutorial --xbe FILE --drive --name walk
                          # port/play/drive.py beside the run, playing the levels it knows
    python3 port/play/run.py --no-data --seconds 20           # start-up and frame loop only
    python3 port/play/run.py --script campaign --dry-run      # the command and settings, no run
    python3 port/play/run.py --clean                          # delete every kept frame and scratch root
    python3 port/play/run.py --script system-link-host --online-loopback 47300,47400 --name host &
    python3 port/play/run.py --script system-link-join --online-loopback 47400,47300 --name join
                                                              # two copies on one machine: a system link game

Everything it writes goes under build/ (git ignores it). The data folder is
only read: the run's d: drive points at it (HALO2_PORT_DRIVE_D), and the
writable drives go to a fresh scratch folder, build/play/NAME/root
(HALO2_PORT_ROOT, link.py's --port-root), which link.py empties after the
run. The report never names a map file: each one is called map A, map B
and so on, in the order runs first opened them; the letters' key stays in
build/play/map-letters.tsv, outside the repository. Python 3, standard
library only, run from the worktree root (or anywhere: paths are taken
from this file's place).
"""

import argparse
import glob
import json
import os
import re
import shlex
import shutil
import signal
import socket
import struct
import subprocess
import sys
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SCRIPTS = os.path.join(HERE, "scripts")
PLAY_OUT = os.path.join(ROOT, "build", "play")
LINK = os.path.join(ROOT, "port", "link.py")

# the game's button names (its text parser's list), as the runtime's
# scripted gamepad reads them (port/runtime/README.md, "A scripted gamepad")
BUTTONS = ["a-button", "b-button", "x-button", "y-button", "black-button", "white-button",
           "left-trigger", "right-trigger", "dpad-up", "dpad-down", "dpad-left", "dpad-right",
           "start-button", "back-button", "left-thumb", "right-thumb"]
ACTIONS = ("press", "down", "up", "tap", "stick", "focus", "release", "unplug", "plug", "mark", "drop")
# the gamepads a script may name (pad N before the action)
PADS = 4

# the run settings every play run starts from: the Vulkan backend and the
# port's own C files at -O3 make the menus about four times faster than the
# software pixel stage at -O1 (port/link/README.md, "What the link needs
# next", item 3)
DEFAULT_GRAPHICS = "vulkan"
DEFAULT_PORT_OPT = "3"


# ---------------------------------------------------------------- scripts

def read_amount(word):
    """A time or a hold as the runtime reads it (gamepad_script.c): seconds,
    or the game's reads of the gamepad with an 'r' after a whole number, or
    the game's ticks with a 't'. Returns (value,
    clock), clock "seconds", "reads" or "ticks"; ValueError if none."""
    if len(word) >= 2 and word[-1] in "rt":
        if not word[:-1].isdigit():
            raise ValueError(word)
        return int(word[:-1]), "reads" if word[-1] == "r" else "ticks"
    return float(word), "seconds"


# a step that waits for a screen of the game's, or for players in its session (the runtime's screen:ID, screen:ID:ROW, the
# same with maybe, and players:N)
WAIT_RE = re.compile(r"^(?:(?:screen|maybe):(?P<screen>0x[0-9a-fA-F]+|\d+)(?::(?P<row>[1-9]\d*))?|players:(?P<players>[1-9]\d*))$")


def read_when(word):
    """A step's time word as the runtime reads it: something to wait for
    (WAIT_RE: clock "screens" or "players"), an amount, +amount, level
    (the next level after the line before) or levelN (the Nth level since
    the script started, from 1), or now and now+amount
    (from the moment the runtime reads the line). Returns
    (value, clock, relative), clock "levels" for the level words, relative
    "now" for the now ones; ValueError if none."""
    if ":" in word:
        m = WAIT_RE.match(word)
        if not m:
            raise ValueError(word)
        if m.group("players"):
            return int(m.group("players")), "players", "wait"
        return int(m.group("screen"), 16 if m.group("screen")[:2] == "0x" else 10), "screens", "wait"
    if word == "now" or word.startswith("now+"):
        return read_amount("0" if word == "now" else word[4:]) + ("now",)
    if word.startswith("level"):
        if word == "level":
            return 1, "levels", True
        if not word[5:].isdigit() or int(word[5:]) < 1:
            raise ValueError(word)
        return int(word[5:]), "levels", False
    relative = word.startswith("+")
    value, clock = read_amount(word[1:] if relative else word)
    return value, clock, relative


def read_script(path):
    """Read a gamepad script the way the runtime does (gamepad_script.c):
    one step per line, '#' starts a comment, TIME is seconds or +SECONDS
    after the step before, or the game's reads (READSr, +READSr), or
    the game's ticks (TICKSt, +TICKSt), level
    (the next level's start) or levelN (the Nth level's); 'pad N' (1 to 4)
    between the time and the action gives the step to that pad, and mark
    is an action that changes nothing. Returns (steps, problems); each step
    is a dict with line, time, clock ("seconds", "reads", "ticks" or
    "levels"), pad (1 to 4), action, words and note (the line's comment).
    A line that waits for a screen (clock "screens") or for players has no
    time either, and has the word it waits by as "wait" (None for others).
    A +TIME on the other clock than the line before counts from the moment
    that line is made, which only the run knows: its time is None (and so
    is the time of each +TIME after it on the same clock), as is that of a
    now line and of each +TIME after one."""
    with open(path) as f:
        return script_steps(f)


def script_steps(lines):
    """read_script's answer for a script's lines."""
    steps, problems = [], []
    previous, previous_clock = 0.0, "seconds"
    for number, raw in enumerate(lines, 1):
        text, _, note = raw.rstrip("\n").partition("#")
        words = text.split()
        if not words:
            continue
        word = words[0]
        try:
            value, clock, relative = read_when(word)
        except ValueError:
            problems.append((number, "the time is not a number (seconds, or reads or ticks with an r or a t; "
                                     "level, or levelN from 1; screen:ID or maybe:ID with or without :ROW, "
                                     "players:N): %s" % word))
            continue
        if relative in ("now", "wait"):
            at = None  # the moment it is read: only the run knows it
        elif not relative:
            at = value
        elif previous_clock == clock and previous is not None:
            at = previous + value
        elif number == 1 or not steps:
            at = value  # the script's start: 0 on every clock
        else:
            at = None
        if at is not None and at < 0:
            problems.append((number, "a time before the script's start"))
            continue
        pad = 1
        if len(words) >= 2 and words[1] == "pad":
            # the pad word as the runtime reads it
            if len(words) < 3 or not words[2].isdigit() or not 1 <= int(words[2]) <= PADS:
                problems.append((number, "pad takes a number from 1 to 4"))
                continue
            pad = int(words[2])
            words = words[:1] + words[3:]
        if len(words) < 2 or words[1] not in ACTIONS:
            problems.append((number, "no action this script knows"))
            continue
        action, rest = words[1], words[2:]
        bad = None
        if action in ("press", "down"):
            if not rest or rest[0] not in BUTTONS or len(rest) > 2:
                bad = "a button the game does not name"
            elif len(rest) == 2:
                try:
                    amount = read_amount(rest[1])[0] if action == "press" else float(rest[1])
                    if (action == "press" and amount <= 0) or (action == "down" and not 0 <= amount <= 1):
                        bad = "a hold time or amount out of its range"
                except ValueError:
                    bad = "an amount that is not a number"
        elif action in ("up", "tap"):
            if len(rest) != 1 or rest[0] not in BUTTONS:
                bad = "a button the game does not name"
        elif action == "stick":
            if len(rest) != 3 or rest[0] not in ("left", "right"):
                bad = "a stick step needs left or right and two positions"
            else:
                try:
                    if any(abs(float(v)) > 1 for v in rest[1:]):
                        bad = "a stick position outside -1 to 1"
                except ValueError:
                    bad = "a stick position that is not a number"
        elif action == "focus":
            if len(rest) != 1 or not re.match(r"^[1-9]\d*$", rest[0]):
                bad = "focus takes the number of a row, from 1"
        elif rest:
            bad = "words after an action that takes none"
        elif action == "plug" and clock == "reads" and pad == 1:
            bad = "plug takes a time in seconds (the game does not read an empty port)"
        if bad:
            problems.append((number, bad))
            continue
        previous, previous_clock = at, clock
        steps.append({"line": number, "time": at, "clock": clock, "pad": pad, "action": action, "words": rest,
                      "note": note.strip(), "wait": word if relative == "wait" else None})
    return steps, problems


def runtime_steps(steps):
    """How many steps the runtime makes of a script's lines: a press is two
    (its release is a step of its own), every other action one."""
    return sum(2 if s["action"] == "press" else 1 for s in steps)


DRIVE = os.path.join(HERE, "drive.py")
# a kept script's hand-over to the driver (run.py --drive): the lines from
# HAND_OVER to GIVEN_BACK are the driver's to replace, the lines after it
# are held until the driver gives them back; a run without --drive reads
# both markers as comments
HAND_OVER = "# drive: hand over"
GIVEN_BACK = "# drive: given back"
# the seconds between a driven run's samples: its look pushes are aimed from one to the next (with a second between
# them the unit turns to an enemy for 200 ticks and hardly fires)
DRIVE_SAMPLE = 0.12

# The campaign's difficulty screen: four entries, opened on the difficulty chosen last (c_difficulty_list::initialize,
# src/profile_and_variant_screens.cpp, steps to the one the preferences remember), which is the second, normal, for a game
# with no preferences yet; a script's line that chooses there names the screen in its comment.
DIFFICULTIES = ("easy", "normal", "heroic", "legendary")
DIFFICULTY_DEFAULT = 1
DIFFICULTY_LINE = "choose difficulty"
DIFFICULTY_LEAD = 8.0


def with_difficulty(text, name, opens_on=DIFFICULTY_DEFAULT):
    """The script's text with the moves to the difficulty screen's entry NAME before its press: taps of the
    direction pad, up or down from the entry OPENS_ON (remembered_difficulty's) where the screen opens, a second
    apart from DIFFICULTY_LEAD seconds before the first line whose comment names the screen (a time in seconds;
    the screen is up 15 s or more before that press); the text as it is when NAME is that entry. A script whose
    lines wait for that screen moves the focus to a row itself, wherever the screen opens: there NAME's row is
    put in its lines."""
    if name not in DIFFICULTIES:
        raise ValueError("a difficulty is one of: %s" % ", ".join(DIFFICULTIES))
    row, waits = str(DIFFICULTIES.index(name) + 1), re.compile(r"^(screen:[^:\s]+)(?::\d+)?(\s+)(focus\s+\d+)?")
    lines = text.split("\n")
    own = [i for i, l in enumerate(lines) if DIFFICULTY_LINE in l.partition("#")[2] and l.startswith("screen:")]
    if own:
        for i in own:
            lines[i] = waits.sub(lambda m: m.group(1) + (m.group(2) + "focus " + row if m.group(3) else ":" + row + m.group(2)),
                                 lines[i], count=1)
        return "\n".join(lines)
    moves = DIFFICULTIES.index(name) - opens_on
    if not moves:
        return text
    for i, l in enumerate(lines):
        words = l.split("#")[0].split()
        if DIFFICULTY_LINE in l.partition("#")[2] and words and re.match(r"^\d+(\.\d+)?$", words[0]):
            at = float(words[0]) - DIFFICULTY_LEAD
            way = "dpad-up" if moves < 0 else "dpad-down"
            add = ["%g    tap %s              # run.py --difficulty %s: the difficulty screen's entry %d of 4" % (
                at + k, way, name, DIFFICULTIES.index(name) + 1) for k in range(abs(moves))]
            return "\n".join(lines[:i] + add + lines[i:])
    raise ValueError("no line of the script names the difficulty screen (%r in its comment, a time in "
                     "seconds)" % DIFFICULTY_LINE)


# With the player's film files the game begins with a film of 18.6 s (src/loading.cpp). It takes a button only once the game has
# read the menus' map, and a start pressed in it ends it without reaching the title. A kept script played at its own seconds
# gets three taps of X before its title's start, so many seconds ahead of it, in the run's copy (no screen there takes X); and
# a script that presses start earlier than FILM_TITLE has all its times in seconds moved on, so that the title is up by then.
FILM_FILES = os.path.join("*", "*.[bB][iI][kK]")        # (the port finds a file whatever the case of its name)
FILM_LINE, FILM_TITLE, FILM_TAPS = "title screen", 30.0, (20.0, 14.0, 8.0)


def film_files(data):
    """Whether the player's data folder has films (in a folder beside its maps)."""
    return bool(data and glob.glob(os.path.join(glob.escape(data), FILM_FILES)))


def with_film(text):
    """The script's text with those taps, or as it is when no line of it (a time in seconds) names the title screen."""
    lines, move = text.split("\n"), None
    for i, l in enumerate(lines):
        step, _, note = l.partition("#")
        m = re.match(r"^(\d+(?:\.\d+)?)(\s+)", step)
        if m is None or move is None and FILM_LINE not in note:
            continue
        if move is None:
            first, move = i, max(0.0, FILM_TITLE - float(m.group(1)))
            start = float(m.group(1)) + move
        if move:
            lines[i] = ("%g" % (float(m.group(1)) + move)).ljust(len(m.group(0)) - 1) + " " + l[len(m.group(0)):]
    if move is None:
        return text
    return "\n".join(lines[:first] + ["%-5g tap x-button            # run.py: ends the film before the title" % (start - t) for t in FILM_TAPS] + lines[first:])


# the driver's own way through the menus (drive.py's menus option): each of these kept scripts' presses before its
# level, whose comments name their screens, are taken out of a driven run's copy, and the driver makes them as the screens come
MENU_SCRIPTS = {"campaign": "new", "campaign-timed": "new", "campaign-slow": "new", "tutorial": "new", "resume": "saved", "level-list": "levels",
                "split-campaign": "shared"}
MENU_NOTES = ("title screen", "choose profile", "profile name keyboard", "online sign-in offer", "main menu", "campaign options", "select level",
              "choose difficulty", "difficulty screen", "spare", "sign-in screen", "the new profile:", "lobby")


def menu_cut(text):
    """(the text without the presses its comments name a menu's screen for, how many they were): lines timed in seconds, or
    waiting for the screen, with a press, a tap or a focus; each is kept as a comment, so that the lines' numbers stay."""
    out, n = [], 0
    for l in text.split("\n"):
        step, _, note = l.partition("#")
        words = re.sub(r" pad [1-4] ", " ", step).split()
        if len(words) >= 3 and re.match(r"^\d+(\.\d+)?$|^(screen|maybe):", words[0]) and words[1] in ("press", "tap", "focus") and \
                any(name in note for name in MENU_NOTES):
            l, n = "# by its screen: " + l, n + 1
        out.append(l)
    return "\n".join(out), n


def drive_cut(text):
    """(the followed script's first text, the held lines, the lines the driver replaces) of a kept script's
    text: all of it and nothing held when it has no hand-over. A script may hand over more than once: the
    lines after the first hand-over's end are held, each later hand-over's lines are left out of them and
    its HAND_OVER line kept, which tells the driver where its next part begins. Markers that do not
    alternate (a hand-over, its end, a hand-over, its end...) are refused."""
    lines = text.split("\n")
    marks = [(i, l.strip()) for i, l in enumerate(lines) if l.strip().startswith(("# drive: hand", "# drive: given"))]
    if not marks:
        return text, [], 0
    kinds = [m[1].startswith(HAND_OVER) for m in marks]
    if len(kinds) % 2 or kinds != [k % 2 == 0 for k in range(len(kinds))]:
        raise ValueError("each hand-over line (%s) followed by its end (%s), in turn" % (HAND_OVER, GIVEN_BACK))
    replaced, held = 0, []
    for k in range(0, len(marks), 2):
        a, b = marks[k][0], marks[k + 1][0]
        replaced += len([l for l in lines[a + 1:b] if l.split("#")[0].strip()])
        end = marks[k + 2][0] if k + 2 < len(marks) else len(lines)
        if k:
            held.append(lines[a].strip())
        held += [l for l in lines[b + 1:end] if l.split("#")[0].strip()]
    return "\n".join(lines[:marks[0][0]]) + "\n", held, replaced


def drive_module():
    """port/play/drive.py, loaded for its watches and options."""
    import importlib.util
    spec = importlib.util.spec_from_file_location("play_drive", os.path.join(HERE, "drive.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def driver_lines(path):
    """The driver's log's milestones, for the report: the levels it saw, its hand-back, the waits passed,
    set-backs and stands."""
    keep = ("the second level (", "the held lines", "inside volume 5", "the play begins", ": goal ", "set back",
            "saving and quitting", "the save goes on", "no way to volume", "standing on the ramp",
            "to the door from", "did not load", "failed at")
    out = []
    try:
        with open(path) as f:
            for line in f:
                if any(k in line for k in keep):
                    out.append(line.rstrip("\n").replace("drive: ", "", 1))
    except OSError:
        pass
    return out


def played_difficulty(path):
    """The difficulty (0 easy to 3 legendary) the driver's log read last before a level's play began, or None:
    the game's own, whatever was asked for (the menus read normal before a difficulty is chosen)."""
    now = played = None
    try:
        with open(path) as f:
            for line in f:
                m = re.search(r"the game's difficulty reads (\d+)", line)
                if m:
                    now = int(m.group(1))
                elif ("the second level (" in line or "the play begins" in line) and now is not None:
                    played = now
    except OSError:
        pass
    return played if played is not None and played < len(DIFFICULTIES) else None


def find_script(name):
    """A script by its name in port/play/scripts (with or without .txt), or
    a path."""
    if name is None:
        return None
    for cand in (name, os.path.join(SCRIPTS, name), os.path.join(SCRIPTS, name + ".txt")):
        if os.path.isfile(cand):
            return os.path.abspath(cand)
    raise SystemExit("run.py: no gamepad script %r (port/play/scripts has: %s)" % (
        name, ", ".join(sorted(os.path.splitext(n)[0] for n in os.listdir(SCRIPTS))
                        if os.path.isdir(SCRIPTS) else "nothing")))


# ---------------------------------------------------------------- frames

def bmp_pixels(path):
    """The frame file's picture (the graphics device's 32-bit BMP): width,
    height and rows top first, each a bytes object of blue, green, red and
    a fourth byte per pixel."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 54 or data[:2] != b"BM":
        raise ValueError("not a bitmap picture")
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    bits, = struct.unpack_from("<H", data, 28)
    if bits != 32 or width <= 0 or height == 0:
        raise ValueError("not a 32-bit picture")
    rows = []
    for y in range(abs(height)):
        start = offset + y * width * 4
        rows.append(data[start:start + width * 4])
    if height > 0:
        rows.reverse()
    return width, abs(height), rows


def frame_numbers(path):
    """A frame picture's counts: size, pixels not black, distinct colours
    and a checksum of its pixels (the same picture seen again shows)."""
    width, height, rows = bmp_pixels(path)
    lit, colours, crc = 0, set(), 0
    for row in rows:
        crc = zlib.crc32(row, crc)
        for i in range(0, len(row), 4):
            rgb = row[i:i + 3]
            if rgb != b"\0\0\0":
                lit += 1
            if len(colours) < 65536:
                colours.add(rgb)
    return {"size": "%d x %d" % (width, height), "lit": lit, "pixels": width * height,
            "colours": len(colours), "crc": "%08x" % (crc & 0xffffffff)}


def bmp_to_png(path, out):
    """A PNG copy of a frame picture (to look at it; it is deleted with the
    frame)."""
    width, height, rows = bmp_pixels(path)
    raw = bytearray()
    for row in rows:
        raw.append(0)
        for i in range(0, len(row), 4):
            raw += bytes((row[i + 2], row[i + 1], row[i]))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xffffffff)
    with open(out, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))


def frame_note_number(path):
    """The frame number in the graphics device's note beside the frame file
    (its name with .txt added), or None."""
    try:
        with open(path) as f:
            for line in f:
                key, _, value = line.rstrip("\n").partition("\t")
                if key == "frame":
                    return int(value)
    except (OSError, ValueError):
        return None
    return None


class FrameKeeper:
    """Copies the run's frame file while the run goes: the first written
    frame at or after each frame number asked for, the newest one every
    EVERY seconds, and the newest at each run second asked for."""

    def __init__(self, frame_file, out_dir, numbers=(), every=None, at=(), png=False):
        self.frame_file = frame_file
        self.note_file = frame_file + ".txt"
        self.out_dir = out_dir
        self.numbers = sorted(set(numbers))
        self.every = every
        self.at = sorted(set(at))
        self.png = png
        self.kept = []          # (frame number, run second, path, why)
        self.last_copy = None
        self.last_number = None

    def wanted(self):
        return bool(self.numbers or self.every or self.at)

    def poll(self, second):
        if not os.path.exists(self.note_file) or not os.path.exists(self.frame_file):
            return
        number = frame_note_number(self.note_file)
        if number is None or number == self.last_number:
            return
        why = []
        while self.numbers and self.numbers[0] <= number:
            why.append("frame %d asked" % self.numbers.pop(0))
        while self.at and self.at[0] <= second:
            why.append("second %g asked" % self.at.pop(0))
        if self.every and (self.last_copy is None or second - self.last_copy >= self.every):
            why.append("every %g s" % self.every)
        if not why:
            return
        os.makedirs(self.out_dir, exist_ok=True)
        dest = os.path.join(self.out_dir, "frame-%06d.bmp" % number)
        try:
            shutil.copyfile(self.frame_file, dest)
            shutil.copyfile(self.note_file, dest + ".txt")
        except OSError:
            return
        # the picture is renamed into place before its note: the copy is
        # this frame's when the note still names it and is not older
        if frame_note_number(self.note_file) != number or \
                os.path.getmtime(self.frame_file) > os.path.getmtime(self.note_file) + 0.5:
            for p in (dest, dest + ".txt"):
                if os.path.exists(p):
                    os.unlink(p)
            return
        self.last_number = number
        self.last_copy = second
        if self.png:
            try:
                bmp_to_png(dest, dest[:-4] + ".png")
            except (OSError, ValueError):
                pass
        self.kept.append((number, second, dest, ", ".join(why)))


# ---------------------------------------------------------------- map letters

LETTERS_FILE = os.path.join(PLAY_OUT, "map-letters.tsv")
# the cache partitions the game's start-up makes on z: and n: (their name is
# built by the game's source, src/cache_file_cleanup.cpp)
CACHE_RE = re.compile(r"^cache\d+\.map$", re.IGNORECASE)


def letter_label(n):
    """The n-th letter label from 0: A to Z, then AA, AB and so on."""
    label = ""
    while True:
        label = chr(ord("A") + n % 26) + label
        n = n // 26 - 1
        if n < 0:
            return label


def label_index(label):
    """letter_label's inverse; -1 for anything that is not a label."""
    if not label or not all("A" <= c <= "Z" for c in label):
        return -1
    n = 0
    for c in label:
        n = n * 26 + ord(c) - ord("A") + 1
    return n - 1


# How long a run waits for the key's lock, and the age at which a lock is
# taken to be left over from a run that was killed while it held it (the
# lock is held for one read and one short write).
LETTERS_LOCK_WAIT = 60.0
LETTERS_LOCK_STALE = 30.0


class LettersLock:
    """The map letters' key is shared by every run of a worktree, and two
    runs started together (two copies of a system link game) letter the
    same maps at the same moment. A new letter is given under this lock: a
    folder beside the key, which os.mkdir makes for one process only on
    every host. A lock older than LETTERS_LOCK_STALE is removed."""

    def __init__(self, path):
        self.path = path + ".lock"

    def __enter__(self):
        os.makedirs(os.path.dirname(self.path) or ".", exist_ok=True)
        start = time.time()
        while True:
            try:
                os.mkdir(self.path)
                return self
            except FileExistsError:
                try:
                    if time.time() - os.stat(self.path).st_mtime > LETTERS_LOCK_STALE:
                        os.rmdir(self.path)
                        continue
                except OSError:
                    continue      # let go of meanwhile: try again at once
                if time.time() - start > LETTERS_LOCK_WAIT:
                    raise SystemExit("run.py: the map letters' key is locked (%s): remove the folder "
                                     "if no other run is going" % self.path)
                time.sleep(0.02)

    def __exit__(self, *exc):
        try:
            os.rmdir(self.path)
        except OSError:
            pass
        return False


class MapLetters:
    """Map files named by letter: map A, map B, ... in the order runs first
    opened them; the key (name to letter) is kept in build/play only. Runs
    side by side share the key: a name not yet in it is looked for again
    in the file under LettersLock, and given the letter after the last one
    in use there, so two runs never give one letter to two maps or two
    letters to one map."""

    def __init__(self, path=LETTERS_FILE):
        self.path = path
        self.key = {}
        self.last = -1       # the highest letter the file gives (to any line)
        self.read()

    def read(self):
        """The key's file as it is now. A name the file gives twice (as
        two runs that wrote at once would leave it) keeps its first letter,
        and no later map gets either letter again."""
        if not os.path.exists(self.path):
            return
        with open(self.path) as f:
            for line in f:
                parts = line.rstrip("\n").split("\t")
                if len(parts) == 2 and parts[1] and label_index(parts[0]) >= 0:
                    self.key.setdefault(parts[1], parts[0])
                    self.last = max(self.last, label_index(parts[0]))

    def letter(self, name):
        base = os.path.basename(name).lower()
        if base not in self.key:
            with LettersLock(self.path):
                self.read()          # another run may have lettered it meanwhile
                if base not in self.key:
                    label = letter_label(self.last + 1)
                    line = ("%s\t%s\n" % (label, base)).encode("utf-8")
                    fd = os.open(self.path, os.O_WRONLY | os.O_CREAT | os.O_APPEND, 0o644)
                    try:
                        os.write(fd, line)
                    finally:
                        os.close(fd)
                    self.key[base] = label
                    self.last += 1
        return "map " + self.key[base]

    def path_of(self, path, drive="d"):
        """A drive path with its map file named by letter. Only d:, the
        user's data, holds the game's maps; the cache partitions the game
        makes on its other drives are named by the game's own source
        (CACHE_RE) and stay as they are."""
        if drive.rstrip(":").lower() == "d" and path.lower().endswith(".map"):
            return os.path.join(os.path.dirname(path), "[%s]" % self.letter(path))
        return path

    def text(self, text):
        """Free text with every map file name in it but the game's cache
        partitions replaced by its letter."""
        return re.sub(r"[\w.-]+\.map\b", lambda m: m.group(0) if CACHE_RE.match(m.group(0)) else
                      "[%s]" % self.letter(m.group(0)), text, flags=re.IGNORECASE)


# ---------------------------------------------------------------- link.py's outputs

def read_tsv(path):
    if not os.path.exists(path):
        return []
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    if not lines:
        return []
    head = lines[0].split("\t")
    return [dict(zip(head, line.split("\t"))) for line in lines[1:] if line]


def read_run_txt(path):
    """run.txt: its summary line and its rows (kind, then fields)."""
    if not os.path.exists(path):
        return "", []
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    return (lines[0] if lines else ""), [line.split("\t") for line in lines[1:]]


PLACE_RE = re.compile(r"^(?P<function>.+?)\+0x(?P<offset>[0-9a-f]+)(?: \((?P<source>[^()]*)\))?$")


def place(text):
    """A place as link.py names it ('function+0x37 (src/file.cpp)'): its
    function, offset and source file, as far as the text gives them."""
    m = PLACE_RE.match(text.strip())
    if not m:
        return {"text": text.strip()}
    return {"text": text.strip(), "function": m.group("function"), "offset": "0x" + m.group("offset"),
            "source": m.group("source") or ""}


# a step as the runtime logs it; a step timed in the game's reads also
# gives the read that first sees it ("(line 7, read
# 601)"), one timed on the game's ticks or levels its tick and level
# ("(line 40, tick 525 of level 3)", "(line 39, level 3, its
# tick 0)"), and a step of a pad other than the first names it ("pad 2: ")
PAD_RE = re.compile(r"^(?P<script_time>[\d.]+) s \(line (?P<line>\d+)"
                    r"(?:, read (?P<read>\d+)(?:, [^)]*)?|, tick (?P<tick>-?\d+) of level (?P<level>\d+)"
                    r"|, level (?P<level_at>\d+), its tick (?P<tick_at>-?\d+))?\): "
                    r"(?:pad (?P<pad>[1-4]): )?(?P<what>.*?)"
                    r"(?: \(at (?P<run_time>[\d.]+) s of the run\))?$")


def summarise(tag_dir, letters, script_steps=()):
    """What a finished link.py run reached and where it stopped, from its
    files in build/port/TAG."""
    note, rows = read_run_txt(os.path.join(tag_dir, "run.txt"))
    progress = read_tsv(os.path.join(tag_dir, "progress.tsv"))
    files = read_tsv(os.path.join(tag_dir, "files.tsv"))
    out = {"note": letters.text(note)}
    # frames and seconds reached
    if progress:
        last = progress[-1]
        frames_key = next((k for k in last if k.startswith("frames")), None)
        reached = {"seconds": float(last.get("seconds", 0) or 0)}
        if frames_key:
            frames = int(last[frames_key] or 0)
            first_at = next((float(r["seconds"]) for r in progress if int(r[frames_key] or 0) == frames), None)
            reached.update({"frames": frames, "frames_last_changed": first_at})
        for k in last:
            if k.startswith("draw"):
                reached["draw calls"] = int(last[k] or 0)
        out["reached"] = reached
    # the stop
    stop = {}
    chain = []
    threads = []
    ended = None
    for r in rows:
        kind = r[0] if r else ""
        if kind == "ended" and len(r) >= 2:
            # how the run ended, its kind in field 1 and
            # its words in field 2 (Linux and Windows runs alike)
            ended = {"kind": r[1], "words": r[2] if len(r) > 2 else ""}
        elif kind == "signal" and len(r) >= 4:
            stop = {"signal": int(r[1]) if r[1].isdigit() else r[1], "at": place(r[2]), "what": r[3]}
        elif kind == "missing" and len(r) >= 5:
            stop = {"missing": r[2], "group": r[1], "called from": place(r[4])}
        elif kind == "frame" and len(r) >= 3 and r[1].isdigit():
            chain.append(place(r[2]))
        elif kind == "thread" and len(r) >= 3:
            threads.append({"thread": r[1], "doing": r[2], "stack": r[3] if len(r) > 3 else ""})
    if stop.get("what") == "the time limit":
        stop["time limit"] = True
        main = next((t for t in threads if "(main)" in t["thread"]), None)
        if main:
            stop["main thread"] = main["doing"]
            stop["main stack"] = [place(x) for x in main["stack"].split(" <- ") if x][:16]
    if chain:
        stop["chain"] = chain
    if not stop and ended:
        stop = {"text": ended["words"] or ended["kind"]}
    if not stop:
        # before the ended row: the summary line's words
        m = re.search(r"the run (ended[^;]*|was still going[^;]*)", note)
        stop = {"text": m.group(0) if m else "no stop recorded (run.txt)"}
    if ended:
        stop["ended"] = ended
    out["stop"] = stop
    # the gamepad's steps, with the script line's comment
    notes = dict((s["line"], s["note"]) for s in script_steps)
    pad = []
    for r in rows:
        if r and r[0] == "pad" and len(r) >= 3:
            m = PAD_RE.match(r[2])
            if m:
                pad.append({"script second": float(m.group("script_time")), "line": int(m.group("line")),
                            "what": m.group("what"), "run second": float(m.group("run_time"))
                            if m.group("run_time") else None, "note": notes.get(int(m.group("line")), "")})
                if m.group("read"):
                    pad[-1]["read"] = int(m.group("read"))
                if m.group("tick") or m.group("tick_at"):
                    pad[-1]["tick"] = int(m.group("tick") or m.group("tick_at"))
                    pad[-1]["level"] = int(m.group("level") or m.group("level_at"))
                if m.group("pad"):
                    pad[-1]["pad"] = int(m.group("pad"))
            else:
                pad.append({"what": r[2].replace(ROOT + os.sep, "")})
    out["gamepad"] = pad
    # each press's frames while held, and the frame pace around it
    held = held_frames(pad, progress)
    if held:
        out["held"] = held
    stops = sampler_stops(note, out.get("reached", {}).get("seconds"))
    if stops:
        out["sampler"] = stops
    # the files the game opened, by drive, map files by letter
    fl = []
    for r in files:
        path = r.get("path in the drive's folder", "")
        fl.append({"drive": r.get("drive", ""), "path": letters.path_of(path, r.get("drive", "")),
                   "opens": r.get("opens", ""), "failed": r.get("failed opens", ""),
                   "writes": r.get("opens for writing", ""), "first failure": r.get("first failure", ""),
                   "kind": r.get("kind", "")})
    out["files"] = fl
    return out


# ---------------------------------------------------------------- time per frame

STICK_RE = re.compile(r"^(?P<stick>left|right) stick (?P<x>-?[\d.]+) (?P<y>-?[\d.]+)$")


def frame_instants(progress):
    """The run seconds at which progress.tsv's count of frames presented
    went up, one entry a frame (several frames between two of its rows
    come at that row's second)."""
    key = next((k for k in (progress[0] if progress else {}) if k.startswith("frames")), None)
    out = []
    last = None
    for r in progress if key else ():
        try:
            n, t = int(r[key] or 0), float(r["seconds"])
        except (TypeError, ValueError):
            continue
        if last is not None and n > last:
            out += [t] * (n - last)
        last = n if last is None or n > last else last
    return out


SAMPLER_RE = re.compile(r"(\d+) samples every ([\d.]+) s \([^)]*\), the run stopped (\d+) times to read them"
                        r"(?: \(([\d.]+) s in all, half of the stops under (\d+) ms, the longest (\d+) ms\))?")


def sampler_stops(note, seconds):
    """What link.py's sampler cost the run, from run.txt's summary line: how often
    it held the game still to read it, the sum of those stops, the middle
    one, the longest, and their share of the run's SECONDS. None for a run
    with no sampler or one that was never stopped."""
    m = SAMPLER_RE.search(note)
    if not m or m.group(4) is None:
        return None
    total = float(m.group(4))
    return {"samples": int(m.group(1)), "stops": int(m.group(3)), "seconds": total,
            "middle": int(m.group(5)) / 1000.0, "longest": int(m.group(6)) / 1000.0,
            "share": round(100.0 * total / seconds, 1) if seconds else None}


def held_frames(pad, progress, around=20.0):
    """For each press in the gamepad's steps (a button down and its up, or
    a stick pushed and centred again): the frames the game presented while
    it was held, about the number of the game's reads that saw it (the game
    reads the gamepad once a pass of its main loop, and in the menus
    presents one frame a pass); and the frame pace AROUND seconds before
    and after it: the median and the longest time between two frames, and
    the shortest time of two frames in a row. A d-pad press moves a menu's
    focus once when one or two reads see it and again on each read from the
    third, so at that pace a hold from the longest gap to under the
    shortest two frames is one move; a stick push moves it on every read
    that sees it once a frame takes 250 ms or more."""
    instants = frame_instants(progress)
    out = []
    for i, p in enumerate(pad):
        what, t0 = p.get("what", ""), p.get("run second")
        if t0 is None or "line" not in p:
            continue
        m = STICK_RE.match(what)
        if what.endswith(" down"):
            name, done = what[:-5], (lambda q, b=what[:-5]: q.get("what") == b + " up")
        elif m and (float(m.group("x")) or float(m.group("y"))):
            name = "%s stick %s %s" % (m.group("stick"), m.group("x"), m.group("y"))

            def done(q, s=m.group("stick")):
                n = STICK_RE.match(q.get("what", ""))
                return bool(n) and n.group("stick") == s and not float(n.group("x")) and not float(n.group("y"))
        else:
            continue
        up = next((q for q in pad[i + 1:] if done(q) and q.get("run second") is not None), None)
        if up is None:
            continue
        t1 = up["run second"]
        near = [t for t in instants if t0 - around <= t <= t1 + around]
        gaps = [b - a for a, b in zip(near, near[1:])]
        pairs = [a + b for a, b in zip(gaps, gaps[1:])]
        out.append({"line": p["line"], "press": name, "from": t0, "to": t1,
                    "frames": sum(1 for t in instants if t0 < t <= t1),
                    "median gap": sorted(gaps)[len(gaps) // 2] if gaps else None,
                    "longest gap": max(gaps) if gaps else None,
                    "shortest two": min(pairs) if pairs else None,
                    "note": p.get("note", "")})
    return out


def held_text(held):
    lines = ["presses and the frames presented while each was held (about the game's reads that saw it: a d-pad",
             "move needs one or two, a stick push one; the pace 20 s around it: the median and longest time",
             "between two frames and the shortest two frames in a row, in seconds):"]
    for h in held:
        pace = "no frames near it"
        if h["median gap"] is not None:
            pace = "pace %.2f / %.2f" % (h["median gap"], h["longest gap"])
            if h["shortest two"] is not None:
                pace += " / %.2f" % h["shortest two"]
        lines.append("  line %-3d %-24s %7.1f to %7.1f s (%4.1f s): %d frames; %s  %s" % (
            h["line"], h["press"], h["from"], h["to"], h["to"] - h["from"], h["frames"], pace, h["note"]))
    return lines


def chain_places(text):
    """A sample's call chain (link.py's samples.tsv, innermost first) as
    places; a return address link.py marks as possibly stale ('?') is left
    out."""
    out = []
    for part in text.split(" <- "):
        part = part.strip()
        if not part or part.endswith("?"):
            continue
        out.append(place(part))
    return out


def short_name(p):
    """A function's name without its return type and arguments."""
    name = p.get("function", p.get("text", "?"))
    if "(" in name:
        name = name[:name.index("(")]
    return name.split(" ")[-1] if " " in name else name


def is_game(p):
    return p.get("source", "").startswith("src/")


def frames_at(progress, second):
    """The frames presented by a run second (progress.tsv's last row at or
    before it)."""
    key = next((k for k in (progress[0] if progress else {}) if k.startswith("frames")), None)
    if key is None:
        return None
    n = 0
    for r in progress:
        if float(r["seconds"]) > second:
            break
        n = int(r[key] or 0)
    return n


def frame_time(samples, progress, start, end=None, top=12):
    """Where the main thread's time went per presented frame between run
    seconds START and END, from link.py's --sample rows: the window's frames
    and seconds, and for each group the share of the main thread's samples
    and the milliseconds per frame that share is. Groups: the game function
    each sample is in or under (inclusive), the game's call into the port
    (the innermost game function and its offset, and the port function the
    sample is in), and what the thread was doing (running or waiting)."""
    rows = [r for r in samples if "(main)" in r.get("thread", "")]
    if end is None and rows:
        end = float(rows[-1]["seconds"])
    rows = [r for r in rows if start <= float(r["seconds"]) <= (end if end is not None else 0)]
    f0, f1 = frames_at(progress, start), frames_at(progress, end or 0)
    if not rows or f0 is None or f1 is None or f1 <= f0 or end <= start:
        return None
    seconds, frames = end - start, f1 - f0
    per_frame = 1000.0 * seconds / frames
    n = len(rows)
    inclusive, boundary, doing, inner_port, depth = {}, {}, {}, {}, {}
    for r in rows:
        chain = chain_places(r.get("calls (innermost first; ? a return address that may be stale)", ""))
        at = place(r.get("at", ""))
        if "function" in at:
            chain = [at] + chain
        seen = set()
        for i, p in enumerate(chain):
            if is_game(p):
                name = short_name(p)
                if name not in seen:
                    seen.add(name)
                    inclusive[name] = inclusive.get(name, 0) + 1
                    depth[name] = max(depth.get(name, 0), len(chain) - i)
        game = next((p for p in chain if is_game(p)), None)
        port = [p for p in chain[:chain.index(game)] if "function" in p] if game else \
            [p for p in chain if "function" in p]
        if game is None:
            key = "no game function on the stack"
        elif not port and chain and chain[0] is game:
            key = "%s+%s itself (game code)" % (short_name(game), game["offset"])
        else:
            key = "%s+%s -> %s" % (short_name(game), game["offset"],
                                   short_name(port[-1]) if port else "outside the image's code")
        boundary[key] = boundary.get(key, 0) + 1
        if port:
            inner_port[short_name(port[0])] = inner_port.get(short_name(port[0]), 0) + 1
        what = r.get("doing", "?").split(" (")[0]
        doing[what] = doing.get(what, 0) + 1

    def table(d):
        return [{"name": k, "samples": v, "share": round(100.0 * v / n, 1),
                 "ms per frame": round(per_frame * v / n, 1)}
                for k, v in sorted(d.items(), key=lambda kv: (-kv[1], kv[0]))[:top]]
    # the frame loop's own callers, in (nearly) every sample: named once
    always = sorted((k for k, v in inclusive.items() if v >= 0.95 * n), key=lambda k: depth.get(k, 0))
    for k in always:
        del inclusive[k]
    return {"from": start, "to": end, "seconds": round(seconds, 2), "frames": frames,
            "frames per second": round(frames / seconds, 2), "ms per frame": round(per_frame, 1),
            "samples": n, "in every sample": always, "doing": table(doing),
            "under game function": table(inclusive),
            "game call into the port": table(boundary), "innermost port function": table(inner_port)}


def note_counts(path):
    """The graphics device's counters in a frame's note (the frame file's
    name with .txt added): {label: number} for each line whose value is one
    whole number, in the note's order, and the frame's number."""
    counts, frame = {}, None
    try:
        with open(path) as f:
            for line in f:
                label, _, value = line.rstrip("\n").partition("\t")
                if label == "frame" and value.isdigit():
                    frame = int(value)
                elif value.isdigit():
                    counts[label] = int(value)
    except OSError:
        return None, {}
    return frame, counts


def work_per_frame(notes, start, end=None):
    """The device's work per presented frame between two kept frames' notes
    (the first and the last kept from run second START to END): each
    counter that moved, per frame. notes: [(run second, note path)]."""
    inside = sorted((s, p) for s, p in notes if s >= start and (end is None or s <= end))
    if len(inside) < 2:
        return None
    f0, c0 = note_counts(inside[0][1])
    f1, c1 = note_counts(inside[-1][1])
    if f0 is None or f1 is None or f1 <= f0:
        return None
    frames = f1 - f0
    rows = [{"name": k, "per frame": round((c1[k] - c0[k]) / float(frames), 1)}
            for k in c1 if k in c0 and c1[k] != c0[k]]
    return {"from frame": f0, "to frame": f1, "frames": frames, "counters": rows}


def frame_time_text(ft):
    lines = ["time per frame (the main thread's samples from %.1f to %.1f s of the run: %d frames in %.1f s, "
             "%.2f a second, %.1f ms each; %d samples):" % (ft["from"], ft["to"], ft["frames"], ft["seconds"],
                                                           ft["frames per second"], ft["ms per frame"],
                                                           ft["samples"])]
    if ft["in every sample"]:
        lines.append("  in 95%% of the samples or more (outermost first): %s" % " -> ".join(ft["in every sample"]))
    for title, key in (("what the main thread was doing", "doing"),
                       ("under each game function (inclusive)", "under game function"),
                       ("the game's call into the port (game function+offset -> port function called)",
                        "game call into the port"),
                       ("the innermost port function", "innermost port function")):
        lines.append("  %s:" % title)
        for t in ft[key]:
            lines.append("    %5.1f%%  %7.1f ms  %s" % (t["share"], t["ms per frame"], t["name"]))
    return lines


def game_path(f):
    drive = f["drive"].rstrip(":") or "?"
    return "%s:\\%s" % (drive, f["path"].replace("/", "\\"))


def file_result(f):
    try:
        opens, failed, writes = int(f["opens"] or 0), int(f["failed"] or 0), int(f["writes"] or 0)
    except ValueError:
        return "%s opens, %s failed" % (f["opens"], f["failed"])
    if opens and not failed:
        result = "opened %d time%s" % (opens, "s" if opens != 1 else "")
    elif opens:
        result = "opened %d, failed %d (%s)" % (opens - failed, failed, f["first failure"] or "?")
    else:
        result = "not opened"
    if writes:
        result += ", %d for writing" % writes
    return result + (" [%s]" % f["kind"] if f["kind"] and f["kind"] != "file" else "")


def report_text(settings, summary, frames):
    lines = ["port/play run: %s" % settings["name"], ""]
    lines.append("settings: script %s; time limit %s s; graphics %s; port C files -O%s; data on d: %s; "
                 "stand-ins %s; defines %s; file trace %s" % (
                     settings["script"] or "none", settings["seconds"], settings["graphics"],
                     settings["port_opt"], "yes" if settings["data"] else "no",
                     ", ".join(settings["stand_ins"]) or "none", ", ".join(settings["defines"]) or "none",
                     "on" if settings["trace"] else "off"))
    if settings.get("env") or settings.get("link_args"):
        lines[-1] += "; run settings %s; link.py options %s" % (
            ", ".join(settings.get("env") or []) or "none", " ".join(settings.get("link_args") or []) or "none")
    if settings.get("saves_from"):
        lines[-1] += "; begun from a copy of the saved games kept as %s" % settings["saves_from"]
    if settings.get("cache"):
        lines[-1] += "; the cache drives z: and n: kept in build/play/cache/%s" % settings["cache"]
        how = settings.get("cache_preferences") or "kept"
        if how.startswith(("put back", "saved", "not there to save")):
            lines[-1] += " (the game's preferences file on z: %s: --freeze-preferences)" % how
        elif how != "kept":
            lines[-1] += (" (the game's preferences file on z: %s: --forget-preferences; the game's start-up "
                          "then deletes its map copies)" % how)
    if settings.get("xbe"):
        lines[-1] += ("; the player's executable named for the physics library's start-up values (%s; "
                      "raw fault words left out of the logs)" % XBE_SETTING)
    if settings.get("difficulty") not in (None, "normal"):
        lines[-1] += "; the campaign's difficulty %s (--difficulty)" % settings["difficulty"]
    if settings.get("sample"):
        lines[-1] += "; a sample asked for every %g s" % settings["sample"]
    if settings.get("difficulty_opens") not in (None, DIFFICULTY_DEFAULT):
        lines[-1] += "; the difficulty screen opens on %s, the one the kept cache remembers" % (
            DIFFICULTIES[settings["difficulty_opens"]])
    lines.append("")
    if summary.get("failed"):
        lines += ["failed: the game's port could not be bound: %s" % summary["failed"], ""]
    r = summary.get("reached", {})
    if r:
        lines.append("reached: %s frames presented (the last at %.1f s of the run), %s draw calls, "
                     "run read until %.1f s" % (r.get("frames", "?"), r.get("frames_last_changed") or 0,
                                                r.get("draw calls", "?"), r.get("seconds", 0)))
    h = summary.get("sampler")
    if h:
        lines.append("held still by the sampler: %d stops, %.1f s in all%s, half of them under %.0f ms, the longest "
                     "%.2f s (time the game did not run: no slowness of its own)" % (
                         h["stops"], h["seconds"], ", %.1f%% of the run" % h["share"] if h.get("share") else "",
                         1000 * h["middle"], h["longest"]))
    s = summary.get("stop", {})
    lines.append("")
    if s.get("time limit"):
        lines.append("stopped: still going at the time limit; the main thread was %s" % s.get("main thread", "?"))
        for p in s.get("main stack", []):
            lines.append("    %s" % p["text"])
    elif "signal" in s:
        lines.append("stopped: signal %s at %s: %s" % (s["signal"], s["at"]["text"], s["what"]))
        if s.get("chain"):
            lines.append("  call chain (frame pointers, innermost first):")
            for p in s["chain"]:
                lines.append("    %s" % p["text"])
    elif "missing" in s:
        lines.append("stopped: a missing function, %s (%s), called from %s" % (
            s["missing"], s["group"], s["called from"]["text"]))
    else:
        lines.append("stopped: %s" % s.get("text", "?"))
    if s.get("ended"):
        lines.append("ended (run.txt's ended row): %s: %s" % (s["ended"]["kind"], s["ended"]["words"]))
    if summary.get("time per frame"):
        lines.append("")
        lines += frame_time_text(summary["time per frame"])
    w = summary.get("work per frame")
    if w:
        lines.append("")
        lines.append("the graphics device's work per frame (its notes of frames %d and %d, %d frames apart):" % (
            w["from frame"], w["to frame"], w["frames"]))
        for c in w["counters"]:
            lines.append("  %12.1f  %s" % (c["per frame"], c["name"]))
    if summary.get("gamepad"):
        lines.append("")
        lines.append("gamepad (script second, line, step, run second, the game's read for a step timed in "
                     "reads or its tick and level for one timed on the game, the line's note):")
        for p in summary["gamepad"]:
            if "line" in p:
                lines.append("  %7.2f  line %-3d %-28s %s%s%s  %s" % (
                    p["script second"], p["line"], ("pad %d: " % p["pad"] if "pad" in p else "") + p["what"],
                    "%7.1f s" % p["run second"] if p["run second"] is not None else "      ?",
                    "  read %d" % p["read"] if "read" in p else "",
                    "  tick %d of level %d" % (p["tick"], p["level"]) if "tick" in p else "", p["note"]))
            else:
                lines.append("  %s" % p["what"])
    if summary.get("held"):
        lines.append("")
        lines += held_text(summary["held"])
    if settings.get("drive"):
        d = settings["drive"]
        lines.append("")
        lines.append("the driver (port/play/drive.py; options %s; %d script lines replaced, %d held for it to "
                     "give back), from its log:" % (" ".join(d.get("opts") or []) or "none", d.get("replaced", 0),
                                                    d.get("held", 0)))
        got = summary.get("difficulty_played")
        if got is not None:
            asked = settings.get("difficulty_asked")
            lines.append("  the game's own difficulty in the play: %s%s" % (
                DIFFICULTIES[got], "" if not asked or asked == DIFFICULTIES[got] else
                " -- NOT the one asked for (%s): do not count this run as %s" % (asked, asked)))
        for l in summary.get("driver") or ["(nothing logged)"]:
            lines.append("  %s" % l)
    if frames:
        lines.append("")
        lines.append("frames kept (number, run second, size, pixels not black, colours, checksum, why):")
        for f in frames:
            lines.append("  %6d  %7.1f s  %s  %d of %d  %d  %s  %s" % (
                f["number"], f["second"], f["size"], f["lit"], f["pixels"], f["colours"], f["crc"], f["why"]))
    if summary.get("files"):
        lines.append("")
        lines.append("files the game opened (game path: result):")
        for f in summary["files"]:
            lines.append("  %s: %s" % (game_path(f), file_result(f)))
    lines.append("")
    lines.append("link.py's summary: %s" % summary.get("note", ""))
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------- the run

class Stopped(Exception):
    """The harness was asked to stop (SIGTERM)."""


def stop_signal(signum, frame):
    raise Stopped()


def folder_time(path):
    """A folder's time of change, or None where it is not there: read once, since link.py removes the run's folder
    and makes it again while the harness looks."""
    try:
        return os.stat(path).st_mtime
    except OSError:
        return None


def stop_group(proc):
    """Stop link.py and everything it started (its own process group):
    a terminate, then a kill for whatever is left after 30 s."""
    try:
        os.killpg(proc.pid, signal.SIGTERM)
    except ProcessLookupError:
        return
    try:
        proc.wait(30)
    except subprocess.TimeoutExpired:
        pass
    try:
        os.killpg(proc.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    proc.wait()


# --seconds 0: link.py's run takes a time limit, so a run with none gets one
# it never reaches (ten years); run.py's own stop (Ctrl-C, SIGTERM) ends it
NO_LIMIT_SECONDS = 10 * 365 * 24 * 3600

# the host's display settings: taken out of the run's environment, so
# nothing the run loads can open a window (port/play's runs are headless)
DISPLAY_SETTINGS = ("DISPLAY", "WAYLAND_DISPLAY")


def link_command(args, tag, script, port_root, use_frame_file, drive=None):
    """link.py's command; with drive ({"script", "log", "held", "opts"}) the driver goes beside the run as
    its --sample-module, called with each sample."""
    cmd = [sys.executable, args.link, "--compiler", "clang", "--tag", tag, "--jobs", str(args.jobs),
           "--reuse", "--port-opt", args.port_opt, "--run",
           "%g" % args.seconds if args.seconds else str(NO_LIMIT_SECONDS),
           "--port-root", port_root, "--stack-words", "256"]
    if args.trace:
        cmd.append("--trace-files")
    if script:
        cmd += ["--pad-script", script]
    if use_frame_file:
        cmd += ["--frame"] + ([str(args.frames[0])] if args.exact_frame else [])
    for s in args.stand_in:
        cmd += ["--stand-in", s]
    for d in args.define:
        cmd += ["--define", d]
    if args.sample:
        cmd += ["--sample", str(args.sample)]
    for w in args.watch:
        cmd += ["--watch", w]
    if drive:
        words = [DRIVE, "--script", drive["script"], "--log", drive["log"], "--held", drive["held"]]
        for o in drive["opts"]:
            words += ["--opt", o]
        cmd += ["--sample-module", " ".join(shlex.quote(w) for w in words)]
    cmd += args.link_arg
    return cmd


# --online-loopback: the highest port base a copy may take (port/online's
# settings: the game's datagram ports 1000 to 1006 are added to the base,
# and the sum must be a port number)
LOOPBACK_BASE_MAX = 65535 - 1006

# The network port bases port/play's own runs take (README, "Network port
# bases"): the README's two-copy examples and two more pairs. Each base
# takes the game's ports 1000 to 1006 above it, so two bases clash when they
# are 6 or less apart.
# port/menus's test can read these to catch a clash before a run.
PLAY_BASES = (47300, 47400, 47500, 47600, 48720, 48820)
# bases other folders' runs take (from their READMEs), which port/play's own
# runs keep clear of; port/menus still runs through this run.py on its own
# bases, so run.py does not refuse them
OTHER_LANE_BASES = {51300: "port/menus's single-copy native-network scripts (game ports 52300 to 52306)",
                    51500: "port/menus's join pairs and three-copy lobby (game ports 52500 to 52506)",
                    51600: "port/menus's join pairs and three-copy lobby (game ports 52600 to 52606)",
                    51700: "port/menus's three-copy lobby, its third copy (game ports 52700 to 52706)"}


def bases_clash(a, b):
    """Whether two copies' bases share a game port (1000 to 1006 above each)."""
    return abs(a - b) <= GAME_PORTS[-1] - GAME_PORTS[0]


def online_loopback(text):
    """The bases of --online-loopback: this copy's first, then the other
    copies' on the same machine. Each a number up to LOOPBACK_BASE_MAX, no
    two the same (two copies on one machine cannot share a base)."""
    try:
        bases = [int(x) for x in text.split(",") if x.strip()]
    except ValueError:
        raise SystemExit("run.py: --online-loopback takes port bases, a comma list of numbers")
    if not bases or any(b < 0 or b > LOOPBACK_BASE_MAX for b in bases):
        raise SystemExit("run.py: --online-loopback: each base is 0 to %d" % LOOPBACK_BASE_MAX)
    if len(set(bases)) != len(bases):
        raise SystemExit("run.py: --online-loopback: copies on one machine need bases of their own")
    return bases


# The game's datagram ports, each added to a copy's base (port/online's
# settings), and the address port/online binds them on.
GAME_PORTS = range(1000, 1007)
GAME_PORTS_ADDRESS = "0.0.0.0"


def ports_in_use(base, address=GAME_PORTS_ADDRESS):
    """The ports of a copy's base that another process holds now. A copy
    whose port is taken does not get it. So one pair had a host
    that held one of the five ports a lobby holds, and the other copy's
    search never found its game (the next pair, on bases of its own,
    did). So a run with --online-loopback checks its own base first."""
    busy = []
    for port in GAME_PORTS:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            s.bind((address, base + port))
        except OSError:
            busy.append(base + port)
        finally:
            s.close()
    return busy


def loopback_env(bases):
    """port/online's settings for a copy on the loopback address
    (port/online/README.md, "Settings"): nothing it sends leaves the
    machine, and its broadcasts reach the other copies' bases too."""
    env = ["PORT_ONLINE_ADDRESS=127.0.0.1", "PORT_ONLINE_PORT_BASE=%d" % bases[0]]
    if bases[1:]:
        env.append("PORT_ONLINE_LINK_BASES=" + ",".join(str(b) for b in bases[1:]))
    return env


# the game's cache drives: its copies of the maps (cache%03d files on both),
# and on z: its preferences and font copies (src/cache_file_cleanup.cpp,
# src/cache_file_slots.cpp)
CACHE_DRIVES = ("z", "n")


def cache_folder(args):
    """--cache NAME's folder, build/play/cache/NAME (None without it)."""
    name = getattr(args, "cache", None)
    return os.path.join(getattr(args, "out", PLAY_OUT), "cache", name) if name else None


# the drives the game's saved games are on (the player's profile, which holds
# the campaign's kept state once the player has saved and quit): a run has
# its own, fresh, unless --saves-from puts a copy of kept ones there (round
# 405: a run that begins from another run's save, not from a new profile)
SAVES_DRIVES = ("u", "t")


def saves_folder(args, name):
    """The kept saves NAME's folder, build/play/saves/NAME."""
    return os.path.join(getattr(args, "out", PLAY_OUT), "saves", name)


def copy_saves(source, target):
    """Copies the saves drives' folders found under source to target (replacing any there); returns how many
    files. A folder being written is copied as it stands: --keep-saves copies once the run has ended."""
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


def lock_holder(lock):
    """The process number a lock folder names when that process is alive
    and is not this one, else None (no lock, no number, or a process that
    is gone)."""
    try:
        with open(os.path.join(lock, "pid")) as f:
            pid = int(f.read().strip() or 0)
    except (OSError, ValueError):
        return None
    if pid <= 0 or pid == os.getpid():
        return None
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return None
    except PermissionError:
        pass
    return pid


def take_lock(lock, refusal):
    """Takes a lock: a folder made by one process at a time, holding the
    taker's process number; one left by a process that is gone is taken
    over. Returns the lock's path, or raises SystemExit with refusal (a
    text with one %d, the holder's process number)."""
    os.makedirs(os.path.dirname(lock), exist_ok=True)
    for _ in range(2):
        try:
            os.mkdir(lock)
        except FileExistsError:
            pid = lock_holder(lock)
            if pid is not None:
                raise SystemExit("run.py: " + refusal % pid)
            shutil.rmtree(lock, ignore_errors=True)
            continue
        with open(os.path.join(lock, "pid"), "w") as f:
            f.write("%d\n" % os.getpid())
        return lock
    raise SystemExit("run.py: the lock %s cannot be taken" % lock)


def cache_lock(folder):
    """Takes a kept cache's lock (a folder beside it, NAME.lock), so no two
    runs use one cache at once. Returns the lock's path, or raises
    SystemExit naming the run that holds it."""
    return take_lock(folder + ".lock", "--cache %s is in use by process %%d; two runs at once need caches of "
                                       "their own" % os.path.basename(folder))


def cache_unlock(lock):
    """Gives back a lock cache_lock or run_locks took (None: nothing)."""
    if lock:
        shutil.rmtree(lock, ignore_errors=True)


# The game writes its preferences
# file on z: again as each game starts, with that game's settings (the
# session variant's name among them), so on a kept cache a later run's
# lobby opens on the last game's type. --forget-preferences deletes the
# file from the kept z: before the run, once the run holds the cache's lock
# (so never under a run going now). It is not the default, because the map
# copies go with it: the game's start-up (cache_files_reset_and_open,
# src/map_cache_startup.cpp) compares the stored language and version with its
# own, and without the file the defaults (no language, version 0) differ,
# so it deletes cache000 to cache005 on both drives (cache_files_delete_range) and
# the run copies its maps again (a run on a kept cache leaves all six cache
# files as they were; one with the file deleted makes all six again in its
# start-up).
# --freeze-preferences is the way that keeps the copies: the first run that
# names it saves the file as the run before left it (preferences.kept,
# beside the two drives' folders), and every run that names it after that
# puts the saved file back over z:'s before it starts. So each run begins
# from the same preferences, and the stored language and version stay the
# game's own. The file to save is one a run left after it started a game:
# the game stores its language and version only then (a run that never
# left the menus leaves a file with neither, and the next start-up deletes
# the copies whatever is put back).
CACHE_PREFERENCES = "preferences.dat"
CACHE_PREFERENCES_KEPT = "preferences.kept"
# the file's size and the place of the campaign difficulty chosen last (s_global_preferences,
# include/saved_preferences.h: 0 easy to 3 legendary)
PREFERENCES_SIZE = 0x1fc
PREFERENCES_DIFFICULTY = 0x174


def remembered_difficulty(args):
    """The difficulty screen's entry a run of these options opens on: the one chosen last in its kept cache, or
    the game's default when the run begins with no preferences (no --cache, a new one, --forget-preferences, or
    --saves-from, which implies it) or with a file the game would not take (another size)."""
    folder = cache_folder(args)
    if not folder or args.forget_preferences or (args.saves_from and not args.freeze_preferences):
        return DIFFICULTY_DEFAULT
    z = os.path.join(folder, "z")
    files = [os.path.join(folder, CACHE_PREFERENCES_KEPT)] if args.freeze_preferences else []
    if os.path.isdir(z):
        files += [os.path.join(z, name) for name in sorted(os.listdir(z)) if name.lower() == CACHE_PREFERENCES]
    for p in files:
        if os.path.isfile(p) and not os.path.islink(p):
            with open(p, "rb") as f:
                data = f.read(PREFERENCES_SIZE + 1)
            if len(data) != PREFERENCES_SIZE:
                return DIFFICULTY_DEFAULT
            return max(0, min(3, struct.unpack_from("<i", data, PREFERENCES_DIFFICULTY)[0]))
    return DIFFICULTY_DEFAULT


def forget_preferences(folder):
    """Deletes the game's preferences file from a kept cache's z: (its name
    in any letter case; a link is left alone). Returns how many files went."""
    z = os.path.join(folder, "z")
    gone = 0
    if os.path.isdir(z):
        for name in sorted(os.listdir(z)):
            p = os.path.join(z, name)
            if name.lower() == CACHE_PREFERENCES and os.path.isfile(p) and not os.path.islink(p):
                os.unlink(p)
                gone += 1
    return gone


def freeze_preferences(folder):
    """Puts a kept cache's saved preferences file back over z:'s, or, when
    none is saved yet, saves z:'s (its name in any letter case; links are
    left alone). Returns ("put back", bytes), ("saved", bytes) or
    ("none", 0) when there is no file to save."""
    z = os.path.join(folder, "z")
    kept = os.path.join(folder, CACHE_PREFERENCES_KEPT)
    live = []
    if os.path.isdir(z):
        live = [os.path.join(z, name) for name in sorted(os.listdir(z)) if name.lower() == CACHE_PREFERENCES and
                os.path.isfile(os.path.join(z, name)) and not os.path.islink(os.path.join(z, name))]
    if os.path.isfile(kept) and not os.path.islink(kept):
        with open(kept, "rb") as f:
            data = f.read()
        os.makedirs(z, exist_ok=True)
        target = live[0] if live else os.path.join(z, CACHE_PREFERENCES)
        with open(target + ".new", "wb") as f:
            f.write(data)
        os.replace(target + ".new", target)
        return "put back", len(data)
    if live:
        shutil.copyfile(live[0], kept)
        return "saved", os.path.getsize(kept)
    return "none", 0


# Two runs at once with one --tag
# share link.py's folder (build/port/TAG: its objects, its image, its run
# files and the frame file), and two with one --name share the run's folder
# and its scratch root, so each would read or delete the other's. A live
# run holds a lock on its tag and one on its name (folders under
# build/play/locks/, as --cache's), and a second run asking for either is
# refused before anything is built; --clean leaves a live run's folders.
LOCKS = "locks"


def run_lock_paths(out_root, name, tag):
    """The two locks a run takes: its name's and its tag's."""
    locks = os.path.join(out_root, LOCKS)
    return os.path.join(locks, "name-%s.lock" % name), os.path.join(locks, "tag-%s.lock" % tag)


def run_locks(out_root, name, tag):
    """Takes a run's name and tag locks (both or neither). Returns their
    paths, or raises SystemExit naming the run that holds one."""
    name_lock, tag_lock = run_lock_paths(out_root, name, tag)
    held = [take_lock(name_lock, "--name %s is in use by process %%d (a run going now); two runs at once need "
                                 "names of their own" % name)]
    try:
        held.append(take_lock(tag_lock, "--tag %s is in use by process %%d (a run going now); two runs at once "
                                        "need tags of their own (each shares link.py's folder build/port/TAG)"
                                        % tag))
    except SystemExit:
        cache_unlock(held[0])
        raise
    return held


def run_is_live(out_root, name):
    """True when a run going now holds the name's lock."""
    return lock_holder(os.path.join(out_root, LOCKS, "name-%s.lock" % name)) is not None


# port/online prints this line on the run's standard
# error when the game's port cannot be bound; such a run has failed (its
# copies cannot find each other), whatever else it reached. link.py keeps
# the run's standard error in run.log (its last part) and, when longer,
# whole in run-stderr.txt.
BIND_FAILURE = "port online: ERROR: cannot bind the game's port"


def bind_failure(folders, since=0.0):
    """The first bind-failure line in run-stderr.txt or run.log of the
    folders, files older than since (an earlier run's) left out; or None."""
    for folder in folders:
        for name in ("run-stderr.txt", "run.log"):
            path = os.path.join(folder, name)
            if os.path.exists(path) and os.path.getmtime(path) >= since:
                with open(path, encoding="latin-1") as f:
                    for text in f:
                        if BIND_FAILURE in text:
                            return text.strip()
    return None


# --xbe FILE: the player's own executable, from which port/library's loader
# takes the physics library's start-up values at the run's start
# (port/library/README.md, "Physics start-up"; stop 9 without it). run.py
# never opens the file, and no report, settings file or kept log names it
# or holds a value the run took from it: its path is shown as XBE_SHOWN,
# and link.py's raw words at a fault (the registers and the stack words of
# run.log, which can hold such values) are taken out of the run's logs.
XBE_SETTING = "HALO2_PORT_XBE"
XBE_SHOWN = "(the player's executable)"
RAW_WORDS_RE = re.compile(r"^port link: (?:registers|stack) ")
HIDDEN_LOGS = ("run.log", "run.txt", "link.out")


def hide_executable(path, xbe):
    """Rewrites one of the run's logs in place: the executable's path becomes
    XBE_SHOWN, and each run of link.py's raw register and stack word lines
    becomes one line that counts them (the call chain by function names
    stays in run.txt). Returns the number of raw lines taken out."""
    if not xbe or not os.path.exists(path):
        return 0
    with open(path, errors="replace") as f:
        lines = f.read().split("\n")
    out, taken, run_len = [], 0, 0
    for line in lines:
        if RAW_WORDS_RE.match(line):
            run_len += 1
            continue
        if run_len:
            out.append("port play: %d lines of raw register and stack words taken out (the player's "
                       "executable was named)" % run_len)
            taken += run_len
            run_len = 0
        out.append(line.replace(xbe, XBE_SHOWN))
    if run_len:
        out.append("port play: %d lines of raw register and stack words taken out (the player's "
                   "executable was named)" % run_len)
        taken += run_len
    with open(path, "w") as f:
        f.write("\n".join(out))
    return taken


def run_environment(args):
    env = dict(os.environ)
    for name in list(env):
        if name.startswith("HALO2_PORT_DRIVE_"):
            del env[name]
    env.pop(XBE_SETTING, None)
    if getattr(args, "xbe", None):
        env[XBE_SETTING] = args.xbe
    if args.data:
        env["HALO2_PORT_DRIVE_D"] = args.data
    folder = cache_folder(args)
    if folder:
        # the runtime maps a drive named by HALO2_PORT_DRIVE_<LETTER> to that
        # folder, and link.py never deletes such a folder after a run
        for letter in CACHE_DRIVES:
            env["HALO2_PORT_DRIVE_" + letter.upper()] = os.path.join(folder, letter)
        # a start of the game otherwise takes its copies off n:, as the console's does
        env["HALO2_PORT_KEEP_COPIES"] = "1"
    if not getattr(args, "keep_display", False):
        for name in DISPLAY_SETTINGS:
            env.pop(name, None)
    if args.graphics == "vulkan":
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
    else:
        env.pop("HALO2_PORT_GRAPHICS", None)
    for e in args.env:
        name, _, value = e.partition("=")
        env[name] = value
    return env


def clean(out_root=PLAY_OUT):
    """Delete every kept frame (and its PNG copy), every scratch root and
    link.py's frame files of the play tags; keep reports, traces and logs."""
    gone = 0
    if not os.path.isdir(out_root):
        return 0
    caches = os.path.join(out_root, "cache")
    live_caches = 0
    if os.path.isdir(caches):
        # the kept cache drives (--cache): the game's copies of the user's maps
        # (not one a run going now holds)
        for name in sorted(os.listdir(caches)):
            p = os.path.join(caches, name)
            if name.endswith(".lock") or not os.path.isdir(p) or os.path.islink(p):
                continue
            if lock_holder(p + ".lock") is not None:
                live_caches += 1
                print("run.py: --clean: the cache %s is in use by a run going now; kept" % name)
                continue
            shutil.rmtree(p)
            gone += 1
        if not live_caches:
            shutil.rmtree(caches, ignore_errors=True)
    for name in ("saves", "grids"):
        # the kept saves (--keep-saves): the game's own files, made from the user's maps; and later.py's floor grids,
        # laid out from those maps and made again when they are missing
        if os.path.isdir(os.path.join(out_root, name)):
            shutil.rmtree(os.path.join(out_root, name))
            gone += 1
    for name in sorted(os.listdir(out_root)):
        d = os.path.join(out_root, name)
        if not os.path.isdir(d) or name in ("cache", LOCKS):
            continue
        if run_is_live(out_root, name):
            print("run.py: --clean: the run %s is going now; its frames and scratch root kept" % name)
            continue
        for sub in ("frames", "root"):
            p = os.path.join(d, sub)
            if os.path.isdir(p):
                shutil.rmtree(p)
                gone += 1
        tag_file = os.path.join(d, "settings.json")
        if os.path.exists(tag_file):
            with open(tag_file) as f:
                tag = json.load(f).get("tag")
            rdir = os.path.join(ROOT, "build", "port", tag or "-", "run")
            for leftover in ("frame.bmp", "frame.bmp.txt", "root"):
                p = os.path.join(rdir, leftover)
                if os.path.isdir(p):
                    shutil.rmtree(p)
                    gone += 1
                elif os.path.exists(p):
                    os.unlink(p)
                    gone += 1
    return gone


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--name", default="play", help="the run's folder, build/play/NAME (default: play)")
    ap.add_argument("--tag", help="link.py's tag, build/port/TAG (default: play-NAME); runs at the same time "
                                  "need tags of their own")
    ap.add_argument("--script", help="a gamepad script of port/play/scripts (its name) or a path")
    ap.add_argument("--seconds", type=float, default=120,
                    help="the run's time limit (default 120); 0: no limit, the run goes until run.py is "
                         "stopped (Ctrl-C or SIGTERM), for a supervised run that waits on a screen")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"),
                    help="the folder that holds the user's maps folder, the run's d: (default: "
                         "$HALO2_PORT_DRIVE_D); only read")
    ap.add_argument("--no-data", action="store_true", help="run without the game's data")
    ap.add_argument("--graphics", choices=("vulkan", "software"), default=DEFAULT_GRAPHICS)
    ap.add_argument("--port-opt", default=DEFAULT_PORT_OPT, help="link.py's --port-opt (default 3)")
    ap.add_argument("--stand-in", action="append", default=[], help="link.py's --stand-in (repeatable)")
    ap.add_argument("--define", action="append", default=[], help="link.py's --define (repeatable)")
    ap.add_argument("--frames", default="", help="frame numbers to keep, a comma list (each: the first frame "
                                                "file written at or after it)")
    ap.add_argument("--exact-frame", action="store_true", help="with one frame in --frames: have the device "
                                                               "write that frame alone")
    ap.add_argument("--every", type=float, help="keep the newest frame every SECONDS of the run")
    ap.add_argument("--at", default="", help="run seconds at which to keep the newest frame, a comma list")
    ap.add_argument("--png", action="store_true", help="a PNG copy beside each kept frame, to look at")
    ap.add_argument("--sample", type=float, help="link.py's --sample; the report then gives the time per frame "
                                                 "by game call")
    ap.add_argument("--profile-from", type=float, help="with --sample: the run second the time per frame starts "
                                                       "from (default: 10 s after the gamepad's last step)")
    ap.add_argument("--profile-to", type=float, help="with --sample: the run second it ends at (default: the "
                                                     "last sample)")
    ap.add_argument("--keep-display", action="store_true",
                    help="keep DISPLAY and WAYLAND_DISPLAY for the run (by default run.py takes them out of "
                         "the run's environment, so nothing of the run can open a window)")
    ap.add_argument("--watch", action="append", default=[], help="link.py's --watch (repeatable)")
    ap.add_argument("--no-trace", dest="trace", action="store_false", help="no file trace (strace slows the run)")
    ap.add_argument("--online-loopback", metavar="BASE[,OTHER...]",
                    help="port/online's native families on the loopback address: link.py's --online-native, "
                         "PORT_ONLINE_ADDRESS=127.0.0.1, this copy's port base BASE and the other copies' "
                         "bases in PORT_ONLINE_LINK_BASES (two copies on one machine: one run.py each, "
                         "the bases swapped)")
    ap.add_argument("--cache", metavar="NAME",
                    help="keep the game's cache drives (z: and n:, its copies of the maps) in "
                         "build/play/cache/NAME from run to run, so a later run finds the maps an earlier one "
                         "copied there (the lobbies' wait for the map copies); they hold copies of the user's "
                         "maps: --clean deletes them; two runs at once need names of their own")
    ap.add_argument("--keep-saves", default=None, metavar="NAME",
                    help="when the run ends, copy its saved games (the player's profile, with the campaign's state "
                         "once the player has saved and quit) to build/play/saves/NAME; --clean deletes them")
    ap.add_argument("--saves-from", default=None, metavar="NAME",
                    help="begin with a copy of the saved games kept as NAME in the run's own scratch root "
                         "(any number of runs at once can begin from one); with --cache, as if "
                         "--forget-preferences were given too")
    ap.add_argument("--forget-preferences", action="store_true",
                    help="with --cache: delete the game's preferences file from the kept z: before the run, so "
                         "the run's lobbies open on the game's defaults, not on the last run's game type; the "
                         "game's start-up then deletes its map copies too (its stored language and version go "
                         "with the file), so the run copies its maps again")
    ap.add_argument("--freeze-preferences", action="store_true",
                    help="with --cache: begin every run from the same preferences and keep the map copies: the "
                         "first run that names it saves the kept z:'s preferences file as the run before left "
                         "it, and each later one puts the saved file back before it starts (save it after a run "
                         "that started a game: the game stores its language and version only then)")
    ap.add_argument("--xbe", default=os.environ.get(XBE_SETTING), metavar="FILE",
                    help="the player's own executable, for port/library's loader of the physics library's "
                         "start-up values (default: %s from the environment); never named in a report" % XBE_SETTING)
    ap.add_argument("--drive", action="store_true",
                    help="port/play/drive.py beside the run (link.py's --sample-module): the script is "
                         "followed from a copy in the run's folder, its hand-over cut out and held for the driver, "
                         "the driver's watches added and a sample every 0.12 s unless --sample says otherwise")
    ap.add_argument("--drive-opt", action="append", default=[], metavar="NAME=VALUE",
                    help="a driver option (drive.py's DEFAULTS; repeatable)")
    ap.add_argument("--menus", choices=("screens", "timed"), default="screens",
                    help="with --drive and a script that begins at the title: the menus' presses made by the driver as each "
                         "screen comes up (screens, the default), or at the script's own seconds (timed)")
    ap.add_argument("--difficulty", choices=DIFFICULTIES,
                    help="the campaign's difficulty: taps of the direction pad on the difficulty screen before the "
                         "script's press there, counted from the entry the screen opens on (the difficulty chosen "
                         "last in the --cache, normal without one); the run follows a copy of the script in its "
                         "folder (script.txt, or the driver's copy)")
    ap.add_argument("--env", action="append", default=[], help="NAME=VALUE for the run (repeatable)")
    ap.add_argument("--link-arg", action="append", default=[], help="any other link.py option (repeatable)")
    ap.add_argument("--jobs", type=int, default=12)
    ap.add_argument("--link", default=LINK, help=argparse.SUPPRESS)
    ap.add_argument("--out", default=PLAY_OUT, help=argparse.SUPPRESS)
    ap.add_argument("--port-out", default=os.path.join(ROOT, "build", "port"), help=argparse.SUPPRESS)
    ap.add_argument("--dry-run", action="store_true", help="print the command and settings; no build, no run")
    ap.add_argument("--report-only", action="store_true", help="write the report again from the last run")
    ap.add_argument("--clean", action="store_true", help="delete every kept frame and scratch root, then stop")
    args = ap.parse_args(argv)

    if args.clean:
        print("run.py: %d frame folders, scratch roots and frame files deleted" % clean(args.out))
        return 0
    if args.no_data:
        args.data = None
    if args.data and not os.path.isdir(os.path.join(args.data, "maps")):
        raise SystemExit("run.py: %s has no maps folder" % args.data)
    try:
        args.frames = [int(x) for x in args.frames.split(",") if x.strip()]
        args.at = [float(x) for x in args.at.split(",") if x.strip()]
    except ValueError:
        raise SystemExit("run.py: --frames and --at take comma lists of numbers")
    if args.exact_frame and len(args.frames) != 1:
        raise SystemExit("run.py: --exact-frame takes one frame number")
    if args.seconds < 0:
        raise SystemExit("run.py: --seconds takes 0 (no limit) or more")
    if not re.match(r"^[\w.-]+$", args.name):
        raise SystemExit("run.py: a run's name is letters, digits, '.', '_' and '-'")
    if args.cache is not None and not re.match(r"^[\w-]+$", args.cache):
        raise SystemExit("run.py: a cache's name is letters, digits, '_' and '-'")
    for name in (args.keep_saves, args.saves_from):
        if name is not None and not re.match(r"^[\w-]+$", name):
            raise SystemExit("run.py: a name of kept saves is letters, digits, '_' and '-'")
    if args.saves_from and not args.report_only and not args.dry_run and \
            not any(os.path.isdir(os.path.join(saves_folder(args, args.saves_from), l)) for l in SAVES_DRIVES):
        raise SystemExit("run.py: --saves-from %s: no such kept saves (--keep-saves makes them)" % args.saves_from)
    if any(e.partition("=")[0] == XBE_SETTING for e in args.env):
        raise SystemExit("run.py: name the player's executable with --xbe, not --env (the report would name it)")
    if args.xbe == "":
        args.xbe = None
    if args.xbe:
        args.xbe = os.path.abspath(args.xbe)
        if not args.dry_run and not args.report_only and not os.path.isfile(args.xbe):
            raise SystemExit("run.py: --xbe names no file")
    loopback = online_loopback(args.online_loopback) if args.online_loopback is not None else []
    if loopback:
        if "--online-native" not in args.link_arg:
            args.link_arg = args.link_arg + ["--online-native"]
        args.env = loopback_env(loopback) + args.env  # a later --env of the same name wins
    tag = args.tag or "play-" + args.name
    script = find_script(args.script)
    steps, problems = read_script(script) if script else ([], [])
    if problems:
        raise SystemExit("run.py: %s: %s" % (os.path.relpath(script, ROOT), "; ".join(
            "line %d: %s" % p for p in problems)))
    run_dir = os.path.join(args.out, args.name)
    port_root = os.path.join(run_dir, "root")
    tag_dir = os.path.join(args.port_out, tag)
    use_frame_file = bool(args.frames or args.every or args.at)
    drive = None
    copy = None
    # (only a script kept here: port/menus hands its own ones over, and its runner writes into some of them as the run goes)
    films = bool(script) and os.path.dirname(os.path.abspath(script)) == os.path.abspath(SCRIPTS) and film_files(args.data)
    opens_on = remembered_difficulty(args)
    if args.drive and any(a.partition("=")[0] == "--sample-module" for a in args.link_arg):
        raise SystemExit("run.py: --drive is link.py's --sample-module already: only one can be given")
    if args.drive_opt and not args.drive:
        raise SystemExit("run.py: --drive-opt goes with --drive")
    if args.difficulty:
        if not script:
            raise SystemExit("run.py: --difficulty needs a --script (its press on the difficulty screen)")
        try:
            with open(script) as f:
                copy = with_difficulty(f.read(), args.difficulty, opens_on)
        except ValueError as e:
            raise SystemExit("run.py: --difficulty: %s" % e)
    if args.drive:
        if not script:
            raise SystemExit("run.py: --drive needs a --script (the driver adds to a copy of it)")
        try:
            mod = drive_module()
            mod.parse_opts(args.drive_opt)
            if copy is None:
                with open(script) as f:
                    copy = f.read()
            way = MENU_SCRIPTS.get(os.path.splitext(os.path.basename(script))[0])
            asked = [o for o in args.drive_opt if o.partition("=")[0] == "menus"]
            if way and not asked and args.menus == "screens":
                copy, cut = menu_cut(copy)      # (the driver ends a film itself: Driver.pass_film)
                films = False
                way += "-kept" if way == "shared" and args.saves_from else ""       # (two players who are there already)
                args.drive_opt = list(args.drive_opt) + ["menus=" + way + (":" + args.difficulty if args.difficulty else "")]
            if films:
                copy = with_film(copy)
            first, held, replaced = drive_cut(copy)
        except ValueError as e:
            raise SystemExit("run.py: --drive: %s" % e)
        drive = {"script": os.path.join(run_dir, "followed.txt"), "log": os.path.join(run_dir, "drive.log"),
                 "held": os.path.join(run_dir, "held.txt"), "opts": list(args.drive_opt), "first": first,
                 "held_lines": held}
        if args.keep_saves and not any(w.partition("=")[0] == "save_at" for w in args.drive_opt):
            # saves worth keeping: the driver saves the game's state before its save goals
            drive["opts"].append("save_at=" + mod.SAVE_GOALS)
        args.watch = args.watch + [w for w in mod.WATCHES if w not in args.watch]
        if not args.sample:
            args.sample = DRIVE_SAMPLE
        if not any(e.partition("=")[0] == "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW" for e in args.env):
            args.env = args.env + ["HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1"]
    if films and not args.drive:
        if copy is None:
            with open(script) as f:
                copy = f.read()
        copy = with_film(copy)
    if copy is not None:
        steps = script_steps((drive["first"] if drive else copy).split("\n"))[0]      # (as played: a copy's lines may be moved)
    plain_copy = os.path.join(run_dir, "script.txt") if copy is not None and not drive else None
    cmd = link_command(args, tag, drive["script"] if drive else plain_copy or script, port_root, use_frame_file,
                       drive)
    env = run_environment(args)
    settings = {"name": args.name, "tag": tag, "script": os.path.relpath(script, ROOT) if script else None,
                "seconds": args.seconds, "graphics": args.graphics, "port_opt": args.port_opt,
                "data": bool(args.data), "stand_ins": args.stand_in, "defines": args.define,
                "trace": args.trace, "frames": args.frames, "every": args.every, "at": args.at,
                "env": args.env, "link_args": args.link_arg, "online_loopback": loopback, "steps": len(steps),
                "cache": args.cache, "saves_from": args.saves_from, "xbe": bool(args.xbe),
                "difficulty": args.difficulty or "normal", "difficulty_asked": args.difficulty,
                "difficulty_opens": opens_on, "sample": args.sample, "film_ended": films}
    if drive:
        settings["drive"] = {"opts": drive["opts"], "held": len(drive["held_lines"]), "replaced": replaced}
    if args.saves_from and args.cache and not args.freeze_preferences:
        # a kept cache's preferences may name the profile last played, where the profile list then begins, and
        # not at its first entry as scripts/resume.txt expects (both have been seen)
        args.forget_preferences = True
    if args.forget_preferences and not args.cache:
        raise SystemExit("run.py: --forget-preferences goes with --cache (a run without one has a fresh z:)")
    if args.freeze_preferences and not args.cache:
        raise SystemExit("run.py: --freeze-preferences goes with --cache (a run without one has a fresh z:)")
    if args.freeze_preferences and args.forget_preferences:
        raise SystemExit("run.py: --freeze-preferences and --forget-preferences: one or the other")
    if args.cache:
        settings["cache_preferences"] = "deleted before the run" if args.forget_preferences else \
            "put back as saved, or saved now" if args.freeze_preferences else "kept"
    if args.report_only and os.path.exists(os.path.join(run_dir, "settings.json")):
        # the report of a run already made: its own settings, not today's
        with open(os.path.join(run_dir, "settings.json")) as f:
            settings = json.load(f)
        played = [os.path.join(run_dir, name) for name in ("followed.txt", "script.txt")]
        played += [os.path.join(ROOT, settings["script"])] if settings.get("script") else []
        steps = next((read_script(p)[0] for p in played if os.path.exists(p)), [])
    if args.dry_run:
        print("command: %s" % " ".join(cmd))
        print("run environment: %s" % ", ".join("%s=%s" % (k, "(the data folder)" if k == "HALO2_PORT_DRIVE_D"
                                                           else XBE_SHOWN if k == XBE_SETTING
                                                           else env[k]) for k in sorted(env)
                                                 if k.startswith("HALO2_PORT_")
                                                 or any(e.split("=", 1)[0] == k for e in args.env)))
        print("display settings: %s" % ("kept" if args.keep_display else "taken out (%s)" % ", ".join(
            DISPLAY_SETTINGS)))
        print("settings: %s" % json.dumps(settings, sort_keys=True))
        return 0

    if loopback and not args.report_only:
        busy = ports_in_use(loopback[0])
        if busy:
            raise SystemExit("run.py: --online-loopback %d: port %s in use by another process (a copy needs "
                             "its base plus %d to %d free); give this copy another base" % (
                                 loopback[0], ", ".join(str(b) for b in busy), GAME_PORTS[0], GAME_PORTS[-1]))

    held_lock, run_held = None, []
    if not args.report_only:
        run_held = run_locks(args.out, args.name, tag)
    if args.cache and not args.report_only:
        folder = cache_folder(args)
        try:
            held_lock = cache_lock(folder)
        except SystemExit:
            for lock in run_held:
                cache_unlock(lock)
            raise
        for letter in CACHE_DRIVES:
            os.makedirs(os.path.join(folder, letter), exist_ok=True)
        if args.forget_preferences:
            # the lock is this run's now: no run going has the file open
            gone = forget_preferences(folder)
            settings["cache_preferences"] = "deleted before the run (%d file%s)" % (gone, "" if gone == 1 else "s") \
                if gone else "not there to delete"
        if args.freeze_preferences:
            what, size = freeze_preferences(folder)
            settings["cache_preferences"] = {
                "put back": "put back as an earlier run saved it (%d bytes)" % size,
                "saved": "saved for later runs to begin from (%d bytes)" % size,
                "none": "not there to save"}[what]
    letters = MapLetters(os.path.join(args.out, "map-letters.tsv"))
    keeper = FrameKeeper(os.path.join(tag_dir, "run", "frame.bmp"), os.path.join(run_dir, "frames"),
                         args.frames, args.every, args.at, args.png)
    if not args.report_only:
        if os.path.isdir(run_dir):
            for sub in ("frames", "root"):
                if os.path.isdir(os.path.join(run_dir, sub)):
                    shutil.rmtree(os.path.join(run_dir, sub))
        os.makedirs(port_root)
        if args.keep_saves:
            # (made before the run: link.py deletes only the drive folders a run made itself)
            for letter in SAVES_DRIVES:
                os.makedirs(os.path.join(port_root, letter))
        if args.saves_from:
            copy_saves(saves_folder(args, args.saves_from), port_root)
        if drive:
            # the run's own copy: the driver appends to it, the kept script is never written
            with open(drive["script"], "w") as f:
                f.write(drive["first"])
            with open(drive["held"], "w") as f:
                f.write("".join(l + "\n" for l in drive["held_lines"]))
            open(drive["log"], "w").close()
        if plain_copy:
            with open(plain_copy, "w") as f:
                f.write(copy)
        with open(os.path.join(run_dir, "settings.json"), "w") as f:
            json.dump(settings, f, indent=1, sort_keys=True)
        launched = time.time()
        rdir = os.path.join(tag_dir, "run")
        run_started = None
        with open(os.path.join(run_dir, "link.out"), "w") as log:
            # link.py and the run it starts go in a process group of their
            # own, so a stop of this harness stops the game's run too
            proc = subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                                    stdin=subprocess.DEVNULL, start_new_session=True)
            previous = signal.signal(signal.SIGTERM, stop_signal)
            limit = launched + args.seconds + 3600 if args.seconds else None
            try:
                while proc.poll() is None:
                    time.sleep(0.25)
                    if run_started is None and (folder_time(rdir) or 0.0) >= launched:
                        run_started = time.time()
                    if run_started is not None and keeper.wanted():
                        keeper.poll(time.time() - run_started)
                    if limit is not None and time.time() > limit:
                        stop_group(proc)
                        break
            except (KeyboardInterrupt, Stopped):
                # stopped from outside: the run's drive folders (the game's
                # cache copies of the user's maps among them) and link.py's
                # frame file go now, as link.py would have deleted them after
                # a whole run
                stop_group(proc)
                if args.keep_saves:
                    copy_saves(port_root, saves_folder(args, args.keep_saves))
                if os.path.isdir(port_root):
                    shutil.rmtree(port_root)
                for leftover in ("frame.bmp", "frame.bmp.txt"):
                    if os.path.exists(os.path.join(rdir, leftover)):
                        os.unlink(os.path.join(rdir, leftover))
                print("run.py: stopped from outside after %.0f s of the run; the run is stopped and its scratch "
                      "root deleted (no report: link.py writes its files only at the end of a run)" % (
                          time.time() - (run_started or launched)))
                for lock in [held_lock] + run_held:
                    cache_unlock(lock)
                return 130
            except BaseException:
                # (a fault of the harness's own: link.py and the game do not go on without it)
                stop_group(proc)
                for lock in [held_lock] + run_held:
                    cache_unlock(lock)
                raise
            finally:
                signal.signal(signal.SIGTERM, previous)
        # the scratch root: link.py deletes the drive folders the run made (not
        # those that were there before it: a copy --saves-from put there);
        # whatever is left of it goes too (it is this run's own)
        if args.keep_saves:
            print("run.py: %d saved game files kept as %s" % (
                copy_saves(port_root, saves_folder(args, args.keep_saves)), args.keep_saves))
        if os.path.isdir(port_root):
            shutil.rmtree(port_root)
        # script-bodies.txt: link.py's --script-body (with --sample)
        for name in ("run.txt", "progress.tsv", "files.tsv", "run.log", "samples.tsv", "scripts.tsv",
                     "watch.tsv", "script-bodies.txt"):
            src = os.path.join(tag_dir, name)
            if os.path.exists(src) and os.path.getmtime(src) >= launched:
                hide_executable(src, args.xbe)  # link.py's own copy too
                shutil.copyfile(src, os.path.join(run_dir, name))
            elif os.path.exists(os.path.join(run_dir, name)):
                os.unlink(os.path.join(run_dir, name))
        hide_executable(os.path.join(run_dir, "link.out"), args.xbe)
        if not os.path.exists(os.path.join(run_dir, "run.txt")):
            # no run was made (an option link.py refused, a link that failed): what an earlier run left in the
            # tag's folder is not this one's outcome (one refused option once gave the report of a run
            # two and a half hours long, from the time before)
            with open(os.path.join(run_dir, "link.out"), errors="replace") as f:
                last = f.read().rstrip().split("\n")[-12:]
            text = "port/play run: %s\n\nlink.py ended with status %s and made no run; its last lines:\n%s\n" % (
                args.name, proc.returncode, "\n".join("    " + l for l in last))
            with open(os.path.join(run_dir, "report.txt"), "w") as f:
                f.write(text)
            if os.path.exists(os.path.join(run_dir, "report.json")):
                os.unlink(os.path.join(run_dir, "report.json"))
            print(text, end="")
            for lock in [held_lock] + run_held:
                cache_unlock(lock)
            return 1
    frames = []
    for number, second, path, why in keeper.kept:
        try:
            counts = frame_numbers(path)
        except (OSError, ValueError):
            continue
        counts.update({"number": number, "second": second, "file": os.path.relpath(path, ROOT), "why": why})
        frames.append(counts)
    kept_list = os.path.join(run_dir, "frames.tsv")
    if not args.report_only:
        # the kept frames' run seconds, for a report written again later
        with open(kept_list, "w") as f:
            f.write("frame\tsecond\twhy\n")
            for number, second, path, why in keeper.kept:
                f.write("%d\t%.2f\t%s\n" % (number, second, why))
    if args.report_only and os.path.isdir(os.path.join(run_dir, "frames")):
        known = dict((int(r["frame"]), r) for r in read_tsv(kept_list) if r.get("frame", "").isdigit())
        for name in sorted(os.listdir(os.path.join(run_dir, "frames"))):
            m = re.match(r"frame-(\d+)\.bmp$", name)
            if m:
                path = os.path.join(run_dir, "frames", name)
                counts = frame_numbers(path)
                row = known.get(int(m.group(1)), {})
                counts.update({"number": int(m.group(1)), "second": float(row.get("second", 0) or 0),
                               "file": os.path.relpath(path, ROOT), "why": row.get("why", "kept before")})
                frames.append(counts)
    base = run_dir if os.path.exists(os.path.join(run_dir, "run.txt")) else tag_dir
    summary = summarise(base, letters, steps)
    failed = bind_failure([base]) if args.report_only else bind_failure([run_dir, tag_dir], launched)
    if failed:
        summary["failed"] = failed
    samples = read_tsv(os.path.join(base, "samples.tsv"))
    if samples:
        start = args.profile_from
        if start is None:
            seconds = [p["run second"] for p in summary.get("gamepad", []) if p.get("run second") is not None]
            start = (max(seconds) if seconds else 0.0) + 10.0
        ft = frame_time(samples, read_tsv(os.path.join(base, "progress.tsv")), start, args.profile_to)
        if ft:
            summary["time per frame"] = ft
    notes = [(f["second"], os.path.join(ROOT, f["file"]) + ".txt") for f in frames
             if os.path.exists(os.path.join(ROOT, f["file"]) + ".txt")]
    if notes:
        start = args.profile_from
        if start is None:
            seconds = [p["run second"] for p in summary.get("gamepad", []) if p.get("run second") is not None]
            start = (max(seconds) if seconds else 0.0) + 10.0
        work = work_per_frame(notes, start, args.profile_to)
        if work:
            summary["work per frame"] = work
    if settings.get("drive"):
        summary["driver"] = driver_lines(os.path.join(run_dir, "drive.log"))
        summary["difficulty_played"] = played_difficulty(os.path.join(run_dir, "drive.log"))
    with open(os.path.join(run_dir, "report.json"), "w") as f:
        json.dump({"settings": settings, "summary": summary, "frames": frames}, f, indent=1, sort_keys=True)
    text = report_text(settings, summary, frames)
    with open(os.path.join(run_dir, "report.txt"), "w") as f:
        f.write(text)
    print(text, end="")
    print("run.py: report in %s" % os.path.relpath(os.path.join(run_dir, "report.txt"), ROOT))
    for lock in [held_lock] + run_held:
        cache_unlock(lock)
    if failed:
        print("run.py: the run failed: the game's port could not be bound (port/online's line on standard error)")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
