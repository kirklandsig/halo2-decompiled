"""port/winplay/tests/test_hunts.py checks how the automated player searches for enemies and detects a lack
of progress. Start with squad_run for a script that waits for a squad to die and early_run for a planned
route to an enemy. Start with level_nobody for the checkpoint timer, then see level_kept_door and
level_long_way for what pauses or resets it."""

import types

from winplay import geometry
from winplay.script_threads import LevelThread
from winplay.player import common, hunts, progress, structures
from winplay.tests.support import change, check, put_back
from winplay.tests.level_worlds import still_answer, waiting_thread, with_planner
from winplay.tests.worlds import (
    CURRENT_STRUCTURE, PLAYER_UNITS, SHORT_INTEGER, VOLUME_HAS_ALL, last_rows, level_report_text, script_call,
    script_volume_test, stand_in_ways)
from winplay.tests.fight_worlds import FightWatcher, FightWorld, SquadWorld, enemy_to_east, fight_answer, fire_world_run


# Constant types in a script expression (e_hs_type).
HS_REAL, HS_AI = 6, 19
VITALITY_035_BITS = 0x3eb33333  # 0.35 as a single-precision script constant


def read_squad_threads(world):
    """Give names to the fields of every squad thread, including the sleeping script's plain tuple."""
    return [LevelThread(*thread) for thread in SquadWorld.threads(world)]


def squad_run(kind=SquadWorld, foe=(3.0, 10.5, 1.0), limit=300.0, fight=True, **kw):
    """A stand whose script waits until none of a squad lives: the world, the level answer, the hunts' records."""
    w, lv = fire_world_run(watcher=FightWatcher, kind=kind, foe_until=1e9, foe=foe, limit=limit, fight=fight, **kw)
    return w, lv, lv.summary()["vitality"]["hunts"]


@check
def hunt_visible():
    """A close visible enemy blocks a hunt step even if it was skipped earlier. A hidden one permits a plan."""
    lv = still_answer()
    lv.begin_hunt(0.0, [0, 0, 0])
    lv.vital, lv.fight_on = {}, True
    lv.hunt_left[1] = 1000.0
    lv.enemies = lambda: [{"index": 1, "distance": common.LEVEL_FIGHT_CLOSE}]
    lv.plan_hunt = lambda second, r: True
    for visible in (True, False):
        lv.in_sight = lambda foe: visible
        assert lv.hunt_step(None, None, 0.0, common.LEVEL_HUNT_AFTER, {"unit center": [0, 0, 0]}) == (not visible)


@check
def level_hunt():
    """Check that the player hunts enemies when a script waits for a squad to die or its vitality to fall.
    After standing for LEVEL_HUNT_AFTER seconds, the player walks to the nearest enemy on the same floor.
    The player fights until the wait ends and then walks to the next volume.
    With fighting off, the player stands there until the run ends."""
    w, lv, hunted = squad_run()
    assert w.foe_gone is not None and w.passed_waits() == [9, 12] and w.deaths == 0, (
        w.foe_gone, w.passed, hunted, last_rows(lv))
    assert len(hunted) == 1 and hunted[0]["pushes"] >= 2 and hunted[0]["ended"] and \
        hunted[0]["run second"] >= w.passed[0][1] + common.LEVEL_HUNT_AFTER - 2.0, hunted
    text = level_report_text(lv.summary(), lv.rows)
    assert "a walk to the enemies a script waits for" in text and "to the nearest enemy" in text, text

    class StrengthWorld(SquadWorld):
        """The script tests for vitality at or below 0.35 (function 18 on 328). The world waits for the kill."""

        def threads(self):
            vitality = script_call(common.LEVEL_LIVING[1], ("value", HS_AI, 0x25))
            at_most = 18
            condition = script_call(at_most, vitality, ("value", HS_REAL, VITALITY_035_BITS))
            wait = waiting_thread(0x00280000, 40, condition)
            return [wait if t.function == structures.LEVEL_EQUAL and t.script == 40 else t for t in read_squad_threads(self)]
    w2, lv2, hunted2 = squad_run(StrengthWorld)
    assert w2.passed_waits() == [9, 12] and hunted2, (w2.passed, lv2.hops)
    w3, _, hunted3 = squad_run(fight=False, limit=200.0)
    assert w3.passed_waits() == [9] and not hunted3, w3.passed
    return "volume 9's wait, then the squad's end at %.0f s after %d pushes to it from %.0f s on, volume 12 at %.0f s" % (
        w.foe_gone, hunted[0]["pushes"], hunted[0]["run second"], w.passed[1][1])


@check
def level_hunt_let_be():
    """Check that the player limits how far it goes from the waiting place to pursue an enemy.
    It also gives up if each push moves it without closing the distance. Each time it gives up,
    it doubles the previous delay after the first, up to eight times HUNT_LET."""
    with put_back():
        change(LEVEL_HUNT_LEASH=5.0)        # (within the usual one the fight's whole range reaches it)
        w, _, hunted = squad_run(foe=(3.0, 16.5, 1.0), foe_shield=0.0, limit=200.0)
    assert w.passed_waits() == [9] and hunted and hunted[0]["let be"] >= 1 and \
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
    """Check when the player gives a squad hunt priority over another script's wait.
    After both scripts pass volume 9, the first waits indefinitely for a structure change.
    The player hunts the squad that the second script waits for.
    In a separate run the hunt takes priority over a distant volume with no route to it."""
    class TwoWorld(SquadWorld):
        """Two scripts wait for volume 9: once it has passed, the one the answer goes for (40) waits on the level's structure
        index for good, the other (44) until none of the squad lives, then for volume 12."""

        def threads(self):
            got = read_squad_threads(self)
            other = [t._replace(id=0x002c0001, script=44) for t in got if t.script == 40]
            if self.waits == [12] or not self.waits:
                structure = script_call(CURRENT_STRUCTURE)
                condition = script_call(structures.LEVEL_EQUAL, structure, ("value", SHORT_INTEGER, 0))
                got = [t for t in got if t.script != 40] + [waiting_thread(0x00280000, 40, condition)]
            return got + other
    w, lv, hunted = squad_run(TwoWorld)
    stood = [t["script"] for t in lv.summary()["stands"]]
    assert w.foe_gone is not None and w.passed_waits() == [9, 12] and \
        [h["ended"] is not None for h in hunted] == [True] and stood == [44] and any(
            "script 44, at volume 9's wait before, waits for a squad's end" in r["what"] for r in lv.rows), (
                w.foe_gone, w.passed, stood, last_rows(lv))

    class FarWorld(SquadWorld):
        """Set back into the last fight: script 44 waits for a volume 60 away that was left behind, with no way to it, script
        40 for the squad's end and then for volume 12."""

        def __init__(self, start, boxes, waits, **world):
            boxes = {**boxes, 14: ((0.0, -60.0, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)}
            SquadWorld.__init__(self, start, boxes, waits[1:], **world)

        def threads(self):
            far = waiting_thread(0x002c0001, 44, script_volume_test(14, VOLUME_HAS_ALL, PLAYER_UNITS))
            return SquadWorld.threads(self) + [far]
    w2, lv2, _ = squad_run(FarWorld, foe=(0.0, 8.5, 1.0), shield=0.1, limit=200.0)
    stood = [t["script"] for t in lv2.summary()["stands"]]
    assert w2.foe_gone is not None and w2.passed_waits() == [12] and stood[:1] == [40], (
        w2.foe_gone, w2.passed, stood, last_rows(lv2))
    return "the second script's squad gone at %.0f s; before a wait 60 away at %.0f s" % (w.foe_gone, w2.foe_gone)


class HuntPlanner:
    """The planner's process: a fixed way of three places to every enemy, reported as SHORT of it, and none to a box."""
    problem = None

    def __init__(self, short):
        self.short, self.requests, self.answers = short, [], {}

    def ask(self, request):
        if "eye" in request:
            return None                 # (it does not tell what can be seen)
        n, hunt = len(self.answers) + 1, "box" not in request
        if hunt:
            self.requests.append(request)
        self.answers[n] = {"id": n, "whole": False, "length": 11.0, "left": self.short, "seconds": 0.1,
                           "way": [[-1.0, 1.0, 1.0, "walk"], [-3.0, 3.0, 1.0, "walk"], [-3.0, 9.0, 1.0, "walk"]]
                           if hunt else None, "why": None if hunt else "no way"}
        return n

    def answer(self, number):
        return self.answers.get(number)

    take = answer


class EarlyWorld(FightWorld):
    """FightWorld that keeps global 3 at zero so the second wait is delayed until the rule times out."""
    script_globals = {3: lambda t: 0}


class LastWorld(EarlyWorld):
    """EarlyWorld with no second wait asked for."""

    def __init__(self, start, boxes, waits, **k):
        EarlyWorld.__init__(self, start, boxes, waits[:1], **k)


WALKED = "the way to an enemy ends at place 3 of 3: walked to its end"
BACK = "back to the stand place after volume 9"


def early_run(short, limit, kind=EarlyWorld, **lines):
    """Run a level where no wait after volume 9's can be gone for, with an enemy about 26 from the start.
    The planner reports that the way ends SHORT units from the enemy. LINES adds entries to the way file.
    Return the world, the level answer, the planner and what the report's rows say."""
    planner = HuntPlanner(short)
    ways = stand_in_ways({}, start=(0.0, 0.0, 1.0, 0.0), goals=[[9], [12]],
                         afters={12: {"tests": [(3, "not", 0)], "most": 900.0}})
    ways.update(lines)
    w, lv = with_planner(planner, lambda: fire_world_run(
        watcher=FightWatcher, kind=kind, foe_until=1e9, fight=True, foe=(-3.0, 26.0, 1.0),
        shield=0.0, limit=limit, ways=ways))
    assert w.passed_waits() == [9], w.passed
    return w, lv, planner, [r["what"] for r in lv.rows]


@check
def level_early_hunt():
    """Check how the player hunts a distant enemy while its only remaining script wait is delayed.
    When direct pushes cannot reach the enemy, the player follows a planned route to its end, as it
    does while waiting for a squad to die. For this partial route the planner must report at most
    PLAN_HUNT_SHORT left to the enemy. After two counted requests or one rejected route, the player waits
    at least PLAN_HUNT_AGAIN seconds between requests for that enemy."""
    _, lv, planner, rows = early_run(3.0, 260.0)
    assert planner.requests and planner.requests[0]["to"][:2] == [-3.0, 26.0] and planner.requests[0]["near"] and \
        any(WALKED in q for q in rows), (planner.requests, rows[-8:])
    when = [q["run second"] for q in lv.plans if q["enemy"] is not None]
    assert common.PLAN_HUNTS < len(when) <= common.PLAN_HUNTS + 4 and all(
        b - a >= hunts.PLAN_HUNT_AGAIN for a, b in zip(when[1:], when[2:])), when
    _, _, planner, rows = early_run(17.0, 110.0)
    assert planner.requests and not any(WALKED in q for q in rows) and \
        any("no planned way to an enemy" in q for q in rows), rows[-8:]
    return "an enemy 26 away: a planned way of 3 places walked to its end, asked for at %s s" % ", ".join(
        "%.0f" % q for q in when)


@check
def level_early_stand():
    """Check when the unit goes back to its stand place after a wait, although an enemy is about.
    With an "edges" line in the way file for that volume it goes back and stays there. Without one it goes after the enemy.
    With no other wait asked for at all it goes back too, unless the volume has an "onward" line.
    That line prevents the return even when there is no route to walk."""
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


# Two waits of a script, until none of a squad lives and until the players are inside volume 12, and a read of the unit.
# The search timer runs for the squad wait and stops when the script switches to the volume wait.
POPULATION = script_call(common.LEVEL_LIVING[0], ("value", HS_AI, 20))
SQUAD_GONE = script_call(structures.LEVEL_EQUAL, POPULATION, ("value", SHORT_INTEGER, 0))
PLAYERS_INSIDE = script_volume_test(12, VOLUME_HAS_ALL, PLAYER_UNITS)
STANDS_AT = {"unit center": [0.0, 0.0, 1.0]}


def waits_for(expr):
    """Return the threads of a level in which only script 40 runs and waits for EXPR."""
    return [waiting_thread(1, 40, expr)]


def standing_answer(**more):
    """A level answer that stands for script 40 at volume 9's passed wait, with these fields besides."""
    # Keep the real push method so an unexpected movement command fails the timer checks.
    lv = fight_answer()
    lv.stand_for, lv.trip, lv.gain_at, lv.passed = [40, 0.0], {}, 0.0, [(40, 9)]
    for name, value in more.items():
        setattr(lv, name, value)
    return lv


@check
def level_nobody():
    """Check how long the player waits for a squad to die without finding an enemy.
    After STAND_FAR seconds the player asks for routes to enemies up to three times as far away.
    After STAND_NOBODY seconds it calls for a return to the level's checkpoint. The same STUCK_BACKS
    limit applies as when the player gets stuck.
    A fight, a hit or a route to an enemy restarts the timer. Other script waits have no such timer."""
    lv = standing_answer(others=[enemy_to_east(90.0, shield=0.0, body=1.0)])
    whys, first = {}, None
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
                lv.others = [enemy_to_east(5.0, shield=0.0, body=1.0)] if case == "near" else []
            elif t == 105:
                lv.fight, lv.others = None, []
            lv.target = (40, 12) if case == "a wait gone for" else None
            lv.note_nobody(float(t), waits_for(PLAYERS_INSIDE if case == "another wait" else SQUAD_GONE))
        assert (lv.stuck(STANDS_AT, 155.0) is not None) == (case == "nothing"), case
    return "ways three times as far off after %d s, the checkpoint after %d s" % (first, min(whys))


@check
def level_kept_door():
    """Check when a shut door on the way resets the clock that tells whether the unit is stuck.
    The clock resets if other units are at the door or a script waits for a squad to die.
    The last sighting must be within DOOR_KEPT seconds and the first within DOOR_KEPT_MOST seconds.
    The clock runs on at a door with nobody at it and no squad waited for."""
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
                                       trip={"volume": 9}), [[2.0 * k, 0.0, 0.0] for k in range(200)], []
    for t in range(0, 1600, 4):
        at = min(t // 4, 150)               # (the unit stands at the 151st place from 600 s on)
        lv.current_way = {"volume": 9, "places": along, "at": at} if t < 400 or t >= 480 else {
            "volume": 9, "places": [[0.0, 9.0, 0.0]] * 3 + along[at:], "at": 3}
        here = {"unit center": [2.0 * at, 0.0, 0.0]}
        lv.note_gain(here, float(t), waits_for(PLAYERS_INSIDE))
        if lv.stuck(here, float(t)) is not None:
            stuck.append(t)
    assert stuck[0] == 604 + progress.STUCK_AFTER, stuck[:3]       # (that place counted once more as a new one)
