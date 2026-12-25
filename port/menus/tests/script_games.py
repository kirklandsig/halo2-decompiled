"""The scripts that start a game, or come to a lobby where one could be started: none starts one it does not mean to."""
import os
import re
import tempfile

from runner import PLAY_RUN, ROOT
from runner.scripts import CAMPAIGN, DEFAULTS, GAME_START, expected_screen, level_offsets, read_steps, script_settings
from tests.common import PLAY, check, presses, read_file, scratch_root, scripts, steps_of, written


def lobby_problems(steps, game_start=False):
    """The presses of a script that could start a game from a lobby, as
    (line, why). A lobby (screen 0xe) opens with its first entry, the
    game's start, focused. Its two entries are buttons side by side
    (c_session_lobby_screen::handle_lobby_choice: entry 0 starts the
    countdown, entry 1 opens the squad settings; c_menu_push_button::handle_event moves
    the focus with up and down only when the definition allows it, and
    here a down does not move), so A or
    start there comes only right after one d-pad right on the freshly
    opened lobby with no other d-pad move there, or right after a map picked
    closed the squad settings back onto it (the lobby keeps
    its second entry focused and A there opens the squad settings again)
    or a game type's variant picked closed them (the same),
    and never after B closed them (focus not read). X on the lobby is
    refused wherever its focus is: it sets the session's countdown
    (c_session_lobby_screen::handle_event, session_lobby_interrupt_countdown:
    network_session_interface_start_countdown; for the host with its start
    word false, which stops a running one), which no script
    needs. The squad settings (0x17) list a custom
    game's map, game type, game options and then the switch to a campaign
    (c_squad_setting_list: items 0, 1, 4, 6), so A there comes after fewer
    than three downs since the lobby opened them (or since B on the game
    options, 0xde, opened them afresh), and never after another d-pad move
    (lists may wrap round).

    Another gamepad: the lobby takes the A of a controller that
    is not signed in as its sign-in (c_session_lobby_screen::handle_event opens its
    profile choice, player_slot_open_profile_screen; the lobby's list starts nothing for a
    controller not signed in, handle_lobby_choice), so a second pad's A or
    start there is allowed while that pad is signed out and changes nothing
    of the first player's focus. A pad other than the first counts as
    signed in from its first press on a profile choice (0xa) or name
    keyboard (0xa7) until its B on the lobby (session_lobby_back_pressed signs it out
    when more than one is signed in) or its A on a sign-out dialog (0x7)
    after its own move there to the sign-out choice; a signed-in second
    pad's A or start on the lobby is refused, and its d-pad move or B there
    leaves the lobby's focus not known (no run has read it after one).

    GAME_START (a script whose settings give --game-start): the first pad's A on the lobby's start entry is the point of
    the script, so it is no problem; X and the other rules still hold."""
    problems = []
    lobby = squad_downs = None
    signed = {1: True}
    dialog_moved = {}
    for s in presses(steps):
        screen, button = expected_screen(s["note"]), s["words"][0]
        pad = s.get("pad", 1)
        if pad != 1:
            if screen in (0xa, 0xa7):
                signed[pad] = True
            elif screen == 0x7:
                if button.startswith("dpad-"):
                    dialog_moved[pad] = True
                elif button == "a-button" and dialog_moved.pop(pad, False):
                    signed[pad] = False
                else:
                    dialog_moved.pop(pad, None)
            elif screen == 0xe:
                if button == "x-button":
                    problems.append((s["line"], "X on the lobby (it sets the session's countdown)"))
                elif button in ("a-button", "start-button"):
                    if signed.get(pad, False):
                        problems.append((s["line"], "A or start on the lobby by a signed-in pad %d" % pad))
                elif button == "b-button":
                    # its sign-out: the lobby's focus after it was not read
                    signed[pad] = False
                    lobby = "not known"
                elif button.startswith("dpad-") and signed.get(pad, False):
                    lobby = "not known"
            continue
        if screen == 0xe:
            if button == "x-button":
                problems.append((s["line"], "X on the lobby (it sets the session's countdown)"))
            elif button == "dpad-right" and lobby is None:
                lobby = "second entry"
            elif button.startswith("dpad-"):
                lobby = "not known"
            elif button in ("a-button", "start-button"):
                if lobby != "second entry":
                    if not game_start:
                        problems.append((s["line"], "A or start on the lobby's start entry"))
                    lobby = None
                    continue
                squad_downs = 0
            elif button == "b-button":
                lobby = None
        elif screen == 0x17:
            if squad_downs is None:
                problems.append((s["line"], "squad settings not opened from a lobby"))
                squad_downs = 99
            if button == "dpad-down":
                squad_downs += 1
            elif button.startswith("dpad-"):
                squad_downs = 99
            elif button in ("a-button", "start-button"):
                if squad_downs >= 3:
                    problems.append((s["line"], "A on the switch to a campaign"))
            elif button == "b-button":
                # back on the lobby, its focus is not known: no A there
                squad_downs = None
                lobby = "not known"
        elif screen == 0xde and button == "b-button" and squad_downs is not None:
            # B on the lobby's game options opens the squad settings afresh
            # (c_variant_category_options_screen::handle_event), with the focus on the first entry
            squad_downs = 0
        elif screen == 0xce and button == "a-button" and squad_downs is not None:
            # a map picked closes the maps and the squad settings back to the lobby, whose focus stays on its second
            # entry
            squad_downs = None
            lobby = "second entry"
        elif screen == 0x19 and button == "a-button":
            # the squad privacy's A closes its window, which is the squad settings' too, back onto the lobby, whose
            # focus is not known: no A there
            squad_downs = None
            lobby = "not known"
        elif screen == 0xd0 and button == "a-button" and squad_downs is not None:
            # a lobby's game type variant picked closes the screens back to the lobby too, whose focus stays on its
            # second entry (A there opened the squad settings again)
            squad_downs = None
            lobby = "second entry"
    return problems


@check
def scripts_never_start_a_lobby_game():
    """lobby_problems finds nothing in any script, and refuses a down on the lobby, two rights, A with no move, A after
    B from the squad settings, A after a move on the lobby once a game type's variant was picked, A on the squad
    settings' fourth entry, and X on the lobby (its focus does not matter: it sets the countdown); a second pad's A on
    the lobby while it is signed in (also once it signed in again after its own B), and the first pad's A after its B
    signed the first player out with the second still in. The runner's guard stops a run whose start goes through all
    the same."""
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
    holds), on a base that none of port/play's files uses (its two-copy runs take 47300 to 47600), and never the raw
    --online-native link option."""
    its_bases = read_file(os.path.join(ROOT, "port", "play", "README.md"))
    its_bases += read_file(PLAY_RUN)
    taken = set(int(x) for x in re.findall(r"\b(4[5-9]\d\d\d)\b", its_bases))
    native = 0
    bases_by_tag, others = {}, []
    for path in scripts():
        own, _ = script_settings(path)
        assert not any("online-native" in v for v in own.get("--link-arg", [])), os.path.basename(path)
        env = dict(v.partition("=")[::2] for v in own.get("--env", []))
        assert "PORT_ONLINE_PORT_BASE" not in env and "PORT_ONLINE_ADDRESS" not in env, os.path.basename(path)
        if "--online-loopback" in own:
            native += 1
            bases = PLAY.online_loopback(own["--online-loopback"][-1])
            assert bases[0] not in taken, "%s: base %d is port/play's" % (os.path.basename(path), bases[0])
            assert own.get("--tag", [""])[-1] != DEFAULTS["tag"], "a native build needs a tag of its own"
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
    One d-pad right and one left on the lobby end on the start entry wherever its focus was."""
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
        return None                 # right, then left: the start entry, wherever the focus was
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
    lobby's start entry; it has one 'level mark' after that A, and every step after the mark counts from it in seconds
    ('+SECONDS', so the menus' pace before the level does not move the steps in the game); an A on a lobby after the
    mark (a second game from the same lobby) comes only as the first pad's next press after its B on the post-game
    statistics, which opens the lobby afresh; it keeps the game's map copies with --cache (a name of its own for each
    link tag), and the runner's guard for it is the campaign screens' only. No game-start script steps on the main
    menu's campaign entry (the general rule) but one with --campaign, whose level needs no lobby. An A on a lobby after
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
        # the host's A on its lobby's start entry, or a guest's A on the games list (it joins; the host starts the game
        # for both)
        lobby_a = [s["line"] for s in presses(steps) if s["words"][0] == "a-button" and s.get("pad", 1) == 1
                   and expected_screen(s["note"]) in (0xe, 0xd)]
        campaign = CAMPAIGN in own
        assert mark is not None and (campaign or lobby_a and lobby_a[0] < mark), (name, mark, lobby_a)
        before = [line for line in lobby_a if line < mark]
        # an A on a lobby after the mark is a second game from the same lobby
        # or the way to its game type, and one on a
        # games list there joins another copy's game
        for line in lobby_a:
            if line >= mark:
                problem = later_lobby_press([s for s in presses(steps) if s.get("pad", 1) == 1 and s["line"] <= line])
                assert not problem, (name, line, problem)
        # the script takes a lobby's start entry, or another copy starts its game; the lobby rules see the first kind
        # only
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
