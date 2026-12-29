"""Test the third level's waits, fights and weapon pickups, then check behavior shared across levels.
Start with door_before_volume_2 and the helper waiting(), which the door tests use. The helpers at4 and
level_reads also serve the tests of other levels. The last tests cover weapon routes, returns to a
checkpoint when trapped and the state that survives a level change."""
import math
import struct

from driver import levels, saves, watches
from driver.enemies import Actor
from driver.geometry import level_box
from driver.levels import level3, level4, level5, level6, level7
from driver.watches import Vitality
from tests.common import AHEAD, ORIGIN, a_driver, check, fighter, framed, in_world, load_drive


def at4(*q):
    """Convert a position in the start frame shared by levels 4 and 5 to world coordinates."""
    return tuple(a + b for a, b in zip(level4.START, q))


def level_reads(place, count, facing=AHEAD):
    """Pack the unit's world position and facing alongside the level's volume count."""
    return {watches.VOLUMES: count, watches.PLACE: struct.pack("<3f", *place),
            watches.FACING: struct.pack("<3f", *facing)}


def waiting(passed, **state):
    """A driver of the third level that has passed one goal at tick 1000, at places of its start's frame."""
    d = fighter([])[0]
    d.s.update(state, passed=[(passed, 1000)])
    return d


@check
def door_before_volume_2():
    """It opens by the script's global 36, or is seen open by its device; 1,500 ticks are waited at most, and none
    where nothing of it is read. The walk goes on meanwhile to the ramp's foot, by its known way and no search."""
    assert waiting(46).hold(2, 1100) is None
    for opened, device, tick, holds in ((0, 0.0, 1100, True), (0, 0.0, 2500, False), (1, 0.0, 1100, False),
                                        (0, 0.8, 1100, False)):
        d = waiting(46, globals={36: opened}, devices={416: device})
        held = d.hold(2, tick)
        assert ("global 36" in (held or "")) == holds and (d.s.get("hold_open") == 2) != holds, (opened, device, tick)
    d = waiting(46)
    assert d.walks_to_door(2, (40.0, -38.0, -4.0)) and not d.walks_to_door(2, (34.0, -38.5, -6.0))
    assert not d.walks_to_door(17, (40.0, -38.0, -4.0))
    d.s["search"] = {"goal": 2}
    assert not d.walks_to_door(2, (40.0, -38.0, -4.0))


@check
def doors_before_volume_17():
    """Either of its two doors open is enough, or 120 ticks; and once one was open the walk goes on though it shuts
    again. Nothing is waited for where neither is read, nor before volume 4."""
    assert waiting(46).hold(17, 1100) is None and waiting(46).hold(4, 1100) is None
    d = waiting(46, devices={445: 0.0, 446: None})
    assert "445" in d.hold(17, 1100) and d.hold(17, 1119) and d.hold(17, 1120) is None
    d = waiting(46, devices={445: 0.0, 446: 0.2})
    assert d.hold(17, 1100) is None and d.s["hold_open"] == 17
    d.s["devices"][446] = 0.0
    assert d.hold(17, 1101) is None


@check
def door_before_volume_21():
    """The way is walked as far as the door, a wait there while it is shut, and none once it is open or where it is not
    read."""
    d = waiting(29, goal=level3.GOALS.index(21), devices={424: 0.0}, known_point=3)
    assert "424 shut" in d.hold(21, 1100) and d.walks_to_door(21, ORIGIN)
    d.s["known_point"] = len(levels.WAYS[21]) - 1
    assert not d.walks_to_door(21, ORIGIN)
    d.s["devices"] = {424: 1.0}
    assert d.hold(21, 1200) is None and d.s["hold_open"] == 21
    assert waiting(29, devices={}).hold(21, 1200) is None


@check
def nearest_enemy_is_gone_to():
    """In a wait the driver favors nearby enemies within reach, those on the same floor and those it has
    tried less often. It chooses another once the target is gone."""
    d, sent, _ = fighter([])
    d.s.update({"team": 1, "actors": [Actor(4, 60, 3, (6.0, 0.0, 5.0), 1, 2.0), Actor(5, 61, 3, (9.0, 0.0, 0.0), 1, 2.0),
                                       Actor(6, 62, 1, (1.0, 0.0, 0.0), None, 2.0)], "moved_once": True})
    assert not d.hunt(1.0, 2000, ORIGIN, AHEAD, 4.0) and not sent
    d.s["faced"] = 3
    assert d.hunt(1.0, 2000, ORIGIN, AHEAD, 20.0) and d.s["hunted"]["who"] == 5, d.s["hunted"]
    assert d.s["pending"]["target"][:2] == (9.0, 0.0) and sent[-2].startswith("+0 stick left"), sent
    d.s["actors"] = d.s["actors"][:1]
    assert d.hunt(1.0, 2050, ORIGIN, AHEAD, 20.0) and d.s["hunted"]["who"] == 4
    d.s["actors"] = []
    assert not d.hunt(1.0, 2060, ORIGIN, AHEAD, 20.0) and "hunted" not in d.s and "pending" not in d.s


@check
def goals_told_by_scripts():
    """Check when a script shows that the wait for a goal is over, starting at volume 34.
    Each entry gives the goal, the script numbers and their call stacks, and the expected result.
    Frames run from innermost to outermost. f names a function and s names a script.
    Level3.script_is_past explains the function numbers.
    True means the script has passed the wait. A missing script gives no such evidence."""
    d = fighter([])[0]
    for goal, th, said in ((34, {369: "f6,f21,f0"}, True), (34, {369: "f33,f21,f0"}, False),
                             (35, {369: "f6,f21,f0"}, False), (35, {369: "f0,s368,f0"}, True),
                             (29, {373: "f33,f21,f0"}, False), (29, {373: "f18,f21,f0"}, True),
                             (21, {376: "f34,f5,f21,f0"}, False), (21, {376: "f13,f21,f0"}, True),
                             (31, {376: "f33,f21,f0"}, False), (31, {376: "f16,f21,f0"}, True),
                             (31, {376: "f34,f5,f21,f0"}, True), (26, {376: "f34,f5,f21,f0"}, False),
                             ("last", {387: "f18,f21,f0,s380"}, False), ("last", {387: "f0,s380,f0"}, False),
                             ("last", {387: "f326,f18,f21,f0"}, False),
                             ("last", {387: "f0,s9,f0"}, True), ("last", {387: ""}, False), (4, {}, False)):
        d.s["threads"] = th
        assert bool(d.script_is_past(goal, 1000)) == said, (goal, th)
    d.s["threads"] = {}
    assert not any(d.script_is_past(g, 1000) for g in level3.GOALS)


@check
def goals_passed_by_scripts():
    """Wherever the unit is, the driver can count these volumes as passed at least 30 ticks after the previous goal.
    Volume 17 counts once script 349 has cleared global 24, and volume 41 once that script stands at its wait
    for volume 40, not at the one for volume 41 itself."""
    for goal, before, read, after in ((17, 42, {"globals": {24: 1}}, 17), (17, 42, {"globals": {24: 0}}, 41),
                                      (17, 42, {"globals": {24: None}}, 17),
                                      (41, 17, {"threads": {349: "f33,f21,f0"}}, 41),
                                      (41, 17, {"threads": {349: "f6,f21,f0"}}, 40),
                                      (41, 17, {"threads": {349: "f28,f33,f21,f0"}}, 41)):
        d, _, log = fighter([], hints=0)
        d.actors = d.look_round = lambda *a: None
        d.s.update(read, goal=level3.GOALS.index(goal), play=1.0, start_facing_settled=True, max_tick=1000,
                   vitality=Vitality(1.0, 1.0, 1.0, 1.0), passed=[(before, 900)])
        d.play(50.0, 1000, {}, None, ORIGIN, AHEAD)
        assert level3.GOALS[d.s["goal"]] == after, (goal, read, log)


@check
def stand_on_the_ramp():
    """Allow eight ticks after the last push before deciding whether to take another step on the ramp."""
    d = waiting(12, globals={21: 0}, pending={"t0": 1000, "n": 10})
    assert d.stand13(1.0, 1017, ORIGIN, AHEAD) and "stand_walks" not in d.s
    assert d.stand13(1.0, 1018, ORIGIN, AHEAD) and d.s["stand_walks"] == 1
    assert d.s["pending"]["t0"] == 1018


@check
def stand_at_the_stair_head():
    """Check that the unit holds the top of the stairs before volume 17 while an enemy from
    script 346's squads 61 or 62 is near the doorway. The wait ends after 300 ticks without
    a fight or 2,500 ticks in all."""
    foe, head, below = (18.75, -45.7, -4.0), (16.0, -47.7, -4.0), (18.7, -47.1, -5.5)
    for squad, at, holds in ((62, head, True), (63, head, False), (62, below, False)):
        d, _, log = fighter([])
        framed(d).s["goal"] = level3.GOALS.index(17)
        d.s["actors"] = [Actor(0, squad, 3, in_world(d, foe), 3, 2.0)]
        unit = in_world(d, at)
        assert d.head_of_stair(1000, unit, AHEAD, 17) == holds, (squad, at, log)
        assert not holds or d.head_of_stair(1290, unit, AHEAD, 17) and not d.head_of_stair(1320, unit, AHEAD, 17)
    for team, distance, height, holds in ((3, 9.0, 0.0, True), (3, 9.01, 0.0, False), (3, 1.0, 1.0, True),
                                           (3, 1.0, -1.01, False), (2, 1.0, 0.0, False)):
        place = (head[0] + distance, head[1], head[2] + height)
        d, _, _ = fighter([Actor(0, 61, team, place)])
        assert d.head_of_stair(1000, head, AHEAD, 17) == holds
        assert not d.head_of_stair(5000, head, AHEAD, 17)
        assert d.head_of_stair(5001, head, AHEAD, 17) == holds


@check
def fire_from_the_doorway():
    """Check that the unit fires from the doorway before volume 41 at an enemy that cannot see it.
    The range is 7.3 units. The enemy is off units along the x axis and 3 units along the y axis,
    so an x offset of 7.2 puts it out of range. The same attack fails farther inside or at another goal."""
    doorway, inside = (19.8, -45.1, -4.0), (23.5, -46.7, -4.0)
    for goal, at, off, fights in ((41, doorway, 6.0, True), (41, doorway, 7.2, False), (41, inside, 6.0, False),
                                  (40, doorway, 6.0, False)):
        d, _, log = fighter([])
        framed(d).s["goal"] = level3.GOALS.index(goal)
        d.s["actors"] = [Actor(0, 63, 3, in_world(d, (at[0] + off, at[1] - 3.0, at[2])), 0, 1.0)]
        assert bool(d.fight(1.0, 1000, in_world(d, at), AHEAD)) == fights, (goal, at, off, log)


@check
def rounds_for_the_last_lift():
    """Check when the driver seeks a stored weapon by counting the rounds in both weapons together.
    The default limit is 200 rounds. The third level raises ARMS_UNDER to 250 before the hall and
    the last group to prepare for the lift, and to 300 for the waves at volume 46's checkpoint.
    The driver seeks a weapon at or below the limit."""
    for goal, rounds, box_at, takes in ((31, (230, 0), (-7.6, -67.0, -13.0), True),
                                        (31, (251, 0), (-7.6, -67.0, -13.0), False),
                                        (31, (150, 40), (-7.6, -67.0, -13.0), True),
                                        ("last", (240, 0), (-41.0, -53.8, -27.0), True),
                                        ("last", (260, 0), (-41.0, -53.8, -27.0), False),
                                        (46, (150, 140), (34.1, -28.25, -4.0), True),
                                        (46, (180, 144), (34.1, -28.25, -4.0), False),
                                        (2, (20, 0), (32.0, -38.9, -6.54), True),
                                        # (down the stair from volume 17's doorway to the rack on the lower floor)
                                        (17, (20, 0), (18.5, -47.1, -5.5), True),
                                        (17, (20, 0), (22.8, -41.5, -6.5), True),
                                        (17, (20, 0), (22.8, -41.5, -4.0), False),
                                        (29, (210, 0), (20.2, -79.4, -4.0), False),
                                        (29, (60, 20), (20.2, -79.4, -4.0), True)):
        d, sent, logs = a_driver()
        framed(d).s.update(goal=level3.GOALS.index(goal), rounds=rounds, weapon=5,
                           vitality=Vitality(30.0, 70.0, 1.0, 1.0), weapons_lying=[])
        at = in_world(d, box_at)
        if goal == 31:
            # (the run to volume 31 waits for a weapon that is wanted there, not where the unit is under fire)
            box31 = level_box((at[0] - 10.0, at[1], at[2] - 0.5), (1.0,) * 3)
            if takes:
                assert not d.rush(1.0, 1000, at, 31, box31) and "rush" not in d.s, logs
            hit = a_driver()[0]
            hit.s.update(d.s, hit_at=0 if not takes else 990)
            assert hit.rush(1.0, 1000, at, 31, box31), (rounds, hit.s)
        assert bool(d.take(1000, at, AHEAD)) == takes, (goal, rounds, logs)
        assert ("to the weapons kept" in "".join(logs)) == takes, logs


@check
def third_level_route_joins():
    """Check that known ways of the third level share the same places where one runs along another.
    The two routes from the low floor join different points on the landing before the same stair.
    The moving arm has no fixed height."""
    ways = level3.WAYS
    low, join = level3.LEADS[17][0]
    assert len(low) == 7 and low[-3:] == ways[42] and join == 1
    assert level3.LEADS[41][-1] == (low, 0)
    assert ways[31][-4:] == ways[26][:4] and all(len(q) == 2 for q in ways[26][:4])
    assert ways[10][-6:] == ways[0][:6]
    assert ways[17][7:13] == ways[41][5:11]
    assert ways[41][14:19] == level3.LEADS[40][0][0]
    assert ways[39][-4:] == ways[18][:4]
    assert level3.LEADS[18] == [(ways[39][:8], 0)]
    for previous, goal in ((18, 24), (24, 19), (19, 20)):
        approach, _ = level3.LEADS[previous][0]
        assert level3.LEADS[goal] == [(approach + ways[previous], 0)], goal
    assert ways[35][-6:] == ways[4][2:8]


@check
def lines_from_the_racks():
    """Check that the routes to goals 41 and 40 come close to every rack in the room at volume 17.
    For goal 40 the nearest route must also pass through the doorway to avoid the wall."""
    for way in level3.NORTH_WEST_ROWS_17 + level3.SOUTH_ROWS_17:
        def distance_to_rack(line):
            """Return the shortest horizontal distance from a waypoint to this rack."""
            return min(math.dist(q[:2], way[-1][:2]) for q in line)

        for goal in (41, 40):
            lines = [levels.WAYS[goal]] + [lead for lead, _ in levels.LEADS[goal]]
            line = min(lines, key=distance_to_rack)
            assert distance_to_rack(line) < (1.0 if goal == 40 else 4.0), (goal, way[-1])
            assert goal == 41 or level3.DOOR_17[0] in line, (goal, way[-1])


@check
def kept_weapons_ways():
    """Check that each weapon route belongs to a known goal and has three coordinates per point.
    Its last point must lie near the box from which the unit may set out for the weapon, within the allowed
    distance on each horizontal axis."""
    for goal, known in levels.ARMS.items():
        assert goal in level3.GOALS + level4.GOALS + level5.GOALS + level6.GOALS + level7.GOALS, goal
        for way, (x0, x1, y0, y1) in known:
            assert x0 < x1 and y0 < y1 and all(len(q) == 3 for q in way), (goal, way)
            # (back through the doorway from the two rooms after it, and out of the ramp hall's side passages)
            far = 20.0 if goal in (17, 41, 40) else 10.0 if goal == 3054 else 6.5
            assert x0 - far <= way[-1][0] <= x1 + far and y0 - far <= way[-1][1] <= y1 + far, (goal, way)


@check
def driver_shut_in():
    """Check that the driver uses the pause menu to restore an older checkpoint when the unit
    stays in a small area for PEN_TICKS. It allows at most two restores per goal.
    It skips the restore during a fight or a wait, while the unit makes progress, and on level 3.
    It holds back commands for up to 15 seconds while it waits for the checkpoint to load.
    Otherwise the pause menu could take the button presses."""
    drive = load_drive()

    def make_driver_with_batches():
        """Return the driver, its command batches and its log so the check can inspect a whole pause sequence."""
        sent, logs = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append)
        return d, sent, logs

    def stay(ticks, step=0.0, **more):
        d, sent, logs = make_driver_with_batches()
        d.s.update(dict({"level": 4, "origin": level4.START, "start_facing": 0.0, "checkpoint": 900}, **more))
        gone = []
        for i in range(ticks // 30):
            at = (-530.0 + step * i + 3.0 * (i % 3), -460.0, -3.0)
            if d.shut_in(100.0 + i, 1000 + 30 * i, at, d.s.get("goal_", 1050)):
                gone.append(1000 + 30 * i)
        return gone, sent, logs, d
    gone, sent, logs, d = stay(5100)
    assert gone == [1000 + saves.PEN_TICKS] and "back to the checkpoint of tick 900" in logs[-1], (gone, logs)
    assert [l for l in sent[-1] if "tap" in l] == list(saves.BACK_LINES) and d.s["going_back"], sent
    assert len(stay(5 * saves.PEN_TICKS)[0]) == 2, "twice before one goal"
    for why, more in (("a way that goes on", {"step": 0.2}), ("a fight", {"fight": {"on": True}}),
                      ("a wait", {"hold_said": "a door"}), ("the third level", {"level": 3}),
                      ("a checkpoint made there", {"checkpoint": 1500}), ("none read", {"checkpoint": None}),
                      ("no volume", {"goal_": "waves4"}), ("the way up the core, with its waves", {"goal_": 4035})):
        assert not stay(6000, **more)[0], why
    # If the checkpoint does not load, the driver resumes play after 15 seconds.
    d, sent, logs = make_driver_with_batches()
    place = at4(64.0, 170.0, -5.0)
    d.begin_level(1.0, 5000, place, 1050, "a check")
    reads = level_reads(place, level4.VOLUMES)
    # The next sample would normally make the driver turn away from a slow view.
    for sec in (36.0, 40.0, 44.0, 48.0):
        d.pace(sec, 5100)
    d.s.update(level_seen_at=0.5, going_back=50.0)
    sent.clear()
    for sec in (51.0, 56.0, 64.0):
        d.sample(sec, 5100, reads)
    assert not sent and "pace_turned" not in d.s and d.s["going_back"] == 50.0, (sent, logs)
    d.sample(66.0, 5130, reads)
    assert "not set back in 15 s" in "\n".join(logs) and "going_back" not in d.s, logs


@check
def checkpoint_request_survives_a_passing_target():
    """An enemy in view must not cause a shot on the move to drop the pending pause menu presses."""
    d, sent, _ = a_driver()
    d.begin_level(1.0, 1000, ORIGIN, 1050, "a check")
    d.s.update(level_seen_at=0.5, checkpoint=900)
    d.read_actors = lambda reads, sights: [Actor(4, 60, 3, (4.0, 0.0, 0.0), 1)]
    reads = level_reads(ORIGIN, level4.VOLUMES)
    reads[watches.TEAM] = 1
    assert not d.shut_in(1.0, 1000, ORIGIN, 1050)
    sent.clear()
    for second, tick in ((151.0, 5500), (151.1, 5503), (151.2, 5506)):
        d.sample(second, tick, reads)
    assert sent == list(saves.LET_GO + saves.BACK_LINES), sent
    assert not d.s["trigger"] and "moving_at" not in d.s
    d.sample(160.0, 900, reads)
    assert "going_back" not in d.s and d.s["restored"]["tick"] == 900


@check
def run_goes_on_over_a_level_change():
    """A new level drops the last level's state and keeps the run's own. The menus stay done with, or the way back to a
    save would be pressed twice over. The runtime's clock stays known."""
    run = {"menus_done": True, "clock_offsets": [0.1], "clock_offset": 0.1, "made": {7: 1.0}}
    for begin in (lambda d: d.begin_level(5.0, 40, ORIGIN, level4.GOALS[0], "the test"),
                  lambda d: d.later_begin(5.0, 40, 121, ORIGIN)):
        d = a_driver()[0]
        d.s.update(run, search={}, trail=[ORIGIN])
        begin(d)
        assert {k: d.s.get(k) for k in run} == run and "search" not in d.s and "trail" not in d.s, d.s
