"""Check every sample of the sounds that routing.c places and positions_test.c plays on the test clock.
Start with positions_part for the four speaker gains, room_sends_part for the sound sent to the rooms,
moving_part for changes in gain as a sound moves, or inherited_voice_part for a sound that begins in the voice of another.
That last part checks the onset at each ear as one voice takes over from another.
GlidingVoice models how the gains change between moves.
"""
import math

from test_reference import reflections, single
from test_runs import FRAMES_PER_MS, wrapped_product_modulo
from test_speakers import answer_problems

# POSITIONS are the places of the source, in the order of positions in positions_test.c. The two tables must agree.
POSITIONS = ((0, 0, 2), (-3, 0, 0), (3, 0, 0), (0, 0, -1), (-1, 0, 1), (1.5, 0, -0.5), (0, 2, 0), (1, -1, 2),
             (-2, 0.5, -3), (0, 0, 0))
SOUND_FRAMES = 100 * FRAMES_PER_MS
ROOM_GAP_FRAMES = 200 * FRAMES_PER_MS
EAR_TAIL_FRAMES = 30 + 30  # the far ear's delay and its filter
# Label, speakers, light positional processing and listener direction for each fixed sound.
FIXED_CASES = (
    ("six speakers, the listener facing +Z", 6, True, "ahead"),
    ("six speakers, the listener turned to face +X", 6, True, "turned"),
    ("the stereo pair", 2, True, "ahead"),
    ("six speakers without the game's selection", 6, False, "ahead"),
)
FACINGS = {"ahead": (0.0, 0.0, 1.0), "turned": (1.0, 0.0, 0.0)}


def known_sound(count):
    """Return the test programs' nonzero samples, alternating in sign and starting positive."""
    return [(-1 if i % 2 else 1) * (3000 + wrapped_product_modulo(i, 7919, 5000)) for i in range(count)]


def azimuth(at, facing):
    """Signed angle in radians. The test listener always has +Y up."""
    x, _, z = at
    fx, _, fz = facing
    right, ahead = x * fz - z * fx, x * fx + z * fz
    return math.atan2(right, ahead) if right or ahead else 0


def position_gains(at, forward, light):
    """The levels before filtering, for bins 6 to 9."""
    if not light:
        pan = math.sin(azimuth(at, forward))
        left, right = math.sqrt((1 - pan) / 2), math.sqrt((1 + pan) / 2)
        return {6: left, 7: right, 8: left, 9: right}
    angle = abs(math.degrees(azimuth(at, forward)))
    rear = max(0, min(1, (angle - 45) / 90))
    meters = math.hypot(at[0], at[2])
    if meters < .5:
        rear = .5 + (rear - .5) * meters / 2
    front, back = math.sqrt(1 - rear), math.sqrt(rear)
    return {6: front, 7: front, 8: back, 9: back}


def on_front(value, width):
    """A frame with VALUE on both speakers in front"""
    return (value, value) + (0,) * (width - 2)


def sound_runs(recording):
    """Return each run of non-silent frames as (first frame, exclusive end frame)."""
    runs, start = [], None
    for i in range(len(recording) + 1):
        loud = i < len(recording) and any(recording.frame(i))
        if loud and start is None:
            start = i
        elif not loud and start is not None:
            runs.append((start, i))
            start = None
    return runs


def first_wrong(recording, start, wanted, what):
    """The first frame from START on that is not the one WANTED, as a list of one problem or none"""
    for k, frame in enumerate(wanted):
        heard = recording.frame(start + k)
        if heard != frame:
            return [f"{what}, frame {k}: {heard}, not {frame}"]
    return []


# Original library, relative to the same noise without a place. Each row
# gives the eight bands in dB, alone and with the same sound sent directly.
EDGES = (40, 125, 250, 500, 1000, 2000, 4000, 8000, 12000)
MEASURED = {
    (  0, "both"): ((  1.2,   1.0,   0.5,  -1.5,  -1.9,  -2.5,  -4.5,  -1.9),
                     (  6.6,   6.5,   6.2,   5.1,   4.9,   4.1,   1.9,   2.8)),
    ( 15, "near"): (( -1.2,  -1.5,  -2.1,  -3.8,  -2.6,  -2.5,  -3.6,  -2.4),
                     (  5.4,   5.3,   5.0,   4.3,   4.8,   4.8,   3.4,   3.6)),
    ( 15, "far"):  ((  4.8,   4.6,   4.1,   1.9,   1.1,  -1.2,  -5.5,  -2.7),
                     (  8.8,   8.6,   8.0,   6.1,   4.2,  -3.3,  -0.4,   3.6)),
    ( 30, "near"): (( -1.8,  -1.6,  -1.3,  -0.6,  -1.2,  -0.8,  -0.8,  -2.9),
                     (  5.2,   5.2,   5.4,   5.7,   5.4,   5.4,   4.4,   2.4)),
    ( 30, "far"):  ((  6.9,   6.7,   6.0,   2.9,   1.7,  -0.8,  -7.1,  -5.5),
                     ( 10.1,   9.7,   8.6,   3.8,  -3.4,   3.8,   0.1,   0.9)),
    ( 45, "near"): (( -1.8,  -1.6,  -0.9,   1.2,   2.3,   0.9,  -0.7,  -1.2),
                     (  5.1,   5.3,   5.6,   6.6,   7.1,   6.1,   3.5,   0.9)),
    ( 45, "far"):  ((  8.4,   8.2,   7.6,   4.4,  -0.9,  -1.8,  -8.1, -10.6),
                     ( 11.2,  10.6,   8.8,   0.5,   1.2,   2.4,   1.3,  -0.2)),
    ( 60, "near"): (( -4.4,  -3.8,  -2.3,   0.5,   0.9,  -1.0,  -0.5,   0.5),
                     (  4.1,   4.3,   4.8,   6.2,   6.4,   5.4,   5.0,   4.6)),
    ( 60, "far"):  ((  8.5,   8.3,   8.1,   6.5,   0.9,  -4.4, -10.3, -13.8),
                     ( 11.2,  10.5,   8.6,   3.1,   5.2,   1.5,   0.0,   0.2)),
    ( 75, "near"): (( -3.7,  -3.1,  -1.7,   0.9,   0.5,  -6.9,   0.5,   1.1),
                     (  4.3,   4.6,   5.2,   6.5,   5.7,   2.8,   5.8,   4.2)),
    ( 75, "far"):  ((  7.5,   7.5,   7.4,   6.9,   4.5,  -6.0, -12.9, -17.0),
                     ( 10.5,   9.7,   7.6,   4.5,   6.7,   0.7,   0.4,   0.1)),
    ( 90, "near"): ((-15.3, -10.8,  -6.3,  -1.3,  -0.6, -11.7,   0.7,   1.0),
                     (  1.2,   1.7,   2.8,   5.2,   5.2,   0.6,   5.8,   6.2)),
    ( 90, "far"):  ((  6.5,   6.5,   6.5,   6.2,   4.7,  -2.7, -10.7, -12.3),
                     (  9.8,   9.0,   6.8,   3.7,   6.8,   1.6,   0.6,  -0.1)),
    (105, "near"): (( -8.0,  -6.3,  -3.5,   0.6,   1.4,  -7.9,   1.4,   1.4),
                     (  2.9,   3.3,   4.2,   6.2,   6.1,  -0.2,   5.8,   6.3)),
    (105, "far"):  ((  7.4,   7.3,   7.3,   6.8,   4.3,  -6.2, -11.5, -14.9),
                     ( 10.4,   9.7,   7.7,   4.0,   6.8,   0.5,   0.3,   0.3)),
    (120, "near"): (( -5.0,  -4.1,  -2.3,   1.1,   1.8,  -6.6,   3.1,   1.7),
                     (  3.9,   4.2,   4.9,   6.5,   6.2,  -0.2,   6.7,   6.2)),
    (120, "far"):  ((  8.4,   8.3,   8.0,   6.3,   0.3,  -4.7, -10.1, -11.8),
                     ( 11.1,  10.4,   8.5,   2.9,   4.9,   1.5,   0.0,   0.4)),
    (135, "near"): ((  0.7,   1.2,   2.2,   4.3,   3.9,  -2.1,   2.6,   0.4),
                     (  6.4,   6.6,   7.2,   8.4,   7.5,   2.9,   6.4,   4.0)),
    (135, "far"):  ((  7.9,   7.7,   7.1,   4.0,  -0.3,  -1.9,  -7.4, -12.2),
                     ( 10.8,  10.2,   8.5,   0.1,   1.4,   2.4,   1.3,   0.0)),
    (150, "near"): ((  4.3,   4.6,   5.2,   6.4,   5.7,   1.1,  -1.1,  -3.8),
                     (  8.5,   8.6,   9.0,   9.7,   8.5,   3.5,   2.6,  -0.3)),
    (150, "far"):  ((  6.4,   6.2,   5.7,   3.8,   2.7,  -1.6,  -6.7, -11.3),
                     (  9.7,   9.4,   8.5,   4.5,  -2.4,   4.1,   0.3,   0.1)),
    (165, "near"): ((  5.2,   5.2,   5.4,   5.8,   5.3,   0.2,  -5.3,  -9.9),
                     (  9.0,   9.0,   9.1,   9.2,   8.1,   3.0,  -0.2,  -1.3)),
    (165, "far"):  ((  5.4,   5.3,   5.2,   4.6,   3.7,  -1.2,  -5.5, -10.9),
                     (  9.1,   9.0,   8.7,   7.5,   3.6,  -5.9,   2.5,  -0.5)),
    (180, "both"): ((  5.2,   5.2,   5.2,   5.2,   4.6,  -0.5,  -5.7, -12.1),
                     (  9.0,   9.0,   9.0,   8.8,   7.6,   2.8,  -1.4,  -1.5)),
}

# Independent of the band check, the scalar player adds the taps in each
# group directly. Each row holds the delay, near weights and far weights.
GROUPS = ((0, 1), (1, 2), (2, 3), (3, 4), (4, 6), (6, 8), (8, 11), (11, 15), (15, 21), (21, 31))
WEIGHTS = (
    ( 0, ( 0.051547,  0.432294,  0.206629, -0.127472,  0.260604, -0.174518,  0.085514, -0.021809,  0.015285,  0.015547),
         ( 0.051547,  0.432294,  0.206629, -0.127472,  0.260604, -0.174518,  0.085514, -0.021809,  0.015285,  0.015547)),
    ( 4, ( 0.099479,  0.361043,  0.392722, -0.349842,  0.269954, -0.245787,  0.054642,  0.012457, -0.008348,  0.014961),
         ( 0.254476,  0.289767,  0.070838,  0.013886,  0.345233, -0.016033, -0.005568,  0.057783, -0.010128,  0.031176)),
    (11, ( 0.076120,  0.509115,  0.371738, -0.173110,  0.175549, -0.228884,  0.072028,  0.005786, -0.005548, -0.007335),
         ( 0.209927,  0.218285,  0.125752,  0.103130,  0.316054,  0.032302,  0.046786,  0.050893, -0.009631,  0.059676)),
    (18, ( 0.211396,  0.318722,  0.506714, -0.161293,  0.262986, -0.217157,  0.111213, -0.114993,  0.010797, -0.011383),
         ( 0.137018,  0.232348,  0.199153,  0.120643,  0.200932,  0.123820,  0.022659,  0.084113,  0.037499,  0.070626)),
    (24, ( 0.494750,  0.132575,  0.495296, -0.340843,  0.230470, -0.277942,  0.139734, -0.086306, -0.004198, -0.015318),
         ( 0.109372,  0.188716,  0.192568,  0.155561,  0.171436,  0.139275,  0.075622,  0.124730,  0.093685,  0.011761)),
    (29, ( 0.516886, -0.042687,  0.452790, -0.345419,  0.180322, -0.214772,  0.268653, -0.097289, -0.015656, -0.020467),
         ( 0.061219,  0.138414,  0.172427,  0.182773,  0.175986,  0.169073,  0.170781,  0.113024,  0.037507, -0.002607)),
    (30, ( 0.319980, -0.121540,  0.367007, -0.269186,  0.213616, -0.323584,  0.295223, -0.107389, -0.015703, -0.034210),
         ( 0.050094,  0.193020,  0.241190,  0.210532,  0.169588,  0.204177,  0.152800,  0.074283,  0.000743, -0.009000)),
    (28, ( 0.308303,  0.133489,  0.232134, -0.311085,  0.216003, -0.249229,  0.335250, -0.121314, -0.021380, -0.033515),
         ( 0.076895,  0.159819,  0.202177,  0.187920,  0.161964,  0.167138,  0.155412,  0.115814,  0.042336, -0.011993)),
    (23, ( 0.282137,  0.254851,  0.063975, -0.083614,  0.130357, -0.233876,  0.389925, -0.137246, -0.014181, -0.032349),
         ( 0.077882,  0.163377,  0.215878,  0.177094,  0.131964,  0.144360,  0.069503,  0.126104,  0.100731,  0.014762)),
    (18, ( 0.295967,  0.350404,  0.153067,  0.011188,  0.056341, -0.127277,  0.377986, -0.014122, -0.079869, -0.019285),
         ( 0.124753,  0.189272,  0.265629,  0.185741,  0.149636,  0.118774,  0.039746,  0.077148,  0.021671,  0.066430)),
    (13, ( 0.014143,  0.231136,  0.253385,  0.413710,  0.228272,  0.030402,  0.263501, -0.014884, -0.073113, -0.004313),
         ( 0.189731,  0.232384,  0.288650,  0.181951,  0.154818,  0.125799,  0.056779,  0.058280, -0.015999,  0.032727)),
    ( 6, ( 0.019404,  0.188406,  0.234151,  0.375337,  0.243627,  0.099029,  0.164256,  0.015689, -0.028091, -0.007965),
         ( 0.169647,  0.244682,  0.306396,  0.236721,  0.164467,  0.129999,  0.034333,  0.068283, -0.024035,  0.007811)),
    ( 0, (-0.003047,  0.181608,  0.232878,  0.360819,  0.227015,  0.113289,  0.127582,  0.026099, -0.011584, -0.006349),
         (-0.003047,  0.181608,  0.232878,  0.360819,  0.227015,  0.113289,  0.127582,  0.026099, -0.011584, -0.006349)),
)


def ear_settings(angle, side):
    """Scalar reference for one ear. ANGLE counts three-degree steps."""
    far = side != (angle >= 0)
    row, step = divmod(abs(angle), 5)
    a, b = WEIGHTS[row], WEIGHTS[min(row + 1, 12)]
    delay = round((a[0] * (5 - step) + b[0] * step) / 5) if far else 0
    return (delay, *(x + (y - x) * (step / 5) for x, y in zip(a[1 + far], b[1 + far])))


class Ear:
    """Play one ear one sample at a time, keeping both histories across short calls."""

    def __init__(self):
        self.raw, self.delayed = [0] * 31, [0] * 31
        self.target = None

    def play(self, samples, settings):
        if self.target != settings:
            self.done = BLOCK if self.target is None else 0
            self.start = self.current if self.target else settings
            self.target = settings
        for x in samples:
            self.raw.append(x)
            if self.done < BLOCK:
                self.done += 1
                self.current = tuple(a + (b - a) * (self.done / BLOCK) for a, b in zip(self.start, self.target))
            else:
                self.current = self.target
            delay = self.current[0]
            k = -1 - int(delay)
            y = self.raw[k] + (delay % 1) * (self.raw[k - 1] - self.raw[k])
            self.delayed.insert(0, y)
            self.delayed.pop()
            yield sum(w * sum(self.delayed[a:b]) for w, (a, b) in zip(self.current[1:], GROUPS))


def ear_angle(angle, width):
    """The stereo pair uses the full angle. Six speakers mirror it into the front half."""
    if width == 6 and abs(angle) > 30:
        return (60 if angle > 0 else -60) - angle
    return angle


def heard(ears, samples, angle, light):
    """The samples at the four corners before their gains. Both pairs play the same two ears."""
    if not light:
        return ((x, x, x, x) for x in samples)
    return ((left, right, left, right) for left, right in
            zip(*(ear.play(samples, ear_settings(angle, side)) for side, ear in enumerate(ears))))


def speaker_frame(gains, values, width):
    if width == 2:
        return tuple(round(x) for x in values[:2])
    left, right, back_left, back_right = (round(x * g) for x, g in zip(values, gains))
    return left, right, 0, 0, back_left, back_right


def check_placed_sound(recording, start, at, facing, light, sound, tail=EAR_TAIL_FRAMES):
    """Compare every sample, including the delayed end unless the sound was stopped."""
    angle = round(math.degrees(azimuth(at, facing)) / 3)
    gains = position_gains(at, facing, light)
    ears = Ear(), Ear()
    values = heard(ears, sound + [0] * tail, ear_angle(angle, recording.width), light)
    frames = (speaker_frame(gains.values(), row, recording.width) for row in values)
    return first_wrong(recording, start, frames, f"position {at}")


def capture_places(bench, channels, light, listener, mode=None):
    """One capture of positions_test: the recording and the problems that every one may have"""
    arguments = ["light" if light else "plain", listener]
    if mode:
        arguments.append(mode)
    recording = bench.record("positions_test", arguments, channels)
    return recording, answer_problems(recording.lines, channels) + ([recording.said] if recording.said else [])


def ear_checks(bench, check):
    """Check the delay and all taps at every step, then the six-speaker split."""
    def clicks(width):
        recording, problems = capture_places(bench, width, True, "ahead", "ears")
        check(f"{width} speakers record the clicks", problems)
        return [[recording.channel(c)[i:i + 64] for c in range(width)] for i in range(0, len(recording), 64)]

    stereo, six = clicks(2), clicks(6)
    # After 61 steps come the raised and mirrored clicks, three close ones,
    # the distance check, the first angle boundary and four in game units.
    impulse = 16000
    problems = []
    if stereo[0][0] != stereo[0][1] or not any(stereo[0][0][1:]):
        problems.append("the click ahead should be filtered equally at both ears")
    if stereo[61] != stereo[30] or stereo[62] != stereo[30][::-1]:
        problems.append("a raised or mirrored click at the side changed the angle")
    # Distance 5, minimum 1 and maximum 9 give (1 / 5) * (4 / 8).
    if any(abs(a - b / 10) > 1 for side, ref in zip(stereo[66], stereo[30]) for a, b in zip(side, ref)):
        problems.append("the distance loss left out height")
    if stereo[67] != stereo[0] or stereo[68] != stereo[1] or stereo[1] == stereo[0]:
        problems.append("1.4 and 1.6 degrees do not straddle the first three-degree step")
    check("direction in the listener's plane, distance in space, angles in steps of three degrees", problems)

    problems = []
    for step, pair in enumerate(stereo[:61]):
        for side, click in enumerate(pair):
            expected = Ear().play([impulse] + [0] * 63, ear_settings(step, side))
            wrong = next((i for i, (x, y) in enumerate(zip(click, expected)) if x != round(y)), None)
            if wrong is not None:
                problems.append(f"{3 * step} degrees, ear {side}, wrong click at frame {wrong}")
    check("both ears at every angle step, including the far ear's delay and the last tap", problems)

    problems = []
    if stereo[70] != stereo[0] or stereo[71] != stereo[60] or stereo[72] != stereo[60]:
        problems.append("a close sound changed its tone on stereo")
    if six[69] != six[64]:
        problems.append("the quarter-meter click changed in the game's world units")
    # At the feet each pair is down 3.0 dB. At 0.49 m behind, the front
    # is down 4.2 dB and the rear 2.1 dB. Height changes neither split.
    close = {63: 0, 64: .4375, 65: .5, 70: .5, 71: .6225, 72: .6225}
    for index in [*range(61), *close]:
        step = min(index, 60 - index) if index <= 60 else 0
        reference = stereo[step]
        rear = close.get(index, min(1, max(0, (index - 15) / 30)))
        for first, power in ((0, 1 - rear), (4, rear)):
            if any(abs(sample - x * math.sqrt(power)) > 1 for side in (0, 1)
                   for sample, x in zip(six[index][first + side], reference[side])):
                problems.append(f"click {index}, pair starting at channel {first}, expected power share {power:.3f}")
        if any(six[index][2]) or any(six[index][3]):
            problems.append(f"click {index} reached the center or low speaker")
    check("both pairs use the forward angle and split power by angle and horizontal distance", problems)


def noise_checks(bench, check):
    """Measure the mixer's output against the original library, without using WEIGHTS."""
    period = 960
    bands = len(EDGES) - 1

    def measured(angle, ear, direct):
        key = angle, "both" if angle in (0, 180) else ear
        return MEASURED[key][direct]

    for width, mode in ((2, "noise"), (2, "both"), (6, "noise")):
        recording, problems = capture_places(bench, width, True, "ahead", mode)
        channels = [recording.channel(c) for c in range(width)]

        def power(index, side, band):
            start = (2 * (bands * index + band) + 1) * period
            # On six speakers add the powers of the two corners on this side.
            return sum(x * x for channel in channels[side::4] for x in channel[start:start + period])

        errors = []
        total = expected = 0
        for step in range(61):
            degrees = 3 * ear_angle(step, width)
            row, part = divmod(degrees, 15)
            for side, ear in enumerate(("far", "near")):
                low = measured(15 * row, ear, mode == "both")
                high = measured(15 * (row + 1), ear, mode == "both") if part else low
                row_errors = []
                for band, (a, b) in enumerate(zip(low, high)):
                    reference = power(0, side, band)
                    heard = power(step + 1, side, band)
                    # Between two measured directions a placed sound's level
                    # lies between theirs. With a direct copy it need not: the
                    # tone at which the two cancel moves with the delay.
                    total += heard
                    expected += reference * 10 ** ((a + (b - a) * part / 15) / 10)
                    level = 10 * math.log10(heard / reference) if heard and reference else -math.inf
                    error = max(min(a, b) - level, level - max(a, b))
                    if error > 4 and not (part and mode == "both"):
                        problems.append(f"{3 * step} degrees, {ear} ear, {EDGES[band]}–{EDGES[band + 1]} Hz, "
                                        f"{level:.2f} dB, expected {a:.2f} to {b:.2f} dB")
                    if not part:
                        row_errors.append(error)
                if row_errors:
                    mean = sum(row_errors) / bands
                    if mean > 1:
                        problems.append(f"{3 * step} degrees, {ear} ear, mean absolute error {mean:.2f} dB")
                    errors.extend(row_errors)
        mean = sum(errors) / len(errors)
        difference = 10 * math.log10(total / expected) if total and expected else -math.inf
        if abs(difference) > .2:
            problems.append(f"combined power differs by {difference:.2f} dB")
        path = "placed and direct" if mode == "both" else "placed"
        check(f"{width} speakers, {path}, eight bands through 12 kHz, mean error {mean:.2f} dB, "
              f"largest {max(errors):.2f} dB, combined {difference:+.2f} dB", problems)


def pass_checks(bench, check):
    """A constant input exposes a click as a step in level."""
    ahead = list(Ear().play([8000] * BLOCK, ear_settings(0, 0)))[-1]
    for width in (2, 6):
        recording, problems = capture_places(bench, width, True, "ahead", "pass")
        for side in range(width):
            levels = recording.channel(side)
            # Ahead the filter raises a steady level by about 1.2 dB.
            # Both handoffs must follow the glide all the way to its end.
            if side < 2:
                for fade, start, end in ((levels[BLOCK - 1:2 * BLOCK], 8000 + .001 * ahead, ahead),
                                         (levels[-BLOCK - 1:], ahead, 8000)):
                    if any(abs(x - (start + (end - start) * i / BLOCK)) > 1 for i, x in enumerate(fade)):
                        problems.append(f"channel {side} stepped during a handoff")
            # The largest ear gain is below three. Even a full swing
            # through that range takes at least a block.
            jump = max(abs(x - y) for x, y in zip(levels, levels[1:]))
            if jump > 3 * 8000 / BLOCK + 1:
                problems.append(f"channel {side} jumped by {jump} in one frame")
        check(f"{width} speakers, a steady sound gains a place, crosses ahead, turns back and loses its place", problems)


def search_turns(bench, check):
    """On stereo a turn can interrupt either ear's glide. After the
    shortest step (64 frames) both histories hold only the steady input.
    Only the current setting, target and time left can affect the next step.
    """
    moves = {"L": (-30, BLOCK // 4), "R": (30, BLOCK // 4), "F": (0, BLOCK)}
    seen, queue = set(), [""]
    for path in queue:
        if len(path) == 4:
            break
        for move in moves:
            steps = path + move
            recording, problems = capture_places(bench, 2, True, "ahead", "walk:" + steps)
            ears = Ear(), Ear()
            wanted = []
            for step in steps:
                angle, length = moves[step]
                samples = heard(ears, [12000] * length, angle, True)
                wanted.extend((round(left), round(right)) for left, right, *_ in samples)
            problems += first_wrong(recording, 0, wanted, "walk:" + steps)
            if problems:
                check("shortest failing sequence of turns", problems)
                return
            state = tuple((ear.current, ear.target, ear.done) for ear in ears)
            if state not in seen:
                seen.add(state)
                queue.append(steps)
    check(f"turns before the ears settle, up to four steps, {len(seen)} distinct states")


def search_moves(bench, check):
    """Try moves in breadth-first order, including reversals before a glide ends.
    F and B are exactly half a meter ahead and behind, N is 0.49 m behind
    and U is underfoot. All four use the same ear filter, so only the
    gains and time since a move can differ.
    """
    power = {"U": .5, "N": .6225, "F": 0, "B": 1}
    targets = {step: (math.sqrt(1 - rear), math.sqrt(rear)) for step, rear in power.items()}
    steady = list(Ear().play([12000] * BLOCK, ear_settings(0, 0)))
    seen, queue = set(), [("", (), 0, 0)]
    for path, current, age, left in queue:
        if len(path) == 5:
            break
        for step, target in targets.items():
            # A new glide lasts as many blocks as the previous position
            # was held. Staying put takes one block off any unfinished glide.
            moves = not path.endswith(step)
            blocks = max(1, age if moves else left)
            start = current or target
            end = tuple(a + (b - a) / blocks for a, b in zip(start, target))
            steps = path + step
            recording, problems = capture_places(bench, 6, True, "ahead", "walk:" + steps)
            for i in range(BLOCK):
                sample = steady[-1] if path else steady[i]
                front, rear = (sample * (a + (b - a) * (i + 1) / BLOCK) for a, b in zip(start, end))
                wanted = (front, front, 0, 0, rear, rear)
                got = recording.frame(len(path) * BLOCK + i)
                if len(got) != 6 or any(abs(a - b) > 1 for a, b in zip(got, wanted)):
                    problems.append(f"walk:{steps}, frame {i}, got {got}, expected {tuple(map(round, wanted))}")
                    break
            if problems:
                check("shortest failing sequence of moves", problems)
                return
            age_now = 1 if moves else age + 1
            state = step, end, age_now, blocks - 1
            if state not in seen:
                seen.add(state)
                queue.append((steps, end, age_now, blocks - 1))
    check(f"moves across half a meter, up to five steps, {len(seen)} distinct states")


def ending_checks(bench, check):
    """The far ear can ring into the next block, but never past an explicit stop."""
    facing = FACINGS["ahead"]
    for width in (2, 6):
        recording, problems = capture_places(bench, width, True, "ahead", "endings")
        if "TAIL 0 1" not in recording.lines:
            problems.append("the buffer did not keep its tail after playback ended")
        start = 0
        for at in POSITIONS[1:3]:
            for length in range(200, 301):
                wrong = check_placed_sound(recording, start, at, facing, True, known_sound(length), tail=2 * BLOCK - length)
                problems.extend(f"{length} frames, {error}" for error in wrong)
                start += 2 * BLOCK
        check(f"{width} speakers, both sides, every length from 200 to 300 frames and the far ear's last sample", problems)

    packet = known_sound(2 * BLOCK)
    for mode, label in (("stop_input", "a stream keeps feeding a stopped buffer"),
                        ("flush", "a stream is flushed and refilled at the packet boundary")):
        recording, problems = capture_places(bench, 6, True, "ahead", mode)
        problems += check_placed_sound(recording, 0, POSITIONS[2], facing, True, packet[:BLOCK], tail=0)
        problems += check_placed_sound(recording, BLOCK, POSITIONS[0], facing, True, packet[BLOCK:])
        check(f"{label}, with fresh ears and gains", problems)

    recording, problems = capture_places(bench, 6, True, "ahead", "refill")
    problems += check_placed_sound(recording, 0, POSITIONS[2], facing, True, packet)
    check("a refill without a flush keeps the far ear's delay across the packet boundary", problems)


def positions_part(bench, check):
    """A sound at each of the positions in turn"""
    bench.program("positions_test")
    ear_checks(bench, check)
    noise_checks(bench, check)
    pass_checks(bench, check)
    search_moves(bench, check)
    search_turns(bench, check)
    ending_checks(bench, check)
    sound = known_sound(SOUND_FRAMES)
    for label, channels, light, listener in FIXED_CASES:
        if not light:
            label += ": the four keep the pan's two levels"
        recording, problems = capture_places(bench, channels, light, listener)
        if len(recording) != 2 * SOUND_FRAMES * len(POSITIONS):
            problems.append(f"unexpected recording length {len(recording)}")
        for i, at in enumerate(POSITIONS):
            problems += check_placed_sound(recording, 2 * i * SOUND_FRAMES, at, FACINGS[listener], light, sound,
                                           tail=SOUND_FRAMES)
        check(f"{label} ({len(POSITIONS)} positions, {SOUND_FRAMES} frames each, every channel)", problems)


# The rooms' bin 10. Where the game places a sound itself it uses the combined power of the four speakers and applies
# the sound class's reverb offset. Here the port gives the rooms a placed source at its whole level.
# Without the selection they take the mean of the pan's two sides.
# The five early reflections coincide after ROOM_DELAY_FRAMES. The late field is off.
FIRST_ROOM_EFFECT = 9
ROOM_DELAY_FRAMES = 7200
ROOM_LINE = f"ROOM {FIRST_ROOM_EFFECT} {ROOM_DELAY_FRAMES}"


def room_sends_part(bench, check):
    bench.program("positions_test")
    whole = "the room receives the same level at every position"
    sound = known_sound(SOUND_FRAMES)
    cases = [(*case, "room") for case in FIXED_CASES]
    cases.append(("six speakers after sounds with an infinite place, distance and room loss", 6, True, "ahead", "lost"))
    for label, channels, light, listener, mode in cases:
        label += ": " + (whole if light else "the rooms take the mean of the pan's two sides")
        recording, problems = capture_places(bench, channels, light, listener, mode)
        if ROOM_LINE not in recording.lines:
            problems.append("the room was not programmed")
        if mode == "lost":          # Skip three 0.1 s sounds and the 0.2 s gap after each.
            del recording.samples[:3 * channels * (SOUND_FRAMES + ROOM_GAP_FRAMES)]
        interval = SOUND_FRAMES + ROOM_GAP_FRAMES
        if len(recording) != interval * len(POSITIONS):
            problems.append(f"unexpected recording length {len(recording)}")
        for i, at in enumerate(POSITIONS):
            start = i * interval
            bins = position_gains(at, FACINGS[listener], light)
            left, right = (1.0, 1.0) if light else (bins[6], bins[7])
            problems += check_placed_sound(recording, start, at, FACINGS[listener], light, sound)
            # Check both the gap before the return, from the far ear's last frame on, and the filter's tail after the sound.
            sent = [(left * x + right * x) / 2 for x in sound] + [0] * (ROOM_GAP_FRAMES - ROOM_DELAY_FRAMES)
            echo = [0] * (ROOM_DELAY_FRAMES - SOUND_FRAMES - EAR_TAIL_FRAMES) + reflections(sent)
            problems += first_wrong(recording, start + SOUND_FRAMES + EAR_TAIL_FRAMES, (on_front(round(x), channels) for x in echo),
                                    f"position {at}, its reflection")
        check(f"{label} ({len(POSITIONS)} positions, {SOUND_FRAMES} frames of the sound and of its reflection each)", problems)


# In light mode a gain moves linearly from its current value to its target.
# A glide normally lasts as long as the interval between moves. After more than GLIDE_STILL game frames
# or half a second at rest, use the interval between the last two commits instead.
# Clamp the duration to one mixer block at minimum and half a second at maximum.
BLOCK = 256
GLIDE_LEAST, GLIDE_MOST, GLIDE_STILL = BLOCK, 24000, 3


def blocks(first, frames):
    """The blocks in which the mixer renders a work call: (first frame, frames)"""
    return [(at, min(BLOCK, first + frames - at)) for at in range(first, first + frames, BLOCK)]


def glide_back(k, total):
    """How much of its way frame K of a glide of TOTAL frames still has to go"""
    return (total - 1 - k) * (1.0 / total) if k < total else 0.0


def glide_gain(start, end, back):
    return end - (end - start) * back


def direct_path(route):
    """Return the index of the first of three paths per route, the one to the speakers or a bus."""
    return 3 * route


def route_paths(route):
    """Return the direct path and both room paths in mixer order."""
    direct = direct_path(route)
    return direct, direct + 1, direct + 2


class GlidingVoice:
    """Model one voice's gains as in struct sound_glide.
    Each path stores [starting gain pair, target gain pair, glide length in frames, frames rendered].
    """

    def __init__(self, light):
        self.light = light
        self.paths, self.bins, self.known = {}, {}, set()       # known: the paths that the last block routed
        self.at = self.moved_at = self.committed_at = 0         # frames: after the last block, of the last move and commit
        self.frames_per_commit = 0      # mixer frames between the last two game commits
        self.glides = []                # each block with a move: [the glide's frames, those rendered before the next]
        self.steepest = 0.0             # the largest change of a gain per frame during a glide

    def commit(self, frame):
        """The game's commit of its deferred settings, once a frame of its own"""
        self.frames_per_commit, self.committed_at = frame - self.committed_at, frame

    def start(self):
        """A sound that starts has nothing to glide from"""
        self.known = set()

    def glide_length(self, frame):
        since = frame - self.moved_at
        if since > GLIDE_MOST or (self.frames_per_commit and since > GLIDE_STILL * self.frames_per_commit):
            since = self.frames_per_commit
        return min(max(since, GLIDE_LEAST), GLIDE_MOST)

    def reached(self, path):
        """The pair of gains in the last frame rendered"""
        start, end, total, done = self.paths[path]
        back = glide_back(done - 1, total) if done else 0.0
        return tuple(glide_gain(a, b, back) for a, b in zip(start, end))

    def sounding(self, route, known):
        """Return True if a known path of this route has a nonzero target gain or an unfinished glide."""
        return any(path in known and (any(self.paths[path][1]) or self.paths[path][3] < self.paths[path][2])
                   for path in route_paths(route))

    def block(self, frame, frames, routes):
        """Advance the voice by FRAMES starting at FRAME and return the starting path states.
        Light mode omits silent routes once their gains settle. Plain mode returns every supplied path.
        Each route supplies (route number, bin, level, {path: target gain pair}).
        """
        if not self.light:
            return {path: (pair, pair, 0, 0) for _, _, _, pairs in routes for path, pair in pairs.items()}
        known = self.known if self.at == frame else set()
        starting = not known
        begun, length, routed = {}, self.glide_length(frame), set()
        glides = False
        for route, b, level, pairs in routes:
            own = set(route_paths(route))
            if self.bins.get(route, b) != b:
                known = known - own
            self.bins[route] = b
            if not level and not self.sounding(route, known):       # it stays known at nothing, to glide up from there
                self.paths.update({path: [(0.0, 0.0), (0.0, 0.0), 0, 0] for path in own})
                routed |= own
                continue
            for path, pair in pairs.items():
                if path not in known:
                    self.paths[path] = [pair, pair, 0, 0]
                elif self.paths[path][1] != pair:
                    self.paths[path] = [self.reached(path), pair, length, 0]
                    glides = True
                start, end, total, done = begun[path] = tuple(self.paths[path])
                if done < total:
                    self.steepest = max(self.steepest, *(abs(b - a) / total for a, b in zip(start, end)))
                    self.paths[path][3] = min(done + frames, total)
                routed.add(path)
        if glides:
            self.glides.append([length, 0])
        if starting or glides:
            self.moved_at = frame
        if any(done < total for _, _, total, done in begun.values()):
            self.glides[-1][1] = min(self.glides[-1][1] + frames, self.glides[-1][0])
        self.known, self.at = routed, frame + frames
        return begun


def side_gains(state, side, frames, share=1.0):
    """A path's gain on one side in each frame of a block. Both ends take the speaker's SHARE before the glide"""
    start, end, total, done = state
    start, end = start[side] * share, end[side] * share
    if done >= total:
        return [end] * frames
    return [glide_gain(start, end, glide_back(done + i, total)) for i in range(frames)]


def glide_problems(voice, wanted):
    """Return problems with the modeled glides or the largest gain change in one frame.
    WANTED gives the expected glides in the same form as voice.glides."""
    problems = [] if voice.glides == wanted else [f"the glides (frames, rendered) are {voice.glides}, not {wanted}"]
    if voice.steepest > 1 / GLIDE_LEAST:
        problems.append(f"a gain changes by {voice.steepest:.6f} of full level in one frame")
    return problems


def glide_text(voice):
    return f"{len(voice.glides)} glides, the steepest {voice.steepest * 32768:.1f} steps of 16 bits a frame" \
        if voice.glides else "no glide"


# "moving" changes position every two work calls. "turning" turns the listener every four.
# Every four calls "restarting" replays the samples from the start, while "stopping" resumes where it stopped.
# Both take the new position's gains immediately.
# For "pacing", each entry of PACE gives the interval in ms and whether the voice moves before it.
# TURNS and PACE repeat facings and pace in positions_test.c and must agree with them. The comments beside pace there say
# what its rows test.
MOVE_STEPS, MOVE_STEP_FRAMES = 20, 960
STEPS_AFTER_RESTART = 5
TURNS = tuple(tuple(single(c) for c in facing) for facing in ((0, 0, 1), (1, 0, 0), (0, 0, -1), (-1, 0, 0), (0.6, 0, 0.8)))
REST = (20, 0)
PACE = ((REST,) * 2 + ((20, 1), REST, (20, 1), (20, 1), REST, REST, (5, 1), (5, 1), (20, 1)) + (REST,) * 7 +
        ((20, 1),) + (REST,) * 3 + ((20, 1),) + (REST,) * 29 + ((20, 1), REST, (5, 0)) + (REST,) * 25 +
        ((5, 0), (20, 1), (600, 0), (20, 1)) + (REST,) * 24 + ((5, 0), (1, 1), REST, REST))
# Each change of front and rear levels, with its duration and how many frames actually played.
# Some moves change only the ears, for instance, from one side to the other.
PACE_GLIDES = [[1920, 1920], [960, 960], [2880, 240], [256, 240], [256, 256], [960, 960],
               [960, 960], [960, 960], [256, 256], [24000, 24000]]


def moving_calls(mode, listener, light):
    """For each work call give its length, corner gains, angle and whether the sound starts anew."""
    def place(at, facing):
        return position_gains(at, facing, light), round(math.degrees(azimuth(at, facing)) / 3)

    facing = FACINGS[listener]
    if mode == "pacing":
        at = 0
        for ms, move in PACE:
            at += move
            yield ms * FRAMES_PER_MS, *place(POSITIONS[at % len(POSITIONS)], facing), False
        return
    for step in range(MOVE_STEPS + (STEPS_AFTER_RESTART if mode == "restarting" else 0)):
        if mode == "turning":
            position = place((1, 0, 2), TURNS[step // 4])
        else:
            each = 2 if mode == "moving" else 4
            position = place(POSITIONS[min(step, MOVE_STEPS - 1) // each], facing)
        yield MOVE_STEP_FRAMES, *position, mode in ("restarting", "stopping") and step % 4 == 0 and step < MOVE_STEPS


def moving_problems(recording, listener, light, mode):
    """Every frame of a voice that moves while it plays, including changes during a glide."""
    voice, width = GlidingVoice(light), recording.width
    calls = list(moving_calls(mode, listener, light))
    count = sum(frames for frames, _, _, _ in calls)
    runs = sound_runs(recording)
    if not runs or runs[-1][1] > runs[0][0] + count + EAR_TAIL_FRAMES:
        return [f"runs of sound {runs[:4]} where {count} frames were played"], voice
    first, sound, at, began = runs[0][0], known_sound(count), 0, 0
    previous = None
    for frames, gains, angle, starts in calls:
        angle = ear_angle(angle, width)
        if starts or not at:
            voice.start()
            ears = Ear(), Ear()
            began = at if mode == "restarting" else 0
        if mode == "pacing":
            voice.commit(at)
        # Stereo has no changing front/rear shares. Only the ears glide.
        routes = [(i, b, 1.0, {direct_path(i): (g, g)}) for i, (b, g) in enumerate(gains.items())] if width == 6 else []
        for k, block in blocks(at, frames):
            states = voice.block(k, block, routes)
            if light and angle != previous:
                voice.moved_at = k
            previous = angle
            rows = [side_gains(states[direct_path(i)], b % 2, block) for i, b, *_ in routes]
            samples = sound[k - began:k - began + block]
            values = heard(ears, samples, angle, light)
            levels = zip(*rows) if rows else [()] * block
            wanted = (speaker_frame(now, row, width) for now, row in zip(levels, values))
            problems = first_wrong(recording, first + k, wanted, f"the block at frame {k}")
            if problems:
                return problems, voice
        at += frames
    return [], voice


def moving_part(bench, check):
    """A voice that moves, or whose listener turns, while it plays"""
    bench.program("positions_test")
    glides = "every gain glides from each move to the next"
    paced = ("each glide as long as the move before is old, at rest a frame of the game, a block at the least, half a second at "
             "the most, and a move before the last arrived sets out from where the gain is")
    for label, channels, light, listener, mode, wanted in (
            (f"six speakers, through the ten positions: {glides}", 6, True, "ahead", "moving", [[1920, 1920]] * 8),
            (f"six speakers, the same with the listener facing +X: {glides}", 6, True, "turned", "moving", [[1920, 1920]] * 9),
            (f"six speakers, the listener turning through five facings: {glides}", 6, True, "ahead", "turning",
             [[3840, 3840]] * 4),
            ("the stereo pair, through the ten positions", 2, True, "ahead", "moving", []),
            ("the stereo pair, the listener turning", 2, True, "ahead", "turning", []),
            ("six speakers without the game's selection: the gains step", 6, False, "ahead", "moving", []),
            ("six speakers, the playing voice given its sound again at a new place: that place's gains from the first frame", 6,
             True, "ahead", "restarting", []),
            ("six speakers, the voice stopped, moved and played on: the new place's gains from the first frame", 6, True,
             "ahead", "stopping", []),
            (f"six speakers, moves at an uneven pace: {paced}", 6, True, "ahead", "pacing", PACE_GLIDES),
            ("the stereo pair, moves at an uneven pace", 2, True, "ahead", "pacing", []),
            ("six speakers without the game's selection, moves at an uneven pace: the gains step", 6, False, "ahead", "pacing",
             [])):
        recording, problems = capture_places(bench, channels, light, listener, mode)
        line = f"PACING {len(PACE)} {sum(ms for ms, _ in PACE)} {sum(move for _, move in PACE)}" if mode == "pacing" else \
            f"MOVING {MOVE_STEPS} {MOVE_STEP_FRAMES}"
        if line not in recording.lines:
            problems.append("the voice was not played so")
        found, voice = moving_problems(recording, listener, light, mode)
        problems += found or glide_problems(voice, wanted)
        detail = glide_text(voice) if channels == 6 else "ear filters and delay glide over 256 frames"
        check(f"{label} (every frame of the sound, every channel, {detail})", problems)


def inherited_voice_problems(recording):
    """A new sound on the left starts with a fresh delay on the right."""
    start = next((int(line.split()[1]) for line in recording.lines if line.startswith("START ")), None)
    if start is None:
        return ["no second sound"]
    before = [recording.frame(i) for i in range(start - 480, start)]
    frames = [recording.frame(i) for i in range(start, start + SOUND_FRAMES)]
    problems = [] if all(left > right > 0 for left, right in before) else ["the first sound does not die away at the right"]
    wrong = next((i for i, (left, right) in enumerate(frames) if left <= 0 or (right != 0 if i < 30 else right <= 0)), None)
    return problems + ([] if wrong is None else [f"frame {wrong} of the second sound is {frames[wrong]}"])


def inherited_voice_part(bench, check):
    """A sound in the voice of another one that has ended"""
    bench.program("positions_test")
    recording, problems = capture_places(bench, 2, True, "ahead", "inherited")
    check("a sound that takes over a voice behind a wall: its own place from the first frame, no way from the old sound's",
          problems + inherited_voice_problems(recording))
