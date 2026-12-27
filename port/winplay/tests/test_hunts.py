"""port/winplay/tests/test_hunts.py checks how the automated player searches for enemies and detects a lack
of progress. Start with squad_run for a script that waits for a squad to die and early_run for a planned
route to an enemy. Start with level_nobody for the checkpoint timer, then see level_kept_door and
level_long_way for what pauses or resets it."""

import types

from winplay import geometry, player_report
from winplay.player import common, hunts, level, progress, scripts_read, structures
from winplay.script_threads import LevelThread
from winplay.tests.support import change, check, put_back
from winplay.tests.level_worlds import answer_of, still_answer
from winplay.tests.fight_worlds import FightWatcher, FightWorld, SquadWorld, fire_world_run


# Constant types in a script expression (e_hs_type).
HS_REAL, HS_SHORT, HS_VOLUME, HS_AI = 6, 7, 13, 19
VITALITY_035_BITS = 0x3eb33333  # 0.35 as a single-precision script constant


def waiting_thread(thread_id, script, condition):
    """Build a thread evaluating the condition of a sleep-until call, innermost frame first."""
    function = condition[1]
    frames = [function, common.LEVEL_SLEEP_UNTIL, scripts_read.LEVEL_BLOCK]
    return LevelThread(thread_id, script, function, condition, 0, frames)


def volume_condition(index):
    """Build a script expression that tests whether all players are in the given trigger volume."""
    player_units = ("call", 28, None, [])
    return ("call", common.LEVEL_VOLUME_TESTS[2], None, [("value", HS_VOLUME, index), player_units])


def squad_run(kind=SquadWorld, foe=(3.0, 10.5, 1.0), limit=300.0, fight=True, **kw):
    """A stand whose script waits until none of a squad lives: the world, the level answer, the hunts' records."""
    w, lv = fire_world_run(watcher=FightWatcher, kind=kind, foe_until=1e9, foe=foe, limit=limit, fight=fight, **kw)
    return w, lv, lv.summary()["vitality"]["hunts"]


def last_said(lv, most=12):
    """What the level answer said last, for a check that fails."""
    return [r["what"] for r in lv.rows][-most:]


@check
def hunt_visible():
    """A close visible enemy stops a hunt even if it was skipped earlier. A hidden one permits a plan."""
    lv = still_answer()
    lv.begin_hunt(0.0, [0, 0, 0])
    lv.vital, lv.fight_on = {}, True
    lv.hunt_left[1] = 1000.0
    lv.enemies = lambda: [{"index": 1, "distance": common.LEVEL_FIGHT_CLOSE}]
    lv.plan_hunt = lambda second, r: True
    for visible in (True, False):
        lv.in_sight = lambda foe: visible
        assert lv.hunt_step(None, None, 0.0, common.LEVEL_HUNT_AFTER, {"unit centre": [0, 0, 0]}) == (not visible)


@check
def level_hunt():
    """Check that the player hunts enemies when a script waits for a squad to die or its vitality to fall.
    After standing for LEVEL_HUNT_AFTER seconds, the player walks to the nearest enemy on the same floor.
    The player fights until the wait ends and then walks to the next volume.
    With fighting off, the player stands there until the run ends."""
    w, lv, hunted = squad_run()
    assert w.foe_gone is not None and [p[0] for p in w.passed] == [9, 12] and w.deaths == 0, (
        w.foe_gone, w.passed, hunted, last_said(lv))
    assert len(hunted) == 1 and hunted[0]["pushes"] >= 2 and hunted[0]["ended"] and \
        hunted[0]["run second"] >= w.passed[0][1] + common.LEVEL_HUNT_AFTER - 2.0, hunted
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "a walk to the enemies a script waits for" in text and "to the nearest enemy" in text, text

    class StrengthWorld(SquadWorld):
        """The wait is for the group's vitality at 0.35 or under: function 18 on function 328."""

        def threads(self):
            vitality = ("call", common.LEVEL_LIVING[1], None, [("value", HS_AI, 0x25)])
            at_most = 18
            condition = ("call", at_most, None, [vitality, ("value", HS_REAL, VITALITY_035_BITS)])
            wait = waiting_thread(0x00280000, 40, condition)
            return [wait if t[2] == structures.LEVEL_EQUAL and t[1] == 40 else t for t in SquadWorld.threads(self)]
    w2, lv2, hunted2 = squad_run(StrengthWorld)
    assert [p[0] for p in w2.passed] == [9, 12] and hunted2, (w2.passed, lv2.hops)
    w3, _, hunted3 = squad_run(fight=False, limit=200.0)
    assert [p[0] for p in w3.passed] == [9] and not hunted3, w3.passed
    return "volume 9's wait, then the squad's end at %.0f s after %d pushes to it from %.0f s on, volume 12 at %.0f s" % (
        w.foe_gone, hunted[0]["pushes"], hunted[0]["run second"], w.passed[1][1])


@check
def level_hunt_let_be():
    """Check that the player limits how far it goes from the waiting place to pursue an enemy.
    It also gives up if each push moves it without closing the distance. It leaves that enemy alone
    for longer each time it gives up."""
    with put_back():
        change(LEVEL_HUNT_LEASH=5.0)        # (within the usual one the fight's whole range reaches it)
        w, _, hunted = squad_run(foe=(3.0, 16.5, 1.0), foe_shield=0.0, limit=200.0)
    assert [p[0] for p in w.passed] == [9] and hunted and hunted[0]["let be"] >= 1 and \
        geometry.flat(w.unit(), (3.0, 2.0)) <= 5.0 + 1.5, (w.passed, hunted, w.unit())

    class AwayWorld(SquadWorld):
        """An enemy that stays 7.5 from the unit, whatever it does: out of the fight's range (one within it is shot at)."""

        def read(self):
            SquadWorld.read(self)
            u = self.unit()
            self.foe = [u[0], u[1] + 7.5, u[2]]
    _, lv, hunted = squad_run(AwayWorld, limit=260.0, shield=0.0, foe_shield=0.0)
    times = hunted[0]["let be"] if hunted else 0
    assert times >= 2 and hunted[0]["pushes"] <= (times + 1) * hunts.HUNT_STALE and list(lv.hunt_times.values()) == [times], (
        hunted, lv.hunt_times)
    return "one that comes no nearer: let be %d times in %d pushes" % (times, hunted[0]["pushes"])


@check
def level_hunt_first():
    """With two scripts at one volume the squad that the second waits for is hunted while the first asks for nothing a stand
    can give, and a squad's end goes before a wait far off with no way."""
    class TwoWorld(SquadWorld):
        """Two scripts wait for volume 9: once it has passed, the one the answer goes for (40) waits on the level's structure
        index for good, the other (44) until none of the squad lives, then for volume 12."""

        def threads(self):
            got = SquadWorld.threads(self)
            other = [(0x002c0001, 44) + t[2:] for t in got if t[1] == 40]
            if self.waits == [12] or not self.waits:
                structure = ("call", common.LEVEL_GO_ON[0], None, [])
                condition = ("call", structures.LEVEL_EQUAL, None, [structure, ("value", HS_SHORT, 0)])
                got = [t for t in got if t[1] != 40] + [waiting_thread(0x00280000, 40, condition)]
            return got + other
    w, lv, hunted = squad_run(TwoWorld)
    stood = [t["script"] for t in lv.summary()["stands"]]
    assert w.foe_gone is not None and [p[0] for p in w.passed] == [9, 12] and \
        [h["ended"] is not None for h in hunted] == [True] and stood == [44] and any(
            "script 44, at volume 9's wait before, waits for a squad's end" in r["what"] for r in lv.rows), (
                w.foe_gone, w.passed, stood, last_said(lv))

    class FarWorld(SquadWorld):
        """Set back into the last fight: script 44 waits for a volume 60 away that was left behind, with no way to it, script
        40 for the squad's end and then for volume 12."""

        def __init__(self, start, boxes, waits, **world):
            boxes = {**boxes, 14: ((0.0, -60.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
            SquadWorld.__init__(self, start, boxes, waits[1:], **world)

        def threads(self):
            far = waiting_thread(0x002c0001, 44, volume_condition(14))
            return SquadWorld.threads(self) + [far]
    w2, lv2, _ = squad_run(FarWorld, foe=(0.0, 8.5, 1.0), shield=0.1, limit=200.0)
    stood = [t["script"] for t in lv2.summary()["stands"]]
    assert w2.foe_gone is not None and [p[0] for p in w2.passed] == [12] and stood[:1] == [40], (
        w2.foe_gone, w2.passed, stood, last_said(lv2))
    return "the second script's squad gone at %.0f s; before a wait 60 away at %.0f s" % (w.foe_gone, w2.foe_gone)


class HuntPlanner:
    """The planner's process: a fixed way of three places to every enemy, reported as SHORT of it, and none to a box."""
    problem = None

    def __init__(self, short):
        self.short, self.ways, self.answers = short, [], {}

    def ask(self, request):
        if "eye" in request:
            return None                 # (it does not tell what can be seen)
        n, hunt = len(self.answers) + 1, "box" not in request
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
    """FightWorld whose second wait is too early all the time, by a script global."""
    script_globals = {3: lambda t: 0}


class LastWorld(EarlyWorld):
    """EarlyWorld with no second wait asked for."""

    def __init__(self, start, boxes, waits, **k):
        EarlyWorld.__init__(self, start, boxes, waits[:1], **k)


WALKED = "the way to an enemy ends at place 3 of 3: walked to its end"
BACK = "back to the stand place after volume 9"


def early_run(short, limit, kind=EarlyWorld, **lines):
    """A unit with an enemy 26 away, and a planned way reported as SHORT of it. LINES: more of the way file. (the world,
    the answer, the planner, what the report's rows say)."""
    planner, begin = HuntPlanner(short), level.LevelAnswer.__init__

    def noted(self, *a, **k):
        begin(self, *a, **k)
        self.planner = planner
    with put_back():
        level.LevelAnswer.__init__ = noted
        w, lv = fire_world_run(watcher=FightWatcher, kind=kind, foe_until=1e9, fight=True, foe=(-3.0, 26.0, 1.0), shield=0.0,
                               limit=limit, ways=dict({
                                   "level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {},
                                   "ways": {}, "goals": [[9], [12]], "afters": {12: {"tests": [(3, "not", 0)], "most": 900.0}}},
                                   **lines))
    assert [p[0] for p in w.passed] == [9], w.passed
    return w, lv, planner, [r["what"] for r in lv.rows]


@check
def level_early_hunt():
    """While a wait is only too early and nothing else is asked for, an enemy that is out of reach of straight pushes is gone
    for by a planned way, walked to its end as in a squad's stand; one that two such ways did not come to is asked for again
    each PLAN_HUNT_AGAIN seconds. A way reported to end within PLAN_HUNT_SHORT of the enemy will do, one further off is
    not walked."""
    _, lv, planner, rows = early_run(3.0, 260.0)
    assert planner.ways and planner.ways[0]["to"][:2] == [-3.0, 26.0] and planner.ways[0]["near"] and \
        any(WALKED in q for q in rows), (planner.ways, rows[-8:])
    when = [q["run second"] for q in lv.plans if q["enemy"] is not None]
    assert common.PLAN_HUNTS < len(when) <= common.PLAN_HUNTS + 4 and all(
        b - a >= hunts.PLAN_HUNT_AGAIN for a, b in zip(when[1:], when[2:])), when
    _, _, planner, rows = early_run(17.0, 110.0)
    assert planner.ways and not any(WALKED in q for q in rows) and any("no planned way to an enemy" in q for q in rows), rows[-8:]
    return "an enemy 26 away: a planned way of 3 places walked to its end, asked for at %s s" % ", ".join(
        "%.0f" % q for q in when)


@check
def level_early_stand():
    """After a wait with a stand place and edges beside it the unit goes back to that place and stays there, whoever is about;
    without the edges it goes after the enemy. The same with no other wait asked for at all, unless its way on is walked at
    once."""
    stand = {"stands": {9: [4.5, 0.5, 0.0]}, "edges": {9}}
    for more, stays in ((stand, True), (dict(stand, edges=set()), False)):
        w, _, _, rows = early_run(3.0, 160.0, **more)
        assert (geometry.flat(w.unit(), [4.5, 0.5]) <= common.WAY_AT) == stays and any(BACK in q for q in rows) == stays and \
            any(WALKED in q for q in rows) != stays, (more, w.unit(), rows[-8:])
    for more, stays in ((stand, True), (dict(stand, onwards={9: (12, 0.0)}), False)):
        w, _, _, rows = early_run(3.0, 120.0, LastWorld, **more)
        assert any(BACK in q for q in rows) == stays, (more, w.unit(), rows[-8:])
        assert not stays or geometry.flat(w.unit(), [4.5, 0.5]) <= common.WAY_AT, (w.unit(), rows[-8:])
    return "back at the place, and off after the enemy without the edges"


# The search timer runs for a squad wait and stops when the script switches to a volume wait.
POPULATION = ("call", common.LEVEL_LIVING[0], None, [("value", HS_AI, 20)])
SQUAD_GONE = ("call", structures.LEVEL_EQUAL, None, [POPULATION, ("value", HS_SHORT, 0)])
PLAYERS_INSIDE = volume_condition(12)
STANDS_AT = {"unit centre": [0.0, 0.0, 1.0]}


def waits_for(expr):
    """Put script 40 at the given wait for the checkpoint timer checks."""
    return [waiting_thread(1, 40, expr)]


def standing_answer(**more):
    """A level answer that stands for script 40 at volume 9's passed wait, with these fields besides."""
    w = FightWorld([0.0, 0.0, 1.6], {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, (9,))
    lv = answer_of(w, FightWatcher)
    lv._row = lambda *a: None
    for name, value in dict(dict(stand_for=[40, 0.0], hop={}, gain_at=0.0, passed=[(40, 9)]), **more).items():
        setattr(lv, name, value)
    return lv


def enemy_off(away):
    return {"index": 6, "kind": 0, "peace": False, "body": 1.0, "distance": away, "height": 0.0, "at": [away, 0.0, 1.0],
            "shield": 0.0}


@check
def level_nobody():
    """A stand for a script that waits for a count of the living in which nobody is found: after STAND_FAR seconds ways are
    asked for to enemies three times as far off, after STAND_NOBODY the level's own checkpoint is gone back to, STUCK_BACKS
    times at most as for a stuck unit. A fight, a hit or a way to an enemy begins the count again, and a script that waits
    for anything else has none."""
    lv, whys, first = standing_answer(others=[enemy_off(90.0)]), {}, None
    lv.planner = types.SimpleNamespace(problem=None, ask=lambda request: 1)
    for t in range(0, 200, 5):
        lv.last_second = lv.gain_at = float(t)
        lv.note_nobody(float(t), waits_for(SQUAD_GONE))
        if first is None and lv.plan_hunt(float(t), STANDS_AT):
            first, lv.planned = t, None
        why = lv.stuck(STANDS_AT, float(t))
        if why:
            whys[t] = why
    assert first == common.STAND_FAR and min(whys) == common.STAND_NOBODY and "nobody was found for 150 s" in whys[150], (first, whys)
    lv.stuck_tries = progress.STUCK_BACKS
    assert lv.stuck(STANDS_AT, 199.0) is None
    for case in ("a hit", "a fight", "another wait", "a wait gone for", "near", "nothing"):
        lv = standing_answer()
        for t in range(0, 160, 5):
            lv.last_second = lv.gain_at = float(t)
            if t == 100:
                lv.hit_at = 100.0 if case == "a hit" else None
                lv.fight = {} if case == "a fight" else None
                lv.others = [enemy_off(5.0)] if case == "near" else []
            elif t == 105:
                lv.fight, lv.others = None, []
            lv.target = (40, 12) if case == "a wait gone for" else None
            lv.note_nobody(float(t), waits_for(PLAYERS_INSIDE if case == "another wait" else SQUAD_GONE))
        assert (lv.stuck(STANDS_AT, 155.0) is not None) == (case == "nothing"), case
    return "ways three times as far off after %d s, the checkpoint after %d s" % (first, min(whys))


@check
def level_kept_door():
    """At a shut door on the way that units keep shut the clock of a stuck unit stands still, for DOOR_KEPT_MOST seconds; not
    at one with nobody at it and no squad waited for."""
    for others, expr, before, still in ((2, PLAYERS_INSIDE, 0, True), (0, SQUAD_GONE, 0, True),
                                        (0, PLAYERS_INSIDE, 0, False), (2, PLAYERS_INSIDE, common.DOOR_KEPT_MOST, False)):
        lv = standing_answer(stand_for=None, target=(40, 9), box={},
                             door_kept={"index": 3, "from": -before, "last": 300.0, "others": others})
        lv.note_gain(STANDS_AT, 1.0, waits_for(expr))
        lv.gain_at = 0.0
        lv.note_gain(STANDS_AT, 320.0, waits_for(expr))
        assert (lv.stuck(STANDS_AT, 320.0) is None) == still, (others, expr, before)


@check
def level_long_way():
    """Check that fewer remaining waypoints count as progress while the script wait stays the same.
    A detour replaces part of the long route and changes the waypoint numbers. Once the player stops making
    progress, it counts as stuck after STUCK_AFTER seconds."""
    lv, along, stuck = standing_answer(stand_for=None, target=(40, 9), box={}, stuck_on=True, saving=None, dropped=None,
                                       hop={"volume": 9}), [[2.0 * k, 0.0, 0.0] for k in range(200)], []
    for t in range(0, 1600, 4):
        at = min(t // 4, 150)               # (the unit stands at the 151st place from 600 s on)
        lv.kept = {"volume": 9, "places": along, "at": at} if t < 400 or t >= 480 else {
            "volume": 9, "places": [[0.0, 9.0, 0.0]] * 3 + along[at:], "at": 3}
        here = {"unit centre": [2.0 * at, 0.0, 0.0]}
        lv.note_gain(here, float(t), waits_for(PLAYERS_INSIDE))
        if lv.stuck(here, float(t)) is not None:
            stuck.append(t)
    assert stuck[0] == 604 + progress.STUCK_AFTER, stuck[:3]       # (that place counted once more as a new one)
