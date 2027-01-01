"""Check the sounds that routing.c places and positions_test.c plays on the test clock.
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
WALK_LEVEL = 24000  # play_walk in positions_test.c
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


# What the console plays, relative to the same noise without a place (docs/mixing.md says where it comes from).
# Each row gives the ten bands in dB, alone and with an equal direct copy.
EDGES = (40, 125, 250, 500, 1000, 2000, 4000, 8000, 12000, 16000, 20000)
FAR_DELAY = (0, 5, 12, 18, 22, 28, 30, 28, 22, 17, 13, 6, 0)  # frames at 48 kHz
MEASURED = {
    (  0, "both"):  (( -7.5,  -7.6,  -7.8,  -8.4,  -8.7,  -9.3, -11.9, -11.9,  -9.9, -17.0),
                     (  3.1,   3.0,   2.9,   2.7,   2.6,   2.1,   0.9,   0.1,  -2.1,  -0.9)),
    ( 15, "near"):  (( -6.8,  -6.8,  -7.0,  -7.2,  -7.3,  -7.3,  -9.6, -10.1,  -6.7, -12.1),
                     (  3.3,   3.3,   3.2,   3.1,   3.1,   3.1,   2.3,   2.2,   2.8,   1.1)),
    ( 15, "far"):   (( -8.0,  -8.1,  -8.5,  -9.6, -10.3, -12.0, -15.1, -15.2, -15.4, -23.9),
                     (  2.9,   2.8,   2.6,   1.9,   0.5,  -1.9,   0.5,  -0.3,   0.5,  -0.2)),
    ( 30, "near"):  (( -6.2,  -6.2,  -6.1,  -5.9,  -6.0,  -6.0,  -7.7,  -9.3,  -9.6, -11.6),
                     (  3.4,   3.5,   3.5,   3.6,   3.5,   3.3,   2.2,   0.8,  -0.3,  -1.8)),
    ( 30, "far"):   (( -8.2,  -8.3,  -9.0, -11.3, -12.3, -14.5, -19.6, -20.1, -20.5, -28.9),
                     (  2.8,   2.6,   1.9,   0.1,  -1.8,   0.7,  -0.0,   0.1,  -0.0,  -0.0)),
    ( 45, "near"):  (( -5.7,  -5.7,  -5.6,  -5.2,  -5.1,  -5.6,  -7.0,  -7.8, -11.8, -10.2),
                     (  3.6,   3.6,   3.7,   3.8,   3.7,   3.4,   2.1,   0.1,  -0.5,  -1.7)),
    ( 45, "far"):   (( -8.2,  -8.4,  -9.1, -11.7, -15.7, -16.7, -22.8, -24.5, -26.2, -34.4),
                     (  2.8,   2.4,   1.1,  -1.6,  -0.5,   0.1,   0.2,  -0.1,   0.1,  -0.0)),
    ( 60, "near"):  (( -5.5,  -5.4,  -5.3,  -4.8,  -4.9,  -6.1,  -6.7,  -6.8, -12.5, -11.5),
                     (  3.7,   3.7,   3.8,   3.9,   3.8,   3.4,   3.1,   2.5,   1.1,   0.7)),
    ( 60, "far"):   (( -8.5,  -8.7,  -9.1, -10.7, -16.7, -18.9, -25.8, -28.8, -30.5, -39.1),
                     (  2.6,   2.2,   0.6,  -2.2,   0.5,   0.1,  -0.0,  -0.0,   0.0,   0.0)),
    ( 75, "near"):  (( -5.4,  -5.3,  -5.1,  -4.6,  -5.1,  -7.6,  -6.0,  -5.1, -10.8,  -7.1),
                     (  3.7,   3.8,   3.8,   4.0,   3.7,   2.8,   3.0,   1.6,  -1.0,  -2.4)),
    ( 75, "far"):   (( -9.0,  -9.0,  -9.1,  -9.7, -12.4, -23.6, -27.7, -31.1, -35.3, -42.2),
                     (  2.5,   2.0,   0.1,  -2.2,   0.9,  -0.0,  -0.0,   0.0,  -0.0,  -0.0)),
    ( 90, "near"):  (( -5.2,  -5.1,  -4.9,  -4.4,  -4.9,  -9.1,  -5.4,  -4.4,  -7.6,  -6.9),
                     (  3.8,   3.8,   3.9,   4.1,   3.8,   2.6,   3.7,   4.0,   2.4,   2.9)),
    ( 90, "far"):   (( -9.1,  -9.1,  -9.2,  -9.4, -10.7, -17.1, -26.2, -28.1, -30.5, -38.4),
                     (  2.5,   1.9,   0.0,  -2.1,   0.9,  -0.0,   0.1,  -0.0,   0.0,   0.0)),
    (105, "near"):  (( -5.5,  -5.4,  -5.1,  -4.5,  -5.2, -10.7,  -5.8,  -4.7,  -7.5,  -9.4),
                     (  3.7,   3.7,   3.8,   4.0,   3.5,   1.8,   3.2,   1.6,  -2.4,  -2.4)),
    (105, "far"):   (( -9.0,  -9.0,  -9.2,  -9.8, -12.7, -23.7, -25.7, -28.7, -35.1, -39.4),
                     (  2.5,   2.0,   0.1,  -2.1,   0.8,  -0.0,  -0.0,   0.0,  -0.0,  -0.0)),
    (120, "near"):  (( -5.9,  -5.9,  -5.6,  -4.9,  -5.4, -11.3,  -6.9,  -6.8, -12.6, -14.3),
                     (  3.5,   3.6,   3.7,   3.9,   3.5,   1.7,   3.0,   2.9,   1.0,   1.3)),
    (120, "far"):   (( -8.8,  -8.9,  -9.4, -11.1, -17.6, -19.8, -26.7, -27.6, -36.7, -38.9),
                     (  2.6,   2.1,   0.5,  -2.1,   0.5,   0.1,  -0.0,   0.0,  -0.0,   0.0)),
    (135, "near"):  (( -6.7,  -6.6,  -6.2,  -5.5,  -6.1, -11.1,  -9.6, -10.4, -18.7, -20.7),
                     (  3.3,   3.3,   3.5,   3.7,   3.2,   1.5,   2.2,   1.5,   0.1,   0.6)),
    (135, "far"):   (( -8.8,  -8.9,  -9.6, -12.1, -15.5, -17.3, -22.5, -26.7, -34.6, -38.3),
                     (  2.6,   2.3,   1.1,  -1.5,  -0.5,   0.1,   0.1,  -0.0,   0.0,  -0.0)),
    (150, "near"):  (( -7.2,  -7.1,  -6.7,  -6.1,  -6.8, -10.7, -14.0, -15.7, -24.0, -29.1),
                     (  3.2,   3.2,   3.3,   3.4,   2.7,   0.8,   0.5,  -0.8,  -0.4,  -0.3)),
    (150, "far"):   (( -9.0,  -9.1,  -9.7, -11.4, -12.2, -15.4, -20.1, -24.6, -32.9, -38.5),
                     (  2.6,   2.4,   1.7,  -0.1,  -1.8,   0.8,  -0.1,  -0.1,   0.0,  -0.0)),
    (165, "near"):  (( -7.8,  -7.7,  -7.6,  -7.3,  -7.8, -11.3, -17.0, -21.8, -32.0, -33.3),
                     (  3.0,   3.0,   3.0,   3.1,   2.6,   1.2,   0.3,  -0.1,  -0.1,   0.1)),
    (165, "far"):   (( -9.1,  -9.1,  -9.3,  -9.7, -10.5, -13.8, -17.7, -23.3, -33.9, -41.0),
                     (  2.6,   2.6,   2.3,   1.6,  -0.5,  -1.4,   0.5,  -0.1,  -0.0,   0.0)),
    (180, "both"):  (( -8.3,  -8.3,  -8.3,  -8.4,  -8.9, -12.2, -16.5, -23.0, -33.8, -40.7),
                     (  2.8,   2.8,   2.8,   2.7,   2.1,   0.6,  -0.7,  -0.6,  -0.1,  -0.1)),
}

# Independent of the band check, the scalar player adds the taps in each
# group directly. Each row holds the delay, near weights and far weights.
GROUPS = ((0, 1), (1, 2), (2, 3), (3, 5), (5, 6), (6, 7), (7, 9), (9, 14), (14, 20), (20, 31))
WEIGHTS = (
    ( 0, ( 0.001754,  0.221436,  0.102518, -0.000147,  0.094344, -0.043513,  0.010517, -0.001576,  0.001916,  0.001881),
         ( 0.001754,  0.221436,  0.102518, -0.000147,  0.094344, -0.043513,  0.010517, -0.001576,  0.001916,  0.001881)),
    ( 5, ( 0.207175,  0.229478, -0.087439,  0.072087, -0.013629, -0.067578,  0.019951, -0.004507,  0.003009,  0.000984),
         ( 0.037635,  0.045208,  0.156510,  0.019788,  0.011719,  0.069880, -0.022138,  0.010599, -0.001437,  0.003440)),
    (12, ( 0.037820,  0.346711,  0.078342,  0.020845,  0.008148, -0.007568,  0.011221, -0.009658,  0.004297, -0.001528),
         ( 0.037751,  0.084659,  0.049886,  0.017669,  0.051445,  0.002798,  0.015302,  0.003794,  0.001150,  0.006658)),
    (18, ( 0.028547,  0.341264,  0.126140,  0.022807, -0.043291,  0.058499,  0.016441, -0.015932,  0.003656, -0.001411),
         ( 0.026109,  0.053141,  0.045011,  0.020659,  0.035752,  0.010777,  0.011165,  0.007049,  0.007203,  0.006967)),
    (22, ( 0.237148,  0.262738,  0.036360,  0.000889, -0.021422,  0.083653, -0.041229,  0.017417, -0.011831, -0.000235),
         ( 0.011880,  0.033260,  0.022749,  0.027377,  0.038487,  0.013702,  0.008973,  0.011791,  0.016013,  0.002376)),
    (28, ( 0.025644,  0.402322,  0.103438, -0.017935, -0.063874,  0.129341, -0.012747,  0.017835, -0.011666, -0.001606),
         ( 0.011870,  0.018630,  0.031853,  0.024815,  0.020282,  0.029297,  0.022369,  0.023596,  0.007718, -0.001397)),
    (30, ( 0.357039,  0.219353, -0.143743, -0.005971,  0.047115,  0.129029,  0.007370,  0.000000, -0.007264, -0.001667),
         ( 0.003731,  0.015769,  0.039033,  0.032220,  0.031806,  0.044267,  0.029054,  0.022149, -0.002756, -0.000090)),
    (28, ( 0.001879,  0.426284,  0.062066, -0.065178,  0.037463,  0.070516,  0.056540,  0.009183, -0.010940, -0.002831),
         ( 0.015386,  0.015511,  0.038239,  0.026541,  0.010656,  0.024908,  0.024435,  0.023506,  0.006335, -0.000650)),
    (22, ( 0.226135,  0.202323, -0.022836, -0.041279,  0.097827,  0.073993,  0.051518, -0.003602, -0.008970, -0.002079),
         ( 0.011877,  0.018353,  0.037258,  0.022274,  0.010304,  0.028171,  0.021661,  0.007421,  0.016004,  0.003368)),
    (17, ( 0.144631,  0.151134,  0.064509, -0.021397,  0.059902,  0.078191,  0.054414, -0.008251, -0.002967, -0.004071),
         ( 0.013419,  0.012127,  0.047096,  0.042478,  0.012029,  0.017155,  0.017273,  0.008510,  0.004082,  0.006989)),
    (13, ( 0.047278,  0.089666,  0.114096,  0.038289,  0.007679,  0.047473,  0.067657, -0.007345,  0.000911, -0.004608),
         ( 0.031923,  0.034558,  0.065510,  0.041393, -0.000574,  0.025065,  0.020170,  0.006073, -0.002283,  0.005458)),
    ( 6, ( 0.043066,  0.059742,  0.109092,  0.053602,  0.025140,  0.042327,  0.018597,  0.004491, -0.003985, -0.001256),
         ( 0.008719,  0.018016,  0.058497,  0.069989,  0.026565,  0.021460,  0.017609,  0.008525, -0.002345,  0.001346)),
    ( 0, ( 0.006391,  0.019269,  0.071722,  0.078979,  0.034007,  0.034901,  0.019116,  0.008622, -0.003517,  0.000000),
         ( 0.006391,  0.019269,  0.071722,  0.078979,  0.034007,  0.034901,  0.019116,  0.008622, -0.003517,  0.000000)),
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
    """Compare the sound and TAIL frames after it. Pass zero for a stop or flush."""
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
        if len(recording) != 73 * 64:
            problems.append(f"{len(recording)} frames for 73 clicks of 64 frames")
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
            if step % 5 == 0:
                delay = 0 if side else FAR_DELAY[step // 5]
                if any(click[:delay]) or not click[delay]:
                    problems.append(f"{3 * step} degrees, ear {side}, expected onset at frame {delay}")
            # Even if every input sample has the sign of its tap, a single
            # voice at this angle must stay below the input's peak.
            if sum(map(abs, click)) >= impulse:
                problems.append(f"{3 * step} degrees, ear {side}, the filter can raise the peak")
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
    """Compare the mixer's output with what the console plays, without using WEIGHTS."""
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
                    # Allow a dip as neighboring filters blend. With a direct
                    # copy the tone at which the two cancel moves with the
                    # delay, so compare individual bands only at measured angles.
                    total += heard
                    expected += reference * 10 ** ((a + (b - a) * part / 15) / 10)
                    level = 10 * math.log10(heard / reference) if heard and reference else -math.inf
                    error = max(min(a, b) - level, level - max(a, b))
                    limit = .3 if EDGES[band + 1] <= 500 else 3
                    if error >= limit and not (part and mode == "both"):
                        problems.append(f"{3 * step} degrees, {ear} ear, {EDGES[band]}–{EDGES[band + 1]} Hz, "
                                        f"{level:.2f} dB, expected {a:.2f} to {b:.2f} dB")
                    if not part:
                        row_errors.append(error)
                if row_errors:
                    mean = sum(row_errors) / len(row_errors)
                    if mean >= 1:
                        problems.append(f"{3 * step} degrees, {ear} ear, mean absolute error {mean:.2f} dB")
                    errors.extend(row_errors)
        mean = sum(errors) / len(errors)
        difference = 10 * math.log10(total / expected) if total and expected else -math.inf
        if abs(difference) > .2:
            problems.append(f"combined power differs by {difference:.2f} dB")
        path = "placed and direct" if mode == "both" else "placed"
        check(f"{width} speakers, {path}, ten bands through 20 kHz, mean absolute error {mean:.2f} dB, "
              f"largest {max(errors):.2f} dB, combined {difference:+.2f} dB", problems)


def pass_checks(bench, check):
    """A constant input exposes a click as a step in level."""
    ahead = list(Ear().play([8000] * BLOCK, ear_settings(0, 0)))[-1]
    for width in (2, 6):
        recording, problems = capture_places(bench, width, True, "ahead", "pass")
        for side in range(width):
            levels = recording.channel(side)
            # Ahead the filter lowers a steady level by about 7.5 dB.
            # Both handoffs must follow the glide all the way to its end.
            if side < 2:
                for fade, start, end in ((levels[BLOCK - 1:2 * BLOCK], 8000 + .001 * ahead, ahead),
                                         (levels[-BLOCK - 1:], ahead, 8000)):
                    if any(abs(x - (start + (end - start) * i / BLOCK)) > 1 for i, x in enumerate(fade)):
                        problems.append(f"channel {side} stepped during a handoff")
            # The largest ear gain is below one. Even a full swing
            # through that range takes at least a block.
            jump = max(abs(x - y) for x, y in zip(levels, levels[1:]))
            if jump > 8000 / BLOCK + 1:
                problems.append(f"channel {side} jumped by {jump} in one frame")
        check(f"{width} speakers, a steady sound gains a place, crosses ahead, turns back and loses its place", problems)


def search_turns(bench, check):
    """One steady voice must stay clear of full scale. The nearer ear
    hears it first and louder. Even if the player turns back mid-turn,
    each ear must glide smoothly from the level it reached.

    L and R can interrupt a glide. F and B let it finish. After the
    shortest step (64 frames) both histories hold only the steady input.
    Only the current setting, target and time left can affect the next step.
    """
    moves = {"L": (-30, BLOCK // 4), "R": (30, BLOCK // 4), "F": (0, BLOCK), "B": (60, BLOCK)}
    seen, queue = set(), [""]
    for path in queue:
        if len(path) == 4:
            break
        for move in moves:
            steps = path + move
            recording, problems = capture_places(bench, 2, True, "ahead", "walk:" + steps)
            if any(x in (-32768, 32767) for x in recording.samples):
                problems.append(f"walk:{steps} reached full scale with one voice")
            length = sum(moves[step][1] for step in steps)
            if len(recording) != length:
                problems.append(f"walk:{steps} played {len(recording)} frames, expected {length}")
            elif len(steps) == 1 and move in "LR":
                near, far = (recording.channel(i) for i in ((0, 1) if move == "L" else (1, 0)))
                if not near[0] or any(far[:30]) or not far[30] or not near[-1] > far[-1] > 0:
                    problems.append(f"walk:{steps} wrong onset or balance at the side")
            ears = Ear(), Ear()
            wanted = []
            for step in steps:
                angle, length = moves[step]
                samples = heard(ears, [WALK_LEVEL] * length, angle, True)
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
    steady = list(Ear().play([WALK_LEVEL] * BLOCK, ear_settings(0, 0)))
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
            # Check the gap after the ear filters die away, then the reflections and their tail.
            sent = [(left * x + right * x) / 2 for x in sound] + [0] * (ROOM_GAP_FRAMES - ROOM_DELAY_FRAMES)
            echo = [0] * (ROOM_DELAY_FRAMES - SOUND_FRAMES - EAR_TAIL_FRAMES) + reflections(sent)
            problems += first_wrong(recording, start + SOUND_FRAMES + EAR_TAIL_FRAMES, (on_front(round(x), channels) for x in echo),
                                    f"position {at}, its reflection")
        check(f"{label} ({len(POSITIONS)} positions, {SOUND_FRAMES} frames of the sound and of its reflection each)", problems)


# In light mode a gain moves linearly from its current value to its target.
# A glide normally lasts as long as the interval between moves. Use the last commit interval instead
# if the gap exceeds half a second or GLIDE_STILL times that interval (when nonzero).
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
# During the first 20 calls "restarting" replays from the start every four calls and "stopping" resumes.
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
    """For each interval give its length, corner gains, angle and whether to reset the voice."""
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
    problems = [] if all(right > left > 0 for left, right in before) else ["the first sound does not die away at the right"]
    wrong = next((i for i, (left, right) in enumerate(frames) if left <= 0 or (right != 0 if i < 30 else right <= 0)), None)
    return problems + ([] if wrong is None else [f"frame {wrong} of the second sound is {frames[wrong]}"])


def inherited_voice_part(bench, check):
    """A sound in the voice of another one that has ended"""
    bench.program("positions_test")
    recording, problems = capture_places(bench, 2, True, "ahead", "inherited")
    check("a sound that takes over a voice behind a wall: its own place from the first frame, no way from the old sound's",
          problems + inherited_voice_problems(recording))
