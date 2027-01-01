"""{game holds NAME}: whether a running game shows what its variant sets, in one look at its level.
Start with judge_level. docs/measuring.md names the settings by their numbers ("How a game ends")."""
from measures.fights import juggernauts_of
from measures.game import (
    ASSAULT, CLOCK_SLACK, CTF, GRENADE_PLACE, JUGGERNAUT, KING, NEUTRAL, NEUTRAL_MODE, ODDBALL,
    ONE_SIDED, POWER_PLACE, TEAMS_MOST, TERRITORIES, WEAPON_PLACE, Level, has_teams, placed, read_game,
    settings_of, start_choices)
from measures.layout import TICKS
from measures.places import COUNTDOWN_TOLERANCE_SECONDS, respawn_seconds
from runner.memory import read_block

TRIPLE_SHIELDS = 2
SHIELDS = {0: 1.0, 1: 0.0, TRIPLE_SHIELDS: 3.0}         # game_engine_get_maximum_shield, by setting 0x13
HANDICAPS = {0: 1.0, 1: 0.75, 2: 0.5, 3: 0.25}           # the same, by the player's handicap
SHIELD_TOLERANCE, MIN_CHARGING_SHIELD = 0.02, 0.9
FULL_JUGGERNAUT_SHIELD, MIN_CAMOUFLAGE = 2.99, 0.5
RESET_WAIT = 1  # Seconds left at a place that has never counted down since game_engine_restart_map_items.
NO_TAG = 0xffff                                         # Empty entry in the list of weapon tags.
STARTING_WEAPON_SLOTS = (0x59, 0x5e)  # Settings for the primary and secondary weapons.
EMPTY_WEAPON_SLOT = 1
# The random value of setting 0x53 draws one weapon set for the whole map.
RANDOM_WEAPON_SET = 19
WEAPON_SETS = range(2, RANDOM_WEAPON_SET)
# Each local user's HUD record says whether the player has a motion sensor.
HUDS, HUD_SIZE, HUD_SENSOR = "g_new_hud_drawn_statuses", 0x270, 0x3f


class LevelLook:
    """One look GOT at a running game, for the verdicts of {game holds NAME}.
    self.alive maps players with readable units to the tuple from Level.carried
    (shield, camouflage, grenades, the weapons' tags, the place)."""

    def __init__(self, probe, got):
        self.probe, self.got, self.level, self.players = probe, got, Level(probe), got["players"]
        self.values, self.engine = settings_of(got)
        units = {i: self.level.carried(player["unit"]) for i, player in self.players.items() if player["unit"] != -1}
        self.alive = {i: unit for i, unit in sorted(units.items()) if unit}
        self.juggernauts = sorted(i for i in juggernauts_of(got) if i in self.alive)

    def setting(self, i, juggernauts, others):
        """A setting's value for player I: a juggernaut has some of its own."""
        return self.values[juggernauts if i in self.juggernauts else others]


def judge_level(probe, got, choices):
    """Check one reading GOT of the running game against its variant for {game holds NAME}.
    Return a list of (subject, expected result, observed result, passed). A true last field means the check passes.
    CHOICES gives the weapons each value of setting 0x53 puts on the map (weapon_choices)."""
    look = LevelLook(probe, got)
    return (judge_players(look) + judge_type(look) + judge_bodies(look) + judge_hands(look) +
            judge_weapons(look, choices) + judge_equipment(look))


def judge_players(look):
    """The sides, the lives left and the round's clock."""
    values, got = look.values, look.got
    teams, shown = has_teams(values, look.engine), [player["team"] for _, player in sorted(look.players.items())]
    lives = [player["lives"] for player in look.players.values()]
    gone = (look.probe.tick - got["began"]) / TICKS
    wants = values[0xa] - gone if values[0xa] else gone
    return [("teams", "on" if teams else "off", "players on teams %s" % " ".join(map(str, shown)),
             all(0 <= t < TEAMS_MOST for t in shown) if teams else len(set(shown)) == len(shown) or set(shown) == {-1}),
            ("lives", "setting 0x10 at %d" % values[0x10], " ".join(map(str, lives)),
             all(0 <= n <= values[0x10] for n in lives) if values[0x10] else set(lives) <= {-1}),
            ("the clock", "setting 0xa at %d s: %s" % (values[0xa], "counts down" if values[0xa] else "counts up"),
             "%d s after %.1f s" % (got["clock"], gone), abs(got["clock"] - wants) <= CLOCK_SLACK)]


def judge_type(look):
    """What one type of game has of its own: a juggernaut, territories, a hill, balls, flags or bombs."""
    values, got, engine = look.values, look.got, look.engine
    if engine == JUGGERNAUT:
        players = " ".join(str(i + 1) for i in look.juggernauts)
        shown = "player%s %s" % ("" if len(look.juggernauts) == 1 else "s", players)
        return [("juggernaut", "one of the players", shown, bool(look.juggernauts))]
    if engine == TERRITORIES:
        want = tuple(max(values[n], 1) * TICKS for n in (0x62, 0x63)) + (values[0x4a],)
        return [("territories",
                 "settings 0x62 at %d s, 0x63 at %d s, 0x4a at %d" % (values[0x62], values[0x63], values[0x4a]),
                 "%d and %d ticks, %d" % got["territories"], got["territories"] == want)]
    if engine == KING:
        return [("the hill", "setting 0x28 at %d s" % values[0x28], "%d ticks left of it" % got["hill"][1],
                 0 < got["hill"][1] <= values[0x28] * TICKS if values[0x28] else True)]
    if engine == ODDBALL:
        return [("balls", "setting 0x2b at %d" % values[0x2b], "%d in the level" % len(got["objectives"]),
                 len(got["objectives"]) == values[0x2b])]
    if engine not in (CTF, ASSAULT):
        return []
    # In ONE_SIDED mode, one participating team has a flag in Capture the Flag.
    # In Assault, every participating team except one has a bomb (ctf_slot_is_active).
    what, setting, one_sides = (("flags", 0x32, "one side's") if engine == CTF
                                else ("bombs", 0x3b, "one for each side but the first"))
    value, sides = values[setting], set(player["team"] for player in look.players.values())
    there = sorted(side for _, side, _ in got["objectives"])
    if value == NEUTRAL_MODE:
        right = there == [NEUTRAL]
    elif value == ONE_SIDED:
        right = len(there) == (1 if engine == CTF else len(sides) - 1) and set(there) <= sides
    else:
        right = sides <= set(there) and NEUTRAL not in there
    return [(what, "setting 0x%x at %d: %s" %
                   (setting, value, ("one for each side", one_sides, "one that is nobody's")[value]),
             "%d in the level, of side%s %s, with %d side%s playing" %
             (len(there), "" if len(there) == 1 else "s", " ".join(map(str, there)) or "none", len(sides),
              "" if len(sides) == 1 else "s"),
             right)]


def grenades_gone(look):
    """Count empty places that name only grenades when grenade pickups are enabled. A player can pick up a grenade
    at the start of a life even if setting 0x58 gives none."""
    if not look.values[0x56]:
        return 0
    grenades = set(look.level.extras()[0])
    return sum(p.stands is None and set(p.names) <= grenades for p in look.level.places((POWER_PLACE, GRENADE_PLACE))
               if p.names)


def judge_shields(look):
    """Compare each living player's shield with the maximum for the variant, juggernaut status and handicap."""
    mode, players = look.values[0x13], look.players
    shield = SHIELDS[mode]
    want, shields = {}, {}
    for i, unit in look.alive.items():
        shields[i] = unit.shield
        maximum = shield
        if i in look.juggernauts:
            maximum = SHIELDS[TRIPLE_SHIELDS] if look.values[0x47] else min(shield, 1.0)
        want[i] = maximum * HANDICAPS.get(players[i]["handicap"], 1.0)
    # A single reading can catch a shield recharging toward the triple limit.
    # In that mode even one nearly full shield passes, so this cannot prove that all three filled.
    right = all(abs(amount - want[i]) < SHIELD_TOLERANCE or mode == TRIPLE_SHIELDS and amount > MIN_CHARGING_SHIELD
                for i, amount in shields.items())
    return ("shields", "setting 0x13 at %d, handicaps %s: %s" %
            (mode, " ".join(str(players[i]["handicap"]) for i in shields), " ".join("%g" % n for n in want.values())),
            " ".join("%.2f" % amount for amount in shields.values()), bool(shields) and right)


def judge_bodies(look):
    """What the players who live are like: shields, camouflage, the motion sensor and grenades."""
    values, alive, players, out = look.values, look.alive, look.players, []
    if values[0x13] in SHIELDS:
        out.append(judge_shields(look))
    probe = look.probe
    sensors = [read_block(probe.mem, probe.at(HUDS) + players[i]["local"] * HUD_SIZE + HUD_SENSOR, 1) for i in alive]
    want = [bool(look.setting(i, 0x49, 0x14)) for i in alive]
    out.append(("motion sensor", " ".join("on" if on else "off" for on in want),
                " ".join("shown" if s and s[0] else "none" for s in sensors),
                bool(sensors) and [bool(s and s[0]) for s in sensors] == want))
    want = [bool(look.setting(i, 0x48, 0x15)) for i in alive]
    out.append(("camouflage", " ".join("on" if on else "off" for on in want),
                " ".join("%.2f" % unit.camouflage for unit in alive.values()),
                bool(alive) and [unit.camouflage > MIN_CAMOUFLAGE for unit in alive.values()] == want))
    grenades = [unit.grenades for unit in alive.values()]
    held, gone = [sum(counts) for counts in grenades], grenades_gone(look)
    out.append(("grenades", "on" if values[0x58] else "off",
                " ".join("%d+%d" % tuple(counts) for counts in grenades) + (
                    ", %d gone from the map's places" % gone if gone else ""),
                bool(alive) and (all(held) if values[0x58] else sum(held) <= gone)))
    return out


def judge_hands(look):
    """Check starting weapons against all occupied weapon slots of each readable unit."""
    listed = look.level.listed()
    hands = [look.values[slot] for slot in STARTING_WEAPON_SLOTS]
    starts = start_choices()
    if not look.alive or not listed or not any(hands):
        return []
    max_weapons = len(hands) - hands.count(EMPTY_WEAPON_SLOT)
    tags = [(v, listed[starts[v]]) for v in hands if v in starts and starts[v] < len(listed)]
    # (the rules' list has numbers without a weapon: such a hand stays empty)
    want, lacks = set(tag for _, tag in tags if tag != NO_TAG), [v for v, tag in tags if tag == NO_TAG]
    shown = [unit.weapons for unit in look.alive.values()]
    return [("starting weapons", "settings 0x59 at %d, 0x5e at %d%s" % (hands[0], hands[1], "".join(
        " (the map's rules have no weapon %d)" % v for v in lacks)),
             "; ".join(" ".join("number %d" % listed.index(t) if t in listed else "another" for t in held) or "none"
                       for held in shown),
             all(want <= set(held) and len(held) <= max_weapons and all(t in listed for t in held)
                 for held in shown))]


def judge_weapons(look, choices):
    """The weapons on the map, and the waits of the places where none stands.
    Check places that name a listed weapon. With setting 0x53 at 1 all must be empty, else at most a third.
    The random value also needs one of WEAPON_SETS to explain all that stands there. Leave out a wait of 1
    because a place of another game type stays at it (places.watch_map_places)."""
    values, listed = look.values, look.level.listed()
    guns = [p for p in look.level.places((WEAPON_PLACE,)) if any(t in listed for t in p.names)]
    if not guns or not listed:
        return []
    value = values[0x53]

    def others(way):
        """The places where something stands that this WAY of choosing would not put there."""
        out = []
        for place in guns:
            puts = [placed(choices, way, listed.index(t)) for t in place.names if t in listed]
            if place.stands is not None and place.stands not in [listed[n] for n in puts if 0 <= n < len(listed)]:
                out.append(place)
        return out

    ways = WEAPON_SETS if value == RANDOM_WEAPON_SET else [value]
    wrong = min((others(way) for way in ways), key=len)
    empty = sum(p.stands is None for p in guns)
    allowed_empty = len(guns) // 3
    out = [("weapons on the map", "setting 0x53 at %d" % value, "%d places, %d kinds, %d empty%s" % (
        len(guns), len(set(p.stands for p in guns) - {None}), empty, ", %d not as asked" % len(wrong) if wrong else ""),
        not wrong and (empty == len(guns) if value == 1 else empty <= allowed_empty))]
    waits = [(respawn_seconds(p.seconds, values[0x57]), p.wait) for p in guns
             if p.stands is None and p.wait != RESET_WAIT]
    gone = (look.probe.tick - look.got["began"]) / TICKS

    def on_time(seconds, wait):
        """A zero delay leaves respawn_time at zero without respawning. Only positive delays repeat."""
        if seconds <= 0:
            return wait < 0 if seconds < 0 else wait == 0
        return min((wait + gone) % seconds, -(wait + gone) % seconds) <= COUNTDOWN_TOLERANCE_SECONDS

    if waits:       # (the check counts repeating waits from the round's beginning, except for no respawn)
        out.append(("weapon respawn", "setting 0x57 at %d: %s" % (values[0x57], ", ".join(
            sorted(set("never" if s < 0 else "%d s" % s for s, _ in waits)))),
                    "the waits now: %s" % " ".join(map(str, sorted(set(w for _, w in waits)))),
                    all(on_time(s, w) for s, w in waits)))
    return out


def judge_equipment(look):
    """Checks whether grenades, overshields and camouflage appear on the map as the game settings allow.
    game_engine_filter_item_by_options goes by the items a place names, not by its kind, and lets other items through."""
    values, (grenades, powers), out = look.values, look.level.extras(), []
    places = look.level.places((POWER_PLACE, GRENADE_PLACE))
    allowed_by_tag = {tag: values[0x56] for tag in grenades}
    allowed_by_tag.update(zip(powers, (values[0x55], values[0x54] and values[0x13] != 1)))
    for item_tags, what in ((grenades, "grenades on the map"), (powers[1:], "overshields on the map"),
                            (powers[:1], "camouflage on the map")):
        named = [p for p in places if set(p.names) & set(item_tags)]
        if not named:
            continue
        places_with_one_verdict = [p for p in named if len({bool(allowed_by_tag.get(t, True)) for t in p.names}) == 1]
        count = len(places_with_one_verdict)
        mixed = len(named) - count
        on = bool(allowed_by_tag[item_tags[0]])
        there = sum(p.stands is not None for p in places_with_one_verdict)
        out.append((what, "on" if on else "off", "%d of %d places full%s" % (
            there, count, ", %d more with other things in turn" % mixed if mixed else ""),
                    not count or (there > count // 2 if on else there == 0)))
    return out


def is_grown(probe):
    """Return True when the caller can stop waiting for juggernaut powers.
    Shields and camouflage take several seconds to build up. In a Juggernaut game, at least one
    juggernaut must be readable and each one read must have the powers its settings enable.
    Also return True if the game cannot be read or uses another game type."""
    got = read_game(probe.mem, probe.at)
    values, engine = settings_of(got) if got else ({}, None)
    if engine != JUGGERNAUT:
        return True
    units = [got["players"][i]["unit"] for i in juggernauts_of(got)]
    juggernauts = [Level(probe).carried(unit) for unit in units if unit != -1]
    return (any(juggernauts)
            and all(unit.shield > FULL_JUGGERNAUT_SHIELD or not values[0x47] for unit in juggernauts if unit)
            and all(unit.camouflage > MIN_CAMOUFLAGE or not values[0x48] for unit in juggernauts if unit))


def clock_within(got, seconds):
    """Whether a round goes on and its clock shows at most SECONDS, counting up or down."""
    return bool(got) and got["going"] == 1 and got["clock"] <= seconds
