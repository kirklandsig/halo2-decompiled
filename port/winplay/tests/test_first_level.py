"""port/winplay/tests/test_first_level.py: the first two levels: the tutorial's control, the guide, and the volumes one after
another."""

import json
import math

from winplay import geometry, memory, player_report
from winplay.player import device, guide, view, volume
from winplay.tests.support import capture, check
from winplay.tests.stage import Stage
from winplay.tests.worlds import DEVICE_COLS, DeviceWorld, FollowWorld, VOLUME_COLS, VolumeWorld, volume_box


class DeviceWatcher:
    """The run's watcher as the device answer reads a group through it: the world's position group's value and flags."""

    def __init__(self, world, gone_at=None):
        self.world, self.mem, self.asked = world, True, []
        self.gone_at = gone_at      # from this second every read fails, as at a run's end

    def value(self, spec):
        self.asked.append(spec[0])
        if self.gone_at is not None and self.world.t >= self.gone_at:
            return None
        return self.world.position if spec[3] == "f32" else 0


def device_answer_world(limit=400.0, inverted=False, gone_at=None, **world):
    """The view answer in its walk, with the device answer, polled against a DeviceWorld that starts the player 1.75 from the
    flag: (world, answer)."""
    w = DeviceWorld([8.0, 4.0, 1.6], **world)
    # the player 1.75 from the flag, from the same side whichever side of the control the flag is on
    dx, dy = 8.0 - w.flag[0], 4.0 - w.flag[1]
    n = math.hypot(dx, dy)
    w.eye = [w.flag[0] + 1.75 * dx / n, w.flag[1] + 1.75 * dy / n, 1.6]
    d = device.DeviceAnswer(dict(DEVICE_COLS))
    d.watcher = DeviceWatcher(w, gone_at)
    a = view.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.phase, a.inverted, a.next_at = "walk", inverted, 1e9
    a.frame_time = DeviceWorld.FRAME
    samples, t, next_read = [], 0.0, 0.0
    while t < limit and d.state != "done":
        w.read()
        t = w.t
        if t >= next_read:
            samples.append((t, w.values()))
            next_read = round(t + 0.5, 3)
        a.poll(w, t, t, samples)
    return w, a


@check
def device_answer():
    """The device answer (--answer-device) against a stand-in level: the spiral stops near the flag, the player walks to the
    control's front, turns the view onto it and presses the action button until the group reads 1.0; the stick's turn way and
    the reads' sizes are learnt (a turn stick that turns the other way, a look inverted, a slower walk). The pushes are timed
    in reads ("+Nr"), each with a note."""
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
        assert math.hypot(w.eye[0] - w.centre[0], w.eye[1] - w.centre[1]) < 1.3, name
        assert any(r["what"].startswith("forward") for r in d.rows) and all(r["phase"] == "device" for r in d.rows), name
        timed = [line for line, n in a.notes.items() if n.startswith("the device:")]
        assert timed and all(line in w.made_lines for line in timed), (name, "a step not made")
        notes.append("%s: set at %.0f s, %d pushes" % (name, d.set_at, len(d.rows)))
        s = d.summary()
        assert s["group first read"] == 0.0 and s["group highest"] == 1.0 and s["group indices"] == (151, 6), s
        assert s["position group value"] == 1.0 and s["usable from run second"] is not None, s
        assert d.watcher.asked[:2] == ["g_device_groups->0x44->0x718:f32", "g_device_groups->0x44->0x716:u16"], d.watcher.asked[:2]
        text = "\n".join(player_report.answer_text(dict(a.summary(), **{"walks from run second": 1.0})))
        assert "the group set at run second" in text and "| Run second | What | Answered | Turned |" in text, text
        assert "The device answer (--answer-device, object 79, group 6)" in text, text
    return "; ".join(notes)


@check
def device_not_usable():
    """A control whose position group is not 1.0 cannot be used: the player waits in front of it, facing it, with no press,
    then tries the next stand point, nearer; the report says so. One switched on only for a player that is nearer than the
    first stand point is pressed once at the next, one switched on later as soon as it is. Reads that fail at the run's end
    leave the last value in place."""
    w, a = device_answer_world(limit=200.0, position=0.0)
    d, said = a.device, [r["what"] for r in a.device.rows]
    assert d.state in ("face", "go") and w.group == 0.0 and d.presses == 0 and d.usable_at is None and d.stand >= 1, d.summary()
    assert any(x.startswith("waiting: the control's position group reads 0") for x in said) and \
        any(x.startswith("not usable after 6") for x in said) and d.summary()["seconds waited"] > 100, (said, d.summary())
    text = "\n".join(player_report.answer_text(a.summary()))
    assert "never usable by the reads" in text and "value 0.0" in text, text
    w, a = device_answer_world(limit=400.0, position=0.0, switch_within=0.65)
    d = a.device
    assert d.state == "done" and w.group == 1.0 and d.stand >= 1 and d.presses == 1 and d.usable_at > 60.0 and \
        any(r["what"].startswith("not usable after") for r in d.rows), d.summary()
    w, a = device_answer_world(limit=300.0, position=0.0, switched_at=120.0)
    d = a.device
    assert d.state == "done" and w.group == 1.0 and d.presses == 1 and d.usable_at >= 119.0, d.summary()
    assert d.set_at - d.usable_at < 5.0 and any(r["what"].startswith("the control usable after") for r in d.rows)
    _, a = device_answer_world(limit=150.0, position=0.0, gone_at=40.0)
    d = a.device
    assert d.presses == 0 and d.usable_at is None and d.summary()["position group value"] == 0.0 and \
        not any(r["what"].startswith("the control usable") for r in d.rows), (d.summary(), [r["what"] for r in d.rows])


@check
def device_stands():
    """With no forward read and the flag off the front, the flag's side fails the facing test and the stand points turn about
    the control until one is in front. An object that is not a control is left alone: the device answer stops and the spiral
    goes on. --device-near is how near the flag the spiral hands over."""
    _, a = device_answer_world(limit=900.0, flag_side=128.0, forward=False)
    assert a.device.state == "done" and a.device.stand >= 3, (a.device.state, a.device.stand)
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
                       ("centre", "g_object_headers->0x44->0x3bc->0x30:f32x3"), ("type", "g_object_headers->0x44->0x3b7:u8")):
        assert specs[role] == spec, (role, specs[role])
    got, bad = memory.watch_specs(list(specs.values()))
    assert not bad and len(got) == len(specs), bad


FOLLOW_COLS = {"point": 0, "direction": 1, "guide": 14, "guide type": 15}


def follow_world_run(limit=300.0, near=None, press=False, buttons=("x-button",), every=None, **world):
    """The view answer with its device answer marked done, and the follow answer, polled against a FollowWorld that
    starts the player at the origin facing turn angle 0: (world, answer)."""
    w = FollowWorld([0.0, 0.0, 1.6], **world)
    d = device.DeviceAnswer(dict(DEVICE_COLS))
    d.state, d.set_at = "done", 0.0
    f = guide.FollowAnswer(dict(FOLLOW_COLS), near=near or guide.FOLLOW_NEAR, press=press, buttons=buttons,
                         every=every or guide.FOLLOW_PRESS_EVERY)
    a = view.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.follow = f
    a.phase, a.next_at = "device", 1e9
    a.frame_time = DeviceWorld.FRAME
    samples, t, next_read = [], 0.0, 0.0
    while t < limit:
        w.read()
        t = w.t
        if t >= next_read:
            samples.append((t, w.values()))
            next_read = round(t + 0.5, 3)
        a.poll(w, t, t, samples)
    return w, a


def follow_text(answer):
    """What the report says of the answer."""
    return "\n".join(player_report.answer_text(dict(answer.summary(), **{"walks from run second": 1.0})))


@check
def follow_answer():
    """--answer-follow: once the device answer is done, the player walks to within 1.5 of the guide (flat), turns the view
    onto it and follows again beyond 2.0; the turn stick's way and the reads' sizes are learnt as in the device answer,
    and two blocked walks make a step aside."""
    notes = []
    for name, kw in (("standing 4 away, to the right", {"guide": (2.0, -3.5)}),
                     ("standing behind", {"guide": (-4.0, 0.5)}),
                     ("the turn stick the other way", {"guide": (3.0, 3.0), "turn": 6.0}),
                     ("walking off along two legs", {"guide": (3.0, 0.0), "way": [(8.0, 0.0), (8.0, 6.0)],
                                                     "leaves": 40.0}),
                     ("a slow walk", {"guide": (0.0, 5.0), "walk": 0.02}),
                     ("a block on the way", {"guide": (6.0, 0.0), "box": [2.5, -0.5, 3.0, 0.5]})):
        w, a = follow_world_run(**kw)
        f = a.follow
        s = f.summary()
        assert f.state == "near" and w.to_guide() <= guide.FOLLOW_FAR, (name, f.state, w.to_guide(), f.rows[-6:])
        yaw = math.degrees(math.atan2(w.guide[1] - w.eye[1], w.guide[0] - w.eye[0]))
        assert abs(geometry.off(w.yaw, yaw)) <= guide.FOLLOW_FACE + 6.0, (name, w.yaw, yaw)
        assert s["walks"] >= 1 and s["guide read"] and s["began at run second"] is not None, (name, s)
        assert all(r["phase"] == "follow" for r in f.rows) and a.device.state == "done", name
        if "way" in kw:
            assert s["guide path"] > 9.0 and len(s["guide moves"]) > 5 and s["times near"] >= 2, s
        if "box" in kw:
            assert s["steps aside"] >= 1, s
        # (the pushes the pad was given are timed in reads, each with a note)
        timed = [line for line, n in a.notes.items() if n.startswith("the follow:")]
        assert timed and all(line in w.made_lines for line in timed), (name, "a step not made")
        notes.append("%s: near at %.0f s, %d walks, %d turns, %d aside" % (
            name, next(r["run second"] for r in f.rows if r["what"] == "near the guide"), s["walks"], s["turns"],
            s["steps aside"]))
    return "; ".join(notes)


@check
def follow_near():
    """--follow-near: a farther one stops sooner."""
    w, a = follow_world_run(guide=(6.0, 0.0), near=4.0)
    assert a.follow.state == "near" and 3.0 < w.to_guide() <= 4.5, w.to_guide()
    text = follow_text(a)
    assert "| Run second | What | Turned | Up-down | Moved | To the guide | Guide moved |" in text, text


@check
def follow_none():
    """A guide whose place reads at the origin is not followed, and a fault of the follow answer's ends the follow, not the
    run; the report says each."""
    w, a = follow_world_run(limit=60.0, guide=(3.0, 0.0), gone=True)
    s, text = a.follow.summary(), follow_text(a)
    assert not a.follow.rows and not s["guide read"] and s["walks"] == 0 and w.to_guide() > 2.9, s
    assert "The follow answer (--answer-follow, object 168): began at run second" in text, text
    assert "The guide's place was never read" in text, text
    w, a = follow_world_run(limit=20.0, guide=(3.0, 0.0))
    a.follow.act = a.follow.push = None
    a.poll(w, 21.0, 21.0, [(21.0, w.values())])
    assert a.follow.problem and "TypeError" in a.follow.problem, a.follow.problem
    text = follow_text(a)
    assert "the follow answer stopped at run second 21: TypeError" in text, text


@check
def follow_presses():
    """--follow-press: the action button every 10 s once near the guide and facing it, never while walking; with
    --follow-buttons those in turn, at --follow-press-every. Onto a guide under the player (nearer than 0.3) there is no turn
    or tilt, and the presses still come."""
    w, a = follow_world_run(limit=120.0, guide=(3.0, 2.0), press=True)
    f = a.follow
    presses = [r["run second"] for r in f.rows if r["what"].startswith("the action button")]
    near_at = next(r["run second"] for r in f.rows if r["what"] == "near the guide")
    # (the last press may not be judged yet at the limit)
    assert len(presses) >= 5 and len(presses) <= f.summary()["presses"] <= len(presses) + 1, f.summary()
    assert presses[0] >= near_at and all(later - one >= guide.FOLLOW_PRESS_EVERY - 0.5
                                         for one, later in zip(presses, presses[1:])), (near_at, presses)
    assert w.held_line is not None and w.held_line in w.made_lines, "a press not made"
    text = follow_text(a)
    assert "%d presses of the action button" % f.summary()["presses"] in text, text
    _, a = follow_world_run(limit=60.0, guide=(0.1, 0.1), press=True)
    s = a.follow.summary()
    assert s["turns"] == 0 and not any(r["what"].startswith(("a turn", "the view")) for r in a.follow.rows), a.follow.rows[:4]
    assert s["presses"] >= 5 and a.follow.state == "near", s
    _, a = follow_world_run(limit=80.0, guide=(2.0, 0.0), press=True, buttons=("a-button", "left-thumb"), every=5.0)
    got, text = a.follow.summary()["pressed"], follow_text(a)
    assert len(got) >= 8 and [b for _, b in got[:4]] == ["a-button", "left-thumb"] * 2, got
    assert all(t2 - t1 >= 4.5 for (t1, _), (t2, _) in zip(got, got[1:])), got
    assert "presses of the buttons a-button left-thumb in turn" in text, text
    return "%d presses of one button, %d of two in turn" % (len(presses), len(got))


@check
def follow_options():
    """The option needs --answer-device, adds the guide's watches (its place and type by the object's header) and is kept in
    the settings; --follow-press is refused without it, and its options are checked for bounds."""
    specs = guide.follow_specs()
    assert specs == {"guide": "g_object_headers->0x44->0x7e8->0x64:f32x3", "guide type": "g_object_headers->0x44->0x7e3:u8"}, specs
    got, bad = memory.watch_specs(list(specs.values()))
    assert not bad and len(got) == 2, bad
    with Stage() as stage:
        def dry(*options):
            return capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view", *options), stage.env())

        def followed(*options):
            """The settings and the text of a dry run with the device answer."""
            status, out, err = dry("--answer-device", *options)
            assert status == 0, err
            return json.loads(out.split("settings: ", 1)[1].splitlines()[0]), out
        settings, out = followed("--answer-follow", "--follow-near", "2.5")
        assert "then the follow answer's (object 168, near 2.5)" in out, out
        assert settings["answer_follow"] == {"object": 168, "near": 2.5, "press": False, "buttons": ["x-button"],
                                             "every": 10.0}, settings["answer_follow"]
        assert all(spec in settings["watch"] for spec in specs.values()), settings["watch"]
        settings, out = followed("--answer-follow", "--follow-object", "68", "--follow-press")
        assert settings["answer_follow"] == {"object": 68, "near": 1.5, "press": True, "buttons": ["x-button"],
                                             "every": 10.0}, settings["answer_follow"]
        assert "g_object_headers->0x44->0x338->0x64:f32x3" in settings["watch"] and "the action button)" in out, out
        settings, out = followed("--answer-follow", "--follow-press", "--follow-buttons", "a-button,left-thumb",
                                 "--follow-press-every", "20")
        assert settings["answer_follow"]["buttons"] == ["a-button", "left-thumb"] and \
            settings["answer_follow"]["every"] == 20.0 and "the buttons a-button left-thumb in turn" in out, out
        assert followed()[0]["answer_follow"] is None
        follow = ("--answer-device", "--answer-follow")
        for options, why in ((("--answer-follow",), "--answer-follow needs --answer-device"),
                             (("--answer-device", "--follow-press"), "--follow-press needs --answer-follow"),
                             (follow + ("--follow-press", "--follow-buttons", "start-button"), "--follow-buttons names"),
                             (follow + ("--follow-press", "--follow-buttons", ","), "--follow-buttons names"),
                             (follow + ("--follow-press", "--follow-press-every", "1"), "--follow-press-every is"),
                             (follow + ("--follow-near", "0.1"), "--follow-near is a distance")):
            status, _, err = dry(*options)
            assert status != 0 and why in err, (options, err)


def volume_others(n):
    """--volume-next's columns for a VolumeWorld with N more volumes: volume 0 the main one, volume K the Kth extra one."""
    got = {0: dict((role, VOLUME_COLS[role]) for role in ("volume object", "volume forward", "volume up",
                                                         "volume position", "volume extents"))}
    for k in range(1, n + 1):
        at = 24 + 5 * (k - 1)
        got[k] = {"volume object": at, "volume forward": at + 1, "volume up": at + 2, "volume position": at + 3,
                  "volume extents": at + 4}
    return got


def volume_world_run(limit=400.0, path=((0.0, 0.0), (5.0, 0.0), (5.0, 5.0)), before=((50.0, 50.0),),
                     global_index=43, wait_most=600.0, walked=True, next_=False, **world):
    """The view answer with its device answer done, and the volume answer, polled against a VolumeWorld. First the player
    walks PATH (0.3 a second, a read every 0.5 s) after standing at the places BEFORE (read before the walk test, not part of
    its path); then the device test is answered and the volume answer takes over: (world, answer)."""
    w = VolumeWorld([path[0][0], path[0][1], 1.6], **world)
    samples, t = [], 0.0
    for q in before:
        w.eye = [q[0], q[1], 1.6]
        t += 0.5
        samples.append((t, w.values()))
    walked_at = t + 0.5
    for a_, b in zip(path, path[1:]):
        n = max(1, int(math.ceil(math.hypot(b[0] - a_[0], b[1] - a_[1]) / 0.15)))
        for i in range(1, n + 1):
            w.eye = [a_[0] + (b[0] - a_[0]) * i / n, a_[1] + (b[1] - a_[1]) * i / n, 1.6]
            t += 0.5
            samples.append((t, w.values()))
    w.t = t
    w.yaw = math.degrees(math.atan2(path[-1][1] - path[-2][1], path[-1][0] - path[-2][0]))
    d = device.DeviceAnswer(dict(DEVICE_COLS))
    d.state, d.set_at = "done", t
    v = volume.VolumeAnswer(dict(VOLUME_COLS), global_index=global_index, wait_most=wait_most,
                         others=volume_others(len(w.more)) if next_ else None)
    a = view.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.volume = v
    a.phase, a.next_at = "device", 1e9
    a.walked_at = walked_at if walked else None
    a.frame_time = DeviceWorld.FRAME
    next_read = round(t + 0.5, 3)
    end = t + limit
    while w.t < end:
        w.read()
        if w.t >= next_read:
            samples.append((w.t, w.values()))
            next_read = round(w.t + 0.5, 3)
        a.poll(w, w.t, w.t, samples)
    return w, a


def answer_lines(answer):
    """The report's lines for a run's answer."""
    return "\n".join(player_report.answer_text(dict(answer.summary(), **{"walks from run second": 1.0})))


@check
def volume_box_test():
    """The box test is the game's (trigger_volume_contains_point): a box turned 45 degrees, 0.8 by 0.8 by 2.0, its middle at (0.3,
    0, 0.8). Its middle and a point 0.35 along its forward are inside, a point 0.6 along the world's x (past its corner)
    and one above it are not."""
    position, forward, up = volume_box([0.3, 0.0, 0.8], 45.0, [0.8, 0.8, 2.0])
    inside = lambda p: geometry.volume_inside(p, position, forward, up, [0.8, 0.8, 2.0])[0]
    assert inside([0.3, 0.0, 0.8]) and inside([0.3 + 0.35 * 0.7071, 0.35 * 0.7071, 0.8])
    assert not inside([0.9, 0.0, 0.8]) and not inside([0.3, 0.0, 1.9]), "the box test"
    c = geometry.volume_centre(position, forward, up, [0.8, 0.8, 2.0])
    assert max(abs(x - y) for x, y in zip(c, [0.3, 0.0, 0.8])) < 1e-9, c


@check
def volume_answer():
    """--answer-volume: once the device answer is done and the level's next wait begins (a script global changes, or at most
    a set time after), the player walks back along its own path (the camera's reads since the walk test) into a trigger
    volume, and stands there; a loop of the path is left out, and two blocked walks make a step aside."""
    notes = []
    for name, kw in (("an L round a block, the wait's global changing at 40 s",
                      {"changes_at": "+40", "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("the turn stick the other way", {"changes_at": "+20", "turn": 6.0,
                                                       "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("a slow walk", {"changes_at": "+20", "walk": 0.03, "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("a loop in the path", {"changes_at": "+10", "path": ((0.0, 0.0), (4.0, 0.0), (4.0, 2.0),
                                                                          (2.0, 2.0), (2.0, -2.0), (5.0, -2.0))}),
                     ("--volume-global -1: at once", {"global_index": -1, "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("the global never changing: at the wait's end", {"wait_most": 30.0,
                                                                      "box": [1.0, 1.0, 4.5, 4.4]}),
                     ("no path read: straight to the box", {"walked": False, "path": ((3.0, 3.0), (3.0, 3.1)),
                                                            "before": (), "global_index": -1})):
        kw = dict(kw)
        if isinstance(kw.get("changes_at"), str):
            # seconds after the device test (the end of the path's walk)
            path = kw.get("path", ((0.0, 0.0), (5.0, 0.0), (5.0, 5.0)))
            walk = sum(math.hypot(b[0] - a_[0], b[1] - a_[1]) for a_, b in zip(path, path[1:]))
            kw["changes_at"] = 0.5 * (1 + int(math.ceil(walk / 0.15)) + 2) + float(kw["changes_at"][1:])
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
        if kw.get("changes_at") is not None:
            assert s["began at run second"] >= kw["changes_at"] - 0.6 and "global 43 changed from 0" in \
                s["began why"], (name, kw["changes_at"], s["began at run second"], s["began why"])
        if kw.get("global_index") == -1:
            assert s["began why"] == "at once" and s["began at run second"] - s["device answered at run second"] < 1
        if kw.get("wait_most"):
            assert "after the device test, global 43 unchanged" in s["began why"] and \
                29.0 <= s["began at run second"] - s["device answered at run second"] <= 31.0, s["began why"]
        if "loop" in name:
            assert s["loops cut"] >= 1, s
        if not kw.get("walked", True):
            assert s["way points"] <= 2 and s["walks"] >= 1, s
        notes.append("%s: inside at %.0f s, %d way points, %d walks, %d turns, %d aside" % (
            name, s["inside at run second"] - s["device answered at run second"], s["way points"], s["walks"],
            s["turns"], s["steps aside"]))
    # the pushes the pad was given are timed in reads, each with a note
    timed = [line for line, n in a.notes.items() if n.startswith("the volume:")]
    assert timed and all(line in w.made_lines for line in timed), "a step not made"
    text = answer_lines(a)
    assert "The volume answer (--answer-volume 0): the walk began at run second" in text and \
        "| Run second | What | Turned | Moved | To the way point |" in text and "its box 0.80 by 0.80 by 2.00" in text, text
    return "; ".join(notes)


@check
def volume_left_alone():
    """No push until the wait's global changes or the wait runs out; a box on an object and a volume the level does not
    have are left alone; and a fault of the volume answer's ends it, not the run."""
    w, a = volume_world_run(limit=60.0, changes_at=1e9)
    assert a.volume.state == "waiting" and not a.volume.rows and a.volume.push is None, a.volume.rows[:3]
    w, a = volume_world_run(limit=30.0, object_name=7, global_index=-1)
    assert a.volume.state == "on an object" and "object name 7" in a.volume.problem and len(a.volume.rows) == 1
    w, a = volume_world_run(limit=30.0, count=0, global_index=-1)
    assert a.volume.state == "no such volume" and "not one of the level's 0" in a.volume.problem
    text = answer_lines(a)
    assert "no walk (the state at the end: no such volume)" in text, text
    w, a = volume_world_run(limit=10.0, global_index=-1)
    a.volume.act = None
    a.volume.push = None
    a.poll(w, w.t + 1.0, w.t + 1.0, [(w.t + 1.0, w.values())])
    assert a.volume.problem and "the volume answer stopped at run second" in a.volume.problem and \
        "TypeError" in a.volume.problem, a.volume.problem


@check
def volume_lifted():
    """The level lifts the player out of the box's top: it stands, with no push after the lift began."""
    w, a = volume_world_run(limit=300.0, global_index=-1, lift_after=20.0, box=[1.0, 1.0, 4.5, 4.4])
    v = a.volume
    s = v.summary()
    assert v.state == "lifted" and w.lifted >= 4.0 and s["lift top"] >= 3.9 and s["lifted at run second"], s
    lift_row = next(i for i, r in enumerate(v.rows) if r["what"].startswith("carried up out of volume 0"))
    assert not any(r["what"].startswith(("forward", "a turn", "a step")) for r in v.rows[lift_row:]), \
        v.rows[lift_row:][:4]
    text = answer_lines(a)
    assert "Carried up out of the box's top at run second" in text, text


@check
def volume_carried():
    """The level carries the player out of the box along the floor (the ride from the second level's volume 3): it stands, no push
    after it. Out of the box while a push of ours is under way: back in."""
    w, a = volume_world_run(limit=300.0, global_index=-1, carry_after=20.0)
    v = a.volume
    s = v.summary()
    assert v.state == "carried" and w.carried >= 20.0 and s["carried at run second"] and \
        s["carried most"] >= 19.0 and s["lifted at run second"] is None, (v.state, w.carried, s)
    carry_row = next(i for i, r in enumerate(v.rows) if r["what"].startswith("carried out of volume 0"))
    assert "after our last push ended: standing" in v.rows[carry_row]["what"], v.rows[carry_row]
    assert not any(r["what"].startswith(("forward", "a turn", "a step")) for r in v.rows[carry_row:]), \
        v.rows[carry_row:][:4]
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
    """--volume-next: after the lift, into the nearest volume on the new floor, a nearer one on the floor left behind and one on an
    object left out; with no other volume there the player stands."""
    more = [((0.5, 1.6, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),      # 1: the floor left behind, nearer
            ((3.0, 2.0, 4.8), 30.0, (1.0, 1.2, 2.0), 0xffff),     # 2: the new floor
            ((1.0, -1.0, 4.8), 0.0, (1.0, 1.0, 2.0), 5)]          # 3: on an object
    w, a = volume_world_run(limit=400.0, global_index=-1, lift_after=20.0, more=more, next_=True)
    v = a.volume
    s = v.summary()
    assert v.state == "inside" and v.index == 2 and s["hops"] and s["hops"][0]["index"] == 2 and \
        s["hops"][0]["inside at"] is not None and v.visited == [0, 2], (v.state, v.index, s["hops"], v.rows[-4:])
    pos, fwd, up = w.more[1][0]
    assert geometry.volume_inside(w.unit(), pos, fwd, up, w.more[1][1])[0], w.eye
    text = answer_lines(a)
    assert "--volume-next: volume 2 (its box 1.00 by 1.20 by 2.00)" in text and "inside at run second" in text, text
    # the next level loads (another volume count): the answer stops
    w, a = volume_world_run(limit=300.0, global_index=-1, lift_after=20.0, more=more, next_=True)
    t0 = w.t
    w.count = 52
    w.eye = [40.0, 40.0, 1.6]
    for i in range(100):
        w.read()
        a.poll(w, w.t, w.t, [(w.t, w.values())])
    v = a.volume
    assert v.state == "another level" and v.summary()["another level at run second"] >= t0, v.summary()
    assert v.push is None or v.push["began"] < t0 + 1.0, v.push
    text = answer_lines(a)
    assert "Another level from run second" in text, text
    # no other volume on the new floor: the player stands
    w, a = volume_world_run(limit=300.0, global_index=-1, lift_after=20.0, more=more[:1], next_=True)
    assert a.volume.state == "lifted" and any("no other volume on this floor" in r["what"] for r in a.volume.rows)


@check
def volume_option():
    """The option needs --answer-device, does not go with --answer-follow, adds the volume's watches (the scenario's trigger
    volumes, 0x44 bytes each, at +0x10c, their count at +0x108; the unit's centre; the global) and is kept in the settings."""
    specs = volume.volume_specs()
    assert specs == {"volume count": "g_scenario->0x108:i32", "volume object": "g_scenario->0x10c->0x4:u16",
                     "volume forward": "g_scenario->0x10c->0xc:f32x3", "volume up": "g_scenario->0x10c->0x18:f32x3",
                     "volume position": "g_scenario->0x10c->0x24:f32x3",
                     "volume extents": "g_scenario->0x10c->0x30:f32x3",
                     "unit centre": "g_object_headers->0x44->0x7d0->0x30:f32x3",
                     "hint global": "g_hs_global_values->0x44->0x2244:i32"}, specs
    assert volume.volume_specs(5, 166, -1)["volume extents"] == "g_scenario->0x10c->0x184:f32x3" and \
        "hint global" not in volume.volume_specs(5, 166, -1)
    got, bad = memory.watch_specs(list(specs.values()))
    assert not bad and len(got) == len(specs), bad
    with Stage() as stage:
        base = ("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-device")
        status, out, err = capture(stage.argv(*(base + ("--answer-volume",))), stage.env())
        assert status == 0 and "then the volume answer's (trigger volume 0, once global 43 changes, 600 s at most)" \
            in out, out + err
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert settings["answer_volume"] == {"index": 0, "player": 166, "global": 43, "wait": 600.0,
                                             "next": False}, settings
        assert all(spec in settings["watch"] for spec in specs.values()), settings["watch"]
        status, out, err = capture(stage.argv(*(base + ("--answer-volume", "2", "--volume-global", "-1"))),
                                   stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_volume"]["index"] == 2 and "(trigger volume 2, at once)" in out, out
        assert "g_scenario->0x10c->0xb8:f32x3" in settings["watch"], settings["watch"]
        status, out, err = capture(stage.argv(*(base + ("--answer-volume", "--volume-next"))), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_volume"]["next"] and "the nearest volume on the new floor" in out, \
            out + err
        assert "g_scenario->0x10c->0x%x:f32x3" % (0x44 * 15 + 0x30) in settings["watch"], settings["watch"]
        for bad, why in ((("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-volume"),
                          "--answer-volume needs --answer-device"),
                         (base + ("--volume-next",), "--volume-next needs --answer-volume"),
                         (base + ("--answer-volume", "--answer-follow"), "name one"),
                         (base + ("--answer-volume", "--volume-global", "-2"), "--volume-global is"),
                         (base + ("--answer-volume", "--volume-wait", "-1"), "--volume-wait is")):
            status, out, err = capture(stage.argv(*bad), stage.env())
            assert status != 0 and why in err, (bad, err)
        status, out, err = capture(stage.argv(*base), stage.env())
        settings = json.loads(out.split("settings: ", 1)[1].splitlines()[0])
        assert status == 0 and settings["answer_volume"] is None, settings
