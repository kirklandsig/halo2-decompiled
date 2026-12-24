#!/usr/bin/env python3
"""port/longrun/pads.py: gamepads for the runtime's own Linux backend, made without a device: they can be pulled out,
put back and pressed by a program (host/stand_in_pads.c says how).

Pads(folder) keeps the folder HALO2_PORT_INPUT_DIR names; run the game with build(folder)'s library in LD_PRELOAD. do()
takes the lines of the runtime's gamepad script (port/runtime/README.md, "A scripted gamepad"): "+0 pad 2 tap a-button",
"+1 press start-button 0.5", "+0 stick left 0 1", "down", "up", "release", "unplug", "plug". A tap is held 0.12 s, as a
thumb does. A press comes to the game through the backend's thread and its search, with their delays.
"""

import heapq
import os
import pty
import struct
import subprocess
import threading
import time
import tty

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = {"a-button": 0x130, "b-button": 0x131, "x-button": 0x133, "y-button": 0x134, "white-button": 0x136,
        "black-button": 0x137, "back-button": 0x13a, "start-button": 0x13b, "left-thumb": 0x13d, "right-thumb": 0x13e}
AXES = {"dpad-left": (0x10, -1), "dpad-right": (0x10, 1), "dpad-up": (0x11, -1), "dpad-down": (0x11, 1),
        "left-trigger": (2, 255), "right-trigger": (5, 255)}
STICKS = {"left": (0, 1), "right": (3, 4)}
KEY, AXIS, REPORT = 1, 3, 0
# seconds: a gamepad keeps no press for the reader, so on a busy machine, where one frame can take 1 to 3 seconds, a tap
# may begin and end between two of the game's reads (the player presses again); below a second, since the player may
# press the next button after one look at the game
TAP = 0.9
STEP = 0.2              # one step in a list: a longer one is repeated by the game


def build(folder):
    """The library for the 32-bit game, built into FOLDER."""
    library = os.path.join(folder, "stand_in_pads.so")
    subprocess.run(["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1", "-Wall", "-Wextra", "-shared", "-fPIC",
                    os.path.join(HERE, "host", "stand_in_pads.c"), "-o", library, "-ldl"], check=True)
    return library


class Pads:
    def __init__(self, folder):
        self.folder, self.near, self.links, self.count = folder, {}, {}, 0
        self.queue, self.order, self.wake = [], 0, threading.Condition()
        os.makedirs(folder, exist_ok=True)
        threading.Thread(target=self.run, daemon=True).start()

    def plug(self, pad):
        if pad in self.near:
            return
        near, far = pty.openpty()
        tty.setraw(far)
        os.set_blocking(near, False)
        name, made = os.ttyname(far), os.fstat(far).st_ctime_ns
        os.close(far)
        self.count += 1             # a pad put back is another device to the host, with its old address
        with open(os.path.join(self.folder, "who-%s" % os.path.basename(name)), "w") as f:
            f.write("stand-in:%d\n%d %d\n" % (pad, made // 10**9, made % 10**9))
        link = os.path.join(self.folder, "event%d" % (100 + self.count))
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
                            for event in events + ((REPORT, 0, 0),))
            try:
                os.write(self.near[pad], data)
            except OSError:
                pass

    def button(self, pad, name, down):
        if name in KEYS:
            self.send(pad, (KEY, KEYS[name], int(down)))
        else:
            axis, value = AXES[name]
            self.send(pad, (AXIS, axis, value if down else 0))

    def make(self, pad, words):
        action = words[0]
        if action == "plug":
            self.plug(pad)
        elif action == "unplug":
            self.unplug(pad)
        elif action in ("down", "up"):
            self.button(pad, words[1], action == "down")
        elif action == "stick":
            x, y = float(words[2]), float(words[3])
            self.send(pad, (AXIS, STICKS[words[1]][0], int(x * 32767)), (AXIS, STICKS[words[1]][1], int(-y * 32767)))
        elif action == "release":
            self.send(pad, *([(KEY, code, 0) for code in KEYS.values()] + [(AXIS, code, 0) for code in (0, 1, 2, 3, 4, 5, 0x10, 0x11)]))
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
                steps = [(at, words)]
                if words[0] in ("tap", "press"):
                    hold = float(words[2]) if len(words) > 2 else 0.5
                    if words[0] == "tap":
                        hold = STEP if words[1].startswith("dpad") else TAP
                    steps = [(at, ["down", words[1]]), (at + hold, ["up", words[1]])]
                for when, what in steps:
                    self.order += 1
                    heapq.heappush(self.queue, (when, self.order, pad, what))
            self.wake.notify()

    def run(self):
        while True:
            with self.wake:
                while not self.queue or self.queue[0][0] > time.monotonic():
                    self.wake.wait(None if not self.queue else max(0.001, self.queue[0][0] - time.monotonic()))
                _, _, pad, what = heapq.heappop(self.queue)
            self.make(pad, what)
