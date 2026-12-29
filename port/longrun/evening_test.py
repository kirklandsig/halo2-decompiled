#!/usr/bin/env python3
"""port/longrun/evening_test.py: checks the scripts that play the game (evening.py, campaign.py, trouble.py and keys.py), and pads.py,
with no game data, no window and no run of the game.

    python3 port/longrun/evening_test.py                    # some seconds, most of them the compiler's
    python3 port/longrun/evening_test.py player campaigns   # these subjects alone

The checks are in tests/, a file for each subject:

- places.py: the places in the game's memory that are read, against the game's own headers and the sound device's;
- gamepads.py: the made-up gamepads of both systems, asked and read as the runtime does it;
- player.py: the player itself against made-up games of a few screens (made_up.py), and the measure of the addresses;
- choices.py: the player's own choices, how it walks, looks for a weapon and picks a vehicle (test_actions.py);
- campaigns.py, trouble_rules.py, key_presses.py: each rule against a run that keeps it and runs that do not;
- program_starts.py: how a start is made, on Linux and for Windows, and what is put before the game;
- counter_edges.py: how test.py ends, with made-up results.
"""

import pathlib
import shutil
import sys
import tempfile

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.append(str(HERE.parent))
import test_settings                                                                    # noqa: E402  (port/test_settings.py)
from tests.campaigns import campaigns                                                   # noqa: E402
from tests.choices import choices                                                       # noqa: E402
from tests.counter_edges import counter_edges                                           # noqa: E402
from tests.gamepads import gamepads                                                     # noqa: E402
from tests.key_presses import key_presses                                               # noqa: E402
from tests.places import places                                                         # noqa: E402
from tests.player import player                                                         # noqa: E402
from tests.program_starts import program_starts                                         # noqa: E402
from tests.trouble_rules import trouble_rules                                           # noqa: E402


SUBJECTS = {"places": places, "gamepads": gamepads, "player": player, "choices": choices, "campaigns": campaigns, "trouble_rules": trouble_rules,
            "program_starts": program_starts, "key_presses": key_presses, "counter_edges": counter_edges}


def main():
    names = sys.argv[1:] or list(SUBJECTS)
    if not set(names) <= set(SUBJECTS):
        sys.exit("the subjects are %s" % ", ".join(SUBJECTS))
    folder = pathlib.Path(tempfile.mkdtemp(prefix="evening-test-", dir=str(ROOT / "build") if (ROOT / "build").is_dir() else None))
    test_settings.own(folder / "root")
    try:
        bad = sum(SUBJECTS[name](folder) for name in names)
    finally:
        shutil.rmtree(folder)
    print("%d failed" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
