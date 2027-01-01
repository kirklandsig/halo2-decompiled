"""Provides helpers for running run.py, loading the driver and simulating game state.
Importing this module clears the drive and executable settings.

Start with check to register a test, scratch for its files and capture to run run.py.
Use load_drive to load a fresh driver module or a_driver to get a driver with its
commands and log. Waits tests how the driver handles goals in levels 6 and 7."""
import contextlib
import importlib.util
import io
import math
import os
import struct
import tempfile

import run
from driver import geometry, look, options, watches
from driver.levels import level3
from driver.watches import Vitality
from harness import PLAY as HERE, ROOT, launch, pad_script


CHECKS = []
SCRATCH = []                # this check's scratch folder, once one is made (each check has its own process)
ORIGIN, AHEAD = (0.0, 0.0, 0.0), (1.0, 0.0, 0.0)            # where a made-up unit stands, and the way it looks
SECOND = watches.other_specs(2)     # what is read of the second player
WALK_STEP = 0.26                    # distance on foot at full stick in the four ticks between samples
AVAILABLE_SEAT = 5                  # one of other_player.OFFERED in the low two bytes, seat 0 in the third
NO_SEAT = 0xffff                    # the seat number read on foot
NINTH_LEVEL_VOLUMES = 112           # the number of trigger volumes identifies the level
# boxes no walk of a check comes to
FAR_BOX = geometry.level_box((30.0, 30.0, -1.0), (2.0, 2.0, 2.0))
FAR_BOX_2 = geometry.level_box((22.0, -44.0, -7.0), (3.0, 3.0, 2.0))
# a rule for the look stick with a straight curve and no ramp: a deflection V past the dead zone, from 0 to 1,
# turns the view at V times 100 degrees a second. No deflection reaches the threshold of 2.0, so no turn speeds up
EVEN_LOOK = look.Look([0.0, 1.0], 2.0, ((0.0, 1.0), (0.0, 1.0)), (100.0, 100.0))


def walk_of(x, y):
    """Return the movement (right, forward) for a stick position (x, y), relative to the view.
    Remove each axis's dead zone to get the direction. Add the dead zone back to the length so a straight
    push beyond the dead zone keeps its original strength. The runtime rejects either axis outside [-1, 1]."""
    assert all(abs(float(v)) <= 1.0 for v in (x, y)), (x, y)
    past = [math.copysign(max(0.0, abs(float(v)) - look.DEAD), float(v)) for v in (x, y)]
    long = math.hypot(*past)
    return tuple(v / long * (look.DEAD + long) for v in past) if long else (0.0, 0.0)


for _name in list(os.environ):
    if _name.startswith("HALO2_PORT_DRIVE_") or _name == launch.XBE_SETTING:
        del os.environ[_name]


def check(fn):
    """Marks a function as one of the checks that test.py runs."""
    CHECKS.append(fn)
    return fn


class Skip(Exception):
    """Raised by a check that cannot be made here, with the reason."""


def scratch():
    """Return this check's folder for its files, made at the first call. one_check in test.py deletes it."""
    if not SCRATCH:
        base = os.path.join(ROOT, "build", "play")
        os.makedirs(base, exist_ok=True)
        SCRATCH.append(tempfile.mkdtemp(prefix="test-", dir=base))
    return SCRATCH[0]


def capture(argv):
    """Call run.main(argv) and return (exit code, captured standard output)."""
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        code = run.main(argv)
    return code, out.getvalue()


def refused(words, *said):
    """Check that run.py refuses these words, and that its message holds each of the texts in said."""
    try:
        run.main(words)
    except SystemExit as e:
        assert all(w in str(e) for w in said), e
        return
    raise AssertionError("taken: %s" % " ".join(words))


def check_rejected(parse, inputs, errors=ValueError, message="taken: %r"):
    """Require the parser to raise one of the expected errors for each invalid input."""
    for bad in inputs:
        try:
            parse(bad)
        except errors:
            continue
        raise AssertionError(message % (bad,))


def check_bad_options(words, errors=ValueError, message="taken: %s"):
    """Check each bad driver option separately so an earlier failure cannot hide a later one."""
    check_rejected(lambda word: options.parse_opts([word]), words, errors, message)


def script_text(name):
    """Read a gamepad script from port/play/scripts by name without the .txt suffix."""
    with open(os.path.join(pad_script.SCRIPTS, name + ".txt"), encoding="ascii") as f:
        return f.read()


def scripts():
    names = sorted(n for n in os.listdir(pad_script.SCRIPTS) if n.endswith(".txt"))
    assert names, "port/play/scripts has no script"
    return [os.path.join(pad_script.SCRIPTS, n) for n in names]


def write_bmp(path, width, height, pixel):
    """Write a 32-bit bitmap picture with rows from the bottom up. pixel(x, y) gives (red, green,
    blue) for row y from the top. The pixels begin at byte 54, after a file header of 14 bytes and a picture header of
    40. Set each pixel's fourth byte to 255 and the resolution to 2835 pixels a meter, or 72 an inch."""
    rows = []
    for y in range(height - 1, -1, -1):
        row = bytearray()
        for x in range(width):
            r, g, b = pixel(x, y)
            row += bytes((b, g, r, 0xff))
        rows.append(bytes(row))
    body = b"".join(rows)
    head = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54) + struct.pack(
        "<IiiHHIIiiII", 40, width, height, 1, 32, 0, len(body), 2835, 2835, 0, 0)
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(head + body)
    os.replace(tmp, path)


def line(text, prefix):
    """The dry run's line that starts with PREFIX, without it."""
    found = [x[len(prefix):] for x in text.splitlines() if x.startswith(prefix)]
    assert len(found) == 1, (prefix, text)
    return found[0]


# ---- the driver


def load_drive():
    """Load a fresh copy of drive.py as link.py does. Give each new driver EVEN_LOOK so it can turn the
    view without reading the game's look settings."""
    spec = importlib.util.spec_from_file_location("play_drive_test", os.path.join(HERE, "drive.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    begin = mod.Driver.__init__

    def with_rule(self, *words, **named):
        begin(self, *words, **named)
        self.look = EVEN_LOOK
    mod.Driver.__init__ = with_rule
    return mod


def pool_handle(salt, slot):
    """Combine a pool entry's salt (the high half of a handle) with its slot number."""
    return (salt << 16) | slot


def a_driver(opts=()):
    """(a driver with these options, what it sends, its log)."""
    sent, logs = [], []
    return load_drive().Driver(sent.extend, lambda: "", logs.append, [], options.parse_opts(list(opts))), sent, logs


def driver_at_goal(goal, tick=100):
    """Start a level at this goal and return the driver, its commands and its log."""
    d, sent, logs = a_driver()
    d.begin_level(1.0, tick, ORIGIN, goal, "a check")
    return d, sent, logs


def at_third_level_end(opts=(), tick=9000, **more):
    """Return (a driver, what it sends, its log) at the closing scene of level 3, the last fight passed at tick 9000.
    tick is the highest game tick the driver has seen."""
    d, sent, logs = a_driver(opts)
    d.s.update(play=1.0, level_seen_at=0.5, goal=level3.GOALS.index("end"), passed=[("last", 9000)],
               max_tick=tick, **more)
    return d, sent, logs


def fighter(actors, **opts):
    """A driver in the third level's first goal with these actors read, what it sends, and its log."""
    d, sent, log = a_driver("%s=%s" % option for option in opts.items())
    d.s.update(origin=ORIGIN, start_facing=0.0, team=1, actors=actors, goal=0)
    return d, sent, log


def framed(d):
    """The driver with the third level's own start frame, turned by -57.5 degrees."""
    d.s.update({"origin": (60.49, -9.18, 7.01), "start_facing": math.radians(-57.5)})
    return d


def in_world(d, q):
    """Convert a position relative to the driver's starting position and facing to world coordinates."""
    return d.unframe(q) + (q[2] + d.s["origin"][2],)


def look_pushes(sent):
    """The pushes of the look stick among the lines, as (side, up)."""
    return [tuple(map(float, line.split()[3:5])) for line in sent if " stick right " in line and not line.endswith(" 0 0")]


def facing(side, up=0.0):
    """The way a unit looks, so many degrees round and up."""
    yaw, pitch = math.radians(side), math.radians(up)
    horizontal = math.cos(pitch)
    return math.cos(yaw) * horizontal, math.sin(yaw) * horizontal, math.sin(pitch)


def player_reads(place, faces=AHEAD, specs=SECOND, unit=5):
    """Return a player's unit number, position and facing under that player's watch names.
    The default 5 is arbitrary. A unit number of -1 means no unit."""
    return {specs.index: unit, specs.place: struct.pack("<3f", *place), specs.facing: struct.pack("<3f", *faces)}


def box_reads(volumes):
    """Convert {volume number: (corner, size)} to watch readings for boxes aligned with the world axes."""
    return {watches.box_spec(n, field): struct.pack("<3f", *v) for n, (corner, size) in volumes.items()
            for field, v in zip(watches.BOX_FIELDS, ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), corner, size))}


def kept_save_reads():
    """Simulate a save with level 3 rotated and translated. Return (watch readings, rotation in radians,
    translation) so the test can check the start frame the driver recovers."""
    turn, shift = 0.7, (31.0, -12.0, 5.0)
    rs = {watches.VOLUMES: level3.VOLUMES, watches.FACING: struct.pack("<3f", 1.0, 0.0, 0.0)}
    volumes = {}
    for n, (mx, my, mz) in level3.FRAME_BY:
        wx = shift[0] + mx * math.cos(turn) - my * math.sin(turn)
        wy = shift[1] + mx * math.sin(turn) + my * math.cos(turn)
        volumes[n] = (wx - 1, wy - 1, shift[2] + mz - 1), (2, 2, 2)
    rs.update(box_reads(volumes))
    return rs, turn, shift


class Waits:
    """Set up a driver at a goal in level 6 or 7 with readings the test supplies in d.s.
    The argument since gives the tick when the driver passed the previous goal.
    Record requests to stand, pass a goal or rest without carrying them out."""

    def __init__(self, goal, since=100, **more):
        self.d, self.lines_sent, self.logs = driver_at_goal(goal, tick=50)
        self.stood, self.passed, self.rested, self.looks, self.place = [], [], [], [], None
        d = self.d
        d.s.update(passed=[("before", since)], told={"structure": 0}, devices={}, globals={}, threads={}, actors=[], team=1,
                   vitality=Vitality(1, 1, 1.0, 1.0))
        d.s.update(more)
        d.stand_at = lambda goal, place, *_: self.stood.append((goal, place))
        d.passed = lambda seconds, tick, pos, note: self.passed.append(note)
        d.rest = lambda *_: self.rested.append(1)
        self.lines_sent.clear()

    def wait(self, goal, pos, tick=200):
        """Run one sample at pos and return whether the level's goal handler handled it."""
        work = self.d.goal6 if self.d.level == 6 else self.d.goal7
        return work(1.0, tick, {}, pos, AHEAD, goal)

    def stands(self, goal, pos, tick=200, at=None):
        """Whether the driver waits before a goal, at its stand or at that of another one."""
        if not self.wait(goal, pos, tick) or self.passed or not self.stood:
            return False
        name, self.place = self.stood.pop()
        return name == (at or goal)

    def passes(self, goal, pos, tick=200):
        """Return the driver's note if it passes the goal without stopping to stand, otherwise False."""
        return self.wait(goal, pos, tick) and not self.stood and bool(self.passed) and self.passed.pop()

    def matches_wait(self, goal, pos, tick, done):
        """Return the driver's note if it passes a completed goal, or False if it fails that check.
        For a pending goal, return True if the driver stands at the goal and False otherwise."""
        return self.passes(goal, pos, tick) if done else self.stands(goal, pos, tick)

    def slow_look(self, looks=3):
        """Record each target and make look_to report that the turn ends on call number looks."""
        self.d.look_to = lambda place, *_: self.looks.append(place) or len(self.looks) < looks

    def presses(self, button):
        return sum(button in l for l in self.lines_sent)


def sample_orders(steps, depth, replay):
    """Replay short sample orders breadth first. Keep only the first path to each driver state."""
    seen, layer = set(), [()]
    for _ in range(depth):
        following = []
        for prefix in layer:
            for step in steps:
                order = prefix + (step,)
                try:
                    state = replay(order)
                except AssertionError as error:
                    raise AssertionError("samples %s: %s" % (order, error)) from error
                if state is not None and state not in seen:
                    seen.add(state)
                    following.append(order)
        layer = following
