"""Check level 7's routes, the start of play, the waits up to the core lift and the last building's ramp.

Start with seventh_level_ways for the routes and seventh_level_begins for the opening scene.
See scene_before_the_flight for the transition into the vehicle. The top floor and the flight
itself are in driver_level7_top.py."""
import math

from driver import geometry, levels, watches
from driver.enemies import Actor
from driver.levels import level3, level4, level5, level6, level7
from driver.watches import Vitality
from tests.common import AHEAD, ORIGIN, Waits, a_driver, check, in_world
from tests.driver_levels import level_reads

ROOM, ON_LIFT = (0.3, 109.5, 52.0), (0.5, 83.0, 40.0)
# A script's calls as level_state.py records them: functions by number, the innermost first. f21 is the wait function.
# RUNS represents a running script. WAITING represents one waiting for its own condition.
# An empty string means the driver has no recorded calls for the script.
# The waits of this level only ask whether a script is there and whether its string is empty.
RUNS, WAITING = "f33,f21,f0", "f13,f21,f0"
# Script 224 wakes 221 when the hall's south door is free. Script 208 has yet to start.
BEFORE_SOUTH_DOOR = {208: "", 224: "f5,f21,f0"}
SOUTH_DOOR_FREE = {208: "", 221: "f0", 224: "f6,f21,f0"}
# The room beyond the hall has a separate south door.
ROOM_SOUTH_DOOR, CORE_LIFT_DEVICE = 356, 372
SOUTH = (0.0, -1.0, 0.0)
NO_COMBAT_HEIGHT = -50  # A height limit this far below the unit excludes every nearby enemy.


@check
def seventh_level_ways():
    """Its goals are its own, and their known ways meet except after a lift, a scene, a drop or a flight."""
    goals = [g for g in level7.GOALS if isinstance(g, int)]
    before = level3.GOALS + level4.GOALS + level5.GOALS + level6.GOALS
    assert level7.GOALS[-1] == "end7" and not set(level7.GOALS) & set(before)
    assert all(0 <= g - level7.THOUSAND < level7.VOLUMES and levels.DWELL[g] == 5 for g in goals)
    assert level7.GOALS[level7.GOALS.index("land7") + 1:-2] == level7.UP and len(level7.UP) == 13
    assert levels.WAYS[4016][-2:] == levels.WAYS["mouth7"][:2]
    assert levels.WAYS["mouth7"][:-1] == levels.WAYS["lift7"][:6]
    assert levels.WAYS[4018][-4:] == levels.WAYS[4019][:4]
    assert levels.WAYS[4019] == levels.WAYS[4020][:-2]
    # The return through the tower retraces the lower hall and both stairs between different endpoints.
    hall = levels.WAYS[3064][:-2]
    lower = levels.WAYS[3062][:-1]
    upper = levels.WAYS[3058][-3:] + levels.WAYS[3059][2:4]
    assert levels.WAYS[4068][:-1] == hall[::-1]
    assert levels.WAYS[4067] == lower[::-1]
    assert levels.WAYS[4076][:5] == upper[::-1]
    # from the bridge at the shaft's foot, where the game saves, every way goes through the door at its end, y 82.2,
    # first
    for g in (4018, 4019, 4020):
        way = levels.WAYS[g]
        k = min(range(len(way)), key=lambda i: math.dist(way[i][:2], (-4.2, 82.3)))
        assert abs(way[k][1] - 82.1) < 0.3 and way[k][0] > -7.9, (g, way)
        assert any(q[0] < -8.5 and abs(q[1] - 82.1) < 0.3 for q in way[k:]), (g, way)
    last = (1.08, 136.01, 53.9 - level6.START[2])
    bare = {"cut7", "down7", "scene7", "fly7", "land7", "boss7"}        # (a place's own way, a flight, a scene)
    for g in level7.GOALS[:-1]:
        if g in bare:
            assert g not in levels.WAYS, g
            continue
        # (after a lift, a scene, a drop, a flight)
        way, first = levels.WAYS[g], g in (4018, 4035, "core8", 4050, 4057)
        assert first or min(math.dist(last[:3], q[:3]) for q in way) < 4.0, (g, last, way)
        for a, b in zip(way, way[1:]):
            # (the way down in the core goes over its ramps' sides)
            long, up = geometry.flat(a, b), b[2] - a[2]
            assert 0.2 < long < 9.0 and (-3.0 if g == "core8" else -2.5) < up < 0.05 + 0.5 * long, (g, a, b)
        last = way[-1]


@check
def seventh_level_begins():
    """Where its opening scene puts the unit, after the sixth level and by the level list."""
    for from_sixth in (True, False):
        d, _, logs = a_driver([] if from_sixth else ["resume=4013"])
        d.s["level_seen_at"], seconds = 1.0, 6000.0
        if from_sixth:
            d.begin_level(1.0, 50000, (121.87, -1.94, 75.0), 3003, "a check")
            d.s.update(goal=len(level6.GOALS) - 1, passed=[(3121, 75922)])
            d.sample(seconds, 75933, level_reads((1.61, 138.9, 53.91), level6.VOLUMES, SOUTH))
        for tick in (0, 60, 727, 2):                                        # (the opening scene, the unit 7.4 away)
            seconds += 2.0
            d.sample(seconds, tick, level_reads((5.69, 130.24, 53.91), level7.VOLUMES, SOUTH))
            assert d.level != 7, logs
        for tick in (5, 30, 60):
            seconds += 2.0
            d.sample(seconds, tick, level_reads((1.08, 136.01, 53.91), level7.VOLUMES, SOUTH))
        assert d.level == 7 and d.goal == 4013 and "the seventh level's play begins" in "\n".join(logs), logs


@check
def seventh_level_has_its_own_rules():
    """Its friends; and what the sixth level has of vehicles, narrow floors and ways to enemies
    does not reach into it."""
    d = Waits(4013).d
    assert [d.enemy(team) for team in (1, 2, 3, 6, 7)] == [False, True, False, True, False]
    assert d.rides() == {} == d.rides(every=True)
    assert d.footing((125.0, 6.0, 69.4), math.pi / 2, 0.8)
    assert d.hunt_way((130.0, 8.3, 40.7), (130.0, 0.3, 38.7)) is None


# ---- down to the hall under the ledge


@check
def first_room_is_won():
    """The unit waits for the first room's far door to clear and goes back to the stand if it goes on too early.
    It can hunt while it waits. The wait ends when script 171 ends, script 168 runs or the door is half open."""
    w = Waits("hall7")
    d = w.d
    for tick, threads in ((500, {}), (550, {168: "", 171: ""}), (600, {168: "", 171: RUNS})):
        d.s["threads"] = threads                        # (not seen yet; there, but not woken; under way)
        assert w.stands("hall7", ROOM, tick), tick
    d.s.update(goal=level7.GOALS.index(4016), passed=[("hall7", 590)])
    assert w.stands(4016, ROOM, 610, at="hall7") and d.goal == "hall7"
    d.s["threads"] = {202: RUNS}
    assert w.passes("hall7", ROOM, 640)


@check
def enemies_of_the_first_room():
    """Pursue an enemy only if it is inside the first room and no more than 2.5 above the unit."""
    d = Waits("hall7", left_alone={}).d
    d.approach = lambda *a, **k: False
    for place, gone_to in (((3.0, 100.0, 52.0), True), ((0.0, 90.0, 52.0), False), ((3.0, 100.0, 57.0), False)):
        d.s.update(hunted=None, actors=[Actor(5, 0, 6, place, 2, 1.0)])
        assert bool(d.hunt(1.0, 700, ROOM, AHEAD, 16.0)) == gone_to, place


@check
def passage_is_held():
    """The unit holds the end of the passage for 240 ticks without a nearby enemy.
    It also moves on after more than 3,600 ticks since the previous goal or if its y coordinate
    is below 86 or its height is below 51."""
    w, foe = Waits("mouth7", since=700), [Actor(5, 0, 6, (0.0, 82.0, 52.0), 2, 1.0)]
    for tick, who, done in ((710, foe, False), (1000, foe, False), (1100, [], False), (1230, [], False),
                            (1245, [], True)):
        w.d.s["actors"] = who
        assert w.matches_wait("mouth7", level7.LIFT_MOUTH, tick, done), tick


@check
def lift_in_the_shaft():
    """The unit goes onto the middle of the lift's plate, rests there on the way down and passes the goal at the shaft's
    foot. From the plate's side it is pushed back to the middle every 40 ticks. The lift handler skips the delay
    if the clock goes back before the previous push."""
    w = Waits("lift7")
    pushed = []
    w.d.push = lambda pos, fw, to, *_: pushed.append(to)
    assert w.stands("lift7", (0.2, 93.0, 52.0), 800)
    assert w.wait("lift7", ON_LIFT, 900) and w.rested.pop() and not w.stood + w.passed + pushed
    for tick, pushes in ((950, True), (970, False), (990, True), (700, True)):
        assert w.wait("lift7", (4.0, 83.0, 40.0), tick) and bool(pushed) == pushes and not w.stood + w.passed, tick
        assert not pushes or pushed.pop()[0] == 0.0, tick
        w.rested.clear()
    assert w.passes("lift7", (0.5, 83.0, 22.0), 990) and not pushed and not w.wait(4018, ON_LIFT, 990)
    assert [w.d.in_shaft(q) for q in ((0.0, 83.0, 40.0), (-7.0, 82.0, 22.0), (-9.7, 82.0, 22.0),
                                      (0.0, 91.0, 52.0))] == [True, True, False, False]


@check
def drop_behind_the_core():
    """Walk to the route's last point before stepping over the shaft's edge."""
    w = Waits("fall7")
    assert w.stands("fall7", (0.1, 13.1, 25.0)) and w.place == levels.WAYS["fall7"][-1]
    assert w.wait("fall7", (0.1, 14.6, 25.0), 210) and w.d.s["pending"]["why"] == "drop"
    assert w.passes("fall7", (0.1, 15.5, 14.8), 250)


@check
def off_the_lift_s_lip():
    """While the lift goes, the unit jumps back to the middle from each of the plate's three sills and from its open north
    end. A sill is a gap in the curb round the plate, 0.3 lower. The west one counts over the bridge too. The jump comes
    before a fight or the rest after a setback and is not broken off. There is none from the safe part of the plate,
    none while the lift stands at the top or at the shaft's foot, and none on another goal."""
    d, jumps = Waits("lift7").d, []
    d.push = lambda pos, fw, to, *_, jump=False: jumps.append((to[0], jump)) or d.s.update(pending={"t0": 900, "n": 16})
    for goal, pos, made in (("lift7", (5.1, 82.0, 30.1), True), ("lift7", (-5.1, 82.0, 30.1), True),
                            ("lift7", (-1.8, 78.5, 30.1), True), ("lift7", (0.0, 87.4, 30.4), True),
                            ("lift7", (3.7, 81.1, 30.4), False), ("lift7", (-4.0, 82.0, 30.4), False),
                            ("lift7", (2.0, 83.0, 30.4), False), ("lift7", (5.1, 82.0, 51.5), False),
                            ("lift7", (5.1, 82.0, 21.7), False), (4018, (5.1, 82.0, 30.1), False)):
        assert d.off_the_lip(900, pos, 0.0, goal) == made == bool(jumps), (goal, pos)
        if made:
            assert jumps.pop() == (0.0, True) and d.in_a_jump(910)
    d.s.update(max_tick=1000, restored={"tick": 990, "n": 3}, vitality=Vitality(1, 1, 1.0, 0.5))
    d.play(9.0, 1010, {watches.VOLUMES: level7.VOLUMES}, None, (5.1, 82.0, 30.1), (0.0, 1.0, 0.0))
    assert jumps == [(0.0, True)], "before the stand after a set back"


@check
def steps_over_the_bridge():
    """The bridge to the west side hall is floor for a fight's step at its own height, and not for one from the lift that is
    still over it."""
    d = Waits("lift7").d
    for x, height, floor in ((-7.0, 22.0, True), (-7.0, 30.0, False), (-5.2, 22.0, True), (-5.2, 30.0, False),
                             (-7.0, 51.8, False), (-4.0, 22.0, True), (-4.0, 30.0, True)):
        assert d.tower_footing((x, 82.1, height)) == floor, (x, height)


@check
def no_way_back_from_below():
    """Once the unit is on the lift, and once on the floor of the hall under the ledge, its trail begins again; what it
    walks there is kept, a jump too."""
    d = Waits("lift7").d
    for tick, pos, key, kept, there in ((1250, (0.4, 90.8, 52.0), "plate7", True, False),
                                        (1260, (0.4, 86.0, 51.8), "plate7", False, True),
                                        (1270, (0.0, 83.0, 46.0), "plate7", True, True),
                                        (1280, (-9.8, 64.0, 22.0), "floor7", True, False),
                                        (1290, (-4.5, 61.4, 20.0), "floor7", False, True),
                                        (1300, (-3.0, 60.0, 21.2), "floor7", True, True)):
        d.s.update(trail=[pos], retreat=1)
        d.plate(tick, pos)
        assert (d.s["trail"] == [pos]) == kept == ("retreat" in d.s) and bool(d.s[key]) == there, (tick, d.s["trail"])


@check
def steps_beside_the_shaft():
    """A fight's step ends on the bridge beside the lift's foot and on the plate, not over their sides, nor over those
    of the gangway to that lift or its end."""
    d = Waits("lift7").d
    for at, way, reach, good in (((-7.4, 80.69, 22.01), 0.0, 1.1, False), ((-6.5, 82.1, 22.01), 180.0, 0.6, True),
                                 ((-6.5, 81.9, 22.01), -90.0, 0.6, False), ((-6.5, 82.1, 22.01), -90.0, 1.1, False),
                                 ((0.0, 83.0, 22.01), 0.0, 1.1, True), ((3.6, 83.0, 22.01), 0.0, 1.1, False),
                                 ((-9.6, 80.0, 22.01), 90.0, 1.1, True), ((-0.2, 89.0, 52.01), 180.0, 1.1, False),
                                 ((-0.2, 89.0, 52.01), 0.0, 1.1, False), ((0.2, 88.8, 52.01), -90.0, 1.1, False),
                                 ((-0.2, 89.0, 52.01), 90.0, 1.1, True), ((0.2, 90.5, 52.01), 90.0, 1.1, True)):
        assert d.footing(at, math.radians(way), reach) == good, (at, way, reach)


@check
def nothing_left_to_fire():
    """On the way to the weapons, fight only enemies within 1.2 units when out of ammunition.
    The same limit applies near the lift's edge even with ammunition, so the unit can move back to the middle."""
    for goal, x, rounds, near, fights in ((4018, 0.0, (40, 0), 3.0, True), (4018, 0.0, (0, 0), 3.0, False),
                                          (4018, 0.0, (0, 0), 1.0, True), ("lift7", 0.0, (40, 0), 3.0, True),
                                          ("lift7", 0.0, (0, 0), 3.0, False), ("lift7", 3.0, (40, 0), 3.0, False),
                                          ("lift7", 3.0, (40, 0), 1.0, True), ("yard7", 0.0, (40, 0), 3.0, True),
                                          ("yard7", 0.0, (0, 0), 3.0, False)):
        d, _, _ = a_driver()
        d.begin_level(1.0, 100, ORIGIN, goal, "a check")
        d.s.update(team=1, rounds=rounds, hit_at=995, actors_at=1000, weapon=0x30001, actors_read=1000,
                   actors=[Actor(5, 16, 5, (x + near, 83.0, 22.0), 3, 1.0)], plate7=goal == "lift7")
        assert bool(d.fight(1.0, 1000, (x, 83.0, 22.0), AHEAD)) == fights, (goal, x, rounds, near)


@check
def weapon_in_the_last_fight():
    """With nothing left to fire, the unit goes to one of the last room's weapons even under fire, from where the game
    sets it back to. With rounds left it does not."""
    for rounds, goes in (((0, 0), True), ((40, 0), False)):
        d, _, log = a_driver()
        d.begin_level(1.0, 100, ORIGIN, "boss7", "a check")
        at = tuple(d.unframe((128.7, 1.3))) + (d.s["origin"][2] + 40.0 - level6.START[2],)
        d.s.update(rounds=rounds, hit_at=995, vitality=Vitality(30.0, 70.0, 1.0, 0.6))
        assert bool(d.take(1000, at, AHEAD)) == goes, (rounds, log)
        assert not goes or geometry.flat(d.frame(d.s["take"]["place"]), (134.82, 1.07)) < 0.01, d.s["take"]


# ---- the hall and the room behind it


@check
def hall_under_the_ledge():
    """Check that the unit waits for its shield to recover and for script 221 to signal that the south door is free.
    The driver remembers the tick of the first signal even when the script's string becomes empty.
    Restoring a save from before that tick sends the unit back to the stand until the door is free again."""
    w, full, low = Waits("yard7"), Vitality(30.0, 70.0, 1.0, 1.0), Vitality(30.0, 70.0, 1.0, 0.4)
    d, at = w.d, level7.YARD
    d.s["threads"] = BEFORE_SOUTH_DOOR
    assert w.stands("yard7", at, 650)
    d.s.update(threads=SOUTH_DOOR_FREE, vitality=low)
    assert w.stands("yard7", at, 655)
    d.s.update(threads={208: "", 221: ""}, vitality=full)
    assert w.passes("yard7", at, 660)
    d.s.update(goal=level7.GOALS.index(4022), passed=[("yard7", 655)])
    assert w.stands(4022, at, 400, at="yard7") and d.goal == "yard7"
    d.s.update(goal=level7.GOALS.index(4022), passed=[("yard7", 655)], threads={208: "", 221: "f0"})
    assert not w.wait(4022, at, 410) and d.s["south7"] == 410 and not w.wait(4022, at, 700) and not w.stood + w.passed


@check
def cover_of_the_seventh_level():
    """Check the routes to cover in two rooms. In the hall under the ledge they lead behind the wall at its north end, by
    the unit's own side. There is none from the ledge. In the room behind the hall they lead to the corners beside its
    south door."""
    d = Waits("yard7").d
    for at, first, count in (((-2.7, 55.0), (-3.1, 61.0), 4), ((2.7, 55.0), (3.1, 61.0), 4),
                             ((-2.5, 64.0), (-3.0, 65.0), 3)):
        way = d.cover(at + (20.0,))
        assert way and len(way) == count and math.dist(way[0][:2], first) < 0.01, (at, way)
        assert math.dist(way[-1], level7.YARD) < 0.05, (at, way)
    assert d.cover((-9.8, 64.0, 22.0)) is None
    d.s["goal"] = level7.GOALS.index(4024)
    for at, last, count in (((0.1, 33.0), (2.0, 38.7), 3), ((0.5, 38.0), (2.0, 38.7), 1),
                            ((-1.5, 40.0), (-2.0, 38.9), 1)):
        way = d.cover(at + (20.0,))
        assert way and len(way) == count and math.dist(way[-1][:2], last) < 0.01, (at, way)


@check
def room_between_two_doors():
    """Wait in the corner for 300 ticks after script 233 starts or the door opens, and until the shield
    recovers. If the unit is already past the door, move on immediately."""
    w = Waits("door7")
    for tick, door, runs, shield, done in ((670, 0.0, "", 1.0, False), (700, 0.0, "f16,f21,f0", 1.0, False),
                                           (900, 0.6, "f0", 1.0, False), (1010, 0.0, "", 0.6, False),
                                           (1020, 0.0, "", 1.0, True), (640, 0.0, "", 1.0, False),
                                           (660, 0.6, "", 1.0, False), (965, 0.0, "", 1.0, True)):
        w.d.s.update(devices={ROOM_SOUTH_DOOR: door}, threads={233: runs}, vitality=Vitality(30.0, 70.0, 1.0, shield))
        assert w.matches_wait("door7", level7.DOOR, tick, done), tick
    assert w.passes("door7", (0.1, 36.0, 20.0), 1100)


# ---- the core


@check
def core_is_won():
    """The unit visits the core door and can then hunt until a script signals the end of the scene. After a spell
    without nearby enemies it presses A to skip the scene. The driver clears the trail because the scene moves the unit."""
    w, foe = Waits("core7", left_alone={}, trail=[ORIGIN], trail_healed=[True]), [Actor(5, 59, 6, (8.3, 3.0, 25.0), 2, 1.0)]
    for tick, who, runs, presses, done in ((2000, foe, "", 0, False), (2290, [], "", 0, False),
                                           (2310, [], "", 1, False), (2400, [], "", 1, False),
                                           (2470, [], "", 2, False), (2480, [], "f15,f21,f0", 2, True)):
        w.d.s.update(actors=who, threads={236: runs, 252: WAITING}, vitality=Vitality(1, 1, 1.0, 0.5 if who else 1.0))
        assert w.matches_wait("core7", level7.CORE_DOOR, tick, done), tick
        assert w.presses("press a-button") == presses, (tick, w.lines_sent)
    assert w.d.s["trail"] == [] == w.d.s["trail_healed"]


@check
def enemies_of_the_core():
    """Visit the stand at the door before pursuing enemies inside the core. Go around the middle on the
    target's side and keep pursuing after leaving the stand."""
    w = Waits("core7", left_alone={}, threads={236: "", 252: WAITING}, actors=[Actor(5, 59, 6, (8.3, 3.0, 25.0), 2, 1.0)])
    for x, side in ((8.3, 1), (-8.5, -1)):
        way = w.d.hunt_way((x, -0.5, 25.0), level7.CORE_DOOR)
        assert way and way[1][1] == -9.1 and all(q[0] * side >= 0 for q in way[2:]), way
        assert geometry.flat(way[-1], (x, -0.5)) < 4.0, way
    hunts, w.d.hunt = [], lambda *_: hunts.append(1) or True
    for at, hunted in (((1.0, -14.0, 25.0), False), (level7.CORE_DOOR, True), ((1.0, -5.0, 25.0), True)):
        assert w.wait("core7", at, 2600) and bool(hunts) == hunted == (not w.stood), (at, hunts, w.stood)
        hunts.clear()
        w.stood.clear()


@check
def places_that_are_run_through():
    """Run past the flying enemies and hold fire on the way to the core lift. In the last building a push
    can last up to 60 ticks. On the route to 4030 the limit is 14."""
    max_enemy_height, retreat_shield = levels.DASH[4035]
    assert max_enemy_height == 1.2 and retreat_shield == 0.25
    assert 4053 not in levels.DASH and "ride7" in levels.NO_PASSING_SHOTS
    for goal in ("ride7", "core8", 4049, "fall7", 4050, 4051):
        max_enemy_height, _ = levels.DASH[goal]
        assert max_enemy_height < NO_COMBAT_HEIGHT, goal
    assert {4018, 4035} <= set(levels.NO_PEN)
    for goal, i, longest in ((4067, 2, 60), (4030, 1, 14)):
        d, pushes, way = Waits(goal, known_point=i, known_fails=0).d, [], levels.WAYS[goal]
        here, to, end = (in_world(d, q) for q in (way[i], way[i + 1], way[-1]))
        d.push = lambda pos, fw, target, ticks, *_, **__: pushes.append(ticks) or d.s.update(pending={}) or True
        long = geometry.flat(here, to)
        ahead = (to[0] - here[0]) / long, (to[1] - here[1]) / long, 0.0
        d.approach(goal, geometry.box_at(end, 1.0, 1.0), here, ahead, 4000, 1.0)
        assert pushes and (pushes[0] > 14) == (longest > 14) and pushes[0] <= longest, (goal, pushes, long)


@check
def ramp_of_the_last_building():
    """Check when the unit leaves cover behind the corner to climb the ramp.
    After 120 ticks it can leave if squads 109 and 110 are gone and the shield has recovered.
    After 1,200 ticks it can leave the corner regardless of the squads or shield.
    A setback to before the wait began restarts it. The unit skips the wait on the ramp.
    From the floor before the ramp it follows a known route back to the corner even after the timeout."""
    w = Waits(4067)
    for tick, squads, shield, z, held in ((5000, (109, 110), 1.0, 28.0, True), (5100, (), 1.0, 28.0, True),
                                          (5130, (), 1.0, 28.0, False), (5130, (), 0.5, 28.0, True),
                                          (5400, (110, 143), 1.0, 28.0, True), (5400, (143,), 1.0, 28.0, False),
                                          (5500, (110,), 1.0, 29.5, False), (6200, (110,), 1.0, 28.0, False),
                                          (4900, (), 1.0, 28.0, True)):
        w.d.s.update(actors=[Actor(i, squad, 4, (151.0, -2.0, 29.4), 0) for i, squad in enumerate(squads)],
                     vitality=Vitality(1, 1, 1.0, shield))
        assert bool(w.wait(4067, (155.5, -8.0, z), tick)) == held, (tick, squads)
        assert [place[:2] for _, place in w.stood] == ([level7.RAMP_LEE[:2]] if held else []), (tick, squads, w.stood)
        w.stood.clear()
    assert w.wait(4067, (146.5, -2.0, 26.5), 6900) and w.stood[0][1][:2] == level7.RAMP_LEE[:2], w.stood
    # (the pocket beside the stair is near the corner, but a wall is between: the unit goes round, however long it stood)
    pocket = (156.0, -5.26, 27.95)
    assert w.wait(4067, pocket, 9000) and w.wait(4067, pocket, 10300) and len(w.stood) == 3, w.stood
    way, (out, joins) = level7.WORLD_WAYS["lee7"], levels.LEADS["lee7"][0]
    assert geometry.flat(out[0], pocket) < 0.1 and geometry.flat(out[-1], way[joins]) < 2.5 and joins == len(way) - 2
    assert way[-1] == level7.RAMP_LEE and max(math.dist(a, b) for a, b in zip(way, way[1:])) <= 4.5, way


@check
def way_back_to_the_ramps_corner():
    """Check how the driver switches from climbing the ramp to returning to cover behind the corner.
    It clears its progress up the ramp once. Later samples keep its progress on the route
    back to the corner."""
    w = Waits(4067, walk_way=(4067, ()), known_point=0, known_line=0, vitality=Vitality(1, 1, 1.0, 0.5))
    assert w.wait(4067, (155.5, -8.0, 28.4), 5000) and w.stood, "it waits"
    assert not {"walk_way", "known_point", "known_line"} & set(w.d.s), w.d.s
    w.d.s["known_point"] = 13
    assert w.wait(4067, (155.5, -8.0, 28.4), 5010) and w.d.s["known_point"] == 13, "the corner's own way goes on"


@check
def scene_before_the_flight():
    """Check that the driver starts the flight even if the scene begins before the driver counts volume 53 as reached.
    The scene puts the unit in the flying vehicle high above open space. The unit stays aboard because no road
    from another level leads anywhere here. The driver passes goals 4053 and scene7 and starts fly7.
    After the flight the driver stops steering even if the seat reading remains."""
    d, lines_sent, _ = a_driver()
    d.begin_level(1.0, 100, ORIGIN, 4053, "a check")
    d.look = None
    lines_sent.clear()
    seat = {"handle": 0xe1000009, "seat": 0, "place": (6.5, -24.3, 14.9), "speed": AHEAD, "forward": AHEAD, "up": AHEAD}
    d.s.update(seat=seat, view=(0.0, 0.0), facing=AHEAD, globals={}, actors=[], team=1)
    assert not d.unwanted(200, {}, seat["place"]) and not lines_sent, lines_sent
    assert d.off_foot(1.0, 200, {}, seat["place"], AHEAD) and d.goal == "fly7" and "ride" not in d.s, (d.goal, d.s)
    d.s["goal"] = level7.GOALS.index("land7")
    lines_sent.clear()
    assert not d.off_foot(1.0, 210, {}, seat["place"], AHEAD) and "ride" not in d.s, d.s
    assert not any("button" in line or "left 0 1" in line for line in lines_sent), lines_sent
    w = Waits(4053)
    assert not w.wait(4053, (0.1, -10.7, 12.0)) and not w.passed, "on foot it walks there"


@check
def lift_in_the_core():
    """Check how the unit boards and starts the core lift.
    It waits beside the lift until it comes down, then moves onto the plate and looks at the control.
    It presses the action button every 120 ticks until the lift rises. It steps toward the control
    before the second press. If the unit is back below the lift, the driver returns to the approach route."""
    w = Waits("ride7")
    w.slow_look(looks=1)
    at = level7.CORE_LIFT
    for tick, pos, lift, place, presses in ((3000, (-0.1, 8.5, 30.0), 0.04, level7.CORE_LIFT_SIDE, 0),
                                            (3100, (-1.9, -4.3, 32.1), 0.0, at, 0), (3210, at, 0.0, None, 1),
                                            (3300, at, 0.0, None, 1), (3340, at, 0.0, None, 2)):
        w.d.s["devices"] = {CORE_LIFT_DEVICE: lift}
        assert w.wait("ride7", pos, tick) and not w.passed, tick
        assert [q[:2] for _, q in w.stood] == ([place[:2]] if place else []), (tick, w.stood)
        assert w.presses("press x-button") == presses, (tick, w.lines_sent)
        w.stood.clear()
    first, step = w.lines_sent.index("+2t press x-button 30t"), "+0 stick left 0 0.6"
    assert w.lines_sent.count(step) == 1 and w.lines_sent.index(step) > first, w.lines_sent
    # After stepping toward the control, allow 240 ticks before returning to the middle of the plate.
    beside = (0.0, 1.2, 32.4)
    assert w.wait("ride7", beside, 3350) and not w.stood and w.stands("ride7", beside, 3600)
    assert w.passes("ride7", (0.0, 0.5, 38.0), 3400) and set(w.looks) == {level7.CORE_LIFT_CONTROL}
    w.d.s["passed"] = [(4035, 2900)]
    assert w.wait("ride7", (3.0, -2.0, 25.0), 3500) and w.d.goal == 4035 and not w.d.s["passed"] and not w.stood
