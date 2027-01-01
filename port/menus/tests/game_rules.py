"""These checks compare a simulated game's behavior with its variant settings and the game's source.
Start at the_games_readings_are_where_the_source_keeps_them for memory offsets and tables.
Start with a_running_game_shows_what_its_variant_sets for players and the_things_of_a_type_are_those_its_variant_sets
for game objectives. See what_stands_in_the_map_goes_by_the_variant for map objects,
the_hills_points_go_to_whom_its_settings_say for the hill, a_vehicle_driven_away_is_replaced_by_the_games_rule for
vehicles and who_may_come_back_and_when_is_held_to_the_variant for respawns.
The network checks begin at a_game_of_two_copies_ends_the_same_on_both.
See a_game_is_held_to_its_variant for rounds, lives, waits and game endings."""
import math
import re
import struct
import types
from typing import NamedTuple

from measures.campaign import LINE_AT, TEXT_SIZE
from measures.endings import (
    ASSISTS, DEATHS, KILLS, ROUND_POINTS, ROUNDS_WON, TOTAL_POINTS,
    judge_end, judge_hills, judge_standings, same_end_as_others, standings, team_score)
from measures.game import (
    ASSAULT, CTF, GRENADE_PLACE, JUGGERNAUT, KING, NEUTRAL, ODDBALL, POWER_PLACE, SLAYER, TERRITORIES, WEAPON_PLACE,
    CLOCK, EXTRAS, GLOBALS_READ_SIZE, GUEST, HILL_AT, HILL_HIDES, HILL_MIDDLE, MODE_AT, NEAR_BY, NEAR_RULES, OWN_AT,
    PLAYER_HANDICAP, PLAYER_INSIDE, PLAYER_LIVES, PLAYER_LOCAL, PLAYER_PAD, PLAYER_TEAM, PLAYER_WAIT,
    REQUESTED_ROUND_STATE, ROUNDS_AT, ROUND_BEGAN, ROUND_NUMBER, ROUND_STATE, SCORES, SCORE_SIZE, SCORE_TABLE,
    SCORE_WORDS, STATE_AT, TEAM_SCORES, TEAM_SCORE_SIZE, TERRITORIES_AT, THINGS, THINGS_MOST, THING_SIZE,
    UNIT_CAMOUFLAGE, WEAPONS_LISTED, WINS, Carried, Level, check_camouflage, has_teams, placed, player_at, read_game,
    start_choices, weapon_choices)
from measures.hill import hill_points, stand_in_hill
from measures.layout import (
    DIFFICULTY, ENGINE, HEADER_SIZE, MAP_GLOBALS, MAP_NAME, OBJECTS, PLAYER_SIZE, PLAYER_UNIT, SCENARIO,
    STORE_SAVED, STORE_TIME, TICKS, UNIT_GRENADES, UNIT_LIFE)
from measures.level_things import OBJECT_ADDRESS_AT, object_address
from measures.lives import judge_active, judge_deaths, wait_of
from measures.places import PLACES, PLACE_SIZE, STATES_AT, STATE_SIZE, MapPlace
from measures.probe import Probe
from measures.results import PAGES, PAGE_AT
from measures.rules import HANDICAPS, HUDS, HUD_SENSOR, HUD_SIZE, SHIELDS, clock_within, is_grown, judge_level
from measures.steps import step_measurement
from measures.variant import FIELDS, VARIANT_AT
from measures.vehicles import OBJECT_CARRIER, PLACE_AT, PLACE_LEFT, Vehicle, comes_back, is_there, seat_of, sits_in
from measures.words import measurement_faults
from runner.facts import FINISH_FLAG, VARIANT_ENGINE
from runner.source_numbers import source_in_numbers
from tests.common import check, deed, hold_places, place_read, read_source, replaced
from tests.fights_and_walks import FIRST_TO_TWO, JUGGERNAUT_HIDES, SLAYER_LIMIT
from tests.made_up import (
    HILL_SECONDS, INDEPENDENTLY, IN_WAVES, LIVES, RESPAWN_DELAY, ROUND_FORMAT, SUICIDE_PENALTY, TEAM_RESPAWN,
    TIME_LIMIT, WITH_FIRST_TEAMMATE, FakeMemory, PlayedGame, advance_steps, walking_sticks)

# Variant setting numbers in measures/variant.py.
MAP_RESET, BREAK_TIES = 0xb, 0xc
SHIELD_MODE, SENSOR_RULE, PLAYER_CAMOUFLAGE = 0x13, 0x14, 0x15
START_GRENADES, PRIMARY_WEAPON, SECONDARY_WEAPON = 0x58, 0x59, 0x5e
TEAM_SCORE_MODE, PLAYER_LIMIT, TEAM_PLAY, BALANCE_TEAMS = 0x17, 0x5a, 0x5b, 0x6f
MAP_WEAPONS, MAP_OVERSHIELDS, MAP_CAMOUFLAGE, MAP_GRENADES, WEAPON_RESPAWN = 0x53, 0x54, 0x55, 0x56, 0x57
SLAYER_SUICIDE_COST, SLAYER_DEATH_COST = 0x1d, 0x1e  # Each costs one point when enabled.
HILL_UNCONTESTED, HILL_EACH_PLAYER = 0x26, 0x27
JUGGERNAUT_SHIELDS, JUGGERNAUT_SENSOR = 0x47, 0x49
TERRITORY_COUNT, NEUTRALIZE_SECONDS, CAPTURE_SECONDS = 0x4a, 0x62, 0x63
BALL_COUNT, FLAG_MODE, BOMB_MODE = 0x2b, 0x32, 0x3b

TWO_ROUNDS = 1  # Play both rounds regardless of the first result.
RESPAWN_TOLERANCE_TICKS = 6
SUICIDES = 6  # Column of the player's score row, between deaths and betrayals.


def read_function_body(text, signature):
    """Return the source from SIGNATURE up to the first closing brace at the start of a line."""
    start = text.index(signature)
    return text[start:text.index("\n}", start)]


@check
def the_games_readings_are_where_the_source_keeps_them():
    """Check the runner's memory offsets and setting tables against the game's source.
    Clang gives the offsets of fields in the console's record layout. The game's code gives the weapon
    choices, starting weapons, shield strengths and handicap factors."""
    choices, starts = weapon_choices(), start_choices()
    assert sorted(choices) == list(range(1, 19)) and choices[1] == -1, choices
    assert sorted(starts) == list(range(3, 21)) and sorted(starts.values()) == list(range(18)), starts
    text = read_source("game_engine_shared_rules.cpp")

    shield = read_function_body(text, "\nreal game_engine_get_maximum_shield(")
    shield = shield[shield.index("else\n\t\t{\n\t\t\tswitch (engine_options()->shield_mode)"):]
    scales = [float(x) for x in re.findall(r"result \*?= ([\d.]+)f;", shield)]
    assert scales == [SHIELDS[n] for n in range(3)] + [HANDICAPS[n] for n in range(4)], scales
    # Find the fields by reading the code that uses them. Check the weapon list, the two starting
    # weapons and the postgame report tabs in the order the game prepares them.
    weapons = read_function_body(text, "\nlong game_engine_find_swappable_weapon(")
    listed = re.search(r"(\w+) \*(\w+) = ", weapons).group(1)
    count, elements = re.search(r"if \(\w+->(\w+) > 0\).*?tag_index == \w+->(\w+)\[i\]", weapons, re.S).groups()
    starting = "multiplayer_starting_weapons.cpp"
    first, second = re.search(
        r"weapons\[0\] = multiplayer_weapon_from_setting\(weapons\[0\],\s*([^,]+), -1\);\s*"
        r"weapons\[1\] = multiplayer_weapon_from_setting\(weapons\[1\],\s*([^,]+), weapons\[0\]\);",
        source_in_numbers(starting)).groups()
    for words, setting in ((first, PRIMARY_WEAPON), (second, SECONDARY_WEAPON)):
        assert place_read(starting, words, "s_current_game") == VARIANT_AT + FIELDS[setting][1], words
    page = "c_postgame_statistics_screen"
    tabs = re.findall(r"\btab = &(\w+);", read_source("postgame_statistics.cpp"))[:len(PAGES)]
    assert len(tabs) == len(PAGES) == 6, (tabs, PAGES)
    records = {"game_engine_shared_rules": [
        ("offsetof(s_current_game, game_mode)", STATE_AT), ("offsetof(s_current_game, simulation_mode)", MODE_AT),
        ("offsetof(s_current_game, difficulty)", DIFFICULTY), ("offsetof(s_current_game, map_path)", MAP_NAME),
        ("offsetof(s_current_game, hill_move_seconds)", VARIANT_AT + FIELDS[HILL_SECONDS][1]),
        ("offsetof(s_game_engine_globals, round_state)", ROUND_STATE),
        ("offsetof(s_game_engine_globals, current_round_index)", ROUND_NUMBER),
        ("offsetof(s_game_engine_globals, round_start_time)", ROUND_BEGAN),
        ("offsetof(s_game_engine_globals, round_time)", CLOCK),
        ("offsetof(s_game_engine_globals, requested_round_state)", REQUESTED_ROUND_STATE),
        ("offsetof(s_game_engine_globals, engine_index) + 4", THINGS),
        ("offsetof(s_game_engine_globals, statborg.players)", SCORES), ("sizeof(s_statborg_player)", SCORE_SIZE),
        ("offsetof(s_game_engine_globals, statborg.teams)", TEAM_SCORES), ("sizeof(s_statborg_team)", TEAM_SCORE_SIZE),
        ("offsetof(s_player_datum, controller_index)", PLAYER_PAD),
        ("offsetof(s_engine_player, local_index)", PLAYER_LOCAL),
        ("offsetof(s_engine_player, unit_index)", PLAYER_UNIT), ("offsetof(s_engine_player, team)", PLAYER_TEAM),
        ("offsetof(s_engine_player, handicap)", PLAYER_HANDICAP),
        ("offsetof(s_engine_player, respawn_ticks)", PLAYER_WAIT),
        ("offsetof(s_engine_player, remaining_life_count)", PLAYER_LIVES), ("sizeof(s_engine_player)", PLAYER_SIZE),
        ("offsetof(%s, %s)" % (listed, count), WEAPONS_LISTED),
        ("offsetof(%s, %s)" % (listed, elements), WEAPONS_LISTED + 4),
        ("offsetof(s_multiplayer_globals_data, paired_pickups)", EXTRAS[0]),
        ("offsetof(s_multiplayer_globals_data, individual_pickup_references)", EXTRAS[1])],
               "postgame_statistics": [("offsetof(%s, tab_bar.focused)" % page, PAGE_AT)] +
                                      [("offsetof(%s, %s)" % (page, tab), at) for tab, at in zip(tabs, PAGES)],
               "hill_game_engine": [("offsetof(s_hill_state_unsigned_view, hill_index)", HILL_AT),
                                    ("offsetof(s_hill_state_unsigned_view, time_to_move)", HILL_AT + 4)],
               "hill_and_territories": [("offsetof(s_territories_state, neutralization_ticks)", TERRITORIES_AT),
                                        ("offsetof(s_territories_state, territory_count)", TERRITORIES_AT + 4)],
               "new_hud_state_and_layouts": [("sizeof(s_hud_player_status)", HUD_SIZE)],
               "game_engine_team_lookup": [("offsetof(s_game_engine_globals, objective_count)", THINGS),
                                           ("offsetof(s_game_engine_globals, objectives)", THINGS + 4),
                                           ("sizeof(s_game_engine_object_entry)", THING_SIZE),
                                           ("sizeof(((s_game_engine_globals *)0)->objectives)", 8 * THING_SIZE)],
               "cutscene_state": [("offsetof(s_cutscene_globals, subtitle)", LINE_AT),
                                  ("offsetof(s_draw_string_globals, color)", 16),
                                  ("offsetof(s_draw_string_globals, justification)", 12),
                                  ("offsetof(s_draw_string_globals, shadow)", TEXT_SIZE)],
               "weapons": [("offsetof(s_weapon, magazines) + 6", ROUNDS_AT), ("sizeof(s_weapon_magazine)", 0x10)],
               "game_state_memory": [("offsetof(s_game_state_globals, has_selected_save)", STORE_SAVED),
                                     ("offsetof(s_game_state_globals, last_save_tick)", STORE_TIME)],}
    assert THINGS + 4 + THINGS_MOST * THING_SIZE <= GLOBALS_READ_SIZE
    for name, holds in records.items():
        hold_places([name + ".cpp"], holds)


@check
def game_fields_keep_their_width_and_sign():
    """Read signed team, clock and wait fields alongside an unsigned round number."""
    game = PlayedGame(SLAYER, {})
    game.put(game.ENGINE + ROUND_NUMBER, "<H", 65535)
    game.put(game.ENGINE + CLOCK, "<h", -32768)
    game.put(game.player(0) + PLAYER_TEAM, "<b", -1)
    game.put(game.player(0) + PLAYER_WAIT, "<i", -65537)
    got = read_game(game, game.names.get)
    assert (got["round"], got["clock"]) == (65535, -32768)
    assert (got["players"][0]["team"], got["players"][0]["wait"]) == (-1, -65537)


def with_things(*sides):
    """Return a function that adds a flag, bomb or ball for each side to a simulated game.
    The first entry represents an object absent from the level. The requested objects follow it."""
    def put(game):
        game.put(PlayedGame.ENGINE + THINGS, "<I", len(sides) + 1)
        game.put(PlayedGame.ENGINE + THINGS + 4, "<ih", -1, 5)
        for i, side in enumerate(sides):
            game.put(PlayedGame.ENGINE + THINGS + 4 + (i + 1) * THING_SIZE, "<ih", 0x30000 + i, side)
    return put


class PlayerSetup(NamedTuple):
    """The equipment and abilities the simulation actually gives the players."""
    shields: tuple = (1.0, 0.5)
    hidden: float = 0.0
    grenades: int = 2
    sensor: int = 1


def put_players(game, players):
    """Give the two players their equipment, handicaps and motion sensors.
    The second player has handicap 2, which halves the shields the rules ask for (HANDICAPS). That is why the shields of
    PlayerSetup are 1.0 and 0.5."""
    units, huds = (0x7000, 0x7400), 0x200
    game.install_unarmed_players(*units)
    game.names[HUDS] = huds
    for i, unit in enumerate(units):
        game.put(unit + UNIT_LIFE, "<ff", 1.0, players.shields[i])
        game.put(unit + UNIT_CAMOUFLAGE, "<f", players.hidden)
        game.put(unit + UNIT_GRENADES, "<BB", players.grenades, 0)
        game.put(game.player(i) + PLAYER_HANDICAP, "<B", (0, 2)[i])
        game.put(huds + i * HUD_SIZE + HUD_SENSOR, "<B", players.sensor)


def judge_setup(engine, variant, change=None, teams=None, waits=False, **settings):
    """Return the names of failed rules after three seconds and any final CHANGE to the level.
    WAITS means the runner should keep waiting for a juggernaut or for its powers to take effect."""
    defaults = {SHIELD_MODE: 0, SENSOR_RULE: 1, PLAYER_CAMOUFLAGE: 0, START_GRENADES: 1}
    game = PlayedGame(engine, defaults | variant, teams=teams)
    game.names.update({MAP_GLOBALS: 0x114, SCENARIO: 0x118})
    players = PlayerSetup(**settings)
    put_players(game, players)
    game.run(3)
    if change is not None:
        change(game)
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem, probe.tick = game, game.tick
    said = judge_level(probe, read_game(game, game.names.get), weapon_choices())
    assert is_grown(probe) != waits, (engine, variant, players.shields, players.hidden)
    return [what for what, _, _, right in said if not right]


@check
def a_running_game_shows_what_its_variant_sets():
    """Check the level rules used by {game holds NAME} on a simulated game.
    When one player or round rule fails, the runner must report only that rule."""
    wrong = judge_setup(SLAYER, {})
    assert wrong == [], wrong
    assert judge_setup(SLAYER, {}, shields=(1.0, 1.0)) == ["shields"]
    assert judge_setup(SLAYER, {SHIELD_MODE: 1}, shields=(0.0, 0.0)) == []
    assert judge_setup(SLAYER, {SHIELD_MODE: 2}, shields=(3.0, 1.5)) == []
    assert judge_setup(SLAYER, {SHIELD_MODE: 2}, shields=(0.91, 1.5)) == []
    assert judge_setup(SLAYER, {SHIELD_MODE: 2}, shields=(0.9, 1.5)) == ["shields"]
    assert judge_setup(SLAYER, {SHIELD_MODE: 1}) == ["shields"]
    assert judge_setup(SLAYER, {SENSOR_RULE: 0}) == ["motion sensor"]
    assert judge_setup(SLAYER, {SENSOR_RULE: 0}, sensor=0) == []
    assert judge_setup(SLAYER, {PLAYER_CAMOUFLAGE: 1}) == ["camouflage"]
    assert judge_setup(SLAYER, {PLAYER_CAMOUFLAGE: 1}, hidden=1.0) == []
    assert judge_setup(SLAYER, {START_GRENADES: 0}) == ["grenades"]
    assert judge_setup(SLAYER, {START_GRENADES: 0}, grenades=0) == []
    assert judge_setup(SLAYER, {TEAM_PLAY: 1}, teams=(0, 1)) == []
    assert judge_setup(SLAYER, {}, teams=(0, 0)) == ["teams"]
    assert judge_setup(SLAYER, {LIVES: 3}, lambda game: game.put(game.player(1) + PLAYER_LIVES, "<h", 5)) == ["lives"]
    assert judge_setup(SLAYER, {TIME_LIMIT: 60}, lambda game: game.put(game.ENGINE + CLOCK, "<h", 30)) == ["the clock"]


@check
def the_things_of_a_type_are_those_its_variant_sets():
    """Check the roles, teams, timers and objects required by each game type."""
    own = PlayedGame.ENGINE + OWN_AT
    juggernaut_settings = {JUGGERNAUT_SHIELDS: 1, JUGGERNAUT_HIDES: 0, JUGGERNAUT_SENSOR: 1}

    def choose_juggernaut(game):
        """Make the first player the juggernaut."""
        game.put(own, "<H", 1)

    def dead_juggernaut(game):
        """Leave the first player marked as juggernaut after losing the unit."""
        choose_juggernaut(game)
        game.put(game.player(0) + PLAYER_UNIT, "<i", -1)

    assert judge_setup(JUGGERNAUT, juggernaut_settings, dead_juggernaut, waits=True) == ["juggernaut"]
    assert judge_setup(JUGGERNAUT, juggernaut_settings, choose_juggernaut, shields=(3.0, 0.5)) == []
    assert judge_setup(JUGGERNAUT, juggernaut_settings, choose_juggernaut, waits=True) == ["shields"]
    # The runner waits for shields and camouflage to build up when the variant grants them.
    hides = juggernaut_settings | {JUGGERNAUT_HIDES: 1}
    wrong = judge_setup(JUGGERNAUT, hides, choose_juggernaut, shields=(3.0, 0.5), waits=True, hidden=0.3)
    assert wrong == ["camouflage"], wrong
    assert judge_setup(JUGGERNAUT, juggernaut_settings, waits=True) == ["juggernaut"]
    waits = {TERRITORY_COUNT: 3, NEUTRALIZE_SECONDS: 7, CAPTURE_SECONDS: 9}
    cases = ((1, SLAYER), (0, SLAYER), (0, TERRITORIES), (0, CTF), (1, JUGGERNAUT))
    assert [bool(has_teams({TEAM_PLAY: bit}, engine)) for bit, engine in cases] == [True, False, True, True, False]
    assert judge_setup(TERRITORIES, waits, lambda game: game.put(own + TERRITORIES_AT, "<3H", 210, 270, 3)) == []
    wrong = judge_setup(TERRITORIES, waits, lambda game: game.put(own + TERRITORIES_AT, "<3H", 210, 30, 3))
    assert wrong == ["territories"], wrong
    assert judge_setup(KING, {HILL_SECONDS: 15}, lambda game: game.put(own + HILL_AT, "<ii", 1, 400)) == []
    assert judge_setup(KING, {HILL_SECONDS: 15}, lambda game: game.put(own + HILL_AT, "<ii", 1, 900)) == ["the hill"]
    assert judge_setup(ODDBALL, {BALL_COUNT: 3}, with_things(0, 1, 2)) == []
    assert judge_setup(ODDBALL, {BALL_COUNT: 3}, with_things(0)) == ["balls"]
    for engine, setting, what in ((CTF, FLAG_MODE, "flags"), (ASSAULT, BOMB_MODE, "bombs")):
        for sides, value in (((0, 1), 0), ((1,), 1), ((NEUTRAL,), 2)):
            for asked in (0, 1, 2):
                wrong = judge_setup(engine, {setting: asked, TEAM_PLAY: 1}, with_things(*sides), teams=(0, 1))
                assert wrong == ([] if asked == value else [what]), (engine, sides, asked, wrong)
    # (one side alone: its flag stands there, and nobody has a bomb for it)
    alone = {FLAG_MODE: 1, BOMB_MODE: 1, TEAM_PLAY: 1}
    assert [judge_setup(CTF, alone, with_things(*sides), teams=(0, 0)) for sides in ((0,), ())] == [[], ["flags"]]
    assert [judge_setup(ASSAULT, alone, with_things(*sides), teams=(0, 0)) for sides in ((), (0,))] == [[], ["bombs"]]


def judge_map(values, *places):
    """Return the failed rules on a map with weapons 0 to 3, grenades 10 and 11, camouflage 12 and overshield 13."""
    class LevelWithPickups(Level):
        def listed(self):
            return [0, 1, 2, 3]

        def extras(self):
            return [[10, 11], [12, 13]]

        def places(self, kinds):
            return [MapPlace(i, kind, 30, names, there, wait)
                    for i, (kind, names, there, wait) in enumerate(places)]

    with replaced(Level=LevelWithPickups):
        defaults = {MAP_WEAPONS: 0, MAP_OVERSHIELDS: 1, MAP_CAMOUFLAGE: 1, MAP_GRENADES: 1,
                    WEAPON_RESPAWN: 0, PRIMARY_WEAPON: 0, SECONDARY_WEAPON: 0}
        return judge_setup(SLAYER, defaults | values)


@check
def a_weapon_can_be_kept_replaced_or_removed():
    """A missing setting or mapping keeps the weapon. Zero is a valid replacement."""
    choices = {1: -1, 2: 0, 3: {5: 0, 6: -1}}
    assert [placed(choices, setting, 5) for setting in range(4)] == [5, -1, 0, 0]
    assert placed(choices, 3, 6) == -1
    assert placed(choices, 3, 7) == 7


@check
def what_stands_in_the_map_goes_by_the_variant():
    """Check the weapons, grenades and powers at the map's places against the variant's settings.
    The rules always allow an object they do not name (20)."""
    full = ((GRENADE_PLACE, [10], 10, 0), (POWER_PLACE, [12], 12, 0),
            (POWER_PLACE, [13], 13, 0), (GRENADE_PLACE, [20], 20, 0))
    empty = tuple((kind, names, None if names != [20] else 20, 0) for kind, names, _, _ in full)
    every = ["grenades on the map", "overshields on the map", "camouflage on the map"]
    none = {MAP_OVERSHIELDS: 0, MAP_CAMOUFLAGE: 0, MAP_GRENADES: 0}
    wrong = judge_map({}, *full), judge_map(none, *empty)
    assert wrong == ([], []), wrong
    assert judge_map({}, *empty) == every and judge_map(none, *full) == every
    # Without shields there are no overshields.
    assert judge_map({SHIELD_MODE: 1, MAP_OVERSHIELDS: 1}, *full)[-1:] == every[1:2]
    for item in (20, None):
        assert judge_map({MAP_GRENADES: 0}, (GRENADE_PLACE, [10, 20], item, 0)) == []
    # (the two players have four grenades here, which none is given to begin with: they are the map's, or a fault)
    lies, gone = (GRENADE_PLACE, [10], 10, 0), (GRENADE_PLACE, [11], None, 0)
    assert judge_map({START_GRENADES: 0}, *[lies] * 5, *[gone] * 4) == []
    assert judge_map({START_GRENADES: 0}, *[lies] * 5, *[gone] * 3) == ["grenades"]
    # An empty weapon slot should have 27 seconds left after three seconds of a 30-second wait.
    assert judge_map({MAP_WEAPONS: 1}, (WEAPON_PLACE, [1], None, 27)) == []
    assert judge_map({MAP_WEAPONS: 1}, (WEAPON_PLACE, [1], None, 12)) == ["weapon respawn"]


@check
def camouflage_has_separate_limits_for_hidden_and_visible_players():
    """Partial camouflage on either threshold and a missing player give no proof."""
    assert check_camouflage(None, True) == ("no player", False)
    for amount, hidden, visible in ((0.04, False, True), (0.05, False, False),
                                    (0.5, False, False), (0.51, True, False)):
        body = Carried(1.0, amount, [], [], (0, 0, 0))
        assert check_camouflage(body, True) == ("%.2f" % amount, hidden)
        assert check_camouflage(body, False) == ("%.2f" % amount, visible)


def award_hill_points(settings, ticks, scores):
    """Award one second of points to the players in the hill, who are teammates when team play is on."""
    occupants = [i for i in (0, 1) if ticks[i]]
    if not settings[TEAM_PLAY] and settings[HILL_UNCONTESTED] and len(occupants) > 1:
        return
    if settings[TEAM_PLAY] and not settings[HILL_EACH_PLAYER]:
        # Only the longest stay scores for the team. Its count starts again with this tick.
        longest = max(occupants, key=lambda i: ticks[i])
        scores[longest] += 1
        ticks[longest] = 1
    else:
        for i in occupants:
            scores[i] += 1


@check
def the_hills_points_go_to_whom_its_settings_say():
    """Check that {game stands N} detects errors in hill scoring and camouflage.
    A player walks into a simulated hill. The game checks once a second whether to award points.
    Try games that follow the settings and games that break them, with and without teams."""
    from tests.things_carried import failed_measurement_names

    for teams, inside, uncontested_only, each, wants in (
            (None, (0,), 1, 0, [((0,), 9), ((1,), 0)]), (None, (0, 1), 1, 0, [((0,), 0), ((1,), 0)]),
            (None, (0, 1), 0, 0, [((0,), 9), ((1,), 9)]), ([0, 0], (0, 1), 1, 0, [((0, 1), 9)]),
            ([0, 0], (0, 1), 1, 1, [((0,), 9), ((1,), 9)]), ([0, 1], (0, 1), 1, 1, [((0,), 0), ((1,), 0)]),
            ([0, 1], (0, 1), 0, 0, [((0,), 9), ((1,), 9)])):
        sides = dict(enumerate(teams or (0, 1)))
        settings = {HILL_UNCONTESTED: uncontested_only, HILL_EACH_PLAYER: each}
        assert hill_points(settings, bool(teams), sides, inside, 9) == wants, (teams, inside, uncontested_only, each)
    source = read_source("hill_and_territories.cpp")
    rule = source[source.index("void hill_update_scores()\n{"):]
    assert (rule.index("engine_flags & k_hill_uncontested_scoring_flag") < rule.index("((teams - 1) & teams)") <
            rule.index("!(g_current_game->engine_flags & k_hill_team_all_occupants_score_flag)"))

    def hill_distance(tick):
        """Return the first player's distance from the center as they walk three units per second."""
        return max(0.0, 9 - tick / 10.0)

    class LevelWithHill:
        """All units share the same camouflage and the first player's walk to the center."""
        def __init__(self, probe):
            self.probe = probe

        def carried(self, unit):
            return Carried(1.0, camouflage, [0, 0], [], (hill_distance(self.probe.tick), 0.0, 0.0))

    with replaced(feet=walking_sticks, Level=LevelWithHill):
        for variant_settings, overrides, camouflage, wrong in (
                ({}, {}, 0.0, []), ({HILL_UNCONTESTED: 1}, {}, 0.0, []),
                ({HILL_UNCONTESTED: 1}, {HILL_UNCONTESTED: 0}, 0.0, ["the hill's points"]),
                ({HILL_HIDES: 1}, {}, 1.0, []), ({HILL_HIDES: 1}, {}, 0.0, ["camouflage in the hill"]),
                ({}, {}, 1.0, ["camouflage in the hill"]),
                ({TEAM_PLAY: 1}, {}, 0.0, []), ({TEAM_PLAY: 1, HILL_EACH_PLAYER: 1}, {}, 0.0, []),
                ({TEAM_PLAY: 1}, {HILL_EACH_PLAYER: 1}, 0.0, ["the hill's points"])):
            values = {HILL_UNCONTESTED: 0, HILL_EACH_PLAYER: 0, HILL_HIDES: 0, TEAM_PLAY: 0, **variant_settings}
            settings_in_force = values | overrides
            game = PlayedGame(KING, values, teams=[0, 0] if values[TEAM_PLAY] else None)
            lines = []
            game.put(game.ENGINE + OWN_AT + HILL_MIDDLE, "<4f", 0.0, 0.0, 0.0, 3.0)
            probe = Probe(None, game.names.get, lambda mem: None)
            probe.mem = game
            probe.pad_line = lambda text, pad=None: lines.append(text)
            probe.control = lambda pad=None: (1, math.pi, 0.0)
            ticks, scores, steps, wait = [0, 0], [0, 0], stand_in_hill(probe, 9), lambda: True
            for tick in range(2000):
                probe.tick, probe.now, game.tick = tick, tick / TICKS, tick
                # (the second player has stood in the hill all the time)
                ticks = [ticks[0] + 1 if hill_distance(tick) < 3 else 0, ticks[1] + 1]
                if tick % TICKS == 0:
                    award_hill_points(settings_in_force, ticks, scores)
                for i in (0, 1):
                    game.put(game.player(i) + PLAYER_INSIDE, "<h", ticks[i])
                    game.put(game.ENGINE + SCORES + i * SCORE_SIZE, "<h", scores[i])
                wait = advance_steps(steps, wait)
                if wait is None:
                    break
            assert probe.results and failed_measurement_names(probe.results) == wrong, (
                    variant_settings, overrides, camouflage, probe.results)
            assert lines[-1] == "stick right 0 0", lines[-3:]


def check_replacement_ticks():
    """Check when the respawn or abandonment timer can replace a vehicle once nearby players leave."""
    for delay_seconds, start_tick, moved_off, free_tick, abandonment_seconds, expected_tick in (
            (50, 300, True, 900, 0, 1800), (50, 300, True, 2400, 0, 2400),
            (25, 300, True, 900, 0, 1050), (50, 300, True, 900, 10, 1230),
            (50, 300, False, 900, 10, 1800), (-1, None, True, 900, 10, None),
            (50, None, True, 900, 10, 1230), (50, None, True, 900, 0, None)):
        inputs = delay_seconds, start_tick, moved_off, free_tick, abandonment_seconds
        assert comes_back(*inputs) == expected_tick, inputs


def check_vehicle_reading():
    """Check the vehicle's spawn point, timers and object index and return the simulated level for the seat check."""
    mem, names = FakeMemory(0x4000), {ENGINE: 0x10, SCENARIO: 0x14, OBJECTS: 0x18, MAP_GLOBALS: 0x1c}
    level = types.SimpleNamespace(mem=mem, at=names.get, objects=0x3000)
    level.object = lambda index: object_address(mem, level.objects, index)
    mem.put(names[ENGINE], 0x100)
    mem.put(names[SCENARIO], 0x1000)
    mem.put(0x1000 + PLACES, 3)
    mem.put(0x1000 + PLACES + 4, 0x2000)
    place, state = 0x2000 + 2 * PLACE_SIZE, 0x100 + STATES_AT + 2 * STATE_SIZE
    mem.put(place, 2, 1)  # Destroy the old vehicle on replacement.
    mem.put(place + PLACE_LEFT, 40, 2)
    mem.put(place + PLACE_LEFT + 2, 1, 2)  # Start the respawn timer on destruction.
    struct.pack_into("<3f", mem.data, place + PLACE_AT, 1.0, 2.0, 3.0)
    struct.pack_into("<i2h", mem.data, state, 0x70005, 29, 4)
    # Place the objects by slot so the reader still has to strip the high bits of each index.
    header = level.objects + 5 * HEADER_SIZE
    mem.put(header, 7, 2)
    mem.put(header + OBJECT_ADDRESS_AT, 0x3800)
    vehicle = Vehicle(level, 2)
    assert (vehicle.remove_old_vehicle, vehicle.abandonment_seconds, vehicle.respawn_on_destruction,
            vehicle.home, vehicle.first, vehicle.now()) == (
            True, 40, 1, (1.0, 2.0, 3.0), 0x70005, (0x70005, 29, 4))
    assert is_there(level, 0x70005) and not is_there(level, 0x80005) and not is_there(level, -1)
    return level


def check_seats(level):
    """Check the occupant's vehicle and seat and verify the driver and gunner fields against the source."""
    mem = level.mem
    assert level.object(0x70005) == 0x3800 and level.object(-1) is None
    mem.put(0x3800 + OBJECT_CARRIER, 0x90006)
    assert sits_in(level, 0x70005) == 0x90006 and sits_in(level, -1) == -1 and seat_of(level, -1) is None
    mem.put(level.objects + 6 * HEADER_SIZE + OBJECT_ADDRESS_AT, 0x3a00)
    # Any other offset leaves both named seats occupied by other players.
    driver, gunner, passenger = 0x248, 0x24c, 0x3fc
    vehicle = level.object(0x90006)
    assert vehicle == 0x3a00
    for at, seat in ((driver, "driver"), (gunner, "gunner"), (passenger, "passenger")):
        mem.put(vehicle + driver, 0x10001)
        mem.put(vehicle + gunner, 0x20002)
        mem.put(vehicle + at, 0x70005)
        assert seat_of(level, 0x70005) == seat, seat
    crew = read_source("actor_lifecycle.cpp")
    for at, seat in ((driver, "driver_index"), (gunner, "gunner_index")):
        assert re.search(r"if \((\*\(long \*\)\(\w+ \+ 0x%x\)|\w+->%s) == actor->unit_index\)" % (at, seat), crew), seat


def check_replacement_source():
    """Compare the placement fields, distances and timer rules with the game's replacement code."""
    code = read_source("game_engine_shared_rules.cpp")
    code += read_source("multiplayer_starting_weapons.h")
    for record, field, offset in (("s_map_item_constants", "vehicle_protection_radius", NEAR_BY),
                                  ("s_multiplayer_globals_data", "constants", NEAR_RULES),
                                  ("s_scenario_netgame_equipment", "abandonment_seconds", PLACE_LEFT),
                                  ("s_scenario_netgame_equipment", "respawn_condition", PLACE_LEFT + 2),
                                  ("s_scenario_netgame_equipment", "position", PLACE_AT)):
        assert "CHECK_OFFSET(%s, %s, 0x%x);" % (record, field, offset) in code, field
    for words in ("#define k_vehicle_abandonment_distance_squared 100.0f",
                  "#define k_item_moved_distance_squared 1.0f",
                  "k_placement_destroy_previous = 2,", "_respawn_rate_half_time = 2,"):
        assert words in code, words
    body = " ".join(read_function_body(code, "void __stdcall game_engine_update_map_items(").split())
    for words in ("distance_squared > k_vehicle_abandonment_distance_squared",
                  "distance_squared > k_item_moved_distance_squared",
                  "constants->vehicle_protection_radius", "globals_tag->data->constants",
                  "abandoned_time > placement->abandonment_seconds", "switch (placement->respawn_condition)",
                  "&placement->position", "(placement->flags & k_placement_destroy_previous)",
                  "case _respawn_rate_half_time: delay >>= 1;"):
        assert words in body, words


@check
def a_vehicle_driven_away_is_replaced_by_the_games_rule():
    """Check when {game drives N} expects a replacement vehicle.
    The time depends on the respawn delay, nearby players and how long the old vehicle sits abandoned.
    Also check how the runner reads a vehicle's starting place and seats from simulated memory.
    Compare the field offsets and replacement rules with the game's source."""
    check_replacement_ticks()
    level = check_vehicle_reading()
    check_seats(level)
    check_replacement_source()


@check
def a_tie_is_nobodys_and_settled_only_by_its_setting():
    """Check how a tie affects round wins and final standings.
    In a game that requires a set number of wins, a tie for first place gives nobody a win.
    Another round follows unless the game reaches its limit of 32 rounds.
    Check the final standings against the game's ranking criteria
    with and without the tiebreaker setting 0xc."""
    code = read_source("game_engine_standings.cpp")
    criteria = {name: int(number, 0) for name, number in re.findall(r"(_rank_\w+) = (0x[\da-f]+|\d+)", code)}
    lists = []
    for name in ("g_game_engine_final_criteria_table", "g_game_engine_tiebreaker_criteria_table"):
        names = re.search(r"const byte %s\[\] =\s*\{([^}]*)\}" % name, code).group(1).split(",")
        lists.append([criteria[x.strip()] for x in names])
        assert lists[-1].pop() == 0xff
    # (the numbers are the source's _rank_ enumerators, 0 to 9 for a player and 10 to 18 for a team;
    # the settled list adds kills, deaths and assists for teams and players)
    assert lists[0] == [0, 2, 3, 10, 12, 14, 18, 4, 6]
    assert lists[1][-3:] == [7, 8, 9] and [x for x in lists[1] if x not in lists[0]] == [15, 16, 17, 7, 8, 9], lists
    assert "CHECK_OFFSET(s_multiplayer_match_state, score_view, 0x%x)" % SCORE_TABLE in read_source("globals.h")
    assert (ROUND_POINTS, TOTAL_POINTS, KILLS, DEATHS, ASSISTS, ROUNDS_WON) == (2, 3, 4, 5, 8, 9)
    assert (SCORES - SCORE_TABLE, SCORES + WINS - SCORE_TABLE) == (ROUND_POINTS * 2, ROUNDS_WON * 2)
    even, dead = [0] * SCORE_WORDS, [0] * SCORE_WORDS
    dead[DEATHS] = 1
    assert standings([even, dead], 0) == [0, 0] and standings([even, dead], 1) == [0, 1]
    assert standings([dead, even, even], 1) == [2, 0, 0]
    for column in (ROUND_POINTS, TOTAL_POINTS, KILLS, ASSISTS, ROUNDS_WON):
        ahead = even.copy()
        ahead[column] = 1
        assert standings([even, ahead], 1) == [1, 0]
        assert standings([even, ahead], 0) == ([0, 0] if column in (KILLS, ASSISTS) else [1, 0])
    for settled, shown, right in ((0, [0, 0], True), (0, [0, 1], False), (1, [1, 0], True), (1, [0, 0], False)):
        game = PlayedGame(SLAYER, {TIME_LIMIT: 50, BREAK_TIES: settled})
        for n in (DEATHS, SUICIDES):        # (a life lost, by the player's own doing: what the game counts there)
            game.put(game.ENGINE + SCORE_TABLE + SCORE_SIZE + 2 * n, "<h", 1)
        game.run(50)
        game.over()
        assert judge_standings(game.seen.games[-1], shown)[3] == right, (settled, shown)

    def played(won, more=True):
        """Play a simulated game whose first round ends in a tie and return the faults that judge_end reports.
        WON credits the first player with the tied round. MORE lets play continue until that player has enough wins."""
        game = PlayedGame(SLAYER, {TIME_LIMIT: 50, ROUND_FORMAT: FIRST_TO_TWO, SLAYER_LIMIT: 1})
        wins = 0
        game.run(50)
        if won:
            wins += 1
            game.put(game.ENGINE + SCORES + WINS, "<h", wins)
        game.over(last=not more)
        while more and wins < 2:
            game.put(game.ENGINE + SCORES, "<h", 0)
            game.round(game.number + 1)
            game.run(5)
            game.put(game.ENGINE + SCORES, "<h", 1)
            wins += 1
            game.put(game.ENGINE + SCORES + WINS, "<h", wins)
            game.run(0.2)
            game.over(last=wins == 2)
        return game.wrongs("score" if more else "time")
    wrong = played(False)
    assert wrong == [], wrong
    for won, more in ((True, True), (False, False)):
        wrong = played(won, more)
        assert "a tie" in wrong, wrong


@check
def a_game_of_two_copies_ends_the_same_on_both():
    """Check that the runner detects different final scores on two copies of the game.
    Also check that {session N} waits for N machines and, if specified, this copy's role
    as host or guest. An unmet request times out after two minutes."""
    shared = {}
    probes = [Probe(None, None, None, shared=shared) for _ in range(2)]
    rows = [(0, 0, 3, 1), (1, 1, 2, 0)]         # (player, team, score, rounds won)
    game = {"rounds": [{"scores": rows}]}
    assert same_end_as_others(probes[0], game) == []
    assert [v[3] for v in same_end_as_others(probes[1], game)] == [True]
    other = {"rounds": [{"scores": [(0, 0, 3, 1), (1, 1, 1, 0)]}]}
    assert [v[3] for v in same_end_as_others(probes[0], other)] == [False]
    assert same_end_as_others(probes[0], None) == []
    # A later update to a score must leave the first copy's recorded rows intact.
    shared.clear()
    scores = [[0, 1, 8, 2]]
    game = {"rounds": [{"scores": scores}]}
    assert same_end_as_others(probes[0], game) == []
    scores[0][2] += 1
    assert [v[3] for v in same_end_as_others(probes[1], game)] == [False]
    for asked, members, hosts, comes, right in (("1 host", 1, True, 25.0, True), ("1 host", 1, False, 25.0, False),
                                                ("2 guest", 2, False, 0.0, True), ("2", 1, True, 0.0, False),
                                                ("1", 1, False, 60.0, True)):
        probe = Probe(None, None, None, members=lambda: {
            "members": members if probe.now >= comes else 3, "players": members, "hosts": hosts, "leads": hosts})
        name, second = "session " + asked, 0.0
        while not probe.done(name) and second < 200:
            second += 0.5
            probe.look(None, None, second)
        said, = probe.results[-1]["said"]
        assert said[3] == right and (abs(second - comes) < 3 if right else 119 < second < 125), (asked, second, said)


def read_rules_source(filename):
    """Return the rules in src/FILENAME with whitespace collapsed for matching across lines."""
    return " ".join(read_source(filename).split())


@check
def a_guests_game_ends_by_what_a_guest_keeps():
    """Check that a guest can judge the game's end, clock and respawn wait from the data it receives.
    Only the simulated host writes the death tick and requests the end of the round.
    game_engine_update_round_clock checks the requested state only on a copy that is not a guest."""
    source = read_rules_source("game_engine_shared_rules.cpp")
    assert "_simulation_distributed_client = %d," % GUEST in read_source("game_loop.h")
    assert "_match_round_active = 1," in read_source("game_engine_shared_rules.h")
    assert ("if (first_mode == _simulation_distributed_client || "
            "globals->requested_round_state == _match_round_active)" in source)
    for guest in (False, True):
        game = PlayedGame(SLAYER, {SLAYER_LIMIT: 1}, guest=guest)
        game.run(8)
        game.dies(1)
        game.run(7)
        game.dies(1, scorer=0)
        game.over()
        assert game.wrongs("score") == [], (guest, judge_end(game.seen.games[-1], "score"))
        assert game.wrongs("time") and game.wrongs("menu")
        waits = [d for d in game.seen.games[-1]["deaths"] if d["back"] is not None]
        assert len(waits) == 1, waits
        elapsed = waits[0]["back"] - waits[0]["tick"]
        assert abs(elapsed - 5 * TICKS) <= RESPAWN_TOLERANCE_TICKS, waits
        game = PlayedGame(SLAYER, {TIME_LIMIT: 40}, guest=guest)
        game.run(40)
        game.over()
        assert game.wrongs("time") == [] and game.wrongs("menu"), judge_end(game.seen.games[-1], "time")
        game = PlayedGame(SLAYER, {TIME_LIMIT: 40}, guest=guest)
        game.run(12)                    # (the host's pause screen ends it: no round is over)
        game.put(game.OPTIONS + FINISH_FLAG, "<B", 1)
        game.run(0.2)
        assert game.wrongs("menu") == [] and game.wrongs("time"), judge_end(game.seen.games[-1], "menu")
        # The guest sees 29 seconds left and records 28 after one second.
        # The host's 29-second round falls outside the 1.5-second tolerance for a 40-second round.
        game = PlayedGame(SLAYER, {TIME_LIMIT: 40}, guest=guest, wrong={TIME_LIMIT: 29})
        game.run(29)
        game.over()
        assert game.wrongs("time") == ([] if guest else ["the clock"]), judge_end(game.seen.games[-1], "time")
        # (the clock of a slow host is behind a guest's own ticks, and ahead of a slow guest's; a host's own is neither)
        for after in (9, -9):
            game = PlayedGame(SLAYER, {TIME_LIMIT: 40}, guest=guest)
            game.run(20)
            for _ in range(max(after, 0) * int(TICKS)):     # (the clock stands still)
                game.tick += 1
                game.seen.look(game, game.tick)
            game.began += after * int(TICKS)
            game.run(20 + min(after, 0))
            game.over()
            assert game.wrongs("time") == ([] if guest else ["the clock"]), (
                guest, after, judge_end(game.seen.games[-1], "time"))


@check
def a_measurement_times_out_only_past_its_deadline():
    """Wait in real seconds even with no level clock. Check the condition even on the last look."""
    looks = []
    probe = Probe(None, None, None, page=lambda: looks.append(probe.now) or 1)
    assert not probe.done("page 2")
    probe.look(None, None, 10)
    probe.look(None, None, 14)
    assert probe.active and looks == [14]
    probe.look(None, None, 14.1)
    assert probe.done("page 2") and looks == [14, 14.1, 14.1]
    assert probe.results[0]["said"] == [["results", "page 2", "page 1", False]]

    # A round gets another 30 game ticks after the wait. The finish flag gets one more real second.
    game = PlayedGame(SLAYER, {})
    for name, limit in (("game round 2", 180), ("game near over", 90)):
        probe = Probe(None, game.names.get, None)
        assert not probe.done(name)
        probe.look(game, 0, 0)
        probe.look(game, 0, limit)
        probe.look(game, 0, limit + 1)
        probe.look(game, 29, limit + 2)
        assert probe.active, name
        probe.look(game, 30, limit + 2.1)
        assert probe.done(name) and measurement_faults(probe.results), name


@check
def a_player_is_found_by_controller_after_out_of_order_sign_in():
    """Player records, local users and controllers can all have different numbers."""
    game = PlayedGame(SLAYER, {}, players=3)
    for i, (pad, user) in enumerate(((2, 1), (-1, -1), (0, 0))):
        game.put(game.player(i) + PLAYER_PAD, "<i", pad)
        game.put(game.player(i) + PLAYER_LOCAL, "<h", user)
    probe = Probe(None, game.names.get, None, pad=2)
    probe.mem = game
    assert player_at(probe) == 0
    assert player_at(probe, 0) == 2
    assert player_at(probe, 1) is None
    assert player_at(probe, -1) is None


@check
def a_measurement_waits_for_its_game():
    """Check that {game runs 5} waits for a living player before it starts and reports a timeout after
    two minutes if none appears."""
    for comes, late in ((True, 40.0), (False, 125.0)):
        game = PlayedGame(SLAYER, {})
        for i in (0, 1):
            game.put(game.player(i) + PLAYER_UNIT, "<i", -1)
        probe = Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.tick = game, 100
        steps, ran = step_measurement(probe, "game runs 5"), []
        with deed("runs", lambda probe, seconds: ran.append((probe.now, seconds)) or iter(())):
            wait = next(steps)
            while not wait():
                assert not ran
                probe.now += 0.5
                if comes and probe.now >= late:
                    game.put(game.player(0) + PLAYER_UNIT, "<i", game.FIRST_UNIT)
            assert list(steps) == [] and abs(probe.now - (late if comes else 120)) < 1, probe.now
        assert ran == ([(late, 5)] if comes else []) and bool(measurement_faults(probe.results)) != comes


@check
def a_death_matches_only_a_nearby_report_for_that_player():
    """The report and the observed death can arrive in either order, fewer than 90 ticks apart."""
    for report_first in (True, False):
        for player, offset, matches in ((1, 89, True), (1, -89, True), (1, 90, False), (0, 0, False)):
            game = PlayedGame(SLAYER, {})
            game.run(4)
            reported = game.tick + offset
            if report_first:
                game.seen.suicide(player, reported)
            game.dies(1)
            if not report_first:
                game.seen.suicide(player, reported)
            death, = game.seen.games[-1]["deaths"]
            assert death["own"] == matches, (report_first, player, offset, death)


@check
def game_holds_compares_only_the_last_matching_reading():
    """Check that {game holds NAME} compares the game with the last puts or kept reading for NAME.
    The level checks still run when there is no matching reading."""
    game = PlayedGame(SLAYER, {})
    raw = read_game(game, game.names.get)["variant"]
    same = {"what": "puts", "variant": "x", "bytes": raw[VARIANT_ENGINE:].hex()}
    earlier = PlayedGame(SLAYER, {LIVES: 1})
    other = dict(same, what="kept", bytes=read_game(earlier, earlier.names.get)["variant"][VARIANT_ENGINE:].hex())
    level = ("teams", "off", "two players", True)
    for readings, expected in (([], []), ([other, same], [True]), ([same, other], [False])):
        probe = Probe(None, game.names.get, None)
        probe.mem, probe.tick = game, 0
        probe.results = readings + [dict(other, variant="y"), dict(other, what="begins")]
        with replaced(judge_level=lambda *args: [level]):
            for wait in step_measurement(probe, "game holds x"):
                probe.tick += 30
                assert wait()
        said = probe.results[-1]["said"]
        assert said[-1] == list(level) and [v[3] for v in said[:-1]] == expected, said


def check_timed_rounds():
    """Check timers, map resets between rounds and the report of a missing round."""
    def timed(wrong=None, seconds=20, rounds=1):
        variant = {TIME_LIMIT: 20, ROUND_FORMAT: TWO_ROUNDS if rounds > 1 else 0, SLAYER_LIMIT: 5}
        game = PlayedGame(SLAYER, variant, 1, wrong=wrong)
        for n in range(rounds):
            if n:
                game.round(n)
            game.run(seconds)
            game.over(last=n == rounds - 1)
        return game
    single, double = timed(), timed(rounds=2)
    assert single.wrongs("time") == [] and double.wrongs("time") == []
    assert timed({TIME_LIMIT: 12}, 12).wrongs("time") == ["the clock"]
    assert single.wrongs("score") == ["the end"] and single.wrongs("menu") == ["the end"]
    for value, stays, right in ((0, True, True), (0, False, False), (1, False, True), (1, True, False)):
        game = PlayedGame(SLAYER, {TIME_LIMIT: 20, ROUND_FORMAT: TWO_ROUNDS, MAP_RESET: value}, 1)
        for n in range(2):
            if n:
                game.look_as_it_changes(n)
                game.round(n)
            for i in range(12):
                game.put(game.ENGINE + STATES_AT + i * STATE_SIZE, "<i", 0x90000 + i + (0 if stays else n << 16))
            game.run(20)
            game.over(last=n == 1)
        wrong = game.wrongs("time")
        assert wrong == ([] if right else ["the map between rounds"]), (value, stays, wrong)
    for index, field in ((0, "went"), (1, "came")):
        game = timed(rounds=2)
        del game.seen.games[-1]["rounds"][index][field]
        assert "the map between rounds" not in [v[0] for v in judge_end(game.seen.games[-1], "time")]
    double.seen.games[-1]["rounds"].pop()
    wrong = double.wrongs("time")
    assert wrong == ["rounds"], wrong


def check_deaths_and_respawns():
    """Check the points, lives and respawn delay after each death.
    The game can end before the runner sees the last death. In this single round with two lives
    and both penalties enabled, the runner sees one self-inflicted death. It accepts a loss of
    two points for that death or four for two self-inflicted deaths."""
    def fought(wrong=None, own=False, lives=0):
        game = PlayedGame(SLAYER, {SLAYER_LIMIT: 1, LIVES: lives}, wrong=wrong)
        game.run(2)
        game.dies(1, own, None)
        game.run(12)
        if not lives:
            game.dies(1, own, 0)
        game.over()
        return game
    level = fought()
    assert level.wrongs("score") == [] and fought(own=True).wrongs("score") == []
    for suicide_cost, death_cost, score, right in (
            (0, 0, 0, True), (1, 0, -1, True), (1, 1, -2, True), (0, 1, 0, False),
            (1, 1, -4, True), (1, 1, -6, False)):
        game = PlayedGame(SLAYER, {SLAYER_LIMIT: 0, LIVES: 2,
                                   SLAYER_SUICIDE_COST: suicide_cost, SLAYER_DEATH_COST: death_cost})
        game.run(2)
        game.dies(1, True, None)
        game.put(game.ENGINE + SCORES + SCORE_SIZE, "<h", score)
        game.run(12)
        game.over()
        wrong = game.wrongs("menu")
        assert wrong == ([] if right else ["points for one's own death"]), (suicide_cost, death_cost, wrong)
    assert fought({RESPAWN_DELAY: 3}).wrongs("score") == ["respawn time"]
    assert fought({SUICIDE_PENALTY: 0}, True).wrongs("score") == ["respawn time"]
    assert fought({SUICIDE_PENALTY: 0}).wrongs("score") == []
    assert fought(lives=2).wrongs("menu") == [] and fought(lives=1).wrongs("left") == []
    assert fought({LIVES: 3}, lives=2).wrongs("menu") == ["lives"]
    assert [d["back"] is not None for d in level.seen.games[-1]["deaths"]] == [True, False]
    assert not clock_within(read_game(level, level.names.get), 99) and clock_within({"going": 1, "clock": 3}, 3)


def check_team_results():
    """Check how a team game ends and how individual scores combine."""
    assert [team_score(way, (3, 1)) for way in (0, 1, 2)] == [4, 1, 3] and [
        team_score(way, (-1, 0)) for way in (0, 1, 2)] == [-1, 0, 0]
    # A game can start with both players on one team and keep going.
    # Ending it from the pause screen counts as "menu". For "left", at least two teams must have played
    # and fewer than two must remain in play.
    for sides, asked, right in (((0, 0), "menu", True), ((0, 0), "left", False), ((0, 1), "menu", True)):
        game = PlayedGame(SLAYER, {TIME_LIMIT: 300, TEAM_PLAY: 1}, teams=sides)
        game.run(5)
        game.over()
        wrong = game.wrongs(asked)
        assert wrong == ([] if right else ["the end"]), (sides, asked, wrong)
    for way, shown, right in ((0, 4, True), (0, 3, False), (1, 1, True), (2, 3, True), (2, 4, False)):
        game = PlayedGame(SLAYER, {TIME_LIMIT: 20, TEAM_PLAY: 1, TEAM_SCORE_MODE: way}, teams=(1, 1))
        for i, score in enumerate((3, 1)):
            game.put(game.ENGINE + SCORES + i * SCORE_SIZE, "<h", score)
        game.put(game.ENGINE + TEAM_SCORES + TEAM_SCORE_SIZE, "<h", shown)
        game.run(20)
        game.over()
        wrong = game.wrongs("time")
        assert wrong == ([] if right else ["team scoring"]), (way, shown, wrong)


def check_hill_timing():
    """Compare the observed hill moves with the configured interval.
    Each row gives the round number, hill number, tick of the reading and ticks until the next move."""
    hills = {"hills": [[0, 0, 3, 298], [0, 1, 301, 300], [0, 2, 603, 298]]}
    for seconds, right in ((10, True), (15, False), (0, False)):
        (_, _, shown, holds), = judge_hills(types.SimpleNamespace(values={HILL_SECONDS: seconds}, game=hills))
        assert holds == right, (seconds, shown)


@check
def a_game_is_held_to_its_variant():
    """Check that the runner identifies why a simulated game ends and reports only the rules it breaks.
    Cover round times and map resets, deaths, lives, respawn delays, team scores and hill moves."""
    check_timed_rounds()
    check_deaths_and_respawns()
    check_team_results()
    check_hill_timing()


def check_respawn_queue():
    """Two teammates can return on the same tick when two places open, even with a third waiting."""
    game = PlayedGame(SLAYER, {TEAM_PLAY: 1, TEAM_RESPAWN: WITH_FIRST_TEAMMATE}, 3, teams=(0, 0, 0))
    for player in (2, 0, 1):
        game.dies(player)
    wait = game.waits[2]
    assert game.waits == {2: wait, 0: wait, 1: wait}, game.waits
    game.most = 2
    game.run(wait / TICKS)
    assert game.waits == {1: wait}, game.waits


@check
def only_the_earliest_eligible_teammate_shortens_a_wait():
    """A teammate due back too soon cannot shorten the minimum wait, even on the same tick."""
    values = {RESPAWN_DELAY: 5, TEAM_RESPAWN: WITH_FIRST_TEAMMATE}
    death = {"tick": 100, "asked": 150, "team": 0, "round": 1, "own": False, "owes": 0}
    game = {"deaths": [death, dict(death, asked=29), dict(death, team=1, asked=35),
                       dict(death, round=0, asked=35), dict(death, tick=101, asked=35), dict(death, asked=None)]}
    assert wait_of(death, game, values, True) == 150
    game["deaths"].extend([dict(death, tick=40), dict(death, asked=60), dict(death, asked=90)])
    assert wait_of(death, game, values, True) == 60
    game["deaths"].append(dict(death, asked=30))
    assert wait_of(death, game, values, True) == 30


@check
def the_last_player_count_selects_the_respawn_check():
    """Use the ordinary wait when the last reading has no player limit or no reading was taken."""
    values = {RESPAWN_DELAY: 1, SUICIDE_PENALTY: 0, PLAYER_LIMIT: 1, LIVES: 0}
    death = dict(player=0, team=0, tick=0, asked=30, back=30, own=False, owes=0)
    waiting = [(0, 0, False), (0, 1, False)]
    game = {"deaths": [death], "alive": []}
    assert judge_deaths(game, values, False)[-1][0] == "the next life"
    game["alive"].append((0, 0, waiting))
    assert judge_deaths(game, values, False)[-1][0] == "players at once"
    game["alive"].append((30, 0, [(0, 0, True)]))
    assert judge_deaths(game, values, False)[-1][0] == "the next life"


@check
def a_player_out_of_lives_leaves_the_next_place_free():
    """Player 0 died first. Player 1 waits too long only if the earlier death exhausted this round's lives."""
    players = [(0, 0, False), (0, 1, False)]
    waiting = dict(player=1, team=0, tick=30, round=1, lives=1, asked=30, back=None, own=False, owes=0)
    for limit, last, number, asked, back, right in (
            (2, 0, 1, None, None, False), (2, 1, 1, None, None, True),
            (2, 0, 0, None, None, True), (0, 0, 1, None, None, True),
            # The game can assign a timer even on the last life. Only player 1 is due back.
            (2, 0, 1, 30, 60, True)):
        values = {RESPAWN_DELAY: 1, SUICIDE_PENALTY: 0, PLAYER_LIMIT: 1, LIVES: limit}
        first = dict(waiting, player=0, tick=10, round=number, lives=last, asked=asked)
        game = {"alive": [(30, 1, players)], "deaths": [first, dict(waiting, back=back)], "over": 120, "rounds": []}
        verdict = judge_deaths(game, values, False)[1]
        assert verdict[0] == "players at once" and verdict[-1] == right, (limit, last, number, asked, back, verdict)


@check
def the_last_reading_counts_until_respawn_or_game_end():
    """A place free on the only reading stays free until the wait ends."""
    players = [(0, 0, False), (0, 1, False)]
    game = {"alive": [(0, 0, players)], "over": 200}
    for back, right in ((100, True), (0, False), (None, False)):
        death = {"player": 0, "team": 0, "tick": 0, "asked": 100, "back": back}
        # Both died together. Player 0 has first claim on the only place.
        other = dict(death, player=1, back=None)
        verdict, = judge_active(game, [death, other], {PLAYER_LIMIT: 1}, False)
        assert verdict[-1] == right, verdict


@check
def who_may_come_back_and_when_is_held_to_the_variant():
    """Check when teammates can respawn and how many can play at once.
    Setting 0x19 lets players return with the first teammate, in waves or independently.
    Settings 0x5a and 0x6f control the player limit and team balance.
    Compare the rules with the game's source and simulate games that follow or break them."""
    shared = read_rules_source("game_engine_shared_rules.cpp")
    assert "if (game_engine_is_team_variant()) mode = g_current_game->team_respawn_mode;" in shared
    assert "CHECK_OFFSET(s_current_game, team_respawn_mode, 0x%x);" % (
        VARIANT_AT + FIELDS[TEAM_RESPAWN][1]) in read_source("globals.h")
    assert "long next = (now / interval + 1) * interval; while (next < now + delay) next += interval;" in shared
    code = read_rules_source("game_engine_respawn_rules.cpp")
    assert VARIANT_AT + FIELDS[PLAYER_LIMIT][1] == 0x1b4
    assert "g_current_game->living_player_limit > living_count" in code
    assert "_variant_respawn_balance_bit = %d" % FIELDS[BALANCE_TEAMS][2] in read_source("game_variant_validation.h")
    assert "g_current_game->rule_flags >> _variant_respawn_balance_bit) & 1)" in code
    assert "k_minimum_team_places = 2 " in code
    assert "if (minimum <= k_minimum_team_places) minimum = k_minimum_team_places;" in code

    def together(way, overrides=None):
        """Play a game in which three teammates and one opponent die one after another.
        Return its record and the names of what judge_end finds wrong. WAY is the variant's TEAM_RESPAWN. OVERRIDES has the
        settings that the game follows in place of its variant's."""
        variant = {TEAM_PLAY: 1, TEAM_RESPAWN: way, RESPAWN_DELAY: 15, SUICIDE_PENALTY: 0, TIME_LIMIT: 300}
        game = PlayedGame(SLAYER, variant, 4, teams=(0, 0, 0, 1), wrong=overrides)
        for i, seconds in ((0, 4), (1, 3), (3, 2), (2, 20)):
            game.run(seconds)
            game.dies(i, True)
        game.run(20)
        game.over()
        return game.seen.games[-1], game.wrongs("menu")

    # In a new round, a wave exactly one second away is eligible. One tick later it is too close.
    second = int(TICKS)
    for elapsed, wave in ((second - 1, 2), (second, 2), (second + 1, 4)):
        game = PlayedGame(SLAYER, {TEAM_RESPAWN: IN_WAVES, RESPAWN_DELAY: 2})
        game.round(1)
        game.tick += elapsed
        game.dies(0)
        assert game.tick + game.waits[0] == game.began + wave * second, (elapsed, game.waits)

    modes = (WITH_FIRST_TEAMMATE, IN_WAVES, INDEPENDENTLY)
    assert modes == (0, 1, 2), modes
    for way in modes:
        game, wrong = together(way)
        assert wrong == [], (way, wrong, game["deaths"])
        for other in set(modes) - {way}:
            assert together(way, {TEAM_RESPAWN: other})[1] == ["respawn time"], (way, other)

    assert ("else if (!(flags & k_player_respawn_hold_flag) && !player_is_out_of_lives(player_index)) "
            "result = true;") in shared
    assert ("if (game_engine_player_is_in_play(player_index) && game_engine_is_round_active()) "
            "{ if (player->respawn_ticks > 0)") in shared
    check_respawn_queue()
    alone, sides = (0, 1, 2, 3), (0, 0, 0, 1)
    even = {TEAM_PLAY: 1, TEAM_RESPAWN: INDEPENDENTLY, BALANCE_TEAMS: 1}
    for variant, teams, side, most, hurries, right in (
            ({PLAYER_LIMIT: 2}, alone, (0,) * 4, 2, False, True), ({PLAYER_LIMIT: 2}, alone, (0,) * 4, 0, False, False),
            ({PLAYER_LIMIT: 2}, alone, (0,) * 4, 2, True, False), ({PLAYER_LIMIT: 3}, alone, (0,) * 4, 2, False, False),
            (even, sides, sides, 2, False, True), (even, sides, sides, 0, False, False),
            ({TEAM_PLAY: 1, TEAM_RESPAWN: INDEPENDENTLY}, sides, sides, 0, False, True)):
        game = PlayedGame(SLAYER, {RESPAWN_DELAY: 5, SUICIDE_PENALTY: 0, TIME_LIMIT: 300, **variant}, 4, teams=teams)
        game.teams, game.most, game.hurries = side, most, hurries
        for i in (0, 1, 2):
            game.run(4)
            game.dies(i, True)
        game.run(12)
        game.over()
        wrong = game.wrongs("menu")
        assert wrong == ([] if right else ["players at once"]), (variant, most, hurries,
                                                                 judge_end(game.seen.games[-1], "menu"))


@check
def a_look_that_was_held_up_does_not_count():
    """A look reads the level's clock again after the game, and does not count if the clock went on too far or back
    (GamesSeen.was_held_up). With that second reading a hill that moves each 15 seconds is found to do so, although the
    PC stops the runner for a fifth of a second within one look, or another level begins within one. Without it either
    look counts, and the verdict is wrong."""
    seconds = 15
    interval, delay = seconds * int(TICKS), int(TICKS / 5)
    looks = range(2, 3 * interval + 10, 3)
    before_second_hill = next(tick for tick in looks if tick + delay >= interval)
    within_second_hill = next(tick for tick in looks if tick > 1.5 * interval)

    def simulate_hill_moves(check_clock, odd_look, odd_clock):
        """Look at a game with four hills every three ticks. The look at tick odd_look reads the game as it stands when its
        clock is at odd_clock. Return the verdict on the hills' times and its words."""
        game = PlayedGame(KING, {HILL_SECONDS: seconds})
        clock = 0
        game.seen.clock = (lambda: clock) if check_clock else None
        for tick in looks:
            clock = odd_clock if tick == odd_look else tick
            moved, elapsed = divmod(clock, interval)
            game.put(game.ENGINE + OWN_AT + HILL_AT, "<2i", moved % 4, interval - elapsed)
            game.seen.look(game, tick)
        (_, _, shown, right), = judge_hills(types.SimpleNamespace(values={HILL_SECONDS: seconds}, game=game.seen.games[-1]))
        assert len(game.seen.games) == 1, shown
        return right, shown
    for what, odd_look, odd_clock in (("the runner was stopped", before_second_hill, before_second_hill + delay),
                                      ("another level began", within_second_hill, 0)):
        checked, unchecked = (simulate_hill_moves(check_clock, odd_look, odd_clock) for check_clock in (True, False))
        assert checked == (True, "4 hills in 1 rounds, each for 15.0 15.0 15.0 s"), (what, checked)
        assert not unchecked[0], (what, unchecked)


@check
def team_balance_excludes_players_out_of_lives():
    """The last death on the smaller side leaves two eligible players."""
    players = [(i // 3, i, i not in (2, 5)) for i in range(6)]
    game = {"alive": [(30, 0, players)], "deaths": [dict(player=5, round=0, tick=20, lives=0)]}
    limits = judge_active(game, [], {0x10: 1, 0x5a: 0, 0x6f: 1}, True)
    assert [line[1] for line in limits] == ["2 of side 0"]


@check
def the_hill_controls_camouflage_inside_it():
    """The ordinary camouflage can expire while the player remains in the hill."""
    from measures.hill import judge_hiding
    from types import SimpleNamespace
    game = PlayedGame(KING, {0x15: 1, HILL_HIDES: 0})
    assert judge_hiding(read_game(game, game.names.get), SimpleNamespace(camouflage=0.0))[-1]


@check
def a_hill_with_no_time_to_approach():
    """The full remaining time is needed for scoring."""
    from tests.made_up import PlayedLevel
    game = PlayedLevel()
    probe = Probe(lambda _: None, game.names.get, None)
    probe.mem, probe.tick = game, 0
    assert not list(stand_in_hill(probe, 540))
    assert not probe.results[0]["said"][0][-1]


@check
def a_failed_rules_read_with_a_readable_tag_table():
    """A missing index cannot select a tag."""
    import io
    from measures.places import rules_address
    from measures.probe import TAGS
    probe = Probe(None, {MAP_GLOBALS: 4, TAGS: 8}.get, None)
    probe.mem = io.BytesIO(struct.pack("<III", 0, 128, 256))
    assert rules_address(probe) is None


@check
def a_halved_second_leaves_no_weapon_countdown():
    """A zero delay has no repeating interval."""
    from measures.rules import judge_weapons
    from types import SimpleNamespace
    place = MapPlace(0, 0, 1, [0], None, 0)
    level = SimpleNamespace(listed=lambda: [0], places=lambda _: [place])
    look = SimpleNamespace(level=level, values={0x53: 1, 0x57: 2}, got={"began": 0}, probe=SimpleNamespace(tick=30))
    assert all(row[-1] for row in judge_weapons(look, {}))


@check
def an_invalid_count_cannot_add_a_ninth_objective():
    """Bytes beyond the eight objective slots can belong to another field."""
    from measures.game import THINGS, THING_SIZE
    game = PlayedGame(SLAYER, {})
    game.put(game.ENGINE + THINGS, "<I", 9)
    game.put(game.ENGINE + THINGS + 4 + 8 * THING_SIZE, "<i", 123)
    assert 123 not in [row[0] for row in read_game(game, game.names.get)["objectives"]]
