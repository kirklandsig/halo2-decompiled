"""Test how the player reacts when the game time falls.

A fall means that the level went back to a checkpoint, called a set back here, that another level began, or
that a level's opening scene ended. Start with level_set_back for the first and level_next for the others.
level_pace_learned and level_rest_grows call the level answer by hand. They check the walking speed learned
again and the rest after a set back."""

from winplay.player import common, level, steering
from winplay.tests.support import check
from winplay.tests.worlds import DEFAULT_BOXES, level_report_text
from winplay.tests.level_worlds import BackWorld, answer_of, play, still_answer


class NextWorld(BackWorld):
    """BackWorld whose fall of the game time is another level's start: the count of trigger volumes is COUNTS[0] before it
    and COUNTS[1] from EARLY seconds before the fall, and the script then waits on the volumes of THEN. With SCENE, the new
    level opens with a scene of that many seconds, at whose end the time falls once more; its first picture, for a second, is
    the player's own view, as in the game."""

    def __init__(self, start, boxes, waits, then, counts, early=0.0, scene=None, **world):
        BackWorld.__init__(self, start, boxes, waits, **world)
        self.first = list(then)  # BackWorld copies these waits on each drop in game time.
        self.counts, self.early, self.scene = counts, early, scene

    def read(self):
        at = self.back_at
        BackWorld.read(self)
        if at is not None and not self.backs:
            self.count = self.counts[self.t >= at - self.early]
        elif at is not None and self.back_at is None:
            self.count = self.counts[1]
            if self.scene is not None and self.backs == 1:
                self.back_at = self.scene_end = at + self.scene

    def values(self):
        v = BackWorld.values(self)
        scene_began = self.scene_end - (self.scene or 0.0)
        if scene_began <= self.t < scene_began + 1.0:
            v[0] = list(self.eye)
        return v


@check
def level_next():
    """Check how --answer-level distinguishes a new level from a return to a checkpoint when game time falls.
    A new trigger volume count needs two readings unless the clock is over REVERT_BACK ticks below its high.
    With the same count and a wait already passed, the player treats the drop as a return to a checkpoint.

    A new level clears the previous level's history. The run no longer counts as resumed from a save,
    and the player can revisit structures it left. Check that the player answers the new waits and that
    the report records the level change without a checkpoint return or a death.

    A second drop of more than 50 ticks from the clock's high to 150 ticks or less marks the end of the
    opening scene if no wait has passed and the estimated walking speed has never reached 0.05 per read
    in the new level.
    Also check a player that starts during the scene or early enough to read the previous level's clock."""
    told = []
    for counts, early, scene, begins in (((52, 132), 0.0, None, 0.0), ((52, 132), 2.5, None, 0.0), ((52, 132), 0.0, 6.0, 0.0),
                                         ((52, 132), 0.0, 6.0, 72.0), ((52, 132), 2.5, 6.0, 69.0), ((52, 52), 0.0, None, 0.0)):
        w = NextWorld([0.0, 0.0, 1.6], DEFAULT_BOXES, (9, 9), (12,), counts, early, scene, scene_end=20.0, back_at=70.0)
        lv = answer_of(w)
        lv.resumed, lv.structures_left, lv.volume_scripts = not begins, {0: -1, 2: 5}, {41: -1}
        play(w, lv, 300.0, begins=begins, over=lambda: w.passed and w.passed[-1][0] == 12)
        summary = lv.summary()
        assert w.passed and w.passed[-1][0] == 12, (counts, early, w.passed)
        text = level_report_text(summary, lv.rows)
        if counts[0] == counts[1]:
            assert len(summary["set back"]) == 1 and not summary["levels"], summary
            assert lv.resumed and lv.structures_left == {0: -1, 2: 5}, summary
            continue
        assert not summary["set back"] and not lv.deaths, summary["set back"]
        if begins:
            assert w.backs == 2 and not summary["levels"] and "The level was set back at" not in text, (
                w.backs, summary["levels"], text)
            continue
        assert [n["volumes"] for n in summary["levels"]] == [[52, 132]], summary["levels"]
        assert not lv.resumed and not lv.structures_left and 41 not in lv.volume_scripts and lv.back_rest is None
        assert "Another level began at" in text and "The level was set back at" not in text, text
        new_level = summary["levels"][0]
        assert (scene is not None) == ("play began" in new_level) == ("its opening scene over" in text), summary["levels"]
        told.append("%.0f s" % new_level["run second"])
    return "another level told at %s (the count read with the time's fall, before it, and with a scene first), its " \
        "volume answered" % ", ".join(told)


def back_run(back_at, limit=400.0, late=0.0):
    """Play a level for LIMIT seconds that is set back at the second BACK_AT, or never when that is None.
    For LATE seconds after the set back the watched values stay as they were before it.
    Return the world, the level answer and its summary."""
    w = BackWorld([0.0, 0.0, 1.6], DEFAULT_BOXES, (9, 12), back_at=back_at, late=late)
    lv = answer_of(w)
    play(w, lv, limit)
    return w, lv, lv.summary()


@check
def level_set_back():
    """Check --answer-level when the level is set back, a revert to a checkpoint. The game time read with the script
    threads falls by more than 50 ticks and the script waits again for a volume already passed. The answer forgets
    its passed waits and answers them again, and the report says so. A game time that only runs on sets nothing back.
    A unit found in a box by a read from before the set back, and then at the start, was moved by it and not carried,
    and the walk goes on."""
    w, lv, summary = back_run(70.0)
    back, went = summary["set back"], [h["index"] for h in summary["hops"]]
    assert w.backs == 1 and w.passed_waits() == [9, 9, 12], w.passed
    assert len(back) == 1 and back[0]["passed"] == 1, back
    before, after = back[0]["game time"]
    assert after < before - common.REVERT_BACK, back
    assert summary["passed"] == [[40, 9], [40, 12]] and went[:1] == [9] and went[-2:] == [9, 12], (summary["passed"], went)
    text = level_report_text(summary, lv.rows)
    assert "The level was set back at" in text and "its waits read again" in text, text
    assert any("the level was set back; the 1 waits passed" in r["what"] for r in lv.rows), lv.rows
    w2, _, no_reset = back_run(None, 200.0)
    assert not no_reset["set back"] and w2.passed_waits() == [9, 12], w2.passed
    w3, lv3, _ = back_run(41.0, 300.0, late=8.0)
    said = [r["what"] for r in lv3.rows]
    assert w3.backs == 1 and w3.passed_waits() == [9, 12] and not any("carried out" in x for x in said) and any(
        "the set back moved the unit, the walk begins again" in x for x in said), (w3.passed, said[-12:])
    return "set back once at %.0f s with 1 wait passed: volumes 9 and 12 answered again (%s)" % (
        back[0]["run second"], ", ".join("%.0f s" % p[1] for p in w.passed))


@check
def level_pace_learned():
    """Check how the player estimates walking speed and learns it again after a return to a checkpoint.
    With at least three samples the estimate is the second-highest recent speed. One unusually fast walk
    cannot set the pace by itself. The faster walks drop out after RATE_KEPT more walks.
    The player rejects a jump in position across a checkpoint return."""
    lv = still_answer()
    for moved in (0.50, 0.52, 0.48, 0.50, 0.51):
        assert lv.learn_rate(moved, 2)
    near = lambda rate: abs(lv.rate_best - rate) < 0.001
    assert near(0.255) and not lv.learn_rate(5.17, 7) and near(0.255), lv.rate_best
    assert lv.learn_rate(0.9, 2) and near(0.26), lv.rate_best
    assert lv.learn_rate(0.88, 2) and near(0.44), lv.rate_best
    for _ in range(steering.RATE_KEPT):
        assert lv.learn_rate(0.5, 2)
    assert near(0.25), lv.rate_best
    lv.time_high = 4000
    lv.set_back(None, None, 0.0, 500.0, 3200)
    assert lv.rate_best == 0.0 and lv.rate_walks == 0 and len(lv.backs) == 1, (lv.rate_best, lv.backs)
    assert not lv.learn_rate(45.0, 12) and lv.rate_best == 0.0 and lv.learn_rate(0.5, 2) and near(0.25), lv.rate_best


@check
def level_rest_grows():
    """Check that the player rests longer after consecutive returns to game times within LEVEL_BACK_SAME ticks.
    The scheduled rest lasts at most BACK_REST_MOST seconds. A larger difference starts the count over.
    The player remembers structure changes made before the checkpoint and forgets later ones."""
    lv = still_answer()

    def back(second, to):
        """How often in a row, and how long, the unit stands after a set back at SECOND to the game time TO."""
        lv.time_high = 6000
        lv.set_back(None, None, 0.0, second, to)
        return lv.back_rest["of"], lv.back_rest["until"] - lv.back_rest["from"]
    assert back(500.0, 3200) == (1, level.BACK_REST), lv.back_rest
    lv.structures_left, lv.volume_scripts = {0: 1000, 2: 5000}, {41: 900, 44: 4000}
    assert back(600.0, 3205) == (2, 2 * level.BACK_REST), lv.back_rest
    assert lv.structures_left == {0: 1000} and lv.volume_scripts == {41: 900}, (lv.structures_left, lv.volume_scripts)
    for k in range(20):
        rested = back(700.0 + 50.0 * k, 3205)
    assert rested[1] == level.BACK_REST_MOST and back(2000.0, 4500)[0] == 1, (rested, lv.back_rest)
