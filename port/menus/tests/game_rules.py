"""These checks compare a simulated game's behavior with its variant settings and the game's source.
Start at the_games_readings_are_where_the_source_keeps_them for memory offsets and tables.
Start with a_running_game_shows_what_its_variant_sets for players and the_things_of_a_type_are_those_its_variant_sets
for game objectives. See what_stands_in_the_map_goes_by_the_variant for map objects.
The network checks begin at a_game_of_two_copies_ends_the_same_on_both.
See a_game_is_held_to_its_variant for rounds, lives, waits and game endings."""
import math
import os
import re
import struct
import types
from typing import NamedTuple

from measures.campaign import LINE_AT, TEXT_SIZE
from measures.endings import (
    judge_end, judge_hills, judge_standings, same_end_as_others, standings, team_score)
from measures.game import (
    ASSAULT, CTF, GRENADE_PLACE, JUGGERNAUT, KING, NEUTRAL, ODDBALL, POWER_PLACE, SLAYER, TERRITORIES, WEAPON_PLACE,
    CLOCK, EXTRAS, GLOBALS_READ_SIZE, GUEST, HILL_AT, HILL_MIDDLE, MODE_AT, NEAR_BY, NEAR_RULES, OWN_AT,
    PLAYER_HANDICAP, PLAYER_INSIDE, PLAYER_LIVES, PLAYER_LOCAL, PLAYER_TEAM, PLAYER_WAIT, REQUESTED_ROUND_STATE,
    ROUNDS_AT, ROUND_BEGAN,
    ROUND_NUMBER, ROUND_STATE, SCORES, SCORE_SIZE, SCORE_TABLE, SCORE_WORDS, STATE_AT, TEAM_SCORES,
    TEAM_SCORE_SIZE, TERRITORIES_AT, THINGS, THINGS_MOST, THING_SIZE, UNIT_CAMOUFLAGE, WEAPONS_LISTED, WINS, Level,
    check_camouflage, has_teams, placed, read_game, start_choices, weapon_choices)
from measures.hill import hill_points, stand_in_hill
from measures.layout import (
    DIFFICULTY, ENGINE, HEADER_SIZE, MAP_GLOBALS, MAP_NAME, OBJECTS, PLAYER_SIZE, PLAYER_UNIT, SCENARIO,
    STORE_SAVED, STORE_TIME, TICKS, UNIT_GRENADES, UNIT_LIFE)
from measures.lives import judge_active
from measures.places import PLACES, PLACE_SIZE, STATES_AT, STATE_SIZE, MapPlace
from measures.probe import Probe
from measures.results import PAGES, PAGE_AT
from measures.rules import HANDICAPS, HUDS, HUD_SENSOR, HUD_SIZE, SHIELDS, clock_within, is_grown, judge_level
from measures.steps import step_measurement
from measures.variant import FIELDS, VARIANT_AT
from measures.vehicles import OBJECT_CARRIER, PLACE_AT, PLACE_LEFT, Vehicle, comes_back, is_there, seat_of, sits_in
from measures.words import measurement_faults
from runner import ROOT
from runner.facts import FINISH_FLAG, VARIANT_ENGINE
from runner.memory import read_word
from runner.source_numbers import source_in_numbers
from tests.common import check, deed, hold_places, place_read, read_file, replaced
from tests.made_up import (
    HILL_SECONDS, INDEPENDENTLY, IN_WAVES, LIVES, RESPAWN_DELAY, ROUND_FORMAT, SUICIDE_PENALTY, TEAM_RESPAWN, TIME_LIMIT,
    WITH_FIRST_TEAMMATE, FakeMemory, PlayedGame, walking_sticks)


@check
def the_games_readings_are_where_the_source_keeps_them():
    """Check the runner's memory offsets and setting tables against the game's source.
    Clang gives the offsets of fields in the console's record layout. The game's code gives the weapon
    choices, starting weapons, shield strengths and handicap factors."""
    choices, starts = weapon_choices(ROOT), start_choices(ROOT)
    assert sorted(choices) == list(range(1, 19)) and choices[1] == -1, choices
    assert sorted(starts) == list(range(3, 21)) and sorted(starts.values()) == list(range(18)), starts
    text = read_file(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp"))

    def function(name):
        body = text[text.index("\n%s" % name):]
        return body[:body.index("\n}")]
    shield = function("real game_engine_get_maximum_shield(")
    shield = shield[shield.index("else\n\t\t{\n\t\t\tswitch (engine_options()->shield_mode)"):]
    scales = [float(x) for x in re.findall(r"result \*?= ([\d.]+)f;", shield)]
    assert scales == [SHIELDS[n] for n in range(3)] + [HANDICAPS[n] for n in range(4)], scales
    # (what is held below has its names out of the code that reads it: the rules' list of weapons, the variant's two
    # weapons of a player, the report's tabs in their order)
    weapons = function("long game_engine_find_swappable_weapon(")
    listed = re.search(r"(\w+) \*(\w+) = ", weapons).group(1)
    count, elements = re.search(r"if \(\w+->(\w+) > 0\).*?tag_index == \w+->(\w+)\[i\]", weapons, re.S).groups()
    starting = "src/multiplayer_starting_weapons.cpp"
    first, second = re.search(
        r"weapons\[0\] = multiplayer_weapon_from_setting\(weapons\[0\],\s*([^,]+), -1\);\s*"
        r"weapons\[1\] = multiplayer_weapon_from_setting\(weapons\[1\],\s*([^,]+), weapons\[0\]\);",
        source_in_numbers(starting)).groups()
    for words, setting in ((first, 0x59), (second, 0x5e)):
        assert place_read(starting, words, "s_current_game") == VARIANT_AT + FIELDS[setting][1], words
    page = "c_postgame_statistics_screen"
    tabs = re.findall(r"\btab = &(\w+);", read_file(os.path.join(ROOT, "src", "postgame_statistics.cpp")))[:len(PAGES)]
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
        hold_places([os.path.join(ROOT, "src", name + ".cpp")], holds)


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
    """Give the two players their equipment, handicaps and motion sensors."""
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
    game = PlayedGame(engine, {0x13: 0, 0x14: 1, 0x15: 0, 0x58: 1} | variant, teams=teams)
    game.names.update({MAP_GLOBALS: 0x114, SCENARIO: 0x118})
    players = PlayerSetup(**settings)
    put_players(game, players)
    game.run(3)
    if change is not None:
        change(game)
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem, probe.tick = game, game.tick
    said = judge_level(probe, read_game(game, game.names.get), weapon_choices(ROOT))
    assert is_grown(probe) != waits, (engine, variant, players.shields, players.hidden)
    return [what for what, _, _, right in said if not right]


@check
def a_running_game_shows_what_its_variant_sets():
    """Check that {game holds NAME} accepts a simulated game that follows its variant.
    When one player or round setting differs, the runner must report only that setting."""
    wrong = judge_setup(SLAYER, {})
    assert wrong == [], wrong
    assert judge_setup(SLAYER, {}, shields=(1.0, 1.0)) == ["shields"]
    assert judge_setup(SLAYER, {0x13: 1}, shields=(0.0, 0.0)) == []
    assert judge_setup(SLAYER, {0x13: 2}, shields=(3.0, 1.5)) == []
    assert judge_setup(SLAYER, {0x13: 1}) == ["shields"]
    assert judge_setup(SLAYER, {0x14: 0}) == ["motion sensor"]
    assert judge_setup(SLAYER, {0x14: 0}, sensor=0) == []
    assert judge_setup(SLAYER, {0x15: 1}) == ["camouflage"]
    assert judge_setup(SLAYER, {0x15: 1}, hidden=1.0) == []
    assert judge_setup(SLAYER, {0x58: 0}) == ["grenades"]
    assert judge_setup(SLAYER, {0x58: 0}, grenades=0) == []
    assert judge_setup(SLAYER, {0x5b: 1}, teams=(0, 1)) == []
    assert judge_setup(SLAYER, {}, teams=(0, 0)) == ["teams"]
    assert judge_setup(SLAYER, {LIVES: 3}, lambda game: game.put(game.player(1) + PLAYER_LIVES, "<h", 5)) == ["lives"]
    assert judge_setup(SLAYER, {TIME_LIMIT: 60}, lambda game: game.put(game.ENGINE + CLOCK, "<h", 30)) == ["the clock"]


@check
def the_things_of_a_type_are_those_its_variant_sets():
    """Check the roles, teams, timers and objects required by each game type."""
    own = PlayedGame.ENGINE + OWN_AT
    one = {0x47: 1, 0x48: 0, 0x49: 1}

    def choose_juggernaut(game):
        """Make the first player the juggernaut."""
        game.put(own, "<H", 1)

    assert judge_setup(JUGGERNAUT, one, choose_juggernaut, shields=(3.0, 0.5)) == []
    assert judge_setup(JUGGERNAUT, one, choose_juggernaut, waits=True) == ["shields"]
    hides = one | {0x48: 1}         # (both come up over some seconds, and the look waits for them)
    wrong = judge_setup(JUGGERNAUT, hides, choose_juggernaut, shields=(3.0, 0.5), waits=True, hidden=0.3)
    assert wrong == ["camouflage"], wrong
    assert judge_setup(JUGGERNAUT, one, waits=True) == ["juggernaut"]
    waits = {0x4a: 3, 0x62: 7, 0x63: 9}
    cases = ((1, SLAYER), (0, SLAYER), (0, TERRITORIES), (0, CTF), (1, JUGGERNAUT))
    assert [bool(has_teams({0x5b: bit}, engine)) for bit, engine in cases] == [True, False, True, True, False]
    assert judge_setup(TERRITORIES, waits, lambda game: game.put(own + TERRITORIES_AT, "<3H", 210, 270, 3)) == []
    wrong = judge_setup(TERRITORIES, waits, lambda game: game.put(own + TERRITORIES_AT, "<3H", 210, 30, 3))
    assert wrong == ["territories"], wrong
    assert judge_setup(KING, {HILL_SECONDS: 15}, lambda game: game.put(own + HILL_AT, "<ii", 1, 400)) == []
    assert judge_setup(KING, {HILL_SECONDS: 15}, lambda game: game.put(own + HILL_AT, "<ii", 1, 900)) == ["the hill"]
    assert judge_setup(ODDBALL, {0x2b: 3}, with_things(0, 1, 2)) == []
    assert judge_setup(ODDBALL, {0x2b: 3}, with_things(0)) == ["balls"]
    for engine, setting, what in ((CTF, 0x32, "flags"), (ASSAULT, 0x3b, "bombs")):
        for sides, value in (((0, 1), 0), ((1,), 1), ((NEUTRAL,), 2)):
            for asked in (0, 1, 2):
                wrong = judge_setup(engine, {setting: asked, 0x5b: 1}, with_things(*sides), teams=(0, 1))
                assert wrong == ([] if asked == value else [what]), (engine, sides, asked, wrong)
    # (one side alone: its flag stands there, and nobody has a bomb for it)
    alone = {0x32: 1, 0x3b: 1, 0x5b: 1}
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
        return judge_setup(SLAYER, {0x53: 0, 0x54: 1, 0x55: 1, 0x56: 1, 0x57: 0, 0x59: 0, 0x5e: 0} | values)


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
    An object that the rules do not name (20) always stands."""
    full = ((GRENADE_PLACE, [10], 10, 0), (POWER_PLACE, [12], 12, 0),
            (POWER_PLACE, [13], 13, 0), (GRENADE_PLACE, [20], 20, 0))
    empty = tuple((kind, names, None if names != [20] else 20, 0) for kind, names, _, _ in full)
    every = ["grenades on the map", "overshields on the map", "camouflage on the map"]
    none = {0x54: 0, 0x55: 0, 0x56: 0}
    wrong = judge_map({}, *full), judge_map(none, *empty)
    assert wrong == ([], []), wrong
    assert judge_map({}, *empty) == every and judge_map(none, *full) == every
    assert judge_map({0x13: 1, 0x54: 1}, *full)[-1:] == every[1:2]       # (without shields there are no overshields)
    for item in (20, None):
        assert judge_map({0x56: 0}, (GRENADE_PLACE, [10, 20], item, 0)) == []
    # (the two players have four grenades here, which none is given to begin with: they are the map's, or a fault)
    lies, gone = (GRENADE_PLACE, [10], 10, 0), (GRENADE_PLACE, [11], None, 0)
    assert judge_map({0x58: 0}, *[lies] * 5, *[gone] * 4) == []
    assert judge_map({0x58: 0}, *[lies] * 5, *[gone] * 3) == ["grenades"]
    # An empty weapon slot should have 27 seconds left after three seconds of a 30-second wait.
    assert judge_map({0x53: 1}, (WEAPON_PLACE, [1], None, 27)) == []
    assert judge_map({0x53: 1}, (WEAPON_PLACE, [1], None, 12)) == ["weapon respawn"]


@check
def camouflage_has_separate_limits_for_hidden_and_visible_players():
    """Partial camouflage on either threshold and a missing player give no proof."""
    assert check_camouflage(None, True) == ("no player", False)
    for amount, hidden, visible in ((0.04, False, True), (0.05, False, False), (0.5, False, False), (0.51, True, False)):
        body = (1.0, amount, [], [], (0, 0, 0))
        assert check_camouflage(body, True) == ("%.2f" % amount, hidden)
        assert check_camouflage(body, False) == ("%.2f" % amount, visible)


@check
def the_hills_points_go_to_whom_its_settings_say():
    """{game stands N}: a player that walks into a made-up hill, in a game that keeps to the hill's settings and in ones
    that do not. The points are counted once a second, on teams and without."""
    for teams, inside, uncontested_only, each, wants in (
            (None, (0,), 1, 0, [((0,), 9), ((1,), 0)]), (None, (0, 1), 1, 0, [((0,), 0), ((1,), 0)]),
            (None, (0, 1), 0, 0, [((0,), 9), ((1,), 9)]), ([0, 0], (0, 1), 1, 0, [((0, 1), 9)]),
            ([0, 0], (0, 1), 1, 1, [((0,), 9), ((1,), 9)]), ([0, 1], (0, 1), 1, 1, [((0,), 0), ((1,), 0)]),
            ([0, 1], (0, 1), 0, 0, [((0,), 9), ((1,), 9)])):
        sides = dict(enumerate(teams or (0, 1)))
        assert hill_points({0x26: uncontested_only, 0x27: each}, bool(teams), sides, inside, 9) == wants, (
                teams, inside, uncontested_only, each)
    source = read_file(os.path.join(ROOT, "src", "hill_and_territories.cpp"))
    rule = source[source.index("void hill_update_scores()\n{"):]
    assert (rule.index("engine_flags & k_hill_uncontested_scoring_flag") < rule.index("((teams - 1) & teams)") <
            rule.index("!(g_current_game->engine_flags & k_hill_team_all_occupants_score_flag)"))
    hidden = {}

    class LevelWithHill:
        """Who is hidden, and where the players are: the first walks to the middle of the hill."""
        def __init__(self, probe):
            self.at = probe

        def carried(self, unit):
            return (1.0, hidden["shows"], [0, 0], [], (max(0.0, 9 - self.at.tick / 10.0), 0.0, 0.0))
    with replaced(feet=walking_sticks, player_at=lambda probe, pad=None: 0, Level=LevelWithHill):
        for setting, does, shows, wrong in (
                ({}, {}, 0.0, []), ({0x26: 1}, {}, 0.0, []), ({0x26: 1}, {0x26: 0}, 0.0, ["the hill's points"]),
                ({0x65: 1}, {}, 1.0, []), ({0x65: 1}, {}, 0.0, ["camouflage in the hill"]),
                ({}, {}, 1.0, ["camouflage in the hill"]), ({0x5b: 1}, {}, 0.0, []), ({0x5b: 1, 0x27: 1}, {}, 0.0, []),
                ({0x5b: 1}, {0x27: 1}, 0.0, ["the hill's points"])):
            values = {0x26: 0, 0x27: 0, 0x65: 0, 0x5b: 0, **setting}
            keeps = {**values, **does}
            game, lines, hidden["shows"] = PlayedGame(KING, values, teams=[0, 0] if values[0x5b] else None), [], shows
            game.put(game.ENGINE + OWN_AT + HILL_MIDDLE, "<4f", 0.0, 0.0, 0.0, 3.0)
            probe = Probe(None, game.names.get, lambda mem: None)
            probe.mem, probe.pad_line, probe.control = game, lambda text, pad=None: lines.append(
                text), lambda pad=None: (
                1, math.pi, 0.0)
            ticks, scores, steps, wait = [0, 0], [0, 0], stand_in_hill(probe, 9), lambda: True
            for tick in range(2000):
                probe.tick, probe.now, game.tick = tick, tick / 30.0, tick
                # (the second player has stood in the hill all the time)
                ticks = [ticks[0] + 1 if max(0.0, 9 - tick / 10.0) < 3 else 0, ticks[1] + 1]
                occupants = [i for i in (0, 1) if ticks[i]]
                teams = keeps[0x5b]
                if tick % 30 == 0 and (teams or not (keeps[0x26] and len(occupants) > 1)):
                    for i in occupants if keeps[0x27] or not teams else [max(occupants, key=lambda i: ticks[i])]:
                        scores[i] += 1
                        if teams and not keeps[0x27]:
                            ticks[i] = 1
                for i in (0, 1):
                    game.put(game.player(i) + PLAYER_INSIDE, "<h", ticks[i] % 30000)
                    game.put(game.ENGINE + SCORES + i * SCORE_SIZE, "<h", scores[i])
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
            assert probe.results and [w.split(",")[0] for w in measurement_faults(probe.results)] == wrong, (
                    setting, does, shows, probe.results)
            assert lines[-1] == "stick right 0 0", lines[-3:]


@check
def a_vehicle_driven_away_is_replaced_by_the_games_rule():
    """Check when {game drives N} expects a replacement vehicle.
    The time depends on the respawn delay, nearby players and how long the old vehicle sits abandoned.
    Also check how the runner reads a vehicle's starting place and seats from simulated memory.
    Compare the field offsets and replacement rules with the game's source."""
    for wait, begun, off, free, left, due in ((50, 300, True, 900, 0, 1800), (50, 300, True, 2400, 0, 2400),
                                              (25, 300, True, 900, 0, 1050), (50, 300, True, 900, 10, 1230),
                                              (50, 300, False, 900, 10, 1800), (-1, None, True, 900, 10, None),
                                              (50, None, True, 900, 10, 1230), (50, None, True, 900, 0, None)):
        assert comes_back(wait, begun, off, free, left) == due, (wait, begun, off, free, left)
    mem, names = FakeMemory(0x4000), {ENGINE: 0x10, SCENARIO: 0x14, OBJECTS: 0x18, MAP_GLOBALS: 0x1c}
    level = types.SimpleNamespace(mem=mem, at=names.get, objects=0x3000)
    level.object = lambda index: read_word(mem,
                                           level.objects + (index & 0xffff) * HEADER_SIZE + 8) if index != -1 else None
    mem.put(0x10, 0x100)
    mem.put(0x14, 0x1000)
    mem.put(0x1000 + PLACES, 3)
    mem.put(0x1000 + PLACES + 4, 0x2000)
    place, state = 0x2000 + 2 * PLACE_SIZE, 0x100 + STATES_AT + 2 * STATE_SIZE
    mem.put(place, 2, 1), mem.put(place + PLACE_LEFT, 40, 2), mem.put(place + PLACE_LEFT + 2, 1, 2)
    mem.data[place + PLACE_AT:place + PLACE_AT + 12] = struct.pack("<3f", 1.0, 2.0, 3.0)
    mem.put(state, 0x70005), mem.put(state + 4, 29, 2), mem.put(state + 6, 4, 2)
    mem.put(0x3000 + 5 * HEADER_SIZE, 7, 2)
    mem.put(0x3000 + 5 * HEADER_SIZE + 8, 0x3800)
    mem.put(0x3800 + OBJECT_CARRIER, 0x90006)
    one = Vehicle(level, 2)
    assert (one.remove_old_vehicle, one.abandonment_seconds, one.respawn_on_destruction,
            one.home, one.first, one.now()) == (
            True, 40, 1, (1.0, 2.0, 3.0), 0x70005, (0x70005, 29, 4))
    assert is_there(level, 0x70005) and not is_there(level, 0x80005) and not is_there(level, -1)
    assert sits_in(level, 0x70005) == 0x90006 and sits_in(level, -1) == -1 and seat_of(level, -1) is None
    mem.put(0x3000 + 6 * HEADER_SIZE + 8, 0x3a00)
    for at, seat in ((0x248, "driver"), (0x24c, "gunner"), (0x3fc, "passenger")):
        mem.put(0x3a00 + 0x248, 0x10001)
        mem.put(0x3a00 + 0x24c, 0x20002)
        mem.put(0x3a00 + at, 0x70005)
        assert seat_of(level, 0x70005) == seat, seat
    crew = read_file(os.path.join(ROOT, "src", "actor_lifecycle.cpp"))
    for at, seat in ((0x248, "driver_index"), (0x24c, "gunner_index")):
        assert re.search(r"if \((\*\(long \*\)\(\w+ \+ 0x%x\)|\w+->%s) == actor->unit_index\)" % (at, seat), crew), seat
    code = read_file(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp"))
    code += read_file(os.path.join(ROOT, "include", "multiplayer_starting_weapons.h"))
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
    code = code[code.index("void __stdcall game_engine_update_map_items("):]
    body = " ".join(code[:code.index("\n}")].split())
    for words in ("distance_squared > k_vehicle_abandonment_distance_squared",
                  "distance_squared > k_item_moved_distance_squared",
                  "constants->vehicle_protection_radius", "globals_tag->data->constants",
                  "abandoned_time > placement->abandonment_seconds", "switch (placement->respawn_condition)",
                  "&placement->position", "(placement->flags & k_placement_destroy_previous)",
                  "case _respawn_rate_half_time: delay >>= 1;"):
        assert words in body, words


@check
def a_tie_is_nobodys_and_settled_only_by_its_setting():
    """Check how a tie affects round wins and final standings.
    In a game that requires a set number of wins, a tie for first place gives nobody a win.
    Another round must follow. Check the final standings against the game's ranking criteria
    with and without the tiebreaker setting 0xc."""
    code = read_file(os.path.join(ROOT, "src", "game_engine_standings.cpp"))
    criteria = {name: int(number, 0) for name, number in re.findall(r"(_rank_\w+) = (0x[\da-f]+|\d+)", code)}
    lists = []
    for name in ("g_game_engine_final_criteria_table", "g_game_engine_tiebreaker_criteria_table"):
        names = re.search(r"const byte %s\[\] =\s*\{([^}]*)\}" % name, code).group(1).split(",")
        lists.append([criteria[x.strip()] for x in names])
        assert lists[-1].pop() == 0xff
    # (the settled list adds kills, deaths and assists for teams and players)
    assert lists[0] == [0, 2, 3, 10, 12, 14, 18, 4, 6]
    assert lists[1][-3:] == [7, 8, 9] and [x for x in lists[1] if x not in lists[0]] == [15, 16, 17, 7, 8, 9], lists
    assert "CHECK_OFFSET(s_multiplayer_match_state, score_view, 0x%x)" % SCORE_TABLE in read_file(
            os.path.join(ROOT, "include", "globals.h"))
    assert (SCORES - SCORE_TABLE, SCORES + WINS - SCORE_TABLE) == (2 * 2, 9 * 2)      # (words 2 and 9 of a row)
    even, dead = [0] * SCORE_WORDS, [0] * SCORE_WORDS
    dead[5] = 1
    assert standings([even, dead], 0) == [0, 0] and standings([even, dead], 1) == [0, 1]
    assert standings([dead, even, even], 1) == [2, 0, 0]
    for column in (2, 3, 4, 8, 9):
        ahead = even.copy()
        ahead[column] = 1
        assert standings([even, ahead], 1) == [1, 0]
        assert standings([even, ahead], 0) == ([0, 0] if column in (4, 8) else [1, 0])
    for settled, shown, right in ((0, [0, 0], True), (0, [0, 1], False), (1, [1, 0], True), (1, [0, 0], False)):
        game = PlayedGame(SLAYER, {TIME_LIMIT: 50, 0xc: settled})
        for n in (5, 6):        # (a life lost, by the player's own doing: what the game counts there)
            game.put(game.ENGINE + SCORE_TABLE + SCORE_SIZE + 2 * n, "<h", 1)
        game.run(50)
        game.over()
        assert judge_standings(game.seen.games[-1], shown)[3] == right, (settled, shown)

    def played(won, more=True):
        """Play a simulated game whose first round ends in a tie and return the faults that judge_end reports.
        WON credits the first player with the tied round. MORE lets play continue until that player has enough wins."""
        game = PlayedGame(SLAYER, {TIME_LIMIT: 50, ROUND_FORMAT: 4, 0x2: 1})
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
    as host or guest. The wait ends after two minutes."""
    shared = {}
    probes = [Probe(None, None, None, shared=shared) for _ in range(2)]
    rows = [(0, 0, 3, 1), (1, 1, 2, 0)]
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


def read_shared_rules():
    """Return the shared engine rules with whitespace collapsed for matching across lines."""
    return " ".join(read_file(os.path.join(ROOT, "src", "game_engine_shared_rules.cpp")).split())


@check
def a_guests_game_ends_by_what_a_guest_keeps():
    """Check that a guest can judge the game's end, clock and respawn wait from the data it receives.
    Only the host keeps the requested round state and the tick of a death.
    game_engine_update_round_clock checks the requested state only on a copy that is not a guest."""
    source = read_shared_rules()
    assert "_simulation_distributed_client = %d," % GUEST in read_file(os.path.join(ROOT, "include", "game_loop.h"))
    assert "_match_round_active = 1," in read_file(os.path.join(ROOT, "include", "game_engine_shared_rules.h"))
    assert ("if (first_mode == _simulation_distributed_client || "
            "globals->requested_round_state == _match_round_active)" in source)
    for guest in (False, True):
        game = PlayedGame(SLAYER, {0x2: 1}, guest=guest)
        game.run(8)
        game.dies(1)
        game.run(7)
        game.dies(1, scorer=0)
        game.over()
        assert game.wrongs("score") == [], (guest, judge_end(game.seen.games[-1], "score"))
        assert game.wrongs("time") and game.wrongs("menu")
        waits = [d for d in game.seen.games[-1]["deaths"] if d["back"] is not None]
        assert len(waits) == 1 and abs(waits[0]["back"] - waits[0]["tick"] - 150) <= 6, waits
        game = PlayedGame(SLAYER, {TIME_LIMIT: 40}, guest=guest)
        game.run(40)
        game.over()
        assert game.wrongs("time") == [] and game.wrongs("menu"), judge_end(game.seen.games[-1], "time")
        game = PlayedGame(SLAYER, {TIME_LIMIT: 40}, guest=guest)
        game.run(12)                    # (the host's pause screen ends it: no round is over)
        game.put(game.OPTIONS + FINISH_FLAG, "<B", 1)
        game.run(0.2)
        assert game.wrongs("menu") == [] and game.wrongs("time"), judge_end(game.seen.games[-1], "menu")
        # (a guest that comes in with 29 of the 40 seconds left sees those; a host's round has them all)
        game = PlayedGame(SLAYER, {TIME_LIMIT: 40}, guest=guest, wrong={TIME_LIMIT: 29})
        game.run(29)
        game.over()
        assert game.wrongs("time") == ([] if guest else ["the clock"]), judge_end(game.seen.games[-1], "time")
        # (the clock of a slow host is behind a guest's own ticks, and ahead of a slow guest's; a host's own is neither)
        for before, after, right in ((20, 9, guest), (20, -9, guest)):
            game = PlayedGame(SLAYER, {TIME_LIMIT: 40}, guest=guest)
            game.run(before)
            for _ in range(max(after, 0) * 30):     # (the clock stands still)
                game.tick += 1
                game.seen.look(game, game.tick)
            game.began += after * 30
            game.run(40 + min(after, 0) - before)
            game.over()
            assert game.wrongs("time") == ([] if right else ["the clock"]), (guest, after,
                                                                             judge_end(game.seen.games[-1], "time"))


@check
def a_measurement_waits_for_its_game():
    """A step that measures a player can come while the lobby still counts down: it waits for the game and a living
    player, and says after two minutes that none came."""
    for comes, late in ((True, 40.0), (False, 125.0)):
        game = PlayedGame(SLAYER, {})
        for i in (0, 1):
            game.put(game.player(i) + PLAYER_UNIT, "<i", -1)
        probe = Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.now, probe.tick = game, 0.0, 100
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
    earlier = PlayedGame(SLAYER, {0x10: 1})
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
        game = PlayedGame(SLAYER, {TIME_LIMIT: 20, ROUND_FORMAT: 1 if rounds > 1 else 0, 0x2: 5}, 1, wrong=wrong)
        for n in range(rounds):
            if n:
                game.round(n)
            game.run(seconds)
            game.over(n == rounds - 1)
        return game
    single, double = timed(), timed(rounds=2)
    assert single.wrongs("time") == [] and double.wrongs("time") == []
    assert timed({TIME_LIMIT: 12}, 12).wrongs("time") == ["the clock"]
    assert single.wrongs("score") == ["the end"] and single.wrongs("menu") == ["the end"]
    for value, stays, right in ((0, True, True), (0, False, False), (1, False, True), (1, True, False)):
        game = PlayedGame(SLAYER, {TIME_LIMIT: 20, ROUND_FORMAT: 1, 0xb: value}, 1)
        for n in range(2):
            if n:
                game.look_as_it_changes(n)
                game.round(n)
            for i in range(12):
                game.put(game.ENGINE + STATES_AT + i * STATE_SIZE, "<i", 0x90000 + i + (0 if stays else n << 16))
            game.run(20)
            game.over(n)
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
    """Check the points, lives and respawn delay after each death."""
    def fought(wrong=None, own=False, lives=0):
        game = PlayedGame(SLAYER, {0x2: 1, LIVES: lives}, wrong=wrong)
        game.run(2)
        game.dies(1, own, None)
        game.run(12)
        if not lives:
            game.dies(1, own, 0)
        game.over()
        return game
    level = fought()
    assert level.wrongs("score") == [] and fought(own=True).wrongs("score") == []
    for one, any_death, score, right in ((0, 0, 0, True), (1, 0, -1, True), (1, 1, -2, True), (0, 1, 0, False),
                                         (1, 1, -4, True), (1, 1, -6, False)):
        game = PlayedGame(SLAYER, {0x2: 0, 0x1d: one, 0x1e: any_death, LIVES: 2})
        game.run(2)
        game.dies(1, True, None)
        game.put(game.ENGINE + SCORES + SCORE_SIZE, "<h", score)
        game.run(12)
        game.over()
        wrong = game.wrongs("menu")
        assert wrong == ([] if right else ["points for one's own death"]), (one, any_death, wrong)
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
    # Ending it from the pause screen counts as "menu". For "left", a team must leave during play.
    for sides, asked, right in (((0, 0), "menu", True), ((0, 0), "left", False), ((0, 1), "menu", True)):
        game = PlayedGame(SLAYER, {TIME_LIMIT: 300, 0x5b: 1}, teams=sides)
        game.run(5)
        game.over()
        wrong = game.wrongs(asked)
        assert wrong == ([] if right else ["the end"]), (sides, asked, wrong)
    for way, shown, right in ((0, 4, True), (0, 3, False), (1, 1, True), (2, 3, True), (2, 4, False)):
        game = PlayedGame(SLAYER, {TIME_LIMIT: 20, 0x5b: 1, 0x17: way}, teams=(1, 1))
        for i, score in enumerate((3, 1)):
            game.put(game.ENGINE + SCORES + i * SCORE_SIZE, "<h", score)
        game.put(game.ENGINE + TEAM_SCORES + TEAM_SCORE_SIZE, "<h", shown)
        game.run(20)
        game.over()
        wrong = game.wrongs("time")
        assert wrong == ([] if right else ["team scoring"]), (way, shown, wrong)


def check_hill_timing():
    """Compare the observed hill moves with the configured interval."""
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
    game = PlayedGame(SLAYER, {0x5b: 1, TEAM_RESPAWN: 0}, 3, teams=(0, 0, 0))
    for player in (2, 0, 1):
        game.dies(player)
    wait = game.waits[2]
    assert game.waits == {2: wait, 0: wait, 1: wait}, game.waits
    game.most = 2
    game.run(wait / TICKS)
    assert game.waits == {1: wait}, game.waits


@check
def the_last_reading_counts_until_respawn_or_game_end():
    """A place free on the only reading stays free until the wait ends."""
    players = [(0, 0, False), (0, 1, False)]
    game = {"alive": [(0, 0, players)], "over": 200}
    for back, right in ((100, True), (0, False), (None, False)):
        death = {"player": 0, "team": 0, "tick": 0, "asked": 100, "back": back}
        # Both died together. Player 0 has first claim on the only place.
        other = dict(death, player=1, back=None)
        verdict, = judge_active(game, [death, other], {0x5a: 1}, False)
        assert verdict[-1] == right, verdict


@check
def who_may_come_back_and_when_is_held_to_the_variant():
    """Check when teammates can respawn and how many can play at once.
    Setting 0x19 lets players return with the first teammate, in waves or independently.
    Settings 0x5a and 0x6f control the player limit and team balance.
    Compare the rules with the game's source and simulate games that follow or break them."""
    shared = read_shared_rules()
    assert "if (game_engine_is_team_variant()) mode = g_current_game->team_respawn_mode;" in shared
    assert "CHECK_OFFSET(s_current_game, team_respawn_mode, 0x%x);" % (
        VARIANT_AT + FIELDS[TEAM_RESPAWN][1]) in read_file(os.path.join(ROOT, "include", "globals.h"))
    assert "long next = (now / interval + 1) * interval; while (next < now + delay) next += interval;" in shared
    code = " ".join(read_file(os.path.join(ROOT, "src", "game_engine_respawn_rules.cpp")).split())
    assert ("0x%x" % (VARIANT_AT + FIELDS[0x5a][1]) == "0x1b4"
            and "g_current_game->living_player_limit > living_count" in code)
    assert "_variant_respawn_balance_bit = %d" % FIELDS[0x6f][2] in read_file(
        os.path.join(ROOT, "include", "game_variant_validation.h"))
    assert "g_current_game->rule_flags >> _variant_respawn_balance_bit) & 1)" in code
    assert "k_minimum_team_places = 2 " in code
    assert "if (minimum <= k_minimum_team_places) minimum = k_minimum_team_places;" in code

    def together(way, does=None):
        variant = {0x5b: 1, TEAM_RESPAWN: way, RESPAWN_DELAY: 15, SUICIDE_PENALTY: 0, TIME_LIMIT: 300}
        game = PlayedGame(SLAYER, variant, 4, teams=(0, 0, 0, 1), wrong=does)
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
    even = {0x5b: 1, TEAM_RESPAWN: 2, 0x6f: 1}
    for variant, teams, side, most, hurries, right in (
            ({0x5a: 2}, alone, (0,) * 4, 2, False, True), ({0x5a: 2}, alone, (0,) * 4, 0, False, False),
            ({0x5a: 2}, alone, (0,) * 4, 2, True, False), ({0x5a: 3}, alone, (0,) * 4, 2, False, False),
            (even, sides, sides, 2, False, True), (even, sides, sides, 0, False, False),
            ({0x5b: 1, TEAM_RESPAWN: 2}, sides, sides, 0, False, True)):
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
