#!/usr/bin/env python3
"""port/winplay/games.py: games of a few people on the Windows image, each played to its own end: from the pause screen, by its
score and by its time limit, with the results screen after it and the next game begun from the same lobby. Either one program
with the screen split for two, or programs that meet over the network, a host and its guests.

Driving a copy through the menus, walking and fighting in the map, and reading the session and the results are port/online's:
this file loads port/online/menu_run.py and menu_fight.py and gives them the plans below, and takes the rows of the lobby's
game options from port/menus/run.py. What is here is the plans, the step that sets the score and the time limit in the lobby,
and the account of each game's end. Start with play(), which makes one run: plans() has the steps of each copy, LobbyOptions
sets the limits in the lobby, and verdict() makes the account. The Wine prefix is the harness's own (run.py's).

    python3 port/winplay/games.py --tag T --data DIR --xbe FILE --players split
    python3 port/winplay/games.py --tag T --data DIR --xbe FILE --players network --library ucrtbase

T is a link's tag (port/link.py --windows --online-native). The first run of a name fills the copy's map cache and is slow to
come into its first game; --keep and --drives-from hand the filled drives on. What a run leaves is build/winplay/NAME/:
games.txt (this file's account, no name of a player or a map in it), summary.txt and a folder for each copy (menu_run.py's,
with the names the game shows).

Python 3, standard library only."""

import argparse
import os
import sys
import time

PORT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if PORT not in sys.path:
    sys.path.append(PORT)

from winplay.faults import stop_lines  # noqa: E402
from winplay.image import LIBRARIES  # noqa: E402
from winplay.paths import OUT, ROOT, load_script  # noqa: E402
from winplay.wine import default_prefix, ensure_prefix, prefix_problem, wine_environment  # noqa: E402

# how a game may end, in the order they are played when nothing else is asked
ENDS = ("pause", "score", "time")
# SCORE_AT, TIME_AT and KIND_AT are the places of the score to win, the time limit and the kind of game in a game's variant.
# TIME_SETTING is the time limit's number as a setting. The score to win has another number for each kind of game, the same
# as the kind's own. The numbers are those of port/menus/measures/variant.py (game_variant_set_setting)
SCORE_AT, TIME_SETTING, TIME_AT, KIND_AT = 0x50, 0xa, 0x54, 0x44
SCREEN_LOBBY, SCREEN_SQUAD, SCREEN_OPTIONS, SCREEN_VALUES = 0xe, 0x17, 0xde, 0xdf
SCREEN_MAIN_MENU = 0x6
LOBBY_START_ROW, LOBBY_SETTINGS_ROW = 1, 2      # the lobby's first entry starts the game, its second opens the squad settings
SQUAD_OPTIONS_ROW = 3           # the squad settings' third entry opens the game options
# the values' screen (c_variant_parameter_setting_screen): its setting's definition, and in that the values a player can
# choose from
VALUES_DEFINITION, DEFINITION_COUNT, DEFINITION_VALUES, VALUE_SIZE, VALUE_AT = 0x9b8, 0x1c, 0x20, 12, 4
TAP_EVERY = 2.0                 # seconds between two taps in these lists: a screen takes no press while it slides in
OPTION_SECONDS = 180            # and the most they may take


def load_from_port(folder, file):
    """The program FILE of port/FOLDER, loaded as a module."""
    return load_script("games_%s" % folder, os.path.join(ROOT, "port", folder, file))


# ---- the plans (MR, here and below: port/online/menu_run.py, loaded as a module)

def game_limits(end, score, seconds):
    """The score to win and the time limit (0: none) for a game that is to end so: the other limit is out of the way.
    (None, None) for a game that is ended from the pause screen: the lobby's limits stay as they are."""
    return {"pause": (None, None), "score": (score, 0), "time": (0, seconds)}[end]


def lead_steps(mr, ends, score, seconds, peers):
    """The games of the copy that leads: for each, the limits set in the lobby, the start, the play to that end, the results
    and the lobby. PEERS: whether other copies join this one. Each game then waits until all of them are in the lobby."""
    steps = []
    for end in ends:
        if peers:
            steps.append(("after", "*", mr.SESSION_MARK % mr.SESSION_PRE_GAME, 10))
        points, limit = game_limits(end, score, seconds)
        if points is not None:
            steps.append(("options", points, limit))
        steps.append(("move", mr.LOBBY_SCREEN, "a-button", None))
        steps += [("in-game", None), ("end-game",)] if end == "pause" else [("fight",)]
        steps.append(("results", mr.RESULTS_SECONDS))
    return steps


def guest_steps(mr, ends):
    """The same games as the copy that joined sees them."""
    steps = []
    for end in ends:
        steps += [("in-game", 0) if end == "pause" else ("fight",),
                  ("wait", mr.RESULTS_SCREEN, mr.SESSION_POST_GAME), ("wait", mr.LOBBY_SCREEN, mr.SESSION_PRE_GAME)]
    return steps


def plans(mr, ends, score, seconds):
    """{plan: its steps}, in menu_run.py's words and this file's "options"."""
    return {
        "winplay-split": mr.TO_MAIN_MENU + [
            ("menu", 2),                                                    # split screen
            ("press", mr.SIGN_IN_SCREEN, "a-button", 2),                    # both signed in: the lobby
        ] + lead_steps(mr, ends, score, seconds, False) + [("stay", 10)],
        "winplay-host": mr.TO_SYSTEM_LINK + [
            ("press", "c_network_squad_browser_screen", "a-button", 2),     # the first item: create a game
            ("after", "*", "=joined", 20),
        ] + lead_steps(mr, ends, score, seconds, True) + [("stay", 20)],
        "winplay-guest": mr.TO_SYSTEM_LINK + [
            ("after", "host", mr.LOBBY_SCREEN, 20),
            ("join", "c_network_squad_browser_screen"),
        ] + guest_steps(mr, ends) + [("stay", 10)],
    }


# ---- the lobby's game options

def nearest(values, wanted):
    """The value to choose for WANTED out of those a setting offers, by its place: the value itself, else the nearest that is
    a limit too."""
    if wanted in values:
        return values.index(wanted)
    limits = [i for i, v in enumerate(values) if v > 0]
    return min(limits, key=lambda i: abs(values[i] - wanted)) if limits and wanted > 0 else None


def options_tap(top, row, rows, wrong, value_row):
    """The button to tap in the lobby's lists, or None once all is set and the lobby's start entry has the focus again. TOP:
    the screen on top; ROW: the row in focus; ROWS: the settings of the options' rows; WRONG: the settings that still have
    another value; VALUE_ROW: the row of the value wanted on the values' screen, None when that screen offers none."""
    if top == SCREEN_LOBBY:
        if wrong:
            return "a-button" if row == LOBBY_SETTINGS_ROW else "dpad-right"
        return None if row == LOBBY_START_ROW else "dpad-left"
    if top == SCREEN_SQUAD:
        if not wrong:
            return "b-button"
        return "a-button" if row == SQUAD_OPTIONS_ROW else "dpad-down" if row < SQUAD_OPTIONS_ROW else "dpad-up"
    if top == SCREEN_OPTIONS:
        there = [rows.index(s) + 1 for s in wrong if s in rows]
        if not there:
            return "b-button"
        return "a-button" if row == there[0] else "dpad-down" if row < there[0] else "dpad-up"
    if top == SCREEN_VALUES:
        if value_row is None:
            return "b-button"
        return "a-button" if row == value_row else "dpad-down" if row < value_row else "dpad-up"
    return "b-button"


class Lobby:
    """The lobby's lists as a copy's memory holds them."""

    def __init__(self, mr, menus, image):
        self.menus, self.at = menus, {}
        wanted = (menus.MANAGER, menus.TAGS, mr.SESSION_MANAGER)
        for address, kind, name in mr.image_symbols(image)[0]:
            plain = mr.Names.plain(name)
            if kind in "bBdD" and plain in wanted:
                self.at.setdefault(plain, address)
        self.session_at, self.session_object = self.at[mr.SESSION_MANAGER], mr.SESSION_OBJECT

    def variant(self, mem, moved):
        """(the kind of game, the score to win, the time limit) of the session's variant, or None."""
        word = self.menus.read_word
        session = word(mem, self.session_at + moved + self.session_object)
        if not session:
            return None
        got = [word(mem, session + self.menus.SESSION_VARIANT + at) for at in (KIND_AT, SCORE_AT, TIME_AT)]
        return None if None in got else tuple(self.menus.signed(number) for number in got)

    def values(self, mem, screen):
        """The values the values' screen offers, in order."""
        word = self.menus.read_word
        definition = word(mem, screen + VALUES_DEFINITION)
        count = word(mem, definition + DEFINITION_COUNT) if definition else None
        at = word(mem, definition + DEFINITION_VALUES) if definition else None
        if not at or not count or count > 32:
            return []
        got = [word(mem, at + VALUE_SIZE * i + VALUE_AT) for i in range(count)]
        return [] if None in got else [self.menus.signed(number) for number in got]

    def look(self, copy, read):
        """Return READ(memory, moved, focus) for the copy as it is now, or None when its memory cannot be read. MEMORY: the
        open file of it; MOVED: how far its image lies from the names' addresses; FOCUS: [window, screen, row, row count] of
        the row in focus, or None while the screens change."""
        where = copy.memory()
        if where is None:
            return None
        pid, moved = where
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                return read(mem, moved, self.menus.read_focus(mem, self.at[self.menus.MANAGER] + moved))
        except OSError:
            return None

    def main_menu(self, copy):
        """The main menu's item in focus, from 0, or None: a profile that has been used opens the menu on the item it chose
        last."""
        def item(_, __, focus):
            _, screen, row, _ = focus or (None,) * 4
            return row - 1 if screen == SCREEN_MAIN_MENU and row else None
        return self.look(copy, item)

    def read(self, copy):
        """{"top", "row", "rows", "variant", "setting", "values"}, or None while the screens change."""
        return self.look(copy, self.lists)

    def lists(self, mem, moved, focus):
        """What read() gives, from the copy's open memory."""
        m, variant = self.menus, self.variant(mem, moved)
        if focus is None or variant is None:
            return None
        window, top, row, _ = focus
        screen = m.read_word(mem, self.at[m.MANAGER] + moved + dict(m.WINDOWS)[window])
        out = {"top": top, "row": row, "variant": variant, "rows": [], "setting": None, "values": []}
        if top == SCREEN_OPTIONS:
            rows = m.read_option_rows(mem, screen, self.at[m.TAGS] + moved)
            if rows is None:
                return None
            out["rows"] = rows[1]
        elif top == SCREEN_VALUES:
            out["setting"] = m.read_word(mem, screen + m.SCREEN_DETAILS[SCREEN_VALUES][0])
            out["values"] = self.values(mem, screen)
        return out


class LobbyOptions:
    """Set the score to win and the time limit in the leader's lobby, through the squad settings' game options, every move
    checked in the copy's memory. Both belong to the running variant, the game's settings that the session holds.
    This gives menu_run.py's Planner one more step, ("options", SCORE, TIME). with_options() joins the two classes with this
    one first, so its step() sees each step before Planner's does. Before the first "menu" step it also reads which item of
    the main menu has the focus."""

    mr = menus = None       # port/online's menu_run.py and port/menus' run.py
    lobbies = None          # the readers of the lobby by image, one for all copies
    options = None          # while they are set: [since, the last tap's second, settings given up]
    menu_read = False       # whether the main menu's focus has been read

    def lobby(self):
        image = self.copy.windows[0] if self.copy.windows else None
        if image not in self.lobbies:
            self.lobbies[image] = Lobby(self.mr, self.menus, image)
        return self.lobbies[image]

    def step(self, t, screens, history):
        waits = screens is None or self.index >= len(self.steps) or t < self.wait_until
        word = None if waits else self.steps[self.index][0]
        if word == "options":
            self.set_options(t, screens)
            return
        if word == "menu" and not self.menu_read:
            item = self.lobby().main_menu(self.copy)
            if item is None:
                return
            self.menu_read, self.focus = True, item
        super().step(t, screens, history)

    def set_options(self, t, screens):
        """One look at the lobby's lists, and the next tap in them."""
        if screens != self.shown:
            self.shown, self.since = screens, t
            self.note(t, "screens: " + (", ".join(screens) or "none"))
        if self.options is None:
            if self.mr.LOBBY_SCREEN not in (screens or ()) or t - self.since < self.mr.SETTLE:
                return
            self.options = [t, t, set()]
        since, last, given_up = self.options
        view = self.lobby().read(self.copy) if t - last >= TAP_EVERY else None
        if view is None:
            return
        kind, points, limit = view["variant"]
        button = self.next_tap(t, view, given_up)
        if button is None:
            self.note(t, "the game's options: a score of %d to win, a time limit of %d s" % (points, limit))
            self.options = None
            self.wait_until = t + self.mr.MOVE_WAIT
            self.index += 1
        elif t - since > OPTION_SECONDS:
            self.note(t, "the game's options were not set in %d s: the plan stops at step %d" % (OPTION_SECONDS, self.index + 1))
            self.halt()
        else:
            self.tap(t, button, "step %d, the options, screen 0x%x, row %s" % (self.index + 1, view["top"], view["row"]))
            self.options[1] = t

    def next_tap(self, t, view, given_up):
        """The button to tap for what the lobby shows, or None once both limits are as the step wants them."""
        kind, points, limit = view["variant"]
        _, score, seconds = self.steps[self.index]
        wanted, now = {kind: score, TIME_SETTING: seconds}, {kind: points, TIME_SETTING: limit}
        wrong = [s for s in wanted if s not in given_up and now[s] != wanted[s]]
        value_row = None
        if view["top"] == SCREEN_VALUES and view["setting"] in wanted:
            value_row = self.value_row(t, view, wanted[view["setting"]], given_up)
        return options_tap(view["top"], view["row"], view["rows"], wrong, value_row)

    def value_row(self, t, view, value, given_up):
        """The row of the value wanted, or the nearest one's, for which the setting then counts as set; None for none."""
        at = nearest(view["values"], value)
        if at is None or view["values"][at] != value:
            self.note(t, "setting 0x%x offers %s: %s" % (
                view["setting"], view["values"], "left as it is" if at is None else view["values"][at]))
            given_up.add(view["setting"])
        return None if at is None else at + 1


def with_options(mr, menus):
    """menu_run.py's Planner with the step "options"."""
    return type("Planner", (LobbyOptions, mr.Planner), {"mr": mr, "menus": menus, "lobbies": {}})


# ---- what came of it

def games_seen(mr, states):
    """The games of a copy by its session's states [(second, state), ...]: for each the seconds it began, its results came
    and the lobby was back (None for what did not come)."""
    games = []
    for second, state in states:
        if state == mr.SESSION_IN_GAME:
            games.append({"began": second, "results": None, "lobby": None})
        elif games and state == mr.SESSION_POST_GAME and games[-1]["results"] is None:
            games[-1]["results"] = second
        elif games and state == mr.SESSION_PRE_GAME and games[-1]["lobby"] is None:
            games[-1]["lobby"] = second
    return [list(game.values()) for game in games]


def verdict(mr, ends, copies):
    """(the account's lines, whether every copy played every game to its end and was in the lobby again). COPIES:
    menu_run.py's, after the run."""
    lines, whole = [], True
    for c in copies:
        games = games_seen(mr, c.state_log)
        status, planner = c.status, c.planner
        done = planner.stopped is None and planner.index >= len(planner.steps)
        lines.append("%s: %s, status %s, %d of %d steps%s" % (
            c.name, "a Windows program" if c.windows else "a POSIX program", status, planner.index if planner.stopped is
            None else planner.stopped - 1, len(planner.steps), "" if done else ", NOT DONE"))
        fights = list(c.fighter.games) if c.fighter else []
        for i, end in enumerate(ends):
            if i >= len(games):
                lines.append("  game %d (%s): NOT BEGUN" % (i + 1, end))
                whole = False
                continue
            began, results, lobby = games[i]
            text = "  game %d (%s): in play at %.0f s, " % (i + 1, end, began)
            text += "results at %.0f s, " % results if results is not None else "NO RESULTS, "
            text += "the lobby again at %.0f s" % lobby if lobby is not None else "NO LOBBY AFTER IT"
            if end != "pause" and fights:
                fight = fights.pop(0)
                text += "; limits %s, %s" % ("-" if fight["limits"] is None else "%d points and %d s" % fight["limits"],
                                             fight["ended"] or "its end was not read")
            lines.append(text)
            whole = whole and results is not None and lobby is not None
        whole = whole and done
        crashes = stop_lines(line for _, line in c.lines)
        if crashes:
            whole = False
            lines += ["  " + line for line in crashes[:3]]
    return lines, whole


def play(args, library, prefix):
    """Make one run of the plans with one C library in the Wine prefix PREFIX. Return True if it went whole.
    menu_run.py's own main() makes the copies. Its Copy is first replaced by one that puts each copy into a list for
    verdict(), and its Planner by one that knows the step "options"."""
    mr, menus, copies = load_from_port("online", "menu_run.py"), load_from_port("menus", "run.py"), []

    class Copy(mr.Copy):
        def __init__(self, *rest):
            super().__init__(*rest)
            copies.append(self)

    mr.Copy, mr.Planner = Copy, with_options(mr, menus)
    mr.PLANS.update(plans(mr, args.ends, args.score, args.time_limit))
    name = args.name if len(args.libraries) == 1 else "%s-%s" % (args.name, library)
    out = os.path.join(OUT, name)
    argv = menu_run_words(args, library, out)
    if args.dry_run:
        print(" ".join(argv))
        for plan, steps in sorted(mr.PLANS.items()):
            if plan.startswith("winplay-"):
                print("%s: %d steps" % (plan, len(steps)))
                for step in steps:
                    print("  " + " ".join(str(word) for word in step))
        return True
    os.makedirs(OUT, exist_ok=True)
    problem = prefix_problem(prefix) or ensure_prefix(args.wine, prefix, os.path.join(OUT, "%s-prefix.log" % name))
    if problem:
        print("games.py: %s" % problem, file=sys.stderr)
        return False
    began = time.time()
    run_menu_run(mr, argv, prefix)
    lines, whole = verdict(mr, args.ends, copies)
    whole = bool(copies) and whole
    who = "one program, the screen split for two" if args.players == "split" else "%d programs over the network" % (1 + args.guests)
    lines.insert(0, "%s, %s.dll, %s, ends %s: %s, %.0f s" % (
        name, library, who, ", ".join(args.ends), "WHOLE" if whole else "NOT WHOLE", time.time() - began))
    with open(os.path.join(out, "games.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))
    return whole


def guest_names(guests):
    """The names of the copies that join the host: guest, guest2 and so on."""
    return ["guest"] + ["guest%d" % n for n in range(2, guests + 1)]


def menu_run_words(args, library, out):
    """The words menu_run.py is started with."""
    words = ["menu_run.py", "--tag", args.tag, "--windows", "--windows-library", library, "--drive-d", args.data,
             "--out", out, "--taps", "--seconds", str(args.seconds), "--game-seconds", str(args.game_seconds),
             "--frame-every", str(args.frame_every)]
    words += ["--copy=split=winplay-split", "--make-guests=1", "--guests=1"] if args.players == "split" else \
        ["--copy=host=winplay-host"] + ["--copy=%s=winplay-guest" % name for name in guest_names(args.guests)]
    if args.drives_from:
        words.append("--root-from=" + args.drives_from)
    if args.keep:
        words.append("--keep")
    for e in ["HALO2_PORT_DRAW_FRAMES=%s" % args.draw_frames, "HALO2_PORT_XBE=" + os.path.abspath(args.xbe)] + args.env:
        words += ["--env", e]
    return words


def run_menu_run(mr, argv, prefix):
    """menu_run.py's own main(), with these words, Wine's settings for the prefix, and no other setting of the port's."""
    os.environ.update(wine_environment(prefix))
    for key in [k for k in os.environ if k in ("DISPLAY", "WAYLAND_DISPLAY") or k.startswith("HALO2_PORT_")]:
        del os.environ[key]
    was, sys.argv = sys.argv, argv
    try:
        mr.main()
    except SystemExit as e:
        if e.code not in (None, 0):
            print("games.py: port/online/menu_run.py ended with %s" % e.code, file=sys.stderr)
    finally:
        sys.argv = was


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument("--tag", default="winplay-games", help="the link's tag: build/port/TAG/windows has the images")
    ap.add_argument("--players", choices=("split", "network"), default="split",
                    help="split: one program for two; network: a program for each player, a host and its guests")
    ap.add_argument("--guests", type=int, default=1, metavar="N",
                    help="with --players network: how many programs join the host's game")
    ap.add_argument("--library", choices=LIBRARIES + ("both",), default="msvcrt")
    ap.add_argument("--ends", default=",".join(ENDS), help="how the games end, one after another (pause,score,time)")
    ap.add_argument("--score", type=int, default=5, help="the score to win in a game that ends by it")
    ap.add_argument("--time-limit", type=int, default=300, metavar="SECONDS",
                    help="the time limit of a game that ends by it (the nearest the game offers)")
    ap.add_argument("--game-seconds", type=int, default=45, help="the play before a game is ended from the pause screen")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"), help="the folder that holds maps")
    ap.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE"), help="the player's own executable")
    ap.add_argument("--seconds", type=int, default=3600, help="the time limit of a run")
    ap.add_argument("--draw-frames", default="1s", help="HALO2_PORT_DRAW_FRAMES: every Nth frame, or Ns for one in N s")
    ap.add_argument("--frame-every", type=float, default=10, help="seconds between two kept pictures")
    ap.add_argument("--drives-from", metavar="RUN/COPY", help="start each copy with the drives a run kept (--keep)")
    ap.add_argument("--keep", action="store_true", help="keep the copies' drives: they hold copies of the data")
    ap.add_argument("--env", action="append", default=[], metavar="NAME=VALUE", help="a setting for every copy")
    ap.add_argument("--wine", default="wine")
    ap.add_argument("--name", default="games", help="the run's folder under build/winplay")
    ap.add_argument("--dry-run", action="store_true", help="the plans and the command, no run")
    args = ap.parse_args()
    args.ends = args.ends.split(",")
    if [e for e in args.ends if e not in ENDS]:
        ap.error("--ends: %s" % ", ".join(ENDS))
    if args.guests < 1 or args.guests > 1 and args.players == "split":
        ap.error("--guests: one or more, and with --players network only")
    if not args.data or not args.xbe:
        ap.error("--data and --xbe: a level needs both")
    args.data = os.path.abspath(args.data)
    args.libraries = LIBRARIES if args.library == "both" else (args.library,)
    prefix = default_prefix()
    return 0 if all([play(args, library, prefix) for library in args.libraries]) else 1


if __name__ == "__main__":
    sys.exit(main())
