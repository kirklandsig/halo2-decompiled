"""Test how trouble.py reaches the opening screens and detects a missing profile or changed settings.
Check its rules for closing the window, sleep, sound loss and interrupted saves with examples that pass and fail.
Also check how it resumes a level and searches for a script thread."""

import copy
import itertools
import os
import re
import signal
from unittest import mock

from person import reading, screens
from person.careful import Careful, Kept
from person.troubled import Troubled
from rules import saves
from rules.troubles import judge_card, judge_cards, judge_close, judge_folder, judge_killed, judge_sleep
from starts.wine import UnderWine
from tests.checks import ROOT, check
from tests.made_up import Asked, Opening, Screens, player_settings, troubled

CLOSED, LEFT_FIRST = ("port window: the window was closed; the game ends",
                      "port window: the window was closed in a campaign level: leaving")
DRIVES, LOST = "port runtime: drives: x", "sound: pulse output: no sound device now, silence until one opens"
BACK = "sound: pulse output: a sound device opened, playing on it"
STOPPED = "sound: pulse output: the host stopped %d times"
WINDOWS_CTRL_C = -1073741510     # Signed status as reported by a Windows batch file.
WINE_ENDS = UnderWine.usual_end
# (what happened, the rule's faults, how many they must be)
RULES = (
    ("a close in a menu", judge_close("main", 1, -signal.SIGINT, [CLOSED]), 0),
    ("a close in a level", judge_close("level", 9, -signal.SIGINT, [LEFT_FIRST, CLOSED]), 0),
    ("a close in a level that is not left first", judge_close("level", 1, -signal.SIGINT, [CLOSED]), 1),
    ("a close in a campaign of two", judge_close("campaign of two", 1, -signal.SIGINT, [CLOSED]), 0),
    ("a close in a campaign of two that is left first", judge_close("campaign of two", 9, -signal.SIGINT, [LEFT_FIRST, CLOSED]), 1),
    ("a close that crashes", judge_close("maps", 1, -signal.SIGSEGV, [CLOSED, "port runtime: crash: signal 11"]), 2),
    ("a close that never ends", judge_close("maps", 80, None, [CLOSED]), 1),
    ("a close under Wine", judge_close("main", 1, WINDOWS_CTRL_C, [CLOSED], WINE_ENDS), 0),
    ("an end under Wine that was no close", judge_close("main", 1, 0, [CLOSED], WINE_ENDS), 1),
    ("a close that takes long", judge_close("maps", 30, -signal.SIGINT, [CLOSED]), 1),
    ("a sleep", judge_sleep("x", tick_on_waking=100, tick_after_wait=340, seconds=8.0,
                            state_before_sleep="m", state_after_wait="m"), 0),
    ("a sleep on a slow machine", judge_sleep("x", tick_on_waking=100, tick_after_wait=160, seconds=8.0,
                                              state_before_sleep="m", state_after_wait="m"), 0),
    ("a sleep that is made up for", judge_sleep("x", tick_on_waking=100, tick_after_wait=1000, seconds=8.0,
                                                state_before_sleep="m", state_after_wait="m"), 1),
    ("a sleep it does not wake from", judge_sleep("x", tick_on_waking=100, tick_after_wait=100, seconds=8.0,
                                                  state_before_sleep="m", state_after_wait="m"), 1),
    ("a sleep that ends the level", judge_sleep("x", tick_on_waking=100, tick_after_wait=340, seconds=8.0,
                                                state_before_sleep="m", state_after_wait="n"), 1),
    ("a card that comes back", judge_card(ticks=29, heard_before=5, heard_after=6, lines=[LOST, BACK]), 0),
    ("a card that stays away", judge_card(ticks=29, heard_before=5, heard_after=0, lines=[LOST]), 2),
    ("a card the game waits for", judge_card(ticks=0, heard_before=5, heard_after=5, lines=[LOST, BACK]), 1),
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
    ("a kill before the new save counts",
     judge_killed(-signal.SIGKILL, -signal.SIGKILL, {"a": 1, "b": 2}, {"a": 1, "b": 2}, ["b.port-new-1"])[0], 0),
    ("a kill the program outlived", judge_killed(-signal.SIGINT, -signal.SIGKILL, {"a": 1}, {"a": 1}, [])[0], 1),
    ("a kill that costs a file", judge_killed(-signal.SIGKILL, -signal.SIGKILL, {"a": 1, "b": 2}, {"a": 1}, [])[0], 1))


def closes(folder):
    bad = 0
    settings_kept = Kept()
    for place, screen in (("title", screens.TITLE), ("players", screens.PROFILES), ("name", screens.KEYBOARD),
                          ("main", screens.MAIN), ("settings", screens.SETTINGS)):
        game = Opening()
        kept = settings_kept if place == "settings" else Kept()
        run = troubled(folder, game, lambda p: p.close_at(place, kept))
        bad += check(run.closed == 1 and game.screens["5.4"] == screen and not run.faults, "the window closed at %s" % place,
                     "%s, %s, %s" % (run.closed, game.seen(), run.faults))

    def next_start(game):
        """Give each restart a copy of the profile and settings expected after the settings-screen case."""
        return troubled(folder, game, lambda p: p.close_at("main", copy.copy(settings_kept)))
    run = next_start(Opening(new=False))
    bad += check(run.closed == 1 and not run.faults, "the next start finds the player and the settings", run.faults)
    run = next_start(Opening(new=False, settings=player_settings(look_speed=5)))
    bad += check(len(run.faults) == 1 and "settings" in run.faults[0], "other settings are a fault", run.faults)
    run = next_start(Opening())
    return bad + check(run.faults and "profile is gone" in run.faults[0], "a player who is gone is a fault", run.faults)


def new_save():
    """After a kill, count the new save if the file changed or a .port-whole file remains."""
    counts = [judge_killed(-signal.SIGKILL, -signal.SIGKILL, {"a": 1}, {"a": now}, left)[1] for now, left in (
        (1, []), (1, ["a.port-new-1"]), (2, []), (1, ["a.port-whole"]))]
    return check(counts == [False, False, True, True], "which save counts after a kill: the new one once its file is whole", counts)


def unfinished(folder):
    """Check the wait before the next save can clear its own unfinished files.
    left_too_young adds two seconds to the age limit, so a 20-second-old file leaves LEFT_SECONDS - 18."""
    left, now = folder / "left", 1000000.0
    (left / "u" / "1").mkdir(parents=True)
    waits = [saves.left_too_young(left, now)]
    for name, age in (("a", 500), ("a.port-new-1", 90), ("a.port-new-2", 20), ("a.port-whole", 2)):
        (left / "u" / "1" / name).write_text(name)
        os.utime(left / "u" / "1" / name, (now - age, now - age))
        # The cleanup delay depends on timestamps alone, even when an installed save cannot be read.
        with mock.patch("pathlib.Path.read_bytes", side_effect=PermissionError):
            waits.append(saves.left_too_young(left, now))
    said = re.search(r"#define PORT_SAVE_LEFT_SECONDS (\d+)", (ROOT / "port" / "runtime" / "saves.c").read_text())
    expected = [0, 0, 0, saves.LEFT_SECONDS - 18, saves.LEFT_SECONDS]
    return check(waits == expected and said and int(said.group(1)) == saves.LEFT_SECONDS,
                 "the wait until a save clears an unfinished file away", "%s, %s" % (waits, said and said.group(1)))


def saved_map(folder):
    """Reserve a resumed map's letter before the first reading, then revisit it after another map."""
    memory, kept = mock.Mock(), Kept()
    memory.word.return_value = 1
    memory.bytes.return_value = b"old"
    previous = reading.Game(memory)
    previous.look_at_play()
    kept.place = previous.map_key, 100
    game = reading.Game(memory)
    player = Careful(game, Asked(folder))
    player.main_row = player.row = lambda *args: ()
    player.tap = mock.Mock()
    list(player.to_level(kept))
    memory.bytes.side_effect = [b"new", b"old", b"", b"new"]
    letters = []
    for _ in range(4):
        game.look_at_play()
        letters.append(game.map)
    return check(player.progress.pending_resume == ("A", 100, True) and letters == ["B", "A", None, "B"],
                 "a saved map keeps its letter across readings", letters)


def look_speed(folder):
    """An unreadable speed stays unknown. Changing speed keeps the other settings."""
    game = Screens()
    player = Careful(game, Asked(folder))
    player.choose = player.wait = player.take = lambda *args: ()
    player.tap = mock.Mock()
    got = []

    def change():
        for slot in (None, player_settings(inverted=1)):
            game.slots[0] = slot
            got.append((yield from player.new_look_speed()))
    list(change())
    return check(got == [None, "4/1/0"], "look speed with and without a signed-in player", got)


def level_entries(folder):
    """Both paths to a save wait for the level and skip scenes before walking without firing."""
    player, kept = Troubled(Screens(), Asked(folder)), Kept()
    player.begin = lambda kept: ["begin"]
    player.to_level = lambda kept: ["new"]
    player.goes_on_at = lambda place: [place]
    player.in_level = lambda: ["ready"]
    player.played = lambda: ["skip"]
    player.walk = lambda seconds, pads, fire: [(seconds, pads, fire)]
    bad = 0
    for place in (None, ("key", 100)):
        kept.place = place
        steps = list(itertools.islice(player.killed(kept, 5), 5))
        bad += check(steps == ["begin", place or "new", "ready", "skip", (12, [1], False)],
                     "play before saving a %s campaign" % ("resumed" if place else "new"), steps)
    return bad


def thread_search(folder):
    """A negative record count searches nothing. A large one stops at the last possible thread."""
    memory = mock.Mock()
    game = reading.Game(memory)
    player = Troubled(game, Asked(folder))
    thread_limit, record_size = 320, 0x418
    count_offset, data_offset, script_offset = 0x38, 0x44, 4
    pool_pointer, pool, data = 4, 100, 200
    memory.at.return_value = pool_pointer
    last = data + (thread_limit - 1) * record_size
    beyond = last + record_size
    words = {pool_pointer: pool, pool + count_offset: -1, pool + data_offset: data,
             last: 1, last + script_offset: 7, beyond: 1, beyond + script_offset: 8}
    memory.word.side_effect = lambda address, *args: words.get(address, 0)
    empty = player.thread_of(7)
    words[pool + count_offset] = thread_limit + 1
    return check(empty is None and player.thread_of(7) == last and player.thread_of(8) is None,
                 "the script thread search stays within the pool")


def trouble_rules(folder):
    bad = closes(folder)
    for what, got, faults in RULES:
        bad += check(len(got) == faults, "%s: %d faults" % (what, faults), "; ".join(got) or "none found")
    bad += new_save() + unfinished(folder)
    return bad + saved_map(folder) + look_speed(folder) + level_entries(folder) + thread_search(folder)
