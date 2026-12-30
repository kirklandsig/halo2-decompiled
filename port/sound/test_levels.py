"""Check how volume and send levels change on voices, streams and room inputs, and what a placed sound loses on its way.
levels_test.c changes them on the test clock. We check each sample during a glide and at a sound's start.
Start with levels_part for the cases. GlidingVoice in test_positions.py works out the gains of every block.
LIGHT stands for the game's light four-channel positional processing. With it a changed level glides: the gain moves
to its new value in a straight line over many frames (routing.c). Without it the level steps.
"""
import math

from test_positions import (
    REST, ROOM_DELAY_FRAMES, ROOM_LINE, FACINGS, GlidingVoice, blocks, direct_path, first_wrong, glide_problems, glide_text,
    known_sound, on_front, position_gains, route_paths, side_gains)
from test_reference import reflections
from test_speakers import answer_problems, first_nonzero

# Each PACE entry gives the work interval in ms and the row to apply before it. Zero keeps the current row.
# "voice" starts on bins 0, 1, 4 and 5. Row 7 changes only the voice's volume, so it reuses row 6's levels.
# Row 10 moves the fourth route to bin 2. "stream" changes the send to a voice's submix on bin 11.
PACE = ((REST,) * 2 + ((20, 1), REST, (20, 2), (20, 3), REST, REST, (5, 4), (5, 5), (20, 6)) + (REST,) * 7 +
        ((20, 7),) + (REST,) * 3 + ((20, 8),) + (REST,) * 29 + ((20, 9), REST, (20, 10), REST, (20, 11), (20, 12), REST))
VOICE_LEVELS = ((0, -600, -1200, -10000), (-300, -600, -1200, -10000), (-300, -900, -1500, -2000),
                (-1000, -900, -1500, -2000), (-1000, 0, -1500, -10000), (-200, -300, -400, -10000),
                (-200, -300, -400, -500), None, (-700, -100, -400, -500),
                (-700, -100, -900, -500), (-400, -100, -900, -1300), (-700, -2500, -900, -500), (0, 0, 0, 0))
VOICE_BINS, VOLUME_ROW, VOLUME, OTHER_BIN_ROW, OTHER_BIN = (0, 1, 4, 5), 7, -600, 10, 2
STREAM_LEVELS = (0, -300, -10000, -1500, -800, -10000, -400, -1200, -600, -10000, -10000, -2000, 0)
# "rooms" is a 3D voice's bin 10, whose level moves inside the sound's 0.1 s
ROOM_PACE = (REST, (20, 1), (5, 2), (15, 3), (20, 4)) + (REST,) * 10
ROOM_LEVELS = (0, -600, -1500, -300, -900)
ROOM_SOUND_FRAMES = 4800
# "loss" is a 3D voice whose highs go down and come back (HIGHS, in hundredths of a decibel) as something comes between
LOSS_PACE = (REST, (20, 1), (20, 2), REST, (20, 3), REST, (5, 4), (20, 5), REST, REST)
HIGHS = (0, -1000, -10000, 0, -2000, 0)
LOSS_ROUTE = 8                  # Loss paths follow the paths for the voice's eight routes.
# Expected glide lengths in frames, after applying the minimum length and the rule for a voice at rest.
GLIDES = {"voice": [1920, 1920, 960, 2880, 256, 256, 960, 960, 960, 1920, 1920, 960],
          "stream": [1920, 1920, 960, 2880, 256, 256, 960, 960, 960, 960, 960],
          "rooms": [960, 960, 256, 720],
          "loss": [960, 960, 1920, 1920, 256]}
# a speaker bin's share of each output channel: with six speakers its own, with two the fold
FOLD = 0.7071067811865475
SHARES = {6: {0: ((0, 1.0),), 1: ((1, 1.0),), 2: ((2, 1.0),), 4: ((4, 1.0),), 5: ((5, 1.0),)},
          2: {0: ((0, 1.0),), 1: ((1, 1.0),), 2: ((0, FOLD), (1, FOLD)), 4: ((0, FOLD),), 5: ((1, FOLD),)}}


def level_gain(volume):
    """Convert hundredths of a decibel to linear gain as sound_level does in routing.c."""
    return 0.0 if volume <= -6400 else 1.0 if volume >= 0 else math.pow(10, volume / 2000.0)


def on_two_speakers(front, rear):
    """The scale at which a side's two shares come out of the one speaker of that side"""
    both = front + rear
    return math.sqrt(front * front + rear * rear) / both if both > 0 else 1.0


def voice_routes(row, width):
    """The voice's routes at a row of the table, and each one's shares of the output's channels"""
    bins, volume = list(VOICE_BINS), 1.0
    if row >= VOLUME_ROW:
        volume = level_gain(VOLUME)
    if row >= OTHER_BIN_ROW:
        bins[3] = OTHER_BIN
    levels = {b: level_gain(level) for b, level in zip(bins, VOICE_LEVELS[row if row != VOLUME_ROW else row - 1])}
    routes, shares = [], []
    for i, b in enumerate(bins):
        gain, fold = volume * levels[b], b
        if width == 2 and b % 4 in (0, 1) and b % 4 + 4 in levels:      # a side with a bin in front and one behind
            gain, fold = gain * on_two_speakers(levels[b % 4], levels[b % 4 + 4]), b % 4
        routes.append((i, b, volume * levels[b], {direct_path(i): (gain, gain)}))
        shares.append(SHARES[width][fold])
    return routes, shares


def stream_routes(row):
    """The stream's one send, whose voice plays on both speakers in front"""
    level = level_gain(STREAM_LEVELS[row])
    return [(0, 11, level, {direct_path(0): (level, level)})], [((0, 1.0), (1, 1.0))]


def first_audible_frame(recording):
    """Return the first frame with a nonzero sample, or the recording length for silence."""
    return first_nonzero(recording.samples) // recording.width


def level_problems(recording, light, mode):
    """Every frame of "voice" or "stream": (problems, the GlidingVoice)"""
    voice, width = GlidingVoice(light), recording.width
    count = sum(ms * 48 for ms, _ in PACE)
    first = first_audible_frame(recording)
    if len(recording) < first + count:
        return [f"{len(recording)} frames, the sound from {first}, where {count} were played"], voice
    sound, at, row = known_sound(count), 0, 0
    for ms, moves_to in PACE:
        row = moves_to or row
        routes, shares = voice_routes(row, width) if mode == "voice" else stream_routes(row)
        voice.commit(at)
        for k, block in blocks(at, ms * 48):
            states = voice.block(k, block, routes)
            # Each output channel is the sum of the routes that reach it: the sound times the route's gain at that frame,
            # with the channel's share in it.
            sums = [[0.0] * width for _ in range(block)]
            for (route, *_), channels in zip(routes, shares):
                path = direct_path(route)
                if path in states:
                    for channel, share in channels:
                        for frame, gain, x in zip(sums,
                                                  side_gains(states[path], channel % 2, block, share),
                                                  sound[k:k + block]):
                            frame[channel] += gain * x
            problems = first_wrong(recording, first + k, (tuple(map(round, frame)) for frame in sums), f"the block at frame {k}")
            if problems:
                return problems, voice
        at += ms * 48
    return [], voice


def ahead_frame(sample, width, light):
    """Straight ahead, each front speaker gets the sample divided by sqrt(2).
    Without light processing the rear pair gets the same level too.
    """
    value = round(math.sqrt(0.5) * sample)
    if light:
        return on_front(value, width)
    return value, value, 0, 0, value, value


def room_level_problems(recording, light):
    """Check the direct sound and the later reflection to measure what reached the rooms' bin.
    Return the problems and the GlidingVoice.
    """
    voice, width = GlidingVoice(light), recording.width
    first = first_audible_frame(recording)
    if ROOM_LINE not in recording.lines or len(recording) < first + ROOM_DELAY_FRAMES + ROOM_SOUND_FRAMES:
        return ["the room was not programmed or the sound not played"], voice
    direct = position_gains((0, 0, 2), FACINGS["ahead"], light)
    sound, at, row = known_sound(ROOM_SOUND_FRAMES), 0, 0
    silence = [0] * (ROOM_DELAY_FRAMES - ROOM_SOUND_FRAMES)
    problems = first_wrong(recording, first, (ahead_frame(x, width, light) for x in sound + silence),
                           "the sound")
    room_route = 4  # bin 10 follows the four speaker bins
    _, first_room, _ = route_paths(room_route)
    sent = []
    for ms, moves_to in ROOM_PACE:
        row = moves_to or row
        level = level_gain(ROOM_LEVELS[row])
        # Light mode sends the full level to the room. Plain mode applies the left and right pan gains.
        pair = (level, level) if light else (direct[6] * level, direct[7] * level)
        voice.commit(at)
        for k, block in blocks(at, ms * 48):
            state = voice.block(k, block, [(room_route, 10, level, {first_room: pair})])[first_room]
            sent.extend((left * x + right * x) / 2 for left, right, x in
                        zip(side_gains(state, 0, block), side_gains(state, 1, block), sound[k:k + block]))
        at += ms * 48
    wanted = (on_front(round(x), width) for x in reflections(sent))
    problems += first_wrong(recording, first + ROOM_DELAY_FRAMES, wanted, "the reflection")
    return problems, voice


def loss_filter(highs):
    """What sound_bands_set (environment.c) makes of a level of the highs, with the lows at full level: the gains of the
    sound and of its low band, and the step of the one-pole filter that gives the band."""
    share = level_gain(highs)
    if share == 1:
        return (1.0, 0.0), 7 / 8
    share = max(share, .001)
    tangent = math.tan(math.pi * 5000 / 48000) * share / math.sqrt(1 - share * share)
    return (0.0, 1.0), tangent / (1 + tangent)


def loss_problems(recording, light):
    """Every frame of "loss": (problems, the GlidingVoice)"""
    voice, width = GlidingVoice(light), recording.width
    count, first = sum(ms * 48 for ms, _ in LOSS_PACE), first_audible_frame(recording)
    if len(recording) < first + count:
        return [f"{len(recording)} frames, the sound from {first}, where {count} were played"], voice
    sound, wanted, at, row = known_sound(count), [], 0, 0
    levels, steps = direct_path(LOSS_ROUTE), direct_path(LOSS_ROUTE) + 1
    previous = low = 0.0        # what the filter keeps: its last input and its low band
    for ms, moves_to in LOSS_PACE:
        row = moves_to or row
        pair, step = loss_filter(HIGHS[row])
        voice.commit(at)
        for k, block in blocks(at, ms * 48):
            states = voice.block(k, block, [(LOSS_ROUTE, None, 1.0, {levels: pair, steps: (step, step)})])
            for x, own, rest, step_now in zip(sound[k:k + block], side_gains(states[levels], 0, block),
                                              side_gains(states[levels], 1, block), side_gains(states[steps], 0, block)):
                low = step_now * (x + previous) + (1 - 2 * step_now) * low
                previous = x
                wanted.append(ahead_frame(own * x + rest * low, width, light))
        at += ms * 48
    return first_wrong(recording, first, wanted, "the sound"), voice


# An impulse must reach full volume on its first audible frame, even if the buffer has been playing silence.
# The first two starts rewrite a paused buffer, resume it, seek to the start and set full volume.
# The second leaves 1 ms of silence after the seek. The third seeks again while playing at -6 dB.
# Bin 14 sends half the sample to each front speaker.
IMPULSE_STARTS, IMPULSE_CHECK_MS = 3, 50
# The first three packets play for RESTART_WORK frames, then move toward row 1 for RESTART_CUT frames.
# A flush ends each of the first two, so the next packet starts at its own level.
# The third ends naturally. The fourth finishes its glide within the next RESTART_WORK frames.
# Each RESTART_PACKETS entry gives the row set for the packet and whether the previous glide continues.
# A new sound starts at that row. A continuing sound keeps moving toward it from the previous packet's gains.
RESTART_LEVELS = ((0, -600), (-1200, -300), (-300, -1500))
RESTART_PACKETS = ((0, False), (2, False), (0, False), (1, True))
RESTART_WORK, RESTART_CUT = 2880, 240


def said_starts(recording):
    """Read each START line as (start number, start frame, number of silent frames from that point)."""
    return [tuple(map(int, line.split()[1:])) for line in recording.lines if line.startswith("START ")]


def impulse_problems(recording):
    starts = said_starts(recording)
    if [number for number, _, _ in starts] != list(range(1, IMPULSE_STARTS + 1)):
        return [f"the starts are {starts}"]
    problems = first_wrong(recording, 0, [(0,) * recording.width] * starts[0][1], "before the first start")
    for number, at, silent in starts:
        wanted = (on_front(0 if k < silent else round(0.5 * x), recording.width)
                  for k, x in enumerate(known_sound(IMPULSE_CHECK_MS * 48)))
        problems += first_wrong(recording, at, wanted, f"start {number}")
    return problems


def restart_problems(recording, light):
    """Check that only a packet continuing the same sound inherits the unfinished glide."""
    packet_spacing = RESTART_WORK + RESTART_CUT
    starts = said_starts(recording)
    first = starts[0][1] - packet_spacing if starts else 0
    if starts != [(number, first + number * packet_spacing, 0) for number in range(1, len(RESTART_PACKETS))]:
        return [f"the starts are {starts}"]
    rows = [tuple(map(level_gain, row)) for row in RESTART_LEVELS]
    problems = []
    for number, (row, goes_on) in enumerate(RESTART_PACKETS):
        if goes_on:
            previous_row, _ = RESTART_PACKETS[number - 1]
            start_gains = rows[previous_row]
            steady_frames, glide_elapsed, packet_frames = 0, RESTART_CUT, RESTART_WORK
        else:
            start_gains = rows[row]
            steady_frames, glide_elapsed, packet_frames = RESTART_WORK, 0, packet_spacing
        # The gains at the glide's start and end, its length and the frames of it that are over. A glide lasts as long as
        # the voice has gone without a move, here the RESTART_WORK frames since the sound's start.
        state = start_gains, rows[1], RESTART_WORK if light else 0, glide_elapsed
        sides = [[start_gains[side]] * steady_frames + side_gains(state, side, packet_frames - steady_frames)
                 for side in (0, 1)]
        wanted = ((round(left * x), round(right * x)) + (0,) * (recording.width - 2)
                  for left, right, x in zip(*sides, known_sound(packet_frames)))
        problems += first_wrong(recording, first + number * packet_spacing, wanted, f"packet {number}")
    return problems


def levels_part(bench, check):
    bench.program("levels_test")
    recording = bench.record("levels_test", ["levels", "headroom", "plain"])
    start, step = 100 * 48, 10 * 48  # 100 ms of silence, then 10 ms per setting
    levels = (("start 6 dB down", -600, -600),
              ("play at full level with zero headroom", 0, 0),
              ("subtract headroom in hundredths of a dB", -301, -1200))
    sound = known_sound(len(levels) * step)
    for i, (name, left, right) in enumerate(levels):
        wanted = ((round(x * level_gain(left)), round(x * level_gain(right))) for x in sound[i * step:(i + 1) * step])
        check("a buffer and a stream " + name, first_wrong(recording, start + i * step, wanted, "headroom"))

    glides = "each glide as long as the move before is old, at rest a frame of the game, a block at the least"
    packets = ("a stream given another packet at the frame a glide was cut off: another sound has its own level from its first "
               "frame, the same sound goes on gliding")
    for label, channels, light, mode in (
            ("a voice that is not 3D, six speakers: its levels glide, to nothing and back, its volume, and a route given another "
             f"bin starts at its level; {glides}", 6, True, "voice"),
            ("a voice that is not 3D, the stereo pair: the same on two", 2, True, "voice"),
            ("a voice that is not 3D, without the game's selection: the levels step", 6, False, "voice"),
            (f"a stream's send to a voice's submix, six speakers: it glides, to nothing and back; {glides}", 6, True, "stream"),
            ("a stream's send to a voice's submix, without the game's selection: it steps", 6, False, "stream"),
            ("a 3D voice's send to the rooms, six speakers: the room takes the level gliding", 6, True, "rooms"),
            ("a 3D voice's send to the rooms, the stereo pair: the same", 2, True, "rooms"),
            ("a 3D voice's send to the rooms, without the game's selection: it steps", 6, False, "rooms"),
            ("a 3D voice behind something that comes and goes, six speakers: the loss of its highs glides", 6, True, "loss"),
            ("a 3D voice behind something that comes and goes, the stereo pair: the same", 2, True, "loss"),
            ("a 3D voice behind something that comes and goes, without the game's selection: it steps", 6, False, "loss"),
            ("the game's impulse, six speakers: a buffer of its own samples starts at its first level", 6, True, "impulse"),
            ("the game's impulse, the stereo pair", 2, True, "impulse"),
            ("the game's impulse, without the game's selection", 6, False, "impulse"),
            (f"{packets}, six speakers", 6, True, "restart"),
            ("the stream's packets, the stereo pair", 2, True, "restart"),
            ("the stream's packets, without the game's selection", 6, False, "restart")):
        recording = bench.record("levels_test", ["levels", mode, "light" if light else "plain"], channels)
        problems = answer_problems(recording.lines, channels) + ([recording.said] if recording.said else [])
        if mode == "impulse":
            problems += impulse_problems(recording)
        elif mode == "restart":
            problems += restart_problems(recording, light)
        else:
            found, voice = room_level_problems(recording, light) if mode == "rooms" else \
                loss_problems(recording, light) if mode == "loss" else level_problems(recording, light, mode)
            wanted = GLIDES[mode] if light else []
            voice.glides = [frames for frames, _ in voice.glides]
            problems += found or glide_problems(voice, wanted)
            label += f" ({glide_text(voice)})"
        check(label, problems)
    bench.run([bench.programs["levels_test"], "center"])
    check("a submix with two sides on the center and low-frequency speakers, steady and gliding")
