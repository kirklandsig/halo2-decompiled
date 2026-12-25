"""What the checks share: the scratch folder, run.py's and the driver's loading, and made-up reads."""
import contextlib
import importlib.util
import io
import math
import os
import struct
import tempfile

import run
from driver import look, options, watches
from driver.levels import level3
from harness import launch, pad_script


HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(os.path.dirname(HERE))
CHECKS = []
SCRATCH = []                # the run's scratch folder, once one is made
ORIGIN, AHEAD = (0.0, 0.0, 0.0), (1.0, 0.0, 0.0)            # where a made-up unit stands, and the way it looks
# boxes no walk of a check comes to, as geometry.box gives them
FAR_BOX = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (30.0, 30.0, -1.0), (2.0, 2.0, 2.0))
FAR_BOX_2 = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (22.0, -44.0, -7.0), (3.0, 3.0, 2.0))
# a rule for the look stick without a curve or a ramp: so far past the dead zone turns the view that
# share of 100 degrees a second
EVEN_LOOK = look.Look([0.0, 1.0], 2.0, ((0.0, 1.0), (0.0, 1.0)), (100.0, 100.0))


def walk_of(x, y):
    """The walk that the move stick at (x, y) makes, to the right of the view and ahead: by the game's rule each axis
    loses its dead zone, and what is left makes the direction. Its length is the push that goes so fast straight on. The
    runtime refuses a line with a number past 1."""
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
    """A folder for the checks' files, deleted at the end."""
    if not SCRATCH:
        base = os.path.join(ROOT, "build", "play")
        os.makedirs(base, exist_ok=True)
        SCRATCH.append(tempfile.mkdtemp(prefix="test-", dir=base))
    return SCRATCH[0]


def capture(argv):
    """run.py's main with these words: (its answer, what it printed)."""
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        code = run.main(argv)
    return code, out.getvalue()


def refused(words, *said):
    """run.py takes no such words, and its refusal says why."""
    try:
        run.main(words)
    except SystemExit as e:
        assert all(w in str(e) for w in said), e
        return
    raise AssertionError("taken: %s" % " ".join(words))


def scripts():
    names = sorted(n for n in os.listdir(pad_script.SCRIPTS) if n.endswith(".txt"))
    assert names, "port/play/scripts has no script"
    return [os.path.join(pad_script.SCRIPTS, n) for n in names]


def write_bmp(path, width, height, pixel):
    """A 32-bit bitmap picture as the graphics device writes it: rows from the bottom up; pixel(x, y) gives (red, green,
    blue) for row y from the top."""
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


def dist3(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


# ---- the driver


def load_drive():
    """drive.py loaded as link.py loads it, each driver of it with a rule for the look stick, as if that
    had been read already."""
    spec = importlib.util.spec_from_file_location("play_drive_test", os.path.join(HERE, "drive.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    begin = mod.Driver.__init__

    def with_rule(self, *words, **named):
        begin(self, *words, **named)
        self.look = EVEN_LOOK
    mod.Driver.__init__ = with_rule
    return mod


def a_driver(opts=()):
    """(a driver with these options, what it sends, its log)."""
    sent, logs = [], []
    return load_drive().Driver(sent.extend, lambda: "", logs.append, [], options.parse_opts(list(opts))), sent, logs


def fighter(actors, **opts):
    """A driver in the third level's first goal with these actors read, what it sends, and its log."""
    drive, sent, log = load_drive(), [], []
    d = drive.Driver(sent.extend, lambda: "", log.append, [],
                     drive.parse_opts(["%s=%s" % option for option in opts.items()]))
    d.s.update(origin=ORIGIN, fa=0.0, team=1, actors=actors, goal=0)
    return d, sent, log


def framed(d):
    """The driver with the third level's own start frame, turned by -57.5 degrees."""
    d.s.update({"origin": (60.49, -9.18, 7.01), "fa": math.radians(-57.5)})
    return d


def in_world(d, q):
    """A place of the driver's start frame in the world."""
    return d.unframe(q) + (q[2] + d.s["origin"][2],)


def facing(side, up=0.0):
    """The way a unit looks, so many degrees round and up."""
    return math.cos(math.radians(side)) * math.cos(math.radians(up)), \
            math.sin(math.radians(side)) * math.cos(math.radians(up)), math.sin(math.radians(up))


def box_reads(volumes):
    """What is read of trigger volumes that lie along the world's axes: {number: (corner, size)}."""
    return {watches.box_spec(n, field): struct.pack("<3f", *v) for n, (corner, size) in volumes.items()
            for field, v in zip(watches.BOX_FIELDS, ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), corner, size))}


def kept_save_reads():
    """What a run from a kept save reads of the third level laid somewhere else in the world: (the
    reads, its turn, its shift)."""
    turn, shift = 0.7, (31.0, -12.0, 5.0)
    rs = {watches.VOLUMES: 52, watches.FACING: struct.pack("<3f", 1.0, 0.0, 0.0)}
    for n, (mx, my, mz) in level3.FRAME_BY:
        wx = shift[0] + mx * math.cos(turn) - my * math.sin(turn)
        wy = shift[1] + mx * math.sin(turn) + my * math.cos(turn)
        for field, v in zip(watches.BOX_FIELDS, ((1, 0, 0), (0, 0, 1), (wx - 1, wy - 1, shift[2] + mz - 1), (2, 2, 2))):
            rs[watches.box_spec(n, field)] = struct.pack("<3f", *v)
    return rs, turn, shift


class Waits:
    """A driver at a goal of the sixth or the seventh level, on readings that a check sets (d.s["dev"], d.s["threads"]
    and others); where it stands, what it says of a goal passed and that it rests are only noted."""

    def __init__(self, goal, since=100, **more):
        self.d, self.pressed, self.logs = a_driver()
        self.stood, self.passed, self.rested, self.looks, self.place = [], [], [], [], None
        d = self.d
        d.begin_level(1.0, 50, ORIGIN, goal, "a check")
        d.s.update(passed=[("before", since)], ex={"structure": 0}, dev={}, globals={}, threads={}, actors=[], team=1,
                   vit_now=(1, 1, 1.0, 1.0))
        d.s.update(more)
        d.stand_at = lambda goal, place, *_: self.stood.append((goal, place))
        d.passed = lambda seconds, tick, pos, note: self.passed.append(note)
        d.rest = lambda *_: self.rested.append(1)
        self.pressed.clear()

    def wait(self, goal, pos, tick=200):
        """One sample's work before a goal; whether there is any."""
        work = self.d.goal6 if self.d.level == 6 else self.d.goal7
        return work(1.0, tick, {}, pos, AHEAD, goal)

    def stands(self, goal, pos, tick=200, at=None):
        """Whether the driver waits before a goal, at its stand or at that of another one."""
        if not self.wait(goal, pos, tick) or self.passed or not self.stood:
            return False
        name, self.place = self.stood.pop()
        return name == (at or goal)

    def passes(self, goal, pos, tick=200):
        """Whether it goes on: the words it says."""
        return self.wait(goal, pos, tick) and not self.stood and bool(self.passed) and self.passed.pop()

    def slow_look(self, looks=3):
        """The view comes to what is looked at with that look only."""
        self.d.look_to = lambda place, *_: self.looks.append(place) or len(self.looks) < looks

    def presses(self, button):
        return sum(button in l for l in self.pressed)
