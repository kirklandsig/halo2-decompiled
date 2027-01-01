"""Check the sound the device produces for the numbers the game gives it.
Start with full_scale_part for the loudest mix, echo_part for the level and evenness of the rooms' echoes,
and numbers_part for individual pitches, levels, filters and times. All use the test clock and record wave files.
"""
import cmath
import math
import operator
from typing import NamedTuple

from test_runs import FRAMES_PER_MS, FRAMES_PER_SECOND
from test_speakers import first_nonzero

# loud_test.c: 24 looped voices of one 1 kHz sine, of which 12 are just under full scale together. Check both front
# speakers against the voices' sum, with the right 6 dB under the left before clipping to 16 bits.
LOUD_LEVEL, LOUD_FIRST, LOUD_VOICES = 2700, 12, 24
LOUD_PARTS = (24000, 24000, 48000)      # frames with the first voices, with all, and with the first again


def full_scale_part(bench, check):
    bench.program("loud_test")
    sine = [round(LOUD_LEVEL * math.sin(2 * math.pi * i / FRAMES_PER_MS)) for i in range(FRAMES_PER_MS)]
    voices = [count for count, frames in zip((LOUD_FIRST, LOUD_VOICES, LOUD_FIRST), LOUD_PARTS) for _ in range(frames)]
    for channels, name in ((2, "the stereo pair"), (6, "six speakers")):
        recording = bench.record("loud_test", [], channels)
        problems, flat = [], []
        for c, side, share in ((0, "left", 1), (1, "right", 10 ** (-600 / 2000))):
            speaker = recording.channel(c)
            wanted = [min(32767, max(-32768, round(sine[i % FRAMES_PER_MS] * count * share))) for i, count in enumerate(voices)]
            wrong = sum(a != b for a, b in zip(speaker, wanted))
            if wrong or len(speaker) != len(wanted):
                problems.append(f"{wrong} of {len(speaker)} frames of the {side} speaker are not the sum")
            flat.append(sum(value in (32767, -32768) for value in speaker))
        check(f"{name}: {LOUD_FIRST} voices just under full scale, {LOUD_VOICES} at twice that and {LOUD_FIRST} again, every "
              f"sample the voices' sum, cut flat where 16 bits do not hold it ({flat[0]:,} frames on the left, {flat[1]:,} on "
              f"the right)", problems)


# echo_test.c sends noise to the room and, on six speakers, the original sound to the center for comparison.
# The room passes the lower half of the noise spectrum. Both speaker pairs must return
# that half of the power at the set level for every decay time.
# Their echoes differ, so mixing them to stereo adds about 1.8 dB over the front pair alone.
# A click must produce many small returns. A strong delayed copy would sound like a second click.
ECHO_DECAYS_MS = (300, 1000, 1500, 3000, 6000)
ECHO_LEVEL_DB = 0.4             # the most each speaker pair's mean power may be off its level
ECHO_FOLDED_DB = (1.4, 2.2)
ECHO_RUMBLE_DB = 4.0            # maximum gain below 35 Hz with the decay time set to 3 s
ECHO_COPY_PART = 0.05           # maximum fraction of one speaker's echo energy in a single frame
ECHO_STANDS_OUT_DB = 6.0        # maximum rise of the loudest millisecond over its neighbors' mean energy
ECHO_LIKENESS = .2              # maximum absolute correlation between two speakers' late echoes
NEIGHBOR_MS = 10                # compare the peak with up to this much sound on each side
ECHO_FIRST_MS = 20              # interval measured from the start of the late field
ECHO_RETURNS = 150              # minimum frames per speaker above a tenth of that interval's peak
FRONT, CENTER, REAR = (0, 1), (2,), (4, 5)


def level_db(power, beside):
    return 10 * math.log10(power / beside)


def echo_power(recording, speakers):
    """Return the mean power across SPEAKERS after skipping the first two seconds."""
    start = 2 * FRAMES_PER_SECOND
    energy = sum(sum(v * v for v in recording.channel(c)[start:]) for c in speakers)
    return energy / len(speakers) / (len(recording) - start)


def echo_part(bench, check):
    bench.program("echo_test")

    def echo(channels, kind, decay_ms):
        return bench.record("echo_test", [kind, decay_ms], channels)

    for decay_ms in ECHO_DECAYS_MS:
        six, two = echo(6, "noise", decay_ms), echo(2, "noise", decay_ms)
        given, front, rear = (echo_power(six, speakers) for speakers in (CENTER, FRONT, REAR))
        in_front, behind = level_db(front, given / 2), level_db(rear, given / 2)
        folded = level_db(echo_power(two, FRONT), front)
        problems = [f"it is {level:+.2f} dB off its level" for level in (in_front, behind) if abs(level) > ECHO_LEVEL_DB]
        if not ECHO_FOLDED_DB[0] <= folded <= ECHO_FOLDED_DB[1]:
            problems.append(f"not {ECHO_FOLDED_DB[0]} to {ECHO_FOLDED_DB[1]} dB")
        check(f"a decay of {decay_ms / 1000:g} s: noise comes back at {in_front:+.2f} dB of the level set in front and "
              f"{behind:+.2f} behind, both on two speakers {folded:+.2f} dB over the front alone", problems)
    six = echo(6, "rumble", 3000)
    level = level_db(echo_power(six, FRONT), echo_power(six, CENTER))
    check(f"a decay of 3 s: a rumble under 35 Hz comes back at {level:+.2f} dB",
          [f"over {ECHO_RUMBLE_DB} dB"] if level > ECHO_RUMBLE_DB else [])
    for place, kind, name in ((1, "early", "early reflections"), (2, "late", "late field")):
        recording = echo(6, kind, 1500)
        delay = int(next(line for line in recording.lines if line.startswith("ECHO ")).split()[1 + place])
        speakers = [recording.channel(c) for c in FRONT + REAR]
        starts = [first_nonzero(heard) for heard in speakers]
        worst = max(max(v * v for v in heard) / max(1, sum(v * v for v in heard)) for heard in speakers)
        # Each speaker's first return must fall between the programmed delay and 5 ms later.
        problems = [f"the speakers begin at frames {starts}, not at {delay}"] if min(starts) < delay or \
            max(starts) > delay + 5 * FRAMES_PER_MS else []
        check(f"a click's {name} hold no copy of it: the biggest single return has {100 * worst:.1f}% of a speaker's echo",
              problems + ([f"over {100 * ECHO_COPY_PART:g}%"] if worst > ECHO_COPY_PART else []))
        if kind == "late":
            check(*late_field_density(speakers, delay))
    echo_changes(bench, check)


def echo_changes(bench, check):
    """Listen to each return separately. The center speaker carries the original 120 Hz tone."""
    decay_ms = 300
    change, restore, repeat = (ms * FRAMES_PER_MS for ms in (100, 130, 800))

    def play(kind):
        return bench.record("echo_test", [kind, decay_ms], 6)

    plain = play("plain")
    without = play("no-diffusion")
    if len(plain) != 2 * repeat or len(without) != 2 * repeat:
        raise RuntimeError("incomplete reference recording for the two tones")
    peak = max(map(abs, plain.channel(CENTER[0])))
    for kind, change_name in (("room", "a smaller room"), ("diffusion", "diffusion off and on"),
                              ("off", "echo off and on")):
        wave = play(kind)
        problems = []
        if len(wave) != 2 * repeat:
            check(change_name, [f"expected {2 * repeat} frames, got {len(wave)}"])
            continue
        if wave.samples != play(kind).samples:
            problems.append("different samples on replay")
        for speaker in FRONT + REAR:
            heard = wave.channel(speaker)
            original = plain.channel(speaker)
            if heard[:change] != original[:change] or not any(heard[change - FRAMES_PER_MS:change]):
                problems.append(f"speaker {speaker}: no matching echo at the change")
            tail = heard[change:repeat]
            # Include the first step into the change and any later jump in the tail.
            jump = max(abs(a - b) for a, b in zip(heard[change - 1:repeat - 1], tail))
            if jump > peak:
                problems.append(f"speaker {speaker}: jump of {jump} exceeds the tone's peak of {peak}")
            # A decay time is a drop of 60 dB. After two, even full scale rounds to zero.
            decay = 100 if kind == "room" else decay_ms
            if any(tail[2 * decay * FRAMES_PER_MS:]):
                problems.append(f"speaker {speaker}: still sounding after two decay times")
            if kind == "off":
                if any(tail):
                    problems.append(f"speaker {speaker}: the old echo survived switch-off")
            elif not any(heard[restore:restore + FRAMES_PER_MS]) or tail == original[change:repeat]:
                problems.append(f"speaker {speaker}: the echo stopped or never changed")
            # With no new input, turning diffusion back on must sound like leaving it off.
            if kind == "diffusion" and tail != without.channel(speaker)[change:repeat]:
                problems.append(f"speaker {speaker}: restoring diffusion replayed old sound")
            # The new delay is 7 + 12 ms. Allow the same 5 ms for the first return as for clicks.
            # In the original room only a rounding step may remain from the first burst.
            again = heard[repeat:]
            if kind == "room":
                if not 19 * FRAMES_PER_MS <= first_nonzero(again) <= 24 * FRAMES_PER_MS:
                    problems.append(f"speaker {speaker}: missing the new room's 19 ms delay")
            elif any(abs(a - b) > 1 for a, b in zip(again, original[repeat:])):
                problems.append(f"speaker {speaker}: the next tone did not recover")
        check(f"{change_name} during a fading tone, every sample repeated on replay", problems)


def count_returns(heard, delay):
    """Count returns above a tenth of this speaker's peak in the first ECHO_FIRST_MS milliseconds."""
    first = [abs(v) for v in heard[delay:delay + ECHO_FIRST_MS * FRAMES_PER_MS]]
    threshold = max(first, default=0) / 10
    return sum(v > threshold for v in first)


def late_field_density(speakers, delay):
    """Check that a click's late field is dense from the start and differs between speakers.
    Look for an isolated peak, too few early returns or too much correlation between speakers.
    Return the check's label and a list of problems."""
    loud = [sum(v * v for heard in speakers for v in heard[i:i + FRAMES_PER_MS])
            for i in range(delay, len(speakers[0]) - FRAMES_PER_MS, FRAMES_PER_MS)]
    most = max(range(len(loud)), key=loud.__getitem__)
    around = loud[max(0, most - NEIGHBOR_MS):most] + loud[most + 1:most + 1 + NEIGHBOR_MS]
    over = level_db(loud[most], sum(around) / len(around))
    returns = min(count_returns(heard, delay) for heard in speakers)
    likeness = max(abs(sum(map(operator.mul, a, b))) / math.sqrt(sum(v * v for v in a) * sum(v * v for v in b))
                   for i, a in enumerate(speakers) for b in speakers[:i])
    return (f"a click's late field is dense from its start: its loudest millisecond is {over:+.1f} dB over those around it, "
            f"{returns} frames of its first {ECHO_FIRST_MS} ms have a return, and no two speakers have the same echo (likeness "
            f"{likeness:.2f} at most)",
            [text for text, bad in ((f"over {ECHO_STANDS_OUT_DB} dB", over > ECHO_STANDS_OUT_DB),
                                    (f"under {ECHO_RETURNS} returns", returns < ECHO_RETURNS),
                                    ("too alike", likeness > ECHO_LIKENESS)) if bad])


# numbers_test.c plays one number at a time over a known sound. The values are ones that a campaign level and split screen
# games asked for, their ends and some between. A pitch is 4,096 steps an octave from 48,000 frames a second, whatever the
# sound's own rate; a level is in hundredths of a decibel, silent from -6,400 on; a level for highs holds at 5,000 Hz.
# CORNERS are the low-pass filter's cutoff words: signed 16-bit numbers, 4,096 steps an octave, with 0 for the highest cutoff.
NUMBER_MS = 400
OSCILLATOR_TURN_UNITS = 65536
OSCILLATOR_STEP_FRAMES = 32
PITCH_DEPTH_PER_OCTAVE = 128
WITHIN_DB, WITHIN_PITCH, WITHIN_MS, WITHIN_DECAY = .1, .0005, .1, .08
PITCHES = ((22050, -4597), (32000, -2396)) + tuple(
    (44100, pitch) for pitch in (-5176, -3910, -2207, -1180, -501, 0, 523, 1225, 2011))
LEVELS = (-14, -300, -600, -900, -1400, -2200, -3815, -5527, -6180, -6400)
CORNERS = (0, 0xffb4, 0xfec6, 0xf589, 0xe898, 0xd540)
HIGHS = (-18, -73, -141, -616, -889, -1200, -2634)
# At 100 Hz we compare with the gain at zero frequency. Deeper cuts at 5 kHz lower the filter's
# cutoff enough to affect even 100 Hz (sound_bands_set in environment.c).
MIN_HIGHS_FOR_100_HZ = -889
# numbers_test.c room arguments in order. Levels are in hundredths of a dB and delays in ms.
# Room level, highs, decay (ms), high-frequency decay ratio (thousandths), early level and delay,
# late level and delay, diffusion, density, reference frequency (Hz).
ROOM = (-1200, 0, 1490, 590, -10000, 7, 441, 11, 100, 100, 5000)
# numbers_test.c radio arguments: level (thousandths), then for each equalizer its frequency, gain (dB) and quality
# (thousandths). The first two are what the levels' radio lines ask for, the third is the effect's own default.
RADIOS = ((250, 120, -30, 500, 80, -30, 500), (200, 120, -30, 500, 80, -30, 500), (358, 4500, 0, 1000, 4500, 0, 1000))
IN_PARTS = ("Hz", "s")          # units whose error counts as a part of the value


def tone_level(heard, hz, first=9600, count=9600):
    """The size and the phase of a tone of HZ in COUNT frames of HEARD from FIRST on, as a complex number"""
    turn = 2 * math.pi * hz / 48000
    total = sum(v * (1 - math.cos(2 * math.pi * i / count)) * complex(math.cos(turn * i), -math.sin(turn * i))
                for i, v in enumerate(heard[first:first + count]))
    return 2 * total / count


def tone_pitch(heard, near, first, frames=4800):
    """Estimate the frequency near NEAR from the phase change between two intervals of FRAMES samples."""
    intervals_per_second = 48000 / frames
    a, b = (tone_level(heard, near, start, frames) for start in (first, first + frames))
    expected = 2 * math.pi * near / intervals_per_second
    turned = (cmath.phase(b / a) - expected + math.pi) % (2 * math.pi) - math.pi
    return near + turned / (2 * math.pi) * intervals_per_second


def decay_time(heard, hz, neighbors=0):
    """Estimate the time in seconds for energy near HZ to fall by 60 dB.
    Fit a line to 50 ms energy measurements in dB, starting at 100 ms and stopping at a 25 dB drop.
    """
    interval_ms = 50
    size = 160  # frames per measurement
    measurements_per_interval = interval_ms * FRAMES_PER_MS // size
    # Far above the reference, the louder low frequencies leak into a
    # single bin. Use a Hann window and sum neighboring bins in that case.
    window = [1 - math.cos(2 * math.pi * i / size) if neighbors else 1 for i in range(size)]
    turns = []
    for offset in range(-neighbors, neighbors + 1):
        frequency = hz + offset * FRAMES_PER_SECOND / size
        turns.append([w * cmath.exp(-2j * math.pi * frequency * i / FRAMES_PER_SECOND) for i, w in enumerate(window)])
    starts = range(100 * FRAMES_PER_MS, len(heard) - size + 1, size)
    parts = [sum(abs(sum(map(operator.mul, heard[i:i + size], turn))) ** 2 for turn in turns) for i in starts]
    intervals = range(0, len(parts) - measurements_per_interval + 1, measurements_per_interval)
    steps = [sum(parts[i:i + measurements_per_interval]) for i in intervals]
    levels = []
    for step in steps:
        if not step or step < steps[0] / 316:  # 25 dB below the first measurement
            break
        levels.append(10 * math.log10(step))
    if len(levels) <= 2:
        return 0
    middle = (len(levels) - 1) / 2
    slope = sum((i - middle) * level for i, level in enumerate(levels)) / sum((i - middle) ** 2 for i in range(len(levels)))
    return -60 * (interval_ms / 1000) / slope


def low_pass_db(word, inverse, hz):
    """Return the low-pass gain at HZ in dB. WORD encodes the step in 4,096 steps per octave.
    INVERSE is the inverse resonance used as damping in filter.c.
    """
    step, z = 2 ** ((word - 65536 if word & 0x8000 else word) / 4096), complex(math.cos(2 * math.pi * hz / 48000),
                                                                             -math.sin(2 * math.pi * hz / 48000))
    return 20 * math.log10(abs(step * step / (1 - (2 - step * inverse - step * step) * z + (1 - step * inverse) * z * z)))


def radio_gain(hz, middle, db, quality):
    """The radio equalizer's response at HZ, with DB at the center and the measured bandwidth."""
    turn, height = 2 * math.pi * middle / 48000, 10 ** (db / 40)
    alpha, z = math.sin(turn) * math.sinh(1 / (2 * quality)), cmath.exp(-2j * math.pi * hz / 48000)
    around = 1 - 2 * math.cos(turn) * z + z * z
    return (around + alpha * height * (1 - z * z)) / (around + alpha / height * (1 - z * z))


TONE_AMPLITUDE = 8000           # of the tones that numbers_test.c makes (loud)
SMALL = 1 / 256                 # the bend's gain is 16 near zero, before the second equalizer and level (distortion.c)


def radio_tone(settings, size, hz, harmonic):
    """The size of a harmonic (1: the tone itself) of a tone of HZ that went through the radio's distortion"""
    level, before, after = settings[0] / 1000, settings[1:4], settings[4:]
    # At 1,200 Hz there are only 40 samples per cycle. Keep the first filter's phase
    # when sampling the bend, since even the fifth harmonic depends on it.
    gain = radio_gain(hz, before[0], before[1], before[2] / 1000)
    cycle = FRAMES_PER_SECOND // hz
    turns = [cmath.exp(2j * math.pi * i / cycle) for i in range(cycle)]
    wave = [size * (gain * turn).imag / 32768 for turn in turns]
    bent = [x / math.sqrt(abs(x) + SMALL) for x in wave]
    part = 2 * abs(sum(x * turn ** harmonic for x, turn in zip(bent, turns))) / cycle
    return 32768 * level * part * abs(radio_gain(hz * harmonic, after[0], after[1], after[2] / 1000))


def tone_db(level, beside):
    return 20 * math.log10(max(abs(level), 1e-9) / abs(beside))


class Numbers:
    """Runs of numbers_test.c, and the table of what each number stands for and what came out"""

    def __init__(self, bench, check):
        self.bench, self.check = bench, check

    def heard(self, what, rate, hz, *numbers, ms=NUMBER_MS):
        heard = self.bench.record("numbers_test", [what, rate, float(hz), ms, *numbers]).channel(0)
        # numbers_test.c advances in whole 10 ms steps.
        frames = (ms + 9) // 10 * 10 * FRAMES_PER_MS
        if len(heard) != frames:
            raise RuntimeError(f"{what}: {len(heard)} frames, expected {frames}")
        return heard

    def tone(self, what, hz, *numbers, ms=NUMBER_MS, **stretch):
        return tone_level(self.heard(what, 48000, hz, *numbers, ms=ms), hz, **stretch)

    def compare(self, name, unit, most, rows):
        """Report measurements whose error exceeds MOST and write all measurements to the bench log.
        Each row gives the input, the expected value and the measured value.
        For Hz and seconds, measure error as a fraction of the expected value. Use absolute error otherwise.
        """
        errors = [abs(got - wanted) / (abs(wanted) if unit in IN_PARTS else 1) for _, wanted, got in rows]
        told = f"{100 * max(errors):.2g}%" if unit in IN_PARTS else f"{max(errors):.2g} {unit}"
        self.check(f"{name} ({len(rows)} values, {rows[0][0]} to {rows[-1][0]}): within {told}",
                   [f"{given}: {got:.4g} {unit}, not {wanted:.4g}" for (given, wanted, got), error in zip(rows, errors)
                    if not error <= most])
        self.bench.log.write(f"NUMBERS {name}\n" + "".join(f"  {given}: wanted {wanted:.6g} {unit}, got {got:.6g}\n"
                                                          for given, wanted, got in rows))


def numbers_part(bench, check):
    bench.program("numbers_test")
    numbers = Numbers(bench, check)
    pitches(numbers)
    levels(numbers)
    filters(numbers)
    source_highs(numbers)
    room(numbers)
    radio(numbers)
    rows, late = [], []
    for release in (9, 18, 23):
        heard = numbers.heard("envelope", 48000, 1000, 0, release, 100, ms=600)
        # Hold the first chip frame, join each pair of targets, then cut to
        # silence at the deadline, including the last fraction of a step.
        targets = [math.exp(-t / (2 * release)) if t < 11 * release else (15 * release - t) / (1024 * release)
                   for t in range(15 * release)]
        for t, level in enumerate(targets):
            previous = targets[t - 1] if t else level
            at = 100 * FRAMES_PER_MS + t * OSCILLATOR_STEP_FRAMES
            for k in range(OSCILLATOR_STEP_FRAMES):
                i = at + k
                gain = previous + (level - previous) * k / OSCILLATOR_STEP_FRAMES
                tone = round(TONE_AMPLITUDE * math.sin(math.pi * i / 24))
                rows.append((f"R={release} sample {i}", round(tone * gain), heard[i]))
        end = 100 * FRAMES_PER_MS + len(targets) * OSCILLATOR_STEP_FRAMES
        if any(heard[end:]):
            late.append(f"R={release}: nonzero after frame {end}")
    numbers.compare("an envelope's release, from the flush at 100 ms to silence", "sample units", 1, rows)
    numbers.check("an envelope's release stays silent after the deadline", late)


def pitches(numbers):
    rows = []
    for rate, pitch in PITCHES:
        wanted = 1000 / rate * 48000 * 2 ** (pitch / 4096)
        rows.append((pitch, wanted, tone_pitch(numbers.heard("pitch", rate, 1000, pitch), wanted, 4800)))
    numbers.compare("a stream's pitch", "Hz", WITHIN_PITCH, rows)
    rows = []
    for delta, depth in ((8, 25), (4, 25)):
        # A triangle peaks for just one step. Measure only the steps nearest the turn.
        quarter = OSCILLATOR_TURN_UNITS // delta // 4 * OSCILLATOR_STEP_FRAMES
        wanted = 1000 * 2 ** (depth / PITCH_DEPTH_PER_OCTAVE)
        heard = numbers.heard("vibrato", 48000, 1000, 0, delta, depth, ms=quarter // FRAMES_PER_MS + 300)
        rows.append((f"{depth} at {delta}", wanted, tone_pitch(heard, wanted, quarter - 144, 160)))
    numbers.compare("an oscillator's highest pitch, a quarter of its turn in", "Hz", WITHIN_PITCH, rows)


def levels(numbers):
    whole = numbers.tone("volume", 1000, 0)
    numbers.compare("full level", "dB", WITHIN_DB, [(0, 0, tone_db(whole, TONE_AMPLITUDE))])
    for what, name, more, lost in (("volume", "a stream's volume", (), 0), ("bus", "a buffer's volume", (), 0),
                                   ("send", "a send to one side", (6,), 0),
                                   ("send", "a send to the center, on two speakers", (2,), 10 * math.log10(.5))):
        numbers.compare(name, "dB", WITHIN_DB, [
            (level, level / 100 + lost, tone_db(numbers.tone(what, 1000, *more, level), whole)) for level in LEVELS[:-1]])
        if any(numbers.heard(what, 48000, 1000, *more, LEVELS[-1])):
            numbers.check(name, [f"{LEVELS[-1]} is heard"])


def filters(numbers):
    """Check a stream's low-pass at four frequencies, and that two filters which change nothing leave every sample as it is.
    For "filter" and "bus_filter", pass the mode (1 low-pass, 3 parametric), then the quality code and two words.
    The low-pass ignores the quality code. Its words give the cutoff and inverse resonance (0x8000 means 1).
    For the parametric filter, code 0 gives a quality factor of 1. Its words give the band center and gain (0 means no change).
    """
    rows = []
    for hz in (500, 4000, 12000, 18000):
        whole = numbers.tone("volume", hz, 0)
        rows += [(f"{word:#x} at {hz} Hz", low_pass_db(word, 1, hz), tone_db(numbers.tone("filter", hz, 1, 0, word, 0x8000), whole))
                 for word in CORNERS]
    numbers.compare("a stream's low-pass", "dB", WITHIN_DB, rows)
    for name, hz, filtered, plain in (
            ("a buffer's low-pass at its end leaves every sample as it is", 0, ("bus_filter", 1, 0, 0, 0x8000), ("bus", 0)),
            ("a stream's parametric filter at 0 dB leaves every sample as it is", 1000, ("filter", 3, 0, 0xe742, 0),
             ("volume", 0))):
        a, b = (numbers.heard(what, 48000, hz, *more) for what, *more in (filtered, plain))
        numbers.check(name, [] if a == b else ["it does not"])


class SourceLevels(NamedTuple):
    """Source arguments in numbers_test.c order. Levels are in hundredths of a decibel."""
    direct: int = 0
    direct_highs: int = 0
    room: int = 0
    room_highs: int = 0
    obstruction: int = 0
    occlusion: int = 0
    occlusion_low_ratio_thousandths: int = 250


def source_highs(numbers):
    """Check how obstruction and occlusion dull a 3D source behind a wall.
    Both reduce the 5 kHz tone by the specified level. At 100 Hz compare with the zero-frequency gain.
    Expect no loss for obstruction and a quarter of the cut for occlusion. Skip the deeper cuts at 100 Hz.
    """
    plain = SourceLevels()
    whole = numbers.tone("source", 12000, *plain)
    blocked = numbers.tone("source", 12000, *SourceLevels(obstruction=-900))
    numbers.compare("a 9 dB wall at 5 kHz, measured at 12 kHz", "dB", WITHIN_DB,
                    [(12000, -15.4, tone_db(blocked, whole))])
    for name, field, low in (("a blocked source's highs", "obstruction", 0),
                             ("a source's highs through a wall", "occlusion", plain.occlusion_low_ratio_thousandths / 1000)):
        rows = []
        for hz in (5000, 100):
            whole = numbers.tone("source", hz, *plain)
            for level in HIGHS:
                if hz == 100 and level < MIN_HIGHS_FOR_100_HZ:
                    continue
                settings = plain._replace(**{field: level})
                got = tone_db(numbers.tone("source", hz, *settings), whole)
                rows.append((level, level / 100, got) if hz == 5000 else (f"{level} at {hz} Hz", low * level / 100, got))
        numbers.compare(name, "dB", WITHIN_DB, rows)


def room_response(numbers):
    """Check the early reflections, the bandwidth of both parts of the echo and the decay limit."""
    # With diffusion off, the next four clicks are scaled copies of the first.
    # Leave 300 ms to the late field so the filter settles between clicks.
    delay, span = 7, 300
    clicks = numbers.heard("room", 48000, 0, 0, 0, 1000, 1000, 0, delay, -10000, span, 0, 100, 5000)
    start = delay * FRAMES_PER_MS
    first = clicks[start:start + 512]
    problems = [] if any(first) else ["no first reflection"]
    for fraction, gain in ((.067, .52), (.105, .57), (.174, .54), (.240, .60)):
        at = start + round(fraction * span * FRAMES_PER_MS)
        if any(abs(clicks[at + i] - gain * x) > 1 for i, x in enumerate(first)):
            problems.append(f"frame {at} should repeat the first reflection at {gain} of its level")
    if any(clicks[start + span * FRAMES_PER_MS // 2:]):
        problems.append("a reflection in the second half of the delay")
    numbers.check("four more early reflections at the console's delays and levels", problems)

    for kind, sends in (("early", (0, 0, -10000, 0)), ("late", (-10000, 0, 0, 0))):
        def level(hz):
            return abs(numbers.tone("room", hz, 0, 0, 300, 1000, *sends, 0, 100, 5000))
        low = level(5000)
        highs = [level(hz) for hz in (13000, 16000, 20000)]
        numbers.check(f"the {kind} echo cuts off above 12 kHz",
                      [] if max(highs) < low / 100 else [f"5 kHz {low}, high tones {highs}"])

    def tail(ratio):
        return numbers.heard("room", 48000, 0, 0, 0, 1000, ratio, -10000, 0, 0, 0, 0, 100, 5000)

    normal = tail(1000)
    numbers.check("a high-frequency decay ratio above 1 acts as 1",
                  [] if any(normal) and tail(2000) == normal else ["ratios 2 and 1 differ or are silent"])


def room(numbers):
    """Check the first room's levels, delays and decay time.
    For a level, two runs differ in one number: what they give back differs by that number alone.
    """
    room_response(numbers)

    def returned(settings):
        return numbers.tone("room", 5000, *settings, ms=1000, first=36000)

    whole = returned(ROOM)
    for name, place, most, lowest in (("a room's level", 0, WITHIN_DB, -2500), ("a room's highs", 1, .2, -3300),
                                      ("a room's late level", 6, WITHIN_DB, -2500)):
        rows = []
        for less in (-100, -300, -698, -1200, lowest):
            settings = list(ROOM)
            settings[place] += less
            rows.append((less, less / 100, tone_db(returned(settings), whole)))
        numbers.compare(name, "dB", most, rows)
    for name, sends in (("a room's first reflection", lambda ms: (0, ms, -10000, 0)),
                        ("a room's late field", lambda ms: (-10000, 0, 0, ms))):
        rows = []
        for ms in (7, 11, 30, 100, 300):
            heard = numbers.heard("room", 48000, 0, 0, 0, 1490, 1000, *sends(ms), 0, 100, 5000, ms=ms + 60)
            rows.append((ms, ms, first_nonzero(heard) / FRAMES_PER_MS))
        numbers.compare(name, "ms", WITHIN_MS, rows)
    rows = []
    for decay, ratio in ((1000, 830), (1490, 590), (3000, 690), (4240, 330), (5240, 330)):
        reference = 6000 if decay > 5000 else 5000
        heard = numbers.heard("room", 48000, 0, 0, 0, decay, ratio, -10000, 0, 1000, 0, 100, 100, reference, ms=1200)
        for hz, part in ((0, 1), (reference, ratio / 1000)):
            rows.append((f"{decay} ms, highs {ratio / 1000:g} of it, at {hz} Hz", decay / 1000 * part, decay_time(heard, hz)))
    numbers.compare("a room's decay time", "s", WITHIN_DECAY, rows)
    heard = numbers.heard("room", 48000, 0, 0, 0, 1500, 800, -10000, 0, 1000, 0, 100, 100, 5000, ms=1200)
    # Five bins 300 Hz apart, centered on 9 kHz. Expect a decay time of 0.95 s.
    numbers.compare("late echo, 1.5 s room with 1.2 s at 5 kHz", "s", .03,
                    [("9 kHz", .95, decay_time(heard, 9000, neighbors=2))])


def radio(numbers):
    """Check the radio's distortion by measuring the original tone and its third and fifth harmonics.
    Also check that the radio leaves every sample unchanged before the game sets the distortion.
    """
    rows = []
    for settings in RADIOS:
        for hz in (200, 300, 500, 1000, 1200):
            heard = numbers.heard("radio", 48000, hz, *settings)
            for harmonic in (1, 3, 5):
                rows.append((f"{settings[0]} at {hz} Hz, harmonic {harmonic}",
                             tone_db(radio_tone(settings, TONE_AMPLITUDE, hz, harmonic), TONE_AMPLITUDE),
                             tone_db(tone_level(heard, hz * harmonic), TONE_AMPLITUDE)))
    numbers.compare("the radio's distortion", "dB", WITHIN_DB, rows)
    plain, unset = numbers.heard("volume", 48000, 1000, 0), numbers.heard("radio", 48000, 1000)
    numbers.check("the radio's bin before the game has set its distortion leaves every sample as it is",
                  [] if plain == unset else ["it does not"])
