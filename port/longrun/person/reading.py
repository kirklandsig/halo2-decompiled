"""Read screens, game state, input, player settings and sound from the running game's memory.
Start at Game.look() for the regular reading. Game.held(), Game.sticks() and Game.sounds() read on demand.
Memory provides access to the process. Only Memory.poke writes to it.

Game records use the console's layout. Sound records use the host's layout.
evening_test.py checks offsets against the game headers and port/sound/state.h."""

import hashlib
import os
import re
import struct
import subprocess

from person import screens

MANAGER = "g_window_manager"
# (window, offset of its current screen pointer), in the order top() checks them. For dialogs and submenus
# only the shared slot and slot 0 are checked.
# A window's name is its channel (e_window_channel in include/menus_and_screens/screen_widgets.h) and, where the channel has several
# windows, the slot: 0 to 3 for a controller's own window, 4 for the shared one. "other" is the background.
WINDOWS = [("0", 0x40c), ("1.4", 0x3d4), ("1.0", 0x2f4), ("2", 0x618), ("3.4", 0x2bc), ("3.0", 0x1dc), ("4", 0x450),
           ("5.4", 0x19c), ("5.3", 0x15c), ("5.2", 0x11c), ("5.1", 0xdc), ("5.0", 0x9c), ("other", 0x34)]
FOCUS = 0x2c                    # from a window's current screen pointer to its focus pointer
SCREEN_ID, DIALOG_ID = 0x70, 0x610
WIDGET_TYPE, WIDGET_PARENT, ITEM_DATUM = 0x4, 0x10, 0x70
LIST_ITEM = 2
MAX_WIDGETS_TO_CHECK = 8
OPTIONS, OPTIONS_STATE, OPTIONS_MAP = "g_current_game", 0x8, 0x24
MAP_PATH_BYTES_READ = 80
TIME, TIME_PAUSED, TIME_TICK = "g_game_time_globals", 0x1, 0x8
SCENE, SCENE_PLAYS = "g_cutscene_globals", 0x5
INPUT, INPUT_HANDLES, INPUT_STATES, INPUT_STATE_SIZE = "g_input_globals", 0x14, 0x24, 0x48
INPUT_FRAMES = 0x10             # One down count per button. Analog counts use the previous pressure.
STICKS = struct.Struct("<4h")   # Both pairs of stick coordinates end the input record.
BUTTONS = ("a-button", "b-button", "x-button", "y-button", "black-button", "white-button",
           "left-trigger", "right-trigger", "dpad-up", "dpad-down", "dpad-left", "dpad-right",
           "start-button", "back-button", "left-thumb", "right-thumb")
SLOTS, SLOT_SIZE, SLOT_SETTINGS = "g_player_slots", 0xc70, 0x18
ASKED_BACK = 0x3200             # One byte per gamepad after the slots indicates a request to reconnect.
SIGNED_IN = 0x10
SETTING_FLAGS, SETTING_LOOK = 0xfc, 0x102
SOUND = "sound_device"          # Offsets in port/sound/state.h depend on the host compiler.
# In a buffer, playing is followed by paused and looping. In a stream, the packet count is followed by pause.
SOUND_LINUX = {"buffers": 0x104, "streams": 0x108, "gain": 0x18 + 0xa8, "playing": 0x2794, "packets": 0x414}
SOUND_WINDOWS = {"buffers": 0x108, "streams": 0x10c, "gain": 0x18 + 0xa8, "playing": 0x27a8, "packets": 0x41c}
BUFFER_NEXT, STREAM_NEXT = 0x0, 0x4
MAX_VOICES_TO_CHECK = 2000       # Limit each linked list in case it changes while being read.
MENU, CAMPAIGN, SHARED = 3, 1, 2                                          # OPTIONS_STATE values. SHARED means multiplayer.
NAMES = (MANAGER, OPTIONS, TIME, SCENE, INPUT, SLOTS, SOUND)      # (each must be in the image)
# A global of the game in a symbol table: ?name@@type, with one of the signs that port/linker/link_copies.py writes for '@'.
GAME_NAME = re.compile(r"\?(\w+)([@.~#])\2")


def player_window(pad):
    """Return the window key for a gamepad numbered 1 to 4. Window 5.4 is shared."""
    return "5.%d" % (pad - 1)


def front_selection(game):
    """Return the front window, its screen ID and its focused row from one look at the window order."""
    window, screen = game.top()
    return window, screen, game.rows.get(window)


def symbols(image, names=NAMES):
    """Return a dictionary of global names and addresses from the image's symbol table.
    The names to look up default to NAMES."""
    want = set(names)
    got = {}
    for line in subprocess.run(["nm", str(image)], capture_output=True, text=True).stdout.splitlines():
        part = line.split()
        if len(part) == 3:
            of_the_game = GAME_NAME.match(part[2])
            name = of_the_game.group(1) if of_the_game else part[2].lstrip("_")
            if name in want:
                got.setdefault(name, int(part[0], 16))
    lacking = [name for name in names if name not in got]
    if lacking:
        raise SystemExit("port/longrun: the image does not have %s: the game's record has another name now" %
                         ", ".join(lacking))
    return got


class Memory:
    """The running game's memory, read from outside (an ancestor of the process may)."""

    def __init__(self, pid, addresses, slide=0, sound=SOUND_LINUX):
        self.pid, self.addresses, self.slide, self.sound = pid, addresses, slide, sound
        self.file = open("/proc/%d/mem" % pid, "rb", buffering=0)

    def reopen(self):
        """Reopen /proc/PID/mem after the game restarts itself to obtain a required address.
        The old file still refers to the discarded address space."""
        try:
            file = open("/proc/%d/mem" % self.pid, "rb", buffering=0)
        except OSError:
            return                      # the process may have ended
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
    """What the game shows and does now. Buttons, sticks and sounds are read separately from look()."""

    def __init__(self, memory):
        self.memory, self.letters = memory, {}
        self.screens, self.rows, self.dialogs = {}, {}, {}
        self.state = self.tick = self.map = self.map_key = self.paused = self.scene = None
        self.pads, self.asked, self.slots = [], [], []

    def look(self):
        """Read what the player goes by: the screens, the play, the gamepads and who is signed in."""
        self.look_at_screens()
        self.look_at_play()
        m = self.memory
        self.pads = [bool(m.word(m.at(INPUT) + INPUT_HANDLES + 4 * i)) for i in range(4)]
        self.asked = list(m.bytes(m.at(SLOTS) + ASKED_BACK, 4) or b"\0\0\0\0")
        self.slots = [self.slot(i) for i in range(4)]

    def look_at_screens(self):
        """The screen in each window in WINDOWS, the row its focus is on, and what a dialog is about."""
        m = self.memory
        manager = m.at(MANAGER)
        previous_dialogs = self.dialogs
        self.screens, self.rows, self.dialogs = {}, {}, {}
        for window, offset in WINDOWS:
            screen = m.word(manager + offset)
            number = m.word(screen + SCREEN_ID) if screen else None
            if number is None:
                continue
            self.screens[window] = number
            if number in screens.DIALOGS:
                # The dialog ID can briefly read as zero while the game writes it.
                self.dialogs[window] = m.word(screen + DIALOG_ID) or previous_dialogs.get(window)
            self.rows[window] = self.row_of(m.word(manager + offset + FOCUS))

    def letter_for(self, key):
        """Return the map's letter for this session, assigning letters in order of first use."""
        return self.letters.setdefault(key, chr(ord("A") + len(self.letters)))

    def look_at_play(self):
        """What is played, its time and its map."""
        m = self.memory
        self.state = m.pointed(OPTIONS, OPTIONS_STATE)
        if self.state is None:
            m.reopen()
        self.tick = m.pointed(TIME, TIME_TICK, "<i")
        self.paused = m.pointed(TIME, TIME_PAUSED, "<B")
        self.scene = m.pointed(SCENE, SCENE_PLAYS, "<B")
        base = m.word(m.at(OPTIONS))
        name = (m.bytes(base + OPTIONS_MAP, MAP_PATH_BYTES_READ) or b"").split(b"\0")[0] if base else b""
        # The key stays the same across sessions.
        self.map_key = hashlib.sha256(name).hexdigest()[:8] if name else None
        self.map = self.letter_for(self.map_key) if name else None

    def row_of(self, widget):
        """Returns the row in focus, or None if it finds no list item or the item's datum is missing or invalid.
        Starts with the focused widget and takes the first list item on the way up."""
        for _ in range(MAX_WIDGETS_TO_CHECK):
            if not widget:
                return None
            if self.memory.word(widget + WIDGET_TYPE) == LIST_ITEM:
                datum = self.memory.word(widget + ITEM_DATUM)
                return None if datum in (None, 0xffffffff) else datum & 0xffff
            widget = self.memory.word(widget + WIDGET_PARENT)
        return None

    def slot(self, index):
        """Return (look speed, inversion bit, vibration disabled bit) for slot INDEX, or None if signed out."""
        m = self.memory
        base = m.at(SLOTS) + SLOT_SIZE * index
        flags = m.word(base)
        if flags is None or not flags & SIGNED_IN:
            return None
        bits = m.word(base + SLOT_SETTINGS + SETTING_FLAGS) or 0
        return (m.word(base + SLOT_SETTINGS + SETTING_LOOK, "<B"), bits & 1, bits >> 1 & 1)

    def pad_input_address(self, index):
        """Return the address of the input record for gamepad index 0 to 3."""
        return self.memory.at(INPUT) + INPUT_STATES + INPUT_STATE_SIZE * index

    def held(self, port, button):
        """Whether the game counts BUTTON as down on PORT (1 to 4). Analog buttons lag one read."""
        frames = self.pad_input_address(port - 1) + INPUT_FRAMES
        return bool(self.memory.word(frames + BUTTONS.index(button), "<B"))

    def sticks(self, pad):
        """Return the last four stick coordinates, or None. PAD is a slot index from 0 to 3."""
        raw = self.memory.bytes(self.pad_input_address(pad) + INPUT_STATE_SIZE - STICKS.size, STICKS.size)
        return STICKS.unpack(raw) if raw else None

    def sounds(self):
        """Counts sound buffers and streams and reports their activity in stops.tsv order.
        First come playing, unpaused buffers with positive voice gain and how many of them loop.
        Then come unpaused and paused streams with queued packets.
        Last come total buffers and streams, up to 2000 each."""
        m, device, place = self.memory, self.memory.at(SOUND), self.memory.sound
        heard = looping = waiting = held = buffers = streams = 0
        voice = m.word(device + place["buffers"])
        while voice and buffers < MAX_VOICES_TO_CHECK:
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
        while voice and streams < MAX_VOICES_TO_CHECK:
            streams += 1
            raw = m.bytes(voice + place["packets"], 8)
            if raw:
                count, paused = struct.unpack("<2I", raw)
                waiting += bool(count) and not paused
                held += bool(count) and bool(paused)
            voice = m.word(voice + STREAM_NEXT)
        return heard, looping, waiting, held, buffers, streams

    def top(self):
        """The first screen found in WINDOWS order: (window, id), or (None, None)."""
        for window, _ in WINDOWS:
            if window in self.screens:
                return window, self.screens[window]
        return None, None

    def seen(self):
        """Format each screen as screen[/dialog]@window[:row]. Return "-" if none are visible."""
        return " ".join("0x%x%s@%s%s" % (
            number, "/0x%x" % self.dialogs[w] if self.dialogs.get(w) is not None else "", w,
            ":%d" % self.rows[w] if self.rows.get(w) is not None else "")
                        for w, number in self.screens.items()) or "-"
