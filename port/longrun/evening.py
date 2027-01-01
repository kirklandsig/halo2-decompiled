#!/usr/bin/env python3
"""port/longrun/evening.py: plays the port as a person does for an evening, in one session, and writes down what it finds.

    python3 port/longrun/evening.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE [--only PLAN ...] [--seconds N]
    python3 port/longrun/evening.py --image build/port/TAG/windows/image-ucrtbase.exe --wine-prefix FOLDER --data FOLDER --xbe FILE
    python3 port/longrun/evening.py --list

The plans are in docs/evening.md, "An evening, played by a program", with the tables that each start's folder gets. The player reads
the screens from the running game. When a press meant to bring up a screen times out with the display unchanged, the player
counts it as lost and retries if it has attempts left. Without --only the plan "evening" is played. If its player asks to close
the window, the game is started once more on the same drives, as on the next day.

The player's tables give maps letters in order of first use and omit profile names. Pictures and drives can be kept.
"""

import functools
import pathlib
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from person import reading                                                                                  # noqa: E402
from person.plans import Plans                                                                              # noqa: E402
from person.player import Kept                                                                              # noqa: E402
from rules import progress                                                                                  # noqa: E402
from starts import command                                                                                  # noqa: E402

PLANS = ("evening", "maps", "four", "two", "row4", "row2", "level4", "level2")
DEFAULT_SESSION_SECONDS = 90 * 60
LAST_ROUND_SECONDS = 40 * 60        # extra time to finish the plan and close the window after --seconds
NEXT_DAY_SECONDS = 40 * 60          # and the whole next day
NAMES = reading.NAMES + (progress.STORE,)                               # the game's records that the player reads


class Evening(command.Case):
    """One plan of an evening, named by self.name. Only "evening" can have a second start, the next day's."""

    def play(self):
        """Play the plan. If the player asks to close the window in the "evening" plan,
        play the next day on the same drives."""
        kept, person = Kept(), functools.partial(Plans, self.args.seconds)
        run = self.start(person, lambda player: player.steps(self.name, kept), self.args.seconds + LAST_ROUND_SECONDS)
        self.judge_end(run, "")
        self.tell_all(run)
        if self.name == "evening" and run.closed_at:
            run = self.start(person, lambda player: player.next_day(kept), NEXT_DAY_SECONDS, "next day")
            self.judge_end(run, "")
            self.tell_all(run, "the next day: ")


def add_options(parser):
    """Add the evening's own option to the ones that starts/command.py gives every script."""
    parser.add_argument("--seconds", type=float, default=DEFAULT_SESSION_SECONDS,
                        help="begin no new round of a plan after this many (default %d)" % DEFAULT_SESSION_SECONDS)


if __name__ == "__main__":
    sys.exit(command.main(__doc__, PLANS, Evening, NAMES, add_options=add_options, usual=("evening",)))
