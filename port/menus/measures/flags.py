"""{game scores N} tests bringing a flag to a goal.
{game returns N} tests whether a dropped flag or bomb goes home on contact or when its timer runs out."""
import math

from measures.carrying import goals, nearest_goal, set_out, step_aside
from measures.game import (
    ASSAULT, CTF, FLAG_AWAY, NEUTRAL, NEUTRAL_MODE, ONE_SIDED, Level, carries_something, held_by,
    read_game, read_game_and_player, settings_of, slot_state)
from measures.layout import TICKS, WALK_MOST
from measures.walking import Walker

GOAL_NEAR = 1.0         # a carrier nearer than this to a goal is at it (ctf_search_team_goals)
# a type's setting for a touch of a flag's own side, or a bomb's other one
TOUCHES = {CTF: 0x34, ASSAULT: 0x5c}


def walk_home(probe, walker, me, team, seconds):
    """Guide the player ME, who carries a flag, to a goal of its own TEAM. Stop when the player loses the flag or
    is at the goal at least SECONDS after first reaching it. Gives (the tick at which it came there, or None;
    how near it came; whether its own flag was away as it did, None before the first look)."""
    level, most, aside = Level(probe), probe.now + WALK_MOST - 30, {}
    there, near, away = None, math.inf, None
    yield from set_out(probe, me, goals(probe, read_game(probe.mem, probe.at), team, True))
    while probe.now < most:
        got = read_game(probe.mem, probe.at)
        if not got or got["finish"] or not carries_something(got, me):
            break
        mine, places = level.carried(got["players"][me]["unit"]), goals(probe, got, team, True)
        if not mine or not places:
            yield probe.ticks(10)
            continue
        position = mine.position
        place = nearest_goal(places, position)[0]
        far, now = math.dist(place, position), got["flags"][team][0]
        near = min(near, far)
        # Remember an absent flag for as long as the carrier stays near the goal.
        if away is None or far >= GOAL_NEAR:
            away = now
        else:
            away = away or now
        step_aside(probe, got, me, place, aside)
        if far < 0.8 * GOAL_NEAR:
            there = probe.tick if there is None else there
            walker.stop()
            if probe.tick - there >= seconds * TICKS:
                break
        else:
            walker.step(position, walker.via(position, place), 0.2)
        yield probe.ticks(3)
    for one in [walker] + list(aside.values()):
        one.stop()
    return there, near, away


def bring_home(probe, seconds):
    """Guide the player at this step's gamepad to the player's team goal with the opposing flag.
    Check that the carrier earns one point and the captured flag goes home.
    In a two-flag game, setting 0x35 blocks scoring while the carrier's
    team flag is away. In that case, wait up to SECONDS at the goal and
    check that the carrier keeps the captured flag and earns no point."""
    got, me = read_game_and_player(probe)
    walker, began = Walker(probe, probe.pad), probe.tick
    values, _ = settings_of(got)
    (thing, side), team, points = held_by(got, me), got["players"][me]["team"], got["players"][me]["score"]
    there, near, away = None, math.inf, None
    if thing != -1:
        there, near, away = yield from walk_home(probe, walker, me, team, seconds)
    yield probe.ticks(10)
    got = read_game(probe.mem, probe.at)
    has = got["players"][me]["score"] - points if got and me in got["players"] else None
    came = there is not None or near < GOAL_NEAR or bool(has)
    out = [("the flag", "its carrier comes to its own goal",
            "after %.0f s" % ((probe.tick - began) / TICKS) if came else "no flag" if thing == -1
            else "%.1f from it at the nearest" % near, came)]
    if came:
        stood = (probe.tick - there) / TICKS if there and got and carries_something(got, me) else None
        home = bool(got) and thing != -1 and not slot_state(probe, side)[0] & FLAG_AWAY
        out.append(judge_point(values, away, has, stood, home))
    probe.said(out)


def judge_point(values, away, has, stood, home):
    """Return a verdict on the carrier's score gain HAS at its own goal.
    In a two-flag game, setting 0x35 blocks scoring while the carrier's own flag is AWAY.
    In that case, expect zero points and the carrier to keep the other flag. STOOD is the time in seconds
    since the carrier first reaches the goal, or None without a recorded arrival or a current objective.
    Otherwise, expect one point and the other flag back HOME."""
    barred = bool(values[0x35]) and away and values[0x32] not in (ONE_SIDED, NEUTRAL_MODE)
    return ("the point", "setting 0x35 %s, its own flag %s: %s" % (
        "on" if values[0x35] else "off", "away" if away else "at home", "none" if barred else "one"), "%s, %s" % (
            has, "it still has the flag after %.1f s there" % stood if stood is not None
            else "the flag is home" if home else "the flag is gone from it"),
            has == 0 and stood is not None if barred else has == 1 and home)


def lying_about(got, team, engine):
    """The flag of TEAM's own side, or the other side's bomb, that nobody carries: (its number, its side), or (-1, TEAM)
    where there is none."""
    for thing, side, who in got["objectives"]:
        if who != -1 or side == NEUTRAL:
            continue
        can_return = side == team if engine == CTF else side != team
        if can_return:
            return thing, side
    return -1, team


def send_home(probe, seconds):
    """The player at the step's gamepad goes to its own side's flag where that lies about, and stands at it for so many
    SECONDS: with setting 0x34 its touch sends the flag home at once, and without it the flag waits for its time. A bomb
    is sent home by the other side, with setting 0x5c."""
    got, me = read_game_and_player(probe)
    walker, level = Walker(probe, probe.pad), Level(probe)
    most = probe.now + WALK_MOST - 90
    values, engine = settings_of(got)
    thing, side = lying_about(got, got["players"][me]["team"], engine)
    away, last = got["flags"][side]                 # whether it is away from home, the seconds it had when last seen
    # (whether it lies away from its home, the tick at which the player came to it, the seconds it had left then)
    lay, there, left = away and thing != -1, None, None
    while lay and probe.now < most:
        got = read_game(probe.mem, probe.at)
        away, now = got["flags"][side]
        if not away:
            break
        last = now
        at, unit = level.position_of(thing), got["players"][me]["unit"]
        mine = level.carried(unit) if unit != -1 else None
        if at and mine:
            position = mine.position
            if there is None and math.dist(at, position) < 0.7:
                there, left = probe.tick, now
            if there is not None and probe.tick - there > seconds * TICKS:
                break
            walker.step(position, walker.via(position, at), 0.2)
        yield probe.ticks(3)
    walker.stop()
    touched = None if there is None else (probe.tick - there) / TICKS
    whose, touch = "a touch of %s side" % ("its own" if engine == CTF else "the other"), TOUCHES[engine]
    out = [("the flag" if engine == CTF else "the bomb", "lies away from its home", "so" if lay else "no", lay)]
    if values[touch]:
        # (the touch counts from farther off than the flag's middle, so the player may never stand on it)
        out.append((whose, "setting 0x%x on: it goes home at once" % touch,
                    "it is still there" if away else "home with %d s left" % last, not away and last > 1))
    else:
        out.append((whose, "setting 0x%x off: nothing" % touch,
                    "not reached" if touched is None
                    else "%s after %.1f s at it" % ("still there" if away else "gone", touched),
                    touched is not None and touched >= min(seconds, left) - 1))
        out.append((yield from wait_for_way_home(probe, side, away, last)))
    probe.said(out)


def wait_for_way_home(probe, side, away, seconds):
    """Wait for SIDE's flag or bomb to go home by itself and return the verdict.
    AWAY says whether it is still away from home. SECONDS is the expected time left.
    Allow up to 15 extra seconds to observe the return. Treat a failed game reading
    as a return home. The check passes if the object is no longer marked as away
    and the elapsed time is within 2.5 seconds of SECONDS."""
    start, left = probe.tick, seconds
    while away and probe.tick < start + (max(seconds, 0) + 15) * TICKS:
        yield probe.ticks(5)
        got = read_game(probe.mem, probe.at)
        away, left = got["flags"][side] if got else (False, 0)
    took = (probe.tick - start) / TICKS
    return ("its way home", "by itself, once its %d s are over" % seconds,
            "still away, with %d s left" % left if away else "after %.1f s" % took,
            not away and abs(took - seconds) <= 2.5)
