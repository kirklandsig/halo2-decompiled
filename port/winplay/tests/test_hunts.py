"""port/winplay/tests/test_hunts.py: a wait for a squad's end: the unit goes for the living."""

from winplay import geometry, player_report
from winplay.player import common, hunts, level, progress
from winplay.tests.support import change, check, put_back
from winplay.tests.level_worlds import BackScripts
from winplay.tests.fight_worlds import FightWatcher, FightWorld, SquadWorld, fire_world_run


@check
def level_hunt():
    """A stand whose script waits until none of a squad lives. From LEVEL_HUNT_AFTER seconds on the unit walks to the nearest
    enemy on its floor, the fight does the rest, the wait passes and the next volume is walked to; with the fight off it
    stands to the end; an enemy beyond the leash is let be; so is one no push brings nearer, though every push moves the
    unit, and for longer each time; and with two scripts at one volume, the squad the second waits for is hunted while the
    first asks for nothing a stand can give; and a squad's end goes before a wait far off with no way."""
    go = lambda **kw: fire_world_run(watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, **kw)
    w, lv = go(fight=True, foe=(3.0, 10.5, 1.0), limit=300.0)
    s = lv.summary()["vitality"]
    assert w.foe_gone is not None and [p[0] for p in w.passed] == [9, 12] and w.deaths == 0, (
        w.foe_gone, w.passed, s["hunts"], s["fights"], [r["what"] for r in lv.rows][-12:])
    hunted = s["hunts"]
    assert len(hunted) == 1 and hunted[0]["pushes"] >= 2 and hunted[0]["ended"] and \
        hunted[0]["run second"] >= w.passed[0][1] + common.LEVEL_HUNT_AFTER - 2.0, hunted
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "a walk to the enemies a script waits for" in text and "to the nearest enemy" in text, text
    w2, lv2 = go(fight=False, foe=(3.0, 10.5, 1.0), limit=200.0)
    assert [p[0] for p in w2.passed] == [9] and not lv2.summary()["vitality"]["hunts"], w2.passed
    # (a shorter leash: with the fight's whole range in such a stand the usual one reaches it)
    with put_back():
        change(LEVEL_HUNT_LEASH=5.0)
        w3, lv3 = go(fight=True, foe=(3.0, 16.5, 1.0), foe_shield=0.0, limit=200.0)
    h3 = lv3.summary()["vitality"]["hunts"]
    assert [p[0] for p in w3.passed] == [9] and h3 and h3[0]["let be"] >= 1 and \
        geometry.flat(w3.unit(), (3.0, 2.0)) <= 5.0 + 1.5, (w3.passed, h3, w3.unit())

    class StrengthWorld(SquadWorld):
        """The wait is for the group's vitality at 0.35 or under: function 18 on function 328."""

        def threads(self):
            return [(0x00280000, 40, 18, ("call", 18, None, [("call", 328, None, [("value", 5, 0x25)]),
                                                             ("value", 7, 0x3eb33333)]), 0, [18, 21, 0])
                    if t[2] == 13 and t[1] == 40 else t for t in SquadWorld.threads(self)]
    w6, lv6 = fire_world_run(watcher=FightWatcher, kind=StrengthWorld, foe_until=1e9, fight=True, foe=(3.0, 10.5, 1.0),
                             limit=300.0)
    assert [p[0] for p in w6.passed] == [9, 12] and lv6.summary()["vitality"]["hunts"], (w6.passed, lv6.hops)

    class TwoWorld(SquadWorld):
        """Two scripts wait for volume 9: once it has passed, the one the answer goes for (40) waits on the level's structure
        index for good, the other (44) until none of the squad lives, then for volume 12."""

        def threads(self):
            got = SquadWorld.threads(self)
            other = [(0x002c0001, 44) + t[2:] for t in got if t[1] == 40]
            if self.waits == [12] or not self.waits:
                got = [t for t in got if t[1] != 40] + [
                    (0x00280000, 40, 13, ("call", 13, None, [("call", 510, None, []), ("value", 5, 0)]), 0,
                     [13, 21, 0])]
            return got + other
    w5, lv5 = fire_world_run(watcher=FightWatcher, kind=TwoWorld, foe_until=1e9, fight=True, foe=(3.0, 10.5, 1.0),
                             limit=300.0)
    s5 = lv5.summary()
    assert w5.foe_gone is not None and [p[0] for p in w5.passed] == [9, 12] and \
        [h["ended"] is not None for h in s5["vitality"]["hunts"]] == [True] and \
        [t["script"] for t in s5["stands"]] == [44] and \
        [r for r in lv5.rows if "script 44, at volume 9's wait before, waits for a squad's end" in r["what"]], (
            w5.foe_gone, w5.passed, s5["stands"], [r["what"] for r in lv5.rows][-12:])

    class FarWorld(SquadWorld):
        """Set back into the last fight: script 44 waits for a volume 60 away that was left behind, with no way to it, script
        40 for the squad's end and then for volume 12."""

        def __init__(self, start, boxes, waits, **world):
            boxes = dict(boxes)
            boxes[14] = ((0.0, -60.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)
            SquadWorld.__init__(self, start, boxes, waits[1:], **world)

        def threads(self):
            return SquadWorld.threads(self) + [
                (0x002c0001, 44, 34, ("call", 34, None, [("value", 5, 14), ("call", 500, None, [])]), 0, [34, 21, 0])]

    w7, lv7 = fire_world_run(watcher=FightWatcher, kind=FarWorld, foe_until=1e9, fight=True, foe=(0.0, 8.5, 1.0),
                             shield=0.1, limit=200.0)
    assert w7.foe_gone is not None and [p[0] for p in w7.passed] == [12] and \
        [t["script"] for t in lv7.summary()["stands"]][:1] == [40], (
            w7.foe_gone, w7.passed, [r["what"] for r in lv7.rows][:12])

    class AwayWorld(SquadWorld):
        """An enemy that stays 7.5 from the unit, whatever it does: out of the fight's range (one within it is shot at)."""

        def read(self):
            SquadWorld.read(self)
            u = self.unit()
            self.foe = [u[0], u[1] + 7.5, u[2]]
    w4, lv4 = fire_world_run(watcher=FightWatcher, kind=AwayWorld, foe_until=1e9, fight=True, limit=260.0, shield=0.0,
                             foe_shield=0.0)
    h4 = lv4.summary()["vitality"]["hunts"]
    assert h4 and h4[0]["let be"] >= 2 and h4[0]["pushes"] <= (h4[0]["let be"] + 1) * hunts.HUNT_STALE and \
        list(lv4.hunt_times.values()) == [h4[0]["let be"]], (h4, lv4.hunt_times)
    return "volume 9's wait, then the squad's end at %.0f s after %d pushes to it from %.0f s on, volume 12 at %.0f s; " \
        "the fight off: stood; beyond the leash: let be; one that comes no nearer: let be %d times in %d pushes; " \
        "the second script's squad gone at %.0f s; before a wait 60 away at %.0f s" % (
            w.foe_gone, hunted[0]["pushes"], hunted[0]["run second"], w.passed[1][1], h4[0]["let be"], h4[0]["pushes"],
            w5.foe_gone, w7.foe_gone)


@check
def level_early_hunt():
    """While a wait is only too early and nothing else is asked for, an enemy that is out of reach of straight pushes is gone
    for by a planned way, walked to its end as in a squad's stand; one that two such ways did not come to is asked for again
    each PLAN_HUNT_AGAIN seconds. A way that ends in the fight's reach of the enemy will do, one that ends further off is not
    walked."""
    class Planner:
        problem, sights = None, False

        def __init__(self, short):
            self.short, self.ways, self.answers = short, [], {}

        def ask(self, request):
            n = len(self.answers) + 1
            hunt = "box" not in request
            if hunt:
                self.ways.append(request)
            self.answers[n] = {"id": n, "whole": False, "length": 11.0, "left": self.short, "seconds": 0.1,
                               "way": [[-1.0, 1.0, 1.0, "walk"], [-3.0, 3.0, 1.0, "walk"], [-3.0, 9.0, 1.0, "walk"]]
                               if hunt else None, "why": None if hunt else "no way"}
            return n

        def answer(self, number):
            return self.answers.get(number)

        take = answer
    class EarlyWorld(FightWorld):
        script_globals = {3: lambda t: 0}

    class LastWorld(EarlyWorld):
        def __init__(self, start, boxes, waits, **k):
            EarlyWorld.__init__(self, start, boxes, waits[:1], **k)

    def go(short, limit, more={}, kind=EarlyWorld):
        planner, begin = Planner(short), level.LevelAnswer.__init__

        def noted(self, *a, **k):
            begin(self, *a, **k)
            self.planner = planner
        with put_back():
            level.LevelAnswer.__init__ = noted
            w, lv = fire_world_run(watcher=FightWatcher, kind=kind, foe_until=1e9, fight=True,
                                   foe=(-3.0, 26.0, 1.0), shield=0.0, limit=limit,
                                   ways={"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {},
                                         "avoid": {}, "ways": {}, "goals": [[9], [12]],
                                         "afters": {12: {"tests": [(3, "not", 0)], "most": 900.0}}, **more})
        rows = [r["what"] for r in lv.rows]
        return w, lv, planner, rows, any("the way to an enemy ends at place 3 of 3: walked to its end" in q for q in rows)
    w, lv, planner, rows, walked = go(3.0, 260.0)
    assert [p[0] for p in w.passed] == [9] and planner.ways and planner.ways[0]["to"][:2] == [-3.0, 26.0] and \
        planner.ways[0]["near"] and walked, (
        w.passed, planner.ways, rows[-8:])
    far = go(17.0, 110.0)
    assert far[2].ways and not far[4] and any("no planned way to an enemy" in q for q in far[3]), far[3][-8:]
    when = [q["run second"] for q in lv.plans if q["enemy"] is not None]
    assert common.PLAN_HUNTS < len(when) <= common.PLAN_HUNTS + 4 and all(
        b - a >= hunts.PLAN_HUNT_AGAIN for a, b in zip(when[1:], when[2:])), when
    # after a wait with a stand place and edges beside it the unit goes back to that place and stays there
    edge = {"stands": {9: [4.5, 0.5, 0.0]}, "edges": {9}}
    for more, near in ((edge, True), (dict(edge, edges=set()), False)):
        w5, lv5, planner, rows, walked = go(3.0, 160.0, more)
        assert [p[0] for p in w5.passed] == [9] and (geometry.flat(w5.unit(), [4.5, 0.5]) <= common.WAY_AT) == near and \
            walked != near and any("back to the stand place after volume 9" in q for q in rows) == near, (more, w5.unit(), rows[-8:])
    # and with no other wait asked for at all, unless its way on is walked at once
    for more, near in ((edge, True), (dict(edge, onwards={9: (12, 0.0)}), False)):
        w5, lv5, planner, rows, walked = go(3.0, 120.0, more, LastWorld)
        assert [p[0] for p in w5.passed] == [9] and \
            any("back to the stand place after volume 9" in q for q in rows) == near, (more, w5.unit(), rows[-8:])
        assert not near or geometry.flat(w5.unit(), [4.5, 0.5]) <= common.WAY_AT, (w5.unit(), rows[-8:])
    return "an enemy 26 away: a planned way of 3 places walked to its end, asked for at %s s" % ", ".join(
        "%.0f" % q for q in when)


@check
def level_nobody():
    """A stand for a script that waits for a count of the living in which nobody is found: after STAND_FAR seconds ways are
    asked for to enemies three times as far off, after STAND_NOBODY the level's own checkpoint is gone back to, STUCK_BACKS
    times at most as for a stuck unit. A fight, a hit or a way to an enemy begins the count again, and a script that waits
    for anything else has none. And at a shut door on the way that units keep shut the clock of a stuck unit stands still,
    for DOOR_KEPT_MOST seconds, not at one with nobody at it and no squad waited for."""
    living = ("call", 5, None, [("call", common.LEVEL_LIVING[0], None, [("value", 7, 20)]), ("value", 6, 0)])
    other = ("call", 34, None, [("value", 5, 12)])
    thread = lambda expr: [(1, 40, 21, expr, 0, [21, 0])]

    def answer():
        w = FightWorld([0.0, 0.0, 1.6], {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, (9,))
        lv = level.LevelAnswer({"point": 0, "direction": 1, "unit centre": 22}, BackScripts(w, 2.0), FightWatcher(w))
        lv.stand_for, lv.hop, lv.gain_at, lv.passed = [40, 0.0], {}, 0.0, [(40, 9)]
        lv._row = lambda *a: None
        return lv
    here = {"unit centre": [0.0, 0.0, 1.0]}
    lv = answer()
    asked = lv.planner = type("Planner", (), {"problem": None, "asked": [], "ask": lambda self, q: self.asked.append(q) or 1})()
    foe = {"index": 6, "kind": 0, "peace": False, "body": 1.0, "distance": 90.0, "height": 0.0, "at": [90.0, 0.0, 1.0],
           "shield": 0.0}
    lv.others, whys, first = [foe], {}, None
    for t in range(0, 200, 5):
        lv.last_second = lv.gain_at = float(t)
        lv.note_nobody(float(t), thread(living))
        if first is None and lv.plan_hunt(float(t), here):
            first, lv.planned = t, None
        why = lv.stuck(here, float(t))
        if why:
            whys[t] = why
    assert first == common.STAND_FAR and min(whys) == common.STAND_NOBODY and "nobody was found for 150 s" in whys[150], (first, whys)
    lv.stuck_tries = progress.STUCK_BACKS
    assert lv.stuck(here, 199.0) is None
    got = []
    for case in ("a hit", "a fight", "another wait", "a wait gone for", "near", "nothing"):
        lv = answer()
        for t in range(0, 160, 5):
            lv.last_second = lv.gain_at = float(t)
            if t == 100:
                lv.hit_at = 100.0 if case == "a hit" else None
                lv.fight = {} if case == "a fight" else None
                lv.others = [dict(foe, distance=5.0)] if case == "near" else []
            elif t == 105:
                lv.fight, lv.others = None, []
            lv.target = (40, 12) if case == "a wait gone for" else None
            lv.note_nobody(float(t), thread(other if case == "another wait" else living))
        got.append(lv.stuck(here, 155.0) is not None)
    assert got == [False] * 5 + [True], got
    # the door
    held = []
    for others, expr, most in ((2, other, 0), (0, living, 0), (0, other, 0), (2, other, common.DOOR_KEPT_MOST)):
        lv = answer()
        lv.stand_for, lv.target, lv.box = None, (40, 9), {}
        lv.door_kept = {"index": 3, "from": -most, "last": 300.0, "others": others}
        lv.note_gain(here, 1.0, thread(expr))
        lv.gain_at = 0.0
        lv.note_gain(here, 320.0, thread(expr))
        held.append(lv.stuck(here, 320.0) is None)
    assert held == [True, True, False, False], held
    # a long way with no wait on it: each of its places counts once, whether walked by the file or round one of them
    lv, went = answer(), []
    lv.stand_for, lv.target, lv.box, lv.stuck_on, lv.saving, lv.dropped, lv.hop = None, (40, 9), {}, True, None, None, {"volume": 9}
    along = [[2.0 * k, 0.0, 0.0] for k in range(200)]
    for t in range(0, 1600, 4):
        at = min(t // 4, 150)
        if t < 400 or t >= 480:
            lv.kept = {"volume": 9, "places": along, "at": at}
        else:
            lv.kept = {"volume": 9, "places": [[0.0, 9.0, 0.0]] * 3 + along[at:], "at": 3}
        lv.note_gain({"unit centre": [2.0 * at, 0.0, 0.0]}, float(t), thread(other))
        went.append(lv.stuck({"unit centre": [2.0 * at, 0.0, 0.0]}, float(t)) is not None)
    # (the last of them come to at 600 s, and the place it stands at then counted once more as a new one)
    assert went.index(True) * 4 == 604 + progress.STUCK_AFTER, went.index(True) * 4
    return "ways three times as far off after %d s, the checkpoint after %d s; the clock still at a door that is kept shut" % (
        first, min(whys))
