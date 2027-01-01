"""Check how the driver takes over a script, starts and ends levels, saves and resumes play.
Start with two_levels_walked for a run through two simulated levels. The separate checks cover
the driver's parts and options, the second level's controls, the third level's scenes and saves,
and recovery after a return to a checkpoint. The last checks cover actor and volume readings
and when the runtime starts each batch of commands."""
import math
import os
import re
import struct

from driver import geometry, level_changes, objects, saves, watches
from driver.enemies import Actor
from driver.levels import level2, level3, level4
from driver.watches import Vitality
from harness import script_copy
from linker.scripts import Thread
from tests.common import (AHEAD, HERE, ORIGIN, a_driver, at_third_level_end, box_reads, check, fighter,
                          framed, in_world, kept_save_reads, load_drive, pool_handle, scratch)
from tests.worlds import ToyWorld, read_memory_range


@check
def one_part_one_name():
    """The driver is one class out of many parts. Check that its base classes share no names.
    Ignore names beginning with two underscores."""
    driver, owners = load_drive().Driver, {}
    for part in driver.__mro__[1:-1]:
        for name in vars(part):
            if not name.startswith("__"):
                assert name not in owners, "%s is in %s and in %s" % (name, owners[name], part.__name__)
                owners[name] = part.__name__


# a made-up script in the shape of tutorial.txt from its walk test on: the second level's steps with their three
# hand-overs, then a push and a stop in the third level
KEPT = """825     stick left 0 -1     # the second level: a step back
+10t    stick left 0 0
+20t    stick left 1 0      # right, past the box
+60t    stick left 0 0
{over} volume 5 (the toy's)
+5t     stick left 1 0      # replaced by the driver
+18t    stick left 0 0
{back}
+30t    stick left 0 0      # held, then given back
{over} volume 0 (the toy's lift)
+20t    stick left 0 1      # replaced by the driver's walk into volume 0
{back}
+40t    stick left 0 0      # the second part held
{over} volume 3 (the toy's floor above)
+30t    stick left 0 -1     # replaced by the driver's walk into volume 3
{back}
level5 mark
+300t   stick left 0 1      # the next level's own step
+40t    stick left 0 0
""".format(over=script_copy.HAND_OVER, back=script_copy.GIVEN_BACK)


@check
def script_handed_over():
    """The kept script up to the first hand-over is the run's own; of the rest the driver holds the lines that it does
    not replace, with the marks of the later hand-overs."""
    first, held, replaced = script_copy.drive_cut(KEPT)
    assert first.endswith("+60t    stick left 0 0\n") and script_copy.HAND_OVER not in first, first
    assert replaced == 4 and "replaced by" not in first + "\n".join(held), (replaced, held)
    assert [k for k, l in enumerate(held) if l.startswith(script_copy.HAND_OVER)] == [1, 3], held
    assert "volume 0" in held[1] and "volume 3" in held[3] and held[4] == "level5 mark" and len(held) == 7, held
    assert level2.step_ticks(first) == (825.0, 90, True) and level3.level5_ticks(KEPT) == 340


class ToyPlay:
    """The driver through the made-up second and third level: what it sent, its log, and the world after it."""

    def __init__(self):
        followed = os.path.join(scratch(), "toy-followed.txt")
        first, self.held, _ = script_copy.drive_cut(KEPT)
        with open(followed, "w") as f:
            f.write(first)
        self.sent, logs, drive = [], [], load_drive()

        def script():
            with open(followed) as f:
                return f.read()

        def send(lines):
            self.sent.extend(lines)
            with open(followed, "a") as f:
                f.write("".join(l + "\n" for l in lines))
        self.driver = drive.Driver(send, script, logs.append, self.held, drive.parse_opts(["cell=1.0", "hints=0"]))
        self.world = ToyWorld(followed)
        done = self.world.run(self.driver, 1500)
        self.log = "".join(logs)
        assert done, "the walk did not reach the waits' end:\n" + "\n".join(self.log.splitlines()[-40:])


@check
def two_levels_walked():
    """Through the second level's three hand-overs, each part given back inside its volume, and up to the last wait of
    the third in order."""
    toy = ToyPlay()
    world, log = toy.world, toy.log
    assert world.given_back_T is not None and world.inside5_at_give_back and world.inside0_at_give_back and \
        world.inside3_at_give_back, log[-3000:]
    for words in ("inside volume 5", "the held lines (1) given back", "the next hand-over: volume 0",
                  "the next hand-over: volume 3", "the lift is up", "the runtime made line",
                  "the held lines (3) given back to the script: inside volume 3", "standing on the ramp",
                  "to the door from"):
        assert words in log, (words, log[-3000:])
    passed = [g for g, _ in toy.driver.s["passed"]]
    assert passed == [27, 28, "device", 12, 13, 7, 8, 9, 10, 0, 15, 45, 16, 46, 2, 43, 42, 17, 41, 40, 39,
                      18, 24, 19, 20, 32, 34, 35, 4, 29, 21, 31, 26, 22], passed
    assert world.in13_early == 0, "inside volume 13 before global 37 read 0"
    odd = [l for l in toy.sent if l != "+0 drop" and l not in toy.held and not re.match(
        r"^\+\d+t? (stick left -?\d\.\d{3} -?\d\.\d{3}|stick left 0 0|stick left 0 1|press right-trigger 150t|"
        r"stick right -?\d\.\d{3} -?\d\.\d{3}|stick right 0 0)$", l)]
    assert not odd, odd[:8]
    # the view on the floor in the stand on the ramp, and level again at its end; turned the way the walk goes from
    # goal 46 on only
    assert re.search(r"the view tilted from 0 to -\d+ ", log) and re.search(r"tilted from -\d+ to .* \(wanted 0\)", log)
    turns = [l for l in toy.sent if l.startswith("+0 stick right") and not l.endswith(" 0 0")]
    assert len(turns) >= 5 and "the view turned" not in log[:log.index("goal 16 done")], (len(turns), log[-2000:])


@check
def watches_and_options():
    """Checks that the driver requests selected watches, requests none twice and parses its options correctly."""
    drive = load_drive()
    for spec in (watches.PLACE, watches.FACING, watches.VOLUMES, watches.DEVICE_VALUE, watches.VITALITY,
                 watches.global_spec(37), watches.global_spec(36), watches.TEAM, watches.device_specs(445).position,
                 watches.device_specs(446).position):
        assert spec in drive.WATCHES, spec
    assert len(set(drive.WATCHES)) == len(drive.WATCHES)
    assert watches.PLACE == "g_object_headers->0x44->8+[unit&0xffff]*12->0x64:float3"
    other, actor = watches.other_specs(4), watches.actor_specs(1)
    assert other.facing == watches.object_spec("unit4") + "0x18c:float3"
    assert other.seat == watches.object_spec("unit4") + "0x1fc:2"
    assert actor.team == watches.object_spec("ac1") + "0x138:2"
    assert actor.vitality == watches.object_spec("ac1") + "0xe4:float4"
    device = watches.object_spec("dv445")
    assert watches.device_specs(445).place == device + "0x64:float3"
    assert watches.parked_specs(445)[1:] == (device + "0x64:float3", device + "0x70:float3")
    assert watches.middle_specs(445).middle == device + "0x30:float3"
    assert watches.weapon_specs(0).handle == "wp0=" + watches.UNIT + "0x218"
    assert watches.weapon_specs(3).handle == "wp3=" + watches.UNIT + "0x224"
    assert watches.weapon_specs(3).rounds == "g_object_headers->0x44->8+[wp3&0xffff]*12->0x22a"
    assert other.ride_on == "g_object_headers->0x44->8+[ride4&0xffff]*12->0x14"
    assert actor.unit == "ac1=g_actors->0x44->0x8a0"
    assert watches.first_known(1) == "g_actors->0x44->0x8e0"
    assert watches.switch_spec(11) == "g_scenario->0x134->0x9a:6"
    assert watches.global_spec(37) == "g_hs_global_values->0x44->0x2214:2"
    assert watches.global_spec(72) == "g_hs_global_values->0x44->0x232c:2"
    assert watches.global_spec(72) not in drive.WATCHES
    o = drive.parse_opts(["fight_near=5", "charge=2", "avoid=1,2,3/4,5,6", "hints=0"])
    assert o["fight_near"] == 5.0 and o["charge"] == 2 and o["avoid"] == ((1, 2, 3), (4, 5, 6))


# ---- the second level


def in_level2(phase, held=(), **more):
    """Return a driver at the given phase of the second level, its commands and its log.
    Its starting position is the world origin and its starting direction is zero radians."""
    drive, sent, logs = load_drive(), [], []
    d = drive.Driver(sent.extend, lambda: "", logs.append, list(held), drive.parse_opts([]))
    d.s.update(origin=ORIGIN, start_facing=0.0, l2=dict(more, phase=phase))
    return d, sent, logs


def toy_level2():
    """The made-up second level by itself."""
    return ToyWorld("")


@check
def second_level_over_early():
    """The second level ended before the driver's part: every held part goes back at once, without the marks."""
    held = script_copy.drive_cut(KEPT)[1]
    d, sent, _ = in_level2("wait", held)
    d.sample(900.0, 5, {watches.VOLUMES: level3.VOLUMES}, None)
    assert sent == [l for l in held if not l.startswith("#")] and not d.held, sent


@check
def second_level_control():
    """A unit that something holds beside the control's box goes back and round into it, a push at each place."""
    d, _, _ = in_level2("walk", ["x"], walks=1)
    middle, at, aims = (0.0, -5.14), (-0.03, -4.52, 0.0), []
    reads = box_reads({5: ((middle[0] - 0.6, middle[1] - 0.6, -1.0), (1.2, 1.2, 2.0))})
    d.s["pending"] = {"t0": 0, "n": 5, "from": at, "why": "volume 5"}
    for k in range(3):
        d.level2(1.0 + k, 100 * (k + 1), reads, at, AHEAD)
        aims.append(tuple(round(x, 2) for x in d.s["pending"]["target"][:2]))
        at = aims[-1] + (0.0,)
    assert aims == [level2.CONTROL_ROUND[0], level2.CONTROL_ROUND[1], middle], aims


@check
def second_level_pushes():
    """The control and lift use the same rounding but cap their final pushes at different lengths."""
    for distance, control, lift in ((0.8, 10, 10), (4.0, 40, 30)):
        volume = geometry.level_box((distance - 0.5, -0.5, -0.5), (1.0, 1.0, 1.0))
        d, _, _ = in_level2("walk", walks=0)
        d.to_device(1.0, 100, volume, ORIGIN, AHEAD)
        assert d.s["pending"]["n"] == control
        d, _, _ = in_level2("walk0")
        d.approach = lambda *_: True
        d.onto_lift(1.0, 100, volume, ORIGIN, AHEAD)
        assert d.s["pending"]["n"] == lift


@check
def second_level_push_ends():
    """Wait eight ticks after a push at the control or lift. Only the control logs how far the unit moved."""
    volume = geometry.level_box((-0.5, -0.5, -0.5), (1.0, 1.0, 1.0))
    for phase in ("walk", "walk0"):
        d, sent, logs = in_level2(phase, walks=1)
        d.approach = lambda *_: True
        d.s["inside_since"] = 100
        push = d.s["pending"] = {"t0": 100, "n": 5, "from": (0.5, 0.0, 0.0), "why": "volume 5"}
        walk = d.to_device if phase == "walk" else d.onto_lift
        walk(1.0, 112, volume, ORIGIN, AHEAD)
        assert d.s["pending"] is push and not sent and not logs
        walk(2.0, 113, volume, ORIGIN, AHEAD)
        assert "pending" not in d.s and not sent
        assert any("volume 5 ended" in line and "moved 0.50" in line for line in logs) == (phase == "walk")


@check
def second_level_start_frame():
    """Refresh the starting position and facing until 30 seconds before the last command timed in absolute seconds."""
    d, _, _ = in_level2("wait", ["+1t mark"])
    d.script = lambda: "50 stick left 0 1"
    d.begin_level2(1.0, 1, ORIGIN, AHEAD)
    assert d.s["origin"] == ORIGIN and d.s["start_facing"] == 0.0
    settled = (0.1, 0.2, 0.3)
    assert not d.script_has_run(19.0, 570, settled, (0.0, 1.0, 0.0))
    assert not d.script_has_run(20.0, 600, ORIGIN, AHEAD)
    assert d.s["origin"] == settled and d.s["start_facing"] == math.pi / 2


@check
def second_level_presses_left_over():
    """Before script 72 the driver waits for the given-back presses. When it sees script 72 again
    at least 20 ticks later, it drops any still due. The walk to volume 0 also waits for the unit to be still."""
    toy = toy_level2()
    for script, dropped in ((70, False), (72, True)):
        d, sent, _ = in_level2("wait0", until_line=50, still=0, last0=None)
        d.s["l2_script"], d.made_line = script, 10
        for k in range(4):
            d.level2(1000.0 + k, 3000 + 12 * k, toy.reads(), tuple(toy.pos), AHEAD)
        assert ("+0 drop" in sent) == dropped == (d.s["l2"]["phase"] == "walk0"), (script, sent)


@check
def second_level_waits_for_stillness():
    """At the control only horizontal movement counts. On the lift a height change over 0.02 restarts the wait too."""
    d, sent, _ = in_level2("wait0", until_line=50, still=0)
    d.s["l2_script"] = 72
    assert d.lines_are_made(100, ORIGIN) is None
    for tick in range(101, 105):
        assert d.lines_are_made(tick, (0.0, 0.0, tick - 100.0)) is None
    assert d.lines_are_made(105, ORIGIN) == "script 72 and the unit still for five samples"
    d.made_line = 50
    assert d.lines_are_made(106, ORIGIN) == "the runtime made line 50 of 50"
    d.made_line = 49
    assert d.lines_are_made(120, AHEAD) is None and "+0 drop" in sent
    d.made_line = 50
    assert d.lines_are_made(121, AHEAD) == "script 72: the rest of them dropped"

    d, _, _ = in_level2("wait3", z0=0.0, still=0)
    volume = geometry.level_box(ORIGIN, (1.0, 1.0, 1.0))
    for tick, (z, still) in enumerate(((0.0, 0), (0.02, 1), (3.5, 0), (3.5, 1), (3.6, 0), (3.6, 1), (3.6, 2))):
        d.off_lift(1.0, tick, volume, (0.0, 0.0, z), AHEAD)
        assert d.s["l2"]["still"] == still
        assert d.s["l2"]["phase"] == ("walk3" if still == 2 else "wait3")


@check
def second_level_wait_limit():
    """Time out and give the script back only after more than 6,000 ticks, even if the wait began at tick zero."""
    volume = geometry.level_box(ORIGIN, (1.0, 1.0, 1.0))
    for phase, reason in (("walk0", "not inside volume 0 after 6,000 ticks"),
                          ("wait3", "no lift 6,000 ticks after volume 0"),
                          ("walk3", "not inside volume 3 after 6,000 ticks")):
        d, sent, logs = in_level2(phase, ["level5 mark"], z0=0.0, still=0)
        d.approach = lambda *_: False
        walk = d.onto_lift if phase == "walk0" else d.off_lift
        for tick in (0, 6000, 6001):
            walk(1.0, tick, volume, ORIGIN, AHEAD)
            assert sent == (["level5 mark"] if tick == 6001 else [])
        assert reason + " (at " + d.where(ORIGIN) + ")" in logs[-1]


@check
def second_level_carried_off():
    """Inside volume 3 for a sample, then carried off by the car: the held lines go back at once, not before."""
    d, sent, logs = in_level2("walk3", ["level5 mark"], z0=0.0)
    toy = toy_level2()
    for k, (x, gone) in enumerate(((-4.75, False), (-1.5, False), (5.0, True))):
        toy.pos = [x, 4.75, 3.94]
        d.sample(1000.0 + k, 3000 + 30 * k, toy.reads(), None)
        assert (d.s["l2"]["phase"] == "done") == gone == ("level5 mark" in sent), (x, sent, logs)
    assert sent[-1] == "level5 mark" and any("the ride has begun" in l for l in logs), (sent, logs)


@check
def second_level_by_its_script():
    """With the option level2 at 0 every held part goes back to the script without the hand-over marks as the level begins."""
    drive, sent = load_drive(), []
    held = ["+1t stick left 0 0", "# drive: hand over volume 0", "+2t press a-button 4t"]
    d = drive.Driver(sent.extend, lambda: "600 stick left 0 1\n", lambda text: None, held,
                     drive.parse_opts(["level2=0"]))
    d.begin_level2(1.0, 10, ORIGIN, AHEAD)
    assert d.s["l2"]["phase"] == "done" and not d.held and [l for l in sent if "mark" not in l] == held[::2], sent


def tutorial():
    """tutorial.txt up to its first hand-over."""
    with open(os.path.join(HERE, "scripts", "tutorial.txt")) as f:
        return script_copy.drive_cut(f.read())[0]


def at_the_looks(made=0, menus=""):
    """Return the driver and the commands it sends as the second level's look tests begin.
    made sets the highest reported line number relative to the script's first look command.
    Zero means the line before that command. One means the command itself.
    None means the runtime reports no line number."""
    drive, sent, text = load_drive(), [], tutorial()
    d = drive.Driver(sent.extend, lambda: text, lambda text: None, ["+1t stick left 0 0"], drive.parse_opts([]))
    d.made_line, d.o["menus"] = None if made is None else level2.look_part(text)[0] - 1 + made, menus
    d.second_level(300.0, 100, level2.VOLUMES, {}, ORIGIN, AHEAD, None)
    return d, sent


def running(*frames):
    """A look at the level's scripts: one thread, its frames the innermost first (s61 for script 61, f0 for a
    function)."""
    calls = [("script" if f[0] == "s" else "function", int(f[1:])) for f in frames]
    return 0, [Thread(0, 0, level2.START_UP, 0, 0, calls)]


WAIT_CALL = "f%d" % level2.WAIT_FUNCTION
WALK_CALL = "s%d" % level2.WALK_TEST
BETWEEN = running("f0", "s68", "f0")
UP = running("f6", WAIT_CALL, "f0", "s%d" % level2.LOOK_UP, "f0")
DOWN = running("f6", WAIT_CALL, "f0", "s%d" % level2.LOOK_DOWN, "f0")
ENTERING_WALK = running("f0", WALK_CALL, "f0")
WAITING_IN_WALK = running("f0", WAIT_CALL, "f0", WALK_CALL, "f0")


@check
def look_part_of_the_script():
    """Where the script's own look pushes begin, and the lines after them; the driver's own menu lines are not taken for
    the script's."""
    text = tutorial()
    line, after, second = level2.look_part(text)
    assert second == 670.0 and text.split("\n")[line - 1].split()[1:3] == ["stick", "right"], line
    assert after[0] == "+0 stick left 0 1" and all(l.startswith("+") for l in after), after
    assert level2.look_part(text + "now mark\n+0 tap start-button\nnow mark\n+0 press a-button 4t\n") == (
        line, after, second)
    assert level2.look_part("30 press a-button 8\n") is None
    assert level2.look_part("") is None
    looks = "# look\n\n0 stick right 0 1\n2.5 stick right 0 -1\n"
    assert level2.look_part(looks) is None
    assert level2.look_part(looks + "3 stick left 0 1 # walk\n\n+4t stick left 0 0\nnow mark\n4 press y-button 4t") == (
        3, ["+0 stick left 0 1", "+4t stick left 0 0"], 0.0)


@check
def looks_answered_as_they_come():
    """The script's pushes in seconds are dropped before the first is made; a push up while the start-up thread waits in
    script 61 and down in 62, and none between the tests."""
    d, sent = at_the_looks()
    d.level2(301.0, 110, {}, ORIGIN, AHEAD, BETWEEN)
    assert sent == ["+0 drop"] and d.s["l2"]["phase"] == "looks", sent
    for k, (test, up) in enumerate(((UP, 1), (DOWN, -1), (UP, 1), (DOWN, -1))):
        del sent[:]
        d.level2(310.0, 500 + 100 * k, {}, ORIGIN, AHEAD, test)
        assert sent == ["+0 stick right 0 %d" % up, "+%dt stick right 0 0" % (12 if k else 8)], sent
        d.level2(312.0, 570 + 100 * k, {}, ORIGIN, AHEAD, BETWEEN)
        assert len(sent) == 2, sent


@check
def look_answered_again():
    """A test that goes on is answered again, not before 60 ticks."""
    d, sent = at_the_looks()
    for tick, pushes in ((500, 1), (559, 1), (560, 2)):
        d.level2(310.0, tick, {}, ORIGIN, AHEAD, UP)
        assert sent.count("+0 stick right 0 1") == pushes, (tick, sent)


@check
def looks_over():
    """After the look tests the start's frame is taken again, and the script's later lines are given back."""
    d, sent = at_the_looks()
    d.level2(301.0, 110, {}, ORIGIN, AHEAD, BETWEEN)
    d.level2(310.0, 800, {}, ORIGIN, AHEAD, DOWN)
    del sent[:]
    d.level2(313.0, 900, {}, ORIGIN, AHEAD, ENTERING_WALK)
    assert not sent, sent
    d.level2(314.0, 909, {}, ORIGIN, (0.0, 1.0, 0.0), WAITING_IN_WALK)
    assert abs(d.s["start_facing"] - math.pi / 2) < 1e-6 and sent == level2.look_part(tutorial())[1], sent
    assert d.s["l2"]["phase"] == "wait" and d.s["l2"]["ticks"] == 177, d.s["l2"]
    n = len(sent)
    d.level2(315.0, 920, {}, (0.6, 0.0, 0.0), AHEAD, None)
    assert d.s["l2"]["moved_at"] == 920 and len(sent) == n, d.s["l2"]


@check
def looks_left_to_the_script():
    """Check when the driver leaves the look tests to the script.
    The driver needs running threads and a line number to take over. Normally once the first push's
    line is reached it leaves the tests alone. Screen menu commands can run early from later lines,
    so with screen menus it can still take over more than two seconds before the push is due."""
    for made, threads in ((1, BETWEEN), (0, None), (None, BETWEEN)):
        d, sent = at_the_looks(made)
        d.level2(301.0, 110, {}, ORIGIN, AHEAD, threads)
        assert not sent and d.s["l2"]["phase"] == "wait", (made, sent)
    for second, dropped in ((400.0, True), (669.0, False), (700.0, False)):
        d, sent = at_the_looks(41, "new:easy")
        d.level2(second, 110, {}, ORIGIN, AHEAD, BETWEEN)
        assert sent == ["+0 drop"] * dropped, (second, sent)


@check
def opening_scenes_skipped():
    """With skipping and screen menus enabled, check the A presses to skip the first and third levels'
    opening scenes. On an advancing clock they are at least 150 ticks apart and stop when play begins."""
    drive = load_drive()
    for menus, count, more, presses in (
            ("new:easy", 0, {"menus_done": True}, 2), ("new:easy", 0, {}, 0), ("", 0, {"menus_done": True}, 0),
            ("new:easy", level3.VOLUMES, {"menus_done": True, "level_seen_at": 300.0}, 2),
            ("new:easy", level2.VOLUMES, {"menus_done": True}, 0),
            ("new:easy", level3.VOLUMES, {"menus_done": True, "level_seen_at": 300.0, "play": 310.0}, 0),
            ("new:easy", level3.VOLUMES, {"menus_done": True, "level_seen_at": 339.5}, 1)):
        sent = []
        d = drive.Driver(sent.extend, tutorial, lambda text: None, [], drive.parse_opts([]))
        d.o["menus"] = menus
        d.s.update(more)
        for second, tick in ((330.0, 30), (340.0, 70), (341.0, 100), (344.0, 200), (345.0, 230)):
            d.first_scenes(second, tick, count, ORIGIN)
        assert sent == ["+0 press a-button 4t"] * presses, (menus, count, more, sent)


# ---- the third level, and saves


@check
def third_level_begins():
    """Check that play starts when the tick count drops at the end of the opening scene.
    The driver can see the new level's volumes while the clock still shows the previous level's tick.
    In that case it also sees a drop when the scene starts. If it first reads the new level's own
    ticks, it sees only the drop at the end."""
    drive = load_drive()
    for ticks, begins in (((7064, 7064, 1, 40, 6392, 3), 5), ((7064, 7066, 1, 40, 6392, 3), 5),
                          ((27, 60, 6401, 12), 3)):
        said = []
        opening = drive.Driver([].extend, lambda: "", said.append, ["x"], drive.parse_opts([]))
        for k, tick in enumerate(ticks):
            assert "play" not in opening.s, (ticks, k)
            opening.sample(10.0 + 2 * k, tick, {watches.VOLUMES: level3.VOLUMES})
        assert opening.s.get("play") == 10.0 + 2 * begins and "the play begins (tick %d" % ticks[-1] in said[-1], said


@check
def third_level_begins_on_few_looks():
    """Check how the driver detects the end of the third level's opening scene with few samples.
    A tick drop of more than 50 can start play even if the scene flag is set. After the A press, the driver
    can also start play after four seconds without a scene and at least three samples without one.
    The level list (resume=27) begins it in the same way."""
    def begins(looks, **options):
        """Return the first sample in play (or None) and the A-button commands sent through that sample.
        Each (tick, scene playing) pair is one second after the previous pair."""
        d, sent, _ = a_driver(["menus=shared"] + ["%s=%s" % option for option in options.items()])
        d.memory, d.s["menus_done"] = lambda address, size: None, True
        d.play = lambda *more: None
        first_play_sample = None
        for n, (tick, scene) in enumerate(looks):
            d.sample(100.0 + n, tick, {watches.VOLUMES: level3.VOLUMES,
                                       watches.PLACE: struct.pack("<3f", 60.5, -9.2, 7.0), watches.SCENE: 0x100
                                       if scene else 0, watches.FACING: struct.pack("<3f", 1.0, 0.0, 0.0),
                                       watches.GAME_STATE: watches.CAMPAIGN_STATE})
            if "play" in d.s:
                first_play_sample = n
                break
        return first_play_sample, [line for line in sent if "a-button" in line]

    # (seen to go back)
    for more in ({}, {"resume": 27}):
        n, pressed = begins([(10, True), (70, True), (95, True), (130, True), (20, False)], **more)
        assert n == 4 and len(pressed) == 1, (more, n, pressed)
    # (gone back too little to tell, from 70 to 40, or looked at first when it was past 70 again)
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
    """After the level's end the driver watches for the next level's play: its ticks, begun again, are no set back.
    Unless skip=0, the driver presses A while the third level is still loaded, from 300 to just under
    9,000 ticks after the last goal. It waits at least 150 ticks between presses as the clock advances.
    Before that: a unit at the end of the way to the last fight is noted as off the lift."""
    # At the route end in the rotated frame, off_lift records the previous goal tick.
    d, _, _ = fighter([])
    framed(d).s.update(goal=level3.GOALS.index("last"), passed=[(22, 8000)])
    target = in_world(d, level3.WAYS["last"][-1])
    d.last_group(9.0, 8100, target, AHEAD)
    assert d.s["off_lift"] == 8000

    third = level3.VOLUMES
    dz, sent, logs = at_third_level_end()
    for sec, tick, count in ((10.0, 9100, third), (11.0, 9200, third), (12.0, 30, third),
                             (13.0, 60, 47), (14.0, 90, 47)):
        dz.sample(sec, tick, {watches.VOLUMES: count})
    assert not sent and level3.GOALS[dz.s["goal"]] == "end" and not any("set back" in l for l in logs), logs
    assert len([l for l in logs if "after the third level" in l]) == 3, logs
    # Check the closing scene with skipping on and off.
    for opts, presses in (([], 2), (["skip=0"], 0)):
        dz, sent, _ = at_third_level_end(opts)
        for sec, tick, count in ((10.0, 9200, third), (11.0, 9310, third), (12.0, 9400, third), (13.0, 9470, third),
                                 (14.0, 30, level4.VOLUMES)):
            dz.sample(sec, tick, {watches.VOLUMES: count})
        assert sent == ["+0 press a-button 4t"] * presses, (opts, sent)


@check
def begins_from_a_kept_save():
    """Check how the driver resumes the third level from a saved game.
    It finds the starting position and direction from two boxes wherever the level lies.
    It counts all goals before the one named by resume as passed.
    It waits to walk until the game clock advances from the saved tick."""
    rs, turn, shift = kept_save_reads()
    fr_o, fr_a = level3.start_frame(rs)
    assert math.dist(fr_o, shift) < 1e-4 and abs(fr_a - turn) < 1e-6, (fr_o, fr_a)
    assert level3.start_frame({}) is None
    d, sent, logs = a_driver(["resume=2"])
    for sec, tick, place in ((1.0, 0, None), (2.0, 5, None), (3.0, 18700, (31.0, -12.0, 5.0)),
                                (4.0, 18712, (31.0, -12.0, 5.0))):
        assert "play" not in d.s
        reads = dict(rs) if place is None else dict(rs, **{watches.PLACE: struct.pack("<3f", *place)})
        d.sample(sec, tick, reads)
    assert d.s["play"] == 4.0 and level3.GOALS[d.s["goal"]] == 2 and len(d.s["passed"]) == d.s["goal"], d.s
    assert all(abs(v) < 1e-3 for v in d.frame((31.0, -12.0, 5.0))) and "from a kept save, at goal 2" in logs[-1], logs
    assert not sent


class KeptSave:
    """A run from a kept save of the third level, at a goal, that is to save there: what it sends, and its log."""

    def __init__(self, checkpoint=None, goal=2):
        self.d, self.sent, self.logs = a_driver(["save_at=%s" % goal, "resume=%s" % goal])
        self.reads = dict(kept_save_reads()[0], **{watches.PLACE: struct.pack("<3f", 31.0, -12.0, 5.0)})
        self.checkpoint = checkpoint

    def look(self, second, tick, checkpoint=None):
        """A look: the lines it sent."""
        at = checkpoint or self.checkpoint
        before = len(self.sent)
        self.d.sample(second, tick, dict(self.reads, **({watches.CHECKPOINT: at} if at else {})))
        return self.sent[before:]

    def play(self, looks):
        """These looks, (second, tick): what they sent."""
        return [l for second, tick in looks for l in self.look(second, tick)]

    def said(self, words):
        return sum(words in l for l in self.logs)


BEFORE_IT = ((1.0, 18700), (2.0, 18712), (3.0, 18724))              # the looks until the way is open


@check
def saves_and_goes_on():
    """Check that the driver saves once before a goal and resumes play from that save.
    It waits at least 60 ticks after the way opens to send the pause commands. Three samples without
    a loaded level trigger the menu commands. It needs a position and two nearby advancing ticks to resume."""
    w = KeptSave()
    assert not any("start-button" in l for l in w.play(BEFORE_IT)), w.sent
    assert w.look(5.0, 18790) == ["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", *saves.QUIT_LINES], w.sent
    assert not any(l.split()[0].endswith("t") for l in saves.QUIT_LINES), "the pause's presses are timed in seconds"
    # The tick stays at 18790 during the pause. Then the volume count is unreadable.
    assert not w.play((20.0 + k, 18790) for k in range(4)) and w.d.s["saving"]["phase"] == "quit"
    n = len(w.sent)
    for k in range(5):
        w.d.sample(40.0 + k, None, {watches.VOLUMES: None})
    assert w.sent[n:] == list(saves.AGAIN_LINES) and "level_seen_at" in w.d.s and "play" in w.d.s, w.logs
    for second, tick in ((90.0, 0), (91.0, 4), (92.0, 18700)):
        assert not w.look(second, tick) and w.d.s["saving"]["phase"] == "load", (second, w.sent)
    w.look(93.0, 18711)
    assert "saving" not in w.d.s and w.said("the save goes on (tick 18711, left at 18790)"), w.logs
    assert level3.GOALS[w.d.s["goal"]] == 2 and len(w.d.s["passed"]) == w.d.s["goal"], w.d.s
    assert not any("start-button" in l for l in w.play((95.0 + k, 18720 + 12 * k) for k in range(20))), w.sent


@check
def saves_before_a_wait():
    """A goal that is a wait, not a volume, is saved before as well."""
    w = KeptSave(goal="last")
    w.play(BEFORE_IT)
    assert w.look(5.0, 18790)[-1] == saves.QUIT_LINES[-1] and w.said("saving and quitting before goal last"), w.logs


@check
def save_waits_for_a_checkpoint():
    """With an old checkpoint the driver waits for a recent one through at most two more goals."""
    w = KeptSave(checkpoint=11000)
    sent = w.play(BEFORE_IT + ((5.0, 18790), (6.0, 18802)))
    assert not any("start-button" in l for l in sent), sent
    assert w.said("no save before goal 2 yet: the game's last checkpoint is of tick 11000") == 1, w.logs
    assert w.look(7.0, 18814, checkpoint=18806)[-1] == saves.QUIT_LINES[-1], w.sent
    assert w.d.s["saving"]["phase"] == "quit" and w.said("the game's checkpoint is of tick 18806"), w.logs


@check
def save_asked_for():
    """A file named save-now in the run's folder asks for a save of a recent checkpoint, or, with "at once" in it, of
    the last one, however old, and is taken away."""
    w = KeptSave(checkpoint=11000)
    w.d.folder, ask = scratch(), os.path.join(scratch(), "save-now")
    w.play(BEFORE_IT)
    with open(ask, "w"):
        pass
    assert not any("start-button" in l for l in w.look(119.0, 18990)) and os.path.exists(ask), w.sent
    with open(ask, "w") as f:
        f.write("at once\n")
    assert w.look(120.0, 19000)[-1] == saves.QUIT_LINES[-1] and w.d.s["saving"]["phase"] == "quit", w.sent
    assert not os.path.exists(ask)


@check
def pause_that_did_not_open():
    """Check that the driver presses B and resumes the walk if still in the level after 90 seconds."""
    w = KeptSave()
    w.play(BEFORE_IT)
    w.d.s.update(saved_for=[2], saving={"phase": "quit", "at": 200.0, "out": 0, "tries": 1})
    assert "+0 tap b-button" in w.look(291.0, 19000) and "saving" not in w.d.s, w.sent


# ---- after a set back


def set_back(n, shield, **more):
    """Return the driver, commands and log after the nth return to the save at tick 5000."""
    d, sent, logs = a_driver()
    d.s.update(origin=ORIGIN, start_facing=0.0, facing=AHEAD, vitality=Vitality(1.0, 1.0, 1.0, shield),
               restored={"tick": 5000, "n": n}, **more)
    return d, sent, logs


@check
def set_back_stand():
    """Check how long the driver waits for the shield after a return to a save.
    On the first return it waits up to 600 ticks for the shield to reach 0.99. On later returns it normally
    waits at least 300 ticks. The wait ends early if the shield falls below 0.7 and drops by more
    than 0.02 from its highest reading during the wait. A low starting value alone does not end it."""
    for n, shield, stands in ((1, 1.0, {5001: False}), (1, 0.8, {5001: True, 5599: True, 5600: False}),
                              (1, 0.5, {5001: True, 5002: True, 5599: True, 5600: False}),
                              (3, 1.0, {5001: True, 5299: True, 5300: False})):
        d, _, _ = set_back(n, shield)
        for tick, stand in stands.items():
            assert d.restored(1.0, tick, ORIGIN) == stand, (n, shield, tick)
        assert "restored" not in d.s
    d, _, logs = set_back(3, 1.0)
    assert d.restored(1.0, 5001, ORIGIN)
    d.s["vitality"] = Vitality(1.0, 1.0, 1.0, 0.6)
    assert not d.restored(1.0, 5050, ORIGIN) and "falling" in logs[-1], logs
    # (a unit that runs for it does not stand there before; with a low shield it does, and its run's time begins after that)
    for shield, stood in ((0.7, 5001), (0.4, 5600)):
        d, _, _ = set_back(3, shield, rush=5000)
        assert next(t for t in range(5001, 5700) if not d.restored(1.0, t, ORIGIN)) == stood and "restored" not in d.s
        assert d.s["rush"] == (stood if shield < 0.6 else 5000), (shield, d.s["rush"])


@check
def marks_of_the_lost_stretch():
    """Check which records the driver keeps when it returns to a checkpoint.
    It remembers weapons it visits before the checkpoint. It forgets later visits so it can try those
    weapons again. It also forgets which rim points the unit fails to reach after the checkpoint."""
    d, _, _ = a_driver()
    before, since = (1.0, 0.0, 0.0), (2.0, 0.0, 0.0)
    d.s.update(max_tick=6000, passed=[], goal=0, arms={before: 4900, since: 5040}, rims_held={-0.5: 5050},
               weapons_tried=[(before, 4950), (since, 5100)])
    d.set_back(1.0, 5000, ORIGIN)
    assert d.s["arms"] == {before: 4900} and d.s["weapons_tried"] == [(before, 4950)] and not d.s["rims_held"], d.s


@check
def set_back_in_somebodys_view():
    """Check how the driver responds to repeated short lives at one checkpoint.
    After two in a row it skips the minimum wait and fights from farther away before the first hit.
    On the fifth short life and every fourth one after that, it waits again and uses the usual fighting range."""
    for quick, old_rule in ((0, True), (1, True), (2, False), (3, False), (4, False), (5, True), (6, False)):
        d, _, _ = set_back(9, 1.0, quick=quick, goal=level3.GOALS.index(31), team=1,
                           actors=[Actor(3, 95, 3, (11.0, 0.0, 0.0), 2, 2.0)])
        assert d.fight(1.0, 5005, ORIGIN, AHEAD) != old_rule, quick
        d.s.pop("fight")
        assert d.restored(1.0, 5010, ORIGIN) == old_rule, quick


@check
def quick_lives_counted():
    """A life counts as quick on a repeat return to a checkpoint if the highest tick seen is less than
    400 ticks above the tick the game returns to."""
    d, _, _ = set_back(9, 1.0, quick=6, play=0.0, passed=[], goal=0, moved_once=True,
                       start_facing_settled=True, fixed=None)
    for highest, tick, quick in ((9000, 5000, 0), (5300, 5001, 1), (5250, 5000, 2), (5900, 5002, 0), (5100, 5000, 1)):
        d.s["max_tick"] = highest
        d.play(10.0, tick, {}, None, ORIGIN, AHEAD)
        assert d.s["quick"] == quick, (highest, tick, d.s["quick"])


@check
def set_back_turns_the_view():
    """After the second set back to one save the view turns toward the suspected attacker's recorded position.
    Then the walk goes on. The first set back does not wait for the turn."""
    for n, turns in ((1, False), (2, True)):
        d, sent, _ = set_back(n, 1.0, hit_by=(0.0, 5.0, 0.0))
        assert d.restored(1.0, 5400, ORIGIN) == turns, (n, sent)
        assert any("stick right -" in l for l in sent) == turns, sent
        d.s["facing"] = (0.0, 1.0, 0.0)
        assert d.restored(1.0, 5500, ORIGIN) is False and "restored" not in d.s, d.s


# ---- a volume's wait, what the driver reads of the game, and the times of its lines


@check
def volume_wait_takes_precedence():
    """A script can end a wait early or extend it. Other goals rely on the time spent inside."""
    for goal, elapsed, script, passed in ((15, 1, "f1", True), (15, 10, "f33,f21,f0", False),
                                          (27, 119, None, False), (27, 120, None, True)):
        d, _, _ = fighter([])
        d.s.update(goal=level3.GOALS.index(goal), inside_since=100, passed=[], threads={341: script})
        d.stands_inside(10.0, 100 + elapsed, ORIGIN, goal)
        assert bool(d.s["passed"]) == passed, (goal, elapsed, script)


@check
def actors_are_read():
    """Checks which actors the driver reads, how it logs the nearest ones and how it detects a hit.
    The driver records each actor's squad and team and counts a drop in shield or body beyond the hit threshold."""
    d, _, logs = a_driver()
    ra = {watches.TEAM: 1}
    for i, (salt, squad, team, place) in enumerate(((0x8001, 60, 3, (4.0, 3.0, 1.0)), (0, 61, 2, (1.0, 0.0, 0.0)),
                                                    (0x8003, 61, 2, (0.0, -2.0, 0.0)))):
        sp = watches.actor_specs(i)
        ra[sp.used], ra[sp.squad], ra[sp.team], ra[sp.place] = salt, 0x40000 | squad, team, struct.pack("<3f", *place)
    d.actors(300, ra, ORIGIN, AHEAD)
    got = d.s["actors"]
    assert [(a.record, a.squad, a.team) for a in got] == [(0, 60, 3), (2, 61, 2)] and d.s["team"] == 1, got
    assert "2 read (own team 1; by team 2: 1, 3: 1)" in logs[-1] and "squad 61 team 2 2.0 away at -90 degrees" in \
        logs[-1] and "squad 60 team 3 5.1 away at +37 degrees, +1.0 high" in logs[-1], logs
    assert all(w in watches.WATCHES for i in range(watches.ACTORS_WATCHED) for w in watches.actor_specs(i))
    # (one that sits in something has its own place counted from there: its middle in the world counts)
    pool, record, salt, slot, seated = 0x1000, 0x5000, 0xe100, 2, bytearray(objects.WORLD_MIDDLE + objects.POSITION_SIZE)
    struct.pack_into("<I", seated, objects.PARENT, 0xe2000007)
    struct.pack_into("<3f", seated, objects.WORLD_MIDDLE, 20.0, 0.0, 2.0)
    entry = objects.POOL_HEADER.pack(salt, 1, objects.UNIT, 0, record)
    parts = {pool + objects.POOL_HEADER.size * slot: entry, record: bytes(seated)}
    d.memory = lambda at, size: read_memory_range(parts.items(), at, size)
    ra.update({watches.POOL: pool, watches.actor_specs(0).unit: pool_handle(salt, slot)})
    d.actors(300, ra, ORIGIN, AHEAD)
    assert [(a.rides, a.place[:2]) for a in d.s["actors"]] == [(True, (20.0, 0.0)), (False, (0.0, -2.0))], d.s["actors"]
    rider = d.s["actors"][0]
    assert 1.5 < rider.place[2] < 2.0 and d.foes(ORIGIN, 30.0) == [rider], rider
    assert not d.to_hunt(ORIGIN, 30.0), "nobody goes on foot to one in a vehicle"
    del ra[watches.actor_specs(0).unit]
    # (a hit is a drop of more than 0.002 of the shield or body; a rising shield alone is none)
    for k, (body, shield, hit) in enumerate((
            (1.0, 0.25, False), (1.0, 0.24, True), (1.0, 0.0, True), (0.99, 0.0, True),
            (0.99, 0.0, False), (1.0, 0.3, False))):
        d.s["vitality"] = Vitality(30.0, 70.0, body, shield)
        d.actors(400 + 10 * k, ra, ORIGIN, AHEAD)
        assert (d.s.get("hit_at") == 400 + 10 * k) == hit, k


class Memory:
    """The running game's memory at these addresses, and how often it was read."""

    def __init__(self, **parts):
        self.parts, self.reads = parts, 0

    def __call__(self, address, size):
        self.reads += 1
        raw = self.parts.get("at%x" % address)
        return bytes(raw[:size]) if raw is not None and size <= len(raw) else None


@check
def sights_are_read():
    """Check how the driver reads each actor's sight of the unit in one memory read, however long the chains.
    Each actor has a chain of records for objects it knows about. A chain that ends without the unit
    gives -1. A chain that loops or points outside the list before reaching the unit leaves the actor
    out of the result."""
    record_size, object_offset = 60, 0x20
    drive, known = load_drive(), bytearray(record_size * 40)
    d = drive.Driver(lambda lines: None, lambda: "", lambda text: None)
    for n, what, sees, after in [(k, 0xe1000100 + k, 3, k + 1) for k in range(30)] + [
            (30, 0xe1230007, 2, 31), (31, 5, 1, 0xffff), (32, 5, 1, 32), (33, 5, 1, 90), (34, 0xe1230007, 0, 0xffff)]:
        struct.pack_into("<I3xB4xI", known, record_size * n + object_offset, what, sees, 0xe2000000 | after)
    d.memory = Memory(at5000=known)
    reads = {watches.UNIT_INDEX: 0xe1230007 - (1 << 32), watches.KNOWN: 0x5000, watches.KNOWN_HIGH_WATER: 40}
    firsts = {0: 0, 1: 31, 2: 0xffff, 3: 32, 4: 33, 5: 34, 6: None}
    reads.update((watches.first_known(i), None if first is None else 0xe2000000 | first)
                 for i, first in firsts.items())
    sights = d.sights(reads)
    assert sights == {0: 2, 1: -1, 2: -1, 5: 0} and d.memory.reads == 1, sights
    assert not d.sights({}) and not d.sights(dict(reads, **{watches.UNIT_INDEX: 0xffffffff}))
    assert all(w in drive.WATCHES for w in reads)


@check
def partial_script_frames():
    """A bad frame leaves the earlier thread's reading intact. The next sample can still report its end."""
    d, _, logs = a_driver()
    first = Thread(0, 0, 337, 0, 0, [("function", 33)])
    second = Thread(1, 0, 338, 0, 0, [("", 1)])
    d.threads(100, (100, [first, second]), ORIGIN)
    assert d.thread(337) == "f33" and d.thread(338) is None, logs
    d.threads(101, (101, [second._replace(frames=[("value",)])]), ORIGIN)
    assert d.thread(337) is None and d.thread(338) == "v", logs
    assert logs[-1] == "drive: t101 script 337 has ended\n", logs


@check
def device_readings():
    """Keep the position only with a known place. Report position before power, even if one is missing."""
    d, _, logs = a_driver()
    specs = watches.device_specs(445)
    reads = {specs.place: struct.pack("<3f", *ORIGIN), specs.power: 0.25, specs.position: struct.pack("<f", 0.75)}
    d.devices(100, reads, ORIGIN)
    assert d.device(445) == 0.75 and logs[-1] == "drive: t100: device 445 position 0.75 power 0.25\n", logs
    del reads[specs.position]
    d.devices(101, reads, ORIGIN)
    assert d.device(445) is None and logs[-1] == "drive: t101: device 445 position - power 0.25\n", logs
    d.devices(102, {specs.position: 1.0}, ORIGIN)
    assert d.device(445) is None and len(logs) == 3, logs


@check
def volumes_are_read():
    """Every trigger volume's box and kill number, in one read; the reads as they were where there is no level."""
    record_size, box_offset, kill_offset = 0x44, 0xc, 0x40
    drive, records = load_drive(), bytearray(record_size * 143)
    d = drive.Driver(lambda lines: None, lambda: "", lambda text: None)
    last = record_size * 142
    struct.pack_into("<12f", records, last + box_offset, 1, 0, 0, 0, 0, 1, 5, 6, 7, 2, 3, 4)
    struct.pack_into("<H", records, last + kill_offset, 9)
    d.memory = Memory(at7000=records)
    reads = {watches.VOLUMES: 143, watches.VOLUME_RECORDS: 0x7000}
    got = d.with_volumes(reads)
    assert geometry.box(got, 142)[3:] == ((5.0, 6.0, 7.0), (2.0, 3.0, 4.0)) and got[watches.kill_spec(142)] == 9
    assert d.memory.reads == 1 and geometry.box(got, 141) is None and len(reads) == 2, len(reads)
    for other in ({}, dict(reads, **{watches.VOLUMES: 1 << 20}), dict(reads, **{watches.VOLUME_RECORDS: 0})):
        assert d.with_volumes(other) is other, other
    assert all(w in drive.WATCHES for w in reads) and len(drive.WATCHES) < 600, len(drive.WATCHES)


@check
def lines_count_from_now():
    """In a run each batch starting with "+" gets a mark of its own, at the moment it is read, so that
    it does not wait for the batch before it."""
    d, sent, logs = fighter([], face=-1)
    d.send(["+0 drop"])
    d.pid = 1
    d.send(["+0 stick left 0 1", "+66t stick left 0 0"])
    d.s.update(trigger=True, newest_tick=33)
    d.send(["+0 drop", "+0 down right-trigger"])
    assert d.s["trigger"] and d.s["trigger_line_at"] == 33
    d.send(["+0 drop"])
    assert not d.s["trigger"]
    d.send(["+30t press a-button 4t"])
    d.send(["level5 mark"])
    assert sent == ["+0 drop", "now mark", "+0 stick left 0 1", "+66t stick left 0 0", "now mark", "+0 drop",
                    "+0 down right-trigger", "now mark", "+0 drop", "+0 up right-trigger",
                    "now mark", "+30t press a-button 4t", "level5 mark"], sent


@check
def loaded_level_readings():
    """level_loaded needs an integer count of at least 41 volumes. After a load the driver also needs
    a position, a tick above 200 and a second tick 1 to 299 ticks later."""
    assert [saves.level_loaded(n) for n in (None, 40, 41.0, 41)] == [False, False, False, True]
    for pos, prev, tick in ((None, 201, 202), (ORIGIN, None, 202), (ORIGIN, 201, None),
                            (ORIGIN, 200, 201), (ORIGIN, 201, 201), (ORIGIN, 201, 501)):
        assert not level_changes.ready_after_load(pos, prev, tick)
    assert level_changes.ready_after_load(ORIGIN, 201, 500)


@check
def first_goal_in_status():
    """Status distinguishes the first goal from a run that has yet to start."""
    d, _, logs = a_driver()
    d.status(0, None, None, None)
    assert " goal -;" in logs[-1]
    d.s["goal"] = 0
    d.status(30, 501, 41, ORIGIN)
    assert " goal %s;" % level3.GOALS[0] in logs[-1]


@check
def clock_offset_history():
    """Drop the oldest offset after 200 readings and keep the first reported time for each recent line."""
    d, _, _ = a_driver()
    for i in range(201):
        d.steps_made(2 * i, [(i, i)])
    offsets = list(range(1, 201))
    expected_offset = offsets[10]  # The first 5% of the 200 sorted readings are skipped.
    assert d.s["clock_offsets"] == offsets and d.s["clock_offset"] == expected_offset
    assert sorted(d.s["made"]) == list(range(141, 201))
    d.steps_made(500, [(200, 400)])
    assert d.s["made"][200] == 200 + expected_offset
