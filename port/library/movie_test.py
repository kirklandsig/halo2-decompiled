# The film player's cases: made-up films written here bit by bit, played by
# movie_film_test.c the way the game plays one, and judged here.
"""port/library/movie_test.py: what port/library/test.py runs for the films.

The films are made up: small pictures of known colours and sound of known
tones, written in the films' own container and coding by the few lines
below (a picture is blocks of one colour, of 64 given values or kept from
the picture before; a sound block is one tone a channel), and damaged and
cut copies of them. Nothing here is taken from a real film. The real ones
are played only when the caller names a copy's folder (HALO2_PORT_DRIVE_D)
that has them: each to its end, and its pictures and its sound are counted
against its own header. They are called film 1, 2 and 3, in the order of
their names; no name, picture or sound of them is printed or kept.

A film's time is the fixture's own (movie_clock_test.c): it moves when the
player or the game would sleep, and not while the machine is busy with
something else. So every time below is exact, the limits are the player's own
steps, and a loaded machine gives the same answer as an idle one. The cases
that run on the machine's clock and threads (clock=host) are judged by what
no load can change: the order, the counts, and that nothing comes too early.

measure(binary, mac, shim, out, drive, log) returns (checks passed, a line on
them) or raises RuntimeError with the checks that failed.
"""
import math
import os
from pathlib import Path
import struct
import subprocess
import sys

sys.path.append(str(Path(__file__).resolve().parents[1]))
import test_settings  # noqa: E402  (port/test_settings.py)

SKIP, FILL, RAW = 0, 6, 9
SOUND_RATE = 44100
BLOCK = 1920            # the frames one sound block gives at that rate
RATE = (735, 32)        # pictures in seconds: one sound block a picture
PERIOD = RATE[1] / RATE[0]
QUANT = 61              # the step every band of a sound block is given
# what one unit of a coefficient is worth in 16-bit samples at that step
UNIT = math.exp(QUANT * 0.15289164787221953823) * 2 / math.sqrt(2048)
BARS = ((235, 128, 128), (16, 128, 128), (81, 90, 240), (145, 54, 34), (41, 240, 110))
PURE = ((255, 255, 255), (0, 0, 0), (255, 0, 0), (0, 255, 0), (0, 0, 255))
PACKET = 512 / SOUND_RATE   # the sound goes to the device in packets of this length, and it counts whole ones
SLACK = 0.010               # how far the film's clock may run past the packet that plays
WAIT = 0.002                # a wait for a picture ends this close to its time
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


def log2(value):
    return value.bit_length() - 1


def plane(bits, rows, width):
    """one plane of a picture: rows of blocks, each (SKIP, None), (FILL, value) or (RAW, 64 values)"""
    across = len(rows[0])
    wide = (max(width, 8) + 7) & ~7
    count_bits = log2((wide >> 3) + 511) + 1
    colour_bits = log2(across * 64 + 511) + 1
    bits.put(0, 92)     # nine kinds of value, each with the plain code of four bits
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
            bits.put(0, log2((wide >> 4) + 511) + 1)    # no kinds of smaller blocks
        if not finished and not waiting:
            # colours are read only when all that were read are used: those of the next row that has any
            ahead = next((q for q in range(r, len(rows)) if need[q]), None)
            if ahead is None:
                bits.put(0, colour_bits)
                finished = True
            else:
                values = [v for kind, data in rows[ahead] for v in ([data] if kind == FILL else data if kind == RAW else [])]
                bits.put(len(values), colour_bits)
                alike = len(set(values)) == 1
                bits.put(1 if alike else 0, 1)
                for v in values[:1] if alike else values:
                    bits.put(v >> 4, 4)
                    bits.put(v & 15, 4)
                waiting = len(values)
        if r == 0:
            bits.put(0, log2((across << 3) + 511) + 1)  # no patterns,
            for _ in range(4):                          # no moves either way, no values of either transform,
                bits.put(0, count_bits)
            bits.put(0, log2(across * 48 + 511) + 1)    # no runs
        waiting -= need[r]
    bits.align()


def picture(luma, u, v, width):
    bits = Bits()
    bits.put(0, 32)
    plane(bits, luma, width)
    plane(bits, v, width >> 1)   # the second colour plane comes first
    plane(bits, u, width >> 1)
    return bits.bytes()


def one_colour(y, u, v):
    """a picture of the newest revision: each plane one value"""
    bits = Bits()
    bits.put(0, 32)
    for value in (y, v, u):
        bits.put(1, 1)
        bits.put(value, 8)
        bits.align()
    return bits.bytes()


def sound_packet(blocks):
    """blocks: each a list, one entry a channel, of (coefficient, size) or None for silence"""
    bits = Bits()
    for block in blocks:
        bits.put(0, 2)
        for tone in block:
            bits.put(0, 58)                 # the two lowest coefficients: nothing
            for _ in range(25):
                bits.put(QUANT, 8)
            for first in range(2, 2048, 8):
                last = min(first + 8, 2048)
                bits.put(0, 1)              # eight coefficients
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
    return struct.pack("<I", len(blocks) * BLOCK * channels * 2) + bits.bytes()


def film(pictures, packets=None, width=64, height=48, rate=RATE, revision=b"i", channels=0, places=None, head=()):
    """the bytes of a film: its pictures, and with channels the sound packet of each frame (None: none).
    places changes the list of the frames' places before it is written; head changes header numbers"""
    frames = []
    for i, bits in enumerate(pictures):
        packet = (packets[i] or b"") if channels else None
        frames.append((struct.pack("<I", len(packet)) + packet if channels else b"") + bits)
    tracks = 1 if channels else 0
    first = 44 + (4 if revision == b"k" else 0) + tracks * 12 + (len(frames) + 1) * 4
    where = [first]
    for frame in frames:
        where.append(where[-1] + len(frame))
    numbers = [where[-1] - 8, len(frames), max(map(len, frames)), len(frames), width, height, rate[0], rate[1], 0, tracks]
    for at, value in head:
        numbers[at] = value
    data = b"BIK" + revision + struct.pack("<10I", *numbers) + (b"\0" * 4 if revision == b"k" else b"")
    if tracks:
        data += struct.pack("<IHHI", BLOCK * channels * 2 * 2, SOUND_RATE, 0x5000 | (0x2000 if channels == 2 else 0), 0)
    where[0] |= 1
    if places:
        where = places(where)
    return data + struct.pack("<%dI" % len(where), *where) + b"".join(frames)


# ---- the made-up film: twelve squares of 16 by 16 ----

def scene(i):
    """picture i: for each square its brightness blocks and its two colour blocks"""
    squares = []
    for index in range(12):
        across = index % 4
        if index < 5:
            squares.append(tuple((FILL, value) for value in BARS[index]))
        elif index == 5:    # the picture's number
            squares.append(((FILL, 16 + 4 * (i % 50)), (FILL, 128), (FILL, 128)))
        elif index == 6:    # given values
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


def given_colour(x, y):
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
        u[down][across] = first if first[0] != RAW else (RAW, [given_colour(x, y) for y in range(8) for x in range(8)])
        v[down][across] = second
    return picture(luma, u, v, 64)


def rgb(y, u, v, full=False):
    """the port's own sum: red, green and blue of a brightness and two colour differences"""
    if full:
        light, r, gu, gv, b = 256 * y + 128, 359 * (v - 128), -88 * (u - 128), -183 * (v - 128), 454 * (u - 128)
    else:
        light, r, gu, gv, b = (298 * (y - 16) + 128, 409 * (v - 128), -100 * (u - 128), -208 * (v - 128),
                               516 * (u - 128))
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
            y, u, v = given_luma(8, 8), given_colour(4, 4), 128
        elif index == 7:
            y, u, v = 60 + 4 * (i // 4), 100 + 4 * (i // 4), 128
        else:
            y, u, v = 100 + 20 * (index % 4), 128 + 10 * (index % 4), 128 - 10 * (index % 4)
        out.append("%02x%02x%02x" % rgb(y, u, v))
    return out


def plain_film(count=46, **changes):
    tones = [(32, 15), (64, 10)]
    return film([scene_picture(i) for i in range(count)], [sound_packet([tones]) for _ in range(count)], channels=2,
                **changes)


# ---- running the fixture ----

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
        """the fixture's lines for one film as a record of what it said"""
        played = None
        for word in words:
            if word.startswith("played="):
                played = Path(word[7:])
                self.made.append(played)
        run = subprocess.run([str(binary or self.binary), str(path), *words], cwd=self.out, capture_output=True, text=True,
                             errors="replace", timeout=GUARD, env=dict(test_settings.fresh(), **(environment or {})))
        if show:
            self.log.write("$ movie_film_test %s %s\n%s%s" % (Path(path).name, " ".join(words), run.stdout, run.stderr))
        said = {"status": run.returncode, "errors": run.stderr, "pictures": [], "notes": [], "told": [], "holds": {},
                "done": run.stdout.rstrip().endswith("DONE"), "rounds": [], "played": played}
        for line in run.stdout.splitlines():
            parts = line.split()
            pairs = dict(word.split("=", 1) for word in parts[1:] if "=" in word)
            if not parts:
                continue
            if parts[0] == "picture":
                pairs["pixels"] = parts[parts.index("pixels") + 1:] if "pixels" in parts else []
                said["pictures"].append(pairs)
            elif parts[0] == "shown":
                said["told"].append(int(pairs["now"]))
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


def in_order(said, count, squares=True):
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


def timing(said, late=0.0):
    """how far each picture after the first came behind its own time, and how far the sound was then ahead of it"""
    told = [(p, (int(p["number"]) - 1) * PERIOD + late) for p in said["pictures"][1:]]
    return [float(p["at"]) - due for p, due in told], [float(p["sound"]) - due for p, due in told]


def within(what, values, least, most):
    """a problem's words when one of the values is outside, or there is none"""
    if values and min(values) >= least and max(values) <= most:
        return []
    return ["%s from %s to %s s, not %.4f to %.4f" % (what, min(values, default=None), max(values, default=None), least,
                                                       most)]


def tone(samples, rate):
    """(cycles a second, size) of a steady tone, and its largest step from one sample to the next"""
    middle = samples[4096:len(samples) - 2048]
    crossings = [i for i in range(1, len(middle)) if middle[i - 1] < 0 <= middle[i]]
    size = (max(middle) - min(middle)) / 2
    step = max(abs(b - a) for a, b in zip(middle, middle[1:]))
    hertz = (len(crossings) - 1) * rate / (crossings[-1] - crossings[0]) if len(crossings) > 1 else 0
    return hertz, size, step


def channel(path, channels, which):
    data = Path(path).read_bytes()
    words = struct.unpack("<%dh" % (len(data) // 2), data)
    return words[which::channels]


def measure(binary, mac, shim, out, drive, log):
    cases = Cases(binary, shim, out, log)
    check, play, films = cases.check, cases.play, cases.films
    try:
        return run_cases(cases, check, play, films, drive, mac)
    finally:
        # no film and no sound of a run stays
        for path in cases.made:
            path.unlink(missing_ok=True)


def run_cases(cases, check, play, films, drive, mac):
    count = 46
    length = (count - 1) * PERIOD
    plain = cases.write("plain.film", plain_film())
    sound_file = films / "played.raw"

    # ---- a whole film at its own rate: every picture, in order, in step with the sound ----
    def whole(said, limit=WAIT):
        problems = in_order(said, count)
        if problems:
            return problems
        if len(said["pictures"]) != count or said["end"]["passed"] != "0":
            problems.append("%d of %d pictures shown" % (len(said["pictures"]), count))
        late, ahead = timing(said)
        problems += within("pictures behind their time", late, 0, limit)
        problems += within("the sound ahead of the pictures", ahead, -PACKET - 0.001, limit)
        problems += within("the film's length", [float(said["end"]["seconds"])], length, length + limit)
        return problems
    said = play(plain, "samples=1", "played=%s" % sound_file)
    cases.judged("a film plays every picture in order, each at its time and in step with its sound, and ends by itself",
                 whole(said))

    def lines(words):
        run = subprocess.run([cases.binary, str(plain), *words], cwd=cases.out, capture_output=True, text=True,
                             timeout=GUARD, env=test_settings.fresh())
        return [line.split(" decode_ms=")[0] for line in run.stdout.splitlines() if not line.startswith("holds ")]
    first, second = lines(("samples=1", "pass=50")), lines(("samples=1", "pass=50"))
    check("the same film twice gives the same pictures at the same times, to the last digit (%d lines)" % len(first),
          first == second and len(first) > 20)

    # ---- on the machine's own clock and threads ----
    def on_the_host(said):
        problems = in_order(said, count)
        if problems:
            return problems
        late, ahead = timing(said)
        # a busy machine shows a picture late, or none for it: but never early, and never before its sound
        problems += within("pictures behind their time", late, 0, GUARD)
        problems += within("the sound ahead of the pictures", ahead, -PACKET - SLACK - 0.001, GUARD)
        problems += within("the film's length", [float(said["end"]["seconds"])], length, GUARD)
        return problems
    cases.judged("on the machine's own clock no picture comes before its time or before its sound, and none out of order",
                 on_the_host(play(plain, "samples=1", "clock=host")))
    device = said.get("device", {})
    check("the film's record gives the game its size, its pictures and its rate",
          said.get("record") == {"width": "64", "height": "48", "frames": str(count), "number": "1",
                                 "rate": str(RATE[0]), "divisor": str(RATE[1])})
    check("all of the film's sound reaches the device, as 16-bit stereo at the track's rate, through one stream",
          device.get("frames") == str(count * BLOCK) and device.get("rate") == str(SOUND_RATE) and
          device.get("channels") == "2" and device.get("streams") == "1" and device.get("refused") == "0")
    check("the stream waits until the film's clock starts, and is given back with the film",
          device.get("pauses") == "1" and device.get("resumes") == "1" and device.get("releases") == "1" and
          device.get("open") == "0")
    check("the game's outputs and levels for two speakers reach the device",
          said.get("outputs") == "1" and said.get("levels") == "1" and
          [note[2] for note in said["notes"]] == [[(0, 0), (1, 0)]] * 3)
    left, right = channel(sound_file, 2, 0), channel(sound_file, 2, 1)
    check("the device plays the film nearly to its end, and no more than it has",
          (count - 3) * BLOCK <= len(left) <= count * BLOCK)
    for name, samples, coefficient, size in (("left", left, 32, 15), ("right", right, 64, 10)):
        hertz, loud, step = tone(samples, SOUND_RATE)
        want = coefficient * SOUND_RATE / 4096
        check("the %s channel is its tone of %.1f Hz (%.1f heard)" % (name, want, hertz), abs(hertz - want) < want * 0.01)
        check("the %s channel is as loud as it was written: %.0f of 32768 (%.0f heard)" % (name, size * UNIT, loud),
              abs(loud - size * UNIT) < size * UNIT * 0.05)
        check("the %s channel has no break between its packets" % name,
              step <= loud * 2 * math.pi * want / SOUND_RATE * 1.25 + 2)
    bars = [tuple(int(p[k:k + 2], 16) for k in (0, 2, 4)) for p in said["pictures"][0]["pixels"][:5]] \
        if said["pictures"] else []
    check("white, black, red, green and blue of the films' range come out pure (%s)" % bars,
          len(bars) == 5 and all(abs(a - b) <= 3 for got, want in zip(bars, PURE) for a, b in zip(got, want)))

    # ---- the game's levels ----
    said = play(plain, "surround=1")
    check("four speakers: the rear pair at the game's lower level, in the device's hundredths of a decibel",
          said["notes"][-2:] == [("outputs", said["notes"][-2][1], [(0, 0), (1, 0), (4, 0), (5, 0)]),
                                 ("levels", said["notes"][-1][1], [(0, 0), (1, 0), (4, -361), (5, -361)])])
    said = play(plain, "fade=10")
    steps = [note for note in said["notes"] if note[0] == "levels"][1:]
    wanted = [-116, -250, -408, -602, -852, -1204, -1806, -10000]
    check("a fade in eight steps while the film plays reaches the device step by step, each later in the sound",
          [note[2] for note in steps] == [[(0, level), (1, level)] for level in wanted] and
          all(a[1] < b[1] for a, b in zip(steps, steps[1:])) and not in_order(said, count, squares=False))

    # ---- the sound's clock leads ----
    def slow_device(said):
        problems = in_order(said, count)
        if problems:
            return problems
        if len(said["pictures"]) != count:
            problems.append("pictures were passed over though the sound was slow")
        problems += within("the sound ahead of the pictures", timing(said)[1], -PACKET - SLACK - 0.001, WAIT)
        problems += within("the film's length", [float(said["end"]["seconds"])], 2 * (length - PACKET - SLACK) - 0.001,
                           2 * length + WAIT)
        return problems
    cases.judged("a device that plays at half the rate has the pictures wait for it: the film takes twice as long",
                 slow_device(play(plain, "speed=0.5", "samples=1")))

    def fast_device(said):
        problems = in_order(said, count)
        if problems:
            return problems
        # the film follows the packets the device has finished, so a picture waits up to a packet for its own
        problems += within("the sound ahead of the pictures", timing(said)[1], -PACKET - 0.001, PACKET + WAIT)
        problems += within("the film's length", [float(said["end"]["seconds"])], length / 1.25 - WAIT,
                           (length + PACKET) / 1.25 + WAIT)
        return problems
    cases.judged("a device that plays a quarter too fast has the pictures keep up with it",
                 fast_device(play(plain, "speed=1.25", "samples=1")))

    # ---- the pictures go by the sound that is heard ----
    def heard_later(said, later, stays):
        """later: from which picture on the sound is heard how much later; stays: how much longer than the others the
        first picture of each stretch is up"""
        problems = in_order(said, count)
        if problems:
            return problems
        problems += within("the film's length", [float(said["end"]["seconds"])], length + later[-1][1],
                           length + later[-1][1] + WAIT)
        for (first_picture, late), last_picture in zip(later, [l[0] for l in later[1:]] + [count + 1]):
            part = dict(said, pictures=said["pictures"][:1] + [
                p for p in said["pictures"] if first_picture <= int(p["number"]) < last_picture])
            problems += within("pictures from %d on behind their time" % first_picture, timing(part, late)[0], 0, WAIT)
            # the pictures whose sound had time to come through, up to the end of the sound the device was given
            part["pictures"] = [p for i, p in enumerate(part["pictures"])
                                if not i or (int(p["number"]) - 1) * PERIOD + late < count * BLOCK / SOUND_RATE]
            problems += within("the sound ahead of the pictures from %d on" % first_picture, timing(part, late)[1],
                               -PACKET - 0.001, WAIT)
        at = [float(p["at"]) for p in said["pictures"]]
        up = [b - a - PERIOD for a, b in zip(at, at[1:])]
        long = [(i + 1, round(d, 2)) for i, d in enumerate(up) if abs(d) > WAIT]
        if len(said["pictures"]) != count or long != stays:
            problems.append("%d pictures; up longer or shorter than the others: %s" % (len(said["pictures"]), long))
        return problems
    cases.judged("a sound that is heard 0.25 s after the device took it: each picture comes when its sound is heard",
                 heard_later(play(plain, "behind=250", "samples=1"), [(2, 0.25)], [(1, 0.25)]))
    cases.judged("a device that is changed for one 0.2 s later in the middle: one picture stays that long, none comes twice",
                 heard_later(play(plain, "behind=100:20:300", "samples=1"), [(2, 0.1), (21, 0.3)], [(1, 0.1), (20, 0.2)]))

    def awake(said, after, seconds):
        """the same run on a clock that left out the sleep of so many seconds behind picture AFTER"""
        for told in [p for p in said["pictures"] if int(p["number"]) > after]:
            told["at"] = float(told["at"]) - seconds
        if "end" in said:
            said["end"]["seconds"] = float(said["end"]["seconds"]) - seconds
        return said
    cases.judged("a PC that sleeps ten minutes in the middle: the film goes on where it was, in step with its sound",
                 heard_later(awake(play(plain, "behind=100", "asleep=20:600000", "samples=1"), 20, 600), [(2, 0.1)],
                             [(1, 0.1)]))

    def stalled(said):
        problems = in_order(said, count)
        if problems:
            return problems
        # the film stands from the end of its first packet until the device has taken nothing for a second
        problems += within("the film's length", [float(said["end"]["seconds"])], length + 1 - PACKET - SLACK - 0.001,
                           length + 1 - PACKET - SLACK + WAIT)
        if "the sound device takes none of its sound" not in said["errors"]:
            problems.append("no line says that the device takes no sound")
        return problems
    cases.judged("a device that takes no sound holds the film a second and no longer: it ends by the clock alone",
                 stalled(play(plain, "speed=0", "samples=1")))

    def slow_machine(said):
        problems = in_order(said, count)
        if problems:
            return problems
        shown, passed = len(said["pictures"]), int(said["end"]["passed"])
        step = 0.120
        if shown > length / step + 4 or passed < shown // 2:
            problems.append("steps of 120 ms: %d pictures shown, %d steps passed some over" % (shown, passed))
        # a step begins with the picture that is due, and the last picture has a step of its own
        problems += within("the sound ahead of the pictures", timing(said)[1], -PACKET - 0.001, PERIOD + 0.005)
        problems += within("the film's length", [float(said["end"]["seconds"])], length,
                           length + 3 * step + PERIOD)
        if said["device"]["played"] != str(count * BLOCK):
            problems.append("the sound fell behind the clock: %s frames played" % said["device"]["played"])
        return problems
    cases.judged("a machine too slow for every picture passes pictures over and keeps the sound at its rate",
                 slow_machine(play(plain, "pass=120", "samples=1")))

    # ---- skipped at any moment; round again ----
    for at in (1, 23, count):
        said = play(plain, "skip=%d" % at, "memory=1", "clock=host")
        check("closed by the game at picture %d: stream given back, memory given back, the sound's thread gone" % at,
              said["done"] and not said["status"] and said.get("device", {}).get("open") == "0" and
              said.get("device", {}).get("releases") == "1" and said.get("memory", {}).get("held") == "0" and
              said["holds"].get("after", {}).get("threads") == said["holds"].get("before", {}).get("threads") and
              len(said["pictures"]) >= min(at, 2) - 1)
    said = play(plain, "loop=1", "samples=1")
    again = said["pictures"][said["rounds"][0]:] if said["rounds"] else []
    check("a game that goes on past the last picture gets the film from its first picture again, sound and all",
          said["done"] and [int(p["number"]) for p in again] == list(range(1, count + 1)) and
          all(p["pixels"] == scene_pixels(int(p["number"]) - 1) for p in again) and
          said["device"]["frames"] == str(2 * count * BLOCK) and said["device"]["streams"] == "1")

    # ---- the game's memory ----
    said = play(plain, "memory=1")
    memory = said.get("memory", {})
    check("with the game's two memory calls set, the film's memory comes from them and all goes back (%s)" % memory,
          not in_order(said, count, squares=False) and memory.get("taken") == "2" and memory.get("given") == "2" and
          memory.get("held") == "0" and int(memory.get("most", 0)) > count * 4 and said["holds"]["open"]["files"] ==
          said["holds"]["before"]["files"] + 2)
    for refuse in (1, 2):
        said = play(plain, "memory=1", "refuse=%d" % refuse)
        memory = said.get("memory", {})
        check("the game refuses the film's memory at call %d: no film, one line, nothing kept" % refuse,
              said.get("open") == "no" and said["done"] and memory.get("held") == "0" and
              memory.get("given") == str(refuse - 1) and said["errors"].count("the game has no memory for it") == 1 and
              said.get("device", {}).get("open") == "0")
    said = play(plain, "repeat=51", "speed=-1", "skip=6", "quiet=1", "memory=1", "clock=host")
    before, after = said["holds"].get("before", {}), said["holds"].get("after", {})
    check("opened and closed fifty times: no file, no thread and no memory more than after the first (%s, %s)"
          % (before, after),
          said["done"] and before and after and after["files"] == before["files"] and
          after["threads"] == before["threads"] and after["heap"] - before["heap"] <= 4096 and
          after["resident_kb"] - before["resident_kb"] <= 1024 and said["device"]["streams"] == "51" and
          said["device"]["releases"] == "51" and said["memory"]["taken"] == "102" and said["memory"]["held"] == "0")

    # ---- without a sound device ----
    def by_the_clock(said, streams="0"):
        problems = in_order(said, count)
        if problems:
            return problems
        problems += within("pictures behind their time", timing(said)[0], 0, WAIT)
        problems += within("the film's length", [float(said["end"]["seconds"])], length, length + WAIT)
        if said.get("device", {}).get("streams") != streams or said.get("outputs") != "0" or said.get("levels") != "0":
            problems.append("a stream was made, or the outputs were taken")
        return problems
    cases.judged("a game without a sound device sees the film silent, at its rate by the clock",
                 by_the_clock(play(plain, "device=0", "samples=1")))
    cases.judged("a silent film through a sleep of ten minutes: it goes on where it was",
                 by_the_clock(awake(play(plain, "device=0", "asleep=20:600000", "samples=1"), 20, 600)))
    cases.judged("a sound device with output off leaves the film on its own clock through a sleep",
                 by_the_clock(awake(play(plain, "output=0", "asleep=20:600000", "samples=1"), 20, 600)))
    said = play(plain, "nocreate=1", "samples=1")
    cases.judged("a device that takes no stream leaves the film silent, at its rate", by_the_clock(said))
    check("and one line says so", said["errors"].count("the sound device does not take its sound") == 1)

    said = play(plain, "refusefirst=1", "memory=1", "samples=1")
    device = said.get("device", {})
    check("refusing the first decoded packet ends the sound and leaves the film running",
          not in_order(said, count) and device.get("refused") == "1" and device.get("packets") == "0" and
          device.get("open") == "0" and said.get("memory", {}).get("held") == "0")

    # ---- the picture's place ----
    said = play(plain, "samples=1", "pitch=400", "x=5", "y=3", "rows=60", "skip=6")
    check("a wider surface, the film at column 5 and row 3: every pixel in its place, nothing beside it",
          len(said["pictures"]) == 6 and all(p["kept"] == "1" and p["pixels"] == scene_pixels(int(p["number"]) - 1)
                                             for p in said["pictures"]))
    said = play(plain, "samples=1", "pitch=128", "x=-8", "y=-8", "rows=20", "skip=6")
    seen = [p if index % 4 < 2 and index // 4 < 2 else "-" for index, p in enumerate(scene_pixels(0))]
    check("a surface smaller than the film, the film's corner outside it: only what fits is written",
          len(said["pictures"]) == 6 and all(p["kept"] == "1" for p in said["pictures"]) and
          said["pictures"][0]["pixels"] == seen)
    said = play(plain, "samples=1", "pitch=-256", "skip=6")
    check("rows that run upwards in memory (a pitch below zero) are written upwards",
          len(said["pictures"]) == 6 and all(p["kept"] == "1" and p["pixels"] == scene_pixels(int(p["number"]) - 1)
                                             for p in said["pictures"]))

    # ---- other shapes of film ----
    luma = [[(FILL, 50 + 10 * bx + 30 * by) for bx in range(5)] for by in range(3)]
    u = [[(FILL, 100 + 10 * bx) for bx in range(3)] for _ in range(2)]
    v = [[(FILL, 150 - 10 * bx) for bx in range(3)] for _ in range(2)]
    odd = cases.write("odd.film", film([picture(luma, u, v, 40)] * 3, width=40, height=24, rate=(12, 1)))
    said = play(odd, "samples=1")
    want = ["%02x%02x%02x" % rgb(90, 100, 150), "%02x%02x%02x" % rgb(110, 110, 140)]
    check("a film without sound, 40 by 24: its pictures at twelve a second by the clock",
          said["done"] and [p["number"] for p in said["pictures"]] == ["1", "2", "3"] and
          all(p["pixels"] == want and p["kept"] == "1" for p in said["pictures"]) and
          said["device"]["streams"] == "0" and not within("its length", [float(said["end"]["seconds"])], 2 / 12, 2 / 12 + WAIT))
    newest = cases.write("newest.film", film([one_colour(128, 128, 128), one_colour(76, 85, 255)] * 2, width=16,
                                             height=16, rate=(30, 1), revision=b"k"))
    said = play(newest, "samples=1")
    check("the newest revision's film uses all of a byte for brightness: grey stays 128, red is pure",
          said["done"] and [p["pixels"] for p in said["pictures"][:2]] == [["808080"], ["fe0000"]])
    mono_packets = [sound_packet([[(32, 12)]] * 2) if i % 2 == 0 else None for i in range(24)]
    mono = cases.write("mono.film", film([scene_picture(i) for i in range(24)], mono_packets, channels=1))
    said = play(mono, "played=%s" % sound_file)
    hertz, loud, step = tone(channel(sound_file, 1, 0), SOUND_RATE) if sound_file.exists() else (0, 0, 0)
    check("one channel, two blocks in every second frame and none between: the tone whole (%.1f Hz, %.0f)" % (hertz, loud),
          not in_order(said, 24, squares=False) and said["device"]["channels"] == "1" and
          said["device"]["frames"] == str(24 * BLOCK) and abs(hertz - 32 * SOUND_RATE / 4096) < 4 and
          abs(loud - 12 * UNIT) < 12 * UNIT * 0.05 and step <= loud * 2 * math.pi * hertz / SOUND_RATE * 1.25 + 2)

    # ---- damaged and cut films end the film, never the program ----
    whole_bytes = plain.read_bytes()
    index_end = 44 + 12 + (count + 1) * 4

    def ends(said):
        return said["done"] and not said["status"] and said.get("device", {}).get("open") == "0" and \
            said.get("memory", {}).get("held") == "0"

    def refused_film(label, data, line):
        said = play(cases.write("bad.film", data), "memory=1")
        check("%s: not opened, one line (%s)" % (label, line),
              said.get("open") == "no" and ends(said) and said["errors"].count(line) == 1 and
              said["errors"].count("\n") == 1)
    said = play(films / "none.film", "memory=1")
    check("a film that is not there: not opened, one line, and one that says what a start looks like then",
          said.get("open") == "no" and ends(said) and said["errors"].count("the file is not there") == 1 and
          said["errors"].count("film: with no film to show, each start has the game's loading screen ") == 1 and
          said["errors"].count("\n") == 2)
    refused_film("an empty file", b"", "not a film of a kind the port plays")
    refused_film("a file cut inside its header", whole_bytes[:20], "not a film of a kind the port plays")
    refused_film("another kind of file", b"KB2g" + whole_bytes[4:], "not a film of a kind the port plays")
    refused_film("a revision the port does not know", b"BIKz" + whole_bytes[4:], "not a film of a kind the port plays")
    refused_film("a file cut inside its list of pictures", whole_bytes[:index_end - 40], "its header does not fit it")
    refused_film("a file cut before its first picture", whole_bytes[:index_end + 2], "cut off before its first picture")
    for label, at, value in (("no pictures", 1, 0), ("too many pictures", 1, 2000000), ("no width", 4, 0),
                             ("a width past the decoder's", 4, 9000), ("no height", 5, 0), ("no rate", 6, 0),
                             ("a rate of thousands a second", 6, 4000000), ("no rate's divisor", 7, 0),
                             ("more sound tracks than a film has", 9, 1000)):
        refused_film("a header with " + label, plain_film(head=((at, value),)), "its header does not fit it")
    refused_film("a list of pictures that goes backwards",
                 plain_film(places=lambda where: where[:10] + [where[9] - 4] + where[11:]),
                 "its list of pictures is out of order")
    refused_film("a list of pictures that begins inside the header", plain_film(places=lambda where: [41] + where[1:]),
                 "its list of pictures is out of order")
    # A file just under 2 GB whose list has a single picture. The player makes room for the largest one twice, and on a
    # 32-bit system that sum would begin again at 0. The file is one long hole and takes no room on the disk
    longest = 0x7fffffff
    huge = cases.write("huge.film", film([b""])[:44] + struct.pack("<II", 52, longest & ~1))
    os.truncate(huge, longest)
    said = play(huge, "memory=1")
    check("a picture of 2 GB: not opened, one line",
          said.get("open") == "no" and ends(said) and said["errors"].count("larger than any can be") == 1 and
          said["errors"].count("\n") == 1)
    seed, noise = 12345, bytearray()
    for _ in range(4096):
        seed = (seed * 1103515245 + 12345) & 0x7fffffff
        noise.append(seed >> 16 & 255)
    refused_film("a film's first bytes and then noise", whole_bytes[:8] + bytes(noise), "its header does not fit it")

    frames = [scene_picture(i) for i in range(count)]
    packets = [sound_packet([[(32, 15), (64, 10)]]) for _ in range(count)]

    def early(label, data, last, line):
        said = play(cases.write("bad.film", data), "memory=1", "samples=1")
        numbers = [int(p["number"]) for p in said["pictures"]]
        good = [p for p in said["pictures"] if p["copied"] == "1"]
        right = all(p["pixels"] == scene_pixels(int(p["number"]) - 1) for p in good)
        reach = max([int(p["number"]) for p in good] or [0])
        check("%s: the film ends there (after picture %d of %d), the pictures before it right, one line"
              % (label, reach, last),
              said.get("open") == "yes" and ends(said) and said["errors"].count(line) == 1 and
              said["errors"].count("\n") == 1 and said.get("end", {}).get("finished") == "1" and
              said["end"]["number"] == str(count) and reach == last and right and
              numbers == sorted(numbers) and all(p["kept"] == "1" for p in said["pictures"]))
        return said
    cut = whole_bytes[:len(whole_bytes) * 6 // 10]
    places = [p & ~1 for p in struct.unpack_from("<%dI" % (count + 1), whole_bytes, 44 + 12)]
    early("a file cut at six tenths", cut, sum(1 for p in places[1:] if p <= len(cut)),
          "the file is cut off: the film ends early")
    stub = b"\0" * 8
    early("a picture that is only a few bytes", film(frames[:20] + [stub] + frames[21:], packets, channels=2), 20,
          "the file is damaged: the film ends early")
    broken = whole_bytes[:places[20]] + struct.pack("<I", 0x7fffffff) + whole_bytes[places[20] + 4:]
    early("a sound packet that says it is longer than its frame", broken, 20, "the file is damaged: the film ends early")
    said = early("a first picture that is only a few bytes", film([stub] + frames[1:], packets, channels=2), 0,
                 "the file is damaged: the film ends early")
    check("and what the game's surface then gets is black, not what happened to be in memory",
          bool(said["pictures"]) and set(said["pictures"][0]["pixels"]) == {"000000"})
    refused_sound = packets[:20] + [struct.pack("<I", BLOCK * 4) + b"\0" * 4] + packets[21:]
    said = play(cases.write("bad.film", film(frames, refused_sound, channels=2)), "played=%s" % sound_file)
    quiet = channel(sound_file, 2, 0)[20 * BLOCK + 256:21 * BLOCK - 256] if sound_file.exists() else [1]
    check("a sound packet the decoder refuses: the film plays on, with silence as long as the packet says",
          not in_order(said, count, squares=False) and said["device"]["frames"] == str(count * BLOCK) and
          not any(quiet) and len(quiet) > 1000)

    # a length of 1 GB: the packet before says how long it was. The decoder gives this one all the same
    endless = packets[:20] + [struct.pack("<I", 1 << 30) + packets[20][4:]] + packets[21:]
    said = play(cases.write("bad.film", film(frames, endless, channels=2)))
    check("a sound packet with a damaged length: the film plays on, and no sound behind it is lost",
          not in_order(said, count, squares=False) and said["device"]["frames"] == str(count * BLOCK))

    # ---- the buttons that end a film ----
    said = play(plain, "speed=-1", "skip=3")
    check("the runtime is told as a film begins and as it is closed, so that a press from before it is none",
          said["told"] == [1, 0])
    check("a film the game closes before its end: one line says at which picture, and which buttons were down",
          said["errors"].count("\n") == 1 and "the game closed it at picture " in said["errors"] and
          " of %d, " % count in said["errors"] and said["errors"].endswith("buttons down: gamepad 1: a (255)\n"))
    said = play(plain, "speed=-1")
    check("and none about a film that played to its end", said["done"] and not said["errors"])

    # ---- where the decoder is looked for, and a machine without it ----
    here = str(Path(cases.binary).resolve().parent)
    said = play(plain, "skip=3", environment={"LD_PRELOAD": cases.shim})
    asked = [line[6:] for line in said["errors"].splitlines() if line.startswith("asked ")]
    beside = [name for name in asked if name.startswith(here + "/")]
    system = [name for name in asked if "/" not in name]
    versions = [("63", "61"), ("62", "60"), ("61", "59"), ("60", "58"), ("59", "57"), ("58", "56"), ("58.134", "56.70")]
    check("the decoder is looked for beside the program first, then in the system, and nowhere else (%d asked)" % len(asked),
          said.get("open") == "yes" and asked == beside + system and
          beside == ["%s/libavutil.so.%s" % (here, utility) for _, utility in versions] and
          0 < len(system) <= len(versions) and system == ["libavcodec.so.%s" % codec for codec, _ in versions[:len(system)]])
    said = play(plain, "repeat=3", environment={"LD_PRELOAD": cases.shim, "PORT_TEST_FILM_NO_LIBRARY": "1"})
    lines = [line for line in said["errors"].splitlines() if line.startswith("film: ")]
    check("without the decoder the film is skipped: one line says why and what to install, and one what a start looks like, "
          "once for three films",
          said.get("open") == "no" and said["done"] and len(lines) == 2 and
          lines[1].startswith("film: with no film to show, each start has the game's loading screen ") and
          lines[0].startswith("film: the game's films are skipped: the 32-bit libavcodec is not installed. Install ") and
          said.get("device", {}).get("streams") == "0")
    said = play(plain, environment={"LD_PRELOAD": cases.shim, "PORT_TEST_FILM_NO_LIBRARY": "1"}, binary=mac)
    lines = [line for line in said["errors"].splitlines() if line.startswith("film: ")]
    check("on a Mac the line says how to install the decoder there",
          said.get("open") == "no" and said["done"] and len(lines) == 2 and lines[0].endswith(": brew install ffmpeg"))

    # ---- the real films, where the caller has them ----
    real = real_films(cases, drive)
    if cases.failed:
        raise RuntimeError("films: %d checks failed:\n  %s" % (len(cases.failed), "\n  ".join(cases.failed)))
    return cases.passed, "made-up films written by the test" + real


def real_films(cases, drive):
    """each of the copy's films played to its end on the fixture's clock, every picture of it, and counted against its
    own header"""
    folder = None
    if drive and Path(drive).is_dir():
        folder = next((entry for entry in sorted(Path(drive).iterdir()) if entry.name.lower() == "bink" and entry.is_dir()),
                      None)
    paths = sorted(entry for entry in folder.iterdir() if entry.is_file()) if folder else []
    if not paths:
        return "; the copy's own films: not played (HALO2_PORT_DRIVE_D names no copy that has them)"
    told = []
    for number, path in enumerate(paths, 1):
        with path.open("rb") as stream:
            head = stream.read(44)
            size, frames = struct.unpack_from("<2I", head, 4)
            width, height, rate, divisor, _, tracks = struct.unpack_from("<6I", head, 20)
            stream.seek(44 + tracks * 12)
            places = [p & ~1 for p in struct.unpack("<%dI" % (frames + 1), stream.read((frames + 1) * 4))]
            sound = 0
            for place in places[:-1] if tracks else ():
                stream.seek(place)
                packet, said_bytes = struct.unpack("<2I", stream.read(8))
                sound += said_bytes if packet >= 4 else 0
        said = cases.play(path, "quiet=1", show=False)
        end, device = said.get("end", {}), said.get("device", {})
        seconds = frames * divisor / rate
        heard = int(device.get("frames", 0)) / SOUND_RATE
        cases.check("film %d plays to its end: all %d pictures of %d by %d, as its header says, and nothing on the standard error"
                    % (number, frames, width, height),
                    said.get("open") == "yes" and said["done"] and not said["errors"] and
                    said.get("record", {}).get("frames") == str(frames) and end.get("last") == str(frames) and
                    end.get("shown") == str(frames) and end.get("finished") == "1" and said["record"]["width"] == str(width) and
                    said["record"]["height"] == str(height) and size + 8 == path.stat().st_size)
        cases.check("film %d: its sound is as long as its packets say (%d frames) and as its pictures (%.3f s and %.3f s)"
                    % (number, sound // 4, heard, seconds),
                    tracks == 1 and device.get("frames") == str(sound // 4) and abs(heard - seconds) < BLOCK / SOUND_RATE
                    and device.get("rate") == str(SOUND_RATE) and device.get("channels") == "2")
        told.append("film %d %d pictures, %.3f s, sound %.3f s, %.2f ms of the processor to decode a picture" % (
            number, frames, seconds, heard, float(end.get("decode_ms", 0))))
    return "; the copy's own films, each to its end: " + "; ".join(told)
