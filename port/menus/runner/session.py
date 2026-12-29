"""The game's network session, its lobby's start and its player slots, read from memory and put into words."""
from runner.memory import read_word, signed, signed_byte

# The session manager (s_session_states, include/network/party_and_match_sessions.h): whether it is there, its state
# (network_session_manager_current_state: 0 none, 1 pre game, 2 start game, 3 in game, 4 post game, 5 joining, 6
# matchmaking, 7 start match, 8 in match, 9 post match) and its session. (tests/readings.py holds the offsets here to
# the source.)
SESSION_MANAGER = "g_session_lifecycle_state"
MANAGER_INITIALIZED, MANAGER_STATE, MANAGER_SESSION = 0x0, 0x4, 0x34
START_STATES = {2: "start game", 3: "in game", 7: "start match", 8: "in match"}
# The session (c_network_game_session, include/network/network_session_records.h): its state, live from 3 to 8, and the
# countdown's flag. When this machine leads a ready lobby, a signed-in session user can press A on the first entry.
# c_session_lobby_screen::handle_lobby_choice calls session_lobby_start_countdown, which asks the host to set
# that flag (network_session_set_countdown). The countdown
# starts at 10 s and can be shortened. Maps may already be copying when it starts.
SESSION_STATE, SESSION_COUNTDOWN, SESSION_LIVE = 0x741c, 0x49a8, range(3, 9)
# the machines in it, and the players (network_session_get_membership)
SESSION_MEMBERS, SESSION_PLAYERS = 0x54, 0x1118
# Track three member indices. This copy owns its local players. The host receives leave requests.
# The leader can end the game, return to the lobby from the statistics screen and boot players.
# After a host quits, one guest can keep the lead while another takes over as host.
SESSION_OWN_MEMBER, SESSION_HOST_MEMBER, SESSION_LEADER_MEMBER = 0x72d8, 0x40, 0x50
# A bit mask marks the s_network_session_player records in use.
# Each record gives the player's machine, local slot and two copies of s_player_properties.
# The first holds the player's request. The second holds the host's decision, which every copy receives.
SESSION_PLAYER_MASK, SESSION_PLAYER_RECORDS = 0x111c, 0x1120
PLAYER_RECORD_SIZE, PLAYER_RECORD_COUNT = 0x13c, 16
PLAYER_RECORD_MEMBER, PLAYER_RECORD_SLOT, PLAYER_RECORD_ASKED, PLAYER_RECORD_SET = 0xc, 0x10, 0x18, 0xa8
PROPERTIES_TEAM, PROPERTIES_HANDICAP = 0x7c, 0x7d       # a char, NONE for no team, and a byte
# The four local player slots, one for each gamepad (s_player_slot_view, player_slots.h): whether a player is
# signed in, its user in the session (NONE for none), its profile index (a profile choice leaves out saved profiles
# whose index a signed-in slot holds, except built-ins: player_slot_profile_in_use) and the gamepad that its sign-in
# names, whose slot a sign-out clears
PLAYER_SLOTS = "g_player_slots"
SLOT_SIZE, SLOT_COUNT = 0xc70, 4
SLOT_FLAGS, SLOT_SIGNED_IN = 0x0, 1 << 4
SLOT_SESSION_USER, SLOT_PROFILE, SLOT_OWNER = 0x4, 0x1f8, 0x208


def read_session(mem, base):
    """Return (manager state, session state, countdown flag, machine count, player count).
    Unavailable fields are None. Return None for the whole reading if the manager cannot be read."""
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
    members = read_word(mem, session + SESSION_MEMBERS)
    players = read_word(mem, session + SESSION_PLAYERS)
    return (state, signed(sstate), flag, members, players)


def read_members(mem, base):
    """Return the machine and player counts and whether this copy hosts and leads the session.
    Return None if there is no live session or the runner cannot read its state or player records."""
    reading = read_session(mem, base) if base is not None else None
    session = read_word(mem, base + MANAGER_SESSION) if reading and reading[1] is not None else None
    who = read_session_players(mem, session) if session and reading[1] in SESSION_LIVE else None
    return who and {"members": reading[3], "players": reading[4], "hosts": who["own"] == who["host"],
                    "leads": who["own"] == who["leader"]}


def read_slots(mem, base):
    """Return a tuple with an entry for each of the four pads, or None when the memory cannot be read.
    The entry of a signed-in slot is (profile index, the controller that its sign-in profile names, session user).
    The entry of any other slot is None."""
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
    """Return one reading of the player slots in words. ROW is the second and then the four entries of read_slots.
    A signed-in pad has its profile index in hex, the controller that its sign-in profile names and its session user.
    Any other pad has '-'. The text calls the index a handle and names the pads that hold the same one."""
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
    """Returns the guard's reason for stopping if the session reading shows a game start, or None otherwise.
    A start means the manager is starting or running a game or match, or a live session has its countdown flag set."""
    if not reading:
        return None
    state, sstate, flag = reading[:3]
    if state in START_STATES:
        return "the session manager went to its %s state (%d)" % (START_STATES[state], state)
    if flag and sstate in SESSION_LIVE:
        return "the lobby's start: the session's countdown flag was set (session state %d)" % sstate
    return None


def guard_words(guard):
    """What the guard saw, in words, for any kind of stop."""
    if guard.get("text"):
        return guard["text"]
    return "%s (0x%x) opened" % (guard["what"], guard["screen"])


def read_session_players(mem, session):
    """Return a dictionary of member indices ('own', 'host', 'leader') and active 'players', or None on a failed read.
    Each player is [record, member, slot, team asked, handicap asked, team set, handicap set].
    The player requests the first pair and the host sets the second. Team -1 means no team."""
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
