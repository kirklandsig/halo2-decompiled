#!/usr/bin/env python3
"""port/menus/packs.py: the game's own map packs, from the search to a match and back, on packs made here.

    python3 port/menus/packs.py                      # every case, on the Linux program
    python3 port/menus/packs.py whole faults         # some of them
    python3 port/menus/packs.py --windows            # on the Windows program, under Wine
    python3 port/menus/packs.py whole --pictures     # and keep the newest picture of each script line, to look at

Each case makes its packs (made_packs.py) from the player's own maps in a folder of its own in build/menus/packs, starts
the program on a folder that has them, and plays by a scripted gamepad that waits for each screen: the menu's list, a
match, back, a second match. Then it holds the log, the levels that began and the maps the matches were played from
against what the game does with such a pack. The folder goes at the end, with the copies of the player's maps in it. The
logs stay, and so do the pictures of --pictures, which show the player's own game: delete them once you have looked. No
name of the player's maps is printed.

Start at main. It runs the functions in CASES. Most of them start one or two copies of the game (Copy) and hand them to
play, which waits for them.

It needs the program as port/link.py leaves it (--image), the player's own copy of the game in HALO2_PORT_DRIVE_D and
its executable in HALO2_PORT_XBE. Python 3, standard library only."""
import argparse
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import made_packs  # noqa: E402
from made_packs import HIDDEN, multiplayer_maps, patch, write  # noqa: E402
from runner import ROOT  # noqa: E402
from winplay.paths import wine_path  # noqa: E402
from winplay.wine import default_prefix, wine_environment  # noqa: E402

OUT = os.path.join(ROOT, "build", "menus", "packs")
FILE_NAME = "made_up_map"               # every made map's file
FIRST_ID = 70001                        # made-up maps' numbers, which no map of the disc has
NO_NUMBER = 0xffffffff
CUT = 100000                            # the bytes that several_faults takes off a file's end, in the middle of its last record
LISTED, FREE = 11, 38                   # the disc's maps that a new player's list shows, and the free places after them
PORT_BASES = 52100, 52200               # the two copies of a system link game (port/play/harness/network.py)
PICTURE_COLOR = 0x30, 0x60, 0xc0        # the one color of a made pack's picture
ROWS = " of %d: dpad-"                  # how the script's log tells the length of a list, as the focus moves in it
# a step that was made, and not one that still waits for its screen
STEP_RE = re.compile(r"^port runtime: gamepad script: [\d.]+ s \(line (\d+)\b(?!.*\bstill waits\b)")
LEVEL_RE = re.compile(r"^port runtime: gamepad script: [\d.]+ s: level \d+ began ")
# what no run may say, whatever its packs are
CRASHES = ("port runtime: the game crashed", "port windows: crash", "port link: missing")
# where the game keeps its copy of the multiplayer map it loaded last, on n:, and the place in the copy's header of the path
# that the map came from (map_copies.c)
CACHED_MAP, CACHED_PATH_AT, CACHED_PATH_BYTES = os.path.join("n", "cache003.map"), 0x20, 0x100

# ---------------------------------------------------------------------------------------------------------------------
# The scripts. Each step waits for its own screen (port/runtime/docs/gamepad_script.md; the screens' numbers
# are the source's). MENU leaves the game on its main menu.

MENU = """
screen:0x9     tap start-button     # the title
screen:0xa     focus 1              # choose profile: a new one
screen:0xa:1   tap a-button
screen:0xa7    tap start-button     # its offered name
maybe:0x14     tap a-button         # no account
"""
# the main menu's dialog when a pack was refused
DIALOG = """
screen:0x8     tap a-button         # something is wrong with the content: A closes it
"""
SPLIT_SCREEN = """
screen:0x6     focus 3              # the main menu: split screen
screen:0x6:3   tap a-button
screen:0x1e    tap a-button         # the sign-in
"""
# the same for two players, the second on the sign-in screen
SPLIT_SCREEN_TWO = """
screen:0x6     focus 3
screen:0x6:3   tap a-button
screen:0x1e    pad 2 tap a-button
screen:0xa     pad 2 focus 1
screen:0xa:1   pad 2 tap a-button
screen:0xa7    pad 2 tap start-button
screen:0x26    pad 2 tap b-button   # out of the new profile's settings
screen:0x1e    tap a-button
"""
SYSTEM_LINK = """
screen:0x6     focus 4              # the main menu: system link
screen:0x6:4   tap a-button
screen:0x1e    tap a-button         # the sign-in
"""
HOST = SYSTEM_LINK + """
screen:0xd     focus 1              # the games found: a new one
screen:0xd:1   tap a-button
players:2      mark                 # the other copy is in the lobby
"""
JOIN = SYSTEM_LINK + """
screen:0xd     focus 2              # the games found: the other copy's
screen:0xd:2   tap a-button
"""
# the maps' list with a row in focus, for as long as it takes to draw it, and back to the lobby. Copy finds the line whose
# picture it keeps by the comment at its end (picture_at): change that comment here and in the cases together
LOOK_AT_LIST = """
screen:0xe:1   tap dpad-right
screen:0xe:2   tap a-button
screen:0x17    focus 1
screen:0x17:1  tap a-button
screen:0xce    focus {row}          # the list's picture
+5             mark
screen:0xce    tap b-button
screen:0xe:2   tap dpad-left
"""
# from the lobby, its first entry (start) in focus, to a row of the maps and back
CHOOSE = """
screen:0xe:1   tap dpad-right       # the lobby: to the settings
screen:0xe:2   tap a-button
screen:0x17    focus 1              # the settings: the map
screen:0x17:1  tap a-button
screen:0xce    focus {row}          # the maps
screen:0xce:{row} tap a-button
screen:0xe:2   tap dpad-left        # the lobby again: back to start
"""
START = """
screen:0xe:1   tap a-button         # start
level          mark
"""
# a map that no copy can be made of: the lobby says so, and start does nothing
REFUSED = """
+8             mark
screen:0xe:1   tap a-button
+12            mark
"""
# one whose copy is good and that the game then does not load: back in the lobby, with the menu's dialog in front
GIVEN_UP = """
+3             mark
screen:0xe:1   tap a-button
screen:0x8     tap a-button
"""
# a while for every machine's copy of a map
COPIED = """
+15            mark
"""
# (the guest leaves the results with the host: a press of its own may come too late, or ask whether it wants to leave)
GUEST_PLAYS = """
level          mark
+60t           stick left 0 1
+120t          release
level          mark                 # the menu, once the host has ended the match
"""
# a match with a walk and a shot in it, ended from its pause screen. {ticks}: how long the walk goes on after the shot, in
# the game's ticks (30 a second); 195 ticks of the match come before that. {last}: the rows of the pause screen, four on one
# screen and five for a system link host
PLAY = """
+60t           stick left 0 1
+90t           stick right 0.4 0
+30t           down right-trigger
+15t           up right-trigger
+{ticks}t      release
+30t           tap start-button     # the pause screen: its last entry ends the game
screen:0xc3    focus {last}
screen:0xc3:{last} tap a-button
screen:0x7     focus 1              # really?
screen:0x7:1   tap a-button
screen:0x10    tap b-button         # the results
"""
# out of the lobby and out of the sign-in
LEAVE = """
screen:0xe     tap b-button
screen:0x1e    tap b-button
"""
# both players out of the lobby (each one's B is its own), and out of the sign-in
LEAVE_TWO = """
screen:0xe     pad 2 tap b-button
+3             tap b-button
screen:0x1e    tap b-button
"""
LAST = """
screen:0x6     tap dpad-down        # the main menu answers
"""


# ---------------------------------------------------------------------------------------------------------------------
# The packs

class Packs:
    """Makes the packs of one case. FOLDER is the case's own; its `data` stands for the player's copy of the game."""

    def __init__(self, folder, maps, xbe):
        self.folder, self.data = folder, os.path.join(folder, "data")
        self.maps = multiplayer_maps(maps)
        self.map = self.maps[0]
        self.map_files = {}             # {a map of the player's: its copy in the first pack that got it}
        os.makedirs(self.data)
        os.symlink(os.path.realpath(maps), os.path.join(self.data, "maps"))
        if xbe:
            os.symlink(os.path.realpath(xbe), os.path.join(self.data, "default.xbe"))

    def beside_maps(self, *names):
        return os.path.join(self.data, "content", *names)

    def on_drive_t(self, copy, *names):
        return os.path.join(self.folder, copy, "t", "content", *names)

    def put_map(self, folder, name=FILE_NAME, own_map=None):
        """Puts the map file NAME.map into a pack's FOLDER, from OWN_MAP or else the case's map. The first call for a map
        copies the player's file. Later calls link to that copy, so its bytes must stay as they are (changed_map makes a
        file of its own)."""
        path, own_map = os.path.join(folder, name + ".map"), own_map or self.map
        os.makedirs(folder, exist_ok=True)
        if own_map in self.map_files:
            os.link(self.map_files[own_map], path)
        else:
            own_file(own_map, path)
            self.map_files[own_map] = path

    def put(self, folder, number, order=0, flags=0, with_map=True, **faults):
        """Makes a pack with one map: FIRST_ID + NUMBER. ORDER is its place in the menu's list, in which a number below 0
        comes before the disc's maps. FLAGS and FAULTS go to patch (made_packs.py). Without WITH_MAP the pack gets no map
        file."""
        write(os.path.join(folder, "patch.lvl"),
              patch(FIRST_ID + number, FILE_NAME, "Pack map %d" % number, order, flags, **faults))
        if with_map:
            self.put_map(folder)

    def own_map(self, number):
        """The player's map that is the map NUMBER of a pack with several: another one for each of five."""
        return self.maps[number % min(5, len(self.maps))]

    def put_several(self, folder, numbers, bad=(), silent=(), **file):
        """A pack with several maps: FIRST_ID + each of NUMBERS, in their order in the menu's list before the disc's. BAD:
        those with a wrong sum; SILENT: those whose own files do not say their number; FILE: as write_several's."""
        made_packs.write_several(folder, [
            patch(FIRST_ID + number, several_name(number), "Pack map %d" % number, number - 100,
                  color=0xff000000 | several_color(number), good_sum=number not in bad) for number in numbers], **file)
        for number in numbers:
            if number in silent:
                self.put_renumbered(folder, number, NO_NUMBER)
            else:
                self.put_map(folder, several_name(number), self.own_map(number))

    def put_renumbered(self, folder, number, map_id):
        """The map NUMBER of a pack with several, in a file of its own that calls the map MAP_ID."""
        path = os.path.join(folder, several_name(number) + ".map")
        own_file(self.own_map(number), path)
        made_packs.renumber(path, map_id, number - 100)

    def put_reported(self, folder, numbers):
        """A pack with several maps as players have it. The game cannot read its patch_v3.lvl, and patch.lvl has the first
        map alone, so each map's own file has to say the number and the place in the list that put_several gives it."""
        made_packs.write_reported(folder, [
            patch(FIRST_ID + number, several_name(number), "Pack map %d" % number, number - 100) for number in numbers])
        for number in numbers:
            self.put_renumbered(folder, number, FIRST_ID + number)

    def changed_map(self, folder, change):
        """A map of its own for a pack, with CHANGE made to its file's handle."""
        path = os.path.join(folder, FILE_NAME + ".map")
        own_file(self.map, path)
        with open(path, "r+b") as f:
            change(f)


def own_file(player_map, path):
    """Copies a map of the player's to PATH as a file that can be changed there, also where the player's own cannot."""
    shutil.copyfile(player_map, path)
    os.chmod(path, 0o600)


def several_name(number):
    return "%s_%d" % (FILE_NAME, number)


def several_color(number):
    """The one color of the picture of such a pack's map, which nothing in the menus has: red, green and blue in one
    number."""
    return 0xc02010 + 0x1800 * number


def cut_short(f):
    f.truncate(os.fstat(f.fileno()).st_size // 2)


def other_version(f):
    f.seek(made_packs.VERSION_AT)
    f.write(struct.pack("<I", 9))


def other_build(f):
    f.seek(made_packs.BUILD_AT)
    f.write(b"99.01.01.00001".ljust(made_packs.BUILD_BYTES, b"\0"))


def other_shared(f):
    f.seek(made_packs.NEEDED_AT)
    f.write(b"\x11" * 24)


def damaged(f):
    middle = os.fstat(f.fileno()).st_size // 2
    f.seek(middle)
    byte = f.read(1)
    f.seek(middle)
    f.write(bytes([byte[0] ^ 0xff]))


# ---------------------------------------------------------------------------------------------------------------------
# One copy of the game

class Copy:
    """One run of the program: NAME's drives, script and log are in the case's folder."""

    def __init__(self, args, packs, name, script, network=(), picture_at=None):
        """Starts the program with SCRIPT. NETWORK: its network settings; without any the network is off. PICTURE_AT: the
        comment of a script's line. The last picture before the next line's step is in `picture`."""
        self.args, self.packs, self.name = args, packs, name
        self.picture, self.frame = b"", os.path.join(packs.folder, name + ".bmp")
        self.root, self.log = os.path.join(packs.folder, name), os.path.join(packs.folder, name + ".log")
        self.maps_played = []           # the path and the identity of each map the game has copied, as they come
        self.lines = [line for line in script.splitlines() if line.strip()]
        self.picture_line = None if picture_at is None else next(
            n for n, line in enumerate(self.lines, 1) if line.endswith(picture_at))
        os.makedirs(self.root, exist_ok=True)
        path = os.path.join(packs.folder, name + ".txt")
        write(path, ("\n".join(self.lines) + "\n").encode("ascii"))
        paths = {"HALO2_PORT_ROOT": self.root, "HALO2_PORT_DRIVE_D": packs.data, "HALO2_PORT_GAMEPAD_SCRIPT": path,
                 "HALO2_PORT_FRAME_FILE": self.frame}
        if os.environ.get("HALO2_PORT_XBE"):
            paths["HALO2_PORT_XBE"] = os.environ["HALO2_PORT_XBE"]
        plain = {"HALO2_PORT_DRAW_FRAMES": "1s", "HALO2_PORT_SOUND_OUTPUT": "off", "HALO2_PORT_WINDOW": "0"}
        plain.update(network or {"PORT_ONLINE_ADDRESS": "off"})
        if args.windows:
            env = wine_environment(default_prefix())
            env.update({key: wine_path(value) for key, value in paths.items()})
            plain["HALO2_PORT_WINDOWS_SECONDS"] = str(args.most + 30)
        else:
            env = {key: value for key, value in os.environ.items()
                   if key not in ("DISPLAY", "WAYLAND_DISPLAY") and not key.startswith(("HALO2_PORT_", "PORT_ONLINE_"))}
            env.update(paths)
        env.update(plain)
        with open(self.log, "w") as log:
            self.process = subprocess.Popen((["wine"] if args.windows else []) + [os.path.abspath(args.image)], env=env,
                                            cwd=self.root, stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                                            start_new_session=True)

    def said(self):
        with open(self.log, errors="replace") as log:
            return log.read().replace("\r", "").splitlines()

    def step(self):
        """The last line of the script that was made."""
        made = [int(m.group(1)) for m in map(STEP_RE.match, self.said()) if m]
        return max(made, default=0)

    def running(self):
        return self.process.poll() is None

    def end(self):
        if self.running():
            self.process.send_signal(signal.SIGINT)
            try:
                self.process.wait(60)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()

    def look(self):
        """Notes the map that the game has copied, and keeps the newest picture where one is wanted."""
        played = self.played_from(), made_packs.identity(self.copied())
        if played[0] and played not in self.maps_played[-1:]:
            self.maps_played.append(played)
        if not os.path.exists(self.frame):
            return
        step = self.step()
        if self.picture_line == step:
            with open(self.frame, "rb") as f:
                self.picture = f.read()
        if self.args.pictures:
            folder = os.path.join(OUT, "pictures")
            os.makedirs(folder, exist_ok=True)
            shutil.copyfile(self.frame, os.path.join(folder, "%s-line-%03d.bmp" % (self.name, step)))

    def copied(self):
        """The header of the multiplayer map that the game copied last, or nothing."""
        try:
            with open(os.path.join(self.root, CACHED_MAP), "rb") as f:
                return f.read(made_packs.HEADER_BYTES)
        except OSError:
            return b""

    def played_from(self):
        """The path on the game's drives that the multiplayer map copied last came from, or "" when there is no copy."""
        path = self.copied()[CACHED_PATH_AT:CACHED_PATH_AT + CACHED_PATH_BYTES]
        return path.split(b"\0")[0].decode("ascii", "replace")


def play(args, copies):
    """Waits until each copy has made its last step, and a little longer, then ends them all. Returns the faults of the
    runs, an empty list when there are none."""
    until, faults = time.monotonic() + args.most, []
    try:
        while any(copy.step() < len(copy.lines) for copy in copies):
            ended = [copy for copy in copies if not copy.running()]
            if ended or time.monotonic() > until:
                faults += ["%s: the program ended, status %s, at line %d of its script" % (
                    copy.name, copy.process.returncode, copy.step()) for copy in ended]
                faults += ["%s: %d s were not enough; it waits after line %d of its script (%s)" % (
                    copy.name, args.most, copy.step(), copy.lines[min(copy.step(), len(copy.lines) - 1)])
                    for copy in copies if copy not in ended and copy.step() < len(copy.lines)]
                break
            for copy in copies:
                copy.look()
            time.sleep(0.5)
        time.sleep(5)
        faults += ["%s: the program ended, status %s" % (copy.name, copy.process.returncode)
                   for copy in copies if not copy.running() and not faults]
    finally:
        for copy in copies:
            copy.end()
    for copy in copies:
        faults += ["%s: %s" % (copy.name, line[:160]) for line in copy.said() if any(word in line for word in CRASHES)]
    return faults


def shows(picture, color):
    """Whether a good part of a picture, a 32-bit bitmap's bytes, has COLOR or one very near it: more than 5000 points
    that are less than 12 away from it in red, in green and in blue. A bitmap's headers have 54 bytes, and the number at
    byte 10 says where its points begin."""
    if len(picture) < 54:
        return False
    pixels = picture[struct.unpack_from("<I", picture, 10)[0]:]
    near = sum(1 for at in range(0, len(pixels) - 3, 4)
               if all(abs(pixels[at + 2 - i] - color[i]) < 12 for i in range(3)))
    return near > 5000


# ---------------------------------------------------------------------------------------------------------------------
# The cases. Each gives the faults it found. main prints a case's docstring beside its result.

def pack_path(number, name=FILE_NAME):
    return "t:\\content\\%08x\\%s.map" % (FIRST_ID + number, name)


def wrong_unless(good, words):
    return [] if good else [words]


def match_faults(copy, matches, path, given_up=0):
    """Returns the faults of COPY, an empty list when MATCHES matches began and the last one was played from the map at
    PATH. GIVEN_UP: how many did not begin, for want of a map the game can load. The menu is a level too: first of all,
    after each match and after each of those."""
    began = sum(1 for line in copy.said() if LEVEL_RE.match(line))
    expected = 1 + 2 * matches + given_up
    return (wrong_unless(began == expected, "%s: %d levels began, the menus among them, not %d" % (
                copy.name, began, expected)) +
            wrong_unless(copy.played_from().startswith(path), "%s: the last map was played from %s" % (
                copy.name, "another place" if copy.played_from() else "no copy")))


def several_match_faults(copy, packs, *numbers):
    """Returns the faults of COPY, an empty list when it played a match on each of the maps NUMBERS of a pack with several,
    one after the other, each from the map's own file."""
    wanted = []
    for number in numbers:
        with open(packs.own_map(number), "rb") as f:
            wanted.append((pack_path(number, several_name(number)), made_packs.identity(f.read(made_packs.HEADER_BYTES))))
    return match_faults(copy, len(numbers), wanted[-1][0]) + wrong_unless(
        [one for one in copy.maps_played if one in wanted] == wanted, "%s: not each match was on its own map" % copy.name)


def missing_from_log(copy, *words):
    """Returns a fault for each of WORDS that COPY's log does not have."""
    log = "\n".join(copy.said())
    return ["%s: the log does not say: %s" % (copy.name, one) for one in words if one not in log]


def look(args, packs):
    """the look at the player's files that comes before a game, on a good pack: it ends well and says what it found"""
    packs.put(packs.beside_maps("pack"), 0)
    copy = Copy(args, packs, "look", "", {"HALO2_PORT_DATA_CHECK": "1"})
    status = copy.process.wait(60)
    return wrong_unless(status == 0, "look: the program ended with status %d" % status) + missing_from_log(
        copy, "1 found with 1 map, 1 of them good.")


def whole(args, packs):
    """a good pack beside the maps folder, in a folder with dots and spaces in its name: two matches for two players"""
    packs.put(packs.beside_maps("Pack 1.0 (made here)"), 0, order=-10)
    copy = Copy(args, packs, "whole", MENU + SPLIT_SCREEN_TWO + LOOK_AT_LIST.format(row=1) + CHOOSE.format(row=1) +
                START + PLAY.format(ticks=1800, last=4) + START + PLAY.format(ticks=300, last=4) + LEAVE_TWO + LAST,
                picture_at="the list's picture")
    found = play(args, [copy]) + match_faults(copy, 2, pack_path(0))
    found += missing_from_log(copy, "1 found with 1 map, 1 of them good.", ROWS % (LISTED + 1))
    return found + wrong_unless(shows(copy.picture, PICTURE_COLOR), "whole: the list lacks the pack's own picture")


def several(args, packs):
    """a pack with five maps and one with two, a record for each: all in the list with their pictures, a match on the
    second and, by way of the main menu, one on the fifth"""
    packs.put_several(packs.beside_maps("4d53006400000003"), range(5))
    packs.put_several(packs.beside_maps("4d53006400000004"), (5, 6))
    copy = Copy(args, packs, "several", MENU + SPLIT_SCREEN + CHOOSE.format(row=2) + START + PLAY.format(ticks=300, last=4) +
                LEAVE + SPLIT_SCREEN + LOOK_AT_LIST.format(row=5) + CHOOSE.format(row=5) + START +
                PLAY.format(ticks=300, last=4) + LEAVE + LAST, picture_at="the list's picture")
    found = play(args, [copy]) + several_match_faults(copy, packs, 1, 4)
    found += missing_from_log(copy, "2 found with 7 maps, 7 of them good.", "(space for 5 records and 0 extra bytes)",
                  "(space for 2 records and 0 extra bytes)", ROWS % (LISTED + 7))
    color = several_color(4)
    return found + wrong_unless(shows(copy.picture, (color >> 16, color >> 8 & 255, color & 255)),
                                "several: the list lacks the fifth map's own picture")


def several_reported(args, packs):
    """a pack with five maps whose patch_v3.lvl is in a form that the game does not know, in the lengths that a player told
    of: the first map by patch.lvl, the others by what their own files say. A match on the second and one on the fifth"""
    packs.put_reported(packs.beside_maps("4d53006400000003"), range(5))
    copy = Copy(args, packs, "several-reported", MENU + SPLIT_SCREEN + CHOOSE.format(row=2) + START +
                PLAY.format(ticks=300, last=4) + CHOOSE.format(row=5) + START + PLAY.format(ticks=300, last=4) + LEAVE + LAST)
    file_bytes = made_packs.REPORTED_HEAD + 5 * made_packs.REPORTED_ENTRY
    return play(args, [copy]) + several_match_faults(copy, packs, 1, 4) + missing_from_log(
        copy, "1 found with 5 maps, 5 of them good.", "patch_v3.lvl has %d bytes" % file_bytes,
        "No matching checksum (type 3, kind 3)", ROWS % (LISTED + 5),
        *("Used the map file for the menu entry (map %d). Compared menu data" % (FIRST_ID + number) for number in range(1, 5)))


def several_faults(args, packs):
    """packs with several maps: bytes in front of the first record, a bad record between two good ones, a file cut in the
    middle of a record. The two maps without a good record do not say their number themselves. The menu says so once, and
    the maps whose records are good are played"""
    whole_patch, left = made_packs.PATCH_BYTES, made_packs.PATCH_BYTES - CUT
    packs.put_several(packs.beside_maps("bytes in front"), (0, 1), front=b"\x02\0\0\0" + b"\x11" * 18)
    packs.put_several(packs.beside_maps("one bad record"), (2, 3, 4), bad=(3,), silent=(3,))
    packs.put_several(packs.beside_maps("the file cut"), (5, 6), silent=(6,), cut=CUT)
    copy = Copy(args, packs, "several-faults", MENU + DIALOG + SPLIT_SCREEN + CHOOSE.format(row=2) + START +
                PLAY.format(ticks=60, last=4) + CHOOSE.format(row=4) + START + PLAY.format(ticks=60, last=4))
    return play(args, [copy]) + several_match_faults(copy, packs, 1, 4) + missing_from_log(
        copy, "3 found with 5 maps, 5 of them good. Something is wrong with 2 of the packs", ROWS % (LISTED + 5),
        "byte 0, 22 bytes). Too short for a record (type 2,",
        "byte %d, %d bytes). No matching checksum (type 2, kind 1)" % (whole_patch, whole_patch),
        "byte %d, %d bytes). Too short for a record (type 2, kind 1)" % (whole_patch, left),
        "the map number is missing or invalid. Left out")


def replaced(args, packs):
    """another map put in the place of a pack's, between two starts: the game must not play its copy of the old one"""
    folder = packs.beside_maps("pack")
    script = MENU + SPLIT_SCREEN + CHOOSE.format(row=1) + START + PLAY.format(ticks=60, last=4)
    faults, made = [], []
    for number, own_map in enumerate(packs.maps[:2]):
        shutil.rmtree(folder, ignore_errors=True)
        packs.map, packs.map_files = own_map, {}
        packs.put(folder, 0, order=-10)
        copy = Copy(args, packs, "replaced", script)
        faults += play(args, [copy]) + match_faults(copy, 1, pack_path(0))
        with open(own_map, "rb") as f:
            made.append(made_packs.identity(f.read(made_packs.HEADER_BYTES)))
        faults += wrong_unless(made_packs.identity(copy.copied()) == made[number],
                               "replaced: start %d did not play the map that is in the pack" % (number + 1))
    return faults + wrong_unless(made[0] != made[1], "replaced: the two maps cannot be told apart")


def put_faults(packs):
    """One pack for each fault, by the row its map has in the list, and two good ones: one that the list hides, and one
    unpacked a folder deeper. Their places are before the disc's maps."""
    write(packs.beside_maps("no patch", "readme.txt"), b"nothing here")
    packs.put(packs.beside_maps("wrong sum"), 20, good_sum=False, with_map=False)
    packs.put(packs.beside_maps("map missing"), 1, order=-80, with_map=False)
    for number, name, change in ((2, "cut short", cut_short), (3, "other version", other_version),
                                 (4, "other shared files", other_shared), (5, "damaged", damaged),
                                 (6, "other build", other_build)):
        packs.put(packs.beside_maps(name), number, order=-80 + number, with_map=False)
        packs.changed_map(packs.beside_maps(name), change)
    packs.put(packs.beside_maps("hidden"), 7, order=-20, flags=HIDDEN)
    packs.put(packs.beside_maps("bundle", "inner pack"), 8, order=-10)
    os.makedirs(packs.beside_maps("bundle", "pictures"))


def faulty(args, packs):
    """packs with a fault each, one that the list hides and one a folder deeper: the menu says so once, the lobby starts
    none of the bad maps, one of another build ends back in the lobby, and the good one is played"""
    put_faults(packs)
    script = MENU + DIALOG + SPLIT_SCREEN
    for row in range(1, 6):
        script += CHOOSE.format(row=row) + REFUSED
    script += CHOOSE.format(row=6) + GIVEN_UP + CHOOSE.format(row=7) + START + PLAY.format(ticks=300, last=4)
    copy = Copy(args, packs, "faults", script)
    return play(args, [copy]) + match_faults(copy, 1, pack_path(8), given_up=1) + missing_from_log(
        copy, "10 found with 8 maps, 3 of them good. The menu hides 1 until", ROWS % (LISTED + 7),
        "Something is wrong with 2 of the packs", "(incomplete, expected", "The listed map file is missing from this folder.",
        "no patch.lvl or patch_v3.lvl found", "Made for a different build of the game", " than your copy.",
        "Map version 9 (expected 8)", "%d bytes). No matching checksum (type 2, kind 1)" % made_packs.PATCH_BYTES,
        "the map of a map pack is missing", "the map of a map pack is cut short",
        "the map of a map pack has an invalid map header", "the map of a map pack is damaged",
        "the map of a map pack was made for other shared map files")


def sixty(args, packs):
    """sixty good packs: the menu takes as many as it has places for and says that something is wrong"""
    for number in range(60):
        packs.put(packs.beside_maps("pack %02d" % number), number, order=number - 100)
    copy = Copy(args, packs, "sixty", MENU + DIALOG + SPLIT_SCREEN + CHOOSE.format(row=FREE) + START +
                PLAY.format(ticks=300, last=4))
    return play(args, [copy]) + match_faults(copy, 1, pack_path(FREE - 1)) + missing_from_log(
        copy, "60 found with 60 maps, 60 of them good. The menu has %d places for them, and none for %d." % (FREE, 60 - FREE),
        ROWS % (LISTED + FREE))


def link_copies(args, packs, host, guest):
    """Two copies on this machine's own address, the host first."""
    def network(own, other):
        return {"PORT_ONLINE_ADDRESS": "127.0.0.1", "PORT_ONLINE_PORT_BASE": str(own),
                "PORT_ONLINE_LINK_BASES": str(other)}
    return [Copy(args, packs, "host", MENU + HOST + host, network(*PORT_BASES)),
            Copy(args, packs, "guest", MENU + JOIN + guest, network(*reversed(PORT_BASES)))]


def link(args, packs):
    """system link with the same pack on both, in folders of different names and places"""
    packs.put(packs.on_drive_t("host", "The host's pack 2.0"), 0, order=-10)
    packs.put(packs.on_drive_t("guest", "unpacked", "42"), 0, order=-10)
    copies = link_copies(args, packs, CHOOSE.format(row=1) + COPIED + START + PLAY.format(ticks=900, last=5),
                         GUEST_PLAYS)
    return play(args, copies) + [fault for copy in copies for fault in match_faults(copy, 1, pack_path(0))]


def link_several(args, packs):
    """system link with the same pack of five maps on both, in folders of different names: a match on the second map, and
    one on the fifth"""
    packs.put_several(packs.on_drive_t("host", "The host's pack 2.0"), range(5))
    packs.put_several(packs.on_drive_t("guest", "unpacked", "42"), range(5))
    copies = link_copies(args, packs, "".join(CHOOSE.format(row=row) + COPIED + START + PLAY.format(ticks=300, last=5)
                                              for row in (2, 5)), GUEST_PLAYS * 2)
    return play(args, copies) + [fault for copy in copies for fault in several_match_faults(copy, packs, 1, 4)]


def link_lacking(args, packs):
    """system link with the pack on the host alone: no match on it, and one on a map of the disc"""
    packs.put(packs.on_drive_t("host", "pack"), 0, order=-10)
    copies = link_copies(args, packs, CHOOSE.format(row=1) + REFUSED + CHOOSE.format(row=2) + COPIED + START +
                         PLAY.format(ticks=900, last=5), GUEST_PLAYS)
    return play(args, copies) + [fault for copy in copies for fault in match_faults(copy, 1, "d:\\maps\\")] + missing_from_log(
        copies[1], "the map of a map pack is missing", "Everybody in a system link match needs the same pack")


CASES = {"look": look, "whole": whole, "several": several, "several-reported": several_reported,
         "several-faults": several_faults, "replaced": replaced, "faults": faulty, "sixty": sixty,
         "link": link, "link-several": link_several, "link-lacking": link_lacking}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("cases", nargs="*", metavar="case", help="which (all): " + ", ".join(CASES))
    ap.add_argument("--windows", action="store_true", help="the Windows program, under Wine")
    ap.add_argument("--image", help="the program (the one of port/link.py's tag link)")
    ap.add_argument("--most", type=int, default=1500, metavar="SECONDS", help="the longest one case may take (1500)")
    ap.add_argument("--pictures", action="store_true", help="keep each step's newest picture in build/menus/packs")
    args = ap.parse_args(argv)
    built = os.path.join(ROOT, "build", "port", "link")
    args.image = args.image or os.path.join(built, "windows/image-msvcrt.exe" if args.windows else "image-run.elf")
    data = os.environ.get("HALO2_PORT_DRIVE_D")
    unknown = [name for name in args.cases if name not in CASES]
    if unknown:
        ap.error("no case " + ", ".join(unknown))
    if not data:
        ap.error("HALO2_PORT_DRIVE_D names no copy of the game")
    if not os.path.exists(args.image):
        ap.error("no program at " + args.image)
    os.makedirs(OUT, exist_ok=True)
    wrong = 0
    for name in args.cases or CASES:
        began = time.monotonic()
        folder = tempfile.mkdtemp(prefix="scratch-", dir=OUT)
        try:
            faults = CASES[name](args, Packs(folder, os.path.join(data, "maps"), os.environ.get("HALO2_PORT_XBE")))
            for log in sorted(os.listdir(folder)):
                if log.endswith(".log"):
                    shutil.copyfile(os.path.join(folder, log), os.path.join(OUT, log))
        finally:
            shutil.rmtree(folder, ignore_errors=True)
        wrong += bool(faults)
        print("%s: %s (%d s; %s)" % (name, "NOT as on the console" if faults else "good", time.monotonic() - began,
                                     " ".join(CASES[name].__doc__.split())), flush=True)
        for fault in faults:
            print("  " + fault, flush=True)
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
