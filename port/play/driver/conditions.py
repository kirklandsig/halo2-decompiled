"""When a step of a later level's wait is over: the conditions that driver/levels/later.py names, each a method here."""
import collections
import math
import struct

from driver import watches
from driver.geometry import box, flat, inside

# the sample a condition is asked at, and the tick its step began at
At = collections.namedtuple("At", "tick reads pos since")
StepKey = collections.namedtuple("StepKey", "goal number")     # a step of a wait: the goal, and which of its steps


def device_value(reads, n):
    """Return the position of the device with script object number n, or None if no finite float is available.
    The normal range is 0 to 1. The reading can fall outside that range."""
    v = reads.get(watches.device_specs(n).position)
    if isinstance(v, (bytes, bytearray)) and len(v) == 4:
        v = struct.unpack("<f", v)[0]
    return v if isinstance(v, float) and math.isfinite(v) else None


class Conditions:
    """Checks whether a condition ends the current step and returns the reason, or None to keep waiting.
    holds dispatches a (name, arguments...) condition to its until_ method.
    After "again", "lost" or "dropped" the wait starts again at its first step. After any other condition it goes on
    (LaterPlay.step_ends)."""

    def holds(self, condition, at):
        name, *numbers = condition
        return getattr(self, "until_" + name)(at, *numbers)

    # ---- the level

    def until_global(self, at, n, is_set=True):
        value = at.reads.get(watches.global_spec(n))
        return "global %d %s" % (n, "set" if is_set else "clear") if isinstance(value, int) and \
                bool(value & 0xff) == is_set else None

    def until_clear(self, at, n):
        return self.until_global(at, n, False)

    def until_device(self, at, n, least, most=1e9):
        value = device_value(at.reads, n)
        return "device %d at %.2f" % (n, value) if value is not None and least <= value <= most else None

    def until_again(self, at, n):
        value = device_value(at.reads, n)
        return "again: device %d is back" % n if value is not None and value <= 0.02 and \
                at.tick - at.since > 30 else None

    def until_structure(self, at, n):
        value = at.reads.get(watches.STRUCTURE)
        return "structure %d" % n if isinstance(value, int) and value & 0xffff == n else None

    def until_runs(self, at, n):
        return "script %d runs" % n if self.s["later_threads"].get(n) else None

    def until_ended(self, at, n):
        """Count a script as finished only after seeing it run on an earlier tick."""
        seen = self.s.setdefault("ran", {})
        if self.s["later_threads"].get(n):
            seen[n] = at.tick
        return "script %d is over" % n if seen.get(n, at.tick) < at.tick else None

    def until_checkpoint(self, at):
        made = self.s.get("checkpoint")
        return "the game has made its checkpoint" if made is not None and at.since <= made <= at.tick else None

    # ---- the unit

    def until_ticks(self, at, n):
        return "%d ticks waited" % (at.tick - at.since) if at.tick - at.since >= n else None

    def until_presses(self, at, n):
        """Whether the button was held at least n times at this step's control, the last time more than 45 ticks ago."""
        use = self.s.get("later_use") or {}
        return "%d presses" % use["all"] if use.get("t", -1) >= at.since and use["all"] >= n and \
                at.tick - self.s.get("used_at", at.tick) > 45 else None

    def until_inside(self, at, n):
        volume = box(at.reads, n)
        return "inside volume %d" % n if volume is not None and inside(at.pos, volume) else None

    def until_near(self, at, place, far):
        return "at %s" % self.where(at.pos) if flat(at.pos, place) < far and abs(at.pos[2] - place[2]) < 1.5 else None

    def until_below(self, at, z, place=None, far=0.0):
        return "below %.1f" % z if at.pos[2] < z and (place is None or flat(at.pos, place) < far) else None

    def note_height(self, tick, pos):
        """Track the first tick of steady height. stands requires ten ticks because two samples can agree
        at the top of a jump."""
        s, was = self.s, self.s.get("later_height")
        s["later_height"] = pos[2]
        if was is None or abs(pos[2] - was) >= 0.02 or s.get("later_still_since", tick + 1) > tick:
            s["later_still_since"] = tick

    def stands(self, at):
        return at.tick - self.s.get("later_still_since", at.tick) >= 10

    def until_above(self, at, z):
        return "above %.1f" % z if at.pos[2] > z and self.stands(at) else None

    def until_lost(self, at, z):
        return "again: it stands lower than %.1f" % z if at.pos[2] <= z and self.stands(at) else None

    def until_at(self, at, z):
        return "it stands at the height of %.1f" % z if abs(at.pos[2] - z) < 0.5 and self.stands(at) else None

    def until_seated(self, at):
        return "in the seat" if self.s.get("seat") and self.s["seat"]["seat"] == 0 else None

    def until_afoot(self, at):
        return "out of the vehicle" if not self.s.get("seat") and at.tick - at.since > 30 else None

    def until_dropped(self, at):
        return "again: out of the vehicle on the way" if self.until_afoot(at) else None
