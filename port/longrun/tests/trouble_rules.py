"""Test how trouble.py reaches the opening screens and detects a missing profile or changed settings.
Check its rules for closing the window, sleep, sound loss and interrupted saves with examples that pass and fail.
Also check how it resumes a level and searches for a script thread.

Start at trouble_rules() for the order of the checks. RULES lists the examples and their expected fault counts."""

import copy
import itertools
import os
import re
import signal
from types import SimpleNamespace
from unittest import mock

from person import reading, screens
from person.player import Kept, Player
from person.troubled import Troubled
from rules import saves
from rules.places import CASES, CLOSES, KILLS, PLACES
from rules.troubles import CUT_OFF, judge_card, judge_cards, judge_close, judge_folder, judge_killed, judge_sign_out, judge_sleep
from starts.wine import UnderWine
from tests.checks import ROOT, check
from tests.made_up import MadeUpRun, Opening, Screens, player_settings, troubled
from trouble import Trouble

CLOSED, LEFT_FIRST = ("port window: the window was closed; the game ends",
                      "port window: the window was closed in a campaign level: leaving")
DRIVES, LOST = "port runtime: drives: x", "sound: pulse output: no sound device now, silence until one opens"
BACK = "sound: pulse output: a sound device opened, playing on it"
STOPPED = "sound: pulse output: the host stopped %d times"
WINDOWS_CTRL_C = -1073741510     # Signed status as reported by a Windows batch file.
WINE_ENDS, WINE_KILLED = UnderWine.usual_end, UnderWine.killed_end


def sleep_case(tick_after_wait, state_after_wait=reading.CAMPAIGN):
    """The faults of a sleep in a campaign level after which the game stood at tick 100 and had eight seconds to go on."""
    return judge_sleep("level", tick_on_waking=100, tick_after_wait=tick_after_wait, seconds=8.0,
                       state_before_sleep=reading.CAMPAIGN, state_after_wait=state_after_wait)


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
    ("a close on a busy machine", judge_close("maps", 13, -signal.SIGINT, [CLOSED]), 0),
    ("a close whose end is cut off", judge_close("maps", 16, -signal.SIGINT, [
        CLOSED, "port runtime: the program's end did not finish in 15 s; the process ends at once"]), 1),
    ("the same under Wine", judge_close("maps", 16, WINDOWS_CTRL_C, [
        CLOSED, "port windows: the exit-time functions did not finish in 15 s; the process ends at once"], WINE_ENDS), 1),
    ("a sign-out", judge_sign_out(1, WINDOWS_CTRL_C, [], WINE_ENDS, WINE_KILLED), 0),
    ("a sign-out that Windows does not wait for", judge_sign_out(5, WINE_KILLED, [], WINE_ENDS, WINE_KILLED), 1),
    ("a sign-out that the program outlives", judge_sign_out(80, None, [], WINE_ENDS, WINE_KILLED), 1),
    ("a sign-out that crashes", judge_sign_out(1, 5, ["port runtime: crash: signal 11"], WINE_ENDS, WINE_KILLED), 2),
    ("a sleep", sleep_case(340), 0),
    ("a sleep on a slow machine", sleep_case(160), 0),
    ("a sleep that is made up for", sleep_case(1000), 1),
    ("a sleep it does not wake from", sleep_case(100), 1),
    ("a sleep that ends the level", sleep_case(340, state_after_wait=reading.MENU), 1),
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


def cut_off():
    """Check that the Linux and Windows runtime headers contain the words judge_close looks for
    when the program runs out of time during shutdown."""
    runtime = ROOT / "port" / "runtime"
    lacking = [name for name in ("program_end_linux.h", "windows/start_exit.h") if CUT_OFF not in (runtime / name).read_text()]
    return check(not lacking, "the log's line about an end that is cut off", ", ".join(lacking))


def new_save():
    """After a kill, count the new save if the file changed or a .port-whole file remains."""
    counts = [judge_killed(-signal.SIGKILL, -signal.SIGKILL, {"a": 1}, {"a": now}, left)[1] for now, left in (
        (1, []), (1, ["a.port-new-1"]), (2, []), (1, ["a.port-whole"]))]
    return check(counts == [False, False, True, True], "which save counts after a kill: the new one once its file is whole", counts)


def unfinished(folder):
    """Check the wait before the next save can clear its own unfinished files.
    seconds_until_old_enough adds two seconds to the age limit, so a 20-second-old file leaves LEFT_SECONDS - 18."""
    left, now = folder / "left", 1000000.0
    (left / "u" / "1").mkdir(parents=True)
    waits = [saves.seconds_until_old_enough(left, now)]
    for name, age in (("a", 500), ("a.port-new-1", 90), ("a.port-new-2", 20), ("a.port-whole", 2)):
        (left / "u" / "1" / name).write_text(name)
        os.utime(left / "u" / "1" / name, (now - age, now - age))
        # The cleanup delay depends on timestamps alone, even when an installed save cannot be read.
        with mock.patch("pathlib.Path.read_bytes", side_effect=PermissionError):
            waits.append(saves.seconds_until_old_enough(left, now))
    said = re.search(r"#define PORT_SAVE_LEFT_SECONDS (\d+)", (ROOT / "port" / "runtime" / "saves.c").read_text())
    expected = [0, 0, 0, saves.LEFT_SECONDS - 18, saves.LEFT_SECONDS]
    return check(waits == expected and said and int(said.group(1)) == saves.LEFT_SECONDS,
                 "the wait until a save clears an unfinished file away", "%s, %s" % (waits, said and said.group(1)))


def unfinished_at_exit(folder):
    """Check that close, leave and sign_out report pending saves after any fault in the exit itself."""
    case = Trouble(SimpleNamespace(out=folder, windows=True), "signed-out")
    case.kept, case.tell_all = Kept(), mock.Mock()
    drive = case.drives / "u"
    drive.mkdir(parents=True)
    (drive / "save").touch()
    (drive / "save.port-new-1").touch()
    (drive / "other.port-whole").touch()
    bad = 0
    for finish, action in ((case.close, "close"), (case.leave, "close"), (case.sign_out, "sign-out")):
        run = SimpleNamespace(closed_at=None, left_after=0, ended_with=None, lines=list, faults=[], told=[])
        case.start = mock.Mock(return_value=run)
        finish("main menu")
        expected = ["it did not come to the " + action, "2 files of a save that was not finished are left"]
        bad += check(run.faults == expected, "unfinished saves after %s" % finish.__name__, run.faults)
    return bad


def saved_map(folder):
    """Check that a map keeps its letter, the short name that Game.letter_for gives it for one session.
    The map to resume gets its letter before the first reading. The readings then give another map,
    the resumed one, no map and the other one again."""
    memory, kept = mock.Mock(), Kept()
    memory.word.return_value = 1
    memory.bytes.return_value = b"old"
    previous = reading.Game(memory)
    previous.look_at_play()
    kept.place = previous.map_key, 100
    game = reading.Game(memory)
    player = Player(game, MadeUpRun(folder))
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
    player = Player(game, MadeUpRun(folder))
    player.choose = player.wait = player.take = lambda *args: ()
    player.tap = mock.Mock()
    got = []

    def change():
        for slot in (None, player_settings(inverted=1)):
            game.slots[0] = slot
            got.append((yield from player.new_look_speed()))
    list(change())
    return check(got == [None, "4/1/0"], "look speed with and without a signed-in player", got)


def sign_outs(folder):
    """The user signs out in the main menu once the level is left, or in the level, whose play since the last save is lost."""
    bad = 0
    for place, left in (("main menu", ("key", 200)), ("in the level", ("key", 100))):
        run, kept = MadeUpRun(folder), Kept()
        player, kept.place, run.sign_out = Troubled(Screens(), run), ("key", 100), mock.Mock()
        player.from_title_to_level = lambda kept: ["plays"]

        def leave(kept):
            kept.place = "key", 200
            yield "leaves"
        player.leave_level = leave
        steps = list(itertools.takewhile(bool, player.signed_out_at(place, kept)))
        bad += check(steps == ["plays"] + ["leaves"] * (place == "main menu") and kept.place == left and run.sign_out.call_count == 1,
                     "signed out of Windows in %s" % place.removeprefix("in "), "%s, %s" % (steps, kept.place))
    return bad


class Listed(Trouble):
    """A case that writes down the kind of each of its starts and plays none."""

    def __init__(self, name):
        self.name, self.args, self.starts = name, SimpleNamespace(place=None), []

    def leave(self, name):
        self.kept.place = "key", 100
        self.starts.append("leave")

    def close(self, place):
        self.starts.append("close")

    def gamepads(self, begins):
        self.starts.append("gamepads")

    def sign_out(self, place):
        self.starts.append("sign_out")

    def kill(self, name, moment):
        self.starts.append("kill")

    def trouble(self, steps):
        self.starts.append("trouble")


def kinds_of_start():
    """Check that Trouble.play() calls the expected methods in order for each case.
    This checks which methods start the case, but not which steps trouble() receives."""
    expected = {name: ["trouble"] for name in ("sleep-stop", "sleep-night", "card", "folder-closed",
                                                "folder-marked", "folder-no-new", "folder-full")}
    expected.update({name: ["close"] * len(places) for name, places in CLOSES.items()})
    expected.update({"gamepads": ["gamepads"] * len(PLACES["gamepads"]), "signed-out": ["sign_out"] * len(PLACES["signed-out"]),
                     "killed-saving": ["leave" if moment is None else "kill" for moment in KILLS]})
    wrong = [] if sorted(CASES) == sorted(expected) else ["cases: %s" % (CASES,)]
    for name in CASES:
        case = Listed(name)
        case.play()
        if not case.starts or case.starts != expected.get(name):
            wrong.append("%s: %s" % (name, case.starts))
    return check(not wrong, "each case makes its own kind of start", "; ".join(wrong))


def level_entries(folder):
    """Both paths to a save wait for the level and skip scenes before walking without firing."""
    player, kept = Troubled(Screens(), MadeUpRun(folder)), Kept()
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
    player = Troubled(game, MadeUpRun(folder))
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
    bad += kinds_of_start() + cut_off() + new_save() + unfinished(folder) + unfinished_at_exit(folder)
    return bad + saved_map(folder) + look_speed(folder) + sign_outs(folder) + level_entries(folder) + thread_search(folder)
