"""Test how the player deals with enemies it cannot see: behind a wall, round a corner or on another floor.

Start with level_sight, where the player asks the planner for a way to a hidden enemy. In level_ambush the player
stops near a hidden enemy and lets it come out. level_sight_height covers enemies above and below the player."""

from winplay.player import level, stands
from winplay.tests.support import change, check, put_back
from winplay.tests.worlds import level_report_text
from winplay.tests.level_worlds import with_planner
from winplay.tests.fight_worlds import FightWatcher, SquadWorld, fire_world_run


class SightPlanner:
    """A stand-in for the planner's process. Every enemy asked for is hidden for the first HIDDEN looks and seen from
    then on. There is no way anywhere."""
    problem = None

    def __init__(self, hidden):
        self.hidden, self.looks, self.ways, self.answers = hidden, 0, [], {}

    def ask(self, request):
        n = len(self.answers) + 1
        if "eye" in request:
            self.looks += 1
            self.answers[n] = {"id": n, "sees": [self.looks > self.hidden] * len(request["at"])}
        else:
            self.ways.append(request)
            self.answers[n] = {"id": n, "way": None, "whole": False, "why": "no way", "seconds": 0.1}
        return n

    def answer(self, number):
        return self.answers.get(number)

    take = answer


# A push can take the player past AMBUSH_NEAR before the next distance check.
AMBUSH_OVERSHOOT = 2.2


class AmbushPlanner(SightPlanner):
    """SightPlanner with a way of three places to every enemy. With OUT the enemy comes out, and is seen, once the unit's
    report says that it waits for it."""
    def __init__(self, out):
        super().__init__(1e9)
        self.out, self.level = out, None

    def ask(self, request):
        n = super().ask(request)
        if "eye" in request:
            waits = self.level is not None and any("behind something" in r["what"] for r in self.level.rows)
            self.answers[n]["sees"] = [self.out and waits] * len(request["at"])
        elif "box" not in request:
            self.answers[n].update(way=[[3.0, 3.2, 1.0, "walk"], [3.0, 5.0, 1.0, "walk"], [3.0, 6.9, 1.0, "walk"]], whole=True,
                                   why=None, length=5.0, left=0.0)
        return n


def ambush_run(out, times=stands.AMBUSH_TIMES):
    """Run an encounter in which the player approaches a hidden enemy and waits for it to come out.
    Return the world, the (run second, enemy distance) samples along the approach, the run seconds when
    each wait begins and the run seconds when the player gives up waiting."""
    planner, near = AmbushPlanner(out), []
    read_vitals = level.LevelAnswer.read_vitals

    def begun(answer):
        """Let the planner see when the player starts waiting for the enemy."""
        planner.level = answer

    def read(self, second):
        """Record how close the player comes to an enemy on a route without a target volume."""
        got = read_vitals(self, second)
        foes = [o["distance"] for o in self.others if not o["peace"]]
        if foes and self.current_way is not None and self.current_way["volume"] is None:
            near.append((second, min(foes)))
        return got
    with put_back():
        level.LevelAnswer.read_vitals = read
        change(AMBUSH_TIMES=times)
        w, lv = with_planner(planner, lambda: fire_world_run(
            watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, fight=True, foe=(3.0, 7.5, 1.0),
            shield=1.0, foe_shield=0.0, limit=200.0), begun)
    return w, near, *([r["run second"] for r in lv.rows if words in r["what"]] for words in (
        "behind something: the way to it waits", "did not come out in"))


@check
def level_ambush():
    """A way to an enemy behind something is stopped within AMBUSH_NEAR of it and the view turned to it. One that comes out is
    fought from there; one that does not ends the way after AMBUSH_FOR seconds, AMBUSH_TIMES in all, and only then is it
    walked up to. Without the rule the first way leads on, to where it strikes."""
    least = stands.AMBUSH_NEAR - AMBUSH_OVERSHOOT
    w, near, waits, ends = ambush_run(True)
    came = min(d for _, d in near)
    assert len(waits) == 1 and not ends and w.foe_gone is not None and w.passed_waits() == [9, 12] and came >= least, (
        waits, ends, w.foe_gone, came)
    gone = w.foe_gone
    _, near, waits, ends = ambush_run(False)
    kept_off = min(d for t, d in near if t <= ends[-1])
    assert len(waits) == stands.AMBUSH_TIMES == len(ends) and kept_off >= least and all(
        stands.AMBUSH_FOR - 0.5 <= b - a <= stands.AMBUSH_FOR + 2.5 for a, b in zip(waits, ends)), (waits, ends, kept_off)
    _, near, none, _ = ambush_run(False, times=0)
    # (the made-up enemy strikes from 3.6 on: the unit turns back there)
    without = min(d for _, d in near)
    assert not none and without < kept_off - 0.5, (none, without, kept_off)
    return "let come from %.1f away, gone at %.0f s; one that stays hidden: %d waits of %g s, no nearer than %.1f; without the " \
        "rule %.1f" % (came, gone, len(waits), stands.AMBUSH_FOR, kept_off, without)


def sight_run(planner, high=1.0, limit=300.0):
    """Run a fight in which the script waits for the enemy squad to die.
    Set the enemy's vertical coordinate to high. Pass None to run without a planner.
    Return the world and the level answer."""
    return with_planner(planner, lambda: fire_world_run(
        watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, fight=True, foe=(3.0, 6.5, high),
        shield=0.0, foe_shield=0.0, limit=limit))


@check
def level_sight():
    """Checks that the unit asks for a way to a hidden enemy and fires its first burst more than 20 seconds later
    than it does without the planner. Once the enemy is gone the wait for the squad's end passes."""
    def first(lv):
        return min((r["run second"] for r in lv.rows if "a burst" in r["what"]), default=1e9)
    planner = SightPlanner(160)
    (w, lv), (blind, lv2) = sight_run(planner), sight_run(None)
    summary = lv.summary()
    requests, seen, hidden = summary["sights"]
    assert w.foe_gone is not None and blind.foe_gone is not None and w.passed_waits() == [9, 12], (w.foe_gone, w.passed)
    assert first(lv) > first(lv2) + 20.0 and requests == planner.looks and hidden >= planner.hidden - 1 and seen > 0, (
        first(lv), first(lv2), summary["sights"])
    hunts = [q for q in planner.ways if "box" not in q]
    assert hunts and hunts[0]["to"][:2] == [3.0, 6.5], planner.ways
    text = level_report_text(summary, lv.rows)
    assert "which enemies the unit can see" in text, text
    return "hidden for %d reads: the first burst at %.0f s (%.0f s with no such answers), a planned way to it asked for %d " \
        "times" % (hidden, first(lv), first(lv2), len(hunts))


@check
def level_sight_height():
    """An enemy well above the unit's floor is fought when the planner says it is seen, and only then. One at touching distance
    counts as seen even when called hidden if its height differs by at most 0.6. One the planner has said nothing of
    counts as seen. enemies() leaves out one on another floor that is not seen, too steep to aim at or too far in height."""
    (seen, _), (hidden, _), (untold, lv) = (sight_run(p, 4.0, 150.0) for p in (SightPlanner(0), SightPlanner(1e9), None))
    assert seen.foe_gone is not None and hidden.foe_gone is None and untold.foe_gone is None and not lv.fights, (
        seen.foe_gone, hidden.foe_gone, untold.foe_gone)
    lv.planner = SightPlanner(0)
    lv.sight, lv.last_second = {5: {"sees": False, "at": 9.0, "seen": -1e9}, 7: {"sees": True, "at": 9.5, "seen": 9.5}}, 10.0
    assert lv.in_sight({"index": 5, "distance": 1.2, "height": 0.1}) and \
        not lv.in_sight({"index": 5, "distance": 1.2, "height": -1.0}) and \
        lv.in_sight({"index": 6, "distance": 1.2, "height": -1.0})
    lv.others = [dict(o, kind=0, peace=False, body=1.0) for o in (
        {"index": 7, "distance": 3.0, "height": 3.0}, {"index": 7, "distance": 1.0, "height": 3.0},
        {"index": 7, "distance": 6.0, "height": -5.5}, {"index": 5, "distance": 3.0, "height": 3.0})]
    assert [o["distance"] for o in lv.enemies()] == [3.0], lv.enemies()
    return "one three higher gone at %.0f s when seen, never fought when not" % seen.foe_gone
