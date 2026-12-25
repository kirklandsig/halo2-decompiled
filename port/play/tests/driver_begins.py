"""From the menus' end to the play and back to it: a level's beginning, its end, set backs and saves."""
import math
import os
import re
import struct

from driver import level_changes, saves, watches
from driver.levels import level2, level3
from harness import script_copy
from tests.common import AHEAD, HERE, ORIGIN, check, fighter, kept_save_reads, load_drive, scratch
from tests.worlds import ToyWorld


@check
def one_part_one_name():
    """The driver is one class out of many parts, so no two parts may have a method of the same name: one of the two
    would never be called."""
    driver, owners = load_drive().Driver, {}
    for part in driver.__mro__[1:-1]:
        for name in vars(part):
            if not name.startswith("__"):
                assert name not in owners, "%s is in %s and in %s" % (name, owners[name], part.__name__)
                owners[name] = part.__name__


@check
def driver_walks():
    drive = load_drive()
    work = os.path.join(scratch(), "toy")
    os.makedirs(work, exist_ok=True)
    kept = "\n".join([
        "825     stick left 0 -1     # the second level: a step back",
        "+10t    stick left 0 0",
        "+20t    stick left 1 0      # right, past the box",
        "+60t    stick left 0 0",
        script_copy.HAND_OVER + " volume 5 (the toy's)",
        "+5t     stick left 1 0      # replaced by the driver",
        "+18t    stick left 0 0",
        script_copy.GIVEN_BACK,
        "+30t    stick left 0 0      # held, then given back",
        script_copy.HAND_OVER + " volume 0 (the toy's lift)",
        "+20t    stick left 0 1      # replaced by the driver's walk into volume 0",
        script_copy.GIVEN_BACK,
        "+40t    stick left 0 0      # the second part held",
        script_copy.HAND_OVER + " volume 3 (the toy's floor above)",
        "+30t    stick left 0 -1     # replaced by the driver's walk into volume 3",
        script_copy.GIVEN_BACK,
        "level5 mark",
        "+300t   stick left 0 1      # the next level's own step",
        "+40t    stick left 0 0",
        ""])
    first, held, replaced = script_copy.drive_cut(kept)
    assert replaced == 4 and len(held) == 7 and held[1].startswith(script_copy.HAND_OVER + " volume 0") and \
        held[3].startswith(script_copy.HAND_OVER + " volume 3") and held[4] == "level5 mark", (replaced, held)
    assert script_copy.HAND_OVER not in first and "replaced by" not in first and \
            first.endswith("+60t    stick left 0 0\n")
    followed = os.path.join(work, "followed.txt")
    with open(followed, "w") as f:
        f.write(first)
    log = []
    sent = []

    def send(lines):
        sent.extend(lines)
        with open(followed, "a") as f:
            f.write("".join(l + "\n" for l in lines))

    driver = drive.Driver(send, lambda: open(followed).read(), log.append, held,
                          drive.parse_opts(["cell=1.0", "hints=0"]))
    world = ToyWorld(drive, followed)
    done = world.run(driver, 1500)
    text = "".join(log)
    assert world.given_back_T is not None, "the held lines were never given back:\n" + text[-3000:]
    assert world.inside5_at_give_back, "given back outside volume 5:\n" + text[-3000:]
    assert world.inside0_at_give_back, "given back outside volume 0:\n" + text[-3000:]
    assert world.inside3_at_give_back, "given back outside volume 3:\n" + text[-3000:]
    assert "inside volume 5" in text and "the held lines (1) given back" in text and \
            "the next hand-over: volume 0" in text
    assert "the runtime made line" in text and "the next hand-over: volume 3" in text and "the lift is up" in text
    assert "the held lines (3) given back to the script: inside volume 3" in text
    assert done, "the walk did not reach the waits' end:\n" + "\n".join(text.splitlines()[-40:])
    passed = [g for g, _ in driver.s["passed"]]
    assert passed == [27, 28, "device", 12, 13, 7, 8, 9, 10, 0, 15, 45, 16, 46, 2, 43, 42, 17, 41, 40, 39,
                      18, 24, 19, 20, 32, 34, 35, 4, 29, 21, 31, 26, 22], passed
    assert world.in13_early == 0, "inside volume 13 before global 37 read 0"
    assert "standing on the ramp" in text and "to the door from" in text
    odd = [l for l in sent if l != "+0 drop" and l not in held and not re.match(
        r"^\+\d+t? (stick left -?\d\.\d{3} -?\d\.\d{3}|stick left 0 0|stick left 0 1|press right-trigger 150t|"
        r"stick right -?\d\.\d{3} -?\d\.\d{3}|stick right 0 0)$", l)]
    assert not odd, odd[:8]
    # the view on the floor in the stand on the ramp, and level again at its end
    assert re.search(r"the view tilted from 0 to -\d+ ", text) and \
            re.search(r"tilted from -\d+ to .* \(wanted 0\)", text)
    # the view turned the way the walk goes, from goal 46 on only, and the walk still reached every wait with it
    turns = [k for k, l in enumerate(sent) if l.startswith("+0 stick right") and not l.endswith(" 0 0")]
    assert len(turns) >= 5 and "the view turned" not in text[:text.index("goal 16 done")], (len(turns), text[-2000:])
    # the reads the driver needs are all among its watches; the options
    for spec in (watches.PLACE, watches.FACING, watches.VOLUMES, watches.DEVICE_VALUE, watches.VITALITY,
                 watches.global_spec(37), watches.global_spec(36), watches.TEAM, watches.device_specs(445)[3],
                 watches.device_specs(446)[3], watches.box_spec(47, 0x30)):
        assert spec in drive.WATCHES, spec
    assert len(set(drive.WATCHES)) == len(drive.WATCHES)
    o = drive.parse_opts(["fight_near=5", "charge=2", "avoid=1,2,3/4,5,6", "hints=0"])
    assert o["fight_near"] == 5.0 and o["charge"] == 2 and o["avoid"] == ((1, 2, 3), (4, 5, 6))
    assert level2.step_ticks(first) == (825.0, 90, True)
    assert level3.level5_ticks(kept) == 340
    # the second level ended before the driver's part: every held part goes back at once
    d2 = drive.Driver(lambda lines: sent2.extend(lines), lambda: "", lambda text: None, held, drive.parse_opts([]))
    sent2 = []
    d2.s["l2"] = {"phase": "wait"}
    d2.sample(900.0, 5, {watches.VOLUMES: 52}, None)
    assert sent2 == [l for l in held if not l.startswith("#")] and not d2.held, sent2


@check
def second_level_control():
    """A unit that something holds beside the control's box goes back and round into it, a push at each place. Presses
    given back to the script are dropped once the device's test is passed; and once the car carries the unit off, the
    held lines go back at once."""
    drive = load_drive()
    held5 = drive.Driver([].extend, lambda: "", [].append, ["x"], drive.parse_opts([]))
    mid = (0.0, -5.14)
    reads5 = {watches.box_spec(5, o): struct.pack("<3f", *v) for o, v in zip(
        watches.BOX_FIELDS, ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (mid[0] - 0.6, mid[1] - 0.6, -1.0), (1.2, 1.2, 2.0)))}
    held5.s.update(origin=(0.0, 0.0, 0.0), fa=0.0, l2={"phase": "walk", "walks": 1}, pending={
        "t0": 0, "n": 5, "from": (-0.03, -4.52, 0.0), "why": "volume 5"})
    at, aims = (-0.03, -4.52, 0.0), []
    for k in range(4):
        held5.level2(1.0 + k, 100 * (k + 1), reads5, at, (1.0, 0.0, 0.0))
        aims.append(tuple(round(x, 2) for x in held5.s["pending"]["target"][:2]))
        at = aims[-1] + (0.0,) if k < 2 else at
    assert aims[:3] == [level2.CONTROL_ROUND[0], level2.CONTROL_ROUND[1], mid], aims
    # the device test passed (script 72) with given-back presses still to come: they are dropped 20 ticks later
    # and the walk to volume 0 begins; before script 72 they are waited for
    for script_, dropped in ((70, False), (72, True)):
        sent9 = []
        d9 = drive.Driver(sent9.extend, lambda: "", lambda t: None, [], drive.parse_opts([]))
        d9.s["l2"] = {"phase": "wait0", "until_line": 50, "still": 0, "last0": None}
        d9.s["origin"], d9.s["fa"], d9.s["l2_script"], d9.made_line = (0.0, 0.0, 0.0), 0.0, script_, 10
        toy = ToyWorld(drive, "")
        toy.level = 2
        for k in range(4):
            d9.level2(1000.0 + k, 3000 + 12 * k, toy.reads(), tuple(toy.pos), (1.0, 0.0, 0.0))
        assert ("+0 drop" in sent9) == dropped and (d9.s["l2"]["phase"] == "walk0") == dropped, (script_, sent9)
    # inside volume 3 for a sample, then carried off by the car: the driver gives back at once, not before
    sent3, log3 = [], []
    d3 = drive.Driver(lambda lines: sent3.extend(lines), lambda: "", log3.append, ["level5 mark"],
                      drive.parse_opts([]))
    d3.s["l2"], d3.s["origin"], d3.s["fa"] = {"phase": "walk3", "z0": 0.0}, (0.0, 0.0, 0.0), 0.0
    toy = ToyWorld(drive, "")
    toy.level = 2
    for i, (place, gone) in enumerate((((-4.75, 4.75, 3.94), False), ((-1.5, 4.75, 3.94), False),
                                       ((5.0, 4.75, 3.94), True))):
        toy.pos = list(place)
        d3.sample(1000.0 + i, 3000 + 30 * i, toy.reads(), None)
        assert (d3.s["l2"]["phase"] == "done") == gone and ("level5 mark" in sent3) == gone, (place, sent3, log3)
    assert sent3[-1] == "level5 mark" and any("the ride has begun" in t for t in log3), (sent3, log3)


@check
def second_level_by_its_script():
    """With the option level2 at 0 every held line goes back to the script as the level begins."""
    drive, sent = load_drive(), []
    held = ["+1t stick left 0 0", "# drive: hand over volume 0", "+2t press a-button 4t"]
    d = drive.Driver(sent.extend, lambda: "600 stick left 0 1\n", lambda text: None, held, drive.parse_opts(["level2=0"]))
    d.begin_level2(1.0, 10, ORIGIN, AHEAD)
    assert d.s["l2"]["phase"] == "done" and not d.held and [l for l in sent if "mark" not in l] == held[::2], sent


@check
def second_level_look_tests():
    """The second level's look tests answered as they come: the script's pushes in seconds dropped before the first is
    made, a push up in script 61 and down in 62 while the start-up thread waits there, once in 60 ticks; and the first
    level's scene and the third's opening skipped."""
    drive = load_drive()
    with open(os.path.join(HERE, "scripts", "tutorial.txt")) as f:
        looks_script = script_copy.drive_cut(f.read())[0]
    look_line, after, look_second = level2.look_part(looks_script)
    assert look_second == 670.0
    menus_made = looks_script + "now mark\n+0 tap start-button\nnow mark\n+0 press a-button 4t\n"
    assert level2.look_part(menus_made) == (look_line, after, look_second), \
            "the driver's own menu lines taken for the script's"
    assert looks_script.split("\n")[look_line - 1].split()[1:3] == ["stick", "right"] and \
            after[0] == "+0 stick left 0 1"
    assert level2.look_part("30 press a-button 8\n") is None and all(l.startswith("+") for l in after), after

    def level2_at(made):
        sent, log = [], []
        d = drive.Driver(sent.extend, lambda: looks_script, log.append, ["+1t stick left 0 0"], drive.parse_opts([]))
        d.made_line = made
        d.second_level(300.0, 100, level2.VOLUMES, {}, ORIGIN, AHEAD, None)
        return d, sent, log

    def thread(*frames):
        return (0, [(0, 0, 76, 0, 0, [("script" if f[0] == "s" else "function", int(f[1:])) for f in frames])])
    d2, sent2, log2 = level2_at(look_line - 1)
    d2.level2(301.0, 110, {}, ORIGIN, AHEAD, thread("f0", "s68", "f0"))
    assert sent2 == ["+0 drop"] and d2.s["l2"]["phase"] == "looks", sent2
    at_ = 500
    for k, (script, up) in enumerate(((61, 1), (62, -1), (61, 1), (62, -1))):
        test_ = thread("f6", "f21", "f0", "s%d" % script, "f0", "s68", "f0")
        d2.level2(310.0, at_, {}, ORIGIN, AHEAD, test_)
        d2.level2(311.0, at_ + 59, {}, ORIGIN, AHEAD, test_)          # (not again before 60 ticks)
        assert sent2[1 + 2 * k:] == ["+0 stick right 0 %d" % up, "+%dt stick right 0 0" % (12 if k else 8)], sent2
        d2.level2(312.0, at_ + 70, {}, ORIGIN, AHEAD, thread("f0", "s68", "f0"))      # (between the tests: no push)
        at_ += 100
    d2.level2(313.0, at_, {}, ORIGIN, AHEAD, thread("f0", "s69", "f0"))
    assert len(sent2) == 9
    d2.level2(314.0, at_ + 9, {}, ORIGIN, (0.0, 1.0, 0.0), thread("f0", "f21", "f0", "s69", "f0"))
    assert abs(d2.s["fa"] - math.pi / 2) < 1e-6, "the start's frame not taken anew after the look tests"
    assert sent2[9:] == after and d2.s["l2"]["phase"] == "wait" and d2.s["l2"]["ticks"] == 177, d2.s["l2"]
    d2.level2(315.0, at_ + 20, {}, (0.6, 0.0, 0.0), AHEAD, None)
    assert d2.s["l2"]["moved_at"] == at_ + 20 and len(sent2) == 9 + len(after)
    # with the menus by their screens the driver's own lines, after these in the file, were made long before: the push's
    # second tells whether it is still to come
    for sec_, dropped in ((400.0, True), (669.0, False), (700.0, False)):
        d2, sent2, log2 = level2_at(look_line + 40)
        d2.o["menus"] = "new:easy"
        d2.level2(sec_, 110, {}, ORIGIN, AHEAD, thread("f0", "s68", "f0"))
        assert (sent2 == ["+0 drop"]) == dropped and bool(sent2) == dropped, (sec_, sent2)
    # the first level's scene and the third's opening scene are skipped by the A button, every 150 ticks, only with the
    # menus by their screens and never once the third level's play has begun
    for menus_, count_, more, presses in (("new:easy", 0, {"menus_done": True}, 2), ("new:easy", 0, {}, 0),
                                          ("", 0, {"menus_done": True}, 0),
                                          ("new:easy", 52, {"menus_done": True, "lvl": 300.0}, 2),
                                          ("new:easy", 7, {"menus_done": True}, 0),
                                          ("new:easy", 52, {"menus_done": True, "lvl": 300.0, "play": 310.0}, 0),
                                          ("new:easy", 52, {"menus_done": True, "lvl": 339.5}, 1)):
        sent2 = []
        d2 = drive.Driver(sent2.extend, lambda: looks_script, lambda text: None, [], drive.parse_opts([]))
        d2.o["menus"] = menus_
        d2.s.update(more)
        for sec_, tick_ in ((330.0, 30), (340.0, 70), (341.0, 100), (344.0, 200), (345.0, 230)):
            d2.first_scenes(sec_, tick_, count_, ORIGIN)
        assert sent2 == ["+0 press a-button 4t"] * presses, (menus_, count_, more, sent2)
    # a test that goes on is answered again; a script whose look pushes have begun, or a thread not read, is left
    # to its own pushes
    d2, sent2, log2 = level2_at(look_line - 1)
    for t_ in (500, 560):
        d2.level2(310.0, t_, {}, ORIGIN, AHEAD, thread("f6", "f21", "f0", "s61", "f0"))
    assert sent2.count("+0 stick right 0 1") == 2, sent2
    for made, threads_ in ((look_line, thread("f0", "s68", "f0")), (look_line - 1, None), (None, thread("f0", "s68"))):
        d2, sent2, log2 = level2_at(made)
        d2.level2(301.0, 110, {}, ORIGIN, AHEAD, threads_)
        assert not sent2 and d2.s["l2"]["phase"] == "wait", (made, sent2)


@check
def third_level_begins():
    """The next level's volumes read while the tick is still the level before's: the drop to its opening scene is not
    the play's start, the one at the scene's end is; a level read from its first ticks on has only the second."""
    drive = load_drive()
    for ticks, begins in (((7064, 7064, 1, 40, 6392, 3), 5), ((7064, 7066, 1, 40, 6392, 3), 5),
                          ((27, 60, 6401, 12), 3)):
        said = []
        opening = drive.Driver([].extend, lambda: "", said.append, ["x"], drive.parse_opts([]))
        for k, tick in enumerate(ticks):
            assert "play" not in opening.s, (ticks, k)
            opening.sample(10.0 + 2 * k, tick, {watches.VOLUMES: 52})
        assert opening.s.get("play") == 10.0 + 2 * begins and "the play begins (tick %d" % ticks[-1] in said[-1], said


@check
def third_level_begins_on_few_looks():
    """The third level's play begins after its opening scene however seldom the driver looks: by a tick that has gone
    back, or, where the looks are too far apart for that, once the A button was pressed and no scene has played for some
    seconds; never in the scene."""
    drive = load_drive()

    def begins(looks, way="shared"):
        """The first look, a second apart each, after which the play is on. looks: (tick, whether a scene plays)."""
        logs, sent = [], []
        d = drive.Driver(sent.append, lambda: "", logs.append, opts=drive.parse_opts(["menus=" + way]))
        d.memory, d.s["menus_done"] = lambda address, size: None, True
        d.play = lambda *more: None
        for n, (tick, scene) in enumerate(looks):
            d.sample(100.0 + n, tick, {watches.VOLUMES: level3.VOLUMES,
                                       watches.PLACE: struct.pack("<3f", 60.5, -9.2, 7.0), watches.SCENE: 0x100
                                       if scene else 0, watches.FACING: struct.pack("<3f", 1.0, 0.0, 0.0),
                                       watches.GAME_STATE: watches.CAMPAIGN_STATE})
            if "play" in d.s:
                return n, [l for lines in sent for l in lines if "a-button" in l]
        return None, [l for lines in sent for l in lines if "a-button" in l]
    # (seen to go back)
    n, pressed = begins([(10, True), (70, True), (95, True), (130, True), (20, False)])
    assert n == 4 and len(pressed) == 1, (n, pressed)
    # (gone back unseen: from 70 to 40, or looked at first when it was past 70 again)
    for rest in ([40 + 30 * k for k in range(12)], [80 + 30 * k for k in range(12)]):
        n, pressed = begins([(10, True), (40, True), (70, True)] + [(t, False) for t in rest])
        assert n is not None and 2 + level_changes.SCENE_OVER <= n <= 3 + level_changes.SCENE_OVER and \
                pressed, (n, pressed)
    # (the scene that goes on, a gap of two seconds in it, and a level that stands before its scene and
    # has not had the button yet)
    assert begins([(10 + 30 * k, True) for k in range(40)])[0] is None
    assert begins([(10 + 30 * k, k % 12 not in (5, 6)) for k in range(40)])[0] is None
    assert begins([(5 + k, False) for k in range(12)])[0] is None


@check
def third_level_ends():
    """After the level's end the driver only watches: the next level's ticks, begun again, are no set back. Its closing
    scene the A button skips, from 300 ticks on, every 150; not with skip=0."""
    drive = load_drive()
    logz, sentz = [], []
    dz = drive.Driver(sentz.extend, lambda: "", logz.append, [], drive.parse_opts([]))
    dz.s.update({"play": 1.0, "lvl": 0.5, "goal": level3.GOALS.index("end"), "passed": [("last", 9000)],
                 "max_tick": 9000})
    for sec_, tick_, count_ in ((10.0, 9100, 52), (11.0, 9200, 52), (12.0, 30, 52), (13.0, 60, 47), (14.0, 90, 47)):
        dz.sample(sec_, tick_, {watches.VOLUMES: count_})
    assert not sentz and level3.GOALS[dz.s["goal"]] == "end" and not any("set back" in l for l in logz), logz
    assert len([l for l in logz if "after the third level" in l]) == 3, logz
    # (but for its closing scene, which the A button skips: pressed from 300 ticks on, every 150; not with skip=0)
    for opts_, presses_ in (([], 2), (["skip=0"], 0)):
        sentz = []
        dz = drive.Driver(sentz.extend, lambda: "", logz.append, [], drive.parse_opts(opts_))
        dz.s.update({"play": 1.0, "lvl": 0.5, "goal": level3.GOALS.index("end"), "passed": [("last", 9000)],
                     "max_tick": 9000})
        for sec_, tick_, count_ in ((10.0, 9200, 52), (11.0, 9310, 52), (12.0, 9400, 52), (13.0, 9470, 52),
                                    (14.0, 30, 132)):
            dz.sample(sec_, tick_, {watches.VOLUMES: count_})
        assert sentz == ["+0 press a-button 4t"] * presses_, (opts_, sentz)


@check
def begins_from_a_kept_save():
    """The start's frame taken from two boxes wherever the level lies, the goals before the option's counted as passed,
    and no walk before the ticks run on from the save's."""
    drive = load_drive()
    rs, turn, shift = kept_save_reads()
    fr_o, fr_a = level3.start_frame(rs)
    assert math.dist(fr_o, shift) < 1e-4 and abs(fr_a - turn) < 1e-6, (fr_o, fr_a)
    assert level3.start_frame({}) is None
    d6, sent6, log6 = [], [], []
    d6 = drive.Driver(sent6.extend, lambda: "", log6.append, [], drive.parse_opts(["resume=2"]))
    for sec_, tick_, place_ in ((1.0, 0, None), (2.0, 5, None), (3.0, 18700, (31.0, -12.0, 5.0)),
                                (4.0, 18712, (31.0, -12.0, 5.0))):
        assert "play" not in d6.s
        reads_ = dict(rs) if place_ is None else dict(rs, **{watches.PLACE: struct.pack("<3f", *place_)})
        d6.sample(sec_, tick_, reads_)
    assert d6.s["play"] == 4.0 and level3.GOALS[d6.s["goal"]] == 2 and len(d6.s["passed"]) == d6.s["goal"], d6.s
    assert all(abs(v) < 1e-3 for v in d6.frame((31.0, -12.0, 5.0))) and "from a kept save, at goal 2" in log6[-1], log6
    assert not sent6


@check
def saves_and_goes_on():
    """The state saved before a goal and gone on from: the pause's presses 60 ticks after the way is open, the menus'
    once the level is gone, no walk until the save's ticks run on, and once a run."""
    drive = load_drive()
    work, (rs, _, _) = scratch(), kept_save_reads()
    sv, slog = [], []
    d8 = drive.Driver(sv.extend, lambda: "", slog.append, [], drive.parse_opts(["save_at=2", "resume=2"]))
    r8 = dict(rs, **{watches.PLACE: struct.pack("<3f", 31.0, -12.0, 5.0)})
    for sec_, tick_ in ((1.0, 18700), (2.0, 18712), (3.0, 18724)):
        d8.sample(sec_, tick_, r8)
    assert not any("start-button" in l for l in sv), sv
    del sv[:]
    d8.sample(5.0, 18790, r8)
    assert sv == ["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"] + list(saves.QUIT_LINES), sv
    assert all("t " not in l.split(" ", 1)[0] + " " for l in sv), "the pause's presses are timed in seconds"
    del sv[:]
    for k in range(4):
        d8.sample(20.0 + k, 18790, r8)              # the pause: the level is there, no ticks
    assert not sv and d8.s["saving"]["phase"] == "quit"
    for k in range(5):
        d8.sample(40.0 + k, None, {watches.VOLUMES: None})
    assert sv == list(saves.AGAIN_LINES) and "lvl" in d8.s and "play" in d8.s, (sv, slog)
    del sv[:]
    for sec_, tick_ in ((90.0, 0), (91.0, 4), (92.0, 18700)):
        d8.sample(sec_, tick_, r8)
        assert d8.s["saving"]["phase"] == "load" and not sv, (sec_, sv, d8.s["saving"])
    d8.sample(93.0, 18711, r8)
    assert "saving" not in d8.s and any("the save goes on (tick 18711, left at 18790)" in t_ for t_ in slog), slog
    assert level3.GOALS[d8.s["goal"]] == 2 and len(d8.s["passed"]) == d8.s["goal"], d8.s
    for k in range(20):
        d8.sample(95.0 + k, 18720 + 12 * k, r8)
    assert not any("start-button" in l for l in sv), sv
    # no save with the game's last checkpoint long ago: it waits for one, at the next goals too
    sv2, slog2 = [], []
    d8b = drive.Driver(sv2.extend, lambda: "", slog2.append, [], drive.parse_opts(["save_at=2", "resume=2"]))
    old8 = dict(r8, **{watches.CHECKPOINT: 11000})
    for sec_, tick_ in ((1.0, 18700), (2.0, 18712), (3.0, 18724), (5.0, 18790), (6.0, 18802)):
        d8b.sample(sec_, tick_, old8)
    assert not any("start-button" in l for l in sv2), sv2
    assert sum("no save before goal 2 yet: the game's last checkpoint is of tick 11000" in t_
               for t_ in slog2) == 1, slog2
    d8b.sample(7.0, 18814, dict(r8, **{watches.CHECKPOINT: 18806}))
    assert sv2[-1] == saves.QUIT_LINES[-1] and d8b.s["saving"]["phase"] == "quit", sv2
    assert any("the game's checkpoint is of tick 18806" in t_ for t_ in slog2), slog2
    # a file named save-now in the run's folder asks for a save of the next checkpoint (or, with "at once" in it, of the
    # last one, however old), and is taken away
    d8.folder = work
    open(os.path.join(work, "save-now"), "w").close()
    was8 = len(sv)
    d8.sample(119.0, 18990, dict(r8, **{watches.CHECKPOINT: 18990 - saves.SAVE_AGE - 40}))
    assert not any("start-button" in l for l in sv[was8:]) and os.path.exists(os.path.join(work, "save-now")), sv[was8:]
    with open(os.path.join(work, "save-now"), "w") as f:
        f.write("at once\n")
    d8.sample(120.0, 19000, dict(r8, **{watches.CHECKPOINT: 18990 - saves.SAVE_AGE - 40}))
    assert sv[-1] == saves.QUIT_LINES[-1] and d8.s["saving"]["phase"] == "quit", sv
    assert not os.path.exists(os.path.join(work, "save-now"))
    # a pause that did not open: closed and the walk taken up after 90 seconds
    del sv[:]
    d8.s["saving"] = {"phase": "quit", "at": 200.0, "out": 0, "tries": 1}
    d8.sample(291.0, 19000, r8)
    assert "saving" not in d8.s and "+0 tap b-button" in sv, sv


@check
def set_back_stand():
    """The first set back to a save stands only until the shield is full, a later one 300 ticks at the least, and a
    shield falling under 0.7 ends the stand. After lives lost at once there is none, and a fight from farther off."""
    drive = load_drive()
    logr = []
    dr2 = drive.Driver(lambda l: None, lambda: "", logr.append, [], drive.parse_opts([]))
    dr2.s.update(origin=ORIGIN, fa=0.0, fw_seen=AHEAD)
    dr2.s["vit_now"], dr2.s["restored"] = (1.0, 1.0, 1.0, 1.0), {"tick": 5000, "n": 1}
    assert not dr2.restored(1.0, 5001, (0.0, 0.0, 0.0)) and "restored" not in dr2.s
    dr2.s["vit_now"], dr2.s["restored"] = (1.0, 1.0, 1.0, 0.8), {"tick": 5000, "n": 1}
    assert dr2.restored(1.0, 5001, (0.0, 0.0, 0.0)) and dr2.restored(1.0, 5599, (0.0, 0.0, 0.0))
    assert not dr2.restored(1.0, 5600, (0.0, 0.0, 0.0))
    dr2.s["vit_now"], dr2.s["restored"] = (1.0, 1.0, 1.0, 1.0), {"tick": 5000, "n": 3}
    assert dr2.restored(1.0, 5001, (0.0, 0.0, 0.0)) and dr2.restored(1.0, 5299, (0.0, 0.0, 0.0))
    assert not dr2.restored(1.0, 5300, (0.0, 0.0, 0.0))
    dr2.s["restored"] = {"tick": 5000, "n": 3}
    assert dr2.restored(1.0, 5001, (0.0, 0.0, 0.0))
    dr2.s["vit_now"] = (1.0, 1.0, 1.0, 0.6)
    assert not dr2.restored(1.0, 5050, (0.0, 0.0, 0.0)) and "falling" in logr[-1]
    # lives lost quickly one after the other at one save: from the third on no stand, and a fight from farther off,
    # before the first hit; every fourth by the old rule
    foe = [(3, 95, 3, (11.0, 0.0, 0.0), 2, 2.0)]
    for quick, old_rule in ((0, True), (1, True), (2, False), (3, False), (4, False), (5, True), (6, False)):
        dr3 = drive.Driver(lambda l: None, lambda: "", lambda text: None, [], drive.parse_opts([]))
        dr3.s.update(origin=(0.0, 0.0, 0.0), fa=0.0, vit_now=(1.0, 1.0, 1.0, 1.0),
                     restored={"tick": 5000, "n": 9}, quick=quick, goal=level3.GOALS.index(31), actors=foe, team=1,
                     fw_seen=(1.0, 0.0, 0.0))
        assert dr3.fight(1.0, 5005, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0)) != old_rule, quick
        dr3.s.pop("fight")
        assert dr3.restored(1.0, 5010, (0.0, 0.0, 0.0)) == old_rule, quick
    # (a life counts by its length: play() with a tick far below the highest seen)
    dr3.s.update(play=0.0, passed=[], goal=0, moved_once=True, fa_settled=True, fixed=None)
    for before_, tick_, want_ in ((9000, 5000, 0), (5300, 5001, 1), (5250, 5000, 2), (5900, 5002, 0), (5100, 5000, 1)):
        dr3.s["max_tick"] = before_
        dr3.play(10.0, tick_, {}, None, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
        assert dr3.s["quick"] == want_, (before_, tick_, dr3.s["quick"])


@check
def set_back_turns_the_view():
    """After the second set back to one save the view turns to where the one stood that hit the unit, then the walk goes
    on; the first set back does not wait for it."""
    drive = load_drive()
    for n_, turns_ in ((1, False), (2, True)):
        logq, sentq = [], []
        dq = drive.Driver(sentq.extend, lambda: "", logq.append, [], drive.parse_opts([]))
        dq.s.update({"origin": (0.0, 0.0, 0.0), "fa": 0.0, "vit_now": (1.0, 1.0, 1.0, 1.0), "fw_seen": AHEAD,
                     "hit_by": (0.0, 5.0, 0.0), "restored": {"tick": 5000, "n": n_}})
        assert dq.restored(1.0, 5400, ORIGIN) == turns_, (n_, sentq)
        assert any("stick right -" in l for l in sentq) == turns_, sentq
        dq.s["fw_seen"] = (0.0, 1.0, 0.0)
        assert dq.restored(1.0, 5500, ORIGIN) is False and "restored" not in dq.s, dq.s


@check
def actors_are_read():
    """Those in use with a unit, by squad and team, the nearest to the log; a hit is any drop of the shield,
    and of the body with the shield gone; and what an enemy sees of the unit, its references walked to the one
    whose object is the unit."""
    drive = load_drive()
    loga = []
    da = drive.Driver(lambda l: None, lambda: "", loga.append, [], drive.parse_opts([]))
    ra = {watches.TEAM: 1}
    for i, (salt, squad, team, place) in enumerate(((0x8001, 60, 3, (4.0, 3.0, 1.0)), (0, 61, 2, (1.0, 0.0, 0.0)),
                                                    (0x8003, 61, 2, (0.0, -2.0, 0.0)))):
        sp = watches.actor_specs(i)
        ra[sp[0]], ra[sp[2]], ra[sp[4]], ra[sp[3]] = salt, 0x40000 | squad, team, struct.pack("<3f", *place)
    da.actors(1.0, 300, ra, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
    got = da.s["actors"]
    assert [(a[0], a[1], a[2]) for a in got] == [(0, 60, 3), (2, 61, 2)] and da.s["team"] == 1, got
    assert "2 read (own team 1; by team 2: 1, 3: 1)" in loga[-1] and "squad 61 team 2 2.0 away at -90 degrees" in \
        loga[-1] and "squad 60 team 3 5.1 away at +37 degrees, +1.0 high" in loga[-1], loga
    assert all(w in drive.WATCHES for i in range(watches.ACTORS_WATCHED) for w in watches.actor_specs(i))
    # (a hit is any drop of the shield, and of the body with the shield gone; a rising shield is none)
    for k, (body_, shield_, hit_) in enumerate((
            (1.0, 0.25, False), (1.0, 0.24, True), (1.0, 0.0, True), (0.99, 0.0, True),
                                                (0.99, 0.0, False), (1.0, 0.3, False))):
        da.s["vit_now"] = (30.0, 70.0, body_, shield_)
        da.actors(1.1, 400 + 10 * k, ra, (0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
        assert (da.s.get("hit_at") == 400 + 10 * k) == hit_, k
    rf = {watches.UNIT_INDEX: 0xe1230007 - (1 << 32)}
    rf.update((w, 0xe2000010 + k) for k, w in enumerate(w for w in watches.sight_specs(4) if w.startswith("p4r")))
    for k, (what, state) in enumerate(((0xe1000003, 0x02000003), (0xe1230007, 0x01000003), (0xffffffff, 0))):
        rf["g_prop_references->0x44->0x20+[p4r%d&0xffff]*60" % k] = what
        rf["g_prop_references->0x44->0x24+[p4r%d&0xffff]*60" % k] = state
    assert watches.sight(rf, 4) == 1 and watches.sight(rf, 5) is None and watches.sight({}, 4) is None
    rf["g_prop_references->0x44->0x24+[p4r1&0xffff]*60"] = 0x00000003
    assert watches.sight(rf, 4) == 0
    # (a chain that ends without the unit: the actor knows nothing of it; one that begins at none: of nothing)
    rf[watches.sight_specs(4)[3]] = 0xffffffff
    assert watches.sight(rf, 4) == -1
    rf[watches.sight_specs(4)[0]] = 0xffffffff
    assert watches.sight(rf, 4) == -1
    rf[watches.UNIT_INDEX] = 0xffffffff
    assert watches.sight(rf, 4) is None
    assert all(w in drive.WATCHES for w in watches.sight_specs(0) + watches.sight_specs(watches.ACTORS_WATCHED - 1))
    assert all(w.split("=")[-1] in " ".join(watches.sight_specs(4)) for w in rf if "p4r" in w)


@check
def lines_count_from_now():
    """In a run every batch of lines begins with a mark of its own, at the moment it is read, so that it does not wait
    for the batch before it."""
    du, sentu, logu = fighter([], face=-1)
    du.send(["+0 drop"])
    du.pid = 1
    du.send(["+0 stick left 0 1", "+66t stick left 0 0"])
    du.send(["+0 drop", "+0 down right-trigger"])
    du.send(["+30t press a-button 4t"])
    du.send(["level5 mark"])
    assert sentu == ["+0 drop", "now mark", "+0 stick left 0 1", "+66t stick left 0 0", "now mark", "+0 drop",
                     "+0 down right-trigger", "now mark", "+30t press a-button 4t", "level5 mark"], sentu
