"""port/winplay/tests/worlds.py supplies simulated levels and process memory for the harness tests.

Start with DeviceWorld.read to see how one gamepad read moves the player and operates a control.
VolumeWorld adds trigger volumes, a script countdown and floors that lift or carry the player.
The level tests share trigger boxes, script expressions, way files and report text here.
ScriptMemory supplies bytes at chosen addresses for the memory and script reader tests."""

import math
import struct

from winplay import geometry, player_report
from winplay.follow_pad import made_again
from winplay.player.common import DEVICE_TYPE, LEVEL_GO_ON, LEVEL_VOLUME_TESTS, VOLUME_NONE
from winplay.player.device import DEVICE_GROUP
from winplay.player.scripts_read import LEVEL_BOOLEAN
from winplay.player.structures import LEVEL_EQUAL

TICKS_PER_SECOND = 30
COUNTDOWN_SECONDS = 300
EYE_ABOVE_CENTER = 0.6         # height of the simulated camera above the unit's center
# The types of a short and a long integer constant in a script expression.
SHORT_INTEGER, LONG_INTEGER = 7, 8


def poll_world(world, answer, samples, next_read, end, stop=None):
    """Poll the view every frame, adding readings at least half a second apart until END or an early stop."""
    while world.t < end and (stop is None or not stop()):
        world.read()
        if world.t >= next_read:
            samples.append((world.t, world.values()))
            next_read = round(world.t + 0.5, 3)
        answer.poll(world, world.t, world.t, samples)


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


def stick_response(value):
    """Ignore small stick movements inside the dead zone."""
    return 0.0 if abs(value) < 0.3 else value


class DeviceWorld:
    """Simulate a level where the harness steers a player to a control and presses the action button to use it.

    Each gamepad read advances the level by FRAME seconds. The left stick moves the player. The right stick
    turns the view and tilts it up or down. With the stick fully right, one read adds TURN degrees to the
    player's heading. A negative TURN reverses the turn. With the stick fully up, one read adds PITCH degrees
    to the player's upward angle. The angle stays between -85 and 85 degrees.

    The flag is 0.49 units from the control in the horizontal plane, normally in front. The player targets
    the control when a line one unit long from the eyes along the view passes inside its bounding sphere
    and the view points at or along the front face. If the control has power and the right object type,
    any press sets its group to 1.0 while targeted. The simulation ignores the button name.

    The pad follows the script lines the harness adds, as in port/runtime. "+0" starts the first step on
    the next read. A later "+0" runs on the same read as the preceding step. "+Nr" waits N reads after
    the preceding step. A press lasts for the specified number of reads unless another replaces it.
    The pad records each step by line number at its start and a press again when its count runs out."""

    FRAME = 0.2
    POWER_GROUP_INDEX = 151

    def __init__(self, start, turn=-6.0, pitch=4.0, kind=DEVICE_TYPE, walk=0.06, yaw=0.0, power_group=1.0,
                 switched_at=None, flag_side=0.0, forward=True, switch_within=None):
        self.center, self.radius = [10.0, 5.0, 1.0], 0.3
        self.front = 200.0      # the control faces this turn angle. The flag is 0.49 away horizontally,
                                # FLAG_SIDE degrees round from the front
        self.forward = forward  # whether the control's forward vector is read
        a = math.radians(self.front + flag_side)
        self.flag = [self.center[0] + 0.49 * math.cos(a), self.center[1] + 0.49 * math.sin(a), 0.4]
        self.eye, self.yaw, self.pitch = list(start), yaw, 0.0
        self.turn, self.pitch_read, self.kind, self.walk = turn, pitch, kind, walk
        self.sticks = {"left": (0.0, 0.0), "right": (0.0, 0.0)}
        self.queue = []         # [(line, action, words, reads after the line before)]
        self.wait = 0           # reads before the queue's first step is made
        self.made_lines, self.ready = {}, True
        self.held, self.held_line = 0, None
        self.downs, self.pressed = set(), None      # buttons held until an up, and the current press line
        self.group, self.uses = 0.0, 0
        self.power_group = power_group  # the control's power group's value: usable only at 1.0
        self.switched_at = switched_at  # switch on at the first read at or after this second, if set
        self.switch_within = switch_within  # or once the player stands this near its center, on its front
        self.reads, self.t = 0, 0.0

    def second(self, now=None):
        return now

    def reads_of(self, amount):
        """A hold or a time in reads: "Nr", or "Nt" in the game's ticks (30 a second), ticks giving at least one read."""
        if amount.endswith("t"):
            return max(1, int(round(int(amount[:-1]) / TICKS_PER_SECOND / self.FRAME)))
        return int(amount.rstrip("r"))

    def play(self, now, steps):
        """Queue the steps and return their script line numbers in order."""
        lines = []
        for line, action, words, *note_and_time in steps:
            when = note_and_time[1] if len(note_and_time) > 1 else None
            delay = self.reads_of(when[1:]) if when and when[-1] in "rt" else 0
            if not self.queue:
                self.wait = delay
            self.queue.append((line, action, words, delay))
            lines.append(line)
        return lines

    def look_part(self, v):
        """The look stick at V as a part of the view's whole turn."""
        return stick_response(v)

    def direction(self):
        p, y = math.radians(self.pitch), math.radians(self.yaw)
        return [math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), math.sin(p)]

    def _note(self, line):
        self.made_lines[line] = made_again(self.made_lines.get(line), self.t)

    def target_taken(self):
        """Return True if the control is within reach and the player looks at it from an allowed direction.
        The game tests a segment one unit long from the eyes against the control's sphere with
        segment_intersects_sphere. It checks the view against the control's front with
        control_is_usable_from_direction. read checks the object type and power separately."""
        d = self.direction()
        delta = [e - c for e, c in zip(self.eye, self.center)]
        c = sum(x * x for x in delta) - self.radius ** 2
        if c >= 0:
            b = sum(x * y for x, y in zip(delta, d))
            if b >= 0:
                return False
            disc = b * b - c
            e = -1.0 - b
            if disc <= 0 or (e >= 0 and disc <= e * e):
                return False
        a = math.radians(self.front)
        return d[0] * math.cos(a) + d[1] * math.sin(a) <= 0.0

    def play_due_steps(self):
        """Apply the queued gamepad commands due on this read, including consecutive steps with no delay."""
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

    def apply_sticks(self):
        """Turn the view first so the left stick moves the player along the new heading."""
        rx, ry = self.sticks["right"]
        lx, ly = map(stick_response, self.sticks["left"])
        self.yaw = geometry.angle_change(0.0, self.yaw + self.look_part(rx) * self.turn)
        self.pitch = max(-85.0, min(85.0, self.pitch + self.look_part(ry) * self.pitch_read))
        y = math.radians(self.yaw)
        step = [ly * math.cos(y) + lx * math.sin(y), ly * math.sin(y) - lx * math.cos(y)]
        moved = [self.eye[0] + step[0] * self.walk, self.eye[1] + step[1] * self.walk]
        # reject a step that would end less than 0.4 horizontally from the control's center
        if geometry.flat(moved, self.center) >= 0.4:
            self.eye[0], self.eye[1] = moved

    def read(self):
        """Apply the steps due, then the sticks and any held press for one frame."""
        self.reads += 1
        self.t = round(self.t + self.FRAME, 3)
        if self.switched_at is not None and self.t >= self.switched_at:
            self.power_group = 1.0
        if self.switch_within is not None:
            dx, dy = self.eye[0] - self.center[0], self.eye[1] - self.center[1]
            side = geometry.angle_change(self.front, math.degrees(math.atan2(dy, dx)))
            if math.hypot(dx, dy) <= self.switch_within and abs(side) <= 30.0:
                self.power_group = 1.0
        self.play_due_steps()
        self.apply_sticks()
        self.pressed = self.held_line if self.held else None    # the line of the press this read had down
        if self.held:
            if self.target_taken() and self.kind == DEVICE_TYPE and self.power_group == 1.0:
                self.group = 1.0
                self.uses += 1
            self.held -= 1
            if not self.held:
                self._note(self.held_line)

    def values(self):
        # Return the simulated readings in DEVICE_COLS order. Each group handle stores the index in
        # its low 16 bits and a salt in the high bits to distinguish successive uses of that index.
        a = math.radians(self.front)
        # (the level's control's forward tilts down: laid flat it is 0.71 long)
        forward = [0.71 * math.cos(a), 0.71 * math.sin(a), -0.71] if self.forward else None
        return [list(self.eye), self.direction(), list(self.flag), self.kind, list(self.center), self.radius,
                [self.center[0], self.center[1], 0.4], forward, 0,
                0x5a5a0000 + self.POWER_GROUP_INDEX, 0x5a5b0000 + DEVICE_GROUP, 0, 0, self.group]


DEVICE_ROLES = ("point", "direction", "flag", "type", "center", "radius", "place", "forward",
                "device flags", "power group", "position group", "control flags", "group flags", "group")
DEVICE_COLS = {role: index for index, role in enumerate(DEVICE_ROLES)}


def volume_box(center, turn, extents):
    """A trigger volume's position, forward and up for a box of EXTENTS whose middle is CENTER, its forward turned TURN
    degrees (flat, up the world's up)."""
    a = math.radians(turn)
    forward, up = [math.cos(a), math.sin(a), 0.0], [0.0, 0.0, 1.0]
    left = geometry.cross(up, forward)
    position = [center[i] - 0.5 * (extents[0] * forward[i] + extents[1] * left[i] + extents[2] * up[i])
                for i in range(3)]
    return position, forward, up


class VolumeWorld(DeviceWorld):
    """DeviceWorld with one of the level's trigger volumes (a box turned BOX_TURN degrees, its middle at CENTER) and the script
    global that begins the walk (0 until CHANGES_AT, then a countdown). The unit's center is 0.6 below the eyes. COUNT
    volumes in the level. The volume is on an object when OBJECT_NAME is not 0xffff. BOX: [x0, y0, x1, y1], a block the
    player cannot walk into."""

    def __init__(self, start, center=(0.3, 0.0, 0.8), box_turn=45.0, extents=(0.8, 0.8, 2.0), changes_at=None,
                 count=6, object_name=VOLUME_NONE, lift_after=None, carry_after=None, more=(), box=None, **world):
        DeviceWorld.__init__(self, start, **world)
        self.box = box
        self.extents = list(extents)
        self.position, self.vforward, self.vup = volume_box(list(center), box_turn, self.extents)
        self.changes_at, self.count, self.object_name = changes_at, count, object_name
        # LIFT_AFTER: this long after the unit first enters, the floor under the box rises 4.0 at 0.4 a second, the player
        # on it; MORE: the level's other volumes, (center, turn, extents, object)
        self.lift_after, self.inside_since, self.lifted = lift_after, None, 0.0
        # CARRY_AFTER: this long after the unit first enters, the floor carries the player 20.0 along x at 0.4 a second (a
        # ride)
        self.carry_after, self.carried = carry_after, 0.0
        self.more = [(volume_box(list(c), t, list(e)), list(e), o) for c, t, e, o in more]

    def read(self):
        before, b = list(self.eye), self.box
        DeviceWorld.read(self)
        if b and b[0] <= self.eye[0] <= b[2] and b[1] <= self.eye[1] <= b[3]:
            self.eye = before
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
        return [self.eye[0], self.eye[1], self.eye[2] - EYE_ABOVE_CENTER]

    def inside(self):
        return geometry.volume_inside(self.unit(), self.position, self.vforward, self.vup, self.extents)[0]

    def values(self):
        if self.changes_at is None or self.t < self.changes_at:
            countdown = 0
        else:
            countdown = max(0, COUNTDOWN_SECONDS - int(self.t - self.changes_at))
        others = []
        for (position, forward, up), extents, o in self.more:
            others += [o, list(forward), list(up), list(position), list(extents)]
        return DeviceWorld.values(self) + [self.count, self.object_name, list(self.vforward), list(self.vup),
                                           list(self.position), list(self.extents), self.unit(), countdown] + others


VOLUME_ROLES = ("volume count", "volume object", "volume forward", "volume up", "volume position",
                "volume extents", "unit center", "hint global")
VOLUME_COLS = {role: DEVICE_COLS[role] for role in ("point", "direction", "flag")}
VOLUME_COLS.update({role: index for index, role in enumerate(VOLUME_ROLES, start=len(DEVICE_ROLES))})


# The two trigger boxes used by default in level_world_run, in (center, turn, extents, object) order.
DEFAULT_BOXES = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), VOLUME_NONE),
                 12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), VOLUME_NONE)}

# Both the onward and stay-outside checks lead to the door by volume 25, then to volume 15.
BOX_BEYOND_DOOR = ((8.0, -3.0, 0.8), 0.0, (1.0, 1.0, 2.0), VOLUME_NONE)


def read_machine_at(world, spot, reach):
    """Advance one frame of a StandWorld and return True if the unit is within REACH of SPOT horizontally.
    Only time within REACH of SPOT counts toward the wait. Leaving the spot pauses the timer."""
    VolumeWorld.read(world)
    if geometry.flat(world.unit(), spot) <= reach:
        if world.left_s is None:
            world.left_s = world.seconds
        world.left_s -= world.FRAME
        return True
    return False


def way_to_door():
    """Return the five places leading to the door at (5, 0)."""
    return [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0], [4.0, 0.0, 0.0], [5.0, 0.0, 0.0]]


def stand_in_ways(places, **more):
    """Return a partial way file with the ways PLACES {volume: places} and MORE of its lines."""
    return dict({"level": None, "start": None, "file": "stand-in", "ways": places, "holds": {}, "avoid": {}}, **more)


def first_walk_in(summary):
    """Return the first walk recorded for the way file in a level summary."""
    return summary["way file"]["walked"][0]


def first_walk(answer):
    """Return the first recorded attempt to walk a way for a ViewAnswer, even if the unit never joins it."""
    return first_walk_in(answer.level.summary())


def last_rows(lv, most=12):
    """What the level answer said last, for a check that fails."""
    return [r["what"] for r in lv.rows][-most:]


def level_report_text(summary, rows):
    """Render the level report with the rows recorded during play."""
    return "\n".join(player_report.level_text(dict(summary, rows=rows)))


# These simulated scripts use the expression format read by player/scripts_read.py.
# They store indices in type 5 (LEVEL_BOOLEAN). The reader takes the low 16 bits of the integer value.
IF, PLAYER_UNITS, OBJECT_LIST = 2, 28, 500
_, VOLUME_HAS_ANY, VOLUME_HAS_ALL = LEVEL_VOLUME_TESTS
CURRENT_STRUCTURE, = LEVEL_GO_ON


def script_call(function, *arguments):
    """Build a call with no evaluator address in the simulated image."""
    return ("call", function, None, list(arguments))


def script_volume_test(volume, function=VOLUME_HAS_ANY, objects=OBJECT_LIST):
    """Build a volume test. The reader only needs the volume, so function 500 stands in for an object list."""
    return script_call(function, ("value", LEVEL_BOOLEAN, volume), script_call(objects))


def structure_comparison(index):
    """Build an expression comparing the current structure with index."""
    return script_call(LEVEL_EQUAL, script_call(CURRENT_STRUCTURE), ("value", LEVEL_BOOLEAN, index))
