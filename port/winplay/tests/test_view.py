"""Test how the player answers the four look tests and repeats them after a return to a checkpoint.

Start with look_by_counts for normal and inverted controls. revert_answer checks how game time and
the trigger volume count distinguish a checkpoint return from a level start or a change of level."""

import json
import math

from winplay import memory, player_report
from winplay.player import common, device, look_tests, reverts, view, volume
from winplay.tests.support import capture, check
from winplay.tests.stage import Stage
from winplay.tests.worlds import DEVICE_COLS, DeviceWorld, VolumeWorld, poll_world, stick_response


# LookWorld appends two counts to DeviceWorld.values(). RevertWorld adds time and volume count.
LOOK_COLS = (len(DEVICE_COLS), len(DEVICE_COLS) + 1)
REVERT_COLS = (LOOK_COLS[-1] + 1, LOOK_COLS[-1] + 2)


class LookWorld(DeviceWorld):
    """Simulate the second level's four look tests in DeviceWorld. They start at TESTS_FROM seconds with GAP
    reads between tests. The player must look up, down, up and down.

    If the look stick points at least 0.3 in the opposite direction, global 18 counts a pass at any pitch.
    Otherwise global 17 counts a pass when the pitch reaches 15 degrees in the requested direction.
    Each counter resets the other to zero. As in the level, the slots contain other bits above the counts.
    WALL: the move stick does nothing while the player faces within 45 degrees of turn angle 0. SECOND_VIEW: every third read
    of the camera is a turned view offset by 57 along x, 3 along y and 9 along z. Before SCENE_UNTIL the other reads
    show a scene's camera."""

    def __init__(self, start, tests_from=10.0, gap=3, wall=False, second_view=False, pitch_at=0.0, scene_until=0.0,
                 **world):
        DeviceWorld.__init__(self, start, **world)
        self.pitch = pitch_at
        self.scene_until = scene_until     # the scene camera tilts on its own without moving
        self.tests_from, self.gap, self.wall, self.second_view = tests_from, gap, wall, second_view
        self.test, self.g17, self.g18, self.wait_reads = 0, 0, 0, 0
        self.camera_reads = 0
        self.passes = []

    def read(self):
        before = list(self.eye)
        DeviceWorld.read(self)
        if self.wall and abs(self.yaw) <= 45.0:
            self.eye = before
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
        self.camera_reads += 1
        if self.t < self.scene_until:
            p = math.radians(-((self.t * 7.0) % 50.0))
            v[0], v[1] = [3.0, 3.0, 3.0], [math.cos(p), 0.0, math.sin(p)]
        if self.second_view and self.camera_reads % 3 == 0:
            v[0], v[1] = [self.eye[0] + 57.0, self.eye[1] + 3.0, self.eye[2] + 9.0], [0.0, 0.8, -0.6]
        return v + [-0x10000 + self.g17, 0x3f800000 + self.g18 if self.g18 else -0x10000]


def run_view(w, limit, *, revert_cols=None, until=lambda answer: False):
    """Poll the view answer every frame, from its look phase until UNTIL(answer) is true or the world reaches LIMIT seconds.
    REVERT_COLS says where the game time and the volume count are in a read. With None no set back is looked for.
    Return the world and the answer."""
    a = view.ViewAnswer(0.0, camera=(0, 1), counts=LOOK_COLS)
    a.revert_cols = revert_cols
    a.frame_time = DeviceWorld.FRAME
    a.phase, a.next_at = "look", 0.0
    poll_world(w, a, [], next_read=0.0, end=limit, stop=lambda: until(a))
    return w, a


def look_world_run(limit=300.0, **world):
    """Play a LookWorld with the view answer, from its look phase to its first walk of the spiral.
    Return the world and the answer."""
    w = LookWorld([0.0, 0.0, 1.6], **world)
    return run_view(w, limit, until=lambda answer: answer.phase == "walk")


@check
def look_by_counts():
    """--answer-view: the four look tests judged by globals 17 and 18. A test can pass at once. When needed,
    taps last a few reads and end before the next test. The normal and inverted paths, then a turn after a failed walk try.
    The render view's second view dropped."""
    notes = []
    for case in ({}, {"pitch": 20.0, "gap": 1}, {"pitch": 1.5}, {"pitch_at": 40.0}, {"tests_from": 60.0},
                 {"second_view": True}, {"wall": True}, {"pitch": -4.0}, {"scene_until": 40.0, "tests_from": 42.0}):
        w, a = look_world_run(**case)
        s = a.summary()
        # with the stick inverted the four passes count toward the inverted branch
        way = "inverted" if case.get("pitch", 4.0) < 0 else "normal"
        assert [p[1] for p in w.passes] == [way] * 4, (case, w.passes, a.rows[-6:])
        assert s["branch"] == way and s["look answers"] == 4 and a.phase == "walk", (case, s)
        assert [p["way"] for p in s["passes"]] == [way] * 4 and \
            [p["asked"] for p in s["passes"]] == ["up", "down", "up", "down"], (case, s["passes"])
        assert s["walks from run second"] is not None and w.passes[-1][0] <= s["walks from run second"] + 1.0, case
        taps = [r for r in a.rows if r["phase"] == "look" and r.get("stick") is not None]
        assert taps and max(int(r["what"].split(", ")[1].split()[0]) for r in taps) <= look_tests.LOOK_TAP_MOST, case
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
            assert a.inverted, "the stick's way not learned"
        if case.get("scene_until"):
            # a scene's camera tilting on its own as the taps come does not turn the stick's way over
            assert not a.inverted and not any("the stick's way" in (r.get("way") or "") for r in a.rows), a.rows[:8]
        notes.append("%s: %d taps" % (",".join("%s=%s" % kv for kv in sorted(case.items())) or "plain", len(taps)))
    return "; ".join(notes)


@check
def tap_retry():
    """A failed test or an unmoving view slows the next tap. A clean tap that passes the normal way restores the usual gap."""
    a = view.ViewAnswer(0.0)
    still = view.ViewRead(0, [1, 0, 0], [1, 0, 0])
    up = still._replace(direction=[1, 0, 1])
    tap = dict(answers=0, want=1, reads=2, before=still, stick=1, quiet=True)
    gap = look_tests.LOOK_TAP_GAP
    assert a.judge_look(tap, up, {}) > gap
    a.answers, a.passes = 1, [{"way": "normal"}]
    assert a.judge_look(tap, up, {}) == gap
    assert a.judge_look(tap, still, {}) > gap
    assert a.judge_look(tap, up, {}) == gap


@check
def look_rate_bounds():
    """Learn pitch and yaw from a single read, respecting the two different upper limits and the pitch cutoff."""
    a = view.ViewAnswer(0.0)
    still = view.ViewRead(0, [1, 0, 0], [1, 0, 0])
    tap = dict(reads=1, before=still, stick=-1, quiet=True)
    a.learn_look(tap, still._replace(direction=[0, 0, 1]), {})
    assert a.look_rate == look_tests.LOOK_RATE
    a.learn_look(tap, still._replace(direction=[1, 0, 4]), {})
    assert a.look_rate == look_tests.LOOK_RATE_MAX == 40.0
    a.judge_turn(tap, still._replace(direction=[-1, 0, 0]), {})
    assert a.turn_rate == look_tests.TURN_RATE_MAX == 60.0


def check_control_collision():
    """Allow a step to the control's boundary but block the next step inside, regardless of eye height."""
    world = DeviceWorld([-0.5, 0.0, 1.6], walk=0.1)
    world.center = [0.0, 0.0, 1.0]
    world.sticks["left"] = (0.0, 1.0)
    for step in (1, 2):
        world.read()
        assert world.eye == [-0.4, 0.0, 1.6], (step, world.eye)


def check_stick_steps():
    """Apply both sticks on the first read, then release them together two reads later."""
    world = VolumeWorld([0.0, 0.0, 1.6], turn=90.0, box_turn=0.0, walk=1.0)
    world.play(0.0, [(1, "stick", ["right", "1", "0"]), (2, "stick", ["left", "0", "1"]),
                     (3, "stick", ["right", "0", "0"], "", "+2r"), (4, "stick", ["left", "0", "0"])])
    for position in ((0, 1), (-1, 1), (-1, 1)):
        world.read()
        assert math.dist(world.eye[:2], position) < 1e-9, world.eye
        assert world.vforward == [1.0, 0.0, 0.0], world.vforward


@check
def look_reads():
    """What the look tests are judged by: a script global's slot has other bits above the count, which is its low 16, signed;
    a count set back and counted again is one pass; and a cut of the view to a new place is kept once four reads agree.
    First check the simulated control's body, the sticks' timing and dead zone, and the second camera's readings."""
    check_control_collision()
    check_stick_steps()
    assert [stick_response(v) for v in (-0.3, -0.29, 0.0, 0.29, 0.3)] == [-0.3, 0.0, 0.0, 0.0, 0.3]
    world = LookWorld([0.0, 0.0, 1.6], second_view=True)
    assert [world.values()[0][0] for _ in range(6)] == [0.0, 0.0, 57.0] * 2
    for slot, count in ((-0x10000 + 2, 2), (0x40400003, 3), (0xffff, -1), (None, None)):
        assert memory.short16(slot) == count, (slot, memory.short16(slot))
    a = view.ViewAnswer(0.0, camera=(0, 1), counts=(0, 1))
    for g17, g18 in ((0, 0), (1, 0), (2, 0), (0, 1), (1, 0)):
        a.note_counts([(1.0, [g17, g18])])
    assert [p["way"] for p in a.passes] == ["normal", "normal", "inverted", "normal"], a.passes
    keeper = view.ViewKeeper((0, 1))
    points = [[1.0, 1.0, 1.0]] * 3 + [[58.0, 1.0, 1.0], [1.1, 1.0, 1.0]] + [[200.0, 1.0, 1.0]] * 5
    keeper.update([(i, [p, [0.0, 1.0, 0.0]]) for i, p in enumerate(points)])
    assert keeper.kept == [True] * 3 + [False, True] + [True] * 5 and keeper.dropped == 1, keeper.kept


def read_settings(out):
    """Read the JSON settings line from a dry run."""
    return json.loads(out.split("settings: ", 1)[1].splitlines()[0])


@check
def look_options():
    """The counts' watches come with --answer-view, which needs --pad follow."""
    with Stage() as stage:
        def dry(*, pad="follow"):
            return capture(stage.argv("--dry-run", "--no-data", "--pad", pad, "--answer-view"), stage.env())

        status, out, err = dry()
        assert status == 0, err
        got = read_settings(out)
        assert all(spec in got["watch"] for spec in look_tests.LOOK_COUNTS), got
        status, _, err = dry(pad="script")
        assert status != 0 and "--answer-view needs --pad follow" in err, err


class RevertWorld(LookWorld):
    """Simulates a level start, a return to a checkpoint or a change of level. After the look counts, values()
    returns game time (normally 6 ticks per read) and the trigger volume count (initially 7). The clock
    starts at 500 ticks. At level_start it reads 6, before any look test in this check.

    At revert_at the player returns to the start. The clock resets to 7 ticks and stays there for hold more
    reads to simulate loading. The four look tests restart 5 seconds after revert_at. With other set, the
    volume count changes to 52 instead, indicating a different level."""

    def __init__(self, start, revert_at=None, level_start=None, hold=0, other=False, **world):
        LookWorld.__init__(self, start, **world)
        self.start_eye = list(start)
        self.revert_at, self.level_start, self.hold, self.other = revert_at, level_start, hold, other
        self.ticks, self.count, self.held_reads = 500, 7, 0

    def read(self):
        LookWorld.read(self)
        if self.level_start is not None and self.t >= self.level_start:
            self.level_start, self.ticks = None, 0
        if self.revert_at is not None and self.t >= self.revert_at:
            self.revert_at, self.ticks, self.held_reads = None, 7, self.hold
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
    """Play a RevertWorld with the view answer and --answer-revert, from the look phase until LIMIT seconds.
    Return the world and the answer."""
    w = RevertWorld([0.0, 0.0, 1.6], **world)
    return run_view(w, limit, revert_cols=REVERT_COLS)


def check_answer_restarts():
    """Check that the device and volume answers keep their settings and rows when they restart."""
    d = device.DeviceAnswer(dict(DEVICE_COLS), obj=device.DEVICE_OBJECT, group=device.DEVICE_GROUP,
                            near_flag=device.DEVICE_NEAR)
    d.watcher, d.keeper = "the watcher", "the keeper"
    d.state, d.presses, d.rows = "done", 5, [{"run second": 1.0, "what": "a press"}]
    d.restart(50.0)
    assert d.state == "waiting" and d.presses == 0 and d.near_flag == 6.0 and d.restarts == 1, vars(d)
    assert d.watcher == "the watcher" and d.keeper == "the keeper" and len(d.rows) == 2 and \
        "begun again" in d.rows[-1]["what"], d.rows
    v = volume.VolumeAnswer({"point": 0}, index=3, global_index=-1, wait_most=120.0, others={"x": 1})
    v.state, v.sought, v.rows = "carried", [3, 4], []
    v.restart(60.0)
    assert v.state == "waiting" and v.sought == [3] and v.index == 3 and v.wait_most == 120.0 and \
        v.volumes_watched == {"x": 1} and len(v.rows) == 1, vars(v)


def check_revert_options():
    """Check the watches added by --answer-revert and its requirement for --answer-view."""
    with Stage() as stage:
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                              "--answer-revert"), stage.env())
        settings = read_settings(out)
        assert status == 0 and all(spec in settings["watch"] for spec in reverts.REVERT_SPECS) and \
            settings["answer_revert"] == {"back": common.REVERT_BACK, "most": reverts.REVERT_MOST}, settings
        assert "after a revert in the tests' level, the look tests again" in out, out
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--answer-revert"), stage.env())
        assert status != 0 and "--answer-revert needs --answer-view" in err, err


@check
def revert_answer():
    """Check how --answer-revert detects a return to a checkpoint and restarts the look tests.
    After a test passes, a drop of at least REVERT_BACK ticks may signal a return.
    The player waits for the clock to advance again after loading. If it reaches its previous high,
    the player ignores the drop. Otherwise the same volume count signals a return and a different
    count marks another level. A drop before any test passes marks the level start in this test.
    On a return, the player releases the sticks, answers all four tests again and resumes walking.
    The device and volume answers restart and keep their rows. Also check the added watches and
    the command-line combinations the program rejects."""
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
    check_answer_restarts()
    check_revert_options()
    return "1 revert answered (8 passes), a load's hold, another level, none; restarts; the watches"
