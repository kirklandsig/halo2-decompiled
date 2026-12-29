"""Check how the driver follows known routes, searches for a way forward and reads its options.
Start with walks_go_where_they_are_aimed for movement and way_after_the_search for the return to a known route.
The option and route file checks start at options_of_other_folders."""
import math
import os
import re
import struct

from driver import geometry, levels, options, watches
from driver.levels import level3
from tests.common import (AHEAD, FAR_BOX, FAR_BOX_2, HERE, ORIGIN, ROOT, a_driver, box_reads, check, check_bad_options,
                          fighter, framed, in_world, load_drive, scratch, walk_of)


JUMP_ROUTE = [ORIGIN, (0.0, 3.0, 0.0), (1.5, 3.0, 1.0, "jump"), (3.0, 3.0, 1.3)]
EXTENDED_JUMP_ROUTE = JUMP_ROUTE + [(6.0, 3.0, 1.6)]


def on_way(way, route_goal=9, **more):
    """Return a driver targeting volume 9, its commands and its log. Store the route under route_goal."""
    d, sent, log = fighter([], face=-1)
    d.ways = {route_goal: way}
    d.s.update(goal=level3.GOALS.index(9), moved_once=True, known_fails=0)
    d.s.update(more)
    return d, sent, log


def jumps(sent):
    return sum("press a-button 4t" in l for l in sent)


@check
def walks_go_where_they_are_aimed():
    """Checks that the driver's pushes give the requested direction and pace at five-degree intervals around the view.
    The game subtracts each axis's dead zone separately, so an uncorrected push can send the unit off course."""
    d, sent, _ = on_way(EXTENDED_JUMP_ROUTE)
    for degrees in range(-180, 180, 5):
        way = math.radians(degrees)
        for pace in (1.0, 0.7, 0.5):
            assert d.push(ORIGIN, AHEAD, (5.0 * math.cos(way), 5.0 * math.sin(way), 0.0), 10, 100, "check", pace=pace)
            right, ahead = walk_of(*next(l for l in reversed(sent) if l.startswith("+0 stick left")).split()[3:])
            off = (math.degrees(math.atan2(-right, ahead)) - degrees + 180.0) % 360.0 - 180.0
            assert abs(off) < 0.6 and abs(math.hypot(right, ahead) - pace) < 0.01, (degrees, pace, right, ahead)


@check
def pushes_of_a_run():
    """Check when the driver starts the next push and whether it turns before moving sideways.
    In a run, pushes overlap so the unit keeps moving. On a normal walk, the driver waits 10 ticks
    after the push ends. For goals in HURRY, it starts the next push as soon as the last one ends.
    A jump gets time to finish in all three cases. A running unit moves sideways where a walking
    unit turns first."""
    way = [(0.0, 0.0, 0.0), (20.0, 0.0, 0.0)]
    for runs, jumped, again in ((True, False, 12), (False, False, 24), (True, True, 30), (False, True, 24)):
        d, sent, _ = on_way(way, known_point=1, **({"rush": 1000} if runs else {}))
        d.s["known_fails"] = int(jumped)
        d.approach(9, FAR_BOX, ORIGIN, AHEAD, 1000, 1.0)
        n, first = d.s["pending"]["n"], len(sent)
        assert bool(jumps(sent)) == jumped and ("+0 drop" in sent) == runs, (runs, jumped, sent)
        next_at = next(t for t in range(1001, 1100) if d.approach(9, FAR_BOX, (0.8, 0.0, 0.0), AHEAD, t, 1.0) or
                       len(sent) > first) - 1000
        assert next_at == again and (next_at < n) == (runs and not jumped), (runs, jumped, n, next_at)
    for goal, wait in ((4035, 0), (4032, 10)):
        d, _, _ = on_way(way, level=7)
        d.s["goal"] = d.goals.index(goal)
        assert d.push_lasts({"n": 20, "why": "hint"}) == 20 + wait, goal
        for flag in ("careful", "aim"):
            assert d.push_lasts({"n": 20, "why": "hint", flag: True}) == 30, (goal, flag)
    for runs in (True, False):
        d, sent, _ = on_way(way, known_point=1, level=4, **({"rush": 1000} if runs else {}))
        d.approach(9, FAR_BOX, ORIGIN, (0.0, 1.0, 0.0), 1000, 1.0)
        assert ("pending" in d.s) == runs and any("stick right" in l and not l.endswith(" 0 0") for l in sent) != runs, sent


@check
def run_up_is_come_to_exactly():
    """Check how close the unit must get to the start of a jump.
    The driver requires a distance under 0.15 until it makes eight short pushes.
    It then uses the usual distance of 0.45."""
    for i, aims, near in ((0, 0, 0.45), (1, 0, 0.15), (2, 0, 0.45), (3, 0, 0.45), (1, 8, 0.45)):
        assert on_way(JUMP_ROUTE, known_point=i, aims=aims)[0].near_enough(JUMP_ROUTE) == near, (i, aims)


@check
def way_jump_from_a_run_up():
    """Check that the driver makes short pushes toward the run-up and jumps when it gets there.
    A short push that barely moves the unit does not count as a failure."""
    d, sent, _ = on_way(JUMP_ROUTE, known_point=1)
    tick = 1000
    for y in (2.7, 2.72, 2.74):
        d.approach(9, FAR_BOX, (0.0, y, 0.0), AHEAD, tick, 1.0)
        assert d.s["known_point"] == 1 and d.s["pending"].get("aim") and d.s["pending"]["n"] <= 4, d.s["pending"]
        tick += d.s["pending"]["n"] + 10
    assert d.s["known_fails"] == 0 and not jumps(sent), (d.s, sent)
    d.approach(9, FAR_BOX, (0.0, 2.9, 0.0), AHEAD, tick, 1.0)
    assert d.s["known_point"] == 2 and "+3t press a-button 4t" in sent, sent[-5:]


@check
def jump_goes_on_to_its_end():
    """A jump that has begun is allowed to end, whatever comes near meanwhile; then the fight."""
    row = watches.actor_specs(0)
    enemy = {watches.TEAM: 1, row.used: 1, row.squad: 60, row.place: struct.pack("<3f", 3.0, 0.0, 0.0), row.team: 3}
    for tick, fights in ((1010, False), (1036, False), (1051, True)):
        d, sent, log = fighter([])
        d.s.update(goal=level3.GOALS.index(39), passed=[(40, 500)], play=1.0, start_facing_settled=True, max_tick=1000,
                   was_passive=False, pending={"t0": 1000, "n": 30, "from": ORIGIN, "target": (0.0, 2.0), "why": "hint",
                                               "up": True})
        d.play(9.0, tick, enemy, None, ORIGIN, AHEAD)
        assert bool(sent) == fights == bool((d.s.get("fight") or {}).get("on")), (tick, sent, log)


def check_waypoint_heights(d):
    """Check that nearest_point counts a height difference four times and ignores it for points without a height."""
    d.s.update(origin=ORIGIN, start_facing=0.0)
    way = [(0.0, 0.0, -3.0), (3.0, 0.0, -4.0)]
    assert d.nearest_point(way, (0.1, 0.0, -4.0)) == 1
    assert d.nearest_point(way, (0.1, 0.0, -3.1)) == 0
    assert d.nearest_point([way[0][:2], way[1]], (0.1, 0.0, -4.0)) == 0


@check
def way_jump_onto_a_landing():
    """Check how the driver jumps onto a landing about 1.0 above the run-up.
    When joining the route, it avoids starting at the point marked "jump". It pushes once from the preceding
    point and crouches in the air. After a miss it returns to the run-up. After twelve misses it gives up."""
    d, sent, log = on_way(EXTENDED_JUMP_ROUTE)
    assert d.nearest_point(EXTENDED_JUMP_ROUTE, (1.5, 2.9, 1.0)) == 3
    assert d.nearest_point(EXTENDED_JUMP_ROUTE, (1.4, 3.0, 0.0)) == 1
    for k in range(12):
        d.approach(9, FAR_BOX, (0.0, 3.0, 0.0), AHEAD, 1000 + 200 * k, 1.0 * k)
        assert d.s["known_point"] == 2 and d.s["pending"]["up"], (k, d.s["known_point"], log)
        assert sent[-4:-1] == ["+0 stick left 0.000 1.000", "+3t press a-button 4t",
                               "+6t press left-thumb 24t"], sent
        d.approach(9, FAR_BOX, (1.5, 3.0, 0.0), AHEAD, 1100 + 200 * k, 1.0 * k)
        assert d.s.get("known_over") if k == 11 else d.s["known_point"] == 1, (k, d.s, log)


@check
def way_after_a_jump():
    """Check where the driver resumes the route after a jump.
    On or past the landing, it heads for the nearest later waypoint. If it falls short, it returns to the run-up.
    The unit may still be airborne at 37 ticks, so the driver waits at least 50 ticks to judge the jump."""
    jump = {"t0": 900, "n": 25, "from": (0.0, 3.0, 0.0), "target": (1.5, 3.0), "why": "hint", "up": True}
    for at, then in (((1.4, 3.1, 1.0), 3), ((3.1, 3.0, 1.3), 4), ((1.4, 3.1, 0.5), 1)):
        d, sent, log = on_way(EXTENDED_JUMP_ROUTE, known_point=2, pending=dict(jump))
        d.approach(9, FAR_BOX, (1.0, 3.0, 1.3), AHEAD, 937, 0.9)
        assert d.s["known_point"] == 2 and "pending" in d.s and not sent, (at, d.s["known_point"], log)
        d.approach(9, FAR_BOX, at, AHEAD, 1000, 1.0)
        assert d.s["known_point"] == then, (at, d.s["known_point"], log)


@check
def run_up_overhead():
    """Check when approaching the run-up costs a restart.
    From 0.3 away at the same height, the driver makes a short push without using a restart.
    From 1.0 below the run-up, it uses one."""
    for z, tries in ((0.0, 0), (-1.0, 1)):
        d, _, log = on_way(EXTENDED_JUMP_ROUTE, known_point=1)
        d.approach(9, FAR_BOX, (0.0, 2.7, z), AHEAD, 1000, 1.0)
        assert d.s.get("known_restarts", 0) == tries and d.s["pending"]["aim"], (z, d.s["pending"], log)


def before_a_drop(y, z):
    """Sets up a driver for the tests of a drop, with the preceding point at the given y and z."""
    return on_way(((0.0, y, z), (0.0, 1.0, -2.0), (0.0, 4.0, -2.0)), known_point=1)


@check
def way_over_an_edge():
    """Check that the driver makes up to ten slow forward pushes toward the edge of a drop.
    It pushes forward even when directly above the waypoint at the bottom. It never pushes back.
    It skips these pushes on a ramp or at the bottom of the drop. It stops pushing while the unit falls."""
    for y, from_z, z, on in ((0.0, 0.0, 0.0, True), (0.0, -2.0, 0.0, False), (0.0, 0.0, -2.0, False),
                             (-2.0, 0.0, 0.0, False)):
        d, sent, log = before_a_drop(y, from_z)
        d.approach(9, FAR_BOX, (0.0, 0.7, z), AHEAD, 1000, 1.0)
        assert (d.s.get("drops") == 1 and d.s["known_point"] == 1 and "slowly on to the edge" in log[-1]) == on, (d.s, log)
        if on:
            assert math.dist(d.s["pending"]["target"][:2], (0.0, 0.9)) < 0.001, d.s["pending"]
            assert sent[-2:] == ["+0 stick left -0.500 0.000", "+8t stick left 0 0"], sent
            d.approach(9, FAR_BOX, (0.0, 0.9, -0.7), AHEAD, 1030, 1.0)
            assert d.s.get("drops") == 1 and "pending" not in d.s and len(sent) == 2, (d.s, sent)
    # (an edge that slopes: 0.3 lower the unit falls while its height changes, and stands once that stays the same)
    for heights, pushes in (((-0.3, -0.5, -0.8), 0), ((-0.3, -0.3, -0.3), 1)):
        d, sent, _ = before_a_drop(0.0, 0.0)
        for n, z in enumerate(heights):
            d.approach(9, FAR_BOX, (0.0, 0.7, z), AHEAD, 1000 + 6 * n, 1.0)
        assert d.s.get("drops", 0) == pushes and len(sent) == 2 * pushes, (heights, sent)


@check
def way_up_to_an_edge():
    """Checks that the driver slows to half pace near the edge of a drop and aims to stop short without jumping.
    Farther away or on the approach to a ramp, it uses the usual pushes."""
    for y, at, slow in ((0.0, 0.3, True), (0.0, -0.4, True), (0.0, -0.7, False), (-2.0, 0.3, False)):
        d, sent, _ = before_a_drop(y, 0.0)
        d.approach(9, FAR_BOX, (0.0, at, 0.0), AHEAD, 1000, 1.0)
        go, stop = sent[-2:]
        n = int(stop[1:].split("t ")[0])
        assert go.split()[3:] == (["-0.500", "0.000"] if slow else ["-1.000", "0.000"]), (at, sent)
        assert not slow or 0.5 * geometry.SPEED * n <= max(1.0 - at - 0.3, 0.2), (at, sent)


@check
def way_given_up():
    """Check that the driver skips ahead when the unit moves back and forth without making enough progress.
    Four pushes without getting more than 0.2 closer to the waypoint cause it to skip to the nearest later
    waypoint on this route. In this test it skips twice before it abandons the route."""
    d, _, log = on_way([(5.0, 0.0), (9.0, 3.0), (1.0, 2.0), (4.0, 4.0)], known_point=0)
    for k in range(60):
        d.approach(9, FAR_BOX, (0.58 * (k % 2), 0.0, 0.0), AHEAD, 1000 + 100 * k, 1.0 * k)
        assert k > 5 or d.s["known_point"] == (2 if k == 5 else 0), (k, d.s["known_point"], log)
        if d.s.get("known_over"):
            break
    assert d.s.get("known_over") and d.s["known_skips"] == {9: 2}, (d.s.get("known_skips"), log)


@check
def way_from_another_line():
    """Check that the driver joins an alternate route at a much closer waypoint when the current route is blocked.
    It follows the waypoints in route order. From the weapons south of the doorway to volume 41,
    a corner blocks the path to the waypoint beyond the door."""
    d, _, log = fighter([], face=-1)
    framed(d).ways = levels.WAYS
    at = in_world(d, (19.55, -47.4, -4.04))
    d.s.update(goal=level3.GOALS.index(41), moved_once=True, known_point=11, known_fails=0, known_line=0)
    tries = next(k for k in range(12) if d.approach(41, FAR_BOX, at, AHEAD, 1000 + 100 * k, 1.0 * k) or
                 d.s.get("rejoins"))
    assert tries <= 5 and d.s["rejoins"] == {41: 1} and d.s["known_line"] == 1, (tries, d.s, log)
    assert levels.LEADS[41][0][0][d.s["known_point"]][:2] == (18.95, -47.6), d.s["known_point"]


@check
def way_below_given_up():
    """A unit above a way's place again and again: four tries from the nearest place, then the way is given up."""
    d, _, log = fighter([])
    for k in range(6):
        d.s.pop("pending", None)
        d.approach(99, FAR_BOX, (1.2, 0.0, 0.0), AHEAD, 100 * k, 1.0 * k, {99: [(1.0, 0.0, -2.0)]})
    assert d.s.get("known_over") and d.s["known_restarts"] == 4, d.s
    assert sum("under or over the known way's point" in l for l in log) == 4, log
    assert any("is blocked before its point 1" in l for l in log), log


@check
def way_taken_again():
    """Check when the driver resumes a blocked route after a straight walk toward the volume also fails.
    It can resume at a later waypoint less than 3.0 away, at most twice per goal.
    If it cannot resume, it starts a search."""
    for after, again, taken in ((((0.0, 1.0, 0.0), (0.0, 2.5, 0.0), (0.0, 9.0, 0.0)), 0, 2),
                                   (((0.0, 1.0, 0.0), (0.0, 6.5, 0.0)), 0, None),
                                   (((0.0, 1.0, 0.0), (0.0, 2.5, 0.0)), 2, None)):
        d, _, logs = on_way((ORIGIN,) + after, known_point=1, known_fails=3, detours=2, straight_fail=2,
                            known_again={9: again})
        for k in range(3):
            d.approach(9, FAR_BOX, (0.0, 0.3, 0.0), AHEAD, 1000 + 100 * k, 1.0 + k)
            if d.s["known_again"][9] > again:
                break
        if taken:
            assert d.s["known_point"] == taken and "search" not in d.s and "known_over" not in d.s and not k, (d.s, logs)
        else:
            assert "search" in d.s and d.s["known_again"] == {9: again}, (d.s, logs)


@check
def way_with_two_lines():
    """Check which route the driver takes to volume 2.
    From the save north of the room, it takes the alternate route that starts there.
    From the walkway south of the room, it takes the main route."""
    for start, line, first in (((42.4, -28.4, -4.0), 1, (41.4, -28.9)), ((39.6, -41.1, -4.0), 0, None)):
        d, sent, logs = fighter([], face=-1)
        d.approach(2, FAR_BOX_2, start, AHEAD, 100, 1.0)
        assert d.s["known_line"] == line, (start, d.s["known_line"])
        if first:
            assert d.s["pending"]["target"] == first, d.s["pending"]
    # (a way that gains its second line in a going run: the walk was on it with no line chosen yet)
    d.s.pop("known_line")
    d.s["known_point"] = 0
    d.approach(2, FAR_BOX_2, (39.6, -41.1, -4.0), AHEAD, 300, 2.0)
    assert d.s["known_line"] == 0
    for g, leads in levels.LEADS.items():
        assert all(0 <= j < len(levels.WAYS[g]) and lead for lead, j in leads), g


BOX_17, BOX_18 = geometry.level_box((19.0, -46.0, -4.0), (4.0, 4.0, 1.4)), geometry.level_box((19.0, -68.0, -2.0), (3.0, 3.0, 1.4))


def beside_the_way(goal, **more):
    """A driver on the way to a goal of the third level, at places of the start's frame, and its log."""
    d, _, log = fighter([])
    d.s.update(more, goal=level3.GOALS.index(goal), passed=[(42, 10)])
    return d, log


@check
def way_beside_a_stair():
    """A unit off the side of a known way's stair goes back to the way's nearest place on its own floor; one down on the
    low floor takes the line up from there."""
    way = levels.WAYS[17]
    d, log = beside_the_way(17, known_point=7, known_fails=0, known_line=0)
    assert way[7] == (17.2, -49.3, -4.5) and d.off_side(way, 7, (17.0, -48.37, -5.5))
    assert not d.off_side(way, 7, (18.8, -48.95, -5.4)) and not d.off_side(way, 7, (17.0, -48.6, -4.6))
    d.push((17.0, -48.37, -5.5), AHEAD, (17.2, -49.3), 6, 100, "hint")
    assert not d.approach(17, BOX_17, (17.0, -48.4, -5.5), AHEAD, 200, 5.0)
    assert d.s["known_point"] == 4 and any("beside and below" in l for l in log), (d.s["known_point"], log)
    d, log = beside_the_way(17)
    d.approach(17, BOX_17, (23.93, -44.83, -7.0), AHEAD, 300, 6.0)
    assert d.s["known_line"] == 1 and "from its point 3 of 20" in "".join(log), log


@check
def way_back_up_a_platform():
    """Check how the driver reaches volume 18 from volume 39's platform.
    If the unit falls off, it takes the alternate route back to the jump onto the platform.
    On the platform, it stays on the main route."""
    for start, line, fallen in (((25.0, -62.0, -2.5), 0, False), ((31.4, -62.5, -4.0), 1, True)):
        d, log = beside_the_way(18, known_point=4, known_fails=0, known_line=0)
        d.approach(18, BOX_18, start, AHEAD, 400, 6.5)
        assert d.s["known_line"] == line and any("fallen under the known way" in l for l in log) == fallen, log
    assert d.s["known_point"] == 1 and levels.LEADS[18][0][0][1][:2] == (31.9, -58.5), d.s["known_point"]


@check
def way_after_the_search():
    """Check that the driver retries an abandoned route after 1,200 ticks of searching.
    It saves the search and chooses a route to the goal again. If it abandons that route too,
    it resumes the search with what it has already found."""
    at = (20.0, -42.0, -6.2)
    d, log = beside_the_way(17, known_over=True, known_point=7, detours=2, known_line=0)
    search = d.s["search"] = d.new_search(at)
    search.update(goal=17, steps=40)

    def approach(tick):
        d.s.pop("pending", None)
        d.approach(17, BOX_17, at, AHEAD, tick, tick / 100.0)
    approach(1000)
    approach(2100)
    assert d.s["search"] is search and d.s["known_over"]
    approach(2300)
    assert "search" not in d.s and "known_over" not in d.s and "the known way again" in "".join(log), log[-3:]
    assert d.s["known_line"] == 1, "the line is chosen again"
    d.s.update(known_over=True, straight_fail=2)
    approach(2400)
    assert d.s["search"] is search and "search_kept" not in d.s and search["steps"] >= 40


@check
def walk_push_durations():
    """Check the climb, both detours and the lower and upper limits for search pushes."""
    way = [(1.0, 0.0)]
    d, _, _ = on_way(way, known_point=0, climb=(1.0, 0.0))
    d.approach(9, FAR_BOX, ORIGIN, AHEAD, 100, 1.0)
    assert d.s["pending"]["n"] == 21 and d.s["pending"]["why"] == "climb"
    for ticks in (24, 47):
        assert d.round_block(9, way, [way], ORIGIN, AHEAD, 200, False)
        assert d.s["pending"]["n"] == ticks and d.s["pending"]["why"] == "detour"
    assert not d.round_block(9, way, [way], ORIGIN, AHEAD, 300, False)
    # Over the shaft, check for floor a tenth of a unit beyond the target of the step.
    d.s["detours"] = 0
    d.in_shaft = lambda pos: True
    d.footing = lambda pos, side, reach: reach == 0.9
    assert d.round_block(9, way, [way], ORIGIN, AHEAD, 300, False)
    assert math.dist(d.s["pending"]["target"], (0.0, -0.8, 0.0)) < 1e-6
    for jump, distance, ticks in ((False, 0.1, 6), (True, 0.1, 12), (False, 5.0, 60), (True, 5.0, 60)):
        d.s.pop("pending", None)
        d.o["cell"] = distance
        search = d.s["search"] = d.new_search(ORIGIN)
        d.plan = lambda *args, **kwargs: (1, 0)
        if jump:
            search["jump_next"] = (0, 0), (1, 0), 0
        d.search_step(9, FAR_BOX, ORIGIN, AHEAD, 400, 4.0)
        assert d.s["pending"]["n"] == ticks and bool(d.s["pending"].get("jump")) == jump


@check
def search_step_reasons():
    """Label a step by its route, including exploration when the volume has no goal cells."""
    for target, why in (((3, 0, 0), "plan"), ((3.5, 0.5, 0), "explore")):
        d, _, _ = fighter([], face=-1)
        d.search_step(9, geometry.box_at(target, 0.2), ORIGIN, AHEAD, 100, 1.0)
        assert d.s["pending"]["why"] == why


@check
def search_jumps_when_blocked():
    """A search's blocked step is made once more with a jump from goal 43 on, then its edge is shut; before that goal it
    is shut at once."""
    for goal, jumped in ((43, 1), (16, 0)):
        d, sent, log = fighter([], face=-1, hints=0)
        d.s.update(goal=level3.GOALS.index(goal), straight_fail=2, moved_once=True)
        for k in range(3):
            d.approach(goal, FAR_BOX, ORIGIN, AHEAD, 1000 + 100 * k, 1.0 * k)
        assert jumps(sent) == jumped and d.s["search"]["failed"] == 2 - jumped, (goal, sent, log)
        if jumped:
            k = next(k for k, l in enumerate(sent) if "a-button" in l)
            assert sent[k - 1].startswith("+0 stick left") and sent[k] == "+3t press a-button 4t", sent
            assert sent[k + 1].endswith("t stick left 0 0") and any("again with a jump" in l for l in log)


@check
def way_jumps_when_blocked():
    """Check that the driver retries a failed push on a known route with a jump.
    It skips the jump if brink identifies a dangerous area on level seven or the goal is in NO_HOP.
    This test varies the goal."""
    for goal, hops in ((9, True), (levels.NO_HOP[0], False)):
        d, sent, _ = on_way([(9.0, 0.0, 0.0), (12.0, 0.0, 0.0)], route_goal=goal)
        for k, x in enumerate((0.0, 1.0, 1.0)):
            d.approach(goal, FAR_BOX, (x, 0.0, 0.0), AHEAD, 1000 + 100 * k, 1.0 * k)
            assert jumps(sent) == (k == 2 and hops), (goal, k, sent)


@check
def search_keeps_out_of_volumes_that_kill():
    """Check that the search marks active kill volumes on the unit's floor for avoidance.
    The planner can still enter a goal cell in one of those volumes.
    A volume's kill number selects a bit. A clear bit means the volume is active.
    The search ignores inactive volumes and volumes without a kill number."""
    drive = load_drive()
    d, sent, logs = fighter([])
    kill_reads = {watches.VOLUMES: 8, watches.KILL_BITS[0]: 0xffffffff & ~(1 << 3), watches.KILL_BITS[1]: 0xffffffff}
    for n, corner, k in ((5, (3.0, -1.0, -1.0), 3), (6, (-5.0, -1.0, -1.0), 40), (7, (0.0, 4.0, -1.0), 0xffff)):
        kill_reads.update(box_reads({n: (corner, (2, 2, 3))}))
        kill_reads[watches.kill_spec(n)] = k
    d.kills(100, kill_reads)
    assert [n for n, _ in d.s["kill"]] == [5] and "on now: 5" in logs[-1] and "6 (middle" in logs[-1], logs
    d.kills(110, kill_reads)
    assert len(logs) == 1
    avoided_cells = d.new_search(ORIGIN)["avoid"]
    assert {(4, 0), (3, 1)} <= avoided_cells, avoided_cells
    assert avoided_cells.isdisjoint({(0, 0), (-4, 0), (1, 5)}), avoided_cells
    assert (4, 0) not in d.new_search((0.0, 0.0, 6.0))["avoid"]
    kill_reads[watches.KILL_BITS[0]] = 1 << 3
    d.kills(120, kill_reads)
    assert d.s["kill"] == [] and "on now: none" in logs[-1]
    assert all(w in drive.WATCHES for w in watches.KILL_BITS)


@check
def options_of_other_folders():
    """Check that the driver accepts literal options found in Python files elsewhere under port/.
    The scan looks for "--drive-opt" followed by a double-quoted "name=value" with only word characters
    in the name and value."""
    found = []
    for folder, _, names in os.walk(os.path.join(ROOT, "port")):
        if folder.startswith(HERE):
            continue
        for name in (name for name in names if name.endswith(".py")):
            with open(os.path.join(folder, name), errors="replace") as f:
                found += re.findall(r'"--drive-opt",\s*"(\w+=\w+)"', f.read())
    assert found and options.parse_opts(found), found


@check
def options_and_ways_file():
    """Check how the driver reads a route file in the format that port/winplay uses.
    The file replaces the routes for the goals it lists. Other goals keep their usual routes.
    Its avoid lines add to the areas the driver already avoids.
    The driver rejects missing files, malformed way or avoid lines and invalid options.
    It ignores other kinds of lines in the route file."""
    work = scratch()
    ways_path = os.path.join(work, "ways.txt")
    with open(ways_path, "w") as f:
        f.write("# made up\nlevel 52\nstart 1 2 3 4\nstand 28  1 1 -2\nway 12  1 2 -2  3 4 -2\n"
                "way 12  5 6 -2\nhold 13  global 21 not 0  most 600\nway 0  7 8 -4\navoid 0  9 9 1.5\n")
    ways, avoid = options.read_ways(ways_path)
    assert ways == {12: [(1, 2), (3, 4), (5, 6)], 0: [(7, 8)]} and avoid == [(9, 9, 1.5)], (ways, avoid)
    d, _, _ = a_driver(["ways=" + ways_path])
    assert d.ways[12] == [(1, 2), (3, 4), (5, 6)] and d.ways[13] == levels.WAYS[13]
    assert (9, 9, 1.5) in d.o["avoid"] and options.DEFAULTS["avoid"][0] in d.o["avoid"]
    check_waypoint_heights(d)
    with open(ways_path, "a") as f:
        f.write("way 7  1 2\n")
    check_bad_options(("ways=" + ways_path, "ways=" + os.path.join(work, "none.txt")),
                      errors=(ValueError, OSError), message="a bad way file was taken: [%r]")
    check_bad_options(("nothing=1", "stand13=1", "avoid=1,2", "cell"), message="a bad driver option was taken: [%r]")


@check
def search_rounds_half_cells_up():
    """At cell and floor boundaries, halves round toward the higher index even below zero."""
    d, _, _ = fighter([])
    grid = {"anchor": ORIGIN}
    d.o["cell"] = 2.0
    assert d.cell_of(grid, (-1.0, 1.0, 0.0)) == (0, 1)
    assert d.cell_of(grid, (-1.01, 0.99, 0.0)) == (-1, 0)
    assert [d.floor_of(grid, (0, 0, z)) for z in (-1.51, -1.5, 0.5)] == [-2, -1, 1]
