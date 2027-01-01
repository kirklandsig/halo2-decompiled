"""These checks simulate players walking, firing, striking and dying.
Start at a_player_is_held_to_its_speed_and_rounds for speed and ammunition.
See a_strikes_points_go_by_the_settings for scoring and a_walker_takes_the_way_another_found for shared routes."""
import math
import random
import re
import types
from typing import NamedTuple
from unittest.mock import patch

from measures.carrying import run_ahead
from measures.fights import (
    Fight, FightForHits, FightForLives, FightForPoints, end_own_lives, fire_rounds, points_of_a_strike,
    saw_required_reload, strike_for_spite)
from measures.game import (
    CARRIERS, HILL_HARMS, HILL_HIDES, HILL_RESISTS, JUGGERNAUT, JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS,
    KING, ODDBALL, OWN_AT, PLAYER_INSIDE, PLAYER_LOCAL, PLAYER_PAD, REQUESTED_ROUND_STATE, ROUNDS_AT,
    SCORES, SCORE_SIZE, SLAYER, THINGS, UNIT_PLACE, Carried, Level, read_game, trait_of)
from measures.gamepad import controlled_unit
from measures.layout import (
    ENGINE, MAP_NAME, OBJECTS, PLAYER_UNIT, PROBE_MOST, TICKS, UNIT_GRENADES, UNIT_LIFE, UNIT_WEAPONS)
from measures.level_things import OBJECT_ADDRESS_AT, header_offset, level_census
from measures.probe import ControlState, Probe
from measures.profile import MELEE
from measures.variant import FIELDS, VARIANT_AT
from measures.vehicles import OBJECT_KIND_AT
from measures.walking import Ground, Walker, explore, ground_of, random_turn
from measures.words import measurement_faults
from runner.gamepads import BUTTONS
from runner.screens import POOL_DATA, POOL_MAXIMUM
from runner.source_numbers import source_in_numbers
from tests.common import bit_place, check, replaced
from tests.made_up import (
    RESPAWN_DELAY, ROUND_ACTIVE, ROUND_FINISHED, ROUND_FORMAT, PlayedGame, advance_steps, walking_sticks)

# Variant setting numbers in measures/variant.py.
SLAYER_LIMIT, SLAYER_BONUS = 0x2, 0x1c
JUGGERNAUT_PENALTY = 0x44  # Lose a point when neither killer nor victim is the juggernaut.
JUGGERNAUT_AMMO, JUGGERNAUT_HIDES, JUGGERNAUT_SPEED = 0x46, 0x48, 0x60
EXTRA_DAMAGE, DAMAGE_RESISTANCE = 0x68, 0x69
BALL_HARMS, BALL_RESISTS = CARRIERS[ODDBALL].damage_dealt, CARRIERS[ODDBALL].damage_taken

RUN_SPEED = 2.25  # Distance per second at normal speed.
PITCH_PER_TICK = 0.35  # Degrees per tick with the look stick fully pressed.
FIRST_TO_TWO = 4  # ROUND_FORMAT for a game that ends after two wins by one side.
ROUND_CHANGE_TICKS = 180


class MadeUpPlayer(NamedTuple):
    """The player's speed relative to the first run, reload rules and timing of position readings."""
    quick: float = 1.0
    spends: bool = True     # Reloading draws rounds from the reserve.
    free: bool = False      # The weapon can reload with an empty reserve.
    late: int = 0           # Ticks elapsed before every other reading.
    old: int = 0            # Age in ticks of one stale position.


def arm_player(game):
    """Give the first player a weapon, make them the juggernaut and return the addresses of the unit and weapon.
    The runner reads the mask in every game type but uses the juggernaut's bit only in Juggernaut."""
    unit, weapon = 0x7000, 0x7400
    game.install_objects((game.FIRST_UNIT, unit), (0x12, weapon))
    game.put(unit + UNIT_WEAPONS, "<4i", 0x12, -1, -1, -1)
    game.put(game.ENGINE + OWN_AT, "<H", 1)
    return unit, weapon


@check
def the_controlled_unit_can_be_zero():
    """An unreadable control slot and a player without a unit both give -1. Unit zero is valid."""
    probe = Probe(None, None, None)
    probe.control = lambda: None
    assert controlled_unit(probe) == -1
    for unit in (-1, 0, 7):
        probe.control = lambda: ControlState(unit, 0.0, 0.0, 0.0, 0.0, False)
        assert controlled_unit(probe) == unit


@check
def a_census_needs_a_readable_object_pool():
    """A missing global, a null pool and a pool cut off after its count all give no census."""
    game = PlayedGame(SLAYER, {})
    probe = Probe(None, game.names.get, None)
    probe.mem = game
    assert level_census(probe) is None

    game.install_objects()
    probe = Probe(None, game.names.get, None)
    probe.mem = game
    game.put(game.names[OBJECTS], "<I", 0)
    assert level_census(probe) is None
    pool = game.SIZE - POOL_DATA
    game.put(game.names[OBJECTS], "<I", pool)
    game.put(pool + POOL_MAXIMUM, "<I", 1)
    assert level_census(probe) is None


@check
def the_census_and_ammunition_include_the_last_weapon_slot():
    """Check that level_census and Level.rounds count a weapon in the fourth slot, with two empty slots before it.
    Then put the unit so near the end of memory that its grenades cannot be read: the census leaves the player out."""
    assert (OBJECT_KIND_AT, OBJECT_ADDRESS_AT) == (3, 8)
    game = PlayedGame(SLAYER, {})
    unit, weapon = arm_player(game)
    probe = Probe(None, game.names.get, None)
    unit_handle = 0x70000 | game.FIRST_UNIT  # Only the low 16 bits select the object slot.
    probe.mem, probe.control = game, lambda: (unit_handle,)
    level = Level(probe)
    assert level.object(unit_handle) == unit and level.object(-1) is None
    game.put(0x120 + POOL_MAXIMUM, "<I", 20)        # (0x120: the object pool of install_objects)
    game.put(unit + UNIT_LIFE, "<2f", 0.75, 0.25)
    game.put(unit + UNIT_GRENADES, "<BB", 2, 1)
    game.put(unit + UNIT_WEAPONS, "<4i", 0x12, -1, -1, 0x13)
    for i, at, tag in ((0x12, weapon, 11), (0x13, weapon + 0x400, 13)):
        header = level.objects + header_offset(i)
        game.put(header + OBJECT_KIND_AT, "<B4xI", 2, at)       # (kind 2, a weapon, and its address)
        game.put(at, "<I", 0xe0000000 | tag)
        game.put(at + ROUNDS_AT, "<hh", tag, 2)
    census = level_census(probe)
    assert census["life"] == [0.75, 0.25] and census["grenades"] == [2, 1], census
    assert census["carried"] == level.carried(game.FIRST_UNIT).weapons == [11, 13]
    assert level.rounds(game.FIRST_UNIT) == (24, 4)
    game.put(level.objects + header_offset(game.FIRST_UNIT) + OBJECT_ADDRESS_AT, "<I", game.SIZE - UNIT_GRENADES)
    assert set(level_census(probe)) == {"weapons", "vehicles", "equipment"}
    assert level.rounds(-1) == (0, 0) and level.carried(-1) is None


def faults_of_a_run(verb, engine, variant, player, kept=None):
    """Return the faults that {game runs 8} or {game fires 20} finds for this player."""
    game = PlayedGame(engine, {JUGGERNAUT_AMMO: 0, JUGGERNAUT_SPEED: 1} | variant)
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
        trigger_down = bool(lines) and lines[-1].startswith("down")
        game.put(weapon + ROUNDS_AT, "<2h", *rounds)
        tick_offset = player.late * (tick // 10 % 2) - player.old * (tick == 40)
        game.put(unit + UNIT_PLACE, "<3f", place + tick_offset * player.quick * RUN_SPEED / TICKS, 0.0, 0.0)
        wait = advance_steps(steps, wait)
        if wait is None:
            break
        place += player.quick * RUN_SPEED / TICKS
        if trigger_down and tick % 3 == 0:
            rounds[1] -= rounds[1] > 0
            if not rounds[1] and (rounds[0] or player.free):
                rounds = [max(rounds[0] - 30 * player.spends, 0), 20]
    assert ((probe.results and "stick left 0 0" in lines)
            or (verb == "fires" and lines[-1].startswith("up"))), lines
    return measurement_faults(probe.results)


@check
def a_reload_needs_two_changes_before_firing_stops():
    """Check that a reload can stop firing only after at least two changes in ammunition.
    With unlimited ammunition, the reserve must be empty just before the reload."""
    seen = [(4, 0), (2, 2), (2, 0), (0, 2), (0, 0), (0, 2)]
    for n in range(len(seen) + 1):
        assert saw_required_reload(seen[:n], False) == (n in (4, 6)), n
        assert saw_required_reload(seen[:n], True) == (n == 6), n


def reloads_follow_the_ammunition_setting():
    """Check that ordinary reloads draw from the reserve and that a juggernaut with unlimited ammunition
    reloads with an empty reserve."""
    for variant, engine, spends, free, right in (
            ({}, ODDBALL, True, False, True), ({}, ODDBALL, False, False, False),
            ({}, JUGGERNAUT, True, False, True), ({}, JUGGERNAUT, False, False, False),
            ({JUGGERNAUT_AMMO: 1}, JUGGERNAUT, True, True, True),
            ({JUGGERNAUT_AMMO: 1}, JUGGERNAUT, True, False, False)):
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
        wrong = faults_of_a_run("runs", engine, {JUGGERNAUT_SPEED: speed}, player, kept)
        assert (not wrong) == right, (engine, speed, quick, reading, wrong)


@check
def a_player_is_held_to_its_speed_and_rounds():
    """Check the player's ammunition and running speed against the variant settings."""
    with replaced(feet=walking_sticks):
        reloads_follow_the_ammunition_setting()
        a_juggernauts_speed_is_measured_against_the_first_run()


def faults_of_a_shot(kept, takes, variant={}, carrier=None, wall=False):
    """Return the faults that {game hits 6} reports as the other player approaches from ahead.
    CARRIER is the player holding the ball, or None for a game without a ball.
    Player 0 strikes instead of firing when carrying the ball. Each hit takes TAKES from the other player's shields.
    A WALL blocks hits until player 0 turns away once."""
    engine = SLAYER if carrier is None else ODDBALL
    game = PlayedGame(engine, {EXTRA_DAMAGE: 0, DAMAGE_RESISTANCE: 0, BALL_HARMS: 1, BALL_RESISTS: 0} | variant)
    for i in range(2):
        game.put(game.player(i) + PLAYER_LOCAL, "<h", 1 - i)
    if carrier is not None:
        game.put(game.ENGINE + THINGS, "<Iihxxii", 1, 0x12, -1, game.FIRST_UNIT + carrier, 0x710000 + carrier)
    units, shield, lines = (0x7000, 0x7400), 3.0, []
    game.install_unarmed_players(*units)
    for i, unit in enumerate(units):
        game.put(unit + UNIT_PLACE, "<3f", 5.0 * i, 0.0, 0.0)
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem, probe.tick, probe.kept = game, 0, kept
    walked, away = set(), []

    def pad_line(text, pad=None):
        lines.append(text)
        if text.startswith("stick") and not text.endswith(" 0 0"):
            walked.add(pad)
        if not pad and re.match(r"stick right -?(0\.[4-9]|1)", text):
            away.append(probe.tick)

    probe.pad_line = pad_line
    probe.control = lambda pad=None: (game.FIRST_UNIT, 0.0, 0.0, 0.0, 0.0, False)
    steps, wait, fired = FightForHits(probe, 6).run(), lambda: True, 0
    for tick in range(1500):
        probe.tick, probe.now = tick, tick / TICKS
        far = max(5.0 - tick / 60.0, 1.0 if carrier == 0 else 1.5)       # (the two come together)
        game.put(units[1] + UNIT_PLACE, "<3f", far, 0.0, 0.0)
        presses = sum(line.startswith("down") if carrier != 0 else line == "tap %s" % BUTTONS[MELEE]
                      for line in lines)
        assert carrier != 0 or not any(line.startswith("down") for line in lines), lines
        assert not presses or far < 3, far
        shield, fired = shield - (0 if wall and not away else takes) * (presses - fired), presses
        game.put(units[1] + UNIT_LIFE, "<ff", 1.0, shield)
        wait = advance_steps(steps, wait)
        if wait is None:
            break
    assert (carrier == 0 or bool(away) == wall) and (1 in walked) == (carrier != 1), (away, walked)
    return measurement_faults(probe.results)


@check
def close_range_limits_both_firing_and_the_wait_for_a_hit():
    """At exactly 2.8 map units, firing stops but the wait for a hit still counts."""
    lines = []
    probe = types.SimpleNamespace(tick=0, pad_line=lines.append)
    with replaced(feet=walking_sticks), patch.object(Fight, "close_in", return_value=0):
        fight = FightForHits(probe, 1)
        probe.tick = 1
        for far, firing, quiet in ((2.8, False, 0), (2.79, True, 0), (2.81, False, 1)):
            off = fight.close_in(None, 0, None, far)
            fight.attack(off, far)
            assert (fight.firing, fight.quiet) == (firing, quiet), far
        assert lines == ["down " + fight.fire, "up " + fight.fire], lines


@check
def a_shot_takes_what_the_settings_say():
    """Check that {game hits N} measures 1.5 times the damage with extra damage and half with resistance.
    A carrier's strikes and the damage it takes depend on its game type's settings."""
    assert (BALL_HARMS, BALL_RESISTS) == (0x2c, 0x66)
    with replaced(feet=walking_sticks):
        kept = {}
        # (a measurement in which nothing came through goes wrong itself, and is no measure for the next)
        with replaced(PROBE_MOST=45.0):
            assert faults_of_a_shot(kept, 0.0, wall=True) and "a shot" not in kept, kept
        assert not faults_of_a_shot(kept, 0.08) and not faults_of_a_shot(kept, 0.08, wall=True), kept
        # (a carrier takes half as much with its type's setting, and its strikes take 1.5 times as much with the harm
        # at 0)
        for takes, variant, carrier, right in (
                (0.12, {EXTRA_DAMAGE: 1}, None, True), (0.04, {DAMAGE_RESISTANCE: 1}, None, True),
                (0.06, {EXTRA_DAMAGE: 1, DAMAGE_RESISTANCE: 1}, None, True),
                (0.08, {EXTRA_DAMAGE: 1}, None, False), (0.08, {DAMAGE_RESISTANCE: 1}, None, False),
                (0.04, {BALL_RESISTS: 1}, 1, True), (0.08, {BALL_RESISTS: 1}, 1, False),
                (0.08, {BALL_HARMS: 0}, 1, True), (0.04, {}, 1, False),
                (0.3, {BALL_HARMS: 0}, 0, True), (0.2, {}, 0, True), (0.3, {}, 0, False)):
            wrong = faults_of_a_shot(kept, takes, variant, carrier)
            assert (not wrong) == right, (takes, variant, carrier, wrong)


@check
def a_strikes_points_go_by_the_settings():
    """Check the minimum and maximum points for a kill in {game strikes N} and {game spites N}.
    In Slayer, test bonus points on for victims who lead, share the lead or trail.
    With bonus points off, test a sole leader and a joint leader.
    In Juggernaut, check the score when the killer, the victim or a third player is the juggernaut."""
    for on, points, killer, victim, wants in ((0, {0: 0, 1: 0}, 0, 1, (1, 1)), (1, {0: 0, 1: 0}, 0, 1, (2, 2)),
                                              (1, {0: 2, 1: 0}, 1, 0, (3, 3)), (1, {0: 1, 1: 0}, 1, 0, (2, 3)),
                                              (1, {0: 4, 1: 0, 2: 1}, 1, 2, (2, 2)), (0, {0: 4, 1: 0}, 1, 0, (1, 1))):
        assert points_of_a_strike({SLAYER_BONUS: on}, SLAYER, points, [], killer, victim) == wants, (on, points)
    for on, juggernauts, wants in ((1, [2], (-1, -1)), (0, [2], (0, 0)), (1, [0], (1, 1)), (1, [1], (0, 0))):
        points = points_of_a_strike({JUGGERNAUT_PENALTY: on}, JUGGERNAUT, {0: 0, 1: 0, 2: 0}, juggernauts, 0, 1)
        assert points == wants, (on, juggernauts)
    assert [FIELDS[n] for n in (SLAYER_BONUS, JUGGERNAUT_PENALTY)] == [("bit", 0xf0, 0), ("bit", 0xf0, 3)]
    code = source_in_numbers("game_engine_defaults.cpp")
    code = code[code.index("void c_kill_scoring_engine::on_player_kill("):][:1200]
    assert re.search(r"if \(options\(\)->engine_flags & 1\)\s*\{\s*long bonus_points = 0;\s*"
                     r"if \(kill_award != -1 && kill_award >= 0 && kill_award <= 14\)\s*bonus_points = 1;", code)
    assert re.search(r"if \(victim_rank / 2 == 0\)\s*bonus_points\+\+;", code)
    costs = re.search(r"->(\w+)\.(\w+) && killer != -1 && [^{]*\{\s*game_engine_add_player_score\(-1, killer\);",
                      source_in_numbers("juggernaut.cpp"))
    assert costs and bit_place("globals.h", *costs.groups()) == FIELDS[JUGGERNAUT_PENALTY][2]


def centered_sticks():
    """Return a fresh pair of centered sticks for one gamepad."""
    return {"left": (0.0, 0.0), "right": (0.0, 0.0)}


def record_stick(sticks, words):
    """Update the named stick from a split gamepad command, ignoring button commands."""
    if words[0] == "stick":
        sticks[words[1]] = float(words[2]), float(words[3])


def propose_step(yaw, at, sticks, degrees=8, distance=0.09):
    """Turn for one tick and return the new heading and position before any collision.
    DEGREES and DISTANCE are the turn and travel per tick at full stick deflection."""
    yaw -= math.radians(degrees) * sticks["right"][0]
    distance *= sticks["left"][1]
    return yaw, [at[0] + distance * math.cos(yaw), at[1] + distance * math.sin(yaw)]


@check
def a_strike_is_judged_by_who_had_the_role():
    """Check who strikes whom and how many points the killer earns in a three-player game on one screen.
    In Slayer, {game strikes N} targets another player who leads alone. If nobody leads alone or the
    attacker leads, any eligible opponent can be the target. In Juggernaut, {game spites N} waits up to 20 seconds
    for the game to choose the juggernaut. After another 30 ticks, it leaves out anyone with that role.
    The simulated game follows the scoring
    rules or awards extra points that the runner must report."""

    # Import after registration so the checks in things_carried keep their place in the run.
    from tests.things_carried import failed_measurement_names

    def play(step, engine, variant, points, drawn, wrong):
        """Plays a simulated strike step and returns the players struck, the faults and the measurements.
        DRAWN is the tick at which the first player becomes the juggernaut. WRONG adds extra points for each kill."""
        game = PlayedGame(engine, {ROUND_FORMAT: 0, RESPAWN_DELAY: 5}, players=3)
        # Players use their own controllers, but signed in last, first and second.
        for i, user in enumerate((2, 0, 1)):
            game.put(game.player(i) + PLAYER_LOCAL, "<h", user)
        at, yaw = [[0.0, 0.0], [5.0, 0.0], [0.0, 6.0]], [0.0] * 3
        raw = game.OPTIONS + VARIANT_AT
        for setting, value in variant.items():
            game.put(raw + FIELDS[setting][1], "<I", bool(value) << FIELDS[setting][2])
        scoring = {SLAYER_BONUS: 0, JUGGERNAUT_PENALTY: 0} | variant
        sticks, score, struck = [centered_sticks() for _ in at], list(points), []
        probe = Probe(None, game.names.get, lambda mem: None)

        def line(text, pad=None):
            words, pad = text.split(), probe.pad if pad is None else pad
            record_stick(sticks[pad], words)
            if words != ["tap", BUTTONS[MELEE]]:
                return
            others = [i for i in range(3) if i != pad and i not in struck and math.dist(at[i], at[pad]) < 1.3]
            if others:
                victim = min(others, key=lambda i: math.dist(at[i], at[pad]))
                juggernauts = [0] if engine == JUGGERNAUT and probe.tick >= drawn else []
                award, _ = points_of_a_strike(scoring, engine, dict(enumerate(score)), juggernauts, pad, victim)
                score[pad] += award + wrong
                struck.append(victim)

        probe.mem, probe.pad_line, probe.control = game, line, lambda pad=None: (
            1, yaw[probe.pad if pad is None else pad], 0.0)
        level = types.SimpleNamespace(carried=lambda unit: Carried(1.0, 0.0, [0, 0], [],
                                                                   (*at[unit - game.FIRST_UNIT], 0.0)),
                                      harmed=lambda unit: False)
        steps, wait = None, lambda: True
        with replaced(Level=lambda probe: level, feet=walking_sticks):
            for tick in range(6000):
                probe.tick, probe.now = tick, tick / TICKS
                for i in range(3):
                    yaw[i], at[i] = propose_step(yaw[i], at[i], sticks[i])
                    game.put(game.ENGINE + SCORES + i * SCORE_SIZE, "<h", score[i])
                    game.put(game.player(i) + PLAYER_UNIT, "<i", -1 if i in struck else game.FIRST_UNIT + i)
                game.put(game.ENGINE + OWN_AT, "<H", int(tick >= drawn))
                steps = steps or step(probe, 1)
                wait = advance_steps(steps, wait)
                if wait is None:
                    break
        return struck, failed_measurement_names(probe.results), probe.results
    strikes = lambda probe, times: FightForPoints(probe, times).run()
    for step, engine, variant, points, drawn, wrong, struck, wants in (
            (strikes, SLAYER, {SLAYER_BONUS: 1}, (0, 0, 0), 0, 0, None, []),
            (strikes, SLAYER, {SLAYER_BONUS: 1}, (0, 0, 3), 0, 0, [2], []),
            (strikes, SLAYER, {SLAYER_BONUS: 0}, (0, 3, 0), 0, 0, [1], []),
            (strikes, SLAYER, {SLAYER_BONUS: 0}, (0, 3, 0), 0, 1, [1], ["the points"]),
            (strike_for_spite, JUGGERNAUT, {JUGGERNAUT_PENALTY: 1}, (0, 0, 0), 60, 0, [2], []),
            (strike_for_spite, JUGGERNAUT, {JUGGERNAUT_PENALTY: 0}, (0, 0, 0), 60, 0, [2], []),
            (strike_for_spite, JUGGERNAUT, {JUGGERNAUT_PENALTY: 0}, (0, 0, 0), 60, 1, [2], ["the points"])):
        took, found, results = play(step, engine, variant, points, drawn, wrong)
        assert found == wants and len(took) == 1 and struck in (None, took), (
                engine, variant, points, wrong, took, results)


@check
def a_spite_strike_needs_a_local_attacker():
    """Check that a spite strike fails when the only local player is the juggernaut or the game disappears."""
    game = PlayedGame(JUGGERNAUT, {})
    game.put(game.ENGINE + OWN_AT, "<H", 1)
    game.put(game.player(1) + PLAYER_PAD, "<i", -1)
    game.put(game.player(1) + PLAYER_LOCAL, "<h", -1)
    for leaves in (False, True):
        probe = Probe(None, game.names.get, None)
        probe.mem, probe.tick = game, 0
        steps = strike_for_spite(probe, 1)
        assert next(steps)()
        wait = next(steps)
        if leaves:
            game.put(game.names[ENGINE], "<I", 0)
        probe.tick = 30
        with patch("measures.fights.FightForPoints") as fight:
            assert wait() and next(steps, None) is None
            fight.assert_not_called()
        assert probe.pad == 0 and measurement_faults(probe.results), probe.results


@check
def ground_that_was_walked_is_a_way():
    """Check a one-way steep drop and a jump linking takeoff to landing with no midair points."""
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


@check
def one_base_is_a_guess_at_the_other():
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


@check
def ground_beside_other_ground_leads_there():
    """Check that nearby paths connect across level ground but stay separate across ledges and floors."""
    ground = Ground()
    for place in ((0.0, 0.0, 0.0), (0.7, 0.0, 0.0), (1.5, 0.0, 0.0)):
        ground.note(0, place)
    ground.note(1, (1.5, 1.0, 0.1))
    ground.note(1, (1.5, 2.0, 0.1))
    ground.note(2, (0.0, -0.9, 0.7))        # (a ledge, in cell (0, -2, 0))
    assert (ground.route((0.0, 0.0, 0.0), (1.5, 2.0, 0.1))
            and not any((0, -2, 0) in ways for ways in ground.ways.values()))
    # (who stands under a floor that is known does not start on it)
    ground = Ground()
    for i in range(12):
        ground.note(0, (i * 0.5, 0.0, 0.9))
        ground.note(1, (i * 0.5, 0.3, 0.0))
    route = ground.route((3.0, 0.1, 0.0), (0.0, 0.0, 0.9))
    assert not route or ground.places[route[0]][2] < 0.5


@check
def each_map_has_ground_of_its_own():
    """Check that returning to a map restores its own ground."""
    game = PlayedGame(SLAYER, {})
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem = game
    grounds = []
    for name in (b"a", b"b", b"a"):
        game.put(game.OPTIONS + MAP_NAME, "8s", name)
        grounds.append(ground_of(probe))
    assert grounds[0] is grounds[2] is not grounds[1]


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


@check
def a_walker_takes_the_way_another_found():
    """Check that a known opening saves time and a blocked one makes the walker seek another route.
    A wall stands at x = 0, with openings three units wide around each y of OPEN_GAPS. RECORDED are the openings another
    player went through before. TOOK has the last tick of each walk from x = 18 toward x = -18."""
    sticks = centered_sticks()
    record_stick(sticks, "stick right -0.2 0.5".split())
    record_stick(sticks, "tap a-button".split())
    assert sticks == {"left": (0.0, 0.0), "right": (-0.2, 0.5)}, sticks

    took = {}
    for known, recorded, open_gaps in (("none", (), (14.0,)), ("one", (14.0,), (14.0,)),
                                       ("closed", (14.0, -20.0), (-20.0,))):
        probe = Probe(None, {}.get, lambda mem: None)
        at, yaw = [18.0, 0.0], math.pi
        sticks = centered_sticks()

        probe.pad_line = lambda text, pad=None: record_stick(sticks, text.split())
        probe.control = lambda pad=None: (1, yaw, 0.0)
        with replaced(feet=walking_sticks):
            probe.tick = 0
            first = Walker(probe, 0)
            for gap in recorded:
                record_gap(first.ground, gap)
            walker, there = Walker(probe, 1), (-18.0, 0.0, 0.0)
            for tick in range(20000):
                probe.tick, probe.now, mine = tick, tick / TICKS, (*at, 0.0)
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
def a_shot_goes_by_who_fires_it_and_who_takes_it():
    """Checks which settings govern the damage a player deals and takes in {game hits N}.
    trait_of gives the hill's settings for a player in the hill, the juggernaut's for a juggernaut and none otherwise.
    The check also compares each game type's bonus bits with those its own code reads."""
    assert (HILL_HIDES, HILL_HARMS, HILL_RESISTS) == (0x65, 0x29, 0x2a)
    assert (JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS) == (0x45, 0x6c)
    for engine, inside, juggernaut_mask, wants in (
            (KING, 5, 0, (HILL_HARMS, HILL_RESISTS)), (KING, 0, 1, (None, None)),
            (JUGGERNAUT, 0, 1, (JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS)),
            (JUGGERNAUT, 5, 2, (None, None)), (SLAYER, 5, 1, (None, None))):
        game = PlayedGame(engine, {})
        game.put(game.player(0) + PLAYER_INSIDE, "<h", inside)
        game.put(game.ENGINE + OWN_AT, "<H", juggernaut_mask)
        assert trait_of(read_game(game, game.names.get), 0) == wants, (engine, inside, juggernaut_mask)
    # (the kinds of bonus: 1 camouflage, 2 more harm, 3 less harm taken)
    for file, name, settings in (
            ("hill_and_territories", "c_hill_game_engine", (HILL_HIDES, HILL_HARMS, HILL_RESISTS)),
            ("juggernaut", "c_juggernaut_engine", (JUGGERNAUT_HIDES, JUGGERNAUT_HARMS, JUGGERNAUT_RESISTS))):
        body = source_in_numbers("%s.cpp" % file).split("bool %s::player_has_bonus(" % name)[1].split("\n}")[0]
        asks = re.findall(r"== (\d)\)\s*result = g_current_game->(\w+)\.(\w+);", body)
        places = dict((int(kind), bit_place("globals.h", record, bit)) for kind, record, bit in asks)
        assert places == {kind: FIELDS[n][2] for kind, n in enumerate(settings, 1)}, (file, asks, places)


@check
def a_kill_that_ends_its_round_is_counted():
    """Check that {game kills 1} counts a round-winning kill from the player's score and stops before the next round.
    On a slow machine the victim can be alive again before the runner sees the death.
    If the round ends without a gain in score, the runner must not count a kill."""
    with replaced(feet=walking_sticks):
        for point, ends, right in ((1, 90, True), (0, 90, False), (1, None, False)):
            game, lines = PlayedGame(SLAYER, {ROUND_FORMAT: FIRST_TO_TWO, SLAYER_LIMIT: 1}), []
            game.install_objects()  # No target to approach or fire at.
            probe = Probe(None, game.names.get, lambda mem: None)
            probe.mem, probe.pad_line = game, lambda text, pad=None: lines.append(text)
            steps, wait, over = FightForLives(probe, 1).run(), lambda: True, None
            # (31 ticks for each second of the limit, one more than the game has, so that the step can still report)
            for tick in range(int(PROBE_MOST * (TICKS + 1))):
                probe.tick, probe.now = tick, tick / TICKS
                if tick == ends:
                    game.put(game.ENGINE + SCORES, "<h", point)
                    game.put(game.ENGINE + REQUESTED_ROUND_STATE, "<i", ROUND_FINISHED)
                if ends and tick == ends + ROUND_CHANGE_TICKS:         # (the next round, with nobody's death seen)
                    game.put(game.ENGINE + SCORES, "<h", 0)
                    game.put(game.ENGINE + REQUESTED_ROUND_STATE, "<i", ROUND_ACTIVE)
                wait = advance_steps(steps, wait)
                if wait is None:
                    over = tick
                    break
            assert over is not None and (not measurement_faults(probe.results)) == right, (
                    point, ends, over, probe.results)
            assert not right or over < ends + ROUND_CHANGE_TICKS, over


@check
def a_player_ends_its_own_life_only_straight_down():
    """{game dies N} on a made-up player with two grenades a life. A grenade can end the life when the view is
    more than 84 degrees below horizontal. On a slope it rolls away, and the next is thrown somewhere else. A player
    whose grenades do nothing walks away after each throw. The runner gives up after it finds no grenades
    for 30 ticks, and one look that finds none ends nothing."""

    def dies(harm=True, blinks=False, slope=False):
        """Play {game dies 2}. Return (whether nothing was wrong, the grenades thrown, the deaths reported, the walks to
        other ground, the last tick).
        Without HARM no grenade ends a life. With BLINKS three ticks of four show no grenades. With SLOPE grenades roll
        away until the first walk."""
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
                    state["back"] = probe.tick + int(5 * TICKS)

        def walks(probe, done, most):
            state["walks"], state["slope"] = state["walks"] + 1, False
            yield probe.ticks(int(TICKS))
        probe = Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.tick, probe.pad_line = game, 0, line
        probe.control = lambda pad=None: ControlState(
            -1 if state["back"] else game.FIRST_UNIT, 0.0, math.radians(view[0]), 0.0, 0.0, False)
        steps, wait = end_own_lives(probe, 2), lambda: True
        with replaced(explore=walks):
            for tick in range(6000):
                probe.tick, probe.now = tick, tick / TICKS
                view[0] = max(-85.0, view[0] + state["up"] * PITCH_PER_TICK)
                if state["back"] and tick >= state["back"]:
                    state["back"], state["left"], view[0] = 0, 2, 20.0
                game.put(unit + UNIT_GRENADES, "<BB", 0 if blinks and tick % 4 else state["left"], 0)
                game.put(game.player(0) + PLAYER_UNIT, "<i", -1 if state["back"] else game.FIRST_UNIT)
                wait = advance_steps(steps, wait)
                if wait is None:
                    break
        assert state["up"] == 0.0, "the look's stick is still held"
        return not measurement_faults(probe.results), state["thrown"], len(probe.seen.suicides), state["walks"], tick
    with replaced(feet=walking_sticks):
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
            sticks, at, yaw = centered_sticks(), [0.0, 0.0], 0.0

            def line(text, pad=None):
                words = text.split()
                if words[0] == "stick":     # (a push of less than 0.3 does nothing)
                    sticks[words[1]] = tuple(x if abs(x) >= 0.3 else 0.0 for x in map(float, words[2:4]))
            probe = Probe(None, None, None)
            probe.tick, probe.pad_line, probe.control = 0, line, lambda pad=None: (1, yaw, 0.0, 0.0, 0.0, False)
            walker, there = Walker(probe, 0), (10.0, 0.0, 0.0)
            while probe.tick < 9000 and math.dist(at, there[:2]) > 1:
                walker.step((at[0], at[1], 0.0), there, 0.9)
                for _ in range(4):
                    probe.tick += 1
                    yaw, to = propose_step(yaw, at, sticks, degrees=5, distance=0.07)
                    if not (abs(to[1]) < wide and (at[0] < 5) != (to[0] < 5)):
                        at = to
            assert probe.tick < (400 if not wide else 9000), (wide, probe.tick, at)
            # near enough to stand still, it still turns to the place
            yaw, walker = math.radians(11), Walker(probe, 0)
            for _ in range(5):
                off = walker.step((9.0, 0.0, 0.0), there, 1.5)
                yaw -= math.radians(20) * sticks["right"][0]
            assert abs(off) < 8 and sticks["left"] == (0.0, 0.0), (off, sticks)
            walker.stop()
            assert set(sticks.values()) == {(0.0, 0.0)}, sticks


@check
def a_walk_goes_on_past_edges_and_walls():
    """Checks that explore() finds the bridge after the player falls off the edge and releases both sticks on arrival.
    A fall puts the player back in the middle of the ground and resets the level's clock."""
    place = [0.0, 0.0, 0.0]
    sticks, falls, dead = centered_sticks(), [], 0
    memory = PlayedGame(SLAYER, {})
    probe = Probe(None, memory.names.get, lambda mem: None)
    yaw = 0.0

    probe.pad_line = lambda text: record_stick(sticks, text.split())
    probe.mem, probe.tick = memory, 1000
    probe.control = lambda pad=None: (-1 if dead else 7, yaw, 0.0, 0.0, 0.0, False)
    level = type("Ground", (), {"object": staticmethod(lambda index: 0x7000 if index != -1 else None)})
    with replaced(feet=walking_sticks, Level=lambda probe: level):
        for wait in explore(probe, lambda: place[0] < -11, 220.0):
            while not wait():
                probe.now, probe.tick = probe.now + 0.1, probe.tick + 3
                bridge = place[0] < 0 and abs(place[1]) < 3
                if dead:
                    dead -= 1
                    if not dead:
                        place[:], yaw, probe.tick = [0.0, 0.0, 0.0], 0.0, 1000
                elif max(abs(place[0]), abs(place[1])) > 8 and not bridge:
                    place[2] -= 1.5
                    if place[2] < -12:
                        falls.append(probe.now)
                        dead = 10
                else:
                    yaw -= sticks["right"][0] * 0.25
                    ahead = sticks["left"][1] * 0.3
                    if not (3 < place[1] < 5 and abs(place[0]) < 2):          # (a wall that holds it)
                        place[0] += ahead * math.cos(yaw)
                    place[1] += ahead * math.sin(yaw) * (
                        0 if 3 < place[1] < 3.5 and math.sin(yaw) > 0 and abs(place[0]) < 2 else 1)
                memory.put(0x7000 + UNIT_PLACE, "<3f", *place)
    assert place[0] < -11 and falls and sticks == {"left": (0.0, 0.0), "right": (0.0, 0.0)}, (place, falls, sticks)
    print("    over the bridge after %.0f s and %d falls" % (probe.now, len(falls)))


@check
def a_winning_strike_ends_the_round_before_the_bonus():
    """At four points in a game to five the ordinary kill is enough."""
    values = {SLAYER_BONUS: 1, SLAYER_LIMIT: 5}
    assert points_of_a_strike(values, SLAYER, {0: 4, 1: 0}, [], 0, 1) == (1, 1)


@check
def a_missing_object_table_gives_no_address():
    """No pool address is available during the read."""
    import io
    probe = Probe(None, {}.get, None)
    probe.mem = io.BytesIO()
    assert Level(probe).object(0) is None


@check
def a_census_with_one_unreadable_weapon():
    """A readable header does not ensure that the object can still be read."""
    game = PlayedGame(SLAYER, {})
    game.install_objects((0, 0x500), (1, game.SIZE))
    game.put(0x120 + POOL_MAXIMUM, "<I", 2)
    game.put(0x500, "<I", 5)
    for i in range(2):
        game.put(0x7c00 + header_offset(i) + OBJECT_KIND_AT, "<B", 2)
    probe = Probe(None, game.names.get, None)
    probe.mem = game
    assert level_census(probe) is None


@check
def stick_commands_follow_each_axis():
    """Drive and walk in every layout. On split sticks the turn shares the forward stick."""
    from measures.walking import AXES, AXIS_STEPS, steer
    from measures.vehicles import DrivenAway
    for names in AXES:
        axes, sticks = dict(zip(names, AXIS_STEPS)), centered_sticks()
        steer(lambda text: record_stick(sticks, text.split()), axes, 45, 15, 4, 1, True)
        assert [sticks[s][int(y)] for s, x, y in AXIS_STEPS] == [dict(turn=-1, look=0.5, ahead=1, side=0)[a] for a in names]
        probe = Probe(None, {}.get, None)
        probe.tick = 0
        probe.pad_line = lambda text: record_stick(sticks, text.split())
        driver = types.SimpleNamespace(probe=probe, walker=types.SimpleNamespace(axes=axes),
                                       vehicle=types.SimpleNamespace(home=(0, 0)), observe_vehicle=lambda: (0, 0))
        steps = DrivenAway.drive_off(driver, 10)
        for _ in range(8):
            next(steps)
        assert sticks[axes["turn"][0]][0] == 0.8 and sticks[axes["ahead"][0]][1] == -1


@check
def friendly_fire_in_the_last_interval():
    """Try each possible first tick of harm and of death, including the final reading."""
    from measures.fights import FightWithoutHarm
    for event in ("none", "harm", "death"):
        for when in ((None,) if event == "none" else range(4, 33, 4)):
            probe = Probe(lambda _: None, {}.get, None)
            players = {i: dict(unit=i, score=0, team=0) for i in range(2)}
            game = dict(going=1, players=players)
            level = types.SimpleNamespace(carried=lambda i: types.SimpleNamespace(position=(i, 0)),
                                          harmed=lambda i: event == "harm" and probe.tick >= when)
            with patch("measures.fights.read_game_and_player", return_value=(game, 0)), \
                    patch("measures.fights.Level", return_value=level), patch("measures.fights.button_for", return_value="a"):
                fight = FightWithoutHarm(probe, 1)
                fight.close_in = lambda *args: 0
                steps = fight.run()
                for tick in range(0, 45, 4):
                    probe.tick = tick
                    if event == "death" and tick == when:
                        players[1]["unit"] = -1
                    if next(steps, None) is None:
                        break
                assert probe.results[0]["said"][0][-1] == (event == "none"), (event, when)
