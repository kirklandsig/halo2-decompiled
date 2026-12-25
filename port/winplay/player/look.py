"""port/winplay/player/look.py: how the game turns the look stick into a turn of the view.

The rule is the game's own, read with its settings: the stick's way past the dead zone gives a speed by a curve, and an axis
held past a threshold speeds up more. push() asks it the other way round: which push turns the view by so many degrees at
once. Where the settings are not read, a turn with the stick right over is known by its first reads (fast_weight())."""

from winplay.player.common import LOOK_HELP, LOOK_SETTINGS, LOOK_SPEED

# A turn with the stick right over grows faster than its length: the reads after the FIRST count LATE times
FAST_FIRST, FAST_LATE = 5, 2.1
LOOK_COUNT, LOOK_SIDE, LOOK_UP = LOOK_SETTINGS + "0x74:i16", LOOK_SETTINGS + "0x48:f32x3", LOOK_SETTINGS + "0x54:f32x2"
LOOK_POINT, LOOK_POINTS = LOOK_SETTINGS + "0x78->0x%x:f32", 32  # the curve's points: each one's place, and the most of them
LOOK_DEAD = 9000.0 / 32767.0    # the dead zone (src/input_gamepads.cpp)


def fast_weight(reads):
    """What READS reads of a turn with the stick right over count for, in reads at its first pace."""
    return min(reads, FAST_FIRST) + FAST_LATE * max(0, reads - FAST_FIRST)


def fast_reads(want, rate):
    """The reads of a turn of WANT degrees with the stick right over, RATE degrees a read at first."""
    n = abs(want) / rate
    return n if n <= FAST_FIRST else FAST_FIRST + (n - FAST_FIRST) / FAST_LATE


def fast_turned(got, want, reads, rate):
    """How far such a turn went, by the angle GOT between the views before and after it: the long way round when it ends on
    the side WANT is not and that is no more than twice what RATE says."""
    if (got > 0) == (want > 0) or 360.0 - abs(got) > 2.0 * rate * fast_weight(reads):
        return abs(got)
    return 360.0 - abs(got)


class LookRule:
    """The rule. An axis is 0 to the side and 1 up; a deflection is the part past the dead zone, 0 to 1."""

    def __init__(self, curve, threshold, ramps, speed, near=1.0):
        self.curve, self.threshold, self.ramps, self.speed, self.near = curve, threshold, ramps, speed, near

    @classmethod
    def read(cls, value):
        """The rule by VALUE, which gives a watch's spec its value; None where one of the settings is not read, or is none a
        player could have."""
        def good(got, n):
            return isinstance(got, (list, tuple)) and len(got) == n and all(x == x and abs(x) < 1e6 for x in got)
        n, side, up, speed, aid = (value(q) for q in (LOOK_COUNT, LOOK_SIDE, LOOK_UP, LOOK_SPEED, LOOK_HELP))
        if not isinstance(n, int) or not 2 <= n <= LOOK_POINTS or not (good(side, 3) and good(up, 2) and good(speed, 2)):
            return None
        curve = [value(LOOK_POINT % (4 * k)) for k in range(n)]
        if not good(curve, n) or min(speed) <= 0.0 or max(speed) > 1000.0 or curve[-1] <= 0.0 or \
                min(side[1], up[0]) < 0.0:
            return None
        return cls(curve, side[0], (tuple(side[1:]), tuple(up)), tuple(speed),
                   1.0 - min(0.9, max(0.0, aid[0])) if good(aid, 2) else 1.0)

    def turn(self, axis, v, seconds, held=0.0):
        """The degrees AXIS turns with the deflection V for SECONDS, held past the threshold for HELD before."""
        long, most = self.ramps[axis]
        at = min(1.0, max(0.0, v)) * (len(self.curve) - 1)
        i = min(int(at), len(self.curve) - 2)
        share, more = self.curve[i] + (self.curve[i + 1] - self.curve[i]) * (at - i), 0.0
        if v >= self.threshold:
            def area(t):
                return t if long <= 0.0 else t * t / (2.0 * long) if t < long else t - long / 2.0
            more = (most - 1.0) * (area(held + seconds) - area(held))
        return share * self.speed[axis] * (seconds + more)

    def seconds(self, axis, degrees, held=0.0, most=3.0):
        """The time AXIS takes for DEGREES at full deflection."""
        low, high = 0.0, most
        for _ in range(20):
            mid = (low + high) / 2.0
            low, high = (mid, high) if self.turn(axis, 1.0, mid, held) < degrees else (low, mid)
        return high

    def deflection(self, axis, degrees, seconds, held=0.0):
        """The deflection that turns AXIS by DEGREES in SECONDS."""
        low, high = 0.0, 1.0
        for _ in range(16):
            mid = (low + high) / 2.0
            low, high = (mid, high) if self.turn(axis, mid, seconds, held) < degrees else (low, mid)
        return high

    def push(self, side, up, least, held=(0.0, 0.0)):
        """The push that turns the view by SIDE and UP degrees at once: (the two deflections with their signs, its seconds,
        LEAST or more)."""
        want = (side, up)
        long = max([least] + [self.seconds(k, abs(e), held[k]) for k, e in enumerate(want) if abs(e) > 0.05])
        return tuple(0.0 if abs(e) <= 0.05 else (1.0 if e > 0.0 else -1.0) * self.deflection(k, abs(e), long, held[k])
                     for k, e in enumerate(want)), long

    @staticmethod
    def stick(x, y):
        """Where the stick goes for two deflections (signs kept): a push on both axes is stretched twice on the way in, by
        input_apply_layouts and, over a tenth on each, by player_control_read_gamepad."""
        big, small = max(abs(x), abs(y)), min(abs(x), abs(y))
        if big <= 0.0:
            return 0.0, 0.0
        once = (1.0 + (small / big) ** 2) ** 0.5
        by = once * once if small > 0.1 * once else once
        return tuple(0.0 if v == 0.0 else (1.0 if v > 0.0 else -1.0) * (
            LOOK_DEAD + (1.0 - LOOK_DEAD) * min(1.0, abs(v) / by)) for v in (x, y))
