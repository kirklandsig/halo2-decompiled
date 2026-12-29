"""Simulate parts of the game for the driver's tests without using the game or its data.

Start with ToyWorld.run for the walk through levels two and three, ToyAim.fight_shares for a fight
with a moving target, or ToyRide.run for boarding and driving a vehicle.
MadeUpMap builds the map that the route planner reads. made_up_level and NoPlanner
let tests supply a later level or a planner that never answers."""
import contextlib
import math
import random
import re
import struct

from planner import map_file
from planner.floors import Frame
from driver import geometry, look, objects, watches
from driver.enemies import Actor
from driver.levels import later, level3, level4, level5
from driver.pace import FIGHT_TICKS, PaceSample, TICKS_PER_SECOND
from driver.watches import Vitality
from tests.common import NO_SEAT, box_reads, pool_handle, walk_of

MADE_UP = 4                 # a made-up later level's count of trigger volumes


@contextlib.contextmanager
def made_up_level(level, count=MADE_UP):
    """A level among the driver's later ones for as long as a check wants it, in place of any that has its count."""
    before = later.LEVELS.get(count)
    later.LEVELS[count] = level
    try:
        yield level
    finally:
        later.LEVELS.pop(count)
        if before is not None:
            later.LEVELS[count] = before


def one_wait(**steps):
    """A level of waits only, each with its steps, and its end."""
    return {"name": "made up", "thousand": 90000, "friends": (), "switches": (), "goals": (*steps, "over"),
            "waits": steps}


class NoPlanner:
    """A planner that never answers, and keeps what it was asked."""

    def __init__(self, volumes=MADE_UP):
        self.volumes, self.asked = volumes, []

    def ask(self, **question):
        self.asked.append(question)
        return len(self.asked)

    def got(self, number):
        return None

    def ahead(self, structures):
        pass

    def close(self):
        pass


def read_memory_range(parts, address, size):
    """Return bytes from the first (base, data) pair covering the whole range, or None if none does."""
    for base, data in parts:
        offset = address - base
        if offset >= 0 and offset + size <= len(data):
            return bytes(data[offset:offset + size])
    return None


class ToyWorld:
    """Simulate the driver's walk through the second and third campaign levels at 27 ticks a second.
    The sticks in the script move and turn a point that slides along walls and follows the floor.

    The second level has 7 trigger volumes, a control by a wall and a lift. After the driver returns
    the last lines it holds, the third level opens. The script counts the start of play after the
    opening scene as `level5 mark`. The third level has 52 volumes and follows level3.GOALS.
    Global 21 turns on 200 ticks after the first entry into volume 12, and global 37 turns off 800 ticks after it.

    T counts the ticks of the whole run. level_T and play_T are the T at which the third level opens and at which
    its play begins. in12 is the T of the first entry into volume 12, or None before it."""

    RATE = 27

    def __init__(self, path, start=780.0):
        self.path, self.sec, self.T = path, start, 0
        self.start = start
        self.read_to, self.queue = 0, []
        self.stick, self.look, self.yaw = (0.0, 0.0), 0.0, 0.0
        self.look_up, self.pitch = 0.0, 0.0
        self.level, self.level_T = 2, 0
        self.pos = [-2.0, 0.0, 0.0]
        self.given_back_T = None
        self.inside5_at_give_back = self.inside0_at_give_back = self.inside3_at_give_back = None
        self.lift_up, self.in0_since = False, None
        self.in12 = None
        self.in13_early = 0
        self.made_line = None

    # the script
    def read_lines(self):
        with open(self.path) as f:
            lines = f.read().split("\n")[:-1]
        new = lines[self.read_to:]
        has_prior_lines = self.read_to > 0
        self.read_to = len(lines)
        due = self.T if has_prior_lines else 0
        for k, raw in enumerate(new):
            l = raw.split("#")[0].strip()
            if not l:
                continue
            number = self.read_to - len(new) + k + 1
            w = l.split()
            if w[0] == "level5":
                self.queue.append(["mark", due, w, number])
                continue
            if re.match(r"^\d+(\.\d+)?$", w[0]):
                due = max(0, int((float(w[0]) - self.start) * self.RATE))
            elif w[0].endswith("t"):
                due += int(w[0][1:-1])
            else:
                due += int(float(w[0][1:]) * self.RATE)
            self.queue.append(["at", due, w[1:], number])

    def step_queue(self):
        while self.queue:
            kind, due, w, number = self.queue[0]
            if kind == "mark":
                if self.level != 3 or self.T < self.play_T:
                    return
                self.queue.pop(0)
                # the lines after the mark count from the tick at which it is passed, not from the lines before it
                for q in self.queue:
                    if q[0] == "at":
                        q[1] += self.T - due
                continue
            if due > self.T:
                return
            self.queue.pop(0)
            self.made_line = max(self.made_line or 0, number)
            if w[0] == "stick" and w[1] == "left":
                self.stick = (float(w[2]), float(w[3]))
            if w[0] == "stick" and w[1] == "right":
                self.look, self.look_up = float(w[2]), float(w[3])

    # the places
    def walls(self):
        if self.level == 2:
            return [(0.1, -10, 3, 10)]                          # the console's face at x 0.1
        return [(14, -2, 15, 9.5), (9, -3, 15, -2), (14, 12, 22, 13), (-5, 13, 30, 14), (20, 6, 21, 12)]

    def height(self, x, y):
        if self.level == 2:
            # the lift: volume 0's floor, and the floor above it to volume 3, at 4 once it is up
            return 4.0 if self.lift_up and -6.0 <= x <= -1.5 and 4.0 <= y <= 5.5 else 0.0
        if 16 < x <= 19 and 0 <= y <= 5:
            return -2.0
        if 19 < x <= 23 and 0 <= y <= 5:
            return -2.0 - (x - 19) / 2.0
        return -4.0 if x > 16 and y < 12 else -2.0 if x > 4 else 0.0

    def blocked(self, x, y):
        return any(a <= x <= c and b <= y <= d for a, b, c, d in self.walls()) or \
            self.height(x, y) - self.pos[2] > 0.3

    BOXES3 = {27: ((5, -1, -3), (6, 4, 4)), 28: ((9, 1, -3), (5, 6, 2)), 12: ((18, -5, -5), (12, 16, 4.2)),
              13: ((25, -4, -4.5), (4, 4, 1.5)), 7: ((16.5, 1, -2.5), (2, 3, 1.4)), 8: ((6, 0, -2.5), (2, 0.8, 1.3)),
              9: ((16.5, -7, -5), (3, 3, 3)), 10: ((17, -11, -5), (3, 2, 3)), 0: ((22, -14, -5), (5, 4, 3)),
              15: ((23.5, -13, -5), (2, 2, 3)),
              45: ((27, -16, -5), (2, 2, 3)), 16: ((26, -19, -5), (3, 3, 3)), 46: ((29, -21, -5), (2, 2, 3)),
              2: ((22, -21, -5), (3, 3, 3)),
              43: ((19.5, -24, -5), (2, 2, 3)), 42: ((17, -23.5, -5), (2, 2, 3)), 17: ((20, -27, -5), (2, 2, 3)),
              41: ((23, -28, -5), (2, 2, 3)), 40: ((26, -27, -5), (2, 2, 3)), 39: ((26, -31, -5), (2, 2, 3)),
              18: ((22, -32, -5), (2, 2, 3)), 24: ((19, -32, -5), (2, 2, 3)), 19: ((19, -35, -5), (2, 2, 3)),
              20: ((22, -35, -5), (2, 2, 3)), 32: ((25, -35, -5), (2, 2, 3)), 34: ((25, -38, -5), (2, 2, 3)),
              35: ((22, -38, -5), (2, 2, 3)), 4: ((18, -41, -5), (3, 3, 3)),
              29: ((22, -42, -5), (2, 2, 3)), 21: ((25, -42, -5), (2, 2, 3)), 31: ((28, -42, -5), (3, 3, 3)),
              26: ((28, -46, -5), (2, 2, 3)), 22: ((25, -46, -5), (2, 2, 3))}
    BOXES2 = {5: ((-0.62, -3.2, -0.5), (0.72, 0.72, 2.0)), 0: ((-3.0, 4.0, -0.5), (1.5, 1.5, 2.0)),
              3: ((-5.5, 4.0, 3.5), (1.5, 1.5, 1.5))}

    def inside(self, n):
        boxes = self.BOXES2 if self.level == 2 else self.BOXES3
        if n not in boxes:
            return False
        (cx, cy, cz), (ex, ey, ez) = boxes[n]
        x, y, z = self.pos
        return cx <= x <= cx + ex and cy <= y <= cy + ey and cz <= z <= cz + ez

    def reads(self):
        boxes = self.BOXES2 if self.level == 2 else self.BOXES3
        flat = math.cos(self.pitch)
        r = {watches.PLACE: struct.pack("<3f", *self.pos),
             watches.FACING: struct.pack("<3f", flat * math.cos(self.yaw), flat * math.sin(self.yaw),
                                         math.sin(self.pitch)),
             watches.VOLUMES: 7 if self.level == 2 else 52, watches.DEVICE_VALUE: struct.pack("<2f", 0.0, 0.0),
             watches.VITALITY: struct.pack("<4f", 1.0, 1.0, 1.0, 1.0)}
        r.update(box_reads(boxes))
        if self.level == 3:
            g21 = self.in12 is not None and self.T >= self.in12 + 200
            g37 = 0 if self.in12 is not None and self.T >= self.in12 + 800 else 1
            r[watches.global_spec(21)], r[watches.global_spec(37)] = int(g21), g37
            if self.inside(13) and g37:
                self.in13_early += 1
        return r

    def game_time(self):
        if self.level == 2:
            return 3000 + self.T
        if self.T < self.play_T:
            return 1 + self.T - self.level_T
        return 2 + self.T - self.play_T

    def run(self, driver, samples):
        """Sample the driver once a second. Return True if it reaches the third level's "last" goal."""
        for _ in range(samples):
            self.sec += 1.0
            driver.made_line = self.made_line
            driver.sample(self.sec, self.game_time(), self.reads(), (self.game_time(), []))
            self.read_lines()
            for _ in range(self.RATE):
                self.T += 1
                self.step_queue()
                self.move_a_tick()
                self.scripts_for_a_tick(driver)
            if self.level == 2:
                self.note_the_giving_back(driver)
            goal = driver.s.get("goal")
            if goal is not None and level3.GOALS[goal] == "last":
                return True
        return False

    def move_a_tick(self):
        """Turn the view and walk for a tick. A blocked move is tried along x alone, then along y alone,
        so that the unit slides along a wall."""
        side, up = ToyAim.stretched(self.look, self.look_up)
        self.yaw -= math.radians(100.0 * side / self.RATE)              # (common.py's EVEN_LOOK)
        self.pitch = max(-1.48, min(1.48, self.pitch + math.radians(100.0 * up / self.RATE)))
        nx, ny = walked(self.pos, self.yaw, self.stick, geometry.SPEED)
        if not self.blocked(nx, ny):
            self.pos[0], self.pos[1] = nx, ny
        elif not self.blocked(nx, self.pos[1]):
            self.pos[0] = nx
        elif not self.blocked(self.pos[0], ny):
            self.pos[1] = ny
        self.pos[2] = self.height(self.pos[0], self.pos[1])

    def scripts_for_a_tick(self, driver):
        """Do for a tick what the scripts of two levels do. In the second level they send a lift up, and in the third the tick
        at which the unit first comes into volume 12 is noted.
        The lift counts only while the driver waits for it or walks to it. The first tick that finds the unit in volume 0 then
        begins a count of 60 ticks, which goes on when the unit leaves the volume. Once these are over, the lift goes up at the
        first tick that finds the unit in the volume, and takes it along."""
        if self.level == 2 and not self.lift_up and self.inside(0) and \
                driver.s.get("l2", {}).get("phase") in ("wait3", "walk3"):
            self.in0_since = self.in0_since or self.T
            if self.T >= self.in0_since + 60:
                self.lift_up = True
                self.pos[2] = self.height(self.pos[0], self.pos[1])
        if self.level == 3 and self.inside(12) and self.in12 is None:
            self.in12 = self.T

    def note_the_giving_back(self, driver):
        """Note where the unit is 27 ticks after the driver gives back the script's lines, and later open the third level.
        Each note says whether the unit is in the volume that the second level waits for: 5, then 0, then 3.
        The third level begins with its opening scene at the first sample more than 400 ticks after the last note.
        Its play begins 5 seconds later."""
        phase = driver.s.get("l2", {}).get("phase")
        if phase == "wait0" and self.inside5_at_give_back is None:
            self.inside5_at_give_back = self.inside(5)
        if phase == "wait3" and self.inside0_at_give_back is None:
            self.inside0_at_give_back = self.inside(0)
        if self.given_back_T is None and not driver.held and phase == "done":
            self.given_back_T = self.T
            self.inside3_at_give_back = self.inside(3)
        if self.given_back_T is not None and self.T > self.given_back_T + 400:
            self.level, self.level_T, self.play_T = 3, self.T, self.T + 5 * self.RATE
            self.pos, self.stick = [0.0, 0.0, 0.0], (0.0, 0.0)


def walked(position, yaw, stick, step):
    """Return the x and y that a unit at this position comes to by a step on foot: the stick's right and forward count
    from its view, yaw in radians."""
    right, forward = stick
    return (position[0] + step * (forward * math.cos(yaw) + right * math.sin(yaw)),
            position[1] + step * (forward * math.sin(yaw) - right * math.cos(yaw)))


def move_on_foot(position, yaw_degrees, stick, step):
    """Move the unit by a step on foot, with nothing in its way."""
    position[:2] = walked(position, math.radians(yaw_degrees), stick, step)


class ScriptedPad:
    """Read the driver's lines in batches and apply the stick and trigger changes shared by fights and rides.
    Each simulation supplies step_made to handle what only it needs from a line."""

    READ_INTERVAL = 0.05   # seconds

    def __init__(self, fps):
        self.fps = fps
        self.wait, self.steps, self.made = [], [], 0
        self.stick, self.feet, self.trigger = (0.0, 0.0), (0.0, 0.0), False

    def schedule_lines(self, now):
        """Count delays from the start of this read, with at most one game tick per frame."""
        due = now
        for line in self.wait:
            delay, *words = line.split()
            if delay.endswith("t"):
                due += float(delay[1:-1]) / min(self.fps, TICKS_PER_SECOND)
            else:
                due += float(delay[1:])
            self.made += 1
            self.steps.append((due, self.made, words))
        self.wait.clear()

    def apply_due_steps(self, now):
        """Apply due steps in time order. A drop cancels pending steps from earlier lines, even in this batch."""
        for step in sorted(self.steps):
            due, line, words = step
            if due > now or step not in self.steps:
                continue
            self.steps.remove(step)
            if words[0] == "drop":
                self.steps = [pending for pending in self.steps if pending[1] > line]
            elif words[:2] == ["stick", "right"]:
                self.stick = (float(words[2]), float(words[3]))
            elif words[:2] == ["stick", "left"]:
                self.feet = walk_of(*words[2:])
            elif words[1] == "right-trigger":
                self.trigger = words[0] == "down"
            self.step_made(line, words, now)


class ToyAim(ScriptedPad):
    """Test the driver's aim against a moving target that changes direction.
    The look stick uses the game's dead zone and stretches, with a made-up turn curve and speeds.
    Read the script on the first frame and then at least 0.05 seconds apart. Apply each step when due.

    fight_shares() returns two fractions of the requested duration. The first counts time on target.
    The second counts time on target with the trigger held. Both count the whole last frame."""

    CURVE, THRESHOLD, RAMPS, SPEED = [0.0, 0.07, 0.15, 0.35, 1.0], 0.9, ((0.4, 2.0), (0.4, 1.6)), (120.0, 60.0)

    def __init__(self, drive, seed, fps=27.0, slow=0.0):
        super().__init__(fps)
        self.rnd, self.slow = random.Random(seed), slow
        self.sent, self.told = 0, []
        self.driver = drive.Driver(self.send, lambda: "", lambda t: None, [], drive.parse_opts([]))
        self.driver.s.update(origin=(0.0, 0.0, 0.0), start_facing=0.0, team=1, vitality=Vitality(1, 1, 1, 0.6), goal=0, passed=[])
        self.yaw, self.pitch, self.held = self.rnd.uniform(-170, 170), self.rnd.uniform(-20, 20), [0.0, 0.0]
        self.pos = [0.0, 0.0, 0.0]

    def send(self, lines):
        """Return the last line number so the driver can match a turn with the frame that applied it."""
        self.wait.extend(lines)
        self.sent += len(lines)
        return self.sent

    def step_made(self, line, words, now):
        """Record the line and time for the driver's next sample."""
        self.told.append((line, now))

    @staticmethod
    def stretched(x, y):
        """The two axes as the game has them after its dead zone and both its stretches
        (input_apply_layouts, 185be0)."""
        x, y = (0.0 if abs(v) <= look.DEAD else
                math.copysign((abs(v) - look.DEAD) / (1.0 - look.DEAD), v) for v in (x, y))
        if x or y:
            by = math.hypot(x, y) / max(abs(x), abs(y))
            x, y = (max(-1.0, min(1.0, v * by)) for v in (x, y))
        if abs(x) > 0.1 and abs(y) > 0.1:
            slope = min(abs(x), abs(y)) / max(abs(x), abs(y))
            x, y = (max(-1.0, min(1.0, v * math.sqrt(1.0 + slope * slope))) for v in (x, y))
        return x, y

    def target_offset(self, target):
        """Return the horizontal angle from the view to the target in degrees."""
        return geometry.half_turn(geometry.bearing(self.pos, target) - self.yaw)

    def walk_and_turn(self, target, rule, dt, ticks):
        """Walk for this frame and turn the view. If slowdown is enabled, use the angle before moving
        to decide whether to slow the turn near the target."""
        near = abs(self.target_offset(target)) < 8.0
        move_on_foot(self.pos, self.yaw, self.feet, geometry.SPEED * ticks)
        for k, v in enumerate(self.stretched(*self.stick)):
            full = abs(v) >= self.THRESHOLD
            was = self.held[k] if full else 0.0
            self.held[k] = was + dt if full else 0.0
            turn = rule.turn(k, v, dt, was) * (1.0 if v > 0 else -1.0) * (1.0 - self.slow * near)
            if k == 0:
                self.yaw -= turn
            else:
                self.pitch = max(-85.0, min(85.0, self.pitch + turn))

    def aim_hits(self, target, distance):
        """Test the new aim against the target's angular size at the distance before the step."""
        center_height, half_width, half_height = -0.25, 0.22, 0.35
        high = math.degrees(math.atan2(center_height, distance)) - self.pitch
        return (abs(self.target_offset(target)) < math.degrees(math.atan2(half_width, distance)) and
                abs(high) < math.degrees(math.atan2(half_height, distance)))

    def fight_shares(self, seconds=6.0):
        """Run one fight of this many seconds and return the two fractions that the class comment describes.
        Each frame moves the target, makes the script steps that are due, walks the unit, turns the view and scores
        the aim. The aim is on the target within 0.22 to the side and 0.35 up or down of a point 0.25 below the view's
        level, at the target's distance. At each sample the driver gets new readings and goes on with the fight."""
        rnd = self.rnd
        rule = look.Look(self.CURVE, self.THRESHOLD, self.RAMPS, self.SPEED)
        # When moving, the target covers 1.2 units per real second at 30 fps or more.
        # Below 30 fps, its speed falls in proportion to the configured frame rate.
        target_speed = 1.2 * min(1.0, self.fps / TICKS_PER_SECOND)
        far, turned, way, t, tick = rnd.uniform(2.5, 7.0), rnd.uniform(-3, 3), 1, 0.0, 1000.0
        sample, read, good, fired, pace = 0.0, 0.0, 0.0, 0.0, []
        while t < seconds:
            dt = rnd.uniform(0.8, 1.25) / self.fps
            ticks = min(1.0, dt * TICKS_PER_SECOND)
            t, tick = t + dt, tick + ticks
            way = rnd.choice((-1, 0, 1)) if rnd.random() < 0.7 * dt else way
            turned += way * target_speed * dt / far
            target = (far * math.cos(turned), far * math.sin(turned), 0.0)
            if t >= read:
                read = t + self.READ_INTERVAL
                self.schedule_lines(t)
            self.apply_due_steps(t)
            distance = math.dist(target, self.pos)
            self.walk_and_turn(target, rule, dt, ticks)
            hit = self.aim_hits(target, distance)
            good, fired = good + dt * hit, fired + dt * (hit and self.trigger)
            pace.append(PaceSample(t, tick))
            if t >= sample:
                sample, dr = t + max(0.12, FIGHT_TICKS / min(self.fps, TICKS_PER_SECOND)), self.driver
                y, p = math.radians(self.yaw), math.radians(self.pitch)
                dr.s.update(pace_samples=pace[-150:], hit_at=int(tick), actors=[Actor(0, 60, 3, target, 3, 2.0 - 0.2 * fired)],
                            view=(self.yaw, self.pitch))
                dr.look, dr.look_held, dr.now = rule, tuple(self.held), t
                dr.steps_made(t, self.told)
                del self.told[:]
                dr.fight(t, int(tick), tuple(self.pos), (math.cos(y) * math.cos(p), math.sin(y) * math.cos(p),
                                                        math.sin(p)))
        return good / seconds, fired / seconds


class ToyRide(ScriptedPad):
    """Test how the driver finds, boards and drives a vehicle. The script works as in ToyAim.
    Hold the action button beside a seat to board. The look stick turns the view at a fraction
    of its speed on foot. The vehicle turns towards the view and the move stick drives it; the
    fifth level's goes where the stick points, counted from the view.

    wall((x, y)) blocks a move. other is another vehicle's (kind, position).
    rock is an ((x, y), radius) pair. Driving into it tips the vehicle.
    goal is the goal the driver begins at. A goal of the fifth level picks that level's vehicle.
    share is the part of its speed on foot that the view keeps in the seat.
    taken means that somebody already sits in the vehicle.
    flags holds two flag words, for a wreck and for a vehicle closed to players. Nobody can board unless both are 0."""

    # KIND is the vehicle's number in the table of vehicle types.
    # TAGS is the address of that table in memory().
    KIND, TAGS = 2, 0x100000
    POOL, UNIT, CAR, OTHER_CAR = 0x1000, 0x200000, 0x201000, 0x202000
    # Each seat gives the marker's (forward, left) offset in the vehicle, its facing angle,
    # the allowed angle of approach and how far the unit may look away from the marker, in degrees.
    SEATS = {0: (((0.07, 0.26), 80.0, 70.0, 70.0),), 2: (((0.18, 0.0), 180.0, 110.0, 60.0),)}
    TICK = 1.0 / TICKS_PER_SECOND
    # The speeds of the fourth level's vehicle and of the fifth's with the stick at full, in distance a tick. The fifth's
    # goes backward when the stick points at least REVERSES_FROM degrees away from its front.
    FASTEST, FIFTH_FASTEST, REVERSES_FROM = 0.25, 0.16, 110.0
    # (the fifth level's: two doors)
    SEATS5 = {0: (((-0.03, 0.18), 90.0, 80.0, 70.0), ((-0.03, -0.18), -90.0, 80.0, 70.0))}

    def __init__(self, drive, unit, vehicle, goal=1053, wall=None, share=0.6, taken=False, opts=(),
                 other=None, rock=None, flags=(0, 0)):
        super().__init__(TICKS_PER_SECOND)
        self.rock, self.up, self.least, self.flags = rock, 1.0, 1.0, flags
        self.other, self.place_no = other, 0                    # (which of the vehicle's seats the button takes)
        self.t, self.tick, self.logs = 10.0, 5000.0, []
        self.pos, self.yaw, self.pitch = list(unit), 90.0, 0.0
        self.at, self.head, self.speed, self.wall, self.share = list(vehicle), -100.0, 0.0, wall, share
        self.seat, self.taken, self.hold = None, taken, None
        self.boxes, self.fired, self.spot = [], 0, True         # (spot: whether it turns while it stands)
        self.driver = dr = drive.Driver(self.send, lambda: "", self.logs.append, [], drive.parse_opts(list(opts)))
        dr.memory, dr.s["level_seen_at"], dr.s["play"] = self.memory, 0.5, 1.0
        dr.begin_level(1.0, 4990, self.pos, goal, "a check")
        dr.s["passed"] = [(g, 900) for g, _ in dr.s["passed"]]
        self.look = dr.look = look.Look(ToyAim.CURVE, ToyAim.THRESHOLD, ToyAim.RAMPS, ToyAim.SPEED)
        self.fifth = goal >= level5.THOUSAND
        if self.fifth:
            self.KIND = 0

    def send(self, lines):
        self.wait.extend(lines)

    def by_seat(self):
        """Whether the unit meets the simulation's distance and horizontal angle limits for boarding."""
        h = math.radians(self.head)
        for (ahead, left), way, side, sight in (self.SEATS5 if self.fifth else self.SEATS)[self.KIND]:
            mark = (self.at[0] + ahead * math.cos(h) - left * math.sin(h), self.at[1] + ahead * math.sin(h) +
                    left * math.cos(h))
            to = geometry.bearing(self.pos, mark)
            if math.dist(self.pos, (*mark, self.at[2])) <= (1.75 if self.fifth else 1.25) and \
                    abs(geometry.half_turn(to - self.yaw)) <= sight and \
                    abs(geometry.half_turn(to + 180.0 - self.head - way)) <= side:
                return True
        return False

    def memory(self, address, size):
        """Read from the object pool at 0x1000, the types at TAGS or the objects from 0x200000.
        Pool slots 5, 9 and 12 hold the unit, its vehicle and the optional second vehicle."""
        header = objects.POOL_HEADER
        heads = bytearray(header.size * watches.POOL_SIZE)
        header.pack_into(heads, header.size * 5, 0x77, 1, objects.UNIT, 0, self.UNIT)
        header.pack_into(heads, header.size * 9, 0x99, 1, objects.VEHICLE, 0, self.CAR)
        none = 0xffffffff
        unit, car, big = bytearray(0x400), bytearray(0x400), bytearray(0x400)
        if self.other:
            header.pack_into(heads, header.size * 12, 0xaa, 1, objects.VEHICLE, 0, self.OTHER_CAR)
            struct.pack_into("<IIIIIII", big, 0, 0xe0000 + self.other[0], 0, 0, none, none, none, 0)
            struct.pack_into("<12f", big, objects.PLACE, *self.other[1], 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0)
        struct.pack_into("<IIIII", unit, 0, 0xabc, 0, 0, none, none)
        struct.pack_into("<h", unit, objects.SEAT, 0 if self.seat or self.taken else -1)
        struct.pack_into("<IIIII", car, 0, 0xe0000 + self.KIND, 0, 0, none,
                         pool_handle(0x77, 5) if self.seat or self.taken else none)
        struct.pack_into("<I", car, objects.PARENT, none)
        h = math.radians(self.head)
        struct.pack_into("<12f", car, objects.PLACE, *self.at, math.cos(h), math.sin(h), 0.0, 0.0, 0.0, self.up,
                         self.speed * math.cos(h), self.speed * math.sin(h), 0.0)
        struct.pack_into("<H", car, objects.WRECK[0], self.flags[0])
        # The second byte of this flags word holds objects.CLOSED.
        struct.pack_into("<I", car, 0x134, self.flags[1])
        types = b"".join(struct.pack("<II", 0, 0xe0000 + k) + bytes(0x20) for k in range(8))
        parts = ((self.POOL, heads), (self.TAGS, types), (self.UNIT, unit), (self.CAR, car), (self.OTHER_CAR, big))
        return read_memory_range(parts, address, size)

    def reads(self):
        y, p, h = math.radians(self.yaw), math.radians(self.pitch), math.radians(self.head)
        r = {watches.VOLUMES: level5.VOLUMES if self.fifth else level4.VOLUMES,
             watches.PLACE: struct.pack("<3f", *(self.pos if not self.seat else (0.0, 0.0, 0.3))),
             watches.FACING: struct.pack("<3f", math.cos(y) * math.cos(p), math.sin(y) * math.cos(p), math.sin(p)),
             watches.VITALITY: struct.pack("<4f", 30.0, 70.0, 1.0, 1.0), look.VIEW: struct.pack("<2f", y, p),
             watches.POOL: self.POOL, watches.VEHICLE_TYPES: self.TAGS,
             watches.RIDE: pool_handle(0x99, 9) if self.seat else 0xffffffff,
             watches.RIDE_SEAT: self.place_no if self.seat else NO_SEAT}
        if self.seat:
            r.update(zip(watches.RIDE_READS[2:], (struct.pack("<3f", *v) for v in (
                self.at, (math.cos(h), math.sin(h), 0.0), (0.0, 0.0, self.up),
                (self.speed * math.cos(h), self.speed * math.sin(h), 0.0)))))
        boxes = {n: (tuple(c - half for c in center), (2 * half,) * 3) for n, center, half in self.boxes}
        r.update(box_reads(boxes))
        return r

    def run(self, seconds, until=None):
        """Run in whole ticks until the requested time elapses.
        Sample the driver on the first tick and then at least 0.2 seconds apart.
        Stop when until(self) is true. Return False only if the time runs out before that happens."""
        end = sample = read = self.t
        end += seconds
        while self.t < end:
            self.t, self.tick = self.t + self.TICK, self.tick + 1.0
            if self.t >= read:
                read = self.t + self.READ_INTERVAL
                self.schedule_lines(self.t)
            self.apply_due_steps(self.t)
            self.turn_view()
            if self.hold and self.tick >= self.hold - 10:           # (held long enough: into the seat, or out of it)
                self.hold = None
                self.button_held()
            if self.seat:
                self.drive()
            else:
                move_on_foot(self.pos, self.yaw, self.feet, geometry.SPEED)
            if self.t >= sample:
                sample = self.t + 0.2
                self.driver.sample(self.t, int(self.tick), self.reads())
            if until and until(self):
                return True
        return until is None

    def step_made(self, line, words, now):
        """Time a hold of the action button to board or leave the vehicle."""
        if words[1:2] == ["x-button"]:
            self.hold = self.tick + int(words[2][:-1])

    def turn_view(self):
        side, up = (math.copysign(self.look.turn(k, v, self.TICK, 0.0), v) * (self.share if self.seat else 1.0)
                    for k, v in enumerate(ToyAim.stretched(*self.stick)))
        self.yaw, self.pitch = self.yaw - side, max(-85.0, min(85.0, self.pitch + up))

    def out(self):
        """Out of the seat, 1.2 units along the world's positive x axis from the vehicle."""
        self.seat, self.pos = None, [self.at[0] + 1.2, self.at[1], self.at[2]]

    def button_held(self):
        """Apply a held action button to the vehicle.
        A seated player gets out. A player on foot can turn a nearby tipped vehicle upright
        or board an available seat from the right position and angle."""
        if self.seat:
            self.out()
        elif self.up < 0.6:
            self.up = 1.0 if math.dist(self.pos, self.at) < 1.3 else self.up
        elif self.by_seat() and not self.taken and self.flags == (0, 0):
            self.seat = 1

    def drive(self):
        """A tick in the seat. The fourth level's vehicle turns to where the view points and goes forward or backward by the
        stick. The fifth level's turns to where the stick points, counted from the view, or drives there backward if that
        is REVERSES_FROM degrees or more from its front.
        A wall stops it. The rock stops it and tips it a little more each tick when the stick points forward
        and the move would take it farther onto the rock. Otherwise it rights itself a little each tick until upright.
        Once on its side it puts the unit out. Else it goes on, at the height of the road."""
        way, push = self.yaw, self.feet[1]
        if self.fifth and any(self.feet):       # (it goes where the stick points, counted from the view; backward too)
            way, push = self.yaw - math.degrees(math.atan2(*self.feet)), math.hypot(*self.feet)
            if abs(geometry.half_turn(way - self.head)) >= self.REVERSES_FROM:
                way, push = way + 180.0, -push
        elif self.fifth:
            way = self.head
        off = geometry.half_turn(way - self.head)
        self.head += max(-4.0, min(4.0, off)) * (1.0 if self.spot else min(1.0, abs(self.speed) / 0.1))
        self.speed += max(-0.01, min(0.01, (self.FIFTH_FASTEST if self.fifth else self.FASTEST) * push - self.speed))
        h = math.radians(self.head)
        to = (self.at[0] + self.speed * math.cos(h), self.at[1] + self.speed * math.sin(h))
        on_rock = self.rock and self.feet[1] > 0.0 and math.dist(to, self.rock[0]) < min(
            self.rock[1], math.dist(self.at[:2], self.rock[0]))
        self.up = max(-1.0, self.up - 0.04) if on_rock else min(1.0, self.up + 0.03)
        self.least = min(self.least, self.up)
        if self.up <= 0.0:
            self.out()
        if self.wall and self.wall(to) or on_rock:
            self.speed = 0.0
        else:
            self.at[:2] = to
            q = [a - b for a, b in zip(self.at, level4.START)]
            self.at[2] = level4.START[2] + min(level5.ROAD if self.fifth else level4.ROAD,
                                               key=lambda r: geometry.flat(r, q) + abs(r[2] - q[2]))[2]
        self.fired += self.trigger


class MadeUpMap:
    """A map for ways.py with two floors separated by a gap of 4 and a rise of 1.
    A wall blocks most of the first floor. A machine's tilted arm bridges the gap.
    self.frame gives the starting position and facing in world coordinates."""

    BASE, FAR = 0x80060000, 0x81000000
    STRUCTURE_FILE_OFFSET = 0x40000
    SCENARIO, MACHINE, MODEL, COLLISION = 0x73636e72, 0x6d616368, 0x686c6d74, 0x636f6c6c

    def __init__(self):
        self.frame = Frame((10.0, 20.0, 5.0), math.radians(90.0))
        self.tags, self.near = bytearray(map_file.TAGS_HEADER), bytearray(16)
        entries = self.put(self.tags, self.BASE, bytes(map_file.INSTANCE * 4))
        # the arm: two nodes, the second turned a little about its own x, the shape flat in its frame
        tilt = math.atan2(1.0, 4.0) / 2.0
        shape = bytearray(0x34)
        mesh = self.mesh(self.tags, self.BASE,
                         [[(-1.0, -2.1, 0.0), (1.0, -2.1, 0.0), (1.0, 2.1, 0.0), (-1.0, 2.1, 0.0)]])
        arm = self.put(self.tags, self.BASE, struct.pack("<hh", 1, 0) + mesh)
        looks = self.put(self.tags, self.BASE, struct.pack("<IiI", 0, 1, arm))
        region = self.put(self.tags, self.BASE, struct.pack("<IiI", 0, 1, looks))
        struct.pack_into("<iI", shape, map_file.COLLISION_REGIONS, 1, region)
        coll = self.put(self.tags, self.BASE, shape)
        rows = [((-1, 1, -1, 0), (0.0, 0.0, 0.5), (0.0, 0.0, 0.0, 1.0)),
                ((0, -1, -1, 0), (0.0, 0.0, 0.0), (-math.sin(tilt), 0.0, 0.0, math.cos(tilt)))]
        nodes = self.put(self.tags, self.BASE, b"".join(
            struct.pack("<I4h3f4f", 0, *(a + b + c)).ljust(map_file.NODE_SIZE, b"\0") for a, b, c in rows))
        model = bytearray(map_file.MODEL_COLLISION_SPAN)
        struct.pack_into("<2I", model, 8, self.COLLISION, 3)
        struct.pack_into("<iI", model, map_file.NODES, 2, nodes)
        hlmt = self.put(self.tags, self.BASE, model)
        kind = bytearray(map_file.MACHINE_MODEL_SPAN)
        struct.pack_into("<f", kind, 4, 2.5)            # the machine's radius: ways.py --list prints twice as much
        struct.pack_into("<2I", kind, 52, self.MODEL, 2)
        mach = self.put(self.tags, self.BASE, kind)
        # the level: a machine turned a quarter in the start's frame, one type, three volumes, one structure
        level = bytearray(0x400)
        place = self.frame.world((6.0, 0.0, 0.0))
        machine = bytearray(map_file.MACHINE_SIZE)
        struct.pack_into("<hhI3ff", machine, 0, 0, 7, 0, *place, math.radians(180.0))
        struct.pack_into("<I", machine, map_file.MACHINE_FLAGS, map_file.MACHINE_NOT_AUTOMATIC)
        machine_type = struct.pack("<2I", self.MACHINE, 1).ljust(map_file.TYPE_SIZE, b"\0")
        weapons = b"".join(struct.pack("<2hI3f", kind, number, 0, *self.frame.world(q)).ljust(map_file.WEAPON_SIZE, b"\0")
                           for kind, number, q in ((1, -1, (3.0, -1.0, 0.2)), (0, 9, (30.0, 0.0, 0.0))))
        # The third volume hangs on the machine.
        boxes = b"".join(struct.pack("<4xhh4x3f3f3f3f", 7 if k == 2 else -1, 0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0,
                                     *self.frame.world((k, 0.0, 0.0)), 1.0, 1.0, 1.0).ljust(watches.VOLUME_SIZE, b"\0")
                         for k in range(3))
        far = self.structure()
        structure = struct.pack("<3I", self.STRUCTURE_FILE_OFFSET, len(self.near), self.FAR)
        for at, n, data in ((map_file.MACHINES, 1, machine), (map_file.TYPES, 1, machine_type),
                            (map_file.WEAPONS, 2, weapons), (map_file.VOLUMES, 3, boxes),
                            (map_file.STRUCTURES, 1, structure.ljust(map_file.STRUCTURE_SIZE, b"\0"))):
            struct.pack_into("<iI", level, at, n, self.put(self.tags, self.BASE, data))
        level[0x300:0x30c] = b"a map's name"
        scenario = self.put(self.tags, self.BASE, level)
        groups = ((self.SCENARIO, scenario), (self.MACHINE, mach), (self.MODEL, hlmt), (self.COLLISION, coll))
        for i, (group, address) in enumerate(groups):
            struct.pack_into("<4I", self.tags, entries - self.BASE + map_file.INSTANCE * i, group, i, address, 0)
        struct.pack_into("<IiIi", self.tags, 0, self.BASE + map_file.TAGS_HEADER, 0, entries, 0)
        struct.pack_into("<2I", self.near, 0, 0, far)
        head = bytearray(0x200)
        struct.pack_into("<4I", head, map_file.TAG_PLACE, len(head), len(self.tags), 0, len(self.tags))
        self.data = bytes(head + self.tags).ljust(self.STRUCTURE_FILE_OFFSET, b"\0") + bytes(self.near)

    @staticmethod
    def put(where, base, data):
        """Append data on a 16-byte boundary and return its address in the map's memory."""
        where.extend(b"\0" * (-len(where) % 16))
        at = base + len(where)
        where.extend(data)
        return at

    def mesh(self, where, base, faces):
        """Append the mesh to where and return its 0x40-byte header.
        Each input face must have four corners. Each face gets its own edges and corners."""
        planes, rows, edges, points = b"", b"", b"", b""
        for i, face in enumerate(faces):
            a, b, c = face[:3]
            u, v = [b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]
            n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
            size = math.sqrt(sum(x * x for x in n))
            n = [x / size for x in n]
            planes += struct.pack("<4f", *(n + [sum(x * y for x, y in zip(n, a))]))
            rows += struct.pack("<hHBBh", i, 4 * i, 0, 0, 0)
            edges += b"".join(struct.pack("<4H2h", 4 * i + k, 4 * i + (k + 1) % 4, 4 * i + (k + 1) % 4, 0, i, -1)
                              for k in range(4))
            points += b"".join(struct.pack("<4f", *(tuple(p) + (0.0,))) for p in face)
        head = bytearray(0x40)
        for at, data, one in ((0x08, planes, 16), (0x28, rows, 8), (0x30, edges, 12), (0x38, points, 16)):
            struct.pack_into("<iI", head, at, len(data) // one, self.put(where, base, data))
        return bytes(head)

    def structure(self):
        w = self.frame.world
        faces = [[w(q) for q in face] for face in (
            [(0.0, -2.0, 0.0), (4.0, -2.0, 0.0), (4.0, 2.0, 0.0), (0.0, 2.0, 0.0)],
            [(8.0, -2.0, 1.0), (12.0, -2.0, 1.0), (12.0, 2.0, 1.0), (8.0, 2.0, 1.0)],
            [(2.0, -2.0, 0.0), (2.0, 1.0, 0.0), (2.0, 1.0, 2.0), (2.0, -2.0, 2.0)])]
        bsp = bytearray(0x200)
        struct.pack_into("<I", bsp, 0x18, self.put(self.near, self.FAR, self.mesh(self.near, self.FAR, faces)))
        return self.put(self.near, self.FAR, bsp)
