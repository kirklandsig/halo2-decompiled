"""The game's network session, its lobby's start and its player slots, read from memory and put into words."""
from runner.memory import read_word, signed, signed_byte

# The session manager (s_session_states, include/party_and_match_sessions.h): whether it is there, its state
# (network_session_manager_current_state: 0 none, 1 pre game, 2 start game, 3 in game, 4 post game, 5 joining, 6
# matchmaking, 7 start match, 8 in match, 9 post match) and its session. (tests/readings.py holds the offsets here to
# the source.)
SESSION_MANAGER = "g_session_lifecycle_state"
MANAGER_INITIALIZED, MANAGER_STATE, MANAGER_SESSION = 0x0, 0x4, 0x34
START_STATES = {2: "start game", 3: "in game", 7: "start match", 8: "in match"}
# The session (c_network_game_session, include/network_session_records.h): its state, live from 3 to 8, and the
# countdown's flag. A on a lobby's first entry (c_session_lobby_screen::handle_lobby_choice) goes through
# session_lobby_start_countdown and sets that flag on the host at once (network_session_set_countdown); the countdown
# runs 10 s or more, and the maps are copied after it, so a run that is stopped then never reaches a level.
SESSION_STATE, SESSION_COUNTDOWN, SESSION_LIVE = 0x741c, 0x49a8, range(3, 9)
# the machines in it, and the players (network_session_get_membership)
SESSION_MEMBERS, SESSION_PLAYERS = 0x54, 0x1118
# Three of its members: this copy, which adds its own players there (network_session_add_local_player); the host, where
# a leaving copy sends its leave; and the leader, who may end the game (network_session_manager_is_leader), takes the
# statistics' B back to its lobby and may boot a player. The leader is not always the host: when a host quits with two
# guests in, the first of them may take the session over and hand the host's part on to the other at once, keeping the
# lead.
SESSION_OWN_MEMBER, SESSION_HOST_MEMBER, SESSION_LEADER_MEMBER = 0x72d8, 0x40, 0x50
# Its player records (s_network_session_player): a bit for each in use, then the records. In one are the member the
# player is on, its slot on that machine, and its properties (s_player_properties) twice: as its own copy asked for them
# (network_session_player_set_properties) and as the host set them (network_session_host_set_player_properties; in a
# custom game with teams the team asked for, held to 0 to 7). Every copy gets the second with the membership.
SESSION_PLAYER_MASK, SESSION_PLAYER_RECORDS = 0x111c, 0x1120
PLAYER_RECORD_SIZE, PLAYER_RECORD_COUNT = 0x13c, 16
PLAYER_RECORD_MEMBER, PLAYER_RECORD_SLOT, PLAYER_RECORD_ASKED, PLAYER_RECORD_SET = 0xc, 0x10, 0x18, 0xa8
PROPERTIES_TEAM, PROPERTIES_HANDICAP = 0x7c, 0x7d       # a char, NONE for no team, and a byte
# The four local player slots, one for each gamepad (s_player_slot_view, include/player_slots.h): whether a player is
# signed in, its user in the session (NONE for none), the handle of its profile's saved file (a profile choice leaves
# out the profiles whose handle a signed-in slot holds: player_slot_profile_in_use) and the gamepad that its sign-in
# names, whose slot a sign-out clears
PLAYER_SLOTS = "g_player_slots"
SLOT_SIZE, SLOT_COUNT = 0xc70, 4
SLOT_FLAGS, SLOT_SIGNED_IN = 0x0, 1 << 4
SLOT_SESSION_USER, SLOT_PROFILE, SLOT_OWNER = 0x4, 0x1f8, 0x208


def read_session(mem, base):
    """The session manager's reading: (manager state, session state, countdown flag, members, players), with None for
    what it does not hold (no manager yet, no session), or None when the memory cannot be read. Members and players are
    the session's membership counts (a member is a machine: a system link host with one guest in its lobby reads 2 and
    2)."""
    initialized = read_word(mem, base + MANAGER_INITIALIZED, 1)
    if initialized is None:
        return None
    if not initialized:
        return (None, None, None, None, None)
    state = read_word(mem, base + MANAGER_STATE)
    session = read_word(mem, base + MANAGER_SESSION)
    if state is None or session is None:
        return None
    if not session:
        return (state, None, None, None, None)
    sstate = read_word(mem, session + SESSION_STATE)
    flag = read_word(mem, session + SESSION_COUNTDOWN, 1)
    if sstate is None or flag is None:
        return (state, None, None, None, None)
    if sstate >= 0x80000000:
        sstate -= 1 << 32
    members = read_word(mem, session + SESSION_MEMBERS)
    players = read_word(mem, session + SESSION_PLAYERS)
    return (state, sstate, flag, members, players)


def read_members(mem, base):
    """Who is in the session: how many machines and players, and whether this copy hosts and leads it; None with no
    session."""
    reading = read_session(mem, base) if base is not None else None
    session = read_word(mem, base + MANAGER_SESSION) if reading and reading[1] is not None else None
    who = read_session_players(mem, session) if session and reading[1] in SESSION_LIVE else None
    return who and {"members": reading[3], "players": reading[4], "hosts": who["own"] == who["host"],
                    "leads": who["own"] == who["leader"]}


def read_slots(mem, base):
    """The player slots' reading: for each of the four pads, when its slot is signed in, (profile handle, its sign-in
    profile object's controller, its session user), else None; None when the memory cannot be read."""
    out = []
    for pad in range(SLOT_COUNT):
        slot = base + pad * SLOT_SIZE
        flags = read_word(mem, slot + SLOT_FLAGS)
        if flags is None:
            return None
        if not flags & SLOT_SIGNED_IN:
            out.append(None)
            continue
        handle = read_word(mem, slot + SLOT_PROFILE)
        owner = read_word(mem, slot + SLOT_OWNER)
        user = read_word(mem, slot + SLOT_SESSION_USER)
        if handle is None or owner is None or user is None:
            return None
        out.append((handle, signed(owner), signed(user)))
    return tuple(out)


def slots_words(row):
    """One reading of the player slots in words: each pad's profile handle (hex) with the controller its sign-in profile
    names and its session user, or '-', and which pads hold one handle."""
    words = []
    for entry in row[1:]:
        words.append("-" if entry is None else "0x%x (controller %d, session user %d)" % tuple(entry))
    text = " ".join(words)
    handles = [entry and entry[0] for entry in row[1:]]
    same = {}
    for pad, h in enumerate(handles, 1):
        if h is not None:
            same.setdefault(h, []).append(pad)
    shared = [pads for pads in same.values() if len(pads) > 1]
    for pads in shared:
        text += " (pads %s hold one handle)" % " and ".join(str(x) for x in pads)
    return "%.1f: %s" % (row[0], text)


def session_start(reading):
    """The guard's words when a session reading shows a game start asked for: the session's countdown flag set while the
    session is live, or the manager past its pre-game state; None otherwise."""
    if not reading:
        return None
    state, sstate, flag = reading[:3]
    if state in START_STATES:
        return "the session manager went to its %s state (%d)" % (START_STATES[state], state)
    if flag and sstate in SESSION_LIVE:
        return "the lobby's start: the session's countdown flag was set (session state %d)" % sstate
    return None


def guard_words(guard):
    """What the guard saw, in words, for a stop of either kind."""
    if guard.get("text"):
        return guard["text"]
    return "%s (0x%x) opened" % (guard["what"], guard["screen"])


def read_session_players(mem, session):
    """The session's player records in use: {'own': this copy's member, 'host': the host's member, 'leader': the
    leader's member, 'players': [[record, member, slot, team asked, handicap asked, team set, handicap set], ...]}, the
    asked values from the block the player's own copy sent and the set ones from the block the host set (a team is NONE,
    -1, for no team); or None when the memory cannot be read."""
    mask = read_word(mem, session + SESSION_PLAYER_MASK)
    own = read_word(mem, session + SESSION_OWN_MEMBER)
    host = read_word(mem, session + SESSION_HOST_MEMBER)
    leader = read_word(mem, session + SESSION_LEADER_MEMBER)
    if mask is None or own is None or host is None or leader is None:
        return None
    players = []
    for i in range(PLAYER_RECORD_COUNT):
        if not mask & (1 << i):
            continue
        record = session + SESSION_PLAYER_RECORDS + i * PLAYER_RECORD_SIZE
        row = [i, signed(read_word(mem, record + PLAYER_RECORD_MEMBER)),
               signed(read_word(mem, record + PLAYER_RECORD_SLOT))]
        for block in (PLAYER_RECORD_ASKED, PLAYER_RECORD_SET):
            row.append(signed_byte(read_word(mem, record + block + PROPERTIES_TEAM, 1)))
            row.append(read_word(mem, record + block + PROPERTIES_HANDICAP, 1))
        if any(v is None for v in row):
            return None
        players.append(row)
    return {"own": signed(own), "host": signed(host), "leader": signed(leader), "players": players}


def session_players_words(got):
    """The session's player records in words: each record in use with its member and slot, the team and the handicap as
    asked and as set (one number when both agree; 'none' for no team), '*' for this copy's own players, 'h' for the
    host's and 'l' for the leader's (none in a reading that has no leader)."""
    def pair(asked, set_, team=False):
        def word(v):
            return "none" if team and v == -1 else str(v)
        return word(asked) if asked == set_ else "%s>%s" % (word(asked), word(set_))
    words = []
    for record, member, slot, t_asked, h_asked, t_set, h_set in got["players"]:
        marks = ("*" if member == got["own"] else "") + ("h" if member == got["host"] else "") + \
            ("l" if member == got.get("leader") else "")
        words.append("%d %d.%d %s/%s%s" % (record, member, slot, pair(t_asked, t_set, True), pair(h_asked, h_set),
                                           " " + marks if marks else ""))
    return " | ".join(words) if words else "none"
