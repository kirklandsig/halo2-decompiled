"""What the running game shows and does now, read from its memory from outside. Only Memory.poke writes there.

The places are the console's layout; evening_test.py holds them against the game's own headers with the compiler, and the
sound device's against port/sound/state.h for each host."""

import hashlib
import os
import struct
import subprocess

from person import screens

MANAGER = "g_window_manager"            # the window manager; each window's current screen
WINDOWS = [("0", 0x40c), ("1.4", 0x3d4), ("1.0", 0x2f4), ("2", 0x618), ("3.4", 0x2bc), ("3.0", 0x1dc), ("4", 0x450),
           ("5.4", 0x19c), ("5.3", 0x15c), ("5.2", 0x11c), ("5.1", 0xdc), ("5.0", 0x9c), ("other", 0x34)]
FOCUS = 0x2c                    # from a window's current screen to the widget that has its focus
SCREEN_ID, DIALOG_ID = 0x70, 0x610
WIDGET_TYPE, WIDGET_PARENT, ITEM_DATUM = 0x4, 0x10, 0x70
LIST_ITEM = 2
OPTIONS, OPTIONS_STATE, OPTIONS_MAP = "g_current_game", 0x8, 0x24
TIME, TIME_PAUSED, TIME_TICK = "g_game_time_globals", 0x1, 0x8
SCENE, SCENE_PLAYS = "g_cutscene_globals", 0x5
INPUT, INPUT_HANDLES, INPUT_STATES, INPUT_STATE_SIZE = "g_input_globals", 0x14, 0x24, 0x48
INPUT_FRAMES = 0x10             # in a gamepad's state: for how many of the game's reads each button has been down, a byte each
BUTTONS = ("a-button", "b-button", "x-button", "y-button", "black-button", "white-button", "left-trigger", "right-trigger",
           "dpad-up", "dpad-down", "dpad-left", "dpad-right", "start-button", "back-button", "left-thumb", "right-thumb")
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
        raise SystemExit("port/longrun: the image does not have %s: the game's record has another name now" % ", ".join(lacking))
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
            got = os.pread(self.file.fileno(), size, address)
            return got if len(got) == size else None
        except (OSError, ValueError, OverflowError):
            return None

    def poke(self, address, raw):
        """RAW written into the game's memory."""
        with open("/proc/%d/mem" % self.pid, "r+b", buffering=0) as f:
            f.seek(address)
            f.write(raw)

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
        self.state = self.tick = self.map = self.map_key = self.paused = self.scene = None
        self.pads, self.asked, self.slots = [], [], []

    def look(self):
        self.look_at_screens()
        self.look_at_play()
        m = self.memory
        self.pads = [bool(m.word(m.at(INPUT) + INPUT_HANDLES + 4 * i)) for i in range(4)]
        self.asked = list(m.bytes(m.at(SLOTS) + ASKED_BACK, 4) or b"\0\0\0\0")
        self.slots = [self.slot(i) for i in range(4)]

    def look_at_screens(self):
        """The screen in each window, the row its focus is on, and what a dialog is about."""
        m = self.memory
        manager = m.at(MANAGER)
        told, self.screens, self.rows, self.dialogs = self.dialogs, {}, {}, {}
        for window, offset in WINDOWS:
            screen = m.word(manager + offset)
            number = m.word(screen + SCREEN_ID) if screen else None
            if number is None:
                continue
            self.screens[window] = number
            if number in screens.DIALOGS:
                self.dialogs[window] = m.word(screen + DIALOG_ID) or told.get(window)     # (0 at times, as the game writes it)
            self.rows[window] = self.row_of(m.word(manager + offset + FOCUS))

    def look_at_play(self):
        """What is played, its time and its map."""
        m = self.memory
        self.state = m.pointed(OPTIONS, OPTIONS_STATE)
        if self.state is None:
            m.again()
        self.tick = m.pointed(TIME, TIME_TICK, "<i")
        self.paused = m.pointed(TIME, TIME_PAUSED, "<B")
        self.scene = m.pointed(SCENE, SCENE_PLAYS, "<B")
        base = m.word(m.at(OPTIONS))
        name = (m.bytes(base + OPTIONS_MAP, 80) or b"").split(b"\0")[0] if base else b""
        # (the letters go by the order seen; the key is the same in every session)
        self.map_key = hashlib.sha256(name).hexdigest()[:8] if name else None
        self.map = self.letters.setdefault(self.map_key, chr(65 + len(self.letters))) if name else None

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
        """A signed-in player's settings that evening.py changes: (look speed, look inverted, vibration bit), or None."""
        m = self.memory
        base = m.at(SLOTS) + SLOT_SIZE * index
        flags = m.word(base)
        if flags is None or not flags & SIGNED_IN:
            return None
        bits = m.word(base + SLOT_SETTINGS + SETTING_FLAGS) or 0
        return (m.word(base + SLOT_SETTINGS + SETTING_LOOK, "<B"), bits & 1, bits >> 1 & 1)

    def held(self, pad, button):
        """Whether the game's last read of the gamepad PAD (1 to 4) had BUTTON down."""
        frames = self.memory.at(INPUT) + INPUT_STATES + INPUT_STATE_SIZE * (pad - 1) + INPUT_FRAMES
        return bool(self.memory.word(frames + BUTTONS.index(button), "<B"))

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
