"""Check that menu scripts start games only when they mean to.

Start with LobbyRules for the effect of each press on the lobby.
game_start_scripts checks the level mark, later presses and the cache for each game.
native_network_stays_on_loopback checks the network address and port bases.
"""
import os
import re
import tempfile

from runner import PLAY_RUN, ROOT
from runner.screens import GAMES_LIST, POSTGAME_RESULTS, SESSION_LOBBY, SIGN_IN
from runner.scripts import CAMPAIGN, DEFAULTS, GAME_START, expected_screen, level_offsets, read_steps, script_settings
from tests.common import PLAY, check, presses, read_file, scratch_root, scripts, steps_of, written


START, SQUAD, UNKNOWN = "the start entry", "the squad settings' entry", "not known"      # a lobby's focus
# Screen ids in the scripts' notes.
MAPS, GAME_VARIANTS, GAME_OPTIONS_SCREEN, CHOICE_DIALOG = 0xce, 0xd0, 0xde, 0x7
CHOOSE_PROFILE, PROFILE_NAME_KEYBOARD = 0xa, 0xa7
SQUAD_SETTINGS, SQUAD_PRIVACY = 0x17, 0x19
CAMPAIGN_ROW, LOST = 3, 99      # the downs to the squad settings' switch to a campaign; and after a move that may wrap


class LobbyRules:
    """Where a script's presses leave a lobby's focus, and which of them could start a game that it does not mean to.

    A lobby (screen 0xe) opens with the game's start focused. Its other entry, the squad settings, lies beside it
    (c_session_lobby_screen::handle_lobby_choice), and only left and right move between them
    (c_menu_push_button::handle_event). So A or start is safe there only after one move right, or after a map or a
    variant that was picked, which leaves the second entry focused. The squad settings (0x17) list the map, the game
    type and the game options, and then the switch to a campaign (c_squad_setting_list). X is refused wherever the
    lobby's focus is: it can interrupt the session's countdown (session_lobby_interrupt_countdown).

    On another gamepad, A opens sign-in if the pad is signed out (c_session_lobby_screen::handle_event).
    This starts no game. The rules count the pad as signed in from its first press on the profile list or
    name keyboard until B on the lobby (session_lobby_back_pressed) or the first choice in the sign-out dialog.
    The rules refuse A or Start on the lobby from a signed-in pad. A move from that pad makes the lobby
    focus unknown. B on the lobby from any other pad makes the focus unknown even if the pad is signed out.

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
        """Update the lobby focus and sign-in state for one script press.
        Record unsafe presses in self.problems."""
        screen, button, pad = expected_screen(press["note"]), press["words"][0], press.get("pad", 1)
        if screen == SESSION_LOBBY and button == "x-button":
            self.refuse(press, "X on the lobby (it sets the session's countdown)")
        elif pad != 1:
            self.other_gamepad(press, screen, button, pad)
        elif screen == SESSION_LOBBY:
            self.on_lobby(press, button)
        elif screen == SQUAD_SETTINGS:
            self.on_squad_settings(press, button)
        elif screen == SQUAD_PRIVACY and button == "a-button":
            self.downs, self.focus = None, UNKNOWN      # (the squad's privacy closes the squad settings with it)
        elif screen in (MAPS, GAME_VARIANTS) and button == "a-button" and self.downs is not None:
            self.downs, self.focus = None, SQUAD        # (a map or a variant that is picked closes them as well)
        elif screen == GAME_OPTIONS_SCREEN and button == "b-button" and self.downs is not None:
            self.downs = 0      # (B on the game options opens them afresh: c_variant_category_options_screen)

    def on_lobby(self, press, button):
        if button.startswith("dpad-"):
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
        if screen in (CHOOSE_PROFILE, PROFILE_NAME_KEYBOARD):
            self.signed_in.add(pad)
        elif screen == CHOICE_DIALOG and button.startswith("dpad-"):
            self.on_sign_out.add(pad)
        elif screen == CHOICE_DIALOG:
            if button == "a-button" and pad in self.on_sign_out:
                self.signed_in.discard(pad)
            self.on_sign_out.discard(pad)
        elif screen == SESSION_LOBBY and button == "b-button":
            self.signed_in.discard(pad)
            self.focus = UNKNOWN
        elif screen == SESSION_LOBBY and pad in self.signed_in:
            if button.startswith("dpad-"):
                self.focus = UNKNOWN
            else:
                self.refuse(press, "A or start on the lobby by a signed-in pad %d" % pad)


def lobby_problems(steps, game_start=False):
    """Return unsafe lobby presses as (line, why) pairs. GAME_START lets the script take the start entry."""
    rules = LobbyRules(game_start)
    for press in presses(steps):
        rules.follow(press)
    return rules.problems


def scripts_obey_the_lobby_rules():
    """Check every script with the permission to start a game that its settings give it."""
    for path in scripts():
        problems = lobby_problems(steps_of(path), GAME_START in script_settings(path)[0])
        assert not problems, "%s: %s" % (os.path.basename(path), problems)


def make_lobby_focus_cases():
    """Return allowed and refused sequences for the lobby and squad settings.
    Picking a map or variant leaves the squad settings entry focused until the next move."""
    open_settings = ["press dpad-right 8 # lobby [0xe]: right", "press a-button 8 # lobby [0xe]: A"]
    bad = [["press dpad-down 8 # lobby [0xe]: down", "press a-button 8 # lobby [0xe]: A"],
           ["press dpad-right 8 # lobby [0xe]: right", "press dpad-right 8 # lobby [0xe]: again",
            "press a-button 8 # lobby [0xe]: A"],
           ["press a-button 8 # lobby [0xe]: A"],
           open_settings + ["press b-button 8 # squad settings [0x17]: B", "press dpad-right 8 # lobby [0xe]: right",
                            "press a-button 8 # lobby [0xe]: A"],
           open_settings + ["press dpad-down 8 # squad settings [0x17]: down"] * 3 +
           ["press a-button 8 # squad settings [0x17]: A"],
           open_settings + ["press dpad-up 8 # squad settings [0x17]: up",
                            "press a-button 8 # squad settings [0x17]: A"]]
    good = [open_settings + ["press dpad-down 8 # squad settings [0x17]: down",
                             "press a-button 8 # squad settings [0x17]: A"]]

    picked_map = open_settings + ["press a-button 8 # squad settings [0x17]: A on the map",
                                  "press a-button 8 # maps [0xce]: A picks one"]
    good.append(picked_map + ["press a-button 8 # lobby [0xe]: A"])
    bad.append(picked_map + ["press dpad-left 8 # lobby [0xe]: left", "press a-button 8 # lobby [0xe]: A"])

    picked_variant = open_settings + ["press dpad-down 8 # squad settings [0x17]: down",
                                      "press a-button 8 # squad settings [0x17]: A on the game type",
                                      "press a-button 8 # game types [0xcf]: A",
                                      "press a-button 8 # variants [0xd0]: A"]
    good.append(picked_variant + ["press a-button 8 # lobby [0xe]: A"])
    bad.append(picked_variant + ["press dpad-right 8 # lobby [0xe]: right", "press a-button 8 # lobby [0xe]: A"])

    bad.append(["press x-button 8 # lobby [0xe]: X"])
    bad.append(open_settings + ["press b-button 8 # squad settings [0x17]: B", "press x-button 8 # lobby [0xe]: X"])
    # X in squad settings opens privacy (0x19). A closes it, leaving the lobby focus unknown.
    closed_privacy = open_settings + ["press x-button 8 # squad settings [0x17]: X",
                                      "press a-button 8 # privacy [0x19]: A"]
    good.append(closed_privacy + ["press b-button 8 # lobby [0xe]: B"])
    bad.append(closed_privacy + ["press a-button 8 # lobby [0xe]: A"])
    return good, bad


SECOND_PAD_SIGN_IN = [
    "press a-button 8 # sign-in [0x1e]: A",
    "pad 2 press a-button 8 # lobby [0xe]: pad 2's A",
    "pad 2 press a-button 8 # choose profile [0xa]: A",
]


def add_other_gamepad_cases(good, bad):
    """Add cases where another pad signs in, signs out or moves the lobby focus.
    A on the lobby opens sign-in for a signed-out pad. After a press on the profile choice or name keyboard,
    A there is refused until B on the lobby or a move and A on the sign-out dialog signs the pad out."""
    joined = SECOND_PAD_SIGN_IN + ["pad 2 press start-button 8 # keyboard [0xa7]: start",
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


def add_lobby_sign_out_cases(good, bad):
    """Add cases where the second pad signs in again or the first player leaves the lobby to the second.
    After signing in again, the second pad can sign out with B again but cannot press A on the lobby."""
    twice = (SECOND_PAD_SIGN_IN +
             ["pad 2 press b-button 8 # lobby [0xe]: B signs it out", "pad 2 press a-button 8 # lobby [0xe]: A again",
              "pad 2 press a-button 8 # choose profile [0xa]: A"])
    good.append(twice +
                ["pad 2 press b-button 8 # lobby [0xe]: B signs it out again", "press b-button 8 # lobby [0xe]: B"])
    bad.append(twice + ["pad 2 press a-button 8 # lobby [0xe]: A, signed in again"])
    # The first pad's B signs out only the first player (lobby-hand-over.txt). No one has read the focus since.
    second_alone = SECOND_PAD_SIGN_IN + ["press b-button 8 # lobby [0xe]: B signs the first player out"]
    good.append(second_alone + ["pad 2 press b-button 8 # lobby [0xe]: B leaves"])
    bad.append(second_alone + ["press a-button 8 # lobby [0xe]: the first pad's A"])


def read_lobby_case(path, header, lines):
    """Write the presses as a timed script and return the steps the runner reads from it."""
    written(path, header + "".join("%d %s\n" % (300 + 25 * j, line) for j, line in enumerate(lines)))
    steps, problems = read_steps(PLAY, path)
    assert not problems and steps, problems
    return steps


def lobby_rules_refuse_only_unsafe_presses(folder, good, bad):
    """Check the allowed sequences first, then the ones that risk starting a game or interrupting the countdown."""
    for i, lines in enumerate(good + bad):
        path = os.path.join(folder, "lobby%d.txt" % i)
        taps = (re.sub(r"press (dpad-\w+) 8", r"tap \1", line) for line in lines)
        steps = read_lobby_case(path, "# a lobby rule check\n", taps)
        found = lobby_problems(steps)
        assert bool(found) == (i >= len(good)), (i, lines, found)


def game_start_allows_a_but_still_refuses_x(folder):
    """Check that --game-start permits A on the start entry and still refuses X, which can interrupt the countdown."""
    for i, lines in enumerate([["press a-button 8 # lobby [0xe]: A starts the game"],
                               ["press x-button 8 # lobby [0xe]: X"]]):
        steps = read_lobby_case(os.path.join(folder, "start%d.txt" % i), "# a game start rule check\n", lines)
        problems = lobby_problems(steps, True)
        assert bool(problems) == (i == 1), (i, problems)
        assert lobby_problems(steps), i


@check
def scripts_start_a_lobby_game_only_when_allowed():
    """Check the lobby rules against every script and against presses with known outcomes.
    The runner's guard stops a run if an unintended start gets through anyway."""
    scripts_obey_the_lobby_rules()
    good, bad = make_lobby_focus_cases()
    add_other_gamepad_cases(good, bad)
    add_lobby_sign_out_cases(good, bad)
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        lobby_rules_refuse_only_unsafe_presses(d, good, bad)
        game_start_allows_a_but_still_refuses_x(d)


@check
def native_network_stays_on_loopback():
    """A script that turns the native network on keeps it on the loopback address, with a port base of its own: through
    port/play's --online-loopback (which puts the game on 127.0.0.1 and refuses a base whose ports another process
    holds), on a base that none of port/play's files uses (its pairs take 47300 to 47600, 48720 and 48820)."""
    its_bases = read_file(os.path.join(ROOT, "port", "play", "docs", "running.md"))
    its_bases += read_file(PLAY_RUN)
    taken = set(int(x) for x in re.findall(r"\b(4[5-9]\d\d\d)\b", its_bases))
    bases_by_tag, network_scripts = {}, []
    for path in scripts():
        own, _ = script_settings(path)
        env = dict(v.partition("=")[::2] for v in own.get("--env", []))
        assert "PORT_ONLINE_PORT_BASE" not in env and "PORT_ONLINE_ADDRESS" not in env, os.path.basename(path)
        if "--online-loopback" in own:
            bases = PLAY.online_loopback(own["--online-loopback"][-1])
            assert bases[0] not in taken, "%s: base %d is port/play's" % (os.path.basename(path), bases[0])
            assert own.get("--tag", [""])[-1] != DEFAULTS["tag"], "a copy that plays with others needs its own tag"
            # scripts on two tags may run at once: one base per tag
            tag = own["--tag"][-1]
            assert bases_by_tag.setdefault(tag, bases[0]) == bases[0], "%s: two bases on tag %s" % (
                os.path.basename(path), tag)
            assert list(bases_by_tag.values()).count(bases[0]) == 1, "%s: base %d is another tag's" % (
                os.path.basename(path), bases[0])
            network_scripts.append((os.path.basename(path), bases))
    assert len(network_scripts) >= 2, len(network_scripts)
    # a copy that names another copy's base names one a script here runs on
    for name, bases in network_scripts:
        for other in bases[1:]:
            assert other in bases_by_tag.values(), "%s names base %d, which no script runs on" % (name, other)


def later_lobby_press(mine):
    """Return None if a game-start script may make the last press in MINE, or a reason to refuse it.
    MINE contains the first pad's presses through an A on the games list or lobby after the level mark.

    On the games list, a move down must come just before A to join another copy's game.
    B on the post-game statistics or A on sign-in opens the lobby with the start entry focused.
    One move right after that B selects the second entry. Picking a map or variant leaves that
    entry focused. After a variant, one move left selects the start entry again.
    Right followed by left on the lobby returns to the entry that had the focus.

    After up and A on the sign-out dialog, a press marked "(not signed in)" asks for a profile
    wherever the lobby focus is."""
    found = [(expected_screen(s["note"]), s["words"][0]) for s in mine]
    if found[-1] == (GAMES_LIST, "a-button"):
        return None if found[-2:-1] == [(GAMES_LIST, "dpad-down")] else "A on the games list with no move to a game"
    if found[-1] != (SESSION_LOBBY, "a-button"):
        return "not an A on a lobby"
    back = (POSTGAME_RESULTS, "b-button")
    if found[-2:-1] == [back] or found[-3:-1] == [back, (SESSION_LOBBY, "dpad-right")]:
        return None
    if found[-3:-1] == [(GAME_VARIANTS, "a-button"), (SESSION_LOBBY, "dpad-left")]:
        return None
    if found[-2:-1] == [(SIGN_IN, "a-button")]:
        return None                 # the sign-in opens the lobby afresh
    if found[-3:-1] == [(SESSION_LOBBY, "dpad-right"), (SESSION_LOBBY, "dpad-left")]:
        return None                 # right, then left: back to the entry that had the focus
    if found[-2:-1] == [(MAPS, "a-button")]:
        return None                 # a map that was picked leaves the second entry focused too
    if found[-3:-1] == [(CHOICE_DIALOG, "dpad-up"), (CHOICE_DIALOG, "a-button")] and "(not signed in)" in mine[-1]["note"]:
        return None                 # the player left the game: its A asks for a profile, whatever the lobby's focus
    return "A on a lobby whose focus no run has read"


def starts_here(steps, lines):
    """Return True if a press on one of LINES names the lobby's start entry.
    The caller supplies the line numbers of the first gamepad's A presses on the lobby or games list."""
    return any(expected_screen(s["note"]) == SESSION_LOBBY and "start entry" in s["note"] for s in presses(steps)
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
                   and expected_screen(s["note"]) in (SESSION_LOBBY, GAMES_LIST)]
        campaign = CAMPAIGN in own
        assert mark is not None and (campaign or lobby_a and lobby_a[0] < mark), (name, mark, lobby_a)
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
