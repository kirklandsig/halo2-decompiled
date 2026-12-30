"""port/winplay/tests/test_games.py checks games.py for two players on a split screen or a host and guests
over the network.
The checks cover the taps that set the score to win and the time limit in the lobby, and the account of each game's end.
LobbyLists is a made-up lobby. StandInPlanner and MenuRun stand in for port/online's planner and its menu_run.py."""

import os
import subprocess
import sys

from winplay.paths import load_script
from winplay.tests.support import HERE, check


def load_games():
    """Return a fresh copy of the games.py module for one check."""
    return load_script("winplay_games_test", os.path.join(HERE, "games.py"))


class LobbyLists:
    """A made-up game that shows the lobby and the lists behind it, and moves by the taps it is sent.
    The lists are the squad settings, the game options and a setting's values. read() gives what games.Lobby's does.
    Each row of the game options is a setting's number. The score to win has the number of the kind of game. 7 and 9 are
    two settings that games.py must not open."""

    SCORES = [0, 1, 5, 10, 15, 25, 50]
    TIME_LIMITS = [0, 300, 480, 900]

    def __init__(self, games, kind=2, points=25, limit=480):
        self.g, self.kind, self.now = games, kind, {kind: points, games.TIME_SETTING: limit}
        self.stack, self.row, self.setting = [games.SCREEN_LOBBY], 1, None
        self.rows = [7, kind, games.TIME_SETTING, 9]

    def values(self):
        return self.TIME_LIMITS if self.setting == self.g.TIME_SETTING else self.SCORES

    def read(self, copy):
        top = self.stack[-1]
        return {"top": top, "row": self.row, "variant": (self.kind, self.now[self.kind], self.now[self.g.TIME_SETTING]),
                "rows": self.rows if top == self.g.SCREEN_OPTIONS else [],
                "setting": self.setting if top == self.g.SCREEN_VALUES else None,
                "values": self.values() if top == self.g.SCREEN_VALUES else []}

    def tap(self, button):
        g, top = self.g, self.stack[-1]
        if button in ("dpad-down", "dpad-up"):
            self.row += 1 if button == "dpad-down" else -1
        elif button in ("dpad-right", "dpad-left"):
            self.row = 2 if button == "dpad-right" else 1
        elif button == "b-button":
            self.stack.pop()
            assert self.stack, "the lobby was left"
            self.row = {g.SCREEN_LOBBY: 2, g.SCREEN_SQUAD: g.SQUAD_OPTIONS_ROW, g.SCREEN_OPTIONS: 1}[self.stack[-1]]
        elif top == g.SCREEN_LOBBY:
            assert self.row == 2, "the game was started by the options' step"
            self.stack.append(g.SCREEN_SQUAD)
            self.row = 1
        elif top == g.SCREEN_SQUAD:
            assert self.row == g.SQUAD_OPTIONS_ROW, "another entry of the squad settings opened"
            self.stack.append(g.SCREEN_OPTIONS)
            self.row = 1
        elif top == g.SCREEN_OPTIONS:
            self.setting = self.rows[self.row - 1]
            assert self.setting in self.now, "another setting opened"
            self.stack.append(g.SCREEN_VALUES)
            self.row = 1
        else:
            self.now[self.setting] = self.values()[self.row - 1]
            self.stack.pop()
            self.row = self.rows.index(self.setting) + 1


class StandInPlanner:
    """In the place of menu_planner.py's Planner: it notes its own steps and hands the taps to the made-up lobby."""

    def __init__(self, copy, plan):
        self.copy, self.steps, self.index, self.wait_until = copy, plan, 0, 0
        self.shown, self.since, self.stopped, self.notes, self.passed = None, None, None, [], []
        self.game = self.lobbies["image"]

    def step(self, t, screens, history):
        self.passed.append(self.index)

    def note(self, t, text):
        self.notes.append(text)

    def tap(self, t, button, why):
        self.game.tap(button)

    def halt(self):
        self.stopped, self.index = self.index + 1, len(self.steps)


class MenuRun:
    """A stand-in for the menu planner and its settings."""
    Planner, LOBBY_SCREEN, SETTLE, MOVE_WAIT = StandInPlanner, "lobby", 1.0, 2.0


def planner_for(games, lobby, plan):
    """games.py's planner at the head of PLAN, with a made-up LOBBY in the copy it steers."""
    made = games.with_options(MenuRun, None)
    made.lobbies["image"] = lobby
    return made(type("Copy", (), {"windows": ("image", "map")})(), plan)


def tap_through(planner, screens):
    """Run the planner twice a second until it finishes its first step, gives up or reaches 400 seconds.
    Return the simulated time of the next poll, half a second after the last call."""
    t = 0.0
    while planner.index == 0 and planner.stopped is None and t < 400:
        planner.step(t, screens if len(planner.game.stack) == 1 else ("another",), [])
        t += 0.5
    return t


@check
def games_options():
    """games.py: the score to win and the time limit set through the lobby's lists, begun from a lobby shown alone or with
    another screen under it."""
    g = load_games()
    assert g.nearest([0, 1, 5, 25], 5) == 2 and g.nearest([0, 300, 480], 360) == 1
    assert g.nearest([0, 5], 0) == 0 and g.nearest([1, 5], 0) is None and g.nearest([0], 5) is None
    for wanted, screens, got in (((5, 0), ("lobby",), (5, 0)), ((0, 300), ("under", "lobby"), (0, 300)),
                                 ((7, 0), ("under", "lobby"), (5, 0))):
        game = LobbyLists(g)
        planner = planner_for(g, game, [("options",) + wanted, ("next",)])
        t = tap_through(planner, screens)
        assert (game.now[game.kind], game.now[g.TIME_SETTING]) == got, (wanted, game.now, planner.notes)
        assert planner.index == 1 and game.stack == [g.SCREEN_LOBBY] and game.row == 1, (game.stack, game.row, t)
        planner.step(t + 5, screens, [])
        assert planner.passed == [1], "the steps of menu_run.py's own do not go on"
    return "three lobbies set"


@check
def games_menu_focus():
    """Check that games.py reads the main menu's focus once, before the menu planner's own step moves it.
    The menu restores the last item chosen from global preferences. The step waits until the focus can be read."""
    g = load_games()
    menu = LobbyLists(g)
    menu.main_menu = lambda copy: menu.item
    planner = planner_for(g, menu, [("menu", 2), ("next",)])
    planner.focus = 0
    for item, passes, focus in ((None, 0, 0), (2, 1, 2), (3, 2, 2)):
        menu.item = item
        planner.step(1.0, ("menu",), [])
        assert (len(planner.passed), planner.focus) == (passes, focus), "the main menu's focus is read once, and first"
    return "waited for until it can be read, then left alone"


@check
def games_lobby_stuck():
    """games.py: a lobby that takes no press ends the plan after a while."""
    g = load_games()
    stuck = LobbyLists(g)
    stuck.tap = lambda button: None
    planner = planner_for(g, stuck, [("options", 5, 0), ("next",)])
    t = tap_through(planner, ("lobby",))
    assert planner.stopped == 1 and g.OPTION_SECONDS < t < g.OPTION_SECONDS + 10, (planner.stopped, t)
    return "given up after %d s" % g.OPTION_SECONDS


@check
def games_account():
    """games.py: the plans for each kind of end, and what it makes of a run."""
    g = load_games()

    class Menus:
        TO_MAIN_MENU, TO_SYSTEM_LINK = [("title",)], [("title",), ("link",)]
        LOBBY_SCREEN, RESULTS_SCREEN, SIGN_IN_SCREEN = "lobby", "results", "sign-in"
        SESSION_MARK, RESULTS_SECONDS = "=state %d", 20
        SESSION_PRE_GAME, SESSION_IN_GAME, SESSION_POST_GAME = 1, 3, 4

    made = g.plans(Menus, ["pause", "score", "time"], 5, 300)
    split, host, guest = (made["winplay-" + n] for n in ("split", "host", "guest"))
    assert [s for s in split if s[0] == "options"] == [("options", 5, 0), ("options", 0, 300)], split
    actions = [s[0] for s in split]
    assert actions.count("results") == 3 and actions.count("end-game") == 1
    assert "after" not in actions, "one program waits for no other"
    assert ("after", "*", "=state 1", 10) in host and all(s[0] != "options" for s in guest), \
        "only the copy that leads sets the options"
    events = [(1, Menus.SESSION_PRE_GAME), (5, Menus.SESSION_IN_GAME), (9, Menus.SESSION_POST_GAME),
              (12, Menus.SESSION_PRE_GAME), (20, Menus.SESSION_IN_GAME), (30, Menus.SESSION_POST_GAME)]
    assert g.games_seen(Menus, events) == [[5, 9, 12], [20, 30, None]]

    class Plan:
        stopped, index, steps = None, 4, [0] * 4

    class Copy:
        name, windows, status, fighter, planner = "split", ("i", "m"), 5, None, Plan
        lines, state_log = [], events + [(33, Menus.SESSION_PRE_GAME)]
    lines, whole = g.verdict(Menus, ["pause", "pause"], [Copy])
    assert whole and "results at 9 s, the lobby again at 12 s" in lines[1], lines
    lines, whole = g.verdict(Menus, ["pause", "pause", "pause"], [Copy])
    assert not whole and "NOT BEGUN" in lines[3], lines
    for stop in ("port windows: crash: exception 0xc0000005", "port link: missing platform: void example_call(void) [_example]"):
        Copy.lines = [(39, "a word before it"), (40, stop)]
        lines, whole = g.verdict(Menus, ["pause", "pause"], [Copy])
        assert not whole and lines[-1] == "  " + stop, lines
    Copy.lines, Copy.state_log = [], [(5, Menus.SESSION_IN_GAME), (9, Menus.SESSION_POST_GAME)]
    assert not g.verdict(Menus, ["pause"], [Copy])[1], "a game whose lobby never came back counts as whole"
    return "three ends, two programs or one; four accounts"


@check
def games_guests():
    """games.py --guests: a program of its own for each guest, all with the guest's plan; and none more on a split screen."""
    def said(*more):
        return subprocess.run([sys.executable, os.path.join(HERE, "games.py"), "--dry-run", "--data", HERE, "--xbe", "x", *more],
                              capture_output=True, text=True)
    copies = [word for word in said("--players", "network", "--guests", "2").stdout.split() if word.startswith("--copy=")]
    assert copies == ["--copy=host=winplay-host", "--copy=guest=winplay-guest", "--copy=guest2=winplay-guest"], copies
    assert "--copy=guest2" not in said("--players", "network").stdout
    for wrong in (("--guests", "2"), ("--players", "network", "--guests", "0")):
        assert "--guests" in said(*wrong).stderr, wrong
    return "one guest, two, and none on a split screen"
