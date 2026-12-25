#!/usr/bin/env python3
"""port/longrun/evening.py: plays the port as a person does for an evening, in one session, and writes down what it finds.

It is a file for port/link.py's --sample-module: link.py runs the game and calls sample() with the run's process a few
times a second. Nothing here is timed by a fixed script. Every press waits for the screen it is meant for, read from the
running game, and is made again (and counted as lost) when the game shows no answer. The words after the file's name:

    PLAN PAD_FILE OUT_FOLDER [SECONDS]

PAD_FILE is the gamepad script the runtime follows (HALO2_PORT_GAMEPAD_SCRIPT, with HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1).
With no such script and HALO2_PORT_INPUT_DIR naming an empty folder, the gamepads are pads.py's instead: devices the
runtime's own Linux backend finds, reads and loses (Linux only; the word PAD_FILE is then "-").
A plan: "evening" (settings changed and saved, a split screen game with a change of players between its rounds, another
map and game type, the campaign begun, left half way and continued, and again until SECONDS are over) or "plugs"
(gamepads taken out and put back in the menus, in a level and in a split screen game, and a second and a third one
arriving in the middle) or "late" (the game started with the keyboard, by the window's key script, and the first
gamepad put in at the main menu) or "again" (the game started once more on the drives of an earlier evening, whose
OUT_FOLDER is given in place of SECONDS: are the player, the settings and the campaign as they were left?) or "maps"
(the campaign begun and left, then one short split screen game after another, each on the next map) or "four" and
"two" (split screen games of some minutes with four players, or with two, on one map after another until SECONDS are
over; in the middle of a game half way a gamepad is pulled out for a while and put back) or "row4" and "row2" (ten
games of a minute one after another on one map, measured in the lobby after each: what a game keeps when it is over).

OUT_FOLDER gets events.tsv (what it did and saw), stops.tsv (the same places measured each time round: sounds playing,
memory, files, threads, game ticks a second, the settings in use) and, when a frame file is asked for
(HALO2_PORT_FRAME_FILE), pictures of those places in pictures/. The pictures are the user's data: look, then delete.

Maps are named by letters, in the order seen. No name out of a map or a profile is printed or kept.
"""

import hashlib
import os
import shutil
import signal
import struct
import subprocess
import sys
import time

sys.dont_write_bytecode = True

HANDS = None        # the gamepads as devices (pads.py): put in here, since the game looks for them as it starts
if os.environ.get("HALO2_PORT_INPUT_DIR") and not os.environ.get("HALO2_PORT_GAMEPAD_SCRIPT") and __name__ != "__main__":
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import pads
    HANDS = pads.Pads(os.environ["HALO2_PORT_INPUT_DIR"])
    if not any("evening.py late " in word for word in sys.argv):
        HANDS.plug(1)

# ---- where the game keeps what this file reads (the console's layout; test.py checks the offsets with the compiler) ----
MANAGER = "g_window_manager"            # the window manager; each window's current screen
WINDOWS = [("0", 0x40c), ("1.4", 0x3d4), ("1.0", 0x2f4), ("2", 0x618), ("3.4", 0x2bc), ("3.0", 0x1dc), ("4", 0x450),
           ("5.4", 0x19c), ("5.3", 0x15c), ("5.2", 0x11c), ("5.1", 0xdc), ("5.0", 0x9c), ("other", 0x34)]
FOCUS = 0x2c                    # from a window's current screen to the widget that has its focus
SCREEN_ID, DIALOG_ID = 0x70, 0x610
WIDGET_TYPE, WIDGET_PARENT, ITEM_DATUM = 0x4, 0x10, 0x70
LIST_ITEM = 2
DIALOGS = (7, 8, 0xf0)
OPTIONS, OPTIONS_STATE, OPTIONS_MAP = "g_current_game_options", 0x8, 0x24
TIME, TIME_PAUSED, TIME_TICK = "g_game_time_globals", 0x1, 0x8
SCENE, SCENE_PLAYS = "g_cutscene_globals", 0x5
INPUT, INPUT_HANDLES, INPUT_STATES, INPUT_STATE_SIZE = "g_input_globals", 0x14, 0x24, 0x48
SLOTS, SLOT_SIZE, SLOT_SETTINGS = "g_player_slots", 0xc70, 0x18
ASKED_BACK = 0x3200             # in the same record, past the slots: a byte a gamepad, its player is to be asked to put it back
SIGNED_IN = 0x10
SETTING_FLAGS, SETTING_LOOK = 0xfc, 0x102
SOUND = "sound_device"          # port/sound/state.h, laid out by each host's compiler: the device's buffers and streams, a
                                # buffer's gain and playing (then paused, looping), a stream's packets (then paused)
SOUND_LINUX = {"buffers": 0x104, "streams": 0x108, "gain": 0x18 + 0xa8, "playing": 0x2764, "packets": 0x3e0}
SOUND_WINDOWS = {"buffers": 0x108, "streams": 0x10c, "gain": 0x18 + 0xa8, "playing": 0x2770, "packets": 0x3e4}
BUFFER_NEXT, STREAM_NEXT = 0x0, 0x4
MENU, CAMPAIGN, SHARED = 3, 1, 2                                          # OPTIONS_STATE

# the screens' ids, as the game source gives them (port/menus/README.md)
TITLE, PROFILES, KEYBOARD, MAIN = 0x9, 0xa, 0xa7, 0x6
SETTINGS, PROFILE_LIST, PROFILE_ACTIONS, EDIT, CONTROLLER = 0x13, 0xc1, 0xc2, 0x26, 0x27
LOOK_SPEED, LOOK_INVERT, VIBRATION = 0x2a, 0x2b, 0xb7
SIGN_IN, LOBBY, SQUAD, MAPS, TYPES, VARIANTS, STATISTICS = 0x1e, 0xe, 0x17, 0xce, 0xcf, 0xd0, 0x10
CAMPAIGN_MENU, LEVELS, DIFFICULTY, CAMPAIGN_WAIT = 0xda, 0xb, 0xc, 0xd1
PAUSE, SHARED_PAUSE, CHOICE, OK = 0x12, 0xc3, 7, 8
PAUSE_LAST = {PAUSE: 4, SHARED_PAUSE: 3}    # the row that leaves: the last one of each list


NAMES = (MANAGER, OPTIONS, TIME, SCENE, INPUT, SLOTS, SOUND)      # (each must be in the image)


def symbols(image, names=NAMES):
    """{name: address} of the globals named above, or of NAMES, from the image's symbol table."""
    want = set(names)
    got = {}
    for line in subprocess.run(["nm", str(image)], capture_output=True, text=True).stdout.splitlines():
        part = line.split()
        if len(part) == 3:
            name = part[2].lstrip("?_").replace("~~", "@@").split("@@")[0]
            if name in want and (part[2].startswith("?") or part[2].lstrip("_") == name):
                got.setdefault(name, int(part[0], 16))
    lacking = [name for name in names if name not in got]
    if lacking:
        raise SystemExit("evening.py: the image does not have %s: the game's record has another name now" % ", ".join(lacking))
    return got


class Memory:
    """The running game's memory, read from outside (an ancestor of the process may)."""

    def __init__(self, pid, addresses, slide=0, sound=SOUND_LINUX):
        self.pid, self.addresses, self.slide, self.sound = pid, addresses, slide, sound
        self.file = open("/proc/%d/mem" % pid, "rb", buffering=0)

    def again(self):
        """The file opened once more: a program that starts itself anew, as the port does where a place it needs is taken, leaves the
        file of its first memory behind, in which nothing can be read."""
        try:
            file = open("/proc/%d/mem" % self.pid, "rb", buffering=0)
        except OSError:
            return                      # (it has ended)
        self.file.close()
        self.file = file

    def bytes(self, address, size):
        try:
            self.file.seek(address)
            got = self.file.read(size)
            return got if len(got) == size else None
        except (OSError, ValueError, OverflowError):
            return None

    def at(self, name):
        address = self.addresses.get(name)
        return address + self.slide if address else None

    def word(self, address, kind="<I"):
        raw = self.bytes(address, struct.calcsize(kind)) if address else None
        return struct.unpack(kind, raw)[0] if raw else None

    def pointed(self, name, offset, kind="<I"):
        """What the global pointer NAME points at, OFFSET bytes in."""
        base = self.word(self.at(name))
        return self.word(base + offset, kind) if base else None


class Game:
    """What the game shows and does now: look() reads it all once."""

    def __init__(self, memory):
        self.memory, self.letters = memory, {}
        self.screens, self.rows, self.dialogs = {}, {}, {}
        self.state = self.tick = self.map = self.paused = self.scene = None
        self.pads, self.asked, self.slots = [], [], []

    def look(self):
        m = self.memory
        manager = m.at(MANAGER)
        self.screens, self.rows, self.dialogs = {}, {}, {}
        for window, offset in WINDOWS:
            screen = m.word(manager + offset)
            number = m.word(screen + SCREEN_ID) if screen else None
            if number is None:
                continue
            self.screens[window] = number
            if number in DIALOGS:
                self.dialogs[window] = m.word(screen + DIALOG_ID)
            self.rows[window] = self.row_of(m.word(manager + offset + FOCUS))
        self.state = m.pointed(OPTIONS, OPTIONS_STATE)
        if self.state is None:
            m.again()
        self.tick = m.pointed(TIME, TIME_TICK, "<i")
        self.paused = m.pointed(TIME, TIME_PAUSED, "<B")
        self.scene = m.pointed(SCENE, SCENE_PLAYS, "<B")
        base = m.word(m.at(OPTIONS))
        name = (m.bytes(base + OPTIONS_MAP, 80) or b"").split(b"\0")[0] if base else b""
        key = hashlib.sha256(name).hexdigest()[:8] if name else None
        self.map = self.letters.setdefault(key, chr(65 + len(self.letters))) if name else None
        self.map_key = key          # (the letters go by the order seen; this is the same in every session)
        self.pads = [bool(m.word(m.at(INPUT) + INPUT_HANDLES + 4 * i)) for i in range(4)]
        self.asked = list(m.bytes(m.at(SLOTS) + ASKED_BACK, 4) or b"\0\0\0\0")
        self.slots = [self.slot(i) for i in range(4)]

    def row_of(self, widget):
        """The row of a list the focus is on: the focused widget or the one over it that is a list's item."""
        for _ in range(8):
            if not widget:
                return None
            if self.memory.word(widget + WIDGET_TYPE) == LIST_ITEM:
                datum = self.memory.word(widget + ITEM_DATUM)
                return None if datum in (None, 0xffffffff) else datum & 0xffff
            widget = self.memory.word(widget + WIDGET_PARENT)
        return None

    def slot(self, index):
        """A signed-in player's settings that this file changes: (look speed, look inverted, vibration bit), or None."""
        m = self.memory
        base = m.at(SLOTS) + SLOT_SIZE * index
        flags = m.word(base)
        if flags is None or not flags & SIGNED_IN:
            return None
        bits = m.word(base + SLOT_SETTINGS + SETTING_FLAGS) or 0
        return (m.word(base + SLOT_SETTINGS + SETTING_LOOK, "<B"), bits & 1, bits >> 1 & 1)

    def sticks(self, pad):
        """What the game last read of a gamepad's two sticks."""
        raw = self.memory.bytes(self.memory.at(INPUT) + INPUT_STATES + INPUT_STATE_SIZE * pad + INPUT_STATE_SIZE - 8, 8)
        return struct.unpack("<4h", raw) if raw else None

    def sounds(self):
        """(buffers playing and heard, of them looping, streams with sound waiting, of them paused, all buffers, all streams)"""
        m, device, place = self.memory, self.memory.at(SOUND), self.memory.sound
        heard = looping = waiting = held = buffers = streams = 0
        voice = m.word(device + place["buffers"])
        while voice and buffers < 2000:
            buffers += 1
            raw = m.bytes(voice + place["playing"], 12)
            gain = m.word(voice + place["gain"], "<d")
            if raw and gain is not None:
                playing, paused, loops = struct.unpack("<3i", raw)
                if playing and not paused and gain > 0:
                    heard += 1
                    looping += bool(loops)
            voice = m.word(voice + BUFFER_NEXT)
        voice = m.word(device + place["streams"])
        while voice and streams < 2000:
            streams += 1
            raw = m.bytes(voice + place["packets"], 8)
            if raw:
                count, paused = struct.unpack("<2I", raw)
                waiting += bool(count) and not paused
                held += bool(count) and bool(paused)
            voice = m.word(voice + STREAM_NEXT)
        return heard, looping, waiting, held, buffers, streams

    def top(self):
        """The screen in front: (window, id), or (None, None)."""
        for window, _ in WINDOWS:
            if window in self.screens:
                return window, self.screens[window]
        return None, None

    def seen(self):
        return " ".join("0x%x%s@%s%s" % (number, "/0x%x" % self.dialogs[w] if self.dialogs.get(w) is not None else "", w,
                                         ":%d" % self.rows[w] if self.rows.get(w) is not None else "")
                        for w, number in self.screens.items()) or "-"


def process(pid):
    """A process's own memory (with what is swapped out), files, threads, mappings and processor seconds."""
    try:
        d = {}
        with open("/proc/%d/status" % pid) as f:
            for line in f:
                key, _, value = line.partition(":")
                d[key] = (value.split() or ["0"])[0]
        with open("/proc/%d/stat" % pid) as f:
            stat = f.read().rsplit(")", 1)[1].split()
        with open("/proc/%d/maps" % pid) as f:
            maps = sum(1 for _ in f)
        return [int(d["RssAnon"]) + int(d.get("VmSwap", 0)), len(os.listdir("/proc/%d/fd" % pid)), int(d["Threads"]),
                maps, (int(stat[11]) + int(stat[12])) // 100]
    except (OSError, KeyError, IndexError, ValueError):
        return ["-"] * 5


def pieces(pid):
    """A 32-bit program's addresses as it holds them now: [(start, end, access, file or "")], in order, below 4 GB."""
    got = []
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                part = line.split(None, 5)
                start, end = (int(x, 16) for x in part[0].split("-"))
                if start < 2 ** 32:
                    got.append((start, end, part[1], part[5].strip() if len(part) > 5 else ""))
    except (OSError, ValueError):
        pass
    return got


def room(got):
    """(MB of addresses taken, MB of the largest free piece) of pieces()."""
    end = hole = taken = 0
    for start, stop, _, _ in got:
        hole, end, taken = max(hole, start - end), max(end, stop), taken + stop - start
    return taken >> 20, max(hole, 2 ** 32 - end) >> 20


SIZES = ((64 << 10, "to 64 KB"), (1 << 20, "to 1 MB"), (4 << 20, "to 4 MB"), (32 << 20, "to 32 MB"), (1 << 32, "more"))


def kinds(got):
    """The pieces by what holds them: {(kind, size): (count, bytes)}. A file is told by its kind alone, never by its name."""
    out = {}
    for start, stop, access, name in got:
        if name.startswith("["):
            kind = "the first heap" if name == "[heap]" else "the stack and the system's own"
        elif name:
            kind = "libraries and programs" if name.split(".so")[0] != name or name.endswith((".dll", ".exe", ".elf", ".drv", ".sys")) \
                else "shared memory" if name.startswith(("/dev/shm", "/memfd:", "/SYSV")) else "other files"
        else:
            kind = "code made at run time" if "x" in access else "held, not used" if access.startswith("---") else "memory"
        size = next(word for most, word in SIZES if stop - start <= most)
        count, total = out.get((kind, size), (0, 0))
        out[kind, size] = count + 1, total + stop - start
    return out


class GaveUp(Exception):
    """A step did not come: the plan goes back to the main menu and on."""


class Player:
    """The person at the gamepads. The plans are written as generators: every yield is one look at the game."""

    def __init__(self, game, pad_file, folder, seconds):
        self.game, self.pad_file, self.folder, self.length = game, pad_file, folder, seconds
        os.makedirs(os.path.join(folder, "pictures"), exist_ok=True)
        self.events = open(os.path.join(folder, "events.tsv"), "w")
        self.stops = open(os.path.join(folder, "stops.tsv"), "w")
        self.rooms = open(os.path.join(folder, "room.tsv"), "w")
        self.rooms.write("second\tutc\taddresses MB\tlargest free piece MB\tpieces\tload\n")
        self.holds = open(os.path.join(folder, "holds.tsv"), "w")
        self.holds.write("second\twhat holds the addresses\tsize of a piece\tpieces\tMB\n")
        self.room_at, self.holds_at = -99.0, -999.0
        self.events.write("second\tutc\twhat\tmap\ttick\tstate\tscreens\n")
        self.stops.write("second\tutc\tlap\tplace\tmap\ttick\tticks a second\tbuffers heard\tlooping\tstreams\theld\t"
                         "buffers\tstreams made\town memory KB\tfiles\tthreads\tmappings\tprocessor s\tload\t"
                         "settings\tpicture\taddresses MB\tlargest free piece MB\n")
        self.now, self.lap, self.lost, self.presses, self.said = 0.0, 0, 0, 0, None
        self.answers, self.expect, self.history = [], {}, []
        self.pictures = 0
        self.known = set()          # the pads whose player has a profile of its own by now

    # ---- what it writes
    def note(self, what):
        g = self.game
        self.events.write("%.1f\t%s\t%s\t%s\t%s\t%s\t%s\n" % (self.now, time.strftime("%H:%M:%S", time.gmtime()), what,
                                                            g.map or "-", g.tick, g.state, g.seen()))
        self.events.flush()

    def measure_room(self):
        """The addresses every ten seconds, and what holds them every two minutes and whenever little is left."""
        got = pieces(getattr(getattr(self.game, "memory", None), "pid", -1))
        if not got:
            return
        taken, free = room(got)
        self.room_at = self.now
        self.rooms.write("%.0f\t%s\t%d\t%d\t%d\t%s\n" % (self.now, time.strftime("%H:%M:%S", time.gmtime()), taken, free, len(got),
                                                        open("/proc/loadavg").read().split()[0]))
        self.rooms.flush()
        if self.now - self.holds_at >= (30 if free < 200 else 120):
            self.holds_at = self.now
            for (kind, size), (count, total) in sorted(kinds(got).items(), key=lambda k: -k[1][1]):
                self.holds.write("%.0f\t%s\t%s\t%d\t%.1f\n" % (self.now, kind, size, count, total / 2.0 ** 20))
            self.holds.flush()

    def look(self, now):
        self.now = now
        if now - self.room_at >= 10:
            self.measure_room()
        self.game.look()
        self.history = [h for h in self.history if h[0] > now - 12] + [(now, self.game.tick or 0, self.game.map)]
        word = (self.game.seen(), self.game.state, self.game.map, self.game.paused, tuple(self.game.pads),
                tuple(self.game.asked), tuple(self.game.slots))
        if word != self.said:
            old, self.said = self.said, word
            more = [] if old is None else ["%s %s" % (name, new) for name, new, was in zip(
                ("paused", "pads", "asked back", "settings"), word[3:], old[3:]) if new != was]
            self.note("see" + (": " + ", ".join(more) if more else ""))

    def rate(self):
        run = [h for h in self.history if h[2] == self.game.map]
        if len(run) < 2 or run[-1][0] - run[0][0] < 3 or run[-1][1] < run[0][1]:
            return "-"
        return "%.1f" % ((run[-1][1] - run[0][1]) / (run[-1][0] - run[0][0]))

    def stop(self, place):
        """One of the places measured each time round."""
        g, picture = self.game, "-"
        frame = os.environ.get("HALO2_PORT_FRAME_FILE")
        if frame and os.path.exists(frame):
            self.pictures += 1
            picture = "%03d-%s" % (self.pictures, place.replace(" ", "-"))
            try:
                shutil.copyfile(frame, os.path.join(self.folder, "pictures", picture + ".bmp"))
            except OSError:
                picture = "-"
        self.stops.write("\t".join(str(v) for v in [
            "%.0f" % self.now, time.strftime("%H:%M:%S", time.gmtime()), self.lap, place, g.map or "-", g.tick,
            self.rate()] + list(g.sounds()) + process(g.memory.pid) + [open("/proc/loadavg").read().split()[0],
            " ".join("-" if s is None else "%s/%s/%s" % s for s in g.slots), picture] + list(room(pieces(g.memory.pid)))) + "\n")
        self.stops.flush()

    # ---- what it does
    def say(self, *lines):
        if HANDS:
            HANDS.do(*lines)
        else:
            with open(self.pad_file, "a") as f:
                f.write("".join(line + "\n" for line in lines))
        self.note("does " + ", ".join(lines))

    def tap(self, button, pad=1):
        self.presses += 1
        self.say("+0 %stap %s" % ("pad %d " % pad if pad > 1 else "", button))

    def wait(self, seconds):
        end = self.now + seconds
        while self.now < end:
            yield

    def until(self, true, seconds):
        end = self.now + seconds
        while not true():
            if self.now >= end:
                return False
            yield
        return True

    def shows(self, *ids):
        return any(number in ids for number in self.game.screens.values())

    def press(self, button, ids, pad=1, seconds=12, tries=3, what=None, gone=None):
        """Presses until one of the screens IDS shows (and GONE, one that stood before it, no longer does); a press with no
        answer is made again and counted as lost."""
        ids = ids if isinstance(ids, tuple) else (ids,)
        for turn in range(tries):
            began = self.now
            before = self.game.seen()
            self.tap(button, pad)
            if (yield from self.until(lambda: self.shows(*ids) and not self.shows(gone), seconds)):
                self.answers.append((self.now, self.now - began))
                yield from self.wait(1.5)
                return
            if self.game.seen() == before:
                self.lost += 1
                self.note("LOST press %d of %s on pad %d" % (turn + 1, button, pad))
        raise GaveUp("%s: %s did not come after %s" % (what or "press", "/".join("0x%x" % i for i in ids), button))

    def row(self, target, pad=1, window=None, most=14):
        """Moves the focus of the list in front to the row TARGET, and sees that it stays: where a picture takes long, a tap can go
        two rows, the second one a moment later."""
        for _ in range(most):
            where = window or self.game.top()[0]
            row = self.game.rows.get(where)
            if row == target:
                yield from self.wait(0.8)
                if self.game.rows.get(where) == target:
                    return
                continue
            if row is None:
                yield from self.wait(1)
                continue
            self.tap("dpad-down" if row < target else "dpad-up", pad)
            yield from self.until(lambda: self.game.rows.get(where) != row, 4)
        raise GaveUp("row %d never had the focus" % target)

    def onto(self, target):
        """The focus on the row TARGET if it can be had, each step checked: a tap can go unread, and a long one can go two rows."""
        try:
            yield from self.row(target, most=8)
        except GaveUp:
            pass
        yield from self.wait(1)

    def choose(self, target, ids, **more):
        yield from self.row(target)
        yield from self.press("a-button", ids, **more)

    def to_menu(self):
        """Back to the main menu from wherever it is, as a player would find the way."""
        end = self.now + 240
        while self.now < end:
            g = self.game
            window, number = g.top()
            if number == MAIN and g.state == MENU:
                yield from self.wait(2)
                return
            if g.state in (CAMPAIGN, SHARED):
                pause = PAUSE if g.state == CAMPAIGN else SHARED_PAUSE
                if number in DIALOGS and g.dialogs.get(window) is not None and 0x1c <= g.dialogs[window] <= 0x1f:
                    self.tap("a-button", g.dialogs[window] - 0x1b)
                elif number in DIALOGS:
                    yield from self.onto(0)
                    self.tap("a-button")
                elif self.shows(pause):
                    yield from self.onto(PAUSE_LAST[pause])
                    self.tap("a-button")
                elif g.scene and g.state == CAMPAIGN:
                    self.say("+0 press a-button 1")
                else:
                    self.tap("start-button")
            elif number == TITLE or number == KEYBOARD:
                self.tap("start-button")
            elif number == PROFILES or number == OK:
                self.tap("a-button")
            elif number is not None:
                for pad in (3, 2, 1):       # (whoever the screen belongs to)
                    if pad == 1 or g.slots[pad - 1] is not None:
                        self.tap("b-button", pad)
                        yield from self.wait(3)
                        if g.top() != (window, number):
                            break
            yield from self.wait(4)
        self.note("STUCK on the way to the main menu")
        raise GaveUp("no way back to the main menu")

    # ---- the parts of an evening
    def start(self):
        if not (yield from self.until(lambda: self.shows(TITLE), 120)):
            raise GaveUp("no title screen")
        yield from self.wait(8)
        # the title comes in slowly and takes no start until then (at tick 158 one goes unread, from 215 on they are read)
        yield from self.until(lambda: self.game.tick >= 215, 60)
        self.stop("title")
        yield from self.press("start-button", (PROFILES, MAIN))
        yield from self.press("a-button", (KEYBOARD, MAIN))
        if self.shows(KEYBOARD):
            yield from self.press("start-button", (MAIN,), seconds=25)
        if self.game.slots and not self.game.slots[0]:
            self.note("FAULT the first gamepad is not player one: the window's keyboard has the first port")
        self.known.add(1)

    def main_row(self, target, ids, **more):
        """A on the main menu's row: 0 the campaign, 2 split screen, -1 the last one (the settings)."""
        yield from self.row(0)
        if target < 0:
            self.tap("dpad-up")
            yield from self.until(lambda: self.game.rows.get(self.game.top()[0]) != 0, 5)
        else:
            yield from self.row(target)
        yield from self.press("a-button", ids, **more)

    def settings(self, look=1, invert=False, shake=False):
        """The first player's look speed moved LOOK rows, the inversion and the vibration turned round when asked."""
        before = self.game.slots[0]
        yield from self.main_row(-1, SETTINGS)
        yield from self.choose(0, PROFILE_LIST)
        yield from self.press("a-button", PROFILE_ACTIONS)
        yield from self.choose(0, EDIT)
        yield from self.choose(0, CONTROLLER)
        for wanted, item, page in ((look, 2, LOOK_SPEED), (invert, 3, LOOK_INVERT), (shake, 5, VIBRATION)):
            if not wanted:
                continue
            yield from self.choose(item, page)
            row = self.game.rows.get(self.game.top()[0])
            step = (1 if row in (0, None) else -1) if page != LOOK_SPEED else look
            self.tap("dpad-down" if step > 0 else "dpad-up")
            yield from self.wait(2)
            if page == LOOK_SPEED:
                self.stop("look speed page")
            self.tap("a-button")
            if not (yield from self.until(lambda: self.shows(CONTROLLER), 5)):
                yield from self.press("b-button", CONTROLLER)
            yield from self.wait(1.5)
        for screen in (EDIT, PROFILE_LIST, SETTINGS, MAIN):
            yield from self.press("b-button", (screen,) if screen != PROFILE_LIST else (PROFILE_LIST, PROFILE_ACTIONS), seconds=20)
            if self.shows(PROFILE_ACTIONS):
                yield from self.press("b-button", PROFILE_LIST)
        after = self.game.slots[0]
        self.note("SETTINGS of player 1 were %s, are %s" % (before, after))
        if after == before:
            self.note("FAULT the settings did not change")
        self.expect[1] = after

    def check_settings(self, where):
        """The settings a player saved must still be the ones in use."""
        for pad, wanted in self.expect.items():
            if self.game.slots[pad - 1] is not None and self.game.slots[pad - 1] != wanted:
                self.note("FAULT player %d's settings forgotten %s: %s, were %s" % (pad, where, self.game.slots[pad - 1], wanted))

    def join(self, pad, back):
        """A gamepad's player signs in on the sign-in screen or in the lobby (BACK, the screen it comes back to)."""
        if not self.game.pads[pad - 1]:
            self.say("+0 pad %d plug" % pad)
            if not (yield from self.until(lambda: self.game.pads[pad - 1], 10)):
                raise GaveUp("the game never saw gamepad %d come" % pad)
            yield from self.wait(2)
        yield from self.press("a-button", PROFILES, pad)
        if pad not in self.known and back == SIGN_IN:
            yield from self.row(0, pad)
        for _ in range(3):          # (BACK stands behind the list of players all the while: the list must go, or the keyboard come)
            self.tap("a-button", pad)
            if (yield from self.until(lambda: self.shows(KEYBOARD) or not self.shows(PROFILES), 12)):
                break
        yield from self.wait(1.5)
        if self.shows(KEYBOARD):
            yield from self.press("start-button", (EDIT, back), pad, seconds=25, gone=KEYBOARD)
            if self.shows(EDIT):
                yield from self.press("b-button", back, pad)
        self.known.add(pad)
        if not (yield from self.until(lambda: self.game.slots[pad - 1] is not None, 5)):
            self.note("FAULT gamepad %d's player is not signed in" % pad)
        self.expect.setdefault(pad, self.game.slots[pad - 1])

    def leave_lobby(self, pad):
        """A player beside others leaves the lobby: its B signs it out."""
        yield from self.wait(1)
        self.tap("b-button", pad)
        if not (yield from self.until(lambda: self.game.slots[pad - 1] is None, 15)):
            raise GaveUp("player %d did not leave the lobby" % pad)
        yield from self.until(lambda: self.shows(LOBBY), 15)
        yield from self.wait(2)

    def pick(self, row, page, step):
        """The lobby's settings: the map (ROW 0) or the game type (ROW 1) moved STEP rows on."""
        yield from self.sideways("dpad-right")
        yield from self.press("a-button", SQUAD)
        yield from self.choose(row, page)
        old = self.game.rows.get(self.game.top()[0])
        for _ in range(abs(step)):
            where = self.game.rows.get(self.game.top()[0])
            for _ in range(3):          # (a tap can go unread on a slow machine)
                self.tap("dpad-down" if step > 0 else "dpad-up")
                if (yield from self.until(lambda: self.game.rows.get(self.game.top()[0]) != where, 4)):
                    break
            yield from self.wait(1)
        self.note("PICK row %s, was on %s" % (self.game.rows.get(self.game.top()[0]), old))
        # (the lobby is there behind the list all the while: the list must be gone)
        yield from self.press("a-button", (LOBBY, VARIANTS), seconds=20, gone=page)
        yield from self.wait(2)             # (the lobby is in front for a moment before a type's variants come)
        if self.shows(VARIANTS):
            yield from self.press("a-button", LOBBY, seconds=20)
        yield from self.wait(2)
        yield from self.sideways("dpad-left")

    def sideways(self, button):
        """A step between the lobby's two buttons. No reading shows it, so the game is given half a second of its own time for it: on a
        slow machine it can stand still for longer than the script waits."""
        tick = self.game.tick or 0
        self.tap(button)
        yield from self.wait(1.5)
        yield from self.until(lambda: (self.game.tick or 0) >= tick + 15, 30)

    def walk(self, seconds, pads, fire=True):
        """Walks and looks about with every gamepad in PADS, and checks that the game reads each stick."""
        end, turn = self.now + seconds, 0
        moves = [(0, 1, 0, 0), (0, 1, .6, 0), (.7, .7, -.4, .1), (0, -1, 0, 0), (-1, 0, .8, -.1), (0, 1, 0, .1)]
        while self.now < end and self.game.state != MENU:
            # (a line's time counts from the line before it, so every stick comes before the first press)
            sticks, presses = [], []
            for pad in pads:
                x, y, u, v = moves[(turn + pad) % len(moves)]
                word = "pad %d " % pad if pad > 1 else ""
                sticks += ["+0 %sstick left %s %s" % (word, x, y), "+0 %sstick right %s %s" % (word, u, v)]
                if turn % 3 and (fire or turn % 3 == 2):
                    presses.append("+%d %spress %s" % (not presses, word, "right-trigger 1" if turn % 3 == 1 else "a-button 0.4"))
            self.say(*(sticks + presses))
            yield from self.wait(1)
            tick = self.game.tick
            yield from self.wait(2)
            for pad in pads:
                x, y, _, _ = moves[(turn + pad) % len(moves)]
                got = self.game.sticks(pad - 1)
                if self.game.pads[pad - 1] and got and not (abs(got[0] - x * 32767) < 6000 and abs(got[1] - y * 32767) < 6000):
                    if (self.game.tick or 0) - (tick or 0) < 10:
                        self.note("STILL: hardly a game tick for 2 seconds, so the sticks are not read either")
                    else:
                        self.note("FAULT gamepad %d's stick reads %s where it is at %s %s" % (pad, got[:2], x, y))
            yield from self.wait(1)
            turn += 1
        self.say(*["+0 %srelease" % ("pad %d " % pad if pad > 1 else "") for pad in pads])
        yield from self.wait(1)

    def shared_game(self, pads, seconds, place):
        """The lobby's start, a game of SECONDS, its end by the first player and the way back to the lobby."""
        if not (yield from self.until(lambda: self.shows(LOBBY), 10)):
            raise GaveUp("not in the lobby")
        yield from self.row(0) if self.game.rows.get(self.game.top()[0]) is not None else self.wait(0)
        self.tap("a-button")
        if not (yield from self.until(lambda: self.game.state == SHARED and (self.game.tick or 0) > 0, 240)):
            raise GaveUp("the split screen game did not start")
        self.note("GAME with players %s on map %s" % (pads, self.game.map))
        yield from self.wait(12)
        self.stop(place + " start")
        yield from self.walk(seconds, pads)
        self.check_settings("in the split screen game")
        self.stop(place + " end")
        for pad in pads[1:]:        # each player's own pause screen, and back
            window = "5.%d" % (pad - 1)
            self.tap("start-button", pad)
            if (yield from self.until(lambda: self.game.screens.get(window) == SHARED_PAUSE, 8)):
                yield from self.wait(1.5)
                if pad == pads[-1]:
                    self.stop(place + " pause of player %d" % pad)
                self.tap("b-button", pad)
                yield from self.until(lambda: window not in self.game.screens, 8)
            elif self.game.state == SHARED:
                self.note("FAULT player %d's start opened no pause screen" % pad)
        yield from self.end_shared()

    def end_shared(self):
        for _ in range(4):
            if self.game.state != SHARED:
                break
            self.tap("start-button")
            if not (yield from self.until(lambda: self.shows(SHARED_PAUSE), 8)):
                continue
            yield from self.wait(1.5)
            yield from self.onto(PAUSE_LAST[SHARED_PAUSE])
            self.tap("a-button")
            if (yield from self.until(lambda: self.shows(CHOICE), 8)):
                yield from self.wait(1)
                yield from self.onto(0)
                self.tap("a-button")
                yield from self.until(lambda: self.game.state != SHARED, 25)
        if not (yield from self.until(lambda: self.shows(STATISTICS, LOBBY), 60)):
            raise GaveUp("no statistics after the game")
        yield from self.wait(6)
        self.stop("statistics")
        for _ in range(4):
            if self.shows(LOBBY):
                break
            self.tap("b-button")
            yield from self.until(lambda: self.shows(LOBBY), 12)
        else:
            raise GaveUp("no lobby after the statistics")
        yield from self.wait(5)

    def split_screen(self, lap, seconds):
        """Two players, another map and type for the second round, and another second player."""
        yield from self.main_row(2, SIGN_IN)
        yield from self.wait(2)
        first, second = (2, 3) if lap % 2 else (3, 2)
        yield from self.join(first, SIGN_IN)
        yield from self.press("a-button", LOBBY, seconds=25)
        yield from self.wait(4)
        self.stop("lobby")
        yield from self.shared_game([1, first], seconds, "split screen one")
        self.stop("lobby after")
        yield from self.leave_lobby(first)
        yield from self.join(second, LOBBY) if second in self.known else self.join_new(second)
        yield from self.pick(0, MAPS, 1)
        yield from self.pick(1, TYPES, 1 if lap % 2 else -1)
        yield from self.shared_game([1, second], seconds, "split screen two")
        yield from self.leave_lobby(second)
        yield from self.press("b-button", SIGN_IN, seconds=25)
        yield from self.press("b-button", MAIN, seconds=25)

    def join_new(self, pad):
        """A player with no profile yet makes one on the sign-in screen: the lobby offers none."""
        yield from self.press("b-button", SIGN_IN, seconds=25)
        yield from self.join(pad, SIGN_IN)
        yield from self.press("a-button", LOBBY, seconds=25)
        yield from self.wait(3)

    def campaign(self, new, seconds, difficulty=None):
        """The campaign begun or continued, played for SECONDS, saved and left."""
        saved = getattr(self, "saved", None)
        yield from self.main_row(0, CAMPAIGN_MENU)
        self.stop("campaign menu")
        if new:
            rows = 1 if saved is not None else 0
            yield from self.choose(rows, (LEVELS, DIFFICULTY))
            if self.shows(LEVELS):
                yield from self.press("a-button", DIFFICULTY)
            self.tap("a-button")
        else:
            yield from self.row(0)
            self.tap("a-button")
        begin = self.now
        while self.game.state != CAMPAIGN:
            if self.now > begin + 300:
                raise GaveUp("the campaign did not start")
            if self.now > begin + 20 and self.shows(CAMPAIGN_WAIT, DIFFICULTY):
                self.tap("a-button")
                yield from self.wait(6)
            yield
        yield from self.until(lambda: self.game.tick, 20)       # (0 until a saved level is read back)
        came = self.game.map, self.game.tick
        if not new:
            self.note("CONTINUED on map %s at tick %s, left on %s" % (came[0], came[1], saved))
            if saved and came[0] != saved[0]:
                self.note("FAULT the campaign did not go on where it was left")
        # (a new campaign's level stands at its first ticks for a while before its scene begins)
        yield from self.until(lambda: self.game.scene or (self.game.tick or 0) >= 60 or not new, 90)
        # a scene that plays: A skips it, once the level after it is copied to the cache drives
        yield from self.skip_scene()
        yield from self.wait(8)
        self.check_settings("in the campaign")
        self.stop("campaign start" if new else "campaign continued")
        yield from self.walk(seconds, [1])
        self.stop("campaign end")
        self.saved = (self.game.map, self.game.tick)
        self.keep()
        yield from self.quit_campaign()

    def skip_scene(self, seconds=600):
        """Presses A while a scene plays; one that never ends is given up, and the evening goes on without it."""
        end = self.now + seconds
        while self.game.state == CAMPAIGN and self.game.scene:
            if self.now >= end:
                raise GaveUp("the scene did not end in %d s" % seconds)
            self.say("+0 press a-button 1")
            yield from self.wait(8)

    def keep(self):
        """What a later session on the same drives must find: plan "again" reads it."""
        with open(os.path.join(self.folder, "kept.tsv"), "w") as f:
            f.write("%s\t%s\t%s\n" % (self.words_of(self.game.slots[0]), self.game.map_key, self.game.tick))

    @staticmethod
    def words_of(slot):
        return "/".join(str(v) for v in slot) if slot else "-"

    def quit_campaign(self):
        for _ in range(5):
            if self.game.state != CAMPAIGN:
                break
            if not self.shows(PAUSE):
                self.tap("start-button")
                if not (yield from self.until(lambda: self.shows(PAUSE), 8)):
                    continue
            yield from self.wait(2)
            self.stop("campaign pause")
            held = self.game.tick
            yield from self.wait(3)
            if self.game.tick != held:
                self.note("FAULT the game goes on behind the pause screen")
            row = self.game.rows.get(self.game.top()[0])
            yield from self.onto(PAUSE_LAST[PAUSE])
            self.note("the pause screen's focus went from %s to %s" % (row, self.game.rows.get(self.game.top()[0])))
            self.tap("a-button")
            if (yield from self.until(lambda: self.shows(CHOICE), 8)):
                yield from self.wait(1)
                yield from self.onto(0)
                self.tap("a-button")
                yield from self.until(lambda: self.game.state != CAMPAIGN, 40)
        if not (yield from self.until(lambda: self.shows(MAIN), 60)):
            raise GaveUp("no main menu after the campaign")
        yield from self.wait(4)

    def rest(self, seconds, place):
        yield from self.wait(seconds)
        self.stop(place)

    def part(self, name, steps):
        """One part of the evening; when a step does not come it is written down and the evening goes on."""
        began, lost = self.now, self.lost
        self.note("BEGIN " + name)
        try:
            yield from steps
            self.note("DONE %s in %.0f s, %d presses lost" % (name, self.now - began, self.lost - lost))
        except GaveUp as e:
            self.stop("gave up " + name)
            self.note("GAVE UP %s: %s" % (name, e))
        try:
            yield from self.to_menu()
        except GaveUp:
            pass

    def evening(self):
        yield from self.part("start", self.start())
        while self.now < self.length:
            self.lap += 1
            lap = self.lap
            yield from self.part("rest", self.rest(25, "main menu"))
            yield from self.part("settings", self.settings(1 if lap % 4 in (1, 2) else -1, True, True))
            yield from self.part("split screen", self.split_screen(lap, 60))
            self.check_settings("after the split screen game")
            yield from self.part("campaign", self.campaign(lap % 4 == 1, 90))
            self.check_settings("after the campaign")
            yield from self.part("rest", self.rest(25, "main menu again"))
            yield from self.part("campaign continued", self.campaign(False, 60))
        yield from self.part("rest", self.rest(25, "main menu at the end"))
        self.note("END %d laps, %d presses, %d lost" % (self.lap, self.presses, self.lost))

    def again(self, before):
        """The game started once more: the player's name need not be made again, and nothing saved is lost."""
        with open(os.path.join(before, "kept.tsv")) as f:
            settings, key, tick = f.read().split("\n")[0].split("\t")
        if not (yield from self.until(lambda: self.shows(TITLE), 120)):
            raise GaveUp("no title screen")
        yield from self.wait(8)
        yield from self.press("start-button", (PROFILES, MAIN))
        yield from self.wait(2)
        self.stop("the saved players")
        self.tap("a-button")
        yield from self.until(lambda: self.shows(KEYBOARD) or not self.shows(PROFILES), 20)
        if self.shows(KEYBOARD):
            self.note("FAULT the list of players begins with a new one: is the saved one lost?")
            yield from self.press("start-button", (MAIN,), seconds=25)
        yield from self.until(lambda: self.shows(MAIN), 20)
        yield from self.wait(3)
        self.stop("main menu, started again")
        now = self.words_of(self.game.slots[0])
        self.note("AGAIN settings %s, left as %s" % (now, settings))
        if now != settings:
            self.note("FAULT the settings are not the ones saved")
        yield from self.main_row(0, CAMPAIGN_MENU)
        self.stop("campaign menu, started again")
        yield from self.row(0)
        self.tap("a-button")
        if not (yield from self.until(lambda: self.game.state == CAMPAIGN, 300)):
            raise GaveUp("the campaign did not go on")
        self.note("AGAIN the campaign from tick %s, left at %s; the same map: %s" % (
            self.game.tick, tick, "not known" if key == "-" else self.game.map_key == key))
        if key not in ("-", self.game.map_key):
            self.note("FAULT the campaign did not go on where it was left")
        yield from self.wait(8)
        self.stop("campaign, started again")
        yield from self.walk(16, [1])
        yield from self.quit_campaign()
        self.note("END")

    def maps(self):
        """The campaign begun and left, then one short split screen game after another, each on the next map of the list:
        what a new map adds and keeps."""
        yield from self.part("start", self.start())
        yield from self.part("campaign", self.campaign(True, 8))
        yield from self.main_row(2, SIGN_IN)
        yield from self.wait(2)
        yield from self.join(2, SIGN_IN)
        yield from self.press("a-button", LOBBY, seconds=25)
        yield from self.wait(4)
        while self.now < self.length:
            self.lap += 1
            yield from self.shared_game([1, 2], 12, "map %d" % self.lap)
            self.stop("lobby after")
            yield from self.pick(0, MAPS, 1)
        self.note("END %d games" % self.lap)

    def party(self, players, minutes=6, games=None):
        """Split screen with PLAYERS gamepads, game after game, each on the next map; one gamepad out for a while half way.
        With GAMES that many, all on one map and no gamepad out."""
        yield from self.part("start", self.start())
        yield from self.main_row(2, SIGN_IN)
        yield from self.wait(2)
        pads = list(range(1, players + 1))
        for pad in pads[1:]:
            yield from self.join(pad, SIGN_IN)
        yield from self.press("a-button", LOBBY, seconds=25)
        yield from self.wait(4)
        pulled = games is not None
        while self.now < self.length and self.lap != games:
            self.lap += 1
            place = "%d players" % players
            self.stop("lobby")
            yield from self.row(0) if self.game.rows.get(self.game.top()[0]) is not None else self.wait(0)
            self.tap("a-button")
            if not (yield from self.until(lambda: self.game.state == SHARED and (self.game.tick or 0) > 0, 240)):
                raise GaveUp("the split screen game did not start")
            self.note("GAME with players %s on map %s" % (pads, self.game.map))
            yield from self.wait(12)
            self.stop(place + " start")
            end = self.now + 60 * minutes
            while self.now < end and self.game.state == SHARED:
                yield from self.walk(50, pads)
                self.check_settings("in the split screen game")
                self.stop(place + " going")
                if not pulled and self.now > self.length / 2.0 and end - self.now > 90:
                    pulled = True
                    yield from self.pull(pads[-2], "game of %d" % players, True, held=30)
                    self.stop(place + " after the pull")
                    self.note("the sticks after it: %s" % [self.game.sticks(pad - 1) for pad in pads])
            self.stop(place + " end")
            yield from self.end_shared()
            for pad in pads:
                if self.game.slots[pad - 1] is None:
                    self.note("FAULT player %d is gone from the lobby after the game" % pad)
            if games is None:
                yield from self.pick(0, MAPS, 1)
        self.stop("lobby")
        self.note("END %d games, %d presses, %d lost" % (self.lap, self.presses, self.lost))

    # ---- the gamepads taken out and put back
    def state_words(self):
        g = self.game
        return "pads %s asked %s paused %s dialogs %s" % ("".join("01"[p] for p in g.pads), "".join(str(a) for a in g.asked),
                                                       g.paused, ["0x%x" % d for d in g.dialogs.values() if d is not None])

    def pull(self, pad, place, asks, held=6, pauses=False):
        """Takes PAD out for HELD seconds, puts it back and presses A when the game asks for it."""
        word = "pad %d " % pad if pad > 1 else ""
        dialog = 0x1b + pad
        shows = lambda: dialog in self.game.dialogs.values()
        tick = self.game.tick
        self.say("+0 %sunplug" % word)
        came = yield from self.until(shows, 10 if asks else held)
        yield from self.wait(held)
        self.note("PULLED pad %d %s: %s, ticks %s to %s" % (pad, place, self.state_words(), tick, self.game.tick))
        self.stop("pulled pad %d %s" % (pad, place))
        if came != asks:
            self.note("FAULT the dialog %s" % ("did not come" if asks else "came unasked"))
        if pauses and asks:
            held_at = self.game.tick
            yield from self.wait(3)
            if self.game.tick != held_at:
                self.note("FAULT the level goes on with its gamepad gone")
        self.say("+0 %splug" % word)
        if not (yield from self.until(lambda: self.game.pads[pad - 1], 10)):
            self.note("FAULT the game did not see gamepad %d come back" % pad)
        yield from self.wait(3)
        self.note("BACK pad %d %s: %s" % (pad, place, self.state_words()))
        if came:
            for turn in range(3):
                self.tap("a-button", pad)
                if (yield from self.until(lambda: not shows(), 8)):
                    break
                self.lost += 1
                self.note("LOST press %d of a-button on pad %d" % (turn + 1, pad))
            else:
                self.note("FAULT the dialog stays after A")
            yield from self.wait(2)
            self.note("ANSWERED pad %d %s: %s" % (pad, place, self.state_words()))

    def quick(self, pad, place):
        """Out and in again between two of the game's looks."""
        word = "pad %d " % pad if pad > 1 else ""
        self.say("+0 %sunplug" % word, "+0.004 %splug" % word)
        yield from self.wait(4)
        self.note("QUICK pad %d %s: %s" % (pad, place, self.state_words()))
        if any(0x1c <= (d or 0) <= 0x1f for d in self.game.dialogs.values()):
            self.tap("a-button", pad)
            yield from self.wait(4)

    def plugs_menus(self):
        yield from self.rest(10, "main menu")
        yield from self.pull(1, "main menu", True)
        yield from self.quick(1, "main menu")
        yield from self.main_row(-1, SETTINGS)
        yield from self.pull(1, "settings", True)
        yield from self.press("b-button", MAIN)
        self.say("+0 pad 2 plug")           # a second gamepad with nobody signed in on it
        yield from self.wait(5)
        self.note("ARRIVED pad 2 in the menus: %s" % self.state_words())
        yield from self.pull(2, "main menu, nobody on it", False)

    def plugs_split(self):
        yield from self.main_row(2, SIGN_IN)
        yield from self.join(2, SIGN_IN)
        yield from self.pull(2, "sign-in", True)
        yield from self.press("a-button", LOBBY, seconds=25)
        yield from self.pull(2, "lobby", True)
        yield from self.pull(1, "lobby", True)
        self.tap("a-button")
        if not (yield from self.until(lambda: self.game.state == SHARED and (self.game.tick or 0) > 0, 240)):
            raise GaveUp("the split screen game did not start")
        yield from self.wait(12)
        self.say("+0 stick left 0 1", "+0 pad 2 stick left 0 1")
        yield from self.wait(2)
        yield from self.pull(2, "split screen game", True)
        self.note("the sticks after it: %s %s" % (self.game.sticks(0), self.game.sticks(1)))
        yield from self.pull(1, "split screen game", True)
        self.say("+0 unplug", "+0 pad 2 unplug")        # both at once
        yield from self.wait(6)
        self.note("BOTH OUT: %s" % self.state_words())
        self.stop("both out")
        self.say("+0 pad 2 plug")          # one is back and answers: the game must go on asking for the other
        yield from self.wait(4)
        self.tap("a-button", 2)
        yield from self.wait(4)
        self.note("ONE BACK, its A pressed: %s" % self.state_words())
        if 0x1c not in self.game.dialogs.values():
            self.note("FAULT nobody is asked for the gamepad still out")
        self.say("+0 plug")
        yield from self.wait(4)
        self.note("BOTH BACK: %s" % self.state_words())
        for _ in range(4):
            asked = [d - 0x1b for d in self.game.dialogs.values() if 0x1c <= (d or 0) <= 0x1f]
            if not asked:
                break
            self.tap("a-button", asked[0])
            yield from self.wait(4)
            self.note("answered pad %d: %s" % (asked[0], self.state_words()))
        self.say("+0 pad 3 plug")
        yield from self.wait(4)
        self.tap("start-button", 3)
        yield from self.wait(4)
        self.note("ARRIVED pad 3 in the split screen game: %s" % self.state_words())
        yield from self.pull(3, "split screen game, nobody on it", False)
        yield from self.quick(2, "split screen game")
        yield from self.walk(16, [1, 2])
        yield from self.end_shared()

    def plugs_level(self):
        yield from self.main_row(0, CAMPAIGN_MENU)
        yield from self.choose(0, (LEVELS, DIFFICULTY))
        if self.shows(LEVELS):
            yield from self.press("a-button", DIFFICULTY)
        self.tap("a-button")
        if not (yield from self.until(lambda: self.game.state == CAMPAIGN, 300)):
            raise GaveUp("the campaign did not start")
        yield from self.wait(15)
        yield from self.pull(1, "opening scene", False)     # (the game's own rule: nothing is asked while a scene plays)
        yield from self.skip_scene()
        yield from self.wait(10)
        yield from self.walk(12, [1])
        self.say("+0 stick left 0 1", "+0 down right-trigger")
        yield from self.wait(2)
        yield from self.pull(1, "level", True, pauses=True)
        yield from self.wait(2)
        self.note("the stick after it: %s" % (self.game.sticks(0),))
        self.stop("level after")
        self.say("+0 pad 2 plug")
        yield from self.wait(5)
        self.tap("start-button", 2)
        yield from self.wait(4)
        self.note("ARRIVED pad 2 in the level: %s" % self.state_words())
        yield from self.pull(2, "level, nobody on it", False)
        self.tap("start-button")
        yield from self.until(lambda: self.shows(PAUSE), 8)
        yield from self.wait(2)
        yield from self.pull(1, "pause screen", True)
        self.note("the pause screen after it: %s" % self.state_words())
        if self.shows(PAUSE):
            self.tap("b-button")
            yield from self.wait(4)
        tick = self.game.tick
        yield from self.wait(4)
        self.note("the level goes on: ticks %s to %s" % (tick, self.game.tick))
        if self.game.tick == tick:
            self.note("FAULT the level stands still after the pause screen")
        yield from self.quick(1, "level")
        yield from self.walk(12, [1])
        yield from self.quit_campaign()

    def plugs(self):
        yield from self.part("start", self.start())
        yield from self.part("plugs in the menus", self.plugs_menus())
        yield from self.part("plugs in split screen", self.plugs_split())
        yield from self.part("plugs in a level", self.plugs_level())
        self.note("END %d presses, %d lost" % (self.presses, self.lost))


    def late(self):
        """The keyboard's player is at the main menu when the first gamepad comes: which player is it?"""
        if not (yield from self.until(lambda: self.shows(MAIN), 120)):
            raise GaveUp("the key script did not reach the main menu")
        yield from self.wait(4)
        self.note("BEFORE the gamepad: %s" % self.state_words())
        self.say("+0 plug")
        yield from self.wait(6)
        self.note("ARRIVED the first gamepad: %s" % self.state_words())
        for button in ("dpad-down", "a-button", "start-button", "b-button"):
            before = self.game.seen()
            self.tap(button)
            yield from self.wait(5)
            self.note("the gamepad's %s: %s to %s" % (button, before, self.game.seen()))
        self.stop("late gamepad")
        for pad in (2, 3, 4):
            self.say("+0 pad %d plug" % pad)
            yield from self.wait(4)
            self.note("ARRIVED gamepad %d: %s" % (pad, self.state_words()))
        self.say("+0 unplug")           # (a place for the fourth, which found none beside the keyboard)
        yield from self.wait(6)
        self.note("GONE the first gamepad: %s" % self.state_words())
        self.note("END")


# ---- the calls of port/link.py --sample-module
PLAYER = {"player": None, "steps": None}


def play(second, memory, words):
    """One look and the next step; MEMORY is made by the caller once the game runs."""
    if PLAYER["player"] is None:
        plan, pad_file, folder = words[:3]
        length = float(words[3]) if len(words) > 3 and plan != "again" else 5400.0
        PLAYER["player"] = player = Player(Game(memory), pad_file, folder, length)
        PLAYER["steps"] = player.again(words[3]) if plan == "again" else {
            "evening": player.evening, "plugs": player.plugs, "late": player.late, "maps": player.maps,
            "four": lambda: player.party(4), "two": lambda: player.party(2),
            "row4": lambda: player.party(4, 1, 10), "row2": lambda: player.party(2, 1, 10)}[plan]()
        player.look(second)
        return
    PLAYER["player"].look(second)
    try:
        next(PLAYER["steps"])
    except StopIteration:
        # the close a person asks for (a run started in the background ignores Ctrl+C);
        # under Wine the run's time limit ends it
        if not PLAYER.get("ended"):
            PLAYER["ended"] = True
            if memory.sound is SOUND_LINUX:
                os.kill(memory.pid, signal.SIGTERM)
    except Exception as e:
        # the run tells it once in its own log and asks again, which ends the
        # game: whoever reads events.tsv must see why the plan stopped there
        PLAYER["player"].note("FAULT the plan ended before its end: %s: %s" % (type(e).__name__, e))
        raise


def sample(view):
    if PLAYER.get("memory") is None:
        found = symbols(os.path.join(str(view.folder), "image-run.elf"))
        PLAYER["memory"] = Memory(view.pid, found)
    play(view.seconds, PLAYER["memory"], view.words)
