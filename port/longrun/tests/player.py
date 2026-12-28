"""Test how evening.py's player handles lost presses, slow menus, forgotten settings and timeouts.
Also check how it measures a process's address space."""

from types import SimpleNamespace
from unittest import mock

import evening
import pads
from person import addresses, reading, screens
from person.hands import GaveUp
from tests.checks import check
from tests.made_up import Endless, Lobby, Screens, SignIn, play, player_settings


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
    return bad + check(fault is None and game.side == 0 and "3.4" not in game.screens,
                       "a map picked: the way back is pressed only once the list is gone", "%s, side %d" % (fault, game.side))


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
    """Check that part() logs a scene timeout in events.tsv and catches GaveUp."""
    def steps(player):
        player.stop = lambda place: None        # The made-up game has no process to measure.
        return player.part("scene", player.skip_scene(40))
    player, fault, events = play(folder, Endless(), steps, 200)
    return check(fault is None and "GAVE UP scene: the scene did not end in 40 s" in events and player.presses <= 6,
                 "a scene that never ends is given up", "%s, %d presses" % (fault, player.presses))


def plan_stopped(folder):
    """Check that a GaveUp outside part() is logged and raised once.
    The next call to evening.play must ask the game to exit."""
    memory = mock.Mock(pid=12, sound=reading.SOUND_LINUX)
    before, raised = folder / "before", 0
    before.mkdir()
    (before / "kept.tsv").write_text("3/0/0\tkey\t100\n")
    # The "again" plan waits for the title. Screens starts at the main menu and never shows the title.
    with mock.patch.object(evening, "Game", lambda memory: Screens()), mock.patch.object(evening.os, "kill") as kill, \
            mock.patch.dict(evening.PLAYER, player=None, steps=None, ended=False):
        for second in range(400):
            try:
                evening.play(float(second), memory, ["again", str(folder / "pad.txt"), str(folder / "again"), str(before)])
            except GaveUp:
                raised += 1
            if kill.called:
                break
    events = (folder / "again" / "events.tsv").read_text()
    return check(raised == 1 and [call.args[0] for call in kill.mock_calls] == [12] and
                 events.count("FAULT the plan ended before its end: GaveUp") == 1,
                 "a plan that cannot go on says so and the game is closed", "%d, %s, %s" % (raised, kill.mock_calls, events[-300:]))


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
    """Check the down, release and last possible release times before the gamepad thread starts."""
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
        p.stop = mock.Mock()
        yield from p.quick(1, "menu")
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
    """Check that both ways to play split screen measure the start twelve seconds after play begins."""
    bad = 0
    for plan in ("shared", "party"):
        game = Lobby()
        game.state, game.tick = reading.SHARED, 100

        game.memory = SimpleNamespace(pid=-1)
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
                     first.get("total streams") == "7",
                     "record the start of a %s game" % plan, first)
    return bad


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
    return presses(folder) + menus(folder) + faults(folder) + given_up(folder) + plan_stopped(folder) + room() + \
        button_times() + reconnecting(folder) + walking(folder) + shared_starts(folder) + tick_waits(folder)
