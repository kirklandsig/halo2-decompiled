"""Test how a bomb charges, drops, plants and goes off at the other side's goal.
{game primes N} charges it for N seconds and drops it.
{game plants N} checks that the planted bomb has at least N seconds left.
{game arms N} waits for the blast and checks that the planter gains N points."""
import math

from measures.carrying import (
    WALK_CLEAR, goals, let_fall, nearest_goal, reach_of, set_out, step_aside, way_home)
from measures.flags import GOAL_NEAR
from measures.game import (
    ARMED, FLAG_AWAY, PLANTED, Level, carries_something, held_by, read_game, read_game_and_player,
    settings_of, slot_state)
from measures.layout import TICKS, WALK_MOST
from measures.walking import Walker

# Real seconds reserved after the approach, and the separate limits for planting and detonation.
AFTER_APPROACH = 80
PLANT_SECONDS = 60
BLAST_SECONDS = 60
# What charge_bomb begins with: no tick at which the charge began, no charge, no distance from the goal yet and no height
# beside it. Both are read on the way, also for a bomb that never charges.
NOTHING_READ_YET = None, -1, (math.inf, 0.0), 0.0
CLEAR = 1       # The least distance beyond the reach that counts as out of it. The player aims for WALK_CLEAR.


def arm_bomb(probe, asked, ends):
    """Take the bomb carried by the player at this step's gamepad to the other side's goal.
    The bomb charges while the carrier stands within reach of the goal. ENDS selects the test.
    "falls" charges the bomb for ASKED seconds and drops it. Check that the charge stays
    with setting 0x61 and disappears without it.
    "planted" waits for the bomb to arm and plants it. Check that at least ASKED seconds
    remain before the blast so the next steps can inspect the bomb.
    "gone off" waits for the bomb to arm, plants it and waits for the blast. Check that
    the planter gains ASKED points.
    Both planting tests check the arming time in seconds against setting 0x3f."""
    got, me = read_game_and_player(probe)
    goal = "its carrier comes to the other side's goal"
    if me is None:
        probe.said([("the bomb", goal, "no game" if got is None else "no player", False)])
        return
    thing, side = held_by(got, me)
    if thing == -1:
        probe.said([("the bomb", goal, "no bomb", False)])
        return
    walker, began = Walker(probe, probe.pad), probe.tick
    points = got["players"][me]["score"]
    most = asked * TICKS if ends == "falls" else math.inf
    first, charge, near, height = yield from charge_bomb(probe, walker, me, side, most)
    if first is not None:
        approach = "after %.0f s" % ((probe.tick - began) / TICKS)
    elif math.isinf(near[0]):
        approach = "no distance recorded"
    else:
        approach = "%.1f from it at the nearest, %s it; at the end %s it" % (near[0], *map(above_or_below, (near[1], height)))
    out = [("the bomb", goal, approach, first is not None)]
    if first is None:
        probe.said(out)
        return
    if ends == "falls":
        out += yield from drop_charged_bomb(probe, walker, me, thing, side, charge)
    else:
        values, _ = settings_of(got)
        read, planted = yield from plant_bomb(probe, walker, me, side, first, values[0x3f])
        out += read
        if ends == "planted":
            out.append(("the bomb", "it is planted, with %d s left or more" % asked,
                        "%d s left" % planted[1] if planted else "not planted",
                        planted is not None and planted[1] >= asked))
        else:
            out += yield from wait_for_blast(probe, me, side, planted, points, asked)
    probe.said(out)


def above_or_below(height):
    return "%.1f %s" % (abs(height), "above" if height > 0 else "below")


def charge_bomb(probe, walker, me, side, most):
    """Guide the carrier of SIDE's bomb to the opposing goal.
    Stop where the bomb charges and the carrier is close enough to plant it.
    Wait until the bomb arms, is planted or reaches MOST ticks of charge.
    Stop early if the game cannot be read, the carrier disappears, time runs out, play ends or the carrier drops the bomb.
    Return the estimated start tick, the last recorded charge in ticks, the pair (closest distance,
    height above the goal at that distance) and the last recorded height above the goal.
    The charge starts at -1 and the height at zero. The last poll may update neither value.
    The start tick is None without a charge. When the charge falls, estimate the start
    again by subtracting the remaining charge from the current tick."""
    got = read_game(probe.mem, probe.at)
    if got is None or me not in got["players"]:
        walker.stop()
        return NOTHING_READ_YET
    level, late, aside = Level(probe), probe.now + WALK_MOST - AFTER_APPROACH, {}
    team = got["players"][me]["team"]
    first, charge, near, height = NOTHING_READ_YET
    yield from set_out(probe, me, goals(probe, got, team, False))
    while probe.now < late:
        got = read_game(probe.mem, probe.at)
        state, _, charge_ticks = slot_state(probe, side)
        # (once it is armed the next tick plants it, if the player stands near enough: both may lie between two looks)
        if (state & (ARMED | PLANTED) or not got or got["finish"] or me not in got["players"]
                or not carries_something(got, me)):
            break
        grows = charge_ticks > charge
        # (When the charge began: one tick back for each tick of charge. Out of reach the bomb loses three ticks of
        # charge in each tick, so the start is worked out again whenever the charge has fallen.)
        if charge_ticks < 0:
            first = None
        elif first is None or charge_ticks < charge:
            first = probe.tick - charge_ticks
        charge = charge_ticks
        if charge >= most:
            break
        mine, places = level.carried(got["players"][me]["unit"]), goals(probe, got, team, False)
        if not mine or not places:
            yield probe.ticks(10)
            continue
        position = mine.position
        place = nearest_goal(places, position)[0]
        far = math.dist(place, position)
        height = position[2] - place[2]
        near = min(near, (far, height))
        step_aside(probe, got, me, place, aside)
        # (somebody who cannot get out of the way may stand in the middle: then the zone's edge must do)
        if grows and far < GOAL_NEAR:
            walker.stop()
        else:
            walker.step(position, walker.via(position, place), 0.2)
        yield probe.ticks(2)
    for one in [walker] + list(aside.values()):
        one.stop()
    return first, charge, near, height


def drop_charged_bomb(probe, walker, me, thing, side, charge):
    """Make the player drop its bomb and walk out of its reach. Return verdicts on the drop, whether the charge stays
    or goes as setting 0x61 says, the seconds until it goes home, and whether the player gets away.
    If the game or player is missing, return one failure. CHARGE is the charge before the drop in ticks."""
    got = read_game(probe.mem, probe.at)
    if not got or me not in got["players"]:
        return [("the bomb", "it falls", "no game" if not got else "no player", False)]
    values, engine = settings_of(got)
    home = goals(probe, got, got["players"][me]["team"], True)
    reach = reach_of(probe)
    fell, lay, off = yield from let_fall(probe, walker, me, thing, side, reach + WALK_CLEAR,
                                         back=home[0][0] if home else None)
    _, _, charge_ticks = slot_state(probe, side)
    keeps = bool(values[0x61])
    return [("the bomb", "it falls", "it lies there" if fell else "the player still has it", fell),
            ("its charge", "setting 0x61 %s: %s" % (("on", "it stays") if keeps else ("off", "it is gone")),
             "%s where it had %d ticks" % ("none" if charge_ticks < 0 else "%d ticks" % charge_ticks, charge),
             fell and (charge_ticks >= charge if keeps else charge_ticks == -1)),
            way_home(values, engine, lay),
            ("the player", "walks out of its reach, %.1f units or more" % (reach + CLEAR), "%.1f away" % off,
             fell and off >= reach + CLEAR)]


def plant_bomb(probe, walker, me, side, first, asks):
    """Check the arming time of SIDE's bomb and guide its carrier to the center of the goal to plant it.
    The charge starts at tick FIRST and should take ASKS seconds.
    Return the arming verdicts and a pair giving the tick when the probe first sees the planted
    bomb and the seconds left on its fuse. Return None in place of the pair if the probe never
    sees it planted."""
    level, took = Level(probe), (probe.tick - first) / TICKS
    armed = bool(slot_state(probe, side)[0] & (ARMED | PLANTED))
    out = [("arming it", "setting 0x3f: %d s" % asks, "after %.1f s" % took if armed else "not in %.0f s" % took,
            armed and abs(took - asks) <= 0.5)]
    planted, late = None, probe.now + PLANT_SECONDS
    while armed and planted is None and probe.now < late:
        got, (state, left, _) = read_game(probe.mem, probe.at), slot_state(probe, side)
        if not got or got["finish"] or not state & FLAG_AWAY:
            break
        if state & PLANTED:
            planted = probe.tick, left
            break
        if me not in got["players"]:
            break
        player = got["players"][me]
        mine = level.carried(player["unit"]) if player["unit"] != -1 else None
        if mine and carries_something(got, me):
            position = mine.position
            places = goals(probe, got, player["team"], False)
            walker.step(position, nearest_goal(places, position)[0], 0.2)
        yield probe.ticks(2)
    walker.stop()
    return out, planted


def wait_for_blast(probe, me, side, planted, points, more):
    """Wait for SIDE's bomb to go off and return verdicts on the blast and the planter's score.
    PLANTED is the pair from plant_bomb or None if the probe misses the planting.
    The bomb must leave play. If the probe misses the planting, it also needs
    a gain of MORE points as evidence of the blast. Check the gain against
    the planter's original POINTS in either case."""
    late, state = probe.now + BLAST_SECONDS, slot_state(probe, side)[0]
    while planted and state & FLAG_AWAY and probe.now < late:
        yield probe.ticks(2)
        got, state = read_game(probe.mem, probe.at), slot_state(probe, side)[0]
        if not got or got["finish"]:
            break
    gone, ended = not state & FLAG_AWAY, probe.tick
    yield probe.ticks(15)
    got = read_game(probe.mem, probe.at)
    has = got["players"][me]["score"] - points if got and me in got["players"] else None
    if planted:
        after = "gone %.1f s later" % ((ended - planted[0]) / TICKS) if gone else "and still there"
        shows = "planted with a fuse of %d s, %s" % (planted[1], after)
    else:
        # (on a slow machine it may be planted and gone between two looks: its point tells it from one that was only
        # sent home)
        shows = "gone, and seen by its point only" if gone and has == more else "not planted"
    return [("the bomb", "it is planted at the goal, and goes off", shows,
             gone and (planted is not None or has == more)),
            ("the point", "%d for who planted it" % more, "%s" % has, has == more)]
