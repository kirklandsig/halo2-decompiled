#!/usr/bin/env python3
"""Test how the game handles interruptions and trouble with its devices and saves.
Close the window on each screen, unplug and reconnect gamepads, put the PC to sleep and replace the sound card.
Try a full save folder and one that blocks writes. End the game during a save and check which save survives.

    python3 port/longrun/trouble.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE [--only NAME ...] [--out FOLDER]
    python3 port/longrun/trouble.py --image build/port/TAG/windows/image-ucrtbase.exe --wine-prefix FOLDER --data FOLDER --xbe FILE
    python3 port/longrun/trouble.py --list

What each case does and must show is in docs/trouble.md. Headless, with the player's own files: the
Linux program with its window on the library's driver that shows nothing, or the Windows program (an image that ends in .exe, its
map file beside it) with the system's own window calls under Wine, on a desktop of its own with no display driver. The image is
started as a player's start file does, with no link before it, two at a time (--jobs). Every start has a time limit that ends the
game; under Wine the game ends itself then, and nothing of Wine's is ever stopped from here.

--out gets a folder for each start: what the program wrote, the player's events.tsv and, when asked for (--pictures), pictures of
some places. The pictures are the player's data: look, then delete. The drives each case makes go with it unless --keep.
"""

import pathlib
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from person import reading, scenes                                                                          # noqa: E402
from person.player import Kept                                                                              # noqa: E402
from person.troubled import Troubled                                                                        # noqa: E402
from rules import progress                                                                                  # noqa: E402
from rules.places import CASES, CLOSES, KILLS, PLACES                                                       # noqa: E402
from rules.saves import judge_left, saves                                                                   # noqa: E402
from rules.troubles import judge_cards, judge_killed                                                        # noqa: E402
from starts import command                                                                                  # noqa: E402

NAMES = reading.NAMES + (progress.STORE,) + scenes.NAMES                # the game's records that the player reads

CLOSE_TIMEOUT_SECONDS = 600
GAMEPAD_TIMEOUT_SECONDS = 2700
INTERRUPTED_SAVE_TIMEOUT_SECONDS = 900
OTHER_TROUBLE_TIMEOUT_SECONDS = 1500


class Trouble(command.Case):
    def play(self):
        self.kept = Kept()
        if self.name in PLACES:
            for place in PLACES[self.name]:
                if not self.args.place or place in self.args.place:
                    (self.close if self.name in CLOSES else self.gamepads)(place)
        elif self.name == "killed-saving":
            for number, moment in enumerate(KILLS, 1):
                self.kill(number, moment)
                if not self.kept.place:
                    break
        else:
            self.trouble({"card": Troubled.card, "sleep-stop": Troubled.sleeps, "sleep-night": Troubled.sleeps}.get(
                self.name, Troubled.test_blocked_folder))

    def close(self, place):
        """One start whose window is closed at PLACE."""
        run = self.start(Troubled, lambda player: player.close_at(place, self.kept), CLOSE_TIMEOUT_SECONDS, place)
        self.judge_end(run, place)
        run.faults += judge_left(saves(self.drives)[1])
        run.told.append("closed: gone after %4.1f s with %s" % (run.left_after, run.ended_with))
        self.tell_all(run, "%-18s " % place)

    def gamepads(self, begins):
        """One start in which gamepads come and go; BEGINS: who presses first."""
        steps = Troubled.keyboard_begins if begins == "keyboard first" else Troubled.gamepad_begins
        run = self.start(Troubled, lambda player: steps(player, self.kept), GAMEPAD_TIMEOUT_SECONDS, begins)
        self.judge_end(run, "")
        self.tell_all(run, "%-18s " % begins)

    def kill(self, number, moment):
        """One start that is gone MOMENT ms after the new save file is seen, or left as usual (None)."""
        name = "%d %s" % (number, "left as usual" if moment is None else "killed at %d ms" % moment)
        run = self.start(Troubled, lambda player: player.killed(self.kept, moment), INTERRUPTED_SAVE_TIMEOUT_SECONDS, name)
        after, unfinished = saves(self.drives)
        if moment is None:
            self.judge_end(run, "")
            run.faults += judge_left(unfinished)
            run.told.append("left with a save at tick %s" % (self.kept.place[1] if self.kept.place else "none"))
        else:
            faults, new = judge_killed(run.ended_with, run.killed_end, self.kept.before, after, unfinished)
            run.faults += faults
            if new and self.kept.newer:
                self.kept.place = self.kept.newer
            run.told.append("gone with %s: %s; %d unfinished file(s) beside it" % (
                run.ended_with, "the new save is there" if new else "the save from before is there", len(unfinished)))
        self.tell_all(run, "%-18s " % name)

    def trouble(self, steps):
        """Run the player's steps once and check how the game ends.
        For the sound card case, also check the card changes against the game's log."""
        run = self.start(Troubled, lambda player: steps(player, self.kept), OTHER_TROUBLE_TIMEOUT_SECONDS)
        self.judge_end(run, "level" if self.name == "card" else "")
        if self.name == "card":
            run.faults += judge_cards(len(run.cards), run.lines())
        self.tell_all(run)


def add_options(parser):
    parser.add_argument("--place", nargs="+", help="these places of a closes case alone, or who begins in gamepads")
    parser.add_argument("--stopped", type=float, default=40, help="sleep-stop: how many seconds the program stands still (default 40)")
    parser.add_argument("--disk", default="1700m", help="folder-full: the size of the small disk (default 1700m)")


if __name__ == "__main__":
    sys.exit(command.main(__doc__, CASES, Trouble, NAMES, PLACES, add_options))
