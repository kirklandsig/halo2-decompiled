"""How the game turns the view for a push of the look stick, so that the driver can ask how to push for a turn.

The rule is the game's (input_gamepads.cpp, input_gamepad_mapping.cpp, and player_control_read_gamepad in
player_control_gamepad_input.cpp): each axis of the stick loses a dead zone;
the two together are stretched from the stick's round to a square; what is left goes through a curve to a share of the
player's look speed; and an axis held past a threshold speeds up over some time. Near a target its aim help slows the
view. The curve, the speeds and the times are read from the running game; none is written down here. The move stick
also loses the dead zone and is stretched to a square (move_stick)."""
import math
import struct

SETTINGS = "g_globals_tag->0xf4->"
# COUNT gives the number of points on the response curve.
# RAMPS gives the threshold, yaw time and yaw factor, then the pitch time and pitch factor.
COUNT, RAMPS = SETTINGS + "0x74:2", (SETTINGS + "0x48:float3", SETTINGS + "0x54:float2")
POINTS = 16                                             # so many of the curve's values are read, four at a time
CURVE = [SETTINGS + "0x78->0x%x:float4" % (16 * i) for i in range(POINTS // 4)]
SPEED = "g_input_gamepad_globals+0x0:float2"            # degrees a second, to the side and up
HELD = "g_player_control_globals->0x8c:float2"          # seconds each axis's magnitude meets the ramp threshold
VIEW = "g_player_control_globals->0x24:float2"          # the view's own yaw and pitch, in radians
# The game's aim help. The first number is how much it slows the view: the turn speed is multiplied by
# 1 - slowdown * strength, and the strength counts as 1 right at a target. The second number is not used here.
HELP = SETTINGS + "0x0:float2"
READS = [VIEW, HELP, COUNT] + list(RAMPS) + CURVE + [SPEED, HELD]
DEAD = 9000.0 / 32767.0                                 # the dead zone (src/players/input_gamepads.cpp)
LOOK_ERROR_DEGREES = 0.05                               # ignore turns this small on either axis
# the lines that take back what is still to come and let both sticks go: a push whose end is taken back goes on
LET_GO = ("+0 drop", "+0 stick left 0 0", "+0 stick right 0 0")


def move_stick(right, ahead):
    """Where the move stick is pushed for a walk so far to the right of the view and ahead. Each axis loses its dead
    zone before the two make a direction, which would bend a full push toward the nearer axis by up to 16 degrees:
    both go as far past theirs as keeps the direction. A push along one axis is as strong as it is asked for; none goes
    past the stick's end, for the runtime takes no such line."""
    pace = math.hypot(right, ahead)
    if pace <= DEAD:
        return 0.0, 0.0
    past = (min(pace, 1.0) - DEAD) / pace
    return tuple(math.copysign(DEAD + past * abs(v), v) if abs(v) > 0.005 else 0.0 for v in (right, ahead))


def floats(v, n):
    """n floats of a read (its bytes, or the numbers), or None."""
    if isinstance(v, (bytes, bytearray)) and len(v) == 4 * n:
        v = struct.unpack("<%df" % n, v)
    if not isinstance(v, (list, tuple)) or len(v) != n or any(x != x or abs(x) > 1e6 for x in v):
        return None
    return tuple(v)


def read_curve_points(reads, key, count):
    """Read up to four curve points, ignoring any values beyond the end of the curve.
    Retry a failed full group once. In port/winplay each get reads the running game again."""
    if count == 4:
        points = floats(reads.get(key), count)
        if points is not None:
            return points
    raw = reads.get(key)
    if isinstance(raw, (bytes, bytearray)):
        raw = raw[:4 * count]
    elif isinstance(raw, (list, tuple)):
        raw = raw[:count]
    return floats(raw, count)


def least_turn_input(turn, degrees, high, iterations):
    """Bisect the input range from zero to high and return the upper estimate for the requested turn."""
    low = 0.0
    for _ in range(iterations):
        mid = (low + high) / 2.0
        if turn(mid) < degrees:
            low = mid
        else:
            high = mid
    return high


class Look:
    """The game's own rule for the look stick. read makes a Look from the settings as they are read, or returns None
    where one is missing or out of range. Only the aim help may be missing: it then counts as 0."""

    def __init__(self, curve, threshold, ramps, speed, aim_help=(0.0, 0.0)):
        self.curve, self.threshold, self.ramps, self.speed = curve, threshold, ramps, speed
        self.speed_at_target = 1.0 - min(0.9, max(0.0, aim_help[0]))  # fraction of full turn speed

    @classmethod
    def read(cls, reads):
        n = reads.get(COUNT)
        yaw, pitch, speed = (floats(reads.get(k), m) for k, m in ((RAMPS[0], 3), (RAMPS[1], 2),
                                                                  (SPEED, 2)))
        if not isinstance(n, int) or not 2 <= n <= POINTS or None in (yaw, pitch, speed):
            return None
        curve = []
        for start in range(0, n, 4):
            points = read_curve_points(reads, CURVE[start // 4], min(4, n - start))
            if points is None:
                return None
            curve.extend(points)
        if min(speed) <= 0.0 or max(speed) > 1000.0 or curve[-1] <= 0.0 or min(yaw[1], pitch[0]) < 0.0:
            return None
        return cls(curve, yaw[0], (yaw[1:3], pitch), speed, floats(reads.get(HELP), 2) or (0.0, 0.0))

    def share(self, v):
        """The curve at a deflection of 0 to 1 (player_control_sample_response_curve)."""
        at = min(1.0, max(0.0, v)) * (len(self.curve) - 1)
        i = min(int(at), len(self.curve) - 2)
        return self.curve[i] + (self.curve[i + 1] - self.curve[i]) * (at - i)

    def turn(self, axis, v, seconds, held=0.0):
        """The degrees that axis (0 to the side, 1 up) turns with the deflection v (past the dead zone) for so long."""
        ramp_seconds, factor = self.ramps[axis]
        if abs(v) < self.threshold:
            extra = 0.0
        elif ramp_seconds <= 0.0:
            extra = (factor - 1.0) * seconds
        else:
            def area(t):
                return t * t / (2.0 * ramp_seconds) if t < ramp_seconds else t - ramp_seconds / 2.0
            extra = (factor - 1.0) * (area(held + seconds) - area(held))
        return self.share(abs(v)) * self.speed[axis] * (seconds + extra)

    def seconds_to_turn(self, axis, degrees, held=0.0, most=3.0):
        """Return the seconds needed to turn the axis by the requested angle at full deflection.
        Return most if the turn takes longer."""
        return least_turn_input(lambda duration: self.turn(axis, 1.0, duration, held), degrees, most, 24)

    def deflection(self, axis, degrees, seconds, held=0.0):
        """Return the deflection past the dead zone needed to turn the axis by the requested angle in that time.
        The result ranges from 0 to 1. Return 1 if even full deflection falls short."""
        return least_turn_input(lambda amount: self.turn(axis, amount, seconds, held), degrees, 1.0, 20)

    @staticmethod
    def stick(x, y):
        """Where the stick is pushed for those two deflections past the dead zone (signs kept): a push on both axes is
        stretched twice on the way in, by input_apply_layouts and, over a tenth on each, by
        player_control_read_gamepad."""
        ax, ay = abs(x), abs(y)
        if max(ax, ay) <= 0.0:
            return 0.0, 0.0
        slope = min(ax, ay) / max(ax, ay)
        once = math.sqrt(1.0 + slope * slope)
        by = once * once if min(ax, ay) > 0.1 * once else once
        return tuple(0.0 if v == 0.0 else math.copysign(DEAD + (1.0 - DEAD) * min(1.0, abs(v) / by), v)
                     for v in (x, y))

    def push_seconds(self, ex, ey, least_seconds, held):
        """Return the longer of the minimum duration and the two turn times, in seconds.
        Each turn time is capped at three seconds."""
        seconds = least_seconds
        for axis, error in enumerate((ex, ey)):
            if abs(error) > LOOK_ERROR_DEGREES:
                seconds = max(seconds, self.seconds_to_turn(axis, abs(error), held[axis]))
        return seconds

    def deflections(self, ex, ey, seconds, held):
        """Return both signed deflections for a fixed duration, even if one axis cannot turn far enough."""
        return tuple(0.0 if abs(error) <= LOOK_ERROR_DEGREES else
                     math.copysign(self.deflection(axis, abs(error), seconds, held[axis]), error)
                     for axis, error in enumerate((ex, ey)))

    def push(self, ex, ey, least_seconds, held=(0.0, 0.0)):
        """Return the deflections and duration of one push to turn by ex and ey degrees together.
        The deflections are past the dead zone. The duration is at least least_seconds seconds."""
        seconds = self.push_seconds(ex, ey, least_seconds, held)
        return self.deflections(ex, ey, seconds, held), seconds
