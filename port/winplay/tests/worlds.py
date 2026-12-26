"""port/winplay/tests/worlds.py: stand-ins for the first two levels: a control to use, a guide to follow, volumes on two
floors."""

import struct

from winplay import geometry


class ScriptMemory:
    """A made-up process memory for script_reader: bytes at addresses, read through a file-like object as the watcher's /proc
    memory is (seek, then read). A read stops at the first missing byte and leaves the address unchanged."""

    def __init__(self):
        self.bytes, self.at, self.fail = {}, 0, False

    def put(self, addr, data):
        for i, b in enumerate(data):
            self.bytes[addr + i] = b

    def word(self, addr, value):
        self.put(addr, struct.pack("<I", value & 0xffffffff))

    def seek(self, addr):
        if self.fail:
            raise RuntimeError("a made-up fault")
        self.at = addr

    def read(self, n):
        got = bytearray()
        for i in range(n):
            b = self.bytes.get(self.at + i)
            if b is None:
                break
            got.append(b)
        return bytes(got)


class DeviceWorld:
    """A stand-in level for the device answer: a player whose turn and up-down angle the right stick moves and whose
    place the left stick moves, one step for each of the game's reads (a frame every FRAME seconds). A control with a
    bounding sphere, the flag 0.49 from it, normally in front, and the action button setting the device group when the game
    would take the control as its target (a segment one unit long from the eyes along the view meets the sphere, from the
    front). The pad reads the lines the harness adds as port/runtime does: "+0" at the next read, "+Nr" N reads after the
    line before was made, a press held its reads; each step made is noted by its line. TURN is the turn angle a read of the
    stick fully right makes (negative: the stick turns the other way); PITCH as much up for the stick up."""

    FRAME = 0.2

    def __init__(self, start, turn=-6.0, pitch=4.0, kind=8, walk=0.06, yaw=0.0, power_group=1.0, switched_at=None,
                 flag_side=0.0, forward=True, switch_within=None):
        import math
        self.math = math
        self.centre, self.radius = [10.0, 5.0, 1.0], 0.3
        self.front = 200.0      # the control's front faces this turn angle; the flag is 0.49 from it, FLAG_SIDE
                                # degrees round from the front
        self.forward = forward  # the control's forward vector is read
        a = math.radians(self.front + flag_side)
        self.flag = [self.centre[0] + 0.49 * math.cos(a), self.centre[1] + 0.49 * math.sin(a), 0.4]
        self.eye, self.yaw, self.pitch = list(start), yaw, 0.0
        self.turn, self.pitch_read, self.kind, self.walk = turn, pitch, kind, walk
        self.sticks = {"left": (0.0, 0.0), "right": (0.0, 0.0)}
        self.queue = []         # [(line, action, words, reads after the line before)]
        self.wait = 0           # reads before the queue's first step is made
        self.made_lines, self.ready = {}, True
        self.held, self.held_line = 0, None
        self.downs, self.pressed = set(), None      # the buttons held down until an up
        self.group, self.uses = 0.0, 0
        self.power_group = power_group  # the control's power group's value: usable only at 1.0
        self.switched_at = switched_at  # and set to 1.0 at this second (the level's script switches it on)
        self.switch_within = switch_within  # or once the player stands this near its centre, on its front
        self.reads, self.t = 0, 0.0

    def second(self, now=None):
        return now

    def reads_of(self, amount):
        """A hold or a time in reads: "Nr", or "Nt" in the game's ticks (30 a second), ticks giving at least one read."""
        if amount.endswith("t"):
            return max(1, int(round(int(amount[:-1]) / 30.0 / self.FRAME)))
        return int(amount.rstrip("r"))

    def play(self, now, steps):
        for step in steps:
            when = step[4] if len(step) > 4 and step[4] else "+0"
            n = self.reads_of(when[1:]) if when[-1] in "rt" else 0
            if not self.queue:
                self.wait = n
            self.queue.append((step[0], step[1], step[2], n))
        return [step[0] for step in steps]

    def look_part(self, v):
        """The look stick at V as a part of the view's whole turn."""
        return 0.0 if abs(v) < 0.3 else v

    def direction(self):
        m = self.math
        p, y = m.radians(self.pitch), m.radians(self.yaw)
        return [m.cos(p) * m.cos(y), m.cos(p) * m.sin(y), m.sin(p)]

    def _note(self, line):
        self.made_lines[line] = (self.t, self.made_lines.get(line, (0, 0))[1] + 1)

    def target_taken(self):
        """segment_intersects_sphere and control_is_usable_from_direction's tests, as the game makes them for the action
        button's target."""
        d = self.direction()
        delta = [e - c for e, c in zip(self.eye, self.centre)]
        c = sum(x * x for x in delta) - self.radius ** 2
        if c >= 0:
            b = sum(x * y for x, y in zip(delta, d))
            if b >= 0:
                return False
            disc = b * b - c
            e = -1.0 - b
            if disc <= 0 or (e >= 0 and disc <= e * e):
                return False
        a = self.math.radians(self.front)
        return d[0] * self.math.cos(a) + d[1] * self.math.sin(a) <= 0.0

    def read(self):
        """One of the game's reads: the steps due are made, then the sticks and the action button act for a frame."""
        self.reads += 1
        self.t = round(self.t + self.FRAME, 3)
        if self.switched_at is not None and self.t >= self.switched_at:
            self.power_group = 1.0
        if self.switch_within is not None:
            m = self.math
            dx, dy = self.eye[0] - self.centre[0], self.eye[1] - self.centre[1]
            side = (m.degrees(m.atan2(dy, dx)) - self.front + 180.0) % 360.0 - 180.0
            if m.hypot(dx, dy) <= self.switch_within and abs(side) <= 30.0:
                self.power_group = 1.0
        while self.queue:
            if self.wait > 0:
                self.wait -= 1
                if self.wait > 0:
                    break
            line, action, words, _ = self.queue.pop(0)
            if action == "stick":
                self.sticks[words[0]] = (float(words[1]), float(words[2]))
            elif action == "press":
                self.held, self.held_line = self.reads_of(words[1]), line
            elif action == "down":
                self.downs.add(words[0])
            elif action == "up":
                self.downs.discard(words[0])
            self._note(line)
            if self.queue:
                self.wait = self.queue[0][3]
                if self.wait:
                    break
        rx, ry = self.sticks["right"]
        lx, ly = self.sticks["left"]
        dead = lambda v: 0.0 if abs(v) < 0.3 else v
        self.yaw = (self.yaw + self.look_part(rx) * self.turn + 180.0) % 360.0 - 180.0
        self.pitch = max(-85.0, min(85.0, self.pitch + self.look_part(ry) * self.pitch_read))
        m = self.math
        y = m.radians(self.yaw)
        step = [dead(ly) * m.cos(y) + dead(lx) * m.sin(y), dead(ly) * m.sin(y) - dead(lx) * m.cos(y)]
        moved = [self.eye[0] + step[0] * self.walk, self.eye[1] + step[1] * self.walk]
        # the control's body stops the player 0.4 from its centre
        if ((moved[0] - self.centre[0]) ** 2 + (moved[1] - self.centre[1]) ** 2) ** 0.5 >= 0.4:
            self.eye[0], self.eye[1] = moved
        self.pressed = self.held_line if self.held else None    # the line of the press this read had down
        if self.held:
            if self.target_taken() and self.kind == 8 and self.power_group == 1.0:
                self.group = 1.0
                self.uses += 1
            self.held -= 1
            if not self.held:
                self._note(self.held_line)

    def values(self):
        # by device_specs()'s roles: point, direction, flag, type, centre, radius, place, forward, device flags, power
        # group (a handle: group 151 with a salt), position group, control flags, group flags, group
        a = self.math.radians(self.front)
        # (the level's control's forward tilts down: laid flat it is 0.71 long)
        forward = [0.71 * self.math.cos(a), 0.71 * self.math.sin(a), -0.71] if self.forward else None
        return [list(self.eye), self.direction(), list(self.flag), self.kind, list(self.centre), self.radius,
                [self.centre[0], self.centre[1], 0.4], forward, 0,
                0x5a5a0000 + 151, 0x5a5b0000 + 6, 0, 0, self.group]


DEVICE_COLS = {"point": 0, "direction": 1, "flag": 2, "type": 3, "centre": 4, "radius": 5, "place": 6,
               "forward": 7, "device flags": 8, "power group": 9, "position group": 10, "control flags": 11,
               "group flags": 12, "group": 13}


class FollowWorld(DeviceWorld):
    """DeviceWorld with the level's guide: it stands at its first place, then from LEAVES seconds walks the way's corners at
    SPEED a second; its place reads at the origin while GONE (no object yet). BOX: [x0, y0, x1, y1], a block the player
    cannot walk into."""

    def __init__(self, start, guide=(12.0, 2.0), way=(), leaves=1e9, speed=0.4, box=None, gone=False, **world):
        DeviceWorld.__init__(self, start, **world)
        self.guide = [guide[0], guide[1], 1.0]
        self.way, self.leaves, self.speed, self.box, self.gone = [list(p) for p in way], leaves, speed, box, gone

    def read(self):
        before = list(self.eye)
        DeviceWorld.read(self)
        b = self.box
        if b and b[0] <= self.eye[0] <= b[2] and b[1] <= self.eye[1] <= b[3]:
            self.eye = before
        if self.t >= self.leaves and self.way:
            left = self.speed * DeviceWorld.FRAME
            while left > 0 and self.way:
                tx, ty = self.way[0]
                dx, dy = tx - self.guide[0], ty - self.guide[1]
                n = (dx * dx + dy * dy) ** 0.5
                if n <= left:
                    self.guide[0], self.guide[1] = tx, ty
                    self.way.pop(0)
                    left -= n
                else:
                    self.guide[0] += dx / n * left
                    self.guide[1] += dy / n * left
                    left = 0

    def values(self):
        return DeviceWorld.values(self) + [[0.0, 0.0, 0.0] if self.gone else list(self.guide), 0]

    def to_guide(self):
        return ((self.eye[0] - self.guide[0]) ** 2 + (self.eye[1] - self.guide[1]) ** 2) ** 0.5


def volume_box(centre, turn, extents):
    """A trigger volume's position, forward and up for a box of EXTENTS whose middle is CENTRE, its forward turned TURN
    degrees (flat, up the world's up)."""
    import math
    a = math.radians(turn)
    forward, up = [math.cos(a), math.sin(a), 0.0], [0.0, 0.0, 1.0]
    left = geometry.cross(up, forward)
    position = [centre[i] - 0.5 * (extents[0] * forward[i] + extents[1] * left[i] + extents[2] * up[i])
                for i in range(3)]
    return position, forward, up


class VolumeWorld(FollowWorld):
    """FollowWorld with one of the level's trigger volumes (a box turned TURN degrees, its middle at CENTRE) and the script
    global that begins the walk (0 until CHANGES_AT, then a countdown). The unit's centre is 0.6 below the eyes. COUNT
    volumes in the level. The volume is on an object when OBJECT_NAME is not 0xffff."""

    def __init__(self, start, centre=(0.3, 0.0, 0.8), turn=45.0, extents=(0.8, 0.8, 2.0), changes_at=None,
                 count=6, object_name=0xffff, lift_after=None, carry_after=None, more=(), **world):
        FollowWorld.__init__(self, start, guide=(40.0, 40.0), **world)
        self.extents = list(extents)
        self.position, self.vforward, self.vup = volume_box(list(centre), turn, self.extents)
        self.changes_at, self.count, self.object_name = changes_at, count, object_name
        # LIFT_AFTER: this long after the unit first enters, the floor under the box rises 4.0 at 0.4 a second, the player
        # on it; MORE: the level's other volumes, (centre, turn, extents, object)
        self.lift_after, self.inside_since, self.lifted = lift_after, None, 0.0
        # CARRY_AFTER: this long after the unit first enters, the floor carries the player 20.0 along x at 0.4 a second (a
        # ride)
        self.carry_after, self.carried = carry_after, 0.0
        self.more = [(volume_box(list(c), t, list(e)), list(e), o) for c, t, e, o in more]

    def read(self):
        FollowWorld.read(self)
        if self.lift_after is None and self.carry_after is None:
            return
        if self.inside_since is None and self.inside():
            self.inside_since = self.t
        if self.inside_since is None:
            return
        if self.lift_after is not None and self.t - self.inside_since >= self.lift_after and self.lifted < 4.0:
            step = min(0.4 * DeviceWorld.FRAME, 4.0 - self.lifted)
            self.lifted += step
            self.eye[2] += step
        if self.carry_after is not None and self.t - self.inside_since >= self.carry_after and self.carried < 20.0:
            step = min(0.4 * DeviceWorld.FRAME, 20.0 - self.carried)
            self.carried += step
            self.eye[0] += step

    def unit(self):
        return [self.eye[0], self.eye[1], self.eye[2] - 0.6]

    def inside(self):
        return geometry.volume_inside(self.unit(), self.position, self.vforward, self.vup, self.extents)[0]

    def values(self):
        g = 0 if self.changes_at is None or self.t < self.changes_at else max(0, 300 - int(self.t - self.changes_at))
        others = []
        for (position, forward, up), extents, o in self.more:
            others += [o, list(forward), list(up), list(position), list(extents)]
        return FollowWorld.values(self) + [self.count, self.object_name, list(self.vforward), list(self.vup),
                                           list(self.position), list(self.extents), self.unit(), g] + others


VOLUME_COLS = {"point": 0, "direction": 1, "flag": 2, "volume count": 16, "volume object": 17, "volume forward": 18,
               "volume up": 19, "volume position": 20, "volume extents": 21, "unit centre": 22, "hint global": 23}
