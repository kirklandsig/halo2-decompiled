"""These checks simulate players walking, firing, striking and dying.
Start at a_player_is_held_to_its_speed_and_rounds for speed and ammunition.
See a_strikes_points_go_by_the_settings for scoring and a_walker_takes_the_way_another_found for shared routes."""
import math
import random
import re
import types
from typing import NamedTuple

from measures.carrying import run_ahead
from measures.fights import (
    FightForHits, FightForLives, end_own_lives, fire_rounds, points_of_a_strike, strike_for_points)
from measures.game import (
    JUGGERNAUT, KING, ODDBALL, OWN_AT, PLAYER_INSIDE, REQUESTED_ROUND_STATE, ROUNDS_AT, SCORES, SCORE_SIZE, SLAYER,
    THINGS, UNIT_PLACE, Level, read_game, trait_of)
from measures.layout import (
    HEADER_SIZE, MAP_NAME, OBJECTS, PLAYER_UNIT, POOL_MAXIMUM, PROBE_MOST, UNIT_GRENADES, UNIT_LIFE, UNIT_WEAPONS)
from measures.level_things import level_census
from measures.probe import Probe
from measures.variant import FIELDS, VARIANT_AT
from measures.walking import Ground, Walker, explore, ground_of, random_turn
from measures.words import measurement_faults
from runner.gamepads import BUTTONS
from runner.source_numbers import source_in_numbers
from tests.common import bit_place, check, replaced
from tests.made_up import RESPAWN_DELAY, ROUND_FORMAT, PlayedGame, walking_sticks


class MadeUpPlayer(NamedTuple):
    """The player's speed relative to the first run, reload rules and timing of position readings."""
    quick: float = 1.0
    spends: bool = True     # Reloading draws rounds from the reserve.
    free: bool = False      # The weapon can reload with an empty reserve.
    late: int = 0           # Ticks elapsed before every other reading.
    old: int = 0            # Age in ticks of one stale position.


def arm_player(game):
    """Give the first player a weapon and return the addresses of the unit and weapon."""
    unit, weapon = 0x7000, 0x7400
    game.install_objects((game.FIRST_UNIT, unit), (0x12, weapon))
    game.put(unit + UNIT_WEAPONS, "<4i", 0x12, -1, -1, -1)
    game.put(game.ENGINE + OWN_AT, "<H", 1)
    return unit, weapon


@check
def the_census_and_ammunition_include_the_last_weapon_slot():
    """Read a unit with two empty slots, then one too short to give a full inventory."""
    game = PlayedGame(SLAYER, {})
    unit, weapon = arm_player(game)
    probe = Probe(None, game.names.get, None)
    probe.mem, probe.control = game, lambda: (0x70010,)
    level = Level(probe)
    assert level.object(0x70010) == unit and level.object(-1) is None
    game.put(0x120 + POOL_MAXIMUM, "<I", 20)
    game.put(unit + UNIT_LIFE, "<2f", 0.75, 0.25)
    game.put(unit + UNIT_GRENADES, "<BB", 2, 1)
    game.put(unit + UNIT_WEAPONS, "<4i", 0x12, -1, -1, 0x13)
    for i, at, tag in ((0x12, weapon, 11), (0x13, weapon + 0x400, 13)):
        game.put(level.objects + i * HEADER_SIZE + 3, "<B4xI", 2, at)
        game.put(at, "<I", 0xe0000000 | tag)
        game.put(at + ROUNDS_AT, "<hh", tag, 2)
    census = level_census(probe)
    assert census["life"] == [0.75, 0.25] and census["grenades"] == [2, 1], census
    assert census["carried"] == level.carried(0x10)[3] == [11, 13]
    assert level.rounds(0x10) == (24, 4)
    game.put(level.objects + 0x10 * HEADER_SIZE + 8, "<I", game.SIZE - UNIT_GRENADES)
    assert set(level_census(probe)) == {"weapons", "vehicles", "equipment"}
    assert level.rounds(-1) == (0, 0) and level.carried(-1) is None


def faults_of_a_run(verb, engine, variant, player, kept=None):
    """Return the faults that {game runs 8} or {game fires 20} finds for this player."""
    game = PlayedGame(engine, {0x46: 0, 0x60: 1} | variant)
    unit, weapon = arm_player(game)
    rounds, lines, place = [90, 20], [], 0.0
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem, probe.tick, probe.pad_line, probe.kept = game, 0, lines.append, {} if kept is None else kept
    steps = {"runs": run_ahead, "fires": fire_rounds}[verb](probe, 8 if verb == "runs" else 20)
    wait, tick_offset = lambda: True, 0
    if player.late:
        probe.clock = lambda: probe.tick + tick_offset
    for tick in range(2000):
        probe.tick = tick
        down = {line.split()[0] for line in lines[-1:]} if verb == "runs" else set(lines[-1:])
        game.put(weapon + ROUNDS_AT, "<2h", *rounds)
        tick_offset = player.late * (tick // 10 % 2) - player.old * (tick == 40)
        game.put(unit + UNIT_PLACE, "<3f", place + tick_offset * player.quick * 2.25 / 30, 0.0, 0.0)
        if wait():
            try:
                wait = next(steps)
            except StopIteration:
                break
        place += player.quick * 2.25 / 30
        if any(line.startswith("down") for line in down) and tick % 3 == 0:
            rounds[1] -= rounds[1] > 0
            if not rounds[1] and (rounds[0] or player.free):
                rounds = [max(rounds[0] - 30 * player.spends, 0), 20]
    assert probe.results and "stick left 0 0" in lines or verb == "fires" and lines[-1].startswith("up"), lines
    return measurement_faults(probe.results)


def reloads_follow_the_ammunition_setting():
    """Check that only a juggernaut with setting 0x46 can reload with an empty reserve."""
    for variant, engine, spends, free, right in (
            ({}, ODDBALL, True, False, True), ({}, ODDBALL, False, False, False),
            ({}, JUGGERNAUT, True, False, True), ({}, JUGGERNAUT, False, False, False),
            ({0x46: 1}, JUGGERNAUT, True, True, True), ({0x46: 1}, JUGGERNAUT, True, False, False)):
        player = MadeUpPlayer(spends=spends, free=free)
        wrong = faults_of_a_run("fires", engine, variant, player)
        assert (not wrong) == right, (variant, engine, spends, free, wrong)


def a_juggernauts_speed_is_measured_against_the_first_run():
    """Check the speed multiplier even when a position reading is late or stale."""
    kept = {}
    for engine, speed, quick, reading, right in (
            (ODDBALL, 1, 1.0, {}, True), (JUGGERNAUT, 2, 1.5, {}, True),
            (JUGGERNAUT, 0, 0.75, {}, True), (JUGGERNAUT, 1, 1.0, {}, True),
            (JUGGERNAUT, 2, 1.0, {}, False), (JUGGERNAUT, 0, 1.5, {}, False),
            (ODDBALL, 1, 1.0, {"late": 3}, True), (JUGGERNAUT, 2, 1.5, {"late": 3}, True),
            (ODDBALL, 1, 1.0, {"old": 2}, True), (JUGGERNAUT, 2, 1.5, {"old": 2}, True)):
        player = MadeUpPlayer(quick, **reading)
        wrong = faults_of_a_run("runs", engine, {0x60: speed}, player, kept)
        assert (not wrong) == right, (engine, speed, quick, reading, wrong)


@check
def a_player_is_held_to_its_speed_and_rounds():
    """Check the player's ammunition and running speed against the variant settings."""
    with replaced(feet=walking_sticks, player_at=lambda probe: 0):
        reloads_follow_the_ammunition_setting()
        a_juggernauts_speed_is_measured_against_the_first_run()


def faults_of_a_shot(kept, takes, variant={}, carrier=None, wall=False):
    """Return the faults that {game hits 6} reports as the other player approaches from ahead.
    CARRIER is the player holding the ball, or None for a game without a ball.
    Player 0 strikes instead of firing when carrying the ball. Each hit takes TAKES from the other player's shields.
    A WALL blocks hits until player 0 turns away once."""
    engine = SLAYER if carrier is None else ODDBALL
    game = PlayedGame(engine, {0x68: 0, 0x69: 0, 0x2c: 1, 0x66: 0} | variant)
    if carrier is not None:
        game.put(game.ENGINE + THINGS, "<Iihxxii", 1, 0x12, -1, game.FIRST_UNIT + carrier, 0x710000 + carrier)
    units, shield, lines = (0x7000, 0x7400), 3.0, []
    game.install_unarmed_players(*units)
    for i, unit in enumerate(units):
        game.put(unit + UNIT_PLACE, "<3f", 5.0 * i, 0.0, 0.0)
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem, probe.tick, probe.kept = game, 0, kept
    walked = set()

    def pad_line(text, pad=None):
        lines.append(text)
        if text.startswith("stick") and not text.endswith(" 0 0"):
            walked.add(pad)
        if not pad and re.match(r"stick right -?(0\.[4-9]|1)", text):
            away.append(probe.tick)
    away = []
    probe.pad_line = pad_line
    probe.control = lambda pad=None: (game.FIRST_UNIT, 0.0, 0.0, 0.0, 0.0, False)
    steps, wait, fired = FightForHits(probe, 6).run(), lambda: True, 0
    for tick in range(1500):
        probe.tick, probe.now = tick, tick / 30.0
        far = max(5.0 - tick / 60.0, 1.0 if carrier == 0 else 1.5)       # (the two come together)
        game.put(units[1] + UNIT_PLACE, "<3f", far, 0.0, 0.0)
        presses = sum(line.startswith("down") if carrier != 0 else line == "tap %s" % BUTTONS[4]
                      for line in lines)
        assert carrier != 0 or not any(line.startswith("down") for line in lines), lines
        assert not presses or far < 3, far
        shield, fired = shield - (0 if wall and not away else takes) * (presses - fired), presses
        game.put(units[1] + UNIT_LIFE, "<ff", 1.0, shield)
        if wait():
            try:
                wait = next(steps)
            except StopIteration:
                break
    assert (carrier == 0 or bool(away) == wall) and (1 in walked) == (carrier != 1), (away, walked)
    return measurement_faults(probe.results)


@check
def a_shot_takes_what_the_settings_say():
    """{game hits N} on a made-up game: a shot takes 1.5 times as much with setting 0x68 and half as much with 0x69; a
    carrier's strikes and what it takes itself go by its type's settings."""
    with replaced(feet=walking_sticks, player_at=lambda probe: 0):
        kept = {}
        # (a measurement in which nothing came through goes wrong itself, and is no measure for the next)
        with replaced(PROBE_MOST=45.0):
            assert faults_of_a_shot(kept, 0.0, wall=True) and "a shot" not in kept, kept
        assert not faults_of_a_shot(kept, 0.08) and not faults_of_a_shot(kept, 0.08, wall=True), kept
        # (a carrier takes half as much with its type's setting, and its strikes take 1.5 times as much with the harm
        # at 0)
        for takes, variant, carrier, right in (
                (0.12, {0x68: 1}, None, True), (0.04, {0x69: 1}, None, True), (0.06, {0x68: 1, 0x69: 1}, None, True),
                (0.08, {0x68: 1}, None, False), (0.08, {0x69: 1}, None, False), (0.04, {0x66: 1}, 1, True),
                (0.08, {0x66: 1}, 1, False), (0.08, {0x2c: 0}, 1, True), (0.04, {}, 1, False),
                (0.3, {0x2c: 0}, 0, True), (0.2, {}, 0, True), (0.3, {}, 0, False)):
            wrong = faults_of_a_shot(kept, takes, variant, carrier)
            assert (not wrong) == right, (takes, variant, carrier, wrong)


@check
def a_strikes_points_go_by_the_settings():
    """Check the minimum and maximum points for a kill in {game strikes N} and {game spites N}.
    In Slayer, test setting 0x1c on and off for victims who lead, share the lead or trail.
    In Juggernaut, check the score when the killer, the victim or a third player is the juggernaut."""
    for on, points, killer, victim, wants in ((0, {0: 0, 1: 0}, 0, 1, (1, 1)), (1, {0: 0, 1: 0}, 0, 1, (2, 2)),
                                              (1, {0: 2, 1: 0}, 1, 0, (3, 3)), (1, {0: 1, 1: 0}, 1, 0, (2, 3)),
                                              (1, {0: 4, 1: 0, 2: 1}, 1, 2, (2, 2)), (0, {0: 4, 1: 0}, 1, 0, (1, 1))):
        assert points_of_a_strike({0x1c: on}, SLAYER, points, [], killer, victim) == wants, (on, points)
    for on, ones, wants in ((1, [2], (-1, -1)), (0, [2], (0, 0)), (1, [0], (1, 1)), (1, [1], (0, 0))):
        assert points_of_a_strike({0x44: on}, JUGGERNAUT, {0: 0, 1: 0, 2: 0}, ones, 0, 1) == wants, (on, ones)
    assert [FIELDS[n] for n in (0x1c, 0x44)] == [("bit", 0xf0, 0), ("bit", 0xf0, 3)]
    code = source_in_numbers("src/game_engine_defaults.cpp")
    code = code[code.index("void c_kill_scoring_engine::on_player_kill("):][:1200]
    assert re.search(r"if \(options\(\)->engine_flags & 1\)\s*\{\s*long bonus_points = 0;\s*"
                     r"if \(award != -1 && award >= 0 && award <= 14\)\s*bonus_points = 1;", code)
    assert re.search(r"if \(victim_rank / 2 == 0\)\s*bonus_points\+\+;", code)
    costs = re.search(r"->(\w+)\.(\w+) && killer != -1 && [^{]*\{\s*game_engine_add_player_score\(-1, killer\);",
                      source_in_numbers("src/juggernaut.cpp"))
    assert costs and bit_place("include/globals.h", *costs.groups()) == FIELDS[0x44][2]


def propose_step(yaw, at, sticks):
    """Turn for one tick and return the new heading and position before any collision."""
    yaw -= math.radians(sticks["right"][0] * 8)
    distance = sticks["left"][1] * 0.09
    return yaw, [at[0] + distance * math.cos(yaw), at[1] + distance * math.sin(yaw)]


@check
def a_strike_is_judged_by_who_had_the_role():
    """{game strikes N} and {game spites N} in a made-up game of three on one screen, whose rules are the source's or
    give points they should not: the leader is the one a strike goes to; a juggernaut that the game draws only after the
    step began is not the one who strikes, nor the one who is struck."""

    def play(step, engine, variant, points, drawn, wrong=0):
        """Plays a simulated strike step and returns the players struck, the faults and the measurements.
        DRAWN is the tick at which the first player becomes the juggernaut. WRONG adds extra points for each kill."""
        game = PlayedGame(engine, {ROUND_FORMAT: 0, RESPAWN_DELAY: 5}, players=3)
        at, yaw = [[0.0, 0.0], [5.0, 0.0], [0.0, 6.0]], [0.0] * 3
        raw = game.OPTIONS + VARIANT_AT
        for setting, value in variant.items():
            game.put(raw + FIELDS[setting][1], "<I", bool(value) << FIELDS[setting][2])
        sticks, score, struck = [{"left": (0.0, 0.0), "right": (0.0, 0.0)} for _ in at], list(points), []
        probe = Probe(None, game.names.get, lambda mem: None)

        def line(text, pad=None):
            words, pad = text.split(), probe.pad if pad is None else pad
            if words[0] == "stick":
                sticks[pad][words[1]] = (float(words[2]), float(words[3]))
            elif words == ["tap", BUTTONS[4]]:
                others = [i for i in range(3) if i != pad and i not in struck and math.dist(at[i], at[pad]) < 1.3]
                if others:
                    victim = min(others, key=lambda i: math.dist(at[i], at[pad]))
                    ones = [0] if engine == JUGGERNAUT and probe.tick >= drawn else []
                    score[pad] += (points_of_a_strike({**{0x1c: 0, 0x44: 0}, **variant}, engine, dict(enumerate(score)),
                                                      ones, pad, victim)[0] +
                                   wrong)
                    struck.append(victim)
        probe.mem, probe.pad_line, probe.control = game, line, lambda pad=None: (
            1, yaw[probe.pad if pad is None else pad], 0.0)
        level = types.SimpleNamespace(carried=lambda unit: (1.0, 0.0, [0, 0], [],
                                                            (*at[unit - game.FIRST_UNIT], 0.0)),
                                      harmed=lambda unit: False)
        steps, wait = None, lambda: True
        with replaced(Level=lambda probe: level, player_at=lambda probe, pad=None: probe.pad if pad is None else pad,
                      feet=walking_sticks):
            for tick in range(6000):
                probe.tick, probe.now = tick, tick / 30.0
                for i in range(3):
                    yaw[i], at[i] = propose_step(yaw[i], at[i], sticks[i])
                    game.put(game.ENGINE + SCORES + i * SCORE_SIZE, "<h", score[i])
                    game.put(game.player(i) + PLAYER_UNIT, "<i", -1 if i in struck else game.FIRST_UNIT + i)
                game.put(game.ENGINE + OWN_AT, "<H", int(tick >= drawn))
                steps = steps or step(probe, 1)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
        return struck, [w.split(",")[0] for w in measurement_faults(probe.results)], probe.results
    spites = lambda probe, times: strike_for_points(probe, times, True)
    for step, engine, variant, points, drawn, wrong, struck, wants in (
            (strike_for_points, SLAYER, {0x1c: 1}, (0, 0, 0), 0, 0, None, []),
            (strike_for_points, SLAYER, {0x1c: 1}, (0, 0, 3), 0, 0, [2], []),
            (strike_for_points, SLAYER, {0x1c: 0}, (0, 3, 0), 0, 0, [1], []),
            (strike_for_points, SLAYER, {0x1c: 0}, (0, 3, 0), 0, 1, [1], ["the points"]),
            (spites, JUGGERNAUT, {0x44: 1}, (0, 0, 0), 60, 0, [2], []),
            (spites, JUGGERNAUT, {0x44: 0}, (0, 0, 0), 60, 0, [2], []),
            (spites, JUGGERNAUT, {0x44: 0}, (0, 0, 0), 60, 1, [2], ["the points"])):
        took, found, results = play(step, engine, variant, points, drawn, wrong)
        assert found == wants and len(took) == 1 and struck in (None, took), (
                engine, variant, points, wrong, took, results)


def check_ledges_and_jumps():
    """Check that routes allow drops only downhill and jumps only between takeoff and landing."""
    ground = Ground()
    for place in ((0.0, 0.0, 3.0), (0.6, 0.0, 3.0), (1.1, 0.0, 2.0), (1.6, 0.0, 1.0), (2.2, 0.0, 0.0),
                  (3.0, 0.0, 0.0), (3.9, 0.0, 0.4), (4.8, 0.0, 0.9)):
        ground.note(0, place)
    assert ground.route((0.0, 0.0, 3.0), (4.8, 0.0, 0.9)) and ground.route((4.8, 0.0, 0.9), (0.0, 0.0, 3.0)) is None
    assert ground.route((4.8, 0.0, 0.9), (2.2, 0.0, 0.0)) and ground.route((40.0, 0.0, 0.0), (0.0, 0.0, 3.0)) is None
    ground.note(0, (90.0, 0.0, 0.0))
    assert ground.route((4.0, 0.0, 0.4), (90.0, 0.0, 0.0)) is None        # (another life is no way)
    # (what is under a player in the air is no ground; where it comes down is)
    for place, leaps in (((90.0, 0.0, 0.5), True), ((90.4, 0.0, 1.3), True), ((91.2, 0.0, 1.6), True),
                         ((92.0, 0.0, 1.0), False)):
        ground.note(0, place, leaps)
    assert (len(ground.route((90.0, 0.0, 0.0), (92.0, 0.0, 1.0))) == 2
            and not any(0.4 < z < 0.9 or z > 1.2 for x, _, z in ground.places.values() if x > 80))


def check_mirrored_bases():
    """Check that a ramp at one base predicts a usable ramp at the opposite base."""
    ground = Ground()
    for i in range(20):
        ground.note(0, (100.0 + i * 0.5, 7.0, min(i * 0.25, 2.0)))
    ground.turned_round((100.0, 7.0, 0.0), (-40.0, 1.0, 1.0))
    way = [ground.places[c] for c in ground.route((-49.0, 1.0, 3.0), (-40.0, 1.0, 1.0))]
    assert (math.dist(way[-1], (-40.0, 1.0, 1.0)) < 1 and all(-50 < x < -39 and 0.5 < y < 1.5 for x, y, _ in way)
            and way[0][2] == 3.0), way
    # (and a player who comes there over other ground finds the way in)
    for i in range(10):
        ground.note(0, (-60.0 + i * 0.5, 2.0, 3.0))
    ground.last.clear()
    for i in range(8):
        ground.note(0, (-55.5 + i * 0.5, 2.6, 3.2))
    way = [ground.places[c] for c in ground.route((-50.5, 2.6, 3.2), (-40.0, 1.0, 1.0))]
    assert math.dist(way[-1], (-40.0, 1.0, 1.0)) < 1, way


def check_nearby_paths():
    """Check that nearby paths connect across level ground but stay separate across ledges and floors."""
    ground = Ground()
    for place in ((0.0, 0.0, 0.0), (0.7, 0.0, 0.0), (1.5, 0.0, 0.0)):
        ground.note(0, place)
    ground.note(1, (1.5, 1.0, 0.1))
    ground.note(1, (1.5, 2.0, 0.1))
    ground.note(2, (0.0, -0.9, 0.7))
    assert (ground.route((0.0, 0.0, 0.0), (1.5, 2.0, 0.1))
            and not any((0, -2, 0) in ways for ways in ground.ways.values()))
    # (who stands under a floor that is known does not start on it)
    ground = Ground()
    for i in range(12):
        ground.note(0, (i * 0.5, 0.0, 0.9))
        ground.note(1, (i * 0.5, 0.3, 0.0))
    route = ground.route((3.0, 0.1, 0.0), (0.0, 0.0, 0.9))
    assert not route or ground.places[route[0]][2] < 0.5


def check_map_isolation():
    """Check that returning to a map restores its own ground."""
    game = PlayedGame(SLAYER, {})
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem, one = game, []
    for name in (b"a", b"b", b"a"):
        game.put(game.OPTIONS + MAP_NAME, "8s", name)
        one.append(ground_of(probe))
    assert one[0] is one[2] is not one[1]


def record_gap(ground, gap):
    """Record a path through the wall at GAP and the approaches on both sides."""
    for i in range(int(2 * abs(gap)) + 1):
        ground.note(0, (-3.0, math.copysign(i * 0.5, gap), 0.0))
    for i in range(13):
        ground.note(0, (-3 + i * 0.5, gap, 0.0))
    for i in range(int(2 * abs(gap)) + 1):
        ground.note(0, (3.0, gap - math.copysign(i * 0.5, gap), 0.0))
    for i in range(30):
        ground.note(0, (3 + i * 0.5, 0.0, 0.0))
    for i in range(30):
        ground.note(1, (-3 - i * 0.5, 0.0, 0.0))
    ground.last.clear()


def check_wall_routes():
    """Check that a known opening saves time and a blocked one makes the walker seek another route."""
    took = {}
    for known, recorded, open_gaps in (("none", (), (14.0,)), ("one", (14.0,), (14.0,)),
                                       ("closed", (14.0, -20.0), (-20.0,))):
        probe = Probe(None, {}.get, lambda mem: None)
        at, yaw = [18.0, 0.0], math.pi
        sticks = {"left": (0.0, 0.0), "right": (0.0, 0.0)}

        def line(text, pad=None):
            words = text.split()
            if words[0] == "stick":
                sticks[words[1]] = float(words[2]), float(words[3])
        probe.pad_line = line
        probe.control = lambda pad=None: (1, yaw, 0.0)
        with replaced(feet=walking_sticks):
            probe.tick = 0
            first = Walker(probe, 0)
            for gap in recorded:
                record_gap(first.ground, gap)
            walker, there = Walker(probe, 1), (-18.0, 0.0, 0.0)
            for tick in range(20000):
                probe.tick, probe.now, mine = tick, tick / 30.0, (*at, 0.0)
                if math.dist(mine, there) < 1:
                    break
                if tick % 3 == 0:
                    walker.step(mine, walker.via(mine, there), 0.2)
                yaw, (x, y) = propose_step(yaw, at, sticks)
                crosses = (x > 0) != (at[0] > 0)
                if crosses and not any(abs(y - gap) < 1.5 for gap in open_gaps):
                    x = at[0]
                at = [x, y]
            took[known] = tick
    assert took["one"] < 1200 and took["closed"] < 3000 and took["one"] * 2 < took["none"], took


@check
def a_walker_takes_the_way_another_found():
    """Check which routes walkers can learn from one another and when they must find a new way."""
    check_ledges_and_jumps()
    check_mirrored_bases()
    check_nearby_paths()
    check_map_isolation()
    check_wall_routes()


@check
def a_shot_goes_by_who_fires_it_and_who_takes_it():
    """Checks which settings govern the damage a player deals and takes in {game hits N}.
    trait_of gives the hill's settings for a player in the hill, the juggernaut's for a juggernaut and none otherwise.
    The check also compares each game type's bonus bits with those its own code reads."""
    for engine, inside, ones, wants in ((KING, 5, 0, (0x29, 0x2a)), (KING, 0, 1, (None, None)),
                                        (JUGGERNAUT, 0, 1, (0x45, 0x6c)), (JUGGERNAUT, 5, 2, (None, None)),
                                        (SLAYER, 5, 1, (None, None))):
        game = PlayedGame(engine, {})
        game.put(game.player(0) + PLAYER_INSIDE, "<h", inside)
        game.put(game.ENGINE + OWN_AT, "<H", ones)
        assert trait_of(read_game(game, game.names.get), 0) == wants, (engine, inside, ones)
    # (the kinds of bonus: 1 camouflage, 2 more harm, 3 less harm taken)
    for file, name, settings in (("hill_and_territories", "c_hill_game_engine", {1: 0x65, 2: 0x29, 3: 0x2a}),
                                 ("juggernaut", "c_juggernaut_engine", {1: 0x48, 2: 0x45, 3: 0x6c})):
        body = source_in_numbers("src/%s.cpp" % file).split("bool %s::player_has_bonus(" % name)[1].split("\n}")[0]
        asks = re.findall(r"== (\d)\)\s*result = g_current_game->(\w+)\.(\w+);", body)
        places = dict((int(kind), bit_place("include/globals.h", record, bit)) for kind, record, bit in asks)
        assert places == dict((kind, FIELDS[n][2]) for kind, n in settings.items()), (file, asks, places)


@check
def a_kill_that_ends_its_round_is_counted():
    """{game kills 1} where the kill gives the round to the player who made it: on a slow machine the round is over, and
    the other alive again in the next, before a look sees the death. The round's score tells it, and the runner goes on
    into no further round. A round that is over with no point more for the player is no kill."""
    with replaced(feet=walking_sticks, player_at=lambda probe, pad=None: 0):
        for point, ends, right in ((1, 90, True), (0, 90, False), (1, None, False)):
            game, lines = PlayedGame(SLAYER, {ROUND_FORMAT: 4, 0x2: 1}), []
            game.install_objects()  # No target to approach or fire at.
            probe = Probe(None, game.names.get, lambda mem: None)
            probe.mem, probe.pad_line = game, lambda text, pad=None: lines.append(text)
            steps, wait, over = FightForLives(probe, 1).run(), lambda: True, None
            for tick in range(int(PROBE_MOST * 31)):
                probe.tick, probe.now = tick, tick / 30.0
                if tick == ends:
                    game.put(game.ENGINE + SCORES, "<h", point)
                    game.put(game.ENGINE + REQUESTED_ROUND_STATE, "<i", 2)
                if tick == (ends or 0) + 180 and ends:         # (the next round, with nobody's death seen)
                    game.put(game.ENGINE + SCORES, "<h", 0)
                    game.put(game.ENGINE + REQUESTED_ROUND_STATE, "<i", 1)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        over = tick
                        break
            assert over is not None and (not measurement_faults(probe.results)) == right, (
                    point, ends, over, probe.results)
            assert not right or over < ends + 180, over


@check
def a_player_ends_its_own_life_only_straight_down():
    """{game dies N} on a made-up player with two grenades a life: a grenade ends the life when it was thrown with the
    view straight down, as far as it goes. On a slope it rolls away, and the next is thrown somewhere else. A player
    whose grenades do nothing is given up as soon as they are gone, and one look that finds none ends nothing."""

    def dies(harm=True, turn=0.35, blinks=False, slope=False):
        game, view = PlayedGame(SLAYER, {}), [20.0]
        state = {"up": 0.0, "left": 2, "back": 0, "thrown": 0, "slope": slope, "walks": 0}
        unit = 0x7000
        game.install_unarmed_players(unit)

        def line(text, pad=None):
            words = text.split()
            if words[0] == "stick":
                state["up"] = float(words[3])
            elif words[0] == "down" and state["left"] and not state["back"]:
                state["left"] -= 1
                state["thrown"] += 1
                if harm and view[0] < -84 and not state["slope"]:
                    state["back"] = probe.tick + 150

        def walks(probe, done, most):
            state["walks"], state["slope"] = state["walks"] + 1, False
            yield probe.ticks(30)
        probe = Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.tick, probe.now, probe.pad_line = game, 0, 0.0, line
        probe.control = lambda pad=None: (
            -1 if state["back"] else game.FIRST_UNIT, 0.0, math.radians(view[0]), 0.0, 0.0, False)
        probe.seen = type("GamesSeen", (), {"own": [], "suicide": lambda self, player, tick: self.own.append(player)})()
        steps, wait = end_own_lives(probe, 2), lambda: True
        with replaced(explore=walks):
            for tick in range(6000):
                probe.tick, probe.now = tick, tick / 30.0
                view[0] = max(-85.0, view[0] + state["up"] * turn)
                if state["back"] and tick >= state["back"]:
                    state["back"], state["left"], view[0] = 0, 2, 20.0
                game.put(unit + UNIT_GRENADES, "<BB", 0 if blinks and tick % 4 else state["left"], 0)
                game.put(game.player(0) + PLAYER_UNIT, "<i", -1 if state["back"] else game.FIRST_UNIT)
                if wait():
                    try:
                        wait = next(steps)
                    except StopIteration:
                        break
        assert state["up"] == 0.0, "the look's stick is still held"
        return not measurement_faults(probe.results), state["thrown"], len(probe.seen.own), state["walks"], tick
    with replaced(feet=walking_sticks, player_at=lambda probe, pad=None: 0):
        for settings, expected in (({}, (True, 2, 2, 0)), ({"blinks": True}, (True, 2, 2, 0)),
                                   ({"slope": True}, (True, 3, 2, 1))):
            result = dies(**settings)
            assert result[:4] == expected, result
        result = dies(harm=False)
        assert result[:4] == (False, 2, 0, 2) and result[4] < 1500, result


@check
def a_walker_replans_only_past_two_units_and_centers_its_own_sticks():
    """A small goal adjustment keeps the progress record. Steering and stopping use the chosen gamepad."""
    lines = []
    probe = Probe(lines.append, None, None)
    probe.tick, probe.control = 0, lambda pad: (1, math.radians(5), 0.0)
    with replaced(feet=walking_sticks):
        walker = Walker(probe, 1)
    here, goal = (0, 0, 0), (8, 0, 0)
    walker.via(here, goal)
    walker.nearest_yet = 3
    walker.via(here, (10, 0, 0))
    assert walker.nearest_yet == 3
    walker.via(here, (10.1, 0, 0))
    assert walker.nearest_yet == math.inf
    walker.step(here, goal, 1)
    walker.stop()
    assert lines == ["+0 pad 2 stick right 0.40 0.00\n", "+0 pad 2 stick left 0 1\n",
                     "+0 pad 2 stick left 0 0\n", "+0 pad 2 stick right 0 0\n"], lines


@check
def a_walker_finds_its_way_round_a_wall():
    """A Walker brings a made-up player, whose view and feet follow the sticks, to a place behind a wall."""
    # The same pad must draw the same detours, including the side used at an edge.
    chance, expected = random.Random(1), random.Random(1)
    for _ in range(6):
        side = expected.choice((-1, 1))
        assert random_turn(chance) == (side * expected.uniform(40, 140), side)
    with replaced(feet=walking_sticks):
        for wide in (0.0, 3.0, 6.0):
            sticks, at, yaw = {"left": (0.0, 0.0), "right": (0.0, 0.0)}, [0.0, 0.0], [0.0]

            def line(text, pad=None):
                words = text.split()
                if words[0] == "stick":     # (a push of less than 0.3 does nothing)
                    sticks[words[1]] = tuple(x if abs(x) >= 0.3 else 0.0 for x in map(float, words[2:4]))
            probe = Probe(None, None, None)
            probe.tick, probe.pad_line, probe.control = 0, line, lambda pad=None: (1, yaw[0], 0.0, 0.0, 0.0, False)
            walker, there = Walker(probe, 0), (10.0, 0.0, 0.0)
            while probe.tick < 9000 and math.dist(at, there[:2]) > 1:
                walker.step((at[0], at[1], 0.0), there, 0.9)
                for _ in range(4):
                    probe.tick += 1
                    yaw[0] -= math.radians(5) * sticks["right"][0]
                    to = [at[0] + 0.07 * sticks["left"][1] * math.cos(yaw[0]),
                          at[1] + 0.07 * sticks["left"][1] * math.sin(yaw[0])]
                    if not (abs(to[1]) < wide and (at[0] < 5) != (to[0] < 5)):
                        at = to
            assert probe.tick < (400 if not wide else 9000), (wide, probe.tick, at)
            # near enough to stand still, it still turns to the place
            yaw[0], walker = math.radians(11), Walker(probe, 0)
            for _ in range(5):
                off = walker.step((9.0, 0.0, 0.0), there, 1.5)
                yaw[0] -= math.radians(20) * sticks["right"][0]
            assert abs(off) < 8 and sticks["left"] == (0.0, 0.0), (off, sticks)
            walker.stop()
            assert set(sticks.values()) == {(0.0, 0.0)}, sticks


@check
def a_walk_goes_on_past_edges_and_walls():
    """Checks that explore() finds the bridge after the player falls off the edge and releases both sticks on arrival.
    A fall puts the player back in the middle of the ground and resets the level's clock."""
    place = [0.0, 0.0, 0.0]
    does, falls, dead = {"left": (0.0, 0.0), "right": (0.0, 0.0)}, [], 0
    memory = PlayedGame(SLAYER, {})
    probe = Probe(None, memory.names.get, lambda mem: None)
    view = [0.0]

    def pad_line(text):
        words = text.split()
        if words[0] == "stick":
            does[words[1]] = float(words[2]), float(words[3])
    probe.mem, probe.now, probe.tick, probe.pad_line = memory, 0.0, 1000, pad_line
    probe.control = lambda pad=None: (-1 if dead else 7, view[0], 0.0, 0.0, 0.0, False)
    level = type("Ground", (), {"object": staticmethod(lambda index: 0x7000 if index != -1 else None)})
    with replaced(feet=walking_sticks, Level=lambda probe: level):
        for wait in explore(probe, lambda: place[0] < -11, 220.0):
            while not wait():
                probe.now, probe.tick = probe.now + 0.1, probe.tick + 3
                bridge = place[0] < 0 and abs(place[1]) < 3
                if dead:
                    dead -= 1
                    if not dead:
                        place[:], view[0], probe.tick = [0.0, 0.0, 0.0], 0.0, 1000
                elif max(abs(place[0]), abs(place[1])) > 8 and not bridge:
                    place[2] -= 1.5
                    if place[2] < -12:
                        falls.append(probe.now)
                        dead = 10
                else:
                    view[0] -= does["right"][0] * 0.25
                    ahead = does["left"][1] * 0.3
                    if not (3 < place[1] < 5 and abs(place[0]) < 2):          # (a wall that holds it)
                        place[0] += ahead * math.cos(view[0])
                    place[1] += ahead * math.sin(view[0]) * (
                        0 if 3 < place[1] < 3.5 and math.sin(view[0]) > 0 and abs(place[0]) < 2 else 1)
                memory.put(0x7000 + UNIT_PLACE, "<3f", *place)
    assert place[0] < -11 and falls and does == {"left": (0.0, 0.0), "right": (0.0, 0.0)}, (place, falls, does)
    print("    over the bridge after %.0f s and %d falls" % (probe.now, len(falls)))
