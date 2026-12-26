"""{game primes N} and {game arms N}: a bomb is armed at the other side's goal, let fall there, or planted."""
import math

from measures.carrying import goals, let_fall, set_out, step_aside, way_home
from measures.game import (
    ARMED, FLAG_AWAY, PLANTED, Level, carries_something, held_by, player_at, read_game, settings_of, slot_state)
from measures.layout import TICKS, WALK_MOST
from measures.walking import Walker


def arm_bomb(probe, seconds_or_points, whole):
    """The player at the step's gamepad, who carries a bomb, goes to the other side's goal, where it is armed while its
    carrier stands within the goal's reach. With WHOLE it stays until it is, which takes setting 0x3f's seconds, puts it
    down, and gains so many points once it goes off. Else it stays for so many seconds and lets it fall: the charge
    stays with setting 0x61 and is gone without it."""
    got, walker, began = read_game(probe.mem, probe.at), Walker(probe, probe.pad), probe.tick
    me, values = player_at(probe), settings_of(got)[0]
    thing, side = held_by(got, me)
    points = got["players"][me]["score"]
    first, charge, near = None, -1, math.inf
    if thing != -1:
        most = math.inf if whole else seconds_or_points * TICKS
        first, charge, near = yield from charge_bomb(probe, walker, me, side, most)
    out = [("the bomb", "its carrier comes to the other side's goal",
            "after %.0f s" % ((probe.tick - began) / TICKS) if first is not None else "no bomb" if thing == -1
            else "%.1f from it at the nearest" % near,
            first is not None)]
    if first is not None and whole:
        out += yield from plant_bomb(probe, walker, me, side, first, values[0x3f], points, seconds_or_points)
    elif first is not None:
        out += yield from drop_charged_bomb(probe, walker, me, thing, side, charge)
    probe.said(out)


def charge_bomb(probe, walker, me, side, most):
    """Brings SIDE's bomb to the other side's goal and stands there until it is armed, or has MOST ticks of its charge.
    Gives (the tick at which its charge began, or None; the charge; how near the player came)."""
    level, late, aside = Level(probe), probe.now + WALK_MOST - 80, {}
    got = read_game(probe.mem, probe.at)
    team = got["players"][me]["team"]
    first, charge, near = None, -1, math.inf
    yield from set_out(probe, me, goals(probe, got, team, False))
    while probe.now < late:
        got = read_game(probe.mem, probe.at)
        state, _, now = slot_state(probe, side)
        # (once it is armed the next tick plants it, if the player stands near enough: both may lie between two looks)
        if state & (ARMED | PLANTED) or not got or got["finish"] or not carries_something(got, me):
            break
        # (the tick at which it began, by the charge it has: outside it loses three ticks for each)
        if now >= 0 and (first is None or now < charge):
            first = probe.tick - now
        first, charge = first if now >= 0 else None, now
        if charge >= most:
            break
        mine, places = level.carried(got["players"][me]["unit"]), goals(probe, got, team, False)
        if not mine or not places:
            yield probe.ticks(10)
            continue
        place, reach, down, up = min(places, key=lambda g: math.dist(g[0], mine[4]))
        near = min(near, math.dist(place, mine[4]))
        step_aside(probe, got, me, place, aside)
        if math.dist(place[:2], mine[4][:2]) < 0.6 * reach and -down < mine[4][2] - place[2] < up:
            walker.stop()
        else:
            walker.step(mine[4], walker.via(mine[4], place), 0.2)
        yield probe.ticks(2)
    for one in [walker] + list(aside.values()):
        one.stop()
    return first, charge, near


def drop_charged_bomb(probe, walker, me, thing, side, charge):
    """The player lets its bomb fall and walks off: what is left of its CHARGE, and the seconds until it goes home."""
    got = read_game(probe.mem, probe.at)
    values, engine = settings_of(got) if got else ({}, None)
    home = goals(probe, got, got["players"][me]["team"], True) if got else []
    fell, lay, off = yield from let_fall(probe, walker, me, thing, side, 6, back=home[0][0] if home else None)
    _, _, now = slot_state(probe, side)
    keeps = bool(values[0x61])
    return [("the bomb", "it falls", "it lies there" if fell else "the player still has it", fell),
            ("its charge", "setting 0x61 %s: %s" % (("on", "it stays") if keeps else ("off", "it is gone")),
             "%s where it had %d ticks" % ("none" if now < 0 else "%d ticks" % now, charge),
             fell and (now >= charge if keeps else now == -1)),
            way_home(values, engine, lay),
            ("the player", "walks 6 units away from it", "%.1f" % off, fell and off >= 6)]


def plant_bomb(probe, walker, me, side, first, asks, points, more):
    """A bomb whose charge began at the tick FIRST and takes ASKS seconds is armed; its carrier steps on the goal's
    middle, where it is planted, and it goes off after its fuse: MORE points beside the POINTS its planter had."""
    level, took = Level(probe), (probe.tick - first) / TICKS
    armed = bool(slot_state(probe, side)[0] & (ARMED | PLANTED))
    out = [("arming it", "setting 0x3f: %d s" % asks, "after %.1f s" % took if armed else "not in %.0f s" % took,
            armed and abs(took - asks) <= 0.5)]
    planted, late, state = None, probe.now + 60, 0
    while armed and probe.now < late:
        got, (state, left, _) = read_game(probe.mem, probe.at), slot_state(probe, side)
        if not got or got["finish"] or not state & FLAG_AWAY:
            break
        if state & PLANTED and planted is None:
            planted = probe.tick, left
            walker.stop()
        player = got["players"][me]
        mine = level.carried(player["unit"]) if player["unit"] != -1 else None
        if planted is None and mine and carries_something(got, me):
            walker.step(mine[4], min((g[0] for g in goals(probe, got, player["team"], False)),
                                     key=lambda p: math.dist(p, mine[4])),
                        0.2)
        yield probe.ticks(2)
    walker.stop()
    gone, ended = armed and not state & FLAG_AWAY, probe.tick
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
    return (out + [("the bomb", "it is planted at the goal, and goes off", shows,
                    gone and (planted is not None or has == more)),
                   ("the point", "%d for who planted it" % more, "%s" % has, has == more)])
