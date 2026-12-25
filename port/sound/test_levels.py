"""The levels that the game moves on other routes than a placed voice's four (routing.c, stream.c): they glide by the same
rule, and a sound that starts has its own level from its first frame. levels_test.c moves them on the test clock with the
game's own kinds of calls."""
import math

from test_positions import (
    REST, ROOM_DELAY_FRAMES, ROOM_LINE, FACINGS, GlidingVoice, blocks, first_wrong, glide_problems, glide_text, known_sound,
    on_front, on_two_speakers, placed_frame, played_gains, position_gains, reflection, side_gains)
from test_speakers import answer_problems

# The program's table: (a work call's milliseconds, the row of levels that the voice gets before it, or 0).
# "voice" is a voice that is not 3D on the bins 0, 1, 4 and 5: one route goes to nothing and back, then the voice's own volume
# moves, then the fourth route is given another bin. "stream" is a stream's send into a voice's submix (bin 11).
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
# each block with a move: the frames of its glide, the time since the move before
GLIDES = {"voice": [1920, 1920, 960, 2880, 256, 256, 960, 960, 960, 1920, 1920, 960],
          "stream": [1920, 1920, 960, 2880, 256, 256, 960, 960, 960, 960, 960],
          "rooms": [960, 960, 256, 720]}
# a speaker bin's share of each output channel: with six speakers its own, with two the fold
FOLD = 0.7071067811865475
SHARES = {6: {0: ((0, 1.0),), 1: ((1, 1.0),), 2: ((2, 1.0),), 4: ((4, 1.0),), 5: ((5, 1.0),)},
          2: {0: ((0, 1.0),), 1: ((1, 1.0),), 2: ((0, FOLD), (1, FOLD)), 4: ((0, FOLD),), 5: ((1, FOLD),)}}


def level_gain(volume):
    """A volume in hundredths of a decibel (routing.c, sound_level)"""
    return 0.0 if volume <= -6400 else 1.0 if volume >= 0 else math.pow(10, volume / 2000.0)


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
        routes.append((i, b, volume * levels[b], {3 * i: (gain, gain)}))
        shares.append(SHARES[width][fold])
    return routes, shares


def stream_routes(row, width):
    """The stream's one send, whose voice plays on both speakers in front"""
    level = level_gain(STREAM_LEVELS[row])
    return [(0, 11, level, {0: (level, level)})], [((0, 1.0), (1, 1.0))]


def level_problems(recording, light, mode):
    """Every frame of "voice" or "stream": (problems, the GlidingVoice)"""
    voice, width = GlidingVoice(light), recording.width
    count = sum(ms * 48 for ms, _ in PACE)
    first = next((i for i in range(len(recording)) if any(recording.frame(i))), len(recording))
    if len(recording) < first + count:
        return [f"{len(recording)} frames, the sound from {first}, where {count} were played"], voice
    sound, at, row = known_sound(count), 0, 0
    for ms, moves_to in PACE:
        row = moves_to or row
        routes, shares = (voice_routes if mode == "voice" else stream_routes)(row, width)
        voice.commit(at)
        for k, block in blocks(at, ms * 48):
            states = voice.block(k, block, routes)
            sums = [[0.0] * width for _ in range(block)]
            for (route, *_), channels in zip(routes, shares):
                if 3 * route in states:
                    for channel, share in channels:
                        for frame, gain, x in zip(sums, side_gains(states[3 * route], channel % 2, block, share), sound[k:k + block]):
                            frame[channel] += gain * x
            problems = first_wrong(recording, first + k, (tuple(map(round, frame)) for frame in sums), f"the block at frame {k}")
            if problems:
                return problems, voice
        at += ms * 48
    return [], voice


def room_level_problems(recording, light):
    """The sound itself, and behind it the reflection, which shows what the rooms' bin took: (problems, the GlidingVoice)"""
    voice, width = GlidingVoice(light), recording.width
    first = next((i for i in range(len(recording)) if any(recording.frame(i))), len(recording))
    if ROOM_LINE not in recording.lines or len(recording) < first + ROOM_DELAY_FRAMES + ROOM_SOUND_FRAMES:
        return ["the room was not programmed or the sound not played"], voice
    direct = position_gains((0, 0, 2), FACINGS["ahead"], light)
    sound, at, row = known_sound(ROOM_SOUND_FRAMES), 0, 0
    silence = [0] * (ROOM_DELAY_FRAMES - ROOM_SOUND_FRAMES)
    problems = first_wrong(recording, first, (placed_frame(played_gains(direct, width), x, width) for x in sound + silence),
                           "the sound")
    for ms, moves_to in ROOM_PACE:
        row = moves_to or row
        level = level_gain(ROOM_LEVELS[row])
        # the source's whole level, or without the selection the pan's two
        pair = (level, level) if light else (direct[6] * level, direct[7] * level)
        voice.commit(at)
        for k, block in blocks(at, ms * 48):
            state = voice.block(k, block, [(4, 10, level, {13: pair})])[13]
            wanted = (on_front(reflection(left, right, x), width) for left, right, x in
                      zip(side_gains(state, 0, block), side_gains(state, 1, block), sound[k:k + block]))
            problems = problems or first_wrong(recording, first + ROOM_DELAY_FRAMES + k, wanted, f"the reflection of frame {k} on")
        at += ms * 48
    return problems, voice


# A buffer that plays its own samples starts at its first level. The game's impulse buffers play silence at no volume, and it
# starts one by rewriting it while paused, resuming it, seeking it to its first byte and giving it full volume: routes that
# stayed known at nothing would have that start glide up. "impulse" makes three starts: with no frame between the calls, with
# a silent millisecond between the seek and the volume, and again while it sounds at -6 dB. The bin is folded to half.
IMPULSE_STARTS, IMPULSE_FRAMES = 3, 2400
# A stream that is given another packet at the frame a glide was cut off has the packet's own level from its first frame,
# but after a packet that ended there by itself, where the same sound goes on and its glide with it. "restart" plays four
# packets, each at the first pair of its levels for WORK frames and then gliding to the second row for CUT more:
# (the row at its start, whether the glide before goes on through it).
RESTART_LEVELS = ((0, -600), (-1200, -300), (-300, -1500))
RESTART_PACKETS = ((0, False), (2, False), (0, False), (1, True))
RESTART_WORK, RESTART_CUT = 2880, 240


def said_starts(recording):
    """The program's lines START: (number, frame, silent frames behind it)"""
    return [tuple(map(int, line.split()[1:])) for line in recording.lines if line.startswith("START ")]


def impulse_problems(recording):
    starts = said_starts(recording)
    if [number for number, _, _ in starts] != list(range(1, IMPULSE_STARTS + 1)):
        return [f"the starts are {starts}"]
    problems = first_wrong(recording, 0, [(0,) * recording.width] * starts[0][1], "before the first start")
    for number, at, silent in starts:
        wanted = (on_front(0 if k < silent else round(0.5 * x), recording.width)
                  for k, x in enumerate(known_sound(IMPULSE_FRAMES)))
        problems += first_wrong(recording, at, wanted, f"start {number}")
    return problems


def restart_problems(recording, light):
    length, starts = RESTART_WORK + RESTART_CUT, said_starts(recording)
    first = starts[0][1] - length if starts else 0
    if starts != [(number, first + number * length, 0) for number in range(1, len(RESTART_PACKETS))]:
        return [f"the starts are {starts}"]
    rows = [tuple(map(level_gain, row)) for row in RESTART_LEVELS]
    problems = []
    for number, (row, goes_on) in enumerate(RESTART_PACKETS):
        begun = rows[RESTART_PACKETS[number - 1][0]] if goes_on else rows[row]
        # the glide from BEGUN to the second row begins RESTART_WORK frames in, or in the packet before
        since = RESTART_CUT if goes_on else -RESTART_WORK
        state = begun, rows[1], RESTART_WORK if light else 0, max(since, 0)
        sides = [[begun[side]] * max(-since, 0) + side_gains(state, side, length) for side in (0, 1)]
        frames = RESTART_WORK if goes_on else length
        wanted = ((round(left * x), round(right * x)) + (0,) * (recording.width - 2)
                  for left, right, x, _ in zip(*sides, known_sound(length), range(frames)))
        problems += first_wrong(recording, first + number * length, wanted, f"packet {number}")
    return problems


def levels_part(bench, check):
    bench.program("levels_test")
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
            found, voice = room_level_problems(recording, light) if mode == "rooms" else level_problems(recording, light, mode)
            wanted = GLIDES[mode] if light else []
            voice.glides = [frames for frames, _ in voice.glides]
            problems += found or glide_problems(voice, wanted)
            label += f" ({glide_text(voice)})"
        check(label, problems)
    bench.run([bench.programs["levels_test"], "centre"])
    check("a submix with two sides on the centre and low-frequency speakers, steady and gliding")
