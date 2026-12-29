"""Use the control required by the first level's tutorial (--answer-device).

Start with DeviceAnswer.poll(). It decides when to walk, face the control, wait or press the button.
DeviceAnswer.judge() measures the result of a push and adjusts the steering.
VolumeAnswer and LevelAnswer also use these steering methods.

The tutorial first wants the player near a flag of the level, then waits for a device group to read 1.0: the control's. The
game considers a control for the action button when a line one unit long from the player's eyes meets its bounding sphere
from a usable side, and lets it be used only while its power group reads 1.0. So the player walks to a point in front of
the control, turns the view onto it, waits while the readings show it cannot be used, and presses the button until
it records the group as set. It also tries the button when power is unknown. Recording success requires the power
watches and access to game memory."""

import math
import re

from winplay.geometry import angle_change, angles, bearing, flat, off_leg, turn
from winplay.memory import (
    DEVICE_GROUP_SIZE, HEADER_DATA, HEADER_SIZE, HEADER_TYPE, OBJECT_HEADERS, POOL_DATA, UNIT_CENTER, watch_specs)
from winplay.player.common import DEVICE_FLAG, DEVICE_PRESS_READS, DEVICE_TURN_READS, DEVICE_TYPE, LEVEL_TURN_GAIN
from winplay.player.look import fast_turned, fast_weight
from winplay.player.look_tests import PUSH_RATE_MIN, TURN_MIN_DEGREES
from winplay.player.pushes import Pushes, held, reads_for
from winplay.player.view import release_sticks

DEVICE_OBJECT = 79              # the control's object index in the first level
DEVICE_GROUP = 6                # the device group it sets
GROUP_BLOCKING_FLAGS = 0x03     # both flags must be set to prevent use
DEVICE_BLOCKING_FLAG = 0x02     # this bit alone prevents use
DEVICE_NEAR = 6.0               # the spiral hands over once the camera is this near the flag (flat); the flag is about 5.4 from
                                # the player's start, so it does so as the walk begins
DEVICE_STAND = (0.75, 0.6, 0.45)    # the stand points' distance from the control's center (flat), one after another,
DEVICE_SIDES = (0.0, 25.0, -25.0, 90.0, -90.0, 180.0)   # then the same, turned so many degrees about it
DEVICE_FORWARD_FLAT = 0.3       # a forward vector shorter than this when laid flat says nothing of the control's front
DEVICE_AT = 0.2                 # within this of the stand point: there
DEVICE_REACH = 1.1              # blocked this near the control's center: there too,
DEVICE_SIDE_THERE = 45.0        # if no more degrees about the center from the stand point's side
# Go around if the path passes closer than this and the sides differ by over DEVICE_SIDE_THERE,
DEVICE_CLEAR = 0.6
DEVICE_ROUND = 1.0              # at this distance,
DEVICE_ROUND_STEP = 60.0        # so many degrees at a time
DEVICE_AIM = 15.0               # degrees: a walk only once the view points this near the next point of the walk
DEVICE_FACE = 6.0               # degrees of turn from the control's center for a use
DEVICE_PITCH = 8.0              # and degrees up or down
DEVICE_MIN_AIM_DISTANCE = 0.01  # minimum horizontal distance when aiming up or down at the control
DEVICE_WALK_READS = 8           # the most reads of a walk push
DEVICE_MIN_WALK_RATE = 0.01     # minimum distance per read when estimating the length of a walk
DEVICE_DEFLECT = 0.75           # how far the look stick goes to begin with (a quarter turns nothing)
FAST_TURN_MIN_DEGREES = 5.0     # smallest measured turn used to learn the full-stick rate
AXIS_DEFLECT_STEP = 0.1         # push the stick this much farther after a turn below TURN_MIN_DEGREES
DEVICE_STUCK = 0.03             # a walk push that moved the player less than this was blocked
DEVICE_BLOCKED_PUSHES = 2       # try a sidestep or face a control already in reach
DEVICE_SIDESTEP_READS = (4, 6, 8)   # try each length to the right and then to the left
DEVICE_USES = 3                 # unanswered presses between changes of stand point by the button
DEVICE_WAIT_STEP = 60.0         # seconds waited at one stand point for the control to be usable before the next
DEVICE_MIN_GAIN = 0.2           # beat the best distance by more than this to restart the give-up timer
DEVICE_GIVE_UP = 90.0           # seconds without beating DEVICE_MIN_GAIN before returning to the spiral,
DEVICE_AGAIN = 60.0             # which goes on this long at least before the next try
DEVICE_SET = 0.99               # the group's value read as set
CHANGES_KEPT = 50               # the changes of the power group the report keeps
DEVICE_ROW_KEYS = ("run second", "what", "answered", "turned", "up-down change", "moved", "to the stand point",
                   "to the control", "to the flag", "view on forward", "group", "power group")


def group_watch(index, field=4, kind="f32"):
    """Format a watch for a field in the 12-byte device group record at INDEX."""
    return "g_device_groups->0x%x->0x%x:%s" % (POOL_DATA, field + DEVICE_GROUP_SIZE * index, kind)


def object_watch(index):
    """Return the watch path to the object at header INDEX."""
    return "%s->0x%x->0x%x" % (OBJECT_HEADERS, POOL_DATA, HEADER_SIZE * index + HEADER_DATA)


def device_specs(obj=DEVICE_OBJECT, group=DEVICE_GROUP, flag=DEVICE_FLAG):
    """Return the watches of the device answer, by role: the flag's place (the scenario's cutscene flags at +0x1e4 of g_scenario,
    0x38 bytes each, the place at +0x24), the control's header type and its object's bounding center, radius, place and
    forward vector, its flags, its power and position group handles (+0x130 and +0x13c, devices.cpp's s_device,
    a handle's low 16 bits are the group's index) and its control flags (+0x1cc, devices.cpp's s_control), and the
    group's flags and value (12-byte records, the flags at +2 and the value at +4, devices.h's s_device_group).
    The object headers are 12 bytes, the type at +3 and the object at +8 (object_datum.h).
    No code here uses "radius", "place" and "control flags". They go into the run's watch.tsv and watch summary."""
    thing = object_watch(obj)
    return {"flag": "g_scenario->0x1e4->0x%x:f32x3" % (0x24 + 0x38 * flag),
            "type": "%s->0x%x->0x%x:u8" % (OBJECT_HEADERS, POOL_DATA, HEADER_SIZE * obj + HEADER_TYPE),
            "center": thing + "->0x%x:f32x3" % UNIT_CENTER,
            "radius": thing + "->0x3c:f32", "place": thing + "->0x64:f32x3",
            "forward": thing + "->0x70:f32x3", "device flags": thing + "->0x12c:u32",
            "power group": thing + "->0x130:i32", "position group": thing + "->0x13c:i32",
            "control flags": thing + "->0x1cc:u32",
            "group flags": group_watch(group, 2, "u16"), "group": group_watch(group)}


def group_spec(handle, field=4, kind="f32"):
    """A device group's field by its handle (the record's index in its low 16 bits): the value (+4) or the flags (+2, u16);
    None for no group."""
    if handle is None or handle == -1 or handle == 0xffffffff:
        return None
    return group_watch(int(handle) & 0xffff, field, kind)


def stand_point(center, flag, reach, side=0.0):
    """The point REACH (flat) from the control's center toward the flag, turned SIDE degrees about the center, at the
    center's height."""
    a = math.radians(bearing(center, flag) + side)
    return [center[0] + reach * math.cos(a), center[1] + reach * math.sin(a), center[2]]


def correct_axis(push, got, sign, rate, deflection):
    """Update one look axis from the observed turn, increasing deflection if the view barely moved."""
    if abs(got) >= TURN_MIN_DEGREES:
        if (got > 0) != (push["want"] > 0):
            sign = -sign
        rate = 0.5 * rate + 0.5 * abs(got) / push["reads"]
    else:
        deflection = min(1.0, deflection + AXIS_DEFLECT_STEP)
    return sign, rate, deflection


class DeviceAnswer(Pushes):
    """The device test answered: driven by ViewAnswer once its spiral brings the camera near the flag. COLS: device_specs()'s
    columns and the camera's."""

    name = "device"
    restarts = 0                    # how often it was begun again

    def __init__(self, cols, obj=DEVICE_OBJECT, group=DEVICE_GROUP, near_flag=DEVICE_NEAR):
        self.init_args = (cols, obj, group, near_flag)     # restart() makes the answer again from these
        self.cols, self.obj, self.group = cols, obj, group
        self.near_flag = near_flag  # the spiral hands over this near the flag
        self.state = "waiting"      # waiting, go, face, done, gave up, not a control
        self.push = None
        # First guesses, which judge() corrects. The rates are degrees a read, and distance a read for the walk.
        # A sign becomes -1 when the view turns against the stick.
        self.turn_rate, self.turn_sign, self.turn_deflect = 8.0, 1.0, DEVICE_DEFLECT
        self.pitch_rate, self.pitch_sign, self.pitch_deflect = 6.0, 1.0, DEVICE_DEFLECT
        self.walk_rate = 0.1
        self.blocked, self.sidesteps = 0, 0
        self.stand_number, self.unanswered, self.presses = 0, 0, 0
        self.best, self.best_at = None, None
        self.entries, self.left_at = 0, None
        self.set_at, self.first_group, self.highest = None, None, None
        self.indices = None         # the control's power and position group indices as first read
        self.problem = None
        self.rows = []
        self.watcher = None         # the run's Watcher: the power group's value is read through it by the
                                    # handle the control holds (device_can_be_operated: the control can be used only
                                    # while that value is 1.0)
        self.power_specs = None
        self.power, self.power_flags = None, None      # the power group's value and flags, newest
        self.power_changes = []     # [(run second, value)] as it changed
        self.usable_at = None       # first run second when usable() returns True from the available readings
        self.waiting_since, self.waited = None, 0.0     # stood before it until it is usable: since when, and in all
        self.last_second = 0.0

    def read(self, samples, after=None):
        return self.newest_read(samples, after, ("center", "flag"))

    def restart(self, second):
        """The answer begins again as it was made, for the level was set back; its rows are kept."""
        state, restarts = self.state, self.restarts + 1
        kept = {k: v for k, v in vars(self).items() if k in ("rows", "watcher", "keeper")}
        type(self).__init__(self, *self.init_args)
        vars(self).update(kept, restarts=restarts)
        self.rows.append({"run second": round(second, 1), "what": "a revert (the answer was %s): begun again" % state})

    def near(self, samples, second):
        """Whether the spiral is to hand over now."""
        if self.state in ("done", "not a control"):
            return False
        if self.left_at is not None and second - self.left_at < DEVICE_AGAIN:
            return False
        r = self.read(samples)
        return bool(r) and flat(r["point"], r["flag"]) <= self.near_flag

    def usable(self, r):
        """Return True if power is 1.0 and neither the sampled group flags nor the device flags block use.
        Return None if the power is unknown. Ignore missing flags."""
        if self.power is None:
            return None
        flags = r.get("group flags")
        dev = r.get("device flags")
        return self.power == 1.0 and not (flags is not None and flags & GROUP_BLOCKING_FLAGS == GROUP_BLOCKING_FLAGS) and \
            not (dev is not None and dev & DEVICE_BLOCKING_FLAG)

    def enter(self, second):
        self.state, self.entries = "go", self.entries + 1
        self.best, self.best_at, self.blocked, self.push = None, second, 0, None

    def _row(self, second, what, r, **extra):
        row = {"run second": round(second, 1), "phase": "device", "what": what, "answered": None}
        if r:
            s = self.place_to_stand(r)
            row.update({"to the stand point": round(flat(r["point"], s), 2),
                        "to the control": round(flat(r["point"], r["center"]), 2),
                        "to the flag": round(flat(r["point"], r["flag"]), 2),
                        "group": None if r.get("group") is None else round(r["group"], 3),
                        "power group": None if self.power is None else round(self.power, 3)})
            if r.get("forward") and r.get("direction"):
                # the view against the control's forward vector: a one-sided control with a facing marker rejects a view
                # pointing along the marker's forward vector (control_is_usable_from_direction)
                row["view on forward"] = round(sum(a * b for a, b in zip(r["forward"], r["direction"])), 2)
        row.update(extra)
        self.rows.append(row)
        return row

    def place_to_stand(self, r):
        """Return the next place to stand around the control.
        Start in front of it, using its forward vector. Use the direction toward the flag if the vector
        is missing or points nearly straight up or down. Try each distance in DEVICE_STAND before
        rotating to the next angle in DEVICE_SIDES."""
        side = DEVICE_SIDES[(self.stand_number // len(DEVICE_STAND)) % len(DEVICE_SIDES)]
        toward = r["flag"]
        f = r.get("forward")
        if f and (f[0] ** 2 + f[1] ** 2) ** 0.5 >= DEVICE_FORWARD_FLAT:
            toward = [r["center"][0] + f[0], r["center"][1] + f[1], r["center"][2]]
        return stand_point(r["center"], toward, DEVICE_STAND[self.stand_number % len(DEVICE_STAND)], side)

    def _push(self, view, pad, now, second, r, kind, steps, note, notes=1, **extra):
        """Send STEPS as one push of the given KIND and keep it in self.push until it is judged.
        NOTES is how many lines the runtime writes for the last step: 2 for a press, which goes down and up."""
        lines = view._step(pad, now, steps, note)
        self.push = {"kind": kind, "line": lines[-1] if lines else None, "notes": notes, "began": second,
                     "ended": None, "before": r, "note": note}
        self.push.update(extra)

    def note_groups(self, r):
        """Track the sampled value of the control's group and read its power group through the power group handle.
        Keep the first power and position group indices. When the power group watches and game memory
        are available, record when the control first reads as usable and when its group first reads as set."""
        value = r["group"]
        self.first_group = value if self.first_group is None else self.first_group
        self.highest = value if self.highest is None else max(self.highest, value)
        if self.indices is None and r.get("power group") is not None:
            self.indices = tuple(None if h is None or h == -1 else int(h) & 0xffff
                                 for h in (r["power group"], r.get("position group")))
            specs = [group_spec(r["power group"]), group_spec(r["power group"], 2, "u16")]
            if specs[0]:
                self.power_specs = watch_specs(specs)[0]
        if self.power_specs is None or self.watcher is None or self.watcher.mem is None:
            return
        power_now, flags = [self.watcher.value(spec) for spec in self.power_specs]
        if power_now is not None:           # (a read that fails, at the run's end, keeps the last value)
            self.power, self.power_flags = power_now, flags
            if (not self.power_changes or self.power_changes[-1][1] != power_now) and \
                    len(self.power_changes) < CHANGES_KEPT:
                self.power_changes.append((round(r["second"], 1), power_now))
        if self.usable_at is None and self.usable(r):
            self.usable_at = round(r["second"], 1)
        if value >= DEVICE_SET and self.set_at is None:
            self.set_at = round(r["second"], 1)

    def poll(self, view, pad, now, second, samples):
        self.last_second = second
        r = self.read(samples)
        if r and r.get("group") is not None:
            self.note_groups(r)
        if self.state in ("done", "gave up", "not a control"):
            return
        if self.set_at is not None:
            self.state = "done"
            self._row(second, "group %d reads %.2f: the device test's value" % (self.group, r["group"]), r, answered=True)
            view._step(pad, now, release_sticks(), "the device answered: the sticks centered")
            return
        if self.push and self.judge_push(view, pad, now, second, samples, r) is None or \
                self.state not in ("go", "face") or r is None:
            return
        if r.get("type") is not None and int(r["type"]) != DEVICE_TYPE:
            self.state = "not a control"
            self.problem = "object %d's header is of type %d, not a control's %d" % (self.obj, r["type"], DEVICE_TYPE)
            self._row(second, self.problem, r)
            return
        if self.state == "go" and self.go(view, pad, now, second, r) or self.face(view, pad, now, second, r):
            return
        if self.usable(r) is False:
            self.wait_for_control(second, r)
            return
        if self.waiting_since is not None:
            self._row(second, "the control usable after %.0f s of waiting" % (second - self.waiting_since), r)
            self.waited += second - self.waiting_since
            self.waiting_since = None
        self.presses += 1
        self._push(view, pad, now, second, r, "use", [("press", ["x-button", "%dr" % DEVICE_PRESS_READS])],
                   "the device: the action button (%.2f from the control's center)" % flat(r["point"], r["center"]), notes=2)

    def go(self, view, pad, now, second, r):
        """Walk toward the stand point and return True while moving or when giving up.
        Return False when the player can turn to face the control. This happens at the
        stand point or when the player is blocked within reach on the intended side."""
        p, center, stand = r["point"], r["center"], self.place_to_stand(r)
        yaw, left = angles(r["direction"])[1], flat(p, stand)
        if self.best is None or left < self.best - DEVICE_MIN_GAIN:
            self.best, self.best_at = left, second
        if second - self.best_at > DEVICE_GIVE_UP:
            self.state, self.left_at = "gave up", second
            self._row(second, "no nearer the stand point in %g s: back to the spiral" % DEVICE_GIVE_UP, r)
            return True
        # the player's side of the control against the point's
        side_off = angle_change(bearing(center, p), bearing(center, stand))
        blocked = self.blocked >= DEVICE_BLOCKED_PUSHES
        if left <= DEVICE_AT or blocked and flat(p, center) <= DEVICE_REACH and abs(side_off) <= DEVICE_SIDE_THERE:
            self.state = "face"
            return False
        if blocked:
            self.step_aside(view, pad, now, second, r, 1 if self.sidesteps % 2 == 0 else -1,
                            DEVICE_SIDESTEP_READS[self.sidesteps // 2 % len(DEVICE_SIDESTEP_READS)])
            self.sidesteps += 1
            return True
        goal, why = stand, "the stand point"
        if abs(side_off) > DEVICE_SIDE_THERE and off_leg(center, p, stand) < DEVICE_CLEAR:
            step = max(-DEVICE_ROUND_STEP, min(DEVICE_ROUND_STEP, side_off))
            goal = stand_point(center, p, DEVICE_ROUND, step)
            why, left = "round the control", flat(p, goal)
        want = angle_change(yaw, bearing(p, goal))
        if abs(want) > DEVICE_AIM:
            self._turn(view, pad, now, second, r, want, "toward " + why)
        else:
            self.forward(view, pad, now, second, r, left, DEVICE_WALK_READS, "to " + why)
        return True

    def face(self, view, pad, now, second, r):
        """Turn or tilt the view onto the control's center. Return True after a push and False once the view is on it."""
        p, center = r["point"], r["center"]
        pitch, yaw = angles(r["direction"])
        want = angle_change(yaw, bearing(p, center))
        if abs(want) > DEVICE_FACE:
            self._turn(view, pad, now, second, r, want, "onto the control")
            return True
        tilt = math.degrees(math.atan2(center[2] - p[2], max(flat(p, center), DEVICE_MIN_AIM_DISTANCE))) - pitch
        if abs(tilt) > DEVICE_PITCH:
            self.tilt(view, pad, now, second, r, tilt)
            return True
        return False

    def wait_for_control(self, second, r):
        """The player stands before the control until it can be used, and after a while tries the next stand point."""
        if self.waiting_since is None:
            self.waiting_since = second
            self._row(second, "waiting: the control's power group reads %s, not 1.0" % (
                "-" if self.power is None else "%g" % self.power), r)
        elif second - self.waiting_since >= DEVICE_WAIT_STEP:
            self._row(second, "not usable after %.0f s here: the next stand point" % (second - self.waiting_since), r)
            self.waited += second - self.waiting_since
            self.waiting_since = None
            self.next_stand(second)

    def next_stand(self, second):
        self.stand_number += 1
        self.state, self.blocked, self.best, self.best_at = "go", 0, None, second

    def forward(self, view, pad, now, second, r, left, most, where):
        """Walk the way the view points. LEFT is the distance still to go, and MOST the most reads of the push.
        WHERE goes into the note."""
        reads = reads_for(left, max(self.walk_rate, DEVICE_MIN_WALK_RATE), most)
        self._push(view, pad, now, second, r, "walk", held("left", ["0", "1"], reads),
                   "the %s: forward %d reads, %.2f %s" % (self.name, reads, left, where), reads=reads)

    def step_aside(self, view, pad, now, second, r, side, reads):
        """A step to the right (SIDE 1) or left (-1), for the walk is blocked."""
        self.blocked = 0
        self._push(view, pad, now, second, r, "sidestep", held("left", ["%d" % side, "0"], reads),
                   "the %s: a step %s (%d reads), blocked" % (self.name, "right" if side > 0 else "left", reads))

    def tilt_settings(self, view, want, most):
        """Return the number of reads and vertical stick setting for a tilt of WANT degrees."""
        reads = reads_for(abs(want), max(self.pitch_rate, PUSH_RATE_MIN), most)
        y = (1 if want > 0 else -1) * (-1 if view.inverted else 1) * self.pitch_sign * self.pitch_deflect
        return reads, y

    def tilt(self, view, pad, now, second, r, want):
        """Tilt the view by WANT degrees, up when positive."""
        reads, y = self.tilt_settings(view, want, DEVICE_TURN_READS)
        self._push(view, pad, now, second, r, "tilt", held("right", ["0", "%.2f" % y], reads),
                   "the %s: the view %s %d reads (%.0f degrees)" % (self.name, "up" if want > 0 else "down", reads, want),
                   reads=reads, want=want)

    def _turn(self, view, pad, now, second, r, want, why):
        """Turn the view by WANT degrees, to the left when positive. WHY goes into the note."""
        reads = reads_for(abs(want), max(self.turn_rate, PUSH_RATE_MIN), DEVICE_TURN_READS)
        x = (-1 if want > 0 else 1) * self.turn_sign * self.turn_deflect
        self._push(view, pad, now, second, r, "turn", held("right", ["%.2f" % x, "0"], reads),
                   "the %s: a turn %s %d reads (%.0f degrees %s)" % (
                       self.name, "left" if want > 0 else "right", reads, abs(want), why), reads=reads, want=want)

    def judge(self, view, p, r, second):
        """Learn from the finished push P by R, the read after it, and add a row for the report.
        An ordinary turn or tilt corrects the sign and rate of its axis or increases the deflection.
        Fast turns update only their separate rate if they reach FAST_TURN_MIN_DEGREES.
        Tilts marked as firing skip calibration.
        A walk updates the walking rate or counts as blocked. After every DEVICE_USES unanswered presses
        the player goes to the next stand point."""
        before = p["before"]
        kind = p["kind"]
        row = self._row(p["began"], re.sub(r"^the (device|volume|level): ", "", p["note"]), before)
        if kind == "turn":
            got = turn(before["direction"], r["direction"])[1]
            row["turned"] = round(got, 1)
            if p.get("fast"):
                # (only fight.py sends a fast turn, with the stick right over. It has a rate of its own,
                # turn_fast, which Fight.fresh() sets up)
                if abs(got) >= FAST_TURN_MIN_DEGREES:
                    rate = self.turn_fast or LEVEL_TURN_GAIN * max(self.turn_rate, PUSH_RATE_MIN)
                    went = fast_turned(got, p["want"], p["reads"], rate) / fast_weight(p["reads"])
                    self.turn_fast = 0.5 * (self.turn_fast or went) + 0.5 * went
            else:
                self.turn_sign, self.turn_rate, self.turn_deflect = correct_axis(
                    p, got, self.turn_sign, self.turn_rate, self.turn_deflect)
        elif kind == "tilt":
            got = angles(r["direction"])[0] - angles(before["direction"])[0]
            row["up-down change"] = round(got, 1)
            if not p.get("fired"):       # firing also moves the view
                self.pitch_sign, self.pitch_rate, self.pitch_deflect = correct_axis(
                    p, got, self.pitch_sign, self.pitch_rate, self.pitch_deflect)
        elif kind == "walk":
            moved = flat(before["point"], r["point"])
            row["moved"] = round(moved, 2)
            if moved < DEVICE_STUCK:
                self.blocked += 1
            else:
                self.blocked = 0
                self.walk_rate = 0.5 * self.walk_rate + 0.5 * moved / p["reads"]
        elif kind == "sidestep":
            row["moved"] = round(flat(before["point"], r["point"]), 2)
        elif kind == "use":
            g = r.get("group")
            row["answered"] = g is not None and g >= DEVICE_SET
            row["group"] = None if g is None else round(g, 3)
            if not row["answered"]:
                self.unanswered += 1
                if self.unanswered % DEVICE_USES == 0:
                    self.next_stand(second)

    def summary(self):
        return {"state at the end": self.state, "tries": self.entries, "presses": self.presses,
                "group": self.group, "object": self.obj, "group first read": self.first_group,
                "group highest": self.highest, "group set at run second": self.set_at,
                "group indices": self.indices,
                "power group value": self.power, "power group flags": self.power_flags,
                "power group changes": self.power_changes, "usable from run second": self.usable_at,
                "seconds waited": round(self.waited + (0.0 if self.waiting_since is None else
                                                      max(0.0, self.last_second - self.waiting_since)), 1),
                "degrees per read": round(self.turn_rate, 2),
                "walk per read": round(self.walk_rate, 3), "problem": self.problem,
                "row count": len(self.rows)}
