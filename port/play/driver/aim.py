"""The aim: at every sample one push of the look stick, on both axes at once, to where the target will be, by the
game's own rule (look.py)."""
import collections
import math

from driver.enemies import SWARM
from driver.geometry import bearing, flat, half_turn

# Initial delay in seconds from a sample to a stick movement. Runtime timestamps refine the estimate.
LAG = 0.15
MAX_INPUT_LAG_SECONDS = 0.5
MAX_PREVIOUS_PUSH_AGE_SECONDS = 1.0
MIN_PITCH_DISTANCE = 0.3    # horizontal distance used even when the target is directly above or below
MAX_LEAD_SECONDS = 0.5
FULL_LEAD_DISTANCE = 1.5     # Reduce the lead in proportion to distance inside this range.
MIN_SAMPLE_SECONDS, MAX_SAMPLE_SECONDS = 0.02, 1.0
MAX_AXIS_SPEED = 8.0         # world units per second on any one axis
MIN_REPORTED_TURN_DEGREES = 3.0
MIN_SLOWDOWN_TURN_DEGREES = 1.5
MIN_TURN_SPEED_FRACTION, MAX_TURN_SPEED_FRACTION = 0.3, 1.1
# the game's ticks from a step of the script to the first turn of the view that a sample shows; a negative number, which
# tests/driver_aim.py sets, stands for a turn in the same frame
FRAMES = 1.0
LEAST = 3.0                 # the ticks a push lasts at the least
CONE = 8.0                  # degrees from a target within which the driver expects aim help to slow the view
# how far below eye level to aim at a unit that stands at the same height, at a small creature, and at a unit's feet
MIDDLE, SMALL_MIDDLE, FEET = 0.25, 0.55, 0.6

# what a sample shows: the actor aimed at by its record and its place, and the unit's own
Seen = collections.namedtuple("Seen", "second record place pos")


def degrees_up(place, eye, below):
    """How far up, or below 0 down, the view points at an enemy at a place, so far below its eye."""
    return math.degrees(math.atan2(place[2] - eye[2] - below, max(flat(place, eye), MIN_PITCH_DISTANCE)))


class Aim:
    """Predict the next look-stick push from previous samples. A fight and a shot on the move keep
    separate histories. Each tracks the last push ("aim"), the last sample ("seen"), the velocities
    of the target and unit ("speed"), the fraction of turn speed left under aim help ("slow") and
    the requested and measured turns ("turned").

    Of the last push, "at" is the second of its sample, "v" its deflections past the dead zone, "long" its seconds,
    "held" the seconds each axis has been held as it begins, "view" the view at its sample, "more" the degrees that the
    push before it still turns, "near" whether the target is within CONE, and "lines" the numbers of the script lines
    that start and stop it. All pairs are horizontal first."""

    def aims_below(self, squad):
        """How far below its eye an enemy of that squad is aimed at: the middle of the body, or its feet with rounds that
        burst, for one that goes past then does its harm on the floor beside it."""
        return FEET if self.holds_blast() else SMALL_MIDDLE if squad == SWARM else MIDDLE

    def felt_after(self, pace):
        """Seconds from a sample until the push it sends turns the view."""
        return self.s.get("lag", LAG) + max(0.0, FRAMES) / pace

    def aim(self, aim_state, target, pos, yaw, pitch):
        """Predict the stick push to aim at target from AIM_STATE, the history that this and the helpers
        below keep of one series of shots: a fight, or a target shot at in passing.
        Return (stick x, stick y, seconds, (current yaw error, current pitch error)) in degrees for both errors."""
        now, pace, below = self.now, self.running_pace(), self.aims_below(target.squad)

        def off(place, eye):
            return half_turn(bearing(eye, place) - yaw), degrees_up(place, eye, below) - pitch

        err, speed = off(target.place, pos), self.smoothed_velocities(aim_state, now, target, pos)
        lag, more, held, slow = self.push_before(aim_state, now, yaw, pitch, err, pace)
        v, push_seconds, near = (0.0, 0.0), LEAST / pace, False

        # The first estimate of the push duration tells the second pass how far ahead to aim.
        for _ in range(2):
            ahead = min(MAX_LEAD_SECONDS, lag + push_seconds) * min(1.0, flat(target.place, pos) / FULL_LEAD_DISTANCE)
            there = [x + ahead * u for x, u in zip(tuple(target.place) + tuple(pos), speed)]
            if aim_state.get("moves"):
                there[3:5] = [x + u for x, u in zip(there[3:5], self.drift(aim_state["moves"], now, now + ahead))]
            ex, ey = off(there[:3], there[3:])
            want = half_turn(ex - more[0]), ey - more[1]
            near = max(abs(want[0]), abs(want[1])) <= CONE
            # Compensate for aim help over the last CONE degrees of each axis's turn.
            adjusted = [math.copysign(max(0.0, abs(e) - CONE) + min(abs(e), CONE) / slow[k], e)
                        for k, e in enumerate(want)]
            v, push_seconds = self.look.push(*adjusted, LEAST / pace, held)
        aim_state["aim"] = {"at": now, "v": v, "long": push_seconds, "held": held, "view": (yaw, pitch),
                            "more": more, "near": near}
        return (*self.look.stick(-v[0], v[1]), push_seconds, err)

    @staticmethod
    def turning(aim_state, yaw, err, pace):
        """Return the starting yaw, estimated ending yaw and duration in ticks for steering the unit as it walks.
        The starting yaw includes the remaining turn from the previous push. The ending yaw uses the target's
        current bearing, even when aim() leads the target."""
        push = aim_state["aim"]
        return yaw + push["more"][0], yaw + err[0], max(1, int(math.ceil(push["long"] * pace)))

    @staticmethod
    def smoothed_velocities(aim_state, now, target, pos):
        """Return six smoothed velocities in world units per second: x, y and z for the target, then for the unit.
        In a fight ("on" is set) the unit's own count as zero. drift predicts its side steps instead, because they can
        reverse during a push."""
        last, aim_state["seen"] = aim_state.get("seen"), Seen(now, target.record, target.place, pos)
        if not last or last.record != target.record:
            aim_state["speed"] = (0.0,) * 6
        elif MIN_SAMPLE_SECONDS < now - last.second < MAX_SAMPLE_SECONDS:
            current = tuple(target.place) + tuple(pos)
            previous = tuple(last.place) + tuple(last.pos)
            step = [(b - c) / (now - last.second) for b, c in zip(current, previous)]
            if aim_state.get("on"):
                step[3:] = (0.0,) * 3
            if max(abs(v) for v in step) < MAX_AXIS_SPEED:
                aim_state["speed"] = tuple(0.5 * u + 0.5 * v for u, v in zip(aim_state["speed"], step))
        return aim_state["speed"]

    @staticmethod
    def drift(moves, since, to):
        """Return the horizontal displacement (dx, dy) over the requested time interval.
        Both endpoints are in seconds. Each move is a steps.Move and lasts until the next one."""
        x = y = 0.0
        for k, (at, vx, vy) in enumerate(moves):
            elapsed = min(to, moves[k + 1].second if k + 1 < len(moves) else to) - max(since, at)
            if elapsed > 0.0:
                x, y = x + elapsed * vx, y + elapsed * vy
        return x, y

    def push_before(self, aim_state, now, yaw, pitch, err, pace):
        """Predict what the previous push will do before the new one takes effect.
        Return the delay in seconds, remaining turn in degrees, hold times and speed fractions under aim help.
        The last three are pairs, horizontal first."""
        was, made = aim_state.get("aim"), self.s.get("made", {})
        more, held, slow = (0.0, 0.0), tuple(self.look_held), aim_state.get("slow") or (self.look.speed_at_target,) * 2
        first, last = (made.get(n) for n in was["lines"]) if was and "lines" in was else (None, None)
        if first is not None:
            measured = min(MAX_INPUT_LAG_SECONDS, max(0.0, first - was["at"]))
            self.s["lag"] = 0.9 * self.s.get("lag", LAG) + 0.1 * measured
        # (a step made is read by the game's next frame, and that frame's turn is seen after it)
        frame = FRAMES / pace
        # Keep signed frame offsets for same-frame turns. felt_after treats a negative offset as zero.
        lag = self.s.get("lag", LAG) + frame
        if was and 0.0 < now - was["at"] < MAX_PREVIOUS_PUSH_AGE_SECONDS:
            # (a push whose lines are known but not yet reported as made begins now at the earliest)
            begins = first + frame if first is not None else max(was["at"] + lag, now if "lines" in was else 0.0)
            ends = last + frame if last is not None else begins + was["long"]
            left = min(now + lag, ends) - max(now, begins)
            if left > 0.0:
                more, held = self.still_turns(was["v"], left, held, err, slow)
            yaw_then, pitch_then = was["view"]
            slow = self.slowed(aim_state, was, min(now, ends) - begins, half_turn(yaw - yaw_then), pitch - pitch_then, slow)
        aim_state["slow"] = slow
        return lag, more, held, slow

    def slowed(self, aim_state, was, ran, side, up, slow):
        """Estimate the fraction of normal turn speed on each axis near a target.
        Smooth the measured turn divided by the expected turn to reduce the effect of a frame's timing error."""
        slow = list(slow)
        for k, turned in enumerate((side, up)):
            v = was["v"][k]
            if not v or ran <= 0.0:
                continue
            due, did = self.look.turn(k, v, ran, was["held"][k]), math.copysign(1.0, v) * (turned - was["more"][k])
            if due >= MIN_REPORTED_TURN_DEGREES:
                aim_state.setdefault("turned", []).append((k, due, did))
            if due >= MIN_SLOWDOWN_TURN_DEGREES and was["near"]:
                fraction = 0.85 * slow[k] + 0.15 * did / due
                slow[k] = min(MAX_TURN_SPEED_FRACTION, max(MIN_TURN_SPEED_FRACTION, fraction))
        return tuple(slow)

    def still_turns(self, v, seconds, held, err, slow):
        """Predict the remaining turn from a push already in progress.
        Return the turn in degrees on each axis and the hold time on each axis at the end of the push.
        Divide the remaining time into equal steps of about a hundredth of a second, with at least one step.
        Apply the estimated speed fractions while the target is within the cone."""
        got, held, n = [0.0, 0.0], list(held), max(1, int(seconds * 100.0 + 0.5))
        for _ in range(n):
            near = max(abs(err[0] - got[0]), abs(err[1] - got[1])) <= CONE
            for k in (0, 1):
                if v[k]:
                    got[k] += math.copysign(self.look.turn(k, v[k], seconds / n, held[k]),
                                            v[k]) * (slow[k] if near else 1.0)
                    held[k] = held[k] + seconds / n if abs(v[k]) >= self.look.threshold else 0.0
        return tuple(got), tuple(held)

    @staticmethod
    def stood(aim_state, tick):
        """Return True if the game tick is unchanged since the last check. Save this tick for the next check.
        The game can pause for seconds when a new group arrives. The script still measures time in seconds
        and can release the stick during the pause. The next frame applies the turn for the whole pause."""
        same, aim_state["aim_tick"] = aim_state.get("aim_tick") == tick, tick
        return same

    def send_timed(self, lines, pace, aim_state):
        """Send (ticks from now, command) pairs as script lines with delays in seconds.
        Drop pending commands for this pad. Keep the release of any press that has already taken effect.
        Save the look stick's start and stop line numbers so push_before can find their runtime timestamps."""
        at, out = 0.0, ["+0 drop"]
        for k, line in sorted(lines, key=lambda l: l[0]):
            out.append("+0 " + line if k <= at else "+%.3f %s" % ((k - at) / pace, line))
            at = max(at, k)
        last, looks = self.send(out), [i for i, l in enumerate(out) if " stick right " in l]
        if last is not None and len(looks) == 2 and aim_state.get("aim"):
            aim_state["aim"]["lines"] = tuple(last - (len(out) - 1 - i) for i in looks)

    @staticmethod
    def aim_held(aim_state):
        """Report the middle observed-to-expected turn ratio on each axis and the number of samples on target.
        Clear both records."""
        turned, words = aim_state.pop("turned", None) or [], []
        for k, name in enumerate(("to the side", "up")):
            got = sorted(did / due for axis, due, did in turned if axis == k)
            words.append("%s %s of %d" % (name, "%.2f" % got[len(got) // 2] if got else "-", len(got)))
        return "of the turn asked for came " + ", ".join(words) + "; on the target in %d samples" % aim_state.pop("aimed", 0)
