"""A lobby's game while it runs: its clock, scores, players and things, and the level around them."""
import os
import re
import struct

from measures.layout import (
    ENGINE, HEADER_SIZE, MAP_GLOBALS, OBJECTS, PLAYERS, PLAYERS_MOST, PLAYER_SIZE, PLAYER_UNIT, RULES_DATA,
    RULES_TAG, UNIT_GRENADES, UNIT_LIFE, UNIT_WEAPONS)
from measures.places import PLACES_MOST, STATES_AT, STATE_SIZE, read_places
from measures.variant import VARIANT_AT, VARIANT_SIZE, variant_values
from runner.facts import FINISH_FLAG, GAME_OPTIONS, VARIANT_ENGINE
from runner.memory import read_block, read_word
from runner.screens import POOL_DATA
from runner.source_numbers import source_in_numbers

# the game options' kind of game: 1 a campaign's, 2 a game of a lobby's
STATE_AT, CAMPAIGN, SHARED = 0x8, 1, 2
# their part in a network game: 4 for a copy that is not the host
MODE_AT, GUEST = 0xc, 4
# the engine's globals (s_game_engine_globals): the round's state and number, the tick it began at, its clock in seconds
# (what is left with a limit, what has gone by without one), each player's score and each team's, and the game's state
# (1: a round goes on)
GLOBALS_SIZE, ROUND_STATE, ROUND_NUMBER, ROUND_BEGAN, CLOCK, GOING = 0xcb0, 0x6c, 0x6e, 0x70, 0xe0, 0xc04
SCORES, SCORE_SIZE, TEAM_SCORES, TEAM_SCORE_SIZE, WINS, TEAMS_MOST = 0x308, 0x1c, 0x4c8, 0x12, 0xe, 8
LEFT_FLAG, PLAYER_LOCAL, PLAYER_TEAM, PLAYER_HANDICAP = 2, 0x28, 0xc0, 0xc1
PLAYER_WAIT, PLAYER_OWES, PLAYER_LIVES, PLAYER_DIED = 0x164, 0x168, 0x1ac, 0x1b4
UNIT_PLACE, UNIT_CAMOUFLAGE = 0x30, 0x2b0
# in the rules: how near a player keeps a vehicle from being replaced
NEAR_RULES, NEAR_BY = 0x534, 0x28
# a game's balls and flags: their count; an object, a side and a carrier each
THINGS, THING_SIZE, THINGS_MOST = 0xc18, 0x10, 9
ROUNDS_AT = 0x22a                                         # a weapon's rounds: those left over, and those loaded
# game_engine_is_team_game: teams are the variant's bit 0x5b, whatever the type; the menus offer it for three of the
# seven, three always have it set, and the juggernaut's never has
TEAM_ENGINES, LONE_ENGINES = (1, 8, 9), (7,)
# the last: the side of a thing nobody owns
CTF, SLAYER, ODDBALL, KING, JUGGERNAUT, TERRITORIES, ASSAULT, NEUTRAL = 1, 2, 3, 4, 7, 8, 9, 8
# who carries a flag, a bomb or a ball: the settings of its speed (get_player_speed_multiplier returns 0.75, 1 or 1.25),
# of its camouflage, of the harm it does (more at 0) and of the harm it takes (player_has_bonus, called by
# game_engine_damage_scale_between_players and game_engine_update_player_camouflage)
CARRIERS = {CTF: (0x37, 0x6b, 0x38, 0x6a), ASSAULT: (0x40, 0x6e, 0x41, 0x6d), ODDBALL: (0x2d, 0x64, 0x2c, 0x66)}
# a type's own part of the engine's globals begins at +0xfc: the hill that is on and the ticks until the next one; the
# juggernauts, a bit a player; the territories' two waits in ticks and what 0x4a gives
# (c_territories_game_engine::initialize_for_map)
OWN_AT, HILL_AT, TERRITORIES_AT = 0xfc, 0x1a0, 0x110
# the hill that is on (s_hill_polygon): its middle and how far it reaches; and a player's ticks inside it (0: outside)
HILL_MIDDLE, PLAYER_INSIDE = 0x164, 0x1b8
# a side's flag (s_slot_table): the seconds until it goes home by itself (-1: it does not lie about), and whether it is
# away
FLAG_SECONDS, FLAG_STATE, FLAG_AWAY = 0x114, 0x170, 1
# more of the same table: a base's two goals (markers of the scenario, -1 for none), each goal's radius and how far it
# reaches down and up; a bomb's charge in ticks (-1: none) and what is known of it: planted, armed; and the side each
# base belongs to
GOALS_AT, GOAL_BOUNDS, BOUNDS_APART, BASES, CHARGE_AT, PLANTED, ARMED = (0x14, 0x26), 0x3c, 0x6c, 9, 0x1a0, 2, 8
# what who stands in the hill has (c_hill_game_engine::player_has_bonus): camouflage, more harm done and less taken
HILL_HIDES, HILL_HARMS, HILL_RESISTS = 0x65, 0x29, 0x2a
JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS = 0x45, 0x6c         # and a juggernaut (c_juggernaut_engine::player_has_bonus)
WEAPONS_LISTED, WEAPON_PLACE, POWER_PLACE, GRENADE_PLACE = 0x68, 0, 8, 9     # the rules' list; the kinds of place
EXTRAS = 0x7c, 0x84                                      # the rules' grenades, and their camouflage and overshield
# a player's count of points, wins and lives: rows of fourteen words, read from the head of the game's record of scores
# (s_statborg), so the points of the round are two words into a row
SCORE_TABLE, SCORE_WORDS = 0x304, 14
WAIT_SLACK, BACK_SLACK, CLOCK_SLACK = 3, 40, 1.5         # ticks, ticks (a slow frame is many of them) and seconds


def read_game(mem, address):
    """One look at a lobby's game, or None: its variant, clock, scores and players."""
    options = read_word(mem, address(GAME_OPTIONS))
    if not options or read_word(mem, options + STATE_AT) != SHARED:
        return None
    engine, pool = read_word(mem, address(ENGINE)), read_word(mem, address(PLAYERS))
    raw, data = read_block(mem, engine, GLOBALS_SIZE), read_word(mem, pool and pool + POOL_DATA)
    players = read_block(mem, data, PLAYERS_MOST * PLAYER_SIZE)
    variant = read_block(mem, options + VARIANT_AT, VARIANT_SIZE)
    if raw is None or players is None or variant is None:
        return None
    # (only the host keeps GOING and the tick of a death: a guest goes by the round's state,
    # game_engine_update_round_clock)
    guest = (read_block(mem, options + MODE_AT, 1) or b"\0")[0] == GUEST
    state = struct.unpack_from("<h", raw, ROUND_STATE)[0]
    out = {"variant": variant, "state": state, "guest": guest, "round": struct.unpack_from("<H", raw, ROUND_NUMBER)[0],
           "began": struct.unpack_from("<i", raw, ROUND_BEGAN)[0], "clock": struct.unpack_from("<h", raw, CLOCK)[0],
           "going": state if guest else struct.unpack_from("<i", raw, GOING)[0],
           "finish": bool((read_block(mem, options + FINISH_FLAG, 1) or b"\0")[0]), "players": {}, "teams": {}}
    for i in range(PLAYERS_MOST):
        at = i * PLAYER_SIZE
        salt, flags = struct.unpack_from("<hH", players, at)
        if not salt or flags & LEFT_FLAG:
            continue
        out["players"][i] = {
            "local": struct.unpack_from("<h", players, at + PLAYER_LOCAL)[0],
            "unit": struct.unpack_from("<i", players, at + PLAYER_UNIT)[0],
            "team": struct.unpack_from("<b", players, at + PLAYER_TEAM)[0], "handicap": players[at + PLAYER_HANDICAP],
            "wait": struct.unpack_from("<i", players, at + PLAYER_WAIT)[0],
            "owes": struct.unpack_from("<i", players, at + PLAYER_OWES)[0],
            "lives": struct.unpack_from("<h", players, at + PLAYER_LIVES)[0],
            "died": struct.unpack_from("<i", players, at + PLAYER_DIED)[0],
            "inside": struct.unpack_from("<h", players, at + PLAYER_INSIDE)[0],
            "score": struct.unpack_from("<h", raw, SCORES + i * SCORE_SIZE)[0],
            "wins": struct.unpack_from("<h", raw, SCORES + i * SCORE_SIZE + WINS)[0],
            "table": struct.unpack_from("<%dh" % SCORE_WORDS, raw, SCORE_TABLE + i * SCORE_SIZE)}
    out["hill"] = struct.unpack_from("<2i", raw, OWN_AT + HILL_AT)
    out["middle"] = struct.unpack_from("<4f", raw, OWN_AT + HILL_MIDDLE)
    out["flags"] = [(bool(raw[OWN_AT + FLAG_STATE + t] & FLAG_AWAY),
                     struct.unpack_from("<h", raw, OWN_AT + FLAG_SECONDS + 2 * t)[0])
                    for t in range(TEAMS_MOST)]
    out["juggernauts"] = struct.unpack_from("<H", raw, OWN_AT)[0]
    out["territories"] = struct.unpack_from("<3H", raw, OWN_AT + TERRITORIES_AT)
    count = min(struct.unpack_from("<I", raw, THINGS)[0], THINGS_MOST)
    things = [struct.unpack_from("<ih2xii", raw, THINGS + 4 + i * THING_SIZE) for i in range(count)]
    out["things"] = [side for thing, side, _, _ in things if thing != -1]
    out["loose"] = [(thing, side, -1 if who == -1 else who & 0xffff) for thing, side, _, who in things if thing != -1]
    out["stands"] = [struct.unpack_from("<i", raw, STATES_AT + i * STATE_SIZE)[0] for i in range(PLACES_MOST)]
    for t in range(TEAMS_MOST):
        out["teams"][t] = [struct.unpack_from("<h", raw, TEAM_SCORES + t * TEAM_SCORE_SIZE + at)[0] for at in (0, WINS)]
    return out


def has_teams(variant, engine):
    """Whether a game of ENGINE with these settings (settings.variant_values) has teams."""
    return engine in TEAM_ENGINES or engine not in LONE_ENGINES and bool(variant.get(0x5b))


def limit_of(values):
    """The variant's score to win (0: none): each type has a setting of its own for it, 0x1 to 0x9."""
    return next((values[i] for i in range(1, 10) if i in values), 0)


def weapon_choices(root):
    """game_engine_apply_weapon_set's switch, from the source: {value of setting 0x53: {the listed weapon a map names:
    the one that is placed} or one number for all of them}; -1 is nothing. (Value 19 draws one of 2 to 18 by lot.)"""
    text = source_in_numbers(os.path.join(root, "src", "game_engine_shared_rules.cpp"))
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


def start_choices(root):
    """multiplayer_weapon_from_setting's switch, from the source: {value of settings 0x59 and 0x5e: the listed weapon a
    life begins with}. (0 is the type's own, 1 none, 2 one drawn by lot.)"""
    text = source_in_numbers(os.path.join(root, "src", "multiplayer_starting_weapons.cpp"))
    return dict((int(value), int(listed))
                for value, listed in re.findall(r"case (\d+):\s*result = runtime->[\w>-]+\[(\d+)\]", text))


def placed(choices, value, named):
    """The listed weapon that stands where the map names NAMED, with setting 0x53 at VALUE."""
    way = choices.get(value)
    return named if way is None else way if isinstance(way, int) else way.get(named, named)


class Level:
    """What stands in the level, through a Probe's memory."""

    def __init__(self, probe):
        self.probe, self.mem, self.at = probe, probe.mem, probe.at
        world = read_word(self.mem, self.at(MAP_GLOBALS))
        rules = probe.tag(read_word(self.mem, world + RULES_TAG)) if world else None
        self.rules = read_word(self.mem, rules and rules + RULES_DATA)
        pool = read_word(self.mem, self.at(OBJECTS))
        self.objects = read_word(self.mem, pool and pool + POOL_DATA)

    def listed(self):
        """The rules' list of weapons, a tag's number each."""
        count, at = (read_word(self.mem, self.rules + WEAPONS_LISTED + n) for n in (0, 4)) if self.rules else (0, 0)
        raw = read_block(self.mem, at, count * 8) if count and count < 64 else b""
        return [struct.unpack_from("<i", raw or b"", i * 8 + 4)[0] & 0xffff for i in range(len(raw or b"") // 8)]

    def extras(self):
        """The rules' two grenades, and their camouflage and overshield, a tag's number each."""
        return [[struct.unpack_from("<i", raw, i * 8 + 4)[0] & 0xffff for i in (0, 1)] if raw else [] for raw in (
            read_block(self.mem, read_word(self.mem, self.rules + at) if self.rules else 0, 16) for at in EXTRAS)]

    def object(self, index):
        """Where the object of this number is in memory, or None."""
        return read_word(self.mem, self.objects + (index & 0xffff) * HEADER_SIZE + 8) if index != -1 else None

    def places(self, kinds):
        return read_places(self.probe, kinds)

    def harmed(self, unit):
        """Whether a unit's life or shield (each 1 when whole, and more with overshields) is below what it was."""
        raw = read_block(self.mem, self.object(unit), UNIT_LIFE + 8)
        return raw is not None and struct.unpack_from("<f", raw, UNIT_LIFE)[0] < 0.99

    def place(self, index):
        """Where an object that nothing carries is, or None."""
        raw = read_block(self.mem, self.object(index), UNIT_PLACE + 12)
        return struct.unpack_from("<3f", raw, UNIT_PLACE) if raw else None

    def rounds(self, unit):
        """The rounds of the weapons a unit carries: [those left over, those loaded]."""
        raw = read_block(self.mem, self.object(unit), UNIT_WEAPONS + 16) or bytes(UNIT_WEAPONS) + b"\xff" * 16
        weapons = [self.object(w) for w in struct.unpack_from("<4i", raw, UNIT_WEAPONS) if w != -1]
        each = [struct.unpack("<2h", read_block(self.mem, w and w + ROUNDS_AT, 4) or bytes(4)) for w in weapons]
        return tuple(sum(e[i] for e in each) for i in (0, 1))

    def carried(self, unit):
        """(shield, camouflage, grenades, the weapons' tags, the place) of a player's unit, or None."""
        at = self.object(unit)
        raw = read_block(self.mem, at, UNIT_CAMOUFLAGE + 4)
        if raw is None:
            return None
        weapons = [self.object(w) for w in struct.unpack_from("<4i", raw, UNIT_WEAPONS) if w != -1]
        return (struct.unpack_from("<f", raw, UNIT_LIFE + 4)[0], struct.unpack_from("<f", raw, UNIT_CAMOUFLAGE)[0],
                list(raw[UNIT_GRENADES:UNIT_GRENADES + 2]),
                [(read_word(self.mem, w) or 0) & 0xffff for w in weapons if w],
                struct.unpack_from("<3f", raw, UNIT_PLACE))


def player_at(probe, pad=None):
    """The number of the player at a gamepad of this screen, or None."""
    got = read_game(probe.mem, probe.at)
    pad = probe.pad if pad is None else pad
    return next((i for i, p in (got or {"players": {}})["players"].items() if p["local"] == pad), None)


def carries_something(got, player):
    """Whether a player of the game GOT has its flag, bomb or ball."""
    return any(who == player for _, _, who in got["loose"])


def in_hill(got, player):
    """Whether a player of the game GOT stands in its hill (the type counts its ticks there)."""
    engine, = struct.unpack_from("<i", got["variant"], VARIANT_ENGINE)
    return engine == KING and got["players"][player]["inside"] > 0


def trait_of(got, player):
    """The settings by which a player does more harm and takes less just now: who stands in the hill's, a juggernaut's,
    or none."""
    engine, = struct.unpack_from("<i", got["variant"], VARIANT_ENGINE)
    if engine == JUGGERNAUT and got["juggernauts"] >> player & 1:
        return JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS
    return (HILL_HARMS, HILL_RESISTS) if in_hill(got, player) else (None, None)


def slot_state(probe, side):
    """What the type's own table (s_slot_table) knows of SIDE's flag or bomb: (its state's bits, the seconds until it
    goes home or off, its charge in ticks)."""
    engine = read_word(probe.mem, probe.at(ENGINE))
    raw = read_block(probe.mem, engine and engine + OWN_AT, CHARGE_AT + 2 * BASES)
    if raw is None or not 0 <= side < BASES:
        return 0, -1, -1
    return raw[FLAG_STATE + side], struct.unpack_from("<h", raw, FLAG_SECONDS + 2 * side)[0], struct.unpack_from(
        "<h", raw, CHARGE_AT + 2 * side)[0]


def held_by(got, player):
    """(the flag or bomb a player has, its side), or (-1, -1)."""
    return next(((t, s) for t, s, who in got["loose"] if who == player), (-1, -1))


def unit_of(probe, player):
    """The unit a player has now, or -1."""
    got = read_game(probe.mem, probe.at)
    return got["players"][player]["unit"] if got and player in got["players"] else -1


def values_of_game(game):
    """(the value of each setting of a GAME's variant, by its number, the game's type)."""
    raw = bytes(VARIANT_ENGINE) + bytes.fromhex(game["bytes"])
    return variant_values(raw), struct.unpack_from("<i", raw, VARIANT_ENGINE)[0]


def settings_of(got):
    """The same of a look GOT at a running game (read_game)."""
    return variant_values(got["variant"]), struct.unpack_from("<i", got["variant"], VARIANT_ENGINE)[0]
