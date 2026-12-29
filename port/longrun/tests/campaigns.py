"""Test campaign progress on simulated runs. Check the event counts, each isolated fault,
the sequence for saving, leaving and closing the game, and the status that campaign.py ends with."""

import signal
import sys
from types import SimpleNamespace
from unittest import mock

import campaign
from person.reading import CAMPAIGN, MENU
from rules.progress import Progress
from tests.checks import check

# One sample per second (state, map, tick, has a selected save, save tick).
RIGHT = [(MENU, "A", 50, 0, 0),
         (CAMPAIGN, "B", 1, 0, 0), (CAMPAIGN, "B", 30, 1, 2), (CAMPAIGN, "B", 60, 1, 2),
         (CAMPAIGN, "B", 90, 1, 70), (CAMPAIGN, "B", 120, 1, 70),
         (CAMPAIGN, "B", 72, 1, 70), (CAMPAIGN, "B", 100, 1, 70),
         (CAMPAIGN, "C", 1, 0, 0), (CAMPAIGN, "C", 30, 0, 0), (CAMPAIGN, "C", 5, 0, 0),
         (CAMPAIGN, "C", 40, 1, 12), (CAMPAIGN, "C", 70, 1, 12),
         (MENU, "A", 5, 0, 0), (MENU, "A", 35, 0, 0),
         (CAMPAIGN, "C", 0, 0, 0), (CAMPAIGN, "C", 14, 1, 13), (CAMPAIGN, "C", 44, 1, 13)]
# The save at tick 13 appears in the same sample as WENT ON, so only three separate SAVED events appear.
STEPS = {"BEGAN": 1, "SAVED": 3, "SET BACK": 1, "NEW LEVEL": 1, "BEGUN AGAIN": 1, "LEFT": 1, "WENT ON": 1}
LEVEL_ENDS = [(CAMPAIGN, "B", 900, 1, 1), (CAMPAIGN, "B", 974, 1, 1),
              (CAMPAIGN, "B", 2, 1, 1), (CAMPAIGN, "C", 0, 0, 0)]
SAVED_ANEW = [(CAMPAIGN, "B", 340, 1, 1), (CAMPAIGN, "B", 349, 1, 1), (CAMPAIGN, "B", 5, 1, 2), (CAMPAIGN, "B", 20, 1, 2)]
# Indices in RIGHT. Resuming first gives a zero tick while the save loads.
NEW_SAVE_SAMPLE = 4
SETBACK_SAMPLE = 6
FIRST_NONZERO_RESUME_SAMPLE = 16
WRONG = (("a death that comes back to another time", SETBACK_SAMPLE, (CAMPAIGN, "B", 10, 1, 70)),
         ("a save of a time that was not", NEW_SAVE_SAMPLE, (CAMPAIGN, "B", 90, 1, 300)),
         ("another place after going on", FIRST_NONZERO_RESUME_SAMPLE, (CAMPAIGN, "C", 400, 1, 399)),
         ("another map after going on", FIRST_NONZERO_RESUME_SAMPLE, (CAMPAIGN, "B", 14, 1, 13)))


def told(looks):
    """The rules on a made-up run: (what they counted, their faults, their lines)."""
    lines = []
    progress = Progress(lines.append)
    for second, look in enumerate(looks):
        progress.look(float(second), *look)
    return progress.counts, progress.faults, lines


def campaigns(folder):
    counts, faults, lines = told(RIGHT)
    bad = check(faults == 0 and counts == STEPS, "a right campaign has every step and no fault",
                "%d, %s, %s" % (faults, counts, lines))
    counts, faults, lines = told(LEVEL_ENDS)            # (its time falls a look before the map changes)
    bad += check(counts == {"NEW LEVEL": 1} and "left at 974" in lines[0],
                 "a level's end is not a way back to a save", lines)
    counts, faults, lines = told(SAVED_ANEW)            # (both between two looks)
    bad += check(faults == 0 and counts == {"SAVED": 1, "SET BACK": 1}, "a level set back can save again at once", lines)
    for what, at, look in WRONG:
        # Repeat the sample so Progress can resolve a pending tick decrease on the next look.
        faults, lines = told(RIGHT[:at] + [look, look])[1:]
        bad += check(faults == 1 and "FAULT" in lines[-1], what + " is a fault", "%d, %s" % (faults, lines[-1:]))
    return bad + leaving() + statuses(folder)


def leaving():
    """Check that Leave takes over at the requested second and sends one quit sequence.
    The samples include time in the menu for the profile write. Check that Leave
    sends one termination signal over the whole run."""
    sent, notes = [], []
    with mock.patch.object(campaign.os, "kill") as kill:
        leave = campaign.Leave(10, sent.append, notes.append)
        held = [leave.hold(second, state, ["+1 tap start-button"], 12) for second, state in (
            (9, CAMPAIGN), (10, CAMPAIGN), (11, CAMPAIGN), (20, MENU), (30, MENU), (36, MENU), (60, MENU))]
    return check(held == [False] + [True] * 6 and len(sent) == 1 and sent[0][-1] == "+1 tap start-button" and
                 kill.mock_calls == [mock.call(12, signal.SIGTERM)], "the leaving, and the end from the menu",
                 "%s, %s, %s" % (held, sent, kill.mock_calls))


def statuses(folder):
    """Check the script's status for a run with a fault, one without after it, and one that the harness could not make."""
    out, got = folder / "campaign", []

    def run_with(line, status=0):
        """End campaign.py after a made-up run whose level driver wrote LINE and whose harness gave STATUS."""
        def play(words):
            if line:
                (out / campaign.PROGRESS).write_text(line + "\n")
            return status
        with mock.patch.dict(sys.modules, run=SimpleNamespace(main=play)), \
                mock.patch.dict(campaign.os.environ), mock.patch.object(sys, "path", list(sys.path)), \
                mock.patch.object(sys, "argv", ["campaign.py", "--out", str(out), "--drive"]):
            try:
                campaign.main()
            except SystemExit as e:
                got.append(e.code)
    run_with("9.0\t10:00:00\tWENT ON: map A at tick 9, the profile had 4; FAULT the game went on at 9")
    run_with("")
    run_with("9.0\t10:00:00\tEND 1 BEGAN, 0 faults")
    run_with("", status=1)
    return check(got == [1, 0, 0, 1], "a fault in the campaign gives the script status 1, one of an earlier run does not", got)
