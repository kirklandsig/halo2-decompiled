"""Build test films, play them through movie_film_test.c and check the results.

Run python3 -B port/library/movie_test.py on x86-64 Linux to search orders
of interruptions without game files or a system decoder.

Start at run_cases for the list of tests. Cases.play runs the test program
and reads its output. film assembles the header, track tables, frame index
and frames.

The films contain pictures of known colors and sound of known tones.
We encode them here from scratch and also test damaged and cut copies.

If the caller supplies a game folder with films, we play each to the end.
We check the picture count against the header and the sound against the
packet lengths. The report numbers the films in filename order and keeps
no filenames, pictures or sound.

Normally movie_clock_test.c controls time and schedules the threads.
The clock advances on sleeps and clock reads, independently of host load.
With clock=host we allow late or skipped pictures and check their order
and how early they appear.

measure(binary, mac, shim, out, drive, log) returns (checks passed, a line on
them) or raises RuntimeError with the checks that failed.
binary is the test program linked with the player. mac is the same program with
the Mac's parts of the player. shim is the library built from
movie_loader_test.c, which logs or refuses requests for the decoder. out is the
folder for films and recordings. drive is the game folder or None. log is an
open text file.
"""
import math
import os
import re
from pathlib import Path
import random
import struct
import subprocess
import sys

sys.path.append(str(Path(__file__).resolve().parents[1]))
import test_discs  # noqa: E402  (port/test_discs.py)
import test_settings  # noqa: E402  (port/test_settings.py)

SKIP, FILL, RAW = 0, 6, 9
COUNT_BIAS = 511
# Each plane starts with 23 four-bit code selectors. Seven select the block and sub-block
# types, low color nibble, pattern, two motion components and run length. Each previous
# high color nibble selects one of 16 more tables for the next high nibble.
CODE_TABLE_BITS = (7 + 16) * 4
# Ten little-endian words follow the four-byte signature and revision.
HEADER_WORD_COUNT = 10
HEADER_WORDS = struct.Struct(f"<{HEADER_WORD_COUNT}I")
(SIZE_AFTER_PREFIX, FRAME_COUNT, LARGEST_FRAME, FRAME_COUNT_COPY, WIDTH, HEIGHT,
 FRAME_RATE, RATE_DIVISOR, PICTURE_FLAGS, TRACK_COUNT) = range(HEADER_WORD_COUNT)
HEADER_BYTES = 4 + HEADER_WORDS.size
TRACK_BYTES = 12        # one word in each of three tables
INDEX_WORD_BYTES = 4
KEY_FRAME = 1           # low bit of the frame offset
SOUND_DCT = 0x5000      # flags for the test's cosine transform tracks
SOUND_STEREO = 0x2000
SOUND_RATE = 44100
BYTES_PER_SAMPLE = 2
STEREO_FRAME_BYTES = 2 * BYTES_PER_SAMPLE
MAX_BLOCKS_PER_PACKET = 2
BAND_COUNT = 25
TRANSFORM_LENGTH = 2048
STEREO_TONES = ((32, 15), (64, 10))  # coefficient and size for left and right
MONO_TONE = (32, 12)
BLOCK = 1920            # the frames one sound block gives at that rate
RATE = (735, 32)        # pictures in seconds: one sound block a picture
PERIOD = RATE[1] / RATE[0]
PLAIN_COUNT = 46
PLAIN_LENGTH = PLAIN_COUNT * PERIOD
QUANT = 61              # the step every band of a sound block is given
# what one unit of a coefficient is worth in 16-bit samples at that step
UNIT = math.exp(QUANT * 0.15289164787221953823) * 2 / math.sqrt(TRANSFORM_LENGTH)
BARS = ((235, 128, 128), (16, 128, 128), (81, 90, 240), (145, 54, 34), (41, 240, 110))
PURE = ((255, 255, 255), (0, 0, 0), (255, 0, 0), (0, 255, 0), (0, 0, 255))
PACKET = 512 / SOUND_RATE   # the sound goes to the device in packets up to this long, and it counts whole ones
SLACK = 0.010               # how far the film's clock may run past the packet that plays
WAIT = 0.002                # timing tolerance in seconds for the playback checks
GUARD = 900                 # seconds after which a run is taken for one that never ends: no measure of anything


class Bits:
    """bits in the order the films' decoder reads them: the lowest of a byte first"""

    def __init__(self):
        self.bits = []

    def put(self, value, count):
        self.bits.extend((value >> k) & 1 for k in range(count))

    def align(self):
        self.bits.extend([0] * (-len(self.bits) % 32))

    def bytes(self):
        self.align()
        return bytes(sum(bit << k for k, bit in enumerate(self.bits[i:i + 8])) for i in range(0, len(self.bits), 8))


def count_width(count):
    """Return the number of bits in a field that counts up to count values.
    The format adds COUNT_BIAS to the largest count before it takes the width."""
    return (count + COUNT_BIAS).bit_length()


def plane(bits, rows, width):
    """Write one plane of a picture to bits. width is the plane's width in pixels.
    rows holds rows of blocks, each (SKIP, None), (FILL, value) or (RAW, 64 values)."""
    across = len(rows[0])
    wide = (max(width, 8) + 7) & ~7
    count_bits = count_width(wide >> 3)
    color_bits = count_width(across * 64)
    bits.put(0, CODE_TABLE_BITS)  # select the plain code for every table
    need = [sum(1 if kind == FILL else 64 if kind == RAW else 0 for kind, _ in row) for row in rows]
    waiting, finished = 0, False
    for r, row in enumerate(rows):
        kinds = [kind for kind, _ in row]
        bits.put(len(kinds), count_bits)
        if len(set(kinds)) == 1:
            bits.put(1, 1)
            bits.put(kinds[0], 4)
        else:
            bits.put(0, 1)
            for kind in kinds:
                bits.put(kind, 4)
        if r == 0:
            bits.put(0, count_width(wide >> 4))    # no kinds of smaller blocks
        if not finished and not waiting:
            # When the decoder runs out of colors, supply the next row that needs any.
            # Rows of SKIP blocks consume none.
            ahead = next((q for q in range(r, len(rows)) if need[q]), None)
            if ahead is None:
                bits.put(0, color_bits)
                finished = True
            else:
                values = [v for kind, data in rows[ahead]
                          for v in ([data] if kind == FILL else data if kind == RAW else [])]
                bits.put(len(values), color_bits)
                alike = len(set(values)) == 1
                bits.put(1 if alike else 0, 1)
                for v in values[:1] if alike else values:
                    bits.put(v >> 4, 4)
                    bits.put(v & 15, 4)
                waiting = len(values)
        if r == 0:
            bits.put(0, count_width(across << 3))  # no patterns,
            for _ in range(4):                          # no moves either way, no values of either transform,
                bits.put(0, count_bits)
            bits.put(0, count_width(across * 48))    # no runs
        waiting -= need[r]
    bits.align()


def picture(luma, u, v, width):
    bits = Bits()
    bits.put(0, 32)
    plane(bits, luma, width)
    plane(bits, v, width >> 1)   # the second color plane comes first
    plane(bits, u, width >> 1)
    return bits.bytes()


def one_color(y, u, v):
    """a picture of the newest revision: each plane one value"""
    bits = Bits()
    bits.put(0, 32)
    for value in (y, v, u):
        bits.put(1, 1)
        bits.put(value, 8)
        bits.align()
    return bits.bytes()


def sound_packet(blocks):
    """Return a sound packet that starts with its decoded length in bytes.
    Each block lists one (coefficient, size) pair per channel or None for a silent channel."""
    bits = Bits()
    for block in blocks:
        bits.put(0, 2)
        for tone in block:
            bits.put(0, 58)                 # the two lowest coefficients: nothing
            for _ in range(BAND_COUNT):
                bits.put(QUANT, 8)
            for first in range(2, TRANSFORM_LENGTH, 8):
                last = min(first + 8, TRANSFORM_LENGTH)
                bits.put(0, 1)              # up to eight coefficients
                if tone and first <= tone[0] < last:
                    width = tone[1].bit_length()
                    bits.put(width, 4)
                    for c in range(first, last):
                        bits.put(tone[1] if c == tone[0] else 0, width)
                        if c == tone[0]:
                            bits.put(0, 1)  # above zero
                else:
                    bits.put(0, 4)
        bits.align()
    channels = len(blocks[0])
    return struct.pack("<I", len(blocks) * BLOCK * channels * BYTES_PER_SAMPLE) + bits.bytes()


def frame_index_offset(revision, tracks):
    """Return the byte offset of the index after the header, revision k's extra word and the track tables."""
    return HEADER_BYTES + (4 if revision == b"k" else 0) + tracks * TRACK_BYTES


def first_frame_offset(revision, tracks, frames):
    """Return the byte offset of the first frame.
    The index holds one offset per frame and one more for the end of the film."""
    return frame_index_offset(revision, tracks) + (frames + 1) * INDEX_WORD_BYTES


def film(pictures, packets=None, width=64, height=48, rate=RATE, revision=b"i", channels=0, places=None, head=()):
    """Return a film as bytes. With sound, packets has one entry per picture, or None for a frame without sound.
    To make damaged films, places rewrites the frame offsets and head supplies (index, value) pairs
    for the header words that follow the four-byte signature."""
    frames = []
    for i, bits in enumerate(pictures):
        packet = (packets[i] or b"") if channels else None
        frames.append((struct.pack("<I", len(packet)) + packet if channels else b"") + bits)
    tracks = 1 if channels else 0
    first = first_frame_offset(revision, tracks, len(frames))
    where = [first]
    for frame in frames:
        where.append(where[-1] + len(frame))
    numbers = [0] * HEADER_WORD_COUNT
    numbers[SIZE_AFTER_PREFIX] = where[-1] - 8  # Exclude the signature and size word.
    numbers[FRAME_COUNT] = numbers[FRAME_COUNT_COPY] = len(frames)
    numbers[LARGEST_FRAME] = max(map(len, frames))
    numbers[WIDTH], numbers[HEIGHT] = width, height
    numbers[FRAME_RATE], numbers[RATE_DIVISOR] = rate[0], rate[1]
    numbers[PICTURE_FLAGS] = 0
    numbers[TRACK_COUNT] = tracks
    for at, value in head:
        numbers[at] = value
    data = b"BIK" + revision + HEADER_WORDS.pack(*numbers) + (b"\0" * 4 if revision == b"k" else b"")
    if tracks:
        flags = SOUND_DCT | (SOUND_STEREO if channels == 2 else 0)
        packet_bytes = BLOCK * channels * BYTES_PER_SAMPLE * MAX_BLOCKS_PER_PACKET
        data += struct.pack("<IHHI", packet_bytes, SOUND_RATE, flags, 0)
    where[0] |= KEY_FRAME
    if places:
        where = places(where)
    return data + struct.pack("<%dI" % len(where), *where) + b"".join(frames)


# ---- the made-up film: twelve squares of 16 by 16 ----

def scene(i):
    """picture i: for each square its brightness blocks and its two color blocks"""
    squares = []
    for index in range(12):
        across = index % 4
        if index < 5:
            squares.append(tuple((FILL, value) for value in BARS[index]))
        elif index == 5:    # the picture's number
            squares.append(((FILL, 16 + 4 * (i % 50)), (FILL, 128), (FILL, 128)))
        elif index == 6:    # a value for each pixel: scene_picture fills them in
            squares.append(((RAW, None), (RAW, None), (FILL, 128)))
        elif index == 7:    # written every fourth picture and kept in between
            fresh = i % 4 == 0
            squares.append(((FILL, 60 + i) if fresh else (SKIP, None), (FILL, 100 + i) if fresh else (SKIP, None),
                            (FILL, 128) if i == 0 else (SKIP, None)))
        else:
            squares.append(((FILL, 100 + 20 * across), (FILL, 128 + 10 * across), (FILL, 128 - 10 * across)))
    return squares


def given_luma(x, y):
    return 16 + (x * 13 + y * 7) % 200


def given_color(x, y):
    return 64 + 8 * x + 4 * y


def scene_picture(i):
    luma = [[None] * 8 for _ in range(6)]
    u = [[None] * 4 for _ in range(3)]
    v = [[None] * 4 for _ in range(3)]
    for index, (light, first, second) in enumerate(scene(i)):
        across, down = index % 4, index // 4
        for by in range(2):
            for bx in range(2):
                luma[down * 2 + by][across * 2 + bx] = light if light[0] != RAW else (
                    RAW, [given_luma(8 * bx + x, 8 * by + y) for y in range(8) for x in range(8)])
        u[down][across] = first if first[0] != RAW else (RAW, [given_color(x, y) for y in range(8) for x in range(8)])
        v[down][across] = second
    return picture(luma, u, v, 64)


def rgb(y, u, v):
    """Convert the plain film's limited-range brightness and color differences to red, green and blue."""
    light = 298 * (y - 16) + 128
    r, b = 409 * (v - 128), 516 * (u - 128)
    gu, gv = -100 * (u - 128), -208 * (v - 128)
    return tuple(max(0, min(255, value >> 8)) for value in (light + r, light + gu + gv, light + b))


def scene_pixels(i):
    """what the middle of each square of picture i must show, as the fixture prints it"""
    out = []
    for index in range(12):
        if index < 5:
            y, u, v = BARS[index]
        elif index == 5:
            y, u, v = 16 + 4 * (i % 50), 128, 128
        elif index == 6:
            y, u, v = given_luma(8, 8), given_color(4, 4), 128
        elif index == 7:
            y, u, v = 60 + 4 * (i // 4), 100 + 4 * (i // 4), 128
        else:
            y, u, v = 100 + 20 * (index % 4), 128 + 10 * (index % 4), 128 - 10 * (index % 4)
        out.append("%02x%02x%02x" % rgb(y, u, v))
    return out


def stereo_frames(count):
    """Make the plain pictures and sound packets used for both intact and damaged films."""
    return [scene_picture(i) for i in range(count)], [sound_packet([STEREO_TONES])] * count


def plain_film(count=PLAIN_COUNT, **changes):
    return film(*stereo_frames(count), channels=2, **changes)


# ---- running the fixture ----

def fixture_lines(run, plays=1):
    """Even a refused film returns zero and reports its open and final DONE."""
    lines = run.stdout.splitlines()
    if run.returncode or lines[-1:] != ["DONE"] or sum(line.startswith("open ") for line in lines) != plays:
        raise RuntimeError(f"film fixture did not complete {plays} play(s), exit {run.returncode}: {run.stderr[-500:]}")
    return lines


class Cases:
    def __init__(self, binary, shim, out, log):
        self.binary, self.shim, self.out, self.log = str(binary), str(shim), Path(out), log
        self.films = self.out / "films"
        self.films.mkdir(parents=True, exist_ok=True)
        self.passed, self.failed = 0, []
        self.made = []

    def write(self, name, data):
        path = self.films / name
        path.write_bytes(data)
        self.made.append(path)
        return path

    def check(self, label, good):
        if good:
            self.passed += 1
        else:
            self.failed.append(label)
        self.log.write("%s %s\n" % ("PASS" if good else "FAIL", label))

    def play(self, path, *words, environment=None, show=True, binary=None):
        """Run the fixture on one film and return its status and output as a record.
        "notes" lists each call that set the stream's outputs or levels: its kind, the sound frames played by then
        and the (speaker, level) pairs, with levels in hundredths of a decibel.
        "outputs" and "levels" are the results of the fixture's last two speaker setup calls.
        "rounds" counts picture lines before each replay. With quiet=1 the count is zero.
        "holds" has the counts of files, threads and memory, by when they were taken: before, open or after.
        measure removes the played= file afterward."""
        for word in words:
            if word.startswith("played="):
                recording = self.out / word[len("played="):]
                recording.unlink(missing_ok=True)
                self.made.append(recording)
        run = subprocess.run([str(binary or self.binary), str(path), *words], cwd=self.out, capture_output=True, text=True,
                             errors="replace", timeout=GUARD, env=dict(test_settings.fresh(), **(environment or {})))
        if show:
            self.log.write("$ movie_film_test %s %s\n%s%s" % (Path(path).name, " ".join(words), run.stdout, run.stderr))
        plays = next((int(word[7:]) for word in words if word.startswith("repeat=")), 1)
        lines = fixture_lines(run, plays)
        said = {"status": run.returncode, "errors": run.stderr, "pictures": [], "notes": [],
                "film_notifications": [], "holds": {}, "done": lines[-1] == "DONE",
                "rounds": []}
        for line in lines:
            parts = line.split()
            pairs = dict(word.split("=", 1) for word in parts[1:] if "=" in word)
            if not parts:
                continue
            if parts[0] == "picture":
                pairs["pixels"] = parts[parts.index("pixels") + 1:] if "pixels" in parts else []
                said["pictures"].append(pairs)
            elif parts[0] == "shown":
                said["film_notifications"].append(int(pairs["now"]))
            elif parts[0] == "round":
                said["rounds"].append(len(said["pictures"]))
            elif parts[0] == "holds":
                said["holds"][parts[1]] = {k: int(v) for k, v in pairs.items()}
            elif parts[0] in ("outputs", "levels") and len(parts) > 2:
                said["notes"].append((parts[0], int(parts[1]), [tuple(map(int, p.split(":"))) for p in parts[2:]]))
            elif parts[0] in ("outputs", "levels", "open"):
                said[parts[0]] = parts[1]
            elif pairs:
                said[parts[0]] = pairs
        return said

    def judged(self, label, problems):
        self.check(label + ("" if not problems else ": " + "; ".join(problems[:6])), not problems)


def find_playback_problems(said, count, squares=True):
    """the problems with the pictures of a whole play of the plain film"""
    problems = []
    numbers = [int(p["number"]) for p in said["pictures"]]
    if said.get("open") != "yes" or not said["done"] or said["status"]:
        return ["the film did not play (open %s, status %s)" % (said.get("open"), said["status"])]
    if numbers[:1] != [1] or numbers[-1:] != [count] or any(b <= a for a, b in zip(numbers, numbers[1:])):
        problems.append("pictures out of order or not to the end: %s" % numbers)
    if squares:
        wrong = [n for n, p in zip(numbers, said["pictures"]) if p["pixels"] != scene_pixels(n - 1)]
        if wrong:
            problems.append("pictures %s do not show what they hold" % wrong[:5])
    if any(p["kept"] != "1" for p in said["pictures"]):
        problems.append("bytes outside the picture's place were written")
    end = said.get("end", {})
    if end.get("finished") != "1" or end.get("number") != "1" or end.get("last") != str(count):
        problems.append("the film did not end by itself at its last picture (%s)" % end)
    return problems


def picture_timing(pictures, late, sound_until=None):
    """Return two lists of offsets in seconds from the time when each picture is due: when it was shown, and how much sound
    had played by then. A picture is due late seconds after its place in the film, for a delay of the output. With
    sound_until, the time when the device has no more samples, only pictures due before it are in the second list."""
    display, sound = [], []
    for picture in pictures:
        due = (int(picture["number"]) - 1) * PERIOD + late
        display.append(float(picture["at"]) - due)
        if sound_until is None or due < sound_until:
            sound.append(float(picture["sound"]) - due)
    return display, sound


def timing(said, late=0.0):
    """Return picture_timing's two lists for a play, without its first picture, which is shown before the film's clock starts."""
    return picture_timing(said["pictures"][1:], late)


def within(what, values, least, most):
    """Return an empty list if there is at least one value and all values are within the inclusive limits.
    Otherwise return a list with one description of the problem."""
    if values and min(values) >= least and max(values) <= most:
        return []
    return ["%s from %s to %s s, not %.4f to %.4f" % (what, min(values, default=None), max(values, default=None), least,
                                                       most)]


def tone_frequency(coefficient):
    """Return the tone's frequency in hertz.
    A cosine coefficient counts half cycles over the transform length."""
    return coefficient * SOUND_RATE / (2 * TRANSFORM_LENGTH)


def tone(samples, rate):
    """Return the frequency in hertz, half the peak-to-peak amplitude and the largest step between samples.
    Measure the middle of the recording, skipping two transform lengths at the start and one at the end."""
    middle = samples[2 * TRANSFORM_LENGTH:len(samples) - TRANSFORM_LENGTH]
    crossings = [i for i in range(1, len(middle)) if middle[i - 1] < 0 <= middle[i]]
    size = (max(middle) - min(middle)) / 2
    step = max(abs(b - a) for a, b in zip(middle, middle[1:]))
    hertz = (len(crossings) - 1) * rate / (crossings[-1] - crossings[0]) if len(crossings) > 1 else 0
    return hertz, size, step


def amplitude_matches(loud, size):
    """Return whether the measured amplitude differs from the encoded tone by less than five percent."""
    expected = size * UNIT
    return abs(loud - expected) < expected * 0.05


def tone_step_fits(step, loud, hertz):
    """Return whether the largest step between two samples is no larger than the tone's steepest slope allows.
    The limit is that slope and 25 percent of it, and two units more for the rounding of the two samples."""
    return step <= loud * 2 * math.pi * hertz / SOUND_RATE * 1.25 + 2


def channel(path, channels, which):
    data = Path(path).read_bytes()
    words = struct.unpack("<%dh" % (len(data) // BYTES_PER_SAMPLE), data)
    return words[which::channels]


# ---- playback at the film's own rate ----

# Check that the film shows every picture on time and ends on its own.
def check_every_picture_keeps_time_with_sound(cases, said):
    problems = find_playback_problems(said, PLAIN_COUNT)
    if not problems:
        if len(said["pictures"]) != PLAIN_COUNT or said["end"]["passed"] != "0":
            problems.append("%d of %d pictures shown" % (len(said["pictures"]), PLAIN_COUNT))
        late, ahead = timing(said)
        problems += within("pictures behind their time", late, 0, WAIT)
        problems += within("the sound ahead of the pictures", ahead, -PACKET - 0.001, WAIT)
        problems += within("the film's length", [float(said["end"]["seconds"])], PLAIN_LENGTH, PLAIN_LENGTH + WAIT)
    cases.judged("a film plays every picture in order, each at its time and in step with its sound, and ends by itself",
                 problems)


# Run the film and return the output lines without resource counts, processor times
# or the final count of steps that skip pictures.
def read_playback_lines(cases, plain):
    run = subprocess.run([cases.binary, str(plain), "samples=1", "pass=50"], cwd=cases.out, capture_output=True,
                         text=True, timeout=GUARD, env=test_settings.fresh())
    lines = fixture_lines(run)
    shown = sum(line.startswith("picture ") for line in lines)
    end = f"end shown={shown} number=1 last={PLAIN_COUNT} finished=1 "
    if not shown or not any(line.startswith(end) for line in lines):
        raise RuntimeError(f"incomplete repeat playback ({shown} pictures)")
    return [line.split(" decode_ms=")[0] for line in lines if not line.startswith("holds ")]


# Compare two runs on the fixture clock down to the last printed digit.
def check_repeated_plays_match(cases, plain):
    first, second = read_playback_lines(cases, plain), read_playback_lines(cases, plain)
    cases.check("the same film twice gives the same pictures at the same times, to the last digit (%d lines)"
                % len(first),
                first == second and len(first) > 20)


# Check picture order and the earliest display times on the host clock.
def check_host_clock_never_shows_a_picture_early(cases, plain):
    said = cases.play(plain, "samples=1", "clock=host")
    problems = find_playback_problems(said, PLAIN_COUNT)
    if not problems:
        late, ahead = timing(said)
        # A busy host may delay or skip pictures. The device counts only complete packets,
        # and the picture clock may advance another SLACK seconds beyond the current packet.
        problems += within("pictures behind their time", late, 0, GUARD)
        problems += within("the sound ahead of the pictures", ahead, -PACKET - SLACK - 0.001, GUARD)
        problems += within("the film's length", [float(said["end"]["seconds"])], PLAIN_LENGTH, GUARD)
    cases.judged("on the machine's own clock no picture comes before its time or before its sound, "
                 "and none out of order",
                 problems)


# Check the size, picture count, starting picture and rate the game reads.
def check_record_describes_the_film(cases, said):
    cases.check("the film's record gives the game its size, its pictures and its rate",
                said.get("record") == {"width": "64", "height": "48", "frames": str(PLAIN_COUNT), "number": "1",
                                       "rate": str(RATE[0]), "divisor": str(RATE[1])})


# Check the number and format of sound frames sent to the device.
def check_one_stream_receives_all_stereo_sound(cases, device):
    cases.check("all of the film's sound reaches the device, as 16-bit stereo at the track's rate, through one stream",
                device.get("frames") == str(PLAIN_COUNT * BLOCK) and device.get("rate") == str(SOUND_RATE) and
                device.get("channels") == "2" and device.get("streams") == "1" and device.get("refused") == "0" and
                device.get("headroom") == "0")      # at full level, as the console plays a film


# Check that the device pauses, resumes and releases the stream once each.
# No stream stays open after the film closes.
def check_stream_waits_for_the_clock_and_closes(cases, device):
    cases.check("the stream waits until the film's clock starts, and is given back with the film",
                device.get("pauses") == "1" and device.get("resumes") == "1" and device.get("releases") == "1" and
                device.get("open") == "0")


# Check that both speakers receive the outputs and levels set by the game.
# The device gets three calls: the player's own outputs as the film opens, then the game's outputs and its levels.
def check_stereo_levels_reach_the_device(cases, said):
    cases.check("the game's outputs and levels for two speakers reach the device",
                said.get("outputs") == "1" and said.get("levels") == "1" and
                [note[0] for note in said["notes"]] == ["outputs", "outputs", "levels"] and
                [note[2] for note in said["notes"]] == [[(0, 0), (1, 0)]] * 3)


# Check the measured frequency against the tone written to this channel.
def check_channel_plays_its_tone(cases, name, want, hertz):
    cases.check("the %s channel is its tone of %.1f Hz (%.1f heard)" % (name, want, hertz),
                abs(hertz - want) < want * 0.01)


# Check the measured amplitude against the size of the encoded tone.
def check_channel_keeps_its_volume(cases, name, size, loud):
    cases.check("the %s channel is as loud as it was written: %.0f of 32768 (%.0f heard)" % (name, size * UNIT, loud),
                amplitude_matches(loud, size))


# Check that the largest step between samples fits a continuous tone.
def check_packets_join_without_a_break(cases, name, step, loud, want):
    cases.check("the %s channel has no break between its packets" % name,
                tone_step_fits(step, loud, want))


# Measure each recorded channel once for the frequency, volume and continuity checks.
def check_stereo_recording(cases, sound_file):
    left, right = channel(sound_file, 2, 0), channel(sound_file, 2, 1)
    cases.check("the sound plays through the last picture (%d frames played)" % len(left),
                len(left) == len(right) == PLAIN_COUNT * BLOCK)
    left_tone, right_tone = STEREO_TONES
    for name, samples, (coefficient, size) in (("left", left, left_tone), ("right", right, right_tone)):
        hertz, loud, step = tone(samples, SOUND_RATE)
        want = tone_frequency(coefficient)
        check_channel_plays_its_tone(cases, name, want, hertz)
        check_channel_keeps_its_volume(cases, name, size, loud)
        check_packets_join_without_a_break(cases, name, step, loud, want)


# Compare the first five squares with pure white, black, red, green and blue.
def check_color_bars_are_pure(cases, said):
    bars = [tuple(int(p[k:k + 2], 16) for k in (0, 2, 4)) for p in said["pictures"][0]["pixels"][:5]] \
        if said["pictures"] else []
    cases.check("white, black, red, green and blue of the films' range come out pure (%s)" % bars,
                len(bars) == len(PURE) == 5 and all(len(want) == 3 and all(abs(a - b) <= 3 for a, b in zip(got, want))
                                                    for got, want in zip(bars, PURE)))


# Use the first run for the record, stream, recorded samples and color bars.
def check_plain_film(cases, plain, sound_file):
    said = cases.play(plain, "samples=1", "played=%s" % sound_file)
    check_every_picture_keeps_time_with_sound(cases, said)
    check_repeated_plays_match(cases, plain)
    check_host_clock_never_shows_a_picture_early(cases, plain)

    device = said.get("device", {})
    check_record_describes_the_film(cases, said)
    check_one_stream_receives_all_stereo_sound(cases, device)
    check_stream_waits_for_the_clock_and_closes(cases, device)
    check_stereo_levels_reach_the_device(cases, said)
    check_stereo_recording(cases, sound_file)
    check_color_bars_are_pure(cases, said)


# ---- the game's levels ----

# Check the four speaker outputs and the rear level in hundredths of a decibel.
def check_rear_speakers_play_at_the_lower_level(cases, plain):
    said = cases.play(plain, "surround=1")
    notes = [(operation, speakers) for operation, _, speakers in said["notes"][-2:]]
    cases.check("the game's 0x5472 puts both rear speakers 6.01 dB below the front pair",
                notes == [("outputs", [(0, 0), (1, 0), (4, 0), (5, 0)]),
                          ("levels", [(0, 0), (1, 0), (4, -601), (5, -601)])])


# Check the level and sound position of each step of the fade.
# The gain drops by one eighth of full volume at each step.
# The expected levels are in hundredths of a decibel. Silence is -10000.
def check_fade_reaches_the_device_in_eight_steps(cases, plain):
    said = cases.play(plain, "fade=10")
    steps = [note for note in said["notes"] if note[0] == "levels"][1:]
    wanted = [-193, -416, -680, -1002, -1418, -2005, -3007, -10000]
    cases.check("a fade in eight steps while the film plays reaches the device step by step, each later in the sound",
                [note[2] for note in steps] == [[(0, level), (1, level)] for level in wanted] and
                all(a[1] < b[1] for a, b in zip(steps, steps[1:])) and
                not find_playback_problems(said, PLAIN_COUNT, squares=False))


# ---- how pictures follow the sound ----

# Check that no picture is skipped and later pictures follow the slower device.
def check_half_speed_sound_doubles_playing_time(cases, plain):
    said = cases.play(plain, "speed=0.5", "samples=1")
    problems = find_playback_problems(said, PLAIN_COUNT)
    if not problems:
        if len(said["pictures"]) != PLAIN_COUNT:
            problems.append("pictures were passed over though the sound was slow")
        problems += within("the sound ahead of the pictures", timing(said)[1], -PACKET - SLACK - 0.001, WAIT)
        problems += within("the film's length", [float(said["end"]["seconds"])],
                           2 * (PLAIN_LENGTH - PACKET - SLACK) - 0.001, 2 * PLAIN_LENGTH + WAIT)
    cases.judged("a device that plays at half the rate has the pictures wait for it: the film takes twice as long",
                 problems)


# Check that the film runs a quarter faster when the device does.
def check_pictures_keep_up_with_faster_sound(cases, plain):
    said = cases.play(plain, "speed=1.25", "samples=1")
    problems = find_playback_problems(said, PLAIN_COUNT)
    if not problems:
        # The film follows completed packets, so a picture can wait up to one packet for its sound.
        problems += within("the sound ahead of the pictures", timing(said)[1], -PACKET - 0.001, PACKET + WAIT)
        problems += within("the film's length", [float(said["end"]["seconds"])], PLAIN_LENGTH / 1.25 - WAIT,
                           (PLAIN_LENGTH + PACKET) / 1.25 + WAIT)
    cases.judged("a device that plays a quarter too fast has the pictures keep up with it",
                 problems)


# Compare picture times and holds with the delay before the sound is heard.
# later lists (first picture affected, total delay in seconds).
# stays lists (picture held, extra seconds on screen).
def find_delay_problems(said, later, stays):
    problems = find_playback_problems(said, PLAIN_COUNT)
    if problems:
        return problems
    problems += within("the film's length", [float(said["end"]["seconds"])], PLAIN_LENGTH + later[-1][1],
                       PLAIN_LENGTH + later[-1][1] + WAIT)
    for (first_picture, late), last_picture in zip(later, [first for first, _ in later[1:]] + [PLAIN_COUNT + 1]):
        group = [p for p in said["pictures"] if first_picture <= int(p["number"]) < last_picture]
        display, sound = picture_timing(group, late, sound_until=PLAIN_COUNT * BLOCK / SOUND_RATE)
        problems += within("pictures from %d on behind their time" % first_picture, display, 0, WAIT)
        problems += within("the sound ahead of the pictures from %d on" % first_picture, sound, -PACKET - 0.001, WAIT)
    at = [float(p["at"]) for p in said["pictures"]]
    up = [b - a - PERIOD for a, b in zip(at, at[1:])]
    uneven = [(i + 1, round(d, 2)) for i, d in enumerate(up) if abs(d) > WAIT]
    if len(said["pictures"]) != PLAIN_COUNT or uneven != stays:
        problems.append("%d pictures; up longer or shorter than the others: %s" % (len(said["pictures"]), uneven))
    return problems


# Check that the first picture stays up for the initial output delay.
def check_pictures_wait_for_audible_sound(cases, plain):
    said = cases.play(plain, "behind=250", "samples=1")
    cases.judged("a sound that is heard 0.25 s after the device took it: each picture comes when its sound is heard",
                 find_delay_problems(said, [(2, 0.25)], [(1, 0.25)]))


# Check that a longer output delay holds just the picture at the change.
def check_device_change_holds_one_picture(cases, plain):
    said = cases.play(plain, "behind=100:20:300", "samples=1")
    cases.judged("a device that is changed for one 0.2 s later in the middle: one picture stays that long, "
                 "none comes twice",
                 find_delay_problems(said, [(2, 0.1), (21, 0.3)], [(1, 0.1), (20, 0.2)]))


# Subtract the sleep after the given picture from all later times in place.
def subtract_sleep(said, after, seconds):
    for picture in said["pictures"]:
        if int(picture["number"]) > after:
            picture["at"] = float(picture["at"]) - seconds
    if "end" in said:
        said["end"]["seconds"] = float(said["end"]["seconds"]) - seconds
    return said


# Check that the film resumes with the same output delay after ten minutes asleep.
def check_sound_and_pictures_resume_in_step(cases, plain):
    said = cases.play(plain, "behind=100", "asleep=20:600000", "samples=1")
    cases.judged("a PC that sleeps ten minutes in the middle: the film goes on where it was, in step with its sound",
                 find_delay_problems(subtract_sleep(said, 20, 600), [(2, 0.1)], [(1, 0.1)]))


# Check when the clock takes over from a stalled device and what the player reports.
def check_stalled_device_holds_the_film_one_second(cases, plain):
    said = cases.play(plain, "speed=0", "samples=1")
    problems = find_playback_problems(said, PLAIN_COUNT)
    if not problems:
        # The picture clock stops after one packet plus SLACK until the device has stalled for a second.
        problems += within("the film's length", [float(said["end"]["seconds"])],
                           PLAIN_LENGTH + 1 - PACKET - SLACK - 0.001, PLAIN_LENGTH + 1 - PACKET - SLACK + WAIT)
        if "the sound device takes none of its sound" not in said["errors"]:
            problems.append("no line says that the device takes no sound")
    cases.judged("a device that takes no sound holds the film a second and no longer: it ends by the clock alone",
                 problems)


def check_device_stops_on_last_picture(cases, plain):
    said = cases.play(plain, "stall=%d" % PLAIN_COUNT)
    problems = find_playback_problems(said, PLAIN_COUNT, squares=False)
    if not problems:
        last = said["pictures"][-1]
        held = float(said["end"]["seconds"]) - float(last["at"])
        problems += within("time on the last picture", [held], 1 - PACKET, 1 + PERIOD)
        if "the sound device takes none of its sound" not in said["errors"] or not finished_cleanly(said):
            problems.append("the player did not report the stall and close cleanly")
    cases.judged("a device that stops on the last picture cannot hold the film open", problems)


# Check that slow drawing skips pictures while the sound plays at its own rate.
def check_slow_machine_skips_pictures_and_keeps_sound(cases, plain):
    said = cases.play(plain, "pass=120", "samples=1")
    problems = find_playback_problems(said, PLAIN_COUNT)
    if not problems:
        shown, passed = len(said["pictures"]), int(said["end"]["passed"])
        step = 0.120
        if shown > PLAIN_LENGTH / step + 4 or passed < shown // 2:
            problems.append("steps of 120 ms: %d pictures shown, %d steps passed some over" % (shown, passed))
        # A step begins with the picture due then, and the last picture has a step of its own.
        problems += within("the sound ahead of the pictures", timing(said)[1], -PACKET - 0.001, PERIOD + 0.005)
        problems += within("the film's length", [float(said["end"]["seconds"])], PLAIN_LENGTH,
                           PLAIN_LENGTH + 3 * step + PERIOD)
        if said["device"]["played"] != str(PLAIN_COUNT * BLOCK):
            problems.append("the sound fell behind the clock: %s frames played" % said["device"]["played"])
    cases.judged("a machine too slow for every picture passes pictures over and keeps the sound at its rate",
                 problems)


# ---- closing, looping and returning memory ----

def check_last_picture_keeps_its_time(cases):
    """At 30 pictures a second the last picture appears at 89/30 s and stays until 3 s."""
    pictures, packets = stereo_frames(90)
    # Keep exactly three seconds of sound. The last packet starts with its decoded byte count.
    whole, tail = divmod(3 * SOUND_RATE, BLOCK)
    last = struct.pack("<I", tail * STEREO_FRAME_BYTES) + packets[whole][4:]
    track = packets[:whole] + [last] + [None] * (90 - whole - 1)
    path = cases.write("three-seconds.film", film(pictures, track, channels=2, rate=(30, 1)))
    said = cases.play(path)
    problems = find_playback_problems(said, 90, squares=False)
    if not problems:
        problems += within("last picture", [float(said["pictures"][-1]["at"])], 89 / 30, 89 / 30 + WAIT)
        problems += within("end of film", [float(said["end"]["seconds"])], 3, 3 + WAIT)
        if int(said["device"]["played"]) != 3 * SOUND_RATE:
            problems.append("the device played %s sound frames" % said["device"]["played"])
    cases.judged("90 pictures at 30 a second play for three seconds with sound", problems)

    # With a longer track, count only whole device packets that fit in three seconds.
    longer = cases.write("extra-sound.film", film(pictures, packets, channels=2, rate=(30, 1)))
    said = cases.play(longer)
    cases.check("a longer sound track cannot keep the last picture on screen",
                finished_cleanly(said) and 3 <= float(said["end"]["seconds"]) <= 3 + WAIT and
                3 - PACKET <= int(said["device"]["played"]) / SOUND_RATE <= 3)


# Return whether the fixture finished with no open stream or game memory held.
def finished_cleanly(said):
    return said["done"] and not said["status"] and said.get("device", {}).get("open") == "0" and \
        said.get("memory", {}).get("held") == "0"


def same_holdings(said, resource):
    before = said["holds"].get("before", {}).get(resource)
    return before is not None and before == said["holds"].get("after", {}).get(resource)


# Check what the game still holds when the film closes at the requested picture count or ends sooner.
def check_closing_releases_stream_memory_and_thread(cases, plain, at):
    said = cases.play(plain, "skip=%d" % at, "memory=1", "clock=host")
    cases.check("closed by the game at picture %d: stream given back, memory given back, the sound's thread gone" % at,
                finished_cleanly(said) and said.get("device", {}).get("releases") == "1" and
                same_holdings(said, "threads") and
                0 < len(said["pictures"]) <= at and
                (len(said["pictures"]) == at or said["end"]["last"] == str(PLAIN_COUNT)))


# Check that the second play starts at picture one and uses the same sound stream.
def check_loop_restarts_pictures_and_sound(cases, plain):
    said = cases.play(plain, "loop=1", "samples=1")
    again = said["pictures"][said["rounds"][0]:] if said["rounds"] else []
    cases.check("a game that goes on past the last picture gets the film from its first picture again, sound and all",
                said["done"] and [int(p["number"]) for p in again] == list(range(1, PLAIN_COUNT + 1)) and
                all(p["pixels"] == scene_pixels(int(p["number"]) - 1) for p in again) and
                PLAIN_LENGTH <= float(again[0]["at"]) <= PLAIN_LENGTH + WAIT and
                2 * PLAIN_LENGTH <= float(said["end"]["seconds"]) <= 2 * (PLAIN_LENGTH + WAIT) and
                said["device"]["played"] == str(2 * PLAIN_COUNT * BLOCK) and said["device"]["streams"] == "1")


# Check that the player uses both game memory calls and returns both allocations.
def check_film_returns_all_game_memory(cases, plain):
    said = cases.play(plain, "memory=1")
    memory = said.get("memory", {})
    cases.check("with the game's two memory calls set, the film's memory comes from them and all goes back (%s)"
                % memory,
                not find_playback_problems(said, PLAIN_COUNT, squares=False) and
                memory.get("taken") == "2" and memory.get("given") == "2" and memory.get("held") == "0" and
                int(memory.get("most", 0)) > PLAIN_COUNT * 4 and
                said["holds"]["open"]["files"] == said["holds"]["before"]["files"] + 2)


# Check that a refused allocation stops the open, reports it once and frees earlier allocations.
def check_refused_allocation_leaves_nothing_open(cases, plain, refuse):
    said = cases.play(plain, "memory=1", "refuse=%d" % refuse)
    memory = said.get("memory", {})
    cases.check("the game refuses the film's memory at call %d: no film, one line, nothing kept" % refuse,
                said.get("open") == "no" and said["done"] and memory.get("held") == "0" and
                memory.get("given") == str(refuse - 1) and
                said["errors"].count("the game has no memory for it") == 1 and
                said.get("device", {}).get("open") == "0")


# Compare files, threads and memory after the first play and fifty more.
def check_repeated_plays_release_resources(cases, plain):
    # The C library counts the freed blocks in its threads' caches as in use, and how many those are is chance.
    # Turn those caches off before comparing heap usage.
    said = cases.play(plain, "repeat=51", "speed=-1", "skip=6", "quiet=1", "memory=1", "clock=host",
                      environment={"GLIBC_TUNABLES": "glibc.malloc.tcache_count=0"})
    before, after = said["holds"].get("before", {}), said["holds"].get("after", {})
    cases.check("opened and closed fifty times: no file, no thread and no memory more than after the first (%s, %s)"
                % (before, after),
                said["done"] and before and after and after["files"] == before["files"] and
                after["threads"] == before["threads"] and after["heap"] <= before["heap"] and
                after["resident_kb"] - before["resident_kb"] <= 1024 and said["device"]["streams"] == "51" and
                said["device"]["releases"] == "51" and
                said["memory"]["taken"] == "102" and said["memory"]["held"] == "0")


# ---- playback without sound ----

# Check that the clock sets the pace and the player uses no sound stream or outputs.
def find_silent_playback_problems(said):
    problems = find_playback_problems(said, PLAIN_COUNT)
    if problems:
        return problems
    problems += within("pictures behind their time", timing(said)[0], 0, WAIT)
    problems += within("the film's length", [float(said["end"]["seconds"])], PLAIN_LENGTH, PLAIN_LENGTH + WAIT)
    if said.get("device", {}).get("streams") != "0" or said.get("outputs") != "0" or said.get("levels") != "0":
        problems.append("a stream was made, or the outputs were taken")
    return problems


def check_film_keeps_time_without_a_device(cases, plain):
    said = cases.play(plain, "device=0", "samples=1")
    cases.judged("a game without a sound device sees the film silent, at its rate by the clock",
                 find_silent_playback_problems(said))
    cases.check("and one line says that there is no device",
                said["errors"].count("the game has no sound device for it: the film is silent") == 1)


# Check that the opener's own address does not matter. An app's link puts a function in front of it.
def check_opener_behind_another_function_has_sound(cases, plain):
    said = cases.play(plain, "front=1", "samples=1")
    device = said.get("device", {})
    cases.check("the game's opener behind another function, as in an app: the film has all of its sound, and no line says "
                "that it is silent",
                not find_playback_problems(said, PLAIN_COUNT) and device.get("streams") == "1" and
                device.get("frames") == str(PLAIN_COUNT * BLOCK) and "silent" not in said["errors"])


# Check that playback without a device resumes where it left off.
def check_silent_playback_resumes_after_sleep(cases, plain):
    said = cases.play(plain, "device=0", "asleep=20:600000", "samples=1")
    cases.judged("a silent film through a sleep of ten minutes: it goes on where it was",
                 find_silent_playback_problems(subtract_sleep(said, 20, 600)))


# Check that the clock keeps time through sleep with sound output disabled.
def check_disabled_output_leaves_the_clock_in_charge(cases, plain):
    said = cases.play(plain, "output=0", "asleep=20:600000", "samples=1")
    cases.judged("a sound device with output off leaves the film on its own clock through a sleep",
                 find_silent_playback_problems(subtract_sleep(said, 20, 600)))


# Check that refusal of a stream leaves the film playing at its own rate.
def check_refused_stream_leaves_film_silent(cases, said):
    cases.judged("a device that takes no stream leaves the film silent, at its rate",
                 find_silent_playback_problems(said))


def check_stream_refusal_is_reported_once(cases, said):
    cases.check("and one line says so", said["errors"].count("the sound device does not take its sound") == 1)


# Check both playback and the diagnostic from the same failed attempt to create a stream.
def check_stream_refusal(cases, plain):
    said = cases.play(plain, "nocreate=1", "samples=1")
    check_refused_stream_leaves_film_silent(cases, said)
    check_stream_refusal_is_reported_once(cases, said)


# Check that a refused first packet ends the sound and lets the pictures continue.
# The stream is released when the film closes.
def check_refused_packet_stops_only_sound(cases, plain):
    said = cases.play(plain, "refusefirst=1", "memory=1", "samples=1")
    device = said.get("device", {})
    cases.check("refusing the first decoded packet ends the sound and leaves the film running",
                not find_playback_problems(said, PLAIN_COUNT) and device.get("refused") == "1" and
                device.get("packets") == "0" and
                device.get("open") == "0" and said.get("memory", {}).get("held") == "0")


# ---- the picture's place ----

# Return true if there are six pictures and each has the expected sample colors,
# the checksum from the film-sized surface and intact surrounding bytes.
def pictures_match_surface(said, whole_pictures):
    return len(said["pictures"]) == 6 and all(
        p["number"] == str(i + 1) and p["kept"] == "1" and p["pixels"] == scene_pixels(i) and
        p["sum"] == whole_pictures.get(p["number"]) for i, p in enumerate(said["pictures"]))


# Compare the moved pictures with the originals by checksum and sample colors.
# Check that the bytes outside each picture stay intact.
def check_offset_picture_fits_wider_surface(cases, plain, whole_pictures):
    said = cases.play(plain, "samples=1", "pitch=400", "x=5", "y=3", "rows=60", "skip=6")
    cases.check("a wider surface, the film at column 5 and row 3: every pixel in its place, nothing beside it",
                pictures_match_surface(said, whole_pictures))


def check_small_surface_clips_the_picture(cases, plain):
    said = cases.play(plain, "samples=1", "pitch=128", "x=-8", "y=-8", "rows=20", "skip=6")

    def clipped(i):
        return [p if index % 4 < 2 and index // 4 < 2 else "-" for index, p in enumerate(scene_pixels(i))]

    cases.check("a surface smaller than the film, the film's corner outside it: only what fits is written",
                len(said["pictures"]) == 6 and all(p["kept"] == "1" and p["pixels"] == clipped(i)
                                                   for i, p in enumerate(said["pictures"])))


def check_negative_pitch_writes_rows_upwards(cases, plain, whole_pictures):
    said = cases.play(plain, "samples=1", "pitch=-256", "skip=6")
    cases.check("rows that run upwards in memory (a pitch below zero) are written upwards",
                pictures_match_surface(said, whole_pictures))


# Use the first six pictures on a film-sized surface as the reference for other layouts.
def check_picture_placement(cases, plain):
    whole_pictures = {p["number"]: p["sum"] for p in cases.play(plain, "samples=1", "skip=6")["pictures"]}
    check_offset_picture_fits_wider_surface(cases, plain, whole_pictures)
    check_small_surface_clips_the_picture(cases, plain)
    check_negative_pitch_writes_rows_upwards(cases, plain, whole_pictures)


# ---- other shapes of film ----

# Check the colors and rate of a silent 40 by 24 film.
def check_silent_film_plays_at_twelve_pictures_a_second(cases):
    luma = [[(FILL, 50 + 10 * bx + 30 * by) for bx in range(5)] for by in range(3)]
    u = [[(FILL, 100 + 10 * bx) for bx in range(3)] for _ in range(2)]
    v = [[(FILL, 150 - 10 * bx) for bx in range(3)] for _ in range(2)]
    odd = cases.write("odd.film", film([picture(luma, u, v, 40)] * 3, width=40, height=24, rate=(12, 1)))
    said = cases.play(odd, "samples=1")
    want = ["%02x%02x%02x" % rgb(90, 100, 150), "%02x%02x%02x" % rgb(110, 110, 140)]
    cases.check("a film without sound, 40 by 24: its pictures at twelve a second by the clock",
                said["done"] and [p["number"] for p in said["pictures"]] == ["1", "2", "3"] and
                all(p["pixels"] == want and p["kept"] == "1" and i / 12 <= float(p["at"]) <= i / 12 + WAIT
                    for i, p in enumerate(said["pictures"])) and
                said["device"]["streams"] == "0" and
                not within("its length", [float(said["end"]["seconds"])], 3 / 12, 3 / 12 + WAIT))


# Check gray and red in a film that uses the whole byte for brightness.
def check_newest_revision_uses_full_brightness_range(cases):
    newest = cases.write("newest.film", film([one_color(128, 128, 128), one_color(76, 85, 255)] * 2, width=16,
                                             height=16, rate=(30, 1), revision=b"k"))
    said = cases.play(newest, "samples=1")
    cases.check("the newest revision's film uses all of a byte for brightness: gray stays 128, red is pure",
                said["done"] and [p["pixels"] for p in said["pictures"]] == [["808080"], ["fe0000"]] * 2)


# Check that two sound blocks every other frame give one uninterrupted mono tone.
def check_alternate_mono_packets_give_a_continuous_tone(cases, sound_file):
    coefficient, size = MONO_TONE
    mono_packets = [sound_packet([[MONO_TONE]] * 2) if i % 2 == 0 else None for i in range(24)]
    mono = cases.write("mono.film", film([scene_picture(i) for i in range(24)], mono_packets, channels=1))
    said = cases.play(mono, "played=%s" % sound_file)
    hertz, loud, step = tone(channel(sound_file, 1, 0), SOUND_RATE) if sound_file.exists() else (0, 0, 0)
    cases.check("one channel, two blocks in every second frame and none between: the tone whole (%.1f Hz, %.0f)"
                % (hertz, loud),
                not find_playback_problems(said, 24, squares=False) and said["device"]["channels"] == "1" and
                said["device"]["frames"] == str(24 * BLOCK) and abs(hertz - tone_frequency(coefficient)) < 4 and
                amplitude_matches(loud, size) and
                tone_step_fits(step, loud, hertz))


# ---- damaged and cut films end the film, never the program ----

# Check that a damaged film fails to open with just the expected line.
def check_film_is_refused(cases, label, data, line):
    said = cases.play(cases.write("bad.film", data), "memory=1")
    cases.check("%s: not opened, one line (%s)" % (label, line),
                said.get("open") == "no" and finished_cleanly(said) and said["errors"].count(line) == 1 and
                said["errors"].count("\n") == 1)


# Check the two lines the player gives when the file is missing.
def check_missing_film_explains_the_loading_screen(cases):
    said = cases.play(cases.films / "none.film", "memory=1")
    cases.check("a film that is not there: not opened, one line, and one that says what a start looks like then",
                said.get("open") == "no" and finished_cleanly(said) and
                said["errors"].count("the file is not there") == 1 and
                said["errors"].count("film: with no film to show, each start has the game's loading screen ") == 1 and
                said["errors"].count("\n") == 2)


# Check that a frame just under 2 GB is refused before playback.
def check_oversized_picture_is_refused(cases):
    # Two padded frame buffers would overflow a 32-bit size.
    # Extend the file without writing the frame.
    longest = 0x7fffffff
    huge = cases.write("huge.film", film([b""])[:HEADER_BYTES] +
                       struct.pack("<II", first_frame_offset(b"i", 0, 1), longest & ~KEY_FRAME))
    os.truncate(huge, longest)
    said = cases.play(huge, "memory=1")
    cases.check("a picture of 2 GB: not opened, one line",
                said.get("open") == "no" and finished_cleanly(said) and
                said["errors"].count("larger than any can be") == 1 and
                said["errors"].count("\n") == 1)


# Keep the first eight bytes and replace the rest of the film with repeatable noise.
def check_noise_is_refused(cases, whole_bytes):
    seed, noise = 12345, bytearray()
    for _ in range(4096):
        seed = (seed * 1103515245 + 12345) & 0x7fffffff
        noise.append(seed >> 16 & 255)
    check_film_is_refused(cases, "a film's first bytes and then noise", whole_bytes[:8] + bytes(noise),
                          "its header does not fit it")


# Try missing files, broken headers and picture lists that cannot describe a playable film.
def check_unreadable_films(cases, whole_bytes):
    index_end = first_frame_offset(b"i", 1, PLAIN_COUNT)
    check_missing_film_explains_the_loading_screen(cases)

    unknown_format = "not a film of a kind the port plays"
    check_film_is_refused(cases, "an empty file", b"", unknown_format)
    check_film_is_refused(cases, "a file cut inside its header", whole_bytes[:20], unknown_format)
    check_film_is_refused(cases, "another kind of file", b"KB2g" + whole_bytes[4:], unknown_format)
    check_film_is_refused(cases, "a revision the port does not know", b"BIKz" + whole_bytes[4:], unknown_format)

    bad_header = "its header does not fit it"
    check_film_is_refused(cases, "a file cut inside its list of pictures", whole_bytes[:index_end - 40], bad_header)
    check_film_is_refused(cases, "a file cut before its first picture", whole_bytes[:index_end + 2],
                          "cut off before its first picture")
    for label, field, value in (
            ("no pictures", FRAME_COUNT, 0),
            ("too many pictures", FRAME_COUNT, 2000000),
            ("no width", WIDTH, 0),
            ("a width past the decoder's", WIDTH, 9000),
            ("no height", HEIGHT, 0),
            ("no rate", FRAME_RATE, 0),
            ("a rate of thousands a second", FRAME_RATE, 4000000),
            ("no rate's divisor", RATE_DIVISOR, 0),
            ("more sound tracks than a film has", TRACK_COUNT, 1000)):
        check_film_is_refused(cases, "a header with " + label, plain_film(head=((field, value),)), bad_header)

    check_film_is_refused(cases, "a list of pictures that goes backwards",
                          plain_film(places=lambda where: where[:10] + [where[9] - 4] + where[11:]),
                          "its list of pictures is out of order")
    check_film_is_refused(cases, "a list of pictures that begins inside the header",
                          plain_film(places=lambda where: [41] + where[1:]), "its list of pictures is out of order")
    check_oversized_picture_is_refused(cases)
    check_noise_is_refused(cases, whole_bytes)


# Check the pictures up to the damage, the last good picture and the reason playback stopped.
def check_play_stops_at_damage(cases, label, data, last, line):
    said = cases.play(cases.write("bad.film", data), "memory=1", "samples=1")
    numbers = [int(p["number"]) for p in said["pictures"]]
    good = [p for p in said["pictures"] if p["copied"] == "1"]
    right = [int(p["number"]) for p in good] == list(range(1, last + 1)) and all(
        p["pixels"] == scene_pixels(i) for i, p in enumerate(good))
    reach = max([int(p["number"]) for p in good] or [0])
    cases.check("%s: the film ends there (after picture %d of %d), the pictures before it right, one line"
                % (label, reach, last),
                said.get("open") == "yes" and finished_cleanly(said) and said["errors"].count(line) == 1 and
                said["errors"].count("\n") == 1 and said.get("end", {}).get("finished") == "1" and
                said["end"]["number"] == str(PLAIN_COUNT) and reach == last and right and
                numbers == sorted(numbers) and all(p["kept"] == "1" for p in said["pictures"]))
    return said


def check_broken_first_picture_leaves_black(cases, said):
    cases.check("and what the game's surface then gets is black, not what happened to be in memory",
                bool(said["pictures"]) and set(said["pictures"][0]["pixels"]) == {"000000"})


# Check the total sound frame count and that the middle of the undecodable packet is silent on both channels.
def check_refused_packet_plays_as_silence(cases, frames, packets, sound_file):
    refused_sound = packets[:20] + [struct.pack("<I", BLOCK * STEREO_FRAME_BYTES) + b"\0" * 4] + packets[21:]
    said = cases.play(cases.write("bad.film", film(frames, refused_sound, channels=2)), "played=%s" % sound_file)
    quiet = sound_file.read_bytes()[(20 * BLOCK + 256) * STEREO_FRAME_BYTES:(21 * BLOCK - 256) * STEREO_FRAME_BYTES]
    cases.check("a sound packet the decoder refuses: the film plays on, with silence as long as the packet says",
                not find_playback_problems(said, PLAIN_COUNT, squares=False) and
                said["device"]["frames"] == str(PLAIN_COUNT * BLOCK) and
                quiet == bytes((BLOCK - 512) * STEREO_FRAME_BYTES))


def check_bad_packet_length_preserves_frame_count(cases, frames, packets):
    # Claim 1 GB of decoded sound but keep the packet data intact.
    # The player uses the previous packet's decoded length when the claim exceeds two seconds.
    endless = packets[:20] + [struct.pack("<I", 1 << 30) + packets[20][4:]] + packets[21:]
    said = cases.play(cases.write("bad.film", film(frames, endless, channels=2)))
    cases.check("an invalid sound packet length leaves playback and the total sound frame count intact",
                not find_playback_problems(said, PLAIN_COUNT, squares=False) and
                said["device"]["frames"] == str(PLAIN_COUNT * BLOCK))


# Damage pictures and sound packets in copies of the same sequence of frames.
def check_damaged_frames(cases, whole_bytes, sound_file):
    frames, packets = stereo_frames(PLAIN_COUNT)

    cut = whole_bytes[:len(whole_bytes) * 6 // 10]
    index = frame_index_offset(b"i", 1)
    places = [p & ~KEY_FRAME for p in struct.unpack_from("<%dI" % (PLAIN_COUNT + 1), whole_bytes, index)]
    check_play_stops_at_damage(cases, "a file ending inside the last sound packet",
                               whole_bytes[:places[-2] + 8], PLAIN_COUNT - 1, "the file is cut off: the film ends early")
    check_play_stops_at_damage(cases, "a file cut at six tenths", cut, sum(1 for p in places[1:] if p <= len(cut)),
                               "the file is cut off: the film ends early")

    damaged = "the file is damaged: the film ends early"
    stub = b"\0" * 8
    check_play_stops_at_damage(cases, "a picture that is only a few bytes",
                               film(frames[:20] + [stub] + frames[21:], packets, channels=2), 20, damaged)
    broken = whole_bytes[:places[20]] + struct.pack("<I", 0x7fffffff) + whole_bytes[places[20] + 4:]
    check_play_stops_at_damage(cases, "a sound packet that says it is longer than its frame", broken, 20, damaged)
    said = check_play_stops_at_damage(cases, "a first picture that is only a few bytes",
                                      film([stub] + frames[1:], packets, channels=2), 0, damaged)
    check_broken_first_picture_leaves_black(cases, said)
    check_refused_packet_plays_as_silence(cases, frames, packets, sound_file)
    check_bad_packet_length_preserves_frame_count(cases, frames, packets)


# ---- the buttons that end a film ----

# Check the two notifications for the start and close of the film.
# At the start the runtime clears queued presses. A button still held stays down.
def check_runtime_sees_film_start_and_close(cases, said):
    cases.check("the runtime is told as a film begins and as it is closed, so that a press from before it is none",
                said["film_notifications"] == [1, 0])


# Check that one line reports an early close, the total picture count and the buttons held at close.
def check_early_close_reports_picture_and_buttons(cases, said):
    cases.check("a film the game closes before its end: one line says at which picture, and which buttons were down",
                said["errors"].count("\n") == 1 and f"the game closed it at picture 4 of {PLAIN_COUNT}, " in said["errors"] and
                said["errors"].endswith("buttons down: gamepad 1: a (255)\n"))


# Check that a film played to the end closes without a diagnostic.
def check_normal_end_reports_no_buttons(cases, plain):
    said = cases.play(plain, "speed=-1")
    cases.check("and none about a film that played to its end", not find_playback_problems(said, PLAIN_COUNT, squares=False)
                and not said["errors"])


# Check the notifications and message for a skipped film and the absence of messages for one that plays to the end.
def check_film_close_messages(cases, plain):
    said = cases.play(plain, "skip=3")
    cases.check("a button after picture three closes the film as soon as picture four is due",
                finished_cleanly(said) and said["end"]["finished"] == "0" and
                3 * PERIOD <= float(said["end"]["seconds"]) <= 3 * PERIOD + WAIT and
                int(said["device"]["thrown"]) > 0)
    check_runtime_sees_film_start_and_close(cases, said)
    check_early_close_reports_picture_and_buttons(cases, said)
    check_normal_end_reports_no_buttons(cases, plain)


# ---- finding the decoder ----

# Check the order and names of the local and system decoder libraries requested.
def check_decoder_search_starts_beside_program(cases, plain):
    here = str(Path(cases.binary).resolve().parent)
    said = cases.play(plain, "skip=3", environment={"LD_PRELOAD": cases.shim})
    asked = [line[6:] for line in said["errors"].splitlines() if line.startswith("asked ")]
    beside = [name for name in asked if name.startswith(here + "/")]
    system = [name for name in asked if "/" not in name]
    versions = [("63", "61"), ("62", "60"), ("61", "59"), ("60", "58"), ("59", "57"), ("58", "56"), ("58.134", "56.70")]
    cases.check("the decoder is looked for beside the program first, then in the system, and nowhere else (%d asked)"
                % len(asked),
                said.get("open") == "yes" and asked == beside + system and
                beside == ["%s/libavutil.so.%s" % (here, utility) for _, utility in versions] and
                0 < len(system) <= len(versions) and
                system == ["libavcodec.so.%s" % codec for codec, _ in versions[:len(system)]])


# Check that three failed opens give one installation hint and one loading screen message.
def check_missing_decoder_is_explained_once(cases, plain):
    said = cases.play(plain, "repeat=3", environment={"LD_PRELOAD": cases.shim, "PORT_TEST_FILM_NO_LIBRARY": "1"})
    lines = [line for line in said["errors"].splitlines() if line.startswith("film: ")]
    cases.check("without the decoder the film is skipped: one line says why and what to install, "
                "and one what a start looks like, once for three films",
                said.get("open") == "no" and said["done"] and len(lines) == 2 and
                lines[1].startswith("film: with no film to show, each start has the game's loading screen ") and
                lines[0].startswith("film: the game's films are skipped: the 32-bit libavcodec is not installed. "
                                    "Install ") and
                said.get("device", {}).get("streams") == "0")


def check_mac_hint_gives_install_command(cases, plain, mac):
    said = cases.play(plain, environment={"LD_PRELOAD": cases.shim, "PORT_TEST_FILM_NO_LIBRARY": "1"}, binary=mac)
    lines = [line for line in said["errors"].splitlines() if line.startswith("film: ")]
    cases.check("on a Mac the line says how to install the decoder there",
                said.get("open") == "no" and said["done"] and len(lines) == 2 and
                lines[0].endswith(": brew install ffmpeg"))


# ---- running the checks ----

def real_films(cases, drive):
    """Play each available film on the test clock and return a report for the test summary.
    Check every picture count and the film dimensions against the header.
    Expect one stereo track at 44100 Hz. Compare its length with the decoded
    sizes in its packets and with the duration of the pictures.
    If there are no films, return a message saying why the tests skip them."""
    folder = None
    if drive and Path(drive).is_dir():
        folder = next((entry for entry in sorted(Path(drive).iterdir()) if entry.name.lower() == "bink" and entry.is_dir()),
                      None)
    paths = sorted(entry for entry in folder.iterdir() if entry.is_file()) if folder else []
    if not paths:
        return "; the copy's own films: not played (HALO2_PORT_DRIVE_D names no copy that has them)"
    reports = []
    for number, path in enumerate(paths, 1):
        with path.open("rb") as stream:
            head = stream.read(HEADER_BYTES)
            words = HEADER_WORDS.unpack_from(head, 4)
            size, frames, tracks = words[SIZE_AFTER_PREFIX], words[FRAME_COUNT], words[TRACK_COUNT]
            width, height = words[WIDTH], words[HEIGHT]
            rate, divisor = words[FRAME_RATE], words[RATE_DIVISOR]
            stream.seek(frame_index_offset(head[3:4], tracks))
            index = stream.read((frames + 1) * INDEX_WORD_BYTES)
            places = [p & ~KEY_FRAME for p in struct.unpack("<%dI" % (frames + 1), index)]
            sound = 0
            for place in places[:-1] if tracks else ():
                stream.seek(place)
                packet, said_bytes = struct.unpack("<2I", stream.read(8))
                sound += said_bytes if packet >= 4 else 0
        said = cases.play(path, "quiet=1", show=False)
        end, device = said.get("end", {}), said.get("device", {})
        seconds = frames * divisor / rate
        sound_frames = sound // STEREO_FRAME_BYTES
        heard = int(device.get("frames", 0)) / SOUND_RATE
        cases.check("film %d plays to its end: all %d pictures of %d by %d, as its header says, and nothing on the standard error"
                    % (number, frames, width, height),
                    said.get("open") == "yes" and said["done"] and not said["errors"] and
                    said.get("record", {}).get("frames") == str(frames) and end.get("last") == str(frames) and
                    end.get("shown") == str(frames) and end.get("finished") == "1" and said["record"]["width"] == str(width) and
                    said["record"]["height"] == str(height) and size + 8 == path.stat().st_size)
        cases.check("film %d: its sound is as long as its packets say (%d frames) and as its pictures (%.3f s and %.3f s)"
                    % (number, sound_frames, heard, seconds),
                    tracks == 1 and device.get("frames") == str(sound_frames) and abs(heard - seconds) < BLOCK / SOUND_RATE
                    and device.get("rate") == str(SOUND_RATE) and device.get("channels") == "2")
        reports.append("film %d %d pictures, %.3f s, sound %.3f s, %.2f ms of the processor to decode a picture" % (
            number, frames, seconds, heard, float(end.get("decode_ms", 0))))
    return "; the copy's own films, each to its end: " + "; ".join(reports)


def whole_recording(data):
    return len(data) == PLAIN_COUNT * BLOCK * STEREO_FRAME_BYTES and any(data)


def check_film_in_a_disc_image(cases, plain, sound_file):
    """Play a film out of the image of a disc: it shows the same pictures and plays the same sound as from its own file, and
    the player sends the same start and end notifications to the runtime. A name missing from the image is reported.
    Another file follows the film in the image, with at least one unused sector between them."""
    disc = cases.films / "disc.iso"
    test_discs.make_image(disc, dict(test_discs.game_files(), **{"bink/plain.bik": plain, "bink/plain.bik2": b"\xff" * 9000}),
                          test_discs.WHOLE_DISC)
    cases.made.append(disc)
    said, sounds = [], []
    for path, settings in ((plain, {}), (disc / "bink" / "PLAIN.bik", {"HALO2_PORT_DRIVE_D": str(disc)}), (disc / "bink" / "none.bik", {
            "HALO2_PORT_DRIVE_D": str(disc)})):
        said.append(cases.play(path, "played=%s" % sound_file, "samples=1", environment=settings))
        sounds.append(sound_file.read_bytes() if sound_file.exists() else b"")
    own, inside, none = said
    cases.check("a film in the image of a disc plays as from its own file", own["done"] and len(own["pictures"]) == PLAIN_COUNT and
                [p["pixels"] for p in inside["pictures"]] == [p["pixels"] for p in own["pictures"]] and
                inside["film_notifications"] == own["film_notifications"] == [1, 0] and
                whole_recording(sounds[0]) and sounds[1] == sounds[0] and not inside["errors"])
    cases.check("a film that is not in the image is not there", none.get("open") == "no" and "the file is not there" in none["errors"])


# ---- a disk that goes away ----

# The disk goes after this picture, for so many looks of so many seconds. The sound queue holds 128 packets of
# 512 frames each, about 34 of the film's sound packets. Later in the film the feeder has read all its sound.
AWAY_AT, LOOKS, LOOK = 5, 30, 0.1
# More looks than any play here makes: the disk is not back before the film is closed.
NEVER_BACK = 100000
# How often the picture that stands is shown again before the game closes the film.
SHOWN_AGAIN = 5


def leave_out_standing_pictures(said):
    """Keep only the first of the pictures that a play shows several times in a row, as while the film stands still.
    Return how many were left out and the number of the first picture that stood, or 0."""
    kept, left_out, stood_at = [], 0, 0
    frozen_sound = None
    for picture in said["pictures"]:
        if kept and picture["number"] == kept[-1]["number"]:
            if any(picture[k] != kept[-1][k] for k in ("sum", "pixels", "kept")):
                raise RuntimeError("the picture changed while waiting for the disk")
            # A slow draw can advance the sound before the first failed read.
            if frozen_sound is not None and picture["sound"] != frozen_sound:
                raise RuntimeError("the sound advanced while waiting for the disk")
            frozen_sound = picture["sound"]
            left_out += 1
            stood_at = stood_at or int(picture["number"])
        else:
            kept.append(picture)
    said["pictures"] = kept
    return left_out, stood_at


def check_film_waits_for_its_disk(cases, plain, sound_file):
    """The film's disk goes away in the middle and comes back. The picture and the sound stand still meanwhile. After it the
    pictures go on in order to the last one, and the whole sound is that of a film that nobody disturbed."""
    for label, at, words in (("", AWAY_AT, ()), (", found gone by the sound's thread", AWAY_AT, ("soundfirst=1",)),
                             (", without a sound device", AWAY_AT, ("device=0",)), (", on a slow machine", 2, ("pass=120",))):
        cases.play(plain, "played=%s" % sound_file, *words)
        undisturbed = sound_file.read_bytes()
        said = cases.play(plain, "samples=1", "memory=1", "played=%s" % sound_file, "away=%d:%d" % (at, LOOKS), *words)
        again, stood_at = leave_out_standing_pictures(said)
        subtract_sleep(said, stood_at, LOOKS * LOOK)
        problems = find_playback_problems(said, PLAIN_COUNT)
        if not LOOKS <= again <= LOOKS + 1:
            problems.append("the picture was shown again %d times" % again)
        if not finished_cleanly(said) or "ends early" in said["errors"] or said["disk"] != {"returns": "1", "answers": "1", "left": "0"}:
            problems.append("ended with %s, %s" % (said.get("disk"), said["errors"].strip()))
        complete = not undisturbed if "device=0" in words else whole_recording(undisturbed)
        if not complete or sound_file.read_bytes() != undisturbed:
            problems.append("the sound is not that of the whole film")
        if not words:
            late, ahead = timing(said)
            problems += within("pictures behind their time", late, -0.001, WAIT + PACKET + SLACK)
            problems += within("the sound ahead of the pictures", ahead, -PACKET - SLACK - 0.001, WAIT + PACKET)
        cases.judged("the film's disk goes away and comes back: the film stands still and then goes on%s" % label, problems)


def check_film_waits_as_it_opens(cases, plain):
    said = cases.play(plain, "samples=1", "away=0:%d" % LOOKS)
    problems = find_playback_problems(said, PLAIN_COUNT) + ([said["errors"]] if said["errors"] else [])
    if said.get("disk") != {"returns": "1", "answers": "1", "left": "0"}:
        problems.append("the disk did not return once")
    cases.judged("the disk is away as the film opens: it opens once the disk is back", problems)
    said = cases.play(plain, "away=0:%d" % LOOKS, "staysaway=1")
    cases.check("and not at all if the file is given up", said.get("open") == "no" and said["done"] and
                same_holdings(said, "files"))


def check_film_ends_without_its_disk(cases, plain):
    """A film whose file is given up ends early, once, and is not called damaged. So does one whose disk is back with a part
    that cannot be read."""
    line = "the file can no longer be read: the film ends early"
    place = plain.stat().st_size * 3 // 4
    for label, words in (("the disk stays away", ("staysaway=1",)), ("the disk is back with a bad part", ("badfrom=%d" % place,))):
        said = cases.play(plain, "memory=1", "away=%d:%d" % (AWAY_AT, 10), *words)
        cases.check("%s: the film ends early, and one line says why" % label,
                    finished_cleanly(said) and said.get("end", {}).get("finished") == "1" and
                    0 < int(said["end"]["last"]) < PLAIN_COUNT and
                    said["errors"].count(line) == 1 and "damaged" not in said["errors"] and "cut off" not in said["errors"])


def check_other_disk_ends_the_film(cases, plain):
    """Check that the film ends early and reports it once when another disk takes its place.
    The player still uses the original frame index. One replacement contains random bytes
    and has the original length. The other contains only the first eighth of the film."""
    size = plain.stat().st_size
    noise, beginning = random.Random(1).randbytes(size), plain.read_bytes()[:size // 8]
    for label, content in (("of the same length", noise), ("that is shorter", beginning)):
        other = cases.write("other-%d.film" % len(content), content)
        said = cases.play(plain, "memory=1", "away=%d:%d" % (AWAY_AT, 10), "other=%s" % other)
        cases.check("another disk comes back, with a file %s: the film ends early, and one line says so" % label,
                    finished_cleanly(said) and said.get("end", {}).get("finished") == "1" and
                    0 < int(said["end"]["last"]) < PLAIN_COUNT and
                    said["errors"].count("the film ends early") == 1)


def check_standing_film_can_be_closed(cases, plain):
    """The fixture skips the film while the disk is away. The sound thread ends and the player leaves the wait."""
    for clock in ((), ("clock=host",)):
        said = cases.play(plain, "memory=1", "away=%d:%d" % (AWAY_AT, NEVER_BACK), "skip=%d" % (AWAY_AT + SHOWN_AGAIN), *clock)
        cases.check("a film that stands still can be closed (%s)" % (clock[0] if clock else "the test's clock"),
                    finished_cleanly(said) and said["disk"] == {"returns": "0", "answers": "0", "left": "1"} and
                    same_holdings(said, "threads"))


# Run the film checks in log order and report any failures together.
def run_cases(cases, drive, mac):
    plain = cases.write("plain.film", plain_film())
    sound_file = cases.films / "played.raw"

    check_plain_film(cases, plain, sound_file)
    check_rear_speakers_play_at_the_lower_level(cases, plain)
    check_fade_reaches_the_device_in_eight_steps(cases, plain)

    check_half_speed_sound_doubles_playing_time(cases, plain)
    check_pictures_keep_up_with_faster_sound(cases, plain)
    check_pictures_wait_for_audible_sound(cases, plain)
    check_device_change_holds_one_picture(cases, plain)
    check_sound_and_pictures_resume_in_step(cases, plain)
    check_stalled_device_holds_the_film_one_second(cases, plain)
    check_device_stops_on_last_picture(cases, plain)
    check_slow_machine_skips_pictures_and_keeps_sound(cases, plain)

    check_last_picture_keeps_its_time(cases)
    for at in (1, 23, PLAIN_COUNT):
        check_closing_releases_stream_memory_and_thread(cases, plain, at)
    check_loop_restarts_pictures_and_sound(cases, plain)
    check_film_returns_all_game_memory(cases, plain)
    for refuse in (1, 2):
        check_refused_allocation_leaves_nothing_open(cases, plain, refuse)
    check_repeated_plays_release_resources(cases, plain)

    check_film_keeps_time_without_a_device(cases, plain)
    check_opener_behind_another_function_has_sound(cases, plain)
    check_silent_playback_resumes_after_sleep(cases, plain)
    check_disabled_output_leaves_the_clock_in_charge(cases, plain)
    check_stream_refusal(cases, plain)
    check_refused_packet_stops_only_sound(cases, plain)

    check_picture_placement(cases, plain)
    check_silent_film_plays_at_twelve_pictures_a_second(cases)
    check_newest_revision_uses_full_brightness_range(cases)
    check_alternate_mono_packets_give_a_continuous_tone(cases, sound_file)

    whole_bytes = plain.read_bytes()
    check_unreadable_films(cases, whole_bytes)
    check_damaged_frames(cases, whole_bytes, sound_file)
    check_film_in_a_disc_image(cases, plain, sound_file)

    check_film_waits_for_its_disk(cases, plain, sound_file)
    check_film_waits_as_it_opens(cases, plain)
    check_film_ends_without_its_disk(cases, plain)
    check_other_disk_ends_the_film(cases, plain)
    check_standing_film_can_be_closed(cases, plain)

    check_film_close_messages(cases, plain)
    check_decoder_search_starts_beside_program(cases, plain)
    check_missing_decoder_is_explained_once(cases, plain)
    check_mac_hint_gives_install_command(cases, plain, mac)

    real = real_films(cases, drive)
    if cases.failed:
        raise RuntimeError("films: %d checks failed:\n  %s" % (len(cases.failed), "\n  ".join(cases.failed)))
    return cases.passed, "made-up films written by the test" + real


# Run the film checks and remove the files listed in cases.made, even if a check raises an exception.
# Leave the game folder's own films in place.
def measure(binary, mac, shim, out, drive, log):
    cases = Cases(binary, shim, out, log)
    try:
        return run_cases(cases, drive, mac)
    finally:
        for path in cases.made:
            path.unlink(missing_ok=True)


# ---- search the orders of playback interruptions ----

STEPS = dict(n="next picture", p="penultimate picture", l="last picture", h="change headphones",
             s="sleep one second", z="sleep ten minutes", d="pull disk", b="return disk",
             r="slow first read", t="slow final read", u="sound stops for 1.1 s",
             a="sound stops for 25 ms", f="first read outlasts the film",
             o="open next before closing", x="skip", c="close again")


# Known failures when the disk goes away near the end. The poll before the last decode marks the film
# finished. The next poll can close it while it still waits for the disk.
# pd (penultimate picture / pull disk), tld (slow final read / last picture / pull disk)
LEFT = {"p.*d": "missing last picture", "t.*l.*d": "missing last sound"}


def describe(path):
    return " / ".join(STEPS[a] for a in path) or "no interruption"


def search_orders(binary, folder):
    """Replay each breadth in one process. Extend only the first path to each state."""
    # The last 128 stereo frames fill a short final device slot. They come from a
    # separate disk packet so we can delay that read past the picture time.
    tone = sound_packet([STEREO_TONES])
    packets = [tone] * 30 + [struct.pack("<I", n * STEREO_FRAME_BYTES) + tone[4:] for n in (BLOCK - 128, 128)]
    data = film([one_color(128, 128, 128)] * 32, packets, width=16, height=16, revision=b"k",
                channels=2, rate=(32 * SOUND_RATE, 31 * BLOCK))
    movie = folder / "orders.film"
    movie.write_bytes(data)
    seen, broken, left, paths = set(), {}, {}, [""]
    for depth in range(4):
        try:
            run = subprocess.run([binary, "orders", movie.name], cwd=folder, text=True, capture_output=True,
                                 input="".join(path + "\n" for path in paths), timeout=20)
        except subprocess.TimeoutExpired as error:
            completed = (error.stdout or b"").count(b"\n")
            raise RuntimeError("stuck at " + describe(paths[completed])) from error
        results = run.stdout.splitlines()
        if len(results) < len(paths):
            raise RuntimeError("stopped at " + describe(paths[len(results)]) + "\n" + run.stderr[-500:])
        assert not run.returncode and len(results) == len(paths), run.stdout[-500:]
        more = []
        for path, result in zip(paths, results):
            label, choices, state, verdict = result.split(" ", 3)
            assert label == "order"
            known = next((steps for steps in LEFT if LEFT[steps] == verdict and re.search(steps, path)), None)
            if known:
                left.setdefault(known, path)
            elif verdict != "ok":
                broken.setdefault(verdict, describe(path))
            if (choices, state) not in seen:
                seen.add((choices, state))
                more.extend(path + step for step in choices)
        print(f"Through {depth} steps, {len(paths)} orders this round, {len(seen)} distinct states")
        paths = more
    for fault, path in broken.items():
        print(f"{fault}  {path}")
    assert not broken, broken
    assert left.keys() == LEFT.keys(), left
    for known, path in left.items():
        print(f"Left on purpose: {LEFT[known]}  {describe(path)}")


if __name__ == "__main__":
    import tempfile

    library = Path(__file__).resolve().parent
    build = library.parents[1] / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as work:
        folder = Path(work)
        binary = folder / "film"
        wrapped = ("clock_gettime", "nanosleep", "pthread_create", "pthread_join", "port_disc_open", "port_disc_read")
        subprocess.run(["clang", "-std=c99", "-O2", "-fms-extensions", "-Wno-ignored-attributes",
                        "-Wall", "-Wextra", "-Werror", "-no-pie", library / "movie.c",
                        library / "movie_film_test.c", library / "movie_clock_test.c",
                        library.parent / "runtime/disc_files.c", library.parent / "runtime/disc_image.c",
                        *["-Wl,--wrap=" + name for name in wrapped], "-pthread", "-lm", "-o", binary],
                       check=True, env=dict(os.environ, TMPDIR=work))
        # The app tests' decoder stands in for both libraries, so a developer
        # can run the search without a system decoder or the 32-bit libraries.
        codec = folder / "libavcodec.so.63"
        subprocess.run(["clang", "-std=c99", "-O2", "-shared", "-fPIC", library / "film_test_decoder.c",
                        "-o", codec], check=True, env=dict(os.environ, TMPDIR=work))
        (folder / "libavutil.so.61").symlink_to(codec.name)
        search_orders(binary, folder)
