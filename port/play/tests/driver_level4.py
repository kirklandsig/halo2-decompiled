"""Check how the driver plays level 4.

Start with fourth_level_ways and fourth_level_begins for the routes and the start of play.
The other checks cover the waves in the yard, the gate, script waits, deadly volumes,
weapons, pursuit and when to run past enemies.
"""
import math
import struct

from driver import levels, options, watches
from driver.enemies import Actor
from driver.geometry import heading, level_box
from driver.levels import level3, level4
from driver.levels.level4 import GATE_OPEN, YARD_REACHED
from driver.watches import Vitality
from tests.common import AHEAD, a_driver, at_third_level_end, box_reads, check
from tests.driver_levels import at4, level_reads

START = level4.START
YARD = at4(*level4.YARD)    # the stand between the waves, in the world (level4.YARD counts from the level's start)
FAR = (YARD[0] + 40.0, YARD[1], YARD[2])


def world(at, tick_globals=(), boxes=(), fw=AHEAD):
    """Return the readings of one sample of level 4: an unhurt unit at this place of the world that looks along fw.
    tick_globals has the numbers of the script globals that are set. boxes gives trigger volumes as (number, center,
    half-width)."""
    reads = level_reads(at, level4.VOLUMES, fw)
    reads[watches.VITALITY] = struct.pack("<4f", 30.0, 70.0, 1.0, 1.0)
    reads.update((watches.global_spec(n), int(n in tick_globals)) for n in watches.GLOBALS)
    for n, place, half in boxes:
        corner = tuple(c - half for c in place)
        reads.update(box_reads({n: (corner, (2 * half,) * 3)}))
    return reads


def at_goal(goal, at, **more):
    """Return a driver at the given goal, its sent commands and its log.
    The world position is used only for the initial log entry.
    Mark earlier goals as passed at tick 900. If there are none, record the start at that tick.
    Apply the extra state supplied by the caller and clear the commands and log."""
    d, sent, logs = a_driver()
    d.s.update({"play": 1.0, "level_seen_at": 0.5})
    d.begin_level(1.0, 1000, at, goal, "a check")
    d.s["passed"] = [(g, 900) for g, _ in d.s["passed"]] or [("start", 900)]
    d.s.update(more)
    del sent[:], logs[:]
    return d, sent, logs


@check
def fourth_level_ways():
    """Its volume goals are kept apart from the third level's, each with a way that goes on from about
    where one before it passes."""
    third = [g for g in level3.GOALS if isinstance(g, int)]
    fourth = [g for g in level4.GOALS if isinstance(g, int)]
    assert not set(third) & set(fourth) and all(level4.THOUSAND <= g < level4.THOUSAND + level4.VOLUMES for g in fourth)
    assert len(set(level4.GOALS)) == len(level4.GOALS) and level4.GOALS[-1] == "end4"
    assert level4.RUSH_DRY == tuple(fourth[-19:]) and level4.RUSH_DRY[0] == 1052
    assert all(g in levels.WAYS and levels.DWELL[g] == 5 for g in fourth)
    assert levels.WAYS[1079] == levels.WAYS["yard"] and levels.WAYS[1079][-1] == level4.YARD
    assert levels.WAYS[1063] == [(13.6, 658.1, -9.4), (13.4, 664.1, -9.4), (16.8, 669.1, -9.6), (20.6, 678.1, -9.4)]
    walkway = level4.HUNTS[2][:4]
    assert levels.LEADS[1016][1][0][:4] == walkway[::-1]
    assert all(way[:3] == tuple(walkway[:3]) for way, _ in level4.ARMS_YARD[1:])
    # each way goes on from near a place on an earlier way (ways planned ahead have no hole between them)
    recent_places = [level4.YARD]
    for g in fourth[1:]:
        way = levels.WAYS[g]
        assert min(math.dist(way[0][:2], e[:2]) for e in recent_places) < 13.0, (g, way[0])
        recent_places = (recent_places + [q[:3] for q in way])[-12:]
    assert set(level4.TOLD) < set(fourth)
    assert set(level4.TOLD.values()) | {YARD_REACHED, GATE_OPEN} <= set(watches.GLOBALS)


def sample_last_tick(tick, opts=(), **more):
    """Return a driver that has just sampled level 3 for the last time before level 4, what it sent and its log."""
    d, sent, logs = at_third_level_end(opts, tick, origin=(60.49, -9.18, 7.01), start_facing=1.0, **more)
    d.sample(9.0, tick, {watches.VOLUMES: level3.VOLUMES})
    return d, sent, logs


@check
def fourth_level_begins():
    """The fourth level's play begins once its opening scene is over. It also begins where no opening scene comes, and
    from a kept save."""
    # the level after the third's end: nothing is sent in its opening scene; its play begins where the ticks go back
    d, sent, logs = sample_last_tick(60000, arms={(0, 0, 0): 5}, fight={"on": True})
    for sec, tick in ((10.0, 400), (11.0, 1500), (12.0, 2230)):
        d.sample(sec, tick, world(START))
        assert not sent and d.level == 3, (tick, logs)
    d.sample(13.0, 4, world(START))
    assert d.level == 4 and d.goals[d.s["goal"]] == level4.GOALS[0] and "fight" not in d.s, d.s
    assert "arms" not in d.s and "the fourth level's play begins (tick 4)" in logs[-1], logs
    assert math.dist(d.s["origin"], START) < 1e-6 and d.s["start_facing"] == 0.0 and d.past(46) and d.past("last")
    # Where no opening scene comes the tick does not go back. Play begins after tick 400 if the driver skipped the
    # closing scene, and after tick 2,400 if it did not.
    for opts, begun in (((), 500), (("skip=0",), 2500)):
        d, sent, logs = sample_last_tick(9500, opts)
        for tick in range(0, begun + 1, 100):
            d.sample(10.0 + tick / 30.0, tick, world(START))
            assert (d.level == 4) == (tick >= begun), (tick, logs)
        assert "no opening scene" in " ".join(logs) and d.goals[d.s["goal"]] == level4.GOALS[0], logs
    # from a kept save, at a goal by its name or its number. An unknown nonnumeric name is refused.
    for word, goal in (("1079", 1079), ("waves4", "waves4"), ("gate4", "gate4"), ("1018", 1018)):
        d, sent, logs = a_driver(["resume=" + word])
        for sec, tick in ((1.0, 0), (2.0, 5), (3.0, 6000), (4.0, 6012)):
            assert "play" not in d.s
            d.sample(sec, tick, world(at4(10.4, 15.0, -1.57)))
        assert d.goals[d.s["goal"]] == goal and [g for g, _ in d.s["passed"]] == list(
            level4.GOALS[:level4.GOALS.index(goal)]) and "from a kept save, at goal %s" % goal in logs[-1], logs
    try:
        options.parse_opts(["resume=yard"])
        raise AssertionError("a goal that is none was taken")
    except ValueError:
        pass


@check
def fourth_level_opening_limits():
    """Distinguish the end of the opening scene from a small tick drop or a late return to the start."""
    d, _, _ = a_driver()
    count = level4.VOLUMES
    for before, tick, reason in ((5049, 4998, "the opening scene is over (tick 5049)"),
                                 (5049, 4999, None), (5050, 0, None), (2400, 2400, None),
                                 (2400, 8999, "no opening scene, tick 8999"), (2400, 9000, None)):
        assert d.opening4(1.0, tick, count, START, (count, before)) == reason
    for skipped, least in ((False, 2400), (True, 400)):
        d.s["skipped"] = skipped
        assert d.opening4(1.0, least, count, START, (count, least - 1)) is None
        assert d.opening4(1.0, least + 1, count, START, (count, least)) == "no opening scene, tick %d" % (least + 1)


def moves(sent):
    """Return True if an immediate command pushes the left stick away from center."""
    return any(line.startswith("+0 stick left") and line != "+0 stick left 0 0" for line in sent)


@check
def waves_and_gate():
    """The stand between its first waves, the look at the gate, and what ends either wait."""
    # between the waves: a walk back to the yard's place from beside it, none on it; the script's global ends the waves
    beside = (YARD[0], YARD[1] - 5.0, YARD[2])
    d, sent, logs = at_goal("waves4", beside)
    d.waves4(2.0, 1010, beside, (0.0, 1.0, 0.0))
    assert moves(sent), sent
    # Pursue a nearby enemy directly if it is still on the starting floor.
    # That floor ends at y = 8.0. At or beyond that boundary, take the known route to the yard first.
    unit = at4(6.1, 4.6, -0.33)
    for foe, want in (((18.0, 18.8, -1.5), "yard"), ((2.0, 5.0, 0.1), "hunt"), ((2.0, 8.0, 0.1), "yard")):
        d, sent, logs = at_goal("waves4", unit, origin=START, start_facing=0.0, team=1,
                                vitality=Vitality(30.0, 70.0, 1.0, 1.0), actors=[Actor(3, 19, 3, at4(*foe), 0, 1.0)])
        d.waves4(2.0, 9000, unit, (0.0, 1.0, 0.0))
        assert ("to the enemy" in "\n".join(logs)) == (want == "hunt") and sent, (foe, logs)
        assert want == "hunt" or "the known way to volume yard, from its point 1" in "\n".join(logs), logs
    edge = (YARD[0] + 1.0, YARD[1], YARD[2])
    d, sent, logs = at_goal("waves4", YARD)
    d.waves4(2.0, 1010, YARD, (0.0, 1.0, 0.0))
    assert not moves(sent), sent
    d.waves4(2.1, 1015, edge, (0.0, 1.0, 0.0))
    assert not moves(sent), sent
    d.sample(3.0, 1100, world(YARD))
    assert d.goals[d.s["goal"]] == "waves4"
    d.sample(4.0, 1200, world(YARD, {YARD_REACHED}))
    assert d.goals[d.s["goal"]] == "gate4" and "goal waves4 done" in logs[-1], logs
    # the gate: the view turned to it by look pushes and then left; its device or the script's global ends the wait
    gate = at4(*level4.GATE)
    toward = heading(YARD, gate)
    d, sent, logs = at_goal("gate4", YARD, globals={YARD_REACHED: 1})
    assert d.look_at(gate, YARD, (math.cos(toward + 1.5), math.sin(toward + 1.5), 0.0), 1010)
    assert sent[0].startswith("+0 stick right ") and float(sent[0].split()[3]) > 0, sent       # (to the right)
    d, sent, logs = at_goal("gate4", YARD, globals={YARD_REACHED: 1})
    assert not d.look_at(gate, YARD, (math.cos(toward + 0.1), math.sin(toward + 0.1), 0.0), 1010) and not sent, sent
    d.sample(5.0, 1300, world(YARD, {YARD_REACHED}, fw=(math.cos(toward), math.sin(toward), 0.0)))
    assert d.goals[d.s["goal"]] == "gate4" and "the view on the gate" in logs[-1], logs
    d.sample(6.0, 1400, world(YARD, {YARD_REACHED, GATE_OPEN}, fw=(math.cos(toward), math.sin(toward), 0.0)))
    assert d.goals[d.s["goal"]] == 1016 and "goal gate4 done" in logs[-1], logs


@check
def sections_are_passed():
    """Check that a section ends after five ticks inside its volume or when its script global counts.
    The global counts once at least 30 ticks have passed since the previous goal.
    Use the volume's own number to read its box. Rules for the same volume number in level 3 do not apply."""
    for goal, inside, said, done in ((1016, True, (), True), (1016, False, (37,), True), (1016, False, (), False),
                                     (1018, False, (36,), True), (1018, False, (37,), False),
                                     (1017, False, (36,), False), (1043, False, (24,), False),
                                     (1041, False, (24,), True)):
        d, sent, logs = at_goal(goal, YARD)
        for sec, tick in ((2.0, 1010), (3.0, 1020)):
            d.sample(sec, tick, world(YARD, said, [(goal - level4.THOUSAND, YARD if inside else FAR, 1.0)]))
        assert ("goal %d done" % goal in "".join(logs)) == done, (goal, inside, said, logs)


@check
def volumes_that_kill_are_read():
    """Check that the driver reads only kill volumes numbered below the level's volume count.
    It reads none when the count is unavailable."""
    d, sent, logs = a_driver()
    kill = world(START, (), [(48, FAR, 2.0), (100, YARD, 2.0)])
    kill.update({watches.kill_spec(48): 1, watches.kill_spec(100): 2})
    kill.update((k, 0) for k in watches.KILL_BITS)
    for count, want in ((level3.VOLUMES, [48]), (level4.VOLUMES, [48, 100]), (None, [])):
        d.kills(1000, dict(kill, **{watches.VOLUMES: count}))
        assert [n for n, _ in d.s["kill"]] == want, (count, d.s["kill"])


@check
def weapon_that_fires_on():
    """Check that the driver pulls the trigger once to stop a weapon that keeps firing after release.
    It leaves the trigger alone while held or soon after a trigger command. It also ignores an unchanged
    round count and a large drop such as a weapon change can cause."""
    for step, pulled, held, pulls in ((3, 900, False, True), (3, 995, False, False), (3, 900, True, False),
                                      (0, 900, False, False), (60, 900, False, False)):
        d, sent, logs = a_driver()
        d.s.update(trigger_line_at=pulled, trigger=held, rounds=(240, 0))
        for n in range(1, 6):
            before, d.s["rounds"] = d.s["rounds"], (240 - step * n, 0)
            d.s["newest_tick"] = 1000 + 6 * n
            d.fires_on(1000 + 6 * n, before)
        assert sent == (["+0 press right-trigger 3t"] if pulls else []), (step, pulled, held, sent)


@check
def hunts_in_the_yard():
    """An enemy of the yard's waves that stands off higher, or behind a wall, is gone to by a planned way (HUNTS), from
    the way's place nearest the unit; one near on its own floor, or a place no way comes near, by a straight walk."""
    d, sent, logs = a_driver()
    d.s.update({"level": 4, "origin": level4.START, "start_facing": 0.0})

    for foe, unit, first, last in (((25.2, 29.8, -0.42), (22.2, 29.2, -1.46), (22.05, 29.45), (25.25, 30.45)),
                                   ((25.8, 32.6, -0.42), (22.2, 32.6, -0.78), (21.45, 30.65), (25.25, 30.45)),
                                   ((25.2, 29.8, -0.42), (10.4, 15.3, -1.57), (12.85, 20.65), (25.25, 30.45)),
                                   ((9.2, 32.5, 0.14), (10.4, 15.3, -1.57), (9.05, 27.05), (9.25, 32.25)),
                                   ((3.7, 4.0, -0.3), (10.4, 15.3, -1.57), (10.45, 11.45), (6.65, 3.85)),
                                   ((26.93, 37.09, -1.57), (10.4, 15.3, -1.57), (12.25, 24.25), (24.45, 37.85)),
                                   ((19.12, 28.09, -1.62), (12.24, 30.0, -1.56), (12.05, 30.05), (17.25, 29.45)),
                                   ((23.65, 37.24, -1.57), (22.2, 32.65, -1.46), (19.25, 32.05), (23.45, 37.65)),
                                   ((25.8, 32.0, -0.42), (25.2, 30.1, -0.43), None, None),
                                   ((12.0, 20.0, -1.57), (10.4, 15.3, -1.57), None, None)):
        way = d.hunt_way(at4(*foe), at4(*unit))
        assert (way is None) == (first is None), (foe, unit, way)
        if way:
            assert way[d.nearest_point(way, at4(*unit))][:2] == first and way[-1][:2] == last, (foe, unit, way)
    d.s.pop("level")
    assert d.hunt_way(at4(25.2, 29.8, -0.42), at4(22.2, 29.2, -1.46)) is None


@check
def weapons_of_the_yard():
    """The yard's own weapons: with little left the unit goes to the one on its floor, and to those up the ramp once
    that one has been gone to; from the start's side of the yard it goes to none. The first rows check that the rounds
    of both weapons count together, and those that are not read as zero."""
    d, _, _ = a_driver()
    for rounds, total in ((None, 0), ((0, None), 0), ((None, 5), 5), ((4, 7), 11)):
        d.s["rounds"] = rounds
        assert d.total_rounds() == total, rounds
    for unit, went, want in (((13.8, 18.8, -1.57), {}, (6.85, 24.05)), ((10.4, 15.3, -1.57), {}, (6.85, 24.05)),
                             ((10.4, 15.3, -1.57), {(6.85, 24.05, -1.57): 900}, (7.85, 33.85)),
                             ((10.4, 6.0, -1.57), {}, None)):
        d, sent, logs = at_goal("waves4", at4(*unit), origin=level4.START, start_facing=0.0, rounds=(0, 0), arms=dict(went))
        way = d.arms(1000, at4(*unit), True)
        assert (way and way[-1][:2]) == want, (unit, went, way)


@check
def runs_of_the_fourth_level():
    """Check when the unit runs past enemies at the gate, on the way to volume 52, at the crossing after
    volume 20 and in the third structure. The gate has two strong enemies and the crossing has marksmen."""
    # the gate's two strong ones (ARMORED): with neither in the way to the next place the unit runs by them, not with
    # one in the way or the shield low
    def by_gate(*foes, shield=1.0):
        d, sent, logs = at_goal(1016, at4(17.0, 17.6, -1.6), level=4, origin=level4.START, start_facing=0.0,
                                vitality=Vitality(30.0, 70.0, 1.0, shield), team=1, rounds=(40, 0),
                                actors=[Actor(n, 31, 3, at4(*q), 3, 1.0) for n, q in enumerate(foes)])
        return d, logs
    for foes, shield, runs in ((((16.0, 19.0, -1.6), (14.0, 17.0, -1.6)), 1.0, True),
                               (((18.5, 17.8, -1.6),), 1.0, False), (((16.0, 19.0, -1.6),), 0.5, False),
                               ((), 1.0, False)):
        d, logs = by_gate(*foes, shield=shield)
        assert bool(d.rush(1.0, 1000, at4(17.0, 17.6, -1.6), 1016, None)) == runs == ("rush" in d.s), \
                (foes, shield, logs)
        assert not runs or d.s["rush_for"] >= 900, "it reaches the places behind them"
    # to volume 52 at a run from less than 24 off with both weapons dry, with rounds in hand at a walk
    box52 = level_box(at4(19.0, 263.0, -9.0), (3.0, 3.0, 4.0))
    for rounds, x, runs in (((0, 0), 40.0, True), ((60, 0), 40.0, False), ((0, 0), 60.0, False)):
        d, sent, logs = at_goal(1052, at4(x, 257.0, -8.2), origin=level4.START, start_facing=0.0, rounds=rounds,
                                vitality=Vitality(30.0, 70.0, 1.0, 1.0))
        assert bool(d.rush(1.0, 1000, at4(x, 257.0, -8.2), 1052, box52)) == runs, (rounds, x, logs)
    # After volume 20 the unit runs past the marksmen at the crossing even when it has ammunition.
    for goal in (1019, 1023, 1027, 1021, 1029):
        near = level_box(at4(3.0, 0.0, 0.0), (1.0, 1.0, 2.0))
        d, _, logs = at_goal(goal, at4(0.0, 0.0, 0.0), origin=level4.START, start_facing=0.0, rounds=(60, 60),
                             vitality=Vitality(30.0, 70.0, 1.0, 1.0))
        assert d.rush(1.0, 1000, at4(0.0, 0.0, 0.0), goal, near), (goal, logs)
    # in the third structure with rounds left: a run once it was turned back three times before one goal, not before, and
    # with at least 95 percent shield
    for turned, shield, runs in ((3, 1.0, True), (2, 1.0, False), (3, 0.8, False)):
        d, sent, logs = at_goal(1064, at4(-115.0, 927.0, -17.4), origin=level4.START, start_facing=0.0, rounds=(45, 0),
                                vitality=Vitality(30.0, 70.0, 1.0, shield))
        d.s["turned_back"] = {1064: turned}
        assert bool(d.rush(1.0, 1000, at4(-115.0, 927.0, -17.4), 1064, None)) == runs, (turned, shield, logs)


@check
def lines_to_the_gate():
    """On to the gate from the nook under the yard's west walkway, from up on it, and from the
    yard: each by its own line."""
    box16 = level_box(at4(30.8, 10.0, -4.0), (8.0, 7.4, 6.0))
    for unit, line in (((12.24, 31.3, -1.56), 1), ((9.6, 32.3, 0.13), 2), ((10.6, 15.0, -1.57), 0)):
        d, sent, logs = at_goal(1016, at4(*unit), origin=level4.START, start_facing=0.0, vitality=Vitality(30.0, 70.0, 1.0, 1.0))
        d.approach(1016, box16, at4(*unit), AHEAD, 1000, 1.0)
        assert d.s["known_line"] == line and "from its point 1 of" in "".join(logs), (unit, d.s.get("known_line"), logs)
