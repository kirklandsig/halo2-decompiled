#!/usr/bin/env python3
"""port/longrun/pads.py: gamepads with nobody there, which a program can pull out, put back and press.

The port finds, reads and loses them by its own code for each system: LinuxPads are devices for the Linux program,
WindowsPads a gamepad library for the Windows one. Each class says what the program needs to find them.

do() schedules a subset of the runtime's gamepad commands (port/runtime/docs/gamepad_script.md).
Each line begins with a delay in seconds from the previous line, or from now for the first line.
The leading "+" is optional. Examples include "+0 pad 2 tap a-button", "+1 press start-button 0.5"
and "+0 stick left 0 1". It also accepts down, up, release, unplug and plug.
A tap lasts DIRECTION_TAP_SECONDS on the direction pad and TAP_SECONDS elsewhere. A press lasts for the
given duration or half a second by default. A button that the game has not read by then (Pads.was_read)
stays down for up to UNREAD_SECONDS more.
A press reaches the game through the port's own threads, with their delays.
"""

import heapq
import os
import pty
import struct
import subprocess
import threading
import time
import tty
from typing import NamedTuple, Optional

HERE = os.path.dirname(os.path.abspath(__file__))
# The game reads a gamepad once a frame, and the runtime forgets a press that began and ended in a frame of more than a
# second. A busy machine has such frames.
TAP_SECONDS = 0.9
DIRECTION_TAP_SECONDS = 0.2     # shorter than the menu's 250 ms delay before a repeat
UNREAD_SECONDS = 5              # how much longer a button stays down that the game does not read
DEFAULT_PRESS_SECONDS = 0.5
RELEASE_RETRY_SECONDS = 0.02
FULL_STICK = 32767


class ScheduledAction(NamedTuple):
    """One command of a script, WORDS, for gamepad PAD, to be run at WHEN. Of those due at one time, the one that was queued
    first comes first (ORDER). Only a tap or press can delay its release until RELEASE_DEADLINE. Each delay queues the release
    anew, for a later time."""
    when: float
    order: int
    pad: int
    words: list
    release_deadline: Optional[float] = None


class Pads:
    """The lines of a gamepad script, each step made when its time has come. This is the base of LinuxPads and WindowsPads,
    which make the steps."""

    def __init__(self):
        self.queue, self.order, self.wake = [], 0, threading.Condition()
        self.was_read = lambda pad, button: True    # Assume the game reads each press. Hands checks for the button on any port.
        threading.Thread(target=self.run, daemon=True).start()

    # ---- what each system's gamepads are asked for (PAD: 1 to 4)
    def plug(self, pad):
        raise NotImplementedError

    def unplug(self, pad):
        raise NotImplementedError

    def button(self, pad, name, down):
        raise NotImplementedError

    def stick(self, pad, side, x, y):
        """The stick on SIDE ("left" or "right") at X and Y, -1 to 1, right and up positive."""
        raise NotImplementedError

    def release(self, pad):
        raise NotImplementedError

    def execute_action(self, pad, words):
        """Apply one gamepad command immediately."""
        action = words[0]
        if action in ("down", "up"):
            self.button(pad, words[1], action == "down")
        elif action == "stick":
            self.stick(pad, words[1], float(words[2]), float(words[3]))
        elif action in ("plug", "unplug", "release"):
            getattr(self, action)(pad)
        else:
            raise ValueError(action)

    def do(self, *lines):
        """The lines' steps, each "+TIME" from the line before it (the first from now)."""
        with self.wake:
            at = time.monotonic()
            for line in lines:
                words = line.split()
                at += float(words.pop(0).lstrip("+"))
                pad = 1
                if words[0] == "pad":
                    pad, words = int(words[1]), words[2:]
                if words[0] not in ("press", "tap"):
                    self.queue_action(at, pad, words)
                    continue
                button = words[1]
                if words[0] == "tap":
                    hold = DIRECTION_TAP_SECONDS if button.startswith("dpad") else TAP_SECONDS
                else:
                    hold = float(words[2]) if len(words) > 2 else DEFAULT_PRESS_SECONDS
                release = at + hold
                self.queue_action(at, pad, ["down", button])
                self.queue_action(release, pad, ["up", button], release_deadline=release + UNREAD_SECONDS)
            self.wake.notify()

    def queue_action(self, when, pad, words, release_deadline=None):
        """Queue WORDS for gamepad PAD at time WHEN. The caller must hold the queue's lock."""
        self.order += 1
        heapq.heappush(self.queue, ScheduledAction(when, self.order, pad, words, release_deadline))

    def run(self):
        """The thread that makes each step when its time has come. A release waits a while for a game that has not
        read the press."""
        while True:
            with self.wake:
                while not self.queue or self.queue[0].when > time.monotonic():
                    self.wake.wait(None if not self.queue else max(0.001, self.queue[0].when - time.monotonic()))
                action = heapq.heappop(self.queue)
            now = time.monotonic()
            deadline = action.release_deadline
            if deadline is not None and now < deadline and not self.was_read(action.pad, action.words[1]):
                with self.wake:
                    self.queue_action(now + RELEASE_RETRY_SECONDS, action.pad, action.words, deadline)
            else:
                self.execute_action(action.pad, action.words)


def build(folder):
    """Build the library that LinuxPads need ahead of the C library (LD_PRELOAD) in FOLDER. Return its path."""
    library = os.path.join(folder, "stand_in_pads.so")
    subprocess.run(["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1", "-Wall", "-Wextra", "-shared", "-fPIC",
                    os.path.join(HERE, "host", "stand_in_pads.c"), "-o", library, "-ldl"], check=True)
    return library


class LinuxPads(Pads):
    """Devices for the runtime's Linux code (host/stand_in_pads.c says how): terminal pairs, whose far ends the game opens.
    HALO2_PORT_INPUT_DIR must name FOLDER, and LD_PRELOAD build()'s library.
    KEYS, AXES and STICKS have the kernel's numbers for buttons and axes (linux/input-event-codes.h). AXES also has the value
    of an axis that is pressed. KEY, AXIS and REPORT are the kernel's kinds of events: EV_KEY, EV_ABS and EV_SYN."""
    KEYS = {"a-button": 0x130, "b-button": 0x131, "x-button": 0x133, "y-button": 0x134, "white-button": 0x136,
            "black-button": 0x137, "back-button": 0x13a, "start-button": 0x13b, "left-thumb": 0x13d, "right-thumb": 0x13e}
    AXES = {"dpad-left": (0x10, -1), "dpad-right": (0x10, 1), "dpad-up": (0x11, -1), "dpad-down": (0x11, 1),
            "left-trigger": (2, 255), "right-trigger": (5, 255)}
    STICKS = {"left": (0, 1), "right": (3, 4)}
    AXIS_CODES = sorted({code for pair in STICKS.values() for code in pair} | {code for code, _ in AXES.values()})
    KEY, AXIS, REPORT = 1, 3, 0             # the kinds of event; a report ends the ones that belong together
    FIRST_DEVICE = 101                      # first event number in the test's own input folder

    def __init__(self, folder):
        self.folder, self.plugged = folder, 0
        self.near, self.links = {}, {}      # {pad: its near end}, {pad: the far one's name in FOLDER}
        os.makedirs(folder, exist_ok=True)
        super().__init__()

    def plug(self, pad):
        if pad in self.near:
            return
        near, far = pty.openpty()
        tty.setraw(far)
        os.set_blocking(near, False)
        name, made = os.ttyname(far), os.fstat(far).st_ctime_ns
        os.close(far)
        with open(os.path.join(self.folder, "who-%s" % os.path.basename(name)), "w") as f:
            f.write("stand-in:%d\n%d %d\n" % (pad, made // 10**9, made % 10**9))
        link = os.path.join(self.folder, "event%d" % (self.FIRST_DEVICE + self.plugged))
        self.plugged += 1           # a pad put back is another device to the host, with its old address
        os.symlink(name, link)
        self.near[pad], self.links[pad] = near, link

    def unplug(self, pad):
        if pad in self.near:
            os.unlink(self.links.pop(pad))
            os.close(self.near.pop(pad))

    def send(self, pad, *events):
        if pad in self.near:
            now = time.time()
            data = b"".join(struct.pack("<IIHHi", int(now), int(now % 1 * 1e6), *event)
                            for event in events + ((self.REPORT, 0, 0),))
            try:
                os.write(self.near[pad], data)
            except OSError:
                pass

    def button(self, pad, name, down):
        if name in self.KEYS:
            self.send(pad, (self.KEY, self.KEYS[name], int(down)))
        else:
            axis, value = self.AXES[name]
            self.send(pad, (self.AXIS, axis, value if down else 0))

    def stick(self, pad, side, x, y):
        across, along = self.STICKS[side]
        self.send(pad, (self.AXIS, across, int(x * FULL_STICK)), (self.AXIS, along, int(-y * FULL_STICK)))

    def release(self, pad):
        keys = [(self.KEY, code, 0) for code in self.KEYS.values()]
        axes = [(self.AXIS, code, 0) for code in self.AXIS_CODES]
        self.send(pad, *keys, *axes)


class WindowsPads(Pads):
    """A gamepad library for the runtime's Windows code (host/stand_in_pads_windows.c, built by starts/stand_ins.py), which
    reads the gamepads' states in FILE. HALO2_PORT_GAMEPAD_LIBRARY must name the library, and STAND_IN_PADS the file.
    BITS has the bit of each button in the state that Windows's XInputGetState gives."""
    BITS = {"dpad-up": 0x1, "dpad-down": 0x2, "dpad-left": 0x4, "dpad-right": 0x8, "start-button": 0x10, "back-button": 0x20,
            "left-thumb": 0x40, "right-thumb": 0x80, "white-button": 0x100, "black-button": 0x200, "a-button": 0x1000,
            "b-button": 0x2000, "x-button": 0x4000, "y-button": 0x8000}
    TRIGGERS = ("left-trigger", "right-trigger")
    PLACE = struct.Struct("<IIHBBhhhh")     # whether it is there; the state's number, buttons, triggers and sticks

    class State:
        """What one gamepad's buttons and sticks are at."""

        def __init__(self):
            self.changes, self.down, self.sticks = 0, set(), {"left": (0, 0), "right": (0, 0)}

    def __init__(self, file):
        self.states = {}                      # {pad: State}
        self.file = open(file, "w+b", buffering=0)
        self.file.write(bytes(4 * self.PLACE.size))
        super().__init__()

    def tell(self, pad):
        """Write the gamepad's place in the file in one piece."""
        state, raw = self.states.get(pad), bytes(self.PLACE.size)
        if state:
            state.changes += 1
            sticks = [int(way * FULL_STICK) for side in ("left", "right") for way in state.sticks[side]]
            raw = self.PLACE.pack(1, state.changes, sum(self.BITS.get(name, 0) for name in state.down),
                                  *(255 * (name in state.down) for name in self.TRIGGERS), *sticks)
        os.pwrite(self.file.fileno(), raw, (pad - 1) * self.PLACE.size)

    def plug(self, pad):
        self.states.setdefault(pad, self.State())
        self.tell(pad)

    def unplug(self, pad):
        self.states.pop(pad, None)
        self.tell(pad)

    def button(self, pad, name, down):
        if pad in self.states:
            buttons = self.states[pad].down
            if down:
                buttons.add(name)
            else:
                buttons.discard(name)
            self.tell(pad)

    def stick(self, pad, side, x, y):
        if pad in self.states:
            self.states[pad].sticks[side] = x, y
            self.tell(pad)

    def release(self, pad):
        if pad in self.states:
            self.states[pad].down.clear()
            self.states[pad].sticks = {"left": (0, 0), "right": (0, 0)}
            self.tell(pad)
