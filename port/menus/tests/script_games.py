"""The scripts that start a game, or come to a lobby where one could be started: none starts one it does not mean to."""
import os
import re
import tempfile

from runner import PLAY_RUN, ROOT
from runner.scripts import CAMPAIGN, DEFAULTS, GAME_START, expected_screen, level_offsets, read_steps, script_settings
from tests.common import PLAY, check, presses, read_file, scratch_root, scripts, steps_of, written


START, SQUAD, UNKNOWN = "the start entry", "the squad settings' entry", "not known"      # a lobby's focus
CAMPAIGN_ROW, LOST = 3, 99      # the downs to the squad settings' switch to a campaign; and after a move that may wrap


class LobbyRules:
    """Where a script's presses leave a lobby's focus, and which of them could start a game that it does not mean to.

    A lobby (screen 0xe) opens with the game's start focused. Its other entry, the squad settings, lies beside it
    (c_session_lobby_screen::handle_lobby_choice), and only left and right move between them
    (c_menu_push_button::handle_event). So A or start is safe there only after one move right, or after a map or a
    variant that was picked, which leaves the second entry focused. The squad settings (0x17) list the map, the game
    type and the game options, and then the switch to a campaign (c_squad_setting_list). X is refused wherever the
    lobby's focus is: it can interrupt the session's countdown (session_lobby_interrupt_countdown).

    A gamepad that is not signed in gets its own sign-in by A (c_session_lobby_screen::handle_event), which starts
    nothing. It is signed in from its first press on a profile's choice or name until its B on the lobby
    (session_lobby_back_pressed) or the sign-out dialog's first choice. A signed-in one's A or start is refused, and
    after its move or its B nobody knows the lobby's focus.

    MEANT: the script starts a game on purpose, so A on the start entry is no problem."""

    def __init__(self, meant):
        self.meant, self.problems = meant, []
        self.focus = START
        self.downs = None       # how far down the squad settings' focus is, or None while they are not open
        self.signed_in = set()          # the other gamepads that are
        self.on_sign_out = set()        # those whose sign-out dialog has its first choice focused

    def refuse(self, press, why):
        self.problems.append((press["line"], why))

    def follow(self, press):
        """Goes on by one PRESS of the script."""
        screen, button, pad = expected_screen(press["note"]), press["words"][0], press.get("pad", 1)
        if pad != 1:
            self.other_gamepad(press, screen, button, pad)
        elif screen == 0xe:
            self.on_lobby(press, button)
        elif screen == 0x17:
            self.on_squad_settings(press, button)
        elif screen == 0x19 and button == "a-button":
            self.downs, self.focus = None, UNKNOWN      # (the squad's privacy closes the squad settings with it)
        elif screen in (0xce, 0xd0) and button == "a-button" and self.downs is not None:
            self.downs, self.focus = None, SQUAD        # (a map or a variant that is picked closes them as well)
        elif screen == 0xde and button == "b-button" and self.downs is not None:
            self.downs = 0      # (B on the game options opens them afresh: c_variant_category_options_screen)

    def on_lobby(self, press, button):
        if button == "x-button":
            self.refuse(press, "X on the lobby (it sets the session's countdown)")
        elif button.startswith("dpad-"):
            self.focus = SQUAD if button == "dpad-right" and self.focus == START else UNKNOWN
        elif button == "b-button":
            self.focus = START
        elif button in ("a-button", "start-button") and self.focus == SQUAD:
            self.downs = 0
        elif button in ("a-button", "start-button"):
            if not self.meant:
                self.refuse(press, "A or start on the lobby's start entry")
            self.focus = START

    def on_squad_settings(self, press, button):
        if self.downs is None:
            self.refuse(press, "squad settings not opened from a lobby")
            self.downs = LOST
        if button == "dpad-down":
            self.downs += 1
        elif button.startswith("dpad-"):
            self.downs = LOST
        elif button in ("a-button", "start-button") and self.downs >= CAMPAIGN_ROW:
            self.refuse(press, "A on the switch to a campaign")
        elif button == "b-button":
            self.downs, self.focus = None, UNKNOWN

    def other_gamepad(self, press, screen, button, pad):
        if screen in (0xa, 0xa7):
            self.signed_in.add(pad)
        elif screen == 0x7 and button.startswith("dpad-"):
            self.on_sign_out.add(pad)
        elif screen == 0x7:
            if button == "a-button" and pad in self.on_sign_out:
                self.signed_in.discard(pad)
            self.on_sign_out.discard(pad)
        elif screen == 0xe and button == "x-button":
            self.refuse(press, "X on the lobby (it sets the session's countdown)")
        elif screen == 0xe and button == "b-button":
            self.signed_in.discard(pad)
            self.focus = UNKNOWN
        elif screen == 0xe and pad in self.signed_in:
            if button.startswith("dpad-"):
                self.focus = UNKNOWN
            else:
                self.refuse(press, "A or start on the lobby by a signed-in pad %d" % pad)


def lobby_problems(steps, game_start=False):
    """The presses of a script that could start a game from a lobby, as (line, why). GAME_START: it means to."""
    rules = LobbyRules(game_start)
    for press in presses(steps):
        rules.follow(press)
    return rules.problems


@check
def scripts_start_a_lobby_game_only_when_allowed():
    """lobby_problems finds nothing in any script, and refuses A after a down on the lobby, A after two rights, A with
    no move, A after B from the squad settings, A after a move on the lobby once a game type's variant was picked, A on
    the squad settings' fourth entry, X on the lobby (whatever the focus, it can interrupt the countdown), a second
    pad's A on the lobby while it is signed in (also once it signed in again after its own B), and the first pad's A
    after its B signed the first player out with the second still in. The runner's guard stops a run whose start goes
    through all the same."""
    for path in scripts():
        problems = lobby_problems(steps_of(path), GAME_START in script_settings(path)[0])
        assert not problems, "%s: %s" % (os.path.basename(path), problems)
    lobby = ["press dpad-right 8 # lobby [0xe]: right", "press a-button 8 # lobby [0xe]: A"]
    bad = [["press dpad-down 8 # lobby [0xe]: down", "press a-button 8 # lobby [0xe]: A"],
           ["press dpad-right 8 # lobby [0xe]: right", "press dpad-right 8 # lobby [0xe]: again",
            "press a-button 8 # lobby [0xe]: A"],
           ["press a-button 8 # lobby [0xe]: A"],
           lobby + ["press b-button 8 # squad settings [0x17]: B", "press dpad-right 8 # lobby [0xe]: right",
                    "press a-button 8 # lobby [0xe]: A"],
           lobby + ["press dpad-down 8 # squad settings [0x17]: down"] * 3 +
           ["press a-button 8 # squad settings [0x17]: A"],
           lobby + ["press dpad-up 8 # squad settings [0x17]: up", "press a-button 8 # squad settings [0x17]: A"]]
    good = [lobby + ["press dpad-down 8 # squad settings [0x17]: down",
                     "press a-button 8 # squad settings [0x17]: A"],
            lobby + ["press a-button 8 # squad settings [0x17]: A on the map",
                     "press a-button 8 # maps [0xce]: A picks one", "press a-button 8 # lobby [0xe]: A"]]
    bad.append(lobby + ["press a-button 8 # squad settings [0x17]: A on the map",
                        "press a-button 8 # maps [0xce]: A picks one", "press dpad-left 8 # lobby [0xe]: left",
                        "press a-button 8 # lobby [0xe]: A"])
    picked = lobby + ["press dpad-down 8 # squad settings [0x17]: down",
                      "press a-button 8 # squad settings [0x17]: A on the game type",
                      "press a-button 8 # game types [0xcf]: A", "press a-button 8 # variants [0xd0]: A"]
    good.append(picked + ["press a-button 8 # lobby [0xe]: A"])
    bad.append(picked + ["press dpad-right 8 # lobby [0xe]: right", "press a-button 8 # lobby [0xe]: A"])
    bad.append(["press x-button 8 # lobby [0xe]: X"])
    bad.append(lobby + ["press b-button 8 # squad settings [0x17]: B", "press x-button 8 # lobby [0xe]: X"])
    # X on the squad settings opens the squad privacy (0x19), whose A closes it: no lobby start
    good.append(lobby + ["press x-button 8 # squad settings [0x17]: X", "press a-button 8 # privacy [0x19]: A",
                         "press b-button 8 # lobby [0xe]: B"])
    # ... back on the lobby, whose focus was not read: no A
    bad.append(lobby + ["press x-button 8 # squad settings [0x17]: X", "press a-button 8 # privacy [0x19]: A",
                        "press a-button 8 # lobby [0xe]: A"])
    # a second pad: its A on the lobby while it is signed out is its sign-in; once it is signed in (a press on its
    # profile choice or name keyboard) its A there is refused, until its B signs it out or its A on the sign-out dialog
    # after a move there
    joined = ["press a-button 8 # sign-in [0x1e]: A", "pad 2 press a-button 8 # lobby [0xe]: pad 2's A",
              "pad 2 press a-button 8 # choose profile [0xa]: A", "pad 2 press start-button 8 # keyboard [0xa7]: start",
              "pad 2 press b-button 8 # edit menu [0x26]: B"]
    good.append(joined + ["pad 2 press b-button 8 # lobby [0xe]: B signs it out",
                          "pad 2 press a-button 8 # lobby [0xe]: A again"])
    good.append(joined + ["pad 2 press dpad-right 8 # lobby [0xe]: right", "press b-button 8 # lobby [0xe]: B"])
    good.append(["pad 2 press b-button 8 # sign-in [0x1e]: B", "pad 2 press dpad-up 8 # dialog [0x7]: up",
                 "pad 2 press a-button 8 # dialog [0x7]: sign out", "press a-button 8 # sign-in [0x1e]: A",
                 "pad 2 press a-button 8 # lobby [0xe]: pad 2's A"])
    bad.append(["press dpad-right 8 # lobby [0xe]: right", "pad 2 press b-button 8 # lobby [0xe]: B signs pad 2 out",
                "press a-button 8 # lobby [0xe]: A, focus not read since"])
    bad.append(joined + ["pad 2 press a-button 8 # lobby [0xe]: A, signed in"])
    bad.append(["pad 2 press a-button 8 # choose profile [0xa]: A", "pad 2 press b-button 8 # sign-in [0x1e]: B",
                "pad 2 press a-button 8 # dialog [0x7]: A keeps it", "press a-button 8 # sign-in [0x1e]: A",
                "pad 2 press a-button 8 # lobby [0xe]: A, still signed in"])
    bad.append(joined +
               ["pad 2 press dpad-right 8 # lobby [0xe]: right, signed in", "press a-button 8 # lobby [0xe]: A"])
    bad.append(["pad 3 press x-button 8 # lobby [0xe]: X"])
    # a second pad signed in from the
    # lobby signs itself out with its B, so it signs in and out twice; once
    # signed in again its A there is refused again
    from_lobby = ["press a-button 8 # sign-in [0x1e]: A", "pad 2 press a-button 8 # lobby [0xe]: pad 2's A",
                  "pad 2 press a-button 8 # choose profile [0xa]: A signs it in"]
    twice = (from_lobby +
             ["pad 2 press b-button 8 # lobby [0xe]: B signs it out", "pad 2 press a-button 8 # lobby [0xe]: A again",
              "pad 2 press a-button 8 # choose profile [0xa]: A"])
    good.append(twice +
                ["pad 2 press b-button 8 # lobby [0xe]: B signs it out again", "press b-button 8 # lobby [0xe]: B"])
    bad.append(twice + ["pad 2 press a-button 8 # lobby [0xe]: A, signed in again"])
    # ... and the first pad's B with two signed in signs only the first player out (lobby-hand-over.txt): the second
    # stays, and the first pad's A on that lobby is refused (its focus was not read)
    good.append(from_lobby + ["press b-button 8 # lobby [0xe]: B signs the first player out",
                              "pad 2 press b-button 8 # lobby [0xe]: B leaves"])
    bad.append(from_lobby + ["press b-button 8 # lobby [0xe]: B signs the first player out",
                             "press a-button 8 # lobby [0xe]: the first pad's A"])
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        for i, lines in enumerate(good + bad):
            p = written(os.path.join(d, "lobby%d.txt" % i), "# a lobby rule check\n" + "".join("%d %s\n" % (
                300 + 25 * j, re.sub(r"press (dpad-\w+) 8", r"tap \1", line)) for j, line in enumerate(lines)))
            steps, problems = read_steps(PLAY, p)
            assert not problems and steps, problems
            found = lobby_problems(steps)
            assert bool(found) == (i >= len(good)), (i, lines, found)
        # a game-start script may take the start entry, but X on the lobby is still refused
        for i, lines in enumerate([["press a-button 8 # lobby [0xe]: A starts the game"],
                                   ["press x-button 8 # lobby [0xe]: X"]]):
            p = written(os.path.join(d, "start%d.txt" % i), "# a game start rule check\n" + "".join(
                "%d %s\n" % (300 + 25 * j, line) for j, line in enumerate(lines)))
            steps, problems = read_steps(PLAY, p)
            assert not problems and steps, problems
            assert bool(lobby_problems(steps, True)) == (i == 1), (i, lobby_problems(steps, True))
            assert lobby_problems(steps), i


@check
def native_network_stays_on_loopback():
    """A script that turns the native network on keeps it on the loopback address, with a port base of its own: through
    port/play's --online-loopback (which puts the game on 127.0.0.1 and refuses a base whose ports another process
    holds), on a base that none of port/play's files uses (its pairs take 47300 to 47600, 48720 and 48820)."""
    its_bases = read_file(os.path.join(ROOT, "port", "play", "docs", "running.md"))
    its_bases += read_file(PLAY_RUN)
    taken = set(int(x) for x in re.findall(r"\b(4[5-9]\d\d\d)\b", its_bases))
    native = 0
    bases_by_tag, others = {}, []
    for path in scripts():
        own, _ = script_settings(path)
        env = dict(v.partition("=")[::2] for v in own.get("--env", []))
        assert "PORT_ONLINE_PORT_BASE" not in env and "PORT_ONLINE_ADDRESS" not in env, os.path.basename(path)
        if "--online-loopback" in own:
            native += 1
            bases = PLAY.online_loopback(own["--online-loopback"][-1])
            assert bases[0] not in taken, "%s: base %d is port/play's" % (os.path.basename(path), bases[0])
            assert own.get("--tag", [""])[-1] != DEFAULTS["tag"], "a copy that plays with others needs its own tag"
            # scripts on two tags may run at once: one base per tag
            tag = own["--tag"][-1]
            assert bases_by_tag.setdefault(tag, bases[0]) == bases[0], "%s: two bases on tag %s" % (
                os.path.basename(path), tag)
            assert list(bases_by_tag.values()).count(bases[0]) == 1, "%s: base %d is another tag's" % (
                os.path.basename(path), bases[0])
            others.append((os.path.basename(path), bases))
    assert native >= 2, native
    # a copy that names another copy's base names one a script here runs on
    for name, bases in others:
        for other in bases[1:]:
            assert other in bases_by_tag.values(), "%s names base %d, which no script runs on" % (name, other)


def later_lobby_press(mine):
    """What is wrong with the last of MINE (the first pad's presses up to it), an A on a games list or a lobby after the
    level mark; None when it is one a game-start script may make there: the join of another copy's game (the move down
    to it just before), the start entry of the lobby that B on the post-game statistics opened afresh, that lobby's
    second entry (one d-pad right just after that B), or the start entry again (one d-pad left just after a game type's
    variant was picked, which leaves the second entry focused), or the second entry again just after a map was picked.
    One d-pad right and one left on the lobby return to the entry that had the focus."""
    found = [(expected_screen(s["note"]), s["words"][0]) for s in mine]
    if found[-1] == (0xd, "a-button"):
        return None if found[-2:-1] == [(0xd, "dpad-down")] else "A on the games list with no move to a game"
    if found[-1] != (0xe, "a-button"):
        return "not an A on a lobby"
    if found[-2:-1] == [(0x10, "b-button")] or found[-3:-1] == [(0x10, "b-button"), (0xe, "dpad-right")]:
        return None
    if found[-3:-1] == [(0xd0, "a-button"), (0xe, "dpad-left")]:
        return None
    if found[-2:-1] == [(0x1e, "a-button")]:
        return None                 # the sign-in opens the lobby afresh
    if found[-3:-1] == [(0xe, "dpad-right"), (0xe, "dpad-left")]:
        return None                 # right, then left: back to the entry that had the focus
    if found[-2:-1] == [(0xce, "a-button")]:
        return None                 # a map that was picked leaves the second entry focused too
    if found[-3:-1] == [(0x7, "dpad-up"), (0x7, "a-button")] and "(not signed in)" in mine[-1]["note"]:
        return None                 # the player left the game: its A asks for a profile, whatever the lobby's focus
    return "A on a lobby whose focus no run has read"


def starts_here(steps, lines):
    """Whether one of LINES is an A on a lobby's start entry."""
    return any(expected_screen(s["note"]) == 0xe and "start entry" in s["note"] for s in presses(steps)
               if s["line"] in lines)


@check
def game_start_scripts():
    """A script that starts a game says so with --game-start on its settings line, and only such a script takes a
    lobby's start entry. It has a 'level mark', and every step after the mark counts from it in seconds
    ('+SECONDS', so the menus' pace before the level does not move the steps in the game). An A on a lobby after the
    mark may start another game as the first pad's next press after its B on the post-game
    statistics, which opens the lobby afresh. It keeps the game's map copies with --cache (a name of its own for each
    link tag), and the runner's guard watches only the campaign screens unless --campaign turns it off. Only a script
    with --campaign takes the main menu's campaign entry, sometimes with no lobby. An A on a lobby after
    the mark may also change the game type between two games: right after that B, one d-pad right and A open the squad
    settings, whose game types' variant (A on 0xd0) closes them back to the lobby with its second entry focused, and one
    d-pad left then makes the next A the start entry's. A copy that has left its own session may join another after the
    mark (its A on the games list)."""
    caches = {}
    starts = 0
    # (a guest's start comes from its host, game-link-guest.txt)
    for path in scripts():
        name = os.path.basename(path)
        own, _ = script_settings(path)
        steps = steps_of(path)
        game = GAME_START in own
        offsets, mark = level_offsets(path)
        if not game:
            assert mark is None and not offsets, "%s: a level mark with no --game-start" % name
            continue
        starts += 1
        assert own.get(GAME_START) == [""], (name, own)
        assert not lobby_problems(steps, True), name
        # the first pad's A on the lobby or the games list (a copy may join another's game or make its own)
        lobby_a = [s["line"] for s in presses(steps) if s["words"][0] == "a-button" and s.get("pad", 1) == 1
                   and expected_screen(s["note"]) in (0xe, 0xd)]
        campaign = CAMPAIGN in own
        assert mark is not None and (campaign or lobby_a and lobby_a[0] < mark), (name, mark, lobby_a)
        before = [line for line in lobby_a if line < mark]
        # an A on a lobby after the mark may start another game, open the squad settings or ask for a profile.
        # An A on a games list there joins another copy's game
        for line in lobby_a:
            if line >= mark:
                problem = later_lobby_press([s for s in presses(steps) if s.get("pad", 1) == 1 and s["line"] <= line])
                assert not problem, (name, line, problem)
        # the lobby rules see a script take the start entry. Another copy may start the game, or a campaign may
        # start without a lobby
        assert starts_here(steps, lobby_a) == bool(lobby_problems(steps)), name
        later = [s for s in steps if s["line"] > mark]
        assert later and all(s["line"] in offsets for s in later), (name, [s["line"] for s in later
                                                                            if s["line"] not in offsets])
        assert all(s["action"] in ("tap", "plug", "unplug", "mark") for s in later), name
        tag = own.get("--tag", [DEFAULTS["tag"]])[-1]
        cache = own.get("--cache", [None])[-1]
        assert cache, "%s keeps no map copies (--cache)" % name
        assert caches.setdefault(cache, tag) == tag, (name, cache, tag, caches)
    assert starts, "no game-start script"
    # the settings line: --game-start takes no value
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = written(os.path.join(d, "g.txt"),
                    "# g\n# menus: --game-start --cache c --seconds 9\n60 press start-button 8 # title [0x9]: s\n")
        own, problems = script_settings(p)
        assert not problems and own == {"--game-start": [""], "--cache": ["c"], "--seconds": ["9"]}, (own, problems)
        written(p, "# g\n# menus: --game-start=1\n60 press start-button 8 # title [0x9]: s\n")
        assert script_settings(p)[1], "--game-start=1 read with no problem"
        written(p, "# g\n60 press start-button 8 # title [0x9]: s\n90 press a-button 8 # lobby [0xe]: A\n"
                "level mark # [any]: the level\n+60 tap start-button # [any]: pause\n"
                "+15 tap b-button # pause [0xc3]: B\n+4r tap b-button # [any]: B\n+5 tap b-button # [any]\n")
        offsets, mark = level_offsets(p)
        assert mark == 4 and offsets == {5: 60.0, 6: 75.0}, (mark, offsets)
