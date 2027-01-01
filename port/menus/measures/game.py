"""Read a running lobby game's rules, clock, scores, players and objects.
Start with read_game for one reading of the game and Level for objects in the map.
weapon_choices and start_choices read the game's source to find which weapons the settings select."""
import re
import struct
from collections import namedtuple

from measures.layout import (
    ENGINE, LOOKS_SIZE, OBJECTS, PLAYERS, PLAYERS_MOST, PLAYER_LOOKS, PLAYER_SIZE, PLAYER_UNIT,
    UNIT_GRENADES, UNIT_LIFE, UNIT_WEAPONS)
from measures.level_things import WEAPON_SLOTS, object_address, weapon_indices
from measures.places import PLACES_MOST, STATES_AT, STATE_SIZE, read_places, read_tag_numbers, rules_address
from measures.variant import VARIANT_AT, VARIANT_SIZE, engine_of, variant_values
from runner.facts import FINISH_FLAG, GAME_OPTIONS, VARIANT_ENGINE
from runner.gamepads import PADS
from runner.memory import read_block, read_word
from runner.screens import POOL_DATA
from runner.source_numbers import source_in_numbers

# the game options' kind of game: 1 a campaign's, 2 a game of a lobby's
STATE_AT, CAMPAIGN, SHARED = 0x8, 1, 2
# their part in a network game: 4 for a copy that is not the host
MODE_AT, GUEST = 0xc, 4
# In s_game_engine_globals, ROUND_STATE is the state now and REQUESTED_ROUND_STATE the one asked for (1 means active).
# ROUND_BEGAN is a tick. CLOCK counts seconds down with a time limit and up without one.
GLOBALS_READ_SIZE, ROUND_STATE, ROUND_NUMBER, ROUND_BEGAN, CLOCK = 0xcb0, 0x6c, 0x6e, 0x70, 0xe0
REQUESTED_ROUND_STATE = 0xc04
SCORES, SCORE_SIZE, TEAM_SCORES, TEAM_SCORE_SIZE, WINS, TEAMS_MOST = 0x308, 0x1c, 0x4c8, 0x12, 0xe, 8
# In a player's record (s_player_datum). LEFT_FLAG marks a player who has left. PLAYER_WAIT has the ticks until the next
# life, PLAYER_OWES the penalty in ticks for the next wait, and PLAYER_DIED the tick of the last death, counted from the
# beginning of the round.
LEFT_FLAG, PLAYER_PAD, PLAYER_LOCAL = 2, 0x24, 0x28
PLAYER_TEAM, PLAYER_HANDICAP = 0xc0, 0xc1
PLAYER_WAIT, PLAYER_OWES, PLAYER_LIVES, PLAYER_DIED = 0x164, 0x168, 0x1ac, 0x1b4
UNIT_PLACE, UNIT_CAMOUFLAGE = 0x30, 0x2b0
# in the rules: how near a player keeps a vehicle from being replaced
NEAR_RULES, NEAR_BY = 0x534, 0x28
# Flags, bombs and balls. The count precedes entries of (object, side or ball number, carrier unit, carrier player).
THINGS, THING_SIZE, THINGS_MOST = 0xc18, 0x10, 8
ROUNDS_AT = 0x22a                                         # a weapon's rounds: those left over, and those loaded
# The game type selects the engine that applies the variant's rules.
CTF, SLAYER, ODDBALL, KING, JUGGERNAUT, TERRITORIES, ASSAULT = 1, 2, 3, 4, 7, 8, 9
# game_engine_is_team_game reads bit 0 of the variant's rule flags (setting 0x5b).
# The menus offer it for three game types. has_teams assumes teams for TEAM_ENGINES and none for LONE_ENGINES.
TEAM_ENGINES, LONE_ENGINES = (CTF, TERRITORIES, ASSAULT), (JUGGERNAUT,)
# Settings 0x32 (flags) and 0x3b (bombs) use the same modes.
ONE_SIDED, NEUTRAL_MODE = 1, 2
NEUTRAL = 8     # the slot for an objective nobody owns
# Carrier setting numbers by game type. Speed multiplies by 0.75, 1 or 1.25.
# A damage_dealt setting of 0 increases the damage dealt.
CarrierSettings = namedtuple("CarrierSettings", "speed camouflage damage_dealt damage_taken")
CARRIERS = {CTF: CarrierSettings(0x37, 0x6b, 0x38, 0x6a),
            ASSAULT: CarrierSettings(0x40, 0x6e, 0x41, 0x6d),
            ODDBALL: CarrierSettings(0x2d, 0x64, 0x2c, 0x66)}
# Game types share the space at +0xfc. King stores the active hill and ticks until it moves.
# Juggernaut uses one bit per player. Territories stores neutralization and capture times in ticks,
# followed by the territory count (setting 0x4a).
OWN_AT, HILL_AT, TERRITORIES_AT = 0xfc, 0x1a0, 0x110
# the active hill's middle and reach (s_hill_polygon), and a player's ticks inside it
# Each player update clears the timer on guests, outside the hill or during the finish countdown.
HILL_MIDDLE, PLAYER_INSIDE = 0x164, 0x1b8
# In s_ctf_assault_state, FLAG_SECONDS counts down to the return of a dropped flag or bomb or to a planted bomb's
# detonation (-1 for an idle timer).
# FLAG_AWAY is the bit in FLAG_STATE that says the item is away from home.
FLAG_SECONDS, FLAG_STATE, FLAG_AWAY = 0x114, 0x170, 1
# more of the same table: a base's two goals (markers of the scenario, -1 for none), each goal's radius and how far it
# reaches down and up; a bomb's charge in ticks (-1: none) and what is known of it: planted, armed
GOALS_AT, GOAL_BOUNDS, BOUNDS_APART, BASES, CHARGE_AT, PLANTED, ARMED = (0x14, 0x26), 0x3c, 0x6c, 9, 0x1a0, 2, 8
# Bonuses for players in the hill (c_hill_game_engine::player_has_bonus).
HILL_HIDES, HILL_HARMS, HILL_RESISTS = 0x65, 0x29, 0x2a
JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS = 0x45, 0x6c         # and a juggernaut (c_juggernaut_engine::player_has_bonus)
WEAPONS_LISTED, WEAPON_PLACE, POWER_PLACE, GRENADE_PLACE = 0x68, 0, 8, 9     # the rules' list; the kinds of place
EXTRAS = 0x7c, 0x84                                      # the rules' grenades, and their camouflage and overshield
# a player's points, wins, kills and deaths in fourteen words, read from the head of the game's record of scores
# (s_statborg), so the points of the round are two words into a row
SCORE_TABLE, SCORE_WORDS = 0x304, 14
WAIT_SLACK, BACK_SLACK, CLOCK_SLACK = 3, 40, 1.5         # ticks, ticks (a frame can span two) and seconds

Carried = namedtuple("Carried", "shield camouflage grenades weapons position")


def read_field(raw, form, at):
    """Read one value of struct format FORM at byte offset AT in RAW."""
    return struct.unpack_from(form, raw, at)[0]


def read_flag_state(raw, table, side):
    """Read the state bits and signed countdown in seconds for SIDE's flag or bomb."""
    state = raw[table + FLAG_STATE + side]
    seconds = read_field(raw, "<h", table + FLAG_SECONDS + 2 * side)
    return state, seconds


def read_players(mem, address):
    """Read the active player records, keyed by player number, or None on a failed read.
    "pad" is the controller and "local" the user on this copy. Both are -1 for a remote player.
    Controllers can sign in out of order. Each keeps its player even between lives, when "unit" is -1."""
    pool = read_word(mem, address(PLAYERS))
    data = read_word(mem, pool and pool + POOL_DATA)
    players = read_block(mem, data, PLAYERS_MOST * PLAYER_SIZE)
    if players is None:
        return None
    out = {}
    for i in range(PLAYERS_MOST):
        at = i * PLAYER_SIZE
        salt, flags = struct.unpack_from("<hH", players, at)
        if not salt or flags & LEFT_FLAG:
            continue
        out[i] = {
            "pad": read_field(players, "<i", at + PLAYER_PAD), "local": read_field(players, "<h", at + PLAYER_LOCAL),
            "unit": read_field(players, "<i", at + PLAYER_UNIT),
            "team": read_field(players, "<b", at + PLAYER_TEAM), "handicap": players[at + PLAYER_HANDICAP],
            "wait": read_field(players, "<i", at + PLAYER_WAIT),
            "owes": read_field(players, "<i", at + PLAYER_OWES),
            "lives": read_field(players, "<h", at + PLAYER_LIVES),
            "died": read_field(players, "<i", at + PLAYER_DIED),
            "inside": read_field(players, "<h", at + PLAYER_INSIDE),
            "looks": players[at + PLAYER_LOOKS:at + PLAYER_LOOKS + LOOKS_SIZE]}
    return out


def player_for_pad(players, pad):
    """Find the local player assigned to controller PAD in one reading, or None."""
    if not players or not 0 <= pad < PADS:
        return None
    return next((i for i, p in players.items() if p["pad"] == pad and 0 <= p["local"] < PADS), None)


def read_game(mem, address):
    """Read a lobby's game once. Return None without a lobby game or if the engine, players or variant cannot be read.
    In the returned dictionary, "guest" and "finish" default to False if their individual reads fail.
    "variant" has the variant's bytes. "guest" is true on a copy that is not the host. "finish" is the finish flag.
    "state" is the round's state, and "going" the state to go by: 1 while the round is played. "round" is its number
    from 0, "began" its first tick, "clock" its clock in seconds.
    "players" adds each player's score, wins and row of scores ("table") to the fields from read_players.
    "wait", "owes" and "died" are PLAYER_WAIT, PLAYER_OWES and PLAYER_DIED.
    In King of the Hill, "inside" is the player's timer in ticks.
    "teams" maps a team to [score, rounds won]. "flags" has (away from home, seconds) for the eight team slots.
    "hill" is (the hill that is on, the ticks until it moves), and "middle" (x, y, z, how far it reaches).
    "juggernauts" has a bit for each player. "territories" has the two times in ticks and the count.
    "objectives" lists (object, side or ball number, the player who carries it or -1).
    "stands" has the object at each of the map's places."""
    options = read_word(mem, address(GAME_OPTIONS))
    if not options or read_word(mem, options + STATE_AT) != SHARED:
        return None
    raw = read_block(mem, read_word(mem, address(ENGINE)), GLOBALS_READ_SIZE)
    players = read_players(mem, address)
    variant = read_block(mem, options + VARIANT_AT, VARIANT_SIZE)
    if raw is None or players is None or variant is None:
        return None
    # Only the host keeps the tick of a death. A guest goes by the round's state and ignores REQUESTED_ROUND_STATE
    # when checking for active play (game_engine_update_round_clock).
    guest = (read_block(mem, options + MODE_AT, 1) or b"\0")[0] == GUEST
    state = read_field(raw, "<h", ROUND_STATE)
    out = {"variant": variant, "state": state, "guest": guest, "round": read_field(raw, "<H", ROUND_NUMBER),
           "began": read_field(raw, "<i", ROUND_BEGAN), "clock": read_field(raw, "<h", CLOCK),
           "going": state if guest else read_field(raw, "<i", REQUESTED_ROUND_STATE),
           "finish": bool((read_block(mem, options + FINISH_FLAG, 1) or b"\0")[0]), "players": players, "teams": {}}
    for i, player in players.items():
        player["score"] = read_field(raw, "<h", SCORES + i * SCORE_SIZE)
        player["wins"] = read_field(raw, "<h", SCORES + i * SCORE_SIZE + WINS)
        player["table"] = struct.unpack_from("<%dh" % SCORE_WORDS, raw, SCORE_TABLE + i * SCORE_SIZE)
    out["hill"] = struct.unpack_from("<2i", raw, OWN_AT + HILL_AT)
    out["middle"] = struct.unpack_from("<4f", raw, OWN_AT + HILL_MIDDLE)
    out["flags"] = []
    for side in range(TEAMS_MOST):
        bits, seconds = read_flag_state(raw, OWN_AT, side)
        out["flags"].append((bool(bits & FLAG_AWAY), seconds))
    out["juggernauts"] = read_field(raw, "<H", OWN_AT)
    out["territories"] = struct.unpack_from("<3H", raw, OWN_AT + TERRITORIES_AT)
    count = min(read_field(raw, "<I", THINGS), THINGS_MOST)
    things = [struct.unpack_from("<ih2xii", raw, THINGS + 4 + i * THING_SIZE) for i in range(count)]
    out["objectives"] = [(thing, side, -1 if who == -1 else who & 0xffff)
                         for thing, side, _, who in things if thing != -1]
    out["stands"] = [read_field(raw, "<i", STATES_AT + i * STATE_SIZE) for i in range(PLACES_MOST)]
    for t in range(TEAMS_MOST):
        out["teams"][t] = [read_field(raw, "<h", TEAM_SCORES + t * TEAM_SCORE_SIZE + at) for at in (0, WINS)]
    return out


def has_teams(variant, engine):
    """Whether ENGINE uses teams with the settings returned by variant_values."""
    return engine in TEAM_ENGINES or engine not in LONE_ENGINES and bool(variant.get(0x5b))


def limit_of(values):
    """The variant's score to win (0: none): each type has a setting of its own for it, 0x1 to 0x9."""
    return next((values[i] for i in range(1, 10) if i in values), 0)


def weapon_choices():
    """game_engine_apply_weapon_set's switch, from the source: {value of setting 0x53: {the listed weapon a map names:
    the one that is placed} or one number for all of them}; -1 is nothing. (Value 19 draws one of 2 to 18 by lot.)"""
    text = source_in_numbers("game_engine_shared_rules.cpp")
    text = text[text.index("\nlong game_engine_apply_weapon_set("):]
    text = text[:text.index("\n}")]
    out = {}
    for value, body in re.findall(r"\n\t\tcase (\d+):\n(.*?)\n\t\t\tbreak;", text, re.S):
        if "switch" not in body:
            out[int(value)] = int(re.search(r"index = (-?\d+);", body).group(1))
            continue
        out[int(value)] = {}
        for names, to in re.findall(r"((?:case \d+:\s*)+)index = (-?\d+);", body):
            out[int(value)].update((int(n), int(to)) for n in re.findall(r"\d+", names))
    return out


def start_choices():
    """Map fixed choices for settings 0x59 and 0x5e to weapon list indices from multiplayer_weapon_from_setting.
    The other choices keep the map's weapon (0), give none (1) or draw one by lot (2)."""
    text = source_in_numbers("multiplayer_starting_weapons.cpp")
    return dict((int(value), int(listed))
                for value, listed in re.findall(r"case (\d+):\s*result = runtime->[\w>-]+\[(\d+)\]", text))


def placed(choices, value, named):
    """The listed weapon that replaces NAMED, or -1 for none. Resolve random setting 0x53 before passing VALUE."""
    way = choices.get(value)
    if way is None:
        return named
    return way if isinstance(way, int) else way.get(named, named)


class Level:
    """What stands in the level, through a Probe's memory."""

    def __init__(self, probe):
        self.probe, self.mem, self.at = probe, probe.mem, probe.at
        self.rules = rules_address(probe)
        pool = read_word(self.mem, self.at(OBJECTS))
        self.objects = read_word(self.mem, pool and pool + POOL_DATA)

    def listed(self):
        """The rules' list of weapons, a tag's number each."""
        count, at = (read_word(self.mem, self.rules + WEAPONS_LISTED + n) for n in (0, 4)) if self.rules else (0, 0)
        return read_tag_numbers(self.mem, at, count) if count and count < 64 else []

    def extras(self):
        """The rules' two grenades, and their camouflage and overshield, a tag's number each."""
        if not self.rules:
            return [[], []]
        return [read_tag_numbers(self.mem, read_word(self.mem, self.rules + at), 2) for at in EXTRAS]

    def object(self, index):
        """Where the object of this number is in memory, or None."""
        return object_address(self.mem, self.objects, index)

    def places(self, kinds):
        return read_places(self.probe, kinds)

    def harmed(self, unit):
        """Whether the unit's body vitality is below 0.99. Returns False if the unit cannot be read."""
        raw = read_block(self.mem, self.object(unit), UNIT_LIFE + 8)
        return raw is not None and read_field(raw, "<f", UNIT_LIFE) < 0.99

    def position_of(self, index):
        """Where an object that nothing carries is, or None."""
        raw = read_block(self.mem, self.object(index), UNIT_PLACE + 12)
        return struct.unpack_from("<3f", raw, UNIT_PLACE) if raw else None

    def weapon_addresses(self, raw):
        """Look up the weapons in the unit's four slots, skipping empty slots."""
        return [self.object(w) for w in weapon_indices(raw)]

    def rounds(self, unit):
        """Return (reserve rounds, loaded rounds) summed over the first magazine of each weapon the unit carries."""
        raw = read_block(self.mem, self.object(unit), UNIT_WEAPONS + WEAPON_SLOTS.size)
        weapons = self.weapon_addresses(raw)
        each = [struct.unpack("<2h", read_block(self.mem, w and w + ROUNDS_AT, 4) or bytes(4)) for w in weapons]
        return tuple(sum(e[i] for e in each) for i in (0, 1))

    def carried(self, unit):
        """(shield, camouflage, grenades, the weapons' tags, the place) of a player's unit, or None."""
        at = self.object(unit)
        raw = read_block(self.mem, at, UNIT_CAMOUFLAGE + 4)
        if raw is None:
            return None
        weapons = self.weapon_addresses(raw)
        return Carried(shield=read_field(raw, "<f", UNIT_LIFE + 4),
                       camouflage=read_field(raw, "<f", UNIT_CAMOUFLAGE),
                       grenades=list(raw[UNIT_GRENADES:UNIT_GRENADES + 2]),
                       weapons=[(read_word(self.mem, w) or 0) & 0xffff for w in weapons if w],
                       position=struct.unpack_from("<3f", raw, UNIT_PLACE))


def check_camouflage(body, hides):
    """Return the camouflage as text and whether it matches the expected visibility, or ("no player", False)."""
    if body is None:
        return "no player", False
    amount = body.camouflage
    return "%.2f" % amount, amount > 0.5 if hides else amount < 0.05


def read_game_and_player(probe, pad=None):
    """Read the game and find the player on the given controller in that same reading."""
    got = read_game(probe.mem, probe.at)
    return got, player_for_pad(got and got["players"], probe.pad if pad is None else pad)


def player_at(probe, pad=None):
    """Return the player number for this step's controller or PAD, or None."""
    return read_game_and_player(probe, pad)[1]


def carries_something(got, player):
    """Whether a player of the game GOT has its flag, bomb or ball."""
    return any(who == player for _, _, who in got["objectives"])


def in_hill(got, player):
    """Whether a player of the game GOT has a positive hill timer.
    The game clears the timer on each player update on guests and during the finish countdown."""
    engine = engine_of(got["variant"])
    return engine == KING and got["players"][player]["inside"] > 0


def trait_of(got, player):
    """Return the setting numbers for damage dealt and damage resistance, in that order.
    Use the juggernaut settings for a juggernaut and the hill settings for a player in the hill.
    Return (None, None) if neither applies."""
    engine = engine_of(got["variant"])
    if engine == JUGGERNAUT and got["juggernauts"] >> player & 1:
        return JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS
    return (HILL_HARMS, HILL_RESISTS) if in_hill(got, player) else (None, None)


def slot_state(probe, side):
    """What the type's own table (s_ctf_assault_state) knows of SIDE's flag or bomb: (its state's bits, the seconds until it
    goes home or off, its charge in ticks)."""
    engine = read_word(probe.mem, probe.at(ENGINE))
    raw = read_block(probe.mem, engine and engine + OWN_AT, CHARGE_AT + 2 * BASES)
    if raw is None or not 0 <= side < BASES:
        return 0, -1, -1
    state, seconds = read_flag_state(raw, 0, side)
    charge = read_field(raw, "<h", CHARGE_AT + 2 * side)
    return state, seconds, charge


def held_by(got, player):
    """(the flag, bomb or ball a player has, its side or ball number), or (-1, -1)."""
    return next(((t, s) for t, s, who in got["objectives"] if who == player), (-1, -1))


def unit_of(probe, player):
    """The unit a player has now, or -1."""
    got = read_game(probe.mem, probe.at)
    return got["players"][player]["unit"] if got and player in got["players"] else -1


def values_of_game(game):
    """(the value of each setting of a GAME's variant, by its number, the game's type)."""
    raw = bytes(VARIANT_ENGINE) + bytes.fromhex(game["bytes"])
    return variant_values(raw), engine_of(raw)


def settings_of(got):
    """Return the settings by number and the game type from a reading GOT made by read_game."""
    return variant_values(got["variant"]), engine_of(got["variant"])
