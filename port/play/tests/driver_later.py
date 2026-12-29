"""Check the goals and driver behavior for levels 8 through 15.

Start with later_goals, later_waits and later_lists_by_level to see how a level describes its goals.
The remaining checks cover planning around other players, entering volumes and completing waits.
"""
import math
import struct

from driver import later_play, saves, watches
from driver.enemies import Actor, SWARM
from driver.later_steps import NO_ANSWER
from driver.levels import BY_NUMBER, later, thousand
from driver.objects import POOL_HEADER, POSITION_SIZE, WORLD_MIDDLE
from tests.common import AHEAD, ORIGIN, box_reads, check, load_drive, pool_handle
from tests.worlds import MADE_UP, NoPlanner, made_up_level, one_wait

# A 1 means the step takes a first argument before any other arguments or conditions.
# It can be a point, a route, object or squad numbers, or an object number and a distance.
STEPS = {"wait": 0, "hold": 0, "use": 1, "stand": 1, "keep": 1, "fall": 1, "leap": 1, "board": 1, "aboard": 1, "take": 1,
         "fly": 1, "land": 1, "spring": 1}
# the kinds of conditions, and how many arguments each may have
CONDITIONS = {"global": (1,), "clear": (1,), "device": (2, 3), "structure": (1,), "runs": (1,), "ended": (1,),
              "ticks": (1,), "inside": (1,), "near": (2,), "presses": (1,), "below": (1, 3), "above": (1,),
              "lost": (1,), "again": (1,), "seated": (0,), "afoot": (0,), "dropped": (0,), "at": (1,),
              "checkpoint": (0,)}


def begun(count, goal, pos=ORIGIN, tick=100):
    """Return a driver at the given goal, the command batches it sends and its log.
    count picks the level by its number of trigger volumes, the key of later.LEVELS: 121 is the eighth level, 112 the
    ninth, 107 the tenth, 79 the eleventh and 74 the fourteenth.
    Keep each batch together so the checkpoint test can check its last commands."""
    drive, sent, logs = load_drive(), [], []
    d = drive.Driver(sent.append, lambda: "", logs.append)
    d.later_begin(1.0, tick, count, pos, goal)
    del sent[:]
    return d, sent, logs


@check
def later_conditions_in_order():
    """Watch every condition in order, but stop testing at the first match, even before a stateful check."""
    step = ("wait", ("device", 11, 0.5), ("clear", 8), ("ended", 3))
    with made_up_level(one_wait(door=(step,))):
        d, _, logs = begun(MADE_UP, "door")
        extra = watches.global_spec(8)
        assert d.s["watch_more"] == (*watches.device_specs(11), extra)
        d.s["later_threads"] = {3: 1}
        d.one_step(2.0, 200, {}, ORIGIN, AHEAD, "door")
        assert d.s["ran"] == {3: 200} and d.goal == "door"
        d.one_step(2.1, 203, {extra: 0}, ORIGIN, AHEAD, "door")
        assert d.s["ran"] == {3: 200} and d.goal == "over"
        assert "global 8 clear" in logs[-1], logs


@check
def enemy_car_preference():
    """Give the current car an eight-unit advantage and take the first car in a tie."""
    d = load_drive().Driver(lambda lines: None, lambda: "", lambda text: None)
    targets = []
    d.later_go = lambda seconds, tick, reads, pos, fw, goal, step: targets.append((goal, step["point"]))
    near = (1, (5.0, 0.0, 0.0))
    for distance, expected in ((12.9, 2), (13.0, 1), (13.1, 1)):
        d.s["later_car"] = 2
        cars = [near, (2, (distance, 0.0, 0.0))]
        d.to_car(1.0, 100, {}, ORIGIN, AHEAD, cars)
        assert d.s["later_car"] == expected
        assert targets[-1] == (("foe", expected), dict(cars)[expected])


@check
def seated_actor_position():
    """Follow the unit handle to its world center. Fall back to the actor position on either failed read."""
    d = load_drive().Driver(lambda lines: None, lambda: "", lambda text: None)
    actor = Actor(2, 3, 4, ORIGIN)
    pool, unit, salt, slot = 1000, 2000, 0xabcd, 3
    reads = {watches.actor_specs(2).unit: pool_handle(salt, slot), watches.POOL: pool}
    parts = {}
    d.memory = lambda at, size: parts.get((at, size))
    assert d.middle_of_actor(reads, actor) == ORIGIN
    parts[pool + slot * POOL_HEADER.size, POOL_HEADER.size] = POOL_HEADER.pack(salt, 1, 0, 0, unit)
    assert d.middle_of_actor(reads, actor) == ORIGIN
    parts[unit + WORLD_MIDDLE, POSITION_SIZE] = struct.pack("<3f", 3, 4, 5)
    assert d.middle_of_actor(reads, actor) == (3, 4, 5)
    parts[unit + WORLD_MIDDLE, POSITION_SIZE] = struct.pack("<3f", 3, math.nan, 5)
    assert d.middle_of_actor(reads, actor) == ORIGIN


@check
def later_goals():
    """Check that each goal belongs to just one level.
    A number identifies a trigger volume in that level. A name identifies a wait defined by the level
    or marks its end. The last goal marks the end."""
    assert list(BY_NUMBER) == list(range(3, 8))
    for number, level in BY_NUMBER.items():
        assert level.THOUSAND == thousand(number)
        assert set(later.ALL_GOALS).isdisjoint(level.GOALS)
    levels = later.LEVELS
    assert sorted(lv["thousand"] for lv in levels.values()) == list(range(5000, 13000, 1000))
    assert len(set(later.ALL_GOALS)) == len(later.ALL_GOALS)
    for count, lv in levels.items():
        for g in lv["goals"]:
            assert later.level_of(g) == count, g
            if isinstance(g, int):
                assert 0 <= g - lv["thousand"] < count, g
            else:
                assert (g in lv["waits"]) != g.startswith("over"), g
        assert lv["goals"][-1].startswith("over") and set(lv["waits"]) <= set(lv["goals"]), count
    assert later.level_of("none") is None
    drive = load_drive()
    assert [drive.parse_opts(["resume=%s" % g])["resume"] for g in (7002, "lift9")] == [7002, "lift9"]
    assert drive.parse_opts(["save_at=cut7, 4067"])["save_at"] == "cut7,4067"


def check_step(name, what, rest):
    """Check the arguments of one step and the name and argument count of each condition.
    Remove the step's arguments from rest so that only the conditions remain."""
    place = rest.pop(0) if STEPS[what] else None
    if what in ("fly", "land"):
        assert len(place) > 1 and all(len(p) == 3 for p in place), (name, place)
    elif what == "aboard":
        assert len(place) == 2 and isinstance(place[0], int), (name, place)
    elif place is not None:
        assert len(place) in (3, 4) or all(isinstance(n, int) for n in place), (name, place)
    if what in ("use", "leap") and isinstance(rest[0][0], float):
        # (the side it is used from, or where a jump begins)
        assert len(rest.pop(0)) == {"use": 2, "leap": 3}[what], name
    if what == "spring":
        front, edge = rest.pop(0), rest.pop(0)
        assert math.dist(front, place) > math.dist(edge, place) > 1.0, "the run-up lies before the edge: " + name
    assert rest, name
    for c in rest:
        assert len(c) - 1 in CONDITIONS[c[0]], (name, c)


@check
def later_waits():
    """Each step of a wait is of a kind the driver knows, with what that kind needs."""
    for name, distance, height in (("tube12", 46.0, -15.6), ("tube12b", 44.0, -15.65)):
        start, align, cross = later.LEVELS[later.level_of(name)]["waits"][name]
        assert start[0] == "stand" and start[2] == ("near", start[1], 1.0)
        assert align == ("fall", (*start[1], 3.0), ("near", start[1], 0.2), ("ticks", 300))
        assert cross[0] == "fall" and cross[1][2:] == (height, distance) and cross[2] == ("near", cross[1][:3], 2.5)
    for lv in later.LEVELS.values():
        for name, steps in lv["waits"].items():
            for what, *rest in steps:
                check_step(name, what, rest)
            if steps[-1][0] == "fall" and steps[-1][-1][0] == "again":
                # (a shaft's step for the hole is told by its last condition)
                assert steps[-1][2][0] == "below" and steps[-1][2][1] == steps[-1][1][2] - 2.0, steps[-1]


@check
def later_lists_by_level():
    """What else a level names: its switches between structures, the volumes that count at once, the middle lines
    of goals it has, and columns that carry upwards."""
    for count, lv in later.LEVELS.items():
        switches = lv["switches"]
        assert all(0 <= v < count and a != b for v, a, b in switches), count
        assert len({st for _, a, b in switches for st in (a, b)}) > 1, count
        assert all(isinstance(g, int) and g in lv["goals"] for g in lv.get("at once", ())), count
        assert set(lv.get("middle", {})) <= set(lv["waits"]), count
        for st, columns in lv.get("carried", {}).items():
            assert isinstance(st, int) and all(b[2] > a[2] + 1.0 and math.dist(a[:2], b[:2]) < 2.0
                                               for a, b in columns), (count, columns)


# ---- the plan, and the second player


@check
def people_in_the_plan():
    """Check what the driver tells the planner about nearby actors when the unit gets stuck at a goal.
    It gives their places in "held", so that a way near them costs more. It leaves out swarm creatures, which move
    around. After two blocked routes and every three more for the same goal, it gives neither the actors
    nor the limit on how far the route can drop."""
    planner = NoPlanner(112)
    for held in range(6):
        d, _, _ = begun(112, 6031)
        d.s.update(planner=planner, later_blocks={6031: held},
                   actors=[Actor(1, 0, 2, (2.0, 0.0, 0.0)), Actor(9, SWARM, 2, (0.0, 2.0, 0.0))])
        d.later_go(5.0, 200, {}, ORIGIN, AHEAD, 6031, {"point": (5.0, 0.0, 0.0), "near": 0.5, "most_drop": 1.5})
    for words in ("held", "most_drop"):
        assert [bool(q.get(words)) for q in planner.asked] == [True, True, False] * 2, (words, planner.asked)
    assert planner.asked[0]["held"] == [[2.0, 0.0, 0.0]], planner.asked[0]


@check
def one_left_alone_is_gone_up_to():
    """Check how the driver hunts the last enemy when a script waits for its defeat.
    If bursts do no damage, the driver approaches the skipped enemy and resumes fighting at close range.
    For a nearby enemy it has not skipped, the driver first turns to face it."""
    for far, alone, walks, again in ((4.0, True, True, False), (2.0, True, True, True), (4.0, False, False, False),
                                     (9.0, False, True, False)):
        planner, there = NoPlanner(121), (far, 0.0, 0.0)
        d, _, _ = begun(121, "land8")
        d.s.update(planner=planner, actors=[Actor(8, 7, 3, there, 3, 1.0)], team=1, left_alone={8: there} if alone else {})
        d.look_at = lambda *more: True
        assert d.later_hunt(5.0, 200, {}, ORIGIN, AHEAD), far
        assert bool(planner.asked) == (walks and not again), (far, alone, planner.asked)
        assert (8 in d.s["left_alone"]) == (alone and not again), (far, d.s["left_alone"])


@check
def first_waits_at_a_hole():
    """Check that the first player waits up to 300 ticks at a hole for the second player in a shared campaign.
    The first player goes in immediately when playing alone or when the second player is already near
    the edge, more than 1.5 units below the first player or without a unit."""
    for way, own, most in (("shared", (6.0, 0.0, 0.0), 300), ("shared", (1.0, 0.0, 0.0), 0),
                           ("shared", (1.0, 0.0, -4.0), 0), ("shared", None, 0), ("new", (6.0, 0.0, 0.0), 0)):
        drive = load_drive()
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None, opts=drive.parse_opts(["menus=" + way]))
        d.make_followers()[0].own = own
        waited = next(t for t in range(0, 900, 4) if not d.waits_at_edge(1000 + t, ORIGIN, ("down10a", 2)))
        assert waited == most, (way, own, waited)


# ---- volumes


@check
def volumes_that_count_at_once():
    """Outside a scene, volumes marked "at once" and the volume just before the level's end count on entry.
    Other volumes count after so many ticks inside."""
    for goal, ticks in ((8017, 0), (8015, 0), (8014, later_play.INSIDE)):
        d, _, _ = begun(79, goal)
        reads, tick = box_reads({goal % 1000: ((-1.0, -1.0, -1.0), (2.0, 2.0, 2.0))}), 200
        while d.goal == goal and tick < 270:
            d.later_walk(5.0, tick, reads, ORIGIN, AHEAD, goal)
            tick += 1
        assert tick - 201 == ticks, (goal, tick)


@check
def volume_that_the_unit_stands_too_high_in():
    """The game asks for the unit's middle. With only its feet under the volume's top the goal does not count: the unit steps
    toward the volume's middle, down from what it stands on. Lower it counts as ever."""
    for up, counts in ((1.8, False), (1.5, True)):
        d, _, _ = begun(79, 8014)
        steps = []
        d.step_to = lambda pos, fw, to, *more: steps.append(to)
        reads = box_reads({14: ((-3.0, -1.0, 0.0), (4.0, 2.0, 2.0))})
        for tick in range(200, 202 + later_play.INSIDE):
            d.later_walk(5.0, tick, reads, (0.0, 0.0, up), AHEAD, 8014)
        assert (d.goal != 8014) == counts and bool(steps) != counts, (up, d.goal, steps[:1])
        assert not steps or steps[0][:2] == (-1.0, 0.0), steps[0]


@check
def volume_whose_scene_was_missed():
    """Check that the driver counts a scene volume when the scene moves the unit far away between samples.
    The driver rejects that explanation if the tick goes backward, the unit moves only a short distance
    or the goal is an ordinary volume."""
    for goal, back, away, counts in ((8017, 0, 28.0, True), (8017, 900, 28.0, False), (8017, 0, 3.0, False),
                                     (8014, 0, 28.0, False)):
        d, _, _ = begun(79, goal, tick=1000)
        d.later_go, d.scene_plays = lambda *a: None, lambda reads: False
        reads = box_reads({goal % 1000: ((10.0, -8.0, -1.0), (25.0, 16.0, 8.0))})
        d.later_walk(40.0, 1200, reads, (8.0, 0.0, 0.0), AHEAD, goal)
        d.later_walk(40.3, 1210 - back, reads, (8.0 - away, 0.0, 0.0), AHEAD, goal)
        assert (d.goal != goal) == counts, (goal, back, away)


@check
def volumes_in_a_scene():
    """In a scene nothing is pressed toward a volume; a volume just before the level's end counts when its scene plays,
    though the unit is not seen in there."""
    assert watches.SCENE in load_drive().WATCHES
    scene_flag, adjacent_byte = 0x100, 0x10000
    for goal, over in ((8015, True), (8014, False)):
        d, sent, logs = begun(79, goal)
        d.later_go = lambda *a: sent.append("a walk")
        d.s["later_way"] = {}
        reads = box_reads({goal % 1000: ((50.0, 0.0, 0.0), (2.0, 2.0, 2.0))})
        for k, scene in enumerate((adjacent_byte, adjacent_byte | scene_flag, scene_flag, scene_flag)):
            d.later_walk(5.0, 200 + k, dict(reads, **{watches.SCENE: scene}), ORIGIN, AHEAD, d.goal)
        assert sent.count("a walk") == 1 and not any("a-button" in str(l) for l in sent), sent
        assert (d.goal == "over11") == over == any("its scene plays" in l for l in logs), (goal, logs)


# ---- waits


@check
def keep_to_a_place():
    """At a "keep" the unit goes to the place and stays there, whoever is near. At a "stand" it goes after an enemy."""
    for what, hunts in (("keep", False), ("stand", True)):
        with made_up_level(one_wait(door=((what, (5.0, 0.0, 0.0), ("ticks", 9000)),))):
            d, _, _ = begun(MADE_UP, "door")
            went = []
            d.later_go = lambda seconds, tick, reads, pos, fw, key, to: went.append(to["point"][0])
            d.later_hunt = lambda *more: went.append("hunts") or True
            for tick, x in ((200, 0.0), (210, 5.2), (220, 9.0)):
                d.one_step(2.0, tick, {}, (x, 0.0, 0.0), AHEAD, "door")
        assert went == ([5.0, "hunts", "hunts"] if hunts else [5.0, 5.0]), (what, went)


@check
def cover_behind_a_pillar():
    """On a later level a unit with a low shield goes behind the nearest pillar on its own side of the enemy. From behind
    another pillar, which would stand in its way, and where an enemy is near the place, it takes none."""
    d, _, _ = begun(143, 9075, (393.0, -172.0, -8.8))
    d.s["team"] = 1
    for at, foe, x in ((393.0, 400.0, 387.3), (384.0, 388.0, 379.7), (377.5, 381.0, 372.3), (373.0, 371.5, None)):
        d.s["actors"] = [Actor(0, 224, 3, (foe, -172.0, -9.9), 3, 1.0)]
        way = d.cover((at, -172.0, -9.9))
        assert (way and way[-1][0]) == x, (at, foe, way)
        assert way is None or way[0][1] == -172.0 and abs(way[-1][1] + 172.0) == 1.5, way
    assert d.cover((391.0, -174.0, -8.9)) is None


@check
def wait_for_a_checkpoint():
    """A step can last until the game has made a checkpoint: one made before the step began is not the one it waits for."""
    with made_up_level(one_wait(door=(("wait", ("checkpoint",)),))):
        d, _, _ = begun(MADE_UP, "door")
        for tick, made, over in ((200, None, False), (210, 150, False), (220, 215, True)):
            d.s["checkpoint"] = made
            d.one_step(2.0, tick, {}, ORIGIN, AHEAD, "door")
            assert (d.goal != "door") == over, (tick, made)


@check
def carried_over_in_a_fight():
    """Check that reaching the far bridge ends the wait for the second carrier in level 14.
    A fight can keep the driver from seeing the ride. Once across, the unit has no reason to return
    to the carrier. The wait continues if the unit is still on the starting side."""
    bridge, before = (398.9, -172.3, 99.7), (425.0, -190.0, 99.7)
    for at, over in ((bridge, True), (before, False)):
        d, _, _ = begun(74, "ring14b", at)
        d.fall_in = d.hold_still = lambda *more: None
        for tick in range(200, 230, 5):
            if d.goal == "ring14b":
                d.one_step(2.0, tick, {}, at, AHEAD, "ring14b")
        assert (d.goal != "ring14b") == over, (at, d.s["later_step"])


@check
def steps_after_a_set_back():
    """A set back begins a goal's steps anew, also where the next life comes to them at a later tick than the last one did.
    Otherwise a step with a time limit would be over as it begins, by the clock of the life before."""
    with made_up_level(one_wait(door=(("wait", ("global", 7)), ("wait", ("ticks", 900))))):
        d, _, _ = begun(MADE_UP, "door")
        d.s["later_step"], d.s["max_tick"] = {"door": (1, 1000)}, 1010
        d.set_back(5.0, 500, ORIGIN)
        assert d.step_now("door", 1950) == (0, 1950), d.s["later_step"]


@check
def lift_that_is_up_already():
    """Check that the driver advances past the fourteenth level's lift from a checkpoint at the top.
    Keep the unit at the shaft's head with the lift up. Disable the approach to the foot
    so the test checks whether the height and lift readings let the driver advance."""
    shaft_top = 401.8, -89.6, 112.2
    d, _, logs = begun(74, "lift14", shaft_top)
    d.stand_near = lambda *a: None
    up = {watches.device_specs(158).position: 0.0}
    for tick in range(200, 260, 4):
        if d.goal == "lift14":
            d.one_step(2.0, tick, up, shaft_top, AHEAD, "lift14")
    assert d.goal == 11050, logs


@check
def control_on_its_own_floor():
    """Check the height of the place that the walk to a control leads to. From another floor, lower or higher, it is 0.4
    under the control's middle, whichever side is tried. From the control's own floor a walk to a selected side
    uses the unit's own height. A walk directly to the control uses its middle."""
    for z, side, to in ((27.3, 1, 29.3), (27.3, 0, 29.3), (29.1, 1, 29.1), (29.3, 3, 29.3), (31.0, 3, 29.3)):
        d, _, _ = begun(121, "bridge8")
        asked = []
        d.later_go = lambda *a: asked.append(a[-1]["point"][2])
        d.s["later_use"] = {"key": ("bridge8", 0), "side": side, "presses": 0, "all": 0, "closer": 0, "blocks": 0,
                            "t": 199}
        d.later_walk(5.0, 200, {watches.middle_specs(106).middle: struct.pack("<3f", 5.0, 0.0, 29.7)}, (4.0, -1.0, z),
                     AHEAD, "bridge8")
        assert len(asked) == 1 and abs(asked[0] - to) < 0.01, (z, side, asked)


@check
def control_that_never_answers():
    """After NO_ANSWER presses for nothing the unit goes back to the last checkpoint: something may have come to rest
    before the control. Twice for a goal at most; from then on it only goes on pressing."""
    d, sent, logs = begun(121, "bridge8")
    at, presses = [4.5, 0.0, 29.3], [0]
    d.look_to = d.step_before = lambda *a: False

    def move_unit(*args):
        """Reach the requested point immediately, keeping the unit on its floor."""
        at[:2] = args[-1]["point"][:2]

    d.later_go = move_unit
    reads = {watches.middle_specs(106).middle: struct.pack("<3f", 5.0, 0.0, 29.7)}
    for tick in range(200, 200 + 60 * 6 * NO_ANSWER, 60):
        del sent[:]
        d.later_walk(tick / 30.0, tick, reads, tuple(at), AHEAD, "bridge8")
        if d.s.pop("going_back", None):
            assert tuple(sent[-1][-len(saves.BACK_LINES):]) == tuple(saves.BACK_LINES), sent
            presses.append(0)
        presses[-1] += any("x-button" in l for lines in sent for l in lines)
    assert presses[:2] == [NO_ANSWER] * 2 and len(presses) == 3 and presses[2] > NO_ANSWER, presses
    assert sum("presses for nothing" in l for l in logs) == 2, logs


@check
def stand_on_the_great_car():
    """On the great car, which carries the unit over a gap in the eleventh level, the unit steps back toward the car's
    middle line when it has been pushed off that, no oftener than every 14 ticks."""
    d, _, _ = begun(79, "car11")
    steps = []
    d.push = lambda pos, fw, to, ticks, *_, **k: steps.append((pos, to, ticks))
    for since, y, times in ((200, -39.5, 0), (300, -41.0, 3)):
        for k in range(12):
            d.later_walk(5.0, since + 4 * k, {}, (3.0 * k, y, 312.0), AHEAD, "car11")
        assert len(steps) == times, (y, steps)
    assert all(to[0] == pos[0] and to[1] == -39.3 and 3 <= n <= 12 for pos, to, n in steps), steps


@check
def fights_on_the_great_car():
    """In a fight on the great car no step is made but one straight back to its middle line, whichever side the enemy
    that pushes is on: none over the car's end, nor any while the unit stands in the middle."""
    d, _, _ = begun(79, "car11")
    ways = (0.0, 45.0, 90.0, 180.0, 225.0, 270.0)
    for y, back in ((-39.3, None), (-38.7, 270.0), (-39.9, 90.0)):
        at = (3.0, y, 792.0)
        assert [w for w in ways if d.footing(at, math.radians(w))] == ([] if back is None else [back]), y
        for enemy in ((2.5, y, 792.0), (3.5, y, 792.0), (3.0, y - 0.5, 792.0)):
            f = {"steps": 0}
            d.step_back(f, enemy, at, 200)
            way = math.degrees(f["step"]["way"]) % 360.0 if "step" in f else None
            assert way == back or abs(way - back) < 0.01, (y, enemy, f)


@check
def off_the_raised_car():
    """The car of the tenth level's ride is lifted 2.0 over the landing at its end, where the planner knows no floor:
    the unit goes straight for the place it jumps from, from up there and from the landing itself."""
    for height in (3.2, 1.21):
        d, _, _ = begun(107, "ride10")
        pushes, planned = [], []
        d.push = lambda pos, fw, to, *_, **k: pushes.append(to)
        d.later_go = lambda *a: planned.append(a[-1])
        d.s["later_step"] = {"ride10": (3, 90)}
        d.later_walk(5.0, 100, {}, (-229.4, 142.7, height), AHEAD, "ride10")
        assert not planned and [to[:2] for to in pushes] == [(-222.9, 149.3)], (height, planned, pushes)


HOLE = (10.0, 0.0, 5.0)     # the middle of the made-up shaft's hole, at the height of its rim
SHAFTS = {"name": "made up", "thousand": 90000, "friends": (), "switches": (),
          "goals": ("first", "shaft", 90000, "second", "over"),
          "waits": {"first": (("wait", ("ticks", 5)),), "shaft": later.plug(1, 2, HOLE),
                    "second": later.plug(5, 6, (30.0, 0.0, 1.5))}}


def down_the_shaft(looks):
    """Simulate a descent into the shaft at tick 200 and return the driver and its log.
    Each pair in looks gives a later game tick and the unit's height at that tick."""
    d, _, logs = begun(4, "shaft", HOLE)
    reads = dict(box_reads({0: ((300.0, 0.0, 0.0), (1.0, 1.0, 1.0))}),
                 **{watches.device_specs(n).position: 1.0 for n in (2, 6)})
    d.scene_plays, d.later_go, d.push = lambda reads: False, lambda *a: None, lambda *a, **k: True
    d.s.update(passed=[("first", 100)], later_step={"shaft": (2, 190)})
    d.later_walk(7.0, 200, reads, (10.2, 0.0, 2.62), AHEAD, "shaft")
    assert d.goal == 90000 and d.s["later_shaft"] == ("shaft", HOLE, 200), logs
    for tick, z in looks:
        d.later_walk(tick / 30.0, tick, reads, (10.4, 0.0, z), AHEAD, d.goal)
    return d, logs


@check
def shaft_gone_down_again():
    """Check that the driver retries the shaft when the unit stands on the piston and rides it back to the top.
    It keeps the next goal if the unit is still rising, has reached the shaft floor or returns too late."""
    with made_up_level(SHAFTS):
        d, logs = down_the_shaft([(204, 2.62), (230, 3.4), (260, 5.01), (264, 5.01)])
        assert d.goal == "shaft" and [g for g, _ in d.s["passed"]] == ["first"], logs
        assert "later_shaft" not in d.s and "shaft" not in d.s["later_step"], d.s
        assert any("carried the unit up again" in l for l in logs), logs
        for looks, kept in (([(204, 2.62), (230, 3.4), (260, 4.6), (264, 5.01)], True),
                            ([(204, 2.62), (240, 1.5), (300, 5.01), (304, 5.01)], False),
                            ([(204, 2.62), (2100, 5.01), (2104, 5.01)], False)):
            d, _ = down_the_shaft(looks)
            assert d.goal == 90000 and ("later_shaft" in d.s) == kept, looks
