"""port/winplay/tests/test_view.py: the two answers for the look tests, and what follows a death there."""

import json

from winplay import memory, player_report
from winplay.player import common, device, look_counts, reverts, view, volume
from winplay.tests.support import capture, check
from winplay.tests.stage import Stage
from winplay.tests.worlds import DEVICE_COLS, DeviceWorld


class StillPad:
    """A pad that keeps the steps it is given (for the view answer's rules without a run)."""

    def __init__(self):
        self.ready, self.steps = True, []

    def second(self, now=None):
        return now

    def play(self, now, steps):
        self.steps += steps
        return [step[0] for step in steps]


def still_camera_answer(seen):
    """The view answer polled 20 s over a camera held still 70 degrees down, its point fixed: (answers, rows). SEEN: a push
    has tilted the view before."""
    import math
    a = view.ViewAnswer(0.0, pace=0.2, camera=(1, 0))
    a.view_seen = seen
    r = math.radians(-70.0)
    samples, t = [], 0.0
    while t < 20.0:
        samples.append((t, [[math.cos(r), 0.0, math.sin(r)], [4.0, 2.0, 3.0]]))
        a.poll(StillPad(), t, t, samples)
        t = round(t + 0.1, 1)
    return a.answers, a.rows


@check
def view_answer_rules():
    """The view answer's rule for a view already there: a camera held still and steep (a menu's) is not the
    first look test met until a push has tilted the view; after one it is."""
    answers, rows = still_camera_answer(False)
    assert answers == 0 and len(rows) >= 3 and not any(r["answered"] for r in rows), rows
    answers, rows = still_camera_answer(True)
    assert answers >= 1 and rows[1]["way"] == "already there", rows
    return "%d pushes unanswered before the view tilted; met on the second push after" % len(
        still_camera_answer(False)[1])


class LookWorld(DeviceWorld):
    """DeviceWorld with the second level's four look tests: from TESTS_FROM seconds, test k waits for the pitch at or past 15
    degrees its way (up, down, up, down), GAP reads after the one before passed. Global 17 counts an answer made with the
    look stick let go or held the asked way, global 18 one made with the stick held against the waiting test (a push run on
    into the next test), each setting the other to 0; their slots read with other bits above the count, as the level's do.
    WALL: the move stick does nothing while the player faces within 45 degrees of turn angle 0. SECOND_VIEW: every third read
    of the camera is a view 57 away, turned. SCENE_UNTIL: a scene's camera until then; SKIPPABLE_FROM: an A press from then
    ends the scene."""

    def __init__(self, start, tests_from=10.0, gap=3, wall=False, second_view=False, pitch_at=0.0, scene_until=0.0,
                 skippable_from=None, **world):
        DeviceWorld.__init__(self, start, **world)
        self.pitch = pitch_at
        self.scene_until = scene_until     # until then the camera is a scene's, its point still, tilting on its own
        self.skippable_from = skippable_from    # and from then an A press ends the scene (the tests 2 s later)
        self.a_lines, self.skipped_at = set(), None
        self.tests_from, self.gap, self.wall, self.second_view = tests_from, gap, wall, second_view
        self.test, self.g17, self.g18, self.wait_reads = 0, 0, 0, 0
        self.passes = []

    def play(self, now, steps):
        for step in steps:
            if step[1] == "press" and step[2][0] == "a-button":
                self.a_lines.add(step[0])
        return DeviceWorld.play(self, now, steps)

    def read(self):
        before = list(self.eye)
        DeviceWorld.read(self)
        if self.wall and abs(self.yaw) <= 45.0:
            self.eye = before
        if self.skippable_from is not None and self.skippable_from <= self.t < self.scene_until and \
                any(line in self.made_lines for line in self.a_lines):
            self.skipped_at, self.scene_until, self.tests_from = self.t, self.t, self.t + 2.0
        self.a_lines -= set(self.made_lines)
        if self.t < self.tests_from or self.test >= 4:
            return
        if self.wait_reads > 0:
            self.wait_reads -= 1
            return
        want = (1, -1, 1, -1)[self.test]
        if self.sticks["right"][1] * want <= -0.3:
            self.g17, self.g18, way = 0, self.g18 + 1, "inverted"
        elif self.pitch * want >= 15.0:
            self.g17, self.g18, way = self.g17 + 1, 0, "normal"
        else:
            return
        self.passes.append((self.t, way))
        self.test += 1
        self.wait_reads = self.gap

    def values(self):
        v = DeviceWorld.values(self)
        self.calls = getattr(self, "calls", 0) + 1
        if self.t < self.scene_until:
            p = self.math.radians(-((self.t * 7.0) % 50.0))
            v[0], v[1] = [3.0, 3.0, 3.0], [self.math.cos(p), 0.0, self.math.sin(p)]
        if self.second_view and self.calls % 3 == 0:
            v[0], v[1] = [self.eye[0] + 57.0, self.eye[1] + 3.0, self.eye[2] + 9.0], [0.0, 0.8, -0.6]
        return v + [-0x10000 + self.g17, 0x3f800000 + self.g18 if self.g18 else -0x10000]


def look_world_run(limit=300.0, skip=False, **world):
    """The view answer by the counts against a LookWorld, from its look phase to its first walk of the spiral: (world,
    answer)."""
    w = LookWorld([0.0, 0.0, 1.6], **world)
    a = view.ViewAnswer(0.0, camera=(0, 1), counts=(14, 15))
    a.skip = skip
    a.frame_time = DeviceWorld.FRAME
    a.phase, a.next_at = "look", 0.0
    samples, t, next_read = [], 0.0, 0.0
    while t < limit and a.phase != "walk":
        w.read()
        t = w.t
        if t >= next_read:
            samples.append((t, w.values()))
            next_read = round(t + 0.5, 3)
        a.poll(w, t, t, samples)
    return w, a


@check
def look_by_counts():
    """--look-by counts: the four look tests answered by taps of a few reads, each judged by the level's globals 17 and 18,
    never held on into the next test; the normal path, then walk tries with a turn between two that did not walk; the render
    view's second view dropped; the counts' watches added, and refused with --pad live."""
    notes = []
    for case in ({}, {"pitch": 20.0, "gap": 1}, {"pitch": 1.5}, {"pitch_at": 40.0}, {"tests_from": 60.0},
                 {"second_view": True}, {"wall": True}, {"pitch": -4.0}, {"scene_until": 40.0, "tests_from": 42.0},
                 {"skip": True, "scene_until": 250.0, "tests_from": 252.0, "skippable_from": 20.0}):
        w, a = look_world_run(**case)
        s = a.summary()
        # (an inverted look's stick: each answer fits the inverted look, and the level sets it so)
        way = "inverted" if case.get("pitch", 4.0) < 0 else "normal"
        assert [p[1] for p in w.passes] == [way] * 4, (case, w.passes, a.rows[-6:])
        assert s["branch"] == way and s["look answers"] == 4 and a.phase == "walk", (case, s)
        assert [p["way"] for p in s["passes"]] == [way] * 4 and \
            [p["asked"] for p in s["passes"]] == ["up", "down", "up", "down"], (case, s["passes"])
        assert s["walks from run second"] is not None and w.passes[-1][0] <= s["walks from run second"] + 1.0, case
        taps = [r for r in a.rows if r["phase"] == "look" and r.get("stick") is not None]
        assert taps and max(int(r["what"].split(", ")[1].split()[0]) for r in taps) <= look_counts.LOOK_TAP_MOST, case
        if case.get("pitch_at"):
            assert w.passes[0][0] <= 10.5, w.passes      # met as it began: no tap needed
        if case.get("tests_from") and not case.get("scene_until"):
            held = [r for r in a.rows if "held for the count" in (r.get("what") or "")]
            assert held and held[0]["run second"] < 60.0, a.rows[:6]
        if case.get("second_view"):
            assert s["second-view reads dropped"] >= 10, s["second-view reads dropped"]
        if case.get("wall"):
            turns = [r for r in a.rows if r["phase"] == "turn"]
            tries = [r for r in a.rows if r["phase"] == "try"]
            assert turns and tries[0]["answered"] is False and tries[-1]["answered"] is True, a.rows[-6:]
        if case.get("pitch", 4.0) < 0:
            assert a.inverted, "the stick's way not learnt"
        if case.get("scene_until"):
            # a scene's camera tilting on its own as the taps come does not turn the stick's way over
            assert not a.inverted and not any("the stick's way" in (r.get("way") or "") for r in a.rows), a.rows[:8]
        if case.get("skip"):
            # --skip-scenes: an A press ends a long scene soon after it can,
            # and the presses stop once a tap moves the view
            assert w.skipped_at is not None and w.skipped_at <= 26.0 and w.passes[0][0] < 60.0, (w.skipped_at, w.passes)
            assert s["skip presses"] >= 4 and a.control_seen and \
                not [line for line in w.made_lines if line in w.a_lines], s["skip presses"]
            assert s["skip presses"] <= 2 + int(w.passes[0][0] / look_counts.SKIP_EVERY), s["skip presses"]
        notes.append("%s: %d taps" % (",".join("%s=%s" % kv for kv in sorted(case.items())) or "plain", len(taps)))
    # the slots' other bits: the count is the low 16 bits, signed
    assert memory.short16(-0x10000 + 2) == 2 and memory.short16(0x40400003) == 3 and memory.short16(0xffff) == -1 and \
        memory.short16(None) is None
    # a count set back and counted again is one pass
    a = view.ViewAnswer(0.0, camera=(0, 1), counts=(0, 1))
    for g17, g18 in ((0, 0), (1, 0), (2, 0), (0, 1), (1, 0)):
        a.note_counts([(1.0, [g17, g18])])
    assert [p["way"] for p in a.passes] == ["normal", "normal", "inverted", "normal"], a.passes
    # the keeper: a cut to a new place is kept once four reads agree on it
    k = view.ViewKeeper((0, 1))
    seq = [[1.0, 1.0, 1.0]] * 3 + [[58.0, 1.0, 1.0], [1.1, 1.0, 1.0]] + [[200.0, 1.0, 1.0]] * 5
    k.update([(i, [p, [0.0, 1.0, 0.0]]) for i, p in enumerate(seq)])
    assert k.kept == [True] * 3 + [False, True] + [True] * 5 and k.dropped == 1, k.kept
    # the watches added with --pad follow; refused with --pad live
    with Stage() as stage:
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view"),
                                   stage.env())
        assert status == 0 and "the look tests by the level's counts" in out, out + err
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert all(spec in settings["watch"] for spec in look_counts.LOOK_COUNTS) and settings["look_by"] == "counts", \
            settings
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "live", "--answer-view",
                                              "--look-by", "counts"), stage.env())
        assert status != 0 and "--look-by counts needs --pad follow" in err, err
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--look-by", "camera", "--skip-scenes"), stage.env())
        assert status != 0 and "--skip-scenes needs --look-by counts" in err, err
        # --device-near: how near the flag the spiral hands over, kept in
        # the settings; a distance under 0.5 refused
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device", "--device-near", "6"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_device"]["near"] == 6.0, settings["answer_device"]
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device", "--device-near", "0.1"), stage.env())
        assert status != 0 and "--device-near is a distance" in err, err
        # (6 is the default: the device answer takes over as the walk begins)
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-device"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_device"]["near"] == 6.0 == device.DEVICE_NEAR, settings["answer_device"]
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--look-by", "camera"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and not any(spec in settings["watch"] for spec in look_counts.LOOK_COUNTS), settings
    return "; ".join(notes)


class RevertWorld(LookWorld):
    """LookWorld with the game time (6 ticks a read) and the level's trigger volume count (7) read after the counts. At
    LEVEL_START the game time goes back to 0 (a level's start, before any test). At REVERT_AT the level is set back (a
    death): the game time to 7, held there HOLD reads (a load), the player back at the start, the four look tests again from
    5 s later; with OTHER the count becomes 52 then (another level, not a revert)."""

    def __init__(self, start, revert_at=None, level_start=None, hold=0, other=False, **world):
        LookWorld.__init__(self, start, **world)
        self.start_eye = list(start)
        self.revert_at, self.level_start, self.hold, self.other = revert_at, level_start, hold, other
        self.ticks, self.count, self.held_reads, self.reverted_at = 500, 7, 0, None

    def read(self):
        LookWorld.read(self)
        if self.level_start is not None and self.t >= self.level_start:
            self.level_start, self.ticks = None, 0
        if self.revert_at is not None and self.t >= self.revert_at:
            self.revert_at, self.reverted_at, self.ticks, self.held_reads = None, self.t, 7, self.hold
            self.eye, self.pitch, self.yaw = list(self.start_eye), 0.0, 0.0
            if self.other:
                self.count = 52
            else:
                self.test, self.g17, self.g18, self.wait_reads = 0, 0, 0, 0
                self.tests_from = self.t + 5.0
            return
        if self.held_reads:
            self.held_reads -= 1
        else:
            self.ticks += 6

    def values(self):
        return LookWorld.values(self) + [self.ticks, self.count]


def revert_world_run(limit=200.0, **world):
    """The view answer by the counts with --answer-revert against a RevertWorld, from its look phase, to LIMIT: (world,
    answer)."""
    w = RevertWorld([0.0, 0.0, 1.6], **world)
    a = view.ViewAnswer(0.0, camera=(0, 1), counts=(14, 15))
    a.revert_cols = (16, 17)
    a.frame_time = DeviceWorld.FRAME
    a.phase, a.next_at = "look", 0.0
    samples, t, next_read = [], 0.0, 0.0
    while t < limit:
        w.read()
        t = w.t
        if t >= next_read:
            samples.append((t, w.values()))
            next_read = round(t + 0.5, 3)
        a.poll(w, t, t, samples)
    return w, a


@check
def revert_answer():
    """--answer-revert: a revert in the level of the look tests (the game time back, the volume count the same, after a test
    passed) lets the sticks go and answers the four tests again, then walks again; judged only once the game time runs on (a
    load's hold); a step back before any test (a level's start) or with another count (another level) is none; the device and
    volume answers begin again, rows kept; the watches added, and the refusals."""
    w, a = revert_world_run(revert_at=120.0, level_start=4.0)
    s = a.summary()
    assert [p[1] for p in w.passes] == ["normal"] * 8, w.passes
    assert all(p[0] > 120.0 for p in w.passes[4:]), w.passes
    assert len(s["reverts"]) == 1 and 7 <= s["reverts"][0]["game time to"] <= 13 and \
        s["reverts"][0]["phase"] in ("try", "walk") and s["reverts"][0]["look answers"] == 4, s["reverts"]
    assert s["look answers"] == 4 and a.phase == "walk" and a.walked_at > 120.0, (s["look answers"], a.phase)
    rows = [r for r in a.rows if r["phase"] == "revert"]
    assert len(rows) == 1 and "tick" in rows[0]["what"], rows
    text = "\n".join(player_report.answer_text(s))
    assert "--answer-revert: a revert at 120 s (the game time from tick" in text, text[:600]
    # a load's hold: judged once the game time runs on again
    w, a = revert_world_run(revert_at=120.0, hold=20)
    assert len(a.reverts) == 1 and a.reverts[0]["judged at"] >= 120.0 + 20 * DeviceWorld.FRAME - 0.6, a.reverts
    assert len(w.passes) == 8, w.passes
    # another level: no revert, and none looked for after
    w, a = revert_world_run(revert_at=120.0, other=True)
    assert not a.reverts and a.revert_off and "another level" in a.revert_off and a.phase == "walk", \
        (a.reverts, a.revert_off, a.phase)
    assert "no more looked for" in "\n".join(player_report.answer_text(a.summary()))
    # no revert: the answers as without the setting
    w, a = revert_world_run(limit=100.0)
    assert not a.reverts and a.phase == "walk" and len(w.passes) == 4, (a.reverts, a.phase)
    assert "no revert in the tests' level" in "\n".join(player_report.answer_text(a.summary()))
    # the device and volume answers begin again, as made, rows kept
    d = device.DeviceAnswer(dict(DEVICE_COLS), 79, 6, 6.0)
    d.watcher, d.keeper = "the watcher", "the keeper"
    d.state, d.presses, d.rows = "done", 5, [{"run second": 1.0, "what": "a press"}]
    d.restart(50.0)
    assert d.state == "waiting" and d.presses == 0 and d.near_flag == 6.0 and d.restarts == 1, vars(d)
    assert d.watcher == "the watcher" and d.keeper == "the keeper" and len(d.rows) == 2 and \
        "begun again" in d.rows[-1]["what"], d.rows
    v = volume.VolumeAnswer({"point": 0}, 3, -1, 120.0, {"x": 1})
    v.state, v.visited, v.rows = "carried", [3, 4], []
    v.restart(60.0)
    assert v.state == "waiting" and v.visited == [3] and v.index == 3 and v.wait_most == 120.0 and \
        v.volumes_watched == {"x": 1} and len(v.rows) == 1, vars(v)
    # the watches with --answer-revert; refused without the view answer or with the camera's look
    with Stage() as stage:
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-revert"), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and all(spec in settings["watch"] for spec in reverts.REVERT_SPECS) and \
            settings["answer_revert"] == {"back": common.REVERT_BACK, "most": reverts.REVERT_MOST}, settings
        assert "after a revert in the tests' level, the look tests again" in out, out
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--answer-revert"), stage.env())
        assert status != 0 and "--answer-revert needs --answer-view" in err, err
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--look-by", "camera", "--answer-revert"), stage.env())
        assert status != 0 and "--answer-revert needs --look-by counts" in err, err
    return "1 revert answered (8 passes), a load's hold, another level, none; restarts; the watches"
