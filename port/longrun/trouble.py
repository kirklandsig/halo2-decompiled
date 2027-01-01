#!/usr/bin/env python3
"""Test how the game handles interruptions and trouble with its devices and saves.
Close the window on selected screens and disconnect and reconnect simulated gamepads.
Simulate sleep by stopping the game for a time or advancing its clock. Make a simulated sound card disappear and return.
Try a full save folder and one that blocks writes. End the game during a save or send its windows the messages that Windows
sends when a user signs out. Check which save survives.

    python3 port/longrun/trouble.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE [--only NAME ...] [--out FOLDER]
    python3 port/longrun/trouble.py --image build/port/TAG/windows/image-ucrtbase.exe --wine-prefix FOLDER --data FOLDER --xbe FILE
    python3 port/longrun/trouble.py --list

What each case does and must show is in docs/trouble.md. The game runs with the player's own files and shows no window.
The Linux program has its window on SDL's dummy video driver. The Windows program (an image that ends in .exe, its map file
beside it) runs under Wine with the system's own window calls, on a desktop of its own with no display driver. The finished
image needs no relinking. The script builds stand-ins first and runs up to two cases at once by default (--jobs).
Every start has a time limit. Under Wine the game has its own exit timer. The sleep and cutscene tests can stop
and resume the game process.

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
from rules.places import CASES, KILLS, PLACES, SIGN_OUTS                                                    # noqa: E402
from rules.saves import judge_left, saves                                                                   # noqa: E402
from rules.troubles import judge_cards, judge_killed, judge_sign_out                                        # noqa: E402
from starts import command                                                                                  # noqa: E402

NAMES = reading.NAMES + (progress.STORE,) + scenes.NAMES                # the game's records that the player reads

CLOSE_TIMEOUT_SECONDS = 600
GAMEPAD_TIMEOUT_SECONDS = 2700
INTERRUPTED_SAVE_TIMEOUT_SECONDS = 900
OTHER_TROUBLE_TIMEOUT_SECONDS = 1500


class Trouble(command.Case):
    def play(self):
        """Run the case's starts, one after another."""
        self.kept = Kept()
        if self.name in PLACES:
            one_start = {"gamepads": self.gamepads, "signed-out": self.sign_out}.get(self.name, self.close)
            for place in PLACES[self.name]:
                if not self.args.place or place in self.args.place:
                    one_start(place)
        elif self.name == "killed-saving":
            for number, moment in enumerate(KILLS, 1):
                if moment is None:
                    self.leave("%d left as usual" % number)
                else:
                    self.kill("%d killed at %d ms" % (number, moment), moment)
                if not self.kept.place:
                    break
        else:
            self.trouble({"card": Troubled.card, "sleep-stop": Troubled.sleeps, "sleep-night": Troubled.sleeps}.get(
                self.name, Troubled.test_blocked_folder))

    def check_unfinished_saves(self, run):
        """Report any save files still awaiting their final names after the game exits."""
        _, unfinished = saves(self.drives)
        run.faults += judge_left(unfinished)

    def close(self, place):
        """One start whose window is closed at PLACE."""
        run = self.start(Troubled, lambda player: player.close_at(place, self.kept), CLOSE_TIMEOUT_SECONDS, place)
        self.judge_end(run, place)
        self.check_unfinished_saves(run)
        run.told.append("closed: gone after %4.1f s with %s" % (run.left_after, run.ended_with))
        self.tell_all(run, "%-18s " % place)

    def gamepads(self, begins):
        """One start in which gamepads come and go; BEGINS: who presses first."""
        steps = Troubled.keyboard_begins if begins == "keyboard first" else Troubled.gamepad_begins
        run = self.start(Troubled, lambda player: steps(player, self.kept), GAMEPAD_TIMEOUT_SECONDS, begins)
        self.judge_end(run, "")
        self.tell_all(run, "%-18s " % begins)

    def leave(self, name):
        """One start that begins or resumes the campaign, saves on leaving it and closes as usual."""
        run = self.start(Troubled, lambda player: player.saved_as_usual(self.kept), INTERRUPTED_SAVE_TIMEOUT_SECONDS, name)
        self.judge_end(run, "")
        self.check_unfinished_saves(run)
        run.told.append("left with a save at tick %s" % (self.kept.place[1] if self.kept.place else "none"))
        self.tell_all(run, "%-18s " % name)

    def kill(self, name, moment):
        """One start that is gone MOMENT ms after the new save file is seen."""
        run = self.start(Troubled, lambda player: player.killed(self.kept, moment), INTERRUPTED_SAVE_TIMEOUT_SECONDS, name)
        after, unfinished = saves(self.drives)
        faults, new = judge_killed(run.ended_with, run.killed_end, self.kept.before, after, unfinished)
        run.faults += faults
        if new and self.kept.newer:
            self.kept.place = self.kept.newer
        run.told.append("gone with %s: %s; %d unfinished file(s) beside it" % (
            run.ended_with, "the new save is there" if new else "the save from before is there", len(unfinished)))
        self.tell_all(run, "%-18s " % name)

    def sign_out(self, place):
        """Run one start of the Windows sign-out test.
        Simulate a sign-out at PLACE. On the final start, save and close as usual instead.
        Each start checks the last save if an earlier start recorded where to resume."""
        if not self.args.windows:
            return self.tell("%-18s not tried: only the Windows program is told of a sign-out" % place)
        if place == SIGN_OUTS[-1]:
            return self.leave(place)
        run = self.start(Troubled, lambda player: player.signed_out_at(place, self.kept), INTERRUPTED_SAVE_TIMEOUT_SECONDS, place)
        if run.closed_at:
            run.faults += judge_sign_out(run.left_after, run.ended_with, run.lines(), run.usual_end, run.killed_end)
        else:
            run.faults += ["it did not come to the sign-out"]
        self.check_unfinished_saves(run)
        run.told.append("signed out: gone after %4.1f s with %s" % (run.left_after, run.ended_with))
        self.tell_all(run, "%-18s " % place)

    def trouble(self, steps):
        """Run the player's steps once and check how the game ends.
        For the sound card case, also check the card changes against the game's log."""
        run = self.start(Troubled, lambda player: steps(player, self.kept), OTHER_TROUBLE_TIMEOUT_SECONDS)
        self.judge_end(run, "level" if self.name == "card" else "")
        if self.name == "card":
            run.faults += judge_cards(len(run.cards), run.lines())
        self.tell_all(run)


def add_options(parser):
    parser.add_argument("--place", nargs="+", help="these places of a closes case or of signed-out alone, or who begins in gamepads")
    parser.add_argument("--stopped", type=float, default=40, help="sleep-stop: how many seconds the program stands still (default 40)")
    parser.add_argument("--disk", default="1700m", help="folder-full: the size of the small disk (default 1700m)")


if __name__ == "__main__":
    sys.exit(command.main(__doc__, CASES, Trouble, NAMES, PLACES, add_options))
