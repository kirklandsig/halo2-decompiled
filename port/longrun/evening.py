#!/usr/bin/env python3
"""port/longrun/evening.py: plays the port as a person does for an evening, in one session, and writes down what it finds.

It is a file for port/link.py's --sample-module: link.py runs the game and calls sample() with the run's process at
each --sample interval. The player reads the screens from the running game. When a press meant to bring up a screen
leaves the display unchanged, the player counts it as lost and tries again. The words after the file's name:

    PLAN PAD_FILE OUT_FOLDER [SECONDS]

PLAN is one of docs/evening.md; "again" has an earlier evening's OUT_FOLDER in place of
SECONDS. PAD_FILE is the gamepad script the runtime follows (HALO2_PORT_GAMEPAD_SCRIPT, with
HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1). With no such script and HALO2_PORT_INPUT_DIR naming an empty folder, the gamepads are
pads.py's instead, with stand_in_pads.so loaded by LD_PRELOAD (Linux only, PAD_FILE is then "-").

OUT_FOLDER gets the tables docs/evening.md lists and, with HALO2_PORT_FRAME_FILE set, pictures of the measured places in
pictures/. The pictures are the user's data: look, then delete.

Maps are named by letters, in the order seen. No name out of a map or a profile is printed or kept.
"""

import os
import signal
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from person.plans import Plans                                                                              # noqa: E402
from person.player import Player                                                                            # noqa: E402
from person.plugs import Plugs                                                                              # noqa: E402
from person.reading import Game, Memory, SOUND_LINUX, symbols                                               # noqa: E402

GAMEPADS = None     # the gamepads as devices: made as this file is read, since the game looks for them as it starts
if os.environ.get("HALO2_PORT_INPUT_DIR") and not os.environ.get("HALO2_PORT_GAMEPAD_SCRIPT") and __name__ != "__main__":
    import pads
    GAMEPADS = pads.Pads(os.environ["HALO2_PORT_INPUT_DIR"])
    if not any("evening.py late " in word for word in sys.argv):
        GAMEPADS.plug(1)


class Evening(Plans, Plugs, Player):
    """The player with a whole session before it. Timed plans start no new round after LENGTH seconds."""

    def __init__(self, game, pad_file, folder, length):
        super().__init__(game, pad_file, folder, GAMEPADS)
        self.length = length
        if GAMEPADS:
            GAMEPADS.read = game.held

    def steps(self, plan, before=None):
        """The steps of a plan; BEFORE: the folder of the evening that "again" goes on from."""
        return {"evening": self.evening, "plugs": self.plugs, "late": self.late, "maps": self.maps, "again": lambda: self.again(before),
                "four": lambda: self.party(4), "two": lambda: self.party(2),
                "row4": lambda: self.party(4, 1, 10), "row2": lambda: self.party(2, 1, 10)}[plan]()


# ---- the calls of port/link.py --sample-module
PLAYER = {"player": None, "steps": None}


def play(second, memory, words):
    """Reads the running game and advances the player's plan one step at a time.
    The caller makes MEMORY once the game runs. The end of the plan closes the Linux game."""
    if PLAYER["player"] is None:
        plan, pad_file, folder = words[:3]
        length = float(words[3]) if len(words) > 3 and plan != "again" else 5400.0
        PLAYER["player"] = player = Evening(Game(memory), pad_file, folder, length)
        PLAYER["steps"] = player.steps(plan, words[3] if len(words) > 3 else None)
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
        PLAYER["memory"] = Memory(view.pid, symbols(os.path.join(str(view.folder), "image-run.elf")))
    play(view.seconds, PLAYER["memory"], view.words)
