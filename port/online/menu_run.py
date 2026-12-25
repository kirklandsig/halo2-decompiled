#!/usr/bin/env python3
"""port/online/menu_run.py: copies of the whole game, each with the port's
own start-up (port/link.py's run image), driven through the game's menus by
a scripted gamepad, on the loopback network, with the online service trace
on.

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
- <copy>/session.txt and results.txt: the session's owner state each time
  it changed, and the results as the game keeps them while the results
  screen is shown;
- <copy>/fight.txt: with --fight, each score as it changed and how the
  round ended;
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
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from RUN/COPY --profile kept \\
        --copy host=system-link-host-start --copy client=system-link-join --taps
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from RUN/COPY \\
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \\
        --copy client2=system-link-join-game-end --games 2 --game-seconds 45
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from RUN/COPY \\
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \\
        --copy client2=system-link-join-game-end --quit host --games 2 --game-seconds 45
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from RUN/COPY \\
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \\
        --copy client2=system-link-join-game-end --fight --seconds 3600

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
z/cache*.map and n/cache*.map, without the profiles).

The runner also logs each copy's map cache slots (CacheSlots: the map a
slot's file holds, once its copy has finished) to <copy>/cache.txt and the
summary; --until-cached SLOTS ends the run once every copy holds a finished
copy in each of those slots (0 and 1 on z:, 2 to 5 on n:). The summary
gives each copy's frame times (FrameTimes), over the run, each
minute and each join; --end-after-join SECONDS ends the run that long
after a copy's join step has ended. --last-stay
SECONDS changes the last wait of every plan; --taps makes every press a
tap (menu_pad.c), which the game's next read of the gamepad is sure to
see. A TERM or INT signal to the
runner ends the run as the time limit does (the copies report where they
were, the summary is written and the drives deleted unless --keep).

A plan takes the title's list of profiles as it finds it (the
plans' "profile" step, PLANS below): on a new drive the list has only
"create new profile", and the name screen that follows takes the name the
game offers; on a drive a run kept (--root-from without --root-files, or
with u/ among them) the game puts the focus on the profile the kept
preferences name as the gamepad's last, and A takes it with no name
asked. So a run can start from another run's whole drives. The summary
says which a copy took, and how many saved profiles its drives had at the
start. --profile new stops a plan that took a saved profile; --profile
kept takes a saved profile even when the focus starts on "create new
profile" (drives seeded with u/ and without the preferences), and stops a
plan only when the drive has none.

The step reads the list from the copy's memory (ProfileList):
its items in order, the profile each stands for (its name, and the
account it remembers), and the item in focus. It moves the focus onto
the item it wants with one dpad tap at a time, each checked in memory
before the next, and presses A only with the focus on it. So
--profile-name NAME takes a saved profile by its name on a drive with
several (the plan stops when no item has the name), --profile new moves
to "create new profile" (a new profile beside the saved ones), and
--profile kept moves to the first saved profile. The list also holds the
game's own "Default" profile (a cached one, not a file of the drive:
saved_game_list_by_type), which the game sorts among the drive's. The summary
lists the list as read each time the step acted. When the list cannot be
read the step presses A on the item in focus, as before, and --profile
kept goes back from the name screen with B and takes the item under the
first.

A saved profile that remembers an account, with the console's automatic
sign-in on (HALO2_PORT_AUTO_LOGON=1 and the account among
PORT_ONLINE_ACCOUNTS), is signed in at once by A, and with no service to
answer, that sign-in ends in the network problems dialog. The
game tries its automatic sign-in once a run (online_find_automatic_signin_user sets
g_online_auto_signin_attempted, which nothing clears; online_can_sign_in_automatically then answers no). So when
the plan goes on to the main menu (its next step is the list of
accounts), the step answers the dialog with Cancel, where its focus
starts, presses START on the title and takes the same profile again: the
list of accounts follows, and the plan's next step answers it with "Don't
sign in". A plan that stays after the profile step
(title-profile) keeps the dialog on the screen, as before.

A system link game to its end: the plans
system-link-host-game-end and system-link-join-game-end (GAME_PLANS).
The host makes a game, waits for every joining copy, starts the game
from the lobby, and after --game-seconds in the map ends it as a player
does: START, the pause screen's end game item, the first choice of the
dialog that asks. The pause list and the dialog are read from the copy's
memory (PauseList, ChoiceDialog) and the focus is moved a checked tap at
a time; nothing is pressed in a game on a list that was not read. When
the results screen has been shown for a while the host presses B there,
which for the session's leader is the way back to the lobby. A joining
copy presses nothing after its join: its plan waits for the game, the
results and the lobby again. --games N makes all of it N times, the next
game started from the lobby the last one came back to. The runner reads
each copy's session owner state with its screens (Session: 1 the lobby,
3 in the game, 4 post-game) and, while the results screen is shown, the
rows the game keeps for it (Results: each player's name, score and
place); the summary has both, and a line for each game. With --quit COPY
a copy quits the first game from its pause list instead (the list's first
item and the first choice of the dialog that asks): a joining copy's
plan ends there and the host goes on without it. When the host quits,
the session has a new leader among the copies that stay. With one copy
left its game ends by itself; with more the game goes on, so each staying
copy opens its pause list and the one that finds the end game item there
ends the game. Each of them then taps B on the results: the lobby
follows for the leader, and any other is asked whether to leave, answers
with B and waits.
With --games N the copies that stay go on: whichever of them leads the
session (read from its memory: Session, the test network_session_manager_is_leader makes)
starts each next game from the lobby and ends it, and the others follow.

A game ended by its own rules (--fight): nobody opens a pause
screen. Once a copy is in the map its player walks to the others and
fights them (menu_fight.py, through the pad file's steer lines) until the
game ends it: one player has the score to win, or the time limit has
passed. The results and the lobby follow as above. With --fight-copy
COPY only COPY's player fires and strikes, and the others walk to it, so
the points go to one player. The summary has the limits the game's
options hold, every score as it changed, and how the round ended.

Guests (--guests [COPY=]N): one to three more gamepads on a copy, whose
players press START in the lobby, as people who share a television do. The
game asks each for a profile there, and offers the drive's saved profiles
that nobody on the machine has yet and its own "Default", which serves any
number, but never "create new profile" (profile_list_rebuild). For guests with
profiles of their own, --make-guests [COPY=]N makes them: that many more
gamepads sign in on the sign-in screen before the lobby, each with a new
profile. The host starts the game when every guest is in. In the map the
guests walk, turn, jump, shoot and throw grenades. --next-map N and
--next-type N have the session's leader move N items down the lobby's lists
of maps and of game types before each game after the first; --map N and
--type N do so before the first. The summary has the machines and players of
the session, its game type and the map each time they changed.

A drive with more saved profiles than the title's list has items (four:
"create new profile" and three profiles) scrolls: a move down from the
last item shows the next profile there, with the focus still on the last
item. The profile step follows that (it waits for the
item in focus to stand for another profile, not for the focus to change
its place), so --profile-name finds a profile that is not shown at first.

With --windows the copies are Windows programs, run under
Wine: the tag's Windows image (port/link.py --windows builds it beside the
run image: windows/image-msvcrt.exe, or image-ucrtbase.exe with
--windows-library ucrtbase), in a prefix that needs no update (the probe's
wine_ready: no Wine service is started or stopped here). What differs
from a POSIX copy:
- the names come from the image's map file (the linker's, beside the
  image) instead of the image's own symbols, and a copy's memory is read
  at the address the image is mapped at in its Wine process;
- the settings that name a file or a folder are given as paths on Wine's
  drive Z:;
- the copy's standard error goes to a file (stderr-wine.txt; under Wine a
  service of Wine's may outlive the program and hold a pipe open), which
  the runner follows as it follows a pipe;
- no copy is ever signalled or stopped. A copy ends itself: at the time
  limit through the port's Windows start-up (HALO2_PORT_WINDOWS_SECONDS,
  which says where the main thread was), and before it, when the run ends
  early, through the line "end" the runner adds to its pad file
  (menu_pad.c: the runtime's own interrupt). A copy with a gamepad script
  of fixed times has no pad file, so it runs to its time limit. The
  runner waits for the copies; one still running 60 s past its limit is
  left to end itself, with its drives kept, and the summary says so.
With --windows-copy NAME (repeatable) only the named copies are Windows
programs and the rest POSIX programs, each kind with its own image and
names: a mixed run, in which the two kinds find and join each other on
the loopback network (Wine's sockets are the host's).

With --windows-desktop [WxH] each Windows copy starts on a desktop of Wine's
own that has no display driver, as port/link.py's option of that name does it
(its own functions are called for it). Wine's ordinary desktop opens no window
when the host has no display; on its own one the program can open its window,
which nobody sees, so a test of the window can come through the menus. The
copy's process is then a grandchild of the one the runner starts: it is found by
its image and its drives' folder, its output comes back through files in the
copy's folder windows-desktop, and it ends itself as every Windows copy does.
Wine's desktop and its command go with it.
"""
import argparse
import glob
import importlib.util
import os
import pathlib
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
# --windows: the lines of the port's Windows start-up (port/runtime/windows/start.c): its time limit's
# end and the main thread's place then, its crash report, and the program's own interrupt (the pad's
# "end" line); and how long the runner waits past a copy's own time limit (it never stops a copy)
WINDOWS_LIMIT_RE = re.compile(r"port windows: still running after (\d+) s")
WINDOWS_MAIN_RE = re.compile(r"port windows: the main thread at 0x([0-9a-f]{8}) \(image base 0x([0-9a-f]{8})\)(.*)")
WINDOWS_CRASH_RE = re.compile(r"port windows: crash: exception 0x([0-9a-f]{8}) at 0x([0-9a-f]{8}) "
                              r"\(image base 0x([0-9a-f]{8})\)(.*)")
WINDOWS_INTERRUPT_RE = re.compile(r"port windows: an interrupt from the program")
WINDOWS_GRACE_SECONDS = 60
WINDOWS_END_LINE = "end"            # menu_pad.c: the copy ends itself
# the settings that name a host file, which a Windows copy gets as a path on Wine's drive Z: (with the
# drives' folders, HALO2_PORT_DRIVE_<LETTER>)
WINDOWS_PATH_SETTINGS = ("HALO2_PORT_ROOT", "HALO2_PORT_FRAME_FILE", "HALO2_PORT_GAMEPAD_SCRIPT",
                         "PORT_ONLINE_MENU_PAD", "HALO2_PORT_XBE")
MAP_ROW_RE = re.compile(r"^\s*([0-9a-f]{4}):([0-9a-f]{8})\s+(\S+)\s+([0-9a-f]{8,16})\s+\S")
MAP_SECTION_RE = re.compile(r"^\s*([0-9a-f]{4}):([0-9a-f]{8})\s+([0-9a-f]+)H\s+(\S+)\s+(CODE|DATA)\s*$")
MAP_BASE_RE = re.compile(r"^\s*Preferred load address is ([0-9a-fA-F]+)")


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

def map_symbols(map_file):
    """(the rows, the preferred load address) of a Windows image's map file
    (the linker's /MAP): each public and static symbol as (address, kind,
    name), in the address's order, with the address the image has at its
    preferred base, the kind in nm's letters by the row's section (T in a
    code section, D in .data or .bss, R in any other), and the name as the
    ELF image has it: a C name without the underscore a 32-bit COFF object
    puts in front (C++ names, which start with '?', and fast-call names,
    with '@', are left)."""
    sections = {}                 # number -> [(start, end, letter)]
    rows = []
    base = 0
    with open(map_file, errors="replace") as f:
        for line in f:
            m = MAP_SECTION_RE.match(line)
            if m:
                start = int(m.group(2), 16)
                name = m.group(4)
                letter = "T" if m.group(5) == "CODE" else "D" if name.split("$")[0] in (".data", ".bss") else "R"
                sections.setdefault(m.group(1), []).append((start, start + int(m.group(3), 16), letter))
                continue
            m = MAP_BASE_RE.match(line)
            if m:
                base = int(m.group(1), 16)
                continue
            m = MAP_ROW_RE.match(line)
            if not m or m.group(1) == "0000":
                continue
            offset = int(m.group(2), 16)
            letter = next((k for a, b, k in sections.get(m.group(1), ()) if a <= offset < b), "R")
            name = m.group(3)
            if name.startswith("_") and not name.startswith("__imp_"):
                name = name[1:]
            rows.append((int(m.group(4), 16), letter, name))
    rows.sort(key=lambda r: r[0])
    return rows, base


def image_symbols(image):
    """(the image's defined symbols as (address, kind, name) in the
    address's order, its preferred load address): an ELF image's own (nm;
    the address 0, as it is not moved), or a Windows image's from the map
    file beside it (map_symbols)."""
    if image.endswith(".exe"):
        return map_symbols(os.path.splitext(image)[0] + ".map")
    out = subprocess.run(["nm", "-n", "--defined-only", image], capture_output=True, text=True).stdout
    rows = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3:
            rows.append((int(parts[0], 16), parts[1], parts[2]))
    return rows, 0


def mapped_base(pid, image):
    """Where the image's file is mapped from its first byte in the process
    (/proc/PID/maps), or None while it is not: a Windows copy's image in
    its Wine process, which Wine starts in the process the runner started."""
    real = os.path.realpath(image)
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                parts = line.split(None, 5)
                if len(parts) == 6 and int(parts[2], 16) == 0 and parts[5].rstrip("\n") == real:
                    return int(parts[0].split("-")[0], 16)
    except (OSError, ValueError):
        pass
    return None


class Names:
    """The image's code symbols, to name a code address: the function it is
    in, with Microsoft's decoration taken off where it is plain."""

    def __init__(self, image):
        self.syms = [(a, n) for a, k, n in image_symbols(image)[0] if k in "tTwW"]
        self.addrs = [a for a, _ in self.syms]
        # a Windows image's linker folds functions with the same code into
        # one, which then has every one of their names: such a place is
        # named by the first of them in the alphabet, and says how many
        self.folded = {}
        if image.endswith(".exe"):
            for a, n in self.syms:
                self.folded.setdefault(a, set()).add(self.plain(n))
            self.folded = dict((a, sorted(v)) for a, v in self.folded.items() if len(v) > 1)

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
        if base in self.folded:
            return "%s+0x%x (one code for %d functions)" % (self.folded[base][0], address - base,
                                                           len(self.folded[base]))
        return "%s+0x%x" % (self.plain(name), address - base)


# ---------------------------------------------------------------- screens

WINDOW_MANAGER = "g_window_manager"         # the game's window manager (include/window_channels.h)
VTABLE_RE = re.compile(r"^\?\?_7([A-Za-z_]\w*)[@~][@~]6B[@~]$")


class Screens:
    """The screens a copy shows, read from its memory as link.py's sampler
    reads a run's (the parent may read /proc/PID/mem): every screen object
    the window manager points at, named by its class's table of virtual
    functions in the image's symbols."""

    def __init__(self, image):
        self.tables = {}
        self.manager = None
        syms = []
        for address, kind, name in image_symbols(image)[0]:
            syms.append(address)
            m = VTABLE_RE.match(name)
            if m and "screen" in m.group(1):
                self.tables[address] = m.group(1)
            if Names.plain(name) == WINDOW_MANAGER and kind in "bBdD":
                self.manager = address
        later = [a for a in syms if self.manager is not None and a > self.manager]
        self.size = min(min(later) - self.manager, 0x2000) if later else 0x1400

    def objects(self, copy):
        """{class name: the addresses of its screen objects} the copy's
        window manager points at, or None."""
        where = copy.memory()
        if self.manager is None or where is None:
            return None
        pid, moved = where
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.manager + moved)
                data = mem.read(self.size)
                found = {}
                for (pointer,) in struct.iter_unpack("<I", data[:len(data) // 4 * 4]):
                    if pointer < 0x10000:
                        continue
                    try:
                        mem.seek(pointer)
                        word = mem.read(4)
                    except (OSError, ValueError, OverflowError):
                        continue
                    if len(word) == 4:
                        name = self.tables.get(struct.unpack("<I", word)[0] - moved)
                        if name:
                            found.setdefault(name, set()).add(pointer)
                return found
        except OSError:
            return None

    def read(self, copy):
        """The class names of the screens the copy's window manager holds,
        or None."""
        found = self.objects(copy)
        return None if found is None else tuple(sorted(found))


# The title's list of profiles in a copy's memory: the list's
# items in its order, the profile each one stands for, and the item in
# focus. The offsets are those of the matched classes as the port's clang
# lays them out (Microsoft's layout, which is the console's), measured
# with offsetof() through port/probe.py's clang command.
PROFILE_SCREEN_LIST = 0x614       # c_profile_mode_screen::menu (c_profile_mode_list), after c_screen_with_menu
WIDGET_PARENT = 0x10              # c_ui_widget::parent
WIDGET_CHILD = 0x14               # c_ui_widget::child: the list's first item widget
WIDGET_NEXT = 0x18                # c_ui_widget::next
ITEM_DATUM = 0x70                 # c_ui_list_entry::datum_index: the item's datum in the list's pool, or NONE
LIST_POOL = 0x70                  # c_ui_item_list::data: the list's record pool (profile_list_rebuild fills it)
POOL_SIZE = 0x24                  # s_record_pool::size: one datum's bytes
POOL_COUNT = 0x3c                 # s_record_pool::actual_count: the data in use
POOL_DATA = 0x44                  # s_record_pool::data
DATUM_INDEX = 4                   # s_profile_list_datum::index: the profile's file index, NONE for "create new profile"
LIST_ENTRIES = 0x2a8              # c_profile_mode_list::profiles: the shown items' profiles (c_profile_selection_list_base::v24)
LIST_ENTRY_SIZE = 0x248           # s_profile_list_entry
LIST_ENTRY_COUNT = 4              # c_profile_mode_list::get_items: always four
ENTRY_INDEX = 0                   # s_profile_list_cached_entry::index: the profile's file index, or NONE
ENTRY_NAME = 0xc                  # the profile's name, 32 wide characters (settings +0x8)
ENTRY_ACCOUNT = 0x4c              # the account the profile remembers, 16 bytes (settings +0x48: player_slot_remember_gamertag
                                  # writes the gamertag there when a sign-in ends connected, task_succeeded)
WINDOW_FOCUS = 0x34               # c_window_channel::focus (window_manager_get_focused_widget)
# c_window_manager's windows: default_window, windows_5[5], windows_3[5],
# windows_1[5], window_0, window_4 and window_2
MANAGER_WINDOWS = [0x2c] + [0x94 + 0x40 * i for i in range(5)] + [0x1d4 + 0x38 * i for i in range(5)] + \
    [0x2ec + 0x38 * i for i in range(5)] + [0x404, 0x448, 0x610]
NONE_WORD = 0xffffffff
# The list of accounts (c_gamertag_select_screen), measured the
# same way: its list (c_gamertag_select_list, a c_ui_item_list like the
# profile list's) is the first member after c_screen_with_menu, and each
# datum of its pool is an s_gamertag_datum (0x74 bytes): a kind, and the
# account's record (XONLINE_USER, the gamertag at +0xc). initialize fills it:
# "Don't sign in" first (kind 0x1023: handle_item signs the profile in
# with no account), then the machine's accounts, then the new account
# item (kind 0x1971: the dashboard's sign-up); focus_signed_in_gamertag
# puts the focus on the account the profile remembers.
ACCOUNT_SCREEN_LIST = 0x614       # c_gamertag_select_screen::list
ACCOUNT_DATUM_KIND = 2            # s_gamertag_datum::type
ACCOUNT_DATUM_TAG = 4 + 0xc       # s_gamertag_datum::user (+4), the record's gamertag (+0xc), 16 bytes
ACCOUNT_DATUM_SIZE = 0x74
ACCOUNT_NONE = 0x1023             # "Don't sign in"
ACCOUNT_NEW = 0x1971              # the new account item


class ProfileList:
    """The title's list of profiles (c_profile_mode_screen) as a copy's
    memory holds it. The items are the list's item widgets in their order
    (c_ui_item_list::child, then each one's next), each with its datum in
    the list's pool: the datum's index is a profile's file index, or NONE
    for "create new profile" (profile_list_rebuild). The name and the account a
    profile remembers come from the list's four entries, which
    c_profile_selection_list_base::v24 fills for the items shown. The item in focus is the
    one the focus of a window of the window manager is in
    (c_ui_widget::has_focus_in_subtree: the window's focus or one of its
    parents)."""

    def __init__(self, screens):
        self.screens = screens

    @staticmethod
    def peek(mem, address, size):
        try:
            mem.seek(address)
            data = mem.read(size)
        except (OSError, ValueError, OverflowError):
            return None
        return data if len(data) == size else None

    def word(self, mem, address):
        data = self.peek(mem, address, 4)
        return None if data is None else struct.unpack("<I", data)[0]

    def read(self, copy):
        """{"items": [{"index", "name", "account"}...] in the list's order
        ("index" None for "create new profile"), "focus": the position of
        the item in focus or None, "data": the data the list's pool holds},
        or None when the copy shows no list or it cannot be read."""
        found = self.screens.objects(copy)
        if not found or PROFILE_LIST not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        pid, moved = where
        screen = min(found[PROFILE_LIST])
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                lst = screen + PROFILE_SCREEN_LIST
                pool = self.word(mem, lst + LIST_POOL)
                if not pool:
                    return None
                size, count, data = (self.word(mem, pool + o) for o in (POOL_SIZE, POOL_COUNT, POOL_DATA))
                raw = self.peek(mem, lst + LIST_ENTRIES, LIST_ENTRY_SIZE * LIST_ENTRY_COUNT)
                if None in (size, count, data, raw) or not 4 <= size <= 0x100:
                    return None
                profiles = {}
                for k in range(LIST_ENTRY_COUNT):
                    e = raw[k * LIST_ENTRY_SIZE:(k + 1) * LIST_ENTRY_SIZE]
                    index = struct.unpack_from("<i", e, ENTRY_INDEX)[0]
                    if index != -1:
                        name = e[ENTRY_NAME:ENTRY_NAME + 64].decode("utf-16-le", "replace").split("\0")[0]
                        account = e[ENTRY_ACCOUNT:ENTRY_ACCOUNT + 16].split(b"\0")[0].decode("ascii", "replace")
                        profiles[index] = (name, account)
                items = []
                widget = self.word(mem, lst + WIDGET_CHILD)
                while widget and len(items) < 16:
                    datum = self.word(mem, widget + ITEM_DATUM)
                    if datum is None:
                        return None
                    if datum != NONE_WORD:
                        value = self.word(mem, data + (datum & 0xffff) * size + DATUM_INDEX)
                        if value is None:
                            return None
                        index = None if value == NONE_WORD else value
                        name, account = profiles.get(index, (None, None)) if index is not None \
                            else ("create new profile", "")
                        items.append({"widget": widget, "index": index, "name": name, "account": account})
                    widget = self.word(mem, widget + WIDGET_NEXT)
                chain = self.focus_chain(mem, moved)
                focus = [i for i, item in enumerate(items) if item["widget"] in chain]
                return {"items": items, "focus": focus[0] if len(focus) == 1 else None, "data": count}
        except OSError:
            return None

    def focus_chain(self, mem, moved):
        """The widgets that are the focus of one of the window manager's
        windows, or hold it (c_ui_widget::has_focus_in_subtree)."""
        chain = set()
        for offset in MANAGER_WINDOWS:
            w = self.word(mem, self.screens.manager + moved + offset + WINDOW_FOCUS)
            for _ in range(32):
                if not w or w in chain:
                    break
                chain.add(w)
                w = self.word(mem, w + WIDGET_PARENT)
        return chain

    @staticmethod
    def describe(view):
        parts = []
        for i, item in enumerate(view["items"]):
            text = item["name"] if item["name"] is not None else "(no name read)"
            if item["index"] is not None:
                text = "%s (%s %d%s)" % (text, "the game's own, cached" if (item["index"] >> 21) & 1 else "file",
                                         item["index"],
                                          ", remembers the account %s" % item["account"] if item["account"] else "")
            parts.append("%d %s%s" % (i + 1, text, " [focus]" if view["focus"] == i else ""))
        return "; ".join(parts) + ("" if view["focus"] is not None else "; the focus not read") + \
            ("" if view["data"] == len(view["items"]) else "; %d in the list's pool" % view["data"])


class AccountList(ProfileList):
    """The list of accounts (c_gamertag_select_screen) as a
    copy's memory holds it: its items in order, each "Don't sign in", an
    account (by its gamertag) or the new account item, and the item in
    focus, read as ProfileList reads the list of profiles."""

    def read(self, copy):
        """{"items": [{"kind": "none" | "account" | "new", "name"}...],
        "focus": its position or None, "data": the data in the pool}, or
        None when the copy shows no list of accounts or it cannot be read."""
        found = self.screens.objects(copy)
        if not found or PROFILE_ACCOUNTS not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        pid, moved = where
        screen = min(found[PROFILE_ACCOUNTS])
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                lst = screen + ACCOUNT_SCREEN_LIST
                pool = self.word(mem, lst + LIST_POOL)
                if not pool:
                    return None
                size, count, data = (self.word(mem, pool + o) for o in (POOL_SIZE, POOL_COUNT, POOL_DATA))
                if None in (size, count, data) or size != ACCOUNT_DATUM_SIZE:
                    return None
                items = []
                widget = self.word(mem, lst + WIDGET_CHILD)
                while widget and len(items) < 16:
                    datum = self.word(mem, widget + ITEM_DATUM)
                    if datum is None:
                        return None
                    if datum != NONE_WORD:
                        raw = self.peek(mem, data + (datum & 0xffff) * size, size)
                        if raw is None:
                            return None
                        kind = struct.unpack_from("<H", raw, ACCOUNT_DATUM_KIND)[0]
                        tag = raw[ACCOUNT_DATUM_TAG:ACCOUNT_DATUM_TAG + 16].split(b"\0")[0].decode("ascii", "replace")
                        what = "none" if kind == ACCOUNT_NONE else "new" if kind == ACCOUNT_NEW else "account"
                        items.append({"widget": widget, "kind": what,
                                      "name": {"none": "Don't sign in", "new": "the new account item"}.get(what, tag)})
                    widget = self.word(mem, widget + WIDGET_NEXT)
                chain = self.focus_chain(mem, moved)
                focus = [i for i, item in enumerate(items) if item["widget"] in chain]
                return {"items": items, "focus": focus[0] if len(focus) == 1 else None, "data": count}
        except OSError:
            return None

    @staticmethod
    def describe(view):
        return "; ".join("%d %s%s%s" % (i + 1, item["name"], " (account)" if item["kind"] == "account" else "",
                                        " [focus]" if view["focus"] == i else "")
                         for i, item in enumerate(view["items"])) + \
            ("" if view["focus"] is not None else "; the focus not read")


# The multiplayer pause screen's list and the choice dialog,
# measured the same way. The pause screen (c_mp_pause_game_screen, which
# the window manager opens for START in a multiplayer game) has its list
# (c_mp_pause_game_list) as its first member after c_screen_with_menu; the
# list's pool holds an s_list_item_datum (4 bytes, the item at +2) for
# each item the game put in: 0 quit, 1 the player's settings, 2 the
# handicap, 3 change teams (when the game allows it), 4 the squad's
# privacy (the session's leader, on the online service) and 5 end game
# (the session's leader, network_session_manager_is_leader, while the game may end). Its five
# item widgets are the list's own array. The choice dialog
# (c_dialog_choice_screen) keeps the dialog's number and its default
# choice in its base (c_dialog_screen) and its list of two items after it;
# an item's datum is the choice, 0 the first (whose callback the caller
# gave: for dialog 0xaf, the end of the game) and 1 the second (which B
# also chooses).
PAUSE_SCREEN = "c_mp_pause_game_screen"
PAUSE_SCREEN_LIST = 0x614         # c_mp_pause_game_screen::list
PAUSE_DATUM_SIZE = 4              # s_list_item_datum
PAUSE_DATUM_ITEM = 2              # s_list_item_datum::item
PAUSE_ITEMS = 0x88                # c_mp_pause_game_list::items: five widgets of 0x80 bytes
PAUSE_ITEM_COUNT = 5
PAUSE_ITEM_SIZE = 0x80
PAUSE_END_GAME = 5                # mp_pause_game_list_choose_end_game
PAUSE_QUIT = 0                    # mp_pause_game_list_choose_quit
PAUSE_ITEM_NAMES = {0: "quit", 1: "settings", 2: "handicap", 3: "change teams", 4: "squad privacy", 5: "end game"}
DIALOG_SCREEN = "c_dialog_choice_screen"
DIALOG_NUMBER = 0x610             # c_dialog_screen::dialog_id
DIALOG_DEFAULT = 0xe14            # c_dialog_screen::default_choice, a byte: 1 the first choice starts in focus, 2 the second
DIALOG_SCREEN_LIST = 0xe1c        # c_dialog_choice_screen::list
DIALOG_ITEMS = 0x88               # c_dialog_choice_list::items: two widgets of 0x80 bytes
DIALOG_END_GAME = 0xaf            # mp_pause_game_list_choose_end_game's question
DIALOG_QUIT = (0x07, 0x37, 0xa1, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xba, 0xbb, 0xbc, 0xbd, 0xbe)
                                  # mp_pause_game_list_choose_quit's questions: which one depends on the game
                                  # and on who asks; the first choice of each is mp_pause_game_quit_confirmed
DIALOG_LEAVE = 0x98               # c_postgame_statistics_screen::handle_back's, for a machine that does not lead:
                                  # its first choice leaves the game (postgame_on_leave_confirmed: session_lobby_leave_both)
RESULTS_SCREEN = "c_postgame_statistics_screen"   # the post-game statistics; B there takes the leader's session back to the lobby
RESULTS_REVIEW = 0x5ef0           # c_postgame_statistics_screen::is_lobby_review: the screen is the lobby's review of the last
                                  # game (screen 0xb9, postgame_lobby_show_last_game_results), where B only closes it
LOBBY_SCREEN = "c_session_lobby_screen"


class PauseList(ProfileList):
    """The multiplayer pause screen's list (c_mp_pause_game_screen) as a copy's memory holds it: the items its widgets show, in
    order, each by the game's own item number, and the item in focus."""

    def read(self, copy):
        """{"items": [{"item": the game's item number, "name"}...],
        "focus": its position or None, "data": the data in the pool}, or
        None when the copy shows no pause screen or it cannot be read."""
        found = self.screens.objects(copy)
        if not found or PAUSE_SCREEN not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        pid, moved = where
        screen = min(found[PAUSE_SCREEN])
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                lst = screen + PAUSE_SCREEN_LIST
                pool = self.word(mem, lst + LIST_POOL)
                if not pool:
                    return None
                size, count, data = (self.word(mem, pool + o) for o in (POOL_SIZE, POOL_COUNT, POOL_DATA))
                if None in (size, count, data) or size != PAUSE_DATUM_SIZE:
                    return None
                own = set(lst + PAUSE_ITEMS + k * PAUSE_ITEM_SIZE for k in range(PAUSE_ITEM_COUNT))
                items = []
                widget = self.word(mem, lst + WIDGET_CHILD)
                seen = 0
                while widget and seen < 32:
                    seen += 1
                    if widget in own:
                        datum = self.word(mem, widget + ITEM_DATUM)
                        if datum is None:
                            return None
                        if datum != NONE_WORD:
                            raw = self.peek(mem, data + (datum & 0xffff) * size, size)
                            if raw is None:
                                return None
                            item = struct.unpack_from("<h", raw, PAUSE_DATUM_ITEM)[0]
                            items.append({"widget": widget, "item": item,
                                          "name": PAUSE_ITEM_NAMES.get(item, "item %d" % item)})
                    widget = self.word(mem, widget + WIDGET_NEXT)
                chain = self.focus_chain(mem, moved)
                focus = [i for i, item in enumerate(items) if item["widget"] in chain]
                return {"items": items, "focus": focus[0] if len(focus) == 1 else None, "data": count}
        except OSError:
            return None

    @staticmethod
    def describe(view):
        return "; ".join("%d %s%s" % (i + 1, item["name"], " [focus]" if view["focus"] == i else "")
                         for i, item in enumerate(view["items"])) + \
            ("" if view["focus"] is not None else "; the focus not read") + \
            ("" if view["data"] == len(view["items"]) else "; %d in the list's pool" % view["data"])


class ChoiceDialog(ProfileList):
    """A choice dialog (c_dialog_choice_screen) as a copy's
    memory holds it: the dialog's number, the choice its definition puts
    the focus on, its two items in order (each the choice it stands for,
    0 the first and 1 the second) and the item in focus."""

    def read(self, copy):
        """{"number", "default", "items": [{"choice", "name"}...], "focus":
        its position or None, "data": 2}, or None when the copy shows no
        choice dialog or it cannot be read."""
        found = self.screens.objects(copy)
        if not found or DIALOG_SCREEN not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        pid, moved = where
        screen = min(found[DIALOG_SCREEN])
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                number = self.word(mem, screen + DIALOG_NUMBER)
                default = self.word(mem, screen + DIALOG_DEFAULT)
                lst = screen + DIALOG_SCREEN_LIST
                if number is None or default is None:
                    return None
                default &= 0xff         # a byte; the three after it are not the definition's
                own = set(lst + DIALOG_ITEMS + k * PAUSE_ITEM_SIZE for k in range(2))
                items = []
                widget = self.word(mem, lst + WIDGET_CHILD)
                seen = 0
                while widget and seen < 32:
                    seen += 1
                    if widget in own:
                        datum = self.word(mem, widget + ITEM_DATUM)
                        if datum is None:
                            return None
                        if datum != NONE_WORD:
                            choice = datum & 0xffff
                            items.append({"widget": widget, "choice": choice,
                                          "name": {0: "the first choice", 1: "the second choice"}.get(
                                              choice, "choice %d" % choice)})
                    widget = self.word(mem, widget + WIDGET_NEXT)
                chain = self.focus_chain(mem, moved)
                focus = [i for i, item in enumerate(items) if item["widget"] in chain]
                return {"number": number, "default": default, "items": items,
                        "focus": focus[0] if len(focus) == 1 else None, "data": 2}
        except OSError:
            return None

    @staticmethod
    def describe(view):
        return "dialog 0x%x (its definition's default choice: %d): " % (view["number"], view["default"]) + \
            "; ".join("%d %s%s" % (i + 1, item["name"], " [focus]" if view["focus"] == i else "")
                      for i, item in enumerate(view["items"])) + \
            ("" if view["focus"] is not None else "; the focus not read")


class ResultsScreen(ProfileList):
    """Whether the results screen a copy shows is the lobby's review of
    the last game: c_postgame_statistics_screen's flag, set
    for screen 0xb9. True or False, or None when the copy shows no
    results screen or it cannot be read."""

    def read(self, copy):
        found = self.screens.objects(copy)
        if not found or RESULTS_SCREEN not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        try:
            with open("/proc/%d/mem" % where[0], "rb", buffering=0) as mem:
                flag = self.peek(mem, min(found[RESULTS_SCREEN]) + RESULTS_REVIEW, 1)
        except OSError:
            return None
        return None if flag is None else flag != b"\0"


# The session manager's owner state (g_session_lifecycle_state, s_session_states: the
# initialized byte, then the state at +4), read with the screens:
# 1 the pre-game state (the lobby), 2 the game's start, 3 in the
# game, 4 the post-game state (the results), 5 joining. Each change goes
# to <copy>/session.txt and the summary, and the copy's history gets the
# mark "=state N" with the time the state began, for the plans' steps.
SESSION_MANAGER = "g_session_lifecycle_state"
SESSION_STATE = 4                 # s_session_states::state
# whether the copy leads its session, as network_session_manager_is_leader decides
# it: the session (s_session_states::session_a) is live (its state over 2,
# to 8) and its own member is the leader's. A change goes to
# <copy>/session.txt and the summary; while the copy leads, its history has
# the mark "=leads".
SESSION_OBJECT = 0x34             # s_session_states::session_a
SESSION_LIVE = 0x741c             # c_network_game_session::state
SESSION_MEMBER = 0x72d8           # c_network_game_session::local_member_index
SESSION_LEADER = 0x50             # c_network_game_session::leader_index
SESSION_LEADS = "=leads"
# the session's machines, players and game variant (c_network_game_session's
# member_count, player_count and data4db0, the variant's type at +0x44 and its
# team bit at +0x48), and the machine's own controllers (g_player_slots, a
# s_player_slot_view each: the signed-in bit, and the session's user it is).
# Each change goes to <copy>/session.txt and the summary
SESSION_MEMBERS = 0x54
SESSION_PLAYERS = 0x1118
SESSION_TYPE = 0x4db0 + 0x44
SESSION_TEAMS = 0x4db0 + 0x48
SESSION_LIVE_STATES = range(3, 9)
SLOTS = "g_player_slots"
SLOT_SIZE = 0xc70
SLOT_SIGNED_IN = 0x10
# the map the copy has loaded (g_current_game_options, the game's options: its name)
MAP_OPTIONS = "g_current_game_options"
MAP_NAME = 0x24                   # its name
SESSION_NAMES = {0: "none", 1: "pre-game (the lobby)", 2: "the game's start", 3: "in the game",
                 4: "post-game (the results)", 5: "joining", 6: "matchmaking"}
SESSION_MARK = "=state %d"
SESSION_IN_GAME = 3
SESSION_POST_GAME = 4
SESSION_PRE_GAME = 1


class Session:
    def __init__(self, image):
        self.address = self.slots = self.options = None
        for address, kind, name in image_symbols(image)[0]:
            plain = Names.plain(name)
            if kind in "bBdD" and plain == SESSION_MANAGER:
                self.address = address
            elif kind in "bBdD" and plain == SLOTS:
                self.slots = address
            elif kind in "bBdD" and plain == MAP_OPTIONS:
                self.options = address

    def house(self, copy):
        """{"members", "players", "type", "teams": the session's, or None
        each while there is none; "local": whether each of the machine's
        four controllers is signed in and a player of the session}, or None
        when the copy cannot be read."""
        where = copy.memory()
        if self.address is None or self.slots is None or where is None:
            return None
        pid, moved = where
        out = {"members": None, "players": None, "type": None, "teams": None, "local": [False] * 4}
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                def word(address):
                    mem.seek(address)
                    data = mem.read(4)
                    return struct.unpack("<i", data)[0] if len(data) == 4 else 0
                base = self.address + moved
                session = word(base + SESSION_OBJECT) & 0xffffffff if word(base) & 0xff else 0
                if session >= 0x10000 and word(session + SESSION_LIVE) in SESSION_LIVE_STATES:
                    out.update(members=word(session + SESSION_MEMBERS), players=word(session + SESSION_PLAYERS),
                               type=word(session + SESSION_TYPE), teams=word(session + SESSION_TEAMS) & 1)
                for i in range(4):
                    slot = self.slots + moved + i * SLOT_SIZE
                    out["local"][i] = bool(word(slot) & SLOT_SIGNED_IN) and word(slot + 4) != -1
        except (OSError, ValueError, OverflowError, struct.error):
            return None
        return out

    def look_house(self, copy, t):
        """Notes the session's machines, players and game type, and the map
        loaded, each time one of them changed."""
        house = self.house(copy)
        if house is None:
            return
        text = "no session" if house["members"] is None else \
            "%d machine%s, %d player%s, game type %d%s" % (
                house["members"], "" if house["members"] == 1 else "s", house["players"],
                "" if house["players"] == 1 else "s", house["type"], " with teams" if house["teams"] else "")
        text += "; this machine's own players: %d" % sum(house["local"])
        if self.options is not None:
            pid, moved = copy.memory()
            try:
                with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                    mem.seek(self.options + moved)
                    at, = struct.unpack("<I", mem.read(4))
                    if at >= 0x10000:
                        mem.seek(at + MAP_NAME)
                        name = mem.read(0x100).split(b"\0")[0].decode("latin-1")
                        if name:
                            text += "; the map loaded: %s" % name.replace("/", "\\").split("\\")[-1]
            except (OSError, struct.error, ValueError, OverflowError):
                pass
        if copy.house_log and copy.house_log[-1][1] == text:
            return
        copy.house_log.append((t, text))
        with open(os.path.join(copy.folder, "session.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, text))

    def look(self, copy, t, history):
        where = copy.memory()
        if self.address is None or where is None:
            return
        pid, moved = where
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.address + moved)
                data = mem.read(SESSION_OBJECT + 4)
                leads = self.leads(mem, data)
        except (OSError, ValueError, OverflowError):
            return
        if len(data) != SESSION_OBJECT + 4:
            return
        seen = history.setdefault(copy.name, {})
        if leads != bool(copy.lead_log and copy.lead_log[-1][1]):
            copy.lead_log.append((t, leads))
            with open(os.path.join(copy.folder, "session.txt"), "a") as f:
                f.write("%8.1f %s\n" % (t, "leads the session" if leads else "does not lead the session"))
        if not leads:
            seen.pop(SESSION_LEADS, None)
        elif SESSION_LEADS not in seen:
            seen[SESSION_LEADS] = t
        state = struct.unpack_from("<i", data, SESSION_STATE)[0] if data[0] else None
        if copy.state_log and copy.state_log[-1][1] == state:
            return
        if state is None and not copy.state_log:
            return
        copy.state_log.append((t, state))
        for name in [n for n in seen if n.startswith("=state ")]:
            del seen[name]
        if state is not None:
            seen[SESSION_MARK % state] = t
        with open(os.path.join(copy.folder, "session.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, Session.describe(state)))

    @staticmethod
    def leads(mem, data):
        """network_session_manager_is_leader's answer from the session manager's bytes DATA."""
        if len(data) != SESSION_OBJECT + 4 or not data[0]:
            return False
        session, = struct.unpack_from("<I", data, SESSION_OBJECT)
        if session < 0x10000:
            return False
        values = []
        for offset in (SESSION_LIVE, SESSION_MEMBER, SESSION_LEADER):
            mem.seek(session + offset)
            word = mem.read(4)
            if len(word) != 4:
                return False
            values.append(struct.unpack("<i", word)[0])
        return 2 < values[0] <= 8 and values[1] == values[2]

    @staticmethod
    def describe(state):
        return "no session manager" if state is None else "%d %s" % (state, SESSION_NAMES.get(state, ""))


# The results the post-game statistics screen shows, as the
# game keeps them for it (postgame_statistics_build_rows fills them from the game's
# results): the number of players (g_postgame_player_count), the game's type (g_postgame_statistics_game_type)
# and a row for each player (g_postgame_players, s_postgame_player, 0x114 bytes):
# the name at +0 (32 wide characters), the score's text at +0x40 (16), the
# standing at +0x70 and the place's text at +0xe0 (16). Read while a copy
# shows the results screen; each change goes to <copy>/results.txt and the
# summary.
RESULTS_COUNT = "g_postgame_player_count"
RESULTS_TYPE = "g_postgame_statistics_game_type"
RESULTS_ROWS = "g_postgame_players"
RESULTS_ROW_SIZE = 0x114
RESULTS_ROW_NAME = 0
RESULTS_ROW_SCORE = 0x40
RESULTS_ROW_STANDING = 0x70
RESULTS_ROW_PLACE = 0xe0


class Results:
    def __init__(self, image):
        self.where = {}
        for address, kind, name in image_symbols(image)[0]:
            plain = Names.plain(name)
            if kind in "bBdD" and plain in (RESULTS_COUNT, RESULTS_TYPE, RESULTS_ROWS):
                self.where.setdefault(plain, address)

    def look(self, copy, t, shown):
        where = copy.memory()
        if RESULTS_SCREEN not in shown:
            copy.results_shown = False
            return
        if len(self.where) != 3 or where is None:
            return
        pid, moved = where
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.where[RESULTS_COUNT] + moved)
                count, = struct.unpack("<i", mem.read(4))
                mem.seek(self.where[RESULTS_TYPE] + moved)
                kind, = struct.unpack("<i", mem.read(4))
                rows = []
                for k in range(max(0, min(count, 16))):
                    mem.seek(self.where[RESULTS_ROWS] + moved + k * RESULTS_ROW_SIZE)
                    raw = mem.read(RESULTS_ROW_SIZE)
                    if len(raw) != RESULTS_ROW_SIZE:
                        return

                    def text(offset, length):
                        return raw[offset:offset + 2 * length].decode("utf-16-le", "replace").split("\0")[0]
                    rows.append("%s (score %s, place %s, standing %d)" % (
                        text(RESULTS_ROW_NAME, 32), text(RESULTS_ROW_SCORE, 16) or "-",
                        text(RESULTS_ROW_PLACE, 16) or "-", struct.unpack_from("<h", raw, RESULTS_ROW_STANDING)[0]))
        except (OSError, ValueError, OverflowError, struct.error):
            return
        line = "%d player%s, game type %d: %s" % (count, "" if count == 1 else "s", kind, "; ".join(rows) or "no row")
        if copy.results_shown and copy.results_log and copy.results_log[-1][1] == line:
            return
        copy.results_shown = True         # each time the screen comes up, and each change while it is shown
        copy.results_log.append((t, line))
        with open(os.path.join(copy.folder, "results.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, line))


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
#       each time the number of games found changes (network_squad_browser_rebuild_items), and
#       a slow copy's search drops a found game for an update now and then
#       (system_link_search_update: an entry with no reply for 2 s goes). When the
#       copy then reports a key made (XNetCreateKey in the trace: a game of
#       its own), B goes back to the browser and the join is made again, at
#       most JOIN_TRIES times. When the join fails (the main menu comes back
#       with a message), A answers the message and the plan makes its main
#       menu choice and the steps after it again, then joins again; the
#       plan stops at the JOIN_FAILURES-th failed join (--join-failures; 1
#       leaves the first failed join as it is, so the failure
#       shows).
#   ("stay", SECONDS): wait
#   ("after", "*", MARK, SECONDS): the same for every other copy whose plan
#       has a join step (a host with several clients)
#   ("in-game", SECONDS): the copy has been in the game for SECONDS (None:
#       --game-seconds): its session's owner state 3 (Session) and no
#       screen shown
#   ("end-game",): the session's leader ends the game for everyone from the
#       multiplayer pause screen (Planner.end_game_step): a tap
#       of START, the pause list read from the copy's memory (PauseList)
#       and the focus moved onto its end game item a checked tap at a
#       time, A, then the choice dialog read the same way (ChoiceDialog):
#       it must be dialog 0xaf, the end of the game's question, and A goes
#       only with the focus on its first choice (whose callback is
#       session_party_request_game_end). No press is made in a game on a list that could
#       not be read: the pause list's first item quits the game.
#   ("quit-game",): the copy quits the running game from its pause list
#       (--quit COPY): the end-game step's way with the list's
#       first item, quit, and the dialog mp_pause_game_list_choose_quit
#       asks with (one of DIALOG_QUIT), whose first choice is
#       mp_pause_game_quit_confirmed. The step ends when the copy's
#       session is no longer in the game; the copy's history gets the
#       mark "=left".
#   ("results", SECONDS): the post-game statistics screen
#       (c_postgame_statistics_screen) shown for SECONDS, then a tap of B:
#       for the session's leader that is the way back to the lobby
#       (handle_back: session_party_return_to_lobby); the step ends with the lobby shown
#       and the session's owner state 1
#   ("end-if-leader",): the end-game step on a copy that may or may not
#       lead the session (a copy that stays when the host quits a running
#       game: with two or more left the game goes on and one
#       of them leads). START and the pause list read as there; with the
#       end game item in the list the copy leads and ends the game; with
#       none, B closes the pause screen and the step ends. When the game
#       has ended meanwhile (the post-game state), the step has nothing
#       to do.
#   ("results-any", SECONDS): the same on a machine that may or may not
#       lead the session (the copies that stay when the host quits a
#       running game): B after SECONDS; the lobby follows for
#       the session's leader; any other machine is asked whether to leave
#       (dialog 0x98), which the step reads and answers with B, the
#       dialog's second choice, and then waits for the leader's way back
#   ("fight",): once in the map, the copy's player walks to the others and
#       fights them (menu_fight.py's Fighter) until the game ends by its own
#       rules; the step ends with the results shown and the session's owner
#       state 4 (--fight, Planner.fight_step)
#   ("start-if-leader", SECONDS): in the lobby a game came back to, on a
#       copy that may or may not lead the session (one that stayed when the
#       host quit): the copy whose memory says it leads taps A on the
#       lobby's first item SECONDS after the lobby came back, any other
#       waits; the step ends on each with the session in the next game
#       (Planner.start_if_leader_step)
#   ("wait", SCREEN, STATE): until the copy shows SCREEN with its session's
#       owner state STATE (a client's view of the game's end)
#   ("pause-look", SECONDS): after SECONDS more in the game, a tap of
#       START, the pause list read from the copy's memory and noted, then
#       a tap of B, which closes the pause screen
#       (c_mp_pause_game_list_item::handle_event); nothing is chosen (--pause-look:
#       what a joining copy's pause list holds)
#   ("leave-results", SECONDS): a joining copy leaves from the results
#       (--leave COPY): the results shown for SECONDS, a tap of
#       B, which for a machine that does not lead asks with choice dialog
#       0x98; the dialog read from the copy's memory, the focus moved onto
#       its first choice, A; the step ends when the copy's session has
#       left the post-game state and the results are gone. The copy's
#       history gets the mark "=left", and a host's wait for every client
#       ("after" with "*") no longer counts it.
#   ("review", SECONDS): in the lobby after a game, the white button: the
#       last game's results again (c_session_lobby_screen::handle_event, button 5:
#       postgame_lobby_show_last_game_results, while the results have players), the screen read
#       to be that review (ResultsScreen), shown for SECONDS, then B, which
#       there only closes it; the step ends with the lobby alone again
#       (--review)
#   ("make-guests",): on the sign-in screen, --make-guests more gamepads sign
#       in, one after another, each with a new profile: A, the list's "create
#       new profile", START on the name screen, and B on the new profile's edit
#       menu (Planner.guests_step)
#   ("guests",): in the lobby, --guests more gamepads press START, one after
#       another; each takes the item in focus of the list of profiles that
#       opens for it, and the next one's turn comes when the copy's memory has
#       its player in the session (Session.house). A list with no profile in it,
#       which should not come since "Default" is always there, is noted and
#       closed with B, and that guest stays out. The step ends with the mark
#       "=guests" in the copy's history, which a host waits for
#   ("lobby", MAP, TYPE): the leader's lobby: right and A open the squad
#       settings; A on the first item, MAP taps down the list of maps, and A;
#       then A again, one down and A, TYPE taps down the list of game types, A,
#       and A on the type's first variant; left goes back to the start item.
#       It is written out as presses and moves (lobby_steps)
#   ("accounts", WANT, BUTTON, HOLD): the list of accounts
#       (c_gamertag_select_screen): "Don't sign in" (WANT None)
#       or the machine's WANTth account, the focus moved onto it a checked
#       tap at a time (AccountList), then BUTTON as a press (Planner.accounts_step)
#   ("profile",): the title's list of profiles (c_profile_mode_screen), on a
#       new drive or on one a run kept. The game puts "create
#       new profile" first and the drive's saved profiles after it, with
#       its own cached "Default" profile among them (profile_list_rebuild,
#       saved_game_list_by_type's sorted list), and the focus on the profile the
#       global preferences name as the gamepad's last (profile_list_focus_preferred; on
#       the first item when there is none). The step reads the
#       list from the copy's memory (ProfileList) and moves the focus onto
#       the item it wants first (--profile-name, --profile new and kept),
#       a dpad tap at a time, each checked in memory. The step presses A
#       on the item in focus and reads what follows: the name screen
#       (c_virtual_keyboard_screen) for a new profile, where START takes
#       the name the game offers, or no name screen and the list gone for
#       a saved profile, which the game loads and signs in as it is
#       (profile_list_on_selection). Either way the plan goes on with the screen
#       after it. With --profile new a saved profile taken stops the plan
#       (PROFILE_WANT). With --profile kept and the name screen (the
#       preferences name no profile of the drive, so the focus was on the
#       first item), the step presses B, which goes back to the title with
#       no name taken, START, and then one move down and A: the first
#       saved profile is the item under "create new profile". It does so
#       once, and only when the drive had a saved profile at the start;
#       otherwise the plan stops at the name screen.
SETTLE = 8.0
CHANGE_WAIT = 30.0
PRESSES = 8
MOVE_WAIT = 6.0
MENU_SETTLE = 20.0
MENU_MOVE_WAIT = 6.0
JOIN_TRIES = 5
JOIN_FAILURES = 5                 # --join-failures
PRESS_TAPS = False                # --taps: every press a tap (a hold can fall between two slow frames)
PROFILE_WANT = "any"              # --profile: any, kept (a saved profile) or new (the name screen)
END_WAIT = 12.0                   # the end-game step: seconds before START is tapped again
END_SETTLE = 3.0                  # and the seconds a pause screen or dialog is shown before its list is read
GAME_SECONDS = 60                 # --game-seconds: the "in-game" step's seconds before the pause screen
RESULTS_SECONDS = 20              # the "results" step: the seconds the results are shown before B
QUIT_SECONDS = 20                 # --quit: the seconds in the map before the copy quits from its pause list
QUIT_AFTER = 25                   # when the host quits: the seconds after it before a staying copy opens its pause list
LEADER_SECONDS = 15               # "start-if-leader": the seconds the lobby is back before its leader starts the next game
QUIT_STAGGER = 8                  # and the seconds between the staying copies, there and at their B on the results
PROFILE_LIST = "c_profile_mode_screen"
PROFILE_NAME = "c_virtual_keyboard_screen"
PROFILE_DIALOGS = ("c_dialog_choice_screen", "c_dialog_ok_screen")
PROFILE_TASK = "c_online_task_screen"    # the sign-in's wait (online_task_screen_open), after A on a profile that remembers an account
PROFILE_TITLE = "c_press_start_screen"
PROFILE_ACCOUNTS = "c_gamertag_select_screen"   # the list of accounts (online_open_account_picker), "Don't sign in" first
# the profile step's button when nothing changed after a press, by its phase
PROFILE_AGAIN = {"chosen": "a-button", "named": "start-button", "cancel": "b-button", "title": "start-button",
                 "signin-cancel": "a-button", "retitle": "start-button"}
MENU_RESULTS = (("c_campaign_options_dialog", 0), ("c_gamertag_select_screen", 1), ("c_4way_signin_screen", None),
                ("c_settings_screen", 4))
TO_MAIN_MENU = [
    ("press", "c_press_start_screen", "start-button", 3),
    ("profile",),                                                # the list of profiles: a saved one, or a new one and its name
    ("accounts", None, "a-button", 2),                           # the list of accounts: "Don't sign in"
]
TO_SYSTEM_LINK = TO_MAIN_MENU + [
    ("menu", 3),                                                 # system link
    ("press", "c_4way_signin_screen", "a-button", 2),            # sign in / go on
    ("expect", "c_network_squad_browser_screen", 2),
]
# the Xbox Live item with the first of the port's accounts (PORT_ONLINE_ACCOUNTS, listed after "Don't Sign In"): the sign-in task
TO_SIGN_IN = TO_MAIN_MENU + [
    ("menu", 1),                                                 # Xbox Live
    ("accounts", 1, "a-button", 2),                              # the list of accounts: the first account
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
    # the title's list of profiles and the main menu after it, then the run
    # ends (drives with several profiles, made one run at a time)
    "main-menu": TO_MAIN_MENU + [
        ("stay", 5),
    ],
    # the title's list of profiles alone, and whatever the game opens after
    # it for 60 s (a profile that remembers an account, with the
    # console's automatic sign-in on, goes to the sign-in at once)
    "title-profile": [
        ("press", "c_press_start_screen", "start-button", 3),
        ("profile",),
        ("stay", 60),
    ],
    # the sign-in and what the game makes of its end (with the
    # presence cache whole: the network problems dialog)
    "xbox-live-sign-in": TO_SIGN_IN + [
        ("stay", 90),
    ],
    # the sign-in, then the game's failure dialog ("network problems": the
    # troubleshooter or cancel) answered with its second item,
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
    # a sign-in that ends connected (only with answers that no
    # service gives here), then A on the profile screen that
    # follows it ("press A to continue")
    "xbox-live-sign-in-continue": TO_SIGN_IN + [
        ("press", "c_4way_signin_screen", "a-button", 2),            # go on with the signed-in profile
        ("stay", 120),
    ],
}


# A system link game from the menus to its end: the host
# starts the game from the lobby, ends it from the pause screen after
# --game-seconds in the map, and takes the session back to the lobby from
# the results; a client joins and watches the same. Each plan is a head,
# a block made once for each game (--games) and a tail.
HOST_GAME = [
    ("after", "*", "=state 1", 10),                              # every client in the lobby (the pre-game state)
    ("move", "c_session_lobby_screen", "a-button", 2),           # the lobby's first item: start the game
    ("in-game", None),                                           # in the map for --game-seconds
    ("end-game",),                                               # START, the pause list's end game item, the dialog's first choice
    ("results", RESULTS_SECONDS),                                # the results, then B: the lobby again
]
CLIENT_GAME = [
    ("in-game", 0),                                              # in the map
    ("wait", RESULTS_SCREEN, SESSION_POST_GAME),                 # the results, when the host has ended the game
    ("wait", LOBBY_SCREEN, SESSION_PRE_GAME),                    # the lobby again, when the host has gone back
]
GAME_PLANS = {
    "system-link-host-game-end": (TO_SYSTEM_LINK + [
        ("press", "c_network_squad_browser_screen", "a-button", 2),   # the first item: create a game
        ("after", "*", "=joined", 30),                               # every client's join, then 30 s
    ], HOST_GAME, [("stay", 20)]),
    "system-link-join-game-end": (TO_SYSTEM_LINK + [
        ("after", "host", "c_session_lobby_screen", 20),
        ("join", "c_network_squad_browser_screen"),                  # the host's game
    ], CLIENT_GAME, [("stay", 20)]),
}
for _name, (_head, _block, _tail) in GAME_PLANS.items():
    PLANS[_name] = _head + _block + _tail


SQUAD_SCREEN = "c_squad_settings_screen"          # the lobby's settings: the map, the game type, the options
MAPS_SCREEN = "c_custom_game_maps_screen"         # the lobby's list of maps
TYPES_SCREEN = "c_variant_game_engine_type_screen"  # and of game types
VARIANTS_SCREEN = "c_custom_game_profile_screen"  # and of a type's variants
SIGN_IN_SCREEN = "c_4way_signin_screen"
EDIT_SCREEN = "c_profile_edit_menu_screen"        # a new profile's edit menu, which opens after its name
GUESTS_MARK = "=guests"
GUEST_WAIT = 60.0                                 # a guest's list or its player's coming, at most, after its press


def lobby_steps(map_moves, type_moves):
    """The leader's presses in the lobby for another map (MAP_MOVES items
    down its list) and another game type (TYPE_MOVES items down): none for
    a list with 0 moves. A map or a variant picked closes every screen back
    to the lobby, with the focus on its second item."""
    steps = []
    if map_moves:
        steps += [("press", LOBBY_SCREEN, "a-button", None), ("press", SQUAD_SCREEN, "a-button", None)] + \
            [("move", MAPS_SCREEN, "dpad-down", None)] * map_moves + [("press", MAPS_SCREEN, "a-button", None)]
    if type_moves:
        steps += [("press", LOBBY_SCREEN, "a-button", None), ("move", SQUAD_SCREEN, "dpad-down", None),
                  ("press", SQUAD_SCREEN, "a-button", None)] + \
            [("move", TYPES_SCREEN, "dpad-down", None)] * type_moves + \
            [("press", TYPES_SCREEN, "a-button", None), ("press", VARIANTS_SCREEN, "a-button", None)]
    if not steps:
        return []
    return [("move", LOBBY_SCREEN, "dpad-right", None)] + steps + [("move", LOBBY_SCREEN, "dpad-left", None)]


class Guests(threading.Thread):
    """The guests' play in a map: while their copy is in the game and
    nobody there is ending it, each guest's gamepad gets a steer line
    (menu_pad.c) about once a second: it runs, turns, and in turn jumps,
    shoots, throws a grenade and strikes, each guest at other times. X stays
    up: a dead player's would ask the game to boot the machine that killed
    it. What the players do is not aimed at anything; it is there so that
    the session carries every player's moves."""

    ACTS = ((), ("right-trigger",), ("a-button",), ("right-trigger",), ("left-trigger",), (), ("b-button",),
            ("a-button", "right-trigger"))

    def __init__(self, copy, playing, seed):
        super().__init__(daemon=True)
        self.copy, self.playing, self.seed = copy, playing, seed
        self.lines = 0

    def run(self):
        import random
        chance = random.Random(self.seed)
        turn = 0
        while self.copy.proc.poll() is None:
            if not self.playing():
                time.sleep(0.25)
                continue
            text = ""
            for k in range(self.copy.guests):
                act = self.ACTS[(turn + 3 * k) % len(self.ACTS)]
                text += "pad %d steer 45%s left %.2f %.2f right %.2f 0\n" % (
                    k + 2, "".join(" " + b for b in act), chance.uniform(-0.4, 0.4), chance.choice((1.0, 1.0, 1.0, -0.6)),
                    chance.uniform(-0.5, 0.5))
            with open(self.copy.planner.pad_file, "a") as f:
                f.write(text)
            self.lines += self.copy.guests
            turn += 1
            time.sleep(chance.uniform(0.7, 1.2))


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
        self.stopped = None        # the step a plan stopped at before its end (halt), from 1
        self.profile = None        # a "profile" step under way: its phase, the screens and the time at its press, the presses
        self.profile_moved = False  # --profile kept: the step went back to the title and moved down the list once
        self.profile_taken = None  # what the step found: "kept" (a saved profile) or "new" (the name screen), and when
        self.read_list = None      # () -> the list of profiles as the copy's memory holds it (ProfileList.read), or None
        self.profile_name = None   # --profile-name: the saved profile to take, by its name
        self.list_views = []       # (time, ProfileList.describe) each time the step read the list and acted
        self.profile_moves = 0     # dpad taps the step made in the list
        self.moving_from = None    # the focus before the last of them: (its position, the profile of the item there)
        self.moving_button = None  # and its button
        self.profile_item = None   # the item A was pressed on, as the list read then
        self.profile_signed_in = False  # the game signed the profile taken in at once (the online task screen after A)
        self.profile_auto_dialog = None  # when the automatic sign-in's dialog was answered with Cancel
        self.profile_retaken = False    # and the step took the profile again from the title's list
        self.read_accounts = None  # () -> the list of accounts as the copy's memory holds it (AccountList.read)
        self.accounts = None       # an "accounts" step's move under way: [time, taps, focus before, button]
        self.account_moves = 0
        self.account_views = []    # (time, AccountList.describe) each time the step read the list and acted
        self.peers = []            # the other copies whose plans have a join step ("after" with "*")
        self.read_pause = None     # () -> the pause screen's list as the copy's memory holds it (PauseList.read)
        self.read_choice = None    # () -> the choice dialog as the copy's memory holds it (ChoiceDialog.read)
        self.game_since = None     # the "in-game" step: since when the copy has been in the game
        self.ending = None         # an "end-game" step under way: [phase, time, count]
        self.end_dialog = None     # the number of the dialog it last read
        self.end_move = None       # its move under way: [time, taps, focus before, button]
        self.end_moves = 0
        self.end_tries = 0
        self.end_views = []        # (time, what) each time the step read the pause list or the dialog and acted
        self.end_asked = []        # when each game's end was asked (the dialog gone after A on its first choice)
        self.quit_asked = []       # (time, dialog) of a "quit-game" step: the quit's dialog gone after the same
        self.results = None        # a "results" step's B under way: [time, taps]
        self.results_asked = None  # a "results-any" step on a machine that does not lead: [time, taps of B on the dialog]
        self.results_since = None
        self.read_review = None    # () -> whether the results screen shown is the lobby's review (ResultsScreen.read)
        self.look = None           # a "pause-look" step under way: [phase, time, taps]
        self.leaving = None        # a "leave-results" step under way: [phase, time, taps]
        self.leave_move = None     # its move in the dialog under way: [time, taps, focus before, button]
        self.review = None         # a "review" step under way: [phase, time, taps]
        self.starting = None       # a "start-if-leader" step: [time, taps] of the leader's A, False for any other copy
        self.read_house = None     # () -> the session's players and the machine's own, as Session.house reads them
        self.guest = None          # a "guests" or "make-guests" step under way: [the guest, phase, time, presses]
        self.guests_in = []        # (time, guest, how its sign-in ended)

    def halt(self):
        """The plan stops where it is (its note says why): no step after
        this one is made, and the summary names the step."""
        if self.stopped is None:
            self.stopped = self.index + 1
        self.index = len(self.steps)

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
                    self.halt()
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
        if kind == "profile":
            self.profile_step(t, screens, settled)
            return
        if kind == "accounts":
            self.accounts_step(t, screens, settled, step[1], history)
            return
        if kind in ("guests", "make-guests"):
            self.guests_step(t, screens, history, settled, kind == "make-guests")
            return
        if kind == "in-game":
            self.in_game_step(t, screens, history, GAME_SECONDS if step[1] is None else step[1])
            return
        if kind == "end-game":
            self.end_game_step(t, screens)
            return
        if kind == "quit-game":
            self.end_game_step(t, screens, history, True)
            return
        if kind == "end-if-leader":
            self.end_game_step(t, screens, history, False, True)
            return
        if kind == "results":
            self.results_step(t, screens, history, step[1])
            return
        if kind == "results-any":
            self.results_step(t, screens, history, step[1], True)
            return
        if kind == "review":
            self.review_step(t, screens, history, step[1], settled)
            return
        if kind == "pause-look":
            self.pause_look_step(t, screens, history, step[1])
            return
        if kind == "leave-results":
            self.leave_results_step(t, screens, history, step[1])
            return
        if kind == "fight":
            self.fight_step(t, screens, history)
            return
        if kind == "start-if-leader":
            self.start_if_leader_step(t, screens, history, step[1], settled)
            return
        if kind == "wait":
            seen = history.get(self.copy.name, {})
            if step[1] in screens and (step[2] is None or (SESSION_MARK % step[2]) in seen):
                self.note(t, "%s shown since %.1f s%s" % (
                    step[1], seen.get(step[1], t), "" if step[2] is None else
                    ", the session's owner state %d since %.1f s" % (step[2], seen[SESSION_MARK % step[2]])))
                self.index += 1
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
                if self.tries <= 3:
                    self.index = menu_step
                else:
                    self.note(t, "%s not shown after three choices: the plan stops at step %d" % (step[1], self.index + 1))
                    self.halt()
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
            names = [n for n in self.peers if "=left" not in history.get(n, {})] if other == "*" else [other]
            firsts = [history.get(n, {}).get(screen) for n in names]
            if names and all(f is not None and t - f >= seconds for f in firsts):
                self.note(t, "%s %s shown %s for %d s" % (", ".join(names), "has" if len(names) == 1 else "have",
                                                         screen, seconds))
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

    def profile_target(self, view):
        """The position of the item the step wants in the list as read, or
        (None, why not)."""
        items, focus = view["items"], view["focus"]
        # the drive's own profiles: not "create new profile", and not the game's cached "Default"
        # (bit 21 of the file index: saved_game_list_by_type's cached locations)
        saved = [i for i, item in enumerate(items) if item["index"] is not None and not (item["index"] >> 21) & 1]
        if self.profile_name is not None:
            named = [i for i, item in enumerate(items) if item["name"] == self.profile_name]
            if named:
                return named[0], None
            if view["data"] > len(items):
                return None, "more"      # not shown yet: the list holds more than its items show
            return None, "no item of the list is named %r" % self.profile_name
        if PROFILE_WANT == "new":
            new = [i for i, item in enumerate(items) if item["index"] is None]
            return (new[0], None) if new else \
                (None, "the list has no \"create new profile\" (profile_list_rebuild leaves it out while a session "
                       "is not ready)")
        if PROFILE_WANT == "kept":
            if focus in saved:
                return focus, None
            return (saved[0], None) if saved else (None, "the list has no saved profile of the drive")
        return focus, None

    def profile_read(self, t, screens):
        """The list as the copy's memory holds it: the step's next press
        (A on the item it wants, or one dpad tap towards it). False when the
        list cannot be read, so the step presses A on the item in focus."""
        view = self.read_list() if self.read_list else None
        if view is None or not view["items"] or view["focus"] is None:
            if self.read_list and not self.list_views:
                self.note(t, "the list of profiles: not read from the copy's memory%s; A on the item in focus" % (
                    "" if view is None else " (%s)" % ProfileList.describe(view)))
            return False
        text = ProfileList.describe(view)
        if not self.list_views or self.list_views[-1][1] != text:
            self.list_views.append((t, text))
            self.note(t, "the list of profiles (the copy's memory): " + text)
        target, why = self.profile_target(view)
        limit = 2 * max(view["data"], len(view["items"])) + 2
        if target is None and why != "more":
            self.note(t, "the list of profiles: %s: the plan stops at step %d" % (why, self.index + 1))
            self.halt()
            return True
        if target == view["focus"]:
            self.profile_item = dict(view["items"][target])
            self.press(t, "a-button", 2, "step %d, the list of profiles: %s, in focus" % (
                self.index + 1, self.profile_item["name"]))
            self.profile = ["chosen", screens, t, 1]
            return True
        if self.profile_moves >= limit:
            self.note(t, "the list of profiles: %d moves and the focus not on the item wanted: the plan stops at "
                         "step %d" % (self.profile_moves, self.index + 1))
            self.halt()
            return True
        button = "dpad-down" if target is None or target > view["focus"] else "dpad-up"
        with open(self.pad_file, "a") as f:
            f.write("tap %s\n" % button)
        self.note(t, "tap %s (step %d, the list of profiles: from item %d towards %s)" % (
            button, self.index + 1, view["focus"] + 1,
            "item %d" % (target + 1) if target is not None else "an item not shown yet"))
        self.profile_moves += 1
        self.moving_from = (view["focus"], view["items"][view["focus"]]["index"])
        self.moving_button = button
        self.profile = ["moving", screens, t, 1]
        return True

    def profile_step(self, t, screens, settled):
        if self.profile is None:
            if not settled or PROFILE_LIST not in screens:
                return
            if self.profile_read(t, screens):
                return
            if self.profile_name is not None:
                self.note(t, "--profile-name needs the list read from the copy's memory: the plan stops at step %d"
                          % (self.index + 1))
                self.halt()
                return
            self.press(t, "a-button", 2, "step %d, the list of profiles: the item in focus" % (self.index + 1))
            self.profile = ["chosen", screens, t, 1]
            return
        phase, before, at, count = self.profile
        if phase == "moving":
            # a dpad tap in the list: wait until the focus the copy's memory holds has moved, then read again
            view = self.read_list() if PROFILE_LIST in screens else None
            # (or until the item in focus stands for another profile: with more profiles
            # than the list's four items, a move down from the last item scrolls the list, and the
            # focus stays on the last item, which then shows the next profile)
            if view is not None and view["focus"] is not None and \
                    (view["focus"], view["items"][view["focus"]]["index"]) != self.moving_from:
                self.profile = None
                self.profile_step(t, screens, True)
            elif PROFILE_LIST not in screens and screens != before:
                self.note(t, "the list of profiles left during a move: the plan stops at step %d" % (self.index + 1))
                self.halt()
            elif t - at >= MOVE_WAIT:
                if count >= PRESSES:
                    self.note(t, "the focus did not move after %d taps: the plan stops at step %d" % (
                        count, self.index + 1))
                    self.halt()
                    return
                with open(self.pad_file, "a") as f:
                    f.write("tap %s\n" % self.moving_button)
                self.note(t, "the focus did not move: the tap again (step %d)" % (self.index + 1))
                self.profile = ["moving", before, t, count + 1]
            return
        if screens == before or not settled:
            if screens == before and t - at >= CHANGE_WAIT:
                if count >= PRESSES:
                    self.note(t, "no change after %d presses: the plan stops at step %d" % (count, self.index + 1))
                    self.halt()
                    return
                self.press(t, PROFILE_AGAIN[phase], 2, "again, step %d" % (self.index + 1))
                self.profile = [phase, screens, t, count + 1]
            return
        if phase == "chosen":
            if PROFILE_NAME in screens and self.profile_name is not None:
                self.note(t, "the list of profiles: the name screen follows A on the item named %r: the plan stops "
                          "at step %d, no name taken" % (self.profile_name, self.index + 1))
                self.halt()
                return
            if PROFILE_NAME in screens:
                if PROFILE_WANT == "kept":
                    # the focus was on "create new profile": the preferences name no profile of the
                    # drive. B on the name screen goes back to the title, and the first saved profile
                    # is the item under the first (profile_list_rebuild's order), so: B, START, down and A.
                    # Once; with no saved profile on the drive there is nothing to move to.
                    if self.profile_moved or not self.copy.saved_profiles:
                        self.note(t, "the list of profiles: the name screen follows, so the focus was on \"create "
                                  "new profile\" (%s), where --profile kept asked for a saved one: the plan stops "
                                  "at step %d, no name taken" % (
                                      "again, after the move down" if self.profile_moved
                                      else "the drive has no saved profile", self.index + 1))
                        self.halt()
                        return
                    self.note(t, "the list of profiles: the name screen follows, so the focus was on \"create new "
                              "profile\" (the preferences name no profile of the drive)")
                    self.press(t, "b-button", 2, "step %d, the name screen: back to the title, no name taken"
                               % (self.index + 1))
                    self.profile = ["cancel", screens, t, 1]
                    return
                self.note(t, "the list of profiles: the name screen follows: a new profile")
                self.press(t, "start-button", 2, "step %d, the name the game offers: done" % (self.index + 1))
                self.profile = ["named", screens, t, 1]
            elif any(n in screens for n in PROFILE_DIALOGS) and any(
                    PROFILE_TASK in shown for when, shown in self.copy.screen_log if when >= at):
                # the online task screen came between A and the dialog: the game took the
                # profile and signed it in at once with the account it remembers (profile_list_on_selection, the
                # console's automatic sign-in on: online_find_automatic_signin_user), and the dialog is that sign-in's end
                if PROFILE_WANT == "new":
                    self.profile_taken = ("kept", t)
                    self.profile_signed_in = True
                    self.profile = None
                    self.note(t, "the list of profiles: a saved profile signed in at once; --profile new asked for a "
                              "new profile: the plan stops at step %d" % (self.index + 1))
                    self.halt()
                    return
                after = self.steps[self.index + 1] if self.index + 1 < len(self.steps) else None
                if after is not None and after[0] == "accounts" and not self.profile_retaken:
                    # the plan goes on to the main menu, which this sign-in cannot reach
                    # here (no service answers). The game tries its automatic sign-in once a run:
                    # online_find_automatic_signin_user sets g_online_auto_signin_attempted, which nothing clears, and online_can_sign_in_automatically then
                    # answers no. So Cancel on the dialog (its focus starts there), START
                    # on the title, and the same profile again: now the list of accounts follows
                    # (online_open_account_picker), and the plan's next step answers it ("Don't sign in")
                    self.profile_auto_dialog = t
                    self.note(t, "the list of profiles: the list gone, the online task screen, then a dialog: the "
                              "game signed the profile in at once with the account it remembers, and the sign-in "
                              "ended there; the plan goes on to the main menu: Cancel, and the profile again")
                    self.press(t, "a-button", 2, "step %d, the sign-in's dialog: Cancel, where its focus starts"
                               % (self.index + 1))
                    self.profile = ["signin-cancel", screens, t, 1]
                    return
                self.profile_taken = ("kept", t)
                self.profile_signed_in = True
                self.note(t, "the list of profiles: the list gone, the online task screen, then a dialog: a saved "
                          "profile taken and signed in at once with the account it remembers; the dialog is the "
                          "sign-in's end")
                self.profile = None
                self.index += 1
            elif any(n in screens for n in PROFILE_DIALOGS):
                # asked before the list's leaving is read as a profile taken: a dialog is neither outcome
                self.note(t, "the list of profiles: a dialog follows (a saved profile that does not load, or a "
                          "drive with no room for a new one): the plan stops at step %d" % (self.index + 1))
                self.halt()
            elif PROFILE_LIST not in screens:
                self.profile_taken = ("kept", t)
                self.profile_signed_in = any(PROFILE_TASK in shown for when, shown in self.copy.screen_log
                                             if when >= at)
                self.note(t, "the list of profiles: no name screen, the list gone: a saved profile of the drive, "
                          "taken as it is" + (" and signed in at once with the account it remembers (the online "
                                              "task screen came after A)" if self.profile_signed_in else ""))
                self.profile = None
                if PROFILE_WANT == "new":
                    self.note(t, "--profile new asked for a new profile (a drive seeded without u/ has none saved): "
                              "the plan stops at step %d" % (self.index + 1))
                    self.halt()
                    return
                self.index += 1
            else:
                self.profile = ["chosen", screens, at, count]     # the list still there, something else changed
        elif phase == "named":
            if PROFILE_NAME not in screens:
                self.profile_taken = ("new", t)
                self.profile = None
                self.index += 1
            else:
                self.profile = ["named", screens, at, count]
        elif phase == "cancel":
            if PROFILE_NAME in screens:
                self.profile = ["cancel", screens, at, count]
            elif PROFILE_LIST in screens:
                self.profile_down(t, screens)
            else:
                self.press(t, "start-button", 2, "step %d, the title again" % (self.index + 1))
                self.profile = ["title", screens, t, 1]
        elif phase == "title":
            if PROFILE_LIST in screens:
                self.profile_down(t, screens)
            else:
                self.profile = ["title", screens, at, count]
        elif phase == "signin-cancel":
            # Cancel on the automatic sign-in's dialog: the title again, or the list
            if any(n in screens for n in PROFILE_DIALOGS):
                self.profile = ["signin-cancel", screens, at, count]
            elif PROFILE_LIST in screens:
                self.note(t, "after Cancel: the list of profiles again; the profile again")
                self.profile_retaken = True
                self.profile = None
            elif PROFILE_TITLE in screens:
                self.note(t, "after Cancel: the title")
                self.press(t, "start-button", 2, "step %d, the title again" % (self.index + 1))
                self.profile = ["retitle", screens, t, 1]
            else:
                self.note(t, "after Cancel on the sign-in's dialog: %s, neither the title nor the list of profiles: "
                          "the plan stops at step %d" % (", ".join(screens) or "no screen", self.index + 1))
                self.halt()
        elif phase == "retitle":
            if PROFILE_LIST in screens:
                self.note(t, "the list of profiles again; the profile again")
                self.profile_retaken = True
                self.profile = None
            else:
                self.profile = ["retitle", screens, at, count]

    def profile_down(self, t, screens):
        """The list of profiles with the focus on its first item: one move
        down and A as one tap of the two (menu_pad.c: A goes down at the read
        after the move's), onto the first saved profile."""
        with open(self.pad_file, "a") as f:
            f.write("tap dpad-down a-button\n")
        self.note(t, "tap dpad-down a-button (step %d, the list of profiles: the item under the first)"
                  % (self.index + 1))
        self.profile_moved = True
        self.profile = ["chosen", screens, t, 1]

    def accounts_step(self, t, screens, settled, want, history):
        """("accounts", WANT, "a-button", HOLD): the list of
        accounts (c_gamertag_select_screen), read from the copy's memory
        (AccountList); the focus moved onto the item wanted a checked dpad
        tap at a time, then A, and the plan goes on when the screens
        change, as after a press. WANT None is "Don't sign in", a number N
        the machine's Nth account. The list's focus starts on the account
        the profile taken remembers (focus_signed_in_gamertag), so a
        profile that remembers one of the machine's accounts does not start
        on "Don't sign in". When the list cannot be read: A for "Don't
        sign in", a tap of dpad-down and A for the first account, as the
        plans did before. A copy whose link is down (no network, or no ports
        for it) shows the main menu and no list: the plan goes on there."""
        what = "\"Don't sign in\"" if want is None else "account %d" % want
        if self.accounts is not None:
            at, count, before, button = self.accounts
            view = self.read_accounts() if self.read_accounts and PROFILE_ACCOUNTS in screens else None
            if view is not None and view["focus"] is not None and view["focus"] != before:
                self.accounts = None
            elif PROFILE_ACCOUNTS not in screens:
                self.note(t, "the list of accounts left during a move: the plan stops at step %d" % (self.index + 1))
                self.halt()
                return
            elif t - at >= MOVE_WAIT:
                if count >= PRESSES:
                    self.note(t, "the focus did not move after %d taps: the plan stops at step %d" % (
                        count, self.index + 1))
                    self.halt()
                    return
                with open(self.pad_file, "a") as f:
                    f.write("tap %s\n" % button)
                self.note(t, "the focus did not move: the tap again (step %d)" % (self.index + 1))
                self.accounts = [t, count + 1, before, button]
                return
            else:
                return
        since = history.get(self.copy.name, {}).get("c_main_menu_screen")
        if want is None and since is not None and t - since >= MENU_SETTLE and "c_main_menu_screen" in screens and PROFILE_ACCOUNTS not in screens:
            self.note(t, "no list of accounts: the main menu came at once, as it does without a network")
            self.index += 1
            return
        if not settled and not self.account_moves or PROFILE_ACCOUNTS not in screens:
            return
        view = self.read_accounts() if self.read_accounts else None
        if view is None or not view["items"] or view["focus"] is None:
            self.note(t, "the list of accounts: not read from the copy's memory; %s as the plans did before"
                      % ("A" if want is None else "dpad-down and A"))
            if want is None:
                self.press(t, "a-button", 2, "step %d, the list of accounts: \"Don't sign in\", the first item"
                           % (self.index + 1))
            else:
                with open(self.pad_file, "a") as f:
                    f.write("tap dpad-down a-button\n")
                self.note(t, "tap dpad-down a-button (step %d, the list of accounts: the first account)"
                          % (self.index + 1))
            self.pressed = (t, screens, 1)
            return
        text = AccountList.describe(view)
        if not self.account_views or self.account_views[-1][1] != text:
            self.account_views.append((t, text))
            self.note(t, "the list of accounts (the copy's memory): " + text)
        if want is None:
            targets = [i for i, item in enumerate(view["items"]) if item["kind"] == "none"]
        else:
            targets = [i for i, item in enumerate(view["items"]) if item["kind"] == "account"][want - 1:want]
        if not targets:
            self.note(t, "the list of accounts has no %s: the plan stops at step %d" % (what, self.index + 1))
            self.halt()
            return
        target = targets[0]
        if target == view["focus"]:
            self.press(t, "a-button", 2, "step %d, the list of accounts: %s, in focus" % (
                self.index + 1, view["items"][target]["name"]))
            self.pressed = (t, screens, 1)
            self.account_moves = 0
            return
        if self.account_moves >= 2 * len(view["items"]) + 2:
            self.note(t, "the list of accounts: %d moves and the focus not on %s: the plan stops at step %d"
                      % (self.account_moves, what, self.index + 1))
            self.halt()
            return
        button = "dpad-down" if target > view["focus"] else "dpad-up"
        with open(self.pad_file, "a") as f:
            f.write("tap %s\n" % button)
        self.note(t, "tap %s (step %d, the list of accounts: from item %d towards item %d, %s)" % (
            button, self.index + 1, view["focus"] + 1, target + 1, what))
        self.account_moves += 1
        self.accounts = [t, 1, view["focus"], button]

    def tap(self, t, buttons, why, pad=1):
        """A tap (menu_pad.c): each button down for one of the game's reads
        of the gamepad."""
        which = "" if pad == 1 else "pad %d " % pad
        with open(self.pad_file, "a") as f:
            f.write("%stap %s\n" % (which, buttons))
        self.note(t, "%stap %s (%s)" % (which, buttons, why))

    def guests_step(self, t, screens, history, settled, make):
        """("guests",) and ("make-guests",): see the list of steps. A press
        that nothing follows is made again after CHANGE_WAIT, PRESSES times
        at most; then the plan stops."""
        n = self.index + 1
        home = SIGN_IN_SCREEN if make else LOBBY_SCREEN
        count = self.copy.made_guests if make else self.copy.guests
        if self.guest is None:
            if home not in screens or not settled:
                return
            self.guest = [0, "next", t, 0]
        guest, phase, at, presses = self.guest
        pad = guest + 2
        house = self.read_house() if self.read_house else None
        if phase == "next":
            if guest >= count:
                if not make:
                    history.setdefault(self.copy.name, {})[GUESTS_MARK] = t
                    self.note(t, "the guests: %d of %d are in" % (
                        sum(1 for _, _, how in self.guests_in if how == "in"), count))
                self.guest = None
                self.index += 1
                return
            if home not in screens or PROFILE_LIST in screens or not settled:
                return
            with open(self.pad_file, "a") as f:
                f.write("pad %d plug\n" % pad)
            button = "a-button" if make else "start-button"
            self.tap(t, button, "step %d, %s: guest %d" % (n, home, guest + 1), pad)
            self.guest = [guest, "asked", t, 1]
        elif phase == "asked":
            if PROFILE_LIST in screens:
                if t - self.since < END_SETTLE:
                    return
                view = self.read_list() if self.read_list else None
                if view is None:
                    if t - at >= GUEST_WAIT:
                        self.note(t, "guest %d: the list of profiles was not read: the plan stops at step %d"
                                  % (guest + 1, n))
                        self.halt()
                    return
                self.list_views.append((t, "guest %d: %s" % (guest + 1, ProfileList.describe(view)
                                                              if view["items"] else "no profile to take")))
                self.note(t, "guest %d, the list of profiles (the copy's memory): %s" % (
                    guest + 1, ProfileList.describe(view) if view["items"] else "no profile to take"))
                if not view["items"]:
                    self.tap(t, "b-button", "step %d, guest %d: no profile is left for it (the game offers only "
                             "saved ones that nobody has): it stays out" % (n, guest + 1), pad)
                    self.guest = [guest, "closing", t, 1]
                    return
                wanted = [i for i, item in enumerate(view["items"]) if item["index"] is None] if make else []
                if make and wanted and view["focus"] not in (None, wanted[0]):
                    self.tap(t, "dpad-up", "step %d, guest %d: towards \"create new profile\"" % (n, guest + 1), pad)
                    self.since = t
                    return
                self.tap(t, "a-button", "step %d, guest %d: %s" % (
                    n, guest + 1, "the item in focus" if view["focus"] is None
                    else view["items"][view["focus"]]["name"]), pad)
                self.guest = [guest, "taken", t, 1]
            elif t - at >= CHANGE_WAIT:
                if presses >= PRESSES:
                    self.note(t, "guest %d: no list of profiles after %d presses: the plan stops at step %d" % (
                        guest + 1, presses, n))
                    self.guests_in.append((t, guest + 1, "no list of profiles"))
                    self.halt()
                    return
                self.tap(t, "a-button" if make else "start-button", "step %d, guest %d: again" % (n, guest + 1), pad)
                self.guest = [guest, "asked", t, presses + 1]
        elif phase == "taken":
            if make and PROFILE_NAME in screens:
                if t - self.since < END_SETTLE:
                    return
                self.tap(t, "start-button", "step %d, guest %d: the name the game offers" % (n, guest + 1), pad)
                self.guest = [guest, "named", t, 1]
            elif not make and house is not None and house["local"][guest + 1] and PROFILE_LIST not in screens:
                self.note(t, "guest %d is in: %d machine(s) and %d player(s) in the session, %.0f s after its A" % (
                    guest + 1, house["members"] or 0, house["players"] or 0, t - at))
                self.guests_in.append((t, guest + 1, "in"))
                self.guest = [guest + 1, "next", t, 0]
            elif any(d in screens for d in PROFILE_DIALOGS):
                self.note(t, "guest %d: a dialog follows its A: the plan stops at step %d" % (guest + 1, n))
                self.guests_in.append((t, guest + 1, "a dialog"))
                self.halt()
            elif t - at >= GUEST_WAIT:
                self.note(t, "guest %d: not in %d s after its A (%s): the plan stops at step %d" % (
                    guest + 1, GUEST_WAIT, ", ".join(screens), n))
                self.guests_in.append((t, guest + 1, "not in after its profile"))
                self.halt()
        elif phase == "named":
            if EDIT_SCREEN in screens:
                if t - self.since < END_SETTLE:
                    return
                self.tap(t, "b-button", "step %d, guest %d: its new profile's edit menu, closed" % (n, guest + 1), pad)
                self.guest = [guest, "closing", t, 1]
            elif t - at >= CHANGE_WAIT:
                if presses >= PRESSES:
                    self.note(t, "guest %d: no edit menu after its name: the plan stops at step %d" % (guest + 1, n))
                    self.halt()
                    return
                self.tap(t, "start-button", "step %d, guest %d: the name, again" % (n, guest + 1), pad)
                self.guest = [guest, "named", t, presses + 1]
        elif phase == "closing":
            if home in screens and PROFILE_LIST not in screens and EDIT_SCREEN not in screens and settled:
                self.guests_in.append((t, guest + 1, "made" if make else "no profile left"))
                self.guest = [guest + 1, "next", t, 0]
            elif t - at >= CHANGE_WAIT and presses < PRESSES:
                self.tap(t, "b-button", "step %d, guest %d: B again" % (n, guest + 1), pad)
                self.guest = [guest, "closing", t, presses + 1]

    def in_game_step(self, t, screens, history, seconds):
        """("in-game", SECONDS): the copy has been in the game
        for SECONDS: its session's owner state is 3 (the in-game state,
        which Session reads) and it shows no screen (the lobby stays up
        while the map loads). When the results come up first (the game
        ended by its own rules), the step ends there and a host's end-game
        step after it is left out."""
        seen = history.get(self.copy.name, {})
        if self.game_since is not None and RESULTS_SCREEN in screens and (SESSION_MARK % SESSION_POST_GAME) in seen:
            # the game's own end (its score or its time limit) came before SECONDS were over: the
            # host's end-game step, when it is the next one, has nothing left to do
            self.note(t, "the results are shown after %.0f s in the game: the game has ended by itself"
                      % (seen[SESSION_MARK % SESSION_POST_GAME] - self.game_since))
            self.game_since = None
            self.index += 2 if self.steps[self.index + 1:self.index + 2] == [("end-game",)] else 1
            return
        began = seen.get(SESSION_MARK % SESSION_IN_GAME)
        if began is None or screens:
            return
        began = max(began, self.since)
        if self.game_since != began:
            self.game_since = began
            self.note(t, "in the game since %.1f s (the session's owner state %d, no screen shown)"
                      % (began, SESSION_IN_GAME))
        if t - began >= seconds:
            if seconds:
                self.note(t, "in the game for %d s" % seconds)
            self.game_since = None
            self.index += 1

    def fight_step(self, t, screens, history):
        """("fight",): the copy's player walks to the others and
        fights them (menu_fight.py's Fighter, which the runner's own thread
        for the copy moves on each frame) until the game ends by its rules:
        the score to win, or the time limit. The fighter presses nothing
        once the game's own state says the round is over. The step ends
        with the results shown and the session's owner state 4; nobody
        opens a pause screen."""
        seen = history.get(self.copy.name, {})
        fighter = self.copy.fighter
        if RESULTS_SCREEN in screens and (SESSION_MARK % SESSION_POST_GAME) in seen and self.game_since is not None:
            fighter.stop(t)
            game = fighter.games[-1]
            self.note(t, "the results are shown after %.0f s in the game: %s" % (
                seen[SESSION_MARK % SESSION_POST_GAME] - self.game_since, game["ended"] or "its end was not read"))
            self.game_since = None
            self.index += 1
            return
        if (SESSION_MARK % SESSION_IN_GAME) not in seen or screens:
            return
        if self.game_since is None:
            self.game_since = max(seen[SESSION_MARK % SESSION_IN_GAME], self.since)
            self.note(t, "in the game since %.1f s (the session's owner state %d, no screen shown): the fight"
                      % (self.game_since, SESSION_IN_GAME))
            fighter.begin(t)

    def start_if_leader_step(self, t, screens, history, seconds, settled):
        """("start-if-leader", SECONDS): in the lobby a game came
        back to, on a copy that may or may not lead the session (one that
        stayed when the host quit). The copy whose memory says it leads
        (Session: network_session_manager_is_leader's test) taps A on the lobby's first item
        SECONDS after the lobby came back, which starts the next game, as
        the first host's plan does; any other copy waits. The step ends on
        every copy with the session in the game."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        if (SESSION_MARK % SESSION_IN_GAME) in seen:
            self.note(t, "the next game (the session's owner state %d since %.1f s), %s" % (
                SESSION_IN_GAME, seen[SESSION_MARK % SESSION_IN_GAME],
                "started by this copy" if self.starting else "started by the session's leader"))
            self.starting = None
            self.index += 1
            return
        if LOBBY_SCREEN not in screens or RESULTS_SCREEN in screens or DIALOG_SCREEN in screens or not settled or \
                (SESSION_MARK % SESSION_PRE_GAME) not in seen or \
                t - max(seen[SESSION_MARK % SESSION_PRE_GAME], seen.get(LOBBY_SCREEN, t)) < seconds:
            return
        if SESSION_LEADS not in seen:
            if self.starting is None:
                self.note(t, "this copy does not lead the session (its memory): it waits for the leader's start")
                self.starting = False
            return
        if not self.starting:
            self.starting = [t, 1]
            self.note(t, "this copy leads the session since %.1f s (its memory)" % seen[SESSION_LEADS])
            self.tap(t, "a-button", "step %d, on %s: the lobby's first item, start the game" % (n, ", ".join(screens)))
        elif t - self.starting[0] >= CHANGE_WAIT * 2:
            if self.starting[1] >= 3:
                self.note(t, "no game after %d taps of A on the lobby's first item: the plan stops at step %d"
                          % (self.starting[1], n))
                self.halt()
                return
            self.tap(t, "a-button", "step %d: the lobby's first item again" % n)
            self.starting = [t, self.starting[1] + 1]

    def end_game_step(self, t, screens, history=None, quit=False, if_leader=False):
        """("end-game",): the session's leader ends the game for
        everyone, as a player does: START opens the multiplayer pause
        screen (window_manager_handle_multiplayer_event), whose list has
        the end game item for the leader (c_mp_pause_game_list's
        constructor: network_session_manager_is_leader, and the game may end); A on it asks
        with choice dialog 0xaf (mp_pause_game_list_choose_end_game), whose
        first choice calls session_party_request_game_end. The list and the dialog are
        read from the copy's memory (PauseList, ChoiceDialog) and the focus
        is moved a checked tap at a time; A goes only with the focus on the
        item wanted, and only on that dialog. What cannot be read stops
        the plan: the pause list's first item quits the game.

        ("quit-game",), with QUIT: the same way with the list's first
        item, quit (mp_pause_game_list_choose_quit), on any copy. Its
        dialog is one of DIALOG_QUIT, whose first choice is
        mp_pause_game_quit_confirmed. The step then waits until the copy's
        session is no longer in the game and notes what the copy shows.

        ("end-if-leader",), with IF_LEADER: the first way on a copy that
        may or may not lead the session. A pause list with no end game
        item says it does not: B closes the pause screen, and the step
        ends. So does it when the game has ended meanwhile."""
        n = self.index + 1
        item_wanted, item_name = (PAUSE_QUIT, "quit") if quit else (PAUSE_END_GAME, "end game")
        if if_leader and history is not None and (self.ending is None or self.ending[0] == "start"):
            seen = history.get(self.copy.name, {})
            if (SESSION_MARK % SESSION_IN_GAME) not in seen and PAUSE_SCREEN not in screens \
                    and DIALOG_SCREEN not in screens:
                state = [k for k in seen if k.startswith("=state ")]
                self.note(t, "the game has ended (the session's owner state: %s): nothing to end" % (
                    Session.describe(int(state[0].split()[1])) if state else "not read"))
                self.ending = None
                self.index += 1
                return
        if self.ending is None:
            self.ending = ["start", t, 0]
        phase, at, count = self.ending
        if phase == "start":
            if DIALOG_SCREEN in screens:
                self.ending = ["dialog", t, 0]
                self.end_move = None
            elif PAUSE_SCREEN in screens:
                self.note(t, "the pause screen is shown (%s)" % PAUSE_SCREEN)
                self.ending = ["list", t, 0]
                self.end_move = None
            elif RESULTS_SCREEN in screens:
                self.note(t, "the results are shown: the game has ended by itself")
                self.ending = None
                self.index += 1
            elif screens:
                return
            elif count == 0 or t - at >= END_WAIT:
                if count >= PRESSES:
                    self.note(t, "no pause screen after %d taps of START: the plan stops at step %d" % (count, n))
                    self.halt()
                    return
                self.tap(t, "start-button", "step %d: the pause screen%s" % (n, ", again" if count else ""))
                self.ending = ["start", t, count + 1]
            return
        if phase in ("list", "dialog"):
            shown, what = (PAUSE_SCREEN, "the pause list") if phase == "list" else (DIALOG_SCREEN, "the dialog")
            if phase == "list" and DIALOG_SCREEN in screens:
                self.ending = ["dialog", t, 0]
                self.end_move = None
                return
            if shown not in screens:
                if t - at < END_SETTLE:
                    return
                self.end_tries += 1
                if self.end_tries > 3:
                    self.note(t, "%s left before its choice, %d times: the plan stops at step %d"
                              % (what, self.end_tries, n))
                    self.halt()
                    return
                self.note(t, "%s left before its choice: from START again" % what)
                self.ending = ["start", t, 0]
                self.end_move = None
                return
            if self.end_move is None and t - self.since < END_SETTLE:
                return
            read = self.read_pause if phase == "list" else self.read_choice
            view = read() if read else None
            if view is None or not view["items"] or view["focus"] is None:
                if t - at >= CHANGE_WAIT:
                    self.note(t, "%s was not read from the copy's memory in %d s: the plan stops at step %d "
                              "(no press is made in a game on a list not read)" % (what, CHANGE_WAIT, n))
                    self.halt()
                return
            text = (PauseList if phase == "list" else ChoiceDialog).describe(view)
            if not self.end_views or self.end_views[-1][1] != text:
                self.end_views.append((t, text))
                self.note(t, "%s (the copy's memory): %s" % (what, text))
            if self.end_move is not None:
                moved_at, taps, before, button = self.end_move
                if (view["focus"], view["items"][view["focus"]].get("item")) != before:
                    self.end_move = None            # another place, or, of a list that scrolled, another item there
                elif t - moved_at >= MOVE_WAIT:
                    if taps >= PRESSES:
                        self.note(t, "the focus did not move after %d taps: the plan stops at step %d" % (taps, n))
                        self.halt()
                        return
                    self.tap(t, button, "step %d, %s: the focus did not move, again" % (n, what))
                    self.end_move = [t, taps + 1, before, button]
                    return
                else:
                    return
            if phase == "list":
                targets = [i for i, item in enumerate(view["items"]) if item["item"] == item_wanted]
                wanted = item_name
                if not targets and view["data"] > len(view["items"]):
                    targets = [len(view["items"])]          # more items than the list shows: down, to scroll
                if not targets and if_leader:
                    self.note(t, "the pause list has no end game item: this copy does not lead the session")
                    self.tap(t, "b-button", "step %d, the pause list: B closes it, nothing chosen" % n)
                    self.ending = ["closing", t, 1]
                    return
                if not targets:
                    self.note(t, "the pause list has no %s item%s: the plan stops at step %d" % (
                        item_name, "" if quit else " (the copy does not lead the session, or the game may not end)", n))
                    self.halt()
                    return
            else:
                if quit and view["number"] not in DIALOG_QUIT:
                    self.note(t, "the dialog is 0x%x, not one of the quit's questions: the plan stops at step %d"
                              % (view["number"], n))
                    self.halt()
                    return
                if not quit and view["number"] != DIALOG_END_GAME:
                    self.note(t, "the dialog is 0x%x, not the end of the game's (0x%x): the plan stops at step %d"
                              % (view["number"], DIALOG_END_GAME, n))
                    self.halt()
                    return
                targets = [i for i, item in enumerate(view["items"]) if item["choice"] == 0]
                wanted = "the first choice (%s)" % ("quit the game" if quit else "end the game")
                self.end_dialog = view["number"]
                if not targets:
                    self.note(t, "the dialog has no first choice: the plan stops at step %d" % n)
                    self.halt()
                    return
            target = targets[0]
            if target == view["focus"]:
                self.tap(t, "a-button", "step %d, %s: %s, in focus" % (n, what, wanted))
                self.ending = ["chosen" if phase == "list" else "confirmed", t, 1]
                self.end_moves = 0
                return
            if self.end_moves >= 2 * len(view["items"]) + 6:
                self.note(t, "%s: %d moves and the focus not on %s: the plan stops at step %d"
                          % (what, self.end_moves, wanted, n))
                self.halt()
                return
            button = "dpad-down" if target > view["focus"] else "dpad-up"
            self.tap(t, button, "step %d, %s: from item %d towards item %d, %s" % (
                n, what, view["focus"] + 1, target + 1, wanted))
            self.end_moves += 1
            self.end_move = [t, 1, (view["focus"], view["items"][view["focus"]].get("item")), button]
            return
        if phase == "chosen":
            if DIALOG_SCREEN in screens:
                self.ending = ["dialog", t, 0]
                self.end_move = None
            elif t - at >= CHANGE_WAIT / 2:
                self.end_tries += 1
                if self.end_tries > 3:
                    self.note(t, "no dialog after A on the %s item, %d times: the plan stops at step %d"
                              % (item_name, self.end_tries, n))
                    self.halt()
                    return
                self.note(t, "no dialog after A on the %s item: again" % item_name)
                self.ending = ["list" if PAUSE_SCREEN in screens else "start", t, 0]
            return
        if phase == "confirmed":
            if DIALOG_SCREEN not in screens and quit:
                self.quit_asked.append((t, self.end_dialog))
                self.note(t, "the dialog is gone: the quit is confirmed (mp_pause_game_quit_confirmed)")
                self.ending = ["gone", t, 0]
                self.end_tries = 0
            elif DIALOG_SCREEN not in screens:
                self.end_asked.append(t)
                self.note(t, "the dialog is gone: the game's end is asked (session_party_request_game_end)")
                self.ending = None
                self.end_tries = 0
                self.index += 1
            elif t - at >= CHANGE_WAIT / 2:
                self.end_tries += 1
                if self.end_tries > 3:
                    self.note(t, "the dialog stays after A on its first choice, %d times: the plan stops at step %d"
                              % (self.end_tries, n))
                    self.halt()
                    return
                self.ending = ["dialog", t, 0]
            return
        if phase == "closing":
            if PAUSE_SCREEN not in screens:
                self.ending = None
                self.end_move = None
                self.index += 1
            elif t - at >= CHANGE_WAIT / 2:
                if count >= 3:
                    self.note(t, "the pause screen stays after %d taps of B: the plan stops at step %d" % (count, n))
                    self.halt()
                    return
                self.tap(t, "b-button", "step %d, the pause list: B again" % n)
                self.ending = ["closing", t, count + 1]
            return
        if phase == "gone":
            # after the quit: the copy's session out of the in-game state, and a screen shown
            seen = history.get(self.copy.name, {}) if history is not None else {}
            state = [k for k in seen if k.startswith("=state ")]
            now = int(state[0].split()[1]) if state else None
            if (now is not None and now != SESSION_IN_GAME and screens and PAUSE_SCREEN not in screens) \
                    or t - at >= CHANGE_WAIT * 2:
                self.note(t, "%s: the session's owner state is %s; screens: %s" % (
                    "after the quit" if now != SESSION_IN_GAME else "still in the game %d s after the quit"
                    % (CHANGE_WAIT * 2), Session.describe(now) if now is not None else "not read",
                    ", ".join(screens) or "none"))
                seen["=left"] = t
                self.ending = None
                self.index += 1

    def results_step(self, t, screens, history, seconds, any_machine=False):
        """("results", SECONDS): the post-game statistics screen
        (c_postgame_statistics_screen) shown for SECONDS, then a tap of B.
        For the session's leader B there is the way back to the lobby
        (handle_back: network_session_manager_is_leader, then session_party_return_to_lobby); for any other
        machine it asks whether to leave the game, so only a host's plan
        has this step. The step ends with the lobby shown again and the
        session's owner state 1.

        ("results-any", SECONDS), with ANY_MACHINE: the same on a machine
        that may or may not lead the session (a copy that stays when the
        host quits a running game). When the dialog that asks whether to
        leave follows the B, the machine does not lead: the dialog is read
        from the copy's memory, which must be dialog 0x98, and answered
        with B, its second choice; the step then waits for the leader's
        way back to the lobby and taps nothing more."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        lobby = RESULTS_SCREEN not in screens and LOBBY_SCREEN in screens and (SESSION_MARK % SESSION_PRE_GAME) in seen
        if self.results is None:
            if any_machine and lobby:
                self.note(t, "the lobby again before this copy's B (%s, the session's owner state %d since %.1f s): "
                          "the session's leader went back" % (LOBBY_SCREEN, SESSION_PRE_GAME,
                                                              seen[SESSION_MARK % SESSION_PRE_GAME]))
                self.results_since = None
                self.index += 1
                return
            first = seen.get(RESULTS_SCREEN)
            if first is None:
                return
            if self.results_since != first:
                self.results_since = first
                self.note(t, "the results screen (%s) since %.1f s" % (RESULTS_SCREEN, first))
            if t - first >= seconds and (SESSION_MARK % SESSION_POST_GAME) in seen and DIALOG_SCREEN not in screens:
                self.tap(t, "b-button", "step %d, the results: %s" % (
                    n, "B (the lobby for the session's leader; any other machine is asked whether to leave)"
                    if any_machine else "back to the lobby (the session's leader)"))
                self.results = [t, 1]
            return
        at, count = self.results
        if lobby:
            self.note(t, "the lobby again (%s, the session's owner state %d since %.1f s)"
                      % (LOBBY_SCREEN, SESSION_PRE_GAME, seen[SESSION_MARK % SESSION_PRE_GAME]))
            self.results = None
            self.results_asked = None
            self.results_since = None
            self.index += 1
        elif any_machine and DIALOG_SCREEN in screens:
            # this machine does not lead the session: the dialog asks whether to leave. B is its second choice
            if self.results_asked is None:
                view = self.read_choice() if self.read_choice else None
                if view is None or not view["items"] or view["focus"] is None:
                    if t - at >= CHANGE_WAIT:
                        self.note(t, "the dialog was not read from the copy's memory in %d s: the plan stops at step %d"
                                  % (CHANGE_WAIT, n))
                        self.halt()
                    return
                text = ChoiceDialog.describe(view)
                self.end_views.append((t, text))
                self.note(t, "the dialog (the copy's memory): " + text)
                if view["number"] != DIALOG_LEAVE:
                    self.note(t, "the dialog is 0x%x, not the results' question (0x%x): the plan stops at step %d"
                              % (view["number"], DIALOG_LEAVE, n))
                    self.halt()
                    return
                self.tap(t, "b-button", "step %d, the dialog: B, its second choice (this copy does not lead the "
                         "session, and stays)" % n)
                self.results_asked = [t, 1]
            elif t - self.results_asked[0] >= CHANGE_WAIT / 2:
                if self.results_asked[1] >= 3:
                    self.note(t, "the dialog stays after %d taps of B: the plan stops at step %d"
                              % (self.results_asked[1], n))
                    self.halt()
                    return
                self.tap(t, "b-button", "step %d, the dialog: B again" % n)
                self.results_asked = [t, self.results_asked[1] + 1]
        elif self.results_asked is not None:
            if self.results_asked[1]:
                self.note(t, "the dialog is gone: this copy waits for the leader's way back to the lobby")
                self.results_asked = [t, 0]
        elif RESULTS_SCREEN in screens and (SESSION_MARK % SESSION_POST_GAME) in seen and t - at >= CHANGE_WAIT:
            if count >= 3:
                self.note(t, "the results stay after %d taps of B: the plan stops at step %d" % (count, n))
                self.halt()
                return
            self.tap(t, "b-button", "step %d, the results: B again" % n)
            self.results = [t, count + 1]

    def pause_look_step(self, t, screens, history, seconds):
        """("pause-look", SECONDS): what the copy's pause list
        holds. In the game (owner state 3, no screen) for SECONDS more: a
        tap of START, the pause list read from the copy's memory and
        noted, then a tap of B, which closes the pause screen and chooses
        nothing (c_mp_pause_game_list_item::handle_event). The step ends with no
        screen shown again; when the game ends meanwhile, it ends there."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        if (SESSION_MARK % SESSION_IN_GAME) not in seen:
            if self.look is not None or (SESSION_MARK % SESSION_POST_GAME) in seen:
                self.note(t, "the game is over: the pause list's look ends (step %d)" % n)
                self.look = None
                self.index += 1
            return
        if self.look is None:
            if screens:
                return
            self.look = ["wait", max(seen[SESSION_MARK % SESSION_IN_GAME], self.since), 0]
        phase, at, count = self.look
        if phase == "wait":
            if not screens and t - at >= seconds:
                self.tap(t, "start-button", "step %d: the pause screen, for a look" % n)
                self.look = ["opening", t, 1]
        elif phase == "opening":
            if PAUSE_SCREEN in screens:
                self.look = ["shown", t, 0]
            elif t - at >= END_WAIT:
                if count >= 3:
                    self.note(t, "no pause screen after %d taps of START: the look is left out (step %d)" % (count, n))
                    self.look = None
                    self.index += 1
                    return
                self.tap(t, "start-button", "step %d: the pause screen, again" % n)
                self.look = ["opening", t, count + 1]
        elif phase == "shown":
            if PAUSE_SCREEN not in screens:
                self.note(t, "the pause screen closed by itself (step %d)" % n)
                self.look = None
                self.index += 1
                return
            if t - self.since < END_SETTLE:
                return
            view = self.read_pause() if self.read_pause else None
            if view is None or not view["items"]:
                if t - at < CHANGE_WAIT / 2:
                    return
                self.note(t, "the pause list was not read from the copy's memory")
            else:
                text = PauseList.describe(view)
                self.end_views.append((t, text))
                self.note(t, "the pause list (the copy's memory): %s%s" % (
                    text, "" if any(i["item"] == PAUSE_END_GAME for i in view["items"])
                    else "; no end game item"))
            self.tap(t, "b-button", "step %d, the pause screen: close, nothing chosen" % n)
            self.look = ["closing", t, 1]
        elif phase == "closing":
            if PAUSE_SCREEN not in screens:
                self.note(t, "the pause screen is closed")
                self.look = None
                self.index += 1
            elif t - at >= END_WAIT:
                if count >= 3:
                    self.note(t, "the pause screen stays after %d taps of B: the plan stops at step %d" % (count, n))
                    self.halt()
                    return
                self.tap(t, "b-button", "step %d, the pause screen: close, again" % n)
                self.look = ["closing", t, count + 1]

    def leave_results_step(self, t, screens, history, seconds):
        """("leave-results", SECONDS): a machine that does not
        lead the session leaves from the results. B on the post-game
        statistics screen asks such a machine whether to leave (handle_back:
        choice dialog 0x98, whose first choice is postgame_on_leave_confirmed:
        session_lobby_leave_both). The dialog is read from the copy's memory
        (ChoiceDialog) and must be that one; the focus is moved onto its
        first choice a checked tap at a time, then A. The step ends when
        the session's owner state is no longer the post-game state and
        the results are gone."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        post_game = (SESSION_MARK % SESSION_POST_GAME) in seen
        if self.leaving is None:
            first = seen.get(RESULTS_SCREEN)
            if first is None or not post_game or t - first < seconds or DIALOG_SCREEN in screens:
                return
            self.tap(t, "b-button", "step %d, the results: leave (a machine that does not lead is asked first)" % n)
            self.leaving = ["asked", t, 1]
            return
        phase, at, count = self.leaving
        if phase == "asked":
            if DIALOG_SCREEN not in screens:
                if t - at >= CHANGE_WAIT / 2:
                    if count >= 3 or RESULTS_SCREEN not in screens or not post_game:
                        self.note(t, "no dialog after B on the results: the plan stops at step %d" % n)
                        self.halt()
                        return
                    self.tap(t, "b-button", "step %d, the results: leave, again" % n)
                    self.leaving = ["asked", t, count + 1]
                return
            if self.leave_move is None and t - self.since < END_SETTLE:
                return
            view = self.read_choice() if self.read_choice else None
            if view is None or not view["items"] or view["focus"] is None:
                if t - at >= CHANGE_WAIT:
                    self.note(t, "the dialog was not read from the copy's memory in %d s: the plan stops at step %d"
                              % (CHANGE_WAIT, n))
                    self.halt()
                return
            text = ChoiceDialog.describe(view)
            if not self.end_views or self.end_views[-1][1] != text:
                self.end_views.append((t, text))
                self.note(t, "the dialog (the copy's memory): " + text)
            if view["number"] != DIALOG_LEAVE:
                self.note(t, "the dialog is 0x%x, not the results' question (0x%x): the plan stops at step %d"
                          % (view["number"], DIALOG_LEAVE, n))
                self.halt()
                return
            if self.leave_move is not None:
                moved_at, taps, before, button = self.leave_move
                if view["focus"] != before:
                    self.leave_move = None
                elif t - moved_at >= MOVE_WAIT:
                    if taps >= PRESSES:
                        self.note(t, "the focus did not move after %d taps: the plan stops at step %d" % (taps, n))
                        self.halt()
                        return
                    self.tap(t, button, "step %d, the dialog: the focus did not move, again" % n)
                    self.leave_move = [t, taps + 1, before, button]
                    return
                else:
                    return
            targets = [i for i, item in enumerate(view["items"]) if item["choice"] == 0]
            if not targets:
                self.note(t, "the dialog has no first choice: the plan stops at step %d" % n)
                self.halt()
                return
            if targets[0] == view["focus"]:
                self.tap(t, "a-button", "step %d, the dialog: the first choice (leave), in focus" % n)
                self.leaving = ["confirmed", t, 1]
                return
            button = "dpad-down" if targets[0] > view["focus"] else "dpad-up"
            self.tap(t, button, "step %d, the dialog: from item %d towards item %d, the first choice (leave)" % (
                n, view["focus"] + 1, targets[0] + 1))
            self.leave_move = [t, 1, view["focus"], button]
            return
        if phase == "confirmed":
            if not post_game and RESULTS_SCREEN not in screens and DIALOG_SCREEN not in screens:
                state = [k for k in seen if k.startswith("=state ")]
                self.note(t, "left: the session's owner state is %s; screens: %s" % (
                    Session.describe(int(state[0].split()[1])) if state else "not read", ", ".join(screens) or "none"))
                seen["=left"] = t
                self.leaving = None
                self.index += 1
            elif t - at >= CHANGE_WAIT * 2:
                self.note(t, "the copy is still in the post-game state %d s after the first choice: the plan stops "
                          "at step %d" % (CHANGE_WAIT * 2, n))
                self.halt()

    def review_step(self, t, screens, history, seconds, settled):
        """("review", SECONDS): the lobby's review of the last
        game's results. In the lobby a signed-in player's white button
        opens the post-game statistics again as screen 0xb9
        (c_session_lobby_screen::handle_event, button 5: postgame_lobby_show_last_game_results, when the
        results have players), and B there closes it and nothing else
        (handle_back, the flag at RESULTS_REVIEW). B is tapped only on a
        results screen read to be that review: on the game's own results
        B takes a leader's session to the lobby and asks any other
        machine whether to leave."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        in_lobby = LOBBY_SCREEN in screens and (SESSION_MARK % SESSION_PRE_GAME) in seen
        if self.review is None:
            if not in_lobby or RESULTS_SCREEN in screens or not settled:
                return
            self.tap(t, "white-button", "step %d, the lobby: the last game's results again" % n)
            self.review = ["opening", t, 1]
            return
        phase, at, count = self.review
        if phase == "opening":
            if RESULTS_SCREEN in screens:
                kind = self.read_review() if self.read_review else None
                if kind is not True:
                    self.note(t, "the results screen after the white button is not read as the lobby's review "
                              "(%s): the plan stops at step %d, B not pressed" % (kind, n))
                    self.halt()
                    return
                self.note(t, "the results screen again, as the lobby's review (its flag at +0x%x set)" % RESULTS_REVIEW)
                self.review = ["shown", t, 0]
            elif t - at >= CHANGE_WAIT / 2:
                if count >= 3:
                    self.note(t, "no results screen after %d taps of the white button: the plan stops at step %d"
                              % (count, n))
                    self.halt()
                    return
                self.tap(t, "white-button", "step %d, the lobby: again" % n)
                self.review = ["opening", t, count + 1]
            return
        if phase == "shown":
            if t - at < seconds:
                return
            if RESULTS_SCREEN not in screens or (self.read_review() if self.read_review else None) is not True:
                self.note(t, "the review left by itself: the plan stops at step %d, B not pressed" % n)
                self.halt()
                return
            self.tap(t, "b-button", "step %d, the review: close" % n)
            self.review = ["closing", t, 1]
            return
        if phase == "closing":
            if RESULTS_SCREEN not in screens and in_lobby:
                self.note(t, "the review closed: the lobby again (the session's owner state %d since %.1f s)"
                          % (SESSION_PRE_GAME, seen[SESSION_MARK % SESSION_PRE_GAME]))
                self.review = None
                self.index += 1
            elif t - at >= CHANGE_WAIT:
                if count >= 3 or (self.read_review() if self.read_review else None) is not True:
                    self.note(t, "the review stays after B: the plan stops at step %d" % n)
                    self.halt()
                    return
                self.tap(t, "b-button", "step %d, the review: close, again" % n)
                self.review = ["closing", t, count + 1]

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
            if "c_dialog_ok_screen" in screens and "c_dialog_ok_screen" not in before:
                # "we could not detect a network connection": taken, and the item again, which stays in focus
                self.press(t, "a-button", 2, "main menu, item %d: a message came, taken; and the item again" % target)
                self.menu = ["back", screens, t]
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
                self.halt()
                return
            self.focus = chosen if chosen is not None else 0
            self.press(t, "b-button", 2, "main menu: item %s chosen in place of %d, back" % (chosen, target))
            self.menu = ["back", screens, t]
        elif phase == "back":
            if screens == before and t - at >= CHANGE_WAIT:
                self.press(t, "a-button" if "c_dialog_ok_screen" in screens else "b-button", 2, "back again")
                self.menu = ["back", screens, t]
            elif screens != before and settled and not any(o in screens for o in others):
                self.menu = ["wait", None, 0]

    def join_step(self, t, screens, history, browser, settled):
        lobby = "c_session_lobby_screen"
        if self.join is None:
            if not settled or browser not in screens or lobby in screens:
                return
            # one tap of the two (menu_pad.c): A goes down at the read after the move's, so the
            # browser's list has no time to change in between (with two taps, three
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
                    # the join failed: the game went back to the main menu with a message
                    self.join_failures += 1
                    self.join_windows.append((at, t, "failed"))
                    if self.join_failures >= JOIN_FAILURES:
                        self.note(t, "join %d failed (a message on the main menu), failure %d: the plan stops"
                                  % (self.join_tries, self.join_failures))
                        self.join_ended = t
                        self.halt()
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
                self.halt()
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


# ---------------------------------------------------------------- watch

class Watch:
    """--watch NAME[+OFFSET][->OFFSET2]:SIZE: the bytes of a global (a data
    symbol of the image, by its plain name) in each copy, or with ->OFFSET2
    the bytes at that offset from the pointer the global holds (nothing
    while it is null), read with its screens and written to <copy>/watch.txt
    each time they change, as 4-byte words."""

    def __init__(self, image, specs):
        data = {}
        for address, kind, name in image_symbols(image)[0]:
            if kind in "bBdDrR":
                data.setdefault(Names.plain(name), address)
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
        where = copy.memory()
        if where is None:
            return
        pid, moved = where
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                for spec, address, through, size in self.items:
                    address += moved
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

# The copy's frames: menu_pad.c counts the game's reads of its
# gamepad (menu_pad_reads), which the game makes once a frame (its input
# update, XInputGetState for the port); the runner reads the count with the
# screens, once a second, and the summary gives the seconds a frame over the
# whole run, each minute and each join (from the join's A to its end).
READS_SYMBOL = "menu_pad_reads"


class FrameTimes:
    def __init__(self, image, samples=None):
        self.address = None
        for address, kind, name in image_symbols(image)[0]:
            if kind in "bBdD" and name == READS_SYMBOL:
                self.address = address
        # copy -> [(seconds, reads)]; one dict for every image of a mixed
        # run, so a join's lines can name the other copies' frames
        self.samples = samples if samples is not None else {}

    def look(self, copy, t):
        where = copy.memory()
        if self.address is None or where is None:
            return
        pid, moved = where
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.address + moved)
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
# cache_copy_advance in src/cache_copy_state_machine.cpp): each slot is a file on a drive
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

LINK = os.path.join(ROOT, "port", "link.py")
# how often the program of a copy on a desktop of its own is looked for, and how
# long its status is waited for once the command that started it has ended
DESKTOP_FIND_EVERY, DESKTOP_STATUS_WAIT = 0.5, 15.0


class DesktopCopy:
    """The process of a Windows copy on a desktop of Wine's own
    (--windows-desktop), with what the runner asks of a process: pid and
    poll(). LINK is port/link.py's module, whose functions name the command and
    find the program; ENV holds the copy's own HALO2_PORT_ROOT, which tells its
    program from the other copies'. FOLDER takes the batch file, the program's
    output and its status."""

    def __init__(self, link, wine, image, folder, size, name, env, preexec_fn=None):
        self.link, self.image, self.folder = link, image, folder
        self.marker = "HALO2_PORT_ROOT=" + env["HALO2_PORT_ROOT"]
        self.found, self.searched, self.ended, self.status = None, 0.0, None, None
        os.makedirs(folder)
        self.stdout, self.stderr = [os.path.join(folder, n) for n in ("stdout.txt", "stderr.txt")]
        for path in (self.stdout, self.stderr):
            open(path, "w").close()         # (followed from the start; the batch file writes into them)
        cmd, batch, text = link.windows_desktop_start(wine, image, pathlib.Path(folder), size, name)
        with open(batch, "w", newline="") as f:
            f.write(text)
        env = dict((k, v) for k, v in env.items() if k not in link.WINDOWS_DESKTOP_UNSET)
        with open(os.path.join(folder, "wine.txt"), "wb") as out:
            self.starter = subprocess.Popen(cmd, cwd=folder, stdout=out, stderr=subprocess.STDOUT,
                                            stdin=subprocess.DEVNULL, env=env, preexec_fn=preexec_fn)

    @property
    def pid(self):
        """The program's process, or the command's while there is none."""
        if self.found is None and self.status is None and time.time() - self.searched >= DESKTOP_FIND_EVERY:
            self.searched = time.time()
            got = self.link.windows_image_process(self.image, self.marker)
            self.found = got and got[0]
        return self.found or self.starter.pid

    def poll(self):
        """The program's exit status as a parent would get it, once the batch
        file has written it; the command's own when it ended and there is none
        (Wine did not start the program), and None before."""
        if self.status is None:
            try:
                with open(os.path.join(self.folder, "status.txt"), errors="replace") as f:
                    whole = self.link.windows_desktop_status(f.read())
            except OSError:
                whole = None
            if whole is not None:
                self.status = whole & 0xff
                self.starter.poll()
            elif self.starter.poll() is not None:
                self.ended = self.ended or time.time()
                if time.time() - self.ended >= DESKTOP_STATUS_WAIT:
                    self.status = self.starter.returncode or 1
        return self.status


class Copy:
    def __init__(self, name, script, folder):
        self.name = name
        self.script = script
        self.folder = folder
        self.lines = []           # (seconds, line) of the standard error
        self.proc = None
        self.lead_log = []        # (seconds, whether the copy leads its session), each change (Session)
        self.house_log = []       # (seconds, the session's machines, players, type and map), each change (Session)
        self.guests = 0           # --guests: the gamepads beside the first
        self.made_guests = 0      # --make-guests
        self.fighter = None       # menu_fight.py's Fighter, with a "fight" step in the plan
        self.frames = 0
        self.frame_seen = None
        self.status = None
        self.signalled = False
        self.planner = None
        self.screen_log = []      # (seconds, screens) each time they changed
        self.windows = None       # --windows: (the image, its preferred load address)
        self.base = None          # where the Windows image is mapped in the copy's process
        self.asked_end = False    # --windows: the pad's "end" line has been written
        self.saved_profiles = None  # the saved profiles the copy's drives had at the start (saved_profiles)
        self.profiles_start = None  # and each one's name and remembered account (profile_accounts)
        self.state_log = []       # (seconds, the session's owner state) each time it changed (Session)
        self.results_log = []     # (seconds, the results as the game keeps them) while the results screen is shown (Results)
        self.results_shown = False

    def memory(self):
        """(the process whose memory is the copy's, how far its image lies
        from the addresses the names have), or None while a Windows copy's
        image is not mapped yet."""
        if self.windows is None:
            return self.proc.pid, 0
        if self.base is None:
            self.base = mapped_base(self.proc.pid, self.windows[0])
        return None if self.base is None else (self.proc.pid, self.base - self.windows[1])

    def moved(self):
        """How far the copy's image lies from the names' addresses (0 for a
        POSIX copy, and for a Windows copy whose image was never found)."""
        return self.base - self.windows[1] if self.windows is not None and self.base is not None else 0

    def reader(self, stream, start):
        with open(os.path.join(self.folder, "stderr.txt"), "w") as out:
            for raw in iter(stream.readline, b""):
                line = raw.decode("utf-8", "replace").rstrip("\n")
                t = time.time() - start
                self.lines.append((t, line))
                out.write("%8.2f %s\n" % (t, line))
                out.flush()

    def follower(self, path, start):
        """A Windows copy's standard error, which goes to a file: its whole
        lines as they come, each with the second it was read, until the
        copy has ended and the file has no more."""
        pending = b""
        with open(os.path.join(self.folder, "stderr.txt"), "w") as out, open(path, "rb") as stream:
            while True:
                data = stream.read(65536)
                if not data:
                    if self.proc.poll() is not None:
                        data = stream.read(65536)     # what came between the read and the end
                        if not data:
                            break
                    else:
                        time.sleep(0.1)
                        continue
                pending += data
                whole, _, pending = pending.rpartition(b"\n")
                if not _:
                    pending = whole + pending
                    continue
                t = time.time() - start
                for raw in whole.split(b"\n"):
                    line = raw.decode("utf-8", "replace").rstrip("\r")
                    self.lines.append((t, line))
                    out.write("%8.2f %s\n" % (t, line))
                out.flush()
            if pending:
                line = pending.decode("utf-8", "replace").rstrip("\r")
                self.lines.append((time.time() - start, line))
                out.write("%8.2f %s\n" % (time.time() - start, line))

    def ask_end(self):
        """--windows: the pad's "end" line, once: the copy ends itself
        (False for a copy without a pad file, which runs to its limit)."""
        if not self.planner:
            return False
        if not self.asked_end:
            self.asked_end = True
            with open(self.planner.pad_file, "a") as f:
                f.write(WINDOWS_END_LINE + "\n")
        return True


SAVE_NAME_FILE = "savename.port"    # port/runtime: each save is a folder of the drive, its display name in this file


# the game's profile file in a save folder: it begins with the
# profile's settings, the name at +0x8 and the account it remembers at
# +0x48 (player_slot_remember_gamertag writes it: the gamertag when a sign-in ends
# connected, an empty name when the profile is signed in with no account)
PROFILE_FILE = "profile"
PROFILE_FILE_NAME = 0x8           # 32 wide characters
PROFILE_FILE_ACCOUNT = 0x48       # 16 bytes


def profile_accounts(root):
    """Each saved profile of the copy's u: drive, as the game's own files
    hold it: [(name, the account it remembers or "")], in folder order."""
    out = []
    for path in sorted(glob.glob(os.path.join(root, "u", "*", PROFILE_FILE))):
        try:
            with open(path, "rb") as f:
                data = f.read(PROFILE_FILE_ACCOUNT + 16)
        except OSError:
            continue
        if len(data) < PROFILE_FILE_ACCOUNT + 16:
            continue
        name = data[PROFILE_FILE_NAME:PROFILE_FILE_ACCOUNT].decode("utf-16-le", "replace").split("\0")[0]
        account = data[PROFILE_FILE_ACCOUNT:PROFILE_FILE_ACCOUNT + 16].split(b"\0")[0].decode("ascii", "replace")
        out.append((name, account))
    return out


def describe_accounts(profiles):
    return ", ".join("%s%s" % (n, " (remembers %s)" % a if a else "") for n, a in profiles) or "none"


def saved_profiles(root):
    """How many saves the copy's u: drive holds (the runtime keeps each as
    a folder with its display name in a file beside the game's files): the
    saved profiles the title's list of profiles shows after "create new
    profile"."""
    return len(glob.glob(os.path.join(root, "u", "*", SAVE_NAME_FILE)))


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


def windows_chain(names, text, moved):
    """The callers a line of the Windows start-up lists ("; stack: 0x...
    0x..."), named. The start-up finds them by reading the stack for
    words that follow a call, so one may be left from an earlier call."""
    chain = []
    for a in re.findall(r"0x([0-9a-f]{8})", text.partition("; stack:")[2]):
        w = names.where(int(a, 16) - 1 - moved)
        if not chain or chain[-1] != w:
            chain.append(w)
    return chain


def summarise_windows(copy, names, seconds):
    """The first lines of a Windows copy's summary: how it ended, from the
    port's Windows start-up's own lines (no signal is ever sent)."""
    out = []
    crashes = [(t, WINDOWS_CRASH_RE.search(l)) for t, l in copy.lines if WINDOWS_CRASH_RE.search(l)]
    limits = [(t, l) for t, l in copy.lines if WINDOWS_LIMIT_RE.search(l)]
    interrupts = [t for t, l in copy.lines if WINDOWS_INTERRUPT_RE.search(l)]
    places = [(t, WINDOWS_MAIN_RE.search(l)) for t, l in copy.lines if WINDOWS_MAIN_RE.search(l)]
    if copy.status is None:
        ended = "still running %d s past its time limit; left to end itself, not stopped, its drives kept" \
            % WINDOWS_GRACE_SECONDS
    elif crashes:
        ended = "stopped at %.1f s (the start-up's crash report)" % crashes[0][0]
    elif interrupts:
        ended = "ended itself at %.1f s when the runner asked (the pad's end line)" % interrupts[0]
    elif limits:
        ended = "still going at the time limit (%d s)" % seconds
    else:
        ended = "ended at its own exit, status %s" % copy.status
    out.append("copy %s (a Windows program, under Wine): %s; exit %s; %d frames kept" % (
        copy.name, ended, copy.status, copy.frames))
    if crashes:
        t, m = crashes[0]
        moved = int(m.group(3), 16) - copy.windows[1]
        out.append("  exception 0x%s at %s%s" % (m.group(1), names.where(int(m.group(2), 16) - moved),
                                                 m.group(4).partition("; stack:")[0]))
        chain = windows_chain(names, m.group(4), moved)
        if chain:
            out.append("  callers found on its stack (a stale one may be among them): " + " <- ".join(chain[:16]))
    elif places:
        t, m = places[0]
        moved = int(m.group(2), 16) - copy.windows[1]
        out.append("  the main thread at the time limit: %s" % names.where(int(m.group(1), 16) - moved))
        chain = windows_chain(names, m.group(3), moved)
        if chain:
            out.append("  callers found on its stack (a stale one may be among them): " + " <- ".join(chain[:16]))
    return out


def fight_symbols(image, wanted):
    """{name: address} of the data symbols WANTED (menu_fight.py's)."""
    found = {}
    for address, kind, name in image_symbols(image)[0]:
        plain = Names.plain(name)
        if kind in "bBdDrR" and plain in wanted:
            found.setdefault(plain, address)
    return found


def fight_log(copy):
    """Where a copy's Fighter writes what it notes, as it happens:
    <copy>/fight.txt."""
    path = os.path.join(copy.folder, "fight.txt")

    def log(t, text):
        with open(path, "a") as f:
            f.write("%8.1f %s\n" % (t, text))
    return log


def summarise_fight(copy):
    """The fights of a copy's games: the limits the game's
    options hold, each score as it changed, and how each game ended."""
    out = []
    for k, g in enumerate(copy.fighter.games if copy.fighter else []):
        out.append("  fight %d: the score to win %s, the time limit %s seconds (g_current_game_options, the game's options); "
                   "%d deaths, %d frames of fire, %d melee blows, held in place %d times, %d steer lines" % (
                       k + 1, "-" if g["limits"] is None else g["limits"][0],
                       "-" if g["limits"] is None else g["limits"][1], g["deaths"], g["shots"], g["strikes"],
                       g["stuck"], g["lines"]))
        for t, tick, text in g["events"]:
            out.append("    %7.1f s  %s%s" % (t, "" if tick is None else "tick %d: " % tick, text))
    return out


def summarise(copy, names, seconds):
    out = []
    faults = [(t, l) for t, l in copy.lines if FAULT_RE.search(l)]
    if copy.windows is not None:
        out += summarise_windows(copy, names, seconds)
        faults = []
    else:
        if copy.signalled and faults and int(FAULT_RE.search(faults[-1][1]).group(1), 16) == TIME_SIGNAL:
            ended = "still going at the time limit (%d s)" % seconds
        elif faults:
            ended = "stopped at %.1f s" % faults[0][0]
        else:
            ended = "ended at its own exit, status %s" % copy.status
        out.append("copy %s: %s; exit %s; %d frames kept" % (copy.name, ended, copy.status, copy.frames))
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
    if copy.state_log:
        out.append("  the session's owner state (%s, each change): %d" % (SESSION_MANAGER, len(copy.state_log)))
        for t, state in copy.state_log:
            out.append("    %7.1f s  %s" % (t, Session.describe(state)))
        if copy.lead_log:
            out.append("  leads its session (network_session_manager_is_leader's test on the copy's memory, each change): %s" % "; ".join(
                "%s from %.1f s" % ("yes" if leads else "no", t) for t, leads in copy.lead_log))
        if copy.house_log:
            out.append("  the session as the copy has it (each change): %d" % len(copy.house_log))
            for t, text in copy.house_log:
                out.append("    %7.1f s  %s" % (t, text))
        # each game: in the game, then the post-game state, then the pre-game state again
        games = []
        log = copy.state_log
        for k, (t, state) in enumerate(log):
            if state == SESSION_IN_GAME:
                game = [t, None, None]
                if k + 1 < len(log) and log[k + 1][1] != SESSION_POST_GAME:
                    game[1] = log[k + 1]            # out of the game with no post-game state: (when, state)
                if k + 1 < len(log) and log[k + 1][1] == SESSION_POST_GAME:
                    game[1] = log[k + 1][0]
                    if k + 2 < len(log) and log[k + 2][1] == SESSION_PRE_GAME:
                        game[2] = log[k + 2][0]
                games.append(game)
        for k, (began, ended, lobby) in enumerate(games):
            if isinstance(ended, tuple):
                out.append("  game %d: in the game from %.1f s; out of it at %.1f s with no post-game state "
                           "(the owner state then: %s), %.1f s in the game" % (
                               k + 1, began, ended[0], Session.describe(ended[1]), ended[0] - began))
                continue
            out.append("  game %d: in the game from %.1f s; %s" % (
                k + 1, began, "not ended in this run" if ended is None else
                "post-game (the results) from %.1f s, %.1f s in the game; %s" % (
                    ended, ended - began, "not back in the lobby in this run" if lobby is None else
                    "the lobby again from %.1f s" % lobby)))
    out += summarise_fight(copy)
    if copy.results_log:
        out.append("  the results the post-game statistics screen shows (the game's own rows, %s, read while the "
                   "screen is shown: each time it came up, and each change): %d" % (RESULTS_ROWS, len(copy.results_log)))
        for t, line in copy.results_log:
            out.append("    %7.1f s  %s" % (t, line))
    if copy.planner:
        presses = [(t, n) for t, n in copy.planner.notes if not n.startswith("screens:")]
        if copy.planner.stopped is not None:
            out.append("  plan: stopped at step %d of %d (%d done); presses and waits: %d" % (
                copy.planner.stopped, len(copy.planner.steps), copy.planner.stopped - 1, len(presses)))
        else:
            out.append("  plan: %d of %d steps done; presses and waits: %d" % (
                min(copy.planner.index, len(copy.planner.steps)), len(copy.planner.steps), len(presses)))
        for t, n in presses:
            out.append("    %7.1f s  %s" % (t, n))
        if copy.planner.list_views:
            out.append("  the title's list of profiles, read from the copy's memory each time the step acted:")
            for t, text in copy.planner.list_views:
                out.append("    %7.1f s  %s" % (t, text))
        if copy.planner.guests_in:
            out.append("  the guests: %s" % "; ".join("guest %d %s at %.1f s" % (g, how, t)
                                                      for t, g, how in copy.planner.guests_in))
        if copy.planner.account_views:
            out.append("  the list of accounts, read from the copy's memory each time the step acted:")
            for t, text in copy.planner.account_views:
                out.append("    %7.1f s  %s" % (t, text))
        if copy.planner.end_views:
            out.append("  the pause list and the dialogs of the game's end, read from the copy's memory each time "
                       "a step acted:")
            for t, text in copy.planner.end_views:
                out.append("    %7.1f s  %s" % (t, text))
        if copy.planner.profile_taken:
            what, when = copy.planner.profile_taken
            item = copy.planner.profile_item
            out.append("  profile: %s, at %.1f s%s" % (
                ("a saved profile of the drive, taken from the title's list with no name asked" +
                 (" (%s, %s %d%s)" % (item["name"], "the game's own cached profile" if (item["index"] >> 21) & 1
                                       else "file", item["index"], ", by its name after %d move%s" % (
                     copy.planner.profile_moves, "" if copy.planner.profile_moves == 1 else "s")
                     if copy.planner.profile_name is not None else "")
                  if item and item["index"] is not None else "") +
                 (" (after B on the name screen and one move down: the focus started on the first item)"
                  if copy.planner.profile_moved else "") +
                 ("; the game signed it in at once with the account it remembers (the online task screen "
                  "after A: the console's automatic sign-in)" if copy.planner.profile_signed_in else "") +
                 ("; the first A signed it in at once with the account it remembers (the console's automatic "
                  "sign-in), which ended in a dialog at %.1f s: Cancel, and the profile taken again (the game "
                  "tries the automatic sign-in once a run)" % copy.planner.profile_auto_dialog
                  if copy.planner.profile_auto_dialog is not None and copy.planner.profile_retaken else "")) if what == "kept"
                else "a new one, made at the title (the name screen)", when,
                "" if copy.saved_profiles is None else "; the drive had %d saved at the start" % copy.saved_profiles))
    if copy.profiles_start is not None:
        # what the game's own profile files say at the end (a profile signed in with no
        # account forgets the one it remembered: player_slot_remember_gamertag with an empty name)
        end = profile_accounts(os.path.join(copy.folder, "root"))
        before = dict(copy.profiles_start)
        changes = ["%s %s" % (n, "is new" if n not in before else "now remembers %s" % a if a else
                              "forgot %s" % before[n]) for n, a in end if before.get(n) != a]
        if copy.profiles_start or end:
            out.append("  saved profiles (the game's profile files): at the start %s; at the end %s%s" % (
                describe_accounts(copy.profiles_start), describe_accounts(end),
                " (%s)" % "; ".join(changes) if changes else ", the same"))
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
            " <- ".join(names.where(a - 1 - copy.moved()) for a in key[1]) or "?"))
    errors = [(t, l.strip()) for t, l in copy.lines if ERROR_RE.search(l)]
    if errors:
        out.append("  the port's error lines (a port the copy could not bind): %d" % len(errors))
        for t, l in errors:
            out.append("    %7.1f s  %s" % (t, l[l.find("port online:"):]))
    return out


def main():
    global PRESS_TAPS, JOIN_FAILURES, PROFILE_WANT, GAME_SECONDS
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
    ap.add_argument("--profile", choices=("any", "kept", "new"), default=PROFILE_WANT,
                    help="what a plan takes from the title's list of profiles: any (the default: the item in "
                         "focus, a saved profile of a kept drive or else a new one), kept (a saved profile: when "
                         "the name screen for a new one follows, back with B and the item under the first; the "
                         "plan stops when the drive has none) or new (a plan stops when a saved profile was "
                         "taken)")
    ap.add_argument("--profile-name", action="append", default=[], metavar="[COPY=]NAME",
                    help="take the saved profile named NAME from the title's list of profiles (every copy's, "
                         "or COPY's only; repeatable): the list is read from the copy's memory and the focus "
                         "moved onto it a tap at a time; the plan stops when no item has the name")
    ap.add_argument("--games", type=int, default=1, metavar="N",
                    help="the game-end plans (system-link-host-game-end, system-link-join-game-end): N games, "
                         "one after another, each to its end, the results and the lobby again (default 1)")
    ap.add_argument("--pause-look", action="store_true",
                    help="the game-end plans: 15 s into each game every joining copy opens its pause screen with "
                         "START, its pause list is read and noted, and B closes it with nothing chosen")
    ap.add_argument("--leave", action="append", default=[], metavar="COPY",
                    help="the game-end plans: the joining copy COPY leaves from the first game's results (B, "
                         "then the first choice of the dialog that asks) and its plan ends there (repeatable)")
    ap.add_argument("--quit", action="append", default=[], metavar="COPY",
                    help="the game-end plans: COPY quits the first game %d s into it from its pause list (the "
                         "quit item, then the first choice of the dialog that asks) and its plan ends there "
                         "(repeatable); when the host quits, each copy that stays opens its pause list %d s "
                         "later (%d s after one another) and ends the game when it leads the session now, then "
                         "taps B on the results and waits for the lobby" % (QUIT_SECONDS, QUIT_AFTER, QUIT_STAGGER))
    ap.add_argument("--review", action="store_true",
                    help="the game-end plans: after the last game, in the lobby, each copy opens the last game's "
                         "results again with the white button and closes them with B")
    ap.add_argument("--game-seconds", type=float, default=GAME_SECONDS, metavar="SECONDS",
                    help="the game-end plans: the seconds in the map before the host ends the game from the "
                         "pause screen (default %d)" % GAME_SECONDS)
    ap.add_argument("--fight", action="store_true",
                    help="the game-end plans: nobody opens a pause screen; each copy's player walks to the others "
                         "and fights them (menu_fight.py, on its gamepad alone) until the game ends by its own "
                         "rules, the score to win or the time limit")
    ap.add_argument("--fight-games", type=int, metavar="N",
                    help="with --fight: only the first N games; the host ends the others after --game-seconds")
    ap.add_argument("--guests", action="append", default=[], metavar="[COPY=]N",
                    help="the game-end plans: N guests (0 to 3) press START in the lobby of every copy, or of COPY, "
                         "each on a gamepad of its own, and play in the map (repeatable)")
    ap.add_argument("--make-guests", action="append", default=[], metavar="[COPY=]N",
                    help="the plans that go to system link: on the sign-in screen N more gamepads sign in, each with "
                         "a new profile, which the drive keeps (repeatable)")
    ap.add_argument("--map", type=int, default=0, metavar="N",
                    help="the game-end plans: before the first game the leader moves N items down the lobby's list "
                         "of maps")
    ap.add_argument("--type", type=int, default=0, metavar="N", help="and N items down its list of game types")
    ap.add_argument("--next-map", type=int, default=0, metavar="N",
                    help="the same before each game after the first, for the map")
    ap.add_argument("--next-type", type=int, default=0, metavar="N", help="and for the game type")
    ap.add_argument("--fight-copy", action="append", default=[], metavar="COPY",
                    help="with --fight: only COPY's player fires and strikes, the others walk to it (repeatable)")
    ap.add_argument("--watch", action="append", default=[], metavar="NAME[+OFFSET][->OFFSET2]:SIZE",
                    help="log a global's bytes (or, with ->OFFSET2, the bytes it points at) in each copy to "
                         "<copy>/watch.txt when they change")
    ap.add_argument("--name", default="run", help="the run's folder under menu-run/")
    ap.add_argument("--out", default=None, help="the run's folder (default build/port/TAG/menu-run/NAME)")
    ap.add_argument("--offline", action="store_true", help="the link down (PORT_ONLINE_ADDRESS=off)")
    ap.add_argument("--keep", action="store_true", help="keep the copies' console drives")
    ap.add_argument("--env", action="append", default=[], metavar="NAME=VALUE", help="more environment for every copy")
    ap.add_argument("--windows", action="store_true",
                    help="the copies as Windows programs under Wine: the tag's Windows image (port/link.py "
                         "--windows); no copy is signalled or stopped, each ends itself")
    ap.add_argument("--windows-copy", action="append", default=[], metavar="NAME",
                    help="the copy NAME as a Windows program under Wine, the others as POSIX programs "
                         "(repeatable): a mixed run")
    ap.add_argument("--windows-library", default="msvcrt", metavar="NAME",
                    help="with --windows: the C library DLL the image is linked against, msvcrt or ucrtbase "
                         "(default: msvcrt)")
    ap.add_argument("--windows-desktop", nargs="?", const="", default=None, metavar="WxH",
                    help="with --windows or --windows-copy: start each Windows copy on a desktop of Wine's own with "
                         "no display driver (port/link.py's --windows-desktop, whose size is the default), where the "
                         "program's window can open though nobody sees it")
    args = ap.parse_args()
    PRESS_TAPS = args.taps
    PROFILE_WANT = args.profile
    GAME_SECONDS = args.game_seconds
    if args.games < 1:
        sys.exit("--games: 1 or more")
    profile_names = {}
    for spec in args.profile_name:
        copy_name, eq, name = spec.partition("=")
        profile_names[copy_name if eq else None] = name if eq else spec
    if profile_names and PROFILE_WANT == "new":
        sys.exit("--profile-name takes a saved profile; --profile new asks for a new one")
    if args.join_failures < 1:
        sys.exit("--join-failures: 1 or more")
    JOIN_FAILURES = args.join_failures

    link = None
    if args.windows_desktop is not None:
        link = load("port_link", LINK)
        args.windows_desktop = args.windows_desktop or link.WINDOWS_DESKTOP_SIZE
        if not (args.windows or args.windows_copy):
            sys.exit("--windows-desktop: only a Windows copy has one (--windows or --windows-copy NAME)")
        if not link.WINDOWS_DESKTOP_SIZE_RE.match(args.windows_desktop):
            sys.exit("--windows-desktop %s: a size as WxH, %s for one" % (args.windows_desktop, link.WINDOWS_DESKTOP_SIZE))

    tagdir = os.path.join(ROOT, "build", "port", args.tag)
    run_image = os.path.join(tagdir, "image-run.elf")
    windows_image = os.path.join(tagdir, "windows", "image-%s.exe" % args.windows_library)
    copy_names = [spec.partition("=")[0] for spec in args.copy]
    for name in profile_names:
        if name is not None and name not in copy_names:
            sys.exit("--profile-name %s=...: no copy of that name" % name)
    for name in args.leave:
        if name not in copy_names:
            sys.exit("--leave %s: no copy of that name" % name)
    for name in args.quit:
        if name not in copy_names:
            sys.exit("--quit %s: no copy of that name" % name)
        if name in args.leave:
            sys.exit("--quit %s: the copy is in --leave too" % name)
    for name in args.fight_copy:
        if name not in copy_names:
            sys.exit("--fight-copy %s: no copy of that name" % name)
    guests, made_guests = {}, {}
    for option, specs, counts in (("--guests", args.guests, guests), ("--make-guests", args.make_guests, made_guests)):
        for spec in specs:
            copy_name, eq, count = spec.rpartition("=")
            if eq and copy_name not in copy_names or count not in ("0", "1", "2", "3"):
                sys.exit("%s %s: [COPY=]N with a copy of the run and N from 0 to 3" % (option, spec))
            counts.update({copy_name: int(count)} if eq else dict((n, int(count)) for n in copy_names))
    if args.fight_copy and not args.fight:
        sys.exit("--fight-copy goes with --fight")
    if args.fight and not any(spec.partition("=")[2] in GAME_PLANS for spec in args.copy):
        sys.exit("--fight: no copy has a game-end plan (%s)" % ", ".join(sorted(GAME_PLANS)))
    if args.fight and args.pause_look:
        sys.exit("--pause-look opens the pause screen in the game; with --fight nobody does")
    unknown = [n for n in args.windows_copy if n not in copy_names]
    if unknown:
        sys.exit("--windows-copy %s: no copy of that name" % ", ".join(unknown))
    # the copies that are Windows programs, and the images the run needs:
    # by kind, False a POSIX copy's and True a Windows copy's
    on_windows = set(copy_names) if args.windows else set(args.windows_copy)
    images = {}
    if any(n not in on_windows for n in copy_names):
        images[False] = run_image
    if on_windows:
        images[True] = windows_image
    if args.link or not all(os.path.exists(i) for i in images.values()):
        cmd = [sys.executable, os.path.join(ROOT, "port", "link.py"), "--tag", args.tag, "--compiler", "clang",
               "--online-native"] + (["--windows"] if on_windows else []) + \
            (["--reuse"] if os.path.exists(run_image) else []) + list(args.link_arg)
        print("link:", " ".join(cmd), flush=True)
        if subprocess.run(cmd, cwd=ROOT).returncode or not all(os.path.exists(i) for i in images.values()):
            sys.exit("the %s was not built" % " and the ".join(
                "Windows image" if k else "run image" for k, i in sorted(images.items()) if not os.path.exists(i)))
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
    wine = no_randomisation = None
    preferred = 0
    if on_windows:
        if not os.path.exists(os.path.splitext(windows_image)[0] + ".map"):
            sys.exit("--windows: no map file beside %s (the names come from it)" % windows_image)
        # only a prefix that needs no update: no Wine service is started here
        wine, no_randomisation, why_not = sl.wine_command()
        if not wine:
            sys.exit("--windows: not run under Wine: %s" % why_not)
        preferred = image_symbols(windows_image)[1]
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
            c.guests, c.made_guests = guests.get(name, 0), made_guests.get(name, 0)
            if script in GAME_PLANS:
                head, block, tail = GAME_PLANS[script]
                game = block
                if guests:
                    # the guests come in once their copy is in a lobby, and a host waits for all of them
                    lobby = max(i for i, step in enumerate(head) if step[0] in ("press", "join"))
                    head = head[:lobby + 1] + [("guests",)] + head[lobby + 1:]
                    if block is HOST_GAME:
                        head += [("after", "*", GUESTS_MARK, 5)]
                if args.pause_look and block is CLIENT_GAME:
                    game = game[:1] + [("pause-look", 15)] + game[1:]
                timed = game
                if args.fight:
                    # the fight in place of the time in the map and the end from the pause screen
                    game = [step for step in game if step != ("end-game",)]
                    game = [("fight",) if step[0] == "in-game" else step for step in game]
                # which of the games are fought to their own end, and which the host ends
                blocks = [game if args.fight_games is None or k < args.fight_games else timed for k in range(args.games)]
                if block is HOST_GAME:
                    # another map and another kind of game, before the lobby's start item (the block's second step)
                    first, later = lobby_steps(args.map, args.type), lobby_steps(args.next_map, args.next_type)
                    plan = list(head)
                    for k, steps in enumerate(blocks):
                        plan += steps[:1] + (later if k else first) + steps[1:]
                else:
                    plan = head + [step for steps in blocks for step in steps]
                plan += ([("review", 10)] if args.review else []) + tail
                if name in args.leave:
                    if block is HOST_GAME:
                        sys.exit("--leave %s: a joining copy (the host's B on the results is the way back to "
                                 "the lobby)" % name)
                    plan = head + game[:-1] + [("leave-results", 5)] + tail
                quitters = [n for n, _, sc in (spec.partition("=") for spec in args.copy)
                            if n in args.quit and sc in GAME_PLANS and GAME_PLANS[sc][1] is HOST_GAME]
                if name in args.quit:
                    # the lobby's steps of a host, then the game for a while and the quit
                    plan = head + (HOST_GAME[:2] if block is HOST_GAME else []) + [
                        ("in-game", QUIT_SECONDS), ("quit-game",)] + tail
                elif quitters and block is not HOST_GAME and name not in args.leave:
                    # the host quits: the session has another leader. One copy left: its game ends. Two or
                    # more: the game goes on, and the one that leads now ends it from its pause list. Each
                    # staying copy then taps B on the results, one after another
                    stayers = [n for n, _, sc in (spec.partition("=") for spec in args.copy)
                               if n not in args.quit and n not in args.leave and sc in GAME_PLANS]
                    k = stayers.index(name)
                    end = [("wait", RESULTS_SCREEN, SESSION_POST_GAME),
                           ("results-any", RESULTS_SECONDS + QUIT_STAGGER * k)]
                    plan = head + [("in-game", 0), ("after", quitters[0], "=left", QUIT_AFTER + QUIT_STAGGER * k),
                                   ("end-if-leader",)] + end
                    # the games after it: started from the lobby by the copy that leads now, and
                    # ended by it, or fought to their end
                    for _ in range(args.games - 1):
                        plan += [("start-if-leader", LEADER_SECONDS)]
                        plan += [("fight",), end[1]] if args.fight else \
                            [("in-game", None), ("after", name, SESSION_MARK % SESSION_IN_GAME,
                                                 GAME_SECONDS + QUIT_STAGGER * k), ("end-if-leader",)] + end
                    plan += ([("review", 10)] if args.review else []) + tail
            if c.made_guests:
                at = plan.index(("press", SIGN_IN_SCREEN, "a-button", 2))
                plan.insert(at, ("make-guests",))
            if args.last_stay is not None:
                last = max(i for i, s in enumerate(plan) if s[0] == "stay")
                plan[last] = ("stay", args.last_stay)
            c.planner = Planner(c, plan, os.path.join(folder, "pad.txt"))
            open(c.planner.pad_file, "w").close()
        else:
            shutil.copy(script, os.path.join(folder, "gamepad-script.txt"))
            c = Copy(name, os.path.join(folder, "gamepad-script.txt"), folder)
        if name in on_windows:
            c.windows = (windows_image, preferred)
        c.saved_profiles = saved_profiles(os.path.join(folder, "root"))
        c.profiles_start = profile_accounts(os.path.join(folder, "root"))
        if seed:
            print("  %s: %d saved profile%s on its drives" % (name, c.saved_profiles,
                                                            "" if c.saved_profiles == 1 else "s"), flush=True)
        copies.append(c)
    # each kind of copy has its image's names; the frame counts are kept together
    screens = dict((k, Screens(i)) for k, i in images.items())
    lists = dict((k, ProfileList(s)) for k, s in screens.items())
    account_lists = dict((k, AccountList(s)) for k, s in screens.items())
    pause_lists = dict((k, PauseList(s)) for k, s in screens.items())
    dialogs = dict((k, ChoiceDialog(s)) for k, s in screens.items())
    reviews = dict((k, ResultsScreen(s)) for k, s in screens.items())
    sessions = dict((k, Session(i)) for k, i in images.items())
    results = dict((k, Results(i)) for k, i in images.items())
    for c in copies:
        if c.planner:
            c.planner.read_list = (lambda c=c: lists[c.windows is not None].read(c))
            c.planner.read_accounts = (lambda c=c: account_lists[c.windows is not None].read(c))
            c.planner.read_pause = (lambda c=c: pause_lists[c.windows is not None].read(c))
            c.planner.read_choice = (lambda c=c: dialogs[c.windows is not None].read(c))
            c.planner.read_review = (lambda c=c: reviews[c.windows is not None].read(c))
            c.planner.read_house = (lambda c=c: sessions[c.windows is not None].house(c))
            c.planner.peers = [o.name for o in copies if o is not c and o.planner and
                               any(step[0] == "join" for step in o.planner.steps)]
            c.planner.profile_name = profile_names.get(c.name, profile_names.get(None))
    if any(("fight",) in c.planner.steps for c in copies if c.planner):
        # a player for each copy that fights, moved on by a thread of its own: once a frame of the copy
        mf = load("menu_fight", os.path.join(HERE, "menu_fight.py"))
        symbols = dict((k, fight_symbols(i, mf.SYMBOLS)) for k, i in images.items())
        for k, found in symbols.items():
            lacks = [n for n in mf.SYMBOLS if n not in found]
            if lacks:
                sys.exit("--fight: the image has no %s" % ", ".join(lacks))
        for c in copies:
            if c.planner and ("fight",) in c.planner.steps:
                c.fighter = mf.Fighter(c, symbols[c.windows is not None], c.planner.pad_file, log=fight_log(c),
                                       fires=not args.fight_copy or c.name in args.fight_copy)
    watch = dict((k, Watch(i, args.watch)) for k, i in images.items()) if args.watch else None
    cache = CacheSlots()
    frame_samples = {}
    frame_times = dict((k, FrameTimes(i, frame_samples)) for k, i in images.items())
    asked = []                    # a TERM or INT signal to the runner: end the run as the time limit does

    def ask_end(signum, frame):
        asked.append(signum)
    signal.signal(signal.SIGTERM, ask_end)
    signal.signal(signal.SIGINT, ask_end)
    if any(c.planner and screens[c.windows is not None].manager is None for c in copies):
        sys.exit("the image has no %s: the plans cannot see the screens" % WINDOW_MANAGER)
    bases = []
    for _ in copies:
        bases.append(sl.free_base(bases))

    if link is not None:
        # the program is an orphan a few processes down: the runner its parent,
        # since a host may let a process read only its descendants' memory
        link.child_subreaper(True)
    start = time.time()
    limit = args.seconds          # each copy's time limit as asked (args.seconds falls when the run ends early)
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
        if args.root_from:
            env["HALO2_PORT_KEEP_COPIES"] = "1"     # (a start else takes the copy of the menu's map away)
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
        if c.windows is not None:
            # every setting that names a host file or folder, as a path on
            # Wine's drive Z: (the drives' folders, the frame file, the pad
            # or script file, the player's executable); the start-up's own
            # time limit, which ends the copy; Wine's own messages off
            for k in list(env):
                if (k.startswith("HALO2_PORT_DRIVE_") or k in WINDOWS_PATH_SETTINGS) and env[k].startswith("/"):
                    env[k] = sl.windows_path(env[k])
            env.update(WINEDEBUG="-all", HALO2_PORT_WINDOWS_SECONDS=str(int(limit)))
        with open(os.path.join(c.folder, "environment.txt"), "w") as f:
            f.write("".join("%s=%s\n" % (k, env[k]) for k in sorted(env)
                            if k.startswith(("HALO2_PORT_", "PORT_ONLINE_"))))
        stdout = open(os.path.join(c.folder, "stdout.txt"), "wb")
        if c.windows is not None and link is not None:
            c.proc = DesktopCopy(link, wine, windows_image, os.path.join(c.folder, "windows-desktop"), args.windows_desktop,
                                 "halo2-port-menu-%d-%d" % (os.getpid(), i), env, no_randomisation)
            th = threading.Thread(target=c.follower, args=(c.proc.stderr, start), daemon=True)
        elif c.windows is not None:
            # the standard error in a file, not a pipe (a service of Wine's
            # may outlive the copy and hold a pipe open)
            raw = os.path.join(c.folder, "stderr-wine.txt")
            with open(raw, "wb") as stderr:
                c.proc = subprocess.Popen([wine, windows_image], cwd=c.folder, stdout=stdout, stderr=stderr,
                                          stdin=subprocess.DEVNULL, env=env, preexec_fn=no_randomisation)
            th = threading.Thread(target=c.follower, args=(raw, start), daemon=True)
        else:
            c.proc = subprocess.Popen([run_image], cwd=c.folder, stdout=stdout, stderr=subprocess.PIPE,
                                      stdin=subprocess.DEVNULL, env=env)
            th = threading.Thread(target=c.reader, args=(c.proc.stderr, start), daemon=True)
        stdout.close()
        th.start()
        threads.append(th)
        print("copy %s: pid %d%s, port base %s, others %s" % (
            c.name, c.proc.pid, "" if c.windows is None else " (a Windows program, under Wine)" if link is None else
            " (Wine, for a Windows program on a desktop of its own, %s)" % args.windows_desktop,
            env["PORT_ONLINE_PORT_BASE"], env.get("PORT_ONLINE_LINK_BASES") or "none"), flush=True)

    history = {}                  # copy -> {screen: since when it has been shown}

    def playing(c):
        """Whether the guests of copy C play now: its session is in the
        game, no screen is up, and its own player neither ends the game nor
        is in a fight that is over. Not by the plan's step alone: a joining
        copy's waits for the results from the game's first second."""
        if (SESSION_MARK % SESSION_IN_GAME) not in history.get(c.name, {}) or not c.screen_log or c.screen_log[-1][1]:
            return False
        p = c.planner
        step = p.steps[p.index][0] if p.index < len(p.steps) else None
        if step == "fight":
            return p.game_since is not None and bool(c.fighter.games) and not c.fighter.games[-1]["ended"]
        return step not in ("end-game", "end-if-leader", "quit-game", "pause-look")
    for i, c in enumerate(copies):
        if c.fighter:
            threading.Thread(target=c.fighter.run, args=(start, c.proc), daemon=True).start()
        if c.guests:
            Guests(c, lambda c=c: playing(c), i).start()
    next_frame = start + args.frame_every
    ended_why = None
    next_note = start + 60
    next_look = start + 1
    while any(c.proc.poll() is None for c in copies):
        now = time.time()
        if now >= next_look:
            t = now - start
            for c in copies:
                if c.proc.poll() is not None:
                    continue
                kind = c.windows is not None
                if watch is not None:
                    watch[kind].look(c, t)
                cache.look(c, t)
                frame_times[kind].look(c, t)
                sessions[kind].look(c, t, history)
                sessions[kind].look_house(c, t)
                shown = screens[kind].read(c)
                if shown is None:
                    continue
                if not c.screen_log or c.screen_log[-1][1] != shown:
                    c.screen_log.append((t, shown))
                results[kind].look(c, t, shown)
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
            # a POSIX copy gets the time limit's signal. No Windows copy is
            # signalled or stopped: a run that ends early asks each one with
            # a pad to end itself, and at the time limit the start-up's own
            # limit ends each
            early = args.seconds < limit
            posix = [c for c in copies if c.windows is None]
            for c in copies:
                if c.proc.poll() is None:
                    c.signalled = True
                    if c.windows is None:
                        c.proc.send_signal(TIME_SIGNAL)
                    elif early and not c.ask_end():
                        print("  copy %s has no pad file: it runs to its time limit (%d s)" % (c.name, limit),
                              flush=True)
            deadline = time.time() + KILL_AFTER
            while time.time() < deadline and any(c.proc.poll() is None for c in posix):
                time.sleep(0.2)
            for c in posix:
                if c.proc.poll() is None:
                    c.proc.kill()
            # the Windows copies are waited for, to WINDOWS_GRACE_SECONDS past
            # their own limit at most
            deadline = start + limit + WINDOWS_GRACE_SECONDS
            while time.time() < deadline and any(c.proc.poll() is None for c in copies if c.windows is not None):
                time.sleep(0.2)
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
        # a Windows copy still running is left to end itself (status None)
        c.status = c.proc.poll() if c.windows is not None else c.proc.wait()
        snapshot(c, start)
    for th in threads:
        th.join(5)

    names = dict((k, Names(i)) for k, i in images.items())
    lines = ["menu run %s: tag %s, %d copies%s, %s, %s, limit %d s, %.1f s in all" % (
        os.path.basename(run_dir), args.tag, len(copies),
        "" if not on_windows else " (Windows programs under Wine, %s.dll)" % args.windows_library
        if len(images) == 1 else " (%s: Windows program%s under Wine, %s.dll; the rest POSIX programs)" % (
            ", ".join(n for n in copy_names if n in on_windows), "" if len(on_windows) == 1 else "s",
            args.windows_library), args.graphics + (
            " graphics" if link is None else " graphics, each Windows copy on a desktop of its own with no display (%s)" %
            args.windows_desktop),
        "link down" if args.offline else "loopback network", args.seconds, time.time() - start)]
    if args.root_from:
        lines.append("drives from run %s%s" % (args.root_from, " (files %s)" % ", ".join(args.root_files)
                                                if args.root_files else ""))
    if ended_why:
        lines.append(ended_why)
    for c in copies:
        cache.look(c, time.time() - start)
        lines += summarise(c, names[c.windows is not None], args.seconds)
        lines += frame_times[c.windows is not None].lines(
            c.name, [w + ([o.name for o in copies if o is not c],)
                     for w in (c.planner.join_windows if c.planner else [])])
        held = cache.log.get(c.name, [])
        lines.append("  map cache slots (each change: the map its finished copy holds): %d" % len(held))
        for t, slot, name in held:
            lines.append("    %7.1f s  slot %d: %s" % (t, slot, name or "(none)"))
    for c in copies:
        frame = os.path.join(c.folder, "frame.bmp")
        if c.windows is not None and c.status is None:
            continue              # still running: its files are its own until it ends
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
