"""Check that scripts for a shared game schedule each player's presses in the order the others need.
The checks cover system link and split screen. Some also check the game's source for the rules the scripts rely on.

Start with menu_seconds and in_game_seconds. The first counts from the start of the script.
The second counts from the start of the level. The functions marked @check group the scripts by what the players do.
"""
import os
import re

from runner.screens import GAMES_LIST, MAIN_MENU, POSTGAME_RESULTS, SESSION_LOBBY
from runner.scripts import GAME_START, expected_screen, level_offsets, script_settings
from runner.source_numbers import source_in_numbers
from tests.common import PLAY, check, presses, read_source, script_header, scripts, steps_of
from tests.script_games import (
    CHOICE_DIALOG, CHOOSE_PROFILE, GAME_VARIANTS, PROFILE_NAME_KEYBOARD, SCREEN_CHANGE_SECONDS, SQUAD_SETTINGS)


# Screen ids in the scripts' notes.
HANDICAP, SQUAD_LEADER = 0x2d, 0xb1
MP_PAUSE, CHANGE_TEAMS, GAME_TYPES = 0xc3, 0xc6, 0xcf
# Dialog ID within the choice screen.
POST_GAME_LEAVE_DIALOG = 0x98
# Leave time for a quit or a choice in a pause menu to take effect before the next player acts.
IN_GAME_GAP_SECONDS = 40
# A second game needs its countdown and load even when the map is already copied.
LEVEL_LOAD_SECONDS = 40


def scripts_by_name():
    return dict((os.path.basename(path)[:-4], path) for path in scripts())


def source_function(file, name, missing=None):
    """Return the body of NAME in the game file FILE. Include the return type or full signature to check it too."""
    text = read_source(file)
    signature = re.escape(name) + (r"\s*" if name.endswith(")") else r"\([^{;]*")
    found = re.search(r"\n[^\n;]*\b%s\{(.*?)\n\}" % signature, text, re.S)
    assert found, missing or "%s has no function %s" % (file, name)
    return found.group(1)


def game_steps(path):
    """A game-start script's presses after its level mark, in order: (seconds after the level's start, pad, button, the
    screen its note names, note)."""
    offsets, _ = level_offsets(path)
    return [(offsets[x["line"]], x.get("pad", 1), x["words"][0], expected_screen(x["note"]), x["note"])
            for x in presses(steps_of(path)) if x["line"] in offsets]


def in_game_seconds(path, screen, button, words=""):
    """A game-start script's steps after its level mark on a screen (by the id its note names) with a button, and a
    phrase of the note when given: their seconds after the level's start, in order."""
    return [at for at, _, key, page, note in game_steps(path)
            if key == button and page == screen and words in note]


def first_pad_starts(path):
    """Return the times of the first gamepad's Start presses after the level mark."""
    return [at for at, pad, button, _, _ in game_steps(path) if button == "start-button" and pad == 1]


def starts_after_quit(path, quits):
    """Return the times of all Start presses after another copy quits."""
    return [at for at, _, button, _, _ in game_steps(path) if button == "start-button" and at > quits]


def menu_seconds(path, screen, button, words=""):
    """A script's steps before its level mark on a screen with a button (and a phrase of the note): their times, seconds
    after the script's start."""
    _, mark = level_offsets(path)
    return [s["time"] for s in presses(steps_of(path))
            if (mark is None or s["line"] < mark) and s["words"][0] == button
            and expected_screen(s["note"]) == screen and words in s["note"]]


def quit_dialogs(path, pad=1):
    """The quit dialogs a pad opens in a game-start script's game and what it does with each: (second of the A on the
    pause screen's quit entry, 'closes' with the second of its B, or 'takes' with the second of its A on the dialog), in
    order."""
    found, asked = [], None
    for at, p, button, screen, note in game_steps(path):
        if p != pad:
            continue
        if screen == MP_PAUSE and button == "a-button" and "(quit)" in note:
            asked = at
        elif screen == CHOICE_DIALOG and asked is not None and button in ("a-button", "b-button"):
            found.append((asked, "takes" if button == "a-button" else "closes", at))
            asked = None
    return found


def dialogs_end(dialogs):
    """Return when the last of DIALOGS (from quit_dialogs) is closed or taken, in seconds from the level's start."""
    return max(at for _, _, at in dialogs)


def loopback_group(paths, names):
    """Return the paths of the system link scripts in NAMES after checking that each exists and starts a game.
    Each copy uses a base number for its network ports. Its --online-loopback setting lists its own base first,
    then the bases of all the other copies in the group.
    """
    for name in names:
        assert name in paths, "%s.txt is not a script here" % name
    settings = {n: script_settings(paths[n])[0] for n in names}
    own = {n: PLAY.online_loopback(settings[n]["--online-loopback"][-1]) for n in names}
    for n in names:
        assert sorted(own[n][1:]) == sorted(own[m][0] for m in names if m != n), (n, own)
        assert GAME_START in settings[n], n
    return [paths[n] for n in names]


def third_joins_first(second, third):
    """Check that THIRD joins before SECOND and return the last join time and both scripts' times for diagnostics."""
    joins = {path: menu_seconds(path, GAMES_LIST, "a-button", "joins") for path in (second, third)}
    assert len(joins[second]) == len(joins[third]) == 1 and joins[third][0] < joins[second][0], joins
    return joins[second][0], joins


def second_pad_signs_in(path, before):
    """Check for two presses by the second gamepad on the profile list or name keyboard.
    Both must come before BEFORE, a time in seconds from the script's start."""
    signs = [step["time"] for step in presses(steps_of(path))
             if step.get("pad", 1) == 2
             and expected_screen(step["note"]) in (CHOOSE_PROFILE, PROFILE_NAME_KEYBOARD)]
    assert len(signs) == 2 and max(signs) < before, (path, signs, before)


def host_hands_the_lead_on(host, joined):
    """The second at which the script HOST makes another copy the leader: it opens the squad leader screen (B on its
    lobby) 25 s after the last copy has JOINED at least, for the screen needs three copies in."""
    opens = menu_seconds(host, SESSION_LOBBY, "b-button", "squad leader")
    hands = menu_seconds(host, SQUAD_LEADER, "a-button", "leader")
    assert len(opens) == 1 and opens[0] >= joined + SCREEN_CHANGE_SECONDS, (opens, joined)
    assert len(hands) == 1 and hands[0] > opens[0], (hands, opens)
    return hands[0]


def new_leader_starts(leader, others, handed):
    """The script LEADER takes the lobby's start entry 25 s after it was HANDED the lead at least, and none of the
    OTHERS does."""
    starts = menu_seconds(leader, SESSION_LOBBY, "a-button", "start entry")
    assert len(starts) == 1 and starts[0] >= handed + SCREEN_CHANGE_SECONDS, (starts, handed)
    for path in others:
        assert not menu_seconds(path, SESSION_LOBBY, "a-button"), (
            "%s takes the lobby's start entry" % os.path.basename(path))


def handicap_and_end_times(guest, leader):
    """Check that the leader ends the game at least 40 seconds after the guest chooses a handicap."""
    handicap = in_game_seconds(guest, HANDICAP, "a-button")
    ends = in_game_seconds(leader, CHOICE_DIALOG, "a-button", "ends the game")
    assert len(handicap) == 1 and len(ends) == 1 and ends[0] >= handicap[0] + IN_GAME_GAP_SECONDS, (handicap, ends)
    return handicap, ends


def guest_leaves_before_leader(guest, leader, ends, copy):
    """Check that the guest leaves first and return the time of the leader's B on the statistics screen."""
    assert not in_game_seconds(guest, CHOICE_DIALOG, "a-button", "ends the game"), "the %s copy does not lead" % copy
    back_guest = in_game_seconds(guest, POSTGAME_RESULTS, "b-button")
    leaves = in_game_seconds(guest, CHOICE_DIALOG, "a-button", "leaves the session")
    back_leader = in_game_seconds(leader, POSTGAME_RESULTS, "b-button")
    assert len(back_guest) == 1 and back_guest[0] >= ends[0] + 30, (back_guest, ends)
    assert len(leaves) == 1 and leaves[0] > back_guest[0], (leaves, back_guest)
    assert len(back_leader) == 1 and back_leader[0] >= leaves[0] + 10, (back_leader, leaves)
    return back_leader[0]


def third_leaves_before_the_leader(third, leader, quits):
    """Check that the third copy chooses its handicap after the quit and leaves before the leader.
    Return the times of the leader's end request and B in seconds from the level's start."""
    handicap, ends = handicap_and_end_times(third, leader)
    assert handicap[0] > quits, (handicap, quits)
    return ends[0], guest_leaves_before_leader(third, leader, ends, "third")


def looks_and_goes_on(path, quits):
    """The copy that plays PATH stays as another QUITS: it has opened its own quit dialog before that and closed it with
    B, and its next start comes 40 s after it at least."""
    asks = in_game_seconds(path, MP_PAUSE, "a-button", "(quit)")
    closes = in_game_seconds(path, CHOICE_DIALOG, "b-button", "closes it")
    assert asks and closes and asks[0] < closes[0] < quits, (path, asks, closes, quits)
    later = starts_after_quit(path, quits)
    assert later and later[0] >= quits + IN_GAME_GAP_SECONDS, (path, later, quits)
    assert not in_game_seconds(path, CHOICE_DIALOG, "a-button", "leaves the game"), path


def one_player_leaves_then_the_other(path):
    """The seconds at which the two players of PATH's copy leave the game: the first gamepad takes the quit dialog's
    first choice, and the second closes one dialog and takes the next, each opening at least 40 s after the last answer."""
    first, second = quit_dialogs(path, 1), quit_dialogs(path, 2)
    assert [what for _, what, _ in first] == ["takes"], first
    assert [what for _, what, _ in second] == ["closes", "takes"], second
    assert (second[0][0] >= first[0][2] + IN_GAME_GAP_SECONDS
            and second[1][0] >= second[0][2] + IN_GAME_GAP_SECONDS), (first, second)
    gone = second[1][2]
    assert [(p, b) for at, p, b, _, _ in game_steps(path) if at > gone] == [(2, "b-button")] * 4, \
        "after its quit the second gamepad alone answers the main menu"
    return first[0][2], gone


def looks_around_two_quits(path, quits, count):
    """The copy that plays PATH opens and closes its quit dialog COUNT times. The first closes before the first quit,
    the second, if any, stays 40 s clear of both QUITS, the third opens at least 40 s after the second quit."""
    dialogs = quit_dialogs(path)
    assert [what for _, what, _ in dialogs] == ["closes"] * count, dialogs
    assert dialogs[0][2] < quits[0], (dialogs, quits)
    if count > 1:
        assert (quits[0] + IN_GAME_GAP_SECONDS <= dialogs[1][0]
                and dialogs[1][2] + IN_GAME_GAP_SECONDS <= quits[1]), (dialogs, quits)
    if count > 2:
        assert quits[1] + IN_GAME_GAP_SECONDS <= dialogs[2][0], (dialogs, quits)


def the_lead_is_handed_on_by_the_games_rules():
    """Checks the game's rules for handing over the lead, choosing a new host and leaving a session.
    c_potential_squad_leader_player_list::fill lists remote players in reverse slot order.
    network_session_member_is_better_host favors the copy that reaches the most others, then the one with fewer
    players. A leader that does not host requests a handover from the host, which accepts requests only from
    the leader. With one local non-guest account and more than two machines, that account's B in the lobby
    opens the squad leader screen on the leader's copy. In these games a quit signs out only the player who
    asks if another account stays signed in on that copy."""
    fill = source_function("settings_and_options_screens.cpp", "c_potential_squad_leader_player_list::fill")
    assert "players[count++] = i;" in fill and "while (--count >= 0)" in fill, "the list begins with another"

    better = source_function("network_session_host_choice.cpp", "network_session_member_is_better_host")
    fewer, more = "else if (first_players < second_players)", "else if (first_players > second_players)"
    order = [better.find(words) for words in (
        "if (first_bits > second_bits)", "result = true;", "else if (first_bits < second_bits)", fewer, more,
        "session_member_score_order(")]
    assert -1 not in order and order == sorted(order), order
    assert "long first_players = first->player_count;" in better, "the second key is not the player count"
    assert "result = true;" in better[better.find(fewer):better.find(more)], "fewer players do not come first"

    hosts = "network_session_host_and_peers.cpp"
    assert "member_index == session->leader_index && member_index != session->local_member_index" in source_function(
        hosts, "network_session_handle_delegate_leader"), "the host takes a hand-over from another than the leader"
    asks = source_function(hosts, "network_session_delegate_leader")
    assert 0 <= asks.find("session->leader_index = member_index;") < asks.find(
        "network_session_send_to_host(session, _network_message_type_delegate_leader"), "no request to the host"

    screens = "network_session_screens.cpp"
    assert re.search(r"if \(network_session_manager_is_leader\(\)\)\s*\{\s*"
                     r"session_lobby_leader_ask_to_leave\(controller, machine_count == 2\);",
                     source_function(screens, "session_lobby_back_pressed")), "a leader's B opens another screen"
    leave = source_function(screens, "session_lobby_leader_ask_to_leave")
    assert 0 <= leave.find("dialog_choice_show(") < leave.find("window_manager_open_submenu_screen("), \
        "two players in the session do not get the leave choice"
    leaves = source_function("mp_pause_game.cpp", "mp_pause_game_quit_confirmed")
    assert "(alone || player_slots_count_online_accounts() == 1)" in leaves and 0 <= leaves.find(
        "session_lobby_begin_leave(controller_index);") < leaves.find("profile->sign_out();"), \
        "a quit does not sign only the asking player out"


def lead_goes_to_a_guest(host, second, third, quitter):
    """Check that the host gives the lead to the second copy, which joins last and starts the game.
    QUITTER leaves the game. The other two copies keep playing until the leader ends the game.
    Return four times in seconds. The second copy's join counts from the start of its script.
    The quit, the end of the game and the leader's return to the lobby each count from the start
    of the level on the copy that makes the press."""
    joined, _ = third_joins_first(second, third)
    new_leader_starts(second, (host, third), host_hands_the_lead_on(host, joined))
    quits = in_game_seconds(quitter, CHOICE_DIALOG, "a-button", "leaves the game")
    asks = in_game_seconds(quitter, MP_PAUSE, "a-button", "(quit)")
    assert len(quits) == 1 and asks and asks[-1] < quits[0], (quitter, asks, quits)
    for path in (host, second, third):
        if path != quitter:
            looks_and_goes_on(path, quits[0])
    leader = host if quitter == second else second
    return (joined, quits[0]) + third_leaves_before_the_leader(third, leader, quits[0])


def leader_with_two_players_stays(second, joined, quits, ends, back):
    """The second gamepad of the copy that leads signs in before the join, so its player heads the host's list. It opens
    its own quit dialog 40 s after the host QUITS at least and closes it before the game ENDS. BACK in the lobby its B,
    which signs its player out, comes before the first player's, which then leaves alone."""
    second_pad_signs_in(second, joined)
    steps = [(at, button, screen) for at, pad, button, screen, _ in game_steps(second) if pad == 2]
    assert [step[1:] for step in steps] == [
        ("start-button", "any"), ("a-button", MP_PAUSE), ("b-button", CHOICE_DIALOG),
        ("b-button", SESSION_LOBBY)], steps
    assert steps[0][0] >= quits + IN_GAME_GAP_SECONDS and steps[2][0] < ends, (steps, quits, ends)
    first = [at for at, pad, button, screen, _ in game_steps(second)
             if (pad, button, screen) == (1, "b-button", SESSION_LOBBY)]
    assert len(first) == 1 and back < steps[3][0] < first[0], (back, steps, first)


def guest_join_time(guest):
    """Check for exactly one join and return its time in script seconds."""
    joins = menu_seconds(guest, GAMES_LIST, "a-button", "joins")
    assert len(joins) == 1, joins
    return joins[0]


def check_start_after_join(host, joined):
    """Check that the host starts once, at least a minute after the guest joins."""
    starts = menu_seconds(host, SESSION_LOBBY, "a-button", "start entry")
    assert len(starts) == 1 and starts[0] >= joined + 60, (starts, joined)


def host_quit_time(host):
    """Check that the host confirms one quit and return its time in seconds from the level's start."""
    quits = in_game_seconds(host, CHOICE_DIALOG, "a-button", "leaves the game")
    assert len(quits) == 1, quits
    return quits[0]


def guest_with_two_players_goes_on(host, guest):
    """The guest's second gamepad signs in before the join; the host starts 60 s after the join at least, and quits. The
    guest's second player opens the pause screen 40 s after that at least and leaves the game; the first plays on, and
    its B on the post-game statistics comes 60 s later at least."""
    # A sign-in error takes precedence over a bad start time, after the join check passes.
    joined = guest_join_time(guest)
    second_pad_signs_in(guest, joined)
    check_start_after_join(host, joined)
    host_quits = host_quit_time(host)
    steps = game_steps(guest)
    opens = [at for at, pad, button, _, _ in steps if (pad, button) == (2, "start-button")]
    assert len(opens) == 1 and opens[0] >= host_quits + IN_GAME_GAP_SECONDS, (opens, host_quits)
    quits = [(pad, at) for at, pad, button, screen, _ in steps if (button, screen) == ("a-button", CHOICE_DIALOG)]
    assert len(quits) == 1 and quits[0][0] == 2 and quits[0][1] > opens[0], quits
    back = [at for at, pad, button, screen, _ in steps if (pad, button, screen) == (1, "b-button", POSTGAME_RESULTS)]
    assert len(back) == 1 and back[0] >= quits[0][1] + 60, (back, quits)


@check
def lead_and_two_player_games_keep_their_order():
    """The lead goes to a guest, and then the host quits (game-link-lead-*), or the leader (game-link-leader-quits-*),
    or the host while the leader has two players (game-link-lead-two-*); and a guest with two players goes on without
    its host (game-link-two-player-*). Each copy's steps in a game are counted from its own level's start."""
    the_lead_is_handed_on_by_the_games_rules()
    paths = scripts_by_name()
    host, second, third = loopback_group(paths, ["game-link-lead-" + copy for copy in ("host", "guest", "third")])
    lead_goes_to_a_guest(host, second, third, quitter=host)
    assert all(step.get("pad", 1) == 1 for step in presses(steps_of(second))), second
    host, second, third = loopback_group(
        paths, ["game-link-leader-quits-" + copy for copy in ("host", "guest", "third")])
    lead_goes_to_a_guest(host, second, third, quitter=second)
    assert all(step.get("pad", 1) == 1 for step in presses(steps_of(second))), second
    host, second, third = loopback_group(paths, ["game-link-lead-two-" + copy for copy in ("host", "guest", "third")])
    leader_with_two_players_stays(second, *lead_goes_to_a_guest(host, second, third, quitter=host))
    guest_with_two_players_goes_on(*loopback_group(paths, ["game-link-two-player-host", "game-link-two-player-guest"]))


def lead_goes_there_and_back(host, second, third):
    """In the lobby: the host makes the second copy the leader; that one, 25 s later at least, asks for the host to lead
    again (the second entry of its list: the host's player); the host gives the lead to the second copy once more, which
    then asks for the third. The next list opens at least 25 s after each handover. The third starts the game.
    The A on the second entry follows the move down within 4 s, since a list can change under the focus."""
    joined, _ = third_joins_first(second, third)
    host_opens = menu_seconds(host, SESSION_LOBBY, "b-button", "squad leader")
    host_hands = menu_seconds(host, SQUAD_LEADER, "a-button", "leader")
    second_opens = menu_seconds(second, SESSION_LOBBY, "b-button", "squad leader")
    second_moves = menu_seconds(second, SQUAD_LEADER, "dpad-down", "second entry")
    second_asks = menu_seconds(second, SQUAD_LEADER, "a-button", "asks the host")
    assert [len(x) for x in (host_opens, host_hands, second_opens, second_asks)] == [2] * 4, (
        host_opens, host_hands, second_opens, second_asks)
    assert len(second_moves) == 1 and second_opens[0] < second_moves[0] < second_asks[0] <= second_moves[0] + 4, (
        second_opens, second_moves, second_asks)
    order = [joined, host_opens[0], host_hands[0], second_opens[0], second_asks[0], host_opens[1], host_hands[1],
             second_opens[1], second_asks[1]]
    assert order == sorted(order), order
    for before, after in ((joined, host_opens[0]), (host_hands[0], second_opens[0]), (second_asks[0], host_opens[1]),
                          (host_hands[1], second_opens[1])):
        assert after >= before + SCREEN_CHANGE_SECONDS, (before, after)
    new_leader_starts(third, (host, second), second_asks[1])


def check_lobby_leave(path, earliest):
    """Check that B waits until EARLIEST and return the time of the following leave confirmation."""
    back = in_game_seconds(path, SESSION_LOBBY, "b-button")
    leaves = in_game_seconds(path, CHOICE_DIALOG, "a-button", "leaves the session")
    assert len(back) == 1 and back[0] >= earliest, (path, back, earliest)
    assert len(leaves) == 1 and leaves[0] > back[0], (path, leaves, back)
    return leaves[0]


def third_copy_ends_the_game(host, second, third):
    """In the game nobody leaves: each copy opens its quit dialog once and closes it, and the third, which leads, ends
    the game. It takes the session back to the lobby 30 s later at least, where first the second copy leaves, 30 s after
    that at least, then the host, at least 10 s after it, and the third last, alone for at least 30 s."""
    for path in (host, second, third):
        dialogs = quit_dialogs(path)
        assert len(dialogs) == 1 and dialogs[0][1] == "closes", (path, dialogs)
        assert not in_game_seconds(path, CHOICE_DIALOG, "a-button", "leaves the game"), path
    ends = in_game_seconds(third, CHOICE_DIALOG, "a-button", "ends the game")
    assert len(ends) == 1 and ends[0] > quit_dialogs(third)[0][2], ends
    for path in (host, second):
        assert not in_game_seconds(path, CHOICE_DIALOG, "a-button", "ends the game"), path
        assert not in_game_seconds(path, POSTGAME_RESULTS, "b-button"), "%s: the leader takes the session back" % path
    back = in_game_seconds(third, POSTGAME_RESULTS, "b-button")
    assert len(back) == 1 and back[0] >= ends[0] + 30, (back, ends)
    second_leaves = check_lobby_leave(second, back[0] + 30)
    host_leaves = check_lobby_leave(host, second_leaves + 10)
    third_b = in_game_seconds(third, SESSION_LOBBY, "b-button")
    assert len(third_b) == 1 and third_b[0] >= host_leaves + 30, (third_b, host_leaves)


def leader_with_two_players_quits(host, second, third):
    """The second copy, with two players, is made the leader and starts the game; then its players leave one after the
    other. The host looks at its own dialog before, between and after that, the third copy before it. The host ends the
    game."""
    joined, _ = third_joins_first(second, third)
    second_pad_signs_in(second, joined)
    new_leader_starts(second, (host, third), host_hands_the_lead_on(host, joined))
    quits = one_player_leaves_then_the_other(second)
    looks_around_two_quits(host, quits, 3)
    looks_around_two_quits(third, quits, 1)
    handicap = in_game_seconds(third, HANDICAP, "a-button")
    assert len(handicap) == 1 and handicap[0] >= quits[1] + IN_GAME_GAP_SECONDS, (handicap, quits)
    ends, _ = third_leaves_before_the_leader(third, host, quits[1])
    assert ends > dialogs_end(quit_dialogs(host)), (ends, quit_dialogs(host))


def host_with_two_players_quits(host, guest):
    """Checks the order of the scripts in which the host's players quit one after the other and the guest stays.
    The host's second gamepad signs in before the host makes the game. The guest allows time for the takeover and
    the finish countdown before pressing B on the post-game statistics."""
    makes = menu_seconds(host, GAMES_LIST, "a-button", "a new game")
    assert len(makes) == 1, makes
    second_pad_signs_in(host, makes[0])
    joined = guest_join_time(guest)
    assert joined >= makes[0] + 60, (joined, makes)
    check_start_after_join(host, joined)
    assert not menu_seconds(guest, SESSION_LOBBY, "a-button"), "the guest takes the lobby's start entry"
    quits = one_player_leaves_then_the_other(host)
    looks_around_two_quits(guest, quits, 2)
    back = in_game_seconds(guest, POSTGAME_RESULTS, "b-button")
    assert len(back) == 1 and back[0] >= quits[1] + 60, (back, quits)
    assert not in_game_seconds(guest, CHOICE_DIALOG, "a-button"), "the guest never quits: the game ends by itself"


@check
def handed_on_lead_and_two_player_leaders_quit_keep_their_order():
    """A guest that leads hands the lead back, and then to the third copy (game-link-lead-on-*); a leader with two
    players quits, one player after the other (game-link-leader-two-quits-*); and a host does (game-link-host-two-*)."""
    the_lead_is_handed_on_by_the_games_rules()
    paths = scripts_by_name()
    copies = loopback_group(paths, ["game-link-lead-on-" + copy for copy in ("host", "guest", "third")])
    lead_goes_there_and_back(*copies)
    third_copy_ends_the_game(*copies)
    leader_with_two_players_quits(*loopback_group(
        paths, ["game-link-leader-two-quits-" + copy for copy in ("host", "guest", "third")]))
    host_with_two_players_quits(*loopback_group(paths, ["game-link-host-two-quits", "game-link-host-two-guest"]))


def check_leader_return():
    """Check that only the leader's B on the results returns the session to the lobby.
    On other copies B offers a choice to leave. When reviewing results from the lobby, B just closes them."""
    source = source_in_numbers("postgame_statistics.cpp")
    m = re.search(r"\nbool c_postgame_statistics_screen::handle_back\(.*?\n\{(.*?)\n\}", source, re.S)
    returns = (r"else if \(is_leader\)\s*\{\s*session_party_return_to_lobby\(\);\s*\}\s*"
               r"else\s*\{\s*dialog_choice_show\(3, %d," % POST_GAME_LEAVE_DIALOG)
    assert (m and "bool is_leader = network_session_manager_is_leader();" in m.group(1)
            and re.search(returns, m.group(1))), "the post-game statistics' B is not the leader's way back alone"
    wrong = "the way back to the lobby is not the leader's"
    body = source_function("session_lobby.cpp", "void session_party_return_to_lobby(void)", wrong)
    assert re.search(r"if \(network_session_manager_is_leader\(\)\)\s*network_session_manager_return_to_lobby\(\);",
                     body), wrong


def check_host_restarts(path):
    """Check both games and return the restart, end and results times from the first level's start.
    The host starts once before the mark. After each End Game it waits at least 30 s for the results.
    B reopens the lobby with Start focused. Allow 30 s before the next A, then 40 s for the countdown
    and the level to load with the map copies already in place."""
    first = menu_seconds(path, SESSION_LOBBY, "a-button", "start entry")
    restart = in_game_seconds(path, SESSION_LOBBY, "a-button", "start entry again")
    ends = in_game_seconds(path, CHOICE_DIALOG, "a-button", "ends the")
    backs = in_game_seconds(path, POSTGAME_RESULTS, "b-button")
    starts = first_pad_starts(path)
    assert len(first) == 1 and len(restart) == 1 and len(ends) == 2 and len(backs) == 2, (
        path, first, restart, ends, backs)
    assert ends[0] + 30 <= backs[0] and backs[0] + 30 <= restart[0], (ends, backs, restart)
    later = [at for at in starts if at > restart[0]]
    assert (later and later[0] >= restart[0] + LEVEL_LOAD_SECONDS
            and any(at < ends[0] for at in starts)), (starts, restart)
    assert restart[0] < ends[1] and ends[1] + 30 <= backs[1], (restart, ends, backs)
    return restart[0], ends, backs


def check_split_screen_replay(split):
    """Check that the split-screen player leaves the lobby after returning from the second results screen."""
    _, _, backs = check_host_restarts(split)
    leaves = in_game_seconds(split, SESSION_LOBBY, "b-button")
    assert len(leaves) == 1 and leaves[0] > backs[1], (leaves, backs)


def check_guest_stays(host, guest):
    """Check that the guest joins at least 60 s before the first start and stays for both games.
    Only the host starts and ends games. Between quit dialogs the guest makes one press in game two,
    at least 60 s after the restart. The host ends game two at least 40 s after the guest closes its second dialog.
    The guest waits at least 30 s for the results and leaves at least 10 s before the host returns to the lobby."""
    check_start_after_join(host, guest_join_time(guest))
    restart, ends, backs = check_host_restarts(host)
    assert not (menu_seconds(guest, SESSION_LOBBY, "a-button")
                or in_game_seconds(guest, SESSION_LOBBY, "a-button")), "the guest takes the lobby's start entry"
    assert not in_game_seconds(guest, CHOICE_DIALOG, "a-button", "ends the"), "the guest does not lead"
    dialogs = quit_dialogs(guest)
    assert [what for _, what, _ in dialogs] == ["closes"] * 2, dialogs
    assert dialogs[0][2] < ends[0], (dialogs, ends)
    between = [at for at, _, _, _, _ in game_steps(guest) if dialogs[0][2] < at < dialogs[1][0]]
    assert len(between) == 1 and between[0] >= restart + 60, (between, restart)
    assert dialogs[1][2] + IN_GAME_GAP_SECONDS <= ends[1], (dialogs, ends)
    back = in_game_seconds(guest, POSTGAME_RESULTS, "b-button")
    leaves = in_game_seconds(guest, CHOICE_DIALOG, "a-button", "leaves the session")
    assert len(back) == 1 and back[0] >= ends[1] + 30, (back, ends)
    assert len(leaves) == 1 and leaves[0] > back[0] and backs[1] >= leaves[0] + 10, (leaves, back, backs)


@check
def second_games_from_one_lobby():
    """Check two games from one lobby in split screen and on system link.
    Every step after the level mark counts from the first game's level start."""
    paths = scripts_by_name()
    assert "game-split-screen-again" in paths, "game-split-screen-again.txt is not a script here"
    host, guest = loopback_group(paths, ("game-link-again-host", "game-link-again-guest"))
    check_leader_return()
    check_split_screen_replay(paths["game-split-screen-again"])
    check_guest_stays(host, guest)


def check_rehost_lobby(host, second, third):
    """Check the join order that lets the third copy take over when the host quits.
    The third copy joins first. The second signs in two players, so the third has fewer players.
    The host waits at least 60 s after both have joined."""
    second_join, _ = third_joins_first(second, third)
    # Require exactly one press on the name keyboard before this join. second_pad_signs_in
    # counts the profile list and keyboard together, including presses after the join.
    pads = [s["time"] for s in presses(steps_of(second)) if s.get("pad", 1) == 2 and s["time"] is not None
            and s["time"] < second_join and expected_screen(s["note"]) == PROFILE_NAME_KEYBOARD]
    assert len(pads) == 1, pads
    check_start_after_join(host, second_join)


def check_host_rejoins(host, third, quit_time, backs):
    """Check the original host's return as a guest and return the list of restart times.
    Allow 40 s to reach the main menu after quitting, 30 s after the leader's B before the join,
    and 60 s after the join before the second game starts."""
    menu = in_game_seconds(host, MAIN_MENU, "a-button")
    joined = in_game_seconds(host, GAMES_LIST, "a-button", "joins")
    again = in_game_seconds(third, SESSION_LOBBY, "a-button", "start entry again")
    assert len(menu) == 1 and menu[0] >= quit_time + IN_GAME_GAP_SECONDS, (menu, quit_time)
    assert len(joined) == 1 and joined[0] >= backs[0] + 30, (joined, backs)
    assert len(again) == 1 and again[0] >= joined[0] + 60, (again, joined)
    return again


def check_rehost_departures(host, second, third, ends, backs):
    """Check that the original host leaves from the results before the new host returns to the lobby.
    The second copy signs out its second pad before leaving. The third waits at least 25 s to leave last."""
    leaves = dict((p, in_game_seconds(p, CHOICE_DIALOG, "a-button", "leaves the session")) for p in (host, second))
    stats = in_game_seconds(host, POSTGAME_RESULTS, "b-button")
    assert len(stats) == 1 and stats[0] >= ends[1] + 30, (stats, ends)
    assert [len(x) for x in leaves.values()] == [1, 1] and leaves[host][0] + 10 <= backs[1], (leaves, backs)
    lobby = [(at, pad) for at, pad, button, screen, _ in game_steps(second)
             if screen == SESSION_LOBBY and button == "b-button"]
    assert [pad for _, pad in lobby] == [2, 1] and lobby[0][0] >= backs[1] + 20, (lobby, backs)
    last = in_game_seconds(third, SESSION_LOBBY, "b-button")
    assert len(last) == 1 and last[0] >= leaves[second][0] + SCREEN_CHANGE_SECONDS, (last, leaves)


@check
def a_new_hosts_second_game_keeps_its_order():
    """Check that the third copy takes over, ends game one and starts game two with the old host as a guest."""
    paths = scripts_by_name()
    host, second, third = loopback_group(
        paths, ("game-link-rehost-host", "game-link-rehost-guest", "game-link-rehost-third"))
    check_rehost_lobby(host, second, third)

    # Only the original host quits. Allow 60 s before the third copy presses Start and 30 s from each end to B.
    quit_time = host_quit_time(host)
    starts = {p: first_pad_starts(p) for p in (host, second, third)}
    ends = in_game_seconds(third, CHOICE_DIALOG, "a-button", "ends the")
    backs = in_game_seconds(third, POSTGAME_RESULTS, "b-button")
    assert len(ends) == 2 and len(backs) == 2 and starts[third][0] >= quit_time + 60, (starts, ends, backs, quit_time)
    assert ends[0] + 30 <= backs[0] and ends[1] + 30 <= backs[1], (ends, backs)
    for p in (host, second):
        assert not in_game_seconds(p, CHOICE_DIALOG, "a-button", "ends the"), "%s does not lead the second game" % p

    again = check_host_rejoins(host, third, quit_time, backs)
    # Every copy waits at least 60 s to press Start and closes its quit dialog before the new host ends game two.
    for p in (host, second, third):
        later = [at for at in starts[p] if at > again[0]]
        assert later and later[0] >= again[0] + 60, (p, starts[p], again)
        dialogs = [x for x in quit_dialogs(p) if x[0] > again[0]]
        assert [what for _, what, _ in dialogs] == ["closes"] and dialogs[0][2] < ends[1], (p, dialogs, ends)
    assert not [at for at, _, _, _, _ in game_steps(second) if at < again[0]], "the second copy presses nothing before"
    check_rehost_departures(host, second, third, ends, backs)


def check_lobby_rules():
    """Check who may choose lobby entries and when Change Teams appears fourth on the pause menu."""
    wrong = "the lobby's entries are not the leader's"
    body = source_function("network_session_screens.cpp", "void c_session_lobby_screen::handle_lobby_choice", wrong)
    assert re.search(r"signed_in\) &&\s+network_session_manager_is_leader\(\)\)",
                     body), wrong
    source = source_in_numbers("mp_pause_game.cpp")
    m = re.search(r"\nc_mp_pause_game_list::c_mp_pause_game_list\(.*?\n\{(.*?)\n\}", source, re.S)
    items = re.findall(r"\.item = (\d+);", m.group(1))
    assert items == ["0", "1", "2", "3", "4", "5"] and re.search(
        r"if \(mp_pause_game_can_change_teams\(\)\)\s*\{[^}]*\.item = 3;", m.group(1)), items


def check_guest_arrival(host, guest):
    """Check the guest joins between the host's two games and leaves before the host returns again."""
    first = menu_seconds(host, SESSION_LOBBY, "a-button", "start entry")
    join = menu_seconds(guest, GAMES_LIST, "a-button", "joins")
    back = in_game_seconds(host, POSTGAME_RESULTS, "b-button")
    again = in_game_seconds(host, SESSION_LOBBY, "a-button", "start entry again")
    assert [len(x) for x in (first, join, back, again)] == [1, 1, 2, 1], (first, join, back, again)
    assert first[0] >= 600, first
    for late in (10, 90):  # the first level's start, seconds after the A
        level = first[0] + late
        assert level + back[0] + 30 <= join[0] <= level + again[0] - 30, (late, first, back, join, again)
    ends = in_game_seconds(host, CHOICE_DIALOG, "a-button", "ends the")
    assert len(ends) == 1 and back[0] >= ends[0] + 90, (ends, back)
    dialogs = quit_dialogs(guest)
    assert [what for _, what, _ in dialogs] == ["closes", "takes"], dialogs
    assert (dialogs[1][0] >= dialogs[0][2] + IN_GAME_GAP_SECONDS
            and back[1] >= again[0] + dialogs[1][2] + 60), (dialogs, again, back)
    mine = quit_dialogs(host)
    assert [what for _, what, _ in mine] == ["closes"] and again[0] + LEVEL_LOAD_SECONDS <= mine[0][0], (mine, again)
    assert mine[0][2] <= again[0] + dialogs[1][2] - IN_GAME_GAP_SECONDS, (mine, dialogs)


def check_leader_changes_type(path):
    """Check the leader selects a new type and variant, then opens Change Teams in the second game."""
    steps = [(at, button, screen) for at, _, button, screen, _ in game_steps(path)]
    back = in_game_seconds(path, POSTGAME_RESULTS, "b-button")
    way = [(b, screen) for at, b, screen in steps if back[0] < at]
    expected = [
        ("dpad-right", SESSION_LOBBY), ("a-button", SESSION_LOBBY),
        ("dpad-down", SQUAD_SETTINGS), ("a-button", SQUAD_SETTINGS),
        ("dpad-up", GAME_TYPES), ("dpad-up", GAME_TYPES), ("dpad-up", GAME_TYPES),
        ("a-button", GAME_TYPES), ("a-button", GAME_VARIANTS),
        ("dpad-left", SESSION_LOBBY), ("a-button", SESSION_LOBBY)]
    assert way[:len(expected)] == expected, (path, way[:len(expected)])
    again = [at for at, b, screen in steps if screen == SESSION_LOBBY and b == "a-button"][-1]
    teams = in_game_seconds(path, MP_PAUSE, "a-button", "change teams")
    pages = in_game_seconds(path, CHANGE_TEAMS, "b-button")
    ends = in_game_seconds(path, CHOICE_DIALOG, "a-button", "ends the")
    assert len(teams) == 1 and len(pages) == 1 and len(ends) == 2, (path, teams, pages, ends)
    assert again + 70 <= teams[0] < pages[0] < ends[1], (path, again, teams, ends)
    assert ends[0] + 90 <= back[0] and ends[1] + 90 <= back[1], (path, ends, back)


def check_guest_response(host, guest):
    """Check the guest waits through the first game, opens Change Teams in the second and leaves first."""
    check_start_after_join(host, guest_join_time(guest))
    again = in_game_seconds(host, SESSION_LOBBY, "a-button", "start entry")
    teams = in_game_seconds(guest, MP_PAUSE, "a-button", "change teams")
    pages = in_game_seconds(guest, CHANGE_TEAMS, "b-button")
    ends = in_game_seconds(host, CHOICE_DIALOG, "a-button", "ends the")
    assert len(again) == 1 and len(teams) == 1 and teams[0] >= again[0] + 70, (again, teams)
    assert not [at for at, _, _, _, _ in game_steps(guest) if at < again[0]], "the guest presses nothing before"
    assert pages[0] + 30 <= ends[1], (pages, ends)
    stats = in_game_seconds(guest, POSTGAME_RESULTS, "b-button")
    leaves = in_game_seconds(guest, CHOICE_DIALOG, "a-button", "leaves the session")
    back = in_game_seconds(host, POSTGAME_RESULTS, "b-button")
    assert len(stats) == 1 and stats[0] >= ends[1] + 90, (stats, ends)
    assert len(leaves) == 1 and back[1] >= leaves[0] + 10, (leaves, back)


@check
def a_lobby_back_from_a_game_takes_a_guest_or_a_new_type():
    """Checks the scripts in which a guest joins or the leader changes the game type between games in the same lobby.
    In game-link-back-host and game-link-back-guest the host starts alone at least 600 s into the run to allow
    for startup map copies. The guest joins on the run's clock, at least 30 s after the host returns to the lobby
    and 30 s before the second start, even if the first level starts 10 to 90 s after A. The guest closes one
    quit dialog and opens the next at least 40 s later to take its first choice. The host's second B on the
    statistics comes at least 60 s after the guest's quit, counting the guest's time from the host's second A.
    The leader allows at least 90 s from End Game to B on the statistics. The finish countdown takes 7 s
    on the game clock and can take longer on the run's clock.

    In game-split-screen-type and game-link-type-host and -guest, the leader returns from the first statistics
    screen, takes the lobby's second entry, chooses a game type and variant, then starts again. Both lobby
    entries belong to the leader (handle_lobby_choice). Each copy opens Change Teams (0xc6) only in the second
    game. It appears fourth on the pause menu only when mp_pause_game_can_change_teams allows it."""
    paths = scripts_by_name()
    check_lobby_rules()
    check_guest_arrival(*loopback_group(paths, ("game-link-back-host", "game-link-back-guest")))
    host, guest = loopback_group(paths, ("game-link-type-host", "game-link-type-guest"))
    assert "game-split-screen-type" in paths, "game-split-screen-type.txt is not a script here"
    check_leader_changes_type(paths["game-split-screen-type"])
    check_leader_changes_type(host)
    check_guest_response(host, guest)


def guest_leave_time(steps):
    """When a joining copy leaves its lobby: its A on the leave dialog, or a B on the lobby that leaves it; None when it
    never does."""
    times = [s["time"] for s in presses(steps)
             if (expected_screen(s["note"]) == CHOICE_DIALOG and "leave" in s["note"]
                 and s["words"][0] == "a-button")
             or (expected_screen(s["note"]) == SESSION_LOBBY and s["words"][0] == "b-button"
                 and "leaves" in s["note"])]
    return max(times) if times else None


@check
def hosts_wait_for_their_guests():
    """A joining copy (a script whose opening comment says "run with NAME.txt", NAME a hosting script) and its host name
    each other's base, and where the host's lobby B is written for a lobby the other copy has left (join-host.txt,
    join-host-waits.txt: the host then leaves with no dialog), the guest leaves at least 25 s before it."""
    paths = scripts_by_name()
    pairs = 0
    for name, path in sorted(paths.items()):
        m = re.search(r"\(run with ([\w-]+)\.txt", script_header(path))
        if not m or not m.group(1).startswith("join-host") or name.startswith("join-host"):
            continue
        host = m.group(1)
        assert host in paths, "%s names %s.txt, which is not a script here" % (name, host)
        own, _ = script_settings(path)
        host_own, _ = script_settings(paths[host])
        bases = PLAY.online_loopback(own["--online-loopback"][-1])
        host_bases = PLAY.online_loopback(host_own["--online-loopback"][-1])
        assert host_bases[0] in bases[1:] and bases[0] in host_bases[1:], \
            "%s and %s do not name each other's base: %s, %s" % (name, host, bases, host_bases)
        waits = [s["time"] for s in presses(steps_of(paths[host]))
                 if expected_screen(s["note"]) == SESSION_LOBBY and s["words"][0] == "b-button"
                 and "has left it" in s["note"]]
        if not waits:
            continue
        leave = guest_leave_time(steps_of(path))
        assert leave is not None, "%s never leaves %s's lobby" % (name, host)
        assert leave + SCREEN_CHANGE_SECONDS <= min(waits), "%s leaves at %s s, %s's B comes at %s s" % (
            name, leave, host, min(waits))
        pairs += 1
    assert pairs >= 4, pairs


def check_team_game(host, second, third):
    """Check that both guests pick the next team before the second copy quits and that the host stays.
    The third player keeps team 1 in the game for at least another 60 s. After that player quits,
    allow 60 s for the results. The finish countdown takes 7 s on the game clock and can take longer on the run's."""
    leave = {}
    for path in (second, third):
        picks = in_game_seconds(path, CHANGE_TEAMS, "a-button", "picks")
        quits = in_game_seconds(path, CHOICE_DIALOG, "a-button", "leaves the game")
        assert len(picks) == 1 and len(quits) == 1, (path, picks, quits)
        leave[path] = (picks[0], quits[0])
    assert max(leave[second][0], leave[third][0]) < leave[second][1], leave
    assert leave[second][1] + 60 <= leave[third][1], leave
    back = in_game_seconds(host, POSTGAME_RESULTS, "b-button")
    assert back and back[0] >= leave[third][1] + 60, (back, leave)
    assert not in_game_seconds(host, CHOICE_DIALOG, "a-button"), "the hosting copy never quits the three-copy team game"


def check_host_quits_with_one_guest(host, guest):
    """Check that the guest allows 60 s for takeover, the finish countdown and the results after the host quits."""
    quit_time = host_quit_time(host)
    back = in_game_seconds(guest, POSTGAME_RESULTS, "b-button")
    assert len(back) == 1 and back[0] >= quit_time + 60, (back, quit_time)


def check_host_quits_with_two_guests(host, second, third):
    """Check that the scripts give the third copy, first to join, the leader's actions after the host quits.
    Both guests close pause at least 5 s before the quit. A copy waiting to play may see the joining screen.
    They wait at least 60 s to press Start again. Only the leader gets End Game.
    The second picks a handicap at least 40 s before the third
    ends the game. The second allows at least 30 s for the finish countdown before pressing B on the results.
    It leaves at least 10 s before the leader returns to an empty lobby."""
    quit_time = host_quit_time(host)
    for path in (second, third):
        starts = starts_after_quit(path, quit_time)
        assert len(starts) == 1 and starts[0] >= quit_time + 60, (path, starts, quit_time)
        closes = in_game_seconds(path, MP_PAUSE, "b-button", "closes")
        assert closes and closes[0] <= quit_time - 5, (path, closes, quit_time)
    _, ends = handicap_and_end_times(second, third)
    guest_leaves_before_leader(second, third, ends, "second")


@check
def link_games_keep_their_order():
    """Check the team game and both host departures on system link.
    Each copy names its partners' bases and counts from its own level start. With three copies, the third
    joins before the second and the host allows at least 60 s after the last join before starting."""
    paths = scripts_by_name()
    groups = [("game-link-three-host", "game-link-three-guest", "game-link-three-third"),
              ("game-link-host-quits", "game-link-guest-takes-over"),
              ("game-link-three-quit-host", "game-link-three-quit-guest", "game-link-three-quit-third")]
    team, pair, takeover = [loopback_group(paths, group) for group in groups]
    for host, second, third in (team, takeover):
        joined, joins = third_joins_first(second, third)
        start = menu_seconds(host, SESSION_LOBBY, "a-button", "start entry")
        assert start and start[-1] >= joined + 60, (host, start, joins)
    check_team_game(*team)
    check_host_quits_with_one_guest(*pair)
    check_host_quits_with_two_guests(*takeover)
