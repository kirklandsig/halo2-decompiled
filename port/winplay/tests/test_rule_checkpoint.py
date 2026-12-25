"""port/winplay/tests/test_rule_checkpoint.py: driver_rules/checkpoint.py: the stop while the game waits to make a checkpoint."""

from winplay.driver_rules import checkpoint, with_rules
from winplay.driver_rules.checkpoint import Checkpoint
from winplay.tests.support import check


@check
def driven_checkpoint():
    """A small world in which the game waits 240 ticks to make a checkpoint, by its own rule for enemies: the unit goes back
    round a corner and gets it, and one without the rule, which walks on, does not. It stands still with nobody in the way,
    and does not stop on a ship, in a seat, with a low shield, for one at arm's length, or for a request that comes too soon
    after a checkpoint."""

    class Own:
        """What the rule finds of the driver, in a corridor along x with a corner at 0: who stands past 0 is seen from (9, 0)."""
        def __init__(self, x=1.0, foe=(9.0, 0.0, 0.0)):
            self.at, self.x, self.tick, self.stage, self.since, self.safe, self.saw, self.made = [], x, 1000, 1, 1000, 0, 1000, None
            self.goals, self.foe, self.said, self.sent = (9000, "there"), foe, [], []
            self.s = {"later": 75, "goal": 0, "checkpoint": 0, "vit_now": (30.0, 70.0, 1.0, 1.0),
                      "trail": [(-8.0 + 0.5 * n, 0.0, 0.0) for n in range(int(2 * (x + 8.0)) + 1)]}

        def later_level(self):
            return {"waits": {"there": (("stand", 1), ("aboard", 1))}}

        def later_sample(self, *more):
            pass

        def enemy(self, team):
            return team != 1

        def sees(self, a):
            return a[4] > 0

        def send(self, lines):
            self.sent += lines

        def log(self, line):
            self.said.append(line)

        def where(self, p):
            return "%.1f" % p[0]

        def shield(self, seconds, tick, pos, fw):
            return False

        def fight(self, seconds, tick, pos, fw):
            return abs(self.foe[0] - pos[0]) < 9.0

        def fight_end(self, tick, why):
            self.s["fight"]["on"] = False

        def retreat_step(self, tick, pos, fw):
            path = self.s["retreat_path"]
            while path and abs(path[0][0] - pos[0]) < 0.45:
                path.pop(0)
            if path:
                self.x -= 4 * 0.066
            return bool(path)

        def play(self, ticks, walks=0.05):
            """The world for so many ticks: the unit's own rules, else it walks on; and the game's look every eleven."""
            for self.tick in range(self.tick, self.tick + ticks, 4):
                pos, d = (self.x, 0.0, 0.0), abs(self.foe[0] - self.x)
                if self.x > 0.0:
                    self.saw = self.tick
                self.s["actors"] = [(5, 58, 7, self.foe, 3 if self.x > 0.0 else 0, 1.0)]
                self.later_sample(0.0, self.tick, {checkpoint.STAGE: self.stage, checkpoint.SINCE: self.since}, None, pos, None)
                if not self.shield(0.0, self.tick, pos, None) and not self.fight(0.0, self.tick, pos, None):
                    self.x += 4 * walks
                self.at.append(self.x)
                if self.stage == 1 and self.tick % 12 == 0:
                    self.safe = 0 if d < 4.0 or d < 12.0 and self.tick - self.saw < 90 or d < 15.0 and self.x > 0.0 else self.safe + 1
                    if self.safe == 3:
                        self.stage, self.made = 0, self.tick
                    elif self.tick - self.since >= 240:
                        self.stage = 0
    without = Own()
    without.play(400)
    names = {"WATCHES": ["a", checkpoint.STAGE]}
    kept = with_rules(Own, names, (Checkpoint,))
    assert names["WATCHES"] == ["a"] + list(checkpoint.WATCHES), names
    assert with_rules(kept, names, (Checkpoint,)) is kept and len(names["WATCHES"]) == 4, "added twice"
    assert with_rules(object, names, (Checkpoint,)) is object, "added to a driver that has nothing of it"
    unit = kept()
    unit.play(400)
    assert without.made is None and unit.made and min(unit.at) < -1.0 and unit.at[-1] > 0.0, (without.made, unit.made, min(unit.at), unit.at[-1])
    assert "keeping" not in unit.s and unit.s["return"] and unit.s["return"][-1][0] == 1.0, unit.s.get("return")
    assert len([l for l in unit.said if "waits to make" in l]) == 1 and any("has made its checkpoint" in l for l in unit.said), unit.said
    # near the middle of its volume the driver asks for no way back, only for a fight: the rule holds there too
    near = kept()
    near.shield, near.s["fight"] = lambda *a: False, {"on": True}
    near.play(400)
    assert near.made and min(near.at) < -1.0 and near.s["fight"] == {"on": False}, (near.made, near.at)
    # nobody in the way: it stands still until the checkpoint is made
    calm = kept(foe=(30.0, 0.0, 0.0))
    calm.play(60)
    assert calm.made and set(calm.at[:9]) == {1.0}, (calm.made, calm.at)
    # where it does not stop
    for change in ({"goal": 1, "later_step": {"there": (1, 0)}}, {"seat": {"seat": 0}}, {"vit_now": (30.0, 70.0, 1.0, 0.2)}, {"later": None},
                   {"checkpoint": 950}, {"kept_at": 900}, {"retreat": 990}):
        one = kept()
        one.s.update(change)
        one.play(20)
        assert "keeping" not in one.s and not one.said, change
    beside = kept(foe=(2.0, 0.0, 0.0))
    beside.play(20)
    assert not beside.said, "it turned its back on one at arm's length"
    beside.foe = (30.0, 0.0, 0.0)               # (that one is beaten: the rest of the time is used)
    beside.play(60)
    assert beside.made and len(beside.said) == 2, (beside.made, beside.said)
    # and with one in the way that only the game has found
    told = kept()
    told.s["actors"] = [(5, 58, 7, (20.0, 0.0, 0.0), 0, 1.0)]
    for tick, holds in ((1000, checkpoint.NOBODY), (1004, 77), (1000 + checkpoint.LOOK, 77)):
        told.later_sample(0.0, tick, {checkpoint.STAGE: 1, checkpoint.SINCE: 1000, checkpoint.HOLDS: holds}, None, (1.0, 0.0, 0.0), None)
        assert told.shield(0.0, tick, (1.0, 0.0, 0.0), None) and bool(told.s.get("retreat_path")) is (tick == 1000 + checkpoint.LOOK), tick
    # nor in a lift, as long as that carries it
    ride = kept()
    for tick, z in ((1000, 0.0), (1004, 1.0), (1008, 2.0), (1012, 2.0), (1008 + checkpoint.SINCE_LIFT, 2.0)):
        ride.s["actors"] = []
        ride.later_sample(0.0, tick, {checkpoint.STAGE: 1, checkpoint.SINCE: 1000}, None, (1.0, 0.0, z), None)
        assert ride.shield(0.0, tick, (1.0, 0.0, z), None) is (tick in (1000, 1008 + checkpoint.SINCE_LIFT)), tick
    # one that stays in the way: after the request's time the unit goes on, and does not wait for the next one at once
    held = kept()
    held.s["trail"] = [(1.0, 0.0, 0.0)]
    held.play(8)
    assert held.made is None and "keeping" not in held.s and len(held.said) == 2 and held.s["kept_at"] == 1000, held.said
    # (and not back to one that it left behind)
    held = kept()
    held.s["trail"] = [(-6.0, 0.0, 0.0), (-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)]
    held.s["actors"] = [(5, 58, 7, (9.0, 0.0, 0.0), 3, 1.0), (6, 58, 7, (-7.0, 0.0, 0.0), 0, 1.0)]
    held.later_sample(0.0, 1000, {checkpoint.STAGE: 1, checkpoint.SINCE: 1000}, None, (3.0, 0.0, 0.0), None)
    held.shield(0.0, 1000, (3.0, 0.0, 0.0), None)
    assert held.s["retreat_path"] == [(0.0, 0.0, 0.0)], held.s
    assert checkpoint.way_back([(-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)], (1.0, 0.0, 0.0), [(-4.0, 0.0, 0.0)], 9.0) == [], "toward the enemy"
    # (up and down a hall and back again: the way is the hall's length, not the trail's)
    hall = [(-0.5 * n, 0.0, 0.0) for n in range(17)]
    loops = checkpoint.way_back(hall[::-1] + hall + hall[::-1], (0.0, 0.0, 0.0), [(5.0, 0.0, 0.0)], 9.0)
    assert loops[-1] == (-8.0, 0.0, 0.0) and len(loops) <= 9, loops
    return "behind the corner at %.1f, made after %d ticks" % (min(unit.at), unit.made - unit.since)
