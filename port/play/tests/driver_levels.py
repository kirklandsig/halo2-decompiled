"""The third level's waits and weapons, and what the levels have in common."""
import math
import struct

from driver import levels, saves, watches
from driver.levels import level3, level4, level5, level6, level7
from tests.common import AHEAD, ORIGIN, a_driver, check, fighter, line, load_drive


@check
def doors_are_waited_for():
    """The waits before volumes 2, 17 and 21, by a script's global or by their doors, for so long at the most; none
    where nothing of them is read."""
    drive = load_drive()
    dh = drive.Driver(lambda l: None, lambda: "", lambda t: None, [], drive.parse_opts([]))
    dh.s["passed"] = [(46, 1000)]
    assert dh.hold(2, 1100) is None and dh.hold(17, 1100) is None and dh.hold(4, 1100) is None
    dh.s.setdefault("globals", {})[36], dh.s["dev"] = 0, {416: 0.0, 445: 0.0, 446: None}
    assert "global 36" in dh.hold(2, 1100) and "445" in dh.hold(17, 1100)
    # (the walk goes on in the wait before volume 2, by its known way and no search, to the ramp's foot)
    dh.s.update({"origin": (0.0, 0.0, 0.0), "fa": 0.0})
    assert dh.walks_to_door(2, (40.0, -38.0, -4.0)) and not dh.walks_to_door(2, (34.0, -38.5, -6.0))
    assert not dh.walks_to_door(17, (40.0, -38.0, -4.0))
    dh.s["search"] = {"goal": 2}
    assert not dh.walks_to_door(2, (40.0, -38.0, -4.0))
    dh.s.pop("search")
    assert dh.hold(2, 1000 + 1500) is None and dh.s["hold_open"] == 2
    dh.s.pop("hold_open")
    dh.s.setdefault("globals", {})[36] = 1
    assert dh.hold(2, 1100) is None
    dh.s.pop("hold_open")
    dh.s.setdefault("globals", {})[36], dh.s["dev"][416] = 0, 0.8
    assert dh.hold(2, 1100) is None
    dh.s.pop("hold_open")
    assert dh.hold(17, 1000 + 120 - 1) and dh.hold(17, 1000 + 120) is None
    dh.s.pop("hold_open")
    dh.s["dev"][446] = 0.2
    assert dh.hold(17, 1100) is None and dh.s["hold_open"] == 17
    dh.s["dev"][446] = 0.0
    assert dh.hold(17, 1101) is None            # (once open, the walk goes on though the door shuts again)
    dq = fighter([])[0]
    # the door before volume 21: the way walked as far as it, a wait there while it is shut, and none once it is open
    # or where it is not read
    dq.s.update({"goal": level3.GOALS.index(21), "passed": [(29, 1000)], "dev": {424: 0.0}, "hint_i": 3})
    assert "424 shut" in dq.hold(21, 1100) and dq.walks_to_door(21, ORIGIN)
    dq.s["hint_i"] = len(levels.WAYS[21]) - 1
    assert not dq.walks_to_door(21, ORIGIN)
    dq.s["dev"] = {424: 1.0}
    assert dq.hold(21, 1200) is None and dq.s["hold_open"] == 21
    dq.s.pop("hold_open")
    dq.s["dev"] = {}
    assert dq.hold(21, 1200) is None


@check
def nearest_enemy_is_gone_to():
    """In a wait the walk goes at the nearest enemy within reach, on the same floor before one above; at
    another once it is gone."""
    dq, sentq, _ = fighter([])
    dq.s.update({"team": 1, "actors": [(4, 60, 3, (6.0, 0.0, 5.0), 1, 2.0), (5, 61, 3, (9.0, 0.0, 0.0), 1, 2.0),
                                       (6, 62, 1, (1.0, 0.0, 0.0), None, 2.0)], "moved_once": True})
    assert not dq.hunt(1.0, 2000, ORIGIN, AHEAD, 4.0) and not sentq
    dq.s["faced"] = 3
    assert dq.hunt(1.0, 2000, ORIGIN, AHEAD, 20.0) and dq.s["hunted"]["who"] == 5, dq.s["hunted"]
    assert dq.s["pending"]["target"][:2] == (9.0, 0.0) and sentq[-2].startswith("+0 stick left"), sentq
    dq.s["actors"] = dq.s["actors"][:1]
    assert dq.hunt(1.0, 2050, ORIGIN, AHEAD, 20.0) and dq.s["hunted"]["who"] == 4
    dq.s["actors"] = []
    assert not dq.hunt(1.0, 2060, ORIGIN, AHEAD, 20.0) and "hunted" not in dq.s and "pending" not in dq.s


@check
def goals_told_by_scripts():
    """The waits from volume 34 on by their scripts' own frames; a script not read says nothing. Volume 17 counts as
    passed once script 349 has cleared global 24, and volume 41 once that script stands at its wait for volume 40."""
    dq = fighter([])[0]
    for goal_, th_, said in ((34, {369: "f6,f21,f0"}, True), (34, {369: "f33,f21,f0"}, False),
                             (35, {369: "f6,f21,f0"}, False), (35, {369: "f0,s368,f0"}, True),
                             (29, {373: "f33,f21,f0"}, False), (29, {373: "f18,f21,f0"}, True),
                             (21, {376: "f34,f5,f21,f0"}, False), (21, {376: "f13,f21,f0"}, True),
                             (31, {376: "f33,f21,f0"}, False), (31, {376: "f16,f21,f0"}, True),
                             (31, {376: "f34,f5,f21,f0"}, True), (26, {376: "f34,f5,f21,f0"}, False),
                             ("last", {387: "f18,f21,f0,s380"}, False), ("last", {387: "f0,s380,f0"}, False),
                             ("last", {387: "f326,f18,f21,f0"}, False),
                             ("last", {387: "f0,s9,f0"}, True), ("last", {387: ""}, False), (4, {}, False)):
        dq.s["threads"] = th_
        assert bool(dq.script_is_past(goal_, 1000)) == said, (goal_, th_)
    dq.s["threads"] = {}
    assert not any(dq.script_is_past(g_, 1000) for g_ in level3.GOALS)
    # volume 17 counts as passed once script 349 has cleared global 24, wherever the unit is by then
    for g24, goal_ in ((1, 17), (0, 41), (None, 17)):
        ds_, sents_, logs_ = fighter([], hints=0)
        ds_.actors, ds_.look_round = (lambda *a: None), (lambda *a: None)
        ds_.s.update({"goal": level3.GOALS.index(17), "globals": {24: g24}, "play": 1.0, "fa_settled": True,
                      "max_tick": 1000, "vit_now": (1.0, 1.0, 1.0, 1.0), "passed": [(42, 900)]})
        ds_.play(50.0, 1000, {}, None, ORIGIN, AHEAD)
        assert level3.GOALS[ds_.s["goal"]] == goal_, (g24, ds_.s["goal"], logs_)
    # and volume 41 once that script stands at its wait for volume 40, not at the wait for volume 41 itself
    for state_, goal_ in (("f33,f21,f0", 41), ("f6,f21,f0", 40), ("f28,f33,f21,f0", 41)):
        ds_, sents_, logs_ = fighter([], hints=0)
        ds_.actors, ds_.look_round = (lambda *a: None), (lambda *a: None)
        ds_.s.update({"goal": level3.GOALS.index(41), "threads": {349: state_}, "play": 1.0, "fa_settled": True,
                      "max_tick": 1000, "vit_now": (1.0, 1.0, 1.0, 1.0), "passed": [(17, 900)]})
        ds_.play(50.0, 1000, {}, None, ORIGIN, AHEAD)
        assert level3.GOALS[ds_.s["goal"]] == goal_, (state_, ds_.s["goal"], logs_)


@check
def stand_before_volume_17():
    """At the head of the stair the unit stands while one of script 346's is by the doorway; and at that floor's
    doorway, before volume 41, one that does not see the unit is fired at from as far as 7.3."""
    for foe_, squad_, at_, holds_ in (((18.75, -45.7, -4.0), 62, (16.0, -47.7, -4.0), True),
                                      ((18.75, -45.7, -4.0), 63, (16.0, -47.7, -4.0), False),
                                      ((18.75, -45.7, -4.0), 62, (18.7, -47.1, -5.5), False)):
        dh_, senth_, logh_ = fighter([])
        dh_.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5), "goal": level3.GOALS.index(17)})
        place_, unit_ = (dh_.unframe(q) + (q[2] + 7.01,) for q in (foe_, at_))
        dh_.s["actors"] = [(0, squad_, 3, place_, 3, 2.0)]
        assert dh_.head_of_stair(1000, unit_, AHEAD, 17) == holds_, (foe_, squad_, at_, logh_)
        assert not holds_ or dh_.head_of_stair(1290, unit_, AHEAD, 17) and not dh_.head_of_stair(1320, unit_, AHEAD, 17)
    # at that floor's doorway, before volume 41, one that does not see the unit is fired at from as far as 7.3;
    # not farther off or in, nor before another goal
    for goal_, at_, off_, fights_ in ((41, (19.8, -45.1, -4.0), 6.0, True), (41, (19.8, -45.1, -4.0), 7.2, False),
                                      (41, (23.5, -46.7, -4.0), 6.0, False), (40, (19.8, -45.1, -4.0), 6.0, False)):
        dm_, sentm_, logm_ = fighter([])
        dm_.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5), "goal": level3.GOALS.index(goal_)})
        unit_ = dm_.unframe(at_) + (3.01,)
        dm_.s["actors"] = [(0, 63, 3, dm_.unframe((at_[0] + off_, at_[1] - 3.0)) + (3.01,), 0, 1.0)]
        assert bool(dm_.fight(1.0, 1000, unit_, AHEAD)) == fights_, (goal_, at_, off_, logm_)


@check
def rounds_for_the_last_lift():
    """Rounds in hand for the third level's lift (ARMS_UNDER): with 230 left the unit takes a weapon the level keeps in
    volume 21's room before the hall and before the last group, not with 260; elsewhere not above arms_under, 200; for
    volume 46's waves with 290, at its checkpoint."""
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
        d.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5), "goal": level3.GOALS.index(goal),
                    "rounds": rounds, "weapon": 5, "vit_now": (30.0, 70.0, 1.0, 1.0), "fallen": []})
        at = d.unframe(box_at) + (box_at[2] + 7.01,)
        if goal == 31:
            # (the run to volume 31 waits for a weapon that is wanted there, not where the unit is under fire)
            box31 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (at[0] - 10.0, at[1], at[2] - 0.5), (1.0,) * 3)
            if takes:
                assert not d.rush(1.0, 1000, at, 31, box31) and "rush" not in d.s, logs
            hit = a_driver()[0]
            hit.s.update(d.s, hit_at=0 if not takes else 990)
            assert hit.rush(1.0, 1000, at, 31, box31), (rounds, hit.s)
        assert bool(d.take(1000, at, (1.0, 0.0, 0.0))) == takes, (goal, rounds, logs)
        assert ("to the weapons kept" in "".join(logs)) == takes, logs


@check
def lines_from_the_racks():
    """From every rack of volume 17's room, a goal behind or two, a line leads on through the
    doorway and not the wall."""
    for way in level3.ROWS_17 + level3.ROWS_17S:
        for goal in (41, 40):
            lines = [levels.WAYS[goal]] + [lead for lead, j in levels.LEADS[goal]]
            line = min(lines, key=lambda l: min(math.dist(q[:2], way[-1][:2]) for q in l))
            assert min(math.dist(q[:2], way[-1][:2]) for q in line) < (1.0 if goal == 40 else 4.0), (goal, way[-1])
            assert goal == 41 or level3.DOOR_17[0] in line, (goal, way[-1])


@check
def kept_weapons_ways():
    """Every kept weapon's way ends in reach of its box or in it, on a floor of its own height."""
    for goal, known in levels.ARMS.items():
        assert goal in level3.GOALS + level4.GOALS + level5.GOALS + level6.GOALS + level7.GOALS, goal
        for way, (x0, x1, y0, y1) in known:
            assert x0 < x1 and y0 < y1 and all(len(q) == 3 for q in way), (goal, way)
            far = 20.0 if goal in (17, 41, 40) else 6.5     # (back through the doorway from the two rooms after it)
            assert x0 - far <= way[-1][0] <= x1 + far and y0 - far <= way[-1][1] <= y1 + far, (goal, way)


@check
def driver_shut_in():
    """A unit that does not come out of a small place goes back to the game's last checkpoint by the pause
    screen, once it was there for PEN_TICKS and when that checkpoint is older; not in a fight or a wait, on a way that
    goes on, in the third level, or a third time before one goal; and nothing is sent while the pause screen is up."""
    drive = load_drive()

    def stay(ticks, step=0.0, **more):
        sent, logs = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.s.update(dict({"level": 4, "origin": level4.START, "fa": 0.0, "checkpoint": 900}, **more))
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
    # while the pause screen is up nothing is sent, and the walk goes on when no set back comes
    logs, sent = [], []
    d = drive.Driver(sent.append, lambda: "", logs.append)
    d.begin_level(1.0, 5000, [a + b for a, b in zip(level4.START, (64.0, 170.0, -5.0))], 1050, "a check")
    at = {watches.VOLUMES: level4.VOLUMES, watches.FACING: struct.pack("<3f", 1.0, 0.0, 0.0),
          watches.PLACE: struct.pack("<3f", *(a + b for a, b in zip(level4.START, (64.0, 170.0, -5.0))))}
    d.s.update(lvl=0.5, going_back=50.0)
    sent.clear()
    for sec in (51.0, 56.0, 64.0):
        d.sample(sec, 5100, at)
    assert not sent and d.s["going_back"] == 50.0, (sent, logs)
    d.sample(66.0, 5130, at)
    assert "not set back in 15 s" in "\n".join(logs) and "going_back" not in d.s, logs
