"""Stand-in levels for the checks of the level answer (player/level.py). Gamepad commands move the player in them, and
their scripts wait for the player to enter trigger volumes. The checks themselves are in the test files.

Start with level_world_run(). LevelWorld simulates the level. LevelScripts and LevelWatcher supply the
script threads and watched values. The subclasses add machine and script waits, walls, stairs, changes
of structure, returns to checkpoints, and saving and resuming play."""

from winplay import geometry, memory
from winplay.player import common, device, level, saves, scripts_read, structures, view, volume
from winplay.script_threads import SCRIPTS_EVERY, LevelThread
from winplay.tests.support import put_back
from winplay.tests.worlds import (
    BOX_BEYOND_DOOR, DEFAULT_BOXES, DEVICE_COLS, IF, PLAYER_UNITS, TICKS_PER_SECOND, VOLUME_COLS, VOLUME_HAS_ALL,
    DeviceWorld, VolumeWorld, script_call, script_volume_test, structure_comparison, volume_box)


def waiting_thread(thread_id, script, condition):
    """Build a thread evaluating the condition of a sleep-until call, innermost frame first."""
    function = condition[1]
    frames = [function, common.LEVEL_SLEEP_UNTIL, scripts_read.LEVEL_BLOCK]
    return LevelThread(thread_id, script, function, condition, 0, frames)


class LevelScripts:
    """Stand in for ScriptReader by sampling the world's threads at the default script interval.
    newest() returns the last sample and the time on the world's clock when it was taken."""

    class Code:
        def function(self, address):
            return None

    def __init__(self, world):
        self.world = world
        self.sampler = type("Sampler", (), {"code": LevelScripts.Code()})()
        self.read_at, self.threads = None, []

    def newest(self):
        w = self.world
        if self.read_at is None or w.t - self.read_at >= SCRIPTS_EVERY:
            self.read_at, self.threads = w.t, [LevelThread(*thread) for thread in w.threads()]
        return self.threads, self.read_at

    def game_time(self):
        """The world's current game time, or None before the first read or for a world without one."""
        return self.world.game_time() if self.read_at is not None and hasattr(self.world, "game_time") else None


class LevelWatcher:
    """A stand-in watcher for a LevelWorld's trigger volumes: value(spec) gives a volume's field by the spec volume_specs()
    makes for it. No objects are in it."""

    # Use the real pointer chain for worlds that supply global addresses and object data.
    chase = memory.Watcher.chase
    pointer = memory.Watcher.pointer

    def __init__(self, world):
        self.world, self.mem, self.addresses = world, object(), {}

    def _read(self, mem, address, size):
        return self.read_at(address, size)

    def objects(self, types=(), most=0):
        return []

    def object_address(self, handle):
        return None

    def named_object(self, name):
        return None

    def record(self, step, handle):
        return None

    def read_at(self, address, size):
        return None

    def value(self, spec):
        w = self.world
        for g, v in getattr(w, "script_globals", {}).items():
            # a script global of one byte, read as 32 bits: the upper three bytes are not its own, and all set here
            if spec[0] == scripts_read.script_global_spec(g):
                return ((v(w.t) if callable(v) else v) & 0xff) - 256
        if hasattr(w, "table"):
            # the level's structure index and its table of structure changes
            if spec[0] == structures.STRUCTURE_NOW:
                return common.VOLUME_NONE if w.now is None else w.now
            if spec[0] == structures.STRUCTURE_COUNT:
                return len(w.table)
            for k, row in enumerate(w.table):
                for (name, at), v in zip(structures.STRUCTURE_FIELDS, row):
                    if spec[0] == structures.STRUCTURE_FIELD_SPEC % (structures.STRUCTURE_ROW_SIZE * k + at):
                        return v
        for k, (position, forward, up, extents, obj) in self.world.boxes.items():
            specs = volume.volume_specs(k, common.VOLUME_PLAYER, -1)
            got = {specs["volume count"]: self.world.count, specs["volume object"]: obj,
                   specs["volume forward"]: list(forward), specs["volume up"]: list(up),
                   specs["volume position"]: list(position), specs["volume extents"]: list(extents)}
            if spec[0] in got:
                return got[spec[0]]
        return None


class LevelWorld(VolumeWorld):
    """VolumeWorld as another level: its trigger volumes BOXES ({index: (center, turn, extents, object name)}), an opening
    scene whose camera is 30 along x and 5 above the eyes until SCENE_END, and a script (40) that waits on the volumes of
    WAITS in turn (each a test of function 34 on the volume's index, inside a wait of function 21), each passed once the
    unit has been inside its box 2 s. A thread of another script (41) sleeps all the while."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, **world):
        VolumeWorld.__init__(self, start, count=30, **world)
        self.also = also            # (script, volume): another wait all the while, never passed
        self.boxes = dict((k, volume_box(list(c), t, list(e)) + (list(e), o)) for k, (c, t, e, o) in boxes.items())
        self.waits, self.scene_end = list(waits), scene_end
        self.since, self.passed = None, []

    def passed_waits(self):
        """Return the waits in order, without times. StandWorld also records machine and structure waits."""
        return [wait for wait, _ in self.passed]

    def inside_box(self, k):
        if k not in self.boxes:
            return False
        position, forward, up, extents, _ = self.boxes[k]
        return geometry.volume_inside(self.unit(), position, forward, up, extents)[0]

    def settle(self):
        """After a read's move, before the waits are judged: nothing here (a subclass's walls)."""

    def read(self):
        VolumeWorld.read(self)
        self.settle()
        if not self.waits:
            return
        if self.inside_box(self.waits[0]):
            self.since = self.t if self.since is None else self.since
            if self.t - self.since >= 2.0:
                self.passed.append((self.waits.pop(0), round(self.t, 1)))
                self.since = None
        else:
            self.since = None

    def other_wait(self):
        """Build the thread that waits throughout the run for the volume specified by ALSO."""
        script, volume_index = self.also
        test = script_volume_test(volume_index, objects=PLAYER_UNITS)
        return waiting_thread(0x002a0002, script, test)

    def threads(self):
        # Script 41 sleeps before either volume test. Neither wait is on its stack yet.
        sleep = script_call(19, ("value", 6, 900))
        block = script_call(scripts_read.LEVEL_BLOCK, sleep,
                            script_call(common.LEVEL_SLEEP_UNTIL, script_volume_test(12, VOLUME_HAS_ALL)),
                            script_call(common.LEVEL_SLEEP_UNTIL, script_volume_test(9)))
        got = [(0x00290001, 41, scripts_read.LEVEL_BLOCK, block, 5000, [scripts_read.LEVEL_BLOCK])]
        if self.also:
            got.insert(0, self.other_wait())
        if self.waits:
            test = script_volume_test(self.waits[0], VOLUME_HAS_ALL)
            condition = script_call(IF, test, script_call(7))
            got.insert(0, waiting_thread(0x00280000, 40, condition))
        return got

    def values(self):
        v = VolumeWorld.values(self)
        if self.t < self.scene_end:
            v[0] = [self.eye[0] + 30.0, self.eye[1], self.eye[2] + 5.0]
        return v


def answer_of(w, watcher=LevelWatcher, **kw):
    """Build a level answer that reads world W through WATCHER and LevelScripts."""
    cols = {role: VOLUME_COLS[role] for role in ("point", "direction", "unit center")}
    return level.LevelAnswer(cols, LevelScripts(w), watcher(w), **kw)


def with_planner(stub, go, begun=None):
    """Run go with stub as the planner for each new LevelAnswer and return the result of go.
    If supplied, begun receives each answer just after its planner is set.
    Restore the original initializer when go finishes or raises an exception."""
    begin = level.LevelAnswer.__init__

    def with_stub(self, *args, **kw):
        begin(self, *args, **kw)
        self.planner = stub
        if begun:
            begun(self)
    with put_back():
        level.LevelAnswer.__init__ = with_stub
        return go()


def still_answer():
    """A level answer of no run, to ask by hand; it keeps no rows."""
    lv = answer_of(LevelWorld([0.0, 0.0, 1.6], {15: BOX_BEYOND_DOOR}, (15,)))
    lv._row = lambda *args: None
    return lv


def play(w, lv, limit, read_every=0.5, begins=0.0, over=lambda: False):
    """Play world W until its clock reaches LIMIT seconds or OVER() returns true. Return the ViewAnswer.
    Its device answer is done and its volume answer is at another level. From BEGINS seconds on, the view
    answer lets the level answer LV control the gamepad. Read the watches on the first frame and then at
    intervals of at least READ_EVERY seconds."""
    w.yaw = 0.0
    d, v = device.DeviceAnswer(dict(DEVICE_COLS)), volume.VolumeAnswer(dict(VOLUME_COLS))
    d.state, d.set_at, v.state = "done", 0.0, "another level"
    a = view.ViewAnswer(0.0, camera=(0, 1), device=d)
    a.volume, a.phase, a.next_at, a.frame_time = v, "device", 1e9, DeviceWorld.FRAME
    samples, next_read = [], 0.0
    while w.t < limit and not over():
        a.level = lv if w.t >= begins else None
        w.read()
        if w.t >= next_read:
            samples.append((w.t, w.values()))
            next_read = round(w.t + read_every, 3)
        a.poll(w, w.t, w.t, samples)
    return a


def level_world_run(limit=500.0, boxes=None, waits=(9, 12), scene_end=20.0, also=None, kind=None, cell=None, start=None,
                    fine=None, ways=None, **world):
    """Run the level answer in a LevelWorld or an instance of KIND. Return the world and the ViewAnswer.
    Its level attribute holds the level answer once play begins. CELL and FINE set the search cell sizes.
    None selects the harness defaults. WAYS contains the lines of a way file as read_ways() returns them."""
    boxes = boxes or DEFAULT_BOXES.copy()
    w = (kind or LevelWorld)(list(start) if start else [0.0, 0.0, 1.6], boxes, waits, scene_end=scene_end, also=also, **world)
    lv = answer_of(w, getattr(w, "watcher_class", LevelWatcher), cell=common.LEVEL_CELL if cell is None else cell,
                   fine=level.LEVEL_FINE_CELL if fine is None else fine, ways=ways)
    return w, play(w, lv, limit)


class StandWorld(LevelWorld):
    """Simulate script 40 waiting for a machine, a script global or a change of structure between volume waits.
    A "machine" step normally waits for the position of object 467 to fall to 0.1 or less.
    The sleep condition uses function 18 to compare the result of function 257 with 0.1.
    The game updates the distant machine only while its cluster is active. Here the machine moves
    only while the player stays within STAY of the starting point of the wait. If FACING is set,
    the player must also face within 50 degrees of it. The machine takes SECONDS of movement.
    READS_AWAY counts the reads the player spends too far away.

    With ON_GLOBAL true, a "machine" step waits for a script global instead. That wait and a
    "structure" step both pass when the player enters the other script's volume, given by ALSO."""

    def __init__(self, start, boxes, waits, seconds=6.0, stay=1.0, facing=None, on_global=False, **world):
        LevelWorld.__init__(self, start, boxes, waits, **world)
        self.on_global = on_global
        self.seconds, self.stay = seconds, stay
        self.facing = facing        # the machine moves only while the view's turn angle is within 50 of this
        self.left_s, self.at, self.reads_away = None, None, 0

    def read(self):
        if self.waits and (self.waits[0] == "structure" or (self.on_global and self.waits[0] == "machine")):
            # the structure or global wait passes once the player is in the other script's volume
            VolumeWorld.read(self)
            if self.also and self.inside_box(self.also[1]):
                self.passed.append((self.waits.pop(0), round(self.t, 1)))
            return
        if not self.waits or self.waits[0] != "machine":
            LevelWorld.read(self)
            return
        VolumeWorld.read(self)
        u = self.unit()
        if self.at is None:
            self.at, self.left_s = list(u), self.seconds
        if geometry.flat(u, self.at) > self.stay:
            self.reads_away += 1
        elif self.facing is None or abs(geometry.angle_change(self.yaw, self.facing)) <= 50.0:
            self.left_s -= self.FRAME
        if self.left_s <= 0:
            self.passed.append((self.waits.pop(0), round(self.t, 1)))
            self.at = None

    def threads(self):
        if self.waits and self.waits[0] == "structure":
            return [waiting_thread(0x00280000, 40, structure_comparison(2)), self.other_wait()]
        if not self.waits or self.waits[0] != "machine":
            return LevelWorld.threads(self)
        got = []
        if self.on_global:
            # The global has no call frame of its own.
            sleep = common.LEVEL_SLEEP_UNTIL
            return [(0x00280000, 40, sleep, script_call(sleep, ("global", 45)), 0, [sleep, scripts_read.LEVEL_BLOCK]),
                    self.other_wait()]
        if self.also:
            got.append(self.other_wait())
        # The machine test is nested one block deeper than the other waits.
        # 0xffff01d3 names object 467 (0x1d3). 0x3dcccccd is 0.1 as the bits of a float.
        position = script_call(257, ("value", 6, 0xffff01d3))
        condition = script_call(18, position, ("value", 7, 0x3dcccccd))
        thread = waiting_thread(0x00280000, 40, condition)
        thread.functions.append(scripts_read.LEVEL_BLOCK)
        got.insert(0, thread)
        return got


class WallWorld(LevelWorld):
    """LevelWorld with walls: flat segments ((x, y), (x, y)) the player's move cannot cross. A move across one is tried along
    x alone, then along y alone (a slide along the wall), and is otherwise not made. BUMPS counts the reads a wall stopped or
    turned a move."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, walls=(), **world):
        LevelWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.walls, self.bumps, self.was = [tuple(w) for w in walls], 0, list(self.eye)

    @staticmethod
    def crosses(a, b, wall):
        (cx, cy), (dx, dy) = wall

        def side(px, py, qx, qy, rx, ry):
            return (qx - px) * (ry - py) - (qy - py) * (rx - px)
        s1, s2 = side(a[0], a[1], b[0], b[1], cx, cy), side(a[0], a[1], b[0], b[1], dx, dy)
        s3, s4 = side(cx, cy, dx, dy, a[0], a[1]), side(cx, cy, dx, dy, b[0], b[1])
        return s1 * s2 <= 0 and s3 * s4 <= 0 and (s1 != s2 or s3 != s4)

    def settle(self):
        was, now = self.was, list(self.eye)
        if now[:2] != was[:2] and any(self.crosses(was, now, w) for w in self.walls):
            self.bumps += 1
            for to in ([now[0], was[1]], [was[0], now[1]], was[:2]):
                if to == was[:2] or not any(self.crosses(was, to, w) for w in self.walls):
                    self.eye[0], self.eye[1] = to
                    break
        self.was = list(self.eye)


class StairWorld(WallWorld):
    """WallWorld with ground at several heights: SURFACES is a list of (((x0, y0), (x1, y1)), (h00, hx, hy)), ground over
    that rectangle at the height h00 + hx (x - x0) + hy (y - y0) above the floor; the floor (height 0) is everywhere but
    under the rectangles of HOLES (what stands solid on it). A move goes to the highest ground at its end that is no more
    than STEP above the player's height (a fall of any size is made), and is not made when there is none: tried whole, then
    along x alone, then along y alone, as a wall's slide. TOP is the highest the player has stood."""

    STEP = 0.35

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, surfaces=(), holes=(), **world):
        WallWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.surfaces, self.holes = list(surfaces), list(holes)
        self.base, self.z, self.top = self.eye[2], 0.0, 0.0

    @staticmethod
    def within(p, rect):
        return rect[0][0] <= p[0] <= rect[1][0] and rect[0][1] <= p[1] <= rect[1][1]

    def ground(self, p, z):
        """The height the player stands at over P coming from height Z, or None when no ground there can be stepped onto."""
        got = [] if any(self.within(p, h) for h in self.holes) else [0.0]
        for rect, (h0, hx, hy) in self.surfaces:
            if self.within(p, rect):
                got.append(h0 + hx * (p[0] - rect[0][0]) + hy * (p[1] - rect[0][1]))
        got = [h for h in got if h <= z + self.STEP]
        return max(got) if got else None

    def settle(self):
        was, now = list(self.was), list(self.eye)
        if now[:2] != was[:2]:
            for k, to in enumerate(([now[0], now[1]], [now[0], was[1]], [was[0], now[1]])):
                if to == was[:2] or any(self.crosses(was, to, w) for w in self.walls):
                    continue
                h = self.ground(to, self.z)
                if h is None:
                    continue
                self.eye[0], self.eye[1], self.z = to[0], to[1], h
                self.bumps += 1 if k else 0
                break
            else:
                self.eye[0], self.eye[1] = was[0], was[1]
                self.bumps += 1
        self.top = max(self.top, self.z)
        self.eye[2] = self.base + self.z
        self.was = list(self.eye)


def stair_level(shift=(0.0, 0.0), island=True):
    """Return the boxes, walls, surfaces, holes and starting point for level_world_run() to build a stair test.
    The layout follows what the runs show of the room around volume 7 of the level with 52 trigger volumes
    (ways/level-way.txt). The dimensions are for the test.

    The upper floor is 2.0 above the lowest floor. The trigger box sits on its edge and extends over the
    lower floor. Beside the box, stairs 1.15 wide lead away from it to a landing 1.0 up. Another flight
    reaches the landing from the far side. The upper flight leads back to the upper floor.

    With ISLAND true, a platform 0.5 high lies between the start and the box. A ramp on its far side
    leads up to it. SHIFT moves the whole level relative to the search grid."""
    sx, sy = shift

    def shifted_pair(x0, y0, x1, y1):
        """Translate the two corners of a surface or the two ends of a wall by SHIFT."""
        return ((x0 + sx, y0 + sy), (x1 + sx, y1 + sy))

    north, south = shifted_pair(-1.7, 0.2, 0.3, 1.35), shifted_pair(-3.9, 0.2, -2.7, 1.35)
    landing = shifted_pair(-2.7, 0.2, -1.7, 2.5)
    upper = shifted_pair(-1.7, 1.35, 0.0, 2.5)
    deck = shifted_pair(0.0, 1.35, 6.0, 8.0)
    surfaces = [(north, (1.15, -0.5, 0.0)),         # 0.15 at its foot (a first stair), 1.15 at the landing
                (south, (0.1, 0.75, 0.0)),          # 0.1 at its foot, 1.0 at the landing
                (landing, (1.0, 0.0, 0.0)),
                (upper, (1.0, 1.0 / 1.7, 0.0)),     # 1.0 at the landing, 2.0 at the upper floor
                (deck, (2.0, 0.0, 0.0))]
    holes = [north, south, landing, upper]
    walls = [shifted_pair(-12.0, -10.0, 6.0, -10.0), shifted_pair(6.0, -10.0, 6.0, 10.0),
             shifted_pair(6.0, 10.0, -12.0, 10.0), shifted_pair(-12.0, 10.0, -12.0, -10.0),
             shifted_pair(-3.9, 0.2, 0.3, 0.2),              # the stair's outer side
             shifted_pair(-1.7, 1.35, 0.3, 1.35),            # between the lower flight and the upper one
             shifted_pair(-3.9, 1.35, -2.7, 1.35),  # the far flight's side
             shifted_pair(-2.7, 1.35, -2.7, 2.5),   # the landing's end
             shifted_pair(-2.7, 2.5, 0.0, 2.5)]              # the landing's and the upper flight's inner side
    if island:
        block, ramp = shifted_pair(-3.0, -4.0, 3.0, -1.0), shifted_pair(-4.0, -4.0, -3.0, -1.0)
        surfaces += [(block, (0.5, 0.0, 0.0)), (ramp, (0.0, 0.5, 0.0))]
        holes += [block, ramp]
    # the box as the level's: 2.02 by 3.18 by 1.42, its floor 0.63 above the upper floor (the unit's center is 1.0 above
    # the ground it stands on)
    boxes = {7: ((1.01 + sx, 1.59 + sy, 3.34), 0.0, (2.02, 3.18, 1.42), common.VOLUME_NONE)}
    return {"boxes": boxes, "walls": tuple(walls), "surfaces": surfaces, "holes": holes,
            "start": [-1.4 + sx, -4.8 + sy, 1.6]}


class StructureWorld(LevelWorld):
    """LevelWorld with the level's structure index and its table of structure changes: TABLE is [(volume, from, to)], NOW the
    index of the current structure. Once script 40's volume waits are passed it waits on the structure index (a sleep until
    function 13 of function 510 and WANTED) until the index is WANTED or more. The index changes to a row's other structure
    in the read that finds the unit inside the row's volume while the row's structure is the current one (not for a volume in
    DEAD); CHANGED lists the rows taken. With EARLY, script 44 waits on the index from the level's start. With FINISHED,
    script 40's thread stays in the list once the index is WANTED, its sleep -1; with LOOP, script 44 then waits for the
    index to be 0 again (a script that waits on it in a loop)."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, table=(), wanted=2, dead=(), early=False,
                 finished=False, loop=False, **world):
        LevelWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.table, self.wanted, self.now, self.changed = [tuple(r) for r in table], wanted, 0, []
        self.dead, self.early, self.finished, self.loop = set(dead), early, finished, loop

    def read(self):
        LevelWorld.read(self)
        for k, (vol, a, b) in enumerate(self.table):
            if a == self.now and vol not in self.dead and self.inside_box(vol):
                self.now = b
                self.changed.append((k, round(self.t, 1)))
                break

    def threads(self):
        got = LevelWorld.threads(self)
        wait = structure_comparison(self.wanted)
        if self.now < self.wanted:
            if self.early:
                got.append(waiting_thread(0x002c0004, 44, wait))
            if not self.waits:
                got.insert(0, waiting_thread(0x00280000, 40, wait))
        else:
            if self.finished:
                got.insert(0, (0x00280000, 40, None, None, -1, []))
            if self.loop:
                back = structure_comparison(0)
                got.append(waiting_thread(0x002c0004, 44, back))
        return got


class BackWorld(LevelWorld):
    """LevelWorld whose level is set back once: at BACK_AT seconds the game time falls to 30 ticks, the player is put back at
    the start and the script waits again from its first volume (a revert to a checkpoint). The game time runs 30 ticks a
    second. With LATE, the watched values stay as they were for LATE seconds after the set back (the unit is not read while a
    level loads, so the harness's newest whole read is an old one)."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, back_at=None, late=0.0, **world):
        LevelWorld.__init__(self, start, boxes, waits, scene_end, also, **world)
        self.back_at, self.first, self.start_at, self.base, self.backs = back_at, list(waits), list(start), 0.0, 0
        self.late, self.stale = late, None

    def read(self):
        LevelWorld.read(self)
        if self.back_at is not None and self.t >= self.back_at:
            if self.late:
                self.stale = (self.t + self.late, LevelWorld.values(self))
            self.back_at, self.backs = None, self.backs + 1
            self.eye, self.waits, self.since, self.base = list(self.start_at), list(self.first), None, self.t - 1.0

    def values(self):
        if self.stale is not None:
            if self.t < self.stale[0]:
                return self.stale[1]
            self.stale = None
        return LevelWorld.values(self)

    def game_time(self):
        return int((self.t - self.base) * TICKS_PER_SECOND)


class SaveWorld(BackWorld):
    """Simulate saving a level, quitting to the menu and resuming play.
    When play receives the full saves.SAVE_QUIT sequence, it schedules the menu for 5 seconds later.
    The trigger volume count then changes to the menu's count, 3 here. The two saves.SAVE_AGAIN taps
    schedule the return for 10 seconds later. The unit stays where it stood and the game clock
    resumes 300 ticks before the time of departure.
    DEAF gives the number of initial quit requests to ignore, as during a scene."""

    MENU_VOLUMES = 3

    def __init__(self, *args, deaf=0, menu=0.0, **world):
        BackWorld.__init__(self, *args, **world)
        self.deaf, self.taps = deaf, []
        self.left_at, self.quit_at, self.level_back_at = None, None, None
        self.quits, self.level_count = 0, self.count
        if menu:                    # a run from a kept save: the level comes MENU seconds in
            self.left_at, self.level_back_at, self.count = 0.0, menu, self.MENU_VOLUMES

    def play(self, now, steps):
        """Handle menu taps here and return their line numbers after the other gamepad commands."""
        tap_lines, buttons, other = [], [], []
        for step in steps:
            line, action, words, *_ = step
            if action == "tap":
                tap_lines.append(line)
                buttons.append(words[0])
            else:
                other.append(step)
        self.taps.extend(buttons)
        if self.taps == [b for _, b in saves.SAVE_QUIT] and self.left_at is None:
            self.taps, self.quits = [], self.quits + 1
            if self.quits > self.deaf:
                self.quit_at = self.t + 5.0
        elif self.taps == [b for _, b in saves.SAVE_AGAIN] and self.left_at is not None:
            self.taps, self.level_back_at = [], self.t + 10.0
        elif self.taps == [b for _, b in saves.SAVE_BACK]:
            self.taps = []
        return BackWorld.play(self, now, other) + tap_lines

    def read(self):
        if self.quit_at is not None and self.t >= self.quit_at:
            self.quit_at, self.left_at, self.count = None, self.t, self.MENU_VOLUMES
        if self.level_back_at is not None and self.t >= self.level_back_at:
            self.base += self.t - self.left_at + 10.0
            self.left_at, self.level_back_at, self.count = None, None, self.level_count
        BackWorld.read(self)

    def threads(self):
        return BackWorld.threads(self) if self.left_at is None else []
