"""Test pads.py's gamepads. A small program (host/asks_a_gamepad.c) reads the Linux devices with the same calls as the
runtime's Linux code, and the test asks the Windows program's gamepad library as the runtime's Windows code does."""

import ctypes
import os
import struct
import subprocess
import threading
import time
from typing import NamedTuple

import pads
from tests.checks import ROOT, check

# Device details, A down and up, left stick X and Y, then the end of the input stream.
FINAL_STICK_EVENT = "event 3 1 -32767"
SAYS = ["a 1 address stand-in:1 stick 32767", "event 1 304 1", "event 1 304 0",
        "event 3 0 0", FINAL_STICK_EVENT, "ended", ""]


def gamepads(folder):
    """Check Linux gamepad input, disconnection and reuse of the same address.
    Also check that a press waits for a late read, that the reader rejects a
    reused terminal and that the Windows library reports the expected states."""
    library, asker, place = pads.build(str(folder)), folder / "asks_a_gamepad", folder / "input"
    subprocess.run(["clang", "--target=i686-linux-gnu", "-m32", "-O1", "-Wall", "-Werror",
                    str(ROOT / "port/longrun/host/asks_a_gamepad.c"), "-o", str(asker)], check=True)
    hands = pads.LinuxPads(str(place))
    env = dict(os.environ, LD_PRELOAD=library, HALO2_PORT_INPUT_DIR=str(place))
    first, again = (plugged_and_pulled(hands, asker, env, place) for _ in range(2))
    return held() + stranger(hands, asker, env, place) + windows_library(folder) + \
        check(first == SAYS, "a gamepad's questions, presses and end", first) + \
        check(again == SAYS and not list(place.glob("event*")), "the same gamepad put back", again)


POLL_SECONDS, MOST_SECONDS = 0.01, 10


def wait_until(ready):
    """Wait until READY() is true, or for ten seconds. Return whether it is true in the end."""
    end = time.time() + MOST_SECONDS
    while not ready():
        if time.time() >= end:
            return False
        time.sleep(POLL_SECONDS)
    return True


def plugged_and_pulled(hands, asker, env, place):
    """What the program hears of a gamepad from its coming to its end."""
    hands.do("+0 plug")
    if not wait_until(lambda: list(place.glob("event*"))):
        return ["no gamepad came"]
    p = subprocess.Popen([str(asker), str(sorted(place.glob("event*"))[-1])], env=env, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, text=True)
    lines = [p.stdout.readline().strip()]
    hands.do("+0 tap a-button", "+%g stick left 0 1" % (pads.TAP_SECONDS + 0.1))
    # Wait for the final stick event before unplugging. Unread events disappear with the device.
    while lines[-1] not in (FINAL_STICK_EVENT, "ended", ""):
        lines.append(p.stdout.readline().strip())
    hands.do("+0 unplug")
    lines.extend(p.communicate(timeout=30)[0].split("\n"))
    if p.returncode:
        lines.append("reader exited with %d" % p.returncode)
    return lines


def held():
    """A game that reads the gamepad later than a tap or a press lasts, as in a long picture: the release waits for it."""
    bad = 0
    for kind, line in (("tap", "+0 tap dpad-up"), ("press", "+0 press a-button %g" % pads.DIRECTION_TAP_SECONDS)):
        hands, made, read = pads.Pads(), [], threading.Event()
        hands.execute_action = lambda pad, words, made=made, read=read: made.append((words[0], read.is_set()))
        hands.was_read = lambda pad, button, read=read: read.is_set()
        hands.do(line)
        time.sleep(pads.DIRECTION_TAP_SECONDS + 0.5)
        read.set()
        wait_until(lambda: len(made) >= 2)
        bad += check(made == [("down", False), ("up", True)], "a %s is held until the game has read it" % kind, made)
    return bad


def stranger(hands, asker, env, place):
    """Simulate reuse of a terminal number by giving its identity file a mismatched timestamp.
    Check that the reader rejects the terminal."""
    hands.plug(1)
    for file in place.glob("who-*"):
        file.write_text("stand-in:1\n1 1\n")
    p = subprocess.run([str(asker), str(next(place.glob("event*")))], env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    hands.unplug(1)
    return check(p.returncode == 1 and not p.stdout, "a terminal made at another time is no gamepad of ours", p)


WINDOWS_STATE = struct.Struct("<IHBBhhhh")
A_BUTTON_MASK = 0x1000


class ExpectedState(NamedTuple):
    """Windows reports a packet number followed by the buttons, triggers and two sticks."""
    packet: int
    buttons: int = 0
    left_trigger: int = 0
    right_trigger: int = 0
    left_x: int = 0
    left_y: int = 0
    right_x: int = 0
    right_y: int = 0


def windows_library(folder):
    """Build the library's source for this host and check its answers for two gamepads, one of them pulled out again."""
    library = folder / "pads_windows.so"
    subprocess.run(["clang", "-O1", "-shared", "-fPIC", "-Wall", "-Wno-ignored-attributes", "-Werror",
                    str(ROOT / "port/longrun/host/stand_in_pads_windows.c"), "-o", str(library)], check=True)
    ask, hands = ctypes.CDLL(str(library)).stand_in_state, pads.WindowsPads(folder / "pads")

    def state(number):
        raw = ctypes.create_string_buffer(WINDOWS_STATE.size)
        return WINDOWS_STATE.unpack(raw.raw) if ask(ctypes.c_ulong(number), raw) == 0 else None

    pad = 3
    pad_index = pad - 1  # Commands count from one, the library from zero.
    first_invalid_index = 4
    os.environ["STAND_IN_PADS"] = str(folder / "pads")
    try:
        hands.execute_action(1, ["plug"])
        for words in (["plug"], ["down", "a-button"], ["down", "right-trigger"], ["stick", "left", "-1", "0.5"]):
            hands.execute_action(pad, words)
        got = [state(number) for number in range(first_invalid_index + 1)]
        hands.execute_action(pad, ["release"])
        still = state(pad_index)
        hands.execute_action(pad, ["unplug"])
        gone = state(pad_index)
    finally:
        del os.environ["STAND_IN_PADS"]
    pressed = ExpectedState(packet=4, buttons=A_BUTTON_MASK, right_trigger=255, left_x=-32767, left_y=16383)
    expected = [ExpectedState(packet=1), None, pressed, None, None]
    return check(got == expected and still == ExpectedState(packet=5) and gone is None,
                 "the gamepads of the Windows program", "%s, %s, %s" % (got, still, gone))
