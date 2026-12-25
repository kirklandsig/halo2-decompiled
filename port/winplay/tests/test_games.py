"""port/winplay/tests/test_games.py: games.py: the taps through the lobby's lists, and the account of each game's end."""

import os

from winplay.paths import load_script
from winplay.tests.support import HERE, check


class LobbyLists:
    """The lobby's lists, the squad settings, the game options and a setting's values as games.py steers them: a made-up game
    that moves by the taps it is sent, with games.Lobby's reading of it."""

    VALUES = {0: [0, 1, 5, 10, 15, 25, 50], 0xa: [0, 300, 480, 900]}

    def __init__(self, games, kind=2, points=25, limit=480):
        self.g, self.kind, self.now = games, kind, {kind: points, 0xa: limit}
        self.stack, self.row, self.setting = [games.SCREEN_LOBBY], 1, None
        self.rows = [7, kind, 0xa, 9]
        self.starts = 0

    def values(self):
        return self.VALUES[0xa if self.setting == 0xa else 0]

    def read(self, copy):
        top = self.stack[-1]
        return {"top": top, "row": self.row, "variant": (self.kind, self.now[self.kind], self.now[0xa]),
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


@check
def games_options():
    """games.py: the score to win and the time limit set through the lobby's lists, begun from a lobby that is shown with
    another screen under it."""
    g = load_script("winplay_games_test", os.path.join(HERE, "games.py"))
    assert g.nearest([0, 1, 5, 25], 5) == 2 and g.nearest([0, 300, 480], 360) == 1
    assert g.nearest([0, 5], 0) == 0 and g.nearest([1, 5], 0) is None and g.nearest([0], 5) is None
    made = []

    class Copy:
        windows = ("image", "map")

    class Base:
        def __init__(self, copy, plan):
            self.copy, self.steps, self.index, self.wait_until = copy, plan, 0, 0
            self.shown, self.since, self.stopped, self.notes, self.passed = None, None, None, [], []

        def step(self, t, screens, history):
            self.passed.append(self.index)

        def note(self, t, text):
            self.notes.append(text)

        def tap(self, t, button, why):
            made.append(button)
            self.game.tap(button)

        def halt(self):
            self.stopped, self.index = self.index + 1, len(self.steps)

    class Menus:
        Planner, LOBBY_SCREEN, SETTLE, MOVE_WAIT = Base, "lobby", 1.0, 2.0

    for wanted, screens in (((5, 0), ("lobby",)), ((0, 300), ("under", "lobby")), ((7, 0), ("under", "lobby"))):
        del made[:]
        game = LobbyLists(g)
        planner = g.with_options(Menus, None, {"image": game})(Copy(), [("options",) + wanted, ("next",)])
        planner.game = game
        t = 0.0
        while planner.index == 0 and t < 400:
            planner.step(t, screens if len(game.stack) == 1 else ("another",), [])
            t += 0.5
        want = {(5, 0): (5, 0), (0, 300): (0, 300), (7, 0): (5, 0)}[wanted]
        assert (game.now[2], game.now[0xa]) == want, (wanted, game.now, planner.notes)
        assert planner.index == 1 and game.stack == [g.SCREEN_LOBBY] and game.row == 1, (game.stack, game.row, t)
        planner.step(t + 5, screens, [])
        assert planner.passed == [1], "the steps of menu_run.py's own do not go on"
    menu = LobbyLists(g)
    menu.main_menu = lambda copy: menu.item
    planner = g.with_options(Menus, None, {"image": menu})(Copy(), [("menu", 2), ("next",)])
    for menu.item, passes, focus in ((None, 0, 0), (2, 1, 2), (3, 2, 2)):
        planner.focus = 0 if menu.item is None else planner.focus
        planner.step(1.0, ("menu",), [])
        assert (len(planner.passed), planner.focus) == (passes, focus), "the main menu's focus is read once, and first"
    stuck = LobbyLists(g)
    stuck.tap = lambda button: None
    planner = g.with_options(Menus, None, {"image": stuck})(Copy(), [("options", 5, 0), ("next",)])
    planner.game, t = stuck, 0.0
    while planner.stopped is None and t < 400:
        planner.step(t, ("lobby",), [])
        t += 0.5
    assert planner.stopped == 1 and g.OPTION_SECONDS < t < g.OPTION_SECONDS + 10, (planner.stopped, t)
    return "three lobbies set, one that takes no press given up after %d s" % g.OPTION_SECONDS


@check
def games_account():
    """games.py: the plans for each kind of end, and what it makes of a run."""
    g = load_script("winplay_games_test", os.path.join(HERE, "games.py"))

    class Menus:
        TO_MAIN_MENU, TO_SYSTEM_LINK = [("title",)], [("title",), ("link",)]
        LOBBY_SCREEN, RESULTS_SCREEN, SIGN_IN_SCREEN = "lobby", "results", "sign-in"
        SESSION_MARK, SESSION_PRE_GAME, SESSION_POST_GAME, RESULTS_SECONDS = "=state %d", 1, 4, 20

    made = g.plans(Menus, ["pause", "score", "time"], 5, 300)
    split, host, guest = (made["winplay-" + n] for n in ("split", "host", "guest"))
    assert [s for s in split if s[0] == "options"] == [("options", 5, 0), ("options", 0, 300)], split
    assert [s[0] for s in split].count("results") == 3 and [s[0] for s in split].count("end-game") == 1
    assert not [s for s in split if s[0] == "after"], "one program waits for no other"
    assert [s for s in host if s == ("after", "*", "=state 1", 10)] and len(guest) == len([
        s for s in guest if s[0] != "options"]), "only the copy that leads sets the options"
    assert g.games_seen([(1, 1), (5, 3), (9, 4), (12, 1), (20, 3), (30, 4)]) == [[5, 9, 12], [20, 30, None]]

    class Plan:
        stopped, index, steps = None, 4, [0] * 4

    class Copy:
        name, windows, status, fighter, planner = "split", ("i", "m"), 5, None, Plan
        lines, state_log = [], [(1, 1), (5, 3), (9, 4), (12, 1), (20, 3), (30, 4), (33, 1)]
    lines, whole = g.verdict(["pause", "pause"], [Copy])
    assert whole and "results at 9 s, the lobby again at 12 s" in lines[1], lines
    lines, whole = g.verdict(["pause", "pause", "pause"], [Copy])
    assert not whole and "NOT BEGUN" in lines[3], lines
    Copy.lines = [(40, "port windows: crash: exception 0xc0000005")]
    lines, whole = g.verdict(["pause", "pause"], [Copy])
    assert not whole and "crash" in lines[-1], lines
    Copy.lines, Copy.state_log = [], [(5, 3), (9, 4)]
    assert not g.verdict(["pause"], [Copy])[1], "a game whose lobby never came back counts as whole"
    return "three ends, two programs or one; four accounts"
