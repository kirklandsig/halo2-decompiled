"""Input sequences for keys.py. Each entry gives the input names, script lines and a rule, or None to skip the check.
BY_PAD uses gamepad lines. BOTH_HANDS gives keyboard and gamepad lines separately before the rule."""

from person import screens
from person.body import CROUCH, STRIKE
from rules.keys import (
    acts, changes, drives, gets_in, gets_out, goes, jumps, lights, loads, looks, opens, other_kind,
    puts_down, row, scores, sets_upright, shoots, shuts, slower, stands, swaps, switches, takes_left, throws, zooms)

# ---- with the keyboard and the mouse alone
PAUSED = (screens.PAUSE, screens.SHARED_PAUSE)
FULL = "w"                      # the press that gives the full speed the slow ones are held against
# A walking key is held for 45 of the game's reads ("45r"), at least a second and a half of its own time. By the clock a
# player on a slow machine would hardly set off. The way back undoes a turn.
MOVES = (
    ("w", ["+0 press w 45r"], goes(1, 0)), ("s", ["+0 press s 45r"], goes(-1, 0)),
    ("a", ["+0 press a 45r"], goes(0, 1)), ("d", ["+0 press d 45r"], goes(0, -1)),
    ("lshift w", ["+0 down lshift", "+2r press w 45r", "+60r up lshift"], slower),
    ("mousex", ["+0 mouse -300 0", "+1.5 mouse 0 0"], looks(1, 0)),
    ("mousex", ["+0 mouse 300 0", "+1.5 mouse 0 0"], looks(-1, 0)),
    ("mousey", ["+0 mouse 0 -300", "+1.5 mouse 0 0"], looks(0, 1)),
    ("mousey", ["+0 mouse 0 300", "+1.5 mouse 0 0"], looks(0, -1)),
    ("j", ["+0 press j 0.5"], looks(1, 0)), ("l", ["+0 press l 0.5"], looks(-1, 0)),
    ("i", ["+0 press i 0.4"], looks(0, 1)), ("k", ["+0 press k 0.4"], looks(0, -1)),
    ("space", ["+0 press space 0.4"], jumps),
    ("s", ["+0 press s 24r"], None),    # Back up to make room. The preceding turns make the path uncertain.
    ("lctrl", ["+0 press lctrl 1.5"], acts(CROUCH, "crouch")),
    # The body is down by the 24th read.
    ("c w", ["+0 down c", "+24r press w 45r", "+60r up c"], slower))
ARMS = (
    ("mouseleft", ["+0 press mouseleft 0.6"], loads("right", False)), ("r", ["+0 press r 0.3"], loads("right", True)),
    ("mouseleft", ["+0 press mouseleft 0.6"], loads("right", False)), ("e", ["+0 press e 0.3"], loads("right", True)),
    ("z", ["+0 press z 0.3"], zooms), ("z", ["+0 press z 0.3"], zooms),
    ("mousemiddle", ["+0 press mousemiddle 0.3"], zooms), ("mousemiddle", ["+0 press mousemiddle 0.3"], zooms),
    ("q", ["+0 press q 1"], acts(STRIKE, "strike")), ("mouseright", ["+0 press mouseright 0.3"], throws))
TWO_CARRIED = (
    ("1", ["+0 press 1 0.3"], changes),
    ("wheelup", ["+0 wheel up"], changes), ("wheeldown", ["+0 wheel down"], changes),
    ("1", ["+0 press 1 0.3"], changes))
KINDS = (
    ("g", ["+0 press g 0.3"], other_kind), ("mouseright", ["+0 press mouseright 0.3"], throws),
    ("g", ["+0 press g 0.3"], other_kind),
    ("mouseright", ["+0 press mouseright 0.3"], throws))
LAMP = (("f", ["+0 press f 0.3"], lights), ("f", ["+0 press f 0.3"], lights))
PAUSES = (
    ("escape", ["+0 press escape 0.3"], opens(*PAUSED)),
    ("down", ["+0 tap down"], row(1)), ("up", ["+0 tap up"], row(-1)),
    ("backspace", ["+0 press backspace 0.3"], shuts))
# The first row of the campaign pause menu resumes play.
GOES_ON = (("escape", ["+0 press escape 0.3"], opens(*PAUSED)),
           ("enter", ["+0 press enter 0.3"], shuts))
LIST = (("tab", ["+0 press tab 3"], scores),)
TAKES = (("1", ["+0 press 1 1.2"], takes_left),)
TWO_HANDS = (
    ("mouseleft", ["+0 press mouseleft 0.8"], loads("right", False)),
    ("mouseright", ["+0 press mouseright 0.8"], loads("left", False)),
    ("1", ["+0 press 1 0.2"], puts_down))

# R and E share a gamepad button. After about 0.2 seconds a reload can become a weapon pickup.
# AtTheKeyboard.watched recognizes HELD_E and calls hold() to send both down and up in game time.
HELD_E = ["+0 up e"]
SWAPS = (("r", ["+0 tap r"], None), ("e", HELD_E, swaps))
GETS_IN, GETS_OUT = ("e", HELD_E, gets_in), ("e", HELD_E, gets_out)
DRIVES = (GETS_IN, ("w", ["+0 press w 75r"], drives), GETS_OUT)
# The passenger fires the weapon in the player's right hand.
SITS_BESIDE = (GETS_IN, ("mouseleft", ["+0 press mouseleft 0.6"], loads("right", False)), GETS_OUT)
AT_THE_GUN = (
    GETS_IN,
    ("mousex", ["+0 mouse -300 0", "+1.5 mouse 0 0"], looks(1, 0)),
    ("mouseleft", ["+0 press mouseleft 1.5"], shoots),
    GETS_OUT)
UPRIGHT, TURNS = (("e", HELD_E, sets_upright),), (("e", HELD_E, switches),)

# Menu directions repeat after a quarter second. Tap once so the lobby's two buttons cannot wrap back.
LOBBY = (
    ("right", ["+0 tap right"], None), ("enter", ["+0 press enter 0.2"], opens(screens.SQUAD)),
    ("backspace", ["+0 press backspace 0.2"], opens(screens.LOBBY)), ("left", ["+0 tap left"], None))

# The default map only. pressed() uses these sequences to check coverage.
EVERY = (MOVES, ARMS, TWO_CARRIED, KINDS, LAMP, PAUSES, GOES_ON, LIST, TAKES, TWO_HANDS,
         SWAPS, DRIVES, SITS_BESIDE, AT_THE_GUN, UPRIGHT, TURNS, LOBBY)


def pressed():
    """Every input of the map that is pressed in one of the parts."""
    return {word for part in EVERY for inputs, _, _ in part for word in inputs.split()}


# ---- keys-own uses Windows line endings and a UTF-8 byte order mark in the key file.
# The misspelling "lefttriger" in OWN_FILE is deliberate.
OWN_SETTINGS = \
  b"HALO2_PORT_WINDOW_MAP_FILE = my keys.txt\r\nHALO2_PORT_WINDOW_PLAYER = first\r\nHALO2_PORT_WINDOW_MOUSE_AIM = 1\r\n"
OWN_FILE = b"\xef\xbb\xbf# my keys\r\nlefttrigger:f, White : v, rightstick:mouseright\r\n\r\n" \
           b"a:k, a:enter\r\nleftstickup:up, lefttriger:g\r\n"
AIM = 0.05                      # degrees a pixel of the mouse's motion, where it aims by itself
OWN = (
    ("f", ["+0 press f 0.3"], throws),
    ("mouseright", ["+0 press mouseright 0.3"], zooms), ("mouseright", ["+0 press mouseright 0.3"], zooms),
    ("v", ["+0 press v 0.3"], lights), ("k", ["+0 press k 0.4"], jumps),
    ("up", ["+0 press up 45r"], goes(1, 0)), ("w", ["+0 press w 45r"], stands), ("s", ["+0 press s 45r"], goes(-1, 0)),
    ("mouseleft", ["+0 press mouseleft 0.6"], loads("right", False)), ("r", ["+0 press r 0.3"], loads("right", True)))
# (the gamepad's lines are pads.py's)
BY_PAD = (
    ("left trigger", ["+0 tap left-trigger"], throws),
    ("white", ["+0 tap white-button"], lights),
    ("a", ["+0 tap a-button"], jumps),
    ("left stick", ["+0 stick left 0 -1", "+2 stick left 0 0"], goes(-1, 0)),
    ("right trigger", ["+0 tap right-trigger"], loads("right", False)),
    ("x", ["+0 tap x-button"], loads("right", True)))
# Combine walking with turning, opposing movement inputs, then firing with throwing.
BOTH_HANDS = (
    ("up, the right stick", ["+0 press up 60r"], ["+0.3 stick right -1 0", "+0.6 stick right 0 0"], looks(1, 0)),
    ("s, the left stick", ["+0 press s 60r"], ["+0 stick left 0 0.33", "+3 stick left 0 0"], goes(-1, 0)),
    ("mouseleft, the left trigger", ["+0 press mouseleft 0.6"], ["+0 tap left-trigger"], throws))
