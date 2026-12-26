"""Test how trouble.py reaches the opening screens and notices a missing profile or changed settings.
Check each rule against examples that should pass and fail."""

import copy
import os
import re

from person import screens
from person.careful import Kept
from rules import saves
from rules.troubles import judge_card, judge_cards, judge_close, judge_folder, judge_killed, judge_sleep
from starts.wine import UnderWine
from tests.checks import ROOT, check
from tests.made_up import Opening, troubled

CLOSED, LEFT_FIRST = ("port window: the window was closed; the game ends",
                      "port window: the window was closed in a campaign level: leaving")
DRIVES, LOST = "port runtime: drives: x", "sound: pulse output: no sound device now, silence until one opens"
BACK = "sound: pulse output: a sound device opened, playing on it"
STOPPED = "sound: pulse output: the host stopped %d times"
WINE_ENDS = UnderWine.usual_end
# (what happened, the rule's faults, how many they must be)
RULES = (
    ("a close in a menu", judge_close("main", 1, -2, [CLOSED]), 0),
    ("a close in a level", judge_close("level", 9, -2, [LEFT_FIRST, CLOSED]), 0),
    ("a close in a level that is not left first", judge_close("level", 1, -2, [CLOSED]), 1),
    ("a close in a campaign of two", judge_close("campaign of two", 1, -2, [CLOSED]), 0),
    ("a close in a campaign of two that is left first", judge_close("campaign of two", 9, -2, [LEFT_FIRST, CLOSED]), 1),
    ("a close that crashes", judge_close("maps", 1, -11, [CLOSED, "port runtime: crash: signal 11"]), 2),
    ("a close that never ends", judge_close("maps", 80, None, [CLOSED]), 1),
    ("a close under Wine", judge_close("main", 1, -1073741510, [CLOSED], WINE_ENDS), 0),
    ("an end under Wine that was no close", judge_close("main", 1, 0, [CLOSED], WINE_ENDS), 1),
    ("a close that takes long", judge_close("maps", 30, -2, [CLOSED]), 1),
    ("a sleep", judge_sleep("x", 100, 340, 8.0, "m", "m"), 0),
    ("a sleep on a slow machine", judge_sleep("x", 100, 160, 8.0, "m", "m"), 0),
    ("a sleep that is made up for", judge_sleep("x", 100, 1000, 8.0, "m", "m"), 1),
    ("a sleep it does not wake from", judge_sleep("x", 100, 100, 8.0, "m", "m"), 1),
    ("a sleep that ends the level", judge_sleep("x", 100, 340, 8.0, "m", "n"), 1),
    ("a card that comes back", judge_card(29, 5, 6, [LOST, BACK]), 0),
    ("a card that stays away", judge_card(29, 5, 0, [LOST]), 2),
    ("a card the game waits for", judge_card(0, 5, 5, [LOST, BACK]), 1),
    ("three cards", judge_cards(3, [LOST, BACK, STOPPED % 3]), 0),
    ("three cards, one not seen", judge_cards(3, [LOST, BACK, STOPPED % 2]), 1),
    ("a full disk", judge_folder("folder-full", ("k", 90), ("k", 91), [DRIVES]), 0),
    ("a full disk that brings an older save back", judge_folder("folder-full", ("k", 90), ("k", 80), [DRIVES]), 1),
    ("a full disk that costs the save", judge_folder("folder-full", ("k", 90), None, [DRIVES]), 1),
    ("a full disk where every write had room", judge_folder("folder-full", ("k", 90), ("k", 90), []), 0),
    ("a closed folder nobody speaks of, and another map", judge_folder("folder-closed", ("k", 90), ("j", 1), []), 2),
    ("a folder that takes no new file", judge_folder("folder-no-new", ("k", 90), ("k", 91), []), 0),
    ("a folder that takes no new file, the save lost", judge_folder("folder-no-new", ("k", 90), ("k", 60), []), 1),
    ("nothing left beside the saves", saves.judge_left([]), 0),
    ("a file left beside the saves", saves.judge_left(["u/00000001/a.port-new-0000beef"]), 1),
    ("a kill before the new save counts", judge_killed(-9, -9, {"a": 1, "b": 2}, {"a": 1, "b": 2}, ["b.port-new-1"])[0], 0),
    ("a kill the program outlived", judge_killed(-2, -9, {"a": 1}, {"a": 1}, [])[0], 1),
    ("a kill that costs a file", judge_killed(-9, -9, {"a": 1, "b": 2}, {"a": 1}, [])[0], 1))


def closes(folder):
    bad = 0
    for place, screen in (("title", screens.TITLE), ("players", screens.PROFILES), ("name", screens.KEYBOARD),
                          ("main", screens.MAIN), ("settings", screens.SETTINGS)):
        game, kept = Opening(), Kept()
        run = troubled(folder, game, lambda p: p.close_at(place, kept))
        bad += check(run.closed == 1 and game.screens["5.4"] == screen and not run.faults, "the window closed at %s" % place,
                     "%s, %s, %s" % (run.closed, game.seen(), run.faults))

    def next_start(game):
        """Give each restart a copy of the profile and settings expected after the settings-screen case."""
        return troubled(folder, game, lambda p: p.close_at("main", copy.copy(kept)))
    run = next_start(Opening(new=False))
    bad += check(run.closed == 1 and not run.faults, "the next start finds the player and the settings", run.faults)
    run = next_start(Opening(new=False, settings=(5, 0, 0)))
    bad += check(len(run.faults) == 1 and "settings" in run.faults[0], "other settings are a fault", run.faults)
    run = next_start(Opening())
    return bad + check(run.faults and "profile is gone" in run.faults[0], "a player who is gone is a fault", run.faults)


def new_save():
    """After a kill, count the new save if the file changed or a .port-whole file remains."""
    counts = [judge_killed(-9, -9, {"a": 1}, {"a": now}, left)[1] for now, left in (
        (1, []), (1, ["a.port-new-1"]), (2, []), (1, ["a.port-whole"]))]
    return check(counts == [False, False, True, True], "which save counts after a kill: the new one once its file is whole", counts)


def unfinished(folder):
    """Check the wait before the next save can clear its own unfinished files.
    left_too_young adds two seconds to the age limit, so a 20-second-old file leaves LEFT_SECONDS - 18."""
    left, now = folder / "left", 1000000.0
    (left / "u" / "1").mkdir(parents=True)
    waits = [saves.left_too_young(left, now)]
    for name, age in (("a", 500), ("a.port-new-1", 90), ("a.port-new-2", 20)):
        (left / "u" / "1" / name).write_text(name)
        os.utime(left / "u" / "1" / name, (now - age, now - age))
        waits.append(saves.left_too_young(left, now))
    said = re.search(r"#define PORT_SAVE_LEFT_SECONDS (\d+)", (ROOT / "port" / "runtime" / "saves.c").read_text())
    return check(waits == [0, 0, 0, saves.LEFT_SECONDS - 18] and said and int(said.group(1)) == saves.LEFT_SECONDS,
                 "the wait until a save clears an unfinished file away", "%s, %s" % (waits, said and said.group(1)))


def trouble_rules(folder):
    bad = closes(folder)
    for what, got, faults in RULES:
        bad += check(len(got) == faults, "%s: %d faults" % (what, faults), "; ".join(got) or "none found")
    return bad + new_save() + unfinished(folder)
