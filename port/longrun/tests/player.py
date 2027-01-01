"""Test how the player handles lost presses, slow menus, forgotten settings, timeouts and the way into a campaign level, and which
starts evening.py makes. Also check how a process's address space is measured, and when pads.py presses and releases a button.
Start with player() at the end, which evening_test.py calls. The made-up games are in made_up.py."""

import functools
import itertools
import pathlib
from types import SimpleNamespace
from unittest import mock

import pads
from evening import Evening
from person import addresses, reading, screens
from person.plans import Plans
from person.player import Kept
from person.reading import CAMPAIGN
from rules.troubles import RATE
from starts import linux
from tests.checks import check
from tests.made_up import Campaign, Endless, Lobby, MadeUpRun, Party, Screens, SignIn, play, player_settings


def presses(folder):
    player, fault, _ = play(folder, Screens(), lambda p: p.main_row(-1, screens.SETTINGS))
    bad = check(fault is None and player.lost == 0 and player.presses == 2, "the way to the settings in two presses",
                "%s, %d presses, %d lost" % (fault, player.presses, player.lost))
    game = Screens()

    def one_lost(p):
        yield from p.row(4)
        game.lost = 1
        yield from p.press("a-button", screens.SETTINGS)
    player, fault, events = play(folder, game, one_lost)
    bad += check(fault is None and player.lost == 1 and "LOST press 1" in events, "a press with no answer is made again", fault)
    player, fault, _ = play(folder, Screens(99), lambda p: p.press("a-button", screens.SETTINGS))
    bad += check(fault is not None and player.lost == 3, "a screen that never comes is given up", fault)

    def covered(p):
        # The main menu is visible throughout. Only the keyboard disappearing confirms the press.
        p.game.screens["2"] = screens.KEYBOARD
        yield from p.press("start-button", screens.MAIN, gone=screens.KEYBOARD)
    game = Screens(1)
    player, fault, _ = play(folder, game, covered)
    return bad + check(fault is None and player.presses == 2 and "2" not in game.screens,
                       "a screen behind the one in front is no answer to a press", fault)


def menus(folder):
    game = SignIn()
    player, fault, events = play(folder, game, lambda p: p.join(2, screens.SIGN_IN))
    bad = check(fault is None and "FAULT" not in events and game.slots[1] and game.screens == {"5.4": screens.SIGN_IN},
                "a second player joins though each screen comes late", "%s, %s" % (fault, game.screens))
    game = Lobby()
    player, fault, _ = play(folder, game, lambda p: p.pick(0, screens.MAPS, 1))
    bad += check(fault is None and game.side == 0 and "3.4" not in game.screens,
                 "a map picked: the way back is pressed only once the list is gone", "%s, side %d" % (fault, game.side))
    game = Party()
    player, fault, _ = play(folder, game, lambda p: p.to_menu())
    return bad + check(fault is None and game.screens["5.4"] == screens.MAIN, "four players leave the lobby for the main menu",
                       "%s, %s" % (fault, game.slots))


def faults(folder):
    def forgotten(p):
        p.expect = {1: player_settings(look_speed=4)}
        p.check_settings("in a test")
        yield from p.walk(3, [1])
    game = Screens()
    game.stick, game.state = (0, 0, 0, 0), reading.SHARED
    _, _, events = play(folder, game, forgotten)
    return check("FAULT player 1's settings forgotten" in events and "FAULT gamepad 1's stick" in events,
                 "a forgotten setting and an unread stick are called faults")


def given_up(folder):
    """Check that part() logs a scene that never ends as a fault and goes on, and that a plan always plays one round."""
    def steps(player):
        player.measure_at = lambda place: None        # The made-up game has no process to measure.
        return player.part("scene", player.played(40))
    player, fault, events = play(folder, Endless(), steps, 200)
    bad = check(fault is None and "FAULT gave up scene: no level to play came" in events and player.presses <= 6,
                "a scene that never ends is given up", "%s, %d presses" % (fault, player.presses))
    plays_first = player.another_round()
    player.lap = 1
    return bad + check(plays_first and not player.another_round(), "a plan plays one round though its time is over, and no second one")


def plan_stopped(folder):
    """Check that a plan which gives up outside part() is one fault, and that the start then ends the game."""
    game, seconds = Screens(), itertools.count()
    game.memory, game.sounds = SimpleNamespace(pid=-1, at=lambda name: None), lambda: (0,) * 6
    # The player waits for the title. Screens starts at the main menu and never shows it.
    run = linux.Run(SimpleNamespace(pictures=False), "evening", functools.partial(Plans, 1), lambda p: p.title(), folder / "stopped",
                    folder, 2000)
    run.folder.mkdir()
    run.began, run.begin, run.attach, run.status, run.end = 0, lambda: None, lambda: game.memory, lambda: None, mock.Mock()
    clock = SimpleNamespace(monotonic=lambda: next(seconds), sleep=lambda _: None)
    with mock.patch.object(linux, "Game", lambda memory: game), mock.patch.object(linux, "time", clock):
        run.go()
    events = (run.folder / "events.tsv").read_text()
    return check(run.faults == ["gave up: no title screen"] and events.count("FAULT") == 1 and run.end.call_count == 1,
                 "a plan that cannot go on says so and the game is closed", "%s, %s" % (run.faults, events[-300:]))


def levels(folder):
    """Check that the player resumes a campaign, begins another beside it, and presses again if the difficulty screen stays."""
    saved_tick = 500
    new_tick_limit = saved_tick - 1
    resumed_tick_limit = 9999
    bad = 0
    for what, new, deaf in (("the campaign goes on where it was left", False, None),
                            ("a new campaign begins beside the one that was left", True, None),
                            ("a press that the difficulties did not take is made again", True, screens.DIFFICULTY)):
        ticks = range(1, new_tick_limit) if new else range(saved_tick, resumed_tick_limit)
        kept, game = Kept(), Campaign(saved_tick, deaf)
        kept.place = "m", saved_tick

        def steps(player):
            yield from player.to_level(kept, new)
            yield from player.in_level()
        player, fault, _ = play(folder, game, steps)
        pending = player.progress.pending_resume
        bad += check(fault is None and game.state == CAMPAIGN and game.tick in ticks and (pending is None) == new, what,
                     "%s, tick %s, %s" % (fault, game.tick, pending))
    return bad


class Days(Evening):
    """Record the starts of a plan without a program. CLOSES is when each start closes its window, or None if none does."""

    def __init__(self, plan, closes):
        super().__init__(SimpleNamespace(out=pathlib.Path("."), seconds=1), plan)
        self.closes, self.starts = closes, []

    def start(self, person, steps, seconds, folder="run"):
        self.starts.append(folder)
        return SimpleNamespace(closed_at=self.closes)

    def judge_end(self, run, place):
        pass

    def tell_all(self, run, before=""):
        pass


def days():
    """Check that only the plan "evening" has a next day, and only if its player got as far as closing the window."""
    starts = []
    for plan, closes in (("evening", 5.0), ("evening", None), ("maps", 5.0)):
        case = Days(plan, closes)
        case.play()
        starts.append(case.starts)
    return check(starts == [["run", "next day"], ["run"], ["run"]], "the next day comes after an evening that came to its end", starts)


def room():
    """Check occupied space, the largest gap and the classification of a 32-bit process's mappings."""
    mb = 1 << 20
    got = [(1 * mb, 3 * mb, "r-xp", "/x/program.elf"), (3 * mb, 4 * mb, "rw-p", "[heap]"),
           (904 * mb, 914 * mb, "rw-s", "/memfd:x (deleted)"),
           (914 * mb, 916 * mb, "---p", ""), (3000 * mb, 3001 * mb, "rwxp", ""),
           (3001 * mb, 3001 * mb + 4096, "rw-p", ""),
           (4095 * mb, 4096 * mb, "r--p", "/x/some.so.1")]
    full = addresses.room(got)
    open_end = addresses.room(got[:3])
    bad = check(full == (17, 2084), "the addresses taken and the largest free piece", full)
    bad += check(open_end == (13, 3182), "a free piece at the end", open_end)
    want = {("libraries and programs", "to 4 MB"): (1, 2 * mb), ("the first heap", "to 1 MB"): (1, mb),
            ("shared memory", "to 32 MB"): (1, 10 * mb), ("held, not used", "to 4 MB"): (1, 2 * mb),
            ("code made at run time", "to 1 MB"): (1, mb), ("memory", "to 64 KB"): (1, 4096),
            ("libraries and programs", "to 1 MB"): (1, mb)}
    by_kind = addresses.kinds(got)
    return bad + check(by_kind == want, "what holds them, by kind and size", by_kind)


def button_times():
    """Check the down and release times and the deadline for release retries before the gamepad thread starts."""
    with mock.patch.object(pads.threading.Thread, "start"), mock.patch.object(pads.time, "monotonic", return_value=0):
        hands = pads.Pads()
        hands.do("+0 tap dpad-up", "+1 pad 2 tap a-button", "+1 press start-button", "+1 press b-button 0")
    expected_release_grace_seconds = 5
    want = []
    for at, pad, button, hold in ((0, 1, "dpad-up", .2), (1, 2, "a-button", .9),
                                  (2, 1, "start-button", .5), (3, 1, "b-button", 0)):
        release = at + hold
        want.extend([(at, pad, ["down", button], None), (release, pad, ["up", button], release + expected_release_grace_seconds)])
    got = [(a.when, a.pad, a.words, a.release_deadline) for a in sorted(hands.queue)]
    return check(got == want, "tap and press deadlines, including an immediate release", got)


def commands(events):
    """Return the gamepad commands in the order the player sent them."""
    return [line.split("\t")[2] for line in events.splitlines() if "\tdoes " in line]


def reconnecting(folder):
    """Keep the pad selection through a quick reconnect and one with a wait."""
    def steps(p):
        p.measure_at = mock.Mock()
        yield from p.replug_at_once(1, "menu")
        yield from p.pull(3, "menu", False)
        p.tap("a-button", 3)

    _, fault, events = play(folder, Screens(), steps)
    want = ["does +0 unplug, +0.004 plug", "does +0 pad 3 unplug", "does +0 pad 3 plug", "does +0 pad 3 tap a-button"]
    got = commands(events)
    return check(not fault and got == want, "select the same gamepad for unplug, plug and tap", got)


def walking(folder):
    """Check a full cycle of two players' presses, including the delay on the first pad only."""
    bad = 0
    for fire in (True, False):
        game = Screens()
        game.state, game.stick = reading.SHARED, None
        _, fault, events = play(folder, game, lambda p: p.walk(12, [1, 3], fire))
        turns = commands(events)
        shot = "+1 press right-trigger 1, +0 pad 3 press right-trigger 1"
        jump = "+1 press a-button 0.4, +0 pad 3 press a-button 0.4"
        bad += check(not fault and len(turns) == 4 and "press" not in turns[0] and
                     (turns[1].endswith(shot) if fire else "press" not in turns[1]) and turns[2].endswith(jump) and
                     turns[3] == "does +0 release, +0 pad 3 release", "walk and jump with fire=%s" % fire, turns)
    return bad


def shared_starts(folder):
    """Check that both split screen starts measure twelve seconds after shared_begins returns."""
    bad = 0
    for plan in ("shared", "party"):
        game = Lobby()
        game.state, game.tick = reading.SHARED, 100

        game.memory = SimpleNamespace(pid=-1, at=lambda name: None)
        audible = looping = buffers = 0
        playing_streams, paused_streams, streams = 2, 1, 7      # the first two have sound that waits to be played
        game.sounds = lambda: (audible, looping, playing_streams, paused_streams, buffers, streams)

        def start(p):
            return p.shared_game([1, 2], 0, "round") if plan == "shared" else p.party_game([1, 2], 0, True)
        _, fault, events = play(folder, game, start, 14)
        place = "round" if plan == "shared" else "2 players"
        # One second to settle on the lobby row, then twelve seconds of play.
        stops = (folder / "out" / "stops.tsv").read_text().splitlines()
        first = dict(zip(stops[0].split("\t"), stops[1].split("\t"))) if len(stops) > 1 else {}
        bad += check(not fault and "GAME with players [1, 2] on map A" in events and first.get("second") == "13" and
                     first.get("place") == place + " start" and first.get("settings") == "3/0/0 - - -" and
                     first.get("total streams") == "7" and first.get("ticks a second") == "%.1f" % RATE,
                     "record the start of a %s game" % plan, first)
    return bad


def levels_together(folder):
    """Check how several players enter a campaign level and leave through the title screen.
    One gamepad disconnects after play passes halfway. The first player's solo campaign must
    resume where that player left it."""
    def fresh_player():
        """Give each independent check its own player, game screens and run."""
        return Plans(1, Screens(), MadeUpRun(folder))

    bad = 0
    for place, row in ((None, 1), (("key", 100), 2)):
        player, kept = fresh_player(), Kept()
        kept.place = place
        player.main_row = lambda *args: ()
        player.choose = lambda row, screen: [row]
        player.sign_in = lambda *pads: [pads]
        player.tap = mock.Mock()
        steps = list(player.to_level_together(kept, 2, 3, 4))
        bad += check(steps == [row, (2, 3, 4)] and player.tap.call_count == 1,
                     "a level for four %s a campaign to resume" % ("beside" if place else "without"), steps)
    player = fresh_player()
    player.now, player.game.state = 0, CAMPAIGN

    def walk(seconds, pads):
        player.now += seconds
        yield "walk"
    player.walk, player.until = walk, lambda *args: ()
    player.measure_at = player.check_settings = lambda *args: None
    player.pull = lambda pad, place, asks, held, pauses: [(pad, asks, pauses)]
    steps = list(player.play_together([1, 2, 3, 4], 360, "level of 4", 180))
    bad += check(steps == ["walk"] * 4 + [(3, True, True)] + ["walk"] * 4,
                 "one of four gamepads goes once, in the middle of the level", steps)
    player.to_level_together = lambda kept, *pads: ["level with %s" % (pads,)]
    player.in_level = player.played = lambda: ()
    player.play_together = lambda pads, *args: ["plays"]
    player.quit_campaign = lambda way_out: ["quits to 0x%x" % way_out]
    player.begin = lambda kept: ["back to the main menu"]
    steps = list(player.level_together(Kept(), [1, 2, 3], 60, "level of 3"))
    bad += check(steps == ["level with (2, 3)", "plays", "quits to 0x%x" % screens.TITLE, "back to the main menu"],
                 "a level of several is quit to the title, and the first player comes back from there", steps)
    player, kept, own = fresh_player(), Kept(), ("own", 100)

    def campaign(kept, new, seconds):
        player.keep_place(kept)
        kept.place = own if new else kept.place
        yield "own campaign"

    def level(kept, pads, seconds, place):
        player.level, player.progress.pending_resume = "shared", ("B", 7, True)     # (as on leaving the campaign)
        yield "level for %d" % len(pads)
    player.campaign, player.level_together, player.to_menu = campaign, level, lambda: ()
    player.now = player.length + 1                      # time is up, but another_round allows the first round
    steps = list(player.levels_together(kept, 4))
    return bad + check(steps == ["own campaign", "level for 4", "own campaign"] and kept.place == own,
                       "the own campaign goes on where it was left, not where the level for four was", "%s, %s" % (steps, kept.place))


def own_pictures(folder):
    """Check that two starts side by side keep pictures of their own frames."""
    kept = []
    for name in ("one", "other"):
        (folder / name).mkdir()
        run = MadeUpRun(folder / name)
        run.frame = str(folder / name / "frame.bmp")
        pathlib.Path(run.frame).write_text(name)
        kept.append((Plans(1, Screens(), run), run))
    got = [(run.folder / "pictures" / (player.picture("the menu") + ".bmp")).read_text() for player, run in kept]
    return check(got == ["one", "other"], "two games side by side keep pictures of their own", got)


def tick_waits(folder):
    """A reset or pause ends the extra wait for game ticks without answering a press."""
    game = Screens()
    results = []

    def waits(p):
        game.tick = 100
        yield from p.settle(1)
        results.append(p.now)
        results.append((yield from p.answered(lambda: False, 0)))
        results.append(p.now)
        game.paused = True
        results.append((yield from p.answered(lambda: False, 0)))
        results.append(p.now)

    def backwards():
        game.tick -= 1
    game.look = backwards
    play(folder, game, waits)
    return check(results == [1, False, 2, False, 2], "a reset or pause ends the wait for ticks", results)


def player(folder):
    return last_lobby_press_and_resume() + presses(folder) + menus(folder) + faults(folder) + given_up(folder) + plan_stopped(folder) + levels(folder) + \
        days() + room() + button_times() + reconnecting(folder) + walking(folder) + shared_starts(folder) + \
        levels_together(folder) + own_pictures(folder) + tick_waits(folder)


def last_lobby_press_and_resume():
    """Try each first appearance of the lobby and carry both kinds of resume point through a fresh player."""
    from person.player import Player
    from person.hands import GaveUp
    bad = 0

    def wait(test, seconds):
        """Sample the screen after each press without advancing a real clock."""
        yield
        return test()

    for after in range(6):
        presses = []
        p = SimpleNamespace(to_statistics=lambda: (), wait=lambda seconds: (), measure_at=lambda where: None,
                            shows=lambda _: len(presses) == after, tap=presses.append, until=wait)
        try:
            list(Player.end_shared(p))
            returned = True
        except GaveUp:
            returned = False
        bad += check(returned == (after <= 4) and len(presses) == min(after, 4), "lobby visible after %d presses" % after)
    for saved in (False, True):
        kept = Kept()
        p = SimpleNamespace(progress=SimpleNamespace(pending_resume=("A", 100, saved)), level="level")
        Player.keep_place(p, kept)
        q = SimpleNamespace(progress=SimpleNamespace(pending_resume=None), game=SimpleNamespace(letter_for=lambda key: "B"),
                            keep_place=lambda _: None, main_row=lambda *args: (), row=lambda _: (), tap=lambda _: None)
        list(Player.to_level(q, kept))
        bad += check(q.progress.pending_resume == ("B", 100, saved), "resume after leaving with checkpoint %s" % saved)
    return bad
