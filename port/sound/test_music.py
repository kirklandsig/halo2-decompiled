"""Build ASF files and check the samples that music_test.c reads through the game's decoder interface.
A stand-in decoder produces known samples, usually one block late (music_test_decoder.h).
On Linux it produces them immediately if frames cannot cross block boundaries.
On Linux the first 2,048 pairs determine how many pairs to skip.
The tests need neither game files nor an installed decoder. Start at music_part, then music_cases.
"""
import array
from concurrent.futures import ThreadPoolExecutor
import functools
import shutil
import struct
import subprocess

from test_build import OUT
from test_runs import first_difference

BLOCK_BYTES, BYTES_A_SECOND, BLOCK_PAIRS = 743, 16000, 2048
PACKET_BYTES = {"whole": 790, "several": 2400, "parts": 620, "streams": 790}
OBJECT_HEADER_BYTES, CONTAINER_HEADER_BYTES, DATA_HEADER_BYTES = 24, 30, 50
PACKET_FIELDS = struct.Struct("<HIH")  # padding length, send time and duration
DURATION_MS = 46
# ASF packet fields read by next_packet and payload in music.c.
ERROR_CORRECTION = 0x82  # two bytes follow
PADDING_LENGTH_16 = 0x10
MULTIPLE_PAYLOADS = 0x01
PAYLOAD_WIDTHS = 0x5d  # stream, block number, offset and extra header length take 1, 1, 4 and 1 bytes
KEY_FRAME = 0x80       # high bit of the stream number
PAYLOAD_LENGTH_16 = 0x80  # high two bits of the payload count
# Where music_packets puts things in a packet of several payloads, and the bytes before each payload's data.
PADDING_AT, FIRST_PAYLOAD, PAYLOAD_HEAD = 5, 14, 17
# In the payload header, the data offset within the block follows the stream and block numbers.
OFFSET_AT = 2
FIRST_CUT, SECOND_CUT = 300, 500        # where "parts" cuts a block in three
INTERLEAVED_S16, INTERLEAVED_FLOAT, PLANAR_S16 = "1", "3", "6"
SETTINGS = bytes.fromhex("00880000170000000000")
WHOLE_FRAME_SETTINGS = bytes.fromhex("00880000150000000000")  # no frame begins in one block and ends in the next
# For a nonzero first frame. On Windows the port takes what the decoder gives.
NONZERO_LEAD_IN = {"linux": 1, "windows": 0}
SILENT_PAIRS = BLOCK_BYTES * 44100 // BYTES_A_SECOND       # the time of a block that is left out
LASTS_MS, BEFORE_MS = 1857, 1579        # a length that a header gives, and the time it counts before the start
ASF_OBJECT_IDS = {name: bytes.fromhex(text) for name, text in {
    "container": "3026b2758e66cf11a6d900aa0062ce6c", "file": "a1dcab8c47a9cf118ee400c00c205365",
    "stream": "9107dcb7b7a9cf118ee600c00c205365", "audio": "409e69f84d5bcf11a8fd00805f5c442b",
    "spread": "50cdc3bf8f61cf118bb200aa00b4e220", "data": "3626b2758e66cf11a6d900aa0062ce6c",
    "other": "00112233445566778899aabbccddeeff"}.items()}
REQUEST_BYTES = 65536           # what the game asks for at a time in the main menu


def music_block(number, refused=False):
    """Return a numbered block for the stand-in decoder.
    The decoder reads the number from the first four bytes. If REFUSED is true, set the fifth byte
    to 255 so the decoder rejects the block.
    """
    return struct.pack("<IB", number, 255 if refused else 0) + bytes(
        (number * 7 + i) & 255 for i in range(BLOCK_BYTES - 5))


def music_packets(blocks, layout, size):
    """Pack BLOCKS into packets of SIZE bytes.
    "whole" puts one block in each packet, "several" up to three.
    "parts" splits each block into three pieces and packs two pieces per packet.
    "streams" alternates music packets with packets from another stream.
    """
    parts = []
    for number, block in enumerate(blocks):
        cuts = [0, FIRST_CUT, SECOND_CUT, len(block)] if layout == "parts" else [0, len(block)]
        parts += [(1, number, len(block), a, block[a:b]) for a, b in zip(cuts, cuts[1:])]
        if layout == "streams":
            parts.append((2, number, 40, 0, bytes(40)))
    # Zero selects the single-payload header. Other values give the maximum payloads per packet.
    group = {"whole": 0, "streams": 0, "several": 3, "parts": 2}[layout]
    packets = []

    def payload(part):
        """Pack one block or fragment, including its length only in a multi-payload packet."""
        stream, number, whole, at, data = part
        extra_header = struct.pack("<II", whole, 0)  # whole block size and presentation time
        header = struct.pack("<BBIB", stream | KEY_FRAME, number & 255, at, len(extra_header)) + extra_header
        return header + (struct.pack("<H", len(data)) if group else b"") + data

    flags = PADDING_LENGTH_16 | (MULTIPLE_PAYLOADS if group else 0)
    head = bytes([ERROR_CORRECTION, 0, 0, flags, PAYLOAD_WIDTHS])
    for i in range(0, len(parts), group or 1):
        pieces = parts[i:i + (group or 1)]
        body = b"".join(map(payload, pieces))
        if group:
            body = bytes([len(pieces) | PAYLOAD_LENGTH_16]) + body
        padding = size - len(head) - PACKET_FIELDS.size - len(body)
        packets.append(head + PACKET_FIELDS.pack(padding, i * DURATION_MS, DURATION_MS) + body + bytes(padding))
    return b"".join(packets)


def music_file(blocks, layout="whole", channels=2, rate=44100, span=1, kind=0x161, lasts=0, lead_ms=BEFORE_MS,
               settings=SETTINGS):
    """Return an ASF file as bytes. LAYOUT controls packet contents. SPAN sets the header's spread field.
    LASTS gives the playback duration in ms after subtracting LEAD_MS. Zero leaves the duration unspecified.
    KIND is the format's tag. 0x161 is the game's music and the only one the port takes (music_kind in music.h).
    The body of the "file" object holds the duration in 100 ns ticks at byte 40, LEAD_MS at 56, and the least and the
    most bytes of a packet at 68 and 72. read_header in music.c looks for them there.
    """
    size = PACKET_BYTES[layout]
    packets = music_packets(blocks, layout, size)
    wave = struct.pack("<HHIIHHH", kind, channels, rate, BYTES_A_SECOND, BLOCK_BYTES, 16, len(settings)) + settings
    spread = struct.pack("<BHHHB", span, BLOCK_BYTES, BLOCK_BYTES, 1, 0)

    def piece(name, body):
        """Prefix an ASF object with its identifier and total byte count."""
        return ASF_OBJECT_IDS[name] + struct.pack("<Q", OBJECT_HEADER_BYTES + len(body)) + body

    objects = [piece("file", bytes(16) + struct.pack("<QQQQQQIIII", 0, 0, len(packets) // size,
                                                     (lasts + lead_ms) * 10000 if lasts else 0, 0,
                                                     lead_ms if lasts else 0, 2, size, size, BYTES_A_SECOND * 8)),
               piece("other", bytes(33)),
               piece("stream", ASF_OBJECT_IDS["audio"] + ASF_OBJECT_IDS["spread"] +
                     struct.pack("<QIIHI", 0, len(wave), len(spread), 1, 0) + wave + spread)]
    body = b"".join(objects)
    header = ASF_OBJECT_IDS["container"] + struct.pack("<QIBB", CONTAINER_HEADER_BYTES + len(body), len(objects), 1, 2)
    data = ASF_OBJECT_IDS["data"] + struct.pack("<Q", DATA_HEADER_BYTES + len(packets)) + bytes(16)
    return header + body + data + struct.pack("<QH", len(packets) // size, 0x101) + packets


def whole_blocks(blocks, lost):
    return [n for n in range(len(blocks)) if n not in lost]


def music_with_lost_parts(blocks):
    """Return an ASF file of blocks in parts with two faults, and the numbers of the blocks that are still whole.
    Two blocks have six parts in three packets. The packet in the middle of the pair at CUT is missing, with the end of the
    one block and the start of the next. The second part of block MISPLACED says that it begins a byte later than it does."""
    cut, misplaced, packets_a_pair = 6, 14, 3           # (even numbers: each is the first block of its pair)
    data, size = bytearray(music_file(blocks, "parts")), PACKET_BYTES["parts"]
    start = len(data) - (len(blocks) * packets_a_pair + 1) // 2 * size
    missing_packet, misplaced_packet = cut // 2 * packets_a_pair + 1, misplaced // 2 * packets_a_pair
    second_part = FIRST_PAYLOAD + PAYLOAD_HEAD + FIRST_CUT
    struct.pack_into("<I", data, start + misplaced_packet * size + second_part + OFFSET_AT, FIRST_CUT + 1)
    del data[start + missing_packet * size:start + (missing_packet + 1) * size]
    return bytes(data), whole_blocks(blocks, (cut, cut + 1, misplaced))


def music_with_wrong_ends(blocks):
    """Return an ASF file with three blocks in a packet, in which three packets give a false length for their padding, and
    the numbers of the blocks that are still whole: those that lie before the end which that length gives the packet."""
    size = PACKET_BYTES["several"]
    data = bytearray(music_file(blocks, "several"))
    start = len(data) - (len(blocks) + 2) // 3 * size
    end_of_last_block = FIRST_PAYLOAD + 3 * (PAYLOAD_HEAD + BLOCK_BYTES)
    for packet, padding in ((2, 65535),                             # more than the packet has: all three are lost
                            (5, size - FIRST_PAYLOAD - 2),          # an end in the first payload's head: the same
                            (8, size - end_of_last_block + 100)):   # an end in the last block: the first two are whole
        struct.pack_into("<H", data, start + packet * size + PADDING_AT, padding)
    return bytes(data), whole_blocks(blocks, (6, 7, 8, 15, 16, 17, 26))


def music_pairs(numbers, channels=2, lead_in=0):
    """Return the expected stereo samples as bytes.
    Model a decoder that holds each block until the next one or the end. A decoder that produces
    samples immediately gives the same order when it accepts every block.
    None inserts silence for a refused block without releasing the held block.
    Blocks numbered below LEAD_IN are not heard. The samples come from the formula in known_sample
    in music_test_decoder.h.
    """
    out, held = array.array("h"), None
    for number in list(numbers) + ["end"]:
        if number is None:
            out.extend([0, 0] * SILENT_PAIRS)
            continue
        if held is not None and held >= lead_in:
            for k in range(BLOCK_PAIRS):
                v = (held * BLOCK_PAIRS + k) % 30000 + 1
                out.extend((v, -v if channels == 2 else v))
        held = number
    return out.tobytes()


# Where the host cannot play the music a piece must last as long in silence, or the game's next one would come too soon, and
# one line names what a player has to install.
MISSING = {"linux": "libavcodec60:i386 on Ubuntu 24.04", "windows": "add the Media Feature Pack in Settings"}
REFUSED = {"linux": "the music is silent. Install your system's newest one", "windows": "the music is silent. Let Windows Update"}
NOT_READ = ("sound: music: a piece in a form the port does not read, left out. Copy the maps folder of your own copy of the game "
            "again")


class Case:
    """A container, the run's settings, the sound that comes out, the decoder it opens and what is said"""

    def __init__(self, name, data, sound, opened=None, said=None, request=REQUEST_BYTES, **settings):
        self.name, self.data, self.sound, self.opened, self.said = name, data, sound, opened, said
        self.request, self.settings = request, settings

    def problems(self, run, sound):
        problems = []
        if sound != self.sound:
            problems.append(f"{len(sound) // 4} pairs of {len(self.sound) // 4}, the first wrong one "
                            f"{first_difference(sound, self.sound)}")
        if run.decoder != ([self.opened, "close"] if self.opened else []):
            problems.append(f"the decoder was asked {run.decoder[:3]}")
        messages = [line for line in run.stderr if line.startswith("sound:")]
        if len(messages) != bool(self.said) or self.said and self.said not in messages[0]:
            problems.append(f"said {messages[:2]}")
        return problems


def music_cases(bench):
    expected = functools.partial(music_pairs, lead_in=NONZERO_LEAD_IN[bench.system])
    blocks, sound = [music_block(n) for n in range(40)], expected(range(40))
    silent = bytes(4 * (LASTS_MS * 44100 // 1000))
    whole = music_file(blocks, lasts=LASTS_MS)
    # Leave the twelfth packet 100 bytes short.
    trailing_packets = len(blocks) - 12
    truncated = whole[:len(whole) - trailing_packets * PACKET_BYTES["whole"] - 100]
    opened = f"open 2 44100 {BYTES_A_SECOND} {BLOCK_BYTES} {SETTINGS.hex()}"
    refused = [music_block(n, n == 7) for n in range(40)]
    lost_parts, wrong_ends = music_with_lost_parts(blocks), music_with_wrong_ends(blocks)
    cases = [Case("one block a packet, as the game's own", whole, sound, opened),
             Case("asked for one stereo frame at a time", whole, sound, opened, request=4),
             Case("asked for 1,000 bytes at a time", whole, sound, opened, request=1000),
             Case("three blocks a packet", music_file(blocks, "several"), sound, opened),
             Case("blocks in three parts over packets", music_file(blocks, "parts"), sound, opened),
             Case("another stream's packets between", music_file(blocks, "streams"), sound, opened),
             Case("one channel", music_file(blocks, channels=1), expected(range(40), 1), opened.replace("open 2", "open 1")),
             Case("cut short in its 12th packet", truncated, expected(range(11)), opened),
             Case("lost and misplaced parts: the blocks that are whole play on", lost_parts[0], expected(lost_parts[1]), opened),
             Case("packets with a wrong end: the blocks that are whole play on", wrong_ends[0], expected(wrong_ends[1]), opened),
             Case("a block the decoder refuses", music_file(refused), expected([None if n == 7 else n for n in range(40)]), opened),
             Case("the first block refused", music_file([music_block(0, True), *blocks[1:]]),
                  bytes(4 * SILENT_PAIRS) + music_pairs(range(1 + NONZERO_LEAD_IN[bench.system], 40)), opened),
             Case("no compressed blocks", music_file([]), b"", opened),
             Case("no output playing", whole, silent, MUSIC_TEST_NO_OUTPUT="1"),
             # Both times need their high words. The duration counts 100 ns ticks, the lead-in counts ms.
             Case("64-bit duration and lead-in", music_file(blocks, lasts=LASTS_MS, lead_ms=2**32 + 750000),
                  silent, MUSIC_TEST_NO_OUTPUT="1"),
             Case("no output playing, a header without the length", music_file(blocks), bytes(4 * SILENT_PAIRS * 40),
                  MUSIC_TEST_NO_OUTPUT="1"),
             Case("no decoder on the host", whole, silent, said=MISSING[bench.system],
                  HALO2_PORT_SOUND_MUSIC_LIBRARY="no_such_music_library"),
             Case("a decoder that takes no piece", whole, silent, said="does not take the game's music, " + REFUSED[bench.system],
                  MUSIC_STAND_IN_REFUSE="1"),
             Case("another rate", music_file(blocks, rate=32000), b"", said=NOT_READ),
             Case("another kind", music_file(blocks, kind=0x162), b"", said=NOT_READ),
             Case("a header that spreads a block over four packets", music_file(blocks, span=4), b"", said=NOT_READ),
             Case("a header cut short", whole[:200], b"", said=NOT_READ),
             # The callback supplies at most 7,000 bytes. read_plain treats the short read as the end
             # and fills the entire 65,536-byte request with silence.
             Case("no container: silence", bytes(range(256)) * 300, bytes(REQUEST_BYTES))]
    if bench.system == "windows":
        cases.append(Case("the decoder made ready on another thread while the game waits", whole, sound, opened,
                          MUSIC_TEST_OTHER_THREAD="1"))
    if bench.system == "linux":
        cases.append(Case("one frame is all lead-in", music_file(blocks[:1]), b"", opened))
        cases.append(Case("of two frames only the second plays", music_file(blocks[:2]), expected(range(2)), opened))
        for kind in (INTERLEAVED_S16, INTERLEAVED_FLOAT, PLANAR_S16):
            cases.append(Case(f"samples of kind {kind}", whole, sound, opened, MUSIC_STAND_IN_KIND=kind))
        cases.append(Case("the older versions' channel setting", whole, sound, opened, MUSIC_STAND_IN_OLDER="1"))
        cases.append(Case("a form whose frames end with their block", music_file(blocks, settings=WHOLE_FRAME_SETTINGS), sound,
                          opened.replace(SETTINGS.hex(), WHOLE_FRAME_SETTINGS.hex())))
        cases += library_cases(bench.folder, whole, sound, opened, silent)
    return cases


def library_cases(folder, whole, sound, opened, silent):
    """Return the cases for the search for libavcodec by version. Put a stand-in under each library name on the search path.
    Each case makes just one version, or none, provide the decoder.
    """
    every = ("63", "62", "61", "60", "59", "58", "58.134")
    place = folder / "libavcodec"
    place.mkdir()
    for version in every:
        shutil.copy(OUT / "stand_in_music.so", place / f"libavcodec.so.{version}")
    found = {"HALO2_PORT_SOUND_MUSIC_LIBRARY": None, "LD_LIBRARY_PATH": str(place)}
    return [Case(f"version {version} alone has the decoder", whole, sound, opened, MUSIC_STAND_IN_ONLY=f".so.{version}", **found)
            for version in every] + \
        [Case("no version has the decoder", whole, silent, said="libavcodec-freeworld.i686 from RPM Fusion",
              MUSIC_STAND_IN_ONLY="none", **found)]


# Special output sizes from music_test_linux.c. The marked half has just
# one nonzero sample, the last one on the right.
SILENCE, HALF_SILENT, HALF_MARKED, THREE_FRAMES, FAINT = range(100, 105)


def search_lead_in(check, opened, run):
    """Try the decoder output sizes in breadth-first order.
    Append two numbered frames so even a short prefix reveals the cut.
    After the first frame only the remaining count can affect the next cut.
    """
    half = bytes(2 * BLOCK_PAIRS)
    chunks = {SILENCE: half * 2, HALF_SILENT: half, HALF_MARKED: half[:-2] + b"\x01\x00",
              THREE_FRAMES: half * 2 + b"\x01\x00" * (4 * BLOCK_PAIRS)}
    seen, queue = set(), [([], b"")]
    suffix = music_pairs([1, 2])
    for path, prefix in queue:
        for number, data in chunks.items():
            steps, raw = path + [number], prefix + data
            pairs = len(raw) // 4
            all_pairs = raw + suffix
            first = all_pairs[:4 * BLOCK_PAIRS]
            skip = BLOCK_PAIRS if any(first) else 2 * BLOCK_PAIRS
            piece = music_file([music_block(n) for n in steps + [1, 2]])
            problems = run(("search", Case("lead-in", piece, all_pairs[4 * skip:], opened, request=1000)))
            if problems:
                check(f"shortest failing decoder sequence {steps} then [1, 2]", problems)
                return
            state = (pairs, any(raw)) if pairs < BLOCK_PAIRS else (max(0, skip - pairs), None)
            if state not in seen:
                seen.add(state)
                if pairs < skip and len(steps) < 4:
                    queue.append((steps, raw))
    check(f"lead-in split across up to four decoder outputs, {len(seen)} distinct states")


def music_part(bench, check):
    bench.program("music_test", ("music", "music_" + bench.system, "decoder"))
    cases = music_cases(bench)

    def setup_failure(name, request, **settings):
        source, sound = bench.folder / "setup.in", bench.folder / "setup.out"
        source.write_bytes(cases[0].data)
        started = bench.start("music_test", [f"{bench.drive}{source}", f"{bench.drive}{sound}", request], **settings)
        # A setup failure exits before DONE, so finish() rejects the expected exit.
        # A zero request used to loop forever.
        try:
            status = started.process.wait(timeout=60 if bench.system == "windows" else 10)
            check(name, [] if status == 2 else [f"exit {status}, expected 2"])
        except subprocess.TimeoutExpired as timeout:
            started.process.kill()
            started.process.wait()
            check(name, [f"still running after {timeout.timeout} seconds"])
        for path in (source, sound, *started.paths):
            path.unlink(missing_ok=True)

    setup_failure("no memory for the input buffer stops the test", REQUEST_BYTES, MUSIC_TEST_NO_INPUT_MEMORY="1")
    for request in (0, 6, -4, "4x", 2**32 + 4):
        setup_failure(f"the test rejects a request of {request} bytes", request)

    def one(numbered_case):
        number, case = numbered_case
        source, sound = (bench.folder / f"piece-{number}.{end}" for end in ("in", "out"))
        source.write_bytes(case.data)
        run = bench.start("music_test", [f"{bench.drive}{source}", f"{bench.drive}{sound}", case.request], **case.settings).finish()
        got = sound.read_bytes()
        source.unlink()
        sound.unlink()
        return case.problems(run, got)

    # Stop with part of a piece still in the decoder. Reopening it must
    # give the whole piece, including the first packet again.
    piece, joined = bench.folder / "restart.in", bench.folder / "restart.out"
    first = cases[0]
    piece.write_bytes(first.data)
    args = [f"{bench.drive}{piece}", f"{bench.drive}{joined}", REQUEST_BYTES, 0, f"{bench.drive}{piece}"]
    result = bench.start("music_test", args, MUSIC_TEST_LIMITS="1").finish()
    check("stop after one packet and restart", [] if joined.read_bytes() == first.sound[:REQUEST_BYTES] + first.sound
          and result.decoder == [first.opened, "close"] * 2 else ["wrong samples or decoder lifetime"])
    piece.unlink()
    joined.unlink()

    if bench.system == "linux":
        opened = cases[0].opened
        search_lead_in(check, opened, one)
        quiet = music_file([music_block(n) for n in (SILENCE, 1, 2, 3)])
        audible = music_file([music_block(n) for n in (0, 4, 5)])
        for kind in (INTERLEAVED_S16, INTERLEAVED_FLOAT, PLANAR_S16, "8"):
            cases.append(Case(f"silent first frame, format {kind}", quiet, music_pairs([2, 3]), opened,
                              MUSIC_STAND_IN_KIND=kind))
        cases.append(Case("silent first frame in mono", music_file([music_block(n) for n in (SILENCE, 1, 2)], channels=1),
                          music_pairs([2], 1), opened.replace("open 2", "open 1")))
        cases.append(Case("a nonzero float that rounds to silence", music_file([music_block(FAINT), music_block(1)]),
                          music_pairs([1]), opened))
        cases.append(Case("only the silent frame and the next", music_file([music_block(SILENCE), music_block(1)]),
                          b"", opened))

        # Reopen the same piece for a loop, then play a different piece.
        # The final packet of each pass is short. Check both joins exactly.
        first, second, out = (bench.folder / name for name in ("loop.in", "next.in", "joined.out"))
        first.write_bytes(quiet)
        second.write_bytes(audible)
        args = [first, out, 1000, 0, first, second]
        result = bench.start("music_test", args).finish()
        wanted = music_pairs([2, 3, 2, 3, 4, 5])
        got = out.read_bytes()
        problems = [] if got == wanted else [f"first difference at pair {first_difference(got, wanted)}"]
        if result.decoder != [opened, "close"] * 3:
            problems.append(f"decoder calls {result.decoder}")
        check("loop and next piece with no gap", problems)
        for path in (first, second, out):
            path.unlink()

    with ThreadPoolExecutor(bench.jobs) as pool:
        for case, problems in zip(cases, pool.map(one, enumerate(cases))):
            check(case.name, problems)
