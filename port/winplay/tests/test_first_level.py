"""port/winplay/tests/test_first_level.py checks how the automated player uses the tutorial control and
enters trigger volumes in the first two levels. Start with device_answer_world for the control and
volume_world_run for the walk back, the lift and the choice of the next volume.

An "answer" is the part of the player that does one thing the level asks for. The view answer runs the others.
The device answer uses the control. The volume answer walks into a trigger volume."""

import math

from winplay import geometry, memory, player_report
from winplay.player import device, view, volume
from winplay.player.common import VOLUME_NONE
from winplay.tests.support import capture, check
from winplay.tests.stage import Stage
from winplay.tests.worlds import DEVICE_COLS, DeviceWorld, VOLUME_COLS, VolumeWorld, poll_world, volume_box


@check
def answer_columns():
    """Only a successful look test names how the player answered."""
    assert [player_report.answered(v) for v in (None, False, True)] == ["-", "no", "yes"]
    assert [player_report.answered(v, "up") for v in (None, False, True)] == ["-", "no", "yes (up)"]
    assert player_report.answered(True, "") == "yes"


@check
def tutorial_report_tables():
    """Check column order and the device report when group readings are absent or zero."""
    walk = player_report.walk_table([{"run second": 0, "what": "walk", "inside": False}], "volume.tsv")
    assert walk[0] == "| Run second | What | Turned | Moved | To the way point | To the center | Way point | Inside |"
    assert walk[2] == "| 0 | walk | - | - | - | - | - | False |"

    control = device.DeviceAnswer({})
    control.problem = "no read"
    summary = dict(control.summary(), rows=[{"run second": 0, "what": "turn", "up-down change": 2}])
    lines = player_report.device_text(summary)
    assert "the group not set (the state at the end: %s)" % control.state in lines[1]
    assert lines[1].endswith("the group read - first and - at the highest; no read")
    assert lines[-3] == ("| Run second | What | Answered | Turned | Up-down | Moved | To the stand point | "
                         "To the control | To the flag | View on forward | Group | Power group |")
    assert lines[-1] == "| 0 | turn | - | - | 2 | - | - | - | - | - | - | - |"
    summary.update({"group set at run second": 0, "group first read": 0, "problem": None})
    line = player_report.device_text(summary)[1]
    assert "the group set at run second 0" in line and line.endswith("the group read 0.00 first and - at the highest")


class DeviceWatcher:
    """The run's watcher as the device answer reads a group through it: the world's power group's value and flags."""

    def __init__(self, world, gone_at=None):
        self.world, self.mem, self.asked = world, True, []
        self.gone_at = gone_at      # from this second every read fails, as at a run's end

    def value(self, spec):
        self.asked.append(spec[0])
        if self.gone_at is not None and self.world.t >= self.gone_at:
            return None
        return self.world.power_group if spec[3] == "f32" else 0


def device_answer_world(limit=400.0, inverted=False, gone_at=None, **world):
    """The view answer in its walk, with the device answer, polled against a DeviceWorld that starts the player 1.75
    horizontally from the flag: (world, answer)."""
    w = DeviceWorld([8.0, 4.0, 1.6], **world)
    # Measure from the flag toward the original starting point.
    dx, dy = 8.0 - w.flag[0], 4.0 - w.flag[1]
    n = math.hypot(dx, dy)
    w.eye = [w.flag[0] + 1.75 * dx / n, w.flag[1] + 1.75 * dy / n, 1.6]
    d = device.DeviceAnswer(dict(DEVICE_COLS))
    d.watcher = DeviceWatcher(w, gone_at)
    a = view.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.phase, a.inverted, a.next_at = "walk", inverted, 1e9
    a.frame_time = DeviceWorld.FRAME
    poll_world(w, a, [], next_read=0.0, end=limit, stop=lambda: d.state == "done")
    return w, a


def answer_lines(answer):
    """The report for a run's answer as one string."""
    return "\n".join(player_report.answer_text(dict(answer.summary(), **{"walks from run second": 1.0})))


def timed_steps_made(world, answer, prefix):
    """Return true if the answer noted at least one step with this prefix and the pad made every such step."""
    lines = [line for line, note in answer.notes.items() if note.startswith(prefix)]
    return bool(lines) and all(line in world.made_lines for line in lines)


@check
def device_answer():
    """The device answer (--answer-device) against a stand-in level: the spiral stops near the flag, the player walks to the
    control's front, turns the view onto it and presses the action button until the group reads 1.0; the stick's turn way and
    the reads' sizes are learned (a reversed turn stick, inverted look, slower walk). The pushes are timed
    in reads ("+Nr"), each with a note."""
    # The first frame must supply a sample even when the run lasts less than half a second.
    first, answer = device_answer_world(limit=DeviceWorld.FRAME)
    assert first.reads == 1 and answer.phase == "device", (first.reads, answer.phase)
    notes = []
    for name, kw in (("normal", {}), ("the turn stick the other way", {"turn": 6.0}),
                     ("the look inverted", {"pitch": -4.0, "inverted": True}),
                     ("a slow walk, the view turned away", {"walk": 0.02, "yaw": 150.0}),
                     ("the flag 128 degrees off the front", {"flag_side": 128.0}),
                     ("no forward read, the flag in front", {"forward": False})):
        w, a = device_answer_world(**kw)
        d = a.device
        assert d.state == "done" and w.group == 1.0 and w.uses >= 1, (name, d.state, d.rows[-6:])
        assert a.phase == "device" and d.set_at is not None and d.presses >= 1, (name, d.summary())
        assert math.hypot(w.eye[0] - w.center[0], w.eye[1] - w.center[1]) < 1.3, name
        assert any(r["what"].startswith("forward") for r in d.rows) and all(r["phase"] == "device" for r in d.rows), name
        assert timed_steps_made(w, a, "the device:"), (name, "a step not made")
        notes.append("%s: set at %.0f s, %d pushes" % (name, d.set_at, len(d.rows)))
        s = d.summary()
        assert s["group first read"] == 0.0 and s["group highest"] == 1.0, s
        assert s["group indices"] == (DeviceWorld.POWER_GROUP_INDEX, device.DEVICE_GROUP), s
        assert s["power group value"] == 1.0 and s["usable from run second"] is not None, s
        assert d.watcher.asked[:2] == ["g_device_groups->0x44->0x718:f32", "g_device_groups->0x44->0x716:u16"], d.watcher.asked[:2]
        text = answer_lines(a)
        assert "the group set at run second" in text and "| Run second | What | Answered | Turned |" in text, text
        assert "The device answer (--answer-device, object 79, group 6)" in text, text
    return "; ".join(notes)


@check
def device_not_usable():
    """A control whose power group is not 1.0 cannot be used: the player waits in front of it, facing it, with no press,
    then tries the next stand point, nearer; the report says so. One switched on only for a player that is nearer than the
    first stand point is pressed once at the next, one switched on later as soon as it is. Reads that fail at the run's end
    leave the last value in place."""
    w, a = device_answer_world(limit=200.0, power_group=0.0)
    d, said = a.device, [r["what"] for r in a.device.rows]
    assert d.state in ("face", "go") and w.group == 0.0 and d.presses == 0 and d.usable_at is None and \
        d.stand_number >= 1, d.summary()
    assert any(x.startswith("waiting: the control's power group reads 0") for x in said) and \
        any(x.startswith("not usable after 6") for x in said) and d.summary()["seconds waited"] > 100, (said, d.summary())
    text = "\n".join(player_report.answer_text(a.summary()))
    assert "never usable by the reads" in text and "value 0.0" in text, text
    w, a = device_answer_world(limit=400.0, power_group=0.0, switch_within=0.65)
    d = a.device
    assert d.state == "done" and w.group == 1.0 and d.stand_number >= 1 and d.presses == 1 and d.usable_at > 60.0 and \
        any(r["what"].startswith("not usable after") for r in d.rows), d.summary()
    w, a = device_answer_world(limit=300.0, power_group=0.0, switched_at=120.0)
    d = a.device
    assert d.state == "done" and w.group == 1.0 and d.presses == 1 and d.usable_at >= 119.0, d.summary()
    assert d.set_at - d.usable_at < 5.0 and any(r["what"].startswith("the control usable after") for r in d.rows)
    _, a = device_answer_world(limit=150.0, power_group=0.0, gone_at=40.0)
    d = a.device
    assert d.presses == 0 and d.usable_at is None and d.summary()["power group value"] == 0.0 and \
        not any(r["what"].startswith("the control usable") for r in d.rows), (d.summary(), [r["what"] for r in d.rows])


@check
def device_stands():
    """Check how the player finds a side from which it can use the control.
    A stand point is a place near the control where the player tries to use it. With no forward vector read, the first
    ones are on the flag's side. When the flag is off the front, that side fails the facing test, and the stand points
    turn about the control until one is in front.
    An object that is not a control is left alone: the device answer stops and the spiral goes on. near_flag is how near
    the flag the spiral hands over."""
    _, a = device_answer_world(limit=900.0, flag_side=128.0, forward=False)
    assert a.device.state == "done" and a.device.stand_number >= 3, (a.device.state, a.device.stand_number)
    w, a = device_answer_world(limit=30.0, kind=5)
    assert a.device.state == "not a control" and a.phase == "walk" and w.group == 0.0 and "type 5" in a.device.problem, a.device.rows
    w = DeviceWorld([0.0, 0.0, 1.6])
    w.eye = [w.flag[0] + 1.75, w.flag[1], 1.6]
    for near_flag, takes_over in ((1.0, False), (6.0, True)):
        d = device.DeviceAnswer(dict(DEVICE_COLS), near_flag=near_flag)
        assert bool(d.near([(0.5, w.values())], 0.5)) == takes_over, near_flag


@check
def device_watches():
    """The watches the answer adds: the chains for object 79, group 6 and flag 1."""
    specs = device.device_specs()
    for role, spec in (("flag", "g_scenario->0x1e4->0x5c:f32x3"), ("group", "g_device_groups->0x44->0x4c:f32"),
                       ("center", "g_object_headers->0x44->0x3bc->0x30:f32x3"), ("type", "g_object_headers->0x44->0x3b7:u8")):
        assert specs[role] == spec, (role, specs[role])
    assert specs["group flags"] == device.group_spec(0x10006, 2, "u16") == "g_device_groups->0x44->0x4a:u16"
    assert device.device_specs(group=0x10006)["group"] != device.group_spec(0x10006)
    assert all(device.group_spec(h) is None for h in (None, -1, 0xffffffff))
    got, bad = memory.watch_specs(list(specs.values()))
    assert not bad and len(got) == len(specs), bad


@check
def device_round_step():
    """With the stand point directly opposite, aim one step round the control."""
    d, turns = device.DeviceAnswer(dict(DEVICE_COLS)), []
    d.place_to_stand = lambda r: [-1, 0, 0]
    d._turn = lambda view, pad, now, second, r, want, why: turns.append(want)
    r = {"center": [0, 0, 0], "point": [1, 0, 0], "direction": [1, 0, 0]}
    assert d.go(None, None, 0.0, 0.0, r)
    assert len(turns) == 1 and abs(turns[0] + 120.0) < 1e-6, turns


@check
def device_blocked():
    """Check which flags make the control unusable: both group flags together, or the one device flag alone.
    Also check the number of rows before and after a restart."""
    d = device.DeviceAnswer(dict(DEVICE_COLS))
    assert d.summary()["row count"] == 0 and d.usable({}) is None
    d.restart(1.0)
    assert d.summary()["row count"] == 1
    d.power = 1.0
    # Include an unrelated high bit so the check distinguishes masks from numeric limits.
    group_mask, device_bit = 0b11, 0b10
    for flags in range(8):
        for dev in range(8):
            blocked = (flags & group_mask) == group_mask or (dev & device_bit) != 0
            assert d.usable({"group flags": flags, "device flags": dev}) == (not blocked), (flags, dev)


def volume_others(n):
    """Return the reading columns for the main volume and N extra volumes in a VolumeWorld.
    Volume 0 uses the main columns. Volume 1 uses world.more[0], and volume K uses world.more[K - 1]."""
    roles = ("volume object", "volume forward", "volume up", "volume position", "volume extents")
    got = {0: {role: VOLUME_COLS[role] for role in roles}}
    first_extra = VOLUME_COLS["hint global"] + 1
    for k in range(1, n + 1):
        at = first_extra + len(roles) * (k - 1)
        got[k] = {role: at + offset for offset, role in enumerate(roles)}
    return got


def walk_samples(distance):
    """Count half-second samples for a walk at 0.3 units per second."""
    return math.ceil(distance / 0.15)


def volume_world_run(limit=400.0, path=((0.0, 0.0), (5.0, 0.0), (5.0, 5.0)), before=((50.0, 50.0),),
                     global_index=volume.VOLUME_GLOBAL, wait_most=volume.VOLUME_WAIT_MOST, walked=True,
                     watch_others=False, change_after=None, **world):
    """The view answer with its device answer done, and the volume answer, polled against a VolumeWorld. First the player
    walks PATH (at most 0.3 a second, a read every 0.5 s) after standing at the places BEFORE (read before the walk test,
    not part of
    its path); then the device test is answered and the volume answer takes over: (world, answer).
    With WALKED false the answer does not know when the walk began.
    CHANGE_AFTER delays the script global's change by that many seconds after the estimated end of the walk.
    WATCH_OTHERS lets the answer watch the world's other volumes and choose one after the lift."""
    w = VolumeWorld([path[0][0], path[0][1], 1.6], **world)
    samples, t = [], 0.0
    for q in before:
        w.eye = [q[0], q[1], 1.6]
        t += 0.5
        samples.append((t, w.values()))
    before_walk = t
    walked_at = t + 0.5
    length = 0.0
    for start, end in zip(path, path[1:]):
        segment = math.hypot(end[0] - start[0], end[1] - start[1])
        length += segment
        n = max(1, walk_samples(segment))
        for i in range(1, n + 1):
            w.eye = [start[0] + (end[0] - start[0]) * i / n, start[1] + (end[1] - start[1]) * i / n, 1.6]
            t += 0.5
            samples.append((t, w.values()))
    w.t = t
    if change_after is not None:
        # The script timer rounds the whole walk once and allows two extra reads.
        # The camera above samples every corner, even if a segment takes less than one read.
        w.changes_at = before_walk + 0.5 * (walk_samples(length) + 2) + change_after
    w.yaw = math.degrees(math.atan2(path[-1][1] - path[-2][1], path[-1][0] - path[-2][0]))
    d = device.DeviceAnswer(dict(DEVICE_COLS))
    d.state, d.set_at = "done", t
    v = volume.VolumeAnswer(dict(VOLUME_COLS), global_index=global_index, wait_most=wait_most,
                            others=volume_others(len(w.more)) if watch_others else None)
    a = view.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.volume = v
    a.phase, a.next_at = "device", 1e9
    a.walked_at = walked_at if walked else None
    a.frame_time = DeviceWorld.FRAME
    poll_world(w, a, samples, next_read=round(t + 0.5, 3), end=t + limit)
    return w, a


@check
def volume_box_test():
    """Checks which points lie inside a rotated trigger volume and where its center lies.
    The center and a point along the box's forward axis are inside. A point past a corner along the world's x axis
    and one above the box are outside."""
    position, forward, up = volume_box([0.3, 0.0, 0.8], 45.0, [0.8, 0.8, 2.0])
    inside = lambda p: geometry.volume_inside(p, position, forward, up, [0.8, 0.8, 2.0])[0]
    assert inside([0.3, 0.0, 0.8]) and inside([0.3 + 0.35 * 0.7071, 0.35 * 0.7071, 0.8])
    assert not inside([0.9, 0.0, 0.8]) and not inside([0.3, 0.0, 1.9]), "the box test"
    c = geometry.volume_center(position, forward, up, [0.8, 0.8, 2.0])
    assert max(abs(x - y) for x, y in zip(c, [0.3, 0.0, 0.8], strict=True)) < 1e-9, c


@check
def volume_answer():
    """--answer-volume: once the device answer is done and the level's next wait begins (a script global changes, or at most
    a set time after), the player walks back along its own path (the camera's reads since the walk test) into a trigger
    volume, and stands there; a loop of the path is left out, and two blocked walks make a step aside."""
    notes = []
    block = [1.0, 1.0, 4.5, 4.4]
    loop = ((0.0, 0.0), (4.0, 0.0), (4.0, 2.0), (2.0, 2.0), (2.0, -2.0), (5.0, -2.0))
    for name, min_loops_cut, kw in (
            ("an L round a block, the wait's global changing at 40 s", 0, {"change_after": 40.0, "box": block}),
            ("the turn stick the other way", 0, {"change_after": 20.0, "box_turn": 6.0, "turn": 6.0, "box": block}),
            ("a slow walk", 0, {"change_after": 20.0, "walk": 0.03, "box": block}),
            ("a loop in the path", 1, {"change_after": 10.0, "path": loop}),
            ("no global to wait for: at once", 0, {"global_index": -1, "box": block}),
            ("the global never changing: at the wait's end", 0, {"wait_most": 30.0, "box": block}),
            ("no path read: straight to the box", 0, {"walked": False, "path": ((3.0, 3.0), (3.0, 3.1)),
                                                      "before": (), "global_index": -1})):
        w, a = volume_world_run(**kw)
        v = a.volume
        s = v.summary()
        assert v.state == "inside" and w.inside(), (name, v.state, w.eye, v.rows[-6:])
        assert s["began at run second"] is not None and s["inside at run second"] is not None, (name, s)
        assert all(r["phase"] == "volume" for r in v.rows) and a.device.state == "done", name
        assert s["volume"]["extents"] == [0.8, 0.8, 2.0] and s["volume"]["count"] == 6, s["volume"]
        if "box" in kw:
            b = kw["box"]
            assert not (b[0] <= w.eye[0] <= b[2] and b[1] <= w.eye[1] <= b[3]), name
            assert s["way points"] >= 5 and s["path points"] >= 10, (name, s)
        if w.changes_at is not None:
            assert s["began at run second"] >= w.changes_at - 0.6 and "global 43 changed from 0" in \
                s["began why"], (name, w.changes_at, s["began at run second"], s["began why"])
        if kw.get("global_index") == -1:
            assert s["began why"] == "at once" and s["began at run second"] - s["device answered at run second"] < 1
        if kw.get("wait_most"):
            assert "after the device test, global 43 unchanged" in s["began why"] and \
                29.0 <= s["began at run second"] - s["device answered at run second"] <= 31.0, s["began why"]
        assert s["loops cut"] >= min_loops_cut, s
        if not kw.get("walked", True):
            assert s["way points"] <= 2 and s["walks"] >= 1, s
        notes.append("%s: inside at %.0f s, %d way points, %d walks, %d turns, %d aside" % (
            name, s["inside at run second"] - s["device answered at run second"], s["way points"], s["walks"],
            s["turns"], s["steps aside"]))
    # the pushes the pad was given are timed in reads, each with a note
    assert timed_steps_made(w, a, "the volume:"), "a step not made"
    text = answer_lines(a)
    assert "The volume answer (--answer-volume 0): the walk began at run second" in text and \
        "| Run second | What | Turned | Moved | To the way point |" in text and "its box 0.80 by 0.80 by 2.00" in text, text
    return "; ".join(notes)


@check
def volume_report_limits():
    """The text keeps both ends of a long change list and points to the remaining walk rows."""
    _, answer = volume_world_run(limit=60.0, changes_at=1e9)
    summary = answer.volume.summary()
    summary["rows"] = [{"run second": i, "what": "walk"} for i in range(121)]
    changes = summary["global changes"] = [(i, i) for i in range(10)]
    full = player_report.volume_text(summary)
    assert any("6 from 6 s, 7 from 7 s, 8 from 8 s, 9 from 9 s." in line for line in full)
    assert full[-1] == "| ... | 1 more rows in volume.tsv | | | | | | |"
    changes.append((10, 10))
    short = player_report.volume_text(summary)
    assert any("5 from 5 s, ..., 9 from 9 s, 10 from 10 s (the first 11 changes kept)" in line for line in short)


@check
def volume_left_alone():
    """No push until the wait's global changes or the wait runs out; a box on an object and a volume the level does not
    have are left alone; and a fault of the volume answer's ends it, not the run."""
    _, a = volume_world_run(limit=60.0, changes_at=1e9)
    assert a.volume.state == "waiting" and not a.volume.rows and a.volume.push is None, a.volume.rows[:3]
    _, a = volume_world_run(limit=30.0, object_name=7, global_index=-1)
    assert a.volume.state == "on an object" and "object name 7" in a.volume.problem and len(a.volume.rows) == 1
    _, a = volume_world_run(limit=30.0, count=0, global_index=-1)
    assert a.volume.state == "no such volume" and "not one of the level's 0" in a.volume.problem
    text = answer_lines(a)
    assert "no walk (the state at the end: no such volume)" in text, text
    w, a = volume_world_run(limit=10.0, global_index=-1)
    a.volume.act = None
    a.volume.push = None
    a.poll(w, w.t + 1.0, w.t + 1.0, [(w.t + 1.0, w.values())])
    assert a.volume.problem and "the volume answer stopped at run second" in a.volume.problem and \
        "TypeError" in a.volume.problem, a.volume.problem


def check_standing_after(rows, prefix):
    """Return the first event matching PREFIX and check that the player makes no further moves."""
    start = next(i for i, row in enumerate(rows) if row["what"].startswith(prefix))
    assert not any(row["what"].startswith(("forward", "a turn", "a step")) for row in rows[start:]), rows[start:start + 4]
    return rows[start]


@check
def volume_lifted():
    """The level lifts the player out of the box's top: it stands, with no push after the lift began."""
    w, a = volume_world_run(limit=300.0, global_index=-1, lift_after=20.0, box=[1.0, 1.0, 4.5, 4.4])
    v = a.volume
    s = v.summary()
    assert v.state == "lifted" and w.lifted >= 4.0 and s["lift top"] >= 3.9 and s["lifted at run second"], s
    check_standing_after(v.rows, "carried up out of volume 0")
    text = answer_lines(a)
    assert "Carried up out of the box's top at run second" in text, text


@check
def volume_carried():
    """The level carries the player out of volume 0 along the floor. The player stands still after the ride.
    If a push is still under way when the player leaves the box, it starts walking back in."""
    w, a = volume_world_run(limit=300.0, global_index=-1, carry_after=20.0)
    v = a.volume
    s = v.summary()
    assert v.state == "carried" and w.carried >= 20.0 and s["carried at run second"] and \
        s["carried most"] >= 19.0 and s["lifted at run second"] is None, (v.state, w.carried, s)
    carry_row = check_standing_after(v.rows, "carried out of volume 0")
    assert "after our last push ended: standing" in carry_row["what"], carry_row
    text = answer_lines(a)
    assert "Carried out of the box with no push of ours at run second" in text, text
    w, a = volume_world_run(limit=200.0, global_index=-1)
    v = a.volume
    assert v.state == "inside" and v.push is None, v.state
    v.push = {"kind": "walk", "began": w.t, "ended": None, "line": -1, "notes": 1}
    w.eye[0] += 3.0
    v.poll(a, w, w.t + 0.5, w.t + 0.5, [(w.t + 0.5, w.values())])
    assert v.state == "walk" and v.carried_at is None and v.rows[-1]["what"] == "out of volume 0 again", \
        (v.state, v.rows[-1:])


@check
def volume_next():
    """Check which volume the player walks into after the lift.
    It takes the nearest one on the new floor. It leaves out a nearer one on the floor below and one placed on an object.
    With no other volume on the new floor the player stands. When another level loads, the answer stops."""
    more = [((0.5, 1.6, 0.8), 0.0, (1.0, 1.0, 2.0), VOLUME_NONE),      # 1: the floor left behind, nearer
            ((3.0, 2.0, 4.8), 30.0, (1.0, 1.2, 2.0), VOLUME_NONE),     # 2: the new floor
            ((1.0, -1.0, 4.8), 0.0, (1.0, 1.0, 2.0), 5)]          # 3: on an object
    w, a = volume_world_run(limit=400.0, global_index=-1, lift_after=20.0, more=more, watch_others=True)
    v = a.volume
    s = v.summary()
    assert v.state == "inside" and v.index == 2 and s["hops"] and s["hops"][0]["index"] == 2 and \
        s["hops"][0]["inside at"] is not None and v.sought == [0, 2], (v.state, v.index, s["hops"], v.rows[-4:])
    pos, fwd, up = w.more[1][0]
    assert geometry.volume_inside(w.unit(), pos, fwd, up, w.more[1][1])[0], w.eye
    text = answer_lines(a)
    assert "--answer-volume 0" in text and "The volume: 0 of" in text, text
    assert "After the lift volume 2 (its box 1.00 by 1.20 by 2.00)" in text and "inside at run second" in text, text
    # the next level loads (another volume count): the answer stops
    w, a = volume_world_run(limit=300.0, global_index=-1, lift_after=20.0, more=more, watch_others=True)
    t0 = w.t
    w.count = 52
    w.eye = [40.0, 40.0, 1.6]
    for _ in range(100):
        w.read()
        a.poll(w, w.t, w.t, [(w.t, w.values())])
    v = a.volume
    assert v.state == "another level" and v.summary()["another level at run second"] >= t0, v.summary()
    assert v.push is None or v.push["began"] < t0 + 1.0, v.push
    text = answer_lines(a)
    assert "Another level from run second" in text, text
    # no other volume on the new floor: the player stands
    _, a = volume_world_run(limit=300.0, global_index=-1, lift_after=20.0, more=more[:1], watch_others=True)
    assert a.volume.state == "lifted" and any("no other volume on this floor" in r["what"] for r in a.volume.rows)


@check
def volume_option():
    """--answer-volume needs --answer-device, adds the volume's watches (the scenario's trigger
    volumes, 0x44 bytes each, at +0x10c, their count at +0x108; the unit's center; the global) and is kept in the settings."""
    # Importing test_view at module load would register its checks ahead of this file's checks.
    from winplay.tests.test_view import read_settings

    specs = volume.volume_specs()
    assert specs == {"volume count": "g_scenario->0x108:i32", "volume object": "g_scenario->0x10c->0x4:u16",
                     "volume forward": "g_scenario->0x10c->0xc:f32x3", "volume up": "g_scenario->0x10c->0x18:f32x3",
                     "volume position": "g_scenario->0x10c->0x24:f32x3",
                     "volume extents": "g_scenario->0x10c->0x30:f32x3",
                     "unit center": "g_object_headers->0x44->0x7d0->0x30:f32x3",
                     "hint global": "g_hs_global_values->0x44->0x2244:i32"}, specs
    assert volume.volume_specs(5, 166, -1)["volume extents"] == "g_scenario->0x10c->0x184:f32x3" and \
        "hint global" not in volume.volume_specs(5, 166, -1)
    got, bad = memory.watch_specs(list(specs.values()))
    assert not bad and len(got) == len(specs), bad
    with Stage() as stage:
        base = ("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-device")
        status, out, err = capture(stage.argv(*(base + ("--answer-volume",))), stage.env())
        assert status == 0 and "then the volume answer's" in out, out + err
        settings = read_settings(out)
        assert settings["answer_volume"], settings
        assert all(spec in settings["watch"] for spec in specs.values()), settings["watch"]
        assert "g_scenario->0x10c->0x%x:f32x3" % (0x44 * 15 + 0x30) in settings["watch"], settings["watch"]
        status, out, err = capture(stage.argv(*base[:-1], "--answer-volume"), stage.env())
        assert status != 0 and "--answer-volume needs --answer-device" in err, err
        status, out, err = capture(stage.argv(*base), stage.env())
        settings = read_settings(out)
        assert status == 0 and not settings["answer_volume"], settings
