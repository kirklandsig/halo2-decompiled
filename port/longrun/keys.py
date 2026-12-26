#!/usr/bin/env python3
"""port/longrun/keys.py: every key and button of the window's default map, pressed in a real game, and what the game did with it.

    python3 port/longrun/keys.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE [--only NAME ...] [--out FOLDER]
    python3 port/longrun/keys.py --image build/port/TAG/windows/image-ucrtbase.exe --wine-prefix FOLDER --data FOLDER --xbe FILE
    python3 port/longrun/keys.py --list

port/window/docs/controls.md says what each key does in the game's own layout. Here the made-up player of trouble.py has
no gamepad: the window's scripted keyboard and mouse are all it plays with, through the menus too. (On Linux the case
keys-own has a gamepad as well.) In a game it presses one key after another (rules/presses.py) and reads the player's
own records in the game's memory before, during and after. Each press has a rule for what must have come of it
(rules/keys.py). The cases are in docs/keys.md, "Every key, in a real game".
"""

import importlib.util
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "online")]         # (the second for menu_fight.py)
import pads                                                                                                 # noqa: E402
from person import body, reading, screens                                                                   # noqa: E402
from person.careful import Kept                                                                             # noqa: E402
from person.keyboard import AtTheKeyboard                                                                   # noqa: E402
from person.vehicles import BODIES                                                                          # noqa: E402
from person.walking import FLOORS                                                                           # noqa: E402
from rules import presses, progress                                                                         # noqa: E402
from starts import command                                                                                  # noqa: E402

LEVEL = 3                       # the row of the campaign's list with a level that begins with two weapons
RIDE_MAP, SWITCH_MAP = 2, 4     # rows on in the lobby's list of maps, to one with vehicles near the start and to one with a switch
NAMES = reading.NAMES + (progress.STORE,) + body.NAMES + (BODIES,) + FLOORS             # the game's records that the player reads


class KeyCases(AtTheKeyboard):
    """The cases: each ends with the window closed."""

    def to_two_weapons(self):
        """From the title into the campaign level that begins with two weapons."""
        yield from self.begin(Kept())
        yield from self.wait(1)
        yield from self.chosen_level(LEVEL)
        yield from self.in_level()
        yield from self.played()
        yield from self.wait(3)

    def campaign_keys(self):
        yield from self.to_two_weapons()
        for part in (presses.MOVES, presses.ARMS, presses.TWO_CARRIED):
            yield from self.one_by_one(part)
        yield from self.both_kinds()
        for part in (presses.KINDS, presses.LAMP, presses.PAUSES, presses.GOES_ON):
            yield from self.one_by_one(part)
        yield from self.close_the_window()

    def own_keys(self):
        yield from self.to_two_weapons()
        yield from self.both_kinds()
        yield from self.one_by_one(presses.OWN)
        for across, down in ((-300, 0), (300, 0), (0, -150), (0, 150), (-40, 0)):
            yield from self.aims(across, down)
        if self.run.pads:
            for name, lines, rule in presses.BY_PAD:
                yield from self.do(name, (), rule, lines)
            yield from self.both_kinds()
            for name, lines, by_pad, rule in presses.BOTH_HANDS:
                yield from self.do(name, lines, rule, by_pad)
            yield from self.pad_pulled()
        yield from self.close_the_window()

    def shared_with(self, step=0):
        """From the lobby into a split screen game of one player, on the map STEP rows on in the lobby's list."""
        if step:
            yield from self.pick(0, screens.MAPS, step)
        yield from self.shared_begins()
        yield from self.wait(2)

    def shared_keys(self):
        yield from self.begin(Kept())
        yield from self.to_lobby()
        yield from self.lobby_keys()
        yield from self.shared_with()
        yield from self.one_by_one(presses.LIST)
        if (yield from self.second_weapon()):
            yield from self.one_by_one(presses.TWO_HANDS)
            yield from self.swap_at_one()
        yield from self.one_by_one(presses.PAUSES)
        yield from self.close_the_window()

    def lobby_keys(self):
        """The lobby's settings opened and left. (There is no body in the menus: the screens alone say what a key did.)"""
        for inputs, lines, rule in presses.LOBBY:
            self.say(*lines)
            yield from self.until(lambda: rule is None or rule(None, None, Shown(self.game)) is None, 12)
            yield from self.wait(1.5)
            self.judged(inputs, rule and rule(None, None, Shown(self.game)))

    def switch_keys(self):
        yield from self.begin(Kept())
        yield from self.to_lobby()
        yield from self.shared_with(SWITCH_MAP)
        for _, handle, place in self.about(body.SWITCH, floor=50):
            if (yield from self.by_the_floors(place)):
                self.game.watched = struct.unpack("<i", struct.pack("<I", handle))[0]
                yield from self.face(place, level=False, near=4)
                if (yield from self.steadily(lambda at: at.offer == body.USE)):
                    yield from self.one_by_one(presses.TURNS)
                    break
        else:
            self.fault("no switch came into reach: e held at one was not tried")
        yield from self.close_the_window()

    def ride_keys(self):
        yield from self.begin(Kept())
        yield from self.to_lobby()
        yield from self.shared_with(RIDE_MAP)
        yield from self.ride()
        yield from self.close_the_window()


class Shown:
    """The screen in front alone."""

    def __init__(self, game):
        self.screen, self.row = game.top()[1], game.rows.get(game.top()[0])


CASES = {"keys-campaign": KeyCases.campaign_keys, "keys-shared": KeyCases.shared_keys, "keys-ride": KeyCases.ride_keys,
         "keys-switch": KeyCases.switch_keys, "keys-own": KeyCases.own_keys}


def with_keys(kind):
    """A start of the game (starts/) with no gamepad but the one of keys-own."""
    class Start(kind):
        pads = None

        def environment(self):
            env = super().environment()
            for name in ("HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW"):
                env.pop(name, None)
            env["HALO2_PORT_GAMEPADS"] = "0"
            if self.case == "keys-own":
                self.own_files(env)
            return env

        def own_files(self, env):
            """The player's settings and keys, and on Linux a made-up gamepad (pads.py has none for Windows)."""
            (self.drives / "settings.txt").write_bytes(presses.OWN_SETTINGS)
            (self.drives / "my keys.txt").write_bytes(presses.OWN_FILE)
            if not self.args.windows:
                del env["HALO2_PORT_GAMEPADS"]
                self.pads = pads.Pads(str(self.folder / "input"))
                self.pads.plug(1)
                env.update(HALO2_PORT_INPUT_DIR=self.pads.folder, LD_PRELOAD=pads.build(str(self.args.out)))
    return Start


class Keys(command.Case):
    def kind(self):
        """Returns the game's start class set up for keyboard and mouse tests."""
        return with_keys(super().kind())

    def play(self):
        run = self.start(KeyCases, CASES[self.name], 2700)
        self.judge_end(run, "level" if self.name in ("keys-campaign", "keys-own") else "")
        tried = run.player.tried if run.player else []
        run.told.append("%d presses of %d keys and buttons, %d of them wrong" % (
            len(tried), len({word for inputs, _ in tried for word in inputs.split()}), sum(1 for _, wrong in tried if wrong)))
        self.tell_all(run)


def default_map():
    """The inputs of the window's default map, by port/window/demo.py's table (port/window/test.py holds that against window_map.c)."""
    spec = importlib.util.spec_from_file_location("port_window_demo", HERE.parent / "window" / "demo.py")
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)
    return {pair.split(":")[1] for _, pairs, _, _ in demo.CONTROLS for pair in pairs}


if __name__ == "__main__":
    sys.exit(command.main(__doc__, tuple(CASES), Keys, NAMES))
