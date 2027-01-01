"""Compute the expected sound in Python and compare it with the test recordings.
Start with mixer_part for the mixer, the game's sound driver, wave files and output selection.
Start with processing_part for filters, changes in pitch and level, the effect of walls and rooms,
and the effect of changing how often the device runs.
mix_reference works out what mixer_test.cpp plays. The functions whose names end in _cases work out what processing_test.cpp
plays. Each returns the expected frames, or a function that judges them, by the name of the SPAN that the program prints.
"""
import functools
import math
import operator
from pathlib import Path
import re
import struct
import tempfile

from test_bench import capture, wave_samples
from test_build import OUT

STEP_FRAMES = 32        # the oscillators' step, sound_step_frames in state.h

# what the player can do, at the end of the lines for a missing device or Linux sound library
PLUG_IN = ". Plug in or switch on speakers or headphones: the sound comes by itself"
INSTALL = ". Set HALO2_PORT_SOUND_OUTPUT to auto or install the version of %s that matches this build of the game."


def single(value):
    """VALUE as single precision holds it"""
    return struct.unpack("<f", struct.pack("<f", value))[0]


def stereo(values):
    return [(v, v) for v in values]


def mix_reference():
    """Return the frames that each span of mixer_test.cpp must have, by the span's name.
    They are worked out here, independently of the mixer, from the sounds and settings in that program."""
    expected = {}
    signals = {"mono8": stereo([-32768, 32512, 0]),
               "stereo8": [(-32768, 32512), (0, -256), (-32512, 32256)],
               "mono16": stereo([-256, 32640, -511]),
               "stereo16": [(-256, 32640), (-511, -32757), (32767, 0)]}
    for channels in (1, 2):
        values = [start + i for start in (1000, 200) for i in range(64)]
        signals[f"block{channels}"] = [(v, v if channels == 1 else -v) for v in values]
    for name, values in signals.items():
        for voice in ("buffer", "stream"):
            expected[name + "_" + voice] = values

    points = [0, 1000, 3000]
    loop = [round(resample(lambda k: points[k % 3], i * PHASE_UNIT // 2)) for i in range(10)]
    expected.update(loop=stereo(loop[:7]), pause=stereo([0] * 3), resume=stereo(loop[7:]),
                    stopped=stereo([0, 0]), one_shot=stereo(half_speed(points)[2:] + [0, 0]),
                    rate44100=stereo(round(resample(lambda k: k * 128 if 0 <= k < 147 else 0, i * 44100 * 4096))
                                     for i in range(160)))
    # One hundredth of a dB off the buffer and two bits off the right bin.
    for name, level, count in (("tone", -600, STEP_FRAMES), ("quiet", -6399, 2), ("within_a_step", -600, STEP_FRAMES - 1)):
        peak = 20000 * 10 ** ((level - 1) / 2000) if level - 1 > -6400 else 0
        expected[name] = [(round(sign * peak), round(sign * peak / 4)) for sign in ([1, -1] * count)[:count]]
    surround = round(10000 / math.sqrt(2))
    for name, value in (("left", (10000, 0)), ("right", (0, 10000)), ("center", (surround, surround)),
                        ("lfe", (5000, 5000)), ("rear_l", (surround, 0)), ("rear_r", (0, surround)),
                        ("alt_l", (10000, 0)), ("alt_r", (0, 10000)), ("alt_rear_l", (surround, 0)),
                        ("alt_rear_r", (0, surround)), ("room_send", (0, 0)),
                        ("impulse_send", (5000, 5000)), ("unconnected_submix", (0, 0)),
                        # one sound at -6 and -3 dB on the left, front and rear, and at -12 on the right alone:
                        # the left is the root of the two squares
                        ("all_four", (round(10000 * math.hypot(10 ** -.3, 10 ** -.15)), round(10000 * 10 ** -.6))),
                        # another player's voice: the rear left alone keeps its level, the center is added to both
                        ("behind_right", tuple(
                            round(10000 * (side + 10 ** (-711 / 2000) * math.sqrt(.5)))
                            for side in (10 ** (-869 / 2000), math.hypot(10 ** (-514 / 2000), 10 ** (-225 / 2000)))))):
        expected[name] = [value]
    for name in ("floor", "mute", "return_stop", "empty_routes", "release"):
        expected[name] = stereo([0, 0])
    expected["return"] = [(501, 0)] * 2
    flush_level = round(4000 * 10 ** ((-2000 - 1) / 2000))
    # The refill arrives at the callback. Only the first three samples
    # are available halfway between the second packet's two samples.
    short = half_speed([1000, 2000, 6000])
    expected.update(short_refills=stereo([1000, short[3], -500, half_speed([1000, 2000, 6000, -500, -1500])[9]]), starved=stereo([0, 0]),
                    after_starvation=stereo([2000, half_speed([2000, 6000])[3]]), flush_deadline=stereo([flush_level] * 480 + [0] * 4),
                    before_pause=stereo([4000] * 31), after_pause=stereo([0, 0]))
    for name, value in (("coincident", (surround, surround)), ("staged_position", (surround, surround)),
                        ("right_distance", (0, 2500)), ("staged_axes", (0, 2500)),
                        ("rotated_axes", (1768, 1768)), ("far_clamp", (0, 0)),
                        ("source_rolloff", (1667, 0)),
                        ("diagonal", (round(10000 * math.sqrt(.2)), round(10000 * math.sqrt(.8)))),
                        ("voice_input", (1000, 0)), ("voice_send_and_dry", (100, 1000)),
                        ("voice_input_paused", (0, 1000)), ("voice_input_cleared", (0, 1000))):
        expected[name] = [value] * 2
    packet = half_speed([0, 2000, 6000, 8000])
    expected.update(ordered=[(3000, 400)] * 2, ordered_levels=[(300, 400)] * 2,
                    packet_start=stereo(packet[:3]), packet_edge=stereo(packet[3:4]),
                    pitch_and_refill=stereo([6000, 8000, -4000, -2000, 1000, 0]),
                    # two voices add up to 60,000, which is cut flat, then a third brings the sum to 30,000
                    sum=stereo([32767, -32768, 30000, -30000]))
    return expected


def filter_reference(signal, hz, db, peak=False, quality=2, shifts=None):
    """Filter SIGNAL using the game's quantized settings. DB sets the low-pass resonance or, with PEAK,
    the equalizer gain. SHIFTS gives for each sample how many octaves to move the low-pass cutoff.
    The frequency word uses 4096 steps per doubling of the sine of half the cutoff angle,
    or 5909.2788 per unit of natural logarithm.
    Multiplying decibels by .115129255 gives the natural logarithm of the amplitude ratio.
    The signed peak gain word measures the change from unity in units of 1/8192. A cut reverses polarity."""
    word = -32768 if hz < 30 else 0 if hz > 8000 else int(math.log(2 * math.sin(math.pi * hz / 48000)) * 5909.2788)
    out = []
    if not peak:
        inverse = min(65535, int(math.exp(-min(22.5, db) * .115129255) * 32768)) / 32768
        low = band = 0
        for i, x in enumerate(signal):
            step = 2 ** max(-8, min(0, word / 4096 + (shifts[i] if shifts else 0)))
            band += step * (x - low - max(10 ** (-22.5 / 20), min(2 - step, inverse)) * band)
            low += step * band
            out.append(low)
        return out
    step, q = 2 ** (word / 4096), 2 ** -quality
    delta = int(math.expm1(db * .115129255) * 8192)
    # sound_filter_eq_gain_coefficient writes 0xc000 - delta for a cut.
    word = min(0xdfff, 0xc000 - delta) if delta < 0 else min(0x7fff, delta)
    gain = (word - 65536 if word & 0x8000 else word) / 8192
    low = band = 0
    for x in signal:
        out.append(x + gain * q * band)
        band += step * (x - low - q * band)
        low += step * band
    return out


def filter_cases():
    left = [12000] + [0] * 95
    right = [0] * 4 + [-8000] + [0] * 91
    def filtered(left_samples, right_samples):
        return list(zip(map(round, left_samples), map(round, right_samples)))

    low = filter_reference(left, 1200, 0)
    peak = filter_reference(left, 1200, 7.5, True)
    shared = filter_reference([9000] + [0] * 95, 1200, 0)
    ring = stereo(map(round, filter_reference([12000] + [0] * 126, 1200, 0)))
    return {
        "bypass": list(zip(left, right)), "lowpass": filtered(low, filter_reference(right, 6000, 3.5)),
        "equalizer": filtered(peak, filter_reference(right, 6000, -7.5, True)),
        "combined": stereo(map(round, filter_reference(low, 6000, -7.5, True))),
        "filter_limits": filtered(filter_reference(left, 10, 36), filter_reference(right, 10000, 3.5)),
        "buffer_filter": stereo(map(round, low[:17])), "switch_bypass": stereo([0] * 11),
        "shared_filter": stereo(map(round, shared[:1])), "shared_filter_tail": stereo(map(round, shared[1:])),
        "buffer_ring": ring, "stream_ring": ring,
    }


def tone(i):
    """Return sample I of the triangle wave of 750 Hz that processing_test.cpp plays."""
    phase = i % 64
    return (phase - 16 if phase < 32 else 48 - phase) * 512


# As in state.h, one input sample spans this many units of phase.
PHASE_UNIT = 48000 * 4096


@functools.cache
def weights(place):
    """Seven factors for each of eight Lagrange basis polynomials, using integer products."""
    def weight(j):
        numerator = 65536 * math.prod(place - 960 * k for k in range(-3, 5) if k != j)
        denominator = math.prod(960 * (j - k) for k in range(-3, 5) if k != j)
        return math.floor(numerator / denominator + .5)
    return [weight(j) for j in range(-3, 5)]


def resample(sample, phase):
    """The sample function supplies the recording's neighbors, including loops or silence."""
    frame, fraction = divmod(phase, PHASE_UNIT)
    spacing = PHASE_UNIT // 960
    row, offset = divmod(fraction, spacing)
    t = single(offset * single(1 / spacing))
    # Round each product and each addition as in the four lanes of the mixer.
    products = [single(single(a + single((b - a) * t)) * sample(frame + j))
                for j, (a, b) in enumerate(zip(weights(row), weights(row + 1)), -3)]
    for stride in (4, 2, 1):
        products = [single(a + b) for a, b in zip(products, products[stride:])]
    return products[0] / 65536


def half_speed(samples):
    """Play a finite recording with a midpoint after each sample."""
    return [round(resample(lambda k: samples[k] if 0 <= k < len(samples) else 0, i * PHASE_UNIT // 2))
            for i in range(2 * len(samples))]


def interpolated_tone(phase):
    """Interpolate the test tone at an integer phase before filtering or rounding to a whole sample."""
    return resample(lambda k: tone(k) if k >= 0 else 0, phase)


def modulation_cases():
    """Return the expected spans of modulation in processing_test.cpp. The lengths here are the lengths of its spans.
    The pitch oscillator is on for 4,160 frames, with a pause after 2,109 of them. The pitch stays level
    for the first 128 frames and for 64 frames after the oscillator turns off."""
    def lfo(age, delay):
        return 1 - abs((max(0, age // STEP_FRAMES - delay) + 32) % 128 - 64) / 32

    phase = 0
    pitched = []
    for i in range(4224):
        pitched.append(interpolated_tone(phase))
        ratio = 2 ** (.5 * lfo(i, 3)) if i < 4160 else 1
        phase += int(PHASE_UNIT * ratio + .5)
    shifts = [1.5 * lfo(i, 0) for i in range(4096)]
    modulated = filter_reference(pitched[:4096], 1200, 0, shifts=shifts)
    swept = filter_reference([tone(i) for i in range(2048)], 1200, 0, shifts=shifts)
    equalized = filter_reference(swept, 6000, -7.5, True)
    attack = [12000 * i / 512 for i in range(512)]

    def glide(targets):
        """Join consecutive linear gains over one chip frame, holding the first."""
        return [a + (b - a) * k / STEP_FRAMES
                for a, b in zip([targets[0]] + targets, targets) for k in range(STEP_FRAMES)]

    # R = 1. Hold the first chip frame, reach silence at frame 15.
    levels = [math.exp(-t / 2) if t < 11 else (15 - t) / 1024 for t in range(15)]
    release = glide(levels) + [0] * 32
    amplitude = glide([10 ** (-6 * lfo(i, 0) / 20) for i in range(0, len(modulated), STEP_FRAMES)])
    spans = {
        "pitch_on": pitched[:2109], "osc_pause": [0] * 47, "pitch_resume": pitched[2109:4160],
        "pitch_reset": pitched[4160:],
        "combined_oscillators": [v * amplitude[i] for i, v in enumerate(modulated)],
        "moving_lowpass_fixed_peak": [v * amplitude[i] for i, v in enumerate(equalized)],
        "attack": attack, "sustain": [12000] * 53, "release_gain": [12000 * x for x in release] + [0] * 3,
        "new_attack": attack[:197], "release_during_attack": [attack[197] * x for x in release] + [0] * 2,
    }
    return {name: stereo(map(round, values)) for name, values in spans.items()}


def wall_step(ratio):
    """Solve for the pole from the power left at 5 kHz, then return one minus the pole."""
    if ratio == 1:
        return 7 / 8  # bypassed, but keep the low band ready for a change
    power = max(.001, ratio) ** 2
    half_sum = (1 - power * math.cos(2 * math.pi * 5000 / 48000)) / (1 - power)
    pole = half_sum - math.sqrt(half_sum ** 2 - 1)
    return 1 - pole


def dulled(signal, levels):
    """Each pair in LEVELS gives the wall's gains at low frequencies and at 5,000 Hz."""
    low = 0
    for x, (bass, treble) in zip(signal, levels):
        low += wall_step(treble / bass) * (x - low)
        yield bass * (x if treble == bass else low)


def room_highs(signal, ratio):
    """The room's own input filter applies to both early and late returns."""
    previous = low = 0
    split = math.tan(math.pi * 5000 / 48000) * ratio / math.sqrt(1 - ratio * ratio)
    for x in signal:
        low = (split * (x + previous) + (1 - split) * low) / (1 + split)
        previous = x
        yield low


def room_input(samples):
    """Half-band low-pass at 12 kHz. Run each path separately, then delay the second by one sample."""
    def path(signal, coefficients):
        for c in coefficients:
            out = [0, 0]
            for i in range(2, len(signal)):
                out.append(signal[i - 2] + c * (signal[i] - out[i - 2]))
            signal = out
        return signal[2:]

    signal = [0, 0, *samples]
    a = path(signal, (.093996923, .550630748, .866022449))
    b = path(signal, (.314768681, .736725870, .958755305))
    return [single((x + y) / 2) for x, y in zip(a, [0] + b)]


def reflections(samples):
    """With zero delay from the first reflection to the late field all five reflections coincide."""
    return [sum(gain * x for gain in (1, .52, .57, .54, .60)) for x in room_input(samples)]


def environment_cases():
    signals = {}
    # The input alternates between 12000 and 0. It combines a constant 6000
    # with a tone at half the sample rate that alternates between 6000 and -6000.
    # The low-pass filter keeps its history when the new settings take effect.
    cases = [("open_direct", 64, 1, 0, 0), ("obstructed_direct", 97, 10 ** (-600 / 2000), 0, -2000),
             ("occluded_direct", 95, 10 ** (-600 / 2000), -600, -4700), ("muted_direct", 16, 0, -600, -4700)]
    levels = [(10 ** (low / 2000), 10 ** (high / 2000)) for _, count, _, low, high in cases for _ in range(count)]
    direct = dulled([12000, 0] * 136, levels)
    for name, count, base, _, _ in cases:
        signals[name] = stereo([round(base * next(direct)) for _ in range(count)])
    wet = dulled(([12000, 0] * 64)[:127], [(10 ** (-1100 / 2000), 10 ** (-2800 / 2000))] * 127)
    signals["occluded_wet"] = stereo(map(round, reflections(room_highs(wet, 10 ** (-600 / 2000)))))
    source = filter_reference([12000] + [0] * 191, 2400, 6)
    direct = dulled(source, [(10 ** ((-602 - 602 / 4) / 2000), 10 ** ((-602 - 249 - 1204 - 602) / 2000))] * 192)
    room = dulled(source, [(10 ** ((-1804 - 602 / 4) / 2000), 10 ** ((-1804 - 1804 - 602) / 2000))] * 192)
    # The levels above are the settings that game_environment in processing_test.cpp expects from the game's driver: -602 for
    # the direct sound and -249 more for its highs, -1804 for the room and as much again for its highs, -1204 for the highs
    # of a source that is obstructed, and -602 for the highs through a wall, of which the lows lose a quarter.
    # The voice is at the listener's position. Each side takes half of its power.
    direct, room = ([x / math.sqrt(2) for x in path] for path in (direct, room))

    def left_and_room(direct, room):
        """Bin 0 takes the direct path to the left; bin 10 feeds only the room."""
        return [(round(d + r), round(r)) for d, r in zip(direct, reflections(room))]
    signals["game_environment"] = left_and_room(direct, room)
    # The send filters what it takes in for each path. After 96 frames the voice is gone, and the second sound, which
    # stands nowhere, is the same for both.
    sent = left_and_room(*(filter_reference(path[:96] + [-8000] + [0] * 95, 1200, 0) for path in (direct, room)))
    signals["filtered_send"], signals["filtered_send_after"] = sent[:96], sent[96:]
    return signals


# The eight delay lines from reverb.c. For each line these tables give its length in frames,
# the front speaker's tap position as a fraction of that length, the sign of the tap,
# and the row of the feedback mix that feeds the line.
LINES = (1429, 1723, 1877, 2137, 1493, 1747, 1933, 2203)
LINE_PLACES = (0, .26, .47, .61, .03, .22, .43, .65)
LINE_SIGNS = (1, 1, -1, 1, 1, -1, 1, 1)
LINE_MIX = (2, 4, 7, 6, 1, 0, 3, 5)


def late_level(lengths, decay):
    """Estimate the gain for four lines per speaker with DECAY in seconds.
    Assume each line receives the click and an eighth of the total feedback power."""
    kept = sum(.001 ** (2 * length / (48000 * decay)) for length in lengths) / 8
    return (4 * (1 + kept / (1 - kept))) ** -.5


def late_field(click, start, decay, frames):
    """Return the left and right sample lists for a click entering the late field at frame START.
    Diffusion and density are zero. All frequencies have the same DECAY time in seconds.
    Each feedback row mixes all eight lines. A contribution changes sign when the row and line
    indices share an odd number of set bits."""
    gains = [.001 ** (length / (48000 * decay)) / math.sqrt(8) for length in LINES]
    turned = [[-1 if bin(row & end).count("1") % 2 else 1 for end in range(8)] for row in LINE_MIX]
    lines = [[0.] * frames for _ in LINES]
    source = room_input([click] + [0] * (frames - start - 1))
    for i in range(start, frames):
        ends = [g * line[i - length] if i >= length else 0 for g, line, length in zip(gains, lines, LINES)]
        for line, signs in zip(lines, turned):
            line[i] = sum(map(operator.mul, signs, ends)) + source[i - start]
    level = late_level(LINES, decay)
    places = [round(length * place) for length, place in zip(LINES, LINE_PLACES)]
    return [[level * sum(LINE_SIGNS[k] * lines[k][i - places[k]] for k in ear if i >= places[k]) for i in range(frames)]
            for ear in (range(4), range(4, 8))]


def room_cases():
    impulse = [0] * 96
    impulse[48] = 12000
    signals = {"early_wet": stereo(map(round, reflections(impulse)))}
    signals["late_tail"] = list(zip(*(map(round, ear) for ear in late_field(12000, 96, .2, 24576))))
    signals["diffuse_tail"] = lambda heard: diffusion_problems(heard, 24000)
    signals["before_reload"] = lambda heard: diffusion_problems(heard, 192)
    for name, count in (("room_floor", 5000), ("cleared_tail", 2300), ("reloaded_tail", 2300)):
        signals[name] = stereo([0] * count)
    # The left return stops at frame 128. The right still carries the tail of the first click.
    echo = reflections(([12000] + [0] * 127) * 2)
    left = [0] * 48 + [round(x * 10 ** -.3) for x in echo[:80]] + [0] * 128
    right = [0] * 96 + [round(x * .1) for x in echo[:160]]
    signals["two_returns"] = list(zip(left[:128], right[:128]))
    signals["stopped_return"] = list(zip(left[128:], right[128:]))
    signals["room_distance"] = stereo(map(round, reflections([12000 / math.sqrt(2) / 6] + [0] * 511)))
    return signals


def diffusion_problems(heard, count):
    """Check the silence before frame 96 and the first echo. For the long capture also check that
    the echo loses energy and differs between speakers. Return a list of problems."""
    if len(heard) != count or any(frame != (0, 0) for frame in heard[:96]):
        return ["the late field begins elsewhere"]
    # the first arrival is the left ear's first line, listened to at its start (at density .4 the lines are shorter by
    # .45 * .4 of their length). The click comes to it through four all-passes. Each passes on the click at once
    # with a gain of -.7 times the diffusion of .8 (reverb.c). The decay time is .6 s.
    first = round(room_input([12000])[0] * (.8 * .7) ** 4 * late_level([round(.82 * length) for length in LINES], .6))
    if abs(heard[96][0] - first) > 1 or heard[96][1]:
        return [f"{heard[96]} at the first arrival, not {(first, 0)}"]
    if count == 24000:
        energy = [sum(l * l + r * r for l, r in heard[i:i + 4000]) for i in (2000, 10000, 18000)]
        different = sum(l != r for l, r in heard[2000:12000])
        if not energy[0] > energy[1] > energy[2] > 0 or different < 500:
            return [f"the tail's energy is {energy}, {different} frames differ between the sides"]
    return []


# sound_playback.cpp uses world units per second and converts the natural log of a speed ratio to cents.
SPEED_OF_SOUND = single(111.548553)
CENTS_PER_NATURAL_LOG_UNIT = single(1731.234)
BASE_PITCH_44100 = -501  # device steps from 48 kHz, as in sound_driver_channel_update


def velocity_cases():
    signals = {}
    for name, source, listener, scale in (
        ("stationary", 0, 0, 1), ("approaching", -32, 10, 1), ("receding", 65, -8, .5),
        ("zero_scale", 65, -8, 0), ("upper_doppler", -200, 0, 1), ("lower_doppler", 100, -110, 1),
    ):
        ratio = single(single(SPEED_OF_SOUND + listener) / max(.001, single(SPEED_OF_SOUND + source)))
        cents = single(single(math.log(max(.125, min(4, ratio)))) * CENTS_PER_NATURAL_LOG_UNIT)
        pitch = int(single(single(scale * cents * single(4096 / 1200)) + BASE_PITCH_44100))
        step = round(PHASE_UNIT * 2 ** (pitch / 4096))
        signals[name] = stereo(round(interpolated_tone(i * step)) for i in range(257))
    return signals


def check_impulse(samples, markers):
    """Check the game's impulse between the two frame numbers in MARKERS, and return how many frames it has there.
    Raise RuntimeError if it is shorter than a second or a frame is wrong."""
    start, stop = map(int, markers)
    if not 0 <= start <= stop <= len(samples) or stop - start < 48000:
        raise RuntimeError("game capture lacks a full second of the impulse")
    curve = [round(single(single(i * single(0.001)) * 255)) for i in range(1000)]
    # The last frame of one turn and the first of the next identify the 255-to-0 wrap.
    turn = [round(resample(lambda k: 128 * (curve[k % 1000] - 128), i * PHASE_UNIT // 48)) for i in range(48000)]
    cycle = next((i for i in range(start + 1, stop) if samples[i] == (turn[0], turn[0]) and
                  samples[i - 1] == (turn[-1], turn[-1])), None)
    if cycle is None:
        raise RuntimeError("game impulse wrap or gain differs")
    for i in range(start, stop):
        sample = turn[(i - cycle) % len(turn)]
        if samples[i] != (sample, sample):
            raise RuntimeError(f"game impulse frame {i - start}: got {samples[i]}, expected {(sample, sample)}")
    return stop - start


def check_cached_packet(samples, output, channels):
    """Check the cached packet from game_test.cpp. Its 144 blocks change level halfway through.
    The mixer resamples it from 44,100 to 48,000 Hz, then plays silence for the rest of that interval."""
    markers = re.search(rf"^CACHED {channels} (\d+) (\d+)$", output, re.M)
    if not markers:
        raise RuntimeError(f"missing game cache interval for {channels} channels")
    start, stop = map(int, markers.groups())
    if not 0 <= start <= stop <= len(samples) or stop - start != 215 * 48:
        raise RuntimeError(f"game cache interval differs for {channels} channels")

    first, second = (4096, 4096), (-8192, -8192)
    if channels == 2:
        first, second = (4096, -2048), (-8192, 1024)
    boundary, frames = 72 * 64, 144 * 64
    for i, actual in enumerate(samples[start:stop]):
        phase = i * 44100 * 4096
        expected = tuple(round(resample(lambda k: (a if k < boundary else b) if 0 <= k < frames else 0, phase))
                         for a, b in zip(first, second)) if phase < frames * PHASE_UNIT else (0, 0)
        if actual != expected:
            raise RuntimeError(f"game cache frame {i} ({channels} channels): got {actual}, expected {expected}")


def check_spans(check, lines, samples, expected, tolerance=0, exact=()):
    """Check each named span against EXPECTED and verify that the spans cover the capture in order without gaps or overlaps.
    EXPECTED maps each name to a list of frames or a function that returns problems.
    When comparing frames, allow TOLERANCE per sample except in spans named in EXACT."""
    spans = [line.split()[1:] for line in lines if line.startswith("SPAN ")]
    if sorted(name for name, _, _ in spans) != sorted(expected):
        raise RuntimeError("the program's spans are not the reference's")
    if not spans:
        raise RuntimeError("no reference spans")
    unknown = set(exact) - expected.keys()
    if unknown:
        raise RuntimeError(f"unknown exact spans: {sorted(unknown)}")
    end = 0
    for name, start, count in spans:
        start, count, wanted = int(start), int(count), expected[name]
        heard = samples[start:start + count]
        if start != end:
            problems = [f"span starts at frame {start}, expected start {end}"]
        elif len(heard) != count:
            problems = [f"expected {count} frames starting at {start}, found only {len(heard)} frames"]
        elif callable(wanted):
            problems = wanted(heard)
        elif len(wanted) != count:
            problems = [f"{count} frames, not {len(wanted)}"]
        else:
            most = 0 if name in exact else tolerance
            wrong = next((i for i, (a, b) in enumerate(zip(heard, wanted))
                          if len(a) != len(b) or any(abs(x - y) > most for x, y in zip(a, b))), None)
            problems = [] if wrong is None else [f"frame {wrong} is {heard[wrong]}, not {wanted[wrong]}"]
        check(name, problems)
        end = start + count
    if end != len(samples):
        raise RuntimeError(f"{len(samples)} frames, the last span ends at {end}")


def mixer_part(bench, check):
    """The mixer's own program: every span of its capture, and which output the device takes by its settings"""
    with tempfile.TemporaryDirectory(dir=OUT) as folder:
        folder = Path(folder)

        def captured(program, arguments, **settings):
            result = capture(program, arguments, folder, bench.settings(**settings), bench.log)
            return result.stdout.splitlines(), result.stderr.splitlines()

        lines, said = captured("mixer_test", [])
        check("with no settings nothing is written or said", [] if "OUTPUT 0 0" in lines and not said and
              not list(folder.iterdir()) else [str(said)])
        wave = folder / "mix.wav"
        recording = {"HALO2_PORT_SOUND_WAV": str(wave), "HALO2_PORT_SOUND_OUTPUT": "pulse"}
        lines, _ = captured("mixer_test", [], **recording)
        check("a wave file is taken before a host's output", [] if "OUTPUT 0 1" in lines else ["a host was opened"])
        expected, samples = mix_reference(), wave_samples(wave)
        check(f"the mixer's wave file is whole ({len(samples)} frames)")
        check_spans(check, lines, samples, expected)
        wave.replace(OUT / "mix-check.wav")
        lines, _ = captured("game_test", ["capture"], **recording)
        samples = wave_samples(wave)
        check(f"the game driver's wave file is whole ({len(samples)} frames)")
        check_game_capture(check, "\n".join(lines), samples)
        wave.replace(OUT / "game-impulse.wav")
        for arguments, frames in (([], []), (["samples"], expected["sum"] + stereo([0] * 257))):
            bench.run([OUT / "mixer_test", "cut", *arguments], env=bench.settings(**recording))
            check(f"a run that is cut off {'with sound' if frames else 'at once'} leaves a whole file",
                  [] if wave_samples(wave) == frames else ["other frames"])
        # the PC's own sound server, but with none started for this and with its settings kept in this folder
        config = folder / "client.conf"
        config.write_text("autospawn = no\n")
        server = dict(HALO2_PORT_SOUND_OUTPUT="pulse", HALO2_PORT_SOUND_PULSE_LIBRARY=None,
                      PULSE_COOKIE=str(folder / "cookie"), XDG_CONFIG_HOME=str(folder / "config"),
                      PULSE_CLIENTCONFIG=str(config))
        silence = "sound: PulseAudio unavailable, using silence" + INSTALL % "libpulse.so.0"
        lines, said = captured("mixer_test", ["host"], SOUND_TEST_HIDE_PULSE="1", **server)
        check("without the server's library: silence, said once",
              [] if said == [silence] and "HOST 1 0" in lines else [str(said)])
        lines, said = captured("mixer_test", ["host"], **server)
        waits = "sound: pulse output: no sound device now, silence until one opens" + PLUG_IN
        if "NO libpulse.so.0" in lines:
            ok = "HOST 1 0" in lines and said == [silence]
        else:
            ok = "HOST 1 1" in lines and said in ([], [waits])
        check("the PC's own library opens or waits, with silence if absent", [] if ok else [str((lines, said))])


def check_game_capture(check, text, samples):
    """What the game's own driver plays: its impulse and its cached packets"""
    markers = re.search(r"^IMPULSE (\d+) (\d+)$", text, re.M)
    try:
        if not markers:
            raise RuntimeError("no impulse interval")
        check(f"the game's impulse ({check_impulse(samples, markers.groups())} frames)")
    except RuntimeError as error:
        check("the game's impulse", [str(error)])
    for channels, name in ((1, "mono"), (2, "stereo")):
        try:
            check_cached_packet(samples, text, channels)
            check(f"the game's cached packet, {name}")
        except RuntimeError as error:
            check(f"the game's cached packet, {name}", [str(error)])


def processing_part(bench, check):
    """Filters, oscillators, envelopes, sources and rooms, and whether splitting the calls changes the wave file."""
    expected = {**filter_cases(), **modulation_cases(), **environment_cases(), **room_cases(), **velocity_cases()}
    with tempfile.TemporaryDirectory(dir=OUT) as folder:
        folder = Path(folder)
        result = capture("processing_test", [], folder, bench.settings(), bench.log)
        check("with no settings nothing is written or said",
              [] if not list(folder.iterdir()) and not result.stderr and "OUTPUT 0 0" in result.stdout.splitlines()
              else [result.stderr.strip()])
        wave, split = folder / "processing.wav", folder / "split.wav"
        result = capture("processing_test", [], folder, bench.settings(HALO2_PORT_SOUND_WAV=str(wave)), bench.log)
        check_spans(check, result.stdout.splitlines(), wave_samples(wave), expected, tolerance=1,
                    exact=("room_floor", "cleared_tail", "reloaded_tail", "muted_direct", "osc_pause"))
        capture("processing_test", ["split"], folder, bench.settings(HALO2_PORT_SOUND_WAV=str(split)), bench.log)
        check("called at odd times the device gives the same bytes",
              [] if split.read_bytes() == wave.read_bytes() else ["they differ"])
        wave.replace(OUT / "processing-check.wav")
