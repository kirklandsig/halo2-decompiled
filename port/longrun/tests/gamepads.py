"""Test pads.py with host/asks_a_gamepad.c, a reader that uses the same device calls as the Linux backend."""

import os
import subprocess
import threading
import time

import pads
from tests.checks import ROOT, check

# Device details, A down and up, left stick X and Y, then the end of the input stream.
SAYS = ["a 1 address stand-in:1 stick 32767", "event 1 304 1", "event 1 304 0",
        "event 3 0 0", "event 3 1 -32767", "ended", ""]


def gamepads(folder):
    """A gamepad's buttons, its end when it is pulled out, and its old address when it is put back."""
    library, asker, place = pads.build(str(folder)), folder / "asks_a_gamepad", folder / "input"
    subprocess.run(["clang", "--target=i686-linux-gnu", "-m32", "-O1", "-Wall", "-Werror",
                    str(ROOT / "port/longrun/host/asks_a_gamepad.c"), "-o", str(asker)], check=True)
    hands = pads.Pads(str(place))
    env = dict(os.environ, LD_PRELOAD=library, HALO2_PORT_INPUT_DIR=str(place))
    first, again = (plugged_and_pulled(hands, asker, env, place) for _ in range(2))
    return held(folder) + stranger(hands, asker, env, place) + \
        check(first == SAYS, "a gamepad's questions, presses and end", first) + \
        check(again == SAYS and not list(place.glob("event*")), "the same gamepad put back", again)


def plugged_and_pulled(hands, asker, env, place):
    """What the program hears of a gamepad from its coming to its end."""
    hands.do("+0 plug")
    end = time.time() + 10
    while time.time() < end and not list(place.glob("event*")):
        time.sleep(0.01)
    p = subprocess.Popen([str(asker), str(sorted(place.glob("event*"))[-1])], env=env, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, text=True)
    lines = [p.stdout.readline().strip()]
    hands.do("+0 tap a-button", "+%g stick left 0 1" % (pads.TAP + 0.1))
    # Wait for the final stick event before unplugging. Unread events disappear with the device.
    while lines[-1] not in (SAYS[4], "ended", ""):
        lines.append(p.stdout.readline().strip())
    hands.do("+0 unplug")
    return lines + p.communicate(timeout=30)[0].split("\n")


def held(folder):
    """A game that reads the gamepad later than a tap or a press lasts, as in a long picture: the release waits for it."""
    bad = 0
    for kind, line in (("tap", "+0 tap dpad-up"), ("press", "+0 press a-button %g" % pads.STEP)):
        hands, made, read = pads.Pads(str(folder / ("held-" + kind))), [], threading.Event()
        hands.make = lambda pad, what, made=made, read=read: made.append((what[0], read.is_set()))
        hands.read = lambda pad, button, read=read: read.is_set()
        hands.do(line)
        time.sleep(pads.STEP + 0.5)
        read.set()
        end = time.time() + 10
        while time.time() < end and len(made) < 2:
            time.sleep(0.01)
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
