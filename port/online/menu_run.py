#!/usr/bin/env python3
"""port/online/menu_run.py: copies of the whole game, each with the port's
own start-up (port/link.py's run image), driven through the game's menus by
a scripted gamepad, on the loopback network, with the online service trace
on (round 245).

Each copy is the image port/link.py --run would run, started here so that
two or more run side by side: its own console drives (a folder of its own
under the run's folder, deleted afterwards unless --keep), the user's copy
of the game's maps folder on d: (--drive-d, read only), its own port base
on the loopback network (PORT_ONLINE_ADDRESS=127.0.0.1; each copy's
PORT_ONLINE_LINK_BASES names the others', so a system link search reaches
them) and its own gamepad: a plan (PLANS below), whose presses this
script makes when the copy shows the screen each one is for, through
menu_pad.c (PORT_ONLINE_MENU_PAD), or a gamepad script of fixed times
(port/runtime/gamepad_script.c's format, HALO2_PORT_GAMEPAD_SCRIPT).
PORT_ONLINE_TRACE is set, so the online service calls the game makes
write a line each (online_host.h, port_net_trace).

The run ends each copy at the time limit with the signal link.py's run
uses (the stand-ins' handler then reports where it was, as at a fault),
and with a kill 10 s later if it is still going. Only the copies started
here are ever signalled.

What it writes under build/port/<tag>/menu-run/<name>/ (or --out):
- <copy>/stderr.txt: the copy's standard error, each line with the second
  of the run it came in; <copy>/stdout.txt: its standard output;
- <copy>/frames/: the newest presented frame every --frame-every seconds
  when it changed, as PNG pictures (the device writes the frame file at
  most once a second);
- <copy>/plan.txt and pad.txt: a plan's screens and presses, and the
  presses asked of menu_pad.c;
- summary.txt: for each copy, how it ended (the stop, with the fault's
  place and its frame chain named from the image's symbols), the screens
  it showed, the presses, and the online service calls in the order the
  game first made them: when, from which game functions, and how many
  (the count the trace last showed: the first 16 calls and then each
  power of two, so "at least"), and the port's error lines (a game port
  the copy could not bind: online_host.c's port_net_report_bind).

Usage, from any directory:

    python3 port/online/menu_run.py --tag T --drive-d DIR \\
        --copy host=system-link-host --copy client=system-link-join --seconds 1000
    python3 port/online/menu_run.py --tag T --drive-d DIR --copy live=xbox-live
    python3 port/online/menu_run.py --tag T --drive-d DIR --copy one=SCRIPT-FILE

With --link the run image is built first (port/link.py --compiler clang
--online-native, with each --link-arg passed on); without it the tag's
image-run.elf must be there. --graphics vulkan sets HALO2_PORT_GRAPHICS for
the copies (no window is opened either way). --offline leaves the native
networking's address out (PORT_ONLINE_ADDRESS=off: the link stays down).
--watch NAME[+OFFSET][->OFFSET2]:SIZE logs a global's bytes (or those it
points at) in each copy when they change (<copy>/watch.txt); --root-from RUN starts each copy with the drives
a run kept with --keep left (its map cache copies done), the copy of the
same name's, or with RUN/COPY that one copy's for every copy; --root-files
GLOB copies only the seed's files that match (for example the cache slots,
z/cache*.map and n/cache*.map, without the profiles). --stand-in-stream-types
is for a measurement only (StreamTypesStandIn).

The runner also logs each copy's map cache slots (CacheSlots: the map a
slot's file holds, once its copy has finished) to <copy>/cache.txt and the
summary; --until-cached SLOTS ends the run once every copy holds a finished
copy in each of those slots (0 and 1 on z:, 2 to 5 on n:). The summary
gives each copy's frame times (FrameTimes, round 248), over the run, each
minute and each join; --end-after-join SECONDS ends the run that long
after a copy's join step has ended. --last-stay
SECONDS changes the last wait of every plan; --taps makes every press a
tap (menu_pad.c), which the game's next read of the gamepad is sure to
see. A TERM or INT signal to the
runner ends the run as the time limit does (the copies report where they
were, the summary is written and the drives deleted unless --keep).
"""
import argparse
import glob
import importlib.util
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import threading
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
TIME_SIGNAL = signal.SIGTERM        # link.py's run: the stand-ins' handler reports where the run was
KILL_AFTER = 10
TRACE_RE = re.compile(r"port online: call (\w+) from ((?:0x[0-9a-f]{8}(?: <- )?)+|\?), call (\d+), at (\d+) ms")
ERROR_RE = re.compile(r"port online: ERROR: ")
FAULT_RE = re.compile(r"port link: signal 0x([0-9a-f]{8}) at 0x([0-9a-f]{8}), address 0x([0-9a-f]{8})")
FRAME_RE = re.compile(r"port link: frame 0x([0-9a-f]{8})")
STEP_RE = re.compile(r"port runtime: gamepad script: (.*)")


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


# ---------------------------------------------------------------- pictures

def png_of_bmp(data):
    """A PNG picture of the device's frame file (a 32-bit bitmap, rows from
    the bottom up, four bytes a pixel in blue, green, red order), or None
    for anything else."""
    if len(data) < 54 or data[:2] != b"BM":
        return None
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    bits, = struct.unpack_from("<H", data, 28)
    if bits != 32 or width <= 0 or height == 0:
        return None
    rows = []
    for y in range(abs(height)):
        source = abs(height) - 1 - y if height > 0 else y
        line = data[offset + source * width * 4: offset + (source + 1) * width * 4]
        if len(line) < width * 4:
            return None
        rgb = bytearray(width * 3)
        rgb[0::3] = line[2::4]
        rgb[1::3] = line[1::4]
        rgb[2::3] = line[0::4]
        rows.append(b"\0" + bytes(rgb))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xffffffff)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, abs(height), 8, 2, 0, 0, 0)) + \
        chunk(b"IDAT", zlib.compress(b"".join(rows), 6)) + chunk(b"IEND", b"")


# ---------------------------------------------------------------- names

class Names:
    """The image's code symbols, to name a code address: the function it is
    in, with Microsoft's decoration taken off where it is plain."""

    def __init__(self, image):
        out = subprocess.run(["nm", "-n", "--defined-only", image], capture_output=True, text=True).stdout
        self.syms = []
        for line in out.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1] in "tTwW":
                self.syms.append((int(parts[0], 16), parts[2]))
        self.addrs = [a for a, _ in self.syms]

    @staticmethod
    def plain(name):
        # ?member@class@@... or ?function@@..., with '@' as it is or as the
        # character link.py's renamed link puts in its place ('~')
        m = re.match(r"\?([A-Za-z_]\w*)[@~](?:([A-Za-z_]\w*)[@~])?[@~]", name)
        if m:
            return m.group(2) + "::" + m.group(1) if m.group(2) else m.group(1)
        m = re.match(r"^_?([A-Za-z_]\w*?)(?:[@~]\d+)?$", name)
        return m.group(1) if m else name

    def where(self, address):
        import bisect
        i = bisect.bisect_right(self.addrs, address) - 1
        if i < 0:
            return "0x%08x" % address
        base, name = self.syms[i]
        if address - base > 0x100000:
            return "0x%08x" % address
        return "%s+0x%x" % (self.plain(name), address - base)


# ---------------------------------------------------------------- screens

WINDOW_MANAGER = "g_54d598"         # the game's window manager (include/unknown_234c64.h)
VTABLE_RE = re.compile(r"^\?\?_7([A-Za-z_]\w*)[@~][@~]6B[@~]$")


class Screens:
    """The screens a copy shows, read from its memory as link.py's sampler
    reads a run's (the parent may read /proc/PID/mem): every screen object
    the window manager points at, named by its class's table of virtual
    functions in the image's symbols."""

    def __init__(self, image):
        out = subprocess.run(["nm", "-n", "--defined-only", image], capture_output=True, text=True).stdout
        self.tables = {}
        self.manager = None
        syms = []
        for line in out.splitlines():
            parts = line.split()
            if len(parts) != 3:
                continue
            address, name = int(parts[0], 16), parts[2]
            syms.append(address)
            m = VTABLE_RE.match(name)
            if m and "screen" in m.group(1):
                self.tables[address] = m.group(1)
            if Names.plain(name) == WINDOW_MANAGER and parts[1] in "bBdD":
                self.manager = address
        later = [a for a in syms if self.manager is not None and a > self.manager]
        self.size = min(min(later) - self.manager, 0x2000) if later else 0x1400

    def read(self, pid):
        """The class names of the screens the window manager holds, or None."""
        if self.manager is None:
            return None
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.manager)
                data = mem.read(self.size)
                found = set()
                for (pointer,) in struct.iter_unpack("<I", data[:len(data) // 4 * 4]):
                    if pointer < 0x10000:
                        continue
                    try:
                        mem.seek(pointer)
                        word = mem.read(4)
                    except (OSError, ValueError, OverflowError):
                        continue
                    if len(word) == 4:
                        name = self.tables.get(struct.unpack("<I", word)[0])
                        if name:
                            found.add(name)
                return tuple(sorted(found))
        except OSError:
            return None


# A plan: the steps a copy's gamepad takes through the menus, each made when
# the copy shows what the step waits for (menu_pad.c presses the buttons).
#   ("press", SCREEN, BUTTON, HOLD): when SCREEN is shown and the screens have
#       not changed for SETTLE seconds, press; then wait for the screens to
#       change, pressing again after CHANGE_WAIT seconds (at most PRESSES
#       presses: the profile screen takes no button for up to 90 s while
#       three copies start together)
#   ("move", SCREEN, BUTTON, HOLD): the same without a change (a move in a list)
#   HOLD None is a tap (menu_pad.c): the button is down for one of the game's
#       reads of the gamepad. A held dpad direction moves again once it has
#       been down 250 ms, so moves in a list are taps.
#   ("after", COPY, SCREEN, SECONDS): wait until copy COPY has shown SCREEN
#       for SECONDS ("=joined": since COPY's "join" step found it joined)
#   ("menu", ITEM): choose the main menu's item ITEM (0 campaign, 1 Xbox
#       Live, 2 split screen, 3 system link, 4 settings): once the main menu
#       has been shown for MENU_SETTLE seconds, a dpad-down (or up) tap for
#       each item from the item in focus, then A. The screen that follows says which item was chosen
#       (MENU_RESULTS); when it is another one (a move the menu did not take
#       yet), B goes back and the choice is made again from there, at most
#       three times.
#   ("expect", SCREEN, ITEM): the screens the last press led to must have
#       SCREEN; when they do not (the main menu's split screen item leads to
#       the same sign-in screen as system link, and then to a lobby without
#       the browser), B goes back until the main menu is alone and the plan
#       makes its main menu choice again, from item ITEM
#   ("join", SCREEN): in the system link browser (SCREEN), the found game
#       under the first item ("Create New Game"): one tap of dpad-down and
#       A, A at the read after the move's, as the browser takes focus back to the first item
#       each time the number of games found changes (function_252ed8), and
#       a slow copy's search drops a found game for an update now and then
#       (function_b2ea0: an entry with no reply for 2 s goes). When the
#       copy then reports a key made (XNetCreateKey in the trace: a game of
#       its own), B goes back to the browser and the join is made again, at
#       most JOIN_TRIES times. When the join fails (the main menu comes back
#       with a message), A answers the message and the plan makes its main
#       menu choice and the steps after it again, then joins again; the
#       plan stops at the JOIN_FAILURES-th failed join (--join-failures; 1
#       leaves the first failed join as it is, so the failure shows: round
#       247).
#   ("stay", SECONDS): wait
SETTLE = 8.0
CHANGE_WAIT = 30.0
PRESSES = 8
MOVE_WAIT = 6.0
MENU_SETTLE = 20.0
MENU_MOVE_WAIT = 6.0
JOIN_TRIES = 5
JOIN_FAILURES = 5                 # --join-failures
PRESS_TAPS = False                # --taps: every press a tap (a hold can fall between two slow frames)
MENU_RESULTS = (("c_screen_458a00", 0), ("c_gamertag_select_screen", 1), ("c_4way_signin_screen", None),
                ("c_settings_screen", 4))
TO_MAIN_MENU = [
    ("press", "c_press_start_screen", "start-button", 3),
    ("press", "*", "a-button", 2),                               # choose profile: create new
    ("press", "c_virtual_keyboard_screen", "start-button", 2),   # the name: done
    ("press", "c_gamertag_select_screen", "a-button", 2),        # sign in to Live: don't sign in
]
TO_SYSTEM_LINK = TO_MAIN_MENU + [
    ("menu", 3),                                                 # system link
    ("press", "c_4way_signin_screen", "a-button", 2),            # sign in / go on
    ("expect", "c_network_squad_browser_screen", 2),
]
# the Xbox Live item with the first of the port's accounts (round 247:
# PORT_ONLINE_ACCOUNTS, listed after "Don't Sign In"): the sign-in task
TO_SIGN_IN = TO_MAIN_MENU + [
    ("menu", 1),                                                 # Xbox Live
    ("move", "c_gamertag_select_screen", "dpad-down", 1),        # onto the first account
    ("press", "c_gamertag_select_screen", "a-button", 2),        # sign in with it
]
PLANS = {
    "system-link-host": TO_SYSTEM_LINK + [
        ("press", "c_network_squad_browser_screen", "a-button", 2),   # the first item: create a game
        ("after", "client", "=joined", 120),                         # the client's join, then 120 s
        ("stay", 0),
    ],
    "system-link-host-start": TO_SYSTEM_LINK + [
        ("press", "c_network_squad_browser_screen", "a-button", 2),   # the first item: create a game
        ("after", "client", "=joined", 30),                          # the client's join, then 30 s
        ("move", "c_session_lobby_screen", "a-button", 2),           # the lobby's first item: start the game
        ("stay", 600),                                               # (the lobby stays while the map loads)
    ],
    "system-link-join": TO_SYSTEM_LINK + [
        ("after", "host", "c_session_lobby_screen", 20),
        ("join", "c_network_squad_browser_screen"),                  # the host's game
        ("stay", 120),
    ],
    "xbox-live": TO_MAIN_MENU + [
        ("menu", 1),                                                 # Xbox Live
        ("press", "c_gamertag_select_screen", "a-button", 2),        # the first item
        ("stay", 60),
    ],
    # the sign-in and what the game makes of its end (round 248, with the
    # presence cache whole: the network problems dialog)
    "xbox-live-sign-in": TO_SIGN_IN + [
        ("stay", 90),
    ],
    # the sign-in, then the game's failure dialog ("network problems": the
    # troubleshooter or cancel, round 248) answered with its second item,
    # where the focus starts
    "xbox-live-sign-in-cancel": TO_SIGN_IN + [
        ("press", "c_dialog_choice_screen", "a-button", 2),          # cancel
        ("stay", 90),
    ],
    # the same, answered with its first item: the troubleshooter
    "xbox-live-sign-in-troubleshooter": TO_SIGN_IN + [
        ("move", "c_dialog_choice_screen", "dpad-up", 1),            # onto the first item
        ("press", "c_dialog_choice_screen", "a-button", 2),          # start the troubleshooter
        ("stay", 90),
    ],
    # a sign-in that ends connected (only with answers no service gives
    # here: round 248's scratch runs), then A on the profile screen that
    # follows it ("press A to continue")
    "xbox-live-sign-in-continue": TO_SIGN_IN + [
        ("press", "c_4way_signin_screen", "a-button", 2),            # go on with the signed-in profile
        ("stay", 120),
    ],
}


class Planner:
    """Follows one copy's plan, a step at a time, from its screens."""

    def __init__(self, copy, plan, pad_file):
        self.copy = copy
        self.steps = list(plan)
        self.pad_file = pad_file
        self.index = 0
        self.since = None          # when the screens last changed
        self.shown = None
        self.pressed = None        # (time, screens, presses) of a press that waits for a change
        self.wait_until = 0
        self.notes = []
        self.focus = 0             # the main menu's item in focus, as far as is known
        self.menu = None           # a "menu" step under way: its phase and the screens at its A
        self.join = None           # a "join" step under way: its phase, the screens and the time at its A
        self.join_tries = 0
        self.join_failures = 0
        self.join_windows = []     # (from, to, how it ended) of each join: its A to its result
        self.join_ended = None     # when the join step ended (joined, or the plan stopped in it)
        self.tries = 0

    def note(self, t, text):
        self.notes.append((t, text))
        with open(os.path.join(self.copy.folder, "plan.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, text))

    def press(self, t, button, hold, why):
        if PRESS_TAPS:
            hold = None
        with open(self.pad_file, "a") as f:
            f.write("tap %s\n" % button if hold is None else "press %s %g\n" % (button, hold))
        self.note(t, "%s %s (%s)" % ("tap" if hold is None else "press", button, why))

    def step(self, t, screens, history):
        if screens is None:
            return
        if screens != self.shown:
            self.shown = screens
            self.since = t
            self.note(t, "screens: " + (", ".join(screens) or "none"))
        if self.index >= len(self.steps) or t < self.wait_until:
            return
        step = self.steps[self.index]
        kind = step[0]
        settled = t - self.since >= SETTLE
        if self.pressed is not None:
            at, before, count = self.pressed
            if screens != before and settled:
                self.pressed = None
                self.index += 1
            elif t - at >= CHANGE_WAIT and screens == before:
                if count >= PRESSES:
                    self.note(t, "no change after %d presses: the plan stops at step %d" % (count, self.index + 1))
                    self.index = len(self.steps)
                    return
                self.press(t, step[2], step[3], "again, step %d" % (self.index + 1))
                self.pressed = (t, screens, count + 1)
            return
        if kind == "menu":
            self.menu_step(t, screens, history, step[1], settled)
            return
        if kind == "join":
            self.join_step(t, screens, history, step[1], settled)
            return
        if kind == "expect":
            if not settled:
                return
            if step[1] in screens:
                self.index += 1
                return
            menu_step = max(i for i in range(self.index) if self.steps[i][0] == "menu")
            if "c_main_menu_screen" in screens and not any(
                    n in screens for n in ("c_4way_signin_screen", "c_session_lobby_screen")):
                self.note(t, "%s not shown: the main menu's choice again, from item %d" % (step[1], step[2]))
                self.focus = step[2]
                self.tries += 1
                self.index = menu_step if self.tries <= 3 else len(self.steps)
                return
            self.press(t, "b-button", 2, "%s not shown, back" % step[1])
            self.wait_until = t + CHANGE_WAIT / 2
            return
        if kind == "stay":
            self.wait_until = t + step[1]
            self.note(t, "stay %d s" % step[1])
            self.index += 1
        elif kind == "after":
            other, screen, seconds = step[1], step[2], step[3]
            first = history.get(other, {}).get(screen)
            if first is not None and t - first >= seconds:
                self.note(t, "%s has shown %s for %d s" % (other, screen, seconds))
                self.index += 1
        elif kind in ("press", "move"):
            screen = step[1]
            if not settled or (screen != "*" and screen not in screens):
                return
            self.press(t, step[2], step[3], "step %d, on %s" % (self.index + 1, ", ".join(screens) or "none"))
            if kind == "move":
                self.wait_until = t + MOVE_WAIT
                self.index += 1
            else:
                self.pressed = (t, screens, 1)

    def menu_step(self, t, screens, history, target, settled):
        main = "c_main_menu_screen"
        others = [name for name, _ in MENU_RESULTS]
        if self.menu is None:
            self.menu = ["wait", None, 0]
        phase, before, at = self.menu
        if phase == "wait":
            since = history.get(self.copy.name, {}).get(main)
            if since is None or t - since < MENU_SETTLE or not settled or any(o in screens for o in others):
                return
            if self.focus != target:
                down = self.focus < target
                self.press(t, "dpad-down" if down else "dpad-up", None,
                           "main menu, from item %d to %d" % (self.focus, target))
                self.focus += 1 if down else -1
                self.wait_until = t + MENU_MOVE_WAIT
            else:
                self.press(t, "a-button", 2, "main menu, item %d" % target)
                self.menu = ["chosen", screens, t]
        elif phase == "chosen":
            if screens == before:
                if t - at >= CHANGE_WAIT:
                    self.press(t, "a-button", 2, "main menu again, item %d" % target)
                    self.menu = ["chosen", screens, t]
                return
            if not settled:
                return
            chosen = None
            for name, item in MENU_RESULTS:
                if name in screens and name not in before:
                    chosen = item if item is not None else (target if target in (2, 3) else 2)
            if chosen == target:
                self.note(t, "main menu: item %d chosen" % target)
                self.menu = None
                self.index += 1
                return
            self.tries += 1
            if self.tries > 3:
                self.note(t, "main menu: item %s chosen in place of %d three times: the plan stops" % (chosen, target))
                self.index = len(self.steps)
                return
            self.focus = chosen if chosen is not None else 0
            self.press(t, "b-button", 2, "main menu: item %s chosen in place of %d, back" % (chosen, target))
            self.menu = ["back", screens, t]
        elif phase == "back":
            if screens == before and t - at >= CHANGE_WAIT:
                self.press(t, "b-button", 2, "back again")
                self.menu = ["back", screens, t]
            elif screens != before and settled and not any(o in screens for o in others):
                self.menu = ["wait", None, 0]

    def join_step(self, t, screens, history, browser, settled):
        lobby = "c_session_lobby_screen"
        if self.join is None:
            if not settled or browser not in screens or lobby in screens:
                return
            # one tap of the two (menu_pad.c): A goes down at the read after the move's, so the
            # browser's list has no time to change in between (round 248: with two taps, three
            # reads apart, the focus was often back on the first item when A came)
            with open(self.pad_file, "a") as f:
                f.write("tap dpad-down a-button\n")
            self.join_tries += 1
            self.note(t, "tap dpad-down a-button (join %d: the game under the first item)" % self.join_tries)
            self.join = ["sent", screens, t]
            return
        phase, before, at = self.join
        if phase == "sent":
            if screens == before or not settled:
                if t - at >= CHANGE_WAIT * 2:
                    self.join_windows.append((at, t, "no change"))
                    self.join = None          # nothing came of it: again
                return
            if lobby not in screens:
                if "c_dialog_ok_screen" in screens and "c_main_menu_screen" in screens:
                    # the join failed: the game went back to the main menu with a message (round 246,
                    # g4: the key given up 13 s after the host had made the client's address)
                    self.join_failures += 1
                    self.join_windows.append((at, t, "failed"))
                    if self.join_failures >= JOIN_FAILURES:
                        self.note(t, "join %d failed (a message on the main menu), failure %d: the plan stops"
                                  % (self.join_tries, self.join_failures))
                        self.join_ended = t
                        self.index = len(self.steps)
                        return
                    self.note(t, "join %d failed: a message on the main menu" % self.join_tries)
                    self.press(t, "a-button", 2, "the message: OK")
                    self.join = ["failed", screens, t]
                return
            created = [lt for lt, line in list(self.copy.lines)
                       if lt >= at - 1 and "port online: call XNetCreateKey " in line]
            if not created:
                self.join_windows.append((at, t, "joined"))
                self.note(t, "join %d: in a lobby, with no key made: joined" % self.join_tries)
                history.setdefault(self.copy.name, {}).setdefault("=joined", t)
                self.join_ended = t
                self.join = None
                self.index += 1
                return
            self.join_windows.append((at, t, "a game of its own"))
            if self.join_tries >= JOIN_TRIES:
                self.note(t, "join %d: a game of its own (a key made at %.1f s) %d times: the plan stops"
                          % (self.join_tries, created[0], self.join_tries))
                self.join_ended = t
                self.index = len(self.steps)
                return
            self.note(t, "join %d: a game of its own (a key made at %.1f s): the game found had left the list"
                      % (self.join_tries, created[0]))
            self.press(t, "b-button", 2, "out of the lobby, back to the browser")
            self.join = ["back", screens, t]
        elif phase == "back":
            if browser in screens and lobby not in screens and settled:
                self.join = None
            elif t - at >= CHANGE_WAIT:
                self.press(t, "b-button", 2, "back again (%s)" % (", ".join(screens) or "none"))
                self.join = ["back", screens, t]
        elif phase == "failed":
            if "c_dialog_ok_screen" in screens:
                if t - at >= CHANGE_WAIT:
                    self.press(t, "a-button", 2, "the message: OK again")
                    self.join = ["failed", screens, t]
            elif "c_main_menu_screen" in screens and settled:
                # the main menu's choice again (its focus stays on the item chosen last), then the
                # plan's steps from there to the browser, and this join again
                self.join = None
                self.focus = 3
                self.index = max(i for i in range(self.index) if self.steps[i][0] == "menu")
                self.note(t, "the main menu again: system link, then join %d" % (self.join_tries + 1))

    def done(self):
        return self.index >= len(self.steps)


# ---------------------------------------------------------------- stand-in

# --stand-in-stream-types, for a measurement only: network_stream_allocate
# (0x82150, src/link_connection.cpp) stores retail's address of the message
# types (0x528588, g_528000 + 0x588) in each stream it hands out, and in the
# port nothing is there: a join's first stream message faults
# (function_095580). system_link_test.cpp stands in for it in C; here the
# runner does the same in each copy once it runs, putting the port's
# g_528000.collection (+0x588: c_lifecycle_link is 0x588 bytes,
# include/network_lifecycle.h) in place of the one 4-byte operand in the
# function's code that holds 0x528588 (the parent may write /proc/PID/mem).
RETAIL_TYPES = 0x528588
TYPES_OFFSET = 0x588


class StreamTypesStandIn:
    def __init__(self, image):
        out = subprocess.run(["nm", "-n", "--defined-only", image], capture_output=True, text=True).stdout
        syms = []
        self.function = self.size = self.types = None
        for line in out.splitlines():
            parts = line.split()
            if len(parts) != 3:
                continue
            syms.append(int(parts[0], 16))
            plain = Names.plain(parts[2])
            if plain == "network_stream_allocate" and parts[1] in "tT":
                self.function = int(parts[0], 16)
            elif plain == "g_528000" and parts[1] in "bBdD":
                self.types = int(parts[0], 16) + TYPES_OFFSET
        if self.function is not None:
            later = [a for a in syms if a > self.function]
            self.size = min(min(later) - self.function, 0x400) if later else 0x100

    def apply(self, pid):
        """A note of what was done, or None when the copy is not mapped yet."""
        if self.function is None or self.types is None:
            return "stand-in: network_stream_allocate or g_528000 not in the image; nothing done"
        try:
            with open("/proc/%d/mem" % pid, "r+b", buffering=0) as mem:
                mem.seek(self.function)
                code = mem.read(self.size)
                if len(code) != self.size:
                    return None
                found = [i for i in range(len(code) - 3) if code[i:i + 4] == struct.pack("<I", RETAIL_TYPES)]
                if len(found) != 1:
                    return "stand-in: %d operands of 0x%x in network_stream_allocate; nothing done" % (
                        len(found), RETAIL_TYPES)
                mem.seek(self.function + found[0])
                mem.write(struct.pack("<I", self.types))
                return ("stand-in: network_stream_allocate+0x%x: 0x%x (retail's message types) -> 0x%08x "
                        "(g_528000.collection)" % (found[0], RETAIL_TYPES, self.types))
        except OSError:
            return None


# ---------------------------------------------------------------- watch

class Watch:
    """--watch NAME[+OFFSET][->OFFSET2]:SIZE: the bytes of a global (a data
    symbol of the image, by its plain name) in each copy, or with ->OFFSET2
    the bytes at that offset from the pointer the global holds (nothing
    while it is null), read with its screens and written to <copy>/watch.txt
    each time they change, as 4-byte words."""

    def __init__(self, image, specs):
        out = subprocess.run(["nm", "-n", "--defined-only", image], capture_output=True, text=True).stdout
        data = {}
        for line in out.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1] in "bBdDrR":
                data.setdefault(Names.plain(parts[2]), int(parts[0], 16))
        self.items = []
        for spec in specs:
            m = re.match(r"^(\w+)(?:\+(0x[0-9a-fA-F]+|\d+))?(?:->(0x[0-9a-fA-F]+|\d+))?:(0x[0-9a-fA-F]+|\d+)$", spec)
            if not m or m.group(1) not in data:
                sys.exit("menu_run: --watch %s: NAME[+OFFSET][->OFFSET2]:SIZE with a data symbol of the image" % spec)
            offset = int(m.group(2), 0) if m.group(2) else 0
            through = int(m.group(3), 0) if m.group(3) else None
            self.items.append((spec, data[m.group(1)] + offset, through, int(m.group(4), 0)))
        self.last = {}

    def look(self, copy, t):
        try:
            with open("/proc/%d/mem" % copy.proc.pid, "rb", buffering=0) as mem:
                for spec, address, through, size in self.items:
                    if through is not None:
                        mem.seek(address)
                        (pointer,) = struct.unpack("<I", mem.read(4))
                        if pointer < 0x10000:
                            data = b""
                        else:
                            mem.seek(pointer + through)
                            data = mem.read(size)
                    else:
                        mem.seek(address)
                        data = mem.read(size)
                    if self.last.get((copy.name, spec)) == data:
                        continue
                    self.last[(copy.name, spec)] = data
                    words = " ".join("%08x" % w for (w,) in struct.iter_unpack("<I", data[:len(data) // 4 * 4])) \
                        if data else "(null)"
                    with open(os.path.join(copy.folder, "watch.txt"), "a") as f:
                        f.write("%8.1f %s %s\n" % (t, spec, words))
        except OSError:
            pass


# ---------------------------------------------------------------- frame times

# The copy's frames (round 248): menu_pad.c counts the game's reads of its
# gamepad (menu_pad_reads), which the game makes once a frame (its input
# update, XInputGetState for the port); the runner reads the count with the
# screens, once a second, and the summary gives the seconds a frame over the
# whole run, each minute and each join (from the join's A to its end).
READS_SYMBOL = "menu_pad_reads"


class FrameTimes:
    def __init__(self, image):
        out = subprocess.run(["nm", "-n", "--defined-only", image], capture_output=True, text=True).stdout
        self.address = None
        for line in out.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1] in "bBdD" and parts[2] == READS_SYMBOL:
                self.address = int(parts[0], 16)
        self.samples = {}         # copy -> [(seconds, reads)]

    def look(self, copy, t):
        if self.address is None:
            return
        try:
            with open("/proc/%d/mem" % copy.proc.pid, "rb", buffering=0) as mem:
                mem.seek(self.address)
                data = mem.read(4)
        except OSError:
            return
        if len(data) == 4:
            self.samples.setdefault(copy.name, []).append((t, struct.unpack("<I", data)[0]))

    def between(self, name, t0, t1):
        """(frames, seconds a frame) from t0 to t1, from the first and last
        samples inside; (0, None) when there are none or no frame came."""
        inside = [(t, n) for t, n in self.samples.get(name, []) if t0 <= t <= t1]
        if len(inside) < 2 or inside[-1][1] <= inside[0][1]:
            return 0, None
        frames = inside[-1][1] - inside[0][1]
        return frames, (inside[-1][0] - inside[0][0]) / frames

    def lines(self, name, joins=()):
        samples = [(t, n) for t, n in self.samples.get(name, []) if n > 0]
        if self.address is None:
            return ["  frame times: the image has no %s" % READS_SYMBOL]
        if len(samples) < 2:
            return ["  frame times: no frame counted"]
        t0, t1 = samples[0][0], samples[-1][0]
        frames, each = self.between(name, t0, t1)
        out = ["  frame times (the game's reads of its gamepad, one a frame): %d frames from %.0f to %.0f s, "
               "%s s a frame" % (frames, t0, t1, "%.2f" % each if each else "-")]
        minutes = []
        m = t0
        while m < t1:
            n, e = self.between(name, m, min(m + 60, t1))
            minutes.append("%.2f" % e if e else "-")
            m += 60
        out.append("    each minute from %.0f s: %s" % (t0, " ".join(minutes)))
        for start, end, result, others in joins:
            n, e = self.between(name, start, end)
            text = "    join from %.1f to %.1f s (%s): %d frames here, %s s a frame" % (
                start, end, result, n, "%.2f" % e if e else "-")
            for other in others:
                on, oe = self.between(other, start, end)
                text += "; %s %d frames, %s s a frame" % (other, on, "%.2f" % oe if oe else "-")
            out.append(text)
        return out


# ---------------------------------------------------------------- cache slots

# The maps the game has copied into its cache (the cache copy's states,
# function_2141f0 in src/unknown_2141f0.cpp): each slot is a file on a drive
# (cache_file_path_from_slot 0x214cc0: slots 0 and 1 on z:, 2 to 5 on n:,
# "cache%03d.map"), and its 0x800-byte header at the start. A copy clears the
# slot's header first (state 7) and writes the map's header last (state 14),
# so a header that names a map (its path at +0x20, 256 bytes) is a finished
# copy. Slot by the map's type (cache_file_choose_slot 0x214b80): 0 and 1 the
# maps of types 3 and 4 that other maps draw on, 2 the main menu, 3 a multiplayer
# map, 4 and 5 the campaign's.
CACHE_SLOTS = [("z", 0), ("z", 1), ("n", 2), ("n", 3), ("n", 4), ("n", 5)]
CACHE_HEADER_PATH = 0x20


class CacheSlots:
    def __init__(self):
        self.last = {}            # (copy, slot) -> the map its header names ("" for none)
        self.log = {}             # copy -> [(seconds, slot, map)]

    @staticmethod
    def read(root, drive, slot):
        try:
            with open(os.path.join(root, drive, "cache%03d.map" % slot), "rb") as f:
                f.seek(CACHE_HEADER_PATH)
                data = f.read(0x100)
        except OSError:
            return ""
        return data.split(b"\0")[0].decode("latin-1")

    def look(self, copy, t):
        root = os.path.join(copy.folder, "root")
        for drive, slot in CACHE_SLOTS:
            name = self.read(root, drive, slot)
            if self.last.get((copy.name, slot), "") != name:
                self.last[(copy.name, slot)] = name
                self.log.setdefault(copy.name, []).append((t, slot, name))
                with open(os.path.join(copy.folder, "cache.txt"), "a") as f:
                    f.write("%8.1f slot %d: %s\n" % (t, slot, name or "(none)"))

    def holds(self, copy, slots):
        return all(self.last.get((copy.name, s)) for s in slots)


# ---------------------------------------------------------------- copies

class Copy:
    def __init__(self, name, script, folder):
        self.name = name
        self.script = script
        self.folder = folder
        self.lines = []           # (seconds, line) of the standard error
        self.proc = None
        self.frames = 0
        self.frame_seen = None
        self.status = None
        self.signalled = False
        self.planner = None
        self.screen_log = []      # (seconds, screens) each time they changed
        self.stand_in = None      # what --stand-in-stream-types did

    def reader(self, stream, start):
        with open(os.path.join(self.folder, "stderr.txt"), "w") as out:
            for raw in iter(stream.readline, b""):
                line = raw.decode("utf-8", "replace").rstrip("\n")
                t = time.time() - start
                self.lines.append((t, line))
                out.write("%8.2f %s\n" % (t, line))
                out.flush()


def snapshot(copy, start):
    path = os.path.join(copy.folder, "frame.bmp")
    try:
        st = os.stat(path)
    except OSError:
        return
    key = (st.st_mtime_ns, st.st_size)
    if key == copy.frame_seen:
        return
    copy.frame_seen = key
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError:
        return
    png = png_of_bmp(data)
    if png is None:
        return
    copy.frames += 1
    with open(os.path.join(copy.folder, "frames", "%04d-%06.1fs.png" % (copy.frames, time.time() - start)), "wb") as f:
        f.write(png)


def summarise(copy, names, seconds):
    out = []
    faults = [(t, l) for t, l in copy.lines if FAULT_RE.search(l)]
    if copy.signalled and faults and int(FAULT_RE.search(faults[-1][1]).group(1), 16) == TIME_SIGNAL:
        ended = "still going at the time limit (%d s)" % seconds
    elif faults:
        ended = "stopped at %.1f s" % faults[0][0]
    else:
        ended = "ended at its own exit, status %s" % copy.status
    out.append("copy %s: %s; exit %s; %d frames kept" % (copy.name, ended, copy.status, copy.frames))
    if copy.stand_in:
        out.append("  " + copy.stand_in)
    if faults:
        t, line = faults[0]
        m = FAULT_RE.search(line)
        sig, ip, address = (int(g, 16) for g in m.groups())
        out.append("  %s 0x%x at %s, address 0x%08x" % ("the time limit's signal" if sig == TIME_SIGNAL else "signal",
                                                         sig, names.where(ip), address))
        after = [l for tt, l in copy.lines if tt >= t]
        chain = []
        for l in after:
            f = FRAME_RE.search(l)
            if f:
                w = names.where(int(f.group(1), 16) - 1)
                if not chain or chain[-1] != w:
                    chain.append(w)
        if chain:
            out.append("  frame chain: " + " <- ".join(chain[:16]))
    if copy.screen_log:
        out.append("  screens shown (the window manager's screen objects, each time they changed): %d"
                   % len(copy.screen_log))
        for t, shown in copy.screen_log:
            out.append("    %7.1f s  %s" % (t, ", ".join(shown) or "none"))
    if copy.planner:
        presses = [(t, n) for t, n in copy.planner.notes if not n.startswith("screens:")]
        out.append("  plan: %d of %d steps done; presses and waits: %d" % (
            min(copy.planner.index, len(copy.planner.steps)), len(copy.planner.steps), len(presses)))
        for t, n in presses:
            out.append("    %7.1f s  %s" % (t, n))
    steps = [(t, STEP_RE.search(l).group(1)) for t, l in copy.lines if STEP_RE.search(l)]
    if steps:
        out.append("  gamepad script steps: %d" % len(steps))
    for t, s in steps:
        out.append("    %7.1f s  %s" % (t, s))
    calls = {}
    order = []
    for t, l in copy.lines:
        m = TRACE_RE.search(l)
        if not m:
            continue
        name, count = m.group(1), int(m.group(3))
        caller = tuple(int(a, 16) for a in re.findall(r"0x([0-9a-f]{8})", m.group(2)))
        key = (name, caller)
        if key not in calls:
            calls[key] = [t, count]
            order.append(key)
        calls[key][1] = max(calls[key][1], count)
    out.append("  online service calls (first call, name, calls the trace showed, the calls that led to it): %d"
               % len(order))
    for key in order:
        t, count = calls[key]
        out.append("    %7.1f s  %-38s %-12s from %s" % (
            t, key[0], "%d" % count if count <= 16 else "at least %d" % count,
            " <- ".join(names.where(a - 1) for a in key[1]) or "?"))
    errors = [(t, l.strip()) for t, l in copy.lines if ERROR_RE.search(l)]
    if errors:
        out.append("  the port's error lines (a port the copy could not bind, round 249): %d" % len(errors))
        for t, l in errors:
            out.append("    %7.1f s  %s" % (t, l[l.find("port online:"):]))
    return out


def main():
    global PRESS_TAPS, JOIN_FAILURES
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", required=True, help="port/link.py's tag (build/port/TAG/image-run.elf)")
    ap.add_argument("--link", action="store_true", help="build the run image with port/link.py first")
    ap.add_argument("--link-arg", action="append", default=[], metavar="ARG", help="passed on to port/link.py")
    ap.add_argument("--drive-d", required=True, help="the user's copy of the game's maps folder (read only)")
    ap.add_argument("--copy", action="append", required=True, metavar="NAME=SCRIPT",
                    help="a copy and its gamepad script (repeatable)")
    ap.add_argument("--seconds", type=float, default=300, help="each copy's time limit")
    ap.add_argument("--frame-every", type=float, default=5, help="seconds between frame snapshots")
    ap.add_argument("--graphics", choices=("software", "vulkan"), default="software")
    ap.add_argument("--root-from", metavar="RUN[/COPY]",
                    help="start each copy with the drives of the copy of the same name in run RUN of the tag "
                         "(kept with --keep), so the maps it copied into the cache are there; with /COPY, "
                         "every copy starts with that copy's drives")
    ap.add_argument("--root-files", action="append", default=[], metavar="GLOB",
                    help="with --root-from, copy only the files that match GLOB (a path under the drives' "
                         "folder, for example z/cache*.map; repeatable)")
    ap.add_argument("--until-cached", metavar="SLOTS",
                    help="end the run once every copy's cache holds a finished copy in each of these slots "
                         "(for example 0,1,2,3; see CacheSlots)")
    ap.add_argument("--join-failures", type=int, default=JOIN_FAILURES, metavar="N",
                    help="the plan's join step stops at the Nth failed join (the main menu back with a "
                         "message; default %d); 1: no second try, the failure stays on the screen" % JOIN_FAILURES)
    ap.add_argument("--end-after-join", type=float, metavar="SECONDS",
                    help="end the run SECONDS after a copy's join step has ended (joined, or the plan "
                         "stopped in it), for runs that measure joins")
    ap.add_argument("--taps", action="store_true",
                    help="make every press of a plan a tap: down for one of the game's reads, which a hold "
                         "shorter than a frame is not sure to be")
    ap.add_argument("--last-stay", type=float, metavar="SECONDS",
                    help="the last wait of every plan, in place of the plan's own")
    ap.add_argument("--watch", action="append", default=[], metavar="NAME[+OFFSET][->OFFSET2]:SIZE",
                    help="log a global's bytes (or, with ->OFFSET2, the bytes it points at) in each copy to "
                         "<copy>/watch.txt when they change")
    ap.add_argument("--stand-in-stream-types", action="store_true",
                    help="for a measurement only: give each copy's network_stream_allocate the port's "
                         "message types in place of retail's address (see StreamTypesStandIn)")
    ap.add_argument("--name", default="run", help="the run's folder under menu-run/")
    ap.add_argument("--out", default=None, help="the run's folder (default build/port/TAG/menu-run/NAME)")
    ap.add_argument("--offline", action="store_true", help="the link down (PORT_ONLINE_ADDRESS=off)")
    ap.add_argument("--keep", action="store_true", help="keep the copies' console drives")
    ap.add_argument("--env", action="append", default=[], metavar="NAME=VALUE", help="more environment for every copy")
    args = ap.parse_args()
    PRESS_TAPS = args.taps
    if args.join_failures < 1:
        sys.exit("--join-failures: 1 or more")
    JOIN_FAILURES = args.join_failures

    tagdir = os.path.join(ROOT, "build", "port", args.tag)
    image = os.path.join(tagdir, "image-run.elf")
    if args.link or not os.path.exists(image):
        cmd = [sys.executable, os.path.join(ROOT, "port", "link.py"), "--tag", args.tag, "--compiler", "clang",
               "--online-native"] + (["--reuse"] if os.path.exists(image) else []) + list(args.link_arg)
        print("link:", " ".join(cmd), flush=True)
        if subprocess.run(cmd, cwd=ROOT).returncode or not os.path.exists(image):
            sys.exit("the run image was not built")
    drive_d = os.path.abspath(args.drive_d)
    if not os.path.isdir(drive_d):
        sys.exit("--drive-d: no such folder")
    run_dir = os.path.abspath(args.out) if args.out else os.path.join(tagdir, "menu-run", args.name)
    if args.root_from and os.path.normpath(os.path.join(run_dir, "..", args.root_from.partition("/")[0])) == run_dir:
        sys.exit("--root-from names this run's own folder, which a run empties first")
    if os.path.exists(run_dir):
        shutil.rmtree(run_dir)
    os.makedirs(run_dir)

    sl = load("system_link_test", os.path.join(HERE, "system_link_test.py"))
    until = [int(s, 0) for s in args.until_cached.split(",")] if args.until_cached else None
    if until and not all(any(s == slot for _, slot in CACHE_SLOTS) for s in until):
        sys.exit("--until-cached: slots 0 to 5")
    copies = []
    for spec in args.copy:
        name, _, script = spec.partition("=")
        if not name or not script or not (script in PLANS or os.path.exists(script)):
            sys.exit("--copy %s: NAME=PLAN (%s) or NAME=SCRIPT with an existing script file"
                     % (spec, ", ".join(sorted(PLANS))))
        folder = os.path.join(run_dir, name)
        os.makedirs(os.path.join(folder, "frames"))
        seed = None
        if args.root_from:
            run, _, one = args.root_from.partition("/")
            seed = os.path.join(run_dir, "..", run, one or name, "root")
        if seed and os.path.isdir(seed):
            # the drives a kept run left (--keep): its cache copies are done
            target = os.path.join(folder, "root")
            if args.root_files:
                os.makedirs(target)
                picked = sorted(set(p for g in args.root_files for p in glob.glob(os.path.join(seed, g))
                                    if os.path.isfile(p)))
                for p in picked:
                    to = os.path.join(target, os.path.relpath(p, seed))
                    os.makedirs(os.path.dirname(to), exist_ok=True)
                    shutil.copy2(p, to)
                print("  %s: %d files of %s's drives (%s)" % (name, len(picked), args.root_from,
                                                            ", ".join(os.path.relpath(p, seed) for p in picked)),
                      flush=True)
            else:
                shutil.copytree(seed, target, symlinks=True)
                print("  %s: drives from run %s" % (name, args.root_from), flush=True)
        else:
            if seed:
                sys.exit("--root-from %s: no %s (a run kept with --keep, with a copy of this name)" % (args.root_from, seed))
            os.makedirs(os.path.join(folder, "root"))
        if script in PLANS:
            c = Copy(name, None, folder)
            plan = list(PLANS[script])
            if args.last_stay is not None:
                last = max(i for i, s in enumerate(plan) if s[0] == "stay")
                plan[last] = ("stay", args.last_stay)
            c.planner = Planner(c, plan, os.path.join(folder, "pad.txt"))
            open(c.planner.pad_file, "w").close()
        else:
            shutil.copy(script, os.path.join(folder, "gamepad-script.txt"))
            c = Copy(name, os.path.join(folder, "gamepad-script.txt"), folder)
        copies.append(c)
    screens = Screens(image)
    stand_in = StreamTypesStandIn(image) if args.stand_in_stream_types else None
    watch = Watch(image, args.watch) if args.watch else None
    cache = CacheSlots()
    frame_times = FrameTimes(image)
    asked = []                    # a TERM or INT signal to the runner: end the run as the time limit does

    def ask_end(signum, frame):
        asked.append(signum)
    signal.signal(signal.SIGTERM, ask_end)
    signal.signal(signal.SIGINT, ask_end)
    if any(c.planner for c in copies) and screens.manager is None:
        sys.exit("the image has no %s: the plans cannot see the screens" % WINDOW_MANAGER)
    bases = []
    for _ in copies:
        bases.append(sl.free_base(bases))

    start = time.time()
    threads = []
    for i, c in enumerate(copies):
        env = dict(os.environ, LC_ALL="C", LANG="C", HALO2_PORT_ROOT=os.path.join(c.folder, "root"),
                   HALO2_PORT_DRIVE_D=drive_d, HALO2_PORT_GAMEPADS="0",
                   HALO2_PORT_FRAME_FILE=os.path.join(c.folder, "frame.bmp"), PORT_ONLINE_TRACE="1",
                   PORT_ONLINE_ADDRESS="off" if args.offline else "127.0.0.1",
                   PORT_ONLINE_PORT_BASE=str(bases[i]))
        env.pop("PORT_ONLINE_BROADCAST", None)
        for k in [k for k in env if k.startswith("HALO2_PORT_WINDOW") or k in ("DISPLAY", "WAYLAND_DISPLAY")]:
            del env[k]                # never a window on a real display (port/window is off without these)
        env.pop("HALO2_PORT_FRAME_NUMBER", None)
        env.pop("HALO2_PORT_GAMEPAD_SCRIPT", None)
        env.pop("PORT_ONLINE_MENU_PAD", None)
        if c.planner:
            env["PORT_ONLINE_MENU_PAD"] = c.planner.pad_file
        else:
            env["HALO2_PORT_GAMEPAD_SCRIPT"] = c.script
        others = ",".join(str(b) for j, b in enumerate(bases) if j != i)
        env.pop("PORT_ONLINE_LINK_BASES", None)
        if others:
            env["PORT_ONLINE_LINK_BASES"] = others
        if args.graphics == "vulkan":
            env["HALO2_PORT_GRAPHICS"] = "vulkan"
        for e in args.env:
            k, _, v = e.partition("=")
            env[k] = v
        with open(os.path.join(c.folder, "environment.txt"), "w") as f:
            f.write("".join("%s=%s\n" % (k, env[k]) for k in sorted(env)
                            if k.startswith(("HALO2_PORT_", "PORT_ONLINE_"))))
        stdout = open(os.path.join(c.folder, "stdout.txt"), "wb")
        c.proc = subprocess.Popen([image], cwd=c.folder, stdout=stdout, stderr=subprocess.PIPE,
                                  stdin=subprocess.DEVNULL, env=env)
        stdout.close()
        th = threading.Thread(target=c.reader, args=(c.proc.stderr, start), daemon=True)
        th.start()
        threads.append(th)
        print("copy %s: pid %d, port base %s, others %s" % (c.name, c.proc.pid, env["PORT_ONLINE_PORT_BASE"],
                                                             env.get("PORT_ONLINE_LINK_BASES") or "none"), flush=True)

    next_frame = start + args.frame_every
    ended_why = None
    next_note = start + 60
    next_look = start + 1
    history = {}                  # copy -> {screen: since when it has been shown}
    while any(c.proc.poll() is None for c in copies):
        now = time.time()
        if now >= next_look:
            t = now - start
            for c in copies:
                if c.proc.poll() is not None:
                    continue
                if stand_in is not None and c.stand_in is None:
                    c.stand_in = stand_in.apply(c.proc.pid)
                    if c.stand_in:
                        print("  %s: %s" % (c.name, c.stand_in), flush=True)
                if watch is not None:
                    watch.look(c, t)
                cache.look(c, t)
                frame_times.look(c, t)
                shown = screens.read(c.proc.pid)
                if shown is None:
                    continue
                if not c.screen_log or c.screen_log[-1][1] != shown:
                    c.screen_log.append((t, shown))
                seen = history.setdefault(c.name, {})
                for name in list(seen):
                    if name not in shown and not name.startswith("="):
                        del seen[name]                # "=..." is a plan's mark, not a screen
                for name in shown:
                    seen.setdefault(name, t)
            for c in copies:
                if c.planner and c.proc.poll() is None:
                    c.planner.step(t, c.screen_log[-1][1] if c.screen_log else None, history)
            next_look = now + 1
        planned = [c for c in copies if c.planner]
        if planned and len(planned) == len(copies) and all(c.planner.done() for c in planned) and \
                all(now - start >= c.planner.wait_until for c in planned):
            print("  %.0f s: every plan is done" % (now - start), flush=True)
            args.seconds = now - start
        if until and not ended_why and all(cache.holds(c, until) for c in copies):
            ended_why = "every copy's cache holds slots %s: the run ends at %.0f s" % (args.until_cached, now - start)
            print("  " + ended_why, flush=True)
            args.seconds = now - start
        joins = [c.planner.join_ended for c in copies if c.planner and c.planner.join_ended is not None]
        if args.end_after_join is not None and joins and not ended_why and \
                now - start >= min(joins) + args.end_after_join:
            ended_why = "a join step ended at %.0f s: the run ends at %.0f s" % (min(joins), now - start)
            print("  " + ended_why, flush=True)
            args.seconds = now - start
        if asked and not ended_why:
            ended_why = "the runner was asked to end (signal %d) at %.0f s" % (asked[0], now - start)
            print("  " + ended_why, flush=True)
            args.seconds = now - start
        if now - start >= args.seconds:
            for c in copies:
                if c.proc.poll() is None:
                    c.signalled = True
                    c.proc.send_signal(TIME_SIGNAL)
            deadline = time.time() + KILL_AFTER
            while time.time() < deadline and any(c.proc.poll() is None for c in copies):
                time.sleep(0.2)
            for c in copies:
                if c.proc.poll() is None:
                    c.proc.kill()
            break
        if now >= next_frame:
            for c in copies:
                snapshot(c, start)
            next_frame = now + args.frame_every
        if now >= next_note:
            print("  %.0f s: %s" % (now - start, ", ".join(
                "%s %s, %d frames" % (c.name, "running" if c.proc.poll() is None else "ended", c.frames)
                for c in copies)), flush=True)
            next_note = now + 60
        time.sleep(0.25)
    for c in copies:
        c.status = c.proc.wait()
        snapshot(c, start)
    for th in threads:
        th.join(5)

    names = Names(image)
    lines = ["menu run %s: tag %s, %d copies, %s graphics, %s, limit %d s, %.1f s in all" % (
        os.path.basename(run_dir), args.tag, len(copies), args.graphics,
        "link down" if args.offline else "loopback network", args.seconds, time.time() - start)]
    if args.root_from:
        lines.append("drives from run %s%s" % (args.root_from, " (files %s)" % ", ".join(args.root_files)
                                                if args.root_files else ""))
    if ended_why:
        lines.append(ended_why)
    for c in copies:
        cache.look(c, time.time() - start)
        lines += summarise(c, names, args.seconds)
        lines += frame_times.lines(c.name, [w + ([o.name for o in copies if o is not c],)
                                            for w in (c.planner.join_windows if c.planner else [])])
        held = cache.log.get(c.name, [])
        lines.append("  map cache slots (each change: the map its finished copy holds): %d" % len(held))
        for t, slot, name in held:
            lines.append("    %7.1f s  slot %d: %s" % (t, slot, name or "(none)"))
    for c in copies:
        frame = os.path.join(c.folder, "frame.bmp")
        for f in (frame, frame + ".txt"):
            if os.path.exists(f):
                os.unlink(f)
        if not args.keep:
            shutil.rmtree(os.path.join(c.folder, "root"), ignore_errors=True)
    text = "\n".join(lines) + "\n"
    with open(os.path.join(run_dir, "summary.txt"), "w") as f:
        f.write(text)
    print(text, end="")


if __name__ == "__main__":
    main()
