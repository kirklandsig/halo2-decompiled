"""port/winplay/live_pad.py: the gamepad played from outside (--pad live), through the stand-in library of pad_library.py.

The library's first gamepad record is found in the run's process, by the library's exports, and written as the script's steps
come due. The steps are noted in the run's lines in the runtime's format, so the report reads both alike.
"""

import struct
import time

from winplay.memory import Watcher
from winplay.pad_library import PAD_BUTTONS, PAD_RECORDS
from winplay.pad_notes import PAD_LINE
from winplay.pad_scripts import PRESS_DEFAULT_HOLD

FIND_EVERY = 0.5                # seconds between two searches of the process for the library
NAMES_MOST = 4096               # the exports of a library that are read at most
PAD_ANALOG = ("a-button", "b-button", "x-button", "y-button", "black-button", "white-button", "left-trigger",
              "right-trigger")  # the game's analog buttons


def pe_exports(read, base):
    """{export: address} of the library mapped at BASE, read through READ(address, size), which gives bytes or None; {} when
    BASE holds none."""
    head = read(base, 0x40)
    at = struct.unpack_from("<I", head, 0x3c)[0] if head and head[:2] == b"MZ" else 0
    pe = read(base + at, 24 + 0x68) if 0x40 <= at < 0x1000 else None
    if not pe or pe[:4] != b"PE\0\0" or struct.unpack_from("<H", pe, 24)[0] != 0x10b:
        return {}
    rva, size = struct.unpack_from("<II", pe, 24 + 0x60)
    table = read(base + rva, 40) if rva and 40 <= size < 0x100000 else None
    if not table:
        return {}
    functions, names, at_functions, at_names, at_ordinals = struct.unpack_from("<5I", table, 20)
    if not 0 < functions <= NAMES_MOST or not 0 < names <= NAMES_MOST:
        return {}
    places, name_places, ordinals = (read(base + a, n) for a, n in (
        (at_functions, 4 * functions), (at_names, 4 * names), (at_ordinals, 2 * names)))
    if places is None or name_places is None or ordinals is None:
        return {}
    places, got = struct.unpack("<%dI" % functions, places), {}
    for name_at, k in zip(struct.unpack("<%dI" % names, name_places), struct.unpack("<%dH" % names, ordinals)):
        if k < functions:
            raw = read(base + name_at, 64) or b""
            got[raw.split(b"\0")[0].decode("ascii", "replace")] = base + places[k]
    return got


def process_regions(pid):
    """The readable mappings of a process: [(start, end)]."""
    got = []
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                parts = line.split(None, 2)
                if len(parts) >= 2 and parts[1][:1] == "r":
                    got.append(tuple(int(x, 16) for x in parts[0].split("-")))
    except (OSError, ValueError):
        pass
    return got


def pad_events(steps):
    """A script's steps in the order they are made: [(script second, order, line, action, words)], a press as a down and an
    up of its own. All times are taken as seconds, all pads as one."""
    got = []
    for s in steps:
        if s["action"] == "press":
            hold = float(s["words"][1]) if len(s["words"]) > 1 else PRESS_DEFAULT_HOLD
            got.append((s["time"], len(got), s["line"], "down", s["words"][:1]))
            got.append((s["time"] + hold, len(got), s["line"], "up", s["words"][:1]))
        else:
            got.append((s["time"], len(got), s["line"], s["action"], list(s["words"])))
    return sorted(got, key=lambda e: e[:2])


class LivePad:
    """The gamepad. LAYOUT: its record's (pad_layout()); EVENTS: the script's steps (pad_events()); LINES: the run's lines."""

    def __init__(self, layout, events, lines):
        self.layout, self.events, self.lines = layout, list(events), lines
        self.done = 0               # how many of the events are made
        self.began = None           # time.time() at the pad's start: when the library was found
        self.found_at = None        # and that as a run second
        self.pid, self.mem, self.address = None, None, None     # the process, its memory, the record's address
        self.looked, self.next_look = set(), 0.0    # regions that hold no such library; when to search again
        self.buttons, self.triggers, self.sticks, self.plugged = 0, [0, 0], [0, 0, 0, 0], True
        self.writes, self.failed, self.problem = 0, 0, None

    @property
    def ready(self):
        return self.address is not None

    def second(self, now=None):
        """The pad's own second."""
        return None if self.began is None else (time.time() if now is None else now) - self.began

    # ---- the record in the process

    def attach(self, pid, now, run_second):
        """Whether the library is found in the process PID; it is searched for now and then."""
        if self.ready:
            return True
        if pid is None or now < self.next_look:
            return False
        self.next_look = now + FIND_EVERY
        if self.mem is None or self.pid != pid:
            try:
                self.mem, self.pid = open("/proc/%d/mem" % pid, "r+b", buffering=0), pid
            except OSError as e:
                self.problem = "/proc/%d/mem cannot be opened for writing (%s)" % (pid, e.strerror)
                return False
        for region in process_regions(pid):
            if region in self.looked:
                continue
            exports = pe_exports(lambda address, size: Watcher._read(self.mem, address, size), region[0])
            if PAD_RECORDS in exports:
                self.address, self.began, self.found_at, self.problem = exports[PAD_RECORDS], now, run_second, None
                self.write({"plugged_in": 1})
                self.write_state()
                return True
            self.looked.add(region)
        return False

    def gone(self):
        """Whether the process has ended: a write that fails then is not counted."""
        try:
            with open("/proc/%d/stat" % self.pid) as f:
                stat = f.read()
            return stat[stat.rindex(")") + 2:][:1] in "ZX"
        except (OSError, ValueError):
            return True

    def write(self, values):
        """Fields of the record that lie beside each other, in one write."""
        fields = self.layout["fields"]
        low = min(fields[n][0] for n in values)
        block = bytearray(max(fields[n][0] + struct.calcsize(fields[n][1]) for n in values) - low)
        for n, v in values.items():
            struct.pack_into(fields[n][1], block, fields[n][0] - low, v)
        try:
            self.mem.seek(self.address + low)
            self.mem.write(bytes(block))
            self.writes += 1
        except (OSError, ValueError, OverflowError):
            if not self.gone():
                self.failed += 1

    def write_state(self):
        """The buttons, triggers and sticks, unless the gamepad is unplugged."""
        if self.plugged:
            self.write(dict(zip(("buttons", "left_trigger", "right_trigger", "left_x", "left_y", "right_x", "right_y"),
                                [self.buttons] + self.triggers + self.sticks)))

    # ---- the steps

    @staticmethod
    def axis(value):
        """A stick's way from -1 to 1 as the record has it."""
        scaled = float(value) * 32767.0
        return int(scaled - 0.5) if scaled < 0 else int(scaled + 0.5)

    def apply(self, action, words):
        """One step made on the state and its note. Only triggers take partial amounts. Tap and focus are noted only."""
        if action in ("down", "up"):
            name, amount = words[0], 0.0 if action == "up" else float(words[1]) if len(words) > 1 else 1.0
            if name in ("left-trigger", "right-trigger"):
                self.triggers[name == "right-trigger"] = int(amount * 255.0 + 0.5)
            else:
                bit = self.layout["bits"][PAD_BUTTONS[name]]
                self.buttons = self.buttons | bit if amount > 0 else self.buttons & ~bit & 0xffff
            part = " %.2f" % amount if action == "down" and name in PAD_ANALOG and amount < 1 else ""
            return "%s %s%s" % (name, action, part)
        if action == "stick":
            k = 0 if words[0] == "left" else 2
            self.sticks[k:k + 2] = self.axis(words[1]), self.axis(words[2])
            return "%s stick %.2f %.2f" % (words[0], float(words[1]), float(words[2]))
        if action == "release":
            self.buttons, self.triggers, self.sticks = 0, [0, 0], [0, 0, 0, 0]
        elif action in ("unplug", "plug"):
            self.plugged = action == "plug"
            self.write({"plugged_in": int(self.plugged)})
        return action

    def make(self, now, line, action, words):
        """One step made, and noted in the run's lines."""
        self.lines.append((now, "%s%.2f s (line %d): %s" % (PAD_LINE, self.second(now), line, self.apply(action, words))))

    def play(self, now, steps):
        """Steps chosen now, [(line, action, words, note)], made at once as one state; their lines."""
        for step in steps:
            self.make(now, *step[:3])
        if steps:
            self.write_state()
        return [step[0] for step in steps]

    def poll(self, now):
        """The script's steps that are due, those of one second as one state."""
        while self.ready and self.done < len(self.events) and self.events[self.done][0] <= self.second(now):
            at = self.events[self.done][0]
            while self.done < len(self.events) and self.events[self.done][0] == at:
                self.make(now, *self.events[self.done][2:])
                self.done += 1
            self.write_state()

    def close(self):
        if self.mem is not None:
            self.mem.close()
            self.mem = None

    def where(self):
        """What the report says of the pad."""
        return {"found at run second": self.found_at, "record address": "0x%x" % self.address if self.ready else None,
                "writes": self.writes, "failed writes": self.failed, "steps made": self.done,
                "steps in the script": len(self.events), "problem": self.problem}
