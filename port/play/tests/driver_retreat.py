"""Test how the driver retreats on a low shield, returns to its route and decides when to run instead.
Start with retreat_along_the_trail for the route back through places the unit has visited.
The next group tests known places out of sight. The last group covers failed retreats and runs."""
import math
import struct

from driver import levels, retreat, walk, watches
from driver.enemies import Actor
from driver.geometry import level_box
from driver.levels import level3, level4, level5, level7
from driver.watches import Vitality
from tests.common import AHEAD, ORIGIN, a_driver, box_reads, check, fighter, framed, in_world, load_drive
from tests.driver_levels import at4


@check
def retreat_along_the_trail():
    """Check that the unit retraces its trail to a point where its shield was full, at least
    4 units from where the shield dropped. Losing over 0.15 of body and shield together sends it farther back."""
    d, out, _ = a_driver()
    for x in range(0, 11):
        d.s["vitality"] = Vitality(1.0, 1.0, 1.0, 1.0)
        assert not d.shield(1.0, x * 10, (float(x), 0.0, 0.0), AHEAD)
    d.s["vitality"] = Vitality(1.0, 1.0, 1.0, 0.3)
    assert d.shield(2.0, 120, (10.5, 0.0, 0.0), AHEAD)
    trail = d.s["trail"]
    assert trail[d.s["retreat_i"]][0] == 6.0 and [p[0] for p in d.s["retreat_path"]] == [9.0, 8.0, 7.0, 6.0]
    assert out[-2] == "+0 stick left 0.000 -1.000", out[-3:]
    d.s.pop("pending")
    assert d.shield(2.5, 200, (9.0, 0.0, 0.0), AHEAD) and d.s["retreat_path"][0][0] == 8.0
    for k, x in enumerate((8.0, 7.0)):
        d.s.pop("pending")
        assert d.shield(2.6 + k / 10, 220 + 20 * k, (x, 0.0, 0.0), AHEAD)
    # (what it lost on the way there counts for nothing)
    for tick, body, shield, there in ((300, 0.7, 0.1, 6.0), (304, 0.7, 0.0, 6.0), (308, 0.6, 0.0, 5.0)):
        d.s.pop("pending", None)
        d.s["vitality"] = Vitality(1.0, 1.0, body, shield)
        assert d.shield(tick / 100.0, tick, (6.0, 0.0, 0.0), AHEAD)
        assert trail[d.s["retreat_i"]][0] == there, (tick, d.s["retreat_i"])
    assert trail[d.s["retreat_i"]][0] == 5.0 and [p[0] for p in d.s["retreat_path"]] == [5.0], d.s["retreat_path"]
    # and once more when the shield that came back there falls again
    for tick, shield, to in ((330, 0.6, 5.0), (340, 0.4, 4.0)):
        d.s.pop("pending", None)
        d.s["vitality"] = Vitality(1.0, 1.0, 0.6, shield)
        assert d.shield(3.1, tick, (5.0, 0.0, 0.0), AHEAD) and trail[d.s["retreat_i"]][0] == to, (shield, to)
    # Once the push ends, a shield of at least 0.95 ends the retreat even with places left.
    d.s.pop("pending", None)
    d.s["vitality"] = Vitality(1.0, 1.0, 1.0, 1.0)
    assert not d.shield(3.2, 320, (5.6, 0.0, 0.0), AHEAD) and "retreat" not in d.s and (
        d.s["return"][0][0] > 5.6)
    # places more than 1.0 above the unit (it fell off a ledge on the way back) are left out, both ways
    d.s.update(retreat_path=[(5.0, 0.0, 1.3), (4.0, 0.0, 1.3), (3.0, 0.0, 0.8)], retreat_last=None)
    d.s.pop("pending", None)
    assert d.retreat_step(400, (6.0, 0.0, 0.0), AHEAD) and [p[0] for p in d.s["retreat_path"]] == [3.0]
    d.s.update({"return": [(7.0, 0.0, 1.3), (8.0, 0.0, 1.3)], "return_from": 400})
    d.s.pop("pending", None)
    assert not d.returning(410, (6.0, 0.0, 0.0), AHEAD) and "return" not in d.s


@check
def no_way_forward_over_an_edge():
    """A unit that slips off the sixth level's narrow lane beside a hole, and turns back there, does not go forward again to
    that place. The walk goes on along the known way from the last place with floor. The same at the rim of the ledge
    before the fifth level's platform. On the fourth level no floor is checked, so there the whole way is kept."""
    d, _, _ = a_driver()
    d.begin_level(1.0, 4000, (0.0, 0.0, 70.0), 3012, "a check")
    retreated_to, lane, over_the_hole = (138.1, 5.9, 66.7), (138.2, 4.75, 65.9), (138.3, 3.8, 65.5)
    for level, forward in ((6, [lane]), (4, [lane, over_the_hole])):
        d.s.update(level=level, retreat=4000, retreat_back=[retreated_to, lane, over_the_hole], pending=None)
        assert not d.on_retreat(3.0, 4100, retreated_to, AHEAD, Vitality(1.0, 1.0, 1.0, 1.0))
        assert d.s["return"] == forward, (level, d.s["return"])
    d.begin_level(1.0, 9000, at4(*level5.LEDGE), "aboard5", "a check")
    retreated_to, behind, rim = (at4(x, y, -7.16) for x, y in ((1075.3, 640.6), (1077.3, 639.4), (1077.3, 637.2)))
    d.s.update(retreat=9000, retreat_back=[retreated_to, behind, rim], pending=None)
    assert not d.on_retreat(3.0, 9100, retreated_to, AHEAD, Vitality(1.0, 1.0, 1.0, 1.0))
    assert d.s["return"] == [behind], d.s["return"]


def low_on_shield(goal, foes, trail, **more):
    """A driver of the third level that was just hit, with these enemies about, on a trail along which its shield was
    full, and its log."""
    d, _, log = fighter(foes, hints=0)
    d.s.update(dict({"goal": level3.GOALS.index(goal), "vitality": Vitality(30.0, 70.0, 1.0, 0.3), "hit_at": 1000, "devices": {},
                     "trail": list(trail), "trail_healed": [True] * len(trail)}, **more))
    return d, log


@check
def retreat_after_a_lift():
    """A lift or a fall ends the trail, for its places are out of reach from there; a stair does not."""
    for name, pos, kept in (("a lift", (3.0, 0.0, 4.4), 1), ("a fall", (3.0, 0.0, -2.0), 1), ("a stair", (5.0, 0.0, 1.9), 5)):
        d, _, _ = a_driver()
        for x in range(4):
            d.record_trail((float(x), 0.0, 0.0), 1.0)
        d.record_trail(pos, 1.0)
        assert len(d.s["trail"]) == len(d.s["trail_healed"]) == kept and d.s["trail"][-1] == pos, (name, d.s["trail"])
    # (a fall that is seen every few ticks leaves places in the air on the trail. The trail begins again at the first
    # place that is too far below one of the last six. A climb of 3.0 by jumps of 1.0 is no fall)
    for heights, first in (((0.0, -0.1, -0.8, -1.5, -2.6, -3.3), -2.6), ((0.0, 1.0, 1.0, 2.0, 2.0, 3.0), 0.0)):
        d, _, _ = fighter([])
        for n, height in enumerate(heights):
            d.record_trail((0.55 * n, 0.0, height), 1.0)
        assert d.s["trail"][0][2] == first and len(d.s["trail"]) == len(d.s["trail_healed"]), (heights, d.s["trail"])


@check
def retreat_away_from_enemies():
    """Favor the latest safe point that increases the distance to the nearest enemy. With no separate cover,
    decline a retreat along a full-shield trail if the only route leads too close to the enemy."""
    trail = [(5.0, 0.0, 0.0), (0.0, 1.0, 0.0), (-5.0, 0.0, 0.0), (-1.0, 0.0, 0.0)]
    for foe, back_to in (((-6.0, 0.0, 0.0), (5.0, 0.0, 0.0)), (None, (-5.0, 0.0, 0.0))):
        d, _ = low_on_shield(16, [Actor(0, 62, 3, foe, 1)] if foe else [], trail, hit_at=0)
        assert d.shield(1.0, 1000, ORIGIN, AHEAD) and d.s["retreat_path"][-1] == back_to, (foe, d.s["retreat_path"])
    for foe, back in (((-4.0, 0.0, 0.25), False), ((4.0, 0.0, 0.25), True)):
        d, log = low_on_shield(40, [Actor(0, 60, 3, foe, 3)], [(-5.0, 0.0, 0.0), (-3.0, 0.0, 0.0), ORIGIN],
                               vitality=Vitality(30.0, 70.0, 1.0, 0.4))
        assert d.shield(1.0, 1000, ORIGIN, AHEAD) == back == ("retreat" in d.s), log


def in_play(d, passed, **more):
    """Make the driver d ready for play() at tick 1000, and stop play() from reading the enemies. passed is the last goal
    done. Each further keyword sets that key of d.s."""
    d.actors = lambda *a: None
    d.s.update(more, play=1.0, start_facing_settled=True, max_tick=1000, passed=[(passed, 10)])


@check
def retreat_with_one_at_its_side():
    """On a retreat the driver tries to fight an enemy within 1.5 if the unit has taken a hit in the last 100 ticks.
    For a fight already under way it uses step_away, 2.2 by default, with the same time limit since the hit."""
    for away, on, fights in ((1.4, False, True), (2.1, False, False), (2.1, True, True), (2.6, True, False)):
        d, log = low_on_shield(16, [Actor(0, 62, 3, (away, 0.0, 0.25), 1)], [], vitality=Vitality(1.0, 1.0, 1.0, 0.1))
        in_play(d, 46, retreat=900, hit_at=990, fight={"on": on, "since": 950, "bursts": 0, "pushes": 0, "blows": 0,
                                                       "steps": 0, "dodges": 0, "foes0": 0})
        calls = []
        d.shield, d.fight = lambda *a: True, lambda *a, **k: calls.append(a) or True
        d.play(50.0, 1000, {}, None, ORIGIN, AHEAD)
        assert len(calls) == fights, (away, on, log)


@check
def no_retreat_beside_the_goal():
    """Beside volume 16 the unit skips the shield check even with a low shield. Three units below, it checks."""
    for box_bottom_z, expected_shield_calls in ((0.0, 0), (3.0, 1)):
        d, log = low_on_shield(16, [], [], vitality=Vitality(1.0, 1.0, 1.0, 0.1))
        in_play(d, 46)
        calls = []
        d.shield, d.fight = lambda *a: calls.append(a) or True, lambda *a, **k: False
        reads = box_reads({16: ((1.0, -1.0, box_bottom_z), (1.0, 2.0, 2.0))})
        d.play(50.0, 1000, reads, None, ORIGIN, AHEAD)
        assert len(calls) == expected_shield_calls, (box_bottom_z, calls, log)


# ---- places out of the enemies' sight


def cover_from(goal, at, foe=None):
    """The way to cover from a place on the way to a goal, in the start's frame; [] for none. foe: where an enemy
    stands."""
    d = framed(fighter([])[0])
    d.s.update(goal=level3.GOALS.index(goal), actors=[Actor(0, 62, 3, in_world(d, foe), 3, 2.0)] if foe else [])
    return [d.frame(p) for p in d.cover(in_world(d, at)) or ()]


@check
def cover_of_volume_17():
    """Check the route to the nearest known cover at volume 17, regardless of the unit's trail.
    In each case to is the index in COVER_17 and n is the number of points on the route.
    None and zero mean there is no route to cover."""
    for goal, at, to, n in ((41, (20.8, -45.2, -4.0), 0, 2), (17, (23.4, -46.7, -4.0), 1, 4),
                            (17, (23.4, -48.0, -4.0), 2, 2), (41, (21.4, -44.5, -4.0), 1, 4),
                            (41, (23.25, -50.0, -4.0), 3, 1), (41, (18.2, -44.5, -4.0), 0, 1),
                            (41, (20.3, -52.5, -4.0), 4, 2), (41, (19.75, -45.49, -5.4), None, 0),
                            (40, (19.75, -45.49, -4.0), None, 0), (41, (26.4, -55.8, -4.0), None, 0)):
        way = cover_from(goal, at)
        assert len(way) == n and (to is None) == (not way), (goal, at, way)
        assert not way or math.dist(way[-1], level3.COVER_17[to][0][-1]) < 0.001, (goal, at, way)


@check
def cover_of_other_goals():
    """Check how many points the way to cover has from places before the other goals, 0 for no way.
    Volume 39's platform: down its stair, not from under it; volume 21 by the ramp's own heights, and not from under
    it; the last group's, and volume 31's. A cover place that an enemy stands at is none."""
    for goal, at, n in ((18, (31.1, -63.5, -2.0), 3), (39, (29.0, -63.0, -2.1), 4), (39, (31.0, -63.5, -4.0), 0),
                        (18, (25.0, -62.0, -2.5), 0), (21, (7.5, -76.2, -8.0), 2), (21, (12.0, -81.2, -4.0), 1),
                        ("last", (-38.4, -48.6, -27.0), 3), ("last", (-40.7, -52.7, -27.0), 2),
                        (31, (-7.6, -66.9, -13.0), 2), (31, (-12.4, -65.0, -13.4), 3), (21, (7.5, -76.2, -13.4), 0)):
        assert len(cover_from(goal, at)) == n, (goal, at)
    assert cover_from(17, (18.5, -45.6, -4.0)) and not cover_from(17, (18.5, -45.6, -4.0), foe=(17.0, -43.3, -4.0))


@check
def cover_of_the_fifth_level():
    """Before volume 24, from the way through the yard behind the passage's wall, but not from the far end, where the group
    stands. In the street before volume 72 back to its northwest corner, from the foot of the ramp and from up on it."""
    for goal, at, n in ((2024, (847.0, 775.0, -21.76), 3), (2024, (852.0, 773.6, -21.7), 3), (2024, (858.0, 771.0, -21.82), 0),
                        (2072, (847.5, 868.0, -17.43), 3), (2070, (846.5, 870.0, -16.7), 3), (2070, (847.7, 876.0, -17.43), 2),
                        (2072, (841.0, 860.0, -16.23), 0)):
        d, _, _ = fighter([])
        # begin_level sets the level 5 origin for the subsequent cover query.
        d.begin_level(1.0, 4000, at, goal, "a check")
        d.s["actors"] = []
        assert len(d.cover(in_world(d, at)) or ()) == n, at


@check
def retreat_to_cover():
    """To the cover and, the shield full again, forward to where it fell. The body falling on the way there does not
    send the unit back to an older place of the trail."""
    d, log = low_on_shield(41, [], [])
    framed(d)
    at, by, to = (in_world(d, q) for q in ((20.8, -45.2, -4.0),) + level3.COVER_17[0][0])
    d.s.update(trail=[at], trail_healed=[True], actors=[Actor(0, 60, 3, in_world(d, (24.7, -43.2, -4.0)), 3)])
    assert d.shield(1.0, 1000, at, AHEAD) and "out of sight at (+17.75 -43.20 z-4.00)" in " ".join(log), log
    assert [math.dist(a, b) < 0.001 for a, b in zip(d.s["retreat_path"], (by, to))] == [True, True], d.s
    d.s.update(vitality=Vitality(30.0, 70.0, 0.6, 0.0), pending=None, trail=[ORIGIN, at], trail_healed=[True, True], retreat_i=1)
    assert d.shield(1.5, 1050, at, AHEAD) and "further back" not in " ".join(log), log
    assert len(d.s["retreat_path"]) == 2, d.s["retreat_path"]
    d.s.update(vitality=Vitality(30.0, 70.0, 1.0, 1.0), pending=None)
    assert not d.shield(2.0, 1100, to, AHEAD) and d.s["return"] == [by, at], d.s


@check
def cover_above_the_unit():
    """Up the ramp before volume 21, its cover 2.2 above the unit. A trail point that high would be dropped."""
    d, log = low_on_shield(21, [], [])
    at = in_world(framed(d), (8.4, -79.8, -6.2))
    d.s["trail"], d.s["trail_healed"] = [at], [True]
    assert d.shield(1.0, 1000, at, AHEAD) and len(d.s["retreat_path"]) == 2, (d.s, log)
    assert d.s["pending"]["why"] == "away", d.s["pending"]
    d.s["retreat_cover"] = False
    assert not d.retreat_step(1100, at, AHEAD) and not d.s["retreat_path"], d.s


@check
def cover_first_after_a_set_back():
    """Set back to the same save again, the unit walks to the goal's cover first, even with an enemy near, and waits
    there. The first time, on a run, and where the goal has no cover, it does not."""
    for goal, n, walks, more in ((41, 2, True, {}), (41, 1, False, {}), (40, 2, False, {}), (41, 2, False, {"rush": 990})):
        d, log = low_on_shield(goal, [], [])
        framed(d)
        at, by, to = (in_world(d, q) for q in ((20.8, -45.2, -4.0),) + level3.COVER_17[0][0])
        d.s.update(actors=[Actor(0, 60, 3, in_world(d, (24.7, -43.2, -4.0)), 3)], restored={"tick": 990, "n": n}, **more)
        assert bool(d.cover_first(1000, at, AHEAD)) == walks, (goal, n, more, log)
        if walks:
            assert "to the cover at (+17.75 -43.20 z-4.00)" in " ".join(log), log
            d.s.pop("pending")
            assert d.cover_first(1040, by, AHEAD) and d.s["retreat_path"] == [to], d.s
            d.s.pop("pending")
            assert not d.cover_first(1080, to, AHEAD) and not d.cover_first(1084, at, AHEAD), d.s["restored"]


@check
def blocked_trail_in_both_directions():
    """Skip a point after two failed pushes either way. Only a retreat reports the skipped point."""
    for key in ("retreat_path", "return"):
        d, _, logs = fighter([])
        path = d.s[key] = [(1.0, 0.0, 0.0), ORIGIN, (8.0, 0.0, 0.0)]
        move = d.retreat_step if key == "retreat_path" else d.returning
        for tick, ticks in ((100, 18), (200, 18), (300, 60)):
            assert move(tick, ORIGIN, AHEAD)
            assert d.s["pending"]["target"] == path[0] and d.s["pending"]["n"] == ticks
        assert path == [(8.0, 0.0, 0.0)]
        assert sum("skipped" in line for line in logs) == (key == "retreat_path")


@check
def blocked_retreat_fights():
    """A unit blocked on its way back and still taking hits tries to fight from there, though the enemy is
    farther off than one it would stop for. One that gets on goes on walking."""
    for speed, fights in ((0.0, True), (-0.05, False)):
        d, _, logs = fighter([])
        d.s.update(retreat=1000, retreat_path=[(-50.0, 0.0, 0.0)], vitality=Vitality(30.0, 70.0, 1.0, 0.2))
        fought = []
        d.fight = lambda seconds, tick, *more: fought.append(tick) or True
        for tick in range(1000, 1200, 4):
            pos = (speed * (tick - 1000), 0.0, 0.0)
            d.s.update(hit_at=tick, actors=[Actor(0, 60, 3, (pos[0] + 6.0, 0.0, 0.0), 3, 2.0)])
            assert d.in_danger(1.0, tick, pos, AHEAD, d.goal, None)
        assert bool(fought) == fights and (not fights or 1000 + retreat.PINNED <= fought[0] <= 1120), (speed, fought)
        assert any("the way back is blocked" in line for line in logs) == fights, logs


@check
def retreat_place_not_reached():
    """Check that the driver skips a retreat point it cannot reach.
    When the point is 0.5 above the unit, it also skips later points at that height.
    When the point is only 0.1 above the unit, it keeps the later points."""
    for up, left in ((0.5, [(1.0, 5.0, 0.0)]), (0.1, [(3.0, 0.0, 0.1), (1.0, 5.0, 0.0), (4.0, 0.0, 0.1)])):
        path = [(2.0, 0.0, up), (3.0, 0.0, up), (1.0, 5.0, 0.0), (4.0, 0.0, up)]
        load_drive().Driver.skip_place(path, ORIGIN)
        assert path == left, (up, path)


# ---- where a retreat does not help, and after it

NEAR_ONE = [Actor(0, 60, 3, (4.2, 0.0, 0.0), 3)]


@check
def retreat_from_those_that_cannot_die():
    """At an UNDYING goal the unit can go on after 60 ticks at the end of a retreat, with no retreat for 500.
    It must have taken a hit in the last 60 ticks, with no fight under way and no enemy within step_away."""
    for goal, hit, resumes_route in ((17, 1060, True), (17, 900, False), (40, 1060, False)):
        d, log = low_on_shield(goal, NEAR_ONE, [ORIGIN], vitality=Vitality(30.0, 70.0, 0.9, 0.0), retreat=950, hit_at=hit,
                               retreat_path=[])
        assert d.shield(1.0, 1000, ORIGIN, AHEAD) and d.shield(1.1, 1040, ORIGIN, AHEAD)
        assert d.shield(1.2, 1061, ORIGIN, AHEAD) == (not resumes_route), log
        assert ("those that cannot die: on" in " ".join(log)) == resumes_route, log
        if resumes_route:
            assert not d.shield(1.3, 1200, ORIGIN, AHEAD) and "retreat" not in d.s
            d.s["trail"], d.s["trail_healed"] = [(3.0, 0.0, 0.0)], [True]
            assert d.shield(1.4, 1600, ORIGIN, AHEAD) and d.s["retreat"] == 1600, "a retreat again later"


@check
def retreat_that_is_no_use():
    """After 60 ticks at a retreat's end, a recent hit, a body loss of at least 0.15 and no recent harm to the
    enemy can start a run toward the volume."""
    for body, hit, harm, starts_run in ((0.7, 1060, 0, True), (0.9, 1060, 0, False), (0.7, 990, 0, False),
                                        (0.7, 1060, 1040, False)):
        d, log = low_on_shield(35, NEAR_ONE, [ORIGIN], vitality=Vitality(30.0, 70.0, 0.9, 0.0), retreat=950, retreat_path=[],
                               fight={"harm_at": harm})
        assert d.shield(1.0, 1000, ORIGIN, AHEAD)
        d.s.update(vitality=Vitality(30.0, 70.0, body, 0.0), hit_at=hit)
        assert d.shield(1.2, 1061, ORIGIN, AHEAD) == (not starts_run), (body, log)
        assert ("a run for it" in " ".join(log)) == starts_run, (body, log)
        assert d.rush(1.3, 1400, ORIGIN, 35, None) == starts_run and not d.rush(1.4, 1470, ORIGIN, 35, None), d.s
    # with the shield full again the run is over, long before its time is
    d.run_for(1.5, 2000, ORIGIN, "no use", 400, until_healed=True)
    assert d.rush(1.6, 2100, ORIGIN, 35, None)
    d.s["vitality"] = Vitality(30.0, 70.0, 0.5, 1.0)
    assert not d.rush(1.7, 2150, ORIGIN, 35, None) and "the shield full again" in log[-1], log
    # (in the last fight there is nowhere to run, so the unit can fight without turning back for 500 ticks)
    d, log = low_on_shield(35, NEAR_ONE, [ORIGIN], vitality=Vitality(30.0, 70.0, 0.9, 0.0), retreat=950, retreat_path=[])
    d.s.update(level=7, goal=level7.GOALS.index("boss7"))
    assert d.shield(1.0, 1000, ORIGIN, AHEAD)
    d.s.update(vitality=Vitality(30.0, 70.0, 0.7, 0.0), hit_at=1060)
    assert not d.shield(1.2, 1061, ORIGIN, AHEAD) and "nowhere to run to" in log[-1] and "rush" not in d.s, log
    assert "retreat" not in d.s and d.turn_back_at(1500) == 0.0 < d.turn_back_at(1600)


@check
def retreat_returns():
    """After a retreat: forward again along the places it went back by, then the way from its nearest place."""
    d, sent, _ = a_driver()
    d.s["origin"], d.s["start_facing"] = ORIGIN, 0.0
    assert not d.returning(100, ORIGIN, AHEAD)
    d.s["return"], d.s["return_from"], d.s["known_point"] = [(1.0, 0.0, 0.0), (2.0, 0.0, 0.0)], 100, 7
    assert d.returning(100, ORIGIN, AHEAD) and sent[-2] == "+0 stick left 0.000 1.000", sent
    d.s.pop("pending")
    assert d.returning(130, (1.0, 0.0, 0.0), AHEAD) and d.s["return"] == [(2.0, 0.0, 0.0)]
    d.s.pop("pending")
    assert not d.returning(160, (2.0, 0.1, 0.0), AHEAD) and "return" not in d.s and "known_point" not in d.s


def ahead(off):
    """Return a unit cube with its lower corner at (off, 0, 0).
    The driver measures horizontal distance to the center at (off + 0.5, 0.5)."""
    return level_box((off, 0.0, 0.0), (1.0, 1.0, 1.0))


@check
def run_on_the_last_stretch():
    """Check that the unit runs the last stretch to volume 4 without fighting or retreating.
    The run can start less than 10 horizontal units from the center of the volume. It requires
    at least 0.6 shield, or 0.95 during a retreat. Once it starts, the run can continue even
    with an empty shield for up to 1,200 ticks, enough to travel 60 units."""
    for off, shield, later, runs in ((6.0, 0.96, 0, True), (6.0, 0.96, 1100, True), (6.0, 0.96, 1250, False),
                                     (12.0, 0.96, 0, False), (6.0, 0.9, 0, False)):
        d, sent, log = fighter([Actor(1, 61, 3, (1.5, 0.0, 0.0), 3, 2.0)], hints=0)
        in_play(d, 35, goal=level3.GOALS.index(4), hit_at=995, retreat=990)
        fights = []
        d.fight = lambda *a, **k: fights.append(a) or True
        reads = box_reads({4: ((off, -1.0, -0.5), (1.0, 2.0, 2.0))})

        def play(second, tick, body, shield):
            vitality = struct.pack("<4f", 30.0, 70.0, body, shield)
            d.play(second, tick, dict(reads, **{watches.VITALITY: vitality}), None, ORIGIN, AHEAD)
        play(50.0, 1000, 1.0, shield)
        if later:
            d.s["hit_at"] = 995 + later
            fights.clear()
            play(60.0, 1000 + later, 0.5, 0.0)
        assert (not fights) == runs, (off, shield, later, log)
        assert ("a run for it" in " ".join(log)) == (off < 10.0 and shield > 0.95), (off, shield, later, log)
        assert not runs or "retreat" not in d.s and any("stick left" in l for l in sent[-3:]), (sent, log)


@check
def run_that_rests():
    """On a run through the fifth level's yard with the shield low, the unit goes to the cover beside the way, waits there
    for its shield, and comes out by the way it went in. The run's timer resets throughout the retreat and counts
    the walk out. With more shield left, or farther from the cover, it runs on."""
    near, far = at4(838.0, 780.0, -21.46), at4(851.0, 774.0, -21.7)
    for at, shield, rests in ((near, 0.4, True), (near, 0.5, False), (far, 0.1, False)):
        d, _, log = a_driver()
        d.begin_level(1.0, 4000, at, 2024, "a check")
        d.s.update(actors=[], trail=[at], trail_healed=[True], vitality=Vitality(30.0, 70.0, 1.0, shield), hit_at=5000)
        d.run_for(1.0, 4900, at, "a check", 1200)
        assert bool(d.in_danger(2.0, 5000, at, AHEAD, 2024, None)) == rests, (at, shield, log)
        assert ("retreat" in d.s) == rests, d.s
        if rests:
            corner = d.world((836.2, 784.6, -21.1))
            d.s.update(pending=None, retreat_path=[])
            assert d.in_danger(20.0, 5600, corner, AHEAD, 2024, None) and d.s["rush"] == 5600, log
            d.s.update(vitality=Vitality(30.0, 70.0, 1.0, 1.0), pending=None)
            assert not d.in_danger(21.0, 5700, corner, AHEAD, 2024, None) and len(d.s["return"]) == 3, d.s["return"]
            assert d.in_danger(21.1, 5704, corner, AHEAD, 2024, None) and "retreat" not in d.s and "rush" in d.s, log


@check
def run_over():
    """A run to volume 4 ends at 13 horizontal units from the center. It can continue when the box is unread.
    Begun from a retreat it ends that, and the way is taken up again."""
    d, _, log = fighter([])
    d.s.update(goal=level3.GOALS.index(4), rush=1000, known_point=3)
    assert d.rush(1.0, 1100, ORIGIN, 4, ahead(12.0)) and d.rush(1.0, 1110, ORIGIN, 4, None)
    assert not d.rush(1.0, 1120, ORIGIN, 4, ahead(14.0)) and "the run is over after 120" in log[-1], log
    d.run_for(1.0, 1200, ORIGIN, "near")
    assert d.s["known_point"] == 3
    d.s["retreat"] = 1190
    d.run_for(1.0, 1200, ORIGIN, "from a retreat")
    assert "known_point" not in d.s and "retreat" not in d.s


@check
def run_off_the_platform():
    """On the platform before volume 21, at its lower end: 150 ticks, then a run off it for 200 ticks. None begun
    while it is on its way or once the unit is off it."""
    d, sent, logs = fighter([])
    framed(d).s["goal"] = level3.GOALS.index(21)
    for tick, at, runs in ((1000, (1.9, -70.8, -13.0), False), (1149, (1.9, -70.8, -13.0), False),
                              (1160, (1.9, -70.8, -12.1), False), (1170, (1.9, -70.8, -13.0), False),
                              (1319, (1.0, -70.8, -13.0), False), (1321, (1.0, -70.8, -13.0), True),
                              (1400, (-3.0, -67.2, -13.0), True), (1530, (-5.6, -67.6, -13.0), False)):
        assert d.rush(1.0, tick, in_world(d, at), 21, None) == runs, (tick, logs)
    assert "150 ticks on the platform at its lower end" in " ".join(logs), logs


@check
def trail_goes_on_in_a_run():
    """The places run through are on the trail too: the way back from where a run ends begins there."""
    d, _, _ = fighter([])
    d.s.update(rush=1000, rush_for=900, trail=[ORIGIN], trail_healed=[True], vitality=Vitality(30.0, 70.0, 1.0, 1.0))
    for n in range(1, 8):
        assert d.in_danger(1.0, 1000 + 8 * n, (0.6 * n, 0.0, 0.0), AHEAD, d.goal, None) is False
    assert len(d.s["trail"]) == 8 and "rush" in d.s, d.s["trail"]


@check
def run_goes_on():
    """Check that passing a goal restarts the timer for a run that continues.
    The run ends if the next goal requires a fight. A timed run past armored enemies also ends
    when the current goal is in ARMORED and the next one is outside it."""
    for goal, on in ((1031, True), (1037, False), (1017, True), (1018, False)):
        d, sent, logs = fighter([], face=-1)
        d.s.update({"level": 4, "goal": level4.GOALS.index(goal), "rush": 400, "rush_for": 500,
                     "passed": []})
        d.passed(10.0, 800, ORIGIN, "test")
        assert (d.s.get("rush") == 800) == on and ("rush_for" in d.s) == on, (goal, d.s)
    assert level4.GOALS[level4.GOALS.index(1037) + 1] in levels.FIGHT_FOR


@check
def retreat_push_limits():
    """Trail pushes allow one extra tick before applying the limits. Both directions allow five ticks to finish."""
    d, _, _ = fighter([])
    assert not d.pending_push(0)
    d.s["pending"] = {"t0": 100, "n": 7}
    assert d.pending_push(111) and not d.pending_push(112)
    assert walk.push_ticks(0.66) == 12
    assert [walk.push_ticks(far, least=4, extra=3) for far in (0, 0.66, 100)] == [4, 13, walk.PUSH]


@check
def return_lost_on_run_or_restore():
    """A run and a return to a checkpoint both discard the return path and its progress."""
    d, _, _ = fighter([])
    keys = {"return", "return_last", "return_stuck", "return_from"}
    d.s.update(dict.fromkeys(keys, 1))
    d.run_for(2, 100, ORIGIN, "test")
    assert keys.isdisjoint(d.s)
    d.s.update(dict.fromkeys(keys, 1), max_tick=100, passed=[])
    d.set_back(3, 20, ORIGIN)
    assert keys.isdisjoint(d.s)
