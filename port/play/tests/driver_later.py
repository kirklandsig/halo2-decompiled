"""The eighth to the fifteenth level: their lists, the planner, and the walk by its ways."""
import math
import struct

from driver import conditions, later_play, look, watches
from driver.levels import later, level3, level4, level5, level6, level7
from tests.common import box_reads, check, load_drive
from tests.worlds import ToyAim


@check
def later_levels_lists():
    """The lists for the eighth to the fifteenth level: every goal a volume the level has or a wait that is told,
    no goal of two levels, each wait of a kind the driver knows, and the changes between structures."""
    drive = load_drive()
    kinds = {"wait": 0, "hold": 0, "use": 1, "stand": 1, "fall": 1, "leap": 1, "board": 1, "aboard": 1, "take": 1,
             "fly": 1, "land": 1, "spring": 1}
    needs = {"global": 1, "clear": 1, "device": (2, 3), "structure": 1, "runs": 1, "ended": 1, "ticks": 1, "inside": 1,
             "near": 2, "presses": 1, "below": (1, 3), "above": 1, "lost": 1, "again": 1, "seated": 0, "afoot": 0,
             "dropped": 0, "at": 1}
    assert sorted(lv["thousand"] for lv in later.LEVELS.values()) == list(range(5000, 13000, 1000))
    assert len(set(later.ALL_GOALS)) == len(later.ALL_GOALS)
    assert not set(later.ALL_GOALS) & set(level3.GOALS + level4.GOALS + level5.GOALS + level6.GOALS + level7.GOALS)
    for count, lv in later.LEVELS.items():
        for g in lv["goals"]:
            assert later.level_of(g) == count, g
            if isinstance(g, int):
                assert 0 <= g - lv["thousand"] < count, g
            else:
                assert (g in lv["waits"]) != g.startswith("over"), g
        assert lv["goals"][-1].startswith("over") and set(lv["waits"]) <= set(lv["goals"]), count
        for name, steps in lv["waits"].items():
            for what, *rest in steps:
                place = rest.pop(0) if kinds[what] else None
                assert place is None or len(place) in (3, 4) or all(isinstance(n, int) for n in place) or \
                    what == "aboard" and len(place) == 2 and isinstance(place[0], int) or \
                        what in ("fly", "land"), (name, place)
                assert what not in ("fly", "land") or len(place) > 1 and all(len(p) == 3 for p in place), (name, place)
                if what in ("use", "leap") and isinstance(rest[0][0], float):
                    # (the side it is used from, or where a jump begins)
                    assert len(rest.pop(0)) == {"use": 2, "leap": 3}[what], name
                if what == "spring":
                    front, edge = rest.pop(0), rest.pop(0)
                    # (the run-up lies before the edge)
                    assert math.dist(front, place) > math.dist(edge, place) > 1.0, name
                assert rest, name
                for c in rest:
                    assert len(c) - 1 in (needs[c[0]] if isinstance(needs[c[0]], tuple) else (needs[c[0]],)), (name, c)
        reached = {a for _, a, _ in lv["switches"]} | {b for _, _, b in lv["switches"]}
        assert all(0 <= v < count and a != b for v, a, b in lv["switches"]) and len(reached) > 1, count
        assert all(isinstance(g, int) and g in lv["goals"] for g in lv.get("at once", ())), count
    # at the edge of a hole the first of two waits for the second, for so long at the most; one alone goes in at once
    for way, own, most in (("shared", (6.0, 0.0, 0.0), 300), ("shared", (1.0, 0.0, 0.0), 0),
                           ("shared", (1.0, 0.0, -4.0), 0), ("shared", None, 0), ("new", (6.0, 0.0, 0.0), 0)):
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None, opts=drive.parse_opts(["menus=" + way]))
        d.beside_me()[0].own = own
        waited = next(t for t in range(0, 900, 4) if not d.waits_at_edge(1000 + t, (0.0, 0.0, 0.0), ("down10a", 2)))
        assert waited == most, (way, own, waited)
    # whoever stands near is a rock to the planner, but not in every third plan for a goal that has held the unit
    asked = []
    for held in range(6):
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None)
        d.later_begin(1.0, 100, 112, (0.0, 0.0, 0.0), 6031)
        d.s.update(planner=type("P", (), {"volumes": 112, "ask": lambda self, **q: asked.append(q["held"]) or 1,
                                          "got": lambda self, n: None, "close": lambda self: None})(),
                   actors=[(1, 0, 2, (2.0, 0.0, 0.0))], later_blocks={6031: held})
        d.later_go(5.0, 200, {}, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), 6031, {"point": (5.0, 0.0, 0.0), "near": 0.5})
    assert [len(h) for h in asked] == [1, 1, 0, 1, 1, 0], asked
    # (and one whose scene has put the unit elsewhere between two looks counts as well; a set back, a
    # walk and another goal do not)
    for goal, back, to, counts in ((8017, 0, 28.0, True), (8017, 900, 28.0, False), (8017, 0, 3.0, False),
                                   (8014, 0, 28.0, False)):
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None)
        d.later_begin(1.0, 1000, 79, (0.0, 0.0, 0.0), goal)
        reads = box_reads({goal % 1000: ((10.0, -8.0, -1.0), (25.0, 16.0, 8.0))})
        d.later_go, d.scene_plays = lambda *a: None, lambda reads: False
        i = d.s["goal"]
        d.later_walk(40.0, 1200, reads, (8.0, 0.0, 0.0), (1.0, 0.0, 0.0), goal)
        d.later_walk(40.3, 1210 - back, reads, (8.0 - to, 0.0, 0.0), (1.0, 0.0, 0.0), goal)
        assert (d.s["goal"] > i) == counts, (goal, back, to)
    # a volume whose scene takes the unit away counts as soon as it is in there, any other after so many ticks
    for goal, ticks in ((8017, 0), (8015, 0), (8014, later_play.INSIDE)):
        d = drive.Driver(lambda lines: None, lambda: "", lambda text: None)
        d.later_begin(1.0, 100, 79, (0.0, 0.0, 0.0), goal)
        reads = box_reads({goal % 1000: ((-1.0, -1.0, -1.0), (2.0, 2.0, 2.0))})
        gone = 0
        while d.goals[d.s["goal"]] == goal and gone <= 60:
            d.later_walk(5.0, 200 + gone, reads, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), goal)
            gone += 1
        assert gone == ticks + 1, (goal, gone)
    # a control is gone to at its own floor's height from under it, whichever side is tried, and at the unit's
    # own where that is its floor
    for z, side, to in ((27.3, 1, 29.3), (27.3, 0, 29.3), (29.1, 1, 29.1), (29.3, 3, 29.3), (31.0, 3, 29.3)):
        d, asked = drive.Driver(lambda lines: None, lambda: "", lambda text: None), []
        d.later_begin(1.0, 100, 121, (0.0, 0.0, 0.0), "bridge8")
        d.later_go = lambda *a: asked.append(a[-1]["point"][2])
        d.s["later_use"] = {"key": ("bridge8", 0), "side": side, "presses": 0, "all": 0, "closer": 0,
                            "blocks": 0, "t": 199}
        d.later_walk(5.0, 200, {watches.middle_specs(106)[1]: struct.pack("<3f", 5.0, 0.0, 29.7)}, (4.0, -1.0, z),
                     (1.0, 0.0, 0.0), "bridge8")
        assert len(asked) == 1 and abs(asked[0] - to) < 0.01, (z, side, asked)
    # on the great car the unit steps back toward its middle line when it has been pushed off that, no
    # oftener than every 14 ticks
    d, steps = drive.Driver(lambda lines: None, lambda: "", lambda text: None), []
    d.later_begin(1.0, 100, 79, (0.0, 0.0, 0.0), "car11")
    d.push = lambda pos, fw, to, ticks, *_, **k: steps.append((pos, to, ticks))
    for k in range(12):
        d.later_walk(5.0, 200 + 4 * k, {}, (3.0 * k, -39.5, 312.0), (1.0, 0.0, 0.0), "car11")
    assert not steps, steps
    for k in range(12):
        d.later_walk(5.0, 300 + 4 * k, {}, (3.0 * k, -41.0, 312.0), (1.0, 0.0, 0.0), "car11")
    assert len(steps) == 3 and all(to[0] == pos[0] and to[1] == -39.3 and 3 <= n <= 12 for pos, to, n in steps), steps
    assert all(isinstance(lv.get("middle", {}), dict) and set(lv.get("middle", {})) <= set(lv["waits"])
               for lv in later.LEVELS.values())
    # in a scene nothing is pressed toward a volume; it is what a level's last volume waits for, though the
    # unit is not seen in there
    assert watches.SCENE in drive.WATCHES
    for goal, over in ((8015, True), (8014, False)):
        sent, logs = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.later_begin(1.0, 100, 79, (0.0, 0.0, 0.0), goal)
        d.later_go = lambda *a: sent.append("a walk")
        reads = box_reads({goal % 1000: ((50.0, 0.0, 0.0), (2.0, 2.0, 2.0))})
        d.s["later_way"] = {}
        del sent[:]
        for k, scene in enumerate((0x10000, 0x10100, 0x100, 0x100)):
            d.later_walk(5.0, 200 + k, dict(reads, **{watches.SCENE: scene}), (0.0, 0.0, 0.0), (1.0, 0.0, 0.0),
                         d.goals[d.s["goal"]])
        assert sent.count("a walk") == 1 and not any("a-button" in str(l) for l in sent), sent
        assert (d.goals[d.s["goal"]] == "over11") == over and any("its scene plays" in l
                                                                  for l in logs) == over, (goal, logs)
    assert later.level_of("none") is None
    assert drive.parse_opts(["resume=7002"])["resume"] == 7002 and \
            drive.parse_opts(["resume=lift9"])["resume"] == "lift9"


@check
def later_walk_on_made_up_floors():
    """The later levels' walk with no game and a planner that knows straight lines only: into a volume and counted after
    45 ticks, before a control on the side the step names with the button held there, straight over a gap the
    floors do not have, held at a corner and past it by a step aside, a wait that ends by a global, and the last
    goal, where nothing is pressed."""
    drive = load_drive()
    boxes = {0: ((5.0, 0.0, -0.5), (2.0, 2.0, 3.0)), 1: ((20.0, 0.0, -0.5), (2.0, 2.0, 3.0))}
    level = {"name": "made up", "thousand": 90000, "friends": (), "switches": ((0, 0, 1),),
             "goals": (90000, "control", "gap", "wait", "over"),
             "waits": {"control": (("use", (10.0, 1.0, 0.6), (0.0, -0.8), ("global", 7)),),
                       "gap": (("fall", (21.0, 1.0, 0.0, 30.0), ("inside", 1)),),
                       "wait": (("wait", ("global", 8)),)}}

    class Lines:
        volumes, asked, early = 4, 0, []

        def ahead(self, structures):
            self.early.append(structures)

        def ask(self, **q):
            self.asked += 1
            self.last = q
            return self.asked

        def got(self, number):
            if "machines" in self.last:
                return {"machines": []}
            to = self.last.get("point") or [boxes[self.last["volume"]][0][k] + 1.0 for k in (0, 1)]
            return {"way": [list(self.last["at"]) + ["walk"], [to[0], to[1], 0.0, "walk"]], "end": "there",
                    "to": self.last.get("volume")}

        def close(self):
            pass
    later.LEVELS[4] = level
    try:
        sent, logs = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.later_begin(1.0, 1000, 4, (0.0, 1.0, 0.0))
        d.s["planner"] = Lines()
        turned = []
        d.look_to = lambda place, pos, fw, tick, most=5.0: turned.append(place) or False
        pos, fw, stick, due, on, pressed, seen = [0.0, 1.0, 0.0], (1.0, 0.0, 0.0), (0.0, 0.0), [], set(), [], set()
        for tick in range(1000, 9000):
            if tick % 4 == 0:
                goal = d.goals[d.s["goal"]]
                seen.add(goal)
                sent.clear()
                reads = dict(box_reads(boxes), **{conditions.global_place(n): int(n in on) for n in (7, 8)})
                d.later_walk(tick / 30.0, tick, reads, tuple(pos), fw, goal)
                for lines in sent:
                    at = tick
                    for l in lines if isinstance(lines, (list, tuple)) else lines.split("\n"):
                        w = l.split()
                        at += int(w[0].strip("+t"))
                        due = [] if w[1] == "drop" else due + [(at, w[1:])]
                if goal == "wait" and tick - d.s["passed"][-1][1] > 200:
                    on.add(8)
            for at, w in [x for x in due if x[0] <= tick]:
                if w[:2] == ["stick", "left"]:
                    stick = (float(w[2]), float(w[3]))
                elif w[:2] == ["press", "x-button"]:
                    pressed.append((tuple(pos), goal))
                    on.add(7)
            due = [x for x in due if x[0] > tick]
            x, y = pos[0] + 0.066 * stick[1], pos[1] - 0.066 * stick[0]
            if not (15.0 < x < 15.5 and pos[1] < 1.6):      # (a corner in the straight line; the unit slides along it)
                pos[0] = x
            if not (15.0 < pos[0] < 15.5 and y < 1.6):
                pos[1] = y
            if goal == "over":
                assert not due and stick == (0.0, 0.0), (due, stick)
                break
        # (the one structure a switch leads to from here)
        assert Lines.early and all(e == [1] for e in Lines.early), Lines.early
        assert [g for g, _ in d.s["passed"]] == [90000, "control", "gap", "wait"], (pos, logs[-6:])
        (where, name), = set(pressed)
        assert name == "control" and math.dist(where[:2], (10.0, 0.2)) <= 0.36 and \
                turned[-1] == (10.0, 1.0, 0.6), pressed
        assert d.s["passed"][3][1] - d.s["passed"][2][1] >= 200 and seen == set(level["goals"]), d.s["passed"]
    finally:
        del later.LEVELS[4]


@check
def later_jump_with_a_run_up():
    """A later level's jump over a gap of 3.8 onto a floor 1.7 lower: a unit that runs 0.07 a tick, rises 1.05 and is in
    the air for some 70 ticks. It comes over from the run only, with the button pressed just before the edge; somebody
    who stands in the way at first makes it begin anew."""
    drive = load_drive()
    level = {"name": "made up", "thousand": 90000, "friends": (), "switches": (), "goals": ("gap", "over"),
             "waits": {"gap": (("spring", (16.0, 0.0, -1.7), (7.0, 0.0, 0.0), (10.0, 0.0, 0.0), ("at", -1.7)),)}}
    later.LEVELS[4] = level
    try:
        for blocked in (0, 260):
            pos, stick, due, up, jumps, logs = [5.0, 1.0, 0.0], (0.0, 0.0), [], None, [], []

            def send(lines):
                at = tick
                for l in lines:
                    w = l.split()
                    at += int(w[0].strip("+t"))
                    due[:] = [] if w[1] == "drop" else due + [(at, w[1:])]
                return 1
            tick = 100
            d = drive.Driver(send, lambda: "", logs.append)
            d.later_begin(1.0, 100, 4, tuple(pos))
            d.later_go = lambda seconds, tick, reads, pos, fw, goal, to: d.push(pos, fw, to["point"], 8, tick, "later")
            d.look_at = lambda *a: False
            for tick in range(101, 3000):
                if tick % 5 == 0 and d.goals[d.s["goal"]] == "gap":
                    d.later_walk(tick / 30.0, tick, {}, tuple(pos), (1.0, 0.0, 0.0), "gap")
                for at, w in [x for x in due if x[0] <= tick]:
                    if w[:2] == ["stick", "left"]:
                        stick = float(w[2]), float(w[3])
                    elif w[:2] == ["press", "a-button"] and up is None:
                        up = tick
                        jumps.append(pos[0])
                due[:] = [x for x in due if x[0] > tick]
                if not (tick < blocked and pos[0] >= 8.5 and stick[1] > 0.0):
                    pos[0] += 0.07 * stick[1]
                pos[1] -= 0.07 * stick[0]
                floor = 0.0 if pos[0] < 10.0 else -1.7 if pos[0] > 13.8 else None
                if up is not None:
                    t = tick - up
                    pos[2] = 1.05 - 1.05 * ((t - 27) / 27.0) ** 2
                    if t > 5 and floor is not None and pos[2] <= floor:
                        pos[2], up = floor, None
                    assert pos[2] > -2.5, ("fell", blocked, pos, jumps, logs)
                else:
                    assert floor is not None, ("walked off", blocked, pos, jumps, logs)
                if d.goals[d.s["goal"]] == "over":
                    break
            assert d.goals[d.s["goal"]] == "over" and pos[0] > 13.8 and 9.3 < jumps[-1] < 10.0, \
                    (blocked, pos, jumps, logs)
    finally:
        del later.LEVELS[4]


@check
def later_shaft_gone_down_again():
    """A unit that the piston has carried up again, after it had stood on that one's top, goes down the same
    shaft once more; one on the shaft's floor, one still in the air and one that is long past do not. And before a low
    rim that a step aside does not lead round, a jump over it."""
    drive = load_drive()
    hole = (10.0, 0.0, 5.0)
    level = {"name": "made up", "thousand": 90000, "friends": (), "switches": (),
             "goals": ("first", "shaft", 90000, "second", "over"),
             "waits": {"first": (("wait", ("ticks", 5)),), "shaft": later.plug(1, 2, hole),
                       "second": later.plug(5, 6, (30.0, 0.0, 1.5))}}
    for lv in later.LEVELS.values():        # (each shaft's step for the hole is told by its last condition)
        for steps in lv["waits"].values():
            if steps[-1][0] == "fall" and steps[-1][-1][0] == "again":
                assert steps[-1][2][0] == "below" and steps[-1][2][1] == steps[-1][1][2] - 2.0, steps[-1]
    later.LEVELS[4] = level
    try:
        def go(places):
            logs = []
            d = drive.Driver(lambda *a: None, lambda: "", logs.append)
            d.later_begin(1.0, 100, 4, hole)
            reads = dict(box_reads({0: ((300.0, 0.0, 0.0), (1.0, 1.0, 1.0))}),
                         **{watches.device_specs(n)[3]: 1.0 for n in (2, 6)})
            d.scene_plays, d.later_go, d.push = lambda reads: False, lambda *a: None, lambda *a, **k: True
            d.s.update(goal=1, passed=[("first", 100)], later_step={"shaft": (2, 190)})
            d.later_walk(7.0, 200, reads, (10.2, 0.0, 2.62), (1.0, 0.0, 0.0), "shaft")
            assert d.s["goal"] == 2 and d.s["later_shaft"] == ("shaft", hole, 200), (d.s["goal"], logs)
            for tick, z in places:
                d.later_walk(tick / 30.0, tick, reads, (10.4, 0.0, z), (1.0, 0.0, 0.0), d.goals[d.s["goal"]])
            return d, logs
        d, logs = go([(204, 2.62), (230, 3.4), (260, 5.01), (264, 5.01)])
        assert d.s["goal"] == 1 and [g for g, _ in d.s["passed"]] == ["first"] and "later_shaft" not in d.s, \
                (d.s["goal"], logs)
        assert any("carried the unit up again" in l for l in logs) and "shaft" not in d.s["later_step"]
        d, logs = go([(204, 2.62), (230, 3.4), (260, 4.6), (264, 5.01)])        # (still on its way up)
        assert d.s["goal"] == 2 and "later_shaft" in d.s
        d, logs = go([(204, 2.62), (240, 1.5), (300, 5.01), (304, 5.01)])       # (it has been on the shaft's floor)
        assert d.s["goal"] == 2 and "later_shaft" not in d.s
        d, logs = go([(204, 2.62), (2100, 5.01), (2104, 5.01)])
        assert d.s["goal"] == 2 and "later_shaft" not in d.s
        # the rim: 1.0 before the place, held there whatever is pushed
        level["waits"]["rim"] = (("fall", (1.0, 0.0, 0.0, 14.0), ("ticks", 9000)),)
        level["goals"] = ("rim", "over")
        for x, first, last in ((0.0, 220, 300), (-4.0, 400, 500)):     # (from 5 off it is held for 300 ticks first)
            d, jumps = drive.Driver(lambda *a: None, lambda: "", lambda *a: None), []
            d.later_begin(1.0, 100, 4, hole)
            d.push = lambda *a, **k: jumps.append((a[4], k.get("jump"))) or True
            for tick in range(100, 700, 4):
                d.later_walk(tick / 30.0, tick, {}, (x, 0.0, 0.0), (1.0, 0.0, 0.0), "rim")
            hopped = [t for t, j in jumps if j]
            assert first < hopped[0] < last and len(hopped) >= 2, (x, hopped)
            assert all(b - a >= 30 for a, b in zip(hopped, hopped[1:])) and \
                    not [t for t, j in jumps for h in hopped if h < t < h + 30], jumps
    finally:
        del later.LEVELS[4]


@check
def later_jumps_and_columns():
    """The later levels' lesser means of getting on: a column that carries upwards is stood in until it has
    carried the unit; a jump from one place to another, made again when it falls short and begun over when the
    unit stands too low; a walk that waits for a wide turn of the view and goes back onto its line first; and the
    lists of columns and of edges."""
    drive = load_drive()
    for count, lv in later.LEVELS.items():
        assert set(lv.get("edges", ())) <= set(lv["goals"]), count
        for st, columns in lv.get("carried", {}).items():
            assert isinstance(st, int) and all(len(a) == len(b) == 3 and b[2] > a[2] + 1.0 and
                                               math.dist(a[:2], b[:2]) < 2.0
                                               for a, b in columns), (count, columns)
    # the walk over such a way: in the column nothing is pressed until the unit is up
    sent, logs = [], []
    d = drive.Driver(sent.append, lambda: "", logs.append)
    d.look_to, later.LEVELS[5] = lambda *a, **k: False, {"goals": ("up",)}
    d.s.update(later=5, goal=0, view=(0.0, 0.0))
    w = {"way": [(0.0, 0.0, 0.0, "walk"), (4.0, 0.0, 0.0, "walk"), (5.0, 0.0, 3.0, "carried"), (9.0, 0.0, 3.0, "walk")],
         "i": 2, "best": None, "tried": 0, "end": "there", "t": 100, "key": 1, "st": 0, "aim": None}
    stick = lambda: [tuple(float(v) for v in l.split()[3:5]) for lines in sent for l in lines
                     if l.split()[1:3] == ["stick", "left"]]
    d.later_follow(1.0, 100, {}, (4.05, 0.0, 0.0), (1.0, 0.0, 0.0), 1, w)
    d.later_follow(1.0, 104, {}, (4.05, 0.0, 1.8), (1.0, 0.0, 0.0), 1, w)
    assert not [v for v in stick() if v != (0.0, 0.0)] and w["i"] == 2, sent
    d.later_follow(1.0, 108, {}, (4.05, 0.0, 2.9), (1.0, 0.0, 0.0), 1, w)
    assert stick()[0][1] > 0.6 and abs(stick()[0][0]) < 0.05, sent
    # a wide turn is waited for, and only so long; from beside the way back onto it, in a slant
    way = lambda: dict(w, way=[(0.0, 0.0, 0.0, "walk"), (8.0, 0.0, 0.0, "walk")], i=1, best=None, tried=0)
    d.look = look.Look(ToyAim.CURVE, ToyAim.THRESHOLD, ToyAim.RAMPS, ToyAim.SPEED)
    still, walked = 0, None
    for k in range(20):
        sent.clear()
        d.s["view"] = (120.0, 0.0)
        d.later_follow(1.0 + k, 200 + 4 * k, {}, (2.0, 0.0, 0.0),
                       (math.cos(math.radians(120.0)), math.sin(math.radians(120.0)), 0.0), 1, way())
        if stick()[0] != (0.0, 0.0):
            walked = k
            break
        still += 1
    assert still == walked == 12, (still, walked, sent)
    # (but one that turns to and fro and comes no nearer is held all the same, not for good without a word)
    d.s.update(planner=type("P", (), {"ask": lambda self, **q: 1, "got": lambda self, n: None})(), later_turned=0)
    d.push, d.view_turning, blocked, turning = lambda *a, **k: True, lambda *a: False, [], way()
    d.later_blocked = lambda seconds, tick, *more: blocked.append(tick)
    for tick in range(4000, 6000, 8):
        a = 120.0 if tick // 8 % 6 < 4 else 20.0
        d.s["view"] = (a, 0.0)
        d.later_follow(tick / 30.0, tick, {}, (2.0, 0.0, 0.0), (math.cos(math.radians(a)), math.sin(math.radians(a)),
                                                                0.0), 1, turning)
    assert blocked and 4400 < blocked[0] < 4800, blocked[:1]
    del d.later_blocked, d.push, d.view_turning
    d.s["later_turned"] = 13
    sent.clear()
    d.s["view"] = (0.0, 0.0)
    d.later_follow(40.0, 600, {}, (2.0, 0.6, 0.0), (1.0, 0.0, 0.0), 1, way())
    assert abs(math.degrees(math.atan2(stick()[0][0], stick()[0][1])) - math.degrees(math.atan2(0.6, 1.2))) < 2.0, sent
    # held: a jump on, then a step to each side, but beside a shaft only over places the unit has stood on
    for edge, trail, moves in ((False, (), 3), (True, (), 0),
                               (True, [(2.0 + 0.3 * k, 0.0, 0.0) for k in range(-9, 9)], 1)):
        later.LEVELS[5] = {"goals": ("up",), "edges": ("up",) if edge else ()}
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.look_to, pushes = lambda *a, **k: False, []
        d.s.update(later=5, goal=0, view=(0.0, 0.0), trail=trail,
                   planner=type("P", (), {"ask": lambda self, **q: 1, "got": lambda self, n: None})())
        d.push = lambda *a, **k: pushes.append(k.get("jump")) or True
        held = way()
        for tick in range(2000, 2190, 4):
            d.later_follow(tick / 30.0, tick, {}, (2.0, 0.0, 0.0), (1.0, 0.0, 0.0), 1, held)
        assert len([1 for j in pushes if j]) == (2 if moves else 0) and len(pushes) == {3: 4, 0: 0, 1: 2}[moves], \
                (edge, pushes)
    # (and never while the view still turns: the stick would be taken from another view)
    d.s.update(later_look=2210)
    held.update(best=(1, 6.0, 2150), tried=0, until=None, way=way()["way"], i=1)
    for tick in range(2200, 2220, 4):
        d.later_follow(tick / 30.0, tick, {}, (2.0, 0.0, 0.0), (1.0, 0.0, 0.0), 1, held)
        assert len(pushes) == (2 if tick < 2210 else 3), (tick, pushes)
    # (before a low rim: hopped onto where the way itself goes down behind it, not where the fall
    # behind it is none of the way's)
    later.LEVELS[5] = {"goals": ("up",)}
    for behind, hops in (("drop", 2), ("walk", 0)):
        d.s.update(later_look=0, ground={"at": (2.0, 0.0, 0.0), "corner": [-1.0, -3.0], "size": 0.2,
                                         "rows": ["." * 18 + "o" * 12] * 30})
        rim = dict(way(), way=[(0.0, 0.0, 0.0, "walk"), (2.5, 0.0, 0.2, "walk"),
                               (3.2, 0.0, -3.4 if behind == "drop" else 0.2, behind)])
        del pushes[:]
        for tick in range(2400, 2500, 4):
            d.later_follow(tick / 30.0, tick, {}, (2.0, 0.0, 0.0), (1.0, 0.0, 0.0), 1, rim)
        assert pushes == ["crouched"] * hops, (behind, pushes)
    # (where the floors go no nearer: from the second time on one hop toward the goal, but into no fall)
    for blocks, letter, hops in ((0, ".", 0), (1, ".", 1), (1, "o", 0)):
        later.LEVELS[5] = {"goals": ("up",)}
        d.s.update(later_blocks={1: blocks}, ground={"at": (2.0, 0.0, 0.0), "corner": [-1.0, -3.0], "size": 0.2,
                                                     "rows": [letter * 30] * 30})
        d.look_to, near = lambda *a, **k: False, dict(way(), way=[], end="near", aim=(9.0, 0.0, 0.0), key=1)
        del pushes[:]
        for tick in range(2300, 2352, 4):
            d.later_blocked(tick / 30.0, tick, (2.0, 0.0, 0.0), (1.0, 0.0, 0.0), 1, near, "the floors go no nearer")
        assert pushes == ["crouched"] * hops, (blocks, letter, pushes)
    d.s.pop("ground")
    del later.LEVELS[5]
    # the jump: to its place first, then crouched over, again after 70 ticks, and from the first step again from below
    later.LEVELS[5] = {"name": "made up", "thousand": 91000, "goals": ("up", "over"),
                       "waits": {"up": (("fall", (0.0, 0.0, 0.0, 9.0), ("near", (0.0, 0.0, 0.0), 0.4)),
                                        ("leap", (2.0, 0.0, 1.6), (0.0, 0.0, 0.0), ("above", 1.4), ("lost", -1.0)))}}
    try:
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.later_begin(1.0, 1000, 5, (0.0, 0.0, 0.0))
        jumps, seen = [], []

        def push(pos, fw, target, ticks, tick, why, jump=False, pace=1.0):
            jumps.append((tick, target, jump))
            return True
        d.push = push
        step = lambda tick, *pos: (d.later_walk(tick / 30.0, tick, {}, pos, (1.0, 0.0, 0.0), "up"),
                                   seen.append(d.s["later_step"].get("up", (None,))[0]))
        step(1000, 0.1, 0.0, 0.0)
        for tick in range(1004, 1160, 4):
            step(tick, 0.1, 0.0, 0.0)
        assert seen[-1] == 1 and len(jumps) == 3 and all(j[1:] == ((2.0, 0.0, 1.6), "crouched") for j in jumps), jumps
        assert all(70 < b[0] - a[0] <= 76 for a, b in zip(jumps, jumps[1:])), jumps
        step(1240, 1.0, 0.0, 0.0)
        assert jumps[-1][1:] == ((0.0, 0.0, 0.0), False), jumps[-1]
        step(1244, 1.5, 0.0, 1.7)
        assert d.s["passed"] == [], d.s["passed"]                   # (in the air: neither up nor lost)
        for tick in (1248, 1252, 1256, 1260):
            step(tick, 1.5, 0.0, -1.4)
        assert seen[-1] == 0 and "again" in "".join(logs[-2:]), logs[-3:]
        for tick, x, z in ((1264, 0.0, 0.0), (1268, 2.0, 1.6), (1272, 2.0, 1.6), (1276, 2.0, 1.3), (1280, 2.0, 1.6),
                           (1284, 2.0, 1.6)):
            step(tick, x, 0.0, z)
        assert d.s["goal"] == 0, "two looks alike at a jump's top are no stand"
        step(1288, 2.0, 0.0, 1.6)
        step(1292, 2.0, 0.0, 1.6)
        assert [g for g, _ in d.s["passed"]] == ["up"], (d.s["passed"], logs[-4:])
        # on what lies over the first place, and nearer than that one: from there on, not back down
        d = drive.Driver(sent.append, lambda: "", logs.append)
        d.later_begin(1.0, 1000, 5, (0.0, 0.0, 0.0))
        d.push, d.s["later_step"] = push, {"up": (1, 1000)}
        step(1400, 1.2, 0.0, 1.0)
        assert jumps[-1] == (1400, (2.0, 0.0, 1.6), "crouched"), jumps[-1]
    finally:
        del later.LEVELS[5]
