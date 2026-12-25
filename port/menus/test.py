#!/usr/bin/env python3
"""port/menus/test.py: checks port/menus's gamepad scripts and runner
without the game's data.

    python3 port/menus/test.py            # every check
    python3 port/menus/test.py -k table   # the checks whose name has 'table'

The checks: the scripts keep the rules of README.md's "Writing a path", every row
they name is one of its list's, and the copies of a game keep the order their
steps need, with the game source's rules they stand on; every offset the runner
reads is where the source puts it under the console's layout (clang, skipped
when it is missing), and every value is read right out of a stand-in's memory;
the runner's commands, its copies of the scripts (paces, slacks, holds) and its
tables, from whole passes against stand-ins for port/play, port/winplay and the
game (32-bit programs built with clang); the guard's stops and the gate; that a
path is called good, and the runner ends with status 0, only when all of it went
as its script is written, and that no game is left running; the measurements of
a player's settings, the saves, the pictures and the frames of a press, each
against made-up ones with a known answer; the whole set with a stand-in for the
runner; and every screen the source names is on some path or in the README's
list of those that are not.
Nothing here reads the game's data: every HALO2_PORT_DRIVE_* setting is
cleared first. Python 3, standard library only; scratch files go to a
temporary folder under build/menus.
"""

import argparse
import contextlib
import glob
import importlib.util
import io
import itertools
import json
import math
import multiprocessing
import multiprocessing.pool
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import textwrap
import time
import traceback
import types
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True  # no __pycache__ left in port/menus
import frames as counting  # noqa: E402  (port/menus/frames.py)
import run as menus  # noqa: E402  (port/menus/run.py)
import pictures  # noqa: E402  (port/menus/pictures.py)
import saves as keeping  # noqa: E402  (port/menus/saves.py)
import films as showing  # noqa: E402  (port/menus/films.py)
import opening  # noqa: E402  (port/menus/opening.py)
import games as playing  # noqa: E402  (port/menus/games.py)
import settings as measuring  # noqa: E402  (port/menus/settings.py)
import windows  # noqa: E402  (port/menus/windows.py)
from winplay import image as winplay_image  # noqa: E402

for _name in list(os.environ):
    if _name.startswith("HALO2_PORT_DRIVE_"):
        del os.environ[_name]
# (nor writes into the player's folder, whatever a check starts)
os.environ["HALO2_PORT_ROOT"] = os.path.join(ROOT, "build", "menus", "test-root")

PLAY = menus.load_play_run()


def load_set():
    """port/menus/set.py as a module (its name is a builtin's, so it is not
    imported by it)."""
    spec = importlib.util.spec_from_file_location("menus_set", os.path.join(HERE, "set.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


CHECKS = []


def refuse_forms(read_script, path, forms):
    """READ_SCRIPT's steps and problems for PATH with every line whose
    action word is in FORMS refused, as a reader that knows none of them
    does ("no action this script knows")."""
    with open(path) as f:
        lines = f.read().split("\n")
    refused = []
    for i, line in enumerate(lines):
        words = line.split("#")[0].split()
        if len(words) >= 2 and words[1] in forms:
            refused.append((i + 1, "no action this script knows"))
            lines[i] = "# " + line
    fd, tmp = tempfile.mkstemp(suffix=".txt", prefix="menus-test-reader-")
    try:
        with os.fdopen(fd, "w") as f:
            f.write("\n".join(lines))
        steps, problems = read_script(tmp)
    finally:
        os.unlink(tmp)
    return steps, sorted(list(problems) + refused)


class OlderReader(object):
    """port/play/run.py's reader knowing no pad word and, unless KNOWS_TAP,
    no tap, as a harness from another tree may: the reader of this tree with those lines
    refused; with KNOWS_TAP its tap lines read here, as the newer reader
    reads them, whatever this tree's reader knows."""

    def __init__(self, knows_tap=False):
        self.BUTTONS = PLAY.BUTTONS
        self.knows_tap = knows_tap

    def read_script(self, path):
        if not self.knows_tap:
            return refuse_forms(PLAY.read_script, path, ("tap", "pad"))
        taps, problems = [], []
        with open(path) as f:
            lines = f.read().split("\n")
        for i, line in enumerate(lines):
            text, _, note = line.partition("#")
            words = text.split()
            if len(words) >= 2 and words[1] == "tap":
                if len(words) == 3 and words[2] in self.BUTTONS:
                    taps.append({"line": i + 1, "time": float(words[0]), "clock": "seconds", "action": "tap",
                                 "words": words[2:], "note": note.strip()})
                else:
                    problems.append((i + 1, "a button the game does not name"))
                lines[i] = "# " + line
        fd, tmp = tempfile.mkstemp(suffix=".txt", prefix="menus-test-reader-")
        try:
            with os.fdopen(fd, "w") as f:
                f.write("\n".join(lines))
            steps, more = refuse_forms(PLAY.read_script, tmp, ("pad",))
        finally:
            os.unlink(tmp)
        return sorted(list(steps) + taps, key=lambda x: x["line"]), sorted(problems + list(more))


# the same as a module file for the runner's --reader (a subprocess)
OLDER_READER = textwrap.dedent("""\
    # a stand-in for port/play/run.py's script reader that knows no tap and
    # no pad word (port/play's reader with those lines refused)
    import importlib.util, os, sys, tempfile
    sys.dont_write_bytecode = True
    _spec = importlib.util.spec_from_file_location("menus_test_real_play", %r)
    _real = importlib.util.module_from_spec(_spec)
    _spec.loader.exec_module(_real)
    BUTTONS = _real.BUTTONS
    def read_script(path):
        with open(path) as f:
            lines = f.read().split("\\n")
        refused = []
        for i, line in enumerate(lines):
            words = line.split("#")[0].split()
            if len(words) >= 2 and words[1] in ("tap", "pad"):
                refused.append((i + 1, "no action this script knows"))
                lines[i] = "# " + line
        fd, tmp = tempfile.mkstemp(suffix=".txt", prefix="menus-test-reader-")
        try:
            with os.fdopen(fd, "w") as f:
                f.write("\\n".join(lines))
            steps, problems = _real.read_script(tmp)
        finally:
            os.unlink(tmp)
        return steps, sorted(list(problems) + refused)
""")


def runtime_file(d, knows_pad):
    """A stand-in for the runtime's gamepad script source, with the pad
    word or without; its path."""
    path = os.path.join(d, "gamepad_script%s.c" % ("" if knows_pad else "_old"))
    with open(path, "w") as f:
        f.write("/* a stand-in */\nint pad_word(const char *w) { return %s; }\n" % (
            'strcmp(w, "pad") == 0' if knows_pad else "0"))
    return path


def older_reader_file(d):
    """OLDER_READER written in D; its path."""
    path = os.path.join(d, "older_reader.py")
    with open(path, "w") as f:
        f.write(OLDER_READER % menus.PLAY_RUN)
    return path


def check(fn):
    CHECKS.append(fn)
    return fn


class Skip(Exception):
    pass


def not_built(clang, p):
    """A stand-in clang could not build (P, its run): a reason to skip only
    where it builds no 32-bit program at all; on a machine where it does, the
    stand-in is wrong and its check fails."""
    with tempfile.TemporaryDirectory() as d:
        src = os.path.join(d, "least.c")
        with open(src, "w") as f:
            f.write("#include <unistd.h>\nint main(void) { return 0; }\n")
        least = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", os.path.join(d, "least"), src],
                               capture_output=True, text=True)
    if least.returncode:
        raise Skip("clang cannot build a 32-bit program here: %s" % least.stderr.strip()[-200:])
    raise AssertionError("the stand-in does not build: %s" % p.stderr.strip()[-600:])


def scripts():
    paths = menus.script_paths([])
    assert paths, "port/menus/scripts has no script"
    return paths


def presses(steps):
    """A script's presses and taps (a d-pad move is a tap)."""
    return [s for s in steps if s["action"] in ("press", "tap")]


def steps_of(path):
    """A script's steps as the runner reads them (its taps, and the rest
    with port/play's reader)."""
    steps, problems = menus.read_steps(PLAY, path)
    assert not problems, "%s: %s" % (os.path.basename(path), problems)
    return steps


@check
def scripts_read():
    for path in scripts():
        steps, problems = menus.check_script(PLAY, path)
        assert not problems, "%s: %s" % (os.path.basename(path), problems)
        assert steps, "%s has no step" % os.path.basename(path)


@check
def scripts_start_with_the_presses_to_the_main_menu():
    """Each script opens with the presses of one of port/play's scripts to the
    main menu: campaign-timed.txt's, or campaign-slow.txt's for a busy machine,
    the same buttons at the same times, except that the first may come
    later: a first press before the title screen is up is lost (it
    comes at 6 to 12 s), and it must leave a screen change's 25 s
    before the second. A script that starts the game again on kept saves
    (--saves) has the first two only: a saved profile needs no name; one
    whose newest save is damaged (--saves-harm) only the first. One that
    starts on kept saves without preferences (--preferences reset) finds the
    list on its first entry, a new profile, so a move down comes where the
    second press would, and the second press 12 s after it."""
    prefixes = []
    for lane3 in ("campaign-timed.txt", "campaign-slow.txt"):
        steps, problems = PLAY.read_script(os.path.join(ROOT, "port", "play", "scripts", lane3))
        assert not problems
        prefixes.append([(s["time"], s["words"][0]) for s in presses(steps)][:3])
    for path in scripts():
        own = [(s["time"], s["words"][0]) for s in presses(steps_of(path))][:3]
        settings, _ = menus.script_settings(path)
        need = 1 if "--saves-harm" in settings else 2 if "--saves" in settings or "--saves-given" in settings else 3
        if need == 2 and settings.get("--preferences") == ["reset"]:
            assert own[1][1] == "dpad-down" and own[2] == (own[1][0] + 12, "a-button"), "%s: %s" % (path, own)
            own = [own[0], (own[1][0], "a-button")]
        own = own[:need]
        second = [s["time"] for s in presses(steps_of(path))][1]
        ok = any(len(own) == need and own[1:] == p[1:need] and own[0][1] == p[0][1] and p[0][0] <= own[0][0]
                 <= second - 25 for p in prefixes)
        assert ok, "%s does not start with port/play's presses to the main menu: %s" % (os.path.basename(path), own)


# The lists the menus' screens show, by screen: the name the game source makes
# the list with, the rows it has here, and what holds the rows below the room
# it is made with (None: every place is used). A new profile's colours and
# emblems are picked at random (src/player_profile_storage.cpp), so no script
# can name the row those lists open on (RANDOM_ROWS)
LISTS = {
    0x6: ("main menu list", 5, None), 0x7: ("error ok/cancel list", 2, None), 0x13: ("settings list", 2, None),
    0x17: ("squad setting list", 4, "a custom game's four of the ten"),
    0x19: ("squad privacy setting list", 2, "two of three with no online service"),
    0x26: ("player profile edit list", 6, None), 0x27: ("controller settings edit list", 6, None),
    0x28: ("button settings edit list", 4, None), 0x29: ("thumbstick settings edit list", 4, None),
    0x2a: ("look sensitivity settings edit list", 10, None), 0x2b: ("invert look settings edit list", 2, None),
    0x2c: ("auto level settings edit list", 2, None), 0x2d: ("handicap settings edit list", 4, None),
    0x2f: ("multiplayer settings edit list", 7, None), 0x31: ("choose emblem list", 64, None),
    0x32: ("choose player color list", 18, None), 0x34: ("choose model list", 2, None),
    0x36: ("voice mask list", 2, None), 0x37: ("voice through tv list", 4, None),
    0x3a: ("xbox live appear offline list", 2, None), 0xb2: ("variant editing options list", 6, None),
    0xb7: ("vibration settings edit list", 2, None), 0xc2: ("actions list", 3, None),
    0xc8: ("mp controller settings game list", 6, None), 0xe9: ("choose emblem list", 32, "the second emblem's 32 of 64"),
    0xf2: ("subtitle setting list", 3, None),
    0x3c: ("game engine variant category list", 7, "seven of nine"),
    0xcf: ("game engine variant category list", 7, "seven of nine")}

RANDOM_ROWS = (0x31, 0x32, 0xe9)


@check
def rows_named_fit_the_lists():
    """A step's row is one of its list's; the lists of LISTS have
    the rows the game source makes them with; and between two presses of one
    pad on one of them the row follows a tap: up or down moves it by one and
    wraps round the list's ends."""
    made = {}
    for path in glob.glob(os.path.join(ROOT, "src", "*.cpp")):
        with open(path, encoding="latin-1") as f:
            for name, room in re.findall(r'user_interface_data_new\("([^"]+)", (\w+),', f.read()):
                made.setdefault(name, set()).add(room)
    for screen, (name, rows, why) in LISTS.items():
        assert name in made and len(made[name]) == 1, (hex(screen), name, made.get(name))
        room = int(made[name].copy().pop(), 0)
        assert room == rows if why is None else room > rows, (hex(screen), name, room, rows)
    named = 0
    for path in scripts():
        before = {}
        lists = dict(LISTS)
        if menus.CAMPAIGN in menus.script_settings(path)[0]:
            lists[0x17] = (LISTS[0x17][0], 3, "a campaign lobby's three")
        for s in presses(steps_of(path)):
            where = "%s line %d" % (os.path.basename(path), s["line"])
            screen, row = menus.expected_screen(s["note"]), menus.expected_row(s["note"])
            pad, button = s.get("pad", 1), s["words"][0]
            if row:
                named += 1
                assert screen not in RANDOM_ROWS or row[0] is None, "%s names a row picked at random" % where
                assert row[0] is None or row[1] is None or 0 <= row[0] <= row[1], where
                if screen in lists and row[1] is not None:
                    assert row[1] == lists[screen][1], "%s: %s has %d rows, not %d" % (
                        where, lists[screen][0], lists[screen][1], row[1])
                last = before.get(pad)
                if last and last[0] == screen and last[1] and None not in last[1] + row and last[1][1] == row[1] and \
                        last[2] in ("dpad-up", "dpad-down") and screen in LISTS:
                    want = (last[1][0] - 1 + (1 if last[2] == "dpad-down" else -1)) % row[1] + 1
                    assert row[0] == want, "%s: %s from row %d of %d leads to row %d, not %d" % (
                        where, last[2], last[1][0], row[1], want, row[0])
            before[pad] = (screen, row, button)
    assert named, "no script names a row"


@check
def scripts_never_choose_the_campaign():
    """On the main menu (screen 6) the campaign is the first entry and has
    the focus when the menu opens: an A or start there before any d-pad move
    would choose it. Only a script with --campaign does, and each of those
    does: no other lands on a screen of the campaign's."""
    campaign = [path for path in scripts() if menus.CAMPAIGN in menus.script_settings(path)[0]]
    others = [path for path in scripts() if path not in campaign]
    for path in scripts():
        met = set(menus.expected_screen(s["note"]) for s in steps_of(path)) & set(menus.GUARD_SCREENS)
        assert bool(met) == (path in campaign), (os.path.basename(path), sorted(met))
    for path in others:
        moved = False
        for s in presses(steps_of(path)):
            if menus.expected_screen(s["note"]) != 6:
                continue
            button = s["words"][0]
            if button in ("dpad-up", "dpad-down"):
                moved = True
            if button in ("a-button", "start-button"):
                assert moved, "%s line %d chooses the campaign" % (os.path.basename(path), s["line"])
    # the focus itself: the menu's five entries wrap, a choice
    # is kept in the current preferences by c_main_menu_list::handle_item and
    # the menu selects it when it shows again (c_main_menu_screen::on_loaded), so
    # after B back from the settings the focus is on the settings, not on
    # the campaign: no A or start may come with the focus on entry 0
    with open(os.path.join(ROOT, "src", "main_menu.cpp")) as f:
        source = f.read()
    again = source[source.index("void c_main_menu_screen::on_loaded()"):]
    again = again[:again.index("\n}")]
    last_item = "global_preferences_globals.current.last_main_menu_item"
    assert f"list.select_item((short){last_item});" in again, again
    assert re.search(r"long index = \*item & 0xffff;\s*" + re.escape(last_item) + " = index;", source)
    chosen = 0
    for path in others:
        focus = 0
        for s in presses(steps_of(path)):
            if menus.expected_screen(s["note"]) != 6:
                continue
            button = s["words"][0]
            if button == "dpad-up":
                focus = (focus - 1) % 5
            elif button == "dpad-down":
                focus = (focus + 1) % 5
            elif button in ("a-button", "start-button"):
                assert focus != 0, "%s line %d: A with the main menu's focus on the campaign" % (
                    os.path.basename(path), s["line"])
                chosen += 1
    assert chosen >= len(others) - 2, chosen


def lobby_problems(steps, game_start=False):
    """The presses of a script that could start a game from a lobby, as
    (line, why). A lobby (screen 0xe) opens with its first entry, the
    game's start, focused. Its two entries are buttons side by side
    (c_session_lobby_screen::handle_lobby_choice: entry 0 starts the
    countdown, entry 1 opens the squad settings; c_menu_push_button::handle_event moves
    the focus with up and down only when the definition allows it, and
    here a down does not move), so A or
    start there comes only right after one d-pad right on the freshly
    opened lobby with no other d-pad move there, or right after a map picked
    closed the squad settings back onto it (the lobby keeps
    its second entry focused and A there opens the squad settings again)
    or a game type's variant picked closed them (the same),
    and never after B closed them (focus not read). X on the lobby is
    refused wherever its focus is: it sets the session's countdown
    (c_session_lobby_screen::handle_event, session_lobby_interrupt_countdown:
    network_session_interface_start_countdown; for the host with its start
    word false, which stops a running one), which no script
    needs. The squad settings (0x17) list a custom
    game's map, game type, game options and then the switch to a campaign
    (c_squad_setting_list: items 0, 1, 4, 6), so A there comes after fewer
    than three downs since the lobby opened them (or since B on the game
    options, 0xde, opened them afresh), and never after another d-pad move
    (lists may wrap round).

    Another gamepad: the lobby takes the A of a controller that
    is not signed in as its sign-in (c_session_lobby_screen::handle_event opens its
    profile choice, player_slot_open_profile_screen; the lobby's list starts nothing for a
    controller not signed in, handle_lobby_choice), so a second pad's A or
    start there is allowed while that pad is signed out and changes nothing
    of the first player's focus. A pad other than the first counts as
    signed in from its first press on a profile choice (0xa) or name
    keyboard (0xa7) until its B on the lobby (session_lobby_back_pressed signs it out
    when more than one is signed in) or its A on a sign-out dialog (0x7)
    after its own move there to the sign-out choice; a signed-in second
    pad's A or start on the lobby is refused, and its d-pad move or B there
    leaves the lobby's focus not known (no run has read it after one).

    GAME_START (a script whose settings give --game-start): the
    first pad's A on the lobby's start entry is the point of the script,
    so it is no problem; X and the other rules still hold."""
    problems = []
    lobby = squad_downs = None
    signed = {1: True}
    dialog_moved = {}
    for s in presses(steps):
        screen, button = menus.expected_screen(s["note"]), s["words"][0]
        pad = s.get("pad", 1)
        if pad != 1:
            if screen in (0xa, 0xa7):
                signed[pad] = True
            elif screen == 0x7:
                if button.startswith("dpad-"):
                    dialog_moved[pad] = True
                elif button == "a-button" and dialog_moved.pop(pad, False):
                    signed[pad] = False
                else:
                    dialog_moved.pop(pad, None)
            elif screen == 0xe:
                if button == "x-button":
                    problems.append((s["line"], "X on the lobby (it sets the session's countdown)"))
                elif button in ("a-button", "start-button"):
                    if signed.get(pad, False):
                        problems.append((s["line"], "A or start on the lobby by a signed-in pad %d" % pad))
                elif button == "b-button":
                    # its sign-out: the lobby's focus after it was not read
                    signed[pad] = False
                    lobby = "not known"
                elif button.startswith("dpad-") and signed.get(pad, False):
                    lobby = "not known"
            continue
        if screen == 0xe:
            if button == "x-button":
                problems.append((s["line"], "X on the lobby (it sets the session's countdown)"))
            elif button == "dpad-right" and lobby is None:
                lobby = "second entry"
            elif button.startswith("dpad-"):
                lobby = "not known"
            elif button in ("a-button", "start-button"):
                if lobby != "second entry":
                    if not game_start:
                        problems.append((s["line"], "A or start on the lobby's start entry"))
                    lobby = None
                    continue
                squad_downs = 0
            elif button == "b-button":
                lobby = None
        elif screen == 0x17:
            if squad_downs is None:
                problems.append((s["line"], "squad settings not opened from a lobby"))
                squad_downs = 99
            if button == "dpad-down":
                squad_downs += 1
            elif button.startswith("dpad-"):
                squad_downs = 99
            elif button in ("a-button", "start-button"):
                if squad_downs >= 3:
                    problems.append((s["line"], "A on the switch to a campaign"))
            elif button == "b-button":
                # back on the lobby, its focus is not known: no A there
                squad_downs = None
                lobby = "not known"
        elif screen == 0xde and button == "b-button" and squad_downs is not None:
            # B on the lobby's game options opens the squad settings afresh
            # (c_variant_category_options_screen::handle_event: squad_settings_screen_load), focus on the first
            squad_downs = 0
        elif screen == 0xce and button == "a-button" and squad_downs is not None:
            # a map picked closes the maps and the squad settings back to
            # the lobby, whose focus stays on its second entry
            squad_downs = None
            lobby = "second entry"
        elif screen == 0x19 and button == "a-button":
            # the squad privacy's A closes its window, the squad settings'
            # own (3.4), back onto the lobby, whose focus was not read
            #: no A there
            squad_downs = None
            lobby = "not known"
        elif screen == 0xd0 and button == "a-button" and squad_downs is not None:
            # a lobby's game type variant picked closes the screens back to
            # the lobby too, whose focus stays on its second
            # entry (A there opened the squad settings again)
            squad_downs = None
            lobby = "second entry"
    return problems


@check
def scripts_never_start_a_lobby_game():
    """lobby_problems finds nothing in any script, and refuses a down on
    the lobby, two rights, A with no move, A after B from the squad
    settings, A after a move on the lobby once a game type's variant was
    picked, A on the squad settings' fourth entry, and X on the lobby
    (its focus does not matter: it sets the countdown); a second pad's A
    on the lobby while it is signed in (also once it signed in again
    after its own B), and the first pad's A after its B signed
    the first player out with the second still in. The runner's guard
    stops a run whose start goes through all the same."""
    for path in scripts():
        problems = lobby_problems(steps_of(path), menus.GAME_START in menus.script_settings(path)[0])
        assert not problems, "%s: %s" % (os.path.basename(path), problems)
    lobby = ["press dpad-right 8 # lobby [0xe]: right", "press a-button 8 # lobby [0xe]: A"]
    bad = [["press dpad-down 8 # lobby [0xe]: down", "press a-button 8 # lobby [0xe]: A"],
           ["press dpad-right 8 # lobby [0xe]: right", "press dpad-right 8 # lobby [0xe]: again",
            "press a-button 8 # lobby [0xe]: A"],
           ["press a-button 8 # lobby [0xe]: A"],
           lobby + ["press b-button 8 # squad settings [0x17]: B", "press dpad-right 8 # lobby [0xe]: right",
                    "press a-button 8 # lobby [0xe]: A"],
           lobby + ["press dpad-down 8 # squad settings [0x17]: down"] * 3 +
           ["press a-button 8 # squad settings [0x17]: A"],
           lobby + ["press dpad-up 8 # squad settings [0x17]: up", "press a-button 8 # squad settings [0x17]: A"]]
    good = [lobby + ["press dpad-down 8 # squad settings [0x17]: down",
                     "press a-button 8 # squad settings [0x17]: A"],
            lobby + ["press a-button 8 # squad settings [0x17]: A on the map",
                     "press a-button 8 # maps [0xce]: A picks one", "press a-button 8 # lobby [0xe]: A"]]
    bad.append(lobby + ["press a-button 8 # squad settings [0x17]: A on the map",
                        "press a-button 8 # maps [0xce]: A picks one", "press dpad-left 8 # lobby [0xe]: left",
                        "press a-button 8 # lobby [0xe]: A"])
    picked = lobby + ["press dpad-down 8 # squad settings [0x17]: down",
                      "press a-button 8 # squad settings [0x17]: A on the game type",
                      "press a-button 8 # game types [0xcf]: A", "press a-button 8 # variants [0xd0]: A"]
    good.append(picked + ["press a-button 8 # lobby [0xe]: A"])
    bad.append(picked + ["press dpad-right 8 # lobby [0xe]: right", "press a-button 8 # lobby [0xe]: A"])
    bad.append(["press x-button 8 # lobby [0xe]: X"])
    bad.append(lobby + ["press b-button 8 # squad settings [0x17]: B", "press x-button 8 # lobby [0xe]: X"])
    # X on the squad settings opens the squad privacy (0x19), whose A
    # closes it: no lobby start
    good.append(lobby + ["press x-button 8 # squad settings [0x17]: X", "press a-button 8 # privacy [0x19]: A",
                         "press b-button 8 # lobby [0xe]: B"])
    # ... back on the lobby, whose focus was not read: no A
    bad.append(lobby + ["press x-button 8 # squad settings [0x17]: X", "press a-button 8 # privacy [0x19]: A",
                        "press a-button 8 # lobby [0xe]: A"])
    # a second pad: its A on the lobby while it is signed out is
    # its sign-in; once it is signed in (a press on its profile choice or
    # name keyboard) its A there is refused, until its B signs it out or its
    # A on the sign-out dialog after a move there
    joined = ["press a-button 8 # sign-in [0x1e]: A", "pad 2 press a-button 8 # lobby [0xe]: pad 2's A",
              "pad 2 press a-button 8 # choose profile [0xa]: A", "pad 2 press start-button 8 # keyboard [0xa7]: start",
              "pad 2 press b-button 8 # edit menu [0x26]: B"]
    good.append(joined + ["pad 2 press b-button 8 # lobby [0xe]: B signs it out",
                          "pad 2 press a-button 8 # lobby [0xe]: A again"])
    good.append(joined + ["pad 2 press dpad-right 8 # lobby [0xe]: right", "press b-button 8 # lobby [0xe]: B"])
    good.append(["pad 2 press b-button 8 # sign-in [0x1e]: B", "pad 2 press dpad-up 8 # dialog [0x7]: up",
                 "pad 2 press a-button 8 # dialog [0x7]: sign out", "press a-button 8 # sign-in [0x1e]: A",
                 "pad 2 press a-button 8 # lobby [0xe]: pad 2's A"])
    bad.append(["press dpad-right 8 # lobby [0xe]: right", "pad 2 press b-button 8 # lobby [0xe]: B signs pad 2 out",
                "press a-button 8 # lobby [0xe]: A, focus not read since"])
    bad.append(joined + ["pad 2 press a-button 8 # lobby [0xe]: A, signed in"])
    bad.append(["pad 2 press a-button 8 # choose profile [0xa]: A", "pad 2 press b-button 8 # sign-in [0x1e]: B",
                "pad 2 press a-button 8 # dialog [0x7]: A keeps it", "press a-button 8 # sign-in [0x1e]: A",
                "pad 2 press a-button 8 # lobby [0xe]: A, still signed in"])
    bad.append(joined + ["pad 2 press dpad-right 8 # lobby [0xe]: right, signed in", "press a-button 8 # lobby [0xe]: A"])
    bad.append(["pad 3 press x-button 8 # lobby [0xe]: X"])
    # a second pad signed in from the
    # lobby signs itself out with its B, so it signs in and out twice; once
    # signed in again its A there is refused again
    from_lobby = ["press a-button 8 # sign-in [0x1e]: A", "pad 2 press a-button 8 # lobby [0xe]: pad 2's A",
                  "pad 2 press a-button 8 # choose profile [0xa]: A signs it in"]
    twice = from_lobby + ["pad 2 press b-button 8 # lobby [0xe]: B signs it out",
                          "pad 2 press a-button 8 # lobby [0xe]: A again", "pad 2 press a-button 8 # choose profile [0xa]: A"]
    good.append(twice + ["pad 2 press b-button 8 # lobby [0xe]: B signs it out again", "press b-button 8 # lobby [0xe]: B"])
    bad.append(twice + ["pad 2 press a-button 8 # lobby [0xe]: A, signed in again"])
    # ... and the first pad's B with two signed in signs only the first
    # player out (lobby-hand-over.txt): the second stays, and the first pad's
    # A on that lobby is refused (its focus was not read)
    good.append(from_lobby + ["press b-button 8 # lobby [0xe]: B signs the first player out",
                              "pad 2 press b-button 8 # lobby [0xe]: B leaves"])
    bad.append(from_lobby + ["press b-button 8 # lobby [0xe]: B signs the first player out",
                             "press a-button 8 # lobby [0xe]: the first pad's A"])
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        for i, lines in enumerate(good + bad):
            p = os.path.join(d, "lobby%d.txt" % i)
            with open(p, "w") as f:
                f.write("# a lobby rule check\n" + "".join("%d %s\n" % (300 + 25 * j, re.sub(
                    r"press (dpad-\w+) 8", r"tap \1", line)) for j, line in enumerate(lines)))
            steps, problems = menus.read_steps(PLAY, p)
            assert not problems and steps, problems
            found = lobby_problems(steps)
            assert bool(found) == (i >= len(good)), (i, lines, found)
        # a game-start script may take the start entry, but X on
        # the lobby is still refused
        for i, lines in enumerate([["press a-button 8 # lobby [0xe]: A starts the game"],
                                   ["press x-button 8 # lobby [0xe]: X"]]):
            p = os.path.join(d, "start%d.txt" % i)
            with open(p, "w") as f:
                f.write("# a game start rule check\n" + "".join("%d %s\n" % (300 + 25 * j, line)
                                                               for j, line in enumerate(lines)))
            steps, problems = menus.read_steps(PLAY, p)
            assert not problems and steps, problems
            assert bool(lobby_problems(steps, True)) == (i == 1), (i, lobby_problems(steps, True))
            assert lobby_problems(steps), i


@check
def scripts_tap_the_dpad():
    """Every d-pad move is a tap (down for exactly one of the game's reads,
    so one move at any frame rate): no script holds a
    d-pad button (press or down), a tap's time is seconds after the
    script's start (the runner appends it once the game runs), and the
    next press comes 4 s at least after a tap (a tap waits for the read
    before it; a held button does not). A tap of A comes only right after
    a d-pad tap, under 4 s after it: the runtime makes it once the move's
    release has been read, two reads after the move (join-guest.txt, on a
    list whose entries come and go)."""
    for path in scripts():
        steps = steps_of(path)
        for s in steps:
            if s["action"] in ("press", "down") and s["words"][0].startswith("dpad-"):
                raise AssertionError("%s line %d holds the d-pad" % (os.path.basename(path), s["line"]))
        # a game-start script's steps in the game count from the level's
        # start: their seconds after it stand in for the time
        offsets, _ = menus.level_offsets(path)
        ps = [dict(s, time=offsets[s["line"]] + 1e6) if s["time"] is None and s["line"] in offsets else s
              for s in presses(steps)]
        assert all(s["time"] is not None for s in ps), "%s: a press with no time" % os.path.basename(path)
        assert any(s["action"] == "tap" for s in ps), "%s has no tap" % os.path.basename(path)
        for i, (a, b) in enumerate(zip(ps, ps[1:])):
            if a["action"] != "tap":
                continue
            if a["line"] in offsets:
                # in the game every press is a tap (one read: one press at
                # any frame rate), 4 s apart but for an A right after a move
                if b["words"][0] == "a-button" and a["words"][0].startswith("dpad-"):
                    continue
                assert b["time"] - a["time"] >= 4, "%s line %d" % (os.path.basename(path), b["line"])
                continue
            if a["words"][0] == "a-button":
                before = ps[i - 1] if i else None
                assert before is not None and before["action"] == "tap" and before["words"][0].startswith(
                    "dpad-") and a["time"] - before["time"] < 4, "%s line %d taps A on its own" % (
                    os.path.basename(path), a["line"])
            else:
                assert a["words"][0].startswith("dpad-"), "%s line %d taps %s" % (
                    os.path.basename(path), a["line"], a["words"][0])
            if not (b["action"] == "tap" and b["words"][0] == "a-button"):
                assert b["time"] - a["time"] >= 4, "%s line %d" % (os.path.basename(path), b["line"])
    # the runner's reader: a tap needs one button and a time in seconds
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = os.path.join(d, "taps.txt")
        with open(p, "w") as f:
            f.write("# taps\n60 press start-button 8 # title [0x9]: start\n90 tap dpad-up # main menu [0x6]: up\n"
                    "+5 tap dpad-up # main menu [0x6]: up\n100r tap dpad-up # main menu [0x6]: up\n"
                    "120 tap # main menu [0x6]: up\n130 tap dpad-sideways # main menu [0x6]: up\n")
        steps, problems = menus.read_steps(OlderReader(), p)
        assert [s["line"] for s in steps] == [2, 3], steps
        assert steps[1]["action"] == "tap" and steps[1]["time"] == 90.0 and steps[1]["words"] == ["dpad-up"], steps
        assert [line for line, _ in problems] == [4, 5, 6, 7], problems


@check
def scripts_hold_buttons_past_a_slow_frame():
    """A, B, X, Y and start act only on the first frame a button is down,
    so a long hold never repeats; it is held 6 s at least (a busy machine
    draws a menu frame every 3 to 5 s and a shorter press can fall between
    two) and let go 4 s at least before the next press."""
    for path in scripts():
        ps = presses(steps_of(path))
        for a, b in zip(ps, ps[1:] + [None]):
            if a["action"] == "tap":
                continue  # one read, made in order (scripts_tap_the_dpad)
            if a["words"][0] in ("a-button", "b-button", "x-button", "y-button", "start-button"):
                hold = float(a["words"][1]) if len(a["words"]) > 1 else 0.5
                assert hold >= 6, "%s line %d holds %s %g s" % (
                    os.path.basename(path), a["line"], a["words"][0], hold)
                if b is not None and b["time"] is not None:
                    # (a step in the game, time None, comes after the level's
                    # start, minutes after the lobby's start)
                    assert b["time"] - a["time"] >= hold + 4, "%s line %d" % (os.path.basename(path), b["line"])


@check
def script_settings_line():
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = os.path.join(d, "s.txt")
        with open(p, "w") as f:
            f.write("# a test script\n# menus: --seconds 90 --env A=1 --link-arg=--online-native --tag t\n"
                    "8 press start-button 3   # title screen [0x9]: start\n")
        own, problems = menus.script_settings(p)
        assert not problems, problems
        assert own == {"--seconds": ["90"], "--env": ["A=1"], "--link-arg": ["--online-native"],
                       "--tag": ["t"]}, own
        with open(p, "w") as f:
            f.write("# a test script\n# menus: --define x=1 --seconds\n"
                    "8 press start-button 3   # title screen: start\n")
        own, problems = menus.script_settings(p)
        assert len(problems) == 2, problems
        steps, problems = menus.check_script(PLAY, p)
        assert any("screen id" in why for _, why in problems), problems


@check
def native_network_stays_on_loopback():
    """A script that turns the native network on keeps it on the loopback
    address, with a port base of its own: through port/play's
    --online-loopback (which puts the game on 127.0.0.1 and refuses a base
    whose ports another process holds), on a base that none of port/play's
    files uses (its two-copy runs take 47300 to 47600), and never
    the raw --online-native link option."""
    with open(os.path.join(ROOT, "port", "play", "README.md")) as f:
        lane3 = f.read()
    with open(menus.PLAY_RUN) as f:
        lane3 += f.read()
    taken = set(int(x) for x in re.findall(r"\b(4[5-9]\d\d\d)\b", lane3))
    native = 0
    bases_by_tag, others = {}, []
    for path in scripts():
        own, _ = menus.script_settings(path)
        assert not any("online-native" in v for v in own.get("--link-arg", [])), os.path.basename(path)
        env = dict(v.partition("=")[::2] for v in own.get("--env", []))
        assert "PORT_ONLINE_PORT_BASE" not in env and "PORT_ONLINE_ADDRESS" not in env, os.path.basename(path)
        if "--online-loopback" in own:
            native += 1
            bases = PLAY.online_loopback(own["--online-loopback"][-1])
            assert bases[0] not in taken, "%s: base %d is port/play's" % (os.path.basename(path), bases[0])
            assert own.get("--tag", [""])[-1] != menus.DEFAULTS["tag"], "a native build needs a tag of its own"
            # scripts on two tags may run at once: one base per tag
            tag = own["--tag"][-1]
            assert bases_by_tag.setdefault(tag, bases[0]) == bases[0], "%s: two bases on tag %s" % (
                os.path.basename(path), tag)
            assert list(bases_by_tag.values()).count(bases[0]) == 1, "%s: base %d is another tag's" % (
                os.path.basename(path), bases[0])
            others.append((os.path.basename(path), bases))
    assert native >= 2, native
    # a copy that names another copy's base names one a script here runs on
    for name, bases in others:
        for other in bases[1:]:
            assert other in bases_by_tag.values(), "%s names base %d, which no script runs on" % (name, other)


@check
def lead_and_two_player_games_keep_their_order():
    """The system link games with the lead handed on, each copy's steps counted from its
    own level start. The lead handed to a guest in the lobby
    (game-link-lead-host, -guest, -third: the host then quits;
    game-link-leader-quits-host, -guest, -third: the leader then quits):
    each copy names the other two's bases; the third copy joins before the
    second, so the second copy's player is the session's last record and
    the first entry of the host's squad leader screen (its list is filled
    last record first: c_potential_squad_leader_player_list::fill, checked
    in the source here); the host opens that screen (B on its lobby) 25 s
    after the second join at least (0xb1 needs three copies in), its A
    there comes next, and it never takes its lobby's start entry; the
    second copy, the leader then, takes the start entry 25 s after that A
    at least, and the third copy never does. Before anyone quits each copy
    that stays opens its quit dialog once and closes it with B (the
    dialog's id tells the copy's part: the leader's 0xa1, another copy's
    0x37). In the first group the host quits and each guest's next start
    comes 40 s after it at least; in the second the second copy quits and
    the host's and the third copy's next starts come 40 s after it at
    least. Then, in both, the copy that leads (the second copy; the host
    once the second has quit) ends the game 40 s after the third copy's
    handicap at least (end game is the leader's: the third copy never has
    it), the third copy's B on the post-game statistics comes 30 s after
    the end game at least, and the leader's B there 10 s after the third
    copy has left the session.
    The two-player guest (game-link-two-player-host, -guest): the guest's
    second gamepad signs in before the join; the host's A on its start
    entry comes 60 s after the join at least; the second player's start
    comes 40 s after the host's quit at least; only the second gamepad
    quits (its player leaves, the first plays on), and the first
    gamepad's B on the post-game statistics comes 60 s after it at least.
    The leader with two players (game-link-lead-two-host, -guest, -third):
    the first group's rules, and the second copy's second gamepad signs in
    before the join (so the list's first entry is its second player),
    opens its own quit dialog after the host's quit and closes it with B
    before the game's end, and no player of that copy leaves the game;
    back in the lobby the second player's B (which signs it out) comes
    before the first player's (which then leaves alone).
    The host's choice of the copy that takes its part is checked in the
    source: more peers reached first, then fewer players on the machine
    (network_session_member_is_better_host), so a one-player guest comes before this copy."""
    paths = dict((os.path.basename(p)[:-4], p) for p in scripts())
    pair = ("game-link-two-player-host", "game-link-two-player-guest")
    threes = [("game-link-lead-host", "game-link-lead-guest", "game-link-lead-third"),
              ("game-link-leader-quits-host", "game-link-leader-quits-guest", "game-link-leader-quits-third"),
              ("game-link-lead-two-host", "game-link-lead-two-guest", "game-link-lead-two-third")]
    groups = threes + [pair]
    for group in groups:
        for name in group:
            assert name in paths, "%s.txt is not a script here" % name
        own = dict((n, PLAY.online_loopback(menus.script_settings(paths[n])[0]["--online-loopback"][-1]))
                   for n in group)
        for n in group:
            assert sorted(own[n][1:]) == sorted(own[m][0] for m in group if m != n), (n, own)
            assert menus.GAME_START in menus.script_settings(paths[n])[0], n
    # the squad leader list's order, from the game source: the players
    # gathered by record, then added from the last one down
    with open(os.path.join(ROOT, "src", "settings_and_options_screens.cpp")) as f:
        source = f.read()
    m = re.search(r"void c_potential_squad_leader_player_list::fill\(\)\s*\{(.*?)\n\}", source, re.S)
    assert m and "players[count++] = i;" in m.group(1) and "while (--count >= 0)" in m.group(1), \
        "the squad leader list is not filled last record first"

    def starts_after(path, second):
        offsets, _ = menus.level_offsets(path)
        return [offsets[x["line"]] for x in presses(steps_of(path))
                if x["line"] in offsets and x["words"][0] == "start-button" and offsets[x["line"]] > second]

    # the host's choice of its successor, from the game source: the count
    # of peers reached, then the fewer players
    with open(os.path.join(ROOT, "src", "network_session_host_choice.cpp")) as f:
        source = f.read()
    m = re.search(r"\nbool network_session_member_is_better_host\(.*?\n\{(.*?)\n\}", source, re.S)
    assert m, "the host candidates' comparison is not where it was"
    order = [m.group(1).find(words) for words in (
        "if (first_bits > second_bits)", "result = true;", "else if (first_bits < second_bits)",
        "else if (first_players < second_players)", "else if (first_players > second_players)", "session_member_score_order(")]
    assert -1 not in order and order == sorted(order), order
    assert "long first_players = first->player_count;" in m.group(1), "the second key is not the player count"
    block = m.group(1)[m.group(1).find("else if (first_players < second_players)"):m.group(1).find("else if (first_players > second_players)")]
    assert "result = true;" in block, "fewer players do not come first"

    for number, (host, second, third) in enumerate(threes):
        host, second, third = paths[host], paths[second], paths[third]
        joins = dict((n, menu_seconds(n, 0xd, "a-button", "joins")) for n in (second, third))
        assert len(joins[second]) == 1 and len(joins[third]) == 1 and joins[third][0] < joins[second][0], joins
        opens = menu_seconds(host, 0xe, "b-button", "squad leader")
        hands = menu_seconds(host, 0xb1, "a-button", "leader")
        assert len(opens) == 1 and opens[0] >= joins[second][0] + 25, (opens, joins)
        assert len(hands) == 1 and hands[0] > opens[0], (hands, opens)
        assert not menu_seconds(host, 0xe, "a-button"), "the host takes its lobby's start entry"
        starts = menu_seconds(second, 0xe, "a-button", "start entry")
        assert len(starts) == 1 and starts[0] >= hands[0] + 25, (starts, hands)
        assert not menu_seconds(third, 0xe, "a-button"), "the third copy takes the lobby's start entry"
        # who quits, and the quit dialog each copy that stays opens and closes first
        quitter, others = (second, (host, third)) if number == 1 else (host, (second, third))
        quits = in_game_seconds(quitter, 0x7, "a-button", "leaves the game")
        assert len(quits) == 1, quits
        asks = in_game_seconds(quitter, 0xc3, "a-button", "(quit)")
        assert asks and asks[-1] < quits[0], (quitter, asks, quits)
        for path in others:
            asks = in_game_seconds(path, 0xc3, "a-button", "(quit)")
            closes = in_game_seconds(path, 0x7, "b-button", "closes it")
            assert asks and closes and asks[0] < closes[0] < quits[0], (path, asks, closes, quits)
            later = starts_after(path, quits[0])
            assert later and later[0] >= quits[0] + 40, (path, later, quits)
            assert not in_game_seconds(path, 0x7, "a-button", "leaves the game"), path
        leader = host if number == 1 else second
        handicap = in_game_seconds(third, 0x2d, "a-button")
        ends = in_game_seconds(leader, 0x7, "a-button", "ends the game")
        assert len(handicap) == 1 and len(ends) == 1 and ends[0] >= handicap[0] + 40, (handicap, ends)
        assert handicap[0] > quits[0], (handicap, quits)
        assert not in_game_seconds(third, 0x7, "a-button", "ends the game"), "the third copy does not lead"
        back_third = in_game_seconds(third, 0x10, "b-button")
        leaves = in_game_seconds(third, 0x7, "a-button", "leaves the session")
        back_leader = in_game_seconds(leader, 0x10, "b-button")
        assert len(back_third) == 1 and back_third[0] >= ends[0] + 30, (back_third, ends)
        assert len(leaves) == 1 and leaves[0] > back_third[0], (leaves, back_third)
        assert len(back_leader) == 1 and back_leader[0] >= leaves[0] + 10, (back_leader, leaves)
        if number != 2:
            assert not [x for x in presses(steps_of(second)) if x.get("pad", 1) != 1], second
            continue
        # the leader's two players: the second signs in before the join,
        # and looks at its own quit dialog between the host's quit and the end
        steps = steps_of(second)
        signs = [x["time"] for x in presses(steps) if x.get("pad", 1) == 2
                 and menus.expected_screen(x["note"]) in (0xa, 0xa7)]
        assert len(signs) == 2 and max(signs) < joins[second][0], (signs, joins)
        offsets, _ = menus.level_offsets(second)
        mine = [(offsets[x["line"]], x["words"][0], menus.expected_screen(x["note"]))
                for x in presses(steps) if x["line"] in offsets and x.get("pad", 1) == 2]
        assert [(w, s) for _, w, s in mine] == [("start-button", "any"), ("a-button", 0xc3), ("b-button", 0x7),
                                                ("b-button", 0xe)], mine
        assert mine[0][0] >= quits[0] + 40 and mine[2][0] < ends[0], (mine, quits, ends)
        # back in the lobby a B signs its own player out while two are
        # signed in: the second player's comes before the first's, which
        # then leaves alone
        first = [offsets[x["line"]] for x in presses(steps) if x["line"] in offsets and x.get("pad", 1) == 1
                 and x["words"][0] == "b-button" and menus.expected_screen(x["note"]) == 0xe]
        assert len(first) == 1 and back_leader[0] < mine[3][0] < first[0], (back_leader, mine, first)
    host, guest = paths[pair[0]], paths[pair[1]]
    steps = steps_of(guest)
    join = menu_seconds(guest, 0xd, "a-button", "joins")
    signs = [x["time"] for x in presses(steps) if x.get("pad", 1) == 2
             and menus.expected_screen(x["note"]) in (0xa, 0xa7)]
    assert len(join) == 1 and len(signs) == 2 and max(signs) < join[0], (join, signs)
    start = menu_seconds(host, 0xe, "a-button", "start entry")
    assert len(start) == 1 and start[0] >= join[0] + 60, (start, join)
    quit_ = in_game_seconds(host, 0x7, "a-button", "leaves the game")
    assert len(quit_) == 1, quit_
    offsets, _ = menus.level_offsets(guest)
    in_game = [x for x in presses(steps) if x["line"] in offsets]
    second_starts = [offsets[x["line"]] for x in in_game if x.get("pad", 1) == 2 and x["words"][0] == "start-button"]
    assert len(second_starts) == 1 and second_starts[0] >= quit_[0] + 40, (second_starts, quit_)
    quits = [(x.get("pad", 1), offsets[x["line"]]) for x in in_game
             if x["words"][0] == "a-button" and menus.expected_screen(x["note"]) == 0x7]
    assert len(quits) == 1 and quits[0][0] == 2 and quits[0][1] > second_starts[0], quits
    back = [offsets[x["line"]] for x in in_game if x.get("pad", 1) == 1 and x["words"][0] == "b-button"
            and menus.expected_screen(x["note"]) == 0x10]
    assert len(back) == 1 and back[0] >= quits[0][1] + 60, (back, quits)


def game_steps(path):
    """A game-start script's presses after its level mark, in order: (seconds
    after the level's start, pad, button, the screen its note names, note)."""
    offsets, _ = menus.level_offsets(path)
    return [(offsets[x["line"]], x.get("pad", 1), x["words"][0], menus.expected_screen(x["note"]), x["note"])
            for x in presses(steps_of(path)) if x["line"] in offsets]


def quit_dialogs(path, pad=1):
    """The quit dialogs a pad opens in a game-start script's game and what
    it does with each: (second of the A on the pause screen's quit entry,
    'closes' with the second of its B, or 'takes' with the second of its A on
    the dialog), in order."""
    found, asked = [], None
    for at, p, button, screen, note in game_steps(path):
        if p != pad:
            continue
        if screen == 0xc3 and button == "a-button" and "(quit)" in note:
            asked = at
        elif screen == 0x7 and asked is not None and button in ("a-button", "b-button"):
            found.append((asked, "takes" if button == "a-button" else "closes", at))
            asked = None
    return found


@check
def handed_on_lead_and_two_player_leaders_quit_keep_their_order():
    """The system link games with the lead handed on twice and two players who quit, each copy's steps counted from its
    own level start (the copies' levels begin within a few seconds of each
    other), and three rules of the game source they stand on.
    The lead handed on by a guest (game-link-lead-on-host, -guest, -third):
    each copy names the other two's bases; the third copy joins before the
    second; the host opens its squad leader screen (B on its lobby) 25 s
    after the second join at least and its A there makes the second copy
    the leader; 25 s after that at least the second copy opens its own (B on
    its lobby: a leader with one player and more than two players in the
    session, session_lobby_back_pressed), moves down once and takes the second entry
    (the host's player: its list is the other copies' players, the last
    record first), which asks the host to lead again; the host's second B
    comes 25 s after that at least, its A gives the lead to the second copy
    again; the second copy's second B comes 25 s after that at least and its
    A on the first entry asks the host to make the third copy the leader;
    the third copy takes the lobby's start entry 25 s after that at least,
    and neither other copy ever does. In the game each copy opens its quit
    dialog once and closes it, nobody leaves, and the third copy ends the
    game; its B on the post-game statistics comes 30 s after that at least
    (the finish countdown), the second copy's B (back in the lobby) 30 s
    after that at least and its leave next, the host's B 10 s after that
    leave at least and its leave next, and the third copy's B on its lobby
    30 s after the host's leave at least (alone then).
    The leader with two players that quits (game-link-leader-two-quits-host,
    -guest, -third): the lobby as game-link-lead-two's (the second gamepad
    signed in before the join, the host's hand-over, the second copy's
    start); in the game the second copy's first gamepad takes its quit
    dialog's first choice, then its second gamepad opens the dialog and
    closes it, 40 s after the first quit at least, and opens it again and
    takes the first choice; the host opens and closes its dialog once
    before the first quit, once between the two (40 s clear of each) and
    once 40 s after the second at least, and then ends the game, 40 s after
    the third copy's handicap at least (the third copy never has end game);
    the third copy leaves through the post-game statistics 30 s after the
    end at least, and the host's B there comes 10 s after that leave.
    The host with two players that quits (game-link-host-two-quits,
    game-link-host-two-guest): the host's second gamepad signs in before its
    new game, the guest joins 60 s after that game is made at least and the
    host starts 60 s after the join at least; the host's first gamepad
    takes its quit dialog's first choice, its second closes one dialog and
    takes the next, 40 s apart at least; the guest closes one dialog before
    the first quit and one between the two, and its B on the post-game
    statistics comes 60 s after the second quit at least (the take-over,
    the finish countdown, the statistics).
    From the source: the host takes a hand-over request from the leader
    alone, and a leader that does not host sends one
    (network_session_handle_delegate_leader, network_session_delegate_leader);
    the lobby's B opens the squad leader screen for a leader with one
    player when the session has more than two players (session_lobby_back_pressed,
    session_lobby_leader_ask_to_leave); and a quit takes only the asking player out while its
    copy has more than one player and more than one controller signed in
    (mp_pause_game_quit_confirmed)."""
    paths = dict((os.path.basename(p)[:-4], p) for p in scripts())
    lead_on = ("game-link-lead-on-host", "game-link-lead-on-guest", "game-link-lead-on-third")
    two_quits = ("game-link-leader-two-quits-host", "game-link-leader-two-quits-guest",
                 "game-link-leader-two-quits-third")
    pair = ("game-link-host-two-quits", "game-link-host-two-guest")
    for group in (lead_on, two_quits, pair):
        for name in group:
            assert name in paths, "%s.txt is not a script here" % name
        own = dict((n, PLAY.online_loopback(menus.script_settings(paths[n])[0]["--online-loopback"][-1]))
                   for n in group)
        for n in group:
            assert sorted(own[n][1:]) == sorted(own[m][0] for m in group if m != n), (n, own)
            assert menus.GAME_START in menus.script_settings(paths[n])[0], n

    # the game source's three rules
    with open(os.path.join(ROOT, "src", "network_session_host_and_peers.cpp")) as f:
        source = f.read()
    m = re.search(r"\nbool __stdcall network_session_handle_delegate_leader\(.*?\n\{(.*?)\n\}", source, re.S)
    assert m and "member_index == session->leader_index && member_index != session->local_member_index" in m.group(1), \
        "the host does not take the hand-over request from the leader alone"
    m = re.search(r"\nbool __stdcall network_session_delegate_leader\(.*?\n\{(.*?)\n\}", source, re.S)
    assert m and m.group(1).find("session->leader_index = member_index;") < m.group(1).find(
        "network_session_send_to_host(session, _network_message_type_delegate_leader") and \
        "session->leader_index = member_index;" in m.group(1), "a leader that does not host sends no request"
    with open(os.path.join(ROOT, "src", "network_session_screens.cpp")) as f:
        source = f.read()
    m = re.search(r"\nvoid session_lobby_back_pressed\(long controller\)\s*\{(.*?)\n\}", source, re.S)
    assert m and re.search(r"if \(network_session_manager_is_leader\(\)\)\s*\{\s*session_lobby_leader_ask_to_leave\(controller, players == 2\);",
                           m.group(1)), "the lobby's B does not open the squad leader screen for a leader"
    m = re.search(r"\nvoid session_lobby_leader_ask_to_leave\(long controller, bool choice\)\s*\{(.*?)\n\}", source, re.S)
    assert m and m.group(1).find("dialog_choice_show(") < m.group(1).find("window_manager_open_channel_3_screen(") \
        and "dialog_choice_show(" in m.group(1), "two players in the session do not get the leave choice"
    with open(os.path.join(ROOT, "src", "mp_pause_game.cpp")) as f:
        source = f.read()
    m = re.search(r"\nbool __stdcall mp_pause_game_quit_confirmed\(long controller_index\)\s*\{(.*?)\n\}", source, re.S)
    assert m and "(alone || player_slots_count_online_accounts() == 1)" in m.group(1) and \
        m.group(1).find("session_lobby_begin_leave(controller_index);") < m.group(1).find("profile->sign_out();") and \
        "session_lobby_begin_leave(controller_index);" in m.group(1), "a quit does not sign only the asking player out"

    # the lead handed on by a guest
    host, second, third = (paths[n] for n in lead_on)
    joins = dict((n, menu_seconds(n, 0xd, "a-button", "joins")) for n in (second, third))
    assert len(joins[second]) == 1 and len(joins[third]) == 1 and joins[third][0] < joins[second][0], joins
    host_opens = menu_seconds(host, 0xe, "b-button", "squad leader")
    host_hands = menu_seconds(host, 0xb1, "a-button", "leader")
    second_opens = menu_seconds(second, 0xe, "b-button", "squad leader")
    second_moves = menu_seconds(second, 0xb1, "dpad-down", "second entry")
    second_asks = menu_seconds(second, 0xb1, "a-button", "asks the host")
    assert len(host_opens) == 2 and len(host_hands) == 2 and len(second_opens) == 2 and len(second_asks) == 2, (
        host_opens, host_hands, second_opens, second_asks)
    assert len(second_moves) == 1 and second_opens[0] < second_moves[0] < second_asks[0] <= second_moves[0] + 4, (
        second_opens, second_moves, second_asks)
    order = [joins[second][0], host_opens[0], host_hands[0], second_opens[0], second_asks[0], host_opens[1],
             host_hands[1], second_opens[1], second_asks[1]]
    assert order == sorted(order), order
    for before, after in ((joins[second][0], host_opens[0]), (host_hands[0], second_opens[0]),
                          (second_asks[0], host_opens[1]), (host_hands[1], second_opens[1])):
        assert after >= before + 25, (before, after)
    starts = menu_seconds(third, 0xe, "a-button", "start entry")
    assert len(starts) == 1 and starts[0] >= second_asks[1] + 25, (starts, second_asks)
    for path in (host, second):
        assert not menu_seconds(path, 0xe, "a-button"), "%s takes the lobby's start entry" % os.path.basename(path)
    for path in (host, second, third):
        dialogs = quit_dialogs(path)
        assert len(dialogs) == 1 and dialogs[0][1] == "closes", (path, dialogs)
        assert not in_game_seconds(path, 0x7, "a-button", "leaves the game"), path
    ends = in_game_seconds(third, 0x7, "a-button", "ends the game")
    assert len(ends) == 1 and ends[0] > quit_dialogs(third)[0][2], ends
    for path in (host, second):
        assert not in_game_seconds(path, 0x7, "a-button", "ends the game"), path
        assert not in_game_seconds(path, 0x10, "b-button"), "%s: the leader takes the session back" % path
    back = in_game_seconds(third, 0x10, "b-button")
    assert len(back) == 1 and back[0] >= ends[0] + 30, (back, ends)
    second_b = in_game_seconds(second, 0xe, "b-button")
    second_leaves = in_game_seconds(second, 0x7, "a-button", "leaves the session")
    host_b = in_game_seconds(host, 0xe, "b-button")
    host_leaves = in_game_seconds(host, 0x7, "a-button", "leaves the session")
    third_b = in_game_seconds(third, 0xe, "b-button")
    assert len(second_b) == 1 and second_b[0] >= back[0] + 30, (second_b, back)
    assert len(second_leaves) == 1 and second_leaves[0] > second_b[0], (second_leaves, second_b)
    assert len(host_b) == 1 and host_b[0] >= second_leaves[0] + 10, (host_b, second_leaves)
    assert len(host_leaves) == 1 and host_leaves[0] > host_b[0], (host_leaves, host_b)
    assert len(third_b) == 1 and third_b[0] >= host_leaves[0] + 30, (third_b, host_leaves)

    # the leader with two players that quits, one player after the other
    host, second, third = (paths[n] for n in two_quits)
    joins = dict((n, menu_seconds(n, 0xd, "a-button", "joins")) for n in (second, third))
    assert len(joins[second]) == 1 and len(joins[third]) == 1 and joins[third][0] < joins[second][0], joins
    signs = [x["time"] for x in presses(steps_of(second)) if x.get("pad", 1) == 2
             and menus.expected_screen(x["note"]) in (0xa, 0xa7)]
    assert len(signs) == 2 and max(signs) < joins[second][0], (signs, joins)
    opens = menu_seconds(host, 0xe, "b-button", "squad leader")
    hands = menu_seconds(host, 0xb1, "a-button", "leader")
    assert len(opens) == 1 and opens[0] >= joins[second][0] + 25 and len(hands) == 1 and hands[0] > opens[0], (
        opens, hands, joins)
    starts = menu_seconds(second, 0xe, "a-button", "start entry")
    assert len(starts) == 1 and starts[0] >= hands[0] + 25, (starts, hands)
    assert not menu_seconds(host, 0xe, "a-button") and not menu_seconds(third, 0xe, "a-button")
    first, mine = quit_dialogs(second, 1), quit_dialogs(second, 2)
    assert [what for _, what, _ in first] == ["takes"] and [what for _, what, _ in mine] == ["closes", "takes"], (
        first, mine)
    quit_1, quit_2 = first[0][2], mine[1][2]
    assert mine[0][0] >= quit_1 + 40 and mine[1][0] >= mine[0][2] + 40, (first, mine)
    assert [(p, b) for at, p, b, _, _ in game_steps(second) if at > quit_2] == [(2, "b-button")] * 4, \
        "after its quit the second gamepad alone answers the main menu"
    dialogs = quit_dialogs(host)
    assert [what for _, what, _ in dialogs] == ["closes"] * 3, dialogs
    assert dialogs[0][2] < quit_1 and quit_1 + 40 <= dialogs[1][0] and dialogs[1][2] + 40 <= quit_2 \
        and quit_2 + 40 <= dialogs[2][0], (dialogs, quit_1, quit_2)
    dialogs = quit_dialogs(third)
    assert [what for _, what, _ in dialogs] == ["closes"] and dialogs[0][2] < quit_1, (dialogs, quit_1)
    handicap = in_game_seconds(third, 0x2d, "a-button")
    ends = in_game_seconds(host, 0x7, "a-button", "ends the game")
    assert len(handicap) == 1 and handicap[0] >= quit_2 + 40, (handicap, quit_2)
    assert len(ends) == 1 and ends[0] >= handicap[0] + 40 and ends[0] > dialogs_end(quit_dialogs(host)), (handicap, ends)
    assert not in_game_seconds(third, 0x7, "a-button", "ends the game"), "the third copy does not lead"
    back_third = in_game_seconds(third, 0x10, "b-button")
    leaves = in_game_seconds(third, 0x7, "a-button", "leaves the session")
    back_host = in_game_seconds(host, 0x10, "b-button")
    assert len(back_third) == 1 and back_third[0] >= ends[0] + 30, (back_third, ends)
    assert len(leaves) == 1 and leaves[0] > back_third[0], (leaves, back_third)
    assert len(back_host) == 1 and back_host[0] >= leaves[0] + 10, (back_host, leaves)

    # the host with two players that quits, one player after the other
    host, guest = (paths[n] for n in pair)
    signs = [x["time"] for x in presses(steps_of(host)) if x.get("pad", 1) == 2
             and menus.expected_screen(x["note"]) in (0xa, 0xa7)]
    makes = menu_seconds(host, 0xd, "a-button", "a new game")
    join = menu_seconds(guest, 0xd, "a-button", "joins")
    start = menu_seconds(host, 0xe, "a-button", "start entry")
    assert len(signs) == 2 and len(makes) == 1 and max(signs) < makes[0], (signs, makes)
    assert len(join) == 1 and join[0] >= makes[0] + 60, (join, makes)
    assert len(start) == 1 and start[0] >= join[0] + 60, (start, join)
    assert not menu_seconds(guest, 0xe, "a-button"), "the guest takes the lobby's start entry"
    first, mine = quit_dialogs(host, 1), quit_dialogs(host, 2)
    assert [what for _, what, _ in first] == ["takes"] and [what for _, what, _ in mine] == ["closes", "takes"], (
        first, mine)
    quit_1, quit_2 = first[0][2], mine[1][2]
    assert mine[0][0] >= quit_1 + 40 and mine[1][0] >= mine[0][2] + 40, (first, mine)
    assert [(p, b) for at, p, b, _, _ in game_steps(host) if at > quit_2] == [(2, "b-button")] * 4, \
        "after its quit the second gamepad alone answers the main menu"
    dialogs = quit_dialogs(guest)
    assert [what for _, what, _ in dialogs] == ["closes"] * 2, dialogs
    assert dialogs[0][2] < quit_1 and quit_1 + 40 <= dialogs[1][0] and dialogs[1][2] + 40 <= quit_2, (
        dialogs, quit_1, quit_2)
    back = in_game_seconds(guest, 0x10, "b-button")
    assert len(back) == 1 and back[0] >= quit_2 + 60, (back, quit_2)
    assert not in_game_seconds(guest, 0x7, "a-button"), "the guest never quits: the game ends by itself"


@check
def second_games_from_one_lobby():
    """Two games from one lobby, every step counted from the
    first game's level start. Split screen (game-split-screen-again): one A
    on the lobby's start entry before the level mark and one after it, 30 s
    after the B on the first game's post-game statistics at least (the
    lobby opens afresh, its start entry focused); the second game's first
    start comes 40 s after that A at least (the countdown and the level's
    load; the map copies are there); the game is ended twice, and the last
    B on the post-game statistics is followed by B on the lobby. System
    link (game-link-again-host, game-link-again-guest): each names the
    other's base; the guest joins 60 s before the host's first start at
    least; the host ends both games and the guest never has end game; the
    host's B on the first post-game statistics comes 30 s after its end
    game at least and its second A on the lobby 30 s after that; the guest
    presses nothing between its first game's dialog and its second game's
    start, which comes 60 s after the host's second A at least; the host's
    second end game comes 40 s after the guest's second dialog closes at
    least, the guest's B on the post-game statistics 30 s after that end
    at least, and the host's B there 10 s after the guest has left. From
    the source: B on the post-game statistics takes the session back to
    the lobby only on the copy that leads, and gives every other copy the
    leave choice (c_postgame_statistics_screen::handle_back,
    session_party_return_to_lobby)."""
    paths = dict((os.path.basename(p)[:-4], p) for p in scripts())
    for name in ("game-split-screen-again", "game-link-again-host", "game-link-again-guest"):
        assert name in paths, "%s.txt is not a script here" % name
    with open(os.path.join(ROOT, "src", "postgame_statistics.cpp")) as f:
        source = f.read()
    m = re.search(r"\nbool c_postgame_statistics_screen::handle_back\(.*?\n\{(.*?)\n\}", source, re.S)
    assert m and "bool is_leader = network_session_manager_is_leader();" in m.group(1) and re.search(
        r"else if \(is_leader\)\s*\{\s*session_party_return_to_lobby\(\);\s*\}\s*else\s*\{\s*dialog_choice_show\(3, 0x98,", m.group(1)), \
        "the post-game statistics' B is not the leader's way back alone"
    with open(os.path.join(ROOT, "src", "session_lobby.cpp")) as f:
        source = f.read()
    m = re.search(r"\nvoid session_party_return_to_lobby\(void\)\s*\{(.*?)\n\}", source, re.S)
    assert m and re.search(r"if \(network_session_manager_is_leader\(\)\)\s*network_session_manager_set_mode\(\);", m.group(1)), \
        "the way back to the lobby is not the leader's"

    def again(path):
        """(the lobby A before the mark, the A on the lobby after it, the
        ends, the post-game Bs, the starts) of a host's two games."""
        first = menu_seconds(path, 0xe, "a-button", "start entry")
        second = in_game_seconds(path, 0xe, "a-button", "start entry again")
        ends = in_game_seconds(path, 0x7, "a-button", "ends the")
        backs = in_game_seconds(path, 0x10, "b-button")
        starts = [at for at, pad, button, _, _ in game_steps(path) if button == "start-button" and pad == 1]
        assert len(first) == 1 and len(second) == 1 and len(ends) == 2 and len(backs) == 2, (
            path, first, second, ends, backs)
        assert ends[0] + 30 <= backs[0] and backs[0] + 30 <= second[0], (ends, backs, second)
        later = [at for at in starts if at > second[0]]
        assert later and later[0] >= second[0] + 40 and [at for at in starts if at < ends[0]], (starts, second)
        assert second[0] < ends[1] and ends[1] + 30 <= backs[1], (second, ends, backs)
        return second[0], ends, backs

    split = paths["game-split-screen-again"]
    _, ends, backs = again(split)
    leaves = in_game_seconds(split, 0xe, "b-button")
    assert len(leaves) == 1 and leaves[0] > backs[1], (leaves, backs)

    host, guest = paths["game-link-again-host"], paths["game-link-again-guest"]
    own = dict((n, PLAY.online_loopback(menus.script_settings(n)[0]["--online-loopback"][-1])) for n in (host, guest))
    assert own[host][1:] == [own[guest][0]] and own[guest][1:] == [own[host][0]], own
    join = menu_seconds(guest, 0xd, "a-button", "joins")
    start = menu_seconds(host, 0xe, "a-button", "start entry")
    assert len(join) == 1 and len(start) == 1 and start[0] >= join[0] + 60, (join, start)
    second, ends, backs = again(host)
    assert not menu_seconds(guest, 0xe, "a-button") and not in_game_seconds(guest, 0xe, "a-button"), \
        "the guest takes the lobby's start entry"
    assert not in_game_seconds(guest, 0x7, "a-button", "ends the"), "the guest does not lead"
    dialogs = quit_dialogs(guest)
    assert [what for _, what, _ in dialogs] == ["closes"] * 2, dialogs
    assert dialogs[0][2] < ends[0], (dialogs, ends)
    between = [at for at, _, _, _, _ in game_steps(guest) if dialogs[0][2] < at < dialogs[1][0]]
    assert len(between) == 1 and between[0] >= second + 60, (between, second)
    assert dialogs[1][2] + 40 <= ends[1], (dialogs, ends)
    back = in_game_seconds(guest, 0x10, "b-button")
    leaves = in_game_seconds(guest, 0x7, "a-button", "leaves the session")
    assert len(back) == 1 and back[0] >= ends[1] + 30, (back, ends)
    assert len(leaves) == 1 and leaves[0] > back[0] and backs[1] >= leaves[0] + 10, (leaves, back, backs)


def loopback_group(paths, names):
    """The paths of a group of system link scripts, each checked to be here,
    to start a game and to name every other copy's base."""
    for name in names:
        assert name in paths, "%s.txt is not a script here" % name
    own = dict((n, PLAY.online_loopback(menus.script_settings(paths[n])[0]["--online-loopback"][-1])) for n in names)
    for n in names:
        assert sorted(own[n][1:]) == sorted(own[m][0] for m in names if m != n), (n, own)
        assert menus.GAME_START in menus.script_settings(paths[n])[0], n
    return [paths[n] for n in names]


@check
def a_new_hosts_second_game_keeps_its_order():
    """A second game hosted by a copy that took the session over
    (game-link-rehost-host, -guest, -third), and the first host back in it
    as a guest. In the lobby the third copy joins before the second, whose
    second pad signed in before that join (the copy with fewer players
    takes the host's part), and the host starts 60 s after both. In the
    first game only the host quits; the third copy's start comes 60 s after
    that at least, it ends the game, and its B on the post-game statistics
    comes 30 s after that end at least. The first host, back at the main
    menu 40 s after its quit at least, goes to the games list and joins 30 s
    after that B at least; the third copy's second A on the start entry
    comes 60 s after the join at least. In the second game every copy's
    first start comes 60 s after that A at least and its quit dialog is
    closed before the third copy's end game, which nobody else has. The
    first host leaves through the post-game statistics' leave choice before
    the third copy's B there; back in the lobby the second pad's B comes
    first, the second copy leaves through the leave choice, and the third
    copy's B leaves the lobby 25 s after that at least."""
    paths = dict((os.path.basename(p)[:-4], p) for p in scripts())
    host, second, third = loopback_group(
        paths, ("game-link-rehost-host", "game-link-rehost-guest", "game-link-rehost-third"))
    joins = dict((p, menu_seconds(p, 0xd, "a-button", "joins")) for p in (second, third))
    assert [len(j) for j in joins.values()] == [1, 1] and joins[third][0] < joins[second][0], joins
    pads = [s["time"] for s in presses(steps_of(second)) if s.get("pad", 1) == 2 and s["time"] is not None
            and s["time"] < joins[second][0] and menus.expected_screen(s["note"]) == 0xa7]
    assert len(pads) == 1, pads
    start = menu_seconds(host, 0xe, "a-button", "start entry")
    assert len(start) == 1 and start[0] >= joins[second][0] + 60, (start, joins)

    quit_ = in_game_seconds(host, 0x7, "a-button", "leaves the game")
    assert len(quit_) == 1, quit_
    starts = dict((p, [at for at, pad, button, _, _ in game_steps(p) if button == "start-button" and pad == 1])
                  for p in (host, second, third))
    ends = in_game_seconds(third, 0x7, "a-button", "ends the")
    backs = in_game_seconds(third, 0x10, "b-button")
    assert len(ends) == 2 and len(backs) == 2 and starts[third][0] >= quit_[0] + 60, (starts, ends, backs, quit_)
    assert ends[0] + 30 <= backs[0] and ends[1] + 30 <= backs[1], (ends, backs)
    for p in (host, second):
        assert not in_game_seconds(p, 0x7, "a-button", "ends the"), "%s does not lead the second game" % p
    menu = in_game_seconds(host, 0x6, "a-button")
    joined = in_game_seconds(host, 0xd, "a-button", "joins")
    again = in_game_seconds(third, 0xe, "a-button", "start entry again")
    assert len(menu) == 1 and menu[0] >= quit_[0] + 40, (menu, quit_)
    assert len(joined) == 1 and joined[0] >= backs[0] + 30, (joined, backs)
    assert len(again) == 1 and again[0] >= joined[0] + 60, (again, joined)
    for p in (host, second, third):
        later = [at for at in starts[p] if at > again[0]]
        assert later and later[0] >= again[0] + 60, (p, starts[p], again)
        dialogs = [x for x in quit_dialogs(p) if x[0] > again[0]]
        assert [what for _, what, _ in dialogs] == ["closes"] and dialogs[0][2] < ends[1], (p, dialogs, ends)
    assert not [at for at, _, _, _, _ in game_steps(second) if at < again[0]], "the second copy presses nothing before"

    leaves = dict((p, in_game_seconds(p, 0x7, "a-button", "leaves the session")) for p in (host, second))
    stats = in_game_seconds(host, 0x10, "b-button")
    assert len(stats) == 1 and stats[0] >= ends[1] + 30, (stats, ends)
    assert [len(x) for x in leaves.values()] == [1, 1] and leaves[host][0] + 10 <= backs[1], (leaves, backs)
    lobby = [(at, pad) for at, pad, button, screen, _ in game_steps(second) if screen == 0xe and button == "b-button"]
    assert [pad for _, pad in lobby] == [2, 1] and lobby[0][0] >= backs[1] + 20, (lobby, backs)
    last = in_game_seconds(third, 0xe, "b-button")
    assert len(last) == 1 and last[0] >= leaves[second][0] + 25, (last, leaves)


@check
def a_lobby_back_from_a_game_takes_a_guest_or_a_new_type():
    """The other second games. A guest that joins a lobby its host
    has come back to (game-link-back-host, game-link-back-guest): the host
    starts alone, ends the game and goes back; its second A on the start
    entry comes late enough after its first level's start that the guest's
    join, on the run's clock, falls between the two on a level that began
    up to 90 s late, and the first A comes at 600 s at least, after the map
    copies of start-up; the guest closes one quit dialog, then takes the
    next one's first choice 40 s later at least, and the host's second B on
    the post-game statistics comes 60 s after that (counted from the second
    A). A leader's B on the statistics comes 90 s after its end game at
    least: the finish countdown took up to 60 s of the run's clock. The game type changed between two games (game-split-screen-type,
    and the pair game-link-type-host, game-link-type-guest): after the B on
    the first post-game statistics the leader takes the lobby's second
    entry, the game types and a variant before its A on the start entry,
    and in the second game alone each copy opens change teams (0xc6), which
    the pause list has only for a type with teams. From the source: the
    lobby's two entries are the leader's (handle_lobby_choice), and the
    pause list has change teams fourth, only when the variant allows it."""
    paths = dict((os.path.basename(p)[:-4], p) for p in scripts())
    with open(os.path.join(ROOT, "src", "network_session_screens.cpp")) as f:
        source = f.read()
    m = re.search(r"\nvoid c_session_lobby_screen::handle_lobby_choice\(.*?\n\{(.*?)\n\}", source, re.S)
    assert m and re.search(r"signed_in\) && network_session_manager_is_leader\(\)\)", m.group(1)), "the lobby's entries are not the leader's"
    with open(os.path.join(ROOT, "src", "mp_pause_game.cpp")) as f:
        source = f.read()
    m = re.search(r"\nc_mp_pause_game_list::c_mp_pause_game_list\(.*?\n\{(.*?)\n\}", source, re.S)
    items = re.findall(r"\.item = (\d+);", m.group(1))
    assert items == ["0", "1", "2", "3", "4", "5"] and re.search(
        r"if \(mp_pause_game_can_change_teams\(\)\)\s*\{[^}]*\.item = 3;", m.group(1)), items

    host, guest = loopback_group(paths, ("game-link-back-host", "game-link-back-guest"))
    first = menu_seconds(host, 0xe, "a-button", "start entry")
    join = menu_seconds(guest, 0xd, "a-button", "joins")
    back = in_game_seconds(host, 0x10, "b-button")
    again = in_game_seconds(host, 0xe, "a-button", "start entry again")
    assert [len(x) for x in (first, join, back, again)] == [1, 1, 2, 1], (first, join, back, again)
    assert first[0] >= 600, first
    for late in (10, 90):  # the first level's start, seconds after the A
        level = first[0] + late
        assert level + back[0] + 30 <= join[0] <= level + again[0] - 30, (late, first, back, join, again)
    ends = in_game_seconds(host, 0x7, "a-button", "ends the")
    assert len(ends) == 1 and back[0] >= ends[0] + 90, (ends, back)
    dialogs = quit_dialogs(guest)
    assert [what for _, what, _ in dialogs] == ["closes", "takes"], dialogs
    assert dialogs[1][0] >= dialogs[0][2] + 40 and back[1] >= again[0] + dialogs[1][2] + 60, (dialogs, again, back)
    mine = quit_dialogs(host)
    assert [what for _, what, _ in mine] == ["closes"] and again[0] + 40 <= mine[0][0], (mine, again)
    assert mine[0][2] <= again[0] + dialogs[1][2] - 40, (mine, dialogs)

    pair = loopback_group(paths, ("game-link-type-host", "game-link-type-guest"))
    assert "game-split-screen-type" in paths, "game-split-screen-type.txt is not a script here"
    for path in (paths["game-split-screen-type"], pair[0]):
        steps = [(at, button, screen) for at, _, button, screen, _ in game_steps(path)]
        back = in_game_seconds(path, 0x10, "b-button")
        way = [(b, screen) for at, b, screen in steps if back[0] < at]
        assert way[:11] == [
            ("dpad-right", 0xe), ("a-button", 0xe), ("dpad-down", 0x17), ("a-button", 0x17), ("dpad-up", 0xcf),
            ("dpad-up", 0xcf), ("dpad-up", 0xcf), ("a-button", 0xcf), ("a-button", 0xd0), ("dpad-left", 0xe),
            ("a-button", 0xe)], (path, way[:11])
        again = [at for at, b, screen in steps if screen == 0xe and b == "a-button"][-1]
        teams = in_game_seconds(path, 0xc3, "a-button", "change teams")
        pages = in_game_seconds(path, 0xc6, "b-button")
        ends = in_game_seconds(path, 0x7, "a-button", "ends the")
        assert len(teams) == 1 and len(pages) == 1 and len(ends) == 2, (path, teams, pages, ends)
        assert again + 70 <= teams[0] < pages[0] < ends[1], (path, again, teams, ends)
        assert ends[0] + 90 <= back[0] and ends[1] + 90 <= back[1], (path, ends, back)
    host, guest = pair
    join = menu_seconds(guest, 0xd, "a-button", "joins")
    first = menu_seconds(host, 0xe, "a-button", "start entry")
    assert len(join) == 1 and len(first) == 1 and first[0] >= join[0] + 60, (join, first)
    again = in_game_seconds(host, 0xe, "a-button", "start entry")
    teams = in_game_seconds(guest, 0xc3, "a-button", "change teams")
    pages = in_game_seconds(guest, 0xc6, "b-button")
    ends = in_game_seconds(host, 0x7, "a-button", "ends the")
    assert len(again) == 1 and len(teams) == 1 and teams[0] >= again[0] + 70, (again, teams)
    assert not [at for at, _, _, _, _ in game_steps(guest) if at < again[0]], "the guest presses nothing before"
    assert pages[0] + 30 <= ends[1], (pages, ends)
    stats = in_game_seconds(guest, 0x10, "b-button")
    leaves = in_game_seconds(guest, 0x7, "a-button", "leaves the session")
    back = in_game_seconds(host, 0x10, "b-button")
    assert len(stats) == 1 and stats[0] >= ends[1] + 90, (stats, ends)
    assert len(leaves) == 1 and back[1] >= leaves[0] + 10, (leaves, back)


def dialogs_end(dialogs):
    """The second of the last quit dialog's closing or taking press."""
    return max(at for _, _, at in dialogs)


def script_header(path):
    """A script's opening comment as one line of words."""
    words = []
    with open(path) as f:
        for line in f:
            if not line.startswith("#"):
                break
            words.append(line[1:].strip())
    return " ".join(words)


def guest_leave_time(steps):
    """When a joining copy leaves its lobby: its A on the leave dialog, or a
    B on the lobby that leaves it; None when it never does."""
    times = [s["time"] for s in presses(steps)
             if (menus.expected_screen(s["note"]) == 0x7 and "leave" in s["note"]
                 and s["words"][0] == "a-button")
             or (menus.expected_screen(s["note"]) == 0xe and s["words"][0] == "b-button"
                 and "leaves" in s["note"])]
    return max(times) if times else None


@check
def hosts_wait_for_their_guests():
    """A joining copy (a script whose opening comment says "run with
    NAME.txt", NAME a hosting script) and its host name each other's base,
    and when the host's lobby B is written for a lobby the other copy has
    left (join-host.txt, join-host-waits.txt: the host then leaves with no
    dialog), the guest leaves at least 25 s before it (round
    248's join-guest-four.txt signs three more players in first, so it
    pairs with join-host-waits.txt, whose B comes at 840 s)."""
    paths = dict((os.path.basename(p)[:-4], p) for p in scripts())
    pairs = 0
    for name, path in sorted(paths.items()):
        m = re.search(r"\(run with ([\w-]+)\.txt", script_header(path))
        if not m or not m.group(1).startswith("join-host") or name.startswith("join-host"):
            continue
        host = m.group(1)
        assert host in paths, "%s names %s.txt, which is not a script here" % (name, host)
        own, _ = menus.script_settings(path)
        host_own, _ = menus.script_settings(paths[host])
        bases = PLAY.online_loopback(own["--online-loopback"][-1])
        host_bases = PLAY.online_loopback(host_own["--online-loopback"][-1])
        assert host_bases[0] in bases[1:] and bases[0] in host_bases[1:], \
            "%s and %s do not name each other's base: %s, %s" % (name, host, bases, host_bases)
        waits = [s["time"] for s in presses(steps_of(paths[host]))
                 if menus.expected_screen(s["note"]) == 0xe and s["words"][0] == "b-button"
                 and "has left it" in s["note"]]
        if not waits:
            continue
        leave = guest_leave_time(steps_of(path))
        assert leave is not None, "%s never leaves %s's lobby" % (name, host)
        assert leave + 25 <= min(waits), "%s leaves at %s s, %s's B comes at %s s" % (
            name, leave, host, min(waits))
        pairs += 1
    assert pairs >= 4, pairs


@check
def screen_names_from_source():
    names = menus.screen_names()
    want = {6: "c_main_menu_screen", 9: "c_press_start_screen", 0x13: "c_settings_screen",
            0x1e: "c_4way_signin_screen", 7: "c_dialog_choice_screen", 8: "c_dialog_ok_screen",
            0xa7: "c_virtual_keyboard_screen"}
    # the profile settings screens on c_profile_setting_screen (a base that passes
    # the id on), the emblem screens' ids from emblem_screen_id(mode), and
    # the controller settings' pages
    want.update({0x32: "c_player_color_screen", 0x34: "c_player_model_screen", 0x31: "c_player_emblem_screen",
                 0xe9: "c_player_emblem_screen", 0x29: "c_thumbstick_settings_screen", 0x28: "c_button_settings_screen",
                 0x2a: "c_look_sensitivity_settings_screen", 0x2b: "c_invert_look_settings_screen",
                 0x2c: "c_auto_level_settings_screen", 0xb7: "c_vibration_settings_screen",
                 0x19: "c_squad_privacy_screen", 0xce: "c_custom_game_maps_screen",
                 0xcf: "c_variant_game_engine_type_screen",
                 0xeb: "c_thumbstick_settings_screen", 0xea: "c_button_settings_screen"})
    for sid, name in want.items():
        assert name in names.get(sid, "").split("/"), "0x%x: %s" % (sid, names.get(sid))
    # a mode passed where the screen id is not (the playlist and emblem
    # screens' constructors take a mode fourth) names no screen
    for sid in (0, 1, 2):
        assert sid not in names, "0x%x: %s" % (sid, names[sid])
    for path in scripts():
        for s in PLAY.read_script(path)[0]:
            e = menus.expected_screen(s["note"])
            if e not in (None, "any"):
                assert e in names, "%s line %d names screen 0x%x, which no source file builds" % (
                    os.path.basename(path), s["line"], e)


MEMBERS = {"0": "window_0", "1.4": "windows_1[4]", "1.0": "windows_1[0]", "2": "window_2",
           "3.4": "windows_3[4]", "3.0": "windows_3[0]", "4": "window_4", "5.4": "windows_5[4]",
           "5.3": "windows_5[3]", "5.2": "windows_5[2]", "5.1": "windows_5[1]",
           "5.0": "windows_5[0]", "other": "default_window"}


@check
def window_offsets_in_the_consoles_layout():
    clang = shutil.which("clang++")
    if not clang:
        raise Skip("no clang++")
    lines = ['#include "window_channels.h"', '#include "dialog_screens.h"', '#include "input_gamepads.h"']
    for i, (window, off) in enumerate(menus.WINDOWS):
        lines.append("typedef char w%d[(offsetof(c_window_manager, %s) + offsetof(c_window_channel, current) == "
                     "0x%x) ? 1 : -1];" % (i, MEMBERS[window], off))
    lines.append("typedef char s0[(offsetof(c_ui_screen, screen_id) == 0x%x) ? 1 : -1];" % menus.SCREEN_ID)
    lines.append("typedef char d0[(offsetof(c_dialog_screen, dialog_id) == 0x%x) ? 1 : -1];" % menus.DIALOG_ID)
    lines.append("typedef char i0[(offsetof(s_input_globals, gamepad_states) == 0x%x) ? 1 : -1];" % menus.INPUT_STATES)
    lines.append("typedef char i1[(sizeof(s_input_controller_sample) == 0x%x) ? 1 : -1];" % menus.INPUT_STATE_SIZE)
    lines.append("typedef char i2[(offsetof(s_input_controller_sample, analog_button_frames_down) == 0x%x) ? 1 : -1];"
                 % menus.ANALOG_FRAMES)
    lines.append("typedef char i3[(offsetof(s_input_controller_sample, button_frames_down) == 0x%x) ? 1 : -1];"
                 % menus.BUTTON_FRAMES)
    # the row with the focus (read_focus): the widget, the list, the item and
    # the record pool
    lines += ['#include "data_array.h"', '#include "screen_widgets.h"']
    for i, (record, field, off) in enumerate((
            ("c_window_channel", "focus", menus.WINDOW_FOCUS + 0x8), ("c_window_channel", "current", 0x8),
            ("c_ui_widget", "type", menus.WIDGET_TYPE), ("c_ui_widget", "parent", menus.WIDGET_PARENT),
            ("c_ui_widget", "child", menus.WIDGET_CHILD), ("c_ui_widget", "next", menus.WIDGET_NEXT),
            ("c_ui_item_list", "data", menus.LIST_DATA), ("c_ui_list_entry", "datum_index", menus.ITEM_DATUM),
            ("s_record_pool", "maximum_count", menus.POOL_MAXIMUM), ("s_record_pool", "size", menus.POOL_SIZE),
            ("s_record_pool", "high_water_index", menus.POOL_HIGH_WATER), ("s_record_pool", "data", menus.POOL_DATA),
            ("s_record_pool", "bitmap", menus.POOL_BITMAP))):
        lines.append("typedef char f%d[(offsetof(%s, %s) == 0x%x) ? 1 : -1];" % (i, record, field, off))
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        src = os.path.join(d, "offsets.cpp")
        with open(src, "w") as f:
            f.write("\n".join(lines) + "\n")
        cmd = [clang, "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2",
               "-std=gnu++98", "-fsyntax-only", "-fms-extensions", "-fms-compatibility", "-fasm-blocks",
               "-Xclang", "-fno-wchar", "-fno-exceptions", "-fno-rtti", "-fmax-type-align=4", "-w",
               "-include", "port/compat/msvc.h", "-Iport/compat", "-Iport/platform", "-Iinclude", src]
        p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stderr[-2000:]


@check
def read_buttons_follow_the_games_order():
    """The counts the runner reads are the ones input_read_gamepads keeps for
    the buttons the scripts press: analog button j from the pad's analog
    byte g_input_analog_button_index_table[j], digital button j from the mask g_input_digital_button_mask_table[j]; the
    runtime's names put A, B, X, Y first among the analog buttons and the
    d-pad up, down, left, right, start and back at bits 0x01 to 0x20."""
    with open(os.path.join(ROOT, "src", "input_gamepads.cpp")) as f:
        text = f.read()
    import re
    analog = [int(x, 0) for x in re.search(r"g_input_analog_button_index_table\[[^]]*\]\s*=\s*\{([^}]*)\}", text).group(1).split(",")]
    masks = [int(x, 0) for x in re.search(r"g_input_digital_button_mask_table\[[^]]*\]\s*=\s*\{([^}]*)\}", text).group(1).split(",")]
    runtime = {"a-button": ("analog", 0), "b-button": ("analog", 1), "x-button": ("analog", 2),
               "y-button": ("analog", 3), "black-button": ("analog", 4), "white-button": ("analog", 5),
               "left-trigger": ("analog", 6), "right-trigger": ("analog", 7), "dpad-up": ("bits", 0x01), "dpad-down": ("bits", 0x02),
               "dpad-left": ("bits", 0x04), "dpad-right": ("bits", 0x08), "start-button": ("bits", 0x10),
               "back-button": ("bits", 0x20), "left-thumb": ("bits", 0x40), "right-thumb": ("bits", 0x80)}
    # (a button a script may press and the runner does not read would be
    # "not read" in every run)
    assert sorted(menus.READ_BUTTONS) == sorted(PLAY.BUTTONS), menus.READ_BUTTONS
    for button, off in menus.READ_BUTTONS.items():
        kind, value = runtime[button]
        if kind == "analog":
            assert menus.ANALOG_FRAMES <= off < menus.BUTTON_FRAMES, button
            assert analog[off - menus.ANALOG_FRAMES] == value, button
        else:
            assert menus.BUTTON_FRAMES <= off < menus.BUTTON_FRAMES + 8, button
            assert masks[off - menus.BUTTON_FRAMES] == value, button
    assert [menus.dpad_moves(n) for n in range(6)] == [0, 1, 1, 2, 3, 4]


@check
def dry_run_commands():
    """Gated runs (the default) leave link.py's sampler off, since it stops
    and resumes the game itself; ungated runs read the screens with it."""
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run"],
                         cwd=ROOT, capture_output=True, text=True)
    assert out.returncode == 0, out.stdout + out.stderr
    lines = out.stdout.splitlines()
    assert len(lines) == len(scripts()), lines
    for line in lines:
        assert "port/play/run.py" in line and "--no-trace" in line, line
        assert "--sample" not in line and "--watch" not in line, line
        assert "--data" not in line and "--png" not in line, line
    native = [line for line in lines if "--online-loopback" in line]
    assert native and all(re.search(r"--tag menus-\S+", line) for line in native), native
    # a script with a line port/play's reader cannot read (a tap while it
    # knows none, a pad word) runs from its followed copy; one it reads
    # whole goes as it is; and a dry run writes no copy (a run in progress
    # may be following one of that name)
    held = dict((os.path.basename(path), bool(menus.split_held(path, PLAY)[1])) for path in scripts())
    # a game-start script goes whole too: the runtime makes its level mark,
    # and it keeps its map copies
    game = dict((os.path.basename(path), menus.level_offsets(path)[1] is not None) for path in scripts())
    # the second-player scripts at least, while port/play's reader knows no
    # pad word; none once it knows both forms
    knows_all = menus.reader_knows(PLAY, "pad") and menus.reader_knows(PLAY, "tap")
    assert any(held.values()) != knows_all, (knows_all, held)
    assert any(game.values()), game
    for line in lines:
        name = re.search(r"--name menus-(\S+)", line).group(1) + ".txt"
        follows = "--env=%s" % menus.FOLLOW_ENV in line
        assert follows == held[name] and ("/run-scripts/" in line) == held[name], (name, held[name], line)
        assert ("--cache" in line) == game[name], line
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--level-mark", "runner"],
                         cwd=ROOT, capture_output=True, text=True)
    assert out.returncode == 2 and "--level-mark" in out.stderr, out.stdout + out.stderr
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        # with a reader that knows no tap a script that taps runs from a
        # copy, which a dry run names and does not write
        tapped = os.path.join(d, "tapped.txt")
        with open(tapped, "w") as f:
            f.write("# tapped\n60 press start-button 8 # title screen [0x9]: start\n"
                    "100 tap dpad-up # main menu [0x6]: up\n")
        out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--menus-out", d,
                              "--reader", older_reader_file(d), tapped], cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 0, out.stdout + out.stderr
        assert os.path.join(d, "run-scripts") in out.stdout, out.stdout
        assert not os.path.exists(os.path.join(d, "run-scripts")), "a dry run wrote the run copies"
    # --no-gate needs --dpad-hold only for a script that holds the d-pad;
    # the scripts here tap it, so their ungated runs read with the sampler
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--no-gate"], cwd=ROOT,
                         capture_output=True, text=True)
    assert out.returncode == 0 and all("--sample" in line for line in out.stdout.splitlines()), out.stdout
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        held = os.path.join(d, "held.txt")
        with open(held, "w") as f:
            f.write("# held\n60 press start-button 8 # title screen [0x9]: start\n"
                    "100 press dpad-up 8 # main menu [0x6]: up\n")
        out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--no-gate", held],
                             cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 1 and "--dpad-hold" in out.stdout, out.stdout
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--no-gate",
                              "--dpad-hold", "1.5", "--menus-out", d], cwd=ROOT, capture_output=True, text=True)
    assert out.returncode == 0, out.stdout + out.stderr
    lines = out.stdout.splitlines()
    assert len(lines) == len(scripts()), lines
    for line in lines:
        assert "--sample" in line, line
        assert line.count("--watch") == len(menus.WINDOWS) + len(menus.DIALOG_WINDOWS), line
    # --spread: the scripts with no tag of their own take the listed tags in
    # turn; the native-network scripts keep theirs
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--parallel", "--spread",
                          "menus,menus-b"], cwd=ROOT, capture_output=True, text=True)
    assert out.returncode == 0, out.stdout + out.stderr
    tags = [re.search(r"--tag (\S+)", line).group(1) for line in out.stdout.splitlines()]
    own = [t for t in tags if t not in ("menus", "menus-b")]
    plain = [t for t in tags if t in ("menus", "menus-b")]
    given = set(menus.script_settings(path)[0].get("--tag", [""])[-1] for path in scripts()) - {""}
    assert own and set(own) == given and "menus-online" in given, (tags, given)
    assert plain == ["menus", "menus-b"] * (len(plain) // 2) + ["menus"] * (len(plain) % 2), tags
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--spread", "menus,menus-b"],
                         cwd=ROOT, capture_output=True, text=True)
    assert out.returncode == 1 and "--parallel" in out.stdout, out.stdout


@check
def dpad_hold_copy_changes_only_the_holds():
    """--dpad-hold plays a copy of each script whose held d-pad presses
    have the hold given and whose every other character and line number
    is the script's own (taps stay as they are). The scripts here tap the
    d-pad, so this is tried on a script of held presses."""
    held_script = textwrap.dedent("""\
        # a held d-pad test path
        60    press start-button 8    # title screen [0x9]: start
        100   press dpad-up 8         # main menu [0x6]: up
        125   press dpad-up 6         # main menu [0x6]: up
        150   tap dpad-down           # main menu [0x6]: down
        175   press b-button 8        # main menu [0x6]: B
    """)
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        script = os.path.join(d, "held.txt")
        with open(script, "w") as f:
            f.write(held_script)
        out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--dpad-hold", "3.5",
                              "--menus-out", d, script], cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 0, out.stdout + out.stderr
        copy = os.path.join(d, "scripts", "held.txt")
        # the copy goes to port/play as it is when its reader knows taps,
        # else through its followed run copy
        given = os.path.join(d, "run-scripts", "held.txt") if menus.split_held(copy, PLAY)[1] else copy
        assert "--script " + given + " " in out.stdout, out.stdout
        own = held_script.splitlines()
        with open(copy) as f:
            held = f.read().splitlines()
        assert len(own) == len(held)
        changed = [(a, b) for a, b in zip(own, held) if a != b]
        assert [b.split()[:4] for _, b in changed] == [["100", "press", "dpad-up", "3.5"],
                                                       ["125", "press", "dpad-up", "3.5"]], changed
        assert all(a.split("#")[1] == b.split("#")[1] for a, b in changed), changed
        steps = presses(menus.read_steps(PLAY, copy)[0])
        assert [s["line"] for s in steps] == [2, 3, 4, 5, 6], steps
        bad = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--dpad-hold", "9",
                              "--menus-out", d, script], cwd=ROOT, capture_output=True, text=True)
        assert bad.returncode == 1 and "--dpad-hold" in bad.stdout, bad.stdout


@check
def slack_waits_longer_for_each_games_start_and_end():
    """--slack plays copies of the game-start scripts, line for line the
    scripts, with other waits only: every step of a group after a game's
    start, and again every step at or after its first B on the post-game
    statistics, comes that much later, on one clock for all its copies,
    and the time limit grows by it for each such moment and once more. On a
    small pair whose guest joins between two games every number is known:
    the guest's join moves with the first game's start and end and its
    steps in the second game with the second's. On the scripts here, group
    by group, every group has two such moments for each of its games, four at
    most (and the two paths of kept variants more, with three and four games;
    a copy that joins a
    game already going adds its own level), no
    script loses a step, and the checks of the copies' order hold on the
    copies too."""
    host = textwrap.dedent("""\
        # a hosting copy
        # menus: --seconds 900 --online-loopback 51800,51900 --game-start --cache c
        60    press start-button 8    # title screen [0x9]: start
        88    press a-button 8        # lobby [0xe]: A on the start entry
        level mark                    # [any]: the first level (at 100 s)
        +50   tap a-button            # dialog [0x7]: A ends the first game
        +50   tap b-button            # post-game statistics [0x10]: B
        +200  tap a-button            # lobby [0xe]: A on the start entry again
        +88   pad 2 tap a-button      # dialog [0x7]: A ends the second game
        +62   tap b-button            # post-game statistics [0x10]: B
        +25   tap b-button            # lobby [0xe]: B leaves
    """)
    guest = textwrap.dedent("""\
        # a copy that joins between the games
        # menus: --seconds 800 --online-loopback 51900,51800 --game-start --cache d
        60    press start-button 8    # title screen [0x9]: start
        300   tap a-button            # games [0xd]: A joins it
        level mark                    # [any]: this copy's first level (at 412 s)
        +130  tap start-button        # in the game [any]: start
        +8    tap b-button            # post-game statistics [0x10]: B
        +25   tap b-button            # games [0xd]: B back
    """)

    def words(text):
        return [(line.split()[0], line.split("#", 1)[1]) for line in text.splitlines()
                if line.split("#", 1)[0].strip()]

    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        paths = []
        for name, text in (("a-host.txt", host), ("a-guest.txt", guest), ("plain.txt", host.replace(
                " --game-start --cache c", ""))):
            paths.append(os.path.join(d, name))
            with open(paths[-1], "w") as f:
                f.write(text)
        copies = menus.slack_copies(PLAY, paths, 40, os.path.join(d, "copies"))
        assert sorted(copies) == sorted(paths[:2]), copies
        got = []
        for path in paths[:2]:
            with open(copies[path]) as f:
                got.append(f.read())
        assert [w for w, _ in words(got[0])] == ["60", "88", "level", "+90", "+90", "+200", "+128", "+102", "+25"], got[0]
        # the guest's own B on the second game's statistics (138 s into its
        # level, 450 s on the host's clock) is the second moment
        assert [w for w, _ in words(got[1])] == ["60", "380", "level", "+170", "+48", "+25"], got[1]
        assert "--seconds 1100 " in got[0] and "--seconds 1000 " in got[1], got
        for old, new in zip((host, guest), got):
            assert [n for _, n in words(old)] == [n for _, n in words(new)], new
            assert len(old.splitlines()) == len(new.splitlines()), new
        for value in ("0", "-5", "601"):
            bad = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--slack=" + value,
                                  "--menus-out", d, paths[0]], cwd=ROOT, capture_output=True, text=True)
            assert bad.returncode == 1 and "--slack" in bad.stdout, bad.stdout

        everything = scripts()
        out = os.path.join(d, "all")
        by_name = dict((os.path.basename(p)[:-4], p) for p in everything)
        copies = {}
        for name, path in by_name.items():      # each group as its scripts' opening comments run it
            header = re.sub(r"- (?=[a-z])", "-", script_header(path))
            m = re.search(r"python3 port/menus/run\.py ((?:[\w-]+ )+)--parallel", header)
            group = m.group(1).split() if m else [name]
            if group[0] == name:
                copies.update(menus.slack_copies(PLAY, [by_name[n] for n in group], 80, out))
        games = [p for p in everything if menus.GAME_START in menus.script_settings(p)[0]]
        assert sorted(copies) == sorted(games) and len(games) >= 40, len(games)
        for path in games:
            with open(path) as f:
                old = f.read()
            with open(copies[path]) as f:
                new = f.read()
            assert [n for _, n in words(old)] == [n for _, n in words(new)], path
            more = [float(re.search(r"--seconds[ =]([0-9.]+)", x).group(1)) for x in (old, new)]
            # (a start and an end for each game the script itself starts, and once more; a campaign's level has no end)
            own = len(re.findall(r"A on the start entry", old))
            alone = "--online-loopback" not in menus.script_settings(path)[0]
            wide = (80, 80 * (own + 1)) if menus.CAMPAIGN in menus.script_settings(path)[0] else (80 * (2 * own + 1),) if alone \
                else (240, 320, 400, 480, 560)
            assert more[1] - more[0] in wide, (path, more, wide)
            assert not menus.check_script(PLAY, copies[path])[1], path
        for path in everything:
            if path not in copies:
                shutil.copy(path, out)
        kept, menus.SCRIPTS = menus.SCRIPTS, out
        try:
            for fn in (link_games_keep_their_order, lead_and_two_player_games_keep_their_order,
                       handed_on_lead_and_two_player_leaders_quit_keep_their_order,
                       a_new_hosts_second_game_keeps_its_order,
                       a_lobby_back_from_a_game_takes_a_guest_or_a_new_type):
                fn()
        finally:
            menus.SCRIPTS = kept


@check
def pace_shortens_every_wait_alike():
    """--pace plays copies of the scripts, line for line the scripts, with
    every wait times the factor: each step's second and each step's seconds
    after the level mark, so that the copies of a group keep their order,
    whatever it is. A hold is shortened too but never below PACE_HOLD (nor
    is a shorter one made longer), a time counted in the game's reads or
    ticks stays, and the time limit keeps PACE_ROOM for the waits that are
    the game's own; a path that walks in its game keeps the whole of it. On every script here: the same steps, comments, rows
    and level mark, and nothing the format check says no to."""
    text = textwrap.dedent("""\
        # a script with every kind of line
        # menus: --seconds 900 --game-start --cache c
        60    press start-button 8    # title screen [0x9]: start
        190   pad 2 plug              # [any]: the second gamepad goes in
        200   pad 2 press a-button 3  # sign-in [0x1e]: the second player's A
        210   press a-button          # lobby [0xe]: A on the start entry
        level mark                    # [any]: the level
        +50   tap start-button        # in the game [any]: start, 8 s "60 press" words of a comment stay
        +1    pad 2 tap a-button      # pause screen [0xc3 1/4]: A
        +4r   tap b-button            # pause screen [0xc3]: B
    """)
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path, out = os.path.join(d, "p.txt"), os.path.join(d, "copies")
        with open(path, "w") as f:
            f.write(text)
        with open(menus.pace_copy(path, 0.5, out)) as f:
            got = f.read().splitlines()
        assert [line.split("#")[0].split() for line in got[2:]] == [
            "30 press start-button 4".split(), "95 pad 2 plug".split(), "100 pad 2 press a-button 2".split(),
            "105 press a-button 0.5".split(), "level mark".split(), "+25 tap start-button".split(),
            "+0.5 pad 2 tap a-button".split(), "+4r tap b-button".split()], got
        assert got[0] == text.splitlines()[0] and "--seconds %d " % (450 + menus.PACE_ROOM) in got[1], got[:2]
        assert [g.split("#", 1)[1] for g in got[2:]] == [t.split("#", 1)[1] for t in text.splitlines()[2:]], got
        # a path that walks in its game keeps its own limit where the runner makes the readings, and only there
        walks = os.path.join(d, "w.txt")
        with open(walks, "w") as f:
            f.write(text + "    +60   tap dpad-left           # in the game [any]: nothing {game primes 2}\n".lstrip())
        for of, reads, most in ((path, True, 450 + menus.PACE_ROOM), (walks, False, 450 + menus.PACE_ROOM), (walks, True, 900)):
            with open(menus.pace_copy(of, 0.5, out, reads)) as f:
                said = f.read().splitlines()
            assert "--seconds %d " % most in said[1] and said[2].split()[0] == "30", (of, reads, said[:3])
        for path in scripts():
            copy = menus.pace_copy(path, 0.4, out)
            assert not menus.check_script(PLAY, copy)[1], path
            old, new = menus.read_steps(PLAY, path)[0], menus.read_steps(PLAY, copy)[0]
            assert len(old) == len(new), path
            for a, b in zip(old, new):
                assert [a[k] for k in ("line", "action", "pad", "note")] == [b[k] for k in (
                    "line", "action", "pad", "note")], (path, a, b)
                assert a["time"] is None or abs(a["time"] * 0.4 - b["time"]) < 0.011, (path, a, b)
            (was, mark), (now, same) = menus.level_offsets(path), menus.level_offsets(copy)
            # (each wait is rounded to a hundredth, so a sum of them may be off by a few)
            assert mark == same and sorted(was) == sorted(now) and all(
                abs(was[n] * 0.4 - now[n]) < 0.3 for n in was), path
        for option, value in (("--pace", "0.04"), ("--pace", "1.2"), ("--draw-frames", "0"), ("--draw-frames", "9s"),
                              ("--draw-frames", "often")):
            bad = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", option, value,
                                  "--menus-out", d, os.path.join(d, "p.txt")], cwd=ROOT, capture_output=True, text=True)
            assert bad.returncode == 1 and option in bad.stdout, (option, value, bad.stdout)
        # both options reach port/play's command, and the table says so
        run = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--pace", "0.5",
                              "--draw-frames", "1s", "--menus-out", d, os.path.join(d, "p.txt")], cwd=ROOT,
                             capture_output=True, text=True)
        assert run.returncode == 0 and "--env=HALO2_PORT_DRAW_FRAMES=1s" in run.stdout, run.stdout + run.stderr
        assert "--seconds %d " % (450 + menus.PACE_ROOM) in run.stdout and os.path.join(d, "scripts") in run.stdout
        plain = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--menus-out", d,
                                os.path.join(d, "p.txt")], cwd=ROOT, capture_output=True, text=True)
        assert plain.returncode == 0 and "DRAW_FRAMES" not in plain.stdout and "--seconds 900 " in plain.stdout
    said = menus.table_text("p", {"pace": 0.4, "draw frames": "1s"}, [], [], {}, {})
    assert "every wait of the script times 0.4" in said and "one every 1 s" in said, said
    assert "pace:" not in menus.table_text("p", {}, [], [], {}, {})


def ready_drive(drivers, show, until, step=0.02):
    """Plays StepDrivers on a clock of its own, no game: SHOW(name, second,
    presses made so far by all as [(second, name, text)]) gives (screen on
    top, [row, rows] or None, tick, the newest picture (frame, black) or
    None). Returns the lines added."""
    added = []
    for i in range(int(until / step) + 1):
        now = i * step
        for d in drivers:
            top, row, tick, picture = show(d.who, now, added)
            before = d.count
            d.add = lambda text, d=d: added.append((round(now, 2), d.who, text.strip()))
            d.see(now, top, row, tick)
            d.poll(now, now, picture)
            assert d.count - before in (0, 1, 2), "%d lines in one look" % (d.count - before)
        if all(d.over(now) for d in drivers):
            break
    return added


def ready_pair(texts, most=20.0, ends=6):
    """StepDrivers of the scripts TEXTS ({name: text}), one game's copies."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        paths = []
        for name, text in texts:
            paths.append(os.path.join(d, name + ".txt"))
            with open(paths[-1], "w") as f:
                f.write("# a copy\n# menus: --seconds 60\n" + textwrap.dedent(text))
        clock = menus.ReadyClock(len(paths))
        out = []
        for path, times in zip(paths, menus.ready_times(PLAY, paths)):
            steps, problems = menus.ready_steps(PLAY, path)
            assert not problems, problems
            name = os.path.basename(path)[:-4]
            out.append(menus.StepDriver(name, steps, times, clock, 0, None, most, ends))
            clock.begin(name, 0.0)
        return out


@check
def ready_presses_wait_for_their_screen_and_row():
    """--ready: a press is made once the screen and the row its comment names
    are up, not at its time alone, and as a tap; the other copy's later steps
    wait with it, and its earlier ones do not. A game that stands still after
    a press gets the next one only when it has run again. A press whose
    screen never comes is made after the longest wait, is named, and the
    second one ends the run."""
    texts = [("one", """\
        1     press start-button 2    # title screen [0x9]: start
        2     tap dpad-up             # main menu [0x6 1/5]: up
        3     press a-button 2        # main menu [0x6 5/5]: A
        4     press b-button 2        # [any]: B
    """), ("two", """\
        1.5   pad 2 plug              # [any]: the second gamepad
        2.5   pad 2 tap b-button      # [any]: B
    """)]

    def slow(name, now, added):
        """The menu opens at 8 s, its focus moves at 12 s; the game's ticks
        stand still from the A to 20 s."""
        a = [t for t, who, text in added if who == "one" and text == "+0 tap a-button"]
        still = min(now, a[0]) if a and now < 20 else now
        return (6 if now >= 8 else 9), ([5, 5] if now >= 12 else [1, 5]) if now >= 8 else None, int(still * 30), None

    one, two = ready_pair(texts)
    added = ready_drive([one, two], slow, 60)
    at = dict(((who, text), t) for t, who, text in added)
    assert [text for t, who, text in added if who == "one"] == [
        "+0 tap start-button", "+0 tap dpad-up", "+0 tap a-button", "+0 tap b-button"], added
    assert abs(at["one", "+0 tap start-button"] - 1.0) < 0.11 and abs(at["two", "+0 pad 2 plug"] - 1.5) < 0.11, added
    up, a, b = (at["one", "+0 tap " + w] for w in ("dpad-up", "a-button", "b-button"))
    assert 8 + menus.READY_SCREEN - 0.01 <= up <= 8 + menus.READY_SCREEN + 0.11, added
    assert 12 + menus.READY_ROW - 0.01 <= a <= 12 + menus.READY_ROW + 0.11, added
    assert 20 <= b <= 20.8, "B came %.2f s into a game that stood still until 20 s" % b
    # the second copy's B at 2.5 s waits as long as the first copy's step at 2 s did
    assert abs(at["two", "+0 pad 2 tap b-button"] - (up + 0.5)) < 0.11, added
    assert one.failed == two.failed == [] and one.lines == {1: 3, 2: 4, 3: 5, 4: 6}, (one.failed, one.lines)
    assert "of which 3 waited" in menus.ready_words({"made": one.made, "failed": [], "most": 20.0}), one.made
    # a menu that opens at 8 s in a game that stands still from there to 15 s:
    # the up waits until the menu has had its time to open
    one, two = ready_pair(texts)
    added = ready_drive([one, two], lambda name, now, added: (
        6 if now >= 8 else 9, [1, 5] if now >= 8 else None, int((8 if 8 <= now < 15 else now) * 30), None), 30)
    up = [t for t, who, text in added if text == "+0 tap dpad-up"][0]
    assert 15.5 <= up <= 15.9, "up came at %.2f s into a menu that stood still until 15 s" % up
    # a screen that never comes
    one, two = ready_pair(texts, most=5.0)
    added = ready_drive([one, two], lambda name, now, added: (9, None, int(now * 30), None), 60)
    at = dict(((who, text), t) for t, who, text in added)
    assert one.failed == [4, 5] and abs(at["one", "+0 tap dpad-up"] - 7.0) < 0.2, (one.failed, added)
    assert ("one", "+0 tap b-button") not in at or at["one", "+0 tap b-button"] > at["one", "+0 tap a-button"], added
    assert "made without the screen or row" in one.over(60.0) and one.over(60.0) == two.over(60.0), one.over(60.0)
    # a copy whose run is over before its last step ends the others
    one, two = ready_pair(texts)
    two.clock.leave("two", 1.0)
    assert one.over(1.0) == "two ended before its last step", one.over(1.0)


@check
def ready_steps_count_from_the_levels_own_start():
    """--ready: the level mark goes to the runtime with the step before it,
    and the steps after it count from the moment the game's tick count went
    back (a level began), in every copy, the first press in the level only
    once the level has presented some frames; with every step made, the run
    ends on the screen its path ends on. A level that never begins ends the
    run."""
    texts = [("host", """\
        1     press start-button 2    # title screen [0x9]: start
        3     press a-button 2        # system link lobby [0xe 1/4]: A on the start entry
        level mark                    # [any]: this copy's level begins
        +10   tap start-button        # in the game [any]: start
        +5    tap b-button            # pause screen [0xc3]: B
    """), ("guest", """\
        1     press start-button 2    # title screen [0x9]: start
        2     press a-button 2        # system link games [0xd 2/?]: A joins it
        level mark                    # [any]: this copy's level begins
        +12   tap start-button        # in the game [any]: start
        +8    tap b-button            # pause screen [0xc3]: B
    """)]

    def show(name, now, added, begins={"host": 40.0, "guest": 43.0}, slow=30.0, dark=None):
        mine = [(t, text) for t, who, text in added if who == name]
        level = now >= begins[name]
        starts = [t for t, text in mine if text == "+0 tap start-button"]
        if level and len(starts) == 2:
            top = 0xc3 if not any("b-button" in text for _, text in mine) else 6
        else:
            top = None if level else 9 if not starts else 0xe if name == "host" else 0xd
        return top, [1, 4] if top == 0xe else [2, 2] if top == 0xd else None, \
            int((now - begins[name] if level else now + 100) * 30), \
            (int((begins[name] + 100) * 30 + (now - begins[name]) * slow) if level else int((now + 100) * 30),
             bool(dark and dark[0] <= now < dark[1]))

    host, guest = ready_pair(texts)
    added = ready_drive([host, guest], show, 200)
    for d, start, b in ((host, 10.0, 15.0), (guest, 12.0, 20.0)):
        mine = [(t, text) for t, who, text in added if who == d.who]
        assert [text for _, text in mine] == ["+0 tap start-button", "+0 tap a-button", "level mark",
                                              "+0 tap start-button", "+0 tap b-button"], mine
        assert mine[2][0] == mine[1][0], "the mark came %.2f s after its step" % (mine[2][0] - mine[1][0])
        # (from 43 s, when the last copy's level began)
        assert abs(mine[3][0] - (43 + start)) < 0.2 and abs(mine[4][0] - (43 + b)) < 0.9, (d.who, mine)
        assert d.failed == [], d.failed
    end = [d.over(63 + menus.READY_END + 1) for d in (host, guest)]
    assert all(w and w.endswith("after the last step") for w in end), end
    # a level that presents two frames a second: the first press waits for
    # its frames, and until one of them can have been kept
    host, guest = ready_pair(texts, most=60.0)
    added = ready_drive([host, guest], lambda *a: show(*a, slow=2.0), 300)
    first = [t for t, who, text in added if who == "host" and text == "+0 tap start-button"][1]
    shown = 40 + menus.READY_FRAMES / 2.0 + menus.READY_SHOWN
    assert shown - 0.1 <= first <= shown + 1, first
    # a black picture (from 44 to 60 s here, in both copies' levels) keeps the
    # next step back until a lit one can have been kept
    host, guest = ready_pair(texts, most=60.0)
    added = ready_drive([host, guest], lambda *a: show(*a, dark=(44.0, 60.0)), 300)
    first = [t for t, who, text in added if who == "host" and text == "+0 tap start-button"][1]
    assert 60 + menus.READY_SHOWN - 0.1 <= first <= 61 + menus.READY_SHOWN, first
    # no level at all
    host, guest = ready_pair(texts)
    ready_drive([host, guest], lambda *a: show(*a, begins={"host": 1e9, "guest": 1e9}), menus.READY_LEVEL + 60)
    assert "no level began" in (host.over(1e4) or ""), host.over(1e4)


@check
def ready_holds_a_second_games_start_until_its_level():
    """--ready: a start in a second game of one lobby names no screen to wait
    for, and the game's countdown is 10 s whatever the pace. In the copy that
    starts it and in the one that only waits, the start comes once a level has
    begun since the menus were on top, though the lobby is still there for a
    moment of it, and not in the level behind the lobby; and not while the
    joining screen is up."""
    texts = [("host", """\
        1     press start-button 2    # title screen [0x9]: start
        3     press a-button 2        # system link lobby [0xe 1/2]: A on the start entry
        level mark                    # [any]: this copy's level begins
        +2    tap b-button            # pause screen [0xc3]: B
        +8    tap a-button            # system link lobby [0xe 1/2]: A on the start entry again
        +5    tap start-button        # in the game [any]: start (the second game)
    """), ("guest", """\
        1     press start-button 2    # title screen [0x9]: start
        level mark                    # [any]: this copy's level begins
        +2    tap b-button            # pause screen [0xc3]: B
        +12   tap start-button        # in the game [any]: start (the second game)
    """)]
    second = {"host": 71.0, "guest": 72.0}      # (the first game from 20 s, the menus' level from 50 s)

    def show(name, now, added):
        began = second[name] if now >= second[name] else 50.0 if now >= 50 else 20.0 if now >= 20 else -9.0
        starts = [t for t, who, text in added if who == name and "start-button" in text]
        if now >= 50:
            top = 0xe if now < second[name] + 0.4 else 0xe7 if now < second[name] + joining else None
        else:
            top = 0xc3 if now >= 20 else 0xe if starts else 9
        return top, [1, 2], int((now - began) * 30), (int((now + 9) * 30), False)

    for joining in (1.0, 20.0):     # (the joining screen: a moment, and long after the level's first frames)
        pair = ready_pair(texts, most=60.0)
        added = ready_drive(pair, show, 140)
        for name, level in second.items():
            at = [t for t, who, text in added if who == name and "start-button" in text]
            early = max(menus.READY_FRAMES / 30.0, joining + menus.READY_SCREEN)
            assert len(at) == 2 and level + early - 0.05 <= at[1] <= level + early + 10, (name, joining, at)
        assert not any(d.failed for d in pair), [d.failed for d in pair]


@check
def ready_holds_a_start_until_the_screen_before_it_is_gone():
    """--ready: the second player's start in the game waits until the dialog
    that the first player's B closes has gone, however long it takes: the
    dialog would take the press for itself."""
    text = """\
        1     press start-button 2      # title screen [0x9]: start
        level mark                      # [any]: the game's level begins (its tick 0)
        +8    tap start-button          # in the game [any]: start opens the pause screen
        +2    tap b-button              # dialog, quit [0x7 2/2]: B closes it (no screen is left)
        +0.8  pad 2 tap start-button    # in the game [any]: the second player's start opens its pause screen
    """
    for closing in (0.1, 1.5, 12.0):

        def show(name, now, added):
            when = [t for t, who, line in added if "start-button" in line or "b-button" in line]
            top = 9 if now < 10 else None
            if len(when) >= 2 and (len(when) == 2 or now < when[2] + closing):
                top = 7
            return top, [2, 2], int((now - (10 if now >= 10 else 0)) * 30), (int(now * 30), False)

        alone = ready_pair([("one", text)], most=60.0)
        added = ready_drive(alone, show, 90)
        when = [t for t, who, line in added if "b-button" in line or "pad 2" in line]
        assert len(when) == 2 and closing + menus.READY_SCREEN - 0.05 <= when[1] - when[0] <= closing + 2.0, (closing, when)
        assert not alone[0].failed, alone[0].failed


@check
def ready_plays_every_script_in_its_groups_order():
    """--ready reads every script here: each step of the file once, its
    presses as taps, one level mark at most, the times on the group's clock
    never going back within a copy. On that clock no copy's level begins
    before the A on a start entry that starts it, or no step would ever come
    after the wait for it."""
    paths = dict((os.path.basename(p)[:-4], p) for p in scripts())
    groups, seen = [], set()
    for name in sorted(paths):
        m = re.search(r"\((?:round \d+[;,] )?run with ([\w-]+)\.txt(?:(?:,| and) ([\w-]+)\.txt)?", script_header(paths[name]))
        group = tuple(sorted(set([name] + [g for g in (m.groups() if m else ()) if g in paths])))
        if group not in groups:
            groups.append(group)
    steps_seen = starts_seen = 0
    for group in groups:
        group = [paths[n] for n in group]
        times = menus.ready_times(PLAY, group)
        starts, levels = [], []
        for path, at in zip(group, times):
            steps, problems = menus.ready_steps(PLAY, path)
            assert not problems, (path, problems)
            notes = dict((s["line"], s) for s in steps_of(path))
            assert [s["line"] for s in steps] == sorted(notes) == sorted(at), path
            order = [at[s["line"]] for s in steps]
            assert order == sorted(order), (path, order)
            assert sum(s["level"] for s in steps) == (1 if menus.level_offsets(path)[1] else 0), path
            for s in steps:
                assert s["level"] or s["text"].startswith("+0 "), s
                assert not s["press"] or " tap " in s["text"], s
                if s["press"] and s["button"] == "a-button" and s["screen"] == 0xe and \
                        "on the start entry" in notes[s["line"]]["note"]:
                    starts.append(at[s["line"]])
                if s["level"]:
                    levels.append((at[s["line"]], path))
            steps_seen += len(steps) if path not in seen else 0
            seen.add(path)
        for level, path in levels:
            if starts and menus.CAMPAIGN not in menus.script_settings(path)[0]:     # (a campaign's own entry starts one too)
                assert min(starts) < level, "%s waits for its level at %g s, the first A on start comes at %g s" % (
                    path, level, min(starts))
                starts_seen += 1
    assert steps_seen > 2000 and starts_seen >= 40, (steps_seen, starts_seen)


@check
def a_press_with_no_picture_of_its_own_is_counted():
    """The table counts the presses whose kept picture was taken after the
    game read them: one read later than its picture, or not read and later
    than it, has none of its own; a press with no picture is not counted."""
    def row(at, read, picture):
        return {"line": 1, "run second": at, "step": "a-button down", "note": "", "expected": 6, "as expected": "yes",
                "screen before": "", "screen after": "", "read": None if read is None else {
                    "second": read, "frame": 1, "on": 6, "most": 1, "moves": 1},
                "frame": None if picture is None else {"number": 1, "second": picture, "lit": 1, "pixels": 1,
                                                       "colours": 1, "crc": "0"}}
    rows = [row(10, 10.4, 12.0), row(20, 20.4, 20.2), row(30, None, 31.0), row(40, None, 39.0), row(50, 50.1, None)]
    assert menus.own_pictures(rows) == [2, 4], menus.own_pictures(rows)
    assert "pictures: 2 of 4 presses" in menus.table_text("p", {}, rows, [], {}, {})
    assert menus.own_pictures([]) == [0, 0] and "pictures:" not in menus.table_text("p", {}, [], [], {}, {})


@check
def dpad_hold_scaled_from_a_measured_frame_time():
    """--dpad-hold auto reads the newest menu runs' progress tables: with
    the gate, a second longer than the slowest frame (at least
    GATED_DPAD_HOLD); without it, one and a half median frames. The time
    the gate held the game stopped does not count as frame time."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        run_dir = os.path.join(d, "play", "menus-x")
        os.makedirs(run_dir)
        with open(os.path.join(run_dir, "progress.tsv"), "w") as f:
            f.write("seconds\tframes presented\tclears\n")
            n = 0
            for i in range(0, 3000):
                s = i / 10.0
                if s >= 90 and i % 12 == 0:
                    n += 1
                f.write("%.2f\t%d\t0\n" % (s, n))
        rows = menus.frames_presented(os.path.join(run_dir, "progress.tsv"))
        m = menus.measured_frame_time([os.path.join(run_dir, "progress.tsv")])
        assert m and abs(m["median"] - 1.2) < 0.01 and abs(m["slowest"] - 1.2) < 0.01, m
        assert menus.frame_at(rows, 95.0) == 5, menus.frame_at(rows, 95.0)
        assert menus.auto_dpad_hold(m, True) == menus.GATED_DPAD_HOLD
        assert menus.auto_dpad_hold(m, False) == 1.8
        assert menus.auto_dpad_hold(None, True) == 8.0
        gaps = menus.frame_intervals([(100.0, 1), (101.0, 2), (110.0, 3), (111.0, 4)], 0.0, [(102.0, 109.0)])
        assert [round(g, 2) for g in gaps] == [2.0, 1.0], gaps
        stops = menus.gate_stops([{"button": "dpad-up", "second": 100.0, "paused": 5.0},
                                  {"button": "a-button", "second": 120.0},
                                  {"button": "dpad-down", "second": 130.0, "paused": 4.0, "stops": [[131.0, 135.0]]}],
                                 {"dpad-up": 8.0})
        assert [tuple(round(x, 2) for x in st) for st in stops] == [(103.1, 108.1), (131.0, 135.0)], stops
        out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--dpad-hold", "auto",
                              "--no-gate", "--out", os.path.join(d, "play"), "--menus-out", os.path.join(d, "m"),
                              "settings"], cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 0, out.stdout + out.stderr
        assert "--dpad-hold auto: 1.8 s" in out.stdout, out.stdout
        steps = presses(PLAY.read_script(os.path.join(d, "m", "scripts", "settings.txt"))[0])
        assert all(float(s["words"][1]) == 1.8 for s in steps if s["action"] == "press"
                   and s["words"][0].startswith("dpad-")), steps


def scratch_root():
    d = os.path.join(ROOT, "build", "menus")
    os.makedirs(d, exist_ok=True)
    return d


# a stand-in for port/play/run.py: writes the report, watch table and
# frame folder a run writes, for one script, under --out
STAND_IN = textwrap.dedent('''\
    import argparse, json, os, sys
    ap = argparse.ArgumentParser()
    ap.add_argument("--script"); ap.add_argument("--name"); ap.add_argument("--tag")
    ap.add_argument("--seconds"); ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--sample"); ap.add_argument("--every"); ap.add_argument("--watch", action="append")
    ap.add_argument("--png", action="store_true"); ap.add_argument("--out"); ap.add_argument("--clean",
        action="store_true")
    ap.add_argument("--env", action="append"); ap.add_argument("--link-arg", action="append")
    a = ap.parse_args()
    if a.clean:
        print("clean"); sys.exit(0)
    d = os.path.join(a.out, a.name)
    os.makedirs(os.path.join(d, "frames"), exist_ok=True)
    open(os.path.join(d, "frames", "frame-000150.bmp"), "w").close()
    head = ["seconds", "game time"] + a.watch
    def row(s, top, five, dialog=""):
        vals = [""] * len(a.watch)
        vals[a.watch.index("g_window_manager+0x19c->0x70")] = five
        vals[a.watch.index("g_window_manager+0x3d4->0x70")] = top
        vals[a.watch.index("g_window_manager+0x3d4->0x610")] = dialog
        return "\\t".join(["%.2f" % s, ""] + vals)
    rows = [row(5, "", "0x9"), row(20, "", "0x6"), row(40, "", "0x13"), row(52, "0x8", "0x13", "0x3b")]
    with open(os.path.join(d, "watch.tsv"), "w") as f:
        f.write("\\t".join(head) + "\\n" + "\\n".join(rows) + "\\n")
    pad = [{"line": 3, "script second": 8, "run second": 10.0, "what": "start-button down", "note": ""},
           {"line": 3, "script second": 11, "run second": 13.0, "what": "start-button up", "note": ""},
           {"line": 4, "script second": 30, "run second": 32.0, "what": "a-button down", "note": ""},
           {"line": 5, "script second": 48, "run second": 50.0, "what": "a-button down", "note": ""}]
    frames = [{"number": 150, "second": 30.5, "lit": 900, "pixels": 1000, "colours": 12, "crc": "0badf00d",
               "size": "40 x 25"},
              {"number": 170, "second": 55.0, "lit": 800, "pixels": 1000, "colours": 9, "crc": "12345678",
               "size": "40 x 25"}]
    rep = {"settings": {}, "frames": frames, "summary": {"gamepad": pad, "reached": {"frames": 200,
           "frames_last_changed": 59.0, "seconds": 60.0}, "stop": {"signal": 11, "at": {"text":
           "signin_screen_join_pressed+0x10 (src/signin_screen.cpp)"}, "what": "a fault", "chain": [{"text": "x+0x1"}]}}}
    with open(os.path.join(d, "report.json"), "w") as f:
        json.dump(rep, f)
''')

SCRIPT = textwrap.dedent('''\
    # a test path
    # menus: --seconds 60
    8     press start-button 3    # title screen [0x9]: start
    30    press a-button 3        # main menu [0x6]: A
    48    press a-button 3        # settings, profiles [0xc1]: A
''')


@check
def runner_table_from_a_stand_in_run():
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        fake = os.path.join(d, "fake_play.py")
        with open(fake, "w") as f:
            f.write(STAND_IN)
        sdir = os.path.join(d, "scripts")
        os.makedirs(sdir)
        script = os.path.join(sdir, "path.txt")
        with open(script, "w") as f:
            f.write(SCRIPT)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out", out,
                            "--menus-out", mout, "--no-gate"], cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 1, p.stdout + p.stderr
        with open(os.path.join(mout, "path.json")) as f:
            data = json.load(f)
        rows = data["presses"]
        assert [r["line"] for r in rows] == [3, 4, 5], rows
        assert [r["as expected"] for r in rows] == ["yes", "yes", "no"], rows
        assert rows[0]["top after"] == 6 and rows[1]["top after"] == 0x13 and rows[2]["top after"] == 8, rows
        assert "c_settings_screen (0x13)" in rows[2]["screen before"], rows[2]
        assert "dialog 0x3b" in rows[2]["screen after"], rows[2]
        assert rows[1]["frame"]["number"] == 150 and rows[1]["frame"]["crc"] == "0badf00d", rows[1]
        assert rows[2]["frame"]["number"] == 170, rows[2]
        assert [o["top"] for o in data["screens"]] == [9, 6, 0x13, 8], data["screens"]
        assert data["stop"].startswith("signal 11 at signin_screen_join_pressed+0x10"), data["stop"]
        assert data["settings"]["seconds"] == 60.0, data["settings"]
        with open(os.path.join(mout, "summary.txt")) as f:
            summary = f.read()
        assert "path: 2 of 3 presses on the screen named" in summary, summary
        assert "0 of 1 paths went as their scripts are written" in summary, summary
        # no game ran under the stand-in, so no button count was read
        assert any("no button counts" in w for w in data["wrong"]), data["wrong"]
        assert "0x9 > 0x6 > 0x13 > 0x8" in summary, summary
        assert not os.path.exists(os.path.join(out, "menus-path", "frames")), "the frames were kept"
        with open(os.path.join(mout, "path.tsv")) as f:
            tsv = f.read().splitlines()
        assert len(tsv) == 4 and tsv[3].split("\t")[5] == "no", tsv


@check
def dashboard_reason_in_the_stop():
    """A run whose game asked for the dashboard (port/runtime's
    port_XLaunchNewImage writes the reason and the page on its standard
    error, which port/play keeps in run.log) has the page and reason in its
    table's stop; a run log without that line, or older than the run,
    adds nothing."""
    line = ("port runtime: the game asked for the dashboard (reason 3, context 0, parameters 0 0): its network "
            "configuration page; the port has no dashboard, so the program ends through exit with status 0\n")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        run_dir, out = os.path.join(d, "play", "menus-x"), os.path.join(d, "menus")
        os.makedirs(run_dir)
        with open(os.path.join(run_dir, "run.log"), "w") as f:
            f.write("# standard error\nport runtime: gamepad script: 1.00 s (line 2): a-button down\n" + line)
        assert menus.dashboard_ask(run_dir) == {"reason": 3, "page": "network configuration"}
        data, text = menus.write_table("x", run_dir, out, [], {}, {}, None, {})
        assert data["stop"].endswith("the game asked for the dashboard's network configuration page (reason 3), "
                                     "which the port does not have, so the program ended with status 0"), data["stop"]
        assert "stopped: no stop recorded; the game asked for the dashboard's network" in text, text
        assert menus.dashboard_ask(run_dir, since=os.path.getmtime(os.path.join(run_dir, "run.log")) + 5) is None
        with open(os.path.join(run_dir, "run.log"), "w") as f:
            f.write("# standard error\n")
        assert menus.dashboard_ask(run_dir) is None


@check
def parallel_runs_each_tag_in_a_thread():
    """--parallel plays the scripts of each link tag side by side and writes
    every table and one summary."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        fake = os.path.join(d, "fake_play.py")
        with open(fake, "w") as f:
            f.write(STAND_IN)
        sdir = os.path.join(d, "scripts")
        os.makedirs(sdir)
        paths = []
        for name, tag in (("one", ""), ("two", " --tag menus-other")):
            paths.append(os.path.join(sdir, name + ".txt"))
            with open(paths[-1], "w") as f:
                f.write(SCRIPT.replace("# menus: --seconds 60\n", "# menus: --seconds 60%s\n" % tag))
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py")] + paths + [
            "--play", fake, "--out", out, "--menus-out", mout, "--no-gate", "--parallel"], cwd=ROOT,
            capture_output=True, text=True)
        assert p.returncode == 1, p.stdout + p.stderr
        for name in ("one", "two"):
            with open(os.path.join(mout, name + ".json")) as f:
                data = json.load(f)
            assert [r["as expected"] for r in data["presses"]] == ["yes", "yes", "no"], data["presses"]
        with open(os.path.join(mout, "two.json")) as f:
            assert json.load(f)["settings"]["tag"] == "menus-other"
        with open(os.path.join(mout, "summary.txt")) as f:
            summary = f.read()
        assert "one: 2 of 3" in summary and "two: 2 of 3" in summary, summary


# a stand-in game for the guard: the window manager's shared window of
# channel 5 shows screen 6 (the main menu), then the campaign options (0xda)
GAME_C = textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's guard check; it ends after
       60 s or as soon as its parent (the stand-in harness) is gone */
    #include <unistd.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    char g_window_manager[0x1268];
    static void wait_while_parent(pid_t parent, int tenths)
    {
        while (tenths-- > 0 && getppid() == parent)
            usleep(100000);
    }
    int main(void)
    {
        pid_t parent = getppid();
        shown.id = 6;
        *(struct screen **)(g_window_manager + 0x19c) = &shown;
        wait_while_parent(parent, 20);
        shown.id = 0xda;
        wait_while_parent(parent, 600);
        return 0;
    }
''')

# a stand-in for port/play/run.py that starts the stand-in game and, as
# port/play/run.py does, stops its run on SIGTERM; with MENUS_TEST_SAVES
# it also makes a save folder on its scratch root's drive u at 0.5 s (as
# the runtime does for a new profile) and deletes it at 3 s. It ends with
# its game, and ends its game and itself when its own parent (the runner)
# is gone or 90 s have passed, so a test that fails or is stopped leaves
# no stand-in behind;
# it never waits on the game without a time limit
GUARD_PLAY = textwrap.dedent('''\
    import argparse, os, shutil, signal, subprocess, sys, threading, time
    ap = argparse.ArgumentParser()
    ap.add_argument("--script"); ap.add_argument("--name"); ap.add_argument("--tag")
    ap.add_argument("--seconds"); ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--sample"); ap.add_argument("--every"); ap.add_argument("--watch", action="append")
    ap.add_argument("--png", action="store_true"); ap.add_argument("--out")
    a, _ = ap.parse_known_args()
    parent = os.getppid()
    game = subprocess.Popen([os.environ["MENUS_TEST_GAME"]])
    def end(code, marker=False):
        try:
            os.kill(game.pid, signal.SIGKILL)  # a stopped game ends too
        except OSError:
            pass
        try:
            game.wait(5)
        except Exception:
            pass
        if marker:
            try:
                open(os.environ["MENUS_TEST_GAME"] + ".stopped", "w").close()
            except OSError:
                pass
        os._exit(code)
    def saves():
        try:
            folder = os.path.join(a.out, a.name, "root", "u", "00000001")
            time.sleep(0.5)
            os.makedirs(folder)
            open(os.path.join(folder, "savename.port"), "w").close()
            open(os.path.join(a.out, a.name, "root", "u", "not-a-save"), "w").close()
            time.sleep(2.5)
            shutil.rmtree(folder)
        except OSError:
            pass
    if os.environ.get("MENUS_TEST_SAVES"):
        threading.Thread(target=saves, daemon=True).start()
    signal.signal(signal.SIGTERM, lambda signum, frame: end(1, True))
    deadline = time.time() + float(os.environ.get("MENUS_TEST_LIMIT", "90"))
    while game.poll() is None:
        if os.getppid() != parent or time.time() > deadline:
            end(2)
        time.sleep(0.05)
    os._exit(0)
''')


# the guard check's path: one press while the stand-in shows the main menu
GUARD_SCRIPT = textwrap.dedent('''\
    # a test path for the guard
    1     press start-button 8    # main menu [0x6]: start
''')


@check
def guard_stops_a_campaign_screen():
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tag_dir = os.path.join(d, "port", "menus")
        os.makedirs(tag_dir)
        src, image = os.path.join(d, "game.c"), os.path.join(tag_dir, "image-run.elf")
        with open(src, "w") as f:
            f.write(GAME_C)
        p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            not_built(clang, p)
        fake = os.path.join(d, "guard_play.py")
        with open(fake, "w") as f:
            f.write(GUARD_PLAY)
        script = os.path.join(d, "path.txt")
        with open(script, "w") as f:
            f.write(GUARD_SCRIPT)
        env = dict(os.environ, MENUS_TEST_GAME=image)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out", out,
                            "--menus-out", mout, "--port-out", os.path.join(d, "port")], cwd=ROOT,
                           capture_output=True, text=True, env=env, timeout=50)
        assert p.returncode == 1, p.stdout + p.stderr
        assert os.path.exists(image + ".stopped"), "the run was not stopped: " + p.stdout
        with open(os.path.join(mout, "path.json")) as f:
            data = json.load(f)
        assert data["guard"]["screen"] == 0xda, data["guard"]
        assert "guard stopped the run" in data["stop"], data["stop"]
        assert [o["top"] for o in data["screens"]][:2] == [6, 0xda], data["screens"]
        assert data["seen"], "the guard's readings are not kept"
        # no run report: the presses come from the script's own times
        assert [(r["step"], r["as expected"]) for r in data["presses"]] == [
            ("start-button down (script time)", "yes")], data["presses"]
        # the stopped run's table again, from the readings the table keeps
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--table-only", "--play", fake,
                            "--out", out, "--menus-out", mout, "--port-out", os.path.join(d, "port")], cwd=ROOT,
                           capture_output=True, text=True, env=env, timeout=50)
        assert p.returncode == 1, p.stdout + p.stderr
        with open(os.path.join(mout, "path.json")) as f:
            again = json.load(f)
        for key in ("guard", "screens", "presses", "stop"):
            assert again[key] == data[key], (key, again[key], data[key])


# a stand-in for port/play/run.py for the taps: starts the stand-in game,
# waits (10 s at most) until the runner has appended lines to the script it
# was given, and writes the report a run writes, with the runtime's steps at
# the lines the followed copy gives them (the press at its own line, each
# appended tap at its line in the copy); it notes its --script and --env
# for the check, ends its game and ends
TAP_PLAY = textwrap.dedent("""\
    import argparse, json, os, signal, subprocess, sys, time
    ap = argparse.ArgumentParser()
    ap.add_argument("--script"); ap.add_argument("--name"); ap.add_argument("--tag")
    ap.add_argument("--seconds"); ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--every"); ap.add_argument("--out"); ap.add_argument("--env", action="append", default=[])
    a, _ = ap.parse_known_args()
    with open(a.script) as f:
        first = f.read()
    game = subprocess.Popen([os.environ["MENUS_TEST_GAME"]])
    deadline = time.time() + 10
    text = first
    while time.time() < deadline:
        with open(a.script) as f:
            text = f.read()
        if len(text) > len(first) and text.endswith("\\n"):
            break
        time.sleep(0.05)
    lines = text.splitlines()
    pad = []
    for n, line in enumerate(lines, 1):
        words = line.split("#")[0].split()
        prefix = ""
        if len(words) >= 4 and words[1] == "pad":
            prefix = "pad %s: " % words[2]
            words = words[:1] + words[3:]
        if len(words) >= 3 and words[1] in ("press", "tap"):
            what = "%s down" % words[2] if words[1] == "press" else \\
                "%s tap (down for one read of the game)" % words[2]
            pad.append({"line": n, "script second": float(words[0]), "run second": float(words[0]) + 0.1,
                        "what": prefix + what, "note": ""})
            if words[1] == "tap":
                pad.append({"line": n, "script second": float(words[0]) + 0.05, "run second":
                            float(words[0]) + 0.15, "what": prefix + "%s up (read by the game)" % words[2],
                            "note": ""})
        elif len(words) >= 2 and words[1] == "plug" and prefix:
            pad.append({"line": n, "script second": float(words[0]), "run second": float(words[0]) + 0.1,
                        "what": prefix + "plug", "note": ""})
    d = os.path.join(a.out, a.name)
    os.makedirs(d, exist_ok=True)
    rep = {"settings": {}, "frames": [], "summary": {"gamepad": pad, "reached": {"frames": 10,
           "frames_last_changed": 3.0, "seconds": 3.0}, "stop": {"time limit": True}}}
    with open(os.path.join(d, "report.json"), "w") as f:
        json.dump(rep, f)
    with open(os.environ["MENUS_TEST_OUT"], "w") as f:
        json.dump({"script": a.script, "env": a.env, "first": first, "text": text}, f)
    try:
        os.kill(game.pid, signal.SIGKILL)
    except OSError:
        pass
    game.wait()
""")

TAP_SCRIPT = textwrap.dedent("""\
    # a test path for the taps and a second pad
    1     press start-button 3    # main menu [0x6]: start
    2     tap dpad-up             # main menu [0x6]: up
    2.5   pad 2 plug              # [any]: the second pad goes in
    3     tap dpad-down           # main menu [0x6]: down
    4     pad 2 press a-button 3  # main menu [0x6]: the second pad's A
    5     pad 2 tap dpad-up       # main menu [0x6]: the second pad's up
""")


@check
def taps_appended_once_the_game_runs():
    """A script's taps reach the game through the runtime's followed file:
    port/play/run.py gets a copy whose tap lines are comments (its reader
    knows no tap, and reads the copy with no problem) and the follow
    setting; once the game process runs, the runner appends the tap lines
    as they are; the table maps each appended line back to the script's
    own line and names the step 'BUTTON tap', and takes a tap's read from
    the runtime's release of it when the runner saw no count."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tag_dir = os.path.join(d, "port", "menus")
        os.makedirs(tag_dir)
        src, image = os.path.join(d, "game.c"), os.path.join(tag_dir, "image-run.elf")
        with open(src, "w") as f:
            f.write(GAME_C)
        p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            not_built(clang, p)
        fake = os.path.join(d, "tap_play.py")
        with open(fake, "w") as f:
            f.write(TAP_PLAY)
        script = os.path.join(d, "path.txt")
        with open(script, "w") as f:
            f.write(TAP_SCRIPT)
        noted = os.path.join(d, "noted.json")
        env = dict(os.environ, MENUS_TEST_GAME=image, MENUS_TEST_OUT=noted)
        mout = os.path.join(d, "menus")
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out",
                            os.path.join(d, "play"), "--menus-out", mout, "--port-out", os.path.join(d, "port"),
                            "--no-guard", "--reader", older_reader_file(d), "--runtime", runtime_file(d, True)],
                           cwd=ROOT, capture_output=True, text=True, env=env, timeout=60)
        assert p.returncode == 1, p.stdout + p.stderr
        with open(noted) as f:
            got = json.load(f)
        assert menus.FOLLOW_ENV in got["env"], got["env"]
        assert os.path.realpath(got["script"]) != os.path.realpath(script), "the script itself was given"
        first = os.path.join(d, "first.txt")
        with open(first, "w") as f:
            f.write(got["first"])
        steps, problems = OlderReader().read_script(first)
        assert not problems and [s["action"] for s in steps] == ["press"], (steps, problems)
        assert got["first"].count(menus.HELD_COMMENT) == 5, got["first"]
        added = got["text"][len(got["first"]):].splitlines()
        assert [a.split()[:3] for a in added] == [["2", "tap", "dpad-up"], ["2.5", "pad", "2"],
                                                   ["3", "tap", "dpad-down"], ["4", "pad", "2"],
                                                   ["5", "pad", "2"]], added
        with open(os.path.join(mout, "path.json")) as f:
            data = json.load(f)
        assert data["taps"] and data["taps"]["lines"] == {"8": 3, "9": 4, "10": 5, "11": 6, "12": 7}, data["taps"]
        assert [(r["line"], r["step"], r["pad"]) for r in data["presses"]] == [
            (2, "start-button down", 1), (3, "dpad-up tap", 1), (5, "dpad-down tap", 1),
            (6, "pad 2: a-button down", 2), (7, "pad 2: dpad-up tap", 2)], data["presses"]
        assert [r["expected"] for r in data["presses"]] == [6, 6, 6, 6, 6], data["presses"]
        # the stand-in game counts no button, so each tap's read is the
        # runtime's release of it: one read, one move, on the screen then
        taps = [r["read"] for r in data["presses"] if r["step"].endswith(" tap")]
        assert all(t and t["by"] == "runtime" and t["most"] == 1 and t["moves"] == 1 for t in taps), taps
        assert [t["second"] for t in taps] == [2.15, 3.15, 5.15], taps
        assert data["presses"][0]["read"] is None and data["presses"][3]["read"] is None, data["presses"]
        with open(os.path.join(mout, "path.txt")) as f:
            assert "held-back lines (taps, other pads): 5 appended to the followed script" in f.read()


@check
def pad_steps_for_a_second_player():
    """A step of another gamepad (TIME pad N ACTION):
    while port/play's reader knows no pad word the runner holds the line
    back and reads it itself (seconds only, a pad from 1 to 4, an action
    and its words as the runtime reads them); every step gets its pad. Once
    port/play's reader knows taps a tap goes to it as
    it is and only the pad lines are held back. A script plugs each other
    pad in before its first press (the game sees an insertion at the plug),
    and the runner refuses a script with pad steps when the tree's runtime
    has no pad word. A press of pad 2 claims the game's read of pad 2,
    never the first pad's read of the same button; the runtime's 'pad N: '
    prefix gives a logged step its pad."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = os.path.join(d, "pads.txt")
        with open(p, "w") as f:
            f.write("# pads\n"
                    "60 press start-button 8 # title [0x9]: start\n"
                    "90 pad 2 plug # [any]: in\n"
                    "100 pad 2 press a-button 8 # sign-in [0x1e]: A\n"
                    "120 tap dpad-down # main menu [0x6]: down\n"
                    "130 pad 4 tap dpad-up # main menu [0x6]: up\n"
                    "140 pad 5 tap dpad-up # main menu [0x6]: no such pad\n"
                    "150 pad two press a-button # main menu [0x6]: no number\n"
                    "160 pad 2 # main menu [0x6]: no action\n"
                    "+5 pad 2 press a-button 8 # main menu [0x6]: a time after the line before\n"
                    "170 pad 2 press a-button 3r # main menu [0x6]: a hold in reads\n"
                    "180 pad 2 stick left 0 2 # main menu [0x6]: out of range\n"
                    "190 pad 2 release # main menu [0x6]: every button up\n")
        steps, problems = menus.read_steps(OlderReader(), p)
        assert [(s["line"], s["pad"], s["action"]) for s in steps] == [
            (2, 1, "press"), (3, 2, "plug"), (4, 2, "press"), (5, 1, "tap"), (6, 4, "tap"), (13, 2, "release")], steps
        assert [line for line, _ in problems] == [7, 8, 9, 10, 11, 12], problems
        assert steps[2]["words"] == ["a-button", "8"] and steps[2]["time"] == 100.0, steps[2]
        # a reader that knows taps but no pad word: only the pad lines are held
        knows_taps = OlderReader(knows_tap=True)
        assert menus.reader_knows(knows_taps, "tap") and not menus.reader_knows(knows_taps, "pad")
        assert not menus.reader_knows(OlderReader(), "tap")
        _, held, _ = menus.split_held(p, knows_taps)
        assert [h["line"] for h in held] == [3, 4, 6, 13], held
        path = os.path.join(menus.SCRIPTS, "split-screen-two.txt")
        copy, lines, line_map = menus.play_copy(path, knows_taps, os.path.join(d, "copies"))
        with open(path) as f:
            own = f.read().splitlines()
        with open(copy) as f:
            given = f.read().splitlines()
        assert len(given) == len(own) and lines and all(" pad 2 " in " %s " % x for x in lines), lines
        for a, b in zip(own, given):
            if b != a:
                assert b == menus.HELD_COMMENT + a.strip() and " pad 2 " in a, (a, b)
            elif not a.lstrip().startswith("#"):
                assert " pad " not in a, a
        assert sorted(line_map) == list(range(len(own) + 1, len(own) + 1 + len(lines))), line_map
        assert [own[v - 1].strip() for _, v in sorted(line_map.items())] == [x.strip() for x in lines]
        # the scripts: each other pad is plugged in first, before its first press
        used = 0
        for script in scripts():
            st = steps_of(script)
            pads = sorted(set(x["pad"] for x in st))
            assert set(pads) <= {1, 2, 3, 4}, (os.path.basename(script), pads)
            for n in pads[1:]:
                used += 1
                mine = [x for x in st if x["pad"] == n]
                assert mine[0]["action"] == "plug", (os.path.basename(script), mine[0])
                first_main = next(x for x in st if x["pad"] == 1 and x["action"] in ("press", "tap"))
                # (a pad plugged in during a game counts from the level's
                # start: after every step before the level)
                assert mine[0]["time"] is None or first_main["time"] < mine[0]["time"], os.path.basename(script)
        assert used >= 2, "no script gives the second pad a step"
        # the runtime's pad word
        assert menus.runtime_knows_pad(runtime_file(d, True)) is True
        assert menus.runtime_knows_pad(runtime_file(d, False)) is False
        assert menus.runtime_knows_pad(os.path.join(d, "none.c")) is None
        run = [sys.executable, os.path.join(HERE, "run.py"), "split-screen-two", "--out", os.path.join(d, "play"),
               "--menus-out", os.path.join(d, "m")]
        out = subprocess.run(run + ["--runtime", runtime_file(d, False)], cwd=ROOT, capture_output=True, text=True,
                             timeout=60)
        assert out.returncode == 1 and "does not read" in out.stdout, out.stdout + out.stderr
        out = subprocess.run(run + ["--runtime", runtime_file(d, False), "--dry-run"], cwd=ROOT,
                             capture_output=True, text=True, timeout=60)
        assert out.returncode == 0 and "--script" in out.stdout, out.stdout + out.stderr
        assert not os.path.exists(os.path.join(d, "m", "run-scripts")), "a dry run wrote a copy"
    # the runtime's log: 'pad N: ' gives the pad; reads are claimed by pad
    report = {"summary": {"gamepad": [
        {"line": 4, "run second": 100.0, "what": "a-button down"},
        {"line": 5, "run second": 101.0, "what": "pad 2: a-button down"},
        {"line": 6, "run second": 102.0, "what": "pad 2 plugged in (its first step)"},
        {"line": 7, "run second": 103.0, "what": "pad 2: dpad-up tap (down for one read of the game)"},
        {"line": 7, "run second": 103.2, "what": "pad 2: dpad-up up (read by the game)"}]}}
    ps = menus.pad_presses(report)
    assert [(x["line"], x["pad"], x["button"], x["what"]) for x in ps] == [
        (4, 0, "a-button", "a-button down"), (5, 1, "a-button", "pad 2: a-button down"),
        (7, 1, "dpad-up", "pad 2: dpad-up tap")], ps
    assert menus.tap_releases(report) == {(7, "dpad-up"): [103.2]}, menus.tap_releases(report)
    reads = [{"button": "a-button", "gamepad": 1, "second": 101.2}, {"button": "a-button", "gamepad": 0,
                                                                     "second": 101.3},
             {"button": "dpad-up", "gamepad": 0, "second": 103.1}]
    got = menus.claim_reads(ps, reads)
    assert got == [reads[1], reads[0], None], got
    # port/play's reader with the pad word: the step's
    # own 'pad' (1 to 4) and its text without the prefix give the same
    lane3 = {"summary": {"gamepad": [
        {"line": 4, "run second": 100.0, "what": "a-button down", "pad": 1},
        {"line": 5, "run second": 101.0, "what": "a-button down", "pad": 2},
        {"line": 6, "run second": 102.0, "what": "plugged in (its first step)", "pad": 2},
        {"line": 7, "run second": 103.0, "what": "dpad-up tap (down for one read of the game)", "pad": 2},
        {"line": 7, "run second": 103.2, "what": "dpad-up up (read by the game)", "pad": 2}]}}
    assert menus.pad_presses(lane3) == ps, menus.pad_presses(lane3)
    assert menus.tap_releases(lane3) == {(7, "dpad-up"): [103.2]}, menus.tap_releases(lane3)
    assert menus.claim_reads(menus.pad_presses(lane3), reads) == got
    # a pad out of range, or a true/false, is not a pad
    for bad in (0, 5, True, "2"):
        assert menus.report_pad({"what": "a-button down", "pad": bad}) == (0, "a-button down"), bad


def processes_running(image, fake):
    """The processes still alive (not defunct) whose program is IMAGE or
    whose command line names FAKE: [(pid, state, command)]."""
    real, found = os.path.realpath(image), []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/stat" % entry) as f:
                state = f.read().rsplit(")", 1)[1].split()[0]
            with open("/proc/%s/cmdline" % entry, "rb") as f:
                command = f.read().replace(b"\0", b" ").decode("utf-8", "replace")
            try:
                exe = os.path.realpath("/proc/%s/exe" % entry)
            except OSError:
                exe = ""
        except (OSError, IndexError):
            continue
        if state != "Z" and (exe == real or fake in command):
            found.append((int(entry), state, command.strip()))
    return found


@check
def stand_in_ends_with_its_runner():
    """The guard check's stand-in harness and its game leave nothing behind:
    with the runner killed outright while the game is stopped (as the
    gate stops it), the harness ends its game and itself; with the runner
    sent SIGTERM, it stops its run the guard's way (port/play's SIGTERM)
    and ends; and the harness ends as soon as its game does."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tag_dir = os.path.join(d, "port", "menus")
        os.makedirs(tag_dir)
        src, image = os.path.join(d, "game.c"), os.path.join(tag_dir, "image-run.elf")
        with open(src, "w") as f:
            f.write(GAME_C)
        p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            not_built(clang, p)
        fake = os.path.join(d, "guard_play.py")
        with open(fake, "w") as f:
            f.write(GUARD_PLAY)
        script = os.path.join(d, "path.txt")
        with open(script, "w") as f:
            f.write(GUARD_SCRIPT)
        env = dict(os.environ, MENUS_TEST_GAME=image)
        runner = subprocess.Popen([sys.executable, os.path.join(HERE, "run.py"), script, "--no-guard", "--play",
                                   fake, "--out", os.path.join(d, "play"), "--menus-out", os.path.join(d, "menus"),
                                   "--port-out", os.path.join(d, "port")], cwd=ROOT, env=env,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            game = None
            for _ in range(100):
                game = [pid for pid, _, command in processes_running(image, fake) if fake not in command]
                if game:
                    break
                menus.time.sleep(0.05)
            assert game, "the stand-in game never started"
            os.kill(game[0], signal.SIGSTOP)
            runner.kill()
            runner.wait(10)
            left = processes_running(image, fake)
            for _ in range(60):
                if not left:
                    break
                menus.time.sleep(0.1)
                left = processes_running(image, fake)
            assert not left, "left behind 6 s after the runner was killed: %s" % left
        finally:
            for pid, _, _ in processes_running(image, fake):
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass
            if runner.poll() is None:
                runner.kill()
                runner.wait()
        # SIGTERM to the runner: it stops the run as the guard does and ends
        runner = subprocess.Popen([sys.executable, os.path.join(HERE, "run.py"), script, "--no-guard", "--play",
                                   fake, "--out", os.path.join(d, "play"), "--menus-out", os.path.join(d, "menus"),
                                   "--port-out", os.path.join(d, "port")], cwd=ROOT, env=env,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            game = None
            for _ in range(100):
                game = [pid for pid, _, command in processes_running(image, fake) if fake not in command]
                if game:
                    break
                menus.time.sleep(0.05)
            assert game, "the stand-in game never started"
            menus.time.sleep(0.5)
            runner.send_signal(signal.SIGTERM)
            assert runner.wait(20) == 1, "the runner did not end on SIGTERM, or called a stopped run good"
            assert os.path.exists(image + ".stopped"), "the runner did not stop its run on SIGTERM"
            left = processes_running(image, fake)
            assert not left, "left behind after the runner's SIGTERM: %s" % left
        finally:
            for pid, _, _ in processes_running(image, fake):
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass
            if runner.poll() is None:
                runner.kill()
                runner.wait()
        # the harness alone: it ends with its game (killed here)
        harness = subprocess.Popen([sys.executable, fake, "--name", "x", "--out", d], env=env,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            game = None
            for _ in range(100):
                game = [pid for pid, _, command in processes_running(image, fake) if fake not in command]
                if game:
                    break
                menus.time.sleep(0.05)
            assert game, "the stand-in game never started"
            os.kill(game[0], signal.SIGKILL)
            assert harness.wait(10) == 0, "the harness did not end with its game"
        finally:
            if harness.poll() is None:
                harness.kill()
                harness.wait()
            for pid, _, _ in processes_running(image, fake):
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass


# a stand-in game for the lobby's start: the window manager's shared window
# of channel 5 shows the lobby (0xe); the session manager (g_session_lifecycle_state) holds
# its pre-game state and a live session, whose countdown flag is set after
# 2 s, as the lobby's start entry sets it on the host
LOBBY_GAME_C = textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's lobby start check; it ends
       after 60 s or as soon as its parent (the stand-in harness) is gone */
    #include <unistd.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    static unsigned char session[0x7420];
    char g_window_manager[0x1268];
    unsigned char g_session_lifecycle_state[0x40];
    unsigned char g_player_slots[0xc70 * 4];
    static void wait_while_parent(pid_t parent, int tenths)
    {
        while (tenths-- > 0 && getppid() == parent)
            usleep(100000);
    }
    int main(void)
    {
        pid_t parent = getppid();
        shown.id = 0xe;
        *(struct screen **)(g_window_manager + 0x19c) = &shown;
        *(long *)(session + 0x741c) = 3;
        *(long *)(session + 0x54) = 2;      /* two machines */
        *(long *)(session + 0x1118) = 2;    /* two players */
        g_session_lifecycle_state[0] = 1;
        *(long *)(g_session_lifecycle_state + 4) = 1;
        *(unsigned char **)(g_session_lifecycle_state + 0x34) = session;
        /* the first two player slots signed in (bit 4), with one handle */
        g_player_slots[0] = 0x10;
        *(long *)(g_player_slots + 0x1f8) = 0x1ec00000;
        *(long *)(g_player_slots + 0x208) = 0;      /* its sign-in profile's controller */
        *(long *)(g_player_slots + 4) = 0;          /* its session user */
        wait_while_parent(parent, 10);
        g_player_slots[0xc70] = 0x10;
        *(long *)(g_player_slots + 0xc70 + 0x1f8) = 0x1ec00000;
        *(long *)(g_player_slots + 0xc70 + 0x208) = 1;
        *(long *)(g_player_slots + 0xc70 + 4) = -1; /* NONE */
        wait_while_parent(parent, 10);
        session[0x49a8] = 1;
        wait_while_parent(parent, 600);
        return 0;
    }
''')


@check
def image_symbols_come_from_one_nm():
    """The runner reads an image's symbols with one nm, whatever the number
    of names it looks up (eleven a run before, which on a
    busy machine put the first reading seconds late), keeps two images'
    apart (--parallel reads several), and reads an image linked again
    afresh."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        def link(name, pad):
            source, image = os.path.join(d, name + ".c"), os.path.join(d, name + ".elf")
            with open(source, "w") as f:
                f.write("char before[%d] = {1}; char %s[16] = {1}; char %s[16] = {1};\n"
                        "int main(void) { return before[0]; }\n" % (pad, menus.MANAGER, menus.INPUT))
            p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, source], capture_output=True, text=True)
            if p.returncode:
                not_built(clang, p)
            return image

        def direct(image, name):
            out = subprocess.run(["nm", image], capture_output=True, text=True).stdout
            return int([line.split()[0] for line in out.splitlines() if line.split()[-1] == name][0], 16)
        images = [link("one", 64), link("two", 4096)]
        want = dict((i, [direct(i, n) for n in (menus.MANAGER, menus.INPUT)]) for i in images)
        assert want[images[0]] != want[images[1]], want
        calls, real = [], menus.subprocess.run

        def counted(cmd, *args, **kw):
            calls.append(cmd[0])
            return real(cmd, *args, **kw)
        menus.subprocess.run = counted
        try:
            for _ in range(3):
                for image in images:
                    assert [menus.symbol_address(image, n) for n in (menus.MANAGER, menus.INPUT)] == want[image]
                    assert menus.symbol_address(image, "no_such_global") is None
            assert calls == ["nm", "nm"], calls
        finally:
            menus.subprocess.run = real
        link("one", 8192)
        assert menus.symbol_address(images[0], menus.INPUT) == direct(images[0], menus.INPUT) != want[images[0]][1]


@check
def session_start_words():
    """The guard's session rule: a start is the countdown flag of a live
    session, or the manager past its pre-game state; a lobby at rest is
    not."""
    assert menus.session_start(None) is None
    assert menus.session_start((None, None, None)) is None
    assert menus.session_start((1, 3, 0)) is None
    assert menus.session_start((1, None, None)) is None
    assert menus.session_start((1, 9, 1)) is None
    assert "countdown" in menus.session_start((1, 3, 1))
    for state in (2, 3, 7, 8):
        assert menus.session_start((state, 3, 0)), state
    for state in (0, 1, 4, 5, 6, 9):
        assert menus.session_start((state, 3, 0)) is None, state
    old = {"second": 1.0, "screen": 0xda, "what": "campaign options"}
    assert menus.guard_words(old) == "campaign options (0xda) opened"


@check
def session_offsets_in_the_consoles_layout():
    clang = shutil.which("clang++")
    if not clang:
        raise Skip("no clang++")
    lines = ['#include "party_and_match_sessions.h"', '#include "network_session_records.h"',
             "typedef char m0[(offsetof(s_session_states, initialized) == 0x%x) ? 1 : -1];" % menus.MANAGER_INITIALIZED,
             "typedef char m1[(offsetof(s_session_states, state) == 0x%x) ? 1 : -1];" % menus.MANAGER_STATE,
             "typedef char m2[(offsetof(s_session_states, session_a) == 0x%x) ? 1 : -1];" % menus.MANAGER_SESSION,
             "typedef char s0[(offsetof(c_network_game_session, state) == 0x%x) ? 1 : -1];" % menus.SESSION_STATE,
             "typedef char s1[(offsetof(c_network_game_session, is_countdown_active) == 0x%x) ? 1 : -1];" % menus.SESSION_COUNTDOWN,
             "typedef char s2[(offsetof(c_network_game_session, member_count) == 0x%x) ? 1 : -1];" % menus.SESSION_MEMBERS,
             "typedef char s3[(offsetof(c_network_game_session, player_count) == 0x%x) ? 1 : -1];" % menus.SESSION_PLAYERS,
             # the player slots
             '#include "player_slots.h"',
             "typedef char p0[(sizeof(s_player_slot_view) == 0x%x) ? 1 : -1];" % menus.SLOT_SIZE,
             "typedef char p1[(offsetof(s_player_slot_view, flags) == 0x%x) ? 1 : -1];" % menus.SLOT_FLAGS,
             "typedef char p2[(offsetof(s_player_slot_view, profile_index) == 0x%x) ? 1 : -1];" % menus.SLOT_PROFILE,
             "typedef char p3[(offsetof(s_player_slot_view, session_user_index) == 0x%x) ? 1 : -1];" %
             menus.SLOT_SESSION_USER,
             "typedef char p4[(offsetof(s_player_slot_sign_in_view, profile) + offsetof(s_player_slot_profile, "
             "player) == 0x%x) ? 1 : -1];" % menus.SLOT_OWNER,
             "typedef char p5[(sizeof(s_player_slot_sign_in_view) == 0x%x) ? 1 : -1];" % menus.SLOT_SIZE]
    # the signed-in bit: the flags' bit-fields before signed_in take 4 bits
    with open(os.path.join(ROOT, "include", "player_slots.h")) as f:
        header = f.read()
    view = header[header.index("struct s_player_slot_view\n"):]
    fields = re.search(r"struct\s*\{(.*?)\}", view[view.index("dword flags;"):], re.S).group(1)
    before = fields[:fields.index("signed_in")]
    widths = [int(w) for w in re.findall(r":\s*(\d+)\s*;", before)]
    assert menus.SLOT_SIGNED_IN == 1 << sum(widths), (widths, menus.SLOT_SIGNED_IN)
    assert menus.PLAYER_SLOTS in header, "player_slots.h does not name the slots' global"
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        src = os.path.join(d, "offsets.cpp")
        with open(src, "w") as f:
            f.write("\n".join(lines) + "\n")
        cmd = [clang, "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2",
               "-std=gnu++98", "-fsyntax-only", "-fms-extensions", "-fms-compatibility", "-fasm-blocks",
               "-Xclang", "-fno-wchar", "-fno-exceptions", "-fno-rtti", "-fmax-type-align=4", "-w",
               "-include", "port/compat/msvc.h", "-Iport/compat", "-Iport/platform", "-Iinclude", src]
        p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stderr[-2000:]


@check
def team_offsets_in_the_consoles_layout():
    """The offsets of the readings of teams and variants (read_facts, read_builtins,
    read_option_rows) under the console's layout (clang): the session's
    variant, the variant's engine and flags, the slots' team and handicap,
    the finish countdown, the saved game cache's built-in files."""
    clang = shutil.which("clang++")
    if not clang:
        raise Skip("no clang++")
    lines = ['#include "party_and_match_sessions.h"', '#include "network_session_records.h"', '#include "player_slots.h"',
             '#include "game_variant_validation.h"', '#include "globals.h"', '#include "saved_game_storage.h"',
             '#include "mp_pause_game.h"',
             "typedef char v0[(offsetof(c_network_game_session, multiplayer_rules) == 0x%x) ? 1 : -1];" % menus.SESSION_VARIANT,
             "typedef char v1[(offsetof(s_game_variant, engine_type) == 0x%x) ? 1 : -1];" % menus.VARIANT_ENGINE,
             "typedef char v2[(offsetof(s_game_variant, rule_flags) == 0x%x) ? 1 : -1];" % menus.VARIANT_FLAGS,
             # the pause list's view of the session's data: the same flags word
             "typedef char v3[(sizeof(s_mp_pause_session_view) == 0x%x + 4) ? 1 : -1];" % menus.VARIANT_FLAGS,
             "typedef char t0[(offsetof(s_player_slot_view, team) == 0x%x) ? 1 : -1];" % menus.SLOT_TEAM,
             # the handicap: the long after the team (c_handicap_settings_edit_list's +0x200)
             "typedef char t1[(offsetof(s_player_slot_view, unknown200) == 0x%x) ? 1 : -1];" % menus.SLOT_HANDICAP,
             "typedef char f0[(offsetof(s_current_game, finish_countdown_started) == 0x%x) ? 1 : -1];" % menus.FINISH_FLAG,
             "typedef char f1[(offsetof(s_current_game, finish_ticks_left) == 0x%x) ? 1 : -1];" %
             menus.FINISH_TICKS,
             "typedef char c0[(offsetof(s_saved_game_storage_cache, builtin_file_count) == 0x%x) ? 1 : -1];" %
             menus.BUILTIN_COUNT,
             "typedef char c1[(offsetof(s_saved_game_storage_cache, builtin_files) == 0x%x) ? 1 : -1];" %
             menus.BUILTIN_FILES,
             "typedef char c2[(sizeof(s_saved_game_builtin_file) == 0x%x) ? 1 : -1];" % menus.BUILTIN_SIZE,
             "typedef char c3[(offsetof(s_saved_game_builtin_file, data) == 0x%x) ? 1 : -1];" % menus.BUILTIN_DATA,
             "typedef char c4[(k_saved_game_builtin_file_count == %d) ? 1 : -1];" % menus.BUILTIN_MAX]
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        src = os.path.join(d, "teams.cpp")
        with open(src, "w") as f:
            f.write("\n".join(lines) + "\n")
        cmd = [clang, "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2",
               "-std=gnu++98", "-fsyntax-only", "-fms-extensions", "-fms-compatibility", "-fasm-blocks",
               "-Xclang", "-fno-wchar", "-fno-exceptions", "-fno-rtti", "-fmax-type-align=4", "-w",
               "-include", "port/compat/msvc.h", "-Iport/compat", "-Iport/platform", "-Iinclude", src]
        p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stderr[-2000:]
    for name in (menus.GAME_OPTIONS, menus.TAGS, menus.SAVED_CACHE):
        assert subprocess.run(["grep", "-rlq", name, os.path.join(ROOT, "include")]).returncode == 0, name


@check
def team_bits_from_the_source():
    """The three team bits the runner names are the source's: the pause
    list's view of the session's flags has teams_enabled, allows_no_team and allows_team_switching at bits
    0, 5 and 6 and offers change teams on (the first or the second) and the third; the
    variant settings' descriptors 0xd and 0x16 write bits 5 and 6 of +0x48;
    the defaults clear bits 5 and 6; the finish countdown is 7 s."""
    with open(os.path.join(ROOT, "include", "mp_pause_game.h")) as f:
        header = f.read()
    view = header[header.index("struct s_mp_pause_session_view"):]
    view = view[:view.index("};")]
    bit, bits = 0, {}
    for name, width in re.findall(r"dword\s+(\w+)\s*:\s*(\d+)\s*;", view):
        bits[name] = bit
        bit += int(width)
    assert (bits["teams_enabled"], bits["allows_no_team"], bits["allows_team_switching"]) == (0, 5, 6), bits
    assert sum(1 << b for b, _ in menus.VARIANT_BITS) == menus.VARIANT_BIT_MASK == 0x61
    with open(os.path.join(ROOT, "src", "mp_pause_game.cpp")) as f:
        pause = f.read()
    body = pause[pause.index("bool mp_pause_game_can_change_teams()"):]
    body = body[:body.index("\n}")]
    assert re.search(r"\(TEST_FIELD_BIT\(session->teams_enabled\)\s*\|\|\s*TEST_FIELD_BIT\(session->allows_no_team\)\)\s*&&\s*"
                     r"TEST_FIELD_BIT\(session->allows_team_switching\)", body), body
    settings = variant_setting_fields()
    for index, want in ((0x16, 6), (0xd, 5)):
        assert settings[index] == ("bit", menus.VARIANT_FLAGS, want), (index, settings[index])
    with open(os.path.join(ROOT, "include", "game_variant_validation.h")) as f:
        defaults = f.read()
    assert "result.rule_flags = (result.rule_flags & k_variant_default_keep_mask) | k_variant_default_rules;" in defaults
    keep = int(re.search(r"#define k_variant_default_keep_mask (0x[0-9a-f]+)", defaults).group(1), 16)
    rules = int(re.search(r"k_variant_default_rules = (0x[0-9a-f]+)", defaults).group(1), 16)
    assert (keep, rules) == (0xffff8f9b, 0xf9a)
    assert keep & 0x60 == 0 and rules & 0x60 == 0
    with open(os.path.join(ROOT, "include", "game_loop.h")) as f:
        assert re.search(r"#define k_game_finish_countdown_seconds 7\.0f", f.read())


def field_places(header, record, names):
    """{name: its offset} of RECORD's fields (a.b for a field of a field), by the compiler under the console's layout; {} without a compiler"""
    clang = shutil.which("clang++")
    if not clang or not names:
        return {}
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        src = os.path.join(d, "places.cpp")
        with open(src, "w") as f:
            f.write('#include "%s"\n' % header + "".join(
                "extern unsigned const place_%d = offsetof(%s, %s);\n" % (i, record, name) for i, name in enumerate(names)))
        cmd = [clang, "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2", "-std=gnu++98",
               "-S", "-o", "-", "-fms-extensions", "-fms-compatibility", "-fasm-blocks", "-Xclang", "-fno-wchar", "-fno-exceptions",
               "-fno-rtti", "-fmax-type-align=4", "-w", "-include", "port/compat/msvc.h", "-Iport/compat", "-Iport/platform", "-Iinclude", src]
        p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stderr[-2000:]
    found = dict((int(i), int(at)) for i, at in re.findall(r"place_(\d+)[^\n]*:\n\s*\.long\s+(\d+)", p.stdout))
    assert len(found) == len(names), p.stdout[-2000:]
    return dict((name, found[i]) for i, name in enumerate(names))


def variant_setting_fields():
    """Resolve the menu callbacks' named bits and offsets using the console record layout."""
    with open(os.path.join(ROOT, "src", "game_variant_fields.cpp")) as f:
        text = f.read()
    constants = dict((name, int(number, 0)) for name, number in re.findall(
        r"\b(\w*variant_\w+) = (0x[0-9a-f]+|\d+)\b", text))
    callbacks = re.findall(
        r"void __stdcall (\w+)\(long \*type, long \*offset, u_variant_field_parameter \*parameter\)\s*"
        r"\{\s*\*type = (\w+);\s*\*offset = offsetof\(s_game_variant, ([\w.]+)\);\s*"
        r"parameter->(?:scale = 1\.0f|bit = (\w+));", text)
    places = field_places("game_variant_validation.h", "s_game_variant", sorted({row[2] for row in callbacks}))
    if not places:
        raise Skip("no clang++")
    kinds = ("bit", "bit", "byte", "byte", "word", "long")
    fields = {}
    for name, kind, member, bit in callbacks:
        fields[name] = (kinds[constants[kind]], places[member]) + ((constants[bit],) if bit else ())
    table = re.search(r"g_game_variant_fields_table\[k_variant_setting_count\] =\s*\{(.*?)\};", text, re.S).group(1)
    table = [x.strip() for x in re.sub(r"//[^\n]*", "", table).split(",") if x.strip()]
    assert len(table) == constants["k_variant_setting_count"] == 0x70, len(table)
    return [fields[name] if name != "0" else None for name in table]


def bit_place(file, name, first="{"):
    """the place of the bit NAME in the last record of FILE that has it: the widths of the bits before it, summed"""
    with open(os.path.join(ROOT, file)) as f:
        text = f.read()
    text = text[:text.rindex(" %s : 1;" % name)]
    return sum(int(width) for width in re.findall(r":\s*(\d+)\s*;", text[text.rindex(first):]))


@check
def session_player_records_in_the_consoles_layout():
    """The reading of the session's player records
    (read_session_players) under the console's layout (clang): the mask and
    the records in the session, a record's member, slot and two property
    blocks, the team and the handicap in a block, this copy's member and
    the host's; and the source's writers: the player's own copy writes the
    first block, the host the second, from the slot's team and handicap."""
    clang = shutil.which("clang++")
    if not clang:
        raise Skip("no clang++")
    lines = ['#include "party_and_match_sessions.h"', '#include "network_session_records.h"',
             "typedef char r0[(offsetof(c_network_game_session, player_mask) == 0x%x) ? 1 : -1];" % menus.SESSION_PLAYER_MASK,
             "typedef char r1[(offsetof(c_network_game_session, players) == 0x%x) ? 1 : -1];" % menus.SESSION_PLAYER_RECORDS,
             "typedef char r2[(sizeof(s_network_session_player) == 0x%x) ? 1 : -1];" % menus.PLAYER_RECORD_SIZE,
             "typedef char r3[(sizeof(((c_network_game_session *)0)->players) == %d * sizeof(s_network_session_player)) "
             "? 1 : -1];" % menus.PLAYER_RECORD_COUNT,
             "typedef char r4[(offsetof(s_network_session_player, member_index) == 0x%x) ? 1 : -1];" %
             menus.PLAYER_RECORD_MEMBER,
             "typedef char r5[(offsetof(s_network_session_player, slot) == 0x%x) ? 1 : -1];" % menus.PLAYER_RECORD_SLOT,
             "typedef char r6[(offsetof(s_network_session_player, requested_properties) == 0x%x) ? 1 : -1];" %
             menus.PLAYER_RECORD_ASKED,
             "typedef char r7[(offsetof(s_network_session_player, assigned_properties) == 0x%x) ? 1 : -1];" %
             menus.PLAYER_RECORD_SET,
             "typedef char r8[(sizeof(s_player_properties) == sizeof(((s_network_session_player *)0)->requested_properties)) "
             "? 1 : -1];",
             "typedef char r9[(offsetof(s_player_properties, team) == 0x%x) ? 1 : -1];" % menus.PROPERTIES_TEAM,
             "typedef char ra[(offsetof(s_player_properties, handicap) == 0x%x) ? 1 : -1];" %
             menus.PROPERTIES_HANDICAP,
             "typedef char rb[(offsetof(c_network_game_session, host_member_index) == 0x%x) ? 1 : -1];" % menus.SESSION_HOST_MEMBER,
             "typedef char rc[(offsetof(c_network_game_session, local_member_index) == 0x%x) ? 1 : -1];" %
             menus.SESSION_OWN_MEMBER,
             "typedef char rf[(offsetof(c_network_game_session, leader_index) == 0x%x) ? 1 : -1];" % menus.SESSION_LEADER_MEMBER,
             # the variant the settings edit, in the window manager
             '#include "window_channels.h"',
             "typedef char rd[(offsetof(c_window_manager, edited_variant) == 0x%x) ? 1 : -1];" %
             menus.EDITED_VARIANT,
             "typedef char re[(offsetof(s_game_variant, rule_flags) == 0x%x) ? 1 : -1];" % menus.VARIANT_FLAGS]
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        src = os.path.join(d, "records.cpp")
        with open(src, "w") as f:
            f.write("\n".join(lines) + "\n")
        cmd = [clang, "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2",
               "-std=gnu++98", "-fsyntax-only", "-fms-extensions", "-fms-compatibility", "-fasm-blocks",
               "-Xclang", "-fno-wchar", "-fno-exceptions", "-fno-rtti", "-fmax-type-align=4", "-w",
               "-include", "port/compat/msvc.h", "-Iport/compat", "-Iport/platform", "-Iinclude", src]
        p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stderr[-2000:]
    with open(os.path.join(ROOT, "src", "network_session_host_and_peers.cpp")) as f:
        session = f.read()
    # the leader: the pause list's end game asks whether this
    # copy's member is the leader's, and removing the leader's member makes
    # member 0 the leader
    with open(os.path.join(ROOT, "src", "network_session_leader_query.cpp")) as f:
        leader = f.read()
    end_game = leader[leader.index("network_session_is_led_locally("):]
    assert "session->local_member_index == session->leader_index" in end_game[:end_game.index("\n}")], end_game[:400]
    assert "if (session->leader_index == member_index)\n\t\tsession->leader_index = 0;" in session
    asked = session[session.index("bool network_session_player_set_properties("):]
    asked = asked[:asked.index("\n}")]
    assert "memcpy(player->requested_properties, properties" in asked and "assigned_properties" not in asked, asked
    set_ = session[session.index("bool network_session_host_set_player_properties("):]
    set_ = set_[:set_.index("\n}")]
    assert "memcpy(session->players[player_index].assigned_properties, properties" in set_ and \
        "requested_properties" not in set_, set_
    # this copy's member and the host's (the field names read the other way
    # round): a
    # copy adds its own players on local_member_index, sends its leave to
    # host_member_index, and a copy that takes the session over keeps
    # host_member_index as the previous host and sets it to its own member
    assert "network_session_add_local_player(session, session->local_member_index, slot, identity);" in session
    assert ("network_session_send_to_member(session, session->host_member_index, 2, "
            "_network_message_type_leave_session,") in session
    took = session[session.index("void __stdcall network_session_become_host("):]
    took = took[:took.index("\n}")]
    assert "long previous_host = session->host_member_index;" in took and \
        "session->host_member_index = session->local_member_index;" in took, took
    # the slot's handicap and team go into the record the player's copy sends
    with open(os.path.join(ROOT, "src", "player_slot_state.cpp")) as f:
        record = f.read()
    body = record[record.index("void player_slot_get_session_record("):]
    body = body[:body.index("\n}")]
    assert "record->handicap = (char)controller->handicap;" in body and \
        "team = controller->team;" in body, body
    # the host's rule for the team it sets in a custom game
    with open(os.path.join(ROOT, "src", "session_local_users.cpp")) as f:
        host = f.read()
    body = host[host.index("void network_session_interface_update_player_properties("):]
    body = body[:body.index("\n}")]
    assert re.search(r"if \(team == NONE\)\s*properties\.team = team;\s*else if \(parameters\[0x48\] & 1\)", body), body
    assert "properties.team = (char)i;" in body and "team_value > 7" in body, body
    # the rule that ends a team game: the teams with an active player are
    # counted, one a team (game_engine_count_teams_still_in_play), and fewer than two ends it
    with open(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp")) as f:
        engine = f.read()
    body = engine[engine.index("void game_engine_count_teams_still_in_play("):]
    body = body[:body.index("\n}")]
    assert re.search(r"if \(!\(field_c_2 & bit\)\)\s*\{\s*field_c_2 \|= bit;\s*active_counted\+\+;", body), body
    body = engine[engine.index("bool game_engine_find_last_side_in_play("):]
    body = body[:body.index("\n}")]
    assert "result = active_count < 2;" in body, body


class FakeMemory(object):
    """A stand-in for /proc/PID/mem: a byte buffer read at addresses."""

    def __init__(self, size=0x200000):
        self.data = bytearray(size)
        self.at = 0

    def seek(self, at):
        self.at = at

    def read(self, n):
        return bytes(self.data[self.at:self.at + n])

    def put(self, at, value, size=4):
        self.data[at:at + size] = (value & ((1 << (8 * size)) - 1)).to_bytes(size, "little")

    def close(self):
        pass


@check
def the_row_with_the_focus_from_a_stand_in_memory():
    """read_focus gives the row and the rows from the list's own data: the
    datum the focused item shows, not the item's place on the screen (a list
    longer than its screen moves its data under its items), with the pool's
    unused entries left out; a button's place among the buttons; no row for
    an empty list or a screen without one; and nothing (no reading) for a
    focus that is on another screen or a datum the pool no longer holds."""
    mem = FakeMemory()
    base, screen, lst, pool, data, bits, other = 0x1000, 0x4000, 0x5000, 0x7000, 0x8000, 0x9000, 0xb000
    window, off = next(w for w in menus.WINDOWS if w[0] == "5.4")
    items = [0x6000 + i * 0x80 for i in range(3)]

    def widget(at, kind, parent, child=0, following=0):
        for place, value in ((menus.WIDGET_TYPE, kind), (menus.WIDGET_PARENT, parent), (menus.WIDGET_CHILD, child),
                             (menus.WIDGET_NEXT, following)):
            mem.put(at + place, value)

    def focus(at):
        mem.put(base + off + menus.WINDOW_FOCUS, at)
        return menus.read_focus(mem, base)

    assert menus.read_focus(mem, base) is None, "a row with no screen open"
    mem.put(base + off, screen)
    widget(screen, 0, 0, lst)
    mem.put(screen + menus.SCREEN_ID, 0xce)
    widget(lst, 1, screen, items[0])
    mem.put(lst + menus.LIST_DATA, pool)
    for i, item in enumerate(items):
        widget(item, 2, lst, 0, items[i + 1] if i < 2 else 0)
    # (the profiles' list has room for 0x1001 rows, the variants' for 0x1066)
    # entries of 8 bytes, of which 3, 4, 9, 33, 34 and 36 are used, below a
    # high water index of 37 (the bit of 38 is no entry's)
    used = [3, 4, 9, 33, 34, 36]
    for place, value in ((menus.POOL_MAXIMUM, 0x1066), (menus.POOL_SIZE, 8), (menus.POOL_HIGH_WATER, 37),
                         (menus.POOL_DATA, data), (menus.POOL_BITMAP, bits)):
        mem.put(pool + place, value)
    word = sum(1 << i for i in used + [38])
    mem.put(bits, word)
    mem.put(bits + 4, word >> 32)
    for i in used:
        mem.put(data + 8 * i, 0x8100 + i, 2)
    # the list scrolled to its end: the middle item shows its fifth row
    for item, i in zip(items, (33, 34, 36)):
        mem.put(item + menus.ITEM_DATUM, (0x8100 + i) << 16 | i)
    assert focus(items[1]) == [window, 0xce, 5, 6], focus(items[1])
    # a widget inside the item (a pane's text) is that item's row too
    widget(other, 6, items[2])
    assert focus(other) == [window, 0xce, 6, 6], focus(other)
    # the datum's entry used again by another datum: a list being rebuilt
    mem.put(data + 8 * 34, 0x8200, 2)
    assert focus(items[1]) is None, focus(items[1])
    mem.put(items[1] + menus.ITEM_DATUM, 0xffffffff)
    assert focus(items[1]) == [window, 0xce, 0, 6], focus(items[1])
    assert focus(lst) == focus(screen) == focus(0) == [window, 0xce, 0, None], (focus(lst), focus(screen), focus(0))
    # buttons: the second of two, with a text between them
    widget(items[0], 3, screen, 0, other)
    widget(other, 6, screen, 0, items[2])
    widget(items[2], 3, screen)
    mem.put(screen + menus.WIDGET_CHILD, items[0])
    assert focus(items[2]) == [window, 0xce, 2, 2], focus(items[2])
    # a focus left on a screen that is no longer the window's
    widget(items[2], 3, 0xa000)
    assert focus(items[2]) is None, focus(items[2])
    # a window over it takes the reading
    mem.put(base + dict(menus.WINDOWS)["1.4"], 0xa000)
    mem.put(0xa000 + menus.SCREEN_ID, 7)
    assert menus.read_focus(mem, base) == ["1.4", 7, 0, None], menus.read_focus(mem, base)


@check
def a_step_names_its_row():
    """The row and the rows after a step's screen id are held to the last
    reading before the game's read of the press; '?' is not held, and a
    reading of another screen than the one the press acted on is no row."""
    for note, want in (("a [0x6 4/5]: b", [4, 5]), ("a [0x6 ?/5]", [None, 5]), ("a [0x6 2/?]", [2, None]),
                       ("a [0x6]", None), ("a [any]", None), ("a [0x6 4 of 5]", None), ("none", None)):
        assert menus.expected_row(note) == want, (note, menus.expected_row(note))
        assert menus.expected_screen(note) == (6 if "[0x6" in note and " of " not in note else
                                               "any" if "any" in note else None), note
    report = {"summary": {"reached": {"seconds": 30.0}, "gamepad": [
        {"line": 1, "run second": 10.0, "what": "a-button down", "note": ""}]}}
    watch = [(0.0, {"5.4": 6}, {})]
    # (the press's own reading, at 10.1 s, already shows the row it moved to)
    reads = [{"button": "a-button", "gamepad": 0, "second": 10.1, "most": 1, "top": 6, "before": 10.05}]
    focus = [[1.0, "5.4", 6, 1, 5], [9.0, "5.4", 6, 4, 5], [10.1, "5.4", 6, 5, 5]]
    for row, readings, want in (("4/5", focus, "yes"), ("?/5", focus, "yes"), ("4/?", focus, "yes"),
                                ("5/5", focus, "no"), ("4/6", focus, "no"), ("4/5", [], "no row read"),
                                ("4/5", [[9.0, "5.4", 7, 4, 5]], "no row read")):
        steps = [{"line": 1, "note": "main menu [0x6 %s]: A" % row}]
        got = menus.press_rows(report, watch, {}, steps, reads, known=True, focus=readings)[0]
        assert got["row as expected"] == want and got["as expected"] == "yes", (row, readings, got)


@check
def facts_from_a_stand_in_memory():
    """read_facts, read_option_rows and read_builtins read a stand-in
    memory laid out as the game's: the session variant's engine and team
    bits, a slot's team and handicap, the finish countdown, the tick, a
    game options screen's rows and the built-in variants; the table's
    words and the finish countdown's lines follow."""
    mem = FakeMemory()
    addrs = {menus.SESSION_MANAGER: 0x100, menus.PLAYER_SLOTS: 0x1000, menus.GAME_OPTIONS: 0x200,
             menus.TIME_GLOBALS: 0x210, menus.MANAGER: 0x8000, menus.TAGS: 0x220, menus.SAVED_CACHE: 0x230}
    assert menus.read_facts(mem, addrs) == {"variant": None, "players": [None] * 4, "finish": None, "tick": None,
                                            "options": None, "session players": None, "edited variant": None}
    mem.put(0x100 + menus.MANAGER_INITIALIZED, 1, 1)
    mem.put(0x100 + menus.MANAGER_SESSION, 0x20000)
    mem.put(0x20000 + menus.SESSION_STATE, 5)
    mem.put(0x20000 + menus.SESSION_VARIANT + menus.VARIANT_ENGINE, 1)
    mem.put(0x20000 + menus.SESSION_VARIANT + menus.VARIANT_FLAGS, 0xf9b)
    mem.put(0x1000 + menus.SLOT_SIZE + menus.SLOT_FLAGS, menus.SLOT_SIGNED_IN)
    mem.put(0x1000 + menus.SLOT_SIZE + menus.SLOT_TEAM, 0xffffffff)
    mem.put(0x1000 + menus.SLOT_SIZE + menus.SLOT_HANDICAP, 3)
    mem.put(0x200, 0x40000)
    mem.put(0x40000 + menus.FINISH_FLAG, 1, 1)
    mem.put(0x40000 + menus.FINISH_TICKS, 205)
    mem.put(0x210, 0x50000)
    mem.put(0x50000 + menus.TIME_ACTIVE, 1, 1)
    mem.put(0x50000 + menus.TIME_TICK, 1234)
    window, off = menus.WINDOWS[3]
    mem.put(0x8000 + off, 0x60000)
    mem.put(0x60000 + menus.SCREEN_ID, 0xde)
    mem.put(0x60000 + menus.OPTION_CATEGORY, 0x16)
    mem.put(0x60000 + menus.OPTION_LIST, 0x70000)
    mem.put(0x70000 + menus.OPTION_LIST_COUNT, 3)
    mem.put(0x70000 + menus.OPTION_LIST_REFS, 0x71000)
    mem.put(0x220, 0x80000)
    for i, (index, setting) in enumerate([(0x10005, 0x2), (0x20007, 0x16), (0xffffffff, None)]):
        mem.put(0x71000 + i * menus.OPTION_REF_SIZE + menus.OPTION_REF_INDEX, index)
        if setting is not None:
            mem.put(0x80000 + (index & 0xffff) * menus.TAG_SIZE + menus.TAG_DATA, 0x90000 + i * 0x100)
            mem.put(0x90000 + i * 0x100, setting)
    # the session's player records: records 0 and 2 in use, the
    # first this copy's and the host's (team 1 asked and set, handicap 3),
    # the other on member 1 (no team asked, team 0 set by the host)
    mem.put(0x20000 + menus.SESSION_OWN_MEMBER, 0)
    mem.put(0x20000 + menus.SESSION_HOST_MEMBER, 0)
    mem.put(0x20000 + menus.SESSION_LEADER_MEMBER, 0)
    mem.put(0x20000 + menus.SESSION_PLAYER_MASK, 0b101)
    for record, member, slot, asked, set_ in ((0, 0, 0, (1, 3), (1, 3)), (2, 1, 0, (0xff, 2), (0, 2))):
        at = 0x20000 + menus.SESSION_PLAYER_RECORDS + record * menus.PLAYER_RECORD_SIZE
        mem.put(at + menus.PLAYER_RECORD_MEMBER, member)
        mem.put(at + menus.PLAYER_RECORD_SLOT, slot)
        for block, (team, handicap) in ((menus.PLAYER_RECORD_ASKED, asked), (menus.PLAYER_RECORD_SET, set_)):
            mem.put(at + block + menus.PROPERTIES_TEAM, team, 1)
            mem.put(at + block + menus.PROPERTIES_HANDICAP, handicap, 1)
    facts = menus.read_facts(mem, addrs)
    session_players = {"own": 0, "host": 0, "leader": 0, "players": [[0, 0, 0, 1, 3, 1, 3], [2, 1, 0, -1, 2, 0, 2]]}
    assert facts == {"variant": [1, 1], "players": [None, [-1, 3], None, None], "finish": [1, 205], "tick": 1234,
                     "options": [window, 0x16, [0x2, 0x16, None]], "session players": session_players,
                     "edited variant": None}, facts
    assert menus.session_players_words(session_players) == "0 0.0 1/3 *hl | 2 1.0 none>0/2", \
        menus.session_players_words(session_players)
    # a reading without a leader: no 'l'
    old_reading = dict(session_players)
    del old_reading["leader"]
    assert menus.session_players_words(old_reading) == "0 0.0 1/3 *h | 2 1.0 none>0/2", \
        menus.session_players_words(old_reading)
    # on a guest's copy the two members differ: its own records are those on
    # its own member, the host's those on the host's
    mem.put(0x20000 + menus.SESSION_OWN_MEMBER, 1)
    guest = menus.read_facts(mem, addrs)["session players"]
    assert (guest["own"], guest["host"], guest["leader"]) == (1, 0, 0), guest
    assert menus.session_players_words(guest) == "0 0.0 1/3 hl | 2 1.0 none>0/2 *", menus.session_players_words(guest)
    # a take-over with two guests: the guest that took the session
    # over (member 0 after the old host's leave) kept the lead and handed the
    # host's part to the other guest (member 1), on whose copy this is read
    mem.put(0x20000 + menus.SESSION_HOST_MEMBER, 1)
    split = menus.read_facts(mem, addrs)["session players"]
    assert (split["own"], split["host"], split["leader"]) == (1, 1, 0), split
    assert menus.session_players_words(split) == "0 0.0 1/3 l | 2 1.0 none>0/2 *h", menus.session_players_words(split)
    mem.put(0x20000 + menus.SESSION_HOST_MEMBER, 0)
    mem.put(0x20000 + menus.SESSION_OWN_MEMBER, 0)
    # a record's change is a new reading
    moved = dict(facts, **{"session players": dict(session_players, players=[[0, 0, 0, 1, 3, 1, 3],
                                                                             [2, 1, 0, 1, 2, 1, 2]])})
    assert menus.facts_key(moved) != menus.facts_key(facts)
    assert "session players 0 0.0 1/3 *hl | 2 1.0 none>0/2" in menus.facts_words((12.5, facts))
    words = menus.facts_words((12.5, facts))
    for part in ("12.5: lobby variant engine 1, teams;", "players (team/handicap) - -1/3 - -",
                 "finish countdown on, 205 ticks left", "tick 1234",
                 "game options in window %s, category 0x16, rows' settings 0x2 0x16 -" % window):
        assert part in words, (part, words)
    # a session not live (state 2 or 9) has no variant for the menus
    mem.put(0x20000 + menus.SESSION_STATE, 9)
    assert menus.read_facts(mem, addrs)["variant"] is None
    assert menus.read_facts(mem, addrs)["session players"] is None
    # the variant the settings edit: read from the window
    # manager while an editing screen is on top of a window and no session
    # is live (the stand-in's options screen is a lobby's, 0xde: not one)
    mem.put(0x8000 + menus.EDITED_VARIANT + menus.VARIANT_ENGINE, 1)
    mem.put(0x8000 + menus.EDITED_VARIANT + menus.VARIANT_FLAGS, 0xf9b)
    assert menus.read_facts(mem, addrs)["edited variant"] is None
    for sid in menus.EDIT_SCREENS:
        mem.put(0x60000 + menus.SCREEN_ID, sid)
        assert menus.read_facts(mem, addrs)["edited variant"] == [1, 1], sid
    mem.put(0x8000 + menus.EDITED_VARIANT + menus.VARIANT_FLAGS, 0xf9b | 0x40)
    edited = menus.read_facts(mem, addrs)
    assert edited["edited variant"] == [1, 0x41] and menus.facts_key(edited) != menus.facts_key(
        dict(edited, **{"edited variant": [1, 1]}))
    assert "variant under edit engine 1, teams + team changes" in menus.facts_words((3.0, edited)), \
        menus.facts_words((3.0, edited))
    mem.put(0x20000 + menus.SESSION_STATE, 5)
    assert menus.read_facts(mem, addrs)["edited variant"] is None      # a live session: the lobby's own variant
    mem.put(0x20000 + menus.SESSION_STATE, 9)
    mem.put(0x60000 + menus.SCREEN_ID, 0xde)
    # the key leaves the tick and the countdown's ticks out
    a = dict(facts, tick=1, finish=[1, 100])
    b = dict(facts, tick=2, finish=[1, 99])
    assert menus.facts_key(a) == menus.facts_key(b) != menus.facts_key(dict(b, finish=[1, 0]))
    rows = [(1.0, dict(facts, finish=[0, 0], tick=10)), (2.0, dict(facts, finish=[1, 208], tick=1234)),
            (9.0, dict(facts, finish=[1, 0], tick=1444)), (11.0, dict(facts, finish=[0, 0], tick=0))]
    assert menus.finish_lines(rows) == ["finish countdown: on at 2.0 s (tick 1234, 208 ticks left), ran out at "
                                        "9.0 s (tick 1444): 7.0 s"], menus.finish_lines(rows)
    assert menus.finish_lines(rows[:2]) == ["finish countdown: on at 2.0 s (tick 1234, 208 ticks left), still on "
                                            "at the last reading"]
    # the built-in variants: profiles (file type 0) left out
    assert menus.read_builtins(mem, addrs) is None
    mem.put(0x230, 0xa0000)
    mem.put(0xa0000 + menus.BUILTIN_COUNT, 4)
    for i, (kind, engine, flags) in enumerate([(0, 0, 0), (7, 1, 0xf9b | 0x40), (1, 2, 0xf9a), (7, 1, 0xf9b)]):
        entry = 0xa0000 + menus.BUILTIN_FILES + i * menus.BUILTIN_SIZE
        mem.put(entry, kind)
        mem.put(entry + menus.BUILTIN_DATA + menus.VARIANT_ENGINE, engine)
        mem.put(entry + menus.BUILTIN_DATA + menus.VARIANT_FLAGS, flags)
    got = menus.read_builtins(mem, addrs)
    assert got == [[7, 1, 0x41], [1, 2, 0], [7, 1, 1]], got
    assert menus.builtins_words(got) == ("3 built-in variants; engine 1: 2 (teams 1,2; no-team entry none; team "
                                         "changes 1); engine 2: 1 (teams none; no-team entry none; team changes "
                                         "none)"), menus.builtins_words(got)
    mem.put(0xa0000 + menus.BUILTIN_COUNT, menus.BUILTIN_MAX + 1)
    assert menus.read_builtins(mem, addrs) is None


@check
def kept_cache_preferences_reset():
    """Before a run that keeps a cache (port/play's --cache), the runner
    deletes the kept z: drive's preferences file alone (the game keeps the
    last game variant's name there, so a kept one opens the next run's
    lobby on the last game's type), keeps every other file, and
    touches nothing while another live process holds the cache's lock."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        folder = os.path.join(d, "cache", "test-game")
        for drive in ("z", "n"):
            os.makedirs(os.path.join(folder, drive))
            with open(os.path.join(folder, drive, "cache000.map"), "w") as f:
                f.write("x")
        prefs = os.path.join(folder, *menus.PREFERENCES_FILE)
        with open(prefs, "w") as f:
            f.write("p")
        assert menus.reset_preferences(d, "test-game", PLAY) == "reset"
        assert not os.path.exists(prefs)
        assert sorted(os.listdir(os.path.join(folder, "z"))) == ["cache000.map"]
        assert sorted(os.listdir(os.path.join(folder, "n"))) == ["cache000.map"]
        assert menus.reset_preferences(d, "test-game", PLAY) == "none kept"
        assert menus.reset_preferences(d, "no-such-cache", PLAY) == "none kept"
        with open(prefs, "w") as f:
            f.write("p")
        lock = folder + ".lock"
        os.mkdir(lock)
        with open(os.path.join(lock, "pid"), "w") as f:
            f.write("%d\n" % os.getppid())
        assert menus.reset_preferences(d, "test-game", PLAY) == "in use" and os.path.exists(prefs)
        # a lock its process left behind does not hold the cache
        with open(os.path.join(lock, "pid"), "w") as f:
            f.write("999999999\n")
        assert menus.reset_preferences(d, "test-game", PLAY) == "reset" and not os.path.exists(prefs)


@check
def kept_cache_preferences_through_port_play():
    """What a run that keeps a cache does
    with the kept preferences file is the runner's --preferences, or the
    script's own on its settings line. 'reset' (the default) hands
    port/play its --forget-preferences when the harness called is the file
    read and has it, and stays the runner's own deletion for a stand-in or
    an older harness; 'frozen' hands it --freeze-preferences (the map
    copies stay) and is refused without it; 'kept' hands nothing. A script
    with no --cache gets none, and may not name --preferences; the table's
    word is port/play's own, from its report."""
    play_path = menus.PLAY_RUN
    forget, freeze = menus.PLAY_FORGET[0], menus.PLAY_FREEZE[0]
    assert (forget, freeze) == ("--forget-preferences", "--freeze-preferences")
    # the tree's harness has both
    assert menus.play_has(PLAY, play_path, menus.PLAY_FORGET[1]), "port/play/run.py has no forget_preferences"
    assert menus.play_has(PLAY, play_path, menus.PLAY_FREEZE[1]), "port/play/run.py has no freeze_preferences"
    with open(play_path) as f:
        source = f.read()
    assert '"%s"' % forget in source and '"%s"' % freeze in source, "port/play/run.py takes no such option"
    assert '"%s"' % menus.PLAY_PREFERENCES in source, "port/play/run.py's settings have no such word"
    assert menus.preferences_plan("reset", PLAY, play_path) == (forget, False, None)
    assert menus.preferences_plan("frozen", PLAY, play_path) == (freeze, False, None)
    assert menus.preferences_plan("kept", PLAY, play_path) == (None, False, None)
    assert menus.preferences_plan("sometimes", PLAY, play_path)[2]
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        # a stand-in for the harness, and an older harness read as it is
        stand_in = os.path.join(d, "stand_in.py")
        with open(stand_in, "w") as f:
            f.write("# a stand-in\n")
        assert menus.preferences_plan("reset", PLAY, stand_in) == (None, True, None)
        option, by_runner, problem = menus.preferences_plan("frozen", PLAY, stand_in)
        assert option is None and not by_runner and freeze in problem, problem
        older = older_reader_file(d)
        old = menus.load_play_run(older)
        assert menus.preferences_plan("reset", old, older) == (None, True, None)
        assert menus.preferences_plan("frozen", old, older)[2]
        # the commands
        run = [sys.executable, os.path.join(HERE, "run.py"), "--dry-run"]
        for more, want in (([], forget), (["--preferences", "reset"], forget),
                           (["--preferences", "frozen"], freeze), (["--preferences", "kept"], None)):
            out = subprocess.run(run + more, cwd=ROOT, capture_output=True, text=True)
            assert out.returncode == 0, out.stdout + out.stderr
            lines = out.stdout.splitlines()
            assert len(lines) == len(scripts()), lines
            assert any("--cache" in line for line in lines), lines
            for path in scripts():
                line = next(l for l in lines if " %s " % path in l)
                # a path's own word, two of them have one, wins
                own = menus.script_settings(path)[0].get("--preferences")
                asked = {"reset": forget, "frozen": freeze, "kept": None}[own[-1]] if own else want
                for option in (forget, freeze):
                    assert (option in line) == (option == asked and "--cache" in line), (more, option, line)
        # a script's own word wins over the runner's, and is checked
        script = os.path.join(d, "start.txt")
        body = ("1     press start-button 8    # split screen lobby [0xe]: start\n"
                "level mark                    # [any]: the level begins\n"
                "+60   tap start-button        # in the game [any]: start\n")
        with open(script, "w") as f:
            f.write("# a test path\n# menus: --game-start --cache test-game --preferences frozen\n" + body)
        out = subprocess.run(run + [script, "--preferences", "reset", "--menus-out", os.path.join(d, "menus")],
                             cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 0 and freeze in out.stdout and forget not in out.stdout, out.stdout + out.stderr
        with open(script, "w") as f:
            f.write("# a test path\n# menus: --game-start --cache test-game --preferences sometimes\n" + body)
        out = subprocess.run(run + [script], cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 1 and "--preferences takes" in out.stdout, out.stdout + out.stderr
        with open(script, "w") as f:
            f.write("# a test path\n# menus: --preferences frozen\n"
                    "1     press start-button 8    # title screen [0x9]: start\n")
        out = subprocess.run(run + [script], cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 1 and "goes with --cache" in out.stdout, out.stdout + out.stderr
        # a stand-in for the harness gets neither option, and frozen is refused for it
        with open(script, "w") as f:
            f.write("# a test path\n# menus: --game-start --cache test-game\n" + body)
        out = subprocess.run(run + [script, "--play", stand_in, "--menus-out", os.path.join(d, "menus")],
                             cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 0 and forget not in out.stdout and freeze not in out.stdout, out.stdout
        out = subprocess.run(run + [script, "--play", stand_in, "--preferences", "frozen", "--menus-out",
                                    os.path.join(d, "menus")], cwd=ROOT, capture_output=True, text=True)
        assert freeze in out.stdout and "needs port/play's" in out.stdout and "--script" not in out.stdout, \
            out.stdout
        # port/play's own words, from its report's settings
        run_dir = os.path.join(d, "play", "menus-start")
        os.makedirs(run_dir)
        assert menus.play_preferences(run_dir) is None
        with open(os.path.join(run_dir, "report.json"), "w") as f:
            json.dump({"settings": {menus.PLAY_PREFERENCES: "deleted before the run (1 file)"}}, f)
        assert menus.play_preferences(run_dir) == "deleted before the run (1 file)"
        assert menus.play_preferences(run_dir, since=os.path.getmtime(os.path.join(run_dir, "report.json")) + 60) \
            is None


@check
def guard_stops_a_lobby_start():
    """The guard stops a run the moment the lobby's session shows a game
    start asked for, and the table keeps the session manager's readings."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tag_dir = os.path.join(d, "port", "menus")
        os.makedirs(tag_dir)
        src, image = os.path.join(d, "game.c"), os.path.join(tag_dir, "image-run.elf")
        with open(src, "w") as f:
            f.write(LOBBY_GAME_C)
        p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            not_built(clang, p)
        fake = os.path.join(d, "guard_play.py")
        with open(fake, "w") as f:
            f.write(GUARD_PLAY)
        script = os.path.join(d, "lobby.txt")
        with open(script, "w") as f:
            f.write("# a test path for the lobby's start\n"
                    "1     press start-button 8    # split screen lobby [0xe]: start (the stand-in reads no pad)\n")
        env = dict(os.environ, MENUS_TEST_GAME=image)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out", out,
                            "--menus-out", mout, "--port-out", os.path.join(d, "port")], cwd=ROOT,
                           capture_output=True, text=True, env=env, timeout=50)
        assert p.returncode == 1, p.stdout + p.stderr
        assert os.path.exists(image + ".stopped"), "the run was not stopped: " + p.stdout
        with open(os.path.join(mout, "lobby.json")) as f:
            data = json.load(f)
        assert data["guard"]["screen"] == 0xe and "countdown" in data["guard"]["text"], data["guard"]
        assert 1.5 < data["guard"]["second"] < 5, data["guard"]
        assert "guard stopped the run" in data["stop"] and "countdown" in data["stop"], data["stop"]
        assert [row[1:] for row in data["sessions"]] == [[1, 3, 0, 2, 2], [1, 3, 1, 2, 2]], data["sessions"]
        with open(os.path.join(mout, "lobby.txt")) as f:
            text = f.read()
        assert "session manager (second: manager state / session state / countdown flag" in text, text
        # the player slots: the first pad alone, then the second
        # with the same profile handle
        first = [0x1ec00000, 0, 0]
        assert [row[1:] for row in data["slots"]][-2:] == [[first, None, None, None],
                                                           [first, [0x1ec00000, 1, -1], None, None]], data["slots"]
        assert "player slots (second: pads 1 to 4" in text, text
        assert "0x1ec00000 (controller 0, session user 0) - - -" in text, text
        assert ("0x1ec00000 (controller 0, session user 0) 0x1ec00000 (controller 1, session user -1) - - "
                "(pads 1 and 2 hold one handle)") in text, text
        # a table that kept the handle alone
        assert menus.slots_words([2.0, 0x1ec00000, None, 0x1ec00100, None]) == \
            "2.0: 0x1ec00000 - 0x1ec00100 -", menus.slots_words([2.0, 0x1ec00000, None, 0x1ec00100, None])
        with open(os.path.join(mout, "summary.txt")) as f:
            summary = f.read()
        assert re.search(r"the guard stopped the run at [0-9.]+ s: the lobby's start", summary), summary
        # the stopped run's table again, from the readings the table keeps
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--table-only", "--play", fake,
                            "--out", out, "--menus-out", mout, "--port-out", os.path.join(d, "port")], cwd=ROOT,
                           capture_output=True, text=True, env=env, timeout=50)
        assert p.returncode == 1, p.stdout + p.stderr
        with open(os.path.join(mout, "lobby.json")) as f:
            again = json.load(f)
        for key in ("guard", "screens", "presses", "stop", "sessions", "slots"):
            assert again[key] == data[key], (key, again[key], data[key])


@check
def level_mark_by_the_runtime():
    """A game-start script's level mark is the runtime's own:
    the script goes to port/play whole, and the table gives the runtime's
    level lines and its making of the mark from port/play's report. Round
    255: the runner's own level reading and append (--level-mark runner)
    are gone, and a run on a runtime that counts no level whose start came
    between two looks (its source has the log line's
    phrase) is refused before anything starts."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        old = runtime_file(d, True)
        new = os.path.join(d, "gamepad_script_292.c")
        with open(new, "w") as f:
            f.write('/* a stand-in */\nint pad_word(const char *w) { return strcmp(w, "pad") == 0; }\n'
                    'const char *line = "level %%d began (...: %s; ...)";\n' % menus.RUNTIME_LEVEL_COUNT)
        assert menus.runtime_counts_levels(new) is True and menus.runtime_counts_levels(old) is False
        assert menus.runtime_counts_levels(os.path.join(d, "none.c")) is None
        script = os.path.join(d, "start.txt")
        with open(script, "w") as f:
            f.write("# a test path for a game start\n# menus: --game-start --cache test-game\n"
                    "1     press start-button 8    # split screen lobby [0xe]: start\n"
                    "level mark                    # [any]: the level begins\n"
                    "+60   tap start-button        # in the game [any]: start\n"
                    "+15   tap b-button            # pause screen [0xc3]: B\n")
        run = [sys.executable, os.path.join(HERE, "run.py"), script, "--menus-out", os.path.join(d, "menus")]
        # the command: the script whole, no followed copy (a dry run looks at
        # no runtime)
        for more in (["--runtime", new], ["--runtime", old]):
            out = subprocess.run(run + ["--dry-run"] + more, cwd=ROOT, capture_output=True, text=True, timeout=50)
            assert out.returncode == 0, out.stdout + out.stderr
            assert " --script %s " % script in out.stdout and menus.FOLLOW_ENV not in out.stdout, (more, out.stdout)
        out = subprocess.run(run + ["--dry-run", "--level-mark", "runner"], cwd=ROOT, capture_output=True,
                             text=True, timeout=50)
        assert out.returncode == 2 and "--level-mark" in out.stderr, out.stdout + out.stderr
        # a run on a runtime without the count: refused, the harness never called
        marker = os.path.join(d, "called")
        fake = os.path.join(d, "never_play.py")
        with open(fake, "w") as f:
            f.write("open(%r, 'w').close()\n" % marker)
        out = subprocess.run(run + ["--runtime", old, "--play", fake, "--out", os.path.join(d, "play"),
                                    "--port-out", os.path.join(d, "port")], cwd=ROOT, capture_output=True,
                             text=True, timeout=50)
        assert "does not count a level" in out.stdout and "start.txt" in out.stdout, out.stdout + out.stderr
        assert not os.path.exists(marker), "the harness was called for a runtime without the level count"
        assert not os.path.exists(os.path.join(d, "menus", "start.json")), os.listdir(d)
    # the tree's own runtime has the count 
    if os.path.exists(menus.RUNTIME_SCRIPT):
        assert menus.runtime_counts_levels() is True, "the tree's runtime does not count a level between two looks"
    # port/play's report: the runtime's level lines, its making of the mark
    report = {"summary": {"gamepad": [
        {"what": "start.txt: 6 lines, 4 steps; a gamepad in the first port (at 0.1 s of the run)"},
        {"what": "2.29 s: level 1 began (the game's tick count set up again; its tick 0 when seen, 0 ticks "
                 "counted) (at 2.4 s of the run)"},
        {"line": 3, "what": "start-button down", "run second": 1.1, "script second": 1.0, "note": ""},
        {"what": "527.10 s: level 2 began (the game's tick count back to 0 from 15810 in 0.050 s, no more than the "
                 "game runs in that time: %s; 15810 ticks counted) (at 527.2 s of the run)" %
                 menus.RUNTIME_LEVEL_COUNT},
        {"line": 4, "what": "mark", "run second": 527.2, "script second": 527.1, "note": "", "level": 2, "tick": 0},
        {"line": 5, "what": "start-button tap", "run second": 587.2, "script second": 587.1, "note": ""}]}}
    levels = menus.runtime_levels(report)
    assert levels == [[2.4, 1, "seen"], [527.2, 2, "tick back"]], levels
    mark = menus.mark_made(report)
    assert mark == {"line": 4, "run second": 527.2, "level": 2, "tick": 0}, mark
    assert menus.mark_made({"summary": {"gamepad": report["summary"]["gamepad"][:4]}}) is None
    words = menus.level_mark_words(levels, mark, 2)
    for part in ("on the runtime's own level mark (line 4), made at 527.2 s of the run at level 2's tick 0",
                 "by its tick count gone back, the last level's end not seen"):
        assert part in words, (part, words)
    assert "the runner's own reading" not in words, words
    assert "which was not made (2 steps after it; the runtime's level starts: 2.4 s: level 1)" in \
        menus.level_mark_words(levels[:1], None, 2)
    # the table's lines
    text = menus.table_text("start", {"level mark": "runtime"}, [], [], report,
                            {"runtime levels": levels, "mark": mark, "after mark": 2})
    assert "level starts read" not in text, text
    assert "slack" not in text and "slack: 80 s more" in menus.table_text(
        "start", {"level mark": "runtime", "slack": 80.0}, [], [], report, {"runtime levels": levels})
    assert "steps in the game" not in menus.table_text("menu", {}, [], [], report, {"runtime levels": levels}), \
        "a script that starts no game has a level mark line"
    assert "the runtime's level starts (run second: level, how it counted it): 2.4: level 1 (the time globals " \
           "seen set up), 527.2: level 2 (its tick count gone back: the last level's end not seen)" in text, text
    assert "steps in the game: on the runtime's own level mark (line 4), made at 527.2 s" in text, text


def later_lobby_press(mine):
    """What is wrong with the last of MINE (the first pad's presses up to
    it), an A on a games list or a lobby after the level mark; None when it
    is one a game-start script may make there: the join of another copy's
    game (the move down to it just before), the start entry of the lobby
    that B on the post-game statistics opened afresh, that lobby's second
    entry (one d-pad right just after that B), or the start entry again
    (one d-pad left just after a game type's variant was picked, which
    leaves the second entry focused), or the second entry again just after a
    map was picked. One d-pad right and one left on the lobby end on the
    start entry wherever its focus was."""
    found = [(menus.expected_screen(s["note"]), s["words"][0]) for s in mine]
    if found[-1] == (0xd, "a-button"):
        return None if found[-2:-1] == [(0xd, "dpad-down")] else "A on the games list with no move to a game"
    if found[-1] != (0xe, "a-button"):
        return "not an A on a lobby"
    if found[-2:-1] == [(0x10, "b-button")] or found[-3:-1] == [(0x10, "b-button"), (0xe, "dpad-right")]:
        return None
    if found[-3:-1] == [(0xd0, "a-button"), (0xe, "dpad-left")]:
        return None
    if found[-2:-1] == [(0x1e, "a-button")]:
        return None                 # the sign-in opens the lobby afresh
    if found[-3:-1] == [(0xe, "dpad-right"), (0xe, "dpad-left")]:
        return None                 # right, then left: the start entry, wherever the focus was
    if found[-2:-1] == [(0xce, "a-button")]:
        return None                 # a map that was picked leaves the second entry focused too
    if found[-3:-1] == [(0x7, "dpad-up"), (0x7, "a-button")] and "(not signed in)" in mine[-1]["note"]:
        return None                 # the player left the game: its A asks for a profile, whatever the lobby's focus
    return "A on a lobby whose focus no run has read"


def starts_here(steps, lines):
    """Whether one of LINES is an A on a lobby's start entry."""
    return any(menus.expected_screen(s["note"]) == 0xe and "start entry" in s["note"] for s in presses(steps)
               if s["line"] in lines)


@check
def game_start_scripts():
    """A script that starts a game says so with --game-start
    on its settings line, and only such a script takes a lobby's start
    entry; it has one 'level mark' after that A, and every step after the
    mark counts from it in seconds ('+SECONDS', so the menus' pace before
    the level does not move the steps in the game); an A on a lobby after
    the mark (a second game from the same lobby) comes only as
    the first pad's next press after its B on the post-game statistics,
    which opens the lobby afresh; it keeps the game's map
    copies with --cache (a name of its own for each link tag), and the
    runner's guard for it is the campaign screens' only. No game-start
    script steps on the main menu's campaign entry (the general rule) but
    one with --campaign, whose level needs no lobby.
    An A on a lobby after the mark may also change the game
    type between two games: right after that B, one d-pad right and A open
    the squad settings, whose game types' variant (A on 0xd0) closes them
    back to the lobby with its second entry focused, and one d-pad left
    then makes the next A the start entry's. A copy that has left its own
    session may join another after the mark (its A on the games list)."""
    caches = {}
    starts = 0
    # (a guest's start comes from its host, game-link-guest.txt)
    for path in scripts():
        name = os.path.basename(path)
        own, _ = menus.script_settings(path)
        steps = steps_of(path)
        game = menus.GAME_START in own
        offsets, mark = menus.level_offsets(path)
        if not game:
            assert mark is None and not offsets, "%s: a level mark with no --game-start" % name
            continue
        starts += 1
        assert own.get(menus.GAME_START) == [""], (name, own)
        assert not lobby_problems(steps, True), name
        # the host's A on its lobby's start entry, or a guest's A on the
        # games list (it joins; the host starts the game for both)
        lobby_a = [s["line"] for s in presses(steps) if s["words"][0] == "a-button" and s.get("pad", 1) == 1
                   and menus.expected_screen(s["note"]) in (0xe, 0xd)]
        campaign = menus.CAMPAIGN in own
        assert mark is not None and (campaign or lobby_a and lobby_a[0] < mark), (name, mark, lobby_a)
        before = [line for line in lobby_a if line < mark]
        # an A on a lobby after the mark is a second game from the same lobby
        # or the way to its game type, and one on a
        # games list there joins another copy's game
        for line in lobby_a:
            if line >= mark:
                problem = later_lobby_press([s for s in presses(steps) if s.get("pad", 1) == 1 and s["line"] <= line])
                assert not problem, (name, line, problem)
        # the script takes a lobby's start entry, or another copy starts its
        # game; the lobby rules see the first kind only
        assert starts_here(steps, lobby_a) == bool(lobby_problems(steps)), name
        later = [s for s in steps if s["line"] > mark]
        assert later and all(s["line"] in offsets for s in later), (name, [s["line"] for s in later
                                                                            if s["line"] not in offsets])
        assert all(s["action"] in ("tap", "plug", "unplug", "mark") for s in later), name
        tag = own.get("--tag", [menus.DEFAULTS["tag"]])[-1]
        cache = own.get("--cache", [None])[-1]
        assert cache, "%s keeps no map copies (--cache)" % name
        assert caches.setdefault(cache, tag) == tag, (name, cache, tag, caches)
    assert starts, "no game-start script"
    # the settings line: --game-start takes no value
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = os.path.join(d, "g.txt")
        with open(p, "w") as f:
            f.write("# g\n# menus: --game-start --cache c --seconds 9\n60 press start-button 8 # title [0x9]: s\n")
        own, problems = menus.script_settings(p)
        assert not problems and own == {"--game-start": [""], "--cache": ["c"], "--seconds": ["9"]}, (own, problems)
        with open(p, "w") as f:
            f.write("# g\n# menus: --game-start=1\n60 press start-button 8 # title [0x9]: s\n")
        assert menus.script_settings(p)[1], "--game-start=1 read with no problem"
        with open(p, "w") as f:
            f.write("# g\n60 press start-button 8 # title [0x9]: s\n90 press a-button 8 # lobby [0xe]: A\n"
                    "level mark # [any]: the level\n+60 tap start-button # [any]: pause\n"
                    "+15 tap b-button # pause [0xc3]: B\n+4r tap b-button # [any]: B\n+5 tap b-button # [any]\n")
        offsets, mark = menus.level_offsets(p)
        assert mark == 4 and offsets == {5: 60.0, 6: 75.0}, (mark, offsets)


def in_game_seconds(path, screen, button, words=""):
    """A game-start script's steps after its level mark on a screen (by the
    id its note names) with a button, and a phrase of the note when given:
    their seconds after the level's start, in order."""
    offsets, _ = menus.level_offsets(path)
    return [offsets[s["line"]] for s in presses(steps_of(path))
            if s["line"] in offsets and s["words"][0] == button
            and menus.expected_screen(s["note"]) == screen and words in s["note"]]


def menu_seconds(path, screen, button, words=""):
    """A script's steps before its level mark on a screen with a button (and
    a phrase of the note): their times, seconds after the game's start."""
    offsets, mark = menus.level_offsets(path)
    return [s["time"] for s in presses(steps_of(path))
            if (mark is None or s["line"] < mark) and s["words"][0] == button
            and menus.expected_screen(s["note"]) == screen and words in s["note"]]


@check
def link_games_keep_their_order():
    """The system link games play their steps in the order the game
    needs, counted on each copy from its own level start (the copies of a
    game that starts with every guest in its lobby begin their levels
    together: within 2.3 s), and each copy names the
    other copies' bases. In each three-copy game the third copy joins the
    lobby before the second and the host's A on its start entry comes 60 s
    after the second join at least (both in). The team game
    (game-link-three-host, -guest, -third): both guests pick the next team
    (A on change teams, 0xc6) before the second copy quits, the second
    copy quits 60 s before the third at least (the game goes on between:
    team 1 keeps the third copy's player), the host never quits, and its B
    on the post-game statistics comes 60 s after the third copy's quit at
    least (the finish countdown takes some 14 s). The host's quit with
    one guest (game-link-host-quits, game-link-guest-takes-over): the
    guest's B on the post-game statistics comes 60 s after the host's A on
    its quit dialog at least (the take-over, then the finish
    countdown, 16.2 s, then the statistics). The host's quit with two
    guests (game-link-three-quit-host, -guest, -third: the third copy, the first to join, takes the session over
    and keeps the lead, the host's part may go on to the second copy): each guest
    closes its first pause screen 5 s before the quit at least (the take-over's joining screen takes an open one down first), and its
    start after the quit comes 60 s after it at least; the second copy sets
    its handicap (end game is the leader's) 40 s before the third copy's end
    game at least; the second copy's B on the post-game statistics comes
    30 s after that end game at least (the finish countdown), and the third
    copy's B there 10 s after the second copy has left the session (its A
    on the leave choice) at least, so the leader's lobby is its own."""
    paths = dict((os.path.basename(p)[:-4], p) for p in scripts())
    groups = [("game-link-three-host", "game-link-three-guest", "game-link-three-third"),
              ("game-link-host-quits", "game-link-guest-takes-over"),
              ("game-link-three-quit-host", "game-link-three-quit-guest", "game-link-three-quit-third")]
    for group in groups:
        for name in group:
            assert name in paths, "%s.txt is not a script here" % name
        own = dict((n, PLAY.online_loopback(menus.script_settings(paths[n])[0]["--online-loopback"][-1]))
                   for n in group)
        for n in group:
            assert sorted(own[n][1:]) == sorted(own[m][0] for m in group if m != n), (n, own)
            assert menus.GAME_START in menus.script_settings(paths[n])[0], n
    for host, second, third in (groups[0], groups[2]):
        joins = dict((n, menu_seconds(paths[n], 0xd, "a-button", "joins")) for n in (second, third))
        assert len(joins[second]) == 1 and len(joins[third]) == 1, joins
        assert joins[third][0] < joins[second][0], joins
        start = menu_seconds(paths[host], 0xe, "a-button", "start entry")
        assert start and start[-1] >= joins[second][0] + 60, (host, start, joins)
    host, second, third = (paths[n] for n in groups[0])
    leave = {}
    for path in (second, third):
        picks = in_game_seconds(path, 0xc6, "a-button", "picks")
        quits = in_game_seconds(path, 0x7, "a-button", "leaves the game")
        assert len(picks) == 1 and len(quits) == 1, (path, picks, quits)
        leave[path] = (picks[0], quits[0])
    assert max(leave[second][0], leave[third][0]) < leave[second][1], leave
    assert leave[second][1] + 60 <= leave[third][1], leave
    back = in_game_seconds(host, 0x10, "b-button")
    assert back and back[0] >= leave[third][1] + 60, (back, leave)
    assert not in_game_seconds(host, 0x7, "a-button"), "the hosting copy never quits the three-copy team game"
    host_q, guest_q = (paths[n] for n in groups[1])
    quit_ = in_game_seconds(host_q, 0x7, "a-button", "leaves the game")
    assert len(quit_) == 1, quit_
    back = in_game_seconds(guest_q, 0x10, "b-button")
    assert len(back) == 1 and back[0] >= quit_[0] + 60, (back, quit_)
    host_q, second, third = (paths[n] for n in groups[2])
    quit_ = in_game_seconds(host_q, 0x7, "a-button", "leaves the game")
    assert len(quit_) == 1, quit_
    for path in (second, third):
        offsets, _ = menus.level_offsets(path)
        starts = [offsets[s["line"]] for s in presses(steps_of(path))
                  if s["line"] in offsets and s["words"][0] == "start-button" and offsets[s["line"]] > quit_[0]]
        assert len(starts) == 1 and starts[0] >= quit_[0] + 60, (path, starts, quit_)
        closes = in_game_seconds(path, 0xc3, "b-button", "closes")
        assert closes and closes[0] <= quit_[0] - 5, (path, closes, quit_)
    handicap = in_game_seconds(second, 0x2d, "a-button")
    ends = in_game_seconds(third, 0x7, "a-button", "ends the game")
    assert len(handicap) == 1 and len(ends) == 1 and ends[0] >= handicap[0] + 40, (handicap, ends)
    assert not in_game_seconds(second, 0x7, "a-button", "ends the game"), "the second copy does not lead"
    back_second = in_game_seconds(second, 0x10, "b-button")
    leaves = in_game_seconds(second, 0x7, "a-button", "leaves the session")
    back_third = in_game_seconds(third, 0x10, "b-button")
    assert len(back_second) == 1 and back_second[0] >= ends[0] + 30, (back_second, ends)
    assert len(leaves) == 1 and leaves[0] > back_second[0], (leaves, back_second)
    assert len(back_third) == 1 and back_third[0] >= leaves[0] + 10, (back_third, leaves)


@check
def guard_lets_a_game_start_go_on():
    """With --game-start the guard lets the lobby's start, the session
    manager's start and in-game states and a pause screen in a second
    player's window (channel 5, window 1) go on, and still stops
    the run at a campaign screen; the table names the pause screen and the
    dialog in that window."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tag_dir = os.path.join(d, "port", "menus")
        os.makedirs(tag_dir)
        src, image = os.path.join(d, "game.c"), os.path.join(tag_dir, "image-run.elf")
        with open(src, "w") as f:
            f.write(GAME_START_C)
        p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            not_built(clang, p)
        fake = os.path.join(d, "guard_play.py")
        with open(fake, "w") as f:
            f.write(GUARD_PLAY)
        script = os.path.join(d, "start.txt")
        with open(script, "w") as f:
            f.write("# a test path for a game start\n# menus: --game-start --cache test-game\n"
                    "1     press start-button 8    # split screen lobby [0xe]: start (the stand-in reads no pad)\n"
                    "level mark                    # [any]: the level begins\n"
                    "+60   tap start-button        # in the game [any]: start\n"
                    "+15   tap b-button            # pause screen [0xc3]: B\n")
        env = dict(os.environ, MENUS_TEST_GAME=image)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        # the script goes to port/play whole (the runtime makes its level
        # mark: no followed copy), and the runner reads no level
        # start of its own
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out", out,
                            "--menus-out", mout, "--port-out", os.path.join(d, "port")],
                           cwd=ROOT, capture_output=True, text=True, env=env, timeout=50)
        assert p.returncode == 1, p.stdout + p.stderr
        assert " --script %s " % script in p.stdout and menus.FOLLOW_ENV not in p.stdout, p.stdout
        assert not os.path.exists(os.path.join(mout, "run-scripts")), os.listdir(mout)
        with open(os.path.join(mout, "start.json")) as f:
            data = json.load(f)
        assert data["settings"]["level mark"] == "runtime", data["settings"]
        assert "levels" not in data and "game" not in data and data["taps"] is None, sorted(data)
        assert data["guard"] and data["guard"]["screen"] == 0xda, data["guard"]
        assert 3.5 < data["guard"]["second"] < 8, data["guard"]
        states = [row[1] for row in data["sessions"]]
        assert 2 in states and 3 in states, data["sessions"]
        with open(os.path.join(mout, "start.txt")) as f:
            text = f.read()
        assert "5.1 c_mp_pause_game_screen (0xc3)" in text, text
        assert "5.1 c_dialog_choice_screen (0x7) dialog 0xaf" in text, text
        assert data["settings"]["game start"] == {"executable": bool(os.environ.get("HALO2_PORT_XBE"))}, \
            data["settings"]
        # the table says the mark was not made (the stand-in has no runtime
        # to make it)
        assert "steps in the game: on the runtime's own level mark, which was not made (2 steps after it" in text, text
        assert "level starts read" not in text, text
        # the readings of teams: the built-in variants, the lobby's variant
        # before and after the countdown, the game options' rows, the
        # handicap and the finish countdown
        assert data["builtins"] and data["builtins"][-1][1] == [[7, 1, 0x41], [1, 2, 0x40]], data["builtins"]
        assert ("2 built-in variants; engine 1: 1 (teams 1; no-team entry none; team changes 1); engine 2: 1 "
                "(teams none; no-team entry none; team changes 1)") in text, text
        variants = [f["variant"] for _, f in data["facts"] if f["variant"]]
        assert variants[0] == [2, 0] and variants[-1] == [1, 0x41], data["facts"]
        assert any(f["options"] == ["3.4", 0x16, [0x2, 0x16]] for _, f in data["facts"]), data["facts"]
        handicaps = [f["players"][0][1] for _, f in data["facts"] if f["players"] and f["players"][0]]
        assert handicaps[0] == 0 and handicaps[-1] == 2, data["facts"]
        assert "game options in window 3.4, category 0x16, rows' settings 0x2 0x16" in text, text
        assert re.search(r"finish countdown: on at [0-9.]+ s \(tick \d+, \d+ ticks left\), ran out at [0-9.]+ s", text), \
            text
        assert data["settings"]["preferences"] == "none kept", data["settings"]
        # the table again with the executable setting the other way: what
        # only the run knew stays the run's, and the readings are the same
        again_env = dict(env)
        if again_env.pop("HALO2_PORT_XBE", None) is None:
            again_env["HALO2_PORT_XBE"] = "/nonexistent/stand-in"
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--table-only", "--play", fake,
                            "--out", out, "--menus-out", mout, "--port-out", os.path.join(d, "port")], cwd=ROOT,
                           capture_output=True, text=True, env=again_env, timeout=50)
        assert p.returncode == 1, p.stdout + p.stderr
        with open(os.path.join(mout, "start.json")) as f:
            again = json.load(f)
        assert again["settings"]["game start"] == data["settings"]["game start"], again["settings"]
        assert again["settings"]["preferences"] == "none kept", again["settings"]
        assert again["settings"]["level mark"] == "runtime", again["settings"]
        for key in ("facts", "builtins", "presses"):
            assert again[key] == data[key], (key, again[key], data[key])


# a stand-in game for the game-start guard check: a lobby whose countdown
# starts at 1 s (its time globals counting the menus' level's ticks), the
# session manager in its start game state at 1.5 s and in game at 2 s with
# a new level's tick 0, a pause screen in channel 5's window 1 at 2.5 s with a
# choice dialog (id 0xaf) over it at 3 s, and the campaign options (0xda)
# at 4 s; it ends after 30 s or as soon as its parent is gone
GAME_START_C = textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's game-start check */
    #include <unistd.h>
    struct screen { char before[0x70]; long id; char rest[0x610 - 0x74]; long dialog; };
    static struct screen lobby_screen, pause_screen, dialog_screen, campaign_screen;
    static unsigned char session[0x7420];
    /* the time globals (g_game_time_globals points to them): active, the tick at +8 */
    struct time_globals { unsigned char active; char pad[7]; long tick; };
    static struct time_globals times;
    struct time_globals *g_game_time_globals;
    char g_window_manager[0x1268];
    unsigned char g_session_lifecycle_state[0x40];
    unsigned char g_player_slots[0xc70 * 4];
    /* a lobby's game options screen (its category at +0xc9c, its
       option list at +0xca0), the tag table its rows' settings come from,
       the finish countdown (g_current_game: +0x1128, +0x112c) and the saved game
       cache's built-in files (g_saved_game_storage_cache) */
    struct option_list { long id; long pad; long count; long *refs; };
    struct options_screen { char before[0x70]; long id; char rest[0xc9c - 0x74]; long category;
                            struct option_list *list; };
    static struct options_screen options_screen;
    static struct option_list option_list;
    static long refs[4], settings[2];
    struct tag { long a, b; long *data; long d; };
    static struct tag tags[8];
    struct tag *g_tag_instances;
    struct game_options { char before[0x1128]; unsigned char finish; char pad[3]; long finish_ticks; };
    static struct game_options options;
    struct game_options *g_current_game;
    static unsigned char cache[4 + 3 * 0x1e4];
    unsigned char *g_saved_game_storage_cache;
    static void wait_while_parent(pid_t parent, int tenths)
    {
        while (tenths-- > 0 && getppid() == parent)
        {
            usleep(100000);
            times.tick += 3;
            if (options.finish && options.finish_ticks > 0)
                options.finish_ticks = options.finish_ticks > 30 ? options.finish_ticks - 30 : 0;
        }
    }
    int main(void)
    {
        pid_t parent = getppid();
        lobby_screen.id = 0xe;
        pause_screen.id = 0xc3;
        dialog_screen.id = 7;
        dialog_screen.dialog = 0xaf;
        campaign_screen.id = 0xda;
        *(struct screen **)(g_window_manager + 0x19c) = &lobby_screen;
        *(long *)(session + 0x741c) = 5;
        *(long *)(session + 0x54) = 1;
        *(long *)(session + 0x1118) = 1;
        times.active = 1;
        times.tick = 1000;  /* the menus' level, running */
        g_game_time_globals = &times;
        g_session_lifecycle_state[0] = 1;
        *(long *)(g_session_lifecycle_state + 4) = 1;
        *(unsigned char **)(g_session_lifecycle_state + 0x34) = session;
        settings[0] = 0x2;
        settings[1] = 0x16;
        tags[5].data = &settings[0];
        tags[6].data = &settings[1];
        refs[1] = 0x10005;
        refs[3] = 0x20006;
        option_list.id = 0x16;
        option_list.count = 2;
        option_list.refs = refs;
        options_screen.id = 0xde;
        options_screen.category = 0x16;
        options_screen.list = &option_list;
        g_tag_instances = tags;
        *(struct options_screen **)(g_window_manager + 0x2bc) = &options_screen;
        *(long *)cache = 3;
        *(long *)(cache + 4 + 0x1e4) = 7;
        *(long *)(cache + 4 + 0x1e4 + 4 + 0x44) = 1;
        *(long *)(cache + 4 + 0x1e4 + 4 + 0x48) = 0xf9b | 0x40;
        *(long *)(cache + 4 + 2 * 0x1e4) = 1;
        *(long *)(cache + 4 + 2 * 0x1e4 + 4 + 0x44) = 2;
        *(long *)(cache + 4 + 2 * 0x1e4 + 4 + 0x48) = 0xf9a | 0x40;
        g_saved_game_storage_cache = cache;
        g_current_game = &options;
        *(long *)(session + 0x4db0 + 0x44) = 2;
        *(long *)g_player_slots = 1 << 4;
        wait_while_parent(parent, 10);
        *(struct options_screen **)(g_window_manager + 0x2bc) = 0;
        *(long *)(session + 0x4db0 + 0x44) = 1;
        *(long *)(session + 0x4db0 + 0x48) = 0xf9b | 0x40;
        session[0x49a8] = 1;
        wait_while_parent(parent, 5);
        *(long *)(g_session_lifecycle_state + 4) = 2;
        wait_while_parent(parent, 5);
        *(long *)(g_session_lifecycle_state + 4) = 3;
        times.tick = 0;     /* the game's level: its tick 0 */
        *(struct screen **)(g_window_manager + 0x19c) = 0;
        wait_while_parent(parent, 5);
        *(struct screen **)(g_window_manager + 0xdc) = &pause_screen;
        *(long *)(g_player_slots + 0x200) = 2;
        wait_while_parent(parent, 5);
        *(struct screen **)(g_window_manager + 0xdc) = &dialog_screen;
        options.finish = 1;
        options.finish_ticks = 210;
        wait_while_parent(parent, 10);
        *(struct screen **)(g_window_manager + 0x19c) = &campaign_screen;
        wait_while_parent(parent, 300);
        return 0;
    }
''')


# a stand-in game for the gate: its window manager shows the main menu, and
# its input globals count a d-pad up press down one a frame (a frame every
# 0.3 s) while its own clock says the press is down (from 1 s, for the
# hold given), as input_read_gamepads does; it writes the most frames counted
# and the moves the menu would make (controller_button_is_repeating at slow frames)
GATE_GAME_C = textwrap.dedent("""\
    /* a stand-in game for port/menus/test.py's gate check */
    #include <stdio.h>
    #include <stdlib.h>
    #include <time.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    char g_window_manager[0x1268];
    unsigned char g_input_globals[0x1b0];
    static struct timespec start;
    static double now(void)
    {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return (t.tv_sec - start.tv_sec) + (t.tv_nsec - start.tv_nsec) / 1e9;
    }
    int main(void)
    {
        struct timespec frame = {0, 300000000};
        double hold = atof(getenv("MENUS_TEST_HOLD"));
        unsigned char *count = (unsigned char *)g_input_globals + 0x24 + 0x18;
        int most = 0, moves = 0;
        FILE *f;
        shown.id = 6;
        *(struct screen **)(g_window_manager + 0x19c) = &shown;
        clock_gettime(CLOCK_MONOTONIC, &start);
        while (now() < 1.0 + hold + 2.0)
        {
            double t = now();
            *(volatile unsigned char *)count = (t >= 1.0 && t < 1.0 + hold) ? *count + 1 : 0;
            if (*count > most)
                most = *count;
            if (*count == 1 || *count >= 3)
                moves++;
            nanosleep(&frame, NULL);
        }
        f = fopen(getenv("MENUS_TEST_OUT"), "w");
        fprintf(f, "%d %d\\n", most, moves);
        fclose(f);
        return 0;
    }
""")

GATE_SCRIPT = textwrap.dedent("""\
    # a test path for the gate
    0.2   press start-button 0.1  # main menu [0x6]: start (the stand-in counts only the d-pad)
    1     press dpad-up 3         # main menu [0x6]: focus up
""")


# a stand-in for the graphics device's frame file (--every-frame): frame k's
# picture (64 x 48, 32 bits a pixel, k * 100 pixels lit) is renamed into
# place and then its note, as port/graphics does, every 0.04 s
FRAME_WRITER = textwrap.dedent('''\
    import os, struct, sys, time
    path, count = sys.argv[1], int(sys.argv[2])
    w, h = 64, 48
    def put(name, data):
        with open(name + ".tmp", "wb") as f:
            f.write(data)
        os.rename(name + ".tmp", name)
    for k in range(1, count + 1):
        px = bytearray(w * h * 4)
        for i in range(k * 100):
            px[i * 4 + (k % 3)] = 7
        px[(w * h - 1) * 4 + 3] = 255  # the fourth byte alone: still black
        head = b"BM" + struct.pack("<IHHI", 54 + len(px), 0, 0, 54) + \\
            struct.pack("<iiiHHIIiiII", 40, w, h, 1, 32, 0, len(px), 0, 0, 0, 0)
        put(path, head + bytes(px))
        put(path + ".txt", b"backend\\tstand-in\\nframe\\t%d\\n" % k)
        time.sleep(0.04)
''')


@check
def every_frame_reads_each_frame_once():
    """--every-frame: the runner reads each frame the device writes, only
    while its note names it (a picture newer than the note is the next
    frame's), counts its pixels not black (the fourth byte ignored), and
    the table gives the frames read, the numbers missed and the frames
    without the backdrop by parity; the run asks the device for every frame
    on its presenting thread."""
    assert menus.frame_counts(b"not a picture") is None
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        writer = os.path.join(d, "writer.py")
        with open(writer, "w") as f:
            f.write(FRAME_WRITER)
        frame = os.path.join(d, "frame.bmp")
        reader = menus.FrameReader(frame, menus.time.time() - 1)
        p = subprocess.Popen([sys.executable, writer, frame, "30"])
        started = menus.time.time()
        while p.poll() is None:
            reader.poll(menus.time.time() - started)
            menus.time.sleep(0.005)
        reader.poll(menus.time.time() - started)
        got = reader.frames
        assert len(got) >= 20, got
        assert all(f[2] == f[1] * 100 and f[3] == 64 * 48 for f in got), [f[:4] for f in got]
        numbers = [f[1] for f in got]
        assert numbers == sorted(set(numbers)) and numbers[-1] == 30, numbers
        # the summary and the table: seconds from 12 on count, by parity
        frames = [[13.0 + i, 100 + i, lit, 307200, "%08x" % i]
                  for i, lit in enumerate([300000, 300000, 5000, 300000, 300000, 10])]
        frames.insert(0, [3.0, 98, 0, 307200, "0"])
        every = menus.every_frame_summary(frames)
        assert every["read"] == 7 and every["missed"] == 1 and every["first"] == 98, every
        assert every["parity"] == {"even": [2, 1, 0], "odd": [2, 0, 1]}, every["parity"]
        assert [f[1] for f in every["without"]] == [102, 105], every["without"]
        out = os.path.join(d, "menus")
        data, text = menus.write_table("path", os.path.join(d, "play"), out, [], {"every frame": True}, {},
                                       watched={"frames": frames})
        assert data["every frame"]["parity"] == every["parity"], data["every frame"]
        assert "7 frames read, numbers 98 to 105, 1 numbers between them not read" in text, text
        assert "even 2 / 1 / 0, odd 2 / 0 / 1" in text and "102 at 15.0 s: 5000, 105 at 18.0 s: 10" in text, text
        assert "every frame: 7 read" in menus.summary_text([data]), menus.summary_text([data])
        again = menus.kept_readings(menus.kept_table(os.path.join(out, "path.json")))
        assert again["frames"] == frames, again["frames"]
    for extra, want in (([], False), (["--every-frame"], True)):
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "settings", "--dry-run"] + extra,
                           cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stdout + p.stderr
        for v in menus.EVERY_FRAME_ENV:
            assert ("--env=" + v in p.stdout) == want, (extra, p.stdout)


@check
def gate_moves_a_long_dpad_hold_once():
    """A d-pad hold of 3 s read every 0.3 s moves the focus on every read
    from the third when ungated; with the gate the runner stops the game
    once the game has counted it twice and lets it go on after the release,
    so it moves once, and the table says so."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tag_dir = os.path.join(d, "port", "menus")
        os.makedirs(tag_dir)
        src, image = os.path.join(d, "game.c"), os.path.join(tag_dir, "image-run.elf")
        with open(src, "w") as f:
            f.write(GATE_GAME_C)
        p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            not_built(clang, p)
        fake = os.path.join(d, "guard_play.py")
        with open(fake, "w") as f:
            f.write(GUARD_PLAY)
        script = os.path.join(d, "path.txt")
        with open(script, "w") as f:
            f.write(GATE_SCRIPT)
        got = {}
        for mode, extra in (("gated", []), ("ungated", ["--no-gate", "--dpad-hold", "3"])):
            result = os.path.join(d, mode + ".txt")
            env = dict(os.environ, MENUS_TEST_GAME=image, MENUS_TEST_HOLD="3", MENUS_TEST_OUT=result,
                       MENUS_TEST_SAVES="1")
            mout = os.path.join(d, "menus-" + mode)
            p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out",
                                os.path.join(d, "play"), "--menus-out", mout, "--port-out", os.path.join(d, "port")]
                               + extra, cwd=ROOT, capture_output=True, text=True, env=env, timeout=60)
            assert p.returncode == 1, p.stdout + p.stderr
            with open(result) as f:
                most, moves = [int(x) for x in f.read().split()]
            with open(os.path.join(mout, "path.json")) as f:
                data = json.load(f)
            reads = [r for r in data["reads"] if r["button"] == "dpad-up"]
            assert len(reads) == 1, data["reads"]
            got[mode] = (most, moves, reads[0], data)
        most, moves, read, data = got["gated"]
        assert (most, moves) == (2, 1), "gated: the stand-in counted %d frames and moved %d times" % (most, moves)
        assert read["most"] == 2 and read["paused"] > 1.5 and read["gamepad"] == 0, read
        assert 0.9 < read["second"] < 1.8 and read["top"] == 6, read
        assert data["paused"] == round(read["paused"], 1), data["paused"]
        # the save folders the stand-in made and deleted: counted as they came
        counts = [n for _, n in data["saves"]]
        assert counts in ([0, 1, 0], [1, 0]), data["saves"]
        assert data["presses"][-1]["saves after"] == 0, (data["saves"], data["presses"][-1])
        with open(os.path.join(d, "menus-gated", "summary.txt")) as f:
            summary = f.read()
        assert "save folders over the run: " + " > ".join(str(n) for n in counts) in summary, summary
        most, moves, read, _ = got["ungated"]
        assert most >= 8 and moves >= 7, "ungated: %d frames, %d moves" % (most, moves)
        assert read["most"] >= 8 and not read.get("paused"), read


# a stand-in game that plays a whole path: the title (9), start opens the
# main menu (6), A the settings (0x13), B goes back, and one d-pad tap; it
# counts each press down for a few of the runner's polls. MENUS_TEST_MODE
# 'unread' leaves the last tap uncounted, 'ends' shows a dialog (8) after it
WHOLE_GAME_C = textwrap.dedent("""\
    /* a stand-in game for port/menus/test.py's whole path check: each screen
       has a list, its widgets and record pool at the console's places */
    #include <stdlib.h>
    #include <string.h>
    #include <unistd.h>
    struct widget { long v, type, flags, value0c; struct widget *parent, *child, *next, *previous;
                    char rest[0x70 - 0x20]; long at70; };
    static struct widget shown, list, items[5];
    static struct { char name[0x20]; long maximum, size; char gap[0x10]; long high; char gap2[8]; void *data;
                    unsigned long *bitmap; } pool;
    static short data[8][2];
    static unsigned long bitmap[1];
    char g_window_manager[0x1268];
    volatile unsigned char g_input_globals[0x1b0];
    /* the screen with a list of ROWS rows and the focus on row AT; the pool's
       first entry is not in use */
    static void menu(int screen, int rows, int at)
    {
        int i;
        for (i = 0; i < 8; i++)
            data[i][0] = (short)(0x7f00 + i);
        pool.maximum = 8;
        pool.size = sizeof(data[0]);
        pool.high = rows + 1;
        pool.data = data;
        pool.bitmap = bitmap;
        bitmap[0] = ((1ul << rows) - 1) << 1;
        shown.child = &list;
        list.type = 1;
        list.parent = &shown;
        list.child = items;
        list.at70 = (long)&pool;
        for (i = 0; i < 5; i++) {
            items[i].type = 2;
            items[i].parent = &list;
            items[i].next = i < 4 ? &items[i + 1] : 0;
            items[i].at70 = i < rows ? (data[i + 1][0] << 16) | (i + 1) : -1;
        }
        *(struct widget **)(g_window_manager + 0x19c + 0x2c) = &items[at - 1];
        shown.at70 = screen;
        *(struct widget **)(g_window_manager + 0x19c) = &shown;
    }
    static void press(int place, int screen, int rows, int at)
    {
        usleep(350000);
        g_input_globals[place] = 1;
        usleep(150000);
        g_input_globals[place] = 0;
        menu(screen, rows, at);
    }
    int main(void)
    {
        const char *mode = getenv("MENUS_TEST_MODE");
        char go;
        menu(9, 1, 1);
        if (read(0, &go, 1) != 1) /* the runner has found its game (WHOLE_PLAY) */
            return 1;
        usleep(500000);
        press(START, 6, 5, 1);
        press(A, 0x13, 3, 1);
        press(B, 6, strcmp(mode, "rows") ? 5 : 4, strcmp(mode, "row") ? 1 : 2);
        press(strcmp(mode, "unread") ? UP : 0, strcmp(mode, "ends") ? 6 : 8, 5, 5);
        usleep(600000);
        return 0;
    }
""")

# a stand-in for port/play/run.py that plays WHOLE_GAME_C, whose presses begin
# once the runner has its memory open (that takes seconds on a busy machine),
# and writes the report a run writes, but what its name (the path's) asks for: 'missed'
# leaves the last press out, 'fault' ends on a signal, 'black' draws nothing
# after the last press, 'silent' ends before its game starts and leaves
# nothing at all, 'broken' leaves half a report
WHOLE_PLAY = textwrap.dedent("""\
    import argparse, json, os, subprocess, sys, time
    ap = argparse.ArgumentParser()
    ap.add_argument("--name"); ap.add_argument("--tag"); ap.add_argument("--out"); ap.add_argument("--script")
    a, _ = ap.parse_known_args()
    mode = a.name[len("menus-"):]
    image = os.path.join(os.environ["MENUS_TEST_PORT"], a.tag, "image-run.elf")
    if mode == "silent":
        sys.exit(1)
    def opened(folder, target):
        for n in os.listdir(folder):
            try:
                if os.readlink(os.path.join(folder, n)) == target:
                    return True
            except OSError:
                pass
        return False
    began = time.time()
    game = subprocess.Popen([image], env=dict(os.environ, MENUS_TEST_MODE=mode), stdin=subprocess.PIPE)
    while time.time() - began < 30 and not opened("/proc/%d/fd" % os.getppid(), "/proc/%d/mem" % game.pid):
        time.sleep(0.02)
    late = time.time() - began - 5.0    # the script's own times are for a game found in 5 s
    game.stdin.write(b"g")
    game.stdin.flush()
    game.wait(timeout=30)
    pad = [{"line": line, "script second": at, "run second": at + late, "what": what, "note": ""} for line, at, what in (
        (3, 5.8, "start-button down"), (4, 6.3, "a-button down"), (5, 6.8, "b-button down"),
        (6, 7.3, "dpad-up tap (down for one read of the game)"))]
    if mode == "missed":
        pad.pop()
    d = os.path.join(a.out, a.name)
    os.makedirs(d, exist_ok=True)
    stop = {"signal": 11, "at": {"text": "somewhere"}, "what": "a fault"} if mode == "fault" else {"time limit": True}
    # a kept picture of 100 pixels after each press, the last one black
    frames = [{"number": i + 1, "second": 5.9 + late + i * 0.5, "lit": 0 if mode == "black" and i == 3 else 99,
               "pixels": 100, "colours": 9, "crc": "0"} for i in range(4)]
    rep = {"settings": {}, "frames": frames, "summary": {"gamepad": pad, "stop": stop, "reached": {
           "frames": 10, "frames_last_changed": 8.0 + late, "seconds": 8.1 + late}}}
    with open(os.path.join(d, "report.json"), "w") as f:
        f.write(json.dumps(rep)[:200 if mode == "broken" else None])
""")

WHOLE_SCRIPT = textwrap.dedent("""\
    # a test path back to the main menu
    # menus: --seconds 9 --tag %s
    5.8   press start-button 0.1  # title screen [0x9]: start
    6.3   press a-button 0.1      # main menu [0x6 1/5]: A
    6.8   press b-button 0.1      # settings [0x13 ?/3]: B
    7.3   tap dpad-up             # main menu [0x6 1/5]: the menu still answers
""")


def build_game(d, text, tags=("menus",), defines=()):
    """TEXT built as each tag's run image under D/port; the first image."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    src = os.path.join(d, "game.c")
    with open(src, "w") as f:
        f.write(text)
    images = [os.path.join(d, "port", tag, "image-run.elf") for tag in tags]
    for image in images:
        os.makedirs(os.path.dirname(image))
    p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", images[0], src] + ["-D%s=%d" % x for x in defines],
                       capture_output=True, text=True)
    if p.returncode:
        not_built(clang, p)
    for image in images[1:]:
        shutil.copy(images[0], image)
    return images[0]


@check
def a_levels_fade_in_is_no_black_picture():
    """A press that began a level may leave the black its first picture
    fades in from, when the picture after the next press is lit. It counts
    as a black picture when that one is black too, when nothing came after
    it, and when the press left a screen up."""
    def press(line, before, after, lit):
        return {"line": line, "note": "", "top before": before, "top after": after, "as expected": "yes",
                "frame": None if lit is None else {"lit": lit, "pixels": 307200}}
    lobby, level = press(1, 0xe, None, 0), press(2, None, None, 300000)
    for presses, want in (([lobby, level], []), ([lobby, press(2, None, None, 0)], [1, 2]), ([lobby], [1]),
                          ([lobby, press(2, None, None, None)], [1]), ([press(1, 0xe, 0xe, 0), level], [1]),
                          ([press(1, None, None, 0), level], [1]), ([press(1, 0xe, None, 300000), level], [])):
        got = [r["line"] for r in menus.black_presses(presses)]
        assert got == want, (presses, got, want)
    said = load_set().first_wrong(menus, {"wrong": ["x"], "presses": [lobby, press(2, None, None, 0)]})
    assert said == "line 1, : left a black picture", said


@check
def a_path_is_good_only_when_all_of_it_went_as_written():
    """The runner ends with status 0, and its summary calls a path good,
    only when every press came, was read by the game on the screen its
    comment names, the run lasted to its time limit and it ended on the main
    menu (the last press's own result). A press that never came, a last
    press the game did not read, a run that ended by a fault, one that ended
    on another screen, one that drew nothing after a press, one that left
    nothing and one that had the right screen with the focus on
    another row or with a row missing are each called wrong; the
    last one's table takes the place of an older good one. A report the
    runner cannot read is that path's failure alone: the good path comes
    after it in the same thread. Half a table and an older runner's summary
    in the folder stop nothing."""
    modes = {"good": None, "missed": "1 press never came, the first line 6",
             "unread": "1 press not read, or read on another screen, the first line 6",
             "fault": "the run did not last to its time limit: signal 11",
             "ends": "the run ended on another screen than 0x6: ",
             "black": "1 press left a black picture, the first line 6", "silent": "the run left no report",
             "row": "1 press on another row, or in a list of another length, the first line 6 (main menu [0x6 1/5]: the "
                    "menu still answers): the script names row 1 of 5, the game had row 2 of 5",
             "rows": "1 press on another row, or in a list of another length, the first line 6 (main menu [0x6 1/5]: the "
                     "menu still answers): the script names row 1 of 5, the game had row 1 of 4"}
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tags = ["menus-" + m for m in sorted(modes)]
        first = menus.INPUT_STATES
        build_game(d, WHOLE_GAME_C, tags, [(name, first + menus.READ_BUTTONS[b]) for name, b in (
            ("START", "start-button"), ("A", "a-button"), ("B", "b-button"), ("UP", "dpad-up"))])
        fake, mout = os.path.join(d, "whole_play.py"), os.path.join(d, "menus")
        with open(fake, "w") as f:
            f.write(WHOLE_PLAY)
        paths = []
        # (sorted, so 'broken' plays before 'good' on its tag)
        for mode, tag in sorted(list(zip(sorted(modes), tags)) + [("broken", "menus-good")]):
            paths.append(os.path.join(d, mode + ".txt"))
            with open(paths[-1], "w") as f:
                f.write(WHOLE_SCRIPT % tag)
        os.makedirs(mout)
        old = {"name": "silent", "settings": {}, "presses": [], "screens": [], "stop": menus.STILL_GOING}
        for name, text in (("silent.json", json.dumps(old)), ("half.json", json.dumps(old)[:40]),
                           ("summary.json", json.dumps([old])[:50])):
            with open(os.path.join(mout, name), "w") as f:
                f.write(text)

        def run(which, *extra):
            return subprocess.run([sys.executable, os.path.join(HERE, "run.py")] + which + [
                "--play", fake, "--out", os.path.join(d, "play"), "--menus-out", mout, "--port-out",
                os.path.join(d, "port")] + list(extra), cwd=ROOT, capture_output=True, text=True, timeout=60,
                env=dict(os.environ, MENUS_TEST_PORT=os.path.join(d, "port")))
        p = run(paths, "--parallel")
        assert p.returncode == 1, "a pass with wrong paths ended with status %d: %s" % (
            p.returncode, p.stdout[-3000:] + p.stderr)
        assert "this time 1 of 10 paths went as their scripts are written" in p.stdout, p.stdout[-3000:]
        assert "broken.txt: the runner failed" in p.stdout, p.stdout[-3000:]
        for mode, words in modes.items():
            with open(os.path.join(mout, mode + ".json")) as f:
                data = json.load(f)
            if words is None:
                assert data["wrong"] == [], (mode, data["wrong"], data["reads"])
            else:
                assert len(data["wrong"]) == 1 or mode == "silent", (mode, data["wrong"])
                assert any(w.startswith(words) for w in data["wrong"]), (mode, data["wrong"])
        with open(os.path.join(mout, "summary.txt")) as f:
            summary = f.read()
        assert "good: 4 of 4 presses" in summary and "missed: 3 of 4 presses" in summary, summary
        assert "1 of 9 paths went as their scripts are written" in summary, summary
        assert "rows: 4 of 4 presses on the screen named, 2 of 3 on the row named;" in summary, summary
        assert not [n for n in os.listdir(mout) if ".part-" in n], os.listdir(mout)
        p = run([os.path.join(d, "good.txt")])
        assert p.returncode == 0, "a good path ended with status %d: %s" % (p.returncode, p.stdout + p.stderr)


# a stand-in game that follows its script file as the runtime does (the times
# in seconds, "+0" lines added while it runs, a tap down until one read) and
# stands still for STALL seconds after the title's start and for a second
# after each other press: what is pressed for less than that is never read
READY_GAME_C = WHOLE_GAME_C.split("static void press(")[0] + textwrap.dedent("""\
    #include <stdio.h>
    #include <time.h>
    static struct { double at, until; int place, tap, line; const char *name; } presses[64];
    static double now(void)
    {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return t.tv_sec + t.tv_nsec / 1e9;
    }
    int main(void)
    {
        static const struct { const char *name; int place; } buttons[] = {
            {"start-button", START}, {"a-button", A}, {"b-button", B}, {"dpad-up", UP}};
        FILE *script = fopen(getenv("MENUS_TEST_SCRIPT"), "r"), *log = fopen(getenv("MENUS_TEST_LOG"), "w");
        double start = now(), still = 0;
        int n = 0, line = 0, screen = 9, row = 1, i, j;
        char text[256], button[32], action[32];
        menu(9, 1, 1);
        for (;;) {
            double at, hold;
            clearerr(script);
            while (fgets(text, sizeof(text), script)) {
                line++;
                hold = 0.5;
                if (text[0] == '#' || sscanf(text, "%lf %31s %31s %lf", &at, action, button, &hold) < 3)
                    continue;
                for (i = 0; i < 4; i++)
                    if (!strcmp(button, buttons[i].name)) {
                        presses[n].at = text[0] == '+' ? now() - start : at;
                        presses[n].until = presses[n].at + hold;
                        presses[n].place = buttons[i].place;
                        presses[n].name = buttons[i].name;
                        presses[n].line = line;
                        presses[n++].tap = !strcmp(action, "tap");
                    }
            }
            usleep(10000);
            if (now() < still)
                continue;
            for (j = 0; j < n; j++) {
                double t = now() - start;
                if (!presses[j].place || t < presses[j].at)
                    continue;
                if (presses[j].tap || t < presses[j].until) {
                    fprintf(log, "%d %.2f %s\\n", presses[j].line, t, presses[j].name);
                    fflush(log);
                    g_input_globals[presses[j].place] = 1;
                    usleep(150000);
                    g_input_globals[presses[j].place] = 0;
                    usleep(50000);
                    still = now() + (screen == 9 ? 2.5 : 1.0);
                    if (screen == 9 && presses[j].place == START)
                        screen = 6, row = 1;
                    else if (screen == 6 && presses[j].place == UP)
                        row = row == 1 ? 5 : row - 1;
                    else if (screen == 6 && presses[j].place == A)
                        screen = 0x13;
                    else if (screen == 0x13 && presses[j].place == B)
                        screen = 6;
                }
                presses[j].place = 0;
                break;
            }
            /* the new screen shows when the game goes on */
            while (now() < still)
                usleep(10000);
            menu(screen, screen == 6 ? 5 : screen == 9 ? 1 : 3, screen == 6 ? row : 1);
        }
    }
""")

# a stand-in for port/play/run.py and link.py that starts READY_GAME_C on the
# script it is given and reports what the game read, and how the run ended
READY_PLAY = textwrap.dedent("""\
    import argparse, json, os, signal, subprocess, sys
    ap = argparse.ArgumentParser()
    for o in ("--name", "--tag", "--out", "--script", "--seconds"):
        ap.add_argument(o)
    a, _ = ap.parse_known_args()
    d = os.path.join(a.out, a.name)
    os.makedirs(d, exist_ok=True)
    log = os.path.join(d, "log")
    env = dict(os.environ, MENUS_TEST_SCRIPT=a.script, MENUS_TEST_LOG=log)
    p = subprocess.Popen([os.path.join(os.environ["MENUS_TEST_PORT"], a.tag, "image-run.elf")], env=env)
    try:
        status = p.wait(min(float(a.seconds), 40))
    except subprocess.TimeoutExpired:
        status = None
        p.kill()
    pad = []
    for row in open(log):
        line, at, button = row.split()
        pad.append({"line": int(line), "run second": float(at), "what": button + " tap", "note": ""})
    last = pad[-1]["run second"] if pad else 0.0
    stop = {"time limit": True} if status is None else {"ended": {
        "kind": "interrupt" if status == -signal.SIGTERM else "signal", "words": "status %s" % status}}
    rep = {"settings": {}, "frames": [{"number": i + 1, "second": q["run second"] + 0.1, "lit": 99, "pixels": 100,
           "colours": 9, "crc": "0"} for i, q in enumerate(pad)], "summary": {"gamepad": pad, "stop": stop,
           "reached": {"frames": 10, "frames_last_changed": last, "seconds": last + 3.0}}}
    with open(os.path.join(d, "report.json"), "w") as f:
        json.dump(rep, f)
""")

READY_SCRIPT = textwrap.dedent("""\
    # a test path to the settings and back
    # menus: --seconds 14
    2     press start-button 0.5  # title screen [0x9]: start
    3     tap dpad-up             # main menu [0x6 1/5]: up to the last entry
    3.5   press a-button 0.3      # main menu [0x6 5/5]: A on the settings
    4     press b-button 0.3      # settings [0x13 1/3]: B goes back
    4.5   tap dpad-up             # main menu [0x6 5/5]: the menu still answers
""")


@check
def ready_plays_a_path_on_a_game_that_stands_still():
    """A stand-in game that stands still for seconds after every press: its
    script's presses come too early and the path is called wrong; with
    --ready the same script goes as written, the run ends by itself a while
    after the last step, long before its time limit, and the table says what
    waited. --ready on two copies of one game without --parallel, and a wait
    out of its range, are refused."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        first = menus.INPUT_STATES
        build_game(d, READY_GAME_C, ("menus",), [(name, first + menus.READ_BUTTONS[b]) for name, b in (
            ("START", "start-button"), ("A", "a-button"), ("B", "b-button"), ("UP", "dpad-up"))])
        fake, path, timed, mout = (os.path.join(d, n) for n in ("ready_play.py", "still.txt", "timed.txt", "menus"))
        for name, text in ((fake, READY_PLAY), (path, READY_SCRIPT), (timed, READY_SCRIPT)):
            with open(name, "w") as f:
                f.write(text)

        def run(*extra):
            return subprocess.run([sys.executable, os.path.join(HERE, "run.py")] + list(extra) + [
                "--play", fake, "--out", os.path.join(d, "play"), "--menus-out", mout, "--port-out",
                os.path.join(d, "port")], cwd=ROOT, capture_output=True, text=True, timeout=100,
                env=dict(os.environ, MENUS_TEST_PORT=os.path.join(d, "port")))

        # (side by side: most of each run is waiting)
        with multiprocessing.pool.ThreadPool(4) as pool:
            late, p, short, long, pair = pool.starmap(run, [
                (timed,), (path, "--ready", "15"), (path, "--ready", "2"), (path, "--ready", "900"),
                ("game-link-host", "game-link-guest", "--ready", "30")])
        assert late.returncode == 1 and "not read" in late.stdout, late.stdout[-3000:] + late.stderr
        assert p.returncode == 0, p.stdout[-4000:] + p.stderr
        for refused in (short, long):
            assert refused.returncode == 1 and "--ready takes" in refused.stdout, refused.stdout
        assert pair.returncode == 1 and "with --parallel" in pair.stdout, pair.stdout
        with open(os.path.join(mout, "still.json")) as f:
            data = json.load(f)
        assert data["wrong"] == [] and data["ended"]["whole"] and len(data["presses"]) == 5, data["wrong"]
        assert [r["line"] for r in data["presses"]] == [3, 4, 5, 6, 7], data["presses"]
        assert data["stop"].startswith(menus.STILL_ENDED) and "after the last step" in data["stop"], data["stop"]
        assert [r["row"] for r in data["presses"]] == [[1, 1], [1, 5], [5, 5], [1, 3], [5, 5]], data["presses"]
        with open(os.path.join(mout, "still.txt")) as f:
            table = f.read()
        assert "steps made by the runner, each once its screen and row were up (--ready): 5, of which " in table, table
        # the table written again from the kept run says the same
        p = run(path, "--table-only")
        with open(os.path.join(mout, "still.txt")) as f:
            assert f.read().split("\n", 3)[3] == table.split("\n", 3)[3], "--table-only wrote another table"


# ---------------------------------------------------------------- the Windows program

# READY_GAME_C as the Windows program is seen from outside: it takes its script
# from the port's setting, spelled for Wine's Z: drive, maps the image it is
# given at a place of its own (the harness finds the process by it), says what
# the start-up and the runtime say, and ends through its own handler at an
# interrupt
WINDOWS_GAME_C = READY_GAME_C.replace("int main(void)", "static int play(void)").replace(
    'fopen(getenv("MENUS_TEST_SCRIPT"), "r")', 'fopen(getenv("HALO2_PORT_GAMEPAD_SCRIPT") + 2, "r")').replace(
    '*log = fopen(getenv("MENUS_TEST_LOG"), "w")', '*log = stderr').replace(
    'fprintf(log, "%d %.2f %s\\n", presses[j].line, t, presses[j].name);',
    'fprintf(log, "port runtime: gamepad script: %.2f s (line %d): %s tap (down for one read of the game)\\n", t, '
    'presses[j].line, presses[j].name);') + textwrap.dedent("""\
    #include <fcntl.h>
    #include <signal.h>
    #include <sys/mman.h>
    static void interrupted(int signal)
    {
        static const char said[] = "port windows: Ctrl+C; the program ends through exit\\n";
        write(2, said, sizeof(said) - 1);
        _exit(58);
    }
    int main(int argc, char **argv)
    {
        int image = open(argv[1], O_RDONLY);
        if (argc < 2 || strncmp(getenv("HALO2_PORT_GAMEPAD_SCRIPT"), "Z:/", 3) || getenv("DISPLAY")
            || mmap((void *)WHERE, 4096, PROT_READ, MAP_PRIVATE | MAP_FIXED, image, 0) != (void *)WHERE)
            return 9;
        signal(SIGINT, interrupted);
        usleep(700000);
        fprintf(stderr, "port windows: start-up done; calling main\\n");
        return play();
    }
""")
WINDOWS_GAME_AT = 0x1000000
# a stand-in for the wine command: a prefix made, a version, and the image
# "run" by starting the stand-in game on it
WINE_SH = textwrap.dedent("""\
    #!/bin/sh
    case "$1" in
    --version) echo wine-0.0; exit 0;;
    cmd) mkdir -p "$WINEPREFIX/drive_c"; : > "$WINEPREFIX/system.reg"; exit 0;;
    esac
    exec "$MENUS_TEST_GAME" "$1"
""")


@check
def a_path_plays_on_the_windows_program():
    """run.py --windows on port/winplay's own harness, with stand-ins for Wine and
    for the program: the game is found in the run by its image, its screens
    and reads are read at the map's addresses, the steps are made as on
    Linux, the program is asked to end by an interrupt it handles, and the
    table says the path went as written; a program that dies half way is
    called wrong with its end in words. --windows without --ready, and the
    options that are port/play's, are refused."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d, tempfile.TemporaryDirectory() as outside:
        first = menus.INPUT_STATES
        defines = [(name, first + menus.READ_BUTTONS[b]) for name, b in (
            ("START", "start-button"), ("A", "a-button"), ("B", "b-button"), ("UP", "dpad-up"))]
        game = build_game(d, WINDOWS_GAME_C, ("menus",), defines + [("WHERE", WINDOWS_GAME_AT)])
        image, map_file, note = winplay_image.image_files(os.path.join(d, "port"), windows.TAG, windows.LIBRARY)
        os.makedirs(os.path.dirname(image))
        head = bytearray(4096)
        head[:2], head[0x3c:0x40], head[0x80:0x84] = b"MZ", (0x80).to_bytes(4, "little"), b"PE\0\0"
        head[0x84:0xbc] = bytes(range(1, 57))
        with open(image, "wb") as f:
            f.write(head)
        with open(map_file, "w") as f:
            for name in (menus.MANAGER, menus.INPUT):
                at = menus.symbol_address(game, name) - WINDOWS_GAME_AT + winplay_image.IMAGE_BASE
                f.write(" 0003:00000000       ?%s@@3PADA  %08x     x.obj\n" % (name, at))
        args = argparse.Namespace(port_opt=winplay_image.DEFAULT_PORT_OPT, stand_in=[], define=[], link_arg=[])
        with open(note, "w") as f:
            json.dump(winplay_image.build_settings(args), f)
        path, mout, tools = os.path.join(d, "still.txt"), os.path.join(d, "menus"), os.path.join(d, "bin")
        with open(path, "w") as f:
            f.write(READY_SCRIPT)
        os.makedirs(tools)
        for name, text in (("wine", WINE_SH), ("dies", "#!/bin/sh\n(sleep 4; kill -9 $$) &\nexec '%s' \"$1\"\n" % game)):
            with open(os.path.join(tools, name), "w") as f:
                f.write(text)
            os.chmod(os.path.join(tools, name), 0o755)

        def run(name, which, *extra):
            env = dict(os.environ, MENUS_TEST_GAME=which, HALO2_PORT_WINPLAY_PREFIX=os.path.join(outside, name),
                       PATH=tools + os.pathsep + os.environ["PATH"], DISPLAY=":77")
            return subprocess.run([sys.executable, os.path.join(HERE, "run.py"), path, "--windows"] + list(extra) + [
                "--menus-out", os.path.join(mout, name), "--port-out", os.path.join(d, "port"), "--winplay-out",
                os.path.join(d, "winplay-" + name)], cwd=ROOT, capture_output=True, text=True, timeout=100, env=env)
        with multiprocessing.pool.ThreadPool(4) as pool:
            good, dead, early, gate = pool.starmap(run, [
                ("good", game, "--ready", "15"), ("dead", os.path.join(tools, "dies"), "--ready", "15"),
                ("early", game), ("gate", game, "--ready", "15", "--no-gate")])
        assert good.returncode == 0, good.stdout[-4000:] + good.stderr[-3000:]
        with open(os.path.join(mout, "good", "still.json")) as f:
            data = json.load(f)
        assert data["wrong"] == [] and data["settings"]["windows"] and data["ended"]["whole"], data["wrong"]
        assert data["stop"].startswith(menus.STILL_ENDED), data["stop"]
        assert [r["line"] for r in data["presses"]] == [3, 4, 5, 6, 7], data["presses"]
        assert [r["row"] for r in data["presses"]] == [[1, 1], [1, 5], [5, 5], [1, 3], [5, 5]], data["presses"]
        assert dead.returncode == 1 and "the program ended by itself with status -9 (signal 9)" in dead.stdout, \
            dead.stdout[-3000:] + dead.stderr[-2000:]
        assert early.returncode == 1 and "--windows needs --ready" in early.stdout, early.stdout
        assert gate.returncode == 1 and "takes no --no-gate" in gate.stdout, gate.stdout


@check
def the_windows_commands():
    """The harness's command for a path on the native network that starts a
    game: port/play's settings for the loopback copies, the native link and
    its own tag, the kept cache's drives spelled for the Windows program,
    the settings a Linux run gets, and no title delay; a path with none of
    these has the other tag, none of those settings, and no network."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--windows", "--dry-run", "--ready", "90",
                            "--draw-frames", "1s", "--pace", "0.2", "--caches", "c1,c2", "--menus-out", d,
                            "game-link-guest", "settings"], cwd=ROOT, capture_output=True, text=True)
    assert p.returncode == 0, p.stdout + p.stderr
    link, plain = [line.split() for line in p.stdout.strip().splitlines()]
    cache = os.path.join(menus.PLAY_OUT, "cache", "c1")
    for word in ("--script-delay", "--tag", "--env=PORT_ONLINE_PORT_BASE=51600", "--link-arg=--online-native",
                 "--env=PORT_ONLINE_LINK_BASES=51500", "--env=HALO2_PORT_DRIVE_Z=Z:%s/z" % cache,
                 "--env=HALO2_PORT_DRIVE_N=Z:%s/n" % cache, "--env=HALO2_PORT_KEEP_COPIES=1", "--env=HALO2_PORT_DRAW_FRAMES=1s", "--env=" + menus.FOLLOW_ENV):
        assert word in link, (word, link)
    assert link[1] == windows.WINPLAY_RUN and link[link.index("--script-delay") + 1] == "0", link
    assert link[link.index("--tag") + 1] == windows.TAG_NATIVE and plain[plain.index("--tag") + 1] == windows.TAG
    # alone it is off the network, as port/link.py keeps a Linux run with no window; a path's own word on it stays
    assert [w for w in plain if "ONLINE" in w] == ["--env=PORT_ONLINE_ADDRESS=off"], plain
    assert not [w for w in link if w.endswith("=off")], link
    assert not [w for w in plain if "DRIVE_Z" in w or "KEEP" in w or "native" in w], plain
    alone = dict(tag="t", seconds=9.0, every=1, bases=[])
    given = windows.play_command(None, "p", "n", alone, ["PORT_ONLINE_ADDRESS=192.0.2.1"])
    assert [w for w in given if "ONLINE" in w] == ["--env=PORT_ONLINE_ADDRESS=192.0.2.1"], given
    with open(os.path.join(ROOT, "port", "linker", "run_settings.py")) as f:
        rule = f.read()
    for name, value in (("ONLINE_SETTINGS", windows.NETWORK_SETTINGS), ("ONLINE_ADDRESS_SETTING", windows.NETWORK_OFF[:-4])):
        assert re.search(r'^(\w+, )?%s\b.* = .*"%s"' % (name, value), rule, re.M), (name, value)
    # the words of each end a Windows run can have
    for stop, words in (({"kind": "crash", "what": "a bad memory access", "at": {"text": "f (x.cpp)"}, "stack": [
            {"text": "g"}]}, "a bad memory access at f (x.cpp) (chain: g)"),
            ({"kind": "exit", "status": 0}, "the program ended by itself with status 0"),
            ({"kind": "missing", "missing": "n", "group": "x", "called from": {"text": "f"}},
             "a missing function, n (x), called from f")):
        assert windows.stop_text(stop) == words, windows.stop_text(stop)


# ---------------------------------------------------------------- the pictures

def draw_picture(path, lines, shift=0, width=160, height=120):
    """A 32-bit picture as the graphics device writes one (its rows bottom
    up): a backdrop that slopes, moved by SHIFT, and at each (row, column,
    marks) of LINES a line of writing, a bright stroke for each '#'."""
    rows = [bytearray((40 + (x + shift) % 64 // 2,) * 3 + (0,)) for y in range(height) for x in range(width)]
    for y, x, marks in lines:
        for i, c in enumerate(marks):
            if c == "#":
                for down in range(6):
                    rows[(y + down) * width + x + i] = bytearray((230, 220, 210, 0))
    data = b"".join(b"".join(bytes(p) for p in rows[y * width:(y + 1) * width]) for y in reversed(range(height)))
    with open(path, "wb") as f:
        f.write(b"BM" + struct.pack("<IIIIiiHHIIiiII", 54 + len(data), 0, 54, 40, width, height, 1, 32, 0, len(data),
                                    0, 0, 0, 0) + data)


@check
def two_presses_of_a_button_close_together_keep_their_own_reads():
    """At a short pace two moves of one d-pad button are 0.7 s apart, and on a
    busy machine the game reads the first 0.3 s after it came: each press has
    its own read all the same, and one whose read was missed has none."""
    pad = [{"line": n, "run second": at, "what": "dpad-down tap", "pad": 1} for n, at in (
        (1, 142.0), (2, 142.7), (3, 143.4))]
    reads = [{"button": "dpad-down", "gamepad": 1, "second": at, "most": 1} for at in (141.98, 143.0, 143.47)]
    assert menus.claim_reads(pad, reads) == reads
    assert menus.claim_reads(pad, reads[:1] + reads[2:]) == [reads[0], None, reads[2]]
    # (with room between them, a read may still seem to come half a second before its press)
    pad = [dict(p, **{"run second": at}) for p, at in zip(pad, (142.4, 146.4, 150.4))]
    reads = [dict(r, second=at) for r, at in zip(reads, (142.0, 146.0, 150.0))]
    assert menus.claim_reads(pad, reads) == reads


@check
def a_press_has_the_runtimes_own_time():
    """A harness notes a press a tenth to four tenths of a second late. A tap
    the runner's poll did not see counted (known by the runtime's release
    alone) is held to the row from before it all the same, since the steps the
    runner made itself say how the runtime's seconds and its own go together;
    with fewer than three of them the times stay as they are. The game's reads,
    all of them late on a slow machine, do not move a press."""
    def report():
        pad = []
        for line, at, late, what in ((1, 10.0, 0.1, "dpad-down"), (2, 12.0, 0.3, "dpad-down"),
                                     (3, 14.0, 0.2, "dpad-up"), (4, 16.0, 0.35, "dpad-down")):
            pad.append({"line": line, "script second": at, "run second": at + late, "note": "",
                        "what": what + " tap (down for one read of the game)"})
            pad.append({"line": line, "script second": at + 0.02, "run second": at + late + 0.1, "note": "",
                        "what": what + " up (read by the game)"})
        return {"summary": {"reached": {"seconds": 30.0}, "gamepad": pad}}
    steps = [{"line": n, "note": "main menu [0x6 %d/5]: a move" % row, "action": "tap", "words": ["dpad-down"], "pad": 1}
             for n, row in ((1, 1), (2, 2), (3, 3), (4, 2))]
    reads = [{"button": b, "gamepad": 0, "second": at, "before": at - 0.01, "most": 1, "top": 6, "up": at + 0.03}
             for b, at in (("dpad-down", 10.03), ("dpad-down", 12.04), ("dpad-up", 14.02))]
    focus = [[5.0, "5.4", 6, 1, 5], [10.05, "5.4", 6, 2, 5], [12.06, "5.4", 6, 3, 5], [14.04, "5.4", 6, 2, 5],
             [16.08, "5.4", 6, 3, 5]]
    # (the runtime's seconds are 0.2 behind the runner's here, and it has a step up to 0.05 after it is made)
    made = {1: 10.17, 2: 12.15, 3: 14.2, 4: 16.18}
    for r in reads:
        r["second"], r["before"], r["up"] = (r[k] + 0.6 for k in ("second", "before", "up"))
    for f, late in zip(focus[1:], (0.6, 0.6, 0.6, 0.2)):     # (the fourth's move comes before the harness notes its tap)
        f[0] += late
    for seen in (3, 2):
        got = report()
        rows = menus.press_rows(got, [(0.0, {"5.4": 6}, {})], {}, steps, reads[:seen], known=True, focus=focus)
        assert rows[3]["read"]["by"] == "runtime" and rows[3]["row as expected"] == "no", rows[3]
        assert menus.own_times(got, rows, dict(list(made.items())[:seen])) is (seen == 3), seen
        rows = menus.press_rows(got, [(0.0, {"5.4": 6}, {})], {}, steps, reads[:seen], known=True, focus=focus)
        verdicts = [r["row as expected"] for r in rows]
        assert verdicts == ["yes"] * 4 if seen == 3 else verdicts[3] == "no", [(r["row"], r["run second"]) for r in rows]


@check
def a_tap_the_poll_missed_is_held_to_the_row_before_it():
    """A tap known by the runtime's release alone, whose move the runner's
    poll read at the moment it noted the tap: the tap is held to the row
    from before it, not to the one it led to."""
    pad = [{"line": 1, "run second": 65.9, "note": "", "what": "dpad-down tap (down for one read of the game)"},
           {"line": 1, "run second": 65.9, "note": "", "what": "dpad-down up (read by the game)"}]
    report = {"summary": {"reached": {"seconds": 90.0}, "gamepad": pad}}
    focus = [[60.0, "5.4", 0x2F, 3, 7], [63.68, "5.4", 0x2F, 4, 7], [65.9, "5.4", 0x2F, 5, 7]]
    for row, expected in ((4, "yes"), (5, "no")):
        steps = [{"line": 1, "note": "settings [0x2f %d/7]: a move" % row, "action": "tap", "words": ["dpad-down"],
                  "pad": 1}]
        rows = menus.press_rows(report, [(0.0, {"5.4": 0x2F}, {})], {}, steps, [], known=True, focus=focus)
        assert rows[0]["read"]["by"] == "runtime" and rows[0]["row as expected"] == expected, rows[0]
    # its second is known less well than the runner's own, at which it made
    # the tap: a row that moves between the two moved by it, but not one that
    # moved well before the tap came, on a game that stood still meanwhile
    steps = [{"line": 1, "note": "settings [0x2f 4/7]: a move", "action": "tap", "words": ["dpad-down"], "pad": 1}]
    for moved, made, expected in ((65.88, 65.83, "yes"), (65.88, None, "no"), (65.5, 65.45, "yes"), (65.3, 60.0, "no")):
        focus[-1][0] = moved
        rows = menus.press_rows(report, [(0.0, {"5.4": 0x2F}, {})], {}, steps, [], known=True, focus=focus,
                                made=None if made is None else {1: made})
        assert rows[0]["row as expected"] == expected, (moved, made, rows[0])


@check
def pictures_of_the_same_screen_are_compared_by_their_writing():
    """Two pictures of a screen whose backdrop has moved are the same; one
    with a row of its writing gone, or cut off, is different, and so is one
    whose row has moved, each on the side it should be; a screen only one run
    has is named; and the pairs go side by side on the sheets."""
    text = [(10, 20, "#      " * 8), (30, 20, "#       " * 9), (90, 60, "#        " * 7)]
    # (thin dashes that run across the backdrop are no writing)
    dark, dashes = [0] * 160, [200 * (x // 4 % 3 == 0) for x in range(160)]
    marks = pictures.writing([dark] * 5 + [dashes] * 2 + [dark] * 5 + [[200 * (x % 9 == 4) for x in range(160)]] * 7)
    assert not any(marks[:12]) and all(marks[12:]), marks
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        a, b, sheets = (os.path.join(d, n) for n in ("a", "b", "sheets"))
        os.makedirs(a)
        os.makedirs(b)
        for name, lines in (("p-one-010-0x6", text), ("p-one-012-0x13", text[:2]), ("p-one-014-0xe", text),
                            ("p-one-016-0xd", text), ("p-one-018-0x9", text)):
            draw_picture(os.path.join(a, name + ".bmp"), lines)
        for name, lines in (("p-one-010-0x6", text), ("p-one-012-0x13", text), ("p-one-014-0xe", text[:2]),
                            ("p-one-016-0xd", text[:1] + [(38, 20, text[1][2])] + text[2:]), ("p-one-020-0x7", text)):
            draw_picture(os.path.join(b, name + ".bmp"), lines, shift=9)
        p = subprocess.run([sys.executable, os.path.join(HERE, "pictures.py"), a, b, "--sheets", sheets], cwd=ROOT,
                           capture_output=True, text=True, timeout=60)
        assert p.returncode == 1, p.stdout + p.stderr
        rows = dict((line.split()[0], line) for line in p.stdout.splitlines() if line.startswith("0x"))
        got = dict((k, (float(v.split()[3]), float(v.split()[4]), v.endswith("DIFFERENT"))) for k, v in rows.items())
        assert got["0x6"] == (0.0, 0.0, False), got
        assert got["0x13"][0] == 0 and got["0x13"][1] == 1 and got["0x13"][2], got
        assert got["0xe"][0] == 1 and got["0xe"][1] == 0 and got["0xe"][2], got
        assert got["0xd"][0] > 0.5 and got["0xd"][1] > 0.5 and got["0xd"][2], got
        assert "only the first run has a picture of: 0x9" in p.stdout, p.stdout
        assert "only the second run has a picture of: 0x7" in p.stdout, p.stdout
        assert "4 screens compared, 4 pairs of pictures, 3 of them different" in p.stdout, p.stdout
        assert "different in every pair: 0xd (1 of 1), 0xe (1 of 1), 0x13 (1 of 1)" in p.stdout, p.stdout
        assert os.listdir(sheets) == ["sheet-001.png"], os.listdir(sheets)
        # no more than three pairs a screen, from different paths first
        for path in ("q", "r", "s"):
            for folder in (a, b):
                for line in (1, 2):
                    shutil.copy(os.path.join(a, "p-one-010-0x6.bmp"), os.path.join(folder, "%s-%03d-0x6.bmp" % (path,
                                                                                                             line)))
        chosen = pictures.pairs_by_screen(a, b)[0]
        assert [name for name, _, _ in chosen[6]] == ["p-one line 10", "q line 1", "r line 1"], chosen[6]


@check
def a_press_waits_for_its_screens_picture():
    """With --pictures a step waits until a picture drawn READY_STILL after
    its screen came is there and the harness has had time to keep it, and
    without it the step comes as before; and the picture kept for a press is
    the newest between the press before and its own read, under the path's
    name, the line and the screen it was read on; none is kept for a press
    with no such picture."""
    made = {}
    for wants in (False, True):
        lines = []
        steps = [{"line": n, "level": False, "press": True, "pad": 0, "button": "a-button", "screen": 6, "row": None,
                  "text": "+0 tap a-button"} for n in (1, 2)]
        clock = menus.ReadyClock(1)
        clock.begin("x", 0.0)
        driver = menus.StepDriver("x", steps, {1: 0.0, 2: 0.0}, clock, 0, lines.append, 60.0, "any", wants)
        for i in range(1, 2001):                # the screen is up from 1 s on; a picture is drawn each second
            now = i / 100.0
            driver.see(now, 6 if now >= 1 else 9, None, i)
            driver.poll(now, now, (int(now) * 60, False))
        made[wants] = [round(at, 1) for _, at, _ in driver.made]
    # (the first picture seen 1.2 s after the screen came is the one at 3 s; the next was drawn later for certain)
    first = 4 + menus.READY_KEPT
    assert made[False][0] < 7.5 and len(made[True]) == 2, made
    assert made[True][0] >= first and made[True][1] - made[True][0] >= menus.READY_STILL + menus.READY_KEPT, made
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        os.makedirs(os.path.join(d, "run", "frames"))
        frames = [{"number": n, "second": s} for n, s in ((10, 1.0), (20, 4.0), (30, 5.5), (40, 6.2), (50, 9.0))]
        for f in frames:
            with open(os.path.join(d, "run", "frames", "frame-%06d.bmp" % f["number"]), "w") as out:
                out.write(str(f["number"]))
        with open(os.path.join(d, "run", "report.json"), "w") as f:
            json.dump({"frames": frames}, f)
        data = {"name": "p", "presses": [
            {"line": 7, "read": {"second": 5.0, "on": 9}}, {"line": 8, "read": {"second": 7.0, "on": 6}},
            {"line": 9, "read": {"second": 7.5, "on": 7}}, {"line": 10, "read": None}]}
        kept = os.path.join(d, "kept")
        assert menus.keep_pictures(data, os.path.join(d, "run"), kept) == 2
        got = {}
        for name in os.listdir(kept):
            with open(os.path.join(kept, name)) as f:
                got[name] = f.read()
        assert got == {"p-007-0x9.bmp": "20", "p-008-0x6.bmp": "40"}, got


@check
def a_campaigns_pause_takes_presses_by_the_seconds():
    """On the campaign's pause screen and what it opens the game's ticks stand still: a press there waits some seconds
    after the one before, not as long as on a screen whose ticks should go on."""
    for screen, most in ((0x12, menus.READY_PAUSED + 1), (0x6, menus.READY_BLIND + 1)):
        steps = [{"line": n, "level": False, "press": True, "pad": 0, "button": "dpad-down", "screen": at, "row": None,
                  "text": "+0 tap dpad-down"} for n, at in ((1, screen), (2, screen), (3, 0x7), (4, 0x7))]
        clock = menus.ReadyClock(1)
        clock.begin("x", 0.0)
        driver = menus.StepDriver("x", steps, dict((n, 0.0) for n in (1, 2, 3, 4)), clock, 0, [].append, 60.0, "any")
        for i in range(1, 16000):
            now = i / 100.0
            driver.see(now, screen if len(driver.made) < 2 else 0x7, None, min(i, 5))
            driver.poll(now, now, None)
        made = [at for _, at, _ in driver.made]
        assert len(made) == 4 and not driver.failed, (screen, made, driver.failed)
        waits = [b - a for a, b in zip(made, made[1:])]
        assert all(most - 1.5 <= wait <= most + 1 for wait in waits), (screen, made)


@check
def a_film_holds_the_path_and_is_ended_where_the_game_lets_it():
    """No step is made while a film plays in front of the screens, its time
    counts for no wait, and the runner taps a button only for one the game
    ends by a button."""
    mem, base = FakeMemory(0x100), 0x40
    for begun, movie, flags, over, wanted in ((0, 0x5000, 0x1c6, 1, None), (1, 0, 0x1c6, 1, None),
                                              (1, 0x5000, 0x1c6, 1, "may end"), (1, 0x5000, 0x1c6, 0, "goes on"),
                                              (1, 0x5000, 0xc6, 0, "may end"), (1, 0x5000, 0xc4, 1, "goes on")):
        mem.data[base:base + 0x10] = struct.pack("<BBBBIII", begun, 0, 0, over, 0, flags, movie)
        found = showing.read_film(mem, base)
        assert found == wanted, (begun, movie, flags, over, found)
    assert showing.read_film(mem, None) is None
    for kind, length in (("may end", 60.0), ("goes on", 200.0)):
        steps = [{"line": n, "level": False, "press": True, "pad": 0, "button": "a-button", "screen": at, "row": None,
                  "text": "+0 tap a-button"} for n, at in ((1, 0x9), (2, 0x6))]
        clock, lines = menus.ReadyClock(1), []
        clock.begin("x", 0.0)
        driver = menus.StepDriver("x", steps, {1: 0.0, 2: 10.0}, clock, 0, lines.append, 60.0, "any")
        ends = None
        for i in range(1, 30000):
            now = i / 100.0
            begun = driver.made and now >= driver.made[0][1] + 1.0
            if begun and ends is None:
                ends = now + length
            if kind == "may end" and "+0 tap x-button\n" in lines:
                ends = min(ends, now)
            driver.film = kind if begun and now < ends else None
            driver.see(now, 0x6 if ends is not None and now >= ends else 0x9, None, i)
            driver.poll(now, now, None)
        taps = lines.count("+0 tap x-button\n")
        assert len(driver.made) == 2 and not driver.failed, (kind, driver.made, driver.failed)
        played = driver.films.played
        assert taps == (1 if kind == "may end" else 0) and len(played) == 1, (kind, taps, played)
        begin, end = played[0]
        assert abs(end - begin - (length if kind == "goes on" else 0.0)) < 0.1, played
        assert ends < driver.made[1][1] <= ends + 12.0, (kind, ends, driver.made)
        words = menus.ready_words({"made": driver.made, "failed": [], "most": 60.0, "films": played})
        assert "from %.1f s to %.1f s" % (begin, end) in words, words


@check
def a_step_is_given_up_though_films_come_in_between():
    """A step whose screen never comes is made without it after its time, also where the game plays a film whenever
    nobody has pressed for a while."""
    steps = [{"line": 1, "level": False, "press": True, "pad": 0, "button": "a-button", "screen": 0x6, "row": None,
              "text": "+0 tap a-button"}]
    clock, lines = menus.ReadyClock(1), []
    clock.begin("x", 0.0)
    driver = menus.StepDriver("x", steps, {1: 0.0}, clock, 0, lines.append, 90.0, "any")
    for i in range(1, 60000):
        now = i / 100.0
        driver.film = "may end" if now % 30 > 25 else None
        driver.see(now, 0x9, None, i)
        driver.poll(now, now, None)
        if driver.made:
            break
    assert driver.failed == [1] and 104 < now < 107 and len(driver.films.played) == 3, (driver.failed, now, driver.films.played)


@check
def another_runner_can_leave_the_films_to_films_py():
    """films.py's pass_films, which any runner of the game may call: it taps
    a film that may end, again while the game has not taken the tap, waits
    for one that goes on and for the title, and gives up in the end. And
    films.py stands alone: it takes in no other file of this folder."""
    base = 0x40
    for plan, taps, took in (
            # (seconds from, to when nobody taps, the flags, how many taps the game lets go by)
            ([(1.0, 60.0, 0x1c6, 0)], 1, 2.0), ([(1.0, 60.0, 0x1c6, 1)], 2, 4.0), ([(1.0, 9.0, 0x1c4, 0)], 0, 10.0),
            ([(0.5, 60.0, 0x1c6, 0), (3.0, 60.0, 0x1c6, 0)], 2, 4.0), ([], 0, 0.0), ([(1.0, 999.0, 0x1c4, 0)], 0, None)):
        mem, now, made, ended = FakeMemory(0x100), [100.0], [], {}

        def film():
            for n, (start, end, flags, deaf) in enumerate(plan):
                if start <= now[0] - 100.0 < ended.get(n, end):
                    return n, flags, deaf
            return None

        def wait(seconds):
            now[0] += seconds
            playing = film()
            mem.data[base:base + 0x10] = struct.pack("<BBBBIII", 1, 0, 0, 1, 0, playing[1] if playing else 0,
                                                     0x5000 if playing else 0)

        def tap():
            made.append(now[0])
            n, _, deaf = film()
            if len([at for at in made if at - 100.0 >= plan[n][0]]) > deaf:
                ended[n] = now[0] - 100.0 + 0.05

        def there():
            return film() is None and all(now[0] - 100.0 >= start for start, _, _, _ in plan)

        found, films = showing.pass_films(mem, base, tap, there, most=30.0, clock=lambda: now[0], sleep=wait)
        assert len(made) == taps, (plan, made)
        assert (found is None) == (took is None) and (took is None or found <= took), (plan, found, took)
        assert len(films) == len(plan) and all(b is not None for _, b in films) == (took is not None), (plan, films)
        assert all(b - a >= showing.AGAIN - 0.01 or n for n, (a, b) in enumerate(zip(made, made[1:]))), made
    with open(os.path.join(HERE, "films.py")) as f:
        assert re.findall(r"^(?:import|from) (\w+)", f.read(), re.M) == ["struct", "time"]


def a_start(film, menu, title=None, music=None, end=30.0, black=0.0):
    """opening.py's samples of a made-up start: the film's seconds, and when the menu's map, its title and its music began
    (BLACK is how long the map had run by then)."""
    title, music = menu if title is None else title, menu if music is None else music
    return [(t, {"film": bool(film) and film[0] <= t < film[1], "menu": t >= menu, "title": t >= title, "music": t >= music,
                 "since": int((t - menu + black) * 1000) if t >= menu else 0}) for t in (n / 10.0 for n in range(int(end * 10)))]


@check
def the_opening_film_has_nothing_under_it():
    """opening.py's judgement: the console's order is good, watched and
    skipped; a menu, a title or a music under the film is named, and so are
    a menu that is not black after it, one that never comes, a fade cut off
    and a start with no film."""
    for good in (a_start((0.1, 18.6), 18.7), a_start((0.1, 6.0), 6.2)):
        assert opening.judge(good) == [], opening.judge(good)
    later = opening.judge(a_start((0.1, 18.6), 0.0, title=0.1, music=0.1))
    assert len(later) == 4 and [w for w in ("map ran", "title's screen", "music", "not black") if w in "; ".join(later)] == \
        ["map ran", "title's screen", "music", "not black"], later
    for samples, words in ((a_start((0.1, 6.0), 6.2, music=3.0), "music had been asked for while the film was shown, from 3.00 s"),
                           (a_start((0.1, 6.0), 6.2, title=5.0), "title's screen was open while"),
                           (a_start((0.1, 6.0), 6.2, black=3.5), "had begun 3.5 s before"),
                           (a_start((0.1, 6.0), 99.0), "the menu did not come after the film"),
                           (a_start((0.1, 6.0), 6.2, music=99.0), "the menu's music did not come"),
                           (a_start((0.1, 6.0), 6.2, end=8.0), "fade was not over"),
                           (a_start(None, 0.5), "no film was shown")):
        faults = opening.judge(samples)
        assert len(faults) == 1 and words in faults[0], (words, faults)
    assert "film 0.10 to 5.90 s; menu's map runs 6.20 s" in opening.story(a_start((0.1, 6.0), 6.2))


@check
def a_start_that_cannot_be_judged_says_why():
    """opening.py's verdict: a start with no film says that the decoder or the data's films are missing, and is no fault of
    the order; without such a line it is one; a program that was never read is neither; and a program without its map
    file is named before it is started."""
    good, none = a_start((0.1, 6.0), 6.2), a_start(None, 0.5)
    file = "film: d:\\bink\\a.bik: "
    assert opening.verdict(good, []) == (0, "as on the console")
    assert opening.verdict(good, [file + "the game closed it at picture 9 of 90, 0.3 s after it opened it; buttons down: none"])[0] == 0
    assert opening.verdict(none, ["port online: ready"]) == (1, "no film was shown")
    for line, words in (("film: the game's films are skipped: the two files are not beside the program", "decoder is missing: the two files"),
                        (file + "the file is not there", "the data has no films"),
                        (file + "the file is damaged: its header does not fit it", "cannot be shown: the file is damaged: its header does not fit it")):
        result, said = opening.verdict(none, ["port online: ready", line])
        assert result == 2 and said.startswith("cannot be judged, no film was shown: ") and words in said, said
        assert opening.verdict(a_start((0.1, 6.0), 6.2, title=5.0), [line])[0] == 1, line
    assert opening.verdict([], [])[0] == 2 and "before the game read its gamepads" in opening.verdict([], [])[1]
    for path, words in ((("port", "library", "movie.c"), ("the game's films are skipped", '"film: %s: %s\\n"')),
                        (("port", "library", "film_file.h"), ('"%s"' % opening.NO_FILE,)),
                        (("port", "runtime", "places_windows.c"), (opening.AGAIN,))):
        with open(os.path.join(ROOT, *path)) as f:
            source = f.read()
        assert all(w in source for w in words), (path, words)
    with tempfile.TemporaryDirectory() as folder:
        image = os.path.join(folder, "image-msvcrt.exe")
        for map_file, words in ((None, "map file, image-msvcrt.map, is not beside it"), ("nothing", "is not this program's map file")):
            if map_file:
                with open(image[:-4] + ".map", "w") as f:
                    f.write(map_file)
            with contextlib.redirect_stderr(io.StringIO()) as said:
                assert opening.main(["--image", image, "--windows", "--root", folder]) == 2
            assert words in said.getvalue(), said.getvalue()


@check
def the_opening_follows_a_program_that_starts_itself_again():
    """opening.py's search: a process whose parent has gone, in a session of its own, as Wine leaves the one that a Windows
    program starts, is found and its memory can be read; and a program that puts another in its own place, as on Linux, is
    opened again."""
    code = """if 1:
        import ctypes, os, subprocess, sys
        sys.path.insert(0, %r)
        import opening
        ctypes.CDLL(None).prctl(opening.PARENT_OF_ORPHANS, 1, 0, 0, 0)
        first = subprocess.Popen(["sh", "-c", "(setsid sleep 60 & echo $! >&3) ; exec sleep 60"], pass_fds=(3,))
        orphan = int(os.read(4, 20))
        found = opening.descendants(os.getpid())
        assert first.pid in found and orphan in found, (first.pid, orphan, found)
        while "sleep" not in os.readlink("/proc/%%d/exe" %% orphan) and "coreutils" not in os.readlink("/proc/%%d/exe" %% orphan):
            pass
        with open("/proc/%%d/maps" %% orphan) as f:
            at = int(f.readline().split("-")[0], 16)
        with open("/proc/%%d/mem" %% orphan, "rb", buffering=0) as mem:
            mem.seek(at)
            assert mem.read(4) == b"\\x7fELF"
        os.kill(orphan, 9), first.kill(), first.wait()
    """ % HERE
    out, into = os.pipe()
    try:
        done = subprocess.run([sys.executable, "-c", "import os; os.dup2(%d, 3); os.dup2(%d, 4)\n" % (into, out) + code],
                              pass_fds=(out, into), capture_output=True, text=True, timeout=60)
    finally:
        os.close(out), os.close(into)
    assert done.returncode == 0, done.stderr

    class Program:
        """A stand-in for opening.Linux: the first memory it gives stops giving anything, as that of a program that has
        put itself in its own place does; the second shows the console's order."""
        command, opened = ["sleep", "60"], 0

        def settings(self, env, paths, most):
            self.network = [(name, value) for name, value in env.items() if name.startswith("PORT_ONLINE_")]
            return env

        def open(self, process):
            self.opened += 1
            return process.pid, FakeMemory(4), {"gone": self.opened == 1}
    shown = a_start((0.1, 0.6), 0.7, end=6.0)
    program, script, before = Program(), iter(shown), (opening.look, opening.EVERY)
    opening.look, opening.EVERY = lambda mem, at: None if at["gone"] else next(script, shown[-1])[1], 0.001
    try:
        with tempfile.TemporaryDirectory() as folder:
            samples, lines = opening.start(program, folder, os.path.join(folder, "root"), None, None, 30)
    finally:
        opening.look, opening.EVERY = before
    assert program.opened == 2 and lines == [] and opening.judge(samples) == [], (program.opened, len(samples), opening.judge(samples))
    assert program.network == [("PORT_ONLINE_ADDRESS", "off")], program.network      # (such a start sends nothing)


@check
def the_opening_is_read_from_the_games_memory():
    """opening.py's reading, out of a stand-in's memory: the film, the
    menu's map and not a level's, the title, the music, and the time since
    the map was opened, over the clock's end too."""
    mem, at = FakeMemory(0x3000), {showing.FILM: 0x100, opening.MANAGER: 0x200, opening.OPTIONS: 0x140}

    def put(where, value, size=4):
        mem.data[where:where + size] = value.to_bytes(size, "little")
    assert opening.look(mem, at) == {"film": False, "menu": False, "title": False, "music": False, "since": 0}
    put(0x100, 1, 1), put(0x100 + showing.FILM_PLAYS, 0x5000)
    assert opening.look(mem, at)["film"] is True
    options = 0x1600
    put(0x140, options), put(options + opening.STATE, opening.MENU), put(options + opening.RUNNING, 1, 1)
    put(0x200 + opening.TITLE, 0x5000), put(0x200 + opening.MUSIC, 1)
    put(0x200 + opening.OPENED, 0xfffffe0c), put(0x200 + opening.TIME, 1500)
    assert opening.look(mem, at) == {"film": True, "menu": True, "title": True, "music": True, "since": 2000}
    put(options + opening.STATE, 1)         # a level
    assert opening.look(mem, at) == {"film": True, "menu": False, "title": False, "music": False, "since": 0}
    with open(os.path.join(ROOT, "src", "window_manager.cpp")) as f:
        source = f.read()
    assert "elapsed <= %d)" % opening.BLACK in source and "elapsed <= %d)" % opening.FADED in source


@check
def a_measurement_asked_for_twice_is_made_twice():
    """Steps that ask for the same measurement get a reading each, made while
    their own screen is up, and one that never ends is given up with its
    step and holds no later one."""
    page, lines = [1], []
    names = ["page 1", "page 2", "page 1", "page 1"]
    steps = [{"line": n + 1, "level": False, "press": True, "pad": 0, "button": "dpad-right", "screen": 6, "row": None,
              "text": "+0 tap dpad-right", "probe": name} for n, name in enumerate(names)]
    clock = menus.ReadyClock(1)
    clock.begin("x", 0.0)
    driver = menus.StepDriver("x", steps, {n + 1: 0.0 for n in range(len(names))}, clock, 0, lines.append, 60.0, "any")
    driver.prober = measuring.Probe(None, None, None, page=lambda: page[0])
    for i in range(1, 4001):
        now = i / 100.0
        page[0] = 2 if len(driver.made) == 1 else 1
        driver.see(now, 6, None, i)
        driver.poll(now, now, None)
        driver.prober.look(None, None, now)
    results = driver.prober.results
    assert len(driver.made) == len(names) and not driver.failed, (driver.made, driver.failed)
    assert [r["name"] for r in results] == names and not measuring.wrongs(results), results
    prober = measuring.Probe(None, None, None, page=lambda: 1)
    prober.done("variant kept 0-0")
    prober.steps = prober.wait = None
    prober.name, prober.steps, prober.wait = "game ends time", iter(()), lambda: False
    prober.look(None, None, 1.0)
    assert prober.active and not prober.done("game ends time"), prober.steps
    prober.leave("game ends time")
    assert not prober.active and not prober.done("page 1") and prober.active, prober.name


@check
def a_menu_on_its_last_choice_is_brought_to_the_scripts_row():
    """The main menu opens on the choice made last, which the game keeps in
    its preferences: in a run on a kept cache's preferences the runner brings
    the focus to the row the script's first step there names, the shorter way,
    with moves of its own that are no steps of the script's and that the table
    names. A run on fresh preferences gets none, and neither does the menu
    when it shows again: a wrong row there is the script's to find."""
    text = """\
        1     press start-button 2    # title screen [0x9 1/1]: start
        2     tap dpad-up             # main menu [0x6 1/5]: up
        3     press a-button 2        # main menu [0x6 5/5]: A
        4     tap b-button            # settings [0x13]: B
        5     tap dpad-up             # main menu [0x6 5/5]: up
    """

    def play(first, again, kept, most=20.0):
        """The menu opens on row FIRST, and on AGAIN after the settings."""
        driver, = ready_pair([("one", text)], most)
        driver.kept = kept
        watch, focus, reads, state = [], [], [], {"seen": 0, "row": first, "top": 9}

        def show(name, now, added):
            for at, _, line in added[state["seen"]:]:
                button = line.split()[-1]
                reads.append({"button": button, "gamepad": 0, "second": at + 0.02, "before": at + 0.01, "most": 1,
                              "top": state["top"], "up": at + 0.04})
                if button == "start-button":
                    state["top"] = 6
                elif button == "a-button":
                    state["top"] = 0x13
                elif button == "b-button":
                    state.update(top=6, row=again)
                elif state["top"] == 6:
                    state["row"] = (state["row"] - 1 + (1 if button == "dpad-down" else -1)) % 5 + 1
            state["seen"] = len(added)
            row = [state["row"], 5] if state["top"] == 6 else [1, 1]
            if not focus or focus[-1][2:] != [state["top"]] + row:
                watch.append((round(now + 0.015, 3), {"5.4": state["top"]}, {}))
                focus.append([round(now + 0.015, 3), "5.4", state["top"]] + row)
            return state["top"], row, int(now * 30), None
        added = ready_drive([driver], show, 90)
        gamepad = [{"line": n + 1, "run second": at, "note": "", "what": line.split()[-1] + " tap (down for one read "
                    "of the game)"} for n, (at, _, line) in enumerate(added)]
        with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
            path = os.path.join(d, "one.txt")
            with open(path, "w") as f:
                f.write("# a copy\n# menus: --seconds 60\n" + textwrap.dedent(text))
            steps, _ = menus.read_steps(PLAY, path)
        rows = menus.press_rows({"summary": {"reached": {"seconds": 95.0}, "gamepad": gamepad}}, watch, {}, steps,
                                reads, line_map=driver.lines, known=True, focus=focus)
        words = menus.ready_words({"made": driver.made, "failed": driver.failed, "most": most, "moves": driver.moves})
        return [line.split()[-1] for _, _, line in added], [(r["line"], r["row as expected"]) for r in rows], words

    script = ["start-button", "dpad-up", "a-button", "b-button", "dpad-up"]
    good = [(3, "yes"), (4, "yes"), (5, "yes"), (6, "-"), (7, "yes")]
    for first, moves in ((1, []), (3, ["dpad-up"] * 2), (4, ["dpad-down"] * 2), (5, ["dpad-down"])):
        made, rows, words = play(first, 5, True)
        assert made == script[:1] + moves + script[1:] and rows == good, (first, made, rows)
        said = "opened on row %d of 5" % first in words and "%d move" % len(moves) in words and "for line 4" in words
        assert said if moves else "opened on row" not in words, words
    # fresh preferences: the first step there is made after its longest wait, on the wrong row
    made, rows, words = play(3, 5, False)
    assert made[:2] == script[:2] and rows[1] == (4, "no") and "opened on row" not in words, (made, rows, words)
    # the menu shows again on another row than the script says
    made, rows, words = play(3, 2, True)
    assert made == script[:1] + ["dpad-up"] * 2 + script[1:] and rows[-1] == (7, "no"), (made, rows)


@check
def a_game_that_went_off_the_list_is_found_again():
    """A game that drops off the games list for a moment comes back with the focus on the first entry, a new game: the
    runner moves down again, by a tap of its own that the table names, and joins it. With no such drop it makes no move,
    and while the list has no second entry it makes none either."""
    text = """\
        1     tap dpad-down           # system link games [0xd 1/?]: down to the other copy's game
        2     tap a-button            # system link games [0xd 2/?]: A joins it
    """

    def play(gone, back, most=20.0):
        """The game goes off the list GONE seconds after the first move, and is there again BACK seconds after it."""
        driver, = ready_pair([("one", text)], most)
        state = {"seen": 0, "row": 1, "moved": None, "on": None}

        def show(name, now, added):
            for at, _, line in added[state["seen"]:]:
                button, off = line.split()[-1], gone is not None and state["moved"] is not None and gone <= at - state["moved"] < back
                if button == "dpad-down":
                    state["row"] = state["row"] if off else 2
                    state["moved"] = state["moved"] or at
                else:
                    state["on"] = state["row"]
            state["seen"] = len(added)
            off = gone is not None and state["moved"] is not None and gone <= now - state["moved"] < back
            if off:
                state["row"] = 1
            return 0xd, [state["row"], 1 if off else 2], int(now * 30), None
        added = ready_drive([driver], show, 60)
        words = menus.ready_words({"made": driver.made, "failed": driver.failed, "most": most, "moves": [], "finds": driver.finds})
        return [line.split()[-1] for _, _, line in added], state["on"], driver.failed, words
    assert play(None, None)[:3] == (["dpad-down", "a-button"], 2, []) and "lost its focus" not in play(None, None)[3]
    made, on, failed, words = play(0.2, 1.5)
    assert (made, on, failed) == (["dpad-down", "dpad-down", "a-button"], 2, []), (made, on, failed)
    assert "1 move of the runner's own brought it back for line 4" in words, words
    made, on, failed, _ = play(0.2, 999.0)
    assert made == ["dpad-down", "a-button"] and on == 1 and failed, (made, on, failed)


# ---------------------------------------------------------------- the whole set

@check
def the_set_has_every_path_with_its_partners():
    """set.py's groups: every script is in one, each group's copies name each
    other's port bases and no other's, a script that names other copies' bases
    is never alone, and the parts share the paths out among them."""
    whole = load_set()
    groups = whole.all_groups(menus)
    names = sorted(os.path.splitext(os.path.basename(p))[0] for p in scripts())
    assert sorted(set(n for g in groups for n in g["names"])) == names
    for g in groups:
        assert len(g["names"]) <= whole.PLACES, g
        own = [menus.script_settings(os.path.join(menus.SCRIPTS, n + ".txt"))[0] for n in g["names"]]
        bases = [o.get("--online-loopback", [""])[-1].split(",") for o in own]
        if len(g["names"]) == 1:
            assert len(bases[0]) == 1, "%s has partners and no group" % g["names"][0]
        else:
            firsts = [b[0] for b in bases]
            assert len(set(firsts)) == len(firsts), g
            for b in bases:
                assert set(b) <= set(firsts), (g, b)
        said = {}
        for n in g["names"]:
            with open(os.path.join(menus.SCRIPTS, n + ".txt")) as f:
                said[n] = f.read()
        for n in g["names"]:
            # (a host that waits for more than one guest in turn does not name each)
            assert len(g["names"]) == 1 or any(x in said[n] or n in said[x] for x in g["names"] if x != n), (n, g)
    # (a path on saves that nobody has laid out is left out, unless it is asked for by its name)
    apart = [g["names"][0] for g in groups for o in [menus.script_settings(os.path.join(menus.SCRIPTS, g["names"][0] + ".txt"))[0]]
             if "--saves-given" in o]
    assert apart
    for there in (False, True):
        for g in groups:
            g["given"] = there or g["names"][0] not in apart
        parts = dict((part, whole.chosen(groups, [], [part])) for part in whole.PARTS)
        left = 0 if there else len(apart)
        assert sum(g["part"] == part for part, v in parts.items() for g in v) == len(groups) - left and all(parts.values()), parts
        assert [g["names"] for g in whole.chosen(groups, apart[:1], [])] == [apart[:1]]
    # two groups on the same network ports are never played at once: the later game would take its network for unplugged
    alone = [g for g in groups if g["ports"] == ["51300"]]
    assert len(alone) > 2 and all(g["native"] == bool(g["ports"]) for g in groups)
    assert whole.next_group(alone, 2, True, False, [alone[0]]) is None and whole.next_group(alone, 2, True, False, []) is alone[0]
    other = next(g for g in groups if g["part"] == "menus" and not g["ports"])
    assert whole.next_group(alone[1:] + [other], 2, True, False, [alone[0], other]) is other
    # a path on kept saves brings the one that makes them, from any part
    for g in (g for g in groups if g["needs"]):
        maker = [x for x in groups if x["makes"] == g["needs"]]
        assert len(maker) == 1 and maker[0] in whole.chosen(groups, g["names"], []), (g, maker)
    # a path by its name brings its partners, a pattern all it fits
    assert [g["names"] for g in whole.chosen(groups, ["game-link-guest"], [])] == [["game-link-host", "game-link-guest"]]
    assert len(whole.chosen(groups, ["game-team-*"], [])) == 4 and whole.chosen(groups, [], []) == groups
    for wrong in ("no-such-path", "game-teem-*"):
        try:
            whole.chosen(groups, [wrong], [])
        except SystemExit as e:
            assert wrong in str(e), e
        else:
            raise AssertionError("%s was taken" % wrong)


# a stand-in for run.py as set.py starts it: each path's table is written as
# its plan asks (NAME: a letter a run: g good, w a press read on another
# screen, n no table at all), and each run's start and end are noted
SET_RUNNER = textwrap.dedent("""\
    import argparse, json, os, signal, sys, time
    ap = argparse.ArgumentParser()
    ap.add_argument("names", nargs="*")
    for o in ("--ready", "--draw-frames", "--pace", "--preferences", "--caches", "--tags", "--menus-out"):
        ap.add_argument(o)
    for o in ("--parallel", "--windows", "--relink"):
        ap.add_argument(o, action="store_true")
    a = ap.parse_args()
    d = os.environ["MENUS_TEST_SET"]
    with open("/proc/self/stat") as f:
        began = int(f.read().rsplit(")", 1)[1].split()[19])     # the kernel's own start time of this run
    def note(what):
        with open(os.path.join(d, "log"), "a") as f:
            f.write(json.dumps([what, time.time(), a.names, a.caches, a.tags, a.pace, a.windows, began]) + "\\n")
    if a.relink:
        note("relink")
        sys.exit(0)
    signal.signal(signal.SIGTERM, lambda *x: (note("stopped"), sys.exit(1)))
    note("start")
    plans = json.load(open(os.path.join(d, "plans")))
    time.sleep(0.15)
    if a.names == ["game-split-screen-statistics"]:
        z = os.path.join(d, "cache", a.caches, "z")
        os.makedirs(z, exist_ok=True)
        with open(os.path.join(z, "preferences.dat"), "w") as f:
            f.write("as left")
    for n in a.names:
        runs = os.path.join(d, n + ".runs")
        k = os.path.getsize(runs) if os.path.exists(runs) else 0
        open(runs, "a").write("x")
        how = plans.get(n, "g")[min(k, len(plans.get(n, "g")) - 1)]
        if how == "s":
            time.sleep(30)
        if how == "n":
            print("the stand-in says no")
            continue
        press = {"line": 7, "note": "main menu [0x6 1/5]: up", "as expected": "yes" if how == "g" else "no",
                 "read": {"on": 9}, "row as expected": "-"}
        with open(os.path.join(a.menus_out, n + ".json"), "w") as f:
            json.dump({"name": n, "presses": [press], "wrong": [] if how == "g" else ["1 press"]}, f)
    note("end")
    sys.exit(0)
""")


def play_stand_in_set(d, plans, *extra, wait=True, env=None):
    """set.py on SET_RUNNER with its state, tables and caches in D; the
    finished process, or the running one."""
    for name in ("menus", "cache"):
        os.makedirs(os.path.join(d, name), exist_ok=True)
    runner = os.path.join(d, "runner.py")
    for name, text in ((runner, SET_RUNNER), (os.path.join(d, "plans"), json.dumps(plans))):
        with open(name, "w") as f:
            f.write(text)
    cmd = [sys.executable, os.path.join(HERE, "set.py")] + list(extra) + [
        "--runner", runner, "--state", os.path.join(d, "set"), "--menus-out", os.path.join(d, "menus"),
        "--cache-out", os.path.join(d, "cache")]
    env = dict(dict(os.environ, MENUS_TEST_SET=d, HALO2_PORT_DRIVE_D=d, HALO2_PORT_XBE="none"), **(env or {}))
    if not wait:
        return subprocess.Popen(cmd, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, timeout=100)


def set_log(d):
    with open(os.path.join(d, "log")) as f:
        return [json.loads(line) for line in f]


@check
def the_set_plays_every_path_three_copies_at_most():
    """The whole set on a stand-in runner: every group once and its copies in
    one run, never more than three copies at a time, each place's cache and
    link tag in one run at a time, the path that fills the cache before any
    other that starts a game and its cache copied for the other places; a path
    that went wrong once is played again with its partners, after all the
    others and at the longer waits, and is good; one that goes wrong twice is
    WRONG in the table with its first wrong step, which comes first, and the
    status is 1. The caches go at the end."""
    whole = load_set()
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = play_stand_in_set(d, {"settings": "wg", "game-link-guest": "ww", "online": "wg"})
        assert p.returncode == 1, p.stdout[-3000:] + p.stderr
        log = set_log(d)
        groups = [g for g in whole.all_groups(menus) if g["given"]]
        starts = [e for e in log if e[0] == "start"]
        want = sorted([g["names"] for g in groups] + [["settings"], ["online"], ["game-link-host", "game-link-guest"]])
        assert sorted(e[2] for e in starts) == want, len(starts)
        live, most = {}, 0
        for what, _, names, caches, tags, *_ in log:
            if what == "end":
                del live[tuple(names)]
                continue
            places = caches.split(",") + tags.split(",")
            assert len(places) == 2 * len(names), (names, places)
            for other in live.values():
                assert not set(places) & set(other), (names, places, other)
            live[tuple(names)] = places
            most = max(most, sum(len(n) for n in live))
        assert most == whole.PLACES and not live, (most, live)
        games = [g["names"] for g in groups if g["game"]]
        ended = next(e[1] for e in log if e[0] == "end" and e[2] == [whole.FILLER])
        assert all(e[1] >= ended or e[2] == [whole.FILLER] for e in starts if e[2] in games)
        again = [e for i, e in enumerate(starts) if e[2] in [x[2] for x in starts[:i]]]
        assert sorted(e[2] for e in again) == [["game-link-host", "game-link-guest"], ["online"], ["settings"]], again
        # (by the kernel's times: a run notes its start once its own Python is up, later on a busy machine)
        assert min(e[7] for e in again) >= max(e[7] for e in starts if e not in again), (again, starts)
        assert set(e[5] for e in again) == {"%g" % whole.PACE_AGAIN}, again
        table = p.stdout[p.stdout.index("\npath "):].strip().splitlines()
        assert table[1].split()[:2] == ["game-link-guest", "WRONG"], table[:3]
        assert table[1].endswith("line 7, main menu [0x6 1/5]: up: read on screen 0x9"), table[1]
        paths = len(set(n for g in groups for n in g["names"]))
        assert len(table) == 2 + paths and table[-1].startswith("%d of %d paths went as written on the Linux program" % (
            paths - 1, paths)), table[-1]
        settings = next(t for t in table if t.startswith("settings "))
        assert "good, run 2" in settings and "run 1: line 7" in settings, settings
        # (a second run writes over the first one's table: those that went wrong are kept)
        kept = os.listdir(os.path.join(d, "set", "wrong", "linux"))
        assert sorted(kept) == ["game-link-guest-run-1.json", "game-link-guest-run-2.json", "online-run-1.json",
                                "settings-run-1.json"], kept
        assert os.listdir(os.path.join(d, "cache")) == [], os.listdir(os.path.join(d, "cache"))
        # a path on kept saves starts when the one that makes them is over
        for g in (g for g in groups if g["needs"]):
            maker = next(x["names"] for x in groups if x["makes"] == g["needs"])
            over = next(i for i, e in enumerate(log) if e[0] == "end" and e[2] == maker)
            assert over < next(i for i, e in enumerate(log) if e[0] == "start" and e[2] == g["names"]), g


@check
def a_stopped_set_goes_on_where_it_was():
    """A termination request ends the runs that are going, writes the table so
    far and gives status 130; --resume plays only what was not finished, with
    the set's own paths and options; the cache filled before the stop is not
    filled again. With nothing to go on with, and with paths of its own,
    --resume is refused. A set all good ends with status 0."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        none = play_stand_in_set(d, {}, "--resume")
        assert none.returncode == 2 and "no set to go on with" in none.stdout, none.stdout
        # (the filling path, two others, and one that takes for ever at first)
        chosen = ["game-split-screen", "game-split-screen-statistics", "settings", "online"]
        p = play_stand_in_set(d, {"game-split-screen": "sg"}, "--pace", "0.2", *chosen, wait=False)
        for _ in range(300):
            if os.path.exists(os.path.join(d, "log")) and sum(e[0] == "end" for e in set_log(d)) == 3 and any(
                    e[0] == "start" and e[2] == ["game-split-screen"] for e in set_log(d)):
                break
            time.sleep(0.1)
        time.sleep(0.6)
        p.send_signal(signal.SIGTERM)
        said = p.communicate(timeout=30)[0]
        assert p.returncode == 130 and "--resume goes on from here" in said, said
        assert "3 of 4 paths went as written" in said and "not played" in said, said
        assert set_log(d)[-1][0] == "stopped", set_log(d)[-1]
        before = len(set_log(d))
        refused = play_stand_in_set(d, {}, "--resume", "settings")
        assert refused.returncode == 2 and "give none" in refused.stdout, refused.stdout
        p = play_stand_in_set(d, {"game-split-screen": "sg"}, "--resume")
        assert p.returncode == 0 and "4 of 4 paths went as written" in p.stdout, p.stdout + p.stderr
        after = [e for e in set_log(d)[before:] if e[0] == "start"]
        assert [e[2] for e in after] == [["game-split-screen"]] and after[0][5] == "0.2", after


@check
def a_set_that_cannot_play_says_so():
    """Three runs one after another that leave no table end the set (no data, a
    fault of the runner's) with what the last of them said, not 98 failures;
    without the player's executable the paths that start a game are refused and
    the others are played; the Windows set links its images first, gives no
    link tags and has a state of its own."""
    whole = load_set()
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        menus_only = [g["names"][0] for g in whole.chosen(whole.all_groups(menus), [], ["menus"])]
        p = play_stand_in_set(d, dict((n, "n") for n in menus_only), "--part", "menus")
        assert p.returncode == 2 and "nothing can be played" in p.stdout, p.stdout
        assert "it left no table: the stand-in says no" in p.stdout, p.stdout[-800:]
        assert sum(e[0] == "start" for e in set_log(d)) < 9, len(set_log(d))
        for part, status, words in (("games", 2, "HALO2_PORT_XBE"), ("lobbies", 0, "went as written")):
            os.path.exists(os.path.join(d, "log")) and os.unlink(os.path.join(d, "log"))
            p = play_stand_in_set(d, {}, "--part", part, env={"HALO2_PORT_XBE": ""})
            assert p.returncode == status and words in p.stdout, (part, p.stdout + p.stderr)
        os.unlink(os.path.join(d, "log"))
        p = play_stand_in_set(d, {}, "--windows", "settings", "online-native")
        assert p.returncode == 0 and "on the Windows program" in p.stdout, p.stdout + p.stderr
        log = set_log(d)
        assert [e[0] for e in log[:2]] == ["relink", "relink"] and [e[0] for e in log].count("relink") == 2, log
        assert all(e[6] and e[4] is None for e in log if e[0] == "start"), log
        assert sorted(n for n in os.listdir(os.path.join(d, "set")) if n.endswith("jsonl")) == [
            "linux.jsonl", "windows.jsonl"]


@check
def a_press_naming_no_screen_must_still_be_read():
    """A press whose comment names any screen is not judged by the screen,
    but the game must have read it; with no button counts to go by it stays
    unjudged."""
    report = {"summary": {"reached": {"seconds": 30.0}, "gamepad": [
        {"line": n, "run second": at, "what": "b-button down", "note": "spare [any]: B"} for n, at in (
            (1, 10.0), (2, 20.0))]}}
    watch = [(0.0, {"5.4": 6}, {})]
    reads = [{"button": "b-button", "gamepad": 0, "second": 10.1, "most": 1, "top": 6}]
    for known, want in ((True, ["-", "not read"]), (False, ["-", "-"])):
        rows = menus.press_rows(report, watch, {}, [], reads if known else [], known=known)
        assert [r["as expected"] for r in rows] == want, (known, rows)


@check
def ends_setting():
    """--ends takes a screen id or any; every script that does not give it
    ends on the main menu, so its last press must be able to lead there."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path = os.path.join(d, "x.txt")
        for value, good in (("0x10", True), ("any", True), ("lobby", False), ("", False), ("dashboard:6", True),
                            ("dashboard:", False), ("dashboard", False)):
            with open(path, "w") as f:
                f.write("# x\n# menus: --ends=%s\n60 press start-button 8 # title screen [0x9]: start\n" % value)
            problems = menus.check_script(PLAY, path)[1]
            assert (not problems) == good, (value, problems)
    # a path that leaves the game is good when the game asked for the
    # dashboard with the reason given, and only then
    left = {"presses": [], "screens": [], "settings": {"ends": "dashboard:6"}, "reads known": True}
    asked = "the run ended with exit 0 (run.log)"
    for stop, dashboard, want in ((asked, {"reason": 6, "page": "x"}, []),
                                  (asked, {"reason": 5, "page": "x"}, ["the run did not end by asking for"]),
                                  ("signal 11", None, ["the run did not end by asking for"]),
                                  (menus.STILL_GOING, None, ["the run did not end by asking for"])):
        got = menus.path_faults(dict(left, stop=stop, dashboard=dashboard))
        assert len(got) == len(want) and all(g.startswith(w) for g, w in zip(got, want)), (stop, dashboard, got)
    # a script that ends on presses naming no screen cannot say where it is; one whose program stops ends nowhere
    for path in scripts():
        if any(menus.measuring.probe_name(s["note"]) == menus.PROGRAM_STOPS for s in steps_of(path)):
            assert "--ends" not in menus.script_settings(path)[0], path
            continue
        last = presses(steps_of(path))[-1]
        given = menus.script_settings(path)[0].get("--ends")
        assert (menus.expected_screen(last["note"]) == "any") == (given == ["any"]), (os.path.basename(path), given)


@check
def every_path_is_in_the_readmes_table():
    """The table of paths in README.md names each script once at least, and no
    script that is not there. A name that begins with a hyphen takes the place
    of the last word of the name before it, and the table of the games of two
    and three copies leaves out the beginning all its names share."""
    with open(os.path.join(HERE, "README.md")) as f:
        text = f.read()
    named, shared, before = set(), "", None
    for line in text[text.index("\n## The paths\n"):text.index("\n## What the game does\n")].split("\n"):
        m = re.match(r"\| Scripts? \(`([a-z-]+)` before each\)", line)
        shared = m.group(1) if m else "" if line.startswith("### ") else shared
        for name in re.findall(r"`([a-z0-9-]+)`", line.split("|")[1]) if line.startswith("| `") else ():
            before = before.rsplit("-", 1)[0] + name if name.startswith("-") else name
            named.add(shared + before)
    there = set(os.path.splitext(os.path.basename(p))[0] for p in glob.glob(os.path.join(menus.SCRIPTS, "*.txt")))
    assert named == there, (sorted(there - named), sorted(named - there))


@check
def every_screen_is_named_or_accounted_for():
    """Every screen the game's source names is on some script's way, or in
    the README's list of the screens no path opens."""
    with open(os.path.join(HERE, "README.md")) as f:
        text = f.read()
    section = text[text.index("## The screens no path opens"):].split("\n## ")[0]
    listed = set(int(x, 16) for x in re.findall(r"\b0x[0-9a-f]+\b", section))
    opened = set(menus.expected_screen(s["note"]) for path in scripts() for s in steps_of(path))
    names = menus.screen_names()
    assert len(names) >= 75, "the source names %d screens" % len(names)
    missing = sorted(set(names) - opened - listed)
    assert not missing, "no path opens, and the README does not list: %s" % " ".join(
        "0x%x (%s)" % (i, names[i]) for i in missing)
    both = sorted(opened & listed)
    assert not both, "listed as not opened, and opened: %s" % " ".join("0x%x" % i for i in both)
    counts = re.search(r"The source gives (\d+) screen ids a name; the scripts name (\d+) of them", section)
    assert [int(x) for x in counts.groups()] == [len(names), len(opened & set(names))], (
        counts.groups(), len(names), len(opened & set(names)))


def watch_in_process(d, image, limit="20", **changes):
    """run_watched on the guard check's stand-in harness with the runner's
    names in CHANGES set for the call: what it returned, or the exception it
    raised."""
    fake = os.path.join(d, "guard_play.py")
    with open(fake, "w") as f:
        f.write(GUARD_PLAY)
    before = dict((name, getattr(menus, name)) for name in changes)
    os.environ.update(MENUS_TEST_GAME=image, MENUS_TEST_LIMIT=limit)
    try:
        for name, value in changes.items():
            setattr(menus, name, value)
        return menus.run_watched([sys.executable, fake, "--name", "x", "--out", d], image), fake
    except RuntimeError as e:
        return e, fake
    finally:
        for name, value in before.items():
            setattr(menus, name, value)
        for name in ("MENUS_TEST_GAME", "MENUS_TEST_LIMIT"):
            del os.environ[name]


@check
def no_game_is_left_when_the_runner_fails():
    """An error of the runner's own while it watches a run ends the run
    first (the game would go on with nothing guarding it)."""
    def broken(mem, addrs):
        raise RuntimeError("a reading that fails")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, GAME_C)
        got, fake = watch_in_process(d, image, read_facts=broken)
        left = processes_running(image, fake)
        for pid, _, _ in left:
            os.kill(pid, signal.SIGKILL)
        assert isinstance(got, RuntimeError), got
        assert not left, "left running after the runner's error: %s" % left


@check
def a_press_right_after_a_move_is_held_to_the_moved_row():
    """A press the game reads 40 ms after a d-pad move is held to the row the
    move went to: the row is read closely for a second after a d-pad press.
    With the row read every tenth of a second only, most of twelve such
    presses here have the row from before the move, in every try (one or two
    may on a machine that holds the runner up, and more in one try of three)."""
    text = WHOLE_GAME_C.split("int main(void)")[0] + textwrap.dedent("""\
        int main(void)
        {
            int i;
            menu(6, 5, 1);
            usleep(5500000); /* a busy machine's runner takes seconds to find its game */
            for (i = 0; i < 12; i++) {
                usleep(237000);
                g_input_globals[UP] = 1;
                usleep(15000);
                menu(6, 5, 1 + (i + 1) % 2 * 4);
                usleep(15000);
                g_input_globals[UP] = 0;
                usleep(25000);
                g_input_globals[A] = i + 1; /* (says which press it is) */
                usleep(60000);
                g_input_globals[A] = 0;
            }
            usleep(300000);
            return 0;
        }
    """)
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        first = menus.INPUT_STATES
        image = build_game(d, text, ("menus",), [(name, first + menus.READ_BUTTONS[b]) for name, b in (
            ("START", "start-button"), ("A", "a-button"), ("B", "b-button"), ("UP", "dpad-up"))])
        tries = []
        while len(tries) < 3:
            got, _ = watch_in_process(d, image)
            reads = [r for r in got["reads"] if r["button"] == "a-button"]
            late = [r["most"] for r in reads if menus.state_at(got["focus"], r["before"])[3] != 1 + r["most"] % 2 * 4]
            if len(reads) >= 10 and len(late) <= 2:
                return
            tries.append("%d reads, the row from before the move at %s" % (len(reads), late))
    raise AssertionError("; ".join(tries))


@check
def a_row_that_stays_unreadable_is_no_row():
    """One reading of the row that fails leaves the last one standing (a list
    being built again); when they go on failing, a mark takes its place, so
    a press after it is not held to a row the game no longer shows."""
    calls = []

    def fading(mem, base):
        calls.append(None)
        return ["5.4", 6, 1 + (len(calls) > 3), 5] if len(calls) < 6 and len(calls) != 3 else None
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, GAME_C)
        got, _ = watch_in_process(d, image, read_focus=fading)
        rows = [row[1:] for row in got["focus"]]
        assert rows == [["5.4", 6, 1, 5], ["5.4", 6, 2, 5], [None] * 4], (rows, len(calls))
        assert got["focus"][2][0] - got["focus"][1][0] > menus.ROW_LOST_AFTER, got["focus"]
    report = {"summary": {"reached": {"seconds": 30.0}, "gamepad": [
        {"line": 1, "run second": 10.0, "what": "a-button down", "note": ""}]}}
    row = menus.press_rows(report, [(0.0, {"5.4": 6}, {})], {}, [{"line": 1, "note": "main menu [0x6 2/5]: A"}],
                           [{"button": "a-button", "gamepad": 0, "second": 10.1, "most": 1, "top": 6}], known=True,
                           focus=[[1.0, "5.4", 6, 2, 5], [5.0] + [None] * 4])[0]
    assert row["row as expected"] == "no row read", row


@check
def guard_stops_a_run_it_cannot_see():
    """A run whose screens cannot be read (an image without the window
    manager) is stopped: the guard would let the campaign open."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        image = build_game(d, GAME_C.replace("g_window_manager", "g_000000"))
        got, _ = watch_in_process(d, image, limit="8", BLIND_AFTER=1.0)
        assert got["guard"] and "could not read the game's screens" in got["guard"]["text"], got["guard"]
        assert os.path.exists(image + ".stopped"), "the run was not stopped"
        assert not got["reads known"] and not got["seen"], got


@check
def a_run_that_will_not_stop_is_ended_whole():
    """A harness that does not end on SIGTERM is killed with everything it
    started, the game in a process group of its own among it."""
    text = ("import signal, subprocess, sys, time\n"
            "signal.signal(signal.SIGTERM, signal.SIG_IGN)\n"
            "p = subprocess.Popen(['sleep', '61.5'], start_new_session=True)\n"
            "print(p.pid, flush=True)\ntime.sleep(60)\n")
    proc = subprocess.Popen([sys.executable, "-c", text], stdout=subprocess.PIPE, text=True)
    child = int(proc.stdout.readline())
    menus.end_run(proc, 0.5)
    proc.stdout.close()
    for _ in range(40):
        if not menus.alive(child):
            break
        menus.time.sleep(0.05)
    left = menus.alive(child)
    if left:
        os.kill(child, signal.SIGKILL)
    assert not left, "the game was left running"


@check
def the_settings_readings_are_where_the_source_keeps_them():
    """settings.py's offsets against the source's records (clang, the
    console's layout), its table of a variant's settings against the
    source's own, and its speeds, layouts and actions against the code that
    makes the gamepad preferences of a profile."""
    def read(*parts):
        with open(os.path.join(ROOT, *parts)) as f:
            return f.read()
    settings = variant_setting_fields()
    for setting, field in measuring.FIELDS.items():
        assert settings[setting] == field, "setting 0x%x is %s, expected %s" % (setting, settings[setting], field)
    offered = set(measuring.EVERY).union(*measuring.OFFERED.values())
    assert len(offered) == 92 and offered <= set(measuring.FIELDS), len(offered)
    text = read("src", "player_slot_state.cpp")
    made = text[text.index("\nvoid player_slot_apply_gamepad_settings("):]
    made = made[:made.index("\n}")]
    for name, speeds in (("horizontal", measuring.SPEEDS_ACROSS), ("vertical", measuring.SPEEDS_UP)):
        listed = re.search(r"look_sensitivity_%s = (g_\w+)\[" % name, made).group(1)
        listed = re.search(r"%s\[\w*\] =\s*\{(.*?)\}" % listed, text, re.S).group(1)
        assert tuple(float(x.strip().rstrip("f")) for x in listed.split(",") if x.strip()) == speeds, listed
    cases = {}
    for case, body in re.findall(r"case (\d):(.*?)break;", made, re.S):
        cases[int(case)] = dict((int(a), int(b)) for a, b in re.findall(r"button_map\[(\d+)\] = (\d+);", body))
    assert (cases[1], cases[2], cases[3]) == measuring.LAYOUTS[1:], cases
    clang = shutil.which("clang++")
    if not clang:
        raise Skip("no clang++")
    m = measuring
    holds = [("offsetof(s_player_profile_settings, controller_flags)", m.FLAGS_AT),
             ("offsetof(s_player_profile_settings, button_layout)", m.BUTTONS_AT),
             ("offsetof(s_player_profile_settings, thumbstick_layout)", m.STICKS_AT),
             ("offsetof(s_player_profile_settings, look_sensitivity)", m.SPEED_AT),
             ("offsetof(s_player_profile_settings, colors)", m.LOOKS_AT),
             ("offsetof(s_player_profile_settings, flag) + 1", m.LOOKS_AT + m.LOOKS_SIZE),
             ("offsetof(s_player_profile_settings, voice_mask)", m.MASK_AT),
             ("offsetof(s_player_profile_settings, voice_through_tv)", m.OUTPUT_AT),
             ("offsetof(s_player_profile_settings, appear_offline)", m.OFFLINE_AT),
             ("offsetof(s_player_profile_settings, subtitles)", m.SUBTITLES_AT),
             ("sizeof(s_player_profile_settings)", m.PROFILE_SIZE),
             ("offsetof(s_player_control_globals_view, entries)", m.CONTROL_FIRST),
             ("sizeof(s_player_control_view)", m.CONTROL_SIZE),
             ("offsetof(s_player_control_view, yaw)", m.CONTROL_ANGLES),
             ("offsetof(s_input_globals, rumble)", m.RUMBLE_AT),
             ("offsetof(s_record_pool, maximum_count)", m.POOL_COUNT), ("offsetof(s_record_pool, data)", m.POOL_DATA),
             ("sizeof(s_object_header_view)", m.HEADER_SIZE),
             ("offsetof(c_window_manager, edited_variant)", m.EDITED_AT),
             ("offsetof(s_game_variant, rule_flags)", m.FIELDS[0xb][1])]
    lines = ['#include "%s.h"' % h for h in ("base_definitions", "globals", "screen_widgets", "window_channels",
                                                "data_array", "slot_handler")]
    lines += ["typedef char h%d[(%s == 0x%x) ? 1 : -1];" % (i, what, at) for i, (what, at) in enumerate(holds)]
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        src = os.path.join(d, "records.cpp")
        with open(src, "w") as f:
            f.write("\n".join(lines) + "\n")
        p = subprocess.run([
            clang, "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2",
            "-std=gnu++98", "-fsyntax-only", "-fms-extensions", "-fms-compatibility", "-fasm-blocks", "-Xclang",
            "-fno-wchar", "-fno-exceptions", "-fno-rtti", "-fmax-type-align=4", "-w", "-include",
            "port/compat/msvc.h", "-Iport/compat", "-Iport/platform", "-Iinclude", src],
            cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stderr[-2000:]


class PlayedLevel(object):
    """A made-up game for settings.Probe: its memory at made-up addresses, a
    clock of ticks, and a player at gamepad PAD (from 0) of a screen with all
    four that does what the gamepad lines and the profile say, but for the
    FAULTS named: settings that are kept and do nothing, or one pad's sticks
    that turn another player's view."""

    def __init__(self, faults=(), pad=0, **settings):
        self.pad = pad
        self.faults, self.settings = faults, dict(
            {"inverted": False, "vibration off": False, "auto level": False, "buttons": 0, "sticks": 0, "speed": 3,
             "voice output": 0, "subtitles": 0}, **settings)
        self.bytes, self.names, self.end = {}, {}, 0x1000
        self.tick, self.sticks, self.down = 0, {"left": (0.0, 0.0), "right": (0.0, 0.0)}, set()
        self.yaw = self.pitch = 0.0
        self.levels = False
        m = measuring
        for name in m.NAMES:
            self.names[name] = self.room(0x4000)
        self.control, self.options, self.session = self.room(0x400), self.room(0x400), self.room(0x6000)
        self.players, self.data = self.room(0x100), self.room(m.PLAYER_SIZE * m.PLAYERS_MOST)
        for name, at in ((m.CONTROL, self.control), (m.OPTIONS, self.options), (m.PLAYERS, self.players)):
            self.put(self.names[name], "<I", at)
        self.put(self.players + m.POOL_DATA, "<I", self.data)
        s = self.settings
        profile = self.names[m.SLOTS] + pad * m.SLOT_SIZE + m.PROFILE
        # (the players' records come in another order than their gamepads)
        for i in range(m.PLAYERS_MOST):
            self.put(self.data + i * m.PLAYER_SIZE + m.PLAYER_UNIT, "<i", self.unit(3 - i) if i < m.PADS else -1)
        self.put(profile + m.FLAGS_AT, "<IBBB", s["inverted"] | s["vibration off"] << 1 | s["auto level"] << 3,
                 s["buttons"], s["sticks"], s["speed"])
        self.put(profile + m.OUTPUT_AT, "<i", s["voice output"])
        self.put(profile + m.SUBTITLES_AT, "<B", s["subtitles"])
        for i in range(m.LOOKS_SIZE):
            self.put(profile + m.LOOKS_AT + i, "<B", i + 1)
            self.put(self.data + (3 - pad) * m.PLAYER_SIZE + m.PLAYER_LOOKS + i, "<B", 9 if "looks" in faults else i + 1)
        wanted = m.wanted_preferences(dict(s, **({"speed": 3} if "speed" in faults else {})))
        self.put(self.names[m.PREFERENCES] + pad * m.PREFERENCES_SIZE, "<ff16BhBB", wanted["across"], wanted["up"], *(
            wanted["actions"] + [wanted["sticks"], int(wanted["inverted"]), 0]))
        self.wanted = wanted
        for i in range(m.VARIANT_SIZE):
            self.put(self.options + m.VARIANT_AT + i, "<B", i & 0xff)
            self.put(self.session + m.SESSION_VARIANT + i, "<B", i & 0xff)
        self.put(self.names[m.VOICE], "<I", self.room(0x400))
        self.show()

    @staticmethod
    def unit(pad):
        return 0x70007 + pad

    def room(self, size):
        at, self.end = self.end, self.end + size
        return at

    def put(self, at, form, *values):
        for i, b in enumerate(struct.pack(form, *values)):
            self.bytes[at + i] = b

    # the runner's side: a file of the game's memory, and the followed script
    def seek(self, at):
        self.at = at

    def read(self, size):
        return bytes(self.bytes.get(self.at + i, 0) for i in range(size))

    def line(self, text):
        words = text.split()
        assert words[0] == "+0", text
        if self.pad:
            assert words[1:3] == ["pad", str(self.pad + 1)], text
            del words[1:3]
        if words[1] == "stick":
            self.sticks[words[2]] = (float(words[3]), float(words[4]))
        elif words[1] == "down":
            self.down.add(words[2])
        else:
            self.down.discard(words[2])

    def show(self):
        m = measuring
        for pad in range(m.PADS):
            mine = pad == self.pad
            at = self.control + m.CONTROL_FIRST + pad * m.CONTROL_SIZE
            self.put(at, "<i", self.unit(pad))
            self.put(at + m.CONTROL_ANGLES, "<ffff", self.yaw if mine or "others" in self.faults else 1.0,
                     self.pitch if mine else 0.0, *(
                         (self.ahead, self.side) if mine and self.tick else (0.0, 0.0)))
            self.put(at + m.CONTROL_LEVELS, "<B", self.levels if mine else 0)
        mapped = self.names[m.PREFERENCES] + m.MAPPED + self.pad * m.MAPPED_SIZE
        for action, button in enumerate(self.wanted["actions"]):
            self.put(mapped + action, "<B", 0xff if m.BUTTONS[button] in self.down else 0)
        fires = m.BUTTONS[self.wanted["actions"][m.FIRE]] in self.down
        quiet = self.settings["vibration off"] and "vibration" not in self.faults
        self.put(self.names[m.INPUT] + m.RUMBLE_AT + self.pad * 4, "<HH", *((0, 0) if quiet or not fires else (20000, 9000)))

    def view(self, seconds):
        """The view's part of a frame, by the SECONDS since the one before."""
        drives = dict(zip(measuring.AXES[0 if "sticks" in self.faults else self.wanted["sticks"]],
                          self.sticks["left"] + self.sticks["right"]))
        look = -drives["look"] if self.wanted["inverted"] and "inversion" not in self.faults else drives["look"]
        self.ahead, self.side = drives["ahead"], -drives["side"]
        self.yaw = math.remainder(self.yaw - math.radians(self.wanted["across"]) * seconds * drives["turn"], 2 * math.pi)
        self.pitch = max(-1.45, min(1.45, self.pitch + math.radians(self.wanted["up"]) * seconds * look))
        self.levels = self.settings["auto level"] and "auto level" not in self.faults and self.ahead > 0.5 and not look
        if self.levels:
            self.pitch *= 0.95 ** (30 * seconds)
        self.show()

    def measure(self, name="here", frames=(1,), looks=(1,)):
        """One measurement from its asking to its end: its reading. The game
        goes on in frames of so many thirtieths of a second (FRAMES, over and
        over), and the runner looks after so many sixtieths (LOOKS). As in the game's own loop,
        a frame begins with the view, which moves by the time the one before
        took, and then runs its ticks, two at most."""
        probe = measuring.Probe(self.line, self.names.get, lambda mem: self.session)
        assert not probe.done(name, self.pad)
        now, before, due, looks = 0, 1, 0, itertools.cycle(looks)
        for long in itertools.islice(itertools.cycle(frames), 8000):
            self.view(before / 30.0)
            self.tick += min(before, 2)
            for _ in range(2 * long):
                if now >= due:
                    probe.look(self, self.tick, now / 60.0)
                    due = now + next(looks)
                now += 1
            before = long
            if not probe.active:
                break
        assert probe.done(name, self.pad) and not self.down and set(self.sticks.values()) == {(0.0, 0.0)}, (
            "the pad was not left alone: %s %s" % (self.down, self.sticks))
        return probe.results


@check
def a_level_shows_what_each_setting_does():
    """settings.py's measurement on a made-up level: every setting is right
    on a game that does what the profile asks, whatever it asks, and a
    setting that is kept and does nothing is named, and it alone."""
    asked = [{}, {"sticks": 1, "buttons": 2, "speed": 8, "inverted": True, "auto level": True, "vibration off": True},
             {"sticks": 2, "buttons": 1, "speed": 1}, {"sticks": 3, "buttons": 3, "speed": 10, "inverted": True}]
    for settings in asked:
        results = PlayedLevel(**settings).measure()
        assert len(results) == 1 and measuring.finished(results[0]), results
        assert not measuring.wrongs(results), (settings, measuring.wrongs(results))
        assert len(measuring.lines(results)) == 12, measuring.lines(results)
    # (a slow frame's view turns far at once, and its ticks are two at most)
    for frames in ((3,), (1, 2, 1, 7), (12, 1, 1)):
        for settings in asked:
            wrong = measuring.wrongs(PlayedLevel(**settings).measure(frames=frames))
            assert not wrong, (frames, settings, wrong)
    # (a machine that stalls for a while: a sweep that few views fell in is made again)
    m, least = measuring, measuring.VIEWS_LEAST
    try:
        for stalled, sweep, few in ((40, "turn", 5), (52, "look", 3)):
            for m.VIEWS_LEAST, right in ((0, lambda views: views == few), (least, lambda views: views >= least)):
                results = PlayedLevel(speed=1).measure(frames=(20,) * stalled + (1,) * 7000)
                views = results[0]["axes"][m.AXES[0].index(sweep)]["views"]
                assert right(views) and not m.wrongs(results), (stalled, sweep, views, m.wrongs(results))
    finally:
        m.VIEWS_LEAST = least
    # (a late look and the next one right after it: one sweep then shows twice the speed, the middle of three does not)
    slow = {"frames": (4, 8, 8, 4, 5), "looks": (20, 8, 30, 20, 1, 20)}
    assert not m.wrongs(PlayedLevel().measure(**slow)), m.wrongs(PlayedLevel().measure(**slow))
    # (between two levels there is no tick: a wait that began in the first is not over there, and nothing breaks)
    probe = m.Probe(None, None, None)
    probe.steps, probe.name, probe.tick = iter([None]), "game holds 4b", 500
    probe.wait = probe.ticks(20)
    probe.look(None, None, 1.0)
    assert probe.active and probe.wait is not None
    probe.look(None, 3, 2.0)
    assert probe.active and probe.wait is None
    for fault, says in (("speed", "look speed"), ("inversion", "look inversion"), ("sticks", "stick layout"),
                        ("auto level", "auto level"), ("vibration", "vibration"), ("looks", "looks")):
        wrong = measuring.wrongs(PlayedLevel((fault,), **asked[1]).measure())
        assert any(w.startswith(says + ", ") for w in wrong), (fault, wrong)
        if fault != "sticks":       # (sticks that change places take the look's speeds with them)
            assert len(wrong) == 1, (fault, wrong)


@check
def each_gamepad_at_one_screen_is_measured_alone():
    """settings.py's measurement of each of four players at one screen: the
    settings read, the lines played and the looks compared are that
    gamepad's, and a view that turns with another player's stick is named."""
    asked = {"sticks": 1, "buttons": 2, "speed": 8, "inverted": True}
    for pad in range(measuring.PADS):
        results = PlayedLevel(pad=pad, **asked).measure()
        assert not measuring.wrongs(results), (pad, measuring.wrongs(results))
        assert results[0]["pad"] == pad + 1 and results[0]["profile"]["speed"] == 8, results
        assert results[0]["others"] == {"gamepads": [p + 1 for p in range(4) if p != pad], "stirred": []}, results
        assert ("gamepad %d" % (pad + 1) in measuring.lines(results)[0]) == bool(pad), measuring.lines(results)[0]
        wrong = measuring.wrongs(PlayedLevel(("others",), pad=pad, **asked).measure())
        assert len(wrong) == 1 and wrong[0].startswith("the others, ") and "view" in wrong[0], (pad, wrong)
        assert any(w.startswith("looks, ") for w in measuring.wrongs(PlayedLevel(("looks",), pad=pad).measure())), pad
    # each gamepad's player is held to the profile that gamepad had before
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path = os.path.join(d, measuring.KEPT_FILE)
        measuring.keep(path, [g for pad in (0, 2) for g in PlayedLevel(pad=pad, speed=pad + 4).measure()], True)
        again = [g for pad in (0, 2) for g in PlayedLevel(pad=pad, speed=4).measure()]
        measuring.keep(path, again, False)
        words = measuring.wrongs(again)
        assert len(words) == 1 and "speed 4, not 6" in words[0], words


@check
def a_variant_is_held_to_the_one_that_was_kept():
    """A variant's readings: every setting its type offers must change as it
    is edited, and the running game must have the kept one, in the same run
    and in a later one on the same saves (settings.keep)."""
    def variant(engine, change=(), size=measuring.VARIANT_SIZE):
        raw = bytearray(size)
        struct.pack_into("<i", raw, measuring.ENGINE_AT, engine)
        for setting in change:
            field = measuring.FIELDS[setting]
            raw[field[1] + (field[2] // 8 if field[0] == "bit" else 0)] ^= 1 << (field[2] % 8) if field[0] == "bit" \
                else 1
        return bytes(raw)

    def reading(what, raw):
        return {"name": "variant %s x" % what, "tick": None, "what": what, "variant": "x",
                "bytes": raw[measuring.ENGINE_AT:].hex()}
    for engine, own in measuring.OFFERED.items():
        every = [s for s in measuring.EVERY + own if s in measuring.variant_values(variant(engine))]
        # (settings of one word: each once, so that no two undo each other)
        assert len(set(measuring.FIELDS[s] for s in every)) == len(every), engine
        begins, kept = reading("begins", variant(engine)), reading("kept", variant(engine, every))
        assert not measuring.wrongs([begins, kept, reading("plays", variant(engine, every))])
        lost = measuring.wrongs([begins, reading("kept", variant(engine, every[:3] + every[4:]))])
        assert len(lost) == 1 and "0x%x" % every[3] in lost[0], lost
        own = [s for s in every if s not in measuring.SHARED]       # (the shared pages left alone: all of them or none)
        assert not measuring.wrongs([begins, reading("kept", variant(engine, own))])
        assert measuring.wrongs([begins, reading("kept", variant(engine, own[1:]))])
        other = measuring.wrongs([begins, kept, reading("plays", variant(engine, every[1:]))])
        assert len(other) == 1 and "0x%x" % every[0] in other[0], other
    raw = variant(2, (0x2, 0x4b))
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path = os.path.join(d, measuring.KEPT_FILE)
        level = PlayedLevel(speed=8).measure()
        measuring.keep(path, level + [reading("kept", raw)], True)
        again = PlayedLevel(speed=8).measure() + [reading("plays", raw)]
        measuring.keep(path, again, False)
        assert again[0]["kept"] == [] and not measuring.wrongs(again), measuring.wrongs(again)
        lost = PlayedLevel(speed=3).measure() + [reading("plays", variant(2, (0x2,)))]
        measuring.keep(path, lost, False)
        words = measuring.wrongs(lost)
        assert len(words) == 2 and "speed 3, not 8" in words[0] and "0x4b 0, not 1" in words[1], words
        fresh = PlayedLevel(speed=3).measure()
        measuring.keep(path, fresh, True)
        assert "kept" not in fresh[0] and not measuring.wrongs(fresh)


@check
def a_value_no_menu_offers_is_put_into_the_variant():
    """{variant puts SETTING-VALUE} writes that one setting of the variant
    under edit and nothing beside it, and says what it holds then; a value
    that did not stay is wrong. The runner's own writing goes into a running
    program."""
    m = measuring
    for setting, value, stays in ((0x4b, 2, True), (0x10, 0x12345, True), (0x2c, 700, True), (0x4b, 2, False)):
        level = PlayedLevel()
        manager = level.names[m.MANAGER]
        level.put(manager + m.EDITED_AT, "<%dB" % m.VARIANT_SIZE, *[3] * m.VARIANT_SIZE)
        put = []

        def write(at, data):
            put.append((at, data))
            if stays:
                level.put(at, "<%dB" % len(data), *data)
        probe = m.Probe(level.line, level.names.get, lambda mem: level.session, put=write)
        name = m.probe_name("variant editing [0xb2 5/6]: B saves it {variant puts %x-%x}" % (setting, value))
        for now in range(9):
            if probe.done(name):
                break
            probe.look(level, None, now / 60.0)
        size = {"byte": 1, "word": 2, "long": 4}[m.FIELDS[setting][0]]
        assert put == [(manager + m.EDITED_AT + m.FIELDS[setting][1], value.to_bytes(size, "little"))], put
        assert probe.results[0]["puts"][0][:2] == [setting, value] and bool(m.wrongs(probe.results)) is not stays
        assert "0x%x at %d, put there by the runner" % (setting, value) in "\n".join(m.lines(probe.results))
    game = subprocess.Popen([sys.executable, "-c", "import ctypes, sys; b = ctypes.create_string_buffer(b'before'); "
                             "print(ctypes.addressof(b), flush=True); sys.stdin.readline(); print(b.value.decode())"],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    menus.write_memory(game.pid, int(game.stdout.readline()), b"after!")
    assert game.communicate("\n", timeout=30)[0].strip() == "after!"


@check
def every_value_put_into_a_variant_is_one_the_game_keeps():
    """The game checks a variant as it saves and loads it (game_variant_validate_or_reset) and puts its own defaults in place of one with
    a value out of range. So each {variant puts} in a script gives a setting its type has, and a value in that range."""
    with open(os.path.join(ROOT, "src", "game_variant_validation.cpp")) as f:
        text = f.read()
    constants = text
    for header in ("saved_game_variant_types.h", "game_variant_validation.h"):
        with open(os.path.join(ROOT, "include", header)) as f:
            constants += f.read()
    bounds = dict(re.findall(r"\b(_match_engine_\w+|k_variant_\w+)\s*=\s*(0x[0-9a-f]+|\d+)\b", constants))
    number = lambda word: int(bounds.get(word, word), 0)
    body = text[text.index("\nbool game_variant_validate_or_reset("):]
    body = body[:body.index("\n}")]
    ranges, engines = {}, {"": None, "ball.": (3,), "territories.": (8,), "flag.": (9,)}
    pinned = re.findall(r"(?:pin_value\(&|PIN\()variant->((\w+\.)?\w+), (\w+), (\w+)\)", body)
    flags = text[text.index("void flag_settings_verify("):text.index("void king_settings_verify(")]
    of_flag = re.findall(r"pin_value\(&settings->(\w+), (\w+), (\w+)\)", flags)
    assert len(pinned) > 30 and len(of_flag) > 2, (pinned, of_flag)
    places = field_places("game_variant_validation.h", "s_game_variant", [row[0] for row in pinned] + ["flag." + row[0] for row in of_flag])
    if not places:
        raise Skip("no clang++")
    for name, part, least, most in pinned:
        for engine in engines[part] or tuple(measuring.OFFERED):
            ranges[engine, places[name]] = number(least), number(most)
    king_limits = re.findall(r"king_settings_verify\(&variant->king, (\w+), (\w+)\)", body)
    assert [(number(mask), number(limit)) for mask, limit in king_limits] == [(0x1f, 0x7fff), (0x7f, 2)]
    for engine, (_, limit) in zip((4, 7), king_limits):
        ranges[engine, 0xf4] = 0, number(limit)
    for name, least, most in of_flag:
        for engine in (1, 9):
            ranges[engine, places["flag." + name]] = number(least), number(most)
    lost = [(engine, hex(i)) for engine, own in measuring.OFFERED.items() for i in measuring.EVERY + own
            if measuring.FIELDS[i][0] != "bit" and (engine, measuring.FIELDS[i][1]) not in ranges]
    assert not lost, lost

    def faults(engine, puts):
        for word in puts.split():
            setting, value = (int(x, 16) for x in word.split("-"))
            field = measuring.FIELDS[setting]
            least, most = (0, 1) if field[0] == "bit" else ranges.get((engine, field[1]), (0, -1))
            if setting not in measuring.EVERY + measuring.OFFERED[engine] or not least <= value <= most:
                yield word
    assert list(faults(2, "57-3 57-4 2b-1 a-0 14-2")) == ["57-4", "2b-1", "14-2"] and list(faults(8, "4a-0 4a-8")) == ["4a-0"]
    seen = 0
    for path in sorted(glob.glob(os.path.join(HERE, "scripts", "*.txt"))):
        engine = None
        with open(path) as f:
            for line in f:
                row = re.search(r"\[0x3c (\d)/7\]: A on ", line)
                if row:
                    engine = (2, 4, 3, 7, 1, 9, 8)[int(row.group(1)) - 1]      # (the menus' order of the types)
                for puts in re.findall(r"\{variant puts ([^}]+)\}", line.split("#", 1)[-1] if line[:1] != "#" else ""):
                    seen += 1
                    bad = list(faults(engine, puts))
                    assert not bad, "%s: engine %s does not keep %s" % (os.path.basename(path), engine, " ".join(bad))
    assert seen > 20, seen


@check
def the_games_readings_are_where_the_source_keeps_them():
    """games.py's offsets against the source's records (clang, the console's layout) and its tables of what a setting's
    values give against the source's own code."""
    g = playing
    choices, starts = g.weapon_choices(ROOT), g.start_choices(ROOT)
    assert sorted(choices) == list(range(1, 19)) and choices[1] == -1, choices
    assert sorted(starts) == list(range(3, 21)) and sorted(starts.values()) == list(range(18)), starts
    with open(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp")) as f:
        text = f.read()

    def function(name):
        body = text[text.index("\n%s" % name):]
        return body[:body.index("\n}")]
    shield = function("real game_engine_get_maximum_shield(")
    shield = shield[shield.index("else\n\t\t{\n\t\t\tswitch (engine_options()->shield_mode)"):]
    scales = [float(x) for x in re.findall(r"result \*?= ([\d.]+)f;", shield)]
    assert scales == [g.SHIELDS[n] for n in range(3)] + [g.HANDICAPS[n] for n in range(4)], scales
    clang = shutil.which("clang++")
    if not clang:
        raise Skip("no clang++")
    page = "c_postgame_statistics_screen"
    records = {
        "game_engine_shared_rules": [
            ("offsetof(s_current_game, game_type)", g.STATE_AT), ("offsetof(s_current_game, simulation_mode)", g.MODE_AT),
            ("offsetof(s_current_game, difficulty)", g.DIFFICULTY),
            ("offsetof(s_current_game, map_path)", g.MAP_NAME),
            ("offsetof(s_current_game, mode_setting)", g.measuring.VARIANT_AT + g.measuring.FIELDS[0x28][1]),
            ("offsetof(s_game_engine_globals, round_state)", g.ROUND_STATE), ("offsetof(s_game_engine_globals, current_round_index)", g.ROUND_NUMBER),
            ("offsetof(s_engine_round_clock, start_time)", g.ROUND_BEGAN), ("offsetof(s_game_engine_globals, round_time)", g.CLOCK),
            ("offsetof(s_game_engine_globals, requested_round_state)", g.GOING), ("offsetof(s_game_engine_globals, engine_index) + 4", g.THINGS),
            ("offsetof(s_game_engine_globals, statborg.players)", g.SCORES), ("sizeof(s_statborg_player)", g.SCORE_SIZE),
            ("offsetof(s_game_engine_globals, statborg.teams)", g.TEAM_SCORES), ("sizeof(s_statborg_team)", g.TEAM_SCORE_SIZE),
            ("offsetof(s_engine_player, local_index)", g.PLAYER_LOCAL), ("offsetof(s_engine_player, unit_index)", g.PLAYER_UNIT),
            ("offsetof(s_engine_player, team)", g.PLAYER_TEAM), ("offsetof(s_engine_player, handicap)", g.PLAYER_HANDICAP),
            ("offsetof(s_engine_player, respawn_ticks)", g.PLAYER_WAIT), ("offsetof(s_engine_player, remaining_life_count)", g.PLAYER_LIVES),
            ("sizeof(s_engine_player)", g.PLAYER_SIZE), ("offsetof(s_multiplayer_globals_blocks, count)", g.WEAPONS_LISTED)],
        "postgame_statistics": [("offsetof(%s, tab_bar.focused)" % page, g.PAGE_AT)] + [
            ("offsetof(%s, tab%d)" % (page, i + 1), at) for i, at in enumerate(g.PAGES)],
        "hill_game_engine": [("offsetof(s_hill_move_state, hill_index)", g.HILL_AT), ("offsetof(s_hill_move_state, time_to_move)", g.HILL_AT + 4)],
        "hill_and_territories": [("offsetof(s_territories_state, neutralization_ticks)", g.TERRITORIES_AT), ("offsetof(s_territories_state, territory_count)", g.TERRITORIES_AT + 4)],
        "game_engine_shared_rules": [("offsetof(s_multiplayer_globals_data, paired_pickups)", g.EXTRAS[0]),
                           ("offsetof(s_multiplayer_globals_data, individual_pickup_references)", g.EXTRAS[1])],
        "new_hud_state_and_layouts": [("sizeof(s_hud_player_status)", g.HUD_SIZE)],
        "game_engine_team_lookup": [("offsetof(s_team_globals, object_count)", g.THINGS), ("offsetof(s_team_globals, objects)", g.THINGS + 4),
                           ("sizeof(s_game_engine_object_entry)", g.THING_SIZE)],
        "cutscene_state": [("offsetof(s_cutscene_globals, unknown18)", g.LINE_AT), ("offsetof(s_draw_string_globals, color)", 16),
                           ("offsetof(s_draw_string_globals, justification)", 12), ("offsetof(s_draw_string_globals, shadow)", g.TEXT_SIZE)],
        "weapons": [("offsetof(s_weapon, magazines) + 6", g.ROUNDS_AT), ("sizeof(s_weapon_magazine)", 0x10)],
        "game_state_memory": [("offsetof(s_game_state_globals, has_valid_save)", g.STORE_SAVED), ("offsetof(s_game_state_globals, time)", g.STORE_TIME)],
    }
    assert g.THINGS + 4 + g.THINGS_MOST * g.THING_SIZE <= g.GLOBALS_SIZE
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        for name, holds in records.items():
            src = os.path.join(d, name + "-records.cpp")
            with open(src, "w") as f:
                f.write('#include "%s"\n' % os.path.join(ROOT, "src", name + ".cpp"))
                f.writelines("typedef char h%d[(%s == 0x%x) ? 1 : -1];\n" % (i, what, at) for i, (what, at) in enumerate(holds))
            p = subprocess.run([
                clang, "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2", "-std=gnu++98",
                "-fsyntax-only", "-fms-extensions", "-fms-compatibility", "-fasm-blocks", "-Xclang", "-fno-wchar", "-fno-exceptions",
                "-fno-rtti", "-fmax-type-align=4", "-w", "-include", "port/compat/msvc.h", "-Iport/compat", "-Iport/platform",
                "-Iinclude", src], cwd=ROOT, capture_output=True, text=True)
            assert p.returncode == 0, (name, p.stderr[-2000:])


class PlayedGame(object):
    """A made-up lobby game for games.Rules: the options, the engine's globals and the players' records in one block of
    memory, and a clock of ticks. VARIANT gives settings; WRONG the ones the game does not keep to. GUEST: the copy of a
    guest, where the host's own fields stay as they were."""

    OPTIONS, ENGINE, POOL, DATA, SIZE = 0x1000, 0x3000, 0x4000, 0x5000, 0x8000
    most = 0        # how many players of a side may play at once (0: all)
    hurries = False     # whether a wait runs down while no place is free, too

    def __init__(self, engine, variant, players=2, teams=None, wrong=None, guest=False):
        self.guest = guest
        self.raw, self.tick, self.variant = bytearray(self.SIZE), 0, {0x0: 0, 0xa: 0, 0x10: 0, 0x11: 5, 0x12: 5}
        self.variant.update(variant)
        self.does = dict(self.variant)
        self.does.update(wrong or {})
        g = playing
        for i, name in enumerate((g.OPTIONS, g.ENGINE, g.PLAYERS)):
            self.put(0x100 + i * 4, "<I", (self.OPTIONS, self.ENGINE, self.POOL)[i])
        self.names = {g.OPTIONS: 0x100, g.ENGINE: 0x104, g.PLAYERS: 0x108}
        self.put(self.POOL + g.POOL_DATA, "<I", self.DATA)
        self.put(self.OPTIONS + g.STATE_AT, "<I", g.SHARED)
        self.put(self.OPTIONS + g.MODE_AT, "<b", g.GUEST if guest else 3)
        at = self.OPTIONS + measuring.VARIANT_AT
        self.put(at + measuring.ENGINE_AT, "<i", engine)
        for setting, value in self.variant.items():
            kind, field = measuring.FIELDS[setting][:2]
            if kind == "bit":
                old, = struct.unpack_from("<I", self.raw, at + field)
                self.put(at + field, "<I", old | bool(value) << measuring.FIELDS[setting][2])
            else:
                self.put(at + field, {"byte": "<B", "word": "<H", "long": "<i"}[kind], value)
        self.players, self.number, self.began, self.waits = players, 0, 0, {}
        self.lives, self.teams = {}, teams or list(range(players))
        for i in range(players):
            self.put(self.player(i), "<hH", 0x71 + i, 0)
            self.put(self.player(i) + g.PLAYER_LOCAL, "<h", i)
            self.put(self.player(i) + g.PLAYER_TEAM, "<b", teams[i] if teams else i)
        self.put(self.ENGINE + g.ROUND_STATE, "<h", 1)
        for i in range(7):      # (five of the map's seven places hold something; past them the table is zeros)
            self.put(self.ENGINE + measuring.STATES_AT + i * measuring.STATE_SIZE, "<i", 0x100 + i if i < 5 else -1)
        self.rules = g.Rules(self.names.get)
        self.round(0)

    def seek(self, at):
        self.at = at

    def read(self, size):
        return bytes(self.raw[self.at:self.at + size])

    def put(self, at, form, *values):
        struct.pack_into(form, self.raw, at, *values)

    def player(self, i):
        return self.DATA + i * playing.PLAYER_SIZE

    def round(self, number):
        g = playing
        self.put(self.ENGINE + g.ROUND_NUMBER, "<H", number)
        if number:
            self.run(1)         # (a second in which the round has its number and still the start of the one before)
        self.put(self.ENGINE + g.ROUND_BEGAN, "<i", self.tick)
        self.number, self.began, self.waits = number, self.tick, {}
        self.put(self.ENGINE + g.GOING, "<i", 1)
        self.put(self.ENGINE + g.ROUND_STATE, "<h", 1)
        for i in range(self.players):
            self.lives[i] = self.does[0x10] or -1
            self.put(self.player(i) + g.PLAYER_UNIT, "<i", 0x10 + i)
            self.put(self.player(i) + g.PLAYER_WAIT, "<i", 0)
            self.spend(i)

    def spend(self, i):
        if self.lives[i] > 0:
            self.lives[i] -= 1
        self.put(self.player(i) + playing.PLAYER_LIVES, "<h", self.lives[i])

    def run(self, seconds):
        for _ in range(int(seconds * playing.TICKS)):
            self.tick += 1
            gone = (self.tick - self.began) // 30
            self.put(self.ENGINE + playing.CLOCK, "<h", self.does[0xa] - gone if self.does[0xa] else gone)
            for i in list(self.waits):      # (in the order they died)
                side = [n for n in range(self.players) if self.teams[n] == self.teams[i]]
                ahead = [n for n in list(self.waits)[:list(self.waits).index(i)] if n in side]
                free = not self.most or len([n for n in side if n not in self.waits]) + len(ahead) < self.most
                self.waits[i] -= bool(free or self.hurries and self.waits[i] > 1)
                self.put(self.player(i) + playing.PLAYER_WAIT, "<i", self.waits[i])
                if not self.waits[i]:
                    del self.waits[i]
                    if self.lives[i]:
                        self.put(self.player(i) + playing.PLAYER_UNIT, "<i", 0x20 + i)
                        self.spend(i)
            if self.tick % 3 == 0:
                self.rules.look(self, self.tick)

    def dies(self, i, own=False, score=None):
        g = playing
        self.put(self.player(i) + g.PLAYER_UNIT, "<i", -1)
        if not self.guest:
            self.put(self.player(i) + g.PLAYER_DIED, "<i", self.tick - self.began)
        wait = max(self.does[0x11] + (self.does[0x12] if own else 0), 1) * 30
        if self.does.get(0x19) == 0:
            wait = min([n for k, n in self.waits.items() if self.teams[k] == self.teams[i] and n >= 30] + [wait])
        elif self.does.get(0x19) == 1:
            wait = next(n for n in range(30, 9999) if (self.tick - self.began + n) % (self.does[0x11] * 30) == 0)
        self.waits[i] = wait
        self.put(self.player(i) + g.PLAYER_WAIT, "<i", self.waits[i])
        self.run(0.2)
        if own:
            self.rules.suicide(i, self.tick)
        if score is not None:
            self.put(self.ENGINE + g.SCORES + score * g.SCORE_SIZE, "<h", 1)

    def over(self, last=True):
        if not self.guest:
            self.put(self.ENGINE + playing.GOING, "<i", 2)
        self.put(self.ENGINE + playing.ROUND_STATE, "<h", 2)
        self.put(self.OPTIONS + playing.FINISH_FLAG, "<B", last)
        self.run(0.2)

    def wrongs(self, why):
        return [v[0] for v in playing.judge_end(self.rules.games[-1], why) if not v[3]]


@check
def a_running_game_shows_what_its_variant_sets():
    """{game holds NAME} on a made-up game: each thing the variant sets is found right when the game has it so, and is
    named, and it alone, when the game has it another way. (The map's places need a map: the runs have those.)"""
    g, m = playing, measuring

    def held(engine, variant, change=lambda game: None, teams=None, handicaps=(0, 2), shields=(1.0, 0.5), hidden=0.0,
             grenades=2, sensor=1, waits=None):
        game = PlayedGame(engine, {0x13: 0, 0x14: 1, 0x15: 0, 0x58: 1} | variant, teams=teams)
        headers, units, huds = 0x6000 + 0x1c00, 0x7000, 0x200
        game.names.update({m.OBJECTS: 0x110, g.HUDS: huds, m.MAP_GLOBALS: 0x114, m.SCENARIO: 0x118})
        game.put(0x110, "<I", 0x120)
        game.put(0x120 + g.POOL_DATA, "<I", headers)
        for i in range(2):
            unit = units + i * 0x400
            game.put(headers + (0x10 + i) * m.HEADER_SIZE + 8, "<I", unit)
            game.put(unit + m.UNIT_LIFE, "<ff", 1.0, shields[i])
            game.put(unit + g.UNIT_CAMOUFLAGE, "<f", hidden)
            game.put(unit + m.UNIT_WEAPONS, "<4i", -1, -1, -1, -1)
            game.put(unit + m.UNIT_GRENADES, "<BB", grenades, 0)
            game.put(game.player(i) + g.PLAYER_HANDICAP, "<B", handicaps[i])
            game.put(huds + i * g.HUD_SIZE + g.HUD_SENSOR, "<B", sensor)
        game.run(3)
        change(game)
        probe = m.Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.tick = game, game.tick
        said = g.judge_level(probe, g.read(game, game.names.get), g.weapon_choices(ROOT))
        assert g.grown(probe) != bool(waits), (engine, variant, shields, hidden)
        return [what for what, _, _, right in said if not right]
    assert held(2, {}) == [], held(2, {})
    assert held(2, {}, shields=(1.0, 1.0)) == ["shields"] and held(2, {0x13: 1}, shields=(0.0, 0.0)) == []
    assert held(2, {0x13: 2}, shields=(3.0, 1.5)) == [] and held(2, {0x13: 1}) == ["shields"]
    assert held(2, {0x14: 0}) == ["motion sensor"] and held(2, {0x14: 0}, sensor=0) == []
    assert held(2, {0x15: 1}) == ["camouflage"] and held(2, {0x15: 1}, hidden=1.0) == []
    assert held(2, {0x58: 0}) == ["grenades"] and held(2, {0x58: 0}, grenades=0) == []
    assert held(2, {0x5b: 1}, teams=(0, 1)) == [] and held(2, {}, teams=(0, 0)) == ["teams"]
    assert held(2, {0x10: 3}, lambda game: game.put(game.player(1) + g.PLAYER_LIVES, "<h", 5)) == ["lives"]
    assert held(2, {0xa: 60}, lambda game: game.put(game.ENGINE + g.CLOCK, "<h", 30)) == ["the clock"]
    own = PlayedGame.ENGINE + g.OWN_AT
    one = {0x47: 1, 0x48: 0, 0x49: 1}
    assert held(7, one, lambda game: game.put(own, "<H", 1), shields=(3.0, 0.5)) == []
    assert held(7, one, lambda game: game.put(own, "<H", 1), waits=True) == ["shields"]
    hides = one | {0x48: 1}         # (both come up over some seconds, and the look waits for them)
    assert held(7, hides, lambda game: game.put(own, "<H", 1), shields=(3.0, 0.5), waits=True, hidden=0.3) == ["camouflage"]
    assert held(7, one, waits=True) == ["juggernaut"]
    waits = {0x4a: 3, 0x62: 7, 0x63: 9}
    assert [bool(g.has_teams({0x5b: bit}, engine)) for bit, engine in ((1, 2), (0, 2), (0, 8), (0, 1), (1, 7))] == [
        True, False, True, True, False]
    assert held(8, waits, lambda game: game.put(own + g.TERRITORIES_AT, "<3H", 210, 270, 3)) == []
    assert held(8, waits, lambda game: game.put(own + g.TERRITORIES_AT, "<3H", 210, 30, 3)) == ["territories"]
    assert held(4, {0x28: 15}, lambda game: game.put(own + g.HILL_AT, "<ii", 1, 400)) == []
    assert held(4, {0x28: 15}, lambda game: game.put(own + g.HILL_AT, "<ii", 1, 900)) == ["the hill"]

    def things(*sides):
        def put(game):
            game.put(PlayedGame.ENGINE + g.THINGS, "<I", len(sides) + 1)
            game.put(PlayedGame.ENGINE + g.THINGS + 4, "<ih", -1, 5)          # (one that is not in the level)
            for i, side in enumerate(sides):
                game.put(PlayedGame.ENGINE + g.THINGS + 4 + (i + 1) * g.THING_SIZE, "<ih", 0x30000 + i, side)
        return put
    assert held(3, {0x2b: 3}, things(0, 1, 2)) == [] and held(3, {0x2b: 3}, things(0)) == ["balls"]
    for engine, setting, what in ((1, 0x32, "flags"), (9, 0x3b, "bombs")):
        for sides, value in (((0, 1), 0), ((1,), 1), ((8,), 2)):
            for asked in (0, 1, 2):
                wrong = held(engine, {setting: asked, 0x5b: 1}, things(*sides), teams=(0, 1))
                assert wrong == ([] if asked == value else [what]), (engine, sides, asked, wrong)
    # (one side alone: its flag stands there, and nobody has a bomb for it)
    alone = {0x32: 1, 0x3b: 1, 0x5b: 1}
    assert [held(1, alone, things(*sides), teams=(0, 0)) for sides in ((0,), ())] == [[], ["flags"]]
    assert [held(9, alone, things(*sides), teams=(0, 0)) for sides in ((), (0,))] == [[], ["bombs"]]

    # what stands at the map's places: a made-up rules' list of four weapons (tags 0 to 3), grenades 10 and 11,
    # camouflage 12, overshield 13; a thing the rules do not name (20) always stands
    def stands(values, *places):
        level, was = g.Level, dict((n, getattr(g.Level, n)) for n in ("listed", "extras", "places"))
        try:
            level.listed, level.extras = lambda self: [0, 1, 2, 3], lambda self: [[10, 11], [12, 13]]
            level.places = lambda self, kinds: [[kind, 30, names, there, wait, i] for i, (kind, names, there, wait) in enumerate(places)]
            return held(2, {0x53: 0, 0x54: 1, 0x55: 1, 0x56: 1, 0x57: 0, 0x59: 0, 0x5e: 0} | values)
        finally:
            for name, one in was.items():
                setattr(level, name, one)
    full = (9, [10], 10, 0), (8, [12], 12, 0), (8, [13], 13, 0), (9, [20], 20, 0)
    empty = tuple((kind, names, None if names != [20] else 20, 0) for kind, names, _, _ in full)
    every = ["grenades on the map", "overshields on the map", "camouflage on the map"]
    none = {0x54: 0, 0x55: 0, 0x56: 0}
    assert stands({}, *full) == [] and stands(none, *empty) == [], (stands({}, *full), stands(none, *empty))
    assert stands({}, *empty) == every and stands(none, *full) == every
    assert stands({0x13: 1, 0x54: 1}, *full)[-1:] == every[1:2]       # (without shields there are no overshields)
    assert stands({0x56: 0}, (9, [10, 20], 20, 0)) == [] == stands({0x56: 0}, (9, [10, 20], None, 0))
    # (an empty place counts its wait down from the round's begin, and over again; three seconds are over here)
    assert stands({0x53: 1}, (0, [1], None, 27)) == [] and stands({0x53: 1}, (0, [1], None, 12)) == ["weapon respawn"]

@check
def a_player_is_held_to_its_speed_and_rounds():
    """{game runs N} and {game fires N} on a made-up game: a juggernaut's speed is measured against that of the player
    before it, and its weapon is loaded again with nothing left over with setting 0x46, not without it."""
    g, m = playing, measuring

    def said(verb, engine, variant, quick=1.0, spends=True, kept=None, free=False, late=0, old=0):
        game = PlayedGame(engine, {0x46: 0, 0x60: 1} | variant)
        headers, unit, weapon = 0x7c00, 0x7000, 0x7400
        game.names.update({m.OBJECTS: 0x110})
        game.put(0x110, "<I", 0x120)
        game.put(0x120 + g.POOL_DATA, "<I", headers)
        for number, at in ((0x10, unit), (0x12, weapon)):
            game.put(headers + number * m.HEADER_SIZE + 8, "<I", at)
        game.put(unit + m.UNIT_WEAPONS, "<4i", 0x12, -1, -1, -1)
        game.put(game.ENGINE + g.OWN_AT, "<H", 1)
        rounds, lines, place, down = [90, 20], [], 0.0, set()
        probe = m.Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.tick, probe.pad_line, probe.kept = game, 0, lines.append, {} if kept is None else kept
        steps = {"runs": g.runs, "fires": g.fires}[verb](probe, 8 if verb == "runs" else 20)
        wait, gone = lambda: True, [0]
        if late:        # (the game has gone on by some ticks when the place is read, more at one look than at another)
            probe.clock = lambda: probe.tick + gone[0]
        for tick in range(2000):
            probe.tick = tick
            down = {line.split()[0] for line in lines[-1:]} if verb == "runs" else set(lines[-1:])
            game.put(weapon + g.ROUNDS_AT, "<2h", *rounds)
            gone[0] = late * (tick // 10 % 2) - old * (tick == 40)      # (OLD: one place is some ticks old)
            game.put(unit + g.UNIT_PLACE, "<3f", place + gone[0] * quick * 2.25 / 30, 0.0, 0.0)
            if wait():
                try:
                    wait = next(steps)
                except StopIteration:
                    break
            place += quick * 2.25 / 30
            if any(line.startswith("down") for line in down) and tick % 3 == 0:
                rounds[1] -= rounds[1] > 0
                if not rounds[1] and (rounds[0] or free):
                    rounds = [max(rounds[0] - 30 * spends, 0), 20]
        assert probe.results and "stick left 0 0" in lines or verb == "fires" and lines[-1].startswith("up"), lines
        return m.wrongs(probe.results)
    feet, player_at = g.feet, g.player_at
    try:
        g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
        g.player_at = lambda probe: 0
        for variant, engine, spends, free, right in (
                ({}, 3, True, False, True), ({}, 3, False, False, False), ({}, 7, True, False, True), ({}, 7, False, False, False),
                ({0x46: 1}, 7, True, True, True), ({0x46: 1}, 7, True, False, False)):
            wrong = said("fires", engine, variant, spends=spends, free=free)
            assert (not wrong) == right, (variant, engine, spends, free, wrong)
        kept = {}
        assert not said("runs", 3, {}, kept=kept) and not said("runs", 7, {0x60: 2}, 1.5, kept=kept)
        assert not said("runs", 7, {0x60: 0}, 0.75, kept=kept) and not said("runs", 7, {0x60: 1}, kept=kept)
        assert said("runs", 7, {0x60: 2}, kept=kept) and said("runs", 7, {0x60: 0}, 1.5, kept=kept)
        assert not said("runs", 3, {}, kept=kept, late=3) and not said("runs", 7, {0x60: 2}, 1.5, kept=kept, late=3)
        assert not said("runs", 3, {}, kept=kept, old=2) and not said("runs", 7, {0x60: 2}, 1.5, kept=kept, old=2)

        def shot(kept, takes, variant={}, carrier=None, wall=False):
            """{game hits 6}: the other player comes from ahead, and each press of the trigger takes TAKES of its shields;
            or each strike, when the CARRIER of a ball is the one that is asked (0). A WALL is between the two until the
            player turns away once."""
            game = PlayedGame(2 if carrier is None else 3, {0x68: 0, 0x69: 0, 0x2c: 1, 0x66: 0} | variant)
            if carrier is not None:
                game.put(game.ENGINE + g.THINGS, "<Iihxxii", 1, 0x12, -1, 0x10 + carrier, 0x710000 + carrier)
            headers, units, shield, lines = 0x7c00, 0x7000, 3.0, []
            game.names.update({m.OBJECTS: 0x110})
            game.put(0x110, "<I", 0x120)
            game.put(0x120 + g.POOL_DATA, "<I", headers)
            for i in (0, 1):
                game.put(headers + (0x10 + i) * m.HEADER_SIZE + 8, "<I", units + i * 0x400)
                game.put(units + i * 0x400 + m.UNIT_WEAPONS, "<4i", -1, -1, -1, -1)
                game.put(units + i * 0x400 + g.UNIT_PLACE, "<3f", 5.0 * i, 0.0, 0.0)
            probe = m.Probe(None, game.names.get, lambda mem: None)
            probe.mem, probe.tick, probe.kept = game, 0, kept
            walked = set()

            def pad_line(text, pad=None):
                lines.append(text)
                if text.startswith("stick") and not text.endswith(" 0 0"):
                    walked.add(pad)
                if not pad and re.match(r"stick right -?(0\.[4-9]|1)", text):
                    away.append(probe.tick)
            away = []
            probe.pad_line = pad_line
            probe.control = lambda pad=None: (0x10, 0.0, 0.0, 0.0, 0.0, False)
            steps, wait, fired = g.kills(probe, 6, hits=True), lambda: True, 0
            for tick in range(1500):
                probe.tick, probe.now = tick, tick / 30.0
                far = max(5.0 - tick / 60.0, 1.0 if carrier == 0 else 1.5)       # (the two come together)
                game.put(units + 0x400 + g.UNIT_PLACE, "<3f", far, 0.0, 0.0)
                presses = sum(line.startswith("down") if carrier != 0 else line == "tap %s" % m.BUTTONS[4] for line in lines)
                assert carrier != 0 or not any(line.startswith("down") for line in lines), lines
                assert not presses or far < 3, far
                shield, fired = shield - (0 if wall and not away else takes) * (presses - fired), presses
                game.put(units + 0x400 + m.UNIT_LIFE, "<ff", 1.0, shield)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
            assert (carrier == 0 or bool(away) == wall) and (1 in walked) == (carrier != 1), (away, walked)
            return m.wrongs(probe.results)
        kept, most = {}, m.PROBE_MOST
        # (a measurement in which nothing came through goes wrong itself, and is no measure for the next)
        m.PROBE_MOST = 45.0
        try:
            assert shot(kept, 0.0, wall=True) and "a shot" not in kept, kept
        finally:
            m.PROBE_MOST = most
        assert not shot(kept, 0.08) and not shot(kept, 0.08, wall=True) and not shot(kept, 0.12, {0x68: 1}) and not shot(kept, 0.04, {0x69: 1}), kept
        assert not shot(kept, 0.06, {0x68: 1, 0x69: 1}) and shot(kept, 0.08, {0x68: 1}) and shot(kept, 0.08, {0x69: 1})
        # a carrier takes half as much with its type's setting, and its strikes take 1.5 times as much with the harm at 0
        assert not shot(kept, 0.04, {0x66: 1}, carrier=1) and shot(kept, 0.08, {0x66: 1}, carrier=1)
        assert not shot(kept, 0.08, {0x2c: 0}, carrier=1) and shot(kept, 0.04, carrier=1)
        assert not shot(kept, 0.3, {0x2c: 0}, carrier=0) and not shot(kept, 0.2, carrier=0) and shot(kept, 0.3, carrier=0)
    finally:
        g.feet, g.player_at = feet, player_at


@check
def the_hills_points_go_to_whom_its_settings_say():
    """{game stands N}: a player that walks into a made-up hill, in a game that keeps to the hill's settings and in ones
    that do not. The points are counted as hill_update_scores counts them, tick by tick, on teams and without."""
    g, m = playing, measuring
    for teams, inside, contested, each, wants in (
            (None, (0,), 1, 0, [((0,), 9), ((1,), 0)]), (None, (0, 1), 1, 0, [((0,), 0), ((1,), 0)]),
            (None, (0, 1), 0, 0, [((0,), 9), ((1,), 9)]), ([0, 0], (0, 1), 1, 0, [((0, 1), 9)]),
            ([0, 0], (0, 1), 1, 1, [((0,), 9), ((1,), 9)]), ([0, 1], (0, 1), 1, 1, [((0,), 0), ((1,), 0)]),
            ([0, 1], (0, 1), 0, 0, [((0,), 9), ((1,), 9)])):
        sides = dict(enumerate(teams or (0, 1)))
        assert g.hill_points({0x26: contested, 0x27: each}, bool(teams), sides, inside, 9) == wants, (teams, inside, contested, each)
    with open(os.path.join(ROOT, "src", "hill_and_territories.cpp")) as f:
        source = f.read()
    rule = source[source.index("void hill_update_scores()\n{"):]
    assert rule.index("engine_flags & 1") < rule.index("((teams - 1) & teams)") < rule.index("!(g_current_game->engine_flags & 2)")
    hidden, before = {}, (g.feet, g.player_at, g.Level)

    class Level:
        """Who is hidden, and where the players are: the first walks to the middle of the hill."""
        def __init__(self, probe):
            self.at = probe

        def carried(self, unit):
            return (1.0, hidden["shows"], [0, 0], [], (max(0.0, 9 - self.at.tick / 10.0), 0.0, 0.0))
    try:
        g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
        g.player_at, g.Level = lambda probe, pad=None: 0, Level
        for setting, does, shows, wrong in (({}, {}, 0.0, []), ({0x26: 1}, {}, 0.0, []), ({0x26: 1}, {0x26: 0}, 0.0, ["the hill's points"]),
                                            ({0x65: 1}, {}, 1.0, []), ({0x65: 1}, {}, 0.0, ["camouflage in the hill"]),
                                            ({}, {}, 1.0, ["camouflage in the hill"]), ({0x5b: 1}, {}, 0.0, []),
                                            ({0x5b: 1, 0x27: 1}, {}, 0.0, []), ({0x5b: 1}, {0x27: 1}, 0.0, ["the hill's points"])):
            values = {0x26: 0, 0x27: 0, 0x65: 0, 0x5b: 0, **setting}
            keeps = {**values, **does}
            game, lines, hidden["shows"] = PlayedGame(4, values, teams=[0, 0] if values[0x5b] else None), [], shows
            game.put(game.ENGINE + g.OWN_AT + g.HILL_MIDDLE, "<4f", 0.0, 0.0, 0.0, 3.0)
            probe = m.Probe(None, game.names.get, lambda mem: None)
            probe.mem, probe.pad_line, probe.control = game, lambda text, pad=None: lines.append(text), lambda pad=None: (1, math.pi, 0.0)
            ticks, scores, steps, wait = [0, 0], [0, 0], g.stands(probe, 9), lambda: True
            for tick in range(2000):
                probe.tick, probe.now, game.tick = tick, tick / 30.0, tick
                # (the second player has stood in the hill all the time)
                ticks = [ticks[0] + 1 if max(0.0, 9 - tick / 10.0) < 3 else 0, ticks[1] + 1]
                sides = [i for i in (0, 1) if ticks[i]]
                teams = keeps[0x5b]
                if tick % 30 == 0 and (teams or not (keeps[0x26] and len(sides) > 1)):
                    for i in sides if keeps[0x27] or not teams else [max(sides, key=lambda i: ticks[i])]:
                        scores[i] += 1
                        if teams and not keeps[0x27]:
                            ticks[i] = 1
                for i in (0, 1):
                    game.put(game.player(i) + g.PLAYER_INSIDE, "<h", ticks[i] % 30000)
                    game.put(game.ENGINE + g.SCORES + i * g.SCORE_SIZE, "<h", scores[i])
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
            assert probe.results and [w.split(",")[0] for w in m.wrongs(probe.results)] == wrong, (setting, does, shows, probe.results)
            assert lines[-1] == "stick right 0 0", lines[-3:]
    finally:
        g.feet, g.player_at, g.Level = before


@check
def a_vehicle_driven_away_is_replaced_by_the_games_rule():
    """{game drives N}: when the next vehicle must come, by the wait, by who is near and by how long the old one was left
    behind; and a place read out of a stand-in's memory, against the source."""
    g, m = playing, measuring
    for wait, begun, off, free, left, due in ((50, 300, True, 900, 0, 1800), (50, 300, True, 2400, 0, 2400), (25, 300, True, 900, 0, 1050),
                                              (50, 300, True, 900, 10, 1230), (50, 300, False, 900, 10, 1800), (-1, None, True, 900, 10, None),
                                              (50, None, True, 900, 10, 1230), (50, None, True, 900, 0, None)):
        assert g.comes_back(wait, begun, off, free, left) == due, (wait, begun, off, free, left)
    mem, names = FakeMemory(0x4000), {g.ENGINE: 0x10, m.SCENARIO: 0x14, m.OBJECTS: 0x18, m.MAP_GLOBALS: 0x1c}
    level = types.SimpleNamespace(mem=mem, at=names.get, objects=0x3000)
    level.object = lambda index: g.word(mem, level.objects + (index & 0xffff) * m.HEADER_SIZE + 8) if index != -1 else None
    mem.put(0x10, 0x100), mem.put(0x14, 0x1000), mem.put(0x1000 + m.PLACES, 3), mem.put(0x1000 + m.PLACES + 4, 0x2000)
    place, state = 0x2000 + 2 * m.PLACE_SIZE, 0x100 + m.STATES_AT + 2 * m.STATE_SIZE
    mem.put(place, 2, 1), mem.put(place + g.PLACE_LEFT, 40, 2), mem.put(place + g.PLACE_LEFT + 2, 1, 2)
    mem.data[place + g.PLACE_AT:place + g.PLACE_AT + 12] = struct.pack("<3f", 1.0, 2.0, 3.0)
    mem.put(state, 0x70005), mem.put(state + 4, 29, 2), mem.put(state + 6, 4, 2)
    mem.put(0x3000 + 5 * m.HEADER_SIZE, 7, 2), mem.put(0x3000 + 5 * m.HEADER_SIZE + 8, 0x3800), mem.put(0x3800 + g.OBJECT_CARRIER, 0x90006)
    one = g.Vehicle(level, 2)
    assert (one.goes, one.left, one.missed, one.home, one.first, one.now()) == (True, 40, 1, (1.0, 2.0, 3.0), 0x70005, (0x70005, 29, 4))
    assert g.is_there(level, 0x70005) and not g.is_there(level, 0x80005) and not g.is_there(level, -1)
    assert g.sits_in(level, 0x70005) == 0x90006 and g.sits_in(level, -1) == -1 and g.seat_of(level, -1) is None
    mem.put(0x3000 + 6 * m.HEADER_SIZE + 8, 0x3a00)
    for at, seat in ((0x248, "driver"), (0x24c, "gunner"), (0x3fc, "passenger")):
        mem.put(0x3a00 + 0x248, 0x10001), mem.put(0x3a00 + 0x24c, 0x20002), mem.put(0x3a00 + at, 0x70005)
        assert g.seat_of(level, 0x70005) == seat, seat
    with open(os.path.join(ROOT, "src", "actor_lifecycle.cpp")) as f:
        crew = f.read()
    for at, seat in ((0x248, "driver_index"), (0x24c, "gunner_index")):
        assert re.search(r"if \((\*\(long \*\)\(\w+ \+ 0x%x\)|\w+->%s) == actor->unit_index\)" % (at, seat), crew), seat
    with open(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp")) as f:
        code = f.read()
    code = code[code.index("void __stdcall game_engine_update_map_items("):]
    for words in ("distance_squared > 100.0f", "distance_squared > 1.0f", "*(real *)(preset + 0x%x)" % g.NEAR_BY, "+ 0x%x);" % g.NEAR_RULES,
                  "abandoned_time > *(short *)(placement + 0x%x)" % g.PLACE_LEFT, "switch (*(short *)(placement + 0x%x))" % (g.PLACE_LEFT + 2),
                  "(point3f *)(placement + 0x%x)" % g.PLACE_AT, "(placement[0] & 2)", "case 2: delay >>= 1;"):
        assert words in code[:7000], words


@check
def a_flag_that_lies_about_goes_home_by_its_settings():
    """{game drops N} and {game returns N}: a made-up flag that a touch sends home, or that waits for its time, and ones that do
    not keep to the settings. The first player, of the flag's side, walks to it; the second has it and lets it fall."""
    g, m, FLAG, MINE = playing, measuring, 0x10001, 0
    before = {n: getattr(g, n) for n in ("Level", "feet", "player_at")}
    where = {"me": 0.0, "flag": 0.0, "ahead": 0.0, "to": 1, "tap": False}

    class Level:
        def __init__(self, probe):
            pass

        def carried(self, unit):
            return (1.0, 0.0, [0, 0], [], (where["me"], 0.0, 0.0))

        def place(self, index):
            return (where["flag"], 0.0, 0.0)

        def object(self, index):
            return 0x7800

    def line(text, pad=None):
        words = text.split()
        if words[:2] == ["stick", "left"]:
            where["ahead"] = float(words[3])
        where["tap"] = where["tap"] or words[0] == "tap" and words[1] == m.BUTTONS[7]

    def play(steps, probe, game, touch, seconds, carried, holds=False):
        """The step's results, in a game in which a TOUCH sends the flag home or not and it lies so many SECONDS."""
        wait, left, away = lambda: True, seconds, True
        for tick in range(6000):
            probe.tick = game.tick = tick
            probe.now = tick / 30.0
            where["me"] += where["to"] * where["ahead"] * 0.075
            game.put(0x7800 + g.UNIT_PLACE, "<3f", where["me"], 0.0, 0.0)
            if carried:
                where["flag"] = where["me"]
            if where["tap"] and carried and not holds:
                carried, where["fell"] = False, where["me"]
            if away and not carried and tick % 30 == 29:
                left -= 1
            if away and (left <= 0 or touch and where["to"] > 0 and abs(where["me"] - where["flag"]) < 1):
                away = False
            at = game.ENGINE + g.OWN_AT
            game.put(at + g.FLAG_STATE + MINE, "<B", int(away)), game.put(at + g.FLAG_SECONDS + 2 * MINE, "<h", left if away and not carried else -1)
            game.put(game.ENGINE + g.THINGS, "<I", 1), game.put(game.ENGINE + g.THINGS + 4, "<ih2xii", FLAG, MINE, 0, 0 if carried else -1)
            if wait():
                try:
                    wait = next(steps)
                except StopIteration:
                    break
        return [w.split(",")[0] for w in m.wrongs(probe.results)], probe.results
    try:
        g.Level, g.player_at = Level, lambda probe, pad=None: 0
        g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
        for drop, asks, does, touch, holds, wrong in (
                (False, {0x34: 1, 0x36: 60}, 60, True, False, []), (False, {0x34: 0, 0x36: 30}, 30, False, False, []),
                (False, {0x34: 1, 0x36: 60}, 60, False, False, ["a touch of its own side"]),
                (False, {0x34: 0, 0x36: 60}, 60, True, False, ["a touch of its own side", "its way home"]),
                (True, {0x34: 0, 0x36: 30}, 30, False, False, []), (True, {0x34: 0, 0x36: 30}, 50, False, False, ["its way home"]),
                (True, {0x34: 0, 0x36: 30}, 30, False, True, ["the flag", "its way home", "the player"])):
            game = PlayedGame(1, asks, teams=[MINE, 1])
            probe = m.Probe(None, game.names.get, lambda mem: None)
            probe.mem, probe.pad_line, probe.control = game, line, lambda pad=None: (1, math.pi if where["to"] < 0 else 0.0, 0.0)
            where.update(me=0.1 if drop else -8.0, flag=0.0, ahead=0.0, to=1, tap=False)
            found, results = play((g.drops if drop else g.returns)(probe, 6 if drop else 4), probe, game, touch, does, drop, holds)
            assert results and found == wrong, (drop, asks, does, touch, holds, results)
            assert not drop or holds or where["fell"] - 0.1 >= g.IN_THE_OPEN, where
    finally:
        for name, value in before.items():
            setattr(g, name, value)
    with open(os.path.join(ROOT, "src", "ctf_assault.cpp")) as f:
        code = f.read()
    assert "g->d[slot] = ctf_options()->return_time;" in code and "*(dword const *)((byte const *)ctf_options() + 0x%x)" % (
        m.VARIANT_AT + m.FIELDS[0x36][1]) in code
    with open(os.path.join(ROOT, "src", "player_lifecycle.cpp")) as f:
        assert re.search(r"->cannot_be_stowed\)\)\s*\{[^}]*if \(action->buttons & 0x4010000\)\s*player_drop_hand_weapon\(player_index, true\);", f.read())
    with open(os.path.join(ROOT, "src", "player_control_gamepad_input.cpp")) as f:
        assert re.search(r"SET_FLAG\(\w+->action_buttons, 16, \w+\[7\] != 0\);", f.read())


class MadeUpRoad:
    """A made-up level with one vehicle at its place and one player, for the steps that go to it: the player walks and drives
    where the runner's sticks say, and the place counts as game_engine_update_map_items does. WAIT is what the game does with
    the place's 20 seconds; STAYS keeps the old vehicle there after the next has come; BARS keeps the player out. With LEFT the
    place does not miss a vehicle that is moved, only one that has stood left behind for so many seconds."""

    def __init__(self, engine, variant, wait=20, stays=False, bars=False, left=0, goes_after=None, wall=False):
        self.wall = wall        # (between the player and the vehicle)
        self.alone, self.goes_after = 0, left if goes_after is None else goes_after
        self.wait, self.stays, self.bars, self.sits, self.ahead, self.near = wait, stays, bars, False, 0.0, 6.0
        self.me, self.car, self.home, self.count, self.held, self.first = [8.0, 0.0], [0.0, 0.0], (0.0, 0.0, 0.0), 0, None, 0x10001
        self.objects = {0x10001: self.car}
        self.game = PlayedGame(engine, variant, players=1)
        self.probe = probe = measuring.Probe(None, self.game.names.get, lambda mem: None)
        self.mem, self.at, self.rules, self.goes, self.left, self.missed, self.index = self.game, self.game.names.get, 0x200, True, left, int(left > 0), 3
        self.game.put(0x200 + playing.NEAR_RULES, "<I", 0xa00), self.game.put(0xa00 + playing.NEAR_BY, "<f", self.near)
        probe.mem, probe.pad_line, probe.control = self.game, self.line, lambda pad=None: (1, 0.0, 0.0)

    def line(self, text, pad=None):
        words = text.split()
        if words[0] == "stick" and words[1] == "left":
            self.ahead = float(words[3])
        elif words[0] == "down":
            self.held = self.probe.tick
        elif words[0] == "up" and self.held is not None and self.probe.tick - self.held >= 15:
            self.held = None
            if self.sits:
                self.sits, self.me = False, [self.car[0] + 2, 0.0]
            elif not self.bars and abs(self.me[0] - self.car[0]) < 3:
                self.sits = True

    def step(self, tick):
        """One tick of the made-up level."""
        way = 1 if self.sits or self.me[0] > self.car[0] and abs(self.car[0]) > 5 else -1       # (away with it, and away from it)
        body = self.car if self.sits else self.me
        body[0] += way * self.ahead * (0.3 if self.sits else 0.08)
        if self.sits:
            self.me = list(self.car)
        elif self.wall:
            self.me[0] = max(self.me[0], 6.0)
        if tick % 30:
            return
        off = abs(self.car[0]) if self.first in self.objects and self.objects[self.first] is self.car else 0
        if self.missed:
            near = self.sits or abs(self.me[0] - self.car[0]) < self.near or off <= 10
            self.alone = 0 if near else self.alone + 1
            if self.wait >= 0 and self.alone > self.goes_after:
                self.count, self.alone = 1, 0
        elif self.count == 0 and off > 1:
            self.count = self.wait
        if self.count > 0:
            self.count -= 1
            if self.count == 0 and (self.sits or abs(self.me[0] - self.car[0]) < self.near):
                self.count = 1
            elif self.count == 0:
                if not self.stays:
                    self.objects.pop(self.first)
                self.first = 0x20002
                self.objects[self.first] = [0.0, 0.0]

    # what games.Level and games.Vehicle give
    def carried(self, unit):
        return (1.0, 0.0, [0, 0], [], (self.me[0], self.me[1], 0.0))

    def place(self, index):
        return tuple(self.objects[index]) + (0.0,) if index in self.objects else None

    def places(self, kinds):
        return [[1, 20, [], 5, self.count, 3]] if self.probe.tick > 45 else []         # (the game's first moments have none)

    def is_one(self):
        return True

    def now(self):
        return self.first, self.count, 0

    def play(self, steps):
        """The step's results, and how many ticks it took."""
        g, wait, before = playing, lambda: True, {n: getattr(playing, n) for n in (
            "Level", "Vehicle", "is_there", "sits_in", "seat_of", "feet", "player_at", "carries", "offered")}

        class Stood:
            """The vehicle as it stood when the step first looked."""
            def __init__(this, level, index):
                this.first, this.home = self.first, self.home
                for name in ("goes", "left", "missed", "index", "is_one", "now"):
                    setattr(this, name, getattr(self, name))
        g.Level, g.Vehicle, g.is_there = lambda probe: self, Stood, lambda level, index: index in self.objects
        g.sits_in, g.seat_of = lambda level, unit: 0x10001 if self.sits else -1, lambda level, unit: "driver" if self.sits else None
        g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
        g.player_at, g.carries = lambda probe, pad=None: 0, lambda got, player: True
        g.offered = lambda probe, level: (0x10001, not self.bars) if not self.sits and abs(self.me[0] - self.car[0]) < 3 else None
        g.Walker, walker = type("Walker", (g.Walker,), {"astray": lambda this: None}), g.Walker
        try:
            for tick in range(int(measuring.PROBE_MOST * 31)):
                self.probe.tick = self.game.tick = tick
                self.probe.now = tick / 30.0
                self.step(tick)
                self.probe.control = lambda pad=None: (1, math.pi if self.me[0] > self.car[0] and abs(self.car[0]) < 5 else 0.0, 0.0)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
        finally:
            g.Walker = walker
            for name, value in before.items():
                setattr(g, name, value)
        return self.probe.results, tick


@check
def a_vehicle_is_tried_from_every_side():
    """How the vehicle steps get in: on a made-up flat field with a round vehicle that blocks the way and a seat that takes a
    player only from one side and only as it looks at the vehicle, the player gets in whatever side that is, and one whose seat
    takes nobody is left after eight tries. So it does with a vehicle so low that the player walks onto it, where no seat is
    offered. Without a number of tries it never takes another seat. A second one that stands nearer, on the floor below, is
    passed by."""
    g, m = playing, measuring
    names = ("Level", "Vehicle", "is_there", "sits_in", "seat_of", "feet", "carries", "offered")
    before = {n: getattr(g, n) for n in names}
    now = {}

    def seat():
        """The seat that is offered where the player stands."""
        way, looks, far = math.atan2(now["y"], now["x"]), math.atan2(-now["y"], -now["x"]), math.hypot(now["x"], now["y"])
        if now["sits"] or far > 2.4 or now["low"] and far < 0.9:
            return None
        if now["other"] is not None and abs(m.turned(way, now["other"])) < 30:
            return "passenger"
        return "driver" if now["side"] is not None and abs(m.turned(way, now["side"])) < 30 and abs(m.turned(looks, now["yaw"])) < 30 else None

    class Level:
        def carried(self, unit):
            return (1.0, 0.0, [0, 0], [], (now["x"], now["y"], 0.0))

        def place(self, index):
            return below if index == 0x10002 else (0.0, 0.0, 0.0)

        def places(self, kinds):
            return [[1, 20, [], 5, 0, 3], [1, 20, [], 5, 0, 4]]
    below = (9.0, 9.0, -2.5)

    def line(text, pad=None):
        words = text.split()
        if words[0] == "stick":
            now[words[1]] = (float(words[2]), float(words[3]))
        elif words[0] == "down":
            now["held"] = now["tick"]
        elif words[0] == "up" and now["held"] is not None:
            now["tries"] += 1
            if now["sits"]:         # (the other seat: out of it)
                now["sits"] = None
            elif now["tick"] - now["held"] >= 15:
                now["sits"] = seat()
                now["tries"], now["others"] = now["tries"] - (now["sits"] == "passenger"), now["others"] + (now["sits"] == "passenger")
            now["held"] = None
    try:
        g.Vehicle = lambda level, index: types.SimpleNamespace(first=0x10000 + index - 2, home=below if index == 4 else (0.0, 0.0, 0.0), index=index, is_one=lambda: True)
        g.is_there, g.sits_in, g.carries = lambda level, index: True, lambda level, unit: 0x10001 if now["sits"] else -1, lambda got, player: False
        g.seat_of = lambda level, unit: now["sits"]
        g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
        g.offered = lambda probe, level: None if seat() is None else (0x10001, seat() == "driver")
        # (the last two: a passenger's seat on the way to the driver's, which it gets out of again; and none but that)
        ways = [(math.radians(a), None) for a in range(0, 360, 40)] + [(None, None), (math.radians(120), math.radians(24)), (None, math.radians(24))]
        for low, total, (side, other) in itertools.product((False, True), (8, None), ways):
            if side is None and total is None:
                continue            # (it goes on until its time is over)
            now.update(x=9.0, y=4.0, yaw=2.0, left=(0, 0), right=(0, 0), held=None, sits=None, side=side, other=other, tries=0, below=9.0, tick=0,
                       low=low, others=0)
            probe = m.Probe(None, lambda name: None, lambda mem: None)
            probe.pad_line, probe.control = line, lambda pad=None: (1, now["yaw"], 0.0)
            probe.tick, probe.now, wait, found = 0, 0.0, lambda: True, None
            steps = g.gets_in(probe, Level(), g.Walker(probe, 0), lambda: 1, None, 8, total)
            for tick in range(4200):
                probe.tick = now["tick"] = tick
                probe.now = tick / 30.0
                now["yaw"] -= now["right"][0] * 0.12
                x, y = now["x"] + math.cos(now["yaw"]) * now["left"][1] * 0.075, now["y"] + math.sin(now["yaw"]) * now["left"][1] * 0.075
                size = math.hypot(x, y)
                now["x"], now["y"] = (x, y) if size >= 1.3 or low else (x * 1.3 / size, y * 1.3 / size)
                now["below"] = min(now["below"], math.dist(below[:2], (now["x"], now["y"])))
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration as e:
                        found = e.value
                        break
            assert found is not None and found[1] == (side is not None) and now["tries"] <= 8 and now["below"] > 4 and (total or not now["others"]), (
                low, total, side, tick, now, found)
    finally:
        for name, value in before.items():
            setattr(g, name, value)


@check
def the_seat_a_player_is_offered_is_read():
    """What the game offers a player, out of a made-up record: a seat that steers, one that does not, another thing, and
    nothing; and the record, the list of seats and the flag are where the source has them."""
    g, m = playing, measuring
    game = PlayedGame(2, {})
    game.names.update({m.CONTROL: 0x110, m.OBJECTS: 0x114, m.TAGS: 0x118})
    for at, value in ((0x110, 0x6000), (0x114, 0x120), (0x120 + g.POOL_DATA, 0x7400), (0x7400 + 0x21 * m.HEADER_SIZE + 8, 0x7a00), (0x7a00, 0xe0010005),
                      (0x118, 0x7b00), (0x7b00 + 5 * 16 + 8, 0x7c00), (0x7c00 + g.SEATS_LISTED, 0x7f00 - g.SEAT_SIZE), (0x7f00 - g.SEAT_SIZE, 0x8), (0x7f00, 0x804)):
        game.put(at, "<I", value)
    probe = m.Probe(None, game.names.get, lambda mem: None)
    probe.mem, probe.pad = game, 1
    record, index = 0x6000 + m.CONTROL_FIRST + m.CONTROL_SIZE + g.OFFER, struct.unpack("<i", b"\x21\x00\x07\xe0")[0]
    for kind, seat, thing, want in ((5, 1, index, (index, True)), (5, 0, index, (index, False)), (6, 1, index, (index, True)), (8, 0, index, None), (0, 0, -1, None),
                                    (5, 1, -1, None)):
        game.put(record, "<hhi", kind, seat, thing)
        assert g.offered(probe, g.Level(probe)) == want, (kind, seat, thing, g.offered(probe, g.Level(probe)))

    def text(*path):
        with open(os.path.join(ROOT, *path)) as f:
            return f.read()
    code = text("src", "player_control_action_builder.cpp")
    assert re.search(r"byte aim_target\[0x24\];\s*bool has_aim_assist;\s*byte field_69\[3\];\s*byte interaction_targets\[0xc\];", code) and g.OFFER == 0x69 + 3
    assert re.search(r"player_find_interaction_target\(\w+, \w+->interaction_targets\);", code)
    code = text("src", "player_interaction.cpp")
    assert sorted(int(n) for n in re.findall(r"case [123]: candidate\.priority = (\d);", code)) == list(g.OFFERS_SEAT)
    assert re.search(r"struct s_target_candidate\s*\{\s*short priority;\s*byte flags;\s*byte \w+;\s*long object_index;", code)
    assert "*(short *)&candidate.flags = (short)seat_index;" in code
    code = text("include", "units.h")
    assert re.search(r"struct s_seat_definition_flags\s*\{\s*dword \w+ : 2;\s*dword can_steer : 1;", code) and g.STEERS == 1 << 2
    assert "CHECK_SIZE(s_unit_seat_definition, 0x%x);" % g.SEAT_SIZE in code
    assert "#define UNIT_SEATS(definition) (*(s_unit_seat_definition **)((definition) + 0x%x))" % g.SEATS_LISTED in text("src", "unit_object_type.cpp")


@check
def the_vehicle_steps_judge_a_made_up_level():
    """{game drives N} and {game boards N} in a made-up level that keeps to the rules, and in ones that do not: a wait that is
    not the setting's, a next vehicle where none may come, an old one that stays, and a carrier in a seat or out of it against
    its type's setting."""
    g, m = playing, measuring
    for value, wait, stays, wrong in ((0, 20, False, []), (2, 10, False, []), (3, 40, False, []), (1, -1, False, []),
                                      (0, 40, False, ["the wait", "the next vehicle"]), (1, 20, False, ["the wait", "the next vehicle"]),
                                      (0, -1, False, ["the wait", "the next vehicle"]), (0, 20, True, ["the place"])):
        road = MadeUpRoad(2, {0x4b: value}, wait, stays)
        results, ticks = road.play(g.drives(road.probe, 14))
        assert results and [w.split(",")[0] for w in m.wrongs(results)] == wrong, (value, wait, stays, ticks, results)
    # (the last: a vehicle that comes where none may, long after the time the map gives the place)
    for value, wait, left, goes_after, wrong in ((0, 20, 25, 25, []), (3, 40, 25, 25, []), (1, -1, 25, 25, []), (0, 20, 25, 50, ["the next vehicle"]),
                                                 (1, 20, 25, 25, ["the next vehicle"]), (1, 20, 90, 90, ["the next vehicle"])):
        road = MadeUpRoad(2, {0x4b: value}, wait, left=left, goes_after=goes_after)
        results, ticks = road.play(g.drives(road.probe, 14))
        assert results and [w.split(",")[0] for w in m.wrongs(results)] == wrong, (value, wait, left, goes_after, ticks, results)
    for engine, setting in g.RIDES.items():
        for on, bars, right in ((1, False, True), (0, True, True), (1, True, False), (0, False, False)):
            road = MadeUpRoad(engine, {setting: on}, bars=bars)
            results, ticks = road.play(g.boards(road.probe, 4))
            assert results and [w.split(",")[0] for w in m.wrongs(results)] == ([] if right else ["the driver's seat"]), (engine, on, bars, results)
    # (a carrier that never comes to a vehicle has not been kept out of one)
    road = MadeUpRoad(g.ODDBALL, {0x2e: 0}, bars=True, wall=True)
    results, ticks = road.play(g.boards(road.probe, 4))
    assert [w.split(",")[0] for w in m.wrongs(results)] == ["the driver's seat"] and "0 tries" in str(results), (ticks, results)
    with open(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp")) as f:
        code = f.read()
    code = code[code.index("static inline bool game_engine_carrier_barred_from_vehicles()"):][:500]
    assert code.index("mode == 1 || mode == 9") < code.index("!g_current_game->flags22c_bits.bit4") < code.index("mode == 3") < \
        code.index("!g_current_game->flags22c_bits.bit0")
    assert [m.FIELDS[g.RIDES[e]][2] for e in (g.CTF, g.ASSAULT, g.ODDBALL)] == [4, 4, 0]


class MadeUpField:
    """A made-up flat level with a base at either end, for the steps that carry a flag or a bomb: players walk and turn as the
    runner's sticks say, and each tick keeps the rules of c_game_engine_markers (src/ctf_carrier_scoring.cpp, src/ctf_assault.cpp) but
    for those that WRONG names. Side 0 has its base at -20 and side 1 at 20. A thing is [side, place, carrier]; PLAYERS gives where each
    stands and HAS which side's thing each has."""

    WALK, FUSE, PLANTS, EVERY = 0.09, 3, 1.0, 30

    def __init__(self, engine, variant, players, has, wrong=()):
        self.engine, self.v, self.wrong, g, m = engine, {0x0: 0, 0xa: 60}, set(wrong), playing, measuring
        self.v.update(variant)
        self.game = PlayedGame(engine, self.v, players=len(players), teams=list(range(len(players))))
        self.at, self.yaw = [list(p) for p in players], [0.0 for _ in players]
        self.sticks = [{"left": (0.0, 0.0), "right": (0.0, 0.0)} for _ in players]
        self.homes = {0: (-20.0, 0.0), 1: (20.0, 0.0)}
        self.things = dict((side, [list(self.homes[side]), None]) for side in self.homes)
        for player, side in has.items():
            self.things[side][1] = player
        self.away, self.left, self.charge = dict((s, t[1] is not None) for s, t in self.things.items()), {0: -1, 1: -1}, {0: -1, 1: -1}
        self.state, self.score, self.over, self.extra = {0: 0, 1: 0}, [0] * len(players), None, 0
        self.game.names.update({m.SCENARIO: 0x110})
        game = self.game
        game.put(0x110, "<I", 0x7000), game.put(0x7000 + g.MARKERS, "<I", 0x7200)
        for base in range(g.BASES):
            game.put(game.ENGINE + g.BASE_SIDES + 2 * base, "<h", base if base in self.homes else -1)
            for at in g.GOALS_AT:
                game.put(game.ENGINE + g.OWN_AT + at + 2 * base, "<h", -1)
        for side, (x, y) in self.homes.items():
            game.put(game.ENGINE + g.OWN_AT + g.GOALS_AT[0] + 2 * side, "<h", side)
            game.put(0x7200 + side * g.MARKER_SIZE, "<3f", x, y, 0.0)
            game.put(game.ENGINE + g.OWN_AT + g.GOAL_BOUNDS + 12 * side, "<3f", 2.0, 0.1, 0.9)
        self.probe = m.Probe(None, game.names.get, lambda mem: None)
        self.probe.mem, self.probe.pad_line, self.probe.control = game, self.line, lambda pad=None: (
            1, self.yaw[self.probe.pad if pad is None else pad], 0.0)
        game.put(0x200 + g.NEAR_RULES, "<I", 0xa00), game.put(0xa00 + g.REACH, "<f", 2.0)
        self.rules, self.mem = 0x200, game

    def line(self, text, pad=None):
        words, pad = text.split(), self.probe.pad if pad is None else pad
        if words[0] == "stick":
            self.sticks[pad][words[1]] = (float(words[2]), float(words[3]))
        elif words == ["tap", measuring.BUTTONS[7]]:
            for side, thing in self.things.items():
                if thing[1] == pad:
                    thing[1] = None
                    self.left[side] = self.v[playing.LIES_FOR[self.engine]]
                    if self.engine == playing.ASSAULT and bool(self.v.get(0x61)) == ("keeps" in self.wrong):
                        self.charge[side] = -1

    def carried(self, unit):
        return (1.0, 0.0, [0, 0], [], (self.at[unit - 0x10][0], self.at[unit - 0x10][1], 0.0))

    def place(self, index):
        x, y = self.things[index - 0x100][0]
        return x, y, 0.0

    def object(self, index):
        return 0x7c00 + (index - 0x10) * 0x40

    def home(self, side):
        self.things[side][:] = [list(self.homes[side]), None]
        self.away[side], self.left[side], self.charge[side], self.state[side] = False, -1, -1, 0

    def tick(self, tick):
        g, v, near = playing, self.v, lambda a, b, far: math.dist(a, b) < far
        for i, sticks in enumerate(self.sticks):
            self.yaw[i] -= math.radians(sticks["right"][0] * 8)
            step = sticks["left"][1] * self.WALK
            self.at[i] = [self.at[i][0] + step * math.cos(self.yaw[i]), self.at[i][1] + step * math.sin(self.yaw[i])]
        if self.over is None:
            for side, thing in self.things.items():
                who = thing[1]
                if who is not None:
                    thing[0], self.away[side], self.left[side] = list(self.at[who]), True, -1
                    other = 1 - who
                    if self.engine == g.ASSAULT and not self.state[side] & g.ARMED:
                        if near(self.at[who], self.homes[other], 2.0):
                            self.charge[side] += 1
                            if self.charge[side] == (v[0x3f] + 2 * ("slow" in self.wrong)) * 30:
                                self.state[side] |= g.ARMED
                        else:
                            self.charge[side] = max(self.charge[side] - 3, -1)
                    elif self.engine == g.ASSAULT and near(self.at[who], self.homes[other], self.PLANTS) and "never" not in self.wrong:
                        self.planter, thing[:], self.left[side] = who, [list(self.homes[other]), None], self.FUSE
                        self.state[side] |= g.PLANTED
                    elif self.engine == g.CTF and near(self.at[who], self.homes[who], 1.0) and "never" not in self.wrong and (
                            not v[0x35] or not self.away[who] or "bars" in self.wrong):
                        self.score[who] += 1
                        self.home(side)
                elif self.away[side] and tick % self.EVERY == 0:
                    takers = [i for i in range(len(self.at)) if (i == side) == (self.engine == g.ASSAULT) and near(self.at[i], thing[0], 2.0)]
                    if self.state[side] & g.PLANTED or not takers:
                        self.left[side] -= 1
                    if self.left[side] <= 0:
                        if self.state[side] & g.PLANTED:
                            self.score[self.planter] += 1
                        self.home(side)
            held = any(t[1] is not None or self.away[s] and any((i == s) == (self.engine == g.ASSAULT) and near(self.at[i], t[0], 2.0)
                                                                for i in range(len(self.at))) for s, t in self.things.items())
            left = max(v[0xa] * 30 - tick, 0)
            if left <= 150:
                on = bool(v.get(g.EXTRA[self.engine])) != ("time" in self.wrong)
                self.extra = 0 if not on else 150 if held else self.extra - 1
                left = max(left, self.extra)
            if left <= 0:
                self.over = tick
            self.game.put(self.game.ENGINE + g.CLOCK, "<h", left // 30)
        put, at = self.game.put, self.game.ENGINE
        put(at + g.GOING, "<i", 1 if self.over is None else 2)
        put(at + g.THINGS, "<I", len(self.things))
        for n, (side, (place, who)) in enumerate(sorted(self.things.items())):
            put(at + g.THINGS + 4 + n * g.THING_SIZE, "<ih2xii", 0x100 + side, side, 0, -1 if who is None else who)
            put(at + g.OWN_AT + g.FLAG_STATE + side, "<B", self.state[side] | bool(self.away[side]))
            put(at + g.OWN_AT + g.FLAG_SECONDS + 2 * side, "<h", self.left[side])
            put(at + g.OWN_AT + g.CHARGE_AT + 2 * side, "<h", self.charge[side])
        for i, points in enumerate(self.score):
            put(at + g.SCORES + i * g.SCORE_SIZE, "<h", points)
            put(self.object(0x10 + i) + g.UNIT_PLACE, "<3f", self.at[i][0], self.at[i][1], 0.0)

    def play(self, step, asked, pad=0, begins=0, ticks=5400):
        """The verdicts of a step, as {what: right}, and its results."""
        g, names = playing, ("Level", "feet", "player_at")
        before, self.probe.pad = dict((n, getattr(g, n)) for n in names), pad
        g.Level, g.player_at = lambda probe: self, lambda probe, at=None: probe.pad if at is None else at
        g.feet = lambda probe, at=None: ({"ahead": ("left", 1), "turn": ("right", 0), "side": ("left", 0), "look": ("right", 1)},
                                         {"actions": list(range(16)), "inverted": False})
        steps, wait, said = step(self.probe, asked), lambda: True, len(self.probe.results)
        try:
            for tick in range(begins, begins + ticks):
                self.probe.tick = self.game.tick = tick
                self.probe.now = tick / 30.0
                self.tick(tick)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
        finally:
            for name, value in before.items():
                setattr(g, name, value)
        self.last = tick
        got = [v for r in self.probe.results[said:] for v in r["said"]]
        assert got, "the step said nothing by tick %d" % tick
        return [what for what, _, _, right in got if not right], got


@check
def a_carrier_scores_by_where_its_own_flag_is():
    """{game scores N}: a made-up carrier that comes to its own goal with its own flag at home or away, by setting 0x35, and
    games that give a point where none is due, or none where one is. Another player of this screen who stands on the goal steps aside."""
    g = playing
    for on, own_away, wrong, wants in ((1, False, (), []), (1, True, (), []), (0, True, (), []), (0, False, (), []),
                                       (1, True, ("bars",), ["the point"]), (0, True, ("never",), ["the point"]), (1, False, ("never",), ["the point"])):
        field = MadeUpField(g.CTF, {0x35: on, 0x32: 0, 0x36: 60, 0xa: 600}, [(15.0, 3.0), (-20.0, 0.3)], {0: 1, 1: 0} if own_away else {0: 1}, wrong)
        found, got = field.play(g.scores, 4)
        assert found == wants, (on, own_away, wrong, got)
    with open(os.path.join(ROOT, "src", "ctf_carrier_scoring.cpp")) as f:
        code = f.read()
    assert re.search(r"if \(\(g_current_game->engine_flags & 8\) && [^\n]*->team_mode != 1 && [^\n]*->team_mode != 2 && [^\n]*engine_index != _match_engine_assault\)", code)
    m = measuring
    assert [m.FIELDS[n] for n in (0x35, 0x32, 0x3f)] == [("bit", 0xf0, 3), ("long", 0x240 - m.VARIANT_AT), ("word", 0x244 - m.VARIANT_AT)]
    with open(os.path.join(ROOT, "include", "globals.h")) as f:
        assert "CHECK_OFFSET(s_current_game, team_mode, 0x240);" in f.read()


@check
def a_bomb_is_armed_and_let_fall_by_its_settings():
    """{game arms N} and {game primes N}: a made-up bomb that is armed in its setting's seconds, planted and gone off, or let fall with
    its charge or without it; and ones that take longer, are never planted, or keep a charge they should lose."""
    g = playing
    for step, asked, variant, wrong, wants in (
            (True, 1, {0x3f: 5, 0x3d: 60, 0x61: 0}, (), []), (True, 1, {0x3f: 5, 0x3d: 60, 0x61: 0}, ("slow",), ["arming it"]),
            (True, 1, {0x3f: 5, 0x3d: 60, 0x61: 0}, ("never",), ["the bomb", "the point"]),
            (False, 2, {0x3f: 5, 0x3d: 60, 0x61: 1}, (), []), (False, 2, {0x3f: 5, 0x3d: 60, 0x61: 0}, (), []),
            (False, 2, {0x3f: 5, 0x3d: 60, 0x61: 1}, ("keeps",), ["its charge"]), (False, 2, {0x3f: 5, 0x3d: 60, 0x61: 0}, ("keeps",), ["its charge"])):
        field = MadeUpField(g.ASSAULT, variant, [(12.0, 2.0), (30.0, 9.0)], {0: 0}, wrong)
        field.v[0xa] = 600
        found, got = field.play(lambda probe, n: g.arms(probe, n, step), asked)
        assert found == wants, (step, variant, wrong, got)
    # (planted and gone before the next look: its point tells it, and a bomb that only went home has none)
    for fuse, wants in ((0, []), (0, ["the bomb", "the point"])):
        field = MadeUpField(g.ASSAULT, {0x3f: 5, 0x3d: 60, 0x61: 0, 0xa: 600}, [(12.0, 2.0), (30.0, 9.0)], {0: 0})
        field.FUSE, field.PLANTS, home = fuse, 1.6, field.home
        if wants:
            field.home = lambda side: (field.score.__setitem__(0, 0), home(side))
        field.EVERY = 1
        found, got = field.play(lambda probe, n: g.arms(probe, n, True), 1)
        assert found == wants, (wants, got)
    # (the other player stands on the goal, and gets out of the way)
    field = MadeUpField(g.ASSAULT, {0x3f: 5, 0x3d: 60, 0x61: 0, 0xa: 600}, [(12.0, 2.0), (20.1, 0.0)], {0: 0})
    found, got = field.play(lambda probe, n: g.arms(probe, n, True), 1)
    assert found == [] and math.dist(field.at[1], field.homes[1]) > 2, (got, field.at)
    # (planted in the tick after it is armed, between two looks)
    field = MadeUpField(g.ASSAULT, {0x3f: 5, 0x3d: 60, 0x61: 0, 0xa: 600}, [(12.0, 2.0), (30.0, 9.0)], {0: 0})
    field.PLANTS = 1.6
    found, got = field.play(lambda probe, n: g.arms(probe, n, True), 1)
    assert found == [], got
    assert [measuring.FIELDS[n] for n in (0x61, 0x5c, 0x3d)] == [("bit", 0xf0, 5), ("bit", 0xf0, 2), ("long", 0xf4)]
    with open(os.path.join(ROOT, "src", "ctf_assault.cpp")) as f:
        code = f.read()
    assert "else if (!(ctf_options()->objective_flags.flags & 0x20))\n\t\t\t\t\t\tg->e[slot] = NONE;" in code


@check
def a_bomb_that_lies_about_goes_home_by_the_other_sides_touch():
    """{game returns N} for a bomb: the other side's player comes to it, and by setting 0x5c it goes home at once or waits for its time."""
    g = playing
    for touch, does, wants in ((0, 0, []), (1, 0, ["a touch of the other side"])):
        field = MadeUpField(g.ASSAULT, {0x3f: 5, 0x3d: 20, 0x5c: touch, 0x61: 0, 0xa: 600}, [(-9.0, 2.0), (12.0, 0.0)], {})
        field.things[0][0], field.away[0], field.left[0] = [5.0, 0.0], True, 20
        found, got = field.play(g.returns, 4, pad=1)
        assert found == wants, (touch, got)
        assert got[1][1].startswith("setting 0x5c")


@check
def a_round_goes_on_while_somebody_has_a_flag():
    """{game extends N}: a made-up round that goes on past its time with setting 0x33 or 0x3c for as long as somebody has the thing, and ends five
    seconds after nobody has it or stands near it; one that ends with its time without the setting; and ones that do the other thing."""
    g, m = playing, measuring
    for engine, setting in ((g.CTF, 0x33), (g.ASSAULT, 0x3c)):
        for on, wrong, wants in ((1, (), []), (0, (), []), (1, ("time",), ["the round", "its clock"]), (0, ("time",), ["the round"])):
            field = MadeUpField(engine, {setting: on, 0xa: 60, g.LIES_FOR[engine]: 60, 0x3f: 5, 0x61: 0, 0x35: 0}, [(0.0, 3.0), (0.0, 60.0)], {0: 1 if engine == g.CTF else 0}, wrong)
            field.probe.rules.games.append({})
            found, got = field.play(g.extends, 8, begins=1500)
            assert found == wants, (engine, on, wrong, got)
            if not wrong:
                # (the time runs on while the thing has fallen and the player still stands near it)
                extra = field.probe.rules.games[0]["extra"]
                assert abs(extra * 30 + 1800 - field.over) <= 6 and (extra > 13.5 if on else extra == 0), (extra, field.over)
    assert [m.FIELDS[n] for n in (0x33, 0x3c)] == [("bit", 0xf0, 1)] * 2
    with open(os.path.join(ROOT, "src", "ctf_assault.cpp")) as f:
        code = f.read()
    assert "g->overtime_ticks = real_to_long((real)g_game_time_globals->ticks_per_second * %d.0f);" % g.EXTRA_SECONDS in code
    with open(os.path.join(ROOT, "include", "engine_object_definition.h")) as f:
        assert re.search(r"byte unknownc8\[0x%x - 0xc8\];\s*real pickup_radius;" % g.REACH, f.read())


@check
def the_flag_and_bomb_table_is_where_the_source_keeps_it():
    """The offsets of games.py in the types' own table, under the console's layout of s_slot_table: the goals, their bounds, the
    seconds, the state and the charge; and the bits of the state."""
    g = playing
    with open(os.path.join(ROOT, "include", "game_engine_markers.h")) as f:
        text = f.read()
    body = text[text.index("struct s_slot_table\n"):]
    sizes, at, places = {"short": 2, "long": 4, "point3f": 12, "byte": 1, "bool": 1}, 0, {}
    for line in re.sub(r"union\s*\{\s*(\w+ \w+\[\d+\];).*?\};", r"\1", body[:body.index("\n};")], flags=re.S).splitlines():
        field = re.match(r"\s*(\w+) (\w+)((?:\[[^\]]+\])*);", line)
        if field and field.group(1) in sizes or field and field.group(1) == "s_long_triple":
            count = 1
            for n in re.findall(r"\[([^\]]+)\]", field.group(3)):
                count *= eval(n)
            if field.group(1) == "s_long_triple":
                sizes["s_long_triple"] = 12
            size = sizes[field.group(1)]
            at = -(-at // min(size, 4)) * min(size, 4)
            places[field.group(2)] = at
            at += size * count
    assert (places["b"], places["c"]) == g.GOALS_AT and places["bounds"] == g.GOAL_BOUNDS and places["d"] == g.FLAG_SECONDS, places
    assert places["flags"] == g.FLAG_STATE and places["e"] == g.CHARGE_AT and g.BOUNDS_APART == 9 * 12, places
    bits = re.findall(r"byte (\w+) : 1;", text[text.index("struct s_slot_flags"):])
    assert [1 << bits.index(n) for n in ("is_away_from_home", "is_planted", "is_fully_charged")] == [g.FLAG_AWAY, g.PLANTED, g.ARMED]


@check
def a_marker_is_found_where_its_setting_wants_one():
    """{game marks N}: the rules of who sees a marker over what, and the step on made-up stacks: a marker that is there or is not, one
    of another thing, and one that is there where none may be. A run that has found none yet proves nothing by finding none."""
    g, m, N = playing, measuring, playing.NEUTRAL
    for engine, value, side, state, carrier, wants in (
            (g.CTF, 0, 0, 0, None, 0), (g.CTF, 1, 0, 0, None, 1), (g.CTF, 2, 0, 1, 1, 1), (g.CTF, 2, 0, 0, None, 0), (g.CTF, 0, 0, 1, None, 1), (g.CTF, 3, 0, 1, None, 0),
            (g.CTF, 3, 1, 0, None, 1), (g.CTF, 3, 1, 1, 0, 0), (g.CTF, 3, N, 0, None, 0), (g.CTF, 0, N, 1, 1, 0), (g.CTF, 1, N, 1, 1, 1), (g.CTF, 1, N, 1, 0, 0),
            (g.ASSAULT, 3, 0, 0, None, 1), (g.ASSAULT, 3, 1, 0, None, 0), (g.ASSAULT, 0, 1, 1, 1, 1), (g.ASSAULT, 1, 1, 1, 1, 0), (g.ASSAULT, 2, 1, 9, 1, 1),
            (g.ASSAULT, 2, N, 0, None, 1), (g.ASSAULT, 3, N, 0, None, 0), (g.ASSAULT, 0, N, 1, 1, 1),
            (g.ODDBALL, 0, 0, 0, None, 1), (g.ODDBALL, 0, 0, 0, 1, 1), (g.ODDBALL, 0, 0, 0, 0, 0), (g.ODDBALL, 1, 0, 0, 1, 0), (g.ODDBALL, 2, 0, 0, None, 0)):
        assert g.marked(engine, value, side, state, carrier, 0) == bool(wants), (engine, value, side, state, carrier)

    def record(thing, height, first=b"\1\0"):
        return first + bytes(2) + struct.pack("<i3f3fi", 1, 4.0, 5.0, 6.0, height, 0.1, 0.0, thing)
    before = g.stacks, g.player_at, g.time
    try:
        g.player_at = lambda probe, pad=None: 0
        for engine, value, there, known, wants in (
                (g.CTF, 1, record(0x5001, 0.8), False, []), (g.CTF, 1, record(0x5002, 0.8), False, ["the marker"]), (g.CTF, 1, record(0x5001, 0.1), False, ["the marker"]),
                (g.CTF, 1, record(0x5001, 0.8, b"\0\0"), False, ["the marker"]), (g.CTF, 0, b"", True, []), (g.CTF, 0, b"", False, ["the marker"]),
                (g.CTF, 0, record(0x5001, 0.8), True, ["the marker"]), (g.ODDBALL, 0, record(0x5001, 0.1), False, []), (g.ODDBALL, 2, b"", True, [])):
            game = PlayedGame(engine, {g.MARKS[engine]: value}, players=1)
            game.put(game.ENGINE + g.THINGS, "<I", 1), game.put(game.ENGINE + g.THINGS + 4, "<ih2xii", 0x5001, 0, 0, -1)
            probe = m.Probe(None, game.names.get, lambda mem: None)
            probe.mem, wait = game, lambda: True
            probe.kept.update({"marker": True} if known else {})
            stack, clock = bytearray(g.STACK_READ), itertools.count()
            stack[0x1000:0x1000 + len(there)] = there
            g.stacks, g.time = lambda probe: [0x90000], types.SimpleNamespace(time=lambda: next(clock) * 0.05)
            look, game.read = game.read, lambda size: bytes(stack) if game.at == 0x90000 - g.STACK_READ else look(size)
            steps = g.marks(probe, 3)
            for tick in range(400):
                probe.tick, probe.now = tick, tick / 30.0
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
            assert [w.split(",")[0] for w in m.wrongs(probe.results)] == wants, (engine, value, there, known, probe.results)
    finally:
        g.stacks, g.player_at, g.time = before
    # where the stacks are looked for: the one the system names, and a thread's by its own record, not by a page that only looks like one
    pages = {0x7ffd0000: bytearray(0x3000), 0x10000: bytearray(0x1000)}
    struct.pack_into("<4x2I12xI", pages[0x7ffd0000], 0x1000, 0x240000, 0x23c000, 0x7ffd1000)
    struct.pack_into("<4x2I12xI", pages[0x7ffd0000], 0x2000, 0x240000, 0x23c000, 0x7ffd1000)
    struct.pack_into("<4x2I12xI", pages[0x10000], 0, 0x340010, 0x33c000, 0x10000)
    lines = ["00010000-00011000 rw-p 00000000 00:00 0", "7ffd0000-7ffd3000 rw-p 00000000 00:00 0", "08048000-08049000 rw-p 00000000 08:01 5 /a/program",
             "20000000-30000000 rw-p 00000000 00:00 0", "ffc10000-ffc38000 rw-p 00000000 00:00 0 [stack]", "7ffe00000000-7ffe00021000 rw-p 00000000 00:00 0 [stack]"]
    assert g.stack_ends(lines, lambda at, size: bytes(pages[at][:size])) == [0x240000, 0xffc38000]
    with open(os.path.join(ROOT, "src", "ctf_assault.cpp")) as f:
        code = f.read()
    built = code[code.index("bool ctf_build_objective_marker("):][:900]
    assert re.findall(r"list->base_height = ([\d.]+)f;", built) == ["%g" % g.MARK_HEIGHT[g.ASSAULT], "%g" % g.MARK_HEIGHT[g.CTF]]
    assert "list->ignored_object_index = object_index;" in built and [m.FIELDS[n] for n in (0x3a, 0x43, 0x2f)] == [("long", 0x100)] * 2 + [("word", 0xfa)]
    places = field_places("map_marker_lists.h", "s_marker_list", ["b0", "label_index", "base_height", "maximum_lift", "screen_height_offset", "ignored_object_index"])
    assert not places or list(places.values()) == [0, 4, 0x14, 0x18, 0x1c, 0x20], places


@check
def a_strikes_points_go_by_the_settings():
    """{game strikes N} and {game spites N}: the points of a strike in the first type, with setting 0x1c and without it, for the life of
    the leader, of another and of who shares the lead; and of one among those who are no juggernaut."""
    g = playing
    for on, points, killer, victim, wants in ((0, {0: 0, 1: 0}, 0, 1, (1, 1)), (1, {0: 0, 1: 0}, 0, 1, (2, 2)), (1, {0: 2, 1: 0}, 1, 0, (3, 3)),
                                              (1, {0: 1, 1: 0}, 1, 0, (2, 3)), (1, {0: 4, 1: 0, 2: 1}, 1, 2, (2, 2)), (0, {0: 4, 1: 0}, 1, 0, (1, 1))):
        assert g.points_of_a_strike({0x1c: on}, g.SLAYER, points, [], killer, victim) == wants, (on, points)
    for on, ones, wants in ((1, [2], (-1, -1)), (0, [2], (0, 0)), (1, [0], (1, 1)), (1, [1], (0, 0))):
        assert g.points_of_a_strike({0x44: on}, g.JUGGERNAUT, {0: 0, 1: 0, 2: 0}, ones, 0, 1) == wants, (on, ones)
    m = measuring
    assert [m.FIELDS[n] for n in (0x1c, 0x44)] == [("bit", 0xf0, 0), ("bit", 0xf0, 3)]
    with open(os.path.join(ROOT, "src", "game_engine_defaults.cpp")) as f:
        code = f.read()
    code = code[code.index("void c_kill_scoring_engine::on_player_kill("):][:1200]
    assert re.search(r"if \(options\(\)->engine_flags & 1\)\s*\{\s*long valid = 0;\s*if \(award != NONE && award >= 0 && award <= 0xe\)\s*valid = 1;", code)
    assert re.search(r"if \(r / 2 == 0\)\s*valid\+\+;", code)
    with open(os.path.join(ROOT, "src", "juggernaut.cpp")) as f:
        assert re.search(r"flags22c_bits\.bit3 && killer != NONE && [^{]*\{\s*game_engine_add_player_score\(NONE, killer\);", f.read())


@check
def a_strike_is_judged_by_who_had_the_role():
    """{game strikes N} and {game spites N} in a made-up game of three on one screen, whose rules are the source's or give points
    they should not: the leader is the one a strike goes to; a juggernaut that the game draws only after the step began is not the one
    who strikes, nor the one who is struck."""
    g, m = playing, measuring
    names = ("Level", "feet", "player_at")

    def play(step, engine, variant, points, drawn, wrong=0):
        """The step's verdicts: DRAWN is the tick at which player 1 becomes the juggernaut, WRONG what a life brings too much."""
        game, at, yaw = PlayedGame(engine, {0x0: 0, 0x11: 5}, players=3), [[0.0, 0.0], [5.0, 0.0], [0.0, 6.0]], [0.0] * 3
        raw = game.OPTIONS + m.VARIANT_AT
        for setting, value in variant.items():
            game.put(raw + m.FIELDS[setting][1], "<I", bool(value) << m.FIELDS[setting][2])
        sticks, score, struck = [{"left": (0.0, 0.0), "right": (0.0, 0.0)} for _ in at], list(points), []
        probe = m.Probe(None, game.names.get, lambda mem: None)

        def line(text, pad=None):
            words, pad = text.split(), probe.pad if pad is None else pad
            if words[0] == "stick":
                sticks[pad][words[1]] = (float(words[2]), float(words[3]))
            elif words == ["tap", m.BUTTONS[4]]:
                others = [i for i in range(3) if i != pad and i not in struck and math.dist(at[i], at[pad]) < 1.3]
                if others:
                    victim = min(others, key=lambda i: math.dist(at[i], at[pad]))
                    ones = [0] if engine == g.JUGGERNAUT and probe.tick >= drawn else []
                    score[pad] += g.points_of_a_strike({**{0x1c: 0, 0x44: 0}, **variant}, engine, dict(enumerate(score)), ones, pad, victim)[0] + wrong
                    struck.append(victim)
        probe.mem, probe.pad_line, probe.control = game, line, lambda pad=None: (1, yaw[probe.pad if pad is None else pad], 0.0)
        level = types.SimpleNamespace(carried=lambda unit: (1.0, 0.0, [0, 0], [], (at[unit - 0x10][0], at[unit - 0x10][1], 0.0)), harmed=lambda unit: False)
        before = dict((n, getattr(g, n)) for n in names)
        g.Level, g.player_at = lambda probe: level, lambda probe, pad=None: probe.pad if pad is None else pad
        g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
        steps, wait = None, lambda: True
        try:
            for tick in range(6000):
                probe.tick, probe.now = tick, tick / 30.0
                for i in range(3):
                    yaw[i] -= math.radians(sticks[i]["right"][0] * 8)
                    at[i] = [x + sticks[i]["left"][1] * 0.09 * f(yaw[i]) for x, f in zip(at[i], (math.cos, math.sin))]
                    game.put(game.ENGINE + g.SCORES + i * g.SCORE_SIZE, "<h", score[i])
                    game.put(game.player(i) + g.PLAYER_UNIT, "<i", -1 if i in struck else 0x10 + i)
                game.put(game.ENGINE + g.OWN_AT, "<H", int(tick >= drawn))
                steps = steps or step(probe, 1)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
        finally:
            for name, value in before.items():
                setattr(g, name, value)
        return struck, [w.split(",")[0] for w in m.wrongs(probe.results)], probe.results
    spites = lambda probe, times: g.strikes(probe, times, True)
    for step, engine, variant, points, drawn, wrong, struck, wants in (
            (g.strikes, g.SLAYER, {0x1c: 1}, (0, 0, 0), 0, 0, None, []), (g.strikes, g.SLAYER, {0x1c: 1}, (0, 0, 3), 0, 0, [2], []),
            (g.strikes, g.SLAYER, {0x1c: 0}, (0, 3, 0), 0, 0, [1], []), (g.strikes, g.SLAYER, {0x1c: 0}, (0, 3, 0), 0, 1, [1], ["the points"]),
            (spites, g.JUGGERNAUT, {0x44: 1}, (0, 0, 0), 60, 0, [2], []), (spites, g.JUGGERNAUT, {0x44: 0}, (0, 0, 0), 60, 0, [2], []),
            (spites, g.JUGGERNAUT, {0x44: 0}, (0, 0, 0), 60, 1, [2], ["the points"])):
        took, found, results = play(step, engine, variant, points, drawn, wrong)
        assert found == wants and len(took) == 1 and struck in (None, took), (engine, variant, points, wrong, took, results)


@check
def a_stopped_runs_presses_have_the_runners_times():
    """A run that was stopped leaves no report. Its table goes by the seconds at which the runner made the steps, and a move of the
    runner's own that brought the focus to a step's row is not taken for the step."""
    steps = menus.read_steps(PLAY, os.path.join(menus.SCRIPTS, "settings.txt"))[0][:5]
    lines = [s["line"] for s in steps if s["action"] in ("press", "tap")]
    seconds, moves = dict(zip(lines, (18.0, 25.0, 32.0, 40.5, 42.0))), [[39.7, "dpad-up", 3, 1, 5, lines[3]], [40.1, "dpad-up", 2, 1, 5, lines[3]]]
    buttons = ["start-button", "a-button", "start-button", "dpad-up", "dpad-up", "dpad-up", "a-button"]
    reads = [{"second": t + 0.06, "button": b, "gamepad": 0, "most": 1, "top": None, "before": t + 0.05, "up": t + 0.1}
             for t, b in zip((18.0, 25.0, 32.0, 39.7, 40.1, 40.5, 42.0), buttons)]
    focus = [[0.0, "", 9, 1, 1], [18.1, "", 10, 1, 2], [25.1, "", 167, 41, 47], [32.1, "", 6, 3, 5], [39.77, "", 6, 2, 5], [40.17, "", 6, 1, 5], [40.57, "", 6, 5, 5]]
    watch = [[f[0], {"5.4": f[2]}, {}] for f in focus]
    rows = menus.press_rows({}, watch, {}, steps, reads, focus=focus, made=seconds, moves=moves)
    assert [r["line"] for r in rows] == lines and all(r["as expected"] == r["row as expected"] == "yes" for r in rows), rows
    assert [r["run second"] for r in rows] == list(seconds.values()) and "(runner's time)" in rows[0]["step"], rows
    # (without the moves the step on the main menu would have the read of one of them, on another row)
    assert menus.press_rows({}, watch, {}, steps, reads, focus=focus, made=seconds)[3]["row as expected"] == "no"


@check
def a_walker_takes_the_way_another_found():
    """A wall between two bases with one opening far to the side: a player who comes from the other end finds it at once over the ground
    that somebody walked before; one that knows no ground needs far longer. A ledge that somebody fell down leads nobody up, and a
    stretch that is closed by now is given up for another way."""
    g, m = playing, measuring
    ground = g.Ground()
    for i, place in enumerate([(0.0, 0.0, 3.0), (0.6, 0.0, 3.0), (1.1, 0.0, 2.0), (1.6, 0.0, 1.0), (2.2, 0.0, 0.0), (3.0, 0.0, 0.0), (3.9, 0.0, 0.4), (4.8, 0.0, 0.9)]):
        ground.note(0, place)
    assert ground.route((0.0, 0.0, 3.0), (4.8, 0.0, 0.9)) and ground.route((4.8, 0.0, 0.9), (0.0, 0.0, 3.0)) is None
    assert ground.route((4.8, 0.0, 0.9), (2.2, 0.0, 0.0)) and ground.route((40.0, 0.0, 0.0), (0.0, 0.0, 3.0)) is None
    ground.note(0, (90.0, 0.0, 0.0))
    assert ground.route((4.0, 0.0, 0.4), (90.0, 0.0, 0.0)) is None        # (another life is no way)
    # (what is under a player in the air is no ground; where it comes down is)
    for place, leaps in (((90.0, 0.0, 0.5), True), ((90.4, 0.0, 1.3), True), ((91.2, 0.0, 1.6), True), ((92.0, 0.0, 1.0), False)):
        ground.note(0, place, leaps)
    assert len(ground.route((90.0, 0.0, 0.0), (92.0, 0.0, 1.0))) == 2 and not any(0.4 < z < 0.9 or z > 1.2 for x, _, z in ground.places.values() if x > 80)
    # what is known of one base is a guess at the other: a ramp that leads up here, away from the other base, does so there
    ground = g.Ground()
    for i in range(20):
        ground.note(0, (100.0 + i * 0.5, 7.0, min(i * 0.25, 2.0)))
    ground.turned_round((100.0, 7.0, 0.0), (-40.0, 1.0, 1.0))
    way = [ground.places[c] for c in ground.route((-49.0, 1.0, 3.0), (-40.0, 1.0, 1.0))]
    assert math.dist(way[-1], (-40.0, 1.0, 1.0)) < 1 and all(-50 < x < -39 and 0.5 < y < 1.5 for x, y, _ in way) and way[0][2] == 3.0, way
    # (and a player who comes there over other ground finds the way in)
    for i in range(10):
        ground.note(0, (-60.0 + i * 0.5, 2.0, 3.0))
    ground.last.clear()
    for i in range(8):
        ground.note(0, (-55.5 + i * 0.5, 2.6, 3.2))
    way = [ground.places[c] for c in ground.route((-50.5, 2.6, 3.2), (-40.0, 1.0, 1.0))]
    assert math.dist(way[-1], (-40.0, 1.0, 1.0)) < 1, way
    # ground beside other ground leads there, but not up a ledge
    ground = g.Ground()
    for place in ((0.0, 0.0, 0.0), (0.7, 0.0, 0.0), (1.5, 0.0, 0.0)):
        ground.note(0, place)
    ground.note(1, (1.5, 1.0, 0.1)), ground.note(1, (1.5, 2.0, 0.1)), ground.note(2, (0.0, -0.9, 0.7))
    assert ground.route((0.0, 0.0, 0.0), (1.5, 2.0, 0.1)) and not any((0, -2, 0) in ways for ways in ground.ways.values())
    # (who stands under a floor that is known does not start on it)
    ground = g.Ground()
    for i in range(12):
        ground.note(0, (i * 0.5, 0.0, 0.9)), ground.note(1, (i * 0.5, 0.3, 0.0))
    assert ground.route((3.0, 0.1, 0.0), (0.0, 0.0, 0.9)) is None or all(ground.places[c][2] < 0.5 for c in ground.route((3.0, 0.1, 0.0), (0.0, 0.0, 0.9))[:1])
    # each map has ground of its own
    game = PlayedGame(2, {})
    probe = m.Probe(None, game.names.get, lambda mem: None)
    probe.mem, one = game, []
    for name in (b"a", b"b", b"a"):
        game.put(game.OPTIONS + g.MAP_NAME, "8s", name)
        one.append(g.ground_of(probe))
    assert one[0] is one[2] is not one[1]
    took = {}
    for known in ("none", "one", "closed"):
        probe = m.Probe(None, {}.get, lambda mem: None)
        now, sticks = {"at": [18.0, 0.0], "yaw": math.pi}, {"left": (0.0, 0.0), "right": (0.0, 0.0)}
        probe.pad_line = lambda text, pad=None: text.startswith("stick") and sticks.update({text.split()[1]: tuple(map(float, text.split()[2:]))})
        probe.control = lambda pad=None: (1, now["yaw"], 0.0)
        before, g.feet = g.feet, lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
        try:
            probe.tick = 0
            first, gaps = g.Walker(probe, 0), {"none": (14.0,), "one": (14.0,), "closed": (-20.0,)}[known]
            for gap in {"none": (), "one": (14.0,), "closed": (14.0, -20.0)}[known]:
                for i in range(int(2 * abs(gap)) + 1):
                    first.ground.note(0, (-3.0, math.copysign(i * 0.5, gap), 0.0))
                for i in range(13):
                    first.ground.note(0, (-3 + i * 0.5, gap, 0.0))
                for i in range(int(2 * abs(gap)) + 1):
                    first.ground.note(0, (3.0, gap - math.copysign(i * 0.5, gap), 0.0))
                for i in range(30):
                    first.ground.note(0, (3 + i * 0.5, 0.0, 0.0))
                for i in range(30):
                    first.ground.note(1, (-3 - i * 0.5, 0.0, 0.0))
                first.ground.last.clear()
            walker, there = g.Walker(probe, 1), (-18.0, 0.0, 0.0)
            for tick in range(20000):
                probe.tick, probe.now, mine = tick, tick / 30.0, (now["at"][0], now["at"][1], 0.0)
                if math.dist(mine, there) < 1:
                    break
                if tick % 3 == 0:
                    walker.step(mine, walker.via(mine, there), 0.2)
                now["yaw"] -= math.radians(sticks["right"][0] * 8)
                x, y = (now["at"][i] + sticks["left"][1] * 0.09 * f(now["yaw"]) for i, f in enumerate((math.cos, math.sin)))
                now["at"] = [x, y] if (x > 0) == (now["at"][0] > 0) or any(abs(y - gap) < 1.5 for gap in gaps) else [now["at"][0], y]
            took[known] = tick
        finally:
            g.feet = before
    assert took["one"] < 1200 and took["closed"] < 3000 and took["one"] * 2 < took["none"], took


@check
def a_shot_goes_by_who_fires_it_and_who_takes_it():
    """{game hits N}: the settings that count for a shot are the hill's for who stands in it, the juggernaut's for a juggernaut,
    and none for anybody else; each type's bits are those its own code asks for."""
    g, m = playing, measuring
    for engine, inside, ones, wants in ((g.KING, 5, 0, (0x29, 0x2a)), (g.KING, 0, 1, (None, None)), (g.JUGGERNAUT, 0, 1, (0x45, 0x6c)),
                                        (g.JUGGERNAUT, 5, 2, (None, None)), (2, 5, 1, (None, None))):
        game = PlayedGame(engine, {})
        game.put(game.player(0) + g.PLAYER_INSIDE, "<h", inside), game.put(game.ENGINE + g.OWN_AT, "<H", ones)
        assert g.trait_of(g.read(game, game.names.get), 0) == wants, (engine, inside, ones)
    for path, name, names in (("hill_and_territories.cpp", "bool c_hill_game_engine::player_has_bonus(", {2: "grants_combat_trait", 3: "bit3", 1: "bit4"}),
                              ("juggernaut.cpp", "bool c_juggernaut_engine::player_has_bonus(", {1: "grants_combat_trait", 2: "bit4", 3: "juggernaut_resists_damage"})):
        with open(os.path.join(ROOT, "src", path)) as f:
            code = f.read()
        code = code[code.index(name):][:800]
        for kind, field in names.items():
            assert re.search(r"== %d\)\s*result = g_current_game->flags22c_bits\.%s;" % (kind, field), code), (path, kind, field)
    with open(os.path.join(ROOT, "include", "globals.h")) as f:
        bits = re.search(r"dword bit0 : 1;\s*dword bit1 : 1;\s*dword grants_combat_trait : 1;\s*dword bit3 : 1;\s*dword bit4 : 1;\s*"
                         r"dword bit5 : 1;\s*dword juggernaut_resists_damage : 1;", f.read())
    assert bits and [m.FIELDS[n][2] for n in (0x29, 0x2a, 0x65, 0x45, 0x6c)] == [2, 3, 4, 4, 6]


@check
def a_kill_that_ends_its_round_is_counted():
    """{game kills 1} where the kill gives the round to the player who made it: on a slow machine the round is over, and the
    other alive again in the next, before a look sees the death. The round's score tells it, and the runner goes on into no
    further round. A round that is over with no point more for the player is no kill."""
    g, m = playing, measuring
    feet, player_at = g.feet, g.player_at
    try:
        g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
        g.player_at = lambda probe, pad=None: 0
        for point, ends, right in ((1, 90, True), (0, 90, False), (1, None, False)):
            game, lines = PlayedGame(2, {0x0: 4, 0x2: 1}), []
            game.names.update({m.OBJECTS: 0x110})      # (a pool with no object in it: nobody is walked to or fired at)
            game.put(0x110, "<I", 0x120)
            game.put(0x120 + g.POOL_DATA, "<I", 0x7c00)
            probe = m.Probe(None, game.names.get, lambda mem: None)
            probe.mem, probe.pad_line = game, lambda text, pad=None: lines.append(text)
            steps, wait, over = g.kills(probe, 1), lambda: True, None
            for tick in range(int(m.PROBE_MOST * 31)):
                probe.tick, probe.now = tick, tick / 30.0
                if tick == ends:
                    game.put(game.ENGINE + g.SCORES, "<h", point)
                    game.put(game.ENGINE + g.GOING, "<i", 2)
                if tick == (ends or 0) + 180 and ends:         # (the next round, with nobody's death seen)
                    game.put(game.ENGINE + g.SCORES, "<h", 0)
                    game.put(game.ENGINE + g.GOING, "<i", 1)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        over = tick
                        break
            assert over is not None and (not m.wrongs(probe.results)) == right, (point, ends, over, probe.results)
            assert not right or over < ends + 180, over
    finally:
        g.feet, g.player_at = feet, player_at


@check
def a_player_ends_its_own_life_only_straight_down():
    """{game dies N} on a made-up player with two grenades a life: a grenade ends the life when it was thrown with the view
    straight down, as far as it goes. A player whose grenades do nothing is given up as soon as they are gone, and one
    look that finds none ends nothing."""
    g, m = playing, measuring

    def dies(harm=True, turn=0.35, blinks=False):
        game, view, state = PlayedGame(2, {}), [20.0], {"up": 0.0, "left": 2, "down": False, "back": 0, "thrown": 0}
        headers, unit = 0x7c00, 0x7000
        game.names.update({m.OBJECTS: 0x110})
        game.put(0x110, "<I", 0x120)
        game.put(0x120 + g.POOL_DATA, "<I", headers)
        game.put(headers + 0x10 * m.HEADER_SIZE + 8, "<I", unit)
        game.put(unit + m.UNIT_WEAPONS, "<4i", -1, -1, -1, -1)

        def line(text, pad=None):
            words = text.split()
            if words[0] == "stick":
                state["up"] = float(words[3])
            elif words[0] == "down" and state["left"] and not state["back"]:
                state["left"] -= 1
                state["thrown"] += 1
                if harm and view[0] < -84:
                    state["back"] = probe.tick + 150
        probe = m.Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.tick, probe.now, probe.pad_line = game, 0, 0.0, line
        probe.control = lambda pad=None: (-1 if state["back"] else 0x10, 0.0, math.radians(view[0]), 0.0, 0.0, False)
        probe.rules = type("Rules", (), {"own": [], "suicide": lambda self, player, tick: self.own.append(player)})()
        steps, wait = g.dies(probe, 2), lambda: True
        for tick in range(6000):
            probe.tick, probe.now = tick, tick / 30.0
            view[0] = max(-85.0, view[0] + state["up"] * turn)
            if state["back"] and tick >= state["back"]:
                state["back"], state["left"], view[0] = 0, 2, 20.0
            game.put(unit + m.UNIT_GRENADES, "<BB", 0 if blinks and tick % 4 else state["left"], 0)
            game.put(game.player(0) + g.PLAYER_UNIT, "<i", -1 if state["back"] else 0x10)
            if wait():
                try:
                    wait = next(steps)
                except StopIteration:
                    break
        assert state["up"] == 0.0, "the look's stick is still held"
        return not m.wrongs(probe.results), state["thrown"], len(probe.rules.own), tick
    feet, player_at = g.feet, g.player_at
    try:
        g.feet = lambda probe, pad=None: ({"look": ("right", 1)}, {"actions": list(range(16)), "inverted": False})
        g.player_at = lambda probe, pad=None: 0
        right, thrown, own, _ = dies()
        assert right and thrown == 2 and own == 2, (right, thrown, own)
        right, thrown, own, _ = dies(blinks=True)
        assert right and thrown == 2 and own == 2, (right, thrown, own)
        right, thrown, own, tick = dies(harm=False)
        assert not right and thrown == 2 and not own and tick < 1500, (right, thrown, own, tick)
    finally:
        g.feet, g.player_at = feet, player_at


@check
def a_walker_finds_its_way_round_a_wall():
    """games.py's Walker brings a made-up player, whose view and feet follow the sticks, to a place behind a wall."""
    g, feet = playing, playing.feet
    g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
    try:
        for wide in (0.0, 3.0, 6.0):
            sticks, at, yaw = {"left": (0.0, 0.0), "right": (0.0, 0.0)}, [0.0, 0.0], [0.0]

            def line(text, pad=None):
                words = text.split()
                if words[0] == "stick":     # (a push of less than 0.3 does nothing)
                    sticks[words[1]] = tuple(x if abs(x) >= 0.3 else 0.0 for x in map(float, words[2:4]))
            probe = measuring.Probe(None, None, None)
            probe.tick, probe.pad_line, probe.control = 0, line, lambda pad=None: (1, yaw[0], 0.0, 0.0, 0.0, False)
            walker, there = g.Walker(probe, 0), (10.0, 0.0, 0.0)
            while probe.tick < 9000 and math.dist(at, there[:2]) > 1:
                walker.step((at[0], at[1], 0.0), there, 0.9)
                for _ in range(4):
                    probe.tick += 1
                    yaw[0] -= math.radians(5) * sticks["right"][0]
                    to = [at[0] + 0.07 * sticks["left"][1] * math.cos(yaw[0]), at[1] + 0.07 * sticks["left"][1] * math.sin(yaw[0])]
                    if not (abs(to[1]) < wide and (at[0] < 5) != (to[0] < 5)):
                        at = to
            assert probe.tick < (400 if not wide else 9000), (wide, probe.tick, at)
            # near enough to stand still, it still turns to the place
            yaw[0], walker = math.radians(11), g.Walker(probe, 0)
            for _ in range(5):
                off = walker.step((9.0, 0.0, 0.0), there, 1.5)
                yaw[0] -= math.radians(20) * sticks["right"][0]
            assert abs(off) < 8 and sticks["left"] == (0.0, 0.0), (off, sticks)
            walker.stop()
            assert set(sticks.values()) == {(0.0, 0.0)}, sticks
    finally:
        g.feet = feet


@check
def a_tie_is_nobodys_and_settled_only_by_its_setting():
    """A round of a game that goes on until one has won so many counts for nobody while two share the first place, and one
    more follows; and the results' places are those of the source's lists of criteria, with setting 0xc and without."""
    g = playing
    with open(os.path.join(ROOT, "src", "game_engine_standings.cpp")) as f:
        code = f.read()
    lists = [[int(x, 0) for x in re.search(r"const byte %s\[\] = \{([^}]*)\}" % name, code).group(1).split(",")][:-1]
             for name in ("g_game_engine_final_criteria_table", "g_game_engine_tiebreaker_criteria_table")]
    # (the settled list goes on with the lives; what else it names counts only for players who left, and for teams)
    assert lists[1][-3:] == [7, 8, 9] and [x for x in lists[1] if x not in lists[0]] == [15, 16, 17, 7, 8, 9], lists
    with open(os.path.join(ROOT, "include", "globals.h")) as f:
        assert "CHECK_OFFSET(s_multiplayer_match_state, score_view, 0x%x)" % g.SCORE_TABLE in f.read()
    assert (g.SCORES - g.SCORE_TABLE, g.SCORES + g.WINS - g.SCORE_TABLE) == (2 * 2, 9 * 2)      # (the criteria's words 2 and 9)
    even, dead = [0] * g.SCORE_WORDS, [0] * g.SCORE_WORDS
    dead[5] = 1
    assert g.standings([even, dead], 0) == [0, 0] and g.standings([even, dead], 1) == [0, 1]
    assert g.standings([dead, even, even], 1) == [2, 0, 0]
    for settled, shown, right in ((0, [0, 0], True), (0, [0, 1], False), (1, [1, 0], True), (1, [0, 0], False)):
        game = PlayedGame(2, {0xa: 50, 0xc: settled})
        for n in (5, 6):        # (a life lost, by the player's own doing: what the game counts there)
            game.put(game.ENGINE + g.SCORE_TABLE + g.SCORE_SIZE + 2 * n, "<h", 1)
        game.run(50)
        game.over()
        assert g.judge_places(game.rules.games[-1], shown)[3] == right, (settled, shown)

    def played(won, more=True, wrong=0):
        """Three rounds: the first ends by the time with nobody ahead, then player 0 wins two; WON: what a tie gives."""
        game = PlayedGame(2, {0xa: 50, 0x0: 4, 0x2: 1})
        wins = 0
        game.run(50)
        if won:
            wins += 1
            game.put(game.ENGINE + g.SCORES + g.WINS, "<h", wins)
        game.over(last=not more)
        for n in range(1, (4 if not wrong else 3) - (1 if not won else 0)) if more else ():
            game.put(game.ENGINE + g.SCORES, "<h", 0)
            game.round(n)
            game.run(5)
            game.put(game.ENGINE + g.SCORES, "<h", 1)
            wins += 1
            game.put(game.ENGINE + g.SCORES + g.WINS, "<h", wins)
            game.run(0.2)
            game.over(last=wins == 2)
            if wins == 2:
                break
        return game.wrongs("score" if more else "time")
    assert played(False) == [], played(False)
    assert "a tie" in played(True), played(True)
    assert "a tie" in played(False, more=False), played(False, more=False)


@check
def a_game_of_two_copies_ends_the_same_on_both():
    """The second copy's final scores are held to the first's, and one that has others is named; {session N} waits until the
    session has so many machines and this copy its part in it, and gives up after two minutes."""
    g, shared = playing, {}
    probes = [measuring.Probe(None, None, None, shared=shared) for _ in range(2)]
    rows = [(0, 0, 3, 1), (1, 1, 2, 0)]
    game = {"rounds": [{"scores": rows}]}
    assert g.same_end(probes[0], game) == []
    assert [v[3] for v in g.same_end(probes[1], game)] == [True]
    other = {"rounds": [{"scores": [(0, 0, 3, 1), (1, 1, 1, 0)]}]}
    assert [v[3] for v in g.same_end(probes[0], other)] == [False]
    assert g.same_end(probes[0], None) == []
    for asked, members, hosts, comes, right in (("1 host", 1, True, 25.0, True), ("1 host", 1, False, 25.0, False),
                                                ("2 guest", 2, False, 0.0, True), ("2", 1, True, 0.0, False), ("1", 1, False, 60.0, True)):
        probe = measuring.Probe(None, None, None, members=lambda: {
            "members": members if probe.now >= comes else 3, "players": members, "hosts": hosts, "leads": hosts})
        name, second = "session " + asked, 0.0
        while not probe.done(name) and second < 200:
            second += 0.5
            probe.look(None, None, second)
        said, = probe.results[-1]["said"]
        assert said[3] == right and (abs(second - comes) < 3 if right else 119 < second < 125), (asked, second, said)


@check
def a_guests_game_ends_by_what_a_guest_keeps():
    """Only the host keeps the state it asks a round for and the tick of a death (game_engine_update_round_clock asks for the first only
    where the copy is no guest): on a guest the end, the clock and a wait are read from what the game sends it."""
    g = playing
    source = " ".join(open(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp"), errors="replace").read().split())
    assert "if (first_mode == %d || globals->requested_round_state == 1)" % g.GUEST in source
    for guest in (False, True):
        game = PlayedGame(2, {0x2: 1}, guest=guest)
        game.run(8)
        game.dies(1)
        game.run(7)
        game.dies(1, score=0)
        game.over()
        assert game.wrongs("score") == [], (guest, g.judge_end(game.rules.games[-1], "score"))
        assert game.wrongs("time") and game.wrongs("menu")
        waits = [d for d in game.rules.games[-1]["deaths"] if d["back"] is not None]
        assert len(waits) == 1 and abs(waits[0]["back"] - waits[0]["tick"] - 150) <= 6, waits
        game = PlayedGame(2, {0xa: 40}, guest=guest)
        game.run(40)
        game.over()
        assert game.wrongs("time") == [] and game.wrongs("menu"), g.judge_end(game.rules.games[-1], "time")
        game = PlayedGame(2, {0xa: 40}, guest=guest)
        game.run(12)                    # (the host's pause screen ends it: no round is over)
        game.put(game.OPTIONS + g.FINISH_FLAG, "<B", 1)
        game.run(0.2)
        assert game.wrongs("menu") == [] and game.wrongs("time"), g.judge_end(game.rules.games[-1], "menu")
        # (a guest that comes in with 29 of the 40 seconds left sees those; a host's round has them all)
        game = PlayedGame(2, {0xa: 40}, guest=guest, wrong={0xa: 29})
        game.run(29)
        game.over()
        assert game.wrongs("time") == ([] if guest else ["the clock"]), g.judge_end(game.rules.games[-1], "time")
        # (the clock of a slow host is behind a guest's own ticks, and ahead of a slow guest's; a host's own is neither)
        for before, after, right in ((20, 9, guest), (20, -9, guest)):
            game = PlayedGame(2, {0xa: 40}, guest=guest)
            game.run(before)
            for _ in range(max(after, 0) * 30):     # (the clock stands still)
                game.tick += 1
                game.rules.look(game, game.tick)
            game.began += after * 30
            game.run(40 + min(after, 0) - before)
            game.over()
            assert game.wrongs("time") == ([] if right else ["the clock"]), (guest, after, g.judge_end(game.rules.games[-1], "time"))


@check
def a_program_that_stops_ends_its_path():
    """The step {program stops} puts no press in the script: the runner ends that copy's program there, its path is good
    wherever it was, and the other copy of the group goes on."""
    steps = [{"line": n, "level": False, "press": True, "pad": 0, "button": "a-button", "screen": 0x9, "row": None,
              "text": "+0 tap a-button", "stops": n == 2} for n in (1, 2)]
    clock, lines = menus.ReadyClock(2), []
    clock.begin("x", 0.0)
    clock.begin("y", 0.0)
    driver = menus.StepDriver("x", steps, {1: 0.0, 2: 10.0}, clock, 0, lines.append, 60.0, 0x9)
    for i in range(1, 6000):
        now = i / 100.0
        driver.see(now, 0x9, None, i)
        driver.poll(now, now, None)
        if driver.over(now):
            break
    assert driver.stopped and "script asks" in driver.over(now) and now < 30, now
    assert len(driver.made) == 2 and lines == ["+0 tap a-button\n"], (driver.made, lines)
    assert clock.done == {"x"} and not clock.failed
    ran = {"presses": [], "screens": [], "settings": {}, "reads known": True, "stop": "the run ended by signal 9 (run.log)",
           "ended": {"stopped": True}, "measurements": ["the lobby: it ends here {program stops}"]}
    assert not menus.path_faults(ran) and "1 of 1 measurements" in menus.path_faults(
        dict(ran, measurements=ran["measurements"] + ["the results: right {page 3}"]))[0]
    ways = [name for name in os.listdir(os.path.join(HERE, "scripts")) if name.startswith("end-link-") and any(
        s.get("stops") for s in menus.ready_steps(PLAY, os.path.join(HERE, "scripts", name))[0])]
    assert len(ways) == 9, ways


@check
def who_carries_a_thing_is_held_to_the_types_settings():
    """The carriers' settings against the source (get_player_speed_multiplier and player_has_bonus), and
    {game takes N} on a made-up level: the player goes to the ball, picks it up and keeps it."""
    g, m = playing, measuring
    bits = {}
    for engines, name, own in (((g.CTF, g.ASSAULT), "ctf_assault", "c_game_engine_markers"), ((g.ODDBALL,), "team_ball_scoring", "c_ball_possession_engine")):
        with open(os.path.join(ROOT, "src", name + ".cpp")) as f:
            body = f.read().split("bool %s::player_has_bonus(" % own)[1].split("\n}")[0]
        asks = dict((int(kind), what) for kind, what in re.findall(r"type == (\d)\)\s*result = ([^;]*);", body))
        declared = "src/ctf_assault.cpp" if name == "ctf_assault" else "include/globals.h"
        bits.update((e, tuple(bit_place(declared, re.search(r"(\w+)$", asks[kind]).group(1)) for kind in (1, 3))) for e in engines)
        assert asks[2].endswith("== 0"), asks
    for engine, (speed, hides, harm, takes) in g.CARRIERS.items():
        assert (m.FIELDS[hides], m.FIELDS[takes]) == (("bit", 0xf0, bits[engine][0]), ("bit", 0xf0, bits[engine][1])), engine
        assert {speed, hides, harm, takes} <= set(m.OFFERED[engine]), engine
    for name, way in (("game_engine_defaults", "c_ball_possession_engine::get_player_speed_multiplier("), ("ctf_assault", "c_game_engine_markers::get_player_speed_multiplier(")):
        with open(os.path.join(ROOT, "src", name + ".cpp")) as f:
            body = f.read().split(way)[1].split("\n}")[0]
        assert [float(x) for x in re.findall(r"result = ([\d.]+)f;", body)] == [1.0] + [g.CARRIER_SPEEDS[n] for n in (1, 2, 0)], way
    assert [g.may_take(*way) for way in ((3, -1, 0), (1, 0, 0), (1, 1, 0), (1, 8, 0), (9, 0, 0), (9, 1, 0), (9, 8, 1))] == [
        True, False, True, True, True, False, True]

    feet = g.feet
    g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": list(range(16)), "inverted": False})
    try:
        for hides, hidden, keeps, wrong in ((1, 0.8, True, []), (0, 0.0, True, []), (1, 0.0, True, ["the carrier's camouflage"]),
                                            (0, 0.8, True, ["the carrier's camouflage"]), (0, 0.0, False, ["the carrier"])):
            game = PlayedGame(3, {0x2b: 1, 0x64: hides})
            headers, units, ball, sticks, yaw = 0x7c00, 0x7000, 0x7800, {"left": (0.0, 0.0), "right": (0.0, 0.0)}, [0.0]
            game.names.update({m.OBJECTS: 0x110, m.MAP_GLOBALS: 0x114})
            game.put(0x110, "<I", 0x120)
            game.put(0x120 + g.POOL_DATA, "<I", headers)
            for index, at in ((0x10, units), (0x11, units + 0x400), (0x12, ball)):
                game.put(headers + index * m.HEADER_SIZE + 8, "<I", at)
            for i in range(2):
                game.put(units + i * 0x400 + m.UNIT_WEAPONS, "<4i", -1, -1, -1, -1)
            game.put(ball + g.UNIT_PLACE, "<3f", 8.0, 1.0, 0.0)
            game.put(game.ENGINE + g.THINGS, "<Iihxxii", 1, 0x12, -1, -1, -1)
            at = [0.0, 0.0]
            probe = m.Probe(None, game.names.get, None)

            def line(text, pad=None):
                words = text.split()
                if words[0] == "stick":
                    sticks[words[1]] = tuple(x if abs(x) >= 0.3 else 0.0 for x in map(float, words[2:4]))
                elif words == ["down", m.BUTTONS[2]] and math.dist(at, (8.0, 1.0)) < 1.3:
                    game.put(game.ENGINE + g.THINGS, "<Iihxxii", 1, 0x12, -1, 0x10, 0x710000)
                    game.put(units + g.UNIT_CAMOUFLAGE, "<f", hidden)
                    probe.until_drop = probe.tick + 90
            probe.pad_line, probe.control, probe.until_drop = line, lambda pad=None: (1, yaw[0], 0.0, 0.0, 0.0, False), None
            tick = 0
            while not probe.done("game takes 5") and tick < 6000:
                tick += 1
                yaw[0] -= math.radians(5) * sticks["right"][0]
                at = [at[0] + 0.07 * sticks["left"][1] * math.cos(yaw[0]), at[1] + 0.07 * sticks["left"][1] * math.sin(yaw[0])]
                game.put(units + g.UNIT_PLACE, "<3f", at[0], at[1], 0.0)
                if not keeps and probe.until_drop and tick >= probe.until_drop:
                    game.put(game.ENGINE + g.THINGS, "<Iihxxii", 1, 0x12, -1, -1, -1)
                probe.look(game, tick, tick / 30.0)
            said = probe.results[-1]["said"]
            assert [v[0] for v in said if not v[3]] == wrong and said[0][3] and tick < 1500, (hides, hidden, keeps, said, tick)
    finally:
        g.feet = feet


@check
def a_scenes_lines_are_held_to_the_profiles():
    """{campaign subtitles} on a made-up scene: lines are spoken, and drawn or not; one signed in player who wants them is
    enough, and the automatic choice goes by the languages."""
    g, m = playing, measuring
    with open(os.path.join(ROOT, "src", "cutscene_draw.cpp")) as f:
        code = f.read()
    colour = [float(x) for x in re.findall(r"= (0\.\d+|1\.0)f;\s*\w+\.green = (0\.\d+)f;\s*\w+\.blue = (1\.0)f;", code)[0]]
    with open(os.path.join(ROOT, "src", "text_layout.cpp")) as f:
        most = float(re.search(r"#define k_maximum_text_brightness (0\.\d+)f", f.read()).group(1))
    assert min(colour) > most       # (then text_set_color darkens it to that)
    colour = [x * most / min(colour) for x in colour]
    assert "(byte *)g_cutscene_globals + 0x%x;" % g.LINE_AT in code
    with open(os.path.join(ROOT, "src", "player_control_gamepad_input.cpp")) as f:
        assert "((byte *)g_cutscene_globals)[%d]" % g.SCENE_AT in f.read()

    def said(choices, drawn, language=0, spoken=0, lines=(5, 6, 7)):
        game = PlayedGame(2, {})
        slots, world, line = 0x4000, 0x140, 0x180
        game.raw += bytes(4 * m.SLOT_SIZE)
        slots = game.SIZE
        game.names.update({m.SLOTS: slots, m.LANGUAGE: 0x110, m.MAP_GLOBALS: 0x114, g.LINE: 0x118, g.TEXT: 0x11c + 4})
        game.put(0x110, "<I", language)
        game.put(0x114, "<I", world - 0xac + 0x40)
        game.put(world - 0xac + 0x40 + m.MAP_LANGUAGE, "<I", spoken)
        game.put(0x118, "<I", line)
        for pad, choice in enumerate(choices):
            if choice is not None:
                game.put(slots + pad * m.SLOT_SIZE, "<I", 0x10)
            game.put(slots + pad * m.SLOT_SIZE + m.PROFILE + m.SUBTITLES_AT, "<B", choice or 0)
        probe = m.Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.tick, probe.now = game, 0, 0.0
        for look, _ in enumerate(g.subtitles(probe)):
            probe.now = look / 10.0
            spoken_now = lines[look // 30 % len(lines)] if lines and look % 30 > 5 else 0
            game.put(line + g.LINE_AT, "<I", spoken_now)
            game.put(0x120, "<4i4f", *((9, 1, -1, 2, 1.0, *colour) if drawn and spoken_now else (2, 0, 0, 0, 1.0, 1.0, 1.0, 1.0)))
        return m.wrongs(probe.results)
    for choices, wants, languages in (((0,), False, (0, 0)), ((1,), True, (0, 0)), ((0, 1), True, (0, 0)), ((2,), False, (3, 0)),
                                      ((0,), True, (3, 0)), ((0, None, 2), False, (3, 3))):
        assert not said(choices, wants, *languages), (choices, languages, said(choices, wants, *languages))
        assert said(choices, not wants, *languages), (choices, languages)
    assert said((0,), False, lines=())


@check
def a_campaigns_steps_are_held_to_its_saves():
    """{campaign ...} on a made-up level: back to the last save, the level again, and a level that was left, with a save of
    the level's own and without one; each is right where the source puts the game, and wrong elsewhere."""
    g, m = playing, measuring

    def said(steps):
        """STEPS: [what is asked, the tick, the save's tick or None, the level]: the verdicts that are wrong."""
        game = PlayedGame(2, {})
        game.names[g.STORE] = 0x200
        game.raw += bytes(0x1000)
        store = game.names[g.STORE] = game.SIZE - 0x2000
        game.put(game.OPTIONS + g.STATE_AT, "<I", g.CAMPAIGN)
        game.put(game.OPTIONS + g.DIFFICULTY, "<h", 2)
        probe = m.Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.now = game, 0.0
        for what, tick, save, level in steps:
            game.put(game.OPTIONS + g.MAP_NAME, "<4s", level.encode())
            game.put(store + g.STORE_SAVED, "<B", save is not None)
            game.put(store + g.STORE_TIME, "<i", 1 if save is None else save)      # (the level before left its own there)
            probe.tick = tick
            for wait in g.campaign_steps(probe, what):
                assert wait(), (what, tick, save)
        return [v[0] for r in probe.results for v in r["said"] if not v[3]]
    assert said([("plays 2", 5, None, "a"), ("saved", 400, None, "a"), ("reverted", 60, None, "a"), ("restarted", 40, None, "a")]) == []
    assert said([("saved", 400, 200, "a"), ("reverted", 230, 200, "a"), ("resumed", 260, 200, "a")]) == []
    assert said([("saved", 400, None, "a"), ("resumed", 450, 420, "a"), ("saved", 700, 420, "a"), ("reverted", 440, 420, "a")]) == []
    assert said([("plays 1", 5, None, "a")]) == ["difficulty"]
    for before, after in (((400, 200), (60, None)), ((400, 200), (1300, 200)), ((400, None), (1000, None)), ((400, 200), (230, 230))):
        assert said([("saved",) + before + ("a",), ("reverted",) + after + ("a",)]) == ["reverted"], (before, after)
    for before, after in (((400, 200), (450, 400)), ((400, None), (60, None)), ((400, None), (700, 600)), ((400, 200), (1300, 200))):
        assert said([("saved",) + before + ("a",), ("resumed",) + after + ("a",)]) == ["resumed"], (before, after)
    assert said([("saved", 400, 200, "a"), ("resumed", 230, 200, "b")]) == ["resumed"]
    assert said([("saved", 400, 200, "a"), ("restarted", 1000, None, "a")]) == ["restarted"]
    # another game played in between is not the one that was left
    assert said([("saved", 400, 200, "a"), ("plays 2", 50, None, "b"), ("resumed", 230, 200, "a")]) == []
    assert said([("saved", 400, 200, "a"), ("plays 2", 50, None, "b"), ("resumed", 230, 200, "b")]) == ["resumed"]


@check
def a_scene_is_skipped_only_when_the_level_goes_back():
    """{campaign skips} on a made-up level: A leaves the scene out (the clock goes back to the scene's save) or brings the
    next level; a scene that takes no A, one that plays to its end, and a level without one are named."""
    g, m = playing, measuring

    def skips(takes=0, ends=None, next_level=False, scene=True):
        game = PlayedGame(2, {})
        store = game.names[g.STORE] = game.SIZE
        game.raw += bytes(0x3000)
        line = 0x180
        game.names[g.LINE] = 0x118
        game.put(0x118, "<I", line)
        game.put(line + g.SCENE_AT, "<B", scene)
        game.put(game.OPTIONS + g.STATE_AT, "<I", g.CAMPAIGN)
        game.put(game.OPTIONS + g.MAP_NAME, "<4s", b"a")
        game.put(store + g.STORE_SAVED, "<B", 1)
        pressed = []
        probe = m.Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.now, probe.tick, probe.pad_line = game, 0.0, 1100, pressed.append
        probe.kept["map"] = g.campaign_state(game, game.names.get)[0]
        for wait in g.campaign_steps(probe, "skips"):
            while not wait():
                probe.now += 0.1
                probe.tick += 3
                if takes and len(pressed) == takes:
                    pressed.append("")
                    if next_level:
                        game.put(game.OPTIONS + g.MAP_NAME, "<4s", b"b")
                    else:
                        game.put(line + g.SCENE_AT, "<B", 0)
                    probe.tick = 2
                if ends and probe.tick > ends:
                    game.put(line + g.SCENE_AT, "<B", 0)
        assert set(pressed) <= {"tap a-button", ""}, pressed
        return not m.wrongs(probe.results)
    assert skips(takes=1) and skips(takes=4) and skips(takes=3, next_level=True)
    assert not skips() and not skips(ends=3000) and not skips(scene=False)


@check
def a_measurement_waits_for_its_game():
    """A step that measures a player can come while the lobby still counts down: it waits for the game and a living player,
    and says after two minutes that none came."""
    g, m = playing, measuring
    for comes, late in ((True, 40.0), (False, 125.0)):
        game = PlayedGame(2, {})
        for i in (0, 1):
            game.put(game.player(i) + g.PLAYER_UNIT, "<i", -1)
        probe = m.Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.now, probe.tick = game, 0.0, 100
        steps, ran = g.steps(probe, "game runs 5"), []
        runs, g.runs = g.runs, lambda probe, seconds: ran.append((probe.now, seconds)) or iter(())
        try:
            wait = next(steps)
            while not wait():
                assert not ran
                probe.now += 0.5
                if comes and probe.now >= late:
                    game.put(game.player(0) + g.PLAYER_UNIT, "<i", 0x10)
            assert list(steps) == [] and abs(probe.now - (late if comes else 120)) < 1, probe.now
        finally:
            g.runs = runs
        assert ran == ([(late, 5)] if comes else []) and bool(m.wrongs(probe.results)) != comes


@check
def a_checkpoint_is_the_levels_own_new_save():
    """{campaign checkpoint} on a made-up level: the player walks until the level makes a save of its own; the one that was
    there before, one with a tick the level has not reached and none at all are not it."""
    g, m = playing, measuring

    def walks(made=None, before=None, most=400.0, scene=None):
        game = PlayedGame(2, {})
        store = game.names[g.STORE] = game.SIZE
        game.raw += bytes(0x3000)
        game.put(game.OPTIONS + g.STATE_AT, "<I", g.CAMPAIGN)
        game.put(game.OPTIONS + g.MAP_NAME, "<4s", b"a")
        game.put(store + g.STORE_SAVED, "<B", before is not None)
        game.put(store + g.STORE_TIME, "<i", before or 0)
        lines = []
        probe = m.Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.now, probe.tick, probe.pad_line = game, 0.0, 1000, lines.append
        if scene is not None:
            probe.kept["scene"] = zlib.crc32(b"a"), scene
        for wait in g.campaign_steps(probe, "checkpoint"):
            while not wait():
                probe.now += 0.1
                probe.tick += 3
                assert probe.now < most
                if made and probe.tick >= made[0]:
                    game.put(store + g.STORE_SAVED, "<B", 1)
                    game.put(store + g.STORE_TIME, "<i", made[1])
        assert lines[-2:] == ["stick left 0 0", "stick right 0 0"], lines[-2:]
        return not m.wrongs(probe.results), probe.kept["save"]
    kept, g.feet = g.feet, lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": [0] * 8, "inverted": 0})
    try:
        assert walks((1600, 1590)) == (True, 1590) and walks((1600, 1590), before=200) == (True, 1590)
        assert walks() == (False, 0) and walks(before=200) == (False, 200)
        assert not walks((1600, 90000))[0]
        # (a save made between the opening scene and this step counts, the one the scene began with does not)
        assert walks(before=990, scene=30) == (True, 990) and walks(before=30, scene=30) == (False, 30)
    finally:
        g.feet = kept


@check
def a_walk_goes_on_past_edges_and_walls():
    """explores() on a made-up piece of ground, 16 across: straight on the player falls off it, and is back in its middle a
    second later with the level's ticks as they were; the way off it is over a bridge on another side."""
    g, m, place = playing, measuring, [0.0, 0.0, 0.0]
    does, falls, dead = {"left": (0.0, 0.0), "right": (0.0, 0.0)}, [], 0
    memory = PlayedGame(2, {})
    probe = m.Probe(None, memory.names.get, lambda mem: None)
    view = [0.0]

    def pad_line(text):
        words = text.split()
        if words[0] == "stick":
            does[words[1]] = float(words[2]), float(words[3])
    probe.mem, probe.now, probe.tick, probe.pad_line = memory, 0.0, 1000, pad_line
    probe.control = lambda pad=None: (-1 if dead else 7, view[0], 0.0, 0.0, 0.0, False)
    kept = g.feet, g.Level
    g.feet = lambda probe, pad=None: ({"ahead": ("left", 1), "turn": ("right", 0)}, {"actions": [0] * 8, "inverted": 0})
    g.Level = lambda probe: type("Ground", (), {"object": staticmethod(lambda index: 0x7000 if index != -1 else None)})
    try:
        for wait in g.explores(probe, lambda: place[0] < -11, 220.0):
            while not wait():
                probe.now, probe.tick = probe.now + 0.1, probe.tick + 3
                bridge = place[0] < 0 and abs(place[1]) < 3
                if dead:
                    dead -= 1
                    if not dead:
                        place[:], view[0], probe.tick = [0.0, 0.0, 0.0], 0.0, 1000
                elif max(abs(place[0]), abs(place[1])) > 8 and not bridge:
                    place[2] -= 1.5
                    if place[2] < -12:
                        falls.append(probe.now)
                        dead = 10
                else:
                    view[0] -= does["right"][0] * 0.25
                    ahead = does["left"][1] * 0.3
                    if not (3 < place[1] < 5 and abs(place[0]) < 2):          # (a wall that holds it)
                        place[0] += ahead * math.cos(view[0])
                    place[1] += ahead * math.sin(view[0]) * (0 if 3 < place[1] < 3.5 and math.sin(view[0]) > 0 and abs(place[0]) < 2 else 1)
                memory.put(0x7000 + g.UNIT_PLACE, "<3f", *place)
    finally:
        g.feet, g.Level = kept
    assert place[0] < -11 and falls and does == {"left": (0.0, 0.0), "right": (0.0, 0.0)}, (place, falls, does)
    print("    over the bridge after %.0f s and %d falls" % (probe.now, len(falls)))


@check
def a_game_is_held_to_its_variant():
    """games.py's look at a made-up game: it finds why the game ended, and a time, rounds, a wait or lives that are not as
    the variant sets them is named, and it alone."""
    def timed(wrong=None, seconds=20, rounds=1):
        game = PlayedGame(2, {0xa: 20, 0x0: 1 if rounds > 1 else 0, 0x2: 5}, 1, wrong=wrong)
        for n in range(rounds):
            if n:
                game.round(n)
            game.run(seconds)
            game.over(n == rounds - 1)
        return game
    assert timed().wrongs("time") == [] and timed(rounds=2).wrongs("time") == []
    assert timed({0xa: 12}, 12).wrongs("time") == ["the clock"]
    assert timed().wrongs("score") == ["the end"] and timed().wrongs("menu") == ["the end"]
    for value, stays, right in ((0, True, True), (0, False, False), (1, False, True), (1, True, False)):
        game = PlayedGame(2, {0xa: 20, 0x0: 1, 0xb: value}, 1)
        for n in range(2):
            if n:
                game.round(n)
            for i in range(12):
                game.put(game.ENGINE + measuring.STATES_AT + i * measuring.STATE_SIZE, "<i", 0x90000 + i + (0 if stays else n << 16))
            game.run(20)
            game.over(n)
        assert game.wrongs("time") == ([] if right else ["the map between rounds"]), (value, stays, game.wrongs("time"))
    short = timed(rounds=2)
    short.rules.games[-1]["rounds"].pop()
    assert short.wrongs("time") == ["rounds"], short.wrongs("time")

    def fought(wrong=None, own=False, lives=0):
        game = PlayedGame(2, {0x2: 1, 0x10: lives}, wrong=wrong)
        game.run(2)
        game.dies(1, own, None)
        game.run(12)
        if not lives:
            game.dies(1, own, 0)
        game.over()
        return game
    assert fought().wrongs("score") == [] and fought(own=True).wrongs("score") == []
    for one, any_death, score, right in ((0, 0, 0, True), (1, 0, -1, True), (1, 1, -2, True), (0, 1, 0, False)):
        game = PlayedGame(2, {0x2: 0, 0x1d: one, 0x1e: any_death, 0x10: 2})
        game.run(2)
        game.dies(1, True, None)
        game.put(game.ENGINE + playing.SCORES + playing.SCORE_SIZE, "<h", score)
        game.run(12)
        game.over()
        assert game.wrongs("menu") == ([] if right else ["points for one's own death"]), (one, any_death, game.wrongs("menu"))
    assert fought({0x11: 3}).wrongs("score") == ["respawn time"]
    assert fought({0x12: 0}, True).wrongs("score") == ["respawn time"] and fought({0x12: 0}).wrongs("score") == []
    assert fought(lives=2).wrongs("menu") == [] and fought(lives=1).wrongs("left") == []
    assert fought({0x10: 3}, lives=2).wrongs("menu") == ["lives"]
    level = fought()
    assert [d["back"] is not None for d in level.rules.games[-1]["deaths"]] == [True, False]
    assert not playing.near(playing.read(level, level.names.get), 99) and playing.near({"going": 1, "clock": 3}, 3)
    assert [playing.team_score(way, (3, 1)) for way in (0, 1, 2)] == [4, 1, 3] and [
        playing.team_score(way, (-1, 0)) for way in (0, 1, 2)] == [-1, 0, 0]
    # (both on one side from the start: the game goes on, so what ended it is the pause screen; of two sides one must not go)
    for sides, asked, right in (((0, 0), "menu", True), ((0, 0), "left", False), ((0, 1), "menu", True)):
        game = PlayedGame(2, {0xa: 300, 0x5b: 1}, teams=sides)
        game.run(5)
        game.over()
        assert game.wrongs(asked) == ([] if right else ["the end"]), (sides, asked, game.wrongs(asked))
    for way, shown, right in ((0, 4, True), (0, 3, False), (1, 1, True), (2, 3, True), (2, 4, False)):
        game = PlayedGame(2, {0xa: 20, 0x5b: 1, 0x17: way}, teams=(1, 1))
        for i, score in enumerate((3, 1)):
            game.put(game.ENGINE + playing.SCORES + i * playing.SCORE_SIZE, "<h", score)
        game.put(game.ENGINE + playing.TEAM_SCORES + playing.TEAM_SCORE_SIZE, "<h", shown)
        game.run(20)
        game.over()
        assert game.wrongs("time") == ([] if right else ["team scoring"]), (way, shown, game.wrongs("time"))
    hills = {"hills": [[0, 0, 3, 298], [0, 1, 301, 300], [0, 2, 603, 298]]}
    assert playing.judge_hills(hills, 10)[3] and not playing.judge_hills(hills, 15)[3] and not playing.judge_hills(hills, 0)[3]


@check
def who_may_come_back_and_when_is_held_to_the_variant():
    """The wait for the next life with teams, by setting 0x19 (with the first of the side, in waves, each for itself), and
    how many of a side may play at once, by 0x5a and 0x6f: each against the source, a game that keeps to it, and one that
    does something else."""
    g = playing
    with open(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp")) as f:
        code = " ".join(f.read().split())
    assert "if (game_engine_is_team_variant()) mode = g_current_game->team_respawn_mode;" in code
    with open(os.path.join(ROOT, "include", "globals.h")) as f:
        assert "CHECK_OFFSET(s_current_game, team_respawn_mode, 0x%x);" % (
            measuring.VARIANT_AT + measuring.FIELDS[0x19][1]) in f.read()
    assert "long next = (now / interval + 1) * interval; while (next < now + delay) next += interval;" in code
    with open(os.path.join(ROOT, "src", "game_engine_respawn_rules.cpp")) as f:
        code = " ".join(f.read().split())
    assert "0x%x" % (measuring.VARIANT_AT + measuring.FIELDS[0x5a][1]) == "0x1b4" and "g_current_game->living_player_limit > living_count" in code
    assert ">> %d) & 1)" % measuring.FIELDS[0x6f][2] in code and "if (minimum <= 2) minimum = 2;" in code

    def together(way, does=None):
        game = PlayedGame(2, {0x5b: 1, 0x19: way, 0x11: 15, 0x12: 0, 0xa: 300}, 4, teams=(0, 0, 0, 1), wrong=does)
        for i, seconds in ((0, 4), (1, 3), (3, 2), (2, 20)):
            game.run(seconds)
            game.dies(i, True)
        game.run(20)
        game.over()
        return game.rules.games[-1], game.wrongs("menu")
    for way in (0, 1, 2):
        game, wrong = together(way)
        assert wrong == [], (way, wrong, game["deaths"])
        for other in {0, 1, 2} - {way}:
            assert together(way, {0x19: other})[1] == ["respawn time"], (way, other)

    with open(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp")) as f:
        code = " ".join(f.read().split())
    assert "else if (!(flags & 0x4000) && !player_is_out_of_lives(player_index)) result = true;" in code
    assert "if (game_engine_player_is_in_play(player_index) && game_engine_is_round_active()) { if (player->respawn_ticks > 0)" in code
    alone, sides = (0, 1, 2, 3), (0, 0, 0, 1)
    even = {0x5b: 1, 0x19: 2, 0x6f: 1}
    for variant, teams, side, most, hurries, right in (
            ({0x5a: 2}, alone, (0,) * 4, 2, False, True), ({0x5a: 2}, alone, (0,) * 4, 0, False, False),
            ({0x5a: 2}, alone, (0,) * 4, 2, True, False), ({0x5a: 3}, alone, (0,) * 4, 2, False, False),
            (even, sides, sides, 2, False, True), (even, sides, sides, 0, False, False),
            ({0x5b: 1, 0x19: 2}, sides, sides, 0, False, True)):
        game = PlayedGame(2, {0x11: 5, 0x12: 0, 0xa: 300, **variant}, 4, teams=teams)
        game.teams, game.most, game.hurries = side, most, hurries
        for i in (0, 1, 2):
            game.run(4)
            game.dies(i, True)
        game.run(12)
        game.over()
        wrong = game.wrongs("menu")
        assert wrong == ([] if right else ["players at once"]), (variant, most, hurries, g.judge_end(game.rules.games[-1], "menu"))


@check
def a_film_comes_when_nobody_presses():
    """The film over an idle title: {film comes} is good when it opens after the game's own wait with the music over, runs
    to its last picture and gives the screen and the music back; one that is early, plays under the music, is cut off or
    leaves another screen is named, and so is none. {film ends BUTTON} makes one press and wants the screen left alone;
    {film stays away} wants none. And while one is watched the runner's own tap stays away."""
    g = playing
    with open(os.path.join(ROOT, "src", "user_interface_attract_mode.cpp")) as f:
        assert "idle_time >= g_attract_mode_delay && idle_screen" in f.read()
    at = {showing.FILM: 0x100, g.MENUS: 0x200, g.LAST_FILM: 0x140, g.IDLE_WAIT: 0x144}
    good = {"opens": 75.1, "quiet": 70.0, "length": 40, "pictures": 40, "music": 6.0, "after": (0x9, [1, 1])}

    def watch(name, **other):
        does, mem, lines = dict(good, **other), FakeMemory(0x3000), []

        def put(where, value, size=4):
            mem.data[where:where + size] = value.to_bytes(size, "little")
        front = [(0x9, [1, 1])]
        probe = measuring.Probe(lines.append, at.get, None, front=lambda: front[0])
        put(at[g.IDLE_WAIT], 75000), put(at[g.LAST_FILM], 20000), put(at[g.MENUS] + g.LAST_PRESS, 12000)
        closed, second = None, 0.0
        while not probe.done(name) and second < 400:
            second += 0.05
            pressed = [line for line in lines if "tap" in line]
            opened = does["opens"] is not None and second >= does["opens"]
            if opened and closed is None and (second >= does["opens"] + does["length"] or pressed and does.get("ends", True)):
                closed = second
                put(at[g.LAST_FILM], 20000 + int(second * 1000))
                front[0] = does["after"]
            shown = opened and closed is None
            put(at[g.MENUS] + g.MENU_TIME, 20000 + int(second * 1000))
            put(at[g.MENUS] + g.MUSIC, int(second < does["quiet"] or closed is not None and second > closed + does["music"]))
            put(0x100, 1, 1), put(0x100 + showing.FILM_PLAYS, 0x2000 if shown else 0), put(0x100 + showing.FILM_FLAGS, 0xe)
            put(0x2008, 40), put(0x200c, min(int(second - (does["opens"] or 0)) + 1, does["pictures"]) if shown else 0)
            probe.look(mem, None, second)
        assert len([line for line in lines if "tap" in line]) <= 1
        return [v[0] for v in probe.results[-1]["said"] if not v[3]], lines
    assert watch("film comes") == ([], []), watch("film comes")
    for wrong, named in (({"opens": 60.0, "quiet": 50.0}, "the film"), ({"opens": None}, "the film"), ({"quiet": 999.0}, "the music"),
                         ({"pictures": 20}, "the film"), ({"music": 90.0}, "the music"), ({"after": (0xa, [1, 1])}, "the screen")):
        assert named in watch("film comes", **wrong)[0], (wrong, watch("film comes", **wrong))
    assert watch("film ends a-button") == ([], ["+0 tap a-button\n"]), watch("film ends a-button")
    assert watch("film ends a-button", after=(0x13, [1, 2]))[0] == ["the screen"]
    assert "the press" in watch("film ends a-button", ends=False)[0]
    assert watch("film stays away", opens=None, quiet=0.0)[0] == [] and watch("film stays away")[0] == ["the film"]
    lines = []
    driver = menus.StepDriver("x", [], {}, menus.ReadyClock(1), 0, lines.append, 60.0, "any")
    driver.prober = measuring.Probe(None, None, None)
    driver.end_film()
    assert len(lines) == 1
    driver.prober.done("film comes")
    driver.end_film()
    assert len(lines) == 1


@check
def kept_saves_go_from_one_path_to_the_next():
    """--saves-new and --saves: both programs' commands put the saves' two
    drives in the named folder, each program in one of its own; a script on
    kept saves names a folder another script makes."""
    made, used = set(), set()
    for path in scripts():
        own, _ = menus.script_settings(path)
        for option, those in (("--saves-new", made), ("--saves", used)):
            if option in own:
                those.add(own[option][-1])
    assert used and used <= made, (sorted(used), sorted(made))
    folder, there = menus.saves_folder({"--saves": ["x"]}), menus.saves_folder({"--saves-new": ["x"]}, "-windows")
    assert os.path.basename(folder) == "x" and os.path.basename(there) == "x-windows"
    assert menus.saves_folder({}) is None
    hurt = menus.saves_folder({"--saves": ["x"], "--saves-harm": ["cut"]}, "-windows")
    assert os.path.basename(hurt) == "x-cut-windows"
    env = menus.saves_env(folder)
    assert env == ["HALO2_PORT_DRIVE_U=" + os.path.join(folder, "u"), "HALO2_PORT_DRIVE_T=" + os.path.join(folder, "t")]


@check
def a_press_is_timed_to_its_first_changed_picture():
    """run.py's answers: from a press to the game's read, to the change of the
    screens or of the row in focus, and to the first picture made after it;
    the picture that was being made as the change was seen does not count. A
    press that changed nothing, or whose picture never came, has no time."""
    rows = [{"line": n, "run second": at, "note": "n%d" % n, "read": read and {"second": read, "before": read - 0.01}}
            for n, at, read in ((5, 10.0, 10.04), (6, 12.0, 12.03), (7, 14.0, None), (8, 16.0, 16.05), (9, 18.0, 18.1))]
    pictures = [(10.0 + i / 30.0, 100 + i) for i in range(30 * 8)]          # up to 18.0 s
    focus = [(9.0, "5.4", 6, 1, 5), (10.06, "5.4", 6, 2, 5), (18.2, "5.4", 6, 3, 5)]
    watch = [(1.0, {}), (16.55, {})]
    menus.answers(rows, focus, watch, pictures)
    assert [r["answer"] and r["answer"][:2] for r in rows] == [[10.04, 10.06], None, None, [16.05, 16.55], None], rows
    # (the change at 10.06 is seen beside picture 101, so the first one made after it is 103)
    assert abs(rows[0]["answer"][2] - 10.1) < 0.01 and abs(rows[3]["answer"][2] - 16.6) < 0.01, rows
    lines = menus.answer_lines(rows)
    assert lines[0].startswith("press to picture: 2 presses, median 0.10 s, longest 0.60 s"), lines
    assert "line 8, n8" in lines[1] and "0.50 to the change" in lines[1], lines
    assert menus.answer_lines([dict(r, answer=None) for r in rows]) == []


def made_up_frames(places, frame=0.05, cpu=0.2):
    """A Watcher's samples of a menu at a frame each FRAME seconds from second 0
    and frame 100 on: PLACES gives for each frame (topmost screen, moves,
    opening ms, going ms)."""
    return [(round(i * frame, 4), 100 + i, int(1000 * i * frame), i * cpu, i * 0.01, i * 0.002, i * 4096, 0,
             top, int(opens + goes > 0), opens, goes) for i, (top, opens, goes) in enumerate(places)]


@check
def the_frames_of_a_press_are_counted_to_its_finished_screen():
    """Frames with a known answer: a screen that goes for four frames while the
    next one opens for six, a move of the focus on a screen that stays, a
    screen that comes and goes by itself before the one the next press finds,
    and presses with nothing to count."""
    still, new, between = (0x6, 0, 0), (0x13, 0, 0), (0xb6, 0, 0)
    opening = [(0x13, 320, 250)] * 4 + [(0x13, 320, 0)] * 2
    samples = made_up_frames([still] * 10 + opening + [new] * 10)
    parts = dict((n, {"us": 0.05, "game": 0.004, "wait": 0.04, "vertex": 0.001, "pace": 0.005, "draws": 9.0})
                 for n in range(101, 130))
    # pressed in frame 107, read in frame 109, moving from 110 to 115: finished with frame 117
    got = counting.press_frames(samples, parts, 0.36, 0.46, 0.51, 0x13, 1.2)
    assert (got["frames"], got["to read"], got["moves"], got["opens"], got["goes"]) == (10, 2, 6, 320, 250), got
    assert abs(got["seconds"] - 0.49) < 0.001 and abs(got["cpu"] - 2.0) < 0.001 and abs(got["run"] - 0.1) < 0.001, got
    assert abs(got["drawing"]["wait"] - 0.4) < 0.001 and "draws" not in got["drawing"] and "us" not in got["drawing"], got
    assert abs(got["game"] - 0.04) < 0.001 and abs(got["pace"] - 0.05) < 0.001 and got["bytes"] == 40960, got
    # the focus moves on a screen that stays: the runner's own look says when
    got = counting.press_frames(made_up_frames([still] * 20), {}, 0.36, 0.41, 0.41, 0x6, 0.9)
    assert (got["frames"], got["to read"], got["moves"], got["drawing"]) == (2, 1, 0, {}), got
    # a screen of its own in between: the one the next press finds is the finished one
    twice = made_up_frames([still] * 5 + [(0xb6, 250, 0)] * 3 + [between] * 4 + [(0x13, 0, 250)] * 3 + [new] * 5)
    got = counting.press_frames(twice, {}, 0.16, 0.21, 0.26, 0x13, 0.99)
    assert (got["frames"], got["moves"], got["opens"], got["goes"]) == (13, 6, 250, 250), got
    # never at rest before the next press; and a press from before the first sample
    assert counting.press_frames(samples, {}, 0.36, 0.46, 0.51, 0x13, 0.7) is None
    assert counting.press_frames(samples, {}, -1.0, 0.46, 0.51, 0x13, 1.2) is None
    # into the rows, and in words; a press that changed nothing has none
    rows = [{"line": 1, "note": "one", "run second": 0.36, "read": {"second": 0.46, "before": 0.45, "on": 0x6}},
            {"line": 2, "note": "two", "run second": 1.2, "read": {"second": 1.21, "before": 1.2, "on": 0x13},
             "top after": 0x13}, {"line": 3, "note": "three", "run second": 1.22, "read": None}]
    counting.timed_presses(rows, [0.51], samples, parts)
    assert rows[0]["frames"]["frames"] == 10 and rows[1]["frames"] is None and rows[2]["frames"] is None, rows
    text = "\n".join(counting.frame_lines(rows))
    assert "1 presses, median 10 frames" in text and "line 1, one" in text and "80%" in text, text
    assert counting.frame_lines(rows[1:]) == []
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "x.tsv")
        counting.write_samples(path, samples)
        assert counting.read_samples(path) == samples
        with open(path, "w") as f:
            f.write("frame\tus\tgame\twait\tdraws\n1\t50000\t4000\t40000\t9\n2\t500")     # (its last row cut short)
        assert counting.read_parts(path) == {1: {"us": 0.05, "game": 0.004, "wait": 0.04, "draws": 9 / 1e6}}
        assert counting.read_parts(path + "-none") == {} and counting.read_samples(path + "-none") == []


FRAMES_STAND_IN = """
/* a program whose memory is laid out as the window manager's: a screen that
   opens for ten frames, then stands still, one frame each 20 ms */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static unsigned char manager[0x700], screen[0x80], old[0x80];
static unsigned int frames;
static void put(unsigned char *at, unsigned int value) { memcpy(at, &value, 4); }
int main(void)
{
	struct timespec frame = {0, 20000000};
	int i;
	put(manager + 0x40c, (unsigned int)(size_t)screen);
	put(screen + 0x70, 0x13); put(screen + 0x34, 0); put(screen + 0x54, 320);
	put(manager + 0x40c + 0x28, (unsigned int)(size_t)old);
	put(old + 0x70, 0x6); put(old + 0x34, 3); put(old + 0x54, 250);
	printf("%u %u\\n", (unsigned int)(size_t)manager, (unsigned int)(size_t)&frames);
	fflush(stdout);
	for (i = 0; i < 60; i++)
	{
		if (i == 10) { put(screen + 0x34, 4); put(manager + 0x40c + 0x28, 0); }
		put(manager + 0x20, i * 20);
		nanosleep(&frame, 0);
		frames++;
	}
	return 0;
}
"""


@check
def the_frames_are_read_from_a_running_program():
    """The Watcher on a small 32-bit program: a sample for each frame, the
    opening and the going screen for as long as they move, and an end by itself
    when the program ends. Its places in the channels are the source's (clang)."""
    with tempfile.TemporaryDirectory() as d:
        src, image = os.path.join(d, "frames.c"), os.path.join(d, "frames")
        with open(src, "w") as f:
            f.write(FRAMES_STAND_IN)
        p = subprocess.run(["clang", "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            not_built(p)
        game = subprocess.Popen([image], stdout=subprocess.PIPE, text=True)
        manager, frames = [int(x) for x in game.stdout.readline().split()]
        watcher = counting.Watcher(game.pid, lambda: {"manager": manager, "frames": (frames, "<I"), "jobs": None},
                                   menus.WINDOWS, time.time(), every=0.002)
        watcher.start()
        game.wait(60)
        watcher.join(10)
        assert not watcher.is_alive(), "the watcher outlives its program"
        got = watcher.samples
        assert len(set(s[1] for s in got)) >= 50 and got[-1][8] == 0x13, got[-3:]
        moving = [s for s in got if s[9]]
        assert moving and all(s[8:] == (0x13, 1, 320, 250) for s in moving) and moving[-1][1] in (9, 10), moving[-2:]
        assert all(b[3] >= a[3] and b[4] >= a[4] for a, b in zip(got, got[1:])), "a processor time that goes back"


@check
def every_place_holds_what_its_setting_asks():
    """settings.py's look at a map's places for vehicles, on a made-up level:
    what stands at each and how long an empty one waits are as the settings
    ask, whatever they ask; one other vehicle, one that should not be there
    and one wait of another length are each named, and so is a thing that comes
    before its wait is over. A place another game type uses is left out."""
    m = measuring

    def level(choices, respawn=0, faults=(), comes=None):
        game = PlayedLevel()
        at = dict((name, game.room(0x4000)) for name in ("scenario", "places", "engine", "tags", "rules", "data", "list", "pool",
                                                         "headers", "things", "collection", "globals"))
        for name, where in ((m.SCENARIO, "scenario"), (m.ENGINE, "engine"), (m.TAGS, "tags"), (m.MAP_GLOBALS, "globals"),
                            (m.OBJECTS, "pool")):
            game.put(game.names[name], "<I", at[where])
        game.put(at["globals"] + m.RULES_TAG, "<I", 0xe0010005)
        game.put(at["tags"] + 5 * 16 + 8, "<I", at["rules"])
        game.put(at["tags"] + 6 * 16 + 8, "<I", at["collection"])
        game.put(at["collection"] + 8, "<h", 12)
        game.put(at["rules"] + m.RULES_DATA, "<I", at["data"])
        game.put(at["data"] + m.RULES_OBJECTS, "<I", at["list"])
        for i in range(12):
            game.put(at["list"] + i * 8 + 4, "<I", 0xe0000100 + i)
        game.put(at["pool"] + m.POOL_COUNT, "<I", 16)
        game.put(at["pool"] + m.POOL_DATA, "<I", at["headers"])
        game.put(game.options + m.VARIANT_AT + m.RESPAWN_AT, "<B7B", respawn, *choices)
        game.put(at["scenario"] + m.PLACES, "<II", 9, at["places"])
        game.places = []
        # one more of the first kind, which another game type uses: empty, its wait as the level began it
        place = at["places"] + 8 * m.PLACE_SIZE
        game.put(place + m.PLACE_SECONDS, "<h", 20)
        game.put(place + m.PLACE_KIND, "<b", 1)
        game.put(at["engine"] + m.STATES_AT + 8 * m.STATE_SIZE, "<ih", -1, -1 if "used" in faults else 1)
        for i in range(8):                      # a place of each kind, and the first (kind 0: not a vehicle's)
            place = at["places"] + i * m.PLACE_SIZE
            seconds = 20 if i % 2 else 0        # (its own, or its collection's)
            game.put(place + m.PLACE_SECONDS, "<h", seconds)
            game.put(place + m.PLACE_KIND, "<b", i)
            game.put(place + m.PLACE_GROUP, "<4sI", b"chev", 0xe0000006)
            asked = m.CHOICES[i].get(choices[i - 1]) if i else None
            stands = 0x50 if asked is None else None if asked == m.NOTHING else 0x100 + (4 if asked == m.ANY and i == 4 else 2 if
                                                                                         asked == m.ANY and i in (3, 5) else
                                                                                         7 if asked == m.ANY and i > 5 else
                                                                                         0 if asked == m.ANY else asked)
            if "another" in faults and i == 1:
                stands = 0x51
            if "there" in faults and i == 2:
                stands = 0x52
            game.put(at["headers"] + i * m.HEADER_SIZE + 8, "<I", at["things"] + i * 0x100)
            game.put(at["things"] + i * 0x100, "<I", 0xe0000000 | (stands or 0))
            game.put(at["engine"] + m.STATES_AT + i * m.STATE_SIZE, "<i", -1 if stands is None else 0x30000 + i)
            if stands is None:
                wait = m.waited(seconds or 12, respawn)
                game.places.append((at["engine"] + m.STATES_AT + i * m.STATE_SIZE + 4, wait * 2 if "wait" in faults and wait > 0 else wait))
        probe = m.Probe(game.line, game.names.get, lambda mem: game.session)
        name = "variant places here"
        probe.done(name)
        for now in range(4000):
            for where, wait in game.places:     # (set and counted down in the same second, and begun again at its end)
                turn = wait // 2 if "cut" in faults else wait       # (a wait that begins again before it is over)
                game.put(where, "<h", wait if wait < 0 else wait - 1 - now // 10 % turn)
                if comes and now >= comes * 10:             # (something stands there from this second on)
                    game.put(where - 4, "<i", 0x30001)
            probe.look(game, now * 3, now / 10.0)
            if probe.done(name):
                break
        assert m.finished(probe.results[0]), probe.results
        level.again = sorted(set(round(tick / m.TICKS) for _, tick in probe.results[0]["again"]))
        return m.wrongs(probe.results)
    for choices in ([0] * 7, [1] * 7, [2] * 7, [7, 7, 4, 4, 4, 6, 6], [6, 6, 3, 3, 3, 5, 5], [7, 1, 0, 4, 2, 6, 3]):
        for respawn in range(4):
            assert not level(choices, respawn), (choices, respawn, level(choices, respawn))
    wrong = level([1] * 7, 0, ("another",))
    assert len(wrong) == 1 and wrong[0].startswith("places 1, ") and "1 not as asked" in wrong[0], wrong
    wrong = level([7] * 2 + [4] * 3 + [6] * 2, 2, ("there",))
    assert len(wrong) == 1 and wrong[0].startswith("places 2, "), wrong
    # (the same place, were it the game's, would have to be as asked)
    wrong = level([1] * 7, 1, ("used",))
    assert len(wrong) == 1 and wrong[0].startswith("places 1, ") and "1 not as asked" in wrong[0], wrong
    wrong = level([7] * 2 + [4] * 3 + [6] * 2, 3, ("wait",))
    assert len(wrong) == 1 and wrong[0].startswith("respawn, "), wrong
    # what comes back does so after its wait: half of the seconds (10 and 6), not all of them
    nothing = [7] * 2 + [4] * 3 + [6] * 2
    assert not level(nothing, 2, comes=8) and not level(nothing, 1)
    for respawn, comes in ((2, 16), (0, 8), (1, 8)):
        wrong = level(nothing, respawn, comes=comes)
        assert len(wrong) == 1 and wrong[0].startswith("respawn, ") and " came, after %.1f" % comes in wrong[0], wrong
    # and where nothing is placed, the wait begins again when it is over, and not sooner
    for respawn, again in ((0, [12, 20]), (1, []), (2, [6, 10]), (3, [24, 40])):
        assert not level(nothing, respawn) and level.again == again, (respawn, level.again)
    wrong = level(nothing, 2, ("cut",))
    assert len(wrong) == 1 and " began again, after 3.0, " in wrong[0] and " 5.0 s" in wrong[0], wrong
    # a wait too long to be seen whole: what is left of the level's first one
    for asks, seen, tick, right in ((250, 246, 160, True), (165, 158, 244, True), (100, 99, 204, True), (500, 246, 160, False),
                                    (125, 246, 160, False), (30, 1, 160, False), (-1, -1, 160, True), (-1, 120, 160, False)):
        assert m.wait_right(asks, seen, tick) == right, (asks, seen, tick)


# a 32-bit program that makes the steps it is told, one a line, in a folder
STEPS_PROGRAM = r"""
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static char bytes[4096];
int main(int count, char **words)
{
	char line[512], what[32], place[256], from[256], at[1024];
	while (count == 3 && fgets(line, sizeof(line), stdin))
	{
		int file, in, answer = 0, n = sscanf(line, "%31s %255s %255s", what, place, from);
		ssize_t size = 0, half;
		if (n < 2)
			return 2;
		snprintf(at, sizeof(at), "%s/%s", words[2], from);
		if (n == 3 && (in = open(at, O_RDONLY)) >= 0)
		{
			size = read(in, bytes, sizeof(bytes));
			close(in);
		}
		snprintf(at, sizeof(at), "%s/%s", words[1], place);
		half = strcmp(what, "parts") == 0 ? size - 20 : size;
		if (strcmp(what, "wait") == 0)
			usleep(1000 * (unsigned)strtoul(place, NULL, 10));
		else if (strcmp(what, "folder") == 0)
			answer = mkdir(at, 0777);
		else if (strcmp(what, "delete") == 0)
			answer = unlink(at);
		else if (strcmp(what, "remove") == 0)
			answer = rmdir(at);
		else if ((file = open(at, O_WRONLY | O_CREAT, 0666)) < 0)
			answer = -1;
		else
		{
			if (write(file, bytes, (size_t)half) != half || (half != size && write(file, bytes + half, 20) != 20))
				answer = -1;
			n = errno;
			close(file);
			errno = n;
		}
		puts(answer < 0 ? strerror(errno) : "0");
		fflush(stdout);
	}
	return 0;
}
"""


@check
def every_step_of_a_save_is_judged():
    """saves.py and disk_test_library.c on a small 32-bit program that makes
    a save, writes over it in place, gives it another name as the game does
    (a new one made, the old one deleted, and only then the new one's bytes)
    and deletes it: each step is seen, and those that would leave neither the
    old nor the new one are named; on a full disk a write fails with its
    reason; a program told to stop is gone before its step."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        def at(*parts):
            return os.path.join(d, *parts)
        source, program, library = at("steps.c"), at("steps"), at("disk.so")
        with open(source, "w") as f:
            f.write(STEPS_PROGRAM)
        p = subprocess.run(["gcc", "-m32", "-D_FILE_OFFSET_BITS=64", "-o", program, source], capture_output=True,
                           text=True) if shutil.which("gcc") else None
        if p is None or p.returncode:
            raise Skip("no 32-bit C compiler")
        assert keeping.build(library) is None
        old, new = (keeping.sign(bytes([i]) * 480 + bytes(20)) for i in (1, 2))
        assert keeping.signed(old) and not keeping.signed(old[:-1] + b"\0")
        for name, data in (("old", old), ("new", new), ("name-a", "Kind: a".encode("utf-16le")),
                           ("name-b", "Kind: b".encode("utf-16le"))):
            with open(at(name), "wb") as f:
                f.write(data)

        def run(name, lines, **env):
            os.makedirs(at(name, "u"), exist_ok=True)
            os.makedirs(at(name + ".keep"), exist_ok=True)
            p = subprocess.run([program, at(name, "u"), d], input="".join(x + "\n" for x in lines), text=True, capture_output=True,
                               env=dict(os.environ, LD_PRELOAD=library, HALO2_MENUS_DISK=at(name, "u"), HALO2_MENUS_DISK_LOG=at(
                                   name + ".log"), HALO2_MENUS_DISK_KEEP=at(name + ".keep"), **env))
            return p.returncode, p.stdout.split("\n")[:-1]

        def make(folder, name):
            return ["folder " + folder, "whole %s/savename.port %s" % (folder, name)]
        wait = ["wait %d" % (keeping.ACTION_MS + 200)]
        status, said = run("all", make("1", "name-a") + ["whole 1/profile old"] + wait + ["parts 1/profile new"] + wait +
                           make("2", "name-b") + ["delete 1/savename.port", "delete 1/profile", "remove 1", "parts 2/profile old"] +
                           wait + ["delete 2/savename.port", "delete 2/profile", "remove 2"])
        assert status == 0 and set(said) == {"0"}, (status, said)
        lines, lost = keeping.steps_table(at("all.keep"), at("all.log"), at("all"))
        kinds = [re.sub(r"^action \d+: |; .*", "", x) for x in lines if x.startswith("action")]
        assert kinds == ["a save made", "a save changed or renamed", "a save changed or renamed", "a save deleted"], lines
        bad = [x.split()[2:4] for x in lines if "LOST: neither" in x]
        # (in place: after its first part is written, until its signature is;
        # renamed: from the old one's name gone to the new one's signature)
        assert [x[1] for x in bad] == ["write", "delete", "remove", "open", "write", "write"], (bad, lines)
        assert sum("LOST" in x for x in lines) == lost
        # the same with no library, from looks at the folder: the states between, one after another
        states = [keeping.saves_in(at("all.keep", "%04d" % n)) for n in range(1, 23)]
        looks, times = iter(states), dict((s[0], s[5]) for s in keeping.read_log(at("all.log")))
        seen = keeping.watch("", lambda: False, lambda: next(looks, states[-1]), 0)
        assert [s for _, s in seen] == [s for s, before in zip(states, [None] + states) if s != before], seen
        table, caught = keeping.watched_table([(times[n], s) for n, s in enumerate(states, 1) if n == 1 or s != states[n - 2]])
        assert caught == sum("LOST" in x for x in table) >= 1 and "neither the old nor the new one" in "".join(table), table
        status, said = run("full", make("1", "name-a") + ["whole 1/profile old"], HALO2_MENUS_DISK_FULL="4")
        assert status == 0 and said[:2] == ["0", "0"] and said[2] == "No space left on device", said
        assert [s for s, _, _ in keeping.saves_in(at("full")).values()] == ["no file"], keeping.saves_in(at("full"))
        status, said = run("stop", make("1", "name-a") + ["whole 1/profile old"], HALO2_MENUS_DISK_STOP="6")
        assert status == -signal.SIGKILL and [s for s, _, _ in keeping.saves_in(at("stop")).values()] == ["damaged"], (
            status, said, keeping.saves_in(at("stop")))


@check
def saves_are_copied_and_damaged_for_a_test():
    """saves.py's folders for a test: as many whole saves as asked for, each
    with a name of its own, and one save damaged in each way, the others left
    alone."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        first, name = os.path.join(d, "a", "u", "00000001"), "Kind: somebody"
        os.makedirs(first)
        for n, data in ((keeping.NAME_FILE, name.encode("utf-16le")), (
                "profile", keeping.sign("somebody".encode("utf-16le") + bytes(100) + bytes(20)))):
            with open(os.path.join(first, n), "wb") as f:
                f.write(data)
        keeping.many(os.path.join(d, "a"), os.path.join(d, "b"), 30)
        found = keeping.saves_in(os.path.join(d, "b"))
        assert len(found) == 30 and set(s for s, _, _ in found.values()) == {"whole"}, found
        assert len(set(n for _, n, _ in found.values())) == len(set(c for _, _, c in found.values())) == 30
        assert keeping.split_name("Kind: M00001") == ("Kind: ", "M00001")
        for kind in keeping.HARMS:
            target = os.path.join(d, kind)
            keeping.harm(os.path.join(d, "b"), target, kind)
            states = [s for s, _, _ in keeping.saves_in(target).values()]
            assert states == ["whole"] * 29 + [{"gone": "no file", "unnamed": "no name"}.get(kind, "damaged")], (kind, states)
        # a copy beside a save's file that has not taken its place is not the save's
        hurt = os.path.join(d, "cut", "u", "%08X" % 30)
        for side in ("profile.port-new", "profile.port-new-0000abcd", "profile.new"):
            shutil.copy(os.path.join(d, "b", "u", "%08X" % 30, "profile"), os.path.join(hurt, side))
            assert keeping.saves_in(os.path.join(d, "cut"))["%08X" % 30][0] == "damaged", side
        os.remove(os.path.join(hurt, "profile.port-new"))
        os.remove(os.path.join(hurt, "profile.port-new-0000abcd"))
        # one that waits to take its place is the save, and the file it replaces is not
        good = os.path.join(d, "b", "u", "%08X" % 30, "profile")
        shutil.copy(good, os.path.join(hurt, "profile.port-whole"))
        assert keeping.saves_in(os.path.join(d, "cut")) == found
        os.remove(os.path.join(hurt, "profile.port-whole"))
        # the room the runtime keeps for a full disk is no save
        with open(os.path.join(d, "cut", "u", "port~saves.room"), "wb") as f:
            f.write(bytes(100))
        assert len(keeping.saves_in(os.path.join(d, "cut"))) == 30
        os.remove(os.path.join(d, "cut", "u", "port~saves.room"))
        # a name put away for another save counts until that one is whole; one put away for a delete does not
        old = os.path.join(d, "b", "u", "%08X" % 29)
        for other, there in ((30, "no name"), (0x99, "whole"), (0, "no name")):
            away = os.path.join(old, "savename.old-%08x" % other)
            os.rename(os.path.join(old, keeping.NAME_FILE), away)
            assert keeping.saves_in(os.path.join(d, "b"))["%08X" % 29][0] == there, (other, there)
            os.rename(away, os.path.join(old, keeping.NAME_FILE))
        assert keeping.saves_in(os.path.join(d, "b")) == found
        # what a program leaves that begins on a state, the state itself left alone
        program = os.path.join(d, "begins")
        with open(program, "w") as f:
            f.write("#!/bin/sh\nmv \"$HALO2_PORT_DRIVE_U/%08X/profile.new\" \"$HALO2_PORT_DRIVE_U/%08X/profile\"\n" % (30, 30))
        os.chmod(program, 0o755)
        assert keeping.started(os.path.join(d, "cut"), program) == found
        assert os.path.exists(os.path.join(hurt, "profile.new"))
        # a run finds the folder its script asks for: a damaged copy, made anew each time, the saves themselves left alone
        kept = os.path.join(d, "out", menus.SAVES, "x")
        shutil.copytree(os.path.join(d, "b"), kept)
        own, out = {"--saves": ["x"], "--saves-harm": ["cut"]}, os.path.join(d, "out")
        for _ in range(2):
            hurt = menus.saves_folder(own, out=out)
            menus.ready_saves(own, hurt, out=out)
            assert sorted(os.listdir(hurt)) == ["t", "u"]
            assert [s for s, _, _ in keeping.saves_in(hurt).values()] == ["whole"] * 29 + ["damaged"]
            assert keeping.saves_in(kept) == found
        menus.ready_saves({"--saves": ["x"]}, kept, out=out)
        assert keeping.saves_in(kept) == found
        menus.ready_saves({"--saves-new": ["x"]}, kept, out=out)
        assert keeping.saves_in(kept) == {}
        try:
            menus.ready_saves(own, hurt, out=out)
        except SystemExit as e:
            assert "no saves to damage" in str(e), e
        else:
            raise AssertionError("no saves were damaged")


def run_check(name):
    """One check's result: (name, 'ok', 'FAILED' or 'skipped', its
    words)."""
    fn = next(fn for fn in CHECKS if fn.__name__ == name)
    try:
        fn()
    except Skip as e:
        return name, "skipped", str(e)
    except AssertionError as e:
        return name, "FAILED", str(e)
    except Exception:  # a check that breaks is one check failed, not the end of the others
        return name, "FAILED", traceback.format_exc()
    return name, "ok", ""


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="run only the checks whose name has this")
    ap.add_argument("-j", type=int, default=4, help="how many checks run side by side (4)")
    args = ap.parse_args()
    test_settings.own(os.path.join(ROOT, "build", "menus", "test-root"))
    names = [fn.__name__ for fn in CHECKS if args.k in fn.__name__]
    counts = {"ok": 0, "FAILED": 0, "skipped": 0}
    # a process a check: one check's changes to the runner or to the
    # environment never reach another
    with multiprocessing.get_context("fork").Pool(max(1, args.j), maxtasksperchild=1) as pool:
        for name, result, words in pool.imap(run_check, names, chunksize=1):
            counts[result] += 1
            print("%-7s %s%s" % (result, name, ": " + words if words else ""), flush=True)
    print("%d passed, %d failed, %d skipped" % (counts["ok"], counts["FAILED"], counts["skipped"]))
    return 1 if counts["FAILED"] or not names else 0


if __name__ == "__main__":
    sys.exit(main())
